#!/usr/bin/env python3
"""汇总 RGB 路线评估：核对既有结果、生成表格与校验清单。"""
from __future__ import annotations

import csv
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
QN = ROOT / 'research' / 'qoi-next'
RES = QN / 'analysis' / 'results'
BENCH = QN / 'bench' / 'results'
FAST = QN / 'fastpath' / 'results'
OUT = QN / 'rgb-route' / 'results'
OUT.mkdir(parents=True, exist_ok=True)


def load_json(path: Path):
    return json.loads(path.read_text(encoding='utf-8'))


def read_csv(path: Path):
    with path.open(encoding='utf-8', newline='') as f:
        return list(csv.DictReader(f))


def md_table(headers, rows) -> str:
    out = ['| ' + ' | '.join(str(h) for h in headers) + ' |',
           '|' + '|'.join(['---'] * len(headers)) + '|']
    for r in rows:
        out.append('| ' + ' | '.join(str(x) for x in r) + ' |')
    return '\n'.join(out)


def fmt(v, nd=3):
    return f'{v:.{nd}f}'


e1 = load_json(RES / 'e1_pixel_vs_block.json')
e2 = load_json(RES / 'e2_residuals_and_blocks.json')
e2b = load_json(RES / 'e2b_tier_width.json')
e3 = load_json(RES / 'e3_dictionary.json')
e4 = load_json(RES / 'e4_rgb_transform.json')

RGB_IDS = [im['id'] for im in e4['images']]              # 11 existing RGB/RGBA images
e1_by = {im['id']: im for im in e1['images']}
e2_by = {im['id']: im for im in e2['images']}
e2b_by = {im['id']: im for im in e2b['images']}
e3_by = {im['id']: im for im in e3['images']}
e4_by = {im['id']: im for im in e4['images']}

bm = read_csv(OUT / 'block_model.csv')
BM = {(r['image'], r['domain'], r['dict'], r['tiers']): r for r in bm}

ab = read_csv(OUT / 'qoi_ablation.csv')
AB = {(r['image'], r['variant']): r for r in ab}
proto = read_csv(OUT / 'qoi_vs_block_proto.csv')
PROTO = {(r['image'], int(r['dict']), int(r['rgb_transform'])): r for r in proto}

# ---------------------------------------------------------------------------
# 1. 校验：块模型 (block_model.cpp) 对既有 stats 结果
# ---------------------------------------------------------------------------
checks = []


def chk(label, image, key, ref):
    got = float(BM[key]['bpp']) if key in BM else None
    ok = got is not None and abs(got - ref) < 1e-5
    checks.append((label, image, got, ref, ok))


for im in RGB_IDS:
    chk('E2 block none b_2_4', im, (im, 'identity', 'none', 'b_2_4'), e2_by[im]['totals']['bpp'])
    chk('E2b tiers c', im, (im, 'identity', 'none', 'c_2_3_4_5_6'),
        e2b_by[im]['totals']['variants']['tiers_2_3_4_5_6_raw']['bpp'])
    chk('E2b tiers d', im, (im, 'identity', 'none', 'd_2_3_4_5_6_7'),
        e2b_by[im]['totals']['variants']['tiers_2_to_7_raw']['bpp'])
    chk('E3 direct_fmix b_2_4', im, (im, 'identity', 'direct_fmix', 'b_2_4'),
        e3_by[im]['pipelines']['direct_fmix']['bpp'])
    chk('E3 fifo b_2_4', im, (im, 'identity', 'fifo', 'b_2_4'),
        e3_by[im]['pipelines']['fifo']['bpp'])
    chk('E4 identity none b_2_4', im, (im, 'identity', 'none', 'b_2_4'),
        e4_by[im]['domains']['identity']['dict']['none']['bpp'])
    chk('E4 cross none b_2_4', im, (im, 'cross', 'none', 'b_2_4'),
        e4_by[im]['domains']['cross']['dict']['none']['bpp'])
    chk('E4 cross direct_fmix b_2_4', im, (im, 'cross', 'direct_fmix', 'b_2_4'),
        e4_by[im]['domains']['cross']['dict']['direct_fmix']['bpp'])
    chk('E4 cross fifo b_2_4', im, (im, 'cross', 'fifo', 'b_2_4'),
        e4_by[im]['domains']['cross']['dict']['fifo']['bpp'])

with (OUT / 'validation.csv').open('w', encoding='utf-8', newline='') as f:
    w = csv.writer(f)
    w.writerow(['check', 'image', 'model_bpp', 'reference_bpp', 'passed'])
    for c in checks:
        w.writerow([c[0], c[1], '' if c[2] is None else f'{c[2]:.7f}', f'{c[3]:.7f}', 'yes' if c[4] else 'no'])
n_pass = sum(1 for c in checks if c[4])
print(f'validation: {n_pass}/{len(checks)} passed')

# ---------------------------------------------------------------------------
# 2. QOI chunk 组成（来自 stats E1）
# ---------------------------------------------------------------------------
chunk_rows = []
for im in RGB_IDS:
    q = e1_by[im]['qoi']
    cb = q['chunk_bytes']
    tot = q['total_bytes']
    chunk_rows.append({
        'image': im, 'source': e1_by[im]['source'], 'qoi_bpp': q['total_bpp'],
        'total_bytes': tot, 'header_bytes': q['header_bytes'], 'padding_bytes': q['padding_bytes'],
        'run_bytes': cb['RUN'], 'index_bytes': cb['INDEX'], 'diff_bytes': cb['DIFF'],
        'luma_bytes': cb['LUMA'], 'rgb_bytes': cb['RGB'], 'rgba_bytes': cb['RGBA'],
        'run_pixel_share': q['run_pixel_share'], 'index_hit_rate_non_run': q['index_hit_rate_non_run'],
        'unique_color_share': q['unique_color_share'],
    })
with (OUT / 'qoi_chunks.csv').open('w', encoding='utf-8', newline='') as f:
    w = csv.DictWriter(f, fieldnames=list(chunk_rows[0].keys()))
    w.writeheader(); w.writerows(chunk_rows)

# ---------------------------------------------------------------------------
# 3. QOI 消融（RUN/INDEX）汇总
# ---------------------------------------------------------------------------
AB_IMAGES = []
for r in ab:
    if r['image'] not in AB_IMAGES:
        AB_IMAGES.append(r['image'])
abl_rows = []
for im in AB_IMAGES:
    full = float(AB[(im, 'full')]['bpp'])
    row = {'image': im, 'source': AB[(im, 'full')]['source'], 'full': full}
    for v in ['no_run', 'no_index', 'bare']:
        row[v] = float(AB[(im, v)]['bpp'])
    row['delta_no_run_pct'] = (row['no_run'] / full - 1) * 100 if full else 0.0
    row['delta_no_index_pct'] = (row['no_index'] / full - 1) * 100 if full else 0.0
    abl_rows.append(row)
with (OUT / 'qoi_ablation_summary.csv').open('w', encoding='utf-8', newline='') as f:
    w = csv.DictWriter(f, fieldnames=list(abl_rows[0].keys()))
    w.writeheader(); w.writerows(abl_rows)

# ---------------------------------------------------------------------------
# 4. 主表：QOI vs 块（已测 b 档 / 模型外推组合）
# ---------------------------------------------------------------------------


def bm_best(im, tiers, domains=('identity', 'cross'), dicts=('none', 'direct_fmix', 'fifo')):
    best = None
    for d in domains:
        for k in dicts:
            r = BM.get((im, d, k, tiers))
            if r is None:
                continue
            b = float(r['bpp'])
            if best is None or b < best[0]:
                best = (b, d, k)
    return best


master = []
for im in RGB_IDS:
    q = e1_by[im]['qoi']['total_bpp']
    base = float(BM[(im, 'identity', 'none', 'b_2_4')]['bpp'])
    m_c = bm_best(im, 'c_2_3_4_5_6')
    m_d = bm_best(im, 'd_2_3_4_5_6_7')
    m_b = bm_best(im, 'b_2_4')
    master.append({'image': im, 'source': e1_by[im]['source'],
                   'qoi_bpp': q, 'block_baseline_bpp': base,
                   'block_best_b_measured_bpp': m_b[0], 'block_best_b_combo': m_b[1] + '/' + m_b[2],
                   'block_best_c_bpp': m_c[0], 'block_best_c_combo': m_c[1] + '/' + m_c[2],
                   'block_best_d_bpp': m_d[0], 'block_best_d_combo': m_d[1] + '/' + m_d[2]})
for r in master:
    r['qoi_vs_best_b_pct'] = (r['qoi_bpp'] / r['block_best_b_measured_bpp'] - 1) * 100
    r['qoi_vs_best_d_pct'] = (r['qoi_bpp'] / r['block_best_d_bpp'] - 1) * 100
    r['best_measured_codec'] = 'QOI' if r['qoi_bpp'] < r['block_best_b_measured_bpp'] else 'block'
    r['best_codec'] = 'QOI' if r['qoi_bpp'] < r['block_best_d_bpp'] else 'block'
with (OUT / 'master_rgb_table.csv').open('w', encoding='utf-8', newline='') as f:
    w = csv.DictWriter(f, fieldnames=list(master[0].keys()))
    w.writeheader(); w.writerows(master)

# 4b. 选中组合的宽表（真实图 + 生成图的关键组合）
cols = [
    ('identity', 'none', 'b_2_4'), ('identity', 'none', 'c_2_3_4_5_6'),
    ('identity', 'direct_fmix', 'b_2_4'), ('identity', 'fifo', 'b_2_4'), ('identity', 'fifo', 'c_2_3_4_5_6'),
    ('cross', 'none', 'b_2_4'), ('cross', 'none', 'c_2_3_4_5_6'),
    ('cross', 'direct_fmix', 'b_2_4'), ('cross', 'fifo', 'b_2_4'),
    ('cross', 'fifo', 'c_2_3_4_5_6'), ('cross', 'fifo', 'd_2_3_4_5_6_7'),
]

# ---------------------------------------------------------------------------
# 5. 吞吐量表（bench core.csv 同轮 + fastpath 主 SSE2 构建）
# ---------------------------------------------------------------------------
core = read_csv(BENCH / 'core.csv')
CORE = {(r['scenario'], r['op']): r for r in core}
SCEN = {
    'gen/rgb/photo_3ch': 'gen/photo/rgb24', 'gen/rgb/ui_3ch': 'gen/ui/rgb24',
    'gen/rgb/gradient_3ch': 'gen/gradient/rgb24', 'gen/rgb/noise_3ch': 'gen/noise/rgb24',
    'gen/rgb/alpha_4ch': 'gen/alpha/rgba32',
    'real/win_img0/rgb24': 'real/win_img0/rgb24', 'real/win_img28/rgb24': 'real/win_img28/rgb24',
    'real/win_img50/rgb24': 'real/win_img50/rgb24',
}
fast = load_json(FAST / 'bench_o2_sse2.json')
FAST = {s['id']: {o['name']: o for o in s['ops']} for s in fast['scenarios']}
FAST_ID = {'gen/rgb/photo_3ch': 'photo/rgb24', 'gen/rgb/ui_3ch': 'ui/rgb24',
           'gen/rgb/noise_3ch': 'noise/rgb24', 'real/win_img28/rgb24': 'real/win_img28/rgb24'}


def num(r, k):
    if r is None:
        return None
    v = r.get(k, '')
    return float(v) if v not in ('', None) else None


tp_rows = []
for im, sc in SCEN.items():
    q = CORE.get((sc, 'qoipp')); p = CORE.get((sc, 'proto-default')); lz = CORE.get((sc, 'LZ4'))
    row = {'image': im, 'bench_scenario': sc,
           'qoi_bpp': num(q, 'bps'), 'qoi_enc_mpps': num(q, 'enc_mpps'), 'qoi_dec_mpps': num(q, 'dec_mpps'),
           'block_proto_bpp': num(p, 'bps'), 'block_proto_enc_mpps': num(p, 'enc_mpps'),
           'block_proto_dec_mpps': num(p, 'dec_mpps'),
           'lz4_bpp': num(lz, 'bps'), 'lz4_dec_mpps': num(lz, 'dec_mpps'),
           'fastpath_scenario': FAST_ID.get(im, ''),
           'fast_qoipp_dec_mpps': None, 'fast_simd_none_dec_mpps': None,
           'fast_simd_fifo_dec_mpps': None, 'fast_simd_direct_dec_mpps': None}
    fs = FAST_ID.get(im)
    if fs and fs in FAST:
        ops = FAST[fs]
        row['fast_qoipp_dec_mpps'] = ops['qoipp']['decode']['mpps']
        for nm, key in [('fast-simd-none', 'fast_simd_none_dec_mpps'),
                        ('fast-simd-fifo', 'fast_simd_fifo_dec_mpps'),
                        ('fast-simd-direct', 'fast_simd_direct_dec_mpps')]:
            o = ops.get(nm)
            row[key] = o['decode']['mpps'] if o and o.get('decode') else None
    tp_rows.append(row)
with (OUT / 'throughput.csv').open('w', encoding='utf-8', newline='') as f:
    w = csv.DictWriter(f, fieldnames=list(tp_rows[0].keys()))
    w.writeheader(); w.writerows(tp_rows)

# ---------------------------------------------------------------------------
# 6. QOI 参考实现行数（按 prototype/count_lines.py 口径）
# ---------------------------------------------------------------------------


def strip_comments(text: str) -> str:
    out = []
    i = 0; n = len(text); state = 'code'
    while i < n:
        c = text[i]
        if state == 'code':
            if c == '/' and i + 1 < n and text[i + 1] == '*':
                state = 'block'; out.append('  '); i += 2; continue
            if c == '/' and i + 1 < n and text[i + 1] == '/':
                state = 'line'; out.append('  '); i += 2; continue
            if c == '"': state = 'str'
            elif c == "'": state = 'char'
            out.append(c); i += 1; continue
        if state == 'block':
            if c == '*' and i + 1 < n and text[i + 1] == '/':
                state = 'code'; out.append('  '); i += 2; continue
            out.append('\n' if c == '\n' else ' '); i += 1; continue
        if state == 'line':
            if c == '\n': state = 'code'; out.append('\n')
            else: out.append(' ')
            i += 1; continue
        out.append(c)
        if c == '\\' and i + 1 < n:
            out.append(text[i + 1]); i += 2; continue
        if (state == 'str' and c == '"') or (state == 'char' and c == "'"): state = 'code'
        i += 1
    return ''.join(out)


qoi_h = (ROOT / 'third_party' / 'qoi.h').read_text(encoding='utf-8')
raw_lines = qoi_h.splitlines()
code_lines = strip_comments(qoi_h).splitlines()
sections = [('header/docs', 1, 300), ('defs+helpers', 301, 355), ('qoi_encode', 356, 486),
            ('qoi_decode', 488, 590), ('stdio', 592, 650), ('whole', 1, len(raw_lines))]
lc_rows = []
for name, a, b in sections:
    code = sum(1 for s in code_lines[a - 1:b] if s.strip())
    lc_rows.append({'section': name, 'raw_lines': b - a + 1, 'code_lines': code})
with (OUT / 'qoi_linecount.csv').open('w', encoding='utf-8', newline='') as f:
    w = csv.DictWriter(f, fieldnames=['section', 'raw_lines', 'code_lines'])
    w.writeheader(); w.writerows(lc_rows)

# ---------------------------------------------------------------------------
# 7. 生成 TABLES.md
# ---------------------------------------------------------------------------
t = []
t.append('# RGB 路线评估：核对与新算表（由 summarize.py 生成）\n')
t.append(f'块模型对既有 stats 的校验：**{n_pass}/{len(checks)}** 通过（|Δbpp| < 1e-5）。明细见 results/validation.csv。\n')

t.append('## 表 1 已有实测：QOI vs 块编码（b 档 2/4 bit，含字典/变换实测项）\n')
rows = []
for r in master:
    rows.append([r['image'], fmt(r['qoi_bpp']), fmt(r['block_baseline_bpp']),
                 fmt(r['block_best_b_measured_bpp']), r['block_best_b_combo'],
                 f"{r['qoi_vs_best_b_pct']:+.1f}%", r['best_measured_codec']])
t.append(md_table(['图像', 'QOI bpp', '块 无字典 b_2_4', '块 b 档实测最优', '最优组合', 'QOI 相对块 b 最优', '赢家'], rows))
t.append('')
t.append('注：块 b 档实测最优是 identity/cross × {none, direct_fmix, fifo} 的 b_2_4 最小值（模型逐项校验通过，等于 E3/E4 的实测结果；不含原型 direct 的 FNV 实现差异）。\n')

t.append('## 表 2 组合外推：加入多档位与跨通道/字典（模型，未在原型中实现多档位）\n')
rows = []
hdr = ['图像', 'QOI']


def short_col(c):
    dom = '原' if c[0] == 'identity' else '跨'
    return dom + '/' + c[1].replace('direct_fmix', 'fmix') + '/' + c[2].split('_')[0]


for c in cols:
    hdr.append(short_col(c))
for im in RGB_IDS:
    row = [im, fmt(e1_by[im]['qoi']['total_bpp'])]
    for c in cols:
        rr = BM.get((im,) + c)
        row.append(fmt(float(rr['bpp'])) if rr else '-')
    rows.append(row)
t.append(md_table(hdr, rows))
t.append('')
t.append('列名：域/字典/档位集合；档位 b={2,4}、c={2,3,4,5,6}、d={2,3,4,5,6,7}。仅 b 档 + 已有字典/变换组合是实测，c/d 组合为同一字节模型的估算（见 REPORT 的方法与限制）。\n')

t.append('## 表 3 真实 RGB 组合矩阵（模型逐项校验后的数值）\n')
rows = []
for im in RGB_IDS[8:]:
    rr = [im]
    for c in cols:
        rr.append(fmt(float(BM[(im,) + c]['bpp'])))
    rr.append(fmt(e1_by[im]['qoi']['total_bpp']))
    rows.append(rr)
t.append(md_table(['图像'] + ['/'.join(c) for c in cols] + ['QOI'], rows))
t.append('')

t.append('## 表 4 QOI 字节组成（E1 统计；不含 22 B 头尾）\n')
rows = []
for r in chunk_rows:
    tot = r['total_bytes']
    share = lambda k: f"{r[k] / tot * 100:.1f}%" if tot else '-'
    rows.append([r['image'], fmt(r['qoi_bpp']), share('run_bytes'), share('index_bytes'),
                 share('diff_bytes'), share('luma_bytes'), share('rgb_bytes'), share('rgba_bytes'),
                 f"{r['run_pixel_share'] * 100:.1f}%", f"{r['index_hit_rate_non_run'] * 100:.1f}%",
                 f"{r['unique_color_share'] * 100:.2f}%"])
t.append(md_table(['图像', 'QOI bpp', 'RUN', 'INDEX', 'DIFF', 'LUMA', 'RGB', 'RGBA', 'RUN 像素%',
                   'INDEX 命中率/非RUN', '唯一色%'], rows))
t.append('')

t.append('## 表 5 QOI 消融：RUN / INDEX 的贡献（bpp，含 22 B 头尾）\n')
rows = []
for r in abl_rows:
    rows.append([r['image'], fmt(r['full']), fmt(r['no_run']), fmt(r['no_index']), fmt(r['bare']),
                 f"{r['delta_no_run_pct']:+.1f}%", f"{r['delta_no_index_pct']:+.1f}%"])
t.append(md_table(['图像', 'full', 'no_run', 'no_index', 'bare', 'Δ no_run', 'Δ no_index'], rows))
t.append('')

t.append('## 表 6 合成透明/少色夹具：QOI vs 块原型（payload bpp，不含 32 B 头）\n')
syn_ids = [im for im in AB_IMAGES if im.startswith('syn/')]
rows = []
for im in syn_ids:
    q = float(AB[(im, 'full')]['bpp'])
    pnone = float(PROTO[(im, 0, 0)]['payload_bpp'])
    pdirect = float(PROTO[(im, 1, 0)]['payload_bpp'])
    pfifo = float(PROTO[(im, 2, 0)]['payload_bpp'])
    best = min((float(BM[(im, d, k, t)]['bpp']) for d in ('identity', 'cross')
                for k in ('none', 'direct_fmix', 'fifo') for t in ('b_2_4', 'c_2_3_4_5_6', 'd_2_3_4_5_6_7')
                if (im, d, k, t) in BM), default=None)
    rows.append([im, fmt(q), fmt(float(AB[(im, 'no_run')]['bpp'])), fmt(float(AB[(im, 'no_index')]['bpp'])),
                 fmt(pnone), fmt(pdirect), fmt(pfifo), fmt(best) if best else '-'])
t.append(md_table(['图像', 'QOI full', 'QOI no_run', 'QOI no_index', '块 none', '块 direct(FNV)',
                   '块 fifo(FNV)', '块模型最优(含档位)'], rows))
t.append('')

t.append('## 表 7 吞吐量（MP/s；bench core.csv 同轮；fastpath 为另一轮 SSE2 主构建）\n')
rows = []
for r in tp_rows:
    f3 = lambda v: '-' if v is None else f'{v:.1f}'
    rows.append([r['image'], f3(r['qoi_enc_mpps']), f3(r['qoi_dec_mpps']),
                 f3(r['block_proto_enc_mpps']), f3(r['block_proto_dec_mpps']),
                 f3(r.get('fast_qoipp_dec_mpps')), f3(r.get('fast_simd_none_dec_mpps')),
                 f3(r.get('fast_simd_fifo_dec_mpps')), f3(r.get('fast_simd_direct_dec_mpps'))])
t.append(md_table(['图像', 'QOI 编', 'QOI 解', '块原型 编', '块原型 解', 'fast QOI 解',
                   'fast none 解', 'fast fifo 解', 'fast direct 解'], rows))
t.append('')
t.append('注：核心 1024² 生成场景与真实图来自 bench core（同轮 qoipp / proto-default）；fast 列为 fastpath 主构建（同轮 qoipp）。不同轮绝对 MP/s 不混比，只看同列相对关系。\n')

t.append('## 表 8 qoi.h 行数（count_lines 口径，code = 非空非注释行）\n')
t.append(md_table(['区段', '原始行', 'code 行'], [[r['section'], r['raw_lines'], r['code_lines']] for r in lc_rows]))
t.append('')
(OUT / 'TABLES.md').write_text('\n'.join(t) + '\n', encoding='utf-8')

# 控制台摘要
print('wrote TABLES.md, validation.csv, qoi_chunks.csv, qoi_ablation_summary.csv, master_rgb_table.csv, throughput.csv, qoi_linecount.csv')
for r in master:
    print(f"{r['image']:26s} QOI {r['qoi_bpp']:7.3f} | best_b {r['block_best_b_measured_bpp']:7.3f} ({r['block_best_b_combo']}) | best_d {r['block_best_d_bpp']:7.3f} ({r['block_best_d_combo']}) | QOIvsD {r['qoi_vs_best_d_pct']:+.1f}%")
