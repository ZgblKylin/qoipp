#!/usr/bin/env python3
"""Freeze round13-newdata selection before any codec run. Only Qt original bear character sheet qualifies."""
from __future__ import annotations
import csv, hashlib, json, os, re
from collections import defaultdict
from pathlib import Path
from PIL import Image
import numpy as np

ROOT = Path(__file__).resolve().parents[3]
BUILD = ROOT / 'bin' / 'qoi-next-research' / 'build-round13-newdata'
RES = ROOT / 'research' / 'qoi-next' / 'round13-newdata' / 'results'
RES.mkdir(parents=True, exist_ok=True)
cand_data = json.loads((BUILD / 'inventory_candidates.json').read_text(encoding='utf-8'))['candidates']
exclusions = json.loads((BUILD / 'exclusions.json').read_text(encoding='utf-8'))
forbidden = set(exclusions['union_forbidden_shas'])
old_paths = set(exclusions['source_paths']); old_parents = set(exclusions['source_parents'])
fam_rxs = [re.compile(x, re.I) for x in exclusions.get('family_path_regexes', [])]

def npath(p): return os.path.normcase(os.path.normpath(p))
def nparen(p): return os.path.normcase(os.path.dirname(os.path.normpath(p)))

# Eligible: the single original multi-pose character illustration sheet. Other bear-family items are
# strips/layers/title/UI effects of the same character/series (same family, not independent) and are recorded separately.
FAMILY = 'qt_bear_character_illustration_sheet'
CATEGORY = 'original_character_artwork'
SEL_RX = re.compile(r'[\\/]imageelements[\\/](?:content|pics)[\\/]BearSheet\.png$', re.I)
BEAR_FAMILY_RX = re.compile(r'[\\/](?:Bear(?:Sheet|[0-9AB])|bear_(?:black|brown|eyes_blue|eyes_brown|eyes_green|fur_gray|fur_orange|fur_pink|polar|tiles)|title)\.png$', re.I)

by_sha = defaultdict(list)
for c in cand_data:
    if c['pool'] != 'qt_5_6_rescan': continue
    if SEL_RX.search(c['path']): by_sha[c['source_sha256']].append(c)
print('selected-sha count', len(by_sha), {k[:12]: len(v) for k,v in by_sha.items()})
assert len(by_sha) == 1, by_sha.keys()
sha, copies = next(iter(by_sha.items()))
copies.sort(key=lambda x: npath(x['path']))
rep = copies[0]
assert npath(rep['path']) not in old_paths and nparen(rep['path']) not in old_parents
assert sha not in forbidden
assert not any(rx.search(rep['path']) for rx in fam_rxs)
p = rep['path']; raw = Path(p).read_bytes(); assert hashlib.sha256(raw).hexdigest() == sha
im = Image.open(p); assert im.format == 'PNG' and im.size == (rep['w'], rep['h'])
w, h = im.size
rgba = np.frombuffer(im.convert('RGBA').tobytes(), dtype=np.uint8).reshape(h, w, 4)
a = rgba[:, :, 3]; hist = np.bincount(a.ravel(), minlength=256)
amin = int(np.nonzero(hist)[0][0]); amax = int(np.nonzero(hist)[0][-1]); au = int((hist > 0).sum())
px = int(w*h); nz = int(hist[0]); nf = int(hist[255]); np_ = px - nz - nf
K_rgba = int(len(np.unique(rgba.reshape(-1, 4), axis=0)))
K_rgb = int(len(np.unique(rgba[:, :, :3].reshape(-1, 3), axis=0)))
tr = rgba[a == 0, :3]
hidden_nonzero = int(np.count_nonzero(np.any(tr != 0, axis=1)))
hidden_unique = int(len(np.unique(tr, axis=0))) if len(tr) else 0
hidden_rgb_sha = hashlib.sha256(tr.tobytes()).hexdigest() if len(tr) else hashlib.sha256(b'').hexdigest()
assert amin < 255 and au > 1 and 16 <= w <= 8192 and 16 <= h <= 8192 and 4096 <= px <= 16777216 and len(raw) <= 25000000
item = dict(rep)
item.update({'id': 'r13n00', 'category': CATEGORY, 'family': FAMILY, 'form': 'character_sheet', 'source_mode': im.mode,
             'alpha_min': amin, 'alpha_max': amax, 'alpha_unique': au,
             'alpha_zero_pct': round(100.0*nz/px, 4), 'alpha_full_pct': round(100.0*nf/px, 4), 'alpha_partial_pct': round(100.0*np_/px, 4),
             'K_rgba': K_rgba, 'K_rgb': K_rgb, 'hidden_transparent_pixels': int(len(tr)), 'hidden_nonzero_rgb_pixels': hidden_nonzero,
             'hidden_unique_rgb': hidden_unique, 'hidden_rgb_sha256': hidden_rgb_sha,
             'copies': len(copies), 'canonical_path': p, 'copy_paths': [c['path'] for c in copies]})
# same-family / related excluded bear assets (unique source SHAs not selected)
alt = {}
for c in cand_data:
    if c['pool'] != 'qt_5_6_rescan': continue
    if BEAR_FAMILY_RX.search(c['path']) and c['source_sha256'] != sha:
        alt.setdefault(c['source_sha256'], []).append(c)
alternates = []
for s, cs in sorted(alt.items()):
    cs.sort(key=lambda x: npath(x['path']))
    r = cs[0]
    alternates.append({'category': CATEGORY, 'family': FAMILY, 'source_sha256': s, 'path': r['path'], 'width': r['w'], 'height': r['h'], 'pixels': r['pixels'],
                       'alpha_zero_pct': r['alpha_zero_pct'], 'alpha_partial_pct': r['alpha_partial_pct'], 'source_bytes': r['bytes'], 'copies': len(cs),
                       'reason_excluded': 'same_character_series_or_component_or_ui_effect_not_independent_not_standalone_artwork'})
sel = {'schema': 'qoi-next-round13-selection-frozen-v1',
       'note': 'IGNORED local paths; selection frozen before any codec run. Representative is the single eligible original character illustration sheet in the Qt bear family; same-character strips/layers/title/UI effects are excluded as not independent/standalone.',
       'items': [item], 'same_family_excluded_eligible_alternates': alternates}
(BUILD / 'selection_frozen.json').write_text(json.dumps(sel, indent=1, ensure_ascii=False), encoding='utf-8')
cols = ['id','category','family','form','width','height','pixels','K_rgba','K_rgb','source_mode','alpha_min','alpha_max','alpha_unique','alpha_zero_pct','alpha_full_pct','alpha_partial_pct','source_bytes','source_sha256','hidden_transparent_pixels','hidden_nonzero_rgb_pixels','hidden_unique_rgb','hidden_rgb_sha256','copies']
with (RES / 'r13_selection_anonymous.csv').open('w', encoding='utf-8', newline='') as f:
    wr = csv.writer(f); wr.writerow(cols)
    wr.writerow([item['id'], item['category'], item['family'], item['form'], item['w'], item['h'], item['pixels'], item['K_rgba'], item['K_rgb'], item['source_mode'], item['alpha_min'], item['alpha_max'], item['alpha_unique'], item['alpha_zero_pct'], item['alpha_full_pct'], item['alpha_partial_pct'], item['bytes'], item['source_sha256'], item['hidden_transparent_pixels'], item['hidden_nonzero_rgb_pixels'], item['hidden_unique_rgb'], item['hidden_rgb_sha256'], item['copies']])
with (RES / 'r13_same_family_excluded.csv').open('w', encoding='utf-8', newline='') as f:
    fields = ['category','family','source_sha256','width','height','pixels','alpha_zero_pct','alpha_partial_pct','source_bytes','copies','reason_excluded']
    wr = csv.DictWriter(f, fieldnames=fields); wr.writeheader()
    for a in alternates:
        wr.writerow({k: a[k] for k in fields})
print(json.dumps({k: v for k, v in item.items() if k not in ('copy_paths',)}, indent=1, default=str))
print('alternates', len(alternates), [(a['width'], a['height'], a['source_sha256'][:10]) for a in alternates])
