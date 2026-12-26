#!/usr/bin/env python3
"""Round-6 realset summary: anonymous CSV tables + SUMMARY.md from screen/round JSON.
Reads:  results/screen.json (all items, 1 sample), results/round{1,2,3}.json (representative, 25 samples)
Writes: results/*.csv, results/SUMMARY.md, results/checks.json
No source names or paths are read or written here; only anonymous IDs from the harness.
"""
import collections, csv, json, math, statistics
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
RES = HERE / 'results'

def med(xs):
    xs = [x for x in xs if x is not None]
    return statistics.median(xs) if xs else float('nan')

def bucket(r):
    c = r['category']
    if c == 'auto':
        return 'auto_3840x2160' if r['width'] == 3840 else 'auto_1920x1536'
    if c == 'window':
        return 'window_alpha_diag' if r['alpha_varying'] else 'window_opaque'
    if c == 'game':
        return 'game_alpha_diag' if r['alpha_varying'] else 'game_opaque'
    return 'photo'

BUCKET_ORDER = ['auto_3840x2160', 'auto_1920x1536', 'window_opaque', 'window_alpha_diag',
                'game_opaque', 'game_alpha_diag', 'photo']

def wcsv(path, rows, fields):
    with open(path, 'w', newline='', encoding='utf-8') as f:
        w = csv.DictWriter(f, fieldnames=fields, extrasaction='ignore')
        w.writeheader()
        for r in rows:
            w.writerow({k: r.get(k, '') for k in fields})

def main():
    checks = {}
    # ---------------- all-item screening: bpp + coverage ----------------
    screen = json.loads((RES / 'screen.json').read_text(encoding='utf-8'))
    srows = screen['rows']
    streams = {}
    for r in srows:
        k = (r['item'], r['layout'])
        d = streams.setdefault(k, {'meta': r, 'geom_dec': {}, 'geom_enc': {}, 'base': {}})
        if r['codec'] == 'geom' and r['direction'] == 'decode':
            d['geom_dec'][r['policy']] = r
        elif r['codec'] == 'geom' and r['direction'] == 'encode':
            d['geom_enc'][r['policy']] = r
        elif r['codec'] in ('lz4', 'qoi', 'qoy'):
            d['base'].setdefault(r['codec'], {})[r['direction']] = r
    all_rows = []
    for (item, layout), d in streams.items():
        m = d['meta']; g = d['geom_dec']; ge = d['geom_enc']; b = d['base']
        g24 = g.get('2_4'); g245 = g.get('2_4_5')
        for p in ('2_4', '2_4_5'):
            for rr in (g.get(p), ge.get(p)):
                if rr is not None: assert abs(rr['bpp'] - g[p]['bpp']) < 1e-12, ('bpp mismatch', item, layout, p)
        assert g24 and g245
        lz = b.get('lz4', {}).get('decode'); alt = b.get('qoi', {}).get('decode') or b.get('qoy', {}).get('decode')
        all_rows.append({
            'item': item, 'category': m['category'], 'group': m['group'], 'bucket': bucket(m),
            'width': m['width'], 'height': m['height'], 'pixels': m['pixels'], 'has_alpha': m['has_alpha'],
            'alpha_varying': m['alpha_varying'], 'layout': layout,
            'bpp_2_4': g24['bpp'], 'bpp_2_4_5': g245['bpp'], 'bytes_2_4': g24['stream_bytes'], 'bytes_2_4_5': g245['stream_bytes'],
            'delta_bpp_pct': 100.0 * (g245['bpp'] - g24['bpp']) / g24['bpp'],
            'lz4_bpp': lz['bpp'] if lz else None,
            'alt_codec': 'qoi' if 'qoi' in b else ('qoy' if 'qoy' in b else ''),
            'alt_bpp': alt['bpp'] if alt else None,
        })
    all_rows.sort(key=lambda r: (BUCKET_ORDER.index(r['bucket']), r['item'], r['layout']))
    fields = ['item', 'category', 'group', 'bucket', 'width', 'height', 'pixels', 'has_alpha', 'alpha_varying', 'layout',
              'bpp_2_4', 'bpp_2_4_5', 'bytes_2_4', 'bytes_2_4_5', 'delta_bpp_pct', 'lz4_bpp', 'alt_codec', 'alt_bpp']
    wcsv(RES / 'all_streams.csv', all_rows, fields)

    groups = collections.defaultdict(list)
    for r in all_rows: groups[(r['bucket'], r['layout'])].append(r)
    all_sum = []
    for (bk, lay), rs in sorted(groups.items(), key=lambda kv: (BUCKET_ORDER.index(kv[0][0]), kv[0][1])):
        px = sum(r['pixels'] for r in rs)
        w24 = sum(r['bpp_2_4'] * r['pixels'] for r in rs) / px
        w245 = sum(r['bpp_2_4_5'] * r['pixels'] for r in rs) / px
        lz = sum(r['lz4_bpp'] * r['pixels'] for r in rs if r['lz4_bpp'] is not None) / sum(r['pixels'] for r in rs if r['lz4_bpp'] is not None)
        altpx = sum(r['pixels'] for r in rs if r['alt_bpp'] is not None)
        alt = sum(r['alt_bpp'] * r['pixels'] for r in rs if r['alt_bpp'] is not None) / altpx if altpx else float('nan')
        altcodec = rs[0]['alt_codec'] if altpx else ''
        all_sum.append({
            'bucket': bk, 'layout': lay, 'n_items': len(rs), 'pixels': px,
            'bpp_2_4': w24, 'bpp_2_4_5': w245, 'delta_pct': 100.0 * (w245 - w24) / w24,
            'lz4_bpp': lz, 'alt_codec': altcodec, 'alt_bpp': alt,
            'ratio_vs_lz4': w245 / lz if lz else None,
            'ratio_vs_alt': w245 / alt if alt == alt else None,
            'item_median_ratio_vs_alt': med([r['bpp_2_4_5'] / r['alt_bpp'] for r in rs if r['alt_bpp']]),
            'sum_bytes_2_4_5': sum(r['bytes_2_4_5'] for r in rs),
            'ge_6bpp_items': sum(1 for r in rs if r['bpp_2_4_5'] >= 6.0),
        })
    wcsv(RES / 'all_streams_summary.csv', all_sum,
         ['bucket', 'layout', 'n_items', 'pixels', 'bpp_2_4', 'bpp_2_4_5', 'delta_pct', 'lz4_bpp', 'alt_codec', 'alt_bpp',
          'ratio_vs_lz4', 'ratio_vs_alt', 'item_median_ratio_vs_alt', 'sum_bytes_2_4_5', 'ge_6bpp_items'])
    checks['screen'] = {'rows': len(srows), 'item_layout_pairs': screen['item_layout_pairs'], 'items': screen['items_selected'],
                        'perf_available': screen['perf_available'], 'loadavg_start': screen['loadavg_at_start'], 'loadavg_end': screen['loadavg_at_end']}

    # ---------------- representative rounds ----------------
    rounds = {}
    for rd in (1, 2, 3):
        p = RES / ('round%d.json' % rd)
        if p.exists(): rounds[rd] = json.loads(p.read_text(encoding='utf-8'))
    checks['rounds_loaded'] = sorted(rounds)
    checks['round_meta'] = {}
    rep_raw = []
    for rd, d in rounds.items():
        checks['round_meta'][str(rd)] = {'samples': d['samples'], 'warmup': d['warmup'], 'cpu_pinned': d['cpu_pinned'],
                                          'loadavg_start': d['loadavg_at_start'], 'loadavg_end': d['loadavg_at_end'],
                                          'rows': len(d['rows']), 'item_layout_pairs': d['item_layout_pairs'],
                                          'perf_available': d['perf_available'], 'perf_multiplexed_any': d['perf_multiplexed_any'],
                                          'compiler': d['compiler'], 'build_flags': d['build_flags']}
        for r in d['rows']:
            rr = dict(r); rr['round'] = rd; rr['bucket'] = bucket(r); rep_raw.append(rr)
    rep_fields = ['round', 'item', 'category', 'group', 'bucket', 'width', 'height', 'pixels', 'alpha_varying', 'layout',
                  'codec', 'policy', 'direction', 'op', 'input_bytes', 'stream_bytes', 'bpp', 'samples', 'median_ns', 'p5_ns',
                  'p95_ns', 'min_ns', 'max_ns', 'mpps', 'p95_mpps', 'median_hw_cycles', 'median_hw_instr', 'median_branches',
                  'median_branch_misses', 'hw_cycles_per_input_byte', 'instr_per_input_byte', 'branches_per_input_byte',
                  'branch_misses_per_input_byte', 'loadavg_before', 'loadavg_after']
    wcsv(RES / 'rep_item_rounds.csv', rep_raw, rep_fields)

    piv = collections.defaultdict(dict)
    for r in rep_raw: piv[(r['item'], r['layout'], r['op'])][r['round']] = r
    rds = sorted(rounds)
    piv_out = []
    for (item, lay, op), byrd in sorted(piv.items()):
        r0 = byrd[rds[0]]; assert all(abs(byrd[x]['bpp'] - r0['bpp']) < 1e-12 for x in rds)
        row = {'item': item, 'category': r0['category'], 'group': r0['group'], 'bucket': bucket(r0), 'width': r0['width'], 'height': r0['height'],
               'alpha_varying': r0['alpha_varying'], 'layout': lay, 'codec': r0['codec'], 'policy': r0['policy'], 'direction': r0['direction'], 'op': op,
               'bpp': r0['bpp'], 'stream_bytes': r0['stream_bytes'], 'input_bytes': r0['input_bytes']}
        for x in rds:
            row['mpps_r%d' % x] = byrd[x]['mpps']
            row['p95us_r%d' % x] = byrd[x]['p95_ns'] / 1000.0
            row['instrB_r%d' % x] = byrd[x]['instr_per_input_byte']
            row['median_us_r%d' % x] = byrd[x]['median_ns'] / 1000.0
        mpps_vals = [byrd[x]['mpps'] for x in rds]
        row['mpps_median'] = med(mpps_vals); row['mpps_min'] = min(mpps_vals); row['mpps_max'] = max(mpps_vals)
        row['ge2g_rounds'] = sum(1 for v in mpps_vals if v >= 2000.0); row['ge2g_all'] = int(row['ge2g_rounds'] == len(rds))
        row['p95us_median'] = med([byrd[x]['p95_ns'] / 1000.0 for x in rds])
        row['instrB_median'] = med([byrd[x]['instr_per_input_byte'] for x in rds])
        row['median_us_median'] = med([byrd[x]['median_ns'] / 1000.0 for x in rds])
        piv_out.append(row)
    pfields = ['item', 'category', 'group', 'bucket', 'width', 'height', 'alpha_varying', 'layout', 'codec', 'policy', 'direction', 'op',
               'bpp', 'stream_bytes', 'input_bytes', 'mpps_median', 'mpps_min', 'mpps_max', 'ge2g_rounds', 'ge2g_all', 'p95us_median',
               'instrB_median', 'median_us_median']
    for x in rds:
        pfields += ['mpps_r%d' % x, 'p95us_r%d' % x, 'instrB_r%d' % x, 'median_us_r%d' % x]
    wcsv(RES / 'rep_items.csv', piv_out, pfields)

    pg = collections.defaultdict(list)
    for row in piv_out: pg[(row['bucket'], row['layout'], row['codec'], row['policy'], row['direction'])].append(row)
    rep_sum = []
    for (bk, lay, codec, policy, direction), rs in sorted(pg.items(), key=lambda kv: (BUCKET_ORDER.index(kv[0][0]), kv[0][1], kv[0][4], kv[0][2], kv[0][3])):
        n = len(rs)
        rwm = []
        for x in rds:
            tot_px = 0.0; tot_us = 0.0
            for r in rs:
                us = r['median_us_r%d' % x]
                tot_px += r['mpps_r%d' % x] * us  # pixels = MP/s * microseconds
                tot_us += us
            rwm.append(tot_px / tot_us if tot_us > 0 else float('nan'))
        instr_w = []
        for x in rds:
            num = sum(r['instrB_r%d' % x] * r['input_bytes'] for r in rs if r['instrB_r%d' % x] == r['instrB_r%d' % x])
            den = sum(r['input_bytes'] for r in rs if r['instrB_r%d' % x] == r['instrB_r%d' % x])
            instr_w.append(num / den if den else float('nan'))
        pxw = [r['mpps_r%d' % rds[0]] * r['median_us_r%d' % rds[0]] for r in rs]
        total_px = sum(pxw)
        bpp_w = sum(r['bpp'] * w for r, w in zip(rs, pxw)) / total_px if total_px else float('nan')
        out = {'bucket': bk, 'layout': lay, 'codec': codec, 'policy': policy, 'direction': direction, 'n_items': n,
               'pixels': int(round(total_px)), 'bpp_weighted': bpp_w,
               'wmpps_median': med(rwm), 'wmpps_min': min(rwm), 'wmpps_max': max(rwm),
               'item_median_mpps': med([r['mpps_median'] for r in rs]),
               'ge2g_items_all_rounds': sum(1 for r in rs if r['ge2g_all']),
               'instr_b_weighted': med(instr_w),
               'p95us_item_median': med([r['p95us_median'] for r in rs]),
               'total_stream_bytes': sum(r['stream_bytes'] for r in rs),
               'n_rounds': len(rds)}
        for i, x in enumerate(rds): out['wmpps_r%d' % x] = rwm[i]
        rep_sum.append(out)
    sf = ['bucket', 'layout', 'codec', 'policy', 'direction', 'n_items', 'pixels', 'bpp_weighted', 'wmpps_r1', 'wmpps_r2', 'wmpps_r3',
          'wmpps_median', 'wmpps_min', 'wmpps_max', 'item_median_mpps', 'ge2g_items_all_rounds', 'instr_b_weighted',
          'p95us_item_median', 'total_stream_bytes', 'n_rounds']
    wcsv(RES / 'rep_summary.csv', rep_sum, sf)

    keymap = {(r['item'], r['layout'], r['op']): r for r in piv_out}
    vb = []
    itemkeys = sorted(set((r['item'], r['layout']) for r in piv_out if r['codec'] == 'geom' and r['policy'] == '2_4'))
    for (item, lay) in itemkeys:
        for pol in ('2_4', '2_4_5'):
            gd = keymap.get((item, lay, 'geom-dec-' + pol)); ge = keymap.get((item, lay, 'geom-enc-' + pol))
            hd = keymap.get((item, lay, 'hot-dec-' + pol)); ld = keymap.get((item, lay, 'lz4-dec')); le = keymap.get((item, lay, 'lz4-enc'))
            ad = keymap.get((item, lay, 'qoi-dec')) or keymap.get((item, lay, 'qoy-dec'))
            ae = keymap.get((item, lay, 'qoi-enc')) or keymap.get((item, lay, 'qoy-enc'))
            if not gd or not ge or not hd or not ld: continue
            altname = 'qoi' if (item, lay, 'qoi-dec') in keymap else ('qoy' if ad else '')
            def ratio(a, b):
                if a is None or b is None or b != b or b == 0: return None
                return a / b
            vb.append({'item': item, 'category': gd['category'], 'group': gd['group'], 'bucket': gd['bucket'], 'width': gd['width'], 'height': gd['height'],
                       'alpha_varying': gd['alpha_varying'], 'layout': lay, 'policy': pol,
                       'bpp_geom': gd['bpp'], 'bpp_lz4': ld['bpp'], 'alt_codec': altname, 'bpp_alt': ad['bpp'] if ad else None,
                       'bpp_ratio_vs_lz4': ratio(gd['bpp'], ld['bpp']), 'bpp_ratio_vs_alt': ratio(gd['bpp'], ad['bpp']) if ad else None,
                       'geom_dec_mpps': gd['mpps_median'], 'hot_dec_mpps': hd['mpps_median'], 'lz4_dec_mpps': ld['mpps_median'], 'alt_dec_mpps': ad['mpps_median'] if ad else None,
                       'dec_speedup_vs_hot': ratio(gd['mpps_median'], hd['mpps_median']), 'dec_speedup_vs_lz4': ratio(gd['mpps_median'], ld['mpps_median']), 'dec_speedup_vs_alt': ratio(gd['mpps_median'], ad['mpps_median']) if ad else None,
                       'geom_enc_mpps': ge['mpps_median'], 'lz4_enc_mpps': le['mpps_median'] if le else None, 'alt_enc_mpps': ae['mpps_median'] if ae else None,
                       'enc_speedup_vs_lz4': ratio(ge['mpps_median'], le['mpps_median']) if le else None, 'enc_speedup_vs_alt': ratio(ge['mpps_median'], ae['mpps_median']) if ae else None,
                       'geom_dec_instrB': gd['instrB_median'], 'hot_dec_instrB': hd['instrB_median'], 'lz4_dec_instrB': ld['instrB_median'], 'alt_dec_instrB': ad['instrB_median'] if ad else None,
                       'geom_enc_instrB': ge['instrB_median'], 'lz4_enc_instrB': le['instrB_median'] if le else None, 'alt_enc_instrB': ae['instrB_median'] if ae else None,
                       'geom_dec_p95us': gd['p95us_median'], 'geom_enc_p95us': ge['p95us_median'],
                       'geom_dec_ge2g_all': gd['ge2g_all'], 'geom_dec_ge2g_rounds': gd['ge2g_rounds'],
                       'geom_enc_ge2g_all': ge['ge2g_all'], 'geom_enc_ge2g_rounds': ge['ge2g_rounds']})
    wcsv(RES / 'rep_vs_baseline.csv', vb, list(vb[0].keys()) if vb else [])

    ev = []
    for (item, lay) in itemkeys:
        for pol in ('2_4', '2_4_5'):
            ge0 = keymap.get((item, lay, 'geom-enc-' + pol)); le0 = keymap.get((item, lay, 'lz4-enc'))
            if not ge0 or not le0: continue
            row = {'item': item, 'category': ge0['category'], 'bucket': ge0['bucket'], 'layout': lay, 'width': ge0['width'], 'height': ge0['height'],
                   'alpha_varying': ge0['alpha_varying'], 'policy': pol, 'geom_bytes': ge0['stream_bytes'], 'lz4_bytes': le0['stream_bytes'],
                   'bytes_ok': int(ge0['stream_bytes'] < le0['stream_bytes'])}
            passes = 0
            for x in rds:
                gg = [r for r in rep_raw if r['round'] == x and r['item'] == item and r['layout'] == lay and r['op'] == 'geom-enc-' + pol][0]
                ll = [r for r in rep_raw if r['round'] == x and r['item'] == item and r['layout'] == lay and r['op'] == 'lz4-enc'][0]
                t_ok = int(gg['median_ns'] < ll['median_ns']); i_ok = int(gg['instr_per_input_byte'] < ll['instr_per_input_byte'])
                row['time_ok_r%d' % x] = t_ok; row['instr_ok_r%d' % x] = i_ok
                row['pass_r%d' % x] = int(row['bytes_ok'] and t_ok and i_ok); passes += row['pass_r%d' % x]
            row['rounds_passed'] = passes; row['rounds_total'] = len(rds); row['all_rounds_pass'] = int(passes == len(rds))
            ev.append(row)
    evf = ['item', 'category', 'bucket', 'layout', 'width', 'height', 'alpha_varying', 'policy', 'geom_bytes', 'lz4_bytes', 'bytes_ok',
           'time_ok_r1', 'time_ok_r2', 'time_ok_r3', 'instr_ok_r1', 'instr_ok_r2', 'instr_ok_r3', 'pass_r1', 'pass_r2', 'pass_r3',
           'rounds_passed', 'rounds_total', 'all_rounds_pass']
    wcsv(RES / 'rep_encode_vs_lz4.csv', ev, evf)
    evs = []
    scopes = BUCKET_ORDER + ['ALL']
    for bk in scopes:
        for lay in ('rgb24', 'i420', 'nv12'):
            for pol in ('2_4', '2_4_5'):
                rs = [r for r in ev if r['layout'] == lay and r['policy'] == pol and (bk == 'ALL' or r['bucket'] == bk)]
                if not rs: continue
                o = {'bucket': bk, 'layout': lay, 'policy': pol, 'n_items': len(rs), 'bytes_win_items': sum(r['bytes_ok'] for r in rs),
                     'all_rounds_pass_items': sum(r['all_rounds_pass'] for r in rs),
                     'all_rounds_pass_pct': 100.0 * sum(r['all_rounds_pass'] for r in rs) / len(rs)}
                for x in rds:
                    o['pass_items_r%d' % x] = sum(r['pass_r%d' % x] for r in rs)
                    o['time_win_r%d' % x] = sum(r['time_ok_r%d' % x] for r in rs)
                    o['instr_win_r%d' % x] = sum(r['instr_ok_r%d' % x] for r in rs)
                o['rounds_passed_total'] = sum(r['rounds_passed'] for r in rs); o['rounds_total'] = sum(r['rounds_total'] for r in rs)
                evs.append(o)
    wcsv(RES / 'rep_encode_vs_lz4_summary.csv', evs,
         ['bucket', 'layout', 'policy', 'n_items', 'bytes_win_items', 'pass_items_r1', 'pass_items_r2', 'pass_items_r3',
          'time_win_r1', 'time_win_r2', 'time_win_r3', 'instr_win_r1', 'instr_win_r2', 'instr_win_r3',
          'rounds_passed_total', 'rounds_total', 'all_rounds_pass_items', 'all_rounds_pass_pct'])

    checks['round_rows'] = {str(rd): len(d['rows']) for rd, d in rounds.items()}
    checks['verified_calls_rep'] = sum(len(d['rows']) * (d['samples'] + d['warmup']) for d in rounds.values())
    checks['verified_calls_screen'] = len(srows) * (screen['samples'] + screen['warmup'])
    (RES / 'checks.json').write_text(json.dumps(checks, ensure_ascii=False, indent=1), encoding='utf-8')

    # ---------------- SUMMARY.md ----------------
    L = []
    L.append('# QOI Next round-6 realset 结果摘要（自动生成）')
    L.append('')
    L.append('本文件由 summarize.py 从匿名化 JSON 生成；来源文件名、源路径、窗口标题等不出现在本文件或任何 CSV 中。原始数据只在 ignored bin/qoi-next-research/data/round6/。')
    L.append('')
    L.append('## 1. 全量筛查（118 items / 196 item-layout pairs / 1960 rows；1 sample，仅用于码率与覆盖，不作速度结论）')
    L.append('')
    L.append('| bucket | layout | n | 2_4 bpp | 2_4_5 bpp | Δ% | LZ4 bpp | 参照 | 参照 bpp | 2_4_5/参照(加权) | 逐项比值中位 | 2_4_5≥6bpp 项 |')
    L.append('|---|---|---:|---:|---:|---:|---:|---|---:|---:|---:|---:|')
    for r in all_sum:
        L.append('| %s | %s | %d | %.4f | %.4f | %+.2f | %.4f | %s | %.4f | %.3f | %.3f | %d/%d |' % (
            r['bucket'], r['layout'], r['n_items'], r['bpp_2_4'], r['bpp_2_4_5'], r['delta_pct'], r['lz4_bpp'], r['alt_codec'], r['alt_bpp'],
            r['ratio_vs_alt'], r['item_median_ratio_vs_alt'], r['ge_6bpp_items'], r['n_items']))
    L.append('')
    L.append('逐项码率见 all_streams.csv，分组见 all_streams_summary.csv。')
    L.append('')
    L.append('## 2. 代表性 25 样本 × 3 轮（39 items / 84 pairs / 每轮 840 rows）')
    L.append('')
    for x in rds:
        m = checks['round_meta'][str(x)]
        L.append('- 第%d轮: samples=%d warmup=%d cpu=%d rows=%d loadavg %s → %s perf=%s multiplexed=%s' % (
            x, m['samples'], m['warmup'], m['cpu_pinned'], m['rows'], m['loadavg_start'], m['loadavg_end'], m['perf_available'], m['perf_multiplexed_any']))
    L.append('')
    rs = rep_sum
    def sel(bk, lay, codec, policy, direction):
        for r in rs:
            if r['bucket'] == bk and r['layout'] == lay and r['codec'] == codec and r['policy'] == policy and r['direction'] == direction: return r
        return None
    def trio(x):
        if not x: return '—'
        return '%.0f/%.0f/%.0f → %.0f' % (x.get('wmpps_r1', 0), x.get('wmpps_r2', 0), x.get('wmpps_r3', 0), x['wmpps_median'])
    L.append('### 2.1 解码：几何/lean-hot/对照 codec（加权 MP/s，三轮；instr/B 为三轮加权中位）')
    L.append('')
    L.append('| bucket | layout | n | geom 2_4 (r1/r2/r3 → med) | geom 2_4_5 (r1/r2/r3 → med) | hot 2_4_5 med | LZ4 dec med | QOI/QOY dec med | geom2_4_5 instr/B | ≥2G 全轮 | P95 µs 项中位 |')
    L.append('|---|---|---:|---|---|---|---|---|---:|---:|---:|')
    for bk in BUCKET_ORDER:
        for lay in ('rgb24', 'i420', 'nv12'):
            a = sel(bk, lay, 'geom', '2_4', 'decode'); b = sel(bk, lay, 'geom', '2_4_5', 'decode')
            if not a or not b: continue
            h = sel(bk, lay, 'hot', '2_4_5', 'decode'); lz = sel(bk, lay, 'lz4', '', 'decode')
            alt = sel(bk, lay, 'qoi', '', 'decode') or sel(bk, lay, 'qoy', '', 'decode')
            L.append('| %s | %s | %d | %s | %s | %.0f | %.0f | %.0f | %.3f | %d/%d | %.1f |' % (
                bk, lay, a['n_items'], trio(a), trio(b), h['wmpps_median'], lz['wmpps_median'], alt['wmpps_median'], b['instr_b_weighted'], b['ge2g_items_all_rounds'], b['n_items'], b['p95us_item_median']))
    L.append('')
    L.append('### 2.2 编码：几何 vs LZ4 / QOI / QOY（加权 MP/s，三轮）')
    L.append('')
    L.append('| bucket | layout | n | geom enc 2_4 med | geom enc 2_4_5 med | LZ4 enc med | QOI/QOY enc med | geom2_4_5 enc instr/B | geom2_4_5 enc P95 µs |')
    L.append('|---|---|---:|---:|---:|---:|---:|---:|---:|')
    for bk in BUCKET_ORDER:
        for lay in ('rgb24', 'i420', 'nv12'):
            a = sel(bk, lay, 'geom', '2_4', 'encode'); b = sel(bk, lay, 'geom', '2_4_5', 'encode')
            if not a or not b: continue
            lz = sel(bk, lay, 'lz4', '', 'encode'); alt = sel(bk, lay, 'qoi', '', 'encode') or sel(bk, lay, 'qoy', '', 'encode')
            L.append('| %s | %s | %d | %.0f | %.0f | %.0f | %.0f | %.3f | %.1f |' % (
                bk, lay, a['n_items'], a['wmpps_median'], b['wmpps_median'], lz['wmpps_median'], alt['wmpps_median'], b['instr_b_weighted'], b['p95us_item_median']))
    L.append('')
    L.append('### 2.3 编码三指标同轮对照 LZ4（完整字节数、耗时、instr/B 三项均更低才记该轮通过）')
    L.append('')
    L.append('| bucket | layout | policy | n | bytes 更低 | 逐轮通过 r1/r2/r3 | 轮通过合计 | 三轮全过 |')
    L.append('|---|---|---|---:|---:|---|---:|---:|')
    for r in evs:
        if r['bucket'] == 'ALL' or r['n_items'] == 0: continue
        L.append('| %s | %s | %s | %d | %d/%d | %s/%s/%s | %d/%d | %d/%d (%.0f%%) |' % (
            r['bucket'], r['layout'], r['policy'], r['n_items'], r['bytes_win_items'], r['n_items'],
            r.get('pass_items_r1', ''), r.get('pass_items_r2', ''), r.get('pass_items_r3', ''), r['rounds_passed_total'], r['rounds_total'],
            r['all_rounds_pass_items'], r['n_items'], r['all_rounds_pass_pct']))
    L.append('')
    L.append('逐项见 rep_items.csv、rep_vs_baseline.csv、rep_encode_vs_lz4.csv。')
    L.append('')
    (RES / 'SUMMARY.md').write_text('\n'.join(L) + '\n', encoding='utf-8')
    print('wrote summary; rounds loaded:', rds, 'screen rows:', len(srows), 'rep rows:', len(rep_raw))
    print('all_streams_summary rows', len(all_sum), 'rep_summary rows', len(rep_sum), 'rep_items rows', len(piv_out), 'vs_lz4 rows', len(evs))

if __name__ == '__main__':
    main()