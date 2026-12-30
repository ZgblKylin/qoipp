#!/usr/bin/env python3
"""420 side-effect check: run perf_driver (public harness) on i420_strat/yuva_strat with
frozen ref21yuv.so and exp23yuv.so (same block core copy), compare verify stream bytes and
instr/B, cycles/B, MB/s. Short screening, CPU9, 3x80ms."""
import csv, json, os, statistics as st, subprocess as sp, sys, time
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
B = ROOT / "bin/qoi-next-research/build-exp23-yuv444"
P = ROOT / "research/qoi-next/perf14"
E = ROOT / "research/qoi-next/exp23_yuv444"
RES = E / "results"
def run_suite(tag, manifest, fmt, cpu=9, samples=3):
    outdir = B / ("run_420_" + tag)
    outdir.mkdir(parents=True, exist_ok=True)
    ver = outdir / "verify.csv"; raw = outdir / "raw_samples.csv"
    args = [str(B / "perf_driver"), "--manifest", str(manifest), "--format", fmt, "--cpu", str(cpu),
            "--modes", "public", "--ops", "encode,decode", "--hw-counters", "--samples", str(samples),
            "--target-ms", "80", "--warmup-ms", "20", "--seed", "1607", "--out", str(raw),
            "--verify-out", str(ver),
            "--plugin", str(B / "plugins/ref21yuv.so") + ":ref21yuv",
            "--plugin", str(B / "plugins/exp23yuv.so") + ":exp23yuv"]
    info = {"tag": tag, "cpu": cpu, "samples": samples, "start": time.strftime("%Y-%m-%dT%H:%M:%S%z"),
            "loadavg_before": Path("/proc/loadavg").read_text().strip()}
    with (outdir / "driver.log").open("w") as f:
        r = sp.run(args, cwd=ROOT, stdout=f, stderr=f)
    info["loadavg_after"] = Path("/proc/loadavg").read_text().strip()
    if r.returncode != 0:
        print((outdir / "driver.log").read_text(errors="replace")[-1500:])
        raise SystemExit(1)
    vrows = list(csv.DictReader(ver.open()))
    by = {}
    for v in vrows:
        by.setdefault(v["label"], {})[v["item"]] = v
    ref = by.get("ref21yuv", {}); exp = by.get("exp23yuv", {})
    same_items = sorted(set(ref) & set(exp))
    stream_mismatch = [k for k in same_items if ref[k]["stream_bytes"] != exp[k]["stream_bytes"]]
    fail_self = [k for k in same_items if ref[k]["own_public_ok"] != "1" or exp[k]["own_public_ok"] != "1"]
    rows = list(csv.DictReader(raw.open()))
    data = {}
    for lab in ("ref21yuv", "exp23yuv"):
        data[lab] = {}
        for op in ("encode", "decode"):
            rr = sorted([x for x in rows if x["label"] == lab and x["op"] == op], key=lambda x: int(x["round"]))
            mb = [float(x["mbps"]) for x in rr]
            ib = [int(x["instructions"]) / int(x["total_bytes"]) for x in rr]
            cb = [int(x["cycles"]) / int(x["total_bytes"]) for x in rr]
            data[lab][op] = {"rounds": len(rr), "mbps_median": st.median(mb), "instr_b_median": st.median(ib),
                             "cycles_b_median": st.median(cb), "mbps_all": mb,
                             "hw_ok": all(int(x["hw_ok"]) == 1 for x in rr), "cpu": sorted({x["cpu"] for x in rr})}
    ratios = {}
    for op in ("encode", "decode"):
        ratios[op] = {"mbps": data["exp23yuv"][op]["mbps_median"] / data["ref21yuv"][op]["mbps_median"],
                      "instr_b": data["exp23yuv"][op]["instr_b_median"] / data["ref21yuv"][op]["instr_b_median"],
                      "cycles_b": data["exp23yuv"][op]["cycles_b_median"] / data["ref21yuv"][op]["cycles_b_median"]}
    return {"tag": tag, **info, "items_compared": len(same_items), "stream_mismatch": stream_mismatch,
            "self_failures": fail_self, "data": data, "ratios_exp23_over_ref21": ratios}
def main():
    res = {}
    for tag, fmt in (("i420_strat", "i420"), ("yuva_strat", "yuva")):
        res[tag] = run_suite(tag, P / "manifests" / (tag + ".tsv"), fmt)
    out = {"note": "SHORT SCREENING NOT FINAL; CPU9; public per-call API; 3x80ms; hw counters", "suites": res}
    (RES / "timing_420_side_effect.json").write_text(json.dumps(out, indent=1), encoding="utf-8")
    print("420 SIDE-EFFECT SHORT SCREENING (NON-FINAL)")
    for tag, s in res.items():
        print(tag, "items", s["items_compared"], "stream_mismatch", s["stream_mismatch"], "self_fail", s["self_failures"],
              "loadavg", s["loadavg_before"], "->", s["loadavg_after"])
        for lab in ("ref21yuv", "exp23yuv"):
            for op in ("encode", "decode"):
                d = s["data"][lab][op]
                print(f"  {lab:9s} {op:6s} MB/s={d['mbps_median']:.2f} instr/B={d['instr_b_median']:.3f} cyc/B={d['cycles_b_median']:.3f} hw_ok={d['hw_ok']}")
        for op in ("encode", "decode"):
            r = s["ratios_exp23_over_ref21"][op]
            print(f"  ratio exp23/ref21 {op}: mbps={r['mbps']:.4f} instr/B={r['instr_b']:.4f} cycles/B={r['cycles_b']:.4f}")
if __name__ == "__main__":
    main()
