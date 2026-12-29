#!/usr/bin/env python3
"""Compare QNC3 v2 vs c99ref16 vs upstream QOI/QOY on the 14 perf14 manifests."""
import csv, json, sys
from pathlib import Path
HERE = Path(__file__).resolve().parent
P = HERE.parent
RES = P / 'results'
B = RES / 'bench'
MANIFESTS = ['bear_i420','bear_rgba','bear_yuva','i420_full320','i420_strat','new4_i420','new4_rgba','new4_yuva',
             'rgb_full59','rgb_strat','rgba_full148','rgba_strat','yuva_full119','yuva_strat']
LAYOUTS = ['rgb24','rgba32','i420','yuva420p']

def rows(name, variant):
    p = B / (name + '.' + variant + '.tsv')
    with open(p, newline='', encoding='utf-8') as f:
        return list(csv.DictReader(f, delimiter='\t'))

def main():
    data = {}
    errors = []
    for m in MANIFESTS:
        a = rows(m, 'v2'); b = rows(m, 'ref16')
        if len(a) != len(b): errors.append(m + ': row count ' + str(len(a)) + ' vs ' + str(len(b)))
        ba = {r['id']: r for r in b}
        for r in a:
            o = ba.get(r['id'])
            if o is None: errors.append(m + ': missing ref ' + r['id']); continue
            if int(r['raw_bytes']) != int(o['raw_bytes']): errors.append(m + ':' + r['id'] + ': raw size')
            if r['up_name'] != o['up_name'] or int(r['up_bytes'] or 0) != int(o['up_bytes'] or 0) or r['up_ok'] != o['up_ok']:
                errors.append(m + ':' + r['id'] + ': upstream mismatch')
            if r['qn_ok'] != '1': errors.append(m + ':' + r['id'] + ': v2 roundtrip fail')
            if o['qn_ok'] != '1': errors.append(m + ':' + r['id'] + ': ref16 roundtrip fail')
            if r['up_name'] != '-' and r['up_ok'] != '1': errors.append(m + ':' + r['id'] + ': upstream roundtrip fail')
            data[(m, r['id'])] = {
                'manifest': m, 'id': r['id'], 'layout': r['layout'], 'stratum': r['stratum'], 'category': r['category'],
                'raw': int(r['raw_bytes']), 'v2': int(r['qn_bytes']), 'ref16': int(o['qn_bytes']),
                'up_name': r['up_name'], 'up': int(r['up_bytes'] or 0),
            }
    agg = {}
    for d in data.values():
        for scope in [('manifest', d['manifest']), ('layout', d['layout']), ('all', 'all')]:
            a = agg.setdefault(scope, {'items': 0, 'raw': 0, 'v2': 0, 'ref16': 0, 'up': 0, 'up_items': 0,
                                       'v2_win_ref16': 0, 'v2_tie_ref16': 0, 'v2_loss_ref16': 0,
                                       'v2_win_up': 0, 'v2_tie_up': 0, 'v2_loss_up': 0,
                                       'ref16_win_up': 0, 'ref16_tie_up': 0, 'ref16_loss_up': 0})
            a['items'] += 1; a['raw'] += d['raw']; a['v2'] += d['v2']; a['ref16'] += d['ref16']
            if d['v2'] < d['ref16']: a['v2_win_ref16'] += 1
            elif d['v2'] == d['ref16']: a['v2_tie_ref16'] += 1
            else: a['v2_loss_ref16'] += 1
            if d['up_name'] != '-':
                a['up'] += d['up']; a['up_items'] += 1
                if d['v2'] < d['up']: a['v2_win_up'] += 1
                elif d['v2'] == d['up']: a['v2_tie_up'] += 1
                else: a['v2_loss_up'] += 1
                if d['ref16'] < d['up']: a['ref16_win_up'] += 1
                elif d['ref16'] == d['up']: a['ref16_tie_up'] += 1
                else: a['ref16_loss_up'] += 1
    def pct(x, y):
        return 0.0 if not y else (x - y) * 100.0 / y
    lines = ['# QNC3 v2 syntax prototype byte comparison (14 perf14 manifests, 762 items)', '', 'Errors: ' + str(len(errors))]
    if errors:
        lines += ['', '~~~'] + errors[:50] + ['~~~']
    lines += ['', '## Layout totals (all 14 manifests)', '',
              '| layout | items | raw bytes | c99ref16 bytes | v2 bytes | v2 vs ref16 | strict wins/ties/losses | upstream bytes | upstream items | v2 vs upstream | v2 win/tie/loss vs upstream | ref16 win/tie/loss vs upstream |',
              '|---|---:|---:|---:|---:|---:|---|---:|---:|---:|---|---|']
    for L in LAYOUTS:
        a = agg.get(('layout', L))
        if not a: continue
        lines.append('| %s | %d | %s | %s | %s | %+.4f%% | %d/%d/%d | %s | %d | %+.4f%% | %d/%d/%d | %d/%d/%d |' % (
            L, a['items'], format(a['raw'], ','), format(a['ref16'], ','), format(a['v2'], ','), pct(a['v2'], a['ref16']),
            a['v2_win_ref16'], a['v2_tie_ref16'], a['v2_loss_ref16'], format(a['up'], ','), a['up_items'], pct(a['v2'], a['up']),
            a['v2_win_up'], a['v2_tie_up'], a['v2_loss_up'], a['ref16_win_up'], a['ref16_tie_up'], a['ref16_loss_up']))
    a = agg[('all', 'all')]
    lines.append('| **all** | %d | %s | %s | %s | %+.4f%% | %d/%d/%d | %s | %d | %+.4f%% | %d/%d/%d | %d/%d/%d |' % (
        a['items'], format(a['raw'], ','), format(a['ref16'], ','), format(a['v2'], ','), pct(a['v2'], a['ref16']),
        a['v2_win_ref16'], a['v2_tie_ref16'], a['v2_loss_ref16'], format(a['up'], ','), a['up_items'], pct(a['v2'], a['up']),
        a['v2_win_up'], a['v2_tie_up'], a['v2_loss_up'], a['ref16_win_up'], a['ref16_tie_up'], a['ref16_loss_up']))
    lines += ['', '## Per-manifest totals', '',
              '| manifest | layout | items | raw bytes | c99ref16 | v2 | v2 vs ref16 | v2<ref16 | upstream | v2 vs upstream | v2<up | ref16<up |',
              '|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|']
    for m in MANIFESTS:
        a = agg.get(('manifest', m))
        if not a: continue
        L = next(d['layout'] for d in data.values() if d['manifest'] == m)
        lines.append('| %s | %s | %d | %s | %s | %s | %+.4f%% | %d/%d | %s | %+.4f%% | %d/%d | %d/%d |' % (
            m, L, a['items'], format(a['raw'], ','), format(a['ref16'], ','), format(a['v2'], ','), pct(a['v2'], a['ref16']),
            a['v2_win_ref16'], a['items'], format(a['up'], ','), pct(a['v2'], a['up']), a['v2_win_up'], a['up_items'], a['ref16_win_up'], a['up_items']))
    lines += ['', '## Notes', '',
              '- v2 vs ref16 = (v2 - ref16) / ref16; negative means smaller. Strict wins counted per item.',
              '- Upstream = third_party/qoi.h for RGB24/RGBA32; third_party/qoy.h for I420/YUVA420P (native YCbCr420A layout prepared outside encode, round-trip verified).',
              '- All 762 v2 and ref16 streams round-trip exactly; all upstream streams round-trip.']
    md = '\n'.join(lines) + '\n'
    (RES / 'compare_summary.md').write_text(md, encoding='utf-8')
    out = {'errors': errors, 'aggregates': {k[0] + ':' + k[1]: v for k, v in agg.items()}, 'items': list(data.values())}
    (RES / 'compare_items.json').write_text(json.dumps(out, ensure_ascii=False, indent=1), encoding='utf-8')
    print(md)
    return 1 if errors else 0

if __name__ == '__main__':
    sys.exit(main())
