#!/usr/bin/env python3
# c99ref12 verification driver: simplified 798-line C99 core, actual stream SHAs, regression, negative checks.
# Build artifacts and temporary streams live under ignored bin/.../build-c99ref12.
import csv, glob, hashlib, json, os, random, re, struct, subprocess, sys, time, zlib

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "../../../.."))
CORE = os.path.join(ROOT, "research/qoi-next/c99ref12")
BUILD = os.environ.get("QN_C99REF12_BUILD", os.path.join(ROOT, "bin/qoi-next-research/build-c99ref12"))
QN = os.path.join(BUILD, "qnref")
QN873 = os.path.join(BUILD, "qnref873")
QN_B6 = os.path.join(BUILD, "qnref_b6")
QN_B10 = os.path.join(BUILD, "qnref_b10")
RGB8 = os.path.join(BUILD, "rgb8_cli")
YUV9 = os.path.join(BUILD, "yuv9_tool")
RGBA11 = os.path.join(BUILD, "rgba11_tool_ref")
YUVA11 = os.path.join(BUILD, "yuva11_tool_ref")
RGBA11_DIR = os.path.join(ROOT, "bin/qoi-next-research/build-rgba11")
RGBA11_CSV = os.path.join(ROOT, "research/qoi-next/rgba11/results/comparison.csv")
YUVA11_CSV = os.path.join(ROOT, "research/qoi-next/yuva11/results/comparison.csv")
DATA = os.path.join(ROOT, "bin/qoi-next-research/data")
TMP = os.environ.get("QN_TMP_DIR", os.path.join(BUILD, "tmp"))
RESULTS = os.path.join(CORE, "results")
ROUND11_RAW = os.path.join(ROOT, "bin/qoi-next-research/build-round11-newdata/raw")
ROUND11_CAND_CSV = os.path.join(ROOT, "research/qoi-next/round11-newdata/results/r11_candidates_actual.csv")
ROUND11_ITEMS_CSV = os.path.join(ROOT, "research/qoi-next/round11-newdata/results/r11_items.csv")
os.makedirs(TMP, exist_ok=True)
os.makedirs(RESULTS, exist_ok=True)

OK, ERR_ARG, ERR_MAGIC, ERR_LEGACY, ERR_FLAGS, ERR_UNSUPPORTED, ERR_GRAMMAR, ERR_LIMIT = range(8)
ERR_DIMENSIONS, ERR_TRUNCATED, ERR_TRAILING, ERR_PADDING, ERR_CRC, ERR_BITS = range(8, 14)
ERR_PREFIX, ERR_RUN, ERR_CAPACITY = range(14, 17)
FAILS = []
CROSS873 = {}
NEG_DUAL = {"decode_calls": 0, "status_equal": 0, "success_output_equal": 0, "header_calls": 0, "header_equal": 0}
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

def old_check(group, label, fmt, w, h, rawp, raw, cand):
    """Dual-check a candidate stream against the original 873-line reference."""
    if not os.path.exists(QN873):
        CROSS873["skipped_no_qnref873"] = CROSS873.get("skipped_no_qnref873", 0) + 1
        return
    g = CROSS873.setdefault(group, {"cases": 0, "encode_equal": 0, "old_decodes_candidate_ok": 0, "candidate_decodes_old_ok": 0})
    g["cases"] += 1
    oldp = os.path.join(TMP, "x873.old.qnc2"); candp = os.path.join(TMP, "x873.cand.qnc2")
    oldout = os.path.join(TMP, "x873.old.out"); candout = os.path.join(TMP, "x873.cand.out")
    for x in (oldp, candp, oldout, candout):
        if os.path.exists(x): os.remove(x)
    outfmt = "yuva" if fmt == "yuvar" else fmt
    wb(candp, cand)
    e = run([QN873, "encode", fmt, str(w), str(h), rawp, oldp])
    enc_eq = e.returncode == 0 and os.path.exists(oldp) and rb(oldp) == cand
    if enc_eq: g["encode_equal"] += 1
    else: fail("old873 encode != candidate " + label, (e.stderr[:120], os.path.getsize(oldp) if os.path.exists(oldp) else -1, len(cand)))
    d1 = run([QN873, "decode", candp, oldout, outfmt])
    old_dec_ok = d1.returncode == 0 and os.path.exists(oldout) and rb(oldout) == raw
    if old_dec_ok: g["old_decodes_candidate_ok"] += 1
    else: fail("old873 decode candidate stream " + label, d1.stderr[:160])
    if e.returncode == 0:
        d2 = run([QN, "decode", oldp, candout, outfmt])
        cand_dec_ok = d2.returncode == 0 and os.path.exists(candout) and rb(candout) == raw
        if cand_dec_ok: g["candidate_decodes_old_ok"] += 1
        else: fail("candidate decode old873 stream " + label, d2.stderr[:160])
    else:
        fail("old873 encode failed " + label, e.stderr[:160])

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

LF = {"rgb": 0x00, "rgba": 0x24, "i420": 0x01, "yuva": 0x15}
FMT_NUM = {"rgb": 0, "rgba": 1, "i420": 2, "yuva": 3}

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

def parse_kv(text):
    return {k: int(v) for k, v in re.findall(r"(\w+)=(-?\d+)", text)}

SYN_SIZES = [(1,1),(2,3),(3,2),(4,4),(7,5),(8,8),(9,7),(15,9),(16,16),(17,5),(18,3),(31,17),(33,4),(63,3),(127,5),(128,3),(129,2),(256,2),(257,1)]
SYN_EDGE = {"rgb": [(16384,2),(16385,2)], "rgba": [(12288,2),(12289,2)], "i420": [(65536,1),(65536,2)], "yuva": [(65536,1)]}

def synthetic_tests():
    st = {"cases": 0, "roundtrip_ok": 0, "ref_payload_equal": 0, "ref_cases": 0, "bytes_total": 0, "by_format": {}}
    rstats = {"qoi_index2": 0, "qoi_ref17": 0, "qoi_index": 0, "qoi_diff": 0, "qoi_luma": 0, "qoi_rgb": 0, "qoi_rgba": 0, "gw8_groups": 0, "mask_groups": 0, "copy_up_groups": 0, "run_groups": 0}
    ystats = {"gap8_blocks": 0, "gap8_full_blocks": 0, "gap8_tail_blocks": 0, "gap8_left_blocks": 0, "gap8_up_blocks": 0, "gap8_nonzero_samples": 0}
    for fmt in ("rgb", "rgba", "i420", "yuva"):
        fs = {"cases": 0, "roundtrip_ok": 0, "ref_payload_equal": 0, "ref_cases": 0}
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
            old_check("synthetic_" + fmt, "%s %dx%d pat%d" % (fmt, w, h, pat), fmt, w, h, rawp, raw, q)
            if (lf, qw, qh) != (LF[fmt], w, h): fail("synthetic header %s %dx%d" % (fmt, w, h), (lf, lf, qw, qh))
            st["bytes_total"] += len(q)
            fs["ref_cases"] += 1; st["ref_cases"] += 1
            if fmt == "rgb":
                r = run([RGB8, "encode", str(w), str(h), rawp, refp])
                try:
                    rw, rh, rbits, rpayload = parse_qnrg(rb(refp)) if r.returncode == 0 else (None,)*4
                except AssertionError as ex:
                    fail("synthetic ref parse rgb %dx%d pat%d" % (w, h, pat), ex); continue
                got = None if rw is None else (rw, rh, rbits, rpayload)
            elif fmt == "rgba":
                r = run([RGBA11, "encode", "--profile", "b8", "--raw", rawp, "--width", str(w), "--height", str(h), "--out", refp])
                got = None
                if r.returncode == 0:
                    try:
                        j = json.loads(r.stdout.strip().splitlines()[-1])["stats"]
                        for k in rstats: rstats[k] += int(j.get(k, 0))
                    except Exception as ex:
                        fail("rgba11 ref stats %dx%d pat%d" % (w, h, pat), ex)
                    rb_ = rb(refp)
                    if rb_ != q: fail("synthetic ref stream rgba %dx%d pat%d" % (w, h, pat), (len(q), len(rb_)))
                    else: got = True
            elif fmt == "i420":
                r = run([YUV9, "encode", "--raw", rawp, "--width", str(w), "--height", str(h), "--flags", "7", "--out", refp])
                try:
                    rw, rh, rbits, rpayload = parse_qny9_flags7(rb(refp)) if r.returncode == 0 else (None,)*4
                except AssertionError as ex:
                    fail("synthetic ref parse i420 %dx%d pat%d" % (w, h, pat), ex); continue
                got = None if rw is None else (rw, rh, rbits, rpayload)
            else:
                r = run([YUVA11, "encode", "--mode", "gap8", "--w", str(w), "--h", str(h), "--raw", rawp, "--stream", refp, "--stats"])
                got = None
                if r.returncode == 0:
                    kv = parse_kv(r.stdout)
                    for k in ystats: ystats[k] += int(kv.get(k, 0))
                    rb_ = rb(refp)
                    if rb_ != q: fail("synthetic ref stream yuva %dx%d pat%d" % (w, h, pat), (len(q), len(rb_)))
                    else: got = True
            if fmt in ("rgb", "i420"):
                if got is None:
                    fail("synthetic ref encode %s %dx%d pat%d" % (fmt, w, h, pat), r.stderr + r.stdout); continue
                rw, rh, rbits, rpayload = got
                if rw != w or rh != h or len(rpayload) != len(payload) or rpayload != payload:
                    fail("synthetic ref payload %s %dx%d pat%d" % (fmt, w, h, pat), (len(payload), len(rpayload), rbits))
                else:
                    st["ref_payload_equal"] += 1; fs["ref_payload_equal"] += 1
            else:
                if got is True:
                    st["ref_payload_equal"] += 1; fs["ref_payload_equal"] += 1
            if (idx + 1) % 120 == 0: print("synthetic", fmt, idx + 1, "/", len(cases), flush=True)
        st["by_format"][fmt] = fs
        print("synthetic", fmt, fs, flush=True)
    st["rgba11_ref_stats"] = rstats
    st["yuva11_ref_stats"] = ystats
    return st

def rgba_palette_extras():
    st = {"cases": 0, "encode_equal": 0, "roundtrip_ok": 0, "index2_total": 0, "index_total": 0, "mask_groups": 0, "gw8_groups": 0}
    sizes = [(8, 8), (16, 16), (33, 17), (64, 24), (127, 5), (128, 32)]
    for ci, (w, h) in enumerate(sizes):
        rng = random.Random(9100 + ci)
        pal = [rng.randrange(1 << 32) for _ in range(256)]
        out = bytearray()
        for y in range(h):
            for x in range(w):
                v = pal[(x * 7 + y * 13 + (ci * 31)) & 255]
                if (x + y) % 11 == 0: v = 0x12345678
                if (x + y) % 17 == 0: v = 0x00000000
                out += struct.pack(">I", v)
        raw = bytes(out); rawp = os.path.join(TMP, "pal.raw"); outp = os.path.join(TMP, "pal.qnc2"); refp = os.path.join(TMP, "pal.ref")
        wb(rawp, raw); st["cases"] += 1
        p = run([QN, "encode", "rgba", str(w), str(h), rawp, outp])
        r = run([RGBA11, "encode", "--profile", "b8", "--raw", rawp, "--width", str(w), "--height", str(h), "--out", refp])
        if p.returncode or r.returncode or rb(outp) != rb(refp):
            fail("rgba palette encode %dx%d" % (w, h), (p.stderr, r.stderr)); continue
        st["encode_equal"] += 1
        old_check("rgba_palette", "%dx%d" % (w, h), "rgba", w, h, rawp, raw, rb(outp))
        j = json.loads(r.stdout.strip().splitlines()[-1])["stats"]
        st["index2_total"] += int(j.get("qoi_index2", 0)); st["index_total"] += int(j.get("qoi_index", 0))
        st["mask_groups"] += int(j.get("mask_groups", 0)); st["gw8_groups"] += int(j.get("gw8_groups", 0))
        d = run([QN, "decode", outp, os.path.join(TMP, "pal.out"), "rgba"])
        if d.returncode == 0 and rb(os.path.join(TMP, "pal.out")) == raw: st["roundtrip_ok"] += 1
        else: fail("rgba palette decode %dx%d" % (w, h), d.stderr)
    return st

def gen_gap8_raw(w, h, seed):
    cw, ch = (w + 1) // 2, (h + 1) // 2
    planes = [(w, h), (cw, ch), (cw, ch), (w, h)]
    out = bytearray()
    for pi, (pw, ph) in enumerate(planes):
        base = (seed * 13 + pi * 47) & 255
        for y in range(ph):
            row = bytearray([base]) * pw
            pos = 3 + 6 * (y & 1)
            step = max(8, min(24, pw // 2))
            while pos < pw:
                row[pos] = (base + 0x55 + (y % 3)) & 255
                pos += step
            if y > 0 and bytes(row) == bytes(prev): row[0] = (row[0] + 1) & 255
            prev = row
            out += bytes(row)
    return bytes(out)

def gap8_extras():
    st = {"cases": 0, "encode_equal": 0, "roundtrip_ok": 0, "ref_stats": {"gap8_blocks": 0, "gap8_full_blocks": 0, "gap8_tail_blocks": 0, "gap8_left_blocks": 0, "gap8_up_blocks": 0, "gap8_nonzero_samples": 0}}
    for ci, (w, h) in enumerate([(32, 3), (48, 4), (64, 3), (65, 5), (96, 7), (127, 5), (128, 16), (129, 3), (257, 5), (512, 3)]):
        raw = gen_gap8_raw(w, h, 300 + ci); rawp = os.path.join(TMP, "gap.raw"); outp = os.path.join(TMP, "gap.ours"); refp = os.path.join(TMP, "gap.ref")
        wb(rawp, raw); st["cases"] += 1
        p = run([QN, "encode", "yuva", str(w), str(h), rawp, outp])
        r = run([YUVA11, "encode", "--mode", "gap8", "--w", str(w), "--h", str(h), "--raw", rawp, "--stream", refp, "--stats"])
        if p.returncode or r.returncode or rb(outp) != rb(refp):
            fail("gap8 extras encode %dx%d" % (w, h), (p.stderr, r.stderr)); continue
        st["encode_equal"] += 1
        old_check("gap8_extras", "%dx%d" % (w, h), "yuva", w, h, rawp, raw, rb(outp))
        kv = parse_kv(r.stdout)
        for k in st["ref_stats"]: st["ref_stats"][k] += int(kv.get(k, 0))
        d = run([QN, "decode", refp, os.path.join(TMP, "gap.out"), "yuva"])
        if d.returncode == 0 and rb(os.path.join(TMP, "gap.out")) == raw: st["roundtrip_ok"] += 1
        else: fail("gap8 extras decode %dx%d" % (w, h), d.stderr)
    return st

def alpha_raw_map():
    old = {r["id"]: r for r in csv.DictReader(open(os.path.join(ROOT, "research/qoi-next/alpha9/items_alpha9.tsv"), encoding="utf-8-sig"), delimiter="\t")}
    return old
def alpha_raw(iid, suffix, oldmap):
    if iid in oldmap:
        return os.path.join(ROOT, oldmap[iid][suffix[:-4]])
    return os.path.join(ROOT, "bin/qoi-next-research/build-round10-newdata/raw", iid, suffix)

def rgba_profile_actual(profile, qnbin, oldmap):
    sdir = os.path.join(RGBA11_DIR, "streams", profile)
    files = sorted(glob.glob(os.path.join(sdir, "*.qnc2")))
    st = {"profile": profile, "streams_found": len(files), "tested": 0, "encode_equal": 0, "decode_ok": 0, "ref_decode_c99_ok": 0, "total_bytes": 0}
    detail = []
    for n, sp in enumerate(files):
        iid = os.path.basename(sp)[:-5]
        rawp = alpha_raw(iid, "rgba32.raw", oldmap)
        if not os.path.exists(rawp):
            fail("rgba raw missing " + profile + " " + iid, rawp); continue
        raw = rb(rawp); b = rb(sp)
        try:
            lf, w, h, hs = qnc2_head(b)
            if lf != {"b6": 0x1C, "b8": 0x24, "b10": 0x2C}[profile]: fail("rgba profile flags " + iid, (profile, lf))
            if len(raw) != raw_len("rgba", w, h): fail("rgba raw size " + iid)
        except AssertionError as ex:
            fail("rgba head " + iid, ex); continue
        rp = os.path.join(TMP, "ra.raw"); ours = os.path.join(TMP, "ra.ours"); outp = os.path.join(TMP, "ra.out"); refout = os.path.join(TMP, "ra.refout")
        wb(rp, raw)
        e = run([qnbin, "encode", "rgba", str(w), str(h), rp, ours])
        enc_ok = e.returncode == 0 and rb(ours) == b
        d = run([qnbin, "decode", sp, outp, "rgba"])
        dec_ok = d.returncode == 0 and rb(outp) == raw
        rd = run([RGBA11, "decode", "--in", ours if os.path.exists(ours) else sp, "--out", refout, "--expect", profile])
        ref_ok = rd.returncode == 0 and os.path.exists(refout) and rb(refout) == raw
        if enc_ok: st["encode_equal"] += 1
        else: fail("rgba encode equal %s %s" % (profile, iid), (e.stderr[:120], os.path.getsize(ours) if os.path.exists(ours) else -1, len(b)))
        if dec_ok: st["decode_ok"] += 1
        else: fail("rgba decode %s %s" % (profile, iid), d.stderr[:160])
        if ref_ok: st["ref_decode_c99_ok"] += 1
        else: fail("rgba ref decode c99 stream %s %s" % (profile, iid), rd.stderr[:160])
        st["tested"] += 1; st["total_bytes"] += len(b)
        detail.append({"profile": profile, "id": iid, "width": w, "height": h, "bytes": len(b),
                       "sha256": hashlib.sha256(b).hexdigest(), "encode_equal": int(enc_ok), "decode_ok": int(dec_ok), "ref_decode_c99_ok": int(ref_ok)})
        if (n + 1) % 30 == 0: print("rgba", profile, n + 1, "/", len(files), flush=True)
    return st, detail

def real_rgba_b8():
    rows = [r for r in csv.DictReader(open(RGBA11_CSV, encoding="utf-8-sig")) if r["profile"] == "b8"]
    oldmap = alpha_raw_map()
    st = {"rows_total_available": len(rows), "expected_items": 119, "raw_available": 0, "tested": 0, "sha_ok": 0,
          "size_ok": 0, "header_ok": 0, "ref_encode_equal": 0, "ref_encode_recorded_sha_ok": 0,
          "decode_ok": 0, "ref_decode_c99_ok": 0, "total_bytes": 0, "actual_stream_files_present": False,
          "method": "candidate/reference encoders reproduce committed actual stream sha256 and bytes; stream then decoded"}
    detail = []
    for n, row in enumerate(rows):
        iid = row["item"]; w = int(row["width"]); h = int(row["height"])
        rawp = alpha_raw(iid, "rgba32.raw", oldmap)
        if not os.path.exists(rawp) or os.path.getsize(rawp) != raw_len("rgba", w, h):
            fail("rgba raw missing " + iid, rawp); continue
        st["raw_available"] += 1
        raw = rb(rawp); want_sha = row["stream_sha256"]; want_bytes = int(row["actual_bytes"])
        oursp = os.path.join(TMP, "ra.ours.qnc2"); refp = os.path.join(TMP, "ra.ref.qnc2")
        outp = os.path.join(TMP, "ra.out"); refout = os.path.join(TMP, "ra.refout")
        e = run([QN, "encode", "rgba", str(w), str(h), rawp, oursp])
        if e.returncode != 0:
            fail("rgba candidate encode " + iid, e.stderr[:160]); continue
        b = rb(oursp); bsha = hashlib.sha256(b).hexdigest()
        sha_ok = bsha == want_sha; size_ok = len(b) == want_bytes
        try:
            lf, bw, bh, hs = qnc2_head(b)
            hdr_ok = lf == 0x24 and bw == w and bh == h
        except Exception as ex:
            hdr_ok = False; fail("rgba header " + iid, ex)
        re = run([RGBA11, "encode", "--profile", "b8", "--raw", rawp, "--width", str(w), "--height", str(h), "--out", refp])
        ref_bytes = rb(refp) if re.returncode == 0 else b""
        ref_ok = re.returncode == 0 and ref_bytes == b
        ref_sha_ok = re.returncode == 0 and hashlib.sha256(ref_bytes).hexdigest() == want_sha
        d = run([QN, "decode", oursp, outp, "rgba"])
        dec_ok = d.returncode == 0 and os.path.exists(outp) and rb(outp) == raw
        rd = run([RGBA11, "decode", "--in", oursp, "--out", refout, "--expect", "b8"])
        ref_dec_ok = rd.returncode == 0 and os.path.exists(refout) and rb(refout) == raw
        old_check("real_rgba_b8", iid, "rgba", w, h, rawp, raw, b)
        for k, ok in (("sha_ok", sha_ok), ("size_ok", size_ok), ("header_ok", hdr_ok), ("ref_encode_equal", ref_ok),
                      ("ref_encode_recorded_sha_ok", ref_sha_ok), ("decode_ok", dec_ok), ("ref_decode_c99_ok", ref_dec_ok)):
            if ok: st[k] += 1
        if not sha_ok: fail("rgba actual sha " + iid, (bsha, want_sha, len(b), want_bytes))
        if not size_ok: fail("rgba actual bytes " + iid, (len(b), want_bytes))
        if not ref_ok: fail("rgba ref encode != c99 " + iid, (re.stderr[:120], len(ref_bytes), len(b)))
        if not ref_sha_ok: fail("rgba ref encode recorded sha " + iid)
        if not dec_ok: fail("rgba candidate decode " + iid, d.stderr[:160])
        if not ref_dec_ok: fail("rgba ref decode c99 stream " + iid, rd.stderr[:160])
        st["tested"] += 1; st["total_bytes"] += len(b)
        detail.append({"id": iid, "width": w, "height": h, "payload_bits": int(row.get("payload_bits", "0") or 0),
                       "bytes": len(b), "expected_bytes": want_bytes, "sha256": bsha, "expected_sha256": want_sha,
                       "sha_ok": int(sha_ok), "ref_encode_equal": int(ref_ok), "decode_ok": int(dec_ok),
                       "ref_decode_c99_ok": int(ref_dec_ok)})
        if (n + 1) % 30 == 0: print("rgba b8", n + 1, "/", len(rows), flush=True)
    if len(rows) != 119: fail("rgba11 b8 csv row count", len(rows))
    if detail:
        with open(os.path.join(RESULTS, "rgba11_actual.csv"), "w", newline="") as f:
            wri = csv.DictWriter(f, fieldnames=list(detail[0].keys())); wri.writeheader(); wri.writerows(detail)
    return st

def real_rgba_other():
    oldmap = alpha_raw_map(); st = {}; detail = []
    for profile, qnbin in (("b6", QN_B6), ("b10", QN_B10)):
        if not os.path.exists(qnbin) or not os.path.isdir(os.path.join(RGBA11_DIR, "streams", profile)):
            st[profile] = {"skipped": True, "reason": "variant binary or actual streams absent"}; continue
        s1, d1 = rgba_profile_actual(profile, qnbin, oldmap)
        st[profile] = s1; detail += d1
    if detail:
        with open(os.path.join(RESULTS, "rgba11_other_actual.csv"), "w", newline="") as f:
            wri = csv.DictWriter(f, fieldnames=list(detail[0].keys())); wri.writeheader(); wri.writerows(detail)
    return st

def real_yuva():
    rows = list(csv.DictReader(open(YUVA11_CSV, encoding="utf-8-sig")))
    oldmap = alpha_raw_map()
    stat_keys = ("gap8_blocks", "gap8_full_blocks", "gap8_tail_blocks", "gap8_left_blocks", "gap8_up_blocks", "gap8_nonzero_samples")
    vs_keys = ("coded_rows", "const_rows", "repeat_rows", "const_runs", "repeat_runs", "full_blocks", "tail_blocks", "zero_run_blocks", "legacy_left_blocks", "legacy_up_blocks") + stat_keys
    st = {"rows_total_available": len(rows), "raw_available": 0, "raw_sha_ok": 0, "tested": 0, "sha_ok": 0, "size_ok": 0, "header_ok": 0,
          "ref_encode_equal": 0, "ref_encode_recorded_sha_ok": 0, "ref_meta_ok": 0, "ref_stats_match": 0,
          "decode_ok": 0, "ref_decode_c99_ok": 0, "total_bytes": 0, "actual_stream_files_present": False,
          "method": "candidate/reference encoders reproduce committed actual stream sha256 and bytes; YUVA tool stats checked; stream then decoded"}
    for k in stat_keys: st[k] = 0
    detail = []
    for n, row in enumerate(rows):
        iid = row["item"]; w = int(row["width"]); h = int(row["height"])
        rawp = alpha_raw(iid, "yuva420p.raw", oldmap)
        if not os.path.exists(rawp) or os.path.getsize(rawp) != raw_len("yuva", w, h):
            fail("yuva raw missing " + iid, rawp); continue
        st["raw_available"] += 1
        raw = rb(rawp); rawsha = hashlib.sha256(raw).hexdigest()
        raw_sha_ok = rawsha == row["raw_sha256"]
        if raw_sha_ok: st["raw_sha_ok"] += 1
        else: fail("yuva raw sha " + iid, (rawsha, row["raw_sha256"]))
        want_sha = row["stream_sha256"]; want_bytes = int(row["total_bytes"])
        oursp = os.path.join(TMP, "ya.ours.qnc2"); refp = os.path.join(TMP, "ya.ref.qnc2")
        outp = os.path.join(TMP, "ya.out"); refout = os.path.join(TMP, "ya.refout")
        e = run([QN, "encode", "yuvar", str(w), str(h), rawp, oursp])
        if e.returncode != 0:
            fail("yuva candidate encode " + iid, e.stderr[:160]); continue
        b = rb(oursp); bsha = hashlib.sha256(b).hexdigest()
        sha_ok = bsha == want_sha; size_ok = len(b) == want_bytes
        try:
            lf, bw, bh, hs = qnc2_head(b)
            hdr_ok = lf == 0x15 and bw == w and bh == h
        except Exception as ex:
            hdr_ok = False; fail("yuva header " + iid, ex)
        re = run([YUVA11, "encode", "--mode", "gap8", "--w", str(w), "--h", str(h), "--raw", rawp, "--stream", refp, "--stats"])
        ref_bytes = rb(refp) if re.returncode == 0 else b""
        ref_ok = re.returncode == 0 and ref_bytes == b
        ref_sha_ok = re.returncode == 0 and hashlib.sha256(ref_bytes).hexdigest() == want_sha
        kv = parse_kv(re.stdout) if re.returncode == 0 else {}
        meta_ok = re.returncode == 0 and int(kv.get("bytes", -1)) == want_bytes and int(kv.get("payload_bits", -1)) == int(row.get("payload_bits", "0") or 0)
        stats_ok = re.returncode == 0 and all(str(kv.get({"legacy_left_blocks": "left_blocks", "legacy_up_blocks": "up_blocks"}.get(k, k), "-1")) == str(int(row.get(k, "0") or 0)) for k in vs_keys if k in row)
        d = run([QN, "decode", oursp, outp, "yuva"])
        dec_ok = d.returncode == 0 and os.path.exists(outp) and rb(outp) == raw
        rd = run([YUVA11, "decode", "--stream", oursp, "--out", refout])
        ref_dec_ok = rd.returncode == 0 and os.path.exists(refout) and rb(refout) == raw
        old_check("real_yuva", iid, "yuva", w, h, rawp, raw, b)
        for k, ok in (("sha_ok", sha_ok), ("size_ok", size_ok), ("header_ok", hdr_ok), ("ref_encode_equal", ref_ok),
                      ("ref_encode_recorded_sha_ok", ref_sha_ok), ("ref_meta_ok", meta_ok), ("ref_stats_match", stats_ok),
                      ("decode_ok", dec_ok), ("ref_decode_c99_ok", ref_dec_ok)):
            if ok: st[k] += 1
        if not sha_ok: fail("yuva actual sha " + iid, (bsha, want_sha, len(b), want_bytes))
        if not size_ok: fail("yuva actual bytes " + iid, (len(b), want_bytes))
        if not ref_ok: fail("yuva ref encode != c99 " + iid, (re.stderr[:120], len(ref_bytes), len(b)))
        if not ref_sha_ok: fail("yuva ref encode recorded sha " + iid)
        if not meta_ok: fail("yuva ref meta " + iid, (kv.get("bytes"), kv.get("payload_bits"), want_bytes, row.get("payload_bits")))
        if not stats_ok: fail("yuva ref stats vs csv " + iid)
        if not dec_ok: fail("yuva candidate decode " + iid, d.stderr[:160])
        if not ref_dec_ok: fail("yuva ref decode c99 stream " + iid, rd.stderr[:160])
        st["tested"] += 1; st["total_bytes"] += len(b)
        for k in stat_keys: st[k] += int(row.get(k, "0") or 0)
        detail.append({"id": iid, "subset": row.get("subset", ""), "width": w, "height": h,
                       "payload_bits": int(row.get("payload_bits", "0") or 0), "bytes": len(b), "expected_bytes": want_bytes,
                       "sha256": bsha, "expected_sha256": want_sha,
                       "gap8_blocks": int(row.get("gap8_blocks", "0") or 0), "gap8_up_blocks": int(row.get("gap8_up_blocks", "0") or 0),
                       "sha_ok": int(sha_ok), "ref_encode_equal": int(ref_ok), "decode_ok": int(dec_ok),
                       "ref_decode_c99_ok": int(ref_dec_ok)})
        if (n + 1) % 30 == 0: print("yuva b8/gap8", n + 1, "/", len(rows), flush=True)
    if len(rows) != 119: fail("yuva11 csv row count", len(rows))
    if detail:
        with open(os.path.join(RESULTS, "yuva11_actual.csv"), "w", newline="") as f:
            wri = csv.DictWriter(f, fieldnames=list(detail[0].keys())); wri.writeheader(); wri.writerows(detail)
    return st

def round11_new25():
    rows = list(csv.DictReader(open(ROUND11_CAND_CSV, encoding="utf-8-sig")))
    items = {r["id"]: r for r in csv.DictReader(open(ROUND11_ITEMS_CSV, encoding="utf-8-sig"))}
    out = {"items_expected": 25, "rows_total_available": len(rows), "layouts": {}}
    for layout in ("rgba", "yuva"):
        st = {"expected_items": 25, "rows_total_available": len(rows), "raw_available": 0, "raw_sha_ok": 0, "tested": 0,
              "sha_ok": 0, "size_ok": 0, "header_ok": 0, "ref_encode_equal": 0, "ref_encode_recorded_sha_ok": 0,
              "decode_ok": 0, "ref_decode_c99_ok": 0, "total_bytes": 0,
              "method": "round11 new-25 actual stream sha256/bytes from r11_candidates_actual.csv; reference encoder must reproduce; candidate stream decoded"}
        detail = []
        for n, row in enumerate(rows):
            iid = row["id"]; w = int(row["width"]); h = int(row["height"])
            if iid not in items: fail("round11 items missing " + iid); continue
            it = items[iid]
            rawp = os.path.join(ROUND11_RAW, iid, "rgba32.raw" if layout == "rgba" else "yuva420p.raw")
            if not os.path.exists(rawp) or os.path.getsize(rawp) != raw_len(layout, w, h):
                fail("round11 raw missing " + layout + " " + iid, rawp); continue
            st["raw_available"] += 1
            raw = rb(rawp)
            raw_sha_ok = hashlib.sha256(raw).hexdigest() == it["rgba32_sha256" if layout == "rgba" else "yuva420p_sha256"]
            if raw_sha_ok: st["raw_sha_ok"] += 1
            else: fail("round11 raw sha " + layout + " " + iid)
            pre = "rgba11_0x24_" if layout == "rgba" else "yuva11_0x15_"
            want_sha = row[pre + "stream_sha256"]; want_bytes = int(row[pre + "bytes"])
            oursp = os.path.join(TMP, "r11." + layout + ".ours.qnc2"); refp = os.path.join(TMP, "r11." + layout + ".ref.qnc2")
            outp = os.path.join(TMP, "r11." + layout + ".out"); refout = os.path.join(TMP, "r11." + layout + ".refout")
            if layout == "rgba":
                e = run([QN, "encode", "rgba", str(w), str(h), rawp, oursp])
                if e.returncode != 0: fail("round11 rgba candidate encode " + iid, e.stderr[:160]); continue
                re = run([RGBA11, "encode", "--profile", "b8", "--raw", rawp, "--width", str(w), "--height", str(h), "--out", refp])
                rd = run([RGBA11, "decode", "--in", oursp, "--out", refout, "--expect", "b8"])
                lf_want = 0x24; outfmt = "rgba"
            else:
                e = run([QN, "encode", "yuvar", str(w), str(h), rawp, oursp])
                if e.returncode != 0: fail("round11 yuva candidate encode " + iid, e.stderr[:160]); continue
                re = run([YUVA11, "encode", "--mode", "gap8", "--w", str(w), "--h", str(h), "--raw", rawp, "--stream", refp, "--stats"])
                rd = run([YUVA11, "decode", "--stream", oursp, "--out", refout])
                lf_want = 0x15; outfmt = "yuva"
            b = rb(oursp); bsha = hashlib.sha256(b).hexdigest()
            sha_ok = bsha == want_sha; size_ok = len(b) == want_bytes
            try:
                lf, bw, bh, hs = qnc2_head(b)
                hdr_ok = lf == lf_want and bw == w and bh == h
            except Exception as ex:
                hdr_ok = False; fail("round11 header " + layout + " " + iid, ex)
            ref_bytes = rb(refp) if re.returncode == 0 else b""
            ref_ok = re.returncode == 0 and ref_bytes == b
            ref_sha_ok = re.returncode == 0 and hashlib.sha256(ref_bytes).hexdigest() == want_sha
            d = run([QN, "decode", oursp, outp, outfmt])
            dec_ok = d.returncode == 0 and os.path.exists(outp) and rb(outp) == raw
            ref_dec_ok = rd.returncode == 0 and os.path.exists(refout) and rb(refout) == raw
            old_check("round11_new25_" + layout, iid, "rgba" if layout == "rgba" else "yuva", w, h, rawp, raw, b)
            for k, ok in (("sha_ok", sha_ok), ("size_ok", size_ok), ("header_ok", hdr_ok), ("ref_encode_equal", ref_ok),
                          ("ref_encode_recorded_sha_ok", ref_sha_ok), ("decode_ok", dec_ok), ("ref_decode_c99_ok", ref_dec_ok)):
                if ok: st[k] += 1
            if not sha_ok: fail("round11 actual sha " + layout + " " + iid, (bsha, want_sha, len(b), want_bytes))
            if not size_ok: fail("round11 actual bytes " + layout + " " + iid, (len(b), want_bytes))
            if not ref_ok: fail("round11 ref encode != c99 " + layout + " " + iid, (re.stderr[:120], len(ref_bytes), len(b)))
            if not ref_sha_ok: fail("round11 ref encode recorded sha " + layout + " " + iid)
            if not dec_ok: fail("round11 candidate decode " + layout + " " + iid, d.stderr[:160])
            if not ref_dec_ok: fail("round11 ref decode c99 stream " + layout + " " + iid, rd.stderr[:160])
            st["tested"] += 1; st["total_bytes"] += len(b)
            detail.append({"id": iid, "width": w, "height": h, "bytes": len(b), "expected_bytes": want_bytes,
                           "sha256": bsha, "expected_sha256": want_sha, "sha_ok": int(sha_ok),
                           "ref_encode_equal": int(ref_ok), "decode_ok": int(dec_ok), "ref_decode_c99_ok": int(ref_dec_ok)})
            if (n + 1) % 10 == 0: print("round11_new25", layout, n + 1, "/", len(rows), flush=True)
        if len(rows) != 25: fail("round11 new25 row count", len(rows))
        if detail:
            with open(os.path.join(RESULTS, "round11_new25_" + layout + ".csv"), "w", newline="") as f:
                wri = csv.DictWriter(f, fieldnames=list(detail[0].keys())); wri.writeheader(); wri.writerows(detail)
        out["layouts"][layout] = st
    return out

def raw_index_suffix(suffix):
    idx = {}
    for base, dirs, files in os.walk(DATA):
        for f in files:
            if f.endswith(suffix): idx.setdefault(f[:-len(suffix)], os.path.join(base, f))
    return idx

def qnc2_to_qnrg(q, bits):
    lf, w, h, payload, hs = qnc2_strip(q)
    assert lf == 0x00
    head = bytearray(20)
    head[:4] = b"QNRG"; head[4] = 1; head[5] = 0; head[6] = 1; head[7] = 20
    struct.pack_into("<II", head, 8, w, h)
    struct.pack_into("<I", head, 16, crc(bytes(head[:16])))
    tail = struct.pack("<QI", bits, crc(payload))
    return bytes(head) + payload + tail

def real_rgb():
    csvp = os.path.join(ROOT, "research/qoi-next/rgb8/results/rgb8_round8_holdout_streams.csv")
    rows = list(csv.DictReader(open(csvp)))
    ns = int(os.environ.get("QN_RGB_SAMPLE", "5") or 0)
    if ns: rows = sorted(rows, key=lambda r: int(r["raw_bytes"]))[:ns]
    idx = raw_index_suffix("_rgb24.raw")
    st = {"streams_expected": len(rows), "streams_total_available": 59, "tested": 0, "decode_ok": 0, "encode_equal": 0, "ref_meta_ok": 0, "c99_cpp_decode_ok": 0, "old_bytes": 0, "qnc2_bytes": 0, "payload_bits": 0}
    detail = []
    sdir = os.path.join(DATA, "round8/actual_rgb8/streams")
    for r in rows:
        iid = r["id"]; w = int(r["width"]); h = int(r["height"])
        sp = os.path.join(sdir, iid + ".rgb8"); rawp = idx[iid]; b = rb(sp)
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
        old_check("real_rgb", iid, "rgb", w, h, rawp, rb(rawp), mig)
        d = run([QN, "decode", q, outraw, "rgb"])
        dec_ok = d.returncode == 0 and rb(outraw) == rb(rawp)
        e = run([QN, "encode", "rgb", str(w), str(h), rawp, c99p])
        enc_ok = e.returncode == 0 and rb(c99p) == mig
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
    if detail:
        with open(os.path.join(RESULTS, "rgb8_holdout.csv"), "w", newline="") as f:
            wri = csv.DictWriter(f, fieldnames=list(detail[0].keys())); wri.writeheader(); wri.writerows(detail)
    return st

def i420_raw_for(iid, ridx):
    if iid in ridx: return ridx[iid]
    if iid.startswith("auto_cam"):
        return os.path.join(DATA, "round6/raw/auto", iid[len("auto_"):] + "_i420.raw")
    return None

def i420_suite(rows, bits_col, bytes_col, label, detail_name):
    ridx = raw_index_suffix("_i420.raw")
    total_rows_available = len(rows)
    st = {"rows_total_available": total_rows_available, "sampled_rows": 0, "raw_available": 0, "tested": 0, "c99_encode_stream_equal_ref": 0, "c99_decode_ref_ok": 0, "cpp_decode_c99_payload_ok": 0, "csv_expected_bytes_match": 0, "old_bytes": 0, "qnc2_bytes": 0, "payload_bits": 0, "csv_expected_bytes": 0}
    detail = []
    limit = int(os.environ.get("QN_I420_LIMIT", "0") or 0)
    if limit: rows = rows[:limit]
    stride = int(os.environ.get("QN_I420_STRIDE", "10") or 0)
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
        old_check("i420_" + label, iid, "i420", w, h, rawp, raw, c99)
        enc_eq = c99 == mig
        if enc_eq: st["c99_encode_stream_equal_ref"] += 1
        else: fail(label + " stream != ref " + iid, (len(c99), len(mig)))
        wb(os.path.join(TMP, "i420.mig"), mig)
        d = run([QN, "decode", os.path.join(TMP, "i420.mig"), outraw, "i420"])
        dec_ok = d.returncode == 0 and rb(outraw) == raw
        if dec_ok: st["c99_decode_ref_ok"] += 1
        else: fail(label + " c99 decode " + iid, d.stderr[:160])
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
        detail.append({"id": iid, "width": w, "height": h, "payload_bits": bits, "old_bytes": len(rb(refp)), "qnc2_bytes": len(mig),
                       "c99_enc_eq": int(enc_eq), "c99_dec_ok": int(dec_ok), "cpp_dec_ok": int(cpp_ok)})
        if (n + 1) % 25 == 0: print(label, n + 1, "/", len(rows), "bits", st["payload_bits"], flush=True)
    if detail:
        with open(os.path.join(RESULTS, detail_name), "w", newline="") as f:
            wri = csv.DictWriter(f, fieldnames=list(detail[0].keys())); wri.writeheader(); wri.writerows(detail)
    return st

def real_i420():
    rows = list(csv.DictReader(open(os.path.join(ROOT, "bin/qoi-next-research/review-rate8/i420.csv"))))
    sl = os.environ.get("QN_I420_SLICE", "")
    if sl:
        a, b = (int(x) for x in sl.split(":"))
        rows = rows[a:b]
    st = i420_suite(rows, "payload_bits", "tailTagRow", "i420", os.environ.get("QN_I420_DETAIL", "i420_actual.csv"))
    if sl:
        st["slice"] = sl
        st["slice_rows"] = len(rows)
    return st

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
def gamma_bits(n):
    k = 0
    while (1 << (k + 1)) <= n: k += 1
    return [0] * k + [(n >> i) & 1 for i in range(k, -1, -1)]

def decode_bytes(b, extra=None):
    p = os.path.join(TMP, "neg.qnc2"); o = os.path.join(TMP, "neg.out")
    wb(p, b)
    if os.path.exists(o): os.remove(o)
    cmd = [QN, "decode", p, o] + (extra or [])
    r = run(cmd)
    m = re.search(r"status=(\d+)", r.stderr)
    if r.returncode == 0:
        s = 0; out = rb(o) if os.path.exists(o) else b""
    else:
        s = int(m.group(1)) if m else -1; out = None
    if os.path.exists(QN873):
        oo = os.path.join(TMP, "neg.old.out")
        if os.path.exists(oo): os.remove(oo)
        ro = run([QN873, "decode", p, oo] + (extra or []))
        om = re.search(r"status=(\d+)", ro.stderr)
        os_ = 0 if ro.returncode == 0 else (int(om.group(1)) if om else -1)
        NEG_DUAL["decode_calls"] += 1
        if os_ == s: NEG_DUAL["status_equal"] += 1
        else: fail("dual873 decode status", (len(b), extra, s, os_))
        if s == 0 and os_ == 0:
            oo_out = rb(oo) if os.path.exists(oo) else b""
            if oo_out == out: NEG_DUAL["success_output_equal"] += 1
            else: fail("dual873 success output mismatch", (len(b), len(oo_out), len(out)))
    return s, out

def header_status(b):
    p = os.path.join(TMP, "neg.qnc2"); wb(p, b)
    r = run([QN, "header", p])
    m = re.search(r"status=(\d+) width=(\d+) height=(\d+) format=(\d+) flags=(\d+) header_size=(\d+)", r.stdout)
    if not m: return None
    res = {"status": int(m.group(1)), "width": int(m.group(2)), "height": int(m.group(3)), "format": int(m.group(4)), "flags": int(m.group(5)), "header_size": int(m.group(6))}
    if os.path.exists(QN873):
        ro = run([QN873, "header", p])
        mo = re.search(r"status=(\d+) width=(\d+) height=(\d+) format=(\d+) flags=(\d+) header_size=(\d+)", ro.stdout)
        NEG_DUAL["header_calls"] += 1
        if mo and all(int(mo.group(i)) == res[k] for i, k in enumerate(("status", "width", "height", "format", "flags", "header_size"), start=1)):
            NEG_DUAL["header_equal"] += 1
        else:
            fail("dual873 header mismatch", (res, ro.stdout[:160]))
    return res


def negative_tests():
    st = {"prefixes": 0, "prefixes_rejected": 0, "bad_magic": 0, "legacy": 0, "flags": 0, "uleb": 0, "crc": 0, "trailing": 0, "padding": 0, "crafted_ok": 0, "crafted_rejects": 0, "mismatch_outfmt": 0, "api_ok": 0, "api_total": 0, "rgba_index2_rejects": 0, "rgba_literal_illegal": 0}
    valid = {}
    for fmt, (w, h, pat) in (("rgb", (3, 2, 0)), ("rgba", (8, 2, 4)), ("i420", (3, 2, 0)), ("yuva", (2, 3, 0))):
        raw = gen_raw(fmt, w, h, pat, 99)
        rp = os.path.join(TMP, "neg.raw"); op = os.path.join(TMP, "neg.valid"); wb(rp, raw)
        r = run([QN, "encode", fmt, str(w), str(h), rp, op])
        assert r.returncode == 0, r.stderr
        valid[fmt] = rb(op)
    longraw = gen_raw("yuva", 257, 3, 2, 99)
    rp = os.path.join(TMP, "neg.long.raw"); op = os.path.join(TMP, "neg.long.valid"); wb(rp, longraw)
    assert run([QN, "encode", "yuva", "257", "3", rp, op]).returncode == 0
    valid["yuva_long"] = rb(op)
    vfmt = {"rgb": "rgb", "rgba": "rgba", "i420": "i420", "yuva": "yuva", "yuva_long": "yuva"}
    for key, b in valid.items():
        for cut in range(len(b)):
            s, _ = decode_bytes(b[:cut])
            st["prefixes"] += 1
            if s != 0: st["prefixes_rejected"] += 1
            else: fail("prefix accepted", (key, cut, len(b)))
    for magic in (b"QNC1", b"QNRG", b"QNRY", b"QNY8", b"QNY9", b"QNA9", b"QNXT"):
        s, _ = decode_bytes(magic + b"\x00" * 20); st["legacy"] += 1
        if s != ERR_LEGACY: fail("legacy magic", (magic, s))
    s, _ = decode_bytes(b"XXXX" + b"\x00" * 20); st["bad_magic"] += 1
    if s != ERR_MAGIC: fail("bad magic", s)
    s, _ = decode_bytes(b"QN")
    if s != ERR_TRUNCATED: fail("short magic", s)
    s, _ = decode_bytes(b"")
    if s != ERR_TRUNCATED: fail("empty stream", s)
    allowed = {0x00: (0, 0), 0x01: (2, 0), 0x15: (3, 1), 0x24: (1, 0)}
    for lf in range(256):
        hh = header_status(qnc2_wrap(lf, 1, 1, bytes(8)))
        if lf in allowed:
            st["api_total"] += 1
            if hh and hh["status"] == 0 and hh["format"] == allowed[lf][0] and hh["flags"] == allowed[lf][1]: st["api_ok"] += 1
            else: fail("allowed header flags", (hex(lf), hh))
        else:
            st["flags"] += 1
            if not hh or hh["status"] != ERR_FLAGS: fail("flags table", (hex(lf), hh))
    for lf in (0x04, 0x05, 0x0D, 0x1C, 0x2C):
        if header_status(qnc2_wrap(lf, 1, 1, bytes(8)))["status"] != ERR_FLAGS: fail("historical/other alpha flags not rejected", hex(lf))
    uleb_cases = [
        (b"QNC2\x00\x81\x00\x01" + bytes(8), ERR_GRAMMAR, "w non-shortest"),
        (b"QNC2\x00\x01\x80\x00" + bytes(8), ERR_GRAMMAR, "h non-shortest"),
        (b"QNC2\x00\x00\x01" + bytes(8), ERR_DIMENSIONS, "w zero"),
        (b"QNC2\x00\x01\x00" + bytes(8), ERR_DIMENSIONS, "h zero"),
        (b"QNC2\x00" + uleb(65537) + b"\x01" + bytes(8), ERR_LIMIT, "w>65536"),
        (b"QNC2\x00\x81\x80\x80\x00\x01" + bytes(8), ERR_LIMIT, "4-byte varint"),
        (b"QNC2\x00\x80", ERR_TRUNCATED, "truncated varint"),
        (b"QNC2\x00\x80\x80\x80" + bytes(8), ERR_LIMIT, "unterminated 3-byte varint"),
        (b"QNC2\x24" + uleb(65536) + uleb(65536) + bytes(8), ERR_LIMIT, "rgba raw>4GiB"),
        (b"QNC2\x15" + uleb(65536) + uleb(65536) + bytes(8), ERR_LIMIT, "yuva raw>4GiB"),
    ]
    for b, want, name in uleb_cases:
        hh = header_status(b); st["uleb"] += 1
        if not hh or hh["status"] != want: fail("uleb " + name, (want, hh))
    for w, hh_, want_hs in ((1, 1, 7), (127, 3, 7), (128, 4, 8), (255, 256, 9), (65536, 1, 9), (65536, 16384, 11)):
        b = b"QNC2\x00" + uleb(w) + uleb(hh_) + bytes(8)
        hh = header_status(b); st["api_total"] += 1
        if hh and hh["status"] == 0 and hh["header_size"] == want_hs and hh["width"] == w and hh["height"] == hh_: st["api_ok"] += 1
        else: fail("header sizes", (w, hh_, want_hs, hh))
    for key, b in valid.items():
        lf, w, h, payload, hs = qnc2_strip(b)
        hi = header_status(b); st["api_total"] += 1
        fmt = vfmt[key]
        if hi and hi["status"] == 0 and hi["header_size"] == hs and hi["format"] == FMT_NUM[fmt] and hi["flags"] == (1 if fmt == "yuva" else 0) and hi["width"] == w and hi["height"] == h: st["api_ok"] += 1
        else: fail("header parse " + key, hi)
    for key, b in valid.items():
        bad = bytearray(b); bad[-1] ^= 0x01
        s, _ = decode_bytes(bytes(bad)); st["crc"] += 1
        if s != ERR_CRC: fail("crc " + key, s)
        s, _ = decode_bytes(b + b"\x00")
        if s != ERR_TRAILING: fail("trailing zero " + key, s)
        s, _ = decode_bytes(b + b"\xff")
        if s != ERR_TRAILING: fail("trailing ff " + key, s)
        st["trailing"] += 2
        hs = qnc2_head(b)[3]; plen = len(b) - hs - 4
        for k in range(7, 0, -1):
            if (b[hs + plen - 1] >> k) & 1: continue
            nb = bytearray(b); nb[hs + plen - 1] |= (1 << k)
            struct.pack_into("<I", nb, len(nb) - 4, crc(bytes(nb[:-4])))
            s, _ = decode_bytes(bytes(nb))
            if s == ERR_PADDING: st["padding"] += 1
    for fmt, other in (("rgba", "rgb"), ("rgb", "rgba"), ("i420", "yuva"), ("yuva", "i420")):
        p = os.path.join(TMP, "neg.fmt"); wb(p, valid[fmt])
        r = run([QN, "decode", p, os.path.join(TMP, "neg.out"), other])
        m = re.search(r"status=(\d+)", r.stderr); s = int(m.group(1)) if m else 0
        st["mismatch_outfmt"] += 1
        if s != ERR_ARG: fail("out_format mismatch " + fmt, s)
    lit = lambda v, n: set_bits(v, n)
    # RGBA 1x1: same=0 then 17-bit REF17 slot 0 -> RGB=0, A=0x80 (old table untouched, still valid)
    bits = [0] + lit(0xC0, 8) + [0] + lit(0x80, 8)
    b = qnc2_wrap(0x24, 1, 1, bitpack(bits))
    s, out = decode_bytes(b); st["crafted_ok"] += 1
    if s != 0 or out != b"\x00\x00\x00\x80": fail("crafted rgba ref17 zero slot", (s, out))
    # zero-initialised second table: slot 0 holds v=0, bucket(0)=0 -> INDEX2 valid
    bits = [0] + lit(0xE0, 8) + lit(0, 4)
    b = qnc2_wrap(0x24, 1, 1, bitpack(bits))
    s, out = decode_bytes(b); st["crafted_ok"] += 1
    if s != 0 or out != b"\x00\x00\x00\x00": fail("crafted rgba index2 zero slot", (s, out))
    # INDEX2 valid after an explicit RGBA literal populated the bucket; next row references it
    v = 0x12345678; idx = ((v * 2654435761) & 0xFFFFFFFF) >> 24
    bits = [0] + lit(0xFF, 8) + lit(v >> 24, 8) + lit((v >> 16) & 255, 8) + lit((v >> 8) & 255, 8) + lit(v & 255, 8)
    bits += [0] + lit(0xE0 | (idx & 15), 8) + lit(idx >> 4, 4)
    b = qnc2_wrap(0x24, 1, 2, bitpack(bits))
    s, out = decode_bytes(b); st["crafted_ok"] += 1
    if s != 0 or out != bytes([0x12,0x34,0x56,0x78]) * 2: fail("crafted rgba index2 after literal", (s, out))
    # INDEX2 pointing to unwritten nonzero slot must fail bucket validation
    bits = [0] + lit(0xE1, 8) + lit(0, 4)
    b = qnc2_wrap(0x24, 1, 1, bitpack(bits))
    s, _ = decode_bytes(b); st["crafted_rejects"] += 1; st["rgba_index2_rejects"] += 1
    if s != ERR_GRAMMAR: fail("crafted rgba index2 unwritten slot", s)
    # INDEX2 pointing to a different occupied bucket must fail bucket validation
    v2 = 0x12345678
    while (((v2 * 2654435761) & 0xFFFFFFFF) >> 24) == 255: v2 ^= 1
    idx2 = ((((v2 * 2654435761) & 0xFFFFFFFF)) >> 24)
    badidx = (idx2 + 1) & 255
    bits = [0] + lit(0xFF, 8) + lit(v2 >> 24, 8) + lit((v2 >> 16) & 255, 8) + lit((v2 >> 8) & 255, 8) + lit(v2 & 255, 8)
    bits += [0] + lit(0xE0 | (badidx & 15), 8) + lit(badidx >> 4, 4)
    b = qnc2_wrap(0x24, 1, 2, bitpack(bits))
    s, _ = decode_bytes(b); st["crafted_rejects"] += 1; st["rgba_index2_rejects"] += 1
    if s != ERR_GRAMMAR: fail("crafted rgba index2 wrong bucket", s)
    # 0xF0..0xFD remain illegal in the new RGBA profile
    for x in range(0xF0, 0xFE):
        bits = [0] + lit(x, 8) + [0] * 32
        b = qnc2_wrap(0x24, 1, 1, bitpack(bits))
        s, _ = decode_bytes(b); st["crafted_rejects"] += 1; st["rgba_literal_illegal"] += 1
        if s != ERR_GRAMMAR: fail("crafted rgba illegal literal", (hex(x), s))
    # RGBA RUN count exceeds row / COPY_UP at y=0
    b = qnc2_wrap(0x24, 8, 1, bitpack([1, 0] + lit(0xFF, 8)))
    s, _ = decode_bytes(b); st["crafted_rejects"] += 1
    if s != ERR_RUN: fail("crafted rgba run over row", s)
    b = qnc2_wrap(0x24, 8, 1, bitpack([1, 1, 1]))
    s, _ = decode_bytes(b); st["crafted_rejects"] += 1
    if s != ERR_PREFIX: fail("crafted rgba copy_up first row", s)
    # I420 1x1 all-zero tags for Y,U,V
    b = qnc2_wrap(0x01, 1, 1, bitpack(lit(0, 12)))
    s, out = decode_bytes(b); st["crafted_ok"] += 1
    if s != 0 or out != b"\x00\x00\x00": fail("crafted i420 zero", (s, out))
    # I420 first-row UP
    bits = [1,1,1,1] + [1] + lit(0,4) + lit(0,4) + lit(0,4)
    b = qnc2_wrap(0x01, 1, 1, bitpack(bits))
    s, _ = decode_bytes(b); st["crafted_rejects"] += 1
    if s != ERR_PREFIX: fail("crafted i420 first-row UP", s)
    # I420 tag14 escape u<4
    bits = [0,1,1,1] + [0,0,0,0] + lit(0,8) + lit(0,8)
    b = qnc2_wrap(0x01, 1, 1, bitpack(bits))
    s, _ = decode_bytes(b); st["crafted_rejects"] += 1
    if s != ERR_GRAMMAR: fail("crafted i420 tag14 noncanonical", s)
    # I420 flags7 must not accept the 0x15 gap8 extension (inner tag 15 -> GRAMMAR)
    bits = lit(15,4) + [1] + lit(15,4) + [0] + [1] + lit(2,8)
    b = qnc2_wrap(0x01, 1, 1, bitpack(bits))
    s, _ = decode_bytes(b); st["crafted_rejects"] += 1
    if s != ERR_GRAMMAR: fail("crafted i420 gap8 extension", s)
    # 0x15 ROWRUN: four CONST_RUN tokens for Y,U,V,A (1x1)
    bits = []
    for vv in (1, 2, 3, 4): bits += [1, 1] + lit(vv, 8) + [1]
    b = qnc2_wrap(0x15, 1, 1, bitpack(bits))
    s, out = decode_bytes(b); st["crafted_ok"] += 1
    if s != 0 or out != b"\x01\x02\x03\x04": fail("crafted yuv const", (s, out))
    # 0x15 ROWRUN: coded zero row, REPEAT_RUN(1), coded U/V, coded/REPEAT A
    bits = [0] + lit(0, 4) + [1, 0, 1] + ([0] + lit(0, 4)) * 3 + [1, 0, 1]
    b = qnc2_wrap(0x15, 1, 2, bitpack(bits))
    s, out = decode_bytes(b); st["crafted_ok"] += 1
    if s != 0 or out != bytes(6): fail("crafted yuv rowrun repeat", (s, out))
    # 0x15 ROWRUN errors: REPEAT y0, CONST overrun, gamma k>16
    b = qnc2_wrap(0x15, 1, 1, bitpack([1, 0, 1]))
    s, _ = decode_bytes(b); st["crafted_rejects"] += 1
    if s != ERR_PREFIX: fail("rowrun repeat y0", s)
    b = qnc2_wrap(0x15, 1, 1, bitpack([1, 1] + lit(0, 8) + [0, 1, 0]))
    s, _ = decode_bytes(b); st["crafted_rejects"] += 1
    if s != ERR_RUN: fail("rowrun const overrun", s)
    b = qnc2_wrap(0x15, 1, 1, bitpack([1, 1] + lit(0, 8) + [0] * 17 + [1]))
    s, _ = decode_bytes(b); st["crafted_rejects"] += 1
    if s != ERR_RUN: fail("rowrun gamma>16", s)
    # gap8: 1x1 YUVA, Y coded via gap8 LEFT residual +1, U/V/A via CONST_RUN
    pre = lit(15, 4) + [1] + lit(15, 4)
    ybits = [0] + pre + [0] + gamma_bits(1) + lit(2, 8)
    bits = ybits + ([1,1] + lit(2,8) + gamma_bits(1)) + ([1,1] + lit(3,8) + gamma_bits(1)) + ([1,1] + lit(4,8) + gamma_bits(1))
    b = qnc2_wrap(0x15, 1, 1, bitpack(bits))
    s, out = decode_bytes(b); st["crafted_ok"] += 1
    if s != 0 or out != b"\x01\x02\x03\x04": fail("crafted gap8 left positive", (s, out))
    # gap8 LEFT with trailing zero residuals: 4x1, Y residuals [2,0,0,0] -> Y=[1,1,1,1]
    bits = [0] + pre + [0] + gamma_bits(1) + lit(2, 8) + gamma_bits(4)
    bits += [1,1] + lit(7,8) + gamma_bits(1) + [1,1] + lit(9,8) + gamma_bits(1) + [1,1] + lit(5,8) + gamma_bits(1)
    b = qnc2_wrap(0x15, 4, 1, bitpack(bits))
    exp = bytes([1,1,1,1, 7,7, 9,9, 5,5,5,5])
    s, out = decode_bytes(b); st["crafted_ok"] += 1
    if s != 0 or out != exp: fail("crafted gap8 left trailing zeros", (s, out))
    # gap8 UP with all-zero residuals must copy distinct values from the previous row: 4x2
    bits = [0] + pre + [0] + (gamma_bits(1) + lit(20,8)) * 4
    bits += [0] + pre + [1] + gamma_bits(5)
    bits += [1,1] + lit(50,8) + gamma_bits(1) + [1,1] + lit(60,8) + gamma_bits(1) + [1,1] + lit(7,8) + gamma_bits(2)
    b = qnc2_wrap(0x15, 4, 2, bitpack(bits))
    exp = bytes([10,20,30,40, 10,20,30,40, 50,50, 60,60]) + bytes([7]) * 8
    s, out = decode_bytes(b); st["crafted_ok"] += 1
    if s != 0 or out != exp: fail("crafted gap8 up zero copy", (s, out))
    # gap8 errors: first-row UP -> PREFIX; g crosses block -> RUN; u==0 -> GRAMMAR; gamma k>16 -> RUN
    b = qnc2_wrap(0x15, 1, 1, bitpack([0] + pre + [1]))
    s, _ = decode_bytes(b); st["crafted_rejects"] += 1
    if s != ERR_PREFIX: fail("gap8 first-row UP", s)
    b = qnc2_wrap(0x15, 1, 1, bitpack([0] + pre + [0] + gamma_bits(3)))
    s, _ = decode_bytes(b); st["crafted_rejects"] += 1
    if s != ERR_RUN: fail("gap8 zero run crosses block", s)
    b = qnc2_wrap(0x15, 1, 1, bitpack([0] + pre + [0] + gamma_bits(1) + lit(0, 8)))
    s, _ = decode_bytes(b); st["crafted_rejects"] += 1
    if s != ERR_GRAMMAR: fail("gap8 zero residual codeword", s)
    b = qnc2_wrap(0x15, 1, 1, bitpack([0] + pre + [0] + [0] * 17 + [1]))
    s, _ = decode_bytes(b); st["crafted_rejects"] += 1
    if s != ERR_RUN: fail("gap8 gamma k>16", s)
    # legacy UP inner<15 on first row still PREFIX; ext0 RUN on short tail still RUN
    b = qnc2_wrap(0x15, 1, 1, bitpack([0] + lit(15,4) + [1] + lit(0,4)))
    s, _ = decode_bytes(b); st["crafted_rejects"] += 1
    if s != ERR_PREFIX: fail("legacy UP first row in 0x15", s)
    b = qnc2_wrap(0x15, 1, 1, bitpack([0] + lit(15,4) + [0] + lit(0,8)))
    s, _ = decode_bytes(b); st["crafted_rejects"] += 1
    if s != ERR_RUN: fail("ext0 RUN in short tail", s)
    return st

def main():
    sections = sys.argv[1:] or ["synthetic", "rgba_palette", "gap8_extras", "negative", "real_rgb", "real_rgba_b8", "real_yuva", "round11_new25", "real_video", "real_i420"]
    summary = {"task": "task-63", "tree": "tree-12baf26830d48f66", "timeline_task": "c99-simplify12",
               "baseline": "c7fd824 + review-rate11 798-line simplification (D8D2A977...)",
               "started": time.strftime("%Y-%m-%dT%H:%M:%S%z")}
    for sec in sections:
        t0 = time.time()
        print("== section", sec, flush=True)
        if sec == "synthetic": summary["synthetic"] = synthetic_tests()
        elif sec == "rgba_palette": summary["rgba_palette"] = rgba_palette_extras()
        elif sec == "gap8_extras": summary["gap8_extras"] = gap8_extras()
        elif sec == "real_rgb": summary["real_rgb"] = real_rgb()
        elif sec == "real_rgba_b8": summary["real_rgba_b8"] = real_rgba_b8()
        elif sec == "real_rgba_other": summary["real_rgba_other"] = real_rgba_other()
        elif sec == "real_yuva": summary["real_yuva"] = real_yuva()
        elif sec == "round11_new25": summary["round11_new25"] = round11_new25()
        elif sec == "real_i420": summary["real_i420"] = real_i420()
        elif sec == "real_video": summary["real_video"] = real_video()
        elif sec == "negative": summary["negative"] = negative_tests()
        else: raise SystemExit("unknown section " + sec)
        print("== done", sec, "%.1fs" % (time.time() - t0), flush=True)
    summary["core_lines"] = core_line_summary()
    summary["identity"] = {"candidate_qoi_next_h_sha256": hashlib.sha256(rb(os.path.join(CORE, "qoi_next.h"))).hexdigest()}
    base873 = os.path.join(BUILD, "baseline873", "qoi_next.h")
    if os.path.exists(base873):
        summary["identity"]["baseline873_qoi_next_h_sha256"] = hashlib.sha256(rb(base873)).hexdigest()
    summary["cross873"] = CROSS873
    summary["negative_dual873"] = NEG_DUAL
    summary["sections_requested"] = sections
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
