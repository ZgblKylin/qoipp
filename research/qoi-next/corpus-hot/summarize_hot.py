#!/usr/bin/env python3
"""Aggregate corpus-hot (round 5 lean-hot) outputs into CSV/JSON summaries.

Inputs (read-only):
  research/qoi-next/corpus-hot/results/verification.json
  research/qoi-next/corpus-hot/results/bench_round{1,2,3}.json
  research/qoi-next/corpus-hot/results/quiet_round{1,2,3}.json (optional)
  research/qoi-next/corpus/results/{inventory,baseline,tiers}.csv
  research/qoi-next/corpus-bench/results/{throughput,streams,comparison_2_4_5_vs_2_4}.csv (old cold lean)
Outputs (written under --results):
  streams.csv, throughput.csv, hot_vs_cold.csv, comparison_2_4_5_vs_2_4.csv,
  group_summary.csv, group_changes.csv, group_comparison_2_4_5_vs_2_4.csv,
  criterion.csv, quiet_throughput.csv, quiet_group_summary.csv, quiet_criterion.csv,
  summary.json, summary.md
"""
import argparse
import csv
import json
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


def r6(x):
    if x is None:
        return ""
    try:
        v = float(x)
    except (TypeError, ValueError):
        return ""
    if v < 0:
        return ""
    return round(v, 6)


def valid_num(x):
    if x is None or x == "":
        return False
    try:
        return float(x) >= 0
    except (TypeError, ValueError):
        return False


def any_num(x):
    if x is None or x == "":
        return False
    try:
        float(x)
        return True
    except (TypeError, ValueError):
        return False


def direction(rs):
    if all(x > 1.0 for x in rs):
        return "faster_all_rounds"
    if all(x < 1.0 for x in rs):
        return "slower_all_rounds"
    return "mixed"


def first_load(s):
    try:
        return float(str(s).split()[0])
    except (ValueError, IndexError):
        return None


def wmpps(rows, r, prefix=""):
    col = f"{prefix}round{r}_mpps"
    return sum(float(x["pixels"]) for x in rows) / sum(float(x["pixels"]) / float(x[col]) for x in rows)


def build_criterion(rows, definition):
    out = {"definition": definition, "by_policy": {}, "by_policy_layout": {}}
    for pol in POLICIES:
        prs = [r for r in rows if r["policy"] == pol]
        out["by_policy"][pol] = _crit_for(prs)
        for lay in LAYOUTS:
            out["by_policy_layout"][f"{pol}/{lay}"] = _crit_for([r for r in prs if r["layout"] == lay])
    return out


def _crit_for(prs):
    def entry(r, with_rounds=False):
        e = {"name": r["name"], "group": r["group"], "category": r["category"],
             "layout": r["layout"], "bpp": r["bpp"],
             "mpps": [r["round1_mpps"], r["round2_mpps"], r["round3_mpps"]]}
        if with_rounds:
            e["rounds_ge2g"] = r["rounds_ge2g"]
        return e
    return {
        "streams": len(prs),
        "in_6_7": sum(int(r["in_6_7"]) for r in prs),
        "all_rounds_ge2g": sum(int(r["all_rounds_ge2g"]) for r in prs),
        "any_round_ge2g": sum(1 for r in prs if int(r["rounds_ge2g"]) > 0),
        "meets_both": sum(int(r["meets_6_7_and_all_rounds_ge2g"]) for r in prs),
        "meet_list": [entry(r) for r in prs if r["meets_6_7_and_all_rounds_ge2g"]],
        "in_band_speed_fail": [entry(r) for r in prs if r["in_6_7"] and not r["all_rounds_ge2g"]],
        "above_7_speed_ok": [entry(r) for r in prs if r["bpp"] > BAND_HI and r["all_rounds_ge2g"]],
        "below_6_speed_ok": [entry(r) for r in prs if r["bpp"] < BAND_LO and r["all_rounds_ge2g"]],
        "in_band_list": [entry(r) for r in prs if r["in_6_7"]],
        "all_rounds_ge2g_list": [entry(r) for r in prs if r["all_rounds_ge2g"]],
        "any_round_ge2g_list": [entry(r, True) for r in prs if int(r["rounds_ge2g"]) > 0],
    }


def build_scopes(items):
    item_by = {it["name"]: it for it in items}
    names = [it["name"] for it in items]

    def pix(n):
        return int(item_by[n]["width"]) * int(item_by[n]["height"])

    scopes = [("group", "all_opaque", list(names))]
    for g in ["real_wallpaper", "real_screenshot", "synthetic"]:
        scopes.append(("group", g, [n for n in names if item_by[n]["group"] == g]))
    scopes.append(("group", "real_wallpaper_excl_flat",
                   [n for n in names if item_by[n]["group"] == "real_wallpaper"
                    and item_by[n]["category"] != "flat_color"]))
    real4k = [n for n in names if item_by[n]["group"].startswith("real") and pix(n) >= 8000000]
    # 420 fast path requires W % 32 == 0 and H even (decoder line: if ((W % 32u == 0u) && ((H & 1u) == 0u))).
    # Note: syn_chart_vector 1200x800 is even but 1200 % 32 == 16, so it also takes the generic 420 path.
    nonfast = [n for n in names if not (int(item_by[n]["width"]) % 32 == 0 and int(item_by[n]["height"]) % 2 == 0)]
    odd_dim = [n for n in names if (int(item_by[n]["width"]) % 2 == 1 or int(item_by[n]["height"]) % 2 == 1)]
    scopes += [
        ("focus", "real_4k", real4k),
        ("focus", "real_4k_fast_path", [n for n in real4k if n not in nonfast]),
        ("focus", "real_4k_nonfast_420", [n for n in real4k if n in nonfast]),
        ("focus", "nonfast_420", nonfast),
        ("focus", "odd_dim_420", odd_dim),
        ("focus", "even_nonfast_420", [n for n in nonfast if n not in odd_dim]),
        ("focus", "nonfast_420_non4k", [n for n in nonfast if n not in real4k]),
    ]
    cats = []
    for n in names:
        c = item_by[n]["category"]
        if c not in cats:
            cats.append(c)
    for c in cats:
        scopes.append(("category", c, [n for n in names if item_by[n]["category"] == c]))
    return scopes


def compute_throughput(rounds_list, rindex_map, old_thr):
    round_nums = [int(j["round"]) for j in rounds_list]
    items0 = rounds_list[0]["items"]
    recompute_cmp = 0
    recompute_mism = []

    def rchk(ok, detail):
        nonlocal recompute_cmp
        recompute_cmp += 1
        if not ok:
            recompute_mism.append(detail)

    out = []
    for it in items0:
        name = it["name"]
        pixels = int(it["width"]) * int(it["height"])
        for s0 in it["streams"]:
            lay, pol = s0["layout"], s0["policy"]
            input_bytes = int(s0["input_bytes"])
            hot_rounds = []
            cold_rounds = []
            for r in round_nums:
                s = rindex_map[(r, name, lay, pol)]
                for codec, key, store in [("hot", "decode", hot_rounds), ("cold", "decode_cold", cold_rounds)]:
                    d = s[key]
                    ns = [float(x) for x in d["samples_ns"]]
                    where = f"{name}/{lay}/{pol}/r{r}/{codec}"
                    rchk(len(ns) == int(d["samples"]) == 25, {"where": where, "what": "samples/samples_ns length", "n": len(ns)})
                    med = median(ns)
                    p95 = percentile(ns, 0.95)
                    mpps = pixels / (med * 1e-9) / 1e6
                    rchk(abs(med - float(d["median_ns"])) <= max(0.06, abs(float(d["median_ns"])) * 1e-6),
                         {"where": where, "what": "median_ns", "cpp": d["median_ns"], "py": med})
                    rchk(abs(p95 - float(d["p95_ns"])) <= max(0.06, abs(float(d["p95_ns"])) * 1e-6),
                         {"where": where, "what": "p95_ns", "cpp": d["p95_ns"], "py": p95})
                    rchk(abs(mpps - float(d["mpps"])) <= max(1e-3, abs(float(d["mpps"])) * 1e-5),
                         {"where": where, "what": "mpps", "cpp": d["mpps"], "py": mpps})
                    perf = bool(d.get("perf_available"))
                    rec = {"median_us": med / 1000.0, "p95_us": p95 / 1000.0,
                           "min_us": min(ns) / 1000.0, "max_us": max(ns) / 1000.0, "mpps": mpps,
                           "instr": None, "branches": None, "misses": None, "cycles": None,
                           "hw_instr": None, "hw_branches": None, "hw_misses": None, "hw_cycles": None}
                    if perf:
                        hw_instr = [float(x) for x in d["samples_hw_instr"]]
                        hw_branch = [float(x) for x in d["samples_branches"]]
                        hw_miss = [float(x) for x in d["samples_branch_misses"]]
                        hw_cyc = [float(x) for x in d["samples_hw_cycles"]]
                        mi = median(hw_instr)
                        mb = median(hw_branch)
                        mm = median(hw_miss)
                        mc = median(hw_cyc)
                        rec["hw_instr"] = mi
                        rec["hw_branches"] = mb
                        rec["hw_misses"] = mm
                        rec["hw_cycles"] = mc
                        rec["instr"] = mi / input_bytes
                        rec["branches"] = mb / input_bytes
                        rec["misses"] = mm / input_bytes
                        rec["cycles"] = mc / input_bytes
                        rchk(abs(mi - float(d["median_hw_instr"])) <= 0.11,
                             {"where": where, "what": "median_hw_instr", "cpp": d["median_hw_instr"], "py": mi})
                        rchk(abs(rec["instr"] - float(d["instr_per_input_byte"])) <= max(2e-6, 2e-6 * abs(rec["instr"])),
                             {"where": where, "what": "instr_per_input_byte", "cpp": d["instr_per_input_byte"], "py": rec["instr"]})
                        rchk(abs(mm - float(d["median_branch_misses"])) <= 0.11,
                             {"where": where, "what": "median_branch_misses", "cpp": d["median_branch_misses"], "py": mm})
                        rchk(abs(rec["misses"] - float(d["branch_misses_per_input_byte"])) <= max(2e-6, 2e-6 * abs(rec["misses"])),
                             {"where": where, "what": "branch_misses_per_input_byte", "cpp": d["branch_misses_per_input_byte"], "py": rec["misses"]})
                        rchk(abs(mb - float(d["median_branches"])) <= 0.11,
                             {"where": where, "what": "median_branches", "cpp": d["median_branches"], "py": mb})
                        rchk(abs(mc - float(d["median_hw_cycles"])) <= 0.11,
                             {"where": where, "what": "median_hw_cycles", "cpp": d["median_hw_cycles"], "py": mc})
                    store.append(rec)
            row = OrderedDict(
                name=name, group=it["group"], category=it["category"],
                width=it["width"], height=it["height"], pixels=pixels,
                layout=lay, policy=pol, bpp=round(float(s0["bpp"]), 6),
                input_bytes=input_bytes, stream_bytes=int(s0["stream_bytes"]),
                tail_blocks=int(s0["tags"]["tail_blocks"]), tail_samples=int(s0["tags"]["tail_samples"]),
            )
            bpp = float(s0["bpp"])
            row["band"] = band_of(bpp)
            row["in_6_7"] = int(BAND_LO <= bpp <= BAND_HI)
            old_row = old_thr[(name, lay, pol)]
            hm = [h["mpps"] for h in hot_rounds]
            cm = [c["mpps"] for c in cold_rounds]
            om = [float(old_row[f"round{r}_mpps"]) for r in round_nums]
            for r, h, c, o in zip(round_nums, hot_rounds, cold_rounds, om):
                row[f"round{r}_median_us"] = round(h["median_us"], 3)
                row[f"round{r}_p95_us"] = round(h["p95_us"], 3)
                row[f"round{r}_min_us"] = round(h["min_us"], 3)
                row[f"round{r}_max_us"] = round(h["max_us"], 3)
                row[f"round{r}_mpps"] = round(h["mpps"], 2)
                row[f"round{r}_instr_per_input_byte"] = r6(h["instr"])
                row[f"round{r}_branches_per_input_byte"] = r6(h["branches"])
                row[f"round{r}_branch_misses_per_input_byte"] = r6(h["misses"])
                row[f"round{r}_hw_cycles_per_input_byte"] = r6(h["cycles"])
                row[f"cold_round{r}_median_us"] = round(c["median_us"], 3)
                row[f"cold_round{r}_p95_us"] = round(c["p95_us"], 3)
                row[f"cold_round{r}_mpps"] = round(c["mpps"], 2)
                row[f"cold_round{r}_instr_per_input_byte"] = r6(c["instr"])
                row[f"cold_round{r}_branch_misses_per_input_byte"] = r6(c["misses"])
                row[f"old_round{r}_mpps"] = round(o, 2)
                row[f"old_round{r}_p95_us"] = round(float(old_row[f"round{r}_p95_us"]), 3)
            row["rounds"] = len(round_nums)
            row["rounds_ge2g"] = sum(1 for x in hm if x >= SPEED_FLOOR)
            row["all_rounds_ge2g"] = int(row["rounds_ge2g"] == len(round_nums))
            row["median_round_mpps"] = round(median(hm), 2)
            row["min_round_mpps"] = round(min(hm), 2)
            row["max_round_mpps"] = round(max(hm), 2)
            row["cold_rounds_ge2g"] = sum(1 for x in cm if x >= SPEED_FLOOR)
            row["cold_all_rounds_ge2g"] = int(row["cold_rounds_ge2g"] == len(round_nums))
            row["cold_median_round_mpps"] = round(median(cm), 2)
            row["old_rounds_ge2g"] = sum(1 for x in om if x >= SPEED_FLOOR)
            row["old_all_rounds_ge2g"] = int(row["old_rounds_ge2g"] == len(round_nums))
            row["old_median_round_mpps"] = round(median(om), 2)
            row["meets_6_7_and_all_rounds_ge2g"] = int(bool(row["in_6_7"]) and bool(row["all_rounds_ge2g"]))
            row["verdict"] = verdict_of(bool(row["in_6_7"]), bool(row["all_rounds_ge2g"]))
            ho = [h / o for h, o in zip(hm, om)]
            hc = [h / c for h, c in zip(hm, cm)]
            for r, a, b in zip(round_nums, ho, hc):
                row[f"hot_vs_old_ratio_r{r}"] = round(a, 4)
                row[f"hot_vs_cold_ratio_r{r}"] = round(b, 4)
            row["hot_vs_old_median_ratio"] = round(median(ho), 4)
            row["hot_vs_old_min_ratio"] = round(min(ho), 4)
            row["hot_vs_old_max_ratio"] = round(max(ho), 4)
            row["hot_vs_cold_median_ratio"] = round(median(hc), 4)
            row["hot_vs_cold_min_ratio"] = round(min(hc), 4)
            row["hot_vs_cold_max_ratio"] = round(max(hc), 4)
            row["hot_vs_old_direction"] = direction(ho)
            row["hot_vs_cold_direction"] = direction(hc)
            for prefix_name, arr in [("instr", [h["instr"] for h in hot_rounds]),
                                     ("branches", [h["branches"] for h in hot_rounds]),
                                     ("branch_misses", [h["misses"] for h in hot_rounds]),
                                     ("hw_cycles", [h["cycles"] for h in hot_rounds])]:
                if all(x is not None for x in arr):
                    row[f"{prefix_name}_per_input_byte_median"] = r6(median(arr))
                else:
                    row[f"{prefix_name}_per_input_byte_median"] = ""
            for prefix_name, arr in [("instr", [c["instr"] for c in cold_rounds]),
                                     ("branch_misses", [c["misses"] for c in cold_rounds])]:
                if all(x is not None for x in arr):
                    row[f"cold_{prefix_name}_per_input_byte_median"] = r6(median(arr))
                else:
                    row[f"cold_{prefix_name}_per_input_byte_median"] = ""
            hi = row["instr_per_input_byte_median"]
            ci = row["cold_instr_per_input_byte_median"]
            hmis = row["branch_misses_per_input_byte_median"]
            cmis = row["cold_branch_misses_per_input_byte_median"]
            row["instr_reduction_pct_vs_cold"] = (round((float(hi) - float(ci)) / float(ci) * 100.0, 2)
                                                   if valid_num(hi) and valid_num(ci) and float(ci) > 0 else "")
            row["branch_miss_reduction_pct_vs_cold"] = (round((float(hmis) - float(cmis)) / float(cmis) * 100.0, 2)
                                                         if valid_num(hmis) and valid_num(cmis) and float(cmis) > 0 else "")
            out.append(row)
    return out, recompute_cmp, recompute_mism


def build_group_rows(thr_rows, stream_rows, scopes, items):
    thr_by = {(r["name"], r["layout"], r["policy"]): r for r in thr_rows}
    stream_by = {(r["name"], r["layout"], r["policy"]): r for r in stream_rows}
    item_by = {it["name"]: it for it in items}
    out = []
    for kind, scope, names in scopes:
        for lay in LAYOUTS:
            for pol in POLICIES:
                sel = [item_by[n] for n in names]
                pixels = sum(int(x["width"]) * int(x["height"]) for x in sel)
                srows = [stream_by[(n, lay, pol)] for n in names]
                trows = [thr_by[(n, lay, pol)] for n in names]
                bpps = [float(x["bpp"]) for x in srows]
                ref_bpps = [float(x["ref_codec_bpp"]) for x in srows]
                e2_bpps = [float(x["baseline_e2_bpp_32h"]) for x in srows]
                row = OrderedDict(
                    scope_kind=kind, scope=scope, layout=lay, policy=pol,
                    n_items=len(sel), pixels=pixels,
                    weighted_bpp=round(8.0 * sum(int(x["stream_bytes"]) for x in srows) / pixels, 6),
                    median_item_bpp=round(median(bpps), 6),
                    min_item_bpp=round(min(bpps), 6), max_item_bpp=round(max(bpps), 6),
                    ref_codec=srows[0]["ref_codec"],
                    weighted_ref_bpp=round(8.0 * sum(int(x["ref_codec_bytes"]) for x in srows) / pixels, 6),
                    median_item_ref_bpp=round(median(ref_bpps), 6),
                    weighted_e2_base_bpp=round(8.0 * sum(int(x["baseline_e2_bytes"]) for x in srows) / pixels, 6),
                    median_item_e2_base_bpp=round(median(e2_bpps), 6),
                )
                total_input = sum(int(x["input_bytes"]) for x in trows)
                for r in [1, 2, 3]:
                    wh = wmpps(trows, r, "")
                    wc = wmpps(trows, r, "cold_")
                    wo = wmpps(trows, r, "old_")
                    mm = [float(x[f"round{r}_mpps"]) for x in trows]
                    row[f"weighted_mpps_r{r}"] = round(wh, 2)
                    row[f"median_item_mpps_r{r}"] = round(median(mm), 2)
                    row[f"min_item_mpps_r{r}"] = round(min(mm), 2)
                    row[f"max_item_mpps_r{r}"] = round(max(mm), 2)
                    row[f"items_ge2g_r{r}"] = sum(1 for x in mm if x >= SPEED_FLOOR)
                    row[f"median_item_p95_us_r{r}"] = round(median([float(x[f"round{r}_p95_us"]) for x in trows]), 2)
                    row[f"max_item_p95_us_r{r}"] = round(max(float(x[f"round{r}_p95_us"]) for x in trows), 2)
                    row[f"weighted_input_gbps_r{r}"] = round(sum(int(x["input_bytes"]) for x in trows) /
                                                            sum(float(x[f"round{r}_median_us"]) * 1000.0 for x in trows), 3)
                    hvals = [float(x[f"round{r}_instr_per_input_byte"]) for x in trows]
                    cvals = [float(x[f"cold_round{r}_instr_per_input_byte"]) for x in trows]
                    hmiss = [float(x[f"round{r}_branch_misses_per_input_byte"]) for x in trows]
                    cmiss = [float(x[f"cold_round{r}_branch_misses_per_input_byte"]) for x in trows]
                    row[f"weighted_instr_per_input_byte_r{r}"] = (
                        round(sum(hvals[i] * int(trows[i]["input_bytes"]) for i in range(len(trows))) / total_input, 6)
                        if all(valid_num(x) for x in hvals) else "")
                    row[f"cold_weighted_instr_per_input_byte_r{r}"] = (
                        round(sum(cvals[i] * int(trows[i]["input_bytes"]) for i in range(len(trows))) / total_input, 6)
                        if all(valid_num(x) for x in cvals) else "")
                    row[f"weighted_branch_misses_per_input_byte_r{r}"] = (
                        round(sum(hmiss[i] * int(trows[i]["input_bytes"]) for i in range(len(trows))) / total_input, 6)
                        if all(valid_num(x) for x in hmiss) else "")
                    row[f"cold_weighted_branch_misses_per_input_byte_r{r}"] = (
                        round(sum(cmiss[i] * int(trows[i]["input_bytes"]) for i in range(len(trows))) / total_input, 6)
                        if all(valid_num(x) for x in cmiss) else "")
                    row[f"weighted_mpps_cold_r{r}"] = round(wc, 2)
                    row[f"weighted_mpps_old_r{r}"] = round(wo, 2)
                    row[f"weighted_speedup_vs_cold_r{r}"] = round(wh / wc, 4)
                    row[f"weighted_speedup_vs_old_r{r}"] = round(wh / wo, 4)
                row["items_all_rounds_ge2g"] = sum(int(x["all_rounds_ge2g"]) for x in trows)
                row["items_in_6_7"] = sum(int(x["in_6_7"]) for x in trows)
                row["items_meet_criterion"] = sum(int(x["meets_6_7_and_all_rounds_ge2g"]) for x in trows)
                row["items_cold_all_rounds_ge2g"] = sum(int(x["cold_all_rounds_ge2g"]) for x in trows)
                row["items_old_all_rounds_ge2g"] = sum(int(x["old_all_rounds_ge2g"]) for x in trows)
                out.append(row)
    return out


def build_group_changes(thr_rows, group_rows, scopes):
    thr_by = {(r["name"], r["layout"], r["policy"]): r for r in thr_rows}
    gidx = {(r["scope_kind"], r["scope"], r["layout"], r["policy"]): r for r in group_rows}
    out = []
    for kind, scope, names in scopes:
        for lay in LAYOUTS:
            for pol in POLICIES:
                trows = [thr_by[(n, lay, pol)] for n in names]
                gr = gidx[(kind, scope, lay, pol)]
                pixels = gr["pixels"]
                row = OrderedDict(
                    scope_kind=kind, scope=scope, layout=lay, policy=pol,
                    n_items=len(names), pixels=pixels, weighted_bpp=gr["weighted_bpp"],
                )
                for r in [1, 2, 3]:
                    row[f"weighted_mpps_hot_r{r}"] = gr[f"weighted_mpps_r{r}"]
                    row[f"weighted_mpps_cold_r{r}"] = gr[f"weighted_mpps_cold_r{r}"]
                    row[f"weighted_mpps_old_r{r}"] = gr[f"weighted_mpps_old_r{r}"]
                    row[f"weighted_speedup_vs_cold_r{r}"] = gr[f"weighted_speedup_vs_cold_r{r}"]
                    row[f"weighted_speedup_vs_old_r{r}"] = gr[f"weighted_speedup_vs_old_r{r}"]
                for fam, rfields, sfields in [
                    ("cold", ["hot_vs_cold_ratio_r1", "hot_vs_cold_ratio_r2", "hot_vs_cold_ratio_r3"],
                     "hot_vs_cold_direction"),
                    ("old", ["hot_vs_old_ratio_r1", "hot_vs_old_ratio_r2", "hot_vs_old_ratio_r3"],
                     "hot_vs_old_direction")]:
                    row[f"weighted_speedup_vs_{fam}_median"] = round(
                        median([gr[f"weighted_speedup_vs_{fam}_r{r}"] for r in [1, 2, 3]]), 4)
                    row[f"items_faster_all_rounds_vs_{fam}"] = sum(1 for x in trows if x[sfields] == "faster_all_rounds")
                    row[f"items_slower_all_rounds_vs_{fam}"] = sum(1 for x in trows if x[sfields] == "slower_all_rounds")
                    row[f"items_mixed_vs_{fam}"] = sum(1 for x in trows if x[sfields] == "mixed")
                    key = "hot_vs_cold_median_ratio" if fam == "cold" else "hot_vs_old_median_ratio"
                    srt = sorted(trows, key=lambda x: float(x[key]))
                    row[f"min_item_ratio_vs_{fam}"] = srt[0][key]
                    row[f"min_item_ratio_vs_{fam}_name"] = f"{srt[0]['name']}/{srt[0]['layout']}"
                    row[f"max_item_ratio_vs_{fam}"] = srt[-1][key]
                    row[f"max_item_ratio_vs_{fam}_name"] = f"{srt[-1]['name']}/{srt[-1]['layout']}"
                pinstr = []
                pmiss = []
                for r in [1, 2, 3]:
                    hi = gr[f"weighted_instr_per_input_byte_r{r}"]
                    ci = gr[f"cold_weighted_instr_per_input_byte_r{r}"]
                    if valid_num(hi) and valid_num(ci) and float(ci) > 0:
                        pinstr.append((float(hi) - float(ci)) / float(ci) * 100.0)
                    hh = gr[f"weighted_branch_misses_per_input_byte_r{r}"]
                    ch = gr[f"cold_weighted_branch_misses_per_input_byte_r{r}"]
                    if valid_num(hh) and valid_num(ch) and float(ch) > 0:
                        pmiss.append((float(hh) - float(ch)) / float(ch) * 100.0)
                row["weighted_instr_reduction_pct_vs_cold_median"] = round(median(pinstr), 2) if pinstr else ""
                row["weighted_branch_miss_reduction_pct_vs_cold_median"] = round(median(pmiss), 2) if pmiss else ""
                row["items_all_rounds_ge2g_hot"] = gr["items_all_rounds_ge2g"]
                row["items_all_rounds_ge2g_cold"] = gr["items_cold_all_rounds_ge2g"]
                row["items_all_rounds_ge2g_old"] = gr["items_old_all_rounds_ge2g"]
                row["items_in_6_7"] = gr["items_in_6_7"]
                row["items_meet_criterion_hot"] = gr["items_meet_criterion"]
                out.append(row)
    return out


def aggregate_comparison(rows, label=""):
    if not rows:
        return None
    res = OrderedDict(label=label, n=len(rows), pixels=sum(int(r["pixels"]) for r in rows))
    for fam in ["cold", "old"]:
        hot_w = []
        ref_w = []
        for r in [1, 2, 3]:
            hot_w.append(wmpps(rows, r, ""))
            ref_w.append(wmpps(rows, r, f"{fam}_"))
        ratios_w = [hot_w[i] / ref_w[i] for i in range(3)]
        key = f"hot_vs_{fam}_median_ratio"
        srt = sorted(rows, key=lambda x: float(x[key]))

        def slim(x):
            return {"name": x["name"], "layout": x["layout"], "group": x["group"],
                    "category": x["category"], "bpp": x["bpp"],
                    "ratio": x[key], "hot_median_mpps": x["median_round_mpps"],
                    "ref_median_mpps": x[f"{fam}_median_round_mpps"]}
        res[f"weighted_mpps_hot_r1_r2_r3"] = [round(x, 2) for x in hot_w]
        res[f"weighted_mpps_{fam}_r1_r2_r3"] = [round(x, 2) for x in ref_w]
        res[f"weighted_speedup_vs_{fam}_r1_r2_r3"] = [round(x, 4) for x in ratios_w]
        res[f"weighted_speedup_vs_{fam}_median"] = round(median(ratios_w), 4)
        res[f"item_ratio_vs_{fam}_median"] = round(median([float(x[key]) for x in rows]), 4)
        res[f"item_ratio_vs_{fam}_min"] = slim(srt[0])
        res[f"item_ratio_vs_{fam}_max"] = slim(srt[-1])
        res[f"items_vs_{fam}_faster_all_rounds"] = sum(1 for x in rows if x[f"hot_vs_{fam}_direction"] == "faster_all_rounds")
        res[f"items_vs_{fam}_slower_all_rounds"] = sum(1 for x in rows if x[f"hot_vs_{fam}_direction"] == "slower_all_rounds")
        res[f"items_vs_{fam}_mixed"] = sum(1 for x in rows if x[f"hot_vs_{fam}_direction"] == "mixed")
    res["items_ge2g_all_rounds"] = {
        "hot": sum(int(x["all_rounds_ge2g"]) for x in rows),
        "cold": sum(int(x["cold_all_rounds_ge2g"]) for x in rows),
        "old": sum(int(x["old_all_rounds_ge2g"]) for x in rows),
    }
    res["items_in_6_7"] = sum(int(x["in_6_7"]) for x in rows)
    res["items_meet_criterion"] = sum(int(x["meets_6_7_and_all_rounds_ge2g"]) for x in rows)
    res["weighted_bpp"] = round(8.0 * sum(int(x["stream_bytes"]) for x in rows) / sum(int(x["pixels"]) for x in rows), 6)
    # weighted perf (by input bytes) from per-stream medians
    for fam, pre in [("hot", ""), ("cold", "cold_")]:
        instr_vals = [x[f"{pre}instr_per_input_byte_median"] for x in rows]
        miss_vals = [x[f"{pre}branch_misses_per_input_byte_median"] for x in rows]
        if all(valid_num(x) for x in instr_vals):
            res[f"weighted_instr_per_input_byte_{fam}"] = round(
                sum(float(instr_vals[i]) * int(rows[i]["input_bytes"]) for i in range(len(rows))) /
                sum(int(x["input_bytes"]) for x in rows), 6)
        if all(valid_num(x) for x in miss_vals):
            res[f"weighted_branch_misses_per_input_byte_{fam}"] = round(
                sum(float(miss_vals[i]) * int(rows[i]["input_bytes"]) for i in range(len(rows))) /
                sum(int(x["input_bytes"]) for x in rows), 6)
    if "weighted_instr_per_input_byte_hot" in res and "weighted_instr_per_input_byte_cold" in res:
        res["weighted_instr_reduction_pct_vs_cold"] = round(
            (res["weighted_instr_per_input_byte_hot"] - res["weighted_instr_per_input_byte_cold"]) /
            res["weighted_instr_per_input_byte_cold"] * 100.0, 2)
    if "weighted_branch_misses_per_input_byte_hot" in res and "weighted_branch_misses_per_input_byte_cold" in res:
        res["weighted_branch_miss_reduction_pct_vs_cold"] = round(
            (res["weighted_branch_misses_per_input_byte_hot"] - res["weighted_branch_misses_per_input_byte_cold"]) /
            res["weighted_branch_misses_per_input_byte_cold"] * 100.0, 2)
    instr_red = [float(x["instr_reduction_pct_vs_cold"]) for x in rows if any_num(x["instr_reduction_pct_vs_cold"])]
    miss_red = [float(x["branch_miss_reduction_pct_vs_cold"]) for x in rows if any_num(x["branch_miss_reduction_pct_vs_cold"])]
    if instr_red:
        res["item_instr_reduction_pct_vs_cold_min"] = round(min(instr_red), 2)
        res["item_instr_reduction_pct_vs_cold_max"] = round(max(instr_red), 2)
    if miss_red:
        res["item_branch_miss_reduction_pct_vs_cold_min"] = round(min(miss_red), 2)
        res["item_branch_miss_reduction_pct_vs_cold_max"] = round(max(miss_red), 2)
    # cold vs old: how much of hot_vs_old is shared load/condition drift
    co = [float(x["cold_median_round_mpps"]) / float(x["old_median_round_mpps"]) for x in rows]
    res["cold_vs_old_item_ratio_median"] = round(median(co), 4)
    res["cold_vs_old_weighted_ratio_median"] = round(median([
        wmpps(rows, r, "cold_") / wmpps(rows, r, "old_") for r in [1, 2, 3]]), 4)
    return res


def build_hot_vs_cold_rows(thr_rows):
    out = []
    for t in thr_rows:
        e = OrderedDict()
        for k in ["name", "group", "category", "width", "height", "pixels", "layout", "policy", "bpp", "band", "in_6_7"]:
            e[k] = t[k]
        for r in [1, 2, 3]:
            e[f"hot_r{r}_mpps"] = t[f"round{r}_mpps"]
            e[f"hot_r{r}_p95_us"] = t[f"round{r}_p95_us"]
            e[f"cold_r{r}_mpps"] = t[f"cold_round{r}_mpps"]
            e[f"cold_r{r}_p95_us"] = t[f"cold_round{r}_p95_us"]
            e[f"old_r{r}_mpps"] = t[f"old_round{r}_mpps"]
            e[f"old_r{r}_p95_us"] = t[f"old_round{r}_p95_us"]
        e["hot_median_round_mpps"] = t["median_round_mpps"]
        e["cold_median_round_mpps"] = t["cold_median_round_mpps"]
        e["old_median_round_mpps"] = t["old_median_round_mpps"]
        e["hot_rounds_ge2g"] = t["rounds_ge2g"]
        e["cold_rounds_ge2g"] = t["cold_rounds_ge2g"]
        e["old_rounds_ge2g"] = t["old_rounds_ge2g"]
        for fam in ["cold", "old"]:
            for r in [1, 2, 3]:
                e[f"hot_vs_{fam}_r{r}"] = t[f"hot_vs_{fam}_ratio_r{r}"]
            e[f"hot_vs_{fam}_median_ratio"] = t[f"hot_vs_{fam}_median_ratio"]
            e[f"hot_vs_{fam}_pct"] = round((float(t[f"hot_vs_{fam}_median_ratio"]) - 1.0) * 100.0, 2)
            e[f"hot_vs_{fam}_delta_mpps"] = round(float(t["median_round_mpps"]) - float(t[f"{fam}_median_round_mpps"]), 2)
            e[f"hot_vs_{fam}_direction"] = t[f"hot_vs_{fam}_direction"]
        e["cold_vs_old_median_ratio"] = round(float(t["cold_median_round_mpps"]) / float(t["old_median_round_mpps"]), 4)
        e["hot_p95_median_us"] = round(median([t[f"round{r}_p95_us"] for r in [1, 2, 3]]), 3)
        e["cold_p95_median_us"] = round(median([t[f"cold_round{r}_p95_us"] for r in [1, 2, 3]]), 3)
        e["old_p95_median_us"] = round(median([t[f"old_round{r}_p95_us"] for r in [1, 2, 3]]), 3)
        e["hot_instr_per_input_byte"] = t["instr_per_input_byte_median"]
        e["cold_instr_per_input_byte"] = t["cold_instr_per_input_byte_median"]
        e["instr_reduction_pct_vs_cold"] = t["instr_reduction_pct_vs_cold"]
        e["hot_branch_misses_per_input_byte"] = t["branch_misses_per_input_byte_median"]
        e["cold_branch_misses_per_input_byte"] = t["cold_branch_misses_per_input_byte_median"]
        e["branch_miss_reduction_pct_vs_cold"] = t["branch_miss_reduction_pct_vs_cold"]
        e["hot_meets_criterion"] = t["meets_6_7_and_all_rounds_ge2g"]
        e["hot_verdict"] = t["verdict"]
        out.append(e)
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--results", default=str(HERE / "results"))
    ap.add_argument("--old-results", default=str(ROOT / "research/qoi-next/corpus-bench/results"))
    ap.add_argument("--inventory", default=str(ROOT / "research/qoi-next/corpus/results/inventory.csv"))
    ap.add_argument("--baseline", default=str(ROOT / "research/qoi-next/corpus/results/baseline.csv"))
    ap.add_argument("--tiers", default=str(ROOT / "research/qoi-next/corpus/results/tiers.csv"))
    ap.add_argument("--meta", default=str(ROOT / "bin/qoi-next-research/build-corpus-hot/meta.txt"))
    args = ap.parse_args()
    R = Path(args.results)
    oldR = Path(args.old_results)

    inv = read_csv(args.inventory)
    inv_by = {r["name"]: r for r in inv}
    base = {(r["name"], r["layout"]): r for r in read_csv(args.baseline)}
    tiers = {(r["name"], r["layout"], r["tier_set"]): r for r in read_csv(args.tiers)}
    old_thr = {(r["name"], r["layout"], r["policy"]): r for r in read_csv(oldR / "throughput.csv")}
    old_streams = {(r["name"], r["layout"], r["policy"]): r for r in read_csv(oldR / "streams.csv")}
    old_cmp = {(r["name"], r["layout"]): r for r in read_csv(oldR / "comparison_2_4_5_vs_2_4.csv")}
    verification = json.loads((R / "verification.json").read_text(encoding="utf-8"))

    rounds = []
    for p in sorted(R.glob("bench_round*.json")):
        j = json.loads(p.read_text(encoding="utf-8"))
        if j.get("mode") == "bench" and not j.get("diagnostic_flattened_alpha") and j.get("tool") == "corpus-hot-bench":
            rounds.append(j)
    rounds.sort(key=lambda j: j["round"])
    if len(rounds) != 3:
        raise SystemExit(f"expected 3 corpus-hot benchmark rounds, got {len(rounds)}")
    round_nums = [j["round"] for j in rounds]
    items = rounds[0]["items"]
    item_names = [it["name"] for it in items]
    if len(items) != 22:
        raise SystemExit(f"expected 22 opaque benchmarked items, got {len(items)}")
    for j in rounds:
        if [it["name"] for it in j["items"]] != item_names:
            raise SystemExit("round item order mismatch")
        for it in j["items"]:
            for s in it["streams"]:
                if "decode_cold" not in s:
                    raise SystemExit(f"missing decode_cold in round {j['round']} {it['name']}")
    rindex = {}
    for j in rounds:
        for it in j["items"]:
            for s in it["streams"]:
                rindex[(j["round"], it["name"], s["layout"], s["policy"])] = s

    quiet_rounds = []
    for p in sorted(R.glob("quiet_round*.json")):
        j = json.loads(p.read_text(encoding="utf-8"))
        if j.get("mode") == "bench" and not j.get("diagnostic_flattened_alpha") and j.get("tool") == "corpus-hot-bench":
            quiet_rounds.append(j)
    quiet_rounds.sort(key=lambda j: j["round"])
    quiet_ok = (len(quiet_rounds) == 3 and [j["round"] for j in quiet_rounds] == [1, 2, 3]
                and all([it["name"] for it in j["items"]] == item_names for j in quiet_rounds)
                and all("decode_cold" in s for j in quiet_rounds for it in j["items"] for s in it["streams"]))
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
    old_stream_cmp = 0
    old_stream_mism = []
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
            # Cross-check against the old cold corpus-bench stream: encoder is byte-identical,
            # so bytes / tags / tails / flags must match exactly.
            os_ = old_streams[(name, lay, pol)]
            ochecks = []
            for field in ["stream_bytes", "payload_bytes", "flags", "total_tags", "input_bytes", "mask"]:
                ochecks.append(("old_" + field, int(s[field]) == int(os_[field])))
            ochecks.append(("old_bpp", abs(float(s["bpp"]) - float(os_["bpp"])) < 1e-6))
            for mf, tf in TAG_FIELDS:
                ochecks.append(("old_" + mf, t[tf] == int(os_[tf])))
            for tf in ["full_blocks", "tail_blocks", "tail_samples"]:
                ochecks.append(("old_" + tf, t[tf] == int(os_[tf])))
            for label, ok in ochecks:
                old_stream_cmp += 1
                if not ok:
                    old_stream_mism.append({"name": name, "layout": lay, "policy": pol, "field": label})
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
                old_stream_match_all=all(ok for _, ok in ochecks),
            )
            streams_rows.append(row)
            stream_by[(name, lay, pol)] = row
    write_csv(R / "streams.csv", streams_rows)

    # --------------------------------------------------------------- throughput
    thr_rows, recompute_cmp, recompute_mism = compute_throughput(rounds, rindex, old_thr)
    write_csv(R / "throughput.csv", thr_rows)
    write_csv(R / "criterion.csv", [
        OrderedDict((k, r[k]) for k in [
            "name", "group", "category", "layout", "policy", "bpp", "band", "in_6_7",
            "rounds_ge2g", "all_rounds_ge2g", "median_round_mpps", "min_round_mpps", "max_round_mpps",
            "meets_6_7_and_all_rounds_ge2g", "verdict"])
        for r in thr_rows])
    thr_by = {(r["name"], r["layout"], r["policy"]): r for r in thr_rows}

    # -------------------------------------------------- 2_4_5 vs 2_4 comparison (hot)
    cmp_rows = []
    cmp_by = {}
    old_cmp_cmp = 0
    old_cmp_mism = []
    for name in item_names:
        it = next(x for x in items if x["name"] == name)
        for lay in LAYOUTS:
            a = stream_by[(name, lay, "2_4")]
            b = stream_by[(name, lay, "2_4_5")]
            ta = thr_by[(name, lay, "2_4")]
            tb = thr_by[(name, lay, "2_4_5")]
            ratios = [tb[f"round{r}_mpps"] / ta[f"round{r}_mpps"] for r in [1, 2, 3]]
            saved = a["stream_bytes"] - b["stream_bytes"]
            t5 = b["t5"]
            raw_red = a["raw"] - b["raw"]
            ia = [ta[f"round{r}_instr_per_input_byte"] for r in [1, 2, 3]]
            ib = [tb[f"round{r}_instr_per_input_byte"] for r in [1, 2, 3]]
            instr_ratios = [float(x) / float(y) for x, y in zip(ib, ia) if valid_num(x) and valid_num(y) and float(y) > 0]
            ma = [ta[f"round{r}_branch_misses_per_input_byte"] for r in [1, 2, 3]]
            mb = [tb[f"round{r}_branch_misses_per_input_byte"] for r in [1, 2, 3]]
            miss_ratios = [float(x) / float(y) for x, y in zip(mb, ma) if valid_num(x) and valid_num(y) and float(y) > 0]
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
                instr_2_4_median=ta["instr_per_input_byte_median"],
                instr_2_4_5_median=tb["instr_per_input_byte_median"],
                instr_ratio_median=round(median(instr_ratios), 4) if instr_ratios else "",
                branch_miss_ratio_median=round(median(miss_ratios), 4) if miss_ratios else "",
                bpp_benefit=("gain" if saved > 0 else "no_bpp_gain"),
                speed_direction=("slower_all_rounds" if all(x < 1.0 for x in ratios) else
                                 ("faster_all_rounds" if all(x > 1.0 for x in ratios) else "mixed")),
            )
            oc = old_cmp[(name, lay)]
            for fld in ["bytes_saved", "t5_count", "raw_reduction"]:
                old_cmp_cmp += 1
                if int(row[fld]) != int(oc[fld]):
                    old_cmp_mism.append({"name": name, "layout": lay, "field": fld, "new": row[fld], "old": oc[fld]})
            for fld in ["bpp_2_4", "bpp_2_4_5"]:
                old_cmp_cmp += 1
                if abs(float(row[fld]) - float(oc[fld])) > 1e-6:
                    old_cmp_mism.append({"name": name, "layout": lay, "field": fld, "new": row[fld], "old": oc[fld]})
            cmp_rows.append(row)
            cmp_by[(name, lay)] = row
    write_csv(R / "comparison_2_4_5_vs_2_4.csv", cmp_rows)

    # ------------------------------------------------------------- scope rows
    scopes = build_scopes(items)
    group_rows = build_group_rows(thr_rows, streams_rows, scopes, items)
    write_csv(R / "group_summary.csv", group_rows)
    group_changes = build_group_changes(thr_rows, group_rows, scopes)
    write_csv(R / "group_changes.csv", group_changes)
    gchg_by = {(r["scope_kind"], r["scope"], r["layout"], r["policy"]): r for r in group_changes}
    group_by = {(r["scope_kind"], r["scope"], r["layout"], r["policy"]): r for r in group_rows}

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
                items_with_bpp_gain=sum(1 for x in cmp_rows if x["layout"] == lay and x["name"] in names and x["bytes_saved"] > 0),
            )
            for r in [1, 2, 3]:
                wma = wmpps(ta, r, "")
                wmb = wmpps(tb, r, "")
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

    hv_rows = build_hot_vs_cold_rows(thr_rows)
    write_csv(R / "hot_vs_cold.csv", hv_rows)

    # ------------------------------------------------------------- criterion
    criterion = build_criterion(
        thr_rows,
        "6.0 <= bpp <= 7.0 (32 B header included) AND median decode MP/s >= 2000 in each of the 3 formal rounds (25 samples each, CPU1)")
    criterion_overview = {}
    for pol in POLICIES:
        c = criterion["by_policy"][pol]
        criterion_overview[pol] = {k: v for k, v in c.items() if not isinstance(v, list)}
        criterion_overview[pol]["meet_list"] = c["meet_list"]
        criterion_overview[pol]["in_band_list"] = c["in_band_list"]
        criterion_overview[pol]["all_rounds_ge2g_list"] = c["all_rounds_ge2g_list"]
        criterion_overview[pol]["any_round_ge2g_list"] = c["any_round_ge2g_list"]

    # --------------------------------------------------- comparison summaries
    overall_agg = {}
    for pol in POLICIES:
        rows_all = [r for r in thr_rows if r["policy"] == pol]
        overall_agg[f"{pol}/all"] = aggregate_comparison(rows_all, f"{pol}/all")
        for lay in LAYOUTS:
            rows2 = [r for r in rows_all if r["layout"] == lay]
            overall_agg[f"{pol}/{lay}"] = aggregate_comparison(rows2, f"{pol}/{lay}")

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
        "instr_ratio_median": round(median([r["instr_ratio_median"] for r in cmp_rows if valid_num(r["instr_ratio_median"])]), 4),
        "meet_2_4": sum(r["meet_2_4"] for r in cmp_rows),
        "meet_2_4_5": sum(r["meet_2_4_5"] for r in cmp_rows),
    }

    # focus scopes for report
    focus_scopes = [
        ("group", "all_opaque"), ("group", "real_wallpaper"), ("group", "real_wallpaper_excl_flat"),
        ("group", "real_screenshot"), ("group", "synthetic"),
        ("focus", "real_4k"), ("focus", "real_4k_fast_path"), ("focus", "real_4k_nonfast_420"),
        ("focus", "nonfast_420"), ("focus", "odd_dim_420"), ("focus", "even_nonfast_420"),
        ("focus", "nonfast_420_non4k"),
    ]
    focus_rows = []
    for kind, scope in focus_scopes:
        for lay in LAYOUTS:
            for pol in POLICIES:
                gr = group_by[(kind, scope, lay, pol)]
                gc = gchg_by[(kind, scope, lay, pol)]
                fr = OrderedDict(
                    scope_kind=kind, scope=scope, layout=lay, policy=pol,
                    n_items=gr["n_items"], pixels=gr["pixels"],
                    weighted_bpp=gr["weighted_bpp"],
                    weighted_mpps_hot_r1=gr["weighted_mpps_r1"], weighted_mpps_hot_r2=gr["weighted_mpps_r2"], weighted_mpps_hot_r3=gr["weighted_mpps_r3"],
                    weighted_mpps_cold_r1=gr["weighted_mpps_cold_r1"], weighted_mpps_cold_r2=gr["weighted_mpps_cold_r2"], weighted_mpps_cold_r3=gr["weighted_mpps_cold_r3"],
                    weighted_mpps_old_r1=gr["weighted_mpps_old_r1"], weighted_mpps_old_r2=gr["weighted_mpps_old_r2"], weighted_mpps_old_r3=gr["weighted_mpps_old_r3"],
                    weighted_speedup_vs_cold_r1=gr["weighted_speedup_vs_cold_r1"], weighted_speedup_vs_cold_r2=gr["weighted_speedup_vs_cold_r2"], weighted_speedup_vs_cold_r3=gr["weighted_speedup_vs_cold_r3"],
                    weighted_speedup_vs_old_r1=gr["weighted_speedup_vs_old_r1"], weighted_speedup_vs_old_r2=gr["weighted_speedup_vs_old_r2"], weighted_speedup_vs_old_r3=gr["weighted_speedup_vs_old_r3"],
                    median_item_mpps_r1=gr["median_item_mpps_r1"], median_item_mpps_r2=gr["median_item_mpps_r2"], median_item_mpps_r3=gr["median_item_mpps_r3"],
                    items_all_rounds_ge2g=gr["items_all_rounds_ge2g"], items_in_6_7=gr["items_in_6_7"], items_meet_criterion=gr["items_meet_criterion"],
                    min_item_ratio_vs_old=gc["min_item_ratio_vs_old"], max_item_ratio_vs_old=gc["max_item_ratio_vs_old"],
                    min_item_ratio_vs_cold=gc["min_item_ratio_vs_cold"], max_item_ratio_vs_cold=gc["max_item_ratio_vs_cold"],
                    weighted_instr_reduction_pct_vs_cold_median=gc["weighted_instr_reduction_pct_vs_cold_median"],
                    weighted_branch_miss_reduction_pct_vs_cold_median=gc["weighted_branch_miss_reduction_pct_vs_cold_median"],
                )
                focus_rows.append(fr)

    # --------------------------------------------------------------- quiet
    quiet_summary = {"available": False, "note": "no quiet_round{1,2,3}.json; formal rounds only"}
    quiet_rows = []
    quiet_criterion = None
    quiet_group_rows = []
    if quiet_ok:
        quiet_rows, q_rc_cmp, q_rc_mism = compute_throughput(quiet_rounds, quiet_index, old_thr)
        write_csv(R / "quiet_throughput.csv", quiet_rows)
        quiet_criterion = build_criterion(
            quiet_rows,
            "6.0 <= bpp <= 7.0 (32 B header included) AND median decode MP/s >= 2000 in each of 3 supplementary rounds (25 samples, CPU1)")
        write_csv(R / "quiet_criterion.csv", [
            OrderedDict((k, r[k]) for k in [
                "name", "group", "category", "layout", "policy", "bpp", "band", "in_6_7",
                "rounds_ge2g", "all_rounds_ge2g", "median_round_mpps", "min_round_mpps", "max_round_mpps",
                "meets_6_7_and_all_rounds_ge2g", "verdict"])
            for r in quiet_rows])
        quiet_group_rows = build_group_rows(quiet_rows, streams_rows, scopes, items)
        write_csv(R / "quiet_group_summary.csv", quiet_group_rows)
        # quiet overall aggregates, same shape as formal
        q_overall = {}
        for pol in POLICIES:
            rows_all = [r for r in quiet_rows if r["policy"] == pol]
            q_overall[f"{pol}/all"] = aggregate_comparison(rows_all, f"{pol}/all")
            for lay in LAYOUTS:
                q_overall[f"{pol}/{lay}"] = aggregate_comparison([r for r in rows_all if r["layout"] == lay], f"{pol}/{lay}")
        quiet_summary = {
            "available": True,
            "note": "supplementary low-load retest; same workload, CPU1, 25 samples x 3 rounds; not exclusive-quiet unless loadavg says so",
            "rounds": [{"round": j["round"], "samples": j["samples"], "warmup": j["warmup"],
                        "loadavg_start": j["loadavg_start"], "loadavg_end": j["loadavg_end"],
                        "perf_available": j.get("perf_counters", {}).get("available"),
                        "verification": j.get("verification")} for j in quiet_rounds],
            "criterion": quiet_criterion,
            "overall": q_overall,
            "recompute_check": {"comparisons": q_rc_cmp, "mismatches": len(q_rc_mism), "mismatch_list": q_rc_mism[:10]},
        }

    # ------------------------------------------------------------- summary.json
    meta_text = Path(args.meta).read_text(encoding="utf-8") if Path(args.meta).exists() else ""
    round_meta = []
    for j in rounds:
        round_meta.append({
            "round": j["round"], "samples": j["samples"], "warmup": j["warmup"],
            "cpu_requested": j["cpu_requested"], "pinned_cpu": j["pinned_cpu"],
            "generated_utc": j.get("generated_utc"),
            "loadavg_start": j["loadavg_start"], "loadavg_end": j["loadavg_end"],
            "loadavg_start_1": first_load(j["loadavg_start"]), "loadavg_end_1": first_load(j["loadavg_end"]),
            "perf_available": j.get("perf_counters", {}).get("available"),
            "perf_multiplexed": j.get("perf_multiplexed_any"),
            "verification": j.get("verification"),
            "compiler": j.get("compiler"), "build_flags": j.get("build_flags"),
            "qnl_simd_layout": j.get("qnl_simd_layout"),
        })
    per_sample_checks = {
        "formal": {
            "samples_verified_total": sum(j["verification"]["samples_verified_total"] for j in rounds),
            "samples_verified_hot": sum(j["verification"]["samples_verified_hot"] for j in rounds),
            "samples_verified_cold": sum(j["verification"]["samples_verified_cold"] for j in rounds),
            "warmup_verified_total": sum(j["verification"]["warmup_verified_total"] for j in rounds),
            "warmup_verified_hot": sum(j["verification"]["warmup_verified_hot"] for j in rounds),
            "warmup_verified_cold": sum(j["verification"]["warmup_verified_cold"] for j in rounds),
            "preencode_roundtrips": sum(j["verification"]["preencode_roundtrips"] for j in rounds),
            "encoder_parity_checks": sum(j["verification"]["encoder_parity_checks"] for j in rounds),
            "failures": sum(j["verification"]["failures"] for j in rounds),
        },
        "expected_per_round": {"samples_verified_hot": 22 * 6 * 25, "samples_verified_cold": 22 * 6 * 25,
                               "warmup_verified_hot": 22 * 6 * 3, "warmup_verified_cold": 22 * 6 * 3,
                               "preencode_roundtrips": 22 * 6 * 4, "encoder_parity_checks": 22 * 6},
    }
    per_sample_checks["all_expected"] = (
        per_sample_checks["formal"]["samples_verified_hot"] == 3 * 22 * 6 * 25 and
        per_sample_checks["formal"]["samples_verified_cold"] == 3 * 22 * 6 * 25 and
        per_sample_checks["formal"]["samples_verified_total"] == 3 * 22 * 6 * 2 * 25 and
        per_sample_checks["formal"]["warmup_verified_hot"] == 3 * 22 * 6 * 3 and
        per_sample_checks["formal"]["warmup_verified_cold"] == 3 * 22 * 6 * 3 and
        per_sample_checks["formal"]["preencode_roundtrips"] == 3 * 22 * 6 * 4 and
        per_sample_checks["formal"]["encoder_parity_checks"] == 3 * 22 * 6 and
        per_sample_checks["formal"]["failures"] == 0)
    if quiet_ok:
        per_sample_checks["quiet"] = {
            k: sum(j["verification"][k] for j in quiet_rounds)
            for k in ["samples_verified_total", "samples_verified_hot", "samples_verified_cold",
                      "warmup_verified_total", "warmup_verified_hot", "warmup_verified_cold",
                      "preencode_roundtrips", "encoder_parity_checks", "failures"]
        }

    alpha_items = verification.get("alpha_items", [])
    alpha = {
        "supported": False,
        "codec_supports_alpha": False,
        "opaque_items_covered": verification.get("items_opaque"),
        "alpha_items_excluded": verification.get("alpha_items_excluded"),
        "alpha_item_names": [it["name"] for it in alpha_items],
        "note": "lean-hot {2,4}/{2,4,5} fixes alpha=0; the 15 RGBA32 alpha items are unsupported and not losslessly encoded. "
                "The 132 streams cover the 22 opaque items only. No flattened-alpha diagnostic was rerun in round 5; "
                "the old corpus-bench flattened appendix is not alpha coverage.",
    }
    summary = {
        "tool": "summarize_hot.py",
        "schema": 1,
        "codec": {"primary": "lean-hot", "cold_same_round": "lean-tiers", "old_reference": "corpus-bench cold lean"},
        "corpus": json.loads((R / "corpus_rebuild_check.json").read_text(encoding="utf-8")) if (R / "corpus_rebuild_check.json").exists() else None,
        "build": {"compiler": rounds[0].get("compiler"), "build_flags": rounds[0].get("build_flags"),
                  "qnl_simd_layout": rounds[0].get("qnl_simd_layout"), "meta_txt": meta_text},
        "verification": {k: verification.get(k) for k in [
            "checks_total", "failures", "all_ok", "streams", "items_total", "items_opaque",
            "alpha_items_excluded", "nv12_i420_stream_equality_checks", "nv12_i420_stream_equality_failures"]},
        "model_crosscheck": {
            "comparisons": model_cmp + tail_cmp, "model_comparisons": model_cmp,
            "tail_comparisons": tail_cmp, "mismatches": len(model_mism),
            "tail_mismatches": len(tail_mism), "mismatch_list": model_mism[:20],
            "tail_mismatch_list": tail_mism[:20],
            "note": "132 streams: payload bytes, RUN/T2..T6/RAW, T7==0, bpp_32h vs corpus tiers.csv; tails vs baseline.csv (NV12 shares I420 model)",
        },
        "old_stream_crosscheck": {
            "comparisons": old_stream_cmp, "mismatches": len(old_stream_mism),
            "mismatch_list": old_stream_mism[:20],
            "note": "132 hot streams vs old corpus-bench streams.csv: stream/payload bytes, flags, total_tags, input_bytes, bound, mask, bpp, 7 tag counts, full_blocks, tail_blocks, tail_samples (hot encoder is byte-identical; cold reference encoder parity also checked in check mode)",
        },
        "old_bpp_crosscheck": {"comparisons": old_cmp_cmp, "mismatches": len(old_cmp_mism), "mismatch_list": old_cmp_mism[:20]},
        "recompute_check": {"comparisons": recompute_cmp, "mismatches": len(recompute_mism), "mismatch_list": recompute_mism[:20]},
        "per_sample_checks": per_sample_checks,
        "rounds": round_meta,
        "criterion": criterion,
        "criterion_overview": criterion_overview,
        "comparison_2_4_5_vs_2_4": comparison_summary,
        "overall_aggregates": overall_agg,
        "focus_scopes": focus_rows,
        "alpha": alpha,
        "quiet_retest": quiet_summary,
    }
    (R / "summary.json").write_text(json.dumps(summary, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")

    # -------------------------------------------------------------- summary.md
    L = []
    A = L.append
    A("# corpus-hot 自动汇总（lean-hot {2,4}/{2,4,5} · 22 不透明项 × 3 布局）")
    A("")
    A("本文件由 summarize_hot.py 生成；权威叙述见 REPORT.md。全部 bpp 含 32 B 头；")
    A("hot = lean-hot SIMD 解码，cold = 同轮 lean-tiers 原版解码，old = 旧 corpus-bench 保存的 cold lean 轮次（CPU3）。")
    A("吞吐为 25 样本/轮的中位耗时折算，P95 为 25 个单次耗时线性插值 95 分位；instr/B 与 branch-miss/B 按原始帧输入字节归一。")
    A("")
    A("## 0. 环境与轮次")
    A("")
    A("| round | samples | warmup | pinned CPU | loadavg start | loadavg end | perf |")
    A("|---:|---:|---:|---:|---|---|---|")
    for m in round_meta:
        A(f"| {m['round']} | {m['samples']} | {m['warmup']} | {m['pinned_cpu']} | {m['loadavg_start']} | {m['loadavg_end']} | {m['perf_available']} |")
    A("")
    A(f"- 编译器：{rounds[0].get('compiler')}；build flags：{rounds[0].get('build_flags')}")
    A(f"- check：checks_total={verification['checks_total']}，failures={verification['failures']}，all_ok={verification['all_ok']}，streams={verification['streams']}，NV12=I420 码流 {verification['nv12_i420_stream_equality_checks'] - verification['nv12_i420_stream_equality_failures']}/{verification['nv12_i420_stream_equality_checks']}")
    A(f"- E2b 模型交叉核对：{model_cmp + tail_cmp} 项（{model_cmp} 模型 + {tail_cmp} 尾块），不匹配 {len(model_mism)}/{len(tail_mism)}；与旧 corpus-bench 流逐字段核对 {old_stream_cmp} 项，不匹配 {len(old_stream_mism)}")
    A(f"- C++↔Python 重算核对：{recompute_cmp} 项，不匹配 {len(recompute_mism)}；正式逐样本 memcmp：{per_sample_checks['formal']['samples_verified_total']}（hot {per_sample_checks['formal']['samples_verified_hot']} + cold {per_sample_checks['formal']['samples_verified_cold']}），failures={per_sample_checks['formal']['failures']}，all_expected={per_sample_checks['all_expected']}")
    A("")
    A("## A. 判据计数（6–7 bpp 且三轮均 ≥2000 MP/s）")
    A("")
    A("| policy | layout | streams | in 6–7 bpp | 三轮均≥2G | 任一轮≥2G | 同时满足 |")
    A("|---|---|---:|---:|---:|---:|---:|")
    for pol in POLICIES:
        for lay in LAYOUTS + ["all"]:
            v = criterion["by_policy"][pol] if lay == "all" else criterion["by_policy_layout"][f"{pol}/{lay}"]
            anyc = sum(1 for r in thr_rows if r["policy"] == pol and (lay == "all" or r["layout"] == lay) and int(r["rounds_ge2g"]) > 0)
            A(f"| {pol} | {lay} | {v['streams']} | {v['in_6_7']} | {v['all_rounds_ge2g']} | {anyc} | {v['meets_both']} |")
    A("")
    for pol in POLICIES:
        A(f"- **{pol} 同时满足判据：** " + (", ".join(f"{x['name']}/{x['layout']} ({fmt(x['bpp'],3)} bpp; " + "/".join(fmt(y,0) for y in x['mpps']) + " MP/s)" for x in criterion["by_policy"][pol]["meet_list"]) or "无"))
    A("")
    for pol in POLICIES:
        A(f"- **{pol} 三轮均≥2G：** " + (", ".join(f"{x['name']}/{x['layout']} ({fmt(x['bpp'],3)} bpp; " + "/".join(fmt(y,0) for y in x['mpps']) + ")" for x in criterion["by_policy"][pol]["all_rounds_ge2g_list"]) or "无"))
    A("")
    A("## B. 重点范围（hot，加权；按轮 R1/R2/R3）")
    A("")
    for scope in ["all_opaque", "real_wallpaper", "real_4k", "real_4k_fast_path", "real_4k_nonfast_420", "nonfast_420", "odd_dim_420", "even_nonfast_420", "synthetic"]:
        A(f"### {scope}")
        A("")
        A("| layout | policy | n | 加权 bpp | 加权 MP/s hot R1/R2/R3 | 加权 MP/s cold R1/R2/R3 | 加权 MP/s old R1/R2/R3 | 加权加速 vs cold（中位） | 加权加速 vs old（中位） | 三轮≥2G | 在6–7 | 达标 |")
        A("|---|---|---:|---:|---|---|---|---:|---:|---:|---:|---:|")
        for lay in LAYOUTS:
            for pol in POLICIES:
                gr = group_by[("group" if scope in ["all_opaque", "real_wallpaper", "synthetic"] else "focus", scope, lay, pol)]
                gc = gchg_by[("group" if scope in ["all_opaque", "real_wallpaper", "synthetic"] else "focus", scope, lay, pol)]
                A(f"| {lay} | {pol} | {gr['n_items']} | {fmt(gr['weighted_bpp'],4)} | {gr['weighted_mpps_r1']:.0f} / {gr['weighted_mpps_r2']:.0f} / {gr['weighted_mpps_r3']:.0f} | {gr['weighted_mpps_cold_r1']:.0f} / {gr['weighted_mpps_cold_r2']:.0f} / {gr['weighted_mpps_cold_r3']:.0f} | {gr['weighted_mpps_old_r1']:.0f} / {gr['weighted_mpps_old_r2']:.0f} / {gr['weighted_mpps_old_r3']:.0f} | {gc['weighted_speedup_vs_cold_median']:.3f}× | {gc['weighted_speedup_vs_old_median']:.3f}× | {gr['items_all_rounds_ge2g']}/{gr['n_items']} | {gr['items_in_6_7']}/{gr['n_items']} | {gr['items_meet_criterion']}/{gr['n_items']} |")
        A("")
    A("## C. 全部分组/类别汇总（hot；完整表见 group_summary.csv）")
    A("")
    for lay in LAYOUTS:
        for pol in POLICIES:
            A(f"### {lay} · {pol}")
            A("")
            A("| scope | n | 加权 bpp | 中位 bpp | hot 加权 MP/s R1/R2/R3 | cold 加权 MP/s R1/R2/R3 | 加权 instr/B R1 | 加权 branch-miss/B R1 | 三轮≥2G | 在6–7 | 达标 |")
            A("|---|---:|---:|---:|---|---|---:|---:|---:|---:|---:|")
            for r in group_rows:
                if r["layout"] != lay or r["policy"] != pol:
                    continue
                A(f"| {r['scope']} | {r['n_items']} | {fmt(r['weighted_bpp'],4)} | {fmt(r['median_item_bpp'],4)} | {r['weighted_mpps_r1']:.0f} / {r['weighted_mpps_r2']:.0f} / {r['weighted_mpps_r3']:.0f} | {r['weighted_mpps_cold_r1']:.0f} / {r['weighted_mpps_cold_r2']:.0f} / {r['weighted_mpps_cold_r3']:.0f} | {r['weighted_instr_per_input_byte_r1']} | {r['weighted_branch_misses_per_input_byte_r1']} | {r['items_all_rounds_ge2g']}/{r['n_items']} | {r['items_in_6_7']}/{r['n_items']} | {r['items_meet_criterion']}/{r['n_items']} |")
            A("")
    A("## D. 逐项吞吐（hot；含 P95、instr/B、branch-miss/B、与 cold/old 比）")
    A("")
    for lay in LAYOUTS:
        for pol in POLICIES:
            A(f"### {lay} · {pol}")
            A("")
            A("| item | bpp | R1 MP/s (P95 µs) | R2 MP/s (P95 µs) | R3 MP/s (P95 µs) | ≥2G | instr/B | branch-miss/B | hot/cold 中位比 | hot/old 中位比 | 判据 |")
            A("|---|---:|---|---|---|---:|---:|---:|---:|---:|---|")
            for it in items:
                t = thr_by[(it["name"], lay, pol)]
                A(f"| {it['name']} | {fmt(t['bpp'],4)} | {t['round1_mpps']:.0f} ({t['round1_p95_us']:.0f}) | {t['round2_mpps']:.0f} ({t['round2_p95_us']:.0f}) | {t['round3_mpps']:.0f} ({t['round3_p95_us']:.0f}) | {t['rounds_ge2g']}/3 | {t['instr_per_input_byte_median']} | {t['branch_misses_per_input_byte_median']} | {t['hot_vs_cold_median_ratio']:.3f} | {t['hot_vs_old_median_ratio']:.3f} | {t['verdict']} |")
            A("")
    A("## E. 尾块 / 奇尺寸覆盖")
    A("")
    A("| item | W×H | layout | tails (blocks/samples) | 2_4 全块 RUN/T2/T4/RAW | 2_4_5 全块 RUN/T2/T4/T5/RAW | 模型一致 | 旧流一致 |")
    A("|---|---|---|---:|---|---|---|---|")
    for it in items:
        for lay in LAYOUTS:
            s0 = stream_by[(it["name"], lay, "2_4")]
            s5 = stream_by[(it["name"], lay, "2_4_5")]
            if s0["tail_blocks"] == 0 and (int(it["width"]) % 2 == 0 and int(it["height"]) % 2 == 0):
                continue
            A(f"| {it['name']} | {it['width']}×{it['height']} | {lay} | {s0['tail_blocks']}/{s0['tail_samples']} | {s0['run']}/{s0['t2']}/{s0['t4']}/{s0['raw']} | {s5['run']}/{s5['t2']}/{s5['t4']}/{s5['t5']}/{s5['raw']} | {'是' if s0['model_match_all'] and s5['model_match_all'] else '否'} | {'是' if s0['old_stream_match_all'] and s5['old_stream_match_all'] else '否'} |")
    A("")
    A("## F. {2,4,5} 相对 {2,4}（hot）")
    A("")
    A(f"- 流数 {comparison_summary['streams']}；省字节 {comparison_summary['streams_with_bpp_gain']}，无收益 {comparison_summary['streams_no_bpp_gain']}，回退 {comparison_summary['streams_bpp_regression']}；总省 {comparison_summary['total_bytes_saved']} B = {comparison_summary['total_t5_count']} T5 × 6 B（全部成立={comparison_summary['savings_equals_6xT5_all']}）。")
    A(f"- 速度：三轮均慢 {comparison_summary['slower_all_rounds']}/{comparison_summary['streams']}，三轮均快 {comparison_summary['faster_all_rounds']}/{comparison_summary['streams']}，混合 {comparison_summary['mixed_speed']}/{comparison_summary['streams']}；中位速度比 {comparison_summary['speed_ratio_median']}（min {comparison_summary['speed_ratio_min']}，max {comparison_summary['speed_ratio_max']}）；instr 中位比 {comparison_summary['instr_ratio_median']}。")
    A("")
    A("完整逐项见 comparison_2_4_5_vs_2_4.csv 与 group_comparison_2_4_5_vs_2_4.csv。")
    A("")
    A("## G. 低负载补充复测")
    A("")
    if quiet_ok:
        A("| quiet round | loadavg start | loadavg end |")
        A("|---:|---|---|")
        for q in quiet_summary["rounds"]:
            A(f"| {q['round']} | {q['loadavg_start']} | {q['loadavg_end']} |")
        A("")
        A("| policy | layout | streams | in 6–7 bpp | 三轮均≥2G | 任一轮≥2G | 同时满足 |")
        A("|---|---|---:|---:|---:|---:|---:|")
        for pol in POLICIES:
            for lay in LAYOUTS + ["all"]:
                v = quiet_criterion["by_policy"][pol] if lay == "all" else quiet_criterion["by_policy_layout"][f"{pol}/{lay}"]
                anyq = sum(1 for r in quiet_rows if r["policy"] == pol and (lay == "all" or r["layout"] == lay) and int(r["rounds_ge2g"]) > 0)
                A(f"| {pol} | {lay} | {v['streams']} | {v['in_6_7']} | {v['all_rounds_ge2g']} | {anyq} | {v['meets_both']} |")
        A("")
        for pol in POLICIES:
            A(f"- **quiet {pol} 三轮均≥2G：** " + (", ".join(f"{x['name']}/{x['layout']} ({fmt(x['bpp'],3)} bpp; " + "/".join(fmt(y,0) for y in x['mpps']) + ")" for x in quiet_criterion["by_policy"][pol]["all_rounds_ge2g_list"]) or "无"))
        A("")
    else:
        A("（未运行低负载补充复测，无 quiet_round*.json）")
    A("")
    (R / "summary.md").write_text("\n".join(L) + "\n", encoding="utf-8")

    print(f"[summarize] streams={len(streams_rows)} throughput={len(thr_rows)} hot_vs_cold={len(hv_rows)} group_rows={len(group_rows)} group_changes={len(group_changes)}")
    print(f"[summarize] model_cmp={model_cmp} mismatches={len(model_mism)} tail_cmp={tail_cmp} tail_mismatches={len(tail_mism)} old_stream_cmp={old_stream_cmp} old_stream_mismatches={len(old_stream_mism)} old_bpp_cmp={old_cmp_cmp} mismatches={len(old_cmp_mism)} recompute_cmp={recompute_cmp} mismatches={len(recompute_mism)}")
    print("[summarize] per_sample_checks:", per_sample_checks["formal"], "all_expected=", per_sample_checks["all_expected"])
    for pol in POLICIES:
        c = criterion["by_policy"][pol]
        print(f"[summarize] criterion {pol}:", {k: v for k, v in c.items() if not isinstance(v, list)})
    print("[summarize] comparison summary:", comparison_summary)
    if quiet_ok:
        print("[summarize] quiet available; criterion:", {p: {k: v for k, v in quiet_criterion["by_policy"][p].items() if not isinstance(v, list)} for p in POLICIES})
    bad = bool(model_mism or tail_mism or old_stream_mism or old_cmp_mism or recompute_mism or not verification["all_ok"]
               or not per_sample_checks["all_expected"] or (quiet_ok and (quiet_summary["recompute_check"]["mismatches"] or quiet_summary["rounds"][0]["verification"]["failures"])))
    if bad:
        print("[summarize] WARNING: mismatches exist; see summary.json")
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
