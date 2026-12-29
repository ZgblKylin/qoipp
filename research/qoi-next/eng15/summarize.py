#!/usr/bin/env python3
"""Summarize eng15 equivalence CSVs (stream bytes per label/set, pass flags)."""
import csv, json, collections
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
D = ROOT/'research/qoi-next/eng15'
summ = {}
for p in sorted((D/'results').glob('equiv_*.csv')):
    if p.name == 'equiv_summary.json': continue
    rows = list(csv.DictReader(p.open()))
    key = p.stem.replace('equiv_', '')
    per = collections.defaultdict(lambda: {'items': 0, 'bytes': 0, 'own_ok': 0, 'cross_ok': 0})
    for r in rows:
        d = per[r['label']]; d['items'] += 1; d['bytes'] += int(r['stream_bytes']); d['own_ok'] += int(r['own_public_ok']); d['cross_ok'] += int(r['cross_decode_ok'])
    summ[key] = dict(per)
(D/'results'/'equiv_agg.json').write_text(json.dumps(summ, indent=2) + '\n')
for k, v in summ.items():
    print(k)
    for l, d in v.items():
        print('  %-9s items=%4d bytes=%12d own_ok=%4d cross_ok=%4d' % (l, d['items'], d['bytes'], d['own_ok'], d['cross_ok']))
