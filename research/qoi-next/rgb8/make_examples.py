#!/usr/bin/env python3
"""Create tiny raw RGB24 examples under the ignored build directory."""
import os
import sys

out = sys.argv[1] if len(sys.argv) > 1 else "examples"
os.makedirs(out, exist_ok=True)
# 3x1 raw tail sample from FORMAT.md: (100,50,10) (101,50,12) (102,51,12)
open(os.path.join(out, "tiny3x1.raw"), "wb").write(bytes([100, 50, 10, 101, 50, 12, 102, 51, 12]))
# 8x1 black: initial prev pixel is black, one 10-bit RUN group
open(os.path.join(out, "black8x1.raw"), "wb").write(bytes(24))
# 16x4 pattern with repeated second pair of rows (COPY_UP) and raw tail disabled
raw = bytearray()
row0 = bytearray()
for x in range(16):
    row0 += bytes([(x * 7 + 3) & 255, (x * 11 + 5) & 255, (x * 13 + 9) & 255])
raw += row0 + row0 + row0 + row0
open(os.path.join(out, "pattern16x4.raw"), "wb").write(raw)
print("examples written to", out)
