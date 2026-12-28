#!/usr/bin/env python3
"""Tracked aggregate inventory summary (no local paths)."""
from __future__ import annotations
import csv, json, re
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
BUILD = ROOT / 'bin' / 'qoi-next-research' / 'build-round13-newdata'
RES = ROOT / 'research' / 'qoi-next' / 'round13-newdata' / 'results'
headers = json.loads((BUILD/'inventory_headers.json').read_text(encoding='utf-8'))
cands_d = json.loads((BUILD/'inventory_candidates.json').read_text(encoding='utf-8'))
cands = cands_d['candidates']; fullstats = cands_d['stats']
ex = json.loads((BUILD/'exclusions.json').read_text(encoding='utf-8'))
sel = json.loads((BUILD/'selection_frozen.json').read_text(encoding='utf-8'))
selected_shas = {x['source_sha256'] for x in sel['items']}
alternate_shas = {x['source_sha256'] for x in sel['same_family_excluded_eligible_alternates']}
EXCL_REASON = {
 'qt_5_6_rescan': 'excluded_software_ui_icons_docs_screenshots_tests_example_media_and_rendered_illustrations; selected 1 original character illustration sheet',
 'matlab_rescan': 'excluded_software_ui_icons_docs_screenshots_and_rendered_simulation_visuals',
 'office_rescan': 'excluded_product_logos_icons_and_promo_onboarding_ui_illustrations',
 'wsl_usr_share_rescan': 'excluded_software_icons_docs_diagrams',
 'msys2_rescan': 'excluded_mintty_icons',
 'windows_web_rescan': 'no_png_only_opaque_jpeg_wallpapers',
 'openttd_rescan': 'no_png_only_bmp',
 'wsl_software_new': 'excluded_qt6_qml_icons_ruby_rdoc_icons_1panel_app_icons',
 'windows_apps_new': 'excluded_retroarch_menu_icons_overlays_bezel_shaders_device_frames_ides_icons_templates',
 'appdata_program_resources': 'excluded_software_icons_docs_screenshots_rendered_icon',
 'public_repos_tracked': 'excluded_project_logos',
}
pools = []
for pool, h in headers['per_pool'].items():
    st = fullstats.get(pool, {})
    rs = [r for r in cands if r['pool'] == pool]
    uniq = {r['source_sha256'] for r in rs}
    seln = len(uniq & selected_shas); altn = len(uniq & alternate_shas)
    before = h['header_passed'] + h['header_old_family_excluded'] + h['header_category_excluded'] + h['header_size_rejected']
    pools.append({'pool': pool, 'listed_images': h['listed_images'], 'png_files': h['png_files'], 'png_valid_signature': h['png_valid_signature'], 'png_bad_signature': h['png_bad_signature'],
                  'alpha_capable_png_before_filters': before, 'header_old_family_excluded': h['header_old_family_excluded'], 'header_category_excluded': h['header_category_excluded'],
                  'header_size_rejected': h['header_size_rejected'], 'header_passed_to_pillow': h['header_passed'], 'png_alpha_constant': st.get('png_alpha_constant', 0), 'errors': st.get('error', 0),
                  'alpha_varying_size_ok_records': st.get('alpha_varying_size_ok', 0), 'size_qualified_unique_source_sha': len(uniq), 'selected_items': seln,
                  'same_family_excluded_unique_assets': altn, 'excluded_unique_or_unselected': len(uniq) - seln - altn, 'exclusion_reason': EXCL_REASON.get(pool, 'excluded_not_eligible')})
with (RES/'r13_inventory_pools.csv').open('w', encoding='utf-8', newline='') as f:
    wr = csv.DictWriter(f, fieldnames=list(pools[0].keys())); wr.writeheader(); wr.writerows(pools)
with open(RES/'r13_same_family_excluded.csv', encoding='utf-8', newline='') as f:
    alt_rows = list(csv.DictReader(f))
all_unique = {r['source_sha256'] for r in cands}
summary = {
 'schema': 'qoi-next-round13-inventory-summary-v1',
 'note': 'Local purposive inventory of legitimate public/software-bundled/open-source roots; not a census, not random; no network, no private/user-media/commercial-game dirs. Local paths only in ignored build dir. Counts include repeated copies across scanned roots; unique source SHA counts dedupe bytes.',
 'candidate_alpha_rule': 'PNG decoded straight RGBA; alpha_min < 255 and alpha_unique > 1; 16<=side<=8192, 4096<=pixels<=16777216, source<=25000000 bytes',
 'pools': pools,
 'total_listed_images_sum_with_root_overlap': sum(p['listed_images'] for p in pools),
 'total_png_files': sum(p['png_files'] for p in pools),
 'total_alpha_capable_png_before_filters': sum(p['alpha_capable_png_before_filters'] for p in pools),
 'total_header_size_rejected': sum(p['header_size_rejected'] for p in pools),
 'total_header_old_family_excluded': sum(p['header_old_family_excluded'] for p in pools),
 'total_header_category_excluded': sum(p['header_category_excluded'] for p in pools),
 'total_header_passed_to_pillow': sum(p['header_passed_to_pillow'] for p in pools),
 'total_png_alpha_constant': sum(p['png_alpha_constant'] for p in pools),
 'total_errors': sum(p['errors'] for p in pools),
 'total_alpha_varying_size_qualified_records': len(cands),
 'total_alpha_varying_size_qualified_unique_source_sha': len(all_unique),
 'semantic_eligible_unique_assets_before_family_dedupe': len(selected_shas),
 'selected_unique_assets': len(selected_shas),
 'same_family_excluded_unique_assets': len(alternate_shas),
 'excluded_unique_assets': len(all_unique - selected_shas - alternate_shas),
 'by_category_selected': dict(Counter(x['category'] for x in sel['items'])),
 'by_family_selected': dict(Counter(x['family'] for x in sel['items'])),
 'exclusion_manifest_counts': {
    'old_design_items_total': 148, 'old45_alpha9_groups': ex['counts']['alpha9_groups'], 'round10_items': ex['counts']['round10_newdata_items'],
    'round11_items': ex['counts']['round11_selection_frozen'], 'round12_items': ex['counts']['round12_selection_frozen'], 'round12_same_family_excluded_assets': ex['counts']['round12_same_family_excluded'],
    'source_paths': ex['source_paths_n'], 'source_parent_dirs': ex['source_parents_n'], 'source_shas': ex['source_shas_n'], 'raw_shas': ex['raw_shas_n'], 'union_forbidden_shas': ex['union_forbidden_shas_n'],
    'explicit_family_path_regexes': ex.get('family_path_regexes', []),
 },
 'negative_evidence': {
    'qt3d_pbr_texture_material': {'png_textures_checked': 25, 'alpha_varying': 0, 'result': 'real-world American walnut / ceramic tiles / gold leaf / brushed metals / copper PBR textures are present, but every PNG alpha channel is constant 255; fail alpha_varying rule'},
    'android_studio_sample_data': {'scenic_real_photos': 20, 'format': 'WebP', 'alpha': 'opaque/non-PNG; not eligible under PNG prereg', 'avatars': '16 XML vector drawables (not raster/PNG)'},
    'cherry_studio_painting_templates': {'images': 25, 'format': 'WebP', 'result': 'AI painting-template preview images; non-PNG and AI/template category excluded'},
    'qt_tiger': {'size': '688x690', 'alpha': 'RGBA but alpha_min=alpha_max=255 (constant)', 'result': 'excluded; copy also in Docs'},
    'qt_speaker': {'size': '850x2040', 'alpha_zero_pct': 50.9076, 'result': 'rendered 3D speaker rotation-frame sheet, synthetic render not real photograph; excluded'},
    'qt_butterfly': {'size': '512x512', 'alpha_zero_pct': 81.8775, 'result': 'vector-style butterfly illustration, not a real photograph; excluded'},
    'skia_nima_robot': {'size': '512x1024', 'alpha_zero_pct': 70.2147, 'alpha_partial_pct': 6.329, 'result': 'original robot character texture atlas of disassembled body parts and effects, not a standalone character illustration; excluded'},
    'chromium_offline_dino_sprite': {'size': '2446x130', 'result': 'browser offline-error page pixel-art sprite sheet (UI/game-like software asset); excluded'},
    'qt_maroon_demo': {'result': 'open-source Qt demo game unit/tile sprites mostly 64x64 or strips; demo game UI/icon-like sprites, not standalone character illustration; excluded'},
    'qt_samegame_subattaq': {'result': 'Qt example game tiles/text/boat/explosion sprites; demo UI/game assets, not character/natural/material; excluded'},
    'office_hero_promo': {'result': 'Office product logos, onboarding/promo UI illustrations (viewed samples: WXP_Illustration, onboarding-hero); excluded as software promo UI, no characters'},
    'matlab_rendered_visuals': {'result': 'RoboticArm / robot-arm / Simulink diagrams and renders; synthetic, not natural photo/material; excluded'},
    'uv_cache_matplotlib_gift': {'result': 'Minduka_Present_Blue_Pack.png render/icon (blue gift box), not photo/character; excluded'},
    'round12_same_family': {'qt_header_candidates_excluded_by_family_path_regex': 205, 'result': 'Qt leaf/skia images/planets/chattutorial/einstein families excluded before Pillow'},
 },
 'selected_character_artwork_form': 'Qt original cartoon bear multi-pose character illustration/sprite sheet (BearSheet), 4 byte-identical copies; lead round13 decision: include as 1 new original_character_artwork item with form=character_sheet, NOT a single full-body character illustration; do not split poses into multiple items. Single standalone full-body character illustration remains 0.',
 'artwork_form': 'character_sheet',
 'single_full_body_character_illustration_selected': 0,
 'prereg_category_vs_actual_form_note': 'PREREGISTRATION category original_character_artwork described original character illustration/artwork (allowing character mascot illustration); the found asset is an original multi-pose character sheet, not a standalone full-body illustration. Per lead decision it is counted as 1 item in original_character_artwork with form=character_sheet; strict single full-body illustration count is 0.',
 'same_family_alternates_excluded': alt_rows,
}
(RES/'r13_inventory_summary.json').write_text(json.dumps(summary, indent=1, ensure_ascii=False), encoding='utf-8')
print(json.dumps({k:v for k,v in summary.items() if k not in ('pools','same_family_alternates_excluded','negative_evidence')}, indent=1))
for p in pools: print(p)
