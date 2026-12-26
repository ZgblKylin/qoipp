#!/usr/bin/env python3
"""Write SHA-256 manifest for already materialized actual RGB8 streams.

Reads a rgb.csv (id + maskUp columns), a stream directory containing <id>.rgb8,
checks each file size equals maskUp, computes SHA-256 and writes manifest.csv
plus sha256sums.txt (relative file names).
"""
import argparse
import csv
import hashlib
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
    ap.add_argument("--rgb-csv", required=True)
    ap.add_argument("--stream-dir", required=True)
    ap.add_argument("--out-csv", default="")
    ap.add_argument("--sha-out", default="")
    args = ap.parse_args()
    rows = read_csv(args.rgb_csv)
    manifest = []
    total = 0
    for r in rows:
        id_ = r["id"]
        path = os.path.join(args.stream_dir, id_ + ".rgb8")
        assert os.path.exists(path), path
        size = os.path.getsize(path)
        maskup = int(r["maskUp"])
        assert size == maskup, (id_, size, maskup)
        digest = sha256_file(path)
        manifest.append({"id": id_, "family": id_.rstrip("0123456789"), "actual_bytes": size,
                         "maskup_bytes": maskup, "sha256": digest, "relative_path": id_ + ".rgb8"})
        total += size
    out_csv = args.out_csv or os.path.join(args.stream_dir, "manifest.csv")
    sha_out = args.sha_out or os.path.join(args.stream_dir, "sha256sums.txt")
    with open(out_csv, "w", encoding="utf-8", newline="") as f:
        wr = csv.DictWriter(f, fieldnames=list(manifest[0].keys()))
        wr.writeheader(); wr.writerows(manifest)
    with open(sha_out, "w", encoding="utf-8", newline="\n") as f:
        for m in manifest:
            f.write(f"{m['sha256']}  {m['relative_path']}\n")
    print(f"manifest_rows={len(manifest)} total_bytes={total} out_csv={out_csv} sha256={sha_out}")


if __name__ == "__main__":
    main()
