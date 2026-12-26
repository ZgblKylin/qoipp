#!/usr/bin/env python3
"""Aggregate independent rate8-rice estimator outputs; assert review-rate6 headline counts."""
import csv, json, os, collections

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
RES = os.path.join(ROOT, 'results')

def load(path):
    with open(path, newline='', encoding='utf-8-sig') as f:
        return list(csv.DictReader(f))

sizes = load(os.path.join(RES, 'sizes_independent.csv'))
intcols = ['pixels','width','height','ref','base','noTags','full','W16','H16','W8','H8','GW16','GH16','GW8','GH8','GH16_payload_bits','GH16run_bits','GH16run_bytes','R_approx','delta_vs_approx','winner_W8','winner_GW8','winner_GH16','winner_GH16run']
for r in sizes:
    for c in intcols: r[c] = int(r[c])
assert len(sizes) == 196

MODELS = ['base','noTags','full','W16','H16','W8','H8','GW16','GH16','GW8','GH8','GH16run']
VALUE = {m: ('GH16run_bytes' if m == 'GH16run' else m) for m in MODELS}

def bucket_of(r):
    if r['category'] == 'auto': return '车载 I420' if r['layout'] == 'i420' else 'NV12 复核'
    if r['layout'] == 'nv12': return 'NV12 复核'
    name = {'photo': '照片', 'game': '游戏', 'window': '窗口'}[r['category']]
    return name + (' RGB24' if r['layout'] == 'rgb24' else ' I420')

def select(group):
    if group == '全部布局': return sizes
    if group == '不重复计 NV12': return [r for r in sizes if r['layout'] != 'nv12']
    if group == 'NV12 复核': return [r for r in sizes if r['layout'] == 'nv12']
    return [r for r in sizes if bucket_of(r) == group]

GROUPS = ['车载 I420','照片 I420','照片 RGB24','游戏 I420','游戏 RGB24','窗口 I420','窗口 RGB24','不重复计 NV12','NV12 复核','全部布局']
REVIEW_MODELS = ['base','noTags','full','W8','GW8','GH16','GH16run']
EXPECTED = {
    '车载 I420':     [0,44,2,70,70,70,70],
    '照片 I420':     [0, 0,0,12,12,16,16],
    '照片 RGB24':    [0, 1,0, 2,16,16,16],
    '游戏 I420':     [0, 5,0,12,12,15,15],
    '游戏 RGB24':    [0, 0,0, 7,11,14,14],
    '窗口 I420':     [0, 1,0, 4, 4, 6,10],
    '窗口 RGB24':    [0, 0,0, 0, 6, 8,10],
    '不重复计 NV12': [0,51,2,107,131,145,151],
    'NV12 复核':     [0,13,1,26,26,29,29],
    '全部布局':      [0,64,3,133,157,174,180],
}

counts = {}
mismatch = []
with open(os.path.join(RES, 'counts_by_group.csv'), 'w', newline='', encoding='utf-8') as f:
    w = csv.writer(f); w.writerow(['group','n'] + MODELS)
    for g in GROUPS:
        rs = select(g); counts[g] = {'n': len(rs)}
        row = [g, len(rs)]
        for m in MODELS:
            n = sum(1 for r in rs if r[VALUE[m]] < r['ref'])
            counts[g][m] = n; row.append(n)
        w.writerow(row)
        for i, m in enumerate(REVIEW_MODELS):
            if counts[g][m] != EXPECTED[g][i]: mismatch.append([g, m, counts[g][m], EXPECTED[g][i]])
assert not mismatch, mismatch

# Aggregate byte totals per selection and model, plus marginal GH16/GH16run vs W8/GW8/W16.
agg = {}
with open(os.path.join(RES, 'aggregate_by_selection.csv'), 'w', newline='', encoding='utf-8') as f:
    w = csv.writer(f); w.writerow(['group','n','ref_bytes'] + [m + '_bytes' for m in MODELS] + [m + '_pct_vs_ref' for m in MODELS] + [m + '_delta_vs_ref' for m in MODELS])
    for g in GROUPS:
        rs = select(g); ref = sum(r['ref'] for r in rs); d = {'n': len(rs), 'ref_bytes': ref}
        row = [g, len(rs), ref]
        for m in MODELS: d[m + '_bytes'] = sum(r[VALUE[m]] for r in rs)
        row += [d[m + '_bytes'] for m in MODELS]
        for m in MODELS:
            d[m + '_pct_vs_ref'] = round(100.0 * (d[m + '_bytes'] / ref - 1.0), 4) if ref else None
            d[m + '_delta_vs_ref'] = d[m + '_bytes'] - ref
        row += [d[m + '_pct_vs_ref'] for m in MODELS] + [d[m + '_delta_vs_ref'] for m in MODELS]
        w.writerow(row); agg[g] = d

# Bucket/layout summary.
groups_b = collections.OrderedDict()
for r in sizes:
    key = (r['category'], r['bucket'], r['layout'])
    groups_b.setdefault(key, []).append(r)
bucket_rows = []
with open(os.path.join(RES, 'bucket_summary.csv'), 'w', newline='', encoding='utf-8') as f:
    w = csv.writer(f); w.writerow(['category','bucket','layout','n','ref_bytes'] + [m + '_bytes' for m in REVIEW_MODELS + ['W16','GW16']] + [m + '_wins' for m in REVIEW_MODELS + ['W16','GW16']] + [m + '_pct_vs_ref' for m in REVIEW_MODELS + ['W16','GW16']])
    for (cat, bkt, lay), rs in groups_b.items():
        ref = sum(r['ref'] for r in rs)
        bs = {}; row = [cat, bkt, lay, len(rs), ref]
        for m in REVIEW_MODELS + ['W16','GW16']:
            bs[m] = sum(r[VALUE[m]] for r in rs); row.append(bs[m])
        for m in REVIEW_MODELS + ['W16','GW16']: row.append(sum(1 for r in rs if r[VALUE[m]] < r['ref']))
        for m in REVIEW_MODELS + ['W16','GW16']: row.append(round(100.0 * (bs[m] / ref - 1.0), 4))
        w.writerow(row)
        bucket_rows.append(dict(category=cat, bucket=bkt, layout=lay, n=len(rs), ref_bytes=ref,
                                bytes=bs, wins={m: sum(1 for r in rs if r[VALUE[m]] < r['ref']) for m in REVIEW_MODELS + ['W16','GW16']}))

# Flips between models.
flips = {}
with open(os.path.join(RES, 'flips.csv'), 'w', newline='', encoding='utf-8') as f:
    w = csv.writer(f); w.writerow(['transition','item','layout','category','bucket','ref','from_bytes','to_bytes','delta_bytes','to_margin_vs_ref'])
    for a, b in [('W8','GW8'),('GW8','GH16'),('GH16','GH16run'),('W8','GH16run'),('GW8','GH16run')]:
        newly = [r for r in sizes if not (r[VALUE[a]] < r['ref']) and (r[VALUE[b]] < r['ref'])]
        lost = [r for r in sizes if (r[VALUE[a]] < r['ref']) and not (r[VALUE[b]] < r['ref'])]
        flips[a + '->' + b] = {'gained': len(newly), 'lost': len(lost), 'items': [r['item'] + '/' + r['layout'] for r in sorted(newly, key=lambda x: (x['category'], x['item'], x['layout']))], 'lost_items': [r['item'] + '/' + r['layout'] for r in lost]}
        for r in sorted(newly, key=lambda x: (x['category'], x['item'], x['layout'])):
            w.writerow([a + '->' + b, r['item'], r['layout'], r['category'], r['bucket'], r['ref'], r[VALUE[a]], r[VALUE[b]], r[VALUE[b]] - r[VALUE[a]], r['ref'] - r[VALUE[b]]])

# Remaining losers under GH16run (all 196 rows).
losers = [r for r in sizes if not (r['GH16run_bytes'] < r['ref'])]
with open(os.path.join(RES, 'remaining_losers.csv'), 'w', newline='', encoding='utf-8') as f:
    w = csv.writer(f); w.writerow(['item','layout','category','bucket','ref','W8','GW8','GH16','GH16run_bytes','shortfall_bytes_GH16run','shortfall_bytes_GH16','type'])
    for r in sorted(losers, key=lambda x: (x['category'], x['item'], x['layout'])):
        w.writerow([r['item'], r['layout'], r['category'], r['bucket'], r['ref'], r['W8'], r['GW8'], r['GH16'], r['GH16run_bytes'], r['GH16run_bytes'] - r['ref'], r['GH16'] - r['ref'], 'QOY' if r['layout'] != 'rgb24' else 'QOI'])

# Mode-selection totals (GH16; GH16run uses same per-block modes for non-zero blocks).
modes = load(os.path.join(RES, 'h16_mode_totals.csv'))
for r in modes:
    for k in r:
        if k not in ('item','layout'): r[k] = int(r[k])
def sum_modes(rs):
    out = collections.Counter()
    for r in rs:
        for k in r:
            if k not in ('item','layout'): out[k] += r[k]
    return dict(out)
mode_all = sum_modes(modes)
assert mode_all['blocks'] == mode_all['fixed_wins'] + mode_all['rice_wins']
mode_by = collections.OrderedDict()
for (cat, bkt, lay), rs in groups_b.items():
    ids = {(r['item'], r['layout']) for r in rs}
    mode_by[cat + '/' + bkt + '/' + lay] = sum_modes([m for m in modes if (m['item'], m['layout']) in ids])

# Mode CSV by bucket
with open(os.path.join(RES, 'mode_summary_by_bucket.csv'), 'w', newline='', encoding='utf-8') as f:
    cols = ['blocks','fixed_wins','rice_wins','width0','width1','width2','width3','width4','width5','width6','width7','width8','k0','k1','k2','k3','k4','k5','k6','rice_beats_fixed_count']
    w = csv.writer(f); w.writerow(['bucket_key'] + cols)
    for k, v in mode_by.items(): w.writerow([k] + [v.get(c, 0) for c in cols])

# Exact-vs-approx rounding from comparison JSON.
with open(os.path.join(RES, 'compare_review_runs.json')) as f: cr = json.load(f)

summary = {
    'rows': len(sizes),
    'counts_by_group': counts,
    'review_expected_match': not mismatch,
    'aggregate_by_selection': agg,
    'bucket_summary': bucket_rows,
    'flips': flips,
    'remaining_losers': [{k: r[k] for k in ('item','layout','category','bucket','ref','W8','GW8','GH16','GH16run_bytes')} for r in losers],
    'mode_totals_all_layouts': mode_all,
    'mode_totals_by_bucket': mode_by,
    'compare_review_sizes': json.load(open(os.path.join(RES, 'compare_review_sizes.json'))),
    'compare_review_runs': cr,
}
with open(os.path.join(RES, 'summary.json'), 'w', encoding='utf-8') as f: json.dump(summary, f, ensure_ascii=False, indent=2)

print('counts (review columns):')
for g in GROUPS:
    print(f"  {g}: n={counts[g]['n']} " + ' '.join(f'{m}={counts[g][m]}' for m in REVIEW_MODELS))
print('aggregate (unique non-NV12, all layouts):')
for g in ['不重复计 NV12','全部布局']:
    print(' ', g, {m: round(agg[g][m + '_pct_vs_ref'], 4) for m in REVIEW_MODELS + ['W16','GW16']})
print('mode totals:', {k: mode_all[k] for k in ['blocks','fixed_wins','rice_wins','k0','k1','k2','k3','k4','k5','k6','rice_beats_fixed_count']})
print('remaining losers:', [(r['item'], r['layout'], r['GH16run_bytes'] - r['ref']) for r in sorted(losers, key=lambda x: (x['category'], x['item'], x['layout']))])
print('flips:', {k: (v['gained'], v['lost']) for k, v in flips.items()})
