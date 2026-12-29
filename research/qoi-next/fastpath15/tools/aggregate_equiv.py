#!/usr/bin/env python3
"""Summarize variant equivalence JSONs (fastpath15)."""
import csv, json
from pathlib import Path
ROOT = Path(__file__).resolve().parents[4]
B = ROOT / 'bin/qoi-next-research/build-fastpath15'
OUT = ROOT / 'research/qoi-next/fastpath15/results'
rows = []
for p in sorted(B.glob('equiv_*.json')):
    d = json.loads(p.read_text())
    for label, v in d['stats'].items():
        rows.append({'set': d['manifest'], 'layout': d['layout'], 'label': label,
            'items': v['items'], 'equal_to_ref': v['equal'], 'all_equal': d['all_equal'],
            'stream_bytes': v['bytes'], 'decode_tried': v['decode_tried'], 'decode_ok': v['decode_ok'],
            'decoded_labels': ','.join(d.get('decode_labels') or [])})
if rows:
    with (OUT / 'equivalence_summary.csv').open('w', newline='') as f:
        w = csv.DictWriter(f, fieldnames=list(rows[0].keys())); w.writeheader()
        for r in rows: w.writerow(r)
    print('rows', len(rows), 'sets', sorted(set(r['set'] for r in rows)))
    bad = [r for r in rows if r['equal_to_ref'] != r['items'] or (r['decode_tried'] and r['decode_ok'] != r['decode_tried'])]
    print('BAD', len(bad))
    for r in bad[:10]: print(r)
