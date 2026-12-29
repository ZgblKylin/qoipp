#!/usr/bin/env python3
"""EX16 YUV experiment driver: verify + byte comparison + short screening timing.
Run from worktree root under WSL: python3 -B research/qoi-next/exp16_yuv/bench.py verify MANIFEST TAG
Timing is short, pinned CPU9, labelled NON-FINAL; refuses if bench.lock is held.
"""
import sys, csv, json, subprocess as sp, statistics as st, time, hashlib, os, re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
B = ROOT / "bin/qoi-next-research/build-exp16-yuv"
P = ROOT / "research/qoi-next/perf14"
E = ROOT / "research/qoi-next/exp16_yuv"
RES = E / "results"
LOCK = ROOT / "bin/qoi-next-research/build-bench-rounds/bench.lock"
M = P / "manifests"

LABELS = [
    ("ex16", "ex16.so"),
    ("ex16_nosparse", "ex16_nosparse.so"),
    ("ex16_noesc", "ex16_noesc.so"),
    ("ex16_noesc3", "ex16_noesc3.so"),
    ("ex16_noesc4", "ex16_noesc4.so"),
    ("ex16_nosp2", "ex16_nosp2.so"),
    ("ex16_oldpred", "ex16_oldpred.so"),
    ("qoy_e2e", "qoy_e2e.so"),
]

def rel(p):
    try:
        return str(Path(p).resolve().relative_to(ROOT))
    except Exception:
        return str(p)

def manifest_format(manifest):
    hdr = (ROOT / manifest).read_text().splitlines()
    for line in hdr[1:]:
        if not line.strip():
            continue
        cols = line.split("\t")
        return "yuva" if cols[1] == "yuva420p" else "i420"
    return "i420"

def driver(tag, manifest, fmt, samples, target_ms=80, warmup_ms=20, seed=1607, labels=None):
    outdir = B / ("run_" + tag)
    outdir.mkdir(parents=True, exist_ok=True)
    ver = outdir / "verify.csv"
    raw = outdir / "raw_samples.csv"
    log = outdir / "driver.log"
    cpu = int(os.environ.get("EX16_CPU", "9"))
    args = [str(B / "perf_driver"), "--manifest", rel(manifest), "--format", fmt,
            "--cpu", str(cpu), "--modes", "public", "--ops", "encode,decode",
            "--hw-counters", "--samples", str(samples),
            "--target-ms", str(target_ms), "--warmup-ms", str(warmup_ms),
            "--seed", str(seed), "--out", rel(raw), "--verify-out", rel(ver)]
    only = set(labels) if labels is not None else None
    for label, so in LABELS:
        if only is not None and label not in only:
            continue
        args += ["--plugin", rel(B / "plugins" / so) + ":" + label]
    probe = sp.run(["bash", "-lc", "pgrep -af 'perf_driver' | grep -v pgrep || true"], capture_output=True, text=True)
    info = {"tag": tag, "manifest": manifest, "format": fmt, "samples": samples,
            "target_ms": target_ms, "warmup_ms": warmup_ms, "seed": seed, "cpu": cpu,
            "start": time.strftime("%Y-%m-%dT%H:%M:%S%z"),
            "loadavg_before": Path("/proc/loadavg").read_text().strip(),
            "other_perf_driver": probe.stdout.strip()}
    t0 = time.time()
    with log.open("w") as f:
        sp.run(args, cwd=ROOT, check=True, stdout=f, stderr=f)
    info["elapsed_s"] = round(time.time() - t0, 2)
    info["loadavg_after"] = Path("/proc/loadavg").read_text().strip()
    info["end"] = time.strftime("%Y-%m-%dT%H:%M:%S%z")
    (outdir / "run_info.json").write_text(json.dumps(info, indent=1))
    return outdir, info

def analyze_verify(outdir, tag, manifest, fmt):
    rows = list(csv.DictReader((outdir / "verify.csv").open()))
    by = {}
    failures = []
    for r in rows:
        lab = r["label"]; item = r["item"]
        by.setdefault(lab, {})[item] = int(r["stream_bytes"])
        if r["own_public_ok"] != "1":
            failures.append((lab, item, r["own_public_ok"], r["stream_bytes"]))
    items = sorted(by["qoy_e2e"].keys())
    rep = {"tag": tag, "manifest": manifest, "format": fmt, "items": len(items),
           "failures": failures, "labels": {}, "comparisons": {},
           "note": "bytes measured with perf14 perf_driver public encode; qoy_e2e = third_party/qoy.h"}
    for lab in by:
        rep["labels"][lab] = {
            "total_stream_bytes": sum(by[lab][v] for v in by[lab]),
            "sha256_of_sizes": hashlib.sha256(
                ",".join(f"{it}:{by[lab][it]}" for it in sorted(by[lab])).encode()).hexdigest(),
        }
    qoy = by["qoy_e2e"]
    for variant in ["ex16", "ex16_nosparse", "ex16_noesc", "ex16_oldpred", "ex16_noesc3", "ex16_noesc4", "ex16_nosp2"]:
        if variant not in by:
            continue
        agg = 0; wins = 0; ties = 0; worse = []
        for it in items:
            a = by[variant][it]; b = qoy[it]
            agg += a - b
            if a < b: wins += 1
            elif a == b: ties += 1
            else: worse.append({"item": it, "ex16": a, "qoy": b, "delta": a - b})
        rep["comparisons"][variant] = {
            "vs_qoy_total_delta": agg,
            "vs_qoy_total_qoy": sum(qoy.values()),
            "vs_qoy_pct": (round(100.0 * agg / sum(qoy.values()), 3) if sum(qoy.values()) else None),
            "vs_qoy_strict_smaller": wins, "vs_qoy_ties": ties,
            "vs_qoy_not_smaller": sorted(worse, key=lambda d: -d["delta"]),
        }
    rep["per_item"] = {it: {lab: by[lab][it] for lab in by} for it in items}
    RES.mkdir(exist_ok=True)
    out = RES / ("verify_" + tag + ".json")
    out.write_text(json.dumps(rep, indent=1))
    # CSV of per-item sizes
    csv_out = RES / ("verify_" + tag + ".csv")
    with csv_out.open("w", newline="") as f:
        wr = csv.writer(f)
        wr.writerow(["item"] + [lab for _, lab in LABELS if lab in by])
        for it in items:
            wr.writerow([it] + [by[lab][it] for _, lab in LABELS if lab in by])
    print(json.dumps({k: rep[k] for k in ["tag", "items", "failures", "labels", "comparisons"]}, indent=1))
    print("wrote", rel(out))

def analyze_timing(outdir, tag):
    rows = list(csv.DictReader((outdir / "raw_samples.csv").open()))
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
                "mbps_all": mbps, "all_hw_ok": all(int(r["hw_ok"]) == 1 for r in rr),
                "cpu": sorted(set(r["cpu"] for r in rr)),
            }
    def ratio_series(a, b, op):
        x = data[(a, op)]["mbps_all"]; y = data[(b, op)]["mbps_all"]
        return [u / v for u, v in zip(x, y)]
    rep = {"tag": tag, "rows": len(rows), "labels": labels, "data": {},
           "note": "SHORT SCREENING, NOT FINAL ACCEPTANCE; CPU-pinned single-thread public API"}
    for lab in labels:
        rep["data"][lab] = {}
        for op in ["encode", "decode"]:
            d = dict(data[(lab, op)])
            if "qoy_e2e" in labels and lab != "qoy_e2e":
                rs = ratio_series(lab, "qoy_e2e", op)
                d["ratio_vs_qoy_e2e"] = {"median": st.median(rs), "min": min(rs), "max": max(rs),
                                         "wins": sum(1 for v in rs if v > 1.0), "rounds": len(rs)}
            rep["data"][lab][op] = d
    out = RES / ("timing_" + tag + ".json")
    RES.mkdir(exist_ok=True)
    out.write_text(json.dumps(rep, indent=1))
    print("SCREENING timing (NON-FINAL, short rounds):", tag)
    print("label                          op       MB/s   instr/B cyc/B  vs_qoy3")
    for lab in labels:
        for op in ["encode", "decode"]:
            d = data[(lab, op)]
            rq = d.get("ratio_vs_qoy_e2e", {}).get("median", float("nan"))
            print(f"{lab:30s} {op:7s} {d['mbps_median']:8.2f} {d['instr_per_B_median']:8.2f} {d['cycles_per_B_median']:6.2f}  {rq:7.3f}")
    print("wrote", rel(out))

def lock_free():
    if not LOCK.exists():
        return True
    r = sp.run(["bash", "-lc", f"flock -n '{LOCK}' -c true"], capture_output=True)
    return r.returncode == 0

def main():
    mode = sys.argv[1] if len(sys.argv) > 1 else "verify"
    if mode == "verify":
        manifest = sys.argv[2]
        tag = sys.argv[3]
        fmt = manifest_format(manifest)
        only = None
        if "EX16_LABELS" in os.environ:
            only = set(x for x in os.environ["EX16_LABELS"].split(",") if x)
        outdir, info = driver("verify_" + tag, manifest, fmt, 0, labels=only)
        analyze_verify(outdir, tag, manifest, fmt)
    elif mode == "time":
        manifest = sys.argv[2]
        tag = sys.argv[3]
        samples = int(sys.argv[4]) if len(sys.argv) > 4 else 3
        target_ms = int(sys.argv[5]) if len(sys.argv) > 5 else 80
        warmup_ms = int(sys.argv[6]) if len(sys.argv) > 6 else 20
        fmt = manifest_format(manifest)
        if not lock_free():
            print("bench.lock held by another run; refusing timing")
            raise SystemExit(3)
        only = None
        if "EX16_LABELS" in os.environ:
            only = set(x for x in os.environ["EX16_LABELS"].split(",") if x)
        outdir, info = driver("time_" + tag, manifest, fmt, samples,
                              target_ms=target_ms, warmup_ms=warmup_ms, labels=only)
        print("run_info:", json.dumps(info))
        analyze_timing(outdir, tag)
    else:
        print("usage: bench.py verify MANIFEST TAG | time MANIFEST TAG [samples target_ms warmup_ms]")
        raise SystemExit(2)

if __name__ == "__main__":
    main()
