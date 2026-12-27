#!/usr/bin/env python3
"""alpha-rgba12: independent, bit-exact Python models for upstream QOI RGBA32 and
QNC2 RGBA11 (b6/b8/b10/base) used only for read-only cost tracing.
No codec codewords/grammar are added or changed; the model mirrors FORMAT.md and
is checked byte-for-byte against the unmodified C++ tool outputs.
"""
from __future__ import annotations
from fractions import Fraction
import struct
import zlib

MAGIC = b"QNC2"
QOI_PADDING = bytes([0, 0, 0, 0, 0, 0, 0, 1])


def load_raw(path, w, h):
    with open(path, "rb") as f:
        raw = f.read()
    assert len(raw) == w * h * 4, (path, len(raw), w, h)
    pix = [int.from_bytes(raw[i:i + 4], "big") for i in range(0, len(raw), 4)]
    return raw, pix


def unpack(v):
    return ((v >> 24) & 255, (v >> 16) & 255, (v >> 8) & 255, v & 255)


def pack(r, g, b, a):
    return ((r & 255) << 24) | ((g & 255) << 16) | ((b & 255) << 8) | (a & 255)


def s8(u):
    u &= 255
    return u - 256 if u >= 128 else u


def qoi_slot(v):
    r, g, b, a = unpack(v)
    return (3 * r + 5 * g + 7 * b + 11 * a) & 63


def rgb_key(r, g, b):
    return (3 * int(r) + 5 * int(g) + 7 * int(b)) & 63


def bucket_b(v, b):
    return ((v * 2654435761) & 0xFFFFFFFF) >> (32 - b)


def zigzag8(d):
    return ((d * 2) if d >= 0 else ((-d) * 2 - 1)) & 255


def zigzag_width(m):
    if m == 0:
        return 0
    if m < 4:
        return 2
    if m < 8:
        return 3
    if m < 16:
        return 4
    if m < 32:
        return 5
    if m < 64:
        return 6
    if m < 128:
        return 7
    return 8


def uleb(v):
    out = bytearray()
    while True:
        b = v & 0x7F
        v >>= 7
        if v:
            b |= 0x80
        out.append(b)
        if not v:
            break
    return bytes(out)


# ---------------------------------------------------------------------------
# Upstream QOI RGBA32 (third_party/qoi.h encode loop, channels=4)
# ---------------------------------------------------------------------------
def qoi_encode_trace(pixels, w, h):
    """Return (stream_bytes, ops). Each op: kind/start_pixel/n_pixels/bits/bytes."""
    out = bytearray(b"qoif" + struct.pack(">II", w, h) + bytes([4, 0]))
    ops = []
    index = [0] * 64
    prev = 0x000000FF
    run = 0
    n = w * h

    def flush_run(end_i):
        nonlocal run, out
        if run <= 0:
            return
        b = 0xC0 | (run - 1)
        out.append(b)
        ops.append({"kind": "RUN", "start": end_i - run + 1, "n": run, "bits": 8, "bytes": [b]})
        run = 0

    for i, v in enumerate(pixels):
        r, g, bl, a = unpack(v)
        pr, pg, pb, pa = unpack(prev)
        if v == prev:
            run += 1
            if run == 62 or i == n - 1:
                flush_run(i)
        else:
            if run > 0:
                flush_run(i - 1)
            slot = qoi_slot(v)
            if index[slot] == v:
                b = slot
                out.append(b)
                ops.append({"kind": "INDEX", "start": i, "n": 1, "bits": 8, "bytes": [b]})
            else:
                index[slot] = v
                if a == pa:
                    vr = s8((r - pr) & 255)
                    vg = s8((g - pg) & 255)
                    vb = s8((bl - pb) & 255)
                    vg_r = s8((vr - vg) & 255)
                    vg_b = s8((vb - vg) & 255)
                    if -3 < vr < 2 and -3 < vg < 2 and -3 < vb < 2:
                        b = 0x40 | ((vr + 2) << 4) | ((vg + 2) << 2) | (vb + 2)
                        out.append(b)
                        ops.append({"kind": "DIFF", "start": i, "n": 1, "bits": 8, "bytes": [b]})
                    elif -9 < vg_r < 8 and -33 < vg < 32 and -9 < vg_b < 8:
                        b0 = 0x80 | (vg + 32)
                        b1 = ((vg_r + 8) << 4) | (vg_b + 8)
                        out += bytes([b0, b1])
                        ops.append({"kind": "LUMA", "start": i, "n": 1, "bits": 16, "bytes": [b0, b1]})
                    else:
                        b = bytes([0xFE, r, g, bl])
                        out += b
                        ops.append({"kind": "RGB", "start": i, "n": 1, "bits": 32, "bytes": list(b)})
                else:
                    b = bytes([0xFF, r, g, bl, a])
                    out += b
                    ops.append({"kind": "RGBA", "start": i, "n": 1, "bits": 40, "bytes": list(b)})
        prev = v
    out += QOI_PADDING
    return bytes(out), ops


def qoi_decode(stream, w, h):
    """Independent QOI RGBA32 decoder, for trace validation only."""
    assert stream[:4] == b"qoif"
    payload = stream[14:-8]
    index = [0] * 64
    r, g, b, a = 0, 0, 0, 255
    px = []
    i = 0
    while i < len(payload):
        c = payload[i]
        i += 1
        if c == 0xFE:
            r, g, b = payload[i], payload[i + 1], payload[i + 2]
            i += 3
            v = pack(r, g, b, a)
            index[qoi_slot(v)] = v
            px.append(v)
        elif c == 0xFF:
            r, g, b, a = payload[i], payload[i + 1], payload[i + 2], payload[i + 3]
            i += 4
            v = pack(r, g, b, a)
            index[qoi_slot(v)] = v
            px.append(v)
        else:
            tag = c >> 6
            if tag == 0:
                v = index[c & 63]
                r, g, b, a = unpack(v)
                px.append(v)
            elif tag == 1:
                r = (r + ((c >> 4) & 3) - 2) & 255
                g = (g + ((c >> 2) & 3) - 2) & 255
                b = (b + (c & 3) - 2) & 255
                v = pack(r, g, b, a)
                index[qoi_slot(v)] = v
                px.append(v)
            elif tag == 2:
                c1 = payload[i]
                i += 1
                dg = (c & 63) - 32
                r = (r + dg + ((c1 >> 4) & 15) - 8) & 255
                g = (g + dg) & 255
                b = (b + dg + (c1 & 15) - 8) & 255
                v = pack(r, g, b, a)
                index[qoi_slot(v)] = v
                px.append(v)
            else:
                n = (c & 63) + 1
                v = pack(r, g, b, a)
                index[qoi_slot(v)] = v
                px.extend([v] * n)
    assert len(px) == w * h, (len(px), w * h)
    return px


def qoi_cost_alloc(ops, w):
    """Per-8-pixel-block QOI costs. Both allocations sum to total QOI payload bits.
    start: full opcode bits charged to block containing op start pixel.
    prop : RUN bits split evenly over covered pixels (Fraction); non-RUN same as start.
    Also per-pixel word bits / RUN share for pixel-level joins.
    """
    nblocks = w // 8
    npx = 0
    for op in ops:
        npx += op["n"]
    n_pixels = npx
    nrows = n_pixels // w
    total_blocks = nblocks * nrows
    start = [0] * total_blocks
    prop = [Fraction(0)] * total_blocks
    pix_cost = [Fraction(0)] * n_pixels
    pix_kind = [None] * n_pixels
    pix_opidx = [None] * n_pixels
    for oi, op in enumerate(ops):
        s = op["start"]
        for j in range(op["n"]):
            p = s + j
            bi = (p // w) * nblocks + (p % w) // 8
            frac = Fraction(op["bits"], op["n"])
            prop[bi] += frac
            pix_cost[p] = frac
            pix_kind[p] = op["kind"]
            pix_opidx[p] = oi
        sb = (s // w) * nblocks + (s % w) // 8
        start[sb] += op["bits"]
    return start, prop, pix_cost, pix_kind, pix_opidx


# ---------------------------------------------------------------------------
# QNC2 RGBA11 encoder model (mirrors research/qoi-next/rgba11/qn_rgba11.hpp)
# ---------------------------------------------------------------------------
class BitWriter:
    def __init__(self):
        self.out = bytearray()
        self.acc = 0
        self.n = 0
        self.payload_bits = 0

    def put(self, v, n):
        if n <= 0:
            return
        mask = (1 << n) - 1
        self.acc |= (v & mask) << self.n
        self.n += n
        self.payload_bits += n
        while self.n >= 8:
            self.out.append(self.acc & 255)
            self.acc >>= 8
            self.n -= 8

    def finish(self):
        if self.n > 0:
            self.out.append(self.acc & 255)
            self.acc = 0
            self.n = 0


def pick_rgba11(v, prev, color, hint, t2, b, allow_ref17=True, color_seen=None, hint_seen=None, t2_seen=None):
    """Pure pre-pixel pick. Returns both QOI RGBA32 word (old world) and candidate pick."""
    r, g, bl, ad = unpack(v)
    pr, pg, pb, pa = unpack(prev)
    slot = qoi_slot(v)
    key = rgb_key(r, g, bl)
    out = {
        "slot": slot, "rgbkey": key,
        "hint_before": hint[key],
        "color_before": color[slot],
        "color_seen_before": bool(color_seen[slot]) if color_seen is not None else None,
        "hint_seen_before": bool(hint_seen[key]) if hint_seen is not None else None,
    }
    # Old QOI RGBA32 word (what third_party/qoi.h would emit for this changed pixel).
    if color[slot] == v:
        qoi_kind, qoi_bits = "INDEX", 8
    elif ad != pa:
        qoi_kind, qoi_bits = "RGBA", 40
    else:
        vr = s8((r - pr) & 255)
        vg = s8((g - pg) & 255)
        vb = s8((bl - pb) & 255)
        vg_r = s8((vr - vg) & 255)
        vg_b = s8((vb - vg) & 255)
        if -3 < vr < 2 and -3 < vg < 2 and -3 < vb < 2:
            qoi_kind, qoi_bits = "DIFF", 8
        elif -9 < vg_r < 8 and -33 < vg < 32 and -9 < vg_b < 8:
            qoi_kind, qoi_bits = "LUMA", 16
        else:
            qoi_kind, qoi_bits = "RGB", 32
    out["qoi_kind"], out["qoi_bits"] = qoi_kind, qoi_bits

    # RGBA11 old best (with REF17 hint candidate).
    if qoi_kind == "INDEX":
        old_kind, old_bits, obytes = "INDEX", 8, [slot]
    elif ad != pa:
        h = hint[key]
        want_rgb = (r << 16) | (g << 8) | bl
        if allow_ref17 and ((color[h] >> 8) & 0xFFFFFF) == want_rgb:
            old_kind, old_bits, obytes = "REF17", 17, None
            out["ref_slot"], out["ref_a"] = h, ad
        else:
            old_kind, old_bits, obytes = "RGBA", 40, [0xFF, r, g, bl, ad]
    else:
        vr = s8((r - pr) & 255)
        vg = s8((g - pg) & 255)
        vb = s8((bl - pb) & 255)
        vg_r = s8((vr - vg) & 255)
        vg_b = s8((vb - vg) & 255)
        if -3 < vr < 2 and -3 < vg < 2 and -3 < vb < 2:
            old_kind, old_bits = "DIFF", 8
            obytes = [0x40 | ((vr + 2) << 4) | ((vg + 2) << 2) | (vb + 2)]
        elif -9 < vg_r < 8 and -33 < vg < 32 and -9 < vg_b < 8:
            old_kind, old_bits = "LUMA", 16
            obytes = [0x80 | (vg + 32), ((vg_r + 8) << 4) | (vg_b + 8)]
        else:
            old_kind, old_bits = "RGB", 32
            obytes = [0xFE, r, g, bl]
    out["old_kind"], out["old_bits"] = old_kind, old_bits
    out["color_collision"] = bool(out["color_seen_before"] and out["color_before"] != v)
    # Recompute the hint RGB match exactly as the old-best REF17 test above.
    if qoi_kind != "INDEX" and ad != pa:
        _h = hint[key]
        _want = (r << 16) | (g << 8) | bl
        _match = ((color[_h] >> 8) & 0xFFFFFF) == _want
    else:
        _h = hint[key]
        _match = ((color[_h] >> 8) & 0xFFFFFF) == ((r << 16) | (g << 8) | bl)
    out["hint_rgb_match"] = bool(_match)
    out["hint_cold_match"] = bool(_match and not (hint_seen[key] if hint_seen is not None else False))
    kind, bits, idx = old_kind, old_bits, None
    t2_hit = False
    t2_val = None
    idx = None
    if b > 0:
        idx = bucket_b(v, b)
        t2_val = t2[idx]
        if t2_val == v:
            t2_hit = True
            if (4 + b) < old_bits:
                kind, bits = "INDEX2", 4 + b
    out["index2"] = idx
    out["t2_seen_before"] = bool(t2_seen[idx]) if (t2_seen is not None and idx is not None) else None
    out["t2_value_before"] = t2_val
    out["t2_hit"] = t2_hit
    out["t2_hit_eligible"] = bool(t2_hit and (4 + b) < old_bits)
    out["t2_hit_but_old8"] = bool(t2_hit and old_bits == 8)
    out["kind"], out["bits"] = kind, bits
    out["bytes"] = obytes if kind == old_kind and kind not in ("REF17", "INDEX2") else None
    return out


def rgba11_encode_trace(pixels, w, h, b, allow_ref17=True):
    """Independent model of qn_rgba11.hpp encode. b=0 -> 0x04 base, 6/8/10 -> new profiles.
    Returns stream bytes and complete trace. Every full 8-pixel group has a record."""
    flags = {0: 0x04, 6: 0x1C, 8: 0x24, 10: 0x2C}[b]
    header = MAGIC + bytes([flags]) + uleb(w) + uleb(h)
    bw = BitWriter()
    color = [0] * 64
    color_seen = [False] * 64
    hint = [0] * 64
    hint_seen = [False] * 64
    t2 = [0] * (1 << b if b > 0 else 1)
    t2_seen = [False] * (1 << b if b > 0 else 1)
    prev = 0x000000FF
    groups = []
    run_codes = []
    pending = []          # list of group indices in current pending RUN
    pending_start_pixel = None
    changed_pixels = 0
    nblocks_row = w // 8
    last = w * h - 1

    counts = {"INDEX": 0, "INDEX2": 0, "DIFF": 0, "LUMA": 0, "RGB": 0, "RGBA": 0, "REF17": 0}
    mode_bits = {"RUN": 0, "COPY_UP": 0, "GW8": 0, "MASK": 0, "TAIL": 0}
    padding_left = None

    def flush_run():
        nonlocal pending, pending_start_pixel
        if not pending:
            return
        n = len(pending)
        assert 1 <= n <= 256
        bw.put(1, 2)
        bw.put(n - 1, 8)
        rid = len(run_codes)
        rc = {"id": rid, "start_block": pending[0], "n_groups": n,
              "start_pixel": pending_start_pixel,
              "end_pixel": pending_start_pixel + n * 8 - 1,
              "bits": 10, "code": 0x1 | ((n - 1) << 2)}
        run_codes.append(rc)
        for gi in pending:
            groups[gi]["run_code_id"] = rid
            groups[gi]["bits"] = Fraction(10, n)
            groups[gi]["bits_start"] = 10 if gi == pending[0] else 0
        mode_bits["RUN"] += 10
        pending = []
        pending_start_pixel = None

    def write_pick(pk):
        kind = pk["kind"]
        if kind == "INDEX2":
            idx = pk["index2"]
            bw.put(0xE0 | (idx & 15), 8)
            bw.put(idx >> 4, b - 4)
        elif kind == "REF17":
            hs = pk["ref_slot"]
            bw.put(0xC0 | (hs & 31), 8)
            bw.put((hs >> 5) & 1, 1)
            bw.put(pk["ref_a"], 8)
        else:
            for byte in pk["bytes"]:
                bw.put(byte, 8)

    for y in range(h):
        left = [0, 0, 0, 0]
        for gx in range(nblocks_row):
            x0 = gx * 8
            p0 = y * w + x0
            bi = y * nblocks_row + gx
            zr = [0] * 8
            zg = [0] * 8
            zb = [0] * 8
            za = [0] * 8
            mask = 0
            pxbits = 0
            changes = 0
            pix_picks = [None] * 8
            pix_residual_bits = [0] * 8
            # scan 8 pixels: residuals use left over all pixels; picks/state only for v!=prev
            for k in range(8):
                pi = p0 + k
                v = pixels[pi]
                r, g, bl, a = unpack(v)
                vr = (r - g) & 255
                vg = g
                vb = (bl - g) & 255
                va = a
                zr[k] = zigzag8(s8((vr - left[0]) & 255))
                zg[k] = zigzag8(s8((vg - left[1]) & 255))
                zb[k] = zigzag8(s8((vb - left[2]) & 255))
                za[k] = zigzag8(s8((va - left[3]) & 255))
                left = [vr, vg, vb, va]
                if v == prev:
                    continue
                mask |= (1 << k)
                changes += 1
                pk = pick_rgba11(v, prev, color, hint, t2, b, allow_ref17, color_seen, hint_seen, t2_seen)
                pk["pixel_index"] = pi
                pk["k"] = k
                pk["emitted"] = False
                pix_picks[k] = pk
                pxbits += pk["bits"]
                color[pk["slot"]] = v
                prev = v
                hint[pk["rgbkey"]] = pk["slot"]
                color_seen[pk["slot"]] = True
                hint_seen[pk["rgbkey"]] = True
                if b > 0:
                    _bk = bucket_b(v, b)
                    t2[_bk] = v
                    t2_seen[_bk] = True
                changed_pixels += 1
            m_or = [0, 0, 0, 0]
            for k in range(8):
                m_or[0] |= zr[k]
                m_or[1] |= zg[k]
                m_or[2] |= zb[k]
                m_or[3] |= za[k]
            wr, wg, wb, wa = [zigzag_width(m) for m in m_or]
            widths = [wr, wg, wb, wa]
            res_per_px = wr + wg + wb + wa
            for k in range(8):
                pix_residual_bits[k] = res_per_px
            rec = {
                "block": bi, "y": y, "g": gx, "x0": x0, "x1": x0 + 7,
                "y_start": y, "y_end": y,
                "p0": p0, "p1": p0 + 7,
                "changes": changes, "mask": mask,
                "widths": widths, "residual_bits_per_pixel": res_per_px,
                "cost_gw": 13 + 8 * (wr + wg + wb + wa),
                "cost_mask": 11 + pxbits,
                "picks": [pk for pk in pix_picks if pk is not None],
                "internal_picks": [],
                "emitted_picks": [],
                "run_code_id": None, "bits": 0, "bits_start": 0,
                "prefix_bits": 0, "width_bits": 0, "residual_bits": 0,
                "mask_on_bits": 0, "mask_off_bits": 0, "word_bits": 0,
            }
            # C++ pushes groups only in changed or RUN branch (same index order, but stats.groups++ after)
            if changes == 0:
                if len(pending) == 256:
                    flush_run()
                if not pending:
                    pending_start_pixel = p0
                pending.append(bi)
                rec["mode"] = "RUN"
                rec["pix_role"] = ["RUN_REPEAT"] * 8
                groups.append(rec)
                continue
            flush_run()
            equal_up = (y > 0 and pixels[p0 - w:p0 - w + 8] == pixels[p0:p0 + 8])
            if equal_up:
                mode = "COPY_UP"
                bw.put(7, 3)
                rec["bits"] = 3
                rec["prefix_bits"] = 3
                rec["bits_start"] = 3
                mode_bits["COPY_UP"] += 3
            elif rec["cost_gw"] <= rec["cost_mask"]:
                mode = "GW8"
                bw.put(0, 1)
                for ww in widths:
                    bw.put(0 if ww == 0 else ww - 1, 3)
                for k in range(8):
                    if wr:
                        bw.put(zr[k], wr)
                    if wg:
                        bw.put(zg[k], wg)
                    if wb:
                        bw.put(zb[k], wb)
                    if wa:
                        bw.put(za[k], wa)
                rec["bits"] = rec["cost_gw"]
                rec["bits_start"] = rec["cost_gw"]
                rec["prefix_bits"] = 1
                rec["width_bits"] = 12
                rec["residual_bits"] = 8 * sum(widths)
                mode_bits["GW8"] += rec["cost_gw"]
            else:
                mode = "MASK"
                bw.put(3, 3)
                bw.put(mask, 8)
                for k in range(8):
                    if (mask >> k) & 1:
                        pk = pix_picks[k]
                        pk["emitted"] = True
                        write_pick(pk)
                        counts[pk["kind"]] += 1
                        rec["emitted_picks"].append(pk)
                rec["bits"] = rec["cost_mask"]
                rec["bits_start"] = rec["cost_mask"]
                rec["prefix_bits"] = 3
                rec["mask_on_bits"] = changes
                rec["mask_off_bits"] = 8 - changes
                rec["word_bits"] = sum(pk["bits"] for pk in rec["emitted_picks"])
                rec["internal_picks"] = []
                mode_bits["MASK"] += rec["cost_mask"]
            rec["mode"] = mode
            if mode != "MASK":
                rec["internal_picks"] = rec["picks"]
            rec["pix_role"] = []
            for k in range(8):
                if (mask >> k) & 1:
                    rec["pix_role"].append("CHANGED")
                elif mode in ("GW8", "COPY_UP"):
                    rec["pix_role"].append("REPEAT_IN_" + mode)
                else:
                    rec["pix_role"].append("REPEAT_MASK0")
            groups.append(rec)
        flush_run()
        # widths divisible by 8 in this study; any tail would be unsupported here.
        assert w % 8 == 0
    flush_run()
    bw.finish()
    payload_bytes = bytes(bw.out)
    assert bw.payload_bits == sum(g["bits"] for g in groups)
    crc = zlib.crc32(header + payload_bytes) & 0xFFFFFFFF
    stream = header + payload_bytes + struct.pack("<I", crc)
    mode_counts = {m: sum(1 for g in groups if g["mode"] == m) for m in ("RUN", "GW8", "MASK", "COPY_UP")}
    stats = {
        "header_bytes": len(header),
        "payload_bits": bw.payload_bits,
        "payload_bytes": len(payload_bytes),
        "pad_bits": len(payload_bytes) * 8 - bw.payload_bits,
        "total_bytes": len(stream),
        "groups": len(groups),
        "gw8_groups": mode_counts["GW8"], "run_groups": mode_counts["RUN"],
        "mask_groups": mode_counts["MASK"], "copy_up_groups": mode_counts["COPY_UP"],
        "flat_groups": mode_counts["RUN"], "run_codes": len(run_codes),
        "changed_pixels": changed_pixels, "raw_tail_pixels": 0,
        "qoi_index": counts["INDEX"], "qoi_index2": counts["INDEX2"], "qoi_diff": counts["DIFF"],
        "qoi_luma": counts["LUMA"], "qoi_rgb": counts["RGB"], "qoi_rgba": counts["RGBA"],
        "qoi_ref17": counts["REF17"],
        "gw8_bits": mode_bits["GW8"], "run_bits": mode_bits["RUN"],
        "mask_bits": mode_bits["MASK"], "copy_up_bits": mode_bits["COPY_UP"], "tail_bits": 0,
    }
    meta = {"header": header, "flags": flags, "b": b, "groups": groups, "run_codes": run_codes,
            "stats": stats, "mode_counts": mode_counts, "emitted_counts": counts,
            "payload_bits": bw.payload_bits, "payload_bytes": len(payload_bytes)}
    return stream, meta


if __name__ == "__main__":
    import sys
    print("rgba12_model: import and use from analyze script")
