#!/usr/bin/env python3
"""Print summary tables for qoi-next fastpath benchmark JSON files."""
import argparse, json, sys

def fmt(x, w=9, p=1):
    if x is None or x < 0: return " " * (w - 1) + "-"
    return ("%*.*f" % (w, p, x))

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("json_files", nargs="+")
    ap.add_argument("--scenario", default="")
    ap.add_argument("--decode-only", action="store_true")
    args = ap.parse_args()
    for path in args.json_files:
        d = json.load(open(path))
        print("=== %s ===" % path)
        print("utc=%s cpu=%s pinned=%s tsc=%.5f load=%s -> %s" % (
            d.get("generated_utc"), d.get("host", {}).get("cpu_model"), d.get("cpu_pinned"),
            d.get("tsc_ghz", 0), d.get("loadavg_at_start"), d.get("loadavg_at_end")))
        for s in d["scenarios"]:
            if args.scenario and args.scenario not in s["id"]: continue
            t = s["tags_direct"]; tf = s["tags_fifo"]
            full = max(t["full_blocks"], 1)
            print("\n[%s] %ux%u raw=%d bpp=%.3f fifo_bpp=%.4f" % (s["id"], s["width"], s["height"], s["input_bytes"], s["bps"], s["fifo_bps"]))
            print("  tags: full=%d run=%d(%.2f%%) index=%d(%.2f%%) diff2=%d(%.2f%%) diff4=%d(%.2f%%) raw=%d(%.2f%%) tail_blocks=%d tail_samples=%d" % (
                t["full_blocks"], t["run"], 100.0*t["run"]/full, t["index"], 100.0*t["index"]/full,
                t["diff2"], 100.0*t["diff2"]/full, t["diff4"], 100.0*t["diff4"]/full,
                t["raw"], 100.0*t["raw"]/full, t["tail_blocks"], t["tail_samples"]))
            print("  tags_fifo: index=%d diff4=%d raw=%d" % (tf["index"], tf["diff4"], tf["raw"]))
            print("  load: dec %s -> %s, enc %s -> %s" % (s["loadavg_before_decode"], s["loadavg_after_decode"], s["loadavg_before_encode"], s["loadavg_after_encode"]))
            print("  %-21s %9s %9s %11s %11s %8s %8s %8s %8s %8s" % ("op", "dec MP/s", "enc MP/s", "tsc cyc/B", "hw cyc/B", "instr/B", "br/B", "miss/B", "bpp", "p95/med"))
            for o in s["ops"]:
                ds = o.get("decode"); es = o.get("encode")
                if ds:
                    ratio = (ds["p95_ns"]/ds["median_ns"]) if ds["median_ns"] else 0
                    hw = ds["hw_cycles_per_input_byte"]
                    print("  %-21s %s %s %s %s %s %s %s %8.3f %7.2f" % (
                        o["name"], fmt(ds["mpps"]), fmt(es["mpps"] if es else None),
                        fmt(ds["tsc_cycles_per_input_byte"], 11, 3), fmt(hw, 11, 3),
                        fmt(ds["instr_per_input_byte"], 8, 2), fmt(ds["branches_per_input_byte"], 8, 2),
                        fmt(ds["branch_misses_per_input_byte"], 8, 3), o["bps"], ratio))
                elif es:
                    print("  %-21s %s %s %s %s %s %s %s %8.3f %7s" % (
                        o["name"], "-", fmt(es["mpps"]),
                        fmt(es["tsc_cycles_per_input_byte"], 11, 3), fmt(es["hw_cycles_per_input_byte"], 11, 3),
                        fmt(es["instr_per_input_byte"], 8, 2), fmt(es["branches_per_input_byte"], 8, 2),
                        fmt(es["branch_misses_per_input_byte"], 8, 3), o["bps"], "-"))

if __name__ == "__main__":
    main()