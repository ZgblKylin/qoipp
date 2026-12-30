import csv, json, random, statistics as st, hashlib, sys, math
from pathlib import Path
from collections import Counter

ROOT = Path('.')
G = ROOT / 'research/qoi-next/gate22'
RES = G / 'results'
RAW = G / 'raw_samples'
B = ROOT / 'bin/qoi-next-research/build-gate22'
BOOT_SEED = 20261230
BOOT_B = 10000

SPECS = {
 'rgb_strat': {'kind': 'strat', 'candidate': 'qpu21', 'labels': ['qoi_c','qoi_plus19','qpu21'],
   'comparisons': [('qoi_c','encode','>',1.05),('qoi_c','decode','>',1.05),('qoi_plus19','encode','>=',0.97),('qoi_plus19','decode','>=',0.97)], 'record': []},
 'rgb_full59': {'kind': 'full', 'candidate': 'qpu21', 'labels': ['qoi_c','qoi_plus19','qpu21'],
   'comparisons': [('qoi_c','encode','>',1.05),('qoi_c','decode','>',1.05),('qoi_plus19','encode','>=',0.97),('qoi_plus19','decode','>=',0.97)], 'record': []},
 'rgba_strat': {'kind': 'strat', 'candidate': 'qpu21', 'labels': ['qoi_c','qoi_plus19','qpu21'],
   'comparisons': [('qoi_c','encode','>',1.70),('qoi_c','decode','>',1.45),('qoi_plus19','encode','>=',0.97),('qoi_plus19','decode','>=',0.97)], 'record': []},
 'rgba_full148': {'kind': 'full', 'candidate': 'qpu21', 'labels': ['qoi_c','qoi_plus19','qpu21'],
   'comparisons': [('qoi_c','encode','>',1.70),('qoi_c','decode','>',1.45),('qoi_plus19','encode','>=',0.97),('qoi_plus19','decode','>=',0.97)], 'record': []},
 'i420_strat': {'kind': 'strat', 'candidate': 'ref21yuv', 'labels': ['ref21yuv','exp19yuv','qoy_e2e','lz4_fast'],
   'comparisons': [('qoy_e2e','encode','>=',1.05),('qoy_e2e','decode','>=',1.35),('exp19yuv','encode','>=',0.98),('exp19yuv','decode','>=',0.98)], 'record': ['lz4_fast']},
 'i420_full320': {'kind': 'full', 'candidate': 'ref21yuv', 'labels': ['ref21yuv','exp19yuv','qoy_e2e','lz4_fast'],
   'comparisons': [('qoy_e2e','encode','>=',1.05),('qoy_e2e','decode','>=',1.35),('exp19yuv','encode','>=',0.98),('exp19yuv','decode','>=',0.98)], 'record': ['lz4_fast']},
 'yuva_strat': {'kind': 'strat', 'candidate': 'ref21yuv', 'labels': ['ref21yuv','exp19yuv','qoy_e2e','lz4_fast'],
   'comparisons': [('qoy_e2e','encode','>=',1.10),('qoy_e2e','decode','>=',1.75),('exp19yuv','encode','>=',0.98),('exp19yuv','decode','>=',0.98)], 'record': ['lz4_fast']},
 'yuva_full119': {'kind': 'full', 'candidate': 'ref21yuv', 'labels': ['ref21yuv','exp19yuv','qoy_e2e','lz4_fast'],
   'comparisons': [('qoy_e2e','encode','>=',1.10),('qoy_e2e','decode','>=',1.75),('exp19yuv','encode','>=',0.98),('exp19yuv','decode','>=',0.98)], 'record': ['lz4_fast']},
}
PAIR422 = [('i422','i420','encode','>=',0.85),('i422','i420','decode','>=',0.85),('yuva422p','yuva420p','encode','>=',0.85),('yuva422p','yuva420p','decode','>=',0.85)]
STRAT_RERUN = {'rgba_strat','i420_strat','yuva_strat'}
problems = []
def chk(name, cond, detail=''):
    if not cond: problems.append((name, detail))
    if not cond: print('FAIL', name, '::', detail)

def load(path):
    with path.open(encoding='utf-8', newline='') as f:
        return list(csv.DictReader(f))

def boot(vals):
    rng = random.Random(BOOT_SEED)
    n = len(vals)
    meds = []
    for _ in range(BOOT_B):
        meds.append(st.median([vals[rng.randrange(n)] for _ in range(n)]))
    meds.sort()
    return meds[249], meds[9749]

def passval(v, op, thr):
    return v > thr if op == '>' else v >= thr

def median(xs): return st.median(xs)

# ---------- perf suites ----------
pair_results = []
summary_rows = {}
mbps_err = 0.0
all_hw = True
all_cpu = True
max_relrange = 0.0
for suite, spec in SPECS.items():
    files = [('initial', RAW / (suite + '.csv'))]
    rp = RAW / (suite + '__rerun.csv')
    if rp.exists(): files.append(('rerun', rp))
    index = {}
    sample_meta = {}
    for src, p in files:
        rows = load(p)
        for r in rows:
            rnd = int(r['round'])
            if src == 'rerun' and suite in STRAT_RERUN and rnd >= 5:
                continue
            key = (src, rnd, r['label'], r['op'])
            chk(f'{suite} duplicate key {key}', key not in index)
            index[key] = r
            try:
                calc = int(r['total_bytes']) * 1000.0 / int(r['elapsed_ns'])
                mbps_err = max(mbps_err, abs(calc - float(r['mbps'])))
            except Exception as e:
                problems.append((f'{suite} mbps calc error', str(e)))
            if int(r['hw_ok']) != 1: all_hw = False
            if int(r['cpu']) != 6: all_cpu = False
            if 'mode' in r and r['mode'] != 'public': problems.append((f'{suite} mode', r['mode']))
            sample_meta[(src, rnd)] = r
    keys = sorted(sample_meta)
    rounds_by_src = Counter(src for src, _ in keys)
    # expected rounds: initial 7/5, rerun 5 if present
    exp_init = 7 if spec['kind'] == 'strat' else 5
    chk(f'{suite} initial rounds {exp_init}', rounds_by_src['initial'] == exp_init, dict(rounds_by_src))
    if rp.exists():
        chk(f'{suite} rerun rounds 5', rounds_by_src['rerun'] == 5, dict(rounds_by_src))
    # expected rows per round
    for src, _ in files:
        nrounds = rounds_by_src[src]
        exp_rows = nrounds * len(spec['labels']) * 2
        got = sum(1 for k in index if k[0] == src)
        chk(f'{suite} {src} rows', got == exp_rows, (got, exp_rows))
    # stats per label/op vs summary_final
    for label in spec['labels']:
        for op in ('encode','decode'):
            rows = [index[(src, rnd, label, op)] for (src, rnd) in keys if (src, rnd, label, op) in index]
            if not rows: continue
            mb = [int(r['total_bytes']) * 1000.0 / int(r['elapsed_ns']) for r in rows]
            ib = [int(r['instructions']) / int(r['total_bytes']) for r in rows]
            cb = [int(r['cycles']) / int(r['total_bytes']) for r in rows]
            ib_med = median(ib); rr = (max(ib) - min(ib)) / ib_med if ib_med else 0
            max_relrange = max(max_relrange, rr)
            summary_rows[(suite, label, op)] = {
                'rounds': len(rows), 'mbps_median': median(mb), 'mbps_min': min(mb), 'mbps_max': max(mb),
                'instr_per_B_median': ib_med, 'instr_per_B_relrange': rr, 'cycles_per_B_median': median(cb),
                'hw_ok_all': all(int(r['hw_ok']) == 1 for r in rows),
                'cpus': ','.join(str(c) for c in sorted(set(int(r['cpu']) for r in rows))),
            }
    for (base, op, cmpop, thr) in spec['comparisons']:
        ratios = []
        for (src, rnd) in keys:
            ck = (src, rnd, spec['candidate'], op); bk = (src, rnd, base, op)
            if ck in index and bk in index:
                cm = int(index[ck]['total_bytes']) * 1000.0 / int(index[ck]['elapsed_ns'])
                bm = int(index[bk]['total_bytes']) * 1000.0 / int(index[bk]['elapsed_ns'])
                ratios.append(cm / bm)
        med = median(ratios); lo, hi = boot(ratios)
        point_ok = passval(med, cmpop, thr); ci_ok = passval(lo, cmpop, thr)
        status = 'PASS' if (point_ok and ci_ok) else ('FAIL_POINT' if not point_ok else 'FAIL_CI')
        pair_results.append({'suite': suite, 'candidate': spec['candidate'], 'baseline': base, 'op': op,
            'cmp': cmpop, 'threshold': thr, 'gated': True, 'rounds': len(ratios),
            'ratio_median': med, 'ci_lo': lo, 'ci_hi': hi, 'status': status,
            'ratios': ratios})
    for base in spec['record']:
        for op in ('encode','decode'):
            ratios = []
            for (src, rnd) in keys:
                ck = (src, rnd, spec['candidate'], op); bk = (src, rnd, base, op)
                if ck in index and bk in index:
                    cm = int(index[ck]['total_bytes']) * 1000.0 / int(index[ck]['elapsed_ns'])
                    bm = int(index[bk]['total_bytes']) * 1000.0 / int(index[bk]['elapsed_ns'])
                    ratios.append(cm / bm)
            med = median(ratios); lo, hi = boot(ratios)
            pair_results.append({'suite': suite, 'candidate': spec['candidate'], 'baseline': base, 'op': op,
                'cmp': None, 'threshold': None, 'gated': False, 'rounds': len(ratios),
                'ratio_median': med, 'ci_lo': lo, 'ci_hi': hi, 'status': 'RECORD', 'ratios': ratios})

# ---------- 422 ----------
rows422 = load(RAW / 'gate422.csv')
chk('422 rows 112', len(rows422) == 112, len(rows422))
idx_codec = {}; idx_lz4 = {}; keys422 = set()
for r in rows422:
    key = ('initial', int(r['round']), r['layout'], r['label'], r['op'])
    chk(f'422 duplicate {key}', key not in idx_codec and key not in idx_lz4)
    if r['label'] == 'ref21yuv': idx_codec[key] = r
    else: idx_lz4[key] = r
    keys422.add(('initial', int(r['round'])))
    cm = int(r['total_bytes']) * 1000.0 / int(r['elapsed_ns'])
    mbps_err = max(mbps_err, abs(cm - float(r['mbps'])))
    if int(r['hw_ok']) != 1: all_hw = False
    if int(r['cpu']) != 6: all_cpu = False
for lay in ('i420','i422','yuva420p','yuva422p'):
    for label in ('ref21yuv','lz4_fast'):
        for op in ('encode','decode'):
            rr = [r for r in rows422 if r['layout']==lay and r['label']==label and r['op']==op]
            if not rr: continue
            mb = [int(r['total_bytes'])*1000.0/int(r['elapsed_ns']) for r in rr]
            ib = [int(r['instructions'])/int(r['total_bytes']) for r in rr]
            cb = [int(r['cycles'])/int(r['total_bytes']) for r in rr]
            ib_med = median(ib); rrng = (max(ib)-min(ib))/ib_med if ib_med else 0
            summary_rows[(f'422_subset:{lay}', label, op)] = {
                'rounds': len(rr), 'mbps_median': median(mb), 'mbps_min': min(mb), 'mbps_max': max(mb),
                'instr_per_B_median': ib_med, 'instr_per_B_relrange': rrng, 'cycles_per_B_median': median(cb),
                'hw_ok_all': all(int(r['hw_ok'])==1 for r in rr),
                'cpus': ','.join(str(c) for c in sorted(set(int(r['cpu']) for r in rr)))}
keys422 = sorted(keys422)
chk('422 rounds 7', len(keys422) == 7, len(keys422))
for (cand, base, op, cmpop, thr) in PAIR422:
    ratios = []
    for (src, rnd) in keys422:
        ck = (src, rnd, cand, 'ref21yuv', op); bk = (src, rnd, base, 'ref21yuv', op)
        if ck in idx_codec and bk in idx_codec:
            cm = int(idx_codec[ck]['total_bytes']) * 1000.0 / int(idx_codec[ck]['elapsed_ns'])
            bm = int(idx_codec[bk]['total_bytes']) * 1000.0 / int(idx_codec[bk]['elapsed_ns'])
            ratios.append(cm / bm)
    med = median(ratios); lo, hi = boot(ratios)
    point_ok = passval(med, cmpop, thr); ci_ok = passval(lo, cmpop, thr)
    status = 'PASS' if (point_ok and ci_ok) else ('FAIL_POINT' if not point_ok else 'FAIL_CI')
    pair_results.append({'suite': f'422_subset:{cand}/{base}', 'candidate': cand, 'baseline': base, 'op': op,
        'cmp': cmpop, 'threshold': thr, 'gated': True, 'rounds': len(ratios),
        'ratio_median': med, 'ci_lo': lo, 'ci_hi': hi, 'status': status, 'ratios': ratios})
for (cand, base, op, cmpop, thr) in PAIR422:
    ratios = []
    for (src, rnd) in keys422:
        ck = (src, rnd, cand, 'lz4_fast', op); bk = (src, rnd, base, 'lz4_fast', op)
        if ck in idx_lz4 and bk in idx_lz4:
            cm = int(idx_lz4[ck]['total_bytes']) * 1000.0 / int(idx_lz4[ck]['elapsed_ns'])
            bm = int(idx_lz4[bk]['total_bytes']) * 1000.0 / int(idx_lz4[bk]['elapsed_ns'])
            ratios.append(cm / bm)
    med = median(ratios); lo, hi = boot(ratios)
    pair_results.append({'suite': f'422_subset:{cand}/{base}', 'candidate': cand, 'baseline': base, 'op': op,
        'cmp': None, 'threshold': None, 'gated': False, 'rounds': len(ratios),
        'ratio_median': med, 'ci_lo': lo, 'ci_hi': hi, 'status': 'RECORD', 'ratios': ratios})

# ---------- compare to delivered ----------
auth_pairs = json.loads((RES / 'pairs_final.json').read_text(encoding='utf-8'))
auth_map = {(p['suite'], p['candidate'], p['baseline'], p['op'], bool(p['gated'])): p for p in auth_pairs}
chk('48 total pairs', len(pair_results) == 48 and len(auth_pairs) == 48, (len(pair_results), len(auth_pairs)))
max_diff_med = max_diff_ci = 0.0
mismatches = []
for p in pair_results:
    k = (p['suite'], p['candidate'], p['baseline'], p['op'], bool(p['gated']))
    a = auth_map.get(k)
    if a is None:
        mismatches.append((k, 'missing')); continue
    dm = abs(p['ratio_median'] - a['ratio_median']); dc = max(abs(p['ci_lo'] - a['ci_lo']), abs(p['ci_hi'] - a['ci_hi']))
    max_diff_med = max(max_diff_med, dm); max_diff_ci = max(max_diff_ci, dc)
    if dm > 1e-5 or dc > 1e-5 or p['status'] != a['status'] or p['rounds'] != a['rounds'] or bool(p['gated']) != bool(a['gated']):
        mismatches.append((k, dm, dc, p['status'], a['status'], p['rounds'], a['rounds']))
chk('paired results match delivered (median/CI/status/rounds)', not mismatches, mismatches[:10])
print(f'max diff vs pairs_final: median={max_diff_med:.2e} ci={max_diff_ci:.2e}')

counts = Counter(p['status'] for p in pair_results if p['gated'])
print('gated status counts:', dict(counts), 'total', sum(counts.values()))
chk('36 gated units', sum(counts.values()) == 36)
chk('22 PASS 6 FAIL_POINT 8 FAIL_CI 0 UNMEASURED', dict(counts) == {'PASS': 22, 'FAIL_POINT': 6, 'FAIL_CI': 8}, dict(counts))
gs = json.loads((RES / 'gate_status.json').read_text(encoding='utf-8'))
chk('gate_status counts match', gs['gated_counts']['PASS'] == 22 and gs['gated_counts']['FAIL_POINT'] == 6 and gs['gated_counts']['FAIL_CI'] == 8 and gs['gated_counts']['UNMEASURED'] == 0, gs['gated_counts'])
chk('gate_status overall FAIL_POINT', gs['overall_status'] == 'FAIL_POINT', gs['overall_status'])
chk('no CI_CROSS_RETRY left', gs['gated_counts']['CI_CROSS_RETRY'] == 0)
fail_units = [(p['suite'], p['baseline'], p['op'], round(p['ratio_median'],4), round(p['ci_lo'],4), round(p['ci_hi'],4), p['status']) for p in pair_results if p['gated'] and p['status'] != 'PASS']
print('FAIL UNITS:')
for u in fail_units: print('  ', u)

# all unit point estimates vs 1.0
le1 = [(p['suite'], p['baseline'], p['op'], round(p['ratio_median'],4), p['status']) for p in pair_results if p['gated'] and p['ratio_median'] <= 1.0]
print('gated units point estimate <= 1.0:', len(le1))
for u in le1: print('  ', u)
print('gated units point estimate < 1.02:')
for p in pair_results:
    if p['gated'] and p['ratio_median'] < 1.02:
        print('  ', p['suite'], p['baseline'], p['op'], round(p['ratio_median'],4))

# show all gated key ratios
print('ALL GATED:')
for p in pair_results:
    if p['gated']:
        print(f"  {p['suite']:32s} {p['candidate']:9s}/{p['baseline']:10s} {p['op']:6s} n={p['rounds']:2d} med={p['ratio_median']:.4f} CI=[{p['ci_lo']:.4f},{p['ci_hi']:.4f}] thr={p['cmp']}{p['threshold']} {p['status']}")

# summary compare
auth_sum = json.loads((RES / 'summary_final.json').read_text(encoding='utf-8'))
chk('72 summary rows', len(auth_sum) == 72 and len(summary_rows) == 72, (len(auth_sum), len(summary_rows)))
sum_bad = []
for row in auth_sum:
    k = (row['suite'], row['label'], row['op'])
    m = summary_rows.get(k)
    if m is None:
        sum_bad.append((k, 'missing')); continue
    for f in ['rounds', 'mbps_median', 'mbps_min', 'mbps_max', 'instr_per_B_median', 'instr_per_B_relrange', 'cycles_per_B_median']:
        if abs(float(m[f]) - float(row[f])) > 1e-3:
            sum_bad.append((k, f, m[f], row[f]))
    if int(m['hw_ok_all']) != int(row['hw_ok_all']) or m['cpus'] != row['cpus']:
        sum_bad.append((k, 'hw/cpu', m['hw_ok_all'], row['hw_ok_all'], m['cpus'], row['cpus']))
chk('summary_final matches independent stats', not sum_bad, sum_bad[:10])
print(f'max mbps formula error: {mbps_err:.4f}; all hw_ok=1: {all_hw}; all cpu=6: {all_cpu}; max instr/B relrange: {max_relrange:.2e}')

# 444
for fn, tag in [('444_i444.csv','i444'), ('444_yuva444p.csv','yuva444p')]:
    rows = load(RAW / fn)
    chk(f'444 {tag} {7*3*2} rows', len(rows) == 42, len(rows))
    # aggregate by label/op: print medians
    for label in sorted(set(r['label'] for r in rows)):
        for op in ('encode','decode'):
            rr = [r for r in rows if r['label'] == label and r['op'] == op]
            if rr:
                med = median([float(r['mbps']) for r in rr])
                print(f'444 {tag} {label} {op} n={len(rr)} med={med:.2f} hw={all(int(r["hw_ok"])==1 for r in rr)} cpu={set(r["cpu"] for r in rr)}')

# ---------- quiet / prereg / frozen ----------
q = [json.loads(l) for l in (RES / 'quiet_checks.jsonl').read_text(encoding='utf-8').splitlines()]
qcnt = Counter(x['quiet'] for x in q)
print('quiet snapshots:', len(q), dict(qcnt), 'foreign nonempty:', sum(1 for x in q if x.get('foreign_processes')))
chk('177 quiet snapshots', len(q) == 177, len(q))
chk('41 quiet / 136 not', dict(qcnt) == {False: 136, True: 41}, dict(qcnt))
chk('foreign always empty', all(not x.get('foreign_processes') for x in q))
chk('quiet records satisfy thresholds', all(x['load1'] < 0.30 and x['cpu6_busy_pct'] < 5.0 for x in q if x['quiet']))
for tag in ['window_before_try1','window_before_try0','window_after_try0','rerun_window_before_try0','rerun_window_after_try0']:
    matches = [x for x in q if x['tag'] == tag]
# print window tags
print('window snapshots:')
for x in q:
    if x['tag'].startswith('window_') or x['tag'].startswith('rerun_window_'):
        print(' ', x['tag'], x['time'], 'load1', x['load1'], 'cpu6', x['cpu6_busy_pct'], 'quiet', x['quiet'], 'foreign', x['foreign_processes'])

rl = [json.loads(l) for l in (RES / 'run_log.jsonl').read_text(encoding='utf-8').splitlines()]
valid_runs = [r for r in rl if r.get('valid')]
print('run_log entries', len(rl), 'valid', len(valid_runs), 'invalid', len(rl)-len(valid_runs))
chk('17 valid runs (8+6+422+2x444)', len(valid_runs) == 17, len(valid_runs))
for r in rl:
    qb = r.get('quiet_before', {}); qa = r.get('quiet_after', {})
    if r.get('valid'):
        chk(f"valid {r['tag']} quiet_before", qb.get('quiet') is True and qb.get('load1',9) < 0.30 and qb.get('cpu6_busy_pct',9) < 5.0 and not qb.get('foreign_processes'), qb)
        chk(f"valid {r['tag']} quiet_after", qa.get('quiet') is True and qa.get('load1',9) < 0.30 and qa.get('cpu6_busy_pct',9) < 5.0 and not qa.get('foreign_processes'), qa)
print('valid run before/after load1 ranges:', min(r['quiet_before']['load1'] for r in valid_runs), max(r['quiet_before']['load1'] for r in valid_runs), min(r['quiet_after']['load1'] for r in valid_runs), max(r['quiet_after']['load1'] for r in valid_runs))

# prereg
pr_md = G / 'PREREGISTRATION.md'; pr_json = G / 'PREREGISTRATION.json'
sha = lambda p: hashlib.sha256(p.read_bytes()).hexdigest()
print('PREREGISTRATION.md sha', sha(pr_md))
print('PREREGISTRATION.json sha', sha(pr_json))
chk('prereg md sha matches REPORT ad5a?', sha(pr_md) == '3362f03d715fdee5dbc761156918b2aef1e7b44d50de11fe589bd1a51b3a313a', sha(pr_md))
chk('prereg json sha matches REPORT', sha(pr_json) == 'ad5a583f9f4619d91a40a657238cf689913ac9e12a161184f712820a1cd2eee0', sha(pr_json))
import datetime
frozen = datetime.datetime.fromisoformat(json.loads(pr_json.read_text())['frozen_at'])
first_started = datetime.datetime.fromisoformat(rl[0]['started'])
print('frozen_at', frozen.isoformat(), 'first run started', first_started.isoformat(), 'delta_s', (first_started-frozen).total_seconds())
chk('freeze before first timing', frozen < first_started, (frozen, first_started))
# frozen inputs hashes
fi = json.loads((RES / 'frozen_inputs_sha256.json').read_text(encoding='utf-8'))
print('frozen_inputs keys/type:', type(fi).__name__, (len(fi) if isinstance(fi,(dict,list)) else ''))
bad_frozen = []
items = fi.items() if isinstance(fi, dict) else [(x['path'], x['sha256']) for x in fi]
checked = 0
for path, exp in items:
    p = ROOT / path
    if not p.exists():
        bad_frozen.append((path, 'missing')); continue
    checked += 1
    if sha(p) != exp:
        bad_frozen.append((path, 'sha_mismatch', sha(p), exp))
print('frozen checked', checked, 'bad', len(bad_frozen))
for x in bad_frozen[:10]: print('  FROZEN', x)
# binaries hashes from PREREGISTRATION.json
prj = json.loads(pr_json.read_text(encoding='utf-8'))
bad_bin = []
for path2, exp2 in prj.get('binaries_sha256', {}).items():
    p2 = ROOT / path2
    if not p2.exists():
        bad_bin.append((path2, 'missing')); continue
    if sha(p2) != exp2:
        bad_bin.append((path2, sha(p2), exp2))
print('binaries checked', len(prj.get('binaries_sha256', {})), 'bad', len(bad_bin))
for x in bad_bin[:10]: print('  BIN', x)
chk('binaries_sha256 all match', not bad_bin, bad_bin[:5])
# run_gate22 expected amended
print('run_gate22.py sha', sha(G / 'run_gate22.py'))
am = json.loads((RES / 'runner_amendment.json').read_text())
chk('run_gate22 sha == amendment amended', sha(G / 'run_gate22.py') == am['amended_sha256'])
chk('amendment frozen sha != current', am['frozen_sha256'] != am['amended_sha256'])

# inputs audit
ia = json.loads((RES / 'inputs_audit.json').read_text())
print('inputs_audit keys:', list(ia.keys())[:12])
print('inputs_audit ok:', ia.get('ok'))
# gate verdict
print('problems:', len(problems))
for p in problems[:30]: print('PROBLEM', p)
print('RESULT', 'PASS' if not problems else 'FAIL')
