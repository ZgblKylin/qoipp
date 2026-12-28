#!/usr/bin/env python3
"""Parse actual QOY streams into per-2x2-block chunk costs.

Verifies chunk sums, block count and EOF; no codec values are modified.
RUN chunks are shared evenly (Fraction) over covered 2x2 blocks, which is the
natural per-block cost allocation for comparisons (division is exact/clearly marked).
"""
from fractions import Fraction
import struct

ALPHA_TAGS = {0xF8: ("A18", 2), 0xF9: ("A42", 2), 0xFA: ("A44", 3), 0xFB: ("A48", 5)}


def parse_qoy(stream):
    assert stream[:4] == b"qoyf", "bad qoy magic"
    w, h = struct.unpack_from(">II", stream, 4)
    channels = stream[12]
    colorspace = stream[13]
    n = len(stream)
    end = n - 8
    pos = 14
    assert stream[end:] == b"\xff" * 8, "qoy EOF padding missing"
    out = dict(width=w, height=h, channels=channels, colorspace=colorspace, header_bytes=14, eof_bytes=8,
               total_bytes=n, chunk_bytes=0, alpha_bytes=0, colour_bytes=0, run_bytes=0, run_blocks=0,
               alpha_chunks=0, colour_chunks=0, run_chunks=0, counts={},
               blocks=[], chunks=[])

    def add(name, sz, cat, blocks=0):
        out["counts"][name] = out["counts"].get(name, 0) + 1
        out[cat] += sz
        out["chunk_bytes"] += sz
        if blocks:
            out["run_blocks"] += blocks
        out["chunks"].append(dict(name=name, bytes=sz, category=cat, blocks=blocks, offset=pos))

    while pos < end:
        b = stream[pos]
        if b < 0x80:
            add("321", 2, "colour_bytes")
            pos += 2
            out["colour_chunks"] += 1
        elif b < 0xC0:
            add("433", 3, "colour_bytes")
            pos += 3
            out["colour_chunks"] += 1
        elif b < 0xE0:
            add("554", 4, "colour_bytes")
            pos += 4
            out["colour_chunks"] += 1
        elif b < 0xF0:
            add("666", 5, "colour_bytes")
            pos += 5
            out["colour_chunks"] += 1
        elif b < 0xF8:
            add("865", 6, "colour_bytes")
            pos += 6
            out["colour_chunks"] += 1
        elif b in ALPHA_TAGS:
            name, sz = ALPHA_TAGS[b]
            add(name, sz, "alpha_bytes")
            pos += sz
            out["alpha_chunks"] += 1
        elif b == 0xFC:
            add("RUN_1", 1, "run_bytes", 1)
            pos += 1
            out["run_chunks"] += 1
        elif b == 0xFD:
            b1 = stream[pos + 1]
            if b1 & 0x80:
                cnt = ((b1 & 0x7F) << 8 | stream[pos + 2]) + 130
                add("RUN_X15", 3, "run_bytes", cnt)
                pos += 3
            else:
                cnt = (b1 & 0x7F) + 2
                add("RUN_X7", 2, "run_bytes", cnt)
                pos += 2
            out["run_chunks"] += 1
        elif b == 0xFE:
            add("888", 7, "colour_bytes")
            pos += 7
            out["colour_chunks"] += 1
        else:
            raise AssertionError("unexpected QOY chunk tag 0x%02x at %d/%d" % (b, pos, n))
        if pos > end:
            raise AssertionError("QOY chunk overruns EOF marker")
    assert pos == end, "QOY stream did not end at EOF marker"
    assert out["chunk_bytes"] == n - 22, "QOY chunk sum"
    assert out["alpha_bytes"] + out["colour_bytes"] + out["run_bytes"] == out["chunk_bytes"]
    # per-2x2-block attribution
    cw = (w + 1) // 2
    ch = (h + 1) // 2
    total_blocks = cw * ch
    blocks = []
    cur = 0
    pending_alpha = 0
    pending_alpha_tags = []
    for ck in out["chunks"]:
        if ck["category"] == "alpha_bytes":
            assert cur < total_blocks, "alpha chunk after all blocks"
            pending_alpha += ck["bytes"]
            pending_alpha_tags.append(ck["name"])
        elif ck["category"] == "colour_bytes":
            assert cur < total_blocks and pending_alpha == 0 or cur < total_blocks
            blocks.append(dict(idx=cur, by=cur // cw, bx=cur % cw, alpha_bytes=Fraction(pending_alpha),
                               colour_bytes=Fraction(ck["bytes"]), total_bytes=Fraction(pending_alpha + ck["bytes"]),
                               alpha_tags=";".join(pending_alpha_tags), colour_tag=ck["name"], run=False,
                               run_blocks=0))
            cur += 1
            pending_alpha = 0
            pending_alpha_tags = []
        else:  # run
            cnt = ck["blocks"]
            assert cur + cnt <= total_blocks, "RUN overruns block count"
            share = Fraction(ck["bytes"], cnt)
            for j in range(cnt):
                blocks.append(dict(idx=cur, by=cur // cw, bx=cur % cw,
                                   alpha_bytes=Fraction(pending_alpha if j == 0 else 0),
                                   colour_bytes=share,
                                   total_bytes=Fraction(pending_alpha if j == 0 else 0) + share,
                                   alpha_tags=";".join(pending_alpha_tags) if j == 0 else "",
                                   colour_tag=ck["name"], run=True, run_blocks=cnt))
                cur += 1
            pending_alpha = 0
            pending_alpha_tags = []
    assert cur == total_blocks, ("QOY block coverage", cur, total_blocks)
    assert pending_alpha == 0
    assert sum(b["total_bytes"] for b in blocks) == out["chunk_bytes"]
    out["blocks"] = blocks
    return out
