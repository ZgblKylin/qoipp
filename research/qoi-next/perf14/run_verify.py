#!/usr/bin/env python3
"""Run perf14 verification, stream SHA audits and gap8 counter collection (WSL)."""
import argparse, csv, hashlib, json, os, shutil, subprocess as sp, sys, time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
P = ROOT / 'research/qoi-next/perf14'
B = ROOT / 'bin/qoi-next-research/build-perf14'
BREL = B.relative_to(ROOT).as_posix()
DRIVER = BREL + '/perf_driver'
M = 'research/qoi-next/perf14/manifests'
RES = P / 'results'

def rows_csv(path, delimiter=','):
    with open(path, encoding='utf-8-sig', newline='') as f:
        return list(csv.DictReader(f, delimiter=delimiter))

def sha(path):
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        for b in iter(lambda: f.read(4 * 1024 * 1024), b''): h.update(b)
    return h.hexdigest()

def same_file(a, b):
    if a.stat().st_size != b.stat().st_size: return False
    with open(a, 'rb') as fa, open(b, 'rb') as fb:
        while True:
            x = fa.read(4 * 1024 * 1024); y = fb.read(4 * 1024 * 1024)
            if x != y: return False
            if not x: return True

GROUPS = [
    ('rgba_full148', 'rgba_full148.tsv', 'rgba', 2, True, ['public', 'prealloc']),
    ('yuva_full119', 'yuva_full119.tsv', 'yuva', 3, True, ['public', 'prealloc']),
    ('i420_full320', 'i420_full320.tsv', 'i420', 2, True, ['public']),
    ('rgb_full59', 'rgb_full59.tsv', 'rgb', 0, True, ['public']),
    ('new4_rgba', 'new4_rgba.tsv', 'rgba', 2, False, ['public', 'prealloc']),
    ('new4_i420', 'new4_i420.tsv', 'i420', 2, False, ['public', 'prealloc']),
    ('new4_yuva', 'new4_yuva.tsv', 'yuva', 3, False, ['public', 'prealloc']),
    ('bear_rgba', 'bear_rgba.tsv', 'rgba', 2, False, ['public', 'prealloc']),
    ('bear_i420', 'bear_i420.tsv', 'i420', 2, False, ['public', 'prealloc']),
    ('bear_yuva', 'bear_yuva.tsv', 'yuva', 3, False, ['public', 'prealloc']),
]
PROBE_LABELS = ['qn_base', 'qn_common', 'qn_pruned', 'qn_count', 'qn_nogap']
REF_LABELS = ['qn798', 'qn_copy799_orig', 'qn_merged']

def plugin_args(labels):
    out = []
    for l in labels: out += ['--plugin', f'{BREL}/plugins/{l}.so:{l}']
    return out

def run_driver(name, manifest, fmt, labels, modes, dump_labels, cross=None, count=False):
    run_dir = B / 'verify' / name
    run_dir.mkdir(parents=True, exist_ok=True)
    dump_dir = run_dir / 'streams'
    verify_out = run_dir / 'verify.csv'
    meta_out = run_dir / 'meta.tsv'
    count_out = run_dir / 'counts.csv' if count else None
    cmd = [DRIVER, '--manifest', f'{M}/{manifest}', '--format', fmt] + plugin_args(labels) + [
        '--modes', ','.join(modes), '--samples', '0', '--dump-dir', dump_dir.relative_to(ROOT).as_posix(),
        '--dump-labels', ','.join(dump_labels), '--verify-out', verify_out.relative_to(ROOT).as_posix(),
        '--meta-out', meta_out.relative_to(ROOT).as_posix()]
    if cross: cmd += ['--cross-decoder', 'qn_base', '--cross-labels', ','.join(cross)]
    if count_out: cmd += ['--count-out', count_out.relative_to(ROOT).as_posix()]
    log = run_dir / 'driver.log'
    t0 = time.time()
    with open(log, 'w', encoding='utf-8') as lf:
        r = sp.run(cmd, cwd=ROOT, stdout=lf, stderr=lf)
    print(f'  {name}: rc={r.returncode} elapsed={time.time()-t0:.1f}s log={log.relative_to(ROOT)}', flush=True)
    if r.returncode != 0:
        print(log.read_text(errors='replace')[-2000:], flush=True)
        raise SystemExit(f'{name} failed')
    return run_dir, rows_csv(verify_out), count_out

def stream_index(run_dir, label):
    d = run_dir / 'streams' / label
    return {p.name[:-len('.stream')]: p for p in sorted(d.glob('*.stream'))}

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--only', default='all', help='all or comma-separated group names')
    ap.add_argument('--reuse', action='store_true', help='reuse existing verify CSVs and dumps when complete')
    ap.add_argument('--keep-dumps', action='store_true')
    args = ap.parse_args()
    selected = None if args.only == 'all' else set(args.only.split(','))
    expected = json.loads((RES / 'expected_full.json').read_text(encoding='utf-8'))
    bear_expected = {'rgba_full148': None}
    # BearSheet recorded merged/copy799 stream metadata from review-rate13/bear.json.
    bear = json.loads((ROOT / 'bin/qoi-next-research/review-rate13/bear.json').read_text(encoding='utf-8'))
    bear_rec = {'bear_rgba': {'r13n00': {'bytes': int(bear['rgba'][0]), 'sha256': bear['rgba'][1]}},
                'bear_yuva': {'r13n00': {'bytes': int(bear['yuva'][0]), 'sha256': bear['yuva'][1]}}}
    items_out, count_rows, failures = [], [], []
    summary = {'groups': {}, 'failures': failures}
    sets_started = time.time()
    for gname, manifest, fmt, fmtnum, is_full, probe_modes in GROUPS:
        if selected is not None and gname not in selected: continue
        print(f'[{gname}]', flush=True)
        mrows = rows_csv(P / 'manifests' / manifest, '\t')
        by_id = {r['id']: r for r in mrows}
        counts = gname.startswith('yuva') or gname.endswith('_yuva')
        def existing_ok(run_dir, labels, want_count):
            if not (run_dir / 'verify.csv').exists() or not (run_dir / 'meta.tsv').exists(): return False
            if want_count and not (run_dir / 'counts.csv').exists(): return False
            for l in labels:
                ds = run_dir / 'streams' / l
                if not ds.exists(): return False
                if len(list(ds.glob('*.stream'))) != len(mrows): return False
            return True
        pdir = B / 'verify' / (gname + '_probes'); rdir = B / 'verify' / (gname + '_refs')
        if args.reuse and existing_ok(pdir, PROBE_LABELS, counts) and existing_ok(rdir, REF_LABELS, False):
            prun, refs = pdir, rdir
            pverify = rows_csv(prun / 'verify.csv'); rverify = rows_csv(refs / 'verify.csv')
            count_path = (prun / 'counts.csv') if counts else None
            print('  reused existing probes/refs artifacts', flush=True)
        else:
            prun, pverify, count_path = run_driver(gname + '_probes', manifest, fmt, PROBE_LABELS,
                probe_modes, PROBE_LABELS, cross=PROBE_LABELS, count=counts)
            refs, rverify, _ = run_driver(gname + '_refs', manifest, fmt, REF_LABELS, ['public'], REF_LABELS)
        pfiles = {l: stream_index(prun, l) for l in PROBE_LABELS}
        rfiles = {l: stream_index(refs, l) for l in REF_LABELS}
        allfiles = {**pfiles, **rfiles}
        for label, files in allfiles.items():
            if set(files) != set(by_id): raise SystemExit(f'{gname}: stream id mismatch for {label}')
        # Validate every verify row and prealloc/cross statuses.
        for vrows, expected_labels, need_prealloc in [(pverify, PROBE_LABELS, 'prealloc' in probe_modes), (rverify, REF_LABELS, False)]:
            if len(vrows) != len(expected_labels) * len(mrows):
                raise SystemExit(f'{gname}: verify row count mismatch expected={len(expected_labels)*len(mrows)} got={len(vrows)}')
            for r in vrows:
                if int(r['own_public_ok']) != 1: failures.append(f'{gname}:{r["label"]}:{r["item"]}:public')
                if need_prealloc and int(r['own_prealloc_ok']) != 1: failures.append(f'{gname}:{r["label"]}:{r["item"]}:prealloc')
                if need_prealloc and int(r['cross_decode_ok']) != 1: failures.append(f'{gname}:{r["label"]}:{r["item"]}:cross')
        # Digest every stream once.
        digest, size = {}, {}
        for label, files in allfiles.items():
            digest[label] = {iid: sha(p) for iid, p in files.items()}
            size[label] = {iid: p.stat().st_size for iid, p in files.items()}
        if gname == 'rgba_full148': exp = expected['rgba_full148']
        elif gname == 'yuva_full119': exp = expected['yuva_full119']
        elif gname == 'i420_full320': exp = expected['i420_full320']
        elif gname == 'rgb_full59': exp = expected['rgb_full59']
        elif gname == 'new4_rgba': exp = {k: v for k, v in expected['rgba_full148'].items() if k.startswith('r12n')}
        else: exp = None
        gsummary = {'manifest': manifest, 'format': fmt, 'probe_modes': probe_modes, 'items': len(mrows),
                    'raw_bytes': sum(int(r['raw_bytes']) for r in mrows),
                    'labels': {}, 'expected_checks': {'798': [0, 0], 'copy799': [0, 0]},
                    'nogap_bytes': 0, 'base_bytes': 0, 'nogap_ge_base_items': 0, 'nogap_diff_items': 0}
        for label in list(PROBE_LABELS) + list(REF_LABELS):
            gsummary['labels'][label] = {'stream_bytes': sum(size[label].values()),
                                        'aggregate_item_sha256': hashlib.sha256(''.join(digest[label][r['id']] for r in mrows).encode()).hexdigest()}
        for idx, r in enumerate(mrows):
            iid = r['id']
            base = pfiles['qn_base'][iid]
            # Within-run stream equality checks.
            checks = {
                'common_eq_base': same_file(pfiles['qn_common'][iid], base),
                'pruned_eq_base': same_file(pfiles['qn_pruned'][iid], base),
                'count_eq_base': same_file(pfiles['qn_count'][iid], base),
                'copy_orig_eq_base': same_file(rfiles['qn_copy799_orig'][iid], base),
                'merged_eq_base': same_file(rfiles['qn_merged'][iid], base),
                'nogap_eq_base': same_file(pfiles['qn_nogap'][iid], base),
            }
            if fmt != 'rgba':
                checks['ref798_eq_base'] = same_file(rfiles['qn798'][iid], base)
            else:
                checks['ref798_eq_base'] = True
            if fmt == 'yuva':
                checks['nogap_ge_base'] = size['qn_nogap'][iid] >= size['qn_base'][iid]
                gsummary['nogap_ge_base_items'] += int(checks['nogap_ge_base'])
                gsummary['nogap_diff_items'] += int(not checks['nogap_eq_base'])
            else:
                checks['nogap_ge_base'] = True
            # Recorded expectations.
            if exp and iid in exp:
                e = exp[iid]
                c798 = (size['qn798'][iid] == e['798_bytes'] and digest['qn798'][iid] == e['798_sha256'])
                ccopy = (size['qn_base'][iid] == e['copy799_bytes'] and digest['qn_base'][iid] == e['copy799_sha256'])
                gsummary['expected_checks']['798'][0] += int(c798); gsummary['expected_checks']['798'][1] += 1
                gsummary['expected_checks']['copy799'][0] += int(ccopy); gsummary['expected_checks']['copy799'][1] += 1
                checks['recorded_798'] = c798; checks['recorded_copy799'] = ccopy
                checks['recorded_copy799_orig'] = (size['qn_copy799_orig'][iid] == e['copy799_bytes'] and digest['qn_copy799_orig'][iid] == e['copy799_sha256'])
                checks['recorded_merged'] = (size['qn_merged'][iid] == e['copy799_bytes'] and digest['qn_merged'][iid] == e['copy799_sha256'])
                checks['recorded_common'] = (size['qn_common'][iid] == e['copy799_bytes'] and digest['qn_common'][iid] == e['copy799_sha256'])
                checks['recorded_pruned'] = (size['qn_pruned'][iid] == e['copy799_bytes'] and digest['qn_pruned'][iid] == e['copy799_sha256'])
                checks['recorded_count'] = (size['qn_count'][iid] == e['copy799_bytes'] and digest['qn_count'][iid] == e['copy799_sha256'])
            if gname in bear_rec and iid in bear_rec[gname]:
                e = bear_rec[gname][iid]
                c = (size['qn_copy799_orig'][iid] == e['bytes'] and digest['qn_copy799_orig'][iid] == e['sha256'])
                checks['recorded_bear_copy'] = c
                gsummary['expected_checks'].setdefault('bear_copy', [0, 0]); gsummary['expected_checks']['bear_copy'][0] += int(c); gsummary['expected_checks']['bear_copy'][1] += 1
            bad = [k for k, v in checks.items() if not v and not (fmt == 'yuva' and k == 'nogap_eq_base')]
            if bad: failures.append(f'{gname}:{iid}:' + ','.join(bad))
            for label in list(PROBE_LABELS) + list(REF_LABELS):
                items_out.append({'set': gname, 'layout': r['layout'], 'category': r['category'], 'item': iid,
                                  'width': r['width'], 'height': r['height'], 'raw_bytes': r['raw_bytes'],
                                  'label': label, 'stream_bytes': size[label][iid], 'stream_sha256': digest[label][iid],
                                  'checks': ';'.join(sorted(k for k, v in checks.items() if v))})
        gsummary['base_bytes'] = sum(size['qn_base'].values())
        gsummary['nogap_bytes'] = sum(size['qn_nogap'].values())
        # Two different denominators are kept under explicit names:
        #   nogap_excess_vs_base_pct = (nogap - base) / base       (how much larger the no-gap stream is)
        #   gap8_saved_vs_nogap_pct = (nogap - base) / nogap      (saving rate of gap8 relative to no-gap baseline)
        gap8_delta = gsummary['nogap_bytes'] - gsummary['base_bytes']
        gsummary['nogap_excess_vs_base_bytes'] = gap8_delta
        gsummary['nogap_excess_vs_base_pct'] = 100.0 * gap8_delta / gsummary['base_bytes'] if gsummary['base_bytes'] else 0.0
        gsummary['gap8_saved_vs_nogap_bytes'] = gap8_delta
        gsummary['gap8_saved_vs_nogap_pct'] = 100.0 * gap8_delta / gsummary['nogap_bytes'] if gsummary['nogap_bytes'] else 0.0
        summary['groups'][gname] = gsummary
        print(f'  items={len(mrows)} base={gsummary["base_bytes"]} nogap={gsummary["nogap_bytes"]} failures={len(failures)}', flush=True)
        if count_path:
            for r in rows_csv(count_path):
                if r['label'] == 'qn_count': count_rows.append({'set': gname, **r})
        if not args.keep_dumps:
            # Retained verify/counter/meta CSVs; large stream dumps are disposable ignored artifacts.
            pass
    if selected is None:
        # Write tracked audit results only for complete runs.
        with open(RES / 'verify_items.csv', 'w', encoding='utf-8', newline='\n') as f:
            w = csv.DictWriter(f, fieldnames=list(items_out[0].keys())); w.writeheader(); w.writerows(items_out)
        if count_rows:
            with open(RES / 'gap8_counters.csv', 'w', encoding='utf-8', newline='\n') as f:
                w = csv.DictWriter(f, fieldnames=list(count_rows[0].keys())); w.writeheader(); w.writerows(count_rows)
        (RES / 'verification_summary.json').write_text(json.dumps(summary, ensure_ascii=False, indent=1) + '\n', encoding='utf-8')
        print(f'wrote verification summary; failures={len(failures)} elapsed={time.time()-sets_started:.1f}s', flush=True)
    else:
        (B / f'verify_{args.only.replace(",", "_")}_summary.json').write_text(json.dumps(summary, ensure_ascii=False, indent=1) + '\n', encoding='utf-8')
    return 0 if not failures else 1

if __name__ == '__main__':
    sys.exit(main())
