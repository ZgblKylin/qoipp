#!/usr/bin/env python3
# c99ref10 verification driver: synthetic matrix, real streams, negative/API checks.
# Build artifacts and temporary streams live under ignored bin/.../build-c99ref10.
import csv, glob, hashlib, json, os, random, re, struct, subprocess, sys, time, zlib

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "../../../.."))
CORE = os.path.join(ROOT, "research/qoi-next/c99ref10")
BUILD = os.environ.get("QN_C99REF10_BUILD", os.path.join(ROOT, "bin/qoi-next-research/build-c99ref10"))
QN = os.path.join(BUILD, "qnref")
RGB8 = os.path.join(BUILD, "rgb8_cli")
YUV9 = os.path.join(BUILD, "yuv9_tool")
RGBA10 = os.environ.get("QN_RGBA10_TOOL", os.path.join(ROOT, "bin/qoi-next-research/build-rgba10/rgba10_tool"))
YUVA10 = os.environ.get("QN_YUVA10_TOOL", os.path.join(ROOT, "bin/qoi-next-research/build-yuva10/yuva10_tool"))
QNC2 = os.path.join(BUILD, "qnc2_tool")
C10_STREAMS = os.path.join(ROOT, "bin/qoi-next-research/build-container10/streams")
RGBA_STREAMS = os.path.join(ROOT, "bin/qoi-next-research/build-rgba10/streams/rgba10")
YUVA_STREAMS = os.path.join(ROOT, "bin/qoi-next-research/build-yuva10/streams")
DATA = os.path.join(ROOT, "bin/qoi-next-research/data")
TMP = os.path.join(BUILD, "tmp")
RESULTS = os.path.join(CORE, "results")
os.makedirs(TMP, exist_ok=True)
os.makedirs(RESULTS, exist_ok=True)

OK, ERR_ARG, ERR_MAGIC, ERR_LEGACY, ERR_FLAGS, ERR_UNSUPPORTED, ERR_GRAMMAR, ERR_LIMIT = range(8)
ERR_DIMENSIONS, ERR_TRUNCATED, ERR_TRAILING, ERR_PADDING, ERR_CRC, ERR_BITS = range(8, 14)
ERR_PREFIX, ERR_RUN, ERR_CAPACITY = range(14, 17)
FAILS = []
def fail(label, detail=""):
    FAILS.append((label, str(detail)[:300]))
    print("FAIL", label, str(detail)[:300], flush=True)

def run(cmd, timeout=1800):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=timeout)
def rb(p):
    with open(p, "rb") as f: return f.read()
def wb(p, b):
    with open(p, "wb") as f: f.write(b)
def crc(b): return zlib.crc32(b) & 0xFFFFFFFF

def uleb(v):
    out = bytearray()
    while True:
        x = v & 127; v >>= 7
        if v: x |= 128
        out.append(x)
        if not v: return bytes(out)

def raw_len(fmt, w, h):
    cw, ch = (w + 1) // 2, (h + 1) // 2
    return {"rgb": w*h*3, "rgba": w*h*4, "i420": w*h + 2*cw*ch, "yuva": 2*w*h + 2*cw*ch}[fmt]

LF = {"rgb": 0x00, "rgba": 0x04, "i420": 0x01, "yuva": 0x05}
FMT_NUM = {"rgb": 0, "rgba": 1, "i420": 2, "yuva": 3, "yuvar": 3}

def qnc2_head(b):
    assert b[:4] == b"QNC2"
    lf = b[4]; pos = 5; vals = []
    for _ in range(2):
        v = 0
        for i in range(3):
            c = b[pos]; pos += 1
            v |= (c & 127) << (7 * i)
            if not (c & 128): break
        vals.append(v)
    return lf, vals[0], vals[1], pos

def qnc2_wrap(lf, w, h, payload, bits=None):
    if bits is not None:
        assert (bits + 7) // 8 == len(payload), "payload length vs bits"
        if bits % 8: assert (payload[-1] >> (bits % 8)) == 0, "padding nonzero"
    head = b"QNC2" + bytes([lf]) + uleb(w) + uleb(h)
    body = head + payload
    return body + struct.pack("<I", crc(body))

def qnc2_strip(b):
    lf, w, h, hs = qnc2_head(b)
    assert len(b) >= hs + 4
    assert crc(b[:-4]) == struct.unpack_from("<I", b, len(b) - 4)[0], "qnc2 crc"
    return lf, w, h, b[hs:-4], hs

def parse_qna9_v2(b, layout, flags):
    assert len(b) >= 32 and b[:4] == b"QNA9" and b[4] == 2 and b[5] == layout and b[6] == flags and b[7] == 20, "qna9 v2 header"
    assert crc(b[:16]) == struct.unpack_from("<I", b, 16)[0], "qna9 header crc"
    w, h = struct.unpack_from("<II", b, 8)
    bits = struct.unpack_from("<Q", b, len(b) - 12)[0]
    pcrc = struct.unpack_from("<I", b, len(b) - 4)[0]
    payload = b[20:-12]
    assert len(payload) == (bits + 7) // 8, "qna9 payload length"
    assert crc(payload) == pcrc, "qna9 payload crc"
    if bits % 8: assert (payload[-1] >> (bits % 8)) == 0, "qna9 padding"
    return w, h, bits, payload

def parse_qny9_flags7(b):
    assert len(b) >= 32 and b[:4] == b"QNY9" and b[4] == 2 and b[5] == 0 and b[6] == 7 and b[7] == 0, "qny9 header"
    w, h = struct.unpack_from("<II", b, 8)
    cw, ch = (w + 1) // 2, (h + 1) // 2
    assert struct.unpack_from("<I", b, 16)[0] == w * h + 2 * cw * ch, "qny9 raw_size"
    bits, total, pcrc = struct.unpack_from("<III", b, len(b) - 12)
    assert total == len(b), "qny9 total"
    payload = b[20:-12]
    assert len(payload) == (bits + 7) // 8 and 20 + len(payload) + 12 == len(b), "qny9 payload length"
    assert crc(b[:-4]) == pcrc, "qny9 crc"
    if bits % 8: assert (payload[-1] >> (bits % 8)) == 0, "qny9 padding"
    return w, h, bits, payload

def parse_qnrg(b):
    assert len(b) >= 32 and b[:4] == b"QNRG" and b[4] == 1 and b[5] == 0 and b[6] == 1 and b[7] == 20, "qnrg header"
    assert crc(b[:16]) == struct.unpack_from("<I", b, 16)[0], "qnrg header crc"
    w, h = struct.unpack_from("<II", b, 8)
    bits = struct.unpack_from("<Q", b, len(b) - 12)[0]
    payload = b[20:-12]
    assert len(payload) == (bits + 7) // 8, "qnrg payload length"
    assert crc(payload) == struct.unpack_from("<I", b, len(b) - 4)[0], "qnrg payload crc"
    if bits % 8: assert (payload[-1] >> (bits % 8)) == 0, "qnrg padding"
    return w, h, bits, payload

def gen_raw(fmt, w, h, pat, seed):
    if fmt in ("rgb", "rgba"):
        nch = 3 if fmt == "rgb" else 4
        rowb = w * nch
        rng = random.Random(seed * 131 + 7)
        out = bytearray()
        for y in range(h):
            if pat == 0: row = bytes(((x * 37 + seed * 11 + y * 13) & 255) for x in range(rowb))
            elif pat == 1: row = bytes(rng.randrange(256) for _ in range(rowb))
            elif pat == 2: row = bytes([(seed * 17 + 77) & 255]) * rowb
            elif pat == 3:
                if y > 0 and y % 2 == 1: row = bytes(out[-rowb:])
                else: row = bytes(((x * 13 + y * 29 + seed) & 255) for x in range(rowb))
            elif pat == 4: row = bytes(rng.choice([0, 0, 0, 255, 1, 254]) for _ in range(rowb))
            else:
                if y == 0: row = bytes(((x * 7 + seed) & 255) for x in range(rowb))
                else:
                    prev = out[-rowb:]
                    row = bytes((prev[i] + rng.choice([-2, -1, 0, 0, 1, 2])) & 255 for i in range(rowb))
            out += row
        return bytes(out)
    cw, ch = (w + 1) // 2, (h + 1) // 2
    planes = [(w, h), (cw, ch), (cw, ch)] + ([(w, h)] if fmt == "yuva" else [])
    out = bytearray()
    for pi, (pw, ph) in enumerate(planes):
        rng = random.Random(seed * 100 + pi * 17 + 7)
        prev = None
        for y in range(ph):
            if pat == 0: row = bytes(((x * 37 + seed * 11 + pi * 53 + y * 13) & 255) for x in range(pw))
            elif pat == 1: row = bytes(rng.randrange(256) for _ in range(pw))
            elif pat == 2: row = bytes([(seed * 17 + pi * 41 + 77) & 255]) * pw
            elif pat == 3:
                if y > 0 and y % 2 == 1: row = prev
                else: row = bytes(((x * 13 + y * 29 + seed + pi * 7) & 255) for x in range(pw))
            elif pat == 4: row = bytes(rng.choice([0, 0, 0, 255, 1, 254]) for _ in range(pw))
            else:
                if y == 0: row = bytes(((x * 5 + seed + pi * 11) & 255) for x in range(pw))
                else: row = bytes((prev[x] + rng.choice([-2, -1, 0, 0, 1, 2])) & 255 for x in range(pw))
            out += row; prev = row
    return bytes(out)

def core_line_summary():
    import importlib.util
    spec = importlib.util.spec_from_file_location("qn_count", os.path.join(CORE, "count_lines.py"))
    mod = importlib.util.module_from_spec(spec); spec.loader.exec_module(mod)
    core = os.path.join(CORE, "qoi_next.h")
    lines, code = mod.count_file(core)
    raw = open(core, "r", encoding="utf-8").read().split("\n")
    bounds = []
    for name, marker in mod.MARKERS:
        bounds.append(0 if marker == 0 else next(i for i, l in enumerate(raw) if marker in l))
    bounds.append(len(raw))
    modules = {}
    for k, (name, _) in enumerate(mod.MARKERS):
        modules[name] = sum(code[bounds[k]:bounds[k + 1]])
    lines_cli, code_cli = mod.count_file(os.path.join(CORE, "qnref.c"))
    return {"file": "qoi_next.h", "counted_nonblank_noncomment": sum(code), "physical": len(lines),
            "budget": 800, "within_budget": sum(code) <= 800, "margin": 800 - sum(code),
            "modules": modules, "optional_cli": {"file": "qnref.c", "counted_nonblank_noncomment": sum(code_cli),
            "physical": len(lines_cli), "in_budget": False},
            "method": "count_lines.py: strip // and /* */, count any remaining non-whitespace line"}

SYN_SIZES = [(1,1),(2,3),(3,2),(4,4),(7,5),(8,8),(9,7),(15,9),(16,16),(17,5),(18,3),(31,17),(33,4),(63,3),(127,5),(128,3),(129,2),(256,2),(257,1)]
SYN_EDGE = {"rgb": [(16384,2),(16385,2)], "rgba": [(12288,2),(12289,2)], "i420": [(65536,1),(65536,2)], "yuva": [(65536,1)]}

def synthetic_tests():
    st = {"cases": 0, "roundtrip_ok": 0, "ref_payload_equal": 0, "ref_cases": 0, "bytes_total": 0, "by_format": {}}
    for fmt in ("rgb", "rgba", "i420", "yuva"):
        fs = {"cases": 0, "roundtrip_ok": 0, "ref_payload_equal": 0}
        cases = [(w, h, pat) for (w, h) in SYN_SIZES for pat in range(6)]
        cases += [(w, h, pat) for (w, h) in SYN_EDGE[fmt] for pat in (2, 3)]
        for idx, (w, h, pat) in enumerate(cases):
            raw = gen_raw(fmt, w, h, pat, w * 1000 + h * 31 + pat * 7 + 3)
            assert len(raw) == raw_len(fmt, w, h)
            rawp = os.path.join(TMP, "syn.raw"); outp = os.path.join(TMP, "syn.qnc2"); refp = os.path.join(TMP, "syn.ref")
            wb(rawp, raw)
            st["cases"] += 1; fs["cases"] += 1
            p = run([QN, "roundtrip", fmt, str(w), str(h), rawp, outp])
            if p.returncode == 0:
                st["roundtrip_ok"] += 1; fs["roundtrip_ok"] += 1
            else:
                fail("synthetic roundtrip %s %dx%d pat%d" % (fmt, w, h, pat), p.stderr + p.stdout); continue
            q = rb(outp)
            lf, qw, qh, payload, hs = qnc2_strip(q)
            if (lf, qw, qh) != (LF[fmt], w, h): fail("synthetic header %s %dx%d" % (fmt, w, h))
            st["bytes_total"] += len(q)
            # independent C++ reference encode, compare payload bytes
            if fmt == "rgb":
                r = run([RGB8, "encode", str(w), str(h), rawp, refp])
                got = parse_qnrg(rb(refp)) if r.returncode == 0 else None
            elif fmt == "rgba":
                r = run([RGBA10, "encode", "--width", str(w), "--height", str(h), "--raw", rawp, "--out", refp])
                got = parse_qna9_v2(rb(refp), 0, 1) if r.returncode == 0 else None
            elif fmt == "i420":
                r = run([YUV9, "encode", "--raw", rawp, "--width", str(w), "--height", str(h), "--flags", "7", "--out", refp])
                got = parse_qny9_flags7(rb(refp)) if r.returncode == 0 else None
            else:
                r = run([YUVA10, "encode", "--width", str(w), "--height", str(h), "--raw", rawp, "--stream", refp])
                got = parse_qna9_v2(rb(refp), 1, 7) if r.returncode == 0 else None
            st["ref_cases"] += 1
            if got is None:
                fail("synthetic ref encode %s %dx%d pat%d" % (fmt, w, h, pat), r.stderr + r.stdout); continue
            rw, rh, rbits, rpayload = got
            if rw != w or rh != h or len(rpayload) != len(payload) or rpayload != payload:
                fail("synthetic ref payload %s %dx%d pat%d" % (fmt, w, h, pat), (len(payload), len(rpayload), rbits))
            else:
                st["ref_payload_equal"] += 1; fs["ref_payload_equal"] += 1
        st["by_format"][fmt] = fs
        print("synthetic", fmt, fs, flush=True)
    return st

def synthetic_rowrun_tests():
    st = {"cases": 0, "roundtrip_ok": 0, "rowrun_stream_equal_ref": 0, "base_stream_equal_ref": 0,
          "cpp_decode_rowrun_ok": 0, "cpp_decode_base_ok": 0}
    sizes = [(1,1),(2,3),(3,2),(7,5),(8,8),(9,7),(15,9),(16,16),(17,5),(18,3),(31,17),(33,4),
             (127,5),(128,3),(129,2),(256,2),(257,3),(65536,2)]
    for (w, h) in sizes:
        for pat in range(6):
            raw = gen_raw("yuva", w, h, pat, w * 1000 + h * 31 + pat * 7 + 3)
            rp = os.path.join(TMP, "rr.raw"); ours = os.path.join(TMP, "rr.ours"); ref = os.path.join(TMP, "rr.ref")
            base = os.path.join(TMP, "rr.base"); baseref = os.path.join(TMP, "rr.baseref")
            outp = os.path.join(TMP, "rr.cppout")
            wb(rp, raw); st["cases"] += 1
            p = run([QN, "roundtrip", "yuvar", str(w), str(h), rp, ours])
            if p.returncode != 0:
                fail("rowrun synthetic roundtrip %dx%d pat%d" % (w, h, pat), p.stderr[:160]); continue
            st["roundtrip_ok"] += 1
            lf, qw, qh, hs = qnc2_head(rb(ours))
            if (lf, qw, qh) != (0x0D, w, h): fail("rowrun header %dx%d" % (w, h)); continue
            p = run([QNC2, "encode", "--mode", "rowrun", "--w", str(w), "--h", str(h), "--raw", rp, "--stream", ref])
            if p.returncode != 0 or rb(ref) != rb(ours):
                fail("rowrun synthetic stream %dx%d pat%d" % (w, h, pat), p.stderr[:100]); continue
            st["rowrun_stream_equal_ref"] += 1
            p2 = run([QN, "encode", "yuva", str(w), str(h), rp, base])
            p3 = run([QNC2, "encode", "--mode", "base", "--w", str(w), "--h", str(h), "--raw", rp, "--stream", baseref])
            if p2.returncode != 0 or p3.returncode != 0 or rb(base) != rb(baseref):
                fail("base synthetic stream %dx%d pat%d" % (w, h, pat)); continue
            st["base_stream_equal_ref"] += 1
            d = run([QNC2, "decode", "--stream", ours, "--out", outp])
            if d.returncode == 0 and rb(outp) == raw: st["cpp_decode_rowrun_ok"] += 1
            else: fail("rowrun cpp decode %dx%d pat%d" % (w, h, pat), d.stderr[:120])
            d = run([QNC2, "decode", "--stream", base, "--out", outp])
            if d.returncode == 0 and rb(outp) == raw: st["cpp_decode_base_ok"] += 1
            else: fail("base cpp decode %dx%d pat%d" % (w, h, pat), d.stderr[:120])
    return st

def real_qnc2_alpha():
    mp, _ = alpha_raw_map()
    csvp = os.path.join(ROOT, "research/qoi-next/container10/results/comparison.csv")
    rows = {r["item"]: r for r in csv.DictReader(open(csvp))}
    st = {"items_expected": 45, "base": {}, "rowrun": {}, "old_qna9v2_yuva_total": 14344293}
    detail = []
    for mode, lf, fmt in (("base", 0x05, "yuva"), ("rowrun", 0x0D, "yuvar")):
        files = glob.glob(os.path.join(C10_STREAMS, "**", "*.qnc2-" + mode), recursive=True)
        col = "qnc2_base_bytes" if mode == "base" else "qnc2_rowrun_bytes"
        fs = {"streams_found": len(files), "tested": 0, "encode_equal": 0, "decode_ok": 0,
              "cpp_decode_ours_ok": 0, "csv_meta_ok": 0, "total_bytes": 0, "csv_total_bytes": 0}
        gotids = set(os.path.basename(x).split(".")[0] for x in files)
        if gotids != set(mp) or len(files) != 45:
            fail("qnc2 alpha set " + mode, (len(files), sorted(set(mp) - gotids)[:5]))
        for sp in sorted(files):
            iid = os.path.basename(sp).split(".")[0]
            w, h, _, yuraw = mp[iid]
            b = rb(sp)
            try:
                mlf, mw, mh, payload, hs = qnc2_strip(b)
            except AssertionError as e:
                fail("qnc2 stream parse %s %s" % (mode, iid), e); continue
            if (mlf, mw, mh) != (lf, w, h):
                fail("qnc2 geometry " + mode + " " + iid, (mlf, mw, mh, lf, w, h)); continue
            r = rows.get(iid)
            if r is None or int(r[col]) != len(b):
                fail("qnc2 csv bytes %s %s" % (mode, iid), (len(b), r.get(col) if r else None))
            else:
                fs["csv_meta_ok"] += 1
            ours = os.path.join(TMP, "c10.ours"); outp = os.path.join(TMP, "c10.out"); cppo = os.path.join(TMP, "c10.cppout")
            e = run([QN, "encode", fmt, str(w), str(h), yuraw, ours])
            enc_ok = e.returncode == 0 and rb(ours) == b
            d = run([QN, "decode", sp, outp, "yuva"])
            dec_ok = d.returncode == 0 and rb(outp) == rb(yuraw)
            dd = run([QNC2, "decode", "--stream", ours if os.path.exists(ours) else sp, "--out", cppo])
            cpp_ok = dd.returncode == 0 and rb(cppo) == rb(yuraw)
            if enc_ok: fs["encode_equal"] += 1
            else: fail("qnc2 encode equal %s %s" % (mode, iid), (e.stderr[:100], os.path.getsize(ours) if os.path.exists(ours) else -1, len(b)))
            if dec_ok: fs["decode_ok"] += 1
            else: fail("qnc2 decode %s %s" % (mode, iid), d.stderr[:160])
            if cpp_ok: fs["cpp_decode_ours_ok"] += 1
            else: fail("qnc2 cpp decode %s %s" % (mode, iid), dd.stderr[:160])
            fs["tested"] += 1; fs["total_bytes"] += len(b); fs["csv_total_bytes"] += int(r[col]) if r else 0
            detail.append({"id": iid, "mode": mode, "width": w, "height": h, "bytes": len(b),
                           "encode_equal": int(enc_ok), "decode_ok": int(dec_ok), "cpp_decode_ok": int(cpp_ok)})
        st[mode] = fs
    with open(os.path.join(RESULTS, "qnc2_alpha_actual.csv"), "w", newline="") as f:
        wri = csv.DictWriter(f, fieldnames=list(detail[0].keys())); wri.writeheader(); wri.writerows(detail)
    return st

def raw_index_suffix(suffix):
    idx = {}
    for base, dirs, files in os.walk(DATA):
        for f in files:
            if f.endswith(suffix): idx.setdefault(f[:-len(suffix)], os.path.join(base, f))
    return idx

def alpha_raw_map():
    rows = {r["item"]: r for r in csv.DictReader(open(os.path.join(ROOT, "bin/qoi-next-research/review-rate9/alpha.csv")))}
    mp = {}
    m3 = json.load(open(os.path.join(ROOT, "bin/qoi-next-research/build-alpha9/round3_alpha_rebuild/manifest.json")))
    for it in m3["items"]:
        mp[it["name"]] = (it["width"], it["height"], os.path.join(ROOT, it["files"]["rgba32.raw"]["path"]), os.path.join(ROOT, it["files"]["yuva420p.raw"]["path"]))
    m9 = json.load(open(os.path.join(ROOT, "bin/qoi-next-research/data/round9/alpha9_manifest.json")))
    for it in m9["items"]:
        mp[it["id"]] = (it["width"], it["height"], os.path.join(ROOT, it["raw"]["rgba32"]), os.path.join(ROOT, it["raw"]["yuva420p"]))
    for iid in ("r8game09", "r8game11", "r8win00"):
        rw = rows[iid]
        base = os.path.join(ROOT, "bin/qoi-next-research/build-alpha9/round8_alpha", iid)
        mp[iid] = (int(rw["w"]), int(rw["h"]), os.path.join(base, "rgba32.raw"), os.path.join(base, "yuva420p.raw"))
    return mp, rows

def real_alpha():
    mp, alpha_rows = alpha_raw_map()
    st = {"items_expected": 45, "rgba": {}, "yuva": {}, "old_total_bytes": {}, "qnc2_total_bytes": {}}
    detail = []
    ref_csv = {
        "rgba": os.path.join(ROOT, "research/qoi-next/rgba10/results/comparison.csv"),
        "yuva": os.path.join(ROOT, "research/qoi-next/yuva10/results/comparison.csv"),
    }
    for kind, layout, flags, lf, col_bytes, col_bits in (
        ("rgba", 0, 1, 0x04, "rgba10_bytes", "payload_bits"),
        ("yuva", 1, 7, 0x05, "v2_bytes", "v2_payload_bits"),
    ):
        rows = {r["id"]: r for r in csv.DictReader(open(ref_csv[kind]))}
        streams = []
        if kind == "rgba":
            streams = glob.glob(os.path.join(RGBA_STREAMS, "*.qna9v2-rgba"))
        else:
            streams = glob.glob(os.path.join(YUVA_STREAMS, "**", "*.qna9v2-yuva"), recursive=True)
        ids = sorted(os.path.basename(x).split(".")[0] for x in streams)
        fs = {"streams_found": len(streams), "ids_missing_raw": 0, "tested": 0, "decode_ok": 0,
              "encode_equal": 0, "ref_meta_ok": 0, "old_bytes": 0, "qnc2_bytes": 0, "payload_bits": 0,
              "header_bytes_sum": 0}
        if set(ids) != set(mp) or len(ids) != 45:
            fail("alpha stream set " + kind, (len(ids), len(mp), sorted(set(mp) - set(ids))[:5]))
        for sp in streams:
            iid = os.path.basename(sp).split(".")[0]
            if iid not in mp:
                fail("alpha raw missing " + iid); fs["ids_missing_raw"] += 1; continue
            w, h, *_ = mp[iid]
            rawp = mp[iid][2] if kind == "rgba" else mp[iid][3]
            b = rb(sp)
            try:
                sw, sh, bits, payload = parse_qna9_v2(b, layout, flags)
            except AssertionError as e:
                fail("alpha parse %s %s" % (iid, kind), e); continue
            r = rows.get(iid)
            if r is None or sw != w or sh != h:
                fail("alpha geometry/csv " + iid + " " + kind); continue
            if int(r[col_bytes]) != len(b) or int(r[col_bits]) != bits:
                fail("alpha csv metadata %s %s" % (iid, kind), (len(b), r[col_bytes], bits, r[col_bits]))
            else:
                fs["ref_meta_ok"] += 1
            mig = qnc2_wrap(lf, w, h, payload, bits)
            q = os.path.join(TMP, "alpha.qnc2"); outraw = os.path.join(TMP, "alpha.out"); c99p = os.path.join(TMP, "alpha.c99")
            wb(q, mig)
            d = run([QN, "decode", q, outraw, kind])
            dec_ok = d.returncode == 0 and rb(outraw) == rb(rawp)
            e = run([QN, "encode", kind, str(w), str(h), rawp, c99p])
            enc_ok = e.returncode == 0 and rb(c99p) == mig
            if dec_ok: fs["decode_ok"] += 1
            else: fail("alpha decode " + iid + " " + kind, d.stderr[:160])
            if enc_ok: fs["encode_equal"] += 1
            else: fail("alpha encode equal " + iid + " " + kind, (e.stderr[:100], os.path.getsize(c99p) if os.path.exists(c99p) else -1, len(mig)))
            fs["tested"] += 1; fs["old_bytes"] += len(b); fs["qnc2_bytes"] += len(mig)
            fs["payload_bits"] += bits; fs["header_bytes_sum"] += len(mig) - len(payload) - 4
            detail.append({"id": iid, "kind": kind, "width": w, "height": h, "payload_bits": bits,
                           "old_bytes": len(b), "qnc2_bytes": len(mig), "decode_ok": int(dec_ok), "encode_equal": int(enc_ok)})
            if fs["tested"] % 15 == 0: print("alpha", kind, fs["tested"], flush=True)
        st[kind] = fs
        st["old_total_bytes"][kind] = fs["old_bytes"]
        st["qnc2_total_bytes"][kind] = fs["qnc2_bytes"]
    with open(os.path.join(RESULTS, "alpha_actual.csv"), "w", newline="") as f:
        wri = csv.DictWriter(f, fieldnames=list(detail[0].keys())); wri.writeheader(); wri.writerows(detail)
    return st

def real_rgb():
    csvp = os.path.join(ROOT, "research/qoi-next/rgb8/results/rgb8_round8_holdout_streams.csv")
    rows = list(csv.DictReader(open(csvp)))
    ns = int(os.environ.get("QN_RGB_SAMPLE", "0") or 0)
    if ns: rows = sorted(rows, key=lambda r: int(r["raw_bytes"]))[:ns]
    idx = raw_index_suffix("_rgb24.raw")
    st = {"streams_expected": len(rows), "streams_total_available": 59, "tested": 0, "decode_ok": 0, "encode_equal": 0, "ref_meta_ok": 0,
          "c99_cpp_decode_ok": 0, "old_bytes": 0, "qnc2_bytes": 0, "payload_bits": 0}
    detail = []
    sdir = os.path.join(DATA, "round8/actual_rgb8/streams")
    for r in rows:
        iid = r["id"]; w = int(r["width"]); h = int(r["height"])
        sp = os.path.join(sdir, iid + ".rgb8"); rawp = idx[iid]
        b = rb(sp)
        try:
            sw, sh, bits, payload = parse_qnrg(b)
        except AssertionError as e:
            fail("rgb parse " + iid, e); continue
        meta_ok = sw == w and sh == h and len(b) == int(r["actual_bytes"]) and bits == int(r["payload_bits"]) and hashlib.sha256(b).hexdigest() == r["stream_sha256"]
        if not meta_ok: fail("rgb csv meta " + iid)
        else: st["ref_meta_ok"] += 1
        mig = qnc2_wrap(0x00, w, h, payload, bits)
        q = os.path.join(TMP, "rgb.qnc2"); outraw = os.path.join(TMP, "rgb.out"); c99p = os.path.join(TMP, "rgb.c99"); decp = os.path.join(TMP, "rgb.cppout")
        wb(q, mig)
        d = run([QN, "decode", q, outraw, "rgb"])
        dec_ok = d.returncode == 0 and rb(outraw) == rb(rawp)
        e = run([QN, "encode", "rgb", str(w), str(h), rawp, c99p])
        enc_ok = e.returncode == 0 and rb(c99p) == mig
        # C++ decoder reading the same payload wrapped back in QNRG (the C99 payload equals ref payload)
        wb(os.path.join(TMP, "rgb.back"), qnc2_to_qnrg(mig, bits))
        cppd = run([RGB8, "decode", os.path.join(TMP, "rgb.back"), decp])
        cpp_ok = cppd.returncode == 0 and rb(decp) == rb(rawp)
        if dec_ok: st["decode_ok"] += 1
        else: fail("rgb decode " + iid, d.stderr[:160])
        if enc_ok: st["encode_equal"] += 1
        else: fail("rgb encode equal " + iid)
        if cpp_ok: st["c99_cpp_decode_ok"] += 1
        else: fail("rgb cpp decode " + iid, cppd.stderr[:160])
        st["tested"] += 1; st["old_bytes"] += len(b); st["qnc2_bytes"] += len(mig); st["payload_bits"] += bits
        detail.append({"id": iid, "width": w, "height": h, "payload_bits": bits, "old_bytes": len(b), "qnc2_bytes": len(mig),
                       "decode_ok": int(dec_ok), "encode_equal": int(enc_ok), "cpp_decode_ok": int(cpp_ok)})
    with open(os.path.join(RESULTS, "rgb8_holdout.csv"), "w", newline="") as f:
        wri = csv.DictWriter(f, fieldnames=list(detail[0].keys())); wri.writeheader(); wri.writerows(detail)
    return st

def qnc2_to_qnrg(q, bits):
    lf, w, h, payload, hs = qnc2_strip(q)
    assert lf == 0x00
    head = bytearray(20)
    head[:4] = b"QNRG"; head[4] = 1; head[5] = 0; head[6] = 1; head[7] = 20
    struct.pack_into("<II", head, 8, w, h)
    struct.pack_into("<I", head, 16, crc(bytes(head[:16])))
    tail = struct.pack("<QI", bits, crc(payload))
    return bytes(head) + payload + tail

def i420_raw_for(iid, ridx):
    if iid in ridx: return ridx[iid]
    if iid.startswith("auto_cam"):
        return os.path.join(DATA, "round6/raw/auto", iid[len("auto_"):] + "_i420.raw")
    return None

def i420_suite(rows, bits_col, bytes_col, label, detail_name):
    ridx = raw_index_suffix("_i420.raw")
    total_rows_available = len(rows)
    st = {"rows_total_available": total_rows_available, "sampled_rows": 0, "raw_available": 0, "tested": 0, "c99_encode_stream_equal_ref": 0,
          "c99_decode_ref_ok": 0, "cpp_decode_c99_payload_ok": 0, "csv_expected_bytes_match": 0,
          "old_bytes": 0, "qnc2_bytes": 0, "payload_bits": 0, "csv_expected_bytes": 0}
    detail = []
    limit = int(os.environ.get("QN_I420_LIMIT", "0") or 0)
    if limit: rows = rows[:limit]
    stride = int(os.environ.get("QN_I420_STRIDE", "0") or 0)
    if stride and label == "i420": rows = rows[::stride]
    st["sampled_rows"] = len(rows)
    for n, r in enumerate(rows):
        iid = r["id"]; w = int(r["width"]); h = int(r["height"])
        rawp = i420_raw_for(iid, ridx)
        if not rawp or not os.path.exists(rawp) or os.path.getsize(rawp) != raw_len("i420", w, h):
            fail(label + " raw unavailable " + iid, rawp); continue
        st["raw_available"] += 1
        raw = rb(rawp)
        q = os.path.join(TMP, "i420.qnc2"); refp = os.path.join(TMP, "i420.yuv9"); outraw = os.path.join(TMP, "i420.out"); backp = os.path.join(TMP, "i420.back")
        e = run([QN, "encode", "i420", str(w), str(h), rawp, q])
        if e.returncode != 0:
            fail(label + " c99 encode " + iid, e.stderr[:160]); continue
        rr = run([YUV9, "encode", "--raw", rawp, "--width", str(w), "--height", str(h), "--flags", "7", "--out", refp])
        if rr.returncode != 0:
            fail(label + " yuv9 encode " + iid, rr.stderr[:160]); continue
        try:
            bw_, bh_, bits, payload = parse_qny9_flags7(rb(refp))
        except AssertionError as ex:
            fail(label + " parse " + iid, ex); continue
        if (bw_, bh_) != (w, h) or (bits_col and bits_col in r and bits != int(r[bits_col])):
            fail(label + " ref metadata " + iid, (bw_, bh_, bits, r.get(bits_col) if bits_col else None))
        mig = qnc2_wrap(0x01, w, h, payload, bits)
        c99 = rb(q)
        enc_eq = c99 == mig
        if enc_eq: st["c99_encode_stream_equal_ref"] += 1
        else: fail(label + " stream != ref " + iid, (len(c99), len(mig)))
        wb(os.path.join(TMP, "i420.mig"), mig)
        d = run([QN, "decode", os.path.join(TMP, "i420.mig"), outraw, "i420"])
        dec_ok = d.returncode == 0 and rb(outraw) == raw
        if dec_ok: st["c99_decode_ref_ok"] += 1
        else: fail(label + " c99 decode " + iid, d.stderr[:160])
        # C++ decoder on C99-produced payload, wrapped as QNY9 with its actual bit count.
        head = bytearray(20)
        head[:4] = b"QNY9"; head[4] = 2; head[5] = 0; head[6] = 7; head[7] = 0
        struct.pack_into("<II", head, 8, w, h)
        struct.pack_into("<I", head, 16, w * h + 2 * ((w + 1) // 2) * ((h + 1) // 2))
        back_payload = qnc2_strip(c99)[3]
        body = bytes(head) + back_payload
        total = len(body) + 12
        tail = struct.pack("<III", bits, total, crc(body + struct.pack("<II", bits, total)))
        wb(backp, body + tail)
        dd = run([YUV9, "decode", "--stream", backp, "--out", outraw])
        cpp_ok = dd.returncode == 0 and rb(outraw) == raw
        if cpp_ok: st["cpp_decode_c99_payload_ok"] += 1
        else: fail(label + " cpp decode " + iid, dd.stderr[:160])
        exp_bytes2 = int(r.get(bytes_col, "0") or 0)
        if exp_bytes2 and len(rb(refp)) != exp_bytes2:
            fail(label + " expected old bytes " + iid, (len(rb(refp)), exp_bytes2))
        if exp_bytes2 == len(rb(refp)): st["csv_expected_bytes_match"] += 1
        st["tested"] += 1; st["old_bytes"] += len(rb(refp)); st["qnc2_bytes"] += len(mig); st["payload_bits"] += bits
        if exp_bytes2: st["csv_expected_bytes"] += exp_bytes2
        detail.append({"id": iid, "width": w, "height": h, "payload_bits": bits,
                       "old_bytes": len(rb(refp)), "qnc2_bytes": len(mig),
                       "c99_enc_eq": int(enc_eq), "c99_dec_ok": int(dec_ok), "cpp_dec_ok": int(cpp_ok)})
        if (n + 1) % 25 == 0: print(label, n + 1, "/", len(rows), "bits", st["payload_bits"], flush=True)
    with open(os.path.join(RESULTS, detail_name), "w", newline="") as f:
        wri = csv.DictWriter(f, fieldnames=list(detail[0].keys())); wri.writeheader(); wri.writerows(detail)
    return st

def real_i420():
    rows = list(csv.DictReader(open(os.path.join(ROOT, "bin/qoi-next-research/review-rate8/i420.csv"))))
    return i420_suite(rows, "payload_bits", "tailTagRow", "i420", "i420_actual.csv")

def real_video():
    rows = list(csv.DictReader(open(os.path.join(ROOT, "research/qoi-next/yuv9/results/round9_newdata_flags7.csv"))))
    st = i420_suite(rows, "payload_bits", "encoded_bytes", "newvideo", "i420_newvideo.csv")
    st["note"] = "14 round9 new video frames, held out from the 306 table"
    return st

def bitpack(bits):
    out = bytearray(); acc = 0; n = 0
    for b in bits:
        acc |= (b & 1) << n; n += 1
        if n == 8: out.append(acc); acc = 0; n = 0
    if n: out.append(acc)
    return bytes(out)

def set_bits(value, n):
    return [(value >> i) & 1 for i in range(n)]

def decode_bytes(b, extra=None):
    p = os.path.join(TMP, "neg.qnc2"); o = os.path.join(TMP, "neg.out")
    wb(p, b)
    cmd = [QN, "decode", p, o] + (extra or [])
    r = run(cmd)
    m = re.search(r"status=(\d+)", r.stderr)
    if r.returncode == 0: return 0, (rb(o) if os.path.exists(o) else b"")
    return (int(m.group(1)) if m else -1), None

def header_status(b):
    p = os.path.join(TMP, "neg.qnc2"); wb(p, b)
    r = run([QN, "header", p])
    m = re.search(r"status=(\d+) width=(\d+) height=(\d+) format=(\d+) flags=(\d+) header_size=(\d+)", r.stdout)
    if not m: return None
    return {"status": int(m.group(1)), "width": int(m.group(2)), "height": int(m.group(3)), "format": int(m.group(4)), "flags": int(m.group(5)), "header_size": int(m.group(6))}

def negative_tests():
    st = {"prefixes": 0, "prefixes_rejected": 0, "bad_magic": 0, "legacy": 0, "flags": 0, "uleb": 0,
          "crc": 0, "trailing": 0, "padding": 0, "crafted_ok": 0, "crafted_rejects": 0, "mismatch_outfmt": 0,
          "api_ok": 0, "api_total": 0}
    # Build small valid streams for each format
    valid = {}
    for fmt, (w, h) in (("rgb", (3, 2)), ("rgba", (1, 1)), ("i420", (1, 1)), ("yuva", (2, 3))):
        raw = gen_raw(fmt, w, h, 0 if fmt != "rgba" else 0, 99)
        rp = os.path.join(TMP, "neg.raw"); op = os.path.join(TMP, "neg.valid")
        wb(rp, raw)
        r = run([QN, "encode", fmt, str(w), str(h), rp, op])
        assert r.returncode == 0, r.stderr
        valid[fmt] = rb(op)
        # prefix strict-rejection
        for cut in range(len(valid[fmt])):
            s, _ = decode_bytes(valid[fmt][:cut])
            st["prefixes"] += 1
            if s != 0: st["prefixes_rejected"] += 1
            else: fail("prefix accepted", (fmt, cut, len(valid[fmt])))
    # a valid ROWRUN stream joins prefix/CRC/trailing/header checks
    rrraw = gen_raw("yuva", 257, 3, 2, 99)
    rrp = os.path.join(TMP, "neg.rr.raw"); rro = os.path.join(TMP, "neg.rr.valid")
    wb(rrp, rrraw)
    rrenc = run([QN, "encode", "yuvar", "257", "3", rrp, rro])
    assert rrenc.returncode == 0, rrenc.stderr
    valid["yuvar"] = rb(rro)
    for cut in range(len(valid["yuvar"])):
        s, _ = decode_bytes(valid["yuvar"][:cut])
        st["prefixes"] += 1
        if s != 0: st["prefixes_rejected"] += 1
        else: fail("rowrun prefix accepted", cut)
    # magic handling
    for magic in (b"QNC1", b"QNRG", b"QNY8", b"QNY9", b"QNA9", b"QNXT"):
        s, _ = decode_bytes(magic + b"\x00" * 20)
        st["legacy"] += 1
        if s != ERR_LEGACY: fail("legacy magic", (magic, s))
    s, _ = decode_bytes(b"XXXX" + b"\x00" * 20)
    st["bad_magic"] += 1
    if s != ERR_MAGIC: fail("bad magic", s)
    s, _ = decode_bytes(b"QN")
    if s != ERR_TRUNCATED: fail("short magic", s)
    # layoutflags table
    for lf in (0x02, 0x03, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0E, 0x0F, 0x10, 0x40, 0x80, 0xFF):
        h = header_status(qnc2_wrap(lf, 1, 1, bytes(8)))
        st["flags"] += 1
        if not h or h["status"] != ERR_FLAGS: fail("flags table", (lf, h))
    h = header_status(qnc2_wrap(0x0D, 1, 1, bytes(8)))
    st["api_total"] += 1
    if not h or h["status"] != 0 or h["flags"] != 1 or h["format"] != 3: fail("ROWRUN header accepted", h)
    else: st["api_ok"] += 1
    # ULEB128 canonical/limits
    uleb_cases = [
        (b"QNC2\x00\x81\x00\x01" + bytes(8), ERR_GRAMMAR, "w non-shortest"),
        (b"QNC2\x00\x01\x80\x00" + bytes(8), ERR_GRAMMAR, "h non-shortest"),
        (b"QNC2\x00\x00\x01" + bytes(8), ERR_DIMENSIONS, "w zero"),
        (b"QNC2\x00\x01\x00" + bytes(8), ERR_DIMENSIONS, "h zero"),
        (b"QNC2\x00" + uleb(65537) + b"\x01" + bytes(8), ERR_LIMIT, "w>65536"),
        (b"QNC2\x00\x81\x80\x80\x00\x01" + bytes(8), ERR_LIMIT, "4-byte varint"),
        (b"QNC2\x00\x80", ERR_TRUNCATED, "truncated varint"),
        (b"QNC2\x00\x80\x80\x80" + bytes(8), ERR_LIMIT, "unterminated 3-byte varint"),
        (b"QNC2\x04" + uleb(65536) + uleb(65536) + bytes(8), ERR_LIMIT, "raw>4GiB"),
    ]
    for b, want, name in uleb_cases:
        h = header_status(b); st["uleb"] += 1
        if not h or h["status"] != want: fail("uleb " + name, (want, h))
    for w, hh, want_hs in ((1, 1, 7), (127, 3, 7), (128, 4, 8), (255, 256, 9), (65536, 1, 9), (65536, 16384, 11)):
        b = b"QNC2\x00" + uleb(w) + uleb(hh) + bytes(8)
        h = header_status(b); st["api_total"] += 1
        if h and h["status"] == 0 and h["header_size"] == want_hs and h["width"] == w and h["height"] == hh:
            st["api_ok"] += 1
        else: fail("header sizes", (w, hh, want_hs, h))
    # own stream header parse vs actual header
    for fmt, b in valid.items():
        lf, w, h, payload, hs = qnc2_strip(b)
        hinfo = header_status(b); st["api_total"] += 1
        if hinfo and hinfo["status"] == 0 and hinfo["header_size"] == hs and hinfo["format"] == FMT_NUM[fmt] and hinfo["flags"] == (1 if fmt == "yuvar" else 0) and hinfo["width"] == w and hinfo["height"] == h:
            st["api_ok"] += 1
        else: fail("header parse " + fmt, hinfo)
    # CRC / trailing / padding
    for fmt, b in valid.items():
        bad = bytearray(b); bad[-1] ^= 0x01
        s, _ = decode_bytes(bytes(bad)); st["crc"] += 1
        if s != ERR_CRC: fail("crc " + fmt, s)
        s, _ = decode_bytes(b + b"\x00")
        if s != ERR_TRAILING: fail("trailing zero " + fmt, s)
        s, _ = decode_bytes(b + b"\xff")
        if s != ERR_TRAILING: fail("trailing ff " + fmt, s)
        st["trailing"] += 2
        # flip each high unused bit of the last payload byte with recomputed CRC and classify
        hs = qnc2_head(b)[3]; plen = len(b) - hs - 4
        for k in range(7, 0, -1):
            if (b[hs + plen - 1] >> k) & 1: continue
            nb = bytearray(b); nb[hs + plen - 1] |= (1 << k)
            struct.pack_into("<I", nb, len(nb) - 4, crc(bytes(nb[:-4])))
            s, _ = decode_bytes(bytes(nb))
            if s == ERR_PADDING:
                st["padding"] += 1
    # out_format mismatch (ARG)
    for fmt, other in (("rgba", "rgb"), ("rgb", "rgba"), ("i420", "yuva"), ("yuva", "i420")):
        r = run([QN, "decode", os.path.join(TMP, "neg.valid"), os.path.join(TMP, "neg.out"), other])
        # make file for fmt and decode with wrong expected output format
        p = os.path.join(TMP, "neg.fmt"); wb(p, valid[fmt])
        r = run([QN, "decode", p, os.path.join(TMP, "neg.out"), other])
        m = re.search(r"status=(\d+)", r.stderr); s = int(m.group(1)) if m else 0
        st["mismatch_outfmt"] += 1
        if s != ERR_ARG: fail("out_format mismatch " + fmt, s)
    # crafted streams
    lit = lambda v, n: set_bits(v, n)
    # RGBA 1x1: same=0 then 17-bit color ref slot 0 -> zero slot RGB=0, A=0x80
    bits = [0] + lit(0xC0, 8) + [0] + lit(0x80, 8)
    b = qnc2_wrap(0x04, 1, 1, bitpack(bits))
    s, out = decode_bytes(b); st["crafted_ok"] += 1
    if s != 0 or out != b"\x00\x00\x00\x80": fail("crafted rgba ref17 zero slot", (s, out))
    # RGBA invalid QOI 0xE0
    b = qnc2_wrap(0x04, 1, 1, bitpack([0] + lit(0xE0, 8)))
    s, _ = decode_bytes(b); st["crafted_rejects"] += 1
    if s == 0: fail("crafted rgba 0xE0 accepted")
    # I420 1x1 all-zero tags for Y,U,V
    b = qnc2_wrap(0x01, 1, 1, bitpack(lit(0, 12)))
    s, out = decode_bytes(b); st["crafted_ok"] += 1
    if s != 0 or out != b"\x00\x00\x00": fail("crafted i420 zero", (s, out))
    # I420 first-row UP: Y tag15 ext1 body0 then U/V tag0
    bits = [1,1,1,1] + [1] + lit(0, 4) + lit(0, 4) + lit(0, 4)
    b = qnc2_wrap(0x01, 1, 1, bitpack(bits))
    s, _ = decode_bytes(b); st["crafted_rejects"] += 1
    if s == 0: fail("crafted i420 first-row UP accepted")
    # I420 tag14 escape u<4 (first Y sample 0000 00000000)
    bits = [0,1,1,1] + [0,0,0,0] + lit(0, 8) + lit(0, 8)
    b = qnc2_wrap(0x01, 1, 1, bitpack(bits))
    s, _ = decode_bytes(b); st["crafted_rejects"] += 1
    if s == 0: fail("crafted i420 tag14 noncanonical accepted")
    # RGBA 8x1 RUN count 256 exceeds remaining groups
    bits = [1,0] + lit(0xFF, 8)
    b = qnc2_wrap(0x04, 8, 1, bitpack(bits))
    s, _ = decode_bytes(b); st["crafted_rejects"] += 1
    if s == 0: fail("crafted rgba run over row accepted")
    # RGBA COPY_UP at y=0
    b = qnc2_wrap(0x04, 8, 1, bitpack([1,1,1]))
    s, _ = decode_bytes(b); st["crafted_rejects"] += 1
    if s == 0: fail("crafted rgba copy_up first row accepted")
    # ROWRUN positive: four CONST_RUN tokens, one per 1x1 plane (Y=1,U=2,V=3,A=4)
    bits = []
    for v in (1, 2, 3, 4): bits += [1, 1] + lit(v, 8) + [1]
    b = qnc2_wrap(0x0D, 1, 1, bitpack(bits))
    s, out = decode_bytes(b); st["crafted_ok"] += 1
    if s != 0 or out != b"\x01\x02\x03\x04": fail("crafted rowrun const", (s, out))
    # ROWRUN positive: coded zero row then REPEAT_RUN(1) for Y/A (w=1,h=2); U/V single coded rows
    bits = [0] + lit(0, 4) + [1, 0, 1] + ([0] + lit(0, 4)) * 3 + [1, 0, 1]
    b = qnc2_wrap(0x0D, 1, 2, bitpack(bits))
    s, out = decode_bytes(b); st["crafted_ok"] += 1
    if s != 0 or out != bytes(6): fail("crafted rowrun repeat", (s, out))
    # ROWRUN errors: REPEAT at y=0, CONST n>ph, gamma k>16
    b = qnc2_wrap(0x0D, 1, 1, bitpack([1, 0, 1]))
    s, _ = decode_bytes(b); st["crafted_rejects"] += 1
    if s != ERR_PREFIX: fail("rowrun repeat y0 code", s)
    b = qnc2_wrap(0x0D, 1, 1, bitpack([1, 1] + lit(0, 8) + [0, 1, 0]))
    s, _ = decode_bytes(b); st["crafted_rejects"] += 1
    if s != ERR_RUN: fail("rowrun const overrun code", s)
    b = qnc2_wrap(0x0D, 1, 1, bitpack([1, 1] + lit(0, 8) + [0] * 17 + [1]))
    s, _ = decode_bytes(b); st["crafted_rejects"] += 1
    if s != ERR_RUN: fail("rowrun gamma>16 code", s)
    return st

def main():
    sections = sys.argv[1:] or ["synthetic", "rowrun", "real_rgb", "real_alpha", "real_qnc2", "real_i420", "real_video", "negative"]
    summary = {"task": "task-53", "tree": "tree-c5b3dc507eab6ee3", "baseline": "ac9996f",
               "started": time.strftime("%Y-%m-%dT%H:%M:%S%z")}
    for sec in sections:
        t0 = time.time()
        print("== section", sec, flush=True)
        if sec == "synthetic": summary["synthetic"] = synthetic_tests()
        elif sec == "real_rgb": summary["real_rgb"] = real_rgb()
        elif sec == "rowrun": summary["synthetic_rowrun"] = synthetic_rowrun_tests()
        elif sec == "real_alpha": summary["real_alpha"] = real_alpha()
        elif sec == "real_qnc2": summary["real_qnc2"] = real_qnc2_alpha()
        elif sec == "real_i420": summary["real_i420"] = real_i420()
        elif sec == "real_video": summary["real_video"] = real_video()
        elif sec == "negative": summary["negative"] = negative_tests()
        else: raise SystemExit("unknown section " + sec)
        print("== done", sec, "%.1fs" % (time.time() - t0), flush=True)
    summary["core_lines"] = core_line_summary()
    summary["failures"] = len(FAILS)
    summary["failure_detail"] = FAILS[:50]
    summary["finished"] = time.strftime("%Y-%m-%dT%H:%M:%S%z")
    name = os.environ.get("QN_SUMMARY_NAME", "summary.json")
    with open(os.path.join(RESULTS, name), "w") as f:
        json.dump(summary, f, indent=2, ensure_ascii=False)
    print(json.dumps(summary, ensure_ascii=False)[:2000], flush=True)
    print("FAILURES", len(FAILS), flush=True)
    for lab, det in FAILS[:20]: print("  ", lab, det, flush=True)
    return 0 if not FAILS else 1

if __name__ == "__main__":
    sys.exit(main())