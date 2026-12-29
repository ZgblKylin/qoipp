#!/usr/bin/env python3
"""gate15 analysis: paired ratios, bootstrap CI, gate verdicts from measured samples."""
import csv, hashlib, json, random, statistics, sys
from collections import defaultdict
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
G = ROOT / 'research/qoi-next/gate15'
RES = G / 'results'
BOOT_SEED = 20261515
BOOT_N = 10000

def read_csv(p):
    with open(p, encoding='utf-8', newline='') as f:
        return list(csv.DictReader(f))

def percentile(sorted_vals, q):
    if not sorted_vals: return None
    pos = q * (len(sorted_vals) - 1)
    lo = int(pos); hi = min(lo + 1, len(sorted_vals) - 1)
    frac = pos - lo
    return sorted_vals[lo] * (1 - frac) + sorted_vals[hi] * frac

def boot_ci(ratios, rng):
    n = len(ratios)
    meds = []
    for _ in range(BOOT_N):
        s = [ratios[rng.randrange(n)] for _ in range(n)]
        meds.append(statistics.median(s))
    meds.sort()
    return percentile(meds, 0.025), percentile(meds, 0.975)

def load_suite(name):
    files = sorted((RES / 'raw_samples').glob(name + '__p*.csv')) + sorted((RES / 'raw_samples').glob(name + '.csv'))
    per = {}  # (label, op) -> list[(phase_round_key, mbps)]
    for fp in files:
        rows = read_csv(fp)
        for r in rows:
            if r['mode'] != 'public': continue
            key = (fp.stem, int(r['round']))
            per.setdefault((r['label'], r['op']), {})[key] = float(r['mbps'])
    return per

def cell_status(kind, median, ci_low, n):
    if kind == 'overall':
        if median <= 1.0: return 'FAIL'
        if ci_low > 1.0: return 'PASS'
        return 'RERUN_REQUIRED' if n < 13 else 'FAIL'
    else:
        if median < 0.95: return 'FAIL'
        if ci_low >= 0.95: return 'PASS'
        return 'RERUN_REQUIRED' if n < 13 else 'FAIL'

def main():
    info = json.load(open(RES / 'build_info.json', encoding='utf-8'))
    def sha_file(p):
        h = hashlib.sha256()
        with open(p, 'rb') as f:
            for b in iter(lambda: f.read(1 << 20), b''):
                h.update(b)
        return h.hexdigest()
    build_current = all(sha_file(ROOT / info[role]['dir'] / 'qoi_next.h') == info[role]['sha256'] for role in ('reference', 'engineering') if role == 'reference' or info[role].get('available'))
    sj = json.load(open(G / 'manifests/suites.json', encoding='utf-8'))
    suites = sj['suites']
    ref_label = info['reference']['label']
    eng_label = info['engineering']['label'] if info['engineering']['available'] else None
    cands = [ref_label] + ([eng_label] if eng_label else [])
    rng = random.Random(BOOT_SEED)
    matrix = []
    measured_suites = set()
    for name in sj['suite_order']:
        cfg = suites[name]
        per = load_suite(name)
        if not per: continue
        measured_suites.add(name)
        for op in ('encode', 'decode'):
            up = cfg['upstream']
            upmap = per.get((up, op))
            if not upmap: continue
            for lab in cands:
                cmap = per.get((lab, op))
                if not cmap: continue
                keys = sorted(set(cmap) & set(upmap))
                ratios = [cmap[k] / upmap[k] for k in keys]
                n = len(ratios)
                med = statistics.median(ratios)
                ci_low, ci_high = boot_ci(ratios, rng)
                srt = sorted(ratios)
                kind = cfg['kind']
                status = cell_status(kind, med, ci_low, n)
                threshold = 1.0 if kind == 'overall' else 0.95
                row = {
                    'candidate': lab, 'role': 'reference' if lab == ref_label else 'engineering',
                    'suite': name, 'kind': kind, 'layout': cfg['layout'], 'category': cfg['category'], 'op': op,
                    'upstream': up, 'n_rounds': n, 'ratio_median': med, 'ci95_low': ci_low, 'ci95_high': ci_high,
                    'p10': percentile(srt, 0.10), 'p90': percentile(srt, 0.90),
                    'candidate_median_mbps': statistics.median(list(cmap.values())),
                    'upstream_median_mbps': statistics.median(list(upmap.values())),
                    'time_ratio_median': statistics.median([1.0 / x for x in ratios]),
                    'time_cut_pct_median': (1.0 - med) * 100.0,
                    'rounds_candidate_faster': sum(1 for x in ratios if x > 1.0),
                    'rounds_at_or_above_threshold': sum(1 for x in ratios if x >= threshold),
                    'threshold': threshold, 'threshold_kind': 'strict > 1 overall' if kind == 'overall' else '>= 0.95 category/holdout',
                    'status': status,
                }
                matrix.append(row)
    # LZ4 record (not gate)
    lz4 = []
    for name in sj['suite_order']:
        cfg = suites[name]
        if not cfg.get('include_lz4'): continue
        per = load_suite(name)
        if not per: continue
        for op in ('encode', 'decode'):
            lmap = per.get(('lz4_fast', op))
            if not lmap: continue
            for other in cands + [cfg['upstream']]:
                omap = per.get((other, op))
                if not omap: continue
                keys = sorted(set(lmap) & set(omap))
                if not keys: continue
                ratios = [lmap[k] / omap[k] for k in keys]
                lz4.append({'suite': name, 'layout': cfg['layout'], 'op': op, 'lz4_over_label': other, 'n_rounds': len(keys), 'ratio_median': statistics.median(ratios), 'note': 'LZ4 independent record only; NOT part of pass/fail'})
    # verify state
    vs = json.load(open(RES / 'verify_summary.json', encoding='utf-8')) if (RES / 'verify_summary.json').exists() else None
    lines = json.load(open(RES / 'line_count.json', encoding='utf-8')) if (RES / 'line_count.json').exists() else None
    verify_current = False
    if vs:
        verify_current = (vs.get('candidate_sha256', {}).get('reference') == info['reference']['sha256'] and vs.get('candidate_sha256', {}).get('engineering') == info['engineering']['sha256'])
    # required cells
    required = []
    for name in sj['suite_order']:
        cfg = suites[name]
        for op in ('encode', 'decode'):
            for lab in cands: required.append((name, op, lab))
    have = {(r['suite'], r['op'], r['candidate']) for r in matrix}
    missing = [list(x) for x in required if x not in have]
    by_cand = {}
    for lab in cands:
        rows = [r for r in matrix if r['candidate'] == lab]
        overall = [r for r in rows if r['kind'] == 'overall']
        cat = [r for r in rows if r['kind'] == 'category']
        hold = [r for r in rows if r['kind'] == 'holdout']
        st = {'overall_status': sorted(set(r['status'] for r in overall)), 'category_status': sorted(set(r['status'] for r in cat)), 'holdout_status': sorted(set(r['status'] for r in hold)),
              'overall_fail_cells': [[r['layout'], r['op'], round(r['ratio_median'], 4)] for r in overall if r['status'] == 'FAIL'],
              'category_fail_cells': [[r['layout'], r['category'], r['op'], round(r['ratio_median'], 4)] for r in cat if r['status'] == 'FAIL'],
              'holdout_fail_cells': [[r['layout'], r['category'], r['op'], round(r['ratio_median'], 4)] for r in hold if r['status'] == 'FAIL'],
              'rerun_cells': [[r['layout'], r['category'], r['op'], round(r['ratio_median'], 4), round(r['ci95_low'], 4)] for r in rows if r['status'] == 'RERUN_REQUIRED'],
              'cells': len(rows)}
        by_cand[lab] = st
    evidence_current = bool(build_current and verify_current)
    size_fail = vs['strict_size']['failures'] if (vs and evidence_current) else None
    alpha_pass = vs.get('alpha_pass') if (vs and evidence_current) else (vs.get('alpha_pass') if vs else None)
    line_pass = lines['headers']['reference']['within_budget'] if (lines and build_current) else None
    # verdict: FAIL if any measured required criterion fails; INCOMPLETE if missing/rerun; PASS otherwise.
    any_fail = False
    any_incomplete = bool(missing) or not build_current
    if vs and evidence_current and size_fail: any_fail = True
    if line_pass is False: any_fail = True
    if vs and evidence_current and alpha_pass is False: any_fail = True
    for lab in cands:
        for key in ('overall_fail_cells', 'category_fail_cells', 'holdout_fail_cells'):
            if by_cand[lab].get(key): any_fail = True
        if by_cand[lab].get('rerun_cells'): any_incomplete = True
    if missing or not verify_current or not lines or not build_current: any_incomplete = True
    if any_fail: verdict = 'FAIL'
    elif any_incomplete: verdict = 'INCOMPLETE'
    else: verdict = 'PASS'
    out = {
        'schema': 'qoi-next-gate15-status-v1',
        'verdict': verdict, 'note': 'FAIL if any measured required criterion fails; INCOMPLETE if required cells/verification missing or CI-crossing rerun pending; PASS only if everything passes for both candidates.',
        'candidate_labels': cands, 'candidate_sha256': {'reference': info['reference']['sha256'], 'engineering': info['engineering']['sha256']},
        'measured_suites': sorted(measured_suites), 'missing_cells': missing,
        'per_candidate': by_cand, 'strict_size_failures_count': None if size_fail is None else len(size_fail),
        'strict_size_pass': None if size_fail is None else (len(size_fail) == 0),
        'alpha_pass': alpha_pass, 'reference_line_pass': line_pass, 'verify_current': verify_current, 'build_current': build_current,
        'lz4_record': lz4,
        'bootstrap': {'resamples': BOOT_N, 'seed': BOOT_SEED, 'statistic': 'median of paired ratios'},
        'limitations': ['Only cells measured in the GA quiet window are judged; screening data never substitutes.', 'LZ4 is independent record only.', 'Reference and engineering are reported separately; neither substitutes the other.'],
    }
    (RES / 'gate_status.json').write_text(json.dumps(out, ensure_ascii=False, indent=1) + '\n', encoding='utf-8')
    fields = ['candidate', 'role', 'suite', 'kind', 'layout', 'category', 'op', 'upstream', 'n_rounds', 'ratio_median', 'ci95_low', 'ci95_high', 'p10', 'p90', 'candidate_median_mbps', 'upstream_median_mbps', 'time_ratio_median', 'time_cut_pct_median', 'rounds_candidate_faster', 'rounds_at_or_above_threshold', 'threshold', 'threshold_kind', 'status']
    with open(RES / 'gate_matrix.csv', 'w', encoding='utf-8', newline='') as f:
        w = csv.DictWriter(f, fieldnames=fields); w.writeheader()
        for r in matrix: w.writerow({k: (round(v, 6) if isinstance(v, float) else v) for k, v in r.items() if k in fields})
    with open(RES / 'overall_matrix.csv', 'w', encoding='utf-8', newline='') as f:
        w = csv.DictWriter(f, fieldnames=fields); w.writeheader()
        for r in matrix:
            if r['kind'] == 'overall': w.writerow({k: (round(v, 6) if isinstance(v, float) else v) for k, v in r.items() if k in fields})
    with open(RES / 'category_matrix.csv', 'w', encoding='utf-8', newline='') as f:
        w = csv.DictWriter(f, fieldnames=fields); w.writeheader()
        for r in matrix:
            if r['kind'] in ('category', 'holdout'): w.writerow({k: (round(v, 6) if isinstance(v, float) else v) for k, v in r.items() if k in fields})
    print('verdict:', verdict, 'cells:', len(matrix), 'missing:', len(missing), 'verify_current:', verify_current)
    for lab in cands:
        print(lab, 'overall', by_cand[lab]['overall_status'], 'category', by_cand[lab]['category_status'], 'holdout', by_cand[lab]['holdout_status'])
    print('strict size pass:', out['strict_size_pass'], 'failures:', out['strict_size_failures_count'], 'alpha:', alpha_pass, 'lines:', line_pass)
    return 0

if __name__ == '__main__':
    sys.exit(main())
