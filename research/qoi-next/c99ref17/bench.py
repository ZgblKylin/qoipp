#!/usr/bin/env python3
"""QNC3 driver: byte verify + short screening timing (NON-FINAL).
Run from worktree root under WSL: python3 -B research/qoi-next/c99ref17/bench.py verify MANIFEST TAG
or: ... time MANIFEST TAG [samples target_ms warmup_ms]
"""
import sys, csv, json, subprocess as sp, statistics as st, time, hashlib, os
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
B = ROOT / "bin/qoi-next-research/build-ref17"
P = ROOT / "research/qoi-next/perf14"
E = ROOT / "research/qoi-next/c99ref17"
RES = E / "results"
LOCK = ROOT / "bin/qoi-next-research/build-bench-rounds/bench.lock"
LABELS = [("qnc3", "qnc3.so"), ("qoy_e2e", "qoy_e2e.so"), ("qoi_c", "qoi_c.so")]
def rel(p):
    try: return str(Path(p).resolve().relative_to(ROOT))
    except Exception: return str(p)
def manifest_format(manifest):
    for line in (ROOT / manifest).read_text().splitlines()[1:]:
        if line.strip():
            lay = line.split("\t")[1]
            return {"rgb24": "rgb24", "rgba32": "rgba32", "i420": "i420", "yuva420p": "yuva"}[lay]
    return "i420"
def driver(tag, manifest, fmt, samples, target_ms=80, warmup_ms=20, seed=1607, labels=None):
    outdir = B / ("run_" + tag); outdir.mkdir(parents=True, exist_ok=True)
    ver = outdir / "verify.csv"; raw = outdir / "raw_samples.csv"; log = outdir / "driver.log"
    cpu = int(os.environ.get("QNC3_CPU", "7"))
    args = [str(B / "perf_driver"), "--manifest", rel(manifest), "--format", fmt, "--cpu", str(cpu),
            "--modes", "public", "--ops", "encode,decode", "--hw-counters", "--samples", str(samples),
            "--target-ms", str(target_ms), "--warmup-ms", str(warmup_ms), "--seed", str(seed),
            "--out", rel(raw), "--verify-out", rel(ver)]
    only = set(labels) if labels is not None else None
    allowed = {"qnc3", "qoy_e2e"} if fmt in ("i420", "yuva") else {"qnc3", "qoi_c"}
    for label, so in LABELS:
        if label not in allowed: continue
        if only is not None and label not in only: continue
        args += ["--plugin", rel(B / "plugins" / so) + ":" + label]
    probe = sp.run(["bash", "-lc", "pgrep -af 'perf_driver' | grep -v pgrep || true"], capture_output=True, text=True)
    info = {"tag": tag, "manifest": manifest, "format": fmt, "samples": samples, "target_ms": target_ms,
            "warmup_ms": warmup_ms, "seed": seed, "cpu": cpu, "start": time.strftime("%Y-%m-%dT%H:%M:%S%z"),
            "loadavg_before": Path("/proc/loadavg").read_text().strip(), "other_perf_driver": probe.stdout.strip()}
    t0 = time.time()
    with log.open("w") as f:
        sp.run(args, cwd=ROOT, check=True, stdout=f, stderr=f)
    info["elapsed_s"] = round(time.time() - t0, 2); info["loadavg_after"] = Path("/proc/loadavg").read_text().strip()
    info["end"] = time.strftime("%Y-%m-%dT%H:%M:%S%z")
    (outdir / "run_info.json").write_text(json.dumps(info, indent=1))
    return outdir, info
def analyze_verify(outdir, tag, manifest, fmt):
    rows = list(csv.DictReader((outdir / "verify.csv").open()))
    by = {}; failures = []
    for r in rows:
        by.setdefault(r["label"], {})[r["item"]] = int(r["stream_bytes"])
        if r["own_public_ok"] != "1": failures.append((r["label"], r["item"], r["own_public_ok"], r["stream_bytes"]))
    items = sorted(by["qnc3"].keys()) if "qnc3" in by else []
    rep = {"tag": tag, "manifest": manifest, "format": fmt, "items": len(items), "failures": failures,
           "labels": {}, "comparisons": {}, "note": "bytes via perf14 perf_driver public encode; qoy_e2e=third_party/qoy.h, qoi_c=third_party/qoi.h"}
    for lab in by:
        rep["labels"][lab] = {"total_stream_bytes": sum(by[lab].values()),
            "sha256_of_sizes": hashlib.sha256(",".join(f"{it}:{by[lab][it]}" for it in sorted(by[lab])).encode()).hexdigest()}
    base = "qoy_e2e" if fmt in ("i420", "yuva") else "qoi_c"
    if "qnc3" in by and base in by:
        q = by[base]; tot = sum(q.values()); agg = 0; wins = 0; ties = 0; worse = []
        for it in items:
            a = by["qnc3"][it]; b = q[it]; agg += a - b
            if a < b: wins += 1
            elif a == b: ties += 1
            else: worse.append({"item": it, "qnc3": a, "base": b, "delta": a - b})
        rep["comparisons"]["qnc3"] = {"base": base, "vs_base_total_delta": agg, "vs_base_total": tot,
            "vs_base_pct": round(100.0 * agg / tot, 3) if tot else None, "vs_base_strict_smaller": wins,
            "vs_base_ties": ties, "vs_base_not_smaller": sorted(worse, key=lambda d: -d["delta"]),
            "vs_base_not_smaller_count": len(worse)}
    rep["per_item"] = {it: {lab: by[lab][it] for lab in by} for it in items}
    RES.mkdir(exist_ok=True)
    (RES / ("verify_" + tag + ".json")).write_text(json.dumps(rep, indent=1))
    with (RES / ("verify_" + tag + ".csv")).open("w", newline="") as f:
        wr = csv.writer(f); wr.writerow(["item"] + [lab for lab, _ in LABELS if lab in by])
        for it in items: wr.writerow([it] + [by[lab][it] for lab, _ in LABELS if lab in by])
    print(json.dumps({k: rep[k] for k in ["tag", "items", "failures", "labels", "comparisons"]}, indent=1))
def analyze_timing(outdir, tag):
    rows = list(csv.DictReader((outdir / "raw_samples.csv").open()))
    labels = []
    for r in rows:
        if r["label"] not in labels: labels.append(r["label"])
    data = {}
    for lab in labels:
        for op in ["encode", "decode"]:
            rr = [r for r in rows if r["label"] == lab and r["op"] == op and r["mode"] == "public"]
            rr.sort(key=lambda r: int(r["round"]))
            mbps = [float(r["mbps"]) for r in rr]; ib = [int(r["instructions"]) / int(r["total_bytes"]) for r in rr]; cb = [int(r["cycles"]) / int(r["total_bytes"]) for r in rr]
            data[(lab, op)] = {"rounds": len(rr), "mbps_median": st.median(mbps), "instr_per_B_median": st.median(ib),
                "cycles_per_B_median": st.median(cb), "mbps_all": mbps, "all_hw_ok": all(int(r["hw_ok"]) == 1 for r in rr), "cpu": sorted(set(r["cpu"] for r in rr))}
    rep = {"tag": tag, "rows": len(rows), "labels": labels, "data": {}, "note": "SHORT SCREENING, NOT FINAL ACCEPTANCE; CPU-pinned single-thread public API"}
    for lab in labels:
        rep["data"][lab] = {}
        for op in ["encode", "decode"]:
            d = dict(data[(lab, op)])
            rep["data"][lab][op] = d
    out = RES / ("timing_" + tag + ".json"); out.write_text(json.dumps(rep, indent=1))
    print("SCREENING timing (NON-FINAL, short rounds):", tag)
    print("label                          op       MB/s   instr/B cyc/B")
    for lab in labels:
        for op in ["encode", "decode"]:
            d = data[(lab, op)]
            print(f"{lab:30s} {op:7s} {d['mbps_median']:8.2f} {d['instr_per_B_median']:8.2f} {d['cycles_per_B_median']:6.2f}")
def lock_free():
    if not LOCK.exists(): return True
    return sp.run(["bash", "-lc", f"flock -n '{LOCK}' -c true"], capture_output=True).returncode == 0
def main():
    mode = sys.argv[1] if len(sys.argv) > 1 else "verify"
    manifest = sys.argv[2]; tag = sys.argv[3]; fmt = manifest_format(manifest)
    only = None
    if "QNC3_LABELS" in os.environ: only = set(x for x in os.environ["QNC3_LABELS"].split(",") if x)
    if mode == "verify":
        outdir, info = driver("verify_" + tag, manifest, fmt, 0, labels=only)
        analyze_verify(outdir, tag, manifest, fmt)
    elif mode == "time":
        samples = int(sys.argv[4]) if len(sys.argv) > 4 else 3
        target_ms = int(sys.argv[5]) if len(sys.argv) > 5 else 80
        warmup_ms = int(sys.argv[6]) if len(sys.argv) > 6 else 20
        if not lock_free(): print("bench.lock held; refusing timing"); raise SystemExit(3)
        outdir, info = driver("time_" + tag, manifest, fmt, samples, target_ms=target_ms, warmup_ms=warmup_ms, labels=only)
        print("run_info:", json.dumps(info)); analyze_timing(outdir, tag)
    else:
        print("usage: bench.py verify MANIFEST TAG | time MANIFEST TAG [samples target_ms warmup_ms]"); raise SystemExit(2)
if __name__ == "__main__":
    main()
