#!/usr/bin/env python3
# Independent line counter for QNC3 reference header (verify16).
# Strips // and /* */ comments respecting string/char literals, then counts
# non-whitespace lines. Also reports modules by marker comments and wc -l.
import sys, hashlib, re
def strip(text):
    out = []
    i = 0; n = len(text); in_block = False; quote = None
    while i < n:
        c = text[i]; nx = text[i+1] if i+1 < n else ''
        if in_block:
            if c == '*' and nx == '/':
                in_block = False; i += 2; continue
            if c == '\n': out.append('\n')
            i += 1; continue
        if quote:
            out.append(c)
            if c == '\\' and i+1 < n: out.append(text[i+1]); i += 2; continue
            if c == quote: quote = None
            i += 1; continue
        if c == '/' and nx == '/':
            while i < n and text[i] != '\n': i += 1
            continue
        if c == '/' and nx == '*': in_block = True; i += 2; continue
        if c in ('"', "'"): quote = c; out.append(c); i += 1; continue
        out.append(c); i += 1
    return ''.join(out)
path = sys.argv[1]
raw = open(path, 'rb').read()
text = raw.decode('utf-8')
print('file:', path)
print('bytes:', len(raw))
print('sha256:', hashlib.sha256(raw).hexdigest())
print('wc -l (newline count):', raw.count(b'\n'))
print('splitlines count:', len(text.splitlines()))
stripped = strip(text)
slines = stripped.split('\n')
code = [bool(l.strip()) for l in slines]
print('counted (non-blank non-comment):', sum(code))
print('physical split lines:', len(slines))
rawlines = text.split('\n')
markers = [
  ('api_declarations', None),
  ('swar_block_codec', 'shared 64-bit SWAR helpers and 16-sample block codec'),
  ('rgb_rgba', 'RGB24 / RGBA32'),
  ('yuv_planar', 'I420 / YUVA420P'),
  ('container_api', 'QNC3 container and public API'),
]
bounds = []
for name, marker in markers:
    if marker is None: bounds.append(0)
    else:
        idx = [i for i,l in enumerate(rawlines) if marker in l]
        bounds.append(idx[0] if idx else -1)
bounds.append(len(slines))
for k,(name,_) in enumerate(markers):
    a,b = bounds[k], bounds[k+1]
    print('module %-16s %4d  (raw lines %d..%d)' % (name, sum(code[a:b]), a+1, b))
# functions
starts=[]; depth=0; cur=None
for i,l in enumerate(slines):
    s=l.rstrip()
    if depth==0:
        if cur is None:
            m=re.match(r'^[A-Za-z_][\w \t\*]*\b(\w+)\s*\(', l)
            if m and not s.endswith(';'): cur=(i,m.group(1))
        op=l.count('{'); cl=l.count('}')
        if cur is not None and op:
            starts.append((cur[0],cur[1])); depth=op-cl; cur=None
        elif cur is not None and ';' in l: cur=None
    else:
        depth += l.count('{') - l.count('}')
tot=0
for k,(si,name) in enumerate(starts):
    end = starts[k+1][0] if k+1 < len(starts) else len(slines)
    c = sum(1 for j in range(si,end) if code[j])
    tot += c
    print('fn %-22s %4d  lines %d-%d' % (name, c, si+1, end))
print('fac count', len(starts), 'fac code lines', tot)