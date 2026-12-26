#!/usr/bin/env python3
"""Write SHA-256 manifest for mem10 dumped streams and yuva10 actual streams; cross-check ids."""
import csv, glob, hashlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[4]
B = ROOT / 'bin/qoi-next-research/build-mem10'
OUT = ROOT / 'research/qoi-next/mem10/results'
rows = []

def add(kind, pattern, suffix):
    for f in sorted(glob.glob(str(pattern), recursive=True)):
        p = Path(f); h = hashlib.sha256()
        with open(p, 'rb') as fh:
            while True:
                b = fh.read(1 << 20)
                if not b: break
                h.update(b)
        name = p.name; idv = name[:-len(suffix)] if suffix else name
        rows.append([kind, idv, str(p.stat().st_size), h.hexdigest()])

add('yuv9_prototype_flags7', B / 'streams/yuv9/*.qny9-flags7', '.qny9-flags7')
add('yuva10_prototype_flags7', B / 'streams/yuva10/*.qna9v2-yuva', '.qna9v2-yuva')
add('yuva10_actual', ROOT / 'bin/qoi-next-research/build-yuva10/streams/**/*.qna9v2-yuva', '.qna9v2-yuva')
with open(OUT / 'streams_sha256.csv', 'w', newline='', encoding='utf-8') as f:
    w = csv.writer(f, lineterminator='\n'); w.writerow(['stream_set','id','bytes','sha256']); w.writerows(rows)
by = {}
for kind, idv, n, h in rows: by.setdefault(kind, {})[idv] = (n, h)
proto = by.get('yuva10_prototype_flags7', {}); actual = by.get('yuva10_actual', {})
mismatch = [k for k in proto if proto[k] != actual.get(k)]
print('sha rows', len(rows), 'yuv9', len(by.get('yuv9_prototype_flags7', {})), 'yuva10', len(proto), 'actual', len(actual), 'mismatch', len(mismatch))
if mismatch or set(proto) != set(actual): raise SystemExit('yuva10 actual mismatch')
