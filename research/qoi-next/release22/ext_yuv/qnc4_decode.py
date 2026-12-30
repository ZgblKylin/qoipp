#!/usr/bin/env python3
"""Independent QNC4 v1 (4:2:0/4:2:2 extension) decoder written from QNC4-spec.md.

Public entry points:
    parse_header(data) -> (fmt_flag, W, H)
    decode(data, stats=None) -> raw planar bytes (Y|U|V[|A])
DecodeError.code is MAGIC/TRUNCATED/FLAGS/DIMENSIONS/LIMIT/GRAMMAR/TRAILING.
"""

FMT = {0x01: 'I420', 0x15: 'YUVA420P', 0x41: 'I422', 0x55: 'YUVA422P'}
MAX_DIM = 65535


class DecodeError(Exception):
    def __init__(self, code, detail=''):
        super().__init__(code + (': ' + detail if detail else ''))
        self.code = code
        self.detail = detail


def inc(stats, *path):
    if stats is None:
        return
    d = stats
    for k in path[:-1]:
        d = d.setdefault(k, {})
    k = path[-1]
    d[k] = d.get(k, 0) + 1


def parse_header(data):
    if len(data) < 4:
        raise DecodeError('TRUNCATED', 'header < 4')
    if data[:4] != b'QNC4':
        raise DecodeError('MAGIC')
    if len(data) < 14:
        raise DecodeError('TRUNCATED', 'header < 14')
    if data[5] != 0:
        raise DecodeError('FLAGS', 'hflags')
    fmt = data[4]
    if fmt not in FMT:
        raise DecodeError('FLAGS', 'format')
    W = int.from_bytes(data[6:10], 'little')
    H = int.from_bytes(data[10:14], 'little')
    if W == 0 or H == 0:
        raise DecodeError('DIMENSIONS')
    if W > MAX_DIM or H > MAX_DIM:
        raise DecodeError('LIMIT', 'dimensions')
    return fmt, W, H


def raw_size(fmt, W, H):
    cw = (W + 1) // 2
    if fmt in (0x41, 0x55):
        ch = H
    else:
        ch = (H + 1) // 2
    n = W * H + 2 * cw * ch
    if fmt in (0x15, 0x55):
        n += W * H
    return n


def sign4(v):
    return (v | 0xF0) if (v & 8) else v


def unpack_bits(buf, n, w):
    out = []
    if w == 0:
        return [0] * n
    for i in range(n):
        bit = i * w
        j = bit >> 3
        sh = bit & 7
        v = buf[j] >> sh
        if sh + w > 8:
            v |= buf[j + 1] << (8 - sh)
        out.append(v & ((1 << w) - 1))
    return out


class _Dec:
    def __init__(self, data, fmt, W, H, stats):
        self.data = data
        self.p = 14
        self.end = len(data)
        self.fmt = fmt
        self.W = W
        self.H = H
        self.stats = stats
        self.yuva = fmt in (0x15, 0x55)
        self.sy = 1 if fmt in (0x41, 0x55) else 2
        self.cw = (W + 1) // 2
        self.ch = H if self.sy == 1 else (H + 1) // 2
        self.ngx = (W + 31) // 32
        self.ngy = self.ch
        self.Y = bytearray(W * H)
        self.U = bytearray(self.cw * self.ch)
        self.V = bytearray(self.cw * self.ch)
        self.A = bytearray(W * H) if self.yuva else None

    def read(self, k, what='payload'):
        if self.p + k > self.end:
            raise DecodeError('GRAMMAR', 'truncated ' + what)
        v = self.data[self.p:self.p + k]
        self.p += k
        return v

    # ---- shared residual block (spec section 2) ----
    def residuals(self, tag, n):
        s = self.stats
        inc(s, 'tags', str(tag))
        if tag == 0:
            return [0] * n
        if 1 <= tag <= 8:
            w = tag
            nb = (n * w + 7) // 8
            buf = self.read(nb, 'FIXED')
            codes = unpack_bits(buf, n, w)
            bias = 1 << (w - 1)
            return [(c - bias) & 255 for c in codes]
        if tag == 9:
            b = self.read(1, 'SPARSE1')[0]
            pos, c = b & 15, b >> 4
            if pos >= n:
                raise DecodeError('GRAMMAR', 'SPARSE1 pos >= n')
            d = [0] * n
            d[pos] = sign4(c) & 255
            return d
        if tag == 10 or tag == 11:
            B = (n + 7) // 8
            bmb = self.read(B, 'sparse bitmap')
            bm = int.from_bytes(bmb, 'little')
            if bm == 0 or (bm >> n) != 0:
                raise DecodeError('GRAMMAR', 'sparse bitmap zero or bits beyond n')
            positions = [i for i in range(n) if (bm >> i) & 1]
            d = [0] * n
            if tag == 10:
                nb = (len(positions) + 1) // 2
                buf = self.read(nb, 'SPARSE-SMALL nibbles')
                for k, pos in enumerate(positions):
                    nib = (buf[k // 2] >> (4 * (k % 2))) & 15
                    d[pos] = sign4(nib) & 255
            else:
                buf = self.read(len(positions), 'SPARSE8 bytes')
                for k, pos in enumerate(positions):
                    d[pos] = buf[k]
            return d
        if tag == 12:
            b = self.read(3, 'SPARSE2')
            p0, p1 = b[0] & 15, b[0] >> 4
            if not (p1 > p0 and p1 < n):
                raise DecodeError('GRAMMAR', 'SPARSE2 positions')
            d = [0] * n
            d[p0] = b[1]
            d[p1] = b[2]
            return d
        if tag in (13, 14):
            k = 2 if tag == 13 else 4
            bias = 1 << (k - 1)
            esc = (1 << k) - 1
            nb = (n * k + 7) // 8
            buf = self.read(nb, 'ESCAPE codes')
            codes = unpack_bits(buf, n, k)
            d = [(c - bias) & 255 for c in codes]
            exc = [i for i, c in enumerate(codes) if c == esc]
            eb = self.read(len(exc), 'ESCAPE bytes')
            for i, pos in enumerate(exc):
                d[pos] = eb[i]
            return d
        if tag == 15:
            if n <= 8:
                raise DecodeError('GRAMMAR', 'HALF_FIXED with n <= 8')
            b = self.read(1, 'HALF_FIXED header')[0]
            w0, w1 = b & 15, b >> 4
            if w0 > 8 or w1 > 8:
                raise DecodeError('GRAMMAR', 'HALF_FIXED width > 8')
            buf0 = self.read(w0, 'HALF_FIXED first half')
            nb1 = ((n - 8) * w1 + 7) // 8
            buf1 = self.read(nb1, 'HALF_FIXED second half')
            c0 = unpack_bits(buf0, 8, w0)
            c1 = unpack_bits(buf1, n - 8, w1)
            d = []
            if w0:
                bias = 1 << (w0 - 1)
                d += [(c - bias) & 255 for c in c0]
            else:
                d += [0] * 8
            if w1:
                bias = 1 << (w1 - 1)
                d += [(c - bias) & 255 for c in c1]
            else:
                d += [0] * (n - 8)
            return d
        raise DecodeError('GRAMMAR', 'tag out of range')

    def block(self, buf, off, n, field, prev, up_off, up_buf=None, what='block'):
        """Decode one n-sample block into buf[off:off+n]. n=0: no payload, field ignored."""
        if n == 0:
            return
        pred = field & 1
        tag = field >> 1
        inc(self.stats, 'block_pred', 'UP' if pred else 'LEFT')
        if pred and up_off is None:
            raise DecodeError('GRAMMAR', 'pred=1 without UP row in ' + what)
        d = self.residuals(tag, n)
        if up_buf is None:
            up_buf = buf
        if pred:
            for i in range(n):
                buf[off + i] = (up_buf[up_off + i] + d[i]) & 255
        else:
            v = prev
            for i in range(n):
                v = (v + d[i]) & 255
                buf[off + i] = v

    # ---- group fillers ----
    def fill_yuv(self, kind, gx, gy, y0, rows, x0, pw, xc, nc):
        W, cw = self.W, self.cw
        Y, U, V = self.Y, self.U, self.V
        if kind == 1:  # LEFT row-start values
            v = Y[y0 * W + x0 - 1] if gx > 0 else 0
            Y[y0 * W + x0:y0 * W + x0 + pw] = bytes([v]) * pw
            if rows == 2:
                v1 = Y[(y0 + 1) * W + x0 - 1] if gx > 0 else 0
                Y[(y0 + 1) * W + x0:(y0 + 1) * W + x0 + pw] = bytes([v1]) * pw
            v = U[gy * cw + xc - 1] if gx > 0 else 0
            U[gy * cw + xc:gy * cw + xc + nc] = bytes([v]) * nc
            v = V[gy * cw + xc - 1] if gx > 0 else 0
            V[gy * cw + xc:gy * cw + xc + nc] = bytes([v]) * nc
            if self.yuva:
                A = self.A
                v = A[y0 * W + x0 - 1] if gx > 0 else 0
                A[y0 * W + x0:y0 * W + x0 + pw] = bytes([v]) * pw
                if rows == 2:
                    v1 = A[(y0 + 1) * W + x0 - 1] if gx > 0 else 0
                    A[(y0 + 1) * W + x0:(y0 + 1) * W + x0 + pw] = bytes([v1]) * pw
            return
        if gy == 0:
            raise DecodeError('GRAMMAR', 'UP fill in first group row')
        Y[y0 * W + x0:y0 * W + x0 + pw] = Y[(y0 - 1) * W + x0:(y0 - 1) * W + x0 + pw]
        if rows == 2:
            Y[(y0 + 1) * W + x0:(y0 + 1) * W + x0 + pw] = Y[y0 * W + x0:y0 * W + x0 + pw]
        U[gy * cw + xc:gy * cw + xc + nc] = U[(gy - 1) * cw + xc:(gy - 1) * cw + xc + nc]
        V[gy * cw + xc:gy * cw + xc + nc] = V[(gy - 1) * cw + xc:(gy - 1) * cw + xc + nc]
        if self.yuva:
            A = self.A
            A[y0 * W + x0:y0 * W + x0 + pw] = A[(y0 - 1) * W + x0:(y0 - 1) * W + x0 + pw]
            if rows == 2:
                A[(y0 + 1) * W + x0:(y0 + 1) * W + x0 + pw] = A[y0 * W + x0:y0 * W + x0 + pw]

    def fill_a_left(self, y0, rows, gx, x0, pw):
        W, A = self.W, self.A
        v = A[y0 * W + x0 - 1] if gx > 0 else 0
        A[y0 * W + x0:y0 * W + x0 + pw] = bytes([v]) * pw
        if rows == 2:
            v1 = A[(y0 + 1) * W + x0 - 1] if gx > 0 else 0
            A[(y0 + 1) * W + x0:(y0 + 1) * W + x0 + pw] = bytes([v1]) * pw

    # ---- alpha subheader ----
    def alpha(self, y0, rows, gx, gy, have_up, x0, pw, n0, n1):
        s = self.stats
        W, A, sy = self.W, self.A, self.sy
        a0 = self.read(1, 'A subheader')[0]
        am = a0 & 3
        inc(s, 'a_sub', str(am))
        pa0 = A[y0 * W + x0 - 1] if gx > 0 else 0
        pa1 = A[(y0 + 1) * W + x0 - 1] if (rows == 2 and gx > 0) else 0
        if am == 0:
            if a0 != 0 or not have_up:
                raise DecodeError('GRAMMAR', 'A am=0 requires a0==0 and up row')
            A[y0 * W + x0:y0 * W + x0 + pw] = A[(y0 - 1) * W + x0:(y0 - 1) * W + x0 + pw]
            if rows == 2:
                A[(y0 + 1) * W + x0:(y0 + 1) * W + x0 + pw] = A[y0 * W + x0:y0 * W + x0 + pw]
            return
        if am == 1:
            if a0 != 1:
                raise DecodeError('GRAMMAR', 'A am=1 requires a0==1')
            v = self.read(1, 'A am=1 value')[0]
            A[y0 * W + x0:y0 * W + x0 + pw] = bytes([v]) * pw
            if rows == 2:
                A[(y0 + 1) * W + x0:(y0 + 1) * W + x0 + pw] = bytes([v]) * pw
            return
        if sy == 2:
            if am == 2:
                b1, b2 = self.read(2, 'A am=2 header')
                ah = a0 | (b1 << 8) | (b2 << 16)
                if (ah >> 22) != 0:
                    raise DecodeError('GRAMMAR', 'A am=2 reserved bits 22..23')
                fields = [(ah >> 2) & 31, (ah >> 7) & 31, (ah >> 12) & 31, (ah >> 17) & 31]
            else:  # am == 3
                mask = (a0 >> 2) & 15
                k = bin(mask).count('1')
                if mask == 0 or k > 2:
                    raise DecodeError('GRAMMAR', 'A am=3 mask')
                b1 = self.read(1, 'A am=3 header')[0]
                ah = a0 | (b1 << 8)
                if k == 1 and (ah >> 11) != 0:
                    raise DecodeError('GRAMMAR', 'A am=3 k=1 reserved bits 11..15')
                fields = [0, 0, 0, 0]
                j = 0
                for slot in range(4):
                    if (mask >> slot) & 1:
                        fields[slot] = (ah >> (6 + 5 * j)) & 31
                        j += 1
            # slot geometry (420); LEFT values must be read after earlier slots decode
            for slot in range(4):
                if slot == 0:
                    off, n, prev, up_off = y0 * W + x0, n0, pa0, ((y0 - 1) * W + x0) if have_up else None
                elif slot == 1:
                    off, n = y0 * W + x0 + 16, n1
                    prev = A[y0 * W + x0 + 15] if n1 else 0
                    up_off = ((y0 - 1) * W + x0 + 16) if (have_up and n1) else None
                elif slot == 2:
                    off, n = (y0 + 1) * W + x0, (n0 if rows == 2 else 0)
                    prev = (pa1 if gx > 0 else 0) if rows == 2 else 0
                    up_off = (y0 * W + x0) if (rows == 2 and have_up) else None
                else:
                    off, n = (y0 + 1) * W + x0 + 16, (n1 if (rows == 2 and n1) else 0)
                    prev = A[(y0 + 1) * W + x0 + 15] if (rows == 2 and n1) else 0
                    up_off = (y0 * W + x0 + 16) if (rows == 2 and have_up and n1) else None
                self.block(A, off, n, fields[slot], prev, up_off, A, 'A slot %d' % slot)
            return
        # 4:2:2 alpha
        if am == 2:
            b1 = self.read(1, 'A am=2 header')[0]
            ah = a0 | (b1 << 8)
            if (ah >> 12) != 0:
                raise DecodeError('GRAMMAR', 'A am=2 reserved bits 12..15')
            if n1 == 0 and ((ah >> 7) & 31) != 0:
                raise DecodeError('GRAMMAR', 'A am=2 right field nonzero with n1==0')
            f0, f1 = (ah >> 2) & 31, (ah >> 7) & 31
        else:  # am == 3, one byte only
            slot = (a0 >> 2) & 1
            fld = a0 >> 3
            if slot == 1 and n1 == 0:
                raise DecodeError('GRAMMAR', 'A am=3 slot=1 with n1==0')
            f0, f1 = (fld if slot == 0 else 0), (fld if slot == 1 else 0)
        self.block(A, y0 * W + x0, n0, f0, pa0, ((y0 - 1) * W + x0) if have_up else None, A, 'A slot0')
        self.block(A, y0 * W + x0 + 16, n1, f1, (A[y0 * W + x0 + 15] if n1 else 0),
                   ((y0 - 1) * W + x0 + 16) if (have_up and n1) else None, A, 'A slot1')

    # ---- main group loop ----
    def run(self):
        s = self.stats
        W, H, cw, sy = self.W, self.H, self.cw, self.sy
        Y, U, V, A = self.Y, self.U, self.V, self.A
        run = 0
        run_kind = 0
        for gy in range(self.ngy):
            y0 = gy * sy
            rows = 2 if (sy == 2 and y0 + 1 < H) else 1
            have_up = gy > 0
            for gx in range(self.ngx):
                x0 = gx * 32
                pw = min(32, W - x0)
                n0 = min(pw, 16)
                n1 = max(pw - 16, 0)
                xc = gx * 16
                nc = min(16, cw - xc)
                if run:
                    self.fill_yuv(run_kind, gx, gy, y0, rows, x0, pw, xc, nc)
                    run -= 1
                    continue
                if self.p >= self.end:
                    raise DecodeError('GRAMMAR', 'missing group token')
                tok = self.data[self.p]
                self.p += 1
                kind = tok & 3
                inc(s, 'yuv_kind', str(kind))
                if kind == 1:
                    inc(s, 'run_dir', 'UP' if ((tok >> 2) & 1) else 'LEFT')
                    d = (tok >> 2) & 1
                    cnt5 = tok >> 3
                    if cnt5 == 0:
                        raise DecodeError('GRAMMAR', 'run count 0')
                    if cnt5 == 31:
                        ext = self.read(1, 'run extension')[0]
                        inc(s, 'run_ext', 'YUV')
                        cnt = 31 + ext
                    else:
                        cnt = cnt5
                    run = cnt - 1
                    run_kind = 2 if d else 1
                    self.fill_yuv(run_kind, gx, gy, y0, rows, x0, pw, xc, nc)
                    continue
                if kind == 2:
                    achg = (tok >> 3) & 1
                    yup = (tok >> 4) & 1
                    if tok & 0xE4:
                        raise DecodeError('GRAMMAR', 'short group reserved bits')
                    if achg and not self.yuva:
                        raise DecodeError('GRAMMAR', 'short group achg on non-alpha')
                    if yup and gy == 0:
                        raise DecodeError('GRAMMAR', 'short group yup on first group row')
                    self.fill_yuv(2 if yup else 1, gx, gy, y0, rows, x0, pw, xc, nc)
                    if self.yuva:
                        inc(s, 'short_flags', ('yup' if yup else 'left') + ('+achg' if achg else ''))
                        if achg:
                            self.alpha(y0, rows, gx, gy, have_up, x0, pw, n0, n1)
                        else:
                            self.fill_a_left(y0, rows, gx, x0, pw)
                    continue
                if kind == 3 and not self.yuva:
                    raise DecodeError('GRAMMAR', 'kind 3 on I420')
                if sy == 2:
                    b = self.read(3, 'normal group header')
                    hdr = tok | (b[0] << 8) | (b[1] << 16) | (b[2] << 24)
                    ush = 22
                else:
                    b = self.read(2, 'normal group header')
                    hdr = tok | (b[0] << 8) | (b[1] << 16)
                    if (hdr >> 22) != 0:
                        raise DecodeError('GRAMMAR', '422 header bits 22..23 nonzero')
                    ush = 12
                f0 = (hdr >> 2) & 31
                f1 = (hdr >> 7) & 31
                fy0 = y0 * W + x0
                prev0 = Y[fy0 - 1] if gx > 0 else 0
                up0 = ((y0 - 1) * W + x0) if have_up else None
                self.block(Y, fy0, n0, f0, prev0, up0, Y, 'Y0')
                self.block(Y, fy0 + 16, n1, f1, Y[fy0 + 15] if n1 else 0,
                           ((y0 - 1) * W + x0 + 16) if (have_up and n1) else None, Y, 'Y1')
                if sy == 2:
                    f2 = (hdr >> 12) & 31
                    f3 = (hdr >> 17) & 31
                    if rows == 2:
                        fy1 = (y0 + 1) * W + x0
                        self.block(Y, fy1, n0, f2, Y[fy1 - 1] if gx > 0 else 0,
                                   (y0 * W + x0) if have_up else None, Y, 'Y2')
                        self.block(Y, fy1 + 16, n1, f3, Y[fy1 + 15] if n1 else 0,
                                   (y0 * W + x0 + 16) if (have_up and n1) else None, Y, 'Y3')
                    else:
                        self.block(Y, y0 * W + x0, 0, f2, 0, None, Y, 'Y2')
                        self.block(Y, y0 * W + x0, 0, f3, 0, None, Y, 'Y3')
                fu = (hdr >> ush) & 31
                fv = (hdr >> (ush + 5)) & 31
                o = gy * cw + xc
                self.block(U, o, nc, fu, U[o - 1] if gx > 0 else 0,
                           (o - cw) if have_up else None, U, 'U')
                self.block(V, o, nc, fv, V[o - 1] if gx > 0 else 0,
                           (o - cw) if have_up else None, V, 'V')
                if self.yuva:
                    if kind == 0:
                        self.fill_a_left(y0, rows, gx, x0, pw)
                    else:
                        self.alpha(y0, rows, gx, gy, have_up, x0, pw, n0, n1)
        if run != 0:
            raise DecodeError('GRAMMAR', 'run past image end')
        if self.p != self.end:
            raise DecodeError('TRAILING')
        out = bytes(Y) + bytes(U) + bytes(V)
        if self.yuva:
            out += bytes(self.A)
        return out


def decode(data, stats=None):
    fmt, W, H = parse_header(data)
    return _Dec(data, fmt, W, H, stats).run()