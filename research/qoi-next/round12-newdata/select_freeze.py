#!/usr/bin/env python3
"""Freeze round12-natural selection before any codec run; deterministic family dedupe by source SHA."""
from __future__ import annotations
import csv, hashlib, json, os, re
from collections import defaultdict
from pathlib import Path
from PIL import Image
import numpy as np

ROOT = Path(__file__).resolve().parents[3]
BUILD = ROOT / 'bin' / 'qoi-next-research' / 'build-round12-newdata'
RES = ROOT / 'research' / 'qoi-next' / 'round12-newdata' / 'results'
RES.mkdir(exist_ok=True)
cand_data = json.loads((BUILD / 'inventory_candidates.json').read_text(encoding='utf-8'))['candidates']
exclusions = json.loads((BUILD / 'exclusions.json').read_text(encoding='utf-8'))
forbidden = set(exclusions['union_forbidden_shas'])
old_paths = set(exclusions['source_paths']); old_parents = set(exclusions['source_parents'])

# Semantic classification of the very small set of natural/photographic candidates found by directory+visual review.
# Each family is (normalized asset family, category, path regex).  Same directory / series / copies = one family.
FAMILIES = [
  ('qt_leaf_photo_cutouts', 'natural_cutout', r'[\\/]examples[\\/]quick[\\/]particles[\\/](?:images|affectors[\\/]images)[\\/]realLeaf[1-4]\.png$'),
  ('qt_photographic_object_cutouts', 'natural_cutout', r'[\\/]skia[\\/]resources[\\/]images[\\/](?:yellow_rose|ducky)\.png$'),
  ('qt3d_solarsystemscope_texture_maps', 'texture_material', r'[\\/]planets-qml[\\/]images[\\/]solarsystemscope[\\/](?:earthcloudmapcolortrans|saturnringcolortrans)\.png$'),
  ('qt3d_nasa_uranus_ring', 'texture_material', r'[\\/]planets-qml[\\/]images[\\/]nasa[\\/]uranusringcolortrans\.png$'),
]
by_family = defaultdict(dict)
for r in cand_data:
    for fam, cat, rx in FAMILIES:
        if re.search(rx, r['path'], re.I):
            by_family[(fam, cat)].setdefault(r['source_sha256'], []).append(r)
chosen = []
alternates = []
for (fam, cat), assets in sorted(by_family.items()):
    shas = sorted(assets)
    rep_sha = shas[0]
    for sha in shas:
        # canonical copy = lexicographically smallest local path among identical bytes
        rr = sorted(assets[sha], key=lambda x: x['path'])[0]
        (chosen if sha == rep_sha else alternates).append({'family': fam, 'category': cat, 'source_sha256': sha, 'path': rr['path'], 'w': rr['w'], 'h': rr['h'], 'pixels': rr['pixels'], 'bytes': rr['bytes'], 'copies': len(assets[sha])})
# assign anonymous IDs: category priority then source SHA
priority = {'natural_cutout': 0, 'original_character_artwork': 1, 'texture_material': 2}
chosen.sort(key=lambda x: (priority[x['category']], x['source_sha256']))
items = []
for i, r in enumerate(chosen):
    iid = f'r12n{i:02d}'
    p = r['path']
    raw = Path(p).read_bytes()
    sha = hashlib.sha256(raw).hexdigest(); assert sha == r['source_sha256']
    im = Image.open(p); assert im.format == 'PNG'
    w, h = im.size; assert (w, h) == (r['w'], r['h'])
    rgba = im.convert('RGBA')
    arr = np.frombuffer(rgba.tobytes(), dtype=np.uint8).reshape(h, w, 4)
    a = arr[:, :, 3]; hist = np.bincount(a.ravel(), minlength=256)
    amin = int(np.nonzero(hist)[0][0]); amax = int(np.nonzero(hist)[0][-1]); au = int((hist > 0).sum())
    px = int(w*h); nz = int(hist[0]); nf = int(hist[255]); np_ = px - nz - nf
    K_rgba = int(len(np.unique(arr.reshape(-1, 4), axis=0)))
    K_rgb = int(len(np.unique(arr[:, :, :3].reshape(-1, 3), axis=0)))
    tr = arr[a == 0, :3]
    hidden_nonzero = int(np.count_nonzero(np.any(tr != 0, axis=1)))
    hidden_unique = int(len(np.unique(tr, axis=0))) if len(tr) else 0
    hidden_rgb_sha = hashlib.sha256(tr.tobytes()).hexdigest() if len(tr) else hashlib.sha256(b'').hexdigest()
    assert amin < 255 and au > 1 and 16 <= w <= 8192 and 16 <= h <= 8192 and 4096 <= px <= 16777216 and len(raw) <= 25000000
    assert sha not in forbidden
    assert os.path.normcase(os.path.normpath(p)) not in old_paths
    assert os.path.normcase(os.path.dirname(os.path.normpath(p))) not in old_parents
    it = dict(r)
    it.update({'id': iid, 'source_mode': im.mode, 'alpha_min': amin, 'alpha_max': amax, 'alpha_unique': au,
               'alpha_zero_pct': round(100.0*nz/px, 4), 'alpha_full_pct': round(100.0*nf/px, 4), 'alpha_partial_pct': round(100.0*np_/px, 4),
               'K_rgba': K_rgba, 'K_rgb': K_rgb, 'hidden_transparent_pixels': int(len(tr)), 'hidden_nonzero_rgb_pixels': hidden_nonzero,
               'hidden_unique_rgb': hidden_unique, 'hidden_rgb_sha256': hidden_rgb_sha})
    items.append(it)
assert len(items) == 4 and len({x['source_sha256'] for x in items}) == 4 and len({os.path.dirname(x['path']) for x in items}) == 4
mom = {'schema': 'qoi-next-round12-selection-frozen-v1', 'note': 'IGNORED local paths; selection frozen before any codec run. Representative within a family is the lexicographically smallest source SHA-256 of the semantically eligible assets; canonical copy is the lexicographically smallest path among byte-identical copies.', 'items': items, 'same_family_excluded_eligible_alternates': alternates}
(BUILD / 'selection_frozen.json').write_text(json.dumps(mom, indent=1, ensure_ascii=False), encoding='utf-8')
cols = ['id','category','family','width','height','pixels','K_rgba','K_rgb','source_mode','alpha_min','alpha_max','alpha_unique','alpha_zero_pct','alpha_full_pct','alpha_partial_pct','source_bytes','source_sha256','hidden_transparent_pixels','hidden_nonzero_rgb_pixels','hidden_unique_rgb','hidden_rgb_sha256']
with (RES / 'r12_selection_anonymous.csv').open('w', encoding='utf-8', newline='') as f:
    wr = csv.writer(f); wr.writerow(cols)
    for it in items: wr.writerow([it['id'], it['category'], it['family'], it['w'], it['h'], it['pixels'], it['K_rgba'], it['K_rgb'], it['source_mode'], it['alpha_min'], it['alpha_max'], it['alpha_unique'], it['alpha_zero_pct'], it['alpha_full_pct'], it['alpha_partial_pct'], it['bytes'], it['source_sha256'], it['hidden_transparent_pixels'], it['hidden_nonzero_rgb_pixels'], it['hidden_unique_rgb'], it['hidden_rgb_sha256']])
print(json.dumps([{'id': x['id'], 'category': x['category'], 'family': x['family'], 'w': x['w'], 'h': x['h'], 'pixels': x['pixels'], 'K_rgba': x['K_rgba'], 'K_rgb': x['K_rgb'], 'alpha_min': x['alpha_min'], 'alpha_unique': x['alpha_unique'], 'zero_pct': x['alpha_zero_pct'], 'partial_pct': x['alpha_partial_pct'], 'hidden_nonzero_rgb_pixels': x['hidden_nonzero_rgb_pixels'], 'hidden_unique_rgb': x['hidden_unique_rgb'], 'sha': x['source_sha256'][:16]} for x in items], indent=1))
print('alternates same-family:', [(a['family'], a['source_sha256'][:10]) for a in alternates])
