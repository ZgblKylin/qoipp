#!/usr/bin/env python3
import csv, sys
out = sys.argv[1]
ins = sys.argv[2:]
head = None
rows = []
for f in ins:
    with open(f, newline='', encoding='utf-8') as h:
        r = csv.reader(h)
        try: hd = next(r)
        except StopIteration: continue
        if head is None: head = hd
        elif hd != head: raise SystemExit('header mismatch: ' + f)
        rows.extend(row for row in r if row)
with open(out, 'w', newline='', encoding='utf-8') as h:
    w = csv.writer(h, lineterminator='\n')
    w.writerow(head); w.writerows(rows)
print('merged', len(rows), 'rows from', len(ins), 'files ->', out)
