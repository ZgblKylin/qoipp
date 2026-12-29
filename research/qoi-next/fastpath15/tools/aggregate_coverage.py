#!/usr/bin/env python3
"""Aggregate fastpath15 scanner CSVs into coverage summary + budget model numbers."""
import csv, json, sys
from pathlib import Path
ROOT = Path(__file__).resolve().parents[4]
OUT = ROOT / 'research/qoi-next/fastpath15/results'
OUT.mkdir(parents=True, exist_ok=True)
SETS = ['rgb_full59','rgba_full148','i420_full320','yuva_full119','rgb_strat','rgba_strat','i420_strat','yuva_strat']
def load(name):
    p = ROOT / 'bin/qoi-next-research/build-fastpath15' / ('scan_' + name + '.csv')
    rows = list(csv.DictReader(p.open()))
    return rows
def total(rows):
    t = {}
    for r in rows:
        for k, v in r.items():
            if k in ('id','layout'): continue
            if k in ('run_max', 'zero_runs_max'):
                t[k] = max(t.get(k, 0), int(v))
            else:
                t[k] = t.get(k, 0) + int(v)
    return t
def pct(a, b):
    return (100.0 * a / b) if b else 0.0
all_summary = {}
csv_rows = []
item_rows = []
for name in SETS:
    rows = load(name)
    t = total(rows)
    ch = 4 if name.startswith('rgba') else 3 if name.startswith('rgb') else 0
    s = {'set': name, 'layout': name.split('_')[0], 'items': len(rows), 'raw_bytes': t['bytes']}
    s['mismatch_c4'] = t['c4_mismatch']; s['mismatch_c2y'] = t['c2y_mismatch']; s['mismatch_packed'] = t['packed_mismatch']
    if ch:
        g = t['groups']; pix = t['pixels']; by = t['bytes']
        s.update({
            'groups': g, 'pixels': pix, 'tail_pixels': t['tail_pixels'], 'hist_groups_pct': pct(t['hist_groups'], g),
            'repeat_groups': t['repeat_groups'], 'repeat_groups_pct': pct(t['repeat_groups'], g),
            'repeat_pixels_pct': pct(t['repeat_groups'] * 8, pix), 'repeat_bytes_pct': pct(t['repeat_groups'] * 8 * ch, by),
            'up_groups': t['up_groups'], 'up_groups_pct': pct(t['up_groups'], g),
            'up_repeat_groups': t['up_repeat_groups'], 'up_repeat_pct_of_repeat': pct(t['up_repeat_groups'], t['repeat_groups']),
            'up_only_groups': t['up_only_groups'], 'up_only_groups_pct': pct(t['up_only_groups'], g),
            'up_only_bytes_pct': pct(t['up_only_groups'] * 8 * ch, by),
            'skipped_groups_pct': pct(t['repeat_groups'] + t['up_only_groups'], g),
            'skipped_bytes_pct': pct((t['repeat_groups'] + t['up_only_groups']) * 8 * ch, by),
            'changed_groups_pct': pct(t['changed_groups'], g),
            'changed_gw_pct': pct(t['changed_gw'], t['changed_groups']), 'changed_mask_pct': pct(t['changed_mask'], t['changed_groups']),
            'qncode_total': t['qncode_total'], 'qncode_up': t['qncode_up'], 'qncode_saved_pct': pct(t['qncode_up'], t['qncode_total']),
            'run_count': t['run_count'], 'run_groups': t['run_groups'], 'run_groups_pct': pct(t['run_groups'], g),
            'run2plus_count': t['run2plus_count'], 'run2plus_groups': t['run2plus_groups'], 'run2plus_groups_pct': pct(t['run2plus_groups'], g),
            'run_ge4_groups_pct': pct(t['run_ge4_groups'], g), 'run_max': t['run_max'], 'run_cap256': t['run_cap256'],
            'run_copyup': t['run_copyup'], 'run_run10': t['run_run10'],
            'skipped_pixelloop_iters': t['skipped_iters'],
            'pixelloop_iters_total': g * 8 + t['tail_pixels'],
            'skipped_pixelloop_pct': pct(t['skipped_iters'], g * 8 + t['tail_pixels']),
        })
    else:
        by = t['bytes']
        s.update({
            'rows_total': t['rows_total'], 'rows_const_pct': pct(t['rows_const'], t['rows_total']),
            'rows_up_pct': pct(t['rows_up'], t['rows_total']), 'rows_rowput_pct': pct(t['rows_rowput'], t['rows_total']),
            'samples_envelope_pct': pct(t['samples_envelope'], by), 'samples_rowput_pct': pct(t['samples_rowput'], by),
            'const_segments': t['const_segments'], 'const_seg_ge2_pct': pct(t['const_seg_ge2'], t['const_segments']),
            'up_segments': t['up_segments'], 'up_seg_ge2_pct': pct(t['up_seg_ge2'], t['up_segments']),
            'const_samples_pct': pct(t['const_samples'], by), 'up_samples_pct': pct(t['up_samples'], by),
            'rowrun_flush': t['rowrun_flush'],
            'blocks': t['blocks'], 'full_blocks': t['full_blocks'], 'tail_blocks': t['tail_blocks'],
            'zero_blocks_pct_full': pct(t['zero_blocks'], t['full_blocks']), 'zero_samples_pct': pct(t['zero_blocks'] * 16, by),
            'zero_runs': t['zero_runs'], 'zero_runs_ge2_pct': pct(t['zero_runs_ge2'], t['zero_runs']),
            'zero_blocks_ge2_pct': pct(t['zero_blocks_ge2'], t['zero_blocks']), 'zero_blocks_ge4_pct': pct(t['zero_blocks_ge4'], t['zero_blocks']),
            'zero_runs_max': t['zero_runs_max'], 'zero_runs_ge256': t['zero_runs_ge256'],
            'qnblock_calls': t['qnblock_calls'], 'upptr_blocks': t['upptr_blocks'],
            'uu0_full': t['uu0_full'], 'uu0_full_pct_upptr': pct(t['uu0_full'], t['upptr_blocks']),
            'uu0_tail': t['uu0_tail'], 'uu0_tail_pct_upptr': pct(t['uu0_tail'], t['upptr_blocks']),
            'plan_lp': t['plan_lp'], 'plan_pu': t['plan_pu'],
            'c4_lp': t['c4_lp'], 'c4_lp_pct': pct(t['c4_lp'], t['plan_lp']),
            'c4_lp0_pct': pct(t['c4_lp0'], t['plan_lp']), 'c4_lp8_pct': pct(t['c4_lp8'], t['plan_lp']), 'c4_lp1_pct': pct(t['c4_lp1'], t['plan_lp']),
            'c4_pu': t['c4_pu'], 'c4_pu_pct': pct(t['c4_pu'], t['plan_pu']),
            'tag_lp0_pct': pct(t['tag_lp0'], t['plan_lp']), 'tag_lp1_pct': pct(t['tag_lp1'], t['plan_lp']),
            'tag_lp8_pct': pct(t['tag_lp8'], t['plan_lp']), 'tag_lp14_pct': pct(t['tag_lp14'], t['plan_lp']), 'tag_lpother_pct': pct(t['tag_lpother'], t['plan_lp']),
            'tag_pu0_pct': pct(t['tag_pu0'], t['plan_pu']), 'tag_pu1_pct': pct(t['tag_pu1'], t['plan_pu']),
            'tag_pu8_pct': pct(t['tag_pu8'], t['plan_pu']), 'tag_pu14_pct': pct(t['tag_pu14'], t['plan_pu']), 'tag_puother_pct': pct(t['tag_puother'], t['plan_pu']),
            'sel_left_pct': pct(t['sel_left'], t['qnblock_calls']), 'sel_up_pct': pct(t['sel_up'], t['qnblock_calls']),
            'sel_gap_left_pct': pct(t['sel_gap_left'], t['qnblock_calls']), 'sel_gap_up_pct': pct(t['sel_gap_up'], t['qnblock_calls']),
            'gap_ref_calls': t['gap_ref_calls'], 'gap_pruned_calls': t['gap_pruned_calls'], 'gap_pruned_pct_of_ref': pct(t['gap_pruned_calls'], t['gap_ref_calls']),
            'skip_plan_c2y': t['skip_plan_c2y'], 'skip_gap_c2y': t['skip_gap_c2y'],
            'skip_iter_zero': t['skip_iter_zero'], 'skip_iter_c2y': t['skip_iter_c2y'],
            'ul_iters': t['ul_iters'], 'uu_iters': t['uu_iters'],
            'residual_iter_total': t['ul_iters'] + t['uu_iters'],
            'residual_iter_skipped_pct': pct(t['skip_iter_zero'] + t['skip_iter_c2y'], t['ul_iters'] + t['uu_iters']),
            'tail_zero_block': t['tail_zero_block'],
            'c4_eff_upper': t['c4_lp'] + t['c4_pu'] - t['uu0_full'] - t['uu0_tail'],
            'c4_eff_upper_pct_plans': pct(t['c4_lp'] + t['c4_pu'] - t['uu0_full'] - t['uu0_tail'], t['plan_lp'] + t['plan_pu']),
            'plans_total': t['plan_lp'] + t['plan_pu'],
            'c4_total_pct_plans': pct(t['c4_lp'] + t['c4_pu'], t['plan_lp'] + t['plan_pu']),
        })
    all_summary[name] = s
    csv_rows.append(s)
    for r in rows:
        d = {'id': r['id'], 'set': name, 'raw_bytes': r['raw_bytes']}
        for k in ['groups','pixels','repeat_groups','up_groups','up_repeat_groups','up_only_groups','changed_groups','qncode_total','qncode_up','run_count','run2plus_count','run_max','run_cap256','rows_total','rows_const','rows_up','rows_rowput','samples_rowput','blocks','full_blocks','tail_blocks','zero_blocks','zero_runs','zero_runs_ge2','zero_runs_max','qnblock_calls','upptr_blocks','uu0_full','uu0_tail','plan_lp','plan_pu','c4_lp','c4_pu','sel_gap_left','sel_gap_up','c4_mismatch','c2y_mismatch','packed_mismatch']:
            if k in r: d[k] = r[k]
        item_rows.append(d)
    print(name, json.dumps({k: (round(v, 3) if isinstance(v, float) else v) for k, v in s.items() if k not in ('set',)}))
# union of keys for CSV
keys = []
for s in csv_rows:
    for k in s:
        if k not in keys: keys.append(k)
with (OUT / 'coverage_summary.csv').open('w', newline='') as f:
    w = csv.DictWriter(f, fieldnames=keys); w.writeheader()
    for s in csv_rows: w.writerow(s)
with (OUT / 'coverage_totals.json').open('w') as f:
    json.dump(all_summary, f, indent=1)
with (OUT / 'coverage_by_item.csv').open('w', newline='') as f:
    ikeys = []
    for r in item_rows:
        for k in r:
            if k not in ikeys: ikeys.append(k)
    w = csv.DictWriter(f, fieldnames=ikeys); w.writeheader()
    for r in item_rows: w.writerow(r)
mis = sum(s['mismatch_c4'] + s['mismatch_c2y'] + s['mismatch_packed'] for s in csv_rows)
print('TOTAL_MISMATCH', mis)