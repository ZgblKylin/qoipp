#!/usr/bin/env python3
"""Emit items.tsv (name/group/category/width/height/has_alpha) for corpus_bench from the
canonical round-3 corpus inventory.  Read-only on the corpus; writes only the requested path."""
import argparse
import csv
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--inventory', default=str(ROOT / 'research/qoi-next/corpus/results/inventory.csv'))
    ap.add_argument('--out', default=str(ROOT / 'bin/qoi-next-research/build-corpus-bench/items.tsv'))
    args = ap.parse_args()
    rows = list(csv.DictReader(open(args.inventory, encoding='utf-8')))
    if len(rows) != 37:
        raise SystemExit(f'expected 37 inventory rows, got {len(rows)}')
    opaque = [r for r in rows if r['has_alpha'] == 'False']
    alpha = [r for r in rows if r['has_alpha'] == 'True']
    if len(opaque) != 22 or len(alpha) != 15:
        raise SystemExit(f'expected 22 opaque + 15 alpha, got {len(opaque)} + {len(alpha)}')
    lines = ['name\tgroup\tcategory\twidth\theight\thas_alpha']
    for r in rows:
        lines.append('\t'.join([r['name'], r['group'], r['category'], r['width'], r['height'],
                                '1' if r['has_alpha'] == 'True' else '0']))
    out = Path(args.out)
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text('\n'.join(lines) + '\n', encoding='utf-8')
    groups = {}
    for r in opaque:
        groups[r['group']] = groups.get(r['group'], 0) + 1
    cats = {}
    for r in opaque:
        cats[r['category']] = cats.get(r['category'], 0) + 1
    print(f'items.tsv: {len(rows)} items ({len(opaque)} opaque, {len(alpha)} alpha) -> {out}')
    print('opaque groups:', groups)
    print('opaque categories:', cats)


if __name__ == '__main__':
    main()
