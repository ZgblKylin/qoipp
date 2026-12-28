#!/usr/bin/env python3
"""Shared raw/alpha/block helpers for round14-alpha (stdlib only)."""
from fractions import Fraction
import math


def comb(n, k):
    return math.comb(n, k)


def sparse_floor_bits(n, k):
    """Optimistic lower bound for a lossless block: positions + >=1 bit per nonzero value.
    k==0 needs no value/position bits. Used only for explicit theoretical upper bounds."""
    if k <= 0:
        return 0
    return (comb(n, k) - 1).bit_length() + k


def alpha_stats(alpha, w, h):
    hist = [0] * 256
    for v in alpha:
        hist[v] += 1
    n0, n255 = hist[0], hist[255]
    npart = w * h - n0 - n255
    # exact 4-neighbour boundary pixels
    bnd = bytearray(w * h)
    for y in range(h):
        base = y * w
        row = alpha[base:base + w]
        for x in range(1, w):
            if row[x] != row[x - 1]:
                bnd[base + x] = 1
                bnd[base + x - 1] = 1
    for y in range(1, h):
        base = y * w
        up = base - w
        for x in range(w):
            if alpha[base + x] != alpha[up + x]:
                bnd[base + x] = 1
                bnd[up + x] = 1
    return dict(alpha_zero_px=n0, alpha_full_px=n255, alpha_partial_px=npart,
                alpha_unique=sum(1 for v in hist if v),
                alpha_boundary_px=sum(bnd), boundary=bnd)


def _cat(n0, n255, npart, n):
    if n0 == n:
        return "A0"
    if n255 == n:
        return "A255"
    if npart == n:
        return "PARTIAL"
    return "MIXED"


def y_region_map(alpha, w, h):
    """Map (y,bi) -> dict for 16-sample Y/A blocks (one pixel row tall)."""
    bpr = (w + 15) // 16
    out = {}
    for y in range(h):
        base = y * w
        row = alpha[base:base + w]
        above = alpha[base - w:base] if y > 0 else None
        below = alpha[base + w:base + 2 * w] if y + 1 < h else None
        for bi in range(bpr):
            x = bi * 16
            n = min(16, w - x)
            sl = row[x:x + n]
            n0 = sl.count(0)
            n255 = sl.count(255)
            npart = n - n0 - n255
            b = 0
            for kk in range(1, n):
                b += sl[kk] != sl[kk - 1]
            if x > 0 and row[x - 1] != row[x]:
                b += 1
            if x + n < w and row[x + n - 1] != row[x + n]:
                b += 1
            if above is not None:
                b += sum(1 for a, c in zip(sl, above[x:x + n]) if a != c)
            if below is not None:
                b += sum(1 for a, c in zip(sl, below[x:x + n]) if a != c)
            out[(y, bi)] = dict(cat=_cat(n0, n255, npart, n), n0=n0, n255=n255, npart=npart,
                                boundary=int(b > 0), transitions=b, n=n)
    return out


def chroma_region_map(alpha, w, h):
    """Map (j,bi) -> dict for 16-sample U/V blocks (2x2 pixel footprint per chroma sample)."""
    cw = (w + 1) // 2
    ch = (h + 1) // 2
    bpr = (cw + 15) // 16
    out = {}
    for j in range(ch):
        y0 = 2 * j
        y1 = min(y0 + 1, h - 1)
        for bi in range(bpr):
            cx0 = bi * 16
            cx1 = min(cx0 + 16, cw)
            x0 = 2 * cx0
            x1 = min(2 * cx1, w)  # exclusive
            n = 0
            n0 = n255 = npart = 0
            b = 0
            segs = []
            for yy in (y0, y1) if y1 != y0 else (y0,):
                seg = alpha[yy * w + x0:yy * w + x1]
                segs.append((yy, seg))
                n += len(seg)
                n0 += seg.count(0)
                n255 += seg.count(255)
                npart += len(seg) - seg.count(0) - seg.count(255)
                for kk in range(1, len(seg)):
                    b += seg[kk] != seg[kk - 1]
                if x0 > 0 and alpha[yy * w + x0 - 1] != seg[0]:
                    b += 1
                if x1 < w and seg[-1] != alpha[yy * w + x1]:
                    b += 1
            # vertical transitions inside footprint + top/bottom edges
            for yy, seg in segs:
                if yy == y1 and y1 != y0:
                    upseg = alpha[(yy - 1) * w + x0:(yy - 1) * w + x1]
                    b += sum(1 for a, c in zip(seg, upseg) if a != c)
                if yy == y0 and y0 > 0:
                    upseg = alpha[(yy - 1) * w + x0:(yy - 1) * w + x1]
                    b += sum(1 for a, c in zip(seg, upseg) if a != c)
                if yy == y1 and yy + 1 < h:
                    dnseg = alpha[(yy + 1) * w + x0:(yy + 1) * w + x1]
                    b += sum(1 for a, c in zip(seg, dnseg) if a != c)
            out[(j, bi)] = dict(cat=_cat(n0, n255, npart, n), n0=n0, n255=n255, npart=npart,
                                boundary=int(b > 0), transitions=b, n=n)
    return out


def plane_cost_map(ledger, name, pw, ph):
    """Allocate every plane bit to 16-sample blocks (row bits split evenly across the row's blocks).
    Returns (cost dict (y,bi)->record, bpr). Exact sums verified against plane bits."""
    bpr = (pw + 15) // 16
    recs = {}
    for b in ledger["blocks"]:
        if b["plane"] == name:
            recs[(b["y"], b["bi"])] = b
    row_info = [None] * ph
    for r in ledger["rows"]:
        if r["plane"] != name:
            continue
        if r["kind"] == "coded":
            row_info[r["y"]] = ("coded", r)
        else:
            for yy in range(r["y"], r["y"] + r["n_rows"]):
                row_info[yy] = (r["kind"], r)
    out = {}
    total = Fraction(0)
    for y in range(ph):
        kind, rr = row_info[y]
        if kind == "coded":
            row_share = Fraction(1, bpr)
        else:
            row_share = Fraction(rr["bits"], rr["n_rows"] * bpr)
        for bi in range(bpr):
            rec = recs.get((y, bi))
            if rec is not None:
                tot = row_share + rec["bits"]
                kd = rec["kind"]
                zr = rec["bits"] if kd == "zero_run" else Fraction(0)
                gh = Fraction(10) if kd == "gap8" else Fraction(0)
                gg = Fraction(rec["gamma_bits"]) if kd == "gap8" else Fraction(0)
                gv = Fraction(rec["value_bits"]) if kd == "gap8" else Fraction(0)
                lc = Fraction(rec["control_bits"]) if kd.startswith("legacy") else Fraction(0)
                lp = Fraction(rec["payload_bits"]) if kd.startswith("legacy") else Fraction(0)
                ctl = row_share + zr + gh + lc
                dat = gg + gv + lp
                assert ctl + dat == tot, (kd, ctl, dat, tot)
                out[(y, bi)] = dict(total=tot, control=ctl, data=dat, kind=kd,
                                    n=rec["n"], k=rec["nz"], rec=rec, row_envelope=row_share,
                                    zero_run=zr, gap8_header=gh, gap8_gamma=gg, gap8_value=gv,
                                    legacy_control=lc, legacy_payload=lp)
            else:
                out[(y, bi)] = dict(total=row_share, control=row_share, data=Fraction(0),
                                    kind="row_" + kind, n=min(16, pw - bi * 16), k=None, rec=None,
                                    row_envelope=row_share, zero_run=Fraction(0), gap8_header=Fraction(0),
                                    gap8_gamma=Fraction(0), gap8_value=Fraction(0),
                                    legacy_control=Fraction(0), legacy_payload=Fraction(0))
            total += out[(y, bi)]["total"]
    plane = next(p for p in ledger["planes"] if p["plane"] == name)
    assert total == plane["bits"], (name, total, plane["bits"])
    return out, bpr


def zero_left_up(data, pw, ph, y, bi):
    """Raw-based exact zero-residual test for left and up predictors of a 16-sample block."""
    x = bi * 16
    n = min(16, pw - x)
    row = data[y * pw + x:y * pw + x + n]
    if x == 0:
        zl = all(v == 0 for v in row)
    else:
        prev = data[y * pw + x - 1]
        zl = True
        for v in row:
            if v != prev:
                zl = False
                break
            prev = v
    zu = False
    if y > 0:
        zu = row == data[(y - 1) * pw + x:(y - 1) * pw + x + n]
    return zl, zu

def hidden_rgb_stats(rgba, y_plane, u_plane, v_plane, alpha, w, h):
    cw = (w + 1) // 2
    ch = (h + 1) // 2
    hidden_n = hidden_nz = 0
    hidden_colors = set()
    y_not16 = 0
    for i in range(w * h):
        if alpha[i] == 0:
            hidden_n += 1
            r, g, b = rgba[4 * i], rgba[4 * i + 1], rgba[4 * i + 2]
            if r or g or b:
                hidden_nz += 1
                if len(hidden_colors) < 4096:
                    hidden_colors.add((r, g, b))
            if y_plane[i] != 16:
                y_not16 += 1
    allzero_chroma = u_not128 = v_not128 = 0
    mixed = 0
    mixed_diff = 0
    mixed_u_diff = 0
    mixed_v_diff = 0
    mixed_max = 0
    mixed_alpha_has_hidden_nonzero = 0
    for by in range(ch):
        y0 = 2 * by
        y1 = min(y0 + 1, h - 1)
        for bx in range(cw):
            x0 = 2 * bx
            x1 = min(x0 + 1, w - 1)
            idx = (y0 * w + x0, y0 * w + x1, y1 * w + x0, y1 * w + x1)
            al = [alpha[k] for k in idx]
            nz = sum(1 for v in al if v != 0)
            ci = by * cw + bx
            if nz == 0:
                allzero_chroma += 1
                if u_plane[ci] != 128:
                    u_not128 += 1
                if v_plane[ci] != 128:
                    v_not128 += 1
            elif nz < 4:
                mixed += 1
                su = sv = 0
                cnt = 0
                hid_nz = False
                for k in idx:
                    if alpha[k] != 0:
                        r, g, b = rgba[4 * k], rgba[4 * k + 1], rgba[4 * k + 2]
                        su += ((-38 * r - 74 * g + 112 * b + 128) >> 8) + 128
                        sv += ((112 * r - 94 * g - 18 * b + 128) >> 8) + 128
                        cnt += 1
                    else:
                        r, g, b = rgba[4 * k], rgba[4 * k + 1], rgba[4 * k + 2]
                        if r or g or b:
                            hid_nz = True
                if hid_nz:
                    mixed_alpha_has_hidden_nonzero += 1
                uv = (su + (cnt >> 1)) // cnt
                vv = (sv + (cnt >> 1)) // cnt
                du = abs(uv - u_plane[ci])
                dv = abs(vv - v_plane[ci])
                mixed_diff += du + dv
                mixed_u_diff += du
                mixed_v_diff += dv
                mixed_max = max(mixed_max, du, dv)
    return dict(hidden_transparent_px=hidden_n, hidden_nonzero_rgb_px=hidden_nz,
                hidden_unique_rgb=len(hidden_colors),
                hidden_y_not16_px=y_not16,
                allzero_chroma_samples=allzero_chroma,
                allzero_chroma_u_not128=u_not128, allzero_chroma_v_not128=v_not128,
                mixed_alpha_chroma_samples=mixed,
                mixed_hidden_nonzero_chroma=mixed_alpha_has_hidden_nonzero,
                mixed_chroma_diff_sum=mixed_diff, mixed_u_diff_sum=mixed_u_diff,
                mixed_v_diff_sum=mixed_v_diff, mixed_chroma_absdiff_max=mixed_max)