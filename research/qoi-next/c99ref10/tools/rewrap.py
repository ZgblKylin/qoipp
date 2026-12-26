#!/usr/bin/env python3
"""rewrap.py - explicit legacy -> QNC2 outer-container migration (tool layer).

Only streams whose payload semantics already are the formal baseline are
rewrapped without decoding pixels:
  QNRG v1 (RGB24)                  -> QNC2 layoutflags 0x00
  QNA9 v2 layout0 flags=1 RGBA32   -> QNC2 layoutflags 0x04
  QNA9 v2 layout1 flags=7 YUVA     -> QNC2 layoutflags 0x05
  QNY9 v2 flags=7 I420             -> QNC2 layoutflags 0x01
Every old header/tail CRC, payload length, padding and trailing rule is
validated before the payload bit string is copied unchanged. Old QNA9 v1
(flags4 payload), other flag combinations and QNC1 are rejected, not guessed.
QNC2 ROWRUN (0x0D) changes the payload and is not a rewrap target.

Usage: python3 rewrap.py <legacy-stream-in> <qnc2-stream-out>
"""
import struct
import sys
import zlib


def crc(b):
    return zlib.crc32(b) & 0xFFFFFFFF


def uleb(v):
    out = bytearray()
    while True:
        x = v & 127
        v >>= 7
        if v:
            x |= 128
        out.append(x)
        if not v:
            return bytes(out)


def wrap(lf, w, h, payload, bits):
    assert (bits + 7) // 8 == len(payload)
    if bits % 8:
        assert (payload[-1] >> (bits % 8)) == 0
    body = b"QNC2" + bytes([lf]) + uleb(w) + uleb(h) + payload
    return body + struct.pack("<I", crc(body))


def old_qnrg(b):
    assert len(b) >= 32 and b[:4] == b"QNRG", "not QNRG"
    assert b[4] == 1 and b[5] == 0 and b[6] == 1 and b[7] == 20, "QNRG header fields"
    assert crc(b[:16]) == struct.unpack_from("<I", b, 16)[0], "QNRG header CRC"
    w, h = struct.unpack_from("<II", b, 8)
    bits = struct.unpack_from("<Q", b, len(b) - 12)[0]
    payload = b[20:-12]
    assert len(payload) == (bits + 7) // 8, "QNRG payload length"
    assert crc(payload) == struct.unpack_from("<I", b, len(b) - 4)[0], "QNRG payload CRC"
    if bits % 8:
        assert (payload[-1] >> (bits % 8)) == 0, "QNRG padding"
    return 0x00, w, h, payload, bits


def old_qna9_v2(b):
    assert len(b) >= 32 and b[:4] == b"QNA9", "not QNA9"
    assert b[4] == 2, "only QNA9 version 2 is rewrap-compatible (version 1 has old flags4 syntax)"
    layout, flags = b[5], b[6]
    assert b[7] == 20, "QNA9 header_bytes"
    assert crc(b[:16]) == struct.unpack_from("<I", b, 16)[0], "QNA9 header CRC"
    if layout == 0 and flags == 1:
        lf = 0x04
    elif layout == 1 and flags == 7:
        lf = 0x05
    else:
        raise ValueError("QNA9 v2 layout=%d flags=0x%02x has no QNC2 baseline rewrap" % (layout, flags))
    w, h = struct.unpack_from("<II", b, 8)
    bits = struct.unpack_from("<Q", b, len(b) - 12)[0]
    payload = b[20:-12]
    assert len(payload) == (bits + 7) // 8, "QNA9 payload length"
    assert crc(payload) == struct.unpack_from("<I", b, len(b) - 4)[0], "QNA9 payload CRC"
    if bits % 8:
        assert (payload[-1] >> (bits % 8)) == 0, "QNA9 padding"
    return lf, w, h, payload, bits


def old_qny9(b):
    assert len(b) >= 32 and b[:4] == b"QNY9", "not QNY9"
    assert b[4] == 2 and b[5] == 0 and b[6] == 7 and b[7] == 0, "only QNY9 v2 layout0 flags=7 is rewrap-compatible"
    w, h = struct.unpack_from("<II", b, 8)
    cw, ch = (w + 1) // 2, (h + 1) // 2
    assert struct.unpack_from("<I", b, 16)[0] == w * h + 2 * cw * ch, "QNY9 raw_size"
    bits, total, pcrc = struct.unpack_from("<III", b, len(b) - 12)
    assert total == len(b), "QNY9 total_bytes"
    payload = b[20:-12]
    assert len(payload) == (bits + 7) // 8 and 20 + len(payload) + 12 == len(b), "QNY9 payload length"
    assert crc(b[:-4]) == pcrc, "QNY9 CRC"
    if bits % 8:
        assert (payload[-1] >> (bits % 8)) == 0, "QNY9 padding"
    return 0x01, w, h, payload, bits


def rewrap(b):
    if b[:4] == b"QNRG":
        lf, w, h, payload, bits = old_qnrg(b)
    elif b[:4] == b"QNA9":
        lf, w, h, payload, bits = old_qna9_v2(b)
    elif b[:4] == b"QNY9":
        lf, w, h, payload, bits = old_qny9(b)
    else:
        raise ValueError("unsupported legacy magic %r (QNC1 and unknown formats are rejected)" % (b[:4],))
    return wrap(lf, w, h, payload, bits)


def main():
    if len(sys.argv) != 3:
        sys.stderr.write("usage: rewrap.py <legacy-stream-in> <qnc2-stream-out>\n")
        return 2
    try:
        with open(sys.argv[1], "rb") as f:
            b = f.read()
        out = rewrap(b)
    except (AssertionError, ValueError, IndexError, OSError) as e:
        sys.stderr.write("rewrap rejected: %s\n" % e)
        return 1
    with open(sys.argv[2], "wb") as f:
        f.write(out)
    print("rewrapped %d -> %d bytes (QNC2 layoutflags=0x%02x, payload unchanged)" % (len(b), len(out), out[4]))
    return 0


if __name__ == "__main__":
    sys.exit(main())
