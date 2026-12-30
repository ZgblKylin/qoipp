#!/usr/bin/env python3
"""gate22 analysis: paired per-round ratios, fixed-seed bootstrap 95% CI, pre-registered thresholds."""
import csv, json, random, statistics as st, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
G = ROOT / "research/qoi-next/gate22"
RES = G / "results"
RAW = G / "raw_samples"
VERIFY = ROOT / "bin/qoi-next-research/build-gate22/verify"
BOOTSTRAP_SEED = 20261230
BOOTSTRAP_N = 10000
OPS = ("encode", "decode")

def _cmp(base, enc, dec, record=()):
    return {"comparisons": [("encode", base, enc, ">="), ("decode", base, dec, ">=")],
            "record": list(record)}

SUITE_SPECS = {
    "rgb_strat": {"format": "rgb24", "kind": "strat", "candidate": "qpu21",
                  "labels": ["qoi_c", "qoi_plus19", "qpu21"],
                  "comparisons": [("qoi_c", "encode", ">", 1.05), ("qoi_c", "decode", ">", 1.05),
                                  ("qoi_plus19", "encode", ">=", 0.97), ("qoi_plus19", "decode", ">=", 0.97)],
                  "record": []},
    "rgb_full59": {"format": "rgb24", "kind": "full", "candidate": "qpu21",
                   "labels": ["qoi_c", "qoi_plus19", "qpu21"],
                   "comparisons": [("qoi_c", "encode", ">", 1.05), ("qoi_c", "decode", ">", 1.05),
                                   ("qoi_plus19", "encode", ">=", 0.97), ("qoi_plus19", "decode", ">=", 0.97)],
                   "record": []},
    "rgba_strat": {"format": "rgba32", "kind": "strat", "candidate": "qpu21",
                   "labels": ["qoi_c", "qoi_plus19", "qpu21"],
                   "comparisons": [("qoi_c", "encode", ">", 1.70), ("qoi_c", "decode", ">", 1.45),
                                   ("qoi_plus19", "encode", ">=", 0.97), ("qoi_plus19", "decode", ">=", 0.97)],
                   "record": []},
    "rgba_full148": {"format": "rgba32", "kind": "full", "candidate": "qpu21",
                     "labels": ["qoi_c", "qoi_plus19", "qpu21"],
                     "comparisons": [("qoi_c", "encode", ">", 1.70), ("qoi_c", "decode", ">", 1.45),
                                     ("qoi_plus19", "encode", ">=", 0.97), ("qoi_plus19", "decode", ">=", 0.97)],
                     "record": []},
    "i420_strat": {"format": "i420", "kind": "strat", "candidate": "ref21yuv",
                   "labels": ["ref21yuv", "exp19yuv", "qoy_e2e", "lz4_fast"],
                   "comparisons": [("qoy_e2e", "encode", ">=", 1.05), ("qoy_e2e", "decode", ">=", 1.35),
                                   ("exp19yuv", "encode", ">=", 0.98), ("exp19yuv", "decode", ">=", 0.98)],
                   "record": ["lz4_fast"]},
    "i420_full320": {"format": "i420", "kind": "full", "candidate": "ref21yuv",
                     "labels": ["ref21yuv", "exp19yuv", "qoy_e2e", "lz4_fast"],
                     "comparisons": [("qoy_e2e", "encode", ">=", 1.05), ("qoy_e2e", "decode", ">=", 1.35),
                                     ("exp19yuv", "encode", ">=", 0.98), ("exp19yuv", "decode", ">=", 0.98)],
                     "record": ["lz4_fast"]},
    "yuva_strat": {"format": "yuva420p", "kind": "strat", "candidate": "ref21yuv",
                   "labels": ["ref21yuv", "exp19yuv", "qoy_e2e", "lz4_fast"],
                   "comparisons": [("qoy_e2e", "encode", ">=", 1.10), ("qoy_e2e", "decode", ">=", 1.75),
                                   ("exp19yuv", "encode", ">=", 0.98), ("exp19yuv", "decode", ">=", 0.98)],
                   "record": ["lz4_fast"]},
    "yuva_full119": {"format": "yuva420p", "kind": "full", "candidate": "ref21yuv",
                     "labels": ["ref21yuv", "exp19yuv", "qoy_e2e", "lz4_fast"],
                     "comparisons": [("qoy_e2e", "encode", ">=", 1.10), ("qoy_e2e", "decode", ">=", 1.75),
                                     ("exp19yuv", "encode", ">=", 0.98), ("exp19yuv", "decode", ">=", 0.98)],
                     "record": ["lz4_fast"]},
}
PAIR422 = [
    ("i422", "i420", "encode", ">=", 0.85),
    ("i422", "i420", "decode", ">=", 0.85),
    ("yuva422p", "yuva420p", "encode", ">=", 0.85),
    ("yuva422p", "yuva420p", "decode", ">=", 0.85),
]


def cmp_ok(value, op, thr):
    if op == ">":
        return value > thr
    if op == ">=":
        return value >= thr
    raise ValueError(op)


def bootstrap_ci(vals):
    rng = random.Random(BOOTSTRAP_SEED)
    n = len(vals)
    meds = []
    for _ in range(BOOTSTRAP_N):
        s = [vals[rng.randrange(n)] for _ in range(n)]
        meds.append(st.median(s))
    meds.sort()
    lo = meds[int(0.025 * BOOTSTRAP_N) - 1]
    hi = meds[int(0.975 * BOOTSTRAP_N) - 1]
    return lo, hi


def load_csv(path):
    with open(path, newline="", encoding="utf-8") as f:
        return list(csv.DictReader(f))


def series_stats(rows):
    mbps = [float(r["mbps"]) for r in rows]
    ib = [int(r["instructions"]) / int(r["total_bytes"]) for r in rows]
    cb = [int(r["cycles"]) / int(r["total_bytes"]) for r in rows]
    ib_med = st.median(ib)
    relrange = (max(ib) - min(ib)) / ib_med if ib_med else 0.0
    return {
        "rounds": len(rows),
        "mbps_median": st.median(mbps),
        "mbps_min": min(mbps),
        "mbps_max": max(mbps),
        "mbps_all": mbps,
        "instr_per_B_median": ib_med,
        "instr_per_B_min": min(ib),
        "instr_per_B_max": max(ib),
        "instr_per_B_relrange": relrange,
        "cycles_per_B_median": st.median(cb),
        "cycles_per_B_all": cb,
        "hw_ok_all": all(int(r["hw_ok"]) == 1 for r in rows),
        "hw_ok_count": sum(1 for r in rows if int(r["hw_ok"]) == 1),
        "cpus": sorted(set(int(r["cpu"]) for r in rows)),
        "modes": sorted(set(r["mode"] for r in rows)) if "mode" in rows[0] else [],
    }


def make_pair(suite, cand_label, base_label, op, cmpop, thr, gated, index, keys, phase):
    ratios, cand_mbps, base_mbps, cand_instr, base_instr = [], [], [], [], []
    for (src, rnd) in keys:
        ck = (src, rnd, cand_label, op)
        bk = (src, rnd, base_label, op)
        if ck not in index or bk not in index:
            continue
        cr = index[ck]
        br = index[bk]
        ratios.append(float(cr["mbps"]) / float(br["mbps"]))
        cand_mbps.append(float(cr["mbps"]))
        base_mbps.append(float(br["mbps"]))
        cand_instr.append(int(cr["instructions"]) / int(cr["total_bytes"]))
        base_instr.append(int(br["instructions"]) / int(br["total_bytes"]))
    if not ratios:
        return {"suite": suite, "candidate": cand_label, "baseline": base_label, "op": op,
                "cmp": cmpop, "threshold": thr, "gated": gated, "status": "UNMEASURED",
                "rounds": 0, "ratio_median": None, "ci_lo": None, "ci_hi": None,
                "point_ok": None, "ci_ok": None, "verdict": "UNMEASURED", "round_ratios": []}
    med = st.median(ratios)
    lo, hi = bootstrap_ci(ratios)
    point_ok = cmp_ok(med, cmpop, thr) if gated else None
    ci_ok = cmp_ok(lo, cmpop, thr) if gated else None
    if not gated:
        status = "RECORD"
        verdict = "RECORD"
    elif not point_ok:
        status = "FAIL_POINT"
        verdict = "FAIL"
    elif ci_ok:
        status = "PASS"
        verdict = "PASS"
    elif phase == "initial":
        status = "CI_CROSS_RETRY"
        verdict = "PENDING_RERUN"
    else:
        status = "FAIL_CI"
        verdict = "FAIL"
    return {"suite": suite, "candidate": cand_label, "baseline": base_label, "op": op,
            "cmp": cmpop, "threshold": thr, "gated": gated, "status": status, "verdict": verdict,
            "rounds": len(ratios), "ratio_median": med, "ci_lo": lo, "ci_hi": hi,
            "point_ok": point_ok, "ci_ok": ci_ok, "round_ratios": ratios,
            "cand_mbps_median": st.median(cand_mbps), "base_mbps_median": st.median(base_mbps),
            "instr_ratio_cand_over_base": (st.median(cand_instr) / st.median(base_instr)) if st.median(base_instr) else None,
            "bootstrap_method": "percentile bootstrap of median, B=10000, seed=20261230, nearest-rank 2.5%/97.5%",
            "bootstrap_seed": BOOTSTRAP_SEED, "bootstrap_B": BOOTSTRAP_N}


def analyze_perf_suite(suite, spec, phase):
    files = []
    for src, fn in (("initial", suite + ".csv"), ("rerun", suite + "__rerun.csv")):
        p = RAW / fn
        if p.exists() and not (phase == "initial" and src == "rerun"):
            files.append((src, p))
    out = {"suite": suite, "spec": spec, "sources": [s for s, _ in files], "labels": {},
           "pairs": [], "verification": {}, "status": "UNMEASURED"}
    if not files:
        return out
    index = {}
    keys_set = set()
    bad_dup = []
    for src, p in files:
        rows = load_csv(p)
        for r in rows:
            key = (src, int(r["round"]), r["label"], r["op"])
            if key in index:
                bad_dup.append(key)
            index[key] = r
            keys_set.add((src, int(r["round"])))
    keys = sorted(keys_set)
    out["rounds_by_source"] = {}
    for src, _ in files:
        out["rounds_by_source"][src] = len({rnd for (s, rnd) in keys if s == src})
    out["duplicate_keys"] = bad_dup
    out["total_samples"] = len(index)
    for label in spec["labels"]:
        out["labels"][label] = {}
        for op in OPS:
            rows = [index[(src, rnd, label, op)] for (src, rnd) in keys if (src, rnd, label, op) in index]
            if rows:
                stats = series_stats(rows)
                stats["sample_keys"] = [f"{src}:{rnd}" for (src, rnd) in keys if (src, rnd, label, op) in index]
                out["labels"][label][op] = stats
    for (base, op, cmpop, thr) in spec["comparisons"]:
        out["pairs"].append(make_pair(suite, spec["candidate"], base, op, cmpop, thr, True, index, keys, phase))
    for base in spec.get("record", []):
        for op in OPS:
            out["pairs"].append(make_pair(suite, spec["candidate"], base, op, None, None, False, index, keys, phase))
    # verification csv (public API roundtrip + stream bytes)
    for src, fn in (("initial", suite + ".csv"), ("rerun", suite + "__rerun.csv")):
        vp = VERIFY / fn
        if vp.exists() and not (phase == "initial" and src == "rerun"):
            vrows = load_csv(vp)
            out["verification"][src] = {
                "rows": len(vrows),
                "own_public_fail": sum(1 for r in vrows if r["own_public_ok"] != "1"),
                "own_prealloc_fail": sum(1 for r in vrows if r["own_prealloc_ok"] not in ("1", "-1")),
                "labels": sorted(set(r["label"] for r in vrows)),
                "stream_bytes_total": sum(int(r["stream_bytes"]) for r in vrows),
            }
    statuses = [p["status"] for p in out["pairs"] if p["gated"]]
    if any(s == "FAIL_POINT" for s in statuses):
        out["status"] = "FAIL"
    elif any(s == "UNMEASURED" for s in statuses):
        out["status"] = "UNMEASURED"
    elif phase == "initial" and any(s == "CI_CROSS_RETRY" for s in statuses):
        out["status"] = "NEEDS_RERUN"
    elif any(s in ("FAIL_CI", "FAIL_POINT") for s in statuses):
        out["status"] = "FAIL"
    elif all(s == "PASS" for s in statuses):
        out["status"] = "PASS"
    else:
        out["status"] = "PENDING"
    return out


def analyze_422(phase):
    files = []
    for src, fn in (("initial", "gate422.csv"), ("rerun", "gate422__rerun.csv")):
        p = RAW / fn
        if p.exists() and not (phase == "initial" and src == "rerun"):
            files.append((src, p))
    out = {"suite": "422_subset", "sources": [s for s, _ in files], "layouts": {}, "pairs": [],
           "status": "UNMEASURED"}
    if not files:
        return out
    index = {}
    keys_set = set()
    for src, p in files:
        for r in load_csv(p):
            key = (src, int(r["round"]), r["layout"], r["label"], r["op"])
            index[key] = r
            keys_set.add((src, int(r["round"])))
    keys = sorted(keys_set)
    out["rounds_by_source"] = {src: len({rnd for (s, rnd) in keys if s == src}) for src, _ in files}
    out["total_samples"] = len(index)
    for lay in ("i420", "i422", "yuva420p", "yuva422p"):
        out["layouts"][lay] = {}
        for label in ("ref21yuv", "lz4_fast"):
            out["layouts"][lay][label] = {}
            for op in OPS:
                rows = [index[(src, rnd, lay, label, op)] for (src, rnd) in keys
                        if (src, rnd, lay, label, op) in index]
                if rows:
                    stats = series_stats(rows)
                    stats["raw_bytes_per_pass"] = int(rows[0]["raw_bytes_per_pass"])
                    stats["items"] = int(rows[0]["items"])
                    out["layouts"][lay][label][op] = stats
    idx_codec = {(src, rnd, lay, o): row for (src, rnd, lay, label, o), row in index.items() if label == "ref21yuv"}
    idx_lz4 = {(src, rnd, lay, o): row for (src, rnd, lay, label, o), row in index.items() if label == "lz4_fast"}
    for (cand, base, op, cmpop, thr) in PAIR422:
        out["pairs"].append(make_pair("422_subset:" + cand + "/" + base, cand, base, op, cmpop, thr, True,
                                      idx_codec, keys, phase))
    for (cand, base, op, cmpop, thr) in PAIR422:
        out["pairs"].append(make_pair("422_subset:" + cand + "/" + base, cand, base, op, cmpop, thr, False,
                                      idx_lz4, keys, phase))
    statuses = [p["status"] for p in out["pairs"] if p["gated"]]
    if any(s == "FAIL_POINT" for s in statuses):
        out["status"] = "FAIL"
    elif any(s == "UNMEASURED" for s in statuses):
        out["status"] = "UNMEASURED"
    elif phase == "initial" and any(s == "CI_CROSS_RETRY" for s in statuses):
        out["status"] = "NEEDS_RERUN"
    elif any(s == "FAIL_CI" for s in statuses):
        out["status"] = "FAIL"
    elif all(s == "PASS" for s in statuses):
        out["status"] = "PASS"
    else:
        out["status"] = "PENDING"
    return out


def analyze_444():
    out = {"suite": "444_reference", "files": {}, "status": "RECORD_ONLY", "threshold": None,
           "note": "QP I444/YUVA444P reference record via yuvbench time mode (public qpu_encode_planar444/"
                   "decode_planar444 with caller-owned buffers; QOI reference per-call alloc; sequential "
                   "jobs, not randomized; no hard threshold per pre-round protocol)"}
    for key, fn in (("i444", "444_i444.csv"), ("yuva444p", "444_yuva444p.csv")):
        p = RAW / fn
        if not p.exists():
            out["files"][key] = {"status": "UNMEASURED"}
            continue
        rows = load_csv(p)
        labels = []
        for r in rows:
            if r["label"] not in labels:
                labels.append(r["label"])
        rep = {"rows": len(rows), "labels": {}}
        for lab in labels:
            rep["labels"][lab] = {}
            for op in OPS:
                rr = [r for r in rows if r["label"] == lab and r["op"] == op]
                if not rr:
                    continue
                mbps = [float(r["mbps"]) for r in rr]
                ib = [int(r["instructions"]) / int(r["total_bytes"]) for r in rr]
                cb = [int(r["cycles"]) / int(r["total_bytes"]) for r in rr]
                rep["labels"][lab][op] = {
                    "rounds": len(rr), "mbps_median": st.median(mbps), "mbps_all": mbps,
                    "instr_per_B_median": st.median(ib), "cycles_per_B_median": st.median(cb),
                    "hw_ok_all": all(int(r["hw_ok"]) == 1 for r in rr),
                    "cpus": sorted(set(int(r["cpu"]) for r in rr)),
                    "stream_bytes": int(rr[0]["stream_bytes"]), "raw_bytes": int(rr[0]["raw_bytes"]),
                    "seed": "n/a (yuvbench sequential)",
                }
        out["files"][key] = rep
    return out


def analyze(phase):
    report = {"phase": phase, "bootstrap": {"method": "percentile bootstrap of median of paired per-round ratios",
                                             "B": BOOTSTRAP_N, "seed": BOOTSTRAP_SEED,
                                             "ci": "nearest-rank: sorted[249]..sorted[9749] of 10000 resampled medians",
                                             "zero_sample_removal": False},
              "suites": {}, "pairs": [], "422": None, "444": None, "needs_rerun": []}
    for suite, spec in SUITE_SPECS.items():
        rep = analyze_perf_suite(suite, spec, phase)
        report["suites"][suite] = rep
        for p in rep["pairs"]:
            report["pairs"].append(p)
            if p["status"] == "CI_CROSS_RETRY":
                report["needs_rerun"].append({"suite": suite, "comparison": f"{p['candidate']}/{p['baseline']}:{p['op']}"})
    report["422"] = analyze_422(phase)
    for p in report["422"]["pairs"]:
        report["pairs"].append(p)
    if report["422"]["status"] == "NEEDS_RERUN":
        report["needs_rerun"].append({"suite": "422_subset", "comparison": "paired 422/420"})
    report["444"] = analyze_444()
    # verification summary
    report["verification"] = {s: r.get("verification", {}) for s, r in report["suites"].items()}
    # overall status
    suite_status = {s: r["status"] for s, r in report["suites"].items()}
    suite_status["422_subset"] = report["422"]["status"]
    gated = [p for p in report["pairs"] if p["gated"]]
    if any(s in ("UNMEASURED",) for s in suite_status.values()):
        overall = "INCOMPLETE_UNMEASURED"
    elif any(p["status"] == "FAIL_POINT" for p in gated):
        overall = "FAIL_POINT"
    elif phase == "initial" and report["needs_rerun"]:
        overall = "NEEDS_RERUN"
    elif any(p["status"] in ("FAIL_CI", "FAIL_POINT") for p in gated):
        overall = "FAIL"
    elif all(p["status"] == "PASS" for p in gated):
        overall = "PASS"
    else:
        overall = "PENDING"
    report["overall_status"] = overall
    report["suite_status"] = suite_status
    report["gated_counts"] = {k: sum(1 for p in gated if p["status"] == k) for k in
                              ("PASS", "FAIL_POINT", "FAIL_CI", "CI_CROSS_RETRY", "UNMEASURED", "RECORD")}
    report["gated_failures"] = [
        {"suite": p["suite"], "comparison": f"{p['candidate']}/{p['baseline']}", "op": p["op"],
         "ratio_median": p["ratio_median"], "ci_lo": p["ci_lo"], "ci_hi": p["ci_hi"],
         "cmp": p["cmp"], "threshold": p["threshold"], "status": p["status"]}
        for p in gated if p["status"] in ("FAIL_POINT", "FAIL_CI")]
    return report


def write_outputs(report, phase):
    RES.mkdir(parents=True, exist_ok=True)
    (RES / f"analysis_{phase}.json").write_text(json.dumps(report, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")
    summary_rows = []
    for suite, rep in report["suites"].items():
        for label, ops in rep["labels"].items():
            for op, d in ops.items():
                summary_rows.append({
                    "suite": suite, "label": label, "op": op, "rounds": d["rounds"],
                    "sources": "|".join(rep.get("sources", [])),
                    "mbps_median": round(d["mbps_median"], 4), "mbps_min": round(d["mbps_min"], 4),
                    "mbps_max": round(d["mbps_max"], 4),
                    "instr_per_B_median": round(d["instr_per_B_median"], 5),
                    "instr_per_B_relrange": round(d["instr_per_B_relrange"], 6),
                    "cycles_per_B_median": round(d["cycles_per_B_median"], 5),
                    "hw_ok_all": int(d["hw_ok_all"]),
                    "cpus": "|".join(str(c) for c in d["cpus"]),
                })
    if report["422"]:
        for lay, labels in report["422"]["layouts"].items():
            for label, ops in labels.items():
                for op, d in ops.items():
                    summary_rows.append({
                        "suite": "422_subset:" + lay, "label": label, "op": op, "rounds": d["rounds"],
                        "sources": "|".join(report["422"].get("sources", [])),
                        "mbps_median": round(d["mbps_median"], 4), "mbps_min": round(d["mbps_min"], 4),
                        "mbps_max": round(d["mbps_max"], 4),
                        "instr_per_B_median": round(d["instr_per_B_median"], 5),
                        "instr_per_B_relrange": round(d["instr_per_B_relrange"], 6),
                        "cycles_per_B_median": round(d["cycles_per_B_median"], 5),
                        "hw_ok_all": int(d["hw_ok_all"]),
                        "cpus": "|".join(str(c) for c in d["cpus"]),
                    })
    fields = ["suite", "label", "op", "rounds", "sources", "mbps_median", "mbps_min", "mbps_max",
              "instr_per_B_median", "instr_per_B_relrange", "cycles_per_B_median", "hw_ok_all", "cpus"]
    with (RES / f"summary_{phase}.csv").open("w", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, fieldnames=fields)
        w.writeheader()
        w.writerows(summary_rows)
    (RES / f"summary_{phase}.json").write_text(json.dumps(summary_rows, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")
    pair_rows = []
    for p in report["pairs"]:
        pair_rows.append({
            "suite": p["suite"], "candidate": p["candidate"], "baseline": p["baseline"], "op": p["op"],
            "cmp": p["cmp"] if p["cmp"] else "", "threshold": p["threshold"] if p["threshold"] is not None else "",
            "gated": int(bool(p["gated"])), "rounds": p["rounds"],
            "ratio_median": round(p["ratio_median"], 6) if p["ratio_median"] is not None else "",
            "ci_lo": round(p["ci_lo"], 6) if p["ci_lo"] is not None else "",
            "ci_hi": round(p["ci_hi"], 6) if p["ci_hi"] is not None else "",
            "point_ok": "" if p["point_ok"] is None else int(p["point_ok"]),
            "ci_ok": "" if p["ci_ok"] is None else int(p["ci_ok"]),
            "status": p["status"], "verdict": p["verdict"],
            "cand_mbps_median": round(p["cand_mbps_median"], 4) if p.get("cand_mbps_median") else "",
            "base_mbps_median": round(p["base_mbps_median"], 4) if p.get("base_mbps_median") else "",
            "round_ratios": "|".join("%.6f" % v for v in p["round_ratios"]),
        })
    pfields = ["suite", "candidate", "baseline", "op", "cmp", "threshold", "gated", "rounds",
               "ratio_median", "ci_lo", "ci_hi", "point_ok", "ci_ok", "status", "verdict",
               "cand_mbps_median", "base_mbps_median", "round_ratios"]
    with (RES / f"pairs_{phase}.csv").open("w", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, fieldnames=pfields)
        w.writeheader()
        w.writerows(pair_rows)
    (RES / f"pairs_{phase}.json").write_text(json.dumps(pair_rows, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")
    gate_status = {
        "phase": phase,
        "overall_status": report["overall_status"],
        "suite_status": report["suite_status"],
        "gated_counts": report["gated_counts"],
        "gated_failures": report["gated_failures"],
        "needs_rerun": report["needs_rerun"],
        "bootstrap": report["bootstrap"],
        "note": "final status: all gated units PASS and all required suites measured => PASS; any FAIL_POINT/FAIL_CI => FAIL; any UNMEASURED => INCOMPLETE.",
    }
    (RES / "gate_status.json").write_text(json.dumps(gate_status, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")
    (RES / f"gate_status_{phase}.json").write_text(json.dumps(gate_status, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")


def main():
    phase = sys.argv[1] if len(sys.argv) > 1 else "final"
    if phase not in ("initial", "final"):
        raise SystemExit("phase must be initial or final")
    report = analyze(phase)
    write_outputs(report, phase)
    print(f"[gate22] phase={phase} overall={report['overall_status']} gated={report['gated_counts']}")
    for p in report["pairs"]:
        if p["ratio_median"] is None:
            print(f"  {p['suite']:28s} {p['candidate']}/{p['baseline']:10s} {p['op']:6s} UNMEASURED")
        else:
            print(f"  {p['suite']:28s} {p['candidate']}/{p['baseline']:10s} {p['op']:6s} "
                  f"med={p['ratio_median']:.4f} CI=[{p['ci_lo']:.4f},{p['ci_hi']:.4f}] "
                  f"thr={p['cmp'] or ''}{p['threshold'] if p['threshold'] is not None else ''} "
                  f"gated={int(bool(p['gated']))} -> {p['status']}")
    if report["needs_rerun"]:
        print("needs_rerun:", json.dumps(report["needs_rerun"]))
    return 0


if __name__ == "__main__":
    sys.exit(main())
