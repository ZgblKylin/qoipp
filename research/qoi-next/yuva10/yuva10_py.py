"""Independent pure-Python reader/decoder for QNA9 v2 (YUVA10).

Bit-exact per research/qoi-next/yuva10/FORMAT.md.  Used only for independent
audit (framing, SHA, decode-back, per-plane bit accounting, block attribution);
the C++ codec is the reference implementation.  Standard library only.
"""

MAGIC = b"QNA9"
VERSION = 2
LAYOUT_YUVA420P = 1
FLAGS = 0x07
WIDTHS = [0, 2, 3, 4, 5, 6, 7, 8]


class DecodeError(Exception):
    pass


def crc32(data):
    import zlib
    return zlib.crc32(data) & 0xFFFFFFFF


class BitReader:
    __slots__ = ("data", "total", "pos")

    def __init__(self, data, total_bits):
        self.data = data
        self.total = total_bits
        self.pos = 0

    def get(self, n):
        if n == 0:
            return 0
        pos = self.pos
        if pos + n > self.total:
            raise DecodeError("truncated payload bits")
        b = pos >> 3
        shift = pos & 7
        chunk = int.from_bytes(self.data[b:b + 8], "little") >> shift
        self.pos = pos + n
        return chunk & ((1 << n) - 1)


def unzigzag(u):
    return (u >> 1) ^ -(u & 1)


def parse_header(stream):
    if len(stream) < 32:
        raise DecodeError("truncated stream")
    if stream[:4] != MAGIC:
        raise DecodeError("bad magic")
    if stream[4] != VERSION:
        raise DecodeError("bad version")
    if stream[7] != 20:
        raise DecodeError("bad header_bytes")
    if stream[5] != LAYOUT_YUVA420P:
        raise DecodeError("bad layout")
    if stream[6] != FLAGS:
        raise DecodeError("bad flags")
    hcrc = int.from_bytes(stream[16:20], "little")
    if hcrc != crc32(stream[:16]):
        raise DecodeError("bad header crc")
    w = int.from_bytes(stream[8:12], "little")
    h = int.from_bytes(stream[12:16], "little")
    if w == 0 or h == 0 or w > (1 << 24) or h > (1 << 24):
        raise DecodeError("bad dimensions")
    pb = int.from_bytes(stream[-12:-4], "little")
    stored = int.from_bytes(stream[-4:], "little")
    pbytes = (pb + 7) // 8
    if 20 + pbytes + 12 != len(stream):
        raise DecodeError("length mismatch")
    payload = stream[20:20 + pbytes]
    if crc32(payload) != stored:
        raise DecodeError("bad payload crc")
    if pb & 7 and (payload[-1] >> (pb & 7)) != 0:
        raise DecodeError("nonzero padding")
    return w, h, pb, payload


def _decode_gh(br, tag, row, above, x, n):
    if tag < 8:
        ww = WIDTHS[tag]
        if above is None:
            prev = 0 if x == 0 else row[x - 1]
            for i in range(n):
                u = br.get(ww) if ww else 0
                row[x + i] = (prev + unzigzag(u)) & 255
                prev = row[x + i]
        else:
            for i in range(n):
                u = br.get(ww) if ww else 0
                row[x + i] = (above[x + i] + unzigzag(u)) & 255
    elif tag == 14:
        if above is None:
            prev = 0 if x == 0 else row[x - 1]
        for i in range(n):
            zeros = 0
            while zeros < 4:
                if br.get(1):
                    break
                zeros += 1
            if zeros < 4:
                u = zeros
            else:
                u = br.get(8)
                if u < 4:
                    raise DecodeError("noncanonical tag14")
            d = unzigzag(u)
            if above is None:
                row[x + i] = (prev + d) & 255
                prev = row[x + i]
            else:
                row[x + i] = (above[x + i] + d) & 255
    else:
        k = tag - 8
        if above is None:
            prev = 0 if x == 0 else row[x - 1]
        for i in range(n):
            q = 0
            while True:
                if br.get(1):
                    break
                q += 1
                if q > 255:
                    raise DecodeError("overlong unary")
            rem = br.get(k) if k else 0
            u = (q << k) | rem
            if u > 255:
                raise DecodeError("u out of range")
            d = unzigzag(u)
            if above is None:
                row[x + i] = (prev + d) & 255
                prev = row[x + i]
            else:
                row[x + i] = (above[x + i] + d) & 255


def _new_stats():
    return dict(payload_bits=0, row_flags=0, row_copied_rows=0, full_blocks=0,
                tail_blocks=0, tail_samples=0, tail_up_blocks=0, left_blocks=0,
                up_blocks=0, zero_run_blocks=0, run_short_tags=0,
                run_long_tokens=0, run_tokens256=0, run_segments=0,
                max_run_blocks=0)


def decode(stream, collect_blocks=False):
    w, h, pb, payload = parse_header(stream)
    cw = (w + 1) // 2
    ch = (h + 1) // 2
    ys = w * h
    cs = cw * ch
    raw = bytearray(ys + 2 * cs + ys)
    ptrs = [0, ys, ys + cs, ys + 2 * cs]
    pws = [w, cw, cw, w]
    phs = [h, ch, ch, h]
    br = BitReader(payload, pb)
    stats = []
    blocks_all = [] if collect_blocks else None
    for c in range(4):
        pw, ph = pws[c], phs[c]
        base = ptrs[c]
        st = _new_stats()
        start_plane_bits = br.pos
        blocks = [] if collect_blocks else None
        prev_row = bytearray(pw)
        cur_row = bytearray(pw)
        for y in range(ph):
            if y > 0:
                flag = br.get(1)
                st["row_flags"] += 1
                if flag == 1:
                    cur_row[:] = prev_row
                    raw[base + y * pw:base + (y + 1) * pw] = cur_row
                    st["row_copied_rows"] += 1
                    prev_row, cur_row = cur_row, prev_row
                    continue
            run_remaining = 0
            cur_zero = 0
            x = 0
            while x < pw:
                n = min(16, pw - x)
                if n < 16:
                    if run_remaining != 0:
                        raise DecodeError("RUN crosses into short tail")
                    b0 = br.pos
                    tag = br.get(4)
                    if tag == 15:
                        ext = br.get(1)
                        if ext == 0:
                            raise DecodeError("RUN in short tail")
                        if y == 0:
                            raise DecodeError("UP on first row")
                        body = br.get(4)
                        if body == 15:
                            raise DecodeError("nested tag15")
                        _decode_gh(br, body, cur_row, prev_row, x, n)
                        st["tail_up_blocks"] += 1
                        kind = "tail_up"
                    else:
                        _decode_gh(br, tag, cur_row, None, x, n)
                        kind = "tail"
                    st["tail_blocks"] += 1
                    st["tail_samples"] += n
                    if collect_blocks:
                        blocks.append((y, x, n, kind, br.pos - b0))
                    x += n
                    break
                if run_remaining > 0:
                    prev = 0 if x == 0 else cur_row[x - 1]
                    cur_row[x:x + 16] = bytes([prev]) * 16
                    run_remaining -= 1
                    st["full_blocks"] += 1
                    if cur_zero == 0:
                        st["run_segments"] += 1
                    cur_zero += 1
                    if cur_zero > st["max_run_blocks"]:
                        st["max_run_blocks"] = cur_zero
                    st["zero_run_blocks"] += 1
                    if collect_blocks:
                        blocks.append((y, x, 16, "run_body", 0))
                    x += 16
                    continue
                b0 = br.pos
                tag = br.get(4)
                if tag == 15:
                    ext = br.get(1)
                    if ext == 0:
                        count = br.get(8) + 1
                        full_remaining = (pw - x) // 16
                        if count > full_remaining:
                            raise DecodeError("RUN crosses row")
                        prev = 0 if x == 0 else cur_row[x - 1]
                        fill = bytes([prev]) * 16
                        cost = br.pos - b0
                        st["run_long_tokens"] += 1
                        if count == 256:
                            st["run_tokens256"] += 1
                        st["full_blocks"] += count
                        if cur_zero == 0:
                            st["run_segments"] += 1
                        cur_zero += count
                        if cur_zero > st["max_run_blocks"]:
                            st["max_run_blocks"] = cur_zero
                        st["zero_run_blocks"] += count
                        if collect_blocks:
                            # distribute the 13-bit token cost evenly over the covered blocks
                            share = cost / count
                            for k in range(count):
                                cur_row[x + 16 * k:x + 16 * (k + 1)] = fill
                                blocks.append((y, x + 16 * k, 16, "run_token" if k == 0 else "run_body", share))
                        else:
                            for k in range(count):
                                cur_row[x + 16 * k:x + 16 * (k + 1)] = fill
                        x += 16 * count
                        continue
                    else:
                        if y == 0:
                            raise DecodeError("UP on first row")
                        body = br.get(4)
                        if body == 15:
                            raise DecodeError("nested tag15")
                        _decode_gh(br, body, cur_row, prev_row, x, 16)
                        st["full_blocks"] += 1
                        st["up_blocks"] += 1
                        cur_zero = 0
                        if collect_blocks:
                            blocks.append((y, x, 16, "up", br.pos - b0))
                else:
                    _decode_gh(br, tag, cur_row, None, x, 16)
                    st["full_blocks"] += 1
                    if tag == 0:
                        st["run_short_tags"] += 1
                        if cur_zero == 0:
                            st["run_segments"] += 1
                        cur_zero += 1
                        if cur_zero > st["max_run_blocks"]:
                            st["max_run_blocks"] = cur_zero
                        st["zero_run_blocks"] += 1
                        if collect_blocks:
                            blocks.append((y, x, 16, "zero_tag", br.pos - b0))
                    else:
                        st["left_blocks"] += 1
                        cur_zero = 0
                        if collect_blocks:
                            blocks.append((y, x, 16, "left", br.pos - b0))
                x += 16
            if run_remaining != 0:
                raise DecodeError("RUN overruns row")
            raw[base + y * pw:base + (y + 1) * pw] = cur_row
            prev_row, cur_row = cur_row, prev_row
        st["payload_bits"] = br.pos - start_plane_bits
        stats.append(st)
        if collect_blocks:
            blocks_all.append(blocks)
    if br.pos != pb:
        raise DecodeError("trailing unused bits: read=%d total=%d" % (br.pos, pb))
    return dict(w=w, h=h, payload_bits=pb, raw=bytes(raw), stats=stats,
                blocks=blocks_all, pad_bits=len(payload) * 8 - pb)
