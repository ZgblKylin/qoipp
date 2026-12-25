#!/usr/bin/env python3
"""Build research/qoi-next/alpha/items_alpha.tsv from the round-3 manifest.

Pure standard library (no numpy) so it runs in the WSL python3 used by
run_all.sh as well as Windows Python.

Reads (read-only):
  bin/qoi-next-research/data/round3/manifest.json
  bin/qoi-next-research/data/round3/<item>/{rgba32,rgb24,i420,nv12}.raw
  research/qoi-next/corpus/results/baseline.csv   (QOI RGBA32 / RGB24 and QOY I420 sizes)

Writes:
  research/qoi-next/alpha/items_alpha.tsv

Columns are tab-separated.  Paths are relative to the repository root.  Alpha
statistics are computed from rgba32.raw (straight alpha as stored by the
corpus builder).  The TSV is consumed by alpha_codec_test --items, alpha_bench
and summarize_alpha.py.
"""
import csv
import json
import os

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
MANIFEST = os.path.join(ROOT, "bin", "qoi-next-research", "data", "round3", "manifest.json")
BASELINE = os.path.join(ROOT, "research", "qoi-next", "corpus", "results", "baseline.csv")
OUT = os.path.join(HERE, "items_alpha.tsv")

COLUMNS = [
    "name", "group", "category", "width", "height", "pixels",
    "rgba32", "rgb24", "i420", "nv12",
    "qoi_rgba_bytes", "qoi_rgba_bpp",
    "qoi_rgb24_bytes", "qoi_rgb24_bpp",
    "qoy_i420_bytes", "qoy_i420_bpp",
    "alpha_zero_pct", "alpha_full_pct", "alpha_partial_pct", "alpha_unique",
    "alpha_mean_abs_dh", "alpha_mean_abs_dv",
]


def rel(path):
    return os.path.relpath(path, ROOT).replace(os.sep, "/")


def alpha_stats(rgba_path, w, h):
    with open(rgba_path, "rb") as f:
        data = f.read()
    if len(data) != w * h * 4:
        raise SystemExit("unexpected rgba32 size: " + rgba_path)
    a = data[3::4]
    px = w * h
    nz = a.count(0)
    nf = a.count(255)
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
        "zero": 100.0 * nz / px,
        "full": 100.0 * nf / px,
        "partial": 100.0 * (px - nz - nf) / px,
        "unique": len(set(a)),
        "dh": dh / (h * (w - 1)) if w > 1 else 0.0,
        "dv": dv / ((h - 1) * w) if h > 1 else 0.0,
    }


def main():
    with open(MANIFEST, "r", encoding="utf-8") as f:
        manifest = json.load(f)
    base = {}
    with open(BASELINE, "r", encoding="utf-8", newline="") as f:
        for row in csv.DictReader(f):
            base[(row["name"], row["layout"])] = row

    alpha_items = [it for it in manifest["items"] if it.get("has_alpha")]
    rows = []
    for it in alpha_items:
        w, h = int(it["width"]), int(it["height"])
        px = w * h
        files = {k: os.path.join(ROOT, v["path"]) for k, v in it["files"].items()}
        for k in ("rgba32", "rgb24", "i420", "nv12"):
            if not os.path.exists(files[k]):
                raise SystemExit("missing raw: " + files[k])
        st = alpha_stats(files["rgba32"], w, h)
        b_rgba = base[(it["name"], "rgba32")]
        b_rgb = base[(it["name"], "rgb24")]
        b_i420 = base[(it["name"], "i420")]
        rows.append({
            "name": it["name"], "group": it["group"], "category": it["category"],
            "width": w, "height": h, "pixels": px,
            "rgba32": rel(files["rgba32"]), "rgb24": rel(files["rgb24"]),
            "i420": rel(files["i420"]), "nv12": rel(files["nv12"]),
            "qoi_rgba_bytes": b_rgba["codec_bytes"], "qoi_rgba_bpp": b_rgba["codec_bpp"],
            "qoi_rgb24_bytes": b_rgb["codec_bytes"], "qoi_rgb24_bpp": b_rgb["codec_bpp"],
            "qoy_i420_bytes": b_i420["codec_bytes"], "qoy_i420_bpp": b_i420["codec_bpp"],
            "alpha_zero_pct": "%.4f" % st["zero"],
            "alpha_full_pct": "%.4f" % st["full"],
            "alpha_partial_pct": "%.4f" % st["partial"],
            "alpha_unique": st["unique"],
            "alpha_mean_abs_dh": "%.4f" % st["dh"],
            "alpha_mean_abs_dv": "%.4f" % st["dv"],
        })

    with open(OUT, "w", encoding="utf-8", newline="") as f:
        wtr = csv.DictWriter(f, fieldnames=COLUMNS, delimiter="\t", lineterminator="\n")
        wtr.writeheader()
        for r in rows:
            wtr.writerow(r)
    print("wrote", OUT, "items=", len(rows), "pixels=", sum(r["pixels"] for r in rows))
    for r in rows:
        print("  %-26s %4dx%-4d px=%-8d zero=%6.2f%% full=%6.2f%% partial=%6.2f%% uniq=%3d qoi_rgba=%8s bpp=%6s" % (
            r["name"], r["width"], r["height"], r["pixels"], float(r["alpha_zero_pct"]),
            float(r["alpha_full_pct"]), float(r["alpha_partial_pct"]), r["alpha_unique"],
            r["qoi_rgba_bytes"], r["qoi_rgba_bpp"]))


if __name__ == "__main__":
    main()
