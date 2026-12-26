#!/usr/bin/env python3
# 对 codec 团队导出的最终实际码流直接做独立解析/解码/重编码（不经过我们自己生成的副本）。
import csv, json, os, subprocess

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..', '..'))
BIN = os.path.join(ROOT, 'bin', 'qoi-next-research', 'round8-verify')
VERIFY = os.path.join(BIN, 'stream_verify_independent')

def read_csv(path):
    with open(path, newline='', encoding='utf-8-sig') as f: return list(csv.DictReader(f))

def main():
    est_rgb = read_csv(os.path.join(HERE, 'estimate_rgb.csv'))
    est_yuv = read_csv(os.path.join(HERE, 'estimate_i420.csv'))
    rawman = {}
    with open(os.path.join(BIN, 'manifest.tsv'), encoding='utf-8') as f:
        for line in f:
            k, i, w, h, p = line.rstrip('\n').split('\t'); rawman[(k, i)] = p
    rgb_dir = os.path.join(ROOT, 'bin', 'qoi-next-research', 'build-rgb8', 'streams_rgb24')
    yuv_dir = os.path.join(ROOT, 'bin', 'qoi-next-research', 'build-yuv8', 'streams', 'main')
    sm = os.path.join(BIN, 'stream_manifest_exported.tsv')
    with open(sm, 'w', encoding='utf-8', newline='') as f:
        for it in est_rgb:
            f.write('rgb\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n' % (it['id'], it['w'], it['h'], rawman[('rgb', it['id'])], os.path.join(rgb_dir, it['id'] + '.rgb8'), it['est_maskup_bytes'], it['ref']))
        for it in est_yuv:
            f.write('i420\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n' % (it['id'], it['w'], it['h'], rawman[('i420', it['id'])], os.path.join(yuv_dir, it['id'] + '.yuv8'), it['est_up_bytes'], it['ref']))
    rawout = os.path.join(BIN, 'stream_verify_exported_raw.csv')
    with open(rawout, 'w', encoding='utf-8', newline='') as fo:
        r = subprocess.run(['taskset', '-c', '3', VERIFY, sm], stdout=fo)
    if r.returncode != 0: raise SystemExit('verifier rc=%d' % r.returncode)
    rows = read_csv(rawout)
    prev = read_csv(os.path.join(HERE, 'stream_verify.csv'))
    key = lambda x: (x['kind'], x['id'])
    pmap = {key(x): x for x in prev}
    diffs = []
    for x in rows:
        y = pmap.get(key(x))
        if y is None: diffs.append((key(x), 'missing_in_own')); continue
        for k in x:
            if x[k] != y.get(k): diffs.append((key(x), k, x[k], y.get(k)))
    ok = {k: sum(1 for x in rows if x['kind'] == k) for k in ('rgb', 'i420')}
    good = {k: sum(1 for x in rows if x['kind'] == k and all(x[f] == '1' for f in ('header_ok', 'container_ok', 'decode_ok', 'raw_equal', 'reencode_equal'))) for k in ('rgb', 'i420')}
    oh32 = {k: sum(1 for x in rows if x['kind'] == k and x['overhead_bytes'] == '32') for k in ('rgb', 'i420')}
    eqexp = {k: sum(1 for x in rows if x['kind'] == k and x['actual_bytes'] == x['expected_bytes']) for k in ('rgb', 'i420')}
    out = dict(n=ok, all_checks_ok=good, overhead_32=oh32, actual_eq_estimate=eqexp, diffs_vs_own_generated=diffs, errs=[(x['kind'], x['id'], x['err']) for x in rows if x['err'] != 'ok'])
    with open(os.path.join(HERE, 'stream_verify_exported_summary.json'), 'w', encoding='utf-8') as f: json.dump(out, f, ensure_ascii=False, indent=1)
    print(json.dumps(out, ensure_ascii=False, indent=1))

if __name__ == '__main__': main()
