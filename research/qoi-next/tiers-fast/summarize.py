#!/usr/bin/env python3
"""Summarize QOI Next tiers-fast benchmark JSON into CSV / Markdown tables."""
import csv
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
COLS = [
    "scenario", "content", "layout", "op", "group", "dict", "unpack", "direction",
    "bpp", "encoded_bytes", "mpps", "tsc_cycles_per_input_byte",
    "hw_cycles_per_input_byte", "instr_per_input_byte", "branches_per_input_byte",
    "branch_misses_per_input_byte", "tsc_cycles_per_stream_byte",
    "instr_per_stream_byte", "median_ns", "p95_over_med",
]


def flatten(doc):
    rows = []
    for sc in doc["scenarios"]:
        for op in sc["ops"]:
            for direction in ("decode", "encode"):
                sm = op.get(direction)
                if not sm:
                    continue
                rows.append({
                    "scenario": sc["id"],
                    "content": sc["content"],
                    "layout": sc["layout"],
                    "op": op["name"],
                    "group": op["group"],
                    "dict": op.get("dict", "-"),
                    "unpack": op.get("unpack", "-"),
                    "direction": direction,
                    "bpp": op["bpp"],
                    "encoded_bytes": op["encoded_bytes"],
                    "direction_bpp": op["bpp"],
                    "mpps": sm["mpps"],
                    "tsc_cycles_per_input_byte": sm["tsc_cycles_per_input_byte"],
                    "hw_cycles_per_input_byte": sm["hw_cycles_per_input_byte"],
                    "instr_per_input_byte": sm["instr_per_input_byte"],
                    "branches_per_input_byte": sm["branches_per_input_byte"],
                    "branch_misses_per_input_byte": sm["branch_misses_per_input_byte"],
                    "tsc_cycles_per_stream_byte": sm["tsc_cycles_per_stream_byte"],
                    "instr_per_stream_byte": sm["instr_per_stream_byte"],
                    "median_ns": sm["median_ns"],
                    "p95_over_med": (sm["p95_ns"] / sm["median_ns"]) if sm["median_ns"] else 0,
                })
    return rows


def fmt(x, digits=3):
    if x is None or x < 0:
        return "-"
    return f"{x:.{digits}f}"


def write_csv(rows, path):
    with open(path, "w", newline="", encoding="utf-8") as fh:
        w = csv.DictWriter(fh, fieldnames=COLS, extrasaction="ignore")
        w.writeheader()
        for r in rows:
            w.writerow(r)


def write_summary(doc, rows, path):
    out = []
    out.append("# tiers-fast benchmark summary (auto-generated)")
    out.append("")
    out.append(f"- generated_utc: {doc.get('generated_utc')}")
    out.append(f"- compiler: {doc.get('compiler')} | flags: {doc.get('build_flags')}")
    out.append(f"- host: {doc.get('host', {}).get('cpu_model')} | tsc_ghz: {doc.get('tsc_ghz')} | cpu_pinned: {doc.get('cpu_pinned')}")
    out.append(f"- samples: {doc.get('samples')} warmup: {doc.get('warmup')} | perf_available: {doc.get('perf_available')} | loadavg start: {doc.get('loadavg_at_start')} end: {doc.get('loadavg_at_end')}")
    out.append("")
    out.append("## Tier distribution (full policy, dict=none; bpp includes 32-byte header)")
    out.append("")
    out.append("| scenario | bytes | bpp | RUN | INDEX | T2 | T3 | T4 | T5 | T6 | RAW |")
    out.append("|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|")
    for sc in doc["scenarios"]:
        st = next((s for s in sc["streams"] if s["label"] == "tiers-full/none"), None)
        if not st:
            continue
        tg = st["tags"]
        full = max(tg["full_blocks"], 1)
        def sh(v):
            return f"{100.0 * tg[v] / full:.2f}%"
        out.append(f"| {sc['id']} | {st['bytes']} | {st['bpp']:.4f} | {tg['run']} ({sh('run')}) | {tg['index']} ({sh('index')}) | {tg['t2']} ({sh('t2')}) | {tg['t3']} ({sh('t3')}) | {tg['t4']} ({sh('t4')}) | {tg['t5']} ({sh('t5')}) | {tg['t6']} ({sh('t6')}) | {tg['raw']} ({sh('raw')}) |")
    out.append("")
    out.append("## Decode results (median of samples; cycles/B and instr/B per raw input byte)")
    out.append("")
    out.append("| scenario | op | dict | bpp | MP/s | TSC cyc/B | HW cyc/B | instr/B | br-miss/B | p95/med |")
    out.append("|---|---|---|---:|---:|---:|---:|---:|---:|---:|")
    for r in rows:
        if r["direction"] != "decode":
            continue
        out.append(f"| {r['scenario']} | {r['op']} | {r['dict']} | {r['bpp']:.4f} | {r['mpps']:.1f} | {fmt(r['tsc_cycles_per_input_byte'])} | {fmt(r['hw_cycles_per_input_byte'])} | {fmt(r['instr_per_input_byte'], 2)} | {fmt(r['branch_misses_per_input_byte'], 4)} | {r['p95_over_med']:.2f} |")
    out.append("")
    out.append("## Encode results")
    out.append("")
    out.append("| scenario | op | dict | bpp | MP/s | TSC cyc/B | HW cyc/B | instr/B | p95/med |")
    out.append("|---|---|---|---:|---:|---:|---:|---:|---:|")
    for r in rows:
        if r["direction"] != "encode":
            continue
        out.append(f"| {r['scenario']} | {r['op']} | {r['dict']} | {r['bpp']:.4f} | {r['mpps']:.1f} | {fmt(r['tsc_cycles_per_input_byte'])} | {fmt(r['hw_cycles_per_input_byte'])} | {fmt(r['instr_per_input_byte'], 2)} | {r['p95_over_med']:.2f} |")
    out.append("")
    with open(path, "w", encoding="utf-8") as fh:
        fh.write("\n".join(out))


def main():
    paths = sys.argv[1:]
    if not paths:
        paths = [os.path.join(HERE, "results", "bench_tiers.json")]
    for p in paths:
        with open(p, encoding="utf-8") as fh:
            doc = json.load(fh)
        rows = flatten(doc)
        base = os.path.splitext(p)[0]
        csv_path = base + ".csv"
        md_path = os.path.join(HERE, "results", "SUMMARY.md") if p.endswith("bench_tiers.json") else base + ".md"
        write_csv(rows, csv_path)
        write_summary(doc, rows, md_path)
        print(f"[summarize] {p}: {len(rows)} rows -> {csv_path}, {md_path}")
        # concise stdout tables
        for sc in doc["scenarios"]:
            print("==", sc["id"], "loadavg", sc.get("loadavg_before_decode"), "->", sc.get("loadavg_after_decode"))
            for op in sc["ops"]:
                if op.get("decode"):
                    s = op["decode"]
                    print(f"  {op['name']:24s} dec {s['mpps']:8.1f} MP/s tsc/B {s['tsc_cycles_per_input_byte']:6.3f} hw/B {s['hw_cycles_per_input_byte']:6.3f} instr/B {s['instr_per_input_byte']:6.2f} brm/B {s['branch_misses_per_input_byte']:6.4f} bpp {op['bpp']:.3f}")
                if op.get("encode"):
                    s = op["encode"]
                    print(f"  {op['name']:24s} enc {s['mpps']:8.1f} MP/s tsc/B {s['tsc_cycles_per_input_byte']:6.3f} hw/B {s['hw_cycles_per_input_byte']:6.3f} instr/B {s['instr_per_input_byte']:6.2f} bpp {op['bpp']:.3f}")


if __name__ == "__main__":
    main()
