#!/usr/bin/env python3
"""Supplementary 5x120ms short screen (NOT final): stability check exp19 vs exp18 vs qoi_c."""
import csv, json, statistics as st, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
import bench

RES = bench.RES
PLUGINS = [("qoi_c", "qoi_c.so"), ("qoi_plus18", "qoi_plus18.so"), ("qoi_plus", "qoi_plus.so")]


def main():
    out = {"note": "supplementary 5x120ms public short screen, NOT final", "cpu": bench.CPU, "samples": 5,
           "target_ms": 120, "warmup_ms": 20, "seed": bench.SEED_TIME, "manifests": {}, "runs": []}
    rows_out = []
    for name, layout, fmt in bench.MANIFESTS:
        if name not in bench.TIMING_MANIFESTS:
            continue
        ver, raw, info = bench.run_driver("time5", name, fmt, PLUGINS, 5, 120, 20, bench.SEED_TIME)
        rows = list(csv.DictReader(raw.open()))
        labels = []
        for r in rows:
            if r["label"] not in labels:
                labels.append(r["label"])
        data = {}
        for lab in labels:
            for op in ("encode", "decode"):
                rr = sorted([r for r in rows if r["label"] == lab and r["op"] == op], key=lambda r: int(r["round"]))
                if not rr:
                    continue
                data[(lab, op)] = {
                    "rounds": len(rr),
                    "mbps_median": st.median(float(r["mbps"]) for r in rr),
                    "instr_per_B_median": st.median(int(r["instructions"]) / int(r["total_bytes"]) for r in rr),
                    "cycles_per_B_median": st.median(int(r["cycles"]) / int(r["total_bytes"]) for r in rr),
                    "mbps_rounds": [float(r["mbps"]) for r in rr],
                    "instr_rounds": [int(r["instructions"]) / int(r["total_bytes"]) for r in rr],
                    "hw_ok": all(int(r["hw_ok"]) == 1 for r in rr),
                    "cpus": sorted(set(int(r["cpu"]) for r in rr)),
                }
        for lab in labels:
            for op in ("encode", "decode"):
                if (lab, op) not in data:
                    continue
                for ref, key in (("qoi_c", "ratio_vs_qoi_paired"), ("qoi_plus18", "ratio_vs_ref18_paired")):
                    if ref == lab or (ref, op) not in data:
                        continue
                    a = data[(lab, op)]["mbps_rounds"]
                    b = data[(ref, op)]["mbps_rounds"]
                    data[(lab, op)][key] = st.median(a[i] / b[i] for i in range(min(len(a), len(b))))
        mrep = {}
        print("[time5] %s (CPU%d, 5x120ms, seed %d) load=%s" %
              (name, bench.CPU, bench.SEED_TIME, info["loadavg_before"]))
        for lab in labels:
            mrep[lab] = {}
            for op in ("encode", "decode"):
                if (lab, op) not in data:
                    continue
                d = data[(lab, op)]
                mrep[lab][op] = {k: v for k, v in d.items() if k != "mbps_rounds"}
                print("   %-12s %-6s MB/s=%8.2f instr/B=%6.2f cyc/B=%5.2f hw_ok=%s vs_qoi=%s vs_exp18=%s" %
                      (lab, op, d["mbps_median"], d["instr_per_B_median"], d["cycles_per_B_median"], d["hw_ok"],
                       ("%.3f" % d["ratio_vs_qoi_paired"]) if "ratio_vs_qoi_paired" in d else "-",
                       ("%.3f" % d["ratio_vs_ref18_paired"]) if "ratio_vs_ref18_paired" in d else "-"))
                rows_out.append({"manifest": name, "label": lab, "op": op, "rounds": d["rounds"],
                                 "mbps_median": round(d["mbps_median"], 4),
                                 "instr_per_B_median": round(d["instr_per_B_median"], 4),
                                 "cycles_per_B_median": round(d["cycles_per_B_median"], 4),
                                 "hw_ok": int(d["hw_ok"]),
                                 "paired_mbps_vs_qoi": round(d.get("ratio_vs_qoi_paired", 0.0), 5),
                                 "paired_mbps_vs_exp18": round(d.get("ratio_vs_ref18_paired", 0.0), 5)})
        out["manifests"][name] = mrep
        out["runs"].append(info)
    (RES / "time5.json").write_text(json.dumps(out, indent=1))
    with (RES / "time5.csv").open("w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=list(rows_out[0].keys()))
        w.writeheader()
        w.writerows(rows_out)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
