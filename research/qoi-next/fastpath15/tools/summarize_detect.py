#!/usr/bin/env python3
"""Summarize fastpath15 detect_bench CSVs (screening microbench, not acceptance)."""
import csv, json, statistics as st
from pathlib import Path
ROOT = Path(__file__).resolve().parents[4]
B = ROOT / 'bin/qoi-next-research/build-fastpath15'
OUT = ROOT / 'research/qoi-next/fastpath15/results'
OUT.mkdir(parents=True, exist_ok=True)
METRIC_KEYS = ['hits0', 'hits1', 'hits2', 'hits3']
rows = []
summary = {}
for p in sorted(B.glob('detect_*.csv')):
    setname = p.stem[7:]
    data = list(csv.DictReader(p.open()))
    kernels = {}
    for r in data:
        kernels.setdefault(r['kernel'], []).append(r)
    for k, rs in kernels.items():
        if k.endswith('_mismatch'):
            summary.setdefault(setname, {})[k] = {'mismatch': int(rs[0]['hits0']), 'vectors': int(rs[0]['units'])}
            continue
        units = int(rs[0]['units'])
        ns = [int(r['ns']) for r in rs]
        ins = [int(r['instructions']) for r in rs]
        cyc = [int(r['cycles']) for r in rs]
        hw = sum(int(r['hw_ok']) for r in rs)
        hits = {hk: int(rs[0][hk]) for hk in METRIC_KEYS}
        d = {'set': setname, 'kernel': k, 'rounds': len(rs), 'units': units,
             'median_ns': st.median(ns), 'median_ns_per_unit': (st.median(ns) / units) if units else 0,
             'median_instr_per_unit': (st.median(ins) / units) if units else 0,
             'median_cycles_per_unit': (st.median(cyc) / units) if units else 0,
             'hw_ok_rounds': hw, 'hits0': hits['hits0'], 'hits1': hits['hits1'], 'hits2': hits['hits2'], 'hits3': hits['hits3']}
        rows.append(d); summary.setdefault(setname, {})[k] = d
if rows:
    keys = list(rows[0].keys())
    with (OUT / 'detection_cost.csv').open('w', newline='') as f:
        w = csv.DictWriter(f, fieldnames=keys); w.writeheader()
        for r in rows: w.writerow(r)
    # net detection cost vs loop baseline
    for setname, d in summary.items():
        for base, det in [('rgb_loop', 'rgb_detect'), ('yuv_loop', 'yuv_detect')]:
            if base in d and det in d and isinstance(d[base], dict):
                d['net_' + det + '_ns_per_unit'] = d[det]['median_ns_per_unit'] - d[base]['median_ns_per_unit']
                d['net_' + det + '_instr_per_unit'] = d[det]['median_instr_per_unit'] - d[base]['median_instr_per_unit']
                d['net_' + det + '_cycles_per_unit'] = d[det]['median_cycles_per_unit'] - d[base]['median_cycles_per_unit']
    (OUT / 'detection_cost.json').write_text(json.dumps(summary, indent=1) + '\n')
    for s, d in summary.items():
        print('==', s)
        for k, v in d.items():
            if k.startswith('plan_') and k.endswith('_mismatch'):
                print(' ', k, v)
            elif isinstance(v, dict) and 'median_ns_per_unit' in v:
                print(' ', k, 'units=%d ns/u=%.3f instr/u=%.2f cyc/u=%.2f hits=%s' % (v['units'], v['median_ns_per_unit'], v['median_instr_per_unit'], v['median_cycles_per_unit'], [v['hits0'], v['hits1'], v['hits2'], v['hits3']]))
        for k in d:
            if k.startswith('net_'): print(' ', k, '%.3f' % d[k])
