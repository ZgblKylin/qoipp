#!/usr/bin/env python3
"""Emit the opaque-corpus item list (22 of 37 items) for encoder_bench.

Reads the canonical round-3 inventory CSV and the rebuilt data/round3 tree;
writes only the requested TSV under bin/qoi-next-research/build-encoder-bench/.
"""
import argparse
import csv
import os
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
LAYOUTS = ("rgb24", "i420", "nv12")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--inventory', default=str(ROOT / 'research/qoi-next/corpus/results/inventory.csv'))
    ap.add_argument('--data', default=str(ROOT / 'bin/qoi-next-research/data/round3'))
    ap.add_argument('--out', default=str(ROOT / 'bin/qoi-next-research/build-encoder-bench/items.tsv'))
    args = ap.parse_args()
    rows = list(csv.DictReader(open(args.inventory, encoding='utf-8')))
    if len(rows) != 37:
        raise SystemExit(f'expected 37 inventory rows, got {len(rows)}')
    opaque = [r for r in rows if r['has_alpha'] == 'False']
    if len(opaque) != 22:
        raise SystemExit(f'expected 22 opaque items, got {len(opaque)}')
    lines = ['name\tgroup\tcategory\twidth\theight']
    total_px = 0
    for r in opaque:
        w, h = int(r['width']), int(r['height'])
        total_px += w * h
        for lay in LAYOUTS:
            p = Path(args.data) / r['name'] / f'{lay}.raw'
            if not p.exists():
                raise SystemExit(f'missing raw file: {p}')
            if lay == 'rgb24':
                expect = w * h * 3
            else:
                expect = w * h + 2 * ((w + 1) // 2) * ((h + 1) // 2)
            actual = p.stat().st_size
            if actual != expect:
                raise SystemExit(f'size mismatch {p}: {actual} != {expect}')
        lines.append('\t'.join([r['name'], r['group'], r['category'], r['width'], r['height']]))
    out = Path(args.out)
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text('\n'.join(lines) + '\n', encoding='utf-8')
    print(f'items.tsv: {len(opaque)} opaque items, {total_px} pixels -> {out}')
    groups = {}
    cats = {}
    for r in opaque:
        groups[r['group']] = groups.get(r['group'], 0) + 1
        cats[r['category']] = cats.get(r['category'], 0) + 1
    print('opaque groups:', groups)
    print('opaque categories:', cats)
    for r in opaque:
        print(f"{r['name']:26s} {r['group']:18s} {int(r['width'])}x{int(r['height'])}")


if __name__ == '__main__':
    main()