#!/usr/bin/env python3
"""Validate the fixed bench-rounds manifests: layout, raw path, byte size, SHA-256."""
import argparse
import csv
import hashlib
import sys
from pathlib import Path

MANIFESTS = [
    ("rgb_main.tsv", "rgb24", 7),
    ("rgba_main.tsv", "rgba32", 7),
    ("i420_main.tsv", "i420", 8),
    ("yuva_main.tsv", "yuva420p", 7),
]


def expected_raw(layout, w, h):
    cw, ch = (w + 1) // 2, (h + 1) // 2
    if layout == "rgb24":
        return w * h * 3
    if layout == "rgba32":
        return w * h * 4
    if layout == "i420":
        return w * h + 2 * cw * ch
    if layout == "yuva420p":
        return 2 * w * h + 2 * cw * ch
    raise ValueError(layout)


def sha256_file(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        while True:
            chunk = f.read(1 << 20)
            if not chunk:
                break
            h.update(chunk)
    return h.hexdigest()


def main():
    script = Path(__file__).resolve()
    default_manifests = script.parent.parent / "manifests"
    default_root = script.parents[4]
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--manifests", default=str(default_manifests), help="manifest directory")
    ap.add_argument("--repo-root", default=str(default_root), help="base for relative raw_path")
    ap.add_argument("--expect-total", type=int, default=29,
                    help="expected total item count (0 disables count checks); default 29")
    args = ap.parse_args()

    manifests = Path(args.manifests)
    root = Path(args.repo_root)
    errors = []
    total_items = 0
    total_raw = 0
    for fname, layout, expected_items in MANIFESTS:
        path = manifests / fname
        if not path.is_file():
            errors.append(f"missing manifest: {path}")
            continue
        with open(path, encoding="utf-8-sig", newline="") as f:
            reader = csv.DictReader(f, delimiter="\t")
            required = {"id", "layout", "width", "height", "raw_path", "raw_bytes", "raw_sha256"}
            missing = required - set(reader.fieldnames or [])
            if missing:
                errors.append(f"{path}: missing columns {sorted(missing)}")
                continue
            n = 0
            raw_sum = 0
            seen = set()
            for line_no, row in enumerate(reader, start=2):
                n += 1
                iid = (row.get("id") or "").strip()
                where = f"{path.name}:{line_no} ({iid})"
                if not iid:
                    errors.append(f"{where}: empty id")
                    continue
                if iid in seen:
                    errors.append(f"{where}: duplicate id")
                seen.add(iid)
                if row.get("layout") != layout:
                    errors.append(f"{where}: layout {row.get('layout')!r} != {layout!r}")
                try:
                    w = int(row["width"])
                    h = int(row["height"])
                    raw_bytes = int(row["raw_bytes"])
                except (TypeError, ValueError):
                    errors.append(f"{where}: bad width/height/raw_bytes")
                    continue
                expect = expected_raw(layout, w, h)
                if raw_bytes != expect:
                    errors.append(f"{where}: raw_bytes {raw_bytes} != layout size {expect}")
                raw_path = Path(row["raw_path"])
                if not raw_path.is_absolute():
                    raw_path = root / raw_path
                if not raw_path.is_file():
                    errors.append(f"{where}: missing raw file {raw_path}")
                    continue
                actual_size = raw_path.stat().st_size
                if actual_size != raw_bytes:
                    errors.append(f"{where}: file size {actual_size} != raw_bytes {raw_bytes}")
                got_sha = sha256_file(raw_path)
                want_sha = (row.get("raw_sha256") or "").strip().lower()
                if got_sha != want_sha:
                    errors.append(f"{where}: SHA-256 {got_sha} != manifest {want_sha}")
                raw_sum += raw_bytes
            if args.expect_total and n != expected_items:
                errors.append(f"{path}: item count {n} != expected {expected_items}")
            total_items += n
            total_raw += raw_sum
            print(f"{fname}: layout={layout} items={n} raw_bytes={raw_sum}")
    if args.expect_total and total_items != args.expect_total:
        errors.append(f"total item count {total_items} != expected {args.expect_total}")
    if errors:
        for e in errors:
            print(f"ERROR: {e}", file=sys.stderr)
        print(f"manifest check FAILED: {len(errors)} error(s)", file=sys.stderr)
        return 1
    print(f"manifest check OK: items={total_items} raw_bytes={total_raw}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
