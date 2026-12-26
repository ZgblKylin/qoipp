#!/usr/bin/env python3
"""Independent results audit for yuva11 (QNC2 0x15 ROW RUN + gap8).

Re-decodes every actual stream with the pure-Python decoder, rehashes inputs and
streams, and checks all report totals, losses and estimate-only ablations.
"""
import concurrent.futures as cf
import csv
import hashlib
import json
import os
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
sys.dont_write_bytecode = True
sys.path.insert(0, HERE)
import yuva11_py as Y  # noqa: E402

OLD45_TARGET = dict(n=45, wins=41, losses=4, total_bytes=14249964)
MAIN61_TARGET = dict(n=61, wins=53, losses=8, total_bytes=7409028, qoy4_total=7559906)
SUP13_TARGET = dict(n=13, wins=12, losses=1, total_bytes=192095, qoy4_total=269901)
ALL_TARGET = dict(n=119, wins=106, losses=13, total_bytes=21851087, qoy4_total=27562904)
LOSSES = {
    'real_icon_ignore': 103, 'real_icon_ribbon': 1982, 'real_icon_family': 3849,
    'syn_icon_antialiased': 4770, 'r10a31': 13, 'r10a33': 410, 'r10a37': 362,
    'r10a41': 631, 'r10a42': 167, 'r10a44': 271, 'r10a52': 998, 'r10a54': 267,
    'r10u07': 293,
}


def rel(p):
    return os.path.relpath(p, ROOT).replace(os.sep, '/')


def subset_of(group):
    if group == 'old45':
        return 'old45'
    if group == 'new_sysui_fresh':
        return 'supplement13'
    return 'main61'


def sha256_file(path):
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        for b in iter(lambda: f.read(1 << 20), b''):
            h.update(b)
    return h.hexdigest()


def audit_one(job):
    idx, item, stream_path, raw_path, row = job
    res = {'idx': idx, 'item': item, 'ok': True, 'error': ''}
    try:
        with open(stream_path, 'rb') as f:
            stream = f.read()
        with open(raw_path, 'rb') as f:
            raw = f.read()
        d = Y.decode(stream)
        st = d['stats']
        checks = []
        if d['raw'] != raw:
            checks.append('python raw mismatch')
        if len(stream) != int(row['total_bytes']):
            checks.append('stream length != comparison total_bytes')
        if d['payload_bits'] != int(row['payload_bits']):
            checks.append('payload_bits mismatch')
        checks.extend([
            ('coded_rows', st['coded_rows'], int(row['coded_rows'])),
            ('const_rows', st['const_rows'], int(row['const_rows'])),
            ('repeat_rows', st['repeat_rows'], int(row['repeat_rows'])),
            ('const_runs', st['const_runs'], int(row['const_runs'])),
            ('repeat_runs', st['repeat_runs'], int(row['repeat_runs'])),
            ('gap8_blocks', st['gap8_blocks'], int(row['gap8_blocks'])),
            ('gap8_full_blocks', st['gap8_full_blocks'], int(row['gap8_full_blocks'])),
            ('gap8_tail_blocks', st['gap8_tail_blocks'], int(row['gap8_tail_blocks'])),
            ('gap8_left_blocks', st['gap8_left_blocks'], int(row['gap8_left_blocks'])),
            ('gap8_up_blocks', st['gap8_up_blocks'], int(row['gap8_up_blocks'])),
            ('gap8_nonzero_samples', st['gap8_nonzero_samples'], int(row['gap8_nonzero_samples'])),
        ])
        for name, got, want in checks:
            if isinstance(name, str) and isinstance(got, str):
                res['error'] += name + '; '
            elif got != want:
                res['error'] += '%s python=%r csv=%r; ' % (name, got, want)
        if res['error']:
            checks = None
        res.update({
            'ok': checks is not None,
            'error': res['error'],
            'python_payload_bits': d['payload_bits'],
            'python_payload_bytes': d['payload_bytes'],
            'python_gap8_blocks': st['gap8_blocks'],
            'python_gap8_full_blocks': st['gap8_full_blocks'],
            'python_gap8_tail_blocks': st['gap8_tail_blocks'],
            'python_gap8_left_blocks': st['gap8_left_blocks'],
            'python_gap8_up_blocks': st['gap8_up_blocks'],
            'python_gap8_nonzero_samples': st['gap8_nonzero_samples'],
            'python_raw_equal': d['raw'] == raw,
            'raw_sha256': hashlib.sha256(raw).hexdigest(),
            'stream_sha256': hashlib.sha256(stream).hexdigest(),
        })
    except Exception as e:  # noqa: BLE001
        res['ok'] = False
        res['error'] = '%s: %s' % (type(e).__name__, e)
    return res


def main():
    t0 = time.time()
    rate_path = os.path.join(ROOT, 'bin/qoi-next-research/review-rate10/rate.csv')
    comp_path = os.path.join(ROOT, 'research/qoi-next/yuva11/results/comparison.csv')
    alpha_path = os.path.join(ROOT, 'research/qoi-next/alpha9/items_alpha9.tsv')
    with open(rate_path, newline='', encoding='utf-8') as f:
        rate_rows = list(csv.DictReader(f))
    with open(comp_path, newline='', encoding='utf-8') as f:
        cmp_rows = list(csv.DictReader(f))
    with open(alpha_path, newline='', encoding='utf-8') as f:
        alpha = {r['id']: r for r in csv.DictReader(f, delimiter='\t')}
    errors = []
    if len(rate_rows) != 119 or len(cmp_rows) != 119:
        errors.append('row count rate=%d comparison=%d' % (len(rate_rows), len(cmp_rows)))
    rate_by_item = {r['item']: r for r in rate_rows}
    if {r['item'] for r in cmp_rows} != set(rate_by_item):
        errors.append('item set differs between rate.csv and comparison.csv')
    raw_paths = {}
    for r in rate_rows:
        item = r['item']; grp = r['group']
        if grp == 'old45':
            raw_paths[item] = os.path.join(ROOT, alpha[item]['yuva420p'])
        else:
            raw_paths[item] = os.path.join(ROOT, 'bin/qoi-next-research/build-round10-newdata/raw', item, 'yuva420p.raw')

    subset_rows = {'old45': [], 'main61': [], 'supplement13': []}
    jobs = []
    for i, row in enumerate(cmp_rows):
        item = row['item']
        rr = rate_by_item[item]
        grp = rr['group']
        sub = subset_of(grp)
        if row['subset'] != sub or row['rate_group'] != grp:
            errors.append(item + ': subset/rate_group mismatch')
        if (int(row['width']), int(row['height'])) != (int(rr['w']), int(rr['h'])):
            errors.append(item + ': dimensions mismatch vs rate.csv')
        total = int(row['total_bytes']); rate = int(rr['all_gap8']); qoy = int(rr['qoy4'])
        if total != rate or int(row['rate_all_gap8']) != rate or int(row['delta_vs_rate']) != 0:
            errors.append(item + ': actual bytes != rate.csv all_gap8')
        if qoy != int(row['qoy4_bytes']) or int(row['delta_vs_qoy4']) != total - qoy:
            errors.append(item + ': qoy4/delta column mismatch')
        win = total < qoy
        if int(row['win_vs_qoy4']) != int(win):
            errors.append(item + ': win flag mismatch')
        if row['encode_status'] != 'OK' or row['decode_status'] != 'OK' or row['roundtrip_equal'] != '1':
            errors.append(item + ': roundtrip status not OK')
        subset_rows[sub].append((total, qoy, rate))
        stream_path = os.path.join(ROOT, row['stream_path'])
        jobs.append((i, item, stream_path, raw_paths[item], row))

    no_gap8 = sorted(r['item'] for r in cmp_rows if int(r['gap8_blocks']) == 0)
    if no_gap8 != ['syn_flat_semitransparent', 'syn_flat_transparent']:
        errors.append('unexpected items with zero gap8 blocks: %r' % (no_gap8,))

    # Structural totals from the actual comparison CSV.
    subsets = {}
    for name, target in (('old45', OLD45_TARGET), ('main61', MAIN61_TARGET), ('supplement13', SUP13_TARGET)):
        rs = subset_rows[name]
        d = dict(n=len(rs), wins=sum(t < q for t, q, _ in rs), losses=sum(t >= q for t, q, _ in rs),
                 ties=sum(t == q for t, q, _ in rs), total_bytes=sum(t for t, _, _ in rs),
                 qoy4_total=sum(q for _, q, _ in rs), rate_total=sum(r for _, _, r in rs))
        d['delta_vs_qoy4'] = d['total_bytes'] - d['qoy4_total']
        d['delta_vs_rate_all_gap8'] = d['total_bytes'] - d['rate_total']
        for k, v in target.items():
            if d.get(k) != v:
                errors.append('%s target %s: got %r want %r' % (name, k, d.get(k), v))
        subsets[name] = d
    all_d = dict(n=len(cmp_rows), wins=sum(t < q for v in subset_rows.values() for t, q, _ in v),
                 losses=sum(t >= q for v in subset_rows.values() for t, q, _ in v),
                 ties=sum(t == q for v in subset_rows.values() for t, q, _ in v),
                 total_bytes=sum(t for v in subset_rows.values() for t, _, _ in v),
                 qoy4_total=sum(q for v in subset_rows.values() for _, q, _ in v),
                 rate_total=sum(r for v in subset_rows.values() for _, _, r in v))
    all_d['delta_vs_qoy4'] = all_d['total_bytes'] - all_d['qoy4_total']
    all_d['delta_vs_rate_all_gap8'] = all_d['total_bytes'] - all_d['rate_total']
    for k, v in ALL_TARGET.items():
        if all_d.get(k) != v:
            errors.append('all target %s: got %r want %r' % (k, all_d.get(k), v))

    failures = []
    for row in cmp_rows:
        total = int(row['total_bytes']); qoy = int(row['qoy4_bytes'])
        if total >= qoy:
            failures.append({'item': row['item'], 'subset': row['subset'], 'actual_bytes': total,
                             'qoy4_bytes': qoy, 'delta': total - qoy})
    failures.sort(key=lambda x: x['delta'])
    got_losses = {x['item']: x['delta'] for x in failures}
    if got_losses != LOSSES:
        errors.append('loss decomposition mismatch: %r' % got_losses)
    for x in failures:
        if x['delta'] <= 0:
            errors.append('loss with nonpositive delta: ' + x['item'])

    # All_gap8 versus estimate-only ablations, computed from rate.csv.
    abl = {}
    for col in ('all_gap8', 'all_packed', 'all_hybrid', 'A_gap8'):
        vals = []
        for r in rate_rows:
            sub = subset_of(r['group'])
            t = int(r[col]); q = int(r['qoy4'])
            vals.append((sub, t, q))
        d = {'estimated_total_bytes': sum(t for _, t, _ in vals),
             'wins': sum(t < q for _, t, q in vals),
             'losses': sum(t >= q for _, t, q in vals)}
        for name in ('old45', 'main61', 'supplement13'):
            d[name + '_wins'] = sum(t < q for s, t, q in vals if s == name)
        d['note'] = 'estimate from rate.csv; packed/hybrid not implemented as streams' if col != 'all_gap8' else 'estimate; actual streams match it exactly'
        abl[col] = d
    expected_abl = {
        'all_packed': (21595798, 105, 41, 54, 10),
        'all_hybrid': (21701314, 106, 41, 55, 10),
        'all_gap8': (21851087, 106, 41, 53, 12),
        'A_gap8': (22162194, 70, 41, 18, 11),
    }
    for col, exp in expected_abl.items():
        d = abl[col]
        got = (d['estimated_total_bytes'], d['wins'], d['old45_wins'], d['main61_wins'], d['supplement13_wins'])
        if got != exp:
            errors.append('ablation %s mismatch got %r want %r' % (col, got, exp))

    # Actual 0x15 vs actual round10 0x0D bytes.
    rr_total = sum(int(r['round10_rowrun_bytes']) for r in cmp_rows)
    rr_better = sum(int(r['total_bytes']) < int(r['round10_rowrun_bytes']) for r in cmp_rows)
    rr_equal = sum(int(r['total_bytes']) == int(r['round10_rowrun_bytes']) for r in cmp_rows)
    rr_worse = sum(int(r['total_bytes']) > int(r['round10_rowrun_bytes']) for r in cmp_rows)
    if (rr_total, rr_better, rr_equal, rr_worse) != (22324999, 116, 3, 0):
        errors.append('round10 rowrun comparison mismatch: %r' % ((rr_total, rr_better, rr_equal, rr_worse),))

    # Independent pure-Python decode-back of every actual stream.
    workers = min(12, os.cpu_count() or 1)
    audit = []
    with cf.ProcessPoolExecutor(max_workers=workers) as ex:
        for res in ex.map(audit_one, jobs, chunksize=1):
            audit.append(res)
            if not res['ok']:
                errors.append(res['item'] + ': ' + res['error'])
    audit.sort(key=lambda x: x['idx'])
    py_ok = sum(1 for a in audit if a['ok'])
    # Cross-check worker hashes against comparison.csv and write SHA manifests.
    streams_manifest = []
    raw_manifest = []
    for a in audit:
        row = cmp_rows[a['idx']]
        if a.get('stream_sha256') != row['stream_sha256']:
            errors.append(a['item'] + ': stream sha mismatch')
        if a.get('raw_sha256') != row['raw_sha256']:
            errors.append(a['item'] + ': raw sha mismatch')
        if a['ok']:
            streams_manifest.append((a['stream_sha256'], row['stream_path']))
            raw_manifest.append((a['raw_sha256'], rel(raw_paths[a['item']])))
    results_dir = os.path.join(ROOT, 'research/qoi-next/yuva11/results')
    os.makedirs(results_dir, exist_ok=True)
    with open(os.path.join(results_dir, 'python_audit.csv'), 'w', newline='', encoding='utf-8') as f:
        w = csv.writer(f)
        w.writerow(['item', 'subset', 'ok', 'error', 'python_payload_bits', 'csv_payload_bits',
                    'python_gap8_blocks', 'csv_gap8_blocks', 'python_gap8_full_blocks', 'csv_gap8_full_blocks',
                    'python_gap8_tail_blocks', 'csv_gap8_tail_blocks', 'python_gap8_left_blocks', 'csv_gap8_left_blocks',
                    'python_gap8_up_blocks', 'csv_gap8_up_blocks', 'python_gap8_nonzero_samples', 'csv_gap8_nonzero_samples',
                    'python_raw_equal', 'stream_sha256', 'raw_sha256'])
        for a in audit:
            row = cmp_rows[a['idx']]
            if not a['ok']:
                w.writerow([a['item'], row['subset'], 0, a['error']] + [''] * 18)
                continue
            w.writerow([a['item'], row['subset'], 1, '', a['python_payload_bits'], row['payload_bits'],
                        a['python_gap8_blocks'], row['gap8_blocks'], a['python_gap8_full_blocks'], row['gap8_full_blocks'],
                        a['python_gap8_tail_blocks'], row['gap8_tail_blocks'], a['python_gap8_left_blocks'], row['gap8_left_blocks'],
                        a['python_gap8_up_blocks'], row['gap8_up_blocks'], a['python_gap8_nonzero_samples'], row['gap8_nonzero_samples'],
                        int(a['python_raw_equal']), a['stream_sha256'], a['raw_sha256']])
    with open(os.path.join(results_dir, 'streams.sha256'), 'w', newline='\n', encoding='utf-8') as f:
        for h, p in streams_manifest:
            f.write('%s  %s\n' % (h, p))
    with open(os.path.join(results_dir, 'raw.sha256'), 'w', newline='\n', encoding='utf-8') as f:
        for h, p in raw_manifest:
            f.write('%s  %s\n' % (h, p))

    gp = lambda rows, k: sum(int(r[k]) for r in rows)  # noqa: E731
    py_summary = {
        'items': len(audit), 'decoded_ok': py_ok, 'raw_equal': sum(bool(a.get('python_raw_equal')) for a in audit),
        'payload_bits_equal_to_cpp': sum(a.get('python_payload_bits') == int(cmp_rows[a['idx']]['payload_bits']) for a in audit if a['ok']),
        'gap8_blocks_total': gp(cmp_rows, 'gap8_blocks'), 'gap8_full_blocks_total': gp(cmp_rows, 'gap8_full_blocks'),
        'gap8_tail_blocks_total': gp(cmp_rows, 'gap8_tail_blocks'), 'gap8_left_blocks_total': gp(cmp_rows, 'gap8_left_blocks'),
        'gap8_up_blocks_total': gp(cmp_rows, 'gap8_up_blocks'), 'gap8_nonzero_samples_total': gp(cmp_rows, 'gap8_nonzero_samples'),
        'streams_with_gap8_blocks': sum(1 for r in cmp_rows if int(r['gap8_blocks']) > 0),
    }
    # Optional companion results generated later in the same run.
    extras = {}
    for name in ('legacy_summary.json', 'tests_summary.json', 'c99_crosscheck.json'):
        p = os.path.join(results_dir, name)
        if os.path.exists(p):
            try:
                with open(p, encoding='utf-8') as f:
                    extras[name[:-5]] = json.load(f)
            except Exception as e:  # noqa: BLE001
                errors.append('cannot read %s: %s' % (name, e))
    summary = {
        'task': 'yuva11 / task-57', 'tree': 'tree-63731d7c648bbd7a', 'branch': 'feat-qoi-next',
        'base_commit': '17a3a38', 'generated_at_utc': time.strftime('%Y-%m-%dT%H:%M:%SZ', time.gmtime()),
        'dataset_note': 'old45 + round10 new74 are design sets reused for selection; not a new holdout.',
        'actual': {
            'items': all_d['n'], 'encoded_with_cpp': all_d['n'], 'cpp_roundtrip_ok': sum(int(r['roundtrip_equal']) for r in cmp_rows),
            'actual_equals_rate_all_gap8': sum(int(r['delta_vs_rate']) == 0 for r in cmp_rows),
            'max_abs_delta_vs_rate_all_gap8': max(abs(int(r['delta_vs_rate'])) for r in cmp_rows),
            'total_bytes': all_d['total_bytes'], 'rate_all_gap8_total': all_d['rate_total'],
            'qoy4_total_bytes': all_d['qoy4_total'], 'delta_vs_qoy4': all_d['delta_vs_qoy4'],
            'wins': all_d['wins'], 'losses': all_d['losses'], 'ties': all_d['ties'],
            'subsets': subsets,
            'round10_rowrun_actual': {'total_bytes': rr_total, 'saving_bytes': rr_total - all_d['total_bytes'],
                                       'better': rr_better, 'equal': rr_equal, 'worse': rr_worse},
            'failures': failures,
        },
        'estimate_only_ablations_from_rate_csv': abl,
        'verification': {
            'independent_python_decoder': py_summary,
            'cpp_unit_and_boundary_tests': extras.get('tests_summary'),
            'legacy_profiles_0x05_0x0D': extras.get('legacy_summary'),
            'c99ref11_crosscheck': extras.get('c99_crosscheck'),
        },
        'checks': {'errors': errors, 'passed': not errors},
        'elapsed_seconds': round(time.time() - t0, 2),
    }
    with open(os.path.join(results_dir, 'summary.json'), 'w', encoding='utf-8') as f:
        json.dump(summary, f, ensure_ascii=False, indent=2)
        f.write('\n')
    print('python_decode_ok=%d/%d raw_equal=%d payload_bits_equal=%d' % (py_ok, len(audit), py_summary['raw_equal'], py_summary['payload_bits_equal_to_cpp']))
    print('actual_total_bytes=%d rate_total=%d wins=%d losses=%d ties=%d delta_vs_qoy4=%d' % (all_d['total_bytes'], all_d['rate_total'], all_d['wins'], all_d['losses'], all_d['ties'], all_d['delta_vs_qoy4']))
    print('gap8_blocks_total=%d full=%d tail=%d left=%d up=%d nonzero_samples=%d streams_with_gap8=%d' % (py_summary['gap8_blocks_total'], py_summary['gap8_full_blocks_total'], py_summary['gap8_tail_blocks_total'], py_summary['gap8_left_blocks_total'], py_summary['gap8_up_blocks_total'], py_summary['gap8_nonzero_samples_total'], py_summary['streams_with_gap8_blocks']))
    print('elapsed=%.2fs errors=%d' % (time.time() - t0, len(errors)))
    for e in errors:
        print('ERROR: ' + e)
    return 0 if not errors else 1


if __name__ == '__main__':
    sys.exit(main())
