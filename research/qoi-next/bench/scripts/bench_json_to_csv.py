#!/usr/bin/env python3
"""Convert qoi_next_bench JSON output into CSV tables.

Usage: bench_json_to_csv.py --core core.csv --mt mt.csv input1.json [input2.json ...]
Rows from all inputs are concatenated; a missing file or a JSON with an empty
section is skipped.
"""
import argparse
import csv
import json
import sys
from pathlib import Path

CORE_COLS = [
    "scenario", "family", "content", "layout", "width", "height", "pixels", "input_bytes",
    "op", "group", "encoded_bytes", "bps",
    "enc_median_ns", "enc_mpps", "enc_p5_ns", "enc_p95_ns",
    "enc_hw_cycles_per_byte", "enc_tsc_cycles_per_byte", "enc_instr_per_byte",
    "enc_branch_misses_per_byte", "enc_verified_samples",
    "dec_median_ns", "dec_mpps", "dec_p5_ns", "dec_p95_ns",
    "dec_hw_cycles_per_byte", "dec_tsc_cycles_per_byte", "dec_instr_per_byte",
    "dec_branch_misses_per_byte", "dec_verified_samples",
]
MT_COLS = [
    "scenario", "slice_rows", "slice_count", "threads", "encoded_bytes", "bps",
    "median_ns", "mpps", "tsc_cycles_per_byte", "verified_samples",
]

def core_rows(doc):
    for s in doc.get("scenarios", []):
        for o in s.get("ops", []):
            e, dd = o["encode"], o["decode"]
            yield {
                "scenario": s["id"], "family": s["family"], "content": s["content"],
                "layout": s["layout"], "width": s["width"], "height": s["height"],
                "pixels": s["pixels"], "input_bytes": s["input_bytes"],
                "op": o["name"], "group": o["group"], "encoded_bytes": o["encoded_bytes"],
                "bps": o["bps"],
                "enc_median_ns": e["median_ns"], "enc_mpps": e["mpps"],
                "enc_p5_ns": e["p5_ns"], "enc_p95_ns": e["p95_ns"],
                "enc_hw_cycles_per_byte": e["hw_cycles_per_byte"],
                "enc_tsc_cycles_per_byte": e["tsc_cycles_per_byte"],
                "enc_instr_per_byte": e["instr_per_byte"],
                "enc_branch_misses_per_byte": e["branch_misses_per_byte"],
                "enc_verified_samples": e["verified_samples"],
                "dec_median_ns": dd["median_ns"], "dec_mpps": dd["mpps"],
                "dec_p5_ns": dd["p5_ns"], "dec_p95_ns": dd["p95_ns"],
                "dec_hw_cycles_per_byte": dd["hw_cycles_per_byte"],
                "dec_tsc_cycles_per_byte": dd["tsc_cycles_per_byte"],
                "dec_instr_per_byte": dd["instr_per_byte"],
                "dec_branch_misses_per_byte": dd["branch_misses_per_byte"],
                "dec_verified_samples": dd["verified_samples"],
            }

def mt_rows(doc):
    for e in doc.get("mt", []):
        yield {k: e.get(k) for k in MT_COLS}

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--core", default=None)
    ap.add_argument("--mt", default=None)
    ap.add_argument("inputs", nargs="+")
    args = ap.parse_args()
    core, mt = [], []
    for name in args.inputs:
        p = Path(name)
        if not p.exists():
            print(f"skip missing {name}", file=sys.stderr)
            continue
        doc = json.loads(p.read_text(encoding="utf-8"))
        core.extend(core_rows(doc))
        mt.extend(mt_rows(doc))
    if args.core:
        Path(args.core).parent.mkdir(parents=True, exist_ok=True)
        with open(args.core, "w", newline="", encoding="utf-8") as f:
            w = csv.DictWriter(f, fieldnames=CORE_COLS)
            w.writeheader(); w.writerows(core)
        print(f"{args.core}: {len(core)} core rows")
    if args.mt:
        Path(args.mt).parent.mkdir(parents=True, exist_ok=True)
        with open(args.mt, "w", newline="", encoding="utf-8") as f:
            w = csv.DictWriter(f, fieldnames=MT_COLS)
            w.writeheader(); w.writerows(mt)
        print(f"{args.mt}: {len(mt)} mt rows")

if __name__ == "__main__":
    main()
