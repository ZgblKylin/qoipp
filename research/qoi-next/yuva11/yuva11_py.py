"""Independent pure-Python decoder for QNC2 YUVA profiles 0x05/0x0D/0x15.

Bit-exact per research/qoi-next/yuva11/FORMAT.md. Standard library only.
Used for independent audit of all actual round-11 streams (framing, padding,
CRC, decode-back and gap8 block attribution). The C++ encoder/decoder is the
reference implementation.
"""
import struct
import zlib

MAGIC = b"QNC2"
LEGACY = (b"QNC1", b"QNRG", b"QNRY", b"QNY8", b"QNY9", b"QNA9", b"QNXT")
FLAG_YUVA10 = 0x05
FLAG_ROWRUN = 0x0D
FLAG_GAP8 = 0x15
VALID_FLAGS = {0x00, 0x04, 0x01, FLAG_YUVA10, FLAG_ROWRUN, FLAG_GAP8}
SUPPORTED_FLAGS = {FLAG_YUVA10, FLAG_ROWRUN, FLAG_GAP8}
WIDTHS = (0, 2, 3, 4, 5, 6, 7, 8)
UNZIG = tuple((u >> 1) ^ -(u & 1) for u in range(256))
MASKS = tuple((1 << n) - 1 for n in range(33))


class DecodeError(Exception):
    def __init__(self, code, msg=""):
        super().__init__(code + (": " + msg if msg else ""))
        self.code = code
        self.msg = msg


def crc32(data):
    return zlib.crc32(data) & 0xFFFFFFFF


def _read_uleb(data, off, limit=65536):
    val = 0
    for i in range(3):
        if off + i >= len(data):
            raise DecodeError("ERR_TRUNCATED", "uleb")
        b = data[off + i]
        val |= (b & 0x7F) << (7 * i)
        if (b & 0x80) == 0:
            if i > 0 and b == 0:
                raise DecodeError("ERR_GRAMMAR", "overlong uleb")
            if val > limit:
                raise DecodeError("ERR_LIMIT", "dimension")
            return val, i + 1
    raise DecodeError("ERR_LIMIT", "uleb too long")


def parse_header(stream):
    n = len(stream)
    if n < 4:
        raise DecodeError("ERR_TRUNCATED", "magic")
    magic = bytes(stream[:4])
    if magic in LEGACY:
        raise DecodeError("ERR_LEGACY", "legacy magic")
    if magic != MAGIC:
        raise DecodeError("ERR_MAGIC", "magic")
    if n < 5:
        raise DecodeError("ERR_TRUNCATED", "flags")
    f = stream[4]
    if f not in VALID_FLAGS:
        raise DecodeError("ERR_FLAGS", "layoutflags")
    if f not in SUPPORTED_FLAGS:
        raise DecodeError("ERR_UNSUPPORTED", "profile")
    w, uw = _read_uleb(stream, 5)
    h, uh = _read_uleb(stream, 5 + uw)
    if w == 0 or h == 0:
        raise DecodeError("ERR_DIMENSIONS", "zero")
    cw = (w + 1) // 2
    ch = (h + 1) // 2
    wh = w * h
    raw_bytes = wh + 2 * cw * ch + wh
    if raw_bytes > 0xFFFFFFFF:
        raise DecodeError("ERR_LIMIT", "raw bytes")
    return w, h, f, 5 + uw + uh, raw_bytes


class BitReader:
    __slots__ = ("data", "pos", "total")

    def __init__(self, data):
        self.data = data
        self.pos = 0
        self.total = len(data) * 8

    def get(self, n):
        if n == 0:
            return 0
        pos = self.pos
        if pos + n > self.total:
            raise DecodeError("ERR_TRUNCATED", "payload bits")
        b = pos >> 3
        v = int.from_bytes(self.data[b:b + 4], "little") >> (pos & 7)
        self.pos = pos + n
        return v & MASKS[n]


def read_gamma(br):
    get = br.get
    k = 0
    while get(1) == 0:
        k += 1
        if k > 16:
            raise DecodeError("ERR_RUN", "overlong gamma")
    r = 0
    for _ in range(k):
        r = (r << 1) | get(1)
    return (1 << k) | r


def _decode_gh(br, tag, row, above, x, n):
    get = br.get
    if tag < 0 or tag > 14:
        raise DecodeError("ERR_GRAMMAR", "bad GH tag")
    unzig = UNZIG
    if tag < 8:
        w = WIDTHS[tag]
        if above is None:
            prev = 0 if x == 0 else row[x - 1]
            if w == 0:
                row[x:x + n] = bytes([prev]) * n
            else:
                for i in range(n):
                    prev = (prev + unzig[get(w)]) & 255
                    row[x + i] = prev
        else:
            if w == 0:
                row[x:x + n] = above[x:x + n]
            else:
                for i in range(n):
                    row[x + i] = (above[x + i] + unzig[get(w)]) & 255
    elif tag < 14:
        k = tag - 8
        if above is None:
            prev = 0 if x == 0 else row[x - 1]
        for i in range(n):
            q = 0
            while get(1) == 0:
                q += 1
                if q > 255:
                    raise DecodeError("ERR_BITS", "overlong rice unary")
            rem = get(k) if k else 0
            u = (q << k) | rem
            if u > 255:
                raise DecodeError("ERR_BITS", "rice u")
            d = unzig[u]
            if above is None:
                prev = (prev + d) & 255
                row[x + i] = prev
            else:
                row[x + i] = (above[x + i] + d) & 255
    else:
        if above is None:
            prev = 0 if x == 0 else row[x - 1]
        for i in range(n):
            u = 0
            got = False
            for j in range(4):
                if get(1):
                    u = j
                    got = True
                    break
            if not got:
                u = get(8)
                if u < 4:
                    raise DecodeError("ERR_GRAMMAR", "noncanonical tag14")
            d = unzig[u]
            if above is None:
                prev = (prev + d) & 255
                row[x + i] = prev
            else:
                row[x + i] = (above[x + i] + d) & 255


def _decode_gap8(br, row, above, x, n, stat):
    get = br.get
    unzig = UNZIG
    if above is None:
        prev = 0 if x == 0 else row[x - 1]
    pos = 0
    while pos < n:
        gn = read_gamma(br)
        if gn == 0:
            raise DecodeError("ERR_RUN", "gamma zero")
        gap = gn - 1
        if gap > n - pos:
            raise DecodeError("ERR_RUN", "gap crosses block")
        if gap:
            if above is None:
                row[x + pos:x + pos + gap] = bytes([prev]) * gap
            else:
                row[x + pos:x + pos + gap] = above[x + pos:x + pos + gap]
            pos += gap
        if pos == n:
            break
        u = get(8)
        if u == 0:
            raise DecodeError("ERR_GRAMMAR", "zero gap8 value")
        if stat is not None:
            stat["gap8_nonzero_samples"] += 1
        d = unzig[u]
        if above is None:
            prev = (prev + d) & 255
            row[x + pos] = prev
        else:
            row[x + pos] = (above[x + pos] + d) & 255
        pos += 1


def _decode_coded_row(br, row, above, pw, y, gap8, stat):
    get = br.get
    full = pw // 16
    bi = 0
    while bi < full:
        x = bi * 16
        tag = get(4)
        if tag == 15:
            ext = get(1)
            if ext == 0:
                count = get(8) + 1
                if count > full - bi:
                    raise DecodeError("ERR_RUN", "RUN crosses row")
                prev = 0 if x == 0 else row[x - 1]
                fill = bytes([prev]) * 16
                for r in range(count):
                    row[(bi + r) * 16:(bi + r + 1) * 16] = fill
                bi += count
                continue
            if gap8:
                inner = get(4)
                if inner == 15:
                    pred = get(1)
                    if pred == 1 and y == 0:
                        raise DecodeError("ERR_PREFIX", "first-row UP gap8")
                    up = pred == 1
                    if stat is not None:
                        stat["gap8_blocks"] += 1
                        stat["gap8_full_blocks"] += 1
                        stat["gap8_up_blocks" if up else "gap8_left_blocks"] += 1
                    _decode_gap8(br, row, above if up else None, x, 16, stat)
                    bi += 1
                    continue
                if y == 0:
                    raise DecodeError("ERR_PREFIX", "UP on first row")
                _decode_gh(br, inner, row, above, x, 16)
                bi += 1
                continue
            if y == 0:
                raise DecodeError("ERR_PREFIX", "UP on first row")
            bt = get(4)
            if bt == 15:
                raise DecodeError("ERR_GRAMMAR", "nested tag15")
            _decode_gh(br, bt, row, above, x, 16)
            bi += 1
            continue
        _decode_gh(br, tag, row, None, x, 16)
        bi += 1
    x = full * 16
    n = pw - x
    if n:
        tag = get(4)
        if tag == 15:
            ext = get(1)
            if ext == 0:
                raise DecodeError("ERR_RUN", "RUN into short tail")
            if gap8:
                inner = get(4)
                if inner == 15:
                    pred = get(1)
                    if pred == 1 and y == 0:
                        raise DecodeError("ERR_PREFIX", "first-row UP gap8 tail")
                    up = pred == 1
                    if stat is not None:
                        stat["gap8_blocks"] += 1
                        stat["gap8_tail_blocks"] += 1
                        stat["gap8_up_blocks" if up else "gap8_left_blocks"] += 1
                    _decode_gap8(br, row, above if up else None, x, n, stat)
                    return
                if y == 0:
                    raise DecodeError("ERR_PREFIX", "UP on first row tail")
                _decode_gh(br, inner, row, above, x, n)
                return
            if y == 0:
                raise DecodeError("ERR_PREFIX", "UP on first row tail")
            bt = get(4)
            if bt == 15:
                raise DecodeError("ERR_GRAMMAR", "nested tag15 tail")
            _decode_gh(br, bt, row, above, x, n)
        else:
            _decode_gh(br, tag, row, None, x, n)


def decode(stream):
    w, h, f, hdr_bytes, raw_bytes = parse_header(stream)
    cw = (w + 1) // 2
    ch = (h + 1) // 2
    ys = w * h
    cs = cw * ch
    raw = bytearray(raw_bytes)
    offs = (0, ys, ys + cs, ys + 2 * cs)
    pws = (w, cw, cw, w)
    phs = (h, ch, ch, h)
    row_run = f in (FLAG_ROWRUN, FLAG_GAP8)
    gap8 = f == FLAG_GAP8
    payload = bytes(stream[hdr_bytes:len(stream) - 4]) if len(stream) >= hdr_bytes + 4 else b""
    br = BitReader(payload)
    stat = {"gap8_blocks": 0, "gap8_full_blocks": 0, "gap8_tail_blocks": 0,
            "gap8_left_blocks": 0, "gap8_up_blocks": 0, "gap8_nonzero_samples": 0,
            "coded_rows": 0, "const_rows": 0, "repeat_rows": 0,
            "const_runs": 0, "repeat_runs": 0, "plane_bits": []}
    get = br.get
    for c in range(4):
        pw, ph = pws[c], phs[c]
        base = offs[c]
        start_bits = br.pos
        prev = bytearray(pw)
        y = 0
        while y < ph:
            if row_run:
                b0 = get(1)
                if b0:
                    b1 = get(1)
                    if b1 == 0:
                        if y == 0:
                            raise DecodeError("ERR_PREFIX", "REPEAT_RUN on first row")
                        n = read_gamma(br)
                        if n == 0 or n > ph - y:
                            raise DecodeError("ERR_RUN", "REPEAT_RUN count")
                        fill = bytes(prev) * n
                        raw[base + y * pw:base + (y + n) * pw] = fill
                        stat["repeat_runs"] += 1
                        stat["repeat_rows"] += n
                        y += n
                        continue
                    v = get(8)
                    n = read_gamma(br)
                    if n == 0 or n > ph - y:
                        raise DecodeError("ERR_RUN", "CONST_RUN count")
                    fill = bytes([v]) * pw
                    raw[base + y * pw:base + (y + n) * pw] = fill * n
                    prev = bytearray(fill)
                    stat["const_runs"] += 1
                    stat["const_rows"] += n
                    y += n
                    continue
            else:
                if y > 0:
                    if get(1):
                        raw[base + y * pw:base + (y + 1) * pw] = prev
                        y += 1
                        continue
            row = bytearray(pw)
            _decode_coded_row(br, row, prev if y > 0 else None, pw, y, gap8, stat)
            raw[base + y * pw:base + (y + 1) * pw] = row
            prev = row
            stat["coded_rows"] += 1
            y += 1
        stat["plane_bits"].append(br.pos - start_bits)
    p = br.pos
    stat["payload_bits"] = p
    payload_bytes = (p + 7) // 8
    expect = hdr_bytes + payload_bytes + 4
    if expect < len(stream):
        raise DecodeError("ERR_TRAILING", "trailing bytes")
    if expect > len(stream):
        raise DecodeError("ERR_TRUNCATED", "tail")
    if p & 7:
        last = stream[hdr_bytes + payload_bytes - 1]
        if (last >> (p & 7)) != 0:
            raise DecodeError("ERR_PADDING", "nonzero high bits")
    stored = struct.unpack_from("<I", stream, len(stream) - 4)[0]
    if crc32(stream[:hdr_bytes + payload_bytes]) != stored:
        raise DecodeError("ERR_CRC", "full-stream crc")
    return {"w": w, "h": h, "layoutflags": f, "header_bytes": hdr_bytes,
            "payload_bits": p, "payload_bytes": payload_bytes, "raw": bytes(raw),
            "stats": stat}
