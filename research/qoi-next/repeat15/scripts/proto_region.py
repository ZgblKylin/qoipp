#!/usr/bin/env python3
"""Independent experimental prototype for single-plane 2D constant-block
rectangle runs (S2b) on top of the actual QNC2 0x15 token stream.

This is NOT formal QNC2 syntax and NOT a standard proposal. It defines an
experimental stream "QNRB": region tables + the original QNC2 0x15 row/block
bitstream with region-covered full-block tokens removed. A matching custom
decoder reads it back and checks the decoded raw equals the original raw.
The purpose is to prove the structural transform is lossless and to measure
the actual signaling cost of a table-based implementation.
"""
import csv, hashlib, json, struct, sys, zlib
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

MAGIC_EXP = b"QNRB"


def put_gamma(w, n):
    assert n >= 1
    k = n.bit_length() - 1
    if k:
        w.put(0, k)
    w.put(1, 1)
    for sh in range(k - 1, -1, -1):
        w.put((n >> sh) & 1, 1)


class BitWriter:
    __slots__ = ("buf", "acc", "n", "total")

    def __init__(self):
        self.buf = bytearray()
        self.acc = 0
        self.n = 0
        self.total = 0

    def put(self, val, nbits):
        if nbits == 0:
            return
        assert 0 <= val < (1 << nbits)
        self.acc |= val << self.n
        self.n += nbits
        self.total += nbits
        while self.n >= 8:
            self.buf.append(self.acc & 0xFF)
            self.acc >>= 8
            self.n -= 8

    def bytes(self):
        b = bytearray(self.buf)
        if self.n:
            b.append(self.acc & 0xFF)
        return bytes(b)


def read_bits(src, pos, n):
    out = 0
    got = 0
    while got < n:
        byte_i = (pos + got) >> 3
        off = (pos + got) & 7
        take = min(8 - off, n - got)
        v = (src[byte_i] >> off) & ((1 << take) - 1)
        out |= v << got
        got += take
    return out


def copy_range(w, src, start, length):
    pos = start
    rem = length
    while rem > 0:
        take = min(24, rem)
        w.put(read_bits(src, pos, take), take)
        pos += take
        rem -= take


def build_ranges(L):
    """Return exact payload-bit ranges for rows/blocks/tokens."""
    total_bits = L["payload_bits"]
    rows_by_plane = {p: [r for r in L["rows"] if r["plane"] == p] for p in "YUVA"}
    blocks_by_row = defaultdict(list)
    token_blocks = defaultdict(list)
    for b in L["blocks"]:
        blocks_by_row[(b["plane"], b["y"])].append(b)
        if b["kind"] == "zero_run":
            token_blocks[b["token_index"]].append((b["y"], b["bi"]))
    out = dict(rows={}, blocks={}, tokens={}, total_bits=total_bits)
    pos = 0
    for plane in "YUVA":
        for row in rows_by_plane[plane]:
            y = row["y"]
            if row["kind"] != "coded":
                start = pos
                pos += row["bits"]
                out["rows"][(plane, y)] = dict(start=start, end=pos, kind=row["kind"], n_rows=row["n_rows"])
                continue
            start = pos
            pos += 1  # CODED_ROW envelope bit 0
            blocks = sorted(blocks_by_row[(plane, y)], key=lambda b: b["bi"])
            row_bits = Fraction(0)
            for b in blocks:
                if b["kind"] == "zero_run":
                    ti = b["token_index"]
                    if ti not in out["tokens"]:
                        tb = token_blocks[ti]
                        tbits = 13
                        assert len(tb) == sum(1 for x in blocks if x.get("token_index") == ti)
                        ts = pos
                        pos += tbits
                        out["tokens"][ti] = dict(start=ts, end=pos, plane=plane, y=y,
                                                  bi=b["bi"], count=len(tb), blocks=tuple(tb))
                    rng = out["tokens"][ti]
                    out["blocks"][(plane, y, b["bi"])] = dict(start=rng["start"], end=rng["end"],
                                                              kind="zero_run", token=ti,
                                                              bits=float(b["bits"]))
                    row_bits += Fraction(b["bits"])
                else:
                    bs = pos
                    be = pos + int(b["bits"])
                    pos = be
                    out["blocks"][(plane, y, b["bi"])] = dict(start=bs, end=be, kind=b["kind"],
                                                              token=None, bits=float(b["bits"]))
                    row_bits += Fraction(int(b["bits"]))
            assert Fraction(pos - start - 1) == row_bits, (plane, y, pos, start, row_bits)
            out["rows"][(plane, y)] = dict(start=start, end=pos, kind="coded", n_rows=1)
    assert pos == total_bits, (pos, total_bits)
    return out


def build_regions(planes, ranges):
    """Collect used S2b groups and validate token alignment."""
    coverage = {}
    regions = []
    for plane in "YUVA":
        for g in planes[plane]["used_groups"]:
            reg = dict(plane=plane, y0=g["y0"], y1=g["y1"], h=g["h"], x0=g["x0"], w=g["w"],
                       v=g["v"], mode=g["mode"], extra=g["extra"])
            for y in range(g["y0"], g["y1"] + 1):
                for bi in range(g["x0"], g["x0"] + g["w"]):
                    key = (plane, y, bi)
                    if key in coverage:
                        raise SystemExit("overlapping regions at %r" % (key,))
                    br = ranges["blocks"].get(key)
                    if br is None:
                        raise SystemExit("region covers unknown block %r" % (key,))
                    if br["kind"] == "zero_run":
                        tok = ranges["tokens"][br["token"]]
                        for yy, bbi in tok["blocks"]:
                            if (plane, yy, bbi) not in coverage and not (
                                yy == y and g["x0"] <= bbi < g["x0"] + g["w"]
                            ):
                                raise SystemExit("partial zero-run token at %r" % (key,))
                    coverage[key] = reg
            regions.append(reg)
    # validate zero-run tokens are wholly covered or wholly uncovered
    for ti, tok in ranges["tokens"].items():
        cov = [((tok["plane"], yy, bbi) in coverage) for yy, bbi in tok["blocks"]]
        if any(cov) and not all(cov):
            raise SystemExit("zero-run token partially covered tid=%d" % ti)
    return regions, coverage


def plane_geometry(W, H):
    cw, ch = (W + 1) // 2, (H + 1) // 2
    return {
        "Y": (W, H, 0),
        "U": (cw, ch, W * H),
        "V": (cw, ch, W * H + cw * ch),
        "A": (W, H, W * H + 2 * cw * ch),
    }


def encode_proto(stream, raw, W, H, L, planes):
    ranges = build_ranges(L)
    regions, coverage = build_regions(planes, ranges)
    hdr = stream[:L["header_bytes"]]
    hdr = MAGIC_EXP + hdr[4:]
    payload = stream[L["header_bytes"]:len(stream) - 4]
    w = BitWriter()
    # region tables per plane
    for plane in "YUVA":
        regs = sorted([r for r in regions if r["plane"] == plane], key=lambda r: (r["y0"], r["x0"]))
        put_gamma(w, len(regs) + 1)
        prev_y = 0
        for r in regs:
            put_gamma(w, r["y0"] - prev_y + 1)
            put_gamma(w, r["x0"] + 1)
            put_gamma(w, r["w"])
            put_gamma(w, r["h"])
            w.put(r["mode"], 2)
            if r["mode"] == 3:
                w.put(r["v"], 8)
            prev_y = r["y0"]
    table_bits = w.total
    # copy plane rows, omitting region-covered tokens/blocks
    rows_by_plane = {p: [r for r in L["rows"] if r["plane"] == p] for p in "YUVA"}
    blocks_by_row = defaultdict(list)
    for b in L["blocks"]:
        blocks_by_row[(b["plane"], b["y"])].append(b)
    copied = 0
    for plane in "YUVA":
        for row in rows_by_plane[plane]:
            y = row["y"]
            rng = ranges["rows"][(plane, y)]
            if row["kind"] != "coded":
                before = w.total
                copy_range(w, payload, rng["start"], rng["end"] - rng["start"])
                copied += w.total - before
                continue
            # envelope bit is copied verbatim (0)
            before = w.total
            copy_range(w, payload, rng["start"], 1)
            copied += w.total - before
            blocks = sorted(blocks_by_row[(plane, y)], key=lambda b: b["bi"])
            for b in blocks:
                bi = b["bi"]
                br = ranges["blocks"][(plane, y, bi)]
                if br["kind"] == "zero_run":
                    ti = br["token"]
                    tok = ranges["tokens"][ti]
                    cov = [(plane, yy, bbi) in coverage for yy, bbi in tok["blocks"]]
                    if any(cov):
                        assert all(cov), "partial token"
                        continue  # skip whole token
                    # copy token bits once at its first block
                    if bi == tok["bi"]:
                        before = w.total
                        copy_range(w, payload, tok["start"], tok["end"] - tok["start"])
                        copied += w.total - before
                    continue
                if (plane, y, bi) in coverage:
                    continue
                before = w.total
                copy_range(w, payload, br["start"], br["end"] - br["start"])
                copied += w.total - before
    payload_bits = w.total
    assert payload_bits == table_bits + copied
    out_payload = w.bytes()
    p_bytes, r_bytes, w_bytes = struct.pack("<II", 0, 0)[:0], b"", 0
    # pad check: w.n == 0 or high bits zero by construction
    body = hdr + out_payload
    crc = zlib.crc32(body) & 0xFFFFFFFF
    out = body + struct.pack("<I", crc)
    stats = dict(table_bits=table_bits, payload_bits=payload_bits, copied_bits=copied,
                 regions=len(regions), old_bits=L["payload_bits"], old_bytes=len(stream),
                 new_bytes=len(out), header_bytes=len(hdr))
    return out, stats, regions


def decode_proto(stream, regions_expected=None):
    """Decode experimental QNRB stream; returns raw bytes."""
    assert stream[:4] == MAGIC_EXP
    n = len(stream)
    # header parse (same header layout as QNC2 with different magic)
    flags = stream[4]
    assert flags == 0x15
    w_val, uw = A._read_uleb(stream, 5)
    h_val, uh = A._read_uleb(stream, 5 + uw)
    hdr_len = 5 + uw + uh
    payload_len = n - hdr_len - 4
    payload = stream[hdr_len:n - 4]
    stored = struct.unpack_from("<I", stream, n - 4)[0]
    assert (zlib.crc32(stream[:n - 4]) & 0xFFFFFFFF) == stored
    br = A.BitReader(payload)
    geoms = plane_geometry(w_val, h_val)
    region_map = {}
    tables = {}
    for plane in "YUVA":
        cnt = A.read_gamma(br) - 1
        regs = []
        prev_y = 0
        for _ in range(cnt):
            dy = A.read_gamma(br) - 1
            y0 = prev_y + dy
            x0 = A.read_gamma(br) - 1
            ww = A.read_gamma(br)
            hh = A.read_gamma(br)
            mode = br.get(2)
            v = br.get(8) if mode == 3 else None
            reg = dict(plane=plane, y0=y0, x0=x0, w=ww, h=hh, mode=mode, v=v, val=None)
            regs.append(reg)
            prev_y = y0
        tables[plane] = regs
        cov = {}
        for reg in regs:
            for y in range(reg["y0"], reg["y0"] + reg["h"]):
                for bi in range(reg["x0"], reg["x0"] + reg["w"]):
                    key = (y, bi)
                    assert key not in cov, ("overlap decode", plane, key)
                    cov[key] = reg
        region_map[plane] = cov
    raw = bytearray()
    for plane in "YUVA":
        pw, ph, base = geoms[plane]
        out = bytearray(pw * ph)
        cov = region_map[plane]
        prev = bytearray(pw)
        y = 0
        while y < ph:
            # no region may cover a row decoded as a row run
            if any((y, bi) in cov for bi in range((pw + 15) // 16)):
                # covered rows must be coded; this is checked after reading envelope
                pass
            b0 = br.get(1)
            if b0:
                b1 = br.get(1)
                if b1 == 0:
                    assert y > 0
                    nn = A.read_gamma(br)
                    assert 1 <= nn <= ph - y
                    for yy in range(y, y + nn):
                        assert not any((yy, bi) in cov for bi in range((pw // 16))), "region in repeat run"
                        out[yy * pw:(yy + 1) * pw] = prev
                    y += nn
                    continue
                v = br.get(8)
                nn = A.read_gamma(br)
                assert 1 <= nn <= ph - y
                fill = bytes([v]) * pw
                for yy in range(y, y + nn):
                    assert not any((yy, bi) in cov for bi in range((pw // 16))), "region in const run"
                    out[yy * pw:(yy + 1) * pw] = fill
                prev = bytearray(fill)
                y += nn
                continue
            # coded row
            row = bytearray(pw)
            above = prev if y > 0 else None
            full = pw // 16
            bi = 0
            while bi < full:
                x = bi * 16
                reg = cov.get((y, bi))
                if reg is not None:
                    if reg["val"] is None:
                        if reg["mode"] == 0:
                            val = 0
                        elif reg["mode"] == 1:
                            val = row[x - 1] if x > 0 else (above[pw - 1] if above is not None else 0)
                        elif reg["mode"] == 2:
                            assert above is not None
                            val = above[x]
                        else:
                            val = reg["v"]
                        reg["val"] = val
                    row[x:x + 16] = bytes([reg["val"]]) * 16
                    bi += 1
                    continue
                tag = br.get(4)
                if tag != 15:
                    A.decode_gh_tracked(br, tag, row, None, x, 16)
                    bi += 1
                    continue
                ext = br.get(1)
                if ext == 0:
                    count = br.get(8) + 1
                    for r in range(count):
                        assert (y, bi + r) not in cov, "zero-run overlaps region"
                    assert count <= full - bi
                    pv = 0 if x == 0 else row[x - 1]
                    fill = bytes([pv]) * 16
                    for r in range(count):
                        row[(bi + r) * 16:(bi + r + 1) * 16] = fill
                    bi += count
                    continue
                inner = br.get(4)
                if inner == 15:
                    pred = br.get(1)
                    up = pred == 1
                    assert not (up and y == 0)
                    A.decode_gap8_tracked(br, row, above if up else None, x, 16)
                    bi += 1
                    continue
                assert y > 0
                A.decode_gh_tracked(br, inner, row, above, x, 16)
                bi += 1
            tail = pw - full * 16
            if tail:
                x = full * 16
                tag = br.get(4)
                if tag == 15:
                    ext = br.get(1)
                    assert ext == 1
                    inner = br.get(4)
                    if inner == 15:
                        pred = br.get(1)
                        up = pred == 1
                        assert not (up and y == 0)
                        A.decode_gap8_tracked(br, row, above if up else None, x, tail)
                    else:
                        assert y > 0
                        A.decode_gh_tracked(br, inner, row, above, x, tail)
                else:
                    A.decode_gh_tracked(br, tag, row, None, x, tail)
            out[y * pw:(y + 1) * pw] = row
            prev = row
            y += 1
        raw += out
    consumed = br.pos
    payload_bits = len(payload) * 8
    assert 0 <= payload_bits - consumed < 8, (consumed, payload_bits)
    for pos in range(consumed, payload_bits):
        assert br.get(1) == 0, "padding nonzero"
    return bytes(raw), tables


def main():
    items = list(csv.DictReader((ROOT / "bin/qoi-next-research/build-alpha14/items.tsv").open(), delimiter="	"))
    rows_out = []
    proto_dir = BUILD / "proto"
    proto_dir.mkdir(parents=True, exist_ok=True)
    for it in items:
        ident = it["id"]
        w, h = int(it["width"]), int(it["height"])
        raw = (ROOT / it["yuva_raw"]).read_bytes()
        stream_path = BUILD / "streams" / (ident + ".yuva.qnc")
        stream = stream_path.read_bytes()
        L = A.analyze_stream_detailed(stream, raw)
        cw, ch = (w + 1) // 2, (h + 1) // 2
        offs = {"Y": 0, "U": w * h, "V": w * h + cw * ch, "A": w * h + 2 * cw * ch}
        pws = {"Y": w, "U": cw, "V": cw, "A": w}
        phs = {"Y": h, "U": ch, "V": ch, "A": h}
        planes = {}
        for name in "YUVA":
            planes[name] = AR.analyze_plane(name, offs[name], pws[name], phs[name], raw, L)
        out, stats, regions = encode_proto(stream, raw, w, h, L, planes)
        dec, tables = decode_proto(out)
        ok = (dec == raw)
        if ident == "r13n00":
            (proto_dir / "r13n00.qnr").write_bytes(out)
        rec = dict(id=ident, width=w, height=h, old_bytes=len(stream), new_bytes=len(out),
                   saved_bytes=len(stream) - len(out),
                   old_bits=L["payload_bits"], new_payload_bits=stats["payload_bits"],
                   table_bits=stats["table_bits"], copied_bits=stats["copied_bits"],
                   regions=stats["regions"], roundtrip_ok=int(ok))
        rows_out.append(rec)
        print(ident, rec)
        assert ok, ident
    with open(RES / "proto_roundtrip.csv", "w", newline="") as f:
        wr = csv.DictWriter(f, fieldnames=list(rows_out[0].keys()))
        wr.writeheader()
        wr.writerows(rows_out)


if __name__ == "__main__":
    main()
