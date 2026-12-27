#!/usr/bin/env python3
"""Tracked aggregate inventory summary (no local paths)."""
from __future__ import annotations
import csv, json, os, re
from collections import Counter, defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
BUILD = ROOT / 'bin' / 'qoi-next-research' / 'build-round12-newdata'
RES = ROOT / 'research' / 'qoi-next' / 'round12-newdata' / 'results'
headers = json.loads((BUILD/'inventory_headers.json').read_text(encoding='utf-8'))
cands_d = json.loads((BUILD/'inventory_candidates.json').read_text(encoding='utf-8'))
cands = cands_d['candidates']; fullstats = cands_d['stats']
ex = json.loads((BUILD/'exclusions.json').read_text(encoding='utf-8'))
sel = json.loads((BUILD/'selection_frozen.json').read_text(encoding='utf-8'))
selected_shas = {x['source_sha256'] for x in sel['items']}
alternate_shas = {x['source_sha256'] for x in sel['same_family_excluded_eligible_alternates']}
FAMILIES = [
  ('qt_leaf_photo_cutouts', 'natural_cutout', r'[\\/]examples[\\/]quick[\\/]particles[\\/](?:images|affectors[\\/]images)[\\/]realLeaf[1-4]\.png$'),
  ('qt_photographic_object_cutouts', 'natural_cutout', r'[\\/]skia[\\/]resources[\\/]images[\\/](?:yellow_rose|ducky)\.png$'),
  ('qt3d_solarsystemscope_texture_maps', 'texture_material', r'[\\/]planets-qml[\\/]images[\\/]solarsystemscope[\\/](?:earthcloudmapcolortrans|saturnringcolortrans)\.png$'),
  ('qt3d_nasa_uranus_ring', 'texture_material', r'[\\/]planets-qml[\\/]images[\\/]nasa[\\/]uranusringcolortrans\.png$'),
]
EXCL_REASON = {
 'matlab_r2018b_sample_data': 'excluded_software_ui_icons_docs_screenshots_and_rendered_simulation_textures',
 'qt_bundle': 'excluded_software_ui_icons_docs_tests_rendered_illustrations_and_same_family_alternates',
 'wsl_arch_usr_share': 'excluded_software_icons_docs_diagrams',
 'microsoft_office_templates': 'excluded_product_logos_icons_promo_illustrations',
 'msys2_usr_share': 'excluded_mintty_icons',
 'appdata_new_software': 'excluded_app_notification_icon',
 'public_repo_allattackpreview': 'excluded_commercial_game_mod_preview',
 'windows_public_media': 'no_png_only_opaque_jpeg_wallpapers',
 'openttd_bundle': 'no_png_only_bmp',
 'public_repo_allpick': 'png_alpha_constant_or_no_size_qualified_alpha_varying',
}
pools = []
for pool, h in headers['per_pool'].items():
    st = fullstats.get(pool, {})
    rs = [r for r in cands if r['pool']==pool]
    uniq = {r['source_sha256'] for r in rs}
    seln = len(uniq & selected_shas); altn = len(uniq & alternate_shas)
    pools.append({'pool': pool, 'listed_images': h['listed_images'], 'png_files': h['png_files'], 'png_valid_signature': h['png_valid_signature'], 'png_bad_signature': h['png_bad_signature'], 'alpha_capable_png': h['alpha_capable_png'], 'png_alpha_constant': st.get('png_alpha_constant',0), 'alpha_varying_size_rejected': st.get('alpha_varying_size_rejected',0), 'alpha_varying_size_ok_records': st.get('alpha_varying_size_ok',0), 'errors': st.get('error',0), 'size_qualified_unique_source_sha': len(uniq), 'selected_items': seln, 'same_family_excluded_alternates': altn, 'excluded_unique_or_unselected': len(uniq) - seln - altn, 'exclusion_reason': EXCL_REASON.get(pool,'excluded_not_eligible')})
with (RES/'r12_inventory_pools.csv').open('w', encoding='utf-8', newline='') as f:
    wr=csv.DictWriter(f, fieldnames=list(pools[0].keys())); wr.writeheader(); wr.writerows(pools)
# anonymous same-family alternates (not included in main table)
alt_rows = []
for a in sel['same_family_excluded_eligible_alternates']:
    rs = [r for r in cands if r['source_sha256']==a['source_sha256']]
    r = sorted(rs, key=lambda x: x['path'])[0]
    alt_rows.append({'category': a['category'], 'family': a['family'], 'source_sha256': a['source_sha256'], 'width': r['w'], 'height': r['h'], 'pixels': r['pixels'], 'alpha_min': r['alpha_min'], 'alpha_unique': r['alpha_unique'], 'alpha_zero_pct': r['alpha_zero_pct'], 'alpha_partial_pct': r['alpha_partial_pct'], 'source_bytes': r['bytes'], 'reason_excluded': 'same_directory_same_family_not_independent'})
with (RES/'r12_same_family_excluded.csv').open('w', encoding='utf-8', newline='') as f:
    wr=csv.DictWriter(f, fieldnames=list(alt_rows[0].keys())); wr.writeheader(); wr.writerows(sorted(alt_rows, key=lambda x:(x['family'],x['source_sha256'])))
all_unique = {r['source_sha256'] for r in cands}
summary = {'schema':'qoi-next-round12-inventory-summary-v1', 'note':'Local purposive inventory of legitimate public/software-bundled/open-source roots; not a census, not random, no private/commercial-game/personal dirs, no network. Local paths only in ignored build dir.', 'candidate_alpha_rule':'PNG decoded straight RGBA; alpha_min < 255 and alpha_unique > 1; size limits 16<=side<=8192, 4096<=pixels<=16777216, source<=25000000 bytes', 'pools': pools, 'total_listed_images': sum(p['listed_images'] for p in pools), 'total_png_files': sum(p['png_files'] for p in pools), 'total_alpha_capable_png': sum(p['alpha_capable_png'] for p in pools), 'total_alpha_varying_size_qualified_records': len(cands), 'total_alpha_varying_size_qualified_unique_source_sha': len(all_unique), 'semantic_eligible_unique_assets_before_family_dedupe': len(selected_shas | alternate_shas), 'selected_unique_assets': len(selected_shas), 'same_family_excluded_unique_assets': len(alternate_shas), 'excluded_unique_assets': len(all_unique - selected_shas - alternate_shas), 'by_category_selected': dict(Counter(x['category'] for x in sel['items'])), 'by_family_selected': dict(Counter(x['family'] for x in sel['items'])), 'exclusion_manifest_counts': {'old_design_items': 144, 'old45_alpha9_groups': ex['counts']['alpha9_groups'], 'round10_sets': ex['counts']['round10_sets'], 'round11_items': ex['counts']['round11_selection_frozen'], 'source_paths': ex['source_paths_n'], 'source_parent_dirs': ex['source_parents_n'], 'source_shas': ex['source_shas_n'], 'raw_shas': ex['raw_shas_n'], 'union_forbidden_shas': ex['union_forbidden_shas_n']}, 'probe_negative_evidence': {'matlab_toolbox_images_imdata_png_count': 36, 'matlab_imdata_alpha_capable_png': 0, 'matlab_imdata_modes': 'RGB/L/P/1 only', 'businessCard_spiralVol_HL20_glass_alpha_constant_255': True, 'windows_public_media_listed_images': 36, 'windows_public_media_png': 0, 'windows_public_media_all_jpeg': True}, 'same_family_alternates_excluded': alt_rows}
(RES/'r12_inventory_summary.json').write_text(json.dumps(summary, indent=1, ensure_ascii=False), encoding='utf-8')
print(json.dumps({k:v for k,v in summary.items() if k not in ('pools','same_family_alternates_excluded')}, indent=1))
for p in pools: print(p)
print('alternates', [(x['family'], x['source_sha256'][:10], x['width'], x['height']) for x in alt_rows])
