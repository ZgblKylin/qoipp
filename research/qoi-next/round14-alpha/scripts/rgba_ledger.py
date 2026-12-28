#!/usr/bin/env python3
"""Bit-accurate parser for actual QNC2 0x24 RGBA streams and upstream QOI streams.

Only actual stream fields are reported. Parsing does not re-encode or change state
except reading words; full decode roundtrip is separately done by qn14/qoi14.
"""
from fractions import Fraction
import struct, zlib

MAGIC = b"QNC2"
WTAB = (0, 2, 3, 4, 5, 6, 7, 8)
MASKS = tuple((1 << n) - 1 for n in range(41))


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
            raise ValueError("truncated bits")
        b = pos >> 3
        v = int.from_bytes(self.data[b:b + 6], "little") >> (pos & 7)
        self.pos = pos + n
        return v & MASKS[n]

    def skip(self, n):
        if self.pos + n > self.total:
            raise ValueError("truncated bits")
        self.pos += n


def _uleb(data, off):
    val = 0
    for i in range(3):
        b = data[off + i]
        val |= (b & 0x7F) << (7 * i)
        if not (b & 0x80):
            if i > 0 and b == 0:
                raise ValueError("overlong uleb")
            return val, i + 1
    raise ValueError("uleb limit")


def read_word(br):
    b = br.get(8)
    if b < 0x40:
        return "INDEX", 8
    if b < 0x80:
        return "DIFF", 8
    if b < 0xC0:
        br.get(8)
        return "LUMA", 16
    if b < 0xE0:
        br.get(9)
        return "REF17", 17
    if b < 0xF0:
        br.get(4)
        return "INDEX2", 12
    if b == 0xFE:
        br.get(24)
        return "RGB", 32
    if b == 0xFF:
        br.get(32)
        return "RGBA", 40
    raise ValueError("bad word tag 0x%02x" % b)


def parse_rgba24(stream):
    assert stream[:4] == MAGIC and stream[4] == 0x24
    w, uw = _uleb(stream, 5)
    h, uh = _uleb(stream, 5 + uw)
    hdr = 5 + uw + uh
    payload = stream[hdr:len(stream) - 4]
    br = BitReader(payload)
    groups = []
    ch = 4
    for y in range(h):
        left = w
        gi = 0
        while left > 0:
            start = br.pos
            kind_counts = {}
            widths = []
            if left < 8:
                mode = "TAIL"
                n = 1
                changed = br.get(1)
                control = 1
                data = 0
                if changed == 0:
                    wk, wb = read_word(br)
                    data = wb
                    kind_counts[wk] = kind_counts.get(wk, 0) + 1
                else:
                    mode = "TAIL_REPEAT"
            else:
                n = 8
                m = 0
                prefix = 0
                while m < 3:
                    b = br.get(1)
                    prefix += 1
                    if b == 0:
                        break
                    m += 1
                mode = ("GW", "RUN", "MASK", "COPY")[m]
                if mode == "GW":
                    control = prefix + 3 * ch
                    for j in range(ch):
                        widths.append(WTAB[br.get(3)])
                    payload_bits = 8 * sum(widths)
                    br.skip(payload_bits)
                    data = payload_bits
                elif mode == "RUN":
                    cnt = br.get(8)
                    control = prefix + 8
                    n = 8 * (cnt + 1)
                    data = 0
                elif mode == "MASK":
                    mask = br.get(8)
                    control = prefix + 8
                    data = 0
                    for k in range(8):
                        if (mask >> k) & 1:
                            wk, wb = read_word(br)
                            data += wb
                            kind_counts[wk] = kind_counts.get(wk, 0) + 1
                else:
                    control = prefix
                    data = 0
                    if y == 0 or w * 4 > 49152:
                        raise ValueError("COPY without up row")
            total = br.pos - start
            assert control + data == total, (mode, control, data, total)
            groups.append(dict(y=y, gi=gi, x=w - left, n=n, mode=mode,
                               bits=total, control=control, payload=data, widths=widths,
                               words=kind_counts, start=start))
            left -= n
            gi += (n // 8) if mode == "RUN" else 1
    payload_bits = br.pos
    payload_bytes = (payload_bits + 7) // 8
    assert hdr + payload_bytes + 4 == len(stream)
    pad = payload_bytes * 8 - payload_bits
    if pad:
        last = stream[hdr + payload_bytes - 1]
        assert (last >> (8 - pad)) == 0
    crc = struct.unpack_from("<I", stream, len(stream) - 4)[0]
    assert zlib.crc32(stream[:hdr + payload_bytes]) & 0xFFFFFFFF == crc
    assert sum(g["bits"] for g in groups) == payload_bits
    return dict(w=w, h=h, header_bytes=hdr, total_bytes=len(stream), payload_bits=payload_bits,
                payload_bytes=payload_bytes, pad_bits=pad, groups=groups)


def parse_qoi(stream):
    assert stream[:4] == b"qoif"
    w, h = struct.unpack_from(">II", stream, 4)
    assert stream[12] == 4 and stream[13] == 0
    payload = stream[14:-8]
    assert stream[-8:] == bytes([0, 0, 0, 0, 0, 0, 0, 1])
    ops = []
    pos = 0
    npix = 0
    while pos < len(payload):
        start = pos
        b = payload[pos]
        if b == 0xFE:
            kind, n, bits = "RGB", 1, 32
            pos += 4
        elif b == 0xFF:
            kind, n, bits = "RGBA", 1, 40
            pos += 5
        elif b >> 6 == 0:
            kind, n, bits = "INDEX", 1, 8
            pos += 1
        elif b >> 6 == 1:
            kind, n, bits = "DIFF", 1, 8
            pos += 1
        elif b >> 6 == 2:
            kind, n, bits = "LUMA", 1, 16
            pos += 2
        else:
            kind, n, bits = "RUN", (b & 63) + 1, 8
            pos += 1
        ops.append(dict(kind=kind, start_pixel=npix, n=n, bits=bits, bytes=pos - start))
        npix += n
    assert pos == len(payload) and npix == w * h, (pos, len(payload), npix, w * h)
    total_bits = sum(o["bits"] for o in ops)
    assert total_bits == len(payload) * 8
    return dict(w=w, h=h, header_bytes=14, eof_bytes=8, total_bytes=len(stream),
                payload_bits=total_bits, ops=ops)


def group_alloc_qoi(qoi):
    w = qoi["w"]
    bpr = w // 8
    ngroups = bpr * qoi["h"]
    prop = [Fraction(0)] * ngroups
    start = [Fraction(0)] * ngroups
    kinds_start = {}
    for o in qoi["ops"]:
        s, n = o["start_pixel"], o["n"]
        sb = (s // w) * bpr + (s % w) // 8
        start[sb] += o["bits"]
        kinds_start.setdefault(sb, {})
        kinds_start[sb][o["kind"]] = kinds_start[sb].get(o["kind"], 0) + 1
        for j in range(n):
            p = s + j
            g = (p // w) * bpr + (p % w) // 8
            prop[g] += Fraction(o["bits"], n)
    return prop, start, kinds_start