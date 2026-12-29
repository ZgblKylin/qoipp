#!/usr/bin/env python3
"""Decomposition sensitivity for the S2b rectangle model on BearSheet.

Row-oriented grouping (identical horizontal runs stacked vertically) aligns
with the existing zero-RUN token boundaries. Column-oriented grouping can
pack some shapes more tightly but splits existing zero-RUN tokens; the CSV
includes the extra token cost needed to re-encode the uncovered remainders.
"""
import csv, sys
from collections import defaultdict
from fractions import Fraction
from pathlib import Path

ROOT = Path(__file__).resolve().parents[4]
SCRIPTS = ROOT / "research/qoi-next/repeat15/scripts"
RES = ROOT / "research/qoi-next/repeat15/results"
BUILD = ROOT / "bin/qoi-next-research/build-repeat15"
sys.path.insert(0, str(SCRIPTS))
sys.path.insert(0, str(ROOT / "research/qoi-next/round14-alpha/scripts"))
import alpha_ledger as A
import analyze_repeats as AR


def gbits(n):
    return 2 * (n.bit_length() - 1) + 1


def main():
    W, H = 1024, 2048
    ident = "r13n00"
    raw = (ROOT / "bin/qoi-next-research/build-alpha14/raw/r13n00/yuva420p.raw").read_bytes()
    stream = (BUILD / "streams" / (ident + ".yuva.qnc")).read_bytes()
    L = A.analyze_stream_detailed(stream, raw)
    cw, ch = W // 2, H // 2
    offs = {"Y": 0, "U": W * H, "V": W * H + cw * ch, "A": W * H + 2 * cw * ch}
    pws = {"Y": W, "U": cw, "V": cw, "A": W}
    phs = {"Y": H, "U": ch, "V": ch, "A": H}
    rows_out = []
    tot_row = tot_col_nom = tot_col_adj = 0.0
    for name in "YUVA":
        off, pw, ph = offs[name], pws[name], phs[name]
        data = raw[off:off + pw * ph]
        bpr = pw // 16
        blocks = {(b["y"], b["bi"]): b for b in L["blocks"] if b["plane"] == name}
        rows = sorted(r["y"] for r in L["rows"] if r["plane"] == name and r["kind"] == "coded")
        planes = {name: AR.analyze_plane(name, off, pw, ph, raw, L)}
        row_saved = planes[name]["s2b_saved"]
        grid = {}
        for y in rows:
            for bi in range(bpr):
                seg = data[y * pw + bi * 16:y * pw + bi * 16 + 16]
                grid[(y, bi)] = (seg[0], Fraction(blocks[(y, bi)]["bits"])) if seg == bytes([seg[0]]) * 16 else None
        # column-oriented vertical runs per block column
        vruns = {}
        for bi in range(bpr):
            rs = []
            i = 0
            while i < len(rows):
                y = rows[i]
                if grid.get((y, bi)) is not None:
                    v = grid[(y, bi)][0]
                    y0 = y
                    bits = grid[(y, bi)][1]
                    j = i
                    yy = y
                    while (j + 1 < len(rows) and rows[j + 1] == yy + 1
                           and grid.get((rows[j + 1], bi)) is not None
                           and grid[(rows[j + 1], bi)][0] == v):
                        j += 1
                        yy = rows[j]
                        bits += grid[(yy, bi)][1]
                    rs.append(dict(y0=y0, y1=yy, v=v, bits=bits))
                    i = j + 1
                else:
                    i += 1
            vruns[bi] = rs
        used = set()
        groups = []
        for bi in range(bpr):
            for r in vruns[bi]:
                key = (bi, r["y0"], r["y1"], r["v"])
                if key in used:
                    continue
                b0 = bi
                bits = r["bits"]
                used.add(key)
                bb = bi
                while (bb + 1) in vruns:
                    nxt = [q for q in vruns[bb + 1]
                           if q["y0"] == r["y0"] and q["y1"] == r["y1"] and q["v"] == r["v"]]
                    if not nxt:
                        break
                    bb += 1
                    bits += nxt[0]["bits"]
                    used.add((bb, r["y0"], r["y1"], r["v"]))
                mode, extra = AR.value_mode(data, pw, r["y0"], b0, r["v"])
                ww = bb - b0 + 1
                hh = r["y1"] - r["y0"] + 1
                tok = 5 + 2 + extra + gbits(ww) + gbits(hh)
                groups.append(dict(y0=r["y0"], y1=r["y1"], x0=b0, w=ww, v=r["v"],
                                   bits=float(bits), tok=tok, used=float(bits) > tok))
        cov = set()
        for g in groups:
            if not g["used"]:
                continue
            for y in range(g["y0"], g["y1"] + 1):
                for bi in range(g["x0"], g["x0"] + g["w"]):
                    cov.add((y, bi))
        tok_blocks = defaultdict(list)
        for b in L["blocks"]:
            if b["plane"] == name and b["kind"] == "zero_run":
                tok_blocks[b["token_index"]].append((b["y"], b["bi"]))
        partial = 0
        extra_bits = 0
        for ti, bs in tok_blocks.items():
            c = [(y, bi) in cov for y, bi in bs]
            if any(c) and not all(c):
                partial += 1
                unc = [bi for (y, bi), cc in zip(bs, c) if not cc]
                runs = 1
                for a, b2 in zip(unc, unc[1:]):
                    if b2 != a + 1:
                        runs += 1
                rem = len(unc)
                # try both tag0 per block and zero-run per contiguous remainder
                extra_bits += min(4 * rem, 13 * runs)
        col_nom = sum(g["bits"] - g["tok"] for g in groups if g["used"])
        col_adj = col_nom - extra_bits
        rows_out.append(dict(plane=name, row_groups=planes[name]["s2b_groups"], row_used=planes[name]["s2b_used"],
                             row_model_saved_bits=row_saved, row_model_saved_bytes=row_saved / 8,
                             col_groups=len(groups), col_used=sum(1 for g in groups if g["used"]),
                             col_nominal_saved_bits=col_nom, col_nominal_saved_bytes=col_nom / 8,
                             col_partial_zero_tokens=partial, col_split_extra_bits=extra_bits,
                             col_adjusted_saved_bits=col_adj, col_adjusted_saved_bytes=col_adj / 8))
        tot_row += row_saved
        tot_col_nom += col_nom
        tot_col_adj += col_adj
    rows_out.append(dict(plane="TOTAL", row_groups="", row_used="", row_model_saved_bits=tot_row,
                         row_model_saved_bytes=tot_row / 8, col_groups="", col_used="",
                         col_nominal_saved_bits=tot_col_nom, col_nominal_saved_bytes=tot_col_nom / 8,
                         col_partial_zero_tokens="", col_split_extra_bits="",
                         col_adjusted_saved_bits=tot_col_adj, col_adjusted_saved_bytes=tot_col_adj / 8))
    with open(RES / "decomposition_sensitivity.csv", "w", newline="") as f:
        wr = csv.DictWriter(f, fieldnames=list(rows_out[0].keys()))
        wr.writeheader()
        wr.writerows(rows_out)
    for r in rows_out:
        print(r)


if __name__ == "__main__":
    main()
