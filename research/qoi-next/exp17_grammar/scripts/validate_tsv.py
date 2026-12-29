#!/usr/bin/env python3
import csv, glob, sys
dirs = sys.argv[1:]
for d in dirs:
    files = sorted(glob.glob(d + '/*.tsv'))
    tot = bad = upbad = 0
    for f in files:
        rows = list(csv.DictReader(open(f, newline='', encoding='utf-8'), delimiter='\t'))
        n = len(rows); b = sum(1 for r in rows if r['qn_ok'] != '1'); ub = sum(1 for r in rows if r['up_name'] != '-' and r['up_ok'] != '1')
        print('%s: rows=%d qn_bad=%d up_bad=%d' % (f.split('/')[-1], n, b, ub))
        tot += n; bad += b; upbad += ub
    print('TOTAL %s: rows=%d qn_bad=%d up_bad=%d files=%d' % (d, tot, bad, upbad, len(files)))
