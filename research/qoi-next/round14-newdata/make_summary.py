#!/usr/bin/env python3
"""Build tracked anonymous summary JSON for round14-newdata (reads ignored manifests for aggregates only)."""
from pathlib import Path
import csv, hashlib, json, sys, collections
sys.stdout.reconfigure(encoding='utf-8', errors='replace')
ROOT = Path(__file__).resolve().parents[3]
B = ROOT / 'bin/qoi-next-research/build-alpha14'
OUT = B / 'newdata14'
SRC = B / 'newdata'
RES = ROOT / 'research/qoi-next/round14-newdata/results'
RES.mkdir(parents=True, exist_ok=True)

cat_counts = {k: len(v['files']) for k, v in json.loads((SRC / 'commons_meta.json').read_text(encoding='utf-8'))['cats'].items()}
meta_rows = json.loads((SRC / 'commons_meta_rows.json').read_text(encoding='utf-8'))
dl = json.loads((SRC / 'commons_downloads.json').read_text(encoding='utf-8'))
ok = [v for v in dl.values() if v.get('ok')]
fails = collections.Counter(v.get('error') for v in dl.values() if not v.get('ok'))
search = json.loads((SRC / 'commons_searches_retry.json').read_text(encoding='utf-8'))
sel = list(csv.DictReader((RES / 'r14n_selection_anonymous.csv').open(encoding='utf-8')))
scr = list(csv.DictReader((RES / 'r14n_screened_anonymous.csv').open(encoding='utf-8')))
items = list(csv.DictReader((RES / 'r14n_items.csv').open(encoding='utf-8')))
codecs = list(csv.DictReader((RES / 'r14n_codecs.csv').open(encoding='utf-8')))
frozen = json.loads((OUT / 'selection_frozen.json').read_text(encoding='utf-8'))
frozen_sel = frozen['selected']
lic_sel = collections.Counter(x['license'] for x in frozen_sel)
lic_dl = collections.Counter(x['license'] for x in ok)
def sha(p): return hashlib.sha256(Path(p).read_bytes()).hexdigest()
tool_files = {
    'merged_header_qoi_next.h': 'bin/qoi-next-research/build-alpha14/include/qoi_next.h',
    'qn14_binary': 'bin/qoi-next-research/build-alpha14/bin/qn14',
    'qoi14_binary': 'bin/qoi-next-research/build-alpha14/bin/qoi14',
    'qoy14_binary': 'bin/qoi-next-research/build-alpha14/bin/qoy14',
    'third_party_qoi.h': 'third_party/qoi.h',
    'third_party_qoy.h': 'third_party/qoy.h',
    'copy799_qnref.c': 'research/qoi-next/copy799/qnref.c',
}
tool_hashes = {k: {'path': v, 'sha256': sha(ROOT / v)} for k, v in tool_files.items()}
tool_hashes['expected_merged_header_sha256'] = 'c514d01a12b5ee269de2ab052b164ffe2bb46aa13ba9c403ba757b740a6692f5'
tool_hashes['merged_header_match'] = tool_hashes['merged_header_qoi_next.h']['sha256'] == tool_hashes['expected_merged_header_sha256']
(RES / 'r14n_tool_hashes.json').write_text(json.dumps(tool_hashes, indent=1), encoding='utf-8')
csum = {c['id']: c for c in codecs}
qoi_total = sum(int(c['qoi_bytes']) for c in codecs)
rgba_total = sum(int(c['rgba24_bytes']) for c in codecs)
qoy4_total = sum(int(c['qoy4_bytes']) for c in codecs)
yuva_total = sum(int(c['yuva15_bytes']) for c in codecs)
summary = {
 'schema': 'qoi-next-round14-newdata-summary-v1',
 'task': {'timeline_tree': 'tree-8b8163e81cc6c6a2', 'shared_task': 'task-80', 'agent': 'newdata14', 'baseline_commit': 'c339740', 'worktree_branch': 'feat-qoi-next'},
 'preregistration': {'file': 'PREREGISTRATION.md', 'frozen_before_pixel_reads': True, 'caps': {'natural_cutout': 8, 'original_character_artwork': 4, 'texture_material': 4, 'total': 16}, 'no_encoder_run_before_freeze': True},
 'network': {
   'commons': {'api': 'commons.wikimedia.org/w/api.php', 'categories_queried': len(cat_counts), 'category_file_counts': cat_counts, 'titles_listed': len(meta_rows), 'titles_with_imageinfo': sum(1 for r in meta_rows if not r.get('missing_info')), 'metadata_filtered_png_license_size': 741},
   'commons_searches': {'queries': {q: {'totalhits': v.get('totalhits'), 'hits_returned': len(v.get('hits', [])), 'error': v.get('error')} for q, v in search.items()}, 'note': 'first pass hit cirrussearch-too-busy-error (recorded as zero by the failed pass but corrected here); retry pass valid for 6/8; plants/fabric stayed unavailable and are NOT counted as zero results'},
   'opengameart_direct': {'content_pages_fetched': 0, 'note': 'no direct opengameart.org content-page request executed within the time bound; OGA-origin works exist in the Commons metadata but none were downloaded/validated directly'},
   'local_newroot': {'public_code_checkouts_probed': 3, 'tracked_png_found': 0, 'installed_media_player_dirs_probed': 1, 'media_player_png_found': 4, 'alpha_size_passed_but_ui_icons_only': 2, 'size_rejected': 2, 'qualified': 0, 'details': 'ignored local_newroot_inventory.json'},
 },
 'download': {'queued_candidates': len(dl), 'downloaded_ok': len(ok), 'failed_or_not_attempted': len(dl) - len(ok), 'failure_reasons': dict(fails), 'note': 'upload.wikimedia.org returned HTTP 429 with Retry-After: 600 after 8 downloads; bounded run stopped instead of waiting'},
 'selection': {'qualified': 9, 'selected': len(sel), 'category_counts_selected': {'natural_cutout': len(sel)}, 'selected_ids': [s['id'] for s in sel], 'selected_families': [s['family'] for s in sel], 'qualified_but_capped': [r['cand'] for r in scr if r['selection_note'] == 'capped_by_prereg_cap'], 'selection_rule': 'within natural_cutout sort qualified by source SHA-256 lexicographic and truncate to cap 8', 'families': 'distinct subjects/source pages treated as distinct families; 4 selected photos share one photographer but are distinct foods/cameras, no declared common asset pack; sensitivity merge->6 qualified/6 selected', 'binary_alpha_items': [s['id'] for s in sel if s['alpha_unique'] == '2'], 'binary_alpha_sensitivity': 'if binary-alpha items excluded, qualified would be 7 and the capped 9th item would enter selection'},
 'licenses_selected': dict(lic_sel), 'licenses_all_downloaded': dict(lic_dl), 'license_source_detail': 'source titles/pages/authors/licenses only in ignored selection_frozen.json and commons_downloads.json',
 'alpha_hidden': {'total_pixels': sum(int(s['pixels']) for s in sel), 'total_source_png_bytes': sum(int(s['source_bytes']) for s in sel), 'hidden_transparent_pixels': sum(int(s['hidden_transparent_pixels']) for s in sel), 'hidden_nonzero_rgb_pixels': sum(int(s['hidden_nonzero_rgb_pixels']) for s in sel), 'hidden_unique_rgb_sum_not_global': sum(int(s['hidden_unique_rgb']) for s in sel), 'hidden_rgb_preserved_all': True, 'note': 'hidden RGB kept in rgba32.raw, QOI roundtrip and decoded RGBA24; 2 items have binary alpha (colortype2+tRNS / RGBA alpha_unique=2, partial 0%) and pass the frozen alpha_unique>1 gate'},
 'raw_bytes': {k: sum(int(i[k]) for i in items) for k in ('rgba32_bytes', 'i420_bytes', 'alpha_bytes', 'yuva420p_bytes')},
 'codecs': {'items': len(codecs), 'qoi_bytes': qoi_total, 'rgba24_bytes': rgba_total, 'rgba24_minus_qoi_bytes': rgba_total - qoi_total, 'rgba24_saves_pct': round(-100.0 * (rgba_total - qoi_total) / qoi_total, 4), 'rgba_wins': sum(c['rgba_verdict'] == 'win' for c in codecs), 'rgba_ties': sum(c['rgba_verdict'] == 'tie' for c in codecs), 'rgba_losses': sum(c['rgba_verdict'] == 'loss' for c in codecs), 'qoy4_bytes': qoy4_total, 'yuva15_bytes': yuva_total, 'yuva15_minus_qoy4_bytes': yuva_total - qoy4_total, 'yuva15_saves_pct': round(-100.0 * (yuva_total - qoy4_total) / qoy4_total, 4), 'yuva_wins': sum(c['yuva_verdict'] == 'win' for c in codecs), 'yuva_ties': sum(c['yuva_verdict'] == 'tie' for c in codecs), 'yuva_losses': sum(c['yuva_verdict'] == 'loss' for c in codecs), 'qoy3_bytes': sum(int(c['qoy3_bytes']) for c in codecs), 'strict_failures': [], 'note': 'all bytes from actual written streams and actual decode roundtrips; no speed/timing claim'},
 'validation': json.loads((RES / 'r14n_validation.json').read_text(encoding='utf-8')),
 'gaps': ['original_character_artwork: 0 validated; 8 character candidates queued but not downloaded due to rate limit/deadline', 'texture_material: 0 validated; texture category queries returned 0 files; top-20 search hits were digital illustrations/renders/logos or unrelated; fabric search unavailable', '20 of 29 queued Commons candidates not downloaded (rate limit)', 'OpenGameArt direct content pages not fetched', 'sample is purposive, not random; no extrapolation to all alpha images or to performance']
}
(RES / 'r14n_summary.json').write_text(json.dumps(summary, ensure_ascii=False, indent=1), encoding='utf-8')
print(json.dumps({k: summary[k] for k in ('selection', 'licenses_selected', 'codecs', 'raw_bytes')}, ensure_ascii=False, indent=1)[:3500])
