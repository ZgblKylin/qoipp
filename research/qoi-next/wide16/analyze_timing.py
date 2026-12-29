#!/usr/bin/env python3
"""Summarize perf14 perf_driver short-screening timing (NON-FINAL, CPU5)."""
import csv
import json
import statistics as st
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
W = ROOT / "research/qoi-next/wide16"
B = ROOT / "bin/qoi-next-research/build-wide16"
RES = W / "results"
LAYOUTS = ["i420", "rgb24", "rgba32", "yuva420p"]
UPSTREAM = {"i420": "qoy_e2e", "yuva420p": "qoy_e2e", "rgb24": "qoi_c", "rgba32": "qoi_c"}
EX16 = {"i420": "ex16", "yuva420p": "ex16", "rgb24": "ex16rgb_final", "rgba32": "ex16rgb_final"}


def read_text(path, default=""):
    p = Path(path)
    return p.read_text().strip() if p.exists() else default


def main():
    samples = json.loads((W / "manifests/samples/summary.json").read_text(encoding="utf-8"))
    out = {
        "note": "SHORT SCREENING, NOT FINAL ACCEPTANCE; single-thread public API, CPU5-pinned, 3 rounds x 50 ms target, 10 ms warmup, seed 1607; non-exclusive window; stratified min/max-per-provenance sample.",
        "measurement": "perf14/perf_driver.cpp built into ignored build-wide16; timing is NOT part of the byte/correctness acceptance results.",
        "cpu": 5,
        "seed": 1607,
        "target_ms": 50, "warmup_ms": 10, "rounds": 3,
        "loadavg_before": read_text(B / "timing/loadavg_before.txt"),
        "loadavg_after": read_text(B / "timing/loadavg_after.txt"),
        "other_perf_driver_before": read_text(B / "timing/probe_before.txt"),
        "samples": samples,
        "layouts": {},
    }
    for layout in LAYOUTS:
        run_dir = B / "timing" / f"run_{layout}"
        raw_path = run_dir / "raw_samples.csv"
        if not raw_path.is_file():
            out["layouts"][layout] = {"error": "missing raw_samples.csv", "run_dir": str(run_dir)}
            print(layout, "MISSING")
            continue
        with open(raw_path, encoding="utf-8", newline="") as f:
            rows = list(csv.DictReader(f))
        labels = []
        for r in rows:
            if r["label"] not in labels:
                labels.append(r["label"])
        data = {}
        for lab in labels:
            for op in ["encode", "decode"]:
                rr = [r for r in rows if r["label"] == lab and r["op"] == op and r["mode"] == "public"]
                rr.sort(key=lambda r: int(r["round"]))
                mbps = [float(r["mbps"]) for r in rr]
                ib = [int(r["instructions"]) / int(r["total_bytes"]) for r in rr]
                cb = [int(r["cycles"]) / int(r["total_bytes"]) for r in rr]
                data[(lab, op)] = {
                    "rounds": len(rr), "mbps_median": st.median(mbps),
                    "instr_per_B_median": st.median(ib), "cycles_per_B_median": st.median(cb),
                    "mbps_all": mbps, "instr_per_B_all": ib, "cycles_per_B_all": cb,
                    "all_hw_ok": all(int(r["hw_ok"]) == 1 for r in rr),
                    "hw_ok_values": sorted(set(int(r["hw_ok"]) for r in rr)),
                    "cpu": sorted(set(r["cpu"] for r in rr)),
                }
        up = UPSTREAM[layout]
        rep = {
            "manifest": samples["layouts"][layout]["manifest"],
            "sample_items": samples["layouts"][layout]["items"],
            "sample_raw_bytes": samples["layouts"][layout]["raw_bytes"],
            "labels": labels,
            "data": {},
            "run_dir": str(run_dir.relative_to(ROOT)).replace("\\", "/"),
        }
        for lab in labels:
            rep["data"][lab] = {}
            for op in ["encode", "decode"]:
                d = dict(data[(lab, op)])
                if lab != up and (up, op) in data:
                    a = {int(r["round"]): float(r["mbps"]) for r in rows if r["label"] == lab and r["op"] == op and r["mode"] == "public"}
                    b = {int(r["round"]): float(r["mbps"]) for r in rows if r["label"] == up and r["op"] == op and r["mode"] == "public"}
                    rounds = sorted(set(a) & set(b))
                    ratios = [a[k] / b[k] for k in rounds if b[k] > 0]
                    if ratios:
                        d["ratio_vs_" + up] = {"median": st.median(ratios), "min": min(ratios), "max": max(ratios), "rounds": len(ratios)}
                rep["data"][lab][op] = d
        out["layouts"][layout] = rep
        print("==", layout, "sample items", rep["sample_items"], "raw bytes", rep["sample_raw_bytes"])
        for lab in labels:
            for op in ["encode", "decode"]:
                d = data[(lab, op)]
                rq = rep["data"][lab][op].get("ratio_vs_" + up, {}).get("median", float("nan"))
                print(f"  {lab:20s} {op:6s} MB/s_med={d['mbps_median']:9.2f} instr/B={d['instr_per_B_median']:7.2f} "
                      f"cyc/B={d['cycles_per_B_median']:7.2f} hw_ok={d['all_hw_ok']} vs_{up}={rq:.3f}")
    RES.mkdir(parents=True, exist_ok=True)
    (RES / "timing_screen_wide16.json").write_text(json.dumps(out, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")
    print("wrote research/qoi-next/wide16/results/timing_screen_wide16.json")


if __name__ == "__main__":
    main()
