#!/usr/bin/env python3
"""Convert codec_compare Markdown tables into CSV (one row per scenario/implementation)."""
import csv
import re
import sys
from pathlib import Path

def convert(src: Path, dst: Path) -> int:
    section = ""
    header = None
    rows = []
    for line in src.read_text(encoding="utf-8").splitlines():
        if line.startswith("## "):
            section = line[3:].strip()
            header = None
            continue
        if not line.startswith("|"):
            continue
        cells = [c.strip() for c in line.strip().strip("|").split("|")]
        if not cells or cells[0] == "场景":
            header = cells
            continue
        if header is None or set("".join(cells)) <= set("-: "):
            continue
        if len(cells) != len(header):
            continue
        rows.append([section] + cells)
    if not rows:
        return 0
    dst.parent.mkdir(parents=True, exist_ok=True)
    with dst.open("w", newline="", encoding="utf-8") as f:
        w = csv.writer(f)
        w.writerow(["codec"] + header)
        w.writerows(rows)
    return len(rows)

def main() -> int:
    if len(sys.argv) < 3:
        print("usage: md_to_csv.py REPORT.md OUT.csv", file=sys.stderr)
        return 2
    n = convert(Path(sys.argv[1]), Path(sys.argv[2]))
    print(f"{sys.argv[2]}: {n} rows")
    return 0 if n else 1

if __name__ == "__main__":
    raise SystemExit(main())
