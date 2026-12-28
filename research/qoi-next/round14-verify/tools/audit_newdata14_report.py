#!/usr/bin/env python3
import csv, hashlib, json, os, re, sys
from pathlib import Path
ROOT = Path('E:/Git/qoipp/.agents/worktrees/feat-qoi-next')
ND = ROOT / 'research/qoi-next/round14-newdata'; RES = ND / 'results'
BUILD = ROOT / 'bin/qoi-next-research/build-alpha14'
def sha(p):
    h = hashlib.sha256()
    with open(p, 'rb') as f:
        for b in iter(lambda: f.read(1 << 20), b''): h.update(b)
    return h.hexdigest()
def rows(p):
    with open(p, encoding='utf-8', newline='') as f: return list(csv.DictReader(f))
out = {'checks': {}, 'findings': []}
def ck(k, v, d=None):
    out['checks'][k] = bool(v)
    if not v: out['findings'].append({'check': k, 'detail': d})
summary = json.loads((RES / 'r14n_summary.json').read_text(encoding='utf-8'))
sel = rows(RES / 'r14n_selection_anonymous.csv'); items = rows(RES / 'r14n_items.csv'); codecs = rows(RES / 'r14n_codecs.csv')
# tool hashes
th = json.loads((RES / 'r14n_tool_hashes.json').read_text(encoding='utf-8'))
bad = []
for k, v in th.items():
    if not isinstance(v, dict) or 'path' not in v: continue
    p = ROOT / v['path']
    if not p.exists() or sha(p) != v['sha256']: bad.append((k, v['path']))
ck('tool_hashes', not bad, bad)
ck('merged_header_expected', th.get('merged_header_match') is True and th.get('expected_merged_header_sha256') == 'c514d01a12b5ee269de2ab052b164ffe2bb46aa13ba9c403ba757b740a6692f5')
# summary totals
tot = lambda col, rs=items: sum(int(r[col]) for r in rs)
raw = {'rgba32_bytes': tot('rgba32_bytes'), 'i420_bytes': tot('i420_bytes'), 'alpha_bytes': tot('alpha_bytes'), 'yuva420p_bytes': tot('yuva420p_bytes')}
ck('summary_raw_totals', raw == summary['raw_bytes'], raw)
hidden = {'hidden_transparent_pixels': sum(int(r['hidden_transparent_pixels']) for r in sel), 'hidden_nonzero_rgb_pixels': sum(int(r['hidden_nonzero_rgb_pixels']) for r in sel), 'hidden_unique_rgb_sum_not_global': sum(int(r['hidden_unique_rgb']) for r in sel), 'total_pixels': sum(int(r['pixels']) for r in sel), 'total_source_png_bytes': sum(int(r['source_bytes']) for r in sel)}
ck('summary_hidden_totals', all(summary['alpha_hidden'].get(k) == v for k, v in hidden.items()) and summary['alpha_hidden']['hidden_rgb_preserved_all'] is True, hidden)
lic = {}
for r in sel: lic[r.get('license', '')] = lic.get(r.get('license', ''), 0) + 0
frozen = json.loads((BUILD / 'newdata14/selection_frozen.json').read_text(encoding='utf-8'))['selected']
lic = {}
for s in frozen: lic[s['license']] = lic.get(s['license'], 0) + 1
ck('summary_licenses_selected', lic == summary['licenses_selected'], lic)
ck('summary_binary_alpha', sorted(r['id'] for r in sel if int(r['alpha_unique']) == 2) == summary['selection']['binary_alpha_items'] == ['r14n00', 'r14n05'])
ck('summary_selection', summary['selection']['qualified'] == 9 and summary['selection']['selected'] == 8 and summary['selection']['selected_ids'] == ['r14n%02d' % i for i in range(8)] and summary['selection']['category_counts_selected'] == {'natural_cutout': 8})
ck('summary_codecs', summary['codecs']['rgba24_bytes'] == 30057193 and summary['codecs']['qoi_bytes'] == 34642328 and summary['codecs']['yuva15_bytes'] == 13168203 and summary['codecs']['qoy4_bytes'] == 14929378 and summary['codecs']['qoy3_bytes'] == 14498448 and summary['codecs']['rgba_wins'] == 8 and summary['codecs']['yuva_wins'] == 8 and summary['codecs']['strict_failures'] == [])
# REPORT numeric presence
rep = (ND / 'REPORT.md').read_text(encoding='utf-8')
need = ['30,057,193', '34,642,328', '13.2356%', '13,168,203', '14,929,378', '11.7967%', '14,498,448', '20,720,861', '20,685,573', 'r14n00', 'r14n05', 'c514d01a', '8 项']
miss = [x for x in need if x not in rep]
ck('report_key_numbers_present', not miss, miss)
# leak scan on tracked results (allow generic API hostname; reject source URLs/titles/local absolute paths)
leaks = []
for p in sorted(list(RES.glob('*')) + [ND / 'REPORT.md']):
    if not p.is_file(): continue
    t = p.read_text(encoding='utf-8', errors='replace')
    for pat in ['http://', 'https://', 'E:\\\\', '/mnt/', 'File:']:
        if pat in t: leaks.append((p.name, pat))
ck('tracked_anonymous_no_leaks', not leaks, leaks)
# metadata counts light check
meta = json.loads((BUILD / 'newdata/commons_meta.json').read_text(encoding='utf-8'))
titles = set()
for v in meta.get('cats', {}).values(): titles.update(v.get('files', []))
for v in meta.get('searches', {}).values(): titles.update(v.get('files', []))
ck('commons_titles_count', len(titles) == summary['network']['commons']['titles_listed'], len(titles))
cats = meta.get('cats', {})
cat_counts = {k: len(v.get('files', [])) for k, v in cats.items()}
ck('commons_category_counts', cat_counts == summary['network']['commons']['category_file_counts'], {k: (cat_counts.get(k), summary['network']['commons']['category_file_counts'].get(k)) for k in set(cat_counts) | set(summary['network']['commons']['category_file_counts']) if cat_counts.get(k) != summary['network']['commons']['category_file_counts'].get(k)})
filt = (BUILD / 'newdata/commons_filtered.tsv').read_text(encoding='utf-8').strip().splitlines()
ck('commons_filtered_rows', len(filt) - 1 == summary['network']['commons']['metadata_filtered_png_license_size'], len(filt) - 1)
res = {'checks': len(out['checks']), 'failed': [k for k, v in out['checks'].items() if not v], 'findings': out['findings'], 'hidden': hidden, 'raw': raw, 'licenses': lic}
out['result'] = res
(ROOT / 'research/qoi-next/round14-verify/results/newdata_summary_report_audit.json').write_text(json.dumps(out, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
print(json.dumps(res, ensure_ascii=False, indent=2))
sys.exit(0 if not res['failed'] else 1)
