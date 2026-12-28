#!/usr/bin/env python3
# Independent audit of perf14 final artifacts (does NOT re-time; recomputes summaries from raw samples).
import csv, hashlib, json, math, os, random, statistics as st, sys
from pathlib import Path
ROOT = Path('E:/Git/qoipp/.agents/worktrees/feat-qoi-next') if os.name == 'nt' else Path('/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next')
P = ROOT / 'research/qoi-next/perf14'; RES = P / 'results'; V = ROOT / 'research/qoi-next/round14-verify'
VOUT = V / 'results/perf14_final_audit.json'
out = {'checks': {}, 'findings': [], 'notes': [], 'missing': [], 'metrics': {}}
FMT_MAP = {'rgb': 'rgb24', 'rgba': 'rgba32', 'i420': 'i420', 'yuva': 'yuva420p'}
def ck(name, cond, detail=None):
    out['checks'][name] = bool(cond)
    if not cond: out['findings'].append({'check': name, 'detail': detail})
def note(msg): out['notes'].append(msg)
def rows(path, delim=','):
    with open(path, encoding='utf-8-sig', newline='') as f: return list(csv.DictReader(f, delimiter=delim))
def pct(vals, p):
    a = sorted(vals)
    if len(a) == 1: return a[0]
    x = (len(a) - 1) * p; lo = int(math.floor(x)); hi = int(math.ceil(x))
    if lo == hi: return a[lo]
    return a[lo] + (a[hi] - a[lo]) * (x - lo)
def stat_block(vals):
    return {'n': len(vals), 'median': st.median(vals), 'p10': pct(vals, .10), 'p90': pct(vals, .90), 'min': min(vals), 'max': max(vals), 'mean': st.mean(vals), 'stdev': st.stdev(vals) if len(vals) > 1 else 0.0, 'cv_pct': (100.0 * (st.stdev(vals) if len(vals) > 1 else 0.0) / st.mean(vals)) if st.mean(vals) else 0.0}
def close(a, b, rel=1e-9, abs_=1e-9):
    try: return abs(float(a) - float(b)) <= max(abs_, rel * max(abs(float(a)), abs(float(b))))
    except Exception: return a == b
def boot_median_ci(ratios, seed):
    rng = random.Random(seed); n = len(ratios); vals = []
    for _ in range(10000): vals.append(st.median([ratios[rng.randrange(n)] for _ in range(n)]))
    return pct(vals, .025), pct(vals, .975)
def qoy_native_bytes(mrows, fmt):
    return sum(((int(r['height']) + 1) // 2) * ((int(r['width']) + 1) & ~1) * (5 if fmt == 'yuva' else 3) for r in mrows) if fmt in ('i420', 'yuva') else 0
# ---------- final runs + raw samples ----------
runs_path = RES / 'final_runs.json'
runs = {}; sample_data = {}; sizes_by_suite = {}; manifest_cache = {}
if runs_path.exists():
    runs_doc = json.loads(runs_path.read_text(encoding='utf-8')); runs = runs_doc.get('runs', {})
    out['metrics']['runs'] = sorted(runs)
else:
    out['missing'].append('results/final_runs.json')
for suite, cfg in runs.items():
    rp = ROOT / cfg['raw_csv']; sp = ROOT / cfg['sizes_csv']
    if not rp.exists(): out['missing'].append(cfg['raw_csv']); continue
    rr = rows(rp)
    manifest = rows(P / 'manifests' / cfg['manifest'], '\t'); manifest_cache[suite] = manifest
    raw_total = sum(int(r['raw_bytes']) for r in manifest); nitems = len(manifest)
    jobs = len(cfg['plugins']) * len(cfg['modes']) * len(cfg['ops'])
    ck(f'raw_rows[{suite}]', len(rr) == jobs * int(cfg['samples']), {'got': len(rr), 'want': jobs * int(cfg['samples'])})
    data = {}; order_by_round = {}; row_bad = []
    for r in rr:
        key = (r['label'], r['mode'], r['op'])
        rd = int(r['round']); data.setdefault(key, {})[rd] = r
        order_by_round.setdefault(rd, []).append(int(r['order']))
        try:
            total = int(r['total_bytes']); passes = int(r['passes']); rawb = int(r['raw_bytes_per_pass']); elapsed = int(r['elapsed_ns'])
            mb = float(r['mbps']); wantmb = total * 1000.0 / elapsed if elapsed else -1
            if not (passes > 0 and rawb == raw_total and int(r['items']) == nitems and total == passes * raw_total and elapsed > 0 and abs(mb - wantmb) <= 1e-6 * max(1.0, abs(wantmb)) and r['format'] == FMT_MAP[cfg['format']] and r['seed'] == str(cfg['seed']) and r['target_ms'] == str(cfg['target_ms']) and r['warmup_ms'] == str(cfg['warmup_ms']) and r['cpu'] == str(cfg.get('cpu', 6)) and int(r['hw_ok']) in (0, 1)):
                row_bad.append(r)
        except Exception as e: row_bad.append({'error': repr(e), **r})
    ck(f'raw_rows_sane[{suite}]', not row_bad, row_bad[:2])
    ck(f'raw_order_permutation[{suite}]', all(sorted(v) == list(range(jobs)) for v in order_by_round.values()))
    ck(f'raw_rounds_complete[{suite}]', all(set(v) == set(range(int(cfg['samples']))) for v in data.values()) and len(data) == jobs)
    ck(f'raw_jobs_match_config[{suite}]', set(data) == {(p, m, o) for p in cfg['plugins'] for m in cfg['modes'] for o in cfg['ops']})
    sample_data[suite] = data
    if sp.exists():
        ss = {}
        for r in rows(sp): ss[r['label']] = ss.get(r['label'], 0) + int(r['stream_bytes'])
        sizes_by_suite[suite] = ss
    else: out['missing'].append(cfg['sizes_csv'])
# ---------- recompute timing summary ----------
ts_path = RES / 'timing_summary.json'
if ts_path.exists():
    ts_rows = json.loads(ts_path.read_text(encoding='utf-8')); ts_index = {(r['suite'], r['label'], r['mode'], r['op']): r for r in ts_rows}
    mism = []; checked = 0
    for suite, cfg in runs.items():
        if suite not in sample_data: continue
        manifest = manifest_cache[suite]; raw_total = sum(int(r['raw_bytes']) for r in manifest)
        qoy_native = qoy_native_bytes(manifest, cfg['format'])
        for (label, mode, op), rounds in sorted(sample_data[suite].items()):
            rs = [rounds[k] for k in sorted(rounds)]
            mb = [float(r['mbps']) for r in rs]; sb = stat_block(mb)
            hw = [r for r in rs if int(r.get('hw_ok', '0')) == 1 and int(r['total_bytes']) > 0]
            layout_b = qoy_native if label == 'qoy_core' else raw_total
            ins = []; cyc = []; ghz = []
            for r in hw:
                passes = int(r['passes']); lb = passes * layout_b; ins.append(int(r['instructions']) / lb); cyc.append(int(r['cycles']) / lb); ghz.append(int(r['cycles']) / int(r['elapsed_ns']) if int(r['elapsed_ns']) > 0 else 0)
            want = dict(sb); want.update({'items': len(manifest), 'raw_bytes_per_pass': raw_total, 'layout_bytes_per_pass': layout_b,
                'layout_mbps': sb['median'] * layout_b / raw_total, 'instr_per_byte': st.median(ins) if ins else '', 'cycles_per_byte': st.median(cyc) if cyc else '', 'hw_samples': len(hw)})
            got = ts_index.get((suite, label, mode, op))
            checked += 1
            if not got: mism.append((suite, label, mode, op, 'missing summary row')); continue
            for k in list(sb.keys()) + ['items', 'raw_bytes_per_pass', 'layout_bytes_per_pass', 'layout_mbps', 'instr_per_byte', 'cycles_per_byte', 'hw_samples']:
                a, b = want[k], got.get(k)
                if isinstance(a, (int, float)) and isinstance(b, (int, float)):
                    if not close(a, b, 1e-7, 1e-7): mism.append((suite, label, mode, op, k, a, b))
                elif str(a) != str(b): mism.append((suite, label, mode, op, k, a, b))
    ck('timing_summary_recomputed', not mism and checked > 0, mism[:5]); out['metrics']['timing_rows_checked'] = checked
else: out['missing'].append('results/timing_summary.json')
# ---------- recompute pairwise ----------
pw_path = RES / 'pairwise.json'
if pw_path.exists():
    pw_rows = json.loads(pw_path.read_text(encoding='utf-8')); mism = []; checked = 0
    for rec in pw_rows:
        suite = rec['suite']; data = sample_data.get(suite, {})
        A = data.get((rec['a'], rec['a_mode'], rec['op'])); B = data.get((rec['b'], rec['b_mode'], rec['op']))
        if not A or not B: mism.append(('missing data', rec)); continue
        ks = sorted(set(A) & set(B)); a_mb = [float(A[k]['mbps']) for k in ks]; b_mb = [float(B[k]['mbps']) for k in ks]
        ratios = [x / y for x, y in zip(a_mb, b_mb)]; seed = int(hashlib.sha256(f"{suite}|{rec['op']}|{rec['a']}|{rec['a_mode']}|{rec['b']}|{rec['b_mode']}".encode()).hexdigest()[:8], 16)
        lo, hi = boot_median_ci(ratios, seed) if len(ratios) >= 2 else (ratios[0], ratios[0])
        want = {'rounds': len(ks), 'median_ratio': st.median(ratios), 'p10_ratio': pct(ratios, .10), 'p90_ratio': pct(ratios, .90), 'ci95_low': lo, 'ci95_high': hi, 'a_faster_rounds': sum(r > 1 for r in ratios), 'tie_rounds': sum(r == 1 for r in ratios), 'b_faster_rounds': sum(r < 1 for r in ratios), 'median_a_mbps': st.median(a_mb), 'median_b_mbps': st.median(b_mb)}
        checked += 1
        for k, v in want.items():
            if not close(v, rec.get(k), 1e-9, 1e-9): mism.append((suite, rec['op'], rec['a'], rec['b'], k, v, rec.get(k)))
    ck('pairwise_recomputed', not mism, mism[:5]); out['metrics']['pairwise_rows_checked'] = checked
else: out['missing'].append('results/pairwise.json')
# ---------- verify items / byte summary ----------
vi_path = RES / 'verify_items.csv'; vs_path = RES / 'verification_summary.json'
vitems = rows(vi_path) if vi_path.exists() else []
if not vitems: out['missing'].append('results/verify_items.csv')
if vitems:
    sets = sorted({r['set'] for r in vitems}); labels = sorted({r['label'] for r in vitems})
    out['metrics']['verify_sets'] = sets; out['metrics']['verify_labels'] = labels; out['metrics']['verify_rows'] = len(vitems)
    expected_group_items = {'rgba_full148': 148, 'yuva_full119': 119, 'i420_full320': 320, 'rgb_full59': 59, 'new4_rgba': 4, 'new4_i420': 4, 'new4_yuva': 4, 'bear_rgba': 1, 'bear_i420': 1, 'bear_yuva': 1}
    ck('verify_items_group_counts', all(sum(1 for r in vitems if r['set'] == g and r['label'] == 'qn_base') == n for g, n in expected_group_items.items()))
    ck('verify_items_labels', labels == sorted(['qn_base','qn_common','qn_pruned','qn_count','qn_nogap','qn_copy799_orig','qn_merged','qn798']), labels)
    by = {}
    for r in vitems: by[(r['set'], r['item'], r['label'])] = r
    exp = json.loads((RES / 'expected_full.json').read_text(encoding='utf-8'))
    main = {}
    for layout, fn in [('rgb','rgb_main.tsv'), ('rgba','rgba_main.tsv'), ('i420','i420_main.tsv'), ('yuva','yuva_main.tsv')]:
        main[layout] = {r['id'] for r in rows(ROOT / 'research/qoi-next/perf13/manifests' / fn, '\t')}
    eq_fail = []; rec_fail = []
    expkey_for = {'rgba_full148': 'rgba_full148', 'yuva_full119': 'yuva_full119', 'i420_full320': 'i420_full320', 'rgb_full59': 'rgb_full59', 'new4_rgba': 'rgba_full148'}
    for g in sets:
        ids = sorted({r['item'] for r in vitems if r['set'] == g})
        for iid in ids:
            B = by.get((g, iid, 'qn_base'))
            if not B: eq_fail.append((g, iid, 'base missing')); continue
            for lab in ['qn_common', 'qn_pruned', 'qn_count', 'qn_copy799_orig', 'qn_merged']:
                R = by.get((g, iid, lab))
                if not R or R['stream_bytes'] != B['stream_bytes'] or R['stream_sha256'] != B['stream_sha256']: eq_fail.append((g, iid, lab, '!= base'))
            N = by.get((g, iid, 'qn_nogap'))
            if g.endswith('_yuva') or g == 'yuva_full119':
                if not N or int(N['stream_bytes']) < int(B['stream_bytes']): eq_fail.append((g, iid, 'nogap < base'))
            else:
                if not N or N['stream_bytes'] != B['stream_bytes'] or N['stream_sha256'] != B['stream_sha256']: eq_fail.append((g, iid, 'nogap != base'))
            if not g.endswith('_rgba') and g != 'rgba_full148':
                R = by.get((g, iid, 'qn798'))
                if not R or R['stream_bytes'] != B['stream_bytes'] or R['stream_sha256'] != B['stream_sha256']: eq_fail.append((g, iid, '798 != base'))
            ek = expkey_for.get(g)
            if ek and iid in exp.get(ek, {}):
                e = exp[ek][iid]
                R798 = by.get((g, iid, 'qn798'))
                if not R798 or int(R798['stream_bytes']) != e['798_bytes'] or R798['stream_sha256'] != e['798_sha256']: rec_fail.append((g, iid, '798 expected'))
                if int(B['stream_bytes']) != e['copy799_bytes'] or B['stream_sha256'] != e['copy799_sha256']: rec_fail.append((g, iid, 'base expected copy799'))
                for lab in ['qn_copy799_orig', 'qn_merged', 'qn_common', 'qn_pruned', 'qn_count']:
                    R = by.get((g, iid, lab))
                    if not R or int(R['stream_bytes']) != e['copy799_bytes'] or R['stream_sha256'] != e['copy799_sha256']: rec_fail.append((g, iid, lab, 'expected copy799'))
    ck('verify_items_equalities', not eq_fail, eq_fail[:5])
    ck('verify_items_expected_hashes', not rec_fail, rec_fail[:5])
    # verification summary consistency
    if vs_path.exists():
        vs = json.loads(vs_path.read_text(encoding='utf-8'))
        ck('verify_summary_no_failures', not vs.get('failures'), vs.get('failures', [])[:3])
        g_fail = []
        for g in sets:
            for lab in labels:
                s = sum(int(r['stream_bytes']) for r in vitems if r['set'] == g and r['label'] == lab)
                got = vs.get('groups', {}).get(g, {}).get('labels', {}).get(lab, {}).get('stream_bytes')
                if got != s: g_fail.append((g, lab, s, got))
        ck('verify_summary_stream_bytes', not g_fail, g_fail[:5])
    else: out['missing'].append('results/verification_summary.json')
# byte summary independent recompute
bs_path = RES / 'byte_summary.json'
if vitems and bs_path.exists():
    bs = json.loads(bs_path.read_text(encoding='utf-8')); bs_idx = {(r['view'], r['comparison']): r for r in bs}
    by_set = {}
    for r in vitems:
        d = by_set.setdefault(r['set'], {'items': {}, 'labels': {}}); d['items'][r['item']] = int(r['raw_bytes']); d['labels'].setdefault(r['label'], {})[r['item']] = int(r['stream_bytes'])
    views = []
    def add(name, s, layout, subset=None):
        if s not in by_set: return
        d = by_set[s]; ids = set(d['items']) & (subset if subset is not None else set(d['items']))
        raw = sum(d['items'][i] for i in ids)
        def get(label):
            lm = d['labels'].get(label); return sum(lm[i] for i in ids) if lm and ids <= set(lm) else None
        views.append({'name': name, 'layout': layout, 'items': len(ids), 'raw_bytes': raw, 'get': get})
    add('rgba_full148', 'rgba_full148', 'rgba')
    add('rgba_full144', 'rgba_full148', 'rgba', set(by_set.get('rgba_full148', {'items': {}})['items']) - set(by_set.get('new4_rgba', {'items': {}})['items']))
    add('rgba_main7', 'rgba_full148', 'rgba', {i for i in main['rgba'] if i in by_set.get('rgba_full148', {'items': {}})['items']})
    add('yuva_full119', 'yuva_full119', 'yuva')
    add('yuva_main7', 'yuva_full119', 'yuva', {i for i in main['yuva'] if i in by_set.get('yuva_full119', {'items': {}})['items']})
    add('i420_full320', 'i420_full320', 'i420'); add('i420_main8', 'i420_full320', 'i420', {i for i in main['i420'] if i in by_set.get('i420_full320', {'items': {}})['items']})
    add('rgb_full59', 'rgb_full59', 'rgb')  # analyze.py drops rgb_main7 (not a subset of rgb_full59)
    for s, layout in [('new4_rgba','rgba'),('new4_i420','i420'),('new4_yuva','yuva'),('bear_rgba','rgba'),('bear_i420','i420'),('bear_yuva','yuva')]: add(s, s, layout)
    for layout in ('rgb','rgba','i420','yuva'):
        name = layout + '_strat'; lab = {}
        for su in (name, 'ref_' + name):
            for l, b in sizes_by_suite.get(su, {}).items(): lab[l] = b
        mrows = rows(P / 'manifests' / (name + '.tsv'), '\t')
        views.append({'name': name, 'layout': layout, 'items': len(mrows), 'raw_bytes': sum(int(r['raw_bytes']) for r in mrows), 'get': lambda label, lab=lab: lab.get(label)})
    mism = []
    for v in views:
        for tag, base_l, var_l in [('copy799_vs_798','qn798','qn_copy799_orig'), ('merged_vs_798','qn798','qn_merged')]:
            b = v['get'](base_l); a = v['get'](var_l)
            if b is None or a is None: continue
            rec = bs_idx.get((v['name'], tag))
            want = {'items': v['items'], 'raw_bytes': v['raw_bytes'], 'baseline_bytes': b, 'variant_bytes': a, 'delta_bytes': b - a, 'saved_pct': 100.0 * (b - a) / b if b else 0.0}
            if not rec: mism.append((v['name'], tag, 'missing')); continue
            for k, val in want.items():
                if not close(val, rec.get(k), 1e-9, 1e-9): mism.append((v['name'], tag, k, val, rec.get(k)))
        if v['layout'] in ('i420','yuva'):
            b = v['get']('qn_nogap'); a = v['get']('qn_base')
            if b is not None and a is not None:
                rec = bs_idx.get((v['name'], 'gap8_vs_nogap'))
                want = {'items': v['items'], 'raw_bytes': v['raw_bytes'], 'baseline_bytes': b, 'variant_bytes': a, 'delta_bytes': b - a, 'saved_pct': 100.0 * (b - a) / b if b else 0.0}
                if not rec: mism.append((v['name'], 'gap8_vs_nogap', 'missing')); continue
                for k, val in want.items():
                    if not close(val, rec.get(k), 1e-9, 1e-9): mism.append((v['name'], 'gap8_vs_nogap', k, val, rec.get(k)))
    ck('byte_summary_recomputed', not mism, mism[:5]); out['metrics']['byte_views'] = [v['name'] for v in views]
    key = {}
    for r in bs:
        if (r['comparison'] == 'copy799_vs_798' and r['view'] in ('rgba_full144','rgba_main7','rgba_full148')) or (r['comparison'] == 'gap8_vs_nogap' and r['view'] in ('yuva_full119','yuva_main7')):
            key[r['view'] + '|' + r['comparison']] = {'items': r['items'], 'baseline_bytes': r['baseline_bytes'], 'variant_bytes': r['variant_bytes'], 'delta_bytes': r['delta_bytes'], 'saved_pct': r['saved_pct']}
    out['metrics']['key_byte_savings'] = key
else: out['missing'].append('results/byte_summary.json') if vitems else None
# ---------- cross decode + gap8 summaries ----------
cd_path = RES / 'cross_decode_798.json'
if cd_path.exists():
    cd = json.loads(cd_path.read_text(encoding='utf-8'))
    ck('cross_decode_no_failures', not cd.get('failures'), cd.get('failures'))
    bad = []
    for g, gd in cd.get('groups', {}).items():
        if 'skipped' in gd: continue
        for lab, ld in gd.get('labels', {}).items():
            if ld.get('ok') != ld.get('total'): bad.append((g, lab, ld.get('ok'), ld.get('total')))
    ck('cross_decode_all_ok', not bad, bad[:5])
else: out['missing'].append('results/cross_decode_798.json')
gc_path = RES / 'gap8_counters.csv'; gs_path = RES / 'gap8_summary.json'
if gc_path.exists() and gs_path.exists():
    agg = {}
    for r in rows(gc_path):
        if r['label'] != 'qn_count': continue
        a = agg.setdefault(r['set'], {k: 0 for k in ('blocks','left_checks','left_skips','left_evals','up_checks','up_skips','up_evals','gap8_emits')})
        for k in a: a[k] += int(r[k])
    gs = {r['set']: r for r in json.loads(gs_path.read_text(encoding='utf-8'))}
    mism = []
    for s, a in agg.items():
        lc, uc = a['left_checks'], a['up_checks']; checks = lc + uc; skips = a['left_skips'] + a['up_skips']
        if a['left_checks'] != a['left_skips'] + a['left_evals'] or a['up_checks'] != a['up_skips'] + a['up_evals']: mism.append((s, 'partition'))
        got = gs.get(s)
        if not got: mism.append((s, 'missing')); continue
        for k, want in [('blocks', a['blocks']), ('checks', checks), ('skips', skips), ('evals', a['left_evals'] + a['up_evals']), ('gap8_emits', a['gap8_emits'])]:
            if int(got.get(k, -1)) != want: mism.append((s, k, want, got.get(k)))
    ck('gap8_summary_recomputed', not mism, mism[:5]); out['metrics']['gap8_sets'] = sorted(agg)
else: out['missing'].append('results/gap8_counters.csv or gap8_summary.json')
# ---------- environment/provenance presence ----------
tsv_path = RES / 'timing_sets_verify.json'
if tsv_path.exists():
    tsv = json.loads(tsv_path.read_text(encoding='utf-8'))
    ck('timing_sets_verify_no_failures', not tsv.get('failures'), tsv.get('failures'))
    ck('timing_sets_verify_all_rows_ok', bool(tsv.get('rows')) and all(int(r.get('ok', 0)) == 1 for r in tsv['rows']))
    ck('timing_sets_verify_row_count', len(tsv.get('rows', [])) == 23, len(tsv.get('rows', [])))
else: out['missing'].append('results/timing_sets_verify.json')
qcc_path = RES / 'qoy_channel_check.json'
if qcc_path.exists():
    qcc = json.loads(qcc_path.read_text(encoding='utf-8'))
    ck('qoy_channel_check_no_failures', not qcc.get('failures'), qcc.get('failures'))
    ck('qoy_channel_expectation', qcc.get('expected', {}).get('i420', {}).get('channels') == 3 and qcc.get('expected', {}).get('yuva', {}).get('channels') == 4)
    oknative = True
    for g, gd in qcc.get('groups', {}).items():
        for lab, ld in gd.get('labels', {}).items():
            if lab == 'qoy_core' and (ld.get('prepared_equals_native_block_formula') != ld.get('items') or ld.get('own_public_and_prealloc_ok') != ld.get('items')): oknative = False
            if lab == 'qoy_e2e' and (ld.get('prepared_equals_planar_raw') != ld.get('items') or ld.get('own_public_and_prealloc_ok') != ld.get('items')): oknative = False
    ck('qoy_channel_layout_checks', oknative)
    out['metrics']['qoy_channel'] = qcc.get('groups')
else: out['missing'].append('results/qoy_channel_check.json')
ukc_path = RES / 'upstream_known_check.json'
if ukc_path.exists():
    ukc = json.loads(ukc_path.read_text(encoding='utf-8'))
    ck('upstream_known_check', not ukc.get('failures') and bool(ukc.get('rows')) and all(int(r.get('match', 0)) == 1 for r in ukc['rows']), ukc.get('failures'))
else: out['missing'].append('results/upstream_known_check.json')
for f in ['environment.json', 'environment.md', 'derived_tables.md', 'metrics.json']:
    if not (RES / f).exists(): out['missing'].append('results/' + f)
if runs and len(runs) < 12: note('final_runs has %d suites (expected 12)' % len(runs))
out['passed'] = bool(out['checks']) and all(out['checks'].values()) and not out['missing']
VOUT.write_text(json.dumps(out, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
print(json.dumps({'checks': len(out['checks']), 'failed_checks': [k for k, v in out['checks'].items() if not v], 'missing': out['missing'], 'notes': out['notes'], 'key_byte_savings': out['metrics'].get('key_byte_savings'), 'passed': out['passed']}, ensure_ascii=False, indent=2))
