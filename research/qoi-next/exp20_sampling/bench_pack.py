#!/usr/bin/env python3
"""exp20 optional path-B (2x2 packed I420) bytes and short timing vs QOY3 e2e. NOT final."""
import csv, json, statistics as st, subprocess as sp, sys, time
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
E = ROOT / "research/qoi-next/exp20_sampling"
B = ROOT / "bin/qoi-next-research/build-exp20-sampling"
P = ROOT / "research/qoi-next/perf14"
RES = E / "results"
CPU = 9
PLUGINS = [("exp20pack2x2", "plugins/exp20pack2x2.so"), ("qoy_e2e", "plugins/qoy_e2e.so")]
LABELS = [p[0] for p in PLUGINS]
MANIFESTS = ["i420_strat", "bear_i420", "new4_i420", "i420_full320"]

def rel(p):
    return str(Path(p).resolve().relative_to(ROOT))

def rows_of(path):
    return list(csv.DictReader(path.open()))

def run(tag, name, samples, target_ms, warmup_ms, seed):
    outdir = B / ("run_pack_" + tag) / name
    outdir.mkdir(parents=True, exist_ok=True)
    ver = outdir / "verify.csv"
    raw = outdir / "raw_samples.csv"
    log = outdir / "driver.log"
    args = [str(B / "perf_driver"), "--manifest", rel(P / "manifests" / (name + ".tsv")),
            "--format", "i420", "--cpu", str(CPU), "--modes", "public",
            "--ops", "encode,decode", "--samples", str(samples),
            "--target-ms", str(target_ms), "--warmup-ms", str(warmup_ms),
            "--seed", str(seed), "--out", rel(raw), "--verify-out", rel(ver)]
    if samples:
        args += ["--hw-counters"]
    for lab, so in PLUGINS:
        args += ["--plugin", rel(B / so) + ":" + lab]
    info = {"tag": tag, "manifest": name, "samples": samples,
            "loadavg_before": Path("/proc/loadavg").read_text().strip(),
            "start": time.strftime("%Y-%m-%dT%H:%M:%S%z")}
    t0 = time.time()
    with log.open("w") as f:
        r = sp.run(args, cwd=ROOT, stdout=f, stderr=f)
    info["elapsed_s"] = round(time.time() - t0, 2)
    info["loadavg_after"] = Path("/proc/loadavg").read_text().strip()
    if r.returncode != 0:
        print(log.read_text(errors="replace")[-2000:])
        raise SystemExit("driver failed")
    return ver, raw, info

def cmd_verify(names):
    RES.mkdir(parents=True, exist_ok=True)
    vdir = RES / "verify_pack"
    vdir.mkdir(exist_ok=True)
    for name in names:
        ver, raw, info = run("verify", name, 0, 80, 20, 0)
        rows = rows_of(ver)
        fails = [[r["label"], r["item"], r["own_public_ok"]] for r in rows if int(r["own_public_ok"]) != 1]
        by = {}
        for r in rows:
            if r["label"] not in LABELS:
                continue
            it = by.setdefault(r["item"], {"item": r["item"], "width": int(r["width"]),
                                                   "height": int(r["height"]), "raw_bytes": int(r["raw_bytes"]),
                                                   "pixels": int(r["width"]) * int(r["height"]), "bytes": {}})
            it["bytes"][r["label"]] = int(r["stream_bytes"])
        items = [by[k] for k in sorted(by)]
        rec = {"manifest": name, "items": items, "failures": fails, "run": info}
        (vdir / (name + ".json")).write_text(json.dumps(rec, indent=1))
        print("[verify-pack] %s items=%d failures=%d bytes=%s" %
              (name, len(items), len(fails), {lab: sum(i["bytes"][lab] for i in items) for lab in LABELS}), flush=True)
    summary = {"note": "path-B I420 2x2 packing; QOY3 e2e from this run; NOT final", "manifests": {}, "groups": {}}
    groups = {"i420": MANIFESTS}
    for gname, mnames in groups.items():
        its = []
        for name in mnames:
            p = vdir / (name + ".json")
            if p.exists():
                its += json.loads(p.read_text())["items"]
        if not its:
            continue
        px = sum(i["pixels"] for i in its)
        raw = sum(i["raw_bytes"] for i in its)
        rep = {"items": len(its), "pixels": px, "raw_bytes": raw, "labels": {}}
        for lab in LABELS:
            tot = sum(i["bytes"][lab] for i in its)
            rep["labels"][lab] = {"bytes": tot, "bpp": round(8.0 * tot / px, 4),
                                 "bytes_per_pixel": round(tot / px, 5)}
        qoy = rep["labels"]["qoy_e2e"]["bytes"]
        for lab in LABELS:
            d = rep["labels"][lab]
            d["vs_qoy_delta"] = d["bytes"] - qoy
            d["vs_qoy_pct"] = round(100.0 * d["vs_qoy_delta"] / qoy, 4) if qoy else None
        w = t = l = 0
        worse = []
        for i in its:
            a, b = i["bytes"].get("exp20pack2x2"), i["bytes"].get("qoy_e2e")
            if a is None or b is None:
                continue
            if a < b:
                w += 1
            elif a == b:
                t += 1
            else:
                l += 1
                worse.append({"item": i["item"], "mine": a, "base": b, "delta": a - b})
        rep["vs_qoy"] = {"wins": w, "ties": t, "losses": l, "worse": sorted(worse, key=lambda d: -d["delta"])}
        summary["groups"][gname] = rep
        print("[bytes-pack] %s items=%d raw=%d pack=%d(%.3f bpp, %+.2f%% vs QOY) wins=%d/%d/%d | qoy=%d(%.3f bpp)" %
              (gname, len(its), raw, rep["labels"]["exp20pack2x2"]["bytes"],
               rep["labels"]["exp20pack2x2"]["bpp"], rep["labels"]["exp20pack2x2"]["vs_qoy_pct"],
               w, t, l, qoy, rep["labels"]["qoy_e2e"]["bpp"]))
    for name in MANIFESTS:
        p = vdir / (name + ".json")
        if not p.exists():
            continue
        its = json.loads(p.read_text())["items"]
        px = sum(i["pixels"] for i in its)
        raw = sum(i["raw_bytes"] for i in its)
        rep = {"items": len(its), "pixels": px, "raw_bytes": raw, "labels": {}}
        for lab in LABELS:
            tot = sum(i["bytes"][lab] for i in its)
            rep["labels"][lab] = {"bytes": tot, "bpp": round(8.0 * tot / px, 4),
                                 "bytes_per_pixel": round(tot / px, 5)}
        qoy = rep["labels"]["qoy_e2e"]["bytes"]
        for lab in LABELS:
            d = rep["labels"][lab]
            d["vs_qoy_pct"] = round(100.0 * (d["bytes"] - qoy) / qoy, 4)
        summary["manifests"][name] = rep
    (RES / "bytes_pack_summary.json").write_text(json.dumps(summary, indent=1))
    with (RES / "bytes_pack_per_item.csv").open("w", newline="") as f:
        cols = ["manifest", "item", "width", "height", "raw_bytes", "pixels",
                "exp20pack2x2_bytes", "qoy_e2e_bytes"]
        w = csv.DictWriter(f, fieldnames=cols)
        w.writeheader()
        for name in MANIFESTS:
            p = vdir / (name + ".json")
            if not p.exists():
                continue
            for i in json.loads(p.read_text())["items"]:
                w.writerow({"manifest": name, "item": i["item"], "width": i["width"],
                            "height": i["height"], "raw_bytes": i["raw_bytes"], "pixels": i["pixels"],
                            "exp20pack2x2_bytes": i["bytes"].get("exp20pack2x2", ""),
                            "qoy_e2e_bytes": i["bytes"].get("qoy_e2e", "")})

def cmd_time(names):
    RES.mkdir(parents=True, exist_ok=True)
    rep = {"note": "SHORT SCREENING (NOT final): CPU%d, public API, 3x80ms, 20ms warmup, seed 1607" % CPU,
           "cpu": CPU, "samples": 3, "target_ms": 80, "warmup_ms": 20, "seed": 1607, "manifests": {}}
    rows_out = []
    for name in names:
        ver, raw, info = run("time", name, 3, 80, 20, 1607)
        rows = rows_of(raw)
        data = {}
        for lab in LABELS:
            data[lab] = {}
            for op in ["encode", "decode"]:
                rr = [r for r in rows if r["label"] == lab and r["op"] == op and r["mode"] == "public"]
                rr.sort(key=lambda r: int(r["round"]))
                if not rr:
                    continue
                data[lab][op] = {"rounds": len(rr),
                                 "mbps_median": st.median(float(r["mbps"]) for r in rr),
                                 "mbps_rounds": [float(r["mbps"]) for r in rr],
                                 "instr_per_B_median": st.median(int(r["instructions"]) / int(r["total_bytes"]) for r in rr),
                                 "cycles_per_B_median": st.median(int(r["cycles"]) / int(r["total_bytes"]) for r in rr),
                                 "hw_ok": all(int(r["hw_ok"]) == 1 for r in rr)}
        print("[time-pack] %s loadavg %s -> %s" % (name, info["loadavg_before"], info["loadavg_after"]))
        for lab in LABELS:
            for op in ["encode", "decode"]:
                if lab not in data or op not in data[lab]:
                    continue
                d = data[lab][op]
                if lab != "qoy_e2e" and "qoy_e2e" in data and op in data["qoy_e2e"]:
                    a = d["mbps_rounds"]
                    b = data["qoy_e2e"][op]["mbps_rounds"]
                    n = min(len(a), len(b))
                    d["ratio_vs_qoy_paired"] = st.median(a[i] / b[i] for i in range(n))
                print("   %-13s %-6s MB/s=%8.2f instr/B=%7.2f hw_ok=%s vs_qoy=%s" %
                      (lab, op, d["mbps_median"], d["instr_per_B_median"], d["hw_ok"],
                       ("%.3f" % d["ratio_vs_qoy_paired"]) if "ratio_vs_qoy_paired" in d else "-"))
                rows_out.append({"manifest": name, "label": lab, "op": op, "rounds": d["rounds"],
                                 "mbps_median": round(d["mbps_median"], 4),
                                 "instr_per_B_median": round(d["instr_per_B_median"], 4),
                                 "cycles_per_B_median": round(d["cycles_per_B_median"], 4),
                                 "hw_ok": int(d["hw_ok"]),
                                 "paired_mbps_vs_qoy": round(d["ratio_vs_qoy_paired"], 5) if "ratio_vs_qoy_paired" in d else ""})
        rep["manifests"][name] = {"labels": data}
    (RES / "timing_pack.json").write_text(json.dumps(rep, indent=1))
    with (RES / "timing_pack.csv").open("w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=list(rows_out[0].keys()))
        w.writeheader()
        w.writerows(rows_out)

def main():
    mode = sys.argv[1] if len(sys.argv) > 1 else "all"
    if mode in ("verify", "all"):
        cmd_verify(sys.argv[2:] if len(sys.argv) > 2 else MANIFESTS)
    if mode in ("time", "all"):
        cmd_time(["i420_strat"])
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
