#!/usr/bin/env python3
"""verify15 independent recomputation of the gate15 result from raw samples."""
import csv, hashlib, json, random, statistics, sys
from collections import defaultdict, OrderedDict
from pathlib import Path
ROOT = Path('/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next')
G = ROOT/'research/qoi-next/gate15'
RES = G/'results'
OUT = ROOT/'research/qoi-next/round15-verify/results'
SEED = 20261515; BOOT_N = 10000
def read_csv(p):
    with open(p, encoding='utf-8', newline='') as f: return list(csv.DictReader(f))
def sha_file(p):
    h = hashlib.sha256()
    with open(p, 'rb') as f:
        for b in iter(lambda: f.read(1 << 20), b''): h.update(b)
    return h.hexdigest()
def pct(sv, q):
    pos = q*(len(sv)-1); lo=int(pos); hi=min(lo+1,len(sv)-1); fr=pos-lo
    return sv[lo]*(1-fr)+sv[hi]*fr
def boot(rng, ratios):
    n=len(ratios); meds=[]
    for _ in range(BOOT_N):
        s=[ratios[rng.randrange(n)] for _ in range(n)]
        meds.append(statistics.median(s))
    meds.sort(); return pct(meds,0.025), pct(meds,0.975)
def main():
    info = json.loads((RES/'build_info.json').read_text())
    prereg = json.loads((G/'PREREGISTRATION.json').read_text())
    sj = json.loads((G/'manifests'/'suites.json').read_text())
    suites = sj['suites']; order = sj['suite_order']
    status = json.loads((RES/'gate_status.json').read_text()) if (RES/'gate_status.json').exists() else {}
    matrix = read_csv(RES/'gate_matrix.csv') if (RES/'gate_matrix.csv').exists() else []
    problems = []; notes = []
    # 1. frozen manifest / hashes
    fm = json.loads((RES/'frozen_manifest.json').read_text()) if (RES/'frozen_manifest.json').exists() else None
    if not fm: problems.append('no frozen_manifest.json')
    else:
        for rel, want in fm['files'].items():
            p = G/rel
            if not p.exists() or sha_file(p) != want: problems.append('frozen file changed: '+rel)
    # 2. candidate header sha vs build_info
    cur_sha = {}
    for role in ('reference','engineering'):
        c = info[role]; cur_sha[role] = sha_file(ROOT/c['dir']/'qoi_next.h')
        if cur_sha[role] != c['sha256']: problems.append(f'{role} header != build_info')
    if status.get('candidate_sha256',{}).get('reference') != info['reference']['sha256']: problems.append('status ref sha != build_info')
    if status.get('candidate_sha256',{}).get('engineering') != info['engineering']['sha256']: problems.append('status eng sha != build_info')
    # 3. load runs + raw samples
    runs = json.loads((RES/'final_runs.json').read_text())['runs'] if (RES/'final_runs.json').exists() else []
    if not runs: notes.append('no final_runs.json yet')
    per_suite_rows = defaultdict(list)
    file_rows = {}
    for fp in sorted((RES/'raw_samples').glob('*.csv')) if (RES/'raw_samples').exists() else []:
        rows = read_csv(fp); file_rows[fp.name] = rows
        # derive suite name
        stem = fp.stem
        if '__p' in stem: suite = stem.split('__p')[0]
        else: suite = stem
        per_suite_rows[suite].extend([(stem, r) for r in rows])
    # check run metadata
    csv_by_suite_phase = {}
    for fp in sorted((RES/'raw_samples').glob('*.csv')) if (RES/'raw_samples').exists() else []:
        stem = fp.stem; suite = stem.split('__p')[0] if '__p' in stem else stem
        csv_by_suite_phase[(suite, stem)] = fp
    run_by = {(r['suite'], r['phase']): r for r in runs}
    for (suite, stem), fp in csv_by_suite_phase.items():
        rows = file_rows[fp.name]
        runs_match = [r for r in runs if r['suite']==suite and (r['raw_csv'].endswith(fp.name))]
        if not runs_match: problems.append('raw csv without run entry: '+fp.name); continue
        run = runs_match[0]
        plugins = run['plugins']; samples = int(run['samples'])
        exp = samples * len(plugins) * 2
        if len(rows) != exp: problems.append(f'row count {fp.name}: {len(rows)} != {exp}')
        for r in rows:
            if r['mode'] != 'public': problems.append(f'non-public mode {fp.name}')
            if r['cpu'] != str(run['cpu']): problems.append(f'cpu mismatch {fp.name}')
            if int(r['seed']) != int(run['seed']): problems.append(f'seed mismatch {fp.name}')
            if int(r['target_ms']) != int(run['target_ms']) or int(r['warmup_ms']) != int(run['warmup_ms']): problems.append(f'target/warmup mismatch {fp.name}')
            if r['label'] not in plugins: problems.append(f'unknown label {r["label"]} {fp.name}')
            # recompute mbps
            passes = int(r['passes']); el = int(r['elapsed_ns']); rpp = int(r['raw_bytes_per_pass'])
            recomputed = passes * rpp * 1000.0 / el
            if abs(recomputed - float(r['mbps'])) > 1e-6 * max(1.0, abs(recomputed)): problems.append(f'mbps formula mismatch {fp.name} r{r["round"]} {r["label"]}')
            if run.get('reference_sha256') != info['reference']['sha256'] or run.get('engineering_sha256') != info['engineering']['sha256']: problems.append('run sha != build_info '+fp.name)
        # order permutation check
        for rd in set(int(r['round']) for r in rows):
            rdrows = [r for r in rows if int(r['round'])==rd]
            orders = sorted(int(r['order']) for r in rdrows)
            if orders != list(range(len(plugins)*2)): problems.append(f'order not permutation {fp.name} round {rd}')
    # 4. independent recompute per cell
    per = {}  # (suite,label,op) -> {(stem,round): mbps}
    for fp in sorted((RES/'raw_samples').glob('*.csv')) if (RES/'raw_samples').exists() else []:
        rows = file_rows[fp.name]; stem = fp.stem; suite = stem.split('__p')[0] if '__p' in stem else stem
        for r in rows:
            per.setdefault((suite, r['label'], r['op']), {})[(stem, int(r['round']))] = float(r['mbps'])
    ref_label = info['reference']['label']; eng_label = info['engineering']['label']
    cands = [ref_label, eng_label]
    matrix_map = {(r['suite'], r['op'], r['candidate']): r for r in matrix}
    rng = random.Random(SEED)
    recomputed_cells = []
    for name in order:
        cfg = suites[name]; up = cfg['upstream']
        for op in ('encode','decode'):
            upmap = per.get((name, up, op), {})
            if not upmap: continue
            for lab in cands:
                cmap = per.get((name, lab, op), {})
                if not cmap: continue
                keys = sorted(set(cmap) & set(upmap))
                ratios = [cmap[k]/upmap[k] for k in keys]
                n = len(ratios); med = statistics.median(ratios)
                ci_low, ci_high = boot(rng, ratios)
                kind = cfg['kind']
                if kind == 'overall':
                    st = 'FAIL' if med <= 1.0 else ('PASS' if ci_low > 1.0 else ('RERUN_REQUIRED' if n < 13 else 'FAIL'))
                else:
                    st = 'FAIL' if med < 0.95 else ('PASS' if ci_low >= 0.95 else ('RERUN_REQUIRED' if n < 13 else 'FAIL'))
                cell = {'suite':name,'op':op,'candidate':lab,'kind':kind,'n':n,'ratio_median':med,'ci_low':ci_low,'ci_high':ci_high,'status':st}
                recomputed_cells.append(cell)
                gm = matrix_map.get((name, op, lab))
                if gm is None: problems.append(f'cell missing in gate_matrix: {name} {op} {lab}'); continue
                for k1, k2 in (('ratio_median','ratio_median'),('ci95_low','ci_low'),('ci95_high','ci_high')):
                    if abs(float(gm[k1]) - cell[k2]) > 2e-6: problems.append(f'matrix mismatch {name} {op} {lab} {k1}: {gm[k1]} vs {cell[k2]}')
                if int(gm['n_rounds']) != n: problems.append(f'n mismatch {name} {op} {lab}')
                if gm['status'] != st: problems.append(f'status mismatch {name} {op} {lab}: {gm["status"]} vs {st}')
    # 5. missing cells / verdict
    required = [(name, op, lab) for name in order for op in ('encode','decode') for lab in cands]
    have = {(c['suite'], c['op'], c['candidate']) for c in recomputed_cells}
    missing = [list(x) for x in required if x not in have]
    # 6. strict size + alpha from verify_summary
    vs = json.loads((RES/'verify_summary.json').read_text()) if (RES/'verify_summary.json').exists() else None
    verify_current = bool(vs and vs.get('candidate_sha256',{}).get('reference')==info['reference']['sha256'] and vs.get('candidate_sha256',{}).get('engineering')==info['engineering']['sha256'])
    size_fail = None; alpha_pass = None; size_items = None
    if vs:
        size_fail = vs.get('strict_size', {}).get('failures', [])
        size_items = vs.get('strict_size', {}).get('items_audited')
        alpha_pass = vs.get('alpha_pass')
    # recompute size failures directly from stream_sizes for overall+holdout
    sizes = {}
    for fp in sorted((RES/'stream_sizes').glob('*.csv')) if (RES/'stream_sizes').exists() else []:
        stem = fp.stem; suite = stem.split('__p')[0] if '__p' in stem else stem
        for r in read_csv(fp): sizes.setdefault(suite, {}).setdefault(r['label'], {})[r['item']] = int(r['stream_bytes'])
    size_recomp_fail = []
    for name in order:
        cfg = suites[name]
        if cfg['kind'] not in ('overall','holdout'): continue
        if name not in sizes: continue
        up = cfg['upstream']; by = sizes[name]
        if up not in by: problems.append('no upstream sizes '+name); continue
        for lab in cands:
            if lab not in by: problems.append('no candidate sizes '+name+' '+lab); continue
            for item in sorted(set(by[lab]) & set(by[up])):
                if not by[lab][item] < by[up][item]:
                    size_recomp_fail.append({'suite':name,'candidate':lab,'item':item,'candidate_bytes':by[lab][item],'upstream_bytes':by[up][item]})
    if vs and size_fail is not None:
        key = lambda x: (x['suite'], x['candidate'], x['item'])
        if sorted(map(key, size_fail)) != sorted(map(key, size_recomp_fail)):
            # tolerate missing if streams not all present yet
            notes.append(f'strict_size failures list ({len(size_fail)}) vs recomputed ({len(size_recomp_fail)}) differ')
    # 7. build/verify/status consistency
    if status.get('build_current') is not True: problems.append('gate_status build_current != true')
    if status.get('verify_current') is not True: problems.append('gate_status verify_current != true')
    if vs and verify_current and not vs.get('strict_size',{}).get('pass', True):
        notes.append(f'strict_size fails: {len(vs["strict_size"]["failures"])} (expected FAIL)')
    # 8. lz4 only in overall suites; verdict not using lz4
    for name in order:
        cfg = suites[name]
        if cfg['include_lz4'] and cfg['kind'] != 'overall': problems.append('lz4 included in non-overall '+name)
    # 9. timestamps
    frozen_at = prereg.get('frozen_at'); rec = fm.get('recorded_at') if fm else None
    starts = [r['started'] for r in runs if r.get('started')]
    if starts and rec and min(starts) < rec: problems.append('timing started before frozen_manifest recorded_at')
    if starts and frozen_at and min(starts) < frozen_at: problems.append('timing started before prereg frozen_at')
    # 10. ga message + quiet files per tag
    tags = sorted(set(r['tag'] for r in runs))
    for tag in tags:
        for f in ('ga_message_'+tag+'.txt','quiet_'+tag+'.txt','environment_'+tag+'.json'):
            if not (RES/f).exists(): problems.append('missing '+f)
    # 11. expected alpha item count
    alpha_expected = sum(cfg['items'] for n,cfg in suites.items() if n in (vs.get('suites_verified', []) if vs else []) and cfg['format'] in ('rgba','yuva'))
    if vs:
        if vs.get('alpha',{}).get('items_checked') != alpha_expected: problems.append(f'alpha items {vs.get("alpha",{}).get("items_checked")} != expected {alpha_expected}')
        if vs.get('suites_verified') and not set(['overall_rgb24','overall_rgba32','overall_i420','overall_yuva420p']).issubset(set(vs['suites_verified'])): notes.append('verify_summary missing overall suites (partial verify)')
    # verdict recompute
    any_fail = bool(size_recomp_fail) or (alpha_pass is False)
    lines = json.loads((RES/'line_count.json').read_text()) if (RES/'line_count.json').exists() else None
    line_pass = lines['headers']['reference']['within_budget'] if lines else None
    if line_pass is False: any_fail = True
    if any(c['status']=='FAIL' for c in recomputed_cells): any_fail = True
    any_rerun = any(c['status']=='RERUN_REQUIRED' for c in recomputed_cells)
    any_incomplete = bool(missing) or any_rerun or not verify_current or not lines
    verdict = 'FAIL' if any_fail else ('INCOMPLETE' if any_incomplete else 'PASS')
    out = {'problems': problems, 'notes': notes, 'cells': len(recomputed_cells), 'missing_cells': missing,
           'verdict_recomputed': verdict, 'verdict_reported': status.get('verdict'),
           'size_failures_recomputed': size_recomp_fail, 'size_failures_verify': size_fail,
           'size_items_audited_verify': size_items, 'alpha_pass': alpha_pass, 'verify_current': verify_current,
           'line_pass': line_pass, 'candidate_sha': cur_sha, 'tags': tags,
           'per_candidate': {lab: {'overall': [c['status'] for c in recomputed_cells if c['candidate']==lab and c['kind']=='overall'],
                                    'category': sorted(set(c['status'] for c in recomputed_cells if c['candidate']==lab and c['kind']=='category')),
                                    'holdout': sorted(set(c['status'] for c in recomputed_cells if c['candidate']==lab and c['kind']=='holdout')),
                                    'overall_fail': [[c['suite'],c['op'],round(c['ratio_median'],4)] for c in recomputed_cells if c['candidate']==lab and c['kind']=='overall' and c['status']=='FAIL'],
                                    'category_fail_count': sum(1 for c in recomputed_cells if c['candidate']==lab and c['kind']=='category' and c['status']=='FAIL'),
                                    'holdout_fail_count': sum(1 for c in recomputed_cells if c['candidate']==lab and c['kind']=='holdout' and c['status']=='FAIL')} for lab in cands}}
    # include all cells for reference
    out['cells_detail'] = recomputed_cells
    (OUT/'gate15_audit.json').write_text(json.dumps(out, indent=2))
    print('cells', len(recomputed_cells), 'missing', len(missing), 'verdict recomputed', verdict, 'reported', status.get('verdict'))
    print('problems', len(problems)); [print('PROBLEM', p) for p in problems[:20]]
    print('notes', notes[:10])
    print('size failures recomputed', len(size_recomp_fail), 'verify', len(size_fail) if size_fail is not None else None, 'alpha', alpha_pass, 'verify_current', verify_current)
    for lab in cands: print(lab, json.dumps(out['per_candidate'][lab])[:400])
    return 0 if not problems else 1
if __name__ == '__main__': sys.exit(main())
