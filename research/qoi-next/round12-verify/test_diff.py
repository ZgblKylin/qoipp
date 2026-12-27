"""Differential encode/decode fuzz: frozen 873 header vs 798 simplified header.

Every case is generated independently in Python (verifylib.gen), sent to two
separate driver binaries, and compared for exact stream bytes, header fields,
decode raw bytes and decoded descriptor. Cases labelled 'full' also verify the
old/new decoder on the same stream and round-trip against the generated raw.
"""
import csv, hashlib, json, os, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import verifylib as V

FAILS = []
DETAIL = []

def fail(label, detail):
    if len(FAILS) < 200:
        print("FAIL", label, detail, flush=True)
    FAILS.append((label, str(detail)[:500]))

def first_diff(a, b):
    n = min(len(a), len(b))
    for i in range(n):
        if a[i] != b[i]:
            return (i, a[i], b[i])
    if len(a) != len(b):
        return (n, len(a), len(b))
    return None

def check_case(o, n, label, fmt, w, h, raw, outfmt="keep", save_detail=True):
    assert len(raw) == V.raw_len(fmt, w, h), (label, len(raw), V.raw_len(fmt, w, h))
    st = {"label": label, "format": fmt, "width": w, "height": h, "raw_bytes": len(raw)}
    flags = V.FLAGS[fmt]
    ro = o.enc(fmt, flags, w, h, raw)
    rn = n.enc(fmt, flags, w, h, raw)
    if ro[0] != 0 or rn[0] != 0:
        fail(label, ("enc ret", ro[0], rn[0], len(ro[1] or b""), len(rn[1] or b"")))
        return st
    if ro[1] != rn[1]:
        fail(label, ("enc stream diff", len(ro[1]), len(rn[1]), first_diff(ro[1], rn[1])))
    if ro[2] != len(ro[1]) or rn[2] != len(rn[1]):
        fail(label, "enc size mismatch")
    stream = ro[1]
    st["stream_bytes"] = len(stream)
    st["stream_sha256"] = V.sha(stream)
    # independent header split
    try:
        lf, hw, hh, hs = V.qnc2_head(stream)
        if (lf, hw, hh) != (V.LF[fmt], w, h):
            fail(label, ("own header mismatch", lf, hw, hh))
    except Exception as e:
        fail(label, ("own header exception", repr(e)))
    ho = o.hdr(stream); hn = n.hdr(stream)
    if ho != hn:
        fail(label, ("hdr old/new", ho, hn))
    if ho[0] != 0 or (ho[1]["width"], ho[1]["height"], ho[1]["format"], ho[1]["flags"]) != (w, h, V.FMT[fmt], flags):
        fail(label, ("hdr fields", ho))
    do = o.dec(stream, outfmt); dn = n.dec(stream, outfmt)
    rd, desc, data, nonnull = do
    rdn, descn, datan, nonnulln = dn
    if rd != 0 or rdn != 0:
        fail(label, ("dec ret", rd, rdn))
    if desc != descn:
        fail(label, ("dec desc old/new", desc, descn))
    expected_desc = {"width": w, "height": h, "format": V.FMT[fmt], "colorspace": 0, "flags": flags}
    if desc != expected_desc:
        fail(label, ("dec desc", desc, expected_desc))
    if data != raw or datan != raw:
        fail(label, ("dec raw", data is not None and len(data), datan is not None and len(datan), len(raw)))
    if nonnull != 1 or nonnulln != 1:
        fail(label, ("dec out nonnull", nonnull, nonnulln))
    st["encode_equal"] = int(ro[1] == rn[1]); st["decode_old_ok"] = int(rd == 0 and data == raw); st["decode_new_ok"] = int(rdn == 0 and datan == raw)
    if save_detail: DETAIL.append(st)
    return st

def build_cases():
    cases = []  # (fmt, w, h, pat, seed)
    seed = 0
    def add(fmt, w, h, pat):
        nonlocal seed
        seed += 1
        cases.append((fmt, w, h, pat, seed))
    rgbp = ["rand","zero","const","edge","gradient","palette","small_delta","alpha","rowrepeat","runs","mixed8"]
    yuvp = ["rand","zero","const","gradient","edge","rows","sparse","rowsmix","checker","smallrand"]
    # 1. all widths 1..33 at several small heights, alternating patterns
    for fmt in ("rgb", "rgba"):
        for w in range(1, 34):
            for h in (1, 2, 3, 5, 8):
                add(fmt, w, h, rgbp[(w * 3 + h * 5) % len(rgbp)])
        for w in (1, 2, 3, 7, 8, 9, 15, 16, 17, 24, 31, 32, 33, 63, 64, 65, 127, 128, 129, 255, 256, 257):
            add(fmt, w, 2, "runs"); add(fmt, w, 3, "rowrepeat"); add(fmt, w, 4, "mixed8")
            add(fmt, w, 2, "alpha" if fmt == "rgba" else "small_delta")
    for fmt in ("i420", "yuva"):
        for w in range(1, 34):
            for h in (1, 2, 3, 4, 5, 7, 8, 9, 16, 17):
                add(fmt, w, h, yuvp[(w * 2 + h * 3) % len(yuvp)])
    # 2. standard synthetic sizes from the historical matrix, all patterns
    syn_sizes = [(1,1),(2,3),(3,2),(4,4),(7,5),(8,8),(9,7),(15,9),(16,16),(17,5),(18,3),(31,17),(33,4),(63,3),(127,5),(128,3),(129,2),(256,2),(257,1),(512,3),(513,2),(1024,2),(1025,1)]
    for fmt, pats in (("rgb", rgbp), ("rgba", rgbp), ("i420", yuvp), ("yuva", yuvp)):
        for (w, h) in syn_sizes:
            for pat in pats:
                add(fmt, w, h, pat)
    # 3. alpha/gap8 focused random larger images
    for i in range(30):
        w = [64, 65, 96, 127, 128, 129, 200, 257][i % 8]
        h = [17, 23, 31, 40][i % 4]
        add("rgba", w, h, ["alpha", "palette", "runs", "mixed8", "small_delta"][i % 5])
        add("rgb", w, h, ["runs", "mixed8", "small_delta", "rowrepeat"][i % 4])
        add("i420", w, h, ["sparse", "rowsmix", "rows", "rand"][i % 4])
        add("yuva", w, h, ["sparse", "rowsmix", "rows", "rand", "const"][i % 5])
    # 4. COPY_UP history limit: row bytes <= 49152 inclusive
    for fmt, dims in (("rgb", [(16384,2),(16385,2),(16384,3),(16385,3),(16383,2),(16386,2),(49152//3,2),(49152//3+1,2)]),
                      ("rgba", [(12288,2),(12289,2),(12288,3),(12289,3),(12287,2),(12290,2),(49152//4,2),(49152//4+1,2)])):
        for w, h in dims:
            for pat in ("rowrepeat", "mixed8", "const"):
                add(fmt, w, h, pat)
    # 5. max widths / heights and odd boundaries
    for fmt in ("rgb", "rgba"):
        for w, h in [(65536,1),(1,65536),(65535,1),(3,65535),(32767,1),(16384,1)]:
            for pat in ("gradient", "const", "rowrepeat"):
                add(fmt, w, h, pat)
    for fmt in ("i420", "yuva"):
        for w, h in [(65536,1),(65536,2),(1,65536),(2,65536),(3,65535),(65535,1),(65535,2),(32768,1),(32767,2)]:
            for pat in ("const", "rows", "rowsmix", "gradient"):
                add(fmt, w, h, pat)
    return cases

def rowrun_boundary_cases():
    """Exact-height YUVA frames aimed at gamma/row-envelope run lengths."""
    cases = []
    def yuv_from_planes(w, h, yrows, urows, vrows, arows):
        out = bytearray()
        for rows in (yrows, urows, vrows, arows): out += b"".join(rows)
        return bytes(out)
    def mk(w, h, plane_fn):
        cw, chh = (w + 1) // 2, (h + 1) // 2
        return yuv_from_planes(w, h, plane_fn(w, h, 0), plane_fn(cw, chh, 1), plane_fn(cw, chh, 2), plane_fn(w, h, 3))
    boundaries = [1,2,3,4,5,7,8,9,15,16,17,31,32,33,63,64,65,127,128,129,255,256,257,511,512,513,1023,1024,1025,4095,4096,4097,32767,32768,32769,65535,65536]
    # a) width 1: all rows constant -> one constant run per plane (or value switches)
    for n in boundaries:
        raw = mk(1, n, lambda pw, ph, pi: [bytes([(7 + pi) & 255])] * ph)
        cases.append(("yuva_w1_const_%d" % n, "yuva", 1, n, raw))
    # b) width 2, nonconstant row 0 then repeats -> repeat run length h-1
    for n in [2,3,4,5,7,8,9,15,16,17,31,32,33,63,64,65,127,128,129,255,256,257,1023,1024,4096,32768,32769,65535,65536]:
        def pf(pw, ph, pi, n=n):
            if pw == 1:
                return [bytes([(19 + pi) & 255])] * ph
            base = bytes([11 + pi, 201 - pi]) if pw == 2 else bytes([11 + pi, 201 - pi] + [77] * (pw - 2))
            rows = [base] * ph
            # row 0 nonconstant (base has two different values), all subsequent repeat it
            return rows
        raw = mk(2, n, pf)
        cases.append(("yuva_w2_repeat_%d" % n, "yuva", 2, n, raw))
    # c) alternating constant values (run length 1) and mixed row kinds, multiple planes
    for n in [1,2,3,4,5,8,9,15,16,17,31,32,33,63,64,65,127,128,129,255,256,257,1025]:
        def pf(pw, ph, pi, n=n):
            rows = []
            for y in range(ph):
                m = (y + pi) % 6
                if m == 0: rows.append(bytes([(y * 3 + pi) & 255]) * pw)
                elif m == 1: rows.append(bytes([(y * 3 + pi + 5) & 255]) * pw)
                elif m == 2: rows.append(bytes(((x * 7 + y + pi) & 255) for x in range(pw)))
                elif m == 3: rows.append(rows[0] if rows else bytes([(y * 3 + pi) & 255]) * pw)  # repeat row 0 if up
                elif m == 4: rows.append(bytes([(y * 3 + pi + 9) & 255]) * pw)
                else: rows.append(bytes(((x * 13 + y * 2 + pi) & 255) for x in range(pw)))
            return rows
        raw = mk(3, n, pf)
        cases.append(("yuva_w3_mixed_%d" % n, "yuva", 3, n, raw))
    # d) constant run splits: same value reappears after another run; runs of exact lengths
    for n in [65536, 65535, 1025, 513, 257, 129, 65]:
        for lens in ([1, n - 1], [2, n - 2], [n // 2, n - n // 2], [1, 1, 1, n - 3]) if n > 8 else ([1, n - 1],):
            if min(lens) < 1: continue
            def pf(pw, ph, pi, lens=lens):
                if pi in (1, 2):
                    return [bytes([(pi * 31) & 255]) * pw] * ph
                rows = []; v = 3
                for ln in lens:
                    rows += [bytes([(v + pi) & 255]) * pw] * ln
                    v = (v + 17) & 255
                return rows
            raw = mk(2, n, pf)
            cases.append(("yuva_split_h%d_%s" % (n, "_".join(map(str, lens))), "yuva", 2, n, raw))
    return cases

def main():
    quick = "--quick" in sys.argv
    os.makedirs(V.RESULTS, exist_ok=True)
    oldexe = os.path.join(V.BUILD, "cli798_old"); newexe = os.path.join(V.BUILD, "cli798_new")
    if "--target" in sys.argv:
        newexe = os.path.join(V.BUILD, sys.argv[sys.argv.index("--target") + 1])
    tag = sys.argv[sys.argv.index("--tag") + 1] if "--tag" in sys.argv else ""
    o = V.Client(oldexe); n = V.Client(newexe)
    t0 = time.time()
    cases = build_cases()
    if quick:
        cases = cases[:120]
    for i, (fmt, w, h, pat, seed) in enumerate(cases):
        raw = V.gen(fmt, w, h, pat, seed)
        outfmt = "keep" if seed % 4 else V.FMT[fmt]
        check_case(o, n, "fuzz_%s_%dx%d_%s_%d" % (fmt, w, h, pat, seed), fmt, w, h, raw, outfmt)
        if (i + 1) % 200 == 0:
            print("fuzz", i + 1, "/", len(cases), "fails", len(FAILS), "t", round(time.time() - t0, 1), flush=True)
    fuzz_n = len(cases)
    rrcases = rowrun_boundary_cases()
    for i, (label, fmt, w, h, raw) in enumerate(rrcases):
        assert len(raw) == V.raw_len(fmt, w, h), (label, len(raw), V.raw_len(fmt, w, h))
        check_case(o, n, label, fmt, w, h, raw, "keep")
        if (i + 1) % 50 == 0:
            print("rowrun", i + 1, "/", len(rrcases), "fails", len(FAILS), "t", round(time.time() - t0, 1), flush=True)
    st = {
        "fuzz_cases": fuzz_n, "rowrun_boundary_cases": len(rrcases),
        "total_cases": fuzz_n + len(rrcases), "failures": len(FAILS),
        "failure_detail": FAILS[:30], "elapsed_s": round(time.time() - t0, 2),
        "old_sha256": V.sha(open(os.path.join(V.BUILD, "old/qoi_next.h"), "rb").read()),
        "new_sha256": V.sha(open(os.path.join(V.BUILD, "new/qoi_next.h"), "rb").read()),
        "target_exe": os.path.basename(newexe),
    }
    if quick:
        print(json.dumps(st, indent=2)); return 0 if not FAILS else 1
    with open(os.path.join(V.RESULTS, "fuzz_diff%s.json" % tag), "w", encoding="utf-8") as f:
        json.dump(st, f, indent=2, ensure_ascii=False)
    with open(os.path.join(V.RESULTS, "fuzz_diff_cases%s.csv" % tag), "w", newline="", encoding="utf-8") as f:
        wri = csv.DictWriter(f, fieldnames=["label","format","width","height","raw_bytes","stream_bytes","stream_sha256","encode_equal","decode_old_ok","decode_new_ok"])
        wri.writeheader(); wri.writerows(DETAIL)
    print(json.dumps(st, indent=2))
    return 0 if not FAILS else 1

if __name__ == "__main__":
    sys.exit(main())
