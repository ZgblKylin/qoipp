#!/usr/bin/env python3
# Independent QNC2 v1 decoder written from qnc2-spec14/QNC2-spec.md.
import json, struct, sys, zlib
from pathlib import Path

class SpecError(Exception):
    def __init__(self, code): self.code = code; super().__init__(code)

WT = [0, 2, 3, 4, 5, 6, 7, 8]
FMT = {
    0x00: ('rgb', 0), 0x24: ('rgba', 1), 0x01: ('i420', 2), 0x15: ('yuva420p', 3),
    0x41: ('i422', 4), 0x55: ('yuva422p', 5), 0x81: ('i444', 6), 0x95: ('yuva444p', 7),
}
GEOM = {0:(1,1,0,0), 1:(1,1,1,0), 2:(2,2,0,0), 3:(2,2,1,1), 4:(2,1,0,0), 5:(2,1,1,1), 6:(1,1,0,0), 7:(1,1,1,1)}

def raw_len(fmt, w, h):
    sx, sy, alpha, rowrun = GEOM[fmt]
    cw = (w + sx - 1) // sx; ch = (h + sy - 1) // sy
    if fmt == 0: return w * h * 3
    if fmt == 1: return w * h * 4
    return w * h + 2 * cw * ch + (w * h if alpha else 0)

def unzz(u): return -((u >> 1) + 1) if (u & 1) else (u >> 1)

class BR:
    def __init__(self, data):
        self.data = data; self.bits = len(data) * 8; self.pos = 0
    def get(self, n):
        if n < 0 or n > 32: raise SpecError('ARG')
        if n == 0: return 0
        if self.pos + n > self.bits: raise SpecError('TRUNCATED')
        v = 0
        for i in range(n):
            v |= ((self.data[(self.pos + i) >> 3] >> ((self.pos + i) & 7)) & 1) << i
        self.pos += n
        return v

def gamma(br):
    k = 0
    while True:
        if br.get(1): break
        k += 1
        if k > 16: raise SpecError('RUN')
    r = 0
    for _ in range(k): r = (r << 1) | br.get(1)
    return (1 << k) | r

# ---------------- packed RGB / RGBA ----------------
def decode_packed(br, fmt, w, h):
    ch = 4 if fmt == 1 else 3
    color = [0xFFFFFFFF] * 64 if ch == 3 else [0] * 64
    tab2 = [0] * 256 if ch == 4 else None
    prev = 0 if ch == 3 else 0x000000FF
    out = bytearray()
    def pack(r, g, b, a=255):
        return ((r << 24) | (g << 16) | (b << 8) | a) if ch == 4 else ((r << 16) | (g << 8) | b)
    def unpack(v):
        if ch == 4: return ((v >> 24) & 255, (v >> 16) & 255, (v >> 8) & 255, v & 255)
        return ((v >> 16) & 255, (v >> 8) & 255, v & 255, 255)
    def slot(v):
        r, g, b, a = unpack(v); return (3*r + 5*g + 7*b + 11*a) & 63
    def bucket(v): return ((v * 2654435761) & 0xFFFFFFFF) >> 24
    def emit(v):
        r, g, b, a = unpack(v)
        out.extend((r, g, b) if ch == 3 else (r, g, b, a))
    def normal(v):
        nonlocal prev
        if v == prev: return
        color[slot(v)] = v
        if ch == 4: tab2[bucket(v)] = v
        prev = v
    def explicit(v):
        nonlocal prev
        old = prev
        color[slot(v)] = v; prev = v
        if ch == 4 and v != old: tab2[bucket(v)] = v
    def dom(v):
        r, g, b, a = unpack(v); return [(r-g) & 255, g, (b-g) & 255, a]
    def codeword():
        b = br.get(8)
        if b <= 0x3F:
            v = color[b & 63]
            if ch == 3 and v == 0xFFFFFFFF: raise SpecError('GRAMMAR')
            return v
        if b <= 0x7F:
            pr, pg, pb, pa = unpack(prev)
            dr = ((b >> 4) & 3) - 2; dg = ((b >> 2) & 3) - 2; db = (b & 3) - 2
            return pack((pr+dr) & 255, (pg+dg) & 255, (pb+db) & 255, pa)
        if b <= 0xBF:
            b1 = br.get(8); pr, pg, pb, pa = unpack(prev)
            dg = (b & 63) - 32; dr = dg + ((b1 >> 4) & 15) - 8; db = dg + (b1 & 15) - 8
            return pack((pr+dr) & 255, (pg+dg) & 255, (pb+db) & 255, pa)
        if ch == 4 and b <= 0xDF:
            hi = br.get(1); a = br.get(8); v = color[(b & 31) | (hi << 5)]
            return (v & 0xFFFFFF00) | a
        if ch == 4 and b <= 0xEF:
            hi = br.get(4); idx = (b & 15) | (hi << 4); v = tab2[idx]
            if idx != bucket(v): raise SpecError('GRAMMAR')
            return v
        if b == 0xFE:
            r = br.get(8); g = br.get(8); bl = br.get(8)
            pa = prev & 255 if ch == 4 else 255
            return pack(r, g, bl, pa)
        if ch == 4 and b == 0xFF:
            return pack(br.get(8), br.get(8), br.get(8), br.get(8))
        raise SpecError('GRAMMAR')
    row_bytes = w * ch
    for y in range(h):
        left = [0, 0, 0, 0]; x = 0
        while x + 8 <= w:
            mode = 0
            if br.get(1):
                mode = 1
                if br.get(1):
                    mode = 2
                    if br.get(1): mode = 3
            lastv = None
            if mode == 0:
                widths = [WT[br.get(3)] for _ in range(ch)]
                for k in range(8):
                    tv = []
                    for j in range(ch):
                        u = br.get(widths[j]) if widths[j] else 0
                        val = (left[j] + unzz(u)) & 255; left[j] = val; tv.append(val)
                    v = pack((tv[0] + tv[1]) & 255, tv[1], (tv[2] + tv[1]) & 255, tv[3] if ch == 4 else 255)
                    emit(v); normal(v); lastv = v
                x += 8; continue
            if mode == 1:
                cm1 = br.get(8)
                if (cm1 + 1) > (w // 8 - x // 8): raise SpecError('RUN')
                n = 8 * (cm1 + 1)
                for _ in range(n): emit(prev)
                left = dom(prev); x += n; continue
            if mode == 2:
                mask = br.get(8)
                for k in range(8):
                    if (mask >> k) & 1:
                        v = codeword(); explicit(v)
                    else:
                        v = prev
                    emit(v); lastv = v
                left = dom(lastv); x += 8; continue
            # COPY_UP
            if y == 0 or row_bytes > 49152: raise SpecError('PREFIX')
            base = (y - 1) * row_bytes + x * ch; dest = y * row_bytes + x * ch
            for k in range(8):
                px = out[base + k*ch: base + (k+1)*ch]
                v = pack(*px) if ch == 4 else pack(px[0], px[1], px[2])
                normal(v); emit(v); lastv = v
            left = dom(lastv); x += 8
        r = w % 8
        for k in range(r):
            if ch == 3:
                R = br.get(8); G = br.get(8); B = br.get(8); v = pack(R, G, B)
                emit(v); normal(v)
            else:
                same = br.get(1)
                if same:
                    v = prev
                else:
                    v = codeword(); explicit(v)
                emit(v)
    return bytes(out)

def gh_body(br, cur, above, x, n, tag, pred_up):
    prev = 0 if pred_up else (cur[x - 1] if x else 0)
    for i in range(n):
        if tag < 8:
            wt = WT[tag]; u = br.get(wt) if wt else 0
        elif tag < 14:
            k = tag - 8; q = 0
            while True:
                if br.get(1): break
                q += 1
                if q > 255: raise SpecError('BITS')
            low = br.get(k) if k else 0; u = (q << k) | low
            if u > 255: raise SpecError('BITS')
        elif tag == 14:
            z = 0
            while z < 4:
                if br.get(1): break
                z += 1
            if z < 4: u = z
            else:
                u = br.get(8)
                if u < 4: raise SpecError('GRAMMAR')
        else:
            raise SpecError('GRAMMAR')
        pred = above[x + i] if pred_up else prev
        val = (pred + unzz(u)) & 255; cur[x + i] = val
        if not pred_up: prev = val

def decode_plane_flags7(br, rows, y, pw):
    cur = rows[y]; above = rows[y - 1] if y else None
    x = 0
    while x < pw:
        n = min(16, pw - x); tag = br.get(4)
        if tag == 15:
            ext = br.get(1)
            if ext == 0:
                if n != 16: raise SpecError('RUN')
                c = br.get(8) + 1
                if c > (pw - x) // 16: raise SpecError('RUN')
                pv = cur[x - 1] if x else 0
                cur[x:x + 16*c] = bytes([pv]) * (16*c); x += 16*c; continue
            inner = br.get(4)
            if inner == 15: raise SpecError('GRAMMAR')
            if y == 0: raise SpecError('PREFIX')
            gh_body(br, cur, above, x, n, inner, True)
        else:
            gh_body(br, cur, None, x, n, tag, False)
        x += n

def decode_flags7(br, fmt, w, h):
    sx, sy, alpha, rowrun = GEOM[fmt]
    cw = (w + sx - 1) // sx; ch = (h + sy - 1) // sy
    specs = [(w, h), (cw, ch), (cw, ch)]
    planes = []
    for pw, ph in specs:
        rows = [bytearray(pw) for _ in range(ph)]
        for y in range(ph):
            if y:
                if br.get(1): rows[y][:] = rows[y - 1]; continue
            decode_plane_flags7(br, rows, y, pw)
        planes.append(rows)
    return b''.join(bytes(r) for rows in planes for r in rows)

def gap8_body(br, cur, above, x, n, pred_up):
    i = 0; pv = 0 if pred_up else (cur[x - 1] if x else 0)
    while i < n:
        gn = gamma(br); g = gn - 1
        if g > n - i: raise SpecError('RUN')
        for j in range(g):
            cur[x + i + j] = above[x + i + j] if pred_up else pv
        i += g
        if i == n: break
        u = br.get(8)
        if u == 0: raise SpecError('GRAMMAR')
        p = above[x + i] if pred_up else pv
        val = (p + unzz(u)) & 255; cur[x + i] = val
        if not pred_up: pv = val
        i += 1

def decode_row_rowrun(br, rows, y, pw):
    cur = rows[y]; above = rows[y - 1] if y else None
    x = 0
    while x < pw:
        n = min(16, pw - x); tag = br.get(4)
        if tag == 15:
            ext = br.get(1)
            if ext == 0:
                if n != 16: raise SpecError('RUN')
                c = br.get(8) + 1
                if c > (pw - x) // 16: raise SpecError('RUN')
                pv = cur[x - 1] if x else 0
                cur[x:x + 16*c] = bytes([pv]) * (16*c); x += 16*c; continue
            inner = br.get(4)
            if inner == 15:
                pred = br.get(1)
                if pred and y == 0: raise SpecError('PREFIX')
                gap8_body(br, cur, above, x, n, bool(pred))
            else:
                if y == 0: raise SpecError('PREFIX')
                gh_body(br, cur, above, x, n, inner, True)
        else:
            gh_body(br, cur, None, x, n, tag, False)
        x += n

def decode_rowrun(br, fmt, w, h):
    sx, sy, alpha, rowrun = GEOM[fmt]
    cw = (w + sx - 1) // sx; ch = (h + sy - 1) // sy
    specs = [(w, h), (cw, ch), (cw, ch), (w, h)]
    planes = []
    for pw, ph in specs:
        rows = [bytearray(pw) for _ in range(ph)]
        y = 0
        while y < ph:
            p = br.get(1)
            if p == 0:
                decode_row_rowrun(br, rows, y, pw); y += 1; continue
            q = br.get(1)
            if q == 0:
                if y == 0: raise SpecError('PREFIX')
                n = gamma(br)
                if n > ph - y: raise SpecError('RUN')
                for yy in range(y, y + n): rows[yy][:] = rows[y - 1]
                y += n; continue
            v = br.get(8); n = gamma(br)
            if n > ph - y: raise SpecError('RUN')
            for yy in range(y, y + n): rows[yy][:] = bytes([v]) * pw
            y += n
        planes.append(rows)
    return b''.join(bytes(r) for rows in planes for r in rows)

# ---------------- container ----------------
def uleb(data, pos, n):
    v = 0
    for i in range(3):
        if pos >= n: raise SpecError('TRUNCATED')
        b = data[pos]; pos += 1
        v |= (b & 127) << (7 * i)
        if not (b & 128):
            if i > 0 and b == 0: raise SpecError('GRAMMAR')
            if v == 0: raise SpecError('DIMENSIONS')
            if v > 65536: raise SpecError('LIMIT')
            return v, pos
    raise SpecError('LIMIT')

def decode_stream(s, want_fmt=None):
    n = len(s)
    if n < 4: raise SpecError('TRUNCATED')
    if s[:4] in (b'QNC1', b'QNRG', b'QNRY', b'QNY8', b'QNY9', b'QNA9', b'QNXT'): raise SpecError('LEGACY')
    if s[:4] != b'QNC2': raise SpecError('MAGIC')
    if n < 5: raise SpecError('TRUNCATED')
    if s[4] not in FMT: raise SpecError('FLAGS')
    fmt = FMT[s[4]][1]
    w, pos = uleb(s, 5, n); h, pos = uleb(s, pos, n)
    raw = raw_len(fmt, w, h)
    if raw > 0xFFFFFFFF: raise SpecError('LIMIT')
    L = pos
    if want_fmt is not None and want_fmt != fmt: raise SpecError('ARG')
    if n < L + 4: raise SpecError('TRUNCATED')
    payload_len = n - L - 4
    if payload_len == 0: raise SpecError('LIMIT')
    if payload_len > (1 << 61) - 1: raise SpecError('LIMIT')
    payload = s[L:n - 4]
    br = BR(payload)
    if fmt in (0, 1): out = decode_packed(br, fmt, w, h)
    elif fmt in (2, 4, 6): out = decode_flags7(br, fmt, w, h)
    else: out = decode_rowrun(br, fmt, w, h)
    need = (br.pos + 7) // 8
    if need < payload_len: raise SpecError('TRAILING')
    if need > payload_len: raise SpecError('TRUNCATED')
    if br.pos % 8 and (payload[-1] >> (br.pos % 8)): raise SpecError('PADDING')
    if (zlib.crc32(s[:n - 4]) & 0xFFFFFFFF) != struct.unpack('<I', s[n - 4:n])[0]: raise SpecError('CRC')
    if len(out) != raw: raise SpecError('INTERNAL_LEN')
    return {'raw': out, 'format': fmt, 'flags': 1 if fmt in (3, 5, 7) else 0, 'width': w, 'height': h,
            'payload_bits': br.pos, 'header_size': L}

def main():
    if len(sys.argv) >= 2 and sys.argv[1] == 'examples':
        ex = json.loads(Path(sys.argv[2]).read_text(encoding='utf-8'))['examples']
        ok = 0; res = []
        for e in ex:
            s = bytes.fromhex(e['hex'])
            try:
                d = decode_stream(s)
                good = d['raw'].hex() == e['raw_hex'] and d['payload_bits'] == e['payload_bits'] and d['header_size'] == e['header_bytes']
                res.append({'name': e['name'], 'ok': good, 'payload_bits': d['payload_bits'], 'raw_bytes': len(d['raw'])})
                ok += int(good)
                print(('OK ' if good else 'MISMATCH ') + e['name'] + ' bits=%d' % d['payload_bits'])
            except SpecError as exn:
                res.append({'name': e['name'], 'ok': False, 'error': exn.code}); print('FAIL ' + e['name'] + ' ' + exn.code)
        print('examples ok %d/%d' % (ok, len(ex)))
        Path(sys.argv[3]).write_text(json.dumps({'ok': ok, 'total': len(ex), 'examples': res}, indent=2) + '\n', encoding='utf-8')
        return 0 if ok == len(ex) else 1
    if len(sys.argv) >= 4 and sys.argv[1] == 'decode':
        s = Path(sys.argv[2]).read_bytes()
        d = decode_stream(s)
        Path(sys.argv[3]).write_bytes(d['raw'])
        print('OK format=%d flags=%d width=%d height=%d raw=%d bits=%d header=%d' % (d['format'], d['flags'], d['width'], d['height'], len(d['raw']), d['payload_bits'], d['header_size']))
        return 0
    print('usage: spec_decoder.py examples examples.json out.json | decode stream.raw out.raw')
    return 2

if __name__ == '__main__':
    sys.exit(main())
