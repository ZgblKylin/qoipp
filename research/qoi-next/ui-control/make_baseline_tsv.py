#!/usr/bin/env python3
"""Create baseline_streams.tsv for the unmodified round7 holdout_baseline reference tool."""
import csv
from pathlib import Path
HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
OUT = ROOT / 'bin/qoi-next-research/data/round8/ui_control'

def wsl_abs(p: Path) -> str:
    s = str(p.resolve()).replace('\\', '/')
    return '/mnt/' + s[0].lower() + s[2:]

def main():
    manifest = list(csv.DictReader(open(OUT / 'manifest.csv', encoding='utf-8')))
    rows = []
    for m in manifest:
        for layout, suf, bcol, scol in (('rgb24', '_rgb24.raw', 'rgb24_bytes', 'rgb24_sha256'),
                                       ('i420', '_i420.raw', 'i420_bytes', 'i420_sha256')):
            raw = OUT / 'raw' / (m['id'] + suf)
            rows.append([m['id'], 'ui_control', m['layout_name'], layout, m['width'], m['height'],
                         m['px'], wsl_abs(raw), m[bcol], m[scol]])
    with open(OUT / 'baseline_streams.tsv', 'w', newline='', encoding='utf-8') as f:
        w = csv.writer(f, delimiter='\t', lineterminator='\n')
        w.writerow(['id', 'category', 'group', 'layout', 'width', 'height', 'pixels', 'raw_path', 'bytes', 'sha256'])
        w.writerows(rows)
    print('wrote', OUT / 'baseline_streams.tsv', len(rows), 'rows')

if __name__ == '__main__':
    main()
