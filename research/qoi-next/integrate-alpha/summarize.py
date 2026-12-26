#!/usr/bin/env python3
"""Summarize integrate-alpha benchmark JSONs into CSV tables and a JSON rollup.

Reads results/bench_<suite>_r<round>.json written by integrate_alpha_bench and
writes results/bench_detail.csv, bench_round_compare.csv, bench_summary.csv,
bench_groups.csv, bench_summary.json.  Pure standard library; no C/C++ code.
"""
import argparse
import csv
import glob
import json
import os
import statistics
import sys


def median(xs):
    xs = [x for x in xs if x is not None]
    return statistics.median(xs) if xs else None


def fmt(x, nd=6):
    if x is None:
        return ""
    if isinstance(x, float):
        return ("%." + str(nd) + "f") % x
    return x


def load_rounds(results_dir):
    files = sorted(glob.glob(os.path.join(results_dir, "bench_*_r*.json")))
    rounds = []
    for path in files:
        with open(path, "r", encoding="utf-8") as f:
            j = json.load(f)
        j["_path"] = path
        rounds.append(j)
    return rounds


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--dir", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), "results"))
    args = ap.parse_args()
    out_dir = args.dir
    rounds = load_rounds(out_dir)
    if not rounds:
        print("[summarize] no bench_*_r*.json found in " + out_dir, file=sys.stderr)
        return 1
    detail = []
    compare = []
    for j in rounds:
        suite = j.get("suite", "unknown")
        rnd = j.get("round", 0)
        for it in j.get("items", []):
            ops = {op0["name"]: {**op0, **op0.get("decode", {})} for op0 in it.get("ops", [])}
            for op0 in it.get("ops", []):
                op = {**op0, **op0.get("decode", {})}
                detail.append({
                    "suite": suite, "round": rnd, "id": it["id"], "group": it["group"], "source": it["source"],
                    "layout": it["layout"], "has_alpha": it.get("has_alpha", 0), "policy": it["policy"], "tier_mask": it["tier_mask"],
                    "width": it["width"], "height": it["height"], "pixels": it["pixels"], "raw_bytes": it["raw_bytes"],
                    "stream_bytes": it["stream_bytes"], "bpp": it["bpp"], "op": op["name"], "kind": op.get("kind", ""),
                    "op_stream_bytes": op.get("stream_bytes", 0), "logical_traffic_bytes": op.get("logical_traffic_bytes", 0),
                    "median_ns": op.get("median_ns"), "p5_ns": op.get("p5_ns"), "p95_ns": op.get("p95_ns"),
                    "mpps": op.get("mpps"), "instr_per_raw_byte": op.get("instr_per_raw_byte"),
                    "hw_cycles_per_raw_byte": op.get("hw_cycles_per_raw_byte"),
                    "branches_per_raw_byte": op.get("branches_per_raw_byte"),
                    "branch_misses_per_raw_byte": op.get("branch_misses_per_raw_byte"),
                    "logical_gbps": op.get("logical_gbps"), "median_hw_instr": op.get("median_hw_instr"),
                    "median_hw_cycles": op.get("median_hw_cycles"), "median_branches": op.get("median_branches"),
                    "median_branch_misses": op.get("median_branch_misses"),
                    "loadavg_before": it.get("loadavg_before", ""), "loadavg_after": it.get("loadavg_after", ""),
                })
            ours = ops.get("ours", {})
            alpha = ops.get("alpha_old", {})
            geom = ops.get("geom_old", {})
            mem = ops.get("memcpy_ctl", {})

            def ratio(a, b):
                if a and b:
                    return a / b
                return None

            compare.append({
                "suite": suite, "round": rnd, "id": it["id"], "group": it["group"], "source": it["source"],
                "layout": it["layout"], "has_alpha": it.get("has_alpha", 0), "policy": it["policy"],
                "width": it["width"], "height": it["height"], "pixels": it["pixels"], "stream_bytes": it["stream_bytes"],
                "raw_bytes": it["raw_bytes"], "bpp": it["bpp"],
                "ours_mpps": ours.get("mpps"), "alpha_old_mpps": alpha.get("mpps"), "geom_old_mpps": geom.get("mpps"),
                "memcpy_gbps": mem.get("logical_gbps"),
                "ours_vs_alpha": ratio(ours.get("mpps"), alpha.get("mpps")),
                "ours_vs_geom": ratio(ours.get("mpps"), geom.get("mpps")),
                "ours_p50_ms": (ours.get("median_ns") or 0) / 1e6 if ours else None,
                "ours_p95_ms": (ours.get("p95_ns") or 0) / 1e6 if ours else None,
                "alpha_p95_ms": (alpha.get("p95_ns") or 0) / 1e6 if alpha else None,
                "geom_p95_ms": (geom.get("p95_ns") or 0) / 1e6 if geom else None,
                "ours_instr_per_raw_byte": ours.get("instr_per_raw_byte"),
                "alpha_instr_per_raw_byte": alpha.get("instr_per_raw_byte"),
                "geom_instr_per_raw_byte": geom.get("instr_per_raw_byte"),
                "instr_ours_vs_alpha": ratio(ours.get("instr_per_raw_byte"), alpha.get("instr_per_raw_byte")),
                "instr_ours_vs_geom": ratio(ours.get("instr_per_raw_byte"), geom.get("instr_per_raw_byte")),
                "ours_logical_gbps": ours.get("logical_gbps"), "ours_loadavg_before": it.get("loadavg_before", ""),
                "ours_loadavg_after": it.get("loadavg_after", ""), "bench_round_file": j.get("_path", ""),
            })

    def write_csv(name, rows):
        path = os.path.join(out_dir, name)
        if not rows:
            return
        keys = list(rows[0].keys())
        with open(path, "w", newline="", encoding="utf-8") as f:
            w = csv.DictWriter(f, fieldnames=keys)
            w.writeheader()
            for r in rows:
                w.writerow({k: fmt(v) for k, v in r.items()})
        print("[summarize] wrote %s (%d rows)" % (path, len(rows)))

    write_csv("bench_detail.csv", detail)
    write_csv("bench_round_compare.csv", compare)

    # ---- per-case rollup across rounds ----
    by_case = {}
    for c in compare:
        by_case.setdefault((c["suite"], c["id"]), []).append(c)
    summary = []
    for (suite, cid), rows in sorted(by_case.items()):
        rows = sorted(rows, key=lambda r: r["round"])
        first = rows[0]
        entry = {
            "suite": suite, "id": cid, "group": first["group"], "source": first["source"], "layout": first["layout"],
            "has_alpha": first["has_alpha"], "policy": first["policy"], "width": first["width"], "height": first["height"],
            "pixels": first["pixels"], "stream_bytes": first["stream_bytes"], "raw_bytes": first["raw_bytes"], "bpp": first["bpp"],
            "rounds": len(rows),
        }
        for opkey, mkey, ikey in (("ours", "ours_mpps", "ours_instr_per_raw_byte"),
                                  ("alpha_old", "alpha_old_mpps", "alpha_instr_per_raw_byte"),
                                  ("geom_old", "geom_old_mpps", "geom_instr_per_raw_byte")):
            vals = [r[mkey] for r in rows if r[mkey] is not None]
            entry[opkey + "_mpps_rounds"] = ";".join("%.2f" % v for v in vals)
            entry[opkey + "_mpps_median"] = median(vals)
            if opkey == "ours":
                entry["ours_rounds_ge2g"] = sum(1 for v in vals if v >= 2000.0)
                entry["ours_all_rounds_ge2g"] = bool(vals) and all(v >= 2000.0 for v in vals)
                entry["ours_p95_ms_median"] = median([r["ours_p95_ms"] for r in rows])
                entry["ours_instr_per_raw_byte_median"] = median([r["ours_instr_per_raw_byte"] for r in rows])
                entry["ours_logical_gbps_median"] = median([r["ours_logical_gbps"] for r in rows])
        entry["ours_vs_alpha_median"] = median([r["ours_vs_alpha"] for r in rows])
        entry["ours_vs_geom_median"] = median([r["ours_vs_geom"] for r in rows])
        entry["instr_ours_vs_alpha_median"] = median([r["instr_ours_vs_alpha"] for r in rows])
        entry["instr_ours_vs_geom_median"] = median([r["instr_ours_vs_geom"] for r in rows])
        entry["memcpy_gbps_median"] = median([r["memcpy_gbps"] for r in rows])
        summary.append(entry)
    write_csv("bench_summary.csv", summary)

    # ---- group-weighted rollup per round, then median over rounds ----
    groups = {}
    for d in detail:
        key = (d["suite"], d["round"], d["group"], d["layout"], d["policy"])
        groups.setdefault(key, {})[d["op"]] = d
    gmap = {}
    for (suite, rnd, group, layout, policy), ops in groups.items():
        for op_name in ("ours", "alpha_old", "geom_old", "memcpy_ctl"):
            rows = [o for o in ops.values() if o["op"] == op_name]
            if not rows:
                continue
            # use all cases of the group for this op (members may differ per op)
            sel = [d for d in detail if d["suite"] == suite and d["round"] == rnd and d["group"] == group
                   and d["layout"] == layout and d["policy"] == policy and d["op"] == op_name]
            if not sel:
                continue
            pix = sum(r["pixels"] for r in sel)
            ns = sum(r["median_ns"] for r in sel)
            rawb = sum(r["raw_bytes"] for r in sel)
            inb = sum(r["median_hw_instr"] or 0 for r in sel)
            gmap.setdefault((suite, group, layout, policy, op_name), []).append({
                "round": rnd, "cases": len(sel), "pixels": pix,
                "weighted_mpps": (pix / (ns * 1e-9)) / 1e6 if ns else None,
                "instr_per_raw_byte": (inb / rawb) if rawb and inb else None,
            })
    grows = []
    for (suite, group, layout, policy, op_name), vals in sorted(gmap.items()):
        vals = sorted(vals, key=lambda v: v["round"])
        grows.append({
            "suite": suite, "group": group, "layout": layout, "policy": policy, "op": op_name,
            "cases_per_round": vals[0]["cases"], "rounds": len(vals),
            "weighted_mpps_rounds": ";".join("%.2f" % v["weighted_mpps"] for v in vals if v["weighted_mpps"] is not None),
            "weighted_mpps_median": median([v["weighted_mpps"] for v in vals]),
            "instr_per_raw_byte_median": median([v["instr_per_raw_byte"] for v in vals]),
        })
    write_csv("bench_groups.csv", grows)

    # JSON rollup: environment per round + case summaries + groups.
    env = []
    for j in rounds:
        env.append({k: j.get(k) for k in ("suite", "round", "generated_utc", "variant", "simd_available", "host",
                                         "compiler", "build_flags", "tsc_ghz", "cpu_pinned", "samples", "warmup",
                                         "perf_available", "loadavg_at_start", "loadavg_at_end", "vmhwm_kb_start",
                                         "vmhwm_kb_end", "perf_multiplexed_any", "items_emitted", "verify_failures",
                                         "_path")})
    # acceptance flags for the fixed generated photo/nv12 {2,4,5} stream.
    photo = next((s for s in summary if s["suite"] == "main" and s["group"] == "generated"
                  and s["source"] == "photo" and s["layout"] == "nv12" and s["policy"] == "2_4_5"), None)
    acceptance = None
    if photo:
        acceptance = {
            "case": photo["id"], "bpp": photo["bpp"], "bpp_in_6_7": 6.0 <= photo["bpp"] <= 7.0,
            "ours_mpps_rounds": photo["ours_mpps_rounds"], "ours_all_rounds_ge2g": photo["ours_all_rounds_ge2g"],
            "ours_mpps_median": photo["ours_mpps_median"],
        }
    roll = {"schema": "qoi-next-integrate-alpha-bench-rollup-v1", "rounds": env,
            "acceptance_photo_nv12_2_4_5": acceptance, "cases": summary, "groups": grows}
    with open(os.path.join(out_dir, "bench_summary.json"), "w", encoding="utf-8") as f:
        json.dump(roll, f, ensure_ascii=False, indent=1)
    print("[summarize] wrote bench_summary.json")
    # Short console summary for convenience.
    print("[acceptance] photo/nv12 {2,4,5}: bpp=%.4f in6_7=%s rounds=%s all>=2G=%s" % (
        photo["bpp"], acceptance["bpp_in_6_7"], photo["ours_mpps_rounds"], photo["ours_all_rounds_ge2g"]) if photo else "[acceptance] photo case missing")
    return 0


if __name__ == "__main__":
    sys.exit(main())
