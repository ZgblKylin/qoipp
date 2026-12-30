#!/usr/bin/env python3
"""Line accounting for exp24 (tools18 counted lines, semicolons, bytes) and ablations."""
from pathlib import Path
import re, subprocess
ROOT = Path(".")
E = ROOT / "research/qoi-next/exp24_unified_block"
B = ROOT / "bin/qoi-next-research/build-exp24"
src = (E / "qoi_unified_block_exp.h").read_text()
def count(path):
    r = subprocess.run(["python3", "-B", "research/qoi-next/tools18/count_lines18.py", str(path)],
                       capture_output=True, text=True)
    out = r.stdout
    m = re.search(r"(\d+) counted lines.*?([\d,]+)[^\n]*", out)
    return out.strip()
def cut(text, start, end):
    a = text.index(start); b = text.index(end, a)
    return text[:a] + text[b:]
# RGB section variant (removes only the RGB helpers/loops, keeps flags/dispatch edits)
v = cut(src, "/* ---- RGB24 / RGBA32", "static size_t qn_encode_420")
(B / "tmp_no_rgb.h").write_text(v)
# 444-only section line counts (physical lines)
def phys(text, start, end):
    a = text.index(start); b = text.index(end, a)
    return text[a:b].count("\n")
print("exp24_full:")
print(count(E / "qoi_unified_block_exp.h"))
print("exp24_no_rgb_section:")
print(count(B / "tmp_no_rgb.h"))
print("frozen QNC4:")
print(count(ROOT / "research/qoi-next/release22/ext_yuv/qoi_yuv.h"))
print("frozen QP unified:")
print(count(ROOT / "research/qoi-next/release22/core/qoi_unified.h"))
print("frozen QP core:")
print(count(ROOT / "research/qoi-next/release22/core/qoi_unified_core.h"))
print("block primitives physical lines:", phys(src, "#define QN_LO", "/* Alpha subheader encoder."))
print("444 32x1 geometry physical lines:", phys(src, "/* 32x1 six-block geometry", "/* ---- RGB24 / RGBA32"))
print("RGB section physical lines:", phys(src, "/* ---- RGB24 / RGBA32", "static size_t qn_encode_420"))
print("NOTE: exp24 keeps 444 32x1 loop separate (like exp23); merging sx in {1,2} into the sy trait is estimated at ~+50-70 counted over QNC4 (design estimate, not measured).")
