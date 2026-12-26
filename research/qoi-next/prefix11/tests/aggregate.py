#!/usr/bin/env python3
# Derive the compact aggregate CSV quoted by REPORT.md from the full tracked CSVs.
import csv, collections, pathlib
R = pathlib.Path(__file__).resolve().parents[1]
OUT = R / 'results'
head = ['dataset','profile','variant','items','rows','coded_rows','copied_rows','const_rows','repeat_rows',
        'const_run_tokens','repeat_run_tokens','raw_bytes','ref_bytes','external_reads','hist_compare','hist_replay',
        'hist_above','hist_total','hist_stores','stage_bytes_peak_max','stage_bits_peak_max','group_peak_max','stage_data_peak_max']
rows = []
for fn, ds in [('matrix_yuv9.csv','YUV9'), ('matrix_yuva10.csv','YUVA10')]:
    data = list(csv.DictReader(open(OUT / fn, newline='', encoding='utf-8')))
    g = collections.defaultdict(dict)
    for r in data: g[(r['profile'], r['variant'])][r['id']] = r
    for (p, v), d in sorted(g.items()):
        rs = list(d.values())
        sm = lambda c: sum(int(r[c]) for r in rs)
        mx = lambda c: max(int(r[c]) for r in rs)
        rows.append([ds, p, v, str(len(rs)), str(sm('rows')), str(sm('coded_rows')), str(sm('copied_rows')),
                     str(sm('const_rows')), str(sm('repeat_rows')), str(sm('const_run_tokens')), str(sm('repeat_run_tokens')),
                     str(sm('raw_bytes')), str(sm('ref_bytes')), str(sm('external_reads')), str(sm('hist_compare')),
                     str(sm('hist_replay')), str(sm('hist_above')), str(sm('hist_total')), str(sm('hist_stores')),
                     str(mx('stage_bytes_peak')), str(mx('stage_bits_peak')), str(mx('group_bytes_peak')), str(mx('stage_data_peak'))])
with open(OUT / 'aggregates.csv', 'w', newline='', encoding='utf-8') as h:
    w = csv.writer(h, lineterminator='\n'); w.writerow(head); w.writerows(rows)
print('aggregates rows', len(rows))
