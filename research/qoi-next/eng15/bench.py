#!/usr/bin/env python3
"""eng15 screening benchmark: perf14 driver, public whole-image API.
Non-exclusive, short screening window (not acceptance timing; gate15 owns final).
"""
import argparse, csv, json, statistics as st, subprocess as sp, tempfile, shutil, time
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
R = ROOT/'research/qoi-next'
P = R/'perf14'
B = ROOT/'bin/qoi-next-research/build-eng15'
D = R/'eng15'
UP = {'rgb':'qoi','rgba':'qoi','i420':'qoy','yuva':'qoy'}
MAIN = {'rgb':['ref','pruned','color','combined','eng'], 'rgba':['ref','pruned','color','combined','eng'],
        'i420':['ref','pruned','combined','eng'], 'yuva':['ref','pruned','combined','eng']}
STRAT = ['ref','pruned','combined','eng']

def loadavg(): return Path('/proc/loadavg').read_text().strip()

def bench(fmt, kind, names, samples, cpu, target=90, warmup=40, seed=1495):
    if kind == 'main': m = R/'perf13/manifests'/(fmt + '_main.tsv')
    else: m = P/'manifests'/(fmt + '_strat.tsv')
    stem = fmt + '_' + kind
    inputs = list(csv.DictReader(m.open(), delimiter='\t'))
    up = UP[fmt]
    labels = names + [up]
    stage = B/'bench_tmp'
    if stage.exists(): shutil.rmtree(stage)
    stage.mkdir(parents=True)
    out_csv = D/'results'/('bench_' + stem + '.csv')
    ver_csv = B/'bench_tmp'/('verify_' + stem + '.csv')
    qn = [l for l in labels if l != up]
    args = [str(B/'driver'), '--manifest', str(m), '--format', fmt, '--cpu', str(cpu),
            '--samples', str(samples), '--target-ms', str(target), '--warmup-ms', str(warmup),
            '--seed', str(seed), '--hw-counters', '--modes', 'public',
            '--cross-decoder', 'ref', '--cross-labels', ','.join(l for l in qn if l != 'ref'),
            '--dump-dir', str(stage), '--dump-labels', ','.join(qn),
            '--out', str(out_csv), '--verify-out', str(ver_csv)]
    for l in labels: args += ['--plugin', f'{B}/plugins/{l}.so:{l}']
    log = B/'logs'/('bench_' + stem + '.log')
    with log.open('w') as f: sp.run(args, check=True, stdout=f, stderr=f)
    vrows = list(csv.DictReader(ver_csv.open()))
    assert len(vrows) == len(labels) * len(inputs)
    for it in inputs:
        base = (stage/'ref'/(it['id'] + '.stream')).read_bytes()
        for l in qn:
            assert (stage/l/(it['id'] + '.stream')).read_bytes() == base, (l, it['id'])
    sizes = {}
    for l in labels:
        sizes[l] = {r['item']: int(r['stream_bytes']) for r in vrows if r['label'] == l}
    wins = sum(sizes['eng'][it['id']] < sizes[up][it['id']] for it in inputs)
    shutil.rmtree(stage)
    rows = list(csv.DictReader(out_csv.open()))
    res = []
    for l in labels:
        for op in ('encode','decode'):
            rr = sorted([r for r in rows if r['label'] == l and r['op'] == op and r['mode'] == 'public'], key=lambda r: int(r['round']))
            assert len(rr) == samples, (l, op, len(rr))
            def speed(label):
                return {int(r['round']): float(r['mbps']) for r in rows if r['label'] == label and r['op'] == op and r['mode'] == 'public'}
            sp_l = speed(l)
            med = st.median(sp_l.values())
            ib = st.median(int(r['instructions'])/int(r['total_bytes']) for r in rr) if all(int(r['hw_ok']) for r in rr) else 0.0
            cb = st.median(int(r['cycles'])/int(r['total_bytes']) for r in rr) if all(int(r['hw_ok']) for r in rr) else 0.0
            def ratio(base):
                if base not in labels or base == l: return None
                sb = speed(base)
                return round(st.median(sp_l[k]/sb[k] for k in sp_l), 4)
            res.append({'layout': fmt, 'kind': kind, 'label': l, 'op': op, 'samples': samples, 'cpu': cpu,
                        'median_mbps': round(med, 3), 'instr_per_byte': round(ib, 3), 'cycles_per_byte': round(cb, 3),
                        'ratio_vs_pruned': ratio('pruned'), 'ratio_vs_upstream': ratio(up), 'ratio_vs_combined': ratio('combined'), 'ratio_vs_ref': ratio('ref'),
                        'stream_bytes': sum(sizes[l].values()),
                        'stream_wins_vs_upstream': wins if l in ('eng','pruned','ref','combined') else None})
    for r in res:
        if r['label'] in ('pruned','combined','eng', up):
            print(f"{r['kind']:5s} {r['layout']:4s} {r['op']:6s} {r['label']:8s} {r['median_mbps']:8.2f} MB/s  {r['instr_per_byte']:7.2f} i/B  {r['cycles_per_byte']:7.2f} c/B  vs_pruned={r['ratio_vs_pruned']} vs_up={r['ratio_vs_upstream']}", flush=True)
    return res

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--kinds', default='main,strat')
    ap.add_argument('--layouts', default='rgb,rgba,i420,yuva')
    ap.add_argument('--samples-main', type=int, default=5)
    ap.add_argument('--samples-strat', type=int, default=3)
    ap.add_argument('--cpu', default='10')
    ap.add_argument('--tag', default='all')
    a = ap.parse_args()
    env = {'cpu': a.cpu, 'started': time.strftime('%Y-%m-%dT%H:%M:%S'), 'loadavg_before': loadavg(), 'loadavg_after': None}
    out = []
    for kind in a.kinds.split(','):
        for fmt in a.layouts.split(','):
            names = MAIN[fmt] if kind == 'main' else STRAT
            out += bench(fmt, kind, names, a.samples_main if kind == 'main' else a.samples_strat, a.cpu)
    env['loadavg_after'] = loadavg(); env['finished'] = time.strftime('%Y-%m-%dT%H:%M:%S')
    (D/'results'/('bench_env_' + a.tag + '.json')).write_text(json.dumps(env, indent=2) + '\n')
    (D/'results'/f'bench_summary_{a.tag}.json').write_text(json.dumps(out, indent=2) + '\n')
    print('BENCH_DONE', a.tag, len(out), env)

if __name__ == '__main__':
    main()
