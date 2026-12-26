#!/usr/bin/env python3
"""Materialize all 105 actual QNRG v1 RGB24 streams under ignored bin/ using the
released CLI, and write a SHA-256 manifest for independent parsing/auditing.

Usage:
  python3 research/qoi-next/rgb8/dump_streams.py \
    --rgb-csv bin/qoi-next-research/review-rate7/rgb.csv \
    --streams-csv research/qoi-next/rate8/results/streams.csv \
    --holdout-csv research/qoi-next/rate8/results/holdout_actual.csv \
    --raw-dir bin/qoi-next-research/data/round6/raw \
    --raw-dir bin/qoi-next-research/data/round7/raw \
    --cli bin/qoi-next-research/build-rgb8/rgb8_cli \
    --out-dir bin/qoi-next-research/build-rgb8/streams_rgb24
"""
import argparse
import csv
import hashlib
import json
import os
import subprocess
import sys


def read_csv(path):
    with open(path, "r", encoding="utf-8", newline="") as f:
        return list(csv.DictReader(f))


def family_of(id_):
    end = len(id_)
    while end > 0 and id_[-1].isdigit():
        end -= 1
    return id_[:end] if False else id_[:end]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--rgb-csv", required=True)
    ap.add_argument("--streams-csv", required=True)
    ap.add_argument("--holdout-csv", required=True)
    ap.add_argument("--raw-dir", action="append", required=True)
    ap.add_argument("--cli", required=True)
    ap.add_argument("--out-dir", required=True)
    args = ap.parse_args()
    os.makedirs(args.out_dir, exist_ok=True)

    rgb_rows = read_csv(args.rgb_csv)
    assert len(rgb_rows) == 105, len(rgb_rows)
    meta = {}
    for path, split in [(args.streams_csv, "main"), (args.holdout_csv, "holdout")]:
        for r in read_csv(path):
            if r.get("layout") != "rgb24":
                continue
            id_ = r.get("item") or r.get("id")
            meta[id_] = (split, int(r["width"]), int(r["height"]))

    raws = {}
    for root in args.raw_dir:
        for dirpath, _dirs, files in os.walk(root):
            for name in files:
                if name.endswith("_rgb24.raw"):
                    raws[name[:-len("_rgb24.raw")]] = os.path.join(dirpath, name)
    assert len(raws) == 105, len(raws)

    manifest = []
    total = 0
    for r in rgb_rows:
        id_ = r["id"]
        split, w, h = meta[id_]
        raw = raws[id_]
        out_path = os.path.join(args.out_dir, id_ + ".rgb8")
        cp = subprocess.run([args.cli, "encode", str(w), str(h), raw, out_path],
                            check=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        info = json.loads(cp.stdout.strip().splitlines()[-1])
        assert info["ok"] is True, (id_, info)
        size = os.path.getsize(out_path)
        target = int(r["maskUp"])
        assert size == int(info["total_bytes"]) == target, (id_, size, info["total_bytes"], target)
        hsh = hashlib.sha256()
        with open(out_path, "rb") as f:
            while True:
                chunk = f.read(1 << 20)
                if not chunk:
                    break
                hsh.update(chunk)
        digest = hsh.hexdigest()
        rel = id_ + ".rgb8"
        manifest.append({
            "id": id_, "split": split, "family": r["id"].rstrip("0123456789"),
            "width": w, "height": h, "raw_bytes": int(info["raw_bytes"]),
            "actual_bytes": size, "maskup_bytes": target, "payload_bits": int(info["payload_bits"]),
            "payload_crc32": info["payload_crc32"], "header_crc32": "",
            "sha256": digest, "relative_path": rel,
        })
        total += size
        if len(manifest) % 10 == 0:
            print(f"[dump] {len(manifest)}/105", flush=True)

    with open(os.path.join(args.out_dir, "manifest.csv"), "w", encoding="utf-8", newline="") as f:
        wtr = csv.DictWriter(f, fieldnames=list(manifest[0].keys()))
        wtr.writeheader()
        wtr.writerows(manifest)
    with open(os.path.join(args.out_dir, "sha256sums.txt"), "w", encoding="utf-8", newline="\n") as f:
        for m in manifest:
            f.write(f"{m['sha256']}  {m['relative_path']}\n")
    print(f"streams={len(manifest)} total_bytes={total} manifest={os.path.join(args.out_dir, 'manifest.csv')} sha256={os.path.join(args.out_dir, 'sha256sums.txt')}")


if __name__ == "__main__":
    main()
