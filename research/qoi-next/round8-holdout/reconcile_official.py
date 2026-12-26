#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Cross-check our independent actual_* CSVs against the codec owners' official round8 results."""
import csv, json, sys
from pathlib import Path
HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
RES = HERE / 'results'

def crc_norm(x):
    x = str(x).strip().lower()
    if x.startswith('0x'): x = x[2:]
    return int(x, 16) if x else None

def main():
    out = {}
    # ---- RGB ----
    ours = {r['id']: r for r in csv.DictReader(open(RES / 'actual_rgb8.csv', encoding='utf-8'))}
    offp = ROOT / 'research/qoi-next/rgb8/results/rgb8_round8_holdout_streams.csv'
    off = list(csv.DictReader(open(offp, encoding='utf-8')))
    bad = []
    if set(r['id'] for r in off) != set(ours) or len(off) != 59: bad.append('id set mismatch')
    for r in off:
        o = ours[r['id']]
        pairs = [('actual_bytes', 'actual_bytes'), ('ref_bytes', 'qoi_bytes'), ('maskup_bytes', 'estimate_maskUp_bytes'),
                 ('payload_bits', 'payload_bits'), ('stream_sha256', 'stream_sha256')]
        for a, b in pairs:
            if str(r[a]).strip().lower() != str(o[b]).strip().lower(): bad.append([r['id'], a, r[a], o[b]])
        if crc_norm(r['payload_crc32']) != crc_norm(o['payload_crc32']): bad.append([r['id'], 'payload_crc32'])
        if crc_norm(r['header_crc32']) != crc_norm(o['header_crc32']): bad.append([r['id'], 'header_crc32'])
        if r['roundtrip'] != 'exact' or r['stats_match'] != '1' or r['mode_bits_match'] != '1' or r['maskup_equal'] != '1':
            bad.append([r['id'], 'official flag'])
    offsum = json.loads((ROOT / 'research/qoi-next/rgb8/results/round8_holdout_summary.json').read_text(encoding='utf-8'))
    out['rgb8'] = {'official_rows': len(off), 'ours_rows': len(ours), 'ids_equal': set(r['id'] for r in off) == set(ours),
                   'fields_compared': ['actual_bytes', 'ref_bytes', 'maskup_bytes', 'payload_bits', 'stream_sha256', 'payload_crc32', 'header_crc32', 'roundtrip/stats_match/mode_bits_match/maskup_equal'],
                   'mismatches': bad, 'all_equal': len(bad) == 0,
                   'official_summary_actual_bytes': offsum['comparison']['actual_bytes'],
                   'official_summary_ref_bytes': offsum['comparison']['ref_bytes'],
                   'official_summary_wins': offsum['comparison']['win_vs_ref']}
    # ---- YUV ----
    oursy = {r['id']: r for r in csv.DictReader(open(RES / 'actual_yuv8.csv', encoding='utf-8'))}
    offy = list(csv.DictReader(open(ROOT / 'research/qoi-next/yuv8/results/round8_holdout.csv', encoding='utf-8')))
    bady = []
    if set(r['id'] for r in offy) != set(oursy) or len(offy) != 59: bady.append('id set mismatch')
    for r in offy:
        o = oursy[r['id']]
        for a, b in [('encoded_bytes', 'actual_bytes'), ('qoy_ref', 'qoy_bytes'), ('payload_bits', 'payload_bits'), ('raw_bytes', 'raw_bytes')]:
            if str(r[a]).strip().lower() != str(o[b]).strip().lower(): bady.append([r['id'], a, r[a], o[b]])
        if r['roundtrip_exact'] != '1' or r['bits_match'] != '1' or r['single_pass_ok'] != '1': bady.append([r['id'], 'official flag'])
    # compare stream sha with yuv8's sha256 list if present
    shafile = ROOT / 'research/qoi-next/yuv8/results/round8_streams.sha256'
    sha_match = None
    if shafile.exists():
        m = {}; n = 0
        for line in shafile.read_text(encoding='utf-8').splitlines():
            parts = line.split()
            if len(parts) >= 2:
                nm = Path(parts[-1]).name
                if nm.endswith('.yuv8'): m[nm[:-5]] = parts[0].lower(); n += 1
        if m:
            sha_match = {'listed': len(m), 'matched': sum(1 for k, v in m.items() if k in oursy and v == oursy[k]['stream_sha256'].lower()),
                         'mismatched': [k for k, v in m.items() if k in oursy and v != oursy[k]['stream_sha256'].lower()]}
            if sha_match['listed'] != 59 or sha_match['matched'] != 59: bady.append('stream sha list mismatch')
    out['yuv8'] = {'official_rows': len(offy), 'ours_rows': len(oursy), 'ids_equal': set(r['id'] for r in offy) == set(oursy),
                   'fields_compared': ['encoded_bytes', 'qoy_ref', 'payload_bits', 'raw_bytes', 'roundtrip_exact/bits_match/single_pass_ok flag'],
                   'mismatches': bady, 'all_equal': len(bady) == 0, 'stream_sha_compare': sha_match}
    (RES / 'actual_reconcile_summary.json').write_text(json.dumps(out, ensure_ascii=False, indent=1), encoding='utf-8')
    print(json.dumps(out, ensure_ascii=False, indent=1))
if __name__ == '__main__':
    main()
