"""Emit compare.c input on stdout. No conversion, no file writes."""
import argparse
import csv
from pathlib import Path

parser = argparse.ArgumentParser()
parser.add_argument("root", type=Path, nargs="?", default=Path("bin/data"))
parser.add_argument("--split", choices=("all", "dev", "rest"), default="all")
args = parser.parse_args()
seen = {}
with (args.root / "manifest.csv").open(encoding="utf-8-sig", newline="") as fh:
    for row in csv.DictReader(fh):
        if row["kind"] != "raw" or row["layout"] == "alpha":
            continue
        key = row["category"], row["layout"]
        index = seen.get(key, 0)
        seen[key] = index + 1
        dev = index % 13 == 0
        if args.split != "all" and (args.split == "dev") != dev:
            continue
        path = args.root / row["path"]
        print(row["item_id"], row["category"], row["layout"], row["width"], row["height"], path)
