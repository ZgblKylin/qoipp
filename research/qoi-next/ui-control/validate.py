#!/usr/bin/env python3
"""Validate the round-8 ui-control dataset, metric rules, and upstream baseline joins."""
import csv, hashlib, json, re, subprocess, sys
from collections import Counter
from pathlib import Path
import numpy as np
from PIL import Image

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
OUT = ROOT / 'bin/qoi-next-research/data/round8/ui_control'
RES = HERE / 'results'

def sha(p: Path) -> str:
    h = hashlib.sha256()
    with open(p, 'rb') as f:
        for chunk in iter(lambda: f.read(1 << 20), b''): h.update(chunk)
    return h.hexdigest()

def main():
    checks = {}
    manifest = list(csv.DictReader(open(OUT / 'manifest.csv', encoding='utf-8')))
    checks['manifest_rows'] = len(manifest)
    combos = Counter((m['layout'], m['aa'], m['blur_px'], m['shadow'], m['backdrop']) for m in manifest)
    checks['manifest_factor_combos'] = len(combos)
    checks['manifest_combos_complete'] = int(len(combos) == 72 and all(v == 1 for v in combos.values()))
    rgb = list(csv.DictReader(open(RES / 'rgb_metrics.csv', encoding='utf-8-sig')))
    yuv = list(csv.DictReader(open(RES / 'i420_metrics.csv', encoding='utf-8-sig')))
    up = list(csv.DictReader(open(RES / 'upstream_baseline.csv', encoding='utf-8-sig')))
    upr = {r['id']: r for r in up if r['layout'] == 'rgb24'}
    upy = {r['id']: r for r in up if r['layout'] == 'i420'}
    checks['upstream_rows'] = len(up)
    checks['upstream_rgb_rows'] = len(upr)
    checks['upstream_i420_rows'] = len(upy)
    rm = {r['id']: r for r in rgb}; ym = {r['id']: r for r in yuv}
    n_rgb_size = n_rgb_sha = n_yuv_size = n_yuv_sha = n_png_eq = 0
    for m in manifest:
        i = m['id']; px = int(m['px']); w = int(m['width']); h = int(m['height'])
        br = (OUT / 'raw' / (i + '_rgb24.raw')).read_bytes()
        by = (OUT / 'raw' / (i + '_i420.raw')).read_bytes()
        n_rgb_size += int(len(br) == px * 3 and px == w * h)
        n_yuv_size += int(len(by) == px * 3 // 2 and px == w * h)
        n_rgb_sha += int(hashlib.sha256(br).hexdigest() == m['rgb24_sha256'])
        n_yuv_sha += int(hashlib.sha256(by).hexdigest() == m['i420_sha256'])
        im = Image.open(OUT / 'png' / (i + '.png')).convert('RGB')
        arr = np.asarray(im, dtype=np.uint8)
        n_png_eq += int(arr.shape == (h, w, 3) and arr.tobytes() == br)
    checks['raw_rgb24_size_ok'] = n_rgb_size
    checks['raw_rgb24_sha_ok'] = n_rgb_sha
    checks['raw_i420_size_ok'] = n_yuv_size
    checks['raw_i420_sha_ok'] = n_yuv_sha
    checks['png_equals_rgb24_raw'] = n_png_eq
    checks['unique_rgb24_sha256'] = len(set(m['rgb24_sha256'] for m in manifest))
    checks['unique_i420_sha256'] = len(set(m['i420_sha256'] for m in manifest))
    # upstream vs rule totals
    qoi_eq = 0
    for m in manifest:
        i = m['id']
        qoi_eq += int(int(upr[i]['bytes']) == int(rm[i]['qoi_total_bytes']) == int(rm[i]['ref']))
        assert int(upr[i]['width']) == int(m['width']) and int(upr[i]['height']) == int(m['height'])
        assert int(upy[i]['width']) == int(m['width']) and int(upy[i]['height']) == int(m['height'])
    checks['upstream_qoi_equals_rule_total'] = qoi_eq
    checks['upstream_qoi_equals_rule_total_of'] = len(manifest)
    # QOI opcode accounting identities (per item, 6 identities)
    rel = 0; rel_total = 0
    for r in rgb:
        checks_list = [
            int(r['qoi_total_bytes']) == int(r['ref']),
            int(r['qoi_run_px']) == int(r['eq']),
            int(r['eq_px_in_runs_over62']) == int(r['long']),
            int(r['near_px']) == int(r['near']),
            int(r['qoi_run_bytes']) + int(r['qoi_index_bytes']) + int(r['qoi_diff_bytes']) + int(r['qoi_luma_bytes']) + int(r['qoi_raw_bytes']) + 22 == int(r['qoi_total_bytes']),
            int(r['qoi_run_px']) + int(r['qoi_index_px']) + int(r['qoi_diff_px']) + int(r['qoi_luma_px']) + int(r['qoi_raw_px']) == int(r['px']),
        ]
        rel += sum(checks_list); rel_total += len(checks_list)
    checks['qoi_accounting_identities_ok'] = rel
    checks['qoi_accounting_identities_total'] = rel_total
    checks['qoi_opcode_checks_all_ok'] = int(rel == rel_total)
    # parity from measure.ps1
    par = json.loads((RES / 'parity_rate7.json').read_text(encoding='utf-8-sig'))
    checks['parity_rgb_rows'] = par['rgb_rows']; checks['parity_rgb_checks'] = par['rgb_numeric_checks']; checks['parity_rgb_mismatches'] = par['rgb_mismatches']
    checks['parity_i420_rows'] = par['i420_rows']; checks['parity_i420_checks'] = par['i420_numeric_checks']; checks['parity_i420_mismatches'] = par['i420_mismatches']
    checks['parity_total_checks'] = par['rgb_numeric_checks'] + par['i420_numeric_checks']
    checks['parity_total_mismatches'] = par['rgb_mismatches'] + par['i420_mismatches']
    # upstream baseline roundtrip log
    log = OUT / 'upstream_baseline.log'
    rt = 0
    if log.exists():
        t = log.read_text(encoding='utf-8', errors='replace')
        m = re.search(r'\[done\] (\d+) streams verified', t)
        if m: rt = int(m.group(1))
    checks['upstream_baseline_roundtrip_verified'] = rt
    # byte-size invariants for i420 estimate columns
    i420_sane = sum(1 for r in yuv if int(r['i420_gh16']) > 0 and int(r['i420_gh16_span']) > 0)
    checks['i420_estimate_columns_positive'] = i420_sane
    # final verdicts
    ok = (
        checks['manifest_rows'] == 72 and checks['manifest_combos_complete'] == 1 and
        checks['upstream_rows'] == 144 and checks['upstream_qoi_equals_rule_total'] == 72 and
        n_rgb_size == 72 and n_rgb_sha == 72 and n_yuv_size == 72 and n_yuv_sha == 72 and n_png_eq == 72 and
        checks['unique_rgb24_sha256'] == 72 and checks['unique_i420_sha256'] == 72 and
        rel == rel_total and par['rgb_mismatches'] == 0 and par['i420_mismatches'] == 0 and
        rt in (72, 144) and i420_sane == 72)
    checks['all_ok'] = int(ok)
    with open(RES / 'validation.json', 'w', encoding='utf-8') as f:
        json.dump(checks, f, ensure_ascii=False, indent=2)
    for k, v in checks.items(): print(f'{k}: {v}')
    if not ok: sys.exit(1)

if __name__ == '__main__':
    main()
