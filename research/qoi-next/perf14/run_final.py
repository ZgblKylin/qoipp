#!/usr/bin/env python3
"""Run perf14 final timing suites after the lead's GO (WSL, single pinned core)."""
import argparse, csv, datetime, json, os, platform, subprocess as sp, sys, time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
P = ROOT / 'research/qoi-next/perf14'
B = ROOT / 'bin/qoi-next-research/build-perf14'
BREL = B.relative_to(ROOT).as_posix()
RES = P / 'results'
RAW = RES / 'raw_samples'
SIZES = RES / 'stream_sizes'
DRIVER = BREL + '/perf_driver'
M = 'research/qoi-next/perf14/manifests'

QNC = ['qn_base', 'qn_common', 'qn_pruned']
QNC_FULL = ['qn_base', 'qn_pruned']  # middle variant qn_common is measured in strat only
QOY_ALL = ['qoy_core', 'qoy_e2e']
QOY_E2E = ['qoy_e2e']
UP_RGB = ['qoi_c', 'lz4_fast']
UP_YUV = ['lz4_fast']
# Reference timing is public-API only: qn798/qn_copy799_orig/qn_merged expose no into API.
REF = ['qn_base', 'qn798', 'qn_copy799_orig', 'qn_merged', 'qn_pruned']
SUITES = {
    'rgb_strat': dict(manifest='rgb_strat.tsv', fmt='rgb', kind='strat', plugins=QNC + UP_RGB, modes=['public', 'prealloc'], ops=['encode', 'decode'], samples=7, target_ms=120, warmup_ms=120, seed=1411),
    'rgba_strat': dict(manifest='rgba_strat.tsv', fmt='rgba', kind='strat', plugins=QNC + UP_RGB, modes=['public', 'prealloc'], ops=['encode', 'decode'], samples=7, target_ms=120, warmup_ms=120, seed=1412),
    'i420_strat': dict(manifest='i420_strat.tsv', fmt='i420', kind='strat', plugins=QNC + QOY_ALL + UP_YUV, modes=['public', 'prealloc'], ops=['encode', 'decode'], samples=7, target_ms=120, warmup_ms=120, seed=1413),
    'yuva_strat': dict(manifest='yuva_strat.tsv', fmt='yuva', kind='strat', plugins=QNC + ['qn_nogap'] + QOY_ALL + UP_YUV, modes=['public', 'prealloc'], ops=['encode', 'decode'], samples=7, target_ms=120, warmup_ms=120, seed=1414),
    'ref_rgb_strat': dict(manifest='rgb_strat.tsv', fmt='rgb', kind='refstrat', plugins=REF, modes=['public'], ops=['encode', 'decode'], samples=7, target_ms=120, warmup_ms=120, seed=1431),
    'ref_rgba_strat': dict(manifest='rgba_strat.tsv', fmt='rgba', kind='refstrat', plugins=REF, modes=['public'], ops=['encode', 'decode'], samples=7, target_ms=120, warmup_ms=120, seed=1432),
    'ref_i420_strat': dict(manifest='i420_strat.tsv', fmt='i420', kind='refstrat', plugins=REF, modes=['public'], ops=['encode', 'decode'], samples=7, target_ms=120, warmup_ms=120, seed=1433),
    'ref_yuva_strat': dict(manifest='yuva_strat.tsv', fmt='yuva', kind='refstrat', plugins=REF, modes=['public'], ops=['encode', 'decode'], samples=7, target_ms=120, warmup_ms=120, seed=1434),
    'rgb_full': dict(manifest='rgb_full59.tsv', fmt='rgb', kind='full', plugins=QNC_FULL + UP_RGB, modes=['public', 'prealloc'], ops=['encode', 'decode'], samples=3, target_ms=1, warmup_ms=0, seed=1421),
    'rgba_full': dict(manifest='rgba_full148.tsv', fmt='rgba', kind='full', plugins=QNC_FULL + UP_RGB, modes=['public', 'prealloc'], ops=['encode', 'decode'], samples=5, target_ms=1, warmup_ms=0, seed=1422),
    'i420_full': dict(manifest='i420_full320.tsv', fmt='i420', kind='full', plugins=QNC_FULL + QOY_E2E + UP_YUV, modes=['public', 'prealloc'], ops=['encode', 'decode'], samples=3, target_ms=1, warmup_ms=0, seed=1423),
    'yuva_full': dict(manifest='yuva_full119.tsv', fmt='yuva', kind='full', plugins=QNC_FULL + ['qn_nogap'] + QOY_E2E + UP_YUV, modes=['public', 'prealloc'], ops=['encode', 'decode'], samples=5, target_ms=1, warmup_ms=0, seed=1424),
    'ref_rgb_full': dict(manifest='rgb_full59.tsv', fmt='rgb', kind='reffull', plugins=REF, modes=['public'], ops=['encode', 'decode'], samples=3, target_ms=1, warmup_ms=0, seed=1441),
    'ref_rgba_full': dict(manifest='rgba_full148.tsv', fmt='rgba', kind='reffull', plugins=REF, modes=['public'], ops=['encode', 'decode'], samples=5, target_ms=1, warmup_ms=0, seed=1442),
    'ref_i420_full': dict(manifest='i420_full320.tsv', fmt='i420', kind='reffull', plugins=REF, modes=['public'], ops=['encode', 'decode'], samples=3, target_ms=1, warmup_ms=0, seed=1443),
    'ref_yuva_full': dict(manifest='yuva_full119.tsv', fmt='yuva', kind='reffull', plugins=REF, modes=['public'], ops=['encode', 'decode'], samples=5, target_ms=1, warmup_ms=0, seed=1444),
}
STRAT = ['rgb_strat', 'rgba_strat', 'i420_strat', 'yuva_strat']
REFSTRAT = ['ref_rgb_strat', 'ref_rgba_strat', 'ref_i420_strat', 'ref_yuva_strat']
FULL = ['rgba_full', 'yuva_full', 'rgb_full', 'i420_full']
REF_FULL = ['ref_rgb_full', 'ref_rgba_full', 'ref_i420_full', 'ref_yuva_full']

def env_snapshot():
    def sh(cmd):
        try: return sp.check_output(['bash', '-lc', cmd], text=True, stderr=sp.DEVNULL).strip()
        except Exception: return ''
    lscpu = sh(r"lscpu | grep -E 'Architecture|Model name|CPU\(s\)|Thread|Core|Socket|L1d|L2|L3|Virtualization'")
    return {
        'captured': datetime.datetime.now().astimezone().isoformat(timespec='seconds'),
        'kernel': platform.release(), 'machine': platform.machine(),
        'gcc': sh('gcc --version | head -1'), 'g++': sh('g++ --version | head -1'),
        'python': platform.python_version(), 'liblz4_version': sh('pkg-config --modversion liblz4 2>/dev/null || true'),
        'loadavg': sh('cat /proc/loadavg'), 'memory': sh('free -b | head -2'),
        'perf_event_paranoid': sh('cat /proc/sys/kernel/perf_event_paranoid 2>/dev/null'),
        'lscpu': lscpu, 'online_cpus': sh('nproc'),
        'cpu6_freq_khz': sh('cat /sys/devices/system/cpu/cpu6/cpufreq/scaling_cur_freq 2>/dev/null'),
        'cflags': 'driver: g++ -O2 -std=c++14; plugins: gcc -O2 -std=c99; no -march=native, no SIMD flags',
        'pinning': 'sched_setaffinity logical CPU 6 (taskset -c 6 wrapper not required)',
    }

def write_env(env):
    (RES / 'environment.json').write_text(json.dumps(env, ensure_ascii=False, indent=1) + '\n', encoding='utf-8')
    lines = ['# perf14 environment', '']
    for k, v in env.items():
        lines.append(f'- {k}: {v}')
    (RES / 'environment.md').write_text('\n'.join(lines) + '\n', encoding='utf-8')

def load_json(path, default):
    if not path.exists(): return default
    return json.loads(path.read_text(encoding='utf-8'))

def capture_quiet(tag, phase):
    out = B / 'final' / f'quiet_{tag}_{phase}.txt'
    try:
        r = sp.run(['bash', str(P / 'check_quiet.sh')], cwd=str(ROOT), capture_output=True, text=True, timeout=60)
        text = r.stdout + (('\n[stderr]\n' + r.stderr) if r.stderr else '')
    except Exception as e:
        text = f'check_quiet failed: {e}\n'
    out.write_text(text, encoding='utf-8')
    (RES / f'quiet_{tag}_{phase}.txt').write_text(text, encoding='utf-8')

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--suites', default='strat', help='comma list, or strat/full/all')
    ap.add_argument('--cpu', type=int, default=6)
    ap.add_argument('--samples', type=int, default=0, help='override sample count (>0)')
    args = ap.parse_args()
    RAW.mkdir(parents=True, exist_ok=True); SIZES.mkdir(parents=True, exist_ok=True); (B / 'final').mkdir(parents=True, exist_ok=True)
    tag = args.suites.replace(',', '_')
    names = args.suites.split(',')
    chosen = []
    for n in names:
        if n == 'strat': chosen += STRAT + REFSTRAT
        elif n == 'refstrat': chosen += REFSTRAT
        elif n == 'full': chosen += FULL
        elif n == 'reffull': chosen += REF_FULL
        elif n == 'full_refs_alpha': chosen += FULL + ['ref_rgba_full', 'ref_yuva_full']
        elif n == 'fullall': chosen += FULL + REF_FULL
        elif n == 'all': chosen += STRAT + REFSTRAT + FULL + REF_FULL
        elif n in SUITES: chosen.append(n)
        else: raise SystemExit('unknown suite ' + n)
    seen = set(); chosen = [n for n in chosen if not (n in seen or seen.add(n))]
    env_path = RES / 'final_runs.json'
    state = load_json(env_path, {'schema': 'qoi-next-perf14-final-runs-v1', 'runs': {}})
    env = env_snapshot(); write_env(env)
    state['environment'] = env
    capture_quiet(tag, 'before')
    for name in chosen:
        cfg = SUITES[name]
        samples = args.samples if args.samples > 0 else cfg['samples']
        raw_out = RAW / (name + '.csv'); size_out = SIZES / (name + '.csv'); meta_out = B / 'final' / (name + '.tsv'); log = B / 'final' / (name + '.log')
        cmd = [DRIVER, '--manifest', f'{M}/{cfg["manifest"]}', '--format', cfg['fmt']]
        for l in cfg['plugins']: cmd += ['--plugin', f'{BREL}/plugins/{l}.so:{l}']
        cmd += ['--modes', ','.join(cfg['modes']), '--ops', ','.join(cfg['ops']),
                '--samples', str(samples), '--target-ms', str(cfg['target_ms']), '--warmup-ms', str(cfg['warmup_ms']),
                '--seed', str(cfg['seed']), '--cpu', str(args.cpu), '--hw-counters', '--no-verify',
                '--out', raw_out.relative_to(ROOT).as_posix(), '--sizes-out', size_out.relative_to(ROOT).as_posix(),
                '--meta-out', meta_out.relative_to(ROOT).as_posix()]
        print(f'[{name}] items_suite={cfg["manifest"]} plugins={cfg["plugins"]} samples={samples} target_ms={cfg["target_ms"]} warmup_ms={cfg["warmup_ms"]}', flush=True)
        start_wall = datetime.datetime.now().astimezone().isoformat(timespec='seconds')
        load_before = Path('/proc/loadavg').read_text().strip() if Path('/proc/loadavg').exists() else ''
        t0 = time.time()
        with open(log, 'w', encoding='utf-8') as lf:
            r = sp.run(cmd, cwd=ROOT, stdout=lf, stderr=lf)
        elapsed = time.time() - t0
        load_after = Path('/proc/loadavg').read_text().strip() if Path('/proc/loadavg').exists() else ''
        end_wall = datetime.datetime.now().astimezone().isoformat(timespec='seconds')
        print(f'  rc={r.returncode} elapsed={elapsed:.1f}s log={log.relative_to(ROOT)} load_before={load_before} load_after={load_after}', flush=True)
        if r.returncode != 0:
            print(log.read_text(errors='replace')[-2000:], flush=True)
            raise SystemExit(f'suite {name} failed')
        state['runs'][name] = {'suite': name, 'manifest': cfg['manifest'], 'format': cfg['fmt'], 'kind': cfg['kind'],
                               'plugins': cfg['plugins'], 'modes': cfg['modes'], 'ops': cfg['ops'],
                               'samples': samples, 'target_ms': cfg['target_ms'], 'warmup_ms': cfg['warmup_ms'],
                               'seed': cfg['seed'], 'cpu': args.cpu, 'hw_counters_requested': True,
                               'raw_csv': raw_out.relative_to(ROOT).as_posix(), 'sizes_csv': size_out.relative_to(ROOT).as_posix(),
                               'started': start_wall, 'finished': end_wall, 'elapsed_s': round(elapsed, 2),
                               'loadavg_before': load_before, 'loadavg_after': load_after,
                               'command': ' '.join(cmd), 'log': log.relative_to(ROOT).as_posix()}
        env_path.write_text(json.dumps(state, ensure_ascii=False, indent=1) + '\n', encoding='utf-8')
    capture_quiet(tag, 'after')
    write_env(env_snapshot())
    return 0

if __name__ == '__main__':
    sys.exit(main())
