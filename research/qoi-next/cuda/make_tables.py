#!/usr/bin/env python3
"""Render results/SUMMARY.md from the CUDA benchmark JSON and the data manifest."""
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
RESULTS = os.path.join(HERE, 'results')

CORE = [
    'cpu_fastpath_simd_none', 'cpu_fastpath_scalar_none', 'host_row_parse',
    'kernel_decode_rows', 'kernel_decode_chains', 'kernel_decode_cta_row',
    'gpu_parse_levels_rows', 'gpu_parse_compact_total',
    'gpu_parse_compact_plus_cta', 'gpu_parse_compact_plus_chains', 'gpu_parse_plus_decode_cta_row',
    'h2d_stream', 'h2d_raw', 'd2h_raw',
    'gpu_e2e_keep_vram_host_offsets_cta', 'gpu_e2e_keep_vram_compact_parse_plus_cta',
    'gpu_e2e_keep_vram_compact_parse_plus_chains', 'gpu_e2e_keep_vram_host_parse_plus_cta',
    'cpu_decode_plus_h2d_raw_keep_vram', 'gpu_e2e_with_d2h_readback',
]

def load(name):
    p = os.path.join(RESULTS, name)
    return json.load(open(p, encoding='utf-8')) if os.path.exists(p) else None

def main():
    primary = load('cuda_bench.json')
    repeat = load('cuda_bench_repeat.json')
    manifest = load('manifest.json')
    out = []
    out.append('# CUDA 原型结果摘要（自动生成）')
    out.append('')
    out.append('由 make_tables.py 从 research/qoi-next/cuda/results/cuda_bench.json、cuda_bench_repeat.json 与 manifest.json 生成。时间单位为 us，吞吐为 MP/s（按原始帧像素数）。')
    out.append('')
    out.append('| 运行 | device | SM | driver/runtime | samples/warmup | 校验 |')
    out.append('| --- | --- | ---: | --- | --- | --- |')
    for tag, d in (('主测量 cuda_bench.json', primary), ('重复测量 cuda_bench_repeat.json', repeat)):
        if not d:
            continue
        m = d['meta']
        ok = all(s['verify_ok'] for s in d['scenarios'])
        out.append(f"| {tag} | {m['device']} (sm_{m['compute_capability']}) | {m['sm_count']} | {m['cuda_driver_version']}/{m['cuda_runtime_version']} | {m['samples']}/{m['warmup']} | {'PASS' if ok else 'FAIL'} |")
    out.append('')
    out.append('## 输入数据与标签分布')
    out.append('')
    out.append('| 场景 | 尺寸 | raw 字节 | 码流字节 | bpp | total_tags | RUN | DIFF2 | DIFF4 | RAW | INDEX |')
    out.append('| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |')
    for it in manifest['items']:
        c = it['tag_counts']
        out.append(f"| {it['name']}/{it['layout']} | {it['width']}x{it['height']} | {it['raw_bytes']} | {it['stream_bytes']} | {it['bpp']} | {it['total_tags']} | {c['RUN']} | {c['DIFF2']} | {c['DIFF4']} | {c['RAW']} | {c['INDEX']} |")
    out.append('')
    if primary:
        out.append('## 主测量：各场景全部操作（中位数 us，p95，中位数吞吐 MP/s）')
        out.append('')
        for s in primary['scenarios']:
            out.append(f"### {s['id']}（{s['width']}x{s['height']}，{s['bpp']} bpp，verify={'PASS' if s['verify_ok'] else 'FAIL'}）")
            out.append('')
            out.append('| 操作 | median us | min us | p95 us | MP/s |')
            out.append('| --- | ---: | ---: | ---: | ---: |')
            for op in s['ops']:
                out.append(f"| {op['name']} | {op['median']:.2f} | {op['min']:.2f} | {op['p95']:.2f} | {op['mpps_median']:.1f} |")
            out.append('')
    out.append('## 核心操作：主测量 / 重复测量 中位数对照（us）')
    out.append('')
    out.append('| 场景 | 操作 | 主测量 | 重复测量 |')
    out.append('| --- | --- | ---: | ---: |')
    rep_by = {s['id']: {o['name']: o for o in s['ops']} for s in repeat['scenarios']} if repeat else {}
    for s in primary['scenarios']:
        ops = {o['name']: o for o in s['ops']}
        for name in CORE:
            if name not in ops:
                continue
            a = ops[name]['median']
            b = rep_by.get(s['id'], {}).get(name, {}).get('median')
            out.append(f"| {s['id']} | {name} | {a:.2f} | {b:.2f} |" if b is not None else f"| {s['id']} | {name} | {a:.2f} | - |")
    out.append('')
    with open(os.path.join(RESULTS, 'SUMMARY.md'), 'w', encoding='utf-8') as f:
        f.write('\n'.join(out))
    print('wrote results/SUMMARY.md')

if __name__ == '__main__':
    main()
