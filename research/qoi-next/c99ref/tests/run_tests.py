#!/usr/bin/env python3
"""C99 reference verification harness for research/qoi-next/c99ref.

Runs under WSL/Linux from any directory. Builds are expected in
bin/qoi-next-research/build-c99ref (run_all.sh creates them):
  qnref              C99 whole-image driver (this deliverable)
  rgb8_cli           round-8 RGB24 C++ reference CLI
  yuv9_tool          round-9 YUV9 C++ reference CLI
  alpha9_crosscheck  bridge over alpha9 QNA9 C++ headers (source in tests/)
Outputs results/summary.json next to this directory's parent and exits nonzero
if any check failed.
"""
import csv
import hashlib
import json
import os
import struct
import subprocess
import sys
import tempfile
import time
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
REF = os.path.dirname(HERE)
ROOT = os.path.abspath(os.path.join(REF, "..", "..", ".."))
BUILD = os.environ.get("QN_C99REF_BUILD", os.path.join(ROOT, "bin/qoi-next-research/build-c99ref"))
QNREF = os.path.join(BUILD, "qnref")
RGB8 = os.path.join(BUILD, "rgb8_cli")
YUV9 = os.path.join(BUILD, "yuv9_tool")
ALPHA9 = os.path.join(BUILD, "alpha9_crosscheck")
TMP = tempfile.mkdtemp(prefix="c99ref_verify_")
RESULTS = os.path.join(REF, "results")
FAILURES = []


def run(cmd):
    r = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    return r.returncode, r.stdout.decode("utf-8", "replace"), r.stderr.decode("utf-8", "replace")


def wb(path, data):
    with open(path, "wb") as f:
        f.write(data)


def rb(path):
    with open(path, "rb") as f:
        return f.read()


def fail(label, detail=""):
    FAILURES.append(label + ((": " + str(detail)) if detail else ""))


# --------------------------------------------------------------------------
# deterministic synthetic patterns
# --------------------------------------------------------------------------
def xorshift_bytes(n, seed):
    x = (seed & 0xFFFFFFFF) or 1
    out = bytearray(n)
    for i in range(n):
        x ^= (x << 13) & 0xFFFFFFFF
        x ^= x >> 17
        x ^= (x << 5) & 0xFFFFFFFF
        out[i] = x & 255
    return bytes(out)


def gen_plane(w, h, kind, seed):
    if kind == "zero":
        return bytes(w * h)
    if kind == "flat":
        return bytes([(seed * 37) & 255]) * (w * h)
    if kind == "random":
        return xorshift_bytes(w * h, seed)
    if kind == "rowrepeat":
        out = bytearray(w * h)
        for y in range(h):
            if y > 0 and y % 2 == 1:
                out[y * w:(y + 1) * w] = out[(y - 1) * w:y * w]
            else:
                base = xorshift_bytes(w, seed + y * 131)
                out[y * w:(y + 1) * w] = bytes((b + y * 7) & 255 for b in base)
        return bytes(out)
    out = bytearray(w * h)
    for y in range(h):
        for x in range(w):
            if kind == "gradient":
                out[y * w + x] = (x * 11 + y * 7 + seed * 13) & 255
            elif kind == "runs":
                out[y * w + x] = ((40 + seed * 11) & 255) if ((x // 9 + y // 3) % 3) == 0 else ((x * 17 + y * 5 + seed) & 255)
            else:
                raise ValueError(kind)
    return bytes(out)


def gen_rgb(w, h, chan, kind, seed):
    n = w * h * chan
    if kind == "random":
        return xorshift_bytes(n, seed)
    if kind == "rowrepeat":
        rowb = w * chan
        out = bytearray(n)
        for y in range(h):
            if y > 0 and y % 2 == 1:
                out[y * rowb:(y + 1) * rowb] = out[(y - 1) * rowb:y * rowb]
            else:
                out[y * rowb:(y + 1) * rowb] = xorshift_bytes(rowb, seed + y * 131)
        return bytes(out)
    out = bytearray(n)
    for y in range(h):
        for x in range(w):
            for c in range(chan):
                i = (y * w + x) * chan + c
                if kind == "gradient":
                    out[i] = (x * (11 + 3 * c) + y * (7 + 5 * c) + seed * 13 + c * 77) & 255
                elif kind == "runs":
                    out[i] = ((37 + seed * 17) & 255) if ((x // 7 + y // 2 + c) % 3) == 0 else ((x * 17 + y * 5 + c * 41 + seed) & 255)
                elif kind == "near":
                    out[i] = (50 + x + y * 2 + c * 10 + ((x + y) % 3)) & 255
                else:
                    raise ValueError(kind)
    return bytes(out)


def gen_i420(w, h, kind, seed, alpha=False):
    cw, ch = (w + 1) // 2, (h + 1) // 2
    planes = [(w, h), (cw, ch), (cw, ch)] + ([(w, h)] if alpha else [])
    return b"".join(gen_plane(pw, ph, kind, seed + i * 17 + (37 if i == 3 else 0))
                    for i, (pw, ph) in enumerate(planes))


# --------------------------------------------------------------------------
# 4-way checks: C99 encode/decode vs a C++ reference
# --------------------------------------------------------------------------
RAW_P = os.path.join(TMP, "raw.bin")
C99_P = os.path.join(TMP, "c99.st")
CPP_P = os.path.join(TMP, "cpp.st")
DEC1 = os.path.join(TMP, "dec1.raw")
DEC2 = os.path.join(TMP, "dec2.raw")


def four_way(kind, w, h, flags, raw, stats):
    """kind: rgb | rgba | yuva | i420. stats gets cases/enc_byte_equal/c99_dec_cpp/cpp_dec_c99."""
    wb(RAW_P, raw)
    stats["cases"] += 1
    if kind == "rgb":
        e1 = run([QNREF, "encode", "rgb", str(w), str(h), "0", RAW_P, C99_P])
        e2 = run([RGB8, "encode", str(w), str(h), RAW_P, CPP_P])
        d1 = run([QNREF, "decode", CPP_P, DEC1, "rgb"])
        d2 = run([RGB8, "decode", C99_P, DEC2])
    elif kind == "rgba":
        e1 = run([QNREF, "encode", "rgba", str(w), str(h), "0", RAW_P, C99_P])
        e2 = run([ALPHA9, "encode", "rgba", str(w), str(h), RAW_P, CPP_P])
        d1 = run([QNREF, "decode", CPP_P, DEC1, "rgba"])
        d2 = run([ALPHA9, "decode", C99_P, DEC2])
    elif kind == "yuva":
        e1 = run([QNREF, "encode", "yuva", str(w), str(h), "0", RAW_P, C99_P])
        e2 = run([ALPHA9, "encode", "yuva", str(w), str(h), RAW_P, CPP_P])
        d1 = run([QNREF, "decode", CPP_P, DEC1, "yuva"])
        d2 = run([ALPHA9, "decode", C99_P, DEC2])
    elif kind == "i420":
        e1 = run([QNREF, "encode", "i420", str(w), str(h), str(flags), RAW_P, C99_P])
        e2 = run([YUV9, "encode", "--raw", RAW_P, "--width", str(w), "--height", str(h),
                  "--flags", str(flags), "--out", CPP_P])
        d1 = run([QNREF, "decode", CPP_P, DEC1, "i420"])
        d2 = run([YUV9, "decode", "--stream", C99_P, "--out", DEC2])
    else:
        raise ValueError(kind)
    label = "%s %dx%d f%d" % (kind, w, h, flags)
    if e1[0] != 0 or e2[0] != 0:
        fail("encode cmd failed " + label, (e1[2][:200], e2[2][:200]))
        return
    if rb(C99_P) == rb(CPP_P):
        stats["enc_byte_equal"] += 1
    else:
        fail("encode byte mismatch " + label, (len(rb(C99_P)), len(rb(CPP_P))))
    if d1[0] == 0 and rb(DEC1) == raw:
        stats["c99_dec_cpp"] += 1
    else:
        fail("C99 decode C++ stream " + label, d1[2][:200])
    if d2[0] == 0 and rb(DEC2) == raw:
        stats["cpp_dec_c99"] += 1
    else:
        fail("C++ decode C99 stream " + label, d2[2][:200])


# --------------------------------------------------------------------------
# synthetic matrices
# --------------------------------------------------------------------------
def synthetic_tests(summary):
    t0 = time.time()
    rgb_stats = {}
    for fmt in ("rgb", "rgba"):
        chan = 3 if fmt == "rgb" else 4
        st = {"cases": 0, "enc_byte_equal": 0, "c99_dec_cpp": 0, "cpp_dec_c99": 0}
        widths = [1, 2, 3, 4, 5, 7, 8, 9, 15, 16, 17, 31, 32, 33]
        for w in widths:
            for h in (1, 2, 3, 5):
                for kind in ("gradient", "random", "rowrepeat", "runs"):
                    raw = gen_rgb(w, h, chan, kind, w * 1000 + h * 31 + (5 if fmt == "rgb" else 9))
                    four_way(fmt, w, h, 0, raw, st)
        # COPY_UP history budget boundary: 49152 / chan bytes per row.
        w0 = 49152 // chan
        for w, h in ((w0, 2), (w0 + 1, 2), (w0 + 3, 3)):
            raw = gen_rgb(w, h, chan, "rowrepeat", w * 7 + 3)
            four_way(fmt, w, h, 0, raw, st)
        rgb_stats[fmt] = st
    summary["synthetic_rgb_rgba"] = rgb_stats

    st = {"cases": 0, "enc_byte_equal": 0, "c99_dec_cpp": 0, "cpp_dec_c99": 0}
    for w in (1, 2, 3, 4, 7, 8, 9, 15, 16, 17, 18, 31, 32, 33):
        for h in (1, 2, 3, 5):
            for kind in ("gradient", "random", "rowrepeat", "runs"):
                raw = gen_i420(w, h, kind, w * 1000 + h * 31 + 3, alpha=True)
                four_way("yuva", w, h, 0, raw, st)
    summary["synthetic_yuva420p"] = st

    st = {"cases": 0, "enc_byte_equal": 0, "c99_dec_cpp": 0, "cpp_dec_c99": 0, "by_flag": {}}
    widths = [1, 2, 3, 4, 5, 7, 8, 9, 15, 16, 17, 18, 31, 33, 34, 49, 63, 65, 129]
    for fl in range(8):
        before = dict(st)
        for w in widths:
            for h in (1, 2, 3, 5):
                for kind in ("gradient", "rowrepeat", "random", "runs"):
                    if kind == "runs" and (w, h) not in ((18, 2), (33, 3), (65, 1), (9, 5)):
                        continue
                    raw = gen_i420(w, h, kind, fl * 100 + w * 1000 + h * 31 + 11)
                    four_way("i420", w, h, fl, raw, st)
        st["by_flag"][str(fl)] = {k: st[k] - before[k] for k in ("cases", "enc_byte_equal", "c99_dec_cpp", "cpp_dec_c99")}
    summary["synthetic_i420"] = st
    summary["synthetic_elapsed_sec"] = round(time.time() - t0, 1)


# --------------------------------------------------------------------------
# real corpus cross-checks
# --------------------------------------------------------------------------
def build_raw_index():
    idx = {}
    base_root = os.path.join(ROOT, "bin/qoi-next-research/data")
    for base, dirs, files in os.walk(base_root):
        for f in files:
            if f.endswith(".raw"):
                idx.setdefault(f, []).append(os.path.join(base, f))
    return idx


def real_rgb(summary, idx):
    st = {"holdout_rows": 0, "holdout_decoded_cpp_stream": 0, "holdout_encoded_byte_equal": 0,
          "holdout_sha256": 0, "main_rows": 0, "main_encoded_byte_equal": 0,
          "main_decoded_cpp_stream": 0}
    hold_csv = os.path.join(REF, "..", "rgb8", "results", "rgb8_round8_holdout_streams.csv")
    rows = list(csv.DictReader(open(hold_csv)))
    for r in rows:
        sid = r["id"]; w = int(r["width"]); h = int(r["height"])
        rawp = idx[sid + "_rgb24.raw"][0]
        stream = os.path.join(ROOT, "bin/qoi-next-research/data/round8/actual_rgb8/streams", sid + ".rgb8")
        st["holdout_rows"] += 1
        d = run([QNREF, "decode", stream, DEC1, "rgb"])
        if d[0] == 0 and rb(DEC1) == rb(rawp):
            st["holdout_decoded_cpp_stream"] += 1
        else:
            fail("real rgb holdout decode " + sid, d[2][:200])
        e = run([QNREF, "encode", "rgb", str(w), str(h), "0", rawp, C99_P])
        if e[0] == 0 and rb(C99_P) == rb(stream):
            st["holdout_encoded_byte_equal"] += 1
        else:
            fail("real rgb holdout encode " + sid, e[2][:200])
        if hashlib.sha256(rb(stream)).hexdigest() == r["stream_sha256"]:
            st["holdout_sha256"] += 1
        else:
            fail("real rgb holdout sha " + sid)

    main_csv = os.path.join(REF, "..", "rgb8", "results", "rgb8_streams.csv")
    rows = list(csv.DictReader(open(main_csv)))
    st["main_total_available"] = len(rows)
    if os.environ.get("QN_C99REF_TIMEBOX") == "1":
        rows = sorted(rows, key=lambda x: int(x["raw_bytes"]))[:5]
    for r in rows:
        sid = r["id"]; w = int(r["width"]); h = int(r["height"])
        rawp = idx[sid + "_rgb24.raw"][0]
        st["main_rows"] += 1
        e1 = run([QNREF, "encode", "rgb", str(w), str(h), "0", rawp, C99_P])
        e2 = run([RGB8, "encode", str(w), str(h), rawp, CPP_P])
        if e1[0] == 0 and e2[0] == 0 and rb(C99_P) == rb(CPP_P) and len(rb(C99_P)) == int(r["actual_bytes"]):
            st["main_encoded_byte_equal"] += 1
        else:
            fail("real rgb main encode " + sid, (e1[2][:100], e2[2][:100], len(rb(C99_P)), r["actual_bytes"]))
        d = run([QNREF, "decode", CPP_P, DEC1, "rgb"])
        if d[0] == 0 and rb(DEC1) == rb(rawp):
            st["main_decoded_cpp_stream"] += 1
        else:
            fail("real rgb main decode " + sid, d[2][:200])
    summary["real_rgb"] = st


def real_yuv(summary, idx):
    st = {"images": 0, "flags7_encoded_byte_equal": 0, "flags7_c99_dec_cpp": 0,
          "flags7_cpp_dec_c99": 0, "total_stream_bytes": 0, "flags_0_7_real_images": 0,
          "flags_0_7_cases": 0, "flags_0_7_enc_equal": 0, "flags_0_7_c99_dec_cpp": 0}
    hold = list(csv.DictReader(open(os.path.join(REF, "..", "yuv8", "results", "round8_holdout.csv"))))
    sv = list(csv.DictReader(open(os.path.join(REF, "..", "round8-verify", "stream_verify.csv"))))
    items = [(r["id"], int(r["width"]), int(r["height"])) for r in hold]
    items += [(r["id"], int(r["w"]), int(r["h"])) for r in sv if r["kind"] == "i420"]
    st["images_total_available"] = len(items)
    if os.environ.get("QN_C99REF_TIMEBOX") == "1":
        items = items[:12]
    for sid, w, h in items:
        rawp = idx[sid + "_i420.raw"][0]
        st["images"] += 1
        e1 = run([QNREF, "encode", "i420", str(w), str(h), "7", rawp, C99_P])
        e2 = run([YUV9, "encode", "--raw", rawp, "--width", str(w), "--height", str(h),
                  "--flags", "7", "--out", CPP_P])
        if e1[0] == 0 and e2[0] == 0 and rb(C99_P) == rb(CPP_P):
            st["flags7_encoded_byte_equal"] += 1
            st["total_stream_bytes"] += len(rb(CPP_P))
            cppst = os.path.join(TMP, "cpp_saved_%s.qn" % sid)
            wb(cppst, rb(CPP_P))
            d = run([QNREF, "decode", cppst, DEC1, "i420"])
            if d[0] == 0 and rb(DEC1) == rb(rawp):
                st["flags7_c99_dec_cpp"] += 1
            else:
                fail("real yuv flags7 c99 decode " + sid, d[2][:200])
            d2 = run([YUV9, "decode", "--stream", C99_P, "--out", DEC2])
            if d2[0] == 0 and rb(DEC2) == rb(rawp):
                st["flags7_cpp_dec_c99"] += 1
            else:
                fail("real yuv flags7 cpp decode " + sid, d2[2][:200])
        else:
            fail("real yuv flags7 encode " + sid, (e1[2][:100], e2[2][:100]))
    # all 8 flags on two odd-sized real images already probed separately
    for sid, w, h in (("r8photo03", 1024, 768), ("r8win00", 1282, 721)):
        rawp = idx[sid + "_i420.raw"][0]
        st["flags_0_7_real_images"] += 1
        for fl in range(8):
            st["flags_0_7_cases"] += 1
            e1 = run([QNREF, "encode", "i420", str(w), str(h), str(fl), rawp, C99_P])
            e2 = run([YUV9, "encode", "--raw", rawp, "--width", str(w), "--height", str(h),
                      "--flags", str(fl), "--out", CPP_P])
            if e1[0] == 0 and e2[0] == 0 and rb(C99_P) == rb(CPP_P):
                st["flags_0_7_enc_equal"] += 1
            else:
                fail("real yuv flags grid encode %s f%d" % (sid, fl))
            d = run([QNREF, "decode", CPP_P, DEC1, "i420"])
            if d[0] == 0 and rb(DEC1) == rb(rawp):
                st["flags_0_7_c99_dec_cpp"] += 1
            else:
                fail("real yuv flags grid decode %s f%d" % (sid, fl), d[2][:200])
    summary["real_i420"] = st


def real_alpha(summary):
    st = {"rgba_items_round3": 0, "rgba_items_round9": 0, "yuva_items_round3": 0, "yuva_items_round9": 0,
          "cases": 0, "enc_byte_equal": 0, "c99_dec_cpp": 0, "cpp_dec_c99": 0}
    items = []
    m3 = json.load(open(os.path.join(ROOT, "bin/qoi-next-research/build-alpha9/round3_alpha_rebuild/manifest.json")))
    for it in m3["items"]:
        items.append(("round3", it["name"], it["width"], it["height"],
                      os.path.join(ROOT, it["files"]["rgba32.raw"]["path"]),
                      os.path.join(ROOT, it["files"]["yuva420p.raw"]["path"])))
    m9 = json.load(open(os.path.join(ROOT, "bin/qoi-next-research/data/round9/alpha9_manifest.json")))
    for it in m9["items"]:
        items.append(("round9", it["id"], it["width"], it["height"],
                      os.path.join(ROOT, it["raw"]["rgba32"]), os.path.join(ROOT, it["raw"]["yuva420p"])))
    st["items_total_available"] = len(items)
    if os.environ.get("QN_C99REF_TIMEBOX") == "1":
        items = [x for x in items if x[0] == "round3"] + [x for x in items if x[0] == "round9"][:6]
    for split, iid, w, h, rgba, yuva in items:
        for kind, rawp in (("rgba", rgba), ("yuva", yuva)):
            st["cases"] += 1
            st["%s_items_%s" % (kind, split)] += 1
            e1 = run([QNREF, "encode", kind, str(w), str(h), "0", rawp, C99_P])
            e2 = run([ALPHA9, "encode", kind, str(w), str(h), rawp, CPP_P])
            if e1[0] != 0 or e2[0] != 0:
                fail("real alpha encode %s %s" % (iid, kind), (e1[2][:100], e2[2][:100])); continue
            if rb(C99_P) == rb(CPP_P):
                st["enc_byte_equal"] += 1
            else:
                fail("real alpha byte mismatch %s %s" % (iid, kind))
            d = run([QNREF, "decode", CPP_P, DEC1, kind])
            if d[0] == 0 and rb(DEC1) == rb(rawp):
                st["c99_dec_cpp"] += 1
            else:
                fail("real alpha c99 decode %s %s" % (iid, kind), d[2][:200])
            d2 = run([ALPHA9, "decode", C99_P, DEC2])
            if d2[0] == 0 and rb(DEC2) == rb(rawp):
                st["cpp_dec_c99"] += 1
            else:
                fail("real alpha cpp decode %s %s" % (iid, kind), d2[2][:200])
    summary["real_alpha"] = st


# --------------------------------------------------------------------------
# negative and constructed-stream tests
# --------------------------------------------------------------------------
def crc(b):
    return zlib.crc32(b) & 0xFFFFFFFF


def qnrg_stream(w, h, payload, bits):
    hdr = bytearray(20)
    hdr[:4] = b"QNRG"; hdr[4] = 1; hdr[5] = 0; hdr[6] = 1; hdr[7] = 20
    struct.pack_into("<II", hdr, 8, w, h)
    struct.pack_into("<I", hdr, 16, crc(bytes(hdr[:16])))
    return bytes(hdr) + payload + struct.pack("<QI", bits, crc(payload))


def qna9_stream(layout, w, h, payload, bits):
    hdr = bytearray(20)
    hdr[:4] = b"QNA9"; hdr[4] = 1; hdr[5] = layout; hdr[6] = 1; hdr[7] = 20
    struct.pack_into("<II", hdr, 8, w, h)
    struct.pack_into("<I", hdr, 16, crc(bytes(hdr[:16])))
    return bytes(hdr) + payload + struct.pack("<QI", bits, crc(payload))


def qny9_stream(w, h, flags, payload, bits):
    cw, ch = (w + 1) // 2, (h + 1) // 2
    rs = w * h + 2 * cw * ch
    hdr = bytearray(20)
    hdr[:4] = b"QNY9"; hdr[4] = 2; hdr[5] = 0; hdr[6] = flags; hdr[7] = 0
    struct.pack_into("<II", hdr, 8, w, h)
    struct.pack_into("<I", hdr, 16, rs)
    body = bytearray(hdr) + payload + struct.pack("<II", bits, 20 + len(payload) + 12)
    return bytes(body) + struct.pack("<I", crc(bytes(body)))


def resign_qny9(st):
    b = bytearray(st)
    struct.pack_into("<I", b, len(b) - 4, crc(bytes(b[:-4])))
    return bytes(b)


def fix_hdr_crc(st):
    b = bytearray(st)
    struct.pack_into("<I", b, 16, crc(bytes(b[:16])))
    return bytes(b)


class Bits:
    def __init__(self):
        self.bits = []

    def put(self, v, n):
        for i in range(n):
            self.bits.append((v >> i) & 1)

    def zero(self, n):
        self.bits.extend([0] * n)

    def out(self):
        by = bytearray((len(self.bits) + 7) // 8)
        for i, bit in enumerate(self.bits):
            if bit:
                by[i >> 3] |= 1 << (i & 7)
        return bytes(by), len(self.bits)


def negative_tests(summary):
    neg = {"total": 0, "rejected": 0, "valid_controls": 0, "valid_controls_ok": 0}
    NEG = os.path.join(TMP, "neg.qn")
    OUT = os.path.join(TMP, "neg.raw")

    def bad(st, label, fmt="keep"):
        neg["total"] += 1
        wb(NEG, st)
        rc, _, _ = run([QNREF, "decode", NEG, OUT, fmt])
        if rc != 0:
            neg["rejected"] += 1
        else:
            fail("negative accepted: " + label)

    def good(st, want, label, fmt="keep"):
        neg["valid_controls"] += 1
        wb(NEG, st)
        rc, _, err = run([QNREF, "decode", NEG, OUT, fmt])
        if rc == 0 and rb(OUT) == want:
            neg["valid_controls_ok"] += 1
        else:
            fail("valid control failed: " + label, (rc, err[:200]))

    # --- valid hand-built controls ----------------------------------------
    b = Bits(); b.put(1, 2); b.put(0, 8); pl, bits = b.out()
    good(qnrg_stream(8, 1, pl, bits), bytes(24), "qnrg 8x1 all-black 10-bit RUN")

    raw3 = bytes([100, 50, 10, 101, 50, 12, 102, 51, 12])
    b = Bits()
    for v in raw3:
        b.put(v, 8)
    pl, bits = b.out()
    good(qnrg_stream(3, 1, pl, bits), raw3, "qnrg 3x1 raw tail")

    b = Bits(); b.put(3, 3); b.put(1, 8); b.put(0, 8); pl, bits = b.out()
    good(qna9_stream(0, 8, 1, pl, bits), bytes(32), "qna9 rgba MASK INDEX slot0 initial (0,0,0,0)")
    bad(qnrg_stream(8, 1, pl, bits), "qnrg rgb INDEX slot0 uninitialised")

    b = Bits(); b.put(3, 3); b.put(1, 8); b.put(0x3F, 8); pl, bits = b.out()
    good(qna9_stream(0, 8, 1, pl, bits), bytes(32), "qna9 rgba MASK INDEX slot63 initial")
    bad(qnrg_stream(8, 1, pl, bits), "qnrg rgb INDEX slot63 uninitialised")

    b = Bits(); b.put(3, 3); b.put(1, 8); b.put(0xFF, 8)
    for v in (11, 22, 33, 44):
        b.put(v, 8)
    pl, bits = b.out()
    good(qna9_stream(0, 8, 1, pl, bits), bytes([11, 22, 33, 44]) * 8, "qna9 rgba QOI_OP_RGBA")
    bad(qnrg_stream(8, 1, pl, bits), "qnrg rgb QOI_OP_RGBA rejected")

    b = Bits(); b.put(3, 3); b.put(1, 8); b.put(0xFE, 8)
    for v in (1, 2, 3):
        b.put(v, 8)
    pl, bits = b.out()
    good(qna9_stream(0, 8, 1, pl, bits), bytes([1, 2, 3, 255]) * 8, "qna9 rgba QOI_OP_RGB keeps alpha")
    b = Bits(); b.put(3, 3); b.put(1, 8); b.put(0xFD, 8); pl, bits = b.out()
    bad(qna9_stream(0, 8, 1, pl, bits), "qna9 invalid QOI opcode 0xFD")
    bad(qnrg_stream(8, 1, pl, bits), "qnrg invalid QOI opcode 0xFD")

    U = bytes([1, 2, 3, 4, 5, 6, 7, 8])
    V = bytes([9, 10, 11, 12, 13, 14, 15, 16])
    b = Bits(); b.put(0, 4); b.put(1, 1)
    for x in U: b.put(x, 8)
    for x in V: b.put(x, 8)
    pl, bits = b.out()
    good(qny9_stream(16, 2, 4, pl, bits), bytes(32) + U + V, "qny9 rowcopy valid 16x2")

    b = Bits(); b.put(0, 4); b.put(0, 4); b.put(0, 4); pl, bits = b.out()
    good(qny9_stream(3, 1, 1, pl, bits), bytes(7), "qny9 short-tail GH zeros 3x1")

    b = Bits(); b.put(0, 4); b.put(0, 4); b.put(0, 4); b.put(0, 4); pl, bits = b.out()
    good(qny9_stream(18, 1, 1, pl, bits), bytes(36), "qny9 short-tail GH zeros 18x1")

    b = Bits(); b.put(14, 4); b.zero(4); b.put(4, 8)
    for _ in range(15): b.put(1, 1)
    for x in U: b.put(x, 8)
    for x in V: b.put(x, 8)
    pl, bits = b.out()
    good(qny9_stream(16, 1, 2, pl, bits), bytes([2]) * 16 + U + V, "qny9 tag14 canonical u=4 then zeros")

    b = Bits(); b.put(14, 4)
    for _ in range(16):
        b.put(1, 1); b.put(0, 6)
    for x in U: b.put(x, 8)
    for x in V: b.put(x, 8)
    pl, bits = b.out()
    good(qny9_stream(16, 1, 0, pl, bits), bytes(16) + U + V, "qny9 tag14 legacy Rice k=6 when flag off")

    b = Bits(); b.put(0, 4); b.put(1, 1)
    for x in U: b.put(x, 8)
    for x in V: b.put(x, 8)
    b.put(0, 4); b.put(1, 1)  # A plane: row 0 tag0, row 1 COPY_ROW
    pl, bits = b.out()
    good(qna9_stream(1, 16, 2, pl, bits), bytes(32) + U + V + bytes(32), "qna9 yuva rowcopy valid 16x2")

    # --- invalid hand-built semantic cases --------------------------------
    b = Bits(); b.put(7, 3); pl, bits = b.out()
    bad(qnrg_stream(8, 1, pl, bits), "qnrg COPY_UP on first row")

    b = Bits(); b.put(1, 2); b.put(1, 8); pl, bits = b.out()
    bad(qnrg_stream(8, 1, pl, bits), "qnrg RUN overruns row")

    b = Bits(); b.put(0, 4); b.put(0, 1); pl, bits = b.out()
    bad(qny9_stream(16, 2, 4, pl, bits), "qny9 rowcopy flag=0 then missing payload")

    b = Bits(); b.put(15, 4); b.put(1, 1); b.put(0, 4); pl, bits = b.out()
    bad(qny9_stream(16, 1, 0, pl, bits), "qny9 UP on first row")

    b = Bits(); b.put(0, 4); b.put(15, 4); b.put(1, 1); b.put(15, 4); pl, bits = b.out()
    bad(qny9_stream(16, 2, 0, pl, bits), "qny9 nested tag15")

    b = Bits(); b.put(15, 4); b.put(0, 1); b.put(1, 8); pl, bits = b.out()
    bad(qny9_stream(16, 1, 0, pl, bits), "qny9 RUN overruns row")

    b = Bits(); b.put(14, 4); b.zero(4); b.put(1, 8)
    for _ in range(15): b.put(1, 1)
    pl, bits = b.out()
    bad(qny9_stream(16, 1, 2, pl, bits), "qny9 tag14 escape u<4 noncanonical")

    b = Bits(); b.put(0, 4); b.put(15, 4); b.put(1, 1); b.put(0, 4); pl, bits = b.out()
    bad(qny9_stream(18, 1, 1, pl, bits), "qny9 short-tail UP on first row")

    b = Bits(); b.put(15, 4); b.put(1, 1); b.put(0, 4); pl, bits = b.out()
    bad(qna9_stream(1, 16, 2, pl, bits), "qna9 yuva UP on first row")

    # --- valid small streams, truncation/trailing and mutations -----------
    valid = {}
    wb(RAW_P, gen_rgb(13, 3, 3, "gradient", 5))
    run([QNREF, "encode", "rgb", "13", "3", "0", RAW_P, C99_P]); valid["qnrg"] = rb(C99_P)
    wb(RAW_P, gen_rgb(13, 3, 4, "gradient", 9))
    run([QNREF, "encode", "rgba", "13", "3", "0", RAW_P, C99_P]); valid["qna9_rgba"] = rb(C99_P)
    wb(RAW_P, gen_i420(13, 3, "gradient", 3, alpha=True))
    run([QNREF, "encode", "yuva", "13", "3", "0", RAW_P, C99_P]); valid["qna9_yuva"] = rb(C99_P)
    wb(RAW_P, gen_i420(13, 3, "gradient", 3, alpha=False))
    run([QNREF, "encode", "i420", "13", "3", "7", RAW_P, C99_P]); valid["qny9"] = rb(C99_P)

    for name, st in valid.items():
        for cut in range(len(st)):
            bad(st[:cut], "%s prefix %d/%d" % (name, cut, len(st)))
        for extra in (1, 2, 3, 7):
            bad(st + bytes(extra), "%s trailing %d" % (name, extra))

    def hmut(st, off, val, fmt="<I"):
        b = bytearray(st)
        if fmt == "<I":
            struct.pack_into(fmt, b, off, val)
        else:
            b[off] = val
        return fix_hdr_crc(bytes(b))

    for name, magic in (("qnrg", b"QNRG"), ("qna9_rgba", b"QNA9")):
        st = valid[name]
        b = bytearray(st); b[0] = ord("X"); bad(fix_hdr_crc(bytes(b)), name + " bad magic")
        bad(hmut(st, 4, 2, "B"), name + " bad version 2")
        bad(hmut(st, 5, 1, "B"), name + " unexpected layout 1")
        bad(hmut(st, 5, 2, "B"), name + " bad layout 2")
        bad(hmut(st, 6, 3, "B"), name + " bad flags 3")
        bad(hmut(st, 7, 19, "B"), name + " bad header_bytes 19")
        b = bytearray(st); b[16] ^= 1; bad(bytes(b), name + " bad header crc")
        bad(hmut(st, 8, 0, "<I"), name + " width 0")
        bad(hmut(st, 12, 0, "<I"), name + " height 0")
        b = bytearray(st); b[20] ^= 1; bad(bytes(b), name + " payload bit flip")
        b = bytearray(st); b[-1] ^= 1; bad(bytes(b), name + " tail crc flip")
        b = bytearray(st); oldbits = struct.unpack_from("<Q", b, len(b) - 12)[0]
        struct.pack_into("<Q", b, len(b) - 12, oldbits + 1); bad(bytes(b), name + " payload_bits +1")
        struct.pack_into("<Q", b, len(b) - 12, oldbits - 1 if oldbits else 0); bad(bytes(b), name + " payload_bits -1")

    st = valid["qny9"]
    b = bytearray(st); b[0] = ord("X"); bad(resign_qny9(bytes(b)), "qny9 bad magic")
    for off, val, label in ((4, 1, "version"), (5, 1, "layout"), (6, 8, "flags 8"), (6, 0x40, "flags 0x40"),
                            (7, 1, "reserved")):
        b = bytearray(st); b[off] = val; bad(resign_qny9(bytes(b)), "qny9 " + label)
    b = bytearray(st); struct.pack_into("<I", b, 8, 0); bad(resign_qny9(bytes(b)), "qny9 width 0")
    b = bytearray(st); struct.pack_into("<I", b, 12, 0); bad(resign_qny9(bytes(b)), "qny9 height 0")
    b = bytearray(st); old = struct.unpack_from("<I", b, 16)[0]; struct.pack_into("<I", b, 16, old + 1)
    bad(resign_qny9(bytes(b)), "qny9 raw_size +1")
    b = bytearray(st); oldt = struct.unpack_from("<I", b, len(b) - 8)[0]; struct.pack_into("<I", b, len(b) - 8, oldt + 1)
    bad(resign_qny9(bytes(b)), "qny9 total_bytes +1")
    b = bytearray(st); oldb = struct.unpack_from("<I", b, len(b) - 12)[0]; struct.pack_into("<I", b, len(b) - 12, oldb + 1)
    bad(resign_qny9(bytes(b)), "qny9 payload_bits +1")
    b = bytearray(st); b[-1] ^= 1; bad(bytes(b), "qny9 crc flip")
    b = bytearray(st); b[20] ^= 1; bad(resign_qny9(bytes(b)), "qny9 payload flip with valid crc")
    nbits = struct.unpack_from("<I", st, len(st) - 12)[0]
    rem = nbits & 7
    if rem == 0:
        fail("qny9 padding test needs a stream with padding bits")
    else:
        b = bytearray(st); b[-13] |= 1 << rem
        bad(resign_qny9(bytes(b)), "qny9 padding nonzero with valid crc")

    st = valid["qna9_yuva"]
    b = bytearray(st); b[5] = 0; bad(fix_hdr_crc(bytes(b)), "qna9 yuva layout forced 0")

    # --- out_format mismatch ------------------------------------------------
    bad(valid["qnrg"], "rgb decoded as rgba", "rgba")
    bad(valid["qnrg"], "rgb decoded as i420", "i420")
    bad(valid["qna9_rgba"], "rgba decoded as rgb", "rgb")
    bad(valid["qna9_yuva"], "yuva decoded as i420", "i420")
    bad(valid["qny9"], "i420 decoded as rgb", "rgb")

    summary["negative"] = neg


# --------------------------------------------------------------------------
def main():
    for exe in (QNREF, RGB8, YUV9, ALPHA9):
        if not os.path.isfile(exe):
            print("missing build artifact: " + exe, file=sys.stderr)
            return 2
    t0 = time.time()
    summary = {"schema": "qoi-next-c99ref-verification-v1", "build_dir": BUILD, "failures": [],
               "profile": "timebox" if os.environ.get("QN_C99REF_TIMEBOX") == "1" else "full",
               "started_epoch": int(time.time())}
    idx = build_raw_index()
    print("[1/6] synthetic RGB24/RGBA32/YUVA420P/I420 x flags 0..7 ...", flush=True)
    synthetic_tests(summary)
    print("      elapsed %.1fs, failures so far %d" % (time.time() - t0, len(FAILURES)), flush=True)
    print("[2/6] real RGB24 (59 holdout streams + 105 main) ...", flush=True)
    real_rgb(summary, idx)
    print("      elapsed %.1fs, failures so far %d" % (time.time() - t0, len(FAILURES)), flush=True)
    print("[3/6] real I420 (59 holdout + 175 main, flags 7; 2 images x flags 0..7) ...", flush=True)
    real_yuv(summary, idx)
    print("      elapsed %.1fs, failures so far %d" % (time.time() - t0, len(FAILURES)), flush=True)
    print("[4/6] real alpha (round3 15 + round9 27) x RGBA32/YUVA420P ...", flush=True)
    real_alpha(summary)
    print("      elapsed %.1fs, failures so far %d" % (time.time() - t0, len(FAILURES)), flush=True)
    print("[5/6] negative, truncation and constructed semantic tests ...", flush=True)
    negative_tests(summary)
    print("      elapsed %.1fs, failures so far %d" % (time.time() - t0, len(FAILURES)), flush=True)
    summary["elapsed_sec"] = round(time.time() - t0, 1)
    summary["failures"] = FAILURES
    summary["passed"] = len(FAILURES) == 0
    os.makedirs(RESULTS, exist_ok=True)
    with open(os.path.join(RESULTS, "summary.json"), "w", encoding="utf-8") as f:
        json.dump(summary, f, indent=1, ensure_ascii=False)
    print(json.dumps(summary, indent=1, ensure_ascii=False))
    print("FAILURES:", len(FAILURES))
    if FAILURES:
        for x in FAILURES[:30]:
            print("  -", x)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())