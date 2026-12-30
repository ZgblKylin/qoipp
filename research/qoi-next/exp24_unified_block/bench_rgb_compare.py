#!/usr/bin/env python3
"""Short-screening exp24 RGB/RGBA 32x1 block prototype vs frozen QP (c99ref21_core) and QOI
(third_party/qoi.h) through the perf14 public harness. NON-FINAL: CPU9, 3x80ms, loadavg recorded.
Also runs the K0 (no colour transform) plugin for instruction-count comparison."""
import csv, json, statistics as st, subprocess as sp, time
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
B = ROOT / "bin/qoi-next-research/build-exp24"
P = ROOT / "research/qoi-next/perf14"
E = ROOT / "research/qoi-next/exp24_unified_block"
RES = E / "results"
LABELS = ["exp24_k1", "exp24_k0", "qpu21", "qoi_c"]
def run_suite(tag, manifest, fmt, cpu=9, samples=3):
    outdir = B / ("run_" + tag); outdir.mkdir(parents=True, exist_ok=True)
    raw = outdir / "raw_samples.csv"; ver = outdir / "verify.csv"
    args = [str(B / "perf_driver"), "--manifest", str(P / "manifests" / (manifest + ".tsv")), "--format", fmt,
            "--cpu", str(cpu), "--modes", "public", "--ops", "encode,decode", "--hw-counters",
            "--samples", str(samples), "--target-ms", "80", "--warmup-ms", "20", "--seed", "1607",
            "--out", str(raw), "--verify-out", str(ver)]
    for lab in LABELS:
        args += ["--plugin", str(B / "plugins" / (lab + ".so")) + ":" + lab]
    info = {"tag": tag, "manifest": manifest, "fmt": fmt, "cpu": cpu, "samples": samples,
            "start": time.strftime("%Y-%m-%dT%H:%M:%S%z"),
            "loadavg_before": Path("/proc/loadavg").read_text().strip()}
    with (outdir / "driver.log").open("w") as f:
        r = sp.run(args, cwd=ROOT, stdout=f, stderr=f)
    info["loadavg_after"] = Path("/proc/loadavg").read_text().strip()
    if r.returncode != 0:
        print((outdir / "driver.log").read_text(errors="replace")[-2000:]); raise SystemExit(1)
    vr = list(csv.DictReader(ver.open()))
    by = {}
    for v in vr: by.setdefault(v["label"], {})[v["item"]] = v
    labels = [l for l in LABELS if l in by]
    items = sorted(set.intersection(*[set(by[l]) for l in labels])) if labels else []
    fails = [l for l in labels for k in items if by[l][k]["own_public_ok"] != "1"]
    stream_mismatch = {}
    for l in labels:
        if l != "exp24_k1":
            stream_mismatch[l] = [k for k in items if by[l][k]["stream_bytes"] != by["exp24_k1"][k]["stream_bytes"]]
    rows = list(csv.DictReader(raw.open()))
    data = {}
    for lab in labels:
        data[lab] = {}
        for op in ("encode", "decode"):
            rr = sorted([x for x in rows if x["label"] == lab and x["op"] == op], key=lambda x: int(x["round"]))
            mb = [float(x["mbps"]) for x in rr]
            ib = [int(x["instructions"]) / int(x["total_bytes"]) for x in rr]
            cb = [int(x["cycles"]) / int(x["total_bytes"]) for x in rr]
            data[lab][op] = {"rounds": len(rr), "mbps_median": st.median(mb), "instr_b_median": st.median(ib),
                             "cycles_b_median": st.median(cb), "mbps_all": mb, "instr_b_all": ib, "cycles_b_all": cb,
                             "hw_ok": all(int(x["hw_ok"]) == 1 for x in rr), "cpu": sorted({x["cpu"] for x in rr})}
    ratios = {}
    for base in ("qpu21", "qoi_c"):
        if base in data:
            ratios[base] = {op: {k: data["exp24_k1"][op][k] / data[base][op][k]
                                  for k in ("mbps_median", "instr_b_median", "cycles_b_median")}
                            for op in ("encode", "decode")}
    if "exp24_k0" in data:
        ratios["exp24_k0_over_k1"] = {op: {k: data["exp24_k0"][op][k] / data["exp24_k1"][op][k]
                                           for k in ("mbps_median", "instr_b_median", "cycles_b_median")}
                                      for op in ("encode", "decode")}
    return {"tag": tag, **info, "items": len(items), "self_failures": fails[:20], "stream_mismatch_vs_k1": {k: v for k, v in stream_mismatch.items()},
            "data": data, "ratios": ratios}
def main():
    res = {}
    for tag, fmt in (("rgb_strat", "rgb"), ("rgba_strat", "rgba")):
        res[tag] = run_suite(tag, tag, fmt)
    out = {"note": "SHORT SCREENING NOT FINAL; CPU9; public per-call API; 3x80ms; hw counters; perf14 manifests",
           "suites": res}
    (RES / "timing_rgb_compare.json").write_text(json.dumps(out, indent=1), encoding="utf-8")
    print("EXP24 RGB/RGBA SHORT SCREENING (NON-FINAL) CPU9 3x80ms")
    for tag, s in res.items():
        print(tag, "items", s["items"], "self_fail", len(s["self_failures"]), "loadavg", s["loadavg_before"], "->", s["loadavg_after"])
        for lab in LABELS:
            if lab not in s["data"]: continue
            for op in ("encode", "decode"):
                d = s["data"][lab][op]
                print(f"  {lab:9s} {op:6s} MB/s={d['mbps_median']:.2f} instr/B={d['instr_b_median']:.3f} cyc/B={d['cycles_b_median']:.3f} hw_ok={d['hw_ok']}")
        for base, r in s["ratios"].items():
            if base == "exp24_k0_over_k1":
                print("  k0/k1", {op: {k: round(v, 4) for k, v in r[op].items()} for op in r})
            else:
                print(f"  exp24_k1/{base}", {op: {k: round(v, 4) for k, v in r[op].items()} for op in r})
        if "qoi_c" in s["ratios"]:
            r = s["ratios"]["qoi_c"]
            print("  GO-LINE vs QOI: enc>=0.95x", r["encode"]["mbps_median"] >= 0.95,
                  "dec>=1.10x", r["decode"]["mbps_median"] >= 1.10,
                  "| NOGO enc<0.85x", r["encode"]["mbps_median"] < 0.85)
if __name__ == "__main__":
    main()
