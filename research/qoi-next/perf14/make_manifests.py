#!/usr/bin/env python3
"""Build perf14 manifests and recorded-output metadata from read-only previous-round corpora."""
import csv, hashlib, json, os, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
BIN = ROOT / 'bin' / 'qoi-next-research'
OUT = ROOT / 'research' / 'qoi-next' / 'perf14' / 'manifests'
RES = ROOT / 'research' / 'qoi-next' / 'perf14' / 'results'
OUT.mkdir(parents=True, exist_ok=True)
RES.mkdir(parents=True, exist_ok=True)
HEADER = ['id', 'layout', 'stratum', 'category', 'width', 'height', 'raw_path', 'raw_bytes', 'raw_sha256']

def rows_csv(path, delimiter=','):
    with open(path, encoding='utf-8-sig', newline='') as f:
        return list(csv.DictReader(f, delimiter=delimiter))

def rel(p): return Path(p).resolve().relative_to(ROOT).as_posix()

sha_cache = {}
def file_sha(p):
    key = str(p)
    if key not in sha_cache:
        h = hashlib.sha256()
        with open(p, 'rb') as f:
            for b in iter(lambda: f.read(4 * 1024 * 1024), b''): h.update(b)
        sha_cache[key] = h.hexdigest()
    return sha_cache[key]

def make_row(item, layout, stratum, category, w, h, path):
    p = Path(path)
    if not p.is_absolute(): p = ROOT / p
    if not p.is_file(): raise SystemExit(f'missing raw {item} {layout}: {p}')
    n = p.stat().st_size
    return {'id': item, 'layout': layout, 'stratum': stratum, 'category': category,
            'width': int(w), 'height': int(h), 'raw_path': rel(p), 'raw_bytes': n,
            'raw_sha256': file_sha(p), '_path': p}

def write_manifest(name, rows):
    seen = set()
    for r in rows:
        if r['id'] in seen: raise SystemExit(f'duplicate {name}: {r["id"]}')
        seen.add(r['id'])
    with open(OUT / name, 'w', encoding='utf-8', newline='\n') as f:
        f.write('\t'.join(HEADER) + '\n')
        for r in rows:
            f.write('\t'.join(str(r[k]) for k in HEADER) + '\n')
    return {'file': name, 'items': len(rows), 'raw_bytes': sum(int(r['raw_bytes']) for r in rows),
            'ids': [r['id'] for r in rows], 'categories': sorted(set(r['category'] for r in rows))}

# ---- recorded full-output metadata ----
expected = {'rgba_full148': {}, 'yuva_full119': {}, 'i420_full320': {}, 'rgb_full59': {}}
for r in rows_csv(ROOT / 'research/qoi-next/round13-verify/copy799_independent_148.csv'):
    iid = r['item']
    expected['rgba_full148'][iid] = {
        '798_bytes': int(r['base']), '798_sha256': r['base_sha256'],
        'copy799_bytes': int(r['copy']), 'copy799_sha256': r['copy_sha256'],
        'qoi_bytes': int(r['qoi'])}
for r in rows_csv(ROOT / 'research/qoi-next/round12-verify/results/actual_yuva119.csv'):
    expected['yuva_full119'][r['id']] = {'798_bytes': int(r['stream_bytes']), '798_sha256': r['stream_sha256'],
                                        'copy799_bytes': int(r['stream_bytes']), 'copy799_sha256': r['stream_sha256']}
for fn in ['actual_i420_306.csv', 'actual_video14.csv']:
    for r in rows_csv(ROOT / 'research/qoi-next/round12-verify/results' / fn):
        expected['i420_full320'][r['id']] = {'798_bytes': int(r['stream_bytes']), '798_sha256': r['stream_sha256'],
                                            'copy799_bytes': int(r['stream_bytes']), 'copy799_sha256': r['stream_sha256']}
for r in rows_csv(ROOT / 'research/qoi-next/round12-verify/results/actual_rgb59.csv'):
    expected['rgb_full59'][r['id']] = {'798_bytes': int(r['qnc2_bytes']), '798_sha256': r['qnc2_sha256'],
                                      'copy799_bytes': int(r['qnc2_bytes']), 'copy799_sha256': r['qnc2_sha256']}

# ---- RGB59 / I420306+video14 raw lookup ----
idx_i, idx_r = {}, {}
for base, dirs, files in os.walk(BIN / 'data'):
    for fn in files:
        if fn.endswith('_i420.raw'): idx_i.setdefault(fn[:-len('_i420.raw')], Path(base) / fn)
        if fn.endswith('_rgb24.raw'): idx_r.setdefault(fn[:-len('_rgb24.raw')], Path(base) / fn)

def broad_cat(iid, layout):
    if iid.startswith('auto_'): return 'auto'
    if 'photo' in iid: return 'photo'
    if 'screen' in iid: return 'ui_screen' if layout == 'rgb24' and iid.startswith('r8') and 'ui_control' not in iid else 'screen'
    if 'game' in iid: return 'game'
    if 'win' in iid: return 'window'
    if iid.startswith('uic'): return 'ui_control'
    if iid.startswith('r9v'): return 'video'
    return 'other'

# ---- full manifests ----
rgba144 = rows_csv(ROOT / 'research/qoi-next/perf13/manifests/rgba_full144.tsv', '\t')
rgba_full = [dict(r) for r in rgba144]
new4_meta = rows_csv(BIN / 'build-round12-newdata/newdata_items.tsv', '\t')
new_rows = {'rgba32': [], 'i420': [], 'yuva420p': []}
for r in new4_meta:
    iid = r['id']; w = int(r['width']); h = int(r['height'])
    for layout, fn in [('rgba32','rgba32.raw'), ('i420','i420.raw'), ('yuva420p','yuva420p.raw')]:
        row = make_row(iid, layout, 'new4/' + r['group'], r['group'], w, h, BIN / 'build-round12-newdata/raw' / iid / fn)
        new_rows[layout].append(row)
        if layout == 'rgba32': rgba_full.append(row)
full = {}
full['rgba_full144.tsv'] = write_manifest('rgba_full144.tsv', [dict(r, layout='rgba32') for r in rgba144])
full['rgba_full148.tsv'] = write_manifest('rgba_full148.tsv', rgba_full)
yuva_rows = rows_csv(ROOT / 'research/qoi-next/perf13/manifests/yuva_full119.tsv', '\t')
full['yuva_full119.tsv'] = write_manifest('yuva_full119.tsv', yuva_rows)
i420_rows = []
for fn in ['actual_i420_306.csv', 'actual_video14.csv']:
    for r in rows_csv(ROOT / 'research/qoi-next/round12-verify/results' / fn):
        iid = r['id']; path = idx_i.get(iid)
        if path is None and iid.startswith('auto_cam'):
            path = BIN / 'data/round6/raw/auto' / (iid[len('auto_'):] + '_i420.raw')
        if path is None: raise SystemExit('missing i420 raw ' + iid)
        cat = broad_cat(iid, 'i420')
        i420_rows.append(make_row(iid, 'i420', 'full/' + cat, cat, r['width'], r['height'], path))
full['i420_full320.tsv'] = write_manifest('i420_full320.tsv', i420_rows)
rgb_rows = []
for r in rows_csv(ROOT / 'research/qoi-next/round12-verify/results/actual_rgb59.csv'):
    iid = r['id']; path = idx_r.get(iid)
    if path is None: raise SystemExit('missing rgb raw ' + iid)
    cat = broad_cat(iid, 'rgb24')
    rgb_rows.append(make_row(iid, 'rgb24', 'full/' + cat, cat, r['width'], r['height'], path))
full['rgb_full59.tsv'] = write_manifest('rgb_full59.tsv', rgb_rows)
for layout, fn in [('rgba32','new4_rgba.tsv'), ('i420','new4_i420.tsv'), ('yuva420p','new4_yuva.tsv')]:
    full[fn] = write_manifest(fn, new_rows[layout])

# ---- BearSheet r13n00 from ignored alpha14 raw ----
r13_meta = rows_csv(ROOT / 'research/qoi-next/round13-newdata/results/r13_items.csv')[0]
bear_rows = []
for layout, fn in [('rgba32','rgba32.raw'), ('i420','i420.raw'), ('yuva420p','yuva420p.raw')]:
    row = make_row('r13n00', layout, 'bear/r13n00', 'character_sheet', r13_meta['width'], r13_meta['height'],
                   BIN / 'build-alpha14/raw/r13n00' / fn)
    bear_rows.append(row)
    if layout == 'rgba32': full['bear_rgba.tsv'] = write_manifest('bear_rgba.tsv', [row])
    elif layout == 'i420': full['bear_i420.tsv'] = write_manifest('bear_i420.tsv', [row])
    else: full['bear_yuva.tsv'] = write_manifest('bear_yuva.tsv', [row])

# ---- fixed stratified small sets (selection rule declared before timing) ----
# Start from the perf13 main set for continuity, add min/median/max recorded-compression
# items per source group, then min/max items per content category, cap 32 items.
mainmaps = {'rgb24':'rgb_main.tsv', 'rgba32':'rgba_main.tsv', 'i420':'i420_main.tsv', 'yuva420p':'yuva_main.tsv'}
fullsets = {'rgb24':('rgb_full59.tsv','rgb_full59'), 'rgba32':('rgba_full148.tsv','rgba_full148'),
            'i420':('i420_full320.tsv','i420_full320'), 'yuva420p':('yuva_full119.tsv','yuva_full119')}
strat = {}
for layout, (mf, expkey) in fullsets.items():
    mfrows = rows_csv(OUT / mf, '\t')
    by_id = {r['id']: r for r in mfrows}
    main_ids = [r['id'] for r in rows_csv(ROOT / 'research/qoi-next/perf13/manifests' / mainmaps[layout], '\t')]
    def ratio(r):
        e = expected[expkey].get(r['id'])
        if not e: return 1.0
        return e['copy799_bytes'] / max(1, int(r['raw_bytes']))
    selected = [i for i in main_ids if i in by_id]
    def add(i):
        if i not in selected and i in by_id and len(selected) < 32: selected.append(i); return True
        return False
    def srcgroup(r):
        return r['stratum'].split('/', 1)[0] if '/' in r['stratum'] else r['category']
    groups = {}
    for r in mfrows: groups.setdefault(srcgroup(r), []).append(r)
    for g in sorted(groups):
        rem = sorted([r for r in groups[g] if r['id'] not in selected], key=lambda r: (ratio(r), r['id']))
        if not rem: continue
        for idx in sorted(set([0, len(rem)//2, len(rem)-1])):
            if len(selected) < 32: add(rem[idx]['id'])
    cats = {}
    for r in mfrows: cats.setdefault(r['category'], []).append(r)
    for cat in sorted(cats):
        rem = sorted([r for r in cats[cat] if r['id'] not in selected], key=lambda r: (ratio(r), r['id']))
        if not rem: continue
        add(rem[0]['id'])
        if len(selected) < 32: add(rem[-1]['id'])
    rows = [dict(by_id[i], stratum='strat/' + by_id[i]['category']) for i in selected]
    name = strat[layout] = {'rgb24':'rgb_strat.tsv','rgba32':'rgba_strat.tsv','i420':'i420_strat.tsv','yuva420p':'yuva_strat.tsv'}[layout]
    info = write_manifest(name, rows)
    rr = [ratio(r) for r in rows]
    info['selection_rule'] = 'perf13 main + per-source-group min/median/max ratio + per-category min/max ratio, cap 32; recorded compression ratio only (no timing)'
    info['compression_ratio_min_median_max'] = [min(rr), sorted(rr)[len(rr)//2], max(rr)]
    full[name] = info

# raw audit and summary
audit = []
for name, info in sorted(full.items()):
    for r in rows_csv(OUT / name, '\t'):
        p = ROOT / r['raw_path']
        actual = p.stat().st_size; digest = file_sha(p)
        ok = (actual == int(r['raw_bytes']) and digest == r['raw_sha256'])
        audit.append({'manifest': name, 'id': r['id'], 'layout': r['layout'], 'raw_bytes': actual,
                      'raw_sha256': digest, 'audit_ok': int(ok)})
        if not ok: raise SystemExit(f'raw audit failed {name} {r["id"]}')
with open(RES / 'manifest_audit.csv', 'w', encoding='utf-8', newline='\n') as f:
    w = csv.DictWriter(f, fieldnames=list(audit[0].keys())); w.writeheader(); w.writerows(audit)
(RES / 'expected_full.json').write_text(json.dumps(expected, ensure_ascii=False, indent=1) + '\n', encoding='utf-8')
summary = {'caveat': 'Existing design/regression corpora only; not a new holdout. Raw paths are relative to worktree root.',
           'manifests': {k: {kk: vv for kk, vv in v.items() if kk != 'ids'} for k, v in full.items()},
           'recorded_expected_items': {k: len(v) for k, v in expected.items()},
           'raw_audit_rows': len(audit), 'raw_audit_failures': sum(1 - r['audit_ok'] for r in audit)}
(RES / 'manifest_summary.json').write_text(json.dumps(summary, ensure_ascii=False, indent=1) + '\n', encoding='utf-8')
print(json.dumps(summary, ensure_ascii=False, indent=1))
