#!/usr/bin/env python3
"""Merge shard CSV files (same header) into one CSV, checking duplicate keys in column 0."""
import csv, glob, sys

def main():
    if len(sys.argv) < 3:
        raise SystemExit('usage: merge_csv.py OUT PATTERN [PATTERN...]')
    out = sys.argv[1]
    files = []
    for pat in sys.argv[2:]:
        files.extend(sorted(glob.glob(pat)))
    if not files:
        raise SystemExit('no shard files for ' + repr(sys.argv[2:]))
    header = None; rows = []; seen = set()
    for fn in files:
        with open(fn, newline='', encoding='utf-8') as f:
            r = csv.reader(f); h = next(r); data = list(r)
        if header is None: header = h
        elif h != header: raise SystemExit('header mismatch in ' + fn)
        for row in data:
            if row[0] in seen: raise SystemExit('duplicate key %r in %s' % (row[0], fn))
            seen.add(row[0]); rows.append(row)
    with open(out, 'w', newline='', encoding='utf-8') as f:
        w = csv.writer(f, lineterminator='\n'); w.writerow(header); w.writerows(rows)
    print('merged', len(files), 'files', len(rows), 'rows ->', out)

if __name__ == '__main__':
    main()
