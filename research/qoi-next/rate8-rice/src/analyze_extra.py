#!/usr/bin/env python3
"""Secondary tables for the rate8-rice report: margins, run savings, scalar timing, error tests."""
import csv, json, os, collections

HERE = os.path.dirname(os.path.abspath(__file__))
RES = os.path.join(os.path.dirname(HERE), 'results')
def load(n):
    with open(os.path.join(RES, n), newline='', encoding='utf-8-sig') as f: return list(csv.DictReader(f))

sizes = load('sizes_independent.csv')
for r in sizes:
    for k in ['ref','W8','GW8','GH16','GH16run_bytes','W16','GW16']: r[k] = int(r[k])
unique = [r for r in sizes if r['layout'] != 'nv12']
MODELS = ['W8','GW8','GH16','GH16run_bytes']

# margins / wins by category-layout
g = collections.OrderedDict()
for r in unique: g.setdefault((r['category'], r['layout']), []).append(r)
with open(os.path.join(RES, 'margin_summary.csv'), 'w', newline='', encoding='utf-8') as f:
    w = csv.writer(f); w.writerow(['category','layout','n','model','wins','agg_bytes','ref_bytes','agg_pct_vs_ref','best_item_pct','worst_item_pct'])
    for (cat, lay), rs in g.items():
        ref = sum(r['ref'] for r in rs)
        for m in MODELS:
            pcts = [100.0 * (r[m] / r['ref'] - 1.0) for r in rs]
            bs = sum(r[m] for r in rs)
            w.writerow([cat, lay, len(rs), m, sum(1 for r in rs if r[m] < r['ref']), bs, ref, round(100.0 * (bs / ref - 1.0), 4), round(min(pcts), 3), round(max(pcts), 3)])

# run savings by category-layout (unique only)
runs = load('runs_independent.csv')
for r in runs:
    for k in ['zeros','zero_blocks_in_runs4_259','runs4','max_run','capped_259','saved_bits','saved_nibbles','delta_bytes']: r[k] = int(r[k])
run_grp = collections.OrderedDict()
for r in runs:
    if r['layout'] == 'nv12': continue
    run_grp.setdefault((r['category'], r['layout']), []).append(r)
run_tot = {}
with open(os.path.join(RES, 'run_summary_by_group.csv'), 'w', newline='', encoding='utf-8') as f:
    w = csv.writer(f); w.writerow(['category','layout','n','rows_with_run4','runs4','zero_blocks_total','zero_blocks_in_runs4_259','share_of_zero_blocks_in_runs','saved_bits','saved_bytes_exact','delta_bytes_GH16_minus_run','max_run','capped_259','mean_run_blocks'])
    for (cat, lay), rs in run_grp.items():
        z = sum(r['zeros'] for r in rs); zin = sum(r['zero_blocks_in_runs4_259'] for r in rs); r4 = sum(r['runs4'] for r in rs)
        row = [cat, lay, len(rs), sum(1 for r in rs if r['runs4'] > 0), r4, z, zin, round(100.0 * zin / z, 3) if z else 0, sum(r['saved_bits'] for r in rs), round(sum(r['saved_bits'] for r in rs) / 8.0, 1), sum(r['delta_bytes'] for r in rs), max(r['max_run'] for r in rs), sum(r['capped_259'] for r in rs), round(zin / r4, 2) if r4 else 0]
        w.writerow(row)
        run_tot[cat + '/' + lay] = {k: v for k, v in zip(['n','rows_with_run4','runs4','zero_blocks_total','zero_blocks_in_runs4_259','share_pct','saved_bits','saved_bytes_exact','delta_bytes','max_run','capped_259','mean_run_blocks'], row[2:])}
all_unique = [r for r in runs if r['layout'] != 'nv12']
run_tot['ALL_unique'] = {
    'n': len(all_unique), 'zeros': sum(r['zeros'] for r in all_unique), 'runs4': sum(r['runs4'] for r in all_unique),
    'zero_blocks_in_runs4_259': sum(r['zero_blocks_in_runs4_259'] for r in all_unique),
    'saved_bits': sum(r['saved_bits'] for r in all_unique), 'delta_bytes': sum(r['delta_bytes'] for r in all_unique),
    'capped_259': sum(r['capped_259'] for r in all_unique), 'max_run': max(r['max_run'] for r in all_unique),
    'rows_with_run4': sum(1 for r in all_unique if r['runs4'] > 0)}

# mode totals unique and by category-layout
modes = load('h16_mode_totals.csv')
for m in modes:
    for k in m:
        if k not in ('item','layout'): m[k] = int(m[k])
cols = ['blocks','fixed_wins','rice_wins','width0','width1','width2','width3','width4','width5','width6','width7','width8','k0','k1','k2','k3','k4','k5','k6','rice_beats_fixed_count']
def sum_modes(rs):
    o = collections.Counter()
    for r in rs:
        for k in cols: o[k] += r[k]
    return o
uniq_ids = {(r['item'], r['layout']) for r in unique}
u = sum_modes([m for m in modes if (m['item'], m['layout']) in uniq_ids])
mode_totals = {k: u[k] for k in cols}
mode_totals['rice_share_pct'] = round(100.0 * u['rice_wins'] / u['blocks'], 3)
with open(os.path.join(RES, 'mode_summary_unique.csv'), 'w', newline='', encoding='utf-8') as f:
    w = csv.writer(f); w.writerow(['category','layout'] + cols)
    for (cat, lay), rs in g.items():
        ids = {(r['item'], r['layout']) for r in rs}; v = sum_modes([m for m in modes if (m['item'], m['layout']) in ids]); w.writerow([cat, lay] + [v[k] for k in cols])

# timing summary
bench = load('prototype_bench.csv')
for r in bench:
    for k in ['pixels','raw_bytes','stream_bytes','encode_ns_min','decode_ns_min','reps']: r[k] = int(r[k])
def time_row(rs, scope):
    p = sum(r['pixels'] for r in rs); raw = sum(r['raw_bytes'] for r in rs); e = sum(r['encode_ns_min'] for r in rs); d = sum(r['decode_ns_min'] for r in rs); st = sum(r['stream_bytes'] for r in rs)
    return dict(scope=scope, variant=rs[0]['variant'], n=len(rs), pixels=p, raw_bytes=raw, stream_bytes=st, encode_ms=round(e/1e6, 1), decode_ms=round(d/1e6, 1), encode_MPps=round(p/e*1000, 2), decode_MPps=round(p/d*1000, 2), encode_MBps=round(raw/e, 2), decode_MBps=round(raw/d, 2))
tr = []
for v in ['W8','GW8','GH16','GH16run']:
    rs = [r for r in bench if r['variant'] == v]; tr.append(time_row(rs, 'ALL_unique166'))
for (cat, lay, v), rs in sorted(collections.defaultdict(list, {}).items()): pass
bt = collections.defaultdict(list)
for r in bench: bt[(r['category'], r['layout'], r['variant'])].append(r)
for (cat, lay, v), rs in sorted(bt.items()): tr.append(time_row(rs, cat + '/' + lay))
enc_base = {(x['scope'], x['variant']): x['encode_MPps'] for x in tr}
dec_base = {(x['scope'], x['variant']): x['decode_MPps'] for x in tr}
for x in tr:
    s = x['scope']; x['encode_slowdown_vs_W8'] = round(enc_base[(s,'W8')] / x['encode_MPps'], 3); x['decode_slowdown_vs_W8'] = round(dec_base[(s,'W8')] / x['decode_MPps'], 3)
with open(os.path.join(RES, 'timing_summary.csv'), 'w', newline='', encoding='utf-8') as f:
    hdr = list(tr[0].keys()); w = csv.DictWriter(f, fieldnames=hdr); w.writeheader(); [w.writerow(x) for x in tr]

# verify / errors summaries
verify = load('prototype_verify.csv')
vsum = {'cases': len(verify), 'byte_parity': sum(r['byte_parity'] == '1' for r in verify), 'bits_match': sum(r['expected_bits_match'] == '1' for r in verify), 'roundtrip': sum(r['roundtrip'] == '1' for r in verify), 'by_variant': {k: sum(1 for r in verify if r['variant'] == k) for k in ['W8','GW8','GH16','GH16run']}, 'by_layout': dict(collections.Counter(r['layout'] for r in verify))}
err = load('prototype_errors.csv')
esum = {'cases': len(err), 'by_test_outcome': {'|'.join(k): v for k, v in collections.Counter((r['test'], r['outcome']) for r in err).items()}, 'by_test_variant_outcome': {'|'.join(k): v for k, v in collections.Counter((r['test'], r['variant'], r['outcome']) for r in err).items()}, 'messages': {'|'.join(k): v for k, v in collections.Counter((r['test'], r['outcome'], r['message']) for r in err).items()}}
out = {'verify': vsum, 'errors': esum, 'mode_totals_unique': mode_totals, 'run_totals_unique': run_tot['ALL_unique'], 'timing_overall': [x for x in tr if x['scope'] == 'ALL_unique166'], 'timing_by_group': [x for x in tr if x['scope'] != 'ALL_unique166']}
with open(os.path.join(RES, 'derived_summary.json'), 'w', encoding='utf-8') as f: json.dump(out, f, ensure_ascii=False, indent=2)
print('verify', vsum)
print('errors', esum['by_test_outcome'])
print('run totals unique', run_tot['ALL_unique'])
print('timing overall', [(x['variant'], x['encode_MPps'], x['decode_MPps'], x['encode_slowdown_vs_W8'], x['decode_slowdown_vs_W8']) for x in tr if x['scope'] == 'ALL_unique166'])
print('mode share unique', mode_totals['rice_share_pct'])
