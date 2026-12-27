"""Independent Python builders for hand-crafted legal QNC2 payloads.

These implement the bit syntax from the round-12 specification/old 873
reference in Python (not calling either C decoder to form expectations).
They deliberately produce non-encoder-canonical streams too (zero-width GW,
mask=0, arbitrary index/REF17/INDEX2 codes, zero-runs, gap8 blocks, gamma
boundaries) to exercise decoder paths beyond encoder choices.
"""
import random
import verifylib as V

WTAB = [0, 2, 3, 4, 5, 6, 7, 8]
M32 = 0xFFFFFFFF

def unzz(u):
    return -((u >> 1) + 1) if (u & 3) == 3 or (u & 1) else (u >> 1)

def unzz2(u):
    return -((u >> 1) + 1) if (u & 1) else (u >> 1)

class QoiState:
    def __init__(self, ch):
        self.ch = ch
        self.color = [0] * 64 if ch == 4 else [0xFFFFFFFF] * 64
        self.tab2 = [0] * 256
        self.hint = [0] * 64
        self.prev = 0x000000FF if ch == 4 else 0

    def hashv(self, r, g, b, a):
        return (3 * r + 5 * g + 7 * b + 11 * a) & 63

    def slot(self, v):
        if self.ch == 4:
            return self.hashv((v >> 24) & 255, (v >> 16) & 255, (v >> 8) & 255, v & 255)
        return self.hashv((v >> 16) & 255, (v >> 8) & 255, v & 255, 255)

    def pack(self, r, g, b, a=255):
        if self.ch == 4:
            return ((r & 255) << 24) | ((g & 255) << 16) | ((b & 255) << 8) | (a & 255)
        return ((r & 255) << 16) | ((g & 255) << 8) | (b & 255)

    def unpack(self, v):
        if self.ch == 4:
            return ((v >> 24) & 255, (v >> 16) & 255, (v >> 8) & 255, v & 255)
        return ((v >> 16) & 255, (v >> 8) & 255, v & 255, 255)

    def note(self, v):
        if v == self.prev:
            return
        if self.ch == 4:
            r, g, b, a = self.unpack(v)
            k = self.hashv(r, g, b, a)
            self.tab2[((v * 2654435761) & M32) >> 24] = v
            self.color[k] = v
            self.hint[self.hashv(r, g, b, 0)] = k
        else:
            self.color[self.slot(v)] = v
        self.prev = v

    def prev_bytes(self):
        if self.ch == 4:
            v = self.prev
            return bytes([(v >> 24) & 255, (v >> 16) & 255, (v >> 8) & 255, v & 255])
        v = self.prev
        return bytes([(v >> 16) & 255, (v >> 8) & 255, v & 255])

    def gpix_emit(self, bw, desc):
        ch = self.ch
        kind = desc[0]
        pv = self.prev
        pr, pg, pb, pa = self.unpack(pv)
        if kind == "index":
            idx = desc[1]
            b = idx
            bw.put(b, 8)
            v = self.color[idx]
            if ch == 3 and v == 0xFFFFFFFF:
                raise ValueError("invalid RGB INDEX slot")
            r, g, bl, a = self.unpack(v)
        elif kind == "diff":
            dr, dg, db = desc[1:4]
            assert -2 <= dr <= 1 and -2 <= dg <= 1 and -2 <= db <= 1
            b = 0x40 | ((dr + 2) << 4) | ((dg + 2) << 2) | (db + 2)
            bw.put(b, 8)
            r = (pr + dr) & 255; g = (pg + dg) & 255; bl = (pb + db) & 255; a = pa
        elif kind == "luma":
            dg, d1, d2 = desc[1:4]
            assert -32 <= dg <= 31 and -8 <= d1 <= 7 and -8 <= d2 <= 7
            b = 0x80 | (dg + 32); t = ((d1 + 8) << 4) | (d2 + 8)
            bw.put(b, 8); bw.put(t, 8)
            r = (pr + dg + d1) & 255; g = (pg + dg) & 255; bl = (pb + dg + d2) & 255; a = pa
        elif kind == "rgb":
            assert ch == 4 or True
            r, g, bl = desc[1:4]
            bw.put(0xFE, 8); bw.put(r, 8); bw.put(g, 8); bw.put(bl, 8)
            a = pa
        elif kind == "rgba":
            assert ch == 4
            r, g, bl, a = desc[1:5]
            bw.put(0xFF, 8); bw.put(r, 8); bw.put(g, 8); bw.put(bl, 8); bw.put(a, 8)
        elif kind == "ref17":
            assert ch == 4
            slot, aa = desc[1], desc[2]
            assert 0 <= slot < 64
            b = 0xC0 | (slot & 31); hi = slot >> 5
            bw.put(b, 8); bw.put(hi, 1); bw.put(aa, 8)
            v0 = self.color[slot]
            r = (v0 >> 24) & 255; g = (v0 >> 16) & 255; bl = (v0 >> 8) & 255; a = aa
        elif kind == "index2":
            assert ch == 4
            idx = desc[1]
            assert 0 <= idx < 256
            v0 = self.tab2[idx]
            assert idx == (((v0 * 2654435761) & M32) >> 24), ("illegal index2", idx, v0)
            b = 0xE0 | (idx & 15); hi = idx >> 4
            bw.put(b, 8); bw.put(hi, 4)
            r = (v0 >> 24) & 255; g = (v0 >> 16) & 255; bl = (v0 >> 8) & 255; a = v0 & 255
        else:
            raise ValueError(kind)
        v = self.pack(r, g, bl, a)
        if ch == 4 and v != self.prev:
            self.tab2[((v * 2654435761) & M32) >> 24] = v
        self.color[self.slot(v)] = v
        self.prev = v
        return self.prev_bytes()

def valid_index2(st):
    return [i for i in range(256) if i == (((st.tab2[i] * 2654435761) & M32) >> 24)]

def rand_gpix(rng, st, force=None):
    ch = st.ch
    kinds = ["index", "diff", "luma", "rgb"] + (["rgba", "ref17", "index2"] if ch == 4 else [])
    if force is not None:
        kind = force
    else:
        kind = rng.choice(kinds)
    if kind == "index":
        if ch == 4:
            idx = rng.choice([0, 0, 1, 63, rng.randrange(64)])
        else:
            vals = [i for i in range(64) if st.color[i] != 0xFFFFFFFF]
            if not vals:
                return rand_gpix(rng, st, "rgb")
            idx = rng.choice(vals)
        return ("index", idx)
    if kind == "diff":
        def d3(): return (rng.randrange(4) - 2) & 255 if False else rng.randint(-2, 1)
        return ("diff", rng.randint(-2, 1), rng.randint(-2, 1), rng.randint(-2, 1))
    if kind == "luma":
        return ("luma", rng.randint(-32, 31), rng.randint(-8, 7), rng.randint(-8, 7))
    if kind == "rgb":
        return ("rgb", rng.randrange(256), rng.randrange(256), rng.randrange(256))
    if kind == "rgba":
        return ("rgba", rng.randrange(256), rng.randrange(256), rng.randrange(256), rng.choice([0, 1, 64, 127, 128, 254, 255, rng.randrange(256)]))
    if kind == "ref17":
        slot = rng.randrange(64)
        return ("ref17", slot, rng.choice([0, 1, 127, 128, 254, 255, rng.randrange(256)]))
    if kind == "index2":
        vals = valid_index2(st)
        if not vals:
            return rand_gpix(rng, st, "rgba")
        idx = rng.choice(vals)
        return ("index2", idx)
    raise ValueError(kind)

class RgbBuilder:
    def __init__(self, w, h, ch):
        self.w = w; self.h = h; self.ch = ch
        self.bw = V.BitWriter()
        self.st = QoiState(ch)
        self.raw = bytearray()
        self.y = 0; self.x = 0
        self.lv = [0, 0, 0, 0]
        self.hist = (w * ch <= 49152)
        self.prevrow = None
        self.rowstart = 0

    def set_lv(self, px):
        r, g, b = px[0], px[1], px[2]
        a = px[3] if self.ch == 4 else 0
        self.lv = [(r - g) & 255, g, (b - g) & 255, a]

    def begin_row(self):
        assert self.x == self.w if self.y > 0 else self.x == 0
        self.x = 0; self.lv = [0, 0, 0, 0]; self.rowstart = len(self.raw)

    def end_row(self):
        assert self.x == self.w, (self.x, self.w)
        self.prevrow = bytes(self.raw[self.rowstart:self.rowstart + self.w * self.ch])
        self.y += 1; self.x = self.w

    def gw(self, tags, res):
        assert self.x + 8 <= self.w
        bw = self.bw; ch = self.ch
        bw.put(0, 1)
        for j in range(ch): bw.put(tags[j] & 7, 3)
        for k in range(8):
            tv = [0, 0, 0, 0]
            for j in range(ch):
                wd = WTAB[tags[j]]
                if wd:
                    z = res[j][k] & ((1 << wd) - 1)
                    bw.put(z, wd)
                else:
                    z = 0
                tv[j] = (self.lv[j] + unzz2(z)) & 255
                self.lv[j] = tv[j]
            p0 = (tv[0] + tv[1]) & 255; p1 = tv[1]; p2 = (tv[2] + tv[1]) & 255
            if ch == 4: p3 = tv[3]
            self.st.note(self.st.pack(p0, p1, p2, p3 if ch == 4 else 255))
            self.raw += bytes([p0, p1, p2] + ([p3] if ch == 4 else []))
        self.x += 8

    def run(self, count):
        assert 1 <= count <= 256 and self.x + 8 * count <= self.w
        self.bw.put(1, 1); self.bw.put(0, 1); self.bw.put(count - 1, 8)
        px = self.st.prev_bytes()
        self.raw += px * (count * 8)
        self.set_lv(px)
        self.x += count * 8

    def mask(self, mask, descs):
        assert self.x + 8 <= self.w
        assert len(descs) == bin(mask).count("1")
        bw = self.bw
        bw.put(1, 1); bw.put(1, 1); bw.put(0, 1); bw.put(mask & 255, 8)
        it = iter(descs)
        for k in range(8):
            if (mask >> k) & 1:
                px = self.st.gpix_emit(bw, next(it))
            else:
                px = self.st.prev_bytes()
            self.raw += px
        self.set_lv(self.raw[-self.ch:])
        self.x += 8

    def copy(self, force=False):
        assert self.x + 8 <= self.w
        if not (self.y > 0 and self.hist):
            if force: raise ValueError("COPY not legal here")
            return False
        self.bw.put(1, 1); self.bw.put(1, 1); self.bw.put(1, 1)
        seg = self.prevrow[self.x * self.ch:(self.x + 8) * self.ch]
        for k in range(8):
            px = seg[k * self.ch:(k + 1) * self.ch]
            r, g, b = px[0], px[1], px[2]
            a = px[3] if self.ch == 4 else 255
            self.st.note(self.st.pack(r, g, b, a))
            self.raw += px
        self.set_lv(seg[-self.ch:])
        self.x += 8
        return True

    def tail_rgb(self, pixels):
        for (r, g, b) in pixels:
            assert self.x < self.w
            self.bw.put(r, 8); self.bw.put(g, 8); self.bw.put(b, 8)
            self.st.note(self.st.pack(r, g, b, 255))
            self.raw += bytes([r, g, b]); self.x += 1
        self.set_lv(self.raw[-self.ch:])

    def tail_rgba_same(self, count):
        px = self.st.prev_bytes()
        for _ in range(count):
            assert self.x < self.w
            self.bw.put(1, 1)
            self.raw += px; self.x += 1

    def tail_rgba_changed(self, desc):
        assert self.x < self.w
        self.bw.put(0, 1)
        px = self.st.gpix_emit(self.bw, desc)
        self.raw += px; self.x += 1

    def finish(self):
        assert self.y == self.h and self.x == self.w
        payload = self.bw.bytes()
        bits = self.bw.n
        assert (bits + 7) // 8 == len(payload)
        lf = V.LF["rgb"] if self.ch == 3 else V.LF["rgba"]
        return V.qnc2_wrap(lf, self.w, self.h, payload, bits), bytes(self.raw)

class YuvBuilder:
    def __init__(self, fmt, w, h):
        assert fmt in ("i420", "yuva")
        self.fmt = fmt; self.w = w; self.h = h
        self.cw = (w + 1) // 2; self.chh = (h + 1) // 2
        self.planes = [(w, h), (self.cw, self.chh), (self.cw, self.chh)] + ([(w, h)] if fmt == "yuva" else [])
        self.rowrun = (fmt == "yuva")
        self.gap8 = self.rowrun
        self.bw = V.BitWriter()
        self.raw = bytearray()

    def encode_u(self, tag, u):
        bw = self.bw
        if tag < 8:
            wd = WTAB[tag]
            assert 0 <= u < (1 << wd) if wd else u == 0, (tag, u)
            if wd: bw.put(u, wd)
        elif tag < 14:
            k = tag - 8
            assert 0 <= u <= 255
            q = u >> k; low = u & ((1 << k) - 1)
            bw.put(0, q); bw.put(1, 1)
            if k: bw.put(low, k)
        elif tag == 14:
            assert 0 <= u <= 255
            if u < 4:
                bw.put(0, u); bw.put(1, 1)
            else:
                bw.put(0, 4); bw.put(u, 8)
        else:
            raise ValueError(tag)

    def random_us(self, rng, tag, n):
        if tag < 8:
            wd = WTAB[tag]; mx = (1 << wd) - 1
            if mx == 0: return [0] * n
            return [rng.choice([0, 1, mx, mx // 2, rng.randint(0, mx)]) & mx for _ in range(n)]
        return [rng.choice([0, 1, 2, 3, 4, 5, 127, 128, 254, 255, rng.randint(0, 255)]) for _ in range(n)]

    def row_syntax(self, pw, up, rng, gap8, forced_tag=None):
        bw = self.bw
        cur = [0] * pw
        x = 0
        while x < pw:
            remaining = pw - x
            n = 16 if remaining >= 16 else remaining
            kinds = []
            if n == 16: kinds += ["zrun", "zrun"]
            if up is not None: kinds += ["up", "up", "up"]
            kinds += ["left", "left", "left", "left"]
            if gap8 and up is not None: kinds += ["gap", "gap"]
            choice = rng.choice(kinds)
            if choice == "zrun":
                maxcnt = remaining // 16
                cnt = 1 if maxcnt == 1 else rng.choice([1, 1, maxcnt, rng.randint(1, maxcnt)])
                bw.put(15, 4); bw.put(0, 1); bw.put(cnt - 1, 8)
                pv = cur[x - 1] if x else 0
                for i in range(cnt * 16): cur[x + i] = pv
                x += cnt * 16
                continue
            if choice == "gap":
                bw.put(15, 4); bw.put(1, 1); bw.put(15, 4)
                pred = rng.randint(0, 1)
                bw.put(pred, 1)
                i = 0
                pv = 0 if pred else (cur[x - 1] if x else 0)
                while i < n:
                    rem = n - i
                    z = rem if rng.random() < 0.3 else rng.randint(0, rem - 1)
                    bw.gamma(z + 1)
                    if pred:
                        for j in range(z): cur[x + i + j] = up[x + i + j]
                    else:
                        for j in range(z): cur[x + i + j] = pv
                    i += z
                    if i == n: break
                    u = rng.choice([1, 2, 3, 4, 5, 127, 128, 254, 255, rng.randint(1, 255)])
                    bw.put(u, 8)
                    p = up[x + i] if pred else pv
                    cur[x + i] = (p + unzz2(u)) & 255
                    pv = cur[x + i]
                    i += 1
                x += n
                continue
            if choice == "up":
                bt = rng.randint(0, 14)
                bw.put(15, 4); bw.put(1, 1); bw.put(bt, 4)
                us = self.random_us(rng, bt, n)
                for i, u in enumerate(us):
                    self.encode_u(bt, u)
                    cur[x + i] = (up[x + i] + unzz2(u)) & 255
                x += n
                continue
            tag = rng.randint(0, 14) if forced_tag is None else forced_tag
            bw.put(tag, 4)
            us = self.random_us(rng, tag, n)
            prev = cur[x - 1] if x else 0
            for i, u in enumerate(us):
                self.encode_u(tag, u)
                prev = (prev + unzz2(u)) & 255
                cur[x + i] = prev
            x += n
        return cur

    def stream_tokens(self, rng, mode="random"):
        """Drain the full plane structure. Returns (stream, expected_raw)."""
        for pi, (pw, ph) in enumerate(self.planes):
            rows = []
            y = 0
            while y < ph:
                up = rows[y - 1] if y > 0 else None
                if not self.rowrun:
                    if y > 0 and rng.random() < 0.3:
                        self.bw.put(1, 1)
                        rows.append(up[:]); y += 1; continue
                    if y > 0: self.bw.put(0, 1)
                    cur = self.row_syntax(pw, up, rng, gap8=False)
                    rows.append(cur); y += 1
                else:
                    r = rng.random()
                    if r < 0.18 and y > 0:
                        mx = ph - y
                        n = rng.choice([1, 1, min(2, mx), min(3, mx), rng.randint(1, mx)])
                        self.bw.put(1, 1); self.bw.put(0, 1); self.bw.gamma(n)
                        base = rows[y - 1]
                        rows.extend([base[:]] * n); y += n; continue
                    if r < 0.36:
                        mx = ph - y
                        n = rng.choice([1, 1, min(2, mx), min(3, mx), rng.randint(1, mx)])
                        v = rng.choice([0, 1, 2, 3, 127, 128, 254, 255, rng.randrange(256)])
                        self.bw.put(1, 1); self.bw.put(1, 1); self.bw.put(v, 8); self.bw.gamma(n)
                        rows.extend([[v] * pw for _ in range(n)]); y += n; continue
                    self.bw.put(0, 1)
                    cur = self.row_syntax(pw, up, rng, gap8=True)
                    rows.append(cur); y += 1
            for row in rows:
                self.raw += bytes(row)
        payload = self.bw.bytes()
        bits = self.bw.n
        assert (bits + 7) // 8 == len(payload)
        assert len(self.raw) == V.raw_len(self.fmt, self.w, self.h), (len(self.raw), V.raw_len(self.fmt, self.w, self.h))
        return V.qnc2_wrap(V.LF[self.fmt], self.w, self.h, payload, bits), bytes(self.raw)
