#!/usr/bin/env python3
"""CPU13 short CRC-ablation screening with perf14 perf_driver (NON-FINAL)."""
import csv, json, os, statistics as st, subprocess as sp, sys, time
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
B = ROOT / 'bin/qoi-next-research/build-exp16-port'
MAN = ROOT / 'research/qoi-next/perf14/manifests/i420_strat.tsv'
LOCK = ROOT / 'bin/qoi-next-research/build-bench-rounds/bench.lock'
LABELS = ['crc_orig', 'crc_none', 'crc_serial', 'crc_slice4', 'crc_slice8', 'crc_swar']

def rel(p):
    return str(Path(p).resolve().relative_to(ROOT))

def lock_free():
    if not LOCK.exists(): return True
    return sp.run(['bash', '-lc', f"flock -n '{LOCK}' -c true"], capture_output=True).returncode == 0

def main():
    tag = sys.argv[1] if len(sys.argv) > 1 else 'crc'
    samples = int(sys.argv[2]) if len(sys.argv) > 2 else 3
    target_ms = int(sys.argv[3]) if len(sys.argv) > 3 else 40
    warmup_ms = int(sys.argv[4]) if len(sys.argv) > 4 else 15
    seed = 1605
    outdir = B / ('run_time_' + tag)
    outdir.mkdir(parents=True, exist_ok=True)
    probe = sp.run(['bash', '-lc', "pgrep -af 'perf_driver' | grep -v pgrep || true"], capture_output=True, text=True).stdout.strip()
    if probe:
        print('other perf_driver running:'); print(probe); return 3
    if not lock_free():
        print('bench.lock held; refusing timing'); return 3
    info = {'tag': tag, 'non_final': True, 'cpu': 13, 'samples': samples, 'target_ms': target_ms,
            'warmup_ms': warmup_ms, 'seed': seed, 'start': time.strftime('%Y-%m-%dT%H:%M:%S%z'),
            'loadavg_before': Path('/proc/loadavg').read_text().strip(), 'other_perf_driver': probe}
    args = [str(B / 'driver'), '--manifest', rel(MAN), '--format', 'i420', '--cpu', '13',
            '--modes', 'public', '--ops', 'encode,decode', '--hw-counters',
            '--samples', str(samples), '--target-ms', str(target_ms), '--warmup-ms', str(warmup_ms),
            '--seed', str(seed), '--out', rel(outdir / 'raw_samples.csv'),
            '--verify-out', rel(outdir / 'verify.csv'), '--sizes-out', rel(outdir / 'sizes.csv')]
    for lab in LABELS:
        args += ['--plugin', rel(B / (lab + '.so')) + ':' + lab]
    t0 = time.time()
    with (outdir / 'driver.log').open('w') as f:
        sp.run(args, cwd=ROOT, check=True, stdout=f, stderr=f)
    info['elapsed_s'] = round(time.time() - t0, 2)
    info['loadavg_after'] = Path('/proc/loadavg').read_text().strip()
    info['end'] = time.strftime('%Y-%m-%dT%H:%M:%S%z')
    (outdir / 'run_info.json').write_text(json.dumps(info, indent=1) + '\n')
    rows = list(csv.DictReader((outdir / 'raw_samples.csv').open()))
    data = {}
    for lab in LABELS:
        for op in ['encode', 'decode']:
            rr = [r for r in rows if r['label'] == lab and r['op'] == op and r['mode'] == 'public']
            rr.sort(key=lambda r: int(r['round']))
            mbps = [float(r['mbps']) for r in rr]
            ib = [int(r['instructions']) / int(r['total_bytes']) for r in rr]
            cb = [int(r['cycles']) / int(r['total_bytes']) for r in rr]
            data[(lab, op)] = {'rounds': len(rr), 'mbps_median': st.median(mbps),
                              'instr_per_B_median': st.median(ib), 'cycles_per_B_median': st.median(cb),
                              'mbps_all': mbps, 'instr_all': ib, 'cycles_all': cb,
                              'all_hw_ok': all(int(r['hw_ok']) == 1 for r in rr),
                              'cpus': sorted(set(int(r['cpu']) for r in rr)),
                              'passes': [int(r['passes']) for r in rr]}
    rep = {'tag': tag, 'non_final': True, 'info': info, 'labels': LABELS, 'data': {}, 'deltas': {}}
    for lab in LABELS:
        rep['data'][lab] = {}
        for op in ['encode', 'decode']:
            d = dict(data[(lab, op)])
            base_none = data[('crc_none', op)]
            d['vs_none'] = {
                'instr_delta': d['instr_per_B_median'] - base_none['instr_per_B_median'],
                'cycles_delta': d['cycles_per_B_median'] - base_none['cycles_per_B_median'],
                'cycles_pct_of_total': (d['cycles_per_B_median'] - base_none['cycles_per_B_median']) / d['cycles_per_B_median'] * 100.0 if d['cycles_per_B_median'] else 0.0,
                'mbps_ratio_none_over_label': st.median([a / b for a, b in zip(base_none['mbps_all'], d['mbps_all'])]),
                'mbps_ratio_median': base_none['mbps_median'] / d['mbps_median'] if d['mbps_median'] else 0.0,
            }
            d['vs_orig'] = {
                'instr_delta': d['instr_per_B_median'] - data[('crc_orig', op)]['instr_per_B_median'],
                'cycles_delta': d['cycles_per_B_median'] - data[('crc_orig', op)]['cycles_per_B_median'],
            }
            rep['data'][lab][op] = d
    out = HERE / 'results' / ('timing_' + tag + '.json')
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps(rep, indent=1) + '\n')
    print(json.dumps(info, indent=1))
    print('NON-FINAL CPU13 short screening; label op MB/s instr/B cyc/B d_instr d_cyc vs_none_cyc_pct_of_total')
    for lab in LABELS:
        for op in ['encode', 'decode']:
            d = rep['data'][lab][op]
            print(f"{lab:10s} {op:6s} {d['mbps_median']:8.2f} {d['instr_per_B_median']:7.3f} {d['cycles_per_B_median']:7.3f} "
                  f"{d['vs_none']['instr_delta']:8.3f} {d['vs_none']['cycles_delta']:8.3f} {d['vs_none']['cycles_pct_of_total']:6.2f}% "
                  f"cpus={d['cpus']} hw_ok={d['all_hw_ok']}")
    print('wrote', rel(out))
    return 0

if __name__ == '__main__':
    sys.exit(main())
