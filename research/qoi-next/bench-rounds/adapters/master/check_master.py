#!/usr/bin/env python3
"""master-all 结果自查：verify 全 ok、raw_samples/hw_ok/cpu6、固定 29 项覆盖。

成功时退出码 0，并把摘要写入 results/master-all/selfcheck.txt。
"""
import argparse
import csv
from collections import Counter, defaultdict
from pathlib import Path

EXPECTED_LABELS = {
    'r01_proto': 0xFF,
    'r02_tiers_full': 0x55,
    'r03_lean_tiers': 0x55,
    'r04_lean_hot': 0x55,
    'r05_alpha': 0xFF,
    'r06_integrate_alpha': 0xFF,
    'r07_w8': 0x55,
    'r07_gw8': 0x55,
    'r08_rgb8': 0x11,
    'r08_yuv8': 0x44,
    'r09_c99ref': 0xFF,
    'r10_c99ref10': 0xFF,
    'r11_c99ref11': 0xFF,
    'r12_c99ref12': 0xFF,
    'r13_copy799': 0xFF,
    'r14_c99ref14': 0xFF,
    'upstream_qoi': 0x33,
    'upstream_qoy': 0xCC,
}
FMT_LAYOUTS = ['rgb24', 'rgba32', 'i420', 'yuva420p']
EXPECTED_ITEMS = {'rgb24': 7, 'rgba32': 7, 'i420': 8, 'yuva420p': 7}
EXPECTED_TOTAL_ITEMS = 29
EXPECTED_RAW_TOTAL = 64503286
EXPECTED_ROUNDS = 7
EXPECTED_SEED = 20261229
EXPECTED_TARGET_MS = 120
EXPECTED_WARMUP_MS = 150
EXPECTED_CPU = 6


def read_csv(path):
    with open(path, encoding='utf-8-sig', newline='') as f:
        return list(csv.DictReader(f))


def main(argv=None):
    bench = Path(__file__).resolve().parents[2]
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--result-dir', default=str(bench / 'results' / 'master-all'))
    args = ap.parse_args(argv)
    d = Path(args.result_dir)
    errors = []
    notes = []

    verify = read_csv(d / 'verify.csv')
    sizes = read_csv(d / 'stream_sizes.csv')
    samples = read_csv(d / 'raw_samples.csv')
    env = {}
    for line in (d / 'env.txt').read_text(encoding='utf-8', errors='replace').splitlines():
        if '=' in line:
            k, v = line.split('=', 1)
            env[k.strip()] = v.strip()
    log = (d / 'driver.log').read_text(encoding='utf-8', errors='replace')
    before = (d / 'run_before.txt').read_text(encoding='utf-8', errors='replace')
    after = (d / 'run_after.txt').read_text(encoding='utf-8', errors='replace')

    # verify.csv
    labels = sorted({r['label'] for r in verify})
    if set(labels) != set(EXPECTED_LABELS):
        errors.append(f'labels mismatch: verify={labels} expected={sorted(EXPECTED_LABELS)}')
    bad_status = [r for r in verify if r.get('status') != 'ok'
                  or r.get('encode_ok') != '1' or r.get('decode_ok') != '1' or r.get('roundtrip_ok') != '1']
    if bad_status:
        errors.append(f'verify non-ok rows: {len(bad_status)}')
    items_by_layout = defaultdict(set)
    raw_by_layout = defaultdict(int)
    raw_by_item = {}
    for r in verify:
        items_by_layout[r['layout']].add(r['item'])
        raw_by_layout[r['layout']] += int(r['raw_bytes'])
        key = (r['layout'], r['item'])
        spec = (int(r['raw_bytes']), int(r['width']), int(r['height']))
        if key in raw_by_item and raw_by_item[key] != spec:
            errors.append(f'inconsistent dataset item {key}: {raw_by_item[key]} vs {spec}')
        raw_by_item[key] = spec
    for layout in FMT_LAYOUTS:
        if len(items_by_layout.get(layout, set())) != EXPECTED_ITEMS[layout]:
            errors.append(f'{layout} items={len(items_by_layout.get(layout, set()))}, expected {EXPECTED_ITEMS[layout]}')
    total_items = sum(len(v) for v in items_by_layout.values())
    total_raw = sum(spec[0] for spec in raw_by_item.values())
    if total_items != EXPECTED_TOTAL_ITEMS:
        errors.append(f'total items={total_items}, expected {EXPECTED_TOTAL_ITEMS}')
    if total_raw != EXPECTED_RAW_TOTAL:
        errors.append(f'total raw={total_raw}, expected {EXPECTED_RAW_TOTAL}')
    sources = [r['label'] for r in verify]
    # mask-driven layout coverage per label
    verify_layouts = defaultdict(set)
    for r in verify:
        verify_layouts[r['label']].add(r['layout'])
    layouts_ok = True
    for label, mask in EXPECTED_LABELS.items():
        expected_layouts = {FMT_LAYOUTS[i] for i in range(4) if mask & (1 << i)}
        if verify_layouts.get(label, set()) != expected_layouts:
            layouts_ok = False
            errors.append(f'{label} verify layouts={sorted(verify_layouts.get(label, set()))} expected={sorted(expected_layouts)} (mask 0x{mask:02X})')
        for i in range(4):
            if bool(mask & (1 << i)) != bool(mask & (1 << (i + 4))):
                errors.append(f'{label} asymmetric mask 0x{mask:02X}')
    # env plugin masks via label lookup
    env_masks = {}
    for k, v in env.items():
        if k.startswith('plugin.') and k.endswith('.mask'):
            idx = k.split('.')[1]
            lbl = env.get(f'plugin.{idx}.label')
            env_masks[lbl] = int(v, 16)
    if env_masks != EXPECTED_LABELS:
        errors.append(f'env plugin masks mismatch: {env_masks}')

    # stream_sizes cross-check
    vkeys = {(r['label'], r['layout'], r['item']) for r in verify}
    skeys = {(r['label'], r['layout'], r['item']) for r in sizes}
    if vkeys != skeys:
        errors.append(f'verify/stream_sizes key set mismatch: verify={len(vkeys)} sizes={len(skeys)}')
    bad_sizes = [r for r in sizes if int(r['stream_bytes']) <= 0 or int(r['raw_bytes']) <= 0]
    if bad_sizes:
        errors.append(f'non-positive stream/raw sizes: {len(bad_sizes)}')

    # raw_samples
    required = ['round', 'order', 'plugin', 'layout', 'op', 'items', 'raw_bytes', 'passes',
                'elapsed_ns', 'mbps', 'instructions', 'cycles', 'hw_ok', 'cpu', 'seed', 'target_ms']
    if samples and any(c not in samples[0] for c in required):
        errors.append('raw_samples.csv missing required columns')
    if len(samples) != 728:
        errors.append(f'raw_samples rows={len(samples)}, expected 728')
    if env.get('plugin_count') != str(len(EXPECTED_LABELS)):
        errors.append(f"env plugin_count={env.get('plugin_count')}")
    for k, expected in [('dataset.items', str(EXPECTED_TOTAL_ITEMS)), ('dataset.raw_bytes', str(EXPECTED_RAW_TOTAL)),
                        ('rounds', str(EXPECTED_ROUNDS)), ('target_ms', str(EXPECTED_TARGET_MS)),
                        ('warmup_ms', str(EXPECTED_WARMUP_MS)), ('seed', str(EXPECTED_SEED)),
                        ('cpu_pinned', str(EXPECTED_CPU)), ('hw_requested', '1'), ('hw_available', '1')]:
        if env.get(k) != expected:
            errors.append(f'env {k}={env.get(k)!r}, expected {expected!r}')
    bad_seed = [r for r in samples if int(r['seed']) != EXPECTED_SEED]
    bad_target = [r for r in samples if int(r['target_ms']) != EXPECTED_TARGET_MS]
    bad_cpu = [r for r in samples if int(r['cpu']) != EXPECTED_CPU]
    bad_hw = [r for r in samples if int(r['hw_ok']) != 1]
    if bad_seed: errors.append(f'non-standard seed rows: {len(bad_seed)}')
    if bad_target: errors.append(f'non-standard target_ms rows: {len(bad_target)}')
    if bad_cpu: errors.append(f'non-cpu6 rows: {len(bad_cpu)}')
    if bad_hw: errors.append(f'hw_ok!=1 rows: {len(bad_hw)}')
    rounds_by_key = defaultdict(set)
    sample_keys = set()
    for r in samples:
        key = (r['plugin'], r['layout'], r['op'])
        sample_keys.add((r['plugin'], r['layout']))
        rounds_by_key[key].add(int(r['round']))
    if sample_keys != {(r['label'], r['layout']) for r in verify}:
        errors.append('raw_samples plugin-layout set differs from verify')
    for key, rs in rounds_by_key.items():
        if rs != set(range(EXPECTED_ROUNDS)):
            errors.append(f'{key} rounds={sorted(rs)}')
    ops_by_pl = defaultdict(set)
    for label, layout, op in rounds_by_key:
        ops_by_pl[(label, layout)].add(op)
    for pl, ops in ops_by_pl.items():
        if ops != {'encode', 'decode'}:
            errors.append(f'{pl} ops={sorted(ops)}')
    labels_in_samples = sorted({r['plugin'] for r in samples})
    if labels_in_samples != labels:
        errors.append(f'raw_samples labels={labels_in_samples} verify labels={labels}')

    # single run evidence
    done_lines = [l for l in log.splitlines() if l.startswith('measurement done:')]
    if len(done_lines) != 1:
        errors.append(f'driver.log measurement done lines={len(done_lines)}')
    if 'jobs=104' not in (done_lines[0] if done_lines else '') or 'rows=728' not in (done_lines[0] if done_lines else ''):
        errors.append(f'driver.log final summary mismatch: {done_lines}')
    if ('out_dir=' not in before) or ('out_dir=' not in after):
        errors.append('run_before/run_after missing out_dir')

    lines_out = []
    lines_out.append('master-all selfcheck')
    lines_out.append(f"result_dir={d}")
    lines_out.append(f"verify_rows={len(verify)} all_status_ok={not bad_status} labels={len(labels)}/18")
    lines_out.append(f"verify_layouts_per_label_ok={layouts_ok}")
    lines_out.append(f"stream_sizes_rows={len(sizes)}")
    lines_out.append(f"raw_samples_rows={len(samples)} jobs={len(rounds_by_key)} hw_ok_rows={len(samples)-len(bad_hw)}/{len(samples)} cpu6_rows={len(samples)-len(bad_cpu)}/{len(samples)} seed_ok_rows={len(samples)-len(bad_seed)}/{len(samples)} target_ms_120_rows={len(samples)-len(bad_target)}/{len(samples)}")
    lines_out.append(f"dataset_items={total_items} raw_bytes={total_raw} layout_items={{{', '.join(f'{k}:{len(v)}' for k, v in sorted(items_by_layout.items()))}}}")
    lines_out.append(f"driver=measurement_done_count={len(done_lines)} line={(done_lines[0] if done_lines else '')}")
    lines_out.append(f"errors={len(errors)}")
    for e in errors:
        lines_out.append(f'ERROR: {e}')
    text = '\n'.join(lines_out) + '\n'
    (d / 'selfcheck.txt').write_text(text, encoding='utf-8')
    print(text, end='')
    return 1 if errors else 0


if __name__ == '__main__':
    raise SystemExit(main())