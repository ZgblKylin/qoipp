#!/usr/bin/env python3
"""Rebuild bench summary from saved eng15 bench_*.csv (no timing)."""
import csv, json, statistics as st, time
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
D = ROOT/'research/qoi-next/eng15'
UP = {'rgb':'qoi','rgba':'qoi','i420':'qoy','yuva':'qoy'}
out = []
for p in sorted((D/'results').glob('bench_*_main.csv')) + sorted((D/'results').glob('bench_*_strat.csv')):
    rows = list(csv.DictReader(p.open()))
    if not rows: continue
    fmt = rows[0]['format']; fmt = {'rgb24':'rgb','rgba32':'rgba','i420':'i420','yuva420p':'yuva'}[fmt]
    kind = p.stem.rsplit('_', 1)[1]
    labels = []
    for r in rows:
        if r['label'] not in labels: labels.append(r['label'])
    up = UP[fmt]
    samples = max(int(r['round']) for r in rows) + 1
    cpu = rows[0]['cpu']
    for l in labels:
        for op in ('encode','decode'):
            rr = sorted([r for r in rows if r['label'] == l and r['op'] == op and r['mode'] == 'public'], key=lambda r: int(r['round']))
            if not rr: continue
            def speed(label):
                return {int(r['round']): float(r['mbps']) for r in rows if r['label'] == label and r['op'] == op and r['mode'] == 'public'}
            sp_l = speed(l)
            med = st.median(sp_l.values())
            ib = st.median(int(r['instructions'])/int(r['total_bytes']) for r in rr) if all(int(r['hw_ok']) for r in rr) else 0.0
            cb = st.median(int(r['cycles'])/int(r['total_bytes']) for r in rr) if all(int(r['hw_ok']) for r in rr) else 0.0
            def ratio(base):
                if base not in labels or base == l: return None
                sb = speed(base)
                return round(st.median(sp_l[k]/sb[k] for k in sp_l), 4)
            out.append({'layout': fmt, 'kind': kind, 'label': l, 'op': op, 'samples': samples, 'cpu': cpu,
                        'median_mbps': round(med, 3), 'instr_per_byte': round(ib, 3), 'cycles_per_byte': round(cb, 3),
                        'ratio_vs_pruned': ratio('pruned'), 'ratio_vs_upstream': ratio(up), 'ratio_vs_combined': ratio('combined'), 'ratio_vs_ref': ratio('ref')})
(D/'results'/'bench_summary_all.json').write_text(json.dumps(out, indent=2) + '\n')
lines = []
for r in out:
    lines.append('%s %s %s %s med=%.2f MB/s %.2f i/B %.2f c/B vs_pruned=%s vs_up=%s' % (r['kind'], r['layout'], r['op'], r['label'], r['median_mbps'], r['instr_per_byte'], r['cycles_per_byte'], r['ratio_vs_pruned'], r['ratio_vs_upstream']))
(D/'results'/'bench_summary_all.txt').write_text('\n'.join(lines) + '\n')
print('\n'.join(lines))
