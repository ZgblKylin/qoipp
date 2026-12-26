#!/usr/bin/env python3
"""Round-8 ui-control summary: joins RGB24/I420 metrics with upstream baseline and
produces the aggregate CSVs and headline numbers used by REPORT.md.
Reads only research/qoi-next/ui-control/results/*.csv|json; writes only the same results/ dir.
"""
import csv, json, math, statistics as st
from collections import defaultdict
from pathlib import Path
import numpy as np

HERE = Path(__file__).resolve().parent
RES = HERE / 'results'

FACTORS = ['layout', 'layout_name', 'aa', 'blur_px', 'shadow', 'backdrop']

def read(name):
    with open(RES / name, newline='', encoding='utf-8-sig') as f:
        return list(csv.DictReader(f))

def write(name, rows, cols):
    with open(RES / name, 'w', newline='', encoding='utf-8') as f:
        w = csv.DictWriter(f, fieldnames=cols, lineterminator='\n')
        w.writeheader()
        for r in rows:
            w.writerow({k: r.get(k, '') for k in cols})

def num(v):
    try: return int(v)
    except: return float(v)

def load():
    rgb = read('rgb_metrics.csv')
    yuv = read('i420_metrics.csv')
    up = read('upstream_baseline.csv')
    assert len(rgb) == 72 and len(yuv) == 72 and len(up) == 144, (len(rgb), len(yuv), len(up))
    key_cols = set(['id', 'layout', 'layout_name', 'aa', 'blur_px', 'shadow', 'backdrop'])
    for r in rgb:
        for k in list(r):
            if k not in key_cols: r[k] = int(r[k])
    for r in yuv:
        for k in list(r):
            if k not in key_cols: r[k] = int(r[k])
    upr = {r['id']: r for r in up if r['layout'] == 'rgb24'}
    upy = {r['id']: r for r in up if r['layout'] == 'i420'}
    assert len(upr) == 72 and len(upy) == 72
    for r in rgb:
        r['qoi_bytes'] = int(upr[r['id']]['bytes'])
        assert r['qoi_bytes'] == r['ref'], r['id']
    for r in yuv:
        r['qoy_bytes'] = int(upy[r['id']]['bytes'])
    return rgb, yuv, upr, upy

def cfg(r):
    return f"{r['aa']}/blur{r['blur_px']}/shadow{r['shadow']}/{r['backdrop']}"

def pct(a, b): return 100.0 * a / b if b else float('nan')

def build_item_summary(rgb, yuv):
    y = {r['id']: r for r in yuv}
    rows = []
    for r in rgb:
        px = r['px']; ref = r['qoi_bytes']
        eq = r['eq']; near = r['near']
        full_groups = r['flat'] + r['sparse'] + r['dense']
        q = {
            'id': r['id'], 'layout': r['layout'], 'layout_name': r['layout_name'],
            'aa': r['aa'], 'blur_px': r['blur_px'], 'shadow': r['shadow'], 'backdrop': r['backdrop'],
            'uniq_rgb': r['uniq_rgb'], 'px': px,
            'qoi_bytes': ref, 'qoi_bpp': round(8.0 * ref / px, 6),
            'eq_px': eq, 'eq_share_pct': round(pct(eq, px), 4),
            'near_px': near, 'near_share_pct': round(pct(near, px), 4),
            'near_nonrepeat_pct': round(pct(near, px - eq), 4),
            'delta_le1_share_pct': round(pct(r['delta_le1'], px), 4),
            'idx_px': r['idx'], 'idx_share_pct': round(pct(r['idx'], px), 4),
            'up_px': r['up'], 'up_share_pct': round(pct(r['up'], px), 4),
            'gw8_bytes': r['gw'], 'gw8_delta_pct': round(100.0 * (r['gw'] - ref) / ref, 4),
            'gw8_run_bytes': r['run'], 'gw8_run_delta_pct': round(100.0 * (r['run'] - ref) / ref, 4),
            'mask_bytes': r['mask'], 'mask_delta_pct': round(100.0 * (r['mask'] - ref) / ref, 4),
            'maskup_bytes': r['maskUp'], 'maskup_delta_pct': round(100.0 * (r['maskUp'] - ref) / ref, 4),
            'mix512_delta_pct': round(100.0 * (r['mix512'] - ref) / ref, 4),
            'mix_delta_pct': round(100.0 * (r['mix'] - ref) / ref, 4),
            'noidx_delta_pct': round(100.0 * (r['noidx'] - ref) / ref, 4),
            'noRun_delta_pct': round(100.0 * (r['noRun'] - ref) / ref, 4),
            'gw8_win': int(r['gw'] < ref), 'gw8_run_win': int(r['run'] < ref),
            'mask_win': int(r['mask'] < ref), 'maskup_win': int(r['maskUp'] < ref),
            'mix512_win': int(r['mix512'] < ref), 'mix_win': int(r['mix'] < ref),
            'qoi_run_bytes': r['qoi_run_bytes'], 'qoi_index_bytes': r['qoi_index_bytes'],
            'qoi_diff_bytes': r['qoi_diff_bytes'], 'qoi_luma_bytes': r['qoi_luma_bytes'],
            'qoi_raw_bytes': r['qoi_raw_bytes'],
            'qoi_run_byte_pct': round(pct(r['qoi_run_bytes'], ref), 4),
            'qoi_index_byte_pct': round(pct(r['qoi_index_bytes'], ref), 4),
            'qoi_diff_byte_pct': round(pct(r['qoi_diff_bytes'], ref), 4),
            'qoi_luma_byte_pct': round(pct(r['qoi_luma_bytes'], ref), 4),
            'qoi_raw_byte_pct': round(pct(r['qoi_raw_bytes'], ref), 4),
            'qoi_run_px_pct': round(pct(r['qoi_run_px'], px), 4),
            'qoi_index_px_pct': round(pct(r['qoi_index_px'], px), 4),
            'qoi_diff_px_pct': round(pct(r['qoi_diff_px'], px), 4),
            'qoi_luma_px_pct': round(pct(r['qoi_luma_px'], px), 4),
            'qoi_raw_px_pct': round(pct(r['qoi_raw_px'], px), 4),
            'eq_runs': r['eq_runs'], 'eq_run_mean': round(eq / r['eq_runs'], 4) if r['eq_runs'] else 0,
            'eq_run_max': r['eq_run_max'],
            'near_runs': r['near_runs'], 'near_run_mean': round(near / r['near_runs'], 4) if r['near_runs'] else 0,
            'near_run_max': r['near_run_max'],
            'near_ge4_pct': round(pct(r['near_in_runs_ge4'], near), 4),
            'near_ge8_pct': round(pct(r['near_in_runs_ge8'], near), 4),
            'eq_over62_runs': r['eq_runs_over62'],
            'flat_groups': r['flat'], 'sparse_groups': r['sparse'], 'dense_groups': r['dense'],
            'flat_group_pct': round(pct(r['flat'], full_groups), 4),
            'sparse_group_pct': round(pct(r['sparse'], full_groups), 4),
            'dense_group_pct': round(pct(r['dense'], full_groups), 4),
            'flat_gw8_bits': r['flatbits'], 'sparse_gw8_bits': r['spbits'], 'dense_gw8_bits': r['debits'],
        }
        yv = y[r['id']]
        assert yv['layout'] == r['layout'] and yv['aa'] == r['aa'] and yv['blur_px'] == r['blur_px'] and yv['shadow'] == r['shadow'] and yv['backdrop'] == r['backdrop']
        qoy = yv['qoy_bytes']
        q.update({
            'qoy_bytes': qoy,
            'i420_gh16_bytes': yv['i420_gh16'], 'i420_gh16_delta_pct': round(100.0 * (yv['i420_gh16'] - qoy) / qoy, 4),
            'i420_run_bytes': yv['i420_gh16_run'], 'i420_run_delta_pct': round(100.0 * (yv['i420_gh16_run'] - qoy) / qoy, 4),
            'i420_copy_bytes': yv['i420_gh16_copy'], 'i420_copy_delta_pct': round(100.0 * (yv['i420_gh16_copy'] - qoy) / qoy, 4),
            'i420_up_bytes': yv['i420_gh16_up'], 'i420_up_delta_pct': round(100.0 * (yv['i420_gh16_up'] - qoy) / qoy, 4),
            'i420_span_bytes': yv['i420_gh16_span'], 'i420_span_delta_pct': round(100.0 * (yv['i420_gh16_span'] - qoy) / qoy, 4),
            'i420_span_win': int(yv['i420_gh16_span'] < qoy),
            'i420_up_win': int(yv['i420_gh16_up'] < qoy),
            'i420_copy_win': int(yv['i420_gh16_copy'] < qoy),
        })
        rows.append(q)
    return rows

def add_factor_summary(rgb, yuv, rows):
    byid = {r['id']: r for r in rows}
    out = []
    def agg(list_ids, extra):
        rs = [byid[i] for i in list_ids]
        n = len(rs)
        d = {'n': n, 'near_share_pct': round(st.mean(r['near_share_pct'] for r in rs), 4),
             'eq_share_pct': round(st.mean(r['eq_share_pct'] for r in rs), 4),
             'qoi_bpp': round(st.mean(r['qoi_bpp'] for r in rs), 4),
             'gw8_delta_pct': round(st.mean(r['gw8_delta_pct'] for r in rs), 3),
             'mask_delta_pct': round(st.mean(r['mask_delta_pct'] for r in rs), 3),
             'maskup_delta_pct': round(st.mean(r['maskup_delta_pct'] for r in rs), 3),
             'i420_span_delta_pct': round(st.mean(r['i420_span_delta_pct'] for r in rs), 3),
             'i420_gh16_delta_pct': round(st.mean(r['i420_gh16_delta_pct'] for r in rs), 3),
             'qoi_run_byte_pct': round(st.mean(r['qoi_run_byte_pct'] for r in rs), 3),
             'qoi_index_byte_pct': round(st.mean(r['qoi_index_byte_pct'] for r in rs), 3),
             'qoi_diff_byte_pct': round(st.mean(r['qoi_diff_byte_pct'] for r in rs), 3),
             'qoi_luma_byte_pct': round(st.mean(r['qoi_luma_byte_pct'] for r in rs), 3),
             'qoi_raw_byte_pct': round(st.mean(r['qoi_raw_byte_pct'] for r in rs), 3),
             'near_run_mean': round(st.mean(r['near_run_mean'] for r in rs), 3),
             'near_ge4_pct': round(st.mean(r['near_ge4_pct'] for r in rs), 3),
             'maskup_wins': sum(r['maskup_win'] for r in rs),
             'gw8_wins': sum(r['gw8_win'] for r in rs),
             'span_wins': sum(r['i420_span_win'] for r in rs)}
        d.update(extra)
        return d
    all_rows = rgb
    for factor, levels in [('layout', ['A', 'B', 'C']), ('aa', ['bin', 'gray', 'ss4']),
                           ('blur_px', ['0', '0.8']), ('shadow', ['0', '1']),
                           ('backdrop', ['flat', 'acrylic'])]:
        for lv in levels:
            ids = [r['id'] for r in all_rows if r[factor] == lv]
            out.append(agg(ids, {'factor': factor, 'level': lv}))
    cols = ['factor', 'level', 'n', 'near_share_pct', 'eq_share_pct', 'qoi_bpp', 'gw8_delta_pct',
            'mask_delta_pct', 'maskup_delta_pct', 'i420_gh16_delta_pct', 'i420_span_delta_pct',
            'qoi_run_byte_pct', 'qoi_index_byte_pct', 'qoi_diff_byte_pct', 'qoi_luma_byte_pct',
            'qoi_raw_byte_pct', 'near_run_mean', 'near_ge4_pct', 'maskup_wins', 'gw8_wins', 'span_wins']
    write('factor_summary.csv', out, cols)
    out2 = []
    for lay in ['A', 'B', 'C']:
        for factor, levels in [('aa', ['bin', 'gray', 'ss4']), ('blur_px', ['0', '0.8']),
                               ('shadow', ['0', '1']), ('backdrop', ['flat', 'acrylic'])]:
            for lv in levels:
                ids = [r['id'] for r in all_rows if r['layout'] == lay and r[factor] == lv]
                d = agg(ids, {'layout': lay, 'factor': factor, 'level': lv})
                out2.append(d)
    write('factor_summary_by_layout.csv', out2, ['layout'] + cols)

def build_effects(rgb, rows):
    byid = {r['id']: r for r in rows}
    rf = {r['id']: r for r in rgb}
    def near(r): return byid[r['id']]['near_share_pct']
    def mu(r): return byid[r['id']]['maskup_delta_pct']
    def bpp(r): return byid[r['id']]['qoi_bpp']
    def gw(r): return byid[r['id']]['gw8_delta_pct']
    def pairs(factor, on, off, pred=None):
        dd = defaultdict(dict)
        for r in rgb:
            if pred and not pred(r): continue
            k = tuple((kk, r[kk]) for kk in ('layout', 'aa', 'blur_px', 'shadow', 'backdrop') if kk != factor)
            dd[k][r[factor]] = r
        res = []
        for k, v in dd.items():
            if on in v and off in v: res.append((v[on], v[off]))
        return res
    rows_out = []
    specs = [('backdrop', 'flat', 'acrylic', None, 'all'),
             ('shadow', '0', '1', None, 'all'),
             ('blur_px', '0', '0.8', None, 'all'),
             ('aa', 'bin', 'gray', None, 'all'),
             ('aa', 'gray', 'ss4', None, 'all'),
             ('aa', 'bin', 'ss4', None, 'all'),
             ('aa', 'bin', 'gray', lambda r: r['backdrop'] == 'flat' and r['blur_px'] == '0' and r['shadow'] == '0', 'flat,noBlur,noShadow'),
             ('aa', 'gray', 'ss4', lambda r: r['backdrop'] == 'flat' and r['blur_px'] == '0' and r['shadow'] == '0', 'flat,noBlur,noShadow'),
             ('blur_px', '0', '0.8', lambda r: r['backdrop'] == 'flat' and r['shadow'] == '0', 'flat,noShadow'),
             ('shadow', '0', '1', lambda r: r['backdrop'] == 'flat' and r['blur_px'] == '0', 'flat,noBlur')]
    for factor, off, on, pred, subset in specs:
        ps = pairs(factor, on, off, pred)
        dn = [near(a) - near(b) for a, b in ps]
        db = [bpp(a) - bpp(b) for a, b in ps]
        dm = [mu(a) - mu(b) for a, b in ps]
        dg = [gw(a) - gw(b) for a, b in ps]
        rows_out.append({'toggle': factor, 'from': off, 'to': on, 'subset': subset, 'n_pairs': len(ps),
                         'near_delta_pp_mean': round(st.mean(dn), 3), 'near_delta_pp_min': round(min(dn), 3),
                         'near_delta_pp_max': round(max(dn), 3), 'qoi_bpp_delta_mean': round(st.mean(db), 4),
                         'maskup_delta_pp_mean': round(st.mean(dm), 2), 'maskup_delta_pp_min': round(min(dm), 2),
                         'maskup_delta_pp_max': round(max(dm), 2), 'gw8_delta_pp_mean': round(st.mean(dg), 2)})
    write('near_effects.csv', rows_out, ['toggle', 'from', 'to', 'subset', 'n_pairs', 'near_delta_pp_mean',
          'near_delta_pp_min', 'near_delta_pp_max', 'qoi_bpp_delta_mean', 'maskup_delta_pp_mean',
          'maskup_delta_pp_min', 'maskup_delta_pp_max', 'gw8_delta_pp_mean'])
    return rows_out

def pearson(a, b):
    a = np.asarray(a, float); b = np.asarray(b, float)
    if a.std() == 0 or b.std() == 0: return float('nan')
    return float(np.corrcoef(a, b)[0, 1])
def spearman(a, b):
    ra = np.argsort(np.argsort(a)); rb = np.argsort(np.argsort(b))
    return pearson(ra, rb)
def ols(y, cols, names):
    X = np.column_stack([np.ones(len(y))] + cols); y = np.asarray(y, float)
    beta, *_ = np.linalg.lstsq(X, y, rcond=None); pred = X @ beta
    ss_res = float(((y - pred) ** 2).sum()); ss_tot = float(((y - y.mean()) ** 2).sum())
    return float(1 - ss_res / ss_tot), [float(x) for x in beta], ['intercept'] + list(names)

def dm(rows, key, levels):
    return [[1.0 if r[key] == l else 0.0 for r in rows] for l in levels[1:]]

def build_models(rgb, rows):
    near = [r['near_share_pct'] for r in rows]
    eq = [r['eq_share_pct'] for r in rows]
    mu = [r['maskup_delta_pct'] for r in rows]
    gw = [r['gw8_delta_pct'] for r in rows]
    nrm = [r['near_run_mean'] for r in rows]
    ge4 = [r['near_ge4_pct'] for r in rows]
    lay = dm(rows, 'layout', ['A', 'B', 'C']); aa = dm(rows, 'aa', ['bin', 'gray', 'ss4'])
    bl = dm(rows, 'blur_px', ['0', '0.8']); sh = dm(rows, 'shadow', ['0', '1']); bg = dm(rows, 'backdrop', ['flat', 'acrylic'])
    out = []
    def add(response, model, predictors, r2, beta=None, names=None):
        coefs = ''
        if beta is not None:
            coefs = ';'.join(f'{n}={v:.5g}' for n, v in zip(names, beta))
        out.append({'response': response, 'model': model, 'predictors': predictors, 'n': len(rows),
                    'r2': round(r2, 4), 'coefficients': coefs})
    for lab, cols, ns in [('layout', lay, ['layout=B', 'layout=C']), ('aa', aa, ['aa=gray', 'aa=ss4']),
                          ('blur', bl, ['blur=0.8']), ('shadow', sh, ['shadow=1']),
                          ('backdrop', bg, ['backdrop=acrylic'])]:
        r2, beta, names = ols(near, cols, ns); add('near_share_pct', f'{lab}_only', lab, r2, beta, names)
    allm = lay + aa + bl + sh + bg
    names = ['layout=B', 'layout=C', 'aa=gray', 'aa=ss4', 'blur=0.8', 'shadow=1', 'backdrop=acrylic']
    r2, beta, names = ols(near, allm, names); add('near_share_pct', 'all_main_effects', 'layout+aa+blur+shadow+backdrop', r2, beta, names)
    def inter(a, b): return [[x * y for x, y in zip(ca, cb)] for ca in a for cb in b]
    two = allm + inter(lay, aa) + inter(lay, bl) + inter(lay, sh) + inter(lay, bg) + inter(aa, bl) + inter(aa, sh) + inter(aa, bg) + inter(bl, sh) + inter(bl, bg) + inter(sh, bg)
    r2, beta, names = ols(near, two, [f'x{i}' for i in range(len(two))]); add('near_share_pct', 'main_plus_2way', 'all main + all 2-way', r2)
    for resp, yv in [('maskup_delta_pct', mu), ('gw8_delta_pct', gw)]:
        r2, beta, names = ols(yv, [near], ['near_share_pct']); add(resp, 'near_only', 'near_share_pct', r2, beta, names)
        r2, beta, names = ols(yv, [eq], ['eq_share_pct']); add(resp, 'eq_only', 'eq_share_pct', r2, beta, names)
        r2, beta, names = ols(yv, [near, eq], ['near_share_pct', 'eq_share_pct']); add(resp, 'near_plus_eq', 'near_share_pct+eq_share_pct', r2, beta, names)
        r2, beta, names = ols(yv, [near, eq, nrm], ['near_share_pct', 'eq_share_pct', 'near_run_mean']); add(resp, 'near_plus_eq_plus_nearRunMean', 'near_share_pct+eq_share_pct+near_run_mean', r2, beta, names)
        r2, beta, names = ols(yv, [near, eq, ge4], ['near_share_pct', 'eq_share_pct', 'near_ge4_pct']); add(resp, 'near_plus_eq_plus_nearGe4', 'near_share_pct+eq_share_pct+near_ge4_pct', r2, beta, names)
        r2, beta, names = ols(yv, allm, names); add(resp, 'factor_main_effects', 'layout+aa+blur+shadow+backdrop', r2, beta, names)
        r2, beta, names = ols(yv, [near, eq, nrm] + allm, ['near_share_pct', 'eq_share_pct', 'near_run_mean'] + names); add(resp, 'near_eq_nearRunMean_plus_factors', 'near+eq+near_run_mean+factor dummies', r2, beta, names)
    write('near_models.csv', out, ['response', 'model', 'predictors', 'n', 'r2', 'coefficients'])
    return out

def build_corr(rows):
    out = []
    def add(label, subset):
        near = [r['near_share_pct'] for r in subset]; eq = [r['eq_share_pct'] for r in subset]
        mu = [r['maskup_delta_pct'] for r in subset]; gw = [r['gw8_delta_pct'] for r in subset]
        out.append({'subset': label, 'n': len(subset),
                    'pearson_near_maskup': round(pearson(near, mu), 4),
                    'spearman_near_maskup': round(spearman(near, mu), 4),
                    'pearson_near_gw8': round(pearson(near, gw), 4),
                    'spearman_near_gw8': round(spearman(near, gw), 4),
                    'pearson_eq_maskup': round(pearson(eq, mu), 4),
                    'spearman_eq_maskup': round(spearman(eq, mu), 4)})
    add('all72', rows)
    for lay in ['A', 'B', 'C']: add(f'layout_{lay}', [r for r in rows if r['layout'] == lay])
    add('flat36', [r for r in rows if r['backdrop'] == 'flat'])
    add('acrylic36', [r for r in rows if r['backdrop'] == 'acrylic'])
    add('flat_noBlur_noShadow9', [r for r in rows if r['backdrop'] == 'flat' and r['blur_px'] == '0' and r['shadow'] == '0'])
    write('correlations.csv', out, ['subset', 'n', 'pearson_near_maskup', 'spearman_near_maskup', 'pearson_near_gw8', 'spearman_near_gw8', 'pearson_eq_maskup', 'spearman_eq_maskup'])
    return out

def build_pairs(rows, max_pairs=24):
    pairs = []
    for i in range(len(rows)):
        for j in range(i + 1, len(rows)):
            a = rows[i]; b = rows[j]
            if a['layout'] != b['layout']: continue
            dn = abs(a['near_share_pct'] - b['near_share_pct']); dmu = abs(a['maskup_delta_pct'] - b['maskup_delta_pct'])
            if dn <= 0.6 and dmu >= 8.0:
                pairs.append({'id_a': a['id'], 'id_b': b['id'], 'layout': a['layout'],
                              'near_a_pct': a['near_share_pct'], 'near_b_pct': b['near_share_pct'], 'near_diff_pp': round(dn, 3),
                              'maskup_delta_a_pct': a['maskup_delta_pct'], 'maskup_delta_b_pct': b['maskup_delta_pct'],
                              'maskup_delta_diff_pp': round(dmu, 2),
                              'config_a': cfg(a), 'config_b': cfg(b),
                              'qoi_bpp_a': a['qoi_bpp'], 'qoi_bpp_b': b['qoi_bpp']})
    pairs.sort(key=lambda p: -p['maskup_delta_diff_pp'])
    write('matched_near_pairs.csv', pairs[:max_pairs], ['id_a', 'id_b', 'layout', 'near_a_pct', 'near_b_pct', 'near_diff_pp', 'maskup_delta_a_pct', 'maskup_delta_b_pct', 'maskup_delta_diff_pp', 'config_a', 'config_b', 'qoi_bpp_a', 'qoi_bpp_b'])
    return pairs

def build_key_configs(rows):
    by = {(r['layout'], r['aa'], r['blur_px'], r['shadow'], r['backdrop']): r for r in rows}
    configs = [('bin/0/0/flat', ('bin', '0', '0', 'flat')), ('gray/0/0/flat', ('gray', '0', '0', 'flat')),
               ('ss4/0/0/flat', ('ss4', '0', '0', 'flat')), ('gray/0/1/flat', ('gray', '0', '1', 'flat')),
               ('gray/0.8/0/flat', ('gray', '0.8', '0', 'flat')), ('gray/0.8/1/flat', ('gray', '0.8', '1', 'flat')),
               ('gray/0/0/acrylic', ('gray', '0', '0', 'acrylic')), ('gray/0/1/acrylic', ('gray', '0', '1', 'acrylic')),
               ('gray/0.8/1/acrylic', ('gray', '0.8', '1', 'acrylic'))]
    out = []
    for lay in ['A', 'B', 'C']:
        for label, (aa, bl, sh, bg) in configs:
            r = by[(lay, aa, bl, sh, bg)]
            out.append({'layout': lay, 'config': label, 'id': r['id'],
                        'near_share_pct': r['near_share_pct'], 'eq_share_pct': r['eq_share_pct'],
                        'qoi_bytes': r['qoi_bytes'], 'qoi_bpp': r['qoi_bpp'], 'uniq_rgb': r['uniq_rgb'],
                        'gw8_delta_pct': r['gw8_delta_pct'], 'mask_delta_pct': r['mask_delta_pct'],
                        'maskup_delta_pct': r['maskup_delta_pct'], 'mix512_delta_pct': r['mix512_delta_pct'],
                        'qoi_run_byte_pct': r['qoi_run_byte_pct'], 'qoi_index_byte_pct': r['qoi_index_byte_pct'],
                        'qoi_diff_byte_pct': r['qoi_diff_byte_pct'], 'qoi_luma_byte_pct': r['qoi_luma_byte_pct'],
                        'qoi_raw_byte_pct': r['qoi_raw_byte_pct'], 'near_run_mean': r['near_run_mean'],
                        'near_ge4_pct': r['near_ge4_pct'], 'i420_gh16_delta_pct': r['i420_gh16_delta_pct'],
                        'i420_span_delta_pct': r['i420_span_delta_pct']})
    write('key_configs.csv', out, list(out[0].keys()))
    return out

def main():
    rgb, yuv, upr, upy = load()
    rows = build_item_summary(rgb, yuv)
    cols = list(rows[0].keys())
    write('item_summary.csv', rows, cols)
    add_factor_summary(rgb, yuv, rows)
    eff = build_effects(rgb, rows)
    mods = build_models(rgb, rows)
    cor = build_corr(rows)
    pairs = build_pairs(rows)
    kc = build_key_configs(rows)

    # headline.json
    tot_qoi = sum(r['qoi_bytes'] for r in rows); tot_gw = sum(r['gw8_bytes'] for r in rows)
    tot_mu = sum(r['maskup_bytes'] for r in rows); tot_mask = sum(r['mask_bytes'] for r in rows)
    tot_qoy = sum(r['qoy_bytes'] for r in rows); tot_span = sum(r['i420_span_bytes'] for r in rows)
    tot_mix512 = sum(r['mix512'] for r in rgb)
    tot_gh16 = sum(r['i420_gh16_bytes'] for r in rows); tot_up = sum(r['i420_up_bytes'] for r in rows)
    tot_copy = sum(r['i420_copy_bytes'] for r in rows); tot_run = sum(r['i420_run_bytes'] for r in rows)
    head = {
        'n_items': len(rows), 'n_layouts': 3, 'width': 1280, 'height': 800,
        'rgb24': {'qoi_bytes': tot_qoi, 'gw8_bytes': tot_gw, 'gw8_ratio': round(tot_gw / tot_qoi, 4),
                  'gw8_wins': sum(r['gw8_win'] for r in rows), 'gw8_delta_pct': round(100 * (tot_gw - tot_qoi) / tot_qoi, 2),
                  'gw8_run_wins': sum(r['gw8_run_win'] for r in rows), 'gw8_run_ratio': round(sum(r['gw8_run_bytes'] for r in rows) / tot_qoi, 4),
                  'mask_bytes': tot_mask, 'mask_ratio': round(tot_mask / tot_qoi, 4), 'mask_wins': sum(r['mask_win'] for r in rows),
                  'maskup_bytes': tot_mu, 'maskup_ratio': round(tot_mu / tot_qoi, 4), 'maskup_wins': sum(r['maskup_win'] for r in rows),
                  'maskup_delta_pct_total': round(100 * (tot_mu - tot_qoi) / tot_qoi, 2),
                  'mix512_wins': sum(r['mix512_win'] for r in rows), 'mix512_bytes': tot_mix512, 'mix512_ratio': round(tot_mix512 / tot_qoi, 4), 'mix512_delta_pct_total': round(100 * (tot_mix512 - tot_qoi) / tot_qoi, 2),
                  'maskup_delta_min_pct': min(r['maskup_delta_pct'] for r in rows), 'maskup_delta_max_pct': max(r['maskup_delta_pct'] for r in rows),
                  'gw8_delta_min_pct': min(r['gw8_delta_pct'] for r in rows), 'gw8_delta_max_pct': max(r['gw8_delta_pct'] for r in rows),
                  'near_share_min_pct': min(r['near_share_pct'] for r in rows), 'near_share_max_pct': max(r['near_share_pct'] for r in rows),
                  'eq_share_min_pct': min(r['eq_share_pct'] for r in rows), 'eq_share_max_pct': max(r['eq_share_pct'] for r in rows),
                  'qoi_run_byte_pct_total': round(100 * sum(r['qoi_run_bytes'] for r in rows) / tot_qoi, 2),
                  'qoi_index_byte_pct_total': round(100 * sum(r['qoi_index_bytes'] for r in rows) / tot_qoi, 2),
                  'qoi_diff_byte_pct_total': round(100 * sum(r['qoi_diff_bytes'] for r in rows) / tot_qoi, 2),
                  'qoi_luma_byte_pct_total': round(100 * sum(r['qoi_luma_bytes'] for r in rows) / tot_qoi, 2),
                  'qoi_raw_byte_pct_total': round(100 * sum(r['qoi_raw_bytes'] for r in rows) / tot_qoi, 2)},
        'i420': {'qoy_bytes': tot_qoy, 'gh16_bytes': tot_gh16, 'gh16_ratio': round(tot_gh16 / tot_qoy, 4),
                 'gh16_wins': sum(1 for r in rows if r['i420_gh16_bytes'] < r['qoy_bytes']),
                 'run_bytes': tot_run, 'run_ratio': round(tot_run / tot_qoy, 4),
                 'copy_bytes': tot_copy, 'copy_ratio': round(tot_copy / tot_qoy, 4), 'copy_wins': sum(r['i420_copy_win'] for r in rows),
                 'up_bytes': tot_up, 'up_ratio': round(tot_up / tot_qoy, 4), 'up_wins': sum(r['i420_up_win'] for r in rows),
                 'span_bytes': tot_span, 'span_ratio': round(tot_span / tot_qoy, 4), 'span_wins': sum(r['i420_span_win'] for r in rows),
                 'span_delta_pct_total': round(100 * (tot_span - tot_qoy) / tot_qoy, 2)},
        'matched_pairs_total': len(pairs),
    }
    with open(RES / 'headline.json', 'w', encoding='utf-8') as f:
        json.dump(head, f, ensure_ascii=False, indent=2)
    with open(HERE / 'results' / 'manifest.csv', 'w', newline='', encoding='utf-8') as f:
        pass
    import shutil
    shutil.copyfile(HERE.parents[2] / 'bin/qoi-next-research/data/round8/ui_control/manifest.csv', RES / 'manifest.csv')
    print(json.dumps(head, ensure_ascii=False, indent=1))
    print('--- effects ---')
    for e in eff: print(e)
    print('--- models ---')
    for m in mods: print(m['response'], m['model'], 'R2=', m['r2'])
    print('--- correlations ---')
    for c in cor: print(c)
    print('--- matched pairs', len(pairs), '---')
    for p in pairs[:8]: print(p)
    print('--- key configs sample ---')
    for k in kc[:9]: print(k)

if __name__ == '__main__':
    main()
