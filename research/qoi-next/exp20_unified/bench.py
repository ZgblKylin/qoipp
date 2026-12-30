#!/usr/bin/env python3
"""QOI-Plus unified trait core (exp20_unified): verify, byte comparison, short-screen timing,
YUV444 real-data and timing. NOT final quiet-window evidence. Run under WSL from worktree root:
python3 -B research/qoi-next/exp20_unified/bench.py [verify|bytes|time|yuv|all]"""
import csv, ctypes, hashlib, json, platform, statistics as st, subprocess as sp, sys, time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
E = ROOT / "research/qoi-next/exp20_unified"
B = ROOT / "bin/qoi-next-research/build-exp20-unified"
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
PLUGINS = [("qoi_c", "qoi_c.so"), ("qoi_plus19", "qoi_plus19.so"), ("qpu_unified", "qpu_unified.so")]


def rel(p):
    return str(Path(p).resolve().relative_to(ROOT))


def sh(cmd):
    try:
        return sp.run(cmd, cwd=ROOT, capture_output=True, text=True, timeout=30).stdout.strip()
    except Exception as exc:
        return "err: %s" % exc


def other_drivers():
    return sh(["bash", "-lc", "pgrep -af 'build-exp(19|20)-.*/(driver|yuvbench)' | grep -v pgrep || true"])


def env_info():
    return {
        "time": time.strftime("%Y-%m-%dT%H:%M:%S%z"),
        "uname": platform.platform(),
        "gcc": sh(["gcc", "--version"]).splitlines()[0:1],
        "cpu_model": sh(["bash", "-lc", "lscpu | grep -m1 'Model name' | sed 's/.*: *//'"]),
        "nproc": sh(["nproc"]),
        "loadavg_before": Path("/proc/loadavg").read_text().strip(),
        "other_driver": other_drivers(),
        "header_sha256": hashlib.sha256((E / "qoi_unified.h").read_bytes()).hexdigest(),
        "core_sha256": hashlib.sha256((E / "qoi_unified_core.h").read_bytes()).hexdigest(),
        "reset_sha256": hashlib.sha256((E / "qoi_unified_reset.h").read_bytes()).hexdigest(),
        "packed_hooks_sha256": hashlib.sha256((E / "qpu_dec_packed.h").read_bytes()).hexdigest(),
        "pos_hooks_sha256": hashlib.sha256((E / "qpu_dec_pos.h").read_bytes()).hexdigest(),
        "count_wrapper_sha256": hashlib.sha256((E / "count_lines.py").read_bytes()).hexdigest(),
        "plugin_sha256": hashlib.sha256((E / "qpu_plugin.c").read_bytes()).hexdigest(),
        "tests_sha256": hashlib.sha256((E / "tests/tests_qpu.c").read_bytes()).hexdigest(),
        "yuvbench_sha256": hashlib.sha256((E / "tests/yuvbench.c").read_bytes()).hexdigest(),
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
            "other_driver": other_drivers(), "start": time.strftime("%Y-%m-%dT%H:%M:%S%z")}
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
                                    cross="qoi_plus19", cross_labels="qpu_unified")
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
            if r["label"] == "qpu_unified" and r["cross_decode_ok"] != "1":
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
                  "w": int(meta[i]["width"]), "h": int(meta[i]["height"])}
                 for i in items if vals[i] > qoi[i]], key=lambda d: -d["delta"])
            mrep["labels"][lab] = {"total": tot, "vs_qoi_delta": tot - qtot,
                                   "vs_qoi_pct": round(100.0 * (tot - qtot) / qtot, 4) if qtot else None,
                                   "wins": wins, "ties": ties, "worse_count": len(worse), "worse": worse,
                                   "sha256_sizes": hashlib.sha256(",".join("%s:%d" % (i, vals[i]) for i in items).encode()).hexdigest()}
        summary["manifests"][name] = mrep
        for i in items:
            row = {"manifest": name, "layout": layout, "id": i, "category": meta[i].get("category", ""),
                   "width": meta[i]["width"], "height": meta[i]["height"], "raw_bytes": meta[i]["raw_bytes"],
                   "qoi_c": qoi[i]}
            for lab in [p[0] for p in PLUGINS if p[0] != "qoi_c"]:
                row[lab] = by.get(lab, {}).get(i)
            all_rows.append(row)
        print("[verify] %s items=%d raw=%d failures=%d cross_failures=%d" %
              (name, len(items), mrep["raw_bytes"], len(failures), len(cross_failures)))
        for lab, d in mrep["labels"].items():
            print("   %-13s total=%10d vs_qoi=%+9d (%+.3f%%) wins=%d/%d ties=%d worse=%d" %
                  (lab, d["total"], d["vs_qoi_delta"], d["vs_qoi_pct"], d["wins"], len(items),
                   d["ties"], d["worse_count"]))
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
            print("   %-13s total=%10d vs_qoi=%+10d (%+.3f%%) wins=%d/%d ties=%d worse=%d" %
                  (lab, t["total"], t["vs_qoi_delta"], t["vs_qoi_pct"], t["wins"], trep["items"],
                   t["ties"], t["worse_count"]))
    (RES / "bytes_summary.json").write_text(json.dumps(summary, indent=1))
    with (RES / "bytes_per_item.csv").open("w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=list(all_rows[0].keys()))
        w.writeheader()
        w.writerows(all_rows)
    with (RES / "bytes_summary.csv").open("w", newline="") as f:
        fn = ["group", "manifest", "label", "items", "raw_bytes", "bytes", "qoi_bytes", "delta", "pct",
              "wins", "ties", "worse"]
        w = csv.DictWriter(f, fieldnames=fn)
        w.writeheader()
        for name, m in summary["manifests"].items():
            for lab, d in m["labels"].items():
                w.writerow({"group": "manifest", "manifest": name, "label": lab, "items": m["items"],
                            "raw_bytes": m["raw_bytes"], "bytes": d["total"],
                            "qoi_bytes": d["total"] - d["vs_qoi_delta"], "delta": d["vs_qoi_delta"],
                            "pct": d["vs_qoi_pct"], "wins": d["wins"], "ties": d["ties"],
                            "worse": d["worse_count"]})
        for gname, t in summary["totals"].items():
            for lab, d in t["labels"].items():
                w.writerow({"group": "total_" + gname, "manifest": "", "label": lab, "items": t["items"],
                            "raw_bytes": t["raw_bytes"], "bytes": d["total"], "qoi_bytes": d["qoi"],
                            "delta": d["vs_qoi_delta"], "pct": d["vs_qoi_pct"], "wins": d["wins"],
                            "ties": d["ties"], "worse": d["worse_count"]})
    (RES / "verify_runs.json").write_text(json.dumps(infos, indent=1))
    return summary


def _load(name):
    lib = ctypes.CDLL(str(B / name))
    lib.p14_encode.argtypes = [ctypes.c_char_p, ctypes.c_size_t, ctypes.c_uint32, ctypes.c_uint32,
                               ctypes.c_int, ctypes.POINTER(ctypes.c_void_p), ctypes.POINTER(ctypes.c_size_t)]
    lib.p14_encode.restype = ctypes.c_int
    lib.p14_decode.argtypes = [ctypes.c_char_p, ctypes.c_size_t, ctypes.c_uint32, ctypes.c_uint32,
                               ctypes.c_int, ctypes.c_size_t, ctypes.POINTER(ctypes.c_void_p),
                               ctypes.POINTER(ctypes.c_size_t)]
    lib.p14_decode.restype = ctypes.c_int
    lib.p14_free.argtypes = [ctypes.c_void_p]
    lib.p14_free.restype = None
    return lib


def _enc(lib, data, w, h, fmt):
    out = ctypes.c_void_p()
    n = ctypes.c_size_t()
    r = lib.p14_encode(data, len(data), w, h, fmt, ctypes.byref(out), ctypes.byref(n))
    if r != 0 or not out.value:
        raise RuntimeError("p14_encode failed r=%d" % r)
    b = ctypes.string_at(out.value, n.value)
    lib.p14_free(out)
    return b


def _dec(lib, data, w, h, fmt, expected):
    out = ctypes.c_void_p()
    n = ctypes.c_size_t()
    r = lib.p14_decode(data, len(data), w, h, fmt, expected, ctypes.byref(out), ctypes.byref(n))
    if r != 0 or not out.value:
        raise RuntimeError("p14_decode failed r=%d" % r)
    b = ctypes.string_at(out.value, n.value)
    lib.p14_free(out)
    return b


def cmd_bytes():
    RES.mkdir(parents=True, exist_ok=True)
    libs = {n: _load(n) for n in ("qpu_unified.so", "qoi_plus19.so")}
    rep = {"note": "exact stream-byte comparison qpu_unified vs exp19_rgb reference plugin (fresh build); "
                    "cross decode both directions", "manifests": {}, "totals": {}, "per_item": []}
    fmt_map = {"rgb24": 0, "rgba32": 1}
    for name, layout, fmt in MANIFESTS:
        rows = manifest_rows(name)
        fi = fmt_map[layout]
        m = {"layout": layout, "items": 0, "diffs": 0, "ref_bytes": 0, "main_bytes": 0,
             "decode_failures": 0, "cross_decode_failures": 0, "sha256_pairs": hashlib.sha256()}
        for row in rows:
            raw = (ROOT / row["raw_path"]).read_bytes()
            w, h = int(row["width"]), int(row["height"])
            a = _enc(libs["qoi_plus19.so"], raw, w, h, fi)
            b = _enc(libs["qpu_unified.so"], raw, w, h, fi)
            eq = a == b
            da = _dec(libs["qpu_unified.so"], a, w, h, fi, len(raw)) == raw
            db = _dec(libs["qoi_plus19.so"], b, w, h, fi, len(raw)) == raw
            if not eq:
                m["diffs"] += 1
            if not (da and db):
                m["decode_failures"] += 1
            if not db:
                m["cross_decode_failures"] += 1
            m["items"] += 1
            m["ref_bytes"] += len(a)
            m["main_bytes"] += len(b)
            m["sha256_pairs"].update(("%s:%s:%s\n" % (row["id"], hashlib.sha256(a).hexdigest(),
                                      hashlib.sha256(b).hexdigest())).encode())
            rep["per_item"].append({"manifest": name, "id": row["id"], "layout": layout, "w": w, "h": h,
                                    "ref_bytes": len(a), "main_bytes": len(b), "equal": eq,
                                    "decode_ok": da, "cross_decode_ok": db,
                                    "sha256": hashlib.sha256(b).hexdigest()})
        m["sha256_pairs"] = m["sha256_pairs"].hexdigest()
        rep["manifests"][name] = m
        print("[bytes] %-12s items=%3d diffs=%d decode_failures=%d ref=%d main=%d" %
              (name, m["items"], m["diffs"], m["decode_failures"], m["ref_bytes"], m["main_bytes"]))
    for group, names in (("rgb", ["rgb_full59", "rgb_strat"]),
                         ("rgba", ["rgba_full148", "rgba_strat", "bear_rgba", "new4_rgba"])):
        t = {k: sum(rep["manifests"][n][k] for n in names)
             for k in ("items", "diffs", "ref_bytes", "main_bytes", "decode_failures", "cross_decode_failures")}
        rep["totals"][group] = t
        print("[bytes] TOTAL %-4s items=%d diffs=%d ref=%d main=%d decode_failures=%d" %
              (group, t["items"], t["diffs"], t["ref_bytes"], t["main_bytes"], t["decode_failures"]))
    allt = {k: sum(t[k] for t in rep["totals"].values()) for k in
            ("items", "diffs", "ref_bytes", "main_bytes", "decode_failures", "cross_decode_failures")}
    rep["all"] = allt
    (RES / "byte_equal.json").write_text(json.dumps(rep, indent=1))
    print("[bytes] ALL items=%d diffs=%d ref=%d main=%d" %
          (allt["items"], allt["diffs"], allt["ref_bytes"], allt["main_bytes"]))
    return 0 if allt["diffs"] == 0 and allt["decode_failures"] == 0 else 1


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
                for ref, key in (("qoi_c", "ratio_vs_qoi_paired"), ("qoi_plus19", "ratio_vs_exp19_paired")):
                    if (ref, op) not in data or lab == ref:
                        continue
                    a = data[(lab, op)]["mbps_rounds"]
                    b = data[(ref, op)]["mbps_rounds"]
                    n = min(len(a), len(b))
                    if n:
                        data[(lab, op)][key] = st.median(a[i] / b[i] for i in range(n))
                data[(lab, op)]["instr_ratio_vs_qoi"] = (data[(lab, op)]["instr_per_B_median"] /
                                                        data[("qoi_c", op)]["instr_per_B_median"])
                if ("qoi_plus19", op) in data and lab != "qoi_plus19":
                    data[(lab, op)]["instr_ratio_vs_exp19"] = (data[(lab, op)]["instr_per_B_median"] /
                                                             data[("qoi_plus19", op)]["instr_per_B_median"])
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
                r19 = d.get("ratio_vs_exp19_paired")
                print("   %-13s %-6s MB/s=%8.2f instr/B=%7.2f cyc/B=%6.2f hw_ok=%s vs_qoi=%s vs_exp19=%s" %
                      (lab, op, d["mbps_median"], d["instr_per_B_median"], d["cycles_per_B_median"],
                       d["hw_ok"], ("%.3f" % r) if r is not None else "-",
                       ("%.3f" % r19) if r19 is not None else "-"))
                rows_out.append({"manifest": name, "label": lab, "op": op, "rounds": d["rounds"],
                                 "mbps_median": round(d["mbps_median"], 4),
                                 "instr_per_B_median": round(d["instr_per_B_median"], 4),
                                 "cycles_per_B_median": round(d["cycles_per_B_median"], 4),
                                 "hw_ok": int(d["hw_ok"]), "cpus": "|".join(str(c) for c in d["cpus"]),
                                 "paired_mbps_vs_qoi": round(r, 5) if r is not None else "",
                                 "paired_mbps_vs_exp19": round(r19, 5) if r19 is not None else "",
                                 "instr_ratio_vs_qoi": round(d.get("instr_ratio_vs_qoi", 0.0), 5),
                                 "instr_ratio_vs_exp19": round(d.get("instr_ratio_vs_exp19", 0.0), 5)})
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


def _yuvbench(args, log_name):
    log = B / log_name
    with log.open("w") as f:
        p = sp.run([str(B / "yuvbench")] + [str(a) for a in args], cwd=ROOT, stdout=sp.PIPE,
                   stderr=sp.STDOUT, text=True)
        f.write(p.stdout)
    if p.returncode != 0:
        print(p.stdout[-3000:])
        raise SystemExit("yuvbench failed: %s (log %s)" % (args, log))
    return p.stdout


def _pick_yuv_items():
    rows = list(csv.DictReader((ROOT / "bin/data/manifest.csv").open(newline="")))
    raw = [r for r in rows if r["kind"] == "raw"]
    i420 = [r for r in raw if r["layout"] == "i420"]
    yuva = [r for r in raw if r["layout"] == "yuva420p"]
    t_i = [r for r in i420 if r["item_id"] == "auto_cam00_f00"]
    if not t_i:
        t_i = [max(i420, key=lambda r: int(r["pixels"]))]
    cand = [r for r in yuva if 1000000 <= int(r["pixels"]) <= 5000000]
    if not cand:
        cand = [max(yuva, key=lambda r: int(r["pixels"]))]
    t_a = [sorted(cand, key=lambda r: (-int(r["pixels"]), r["item_id"]))[0]]
    sel = {}
    for layout, items in (("i420", i420), ("yuva420p", yuva)):
        bycat = {}
        for r in items:
            bycat.setdefault(r["category"], []).append(r)
        picked = []
        for cat in sorted(bycat):
            arr = sorted(bycat[cat], key=lambda r: (int(r["pixels"]), r["item_id"]))
            idxs = [len(arr) // 2]
            if len(arr) >= 6:
                idxs.append((3 * len(arr)) // 4)
            for ix in idxs:
                if arr[ix] not in picked:
                    picked.append(arr[ix])
        sel[layout] = picked
    return t_i[0], t_a[0], sel


def cmd_yuv():
    RES.mkdir(parents=True, exist_ok=True)
    t_i, t_a, sel = _pick_yuv_items()
    selection = {"i444_timing": {k: t_i[k] for k in ("item_id", "width", "height", "path", "category")},
                 "yuva444p_timing": {k: t_a[k] for k in ("item_id", "width", "height", "path", "category")},
                 "real_i420_items": [r["item_id"] for r in sel["i420"]],
                 "real_yuva_items": [r["item_id"] for r in sel["yuva420p"]]}
    (RES / "yuv444_selection.json").write_text(json.dumps(selection, indent=1))
    print("[yuv] timing I444 item=%s %sx%s; YUVA444P item=%s %sx%s" %
          (t_i["item_id"], t_i["width"], t_i["height"], t_a["item_id"], t_a["width"], t_a["height"]))
    # convert timing inputs to tight 4:4:4
    _yuvbench(["convert", ROOT / "bin/data" / t_i["path"], "i420", t_i["width"], t_i["height"], B / "yuv_i444.raw"],
              "logs_yuv_convert_i444.txt")
    _yuvbench(["convert", ROOT / "bin/data" / t_a["path"], "yuva420p", t_a["width"], t_a["height"],
               B / "yuv_yuva444p.raw"], "logs_yuv_convert_yuva.txt")
    trep = {"cpu": CPU, "rounds": 3, "target_ms": 80, "warmup_ms": 20,
            "note": "short screening, NOT final quiet-window evidence; QPU jobs use caller-owned buffers; "
                    "QOI reference is upstream qoi.h with its per-call allocation on the same bytes as RGB/RGBA"}
    rows_out = []
    for key, rawfile, w, h, ch, item in (
            ("i444", "yuv_i444.raw", t_i["width"], t_i["height"], 3, t_i),
            ("yuva444p", "yuv_yuva444p.raw", t_a["width"], t_a["height"], 4, t_a)):
        csvp = RES / ("yuv444_timing_" + key + ".csv")
        log = _yuvbench(["time", B / rawfile, w, h, ch, csvp, 3, 80, 20, CPU],
                        "logs_yuv_timing_" + key + ".txt")
        rows = list(csv.DictReader(csvp.open()))
        labels = []
        for r in rows:
            if r["label"] not in labels:
                labels.append(r["label"])
        m = {"item": item["item_id"], "width": int(w), "height": int(h), "channels": int(ch),
             "raw_bytes": int(w) * int(h) * int(ch), "labels": {}}
        for line in log.splitlines():
            if line.startswith("streams:"):
                m["streams_line"] = line
        for lab in labels:
            m["labels"][lab] = {}
            for op in ["encode", "decode"]:
                rr = [r for r in rows if r["label"] == lab and r["op"] == op]
                if not rr:
                    continue
                rr.sort(key=lambda r: int(r["round"]))
                d = {
                    "mbps_median": st.median(float(r["mbps"]) for r in rr),
                    "instr_per_B_median": st.median(int(r["instructions"]) / int(r["total_bytes"]) for r in rr),
                    "cycles_per_B_median": st.median(int(r["cycles"]) / int(r["total_bytes"]) for r in rr),
                    "mbps_rounds": [float(r["mbps"]) for r in rr],
                    "instr_rounds": [int(r["instructions"]) / int(r["total_bytes"]) for r in rr],
                    "stream_bytes": int(rr[0]["stream_bytes"]), "raw_bytes": int(rr[0]["raw_bytes"]),
                    "hw_ok": all(int(r["hw_ok"]) == 1 for r in rr),
                    "cpus": sorted(set(int(r["cpu"]) for r in rr)),
                }
                m["labels"][lab][op] = d
                print("[yuv-time] %-8s %-15s %-6s MB/s=%8.2f instr/B=%7.2f cyc/B=%6.2f stream=%d raw=%d hw_ok=%s cpu=%s" %
                      (key, lab, op, d["mbps_median"], d["instr_per_B_median"], d["cycles_per_B_median"],
                       d["stream_bytes"], d["raw_bytes"], d["hw_ok"], d["cpus"]))
                rows_out.append({"model": key, "label": lab, "op": op, "rounds": len(rr),
                                 "mbps_median": round(d["mbps_median"], 4),
                                 "instr_per_B_median": round(d["instr_per_B_median"], 4),
                                 "cycles_per_B_median": round(d["cycles_per_B_median"], 4),
                                 "hw_ok": int(d["hw_ok"]), "cpus": "|".join(str(c) for c in d["cpus"]),
                                 "stream_bytes": d["stream_bytes"], "raw_bytes": d["raw_bytes"]})
        trep[key] = m
    (RES / "yuv444_timing.json").write_text(json.dumps(trep, indent=1))
    with (RES / "yuv444_timing.csv").open("w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=list(rows_out[0].keys()))
        w.writeheader()
        w.writerows(rows_out)
    # real-data I420/YUVA420P -> 4:4:4 roundtrip + compression
    tsv = B / "real_items.tsv"
    with tsv.open("w") as f:
        for r in sel["i420"] + sel["yuva420p"]:
            f.write("%s\t%s\t%s\t%s\tbin/data/%s\n" % (r["item_id"], r["layout"], r["width"], r["height"], r["path"]))
    log = _yuvbench(["real", tsv, RES / "real_yuv444.csv"], "logs_yuv_real.txt")
    rows = list(csv.DictReader((RES / "real_yuv444.csv").open()))
    items = [r for r in rows if r["item"] != "TOTAL"]
    tot = [r for r in rows if r["item"] == "TOTAL"]
    summary = {"items": len(items), "failures": sum(1 for r in items if r["roundtrip_ok"] != "1"),
               "nv_view_failures": sum(1 for r in items if r["nv_view_ok"] != "1"), "groups": {}}
    for layout, name in (("i420", "I444"), ("yuva420p", "YUVA444P")):
        rr = [r for r in items if r["layout"] == layout]
        raw444 = sum(int(r["raw444_bytes"]) for r in rr)
        stream = sum(int(r["stream_bytes"]) for r in rr)
        qoi = sum(int(r["qoi_bytes"]) for r in rr)
        rgb = sum(int(r["qpu_rgb_bytes"]) for r in rr)
        srcb = sum(int(r["src_bytes"]) for r in rr)
        pixels = raw444 // (4 if layout == "yuva420p" else 3)
        summary["groups"][name] = {"items": len(rr), "src_bytes": srcb, "raw444_bytes": raw444,
                                     "stream_bytes": stream, "bytes_per_px": round(stream / pixels, 5) if pixels else None,
                                     "qoi_rgb_ref_bytes": qoi, "qpu_rgb_ref_bytes": rgb,
                                     "bpp_vs_qoi_rgb_ref_pct": round(100.0 * (stream - qoi) / qoi, 4) if qoi else None,
                                     "roundtrip_failures": sum(1 for r in rr if r["roundtrip_ok"] != "1"),
                                     "nv_view_failures": sum(1 for r in rr if r["nv_view_ok"] != "1")}
        print("[yuv-real] %s items=%d raw444=%d stream=%d (%.4f B/px) qoi_rgb_ref=%d qpu_rgb_ref=%d" %
              (name, len(rr), raw444, stream, stream / pixels, qoi, rgb))
    summary["total_row"] = tot[0] if tot else None
    (RES / "real_yuv444_summary.json").write_text(json.dumps(summary, indent=1))
    env = env_info()
    env["loadavg_after"] = Path("/proc/loadavg").read_text().strip()
    (RES / "yuv444_environment.json").write_text(json.dumps(env, indent=1))


def main():
    RES.mkdir(parents=True, exist_ok=True)
    mode = sys.argv[1] if len(sys.argv) > 1 else "all"
    if not (B / "driver").exists() or not (B / "yuvbench").exists():
        print("missing build artifacts; run bash research/qoi-next/exp20_unified/build.sh first")
        return 2
    if mode in ("verify", "all"):
        cmd_verify()
    if mode in ("bytes", "all"):
        if cmd_bytes() != 0:
            return 1
    if mode in ("time", "all"):
        cmd_time()
    if mode in ("yuv", "all"):
        cmd_yuv()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
