#!/usr/bin/env python3
"""gate15: build frozen suite manifests from the preregistration (no timing)."""
import csv, json, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
G = ROOT / 'research/qoi-next/gate15'
P14 = ROOT / 'research/qoi-next/perf14'
M = G / 'manifests'
M.mkdir(parents=True, exist_ok=True)

def read_tsv(p):
    with open(p, encoding='utf-8', newline='') as f:
        return list(csv.DictReader(f, delimiter='\t'))

def write_tsv(p, rows, fields):
    with open(p, 'w', encoding='utf-8', newline='') as f:
        w = csv.DictWriter(f, fieldnames=fields, delimiter='\t', lineterminator='\n')
        w.writeheader(); w.writerows(rows)

MANIFEST_FIELDS = ['id', 'layout', 'stratum', 'category', 'gate_category', 'width', 'height', 'raw_path', 'raw_bytes', 'raw_sha256']

def main():
    pre = json.load(open(G / 'PREREGISTRATION.json', encoding='utf-8'))
    suites = {}
    seed = 1511
    for layout, info in pre['layouts'].items():
        rows = read_tsv(ROOT / info['full_manifest'])
        # overall
        overall = []
        for r in rows:
            rr = {k: r.get(k, '') for k in MANIFEST_FIELDS}
            rr['gate_category'] = 'overall'
            overall.append(rr)
        name = 'overall_' + layout
        path = M / (name + '.tsv')
        write_tsv(path, overall, MANIFEST_FIELDS)
        suites[name] = {'kind': 'overall', 'layout': layout, 'format': info['format'], 'category': 'overall',
                        'manifest': str(path.relative_to(ROOT)).replace('\\', '/'), 'upstream': info['upstream_label'],
                        'include_lz4': True, 'items': len(overall), 'raw_bytes': info['raw_bytes'],
                        'target_ms': 1, 'warmup_ms': 0, 'samples': 3, 'seed': seed}
        seed += 1
    for layout, info in pre['layouts'].items():
        rows = read_tsv(ROOT / info['full_manifest'])
        for cat in info['category_order']:
            ids = set(info['categories'][cat]['items'])
            sel = []
            for r in rows:
                if r['id'] not in ids: continue
                rr = {k: r.get(k, '') for k in MANIFEST_FIELDS}
                rr['gate_category'] = cat
                sel.append(rr)
            if len(sel) != info['categories'][cat]['count']:
                raise SystemExit('count mismatch ' + layout + ' ' + cat)
            name = f'cat_{layout}_{cat}'
            path = M / (name + '.tsv')
            write_tsv(path, sel, MANIFEST_FIELDS)
            raw = sum(int(r['raw_bytes']) for r in sel)
            if raw != info['categories'][cat]['raw_bytes']: raise SystemExit('raw mismatch ' + name)
            suites[name] = {'kind': 'category', 'layout': layout, 'format': info['format'], 'category': cat,
                            'manifest': str(path.relative_to(ROOT)).replace('\\', '/'), 'upstream': info['upstream_label'],
                            'include_lz4': False, 'items': len(sel), 'raw_bytes': raw,
                            'target_ms': 100, 'warmup_ms': 100, 'samples': 3, 'seed': seed}
            seed += 1
    # holdouts
    nd = list(csv.DictReader(open(ROOT / 'research/qoi-next/round14-newdata/results/r14n_items.csv', encoding='utf-8')))
    for fmt, layout, layoutkey in [('rgba', 'rgba32', 'rgba32'), ('yuva', 'yuva420p', 'yuva420p')]:
        rows = []
        for r in nd:
            rows.append({'id': r['id'], 'layout': layout, 'stratum': 'newdata14/natural_cutout', 'category': r['category'],
                         'gate_category': 'natural_cutout_holdout', 'width': r['width'], 'height': r['height'],
                         'raw_path': f'bin/qoi-next-research/build-gate15/raw/newdata14/{r["id"]}/{layoutkey}.raw',
                         'raw_bytes': r[layoutkey + '_bytes'], 'raw_sha256': r[layoutkey + '_sha256']})
        name = 'hold_newdata14_' + fmt
        path = M / (name + '.tsv')
        write_tsv(path, rows, MANIFEST_FIELDS)
        suites[name] = {'kind': 'holdout', 'layout': layout, 'format': fmt, 'category': 'natural_cutout_holdout',
                        'manifest': str(path.relative_to(ROOT)).replace('\\', '/'),
                        'upstream': 'qoi_c' if fmt == 'rgba' else 'qoy_e2e',
                        'include_lz4': False, 'items': len(rows), 'raw_bytes': sum(int(r['raw_bytes']) for r in rows),
                        'target_ms': 100, 'warmup_ms': 100, 'samples': 3, 'seed': seed}
        seed += 1
    for fmt, layout in [('rgba', 'rgba32'), ('i420', 'i420'), ('yuva', 'yuva420p')]:
        rows = read_tsv(P14 / 'manifests' / f'bear_{fmt}.tsv')
        out = []
        for r in rows:
            rr = {k: r.get(k, '') for k in MANIFEST_FIELDS}
            rr['gate_category'] = 'character_sheet_holdout'
            out.append(rr)
        name = 'hold_bear_' + fmt
        path = M / (name + '.tsv')
        write_tsv(path, out, MANIFEST_FIELDS)
        suites[name] = {'kind': 'holdout', 'layout': layout, 'format': fmt, 'category': 'character_sheet_holdout',
                        'manifest': str(path.relative_to(ROOT)).replace('\\', '/'),
                        'upstream': 'qoi_c' if fmt == 'rgba' else 'qoy_e2e',
                        'include_lz4': False, 'items': len(out), 'raw_bytes': sum(int(r['raw_bytes']) for r in out),
                        'target_ms': 100, 'warmup_ms': 100, 'samples': 3, 'seed': seed}
        seed += 1
    order = [n for n in suites]
    out = {'schema': 'qoi-next-gate15-suites-v1', 'suites': suites, 'suite_order': order,
           'windows': {
               'w1': [n for n in order if suites[n]['kind'] == 'overall' or suites[n]['kind'] == 'holdout' or (suites[n]['kind'] == 'category' and suites[n]['category'] in ('window', 'window_screenshot'))],
               'w2': [n for n in order if suites[n]['kind'] == 'category' and suites[n]['category'] not in ('window', 'window_screenshot')],
           }}
    # verify no suite is in both windows and coverage is complete
    covered = set(out['windows']['w1']) | set(out['windows']['w2'])
    if covered != set(order): raise SystemExit('window coverage mismatch')
    if set(out['windows']['w1']) & set(out['windows']['w2']): raise SystemExit('window overlap')
    (M / 'suites.json').write_text(json.dumps(out, ensure_ascii=False, indent=1) + '\n', encoding='utf-8')
    print(f'wrote {len(suites)} suite manifests; w1={len(out["windows"]["w1"])} w2={len(out["windows"]["w2"])}')
    for n in order:
        s = suites[n]
        print(f'  {n:44s} {s["kind"]:8s} items={s["items"]:3d} raw={s["raw_bytes"]:12d} seed={s["seed"]}')
    return 0

if __name__ == '__main__':
    sys.exit(main())
