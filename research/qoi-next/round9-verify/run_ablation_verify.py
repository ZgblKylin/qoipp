#!/usr/bin/env python3
# 生成并独立复核主集+留出（234 条）的主要消融列实际码流：base(0),tail(1),tailTag(3),rowOnly(4),tailRow(5)。
# tailTagRow(7) 已有 codec 团队导出的 306 条，由 run_stream_verify_yuv9.py 覆盖。
import csv, json, os, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..', '..'))
BIN = os.path.join(ROOT, 'bin', 'qoi-next-research', 'round9-verify')
BUILD = os.path.join(ROOT, 'bin', 'qoi-next-research', 'build-yuv9')
GEN = os.path.join(BIN, 'gen_yuv9_streams')
VERIFY = os.path.join(BIN, 'stream_verify_yuv9_independent')
CONFIGS = [('base', 0), ('tail', 1), ('tailTag', 3), ('rowOnly', 4), ('tailRow', 5)]
STAT_MAP = {'full': 'full_blocks', 'left': 'left_blocks', 'up': 'up_blocks', 'zero': 'zero_run_blocks',
            'tail_blocks': 'tail_blocks', 'tail_bytes': 'tail_raw_bytes', 'tail_up': 'tail_up_blocks',
            'copied_rows': 'copied_rows', 'row_flag_bits': 'row_flag_bits', 'left_tag14': 'left_tag14', 'up_tag14': 'up_tag14',
            'run_short': 'run_short_tags', 'run_long': 'run_long_tokens', 'run256': 'run_tokens_256',
            'same_rows': 'same_rows', 'left_fixed_total': 'left_fixed_total', 'left_rice_total': 'left_rice_total',
            'up_fixed_total': 'up_fixed_total', 'up_rice_total': 'up_rice_total', 'up_ties_left': 'up_ties_left'}

def read_csv(p):
    with open(p, newline='', encoding='utf-8-sig') as f: return list(csv.DictReader(f))

def main():
    mode = sys.argv[1] if len(sys.argv) > 1 else 'all'
    est = {r['id']: r for r in read_csv(os.path.join(HERE, 'estimate_review8.csv'))}
    meta = {}
    with open(os.path.join(BIN, 'manifest_review8.tsv'), encoding='utf-8') as f:
        for line in f:
            src, id, w, h, raw = line.rstrip('\n').split('\t'); meta[id] = (int(w), int(h), raw, src)
    items = [id for id in est if est[id]['source'] in ('main', 'holdout')]
    if len(items) != 234: raise SystemExit('expected 234 main+holdout ids, got %d' % len(items))
    root = os.path.join(BIN, 'streams_ablate')
    if mode in ('all', 'gen'):
        lines = []
        for name, flags in CONFIGS:
            d = os.path.join(root, name); os.makedirs(d, exist_ok=True)
            for id in items:
                w, h, raw, src = meta[id]
                lines.append('%d\t%s\t%d\t%d\t%s\t%s' % (flags, id, w, h, raw, os.path.join(d, id + '.yuv8')))
        mp = os.path.join(BIN, 'ablate_gen_manifest.tsv')
        with open(mp, 'w', encoding='utf-8', newline='') as f: f.write('\n'.join(lines) + '\n')
        print('[gen] encoding %d streams on CPU3' % len(lines), flush=True)
        r = subprocess.run(['taskset', '-c', '3', GEN, mp], capture_output=True, text=True)
        print(r.stderr.strip()[-500:], flush=True)
        if r.returncode != 0: raise SystemExit('gen failed: ' + r.stderr[-1000:])
    if mode in ('all', 'verify'):
        outrows = []; summary = {'configs': {}}
        for name, flags in CONFIGS:
            d = os.path.join(root, name)
            vman = os.path.join(BIN, 'ablate_verify_manifest_%s.tsv' % name)
            with open(vman, 'w', encoding='utf-8', newline='') as f:
                for id in items:
                    w, h, raw, src = meta[id]
                    e = est[id]
                    f.write('%d\t%s\t%d\t%d\t%s\t%s\t%s\t%s\n' % (flags, id, w, h, raw, os.path.join(d, id + '.yuv8'), e[name], e['qoy']))
            rawout = os.path.join(BIN, 'ablate_verify_raw_%s.csv' % name)
            with open(rawout, 'w', encoding='utf-8', newline='') as fo:
                subprocess.run(['taskset', '-c', '3', VERIFY, vman], check=True, stdout=fo)
            rr = read_csv(rawout)
            for r in rr: r['config'] = name; r['dataset'] = est[r['id']]['source']
            outrows += rr
            bad = lambda key: [x['id'] for x in rr if x[key] != '1']
            expdiff = [(x['id'], x['actual_bytes'], x['expected_bytes']) for x in rr if x['actual_bytes'] != x['expected_bytes']]
            losers = [(x['id'], int(x['actual_bytes']), int(x['ref'])) for x in rr if int(x['actual_bytes']) >= int(x['ref'])]
            mat = {x['id']: x for x in read_csv(os.path.join(BUILD, 'results', 'matrix_flags_%d.csv' % flags))}
            mm = []; sm = []; pb = []
            for x in rr:
                m = mat[x['id']]
                if int(m['encoded_bytes']) != int(x['actual_bytes']): mm.append((x['id'], m['encoded_bytes'], x['actual_bytes']))
                if int(m['payload_bits']) != int(x['payload_bits']): pb.append((x['id'], m['payload_bits'], x['payload_bits']))
                stats = dict(kv.split('=') for kv in x['stats'].split(';'))
                for sk, mk in STAT_MAP.items():
                    if int(m[mk]) != int(stats[sk]): sm.append((x['id'], mk, m[mk], stats[sk]))
            summary['configs'][name] = dict(n=len(rr), header_ok=len(rr)-len(bad('header_ok')), container_ok=len(rr)-len(bad('container_ok')), decode_ok=len(rr)-len(bad('decode_ok')), raw_equal=len(rr)-len(bad('raw_equal')), reencode_equal=len(rr)-len(bad('reencode_equal')), overhead_32=sum(1 for x in rr if x['overhead_bytes']=='32'), actual_eq_expected=len(rr)-len(expdiff), mismatch_expected=expdiff[:10], wins=len(rr)-len(losers), losers=losers[:10], total_actual=sum(int(x['actual_bytes']) for x in rr), total_ref=sum(int(x['ref']) for x in rr), total_ratio=sum(int(x['actual_bytes']) for x in rr)/sum(int(x['ref']) for x in rr)-1.0, matrix_encoded_mismatch=len(mm), matrix_payload_bits_mismatch=len(pb), matrix_stats_mismatch=len(sm), details=(mm+pb+sm)[:20])
            print(name, 'verified', len(rr), 'reenc', len(rr)-len(bad('reencode_equal')), flush=True)
        # CSV outputs: per-stream for all configs
        cols = ['config','dataset'] + [c for c in outrows[0] if c not in ('config','dataset')]
        with open(os.path.join(HERE, 'stream_verify_yuv9_ablation.csv'), 'w', encoding='utf-8', newline='') as f:
            wr = csv.DictWriter(f, fieldnames=cols); wr.writeheader(); wr.writerows(outrows)
        with open(os.path.join(HERE, 'stream_verify_yuv9_ablation_summary.json'), 'w', encoding='utf-8') as f: json.dump(summary, f, ensure_ascii=False, indent=1)
        print(json.dumps(summary, ensure_ascii=False, indent=1))

if __name__ == '__main__': main()
