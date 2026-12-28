#!/usr/bin/env python3
"""Run perf13 pilot or final measurements with a single fixed configuration table."""
import argparse, datetime, json, os, subprocess, sys, time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
B = ROOT / 'bin/qoi-next-research/build-perf13'
P = ROOT / 'research/qoi-next/perf13'
M = P / 'manifests'
DRIVER = B / 'bin' / 'perf_driver'
PLG = B / 'plugins'

PLUGIN_FILES = {
    'qn798': 'qn798.so', 'qn873': 'qn873.so', 'qn10ref': 'qn10ref.so',
    'copy799': 'qn_copy799.so', 'earlycmp': 'qn_earlycmp_probe.so',
    'v11_formal': 'qn_rgba_v11_formal.so', 'v11_noref': 'qn_rgba_v11_noref.so',
    'v11_noindex2': 'qn_rgba_v11_noindex2.so', 'v11_notab2': 'qn_rgba_v11_notab2.so',
    'v10_rgba10': 'qn_rgba_v10_rgba10.so', 'v10_noref': 'qn_rgba_v10_noref.so',
    'v0d_noest': 'qn_yuva_0d_noest.so', 'v0d_est': 'qn_yuva_0d_est.so', 'v15_formal': 'qn_yuva_15_formal.so',
    'qoi_c': 'qoi_c.so', 'qoy_c': 'qoy_c.so', 'lz4_fast': 'lz4_fast.so',
    'stream_staged': 'stream_staged.so', 'stream_replay': 'stream_replay.so', 'stream_rowsink': 'stream_rowsink.so',
    'stream_chunk64': 'stream_chunk64.so', 'stream_chunk4096': 'stream_chunk4096.so', 'stream_chunk65536': 'stream_chunk65536.so',
    'stream13': 'stream_staged.so',
}

RUNS = []
def add(rid, experiment, workload, fmt, manifest, plugins, ops, baseline, time_labels=None, cross_decoder=None, notes='', samples=None, target_ms=None, warmup_ms=None):
    RUNS.append(dict(id=rid, experiment=experiment, workload=workload, format=fmt, manifest=manifest,
                     plugins=plugins, ops=ops, baseline=baseline, time_labels=time_labels,
                     cross_decoder=cross_decoder, notes=notes,
                     run_samples=samples, run_target_ms=target_ms, run_warmup_ms=warmup_ms))

# Q1: 873 vs 798; qn798 is also the cross decoder for qn873 streams.
for fmt, man in (('rgb24','rgb_main.tsv'), ('rgba32','rgba_main.tsv'), ('i420','i420_main.tsv'), ('yuva420p','yuva_main.tsv')):
    add(f'q1_{fmt}', 'q1_873_vs_798', 'main', fmt, man, ['qn798','qn873'], ['encode','decode'], 'qn798', cross_decoder='qn798')
# Q2: RGBA 0x24/0x04 REF17/INDEX2 ablation; encode only.
add('q2_rgba_ablation', 'q2_rgba_index2_ref17', 'main', 'rgba32', 'rgba_main.tsv',
    ['v11_formal','v11_noref','v11_noindex2','v11_notab2','v10_rgba10','v10_noref'], ['encode'], 'v11_formal',
    notes='Full-144 output SHA audit is separate in results/q2_rgba_ablation_outputs.csv.')
# Q3: YUVA gap8 0x0D vs 0x15 and estimate-only; encode only.
add('q3_yuva_gap8', 'q3_gap8_estimate_emit', 'main', 'yuva420p', 'yuva_main.tsv',
    ['v0d_noest','v0d_est','v15_formal'], ['encode'], 'v0d_noest',
    notes='v0d_est computes gap8 estimates into an observable sink but emits no gap8; full-119 output audit separate.')
# Q4: stream13 staged vs replay encoder (planar only; RGB/RGBA has one row-streaming mode).
for fmt, man in (('i420','i420_main.tsv'), ('yuva420p','yuva_main.tsv')):
    add(f'q4_enc_{fmt}', 'q4_stream_encode', 'main', fmt, man, ['qn798','stream_staged','stream_replay'],
        ['encode'], 'stream_staged', time_labels='stream_staged,stream_replay', cross_decoder='qn798')
# Q4: stream13 WholeRaw vs RowSink decoder across four layouts.
for fmt, man in (('rgb24','rgb_main.tsv'), ('rgba32','rgba_main.tsv'), ('i420','i420_main.tsv'), ('yuva420p','yuva_main.tsv')):
    add(f'q4_dec_{fmt}', 'q4_stream_decode', 'main', fmt, man, ['qn798','stream_staged','stream_rowsink'],
        ['decode'], 'stream_staged', time_labels='stream_staged,stream_rowsink', cross_decoder='qn798')
# Q5: 798 vs early-memcmp probe vs copy799, encode only on the same RGBA main set.
add('q5_copy799', 'q5_copy799', 'main', 'rgba32', 'rgba_main.tsv', ['qn798','earlycmp','copy799'],
    ['encode'], 'qn798', cross_decoder='qn798', notes='Full-144 output/SHA audit separate; copy799 saves 132,268 B on 144 items.')
# Q4 optional: chunked feed overhead vs whole feed on YUVA (planar) and RGB (packed) decoder.
for fmt, man in (('rgb24','rgb_main.tsv'), ('yuva420p','yuva_main.tsv')):
    add(f'q4_chunk_{fmt}', 'q4_stream_chunk', 'main', fmt, man,
        ['qn798','stream_staged','stream_chunk64','stream_chunk4096','stream_chunk65536'], ['decode'], 'stream_staged',
        time_labels='stream_staged,stream_chunk64,stream_chunk4096,stream_chunk65536', cross_decoder='qn798',
        samples=10, target_ms=300, warmup_ms=300,
        notes='Whole-stream feed vs 64/4096/65536-byte feed; decode only; RowSink not used here.')
# Q6: same-raw scalar comparison with upstream QOI/QOY/LZ4 and stream13.
add('q6_rgb24', 'q6_scalar_vs_upstream', 'main', 'rgb24', 'rgb_main.tsv', ['qn798','qoi_c','lz4_fast','stream13'], ['encode','decode'], 'qn798')
add('q6_rgba32', 'q6_scalar_vs_upstream', 'main', 'rgba32', 'rgba_main.tsv', ['qn798','qoi_c','lz4_fast','stream13'], ['encode','decode'], 'qn798')
add('q6_i420', 'q6_scalar_vs_upstream', 'main', 'i420', 'i420_main.tsv', ['qn798','qoy_c','lz4_fast','stream13'], ['encode','decode'], 'qn798')
add('q6_yuva420p', 'q6_scalar_vs_upstream', 'main', 'yuva420p', 'yuva_main.tsv', ['qn798','qoy_c','lz4_fast','stream13'], ['encode','decode'], 'qn798')
# Frame probes: single-frame us/frame for representative resolutions (same plugin sets).
frames = [
    ('frame_rgb_photo', 'rgb24', 'frame_rgb_photo_1920x1200.tsv', ['qn798','qoi_c','lz4_fast','stream13']),
    ('frame_rgb_ui', 'rgb24', 'frame_rgb_ui_1280x800.tsv', ['qn798','qoi_c','lz4_fast','stream13']),
    ('frame_rgba_sysui', 'rgba32', 'frame_rgba_sysui_1080x1080.tsv', ['qn798','qoi_c','lz4_fast','stream13']),
    ('frame_i420_auto4k', 'i420', 'frame_i420_auto4k_3840x2160.tsv', ['qn798','qoy_c','lz4_fast','stream13']),
    ('frame_yuva_sysui', 'yuva420p', 'frame_yuva_sysui_2480x1200.tsv', ['qn798','qoy_c','lz4_fast','stream13']),
]
for rid, fmt, man, plugins in frames:
    add(rid, 'q6_frame_probe', 'frame', fmt, man, plugins, ['encode','decode'], 'qn798',
        samples=9, target_ms=300, warmup_ms=300,
        notes='Single-frame probe; us/frame = median elapsed per completed pass.')

def env_text():
    def rd(p):
        try: return Path(p).read_text(encoding='utf-8', errors='replace').strip()
        except Exception: return ''
    return {'utc': datetime.datetime.now(datetime.timezone.utc).isoformat(), 'loadavg': rd('/proc/loadavg'),
            'cpu_mhz_first': next((ln.strip() for ln in rd('/proc/cpuinfo').splitlines() if ln.startswith('cpu MHz')), ''),
            'online': rd('/sys/devices/system/cpu/online')}

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--mode', choices=['pilot','final'], required=True)
    ap.add_argument('--cpu', type=int, required=True)
    ap.add_argument('--only', default='')
    ap.add_argument('--samples', type=int, default=0)
    ap.add_argument('--target-ms', type=int, default=0)
    ap.add_argument('--warmup-ms', type=int, default=0)
    args = ap.parse_args()
    pilot = args.mode == 'pilot'
    default_samples = 3 if pilot else 12
    default_target = 120 if pilot else 400
    default_warmup = 120 if pilot else 400
    out_root = B / ('pilot' if pilot else 'results')
    raw_dir = out_root / 'raw_samples'
    verify_dir = B / ('pilot/verification' if pilot else 'verification/final')
    log_dir = B / ('pilot/logs' if pilot else 'logs/final')
    for d in (raw_dir, verify_dir, log_dir): d.mkdir(parents=True, exist_ok=True)
    for f in (DRIVER,):
        if not f.is_file(): raise SystemExit(f'missing {f}')
    only = [x for x in args.only.split(',') if x]
    selected = []
    for run in RUNS:
        if only and not any(run['id'] == o or run['id'].startswith(o) or run['experiment'] == o for o in only): continue
        selected.append(run)
    if not selected: raise SystemExit('no runs selected')
    runs_meta = []
    start_env = env_text()
    t_all = time.time()
    for idx, run in enumerate(selected):
        rid = run['id']
        for lab in run['plugins']:
            if not (PLG / PLUGIN_FILES[lab]).is_file(): raise SystemExit(f'missing plugin {lab}: {PLUGIN_FILES[lab]}')
        samples = args.samples or run.get('run_samples') or default_samples
        target = args.target_ms or run.get('run_target_ms') or default_target
        warmup = args.warmup_ms or run.get('run_warmup_ms') or default_warmup
        seed = (11000 if pilot else 1300) + idx
        raw_csv = raw_dir / f'{rid}.csv'
        verify_csv = verify_dir / f'{rid}_verify.csv'
        meta_tsv = verify_dir / f'{rid}_meta.tsv'
        log_path = log_dir / f'{rid}.log'
        cmd = ['taskset', '-c', str(args.cpu), str(DRIVER.relative_to(ROOT)),
               '--manifest', str((M / run['manifest']).relative_to(ROOT)), '--format', run['format']]
        plugin_meta = {}
        for lab in run['plugins']:
            so = PLG / PLUGIN_FILES[lab]
            plugin_meta[lab] = str(so.relative_to(ROOT))
            cmd += ['--plugin', f'{so.relative_to(ROOT)}:{lab}']
        cmd += ['--ops', ','.join(run['ops']), '--samples', str(samples), '--target-ms', str(target),
                '--warmup-ms', str(warmup), '--seed', str(seed), '--cpu', str(args.cpu),
                '--out', str(raw_csv.relative_to(ROOT)), '--verify-out', str(verify_csv.relative_to(ROOT)),
                '--meta-out', str(meta_tsv.relative_to(ROOT))]
        if run.get('time_labels'): cmd += ['--time-labels', run['time_labels']]
        if run.get('cross_decoder'): cmd += ['--cross-decoder', run['cross_decoder']]
        e0 = env_text()
        with open(log_path, 'w', encoding='utf-8') as log:
            log.write('COMMAND: ' + ' '.join(cmd) + '\n')
            log.write('START_ENV: ' + json.dumps(e0, ensure_ascii=False) + '\n')
            log.flush()
            p = subprocess.run(cmd, cwd=str(ROOT), stdout=log, stderr=subprocess.STDOUT)
            log.write(f'EXIT: {p.returncode}\nEND_ENV: ' + json.dumps(env_text(), ensure_ascii=False) + '\n')
        if p.returncode != 0:
            print(f'RUN FAILED {rid} rc={p.returncode}, see {log_path}', flush=True)
            print(Path(log_path).read_text(encoding='utf-8', errors='replace')[-3000:], flush=True)
            return 1
        meta = {k: run[k] for k in ('id','experiment','workload','format','manifest','plugins','ops','baseline','time_labels','cross_decoder','notes')}
        meta.update({'samples': samples, 'target_ms': target, 'warmup_ms': warmup, 'seed': seed, 'cpu': args.cpu,
                     'raw_csv': str(raw_csv.relative_to(ROOT)), 'verify_csv': str(verify_csv.relative_to(ROOT)),
                     'meta_tsv': str(meta_tsv.relative_to(ROOT)), 'log': str(log_path.relative_to(ROOT)),
                     'command': cmd, 'plugin_files': plugin_meta, 'env_start': e0, 'env_end': env_text()})
        runs_meta.append(meta)
        print(f"DONE {rid} samples={samples} target_ms={target} elapsed={time.time()-t_all:.1f}s", flush=True)
    runs_json = (P / 'results' / 'final_runs.json') if not pilot else (out_root / 'pilot_runs.json')
    with open(runs_json, 'w', encoding='utf-8') as f:
        json.dump(runs_meta, f, ensure_ascii=False, indent=2)
    env_summary = {'mode': args.mode, 'cpu': args.cpu, 'started': start_env, 'finished': env_text(),
                   'elapsed_s': time.time() - t_all, 'driver': str(DRIVER.relative_to(ROOT)), 'runs': len(runs_meta),
                   'runs_json': str(runs_json.relative_to(ROOT))}
    with open(out_root / 'run_environment.json', 'w', encoding='utf-8') as f:
        json.dump(env_summary, f, ensure_ascii=False, indent=2)
    print(f'WROTE {runs_json}; elapsed={time.time()-t_all:.1f}s', flush=True)
    return 0

if __name__ == '__main__':
    sys.exit(main())
