#!/usr/bin/env python3
"""exp20_sampling: verify bytes and short-screen timing vs QOY3/QOY4 (e2e). NOT final."""
import csv, hashlib, json, platform, statistics as st, subprocess as sp, sys, time
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
E = ROOT / "research/qoi-next/exp20_sampling"
B = ROOT / "bin/qoi-next-research/build-exp20-sampling"
P = ROOT / "research/qoi-next/perf14"
RES = E / "results"
CPU = 9
SEED = 1607
PLUGINS = [("exp20qoi444", "plugins/exp20qoi444.so"),
           ("exp19yuv", "plugins/exp19yuv.so"),
           ("qoy_e2e", "plugins/qoy_e2e.so")]
LABELS = [p[0] for p in PLUGINS]
ALL_MANIFESTS = [("i420_strat", "i420"), ("bear_i420", "i420"),
                 ("new4_i420", "i420"), ("i420_full320", "i420"),
                 ("yuva_strat", "yuva")]
TIME_MANIFESTS = ["i420_strat", "bear_i420", "yuva_strat"]
GROUPS = {"i420": ["i420_strat", "bear_i420", "new4_i420", "i420_full320"],
          "yuva": ["yuva_strat"]}


def rel(p):
    return str(Path(p).resolve().relative_to(ROOT))


def sh(cmd):
    try:
        return sp.run(cmd, cwd=ROOT, capture_output=True, text=True, timeout=15).stdout.strip()
    except Exception as exc:
        return "err: %s" % exc


def manifest_rows(name):
    with (P / "manifests" / (name + ".tsv")).open() as f:
        return list(csv.DictReader(f, delimiter="\t"))


def driver(tag, name, fmt, samples, target_ms, warmup_ms, seed):
    outdir = B / ("run_" + tag) / name
    outdir.mkdir(parents=True, exist_ok=True)
    ver = outdir / "verify.csv"
    raw = outdir / "raw_samples.csv"
    log = outdir / "driver.log"
    args = [str(B / "perf_driver"), "--manifest", rel(P / "manifests" / (name + ".tsv")),
            "--format", fmt, "--cpu", str(CPU), "--modes", "public",
            "--ops", "encode,decode", "--samples", str(samples),
            "--target-ms", str(target_ms), "--warmup-ms", str(warmup_ms),
            "--seed", str(seed), "--out", rel(raw), "--verify-out", rel(ver)]
    if samples:
        args += ["--hw-counters"]
    for lab, so in PLUGINS:
        args += ["--plugin", rel(B / so) + ":" + lab]
    info = {"tag": tag, "manifest": name, "fmt": fmt, "samples": samples,
            "target_ms": target_ms, "warmup_ms": warmup_ms, "seed": seed,
            "cpu": CPU, "loadavg_before": Path("/proc/loadavg").read_text().strip(),
            "start": time.strftime("%Y-%m-%dT%H:%M:%S%z")}
    t0 = time.time()
    with log.open("w") as f:
        r = sp.run(args, cwd=ROOT, stdout=f, stderr=f)
    info["elapsed_s"] = round(time.time() - t0, 2)
    info["loadavg_after"] = Path("/proc/loadavg").read_text().strip()
    if r.returncode != 0:
        print(log.read_text(errors="replace")[-2000:])
        raise SystemExit("driver failed: %s %s" % (tag, name))
    info["returncode"] = r.returncode
    return ver, raw, info


def cmd_verify(names):
    RES.mkdir(parents=True, exist_ok=True)
    vdir = RES / "verify"
    vdir.mkdir(exist_ok=True)
    for name in names:
        fmt = dict(ALL_MANIFESTS)[name]
        ver, raw, info = driver("verify", name, fmt, 0, 80, 20, 0)
        rows = list(csv.DictReader(ver.open()))
        meta = {r["id"]: r for r in manifest_rows(name)}
        items = []
        failures = []
        for r in rows:
            if r["label"] not in LABELS:
                continue
            if int(r["own_public_ok"]) != 1:
                failures.append([r["label"], r["item"], r["own_public_ok"]])
        by_item = {}
        for r in rows:
            if r["label"] not in LABELS:
                continue
            it = by_item.setdefault(r["item"], {"item": r["item"], "category": meta.get(r["item"], {}).get("category", ""),
                                                     "width": int(r["width"]), "height": int(r["height"]),
                                                     "raw_bytes": int(r["raw_bytes"]),
                                                     "pixels": int(r["width"]) * int(r["height"]), "bytes": {}})
            it["bytes"][r["label"]] = int(r["stream_bytes"])
        for iid in sorted(meta.keys()):
            if iid not in by_item:
                failures.append(["missing_item", iid])
            else:
                items.append(by_item[iid])
        rec = {"manifest": name, "fmt": fmt, "items": items, "failures": failures, "run": info}
        (vdir / (name + ".json")).write_text(json.dumps(rec, indent=1))
        tot = {lab: sum(it["bytes"].get(lab, 0) for it in items) for lab in LABELS}
        print("[verify] %-12s items=%d failures=%d " % (name, len(items), len(failures)) +
              " ".join("%s=%d" % (lab, tot[lab]) for lab in LABELS), flush=True)
    cmd_summary()


def winloss(items, mine, base):
    w = t = l = 0
    worse = []
    for it in items:
        a = it["bytes"].get(mine)
        b = it["bytes"].get(base)
        if a is None or b is None:
            continue
        if a < b:
            w += 1
        elif a == b:
            t += 1
        else:
            l += 1
            worse.append({"item": it["item"], "category": it["category"], "mine": a, "base": b,
                          "delta": a - b, "pct": round(100.0 * (a - b) / b, 3)})
    return {"wins": w, "ties": t, "losses": l, "worse": sorted(worse, key=lambda d: -d["delta"])}


def summarize_items(items):
    pixels = sum(it["pixels"] for it in items)
    raw = sum(it["raw_bytes"] for it in items)
    rep = {"items": len(items), "pixels": pixels, "raw_bytes": raw, "labels": {}}
    for lab in LABELS:
        tot = sum(it["bytes"].get(lab, 0) for it in items)
        rep["labels"][lab] = {"bytes": tot, "bpp": round(8.0 * tot / pixels, 4) if pixels else None,
                             "bytes_per_pixel": round(tot / pixels, 5) if pixels else None}
    qoy = rep["labels"]["qoy_e2e"]["bytes"]
    for lab in LABELS:
        d = rep["labels"][lab]
        d["vs_qoy_delta"] = d["bytes"] - qoy
        d["vs_qoy_pct"] = round(100.0 * d["vs_qoy_delta"] / qoy, 4) if qoy else None
    rep["vs_qoy"] = {lab: winloss(items, lab, "qoy_e2e") for lab in LABELS if lab != "qoy_e2e"}
    rep["exp20_vs_exp19"] = winloss(items, "exp20qoi444", "exp19yuv")
    return rep


def cmd_summary():
    vdir = RES / "verify"
    present = {}
    for name, _fmt in ALL_MANIFESTS:
        p = vdir / (name + ".json")
        if p.exists():
            present[name] = json.loads(p.read_text())
    summary = {"note": "exp20 path-A adapter; QOY3/QOY4 e2e bytes from this run; NOT final",
               "manifests": {}, "groups": {}, "failures": []}
    all_rows = []
    for name in [n for n, _ in ALL_MANIFESTS if n in present]:
        rec = present[name]
        summary["manifests"][name] = summarize_items(rec["items"])
        summary["failures"] += [[name] + f for f in rec["failures"]]
        for it in rec["items"]:
            row = {"manifest": name, "item": it["item"], "category": it["category"],
                   "width": it["width"], "height": it["height"], "raw_bytes": it["raw_bytes"],
                   "pixels": it["pixels"]}
            for lab in LABELS:
                row[lab + "_bytes"] = it["bytes"].get(lab, "")
            row["exp20_vs_qoy_delta"] = it["bytes"].get("exp20qoi444", 0) - it["bytes"].get("qoy_e2e", 0)
            all_rows.append(row)
    for gname, names in GROUPS.items():
        its = [it for n in names if n in present for it in present[n]["items"]]
        if its:
            summary["groups"][gname] = summarize_items(its)
    (RES / "bytes_summary.json").write_text(json.dumps(summary, indent=1))
    if all_rows:
        cols = ["manifest", "item", "category", "width", "height", "raw_bytes", "pixels"] + \
               [lab + "_bytes" for lab in LABELS] + ["exp20_vs_qoy_delta"]
        with (RES / "bytes_per_item.csv").open("w", newline="") as f:
            w = csv.DictWriter(f, fieldnames=cols)
            w.writeheader()
            w.writerows(all_rows)
    for sec in ["manifests", "groups"]:
        for name, rep in summary[sec].items():
            d20 = rep["labels"]["exp20qoi444"]
            d19 = rep["labels"]["exp19yuv"]
            dq = rep["labels"]["qoy_e2e"]
            vl = rep["vs_qoy"]["exp20qoi444"]
            v19 = rep["vs_qoy"]["exp19yuv"]
            print("[bytes] %-13s items=%-3d raw=%d exp20=%d(%.3f bpp, %+.2f%% vs QOY) wins=%d/%d/%d | exp19=%d(%+.2f%%) wins=%d/%d/%d | qoy=%d(%.3f bpp)" %
                  (name, rep["items"], rep["raw_bytes"], d20["bytes"], d20["bpp"], d20["vs_qoy_pct"],
                   vl["wins"], vl["ties"], vl["losses"], d19["bytes"], d19["vs_qoy_pct"],
                   v19["wins"], v19["ties"], v19["losses"], dq["bytes"], dq["bpp"]))


def cmd_time(names):
    RES.mkdir(parents=True, exist_ok=True)
    rep = {"note": "SHORT SCREENING (NOT final): CPU%d, public API, 3x80ms, 20ms warmup, seed %d" % (CPU, SEED),
           "cpu": CPU, "samples": 3, "target_ms": 80, "warmup_ms": 20, "seed": SEED, "manifests": {}}
    rows_out = []
    infos = []
    for name in names:
        fmt = dict(ALL_MANIFESTS)[name]
        ver, raw, info = driver("time", name, fmt, 3, 80, 20, SEED)
        infos.append(info)
        rows = list(csv.DictReader(raw.open()))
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
                                 "hw_ok": all(int(r["hw_ok"]) == 1 for r in rr),
                                 "cpus": sorted(set(int(r["cpu"]) for r in rr))}
        for lab in LABELS:
            for op in ["encode", "decode"]:
                if lab not in data or op not in data[lab]:
                    continue
                d = data[lab][op]
                for ref, key in [("qoy_e2e", "ratio_vs_qoy_paired"), ("exp19yuv", "ratio_vs_exp19_paired")]:
                    if ref == lab or ref not in data or op not in data[ref]:
                        continue
                    a = d["mbps_rounds"]
                    b = data[ref][op]["mbps_rounds"]
                    n = min(len(a), len(b))
                    if n:
                        d[key] = st.median(a[i] / b[i] for i in range(n))
                d["instr_ratio_vs_qoy"] = (d["instr_per_B_median"] / data["qoy_e2e"][op]["instr_per_B_median"]
                                            if "qoy_e2e" in data and op in data["qoy_e2e"] else None)
        mrep = {"labels": {}}
        print("[time] %s (CPU%d, 3x80ms, NON-FINAL) loadavg %s -> %s" %
              (name, CPU, info["loadavg_before"], info["loadavg_after"]))
        for lab in LABELS:
            mrep["labels"][lab] = {}
            for op in ["encode", "decode"]:
                if lab not in data or op not in data[lab]:
                    continue
                d = data[lab][op]
                mrep["labels"][lab][op] = {k: v for k, v in d.items() if k != "mbps_rounds"}
                rq = d.get("ratio_vs_qoy_paired")
                r19 = d.get("ratio_vs_exp19_paired")
                print("   %-11s %-6s MB/s=%8.2f instr/B=%7.2f cyc/B=%6.2f hw_ok=%s vs_qoy=%s vs_exp19=%s" %
                      (lab, op, d["mbps_median"], d["instr_per_B_median"], d["cycles_per_B_median"],
                       d["hw_ok"], ("%.3f" % rq) if rq is not None else "-",
                       ("%.3f" % r19) if r19 is not None else "-"))
                rows_out.append({"manifest": name, "label": lab, "op": op, "rounds": d["rounds"],
                                 "mbps_median": round(d["mbps_median"], 4),
                                 "instr_per_B_median": round(d["instr_per_B_median"], 4),
                                 "cycles_per_B_median": round(d["cycles_per_B_median"], 4),
                                 "hw_ok": int(d["hw_ok"]), "cpus": "|".join(str(c) for c in d["cpus"]),
                                 "paired_mbps_vs_qoy": round(rq, 5) if rq is not None else "",
                                 "paired_mbps_vs_exp19": round(r19, 5) if r19 is not None else "",
                                 "instr_ratio_vs_qoy": round(d.get("instr_ratio_vs_qoy") or 0.0, 5)})
        rep["manifests"][name] = mrep
    (RES / "timing.json").write_text(json.dumps(rep, indent=1))
    with (RES / "timing.csv").open("w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=list(rows_out[0].keys()))
        w.writeheader()
        w.writerows(rows_out)
    (RES / "time_runs.json").write_text(json.dumps(infos, indent=1))
    env = {"time": time.strftime("%Y-%m-%dT%H:%M:%S%z"), "uname": platform.platform(),
           "gcc": sh(["gcc", "--version"]).splitlines()[:1],
           "cpu_model": sh(["bash", "-lc", "lscpu | grep -m1 'Model name' | sed 's/.*: *//'"]),
           "nproc": sh(["nproc"]), "loadavg_before": Path("/proc/loadavg").read_text().strip(),
           "loadavg_after": Path("/proc/loadavg").read_text().strip(),
           "header_sha256": hashlib.sha256((E / "qoi_plus_yuv.h").read_bytes()).hexdigest(),
           "iface_sha256": hashlib.sha256((E / "qoi_420_iface.h").read_bytes()).hexdigest(),
           "plugin_sha256": hashlib.sha256((E / "exp20_plugin.c").read_bytes()).hexdigest()}
    (RES / "environment.json").write_text(json.dumps(env, indent=1))


def main():
    mode = sys.argv[1] if len(sys.argv) > 1 else "all"
    if not (B / "perf_driver").exists():
        print("missing driver; run bash research/qoi-next/exp20_sampling/build.sh first")
        return 2
    if mode in ("verify", "all"):
        names = sys.argv[2:] if len(sys.argv) > 2 else [n for n, _ in ALL_MANIFESTS]
        cmd_verify(names)
    if mode == "summary":
        cmd_summary()
    if mode in ("time", "all"):
        cmd_time(sys.argv[2:] if len(sys.argv) > 2 else TIME_MANIFESTS)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())