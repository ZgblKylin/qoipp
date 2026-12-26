#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Round-8 holdout integrity validation (anonymous outputs only): manifest/raw hashes, overlap, baseline coverage, estimates, actual YUV/RGB reconciliation."""
import csv, hashlib, json, sys
from pathlib import Path
HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
R8 = ROOT / 'bin/qoi-next-research/data/round8'
RES = HERE / 'results'
issues = []
def iss(msg):
    issues.append(msg); print('[ISSUE]', msg)
def sha(p):
    h = hashlib.sha256()
    with open(p, 'rb') as f:
        for c in iter(lambda: f.read(1 << 20), b''): h.update(c)
    return h.hexdigest()
def wsl(p):
    p = str(p)
    if p.startswith('E:\\'): p = '/mnt/e/' + p[3:].replace('\\', '/')
    return Path(p)

def main():
    m = json.loads((R8 / 'manifest.json').read_text(encoding='utf-8'))
    m6 = json.loads((ROOT / 'bin/qoi-next-research/data/round6/manifest.json').read_text(encoding='utf-8'))
    m7 = json.loads((ROOT / 'bin/qoi-next-research/data/round7/manifest.json').read_text(encoding='utf-8'))
    items = m['items']
    old_src = set(); old_raw = set(); old_paths = set()
    for mm in (m6, m7):
        for it in mm['items']:
            s = it.get('source', {})
            if s.get('sha256'): old_src.add(s['sha256'])
            if s.get('path'): old_paths.add(str(s['path']).replace('\\', '/').lower())
            for lay in it.get('layouts', {}).values(): old_raw.add(lay['sha256'])
    src_shas = {}; raw_shas = {}; checked_raw = 0; checked_src = 0
    cat_counts = {}
    for it in items:
        cat_counts[it['category']] = cat_counts.get(it['category'], 0) + 1
        sp = Path(it['source']['path']); spw = wsl(sp)
        if not spw.exists(): iss('missing source ' + it['id'] + ' ' + str(spw))
        else:
            got = sha(spw); checked_src += 1
            if got != it['source']['sha256']: iss('source sha mismatch ' + it['id'])
            if got in old_src: iss('source sha overlaps old ' + it['id'])
            if got in src_shas: iss('duplicate source sha ' + it['id'] + ' ' + src_shas[got])
            src_shas[got] = it['id']
            norm = str(sp).replace('\\', '/').lower()
            if norm in old_paths: iss('source path overlaps old ' + it['id'])
        if str(sp).replace('\\', '/').lower() in old_paths: iss('path overlap ' + it['id'])
        w, h = it['width'], it['height']; cw, ch = (w + 1) // 2, (h + 1) // 2
        for lay, L in it['layouts'].items():
            fp = R8 / L['path']
            if not fp.exists(): iss('missing raw ' + it['id'] + ' ' + lay); continue
            got = sha(fp); checked_raw += 1
            if got != L['sha256']: iss('raw sha mismatch ' + it['id'] + ' ' + lay)
            if fp.stat().st_size != L['bytes']: iss('raw size mismatch ' + it['id'] + ' ' + lay)
            if got in old_raw: iss('raw sha overlaps old ' + it['id'] + ' ' + lay)
            if got in raw_shas: iss('duplicate raw sha ' + it['id'] + ' ' + lay + ' ' + raw_shas[got])
            raw_shas[got] = it['id'] + '_' + lay
            expect = w * h * 3 if lay == 'rgb24' else w * h + 2 * cw * ch
            if L['bytes'] != expect: iss('layout size formula ' + it['id'] + ' ' + lay)
    # streams.tsv
    st = list(csv.DictReader(open(R8 / 'streams.tsv', encoding='utf-8'), delimiter='\t'))
    exp = [(it['id'], lay) for it in items for lay in ('rgb24', 'i420', 'nv12') if lay in it['layouts']]
    if sorted((r['id'], r['layout']) for r in st) != sorted(exp): iss('streams.tsv rows != manifest layouts')
    for r in st:
        if not (ROOT / r['raw_path']).exists(): iss('streams.tsv path missing ' + r['id'])
        if str(ROOT / r['raw_path']) and (ROOT / r['raw_path']).stat().st_size != int(r['bytes']): iss('streams.tsv bytes ' + r['id'])
    # baseline
    base = list(csv.DictReader(open(RES / 'upstream_baseline.csv', encoding='utf-8')))
    if len(base) != len(st): iss('baseline rows != streams')
    for b in base:
        if int(b['bytes']) <= 0: iss('baseline zero ' + b['id'])
        if b['layout'] == 'rgb24' and b['upstream'] != 'qoi': iss('rgb upstream ' + b['id'])
        if b['layout'] != 'rgb24' and b['upstream'] != 'qoy': iss('yuv upstream ' + b['id'])
        px = int(b['pixels'])
        if abs(float(b['bpp']) - 8.0 * int(b['bytes']) / px) > 1e-4: iss('baseline bpp ' + b['id'])
    log = (R8 / 'baseline.log').read_text(encoding='utf-8', errors='replace') if (R8 / 'baseline.log').exists() else ''
    if '[done] %d streams verified' % len(st) not in log: iss('baseline log done line missing')
    # estimates
    est = list(csv.DictReader(open(RES / 'est_review_rate7.csv', encoding='utf-8')))
    if len(est) != 118: iss('est rows != 118: ' + str(len(est)))
    bmap = {(b['id'], b['layout']): b for b in base}
    for e in est:
        if e['layout'] == 'rgb24':
            if int(e['ref_est']) != int(bmap[(e['id'], 'rgb24')]['bytes']): iss('est ref_est != QOI baseline ' + e['id'])
            if int(e['rgb_maskUp']) <= 0: iss('maskUp zero ' + e['id'])
        elif e['layout'] == 'i420':
            if int(e['i420_up']) <= 0: iss('i420 up zero ' + e['id'])
    es = json.loads((RES / 'estimate_summary.json').read_text(encoding='utf-8'))
    if len(es['mismatch_ref_est_vs_qoi_baseline']): iss('summary reports mismatches')
    rows = list(csv.DictReader(open(RES / 'estimate_streams.csv', encoding='utf-8')))
    for lay, cand in (('rgb24', 'candidate_bytes'), ('i420', 'candidate_bytes')):
        rs = [r for r in rows if r['layout'] == lay]
        if sum(int(r[cand]) for r in rs) != es[lay]['all']['candidate_bytes']: iss('summary candidate sum ' + lay)
        if sum(int(r['upstream_bytes']) for r in rs) != es[lay]['all']['upstream_bytes']: iss('summary upstream sum ' + lay)
        if sum(1 for r in rs if int(r[cand]) < int(r['upstream_bytes'])) != es[lay]['all']['strict_smaller']: iss('summary wins ' + lay)
    # actuals
    actual = {}
    if (RES / 'actual_yuv8.csv').exists():
        ay = list(csv.DictReader(open(RES / 'actual_yuv8.csv', encoding='utf-8')))
        sy = json.loads((RES / 'actual_yuv8_summary.json').read_text(encoding='utf-8'))
        actual['yuv8'] = len(ay)
        if len(ay) != 59: iss('actual_yuv8 rows != 59')
        for r in ay:
            if int(r['estimate_up_bytes']) != int(r['actual_bytes']): iss('yuv actual != estimate ' + r['id'])
            if int(r['actual_bytes']) != int(bmap[(r['id'], 'i420')]['bytes']) + int(r['delta_bytes_vs_qoy']): iss('yuv delta ' + r['id'])
            if r['roundtrip_exact'] != '1' or r['independent_cli_decode_sha_match'] != '1': iss('yuv roundtrip ' + r['id'])
        if sum(1 for r in ay if int(r['actual_bytes']) < int(r['qoy_bytes'])) != 59: iss('yuv wins != 59')
        if sy['bad']: iss('actual_yuv8_summary bad nonempty')
    if (RES / 'actual_rgb8.csv').exists():
        ar = list(csv.DictReader(open(RES / 'actual_rgb8.csv', encoding='utf-8')))
        actual['rgb8'] = len(ar)
        if len(ar) != 59: iss('actual_rgb8 rows != 59')
        for r in ar:
            if int(r['estimate_maskUp_bytes']) != int(r['actual_bytes']): iss('rgb actual != estimate ' + r['id'])
            if r.get('roundtrip_exact') != '1': iss('rgb roundtrip ' + r['id'])
            if r.get('independent_cli_decode_sha_match') != '1': iss('rgb independent decode ' + r['id'])
    # overlap checks in manifest
    if src_shas.keys() & old_src: iss('source overlap')
    if raw_shas.keys() & old_raw: iss('raw overlap')
    oc = m['overlap_check']
    out = {'schema': 'qoi-next-round8-holdout-validation-v1', 'items': len(items), 'streams': len(st), 'by_category': cat_counts,
           'source_files_checked': checked_src, 'raw_files_checked': checked_raw,
           'source_sha_intersection_round6_7': len(src_shas.keys() & old_src), 'raw_sha_intersection_round6_7': len(raw_shas.keys() & old_raw),
           'baseline_rows': len(base), 'baseline_log_verified_line': ('[done] %d streams verified' % len(st)) in log,
           'estimate_rows': len(est), 'actual_rows': actual,
           'source_folder_shared_with_round6_7_items': oc['source_folder_shared_with_round6_7_items'],
           'issues': issues, 'passed': len(issues) == 0}
    (RES / 'validation.json').write_text(json.dumps(out, ensure_ascii=False, indent=1), encoding='utf-8')
    print(json.dumps(out, ensure_ascii=False, indent=1))
if __name__ == '__main__':
    main()
