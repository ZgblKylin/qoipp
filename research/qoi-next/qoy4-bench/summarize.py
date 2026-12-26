#!/usr/bin/env python3
"""Summarize round-6 qoy4-bench JSON rounds into JSON/CSV/Markdown tables."""
import csv
import glob
import json
import os
import statistics

HERE = os.path.dirname(os.path.abspath(__file__))
RESULTS = os.path.join(HERE, "results")
ITEMS_TSV = os.path.normpath(os.path.join(HERE, "..", "alpha", "items_alpha.tsv"))
DIRS = ("encode", "decode")
ENC_OPS = ["qoy4_core", "qoy4_e2e", "conv_planar_to_blocks", "qoypp_yuva420p",
           "qnalpha_yuva420p_2_4", "qnalpha_yuva420p_2_4_5",
           "qoi_rgba32", "qnalpha_rgba32_2_4", "qnalpha_rgba32_2_4_5"]
DEC_OPS = ["qoy4_core", "qoy4_e2e", "conv_blocks_to_planar", "qoypp_yuva420p",
           "qnalpha_yuva420p_2_4", "qnalpha_yuva420p_2_4_5",
           "qoi_rgba32", "qnalpha_rgba32_2_4", "qnalpha_rgba32_2_4_5"]
OPS = {"encode": ENC_OPS, "decode": DEC_OPS}
STREAM_KEYS = ["qoy4", "qoypp_yuva420p", "qnalpha_yuva420p_2_4", "qnalpha_yuva420p_2_4_5",
               "qoi_rgba32", "qnalpha_rgba32_2_4", "qnalpha_rgba32_2_4_5"]


def median(vals):
    vals = [v for v in vals if v is not None]
    return statistics.median(vals) if vals else None


def ratio(a, b):
    if a is None or b is None or b == 0:
        return None
    return a / b


def rnd(x, nd=6):
    return None if x is None else round(float(x), nd)


def fmt(x, nd=3):
    if x is None:
        return ""
    return ("%." + str(nd) + "f") % x


def load_rounds():
    rounds = []
    for p in sorted(glob.glob(os.path.join(RESULTS, "round*.json"))):
        with open(p, encoding="utf-8") as f:
            j = json.load(f)
        if j.get("schema") != "qoi-next-qoy4-bench-v1":
            raise SystemExit("unexpected schema in " + p)
        rounds.append(j)
    rounds.sort(key=lambda j: j["round"])
    if not rounds:
        raise SystemExit("no round*.json in " + RESULTS)
    return rounds


def main():
    rounds = load_rounds()
    rnums = [j["round"] for j in rounds]
    first = rounds[0]
    its0 = first["items"]
    names = [it["name"] for it in its0]
    meta = {it["name"]: it for it in its0}
    total_pixels = sum(it["pixels"] for it in its0)

    # ---- checks ----
    round_checks = []
    for j in rounds:
        round_checks.append({
            "round": j["round"], "generated_utc": j["generated_utc"],
            "loadavg_start": j["loadavg_start"], "loadavg_end": j["loadavg_end"],
            "cpu_requested": j["cpu_requested"], "cpu_pinned": j["cpu_pinned"],
            "samples": j["samples"], "warmup": j["warmup"], "instr_samples": j["instr_samples"],
            "timed_samples": j["timed_samples"], "verified_timed_samples": j["verified_timed_samples"],
            "verify_failures": j["verify_failures"],
            "instr_samples_total": j["instr_samples_total"],
            "verified_instr_samples": j["verified_instr_samples"],
            "instr_verify_failures": j["instr_verify_failures"],
            "perf_available": j["perf_available"],
            "items_count": j["items_count"],
        })
    checks = {
        "rounds": round_checks,
        "timed_samples_total": sum(j["timed_samples"] for j in rounds),
        "verified_timed_total": sum(j["verified_timed_samples"] for j in rounds),
        "verify_failures_total": sum(j["verify_failures"] for j in rounds),
        "instr_samples_total": sum(j["instr_samples_total"] for j in rounds),
        "verified_instr_total": sum(j["verified_instr_samples"] for j in rounds),
        "instr_verify_failures_total": sum(j["instr_verify_failures"] for j in rounds),
        "perf_available_all": all(j["perf_available"] for j in rounds),
        "perf_multiplexed_any": any(o["perf"].get("multiplexed") for j in rounds for it in j["items"]
                                    for d in DIRS for o in it["ops"][d]),
        "all_op_perf_available": all(o["perf"]["available"] for j in rounds for it in j["items"]
                                     for d in DIRS for o in it["ops"][d]),
        "per_op_verified_counts_complete": all(
            o["verified_samples"] == j["samples"] and o["perf_verified_samples"] == j["instr_samples"]
            for j in rounds for it in j["items"] for d in DIRS for o in it["ops"][d]),
        "qoi_tsv_match_all": all(it["qoi_tsv_match"] for j in rounds for it in j["items"]),
        "qoypp_stream_equals_qoy4_all": all(
            it["stream_bytes"]["qoy4"] == it["stream_bytes"]["qoypp_yuva420p"]
            for j in rounds for it in j["items"]),
        "qoi_tsv_bytes": {it["name"]: it["tsv_qoi_rgba_bytes"] for it in its0},
    }
    # stream sizes and item membership stable across rounds
    stable = True
    for j in rounds:
        if [it["name"] for it in j["items"]] != names:
            stable = False
            continue
        for it in j["items"]:
            if it["stream_bytes"] != meta[it["name"]]["stream_bytes"]:
                stable = False
    checks["stream_sizes_stable_across_rounds"] = stable
    checks["all_verify_zero"] = (checks["verify_failures_total"] == 0 and
                                 checks["instr_verify_failures_total"] == 0)

    # ---- op lookup ----
    DATA = {}
    OP_GROUP = {}
    for j in rounds:
        for it in j["items"]:
            for direction in DIRS:
                for o in it["ops"][direction]:
                    DATA[(j["round"], it["name"], direction, o["op"])] = o
                    OP_GROUP[(direction, o["op"])] = o["group"]

    def find_op(j, name, direction, op):
        return DATA[(j["round"], name, direction, op)]

    def weighted_round(j, direction, op):
        its = j["items"]
        recs = [find_op(j, it["name"], direction, op) for it in its]
        P = sum(it["pixels"] for it in its)
        sum_ns = sum(o["median_ns"] for o in recs)
        wmpps = P * 1e3 / sum_ns if sum_ns > 0 else None
        item_mpps = [it["pixels"] * 1e3 / o["median_ns"] for it, o in zip(its, recs) if o["median_ns"] > 0]
        p95_ms = [o["p95_ns"] / 1e6 for o in recs]
        perf_ok = all(o["perf"]["available"] and o["perf"]["median_instr"] >= 0 for o in recs)
        cyc_ok = perf_ok and all(o["perf"]["median_cycles"] >= 0 for o in recs)
        br_ok = perf_ok and all(o["perf"]["median_branches"] >= 0 for o in recs)
        ms_ok = perf_ok and all(o["perf"]["median_misses"] >= 0 for o in recs)
        inb = sum(o["input_bytes"] for o in recs)
        instr_w = sum(o["perf"]["median_instr"] for o in recs) / inb if perf_ok and inb > 0 else None
        cyc_w = sum(o["perf"]["median_cycles"] for o in recs) / inb if cyc_ok and inb > 0 else None
        br_w = sum(o["perf"]["median_branches"] for o in recs) / inb if br_ok and inb > 0 else None
        ms_w = sum(o["perf"]["median_misses"] for o in recs) / inb if ms_ok and inb > 0 else None
        instr_med = median([o["perf"]["instr_per_byte"] for o in recs]) if perf_ok else None
        return {
            "weighted_mpps": wmpps,
            "item_median_mpps": median(item_mpps),
            "median_p95_ms": median(p95_ms),
            "max_p95_ms": max(p95_ms) if p95_ms else None,
            "perf_ok": perf_ok,
            "instr_per_byte_weighted": instr_w,
            "instr_per_byte_item_median": instr_med,
            "cycles_per_byte_weighted": cyc_w,
            "branches_per_byte_weighted": br_w,
            "misses_per_byte_weighted": ms_w,
            "input_bytes": inb,
        }

    W = {}
    for j in rounds:
        r = j["round"]
        W[r] = {}
        for direction in DIRS:
            W[r][direction] = {op: weighted_round(j, direction, op) for op in OPS[direction]}

    # ---- weighted aggregation across rounds ----
    weighted_out = {}
    for direction in DIRS:
        weighted_out[direction] = {}
        for op in OPS[direction]:
            per = [W[r][direction][op] for r in rnums]
            weighted_out[direction][op] = {
                "weighted_mpps_rounds": [rnd(x["weighted_mpps"], 3) for x in per],
                "weighted_mpps_median": rnd(median([x["weighted_mpps"] for x in per]), 3),
                "weighted_mpps_min": rnd(min(x["weighted_mpps"] for x in per), 3),
                "weighted_mpps_max": rnd(max(x["weighted_mpps"] for x in per), 3),
                "item_median_mpps_rounds": [rnd(x["item_median_mpps"], 3) for x in per],
                "item_median_mpps_median": rnd(median([x["item_median_mpps"] for x in per]), 3),
                "median_p95_ms_rounds": [rnd(x["median_p95_ms"], 6) for x in per],
                "median_p95_ms_median": rnd(median([x["median_p95_ms"] for x in per]), 6),
                "max_p95_ms_rounds": [rnd(x["max_p95_ms"], 6) for x in per],
                "instr_per_byte_weighted_rounds": [rnd(x["instr_per_byte_weighted"], 6) for x in per],
                "instr_per_byte_weighted_median": rnd(median([x["instr_per_byte_weighted"] for x in per]), 6),
                "instr_per_byte_item_median_rounds": [rnd(x["instr_per_byte_item_median"], 6) for x in per],
                "instr_per_byte_item_median_median": rnd(median([x["instr_per_byte_item_median"] for x in per]), 6),
                "cycles_per_byte_weighted_median": rnd(median([x["cycles_per_byte_weighted"] for x in per]), 6),
                "branches_per_byte_weighted_median": rnd(median([x["branches_per_byte_weighted"] for x in per]), 6),
                "misses_per_byte_weighted_median": rnd(median([x["misses_per_byte_weighted"] for x in per]), 6),
                "perf_ok_rounds": [x["perf_ok"] for x in per],
            }

    # ---- per-item aggregation across rounds ----
    AGG = {}
    for name in names:
        P = meta[name]["pixels"]
        for direction in DIRS:
            for op in OPS[direction]:
                recs = [find_op(next(j for j in rounds if j["round"] == r), name, direction, op) for r in rnums]
                mpps_r = [P * 1e3 / o["median_ns"] for o in recs]
                AGG[(name, direction, op)] = {
                    "mpps_rounds": [rnd(x, 3) for x in mpps_r],
                    "mpps_median": rnd(median(mpps_r), 3),
                    "median_ns_rounds": [rnd(o["median_ns"], 2) for o in recs],
                    "median_ns_median": rnd(median([o["median_ns"] for o in recs]), 2),
                    "p95_ns_rounds": [rnd(o["p95_ns"], 2) for o in recs],
                    "p95_ms_rounds": [rnd(o["p95_ns"] / 1e6, 6) for o in recs],
                    "p95_ms_median": rnd(median([o["p95_ns"] / 1e6 for o in recs]), 6),
                    "instr_per_byte_rounds": [rnd(o["perf"]["instr_per_byte"] if o["perf"]["available"] else None, 6) for o in recs],
                    "instr_per_byte_median": rnd(median([o["perf"]["instr_per_byte"] for o in recs if o["perf"]["available"]]), 6),
                    "cycles_per_byte_median": rnd(median([o["perf"]["cycles_per_byte"] for o in recs if o["perf"]["available"] and o["perf"]["cycles_per_byte"] >= 0]), 6),
                    "branches_per_byte_median": rnd(median([o["perf"]["branches_per_byte"] for o in recs if o["perf"]["available"] and o["perf"]["branches_per_byte"] >= 0]), 6),
                    "misses_per_byte_median": rnd(median([o["perf"]["misses_per_byte"] for o in recs if o["perf"]["available"] and o["perf"]["misses_per_byte"] >= 0]), 6),
                    "verified_samples_total": sum(o["verified_samples"] for o in recs),
                    "perf_verified_samples_total": sum(o["perf_verified_samples"] for o in recs),
                    "verify_failures_total": sum(o["verify_failures"] for o in recs),
                    "input_bytes": recs[0]["input_bytes"],
                }

    # ---- bitrate ----
    bitrate = {"total_pixels": total_pixels, "streams": {}, "per_item": [], "ratios_weighted": {}}
    stream_total = {}
    for k in STREAM_KEYS:
        total_b = sum(it["stream_bytes"][k] for it in its0)
        stream_total[k] = total_b
        bpps = [it["stream_bytes"][k] * 8.0 / it["pixels"] for it in its0]
        bitrate["streams"][k] = {
            "total_bytes": total_b,
            "weighted_bpp": rnd(total_b * 8.0 / total_pixels, 6),
            "item_median_bpp": rnd(median(bpps), 6),
            "item_min_bpp": rnd(min(bpps), 6),
            "item_max_bpp": rnd(max(bpps), 6),
        }
    bitrate["ratios_weighted"] = {
        "qnalpha_yuva420p_2_4_over_qoy4_bpp": rnd(stream_total["qnalpha_yuva420p_2_4"] / stream_total["qoy4"], 6),
        "qnalpha_yuva420p_2_4_5_over_qoy4_bpp": rnd(stream_total["qnalpha_yuva420p_2_4_5"] / stream_total["qoy4"], 6),
        "qnalpha_rgba32_2_4_over_qoi_rgba32_bpp": rnd(stream_total["qnalpha_rgba32_2_4"] / stream_total["qoi_rgba32"], 6),
        "qnalpha_rgba32_2_4_5_over_qoi_rgba32_bpp": rnd(stream_total["qnalpha_rgba32_2_4_5"] / stream_total["qoi_rgba32"], 6),
        "qoy4_over_qoi_rgba32_bpp": rnd(stream_total["qoy4"] / stream_total["qoi_rgba32"], 6),
        "qnalpha_yuva420p_2_4_5_over_qnalpha_yuva420p_2_4_bpp": rnd(stream_total["qnalpha_yuva420p_2_4_5"] / stream_total["qnalpha_yuva420p_2_4"], 6),
    }
    max_ratio_item = None
    min_ratio_item = None
    for it in its0:
        b = it["bpp"]
        row = {
            "name": it["name"], "group": it["group"], "width": it["width"], "height": it["height"],
            "pixels": it["pixels"], "stream_bytes": it["stream_bytes"], "bpp": b,
            "ratios": {
                "yuva_2_4_over_qoy4": rnd(b["qnalpha_yuva420p_2_4"] / b["qoy4"], 6),
                "yuva_2_4_5_over_qoy4": rnd(b["qnalpha_yuva420p_2_4_5"] / b["qoy4"], 6),
                "rgba_2_4_over_qoi": rnd(b["qnalpha_rgba32_2_4"] / b["qoi_rgba32"], 6),
                "rgba_2_4_5_over_qoi": rnd(b["qnalpha_rgba32_2_4_5"] / b["qoi_rgba32"], 6),
                "qoy4_over_qoi_rgba32": rnd(b["qoy4"] / b["qoi_rgba32"], 6),
            },
        }
        bitrate["per_item"].append(row)
        r = row["ratios"]["yuva_2_4_5_over_qoy4"]
        if max_ratio_item is None or r > max_ratio_item[1]:
            max_ratio_item = (it["name"], r)
        if min_ratio_item is None or r < min_ratio_item[1]:
            min_ratio_item = (it["name"], r)
    bitrate["yuva_2_4_5_over_qoy4_max_item"] = {"name": max_ratio_item[0], "ratio": max_ratio_item[1]}
    bitrate["yuva_2_4_5_over_qoy4_min_item"] = {"name": min_ratio_item[0], "ratio": min_ratio_item[1]}

    # QOY3 I420 baseline from round-3 items TSV (context only; alpha cost of QOY).
    qoy3_by_name = {}
    try:
        with open(ITEMS_TSV, encoding="utf-8") as f:
            for row in csv.DictReader(f, delimiter="\t"):
                qoy3_by_name[row["name"]] = int(row["qoy_i420_bytes"])
    except OSError:
        qoy3_by_name = {}
    if all(n in qoy3_by_name for n in names):
        q3 = sum(qoy3_by_name[n] for n in names)
        q4 = stream_total["qoy4"]
        bitrate["context_qoy3_i420"] = {
            "source": "research/qoi-next/alpha/items_alpha.tsv qoy_i420_bytes (round-3 baseline, not remeasured here)",
            "total_bytes": q3, "weighted_bpp": rnd(q3 * 8.0 / total_pixels, 6),
            "qoy4_alpha_delta_bytes": q4 - q3,
            "qoy4_alpha_delta_bpp": rnd((q4 - q3) * 8.0 / total_pixels, 6),
            "qoy4_alpha_delta_pct": rnd((q4 - q3) * 100.0 / q3, 3),
        }

    # ---- ratios (speed); every ratio is numerator/denominator ----
    ratio_defs = {
        "encode": [
            ("qnalpha_yuva420p_2_4_over_qoy4_core", "qnalpha_yuva420p_2_4", "qoy4_core"),
            ("qnalpha_yuva420p_2_4_5_over_qoy4_core", "qnalpha_yuva420p_2_4_5", "qoy4_core"),
            ("qnalpha_yuva420p_2_4_over_qoy4_e2e", "qnalpha_yuva420p_2_4", "qoy4_e2e"),
            ("qnalpha_yuva420p_2_4_5_over_qoy4_e2e", "qnalpha_yuva420p_2_4_5", "qoy4_e2e"),
            ("qoypp_yuva420p_over_qoy4_core", "qoypp_yuva420p", "qoy4_core"),
            ("qoypp_yuva420p_over_qoy4_e2e", "qoypp_yuva420p", "qoy4_e2e"),
            ("qnalpha_rgba32_2_4_over_qoi_rgba32", "qnalpha_rgba32_2_4", "qoi_rgba32"),
            ("qnalpha_rgba32_2_4_5_over_qoi_rgba32", "qnalpha_rgba32_2_4_5", "qoi_rgba32"),
            ("qoy4_e2e_over_qoy4_core", "qoy4_e2e", "qoy4_core"),
            ("qoy4_core_over_qoy4_e2e", "qoy4_core", "qoy4_e2e"),
            ("conv_planar_to_blocks_over_qoy4_core", "conv_planar_to_blocks", "qoy4_core"),
            ("qoypp_yuva420p_over_qnalpha_yuva420p_2_4_5", "qoypp_yuva420p", "qnalpha_yuva420p_2_4_5"),
            ("qoi_rgba32_over_qnalpha_rgba32_2_4_5", "qoi_rgba32", "qnalpha_rgba32_2_4_5"),
        ],
        "decode": [
            ("qnalpha_yuva420p_2_4_over_qoy4_core", "qnalpha_yuva420p_2_4", "qoy4_core"),
            ("qnalpha_yuva420p_2_4_5_over_qoy4_core", "qnalpha_yuva420p_2_4_5", "qoy4_core"),
            ("qnalpha_yuva420p_2_4_over_qoy4_e2e", "qnalpha_yuva420p_2_4", "qoy4_e2e"),
            ("qnalpha_yuva420p_2_4_5_over_qoy4_e2e", "qnalpha_yuva420p_2_4_5", "qoy4_e2e"),
            ("qoypp_yuva420p_over_qoy4_core", "qoypp_yuva420p", "qoy4_core"),
            ("qoypp_yuva420p_over_qoy4_e2e", "qoypp_yuva420p", "qoy4_e2e"),
            ("qnalpha_rgba32_2_4_over_qoi_rgba32", "qnalpha_rgba32_2_4", "qoi_rgba32"),
            ("qnalpha_rgba32_2_4_5_over_qoi_rgba32", "qnalpha_rgba32_2_4_5", "qoi_rgba32"),
            ("qoy4_e2e_over_qoy4_core", "qoy4_e2e", "qoy4_core"),
            ("qoy4_core_over_qoy4_e2e", "qoy4_core", "qoy4_e2e"),
            ("conv_blocks_to_planar_over_qoy4_core", "conv_blocks_to_planar", "qoy4_core"),
            ("qoypp_yuva420p_over_qnalpha_yuva420p_2_4_5", "qoypp_yuva420p", "qnalpha_yuva420p_2_4_5"),
            ("qoi_rgba32_over_qnalpha_rgba32_2_4_5", "qoi_rgba32", "qnalpha_rgba32_2_4_5"),
        ],
    }
    ratios = {}
    for direction in DIRS:
        ratios[direction] = {}
        for label, a, b in ratio_defs[direction]:
            wr = [ratio(W[r][direction][a]["weighted_mpps"], W[r][direction][b]["weighted_mpps"]) for r in rnums]
            imr = [ratio(W[r][direction][a]["item_median_mpps"], W[r][direction][b]["item_median_mpps"]) for r in rnums]
            per_item = [ratio(AGG[(n, direction, a)]["mpps_median"], AGG[(n, direction, b)]["mpps_median"]) for n in names]
            ratios[direction][label] = {
                "weighted_ratio_rounds": [rnd(x, 6) for x in wr],
                "weighted_ratio_median": rnd(median(wr), 6),
                "item_median_ratio_rounds": [rnd(x, 6) for x in imr],
                "item_median_ratio_median": rnd(median(imr), 6),
                "per_item_ratio_median": rnd(median(per_item), 6),
                "per_item_ratio_min": rnd(min(per_item), 6),
                "per_item_ratio_max": rnd(max(per_item), 6),
                "per_item_ratio_all_gt_1": all(x is not None and x > 1.0 for x in per_item),
            }

    # ---- per-item summary ----
    per_item_summary = {}
    for name in names:
        m = meta[name]
        ops = {}
        for direction in DIRS:
            ops[direction] = {op: AGG[(name, direction, op)] for op in OPS[direction]}
        per_item_summary[name] = {
            "group": m["group"], "category": m["category"], "width": m["width"], "height": m["height"],
            "pixels": m["pixels"], "rgba_bytes": m["rgba_bytes"], "yuva_bytes": m["yuva_bytes"],
            "blocks_bytes": m["blocks_bytes"], "stream_bytes": m["stream_bytes"], "bpp": m["bpp"],
            "ops": ops,
        }

    summary = {
        "schema": "qoi-next-qoy4-bench-summary-v1",
        "source_rounds": rnums,
        "samples": first["samples"], "warmup": first["warmup"], "instr_samples": first["instr_samples"],
        "compiler": first["compiler"], "cpu_model": first["cpu_model"],
        "cpu_requested": first["cpu_requested"], "build_flags": first["build_flags"],
        "checks": checks,
        "bitrate": bitrate,
        "weighted": weighted_out,
        "ratios": ratios,
        "per_item": per_item_summary,
    }
    with open(os.path.join(RESULTS, "summary.json"), "w", encoding="utf-8") as f:
        json.dump(summary, f, ensure_ascii=False, indent=1)
        f.write("\n")
    with open(os.path.join(RESULTS, "checks.json"), "w", encoding="utf-8") as f:
        json.dump(checks, f, ensure_ascii=False, indent=1)
        f.write("\n")

    # ---- weighted_by_round.csv ----
    with open(os.path.join(RESULTS, "weighted_by_round.csv"), "w", encoding="utf-8", newline="") as f:
        w = csv.writer(f)
        w.writerow(["round", "direction", "op", "weighted_mpps", "item_median_mpps", "median_p95_ms",
                    "max_p95_ms", "instr_per_byte_weighted", "instr_per_byte_item_median",
                    "cycles_per_byte_weighted", "branches_per_byte_weighted", "misses_per_byte_weighted",
                    "perf_ok"])
        for r in rnums:
            for direction in DIRS:
                for op in OPS[direction]:
                    s = W[r][direction][op]
                    w.writerow([r, direction, op, fmt(s["weighted_mpps"], 3), fmt(s["item_median_mpps"], 3),
                                fmt(s["median_p95_ms"], 6), fmt(s["max_p95_ms"], 6),
                                fmt(s["instr_per_byte_weighted"], 6), fmt(s["instr_per_byte_item_median"], 6),
                                fmt(s["cycles_per_byte_weighted"], 6), fmt(s["branches_per_byte_weighted"], 6),
                                fmt(s["misses_per_byte_weighted"], 6), "1" if s["perf_ok"] else "0"])

    # ---- per_item_round.csv ----
    with open(os.path.join(RESULTS, "per_item_round.csv"), "w", encoding="utf-8", newline="") as f:
        w = csv.writer(f)
        w.writerow(["round", "item", "group", "width", "height", "pixels", "direction", "op", "op_group",
                    "input_bytes", "median_ns", "p95_ns", "min_ns", "max_ns", "mean_ns", "mpps",
                    "verified_samples", "verify_failures", "perf_available", "perf_multiplexed",
                    "median_instr", "median_cycles", "median_branches", "median_misses",
                    "instr_per_byte", "cycles_per_byte", "branches_per_byte", "misses_per_byte"])
        for j in rounds:
            for it in j["items"]:
                for direction in DIRS:
                    for o in it["ops"][direction]:
                        p = o["perf"]
                        w.writerow([j["round"], it["name"], it["group"], it["width"], it["height"],
                                    it["pixels"], direction, o["op"], o["group"], o["input_bytes"],
                                    fmt(o["median_ns"], 2), fmt(o["p95_ns"], 2), fmt(o["min_ns"], 2),
                                    fmt(o["max_ns"], 2), fmt(o["mean_ns"], 2), fmt(o["mpps"], 3),
                                    o["verified_samples"], o["verify_failures"],
                                    "1" if p["available"] else "0", "1" if p["multiplexed"] else "0",
                                    fmt(p["median_instr"], 1), fmt(p["median_cycles"], 1),
                                    fmt(p["median_branches"], 1), fmt(p["median_misses"], 1),
                                    fmt(p["instr_per_byte"], 6), fmt(p["cycles_per_byte"], 6),
                                    fmt(p["branches_per_byte"], 6), fmt(p["misses_per_byte"], 6)])

    # ---- per_item_aggregated.csv ----
    agg_header = ["item", "group", "width", "height", "pixels", "direction", "op", "op_group",
                  "mpps_median", "median_ns_median", "p95_ms_median",
                  "verified_samples_total", "verify_failures_total",
                  "instr_per_byte_median", "cycles_per_byte_median", "branches_per_byte_median",
                  "misses_per_byte_median"]
    for r in rnums:
        agg_header.append("mpps_r%d" % r)
    for r in rnums:
        agg_header.append("instr_per_byte_r%d" % r)
    with open(os.path.join(RESULTS, "per_item_aggregated.csv"), "w", encoding="utf-8", newline="") as f:
        w = csv.writer(f)
        w.writerow(agg_header)
        for name in names:
            m = meta[name]
            for direction in DIRS:
                for op in OPS[direction]:
                    a = AGG[(name, direction, op)]
                    row = [name, m["group"], m["width"], m["height"], m["pixels"], direction, op,
                           OP_GROUP[(direction, op)],
                           fmt(a["mpps_median"], 3), fmt(a["median_ns_median"], 2), fmt(a["p95_ms_median"], 6),
                           a["verified_samples_total"], a["verify_failures_total"],
                           fmt(a["instr_per_byte_median"], 6), fmt(a["cycles_per_byte_median"], 6),
                           fmt(a["branches_per_byte_median"], 6), fmt(a["misses_per_byte_median"], 6)]
                    row += [fmt(x, 3) for x in a["mpps_rounds"]]
                    row += [fmt(x, 6) for x in a["instr_per_byte_rounds"]]
                    w.writerow(row)

    # ---- per_item.csv (wide) ----
    selected_di = {
        "encode": ["qoy4_core", "qoy4_e2e", "conv_planar_to_blocks", "qoypp_yuva420p",
                   "qnalpha_yuva420p_2_4", "qnalpha_yuva420p_2_4_5",
                   "qoi_rgba32", "qnalpha_rgba32_2_4", "qnalpha_rgba32_2_4_5"],
        "decode": ["qoy4_core", "qoy4_e2e", "conv_blocks_to_planar", "qoypp_yuva420p",
                   "qnalpha_yuva420p_2_4", "qnalpha_yuva420p_2_4_5",
                   "qoi_rgba32", "qnalpha_rgba32_2_4", "qnalpha_rgba32_2_4_5"],
    }
    perf_ops_d = {
        "encode": ["qoy4_core", "qoy4_e2e", "conv_planar_to_blocks", "qoypp_yuva420p",
                   "qnalpha_yuva420p_2_4_5", "qoi_rgba32", "qnalpha_rgba32_2_4_5"],
        "decode": ["qoy4_core", "qoy4_e2e", "conv_blocks_to_planar", "qoypp_yuva420p",
                   "qnalpha_yuva420p_2_4_5", "qoi_rgba32", "qnalpha_rgba32_2_4_5"],
    }
    perf_ops = perf_ops_d["encode"]
    p95_ops = ["qoy4_core", "qoy4_e2e", "qoypp_yuva420p", "qnalpha_yuva420p_2_4_5",
               "qoi_rgba32", "qnalpha_rgba32_2_4_5"]
    wide_header = ["item", "group", "width", "height", "pixels"]
    bpp_cols = ["qoy4", "qoypp_yuva420p", "qnalpha_yuva420p_2_4", "qnalpha_yuva420p_2_4_5",
                "qoi_rgba32", "qnalpha_rgba32_2_4", "qnalpha_rgba32_2_4_5"]
    wide_header += ["bpp_" + k for k in bpp_cols]
    wide_header += ["ratio_yuva_2_4_over_qoy4_bpp", "ratio_yuva_2_4_5_over_qoy4_bpp",
                    "ratio_rgba_2_4_over_qoi_bpp", "ratio_rgba_2_4_5_over_qoi_bpp",
                    "ratio_qoy4_over_qoi_rgba_bpp"]
    for d in DIRS:
        for op in selected_di[d]:
            wide_header.append("%s_mpps_%s" % (d, op))
    for d in DIRS:
        for op in p95_ops:
            wide_header.append("%s_p95_ms_%s" % (d, op))
    for d in DIRS:
        for op in perf_ops_d[d]:
            wide_header.append("%s_instr_per_byte_%s" % (d, op))
    speed_ratio_defs = [
        ("encode", "yuva_2_4_over_qoy4_core", "qnalpha_yuva420p_2_4", "qoy4_core"),
        ("encode", "yuva_2_4_5_over_qoy4_core", "qnalpha_yuva420p_2_4_5", "qoy4_core"),
        ("encode", "yuva_2_4_5_over_qoy4_e2e", "qnalpha_yuva420p_2_4_5", "qoy4_e2e"),
        ("encode", "rgba_2_4_5_over_qoi", "qnalpha_rgba32_2_4_5", "qoi_rgba32"),
        ("decode", "yuva_2_4_5_over_qoy4_core", "qnalpha_yuva420p_2_4_5", "qoy4_core"),
        ("decode", "yuva_2_4_5_over_qoy4_e2e", "qnalpha_yuva420p_2_4_5", "qoy4_e2e"),
        ("decode", "rgba_2_4_5_over_qoi", "qnalpha_rgba32_2_4_5", "qoi_rgba32"),
        ("encode", "qoypp_over_qoy4_core", "qoypp_yuva420p", "qoy4_core"),
        ("decode", "qoypp_over_qoy4_core", "qoypp_yuva420p", "qoy4_core"),
    ]
    for d, label, a, b in speed_ratio_defs:
        wide_header.append("%s_ratio_%s" % (d, label))
    with open(os.path.join(RESULTS, "per_item.csv"), "w", encoding="utf-8", newline="") as f:
        w = csv.writer(f)
        w.writerow(wide_header)
        for name in names:
            m = meta[name]
            b = m["bpp"]
            row = [name, m["group"], m["width"], m["height"], m["pixels"]]
            row += [fmt(b[k], 6) for k in bpp_cols]
            row += [fmt(b["qnalpha_yuva420p_2_4"] / b["qoy4"], 6),
                    fmt(b["qnalpha_yuva420p_2_4_5"] / b["qoy4"], 6),
                    fmt(b["qnalpha_rgba32_2_4"] / b["qoi_rgba32"], 6),
                    fmt(b["qnalpha_rgba32_2_4_5"] / b["qoi_rgba32"], 6),
                    fmt(b["qoy4"] / b["qoi_rgba32"], 6)]
            for d in DIRS:
                for op in selected_di[d]:
                    row.append(fmt(AGG[(name, d, op)]["mpps_median"], 3))
            for d in DIRS:
                for op in p95_ops:
                    row.append(fmt(AGG[(name, d, op)]["p95_ms_median"], 6))
            for d in DIRS:
                for op in perf_ops_d[d]:
                    row.append(fmt(AGG[(name, d, op)]["instr_per_byte_median"], 6))
            for d, label, a, bop in speed_ratio_defs:
                row.append(fmt(ratio(AGG[(name, d, a)]["mpps_median"], AGG[(name, d, bop)]["mpps_median"]), 6))
            w.writerow(row)

    # ---- generated summary.md ----
    md = []
    md.append("# QOY4 / YUVA420P / RGBA32 第六轮基准汇总（summarize.py 自动生成）")
    md.append("")
    md.append("- 轮数: %d (%s); 每轮样本数: %d, warmup: %d, instr 样本: %d; 项目: %d; 像素: %d" % (
        len(rnums), ", ".join(str(x) for x in rnums), first["samples"], first["warmup"],
        first["instr_samples"], len(names), total_pixels))
    md.append("- CPU: %s; 绑核请求/实际首个: %d / %d; 编译: %s (%s)" % (
        first["cpu_model"], first["cpu_requested"], first["cpu_pinned"], first["compiler"], first["build_flags"]))
    md.append("- 校验: timed %d/%d, instr %d/%d, failures %d; perf available: %s; QOI TSV match: %s; QOY4==qoypp 字节数: %s; 跨轮码流稳定: %s" % (
        checks["verified_timed_total"], checks["timed_samples_total"],
        checks["verified_instr_total"], checks["instr_samples_total"],
        checks["verify_failures_total"] + checks["instr_verify_failures_total"],
        checks["perf_available_all"], checks["qoi_tsv_match_all"],
        checks["qoypp_stream_equals_qoy4_all"], checks["stream_sizes_stable_across_rounds"]))
    md.append("")
    md.append("每轮环境：")
    md.append("")
    md.append("| round | generated_utc | loadavg_start | loadavg_end | timed | verified | failures | instr | instr verified | perf |")
    md.append("|---:|---|---|---|---:|---:|---:|---:|---:|---|")
    for rc in round_checks:
        md.append("| %d | %s | %s | %s | %d | %d | %d | %d | %d | %s |" % (
            rc["round"], rc["generated_utc"], rc["loadavg_start"], rc["loadavg_end"],
            rc["timed_samples"], rc["verified_timed_samples"], rc["verify_failures"],
            rc["instr_samples_total"], rc["verified_instr_samples"], rc["perf_available"]))
    md.append("")
    md.append("## 1. 码率（bpp = bytes*8/pixels；含各自头尾）")
    md.append("")
    md.append("| stream | total_bytes | weighted_bpp | item_median_bpp | min | max |")
    md.append("|---|---:|---:|---:|---:|---:|")
    for k in STREAM_KEYS:
        s = bitrate["streams"][k]
        md.append("| %s | %d | %.4f | %.4f | %.4f | %.4f |" % (
            k, s["total_bytes"], s["weighted_bpp"], s["item_median_bpp"], s["item_min_bpp"], s["item_max_bpp"]))
    md.append("")
    for k, v in bitrate["ratios_weighted"].items():
        md.append("- %s = %.4f" % (k, v))
    if "context_qoy3_i420" in bitrate:
        c = bitrate["context_qoy3_i420"]
        md.append("- 对照（round3 既有 QOY I420 基线，非本轮实测）: %d B, %.4f bpp; QOY4 的 alpha 增量 = %+d B / %+.4f bpp (%+.1f%%)" % (
            c["total_bytes"], c["weighted_bpp"], c["qoy4_alpha_delta_bytes"], c["qoy4_alpha_delta_bpp"], c["qoy4_alpha_delta_pct"]))
    md.append("")
    md.append("逐项码率：")
    md.append("")
    md.append("| item | 尺寸 | pixels | QOY4 | YUVA {2,4} | YUVA {2,4,5} | YUVA245/QOY4 | QOI RGBA | RGBA {2,4} | RGBA {2,4,5} | RGBA245/QOI |")
    md.append("|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|")
    for row in bitrate["per_item"]:
        b = row["bpp"]
        md.append("| %s | %dx%d | %d | %.4f | %.4f | %.4f | %.3f | %.4f | %.4f | %.4f | %.3f |" % (
            row["name"], row["width"], row["height"], row["pixels"], b["qoy4"],
            b["qnalpha_yuva420p_2_4"], b["qnalpha_yuva420p_2_4_5"], row["ratios"]["yuva_2_4_5_over_qoy4"],
            b["qoi_rgba32"], b["qnalpha_rgba32_2_4"], b["qnalpha_rgba32_2_4_5"],
            row["ratios"]["rgba_2_4_5_over_qoi"]))
    md.append("")
    md.append("## 2. 加权吞吐与 instr/B（每轮加权 MP/s；耗时=Σ每项中位时间；instr/B 按原始字节，YUVA=2.5 B/px，RGBA=4 B/px）")
    for d in DIRS:
        md.append("")
        md.append("### %s" % d)
        md.append("")
        md.append("| op | " + " | ".join("R%d" % r for r in rnums) + " | median | item_median_MP/s | median_P95_ms | instr/B weighted | instr/B item median |")
        md.append("|---|" + "---:|" * len(rnums) + "---:|---:|---:|---:|---:|")
        for op in OPS[d]:
            s = weighted_out[d][op]
            md.append("| %s | %s | %s | %s | %s | %s | %s |" % (
                op, " | ".join(fmt(x, 1) for x in s["weighted_mpps_rounds"]),
                fmt(s["weighted_mpps_median"], 1), fmt(s["item_median_mpps_median"], 1),
                fmt(s["median_p95_ms_median"], 4),
                fmt(s["instr_per_byte_weighted_median"], 3),
                fmt(s["instr_per_byte_item_median_median"], 3)))
    md.append("")
    md.append("## 3. 关键比值（分子/分母；>1 表示分子更快；pixel-weighted 每轮及中位）")
    for d in DIRS:
        md.append("")
        md.append("### %s" % d)
        md.append("")
        md.append("| ratio | " + " | ".join("R%d" % r for r in rnums) + " | weighted median | item-median ratio | per-item ratio median | min | max | all>1 |")
        md.append("|---|" + "---:|" * len(rnums) + "---:|---:|---:|---:|---:|---|")
        for label, _a, _b in ratio_defs[d]:
            s = ratios[d][label]
            md.append("| %s | %s | %.3f | %.3f | %.3f | %.3f | %.3f | %s |" % (
                label, " | ".join(fmt(x, 3) for x in s["weighted_ratio_rounds"]),
                s["weighted_ratio_median"], s["item_median_ratio_median"],
                s["per_item_ratio_median"], s["per_item_ratio_min"], s["per_item_ratio_max"],
                s["per_item_ratio_all_gt_1"]))
    md.append("")
    md.append("## 4. 逐项吞吐中位（三轮中位，MP/s）")
    for d in DIRS:
        md.append("")
        md.append("### %s" % d)
        md.append("")
        hdr = ["item"] + OPS[d]
        md.append("| " + " | ".join(hdr) + " |")
        md.append("|---|" + "---:|" * len(OPS[d]))
        for name in names:
            md.append("| " + name + " | " + " | ".join(fmt(AGG[(name, d, op)]["mpps_median"], 1) for op in OPS[d]) + " |")
    md.append("")
    md.append("## 5. 逐项 P95(ms) 与 instr/B（三轮中位）")
    for d in DIRS:
        md.append("")
        md.append("### %s P95 ms" % d)
        md.append("")
        md.append("| item | " + " | ".join(p95_ops) + " |")
        md.append("|---|" + "---:|" * len(p95_ops))
        for name in names:
            md.append("| " + name + " | " + " | ".join(fmt(AGG[(name, d, op)]["p95_ms_median"], 4) for op in p95_ops) + " |")
        md.append("")
        md.append("### %s instr/B（原始字节）" % d)
        md.append("")
        md.append("| item | " + " | ".join(perf_ops_d[d]) + " |")
        md.append("|---|" + "---:|" * len(perf_ops_d[d]))
        for name in names:
            md.append("| " + name + " | " + " | ".join(fmt(AGG[(name, d, op)]["instr_per_byte_median"], 3) for op in perf_ops_d[d]) + " |")
    md.append("")
    md.append("## 6. 布局转换单列（三轮中位耗时 ms；e2e 为实测，不一定是两项之和）")
    md.append("")
    md.append("| item | encode conv ms | encode QOY core ms | encode e2e ms | decode conv ms | decode QOY core ms | decode e2e ms |")
    md.append("|---|---:|---:|---:|---:|---:|---:|")
    for name in names:
        e_conv = AGG[(name, "encode", "conv_planar_to_blocks")]["median_ns_median"] / 1e6
        e_core = AGG[(name, "encode", "qoy4_core")]["median_ns_median"] / 1e6
        e_e2e = AGG[(name, "encode", "qoy4_e2e")]["median_ns_median"] / 1e6
        d_conv = AGG[(name, "decode", "conv_blocks_to_planar")]["median_ns_median"] / 1e6
        d_core = AGG[(name, "decode", "qoy4_core")]["median_ns_median"] / 1e6
        d_e2e = AGG[(name, "decode", "qoy4_e2e")]["median_ns_median"] / 1e6
        md.append("| %s | %.5f | %.5f | %.5f | %.5f | %.5f | %.5f |" % (
            name, e_conv, e_core, e_e2e, d_conv, d_core, d_e2e))
    md.append("")
    with open(os.path.join(RESULTS, "summary.md"), "w", encoding="utf-8") as f:
        f.write("\n".join(md) + "\n")

    print("summary: rounds=%s items=%d timed=%d/%d instr=%d/%d failures=%d perf=%s" % (
        rnums, len(names), checks["verified_timed_total"], checks["timed_samples_total"],
        checks["verified_instr_total"], checks["instr_samples_total"],
        checks["verify_failures_total"] + checks["instr_verify_failures_total"], checks["perf_available_all"]))
    print("bitrate: " + " ".join("%s=%.4f" % (k, bitrate["streams"][k]["weighted_bpp"]) for k in STREAM_KEYS))
    print("files: summary.json checks.json summary.md weighted_by_round.csv per_item.csv per_item_round.csv per_item_aggregated.csv")


if __name__ == "__main__":
    main()
