#!/usr/bin/env python3
# 第八轮实际码流复核驱动：用最终 codec 产物生成实际码流到 ignored bin，
# 再交给独立解析/解码/重编码器 stream_verify_independent 核对。
import csv, json, os, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..', '..'))
BIN = os.path.join(ROOT, 'bin', 'qoi-next-research', 'round8-verify')
STREAMS = os.path.join(BIN, 'streams')
RGB_CLI = os.path.join(ROOT, 'bin', 'qoi-next-research', 'build-rgb8', 'rgb8_cli')
GEN_YUV = os.path.join(BIN, 'gen_yuv8_streams')
VERIFY = os.path.join(BIN, 'stream_verify_independent')

def read_csv(path):
    with open(path, newline='', encoding='utf-8-sig') as f: return list(csv.DictReader(f))

def main():
    mode = sys.argv[1] if len(sys.argv) > 1 else 'all'
    est_rgb = read_csv(os.path.join(HERE, 'estimate_rgb.csv'))
    est_yuv = read_csv(os.path.join(HERE, 'estimate_i420.csv'))
    rawman = {}
    with open(os.path.join(BIN, 'manifest.tsv'), encoding='utf-8') as f:
        for line in f:
            k, i, w, h, p = line.rstrip('\n').split('\t')
            rawman[(k, i)] = (int(w), int(h), p)
    os.makedirs(os.path.join(STREAMS, 'rgb8'), exist_ok=True)
    os.makedirs(os.path.join(STREAMS, 'yuv8'), exist_ok=True)
    if mode in ('all', 'gen'):
        print('[gen] RGB via rgb8_cli encode', flush=True)
        for n, it in enumerate(est_rgb):
            w, h, raw = rawman[('rgb', it['id'])]
            out = os.path.join(STREAMS, 'rgb8', it['id'] + '.rgb8')
            r = subprocess.run([RGB_CLI, 'encode', str(w), str(h), raw, out], capture_output=True, text=True)
            if r.returncode != 0: raise SystemExit('rgb8_cli encode failed %s: %s %s' % (it['id'], r.stdout[-200:], r.stderr[-200:]))
            if (n + 1) % 20 == 0: print('  rgb', n + 1, flush=True)
        print('[gen] I420 via gen_yuv8_streams (yuv8::encodeI420 API)', flush=True)
        ym = os.path.join(BIN, 'gen_yuv8_manifest.tsv')
        with open(ym, 'w', encoding='utf-8', newline='') as f:
            for it in est_yuv:
                w, h, raw = rawman[('i420', it['id'])]
                out = os.path.join(STREAMS, 'yuv8', it['id'] + '.qny8')
                f.write('%s\t%d\t%d\t%s\t%s\n' % (it['id'], w, h, raw, out))
        r = subprocess.run(['taskset', '-c', '3', GEN_YUV, ym], capture_output=True, text=True)
        print(r.stderr.strip()[-500:], flush=True)
        if r.returncode != 0: raise SystemExit('gen_yuv8_streams failed: ' + r.stderr[-500:])
    if mode in ('all', 'verify'):
        sm = os.path.join(BIN, 'stream_manifest.tsv')
        with open(sm, 'w', encoding='utf-8', newline='') as f:
            for it in est_rgb:
                w, h, raw = rawman[('rgb', it['id'])]
                st = os.path.join(STREAMS, 'rgb8', it['id'] + '.rgb8')
                f.write('rgb\t%s\t%d\t%d\t%s\t%s\t%s\t%s\n' % (it['id'], w, h, raw, st, it['est_maskup_bytes'], it['ref']))
            for it in est_yuv:
                w, h, raw = rawman[('i420', it['id'])]
                st = os.path.join(STREAMS, 'yuv8', it['id'] + '.qny8')
                f.write('i420\t%s\t%d\t%d\t%s\t%s\t%s\t%s\n' % (it['id'], w, h, raw, st, it['est_up_bytes'], it['ref']))
        rawout = os.path.join(BIN, 'stream_verify_raw.csv')
        print('[verify] independent parse/decode/reencode', flush=True)
        with open(rawout, 'w', encoding='utf-8', newline='') as fo:
            r = subprocess.run(['taskset', '-c', '3', VERIFY, sm], stdout=fo)
        if r.returncode != 0: raise SystemExit('stream_verify_independent failed rc=%d' % r.returncode)
        rows = read_csv(rawout)
        with open(os.path.join(HERE, 'stream_verify.csv'), 'w', encoding='utf-8', newline='') as f:
            wr = csv.DictWriter(f, fieldnames=list(rows[0].keys())); wr.writeheader(); wr.writerows(rows)
        summary = {}
        for kind in ('rgb', 'i420'):
            rr = [x for x in rows if x['kind'] == kind]
            n = len(rr)
            bad = lambda key: [x['id'] for x in rr if x[key] != '1']
            exp = [x for x in rr if int(x['actual_bytes']) != int(x['expected_bytes'])]
            won = [x for x in rr if int(x['actual_bytes']) < int(x['ref'])]
            loser = [(x['id'], int(x['actual_bytes']), int(x['ref']), int(x['actual_bytes']) - int(x['ref'])) for x in rr if int(x['actual_bytes']) >= int(x['ref'])]
            tot_actual = sum(int(x['actual_bytes']) for x in rr); tot_ref = sum(int(x['ref']) for x in rr); tot_exp = sum(int(x['expected_bytes']) for x in rr)
            summary[kind] = dict(n=n, header_ok=len(rr) - len(bad('header_ok')), container_ok=len(rr) - len(bad('container_ok')), decode_ok=len(rr) - len(bad('decode_ok')), raw_equal=len(rr) - len(bad('raw_equal')), reencode_equal=len(rr) - len(bad('reencode_equal')), overhead_32=sum(1 for x in rr if x['overhead_bytes'] == '32'), actual_eq_expected=n - len(exp), mismatch_expected=[(x['id'], x['actual_bytes'], x['expected_bytes']) for x in exp], wins=len(won), losers=loser, total_actual=tot_actual, total_expected=tot_exp, total_ref=tot_ref, total_ratio=tot_actual / tot_ref - 1.0, errors=[(x['id'], x['err']) for x in rr if x['err'] != 'ok'])
        with open(os.path.join(HERE, 'stream_verify_summary.json'), 'w', encoding='utf-8') as f: json.dump(summary, f, ensure_ascii=False, indent=1)
        print(json.dumps(summary, ensure_ascii=False, indent=1))

if __name__ == '__main__': main()
