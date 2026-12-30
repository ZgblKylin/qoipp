#!/usr/bin/env python3
"""Independent QP v1 decoder written from QP-spec.md (not from the C code).

Public entry points:
    parse_header(data) -> (model, channels, W, H)
    decode(data, stats=None) -> raw bytes in the model's native tight layout
        model 0: packed RGB24/RGBA32 (R,G,B[,A] per pixel)
        model 1: planar I444/YUVA444P (Y plane, U plane, V plane[, A plane])
DecodeError.code is one of TRUNCATED/MAGIC/HEADER/GRAMMAR/TRAILING.
"""

INIT = {0: 0xFF000000, 1: 0xFF808000}
MAX_PROD = 400000000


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


def qhash(v):
    return (((v ^ (v >> 16)) * 0x45D9F3B) & 0xFFFFFFFF) >> 26


def avg_bytes(l, u):
    out = 0
    for k in range(4):
        a = (l >> (8 * k)) & 255
        b = (u >> (8 * k)) & 255
        out |= ((a + b) >> 1) << (8 * k)
    return out


def parse_header(data):
    if len(data) < 12:
        raise DecodeError('TRUNCATED', 'header < 12')
    if data[0] != 0x51 or data[1] != 0x50:
        raise DecodeError('MAGIC')
    ch = data[2]
    if ch not in (3, 4):
        raise DecodeError('HEADER', 'channels')
    model = data[3]
    if model > 1:
        raise DecodeError('HEADER', 'model')
    W = int.from_bytes(data[4:8], 'little')
    H = int.from_bytes(data[8:12], 'little')
    if W == 0 or H == 0 or W * H > MAX_PROD:
        raise DecodeError('HEADER', 'dimensions')
    return model, ch, W, H


def decode(data, stats=None):
    model, ch, W, H = parse_header(data)
    total = W * H
    cache = [0] * 64
    prev = INIT[model]
    cache[qhash(prev)] = prev
    p = 12
    end = len(data)
    pxs = []
    pos = 0

    def need(k):
        nonlocal p
        if p + k > end:
            raise DecodeError('GRAMMAR', 'truncated op payload')
        v = data[p:p + k]
        p += k
        return v

    def pre_of():
        if pos >= W:
            return avg_bytes(prev, pxs[pos - W])
        return prev

    while pos < total:
        if p >= end:
            raise DecodeError('GRAMMAR', 'stream ended before image complete')
        b0 = data[p]
        p += 1
        if b0 < 0x40:
            inc(stats, 'ops', 'INDEX')
            px = cache[b0]
            if ch == 3:
                px |= 0xFF000000
            pxs.append(px)
            prev = px
            pos += 1
            continue
        if b0 < 0xC0:
            pre = pre_of()
            if b0 < 0x80:
                inc(stats, 'ops', 'DIFF')
                ar = ((b0 >> 4) & 3) - 1
                ag = ((b0 >> 2) & 3) - 1
                ab = (b0 & 3) - 1
                dd = (ar & 255) | ((ag & 255) << 8) | ((ab & 255) << 16)
            else:
                inc(stats, 'ops', 'LUMA')
                b1 = need(1)[0]
                q = b0 & 0x3F
                t1 = b1 >> 4
                t2 = b1 & 15
                if model == 0:
                    dr, dg, db = (q + t1 - 40) & 255, (q - 32) & 255, (q + t2 - 40) & 255
                else:
                    dr, dg, db = (q - 32) & 255, (t1 - 8) & 255, (t2 - 8) & 255
                dd = dr | (dg << 8) | (db << 16)
            px = 0
            for k in range(3):
                a = (pre >> (8 * k)) & 255
                b = (dd >> (8 * k)) & 255
                px |= ((a + b) & 255) << (8 * k)
            px |= prev & 0xFF000000
            cache[qhash(px)] = px
        elif b0 < 0xE0:
            inc(stats, 'ops', 'RUN')
            if b0 == 0xDF:
                n = need(1)[0] + 32
            else:
                n = b0 - 0xBF
            if n > total - pos:
                raise DecodeError('GRAMMAR', 'RUN past end')
            pxs.extend([prev] * n)
            pos += n
            continue
        elif b0 < 0xF0:
            inc(stats, 'ops', 'UP_RUN')
            if b0 == 0xEF:
                n = need(1)[0] + 16
            else:
                n = b0 - 0xDF
            if pos < W:
                raise DecodeError('GRAMMAR', 'UP_RUN on first row')
            x = pos % W
            if n > W - x:
                raise DecodeError('GRAMMAR', 'UP_RUN crosses row')
            if n > total - pos:
                raise DecodeError('GRAMMAR', 'UP_RUN past end')
            copied = pxs[pos - W:pos - W + n]
            pxs.extend(copied)
            pos += n
            if pos < total:
                prev = copied[-1]
            continue
        elif b0 == 0xFD:
            raise DecodeError('GRAMMAR', 'reserved opcode FD')
        else:
            pre = pre_of()
            alpha = prev & 0xFF000000
            if b0 < 0xF8:
                inc(stats, 'ops', 'WIDE_LUMA')
                b1, b2 = need(2)
                v = ((b0 & 7) << 16) | (b1 << 8) | b2
                q = (v >> 12) & 0x7F
                t1 = (v >> 6) & 0x3F
                t2 = v & 0x3F
                if model == 0:
                    dr, dg, db = (q + t1 - 96) & 255, (q - 64) & 255, (q + t2 - 96) & 255
                else:
                    dr, dg, db = (q - 64) & 255, (t1 - 32) & 255, (t2 - 32) & 255
                dd = dr | (dg << 8) | (db << 16)
                px = 0
                for k in range(3):
                    a = (pre >> (8 * k)) & 255
                    b = (dd >> (8 * k)) & 255
                    px |= ((a + b) & 255) << (8 * k)
                px |= alpha
            elif b0 < 0xFC:
                inc(stats, 'ops', 'LUMA_A')
                if ch != 4:
                    raise DecodeError('GRAMMAR', 'LUMA_A in 3-channel stream')
                b1, b2 = need(2)
                q = ((b0 & 3) << 2) | (b1 >> 6)
                t1 = (b1 >> 3) & 7
                t2 = b1 & 7
                if model == 0:
                    dr, dg, db = (q + t1 - 12) & 255, (q - 8) & 255, (q + t2 - 12) & 255
                else:
                    dr, dg, db = (q - 8) & 255, (t1 - 4) & 255, (t2 - 4) & 255
                dd = dr | (dg << 8) | (db << 16)
                px = 0
                for k in range(3):
                    a = (pre >> (8 * k)) & 255
                    b = (dd >> (8 * k)) & 255
                    px |= ((a + b) & 255) << (8 * k)
                px |= b2 << 24
            elif b0 == 0xFC:
                inc(stats, 'ops', 'OP_A')
                if ch != 4:
                    raise DecodeError('GRAMMAR', 'OP_A in 3-channel stream')
                b1 = need(1)[0]
                px = (prev & 0x00FFFFFF) | (b1 << 24)
            elif b0 == 0xFE:
                inc(stats, 'ops', 'RGB')
                r, g, b = need(3)
                px = r | (g << 8) | (b << 16) | alpha
            else:
                inc(stats, 'ops', 'RGBA')
                if ch != 4:
                    raise DecodeError('GRAMMAR', 'RGBA in 3-channel stream')
                r, g, b, a = need(4)
                px = r | (g << 8) | (b << 16) | (a << 24)
            cache[qhash(px)] = px
        pxs.append(px)
        prev = px
        pos += 1
    if p != end:
        raise DecodeError('TRAILING')
    if model == 0:
        out = bytearray(total * ch)
        for i, px in enumerate(pxs):
            o = i * ch
            out[o] = px & 255
            out[o + 1] = (px >> 8) & 255
            out[o + 2] = (px >> 16) & 255
            if ch == 4:
                out[o + 3] = (px >> 24) & 255
    else:
        out = bytearray(total * ch)
        for k in range(ch):
            plane = bytes((px >> (8 * k)) & 255 for px in pxs)
            out[k * total:(k + 1) * total] = plane
    return bytes(out)


def decode_view(data, view):
    """Decode a QP stream into a generic channel-offset view dict.

    view = {'channels': 3/4, 'model': 0/1, 'plane': [bytearray,...], 'stride': [...],
            'step': [...], 'offset': [...]}
    Returns W*H*channels. Mirrors the documented view contract (validation before writes).
    """
    model, ch, W, H = parse_header(data)
    if view['channels'] != ch or view['model'] != model:
        raise DecodeError('HEADER', 'view mismatch')
    if any(view['step'][k] == 0 for k in range(ch)):
        raise DecodeError('HEADER', 'view step 0')
    raw = decode(data)
    total = W * H
    for y in range(H):
        for x in range(W):
            i = y * W + x
            for k in range(ch):
                if model == 0:
                    v = raw[i * ch + k]
                else:
                    v = raw[k * total + i]
                a = view['plane'][k] + y * view['stride'][k] + x * view['step'][k] + view['offset'][k]
                view['plane'][k][a] = v
    return total * ch
