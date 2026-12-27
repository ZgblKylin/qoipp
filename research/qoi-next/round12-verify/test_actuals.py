"""Full actual-stream replay against the frozen 873 header and the 798 header.

All datasets are reconstructed from the recorded raw files and compared with
the published actual SHA-256 / byte counts. RGB59 uses the 59 real QNRG
streams on disk (payload migrated to QNC2 with our own independent wrapper).
"""
import csv, hashlib, json, os, struct, sys, time, zlib
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import verifylib as V

O = N = None
FAILS = []

def fail(label, detail):
    if len(FAILS) < 80: print("FAIL", label, str(detail)[:400], flush=True)
    FAILS.append((label, str(detail)[:500]))

def sha(b): return hashlib.sha256(b).hexdigest()

def rows_of(path):
    with open(path, encoding="utf-8-sig", newline="") as f:
        return list(csv.DictReader(f))

def readfile(p):
    with open(p, "rb") as f: return f.read()

def write_csv(name, detail):
    if not detail: return
    with open(os.path.join(V.RESULTS, name), "w", newline="", encoding="utf-8") as f:
        wri = csv.DictWriter(f, fieldnames=list(detail[0].keys())); wri.writeheader(); wri.writerows(detail)

def old_alpha_map():
    return {r["id"]: r for r in csv.DictReader(open(os.path.join(V.ROOT, "research/qoi-next/alpha9/items_alpha9.tsv"), encoding="utf-8-sig"), delimiter="\t")}

def alpha_raw_path(oldmap, iid, suffix):
    if iid in oldmap: return os.path.join(V.ROOT, oldmap[iid][suffix[:-4]])
    return os.path.join(V.ROOT, "bin/qoi-next-research/build-round10-newdata/raw", iid, suffix)

def parse_qnrg(b):
    assert len(b) >= 32 and b[:4] == b"QNRG" and b[4] == 1 and b[5] == 0 and b[6] == 1 and b[7] == 20, "qnrg header"
    assert V.crc32(b[:16]) == struct.unpack_from("<I", b, 16)[0], "qnrg header crc"
    w, h = struct.unpack_from("<II", b, 8)
    bits = struct.unpack_from("<Q", b, len(b) - 12)[0]
    payload = b[20:-12]
    assert len(payload) == (bits + 7) // 8, "qnrg payload length"
    assert V.crc32(payload) == struct.unpack_from("<I", b, len(b) - 4)[0], "qnrg payload crc"
    if bits % 8: assert (payload[-1] >> (bits % 8)) == 0, "qnrg padding"
    return w, h, bits, payload

def verify_stream_decode(label, fmt, flags, w, h, raw, stream, detail_row):
    desc_exp = {"width": w, "height": h, "format": V.FMT[fmt], "colorspace": 0, "flags": flags}
    for tag, c in (("old", O), ("new", N)):
        ret, desc, data, nonnull = c.dec(stream)
        if ret != 0 or data != raw or desc != desc_exp or nonnull != 1:
            fail(label + "_dec_" + tag, (ret, desc, None if data is None else len(data), len(raw)))
            return False
    return True

def run_rgb():
    oldmap = None
    rows = rows_of(os.path.join(V.ROOT, "research/qoi-next/rgb8/results/rgb8_round8_holdout_streams.csv"))
    idx = {}
    for base, dirs, files in os.walk(os.path.join(V.ROOT, "bin/qoi-next-research/data")):
        for f in files:
            if f.endswith("_rgb24.raw"): idx.setdefault(f[:-len("_rgb24.raw")], os.path.join(base, f))
    sdir = os.path.join(V.ROOT, "bin/qoi-next-research/data/round8/actual_rgb8/streams")
    detail = []; t0 = time.time(); totals = {"tested":0,"old_new_equal":0,"decode_old_ok":0,"decode_new_ok":0,"legacy_sha_ok":0,"raw_bytes":0,"legacy_bytes":0,"qnc2_bytes":0,"payload_bits":0}
    for i, r in enumerate(rows):
        iid = r["id"]; w = int(r["width"]); h = int(r["height"])
        sp = os.path.join(sdir, iid + ".rgb8"); rawp = idx.get(iid)
        if not rawp or not os.path.exists(sp):
            fail("rgb_missing_" + iid, (sp, rawp)); continue
        b = readfile(sp); raw = readfile(rawp)
        try:
            sw, sh, bits, payload = parse_qnrg(b)
        except Exception as e:
            fail("rgb_parse_" + iid, repr(e)); continue
        legacy_ok = len(b) == int(r["actual_bytes"]) and bits == int(r["payload_bits"]) and sha(b) == r["stream_sha256"] and sw == w and sh == h
        if not legacy_ok: fail("rgb_meta_" + iid, (len(b), int(r["actual_bytes"]), bits, int(r["payload_bits"])))
        if len(raw) != V.raw_len("rgb", w, h): fail("rgb_rawsize_" + iid, (len(raw), V.raw_len("rgb", w, h))); continue
        mig = V.qnc2_wrap(0x00, w, h, payload, bits)
        ro = O.enc("rgb", 0, w, h, raw); rn = N.enc("rgb", 0, w, h, raw)
        enc_eq = ro[0] == 0 and rn[0] == 0 and ro[1] == rn[1] == mig
        if not enc_eq: fail("rgb_enc_" + iid, (ro[0], rn[0], len(ro[1] or b""), len(rn[1] or b""), len(mig), bytes(ro[1] or b"") == mig if ro[1] else None))
        drow = {"id": iid, "width": w, "height": h, "raw_bytes": len(raw), "payload_bits": bits, "legacy_bytes": len(b), "qnc2_bytes": len(mig), "legacy_sha256": sha(b), "qnc2_sha256": sha(mig), "legacy_meta_ok": int(legacy_ok), "old_new_encode_equal": int(enc_eq)}
        for tag, c in (("old", O), ("new", N)):
            ret, desc, data, nonnull = c.dec(mig)
            ok = ret == 0 and data == raw and desc == {"width":w,"height":h,"format":0,"colorspace":0,"flags":0}
            drow["decode_%s_ok" % tag] = int(ok)
            if not ok: fail("rgb_dec_%s_%s" % (tag, iid), (ret, desc, None if data is None else len(data), len(raw)))
        detail.append(drow)
        totals["tested"] += 1; totals["old_new_equal"] += int(enc_eq); totals["decode_old_ok"] += drow["decode_old_ok"]; totals["decode_new_ok"] += drow["decode_new_ok"]
        totals["legacy_sha_ok"] += int(legacy_ok); totals["raw_bytes"] += len(raw); totals["legacy_bytes"] += len(b); totals["qnc2_bytes"] += len(mig); totals["payload_bits"] += bits
        if (i + 1) % 5 == 0 or i + 1 == len(rows): print("rgb", i + 1, "/", len(rows), "fails", len(FAILS), "t", round(time.time()-t0,1), flush=True)
    totals["expected_streams"] = len(rows); totals["failures"] = len(FAILS); totals["elapsed_s"] = round(time.time()-t0,1)
    write_csv("actual_rgb59.csv", detail)
    return totals

def run_rgba():
    oldmap = old_alpha_map()
    rows = [r for r in rows_of(os.path.join(V.ROOT, "research/qoi-next/rgba11/results/comparison.csv")) if r.get("profile") == "b8"]
    detail = []; t0 = time.time(); totals = {"rows":len(rows),"tested":0,"old_new_equal":0,"recorded_sha_ok":0,"recorded_bytes_ok":0,"decode_old_ok":0,"decode_new_ok":0,"raw_bytes":0,"stream_bytes":0,"recorded_stream_bytes":0,"decode_old_new_equal":0}
    for i, r in enumerate(rows):
        iid = r["item"]; w = int(r["width"]); h = int(r["height"])
        rawp = alpha_raw_path(oldmap, iid, "rgba32.raw")
        if not os.path.exists(rawp): fail("rgba_raw_missing_" + iid, rawp); continue
        raw = readfile(rawp)
        if len(raw) != V.raw_len("rgba", w, h): fail("rgba_rawsize_" + iid, (len(raw), V.raw_len("rgba", w, h))); continue
        ro = O.enc("rgba", 0, w, h, raw); rn = N.enc("rgba", 0, w, h, raw)
        enc_eq = ro[0] == 0 and rn[0] == 0 and ro[1] == rn[1]
        if not enc_eq: fail("rgba_enc_" + iid, (ro[0], rn[0], len(ro[1] or b""), len(rn[1] or b"")))
        stream = ro[1] or b""; sha_ok = sha(stream) == r["stream_sha256"]; bytes_ok = len(stream) == int(r["actual_bytes"])
        if not sha_ok or not bytes_ok: fail("rgba_actual_" + iid, (len(stream), int(r["actual_bytes"]), sha(stream), r["stream_sha256"]))
        drow = {"id": iid, "width": w, "height": h, "raw_bytes": len(raw), "stream_bytes": len(stream), "recorded_bytes": int(r["actual_bytes"]), "stream_sha256": sha(stream), "recorded_sha256": r["stream_sha256"], "old_new_encode_equal": int(enc_eq), "recorded_sha_ok": int(sha_ok), "recorded_bytes_ok": int(bytes_ok)}
        for tag, c in (("old", O), ("new", N)):
            ret, desc, data, nonnull = c.dec(stream)
            ok = ret == 0 and data == raw and desc == {"width":w,"height":h,"format":1,"colorspace":0,"flags":0} and nonnull == 1
            drow["decode_%s_ok" % tag] = int(ok)
            if not ok: fail("rgba_dec_%s_%s" % (tag, iid), (ret, desc, None if data is None else len(data), len(raw)))
            if tag == "old": old_data = data
            else: drow["decode_old_new_equal"] = int(old_data == data)
        detail.append(drow)
        totals["tested"] += 1; totals["old_new_equal"] += int(enc_eq); totals["recorded_sha_ok"] += int(sha_ok); totals["recorded_bytes_ok"] += int(bytes_ok)
        totals["decode_old_ok"] += drow["decode_old_ok"]; totals["decode_new_ok"] += drow["decode_new_ok"]; totals["raw_bytes"] += len(raw); totals["stream_bytes"] += len(stream); totals["recorded_stream_bytes"] += int(r["actual_bytes"]); totals["decode_old_new_equal"] += drow.get("decode_old_new_equal",0)
        if (i + 1) % 10 == 0 or i + 1 == len(rows): print("rgba", i + 1, "/", len(rows), "fails", len(FAILS), "t", round(time.time()-t0,1), flush=True)
    totals["expected_rows"] = 119; totals["failures"] = len(FAILS); totals["elapsed_s"] = round(time.time()-t0,1)
    totals["actual_files_present"] = os.path.isdir(os.path.join(V.ROOT, "bin/qoi-next-research/build-rgba11/streams/b8"))
    totals["evidence_mode"] = "rebuilt from raw and matched recorded actual SHA-256/bytes (rgba11 comparison.csv)"
    write_csv("actual_rgba119.csv", detail)
    return totals

def run_yuva():
    oldmap = old_alpha_map()
    rows = rows_of(os.path.join(V.ROOT, "research/qoi-next/yuva11/results/comparison.csv"))
    detail = []; t0 = time.time(); totals = {"rows":len(rows),"tested":0,"old_new_equal":0,"recorded_sha_ok":0,"recorded_bytes_ok":0,"raw_sha_ok":0,"decode_old_ok":0,"decode_new_ok":0,"raw_bytes":0,"stream_bytes":0,"recorded_stream_bytes":0,"decode_old_new_equal":0}
    for i, r in enumerate(rows):
        iid = r["item"]; w = int(r["width"]); h = int(r["height"])
        rawp = alpha_raw_path(oldmap, iid, "yuva420p.raw")
        if not os.path.exists(rawp): fail("yuva_raw_missing_" + iid, rawp); continue
        raw = readfile(rawp)
        if len(raw) != V.raw_len("yuva", w, h): fail("yuva_rawsize_" + iid, (len(raw), V.raw_len("yuva", w, h))); continue
        raw_ok = sha(raw) == r["raw_sha256"]
        if not raw_ok: fail("yuva_rawsha_" + iid, (sha(raw), r["raw_sha256"]))
        ro = O.enc("yuva", 1, w, h, raw); rn = N.enc("yuva", 1, w, h, raw)
        enc_eq = ro[0] == 0 and rn[0] == 0 and ro[1] == rn[1]
        if not enc_eq: fail("yuva_enc_" + iid, (ro[0], rn[0], len(ro[1] or b""), len(rn[1] or b"")))
        stream = ro[1] or b""; sha_ok = sha(stream) == r["stream_sha256"]; bytes_ok = len(stream) == int(r["total_bytes"])
        if not sha_ok or not bytes_ok: fail("yuva_actual_" + iid, (len(stream), int(r["total_bytes"]), sha(stream), r["stream_sha256"]))
        drow = {"id": iid, "width": w, "height": h, "raw_bytes": len(raw), "stream_bytes": len(stream), "recorded_bytes": int(r["total_bytes"]), "stream_sha256": sha(stream), "recorded_sha256": r["stream_sha256"], "old_new_encode_equal": int(enc_eq), "recorded_sha_ok": int(sha_ok), "recorded_bytes_ok": int(bytes_ok), "raw_sha_ok": int(raw_ok)}
        for tag, c in (("old", O), ("new", N)):
            ret, desc, data, nonnull = c.dec(stream)
            ok = ret == 0 and data == raw and desc == {"width":w,"height":h,"format":3,"colorspace":0,"flags":1} and nonnull == 1
            drow["decode_%s_ok" % tag] = int(ok)
            if not ok: fail("yuva_dec_%s_%s" % (tag, iid), (ret, desc, None if data is None else len(data), len(raw)))
            if tag == "old": old_data = data
            else: drow["decode_old_new_equal"] = int(old_data == data)
        detail.append(drow)
        totals["tested"] += 1; totals["old_new_equal"] += int(enc_eq); totals["recorded_sha_ok"] += int(sha_ok); totals["recorded_bytes_ok"] += int(bytes_ok); totals["raw_sha_ok"] += int(raw_ok)
        totals["decode_old_ok"] += drow["decode_old_ok"]; totals["decode_new_ok"] += drow["decode_new_ok"]; totals["raw_bytes"] += len(raw); totals["stream_bytes"] += len(stream); totals["recorded_stream_bytes"] += int(r["total_bytes"]); totals["decode_old_new_equal"] += drow.get("decode_old_new_equal",0)
        if (i + 1) % 10 == 0 or i + 1 == len(rows): print("yuva", i + 1, "/", len(rows), "fails", len(FAILS), "t", round(time.time()-t0,1), flush=True)
    totals["expected_rows"] = 119; totals["failures"] = len(FAILS); totals["elapsed_s"] = round(time.time()-t0,1)
    totals["actual_files_present"] = os.path.isdir(os.path.join(V.ROOT, "bin/qoi-next-research/build-yuva11/streams"))
    totals["evidence_mode"] = "rebuilt from raw, raw SHA matched; stream matched recorded actual SHA-256/bytes (yuva11 comparison.csv)"
    write_csv("actual_yuva119.csv", detail)
    return totals

def run_r11():
    items = rows_of(os.path.join(V.ROOT, "research/qoi-next/round11-newdata/results/r11_items.csv"))
    act = {r["id"]: r for r in rows_of(os.path.join(V.ROOT, "research/qoi-next/round11-newdata/results/r11_candidates_actual.csv"))}
    detail = []; t0 = time.time()
    totals = {"items":len(items),"layout_rows":0,"old_new_equal":0,"recorded_sha_ok":0,"recorded_bytes_ok":0,"rawwsize_ok":0,"raw_sha_ok":0,"decode_old_ok":0,"decode_new_ok":0,"raw_bytes":0,"stream_bytes":0}
    for i, it in enumerate(items):
        iid = it["id"]; w = int(it["width"]); h = int(it["height"]); a = act[iid]
        for fmt, rawfile, flags, sha_col, bytes_col, rawsha_col, rawbytes_col, fmtnumeric in (
            ("rgba", "rgba32.raw", 0, "rgba11_0x24_stream_sha256", "rgba11_0x24_bytes", "rgba32_sha256", "rgba32_bytes", 1),
            ("yuva", "yuva420p.raw", 1, "yuva11_0x15_stream_sha256", "yuva11_0x15_bytes", "yuva420p_sha256", "yuva420p_bytes", 3)):
            rawp = os.path.join(V.ROOT, "bin/qoi-next-research/build-round11-newdata/raw", iid, rawfile)
            if not os.path.exists(rawp): fail("r11_missing_" + iid + "_" + fmt, rawp); continue
            raw = readfile(rawp)
            size_ok = len(raw) == V.raw_len(fmt, w, h) == int(it[rawbytes_col])
            rawsha_ok = sha(raw) == it[rawsha_col]
            if not size_ok: fail("r11_rawsize_" + iid + "_" + fmt, (len(raw), V.raw_len(fmt, w, h), it[rawbytes_col]))
            if not rawsha_ok: fail("r11_rawsha_" + iid + "_" + fmt, sha(raw))
            ro = O.enc(fmt, flags, w, h, raw); rn = N.enc(fmt, flags, w, h, raw)
            enc_eq = ro[0] == 0 and rn[0] == 0 and ro[1] == rn[1]
            if not enc_eq: fail("r11_enc_" + iid + "_" + fmt, (ro[0], rn[0], len(ro[1] or b""), len(rn[1] or b"")))
            stream = ro[1] or b""; sha_ok = sha(stream) == a[sha_col]; bytes_ok = len(stream) == int(a[bytes_col])
            if not sha_ok or not bytes_ok: fail("r11_actual_" + iid + "_" + fmt, (len(stream), int(a[bytes_col]), sha(stream), a[sha_col]))
            drow = {"id": iid, "format": fmt, "width": w, "height": h, "raw_bytes": len(raw), "stream_bytes": len(stream), "recorded_bytes": int(a[bytes_col]), "stream_sha256": sha(stream), "recorded_sha256": a[sha_col], "raw_sha_ok": int(rawsha_ok), "raw_size_ok": int(size_ok), "old_new_encode_equal": int(enc_eq), "recorded_sha_ok": int(sha_ok), "recorded_bytes_ok": int(bytes_ok)}
            for tag, c in (("old", O), ("new", N)):
                ret, desc, data, nonnull = c.dec(stream)
                ok = ret == 0 and data == raw and desc == {"width":w,"height":h,"format":fmtnumeric,"colorspace":0,"flags":flags} and nonnull == 1
                drow["decode_%s_ok" % tag] = int(ok)
                if not ok: fail("r11_dec_%s_%s_%s" % (tag, iid, fmt), (ret, desc, None if data is None else len(data), len(raw)))
                if tag == "old": old_data = data
                else: drow["decode_old_new_equal"] = int(old_data == data)
            detail.append(drow)
            totals["layout_rows"] += 1; totals["old_new_equal"] += int(enc_eq); totals["recorded_sha_ok"] += int(sha_ok); totals["recorded_bytes_ok"] += int(bytes_ok); totals["rawwsize_ok"] += int(size_ok); totals["raw_sha_ok"] += int(rawsha_ok)
            totals["decode_old_ok"] += drow["decode_old_ok"]; totals["decode_new_ok"] += drow["decode_new_ok"]; totals["raw_bytes"] += len(raw); totals["stream_bytes"] += len(stream)
        if (i + 1) % 5 == 0 or i + 1 == len(items): print("r11", i + 1, "/", len(items), "fails", len(FAILS), "t", round(time.time()-t0,1), flush=True)
    totals["failures"] = len(FAILS); totals["elapsed_s"] = round(time.time()-t0,1)
    totals["evidence_mode"] = "rebuilt from recovered raw; raw SHA/bytes matched r11_items.csv; stream matched recorded r11_candidates_actual.csv SHA-256/bytes"
    write_csv("actual_r11_25.csv", detail)
    return totals

def i420_raw_for(iid, ridx):
    if iid in ridx: return ridx[iid]
    if iid.startswith("auto_cam"):
        return os.path.join(V.ROOT, "bin/qoi-next-research/data/round6/raw/auto", iid[len("auto_"):] + "_i420.raw")
    return None

def run_i420(label, csvpath, bits_col, bytes_col, out_csv, expected_rows):
    ridx = {}
    for base, dirs, files in os.walk(os.path.join(V.ROOT, "bin/qoi-next-research/data")):
        for f in files:
            if f.endswith("_i420.raw"): ridx.setdefault(f[:-len("_i420.raw")], os.path.join(base, f))
    rows = rows_of(csvpath)
    detail = []; t0 = time.time()
    totals = {"rows":len(rows),"raw_available":0,"tested":0,"old_new_equal":0,"decode_old_ok":0,"decode_new_ok":0,"raw_bytes":0,"stream_bytes":0,"bits_meta_present":0,"bits_meta_match":0}
    for i, r in enumerate(rows):
        iid = r["id"]; w = int(r["width"]); h = int(r["height"])
        rawp = i420_raw_for(iid, ridx)
        if not rawp or not os.path.exists(rawp) or os.path.getsize(rawp) != V.raw_len("i420", w, h):
            fail(label + "_raw_missing_" + iid, rawp); continue
        totals["raw_available"] += 1
        raw = readfile(rawp)
        ro = O.enc("i420", 0, w, h, raw); rn = N.enc("i420", 0, w, h, raw)
        enc_eq = ro[0] == 0 and rn[0] == 0 and ro[1] == rn[1]
        if not enc_eq: fail(label + "_enc_" + iid, (ro[0], rn[0], len(ro[1] or b""), len(rn[1] or b"")))
        stream = ro[1] or b""
        hs = V.qnc2_head(stream)[3] if stream[:4] == b"QNC2" else -1
        drow = {"id": iid, "width": w, "height": h, "raw_bytes": len(raw), "stream_bytes": len(stream), "stream_sha256": sha(stream), "old_new_encode_equal": int(enc_eq)}
        bits_s = r.get(bits_col, "")
        if bits_s:
            bits = int(bits_s); totals["bits_meta_present"] += 1
            bits_ok = hs > 0 and len(stream) - hs - 4 == (bits + 7) // 8
            drow["csv_payload_bits"] = bits; drow["csv_bits_match"] = int(bits_ok)
            totals["bits_meta_match"] += int(bits_ok)
            if not bits_ok: fail(label + "_bits_" + iid, (len(stream), hs, bits))
        exp_bytes = r.get(bytes_col, "")
        if exp_bytes: drow["csv_legacy_bytes"] = int(exp_bytes)
        for tag, c in (("old", O), ("new", N)):
            ret, desc, data, nonnull = c.dec(stream)
            ok = ret == 0 and data == raw and desc == {"width":w,"height":h,"format":2,"colorspace":0,"flags":0} and nonnull == 1
            drow["decode_%s_ok" % tag] = int(ok)
            if not ok: fail("%s_dec_%s_%s" % (label, tag, iid), (ret, desc, None if data is None else len(data), len(raw)))
            if tag == "old": old_data = data
            else: drow["decode_old_new_equal"] = int(old_data == data)
        detail.append(drow)
        totals["tested"] += 1; totals["old_new_equal"] += int(enc_eq); totals["decode_old_ok"] += drow["decode_old_ok"]; totals["decode_new_ok"] += drow["decode_new_ok"]; totals["raw_bytes"] += len(raw); totals["stream_bytes"] += len(stream)
        if (i + 1) % 20 == 0 or i + 1 == len(rows): print(label, i + 1, "/", len(rows), "fails", len(FAILS), "t", round(time.time()-t0,1), flush=True)
    totals["expected_rows"] = expected_rows; totals["failures"] = len(FAILS); totals["elapsed_s"] = round(time.time()-t0,1)
    write_csv(out_csv, detail)
    return totals

def main():
    global O, N
    sections = sys.argv[1:] or ["rgb", "rgba", "yuva", "r11", "i420", "video"]
    os.makedirs(V.RESULTS, exist_ok=True)
    O = V.Client(os.path.join(V.BUILD, "cli798_old")); N = V.Client(os.path.join(V.BUILD, "cli798_new"))
    summary = {"mode": {"target": "cli798_new (798, SHA D8D2...) vs cli798_old (frozen c7fd824 873, SHA 88ECA...)"},
               "started_sections": sections}
    for sec in sections:
        if sec == "rgb": summary["rgb59"] = run_rgb()
        elif sec == "rgba": summary["rgba119"] = run_rgba()
        elif sec == "yuva": summary["yuva119"] = run_yuva()
        elif sec == "r11": summary["r11_25"] = run_r11()
        elif sec == "i420":
            summary["i420_306"] = run_i420("i420", os.path.join(V.ROOT, "bin/qoi-next-research/review-rate8/i420.csv"), "payload_bits", "tailTagRow", "actual_i420_306.csv", 306)
        elif sec == "video":
            summary["video14"] = run_i420("video", os.path.join(V.ROOT, "research/qoi-next/yuv9/results/round9_newdata_flags7.csv"), "payload_bits", "encoded_bytes", "actual_video14.csv", 14)
        else: raise SystemExit("unknown section " + sec)
        print("SECTION", sec, json.dumps(summary[list(summary.keys())[-1]]), flush=True)
        with open(os.path.join(V.RESULTS, "actuals_%s.json" % "_".join(sections)), "w", encoding="utf-8") as f:
            json.dump(summary, f, indent=2, ensure_ascii=False)
    summary["failures"] = len(FAILS); summary["failure_detail"] = FAILS[:40]
    with open(os.path.join(V.RESULTS, "actuals_%s.json" % "_".join(sections)), "w", encoding="utf-8") as f:
        json.dump(summary, f, indent=2, ensure_ascii=False)
    print(json.dumps(summary, indent=2))
    return 0 if not FAILS else 1

if __name__ == "__main__":
    sys.exit(main())
