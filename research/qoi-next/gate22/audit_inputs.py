#!/usr/bin/env python3
"""gate22 input audit before freeze: manifest raw SHA-256 / sizes, 422 subset identity, input file SHA-256."""
import csv, hashlib, json, sys, time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
G = ROOT / "research/qoi-next/gate22"
RES = G / "results"
P = ROOT / "research/qoi-next/perf14"
SUBSET = ROOT / "bin/qoi-next-research/build-c99ref21-yuv/subset_manifests"

SUITE_MANIFESTS = ["rgb_strat", "rgb_full59", "rgba_strat", "rgba_full148",
                   "i420_strat", "i420_full320", "yuva_strat", "yuva_full119"]
SUBSET_LAYOUTS = ["i420", "i422", "yuva420p", "yuva422p"]
FROZEN_SOURCES = [
    "research/qoi-next/c99ref21_core/qoi_unified.h",
    "research/qoi-next/c99ref21_core/qoi_unified_core.h",
    "research/qoi-next/c99ref21_yuv/qoi_yuv.h",
    "research/qoi-next/exp19_rgb/qoi_plus.h",
    "research/qoi-next/exp19_rgb/qoi_plus_plugin.c",
    "research/qoi-next/exp19_yuv/qoi_yuv.h",
    "research/qoi-next/exp19_yuv/qoi_yuv_api.h",
    "research/qoi-next/exp19_yuv/exp19_plugin.c",
    "research/qoi-next/c99ref21_core/qpu_plugin.c",
    "research/qoi-next/c99ref21_core/tests/yuvbench.c",
    "research/qoi-next/c99ref21_yuv/c99ref21_plugin.c",
    "third_party/qoi.h",
    "third_party/qoy.h",
    "research/qoi-next/perf14/perf_driver.cpp",
    "research/qoi-next/perf14/check_quiet.sh",
    "research/qoi-next/perf14/plugins/perf_plugin.h",
    "research/qoi-next/perf14/plugins/perf_qoi_plugin.c",
    "research/qoi-next/perf14/plugins/perf_qoy_plugin.c",
    "research/qoi-next/perf14/plugins/perf_lz4_plugin.c",
    "research/qoi-next/gate22/bench_gate422.c",
    "research/qoi-next/gate22/build_gate22.sh",
    "research/qoi-next/gate22/check_quiet.sh",
    "research/qoi-next/gate22/audit_inputs.py",
    "research/qoi-next/gate22/analyze_gate22.py",
    "research/qoi-next/gate22/run_gate22.py",
    "research/qoi-next/c99ref21_yuv/results/timing_422_subset_ids.txt",
    "research/qoi-next/c99ref21_yuv/results/timing_422_subset.json",
    "bin/qoi-next-research/build-c99ref21-core/yuv_i444.raw",
    "bin/qoi-next-research/build-c99ref21-core/yuv_yuva444p.raw",
]
for _n in SUITE_MANIFESTS:
    FROZEN_SOURCES.append(f"research/qoi-next/perf14/manifests/{_n}.tsv")
for _l in SUBSET_LAYOUTS:
    FROZEN_SOURCES.append(f"bin/qoi-next-research/build-c99ref21-yuv/subset_manifests/{_l}.tsv")


def sha256_file(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        while True:
            b = f.read(4 * 1024 * 1024)
            if not b:
                break
            h.update(b)
    return h.hexdigest()


def audit_manifest(path):
    rows = list(csv.DictReader(open(path, newline=""), delimiter="\t"))
    rep = {"path": str(Path(path).resolve().relative_to(ROOT)).replace("\\", "/"),
           "items": len(rows), "raw_bytes": 0, "layout": rows[0]["layout"] if rows else "",
           "sha_failures": [], "size_failures": [], "missing": []}
    for r in rows:
        rp = ROOT / r["raw_path"]
        if not rp.exists():
            rep["missing"].append(r["id"]); continue
        sz = rp.stat().st_size
        if sz != int(r["raw_bytes"]):
            rep["size_failures"].append([r["id"], sz, int(r["raw_bytes"])])
        if "raw_sha256" in r and r["raw_sha256"]:
            got = sha256_file(rp)
            if got != r["raw_sha256"]:
                rep["sha_failures"].append([r["id"], got, r["raw_sha256"]])
        rep["raw_bytes"] += int(r["raw_bytes"])
    return rep


def main():
    RES.mkdir(parents=True, exist_ok=True)
    t0 = time.time()
    report = {"captured": time.strftime("%Y-%m-%dT%H:%M:%S%z"), "suites": {}, "422_subset": {},
              "frozen_sources": {}, "ok": True}
    for n in SUITE_MANIFESTS:
        rep = audit_manifest(P / "manifests" / (n + ".tsv"))
        report["suites"][n] = rep
        print(f"[audit] {n}: items={rep['items']} raw_bytes={rep['raw_bytes']} layout={rep['layout']} "
              f"missing={len(rep['missing'])} size_fail={len(rep['size_failures'])} sha_fail={len(rep['sha_failures'])}", flush=True)
        if rep["missing"] or rep["size_failures"] or rep["sha_failures"]:
            report["ok"] = False
    ids = [x for x in (ROOT / "research/qoi-next/c99ref21_yuv/results/timing_422_subset_ids.txt").read_text().splitlines() if x.strip()]
    ids_json = json.loads((ROOT / "research/qoi-next/c99ref21_yuv/results/timing_422_subset.json").read_text())
    for lay in SUBSET_LAYOUTS:
        rep = audit_manifest(SUBSET / (lay + ".tsv"))
        own_ids = [r["id"] for r in csv.DictReader(open(SUBSET / (lay + ".tsv"), newline=""), delimiter="\t")]
        rep["ids_match_422_subset_ids"] = (sorted(own_ids) == sorted(ids))
        rep["expected_raw_bytes"] = ids_json["subset_raw_bytes"].get(lay)
        rep["raw_bytes_match_json"] = (rep["raw_bytes"] == ids_json["subset_raw_bytes"].get(lay))
        report["422_subset"][lay] = rep
        print(f"[audit] subset_{lay}: items={rep['items']} raw_bytes={rep['raw_bytes']} ids_ok={rep['ids_match_422_subset_ids']} "
              f"expected={rep['expected_raw_bytes']} missing={len(rep['missing'])} size_fail={len(rep['size_failures'])} sha_fail={len(rep['sha_failures'])}", flush=True)
        if rep["missing"] or rep["size_failures"] or rep["sha_failures"] or not rep["ids_match_422_subset_ids"] or not rep["raw_bytes_match_json"]:
            report["ok"] = False
    report["422_subset_summary"] = {k: ids_json[k] for k in ("subset_items", "subset_categories", "subset_pixels", "subset_i422_raw_bytes", "subset_raw_bytes") if k in ids_json}
    for rel in FROZEN_SOURCES:
        p = ROOT / rel
        if not p.exists():
            report["frozen_sources"][rel] = "MISSING"
            report["ok"] = False
        else:
            report["frozen_sources"][rel] = sha256_file(p)
    report["elapsed_s"] = round(time.time() - t0, 2)
    (RES / "inputs_audit.json").write_text(json.dumps(report, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")
    (RES / "frozen_inputs_sha256.json").write_text(json.dumps(report["frozen_sources"], ensure_ascii=False, indent=1) + "\n", encoding="utf-8")
    print(f"[audit] ok={report['ok']} elapsed={report['elapsed_s']}s -> results/inputs_audit.json", flush=True)
    return 0 if report["ok"] else 1


if __name__ == "__main__":
    sys.exit(main())
