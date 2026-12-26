#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Round-8 holdout: join upstream baseline + review-rate7-rule estimates, compute win/tie/loss and summaries (anonymous)."""
import csv, json, sys
from datetime import datetime, timezone
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
RES = HERE / 'results'

def load_csv(p):
    return list(csv.DictReader(open(p, encoding='utf-8')))

def agg(rows, cand):
    n = len(rows)
    if n == 0: return None
    up = sum(r['upstream_bytes'] for r in rows); cb = sum(r[cand] for r in rows); px = sum(r['pixels'] for r in rows)
    win = sum(1 for r in rows if r[cand] < r['upstream_bytes'])
    tie = sum(1 for r in rows if r[cand] == r['upstream_bytes'])
    loss = n - win - tie
    margins = sorted(((r['upstream_bytes'] - r[cand]) * 100.0 / r['upstream_bytes'], r['id']) for r in rows if r[cand] < r['upstream_bytes'])
    worst_win = None
    if margins:
        worst_win = {'id': margins[0][1], 'save_pct': round(margins[0][0], 4)}
    best_win = None
    if margins:
        best_win = {'id': margins[-1][1], 'save_pct': round(margins[-1][0], 4)}
    return {'streams': n, 'pixels': px, 'upstream_bytes': up, 'candidate_bytes': cb,
            'upstream_bpp': round(8.0 * up / px, 6), 'candidate_bpp': round(8.0 * cb / px, 6),
            'delta_bytes': cb - up, 'delta_pct': round(100.0 * (cb - up) / up, 4),
            'strict_smaller': win, 'equal': tie, 'strict_larger': loss,
            'worst_win': worst_win, 'best_win': best_win}

def group_summary(rows, cand, keys):
    groups = {}
    for r in rows:
        k = tuple(r[x] for x in keys)
        groups.setdefault(k, []).append(r)
    out = []
    for k in sorted(groups):
        rs = groups[k]
        rec = dict(zip(keys, k)); rec.update(agg(rs, cand)); out.append(rec)
    return out

def make_rows(base, est):
    er = {r['id']: r for r in est if r['layout'] == 'rgb24'}
    ey = {r['id']: r for r in est if r['layout'] == 'i420'}
    rows = []; mismatches = []
    for b in base:
        lay = b['layout']
        if lay not in ('rgb24', 'i420'): continue
        e = er.get(b['id']) if lay == 'rgb24' else ey.get(b['id'])
        if e is None: raise SystemExit('missing estimate for ' + b['id'] + ' ' + lay)
        if lay == 'rgb24':
            cand = 'rgb_maskUp'; cname = 'maskUp'; cb = int(e[cand])
            if int(e['ref_est']) != int(b['bytes']):
                mismatches.append({'id': b['id'], 'layout': lay, 'ref_est': e['ref_est'], 'baseline': b['bytes']})
            up_codec = 'qoi'
        else:
            cand = 'i420_up'; cname = 'up'; cb = int(e[cand]); up_codec = 'qoy'
        upb = int(b['bytes']); px = int(b['pixels'])
        row = {'id': b['id'], 'category': b['category'], 'group': b['group'], 'layout': lay, 'width': int(b['width']),
               'height': int(b['height']), 'pixels': px, 'upstream': b['upstream'] or up_codec, 'upstream_bytes': upb,
               'upstream_bpp': round(8.0 * upb / px, 6), 'candidate': cname, 'candidate_bytes': cb,
               'candidate_bpp': round(8.0 * cb / px, 6), 'delta_bytes': cb - upb,
               'delta_pct': round(100.0 * (cb - upb) / upb, 4),
               'verdict': 'smaller' if cb < upb else ('equal' if cb == upb else 'larger')}
        # context candidates (all from estimator; bytes)
        for k, ck in [('rgb_gw', 'gw8'), ('rgb_run', 'run'), ('rgb_mask', 'mask'), ('rgb_c64', 'c64'), ('rgb_mix', 'mix'),
                      ('i420_gh16', 'gh16'), ('i420_run', 'i420_run'), ('i420_copy', 'copy'), ('i420_span', 'span')]:
            if k in e and e[k] != '':
                row['ctx_' + ck + '_bytes'] = int(e[k]); row['ctx_' + ck + '_delta_pct'] = round(100.0 * (int(e[k]) - upb) / upb, 4)
        rows.append(row)
    return rows, mismatches

def main():
    base = load_csv(RES / 'upstream_baseline.csv')
    est = load_csv(RES / 'est_review_rate7.csv')
    rows, mismatches = make_rows(base, est)
    for r in rows:
        r['_cand'] = r['candidate_bytes']
    with open(RES / 'estimate_streams.csv', 'w', newline='', encoding='utf-8') as f:
        cols = ['id', 'category', 'group', 'layout', 'width', 'height', 'pixels', 'upstream', 'upstream_bytes', 'upstream_bpp',
                'candidate', 'candidate_bytes', 'candidate_bpp', 'delta_bytes', 'delta_pct', 'verdict']
        extra = [k for k in rows[0] if k not in cols and not k.startswith('ctx_')]
        ctxcols = [k for k in rows[0] if k.startswith('ctx_')]
        w = csv.DictWriter(f, fieldnames=cols + ctxcols, extrasaction='ignore'); w.writeheader(); w.writerows(rows)
    rgb = [r for r in rows if r['layout'] == 'rgb24']
    y = [r for r in rows if r['layout'] == 'i420']
    # upstream baseline of all streams (including nv12) for reference
    baseline_all = {}
    for b in base:
        c = baseline_all.setdefault(b['layout'], {'streams': 0, 'pixels': 0, 'bytes': 0})
        c['streams'] += 1; c['pixels'] += int(b['pixels']); c['bytes'] += int(b['bytes'])
    for c in baseline_all.values():
        c['bpp'] = round(8.0 * c['bytes'] / c['pixels'], 6)
    summary = {'schema': 'qoi-next-round8-holdout-estimate-summary-v1',
               'generated_utc': datetime.now(timezone.utc).strftime('%Y-%m-%dT%H:%M:%SZ'),
               'rule': 'review-rate7 rgb.ps1 maskUp (rgb24) and i420.ps1 up (i420); estimator port verified 105/105 RGB rows x 25 cols and 175/175 I420 rows x 6 cols against review-rate7/rgb.csv,i420.csv',
               'mismatch_ref_est_vs_qoi_baseline': mismatches,
               'csv_rows': len(rows),
               'rgb24': {'candidate': 'maskUp',
                         'all': agg(rgb, 'candidate_bytes'),
                         'by_category': group_summary(rgb, 'candidate_bytes', ['category']),
                         'by_group': group_summary(rgb, 'candidate_bytes', ['category', 'group'])},
               'i420': {'candidate': 'up',
                        'all': agg(y, 'candidate_bytes'),
                        'by_category': group_summary(y, 'candidate_bytes', ['category']),
                        'by_group': group_summary(y, 'candidate_bytes', ['category', 'group'])},
               'upstream_baseline_by_layout': baseline_all}
    (RES / 'estimate_summary.json').write_text(json.dumps(summary, ensure_ascii=False, indent=1), encoding='utf-8')
    print('=== RGB24 maskUp vs QOI ===')
    a = summary['rgb24']['all']; print(a)
    for t in summary['rgb24']['by_category']: print(t['category'], t['streams'], t['strict_smaller'], t['equal'], t['strict_larger'], t['delta_pct'], 'worst', t['worst_win'])
    print('=== I420 up vs QOY ===')
    a = summary['i420']['all']; print(a)
    for t in summary['i420']['by_category']: print(t['category'], t['streams'], t['strict_smaller'], t['equal'], t['strict_larger'], t['delta_pct'], 'worst', t['worst_win'])
    print('=== baseline by layout ==='); print(json.dumps(baseline_all, indent=1))
    print('mismatch ref_est vs qoi baseline:', len(mismatches), mismatches[:5])
    print('=== losers/ties ===')
    for r in rows:
        if r['verdict'] != 'smaller': print(r['id'], r['category'], r['layout'], r['upstream_bytes'], r['candidate_bytes'], r['delta_pct'])

if __name__ == '__main__':
    main()
