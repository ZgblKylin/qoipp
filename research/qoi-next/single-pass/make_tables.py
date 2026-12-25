#!/usr/bin/env python3
# Aggregate the three single-pass benchmark runs into CSV tables and SUMMARY.md.
# Usage: python3 research/qoi-next/single-pass/make_tables.py
import csv
import glob
import json
import os
import statistics
import sys

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
RES = os.path.join(SCRIPT_DIR, 'results')
PREFIX = 'single_pass_bench_o2_sse2'

def run_tag(path):
    base = os.path.basename(path)[:-5]
    if base == PREFIX:
        return 'main'
    return base[len(PREFIX) + 1:]

def load_runs():
    paths = sorted(glob.glob(os.path.join(RES, PREFIX + '*.json')))
    # main first, then repeat1, repeat2, ...
    paths.sort(key=lambda p: (run_tag(p) != 'main', run_tag(p)))
    runs = []
    for p in paths:
        with open(p, 'r', encoding='utf-8') as f:
            runs.append((run_tag(p), p, json.load(f)))
    if not runs:
        sys.exit('no benchmark JSON files found in ' + RES)
    return runs

def f(v, digits=2):
    if v is None:
        return ''
    return f'{v:.{digits}f}'

def main():
    runs = load_runs()
    run_names = [r[0] for r in runs]
    # scenario_id -> run_name -> scenario object
    scen = {}
    order = []
    for rn, _, data in runs:
        for s in data['scenarios']:
            sid = s['id']
            if sid not in scen:
                scen[sid] = {}
                order.append(sid)
            scen[sid][rn] = s
    # ops keyed by name per scenario, in the canonical order of the first run
    first_scen = scen[order[0]][run_names[0]]
    op_names = [op['name'] for op in first_scen['ops']]

    # ---------- per-run CSV ----------
    per_run_rows = []
    for rn, _, _ in runs:
        for sid in order:
            s = scen[sid].get(rn)
            if not s:
                continue
            for op in s['ops']:
                d = op['decode']
                per_run_rows.append({
                    'run': rn, 'scenario': sid, 'kind': s['kind'], 'op': op['name'], 'group': op['group'],
                    'encoded_bytes': op['encoded_bytes'], 'bps': f(op['bps'], 4), 'samples': d['samples'],
                    'median_ns': f(d['median_ns'], 1), 'p95_ns': f(d['p95_ns'], 1), 'mpps': f(d['mpps'], 2),
                    'median_tsc': f(d['median_tsc'], 1), 'median_hw_cycles': f(d['median_hw_cycles'], 1),
                    'median_hw_instr': f(d['median_hw_instr'], 1), 'median_branch_misses': f(d['median_branch_misses'], 1),
                    'tsc_cycles_per_input_byte': f(d['tsc_cycles_per_input_byte'], 4),
                    'hw_cycles_per_input_byte': f(d['hw_cycles_per_input_byte'], 4),
                    'instr_per_input_byte': f(d['instr_per_input_byte'], 4),
                    'branches_per_input_byte': f(d['branches_per_input_byte'], 5),
                    'branch_misses_per_input_byte': f(d['branch_misses_per_input_byte'], 5),
                    'tsc_cycles_per_stream_byte': f(d['tsc_cycles_per_stream_byte'], 4),
                    'instr_per_stream_byte': f(d['instr_per_stream_byte'], 4),
                })
    with open(os.path.join(RES, 'SUMMARY.csv'), 'w', newline='', encoding='utf-8') as fh:
        w = csv.DictWriter(fh, fieldnames=list(per_run_rows[0].keys()))
        w.writeheader()
        w.writerows(per_run_rows)

    # ---------- aggregate across runs ----------
    agg = []
    for sid in order:
        byrun = scen[sid]
        if any(rn not in byrun for rn in run_names):
            continue
        for opn in op_names:
            vals = []
            for rn in run_names:
                op = next((o for o in byrun[rn]['ops'] if o['name'] == opn), None)
                if op:
                    vals.append((rn, op, op['decode']))
            if not vals:
                continue
            mpps = [v[2]['mpps'] for v in vals]
            med = statistics.median(mpps)
            row = {
                'scenario': sid, 'kind': byrun[run_names[0]]['kind'], 'op': opn, 'group': vals[0][1]['group'],
                'encoded_bytes': vals[0][1]['encoded_bytes'], 'bps': f(vals[0][1]['bps'], 4),
                'mpps_median': f(med, 2), 'mpps_min': f(min(mpps), 2), 'mpps_max': f(max(mpps), 2),
                'mpps_' + '|'.join(rn for rn, _, _ in vals): f(mpps[0], 2),
            }
            # rename per-run columns to fixed r0/r1/r2 names for stable CSV headers
            for i, (rn, _, _) in enumerate(vals):
                row.pop('mpps_' + '|'.join(x for x, _, _ in vals), None)
            row['mpps_r0'] = f(mpps[0], 2)
            row['mpps_r1'] = f(mpps[1], 2) if len(mpps) > 1 else ''
            row['mpps_r2'] = f(mpps[2], 2) if len(mpps) > 2 else ''
            for key in ('tsc_cycles_per_input_byte', 'hw_cycles_per_input_byte', 'instr_per_input_byte',
                        'branch_misses_per_input_byte', 'tsc_cycles_per_stream_byte', 'instr_per_stream_byte'):
                row[key] = f(statistics.median([v[2][key] for v in vals]), 4 if 'branch' not in key else 5)
            row['p95_ns_r0'] = f(vals[0][2]['p95_ns'], 1)
            row['p95_ns_r1'] = f(vals[1][2]['p95_ns'], 1) if len(vals) > 1 else ''
            row['p95_ns_r2'] = f(vals[2][2]['p95_ns'], 1) if len(vals) > 2 else ''
            row['p95_ns_median'] = f(statistics.median([v[2]['p95_ns'] for v in vals]), 1)
            row['median_ns_r0'] = f(vals[0][2]['median_ns'], 1)
            row['median_ns_r1'] = f(vals[1][2]['median_ns'], 1) if len(vals) > 1 else ''
            row['median_ns_r2'] = f(vals[2][2]['median_ns'], 1) if len(vals) > 2 else ''
            row['median_ns_median'] = f(statistics.median([v[2]['median_ns'] for v in vals]), 1)
            agg.append(row)
    fieldnames = ['scenario', 'kind', 'op', 'group', 'encoded_bytes', 'bps', 'mpps_r0', 'mpps_r1', 'mpps_r2',
                  'mpps_median', 'mpps_min', 'mpps_max', 'p95_ns_r0', 'p95_ns_r1', 'p95_ns_r2', 'p95_ns_median',
                  'median_ns_r0', 'median_ns_r1', 'median_ns_r2', 'median_ns_median',
                  'tsc_cycles_per_input_byte', 'hw_cycles_per_input_byte', 'instr_per_input_byte',
                  'branch_misses_per_input_byte', 'tsc_cycles_per_stream_byte', 'instr_per_stream_byte']
    with open(os.path.join(RES, 'AGGREGATE.csv'), 'w', newline='', encoding='utf-8') as fh:
        w = csv.DictWriter(fh, fieldnames=fieldnames)
        w.writeheader()
        for row in agg:
            w.writerow(row)
    ag = {(r['scenario'], r['op']): r for r in agg}

    # ---------- first INDEX positions ----------
    idx_rows = []
    for sid in order:
        s = scen[sid][run_names[0]]
        def fi(key):
            return s.get(key) or {}
        b = s.get('tags_direct') or {}
        row = {
            'scenario': sid, 'kind': s['kind'], 'target_fraction': '' if s.get('target_fraction') is None else s['target_fraction'],
            'injected_block': '' if s.get('injected_block') is None else s['injected_block'],
            'full_blocks': b.get('full_blocks', ''), 'construction': s.get('construction', ''),
        }
        for dn, key in (('direct', 'first_index_direct'), ('fifo', 'first_index_fifo'), ('none', 'first_index_none')):
            q = s.get(key) or {}
            row[dn + '_encoded_bytes'] = s.get(dn + '_encoded_bytes', '')
            row[dn + '_bps'] = f(s.get(dn + '_bps'), 4)
            row[dn + '_index_count'] = q.get('index_count', '')
            row[dn + '_first_block'] = '' if q.get('first_block') is None else q.get('first_block')
            row[dn + '_block_fraction'] = '' if q.get('block_fraction') is None else f(q.get('block_fraction'), 9)
            row[dn + '_payload_offset'] = '' if q.get('payload_offset') is None else q.get('payload_offset')
            row[dn + '_payload_fraction'] = '' if q.get('payload_fraction') is None else f(q.get('payload_fraction'), 9)
        idx_rows.append(row)
    with open(os.path.join(RES, 'INDEX_POSITIONS.csv'), 'w', newline='', encoding='utf-8') as fh:
        w = csv.DictWriter(fh, fieldnames=list(idx_rows[0].keys()))
        w.writeheader()
        w.writerows(idx_rows)

    # ---------- strict vs fast vs hot ratios ----------
    # `*_paired` is the median of per-run ratios (same-run interleaved samples);
    # the unpaired columns use the median MP/s of each implementation across runs.
    per_run_mpps = {(r['run'], r['scenario'], r['op']): float(r['mpps']) for r in per_run_rows}
    ratio_rows = []
    for sid in order:
        byrun = scen[sid]
        if any(rn not in byrun for rn in run_names):
            continue
        for dn in ('direct', 'fifo', 'none'):
            sp = ag.get((sid, f'strict-simd-{dn}'))
            ho = ag.get((sid, f'hot-simd-{dn}'))
            fa = ag.get((sid, f'fast-simd-{dn}'))
            none = ag.get((sid, 'strict-simd-none'))
            if not (sp and ho and fa):
                continue
            sm, hm, fm = float(sp['mpps_median']), float(ho['mpps_median']), float(fa['mpps_median'])
            present = [rn for rn in run_names if (rn, sid, f'strict-simd-{dn}') in per_run_mpps]
            def runv(rn, pfx):
                return per_run_mpps.get((rn, sid, pfx + dn))
            hs = [runv(rn, 'hot-simd-') / runv(rn, 'strict-simd-') for rn in present if runv(rn, 'hot-simd-') and runv(rn, 'strict-simd-')]
            sf = [runv(rn, 'strict-simd-') / runv(rn, 'fast-simd-') for rn in present if runv(rn, 'fast-simd-') and runv(rn, 'strict-simd-')]
            none_med = float(none['mpps_median']) if none else 0.0
            row = {
                'scenario': sid, 'kind': byrun[run_names[0]]['kind'], 'dict': dn,
                'strict_mpps': f(sm), 'hot_mpps': f(hm), 'fast_mpps': f(fm),
                'strict_over_fast': f(sm / fm, 3) if fm else '',
                'strict_over_hot': f(sm / hm, 3) if hm else '',
                'hot_over_strict_paired': f(statistics.median(hs), 3) if hs else '',
                'strict_over_fast_paired': f(statistics.median(sf), 3) if sf else '',
                'strict_dict_over_none': f(sm / none_med, 3) if none_med else '',
                'hot_over_none': f(hm / none_med, 3) if none_med else '',
                'strict_mpps_runs': '|'.join(f(runv(rn, 'strict-simd-')) for rn in present),
                'hot_mpps_runs': '|'.join(f(runv(rn, 'hot-simd-')) for rn in present),
                'fast_mpps_runs': '|'.join(f(runv(rn, 'fast-simd-')) for rn in present),
            }
            ratio_rows.append(row)
    ratios_fieldnames = ['scenario', 'kind', 'dict', 'strict_mpps', 'hot_mpps', 'fast_mpps',
                         'strict_over_fast', 'strict_over_hot', 'hot_over_strict_paired', 'strict_over_fast_paired',
                         'strict_dict_over_none', 'hot_over_none', 'strict_mpps_runs', 'hot_mpps_runs', 'fast_mpps_runs']
    with open(os.path.join(RES, 'RATIOS.csv'), 'w', newline='', encoding='utf-8') as fh:
        w = csv.DictWriter(fh, fieldnames=ratios_fieldnames)
        w.writeheader()
        w.writerows(ratio_rows)

    # ---------- SUMMARY.md ----------
    L = []
    L.append('# 单遍字典路径基准汇总（自动生成）')
    L.append('')
    L.append('本表由 `make_tables.py` 从 `results/single_pass_bench_o2_sse2*.json` 生成；完整逐样本数据在 JSON，逐轮指标在 `SUMMARY.csv`，跨轮聚合在 `AGGREGATE.csv`，INDEX 位置在 `INDEX_POSITIONS.csv`，增速比在 `RATIOS.csv`。')
    L.append('')
    L.append('## 运行环境与负载')
    L.append('')
    L.append('| 轮次 | 生成时间 UTC | CPU | TSC GHz | samples/warmup | loadavg 开始 | loadavg 结束 | perf | 构建 |')
    L.append('| --- | --- | ---: | ---: | --- | --- | --- | --- | --- |')
    for rn, path, data in runs:
        L.append(f"| {rn} | {data.get('generated_utc','')} | {data.get('cpu_pinned','')} | {data.get('tsc_ghz',0):.4f} | {data.get('samples','')}/{data.get('warmup','')} | {data.get('loadavg_at_start','')} | {data.get('loadavg_at_end','')} | {data.get('perf_available','')} | {data.get('compiler','')}; {data.get('build_flags','')} |")
    L.append('')
    L.append('MP/s 为三轮中各轮 25 样本中位数的中位数（跨轮）；`P95 ns` 为各轮 P95 的中位数。`instr/B`、`cycles/B`、`miss/B` 均按原始输入字节（raw bytes）计，另有按码流字节计的值在 CSV。')
    L.append('')
    groups = [('synthetic-first-index', '合成首 INDEX 位置样本'), ('generated', '生成图'), ('real', '真实图')]
    for kind, title in groups:
        ids = [sid for sid in order if scen[sid][run_names[0]]['kind'] == kind]
        if not ids:
            continue
        L.append(f'## {title}')
        L.append('')
        L.append('| 场景 | 首 INDEX direct/fifo（块/总块） | 字典 | strict MP/s | fast MP/s | hot MP/s | strict/fast | strict/hot | strict instr/B | strict cycles/B | strict miss/B | P95 ns |')
        L.append('| --- | --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |')
        for sid in ids:
            s0 = scen[sid][run_names[0]]
            def pos(dn):
                q = s0.get('first_index_' + dn) or {}
                fb = q.get('first_block')
                if fb is not None:
                    return f"{fb}/{s0['tags_direct']['full_blocks']} ({100.0*fb/s0['tags_direct']['full_blocks']:.3f}%)"
                return '-'
            pos_s = f"{pos('direct')} / {pos('fifo')}"
            for dn in ('direct', 'fifo', 'none'):
                sp = ag.get((sid, f'strict-simd-{dn}')); ho = ag.get((sid, f'hot-simd-{dn}')); fa = ag.get((sid, f'fast-simd-{dn}'))
                if not (sp and ho and fa):
                    continue
                ratio = next((r for r in ratio_rows if r['scenario'] == sid and r['dict'] == dn), {})
                L.append(f"| {sid} | {pos_s if dn=='direct' else ''} | {dn} | {sp['mpps_median']} | {fa['mpps_median']} | {ho['mpps_median']} | {ratio.get('strict_over_fast','')} | {ratio.get('strict_over_hot','')} | {sp['instr_per_input_byte']} | {sp['tsc_cycles_per_input_byte']} | {sp['branch_misses_per_input_byte']} | {sp['p95_ns_median']} |")
        L.append('')
        L.append(f'### {title}：每字节成本（三轮聚合中位）')
        L.append('')
        L.append('| 场景 | 字典 | strict TSC/B | strict HW cyc/B | strict instr/B | strict miss/B | hot TSC/B | hot HW cyc/B | hot instr/B | hot miss/B | fast TSC/B | fast instr/B | fast miss/B |')
        L.append('| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |')
        for sid in ids:
            for dn in ('direct', 'fifo', 'none'):
                sp = ag.get((sid, f'strict-simd-{dn}')); ho = ag.get((sid, f'hot-simd-{dn}')); fa = ag.get((sid, f'fast-simd-{dn}'))
                if not (sp and ho and fa):
                    continue
                L.append(f"| {sid} | {dn} | {sp['tsc_cycles_per_input_byte']} | {sp['hw_cycles_per_input_byte']} | {sp['instr_per_input_byte']} | {sp['branch_misses_per_input_byte']} | {ho['tsc_cycles_per_input_byte']} | {ho['hw_cycles_per_input_byte']} | {ho['instr_per_input_byte']} | {ho['branch_misses_per_input_byte']} | {fa['tsc_cycles_per_input_byte']} | {fa['instr_per_input_byte']} | {fa['branch_misses_per_input_byte']} |")
        L.append('')
    L.append('## 首 INDEX 位置明细')
    L.append('')
    L.append('| 场景 | 目标 | 注入块 | direct 首块 | direct 块占比 | direct 字节偏移 | fifo 首块 | fifo 块占比 | direct INDEX 数 | fifo INDEX 数 |')
    L.append('| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |')
    for row in idx_rows:
        L.append(f"| {row['scenario']} | {row['target_fraction']} | {row['injected_block']} | {row['direct_first_block']} | {row['direct_block_fraction']} | {row['direct_payload_offset']} | {row['fifo_first_block']} | {row['fifo_block_fraction']} | {row['direct_index_count']} | {row['fifo_index_count']} |")
    L.append('')
    with open(os.path.join(RES, 'SUMMARY.md'), 'w', encoding='utf-8') as fh:
        fh.write('\n'.join(L) + '\n')
    print(f'[tables] runs={len(runs)} scenarios={len(order)} rows={len(per_run_rows)} -> {RES}')

if __name__ == '__main__':
    main()
