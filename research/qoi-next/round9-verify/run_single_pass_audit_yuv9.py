#!/usr/bin/env python3
# 第九轮 YUV9 单遍/固定内存独立审计驱动：对 codec 导出的 306 条 flags7 实际流调用审计程序。
import csv, json, os, subprocess
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..', '..'))
BIN = os.path.join(ROOT, 'bin', 'qoi-next-research', 'round9-verify')
BUILD = os.path.join(ROOT, 'bin', 'qoi-next-research', 'build-yuv9')
def read_csv(p):
    with open(p, newline='', encoding='utf-8-sig') as f: return list(csv.DictReader(f))
est = {r['id']: r for r in read_csv(os.path.join(HERE, 'estimate_review8.csv'))}
meta = {}
with open(os.path.join(BIN, 'manifest_review8.tsv'), encoding='utf-8') as f:
    for line in f:
        src, id, w, h, raw = line.rstrip('\n').split('\t'); meta[id] = (int(w), int(h), raw)
manifest = os.path.join(BIN, 'yuv9_single_pass_manifest.tsv')
with open(manifest, 'w', encoding='utf-8', newline='') as f:
    for id, e in est.items():
        w, h, raw = meta[id]
        st = os.path.join(BUILD, 'streams', 'tailTagRow', id + '.yuv8')
        f.write('i420\t%s\t%d\t%d\t%s\t%s\t%s\t%s\n' % (id, w, h, raw, st, e['tailTagRow'], e['qoy']))
outcsv = os.path.join(HERE, 'single_pass_audit_yuv9.csv')
log = open(os.path.join(BIN, 'single_pass_audit_yuv9.stderr'), 'w')
r = subprocess.run(['taskset', '-c', '3', os.path.join(BIN, 'single_pass_audit_yuv9'), manifest, outcsv], stderr=log)
log.close()
print('audit rc', r.returncode, open(os.path.join(BIN, 'single_pass_audit_yuv9.stderr')).read()[-1000:])
rows = read_csv(outcsv)
rr = [x for x in rows if x['kind'] == 'i420']
summ = dict(n=len(rr), rows_expected=sum(int(x['rows_expected']) for x in rr), rows_seen=sum(int(x['rows_seen']) for x in rr), rows_order_ok=sum(1 for x in rr if x['rows_order_ok']=='1'), header_first=sum(1 for x in rr if x['header_first']=='1'), tail_last=sum(1 for x in rr if x['tail_last']=='1'), tail_bits_ok=sum(1 for x in rr if x['tail_bits_ok']=='1'), stream_equal=sum(1 for x in rr if x['stream_equal']=='1'), alloc_match=sum(1 for x in rr if x['alloc_match']=='1'), prefix_checks=sum(int(x['prefix_checks']) for x in rr), prefix_failures=sum(int(x['prefix_failures']) for x in rr), alloc_bytes_distinct=sorted(set(int(x['alloc_bytes']) for x in rr))[:10], max_alloc=max(int(x['alloc_bytes']) for x in rr), max_w=max(int(x['w']) for x in rr), out_bytes=sum(int(x['out_bytes']) for x in rr))
print(json.dumps(summ, ensure_ascii=False, indent=1))
with open(os.path.join(HERE, 'single_pass_audit_yuv9_summary.json'), 'w', encoding='utf-8') as f: json.dump(summ, f, ensure_ascii=False, indent=1)
