#!/usr/bin/env python3
"""Build deterministic perf13 manifests from read-only previous-round corpora."""
import csv, hashlib, json, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
BIN = ROOT / 'bin' / 'qoi-next-research'
OUT = ROOT / 'research' / 'qoi-next' / 'perf13' / 'manifests'
OUT.mkdir(parents=True, exist_ok=True)

catalog = {'rgb24': {}, 'rgba32': {}, 'i420': {}, 'yuva420p': {}}

def rel(p):
    return Path(p).resolve().relative_to(ROOT).as_posix()

def add(layout, item_id, stratum, category, w, h, path, sha_meta=None, bytes_meta=None):
    p = Path(path)
    if not p.is_absolute():
        p = ROOT / p
    if not p.is_file():
        raise SystemExit(f'missing raw {item_id} {layout}: {p}')
    size = p.stat().st_size
    if bytes_meta is not None and size != int(bytes_meta):
        raise SystemExit(f'size mismatch {item_id} {layout}: {size} != {bytes_meta}')
    if item_id in catalog[layout]:
        raise SystemExit(f'duplicate {layout} {item_id}')
    # SHA-256 is computed lazily only for items that enter an output manifest.
    catalog[layout][item_id] = {
        'id': item_id, 'layout': layout, 'stratum': stratum, 'category': category,
        'width': int(w), 'height': int(h), 'raw_path': rel(p), 'raw_bytes': size,
        'raw_sha256': None, '_sha_meta': sha_meta, '_path': p,
    }

# round6/7/8 RGB + I420 from the original manifests
for rnd in (6, 7, 8):
    d = json.load(open(BIN / 'data' / f'round{rnd}' / 'manifest.json', encoding='utf-8'))
    for it in d['items']:
        for layout in ('rgb24', 'i420'):
            lay = it['layouts'].get(layout)
            if not lay:
                continue
            add(layout, it['id'], it['category'], it['group'], it['width'], it['height'],
                BIN / 'data' / f'round{rnd}' / lay['path'], lay.get('sha256'), lay['bytes'])

# round8 UI-control synthetic screenshots
for r in csv.DictReader(open(BIN / 'data' / 'round8' / 'ui_control' / 'manifest.csv', encoding='utf-8')):
    for layout, raw_key, sh_key, b_key in (('rgb24', 'rgb24_raw', 'rgb24_sha256', 'rgb24_bytes'),
                                           ('i420', 'i420_raw', 'i420_sha256', 'i420_bytes')):
        add(layout, r['id'], 'ui_control', 'ui_control_' + r['layout_name'], r['width'], r['height'],
            BIN / 'data' / 'round8' / 'ui_control' / r[raw_key], r[sh_key], r[b_key])

# Alpha corpus: old45 (15 legacy + 3 round8 + 27 r9) + 74 round10 + 25 round11
a9 = json.load(open(BIN / 'build-alpha9' / 'round3_alpha_rebuild' / 'manifest.json', encoding='utf-8'))
for it in a9['items']:
    for layout, fn in (('rgba32', 'rgba32.raw'), ('yuva420p', 'yuva420p.raw')):
        f = it['files'][fn]
        add(layout, it['name'], 'old45/' + it['category'], it['category'], it['width'], it['height'],
            ROOT / f['path'], f.get('sha256'), f.get('bytes'))
r8d = json.load(open(BIN / 'data' / 'round8' / 'manifest.json', encoding='utf-8'))
r8map = {it['id']: it for it in r8d['items']}
for iid in ('r8win00', 'r8game09', 'r8game11'):
    it = r8map[iid]
    base = BIN / 'build-alpha9' / 'round8_alpha' / iid
    for layout, fn in (('rgba32', 'rgba32.raw'), ('yuva420p', 'yuva420p.raw')):
        add(layout, iid, 'old45/round8_alpha', 'round8_alpha', it['width'], it['height'], base / fn)
for r in csv.DictReader(open(ROOT / 'research/qoi-next/round9-newdata/results/alpha_new_items.csv', encoding='utf-8')):
    base = BIN / 'data' / 'round9' / 'alpha' / r['id']
    for layout, fn, sh_key, b_key in (('rgba32', 'rgba32.raw', 'rgba32_sha256', 'rgba32_bytes'),
                                      ('yuva420p', 'yuva420p.raw', 'yuva420p_sha256', 'yuva420p_bytes')):
        add(layout, r['id'], 'old45/r9_alpha', 'r9_alpha', r['width'], r['height'], base / fn, r[sh_key], r[b_key])

r10_rows = list(csv.DictReader(open(ROOT / 'research/qoi-next/round10-newdata/results/newdata_items.csv', encoding='utf-8')))
for r in r10_rows:
    base = BIN / 'build-round10-newdata' / 'raw' / r['id']
    for layout, fn, sh_key, b_key in (('rgba32', 'rgba32.raw', 'rgba32_sha256', 'rgba32_bytes'),
                                      ('yuva420p', 'yuva420p.raw', 'yuva420p_sha256', 'yuva420p_bytes')):
        add(layout, r['id'], 'new74/' + r['group'], r['group'], r['width'], r['height'], base / fn, r[sh_key], r[b_key])

r11_rows = list(csv.DictReader(open(ROOT / 'research/qoi-next/round11-newdata/results/r11_items.csv', encoding='utf-8')))
for r in r11_rows:
    base = BIN / 'build-round11-newdata' / 'raw' / r['id']
    add('rgba32', r['id'], 'new25/' + r['bucket'], r['bucket'], r['width'], r['height'],
        base / 'rgba32.raw', r['rgba32_sha256'], r['rgba32_bytes'])
    add('yuva420p', r['id'], 'new25/' + r['bucket'], r['bucket'], r['width'], r['height'],
        base / 'yuva420p.raw', r['yuva420p_sha256'], r['yuva420p_bytes'])

copy_rows = list(csv.DictReader(open(BIN / 'review-rate12' / 'copy799' / 'actual.csv', encoding='utf-8')))
copy_ids = [r['item'] for r in copy_rows]
assert len(copy_ids) == 144 and len(set(copy_ids)) == 144
assert all(i in catalog['rgba32'] for i in copy_ids)

HEADER = ['id', 'layout', 'stratum', 'category', 'width', 'height', 'raw_path', 'raw_bytes', 'raw_sha256']
sha_cache = {}

def file_sha(p):
    key = str(p)
    if key in sha_cache:
        return sha_cache[key]
    h = hashlib.sha256()
    with open(p, 'rb') as f:
        while True:
            b = f.read(4 * 1024 * 1024)
            if not b:
                break
            h.update(b)
    sha_cache[key] = h.hexdigest()
    return sha_cache[key]

def write_manifest(name, rows):
    seen = set()
    for row in rows:
        if '_path' in row:
            actual = file_sha(row['_path'])
            if row['_sha_meta'] and actual != row['_sha_meta']:
                raise SystemExit(f"sha mismatch {row['id']} {row['layout']}: {actual} != {row['_sha_meta']}")
            row['raw_sha256'] = actual
            row['sha_meta_matched'] = (actual == row['_sha_meta']) if row['_sha_meta'] else None
    with open(OUT / name, 'w', encoding='utf-8', newline='\n') as f:
        f.write('\t'.join(HEADER) + '\n')
        for row in rows:
            if row['id'] in seen:
                raise SystemExit(f'duplicate in manifest {name}: {row["id"]}')
            seen.add(row['id'])
            f.write('\t'.join(str(row[k]) for k in HEADER) + '\n')
    total = sum(r['raw_bytes'] for r in rows)
    return {'file': name, 'items': len(rows), 'raw_bytes': total,
            'ids': [r['id'] for r in rows], 'strata': sorted(set(r['stratum'] for r in rows))}

summary = {'manifests': {}, 'caveat': 'Old design/regression corpora only; not a new holdout.'}

# Full output-verification sets
summary['manifests']['rgba_full144.tsv'] = write_manifest('rgba_full144.tsv', [catalog['rgba32'][i] for i in copy_ids])
old45 = [r['item'] for r in copy_rows if r['group'] == 'old45']
assert len(old45) == 45
new74 = [r['id'] for r in r10_rows]
assert len(new74) == 74
yuva119 = old45 + new74
summary['manifests']['yuva_full119.tsv'] = write_manifest('yuva_full119.tsv', [catalog['yuva420p'][i] for i in yuva119])

# Primary timing subsets (all even width/height so QOY native block layout has the same byte count as planar raw)
rgb_sel = [('photo06', 'photo'), ('hphoto01', 'photo'), ('win02', 'window'), ('win08', 'window'),
           ('hgame11', 'game'), ('r8screen07', 'ui_screen'), ('uic000', 'ui_control')]
i420_sel = [(i, s) for i, s in rgb_sel] + [('auto_cam02_f00', 'auto')]
rgba_sel = [('real_icon_answer', 'ui_icon'), ('r9a04', 'tiny_alpha'), ('r9a13', 'r9_alpha'),
            ('r10a00', 'char_expr'), ('r10a29', 'reaction_small'), ('r10u00', 'sysui_1080'),
            ('r11a03', 'app_graphics')]
yuva_sel = [('real_icon_answer', 'ui_icon'), ('r9a04', 'tiny_alpha'), ('r9a13', 'r9_alpha'),
            ('r10a00', 'char_expr'), ('r10a29', 'reaction_small'), ('r10u00', 'sysui_1080'),
            ('r10u05', 'sysui_2480')]

def take(layout, sel):
    rows = []
    for iid, stratum in sel:
        r = dict(catalog[layout][iid])
        r['stratum'] = stratum
        if r['width'] % 2 or r['height'] % 2:
            raise SystemExit(f'non-even {layout} {iid} {r["width"]}x{r["height"]}')
        rows.append(r)
    return rows

summary['manifests']['rgb_main.tsv'] = write_manifest('rgb_main.tsv', take('rgb24', rgb_sel))
summary['manifests']['i420_main.tsv'] = write_manifest('i420_main.tsv', take('i420', i420_sel))
summary['manifests']['rgba_main.tsv'] = write_manifest('rgba_main.tsv', take('rgba32', rgba_sel))
summary['manifests']['yuva_main.tsv'] = write_manifest('yuva_main.tsv', take('yuva420p', yuva_sel))

# Single-frame probes for us/frame (representative resolutions; chosen ex ante)
frame_sets = {
    'frame_rgb_photo_1920x1200.tsv': ('rgb24', 'hphoto01'),
    'frame_rgb_ui_1280x800.tsv': ('rgb24', 'uic000'),
    'frame_rgba_sysui_1080x1080.tsv': ('rgba32', 'r10u00'),
    'frame_rgba_char_608x920.tsv': ('rgba32', 'r10a00'),
    'frame_i420_auto4k_3840x2160.tsv': ('i420', 'auto_cam00_f00'),
    'frame_i420_ui_1280x800.tsv': ('i420', 'uic000'),
    'frame_yuva_sysui_2480x1200.tsv': ('yuva420p', 'r10u05'),
    'frame_yuva_char_608x920.tsv': ('yuva420p', 'r10a00'),
}
for name, (layout, iid) in frame_sets.items():
    summary['manifests'][name] = write_manifest(name, [catalog[layout][iid]])

# Supplementary upstream validation row (r12n00, outside primary timing sets; recorded QOI/QOY hashes exist)
r12meta = next(r for r in csv.DictReader(open(BIN / 'build-round12-newdata' / 'newdata_items.tsv', encoding='utf-8'), delimiter='\t') if r['id'] == 'r12n00')
for name, layout, fn in (('supp_r12n00_rgba.tsv', 'rgba32', 'rgba32.raw'),
                         ('supp_r12n00_i420.tsv', 'i420', 'i420.raw'),
                         ('supp_r12n00_yuva.tsv', 'yuva420p', 'yuva420p.raw')):
    p = BIN / 'build-round12-newdata' / 'raw' / 'r12n00' / fn
    row = {'id': 'r12n00', 'layout': layout, 'stratum': 'round12_new4', 'category': 'natural_cutout',
           'width': int(r12meta['width']), 'height': int(r12meta['height']),
           'raw_path': rel(p), 'raw_bytes': p.stat().st_size, 'raw_sha256': file_sha(p)}
    summary['manifests'][name] = write_manifest(name, [row])

# Raw metadata checks
summary['catalog'] = {layout: len(v) for layout, v in catalog.items()}
summary['full144_base_bytes_expected_review'] = 38929148
summary['full144_copy_bytes_expected_review'] = 38796880
summary['old45_count'] = len(old45)
summary['new74_count'] = len(new74)
summary['new25_count'] = len([i for i in copy_ids if i.startswith('r11a')])
summary['yuva119_sum_strata'] = summary['manifests']['yuva_full119.tsv']['strata']

# Compare candidate copy799 copies read-only
def sha(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()
copies = [BIN / 'review-rate12' / 'copy799' / 'qoi_next.h', ROOT / 'research/qoi-next/copy799/qoi_next.h']
summary['copy799_headers'] = {str(p.relative_to(ROOT)): sha(p) for p in copies}
summary['copy799_headers_equal'] = len(set(summary['copy799_headers'].values())) == 1
summary['formal798_sha256'] = sha(ROOT / 'research/qoi-next/c99ref12/qoi_next.h')
summary['ref873_sha256'] = sha(ROOT / 'research/qoi-next/c99ref11/qoi_next.h')
out_json = ROOT / 'research/qoi-next/perf13/results' / 'manifest_summary.json'
out_json.parent.mkdir(parents=True, exist_ok=True)
out_json.write_text(json.dumps(summary, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
print(json.dumps({k: v for k, v in summary.items() if k != 'manifests'}, ensure_ascii=False, indent=2))
for name, m in summary['manifests'].items():
    print(f"{name}: {m['items']} items, {m['raw_bytes']} bytes, strata={','.join(m['strata'])}")
