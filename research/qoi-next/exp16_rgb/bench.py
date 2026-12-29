#!/usr/bin/env python3
"""EX16 RGB/RGBA experiment driver: verify bytes vs QOI + short screening timing (NOT final).
Run from worktree root under WSL: python3 -B research/qoi-next/exp16_rgb/bench.py verify|time ...
"""
import sys, csv, json, subprocess as sp, statistics as st, time, hashlib, os
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
B = ROOT / "bin/qoi-next-research/build-exp16-rgb"
P = ROOT / "research/qoi-next/perf14"
E = ROOT / "research/qoi-next/exp16_rgb"
RES = E / "results"
LOCK = ROOT / "bin/qoi-next-research/build-bench-rounds/bench.lock"

LABELS = [
    ("ex16rgb", "ex16rgb.so"),
    ("ex16rgb_notrans", "ex16rgb_notrans.so"),
    ("ex16rgb_nopal", "ex16rgb_nopal.so"),
    ("ex16rgb_b2", "ex16rgb_b2.so"),
    ("ex16rgb_b2_g0", "ex16rgb_b2_g0.so"),
    ("ex16rgb_b2_notrans", "ex16rgb_b2_notrans.so"),
    ("ex16rgb_b2r", "ex16rgb_b2r.so"),
    ("ex16rgb_b2r_g0", "ex16rgb_b2r_g0.so"),
    ("ex16rgb_b2r_mask_g0", "ex16rgb_b2r_mask_g0.so"),
    ("ex16rgb_b2r_notrans", "ex16rgb_b2r_notrans.so"),
    ("ex16rgb_b2r_nopal", "ex16rgb_b2r_nopal.so"),
    ("ex16rgb_b2r_b", "ex16rgb_b2r_b.so"),
    ("ex16rgb_b2r_c", "ex16rgb_b2r_c.so"),
    ("ex16rgb_final", "ex16rgb_final.so"),
    ("ex16rgb_final_noup", "ex16rgb_final_noup.so"),
    ("qoi_c", "qoi_c.so"),
]
MANIFESTS = [
    ("rgb_full59", "rgb24", "rgb"),
    ("rgba_full148", "rgba32", "rgba"),
    ("bear_rgba", "rgba32", "rgba"),
    ("new4_rgba", "rgba32", "rgba"),
    ("rgb_strat", "rgb24", "rgb"),
    ("rgba_strat", "rgba32", "rgba"),
]

def rel(p):
    try: return str(Path(p).resolve().relative_to(ROOT))
    except Exception: return str(p)

def selected_labels():
    only = None
    if "EX16_LABELS" in os.environ:
        only = set(x for x in os.environ["EX16_LABELS"].split(",") if x)
    out = []
    for lab, so in LABELS:
        if not (B / so).exists(): continue
        if only is not None and lab not in only: continue
        out.append((lab, so))
    return out

def run_driver(tag, manifest, fmt, samples, target_ms=100, warmup_ms=20, seed=1691, cpu=11):
    outdir = B / ("run_" + tag)
    outdir.mkdir(parents=True, exist_ok=True)
    raw = outdir / ("raw_" + manifest + ".csv")
    ver = outdir / ("verify_" + manifest + ".csv")
    log = outdir / ("driver_" + manifest + ".log")
    args = [str(B / "driver"), "--manifest", rel(P / "manifests" / (manifest + ".tsv")), "--format", fmt,
            "--cpu", str(cpu), "--modes", "public", "--ops", "encode,decode",
            "--hw-counters", "--samples", str(samples), "--target-ms", str(target_ms),
            "--warmup-ms", str(warmup_ms), "--seed", str(seed), "--out", rel(raw), "--verify-out", rel(ver)]
    for lab, so in selected_labels():
        args += ["--plugin", rel(B / so) + ":" + lab]
    info = {"tag": tag, "manifest": manifest, "samples": samples, "target_ms": target_ms, "warmup_ms": warmup_ms,
            "seed": seed, "cpu": cpu, "start": time.strftime("%Y-%m-%dT%H:%M:%S%z"),
            "loadavg_before": Path("/proc/loadavg").read_text().strip(),
            "other_perf_driver": sp.run(["bash", "-lc", "pgrep -af 'build-exp16-rgb/driver' | grep -v pgrep || true"], capture_output=True, text=True).stdout.strip()}
    t0 = time.time()
    with log.open("w") as f:
        sp.run(args, cwd=ROOT, check=True, stdout=f, stderr=f)
    info["elapsed_s"] = round(time.time() - t0, 2)
    info["loadavg_after"] = Path("/proc/loadavg").read_text().strip()
    return ver, raw, info

def manifest_meta(name):
    rows = []
    with (P / "manifests" / (name + ".tsv")).open() as f:
        for r in csv.DictReader(f, delimiter="\t"):
            rows.append(r)
    return rows

def analyze_verify(tag):
    rep = {"tag": tag, "manifests": {}}
    for name, layout, fmt in MANIFESTS:
        ver = B / ("run_verify_" + tag) / ("verify_" + name + ".csv")
        if not ver.exists(): continue
        rows = list(csv.DictReader(ver.open()))
        meta = {r["id"]: r for r in manifest_meta(name)}
        by = {}
        fails = []
        for r in rows:
            by.setdefault(r["label"], {})[r["item"]] = int(r["stream_bytes"])
            if r["own_public_ok"] != "1": fails.append((r["label"], r["item"]))
        qoi = by.get("qoi_c", {})
        items = sorted(qoi.keys())
        mrep = {"items": len(items), "raw_bytes": sum(int(meta[i]["raw_bytes"]) for i in items),
                "failures": fails, "labels": {}}
        for lab, vals in by.items():
            tot = sum(vals.values()); qtot = sum(qoi.values())
            worse = []; ties = 0; wins = 0; cat = {}
            for it in items:
                a = vals[it]; b = qoi[it]
                c = meta[it].get("category", "") or meta[it].get("layout", "")
                cc = cat.setdefault(c, {"items": 0, "wins": 0, "ties": 0, "worse": 0, "delta": 0, "a": 0, "b": 0})
                cc["items"] += 1; cc["a"] += a; cc["b"] += b; cc["delta"] += a - b
                if a < b: wins += 1; cc["wins"] += 1
                elif a == b: ties += 1; cc["ties"] += 1
                else:
                    cc["worse"] += 1
                    worse.append({"item": it, "category": c, "bytes": a, "qoi": b, "delta": a - b,
                                  "ratio": round(a / b, 4) if b else None, "w": int(meta[it]["width"]), "h": int(meta[it]["height"])})
            worse.sort(key=lambda d: -d["delta"])
            mrep["labels"][lab] = {"total": tot, "vs_qoi_delta": tot - qtot,
                                   "vs_qoi_pct": round(100.0 * (tot - qtot) / qtot, 3) if qtot else None,
                                   "wins": wins, "ties": ties, "worse_count": len(worse),
                                   "worse": worse, "categories": cat,
                                   "sha256_sizes": hashlib.sha256(",".join(f"{it}:{vals[it]}" for it in items).encode()).hexdigest()}
        rep["manifests"][name] = mrep
    out = RES / ("bytes_" + tag + ".json")
    RES.mkdir(exist_ok=True)
    out.write_text(json.dumps(rep, indent=1))
    print("BYTE SUMMARY (" + tag + ")")
    for name, m in rep["manifests"].items():
        print(f"== {name}: items={m['items']} raw={m['raw_bytes']} failures={len(m['failures'])}")
        for lab, d in m["labels"].items():
            print(f"   {lab:18s} total={d['total']:>10d} vs_qoi={d['vs_qoi_delta']:+9d} ({d['vs_qoi_pct']:+.2f}%) wins={d['wins']}/{m['items']} ties={d['ties']} worse={d['worse_count']}")
            if lab in ("ex16rgb", "ex16rgb_b2") and d["worse"]:
                for w in d["worse"][:6]: print(f"       worse {w['item']} ({w['category']} {w['w']}x{w['h']}): {w['bytes']} vs qoi {w['qoi']} (+{w['delta']})")
    print("wrote", rel(out))

def cmd_verify(tag):
    outdir = B / ("run_verify_" + tag)
    outdir.mkdir(parents=True, exist_ok=True)
    infos = []
    for name, layout, fmt in MANIFESTS:
        ver, raw, info = run_driver("verify_" + tag, name, fmt, 0)
        infos.append(info)
        print("verified", name, "elapsed", info["elapsed_s"])
    (outdir / "run_info.json").write_text(json.dumps(infos, indent=1))
    analyze_verify(tag)

def analyze_timing(tag):
    rep = {"tag": tag, "manifests": {}}
    for name, layout, fmt in MANIFESTS:
        raw = B / ("run_time_" + tag) / ("raw_" + name + ".csv")
        if not raw.exists(): continue
        rows = list(csv.DictReader(raw.open()))
        labels = []
        for r in rows:
            if r["label"] not in labels: labels.append(r["label"])
        data = {}
        for lab in labels:
            for op in ["encode", "decode"]:
                rr = [r for r in rows if r["label"] == lab and r["op"] == op and r["mode"] == "public"]
                rr.sort(key=lambda r: int(r["round"]))
                if not rr: continue
                data[(lab, op)] = {
                    "rounds": len(rr),
                    "mbps_median": st.median(float(r["mbps"]) for r in rr),
                    "instr_per_B_median": st.median(int(r["instructions"]) / int(r["total_bytes"]) for r in rr),
                    "cycles_per_B_median": st.median(int(r["cycles"]) / int(r["total_bytes"]) for r in rr),
                    "all_hw_ok": all(int(r["hw_ok"]) == 1 for r in rr),
                    "cpus": sorted(set(r["cpu"] for r in rr)),
                    "mbps_rounds": [float(r["mbps"]) for r in rr],
                    "instr_rounds": [int(r["instructions"]) / int(r["total_bytes"]) for r in rr],
                }
        for lab in labels:
            for op in ["encode", "decode"]:
                if (lab, op) not in data or ("qoi_c", op) not in data: continue
                if lab == "qoi_c": continue
                a = data[(lab, op)]["mbps_rounds"]; b = data[("qoi_c", op)]["mbps_rounds"]
                n = min(len(a), len(b))
                rs = [a[i] / b[i] for i in range(n)]
                data[(lab, op)]["ratio_vs_qoi_mbps_median_paired"] = st.median(rs) if rs else None
        mrep = {"rows": len(rows), "labels": {}}
        for lab in labels:
            mrep["labels"][lab] = {op: {k: v for k, v in data[(lab, op)].items() if k not in ("mbps_rounds", "instr_rounds")}
                                   for op in ["encode", "decode"] if (lab, op) in data}
        rep["manifests"][name] = mrep
        print(f"== timing {name} rows={len(rows)}")
        for lab in labels:
            for op in ["encode", "decode"]:
                if (lab, op) not in data: continue
                d = data[(lab, op)]
                ratio = d.get("ratio_vs_qoi_mbps_median_paired")
                rs = "" if ratio is None else f"  R_mbps={ratio:.3f}"
                print(f"   {lab:18s} {op:6s} MB/s={d['mbps_median']:8.2f} instr/B={d['instr_per_B_median']:7.2f} cyc/B={d['cycles_per_B_median']:6.2f} hw_ok={d['all_hw_ok']}{rs}")
    out = RES / ("timing_" + tag + ".json")
    RES.mkdir(exist_ok=True)
    out.write_text(json.dumps(rep, indent=1))
    print("wrote", rel(out))

def cmd_time(tag, samples, target_ms, warmup_ms, which):
    names = ["rgb_strat", "rgba_strat"] if which == "strat" else [w for w in which.split(",")]
    if not lock_free():
        print("bench.lock held; refusing timing"); raise SystemExit(3)
    outdir = B / ("run_time_" + tag)
    outdir.mkdir(parents=True, exist_ok=True)
    cpu = int(os.environ.get("EX16_CPU", "11"))
    infos = []
    for name, layout, fmt in MANIFESTS:
        if name not in names: continue
        ver, raw, info = run_driver("time_" + tag, name, fmt, samples, target_ms, warmup_ms, seed=1691, cpu=cpu)
        infos.append(info)
        print("timed", name, "elapsed", info["elapsed_s"], "loadavg", info["loadavg_before"], "->", info["loadavg_after"])
    (outdir / "run_info.json").write_text(json.dumps(infos, indent=1))
    analyze_timing(tag)

def lock_free():
    if not LOCK.exists(): return True
    r = sp.run(["bash", "-lc", f"flock -n '{LOCK}' -c true"], capture_output=True)
    return r.returncode == 0

def main():
    mode = sys.argv[1] if len(sys.argv) > 1 else "verify"
    tag = sys.argv[2] if len(sys.argv) > 2 else "b1"
    if mode == "verify":
        cmd_verify(tag)
    elif mode == "time":
        samples = int(sys.argv[3]) if len(sys.argv) > 3 else 3
        target_ms = int(sys.argv[4]) if len(sys.argv) > 4 else 100
        warmup_ms = int(sys.argv[5]) if len(sys.argv) > 5 else 20
        which = sys.argv[6] if len(sys.argv) > 6 else "strat"
        cmd_time(tag, samples, target_ms, warmup_ms, which)
    elif mode == "analyze":
        analyze_verify(tag)
    else:
        print("usage: bench.py verify|time|analyze [tag] [samples target_ms warmup_ms which]"); raise SystemExit(2)

if __name__ == "__main__":
    main()
