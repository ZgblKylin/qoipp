#!/usr/bin/env python3
# Differential fuzz: C reference decoder vs spec-derived Python decoder on mutated streams.
import glob, os, subprocess, sys, random, importlib.util, struct
HERE = os.path.dirname(os.path.abspath(__file__))
spec = os.path.join(os.path.dirname(HERE), 'qnc3-spec16', 'qnc3_decode.py')
so = importlib.util.spec_from_file_location('qnc3_decode', spec); mod = importlib.util.module_from_spec(so); so.loader.exec_module(mod)
d = sys.argv[1]; batch = sys.argv[2]
PYMAP = {'OK':'OK','ARG':'ARG','MAGIC':'MAGIC','FLAGS':'FLAGS','GRAMMAR':'GRAMMAR','LIMIT':'LIMIT','DIMENSIONS':'DIMENSIONS','TRUNCATED':'TRUNCATED','TRAILING':'TRAILING'}
def fnv64(b):
    h = 1469598103934665603
    for x in b:
        h ^= x; h = (h * 1099511628211) & 0xFFFFFFFFFFFFFFFF
    return h
streams = sorted(glob.glob(os.path.join(d, 'c_*.qnc')))
sel = [s for s in streams if any(k in os.path.basename(s) for k in ('_1x1_', '_3x5_', '_16x16_', '_17x3_', '_31x3_')) and any(('_p%d' % p) in os.path.basename(s) for p in (0, 2, 5))]
rand = random.Random(1616)
cases = []
for sp in sel:
    base = open(sp, 'rb').read(); bn = os.path.basename(sp); L = len(base)
    pos = list(range(L)) if L <= 300 else list(range(120)) + list(range(max(0, L - 70), L))
    for i in pos:
        for v in (0x00, 0xff, rand.randrange(256)):
            if v != base[i]: cases.append((bn, 'mut%d_%02x' % (i, v), base[:i] + bytes([v]) + base[i+1:]))
    cuts = range(0, min(L, 30)) if L <= 300 else list(range(0, 20)) + list(range(L - 12, L))
    for cut in cuts: cases.append((bn, 'trunc%d' % cut, base[:cut]))
    for k in range(30):
        b = bytearray(base)
        for _ in range(rand.randrange(1, 4)): b[rand.randrange(L)] = rand.randrange(256)
        cases.append((bn, 'rnd%d' % k, bytes(b)))
payload = b''.join(struct.pack('<I', len(data)) + data for _, _, data in cases)
r = subprocess.run([batch], input=payload, capture_output=True)
lines = r.stdout.decode().splitlines()
if len(lines) != len(cases): print('batch output count mismatch', len(lines), len(cases), r.stderr[:200]); sys.exit(2)
mism = []; codes = {}; agree = 0
for (bn, nm, data), line in zip(cases, lines):
    parts = line.split(); cc = parts[0]; clen = int(parts[1]); chash = int(parts[2])
    try:
        praw = mod.decode(data); pc = 'OK'
    except mod.DecodeError as e:
        pc = e.code; praw = b''
    except Exception as e:
        pc = 'EXC:' + type(e).__name__; praw = b''
    py = PYMAP.get(pc, pc)
    if cc == 'OK' or pc == 'OK':
        if cc != 'OK' or pc != 'OK' or clen != len(praw) or chash != fnv64(praw):
            mism.append((bn, nm, 'C=' + cc, 'PY=' + pc, 'lenC=%d lenPY=%d' % (clen, len(praw))))
            if len(mism) > 25: break
        else: agree += 1
    elif cc != py:
        codes[(cc, py)] = codes.get((cc, py), 0) + 1
    else: agree += 1
print('differential: streams=%d cases=%d full-agree=%d accept/raw-mismatch=%d' % (len(sel), len(cases), agree, len(mism)))
for k, v in sorted(codes.items()): print('  code-diff C=%s PY=%s count=%d' % (k[0], k[1], v))
for m in mism: print('  MISMATCH', m)
sys.exit(1 if mism else 0)