#!/usr/bin/env python3
"""QP RGB ablation short screening: perf_driver on rgb_strat/rgba_strat with frozen qpu21
and YUV-ablated qpu_ablate plugins; compares verify stream bytes and instr/B, MB/s. NON-FINAL."""
import csv, json, statistics as st, subprocess as sp, time
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
B = ROOT / "bin/qoi-next-research/build-exp23-yuv444"
P = ROOT / "research/qoi-next/perf14"
E = ROOT / "research/qoi-next/exp23_yuv444"
RES = E / "results"
def run(mf, fmt, cpu=9, samples=3):
    outdir = B / ("run_rgbab_" + mf); outdir.mkdir(parents=True, exist_ok=True)
    raw = outdir / "raw_samples.csv"; ver = outdir / "verify.csv"
    args = [str(B / "perf_driver"), "--manifest", str(P / "manifests" / (mf + ".tsv")), "--format", fmt,
            "--cpu", str(cpu), "--modes", "public", "--ops", "encode,decode", "--hw-counters",
            "--samples", str(samples), "--target-ms", "80", "--warmup-ms", "20", "--seed", "1607",
            "--out", str(raw), "--verify-out", str(ver),
            "--plugin", str(B / "plugins/qpu21.so") + ":qpu21",
            "--plugin", str(B / "plugins/qpu_ablate.so") + ":qpu_ablate"]
    info = {"manifest": mf, "fmt": fmt, "loadavg_before": Path("/proc/loadavg").read_text().strip()}
    with (outdir / "driver.log").open("w") as f:
        r = sp.run(args, cwd=ROOT, stdout=f, stderr=f)
    info["loadavg_after"] = Path("/proc/loadavg").read_text().strip()
    if r.returncode != 0:
        print((outdir / "driver.log").read_text(errors="replace")[-1200:]); raise SystemExit(1)
    vr = list(csv.DictReader(ver.open()))
    by = {}
    for v in vr: by.setdefault(v["label"], {})[v["item"]] = v
    a = by.get("qpu21", {}); b = by.get("qpu_ablate", {})
    same = sorted(set(a) & set(b))
    mism = [k for k in same if a[k]["stream_bytes"] != b[k]["stream_bytes"]]
    fails = [k for k in same if a[k]["own_public_ok"] != "1" or b[k]["own_public_ok"] != "1"]
    rows = list(csv.DictReader(raw.open()))
    data = {}
    for lab in ("qpu21", "qpu_ablate"):
        data[lab] = {}
        for op in ("encode", "decode"):
            rr = sorted([x for x in rows if x["label"] == lab and x["op"] == op], key=lambda x: int(x["round"]))
            ib = [int(x["instructions"]) / int(x["total_bytes"]) for x in rr]
            cb = [int(x["cycles"]) / int(x["total_bytes"]) for x in rr]
            mb = [float(x["mbps"]) for x in rr]
            data[lab][op] = {"mbps_median": st.median(mb), "instr_b_median": st.median(ib),
                             "cycles_b_median": st.median(cb), "hw_ok": all(int(x["hw_ok"]) == 1 for x in rr)}
    ratios = {op: {k: data["qpu_ablate"][op][k] / data["qpu21"][op][k] for k in ("mbps_median", "instr_b_median", "cycles_b_median")}
              for op in ("encode", "decode")}
    return {"manifest": mf, **info, "items": len(same), "stream_mismatch": mism, "self_failures": fails,
            "data": data, "ratios_ablate_over_orig": ratios}
def main():
    res = {}
    for mf, fmt in (("rgb_strat", "rgb"), ("rgba_strat", "rgba")):
        res[mf] = run(mf, fmt)
    (RES / "timing_rgb_ablation.json").write_text(json.dumps({"note": "SHORT SCREENING NOT FINAL; CPU9; 3x80ms; perf14 public plugin", "suites": res}, indent=1))
    for mf, s in res.items():
        print(mf, "items", s["items"], "mismatch", s["stream_mismatch"], "self_fail", s["self_failures"], s["loadavg_before"], "->", s["loadavg_after"])
        for op in ("encode", "decode"):
            r = s["ratios_ablate_over_orig"][op]
            print(f"  {op}: mbps ratio={r['mbps_median']:.4f} instr/B ratio={r['instr_b_median']:.4f} cycles/B ratio={r['cycles_b_median']:.4f}")
            for lab in ("qpu21", "qpu_ablate"):
                d = s["data"][lab][op]
                print(f"    {lab:11s} MB/s={d['mbps_median']:.2f} instr/B={d['instr_b_median']:.3f} cyc/B={d['cycles_b_median']:.3f} hw_ok={d['hw_ok']}")
if __name__ == "__main__":
    main()
