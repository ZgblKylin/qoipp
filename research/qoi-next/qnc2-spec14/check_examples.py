#!/usr/bin/env python3
"""Independent QNC2 eight-profile decoder + bit-exact examples for QNC2-spec.md.
Standard library only. This is not the reference codec: the decoder is written
from the normative rules in the spec. Canonical example streams are also
cross-checked against the c99ref14 C99 reference by crosscheck_ref.py."""
import json, os, sys, zlib

WT = [0, 2, 3, 4, 5, 6, 7, 8]
OLD_MAGICS = {b'QNC1', b'QNRG', b'QNRY', b'QNY8', b'QNY9', b'QNA9', b'QNXT'}
FLAGS = {
    0x00: ('RGB', 3, False, 1, 1), 0x24: ('RGBA', 4, False, 1, 1),
    0x01: ('I420', 3, False, 2, 2), 0x15: ('YUVA', 4, True, 2, 2),
    0x41: ('I422', 3, False, 2, 1), 0x55: ('YUVA', 4, True, 2, 1),
    0x81: ('I444', 3, False, 1, 1), 0x95: ('YUVA', 4, True, 1, 1),
}

class Err(Exception):
    def __init__(self, code): self.code = code

class BR:
    def __init__(self, data): self.d, self.bits, self.pos = data, len(data) * 8, 0
    def get(self, n):
        if n == 0: return 0
        if self.pos + n > self.bits: raise Err('ERR_TRUNCATED')
        v = 0
        for i in range(n):
            j = self.pos + i
            v |= ((self.d[j >> 3] >> (j & 7)) & 1) << i
        self.pos += n
        return v

class BW:
    def __init__(self): self.bits = []
    def put(self, v, n):
        for i in range(n): self.bits.append((v >> i) & 1)
    def gamma(self, n):
        k = n.bit_length() - 1
        self.put(0, k)
        for i in range(k, -1, -1): self.put((n >> i) & 1, 1)
    def bytes_padded(self):
        out = bytearray((len(self.bits) + 7) // 8)
        for i, b in enumerate(self.bits): out[i >> 3] |= b << (i & 7)
        return bytes(out)

def crc32(b): return zlib.crc32(b) & 0xFFFFFFFF
def uleb(v):
    out = bytearray()
    while True:
        b = v & 127; v >>= 7
        if v: out.append(b | 128)
        else: out.append(b); return bytes(out)
def unzz(u): return (u >> 1) ^ -(u & 1)
def wval(m):
    return 0 if m == 0 else 2 if m < 4 else 3 if m < 8 else 4 if m < 16 else 5 if m < 32 else 6 if m < 64 else 7 if m < 128 else 8
def bucket(v): return ((v * 2654435761) & 0xFFFFFFFF) >> 24

def build(flags, w, h, bw, extra_bits=None):
    payload = bw.bytes_padded()
    head = b'QNC2' + bytes([flags]) + uleb(w) + uleb(h)
    body = head + payload
    return body + crc32(body).to_bytes(4, 'little'), head, payload

def parse_header(stream):
    n = len(stream)
    if n < 4: raise Err('ERR_TRUNCATED')
    if stream[:4] != b'QNC2':
        raise Err('ERR_LEGACY' if stream[:4] in OLD_MAGICS else 'ERR_MAGIC')
    if n < 5: raise Err('ERR_TRUNCATED')
    flags = stream[4]
    if flags not in FLAGS: raise Err('ERR_FLAGS')
    pos = 5; vals = []
    for _ in range(2):
        v = 0; ok = False
        for i in range(3):
            if pos >= n: raise Err('ERR_TRUNCATED')
            b = stream[pos]; pos += 1; v |= (b & 127) << (7 * i)
            if not (b & 128):
                if i > 0 and b == 0: raise Err('ERR_GRAMMAR')
                if v == 0: raise Err('ERR_DIMENSIONS')
                if v > 65536: raise Err('ERR_LIMIT')
                ok = True; break
        if not ok: raise Err('ERR_LIMIT')
        vals.append(v)
    w, h = vals
    kind, np, rowrun, sx, sy = FLAGS[flags]
    if kind in ('RGB', 'RGBA'):
        raw = w * h * (4 if kind == 'RGBA' else 3)
    else:
        cw, ch = (w + sx - 1) // sx, (h + sy - 1) // sy
        raw = w * h + 2 * cw * ch + (w * h if kind == 'YUVA' else 0)
    if raw > 0xFFFFFFFF: raise Err('ERR_LIMIT')
    return flags, w, h, pos, raw

def gh_decode(br, tag, n, out, base, x, up_off):
    prev = 0 if (up_off is not None or x == 0) else out[base + x - 1]
    for i in range(n):
        if tag < 8:
            w = WT[tag]; u = br.get(w) if w else 0
        elif tag < 14:
            k = tag - 8; q = 0
            while True:
                if br.get(1): break
                q += 1
                if q > 255: raise Err('ERR_BITS')
            low = br.get(k) if k else 0
            u = (q << k) | low
            if u > 255: raise Err('ERR_BITS')
        elif tag == 14:
            z = 0
            while z < 4:
                if br.get(1): break
                z += 1
            if z < 4: u = z
            else:
                u = br.get(8)
                if u < 4: raise Err('ERR_GRAMMAR')
        else: raise Err('ERR_GRAMMAR')
        if up_off is not None:
            out[base + x + i] = (out[up_off + x + i] + unzz(u)) & 255
        else:
            prev = (prev + unzz(u)) & 255
            out[base + x + i] = prev

def gamma_get(br):
    k = 0
    while True:
        if br.get(1): break
        k += 1
        if k > 16: raise Err('ERR_RUN')
    r = 0
    for _ in range(k): r = (r << 1) | br.get(1)
    return (1 << k) | r

def gap_decode(br, n, out, base, x, up_off, pred_up):
    i = 0
    pv = 0 if pred_up else (out[base + x - 1] if x else 0)
    while i < n:
        g = gamma_get(br) - 1
        if g > n - i: raise Err('ERR_RUN')
        for j in range(g):
            out[base + x + i + j] = out[up_off + x + i + j] if pred_up else pv
        i += g
        if i == n: break
        u = br.get(8)
        if u == 0: raise Err('ERR_GRAMMAR')
        p = out[up_off + x + i] if pred_up else pv
        val = (p + unzz(u)) & 255
        out[base + x + i] = val; pv = val; i += 1

def decode_blocks(br, out, base, pw, y, above_off, gap8):
    x = 0
    while x < pw:
        n = min(16, pw - x); tag = br.get(4)
        if tag < 15:
            gh_decode(br, tag, n, out, base, x, None)
        else:
            ext = br.get(1)
            if ext == 0:
                if n != 16: raise Err('ERR_RUN')
                cnt = br.get(8) + 1
                if cnt > (pw - x) // 16: raise Err('ERR_RUN')
                pv = out[base + x - 1] if x else 0
                for i in range(cnt * 16): out[base + x + i] = pv
                x += cnt * 16; continue
            inner = br.get(4)
            if inner == 15:
                if not gap8: raise Err('ERR_GRAMMAR')
                pred = br.get(1)
                if pred and above_off is None: raise Err('ERR_PREFIX')
                gap_decode(br, n, out, base, x, above_off, pred != 0)
            else:
                if above_off is None: raise Err('ERR_PREFIX')
                gh_decode(br, inner, n, out, base, x, above_off)
        x += n

def decode_rgb(br, w, h, ch):
    out = bytearray(w * h * ch)
    color = [None] * 64 if ch == 3 else [0] * 64
    tab2 = [0] * 256
    prev = 0 if ch == 3 else 0xFF
    def slot(v):
        if ch == 4:
            r, g, b, a = (v >> 24) & 255, (v >> 16) & 255, (v >> 8) & 255, v & 255
        else:
            r, g, b, a = (v >> 16) & 255, (v >> 8) & 255, v & 255, 255
        return (3 * r + 5 * g + 7 * b + 11 * a) & 63
    def pack(r, g, b, a): return ((r << 24) | (g << 16) | (b << 8) | a) if ch == 4 else ((r << 16) | (g << 8) | b)
    def putpix(i, v):
        out[i * ch:(i + 1) * ch] = bytes(((v >> 24) & 255, (v >> 16) & 255, (v >> 8) & 255, v & 255)) if ch == 4 else bytes(((v >> 16) & 255, (v >> 8) & 255, v & 255))
    def pix(i):
        p = out[i * ch:(i + 1) * ch]
        return ((p[0] << 24) | (p[1] << 16) | (p[2] << 8) | p[3]) if ch == 4 else ((p[0] << 16) | (p[1] << 8) | p[2])
    def plain(v):
        nonlocal prev
        if v != prev:
            color[slot(v)] = v
            if ch == 4: tab2[bucket(v)] = v
            prev = v
    def gpix():
        nonlocal prev
        b = br.get(8); oldprev = prev
        if ch == 4: pr, pg, pb, pa = (prev >> 24) & 255, (prev >> 16) & 255, (prev >> 8) & 255, prev & 255
        else: pr, pg, pb, pa = (prev >> 16) & 255, (prev >> 8) & 255, prev & 255, 255
        r, g, bl, a = pr, pg, pb, pa; top = b >> 6
        if top == 0:
            s = b & 63
            if ch == 3:
                v = color[s]
                if v is None: raise Err('ERR_GRAMMAR')
                r, g, bl = (v >> 16) & 255, (v >> 8) & 255, v & 255
            else:
                v = color[s]; r, g, bl, a = (v >> 24) & 255, (v >> 16) & 255, (v >> 8) & 255, v & 255
        elif top == 1:
            r, g, bl = (pr + ((b >> 4) & 3) - 2) & 255, (pg + ((b >> 2) & 3) - 2) & 255, (pb + (b & 3) - 2) & 255
        elif top == 2:
            b1 = br.get(8); dg = (b & 63) - 32
            r = (pr + dg + ((b1 >> 4) & 15) - 8) & 255; g = (pg + dg) & 255; bl = (pb + dg + (b1 & 15) - 8) & 255
        elif b == 0xFE:
            r, g, bl = br.get(8), br.get(8), br.get(8)
        elif ch == 4 and b == 0xFF:
            r, g, bl, a = br.get(8), br.get(8), br.get(8), br.get(8)
        elif ch == 4 and 0xC0 <= b <= 0xDF:
            hi, aa = br.get(1), br.get(8); base = color[(b & 31) | (hi << 5)]
            r, g, bl, a = (base >> 24) & 255, (base >> 16) & 255, (base >> 8) & 255, aa
        elif ch == 4 and 0xE0 <= b <= 0xEF:
            hi = br.get(4); idx = (b & 15) | (hi << 4); v = tab2[idx]
            if idx != bucket(v): raise Err('ERR_GRAMMAR')
            r, g, bl, a = (v >> 24) & 255, (v >> 16) & 255, (v >> 8) & 255, v & 255
        else: raise Err('ERR_GRAMMAR')
        v = pack(r, g, bl, a)
        if ch == 4 and v != oldprev: tab2[bucket(v)] = v
        color[slot(v)] = v; prev = v
        return v
    for y in range(h):
        left = [0] * ch; x = 0
        while x + 8 <= w:
            if br.get(1) == 0: mode = 'GW'
            elif br.get(1) == 0: mode = 'RUN'
            elif br.get(1) == 0: mode = 'MASK'
            else: mode = 'COPY'
            if mode == 'GW':
                widths = [WT[br.get(3)] for _ in range(ch)]
                for k in range(8):
                    tv = [(left[j] + unzz(br.get(widths[j]) if widths[j] else 0)) & 255 for j in range(ch)]
                    left = tv
                    if ch == 4: v = pack((tv[0] + tv[1]) & 255, tv[1], (tv[2] + tv[1]) & 255, tv[3])
                    else: v = pack((tv[0] + tv[1]) & 255, tv[1], (tv[2] + tv[1]) & 255, 255)
                    putpix(y * w + x + k, v); plain(v)
                x += 8
            elif mode == 'RUN':
                n = br.get(8) + 1
                if n > w // 8 - x // 8: raise Err('ERR_RUN')
                for k in range(n * 8): putpix(y * w + x + k, prev)
                x += n * 8
            elif mode == 'MASK':
                mask = br.get(8)
                for k in range(8):
                    if (mask >> k) & 1: v = gpix(); putpix(y * w + x + k, v)
                    else: putpix(y * w + x + k, prev)
                x += 8
            else:
                if y == 0 or w * ch > 49152: raise Err('ERR_PREFIX')
                for k in range(8):
                    v = pix((y - 1) * w + x + k); putpix(y * w + x + k, v); plain(v)
                x += 8
            p = out[(y * w + x - 1) * ch:(y * w + x) * ch]
            if ch == 4: left = [(p[0] - p[1]) & 255, p[1], (p[2] - p[1]) & 255, p[3]]
            else: left = [(p[0] - p[1]) & 255, p[1], (p[2] - p[1]) & 255]
        while x < w:
            if ch == 3:
                v = (br.get(8) << 16) | (br.get(8) << 8) | br.get(8); putpix(y * w + x, v); plain(v)
            else:
                if br.get(1) == 0: v = gpix()
                else: v = prev
                putpix(y * w + x, v)
            x += 1
    return bytes(out)

def decode_yuv(br, w, h, np, rowrun, sx, sy):
    cw, chh = (w + sx - 1) // sx, (h + sy - 1) // sy
    tw, th = [w, cw, cw, w][:np], [h, chh, chh, h][:np]
    out = bytearray(w * h + 2 * cw * chh + (w * h if np == 4 else 0))
    off = 0
    for c in range(np):
        pw, ph = tw[c], th[c]; base = off
        if not rowrun:
            for y in range(ph):
                row = base + y * pw
                if y:
                    if br.get(1):
                        out[row:row + pw] = out[row - pw:row]; continue
                decode_blocks(br, out, row, pw, y, row - pw if y else None, False)
        else:
            y = 0
            while y < ph:
                p0 = br.get(1); row = base + y * pw
                if p0 == 0:
                    decode_blocks(br, out, row, pw, y, row - pw if y else None, True); y += 1; continue
                p1 = br.get(1)
                if p1 == 0:
                    if y == 0: raise Err('ERR_PREFIX')
                    n = gamma_get(br)
                    if n > ph - y: raise Err('ERR_RUN')
                    for i in range(n): out[row + i * pw:row + (i + 1) * pw] = out[row - pw:row]
                else:
                    v = br.get(8); n = gamma_get(br)
                    if n > ph - y: raise Err('ERR_RUN')
                    for i in range(n): out[row + i * pw:row + (i + 1) * pw] = bytes([v]) * pw
                y += n
        off += pw * ph
    return bytes(out)

def decode(stream):
    flags, w, h, H, rawsize = parse_header(stream)
    if len(stream) < H + 4: raise Err('ERR_TRUNCATED')
    pb = len(stream) - H - 4
    if pb == 0: raise Err('ERR_LIMIT')
    payload = stream[H:H + pb]; br = BR(payload)
    kind, np, rowrun, sx, sy = FLAGS[flags]
    if kind in ('RGB', 'RGBA'): raw = decode_rgb(br, w, h, np)
    else: raw = decode_yuv(br, w, h, np, rowrun, sx, sy)
    need = (br.pos + 7) // 8
    if need < pb: raise Err('ERR_TRAILING')
    if need > pb: raise Err('ERR_TRUNCATED')
    if br.pos % 8 and (payload[need - 1] >> (br.pos % 8)) != 0: raise Err('ERR_PADDING')
    if crc32(stream[:-4]) != int.from_bytes(stream[-4:], 'little'): raise Err('ERR_CRC')
    return raw, br.pos, H

def expect_err(stream, code):
    try:
        decode(stream); got = 'OK'
    except Err as e: got = e.code
    assert got == code, (code, got, stream.hex())
    return got

# ---------------- example encoders (only the syntax used by the examples) ----------------
def ex_rgb_run8():
    bw = BW(); bw.put(1, 2); bw.put(0, 8); s, _, _ = build(0x00, 8, 1, bw)
    return s, bytes(24)
def ex_i420_zero16():
    bw = BW(); bw.put(0, 4); bw.put(0, 4); bw.put(0, 4); s, _, _ = build(0x01, 16, 1, bw)
    return s, bytes(32)
def ex_rgba_index1():
    bw = BW(); bw.put(0, 1); bw.put(0, 8); s, _, _ = build(0x24, 1, 1, bw)
    return s, bytes(4)
def ex_rgba_literal():
    bw = BW(); bw.put(0, 1); bw.put(0xFF, 8)
    for x in (1, 2, 3, 4): bw.put(x, 8)
    s, _, _ = build(0x24, 1, 1, bw)
    return s, bytes((1, 2, 3, 4))
def ref17(bw, slot, a):
    bw.put(0xC0 | (slot & 31), 8); bw.put((slot >> 5) & 1, 1); bw.put(a, 8)
def ex_rgba_index2():
    bw = BW()
    bw.put(0, 1); ref17(bw, 0, 1)
    bw.put(0, 1); ref17(bw, 11, 0x41)
    bw.put(0, 1); idx = bucket((0 << 24) | (0 << 16) | (0 << 8) | 1)
    assert idx == 158
    bw.put(0xE0 | (idx & 15), 8); bw.put(idx >> 4, 4)
    s, _, _ = build(0x24, 3, 1, bw)
    return s, bytes((0, 0, 0, 1, 0, 0, 0, 0x41, 0, 0, 0, 1))
def ex_yuva_gap8():
    bw = BW()
    bw.put(0, 1)                 # Y CODED_ROW
    for bits, n in ((15, 4), (1, 1), (15, 4), (0, 1)): bw.put(bits, n)
    bw.put(1, 1); bw.put(200, 8)
    bw.put(1, 1); bw.put(199, 8)
    bw.gamma(15)
    for _ in range(3):            # U, V, A: CONST_RUN 0 with gamma(1)
        bw.put(3, 2); bw.put(0, 8); bw.put(1, 1)
    s, _, _ = build(0x15, 16, 1, bw)
    raw = bytes([100]) + bytes(15) + bytes(8) + bytes(8) + bytes(16)
    return s, raw

def ex_yuva_shorttail_gap8():
    # W=15,H=1; Y=[0]x14+[128]; U,V,A zero.  The Y short tail has residual
    # sequence [0]x14 + [255] (d=-128), for which gap8 is shorter than GH
    # costs 10+gamma(15)+8 = 25 bits versus GH tag14 4+14*1+12 = 30 bits, so
    # the canonical C99 encoder emits gap8 at a short tail (a documented edge).
    bw = BW()
    bw.put(0, 1)
    for bits, n in ((15, 4), (1, 1), (15, 4), (0, 1)): bw.put(bits, n)
    bw.gamma(15)                  # g=14 zeros -> gamma(g+1)=gamma(15), 7 bits
    bw.put(255, 8)                # final nonzero residual u=255
    for _ in range(3):            # U,V,A: constant zero rows, gamma(1)
        bw.put(3, 2); bw.put(0, 8); bw.put(1, 1)
    s, _, _ = build(0x15, 15, 1, bw)
    raw = bytes(14) + bytes([128]) + bytes(8) + bytes(8) + bytes(15)
    return s, raw

def ex_rgba_copyup(groups):
    """RGBA 8*groups x 2, all pixels (0,0,0,255): row 1 RUN, row 2 COPY_UP (groups<=3) or RUN."""
    bw = BW()
    bw.put(1, 2); bw.put(groups - 1, 8)
    if groups <= 3:
        for _ in range(groups): bw.put(7, 3)
    else:
        bw.put(1, 2); bw.put(groups - 1, 8)
    s, _, _ = build(0x24, 8 * groups, 2, bw)
    return s, bytes([0, 0, 0, 255]) * (8 * groups * 2)

def ex_i422_zero8():
    bw = BW()
    for _ in range(3): bw.put(0, 4)
    s, _, _ = build(0x41, 8, 1, bw)
    return s, bytes(8 + 4 + 4)

def ex_i444_zero8():
    bw = BW()
    for _ in range(3): bw.put(0, 4)
    s, _, _ = build(0x81, 8, 1, bw)
    return s, bytes(8 + 8 + 8)

def ex_yuva_new_zero(flags, raw_bytes):
    bw = BW()
    for _ in range(4):
        bw.put(3, 2); bw.put(0, 8); bw.put(1, 1)
    s, _, _ = build(flags, 8, 1, bw)
    return s, bytes(raw_bytes)

def main():
    here = os.path.dirname(os.path.abspath(__file__))
    cases = [
        ('RGB24_RUN1', ex_rgb_run8, 10),
        ('I420_16x1_zero', ex_i420_zero16, 12),
        ('RGBA32_1x1_INDEX0', ex_rgba_index1, 9),
        ('RGBA32_1x1_literal_0xFF', ex_rgba_literal, 41),
        ('RGBA32_3x1_REF17_REF17_INDEX2', ex_rgba_index2, 49),
        ('YUVA420P_16x1_gap8_CONST', ex_yuva_gap8, 69),
        ('YUVA420P_15x1_shorttail_gap8', ex_yuva_shorttail_gap8, 59),
        ('RGBA_COPY_UP_1group', lambda: ex_rgba_copyup(1), 13),
        ('RGBA_COPY_UP_2groups', lambda: ex_rgba_copyup(2), 16),
        ('RGBA_COPY_UP_3groups', lambda: ex_rgba_copyup(3), 19),
        ('RGBA_RUN_4groups', lambda: ex_rgba_copyup(4), 20),
        ('I422_8x1_zero', ex_i422_zero8, 12),
        ('YUVA422P_8x1_zero', lambda: ex_yuva_new_zero(0x55, 24), 44),
        ('I444_8x1_zero', ex_i444_zero8, 12),
        ('YUVA444P_8x1_zero', lambda: ex_yuva_new_zero(0x95, 32), 44),
    ]
    results = []
    for name, fn, want_bits in cases:
        s, raw = fn(); got, bits, H = decode(s)
        assert got == raw and bits == want_bits, (name, bits, want_bits)
        results.append({'name': name, 'flags': s[4], 'header_bytes': H, 'total_bytes': len(s), 'payload_bits': bits, 'payload_bytes': len(s) - H - 4, 'hex': s.hex(), 'raw_hex': raw.hex()})
        print(f'{name}: total={len(s)} H={H} payload_bits={bits} hex={s.hex()}')
    # Error-class checks on the YUVA example and malformed headers.
    y, _ = ex_yuva_gap8(); y = bytearray(y)
    bad = bytearray(y); bad[-1 - 4] ^= 0x20   # first padding bit (p=69 -> bit 5 of byte 8)
    assert expect_err(bytes(bad), 'ERR_PADDING') == 'ERR_PADDING'
    bad = bytearray(y); bad[-1] ^= 1; expect_err(bytes(bad), 'ERR_CRC')
    expect_err(bytes(y) + b'\x00', 'ERR_TRAILING')
    bad = bytearray(y); bad[4] = 0x1C; expect_err(bytes(bad), 'ERR_FLAGS')
    bad = bytearray(y); bad[4] = 0x0D; expect_err(bytes(bad), 'ERR_FLAGS')
    bad = bytearray(y); bad[0:4] = b'QNRG'; expect_err(bytes(bad), 'ERR_LEGACY')
    bad = bytearray(y); bad[0] = 0x58; expect_err(bytes(bad), 'ERR_MAGIC')
    expect_err(bytes(y[:-1]), 'ERR_TRUNCATED')
    # I420 first-row tag15+ext1 order: inner=15 -> GRAMMAR, inner=0 -> PREFIX (both with valid CRC).
    for inner, want in ((15, 'ERR_GRAMMAR'), (0, 'ERR_PREFIX')):
        bw = BW(); bw.put(15, 4); bw.put(1, 1); bw.put(inner, 4); s, _, _ = build(0x01, 16, 1, bw)
        expect_err(s, want)
    # YUVA first-row gap8 pred=1 -> PREFIX; pred=0 with the legal non-minimal all-zero gamma(17) body is accepted if rest of frame is valid.
    bw = BW(); bw.put(0, 1); bw.put(15, 4); bw.put(1, 1); bw.put(15, 4); bw.put(1, 1); s, _, _ = build(0x15, 16, 1, bw)
    expect_err(s, 'ERR_PREFIX')
    bw = BW(); bw.put(0, 1); bw.put(15, 4); bw.put(1, 1); bw.put(15, 4); bw.put(0, 1); bw.gamma(17)
    for _ in range(3): bw.put(3, 2); bw.put(0, 8); bw.put(1, 1)
    s, _, _ = build(0x15, 16, 1, bw); raw, bits, H = decode(s)
    assert raw == bytes(48) and bits == 53, (bits, raw[:4])
    # gap8 8-bit zero residual -> GRAMMAR; zero segment crossing block -> RUN.
    for body, want in ((lambda w: (w.put(1, 1), w.put(0, 8)), 'ERR_GRAMMAR'), (lambda w: w.gamma(18), 'ERR_RUN')):
        bw = BW(); bw.put(0, 1); bw.put(15, 4); bw.put(1, 1); bw.put(15, 4); bw.put(0, 1); body(bw)
        for _ in range(3): bw.put(3, 2); bw.put(0, 8); bw.put(1, 1)
        s, _, _ = build(0x15, 16, 1, bw); expect_err(s, want)
    # tag14 escaped u<4 -> GRAMMAR (I420 full zero block otherwise needs no payload).
    bw = BW(); bw.put(14, 4); bw.put(0, 4); bw.put(1, 8); s1, _, _ = build(0x01, 16, 1, bw)
    expect_err(s1, 'ERR_GRAMMAR')
    # INDEX2 pointing at an unwritten nonzero slot: tab2[idx]=0, bucket(0)=0 != idx -> GRAMMAR.
    bw = BW(); bw.put(0, 1); bw.put(0xE1, 8); bw.put(0, 4); s1, _, _ = build(0x24, 1, 1, bw)
    expect_err(s1, 'ERR_GRAMMAR')
    # RGB MASK selecting INDEX slot 0 while color[0] is still EMPTY -> GRAMMAR.
    bw = BW(); bw.put(3, 3); bw.put(1, 8); bw.put(0, 8); s1, _, _ = build(0x00, 8, 1, bw)
    expect_err(s1, 'ERR_GRAMMAR')
    for f in (0x04, 0x05, 0x0D, 0x1C, 0x2C, 0x40, 0x51, 0x80, 0x85, 0x94, 0xAD):
        bad = bytearray(y); bad[4] = f; expect_err(bytes(bad), 'ERR_FLAGS')
    out = {'examples': results, 'negative_and_boundary_checks': ['PADDING','CRC','TRAILING','FLAGS (0x04/0x05/0x0D/0x1C/0x2C and 0x40/0x51/0x80/0x85/0x94/0xAD)','LEGACY','MAGIC','TRUNCATED','I420 inner15 GRAMMAR before first-row PREFIX','YUVA pred=1 first-row PREFIX','legal non-minimal gap8 all-zero accepted','gap8 u==0 GRAMMAR','gap8 zero-run overrun RUN','tag14 escaped u<4 GRAMMAR','INDEX2 unwritten slot GRAMMAR','RGB INDEX(EMPTY) GRAMMAR','eight-profile flags table and new geometry examples']}
    with open(os.path.join(here, 'examples.json'), 'w', encoding='utf-8') as f:
        json.dump(out, f, ensure_ascii=False, indent=2); f.write('\n')
    print('all example, negative and boundary checks passed')

if __name__ == '__main__': main()
