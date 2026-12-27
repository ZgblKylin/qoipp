"""Negative / malformed input differential tests: frozen 873 vs 798.

Compares return codes, descriptor postconditions, and successful outputs for
header/flag/ULEB/CRC/padding/trailing/truncation/mutation/targeted illegal
syntax cases. Expected codes are asserted for explicitly targeted cases.
"""
import collections, json, os, random, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import verifylib as V
import crafted as C

FAILS = []
TOTAL = 0
CATS = collections.Counter()
CODES = collections.Counter()
SUCCESS = collections.Counter()
EXPECTED_MISS = []

def fail(label, detail):
    if len(FAILS) < 80: print("FAIL", label, str(detail)[:400], flush=True)
    FAILS.append((label, str(detail)[:500]))

def pair_hdr(o, n, label, stream, expected=None):
    global TOTAL
    TOTAL += 1; CATS["hdr"] += 1
    ho = o.hdr(stream); hn = n.hdr(stream)
    if ho[0] != hn[0]:
        fail(label, ("hdr code old/new", ho, hn))
    if ho[0] == 0 and ho[1] != hn[1]:
        fail(label, ("hdr fields old/new", ho, hn))
    if expected is not None and ho[0] != expected:
        EXPECTED_MISS.append((label, "hdr", expected, ho[0]))
        fail(label, ("hdr expected", expected, ho))
    return ho

def pair_dec(o, n, label, stream, expected=None, cat="mutation", outfmt=V.KEEP):
    global TOTAL
    TOTAL += 1; CATS[cat] += 1
    ro = o.dec(stream, outfmt); rn = n.dec(stream, outfmt)
    co, cn = ro[0], rn[0]
    CODES[(co, cn)] += 1
    if co != cn:
        fail(label, ("dec code old/new", co, V.ERR_NAMES[co] if 0 <= co < 17 else co, cn, V.ERR_NAMES[cn] if 0 <= cn < 17 else cn))
    if expected is not None and co != expected:
        EXPECTED_MISS.append((label, "dec", expected, co))
        fail(label, ("dec expected", expected, V.ERR_NAMES[co] if 0 <= co < 17 else co))
    if ro[1] != rn[1]:
        fail(label, ("desc old/new on error/success", ro[1], rn[1]))
    if ro[3] != rn[3]:
        fail(label, ("out nonnull old/new", ro[3], rn[3]))
    if co == 0:
        SUCCESS[cat] += 1
        if ro[2] != rn[2]:
            fail(label, ("raw old/new differ", None if ro[2] is None else len(ro[2]), None if rn[2] is None else len(rn[2])))
        if ro[2] is None:
            fail(label, "success without raw")
    return co

def crc(data):
    return V.crc32(data)

def wrap_raw(lf, w, h, payload):
    return V.qnc2_wrap(lf, w, h, payload)

def build_bases(o):
    bases = {}
    for fmt, pat in (("rgb", "gradient"), ("rgba", "alpha"), ("i420", "rowsmix"), ("yuva", "rowsmix")):
        for w, h in ((8, 1), (17, 3), (16, 2)):
            raw = V.gen(fmt, w, h, pat, w * 13 + h)
            ret, stream, _, _ = o.enc(fmt, V.FLAGS[fmt], w, h, raw)
            assert ret == 0
            bases[fmt + "_%dx%d" % (w, h)] = (fmt, w, h, bytes(raw), stream)
    return bases

def header_and_container(o, n):
    global TOTAL
    # Flags: all 256 byte values in an otherwise valid 1x1 header.
    allowed = {0x00: "rgb", 0x24: "rgba", 0x01: "i420", 0x15: "yuva"}
    for lf in range(256):
        s = b"QNC2" + bytes([lf]) + b"\x01\x01" + b"\x00\x00\x00\x00"
        exp = 0 if lf in allowed else V.ERR_FLAGS
        pair_hdr(o, n, "flags_h%02x" % lf, s, exp)
        pair_dec(o, n, "flags_d%02x" % lf, s, None if exp == 0 else exp, "flags")
    # Legacy magic and random/partial magic
    for magic in (b"QNC1", b"QNRG", b"QNRY", b"QNY8", b"QNY9", b"QNA9", b"QNXT"):
        for extra in (b"", b"\x00" * 28, b"\x00" * 4):
            s = magic + extra
            pair_hdr(o, n, "legacy_h_" + magic.decode(), s, V.ERR_LEGACY)
            pair_dec(o, n, "legacy_d_" + magic.decode(), s, V.ERR_LEGACY, "legacy")
    for s, label in ((b"", "empty"), (b"Q", "1"), (b"QN", "2"), (b"QNC", "3"), (b"QNC3", "badmagic4"),
                     (b"QNC20", "trunc5"), (b"QNC2" + b"\x00" * 100, "trunc_hdr_long"),
                     (b"QNC2\x00", "hdr_only"), (b"QNC2\x00\x01", "hdr_w_only")):
        if label in ("empty", "1", "2", "3", "hdr_only", "hdr_w_only"):
            exp = V.ERR_TRUNCATED
        elif label == "badmagic4": exp = V.ERR_MAGIC
        elif label == "trunc5": exp = V.ERR_FLAGS
        else: exp = None
        pair_hdr(o, n, "short_h_" + label, s, exp)
        pair_dec(o, n, "short_d_" + label, s, exp, "header")
    rng = random.Random(991)
    for i in range(200):
        ln = rng.choice([0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 12, 20, 40])
        s = bytes(rng.randrange(256) for _ in range(ln))
        if ln >= 4 and s[:4] == b"QNC2": s = b"XNC2" + s[4:]
        pair_hdr(o, n, "randmagic_h_%d" % i, s)
        if ln <= 12: pair_dec(o, n, "randmagic_d_%d" % i, s, cat="header")
    # ULEB encodings for width/height
    seqs = [b"", b"\x00", b"\x01", b"\x7f", b"\x80", b"\x80\x00", b"\x81\x00", b"\x81\x80\x00",
            b"\x81\x80\x01", b"\x80\x80\x01", b"\x80\x80\x80", b"\x80\x80\x80\x01",
            b"\xff\xff\x03", b"\x81\x80\x04", b"\xff\xff\x7f", b"\x82\x80\x04", b"\xfe\xff\x03",
            b"\xc0\x80\x01", b"\x80\x01", b"\x81\x01"]
    for i, wb in enumerate(seqs):
        for j, hb in enumerate(seqs):
            if (i * 23 + j) % 3 != 0 and not (i < 6 and j < 6): continue
            s = b"QNC2" + bytes([0x01]) + wb + hb + b"\x00\x00\x00\x00"
            nh = o.hdr(s)
            pair_hdr(o, n, "uleb_h_%d_%d" % (i, j), s, None)
            # decode only when header parses to avoid huge allocation; if header fails, decode must fail same path
            if nh[0] != 0:
                pair_dec(o, n, "uleb_d_%d_%d" % (i, j), s, nh[0], "uleb")
            elif nh[1]["width"] * nh[1]["height"] <= 4 * 1024 * 1024:
                pair_dec(o, n, "uleb_d_%d_%d" % (i, j), s, None, "uleb")
    # out_format checks on valid bases
    for fmt in ("rgb", "rgba", "i420", "yuva"):
        raw = V.gen(fmt, 9, 3, "gradient", 5)
        ret, stream, _, _ = o.enc(fmt, V.FLAGS[fmt], 9, 3, raw)
        assert ret == 0
        for of in (V.KEEP, 0, 1, 2, 3, 4, 5, 0xFFFFFFFE, 0x80000000):
            exp = 0 if of in (V.KEEP, V.FMT[fmt]) else V.ERR_ARG
            pair_dec(o, n, "outfmt_%s_%x" % (fmt, of), stream, exp, "outfmt", of)
    # API null-argument probes
    exp_args = [V.ERR_ARG] * 10 + [V.ERR_TRUNCATED, V.ERR_TRUNCATED]
    for k in range(12):
        ao = o.arg(k); an = n.arg(k)
        TOTAL += 1; CATS["arg"] += 1
        if ao[0] != an[0]:
            fail("arg_%d" % k, ("old/new", ao, an))
        if ao[0] != exp_args[k]:
            fail("arg_%d" % k, ("expected", exp_args[k], ao))
    # Encode desc validation matrix (safe: validation rejects before any pixel read)
    bad_desc = [
        ("w0", 0, 1, 0, 0, V.ERR_DIMENSIONS), ("h0", 1, 0, 0, 0, V.ERR_DIMENSIONS),
        ("w65537", 65537, 1, 0, 0, V.ERR_LIMIT), ("h65537", 1, 65537, 0, 0, V.ERR_LIMIT),
        ("wmax", 0xFFFFFFFF, 1, 0, 0, V.ERR_LIMIT), ("hmax", 1, 0xFFFFFFFF, 0, 0, V.ERR_LIMIT),
        ("fmt4", 1, 1, 4, 0, V.ERR_FLAGS), ("fmtmax", 1, 1, 0xFFFFFFFF, 0, V.ERR_FLAGS),
        ("flags2rgb", 1, 1, 0, 2, V.ERR_FLAGS), ("flags1rgb", 1, 1, 0, 1, V.ERR_FLAGS),
        ("flags0yuva", 1, 1, 3, 0, V.ERR_FLAGS), ("flags2yuva", 1, 1, 3, 2, V.ERR_FLAGS),
        ("flags0xffffffff", 1, 1, 2, 0xFFFFFFFF, V.ERR_FLAGS),
        ("rgba_huge_raw", 32768, 32768, 1, 0, V.ERR_LIMIT),
        ("rgb_huge_raw", 65536, 65536, 0, 0, V.ERR_LIMIT),
    ]
    for label, w, h, fmt, flags, exp in bad_desc:
        ro = o.enc(fmt, flags, w, h, b"")
        rn = n.enc(fmt, flags, w, h, b"")
        TOTAL += 1; CATS["enc_desc"] += 1
        if ro[0] != rn[0]: fail("encdesc_" + label, ("old/new", ro[0], rn[0]))
        if ro[0] != exp: fail("encdesc_" + label, ("expected", exp, ro[0]))
    # valid descs with tiny raw
    for label, fmt, flags, w, h in (("rgb0", "rgb", 0, 1, 1), ("rgba0", "rgba", 0, 1, 1), ("i4200", "i420", 0, 1, 1), ("yuva1", "yuva", 1, 1, 1)):
        raw = V.gen(fmt, w, h, "gradient", 3)
        ro = o.enc(fmt, flags, w, h, raw); rn = n.enc(fmt, flags, w, h, raw)
        TOTAL += 1; CATS["enc_desc"] += 1
        if ro[0] != 0 or rn[0] != 0 or ro[1] != rn[1]: fail("encvalid_" + label, (ro[0], rn[0]))

def crc_and_tail_mutations(o, n, bases):
    rng = random.Random(1234)
    for name, (fmt, w, h, raw, stream) in bases.items():
        hs = V.qnc2_head(stream)[3]
        L = len(stream)
        # CRC corruptions: each tail byte
        for i in range(4):
            for bit in (0, 1, 7):
                b = bytearray(stream); b[L - 4 + i] ^= 1 << bit
                pair_dec(o, n, "crc_%s_t%d_b%d" % (name, i, bit), bytes(b), V.ERR_CRC, "crc")
        b = bytearray(stream); b[-1] ^= 0x80; pair_dec(o, n, "crc_%s_helf" % name, bytes(b), V.ERR_CRC, "crc")
        b = bytearray(stream); b[-4:] = b"\x00\x00\x00\x00"; pair_dec(o, n, "crc_%s_zero" % name, bytes(b), V.ERR_CRC if crc(stream[:-4]) != 0 else None, "crc")
        # Prefix truncations (header, payload, crc)
        for cut in list(range(0, min(L, hs + 3))) + [max(0, hs + 4), max(0, hs + 4 + 1), max(0, L - 5), max(0, L - 4), max(0, L - 1), max(0, L - 1)]:
            if 0 <= cut < L:
                pair_hdr(o, n, "trunc_hdr_%s_%d" % (name, cut), stream[:cut])
                pair_dec(o, n, "trunc_%s_%d" % (name, cut), stream[:cut], cat="truncation")
        # Trailing: insert bytes before CRC and recompute CRC
        for extra in (b"\x00", b"\xFF", b"\x00\x00", b"\x12\x34\x56\x78", bytes(range(1, 9))):
            body = stream[:-4] + extra
            s2 = body + V.struct.pack("<I", crc(body))
            pair_dec(o, n, "trail_%s_%d" % (name, len(extra)), s2, V.ERR_TRAILING, "trailing")
        # append after complete stream (tail CRC now treated as payload bytes)
        for extra in (b"\x00", b"\xFF\xFF", b"\x00" * 4):
            s2 = stream + extra
            pair_dec(o, n, "trail_after_%s_%d" % (name, len(extra)), s2, None, "trailing")
        # payload truncation with recomputed CRC
        payload = stream[hs:-4]
        if len(payload) > 1:
            for keep in (len(payload) - 1, max(0, len(payload) // 2), 1, 0):
                body = stream[:hs] + payload[:keep]
                s2 = body + V.struct.pack("<I", crc(body))
                pair_dec(o, n, "payloadcut_%s_%d" % (name, keep), s2, None, "truncation")
        # header truncation & header-only plus CRC
        pair_dec(o, n, "headercrc_%s" % name, stream[:hs] + b"\x00\x00\x00\x00", None, "header")

def bitflip_and_random(o, n, bases):
    rng = random.Random(4321)
    # Exhaustive single-bit flips in body with recomputed CRC for small bases
    for name, (fmt, w, h, raw, stream) in bases.items():
        if len(stream) > 400: continue
        L = len(stream)
        for pos in range(0, L - 4):
            for bit in (0, 3, 7) if L > 120 else range(8):
                b = bytearray(stream); b[pos] ^= 1 << bit
                body = bytes(b[:-4]); s2 = body + V.struct.pack("<I", crc(body))
                if pos < V.qnc2_head(stream)[3]:
                    pair_hdr(o, n, "flip_hdr_%s_%d_%d" % (name, pos, bit), s2)
                pair_dec(o, n, "flip_%s_%d_%d" % (name, pos, bit), s2, cat="bitflip")
    # Random multi-byte mutations with CRC recompute
    for name, (fmt, w, h, raw, stream) in bases.items():
        for i in range(160):
            b = bytearray(stream); k = rng.randint(1, min(4, len(b)))
            for _ in range(k):
                pos = rng.randrange(len(b)); b[pos] ^= 1 << rng.randrange(8)
            body = bytes(b[:-4]); s2 = body + V.struct.pack("<I", crc(body))
            pair_dec(o, n, "randflip_%s_%d" % (name, i), s2, cat="bitflip")
        # Random payload garbage with valid header/CRC
        hs = V.qnc2_head(stream)[3]
        for i in range(350):
            ln = rng.choice([0, 1, 2, 3, 4, 5, 8, 12, 16, 24, 32, 48, 64])
            payload = bytes(rng.randrange(256) for _ in range(ln))
            s2 = V.qnc2_wrap(V.LF[fmt], w, h, payload)
            pair_dec(o, n, "randpayload_%s_%d" % (name, i), s2, cat="random_payload")
    # random mutations including CRC corruption (not fixed)
    for name, (fmt, w, h, raw, stream) in bases.items():
        for i in range(100):
            b = bytearray(stream)
            for _ in range(rng.randint(1, 5)):
                b[rng.randrange(len(b))] ^= 1 << rng.randrange(8)
            pair_dec(o, n, "randraw_%s_%d" % (name, i), bytes(b), cat="randraw")

def padding_trailing_precedence(o, n):
    # Build streams with known unused trailing bits for each format using crafted builders.
    streams = []
    for ch, lf, name in ((3, 0x00, "rgb"), (4, 0x24, "rgba")):
        b = C.RgbBuilder(8, 1, ch); b.begin_row()
        tags = [1, 2, 3] + ([4] if ch == 4 else [])
        res = []
        for t in tags:
            mx = (1 << C.WTAB[t]) - 1; res.append([(i * 17 + t * 5) & mx for i in range(8)])
        b.gw(tags, res); b.end_row()
        st, exp = b.finish()
        streams.append((name, lf, 8, 1, st, exp, b.bw.n))
    # I420 width8 height1
    b = C.YuvBuilder("i420", 8, 1); bw = b.bw
    bw.put(7, 4)
    for i in range(8): bw.put((i * 29 + 3) & 255, 8)
    for _ in range(2):
        bw.put(7, 4)
        for i in range(4): bw.put((i * 11 + 7) & 255, 8)
    payload = b.bw.bytes(); bits = b.bw.n
    st = V.qnc2_wrap(0x01, 8, 1, payload, bits)
    streams.append(("i420", 0x01, 8, 1, st, b"C", bits))
    # YUVA width16 height1 from random builder
    rng = random.Random(707)
    b = C.YuvBuilder("yuva", 16, 1); st, ex = b.stream_tokens(rng)
    streams.append(("yuva", 0x15, 16, 1, st, ex, b.bw.n))
    for name, lf, w, h, st, ex, bits in streams:
        hs = V.qnc2_head(st)[3]; payload_len = len(st) - hs - 4
        assert payload_len == (bits + 7) // 8, (name, payload_len, bits)
        pad = bits % 8
        if pad == 0:
            continue
        last = hs + payload_len - 1
        # set each padding bit alone and combined
        for mask in [1 << i for i in range(pad, 8)] + [((1 << 8) - 1) & ~((1 << pad) - 1)]:
            b2 = bytearray(st); b2[last] |= mask
            body = bytes(b2[:-4]); s2 = body + V.struct.pack("<I", crc(body))
            pair_dec(o, n, "padding_%s_mask%02x" % (name, mask), s2, V.ERR_PADDING, "padding")
            # precedence: padding outranks CRC
            b3 = bytearray(s2); b3[-1] ^= 0xFF
            pair_dec(o, n, "padding_crc_%s_mask%02x" % (name, mask), bytes(b3), V.ERR_PADDING, "padding")
        # valid zero padding still okay
        pair_dec(o, n, "padding_zero_%s" % name, st, 0, "padding")
        # Insert trailing byte -> trailing outranks CRC; trailing outranks padding?
        body = st[:-4] + b"\x00"; s2 = body + V.struct.pack("<I", crc(body))
        pair_dec(o, n, "trailing_prec_%s" % name, s2, V.ERR_TRAILING, "trailing")
        b3 = bytearray(s2); b3[-1] ^= 0xFF
        pair_dec(o, n, "trailing_crc_%s" % name, bytes(b3), V.ERR_TRAILING, "trailing")
        # set padding bits and also insert trailing byte: trailing check happens before padding
        b4 = bytearray(st); b4[last] |= (1 << pad)
        body = bytes(b4[:-4]) + b"\x00"; s3 = body + V.struct.pack("<I", crc(body))
        pair_dec(o, n, "trailing_padding_%s" % name, s3, V.ERR_TRAILING, "trailing")

def target_illegal(o, n):
    # RGB illegal INDEX (empty slot 0) in MASK
    bw = V.BitWriter(); bw.put(1, 1); bw.put(1, 1); bw.put(0, 1); bw.put(1, 8); bw.put(0, 8)
    s = V.qnc2_wrap(0x00, 8, 1, bw.bytes()); pair_dec(o, n, "rgb_empty_index0", s, V.ERR_GRAMMAR, "illegal")
    # RGB illegal 0xFF/0xC0/0xE0 byte classes in MASK
    for bval in (0xC0, 0xDF, 0xE0, 0xEF, 0xF0, 0xFD, 0xFF):
        bw = V.BitWriter(); bw.put(1, 1); bw.put(1, 1); bw.put(0, 1); bw.put(1, 8); bw.put(bval, 8); bw.put(0, 24)
        pair_dec(o, n, "rgb_illegal_b%02x" % bval, V.qnc2_wrap(0x00, 8, 1, bw.bytes()), V.ERR_GRAMMAR, "illegal")
    # RGBA illegal bytes 0xF0..0xFD in MASK and tail
    for bval in range(0xF0, 0xFE):
        bw = V.BitWriter(); bw.put(1, 1); bw.put(1, 1); bw.put(0, 1); bw.put(1, 8); bw.put(bval, 8); bw.put(0, 32)
        pair_dec(o, n, "rgba_illegal_b%02x" % bval, V.qnc2_wrap(0x24, 8, 1, bw.bytes()), V.ERR_GRAMMAR, "illegal")
        bw = V.BitWriter(); bw.put(0, 1); bw.put(bval, 8); bw.put(0, 32)
        pair_dec(o, n, "rgba_tail_illegal_b%02x" % bval, V.qnc2_wrap(0x24, 1, 1, bw.bytes()), V.ERR_GRAMMAR, "illegal")
    # RGBA invalid INDEX2
    for idx in (1, 2, 17, 255):
        bw = V.BitWriter(); bw.put(1, 1); bw.put(1, 1); bw.put(0, 1); bw.put(1, 8); bw.put(0xE0 | (idx & 15), 8); bw.put(idx >> 4, 4)
        pair_dec(o, n, "rgba_invalid_index2_%d" % idx, V.qnc2_wrap(0x24, 8, 1, bw.bytes()), V.ERR_GRAMMAR, "illegal")
    # RUN overflow: width in groups
    for w, cnt in ((8, 2), (16, 3), (17, 3), (24, 4), (16, 255)):
        bw = V.BitWriter(); bw.put(1, 1); bw.put(0, 1); bw.put(cnt - 1, 8)
        pair_dec(o, n, "rgb_run_overflow_w%d_c%d" % (w, cnt), V.qnc2_wrap(0x00, w, 1, bw.bytes()), V.ERR_RUN, "illegal")
        pair_dec(o, n, "rgba_run_overflow_w%d_c%d" % (w, cnt), V.qnc2_wrap(0x24, w, 1, bw.bytes()), V.ERR_RUN, "illegal")
    # RUN valid boundary: width17 count1 at x=8? first group count1 covers x0..7, then tail 1 pixel -> need tail bits RGB.
    bw = V.BitWriter(); bw.put(1, 1); bw.put(0, 1); bw.put(0, 8); bw.put(0, 24)
    pair_dec(o, n, "rgb_run_then_tail_ok", V.qnc2_wrap(0x00, 9, 1, bw.bytes()), 0, "illegal")
    # COPY at y=0
    for lf, name in ((0x00, "rgb"), (0x24, "rgba")):
        bw = V.BitWriter(); bw.put(1, 1); bw.put(1, 1); bw.put(1, 1)
        pair_dec(o, n, name + "_copy_y0", V.qnc2_wrap(lf, 8, 1, bw.bytes()), V.ERR_PREFIX, "illegal")
    # COPY at y>0 with row bytes > 49152: RGB w=16385, RGBA w=12289
    bw = V.BitWriter()
    for _ in range(8): bw.put(1, 1); bw.put(0, 1); bw.put(255, 8)  # row0 2048 groups zeros
    bw.put(0, 8); bw.put(0, 8); bw.put(0, 8)  # tail 1 RGB pixel
    bw.put(1, 1); bw.put(1, 1); bw.put(1, 1)  # row1 first group COPY
    pair_dec(o, n, "rgb_copy_hist_false_w16385", V.qnc2_wrap(0x00, 16385, 2, bw.bytes()), V.ERR_PREFIX, "illegal")
    bw = V.BitWriter()
    for _ in range(6): bw.put(1, 1); bw.put(0, 1); bw.put(255, 8)  # 1536 groups
    bw.put(1, 1)  # tail one RGBA pixel same
    bw.put(1, 1); bw.put(1, 1); bw.put(1, 1)  # row1 COPY
    pair_dec(o, n, "rgba_copy_hist_false_w12289", V.qnc2_wrap(0x24, 12289, 2, bw.bytes()), V.ERR_PREFIX, "illegal")
    # I420 gap8 tag rejected (flags7, gap8 disabled)
    bw = V.BitWriter(); bw.put(15, 4); bw.put(1, 1); bw.put(15, 4); bw.put(0, 1); bw.gamma(17)
    pair_dec(o, n, "i420_gap8_rejected", V.qnc2_wrap(0x01, 16, 1, bw.bytes()), V.ERR_GRAMMAR, "illegal")
    # I420 UP-based GH at first row -> PREFIX for every inner tag 0..14
    for bt in range(15):
        bw = V.BitWriter(); bw.put(15, 4); bw.put(1, 1); bw.put(bt, 4); bw.put(0, 16 * 8)
        pair_dec(o, n, "i420_up_tag%d_row0" % bt, V.qnc2_wrap(0x01, 16, 1, bw.bytes()), V.ERR_PREFIX, "illegal")
    # I420 gap8 at row1 with pred=UP allowed? not constructed; I420 gap8 never allowed even with up.
    bw = V.BitWriter(); bw.put(0, 4)  # row0 tag0 zeros
    bw.put(0, 1)  # COPY_ROW=0
    bw.put(15, 4); bw.put(1, 1); bw.put(15, 4); bw.put(1, 1); bw.gamma(17)
    pair_dec(o, n, "i420_gap8_rejected_row1_up", V.qnc2_wrap(0x01, 16, 2, bw.bytes()), V.ERR_GRAMMAR, "illegal")
    # I420 zero-run on tail -> RUN; count overflow -> RUN
    bw = V.BitWriter(); bw.put(15, 4); bw.put(0, 1); bw.put(0, 8)
    pair_dec(o, n, "i420_zrun_tail8", V.qnc2_wrap(0x01, 8, 1, bw.bytes()), V.ERR_RUN, "illegal")
    bw = V.BitWriter(); bw.put(15, 4); bw.put(0, 1); bw.put(1, 8)
    pair_dec(o, n, "i420_zrun_count_overflow", V.qnc2_wrap(0x01, 16, 1, bw.bytes()), V.ERR_RUN, "illegal")
    # I420 GH unary overflow -> BITS; tag14 noncanonical -> GRAMMAR; tag9 u>255 -> BITS
    bw = V.BitWriter(); bw.put(8, 4)
    for _ in range(256): bw.put(0, 1)
    pair_dec(o, n, "i420_gh_unary_overflow", V.qnc2_wrap(0x01, 16, 1, bw.bytes()), V.ERR_BITS, "illegal")
    bw = V.BitWriter(); bw.put(14, 4); bw.put(0, 4); bw.put(1, 8)
    pair_dec(o, n, "i420_tag14_noncanonical", V.qnc2_wrap(0x01, 16, 1, bw.bytes()), V.ERR_GRAMMAR, "illegal")
    bw = V.BitWriter(); bw.put(9, 4)
    for _ in range(128): bw.put(0, 1)
    bw.put(1, 1); bw.put(0, 1)
    pair_dec(o, n, "i420_tag9_u256", V.qnc2_wrap(0x01, 16, 1, bw.bytes()), V.ERR_BITS, "illegal")
    # YUVA row envelope: repeat at y=0 -> PREFIX
    bw = V.BitWriter(); bw.put(1, 1); bw.put(0, 1); bw.gamma(1)
    pair_dec(o, n, "yuva_repeat_y0", V.qnc2_wrap(0x15, 1, 1, bw.bytes()), V.ERR_PREFIX, "illegal")
    # YUVA const run too long -> RUN (height1, n=2)
    bw = V.BitWriter(); bw.put(1, 1); bw.put(1, 1); bw.put(9, 8); bw.gamma(2)
    pair_dec(o, n, "yuva_const_run_overflow", V.qnc2_wrap(0x15, 1, 1, bw.bytes()), V.ERR_RUN, "illegal")
    # YUVA gap8 pred=UP at row0 -> PREFIX
    bw = V.BitWriter(); bw.put(0, 1); bw.put(15, 4); bw.put(1, 1); bw.put(15, 4); bw.put(1, 1); bw.gamma(17)
    pair_dec(o, n, "yuva_gap8_up_row0", V.qnc2_wrap(0x15, 16, 1, bw.bytes()), V.ERR_PREFIX, "illegal")
    # YUVA gap8 u==0 after non-final gamma -> GRAMMAR
    bw = V.BitWriter(); bw.put(0, 1); bw.put(15, 4); bw.put(1, 1); bw.put(15, 4); bw.put(0, 1); bw.gamma(1); bw.put(0, 8)
    pair_dec(o, n, "yuva_gap8_zero_residual", V.qnc2_wrap(0x15, 16, 1, bw.bytes()), V.ERR_GRAMMAR, "illegal")
    # YUVA gap8 g-1 > remaining -> RUN (n=16, gamma 18 => z=17)
    bw = V.BitWriter(); bw.put(0, 1); bw.put(15, 4); bw.put(1, 1); bw.put(15, 4); bw.put(0, 1); bw.gamma(18)
    pair_dec(o, n, "yuva_gap8_run_overflow", V.qnc2_wrap(0x15, 16, 1, bw.bytes()), V.ERR_RUN, "illegal")
    # gamma unary > 16 -> RUN
    bw = V.BitWriter(); bw.put(0, 1); bw.put(15, 4); bw.put(1, 1); bw.put(15, 4); bw.put(0, 1)
    for _ in range(17): bw.put(0, 1)
    bw.put(1, 1)
    pair_dec(o, n, "yuva_gamma_unary_overflow", V.qnc2_wrap(0x15, 16, 1, bw.bytes()), V.ERR_RUN, "illegal")
    # YUVA repeat run exceeds rows left (coded row0 then repeat run n=2 with only row1 left) -> RUN
    bw = V.BitWriter()
    bw.put(0, 1); bw.put(7, 4); bw.put(0, 8)  # Y row0 width1 coded via tag7 -> 0
    bw.put(1, 1); bw.put(0, 1); bw.gamma(2)   # repeat 2 rows but only 1 left
    pair_dec(o, n, "yuva_repeat_run_overflow", V.qnc2_wrap(0x15, 1, 2, bw.bytes()), V.ERR_RUN, "illegal")
    # RGB/RGBA width>=8 RUN valid count full row
    bw = V.BitWriter(); bw.put(1, 1); bw.put(0, 1); bw.put(2, 8)
    pair_dec(o, n, "rgb_run_full_ok", V.qnc2_wrap(0x00, 24, 1, bw.bytes()), 0, "illegal")

def main():
    t0 = time.time()
    newexe = os.environ.get("QN_VERIFY_NEW", "cli798_new")
    tag = os.environ.get("QN_VERIFY_TAG", "")
    o = V.Client(os.path.join(V.BUILD, "cli798_old"))
    n = V.Client(os.path.join(V.BUILD, newexe))
    header_and_container(o, n)
    print("header/container:", TOTAL, "fails", len(FAILS), "t", round(time.time() - t0, 1), flush=True)
    bases = build_bases(o)
    crc_and_tail_mutations(o, n, bases)
    print("crc/tail:", TOTAL, "fails", len(FAILS), "t", round(time.time() - t0, 1), flush=True)
    bitflip_and_random(o, n, bases)
    print("bitflip/random:", TOTAL, "fails", len(FAILS), "t", round(time.time() - t0, 1), flush=True)
    padding_trailing_precedence(o, n)
    print("padding/trailing precedence:", TOTAL, "fails", len(FAILS), "t", round(time.time() - t0, 1), flush=True)
    target_illegal(o, n)
    print("target illegal:", TOTAL, "fails", len(FAILS), "t", round(time.time() - t0, 1), flush=True)
    mismatch = [(k[0], k[1]) for k in CODES if k[0] != k[1]]
    st = {
        "total_assertions": TOTAL, "by_category": dict(CATS), "failures": len(FAILS),
        "failure_detail": FAILS[:40], "old_new_code_mismatch_kinds": mismatch,
        "code_histogram": {"%s/%s" % (V.ERR_NAMES[k[0]] if 0 <= k[0] < 17 else str(k[0]), V.ERR_NAMES[k[1]] if 0 <= k[1] < 17 else str(k[1])): v for k, v in sorted(CODES.items())},
        "dec_success_by_category": dict(SUCCESS), "expected_misses": EXPECTED_MISS[:40], "elapsed_s": round(time.time() - t0, 2),
    }
    with open(os.path.join(V.RESULTS, "negative_diff%s.json" % tag), "w", encoding="utf-8") as f:
        json.dump(st, f, indent=2, ensure_ascii=False)
    print(json.dumps(st, indent=2)[:8000])
    return 0 if not FAILS else 1

if __name__ == "__main__":
    sys.exit(main())
