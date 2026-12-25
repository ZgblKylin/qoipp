#!/usr/bin/env python3
"""Summarize round-5 alpha benchmark JSON into CSV / JSON / Markdown tables.

Inputs (read-only):
  research/qoi-next/alpha/items_alpha.tsv
  research/qoi-next/alpha/results/round{1,2,3}.json
  research/qoi-next/alpha/results/verification.json        (optional, copied into summary)
  research/qoi-next/alpha/results/ref_check_test.json      (optional)
  research/qoi-next/alpha/results/ref_check_corpus.json    (optional)
Outputs (research/qoi-next/alpha/results/):
  streams.csv, throughput.csv, alpha_cost.csv, policy_gain.csv,
  group_summary.csv, summary.json, summary.md
"""
import csv
import json
import os
import statistics
from collections import OrderedDict, defaultdict

HERE = os.path.dirname(os.path.abspath(__file__))
RES = os.path.join(HERE, "results")
ITEMS = os.path.join(HERE, "items_alpha.tsv")

ALPHA_STREAMS = ["rgba32/2_4", "rgba32/2_4_5", "yuva420p/2_4", "yuva420p/2_4_5", "nv12a/2_4", "nv12a/2_4_5"]
ALL_STREAMS = [
    "rgba32/2_4", "rgba32/2_4_5", "yuva420p/2_4", "yuva420p/2_4_5", "nv12a/2_4", "nv12a/2_4_5",
    "rgb24/2_4", "rgb24/2_4_5", "rgba_rgbonly/2_4", "rgba_rgbonly/2_4_5",
    "i420/2_4", "i420/2_4_5", "nv12/2_4", "nv12/2_4_5",
]
CTRL_MATCHED = {"rgba32": "rgba_rgbonly", "yuva420p": "i420", "nv12a": "nv12"}
CTRL_FLATTENED = {"rgba32": "rgb24", "yuva420p": "i420", "nv12a": "nv12"}


def read_items():
    rows = []
    with open(ITEMS, "r", encoding="utf-8", newline="") as f:
        for r in csv.DictReader(f, delimiter="\t"):
            r["width"] = int(r["width"]); r["height"] = int(r["height"]); r["pixels"] = int(r["pixels"])
            for k in ("qoi_rgba_bytes", "qoi_rgba_bpp", "qoi_rgb24_bytes", "qoi_rgb24_bpp", "qoy_i420_bytes", "qoy_i420_bpp"):
                r[k] = float(r[k])
            for k in ("alpha_zero_pct", "alpha_full_pct", "alpha_partial_pct", "alpha_mean_abs_dh", "alpha_mean_abs_dv"):
                r[k] = float(r[k])
            r["alpha_unique"] = int(r["alpha_unique"])
            rows.append(r)
    return OrderedDict((r["name"], r) for r in rows)


def weighted(vals, weights):
    return sum(v * w for v, w in zip(vals, weights)) / sum(weights)


def pct(a, b):
    return (a - b) / b * 100.0 if b else 0.0


def main():
    items = read_items()
    names = list(items.keys())
    rounds = []
    for ridx in (1, 2, 3):
        p = os.path.join(RES, "round%d.json" % ridx)
        if os.path.exists(p):
            with open(p, "r", encoding="utf-8") as f:
                rounds.append(json.load(f))
    if not rounds:
        raise SystemExit("no round JSON found in " + RES)
    R = len(rounds)
    print("rounds:", R, "streams per round:", len(rounds[0]["streams"]), "items:", len(names))

    # index: stream_id -> item name -> per-round item result
    sindex = {}
    for rd in rounds:
        for s in rd["streams"]:
            sid = s["id"]
            sindex.setdefault(sid, {})
            for it in s["items"]:
                sindex[sid].setdefault(it["name"], []).append(it)
    for sid in sindex:
        for nm in sindex[sid]:
            sindex[sid][nm].sort(key=lambda x: x.get("_round", 0))
    # rounds order is list order; attach round numbers from file
    for ri, rd in enumerate(rounds, start=1):
        for s in rd["streams"]:
            for it in s["items"]:
                it["_round"] = ri

    def item_result(sid, nm, r=None):
        lst = sindex[sid][nm]
        if r is None:
            return lst
        for x in lst:
            if x["_round"] == r:
                return x
        raise KeyError((sid, nm, r))

    # ---------------- streams.csv -----------------
    streams_rows = []
    for sid in ALL_STREAMS:
        s0 = next(s for s in rounds[0]["streams"] if s["id"] == sid)
        layout, policy, raw_kind = s0["layout"], s0["policy"], s0["raw_kind"]
        for nm in names:
            it = items[nm]
            rs = [item_result(sid, nm, r) for r in range(1, R + 1)]
            r1 = rs[0]
            # reference codec per layout/raw kind
            if raw_kind == "rgba32":
                ref_codec, ref_bytes, ref_bpp, ref_note = "qoi_rgba32", it["qoi_rgba_bytes"], it["qoi_rgba_bpp"], "QOI RGBA32 baseline (same RGBA32 input)"
            elif raw_kind == "rgb24":
                ref_codec, ref_bytes, ref_bpp, ref_note = "qoi_rgb24", it["qoi_rgb24_bytes"], it["qoi_rgb24_bpp"], "QOI RGB24 on corpus flattened RGB24"
            elif raw_kind == "rgba_rgbonly":
                ref_codec, ref_bytes, ref_bpp, ref_note = "qoi_rgb24", it["qoi_rgb24_bytes"], it["qoi_rgb24_bpp"], "QOI RGB24 on flattened corpus file (different RGB samples; reference only)"
            else:
                ref_codec, ref_bytes, ref_bpp, ref_note = "qoy_i420", it["qoy_i420_bytes"], it["qoy_i420_bpp"], "QOY I420 on corpus flattened I420 (alpha-free reference)"
            tags = r1["tags"]
            mpps = [x["dec"]["mpps"] for x in rs]
            p95 = [x["dec"]["p95_ns"] / 1000.0 for x in rs]
            streams_rows.append({
                "stream_id": sid, "layout": layout, "policy": policy, "raw_kind": raw_kind,
                "item": nm, "group": it["group"], "category": it["category"],
                "width": it["width"], "height": it["height"], "pixels": it["pixels"],
                "bytes": r1["bytes"], "bpp": round(r1["bpp"], 6),
                "tags_full": tags["full"], "tags_tails": tags["tails"], "tail_samples": tags["tail_samples"],
                "tag_run": tags["run"], "tag_diff2": tags["diff2"], "tag_diff4": tags["diff4"],
                "tag_diff5": tags["diff5"], "tag_raw": tags["raw"],
                "ref_codec": ref_codec, "ref_bytes": int(ref_bytes), "ref_bpp": round(ref_bpp, 6),
                "bpp_vs_ref": round(r1["bpp"] / ref_bpp, 4) if ref_bpp else "",
                "ref_note": ref_note,
                "mpps_r1": round(mpps[0], 2), "mpps_r2": round(mpps[1], 2) if R > 1 else "",
                "mpps_r3": round(mpps[2], 2) if R > 2 else "",
                "p95_us_r1": round(p95[0], 2), "p95_us_r2": round(p95[1], 2) if R > 1 else "",
                "p95_us_r3": round(p95[2], 2) if R > 2 else "",
                "ge2g_rounds": sum(1 for m in mpps if m >= 2000.0),
                "bpp_in_6_7": 1 if 6.0 <= r1["bpp"] <= 7.0 else 0,
                "scalar_ok": r1["scalar_ok"], "verify_failures": sum(x["verify_failures"] for x in rs),
            })
    with open(os.path.join(RES, "streams.csv"), "w", encoding="utf-8", newline="") as f:
        w = csv.DictWriter(f, fieldnames=list(streams_rows[0].keys()), lineterminator="\n")
        w.writeheader(); w.writerows(streams_rows)

    # ---------------- throughput.csv -----------------
    thr_rows = []
    for ri, rd in enumerate(rounds, start=1):
        for s in rd["streams"]:
            for it in s["items"]:
                dec = it["dec"]
                thr_rows.append({
                    "round": ri, "stream_id": s["id"], "layout": s["layout"], "policy": s["policy"],
                    "raw_kind": s["raw_kind"], "item": it["name"], "width": it["width"], "height": it["height"],
                    "pixels": it["pixels"], "bytes": it["bytes"], "bpp": round(it["bpp"], 6),
                    "median_ns": round(dec["median_ns"], 1), "p95_ns": round(dec["p95_ns"], 1),
                    "min_ns": round(dec["min_ns"], 1), "max_ns": round(dec["max_ns"], 1),
                    "mpps": round(dec["mpps"], 4), "p95_us": round(dec["p95_ns"] / 1000.0, 2),
                    "samples": len(dec["samples_ns"]), "scalar_ok": it["scalar_ok"],
                    "verify_failures": it["verify_failures"],
                    "loadavg_before": it.get("loadavg_before", ""), "loadavg_after": it.get("loadavg_after", ""),
                })
    with open(os.path.join(RES, "throughput.csv"), "w", encoding="utf-8", newline="") as f:
        w = csv.DictWriter(f, fieldnames=list(thr_rows[0].keys()), lineterminator="\n")
        w.writeheader(); w.writerows(thr_rows)

    # ---------------- group summary -----------------
    scopes = {
        "all_alpha": names,
        "real_system_asset": [n for n in names if items[n]["group"] == "real_system_asset"],
        "synthetic": [n for n in names if items[n]["group"] == "synthetic"],
        "sparse_alpha_zero_ge_45pct": [n for n in names if items[n]["alpha_zero_pct"] >= 45.0],
        "dense_alpha_zero_lt_45pct": [n for n in names if items[n]["alpha_zero_pct"] < 45.0],
    }

    def gstats(scope_names, sid):
        row0 = next(s for s in rounds[0]["streams"] if s["id"] == sid)
        bpp = [next(x for x in streams_rows if x["stream_id"] == sid and x["item"] == n)["bpp"] for n in scope_names]
        byts = [next(x for x in streams_rows if x["stream_id"] == sid and x["item"] == n)["bytes"] for n in scope_names]
        pxs = [items[n]["pixels"] for n in scope_names]
        out = {
            "n": len(scope_names), "stream_id": sid, "layout": row0["layout"], "policy": row0["policy"],
            "raw_kind": row0["raw_kind"],
            "weighted_bpp": 8.0 * sum(byts) / sum(pxs), "median_bpp": statistics.median(bpp),
            "total_bytes": sum(byts), "total_pixels": sum(pxs),
        }
        for r in range(1, R + 1):
            mpps = [item_result(sid, n, r)["dec"]["mpps"] for n in scope_names]
            medns = [item_result(sid, n, r)["dec"]["median_ns"] for n in scope_names]
            p95ms = [item_result(sid, n, r)["dec"]["p95_ns"] / 1e6 for n in scope_names]
            out["weighted_mpps_r%d" % r] = sum(pxs) / sum(medns) * 1000.0
            out["median_mpps_r%d" % r] = statistics.median(mpps)
            out["median_p95_ms_r%d" % r] = statistics.median(p95ms)
            out["ge2g_items_r%d" % r] = sum(1 for m in mpps if m >= 2000.0)
        out["all3_ge2g_items"] = sum(1 for n in scope_names if sum(1 for r in range(1, R + 1) if item_result(sid, n, r)["dec"]["mpps"] >= 2000.0) == R)
        return out

    group_rows = []
    for sname, snames in scopes.items():
        for sid in ALL_STREAMS:
            g = gstats(snames, sid)
            g["scope"] = sname
            group_rows.append(g)
    first = ["scope", "stream_id", "layout", "policy", "raw_kind", "n", "weighted_bpp", "median_bpp", "total_bytes", "total_pixels"]
    rest = [k for k in group_rows[0].keys() if k not in first and k != "scope"]
    keys = list(first) + [k for k in group_rows[0].keys() if k not in first and k != "scope"]
    with open(os.path.join(RES, "group_summary.csv"), "w", encoding="utf-8", newline="") as f:
        w = csv.DictWriter(f, fieldnames=keys, lineterminator="\n")
        w.writeheader(); w.writerows(group_rows)

    # ---------------- alpha_cost.csv & policy_gain.csv -----------------
    srows = {(r["stream_id"], r["item"]): r for r in streams_rows}

    def get(sid, nm):
        return srows[(sid, nm)]

    alpha_cost_rows = []
    for nm in names:
        it = items[nm]
        row = {"item": nm, "group": it["group"], "category": it["category"], "width": it["width"], "height": it["height"],
               "pixels": it["pixels"], "alpha_zero_pct": it["alpha_zero_pct"], "alpha_full_pct": it["alpha_full_pct"],
               "alpha_partial_pct": it["alpha_partial_pct"], "alpha_unique": it["alpha_unique"]}
        for p, tag in (("2_4", "24"), ("2_4_5", "245")):
            rgba = get("rgba32/" + p, nm); rgo = get("rgba_rgbonly/" + p, nm); rgb = get("rgb24/" + p, nm)
            yuva = get("yuva420p/" + p, nm); i420 = get("i420/" + p, nm); nv12 = get("nv12/" + p, nm); nv12a = get("nv12a/" + p, nm)
            row["rgba32_%s_bytes" % tag] = rgba["bytes"]; row["rgba32_%s_bpp" % tag] = rgba["bpp"]
            row["rgba_rgbonly_%s_bytes" % tag] = rgo["bytes"]; row["rgba_rgbonly_%s_bpp" % tag] = rgo["bpp"]
            row["rgb24_%s_bpp" % tag] = rgb["bpp"]
            row["alpha_add_rgba_%s_bytes" % tag] = rgba["bytes"] - rgo["bytes"]
            row["alpha_add_rgba_%s_bpp" % tag] = round(rgba["bpp"] - rgo["bpp"], 6)
            row["alpha_add_rgba_%s_pct" % tag] = round(100.0 * (rgba["bytes"] - rgo["bytes"]) / rgo["bytes"], 3)
            row["alpha_overhead_vs_flattened_%s_bpp" % tag] = round(rgba["bpp"] - rgb["bpp"], 6)
            row["yuva_%s_bytes" % tag] = yuva["bytes"]; row["yuva_%s_bpp" % tag] = yuva["bpp"]
            row["i420_%s_bytes" % tag] = i420["bytes"]; row["i420_%s_bpp" % tag] = i420["bpp"]
            row["nv12_%s_bytes" % tag] = nv12["bytes"]; row["nv12_%s_bpp" % tag] = nv12["bpp"]
            row["alpha_add_yuva_%s_bytes" % tag] = yuva["bytes"] - i420["bytes"]
            row["alpha_add_yuva_%s_bpp" % tag] = round(yuva["bpp"] - i420["bpp"], 6)
            row["alpha_add_yuva_%s_pct" % tag] = round(100.0 * (yuva["bytes"] - i420["bytes"]) / i420["bytes"], 3)
            row["alpha_share_yuva_%s_pct" % tag] = round(100.0 * (yuva["bytes"] - i420["bytes"]) / yuva["bytes"], 3)
            row["nv12a_%s_bpp" % tag] = nv12a["bpp"]
            row["alpha_add_nv12a_%s_bpp" % tag] = round(nv12a["bpp"] - nv12["bpp"], 6)
            row["qoi_rgba_bytes"] = int(it["qoi_rgba_bytes"]); row["qoi_rgba_bpp"] = round(it["qoi_rgba_bpp"], 6)
            row["rgba_%s_vs_qoi_ratio" % tag] = round(rgba["bpp"] / it["qoi_rgba_bpp"], 4)
            row["qoy_i420_bytes"] = int(it["qoy_i420_bytes"]); row["qoy_i420_bpp"] = round(it["qoy_i420_bpp"], 6)
            row["yuva_%s_vs_qoy_ratio" % tag] = round(yuva["bpp"] / it["qoy_i420_bpp"], 4) if it["qoy_i420_bpp"] else ""
        alpha_cost_rows.append(row)
    with open(os.path.join(RES, "alpha_cost.csv"), "w", encoding="utf-8", newline="") as f:
        w = csv.DictWriter(f, fieldnames=list(alpha_cost_rows[0].keys()), lineterminator="\n")
        w.writeheader(); w.writerows(alpha_cost_rows)

    policy_gain_rows = []
    for nm in names:
        it = items[nm]
        for layout in ("rgba32", "yuva420p", "nv12a", "rgb24", "rgba_rgbonly", "i420", "nv12"):
            a = get(layout + "/2_4", nm); b = get(layout + "/2_4_5", nm)
            speed_ratios = []
            for r in range(1, R + 1):
                ma = item_result(layout + "/2_4", nm, r)["dec"]["mpps"]
                mb = item_result(layout + "/2_4_5", nm, r)["dec"]["mpps"]
                speed_ratios.append(mb / ma if ma else 0.0)
            policy_gain_rows.append({
                "item": nm, "group": it["group"], "layout": layout,
                "bytes_2_4": a["bytes"], "bytes_2_4_5": b["bytes"], "saved_bytes": a["bytes"] - b["bytes"],
                "bpp_2_4": a["bpp"], "bpp_2_4_5": b["bpp"], "delta_bpp": round(b["bpp"] - a["bpp"], 6),
                "t5_blocks": b["tag_diff5"], "t5_check_saved_eq_6t5": int(a["bytes"] - b["bytes"] == 6 * b["tag_diff5"]),
                "speed_ratio_r1": round(speed_ratios[0], 4),
                "speed_ratio_r2": round(speed_ratios[1], 4) if R > 1 else "",
                "speed_ratio_r3": round(speed_ratios[2], 4) if R > 2 else "",
            })
    with open(os.path.join(RES, "policy_gain.csv"), "w", encoding="utf-8", newline="") as f:
        w = csv.DictWriter(f, fieldnames=list(policy_gain_rows[0].keys()), lineterminator="\n")
        w.writeheader(); w.writerows(policy_gain_rows)

    # ---------------- aggregate summary.json -----------------
    def agg_alpha_cost(scope_names, policy_tag):
        rows = [r for r in alpha_cost_rows if r["item"] in set(scope_names)]
        pxs = [r["pixels"] for r in rows]
        def wavg(key):
            return weighted([r[key] for r in rows], pxs)
        def wmed(key):
            return statistics.median([r[key] for r in rows])
        out = {
            "n": len(rows),
            "rgba32_%s_bpp_weighted" % policy_tag: 8.0 * sum(r["rgba32_%s_bytes" % policy_tag] for r in rows) / sum(pxs),
            "rgba_rgbonly_%s_bpp_weighted" % policy_tag: 8.0 * sum(r["rgba_rgbonly_%s_bytes" % policy_tag] for r in rows) / sum(pxs),
            "alpha_add_rgba_%s_bpp_weighted" % policy_tag: wavg("alpha_add_rgba_%s_bpp" % policy_tag),
            "alpha_add_rgba_%s_bpp_median" % policy_tag: wmed("alpha_add_rgba_%s_bpp" % policy_tag),
            "alpha_add_rgba_%s_pct_weighted" % policy_tag: round(100.0 * (sum(r["rgba32_%s_bytes" % policy_tag] for r in rows) / sum(r["rgba_rgbonly_%s_bytes" % policy_tag] for r in rows) - 1.0), 3),
            "yuva_%s_bpp_weighted" % policy_tag: 8.0 * sum(r["yuva_%s_bytes" % policy_tag] for r in rows) / sum(pxs),
            "i420_%s_bpp_weighted" % policy_tag: wavg("i420_%s_bpp" % policy_tag),
            "alpha_add_yuva_%s_bpp_weighted" % policy_tag: wavg("alpha_add_yuva_%s_bpp" % policy_tag),
            "alpha_add_yuva_%s_bpp_median" % policy_tag: wmed("alpha_add_yuva_%s_bpp" % policy_tag),
            "alpha_add_yuva_%s_pct_weighted" % policy_tag: round(100.0 * (sum(r["yuva_%s_bytes" % policy_tag] for r in rows) / sum(r["i420_%s_bytes" % policy_tag] for r in rows) - 1.0), 3),
            "alpha_share_yuva_%s_pct_weighted" % policy_tag: wavg("alpha_share_yuva_%s_pct" % policy_tag),
            "qoi_rgba_bpp_weighted": 8.0 * sum(r["qoi_rgba_bytes"] for r in rows) / sum(pxs),
            "rgba_%s_vs_qoi_weighted" % policy_tag: (8.0 * sum(r["rgba32_%s_bytes" % policy_tag] for r in rows) / sum(pxs)) / (8.0 * sum(r["qoi_rgba_bytes"] for r in rows) / sum(pxs)),
            "rgba_%s_vs_qoi_median" % policy_tag: wmed("rgba_%s_vs_qoi_ratio" % policy_tag),
            "qoy_i420_bpp_weighted": 8.0 * sum(r["qoy_i420_bytes"] for r in rows) / sum(pxs),
            "yuva_%s_vs_qoy_weighted" % policy_tag: (8.0 * sum(r["yuva_%s_bytes" % policy_tag] for r in rows) / sum(pxs)) / (8.0 * sum(r["qoy_i420_bytes"] for r in rows) / sum(pxs)),
            "yuva_%s_vs_qoy_median" % policy_tag: wmed("yuva_%s_vs_qoy_ratio" % policy_tag),
            "nv12a_%s_bpp_weighted" % policy_tag: 8.0 * sum(next(x for x in streams_rows if x["stream_id"] == "nv12a/" + ("2_4" if policy_tag == "24" else "2_4_5") and x["item"] == r["item"])["bytes"] for r in rows) / sum(pxs),
        }
        return out

    def speed_pair(layout, control, scope_names, r):
        ma = [item_result(layout + "/2_4_5", n, r)["dec"]["mpps"] for n in scope_names]
        mb = [item_result(control + "/2_4_5", n, r)["dec"]["mpps"] for n in scope_names]
        pxa = [item_result(layout + "/2_4_5", n, r)["pixels"] for n in scope_names]
        na = [item_result(layout + "/2_4_5", n, r)["dec"]["median_ns"] for n in scope_names]
        nb = [item_result(control + "/2_4_5", n, r)["dec"]["median_ns"] for n in scope_names]
        return {
            "weighted_mpps_alpha": sum(pxa) / sum(na) * 1000.0,
            "weighted_mpps_control": sum(pxa) / sum(nb) * 1000.0,
            "weighted_ratio": (sum(pxa) / sum(na)) / (sum(pxa) / sum(nb)),
            "median_item_ratio": statistics.median([a / b for a, b in zip(ma, mb)]),
            "items_alpha_slower_all_rounds": sum(1 for n in scope_names if all(item_result(layout + "/2_4_5", n, rr)["dec"]["mpps"] < item_result(control + "/2_4_5", n, rr)["dec"]["mpps"] for rr in range(1, R + 1))),
            "items_alpha_faster_all_rounds": sum(1 for n in scope_names if all(item_result(layout + "/2_4_5", n, rr)["dec"]["mpps"] > item_result(control + "/2_4_5", n, rr)["dec"]["mpps"] for rr in range(1, R + 1))),
        }

    summary = {
        "schema": "qoi-next-alpha-summary-v1",
        "rounds": R,
        "samples_per_round": rounds[0]["samples"],
        "warmup": rounds[0]["warmup"],
        "cpu_requested": rounds[0]["cpu_requested"],
        "cpu_pinned": rounds[0]["cpu_pinned"],
        "cpu_model": rounds[0]["cpu_model"],
        "compiler": rounds[0]["compiler"],
        "round_meta": [{"round": i + 1, "generated_utc": rd["generated_utc"], "loadavg_start": rd["loadavg_start"], "loadavg_end": rd["loadavg_end"],
                        "timed_samples": rd["timed_samples"], "verify_failures": rd["verify_failures"]} for i, rd in enumerate(rounds)],
        "alpha_cost": {scope: {p: agg_alpha_cost(sn, p) for p in ("24", "245")} for scope, sn in scopes.items()},
        "speed_alpha_vs_control_245": {scope: {layout: {("round%d" % r): speed_pair(layout, CTRL_MATCHED[layout], sn, r) for r in range(1, R + 1)} for layout in ("rgba32", "yuva420p", "nv12a")} for scope, sn in scopes.items()},
        "speed_alpha_vs_flattened_245": {scope: {layout: {("round%d" % r): speed_pair(layout, CTRL_FLATTENED[layout], sn, r) for r in range(1, R + 1)} for layout in ("rgba32", "yuva420p", "nv12a")} for scope, sn in scopes.items()},
        "check": {},
    }
    # policy gain aggregate
    pg = []
    for scope, sn in scopes.items():
        for layout in ("rgba32", "yuva420p", "nv12a", "rgb24", "rgba_rgbonly", "i420", "nv12"):
            rows = [r for r in policy_gain_rows if r["item"] in set(sn) and r["layout"] == layout]
            pxs = [items[r["item"]]["pixels"] for r in rows]
            pg.append({
                "scope": scope, "layout": layout,
                "saved_bytes": sum(r["saved_bytes"] for r in rows),
                "t5_blocks": sum(r["t5_blocks"] for r in rows),
                "all_saved_eq_6t5": all(r["t5_check_saved_eq_6t5"] for r in rows),
                "weighted_bpp_2_4": 8.0 * sum(r["bytes_2_4"] for r in rows) / sum(pxs),
                "weighted_bpp_2_4_5": 8.0 * sum(r["bytes_2_4_5"] for r in rows) / sum(pxs),
                "weighted_delta_bpp": 8.0 * (sum(r["bytes_2_4_5"] for r in rows) - sum(r["bytes_2_4"] for r in rows)) / sum(pxs),
                "median_speed_ratio": statistics.median([statistics.median([r["speed_ratio_r%d" % rr] for rr in range(1, R + 1) if r["speed_ratio_r%d" % rr] != ""]) for r in rows]),
            })
    summary["policy_gain"] = pg
    # criterion-like counts for alpha streams
    crit = {}
    for sid in ALL_STREAMS:
        rows = [r for r in streams_rows if r["stream_id"] == sid]
        crit[sid] = {
            "items": len(rows),
            "ge2g_all3": sum(1 for r in rows if r["ge2g_rounds"] == R),
            "ge2g_any": sum(1 for r in rows if r["ge2g_rounds"] > 0),
            "bpp_in_6_7": sum(r["bpp_in_6_7"] for r in rows),
            "both_all3": sum(1 for r in rows if r["ge2g_rounds"] == R and r["bpp_in_6_7"]),
            "bpp_min": min(r["bpp"] for r in rows), "bpp_max": max(r["bpp"] for r in rows),
            "bpp_median": statistics.median([r["bpp"] for r in rows]),
        }
    summary["criterion"] = crit
    for fn, key in (("verification.json", "verification"), ("verification_scalar.json", "verification_scalar"), ("ref_check_test.json", "ref_check_test"), ("ref_check_corpus.json", "ref_check_corpus")):
        p = os.path.join(RES, fn)
        if os.path.exists(p):
            with open(p, "r", encoding="utf-8") as f:
                j = json.load(f)
            summary["check"][key] = j.get("stats", {"checks": j.get("checks"), "failures": j.get("failures")})
    with open(os.path.join(RES, "summary.json"), "w", encoding="utf-8") as f:
        json.dump(summary, f, ensure_ascii=False, indent=1)

    # ---------------- summary.md (machine-generated tables) -----------------
    def fmt(x, nd=3):
        if isinstance(x, float):
            return ("%." + str(nd) + "f") % x
        return str(x)
    lines = []
    lines.append("# QOI Next round-5 alpha benchmark - auto-generated summary\n")
    lines.append("This file is generated by `summarize_alpha.py` from `results/round{1,2,3}.json`; the narrative report is `../REPORT.md`.\n")
    lines.append("## Round metadata\n")
    lines.append("| round | generated_utc | loadavg start | loadavg end | timed samples | verify failures |")
    lines.append("|---:|---|---|---|---:|---:|")
    for i, rd in enumerate(rounds, start=1):
        lines.append("| %d | %s | %s | %s | %d | %d |" % (i, rd["generated_utc"], rd["loadavg_start"], rd["loadavg_end"], rd["timed_samples"], rd["verify_failures"]))
    lines.append("")
    lines.append("- CPU requested/pinned: %s / %s; model: %s; compiler: %s; samples=%d warmup=%d" % (summary["cpu_requested"], summary["cpu_pinned"], summary["cpu_model"], summary["compiler"], summary["samples_per_round"], summary["warmup"]))
    lines.append("- bpp = 8 * stream bytes / (W*H), 32-byte header included. MP/s = pixels / median decode ns. P95 is the linear 95th percentile of the 25 ns samples per item/round.\n")

    lines.append("## 1. bpp by stream, all 15 alpha items (pixel-weighted)\n")
    lines.append("| stream | layout | policy | weighted bpp | median item bpp | total bytes |")
    lines.append("|---|---|---|---:|---:|---:|")
    for sid in ALL_STREAMS:
        g = next(x for x in group_rows if x["scope"] == "all_alpha" and x["stream_id"] == sid)
        lines.append("| %s | %s | %s | %s | %s | %d |" % (sid, g["layout"], g["policy"], fmt(g["weighted_bpp"]), fmt(g["median_bpp"]), g["total_bytes"]))
    lines.append("")
    lines.append("## 2. alpha cost by scope (pixel-weighted; alpha=1 minus matched alpha=0 control)\n")
    lines.append("| scope | policy | RGBA32 bpp | RGB-only ctrl bpp | alpha add bpp | add % | YUVA420P bpp | I420 ctrl bpp | alpha add bpp | add % | QOI RGBA bpp | RGBA/QOI | QOY I420 bpp | YUVA/QOY |")
    lines.append("|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|")
    for scope in ("all_alpha", "real_system_asset", "synthetic"):
        for p in ("24", "245"):
            a = summary["alpha_cost"][scope][p]
            lines.append("| %s | %s | %s | %s | %s | %s | %s | %s | %s | %s | %s | %s | %s | %s |" % (
                scope, p,
                fmt(a["rgba32_%s_bpp_weighted" % p]), fmt(a["rgba_rgbonly_%s_bpp_weighted" % p]),
                fmt(a["alpha_add_rgba_%s_bpp_weighted" % p]), fmt(a["alpha_add_rgba_%s_pct_weighted" % p]),
                fmt(a["yuva_%s_bpp_weighted" % p]), fmt(a["i420_%s_bpp_weighted" % p]),
                fmt(a["alpha_add_yuva_%s_bpp_weighted" % p]), fmt(a["alpha_add_yuva_%s_pct_weighted" % p]),
                fmt(a["qoi_rgba_bpp_weighted"]), fmt(a["rgba_%s_vs_qoi_weighted" % p]),
                fmt(a["qoy_i420_bpp_weighted"]), fmt(a["yuva_%s_vs_qoy_weighted" % p])))
    lines.append("")
    lines.append("## 3. decode throughput (MP/s, 25 samples; median of item medians and pixel-weighted)\n")
    lines.append("| stream | R1 weighted | R2 weighted | R3 weighted | R1 item median | R2 item median | R3 item median | median P95 ms R1/R2/R3 | items all-3 >=2G |")
    lines.append("|---|---:|---:|---:|---:|---:|---:|---|---:|")
    for sid in ALL_STREAMS:
        g = next(x for x in group_rows if x["scope"] == "all_alpha" and x["stream_id"] == sid)
        vals = [g.get("weighted_mpps_r%d" % r, float("nan")) for r in range(1, R + 1)] + [float("nan")] * (3 - R)
        meds = [g.get("median_mpps_r%d" % r, float("nan")) for r in range(1, R + 1)] + [float("nan")] * (3 - R)
        p95 = [g.get("median_p95_ms_r%d" % r, float("nan")) for r in range(1, R + 1)] + [float("nan")] * (3 - R)
        lines.append("| %s | %.0f | %.0f | %.0f | %.0f | %.0f | %.0f | %.1f / %.1f / %.1f | %d |" % (
            sid, vals[0], vals[1], vals[2], meds[0], meds[1], meds[2], p95[0], p95[1], p95[2], g["all3_ge2g_items"]))
    lines.append("")
    lines.append("## 4. alpha=1 vs alpha=0 decode speed ({2,4,5}; matched control and flattened control; pixel-weighted ratio = alpha/control, per round)\n")
    lines.append("| scope | pair | R1 weighted ratio | R2 | R3 | R1 median item ratio | items alpha slower all rounds | items alpha faster all rounds |")
    lines.append("|---|---|---:|---:|---:|---:|---:|---:|")
    for scope in ("all_alpha", "real_system_asset", "synthetic"):
        for layout in ("rgba32", "yuva420p", "nv12a"):
            for label, table in (("vs matched " + CTRL_MATCHED[layout], summary["speed_alpha_vs_control_245"]), ("vs flattened " + CTRL_FLATTENED[layout], summary["speed_alpha_vs_flattened_245"])):
                sp = table[scope][layout]
                rr = [sp["round%d" % r] for r in range(1, R + 1)] + [sp.get("round3", sp.get("round%d" % R, {}))] * 0
                w = [sp.get("round%d" % r, {}).get("weighted_ratio", 0) for r in range(1, 4)]
                md = [sp.get("round%d" % r, {}).get("median_item_ratio", 0) for r in range(1, 4)]
                sl = sp.get("round1", {}).get("items_alpha_slower_all_rounds", 0)
                fa = sp.get("round1", {}).get("items_alpha_faster_all_rounds", 0)
                lines.append("| %s | %s %s | %.3f | %.3f | %.3f | %.3f | %d | %d |" % (scope, layout, label, w[0], w[1], w[2], md[0], sl, fa))
    lines.append("")
    lines.append("## 5. {2,4,5} vs {2,4} for alpha layouts: bytes saved / T5 blocks / speed ratio (pixel-weighted summary)\n")
    lines.append("| scope | layout | saved bytes | T5 blocks | saved==6*T5 | weighted bpp 2_4 -> 2_4_5 | median item speed ratio |")
    lines.append("|---|---|---:|---:|---|---|---:|")
    for scope in ("all_alpha", "real_system_asset", "synthetic"):
        for layout in ("rgba32", "yuva420p", "nv12a"):
            g = next(x for x in summary["policy_gain"] if x["scope"] == scope and x["layout"] == layout)
            lines.append("| %s | %s | %d | %d | %s | %s -> %s | %s |" % (
                scope, layout, g["saved_bytes"], g["t5_blocks"], g["all_saved_eq_6t5"], fmt(g["weighted_bpp_2_4"]), fmt(g["weighted_bpp_2_4_5"]), fmt(g["median_speed_ratio"], 3)))
    lines.append("")
    lines.append("## 6. Criterion-style counts per stream (descriptive; alpha has no fixed 6-7 bpp target)\n")
    lines.append("| stream | items | bpp min | bpp median | bpp max | bpp in 6-7 | all-3 rounds >=2G | any round >=2G | both |")
    lines.append("|---|---:|---:|---:|---:|---:|---:|---:|---:|")
    for sid in ALL_STREAMS:
        c = crit[sid]
        lines.append("| %s | %d | %s | %s | %s | %d | %d | %d | %d |" % (sid, c["items"], fmt(c["bpp_min"]), fmt(c["bpp_median"]), fmt(c["bpp_max"]), c["bpp_in_6_7"], c["ge2g_all3"], c["ge2g_any"], c["both_all3"]))
    lines.append("")
    lines.append("## 7. Check summaries attached\n")
    lines.append("```json")
    lines.append(json.dumps(summary["check"], ensure_ascii=False, indent=1))
    lines.append("```")
    lines.append("")
    with open(os.path.join(RES, "summary.md"), "w", encoding="utf-8") as f:
        f.write("\n".join(lines))
    print("wrote streams.csv (%d), throughput.csv (%d), alpha_cost.csv (%d), policy_gain.csv (%d), group_summary.csv (%d), summary.json, summary.md" % (
        len(streams_rows), len(thr_rows), len(alpha_cost_rows), len(policy_gain_rows), len(group_rows)))


if __name__ == "__main__":
    main()
