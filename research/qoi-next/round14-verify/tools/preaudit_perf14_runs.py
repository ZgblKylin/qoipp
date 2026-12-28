#!/usr/bin/env python3
# Light pre-audit of completed perf14 timing suites from raw samples (no timing re-run).
import csv, json, math, os, statistics as st
from pathlib import Path
ROOT = Path('E:/Git/qoipp/.agents/worktrees/feat-qoi-next') if os.name == 'nt' else Path('/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next')
RES = ROOT / 'research/qoi-next/perf14/results'
runs = json.loads((RES / 'final_runs.json').read_text(encoding='utf-8')).get('runs', {})
def rows(p):
    with open(p, encoding='utf-8-sig', newline='') as f: return list(csv.DictReader(f))
def pct(vals, p):
    a = sorted(vals)
    if len(a) == 1: return a[0]
    x = (len(a) - 1) * p; lo = int(math.floor(x)); hi = int(math.ceil(x))
    return a[lo] if lo == hi else a[lo] + (a[hi] - a[lo]) * (x - lo)
FMT_MAP = {'rgb': 'rgb24', 'rgba': 'rgba32', 'i420': 'i420', 'yuva': 'yuva420p'}
out = {'runs': {}, 'issues': []}
for suite, cfg in runs.items():
    rp = ROOT / cfg['raw_csv']
    if not rp.exists(): out['issues'].append((suite, 'raw csv missing')); continue
    rr = rows(rp); data = {}; order_by_round = {}
    jobs = len(cfg['plugins']) * len(cfg['modes']) * len(cfg['ops'])
    if len(rr) != jobs * int(cfg['samples']): out['issues'].append((suite, 'row count', len(rr), jobs * int(cfg['samples'])))
    bad = 0; hwok = 0
    for r in rr:
        key = (r['label'], r['mode'], r['op']); data.setdefault(key, {})[int(r['round'])] = r
        order_by_round.setdefault(int(r['round']), []).append(int(r['order']))
        try:
            total = int(r['total_bytes']); elapsed = int(r['elapsed_ns']); mb = float(r['mbps'])
            if not (int(r['passes']) > 0 and elapsed > 0 and total == int(r['passes']) * int(r['raw_bytes_per_pass']) and abs(mb - total * 1000.0 / elapsed) <= 1e-6 * max(1.0, abs(mb)) and r['format'] == FMT_MAP[cfg['format']] and r['seed'] == str(cfg['seed']) and r['cpu'] == str(cfg.get('cpu', 6))): bad += 1
        except Exception: bad += 1
        hwok += int(r.get('hw_ok', '0'))
    if bad: out['issues'].append((suite, 'bad rows', bad))
    if not all(sorted(v) == list(range(jobs)) for v in order_by_round.values()): out['issues'].append((suite, 'order permutation'))
    if not all(set(v) == set(range(int(cfg['samples']))) for v in data.values()) or len(data) != jobs: out['issues'].append((suite, 'round/job completeness'))
    labels = {}
    for (label, mode, op), rounds in sorted(data.items()):
        rs = [rounds[k] for k in sorted(rounds)]; mb = [float(r['mbps']) for r in rs]
        labels[label + '|' + mode + '|' + op] = {'n': len(mb), 'median_mbps': round(st.median(mb), 2), 'min': round(min(mb), 2), 'max': round(max(mb), 2), 'cv_pct': round(100 * st.stdev(mb) / st.mean(mb), 2) if len(mb) > 1 else 0.0, 'hw_ok': sum(int(r.get('hw_ok', '0')) for r in rs), 'median_passes': st.median([int(r['passes']) for r in rs])}
    out['runs'][suite] = {'rows': len(rr), 'jobs': jobs, 'samples': int(cfg['samples']), 'hw_ok_total': hwok, 'labels': labels}
    print(suite, 'rows', len(rr), 'hw_ok', hwok, '/', len(rr), 'issues', [x for x in out['issues'] if x[0] == suite])
    for k in sorted(labels): print('  ', k, labels[k]['median_mbps'], 'MB/s', 'cv', labels[k]['cv_pct'], 'hw', labels[k]['hw_ok'], 'n', labels[k]['n'])
(ROOT / 'research/qoi-next/round14-verify/results/perf14_windowA_preaudit.json').write_text(json.dumps(out, indent=2) + '\n', encoding='utf-8')
print('ISSUES', out['issues'])
