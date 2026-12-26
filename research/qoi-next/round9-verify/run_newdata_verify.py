#!/usr/bin/env python3
# 独立复核 round9-newdata 14 条 flags7 实际 YUV9 流（raw 来自 data/round9/video，SHA 由 verifier 间接仍用原始 raw）。
import csv, json, os, subprocess
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..', '..'))
BIN = os.path.join(ROOT, 'bin', 'qoi-next-research', 'round9-verify')
VERIFY = os.path.join(BIN, 'stream_verify_yuv9_independent')
def read(p):
    with open(p, newline='', encoding='utf-8-sig') as f: return list(csv.DictReader(f))
man = read(os.path.join(ROOT, 'bin/qoi-next-research/build-yuv9/results/round9_newdata_streams_manifest.csv'))
flags = {r['id']: r for r in read(os.path.join(ROOT, 'research/qoi-next/yuv9/results/round9_newdata_flags7.csv'))}
mp = os.path.join(BIN, 'newdata_verify_manifest.tsv')
with open(mp, 'w', encoding='utf-8') as f:
    for r in man:
        id = r['id']; raw = os.path.join(ROOT, 'bin/qoi-next-research/data/round9/video', id + '_i420.raw')
        st = os.path.join(ROOT, r['relative_path'])
        f.write('7\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n' % (id, r['width'], r['height'], raw, st, r['bytes'], flags[id]['qoy_ref']))
out = os.path.join(BIN, 'newdata_verify_raw.csv')
with open(out, 'w', encoding='utf-8') as fo: subprocess.run(['taskset', '-c', '3', VERIFY, mp], check=True, stdout=fo)
rows = read(out)
bad = lambda k: [r['id'] for r in rows if r[k] != '1']
wins = [(r['id'], int(r['actual_bytes']), int(r['ref']), int(r['actual_bytes']) - int(r['ref'])) for r in rows if int(r['actual_bytes']) < int(r['ref'])]
losers = [(r['id'], int(r['actual_bytes']), int(r['ref'])) for r in rows if int(r['actual_bytes']) >= int(r['ref'])]
summ = dict(n=len(rows), header_ok=len(rows)-len(bad('header_ok')), container_ok=len(rows)-len(bad('container_ok')), decode_ok=len(rows)-len(bad('decode_ok')), raw_equal=len(rows)-len(bad('raw_equal')), reencode_equal=len(rows)-len(bad('reencode_equal')), overhead_32=sum(1 for r in rows if r['overhead_bytes']=='32'), actual_eq_codec_meta=sum(1 for r in rows if r['actual_bytes']==r['expected_bytes']), wins=len(wins), losers=losers, total_actual=sum(int(r['actual_bytes']) for r in rows), total_expected=sum(int(r['expected_bytes']) for r in rows), total_qoy=sum(int(r['ref']) for r in rows), total_ratio=sum(int(r['actual_bytes']) for r in rows)/sum(int(r['ref']) for r in rows)-1, errors=[(r['id'], r['err']) for r in rows if r['err'] != 'ok'])
with open(os.path.join(HERE, 'stream_verify_yuv9_newdata.csv'), 'w', encoding='utf-8', newline='') as f:
    wr = csv.DictWriter(f, fieldnames=list(rows[0].keys())); wr.writeheader(); wr.writerows(rows)
with open(os.path.join(HERE, 'stream_verify_yuv9_newdata_summary.json'), 'w', encoding='utf-8') as f: json.dump(summ, f, ensure_ascii=False, indent=1)
print(json.dumps(summ, ensure_ascii=False, indent=1))
