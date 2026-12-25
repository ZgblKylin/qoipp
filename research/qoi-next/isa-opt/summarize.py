#!/usr/bin/env python3
"""Summarize qoi-next isa-opt JSON rounds into summary.json / CSV tables.

Inputs: research/qoi-next/isa-opt/results/round*/<variant>.json (schema qoi-next-isa-opt-v1).
Outputs (same directory):
  summary.json, bench_all.csv, summary.csv, acceptance.csv
All statistics are computed from per-round 25-sample medians and P95 values;
cross-variant bitstream identity is asserted from encoded_bytes/bpp/SHA-256/tags.
"""
import argparse
import csv
import glob
import json
import os
import statistics
import sys
from collections import defaultdict

SCENARIO_ORDER = [
    "photo/nv12", "photo/i420", "ui/nv12", "gradient/nv12", "noise/nv12",
    "real/win_img28/nv12", "real/win_img28/i420", "real/win_img0/nv12",
]

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--results-dir", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), "results"))
    ap.add_argument("--out-prefix", default="")
    ap.add_argument("--pattern", default="round*/*.json")
    ap.add_argument("--require-rounds", type=int, default=0)
    args = ap.parse_args()
    rd = args.results_dir
    files = sorted(glob.glob(os.path.join(rd, args.pattern)))
    if not files:
        print("no round JSONs found under", rd, file=sys.stderr)
        sys.exit(2)
    runs = []
    for fp in files:
        with open(fp) as f:
            j = json.load(f)
        j["_file"] = os.path.relpath(fp, rd)
        runs.append(j)
    variants = []
    for j in runs:
        if j["variant"] not in variants:
            variants.append(j["variant"])
    rounds = sorted({int(j["round"]) for j in runs})
    # data[variant][round] = json
    data = defaultdict(dict)
    for j in runs:
        data[j["variant"]][int(j["round"])] = j
    if args.require_rounds:
        for v in variants:
            for r in rounds:
                if r not in data[v]:
                    print(f"missing round {r} for variant {v}", file=sys.stderr)
                    sys.exit(3)
    # scenario order
    seen = []
    for j in runs:
        for s in j["scenarios"]:
            if s["id"] not in seen:
                seen.append(s["id"])
    order = [s for s in SCENARIO_ORDER if s in seen] + [s for s in seen if s not in SCENARIO_ORDER]
    # cross-variant consistency of the pre-encoded stream and bpp
    cons_fail = 0
    cons_checks = 0
    stream_sets = defaultdict(set)
    for j in runs:
        for s in j["scenarios"]:
            stream_sets[s["id"]].add((s["encoded_bytes"], round(s["bpp"], 9), s["stream_sha256"],
                                       json.dumps(s["tags"], sort_keys=True)))
    inconsistent = []
    for sid in order:
        cons_checks += 1
        if len(stream_sets[sid]) != 1:
            cons_fail += 1
            inconsistent.append(sid)
    streams = {}
    for j in runs:
        for s in j["scenarios"]:
            streams.setdefault(s["id"], {
                "encoded_bytes": s["encoded_bytes"], "bpp": s["bpp"],
                "stream_sha256": s["stream_sha256"], "tags": s["tags"],
                "input_bytes": s["input_bytes"], "pixels": s["pixels"],
                "width": s["width"], "height": s["height"], "layout": s["layout"]})
    # helpers
    def scenario_ops(j, sid):
        for s in j["scenarios"]:
            if s["id"] == sid:
                return s, {o["name"]: o for o in s["ops"]}
        return None, None

    bench_rows = []
    for v in variants:
        for r in rounds:
            j = data[v].get(r)
            if not j:
                continue
            for sid in order:
                s, ops = scenario_ops(j, sid)
                if not s:
                    continue
                for name in ["sse2-baseline", "isa"]:
                    o = ops[name]
                    d = o["decode"]
                    if not d:
                        continue
                    bench_rows.append({
                        "variant": v, "round": r, "generated_utc": j["generated_utc"],
                        "header_kind": j["header_kind"], "build_flags": j["build_flags"],
                        "loadavg_start": j.get("loadavg_at_start", ""),
                        "scenario": sid, "op": name, "bpp": round(s["bpp"], 6),
                        "encoded_bytes": s["encoded_bytes"],
                        "median_ns": round(d["median_ns"], 1), "p95_ns": round(d["p95_ns"], 1),
                        "p5_ns": round(d["p5_ns"], 1),
                        "mpps": round(d["mpps"], 2),
                        "tsc_cycles_per_input_byte": round(d["tsc_cycles_per_input_byte"], 4),
                        "hw_cycles_per_input_byte": round(d["hw_cycles_per_input_byte"], 4),
                        "instr_per_input_byte": round(d["instr_per_input_byte"], 4),
                        "branches_per_input_byte": round(d["branches_per_input_byte"], 4),
                        "branch_misses_per_input_byte": round(d["branch_misses_per_input_byte"], 5),
                        "ipc": round(d["median_hw_instr"] / d["median_hw_cycles"], 3) if d["median_hw_cycles"] > 0 else "",
                        "perf_multiplexed": j.get("perf_multiplexed_any", ""),
                    })
    with open(os.path.join(rd, args.out_prefix + "bench_all.csv"), "w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=list(bench_rows[0].keys()))
        w.writeheader()
        w.writerows(bench_rows)

    summary = {
        "schema": "qoi-next-isa-opt-summary-v1",
        "results_dir": os.path.abspath(rd),
        "variants": variants,
        "rounds": rounds,
        "scenario_order": order,
        "host": runs[0].get("host"),
        "compiler": runs[0].get("compiler"),
        "cpu_pinned_values": sorted({j.get("cpu_pinned") for j in runs}),
        "samples_per_round": sorted({j.get("samples") for j in runs}),
        "warmup": sorted({j.get("warmup") for j in runs}),
        "perf_available_all": all(j.get("perf_available") for j in runs),
        "perf_multiplexed_any": any(j.get("perf_multiplexed_any") for j in runs),
        "loadavg_start_each_file": {j["_file"]: j.get("loadavg_at_start") for j in runs},
        "stream_consistency": {
            "scenarios_checked": cons_checks,
            "failures": cons_fail,
            "inconsistent_scenarios": inconsistent,
            "note": "identical encoded_bytes, bpp, stream SHA-256 and tag counts across every variant/round/op",
        },
        "streams": streams,
        "variants_meta": {
            v: {"header_kind": data[v][rounds[0]]["header_kind"], "build_flags": data[v][rounds[0]]["build_flags"]}
            for v in variants if rounds[0] in data[v]
        },
        "scenarios": {},
    }

    summary_rows = []
    accept_rows = []
    for sid in order:
        s0 = streams[sid]
        summary["scenarios"][sid] = {"encoded_bytes": s0["encoded_bytes"], "bpp": s0["bpp"],
                                     "stream_sha256": s0["stream_sha256"], "tags": s0["tags"],
                                     "variants": {}}
        for v in variants:
            rr = []
            for r in rounds:
                j = data[v].get(r)
                if not j:
                    continue
                s, ops = scenario_ops(j, sid)
                if not s:
                    continue
                d = ops["isa"]["decode"]
                b = ops["sse2-baseline"]["decode"]
                rr.append({
                    "round": r, "mpps": d["mpps"], "p95_ns": d["p95_ns"], "median_ns": d["median_ns"],
                    "p95_us": d["p95_ns"] / 1000.0,
                    "baseline_mpps": b["mpps"], "speedup": d["mpps"] / b["mpps"] if b["mpps"] else 0.0,
                    "cycles_ratio": (b["median_hw_cycles"] / d["median_hw_cycles"]) if d["median_hw_cycles"] > 0 else 0.0,
                    "instr_ratio": (b["median_hw_instr"] / d["median_hw_instr"]) if d["median_hw_instr"] > 0 else 0.0,
                    "branch_miss_ratio": (b["median_branch_misses"] / d["median_branch_misses"]) if d["median_branch_misses"] > 0 else 0.0,
                    "instr_per_input_byte": d["instr_per_input_byte"],
                    "branch_misses_per_input_byte": d["branch_misses_per_input_byte"],
                    "branches_per_input_byte": d["branches_per_input_byte"],
                    "hw_cycles_per_input_byte": d["hw_cycles_per_input_byte"],
                    "tsc_cycles_per_input_byte": d["tsc_cycles_per_input_byte"],
                    "median_hw_cycles": d["median_hw_cycles"], "median_hw_instr": d["median_hw_instr"],
                    "baseline_instr_per_input_byte": b["instr_per_input_byte"],
                    "baseline_branch_misses_per_input_byte": b["branch_misses_per_input_byte"],
                    "baseline_hw_cycles_per_input_byte": b["hw_cycles_per_input_byte"],
                    "ipc": d["median_hw_instr"] / d["median_hw_cycles"] if d["median_hw_cycles"] > 0 else 0.0,
                    "loadavg_before": s.get("loadavg_before", ""),
                })
            if not rr:
                continue
            mpps = [x["mpps"] for x in rr]
            p95s = [x["p95_us"] for x in rr]
            speedups = [x["speedup"] for x in rr]
            # instr/cycles/misses are per round stable; aggregate as mean across rounds
            def mean(key):
                xs = [x[key] for x in rr]
                return sum(xs) / len(xs) if xs else 0.0
            agg = {
                "rounds": rr,
                "mpps_per_round": mpps,
                "p95_us_per_round": p95s,
                "mpps_median_of_rounds": statistics.median(mpps),
                "mpps_min": min(mpps), "mpps_max": max(mpps),
                "ge2g_rounds": sum(1 for x in mpps if x >= 2000.0),
                "rounds_n": len(mpps),
                "p95_us_median": statistics.median(p95s),
                "speedup_per_round": speedups,
                "speedup_median": statistics.median(speedups),
                "cycles_ratio_per_round": [x["cycles_ratio"] for x in rr],
                "cycles_ratio_median": statistics.median([x["cycles_ratio"] for x in rr]),
                "instr_ratio_per_round": [x["instr_ratio"] for x in rr],
                "instr_ratio_median": statistics.median([x["instr_ratio"] for x in rr]),
                "baseline_mpps_per_round": [x["baseline_mpps"] for x in rr],
                "baseline_mpps_median": statistics.median([x["baseline_mpps"] for x in rr]),
                "instr_per_input_byte": mean("instr_per_input_byte"),
                "branch_misses_per_input_byte": mean("branch_misses_per_input_byte"),
                "branches_per_input_byte": mean("branches_per_input_byte"),
                "hw_cycles_per_input_byte": mean("hw_cycles_per_input_byte"),
                "tsc_cycles_per_input_byte": mean("tsc_cycles_per_input_byte"),
                "ipc": mean("ipc"),
                "baseline_instr_per_input_byte": mean("baseline_instr_per_input_byte"),
                "baseline_branch_misses_per_input_byte": mean("baseline_branch_misses_per_input_byte"),
                "baseline_hw_cycles_per_input_byte": mean("baseline_hw_cycles_per_input_byte"),
                "instr_ratio_vs_baseline": mean("instr_per_input_byte") / mean("baseline_instr_per_input_byte") if mean("baseline_instr_per_input_byte") else 0.0,
                "branch_miss_ratio_vs_baseline": mean("branch_misses_per_input_byte") / mean("baseline_branch_misses_per_input_byte") if mean("baseline_branch_misses_per_input_byte") else 0.0,
            }
            summary["scenarios"][sid]["variants"][v] = agg
            summary_rows.append({
                "variant": v, "scenario": sid, "bpp": round(s0["bpp"], 6),
                "rounds_n": agg["rounds_n"], "ge2g_rounds": agg["ge2g_rounds"],
                "mpps_per_round": ";".join(f"{x:.1f}" for x in mpps),
                "mpps_median_of_rounds": round(agg["mpps_median_of_rounds"], 2),
                "mpps_min": round(agg["mpps_min"], 2), "mpps_max": round(agg["mpps_max"], 2),
                "p95_us_per_round": ";".join(f"{x:.1f}" for x in p95s),
                "p95_us_median": round(agg["p95_us_median"], 1),
                "speedup_per_round": ";".join(f"{x:.3f}" for x in speedups),
                "speedup_median": round(agg["speedup_median"], 3),
                "cycles_ratio_per_round": ";".join(f"{x:.3f}" for x in agg["cycles_ratio_per_round"]),
                "cycles_ratio_median": round(agg["cycles_ratio_median"], 3),
                "instr_ratio_per_round": ";".join(f"{x:.3f}" for x in agg["instr_ratio_per_round"]),
                "instr_ratio_median": round(agg["instr_ratio_median"], 3),
                "baseline_mpps_per_round": ";".join(f"{x:.1f}" for x in agg["baseline_mpps_per_round"]),
                "baseline_mpps_median": round(agg["baseline_mpps_median"], 2),
                "instr_per_input_byte": round(agg["instr_per_input_byte"], 4),
                "baseline_instr_per_input_byte": round(agg["baseline_instr_per_input_byte"], 4),
                "instr_ratio_vs_baseline": round(agg["instr_ratio_vs_baseline"], 4),
                "branches_per_input_byte": round(agg["branches_per_input_byte"], 4),
                "branch_misses_per_input_byte": round(agg["branch_misses_per_input_byte"], 5),
                "baseline_branch_misses_per_input_byte": round(agg["baseline_branch_misses_per_input_byte"], 5),
                "branch_miss_ratio_vs_baseline": round(agg["branch_miss_ratio_vs_baseline"], 4),
                "hw_cycles_per_input_byte": round(agg["hw_cycles_per_input_byte"], 4),
                "baseline_hw_cycles_per_input_byte": round(agg["baseline_hw_cycles_per_input_byte"], 4),
                "tsc_cycles_per_input_byte": round(agg["tsc_cycles_per_input_byte"], 4),
                "ipc": round(agg["ipc"], 3),
            })
            # acceptance (6-7 bpp only applies to photo; recorded separately)
            bpp = s0["bpp"]
            accept_rows.append({
                "variant": v, "scenario": sid, "bpp": round(bpp, 6),
                "bpp_in_6_7": "yes" if 6.0 <= bpp <= 7.0 else "no",
                "ge2g_rounds": agg["ge2g_rounds"], "rounds_n": agg["rounds_n"],
                "all_rounds_ge2g": "yes" if agg["ge2g_rounds"] == agg["rounds_n"] else "no",
                "mpps_per_round": ";".join(f"{x:.1f}" for x in mpps),
                "speedup_median": round(agg["speedup_median"], 3),
                "instr_ratio_vs_baseline": round(agg["instr_ratio_vs_baseline"], 4),
            })
    with open(os.path.join(rd, args.out_prefix + "summary.json"), "w") as f:
        json.dump(summary, f, indent=1)
    with open(os.path.join(rd, args.out_prefix + "summary.csv"), "w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=list(summary_rows[0].keys()))
        w.writeheader()
        w.writerows(summary_rows)
    with open(os.path.join(rd, args.out_prefix + "acceptance.csv"), "w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=list(accept_rows[0].keys()))
        w.writeheader()
        w.writerows(accept_rows)

    # console overview
    print("== isa-opt summary: variants=%s rounds=%s ==" % (variants, rounds))
    print("stream consistency: %d checks / %d failures; perf_available_all=%s multiplexed=%s" % (
        cons_checks, cons_fail, summary["perf_available_all"], summary["perf_multiplexed_any"]))
    for sid in order:
        print(f"--- {sid} (bpp={streams[sid]['bpp']:.4f}, {streams[sid]['encoded_bytes']} B) ---")
        for v in variants:
            a = summary["scenarios"][sid]["variants"].get(v)
            if not a:
                continue
            print("  %-16s mpps=%s ge2g=%d/%d speedup=%s instr/B=%.3f(%.2fx) miss/B=%.4f(%.2fx) p95us=%s" % (
                v, "/".join(f"{x:.0f}" for x in a["mpps_per_round"]), a["ge2g_rounds"], a["rounds_n"],
                "/".join(f"{x:.2f}" for x in a["speedup_per_round"]), a["instr_per_input_byte"],
                a["instr_ratio_vs_baseline"], a["branch_misses_per_input_byte"],
                a["branch_miss_ratio_vs_baseline"], "/".join(f"{x:.0f}" for x in a["p95_us_per_round"])))

if __name__ == "__main__":
    main()
