#!/usr/bin/env python3
"""Summarize perf14 raw samples, paired bootstrap contrasts, verification byte deltas and gap8 counters."""
import csv, hashlib, json, math, random, statistics as st, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
P = ROOT / 'research/qoi-next/perf14'
RES = P / 'results'
RAW = RES / 'raw_samples'
SIZES = RES / 'stream_sizes'
BOOT = 10000

def rows(path, delimiter=','):
    with open(path, encoding='utf-8-sig', newline='') as f:
        return list(csv.DictReader(f, delimiter=delimiter))

def pct(vals, p):
    a = sorted(vals)
    if len(a) == 1: return a[0]
    x = (len(a) - 1) * p; lo = int(math.floor(x)); hi = int(math.ceil(x))
    if lo == hi: return a[lo]
    return a[lo] + (a[hi] - a[lo]) * (x - lo)

def stat_block(vals):
    if not vals: return {}
    return {'n': len(vals), 'median': st.median(vals), 'p10': pct(vals, .10), 'p90': pct(vals, .90),
            'min': min(vals), 'max': max(vals), 'mean': st.mean(vals),
            'stdev': st.stdev(vals) if len(vals) > 1 else 0.0,
            'cv_pct': (100.0 * (st.stdev(vals) if len(vals) > 1 else 0.0) / st.mean(vals)) if st.mean(vals) else 0.0}

def boot_median_ci(ratios, seed):
    rng = random.Random(seed)
    n = len(ratios); out = []
    for _ in range(BOOT):
        out.append(st.median([ratios[rng.randrange(n)] for _ in range(n)]))
    return pct(out, .025), pct(out, .975)

def qoy_native_bytes(manifest_rows, fmt):
    return sum(((int(r['height']) + 1) // 2) * ((int(r['width']) + 1) & ~1) * (5 if fmt == 'yuva' else 3)
               for r in manifest_rows) if fmt in ('i420', 'yuva') else 0

def write_csv(path, rows, fields):
    with open(path, 'w', encoding='utf-8', newline='\n') as f:
        w = csv.DictWriter(f, fieldnames=fields, extrasaction='ignore'); w.writeheader(); w.writerows(rows)

def build_views(vitems, sizes_by_suite):
    """Return (name, layout, items, raw_bytes, get_label_bytes) for full/strat byte views."""
    by_set = {}
    for r in vitems:
        s = r['set']; iid = r['item']
        d = by_set.setdefault(s, {'items': {}, 'labels': {}})
        d['items'][iid] = {'raw': int(r['raw_bytes'])}
        d['labels'].setdefault(r['label'], {})[iid] = int(r['stream_bytes'])
    main_dir = ROOT / 'research/qoi-next/perf13/manifests'
    main_ids = {}
    for layout, fn in [('rgb', 'rgb_main.tsv'), ('rgba', 'rgba_main.tsv'), ('i420', 'i420_main.tsv'), ('yuva', 'yuva_main.tsv')]:
        main_ids[layout] = {r['id'] for r in rows(main_dir / fn, '\t')}
    views = []
    def add_verify_view(name, set_name, layout, subset=None):
        if set_name not in by_set: return
        d = by_set[set_name]; ids = set(d['items'])
        if subset is not None: ids &= subset
        raw = sum(d['items'][i]['raw'] for i in ids)
        def get(label):
            lm = d['labels'].get(label)
            if lm is None or not ids <= set(lm): return None
            return sum(lm[i] for i in ids)
        views.append({'name': name, 'layout': layout, 'items': len(ids), 'raw_bytes': raw, 'get': get})
    add_verify_view('rgba_full148', 'rgba_full148', 'rgba')
    add_verify_view('rgba_full144', 'rgba_full148', 'rgba', set(by_set.get('rgba_full148', {'items': {}})['items']) - set(by_set.get('new4_rgba', {'items': {}})['items']))
    add_verify_view('rgba_main7', 'rgba_full148', 'rgba', main_ids['rgba'])
    add_verify_view('yuva_full119', 'yuva_full119', 'yuva')
    add_verify_view('yuva_main7', 'yuva_full119', 'yuva', main_ids['yuva'])
    add_verify_view('i420_full320', 'i420_full320', 'i420')
    add_verify_view('i420_main8', 'i420_full320', 'i420', main_ids['i420'])
    add_verify_view('rgb_full59', 'rgb_full59', 'rgb')
    # perf13 rgb_main7 ids are not a subset of rgb_full59 (only 1 overlaps), so no rgb_main7 view.
    for s, layout in [('new4_rgba', 'rgba'), ('new4_i420', 'i420'), ('new4_yuva', 'yuva'),
                      ('bear_rgba', 'rgba'), ('bear_i420', 'i420'), ('bear_yuva', 'yuva')]:
        add_verify_view(s, s, layout)
    for layout in ('rgb', 'rgba', 'i420', 'yuva'):
        name = layout + '_strat'
        lab = {}
        for su in (name, 'ref_' + name):
            for l, b in sizes_by_suite.get(su, {}).items(): lab[l] = b
        mrows = rows(P / 'manifests' / (name + '.tsv'), '\t')
        raw = sum(int(r['raw_bytes']) for r in mrows)
        views.append({'name': name, 'layout': layout, 'items': len(mrows), 'raw_bytes': raw, 'get': lambda label, lab=lab: lab.get(label)})
    return views

def byte_summary(vitems, sizes_by_suite):
    views = build_views(vitems, sizes_by_suite)
    out = []
    for v in views:
        for tag, base_l, var_l in [('copy799_vs_798', 'qn798', 'qn_copy799_orig'),
                                   ('merged_vs_798', 'qn798', 'qn_merged')]:
            b = v['get'](base_l); a = v['get'](var_l)
            if b is None or a is None: continue
            out.append({'view': v['name'], 'layout': v['layout'], 'items': v['items'], 'raw_bytes': v['raw_bytes'],
                        'comparison': tag, 'baseline_label': base_l, 'baseline_bytes': b,
                        'variant_label': var_l, 'variant_bytes': a, 'delta_bytes': b - a,
                        'saved_pct': (100.0 * (b - a) / b) if b else 0.0})
        if v['layout'] in ('i420', 'yuva'):
            b = v['get']('qn_nogap'); a = v['get']('qn_base')
            if b is not None and a is not None:
                out.append({'view': v['name'], 'layout': v['layout'], 'items': v['items'], 'raw_bytes': v['raw_bytes'],
                            'comparison': 'gap8_vs_nogap', 'baseline_label': 'qn_nogap', 'baseline_bytes': b,
                            'variant_label': 'qn_base', 'variant_bytes': a, 'delta_bytes': b - a,
                            'saved_pct': (100.0 * (b - a) / b) if b else 0.0})
    return out

def main():
    runs_path = RES / 'final_runs.json'
    if not runs_path.exists():
        print('missing final_runs.json; run run_final.py after GO', file=sys.stderr); return 2
    runs_doc = json.loads(runs_path.read_text(encoding='utf-8'))
    runs = runs_doc.get('runs', {})
    env = runs_doc.get('environment', {})
    sample_data = {}; sizes_by_suite = {}; summary = []
    for suite, cfg in runs.items():
        raw_path = ROOT / cfg['raw_csv']
        if not raw_path.exists(): continue
        rr = rows(raw_path)
        data = {}
        for r in rr:
            data.setdefault((r['label'], r['mode'], r['op']), {})[int(r['round'])] = r
        sample_data[suite] = data
        sizepath = ROOT / cfg['sizes_csv']
        ss = {}
        if sizepath.exists():
            for r in rows(sizepath): ss[r['label']] = ss.get(r['label'], 0) + int(r['stream_bytes'])
        sizes_by_suite[suite] = ss
        manifest_rows = rows(P / 'manifests' / cfg['manifest'], '\t')
        qoy_native = qoy_native_bytes(manifest_rows, cfg['format'])
        for (label, mode, op), rounds in sorted(data.items()):
            rs = [rounds[k] for k in sorted(rounds)]
            mb = [float(r['mbps']) for r in rs]
            sb = stat_block(mb)
            hw = [r for r in rs if int(r.get('hw_ok', '0')) == 1 and int(r['total_bytes']) > 0]
            raw_b = int(rs[0]['raw_bytes_per_pass']); items = int(rs[0]['items'])
            layout_b = qoy_native if label == 'qoy_core' else raw_b
            ins, cyc, ghz = [], [], []
            for r in hw:
                passes = int(r['passes']); lb = passes * layout_b
                if lb <= 0: continue
                ins.append(int(r['instructions']) / lb)
                cyc.append(int(r['cycles']) / lb)
                if int(r['elapsed_ns']) > 0: ghz.append(int(r['cycles']) / int(r['elapsed_ns']))
            sb.update({'suite': suite, 'format': cfg['format'], 'kind': cfg['kind'], 'label': label, 'mode': mode, 'op': op,
                       'raw_bytes_per_pass': raw_b, 'layout_bytes_per_pass': layout_b, 'items': items,
                       'stream_bytes': ss.get(label, ''),
                       'layout_mbps': sb['median'] * layout_b / raw_b if raw_b else '',
                       'stream_over_raw_pct': (100.0 * ss[label] / raw_b) if (label in ss and raw_b) else '',
                       'instr_per_byte': st.median(ins) if ins else '', 'cycles_per_byte': st.median(cyc) if cyc else '',
                       'cycles_per_byte_p10': pct(cyc, .10) if cyc else '', 'cycles_per_byte_p90': pct(cyc, .90) if cyc else '',
                       'ghz_equiv_cycles_per_ns': st.median(ghz) if ghz else '', 'hw_samples': len(hw)})
            summary.append(sb)
    fields = ['suite', 'format', 'kind', 'label', 'mode', 'op', 'raw_bytes_per_pass', 'layout_bytes_per_pass', 'items',
              'stream_bytes', 'stream_over_raw_pct', 'n', 'median', 'layout_mbps', 'p10', 'p90', 'min', 'max', 'mean',
              'stdev', 'cv_pct', 'instr_per_byte', 'cycles_per_byte', 'cycles_per_byte_p10', 'cycles_per_byte_p90',
              'ghz_equiv_cycles_per_ns', 'hw_samples']
    write_csv(RES / 'timing_summary.csv', summary, fields)
    (RES / 'timing_summary.json').write_text(json.dumps(summary, ensure_ascii=False, indent=1) + '\n', encoding='utf-8')

    # Paired contrasts: same round, ratio A/B of raw-normalized MB/s; >1 means A faster.
    pair_rows = []; seen = set()
    def add_contrast(suite, op, al, am, bl, bm):
        key = (suite, op, al, am, bl, bm)
        if key in seen: return
        d = sample_data.get(suite, {})
        A = d.get((al, am, op)); B = d.get((bl, bm, op))
        if not A or not B: return
        ks = sorted(set(A) & set(B))
        if len(ks) < 2: return
        seen.add(key)
        a_mb = [float(A[k]['mbps']) for k in ks]; b_mb = [float(B[k]['mbps']) for k in ks]
        ratios = [x / y for x, y in zip(a_mb, b_mb)]
        seed = int(hashlib.sha256(f'{suite}|{op}|{al}|{am}|{bl}|{bm}'.encode()).hexdigest()[:8], 16)
        lo, hi = boot_median_ci(ratios, seed)
        wins = sum(r > 1 for r in ratios); ties = sum(r == 1 for r in ratios); losses = sum(r < 1 for r in ratios)
        pair_rows.append({'suite': suite, 'format': runs[suite]['format'], 'kind': runs[suite]['kind'], 'op': op,
                          'a': al, 'a_mode': am, 'b': bl, 'b_mode': bm, 'rounds': len(ks),
                          'median_ratio': st.median(ratios), 'p10_ratio': pct(ratios, .10), 'p90_ratio': pct(ratios, .90),
                          'ci95_low': lo, 'ci95_high': hi, 'a_faster_rounds': wins, 'tie_rounds': ties, 'b_faster_rounds': losses,
                          'median_a_mbps': st.median(a_mb), 'median_b_mbps': st.median(b_mb)})
    pairs_fixed = [('qn_common', 'qn_base'), ('qn_pruned', 'qn_base'), ('qn_pruned', 'qn_common'),
                   ('qn_nogap', 'qn_pruned'), ('qn_nogap', 'qn_base'), ('qoy_core', 'qoy_e2e')]
    pairs_ref = [('qn_copy799_orig', 'qn798'), ('qn_merged', 'qn798'), ('qn_merged', 'qn_copy799_orig'),
                 ('qn_base', 'qn798'), ('qn_base', 'qn_copy799_orig'), ('qn_base', 'qn_merged'),
                 ('qn_pruned', 'qn798'), ('qn_pruned', 'qn_copy799_orig'), ('qn_pruned', 'qn_merged')]
    for suite, cfg in runs.items():
        if suite not in sample_data: continue
        labels = cfg['plugins']
        modes = cfg.get('modes', ['public', 'prealloc'])
        ops = cfg.get('ops', ['encode', 'decode'])
        for op in ops:
            for mode in modes:
                def has(l): return (l, mode, op) in sample_data[suite]
                for al, bl in pairs_fixed + pairs_ref:
                    if has(al) and has(bl): add_contrast(suite, op, al, mode, bl, mode)
                for up in ('qoi_c', 'lz4_fast', 'qoy_core', 'qoy_e2e'):
                    for bl in ('qn_pruned', 'qn_base'):
                        if has(up) and has(bl): add_contrast(suite, op, up, mode, bl, mode)
            for label in labels:
                if (label, 'prealloc', op) in sample_data[suite] and (label, 'public', op) in sample_data[suite]:
                    add_contrast(suite, op, label, 'prealloc', label, 'public')
    pf = ['suite', 'format', 'kind', 'op', 'a', 'a_mode', 'b', 'b_mode', 'rounds', 'median_ratio', 'p10_ratio', 'p90_ratio',
          'ci95_low', 'ci95_high', 'a_faster_rounds', 'tie_rounds', 'b_faster_rounds', 'median_a_mbps', 'median_b_mbps']
    write_csv(RES / 'pairwise.csv', pair_rows, pf)
    (RES / 'pairwise.json').write_text(json.dumps(pair_rows, ensure_ascii=False, indent=1) + '\n', encoding='utf-8')

    # Gap8 counter aggregation (counting build only; unaffected by timing).
    gap_rows = []
    gp = RES / 'gap8_counters.csv'
    if gp.exists():
        agg = {}
        for r in rows(gp):
            if r['label'] != 'qn_count': continue
            k = r['set']; a = agg.setdefault(k, {k2: 0 for k2 in ('blocks','left_checks','left_skips','left_evals','up_checks','up_skips','up_evals','gap8_emits')})
            for k2 in a: a[k2] += int(r[k2])
        for k, a in sorted(agg.items()):
            lc, uc = a['left_checks'], a['up_checks']
            checks = lc + uc; skips = a['left_skips'] + a['up_skips']
            row = {'set': k, **a, 'checks': checks, 'skips': skips, 'evals': a['left_evals'] + a['up_evals'],
                   'skip_rate_pct': 100.0 * skips / checks if checks else 0.0,
                   'left_skip_rate_pct': 100.0 * a['left_skips'] / lc if lc else 0.0,
                   'up_skip_rate_pct': 100.0 * a['up_skips'] / uc if uc else 0.0}
            if a['left_checks'] != a['left_skips'] + a['left_evals'] or a['up_checks'] != a['up_skips'] + a['up_evals']:
                row['invalid'] = True
            gap_rows.append(row)
        if gap_rows:
            write_csv(RES / 'gap8_summary.csv', gap_rows, list(gap_rows[0].keys()))
            (RES / 'gap8_summary.json').write_text(json.dumps(gap_rows, ensure_ascii=False, indent=1) + '\n', encoding='utf-8')

    # Stream byte savings/equality from verification dumps or timing stream sizes.
    vitems_path = RES / 'verify_items.csv'
    vitems = rows(vitems_path) if vitems_path.exists() else []
    byte_rows = byte_summary(vitems, sizes_by_suite) if vitems else []
    if byte_rows:
        bf = ['view', 'layout', 'items', 'raw_bytes', 'comparison', 'baseline_label', 'baseline_bytes',
              'variant_label', 'variant_bytes', 'delta_bytes', 'saved_pct']
        write_csv(RES / 'byte_summary.csv', byte_rows, bf)
        (RES / 'byte_summary.json').write_text(json.dumps(byte_rows, ensure_ascii=False, indent=1) + '\n', encoding='utf-8')

    def fmt(x, nd=2): return f'{x:.{nd}f}' if isinstance(x, (int, float)) else str(x)
    lines = ['# perf14 derived timing tables', '',
             '- `MB/s` = raw bytes / 1e6 s (same raw denominator for every plugin).',
             '- `layout MB/s` = actual codec input/output layout bytes / 1e6 s; differs from raw MB/s only for `qoy_core` (native block layout).',
             '- `instr/B`, `cycles/B` are per layout byte (layout_bytes_per_pass * passes); hardware counters exclude kernel/hv.',
             '', '## Throughput summary', '',
             '| suite | op | label | mode | raw MB/s | layout MB/s | p10–p90 | CV% | stream B | instr/B | cycles/B | hw n |',
             '|---|---|---|---|---:|---:|---|---:|---:|---:|---:|---:|']
    for r in summary:
        hw_i = fmt(r['instr_per_byte'], 3) if r['instr_per_byte'] != '' else '—'
        hw_c = fmt(r['cycles_per_byte'], 3) if r['cycles_per_byte'] != '' else '—'
        lines.append(f"| {r['suite']} | {r['op']} | {r['label']} | {r['mode']} | {r['median']:.2f} | {r['layout_mbps']:.2f} | {r['p10']:.2f}–{r['p90']:.2f} | {r['cv_pct']:.2f} | {r['stream_bytes']} | {hw_i} | {hw_c} | {r['hw_samples']} |")
    lines += ['', '## Paired contrasts (same-round raw-MB/s ratio A/B; >1 means A faster)', '',
              '| suite | op | A (mode) | B (mode) | rounds | median ratio | p10–p90 | bootstrap 95% CI | A/B/tie rounds | A MB/s | B MB/s |',
              '|---|---|---|---|---:|---:|---|---|---|---:|---:|']
    for r in pair_rows:
        lines.append(f"| {r['suite']} | {r['op']} | {r['a']} ({r['a_mode']}) | {r['b']} ({r['b_mode']}) | {r['rounds']} | {r['median_ratio']:.4f} | {r['p10_ratio']:.4f}–{r['p90_ratio']:.4f} | {r['ci95_low']:.4f}–{r['ci95_high']:.4f} | {r['a_faster_rounds']}/{r['b_faster_rounds']}/{r['tie_rounds']} | {r['median_a_mbps']:.2f} | {r['median_b_mbps']:.2f} |")
    if byte_rows:
        lines += ['', '## Stream byte changes (baseline_bytes - variant_bytes; saved_pct relative to baseline)', '',
                  '| view | items | raw B | comparison | baseline | baseline B | variant | variant B | delta B | saved % |',
                  '|---|---:|---:|---|---|---:|---|---:|---:|---:|']
        for r in byte_rows:
            lines.append(f"| {r['view']} | {r['items']} | {r['raw_bytes']} | {r['comparison']} | {r['baseline_label']} | {r['baseline_bytes']} | {r['variant_label']} | {r['variant_bytes']} | {r['delta_bytes']} | {r['saved_pct']:.4f} |")
    if gap_rows:
        lines += ['', '## Gap8 lower-bound pruning counters (counting-only build, encode)', '',
                  '| set | blocks | checks | skips | skip% | left skip% | up skip% | gap8 emits | invalid |',
                  '|---|---:|---:|---:|---:|---:|---:|---:|---|']
        for r in gap_rows:
            lines.append(f"| {r['set']} | {r['blocks']} | {r['checks']} | {r['skips']} | {r['skip_rate_pct']:.2f} | {r['left_skip_rate_pct']:.2f} | {r['up_skip_rate_pct']:.2f} | {r['gap8_emits']} | {r.get('invalid', False)} |")
    (RES / 'derived_tables.md').write_text('\n'.join(lines) + '\n', encoding='utf-8')
    (RES / 'metrics.json').write_text(json.dumps({'summary': summary, 'pairwise': pair_rows, 'gap8': gap_rows,
                                                   'byte_summary': byte_rows, 'environment': env}, ensure_ascii=False, indent=1) + '\n', encoding='utf-8')
    print(f'summary rows={len(summary)} contrasts={len(pair_rows)} byte rows={len(byte_rows)} gap8 sets={len(gap_rows)}')
    return 0

if __name__ == '__main__':
    sys.exit(main())