#!/usr/bin/env python3
"""Independent QNC3 v1 decoder written from QNC3-spec.md (not from the C code).

Public entry points:
    parse_header(data) -> (fmt_flag, W, H)
    decode(data, stats=None) -> raw bytes
    DecodeError.code is one of MAGIC/TRUNCATED/FLAGS/DIMENSIONS/LIMIT/GRAMMAR/TRAILING.

The optional stats dict records which tags, token kinds, A-subheader modes,
B2R opcodes and flags were actually exercised (used by crosscheck_ref.py).
"""

FMT_NAME = {0x00: "RGB24", 0x24: "RGBA32", 0x01: "I420", 0x15: "YUVA420P"}
MAX_DIM = 65535


class DecodeError(Exception):
    def __init__(self, code, detail=""):
        super().__init__(code + (": " + detail if detail else ""))
        self.code = code
        self.detail = detail


def inc(stats, *path):
    if stats is None:
        return
    d = stats
    for k in path[:-1]:
        d = d.setdefault(k, {})
    k = path[-1]
    d[k] = d.get(k, 0) + 1


def parse_header(data):
    if len(data) < 4:
        raise DecodeError("TRUNCATED", "header < 4")
    if data[:4] != b"QNC3":
        raise DecodeError("MAGIC")
    if len(data) < 14:
        raise DecodeError("TRUNCATED", "header < 14")
    if data[5] != 0:
        raise DecodeError("FLAGS", "hflags")
    fmt = data[4]
    if fmt not in FMT_NAME:
        raise DecodeError("FLAGS", "fmt")
    W = int.from_bytes(data[6:10], "little")
    H = int.from_bytes(data[10:14], "little")
    if W == 0 or H == 0:
        raise DecodeError("DIMENSIONS")
    if W > MAX_DIM or H > MAX_DIM:
        raise DecodeError("LIMIT", "dimensions")
    return fmt, W, H


def take(data, p, n, end):
    if p + n > end:
        raise DecodeError("GRAMMAR", "truncated payload")
    return data[p:p + n], p + n


def unpack_bits(buf, n, w):
    """n unsigned w-bit fields packed LSB-first (spec section 2)."""
    out = []
    for i in range(n):
        bit = i * w
        j = bit >> 3
        sh = bit & 7
        v = buf[j] >> sh
        if sh + w > 8:
            v |= buf[j + 1] << (8 - sh)
        out.append(v & ((1 << w) - 1))
    return out


def sign4(v):
    return (v | 0xF0) if (v & 8) else v


def read_residual_block(data, p, end, tag, n, rgb, stats, profile):
    """Decode a shared n-sample residual block payload; returns (new_p, [d0..dn-1])."""
    inc(stats, "tags", profile, str(tag))
    if tag == 0:
        return p, [0] * n
    if rgb and tag >= 14:
        raise DecodeError("GRAMMAR", "rgb tag 14/15")
    if 1 <= tag <= 8:
        w = tag
        nb = (n * w + 7) // 8
        buf, p = take(data, p, nb, end)
        bias = 1 << (w - 1)
        return p, [(c - bias) & 255 for c in unpack_bits(buf, n, w)]
    if tag == 9:
        if p >= end:
            raise DecodeError("GRAMMAR", "sparse1 truncated")
        byte = data[p]
        p += 1
        pos, val = byte & 15, byte >> 4
        if pos >= n:
            raise DecodeError("GRAMMAR", "sparse1 pos")
        d = [0] * n
        d[pos] = sign4(val)
        return p, d
    if tag == 10 or tag == 11:
        chunks = (n + 7) // 8
        bmb, p = take(data, p, chunks, end)
        bm = 0
        for i, b in enumerate(bmb):
            bm |= b << (8 * i)
        if bm == 0 or (bm >> n) != 0:
            raise DecodeError("GRAMMAR", "sparse bitmap")
        positions = [i for i in range(n) if (bm >> i) & 1]
        d = [0] * n
        if tag == 10:
            nb = (len(positions) + 1) // 2
            buf, p = take(data, p, nb, end)
            for k, pos in enumerate(positions):
                d[pos] = sign4((buf[k // 2] >> (4 * (k % 2))) & 15)
        else:
            buf, p = take(data, p, len(positions), end)
            for k, pos in enumerate(positions):
                d[pos] = buf[k]
        return p, d
    if tag == 12:
        buf, p = take(data, p, 3, end)
        p0, p1 = buf[0] & 15, buf[0] >> 4
        if not (p1 > p0 and p1 < n):
            raise DecodeError("GRAMMAR", "sparse2 positions")
        d = [0] * n
        d[p0], d[p1] = buf[1], buf[2]
        return p, d
    if tag == 13 and rgb:
        buf, p = take(data, p, 1, end)
        return p, [buf[0]] * n
    # YUV ESCAPE2/4/3 (tag 13/14/15, rgb=False)
    k = 2 if tag == 13 else (4 if tag == 14 else 3)
    bias = 1 << (k - 1)
    esc = (1 << k) - 1
    nb = (n * k + 7) // 8
    buf, p = take(data, p, nb, end)
    codes = unpack_bits(buf, n, k)
    d = [(c - bias) & 255 for c in codes]
    exc = [i for i, c in enumerate(codes) if c == esc]
    ebuf, p = take(data, p, len(exc), end)
    for i, pos in enumerate(exc):
        d[pos] = ebuf[i]
    return p, d


def recon_left(prev, d):
    out = []
    for x in d:
        prev = (prev + x) & 255
        out.append(prev)
    return out


def recon_up(up, d):
    return [(up[i] + d[i]) & 255 for i in range(len(d))]


def _decode_block_into(buf, off, n, field, prev, up, data, p, end, stats, profile):
    """Decode one YUV/A block into bytearray buf at off; n must be > 0."""
    pred = field & 1
    tag = field >> 1
    inc(stats, "block_pred", "UP" if pred else "LEFT")
    p, d = read_residual_block(data, p, end, tag, n, False, stats, profile)
    if pred:
        if up is None:
            raise DecodeError("GRAMMAR", "up prediction without up row")
        vals = recon_up(up, d)
    else:
        vals = recon_left(prev, d)
    buf[off:off + n] = bytes(vals)
    return p


def _fill(buf, off, n, val):
    if n:
        buf[off:off + n] = bytes([val]) * n


def _left_pred(row0, row1, gx, gy, W, x0):
    """LEFT block-start values for a 2-row group (Y or A plane)."""
    l0 = row0[y0_index(gy, W, x0, gx)]
    l1 = row1[y0_index(gy, W, x0, gx, row1=True)] if row1 is not None else 0
    return l0, l1


def y0_index(gy, W, x0, gx, row1=False):
    y0 = 2 * gy + (1 if row1 else 0)
    return y0 * W + x0 - 1


def decode_alpha(data, p, end, A, W, gx, gy, y0, rows, x0, pw, n0, n1, pa0, pa1, stats):
    """A subheader decoder (YUVA420P); returns new payload offset."""
    if p >= end:
        raise DecodeError("GRAMMAR", "alpha subheader truncated")
    a0 = data[p]
    p += 1
    am = a0 & 3
    inc(stats, "a_sub", str(am))
    if am == 0:
        if a0 != 0 or gy == 0:
            raise DecodeError("GRAMMAR", "alpha am0")
        A[y0 * W + x0:y0 * W + x0 + pw] = A[(y0 - 1) * W + x0:(y0 - 1) * W + x0 + pw]
        if rows == 2:
            A[(y0 + 1) * W + x0:(y0 + 1) * W + x0 + pw] = A[y0 * W + x0:y0 * W + x0 + pw]
        return p
    if am == 1:
        if a0 != 1 or p >= end:
            raise DecodeError("GRAMMAR", "alpha am1")
        v = data[p]
        p += 1
        _fill(A, y0 * W + x0, pw, v)
        if rows == 2:
            _fill(A, (y0 + 1) * W + x0, pw, v)
        return p
    if am == 2:
        if p + 2 > end:
            raise DecodeError("GRAMMAR", "alpha am2 truncated")
        ah = a0 | (data[p] << 8) | (data[p + 1] << 16)
        p += 2
        fields = [(ah >> (2 + 5 * s)) & 31 for s in range(4)]
        # slot 0
        up = A[(y0 - 1) * W + x0:(y0 - 1) * W + x0 + n0] if gy > 0 else None
        p = _decode_block_into(A, y0 * W + x0, n0, fields[0], pa0, up, data, p, end, stats, "YUVA420P")
        # slot 1 (row0 second half)
        if n1 > 0:
            prev1 = A[y0 * W + x0 + 15]
            up1 = A[(y0 - 1) * W + x0 + 16:(y0 - 1) * W + x0 + 16 + n1] if gy > 0 else None
            p = _decode_block_into(A, y0 * W + x0 + 16, n1, fields[1], prev1, up1, data, p, end, stats, "YUVA420P")
        if rows == 2:
            up2 = A[y0 * W + x0:y0 * W + x0 + n0] if gy > 0 else None
            p = _decode_block_into(A, (y0 + 1) * W + x0, n0, fields[2], pa1, up2, data, p, end, stats, "YUVA420P")
            if n1 > 0:
                prev3 = A[(y0 + 1) * W + x0 + 15]
                up3 = A[y0 * W + x0 + 16:y0 * W + x0 + 16 + n1] if gy > 0 else None
                p = _decode_block_into(A, (y0 + 1) * W + x0 + 16, n1, fields[3], prev3, up3, data, p, end, stats, "YUVA420P")
        return p
    # am == 3: quirk-compatible with the reference: m6=a0>>2 must be nonzero,
    # k=popcount(a0 & 0x3C) <= 2; k may be 0 if bits 6..7 are nonzero.
    m6 = a0 >> 2
    k = bin(a0 & 0x3C).count("1")
    inc(stats, "a_sub3_k", str(k))
    if m6 == 0 or k > 2 or p >= end:
        raise DecodeError("GRAMMAR", "alpha am3 header")
    ah = a0 | (data[p] << 8)
    p += 1
    j = 0
    for slot in range(4):
        if slot == 0:
            off, nn, pv = y0 * W + x0, n0, pa0
            up = A[(y0 - 1) * W + x0:(y0 - 1) * W + x0 + n0] if gy > 0 else None
        elif slot == 1:
            if n1 > 0:
                off, nn = y0 * W + x0 + 16, n1
                pv = A[y0 * W + x0 + 15]
                up = A[(y0 - 1) * W + x0 + 16:(y0 - 1) * W + x0 + 16 + n1] if gy > 0 else None
            else:
                off, nn, pv, up = 0, 0, 0, None
        elif slot == 2:
            if rows == 2:
                off, nn, pv = (y0 + 1) * W + x0, n0, pa1
                up = A[y0 * W + x0:y0 * W + x0 + n0] if gy > 0 else None
            else:
                off, nn, pv, up = 0, 0, 0, None
        else:
            if rows == 2 and n1 > 0:
                off, nn = (y0 + 1) * W + x0 + 16, n1
                pv = A[(y0 + 1) * W + x0 + 15]
                up = A[y0 * W + x0 + 16:y0 * W + x0 + 16 + n1] if gy > 0 else None
            else:
                off, nn, pv, up = 0, 0, 0, None
        if (a0 >> 2) & (1 << slot):
            f = (ah >> (6 + 5 * j)) & 31
            j += 1
            if nn > 0:
                p = _decode_block_into(A, off, nn, f, pv, up, data, p, end, stats, "YUVA420P")
        else:
            if nn > 0:
                _fill(A, off, nn, pv)
    return p


def _yuv_group_params(W, H, cw, gx, gy):
    y0 = 2 * gy
    rows = 2 if y0 + 1 < H else 1
    x0 = 32 * gx
    pw = min(32, W - x0)
    n0 = min(pw, 16)
    n1 = max(pw - 16, 0)
    xc = 16 * gx
    nc = min(16, cw - xc)
    return y0, rows, x0, pw, n0, n1, xc, nc


def _yuv_left_vals(Y, U, V, A, W, cw, gx, gy, x0, xc, rows, y0):
    l_y0 = Y[y0 * W + x0 - 1] if (gx > 0 or gy > 0) else 0
    l_y1 = Y[(y0 + 1) * W + x0 - 1] if (rows == 2 and gx > 0) else 0
    l_u = U[gy * cw + xc - 1] if (gx > 0 or gy > 0) else 0
    l_v = V[gy * cw + xc - 1] if (gx > 0 or gy > 0) else 0
    return l_y0, l_y1, l_u, l_v


def _yuv_fill_left(Y, U, V, A, W, cw, gx, gy, y0, rows, x0, pw, xc, nc):
    l_y0 = Y[y0 * W + x0 - 1] if (gx > 0 or gy > 0) else 0
    l_y1 = Y[(y0 + 1) * W + x0 - 1] if (rows == 2 and gx > 0) else 0
    l_u = U[gy * cw + xc - 1] if (gx > 0 or gy > 0) else 0
    l_v = V[gy * cw + xc - 1] if (gx > 0 or gy > 0) else 0
    _fill(Y, y0 * W + x0, pw, l_y0)
    if rows == 2:
        _fill(Y, (y0 + 1) * W + x0, pw, l_y1)
    _fill(U, gy * cw + xc, nc, l_u)
    _fill(V, gy * cw + xc, nc, l_v)
    if A is not None:
        a0 = A[y0 * W + x0 - 1] if (gx > 0 or gy > 0) else 0
        _fill(A, y0 * W + x0, pw, a0)
        if rows == 2:
            a1 = A[(y0 + 1) * W + x0 - 1] if gx > 0 else 0
            _fill(A, (y0 + 1) * W + x0, pw, a1)


def _yuv_fill_up(Y, U, V, A, W, cw, gx, gy, y0, rows, x0, pw, xc, nc):
    if gy == 0:
        raise DecodeError("GRAMMAR", "up run at first group row")
    Y[y0 * W + x0:y0 * W + x0 + pw] = Y[(y0 - 1) * W + x0:(y0 - 1) * W + x0 + pw]
    if rows == 2:
        Y[(y0 + 1) * W + x0:(y0 + 1) * W + x0 + pw] = Y[y0 * W + x0:y0 * W + x0 + pw]
    U[gy * cw + xc:gy * cw + xc + nc] = U[(gy - 1) * cw + xc:(gy - 1) * cw + xc + nc]
    V[gy * cw + xc:gy * cw + xc + nc] = V[(gy - 1) * cw + xc:(gy - 1) * cw + xc + nc]
    if A is not None:
        A[y0 * W + x0:y0 * W + x0 + pw] = A[(y0 - 1) * W + x0:(y0 - 1) * W + x0 + pw]
        if rows == 2:
            A[(y0 + 1) * W + x0:(y0 + 1) * W + x0 + pw] = A[y0 * W + x0:y0 * W + x0 + pw]


def decode_yuv(payload, W, H, yuva, stats):
    cw = (W + 1) // 2
    ch = (H + 1) // 2
    ngx = (W + 31) // 32
    ngy = (H + 1) // 2
    Y = bytearray(W * H)
    U = bytearray(cw * ch)
    V = bytearray(cw * ch)
    A = bytearray(W * H) if yuva else None
    profile = "YUVA420P" if yuva else "I420"
    end = len(payload)
    p = 0
    run = 0
    run_kind = 0
    for gy in range(ngy):
        for gx in range(ngx):
            y0, rows, x0, pw, n0, n1, xc, nc = _yuv_group_params(W, H, cw, gx, gy)
            if run:
                inc(stats, "yuv_run_filled", str(run_kind))
                if run_kind == 1:
                    _yuv_fill_left(Y, U, V, A, W, cw, gx, gy, y0, rows, x0, pw, xc, nc)
                else:
                    _yuv_fill_up(Y, U, V, A, W, cw, gx, gy, y0, rows, x0, pw, xc, nc)
                run -= 1
                continue
            if p >= end:
                raise DecodeError("GRAMMAR", "expected YUV token")
            tok = payload[p]
            p += 1
            kind = tok & 3
            inc(stats, "yuv_kind", str(kind))
            if kind == 1:
                dirbit = (tok >> 2) & 1
                cnt5 = tok >> 3
                if cnt5 == 0:
                    raise DecodeError("GRAMMAR", "YUV run count 0")
                if cnt5 == 31:
                    if p >= end:
                        raise DecodeError("GRAMMAR", "YUV run ext truncated")
                    cnt = 31 + payload[p]
                    p += 1
                    inc(stats, "run_ext", "YUV")
                else:
                    cnt = cnt5
                run_kind = 2 if dirbit else 1
                inc(stats, "run_dir", "YUV_UP" if dirbit else "YUV_LEFT")
                if run_kind == 1:
                    _yuv_fill_left(Y, U, V, A, W, cw, gx, gy, y0, rows, x0, pw, xc, nc)
                else:
                    _yuv_fill_up(Y, U, V, A, W, cw, gx, gy, y0, rows, x0, pw, xc, nc)
                run = cnt - 1
                continue
            if kind == 2:
                yconst = (tok >> 2) & 1
                achg = (tok >> 3) & 1
                yup = (tok >> 4) & 1
                if (tok & 0xE0) or (achg and not yuva) or (yup and (yconst or gy == 0)):
                    raise DecodeError("GRAMMAR", "short group flags")
                inc(stats, "short_flags", ("yconst" if yconst else ("yup" if yup else "leftzero")) + ("+achg" if achg else ""))
                if yconst:
                    q, p = take(payload, p, 6, end)
                    Y[y0 * W + x0:y0 * W + x0 + n0] = bytes([q[0]]) * n0
                    if n1:
                        Y[y0 * W + x0 + 16:y0 * W + x0 + 16 + n1] = bytes([q[1]]) * n1
                    if rows == 2:
                        Y[(y0 + 1) * W + x0:(y0 + 1) * W + x0 + n0] = bytes([q[2]]) * n0
                        if n1:
                            Y[(y0 + 1) * W + x0 + 16:(y0 + 1) * W + x0 + 16 + n1] = bytes([q[3]]) * n1
                    _fill(U, gy * cw + xc, nc, q[4])
                    _fill(V, gy * cw + xc, nc, q[5])
                elif yup:
                    Y[y0 * W + x0:y0 * W + x0 + pw] = Y[(y0 - 1) * W + x0:(y0 - 1) * W + x0 + pw]
                    if rows == 2:
                        Y[(y0 + 1) * W + x0:(y0 + 1) * W + x0 + pw] = Y[y0 * W + x0:y0 * W + x0 + pw]
                    U[gy * cw + xc:gy * cw + xc + nc] = U[(gy - 1) * cw + xc:(gy - 1) * cw + xc + nc]
                    V[gy * cw + xc:gy * cw + xc + nc] = V[(gy - 1) * cw + xc:(gy - 1) * cw + xc + nc]
                else:
                    _yuv_fill_left(Y, U, V, None, W, cw, gx, gy, y0, rows, x0, pw, xc, nc)
                if yuva:
                    pa0 = A[y0 * W + x0 - 1] if (gx > 0 or gy > 0) else 0
                    pa1 = A[(y0 + 1) * W + x0 - 1] if (rows == 2 and gx > 0) else 0
                    if achg:
                        p = decode_alpha(payload, p, end, A, W, gx, gy, y0, rows, x0, pw, n0, n1, pa0, pa1, stats)
                    else:
                        _fill(A, y0 * W + x0, pw, pa0)
                        if rows == 2:
                            _fill(A, (y0 + 1) * W + x0, pw, pa1)
                continue
            if kind == 3 and not yuva:
                raise DecodeError("GRAMMAR", "kind 3 on I420")
            b, p = take(payload, p, 3, end)
            hdr = tok | (b[0] << 8) | (b[1] << 16) | (b[2] << 24)
            f = [(hdr >> off) & 31 for off in (2, 7, 12, 17, 22, 27)]
            # Y row0 first half
            up = Y[(y0 - 1) * W + x0:(y0 - 1) * W + x0 + n0] if gy > 0 else None
            l0 = Y[y0 * W + x0 - 1] if (gx > 0 or gy > 0) else 0
            p = _decode_block_into(Y, y0 * W + x0, n0, f[0], l0, up, payload, p, end, stats, profile)
            # Y row0 second half
            if n1 > 0:
                prev1 = Y[y0 * W + x0 + 15]
                up1 = Y[(y0 - 1) * W + x0 + 16:(y0 - 1) * W + x0 + 16 + n1] if gy > 0 else None
                p = _decode_block_into(Y, y0 * W + x0 + 16, n1, f[1], prev1, up1, payload, p, end, stats, profile)
            # Y row1
            if rows == 2:
                l1 = Y[(y0 + 1) * W + x0 - 1] if gx > 0 else 0
                up2 = Y[y0 * W + x0:y0 * W + x0 + n0] if gy > 0 else None
                p = _decode_block_into(Y, (y0 + 1) * W + x0, n0, f[2], l1, up2, payload, p, end, stats, profile)
                if n1 > 0:
                    prev3 = Y[(y0 + 1) * W + x0 + 15]
                    up3 = Y[y0 * W + x0 + 16:y0 * W + x0 + 16 + n1] if gy > 0 else None
                    p = _decode_block_into(Y, (y0 + 1) * W + x0 + 16, n1, f[3], prev3, up3, payload, p, end, stats, profile)
            # U, V
            ul = U[gy * cw + xc - 1] if (gx > 0 or gy > 0) else 0
            uup = U[(gy - 1) * cw + xc:(gy - 1) * cw + xc + nc] if gy > 0 else None
            p = _decode_block_into(U, gy * cw + xc, nc, f[4], ul, uup, payload, p, end, stats, profile)
            vl = V[gy * cw + xc - 1] if (gx > 0 or gy > 0) else 0
            vup = V[(gy - 1) * cw + xc:(gy - 1) * cw + xc + nc] if gy > 0 else None
            p = _decode_block_into(V, gy * cw + xc, nc, f[5], vl, vup, payload, p, end, stats, profile)
            if yuva:
                pa0 = A[y0 * W + x0 - 1] if (gx > 0 or gy > 0) else 0
                pa1 = A[(y0 + 1) * W + x0 - 1] if (rows == 2 and gx > 0) else 0
                if kind == 0:
                    _fill(A, y0 * W + x0, pw, pa0)
                    if rows == 2:
                        _fill(A, (y0 + 1) * W + x0, pw, pa1)
                else:
                    p = decode_alpha(payload, p, end, A, W, gx, gy, y0, rows, x0, pw, n0, n1, pa0, pa1, stats)
    if run != 0:
        raise DecodeError("GRAMMAR", "YUV run past image end")
    if p != end:
        raise DecodeError("TRAILING")
    if yuva:
        return bytes(Y + U + V + A)
    return bytes(Y + U + V)


def _cache_idx(px):
    return (3 * px[0] + 5 * px[1] + 7 * px[2] + 11 * px[3]) & 63


def _decode_rgb_group(raw, W, H, nch, x, y, n, prev, data, p, end, pred, t0, t1, t2, stats, profile,
                      apred=None, atag=None, explicit_alpha=False):
    """Decode 3 colour blocks (+ optional alpha block) at (x,y), write raw; return (p, pixels, alpha_load)."""
    inc(stats, "rgb_pred", "UP" if pred else "LEFT")
    if explicit_alpha:
        inc(stats, "rgba_apred", "UP" if apred else "LEFT")
    up_px = None
    if pred or (explicit_alpha and apred):
        if y == 0:
            raise DecodeError("GRAMMAR", "up prediction on first row")
        base_off = ((y - 1) * W + x) * nch
        up_px = []
        for i in range(n):
            o = base_off + i * nch
            if nch == 4:
                up_px.append((raw[o], raw[o + 1], raw[o + 2], raw[o + 3]))
            else:
                up_px.append((raw[o], raw[o + 1], raw[o + 2], 255))
    pt = [(prev[0] - prev[1]) & 255, prev[1], (prev[2] - prev[1]) & 255]
    vals = []
    for c, tag in enumerate((t0, t1, t2)):
        p, d = read_residual_block(data, p, end, tag, n, True, stats, profile)
        if pred:
            upc = [((px[0] - px[1]) & 255, px[1], (px[2] - px[1]) & 255) for px in up_px]
            vals.append([(upc[i][c] + d[i]) & 255 for i in range(n)])
        else:
            vals.append(recon_left(pt[c], d))
    if nch == 4:
        if not explicit_alpha:
            avals = [prev[3]] * n
        else:
            p, d = read_residual_block(data, p, end, atag, n, True, stats, profile)
            if apred:
                avals = [(up_px[i][3] + d[i]) & 255 for i in range(n)]
            else:
                avals = recon_left(prev[3], d)
    else:
        avals = [255] * n
    pixels = []
    for i in range(n):
        R = (vals[0][i] + vals[1][i]) & 255
        G = vals[1][i]
        B = (vals[2][i] + vals[1][i]) & 255
        pixels.append((R, G, B, avals[i]))
    off = (y * W + x) * nch
    for i, px in enumerate(pixels):
        o = off + i * nch
        raw[o] = px[0]
        raw[o + 1] = px[1]
        raw[o + 2] = px[2]
        if nch == 4:
            raw[o + 3] = px[3]
    return p, pixels


def decode_rgb(payload, W, H, nch, stats):
    raw = bytearray(W * H * nch)
    prev = [0, 0, 0, 255]
    cache = [bytearray(4) for _ in range(64)]
    gpr = (W + 15) // 16
    profile = "RGB24" if nch == 3 else "RGBA32"
    x = y = 0
    end = len(payload)
    p = 0
    while y < H:
        n = min(16, W - x)
        if p >= end:
            raise DecodeError("GRAMMAR", "expected RGB token")
        b0 = payload[p]
        p += 1
        kind = b0 & 3
        inc(stats, "rgb_kind", str(kind))
        if kind == 1 or kind == 2:
            c6 = b0 >> 2
            if c6 == 0:
                raise DecodeError("GRAMMAR", "RGB run count 0")
            if c6 == 63:
                if p >= end:
                    raise DecodeError("GRAMMAR", "RGB run ext truncated")
                cnt = 63 + payload[p]
                p += 1
                inc(stats, "run_ext", "RGB")
            else:
                cnt = c6
            if kind == 2 and y == 0:
                raise DecodeError("GRAMMAR", "RGB up run on row 0")
            remaining = (gpr - (x >> 4)) + (H - 1 - y) * gpr
            if cnt > remaining:
                raise DecodeError("GRAMMAR", "RGB run past image end")
            inc(stats, "run_dir", "RGB_UP" if kind == 2 else "RGB_LEFT")
            for _ in range(cnt):
                nn = min(16, W - x)
                off = (y * W + x) * nch
                if kind == 1:
                    for i in range(nn):
                        raw[off + i * nch:off + i * nch + nch] = bytes(prev[:nch])
                else:
                    if y == 0:
                        raise DecodeError("GRAMMAR", "RGB up run on row 0")
                    src = ((y - 1) * W + x) * nch
                    raw[off:off + nn * nch] = raw[src:src + nn * nch]
                    last = off + (nn - 1) * nch
                    prev = list(raw[last:last + nch]) + ([255] if nch == 3 else [])
                    if nch == 3:
                        prev[3] = 255
                x += nn
                if x >= W:
                    x = 0
                    y += 1
            cache[_cache_idx(prev)] = bytearray(prev)
            continue
        if kind == 3:
            sub = b0 >> 2
            inc(stats, "rgb_sub", str(sub))
            if sub == 0:
                if nch != 4:
                    raise DecodeError("GRAMMAR", "RGBA alpha-change group in RGB")
                b, p = take(payload, p, 3, end)
                h24 = b[0] | (b[1] << 8) | (b[2] << 16)
                if h24 >> 18:
                    raise DecodeError("GRAMMAR", "RGBA sub0 reserved bits")
                pred = h24 & 1
                t0 = (h24 >> 1) & 15
                t1 = (h24 >> 5) & 15
                t2 = (h24 >> 9) & 15
                apred = (h24 >> 13) & 1
                atag = (h24 >> 14) & 15
                if (pred or apred) and y == 0:
                    raise DecodeError("GRAMMAR", "up prediction on row 0")
                p, pixels = _decode_rgb_group(raw, W, H, nch, x, y, n, prev, payload, p, end,
                                             pred, t0, t1, t2, stats, profile, apred, atag, True)
                last = pixels[-1]
                prev = list(last)
                inc(stats, "rgba_sub0", "1")
                cache[_cache_idx(prev)] = bytearray(prev)
                for px in pixels:
                    cache[_cache_idx(px)] = bytearray(px)
                x += n
                if x >= W:
                    x = 0
                    y += 1
                continue
            if sub == 4:
                if p >= end:
                    raise DecodeError("GRAMMAR", "B2R cntg missing")
                cntg = payload[p]
                p += 1
                if cntg == 0:
                    raise DecodeError("GRAMMAR", "B2R cntg 0")
                target = 0
                rx, ry = x, y
                for _ in range(cntg):
                    if ry >= H:
                        raise DecodeError("GRAMMAR", "B2R past image end")
                    nn = min(16, W - rx)
                    target += nn
                    rx += nn
                    if rx >= W:
                        rx = 0
                        ry += 1
                inc(stats, "b2r_cntg", str(cntg))
                cur = list(prev)
                if nch == 3:
                    cur[3] = 255
                done = 0
                cx, cy = x, y
                while done < target:
                    if p >= end:
                        raise DecodeError("GRAMMAR", "B2R op truncated")
                    code = payload[p]
                    p += 1
                    count = 1
                    if code == 0xFE:
                        b, p = take(payload, p, 3, end)
                        cur[0], cur[1], cur[2] = b
                        if nch == 3:
                            cur[3] = 255
                        inc(stats, "b2r_ops", "FE")
                    elif code == 0xFF:
                        if nch != 4:
                            raise DecodeError("GRAMMAR", "B2R FF in RGB")
                        b, p = take(payload, p, 4, end)
                        cur = list(b)
                        inc(stats, "b2r_ops", "FF")
                    elif code < 0x40:
                        cur = list(cache[code & 63])
                        if nch == 3:
                            cur[3] = 255
                        inc(stats, "b2r_ops", "INDEX")
                    elif code < 0x80:
                        dr = ((code >> 4) & 3) - 2
                        dg = ((code >> 2) & 3) - 2
                        db = (code & 3) - 2
                        cur[0] = (cur[0] + dr) & 255
                        cur[1] = (cur[1] + dg) & 255
                        cur[2] = (cur[2] + db) & 255
                        inc(stats, "b2r_ops", "DIFF")
                    elif code < 0xC0:
                        if p >= end:
                            raise DecodeError("GRAMMAR", "B2R LUMA truncated")
                        b2 = payload[p]
                        p += 1
                        dg = (code & 63) - 32
                        dr = dg - 8 + ((b2 >> 4) & 15)
                        db = dg - 8 + (b2 & 15)
                        cur[0] = (cur[0] + dr) & 255
                        cur[1] = (cur[1] + dg) & 255
                        cur[2] = (cur[2] + db) & 255
                        inc(stats, "b2r_ops", "LUMA")
                    elif code >= 0xFC:
                        raise DecodeError("GRAMMAR", "B2R FC/FD")
                    else:
                        count = (code & 63) + 1
                        inc(stats, "b2r_ops", "RUN")
                    if done + count > target:
                        raise DecodeError("GRAMMAR", "B2R op past target")
                    cache[_cache_idx(cur)] = bytearray(cur)
                    for _ in range(count):
                        off = (cy * W + cx) * nch
                        raw[off:off + nch] = bytes(cur[:nch])
                        cx += 1
                        if cx >= W:
                            cx = 0
                            cy += 1
                    done += count
                prev = list(cur[:nch]) + ([255] if nch == 3 else [])
                if nch == 3:
                    prev[3] = 255
                x, y = cx, cy
                continue
            raise DecodeError("GRAMMAR", "RGB kind3 sub")
        # kind == 0: normal group
        if p >= end:
            raise DecodeError("GRAMMAR", "RGB normal header truncated")
        h16 = b0 | (payload[p] << 8)
        p += 1
        if h16 >> 15:
            raise DecodeError("GRAMMAR", "RGB normal reserved bit15")
        pred = (h16 >> 2) & 1
        t0 = (h16 >> 3) & 15
        t1 = (h16 >> 7) & 15
        t2 = (h16 >> 11) & 15
        if pred and y == 0:
            raise DecodeError("GRAMMAR", "up prediction on row 0")
        p, pixels = _decode_rgb_group(raw, W, H, nch, x, y, n, prev, payload, p, end,
                                     pred, t0, t1, t2, stats, profile)
        prev = list(pixels[-1])
        cache[_cache_idx(prev)] = bytearray(prev)
        if nch == 3:
            inc(stats, "rgb_normal", "3")
        else:
            inc(stats, "rgba_normal_implicit_alpha", "1")
        x += n
        if x >= W:
            x = 0
            y += 1
    if p != end:
        raise DecodeError("TRAILING")
    return bytes(raw)


def decode(data, stats=None, out_format=None):
    """Decode a complete QNC3 stream; returns raw pixel/plane bytes."""
    fmt, W, H = parse_header(data)
    if out_format is not None and out_format != 0xFFFFFFFF and out_format != fmt:
        raise DecodeError("ARG", "out_format")
    payload = data[14:]
    inc(stats, "profiles", FMT_NAME[fmt])
    if fmt in (0x00, 0x24):
        return decode_rgb(payload, W, H, 3 if fmt == 0x00 else 4, stats)
    return decode_yuv(payload, W, H, fmt == 0x15, stats)


def decode_file(stream_path, raw_path=None):
    data = open(stream_path, "rb").read()
    raw = decode(data)
    if raw_path:
        open(raw_path, "wb").write(raw)
    fmt, W, H = parse_header(data)
    return {"format": FMT_NAME[fmt], "width": W, "height": H, "raw_bytes": len(raw)}


if __name__ == "__main__":
    import json, sys
    if len(sys.argv) < 2:
        raise SystemExit("usage: qnc3_decode.py <stream> [raw_out]")
    print(json.dumps(decode_file(sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else None)))