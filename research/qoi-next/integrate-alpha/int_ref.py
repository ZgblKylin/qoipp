#!/usr/bin/env python3
"""Independent pure-Python reference encoder + decoder for lean-alpha streams.

This file does NOT import or call any C/C++ codec code.  It re-derives the
header, scan-group geometry, block order (including alpha blocks), residual
packing and tier decision rules from the experimental spec described in
research/qoi-next/alpha/qn_alpha_decode.hpp and the prototype README:

  * layouts (manifest id): 0 RGB24, 1 I420, 2 NV12, 3 RGBA32, 4 YUVA420P, 5 NV12A
  * policies: 0 {2,4}, 1 {2,3,4}, 2 {2,4,5}, 3 {2,3,4,5}, 4 full
  * canonical v1 header: QNXC, version 1, layout (byte5: 0 RGB, 1 planar
    420, 2 semi-planar 420), model (byte6: 0/1), alpha (byte7: 0/1),
    W/H LE, flags = 0x80000000 | tier_mask (bits 0..4), reserved 0,
    total_tags LE, reserved 0
  * tags: RUN 0x00, DIFF2 0x01, DIFF4 0x02, RAW 0x03, DIFF3 0x06,
          DIFF5 0x07, DIFF6 0x08; 16-sample full blocks, raw short tails.

It verifies dumped C++ streams:
  - Python encoder output must be byte-for-byte equal to the dumped stream;
  - Python decoder output must be byte-for-byte equal to the dumped raw frame;
  - header fields, tag count and exact consumption are checked independently.

Usage:
  python3 alpha_ref.py --manifest DIR/ref_manifest.tsv --out results/ref_check.json
"""
import argparse
import json
import os
import sys
import time

# layout ids mirror qnalpha::Layout (and qnscan::ScanLayout)
RGB24, I420, NV12, RGBA32, YUVA420P, NV12A = 0, 1, 2, 3, 4, 5
LAYOUT_NAMES = {0: "rgb24", 1: "i420", 2: "nv12", 3: "rgba32", 4: "yuva420p", 5: "nv12a"}
POLICY_NAMES = {0: "2_4", 1: "2_3_4", 2: "2_4_5", 3: "2_3_4_5", 4: "full"}
POLICY_MASKS = {0: 0x05, 1: 0x07, 2: 0x0D, 3: 0x0F, 4: 0x1F}
MAGIC = b"QNXC"


class RefError(Exception):
    pass


def is_rgb(layout):
    return layout in (RGB24, RGBA32)


def is_alpha(layout):
    return layout in (RGBA32, YUVA420P, NV12A)


def is_nv12(layout):
    return layout in (NV12, NV12A)


def raw_size(layout, w, h):
    if layout == RGB24:
        return w * h * 3
    if layout == RGBA32:
        return w * h * 4
    cw, ch = (w + 1) // 2, (h + 1) // 2
    n = w * h + 2 * cw * ch
    if is_alpha(layout):
        n += w * h
    return n


def expected_full_tags(layout, w, h):
    if w == 0 or h == 0:
        return 0
    if layout == RGB24:
        return h * (w // 16) * 3
    if layout == RGBA32:
        return h * (w // 16) * 4
    alpha = is_alpha(layout)
    cw = (w + 1) // 2
    group_rows = (h + 1) // 2
    groups_x = (w + 31) // 32
    t = 0
    for gy in range(group_rows):
        y0 = gy * 2
        lower = y0 + 1 < h
        for gx in range(groups_x):
            x0 = gx * 32
            l0 = min(16, w - x0)
            x1 = x0 + 16
            l1 = min(16, w - x1) if x1 < w else 0
            cx = gx * 16
            lc = min(16, cw - cx) if cx < cw else 0
            t += (l0 == 16) + (l1 == 16)
            if lower:
                t += (l0 == 16) + (l1 == 16)
            if lc == 16:
                t += 2
            if alpha:
                t += (l0 == 16) + (l1 == 16)
                if lower:
                    t += (l0 == 16) + (l1 == 16)
    return t


# ---------------------------------------------------------------------------
# block decode
# ---------------------------------------------------------------------------
def _tier_unpack(vals):
    # vals: bytes payload; returns 16 signed residuals (LSB-first)
    return vals  # placeholder (never used; kept out of hot path)


def dec_block(data, p, left, mask, tags):
    if p >= len(data):
        raise RefError("missing tag at %d" % p)
    tag = data[p]
    p += 1
    tags += 1
    if tag == 0x00:
        return bytes([left]) * 16, left, p, tags
    if tag == 0x03:
        if p + 16 > len(data):
            raise RefError("truncated RAW at %d" % p)
        v = data[p:p + 16]
        return v, v[15], p + 16, tags
    if tag == 0x01:
        n = 4
        B = 2
    elif tag == 0x02:
        n = 8
        B = 4
    elif tag == 0x06:
        if not (mask & 0x02):
            raise RefError("DIFF3 disabled")
        n = 6
        B = 3
    elif tag == 0x07:
        if not (mask & 0x08):
            raise RefError("DIFF5 disabled")
        n = 10
        B = 5
    elif tag == 0x08:
        if not (mask & 0x10):
            raise RefError("DIFF6 disabled")
        n = 12
        B = 6
    else:
        raise RefError("illegal tag 0x%02x at %d" % (tag, p - 1))
    if p + n > len(data):
        raise RefError("truncated tag 0x%02x payload at %d" % (tag, p))
    w = int.from_bytes(data[p:p + n], "little")
    p += n
    signbit = 1 << (B - 1)
    full = 1 << B
    bmask = full - 1
    out = bytearray(16)
    acc = left
    for i in range(16):
        r = w & bmask
        w >>= B
        if r & signbit:
            r -= full
        acc = (acc + r) & 255
        out[i] = acc
    return bytes(out), acc, p, tags


def read_tail(data, p, n, left):
    if p + n > len(data):
        raise RefError("truncated tail at %d" % p)
    v = data[p:p + n]
    return v, v[-1], p + n


def decode_stream(data, layout, w, h, policy):
    """Independent decoder.  Returns raw bytes or raises RefError."""
    if len(data) < 32:
        raise RefError("stream shorter than header")
    if data[:4] != MAGIC:
        raise RefError("bad magic")
    if data[4] != 1:
        raise RefError("bad version")
    canon_layout = 0 if is_rgb(layout) else (2 if is_nv12(layout) else 1)
    model = 0 if is_rgb(layout) else 1
    alpha = 1 if is_alpha(layout) else 0
    if data[5] != canon_layout or data[6] != model or data[7] != alpha:
        raise RefError("header layout/model/alpha mismatch")
    if int.from_bytes(data[8:12], "little") != w or int.from_bytes(data[12:16], "little") != h:
        raise RefError("header dimensions mismatch")
    mask = POLICY_MASKS[policy]
    flags = int.from_bytes(data[16:20], "little")
    if flags != 0x80000000 | mask:
        raise RefError("canonical flags mismatch: 0x%08x" % flags)
    if data[20:24] != b"\x00\x00\x00\x00" or data[28:32] != b"\x00\x00\x00\x00":
        raise RefError("reserved header bytes nonzero")
    total_tags = int.from_bytes(data[24:28], "little")
    p = 32
    tags = 0
    n = len(data)
    if is_rgb(layout):
        ch = 4 if alpha else 3
        out = bytearray(w * h * ch)
        full = w // 16
        rem = w % 16
        for y in range(h):
            base = y * w * ch
            left = [0] * ch
            for gx in range(full):
                x0 = gx * 16
                chans = [None] * ch
                for c in range(ch):
                    vals, left[c], p, tags = dec_block(data, p, left[c], mask, tags)
                    chans[c] = vals
                for i in range(16):
                    o = base + (x0 + i) * ch
                    for c in range(ch):
                        out[o + c] = chans[c][i]
            if rem:
                x0 = full * 16
                chans = [None] * ch
                for c in range(ch):
                    vals, left[c], p = read_tail(data, p, rem, left[c])
                    chans[c] = vals
                for i in range(rem):
                    o = base + (x0 + i) * ch
                    for c in range(ch):
                        out[o + c] = chans[c][i]
    else:
        cw = (w + 1) // 2
        chh = (h + 1) // 2
        ys = w * h
        cs = cw * chh
        Y = bytearray(ys)
        U = bytearray(cs)
        V = bytearray(cs)
        A = bytearray(ys) if alpha else None
        groups_x = (w + 31) // 32
        group_rows = (h + 1) // 2
        for gy in range(group_rows):
            y0 = gy * 2
            lower = y0 + 1 < h
            lY0 = lY1 = lU = lV = lA0 = lA1 = 0
            for gx in range(groups_x):
                x0 = gx * 32
                l0 = min(16, w - x0)
                x1 = x0 + 16
                l1 = min(16, w - x1) if x1 < w else 0
                cx = gx * 16
                lc = min(16, cw - cx) if cx < cw else 0

                def do(dst, off, ln, left):
                    nonlocal p, tags
                    if ln == 16:
                        vals, left, p, tags = dec_block(data, p, left, mask, tags)
                        dst[off:off + 16] = vals
                    elif ln > 0:
                        vals, left, p = read_tail(data, p, ln, left)
                        dst[off:off + ln] = vals
                    return left

                lY0 = do(Y, y0 * w + x0, l0, lY0)
                if l1:
                    lY0 = do(Y, y0 * w + x1, l1, lY0)
                if lower:
                    lY1 = do(Y, (y0 + 1) * w + x0, l0, lY1)
                    if l1:
                        lY1 = do(Y, (y0 + 1) * w + x1, l1, lY1)
                if lc:
                    lU = do(U, gy * cw + cx, lc, lU)
                    lV = do(V, gy * cw + cx, lc, lV)
                if alpha:
                    lA0 = do(A, y0 * w + x0, l0, lA0)
                    if l1:
                        lA0 = do(A, y0 * w + x1, l1, lA0)
                    if lower:
                        lA1 = do(A, (y0 + 1) * w + x0, l0, lA1)
                        if l1:
                            lA1 = do(A, (y0 + 1) * w + x1, l1, lA1)
        out = bytearray(raw_size(layout, w, h))
        out[0:ys] = Y
        if is_nv12(layout):
            uv = bytearray(2 * cs)
            uv[0::2] = U
            uv[1::2] = V
            out[ys:ys + 2 * cs] = uv
        else:
            out[ys:ys + cs] = U
            out[ys + cs:ys + 2 * cs] = V
        if alpha:
            out[ys + 2 * cs:ys + 2 * cs + ys] = A
    if p != n:
        raise RefError("trailing bytes: consumed %d of %d" % (p, n))
    if tags != total_tags:
        raise RefError("tag count %d != total_tags %d" % (tags, total_tags))
    return bytes(out)


# ---------------------------------------------------------------------------
# independent encoder
# ---------------------------------------------------------------------------
def _pack(res, bits):
    acc = 0
    shift = 0
    mask = (1 << bits) - 1
    for r in res:
        acc |= (r & mask) << shift
        shift += bits
    return acc.to_bytes((bits * 16) // 8, "little")


def enc_block(vals, left, mask, out):
    """vals: bytes-like length 16; appends tag+payload to out; returns new left."""
    if vals.count(left) == 16:
        out.append(0x00)
        return left
    res = []
    prev = left
    for v in vals:
        d = (v - prev) & 255
        if d > 127:
            d -= 256
        res.append(d)
        prev = v
    lo = min(res)
    hi = max(res)
    if lo >= -2 and hi <= 1:
        out.append(0x01)
        out += _pack(res, 2)
    elif (mask & 0x02) and lo >= -4 and hi <= 3:
        out.append(0x06)
        out += _pack(res, 3)
    elif lo >= -8 and hi <= 7:
        out.append(0x02)
        out += _pack(res, 4)
    elif (mask & 0x08) and lo >= -16 and hi <= 15:
        out.append(0x07)
        out += _pack(res, 5)
    elif (mask & 0x10) and lo >= -32 and hi <= 31:
        out.append(0x08)
        out += _pack(res, 6)
    else:
        out.append(0x03)
        out += vals
    return vals[15]


def encode_stream(raw, layout, w, h, policy):
    """Independent encoder returning the full stream bytes."""
    mask = POLICY_MASKS[policy]
    if len(raw) != raw_size(layout, w, h):
        raise RefError("raw size mismatch")
    canon_layout = 0 if is_rgb(layout) else (2 if is_nv12(layout) else 1)
    model = 0 if is_rgb(layout) else 1
    alpha = 1 if is_alpha(layout) else 0
    hdr = bytearray(32)
    hdr[0:4] = MAGIC
    hdr[4] = 1
    hdr[5] = canon_layout
    hdr[6] = model
    hdr[7] = alpha
    hdr[8:12] = w.to_bytes(4, "little")
    hdr[12:16] = h.to_bytes(4, "little")
    hdr[16:20] = (0x80000000 | mask).to_bytes(4, "little")
    hdr[24:28] = expected_full_tags(layout, w, h).to_bytes(4, "little")
    out = bytearray(hdr)
    if is_rgb(layout):
        ch = 4 if alpha else 3
        full = w // 16
        rem = w % 16
        for y in range(h):
            base = y * w * ch
            left = [0] * ch
            for gx in range(full):
                x0 = gx * 16
                for c in range(ch):
                    vals = bytes(raw[base + (x0 + i) * ch + c] for i in range(16))
                    left[c] = enc_block(vals, left[c], mask, out)
                # note: encoder processes R,G,B,A per group; this loop does too.
            if rem:
                x0 = full * 16
                for c in range(ch):
                    vals = bytes(raw[base + (x0 + i) * ch + c] for i in range(rem))
                    out += vals
                    left[c] = vals[-1]
    else:
        cw = (w + 1) // 2
        chh = (h + 1) // 2
        ys = w * h
        cs = cw * chh
        Y = raw[0:ys]
        if is_nv12(layout):
            uv = raw[ys:ys + 2 * cs]
            U = bytes(uv[0::2])
            V = bytes(uv[1::2])
        else:
            U = raw[ys:ys + cs]
            V = raw[ys + cs:ys + 2 * cs]
        A = raw[ys + 2 * cs:ys + 2 * cs + ys] if alpha else None
        groups_x = (w + 31) // 32
        group_rows = (h + 1) // 2
        for gy in range(group_rows):
            y0 = gy * 2
            lower = y0 + 1 < h
            lY0 = lY1 = lU = lV = lA0 = lA1 = 0
            for gx in range(groups_x):
                x0 = gx * 32
                l0 = min(16, w - x0)
                x1 = x0 + 16
                l1 = min(16, w - x1) if x1 < w else 0
                cx = gx * 16
                lc = min(16, cw - cx) if cx < cw else 0

                def do(row, off, ln, left):
                    nonlocal out
                    vals = row[off:off + ln]
                    if ln == 16:
                        return enc_block(vals, left, mask, out)
                    out += vals
                    return vals[-1]

                lY0 = do(Y, y0 * w + x0, l0, lY0)
                if l1:
                    lY0 = do(Y, y0 * w + x1, l1, lY0)
                if lower:
                    lY1 = do(Y, (y0 + 1) * w + x0, l0, lY1)
                    if l1:
                        lY1 = do(Y, (y0 + 1) * w + x1, l1, lY1)
                if lc:
                    lU = do(U, gy * cw + cx, lc, lU)
                    lV = do(V, gy * cw + cx, lc, lV)
                if alpha:
                    lA0 = do(A, y0 * w + x0, l0, lA0)
                    if l1:
                        lA0 = do(A, y0 * w + x1, l1, lA0)
                    if lower:
                        lA1 = do(A, (y0 + 1) * w + x0, l0, lA1)
                        if l1:
                            lA1 = do(A, (y0 + 1) * w + x1, l1, lA1)
    return bytes(out)


def load_manifest(path):
    rows = []
    with open(path, "r", encoding="utf-8") as f:
        header = f.readline().rstrip("\n").split("\t")
        idx = {k: i for i, k in enumerate(header)}
        base = os.path.dirname(os.path.abspath(path))
        for line in f:
            line = line.rstrip("\n")
            if not line:
                continue
            flds = line.split("\t")
            rows.append({
                "name": flds[idx["name"]],
                "layout": int(flds[idx["layout"]]),
                "policy": int(flds[idx["policy"]]),
                "width": int(flds[idx["width"]]),
                "height": int(flds[idx["height"]]),
                "raw": os.path.join(base, flds[idx["raw"]]),
                "stream": os.path.join(base, flds[idx["stream"]]),
            })
    return rows


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--manifest", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--limit", type=int, default=0)
    ap.add_argument("--prefix", default="")
    ap.add_argument("--mode", choices=["both", "decode", "encode"], default="both")
    args = ap.parse_args()
    rows = load_manifest(args.manifest)
    if args.prefix:
        rows = [r for r in rows if r["name"].startswith(args.prefix)]
    if args.limit:
        rows = rows[:args.limit]
    t0 = time.time()
    stats = {"streams": 0, "encode_byte_equal": 0, "decode_raw_equal": 0, "failures": 0}
    messages = []
    per = []
    for i, r in enumerate(rows):
        layout, policy, w, h = r["layout"], r["policy"], r["width"], r["height"]
        tag = "%s/%s/%s" % (r["name"], LAYOUT_NAMES.get(layout, layout), POLICY_NAMES.get(policy, policy))
        rec = {"name": r["name"], "layout": layout, "policy": policy, "width": w, "height": h,
               "stream_bytes": 0, "encode_ok": False, "decode_ok": False}
        try:
            with open(r["stream"], "rb") as f:
                dumped = f.read()
            with open(r["raw"], "rb") as f:
                raw = f.read()
            rec["stream_bytes"] = len(dumped)
            stats["streams"] += 1
            if len(raw) != raw_size(layout, w, h):
                raise RefError("raw size %d != expected %d" % (len(raw), raw_size(layout, w, h)))
            if args.mode in ("both", "decode"):
                dec = decode_stream(dumped, layout, w, h, policy)
                if dec != raw:
                    k = next((j for j in range(min(len(dec), len(raw))) if dec[j] != raw[j]), min(len(dec), len(raw)))
                    raise RefError("decode output differs at byte %d" % k)
                rec["decode_ok"] = True
                stats["decode_raw_equal"] += 1
            if args.mode in ("both", "encode"):
                enc = encode_stream(raw, layout, w, h, policy)
                if enc != dumped:
                    k = next((j for j in range(min(len(enc), len(dumped))) if enc[j] != dumped[j]), min(len(enc), len(dumped)))
                    raise RefError("encoder output differs at byte %d (py=%d cpp=%d, first %s / %s)" % (
                        k, len(enc), len(dumped), enc[k:k + 8].hex(), dumped[k:k + 8].hex()))
                rec["encode_ok"] = True
                stats["encode_byte_equal"] += 1
        except RefError as e:
            stats["failures"] += 1
            if len(messages) < 100:
                messages.append(tag + ": " + str(e))
            rec["error"] = str(e)
        except Exception as e:  # noqa
            stats["failures"] += 1
            if len(messages) < 100:
                messages.append(tag + ": unexpected " + repr(e))
            rec["error"] = repr(e)
        per.append(rec)
        if (i + 1) % 10 == 0 or i + 1 == len(rows):
            print("[alpha_ref] %d/%d streams elapsed=%.1fs failures=%d" % (i + 1, len(rows), time.time() - t0, stats["failures"]), flush=True)
    out = {"schema": "qoi-next-alpha-python-ref-v1", "manifest": os.path.abspath(args.manifest),
           "mode": args.mode, "elapsed_s": round(time.time() - t0, 1), "stats": stats,
           "messages": messages, "streams": per}
    os.makedirs(os.path.dirname(os.path.abspath(args.out)), exist_ok=True)
    with open(args.out, "w", encoding="utf-8") as f:
        json.dump(out, f, ensure_ascii=False, indent=1)
    print("[alpha_ref] done streams=%d encode_byte_equal=%d decode_raw_equal=%d failures=%d elapsed=%.1fs" % (
        stats["streams"], stats["encode_byte_equal"], stats["decode_raw_equal"], stats["failures"], time.time() - t0))
    return 0 if stats["failures"] == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
