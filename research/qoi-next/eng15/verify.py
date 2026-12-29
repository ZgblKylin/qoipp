#!/usr/bin/env python3
"""Byte-equivalence verification for the eng15 header vs c99ref14 and c99ref15.
Uses the perf14 driver (samples=0, public mode); dumps are compared in a temp dir
under ignored build-eng15 and removed after each layout.
"""
import argparse, csv, hashlib, json, shutil, subprocess as sp, sys, tempfile
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
R = ROOT/'research/qoi-next'
P = R/'perf14'
B = ROOT/'bin/qoi-next-research/build-eng15'
D = R/'eng15'

SETS = {
    'strat': [('rgb','rgb_strat'),('rgba','rgba_strat'),('i420','i420_strat'),('yuva','yuva_strat')],
    'full': [('rgb','rgb_full59'),('rgba','rgba_full148'),('i420','i420_full320'),('yuva','yuva_full119')],
    'new4': [('rgba','new4_rgba'),('i420','new4_i420'),('yuva','new4_yuva')],
    'bear': [('rgba','bear_rgba'),('i420','bear_i420'),('yuva','bear_yuva')],
}
STRAT_LABELS = ['ref','ref15','pruned','packed','bitio','exact','color','combined','eng']
FULL_LABELS = ['ref','ref15','eng']

def run_set(kind, fmt, manifest):
    labels = STRAT_LABELS if kind == 'strat' else FULL_LABELS
    m = P/'manifests'/(manifest + '.tsv')
    rows = list(csv.DictReader(m.open(), delimiter='\t'))
    stage = B/'equiv_tmp'
    if stage.exists(): shutil.rmtree(stage)
    stage.mkdir(parents=True)
    out_csv = D/'results'/f'equiv_{kind}_{fmt}.csv'
    args = [str(B/'driver'), '--manifest', str(m), '--format', fmt, '--cpu', '6',
            '--samples', '0', '--modes', 'public', '--cross-decoder', 'ref',
            '--cross-labels', ','.join(l for l in labels if l not in ('ref','ref15')),
            '--dump-dir', str(stage), '--dump-labels', ','.join(labels),
            '--verify-out', str(out_csv)]
    for l in labels: args += ['--plugin', f'{B}/plugins/{l}.so:{l}']
    log = B/'logs'/f'equiv_{kind}_{fmt}.log'
    with log.open('w') as f: sp.run(args, check=True, stdout=f, stderr=f)
    vrows = list(csv.DictReader(out_csv.open()))
    assert len(vrows) == len(labels) * len(rows), (kind, fmt, len(vrows), len(labels), len(rows))
    bad = [r for r in vrows if r['own_public_ok'] != '1' or (r['cross_decode_ok'] not in ('1',) and r['label'] not in ('ref','ref15'))]
    mismatches = []
    for it in rows:
        base = (stage/'ref'/(it['id'] + '.stream')).read_bytes()
        for l in labels:
            got = (stage/l/(it['id'] + '.stream')).read_bytes()
            if got != base: mismatches.append([l, it['id'], len(got), len(base)])
    shutil.rmtree(stage)
    return {'set': kind, 'fmt': fmt, 'items': len(rows), 'labels': labels,
            'verify_rows': len(vrows), 'derive_failures': len(bad), 'stream_mismatches': mismatches,
            'stream_bytes_ref': None}

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--sets', default='strat,new4,bear,full')
    a = ap.parse_args()
    summary = []
    ok = True
    head = {'eng15_sha256': hashlib.sha256((R/'eng15/qoi_next.h').read_bytes()).hexdigest(),
            'ref_sha256': hashlib.sha256((R/'c99ref14/qoi_next.h').read_bytes()).hexdigest(),
            'ref15_sha256': hashlib.sha256((R/'c99ref15/qoi_next.h').read_bytes()).hexdigest()}
    print(json.dumps(head), flush=True)
    for kind in a.sets.split(','):
        for fmt, manifest in SETS[kind]:
            r = run_set(kind, fmt, manifest)
            print(json.dumps(r), flush=True)
            summary.append(r)
            if r['derive_failures'] or r['stream_mismatches']: ok = False
    (D/'results'/'equiv_summary.json').write_text(json.dumps({'ok': ok, **head, 'sets': summary}, indent=2) + '\n')
    print('EQUIV_OK' if ok else 'EQUIV_FAIL')
    return 0 if ok else 1

if __name__ == '__main__':
    sys.exit(main())
