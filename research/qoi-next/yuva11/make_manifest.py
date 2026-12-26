#!/usr/bin/env python3
"""Write results/SHA256SUMS.txt: actual streams + raw inputs + tracked sources/results."""
import hashlib
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
RES = os.path.join(HERE, 'results')
OUT = os.path.join(RES, 'SHA256SUMS.txt')

def sha(path):
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        for b in iter(lambda: f.read(1 << 20), b''):
            h.update(b)
    return h.hexdigest()

lines = []
for name in ('streams.sha256', 'raw.sha256'):
    p = os.path.join(RES, name)
    if not os.path.exists(p):
        raise SystemExit('missing ' + p)
    with open(p, encoding='utf-8') as f:
        for line in f:
            line = line.rstrip('\n')
            if line:
                lines.append(line)
# Every tracked source/spec/doc/result file in this scope, excluding generated manifests/pycache.
for dirpath, dirnames, filenames in os.walk(HERE):
    dirnames[:] = sorted(d for d in dirnames if d != '__pycache__')
    for fn in sorted(filenames):
        if fn.endswith('.pyc'):
            continue
        p = os.path.join(dirpath, fn)
        if os.path.abspath(p) == os.path.abspath(OUT):
            continue
        if fn in ('streams.sha256', 'raw.sha256'):
            continue
        relp = os.path.relpath(p, ROOT).replace(os.sep, '/')
        lines.append('%s  %s' % (sha(p), relp))
# De-duplicate exact lines while preserving order.
seen = set(); out = []
for ln in lines:
    if ln not in seen:
        seen.add(ln); out.append(ln)
with open(OUT, 'w', newline='\n', encoding='utf-8') as f:
    f.write('\n'.join(out) + '\n')
print('wrote %s (%d lines)' % (OUT, len(out)))
