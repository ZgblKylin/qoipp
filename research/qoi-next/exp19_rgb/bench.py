#!/usr/bin/env python3
"""QOI-Plus (exp19 RGB) byte verification and short-screen timing (NOT final).
Run from the worktree root under WSL: python3 -B research/qoi-next/exp19_rgb/bench.py [verify|time|all|ablation].
Outputs go to research/qoi-next/exp19_rgb/results/ and ignored build-exp19-rgb/."""
import csv, hashlib, json, platform, statistics as st, subprocess as sp, sys, time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
E = ROOT / "research/qoi-next/exp19_rgb"
E18 = ROOT / "research/qoi-next/exp18_rgb"
B = ROOT / "bin/qoi-next-research/build-exp19-rgb"
P = ROOT / "research/qoi-next/perf14"
RES = E / "results"
CPU = 11
SEED_TIME = 1607
MANIFESTS = [
    ("rgb_full59", "rgb24", "rgb"),
    ("rgb_strat", "rgb24", "rgb"),
    ("rgba_full148", "rgba32", "rgba"),
    ("rgba_strat", "rgba32", "rgba"),
    ("bear_rgba", "rgba32", "rgba"),
    ("new4_rgba", "rgba32", "rgba"),
]
TIMING_MANIFESTS = ["rgb_strat", "rgba_strat"]
PLUGINS = [("qoi_c", "qoi_c.so"), ("qoi_plus18", "qoi_plus18.so"),
           ("qoi_plus", "qoi_plus.so"), ("qoi_plus_diffg", "qoi_plus_diffg.so")]


def rel(p):
    return str(Path(p).resolve().relative_to(ROOT))


def sh(cmd):
    try:
        return sp.run(cmd, cwd=ROOT, capture_output=True, text=True, timeout=20).stdout.strip()
    except Exception as exc:
        return "err: %s" % exc


def other_drivers():
    return sh(["bash", "-lc", "pgrep -af 'build-exp(18|19)-rgb/driver' | grep -v pgrep || true"])


def env_info():
    return {
        "time": time.strftime("%Y-%m-%dT%H:%M:%S%z"),
        "uname": platform.platform(),
        "gcc": sh(["gcc", "--version"]).splitlines()[0:1],
        "cpu_model": sh(["bash", "-lc", "lscpu | grep -m1 'Model name' | sed 's/.*: *//'"]),
        "nproc": sh(["nproc"]),
        "loadavg_before": Path("/proc/loadavg").read_text().strip(),
        "other_driver": other_drivers(),
        "header_sha256": hashlib.sha256((E / "qoi_plus.h").read_bytes()).hexdigest(),
        "exp18_header_sha256": hashlib.sha256((E18 / "qoi_plus.h").read_bytes()).hexdigest(),
        "plugin_sha256": hashlib.sha256((E / "qoi_plus_plugin.c").read_bytes()).hexdigest(),
        "tests_sha256": hashlib.sha256((E / "tests/tests_qoi_plus.c").read_bytes()).hexdigest(),
    }


def run_driver(stage, name, fmt, plugins, samples, target_ms, warmup_ms, seed, cross=None, cross_labels=None):
    outdir = B / ("run_" + stage)
    outdir.mkdir(parents=True, exist_ok=True)
    raw = outdir / ("raw_" + name + ".csv")
    ver = outdir / ("verify_" + name + ".csv")
    log = outdir / ("log_" + name + ".txt")
    modes = "public,prealloc" if samples == 0 else "public"
    args = [str(B / "driver"), "--manifest", rel(P / "manifests" / (name + ".tsv")),
            "--format", fmt, "--cpu", str(CPU), "--modes", modes, "--ops", "encode,decode",
            "--hw-counters", "--samples", str(samples), "--target-ms", str(target_ms),
            "--warmup-ms", str(warmup_ms), "--seed", str(seed),
            "--out", rel(raw), "--verify-out", rel(ver)]
    if cross:
        args += ["--cross-decoder", cross]
    if cross_labels:
        args += ["--cross-labels", cross_labels]
    for lab, so in plugins:
        args += ["--plugin", rel(B / so) + ":" + lab]
    info = {"stage": stage, "manifest": name, "samples": samples, "target_ms": target_ms,
            "warmup_ms": warmup_ms, "seed": seed, "cpu": CPU,
            "loadavg_before": Path("/proc/loadavg").read_text().strip(),
            "other_driver": other_drivers(),
            "start": time.strftime("%Y-%m-%dT%H:%M:%S%z")}
    t0 = time.time()
    with log.open("w") as f:
        sp.run(args, cwd=ROOT, check=True, stdout=f, stderr=f)
    info["elapsed_s"] = round(time.time() - t0, 2)
    info["loadavg_after"] = Path("/proc/loadavg").read_text().strip()
    return ver, raw, info


def manifest_rows(name):
    with (P / "manifests" / (name + ".tsv")).open() as f:
        return list(csv.DictReader(f, delimiter="\t"))


def cmd_verify():
    RES.mkdir(parents=True, exist_ok=True)
    infos = []
    all_rows = []
    summary = {"labels": [p[0] for p in PLUGINS], "manifests": {}, "totals": {}}
    for name, layout, fmt in MANIFESTS:
        ver, raw, info = run_driver("verify", name, fmt, PLUGINS, 0, 0, 0, 0,
                                    cross="qoi_plus18", cross_labels="qoi_plus")
        infos.append(info)
        rows = list(csv.DictReader(ver.open()))
        meta = {r["id"]: r for r in manifest_rows(name)}
        by = {}
        failures = []
        cross_failures = []
        for r in rows:
            by.setdefault(r["label"], {})[r["item"]] = int(r["stream_bytes"])
            if r["own_public_ok"] != "1" or r["own_prealloc_ok"] != "1":
                failures.append([r["label"], r["item"], r["own_public_ok"], r["own_prealloc_ok"]])
            if r["label"] == "qoi_plus" and r["cross_decode_ok"] != "1":
                cross_failures.append([r["label"], r["item"], r["cross_decode_ok"]])
        qoi = by.get("qoi_c", {})
        items = sorted(qoi.keys())
        mrep = {"items": len(items), "raw_bytes": sum(int(meta[i]["raw_bytes"]) for i in items),
                "failures": failures, "cross_failures": cross_failures, "labels": {}}
        for lab in [p[0] for p in PLUGINS]:
            vals = by.get(lab, {})
            if not vals:
                continue
            tot = sum(vals[i] for i in items)
            qtot = sum(qoi[i] for i in items)
            wins = sum(1 for i in items if vals[i] < qoi[i])
            ties = sum(1 for i in items if vals[i] == qoi[i])
            worse = sorted(
                [{"item": i, "category": meta[i].get("category", ""), "bytes": vals[i],
                  "qoi": qoi[i], "delta": vals[i] - qoi[i],
                  "ratio": round(vals[i] / qoi[i], 5) if qoi[i] else None,
                  "w": int(meta[i]["width"]), "h": int(meta[i]["height"])}
                 for i in items if vals[i] > qoi[i]], key=lambda d: -d["delta"])
            mrep["labels"][lab] = {"total": tot, "vs_qoi_delta": tot - qtot,
                                   "vs_qoi_pct": round(100.0 * (tot - qtot) / qtot, 4) if qtot else None,
                                   "wins": wins, "ties": ties, "worse_count": len(worse),
                                   "worse": worse,
                                   "sha256_sizes": hashlib.sha256(",".join("%s:%d" % (i, vals[i]) for i in items).encode()).hexdigest()}
        summary["manifests"][name] = mrep
        for i in items:
            row = {"manifest": name, "layout": layout, "id": i, "category": meta[i].get("category", ""),
                   "width": meta[i]["width"], "height": meta[i]["height"], "raw_bytes": meta[i]["raw_bytes"]}
            row["qoi_c"] = qoi[i]
            for lab in [p[0] for p in PLUGINS if p[0] != "qoi_c"]:
                row[lab] = by.get(lab, {}).get(i)
            base = row.get("qoi_plus")
            row["final_delta"] = (base - qoi[i]) if base is not None else None
            row["final_pct"] = round(100.0 * (base - qoi[i]) / qoi[i], 4) if base is not None and qoi[i] else None
            all_rows.append(row)
        print("[verify] %s items=%d raw=%d failures=%d cross_failures=%d" %
              (name, len(items), mrep["raw_bytes"], len(failures), len(cross_failures)))
        for lab, d in mrep["labels"].items():
            print("   %-15s total=%10d vs_qoi=%+9d (%+.3f%%) wins=%d/%d ties=%d worse=%d" %
                  (lab, d["total"], d["vs_qoi_delta"], d["vs_qoi_pct"], d["wins"], len(items), d["ties"], d["worse_count"]))
    groups = {"rgb": ["rgb_full59", "rgb_strat"],
              "rgba": ["rgba_full148", "rgba_strat", "bear_rgba", "new4_rgba"]}
    for gname, names in groups.items():
        trep = {"items": 0, "raw_bytes": 0, "labels": {}}
        for n in names:
            trep["items"] += summary["manifests"][n]["items"]
            trep["raw_bytes"] += summary["manifests"][n]["raw_bytes"]
            for lab, d in summary["manifests"][n]["labels"].items():
                t = trep["labels"].setdefault(lab, {"total": 0, "qoi": 0, "wins": 0, "ties": 0, "worse_count": 0})
                t["total"] += d["total"]
                t["qoi"] += d["total"] - d["vs_qoi_delta"]
                t["wins"] += d["wins"]
                t["ties"] += d["ties"]
                t["worse_count"] += d["worse_count"]
        for lab, t in trep["labels"].items():
            t["vs_qoi_delta"] = t["total"] - t["qoi"]
            t["vs_qoi_pct"] = round(100.0 * t["vs_qoi_delta"] / t["qoi"], 4) if t["qoi"] else None
        summary["totals"][gname] = trep
        print("[verify] TOTAL %s items=%d raw=%d" % (gname, trep["items"], trep["raw_bytes"]))
        for lab, t in trep["labels"].items():
            print("   %-15s total=%10d vs_qoi=%+10d (%+.3f%%) wins=%d/%d ties=%d worse=%d" %
                  (lab, t["total"], t["vs_qoi_delta"], t["vs_qoi_pct"], t["wins"], trep["items"], t["ties"], t["worse_count"]))
    (RES / "bytes_summary.json").write_text(json.dumps(summary, indent=1))
    with (RES / "bytes_per_item.csv").open("w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=list(all_rows[0].keys()))
        w.writeheader()
        w.writerows(all_rows)
    with (RES / "bytes_summary.csv").open("w", newline="") as f:
        fn = ["group", "manifest", "label", "items", "raw_bytes", "bytes", "qoi_bytes", "delta", "pct", "wins", "ties", "worse"]
        w = csv.DictWriter(f, fieldnames=fn)
        w.writeheader()
        for name, m in summary["manifests"].items():
            for lab, d in m["labels"].items():
                w.writerow({"group": "manifest", "manifest": name, "label": lab, "items": m["items"],
                            "raw_bytes": m["raw_bytes"], "bytes": d["total"], "qoi_bytes": d["total"] - d["vs_qoi_delta"],
                            "delta": d["vs_qoi_delta"], "pct": d["vs_qoi_pct"], "wins": d["wins"],
                            "ties": d["ties"], "worse": d["worse_count"]})
        for gname, t in summary["totals"].items():
            for lab, d in t["labels"].items():
                w.writerow({"group": "total_" + gname, "manifest": "", "label": lab, "items": t["items"],
                            "raw_bytes": t["raw_bytes"], "bytes": d["total"], "qoi_bytes": d["qoi"],
                            "delta": d["vs_qoi_delta"], "pct": d["vs_qoi_pct"], "wins": d["wins"],
                            "ties": d["ties"], "worse": d["worse_count"]})
    (RES / "verify_runs.json").write_text(json.dumps(infos, indent=1))
    return summary


def cmd_time():
    RES.mkdir(parents=True, exist_ok=True)
    infos = []
    rep = {"cpu": CPU, "samples": 3, "target_ms": 80, "warmup_ms": 20, "seed": SEED_TIME,
           "note": "short screening, public mode, NOT final quiet-window evidence", "manifests": {}}
    rows_out = []
    for name, layout, fmt in MANIFESTS:
        if name not in TIMING_MANIFESTS:
            continue
        ver, raw, info = run_driver("time", name, fmt, PLUGINS, 3, 80, 20, SEED_TIME)
        infos.append(info)
        rows = list(csv.DictReader(raw.open()))
        labels = []
        for r in rows:
            if r["label"] not in labels:
                labels.append(r["label"])
        data = {}
        for lab in labels:
            for op in ["encode", "decode"]:
                rr = [r for r in rows if r["label"] == lab and r["op"] == op]
                rr.sort(key=lambda r: int(r["round"]))
                if not rr:
                    continue
                data[(lab, op)] = {
                    "rounds": len(rr),
                    "mbps_median": st.median(float(r["mbps"]) for r in rr),
                    "instr_per_B_median": st.median(int(r["instructions"]) / int(r["total_bytes"]) for r in rr),
                    "cycles_per_B_median": st.median(int(r["cycles"]) / int(r["total_bytes"]) for r in rr),
                    "mbps_rounds": [float(r["mbps"]) for r in rr],
                    "instr_rounds": [int(r["instructions"]) / int(r["total_bytes"]) for r in rr],
                    "hw_ok": all(int(r["hw_ok"]) == 1 for r in rr),
                    "cpus": sorted(set(int(r["cpu"]) for r in rr)),
                }
        for lab in labels:
            for op in ["encode", "decode"]:
                if (lab, op) not in data:
                    continue
                for ref, key in (("qoi_c", "ratio_vs_qoi_paired"), ("qoi_plus18", "ratio_vs_ref18_paired")):
                    if (ref, op) not in data or lab == ref:
                        continue
                    a = data[(lab, op)]["mbps_rounds"]
                    b = data[(ref, op)]["mbps_rounds"]
                    n = min(len(a), len(b))
                    if n:
                        data[(lab, op)][key] = st.median(a[i] / b[i] for i in range(n))
                data[(lab, op)]["instr_ratio_vs_qoi"] = (data[(lab, op)]["instr_per_B_median"] /
                                                        data[("qoi_c", op)]["instr_per_B_median"])
                if ("qoi_plus18", op) in data and lab != "qoi_plus18":
                    data[(lab, op)]["instr_ratio_vs_ref18"] = (data[(lab, op)]["instr_per_B_median"] /
                                                             data[("qoi_plus18", op)]["instr_per_B_median"])
        mrep = {"rows": len(rows), "labels": {}}
        print("[time] %s (CPU%d, 3x80ms, seed %d)" % (name, CPU, SEED_TIME))
        for lab in labels:
            mrep["labels"][lab] = {}
            for op in ["encode", "decode"]:
                if (lab, op) not in data:
                    continue
                d = data[(lab, op)]
                mrep["labels"][lab][op] = {k: v for k, v in d.items() if k not in ("mbps_rounds", "instr_rounds")}
                r = d.get("ratio_vs_qoi_paired")
                r18 = d.get("ratio_vs_ref18_paired")
                print("   %-15s %-6s MB/s=%8.2f instr/B=%7.2f cyc/B=%6.2f hw_ok=%s vs_qoi=%s vs_exp18=%s" %
                      (lab, op, d["mbps_median"], d["instr_per_B_median"], d["cycles_per_B_median"],
                       d["hw_ok"], ("%.3f" % r) if r is not None else "-",
                       ("%.3f" % r18) if r18 is not None else "-"))
                rows_out.append({"manifest": name, "label": lab, "op": op, "rounds": d["rounds"],
                                 "mbps_median": round(d["mbps_median"], 4),
                                 "instr_per_B_median": round(d["instr_per_B_median"], 4),
                                 "cycles_per_B_median": round(d["cycles_per_B_median"], 4),
                                 "hw_ok": int(d["hw_ok"]), "cpus": "|".join(str(c) for c in d["cpus"]),
                                 "paired_mbps_vs_qoi": round(r, 5) if r is not None else "",
                                 "paired_mbps_vs_exp18": round(r18, 5) if r18 is not None else "",
                                 "instr_ratio_vs_qoi": round(d.get("instr_ratio_vs_qoi", 0.0), 5),
                                 "instr_ratio_vs_exp18": round(d.get("instr_ratio_vs_ref18", 0.0), 5)})
        rep["manifests"][name] = mrep
    (RES / "timing.json").write_text(json.dumps(rep, indent=1))
    with (RES / "timing.csv").open("w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=list(rows_out[0].keys()))
        w.writeheader()
        w.writerows(rows_out)
    (RES / "time_runs.json").write_text(json.dumps(infos, indent=1))
    env = env_info()
    env["loadavg_after"] = Path("/proc/loadavg").read_text().strip()
    (RES / "environment.json").write_text(json.dumps(env, indent=1))


def write_ablation():
    bpath = RES / "byte_equal.json"
    tpath = RES / "timing.json"
    if not bpath.exists() or not tpath.exists():
        return
    be = json.loads(bpath.read_text())
    ts = json.loads(tpath.read_text())
    out = {"note": "DIFF_G=1 ablation (format change, never in main) and exp19 vs exp18 timing; short screen NOT final",
           "diffg_bytes": {}, "timing": {}}
    for g, t in be["totals"].items():
        out["diffg_bytes"][g] = {"items": t["items"], "ref_total": t["ref_bytes"], "diffg_total": t["diffg_bytes"],
                                   "diffg_minus_ref": t["diffg_vs_ref"], "diffg_pct_vs_ref": t["diffg_pct"],
                                   "diffg_wins": t["diffg_wins"], "diffg_ties": t["diffg_ties"],
                                   "diffg_worse": t["diffg_worse"]}
    out["r10a50"] = be.get("r10a50")
    for mn, m in ts["manifests"].items():
        out["timing"][mn] = {}
        for lab in ["qoi_c", "qoi_plus18", "qoi_plus", "qoi_plus_diffg"]:
            d = m["labels"].get(lab, {})
            out["timing"][mn][lab] = {op: {k: d[op].get(k) for k in ("mbps_median", "instr_per_B_median",
                                                                       "cycles_per_B_median", "ratio_vs_qoi_paired",
                                                                       "ratio_vs_ref18_paired")}
                                           for op in ("encode", "decode") if op in d}
    (RES / "ablation.json").write_text(json.dumps(out, indent=1))
    rows = []
    for g, d in out["diffg_bytes"].items():
        rows.append({"kind": "bytes", "group": g, **d})
    for mn, labs in out["timing"].items():
        for lab, ops in labs.items():
            for op, v in ops.items():
                rows.append({"kind": "timing", "group": mn, "label": lab, "op": op, **v})
    fn = ["kind", "group", "label", "op", "items", "ref_total", "diffg_total", "diffg_minus_ref",
          "diffg_pct_vs_ref", "diffg_wins", "diffg_ties", "diffg_worse", "mbps_median",
          "instr_per_B_median", "cycles_per_B_median", "ratio_vs_qoi_paired", "ratio_vs_ref18_paired"]
    with (RES / "ablation.csv").open("w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=fn, extrasaction="ignore")
        w.writeheader()
        w.writerows(rows)


def main():
    mode = sys.argv[1] if len(sys.argv) > 1 else "all"
    if not (B / "driver").exists():
        print("missing driver; run bash research/qoi-next/exp19_rgb/build.sh first")
        raise SystemExit(2)
    if mode in ("verify", "all"):
        cmd_verify()
    if mode in ("time", "all"):
        cmd_time()
        write_ablation()
    if mode == "ablation":
        write_ablation()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
