#!/usr/bin/env python3
"""Prepare round-8 (new 59-item holdout) inputs for rgb8_measure/rgb8_ref.

Reads evidence CSVs and ignored raw files, verifies each raw RGB24 size and
SHA-256 against dataset_items.csv, and writes synthetic CSV manifests under
the ignored build directory.  Does not modify holdout evidence.
"""
import argparse
import csv
import hashlib
import json
import os


def read_csv(path):
    with open(path, "r", encoding="utf-8", newline="") as f:
        return list(csv.DictReader(f))


def sha256_file(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        while True:
            b = f.read(1 << 20)
            if not b:
                break
            h.update(b)
    return h.hexdigest()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--dataset", required=True)
    ap.add_argument("--baseline", required=True)
    ap.add_argument("--est", required=True)
    ap.add_argument("--raw-dir", required=True)
    ap.add_argument("--out-dir", required=True)
    args = ap.parse_args()
    os.makedirs(args.out_dir, exist_ok=True)
    ds = read_csv(args.dataset)
    base = [r for r in read_csv(args.baseline) if r.get("layout") == "rgb24"]
    est = [r for r in read_csv(args.est) if r.get("layout") == "rgb24"]
    assert len(ds) == 59, len(ds)
    assert len(base) == 59, len(base)
    assert len(est) == 59, len(est)
    base_by = {r["id"]: r for r in base}
    est_by = {r["id"]: r for r in est}
    raw_paths = {}
    for dirpath, _dirs, files in os.walk(args.raw_dir):
        for name in files:
            if name.endswith("_rgb24.raw"):
                raw_paths[name[:-len("_rgb24.raw")]] = os.path.join(dirpath, name)
    assert set(raw_paths) == {r["id"] for r in ds}, "raw id set mismatch"
    assert set(base_by) == set(est_by) == {r["id"] for r in ds}, "baseline/est id set mismatch"

    out_rgb = os.path.join(args.out_dir, "round8_rgb.csv")
    out_meta = os.path.join(args.out_dir, "round8_meta.csv")
    out_raw_manifest = os.path.join(args.out_dir, "round8_raw_manifest.csv")
    rows_rgb = []
    rows_meta = []
    rows_raw = []
    total_raw = 0
    total_ref = 0
    total_maskup = 0
    wins = 0
    for r in ds:
        id_ = r["id"]
        w, h, px = int(r["width"]), int(r["height"]), int(r["pixels"])
        rb = int(r["rgb24_bytes"])
        assert px == w * h and rb == px * 3, (id_, px, w * h, rb, px * 3)
        br = base_by[id_]
        er = est_by[id_]
        assert int(br["width"]) == w and int(br["height"]) == h and int(br["pixels"]) == px, id_
        assert int(er["width"]) == w and int(er["height"]) == h and int(er["pixels"]) == px, id_
        ref = int(br["bytes"])
        est_maskup = er.get("rgb_maskUp", "")
        assert est_maskup not in (None, ""), ("missing rgb_maskUp", id_)
        maskup = int(est_maskup)
        path = raw_paths[id_]
        size = os.path.getsize(path)
        assert size == rb, (id_, "raw size", size, rb)
        digest = sha256_file(path)
        assert digest == r["rgb24_sha256"], (id_, "raw sha256 mismatch", digest, r["rgb24_sha256"])
        family = id_.rstrip("0123456789")
        rows_rgb.append({"id": id_, "px": px, "ref": ref, "maskUp": maskup,
                         "category": r["category"], "group": r["group"], "family": family})
        rows_meta.append({"item": id_, "layout": "rgb24", "width": w, "height": h,
                          "category": r["category"], "group": r["group"], "bucket": r["group"]})
        rows_raw.append({"id": id_, "family": family, "category": r["category"], "group": r["group"],
                         "width": w, "height": h, "pixels": px, "rgb24_bytes": rb,
                         "rgb24_sha256": digest, "path": os.path.relpath(path)})
        total_raw += rb
        total_ref += ref
        total_maskup += maskup
        if maskup < ref:
            wins += 1
    with open(out_rgb, "w", encoding="utf-8", newline="") as f:
        wr = csv.DictWriter(f, fieldnames=list(rows_rgb[0].keys()))
        wr.writeheader(); wr.writerows(rows_rgb)
    with open(out_meta, "w", encoding="utf-8", newline="") as f:
        wr = csv.DictWriter(f, fieldnames=list(rows_meta[0].keys()))
        wr.writeheader(); wr.writerows(rows_meta)
    with open(out_raw_manifest, "w", encoding="utf-8", newline="") as f:
        wr = csv.DictWriter(f, fieldnames=list(rows_raw[0].keys()))
        wr.writeheader(); wr.writerows(rows_raw)
    print(f"round8_items={len(ds)} raw_bytes={total_raw} raw_sha256_ok={len(ds)} est_maskup_total={total_maskup} upstream_total={total_ref} est_wins_vs_ref={wins}")
    print(f"wrote {out_rgb} {out_meta} {out_raw_manifest}")


if __name__ == "__main__":
    main()
