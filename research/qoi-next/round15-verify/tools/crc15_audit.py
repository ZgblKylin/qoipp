#!/usr/bin/env python3
import ctypes as ct, hashlib, json, random, sys, zlib
from pathlib import Path
ROOT = Path('/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next')
B = ROOT/'bin/qoi-next-research/build-verify15'
OUT = ROOT/'research/qoi-next/round15-verify/results'
# 1) independent derivation of the 32-entry table
def entry(x):
    for _ in range(8): x = (x >> 1) ^ (0xedb88320 if x & 1 else 0)
    return x
T = [entry(i) for i in range(256)]
V = [T[i] for i in range(16)] + [T[i << 4] for i in range(16)]
# extract table constants from header text
hdr = (ROOT/'research/qoi-next/c99ref15/qoi_next.h').read_text()
import re
seg = hdr[hdr.index('static const uint32_t t[32]'):hdr.index('};', hdr.index('static const uint32_t t[32]'))]
vals = [int(x,16) for x in re.findall(r'0x([0-9A-Fa-f]{8})u', seg)]
assert len(vals) == 32, len(vals)
table_ok = vals == V
print('table constants match independent derivation:', table_ok)
# 2) checksum vs zlib
so = ct.CDLL(str(B/'crc15.so'))
crc = so.checksum; crc.argtypes=[ct.c_void_p, ct.c_size_t]; crc.restype=ct.c_uint32
rng = random.Random(1515)
block = rng.randbytes(1 << 20)
cases = [b'', b'123456789', b'a', bytes(range(256))] + [block[:n] for n in list(range(0, 1025)) + [4095,4096,4097,65535,65536,1048576]] + [bytes([n]) for n in range(256)]
bad = []
for a in cases:
    if crc(a, len(a)) != zlib.crc32(a) & 0xFFFFFFFF: bad.append(len(a))
print('zlib crc32 matched', len(cases)-len(bad), '/', len(cases))
# 3) stream CRC consistency over all c99ref15-encoded streams is covered by ref15_equiv.py; add zlib spot on streams if dir exists
res = {'header_sha256': hashlib.sha256((ROOT/'research/qoi-next/c99ref15/qoi_next.h').read_bytes()).hexdigest(), 'table_32_matches_derivation': table_ok, 'zlib_cases': len(cases), 'zlib_mismatches': bad}
(OUT/'crc15_audit.json').write_text(json.dumps(res, indent=2))
print(json.dumps(res))
sys.exit(0 if (table_ok and not bad) else 1)
