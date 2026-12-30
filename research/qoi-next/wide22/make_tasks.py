#!/usr/bin/env python3
"""Generate the 449-task TSV used by monotonic444_ref21 from bin/data/manifest.csv.

Same selection/format as c99ref21_yuv/derive_422.py (raw rows rgb24 292 + rgba32 157).
Writes only to ignored bin/qoi-next-research/build-wide22/derive_tasks.tsv.
"""
import csv
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
B = ROOT / "bin/qoi-next-research/build-wide22"


def main():
    rows = []
    with open(ROOT / "bin/data/manifest.csv", encoding="utf-8-sig", newline="") as f:
        for r in csv.DictReader(f):
            if r["kind"] == "raw" and r["layout"] in ("rgb24", "rgba32"):
                rows.append(r)
    if len(rows) != 449:
        print(f"expected 449 rgb24+rgba32 raw rows, got {len(rows)}", file=sys.stderr)
        return 1
    B.mkdir(parents=True, exist_ok=True)
    out = B / "derive_tasks.tsv"
    with out.open("w", encoding="utf-8", newline="\n") as f:
        f.write("id\tsrc_path\tlayout\tw\th\n")
        for r in rows:
            did = r["item_id"] + "__" + r["layout"]
            src = (ROOT / "bin/data" / r["path"]).resolve().relative_to(ROOT).as_posix()
            f.write(f"{did}\t{src}\t{r['layout']}\t{r['width']}\t{r['height']}\n")
    print(f"wrote {out.relative_to(ROOT).as_posix()} rows={len(rows)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
