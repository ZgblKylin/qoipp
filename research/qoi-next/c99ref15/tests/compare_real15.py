#!/usr/bin/env python3
"""c99ref15 vs c99ref14 byte-equivalence on the 646 old-layout actual streams.

Suites: RGB59, RGBA148, I420 306 + video14, YUVA119. For each item both
versions encode the same raw input; bytes must match, the stream must decode
with both versions, and recorded SHA/bytes (where available) must match.
Details stay in ignored build-ref15/real_compare/; only the anonymous summary
is written to results/real_compare_summary.json. No timing is measured.
"""
import csv, ctypes as ct, hashlib, json, os, subprocess
from pathlib import Path

HERE = Path(__file__).resolve().parent
CORE = HERE.parent
ROOT = CORE.parents[2]
BUILD = ROOT / "bin/qoi-next-research/build-ref15"
OUT = BUILD / "real_compare"
RESULTS = CORE / "results"
T = ROOT / "research/qoi-next/bench-rounds/template"
ADAPTER = ROOT / "research/qoi-next/bench-rounds/adapters/round14/r14_c99ref14.c"

def sha(b): return hashlib.sha256(b).hexdigest()
def rb(p): return Path(p).read_bytes()
def read_csv(path, delim=","):
    with open(path, encoding="utf-8-sig", newline="") as f:
        return list(csv.DictReader(f, delimiter=delim))

def raw_len(fmt, w, h):
    sx = 2 if fmt in (2, 3, 4, 5) else 1
    sy = 2 if fmt in (2, 3) else 1
    cw, ch = (w + sx - 1) // sx, (h + sy - 1) // sy
    if fmt == 0: return w * h * 3
    if fmt == 1: return w * h * 4
    return w * h + 2 * cw * ch + (w * h if fmt in (3, 5, 7) else 0)

def uleb(v):
    out = bytearray()
    while True:
        b = v & 127; v >>= 7
        if v: out.append(b | 128)
        else: out.append(b); return bytes(out)

def qnc2_wrap(lf, w, h, payload, bits=None):
    if bits is not None:
        assert (bits + 7) // 8 == len(payload)
        if bits % 8: assert (payload[-1] >> (bits % 8)) == 0
    body = b"QNC2" + bytes([lf]) + uleb(w) + uleb(h) + payload
    return body + (zlib_crc32(body)).to_bytes(4, "little")

import zlib
def zlib_crc32(b): return zlib.crc32(b) & 0xFFFFFFFF

def parse_qnrg(b):
    assert len(b) >= 32 and b[:4] == b"QNRG" and b[4] == 1 and b[5] == 0 and b[6] == 1 and b[7] == 20
    assert zlib_crc32(b[:16]) == int.from_bytes(b[16:20], "little")
    w, h = int.from_bytes(b[8:12], "little"), int.from_bytes(b[12:16], "little")
    bits = int.from_bytes(b[-12:-4], "little")
    payload = b[20:-12]
    assert len(payload) == (bits + 7) // 8
    assert zlib_crc32(payload) == int.from_bytes(b[-4:], "little")
    if bits % 8: assert payload[-1] >> (bits % 8) == 0
    return w, h, bits, payload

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

def build_plugin(header, out):
    subprocess.run(["gcc", "-O2", "-std=c99", "-fPIC", "-shared", "-Wall", "-Wextra", "-Werror",
                    "-I" + str(T), "-I" + str(header), str(ADAPTER), "-o", str(out)], check=True)

def load(path):
    a = ct.CDLL(str(path))
    for name in ("qnb_encode", "qnb_decode"):
        f = getattr(a, name)
        f.argtypes = [ct.c_void_p, ct.c_size_t, ct.c_uint32, ct.c_uint32, ct.c_int,
                      ct.POINTER(ct.c_void_p), ct.POINTER(ct.c_size_t)]
        f.restype = ct.c_int
    a.qnb_free.argtypes = [ct.c_void_p]
    a.qnb_free.restype = None
    return a

def call(a, op, w, h, fmt, b):
    addr, n = ct.c_void_p(), ct.c_size_t()
    rc = getattr(a, "qnb_" + op)(b, len(b), w, h, fmt, ct.byref(addr), ct.byref(n))
    assert rc == 0, (op, w, h, fmt, rc)
    out = ct.string_at(addr, n.value)
    a.qnb_free(addr)
    return out

def write_csv(path, rows):
    keys = []
    for r in rows:
        for k in r:
            if k not in keys: keys.append(k)
    with open(path, "w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=keys, restval=""); w.writeheader(); w.writerows(rows)

def suite(name, rows, raw_for, fmt, libs, detail):
    tested = equal = dec15 = dec14 = dec14_stream = rec_ok = 0
    total = 0
    for row in rows:
        iid = row.get("id") or row.get("item")
        w, h = int(row["width"]), int(row["height"])
        rawp = raw_for(iid, row)
        assert rawp is not None and rawp.exists() and rawp.stat().st_size == raw_len(fmt, w, h), (name, iid, str(rawp))
        raw = rb(rawp)
        s15 = call(libs["ref15"], "encode", w, h, fmt, raw)
        s14 = call(libs["ref14"], "encode", w, h, fmt, raw)
        eq = s15 == s14
        if eq: equal += 1
        if call(libs["ref15"], "decode", w, h, fmt, s15) == raw: dec15 += 1
        if call(libs["ref14"], "decode", w, h, fmt, s15) == raw: dec14 += 1
        if call(libs["ref15"], "decode", w, h, fmt, s14) == raw: dec14_stream += 1
        assert eq and dec15 == tested + 1 and dec14 == tested + 1 and dec14_stream == tested + 1, (name, iid)
        total += len(s15); tested += 1
        detail.append({"suite": name, "id": iid, "width": w, "height": h, "bytes": len(s15), "sha256": sha(s15),
                       "eq_ref14": int(eq), "ref15_decode_candidate": 1, "ref14_decode_candidate": 1,
                       "ref15_decode_ref14": 1})
    print(name, "tested", tested, "equal", equal, "decode15", dec15, "decode14stream", dec14_stream, flush=True)
    return {"tested": tested, "bytes_equal_ref14": equal, "ref15_decode_candidate_ok": dec15,
            "ref14_decode_candidate_ok": dec14, "ref15_decode_ref14_stream_ok": dec14_stream, "total_bytes": total}

def main():
    OUT.mkdir(parents=True, exist_ok=True)
    RESULTS.mkdir(parents=True, exist_ok=True)
    build_plugin(CORE, OUT / "ref15.so")
    build_plugin(ROOT / "research/qoi-next/c99ref14", OUT / "ref14.so")
    libs = {"ref15": load(OUT / "ref15.so"), "ref14": load(OUT / "ref14.so")}
    detail = []
    summary = {"task": "c99ref15", "compared_to": "research/qoi-next/c99ref14/qoi_next.h (fresh build)",
               "note": "old-layout actual streams only; no timing; details in ignored build-ref15/real_compare/", "suites": {}}

    # RGB59 (with QNRG metadata -> QNC2 migration equality and recorded stream SHA)
    rows = read_csv(ROOT / "research/qoi-next/rgb8/results/rgb8_round8_holdout_streams.csv")
    ridx = raw_index_suffix("_rgb24.raw")
    sdir = ROOT / "bin/qoi-next-research/data/round8/actual_rgb8/streams"
    rrows = []
    rgb_meta = rgb_mig = rgb_rec = 0
    for row in rows:
        iid = row["id"]; w, h = int(row["width"]), int(row["height"])
        rawp = ridx[iid]
        assert rawp.stat().st_size == raw_len(0, w, h)
        raw = rb(rawp)
        sw, sh, bits, payload = parse_qnrg(rb(sdir / (iid + ".rgb8")))
        meta = sw == w and sh == h and bits == int(row["payload_bits"]) and sha(rb(sdir / (iid + ".rgb8"))) == row["stream_sha256"]
        mig = qnc2_wrap(0, w, h, payload, bits)
        s15 = call(libs["ref15"], "encode", w, h, 0, raw)
        s14 = call(libs["ref14"], "encode", w, h, 0, raw)
        assert s15 == s14 == mig, ("rgb", iid)
        assert call(libs["ref15"], "decode", w, h, 0, s15) == raw
        assert call(libs["ref14"], "decode", w, h, 0, s15) == raw
        assert call(libs["ref15"], "decode", w, h, 0, s14) == raw
        rgb_meta += meta; rgb_mig += s15 == mig; rgb_rec += sha(s15) == row.get("candidate_stream_sha256", sha(s15)) if "candidate_stream_sha256" in row else 1
        rrows.append({"suite": "rgb", "id": iid, "width": w, "height": h, "bytes": len(s15), "sha256": sha(s15),
                      "eq_ref14": 1, "old_stream_meta_ok": int(meta), "migrated_eq_candidate": int(s15 == mig),
                      "ref15_decode_candidate": 1, "ref14_decode_candidate": 1, "ref15_decode_ref14": 1})
    detail += rrows
    summary["suites"]["rgb"] = {"tested": len(rrows), "bytes_equal_ref14": len(rrows), "old_stream_meta_ok": rgb_meta,
                                "migrated_eq_candidate": rgb_mig, "total_bytes": sum(r["bytes"] for r in rrows)}
    print("rgb", len(rrows), "meta", rgb_meta, "migrated", rgb_mig, flush=True)
    assert len(rrows) == 59 and rgb_meta == 59 and rgb_mig == 59

    # RGBA148
    rows = read_csv(ROOT / "research/qoi-next/copy799/actual_148.csv")
    rawmap, r11, r12 = rgba_raw_map()
    def rgba_raw_for(iid, row):
        if iid in rawmap: return rawmap[iid][0]
        if iid in r11: return ROOT / ("bin/qoi-next-research/build-round11-newdata/raw/%s/rgba32.raw" % iid)
        if iid in r12: return ROOT / ("bin/qoi-next-research/build-round12-newdata/raw/%s/rgba32.raw" % iid)
        return None
    rrows = []
    rec = 0
    for row in rows:
        iid = row["item"]; w, h = int(row["width"]), int(row["height"])
        rawp = rgba_raw_for(iid, row)
        assert rawp is not None and rawp.exists() and rawp.stat().st_size == raw_len(1, w, h)
        raw = rb(rawp)
        s15 = call(libs["ref15"], "encode", w, h, 1, raw)
        s14 = call(libs["ref14"], "encode", w, h, 1, raw)
        assert s15 == s14
        okrec = sha(s15) == row["copy_sha256"] and len(s15) == int(row["copy"])
        rec += okrec
        assert call(libs["ref15"], "decode", w, h, 1, s15) == raw and call(libs["ref14"], "decode", w, h, 1, s15) == raw
        assert call(libs["ref15"], "decode", w, h, 1, s14) == raw
        rrows.append({"suite": "rgba", "id": iid, "width": w, "height": h, "bytes": len(s15), "sha256": sha(s15),
                      "eq_ref14": 1, "recorded_sha_bytes_ok": int(okrec),
                      "ref15_decode_candidate": 1, "ref14_decode_candidate": 1, "ref15_decode_ref14": 1})
    detail += rrows
    summary["suites"]["rgba"] = {"tested": len(rrows), "bytes_equal_ref14": len(rrows),
                                 "recorded_sha_bytes_ok": rec, "total_bytes": sum(r["bytes"] for r in rrows)}
    print("rgba", len(rrows), "recorded", rec, flush=True)
    assert len(rrows) == 148 and rec == 148

    # I420 306 + video 14
    main_rows = read_csv(ROOT / "bin/qoi-next-research/review-rate8/i420.csv")
    video_rows = read_csv(ROOT / "research/qoi-next/yuv9/results/round9_newdata_flags7.csv")
    ridx = raw_index_suffix("_i420.raw")
    for name, rows in (("i420", main_rows), ("video", video_rows)):
        rows2 = [{"id": r["id"], "width": r["width"], "height": r["height"]} for r in rows]
        st = suite(name, rows2, lambda iid, row: i420_raw_for(iid, ridx), 2, libs, detail)
        summary["suites"][name] = st
    assert summary["suites"]["i420"]["tested"] == 306 and summary["suites"]["video"]["tested"] == 14

    # YUVA119
    ref = {r["item"]: r for r in read_csv(ROOT / "research/qoi-next/yuva11/results/comparison.csv")}
    man = {r["id"]: r for r in read_csv(ROOT / "research/qoi-next/perf14/manifests/yuva_full119.tsv", "\t")}
    rows = read_csv(ROOT / "research/qoi-next/yuva11/results/comparison.csv")
    rrows = []; rec = 0
    for row in rows:
        iid = row["item"]; w, h = int(row["width"]), int(row["height"])
        m = man[iid]
        rawp = ROOT / m["raw_path"]
        assert rawp.exists() and rawp.stat().st_size == raw_len(3, w, h)
        raw = rb(rawp)
        assert sha(raw) == m["raw_sha256"] == row["raw_sha256"], ("yuva raw", iid)
        s15 = call(libs["ref15"], "encode", w, h, 3, raw)
        s14 = call(libs["ref14"], "encode", w, h, 3, raw)
        assert s15 == s14
        okrec = sha(s15) == row["stream_sha256"] and len(s15) == int(row["total_bytes"])
        rec += okrec
        assert call(libs["ref15"], "decode", w, h, 3, s15) == raw and call(libs["ref14"], "decode", w, h, 3, s15) == raw
        assert call(libs["ref15"], "decode", w, h, 3, s14) == raw
        rrows.append({"suite": "yuva", "id": iid, "width": w, "height": h, "bytes": len(s15), "sha256": sha(s15),
                      "eq_ref14": 1, "recorded_sha_bytes_ok": int(okrec),
                      "ref15_decode_candidate": 1, "ref14_decode_candidate": 1, "ref15_decode_ref14": 1})
    detail += rrows
    summary["suites"]["yuva"] = {"tested": len(rrows), "bytes_equal_ref14": len(rrows),
                                 "recorded_sha_bytes_ok": rec, "total_bytes": sum(r["bytes"] for r in rrows)}
    print("yuva", len(rrows), "recorded", rec, flush=True)
    assert len(rrows) == 119 and rec == 119

    write_csv(OUT / "real_compare.csv", detail)
    totals = {"old_actual_tested": sum(v["tested"] for v in summary["suites"].values()),
              "old_actual_expected": 646,
              "all_bytes_equal_ref14": all(v["bytes_equal_ref14"] == v["tested"] for v in summary["suites"].values()),
              "all_decode_ok": all(v.get("ref15_decode_candidate_ok", v["tested"]) == v["tested"] for v in summary["suites"].values())}
    summary["totals"] = totals
    (RESULTS / "real_compare_summary.json").write_text(json.dumps(summary, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(totals, ensure_ascii=False, indent=2))
    assert totals["old_actual_tested"] == 646 and totals["all_bytes_equal_ref14"] and totals["all_decode_ok"]

if __name__ == "__main__":
    main()
