#!/usr/bin/env python3
# 第九轮阶段 2：独立解析/解码/重编码 YUV9 导出实际流；自动发现 build-yuv9/streams/<config>/<id>.yuv8。
import csv, json, os, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..', '..'))
BIN = os.path.join(ROOT, 'bin', 'qoi-next-research', 'round9-verify')
BUILD = os.path.join(ROOT, 'bin', 'qoi-next-research', 'build-yuv9')
VERIFY = os.path.join(BIN, 'stream_verify_yuv9_independent')
NAMES = ['base', 'tail', 'tagOnly', 'tailTag', 'rowOnly', 'tailRow', 'tagRow', 'tailTagRow']
CONFIG_FLAGS = {n: i for i, n in enumerate(NAMES)}
STAT_MAP = {'full': 'full_blocks', 'left': 'left_blocks', 'up': 'up_blocks', 'zero': 'zero_run_blocks',
            'tail_blocks': 'tail_blocks', 'tail_bytes': 'tail_raw_bytes', 'tail_up': 'tail_up_blocks',
            'copied_rows': 'copied_rows', 'row_flag_bits': 'row_flag_bits', 'left_tag14': 'left_tag14', 'up_tag14': 'up_tag14',
            'run_short': 'run_short_tags', 'run_long': 'run_long_tokens', 'run256': 'run_tokens_256',
            'same_rows': 'same_rows', 'left_fixed_total': 'left_fixed_total', 'left_rice_total': 'left_rice_total',
            'up_fixed_total': 'up_fixed_total', 'up_rice_total': 'up_rice_total', 'up_ties_left': 'up_ties_left'}

def read_csv(p):
    with open(p, newline='', encoding='utf-8-sig') as f: return list(csv.DictReader(f))

def main():
    est = {r['id']: r for r in read_csv(os.path.join(HERE, 'estimate_review8.csv'))}
    meta = {}
    with open(os.path.join(BIN, 'manifest_review8.tsv'), encoding='utf-8') as f:
        for line in f:
            src, id, w, h, raw = line.rstrip('\n').split('\t')
            meta[id] = (int(w), int(h), raw, src)
    streams_root = os.path.join(BUILD, 'streams')
    dirs = []
    if os.path.isdir(streams_root):
        for d in sorted(os.listdir(streams_root)):
            p = os.path.join(streams_root, d)
            if os.path.isdir(p) and d in CONFIG_FLAGS: dirs.append((d, p))
    if not dirs: raise SystemExit('no stream dirs under ' + streams_root)
    manifest = []
    found = {}
    for name, d in dirs:
        flags = CONFIG_FLAGS[name]
        files = sorted(f for f in os.listdir(d) if f.endswith('.yuv8') or f.endswith('.yuv9'))
        found[name] = len(files)
        for fn in files:
            id = fn.rsplit('.', 1)[0]
            if id not in est: raise SystemExit('stream id not in estimate: ' + id)
            w, h, raw, src = meta[id]
            e = est[id]
            expected = int(e[name]); ref = int(e['qoy'])
            manifest.append((flags, id, w, h, raw, os.path.join(d, fn), expected, ref))
    mp = os.path.join(BIN, 'yuv9_stream_manifest.tsv')
    with open(mp, 'w', encoding='utf-8', newline='') as f:
        for row in manifest: f.write('\t'.join(str(x) for x in row) + '\n')
    rawout = os.path.join(BIN, 'yuv9_stream_verify_raw.csv')
    with open(rawout, 'w', encoding='utf-8', newline='') as fo:
        subprocess.run(['taskset', '-c', '3', VERIFY, mp], check=True, stdout=fo)
    rows = read_csv(rawout)
    # write tracked stream_verify_yuv9.csv with a config column
    for r in rows: r['config'] = NAMES[int(r['flags'])]; r['dataset'] = meta[r['id']][3]
    cols = ['config', 'dataset'] + [c for c in rows[0] if c not in ('config', 'dataset')]
    with open(os.path.join(HERE, 'stream_verify_yuv9.csv'), 'w', encoding='utf-8', newline='') as f:
        wr = csv.DictWriter(f, fieldnames=cols); wr.writeheader(); wr.writerows(rows)
    summary = {'streams_found': found, 'configs': {}}
    for flags in sorted(set(int(r['flags']) for r in rows)):
        name = NAMES[flags]; rr = [r for r in rows if int(r['flags']) == flags]
        bad = lambda key: [r['id'] for r in rr if r[key] != '1']
        expdiff = [(r['id'], r['actual_bytes'], r['expected_bytes']) for r in rr if int(r['actual_bytes']) != int(r['expected_bytes'])]
        losers = [(r['id'], int(r['actual_bytes']), int(r['ref']), int(r['actual_bytes']) - int(r['ref'])) for r in rr if int(r['actual_bytes']) >= int(r['ref'])]
        d = dict(n=len(rr), header_ok=len(rr) - len(bad('header_ok')), container_ok=len(rr) - len(bad('container_ok')), decode_ok=len(rr) - len(bad('decode_ok')), raw_equal=len(rr) - len(bad('raw_equal')), reencode_equal=len(rr) - len(bad('reencode_equal')), overhead_32=sum(1 for r in rr if r['overhead_bytes'] == '32'), actual_eq_expected=len(rr) - len(expdiff), mismatch_expected=expdiff[:20], wins=len(rr) - len(losers), losers=losers[:20], total_actual=sum(int(r['actual_bytes']) for r in rr), total_ref=sum(int(r['ref']) for r in rr), total_ratio=sum(int(r['actual_bytes']) for r in rr) / sum(int(r['ref']) for r in rr) - 1.0, errors=[(r['id'], r['err']) for r in rr if r['err'] != 'ok'])
        # compare against codec matrix CSV if exists
        mpath = os.path.join(BUILD, 'results', 'matrix_flags_%d.csv' % flags)
        cmp = {}
        if os.path.exists(mpath) and os.path.getsize(mpath) > 0:
            mat = {r['id']: r for r in read_csv(mpath)}
            mm = []; sm = []; pb = []; ex = []
            for r in rr:
                if r['id'] not in mat: mm.append((r['id'], 'missing')); continue
                m = mat[r['id']]
                if int(m['encoded_bytes']) != int(r['actual_bytes']): mm.append((r['id'], m['encoded_bytes'], r['actual_bytes']))
                if int(m['payload_bits']) != int(r['payload_bits']): pb.append((r['id'], m['payload_bits'], r['payload_bits']))
                if int(m['expected_bytes']) != int(r['expected_bytes']): ex.append((r['id'], m['expected_bytes'], r['expected_bytes']))
                stats = dict(kv.split('=') for kv in r['stats'].split(';'))
                for sk, mk in STAT_MAP.items():
                    if sk in stats and m.get(mk, '') != '' and int(m[mk]) != int(stats[sk]): sm.append((r['id'], mk, m[mk], stats[sk]))
            cmp = dict(matrix_rows=len(mat), encoded_bytes_mismatch=len(mm), payload_bits_mismatch=len(pb), expected_mismatch=len(ex), stats_mismatch=len(sm), details=(mm + pb + ex + sm)[:30])
        d['matrix_compare'] = cmp
        summary['configs'][name] = d
    with open(os.path.join(HERE, 'stream_verify_yuv9_summary.json'), 'w', encoding='utf-8') as f: json.dump(summary, f, ensure_ascii=False, indent=1)
    print(json.dumps({k: {kk: vv for kk, vv in v.items() if kk not in ('mismatch_expected', 'losers', 'errors')} for k, v in summary['configs'].items()} | {'streams_found': found}, ensure_ascii=False, indent=1))

if __name__ == '__main__': main()
