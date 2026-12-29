#!/usr/bin/env python3
"""gate15 verify: round-trip, upstream anchors, strict stream sizes, alpha/hidden, flags, lines.

Runs only correctness/size verification (no timing samples). Requires build_info.json.
"""
import argparse, csv, json, subprocess, sys
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
G = ROOT / 'research/qoi-next/gate15'
B = ROOT / 'bin/qoi-next-research/build-gate15'
P14 = ROOT / 'research/qoi-next/perf14'
RES = G / 'results'

def read_csv(p):
    with open(p, encoding='utf-8', newline='') as f:
        return list(csv.DictReader(f))

def read_tsv(p):
    with open(p, encoding='utf-8', newline='') as f:
        return list(csv.DictReader(f, delimiter='\t'))

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--only', default='', help='comma list of suites; default all overall+holdout')
    ap.add_argument('--cpu', type=int, default=6)
    args = ap.parse_args()
    info = json.load(open(RES / 'build_info.json', encoding='utf-8'))
    # Refuse to verify stale binaries: candidate headers must still match build_info SHA.
    import hashlib
    def sha_file(p):
        h = hashlib.sha256()
        with open(p, 'rb') as f:
            for b in iter(lambda: f.read(1 << 20), b''):
                h.update(b)
        return h.hexdigest()
    for role in ('reference', 'engineering'):
        c = info[role]
        if role == 'engineering' and not c.get('available'): continue
        cur = sha_file(ROOT / c['dir'] / 'qoi_next.h')
        if cur != c['sha256']:
            raise SystemExit(f'REFUSED: {role} header changed after build ({cur} != {c["sha256"]}); rebuild and re-verify')
    sj = json.load(open(G / 'manifests/suites.json', encoding='utf-8'))
    suites = sj['suites']
    if args.only:
        names = args.only.split(',')
        for n in names:
            if n not in suites: raise SystemExit('unknown suite ' + n)
    else:
        names = [n for n in sj['suite_order'] if suites[n]['kind'] in ('overall', 'holdout')]
    ref_label = info['reference']['label']
    eng_label = info['engineering']['label'] if info['engineering']['available'] else None
    cand_labels = [ref_label] + ([eng_label] if eng_label else [])
    vdir = B / 'verify'; vdir.mkdir(parents=True, exist_ok=True)
    verify_rows = []; sizes = {}; ran = []
    for name in names:
        cfg = suites[name]
        plugins = cand_labels + [cfg['upstream']]
        vout = vdir / (name + '.verify.csv'); sout = vdir / (name + '.sizes.csv'); mout = vdir / (name + '.meta.tsv'); log = vdir / (name + '.log')
        cmd = [str(B / 'perf_driver'), '--manifest', cfg['manifest'], '--format', cfg['format']]
        for p in plugins: cmd += ['--plugin', f'{B}/plugins/{p}.so:{p}']
        cmd += ['--modes', 'public', '--ops', 'encode,decode', '--samples', '0', '--cpu', str(args.cpu),
                '--verify-out', str(vout), '--sizes-out', str(sout), '--meta-out', str(mout)]
        print('[verify]', name, 'plugins=', plugins, flush=True)
        with open(log, 'w', encoding='utf-8') as lf:
            r = subprocess.run(cmd, cwd=str(ROOT), stdout=lf, stderr=lf)
        if r.returncode != 0:
            print(log.read_text(errors='replace')[-3000:])
            raise SystemExit(f'verify failed {name} rc={r.returncode}')
        ran.append(name)
        vrows = read_csv(vout); verify_rows += [dict(x, suite=name) for x in vrows]
        with open(sout, encoding='utf-8', newline='') as f:
            rows = list(csv.DictReader(f))
        sizes[name] = rows
    # ---- verify flags
    cand_set = set(cand_labels)
    vf = [r for r in verify_rows if r['own_public_ok'] != '1']
    vf_cand = [r for r in vf if r['label'] in cand_set]
    # ---- upstream anchors
    anchor_defs = [
        ('overall_rgb24', 'qoi_c', 445288855, 'perf14 rgb_full qoi_c total'),
        ('overall_rgba32', 'qoi_c', 54569269, 'perf14 rgba_full qoi_c total'),
        ('overall_i420', 'qoy_e2e', 782840259, 'perf14 i420_full qoy_e2e total'),
        ('overall_yuva420p', 'qoy_e2e', 27562904, 'perf14 yuva_full qoy_e2e total'),
        ('hold_newdata14_rgba', 'qoi_c', 34642328, 'round14-newdata qoi_total_bytes'),
        ('hold_newdata14_yuva', 'qoy_e2e', 14929378, 'round14-newdata qoy4_total_bytes'),
        ('hold_bear_rgba', 'qoi_c', 287187, 'round13 build-alpha14/qoi/r13n00.qoi size'),
        ('hold_bear_i420', 'qoy_e2e', 170480, 'round13 build-alpha14/qoy/r13n00.qoy3 size'),
        ('hold_bear_yuva', 'qoy_e2e', 228958, 'round13 build-alpha14/qoy/r13n00.qoy4 size'),
    ]
    anchors = []
    for name, up, expect, note in anchor_defs:
        rows = [r for r in sizes.get(name, []) if r['label'] == up]
        if not names or name not in ran: continue
        got = sum(int(r['stream_bytes']) for r in rows)
        anchors.append({'suite': name, 'upstream': up, 'expected_total': expect, 'actual_total': got, 'ok': got == expect, 'note': note})
    # per-item compare vs perf14 full streams
    p14map = {'overall_rgb24': 'rgb_full', 'overall_rgba32': 'rgba_full', 'overall_i420': 'i420_full', 'overall_yuva420p': 'yuva_full'}
    per_item = []
    for name, p14name in p14map.items():
        if name not in ran: continue
        up = suites[name]['upstream']
        old = {r['item']: int(r['stream_bytes']) for r in read_csv(P14 / 'results/stream_sizes' / (p14name + '.csv')) if r['label'] == up}
        cur = {r['item']: int(r['stream_bytes']) for r in sizes[name] if r['label'] == up}
        bad = [i for i in old if old.get(i) != cur.get(i)]
        per_item.append({'suite': name, 'items': len(old), 'mismatches': len(bad), 'bad_items': bad[:20], 'ok': not bad})
    anchors_ok = all(a['ok'] for a in anchors) and all(x['ok'] for x in per_item)
    # ---- strict size audit per item (overall + holdout suites only)
    audit = []; fails = []; ref_eng_diffs = []
    for name in ran:
        cfg = suites[name]
        up = cfg['upstream']
        by = {}
        for r in sizes[name]: by.setdefault(r['label'], {})[r['item']] = int(r['stream_bytes'])
        upmap = by[up]
        for lab in cand_labels:
            if lab not in by: continue
            for item in sorted(by[lab]):
                cb = by[lab][item]; ub = upmap[item]
                res = 'win' if cb < ub else ('tie' if cb == ub else 'loss')
                row = {'suite': name, 'kind': cfg['kind'], 'layout': cfg['layout'], 'category': cfg['category'], 'candidate': lab, 'upstream': up, 'item': item, 'candidate_bytes': cb, 'upstream_bytes': ub, 'delta': cb - ub, 'result': res}
                audit.append(row)
                if res != 'win': fails.append(row)
        if eng_label and eng_label in by and ref_label in by:
            for item in sorted(set(by[ref_label]) & set(by[eng_label])):
                if by[ref_label][item] != by[eng_label][item]:
                    ref_eng_diffs.append({'suite': name, 'item': item, 'ref_bytes': by[ref_label][item], 'eng_bytes': by[eng_label][item]})
    # ---- alpha audit on raw for RGBA/YUVA items in overall+holdout suites
    alpha_rows = []
    alpha_suites = [n for n in ran if suites[n]['format'] in ('rgba', 'yuva')]
    for name in alpha_suites:
        cfg = suites[name]; fmt = 'rgba' if cfg['format'] == 'rgba' else 'yuva'
        manifest = read_tsv(ROOT / cfg['manifest'])
        for r in manifest:
            raw = ROOT / r['raw_path']; w = int(r['width']); h = int(r['height'])
            cw = (w + 1) // 2; ch = (h + 1) // 2
            expect = (4 * w * h) if fmt == 'rgba' else (2 * w * h + 2 * cw * ch)
            if int(r['raw_bytes']) != expect:
                alpha_rows.append({'suite': name, 'layout': cfg['layout'], 'id': r['id'], 'status': 'RAW_SIZE_MISMATCH', 'expected_raw_bytes': expect, 'raw_bytes': int(r['raw_bytes'])}); continue
            p = subprocess.run([str(B / 'alpha_stats'), fmt, str(w), str(h), str(raw)], capture_output=True, text=True)
            if p.returncode != 0:
                alpha_rows.append({'suite': name, 'layout': cfg['layout'], 'id': r['id'], 'status': 'ALPHA_STATS_FAIL'}); continue
            f = p.stdout.strip().split(',')
            alpha_rows.append({'suite': name, 'layout': cfg['layout'], 'id': r['id'], 'format': f[0], 'alpha_pixels': int(f[1]), 'alpha_zero': int(f[2]), 'alpha_min': int(f[3]), 'alpha_max': int(f[4]), 'alpha_unique': int(f[5]), 'hidden_nonzero_rgb_or_y': int(f[6]), 'hidden_nonzero_chroma': int(f[7]), 'raw_bytes': int(r['raw_bytes']), 'status': 'ok'})
    # roundtrip by candidate from verify rows
    rt = {}
    for lab in cand_labels:
        rows = [r for r in verify_rows if r['label'] == lab]
        rt[lab] = {'rows': len(rows), 'public_ok': sum(1 for r in rows if r['own_public_ok'] == '1'), 'failures': [r['item'] for r in rows if r['own_public_ok'] != '1']}
    # flags probe
    flags = {}
    for lab in cand_labels:
        exe = B / ('flag_probe_' + lab)
        if exe.exists():
            p = subprocess.run([str(exe)], capture_output=True, text=True)
            flags[lab] = {'rc': p.returncode, 'stdout': p.stdout.strip().splitlines(), 'ok': ('flags=0x24' in p.stdout and 'flags=0x15' in p.stdout and 'roundtrip=1' in p.stdout)}
        else: flags[lab] = {'ok': False, 'error': 'missing probe'}
    alpha_summary = {
        'items_checked': len(alpha_rows),
        'items_ok': sum(1 for r in alpha_rows if r.get('status') == 'ok'),
        'alpha_zero_total': sum(r.get('alpha_zero', 0) for r in alpha_rows),
        'hidden_nonzero_rgb_or_y_total': sum(r.get('hidden_nonzero_rgb_or_y', 0) for r in alpha_rows),
        'hidden_nonzero_chroma_total': sum(r.get('hidden_nonzero_chroma', 0) for r in alpha_rows),
        'roundtrip': rt,
        'flags': flags,
        'check': 'RGBA/YUVA raw structure + full-res alpha plane + byte-exact public round-trip for every item of overall+holdout suites; hidden counts recorded',
    }
    alpha_ok = all(r.get('status') == 'ok' for r in alpha_rows) and all(v['public_ok'] == v['rows'] and v['rows'] > 0 for v in rt.values()) and all(v.get('ok') for v in flags.values())
    # lines
    lines = json.load(open(RES / 'line_count.json', encoding='utf-8')) if (RES / 'line_count.json').exists() else None
    lines_ok = lines['headers']['reference']['within_budget'] if lines else None
    size_ok = not fails
    out = {
        'schema': 'qoi-next-gate15-verify-v1',
        'candidate_labels': cand_labels,
        'candidate_sha256': {'reference': info['reference']['sha256'], 'engineering': info['engineering']['sha256']},
        'suites_verified': ran,
        'verify_rows': len(verify_rows),
        'verify_failures_all_labels': len(vf),
        'verify_failures_candidates': len(vf_cand),
        'upstream_anchors': {'checks': anchors, 'per_item_vs_perf14': per_item, 'pass': anchors_ok},
        'strict_size': {'pass': size_ok, 'items_audited': len(audit), 'failures': fails, 'ref_eng_byte_differences': ref_eng_diffs},
        'alpha': alpha_summary, 'alpha_pass': alpha_ok,
        'line_count': lines, 'reference_line_budget_pass': lines_ok,
        'note': 'Verification only; no timing. Strict size win/loss is final evidence only when built from the frozen final candidate headers.',
    }
    (RES / 'verify_summary.json').write_text(json.dumps(out, ensure_ascii=False, indent=1) + '\n', encoding='utf-8')
    with open(RES / 'size_audit.csv', 'w', encoding='utf-8', newline='') as f:
        fields = ['suite', 'kind', 'layout', 'category', 'candidate', 'upstream', 'item', 'candidate_bytes', 'upstream_bytes', 'delta', 'result']
        w = csv.DictWriter(f, fieldnames=fields); w.writeheader(); w.writerows([{k: r[k] for k in fields} for r in audit])
    with open(RES / 'size_failures.csv', 'w', encoding='utf-8', newline='') as f:
        fields = ['suite', 'kind', 'layout', 'category', 'candidate', 'upstream', 'item', 'candidate_bytes', 'upstream_bytes', 'delta', 'result']
        w = csv.DictWriter(f, fieldnames=fields); w.writeheader(); w.writerows([{k: r[k] for k in fields} for r in fails])
    with open(RES / 'alpha_stats.csv', 'w', encoding='utf-8', newline='') as f:
        fields = ['suite', 'layout', 'id', 'format', 'alpha_pixels', 'alpha_zero', 'alpha_min', 'alpha_max', 'alpha_unique', 'hidden_nonzero_rgb_or_y', 'hidden_nonzero_chroma', 'raw_bytes', 'status']
        w = csv.DictWriter(f, fieldnames=fields); w.writeheader(); w.writerows([{k: r.get(k, '') for k in fields} for r in alpha_rows])
    print('verify rows', len(verify_rows), 'candidate failures', len(vf_cand), 'anchors', anchors_ok, 'per_item', all(x['ok'] for x in per_item))
    print('strict size pass', size_ok, 'failures', len(fails), 'candidates', cand_labels)
    from collections import Counter
    print('size results', Counter((r['candidate'], r['layout']) for r in fails))
    print('alpha ok', alpha_ok, 'items', len(alpha_rows), 'flags', {k: v.get('ok') for k, v in flags.items()})
    print('lines', lines_ok)
    return 0

if __name__ == '__main__':
    sys.exit(main())
