#!/usr/bin/env python3
import csv, json
from pathlib import Path
HERE = Path(__file__).resolve().parent
P = HERE.parent
RES = P / 'results'
MANIFESTS = ['bear_i420','bear_rgba','bear_yuva','i420_full320','i420_strat','new4_i420','new4_rgba','new4_yuva',
             'rgb_full59','rgb_strat','rgba_full148','rgba_strat','yuva_full119','yuva_strat']
LAYOUTS = ['rgb24','rgba32','i420','yuva420p']
VARIANTS = ['A', 'B', 'C', 'D1', 'A_b2r_open', 'B_b2r_open']
TAG = {'A': 'v2', 'B': 'v2_B', 'C': 'v2_C', 'D1': 'v2_D1', 'A_b2r_open': 'v2_A_b2r_open', 'B_b2r_open': 'v2_B_b2r_open'}

def read_tsv(p):
    with open(p, newline='', encoding='utf-8') as f:
        return list(csv.DictReader(f, delimiter='\t'))

base = json.load(open(RES / 'compare_items.json'))
items = {(x['manifest'], x['id']): x for x in base['items']}
data = {}
errors = []
for name in VARIANTS:
    rows = {}
    for m in MANIFESTS:
        p = (RES / 'bench' / (m + '.v2.tsv')) if name == 'A' else (RES / 'ablation' / TAG[name] / (m + '.tsv'))
        for row in read_tsv(p):
            if row['qn_ok'] != '1': errors.append(name + ':' + m + ':' + row['id'] + ': qn_ok!=1')
            rows[(m, row['id'])] = int(row['qn_bytes'])
    for k in items:
        if k not in rows: errors.append(name + ': missing ' + str(k))
    data[name] = rows

def pct(a, b):
    return 0.0 if not b else (a - b) * 100.0 / b

def agg(name, keyfn):
    out = {}
    for k, x in items.items():
        key = keyfn(x)
        a = out.setdefault(key, {'n': 0, 'raw': 0, 'ref16': 0, 'up': 0, 'upn': 0, 'v': 0,
                                 'w_ref': 0, 't_ref': 0, 'l_ref': 0, 'w_up': 0, 't_up': 0, 'l_up': 0})
        v = data[name][k]
        a['n'] += 1; a['raw'] += x['raw']; a['ref16'] += x['ref16']; a['v'] += v
        if v < x['ref16']: a['w_ref'] += 1
        elif v == x['ref16']: a['t_ref'] += 1
        else: a['l_ref'] += 1
        if x['up_name'] != '-':
            a['up'] += x['up']; a['upn'] += 1
            if v < x['up']: a['w_up'] += 1
            elif v == x['up']: a['t_up'] += 1
            else: a['l_up'] += 1
    return out

def total(name, manifest=None, layout=None):
    return sum(data[name][k] for k, x in items.items()
               if (manifest is None or x['manifest'] == manifest) and (layout is None or x['layout'] == layout))

def base_total(manifest=None, layout=None, key='ref16'):
    return sum(x[key] for x in items.values()
               if (manifest is None or x['manifest'] == manifest) and (layout is None or x['layout'] == layout))

lines = ['# QNC3 v2 语法定向消融（14 manifests / 762 项）', '',
         '基线：c99ref16（ref16）；上游 third_party/qoi.h（RGB/RGBA）与 qoy.h（I420/YUVA）。A 结果复用 results/bench/*.v2.tsv；B/C/A_b2r_open/B_b2r_open 新测，仅编码 QN（BENCH_SKIP_UPSTREAM=1，回环逐项校验）。', '',
         '变体定义：',
         '- **A**：当前 v2（tag12=HALF_FIXED 替换 SPARSE2；ESC3=tag15 保留；sparse group + A 快捷码 + am3 严格 + B2R 当前计费）。',
         '- **B**：HALF_FIXED 改用 tag15（替换 ESC3），保留 SPARSE2=tag12 与 ESC2=13/ESC4=14；其余同 A。',
         '- **C**：不引入 HALF_FIXED（SPARSE2=tag12、ESC3=tag15 恢复 v1），仅 sparse group + A 子头 + am3 + B2R。',
         '- **D1**：HALF_FIXED 改用 tag14（替换 ESC4），保留 SPARSE2=tag12、ESC2=13、ESC3=15；其余同 A（检验 ESC3/ESC4 谁让位）。',
         '- **A_b2r_open**：A，但 B2R 挂起 RUN 1B 仅当 !rq_open 计费。',
         '- **B_b2r_open**：B，但 B2R 同上。', '',
         'Errors: ' + str(len(errors))]
if errors:
    lines += ['~~~'] + errors[:30] + ['~~~']
lines += ['', '## 1 逐布局总字节与胜负', '',
          '| 变体 | 布局 | 项数 | 变体 B | vs ref16 | <ref16/平/负 | vs 上游 | <上游/平/负 |', '|---|---|---:|---:|---:|---|---:|---|']
for name in VARIANTS:
    ag = agg(name, lambda x: x['layout'])
    for L in LAYOUTS:
        a = ag.get(L)
        if not a: continue
        lines.append('| %s | %s | %d | %s | %+.4f%% | %d/%d/%d | %+.4f%% | %d/%d/%d |' % (
            name, L, a['n'], format(a['v'], ','), pct(a['v'], a['ref16']), a['w_ref'], a['t_ref'], a['l_ref'],
            pct(a['v'], a['up']), a['w_up'], a['t_up'], a['l_up']))
    a = agg(name, lambda x: 'all')['all']
    lines.append('| **%s** | **all** | %d | %s | **%+.4f%%** | %d/%d/%d | **%+.4f%%** | %d/%d/%d |' % (
        name, a['n'], format(a['v'], ','), pct(a['v'], a['ref16']), a['w_ref'], a['t_ref'], a['l_ref'],
        pct(a['v'], a['up']), a['w_up'], a['t_up'], a['l_up']))
lines += ['', '## 2 BearSheet / 目标清单', '',
          '| 变体 | bear_i420 | bear_yuva | bear_rgba | bear_yuva vs ref16 | i420_full320 vs ref16 | yuva_full119 vs ref16 | yuva_full119 <上游 |',
          '|---|---:|---:|---:|---:|---:|---:|---:|']
for name in VARIANTS:
    y = agg(name, lambda x: x['manifest'] == 'yuva_full119')[True]
    lines.append('| %s | %s | %s | %s | %+.4f%% | %+.4f%% | %+.4f%% | %d/%d (平%d 负%d) |' % (
        name, format(total(name, 'bear_i420'), ','), format(total(name, 'bear_yuva'), ','), format(total(name, 'bear_rgba'), ','),
        pct(total(name, 'bear_yuva'), base_total('bear_yuva')),
        pct(total(name, 'i420_full320'), base_total('i420_full320')),
        pct(y['v'], y['ref16']), y['w_up'], y['n'], y['t_up'], y['l_up']))
lines += ['', '## 3 变体相对 ref16 的失败项（按 delta 降序，最多 12 条）', '']
for name in VARIANTS:
    loses = sorted([(data[name][k] - x['ref16'], k, x) for k, x in items.items() if data[name][k] > x['ref16']], reverse=True)
    lines.append('### %s（胜/平/负：%d/%d/%d）' % (name, sum(1 for k, x in items.items() if data[name][k] < x['ref16']),
                  sum(1 for k, x in items.items() if data[name][k] == x['ref16']),
                  sum(1 for k, x in items.items() if data[name][k] > x['ref16'])))
    if not loses: lines.append('- 无')
    for d, k, x in loses[:12]:
        lines.append('- %s (%s/%s): v=%d ref16=%d up=%d Δref=%+d' % (k[1], x['manifest'], x['category'], data[name][k], x['ref16'], x['up'], d))
    lines.append('')
lines += ['## 4 变体相对上游的失败项', '']
for name in VARIANTS:
    loses = sorted([(data[name][k] - x['up'], k, x) for k, x in items.items() if x['up_name'] != '-' and data[name][k] > x['up']], reverse=True)
    lines.append('### %s（胜/平/负：%d/%d/%d）' % (name, sum(1 for k, x in items.items() if x['up_name'] != '-' and data[name][k] < x['up']),
                  sum(1 for k, x in items.items() if x['up_name'] != '-' and data[name][k] == x['up']),
                  sum(1 for k, x in items.items() if x['up_name'] != '-' and data[name][k] > x['up'])))
    if not loses: lines.append('- 无')
    for d, k, x in loses[:15]:
        lines.append('- %s (%s/%s): v=%d up=%d ref16=%d Δup=%+d' % (k[1], x['manifest'], x['category'], data[name][k], x['up'], x['ref16'], d))
    lines.append('')
lines += ['## 5 B2R 挂起 RUN 计费：当前 vs 仅 !rq_open', '']
for cur, op in [('A', 'A_b2r_open'), ('B', 'B_b2r_open')]:
    lines.append('### %s vs %s' % (cur, op))
    for L in ['rgb24', 'rgba32']:
        ks = [k for k, x in items.items() if x['layout'] == L]
        tv = sum(data[cur][k] for k in ks); to = sum(data[op][k] for k in ks)
        diff = to - tv
        w = sum(1 for k in ks if data[op][k] < data[cur][k]); l = sum(1 for k in ks if data[op][k] > data[cur][k]); t = len(ks) - w - l
        lines.append('- %s: %s → %s (%+d B, %+.4f%%); open胜/平/负 = %d/%d/%d' % (L, format(tv, ','), format(to, ','), diff, pct(to, tv), w, t, l))
        ch = sorted([(data[op][k] - data[cur][k], k) for k in ks if data[op][k] != data[cur][k]])
        if ch:
            lines.append('  - 变化项: ' + ', '.join('%s/%s(%+d)' % (k[0], k[1], d) for d, k in ch[:25]))
    tv = sum(data[cur][k] for k in items); to = sum(data[op][k] for k in items)
    lines.append('- all: %s → %s (%+d B, %+.4f%%)' % (format(tv, ','), format(to, ','), to - tv, pct(to, tv)))
    lines.append('')
(RES / 'ablation_variants.md').write_text('\n'.join(lines) + '\n', encoding='utf-8')
print('\n'.join(lines[:100]))
