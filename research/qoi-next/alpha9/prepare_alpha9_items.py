#!/usr/bin/env python3
"""Build research/qoi-next/alpha9/items_alpha9.tsv for the three alpha9 datasets.

Sets (all raw files live under ignored bin/; anonymous ids for new holdouts):
  legacy15       - the old round-3 alpha corpus rebuilt byte-exactly into
                   bin/qoi-next-research/build-alpha9/round3_alpha_rebuild/
                   (8 real Windows system assets + 7 synthetic fixtures; stats
                   already verified 15/15 against research/qoi-next/alpha/items_alpha.tsv)
  round8_alpha   - the 3 real alpha-varying items of round8 (r8win00 CUA window
                   PNG, r8game09/r8game11 game screenshots); rgba32.raw from the
                   original source PNG, YUVA = round8 i420.raw (flattened RGB24
                   derived) + A, matching the legacy YUVA construction.
  round9_holdout - 27 new real transparent PNGs from round8-holdout's alpha9 set
                   (bin/qoi-next-research/data/round9/alpha9_manifest.json);
                   RGBA32 and YUVA420P raw are provided by that workflow
                   (YUV from straight RGB, A full resolution; same YUV prefix as i420).

Run on Windows Python (Pillow/numpy available) from any directory.
Writes only bin/qoi-next-research/build-alpha9/round8_alpha/* and items_alpha9.tsv.
"""
from __future__ import annotations

import csv
import json
import os
from pathlib import Path

import numpy as np
from PIL import Image

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
BUILD = ROOT / "bin/qoi-next-research/build-alpha9"
LEGACY_MAN = BUILD / "round3_alpha_rebuild/manifest.json"
OLD_TSV = ROOT / "research/qoi-next/alpha/items_alpha.tsv"
R8_MAN = ROOT / "bin/qoi-next-research/data/round8/manifest.json"
R8_STREAMS = ROOT / "bin/qoi-next-research/data/round8/streams.tsv"
R9_MAN = ROOT / "bin/qoi-next-research/data/round9/alpha9_manifest.json"
OUT = HERE / "items_alpha9.tsv"
COLUMNS = ["id", "name", "set", "group", "category", "source_kind", "real_or_synthetic",
           "width", "height", "pixels", "alpha_min", "alpha_max", "alpha_unique",
           "alpha_zero_pct", "alpha_full_pct", "alpha_partial_pct",
           "rgba32", "yuva420p", "i420", "rgb24", "legacy_qoi_rgba_bytes"]


def rel(p):
    return os.path.relpath(str(p), ROOT).replace(os.sep, "/")


def alpha_stats(rgba: bytes, w: int, h: int):
    a = rgba[3::4]
    n = w * h
    zero = a.count(0)
    full = a.count(255)
    dh = 0
    for y in range(h):
        row = a[y * w:(y + 1) * w]
        prev = row[0]
        for i in range(1, w):
            cur = row[i]
            dh += cur - prev if cur >= prev else prev - cur
            prev = cur
    dv = 0
    for y in range(1, h):
        row = a[y * w:(y + 1) * w]
        prevrow = a[(y - 1) * w:y * w]
        for i in range(w):
            cur = row[i]
            prev = prevrow[i]
            dv += cur - prev if cur >= prev else prev - cur
    return {
        "min": min(a), "max": max(a), "unique": len(set(a)),
        "zero_pct": 100.0 * zero / n, "full_pct": 100.0 * full / n,
        "partial_pct": 100.0 * (n - zero - full) / n,
        "mean_abs_dh": dh / (h * (w - 1)) if w > 1 else 0.0,
        "mean_abs_dv": dv / ((h - 1) * w) if h > 1 else 0.0,
    }


def main():
    old = {}
    with open(OLD_TSV, "r", encoding="utf-8", newline="") as f:
        for r in csv.DictReader(f, delimiter="\t"):
            old[r["name"]] = r
    rows = []

    # ---- legacy15 ----
    lm = json.load(open(LEGACY_MAN, encoding="utf-8"))
    for it in lm["items"]:
        nm = it["name"]
        a = it["alpha"]
        rows.append({
            "id": nm, "name": nm, "set": "legacy15", "group": it["group"], "category": it["category"],
            "source_kind": it["source_kind"],
            "real_or_synthetic": "synthetic" if it["group"] == "synthetic" else "real",
            "width": it["width"], "height": it["height"], "pixels": it["pixels"],
            "alpha_min": it["alpha_min"], "alpha_max": it["alpha_max"], "alpha_unique": a["alpha_unique"],
            "alpha_zero_pct": round(a["alpha_zero_pct"], 4), "alpha_full_pct": round(a["alpha_full_pct"], 4),
            "alpha_partial_pct": round(a["alpha_partial_pct"], 4),
            "rgba32": rel(BUILD / "round3_alpha_rebuild" / nm / "rgba32.raw"),
            "yuva420p": rel(BUILD / "round3_alpha_rebuild" / nm / "yuva420p.raw"),
            "i420": rel(BUILD / "round3_alpha_rebuild" / nm / "i420.raw"),
            "rgb24": rel(BUILD / "round3_alpha_rebuild" / nm / "rgb24.raw"),
            "legacy_qoi_rgba_bytes": old.get(nm, {}).get("qoi_rgba_bytes", ""),
        })

    # ---- round8_alpha (3 real alpha-varying items) ----
    rm = json.load(open(R8_MAN, encoding="utf-8"))
    r8raw = {}
    with open(R8_STREAMS, "r", encoding="utf-8", newline="") as f:
        for r in csv.DictReader(f, delimiter="\t"):
            r8raw[(r["id"], r["layout"])] = r["raw_path"]
    for it in rm["items"]:
        if not it.get("alpha_varying"):
            continue
        nm = it["id"]
        w, h = int(it["width"]), int(it["height"])
        src = Path(it["source"]["path"])
        img = Image.open(src)
        img.load()
        rgba = np.asarray(img.convert("RGBA"), dtype=np.uint8).tobytes()
        if len(rgba) != w * h * 4:
            raise SystemExit("round8 rgba size mismatch " + nm)
        i420_path = ROOT / r8raw[(nm, "i420")]
        i420 = i420_path.read_bytes()
        a = rgba[3::4]
        outd = BUILD / "round8_alpha" / nm
        outd.mkdir(parents=True, exist_ok=True)
        (outd / "rgba32.raw").write_bytes(rgba)
        (outd / "i420.raw").write_bytes(i420)
        (outd / "yuva420p.raw").write_bytes(i420 + a)
        st = alpha_stats(rgba, w, h)
        rows.append({
            "id": nm, "name": nm, "set": "round8_alpha", "group": it["group"], "category": it["category"],
            "source_kind": it["source"]["kind"], "real_or_synthetic": "real",
            "width": w, "height": h, "pixels": w * h,
            "alpha_min": st["min"], "alpha_max": st["max"], "alpha_unique": st["unique"],
            "alpha_zero_pct": round(st["zero_pct"], 4), "alpha_full_pct": round(st["full_pct"], 4),
            "alpha_partial_pct": round(st["partial_pct"], 4),
            "rgba32": rel(outd / "rgba32.raw"), "yuva420p": rel(outd / "yuva420p.raw"),
            "i420": rel(outd / "i420.raw"), "rgb24": r8raw.get((nm, "rgb24"), ""),
            "legacy_qoi_rgba_bytes": "",
        })

    # ---- round9_holdout (27 new real alpha items) ----
    nm9 = json.load(open(R9_MAN, encoding="utf-8"))
    for it in nm9["items"]:
        nm = it["id"]
        a = it["alpha"]
        rows.append({
            "id": nm, "name": nm, "set": "round9_holdout", "group": it["group"], "category": it["category"],
            "source_kind": it.get("source_kind", ""), "real_or_synthetic": "real",
            "width": it["width"], "height": it["height"], "pixels": it["pixels"],
            "alpha_min": a["min"], "alpha_max": a["max"], "alpha_unique": a["unique"],
            "alpha_zero_pct": round(a["zero_pct"], 4), "alpha_full_pct": round(a["full_pct"], 4),
            "alpha_partial_pct": round(a["partial_pct"], 4),
            "rgba32": it["raw"]["rgba32"], "yuva420p": it["raw"]["yuva420p"],
            "i420": it["raw"].get("i420", ""), "rgb24": it["raw"].get("rgb24", ""),
            "legacy_qoi_rgba_bytes": "",
        })

    with open(OUT, "w", encoding="utf-8", newline="") as f:
        w = csv.DictWriter(f, fieldnames=COLUMNS, delimiter="\t", lineterminator="\n")
        w.writeheader()
        for r in rows:
            w.writerow(r)
    from collections import Counter
    c = Counter(r["set"] for r in rows)
    print("wrote", OUT, "items=", len(rows), "sets=", dict(c), "pixels=", sum(r["pixels"] for r in rows))
    # verify all raw exist and sizes
    for r in rows:
        W, H = int(r["width"]), int(r["height"])
        cw, ch = (W + 1) // 2, (H + 1) // 2
        assert (ROOT / r["rgba32"]).stat().st_size == W * H * 4, r["id"]
        assert (ROOT / r["yuva420p"]).stat().st_size == W * H + 2 * cw * ch + W * H, r["id"]
    print("raw sizes ok")


if __name__ == "__main__":
    main()
