#!/usr/bin/env python3
"""Summarize ablation CSVs: baseline validation, row-start-zero cost, strip64 cost."""
import csv, json, hashlib
from pathlib import Path
ROOT = Path(__file__).resolve().parents[4]
S = Path(__file__).resolve().parents[1]
R = S / 'results'
def load(tag):
    rows = list(csv.DictReader((R / ('ablation_' + tag + '.csv')).open()))
    for r in rows:
        for k in ('width', 'height', 'raw_bytes', 'stream_bytes', 'rt_ok'): r[k] = int(r[k])
    return rows
base, a, b = load('base'), load('rowzero'), load('strip64')
cmb = load('combined')
assert len(base) == 762, len(base)
key = lambda r: (r['manifest'], r['id'])
bm = {key(r): r for r in base}; am = {key(r): r for r in a}; sm = {key(r): r for r in b}; cm = {key(r): r for r in cmb}
assert set(bm) == set(am) == set(sm) == set(cm)
# baseline cross-check against c99ref16 results/bytes_summary.json
summary = json.load(open(ROOT / 'research/qoi-next/c99ref16/results/bytes_summary.json'))
their = {x['manifest']: x for x in summary}
base_by_manifest = {}
for r in base: base_by_manifest.setdefault(r['manifest'], 0); base_by_manifest[r['manifest']] += r['stream_bytes']
checks = []
for m, tot in base_by_manifest.items():
    t = their.get(m + '.tsv') or their.get(m)
    if t is not None:
        checks.append({'manifest': m, 'runner_base': tot, 'c99ref16_report': t.get('qnc3_bytes'), 'match': tot == t.get('qnc3_bytes')})
total_base = sum(r['stream_bytes'] for r in base)
total_a = sum(r['stream_bytes'] for r in a)
total_b = sum(r['stream_bytes'] for r in b)
total_c = sum(r['stream_bytes'] for r in cmb)
layout_of = lambda r: r['id'] and r['manifest']
def layout_group(r):
    m = r['manifest']
    if m.startswith(('rgb_',)) or m.startswith('new4_rgba') is False and 'rgb' in m and 'rgba' not in m: return 'rgb24'
    if 'rgba' in m: return 'rgba32'
    if 'yuva' in m: return 'yuva420p'
    return 'i420'
# robust layout from manifest name
def lay(m):
    if 'rgba' in m: return 'rgba32'
    if 'rgb' in m: return 'rgb24'
    if 'yuva' in m: return 'yuva420p'
    return 'i420'
out = {
    'items': len(base),
    'total_base_bytes': total_base,
    'rowzero_bytes': total_a, 'rowzero_delta': total_a - total_base,
    'strip64_bytes': total_b, 'strip64_delta': total_b - total_base,
    'combined_bytes': total_c, 'combined_delta': total_c - total_base,
    'roundtrip_failures': {'base': sum(1 for r in base if not r['rt_ok']), 'rowzero': sum(1 for r in a if not r['rt_ok']), 'strip64': sum(1 for r in b if not r['rt_ok']), 'combined': sum(1 for r in cmb if not r['rt_ok']) },
    'baseline_crosscheck': checks,
    'layouts': {},
    'manifests': {},
    'changed_items': {
        'rowzero': sum(1 for k in bm if am[k]['stream_bytes'] != bm[k]['stream_bytes']),
        'strip64': sum(1 for k in bm if sm[k]['stream_bytes'] != bm[k]['stream_bytes']),
        'combined': sum(1 for k in bm if cm[k]['stream_bytes'] != bm[k]['stream_bytes']),
    },
    'rgb_sha_identical_rowzero': None,
    'per_item_max_delta': {},
}
for L in ('rgb24', 'rgba32', 'i420', 'yuva420p'):
    ks = [k for k in bm if lay(k[0]) == L]
    tb = sum(bm[k]['stream_bytes'] for k in ks); ta = sum(am[k]['stream_bytes'] for k in ks); ts = sum(sm[k]['stream_bytes'] for k in ks); tc = sum(cm[k]['stream_bytes'] for k in ks)
    out['layouts'][L] = {'items': len(ks), 'base': tb, 'rowzero_delta': ta - tb, 'rowzero_pct': 100.0 * (ta - tb) / tb if tb else 0.0,
                         'strip64_delta': ts - tb, 'strip64_pct': 100.0 * (ts - tb) / tb if tb else 0.0,
                         'combined_delta': tc - tb, 'combined_pct': 100.0 * (tc - tb) / tb if tb else 0.0,
                         'rowzero_changed': sum(1 for k in ks if am[k]['stream_bytes'] != bm[k]['stream_bytes']),
                         'strip64_changed': sum(1 for k in ks if sm[k]['stream_bytes'] != bm[k]['stream_bytes']),
                         'combined_changed': sum(1 for k in ks if cm[k]['stream_bytes'] != bm[k]['stream_bytes'])}
for m in sorted(base_by_manifest):
    ks = [k for k in bm if k[0] == m]
    tb = sum(bm[k]['stream_bytes'] for k in ks); ta = sum(am[k]['stream_bytes'] for k in ks); ts = sum(sm[k]['stream_bytes'] for k in ks)
    out['manifests'][m] = {'items': len(ks), 'layout': lay(m), 'base': tb, 'rowzero_delta': ta - tb, 'rowzero_pct': 100.0 * (ta - tb) / tb if tb else 0.0,
                           'strip64_delta': ts - tb, 'strip64_pct': 100.0 * (ts - tb) / tb if tb else 0.0}
# rowzero should leave RGB/RGBA streams byte-identical
rgb_items = [k for k in bm if lay(k[0]) in ('rgb24', 'rgba32')]
out['rgb_sha_identical_rowzero'] = all(am[k]['stream_bytes'] == bm[k]['stream_bytes'] for k in rgb_items)
for tag, tab in (('rowzero', am), ('strip64', sm)):
    diffs = [(k[0] + '/' + k[1], tab[k]['stream_bytes'] - bm[k]['stream_bytes']) for k in bm]
    worst = sorted(diffs, key=lambda x: -x[1])[:5]
    best = sorted(diffs, key=lambda x: x[1])[:5]
    out['per_item_max_delta'][tag] = {'worst': worst, 'best': best}
(R / 'ablation_summary.json').write_text(json.dumps(out, indent=1))
lines = []
lines.append('CUDA/SIMT byte ablation (14 manifests, %d items; baseline c99ref16 qoi_next.h)' % len(base))
lines.append('baseline total stream bytes: %d' % total_base)
lines.append('row-start LEFT=0 (YUV only): delta %+d B (%+.4f%%); changed items %d' % (total_a - total_base, 100.0 * (total_a - total_base) / total_base, out['changed_items']['rowzero']))
lines.append('64-row strip reset (hflags=1): delta %+d B (%+.4f%%); changed items %d' % (total_b - total_base, 100.0 * (total_b - total_base) / total_base, out['changed_items']['strip64']))
lines.append('combined rowzero+strip64: delta %+d B (%+.4f%%); changed items %d' % (total_c - total_base, 100.0 * (total_c - total_base) / total_base, out['changed_items']['combined']))
lines.append('roundtrip failures: base=%d rowzero=%d strip64=%d combined=%d' % (out['roundtrip_failures']['base'], out['roundtrip_failures']['rowzero'], out['roundtrip_failures']['strip64'], out['roundtrip_failures']['combined']))
lines.append('baseline cross-check vs c99ref16 bytes_summary: %s' % ('ALL MATCH' if checks and all(c['match'] for c in checks) else 'CHECK ' + str([c for c in checks if not c['match']])))
lines.append('')
lines.append('%-10s %5s %14s %22s %22s %22s' % ('layout', 'items', 'base_bytes', 'rowzero_delta', 'strip64_delta', 'combined_delta'))
for L, d in out['layouts'].items():
    lines.append('%-10s %5d %14d %+10d (%+.4f%%) %+10d (%+.4f%%) %+10d (%+.4f%%)' % (L, d['items'], d['base'], d['rowzero_delta'], d['rowzero_pct'], d['strip64_delta'], d['strip64_pct'], d['combined_delta'], d['combined_pct']))
lines.append('')
lines.append('%-14s %5s %5s %14s %12s %14s %12s' % ('manifest', 'items', 'lay', 'base', 'rowzero', 'strip64', 'rw_pct'))
for m, d in out['manifests'].items():
    lines.append('%-14s %5d %5s %14d %+10d %+12d %+10.4f%%' % (m, d['items'], d['layout'], d['base'], d['rowzero_delta'], d['strip64_delta'], d['rowzero_pct']))
(R / 'ablation_summary.txt').write_text('\n'.join(lines) + '\n')
print('\n'.join(lines))
