#!/usr/bin/env python3
"""Restore BearSheet (r13n00) raw planes from the installed Qt example PNG.

Usage: python3 restore_bear.py <path-to-BearSheet.png>
The PNG path is deliberately not stored in tracked files; only its SHA and derived
raw SHAs (matching tracked round13 records) are printed/retained.
"""
from pathlib import Path
import csv, hashlib, struct, sys, zlib

ROOT = Path(__file__).resolve().parents[4]
RES = ROOT / "research/qoi-next/round13-newdata/results"
OUT = ROOT / "bin/qoi-next-research/build-alpha14/raw/r13n00"
ITEM = next(csv.DictReader((RES / "r13_items.csv").open()))
SEL = next(csv.DictReader((RES / "r13_selection_anonymous.csv").open()))


def sha(b):
    return hashlib.sha256(b).hexdigest()


def decode_png16_rgba(p):
    assert p[:8] == b"\x89PNG\r\n\x1a\n"
    assert struct.unpack_from(">IIBBBBB", p, 16) == (1024, 2048, 16, 6, 0, 0, 0)
    i = 8
    blocks = []
    while i < len(p):
        n = int.from_bytes(p[i:i + 4], "big")
        if p[i + 4:i + 8] == b"IDAT":
            blocks.append(p[i + 8:i + 8 + n])
        i += 12 + n
    img = zlib.decompress(b"".join(blocks))
    w, h = 1024, 2048
    stride = w * 8
    rgba = bytearray()
    varying = 0
    prev = bytearray(stride)
    for y in range(h):
        base = y * (stride + 1)
        mode = img[base]
        row = bytearray(img[base + 1:base + 1 + stride])
        if mode:
            for x in range(stride):
                a = row[x - 8] if x >= 8 else 0
                b = prev[x]
                c = prev[x - 8] if x >= 8 else 0
                if mode == 1:
                    d = a
                elif mode == 2:
                    d = b
                elif mode == 3:
                    d = (a + b) // 2
                elif mode == 4:
                    u, v, ww = abs(b - c), abs(a - c), abs(a + b - 2 * c)
                    d = a if u <= v and u <= ww else b if v <= ww else c
                else:
                    raise AssertionError(mode)
                row[x] = (row[x] + d) & 255
        varying += sum(x != yy for x, yy in zip(row[::2], row[1::2]))
        rgba.extend(row[::2])
        prev = row
    return bytes(rgba), varying


def i420_from_rgb_bytes(rgb, w, h):
    Y = bytearray(w * h)
    U = bytearray(w * h)
    V = bytearray(w * h)
    for i in range(w * h):
        r, g, b = rgb[3 * i], rgb[3 * i + 1], rgb[3 * i + 2]
        Y[i] = max(0, min(255, ((66 * r + 129 * g + 25 * b + 128) >> 8) + 16))
        U[i] = max(0, min(255, ((-38 * r - 74 * g + 112 * b + 128) >> 8) + 128))
        V[i] = max(0, min(255, ((112 * r - 94 * g - 18 * b + 128) >> 8) + 128))
    cw, ch = (w + 1) // 2, (h + 1) // 2
    Uc = bytearray(cw * ch)
    Vc = bytearray(cw * ch)
    for by in range(ch):
        y0 = 2 * by
        y1 = min(y0 + 1, h - 1)
        for bx in range(cw):
            x0 = 2 * bx
            x1 = min(x0 + 1, w - 1)
            q = (y0 * w + x0, y0 * w + x1, y1 * w + x0, y1 * w + x1)
            Uc[by * cw + bx] = (U[q[0]] + U[q[1]] + U[q[2]] + U[q[3]] + 2) >> 2
            Vc[by * cw + bx] = (V[q[0]] + V[q[1]] + V[q[2]] + V[q[3]] + 2) >> 2
    return bytes(Y) + bytes(Uc) + bytes(Vc)

def main():
    assert len(sys.argv) == 2, "usage: restore_bear.py <BearSheet.png>"
    src = Path(sys.argv[1])
    png = src.read_bytes()
    print("source_sha256", sha(png), "match", sha(png) == ITEM["source_sha256"])
    assert sha(png) == ITEM["source_sha256"]
    rgba, varying = decode_png16_rgba(png)
    assert varying == 0, "16-bit low/high bytes differ"
    assert sha(rgba) == ITEM["rgba32_sha256"], "rgba SHA mismatch"
    rgb = bytearray()
    alpha = bytearray()
    for i in range(0, len(rgba), 4):
        rgb += rgba[i:i + 3]
        alpha.append(rgba[i + 3])
    i420 = i420_from_rgb_bytes(rgb, 1024, 2048)
    yuva = i420 + bytes(alpha)
    assert sha(i420) == ITEM["i420_sha256"]
    assert sha(bytes(alpha)) == ITEM["alpha_sha256"]
    assert sha(yuva) == ITEM["yuva420p_sha256"]
    hidden_n = 0
    hidden_nonzero = 0
    for i in range(0, len(rgba), 4):
        if rgba[i + 3] == 0:
            hidden_n += 1
            if rgba[i] or rgba[i + 1] or rgba[i + 2]:
                hidden_nonzero += 1
    assert hidden_n == int(SEL["hidden_transparent_pixels"])
    assert hidden_nonzero == int(SEL["hidden_nonzero_rgb_pixels"])
    OUT.mkdir(parents=True, exist_ok=True)
    for name, data in [("rgba32", rgba), ("i420", i420), ("alpha", bytes(alpha)), ("yuva420p", yuva)]:
        (OUT / (name + ".raw")).write_bytes(data)
    print("low_high_varying_bytes", varying)
    print("rgba32", len(rgba), sha(rgba))
    print("i420", len(i420), sha(i420))
    print("alpha", len(alpha), sha(bytes(alpha)))
    print("yuva420p", len(yuva), sha(yuva))
    print("hidden_transparent_pixels", hidden_n, "hidden_nonzero_rgb_pixels", hidden_nonzero)


if __name__ == "__main__":
    main()