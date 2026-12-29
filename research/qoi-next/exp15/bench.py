#!/usr/bin/env python3
"""EX15 experiment driver: verify + short screening timing (NOT final acceptance).
Run from worktree root under WSL: python3 -B research/qoi-next/exp15/bench.py verify|time|all
Timing is pinned CPU6 single-thread, short, labelled non-final; refuses if another
persistent bench.lock is held. Never modifies formal codec/spec.
"""
import sys, csv, json, subprocess as sp, statistics as st, time, hashlib, os
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
B = ROOT / "bin/qoi-next-research/build-exp15"
P = ROOT / "research/qoi-next/perf14"
E = ROOT / "research/qoi-next/exp15"
RES = E / "results"
MAN = P / "manifests/i420_strat.tsv"
LOCK = ROOT / "bin/qoi-next-research/build-bench-rounds/bench.lock"

LABELS = [
    ("ex15", "ex15.so"),
    ("ex15_nosplit", "ex15_nosplit.so"),
    ("ex15_norow", "ex15_norow.so"),
    ("ex15_nolong", "ex15_nolong.so"),
    ("ex15_plain", "ex15_plain.so"),
    ("qn_pruned", "qn_pruned.so"),
    ("qn_combined", "qn_combined.so"),
    ("qoy_e2e", "qoy_e2e.so"),
]

def rel(p):
    try: return str(Path(p).resolve().relative_to(ROOT))
    except Exception: return str(p)

def driver(tag, samples, target_ms=60, warmup_ms=30, seed=1595):
    outdir = B / ("run_" + tag)
    outdir.mkdir(parents=True, exist_ok=True)
    raw = outdir / "raw_samples.csv"
    ver = outdir / "verify.csv"
    log = outdir / "driver.log"
    cpu = int(os.environ.get("EX15_CPU", "9"))
    args = [str(B / "driver"), "--manifest", rel(MAN), "--format", "i420",
            "--cpu", str(cpu), "--modes", "public", "--ops", "encode,decode",
            "--hw-counters", "--samples", str(samples),
            "--target-ms", str(target_ms), "--warmup-ms", str(warmup_ms),
            "--seed", str(seed), "--out", rel(raw), "--verify-out", rel(ver)]
    only = None
    if "EX15_LABELS" in os.environ:
        only = set(x for x in os.environ["EX15_LABELS"].split(",") if x)
    for label, so in LABELS:
        if only is not None and label not in only:
            continue
        args += ["--plugin", rel(B / so) + ":" + label]
    probe = sp.run(["bash", "-lc", "pgrep -af 'perf_driver' | grep -v pgrep || true"], capture_output=True, text=True)
    info = {"tag": tag, "samples": samples, "target_ms": target_ms, "warmup_ms": warmup_ms,
            "seed": seed, "cpu": cpu, "start": time.strftime("%Y-%m-%dT%H:%M:%S%z"),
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

def analyze_verify(outdir, tag):
    rows = list(csv.DictReader((outdir / "verify.csv").open()))
    by = {}
    failures = []
    for r in rows:
        lab = r["label"]; item = r["item"]
        by.setdefault(lab, {})[item] = int(r["stream_bytes"])
        if r["own_public_ok"] != "1": failures.append((lab, item, r["own_public_ok"]))
    items = list(by["ex15"].keys())
    rep = {"tag": tag, "items": len(items), "failures": failures,
           "labels": {}, "comparisons": {}}
    for lab in by:
        rep["labels"][lab] = {"total_stream_bytes": sum(by[lab].values()),
                              "sha256_of_sizes": hashlib.sha256(
                                  ",".join(f"{it}:{by[lab][it]}" for it in sorted(by[lab])).encode()).hexdigest()}
    qoy = by["qoy_e2e"]; qnc = by["qn_combined"]
    for variant in ["ex15", "ex15_nosplit", "ex15_norow", "ex15_nolong", "ex15_plain"]:
        if variant not in by: continue
        agg = 0; wins = 0; ties = 0; worse = []
        for it in items:
            a = by[variant][it]; b = qoy[it]
            agg += a - b
            if a < b: wins += 1
            elif a == b: ties += 1
            else: worse.append({"item": it, "ex15": a, "qoy3": b, "delta": a - b})
        qn_agg = 0; qn_wins = 0; qn_worse = []
        for it in items:
            a = by[variant][it]; b = qnc[it]
            qn_agg += a - b
            if a < b: qn_wins += 1
            elif a > b: qn_worse.append({"item": it, "ex15": a, "qn_combined": b, "delta": a - b})
        rep["comparisons"][variant] = {
            "vs_qoy3_total_delta": agg, "vs_qoy3_strict_smaller": wins, "vs_qoy3_ties": ties,
            "vs_qoy3_not_smaller": worse,
            "vs_qn_combined_total_delta": qn_agg, "vs_qn_combined_strict_smaller": qn_wins,
            "vs_qn_combined_larger_count": len(qn_worse),
            "vs_qn_combined_larger_top": sorted(qn_worse, key=lambda d: -d["delta"])[:5],
        }
    rep["per_item"] = {it: {lab: by[lab][it] for lab in by} for it in items}
    out = RES / ("verify_" + tag + ".json")
    RES.mkdir(exist_ok=True)
    out.write_text(json.dumps(rep, indent=1))
    print(json.dumps({k: rep[k] for k in ["tag", "items", "failures", "labels", "comparisons"]}, indent=1))
    print("wrote", rel(out))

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
    rep = {"tag": tag, "rows": len(rows), "labels": labels, "data": {}}
    for lab in labels:
        rep["data"][lab] = {}
        for op in ["encode", "decode"]:
            d = dict(data[(lab, op)])
            for ref in ["qoy_e2e", "qn_combined", "qn_pruned"]:
                if ref in labels and ref != lab:
                    rs = ratio_series(lab, ref, op)
                    d["ratio_vs_" + ref] = {
                        "median": st.median(rs), "min": min(rs), "max": max(rs),
                        "wins": sum(1 for v in rs if v > 1.0), "rounds": len(rs)}
            rep["data"][lab][op] = d
    out = RES / ("timing_" + tag + ".json")
    RES.mkdir(exist_ok=True)
    out.write_text(json.dumps(rep, indent=1))
    hdr = "label op | MB/s | instr/B | cycles/B | vs_QOY3 enc/dec ratio | vs_qn_combined ratio"
    print("SCREENING timing (non-final, short rounds):", tag)
    print("label                          op       MB/s   instr/B cyc/B  vs_qoy3  vs_qn_combined")
    for lab in labels:
        for op in ["encode", "decode"]:
            d = data[(lab, op)]
            rq = d.get("ratio_vs_qoy_e2e", {}).get("median", float("nan"))
            rc = d.get("ratio_vs_qn_combined", {}).get("median", float("nan"))
            print(f"{lab:30s} {op:7s} {d['mbps_median']:8.2f} {d['instr_per_B_median']:8.2f} {d['cycles_per_B_median']:6.2f}  {rq:7.3f}  {rc:7.3f}")
    print("wrote", rel(out))

def lock_free():
    if not LOCK.exists():
        return True
    r = sp.run(["bash", "-lc", f"flock -n '{LOCK}' -c true"], capture_output=True)
    return r.returncode == 0

def main():
    mode = sys.argv[1] if len(sys.argv) > 1 else "verify"
    tag = sys.argv[2] if len(sys.argv) > 2 else "screen"
    if mode in ("verify", "all"):
        outdir, info = driver("verify_" + tag, 0)
        analyze_verify(outdir, tag)
    if mode in ("time", "all"):
        samples = int(sys.argv[3]) if len(sys.argv) > 3 else 3
        target_ms = int(sys.argv[4]) if len(sys.argv) > 4 else 50
        warmup_ms = int(sys.argv[5]) if len(sys.argv) > 5 else 20
        if not lock_free():
            print("bench.lock held by another run; refusing timing")
            raise SystemExit(3)
        outdir, info = driver("time_" + tag, samples, target_ms=target_ms, warmup_ms=warmup_ms, seed=1595)
        print("run_info:", json.dumps(info))
        print(Path(outdir / "driver.log").read_text()[-200:])
        analyze_timing(outdir, tag)

if __name__ == "__main__":
    main()