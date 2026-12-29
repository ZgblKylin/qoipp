#!/usr/bin/env python3
"""Bounded-history shared-region sanity check at the 32x2-pixel macro-tile
granularity for BearSheet (one chroma 16-sample block; Y/A have 4 blocks each).

Reports how many macro-tiles are constant in all four planes, equal to the
tile above, equal to the previous raster tile, and the current block bits
attributable to those tiles. Used only as negative evidence for a QOY-like
per-tile history token: current flat tiles already cost ~9 bits.
"""
import csv, sys
from collections import defaultdict
from fractions import Fraction
from pathlib import Path

ROOT = Path(__file__).resolve().parents[4]
RES = ROOT / "research/qoi-next/repeat15/results"
BUILD = ROOT / "bin/qoi-next-research/build-repeat15"
sys.path.insert(0, str(ROOT / "research/qoi-next/round14-alpha/scripts"))
import alpha_ledger as A


def main():
    W, H = 1024, 2048
    cw, ch = W // 2, H // 2
    raw = (ROOT / "bin/qoi-next-research/build-alpha14/raw/r13n00/yuva420p.raw").read_bytes()
    s = (BUILD / "streams/r13n00.yuva.qnc").read_bytes()
    L = A.analyze_stream_detailed(s, raw)
    Y = raw[:W * H]
    U = raw[W * H:W * H + cw * ch]
    V = raw[W * H + cw * ch:W * H + 2 * cw * ch]
    A_ = raw[W * H + 2 * cw * ch:]
    bit = {}
    blocks = {(b["plane"], b["y"], b["bi"]): b for b in L["blocks"]}
    rowmap = {}
    for r in L["rows"]:
        for yy in range(r["y"], r["y"] + r["n_rows"]):
            rowmap[(r["plane"], yy)] = r
    for plane, pw, ph in [("Y", W, H), ("U", cw, ch), ("V", cw, ch), ("A", W, H)]:
        bpr = pw // 16
        for y in range(ph):
            r = rowmap[(plane, y)]
            for bi in range(bpr):
                b = blocks.get((plane, y, bi))
                if b is not None:
                    bit[(plane, y, bi)] = Fraction(b["bits"])
                else:
                    bit[(plane, y, bi)] = Fraction(r["bits"]) / (r["n_rows"] * bpr)

    def tile(x, ty):
        y = ty * 2
        return (Y[y * W + x * 32:y * W + x * 32 + 32]
                + Y[(y + 1) * W + x * 32:(y + 1) * W + x * 32 + 32]
                + U[ty * cw + x * 16:ty * cw + x * 16 + 16]
                + V[ty * cw + x * 16:ty * cw + x * 16 + 16]
                + A_[y * W + x * 32:y * W + x * 32 + 32]
                + A_[(y + 1) * W + x * 32:(y + 1) * W + x * 32 + 32])

    def tile_bits(x, ty):
        y = ty * 2
        tot = Fraction(0)
        for yy in (y, y + 1):
            for bx in (2 * x, 2 * x + 1):
                tot += bit[("Y", yy, bx)]
                tot += bit[("A", yy, bx)]
        tot += bit[("U", ty, x)] + bit[("V", ty, x)]
        return tot

    def all_const(x, ty):
        y = ty * 2
        for yy in (y, y + 1):
            for bx in (2 * x, 2 * x + 1):
                seg = Y[yy * W + bx * 16:yy * W + bx * 16 + 16]
                if seg != bytes([seg[0]]) * 16:
                    return False
                seg = A_[yy * W + bx * 16:yy * W + bx * 16 + 16]
                if seg != bytes([seg[0]]) * 16:
                    return False
        for pl in (U, V):
            seg = pl[ty * cw + x * 16:ty * cw + x * 16 + 16]
            if seg != bytes([seg[0]]) * 16:
                return False
        return True

    stats = defaultdict(lambda: [0, Fraction(0)])
    prev = None
    total = 0
    for ty in range(H // 2):
        for tx in range(W // 32):
            t = tile(tx, ty)
            tb = tile_bits(tx, ty)
            total += 1
            up = tile(tx, ty - 1) if ty > 0 else None
            eq_up = up is not None and t == up
            eq_prev = prev is not None and t == prev
            if eq_up:
                stats["equal_up"][0] += 1
                stats["equal_up"][1] += tb
            if eq_prev:
                stats["equal_prev"][0] += 1
                stats["equal_prev"][1] += tb
            if eq_up and eq_prev:
                stats["equal_both"][0] += 1
                stats["equal_both"][1] += tb
            if all_const(tx, ty):
                stats["const_all_planes"][0] += 1
                stats["const_all_planes"][1] += tb
            stats["all_tiles"][0] += 1
            stats["all_tiles"][1] += tb
            prev = t
    rows = []
    for k in ["all_tiles", "const_all_planes", "equal_up", "equal_prev", "equal_both"]:
        n, b = stats[k]
        rows.append(dict(class_=k, tiles=n, share_pct=round(100.0 * n / total, 2),
                         current_block_bits=round(float(b), 1),
                         current_block_bytes=round(float(b) / 8, 1),
                         avg_bits_per_tile=round(float(b) / n, 3) if n else ""))
    with open(RES / "tile_history.csv", "w", newline="") as f:
        wr = csv.DictWriter(f, fieldnames=list(rows[0].keys()))
        wr.writeheader()
        wr.writerows(rows)
    for r in rows:
        print(r)


if __name__ == "__main__":
    main()
