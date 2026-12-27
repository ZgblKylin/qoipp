"""Shared helpers for verify12: independent QNC2 bit writer, driver client, raw generators.

Only reads the work tree's ignored raw/actual streams; all outputs go under
bin/qoi-next-research/round12-verify/. Not derived from implementer test code.
"""
import hashlib, os, struct, subprocess, zlib, random

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "../../.."))
BUILD = os.path.join(ROOT, "bin/qoi-next-research/round12-verify/build")
RESULTS = os.path.join(ROOT, "research/qoi-next/round12-verify/results")
TMP = os.path.join(ROOT, "bin/qoi-next-research/round12-verify/tmp")

OK, ERR_ARG, ERR_MAGIC, ERR_LEGACY, ERR_FLAGS, ERR_UNSUPPORTED, ERR_GRAMMAR, ERR_LIMIT = range(8)
ERR_DIMENSIONS, ERR_TRUNCATED, ERR_TRAILING, ERR_PADDING, ERR_CRC, ERR_BITS = range(8, 14)
ERR_PREFIX, ERR_RUN, ERR_CAPACITY = range(14, 17)
ERR_NAMES = ["OK","ARG","MAGIC","LEGACY","FLAGS","UNSUPPORTED","GRAMMAR","LIMIT","DIMENSIONS","TRUNCATED","TRAILING","PADDING","CRC","BITS","PREFIX","RUN","CAPACITY"]
KEEP = 0xFFFFFFFF
LF = {"rgb": 0x00, "rgba": 0x24, "i420": 0x01, "yuva": 0x15}
FMT = {"rgb": 0, "rgba": 1, "i420": 2, "yuva": 3}
FLAGS = {"rgb": 0, "rgba": 0, "i420": 0, "yuva": 1}
FMT_BY_NUM = ["rgb", "rgba", "i420", "yuva"]

def raw_len(fmt, w, h):
    cw, ch = (w + 1) // 2, (h + 1) // 2
    return {"rgb": w*h*3, "rgba": w*h*4, "i420": w*h + 2*cw*ch, "yuva": 2*w*h + 2*cw*ch}[fmt]

def sha(b):
    return hashlib.sha256(b).hexdigest()

def uleb(v):
    out = bytearray()
    while True:
        x = v & 127; v >>= 7
        if v: x |= 128
        out.append(x)
        if not v: return bytes(out)

def crc32(b):
    return zlib.crc32(b) & 0xFFFFFFFF

def qnc2_head(b):
    assert b[:4] == b"QNC2", b[:4]
    lf = b[4]; pos = 5; vals = []
    for _ in range(2):
        v = 0
        for i in range(3):
            c = b[pos]; pos += 1
            v |= (c & 127) << (7 * i)
            if not (c & 128): break
        vals.append(v)
    return lf, vals[0], vals[1], pos

def qnc2_wrap(lf, w, h, payload, bits=None, fixcrc=True):
    if bits is not None:
        assert (bits + 7) // 8 == len(payload), ("payload length vs bits", bits, len(payload))
        if bits % 8: assert (payload[-1] >> (bits % 8)) == 0, "padding nonzero"
    head = b"QNC2" + bytes([lf]) + uleb(w) + uleb(h)
    body = head + payload
    tail = struct.pack("<I", crc32(body)) if fixcrc else bytes(4)
    return body + tail

class BitWriter:
    """LSB-first bit writer independent of the C implementation."""
    def __init__(self):
        self.buf = bytearray(); self.n = 0
    def put(self, v, n):
        assert 0 <= n
        if n == 0: return
        assert v >= 0 and v < (1 << n), (v, n)
        for i in range(n):
            if self.n % 8 == 0: self.buf.append(0)
            if (v >> i) & 1: self.buf[-1] |= 1 << (self.n % 8)
            self.n += 1
    def putb(self, bits):
        for b in bits: self.put(b & 1, 1)
    def gamma(self, n):
        # k zero bits, then n in k+1 bits MSB-first, k = floor(log2 n)
        k = n.bit_length() - 1
        self.put(0, k)
        for i in range(k, -1, -1): self.put((n >> i) & 1, 1)
    def uzz(self, d):
        d &= 255
        return d * 2 if d < 128 else 511 - d * 2
    def zz(self, d):
        d &= 255
        return d * 2 if d < 128 else 511 - d * 2
    def bytes(self):
        return bytes(self.buf)

class Client:
    def __init__(self, exe):
        self.exe = exe
        self.p = subprocess.Popen([exe], stdin=subprocess.PIPE, stdout=subprocess.PIPE, bufsize=1 << 20)
    def _send(self, b):
        self.p.stdin.write(b); self.p.stdin.flush()
    def _recvn(self, n):
        out = bytearray(); p = self.p.stdout
        while len(out) < n:
            chunk = p.read(n - len(out))
            if not chunk: raise EOFError("driver %s closed" % self.exe)
            out += chunk
        return bytes(out)
    def enc(self, fmt, flags, w, h, raw, cs=0):
        fn = FMT[fmt] if isinstance(fmt, str) else fmt
        self._send(struct.pack("<cIIIIIQ", b"E", fn, flags, w, h, cs, len(raw)) + raw)
        ret, osz, has = struct.unpack("<iQI", self._recvn(16))
        data = self._recvn(osz) if ret == 0 else None
        return ret, data, osz, has
    def dec(self, stream, outfmt=KEEP):
        of = KEEP if outfmt == "keep" else (FMT[outfmt] if isinstance(outfmt, str) else outfmt)
        self._send(struct.pack("<cQ", b"D", len(stream)) + stream + struct.pack("<I", of))
        head = self._recvn(36)
        ret, w, h, fmt, cs, flags, nonnull, rl = struct.unpack("<iIIIIIIQ", head)
        data = self._recvn(rl) if ret == 0 else None
        return ret, {"width": w, "height": h, "format": fmt, "colorspace": cs, "flags": flags}, data, nonnull
    def hdr(self, stream):
        self._send(struct.pack("<cQ", b"H", len(stream)) + stream)
        ret, w, h, fmt, flags, hs = struct.unpack("<iIIIIQ", self._recvn(28))
        return ret, {"width": w, "height": h, "format": fmt, "flags": flags, "header_size": hs}
    def arg(self, k):
        self._send(struct.pack("<cI", b"A", k))
        ret, osz, so, out = struct.unpack("<iQII", self._recvn(20))
        return ret, osz, so, out
    def stats(self):
        self._send(b"S")
        a = struct.unpack("<" + "Q" * 96, self._recvn(8 * 96))
        return list(a)
    def reset_stats(self):
        self._send(b"Z")
    def close(self):
        try:
            self._send(b"Q"); self.p.wait(timeout=10)
        except Exception:
            self.p.kill()
        for s in (self.p.stdin, self.p.stdout):
            try: s.close()
            except Exception: pass
    def __enter__(self): return self
    def __exit__(self, *a): self.close()

# ------------------------- raw generators -------------------------

def _randbytes(rng, n):
    return rng.randbytes(n)

def gen_rgb(fmt, w, h, pat, seed):
    ch = 3 if fmt == "rgb" else 4
    rng = random.Random(seed * 7919 + 101)
    rowb = w * ch
    out = bytearray()
    if pat == "rand":
        return bytearray(rng.randbytes(rowb * h))
    if pat == "zero":
        return bytearray(rowb * h)
    if pat == "const":
        v = [(seed * 37 + 11) & 255, (seed * 53 + 77) & 255, (seed * 97 + 29) & 255] + ([(seed * 13 + 201) & 255] if ch == 4 else [])
        return bytearray(bytes(v) * (w * h))
    if pat == "edge":
        vals = [0, 1, 2, 3, 4, 126, 127, 128, 129, 130, 131, 252, 253, 254, 255]
        return bytearray(rng.choice(vals) for _ in range(rowb * h))
    if pat == "gradient":
        return bytearray(((x * 37 + seed * 11 + y * 13 + (x // 8) * 5) & 255) for y in range(h) for x in range(rowb))
    if pat == "palette":
        k = rng.choice([2, 3, 5, 9, 17, 65, 257])
        pal = []
        for i in range(k):
            if ch == 4:
                pal.append(bytes([rng.randrange(256), rng.randrange(256), rng.randrange(256), rng.choice([0, 1, 64, 127, 128, 254, 255, rng.randrange(256)])]))
            else:
                pal.append(bytes([rng.randrange(256), rng.randrange(256), rng.randrange(256)]))
        return bytearray(pal[(i // rng.choice([1, 1, 2, 4, 8, 64])) % k] if i < 0 else b"" for i in [] ) if False else bytearray(b"".join(pal[(x * 7 + y * 3 + (x // 5)) % k] for y in range(h) for x in range(w)))
    if pat == "alpha":
        out = bytearray()
        r = rng.randrange(256); g = rng.randrange(256); b = rng.randrange(256); a = rng.randrange(256)
        for y in range(h):
            for x in range(w):
                k = (x + y * 3) % 11
                if ch == 4:
                    if k == 0: r = rng.randrange(256)
                    if k == 1: g = rng.randrange(256)
                    if k == 2: b = rng.randrange(256)
                    if k == 3: a = rng.choice([0, 1, 2, 128, 254, 255])
                    elif k == 4: a = (a + 1) & 255
                    elif k == 5: a = (a + 127) & 255
                    elif k == 6: a = 255
                    out += bytes([r, g, b, a])
                else:
                    if k == 0: r = (r + rng.choice([-2,-1,1,2])) & 255
                    if k == 1: g = (g + rng.choice([-2,-1,1,2])) & 255
                    if k == 2: b = (b + rng.choice([-2,-1,1,2])) & 255
                    if k == 3: r = rng.randrange(256); g = rng.randrange(256); b = rng.randrange(256)
                    out += bytes([r, g, b])
        return out
    if pat == "small_delta":
        out = bytearray()
        r = rng.randrange(256); g = rng.randrange(256); b = rng.randrange(256); a = rng.choice([0, 64, 255, rng.randrange(256)])
        for i in range(w * h):
            r = (r + rng.choice([-2,-1,0,0,1,2])) & 255
            g = (g + rng.choice([-2,-1,0,0,1,2])) & 255
            b = (b + rng.choice([-2,-1,0,0,1,2])) & 255
            if ch == 4:
                a = (a + rng.choice([0,0,0,0,1,2,-1,31,-31])) & 255
                out += bytes([r, g, b, a])
            else:
                out += bytes([r, g, b])
        return out
    if pat == "rowrepeat":
        for y in range(h):
            if y == 0 or y % 3 == 0 or (y % 5 == 4):
                row = bytearray()
                if y % 2 == 0:
                    for x in range(w):
                        if x % 16 < 8:
                            row += bytes([(x * 13 + y * 29 + seed) & 255, (x * 3 + y * 7) & 255, (x * 5 + y * 11 + 9) & 255] + ([ (x*3 + y*5 + 255) & 255 ] if ch == 4 else []))
                        else:
                            q = rng.randrange(256); row += bytes([q, (q * 7) & 255, (q * 13 + 3) & 255] + ([ (q*5+17)&255 ] if ch == 4 else []))
                else:
                    row = bytearray(rng.randrange(256) for _ in range(rowb))
            else:
                # copy a previous row for some width region, randomize elsewhere
                prev = out[-rowb:]
                row = bytearray(prev)
                if y % 2 == 1:
                    for x in range(min(w, 12)):
                        for c in range(ch): row[x * ch + c] = (row[x * ch + c] + 1) & 255
            out += row
        return out
    if pat == "runs":
        out = bytearray()
        # groups of identical pixels of selected lengths, multiple distinct colors
        lens = [1, 2, 7, 8, 9, 15, 16, 17, 31, 32, 63, 64, 65, 127, 128, 199, 255, 256, 257, 511, 512, 1000, 2047, 2048, 2049]
        total = w * h; i = 0; c = 0
        while i < total:
            n = min(rng.choice(lens), total - i)
            if c % 3 == 0:
                px = [rng.randrange(256) for _ in range(ch)]
            elif c % 3 == 1:
                px = [0, 0, 0] + ([255] if ch == 4 else [])
            else:
                px = [255, 0, 0] + ([0] if ch == 4 else [])
            out += bytes(px) * n
            i += n; c += 1
        return out
    if pat == "mixed8":
        out = bytearray()
        for y in range(h):
            # row seed options
            prevrow = out[-rowb:] if y > 0 else None
            x = 0
            while x < w:
                n = min(8, w - x)
                kind = rng.randrange(8)
                if kind == 0 and prevrow is not None:
                    seg = prevrow[x*ch:(x+n)*ch]
                elif kind == 1:
                    base = [rng.randrange(256) for _ in range(ch)]
                    seg = bytes(base) * n
                elif kind in (2, 3):
                    br = rng.randrange(256); bg = rng.randrange(256); bb = rng.randrange(256); ba = rng.choice([0,128,255])
                    seg = bytearray()
                    cr, cg, cb, ca = br, bg, bb, ba
                    for _ in range(n):
                        cr = (cr + rng.choice([-2,-1,0,1,2])) & 255; cg = (cg + rng.choice([-2,-1,0,1,2])) & 255; cb = (cb + rng.choice([-2,-1,0,1,2])) & 255
                        if ch == 4: ca = (ca + rng.choice([0,0,1,-1,127])) & 255
                        seg += bytes([cr, cg, cb] + ([ca] if ch == 4 else []))
                    seg = bytes(seg)
                else:
                    seg = bytes(rng.randrange(256) for _ in range(n * ch))
                out += seg
                x += n
        return out
    raise ValueError(pat)

def gen_yuv(fmt, w, h, pat, seed):
    rng = random.Random(seed * 6151 + 303)
    cw, chh = (w + 1) // 2, (h + 1) // 2
    planes = [(w, h), (cw, chh), (cw, chh)] + ([(w, h)] if fmt == "yuva" else [])
    out = bytearray()
    for pi, (pw, ph) in enumerate(planes):
        r2 = random.Random(seed * 100 + pi * 17 + 7)
        if pat == "rand":
            out += rng.randbytes(pw * ph); continue
        if pat == "zero":
            out += bytes(pw * ph); continue
        if pat == "const":
            out += bytes([(seed * 17 + pi * 41 + 77) & 255]) * (pw * ph); continue
        prev = None
        for y in range(ph):
            if pat == "gradient":
                row = bytes(((x * 37 + seed * 11 + pi * 53 + y * 13) & 255) for x in range(pw))
            elif pat == "edge":
                vals = [0, 1, 2, 3, 4, 125, 126, 127, 128, 129, 130, 251, 252, 253, 254, 255]
                row = bytes(r2.choice(vals) for _ in range(pw))
            elif pat == "rows":
                k = r2.randrange(8)
                if y > 0 and k == 0:
                    row = prev
                elif k in (1, 2):
                    row = bytes([r2.randrange(256)]) * pw
                elif k == 3 and prev is not None:
                    row = bytes((prev[x] + r2.choice([-1, 0, 1, 2, -2])) & 255 for x in range(pw))
                else:
                    row = bytes(r2.randrange(256) for _ in range(pw))
            elif pat == "sparse":
                # mostly zero residuals after first row, occasional nonzero jumps
                if y == 0:
                    row = bytes(r2.choice([0, 0, 1, 2, 3, 250, 255, r2.randrange(256)]) for _ in range(pw))
                else:
                    src = prev
                    if r2.random() < 0.15:
                        src = bytes(r2.randrange(256) for _ in range(pw))
                    row = bytearray(src)
                    for _ in range(max(1, pw // r2.choice([4, 8, 16, 32, 64]))):
                        x = r2.randrange(pw)
                        d = r2.choice([1, -1, 2, -2, 3, -3, 4, -4, 8, -8, 16, -16, 32, -32, 64, 127, -128])
                        row[x] = (row[x] + d) & 255
                    row = bytes(row)
            elif pat == "rowsmix":
                k = r2.randrange(16)
                if y > 0 and k < 5:
                    row = prev
                elif k < 9:
                    v = r2.choice([0, 1, 2, 254, 255, r2.randrange(256)])
                    row = bytes([v]) * pw
                elif k < 13 and prev is not None:
                    row = bytes(prev)
                    if pw:
                        x = r2.randrange(pw); row = row[:x] + bytes([(row[x] + 1) & 255]) + row[x+1:]
                else:
                    row = bytes(r2.choice([0, 1, 2, 3, 4, 250, 251, 252, 253, 254, 255]) for _ in range(pw))
            elif pat == "checker":
                row = bytes(((x + y) & 1) * 255 for x in range(pw))
            elif pat == "smallrand":
                row = bytes(r2.choice([0, 0, 0, 1, 1, 2, 3, 254, 255]) for _ in range(pw))
            else:
                raise ValueError(pat)
            out += row; prev = row
    return out

def gen(fmt, w, h, pat, seed):
    if fmt in ("rgb", "rgba"): return gen_rgb(fmt, w, h, pat, seed)
    return gen_yuv(fmt, w, h, pat, seed)
