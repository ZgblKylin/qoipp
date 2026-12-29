import csv, hashlib, json, re, statistics as st
from collections import Counter, defaultdict
from pathlib import Path
R = Path('/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next')
G = R/'research/qoi-next/gate15'; RES = G/'results'
OUT = R/'research/qoi-next/round15-verify/results'
problems = []; notes = []
sj = json.loads((G/'manifests/suites.json').read_text())
suites = sj['suites']
labels_by_suite = {}
for name in sj['suite_order']:
    cfg = suites[name]
    f = RES/'raw_samples'/(name+'__p0.csv')
    rows = list(csv.DictReader(open(f)))
    labs = sorted(set(r['label'] for r in rows))
    exp = sorted(['ref15','eng15',cfg['upstream']] + (['lz4_fast'] if cfg['include_lz4'] else []))
    if labs != exp: problems.append(('labels', name, labs, exp))
    labels_by_suite[name] = labs
    for r in rows:
        if int(r['seed']) != cfg['seed']: problems.append(('seed', name, r['seed'], cfg['seed']))
        if int(r['target_ms']) != cfg['target_ms'] or int(r['warmup_ms']) != cfg['warmup_ms']: problems.append(('tw', name))
        if len(set(r['round'] for r in rows)) != 3: problems.append(('rounds', name))
        if r['mode'] != 'public': problems.append(('mode', name))
print('label/target/seed checks done; problems', len(problems))
# CI straddle & pass-side checks
aud = json.loads((OUT/'gate15_audit.json').read_text())
cells = aud['cells_detail']
straddle = [c for c in cells if c['ci_low'] < (1.0 if c['kind']=='overall' else 0.95) <= c['ci_high'] and c['ratio_median'] < (1.0 if c['kind']=='overall' else 0.95)]
print('cells whose CI straddles threshold while point estimate fails:', len(straddle))
for c in straddle: print('  ', c['candidate'], c['suite'], c['op'], 'R=%.4f CI=[%.4f,%.4f]'%(c['ratio_median'],c['ci_low'],c['ci_high']))
passpts = [c for c in cells if c['ratio_median'] >= (1.0 if c['kind']=='overall' else 0.95)]
print('point-estimate pass cells', len(passpts), 'all status PASS?', all(c['status']=='PASS' for c in passpts))
print('RERUN_REQUIRED cells', [c for c in cells if c['status']=='RERUN_REQUIRED'])
# sizes ref==eng across all suites
sdiff = []
for name in sj['suite_order']:
    f = RES/'stream_sizes'/(name+'__p0.csv')
    rows = list(csv.DictReader(open(f)))
    by = defaultdict(dict)
    for r in rows: by[r['label']][r['item']] = int(r['stream_bytes'])
    for it in set(by['ref15']) & set(by['eng15']):
        if by['ref15'][it] != by['eng15'][it]: sdiff.append((name, it, by['ref15'][it], by['eng15'][it]))
print('ref!=eng stream sizes across all suites:', len(sdiff), sdiff[:5])
# loadavg range
runs = json.loads((RES/'final_runs.json').read_text())['runs']
las = []
for r in runs:
    for k in ('loadavg_before','loadavg_after'):
        las.append(float(r[k].split()[0])); las.append(float(r[k].split()[1]))
print('loadavg 1/5-min min/max over suite boundaries: %.2f / %.2f' % (min(las), max(las)))
# alpha_stats
ar = list(csv.DictReader(open(RES/'alpha_stats.csv')))
print('alpha rows', len(ar), 'all ok', all(x['status']=='ok' for x in ar), 'layouts', Counter(x['layout'] for x in ar))
print('alpha_zero', sum(int(x['alpha_zero']) for x in ar), 'hiddenY', sum(int(x['hidden_nonzero_rgb_or_y']) for x in ar), 'hiddenC', sum(int(x['hidden_nonzero_chroma']) for x in ar))
# frozen manifest count & report claims
fm = json.loads((RES/'frozen_manifest.json').read_text())
print('frozen_manifest files', len(fm['files']))
# 16 fail sum
sf = list(csv.DictReader(open(RES/'size_failures.csv')))
ref_f = [r for r in sf if r['candidate']=='ref15']
print('size failures ref rows', len(ref_f), 'sum delta', sum(int(r['delta']) for r in ref_f), 'eng rows', len([r for r in sf if r['candidate']=='eng15']))
# report contains hashes
rep = (G/'REPORT.md').read_text(encoding='utf-8')
print('report says 46 files:', '46 个文件' in rep, '| says PASS units 9:', '9 个' in rep)
