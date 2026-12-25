#!/usr/bin/env python3
"""Aggregate corpus_bench outputs into CSV/JSON summaries and summary.md (stdlib only).

Inputs (read-only):
  research/qoi-next/corpus-bench/results/verification.json
  research/qoi-next/corpus-bench/results/bench_round{1,2,3}.json
  research/qoi-next/corpus-bench/results/bench_alpha_diag_round1.json (optional)
  research/qoi-next/corpus/results/{inventory,baseline,tiers}.csv  (round-3 corpus baseline)
  research/qoi-next/corpus-bench/results/corpus_rebuild_check.json (optional)
Outputs (written under --results):
  streams.csv, throughput.csv, comparison_2_4_5_vs_2_4.csv, group_summary.csv,
  group_comparison_2_4_5_vs_2_4.csv, criterion.csv, alpha_diag_throughput.csv,
  alpha_diag_group_summary.csv, summary.json, summary.md
"""
import argparse
import csv
import json
import math
import statistics
from collections import OrderedDict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
HERE = Path(__file__).resolve().parent
LAYOUTS = ["rgb24", "i420", "nv12"]
POLICIES = ["2_4", "2_4_5"]
BAND_LO, BAND_HI = 6.0, 7.0
SPEED_FLOOR = 2000.0
TAG_FIELDS = [("RUN", "run"), ("T2", "t2"), ("T3", "t3"), ("T4", "t4"), ("T5", "t5"), ("T6", "t6"), ("RAW", "raw")]


def read_csv(path):
    with open(path, encoding="utf-8", newline="") as f:
        return list(csv.DictReader(f))


def write_csv(path, rows, fieldnames=None):
    if not rows:
        raise SystemExit(f"no rows for {path}")
    if fieldnames is None:
        fieldnames = list(rows[0].keys())
    with open(path, "w", encoding="utf-8", newline="") as f:
        w = csv.DictWriter(f, fieldnames=fieldnames, extrasaction="ignore")
        w.writeheader()
        for r in rows:
            w.writerow(r)


def median(v):
    v = sorted(v)
    return statistics.median(v)


def percentile(v, p):
    v = sorted(v)
    if not v:
        return 0.0
    idx = p * (len(v) - 1)
    lo = int(idx)
    hi = min(lo + 1, len(v) - 1)
    frac = idx - lo
    return v[lo] * (1.0 - frac) + v[hi] * frac


def band_of(bpp):
    if bpp < BAND_LO:
        return "below_6"
    if bpp > BAND_HI:
        return "above_7"
    return "in_6_7"


def verdict_of(in_band, all2g):
    if in_band and all2g:
        return "meet_6_7bpp_and_ge2G_all_rounds"
    if not in_band and all2g:
        return "bpp_outside_6_7"
    if in_band and not all2g:
        return "speed_below_2G"
    return "both_fail"


def fmt(x, nd=3):
    return f"{x:.{nd}f}"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--results", default=str(HERE / "results"))
    ap.add_argument("--inventory", default=str(ROOT / "research/qoi-next/corpus/results/inventory.csv"))
    ap.add_argument("--baseline", default=str(ROOT / "research/qoi-next/corpus/results/baseline.csv"))
    ap.add_argument("--tiers", default=str(ROOT / "research/qoi-next/corpus/results/tiers.csv"))
    args = ap.parse_args()
    R = Path(args.results)

    inv = read_csv(args.inventory)
    inv_by = {r["name"]: r for r in inv}
    base = {(r["name"], r["layout"]): r for r in read_csv(args.baseline)}
    tiers = {(r["name"], r["layout"], r["tier_set"]): r for r in read_csv(args.tiers)}
    verification = json.loads((R / "verification.json").read_text(encoding="utf-8"))

    rounds = []
    for p in sorted(R.glob("bench_round*.json")):
        j = json.loads(p.read_text(encoding="utf-8"))
        if j.get("mode") == "bench" and not j.get("diagnostic_flattened_alpha"):
            rounds.append(j)
    rounds.sort(key=lambda j: j["round"])
    if len(rounds) != 3:
        raise SystemExit(f"expected 3 opaque benchmark rounds, got {len(rounds)}")
    round_nums = [j["round"] for j in rounds]
    items = rounds[0]["items"]
    item_names = [it["name"] for it in items]
    if len(items) != 22:
        raise SystemExit(f"expected 22 opaque benchmarked items, got {len(items)}")
    for j in rounds:
        if [it["name"] for it in j["items"]] != item_names:
            raise SystemExit("round item order mismatch")
    rindex = {}
    for j in rounds:
        for it in j["items"]:
            for s in it["streams"]:
                rindex[(j["round"], it["name"], s["layout"], s["policy"])] = s

    # Optional quiet-condition retest (same workload, CPU3, 3 rounds; files quiet_round{1,2,3}.json).
    quiet_rounds = []
    for p in sorted(R.glob("quiet_round*.json")):
        j = json.loads(p.read_text(encoding="utf-8"))
        if j.get("mode") == "bench" and not j.get("diagnostic_flattened_alpha") and len(j.get("items", [])) == 22:
            quiet_rounds.append(j)
    quiet_rounds.sort(key=lambda j: j["round"])
    quiet_ok = (len(quiet_rounds) == 3 and [j["round"] for j in quiet_rounds] == [1, 2, 3]
                and all([it["name"] for it in j["items"]] == item_names for j in quiet_rounds))
    quiet_index = {}
    for j in quiet_rounds:
        for it in j["items"]:
            for s in it["streams"]:
                quiet_index[(j["round"], it["name"], s["layout"], s["policy"])] = s

    # ------------------------------------------------------------------ streams
    streams_rows = []
    stream_by = {}
    model_cmp = 0
    model_mism = []
    tail_cmp = 0
    tail_mism = []
    for it in items:
        name = it["name"]
        for s in it["streams"]:
            lay, pol = s["layout"], s["policy"]
            t = s["tags"]
            mlay = "i420" if lay == "nv12" else lay
            m = tiers[(name, mlay, pol)]
            b = base[(name, mlay)]
            pixels = int(it["width"]) * int(it["height"])
            checks = []

            def mcmp(label, ok):
                nonlocal model_cmp
                model_cmp += 1
                checks.append(bool(ok))
                if not ok:
                    model_mism.append({"name": name, "layout": lay, "policy": pol, "field": label})

            mcmp("payload_bytes", s["payload_bytes"] == int(m["bytes"]))
            for mf, tf in TAG_FIELDS:
                mcmp(mf, t[tf] == int(m[mf]))
            mcmp("T7==0", int(m["T7"]) == 0)
            model_bpp_32h = (int(m["bytes"]) + 32) * 8.0 / pixels
            mcmp("bpp_32h", abs(model_bpp_32h - s["bpp"]) < 1e-6)
            mlay_base = "i420" if lay == "nv12" else lay
            bb = base[(name, mlay_base)]
            tail_ok = (t["tail_blocks"] == int(bb["tails"]) and t["tail_samples"] == int(bb["tail_samples"]))
            tail_cmp += 2
            if not tail_ok:
                tail_mism.append({"name": name, "layout": lay, "policy": pol,
                                  "actual": [t["tail_blocks"], t["tail_samples"]],
                                  "baseline": [int(bb["tails"]), int(bb["tail_samples"])]})
            ref_bytes = int(bb["codec_bytes"])
            ref_bpp = ref_bytes * 8.0 / pixels
            row = OrderedDict(
                name=name, group=it["group"], category=it["category"],
                width=it["width"], height=it["height"], pixels=pixels,
                layout=lay, policy=pol, mask=s["mask"], flags=s["flags"], total_tags=s["total_tags"],
                input_bytes=s["input_bytes"], stream_bytes=s["stream_bytes"], payload_bytes=s["payload_bytes"],
                bpp=round(s["bpp"], 6), bpp_32h=round(s["bpp"], 6),
                full_blocks=t["full_blocks"], run=t["run"], t2=t["t2"], t3=t["t3"], t4=t["t4"],
                t5=t["t5"], t6=t["t6"], raw=t["raw"],
                tail_blocks=t["tail_blocks"], tail_samples=t["tail_samples"],
                model_payload_bytes=int(m["bytes"]), model_bpp_32h=round(model_bpp_32h, 6),
                model_match_all=all(checks),
                baseline_e2_bytes=int(bb["baseline_bytes"]),
                baseline_e2_bpp_32h=round(float(bb["baseline_bpp_32h"]), 6),
                ref_codec=bb["codec"], ref_codec_bytes=ref_bytes,
                ref_codec_bpp=round(ref_bpp, 6),
                bpp_delta_vs_ref=round(s["bpp"] - ref_bpp, 6),
                bpp_ratio_vs_ref=round(s["bpp"] / ref_bpp, 6) if ref_bpp else "",
            )
            streams_rows.append(row)
            stream_by[(name, lay, pol)] = row

    write_csv(R / "streams.csv", streams_rows)

    # --------------------------------------------------------------- throughput
    thr_rows = []
    thr_by = {}
    recompute_cmp = 0
    recompute_mism = []
    for it in items:
        name = it["name"]
        pixels = int(it["width"]) * int(it["height"])
        for s0 in it["streams"]:
            lay, pol = s0["layout"], s0["policy"]
            row = OrderedDict(
                name=name, group=it["group"], category=it["category"],
                width=it["width"], height=it["height"], pixels=pixels,
                layout=lay, policy=pol, bpp=round(s0["bpp"], 6),
            )
            bpp = s0["bpp"]
            row["band"] = band_of(bpp)
            row["in_6_7"] = int(BAND_LO <= bpp <= BAND_HI)
            mppss = []
            for r in round_nums:
                s = rindex[(r, name, lay, pol)]
                d = s["decode"]
                ns = [float(x) for x in d["samples_ns"]]
                if len(ns) != 25:
                    raise SystemExit(f"expected 25 samples for {name}/{lay}/{pol} round {r}")
                med = median(ns)
                p95 = percentile(ns, 0.95)
                mpps = pixels / (med * 1e-9) / 1e6
                recompute_cmp += 2
                if abs(med - d["median_ns"]) > max(0.05, abs(d["median_ns"]) * 1e-6) or \
                   abs(mpps - d["mpps"]) > max(1e-3, abs(d["mpps"]) * 1e-5):
                    recompute_mism.append({"name": name, "layout": lay, "policy": pol, "round": r,
                                           "cpp_median_ns": d["median_ns"], "py_median_ns": med,
                                           "cpp_mpps": d["mpps"], "py_mpps": mpps})
                mppss.append(mpps)
                row[f"round{r}_median_us"] = round(med / 1000.0, 3)
                row[f"round{r}_p95_us"] = round(p95 / 1000.0, 3)
                row[f"round{r}_min_us"] = round(float(d["min_ns"]) / 1000.0, 3)
                row[f"round{r}_max_us"] = round(float(d["max_ns"]) / 1000.0, 3)
                row[f"round{r}_mpps"] = round(mpps, 2)
                row[f"round{r}_p95_samples"] = len(ns)
            row["rounds"] = len(round_nums)
            row["rounds_ge2g"] = sum(1 for x in mppss if x >= SPEED_FLOOR)
            row["all_rounds_ge2g"] = int(row["rounds_ge2g"] == len(round_nums))
            row["median_round_mpps"] = round(median(mppss), 2)
            row["min_round_mpps"] = round(min(mppss), 2)
            row["max_round_mpps"] = round(max(mppss), 2)
            row["meets_6_7_and_all_rounds_ge2g"] = int(bool(row["in_6_7"]) and bool(row["all_rounds_ge2g"]))
            row["verdict"] = verdict_of(bool(row["in_6_7"]), bool(row["all_rounds_ge2g"]))
            thr_rows.append(row)
            thr_by[(name, lay, pol)] = row
    write_csv(R / "throughput.csv", thr_rows)
    write_csv(R / "criterion.csv", [
        OrderedDict((k, r[k]) for k in [
            "name", "group", "category", "layout", "policy", "bpp", "band", "in_6_7",
            "rounds_ge2g", "all_rounds_ge2g", "median_round_mpps", "min_round_mpps", "max_round_mpps",
            "meets_6_7_and_all_rounds_ge2g", "verdict"])
        for r in thr_rows])

    # -------------------------------------------------- 2_4_5 vs 2_4 comparison
    cmp_rows = []
    cmp_by = {}
    for name in item_names:
        it = next(x for x in items if x["name"] == name)
        for lay in LAYOUTS:
            a = stream_by[(name, lay, "2_4")]
            b = stream_by[(name, lay, "2_4_5")]
            ta = thr_by[(name, lay, "2_4")]
            tb = thr_by[(name, lay, "2_4_5")]
            ratios = []
            for r in round_nums:
                ratios.append(tb[f"round{r}_mpps"] / ta[f"round{r}_mpps"])
            saved = a["stream_bytes"] - b["stream_bytes"]
            t5 = b["t5"]
            raw_red = a["raw"] - b["raw"]
            row = OrderedDict(
                name=name, group=it["group"], category=it["category"], layout=lay,
                bpp_2_4=a["bpp"], bpp_2_4_5=b["bpp"],
                delta_bpp=round(b["bpp"] - a["bpp"], 6),
                delta_pct=round((b["bpp"] - a["bpp"]) / a["bpp"] * 100.0, 3),
                stream_bytes_2_4=a["stream_bytes"], stream_bytes_2_4_5=b["stream_bytes"],
                bytes_saved=saved, t5_count=t5, raw_2_4=a["raw"], raw_2_4_5=b["raw"],
                raw_reduction=raw_red,
                savings_equals_6xT5=int(saved == 6 * t5 and raw_red == t5),
                mpps_2_4_r1=ta["round1_mpps"], mpps_2_4_5_r1=tb["round1_mpps"], ratio_r1=round(ratios[0], 4),
                mpps_2_4_r2=ta["round2_mpps"], mpps_2_4_5_r2=tb["round2_mpps"], ratio_r2=round(ratios[1], 4),
                mpps_2_4_r3=ta["round3_mpps"], mpps_2_4_5_r3=tb["round3_mpps"], ratio_r3=round(ratios[2], 4),
                median_ratio=round(median(ratios), 4),
                speed_change_pct=round((median(ratios) - 1.0) * 100.0, 2),
                all_rounds_slower=int(all(x < 1.0 for x in ratios)),
                all_rounds_faster=int(all(x > 1.0 for x in ratios)),
                rounds_ge2g_2_4=ta["rounds_ge2g"], rounds_ge2g_2_4_5=tb["rounds_ge2g"],
                meet_2_4=ta["meets_6_7_and_all_rounds_ge2g"],
                meet_2_4_5=tb["meets_6_7_and_all_rounds_ge2g"],
                bpp_benefit=("gain" if saved > 0 else "no_bpp_gain"),
                speed_direction=("slower_all_rounds" if all(x < 1.0 for x in ratios) else
                                 ("faster_all_rounds" if all(x > 1.0 for x in ratios) else "mixed")),
            )
            cmp_rows.append(row)
            cmp_by[(name, lay)] = row
    write_csv(R / "comparison_2_4_5_vs_2_4.csv", cmp_rows)

    # ------------------------------------------------------------ group scopes
    scopes = [("group", "all_opaque", list(item_names))]
    for g in ["real_wallpaper", "real_screenshot", "synthetic"]:
        scopes.append(("group", g, [n for n in item_names if next(x for x in items if x["name"] == n)["group"] == g]))
    scopes.append(("group", "real_wallpaper_excl_flat",
                   [n for n in item_names if next(x for x in items if x["name"] == n)["group"] == "real_wallpaper"
                    and next(x for x in items if x["name"] == n)["category"] != "flat_color"]))
    cats = []
    for n in item_names:
        c = next(x for x in items if x["name"] == n)["category"]
        if c not in cats:
            cats.append(c)
    for c in cats:
        scopes.append(("category", c, [n for n in item_names if next(x for x in items if x["name"] == n)["category"] == c]))

    def scope_rows(scope_kind, scope, names, output):
        for lay in LAYOUTS:
            for pol in POLICIES:
                sel_items = [next(x for x in items if x["name"] == n) for n in names]
                pixels = sum(int(x["width"]) * int(x["height"]) for x in sel_items)
                srows = [stream_by[(x["name"], lay, pol)] for x in sel_items]
                trows = [thr_by[(x["name"], lay, pol)] for x in sel_items]
                bpps = [float(x["bpp"]) for x in srows]
                ref_bpps = [float(x["ref_codec_bpp"]) for x in srows]
                e2_bpps = [float(x["baseline_e2_bpp_32h"]) for x in srows]
                row = OrderedDict(
                    scope_kind=scope_kind, scope=scope, layout=lay, policy=pol,
                    n_items=len(sel_items), pixels=pixels,
                    weighted_bpp=round(8.0 * sum(int(x["stream_bytes"]) for x in srows) / pixels, 6),
                    median_item_bpp=round(median(bpps), 6),
                    min_item_bpp=round(min(bpps), 6), max_item_bpp=round(max(bpps), 6),
                    ref_codec=srows[0]["ref_codec"],
                    weighted_ref_bpp=round(8.0 * sum(int(x["ref_codec_bytes"]) for x in srows) / pixels, 6),
                    median_item_ref_bpp=round(median(ref_bpps), 6),
                    weighted_e2_base_bpp=round(8.0 * sum(int(x["baseline_e2_bytes"]) for x in srows) / pixels, 6),
                    median_item_e2_base_bpp=round(median(e2_bpps), 6),
                )
                for r in round_nums:
                    wmpps = sum(int(x["width"]) * int(x["height"]) for x in sel_items) / \
                            sum(float(x[f"round{r}_median_us"]) * 1000.0 for x in trows) * 1000.0
                    mm = [float(x[f"round{r}_mpps"]) for x in trows]
                    row[f"weighted_mpps_r{r}"] = round(wmpps, 2)
                    row[f"median_item_mpps_r{r}"] = round(median(mm), 2)
                    row[f"min_item_mpps_r{r}"] = round(min(mm), 2)
                    row[f"max_item_mpps_r{r}"] = round(max(mm), 2)
                    row[f"items_ge2g_r{r}"] = sum(1 for x in mm if x >= SPEED_FLOOR)
                    row[f"median_item_p95_us_r{r}"] = round(median([float(x[f"round{r}_p95_us"]) for x in trows]), 2)
                    row[f"max_item_p95_us_r{r}"] = round(max(float(x[f"round{r}_p95_us"]) for x in trows), 2)
                    row[f"weighted_input_gbps_r{r}"] = round(sum(int(x["input_bytes"]) for x in srows) / sum(float(x[f"round{r}_median_us"]) * 1000.0 for x in trows), 3)
                row["items_all_rounds_ge2g"] = sum(int(x["all_rounds_ge2g"]) for x in trows)
                row["items_in_6_7"] = sum(int(x["in_6_7"]) for x in trows)
                row["items_meet_criterion"] = sum(int(x["meets_6_7_and_all_rounds_ge2g"]) for x in trows)
                output.append(row)

    group_rows = []
    for kind, scope, names in scopes:
        scope_rows(kind, scope, names, group_rows)
    write_csv(R / "group_summary.csv", group_rows)

    gcmp_rows = []
    for kind, scope, names in scopes:
        for lay in LAYOUTS:
            sel_items = [next(x for x in items if x["name"] == n) for n in names]
            pixels = sum(int(x["width"]) * int(x["height"]) for x in sel_items)
            sa = [stream_by[(x["name"], lay, "2_4")] for x in sel_items]
            sb = [stream_by[(x["name"], lay, "2_4_5")] for x in sel_items]
            ta = [thr_by[(x["name"], lay, "2_4")] for x in sel_items]
            tb = [thr_by[(x["name"], lay, "2_4_5")] for x in sel_items]
            wa = 8.0 * sum(int(x["stream_bytes"]) for x in sa) / pixels
            wb = 8.0 * sum(int(x["stream_bytes"]) for x in sb) / pixels
            row = OrderedDict(
                scope_kind=kind, scope=scope, layout=lay, n_items=len(sel_items), pixels=pixels,
                weighted_bpp_2_4=round(wa, 6), weighted_bpp_2_4_5=round(wb, 6),
                weighted_delta_bpp=round(wb - wa, 6), weighted_delta_pct=round((wb - wa) / wa * 100.0, 3),
                bytes_saved_total=sum(int(x["stream_bytes"]) for x in sa) - sum(int(x["stream_bytes"]) for x in sb),
                items_with_bpp_gain=sum(1 for x in cmp_by.values() if x["layout"] == lay and x["name"] in names and x["bytes_saved"] > 0),
            )
            for r in round_nums:
                wma = sum(int(x["width"]) * int(x["height"]) for x in sel_items) / \
                      sum(float(x[f"round{r}_median_us"]) * 1000.0 for x in ta) * 1000.0
                wmb = sum(int(x["width"]) * int(x["height"]) for x in sel_items) / \
                      sum(float(x[f"round{r}_median_us"]) * 1000.0 for x in tb) * 1000.0
                ratios = [float(y[f"round{r}_mpps"]) / float(x[f"round{r}_mpps"]) for x, y in zip(ta, tb)]
                row[f"weighted_mpps_2_4_r{r}"] = round(wma, 2)
                row[f"weighted_mpps_2_4_5_r{r}"] = round(wmb, 2)
                row[f"weighted_speed_ratio_r{r}"] = round(wmb / wma, 4)
                row[f"median_item_speed_ratio_r{r}"] = round(median(ratios), 4)
            sel_cmp = [cmp_by[(x["name"], lay)] for x in sel_items]
            row["items_slower_all_rounds"] = sum(int(x["all_rounds_slower"]) for x in sel_cmp)
            row["items_faster_all_rounds"] = sum(int(x["all_rounds_faster"]) for x in sel_cmp)
            row["items_meet_criterion_2_4"] = sum(int(x["meet_2_4"]) for x in sel_cmp)
            row["items_meet_criterion_2_4_5"] = sum(int(x["meet_2_4_5"]) for x in sel_cmp)
            gcmp_rows.append(row)
    write_csv(R / "group_comparison_2_4_5_vs_2_4.csv", gcmp_rows)

    # ------------------------------------------------------ quiet retest (optional)
    quiet_rows = []
    quiet_by = {}
    quiet_criterion = None
    quiet_group_rows = []
    quiet_cmp_rows = []
    quiet_summary = {"available": False}
    if quiet_ok:
        for it in items:
            name = it["name"]
            pixels = int(it["width"]) * int(it["height"])
            for s0 in it["streams"]:
                lay, pol = s0["layout"], s0["policy"]
                row = OrderedDict(
                    name=name, group=it["group"], category=it["category"],
                    width=it["width"], height=it["height"], pixels=pixels,
                    layout=lay, policy=pol, bpp=round(s0["bpp"], 6))
                bpp = s0["bpp"]
                row["in_6_7"] = int(BAND_LO <= bpp <= BAND_HI)
                qs = []
                for r in [1, 2, 3]:
                    s = quiet_index[(r, name, lay, pol)]
                    d = s["decode"]
                    ns = [float(x) for x in d["samples_ns"]]
                    med = median(ns)
                    p95 = percentile(ns, 0.95)
                    mpps = pixels / (med * 1e-9) / 1e6
                    qs.append(mpps)
                    row[f"quiet_r{r}_median_us"] = round(med / 1000.0, 3)
                    row[f"quiet_r{r}_p95_us"] = round(p95 / 1000.0, 3)
                    row[f"quiet_r{r}_mpps"] = round(mpps, 2)
                row["quiet_rounds_ge2g"] = sum(1 for x in qs if x >= SPEED_FLOOR)
                row["quiet_all_rounds_ge2g"] = int(row["quiet_rounds_ge2g"] == 3)
                row["quiet_median_round_mpps"] = round(median(qs), 2)
                row["quiet_min_round_mpps"] = round(min(qs), 2)
                row["quiet_max_round_mpps"] = round(max(qs), 2)
                row["quiet_meets"] = int(bool(row["in_6_7"]) and bool(row["quiet_all_rounds_ge2g"]))
                quiet_rows.append(row)
                quiet_by[(name, lay, pol)] = row
        write_csv(R / "quiet_throughput.csv", quiet_rows)

        quiet_criterion = {
            "definition": "same 6.0 <= bpp <= 7.0 (32 B header included) AND median decode MP/s >= 2000 in each of 3 quiet rounds (25 samples, CPU3)",
            "by_policy": {}, "by_policy_layout": {},
        }
        for pol in POLICIES:
            qrs = [r for r in quiet_rows if r["policy"] == pol]
            quiet_criterion["by_policy"][pol] = {
                "streams": len(qrs),
                "in_6_7": sum(int(r["in_6_7"]) for r in qrs),
                "all_rounds_ge2g": sum(int(r["quiet_all_rounds_ge2g"]) for r in qrs),
                "any_round_ge2g": sum(1 for r in qrs if int(r["quiet_rounds_ge2g"]) > 0),
                "meets_both": sum(int(r["quiet_meets"]) for r in qrs),
                "meet_list": [{"name": r["name"], "layout": r["layout"], "bpp": r["bpp"],
                               "mpps": [r["quiet_r1_mpps"], r["quiet_r2_mpps"], r["quiet_r3_mpps"]]}
                              for r in qrs if r["quiet_meets"]],
                "in_band_speed_fail": [{"name": r["name"], "layout": r["layout"], "bpp": r["bpp"],
                                        "mpps": [r["quiet_r1_mpps"], r["quiet_r2_mpps"], r["quiet_r3_mpps"]]}
                                       for r in qrs if r["in_6_7"] and not r["quiet_all_rounds_ge2g"]],
                "all_rounds_ge2g_list": [{"name": r["name"], "layout": r["layout"], "bpp": r["bpp"],
                                          "mpps": [r["quiet_r1_mpps"], r["quiet_r2_mpps"], r["quiet_r3_mpps"]]}
                                         for r in qrs if r["quiet_all_rounds_ge2g"]],
            }
            for lay in LAYOUTS:
                qrs2 = [r for r in qrs if r["layout"] == lay]
                quiet_criterion["by_policy_layout"][f"{pol}/{lay}"] = {
                    "streams": len(qrs2),
                    "in_6_7": sum(int(r["in_6_7"]) for r in qrs2),
                    "all_rounds_ge2g": sum(int(r["quiet_all_rounds_ge2g"]) for r in qrs2),
                    "meets_both": sum(int(r["quiet_meets"]) for r in qrs2),
                }
        for kind, scope, names in scopes:
            sel_items = [next(x for x in items if x["name"] == n) for n in names]
            pixels = sum(int(x["width"]) * int(x["height"]) for x in sel_items)
            for lay in LAYOUTS:
                for pol in POLICIES:
                    qrows = [quiet_by[(x["name"], lay, pol)] for x in sel_items]
                    row = OrderedDict(
                        scope_kind=kind, scope=scope, layout=lay, policy=pol,
                        n_items=len(sel_items), pixels=pixels,
                        weighted_bpp=round(8.0 * sum(int(stream_by[(x["name"], lay, pol)]["stream_bytes"]) for x in sel_items) / pixels, 6))
                    for r in [1, 2, 3]:
                        wmpps = pixels / sum(float(x[f"quiet_r{r}_median_us"]) * 1000.0 for x in qrows) * 1000.0
                        mm = [float(x[f"quiet_r{r}_mpps"]) for x in qrows]
                        row[f"quiet_weighted_mpps_r{r}"] = round(wmpps, 2)
                        row[f"quiet_median_item_mpps_r{r}"] = round(median(mm), 2)
                        row[f"quiet_items_ge2g_r{r}"] = sum(1 for x in mm if x >= SPEED_FLOOR)
                    row["quiet_items_all_rounds_ge2g"] = sum(int(x["quiet_all_rounds_ge2g"]) for x in qrows)
                    row["quiet_items_in_6_7"] = sum(int(x["in_6_7"]) for x in qrows)
                    row["quiet_items_meet_criterion"] = sum(int(x["quiet_meets"]) for x in qrows)
                    quiet_group_rows.append(row)
        write_csv(R / "quiet_group_summary.csv", quiet_group_rows)
        for name in item_names:
            it = next(x for x in items if x["name"] == name)
            for lay in LAYOUTS:
                ratios = [quiet_by[(name, lay, "2_4_5")][f"quiet_r{r}_mpps"] / quiet_by[(name, lay, "2_4")][f"quiet_r{r}_mpps"] for r in [1, 2, 3]]
                quiet_cmp_rows.append(OrderedDict(
                    name=name, group=it["group"], category=it["category"], layout=lay,
                    quiet_ratio_r1=round(ratios[0], 4), quiet_ratio_r2=round(ratios[1], 4), quiet_ratio_r3=round(ratios[2], 4),
                    quiet_median_ratio=round(median(ratios), 4),
                    quiet_all_rounds_slower=int(all(x < 1.0 for x in ratios)),
                    quiet_all_rounds_faster=int(all(x > 1.0 for x in ratios)),
                ))
        write_csv(R / "quiet_comparison_2_4_5_vs_2_4.csv", quiet_cmp_rows)
        quiet_summary = {
            "available": True,
            "rounds": [{"round": j["round"], "samples": j["samples"], "warmup": j["warmup"],
                        "loadavg_start": j["loadavg_start"], "loadavg_end": j["loadavg_end"],
                        "verification": j.get("verification")} for j in quiet_rounds],
            "criterion": quiet_criterion,
            "comparison": {
                "streams": len(quiet_cmp_rows),
                "slower_all_rounds": sum(r["quiet_all_rounds_slower"] for r in quiet_cmp_rows),
                "faster_all_rounds": sum(r["quiet_all_rounds_faster"] for r in quiet_cmp_rows),
                "mixed": sum(1 for r in quiet_cmp_rows if not r["quiet_all_rounds_slower"] and not r["quiet_all_rounds_faster"]),
                "median_ratio": round(median(float(r["quiet_median_ratio"]) for r in quiet_cmp_rows), 4),
            },
        }

    # ---------------------------------------------------------- criterion JSON
    criterion = {"definition": "6.0 <= bpp <= 7.0 (32 B header included) AND median decode MP/s >= 2000 in each of the 3 rounds (25 samples each, CPU3)", "by_policy": {}, "by_policy_layout": {}}
    for pol in POLICIES:
        prs = [r for r in thr_rows if r["policy"] == pol]
        criterion["by_policy"][pol] = {
            "streams": len(prs),
            "in_6_7": sum(int(r["in_6_7"]) for r in prs),
            "all_rounds_ge2g": sum(int(r["all_rounds_ge2g"]) for r in prs),
            "any_round_ge2g": sum(1 for r in prs if int(r["rounds_ge2g"]) > 0),
            "meets_both": sum(int(r["meets_6_7_and_all_rounds_ge2g"]) for r in prs),
            "meet_list": [{"name": r["name"], "layout": r["layout"], "bpp": r["bpp"],
                           "mpps": [r["round1_mpps"], r["round2_mpps"], r["round3_mpps"]]}
                          for r in prs if r["meets_6_7_and_all_rounds_ge2g"]],
            "in_band_speed_fail": [{"name": r["name"], "layout": r["layout"], "bpp": r["bpp"],
                                    "mpps": [r["round1_mpps"], r["round2_mpps"], r["round3_mpps"]]}
                                   for r in prs if r["in_6_7"] and not r["all_rounds_ge2g"]],
            "above_7_speed_ok": [{"name": r["name"], "layout": r["layout"], "bpp": r["bpp"],
                                  "mpps": [r["round1_mpps"], r["round2_mpps"], r["round3_mpps"]]}
                                 for r in prs if r["bpp"] > BAND_HI and r["all_rounds_ge2g"]],
            "below_6_speed_ok": [{"name": r["name"], "layout": r["layout"], "bpp": r["bpp"],
                                  "mpps": [r["round1_mpps"], r["round2_mpps"], r["round3_mpps"]]}
                                 for r in prs if r["bpp"] < BAND_LO and r["all_rounds_ge2g"]],
            "any_round_ge2g_list": [{"name": r["name"], "layout": r["layout"], "bpp": r["bpp"],
                                     "rounds_ge2g": r["rounds_ge2g"],
                                     "mpps": [r["round1_mpps"], r["round2_mpps"], r["round3_mpps"]]}
                                    for r in prs if int(r["rounds_ge2g"]) > 0],
        }
        for lay in LAYOUTS:
            prs2 = [r for r in prs if r["layout"] == lay]
            criterion["by_policy_layout"][f"{pol}/{lay}"] = {
                "streams": len(prs2),
                "in_6_7": sum(int(r["in_6_7"]) for r in prs2),
                "all_rounds_ge2g": sum(int(r["all_rounds_ge2g"]) for r in prs2),
                "meets_both": sum(int(r["meets_6_7_and_all_rounds_ge2g"]) for r in prs2),
            }

    # ------------------------------------------------------- alpha diagnostics
    alpha_diag = None
    alpha_file = R / "bench_alpha_diag_round1.json"
    alpha_summary_rows = []
    if alpha_file.exists():
        aj = json.loads(alpha_file.read_text(encoding="utf-8"))
        if not aj.get("diagnostic_flattened_alpha"):
            raise SystemExit("alpha diag file is not marked diagnostic_flattened_alpha")
        arows = []
        for it in aj["items"]:
            if not it.get("has_alpha"):
                raise SystemExit("alpha diag contains non-alpha item")
            pixels = int(it["width"]) * int(it["height"])
            for s in it["streams"]:
                d = s["decode"]
                ns = [float(x) for x in d["samples_ns"]]
                med = median(ns)
                p95 = percentile(ns, 0.95)
                mpps = pixels / (med * 1e-9) / 1e6
                arows.append(OrderedDict(
                    name=it["name"], group=it["group"], category=it["category"],
                    width=it["width"], height=it["height"], pixels=pixels,
                    layout=s["layout"], policy=s["policy"], bpp=round(s["bpp"], 6),
                    band=band_of(s["bpp"]), in_6_7=int(BAND_LO <= s["bpp"] <= BAND_HI),
                    median_us=round(med / 1000.0, 3), p95_us=round(p95 / 1000.0, 3),
                    mpps=round(mpps, 2), rounds=1, samples=len(ns),
                    full_blocks=s["tags"]["full_blocks"], run=s["tags"]["run"], t2=s["tags"]["t2"],
                    t3=s["tags"]["t3"], t4=s["tags"]["t4"], t5=s["tags"]["t5"], t6=s["tags"]["t6"],
                    raw=s["tags"]["raw"], tail_blocks=s["tags"]["tail_blocks"],
                    tail_samples=s["tags"]["tail_samples"],
                    diagnostic_flattened_alpha=True,
                    note="MEASURED ON RGB24/I420/NV12 FLATTENED OVER RGB(32,36,43); alpha channel dropped; not an alpha/lossless result",
                ))
        write_csv(R / "alpha_diag_throughput.csv", arows)
        ascopes = [
            ("all_alpha_flattened", [it["name"] for it in aj["items"]]),
            ("real_system_asset", [it["name"] for it in aj["items"] if it["group"] == "real_system_asset"]),
            ("synthetic_alpha", [it["name"] for it in aj["items"] if it["group"] == "synthetic"]),
        ]
        for scope, names in ascopes:
            for lay in LAYOUTS:
                for pol in POLICIES:
                    sel = [r for r in arows if r["name"] in names and r["layout"] == lay and r["policy"] == pol]
                    pixels = sum(int(x["pixels"]) for x in sel)
                    bpps = [float(x["bpp"]) for x in sel]
                    mm = [float(x["mpps"]) for x in sel]
                    wmpps = pixels / sum(float(x["median_us"]) * 1000.0 for x in sel) * 1000.0
                    alpha_summary_rows.append(OrderedDict(
                        scope=scope, layout=lay, policy=pol, n_items=len(sel), pixels=pixels,
                        weighted_bpp=round(8.0 * sum(int(x["pixels"]) * float(x["bpp"]) / 8.0 for x in sel) / pixels, 6) if pixels else 0,
                        median_item_bpp=round(median(bpps), 6), min_item_bpp=round(min(bpps), 6), max_item_bpp=round(max(bpps), 6),
                        weighted_mpps=round(wmpps, 2), median_item_mpps=round(median(mm), 2),
                        items_in_6_7=sum(int(x["in_6_7"]) for x in sel),
                        diagnostic_flattened_alpha=True,
                    ))
        write_csv(R / "alpha_diag_group_summary.csv", alpha_summary_rows)
        alpha_diag = {
            "covered": False,
            "codec_supports_alpha": False,
            "opaque_alpha_items_excluded": verification["alpha_items_excluded"],
            "alpha_item_names": [it["name"] for it in aj["items"]],
            "diagnostic_flattened_alpha": True,
            "diagnostic_note": "Only the already-flattened RGB24/I420/NV12 raw files were measured (alpha dropped). NOT alpha lossless coverage; use only as a diagnostic appendix.",
            "diagnostic_rounds": 1, "diagnostic_samples_per_stream": 25,
            "diagnostic_streams": len(arows),
            "diagnostic_streams_verified_per_sample": aj["verification"]["samples_verified_total"],
            "diagnostic_loadavg_start": aj["loadavg_start"], "diagnostic_loadavg_end": aj["loadavg_end"],
        }

    # --------------------------------------------------------------- summary.json
    comparison_summary = {
        "streams": len(cmp_rows),
        "streams_with_bpp_gain": sum(1 for r in cmp_rows if r["bytes_saved"] > 0),
        "streams_no_bpp_gain": sum(1 for r in cmp_rows if r["bytes_saved"] == 0),
        "streams_bpp_regression": sum(1 for r in cmp_rows if r["bytes_saved"] < 0),
        "total_bytes_saved": sum(r["bytes_saved"] for r in cmp_rows),
        "savings_equals_6xT5_all": all(r["savings_equals_6xT5"] for r in cmp_rows),
        "total_t5_count": sum(r["t5_count"] for r in cmp_rows),
        "slower_all_rounds": sum(r["all_rounds_slower"] for r in cmp_rows),
        "faster_all_rounds": sum(r["all_rounds_faster"] for r in cmp_rows),
        "mixed_speed": sum(1 for r in cmp_rows if r["speed_direction"] == "mixed"),
        "speed_ratio_min": min(r["median_ratio"] for r in cmp_rows),
        "speed_ratio_max": max(r["median_ratio"] for r in cmp_rows),
        "speed_ratio_median": round(median([r["median_ratio"] for r in cmp_rows]), 4),
        "meet_2_4": sum(r["meet_2_4"] for r in cmp_rows),
        "meet_2_4_5": sum(r["meet_2_4_5"] for r in cmp_rows),
    }
    summary = {
        "tool": "summarize_bench.py",
        "schema": 1,
        "corpus": json.loads((R / "corpus_rebuild_check.json").read_text(encoding="utf-8")) if (R / "corpus_rebuild_check.json").exists() else None,
        "verification": {k: verification.get(k) for k in [
            "checks_total", "failures", "all_ok", "streams", "items_total", "items_opaque",
            "alpha_items_excluded", "nv12_i420_stream_equality_checks", "nv12_i420_stream_equality_failures"]},
        "rounds": [{"round": j["round"], "samples": j["samples"], "warmup": j["warmup"],
                    "cpu_requested": j["cpu_requested"], "pinned_cpu": j["pinned_cpu"],
                    "loadavg_start": j["loadavg_start"], "loadavg_end": j["loadavg_end"],
                    "verification": j.get("verification"), "compiler": j.get("compiler"),
                    "build_flags": j.get("build_flags"), "qnl_simd_layout": j.get("qnl_simd_layout")}
                   for j in rounds],
        "item_loadavg": [{"name": it["name"], "before": it.get("loadavg_before"), "after": it.get("loadavg_after")}
                         for it in rounds[0]["items"]],
        "model_crosscheck": {
            "comparisons": model_cmp + tail_cmp,
            "model_comparisons": model_cmp,
            "tail_comparisons": tail_cmp,
            "mismatches": len(model_mism), "tail_mismatches": len(tail_mism),
            "mismatch_list": model_mism[:20], "tail_mismatch_list": tail_mism[:20],
            "note": "Each of 132 streams: payload bytes, RUN/T2..T6/RAW, T7==0, bpp_32h vs corpus tiers.csv 2_4 / 2_4_5; tail blocks/samples vs baseline.csv tails (NV12 shares I420 model). Actual payload must equal model bytes and actual counts equal model counts.",
        },
        "recompute_check": {"comparisons": recompute_cmp, "mismatches": len(recompute_mism),
                            "mismatch_list": recompute_mism[:10]},
        "criterion": criterion,
        "comparison_2_4_5_vs_2_4": comparison_summary,
        "quiet_retest": quiet_summary,
        "alpha": alpha_diag if alpha_diag is not None else {"covered": False, "codec_supports_alpha": False},
    }
    (R / "summary.json").write_text(json.dumps(summary, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")

    # ---------------------------------------------------------------- summary.md
    L = []
    A = L.append
    A("# corpus-bench 自动汇总（37 项扩展语料 · {2,4}/{2,4,5} 同实现）")
    A("")
    A("本文件由 `summarize_bench.py` 生成；权威叙述见 `REPORT.md`。全部 bpp 含 32 B 头；")
    A("吞吐为 SIMD 解码、25 样本/轮的中位耗时折算，P95 为 25 个单次耗时线性插值 95 分位。")
    A("")
    A("## 0. 环境与轮次")
    A("")
    A("| round | samples | warmup | pinned CPU | loadavg start | loadavg end |")
    A("|---:|---:|---:|---:|---|---|")
    for j in rounds:
        A(f"| {j['round']} | {j['samples']} | {j['warmup']} | {j['pinned_cpu']} | {j['loadavg_start']} | {j['loadavg_end']} |")
    A("")
    A(f"- 编译器：`{rounds[0].get('compiler')}`；build flags：`{rounds[0].get('build_flags')}`；QNL_SIMD_LAYOUT={rounds[0].get('qnl_simd_layout')}")
    A(f"- 正确性：`checks_total={verification['checks_total']}`，`failures={verification['failures']}`，`all_ok={verification['all_ok']}`，"
      f"streams={verification['streams']}，NV12↔I420 码流相等 {verification['nv12_i420_stream_equality_checks'] - verification['nv12_i420_stream_equality_failures']}/{verification['nv12_i420_stream_equality_checks']}")
    A(f"- E2b 模型交叉核对：{model_cmp + tail_cmp} 项比较（{model_cmp} 模型字段 + {tail_cmp} 尾块字段），不匹配 {len(model_mism)} / {len(tail_mism)}")
    A(f"- C++↔Python 中位数/MP·s⁻¹ 重算核对：{recompute_cmp} 项，不匹配 {len(recompute_mism)}")
    A("")
    A("## A. 判据计数（6–7 bpp 且三轮均 ≥2000 MP/s）")
    A("")
    A("| policy | layout | streams | in 6–7 bpp | 三轮均≥2G | 同时满足 |")
    A("|---|---|---:|---:|---:|---:|")
    for pol in POLICIES:
        for lay in LAYOUTS + ["all"]:
            if lay == "all":
                v = criterion["by_policy"][pol]
            else:
                v = criterion["by_policy_layout"][f"{pol}/{lay}"]
            A(f"| {pol} | {lay} | {v['streams']} | {v['in_6_7']} | {v['all_rounds_ge2g']} | {v['meets_both']} |")
    A("")
    for pol in POLICIES:
        A(f"- **{pol} 同时满足判据的流：** " + (", ".join(f"`{x['name']}/{x['layout']}` ({fmt(x['bpp'],3)} bpp; " + "/".join(fmt(y,0) for y in x['mpps']) + " MP/s)" for x in criterion["by_policy"][pol]["meet_list"]) or "无"))
    A("")
    A("## B. 分组汇总（bpp、加权 MP/s、判据计数）")
    A("")
    scope_order = ["all_opaque", "real_wallpaper", "real_wallpaper_excl_flat", "real_screenshot", "synthetic"] + cats
    for lay in LAYOUTS:
        for pol in POLICIES:
            A(f"### {lay} · {pol}")
            A("")
            A("| scope | n | 加权 bpp | 中位 bpp (min–max) | 参考 QOI/QOY 加权 bpp | R1 / R2 / R3 加权 MP/s | 中位项 MP/s R1/R2/R3 | 项三轮≥2G | 项在6–7 | 项达标 |")
            A("|---|---:|---:|---|---:|---|---|---:|---:|---:|")
            for kind, scope, names in scopes:
                row = next(r for r in group_rows if r["scope_kind"] == kind and r["scope"] == scope and r["layout"] == lay and r["policy"] == pol)
                A(f"| {scope} | {row['n_items']} | {fmt(row['weighted_bpp'],4)} | {fmt(row['median_item_bpp'],4)} ({fmt(row['min_item_bpp'],3)}–{fmt(row['max_item_bpp'],3)}) | "
                  f"{row['weighted_ref_bpp']:.4f} | {row['weighted_mpps_r1']:.0f} / {row['weighted_mpps_r2']:.0f} / {row['weighted_mpps_r3']:.0f} | "
                  f"{row['median_item_mpps_r1']:.0f} / {row['median_item_mpps_r2']:.0f} / {row['median_item_mpps_r3']:.0f} | "
                  f"{row['items_all_rounds_ge2g']}/{row['n_items']} | {row['items_in_6_7']}/{row['n_items']} | {row['items_meet_criterion']}/{row['n_items']} |")
            A("")
    A("## C. 逐项吞吐与 bpp（不透明 22 项 × 3 布局）")
    A("")
    for lay in LAYOUTS:
        for pol in POLICIES:
            A(f"### {lay} · {pol}")
            A("")
            A("| item | category | bpp | QOI/QOY bpp | R1 MP/s (P95 µs) | R2 MP/s (P95 µs) | R3 MP/s (P95 µs) | ≥2G 轮数 | 判据 |")
            A("|---|---|---:|---:|---|---|---|---:|---|")
            for it in items:
                row = thr_by[(it["name"], lay, pol)]
                sr = stream_by[(it["name"], lay, pol)]
                A(f"| {it['name']} | {it['category']} | {fmt(row['bpp'],4)} | {sr['ref_codec_bpp']:.4f} | "
                  f"{row['round1_mpps']:.0f} ({row['round1_p95_us']:.0f}) | {row['round2_mpps']:.0f} ({row['round2_p95_us']:.0f}) | {row['round3_mpps']:.0f} ({row['round3_p95_us']:.0f}) | "
                  f"{row['rounds_ge2g']}/3 | {row['verdict']} |")
            A("")
    A("## D. {2,4,5} 相对 {2,4}：码率收益与速度比")
    A("")
    A("Δbpp 为负=更小；速度比 = 2_4_5 / 2_4 的同轮中位 MP/s 比，<1 表示更慢。")
    A("")
    for lay in LAYOUTS:
        A(f"### {lay}")
        A("")
        A("| item | bpp 2_4 → 2_4_5 | Δbpp | 节省字节 | T5 块数 | 速度比 R1/R2/R3 | 中位速度比 | 2_4 达标 | 2_4_5 达标 |")
        A("|---|---:|---:|---:|---:|---|---:|---:|---:|")
        for r in cmp_rows:
            if r["layout"] != lay:
                continue
            A(f"| {r['name']} | {r['bpp_2_4']:.4f} → {r['bpp_2_4_5']:.4f} | {r['delta_bpp']:+.4f} ({r['delta_pct']:+.2f}%) | {r['bytes_saved']} | {r['t5_count']} | "
              f"{r['ratio_r1']:.3f}/{r['ratio_r2']:.3f}/{r['ratio_r3']:.3f} | {r['median_ratio']:.3f} | {'是' if r['meet_2_4'] else '否'} | {'是' if r['meet_2_4_5'] else '否'} |")
        A("")
    A("## E. 尾块 / 奇尺寸覆盖")
    A("")
    A("| item | W×H | layout | tails (blocks/samples) | 2_4 全块 RUN/T2/T4/RAW | 2_4_5 全块 RUN/T2/T4/T5/RAW | 模型一致 |")
    A("|---|---|---|---:|---|---|---|")
    for it in items:
        for lay in LAYOUTS:
            s0 = stream_by[(it["name"], lay, "2_4")]
            s5 = stream_by[(it["name"], lay, "2_4_5")]
            if s0["tail_blocks"] == 0 and (int(it["width"]) % 2 == 0 and int(it["height"]) % 2 == 0):
                continue
            A(f"| {it['name']} | {it['width']}×{it['height']} | {lay} | {s0['tail_blocks']}/{s0['tail_samples']} | "
              f"{s0['run']}/{s0['t2']}/{s0['t4']}/{s0['raw']} | {s5['run']}/{s5['t2']}/{s5['t4']}/{s5['t5']}/{s5['raw']} | "
              f"{'是' if s0['model_match_all'] and s5['model_match_all'] else '否'} |")
    A("")
    A("## F. Alpha 诊断附录（仅扁平化 RGB24/I420/NV12；**不是 alpha 编码覆盖**）")
    A("")
    if alpha_diag and alpha_summary_rows:
        A("lean 编解码固定 alpha=0，15 个带 alpha 项的 RGBA32 均**未测试/未支持**。下表仅把语料中已扁平化到 RGB(32,36,43) 的 RGB24/I420/NV12 文件当作普通输入，单轮 25 样本、CPU3；不能当作带 alpha 的无损结果。")
        A("")
        A("| scope | layout | policy | n | 加权 bpp | 中位 bpp (min–max) | 加权 MP/s | 中位项 MP/s | 项在6–7 |")
        A("|---|---|---|---:|---:|---|---:|---:|---:|")
        for r in alpha_summary_rows:
            A(f"| {r['scope']} | {r['layout']} | {r['policy']} | {r['n_items']} | {fmt(r['weighted_bpp'],4)} | {fmt(r['median_item_bpp'],4)} ({fmt(r['min_item_bpp'],3)}–{fmt(r['max_item_bpp'],3)}) | "
              f"{r['weighted_mpps']:.0f} | {r['median_item_mpps']:.0f} | {r['items_in_6_7']}/{r['n_items']} |")
        A("")
    else:
        A("（未生成 alpha 诊断文件）")
    A("")
    A("## G. 低负载补充复测（补充；同一工作负载、CPU3、25 样本×3 轮；启动 loadavg 0.69，随后 2.1–2.2）")
    A("")
    if quiet_ok:
        A("| quiet round | samples | warmup | loadavg start | loadavg end |")
        A("|---:|---:|---:|---|---|")
        for j in quiet_rounds:
            A(f"| {j['round']} | {j['samples']} | {j['warmup']} | {j['loadavg_start']} | {j['loadavg_end']} |")
        A("")
        A("| policy | layout | streams | in 6–7 bpp | 三轮均≥2G | 任一轮≥2G | 同时满足 |")
        A("|---|---|---:|---:|---:|---:|---:|")
        for pol in POLICIES:
            for lay in LAYOUTS + ["all"]:
                v = quiet_criterion["by_policy"][pol] if lay == "all" else quiet_criterion["by_policy_layout"][f"{pol}/{lay}"]
                anyq = sum(1 for r in quiet_rows if r["policy"] == pol and (lay == "all" or r["layout"] == lay) and int(r["quiet_rounds_ge2g"]) > 0)
                A(f"| {pol} | {lay} | {v['streams']} | {v['in_6_7']} | {v['all_rounds_ge2g']} | {anyq} | {v['meets_both']} |")
        A("")
        for pol in POLICIES:
            A(f"- **quiet {pol} 同时满足判据的流：** " + (", ".join(f"`{x['name']}/{x['layout']}` ({fmt(x['bpp'],3)} bpp; " + "/".join(fmt(y,0) for y in x['mpps']) + " MP/s)" for x in quiet_criterion["by_policy"][pol]["meet_list"]) or "无"))
        A("")
        A(f"- quiet 速度比（2_4_5 / 2_4）：三轮均慢 {quiet_summary['comparison']['slower_all_rounds']}/{len(quiet_cmp_rows)}，三轮均快 {quiet_summary['comparison']['faster_all_rounds']}/{len(quiet_cmp_rows)}，混合 {quiet_summary['comparison']['mixed']}/{len(quiet_cmp_rows)}；逐项中位速度比的中位数 {quiet_summary['comparison']['median_ratio']}。")
        A("- 完整逐项 quiet 数据见 `results/quiet_throughput.csv`、`results/quiet_group_summary.csv`、`results/quiet_comparison_2_4_5_vs_2_4.csv`。")
        A("")
        A("### i420 · {2,4,5} 低负载逐项")
        A("")
        A("| item | bpp | quiet R1 MP/s (P95 µs) | quiet R2 MP/s (P95 µs) | quiet R3 MP/s (P95 µs) | ≥2G 轮数 | quiet 达标 |")
        A("|---|---:|---|---|---|---:|---|")
        for it in items:
            q = quiet_by[(it["name"], "i420", "2_4_5")]
            A(f"| {it['name']} | {fmt(q['bpp'],6)} | {q['quiet_r1_mpps']:.2f} ({q['quiet_r1_p95_us']:.2f}) | {q['quiet_r2_mpps']:.2f} ({q['quiet_r2_p95_us']:.2f}) | {q['quiet_r3_mpps']:.2f} ({q['quiet_r3_p95_us']:.2f}) | {q['quiet_rounds_ge2g']}/3 | {'是' if q['quiet_meets'] else '否'} |")
        A("")
    else:
        A("（未运行低负载补充复测，无 quiet_round*.json）")
    A("")
    (R / "summary.md").write_text("\n".join(L) + "\n", encoding="utf-8")

    print(f"[summarize] streams={len(streams_rows)} throughput={len(thr_rows)} comparisons={len(cmp_rows)} groups={len(group_rows)}")
    print(f"[summarize] model_cmp={model_cmp} mismatches={len(model_mism)} tail_cmp={tail_cmp} tail_mismatches={len(tail_mism)} recompute_cmp={recompute_cmp} recompute_mismatches={len(recompute_mism)}")
    print("[summarize] criterion 2_4:", {k: v for k, v in criterion["by_policy"]["2_4"].items() if not isinstance(v, list)})
    print("[summarize] criterion 2_4_5:", {k: v for k, v in criterion["by_policy"]["2_4_5"].items() if not isinstance(v, list)})
    print("[summarize] comparison summary:", comparison_summary)
    if model_mism or tail_mism or recompute_mism or not verification["all_ok"]:
        print("[summarize] WARNING: mismatches exist; see summary.json")
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
