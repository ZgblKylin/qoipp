#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Build a TSV of the round6+round7 streams (for estimator parity against review-rate7 CSVs), and check the parity."""
import csv, json, sys
from pathlib import Path
HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
R8 = ROOT / 'bin/qoi-next-research/data/round8'
OUT = R8 / 'parity_rate7_streams.tsv'
rows = []
for rd, sub in (('round6', 'round6'), ('round7', 'round7')):
    man = json.loads((ROOT / 'bin/qoi-next-research/data' / sub / 'manifest.json').read_text(encoding='utf-8'))
    for it in man['items']:
        for lay in ('rgb24', 'i420', 'nv12'):
            if lay not in it.get('layouts', {}): continue
            L = it['layouts'][lay]
            rel = f'bin/qoi-next-research/data/{sub}/{L["path"]}'
            rows.append([it['id'], it['category'], it['group'], lay, it['width'], it['height'], it['pixels'], rel, L['bytes'], L['sha256']])
with open(OUT, 'w', newline='', encoding='utf-8') as f:
    wr = csv.writer(f, delimiter='\t', lineterminator='\n')
    wr.writerow(['id', 'category', 'group', 'layout', 'width', 'height', 'pixels', 'raw_path', 'bytes', 'sha256'])
    wr.writerows(rows)
print('[parity-tsv]', len(rows), 'streams ->', OUT)

def check(est_csv, rgb_csv, i420_csv, out_json):
    est_rgb = {}; est_y = {}
    for r in csv.DictReader(open(est_csv, encoding='utf-8')):
        (est_rgb if r['layout'] == 'rgb24' else est_y)[r['id']] = r
    rgb_cols = ['ref', 'gw', 'eq', 'long', 'near', 'up', 'idx', 'run', 'noidx', 'mask', 'c64', 'c2k', 'mix', 'flat', 'flatbits',
                'sparse', 'spbits', 'dense', 'debits', 'mix64', 'mix256', 'mix512', 'noIdxCopy', 'maskUp', 'noRun']
    rgb_map = {'ref': 'ref_est', 'gw': 'rgb_gw', 'eq': 'rgb_eq', 'long': 'rgb_long', 'near': 'rgb_near', 'up': 'rgb_sameUp',
               'idx': 'rgb_idx', 'run': 'rgb_run', 'noidx': 'rgb_noidx', 'mask': 'rgb_mask', 'c64': 'rgb_c64', 'c2k': 'rgb_c2k',
               'mix': 'rgb_mix', 'flat': 'rgb_flat', 'flatbits': 'rgb_flatbits', 'sparse': 'rgb_sparse', 'spbits': 'rgb_spbits',
               'dense': 'rgb_dense', 'debits': 'rgb_debits', 'mix64': 'rgb_mix64', 'mix256': 'rgb_mix256', 'mix512': 'rgb_mix512',
               'noIdxCopy': 'rgb_noIdxCopy', 'maskUp': 'rgb_maskUp', 'noRun': 'rgb_noRun'}
    rgb_bad = []; rgb_n = 0
    for row in csv.DictReader(open(rgb_csv, encoding='utf-8')):
        rgb_n += 1; e = est_rgb.get(row['id'])
        if e is None: rgb_bad.append({'id': row['id'], 'missing': True}); continue
        for c in rgb_cols:
            if str(e[rgb_map[c]]) != str(row[c]):
                rgb_bad.append({'id': row['id'], 'col': c, 'expected': row[c], 'got': e[rgb_map[c]]})
    y_cols = ['gh16', 'run', 'up', 'copy', 'spanBits', 'span']
    y_map = {'gh16': 'i420_gh16', 'run': 'i420_run', 'up': 'i420_up', 'copy': 'i420_copy', 'spanBits': 'i420_spanBits', 'span': 'i420_span'}
    y_bad = []; y_n = 0
    for row in csv.DictReader(open(i420_csv, encoding='utf-8')):
        y_n += 1; e = est_y.get(row['id'])
        if e is None: y_bad.append({'id': row['id'], 'missing': True}); continue
        for c in y_cols:
            if str(e[y_map[c]]) != str(row[c]):
                y_bad.append({'id': row['id'], 'col': c, 'expected': row[c], 'got': e[y_map[c]]})
    res = {'schema': 'qoi-next-round8-estimator-parity-v1', 'source': 'review-rate7/rgb.csv + review-rate7/i420.csv',
           'rgb_streams': rgb_n, 'rgb_columns_compared': rgb_cols, 'rgb_mismatches': len(rgb_bad), 'rgb_examples': rgb_bad[:10],
           'i420_streams': y_n, 'i420_columns_compared': y_cols,
           'i420_note': 'w8/ref columns in i420.csv come from rate8 results/QOY baseline, not from i420.ps1 Scan; not compared here.',
           'i420_mismatches': len(y_bad), 'i420_examples': y_bad[:10],
           'matched': (len(rgb_bad) == 0 and len(y_bad) == 0 and rgb_n > 0 and y_n > 0)}
    Path(out_json).write_text(json.dumps(res, ensure_ascii=False, indent=1), encoding='utf-8')
    print('[parity] rgb', rgb_n - len(set(x['id'] for x in rgb_bad)), '/', rgb_n, 'i420', y_n - len(set(x['id'] for x in y_bad)), '/', y_n,
          'mismatches rgb', len(rgb_bad), 'i420', len(y_bad))
    if rgb_bad: print(' RGB BAD', rgb_bad[:8])
    if y_bad: print(' I420 BAD', y_bad[:8])
    return res

if __name__ == '__main__':
    if len(sys.argv) >= 5 and sys.argv[1] == 'check':
        check(sys.argv[2], sys.argv[3], sys.argv[4], HERE / 'results/parity_review_rate7.json')
