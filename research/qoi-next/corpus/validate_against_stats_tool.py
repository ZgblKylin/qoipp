#!/usr/bin/env python3
"""Validate the round-3 corpus + baseline tool against the existing stats_tool results.

Checks (all stdlib, runnable in WSL or Windows):
  1. every manifest file exists with the recorded byte size and SHA-256;
  2. dataset.tsv matches the manifest (89 rows for the current 37 items);
  3. NV12 logical samples equal I420 (Y and deinterleaved U/V) for every alpha-capable item;
  4. corpus_stats internal checks passed for both the corpus and validation TSVs;
  5. for the three pre-existing real images (win_img0/28/50) our E2 baseline bytes/modes,
     residual aggregates, QOI/QOY reference bytes, chunk counts and E2b tier bytes/counts
     exactly match research/qoi-next/analysis/results/{e1,e2,e2b}*.json.
Writes results/verification.json and prints a concise pass/fail summary.
"""
from __future__ import annotations

import hashlib
import json
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
DATA = ROOT / "bin/qoi-next-research/data/round3"
RESULTS = HERE / "results"
ANALYSIS = ROOT / "research/qoi-next/analysis/results"
REAL = ROOT / "bin/qoi-next-research/data/real"


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def near(a, b, tol=1e-9):
    return abs(a - b) <= tol * max(1.0, abs(a), abs(b))


def win_to_wsl(p: str) -> Path:
    if len(p) >= 2 and p[1] == ":":
        return Path("/mnt") / p[0].lower() / p[3:].replace("\\", "/")
    return Path(p)


def main():
    checks = []

    def add(name, detail=""):
        ok = not detail
        checks.append({"name": name, "ok": ok, "detail": detail})

    manifest = json.loads((DATA / "manifest.json").read_text(encoding="utf-8"))
    items = manifest["items"]
    corpus = json.loads((RESULTS / "corpus_stats.json").read_text(encoding="utf-8"))
    validation = json.loads((RESULTS / "validation_real_stats.json").read_text(encoding="utf-8"))

    # 1. manifest files
    bad = []
    nfiles = 0
    for it in items:
        for lay, info in it["files"].items():
            p = ROOT / info["path"]
            if not p.exists():
                bad.append(f"{it['name']}/{lay}: missing")
                continue
            nfiles += 1
            if p.stat().st_size != info["bytes"]:
                bad.append(f"{it['name']}/{lay}: size {p.stat().st_size} != {info['bytes']}")
            elif sha256_file(p) != info["sha256"]:
                bad.append(f"{it['name']}/{lay}: sha256 mismatch")
        if it["source_kind"] == "generated_png":
            sp = ROOT / it["source"]
        else:
            sp = win_to_wsl(it["source"])
        if sp.exists():
            if sp.stat().st_size != it["source_bytes"] or sha256_file(sp) != it["source_sha256"]:
                bad.append(f"{it['name']}: source sha256/size mismatch ({it['source']})")
        else:
            bad.append(f"{it['name']}: source absent now ({it['source']})")
    add(f"manifest: {nfiles} raw files + all {len(items)} source files match recorded size + sha256 ({len(items)} items)", "; ".join(bad[:10]))

    # 2. dataset.tsv rows
    tsv = [l for l in (DATA / "dataset.tsv").read_text(encoding="utf-8").splitlines() if l]
    expect = 0
    for it in items:
        expect += 3 if it["has_alpha"] else 2
    bad = []
    if len(tsv) - 1 != expect:
        bad.append(f"rows {len(tsv)-1} != {expect}")
    seen = set((r.split("\t")[0], r.split("\t")[1]) for r in tsv[1:])
    for it in items:
        for lay in (["rgba32"] if it["has_alpha"] else []) + ["rgb24", "i420"]:
            if (it["name"], lay) not in seen:
                bad.append(f"missing {it['name']}/{lay}")
    add(f"dataset.tsv: {len(tsv)-1} rows cover every item/layout (alpha items have rgba32+rgb24+i420)", "; ".join(bad[:10]))

    # 3. NV12 == I420 logical samples
    bad = []
    for it in items:
        name, w, h, cw, ch = it["name"], it["width"], it["height"], it["cw"], it["ch"]
        ys = w * h
        i420 = (DATA / name / "i420.raw").read_bytes()
        nv12 = (DATA / name / "nv12.raw").read_bytes()
        if len(i420) != ys + 2 * cw * ch or len(nv12) != ys + 2 * cw * ch:
            bad.append(f"{name}: size")
            continue
        if i420[:ys] != nv12[:ys]:
            bad.append(f"{name}: Y differs")
        u = i420[ys:ys + cw * ch]
        v = i420[ys + cw * ch:]
        uv = nv12[ys:]
        if uv[0::2] != u:
            bad.append(f"{name}: U differs")
        if uv[1::2] != v:
            bad.append(f"{name}: V differs")
    add(f"NV12 vs I420 logical samples: Y, U, V equal for all {len(items)} items", "; ".join(bad[:10]))

    # 4. internal checks
    for label, obj in (("corpus_stats.json", corpus), ("validation_real_stats.json", validation)):
        bad = []
        if not obj["checks"]["passed"]:
            bad = obj["checks"]["failures"][:10]
        nrows = len(obj["items"])
        add(f"internal checks passed: {label} ({nrows} rows)", "; ".join(bad))
    bad = []
    for it in items:
        want = 3 if it["has_alpha"] else 2
        # i420/rgb24 only count twice for opaque, plus rgba32 for alpha
        got = sum(1 for r in corpus["items"] if r["name"] == it["name"])
        if got != want:
            bad.append(f"{it['name']}: {got} != {want}")
    add(f"corpus_stats covers {len(corpus['items'])} rows = {expect} expected rows", "; ".join(bad[:10]))

    # 5. compare with existing analysis results on pre-existing real images
    e1 = {im["id"]: im for im in json.loads((ANALYSIS / "e1_pixel_vs_block.json").read_text(encoding="utf-8"))["images"]}
    e2 = {im["id"]: im for im in json.loads((ANALYSIS / "e2_residuals_and_blocks.json").read_text(encoding="utf-8"))["images"]}
    e2b = {im["id"]: im for im in json.loads((ANALYSIS / "e2b_tier_width.json").read_text(encoding="utf-8"))["images"]}
    mine = {(r["name"], r["layout"]): r for r in validation["items"]}
    detail = []
    ncmp = 0
    for name in ("win_img0", "win_img28", "win_img50"):
        for layout in ("rgb24", "i420"):
            key = f"real/{name}/{layout}"
            r = mine[(name, layout)]
            # E2 baseline
            a = e2[key]["totals"]
            b = r["baseline"]
            for fld, av, bv in (
                ("E2.bytes", a["bytes_total"], b["bytes"]),
                ("E2.bpp", a["bpp"], b["bpp"]),
                ("E2.full_blocks", a["full_blocks"], b["full_blocks"]),
                ("E2.tail_samples", a["tail_samples"], b["tail_samples"]),
            ):
                ncmp += 1
                if (abs(av - bv) > 1e-7 * max(1.0, abs(av), abs(bv))):
                    detail.append(f"{key} {fld}: {av} != {bv}")
            for m in ("RUN", "DIFF2", "DIFF4", "RAW"):
                ncmp += 1
                if a["modes"][m] != b["modes"][m]:
                    detail.append(f"{key} E2.mode {m}: {a['modes'][m]} != {b['modes'][m]}")
            # residual aggregate from E2 components
            comps = e2[key]["components"]
            tot_s = sum(c["residual"]["samples"] for c in comps)
            agg = {
                "samples": tot_s,
                "zero_share": sum(c["residual"]["zero_share"] * c["residual"]["samples"] for c in comps) / tot_s,
                "mean_abs": sum(c["residual"]["mean_abs"] * c["residual"]["samples"] for c in comps) / tot_s,
                "in_diff2_sample_share": sum(c["residual"]["in_diff2_sample_share"] * c["residual"]["samples"] for c in comps) / tot_s,
                "in_diff4_sample_share": sum(c["residual"]["in_diff4_sample_share"] * c["residual"]["samples"] for c in comps) / tot_s,
            }
            for fld, av in agg.items():
                bv = r["residual"][fld]
                ncmp += 1
                if not near(av, bv, 1e-7):
                    detail.append(f"{key} residual.{fld}: {av} != {bv}")
            # E1 QOI/QOY
            if layout == "rgb24":
                a1 = e1[key]["qoi"]
                b1 = r["qoi"]
                for fld, av, bv in (("QOI.total_bytes", a1["total_bytes"], b1["total_bytes"]),
                                    ("QOI.total_bpp", a1["total_bpp"], b1["total_bpp"])):
                    ncmp += 1
                    if abs(av - bv) > 1e-7 * max(1.0, abs(av), abs(bv)):
                        detail.append(f"{key} {fld}: {av} != {bv}")
                for m in ("RUN", "INDEX", "DIFF", "LUMA", "RGB", "RGBA"):
                    ncmp += 1
                    if a1["chunks"][m] != b1["chunks"][m]:
                        detail.append(f"{key} QOI.chunks[{m}]: {a1['chunks'][m]} != {b1['chunks'][m]}")
            else:
                a1 = e1[key]["qoy"]
                b1 = r["qoy"]
                for fld, av, bv in (("QOY.total_bytes", a1["total_bytes"], b1["total_bytes"]),
                                    ("QOY.total_bpp", a1["total_bpp"], b1["total_bpp"])):
                    ncmp += 1
                    if abs(av - bv) > 1e-7 * max(1.0, abs(av), abs(bv)):
                        detail.append(f"{key} {fld}: {av} != {bv}")
            # E2b variants
            vmap = {"only4_raw": "4_only", "two_four_raw": "2_4", "tiers_2_3_4_5_6_raw": "2_3_4_5_6",
                    "tiers_2_to_7_raw": "2_3_4_5_6_7"}
            for vk, mk in vmap.items():
                av = e2b[key]["totals"]["variants"][vk]
                bv = r["tiers"][mk]
                ncmp += 1
                if av["bytes"] != bv["bytes"]:
                    detail.append(f"{key} E2b {vk}.bytes: {av['bytes']} != {bv['bytes']}")
                for m in ("RUN", "T2", "T3", "T4", "T5", "T6", "T7", "RAW"):
                    ncmp += 1
                    if av["tier_blocks"][m] != bv["blocks"][m]:
                        detail.append(f"{key} E2b {vk}.{m}: {av['tier_blocks'][m]} != {bv['blocks'][m]}")
    add(f"existing stats_tool match on win_img0/win_img28/win_img50 (rgb24+i420): {ncmp} comparisons", "; ".join(detail[:15]))

    passed = all(c["ok"] for c in checks)
    out = {
        "passed": passed,
        "check_count": len(checks),
        "comparison_count_against_existing_stats_tool": ncmp,
        "reference_files": {
            "e1": "research/qoi-next/analysis/results/e1_pixel_vs_block.json",
            "e2": "research/qoi-next/analysis/results/e2_residuals_and_blocks.json",
            "e2b": "research/qoi-next/analysis/results/e2b_tier_width.json",
        },
        "checks": checks,
    }
    (RESULTS / "verification.json").write_text(json.dumps(out, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(f"[verify] passed={passed} checks={len(checks)} comparisons={ncmp}")
    for c in checks:
        print(f"[verify] {'OK ' if c['ok'] else 'FAIL'} {c['name']}")
        if not c["ok"]:
            print("        " + c["detail"])
    if not passed:
        sys.exit(1)


if __name__ == "__main__":
    main()