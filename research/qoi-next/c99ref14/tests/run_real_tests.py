#!/usr/bin/env python3
"""c99ref14 real-stream regression driver.

All raw/stream scratch files live under the ignored build-ref14 directory.
Tracked results contain only anonymous ids, sizes, hashes and pass counts.
No wall-clock measurements are taken or reported.
"""
import argparse, csv, hashlib, json, os, re, struct, subprocess, sys, zlib
from pathlib import Path

HERE = Path(__file__).resolve().parent
CORE = HERE.parent
ROOT = HERE.parents[3]
BUILD = ROOT / "bin/qoi-next-research/build-ref14"
RESULTS = CORE / "results"
TMP = BUILD / "tmp_real"
QN = BUILD / "qnref"
QN12 = BUILD / "qnref12"
QN799 = BUILD / "qnref799"
FLAG12 = BUILD / "flagcli12"
FLAG799 = BUILD / "flagcli799"
DERIVE = BUILD / "derive14"

def read_csv(path, delim=","):
    with open(path, encoding="utf-8-sig", newline="") as f:
        return list(csv.DictReader(f, delimiter=delim))

def rb(p): return Path(p).read_bytes()
def wb(p, b): Path(p).write_bytes(b)
def sha(b): return hashlib.sha256(b).hexdigest()

def run(cmd, timeout=3600):
    return subprocess.run([str(x) for x in cmd], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, timeout=timeout)

def uleb(v):
    out = bytearray()
    while True:
        b = v & 127; v >>= 7
        if v: out.append(b | 128)
        else: out.append(b); return bytes(out)

def raw_len(fmt, w, h):
    sx = 2 if fmt in (2, 3, 4, 5) else 1
    sy = 2 if fmt in (2, 3) else 1
    cw, ch = (w + sx - 1) // sx, (h + sy - 1) // sy
    if fmt == 0: return w * h * 3
    if fmt == 1: return w * h * 4
    return w * h + 2 * cw * ch + (w * h if fmt in (3, 5, 7) else 0)

def qnc2_wrap(lf, w, h, payload, bits=None):
    if bits is not None:
        assert (bits + 7) // 8 == len(payload), "payload length vs bits"
        if bits % 8: assert (payload[-1] >> (bits % 8)) == 0, "padding nonzero"
    body = b"QNC2" + bytes([lf]) + uleb(w) + uleb(h) + payload
    return body + struct.pack("<I", zlib.crc32(body) & 0xFFFFFFFF)

def parse_qnrg(b):
    assert len(b) >= 32 and b[:4] == b"QNRG" and b[4] == 1 and b[5] == 0 and b[6] == 1 and b[7] == 20
    assert zlib.crc32(b[:16]) & 0xFFFFFFFF == struct.unpack_from("<I", b, 16)[0]
    w, h = struct.unpack_from("<II", b, 8)
    bits = struct.unpack_from("<Q", b, len(b) - 12)[0]
    payload = b[20:-12]
    assert len(payload) == (bits + 7) // 8
    assert zlib.crc32(payload) & 0xFFFFFFFF == struct.unpack_from("<I", b, len(b) - 4)[0]
    if bits % 8: assert payload[-1] >> (bits % 8) == 0
    return w, h, bits, payload

def stream_head(b):
    assert b[:4] == b"QNC2"
    flags = b[4]; pos = 5; vals = []
    for _ in range(2):
        v = 0
        for i in range(3):
            c = b[pos]; pos += 1
            v |= (c & 127) << (7 * i)
            if not (c & 128): break
        vals.append(v)
    return flags, vals[0], vals[1], pos

def raw_index_suffix(suffix):
    idx = {}
    for base, dirs, files in os.walk(ROOT / "bin/qoi-next-research/data"):
        for f in files:
            if f.endswith(suffix): idx.setdefault(f[:-len(suffix)], Path(base) / f)
    return idx

def i420_raw_for(iid, ridx):
    if iid in ridx: return ridx[iid]
    if iid.startswith("auto_cam"):
        return ROOT / "bin/qoi-next-research/data/round6/raw/auto" / (iid[len("auto_"):] + "_i420.raw")
    return None

def rgba_raw_map():
    rows = read_csv(ROOT / "research/qoi-next/rgba11/results/raw_inputs.csv")
    m = {r["item"]: (ROOT / r["raw_path"], r["raw_sha256"]) for r in rows}
    r11 = {r["id"]: r for r in read_csv(ROOT / "research/qoi-next/round11-newdata/results/r11_items.csv")}
    r12 = {r["id"]: r for r in read_csv(ROOT / "research/qoi-next/round12-newdata/results/r12_items.csv")}
    return m, r11, r12

results_rows = {}
fails = []

def fail(s):
    fails.append(s)
    print("FAIL", s[:300], flush=True)

def write_suite(name, st, detail, detail_file):
    st["failures"] = len(fails)
    st["passed"] = (len(fails) == 0)
    if detail is not None:
        with open(RESULTS / detail_file, "w", encoding="utf-8", newline="") as f:
            w = csv.DictWriter(f, fieldnames=list(detail[0].keys()))
            w.writeheader(); w.writerows(detail)
    with open(RESULTS / ("real_" + name + ".json"), "w", encoding="utf-8") as f:
        json.dump(st, f, ensure_ascii=False, indent=2); f.write("\n")
    print("SUITE", name, json.dumps(st, ensure_ascii=False), flush=True)
    return st

def suite_flags():
    global fails
    fails = []
    st = {}
    bins = {"candidate": QN, "c99ref12": FLAG12, "copy799": FLAG799}
    acc = {}
    for name, exe in bins.items():
        p = run([exe, "flags"])
        if p.returncode != 0:
            fail("flags scan failed " + name); acc[name] = {}
            continue
        m = {}
        for line in p.stdout.splitlines():
            a = line.split()
            if len(a) == 4 and a[1] == "OK":
                m[int(a[0], 16)] = (int(a[2].split("=")[1]), int(a[3].split("=")[1]))
        acc[name] = m
    old4 = [0x00, 0x24, 0x01, 0x15]
    new4 = [0x41, 0x55, 0x81, 0x95]
    hist = [0x04, 0x05, 0x0D, 0x1C, 0x2C]
    ok = True
    for f in old4:
        for name in ("candidate", "c99ref12", "copy799"):
            if f not in acc.get(name, {}): ok = False; fail("old flag rejected " + name + " " + hex(f))
    for f in new4:
        if f not in acc.get("candidate", {}): ok = False; fail("new flag rejected by candidate " + hex(f))
        for name in ("c99ref12", "copy799"):
            if f in acc.get(name, {}): ok = False; fail("new flag accepted by old " + name + " " + hex(f))
    for f in hist:
        for name in bins:
            if f in acc.get(name, {}): ok = False; fail("historical flag accepted " + name + " " + hex(f))
    st["accepted"] = {k: {("0x%02X" % f): v for f, v in sorted(m.items())} for k, m in acc.items()}
    st["candidate_exactly_8"] = len(acc.get("candidate", {})) == 8
    st["c99ref12_exactly_4"] = len(acc.get("c99ref12", {})) == 4
    st["copy799_exactly_4"] = len(acc.get("copy799", {})) == 4
    st["cross_flag_rules_ok"] = ok
    st["failures"] = len(fails); st["passed"] = ok and not fails
    with open(RESULTS / "flags_cross.json", "w", encoding="utf-8") as f:
        json.dump(st, f, ensure_ascii=False, indent=2); f.write("\n")
    print("SUITE flags", json.dumps(st, ensure_ascii=False), flush=True)
    return st

def suite_rgb():
    global fails
    fails = []
    rows = read_csv(ROOT / "research/qoi-next/rgb8/results/rgb8_round8_holdout_streams.csv")
    ridx = raw_index_suffix("_rgb24.raw")
    sdir = ROOT / "bin/qoi-next-research/data/round8/actual_rgb8/streams"
    st = {"expected": 59, "rows": len(rows), "raw_available": 0, "old_stream_meta_ok": 0, "migrated_eq_candidate": 0,
          "candidate_eq_c99ref12": 0, "candidate_decode_candidate_ok": 0, "candidate_decode_c12_ok": 0,
          "c12_decode_candidate_ok": 0, "tested": 0, "total_qnc2_bytes": 0, "total_qnr9_bytes": 0, "total_payload_bits": 0}
    detail = []
    for row in rows:
        iid = row["id"]; w = int(row["width"]); h = int(row["height"])
        rawp = ridx.get(iid)
        if not rawp or not rawp.exists() or rawp.stat().st_size != raw_len(0, w, h):
            fail("rgb raw missing/size " + iid); continue
        st["raw_available"] += 1
        raw = rb(rawp)
        try:
            sw, sh, bits, payload = parse_qnrg(rb(sdir / (iid + ".rgb8")))
            meta_ok = sw == w and sh == h and bits == int(row["payload_bits"]) and sha(rb(sdir / (iid + ".rgb8"))) == row["stream_sha256"]
        except Exception as e:
            fail("rgb old stream parse " + iid + " " + str(e)); continue
        mig = qnc2_wrap(0x00, w, h, payload, bits)
        if meta_ok: st["old_stream_meta_ok"] += 1
        else: fail("rgb old stream meta " + iid)
        candp = TMP / "rgb.cand.qnc2"; refp = TMP / "rgb.ref.qnc2"
        out1 = TMP / "rgb.out1"; out2 = TMP / "rgb.out2"; out3 = TMP / "rgb.out3"
        e1 = run([QN, "encode", "rgb", w, h, rawp, candp])
        e2 = run([QN12, "encode", "rgb", w, h, rawp, refp])
        if e1.returncode != 0 or e2.returncode != 0:
            fail("rgb encode " + iid + " " + e1.stderr.strip() + " " + e2.stderr.strip()); continue
        cb, rb_ = rb(candp), rb(refp)
        mig_eq = cb == mig
        c12_eq = cb == rb_
        if mig_eq: st["migrated_eq_candidate"] += 1
        else: fail("rgb candidate != migrated actual " + iid)
        if c12_eq: st["candidate_eq_c99ref12"] += 1
        else: fail("rgb candidate != c99ref12 " + iid)
        d1 = run([QN, "decode", candp, out1, "rgb"])
        ok1 = d1.returncode == 0 and out1.exists() and rb(out1) == raw
        if ok1: st["candidate_decode_candidate_ok"] += 1
        else: fail("rgb candidate decode " + iid)
        d2 = run([QN, "decode", refp, out2, "rgb"])
        ok2 = d2.returncode == 0 and out2.exists() and rb(out2) == raw
        if ok2: st["candidate_decode_c12_ok"] += 1
        else: fail("rgb candidate decode c12 stream " + iid)
        d3 = run([QN12, "decode", candp, out3, "rgb"])
        ok3 = d3.returncode == 0 and out3.exists() and rb(out3) == raw
        if ok3: st["c12_decode_candidate_ok"] += 1
        else: fail("rgb c99ref12 decode candidate stream " + iid)
        st["tested"] += 1; st["total_qnc2_bytes"] += len(cb); st["total_qnr9_bytes"] += len(rb(sdir / (iid + ".rgb8"))); st["total_payload_bits"] += bits
        detail.append({"id": iid, "width": w, "height": h, "payload_bits": bits, "qnc2_bytes": len(cb), "qnc2_sha256": sha(cb),
                       "old_stream_meta_ok": int(meta_ok), "migrated_eq_candidate": int(mig_eq),
                       "candidate_eq_c99ref12": int(c12_eq), "candidate_decode_ok": int(ok1),
                       "candidate_decode_c12_ok": int(ok2), "c12_decode_candidate_ok": int(ok3)})
    st["expected_ok"] = (st["tested"] == 59 and st["migrated_eq_candidate"] == 59 and st["candidate_eq_c99ref12"] == 59
                         and st["candidate_decode_candidate_ok"] == 59 and st["candidate_decode_c12_ok"] == 59
                         and st["c12_decode_candidate_ok"] == 59 and st["old_stream_meta_ok"] == 59)
    return write_suite("rgb", st, detail, "real_rgb.csv")

def suite_rgba():
    global fails
    fails = []
    rows = read_csv(ROOT / "research/qoi-next/copy799/actual_148.csv")
    rawmap, r11, r12 = rgba_raw_map()
    st = {"expected": 148, "rows": len(rows), "raw_available": 0, "raw_sha_ok": 0, "tested": 0,
          "copy799_encode_equal": 0, "candidate_sha_recorded_ok": 0, "candidate_bytes_recorded_ok": 0,
          "candidate_decode_candidate_ok": 0, "candidate_decode_copy799_ok": 0, "copy799_decode_candidate_ok": 0,
          "total_bytes": 0}
    detail = []
    for row in rows:
        iid = row["item"]; w = int(row["width"]); h = int(row["height"])
        if iid in rawmap:
            rawp, want_sha = rawmap[iid]
        elif iid in r11:
            rawp = ROOT / ("bin/qoi-next-research/build-round11-newdata/raw/%s/rgba32.raw" % iid)
            want_sha = r11[iid]["rgba32_sha256"]
        elif iid in r12:
            rawp = ROOT / ("bin/qoi-next-research/build-round12-newdata/raw/%s/rgba32.raw" % iid)
            want_sha = r12[iid]["rgba32_sha256"]
        else:
            fail("rgba raw mapping missing " + iid); continue
        if not rawp.exists() or rawp.stat().st_size != raw_len(1, w, h):
            fail("rgba raw missing/size " + iid); continue
        st["raw_available"] += 1
        raw = rb(rawp); rawsha_ok = sha(raw) == want_sha
        if rawsha_ok: st["raw_sha_ok"] += 1
        else: fail("rgba raw sha " + iid)
        candp = TMP / "rgba.cand.qnc2"; refp = TMP / "rgba.ref.qnc2"
        out1 = TMP / "rgba.out1"; out2 = TMP / "rgba.out2"; out3 = TMP / "rgba.out3"
        e1 = run([QN, "encode", "rgba", w, h, rawp, candp])
        e2 = run([QN799, "encode", "rgba", w, h, rawp, refp])
        if e1.returncode != 0 or e2.returncode != 0:
            fail("rgba encode " + iid + " " + e1.stderr.strip() + " " + e2.stderr.strip()); continue
        cb, rb_ = rb(candp), rb(refp)
        eq = cb == rb_; rec_sha = sha(cb) == row["copy_sha256"]; rec_bytes = len(cb) == int(row["copy"])
        if eq: st["copy799_encode_equal"] += 1
        else: fail("rgba candidate != copy799 " + iid)
        if rec_sha: st["candidate_sha_recorded_ok"] += 1
        else: fail("rgba recorded copy sha " + iid)
        if rec_bytes: st["candidate_bytes_recorded_ok"] += 1
        else: fail("rgba recorded copy bytes " + iid)
        d1 = run([QN, "decode", candp, out1, "rgba"])
        ok1 = d1.returncode == 0 and out1.exists() and rb(out1) == raw
        if ok1: st["candidate_decode_candidate_ok"] += 1
        else: fail("rgba candidate decode " + iid)
        d2 = run([QN, "decode", refp, out2, "rgba"])
        ok2 = d2.returncode == 0 and out2.exists() and rb(out2) == raw
        if ok2: st["candidate_decode_copy799_ok"] += 1
        else: fail("rgba candidate decode copy799 stream " + iid)
        d3 = run([QN799, "decode", candp, out3, "rgba"])
        ok3 = d3.returncode == 0 and out3.exists() and rb(out3) == raw
        if ok3: st["copy799_decode_candidate_ok"] += 1
        else: fail("rgba copy799 decode candidate stream " + iid)
        st["tested"] += 1; st["total_bytes"] += len(cb)
        detail.append({"id": iid, "group": row["group"], "width": w, "height": h, "bytes": len(cb), "sha256": sha(cb),
                       "expected_bytes": int(row["copy"]), "raw_sha_ok": int(rawsha_ok),
                       "copy799_encode_equal": int(eq), "candidate_sha_recorded_ok": int(rec_sha),
                       "candidate_decode_ok": int(ok1), "candidate_decode_copy799_ok": int(ok2),
                       "copy799_decode_candidate_ok": int(ok3)})
    st["expected_ok"] = (st["tested"] == 148 and st["copy799_encode_equal"] == 148 and st["candidate_sha_recorded_ok"] == 148
                         and st["candidate_bytes_recorded_ok"] == 148 and st["candidate_decode_candidate_ok"] == 148
                         and st["candidate_decode_copy799_ok"] == 148 and st["copy799_decode_candidate_ok"] == 148)
    return write_suite("rgba", st, detail, "real_rgba148.csv")

def i420_rows():
    main = read_csv(ROOT / "bin/qoi-next-research/review-rate8/i420.csv")
    video = read_csv(ROOT / "research/qoi-next/yuv9/results/round9_newdata_flags7.csv")
    return main, video

def suite_i420_common(name, rows, ridx, expected, detail_file):
    st = {"expected": expected, "rows": len(rows), "raw_available": 0, "tested": 0,
          "candidate_eq_c99ref12": 0, "candidate_decode_candidate_ok": 0, "candidate_decode_c12_ok": 0,
          "c12_decode_candidate_ok": 0, "total_bytes": 0, "total_payload_bits": 0}
    detail = []
    for row in rows:
        iid = row["id"]; w = int(row["width"]); h = int(row["height"])
        rawp = i420_raw_for(iid, ridx)
        if not rawp or not rawp.exists() or rawp.stat().st_size != raw_len(2, w, h):
            fail(name + " raw missing/size " + iid); continue
        st["raw_available"] += 1
        raw = rb(rawp)
        candp = TMP / (name + ".cand.qnc2"); refp = TMP / (name + ".ref.qnc2")
        out1 = TMP / (name + ".out1"); out2 = TMP / (name + ".out2"); out3 = TMP / (name + ".out3")
        e1 = run([QN, "encode", "i420", w, h, rawp, candp])
        e2 = run([QN12, "encode", "i420", w, h, rawp, refp])
        if e1.returncode != 0 or e2.returncode != 0:
            fail(name + " encode " + iid + " " + e1.stderr.strip() + " " + e2.stderr.strip()); continue
        cb, rb_ = rb(candp), rb(refp); eq = cb == rb_
        if eq: st["candidate_eq_c99ref12"] += 1
        else: fail(name + " candidate != c99ref12 " + iid)
        d1 = run([QN, "decode", candp, out1, "i420"])
        ok1 = d1.returncode == 0 and out1.exists() and rb(out1) == raw
        if ok1: st["candidate_decode_candidate_ok"] += 1
        else: fail(name + " candidate decode " + iid)
        d2 = run([QN, "decode", refp, out2, "i420"])
        ok2 = d2.returncode == 0 and out2.exists() and rb(out2) == raw
        if ok2: st["candidate_decode_c12_ok"] += 1
        else: fail(name + " candidate decode c12 stream " + iid)
        d3 = run([QN12, "decode", candp, out3, "i420"])
        ok3 = d3.returncode == 0 and out3.exists() and rb(out3) == raw
        if ok3: st["c12_decode_candidate_ok"] += 1
        else: fail(name + " c99ref12 decode candidate stream " + iid)
        bits = int(row.get("payload_bits", "0") or 0)
        st["tested"] += 1; st["total_bytes"] += len(cb); st["total_payload_bits"] += bits
        detail.append({"id": iid, "width": w, "height": h, "payload_bits": bits, "bytes": len(cb), "sha256": sha(cb),
                       "candidate_eq_c99ref12": int(eq), "candidate_decode_ok": int(ok1),
                       "candidate_decode_c12_ok": int(ok2), "c12_decode_candidate_ok": int(ok3)})
    st["expected_ok"] = (st["tested"] == expected and st["candidate_eq_c99ref12"] == expected
                         and st["candidate_decode_candidate_ok"] == expected and st["candidate_decode_c12_ok"] == expected
                         and st["c12_decode_candidate_ok"] == expected)
    return write_suite(name, st, detail, detail_file)

def suite_i420():
    global fails
    fails = []
    rows, _ = i420_rows()
    return suite_i420_common("i420", rows, raw_index_suffix("_i420.raw"), 306, "real_i420_306.csv")

def suite_video():
    global fails
    fails = []
    _, rows = i420_rows()
    return suite_i420_common("video", rows, raw_index_suffix("_i420.raw"), 14, "real_video_14.csv")

def yuva_rows_and_raw():
    rows = read_csv(ROOT / "research/qoi-next/yuva11/results/comparison.csv")
    man = {r["id"]: r for r in read_csv(ROOT / "research/qoi-next/perf13/manifests/yuva_full119.tsv", "\t")}
    return rows, man

def suite_yuva():
    global fails
    fails = []
    rows, man = yuva_rows_and_raw()
    st = {"expected": 119, "rows": len(rows), "raw_available": 0, "raw_sha_ok": 0, "tested": 0,
          "candidate_eq_c99ref12": 0, "candidate_sha_recorded_ok": 0, "candidate_bytes_recorded_ok": 0,
          "candidate_decode_candidate_ok": 0, "candidate_decode_c12_ok": 0, "c12_decode_candidate_ok": 0,
          "total_bytes": 0, "total_payload_bits": 0}
    detail = []
    for row in rows:
        iid = row["item"]; w = int(row["width"]); h = int(row["height"])
        m = man.get(iid)
        if not m:
            fail("yuva manifest missing " + iid); continue
        rawp = ROOT / m["raw_path"]
        if not rawp.exists() or rawp.stat().st_size != raw_len(3, w, h):
            fail("yuva raw missing/size " + iid); continue
        st["raw_available"] += 1
        raw = rb(rawp)
        want_raw = m["raw_sha256"]; rawsha_ok = sha(raw) == want_raw and want_raw == row["raw_sha256"]
        if rawsha_ok: st["raw_sha_ok"] += 1
        else: fail("yuva raw sha " + iid)
        candp = TMP / "yuva.cand.qnc2"; refp = TMP / "yuva.ref.qnc2"
        out1 = TMP / "yuva.out1"; out2 = TMP / "yuva.out2"; out3 = TMP / "yuva.out3"
        e1 = run([QN, "encode", "yuva", w, h, rawp, candp])
        e2 = run([QN12, "encode", "yuva", w, h, rawp, refp])
        if e1.returncode != 0 or e2.returncode != 0:
            fail("yuva encode " + iid + " " + e1.stderr.strip() + " " + e2.stderr.strip()); continue
        cb, rb_ = rb(candp), rb(refp); eq = cb == rb_
        rec_sha = sha(cb) == row["stream_sha256"]; rec_bytes = len(cb) == int(row["total_bytes"])
        if eq: st["candidate_eq_c99ref12"] += 1
        else: fail("yuva candidate != c99ref12 " + iid)
        if rec_sha: st["candidate_sha_recorded_ok"] += 1
        else: fail("yuva recorded stream sha " + iid)
        if rec_bytes: st["candidate_bytes_recorded_ok"] += 1
        else: fail("yuva recorded stream bytes " + iid)
        d1 = run([QN, "decode", candp, out1, "yuva"])
        ok1 = d1.returncode == 0 and out1.exists() and rb(out1) == raw
        if ok1: st["candidate_decode_candidate_ok"] += 1
        else: fail("yuva candidate decode " + iid)
        d2 = run([QN, "decode", refp, out2, "yuva"])
        ok2 = d2.returncode == 0 and out2.exists() and rb(out2) == raw
        if ok2: st["candidate_decode_c12_ok"] += 1
        else: fail("yuva candidate decode c12 stream " + iid)
        d3 = run([QN12, "decode", candp, out3, "yuva"])
        ok3 = d3.returncode == 0 and out3.exists() and rb(out3) == raw
        if ok3: st["c12_decode_candidate_ok"] += 1
        else: fail("yuva c99ref12 decode candidate stream " + iid)
        bits = int(row["payload_bits"])
        st["tested"] += 1; st["total_bytes"] += len(cb); st["total_payload_bits"] += bits
        detail.append({"id": iid, "subset": row["subset"], "width": w, "height": h, "payload_bits": bits,
                       "bytes": len(cb), "sha256": sha(cb), "raw_sha_ok": int(rawsha_ok),
                       "candidate_eq_c99ref12": int(eq), "candidate_sha_recorded_ok": int(rec_sha),
                       "candidate_decode_ok": int(ok1), "candidate_decode_c12_ok": int(ok2),
                       "c12_decode_candidate_ok": int(ok3)})
    st["expected_ok"] = (st["tested"] == 119 and st["candidate_eq_c99ref12"] == 119
                         and st["candidate_sha_recorded_ok"] == 119 and st["candidate_bytes_recorded_ok"] == 119
                         and st["candidate_decode_candidate_ok"] == 119 and st["candidate_decode_c12_ok"] == 119
                         and st["c12_decode_candidate_ok"] == 119)
    return write_suite("yuva", st, detail, "real_yuva_119.csv")

def derived_suite(name, rows, src_kind, derive_mode, fmt_name, want_flags, expected, detail_file):
    """Derived raw from actual RGB/RGBA/I420/YUVA inputs; not native new-layout captures."""
    global fails
    fails = []
    ridx = (raw_index_suffix("_rgb24.raw") if src_kind == "rgb"
            else raw_index_suffix("_i420.raw") if src_kind == "i420" else None)
    rawmap, r11, r12 = rgba_raw_map() if src_kind == "rgba" else ({}, {}, {})
    yuva_man = ({r["id"]: r for r in read_csv(ROOT / "research/qoi-next/perf13/manifests/yuva_full119.tsv", "\t")}
                if src_kind == "yuva" else {})
    st = {"expected": expected, "rows": len(rows), "derived_raw_available": 0, "tested": 0,
          "roundtrip_ok": 0, "header_ok": 0, "total_raw_bytes": 0, "total_stream_bytes": 0,
          "coverage": "actual-material-derived raw (deterministic transform), not native new-layout captures"}
    detail = []
    for row in rows:
        iid = row.get("id") or row.get("item")
        w = int(row["width"]); h = int(row["height"])
        if src_kind == "rgb":
            srcp = ridx.get(iid)
        elif src_kind == "rgba":
            if iid in rawmap: srcp = rawmap[iid][0]
            elif iid in r11: srcp = ROOT / ("bin/qoi-next-research/build-round11-newdata/raw/%s/rgba32.raw" % iid)
            elif iid in r12: srcp = ROOT / ("bin/qoi-next-research/build-round12-newdata/raw/%s/rgba32.raw" % iid)
            else: srcp = None
        elif src_kind == "i420":
            srcp = i420_raw_for(iid, ridx)
        elif src_kind == "yuva":
            mm = yuva_man.get(iid)
            srcp = (ROOT / mm["raw_path"]) if mm else None
        else:
            srcp = None
        if not srcp or not srcp.exists():
            fail(name + " source raw missing " + iid); continue
        srcfmt = {"rgb": 0, "rgba": 1, "i420": 2, "yuva": 3}[src_kind]
        if srcp.stat().st_size != raw_len(srcfmt, w, h):
            fail(name + " source raw size " + iid); continue
        rawp = TMP / (name + "." + iid + ".derived.raw")
        d = run([DERIVE, derive_mode, w, h, srcp, rawp])
        if d.returncode != 0 or not rawp.exists():
            fail(name + " derive " + iid + " " + d.stderr.strip()); continue
        want_raw_len = raw_len({"i444": 6, "yuva444p": 7, "i422": 4, "yuva422p": 5}[fmt_name], w, h)
        if rawp.stat().st_size != want_raw_len:
            fail(name + " derived size " + iid); rawp.unlink(missing_ok=True); continue
        st["derived_raw_available"] += 1
        candp = TMP / (name + ".derived.qnc2"); outp = TMP / (name + ".derived.out")
        e = run([QN, "encode", fmt_name, w, h, rawp, candp])
        if e.returncode != 0:
            fail(name + " encode " + iid + " " + e.stderr.strip()); rawp.unlink(missing_ok=True); continue
        dec = run([QN, "decode", candp, outp])
        ok = dec.returncode == 0 and outp.exists() and rb(outp) == rb(rawp)
        if ok: st["roundtrip_ok"] += 1
        else: fail(name + " roundtrip " + iid + " " + dec.stderr.strip())
        sb = rb(candp)
        try:
            fl, sw, sh, hs = stream_head(sb)
            hok = fl == want_flags and sw == w and sh == h
        except Exception as ex:
            hok = False; fail(name + " header " + iid + " " + str(ex))
        if hok: st["header_ok"] += 1
        else: fail(name + " header flags/dims " + iid)
        st["tested"] += 1; st["total_raw_bytes"] += want_raw_len; st["total_stream_bytes"] += len(sb)
        detail.append({"id": iid, "width": w, "height": h, "raw_bytes": want_raw_len, "stream_bytes": len(sb),
                       "stream_sha256": sha(sb), "flags": "0x%02X" % fl, "roundtrip_ok": int(ok), "header_ok": int(hok)})
        rawp.unlink(missing_ok=True)
        outp.unlink(missing_ok=True)
    st["expected_ok"] = (st["tested"] == expected and st["roundtrip_ok"] == expected and st["header_ok"] == expected)
    return write_suite(name, st, detail, detail_file)

def suite_di444():
    global fails
    rows = read_csv(ROOT / "research/qoi-next/rgb8/results/rgb8_round8_holdout_streams.csv")
    return derived_suite("di444", rows, "rgb", "rgb_to_i444", "i444", 0x81, 59, "derived_i444_from_rgb59.csv")

def suite_dyuva444p():
    rows = read_csv(ROOT / "research/qoi-next/copy799/actual_148.csv")
    return derived_suite("dyuva444p", rows, "rgba", "rgba_to_yuva444p", "yuva444p", 0x95, 148, "derived_yuva444p_from_rgba148.csv")

def suite_di422():
    main, video = i420_rows()
    return derived_suite("di422", main + video, "i420", "i420_to_i422", "i422", 0x41, 320, "derived_i422_from_i420_320.csv")

def suite_dyuva422p():
    global fails
    rows, _ = yuva_rows_and_raw()
    return derived_suite("dyuva422p", rows, "yuva", "yuva_to_yuva422p", "yuva422p", 0x55, 119, "derived_yuva422p_from_yuva119.csv")

SUITES = {
    "flags": suite_flags, "rgb": suite_rgb, "rgba": suite_rgba, "i420": suite_i420, "video": suite_video,
    "yuva": suite_yuva, "di444": suite_di444, "dyuva444p": suite_dyuva444p, "di422": suite_di422,
    "dyuva422p": suite_dyuva422p,
}

def main():
    global TMP
    ap = argparse.ArgumentParser()
    ap.add_argument("--suite", default="all")
    ap.add_argument("--merge", action="store_true")
    args = ap.parse_args()
    TMP.mkdir(parents=True, exist_ok=True)
    RESULTS.mkdir(parents=True, exist_ok=True)
    if args.suite != "all":
        return 0 if SUITES[args.suite]()["passed"] else 1
    if not args.merge:
        overall = True
        for name in ("flags", "rgb", "rgba", "i420", "video", "yuva", "di444", "dyuva444p", "di422", "dyuva422p"):
            overall = SUITES[name]()["passed"] and overall
        return 0 if overall else 1
    have = {}
    for name in ("rgb", "rgba", "i420", "video", "yuva", "di444", "dyuva444p", "di422", "dyuva422p"):
        p = RESULTS / ("real_" + name + ".json")
        if p.exists():
            have[name] = json.loads(p.read_text(encoding="utf-8"))
    total = {"old_actual_tested": sum(have.get(k, {}).get("tested", 0) for k in ("rgb", "rgba", "i420", "video", "yuva")),
             "old_actual_expected": 59 + 148 + 306 + 14 + 119,
             "new_derived_tested": sum(have.get(k, {}).get("tested", 0) for k in ("di444", "dyuva444p", "di422", "dyuva422p")),
             "new_derived_expected": 59 + 148 + 320 + 119,
             "missing_suites": [k for k in ("rgb", "rgba", "i420", "video", "yuva", "di444", "dyuva444p", "di422", "dyuva422p") if k not in have],
             "suites_passed": all(have.get(k, {}).get("passed") for k in ("rgb", "rgba", "i420", "video", "yuva", "di444", "dyuva444p", "di422", "dyuva422p")) and len(have) == 9}
    flags_p = RESULTS / "flags_cross.json"
    if flags_p.exists(): total["flags"] = json.loads(flags_p.read_text(encoding="utf-8"))
    out = {"task": "c99ref14", "note": "old actual 646 = RGB59 + RGBA148 + I420 306+14 + YUVA119; new 646 = actual-derived raws, not native new-layout captures",
           "totals": total, "suites": have}
    with open(RESULTS / "real_summary.json", "w", encoding="utf-8") as f:
        json.dump(out, f, ensure_ascii=False, indent=2); f.write("\n")
    print(json.dumps(total, ensure_ascii=False, indent=2))
    return 0 if (total["suites_passed"] and total["old_actual_tested"] == 646 and total["new_derived_tested"] == 646) else 1

if __name__ == "__main__":
    sys.exit(main())
