#!/usr/bin/env python3
"""Bit-accurate parser for actual QNC2 0x15 (YUVA) streams with per-block detail.

Written for round14-alpha from yuva11/FORMAT.md and cross-checked against
analysis of the unchanged merged candidate (copy799 + geom13, header SHA c514d0...).
It never encodes or modifies codec state. All bit costs are exact stream costs;
regional allocations (RUN tokens spread over covered blocks) are marked Fraction.
"""
from fractions import Fraction
import struct, zlib

MAGIC = b"QNC2"
WIDTHS = (0, 2, 3, 4, 5, 6, 7, 8)
UNZIG = tuple((u >> 1) ^ -(u & 1) for u in range(256))
MASKS = tuple((1 << n) - 1 for n in range(33))


class DecodeError(Exception):
    pass


class BitReader:
    __slots__ = ("data", "pos", "total")

    def __init__(self, data):
        self.data = data
        self.pos = 0
        self.total = len(data) * 8

    def get(self, n):
        if n == 0:
            return 0
        pos = self.pos
        if pos + n > self.total:
            raise DecodeError("ERR_TRUNCATED payload bits")
        b = pos >> 3
        v = int.from_bytes(self.data[b:b + 4], "little") >> (pos & 7)
        self.pos = pos + n
        return v & MASKS[n]


def read_gamma(br):
    get = br.get
    k = 0
    while get(1) == 0:
        k += 1
        if k > 16:
            raise DecodeError("ERR_RUN overlong gamma")
    r = 0
    for _ in range(k):
        r = (r << 1) | get(1)
    return (1 << k) | r


def _read_uleb(data, off):
    val = 0
    for i in range(3):
        b = data[off + i]
        val |= (b & 0x7F) << (7 * i)
        if (b & 0x80) == 0:
            if i > 0 and b == 0:
                raise DecodeError("ERR_GRAMMAR overlong uleb")
            return val, i + 1
    raise DecodeError("ERR_LIMIT uleb")


def parse_header(stream):
    n = len(stream)
    if n < 5 or bytes(stream[:4]) != MAGIC:
        raise DecodeError("ERR_MAGIC/TRUNCATED")
    f = stream[4]
    if f != 0x15:
        raise DecodeError("ERR_FLAGS expected 0x15")
    w, uw = _read_uleb(stream, 5)
    h, uh = _read_uleb(stream, 5 + uw)
    cw = (w + 1) // 2
    ch = (h + 1) // 2
    wh = w * h
    cc = cw * ch
    return w, h, f, 5 + uw + uh, wh + 2 * cc + wh


def decode_gh_tracked(br, tag, row, above, x, n):
    """Decode one legacy GH block; return list of signed residual d (0=repeat)."""
    get = br.get
    unzig = UNZIG
    res = [0] * n
    if tag < 0 or tag > 14:
        raise DecodeError("ERR_GRAMMAR bad GH tag")
    if tag < 8:
        w = WIDTHS[tag]
        if above is None:
            prev = 0 if x == 0 else row[x - 1]
            if w == 0:
                row[x:x + n] = bytes([prev]) * n
            else:
                for i in range(n):
                    d = unzig[get(w)]
                    res[i] = d
                    prev = (prev + d) & 255
                    row[x + i] = prev
        else:
            if w == 0:
                row[x:x + n] = above[x:x + n]
            else:
                for i in range(n):
                    d = unzig[get(w)]
                    res[i] = d
                    row[x + i] = (above[x + i] + d) & 255
    elif tag < 14:
        k = tag - 8
        if above is None:
            prev = 0 if x == 0 else row[x - 1]
        for i in range(n):
            q = 0
            while get(1) == 0:
                q += 1
                if q > 255:
                    raise DecodeError("ERR_BITS rice unary")
            rem = get(k) if k else 0
            u = (q << k) | rem
            if u > 255:
                raise DecodeError("ERR_BITS rice u")
            d = unzig[u]
            res[i] = d
            if above is None:
                prev = (prev + d) & 255
                row[x + i] = prev
            else:
                row[x + i] = (above[x + i] + d) & 255
    else:
        if above is None:
            prev = 0 if x == 0 else row[x - 1]
        for i in range(n):
            u = 0
            got = False
            for j in range(4):
                if get(1):
                    u = j
                    got = True
                    break
            if not got:
                u = get(8)
                if u < 4:
                    raise DecodeError("ERR_GRAMMAR noncanonical tag14")
            d = unzig[u]
            res[i] = d
            if above is None:
                prev = (prev + d) & 255
                row[x + i] = prev
            else:
                row[x + i] = (above[x + i] + d) & 255
    return res


def decode_gap8_tracked(br, row, above, x, n):
    get = br.get
    start = br.pos
    nz = 0
    gamma_bits = 0
    value_bits = 0
    gaps = []
    res = [0] * n
    unzig = UNZIG
    if above is None:
        prev = 0 if x == 0 else row[x - 1]
    pos = 0
    while pos < n:
        gs = br.pos
        gn = read_gamma(br)
        gamma_bits += br.pos - gs
        if gn == 0:
            raise DecodeError("ERR_RUN gamma zero")
        gap = gn - 1
        if gap > n - pos:
            raise DecodeError("ERR_RUN gap crosses block")
        gaps.append(gap)
        if gap:
            if above is None:
                row[x + pos:x + pos + gap] = bytes([prev]) * gap
            else:
                row[x + pos:x + pos + gap] = above[x + pos:x + pos + gap]
            pos += gap
        if pos == n:
            break
        u = get(8)
        value_bits += 8
        if u == 0:
            raise DecodeError("ERR_GRAMMAR zero gap8 value")
        nz += 1
        d = unzig[u]
        res[pos] = d
        if above is None:
            prev = (prev + d) & 255
            row[x + pos] = prev
        else:
            row[x + pos] = (above[x + pos] + d) & 255
        pos += 1
    body = br.pos - start
    assert body == gamma_bits + value_bits, (body, gamma_bits, value_bits)
    return dict(body=body, gamma_bits=gamma_bits, value_bits=value_bits, nz=nz, gaps=gaps, residuals=res)


PLANE_FIELDS = [
    "bits", "row_coded", "row_coded_prefix_bits",
    "const_runs", "const_rows", "const_bits", "repeat_runs", "repeat_rows", "repeat_bits",
    "gap8_blocks", "gap8_full_blocks", "gap8_tail_blocks", "gap8_left_blocks", "gap8_up_blocks",
    "gap8_header_bits", "gap8_body_bits", "gap8_gamma_bits", "gap8_value_bits", "gap8_bits",
    "gap8_full_bits", "gap8_tail_bits", "gap8_nonzero_samples",
    "legacy_left_blocks", "legacy_left_full_blocks", "legacy_left_tail_blocks",
    "legacy_left_nonzero_blocks", "legacy_left_zero_tag0_blocks",
    "legacy_left_zero_tag0_full_blocks", "legacy_left_zero_tag0_tail_blocks", "legacy_left_bits",
    "legacy_up_blocks", "legacy_up_full_blocks", "legacy_up_tail_blocks", "legacy_up_bits",
    "zero_run_tokens", "zero_run_blocks", "zero_run_bits",
    "coded_blocks_full", "coded_blocks_tail",
]


def new_plane(name, pw, ph):
    p = {k: 0 for k in PLANE_FIELDS}
    p.update(plane=name, width=pw, height=ph, samples=pw * ph)
    return p


def analyze_stream_detailed(stream, raw):
    w, h, f, hdr, raw_bytes = parse_header(stream)
    cw = (w + 1) // 2
    ch = (h + 1) // 2
    ys = w * h
    cs = cw * ch
    assert raw_bytes == len(raw)
    out = bytearray(raw_bytes)
    offs = (0, ys, ys + cs, ys + 2 * cs)
    pws = (w, cw, cw, w)
    phs = (h, ch, ch, h)
    payload = bytes(stream[hdr:len(stream) - 4])
    br = BitReader(payload)
    get = br.get
    planes = []
    blocks = []
    rows = []
    tokens = []
    for c, name in enumerate("YUVA"):
        pw = pws[c]
        ph = phs[c]
        base = offs[c]
        p = new_plane(name, pw, ph)
        start = br.pos
        prev = bytearray(pw)
        y = 0
        while y < ph:
            before = br.pos
            b0 = get(1)
            if b0:
                b1 = get(1)
                if b1 == 0:
                    if y == 0:
                        raise DecodeError("ERR_PREFIX REPEAT_RUN on first row")
                    n = read_gamma(br)
                    if n < 1 or n > ph - y:
                        raise DecodeError("ERR_RUN REPEAT_RUN count")
                    fill = bytes(prev) * n
                    out[base + y * pw:base + (y + n) * pw] = fill
                    p["repeat_runs"] += 1
                    p["repeat_rows"] += n
                    p["repeat_bits"] += br.pos - before
                    rows.append(dict(plane=name, y=y, n_rows=n, kind="repeat", bits=br.pos - before))
                    y += n
                    continue
                v = get(8)
                n = read_gamma(br)
                if n < 1 or n > ph - y:
                    raise DecodeError("ERR_RUN CONST_RUN count")
                fill = bytearray([v]) * pw
                out[base + y * pw:base + (y + n) * pw] = bytes(fill) * n
                prev = fill
                p["const_runs"] += 1
                p["const_rows"] += n
                p["const_bits"] += br.pos - before
                rows.append(dict(plane=name, y=y, n_rows=n, kind="const", bits=br.pos - before))
                y += n
                continue
            rows.append(dict(plane=name, y=y, n_rows=1, kind="coded", bits=1))
            p["row_coded"] += 1
            p["row_coded_prefix_bits"] += 1
            row = bytearray(pw)
            above = prev if y > 0 else None
            full = pw // 16
            bi = 0

            def legacy(kind, x, n, tag, before, inner_ctl):
                res = decode_gh_tracked(br, tag, row, above if kind == "up" else None, x, n)
                after = br.pos
                bits = after - before
                tail = int(n < 16)
                b = dict(plane=name, y=y, bi=bi, x=x, n=n, tail=tail, kind="legacy_" + kind,
                         tag=tag, width=(tag if tag < 8 else None), pred=("up" if kind == "up" else "left"),
                         bits=bits, control_bits=inner_ctl, payload_bits=bits - inner_ctl,
                         gamma_bits=0, value_bits=0, nz=sum(1 for d in res if d != 0),
                         residuals=res, gaps=[], token_index=None)
                blocks.append(b)
                if kind == "left":
                    p["legacy_left_blocks"] += 1
                    p["legacy_left_bits"] += bits
                    if tail:
                        p["legacy_left_tail_blocks"] += 1
                    else:
                        p["legacy_left_full_blocks"] += 1
                    if tag == 0:
                        p["legacy_left_zero_tag0_blocks"] += 1
                        if tail:
                            p["legacy_left_zero_tag0_tail_blocks"] += 1
                        else:
                            p["legacy_left_zero_tag0_full_blocks"] += 1
                    else:
                        p["legacy_left_nonzero_blocks"] += 1
                else:
                    p["legacy_up_blocks"] += 1
                    p["legacy_up_bits"] += bits
                    if tail:
                        p["legacy_up_tail_blocks"] += 1
                    else:
                        p["legacy_up_full_blocks"] += 1
                p["coded_blocks_tail" if tail else "coded_blocks_full"] += 1

            while bi < full:
                x = bi * 16
                before = br.pos
                tag = get(4)
                if tag != 15:
                    legacy("left", x, 16, tag, before, 4)
                    bi += 1
                    continue
                ext = get(1)
                if ext == 0:
                    count = get(8) + 1
                    if count > full - bi:
                        raise DecodeError("ERR_RUN RUN crosses row")
                    prevv = 0 if x == 0 else row[x - 1]
                    fill16 = bytes([prevv]) * 16
                    for r in range(count):
                        row[(bi + r) * 16:(bi + r + 1) * 16] = fill16
                    tok_bits = br.pos - before
                    ti = len(tokens)
                    tokens.append(dict(plane=name, y=y, bi=bi, count=count, bits=tok_bits, kind="zero_run"))
                    for r in range(count):
                        blocks.append(dict(plane=name, y=y, bi=bi + r, x=(bi + r) * 16, n=16, tail=0,
                                           kind="zero_run", tag=None, width=0, pred="left",
                                           bits=Fraction(tok_bits, count), control_bits=Fraction(tok_bits, count),
                                           payload_bits=0, gamma_bits=0, value_bits=0, nz=0,
                                           residuals=[0] * 16, gaps=[], token_index=ti))
                    p["zero_run_tokens"] += 1
                    p["zero_run_blocks"] += count
                    p["zero_run_bits"] += tok_bits
                    p["coded_blocks_full"] += count
                    bi += count
                    continue
                inner = get(4)
                if inner == 15:
                    pred = get(1)
                    if pred == 1 and y == 0:
                        raise DecodeError("ERR_PREFIX first-row UP gap8")
                    up = pred == 1
                    z = decode_gap8_tracked(br, row, above if up else None, x, 16)
                    bits = br.pos - before
                    blocks.append(dict(plane=name, y=y, bi=bi, x=x, n=16, tail=0, kind="gap8",
                                       tag=15, width=None, pred=("up" if up else "left"), bits=bits,
                                       control_bits=10, payload_bits=z["body"], gamma_bits=z["gamma_bits"],
                                       value_bits=z["value_bits"], nz=z["nz"], residuals=z["residuals"],
                                       gaps=z["gaps"], token_index=None))
                    p["gap8_blocks"] += 1
                    p["gap8_bits"] += bits
                    p["gap8_header_bits"] += 10
                    p["gap8_body_bits"] += z["body"]
                    p["gap8_gamma_bits"] += z["gamma_bits"]
                    p["gap8_value_bits"] += z["value_bits"]
                    p["gap8_nonzero_samples"] += z["nz"]
                    p["gap8_full_blocks"] += 1
                    p["gap8_full_bits"] += bits
                    if up:
                        p["gap8_up_blocks"] += 1
                    else:
                        p["gap8_left_blocks"] += 1
                    p["coded_blocks_full"] += 1
                    bi += 1
                    continue
                if y == 0:
                    raise DecodeError("ERR_PREFIX UP on first row")
                legacy("up", x, 16, inner, before, 9)
                bi += 1
            x = full * 16
            n = pw - x
            if n:
                before = br.pos
                tag = get(4)
                if tag == 15:
                    ext = get(1)
                    if ext == 0:
                        raise DecodeError("ERR_RUN RUN into short tail")
                    inner = get(4)
                    if inner == 15:
                        pred = get(1)
                        if pred == 1 and y == 0:
                            raise DecodeError("ERR_PREFIX first-row UP gap8 tail")
                        up = pred == 1
                        z = decode_gap8_tracked(br, row, above if up else None, x, n)
                        bits = br.pos - before
                        blocks.append(dict(plane=name, y=y, bi=bi, x=x, n=n, tail=1, kind="gap8",
                                           tag=15, width=None, pred=("up" if up else "left"), bits=bits,
                                           control_bits=10, payload_bits=z["body"], gamma_bits=z["gamma_bits"],
                                           value_bits=z["value_bits"], nz=z["nz"], residuals=z["residuals"],
                                           gaps=z["gaps"], token_index=None))
                        p["gap8_blocks"] += 1
                        p["gap8_bits"] += bits
                        p["gap8_header_bits"] += 10
                        p["gap8_body_bits"] += z["body"]
                        p["gap8_gamma_bits"] += z["gamma_bits"]
                        p["gap8_value_bits"] += z["value_bits"]
                        p["gap8_nonzero_samples"] += z["nz"]
                        p["gap8_tail_blocks"] += 1
                        p["gap8_tail_bits"] += bits
                        if up:
                            p["gap8_up_blocks"] += 1
                        else:
                            p["gap8_left_blocks"] += 1
                        p["coded_blocks_tail"] += 1
                    else:
                        if y == 0:
                            raise DecodeError("ERR_PREFIX UP on first row tail")
                        legacy("up", x, n, inner, before, 9)
                else:
                    legacy("left", x, n, tag, before, 4)
            out[base + y * pw:base + (y + 1) * pw] = row
            prev = row
            y += 1
        p["bits"] = br.pos - start
        planes.append(p)
    total_bits = br.pos
    payload_bytes = (total_bits + 7) // 8
    if hdr + payload_bytes + 4 != len(stream):
        raise DecodeError("ERR_LENGTH/TRAILING")
    pad_bits = payload_bytes * 8 - total_bits
    if pad_bits:
        last = stream[hdr + payload_bytes - 1]
        if (last >> (8 - pad_bits)) != 0:
            raise DecodeError("ERR_PADDING")
    stored = struct.unpack_from("<I", stream, len(stream) - 4)[0]
    if zlib.crc32(stream[:hdr + payload_bytes]) & 0xFFFFFFFF != stored:
        raise DecodeError("ERR_CRC")
    # exact accounting checks
    row_bits = sum(r["bits"] for r in rows)
    blk_bits = sum(b["bits"] for b in blocks)
    assert row_bits + blk_bits == total_bits, (row_bits, blk_bits, total_bits)
    for p in planes:
        assert p["bits"] == p["row_coded_prefix_bits"] + p["const_bits"] + p["repeat_bits"] + p["legacy_left_bits"] + p["legacy_up_bits"] + p["zero_run_bits"] + p["gap8_bits"]
    return dict(w=w, h=h, flags=f, header_bytes=hdr, total_bytes=len(stream), payload_bits=total_bits,
                payload_bytes=payload_bytes, pad_bits=pad_bits, tail_bytes=4, raw=bytes(out),
                planes=planes, blocks=blocks, rows=rows, tokens=tokens)