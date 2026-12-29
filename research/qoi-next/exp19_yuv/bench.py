#!/usr/bin/env python3
"""exp19-yuv short screening timing (NON-FINAL): CPU9, public, 3x80ms, 20ms warmup, seed 1607."""
import csv, json, os, subprocess as sp, statistics as st, sys, time
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
B = ROOT / "bin/qoi-next-research/build-exp19-yuv"
P = ROOT / "research/qoi-next/perf14"
E = ROOT / "research/qoi-next/exp19_yuv"
RES = E / "results"
def manifest_format(manifest):
    for line in (ROOT / manifest).read_text().splitlines()[1:]:
        if line.strip():
            lay = line.split("\t")[1]
            return {"rgb24": "rgb", "rgba32": "rgba", "i420": "i420", "yuva420p": "yuva"}[lay]
    return "i420"
def driver(tag, manifest, fmt, samples, target_ms=80, warmup_ms=20, seed=1607):
    outdir = B / ("run_" + tag)
    outdir.mkdir(parents=True, exist_ok=True)
    ver = outdir / "verify.csv"
    raw = outdir / "raw_samples.csv"
    log = outdir / "driver.log"
    cpu = int(os.environ.get("EXP19_CPU", "9"))
    labels = [("exp19yuv", "exp19yuv.so"), ("ref16", "ref16.so"), ("qoy_e2e", "qoy_e2e.so")]
    args = [str(B / "perf_driver"), "--manifest", manifest, "--format", fmt, "--cpu", str(cpu),
            "--modes", "public", "--ops", "encode,decode", "--hw-counters", "--samples", str(samples),
            "--target-ms", str(target_ms), "--warmup-ms", str(warmup_ms), "--seed", str(seed),
            "--out", str(raw), "--verify-out", str(ver)]
    for label, so in labels:
        args += ["--plugin", str(B / "plugins" / so) + ":" + label]
    info = {"tag": tag, "manifest": manifest, "format": fmt, "samples": samples, "target_ms": target_ms,
            "warmup_ms": warmup_ms, "seed": seed, "cpu": cpu, "start": time.strftime("%Y-%m-%dT%H:%M:%S%z"),
            "loadavg_before": Path("/proc/loadavg").read_text().strip()}
    t0 = time.time()
    with log.open("w") as f:
        r = sp.run(args, cwd=ROOT, stdout=f, stderr=f)
    info["elapsed_s"] = round(time.time() - t0, 2)
    info["loadavg_after"] = Path("/proc/loadavg").read_text().strip()
    if r.returncode != 0:
        print(log.read_text(errors="replace")[-1500:])
        raise SystemExit(1)
    (outdir / "run_info.json").write_text(json.dumps(info, indent=1))
    rows = list(csv.DictReader(raw.open()))
    labels_seen = []
    for row in rows:
        if row["label"] not in labels_seen:
            labels_seen.append(row["label"])
    data = {}
    for lab in labels_seen:
        data[lab] = {}
        for op in ["encode", "decode"]:
            rr = [row for row in rows if row["label"] == lab and row["op"] == op and row["mode"] == "public"]
            rr.sort(key=lambda row: int(row["round"]))
            mbps = [float(row["mbps"]) for row in rr]
            ib = [int(row["instructions"]) / int(row["total_bytes"]) for row in rr]
            cb = [int(row["cycles"]) / int(row["total_bytes"]) for row in rr]
            data[lab][op] = {"rounds": len(rr), "mbps_median": st.median(mbps), "instr_per_B_median": st.median(ib),
                             "cycles_per_B_median": st.median(cb), "mbps_all": mbps,
                             "all_hw_ok": all(int(row["hw_ok"]) == 1 for row in rr),
                             "cpu": sorted(set(row["cpu"] for row in rr))}
    rep = {"tag": tag, **info, "data": data, "note": "SHORT SCREENING, NOT FINAL; CPU-pinned public API"}
    out = RES / ("timing_" + tag + ".json")
    out.write_text(json.dumps(rep, indent=1))
    print("SCREENING (NON-FINAL)", tag, "loadavg", info["loadavg_before"], "->", info["loadavg_after"])
    print("label        op       MB/s   instr/B cyc/B  hw_ok")
    for lab in labels_seen:
        for op in ["encode", "decode"]:
            d = data[lab][op]
            print(f"{lab:12s} {op:6s} {d['mbps_median']:8.2f} {d['instr_per_B_median']:8.2f} {d['cycles_per_B_median']:6.2f}  {d['all_hw_ok']}")
    return data
def main():
    suite = sys.argv[1] if len(sys.argv) > 1 else "i420_strat"
    samples = int(sys.argv[2]) if len(sys.argv) > 2 else 3
    target_ms = int(sys.argv[3]) if len(sys.argv) > 3 else 80
    warmup_ms = int(sys.argv[4]) if len(sys.argv) > 4 else 20
    manifest = f"{P}/manifests/{suite}.tsv"
    fmt = manifest_format(manifest)
    data = driver(suite, manifest, fmt, samples, target_ms, warmup_ms, 1607)
    if "exp19yuv" in data and "qoy_e2e" in data:
        for op in ["encode", "decode"]:
            a = data["exp19yuv"][op]
            b = data["qoy_e2e"][op]
            print(f"paired MB/s {suite} {op}: exp19yuv/qoy_e2e = {a['mbps_median']/b['mbps_median']:.3f}x  instr {a['instr_per_B_median']:.2f} vs {b['instr_per_B_median']:.2f}")
main()
