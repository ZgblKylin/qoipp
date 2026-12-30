import csv, json
from pathlib import Path
rows = list(csv.DictReader(open('research/qoi-next/c99ref21_yuv/results/verify_420_items.csv')))
print('items', len(rows))
print('ref21 total', sum(int(r['ref21yuv_bytes']) for r in rows))
print('exp19 total', sum(int(r['exp19yuv_bytes']) for r in rows))
print('qoy total', sum(int(r['qoy_e2e_bytes']) for r in rows))
print('ref16 total', sum(int(r['ref16_bytes']) for r in rows))
print('lz4 total', sum(int(r['lz4_fast_bytes']) for r in rows))
print('mismatch ref21 vs exp19', sum(1 for r in rows if r['ref21yuv_bytes'] != r['exp19yuv_bytes']))
i = [r for r in rows if r['layout'] == 'i420']; y = [r for r in rows if r['layout'] == 'yuva420p']
print('i420', len(i), 'yuva', len(y))
print('i420 wins/ties/loss vs QOY3', sum(int(r['ref21yuv_bytes']) < int(r['qoy_e2e_bytes']) for r in i), sum(int(r['ref21yuv_bytes']) == int(r['qoy_e2e_bytes']) for r in i), sum(int(r['ref21yuv_bytes']) > int(r['qoy_e2e_bytes']) for r in i))
print('yuva wins/ties/loss vs QOY4', sum(int(r['ref21yuv_bytes']) < int(r['qoy_e2e_bytes']) for r in y), sum(int(r['ref21yuv_bytes']) == int(r['qoy_e2e_bytes']) for r in y), sum(int(r['ref21yuv_bytes']) > int(r['qoy_e2e_bytes']) for r in y))
by = {}
for r in rows: by.setdefault(r['manifest'], []).append(r)
for k, v in by.items(): print(k, len(v), sum(int(r['ref21yuv_bytes']) for r in v))
j = json.load(open('research/qoi-next/c99ref21_yuv/results/verify_420.json'))
print('verify_420.json:', {k: j[k] for k in ['stream_bytes_total','payload_bytes_total','magic_ref21yuv','magic_exp19yuv','stream_diffs','payload_diffs','header_diffs','cross_decode_failures','payload_sha_ref21yuv','payload_sha_exp19yuv','stream_sha_ref21yuv','stream_sha_exp19yuv']})
