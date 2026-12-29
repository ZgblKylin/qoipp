#!/usr/bin/env python3
"""gate15 final timing runner. REFUSES to run without lead GO and quiet window.

Usage: python3 run_gate.py --go --ga-message-file <file> --window all --tag gate_all
"""
import argparse, csv, datetime, hashlib, json, os, platform, subprocess as sp, sys, time
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
G = ROOT / 'research/qoi-next/gate15'
B = ROOT / 'bin/qoi-next-research/build-gate15'
P14 = ROOT / 'research/qoi-next/perf14'
RES = G / 'results'
OLD_RAW = ROOT / 'bin/qoi-next-research/review-rate14'  # not used; kept for path sanity only

def sha_file(p):
    h = hashlib.sha256()
    with open(p, 'rb') as f:
        for b in iter(lambda: f.read(1 << 20), b''):
            h.update(b)
    return h.hexdigest()

def env_snapshot():
    def sh(cmd):
        try: return sp.check_output(['bash', '-lc', cmd], text=True, stderr=sp.DEVNULL).strip()
        except Exception: return ''
    return {
        'captured': datetime.datetime.now().astimezone().isoformat(timespec='seconds'),
        'kernel': platform.release(), 'machine': platform.machine(),
        'gcc': sh('gcc --version | head -1'), 'g++': sh('g++ --version | head -1'),
        'python': platform.python_version(), 'liblz4': sh('pkg-config --modversion liblz4 2>/dev/null || true'),
        'loadavg': sh('cat /proc/loadavg'), 'online_cpus': sh('nproc'),
        'capture': 'CLOCK_MONOTONIC_RAW; driver pinned to CPU6; single thread; public API; target_ms/warmup_ms per suite',
        'cflags': 'driver g++ -O2 -std=c++14; plugins gcc -O2 -std=c99; no -march=native, no SIMD',
        'frequency_locking': 'not available (WSL); recorded only',
    }

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--go', action='store_true')
    ap.add_argument('--ga-message-file', default='')
    ap.add_argument('--window', default='all', choices=['w1', 'w2', 'all'])
    ap.add_argument('--tag', default='')
    ap.add_argument('--phase', type=int, default=0, help='0 = initial n=3; 1+ = follow-up +5 rerun with fresh seeds')
    ap.add_argument('--samples', type=int, default=0)
    ap.add_argument('--cpu', type=int, default=6)
    args = ap.parse_args()
    if not args.go or not args.ga_message_file:
        raise SystemExit('REFUSED: gate15 final timing requires --go and --ga-message-file (lead GO after quiet confirmation). No timing run.')
    ga_path = Path(args.ga_message_file)
    if not ga_path.exists() or not ga_path.read_text(encoding='utf-8').strip():
        raise SystemExit('REFUSED: GA message file missing/empty')
    info = json.load(open(RES / 'build_info.json', encoding='utf-8'))
    if not info['engineering'].get('available'):
        raise SystemExit('REFUSED: build has no engineering candidate')
    # Ensure the binaries were built from the currently frozen headers (final SHA lock).
    for role in ('reference', 'engineering'):
        c = info[role]
        cur = sha_file(ROOT / c['dir'] / 'qoi_next.h')
        if cur != c['sha256']:
            raise SystemExit(f'REFUSED: {role} header changed after build ({cur} != {c["sha256"]}); rebuild and re-verify')
    # Preregistration freeze required before first timed run.
    fm = RES / 'frozen_manifest.json'
    if not fm.exists():
        raise SystemExit('REFUSED: results/frozen_manifest.json missing; freeze PREREGISTRATION.md/json first')
    fr = json.load(open(fm, encoding='utf-8'))
    for fn, key in [('PREREGISTRATION.json', 'preregistration_json_sha256'), ('PREREGISTRATION.md', 'preregistration_md_sha256')]:
        if sha_file(G / fn) != fr.get(key):
            raise SystemExit(f'REFUSED: {fn} changed after freeze; preregistration must be immutable')
    sj = json.load(open(G / 'manifests/suites.json', encoding='utf-8'))
    suites = sj['suites']
    if args.window == 'all': names = list(sj['suite_order'])
    else: names = list(sj['windows'][args.window])
    tag = args.tag or args.window
    (RES / 'raw_samples').mkdir(parents=True, exist_ok=True)
    (RES / 'stream_sizes').mkdir(parents=True, exist_ok=True)
    (B / 'final').mkdir(parents=True, exist_ok=True)
    # Copy GA evidence
    (RES / ('ga_message_' + tag + '.txt')).write_text(ga_path.read_text(encoding='utf-8'), encoding='utf-8')
    env = env_snapshot(); (RES / ('environment_' + tag + '.json')).write_text(json.dumps(env, ensure_ascii=False, indent=1) + '\n', encoding='utf-8')
    qf = RES / ('quiet_' + tag + '.txt')
    q = sp.run(['bash', str(G / 'check_quiet.sh')], cwd=str(ROOT), capture_output=True, text=True, timeout=120)
    qf.write_text('BEFORE\n' + q.stdout + q.stderr + '\n', encoding='utf-8')
    runs_path = RES / 'final_runs.json'
    state = json.load(open(runs_path, encoding='utf-8')) if runs_path.exists() else {'schema': 'qoi-next-gate15-final-runs-v1', 'runs': []}
    ref_label = info['reference']['label']; eng_label = info['engineering']['label']
    for name in names:
        cfg = suites[name]
        samples = args.samples if args.samples > 0 else cfg['samples']
        seed = int(cfg['seed']) + args.phase * 1000
        phase_tag = f'p{args.phase}'
        raw_out = RES / 'raw_samples' / f'{name}__{phase_tag}.csv'
        size_out = RES / 'stream_sizes' / f'{name}__{phase_tag}.csv'
        meta_out = B / 'final' / f'{name}__{phase_tag}.meta.tsv'
        log = B / 'final' / f'{name}__{phase_tag}.log'
        plugins = [ref_label, eng_label, cfg['upstream']]
        if cfg.get('include_lz4'): plugins.append('lz4_fast')
        cmd = [str(B / 'perf_driver'), '--manifest', cfg['manifest'], '--format', cfg['format']]
        for p in plugins: cmd += ['--plugin', f'{B}/plugins/{p}.so:{p}']
        cmd += ['--modes', 'public', '--ops', 'encode,decode', '--samples', str(samples),
                '--target-ms', str(cfg['target_ms']), '--warmup-ms', str(cfg['warmup_ms']),
                '--seed', str(seed), '--cpu', str(args.cpu), '--hw-counters', '--no-verify',
                '--out', str(raw_out), '--sizes-out', str(size_out), '--meta-out', str(meta_out)]
        print(f'[{name}] items={cfg["items"]} raw={cfg["raw_bytes"]} plugins={plugins} samples={samples} target_ms={cfg["target_ms"]} warmup_ms={cfg["warmup_ms"]} seed={seed}', flush=True)
        t0 = time.time()
        load_before = Path('/proc/loadavg').read_text().strip()
        with open(log, 'w', encoding='utf-8') as lf:
            r = sp.run(cmd, cwd=str(ROOT), stdout=lf, stderr=lf)
        elapsed = time.time() - t0
        load_after = Path('/proc/loadavg').read_text().strip()
        print(f'  rc={r.returncode} elapsed={elapsed:.1f}s load_before={load_before} load_after={load_after}', flush=True)
        if r.returncode != 0:
            print(log.read_text(errors='replace')[-3000:]); raise SystemExit('suite failed ' + name)
        srows = list(csv.DictReader(open(raw_out, encoding='utf-8')))
        if len(srows) != samples * len(plugins) * 2:
            raise SystemExit(f'unexpected sample rows {name}: {len(srows)}')
        if any(x['cpu'] != str(args.cpu) for x in srows):
            raise SystemExit('cpu affinity mismatch ' + name)
        state['runs'].append({'suite': name, 'window': args.window, 'tag': tag, 'phase': args.phase, 'layout': cfg['layout'], 'kind': cfg['kind'], 'category': cfg['category'], 'manifest': cfg['manifest'], 'plugins': plugins, 'samples': samples, 'target_ms': cfg['target_ms'], 'warmup_ms': cfg['warmup_ms'], 'seed': seed, 'cpu': args.cpu, 'raw_csv': str(raw_out.relative_to(ROOT)).replace('\\', '/'), 'sizes_csv': str(size_out.relative_to(ROOT)).replace('\\', '/'), 'started': datetime.datetime.now().astimezone().isoformat(timespec='seconds'), 'elapsed_s': round(elapsed, 2), 'loadavg_before': load_before, 'loadavg_after': load_after, 'reference_sha256': info['reference']['sha256'], 'engineering_sha256': info['engineering']['sha256'], 'command': ' '.join(cmd), 'log': str(log.relative_to(ROOT)).replace('\\', '/')})
        runs_path.write_text(json.dumps(state, ensure_ascii=False, indent=1) + '\n', encoding='utf-8')
    q2 = sp.run(['bash', str(G / 'check_quiet.sh')], cwd=str(ROOT), capture_output=True, text=True, timeout=120)
    with open(qf, 'a', encoding='utf-8') as f: f.write('\nAFTER\n' + q2.stdout + q2.stderr + '\n')
    print('window done:', tag, 'suites', len(names))
    return 0

if __name__ == '__main__':
    sys.exit(main())
