#!/usr/bin/env python3
"""Approximate non-blank/non-comment line split of the C++17 prototype."""
import os, re
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..', '..'))
P = os.path.join(ROOT, 'research/qoi-next/container10/qnc2.hpp')
lines = open(P, encoding='utf-8').read().splitlines()
def code(a, b):
    n = 0
    for l in lines[a-1:b]:
        s = l.strip()
        if not s or s.startswith('//'): continue
        n += 1
    return n
cats = [
    ('container_core (status/flags/CRC/raw/ULEB/parseHeader/appendUleb)', [(14,136),(313,321)]),
    ('container_encoder_glue (header/tail of encodeYuva)', [(325,335),(394,405)]),
    ('rowgamma (BitWriter.putGamma + readGamma)', [(166,175),(542,559)]),
    ('row_envelope_and_encoder_loop (encodeYuva rows + decodeUnit)', [(339,393),(699,745)]),
    ('stream_framing_glue (StreamDecoder excl. decodeUnit + one-shot)', [(560,698),(746,817),(818,835)]),
    ('payload_baseline (GH plans/write/read, row body, BitWriter/BitCursor, stats, helpers)', [(137,165),(176,312),(408,541)]),
]
tot=0
print(f"file={os.path.relpath(P,ROOT)} raw_lines={len(lines)}")
for name, rs in cats:
    n=sum(code(a,b) for a,b in rs); tot+=n; print(f"{name}: {n}")
print('sum_of_categories=', tot)
print('total_nonblank_noncomment=', code(1,len(lines)))
