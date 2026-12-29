#!/usr/bin/env python3
"""Operation-count model for fastpath15 A: gross savings upper bound and measured detector cost."""
import csv, json
from pathlib import Path
ROOT = Path(__file__).resolve().parents[4]
OUT = ROOT / 'research/qoi-next/fastpath15/results'
C = json.load(open(OUT / 'coverage_totals.json'))
D = json.load(open(OUT / 'detection_cost.json'))
TOTAL = {
 'rgb_full59': 97.19 * 1161307146,
 'rgba_full148': 43.09 * 318129564,
 'i420_full320': 114.55 * 2078679780,
 'yuva_full119': 60.17 * 187906340,
}
# measured (screening microbench, CPU8, instr per unit) net detection overhead = detect - loop
DET = {
 'rgb_full59': D['rgb_full59']['net_rgb_detect_instr_per_unit'],
 'rgba_full148': D['rgba_full148']['net_rgb_detect_instr_per_unit'],
 'i420_full320': D['i420_full320']['net_yuv_detect_instr_per_unit'],
 'yuva_full119': D['yuva_full119']['net_yuv_detect_instr_per_unit'],
}
PLAN = 376.0        # measured plan_base instr/call (i420/yuva strat, ~375-377)
C4DET = 115.0       # measured plan_c4 detector instr/call (114.8-117.2)
COST = {'pix': (12, 20), 'qcode': (40, 80), 'cg': (20, 40), 'iter': (6, 10), 'gap': (60, 110)}
rows = []
for name, tot in TOTAL.items():
    d = C[name]; det = DET[name]
    comps = {}
    if name.startswith(('rgb', 'rgba')):
        comps['C1/C2 pixloop'] = (d['skipped_pixelloop_iters'] * COST['pix'][0], d['skipped_pixelloop_iters'] * COST['pix'][1])
        comps['C2 qn_code'] = (d['qncode_up'] * COST['qcode'][0], d['qncode_up'] * COST['qcode'][1])
        comps['C2 cg'] = (d['up_only_groups'] * COST['cg'][0], d['up_only_groups'] * COST['cg'][1])
        units = d['groups']; det_instr = det * d['groups']
    else:
        comps['C3 ul iter'] = (d['skip_iter_zero'] * COST['iter'][0], d['skip_iter_zero'] * COST['iter'][1])
        comps['C2Y iter'] = (d['skip_iter_c2y'] * COST['iter'][0], d['skip_iter_c2y'] * COST['iter'][1])
        comps['C2Y plan'] = (d['skip_plan_c2y'] * PLAN, d['skip_plan_c2y'] * PLAN)
        comps['C2Y gap'] = (d['skip_gap_c2y'] * COST['gap'][0], d['skip_gap_c2y'] * COST['gap'][1])
        non_skipped = d['plan_lp'] + d['plan_pu'] - d['skip_plan_c2y']
        hits_upper = max(0.0, d['c4_lp'] + d['c4_pu'] - d['uu0_full'] - d['uu0_tail'])
        c4 = PLAN * hits_upper - C4DET * non_skipped
        comps['C4 net upper'] = (c4, c4)
        units = d['blocks']; det_instr = det * d['blocks']
    lo = sum(v[0] for v in comps.values()); hi = sum(v[1] for v in comps.values())
    row = {'set': name, 'total_instr_est': tot, 'total_instr_per_B': tot / d['raw_bytes'],
           'detect_instr_per_unit': det, 'detect_units': units, 'detect_total_instr': det_instr,
           'gross_low_pct': 100*lo/tot, 'gross_high_pct': 100*hi/tot,
           'detect_pct': 100*det_instr/tot,
           'net_low_pct': 100*(lo-det_instr)/tot, 'net_high_pct': 100*(hi-det_instr)/tot}
    for k, v in comps.items():
        row[k + '_low_pct'] = 100*v[0]/tot; row[k + '_high_pct'] = 100*v[1]/tot
    row['cost_model'] = json.dumps({'pix': COST['pix'], 'qcode': COST['qcode'], 'cg': COST['cg'], 'iter': COST['iter'], 'gap': COST['gap'], 'plan_base_measured': PLAN, 'c4det_measured': C4DET})
    rows.append(row)
    print('%-13s total=%.1fG gross=%.2f-%.2f%% detect=%.2f%% net=%.2f-%.2f%% | %s' % (name, tot/1e9, row['gross_low_pct'], row['gross_high_pct'], row['detect_pct'], row['net_low_pct'], row['net_high_pct'], ' '.join('%s %.2f-%.2f%%' % (k, 100*v[0]/tot, 100*v[1]/tot) for k, v in comps.items())))
keys = []
for r in rows:
    for k in r:
        if k not in keys: keys.append(k)
with (OUT / 'budget_model.csv').open('w', newline='') as f:
    w = csv.DictWriter(f, fieldnames=keys); w.writeheader()
    for r in rows: w.writerow(r)
