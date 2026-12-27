"""Hand-crafted syntax differential tests: old 873 vs new 798 decoder.

Expectations are computed by the independent Python builders in crafted.py.
Every stream is decoded by BOTH C implementations (KEEP and native fmt) and
must return the predicted raw bytes and descriptor.
"""
import json, os, random, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import verifylib as V
import crafted as C

FAILS = []
COUNT = 0
BY_FMT = {}

def fail(label, detail):
    if len(FAILS) < 60: print("FAIL", label, str(detail)[:400], flush=True)
    FAILS.append((label, str(detail)[:500]))

def check(o, n, label, fmt, w, h, stream, expected):
    global COUNT
    COUNT += 1
    BY_FMT[fmt] = BY_FMT.get(fmt, 0) + 1
    flags = V.FLAGS[fmt]
    expdesc = {"width": w, "height": h, "format": V.FMT[fmt], "colorspace": 0, "flags": flags}
    hdrs = []
    for tag, c in (("old", o), ("new", n)):
        ret, hd = c.hdr(stream)
        hdrs.append((ret, hd))
        if ret != 0 or (hd["width"], hd["height"], hd["format"], hd["flags"]) != (w, h, V.FMT[fmt], flags):
            fail(label, ("hdr " + tag, ret, hd))
        for of in (V.KEEP, V.FMT[fmt]):
            ret, desc, data, nonnull = c.dec(stream, of)
            if ret != 0:
                fail(label, ("dec " + tag + " outfmt=" + str(of), ret, V.ERR_NAMES[ret] if 0 <= ret < len(V.ERR_NAMES) else "?"))
                continue
            if desc != expdesc:
                fail(label, ("desc " + tag, desc, expdesc))
            if data != expected:
                fd = None
                if data is not None and len(data) == len(expected):
                    for i in range(len(data)):
                        if data[i] != expected[i]: fd = (i, data[i], expected[i]); break
                fail(label, ("raw " + tag, "len", None if data is None else len(data), len(expected), "firstdiff", fd))
            if nonnull != 1:
                fail(label, ("nonnull " + tag, nonnull))
    if hdrs[0] != hdrs[1]:
        fail(label, ("hdr old/new", hdrs))

def rgb_program(ch, w, h, seed):
    rng = random.Random(seed)
    b = C.RgbBuilder(w, h, ch)
    for y in range(h):
        b.begin_row()
        while b.x < w:
            left = w - b.x
            if left < 8:
                if ch == 3:
                    pix = [(rng.randrange(256), rng.randrange(256), rng.randrange(256)) for _ in range(left)]
                    b.tail_rgb(pix)
                else:
                    for _ in range(left):
                        if rng.random() < 0.35:
                            b.tail_rgba_same(1)
                        else:
                            b.tail_rgba_changed(C.rand_gpix(rng, b.st))
                continue
            ops = ["gw", "mask", "run"] + (["copy"] if (y > 0 and b.hist) else [])
            op = rng.choices(ops, weights=[5, 5, 3] + ([2] if "copy" in ops else []))[0]
            if op == "run":
                maxc = min(256, left // 8)
                cnt = rng.choice([1, 1, maxc, rng.randint(1, maxc)])
                b.run(cnt)
            elif op == "copy":
                b.copy()
            elif op == "gw":
                tags = [rng.randint(0, 7) for _ in range(ch)]
                if rng.random() < 0.08: tags = [0] * ch
                res = []
                for j in range(ch):
                    wd = C.WTAB[tags[j]]; mx = (1 << wd) - 1
                    if mx == 0: res.append([0] * 8)
                    else: res.append([rng.choice([0, 1, mx, mx // 2, rng.randrange(mx + 1)]) & mx for _ in range(8)])
                b.gw(tags, res)
            else:
                mask = rng.choice([0, 1, 2, 3, 0x55, 0xAA, 0xFF, rng.randrange(256)])
                descs = [C.rand_gpix(rng, b.st) for _ in range(bin(mask).count("1"))]
                b.mask(mask, descs)
        b.end_row()
    return b.finish()

def emit_zero_gh_row(b, pw):
    x = 0
    while pw - x >= 16:
        cnt = min(256, (pw - x) // 16)
        b.bw.put(15, 4); b.bw.put(0, 1); b.bw.put(cnt - 1, 8)
        x += cnt * 16
    if x < pw:
        b.bw.put(0, 4)  # tag 0: n = pw-x < 16 all zero residuals
        x = pw

def finish_yuv(b, expected):
    payload = b.bw.bytes(); bits = b.bw.n
    assert (bits + 7) // 8 == len(payload)
    assert len(expected) == V.raw_len(b.fmt, b.w, b.h), (len(expected), V.raw_len(b.fmt, b.w, b.h))
    return V.qnc2_wrap(V.LF[b.fmt], b.w, b.h, payload, bits), bytes(expected)

def rgb_targeted(o, n):
    # 1. GW all-zero widths at row start: RGBA yields transparent black, not 000000FF
    for ch in (3, 4):
        b = C.RgbBuilder(8, 1, ch); b.begin_row(); b.gw([0] * ch, [[0] * 8 for _ in range(ch)]); b.end_row()
        stream, exp = b.finish(); check(o, n, "gw_zero_w%d_h1" % ch, "rgb" if ch == 3 else "rgba", 8, 1, stream, exp)
        b = C.RgbBuilder(8, 2, ch); b.begin_row(); b.gw([0] * ch, [[0] * 8 for _ in range(ch)]); b.end_row()
        b.begin_row(); b.gw([0] * ch, [[0] * 8 for _ in range(ch)]); b.end_row()
        stream, exp = b.finish(); check(o, n, "gw_zero_w%d_h2" % ch, "rgb" if ch == 3 else "rgba", 8, 2, stream, exp)
    # 2. every RGB width-tag triple (512), targeted RGBA combos
    for a in range(8):
        for b_ in range(8):
            for c in range(8):
                tags = [a, b_, c]
                rng = random.Random(a * 64 + b_ * 8 + c)
                res = []
                for t in tags:
                    mx = (1 << C.WTAB[t]) - 1
                    res.append([0 if mx == 0 else rng.choice([0, 1, mx, rng.randrange(mx + 1)]) for _ in range(8)])
                b = C.RgbBuilder(8, 1, 3); b.begin_row(); b.gw(tags, res); b.end_row()
                stream, exp = b.finish(); check(o, n, "gw_tags_%d_%d_%d" % (a, b_, c), "rgb", 8, 1, stream, exp)
    for t in range(8):
        tags = [t] * 4; rng = random.Random(900 + t)
        res = []
        for u in range(4):
            mx = (1 << C.WTAB[t]) - 1
            res.append([0 if mx == 0 else rng.choice([0, 1, mx, rng.randrange(mx + 1)]) for _ in range(8)])
        b = C.RgbBuilder(8, 1, 4); b.begin_row(); b.gw(tags, res); b.end_row()
        stream, exp = b.finish(); check(o, n, "gw_tags_rgba_%d" % t, "rgba", 8, 1, stream, exp)
    for k in range(64):
        rng = random.Random(5000 + k); tags = [rng.randrange(8) for _ in range(4)]
        res = []
        for t in tags:
            mx = (1 << C.WTAB[t]) - 1
            res.append([0 if mx == 0 else rng.randrange(mx + 1) for _ in range(8)])
        b = C.RgbBuilder(8, 1, 4); b.begin_row(); b.gw(tags, res); b.end_row()
        stream, exp = b.finish(); check(o, n, "gw_tags_rgba_rand_%d" % k, "rgba", 8, 1, stream, exp)
    # 3. RUN at row start from initial prev
    for ch in (3, 4):
        for cnt in (1, 2, 3, 7, 16, 256):
            w = 8 * cnt
            b = C.RgbBuilder(w, 1, ch); b.begin_row(); b.run(cnt); b.end_row()
            stream, exp = b.finish(); check(o, n, "run_initial_c%d_n%d" % (ch, cnt), "rgb" if ch == 3 else "rgba", w, 1, stream, exp)
    # 4. RUN after changed prev / MASK=0 doesn't alter state
    for ch in (3, 4):
        b = C.RgbBuilder(32, 1, ch); b.begin_row()
        if ch == 4:
            b.mask(1, [("rgba", 10, 20, 30, 40)])
        else:
            b.mask(1, [("rgb", 10, 20, 30)])
        b.run(1); b.mask(0, []); b.run(1); b.end_row()
        stream, exp = b.finish(); check(o, n, "mask0_run_state_c%d" % ch, "rgb" if ch == 3 else "rgba", 32, 1, stream, exp)
    # 5. QOI codeword update when v == prev: RGB initial prev=0; diff(0,0,0) fills color slot 0; INDEX 0 now legal
    b = C.RgbBuilder(24, 1, 3); b.begin_row()
    b.mask(1, [("diff", 0, 0, 0)])
    b.mask(1, [("index", b.st.hashv(0, 0, 0, 255))])
    b.mask(0x01, [("diff", 0, 0, 0)])
    b.end_row()
    stream, exp = b.finish(); check(o, n, "rgb_unconditional_note_diff0_index0", "rgb", 24, 1, stream, exp)
    # 6. RGBA INDEX0 from initial zero color table, then MASK=0/RUN uses new prev 00000000
    b = C.RgbBuilder(24, 1, 4); b.begin_row()
    b.mask(1, [("index", 0)])
    b.mask(0, [])
    b.run(1)
    b.end_row()
    stream, exp = b.finish(); check(o, n, "rgba_index0_initial_state", "rgba", 24, 1, stream, exp)
    # 7. forced GPIX classes after populating tables
    for k in range(16):
        rng = random.Random(700 + k)
        b = C.RgbBuilder(32, 1, 4); b.begin_row()
        cols = [(rng.randrange(256), rng.randrange(256), rng.randrange(256), rng.choice([0, 1, 127, 128, 255, rng.randrange(256)])) for _ in range(8)]
        # ensure distinct RGBA values
        cols = list(dict.fromkeys(cols))
        while len(cols) < 8: cols.append((rng.randrange(256), rng.randrange(256), rng.randrange(256), rng.randrange(256)))
        cols = cols[:8]
        b.mask(0xFF, [("rgba",) + c for c in cols])
        # index2 (valid nonzero if available)
        vals = [i for i in C.valid_index2(b.st) if i != 0]
        if not vals: continue
        b.mask(1, [("index2", rng.choice(vals))])
        b.mask(0x80, [("ref17", rng.randrange(64), rng.choice([0, 1, 64, 127, 128, 255]))])
        b.mask(0x01, [rng.choice([("index", rng.randrange(64)), ("diff", -1, 1, -2), ("luma", -32, 7, -8), ("rgb", 1, 2, 3)])])
        b.end_row()
        stream, exp = b.finish(); check(o, n, "rgba_gpix_classes_%d" % k, "rgba", 32, 1, stream, exp)
    for k in range(16):
        rng = random.Random(1700 + k)
        b = C.RgbBuilder(24, 1, 3); b.begin_row()
        cols = list(dict.fromkeys((rng.randrange(256), rng.randrange(256), rng.randrange(256)) for _ in range(8)))[:8]
        while len(cols) < 8: cols.append((rng.randrange(256), rng.randrange(256), rng.randrange(256)))
        b.mask(0xFF, [("rgb",) + c for c in cols])
        valid = [i for i in range(64) if b.st.color[i] != 0xFFFFFFFF]
        b.mask(1, [("index", rng.choice(valid))])
        b.mask(0x81, [("luma", 31, -8, 7), ("diff", 1, -2, 1)])
        b.end_row()
        stream, exp = b.finish(); check(o, n, "rgb_gpix_classes_%d" % k, "rgb", 24, 1, stream, exp)
    # 8. RGBA tail changed codes of every class
    for kind in ("index", "diff", "luma", "rgb", "rgba", "ref17", "index2"):
        rng = random.Random(2300 + len(kind))
        b = C.RgbBuilder(9, 1, 4); b.begin_row()
        b.mask(0xFF, [("rgba", 1 + i, 20 + i, 40 + i, 255 - i) for i in range(8)])
        # ensure at least one valid index2 exists (hash slots of populated colors)
        d = C.rand_gpix(rng, b.st, kind)
        if kind == "index2":
            vals = [i for i in C.valid_index2(b.st) if i != 0]
            if not vals: continue
            d = ("index2", rng.choice(vals))
        b.tail_rgba_changed(d)
        b.end_row()
        stream, exp = b.finish(); check(o, n, "rgba_tail_changed_%s" % kind, "rgba", 9, 1, stream, exp)
    # tails only widths 1..7 both formats with same/changed sequences
    for ch in (3, 4):
        for w in range(1, 8):
            for seed in range(3):
                st, exp = rgb_program(ch, w, 1, 3000 + ch * 100 + w * 3 + seed)
                check(o, n, "tailonly_c%d_w%d_s%d" % (ch, w, seed), "rgb" if ch == 3 else "rgba", w, 1, st, exp)
                st, exp = rgb_program(ch, w, 3, 3900 + ch * 100 + w * 3 + seed)
                check(o, n, "tailonly_c%d_w%d_h3_s%d" % (ch, w, seed), "rgb" if ch == 3 else "rgba", w, 3, st, exp)
    # 9. COPY_UP basic and mixed row programs
    for ch in (3, 4):
        for w, h in ((16, 2), (24, 3), (40, 3), (64, 4), (65, 3)):
            for seed in range(4):
                st, exp = rgb_program(ch, w, h, 4100 + ch * 1000 + w + seed)
                check(o, n, "copy_mix_c%d_%dx%d_s%d" % (ch, w, h, seed), "rgb" if ch == 3 else "rgba", w, h, st, exp)
    # 10. history boundary legal at row bytes == 49152
    b = C.RgbBuilder(16384, 2, 3)
    b.begin_row()
    for _ in range(8): b.run(256)
    b.end_row()
    b.begin_row()
    for _ in range(16384 // 8): b.copy()
    b.end_row()
    st, exp = b.finish(); check(o, n, "hist_boundary_rgb_w16384_h2", "rgb", 16384, 2, st, exp)
    b = C.RgbBuilder(12288, 2, 4)
    b.begin_row()
    for _ in range(6): b.run(256)
    b.end_row()
    b.begin_row()
    for _ in range(12288 // 8): b.copy()
    b.end_row()
    st, exp = b.finish(); check(o, n, "hist_boundary_rgba_w12288_h2", "rgba", 12288, 2, st, exp)
    # 11. max width one-row run output
    b = C.RgbBuilder(65536, 1, 3); b.begin_row()
    for _ in range(65536 // (8 * 256)): b.run(256)
    b.end_row(); st, exp = b.finish(); check(o, n, "maxw_rgb65536_h1_run", "rgb", 65536, 1, st, exp)
    b = C.RgbBuilder(65536, 1, 4); b.begin_row()
    for _ in range(65536 // (8 * 256)): b.run(256)
    b.end_row(); st, exp = b.finish(); check(o, n, "maxw_rgba65536_h1_run", "rgba", 65536, 1, st, exp)
    # 12. random programs across widths/heights
    widths = [1,2,3,4,5,6,7,8,9,10,11,12,15,16,17,18,23,24,25,31,32,33,39,40,41,47,48,49,63,64,65,127,128,129,255,256,257,511,512]
    heights = [1,2,3,5]
    for ch in (3, 4):
        for wi, w in enumerate(widths):
            for hi, h in enumerate(heights):
                st, exp = rgb_program(ch, w, h, 10000 + ch * 100000 + w * 7 + h)
                check(o, n, "rgbprog_c%d_%dx%d" % (ch, w, h), "rgb" if ch == 3 else "rgba", w, h, st, exp)
        for w, h in ((1023, 2), (1024, 2), (1025, 2), (2047, 2), (2048, 2), (2049, 2), (2056, 2), (2048, 3), (4096, 1)):
            st, exp = rgb_program(ch, w, h, 50000 + ch * 1000 + w + h)
            check(o, n, "rgbprog_c%d_%dx%d" % (ch, w, h), "rgb" if ch == 3 else "rgba", w, h, st, exp)

def yuv_targeted(o, n):
    # I420: each GH tag 0..14 as LEFT block and UP block
    for tag in range(15):
        rng = random.Random(100 + tag)
        b = C.YuvBuilder("i420", 16, 1)
        bw = b.bw
        bw.put(tag, 4); us = b.random_us(rng, tag, 16)
        prev = 0; yrow = []
        for u in us:
            b.encode_u(tag, u); prev = (prev + C.unzz2(u)) & 255; yrow.append(prev)
        emit_zero_gh_row(b, 8); emit_zero_gh_row(b, 8)
        exp = bytes(yrow) + bytes(8) + bytes(8)
        st, ex = finish_yuv(b, exp)
        check(o, n, "i420_left_tag%d" % tag, "i420", 16, 1, st, ex)
    for tag in range(15):
        rng = random.Random(200 + tag)
        b = C.YuvBuilder("i420", 16, 2); bw = b.bw
        bw.put(0, 4)  # row0 left tag0 zeros
        bw.put(0, 1)  # row1 COPY_ROW bit = 0
        bw.put(15, 4); bw.put(1, 1); bw.put(tag, 4)
        us = b.random_us(rng, tag, 16); row1 = []
        for u in us:
            b.encode_u(tag, u); row1.append(C.unzz2(u) & 255)
        # chroma planes height1
        emit_zero_gh_row(b, 8); emit_zero_gh_row(b, 8)
        exp = bytes(16) + bytes(row1) + bytes(8) + bytes(8)
        st, ex = finish_yuv(b, exp)
        check(o, n, "i420_up_tag%d" % tag, "i420", 16, 2, st, ex)
    # I420 zero-run counts incl 256-block count, and zero-run+tail
    for cnt in (1, 2, 3, 4, 7, 8, 15, 16, 31, 32, 63, 64, 127, 128, 129, 255, 256):
        w = 16 * cnt
        b = C.YuvBuilder("i420", w, 1); bw = b.bw
        if cnt == 256:
            # one zero-run token count 256 covers all 256 blocks
            bw.put(15, 4); bw.put(0, 1); bw.put(255, 8)
        else:
            bw.put(15, 4); bw.put(0, 1); bw.put(cnt - 1, 8)
        emit_zero_gh_row(b, w // 2); emit_zero_gh_row(b, w // 2)
        exp = bytes(w + 2 * (w // 2))
        st, ex = finish_yuv(b, exp)
        check(o, n, "i420_zrun_cnt%d" % cnt, "i420", w, 1, st, ex)
    for cnt in (1, 2, 3, 7, 16, 31):
        w = 16 * cnt + 5
        b = C.YuvBuilder("i420", w, 1); bw = b.bw
        bw.put(15, 4); bw.put(0, 1); bw.put(cnt - 1, 8)
        bw.put(7, 4)
        for _ in range(5): bw.put(0, 8)
        cw = (w + 1) // 2
        emit_zero_gh_row(b, cw); emit_zero_gh_row(b, cw)
        exp = bytes(w + 2 * cw)
        st, ex = finish_yuv(b, exp)
        check(o, n, "i420_zrun_tail_w%d" % w, "i420", w, 1, st, ex)
    # I420 COPY_ROW targeted height3 width9 (odd width, tail)
    b = C.YuvBuilder("i420", 9, 3); bw = b.bw
    for y in range(3):
        if y == 1:
            bw.put(1, 1)  # copy row0
        else:
            bw.put(0, 1) if y > 0 else None
            bw.put(7, 4)
            for x in range(9): bw.put((x * 17 + y * 9) & 255, 8)
    for _ in range(2):  # U/V: height 2 -> row0 tag0 zeros, row1 COPY_ROW=1
        bw.put(0, 4); bw.put(1, 1)
    # expected Y rows from left-GH deltas: row0 us=(x*17), row1=row0, row2 us=(x*17+18)
    def gh7_row(us):
        prev = 0; out = []
        for u in us:
            prev = (prev + C.unzz2(u)) & 255; out.append(prev)
        return bytes(out)
    r0 = gh7_row([(x * 17) & 255 for x in range(9)])
    r2 = gh7_row([(x * 17 + 18) & 255 for x in range(9)])
    exp = r0 + r0 + r2 + bytes(20)
    st, ex = finish_yuv(b, exp)
    check(o, n, "i420_copyrow_w9_h3", "i420", 9, 3, st, ex)
    # YUVA: constant run max gamma k=16 at width1,height65536 for all planes
    b = C.YuvBuilder("yuva", 1, 65536)
    vals = [7, 33, 99, 211]
    raw = bytearray()
    for (pw, ph), v in zip(b.planes, vals):
        b.bw.put(1, 1); b.bw.put(1, 1); b.bw.put(v, 8); b.bw.gamma(ph)
        raw += bytes([v]) * (pw * ph)
    st, ex = finish_yuv(b, raw)
    check(o, n, "yuva_construn_gamma65536_w1_h65536", "yuva", 1, 65536, st, ex)
    # YUVA: repeat run max 65535 / 32767 after coded row0
    b = C.YuvBuilder("yuva", 2, 65536); bw = b.bw; raw = bytearray()
    for pi, (pw, ph) in enumerate(b.planes):
        bw.put(0, 1)  # coded row0
        bw.put(7, 4)  # left tag7 width8
        if pw == 2:
            bw.put(5, 8); bw.put(4, 8)  # -3 -> 253; +2 -> 255
            row0 = bytes([253, 255])
        else:
            bw.put(3, 8)  # -2 -> 254
            row0 = bytes([254])
        bw.put(1, 1); bw.put(0, 1); bw.gamma(ph - 1)  # repeat remaining rows
        raw += row0 * ph
    st, ex = finish_yuv(b, raw)
    check(o, n, "yuva_repeatrun_gamma65535_w2_h65536", "yuva", 2, 65536, st, ex)
    # YUVA gap8 pred=LEFT manual at row0, width16 height1
    b = C.YuvBuilder("yuva", 16, 1); bw = b.bw
    bw.put(0, 1)  # Y coded
    bw.put(15, 4); bw.put(1, 1); bw.put(15, 4); bw.put(0, 1)
    # segments: (z=0,u=6) -> 3; (z=1,u=1) -> 3,2; (z=13,end) -> remaining 13 x2
    bw.gamma(1); bw.put(6, 8)
    bw.gamma(2); bw.put(1, 8)
    bw.gamma(14)
    yrow = bytes([3, 3, 2] + [2] * 13)
    # U/V width8 height1 coded rows tag0 zeros; A width16 height1 coded zero-run count1
    bw.put(0, 1); bw.put(0, 4)
    bw.put(0, 1); bw.put(0, 4)
    bw.put(0, 1); bw.put(15, 4); bw.put(0, 1); bw.put(0, 8)
    exp = yrow + bytes(8) + bytes(8) + bytes(16)
    st, ex = finish_yuv(b, exp)
    check(o, n, "yuva_gap8_left_pred0_w16_h1", "yuva", 16, 1, st, ex)
    # YUVA gap8 pred=UP manual at row1 after all-zero row0, width16 height2
    b = C.YuvBuilder("yuva", 16, 2); bw = b.bw
    bw.put(0, 1); bw.put(0, 4)             # Y row0 zeros (tag0, n=16)
    bw.put(0, 1); bw.put(15, 4); bw.put(1, 1); bw.put(15, 4); bw.put(1, 1); bw.gamma(17)  # row1 gap pred_up zeros
    for _ in range(2):  # U,V cw8 chh1
        bw.put(0, 1); bw.put(0, 4)
    bw.put(0, 1); bw.put(0, 4)             # A row0 zeros
    bw.put(0, 1); bw.put(15, 4); bw.put(1, 1); bw.put(15, 4); bw.put(1, 1); bw.gamma(17)
    exp = bytes(V.raw_len("yuva", 16, 2))
    st, ex = finish_yuv(b, exp)
    check(o, n, "yuva_gap8_up_pred1_w16_h2", "yuva", 16, 2, st, ex)
    # YUVA row envelope explicit: const run at y0, coded, repeat, const switch
    b = C.YuvBuilder("yuva", 3, 9); bw = b.bw; raw = bytearray()
    # Y plane h=9: const 2 rows v=10; coded row (tag7 us small); repeat 2; const 3 v=20; coded 1
    # Instead use builder row_syntax for coded rows for clarity
    rng = random.Random(42)
    for pi, (pw, ph) in enumerate(b.planes):
        y = 0; rows = []
        while y < ph:
            up = rows[y - 1] if y > 0 else None
            if pi == 0 and y == 0 and ph >= 8:
                bw.put(1, 1); bw.put(1, 1); bw.put(10, 8); bw.gamma(2); rows += [[10] * pw] * 2; y += 2; continue
            if pi == 0 and y == 4:
                bw.put(1, 1); bw.put(0, 1); bw.gamma(2); rows += [rows[3][:]] * 2; y += 2; continue
            if pi == 0 and y == 6:
                bw.put(1, 1); bw.put(1, 1); bw.put(20, 8); bw.gamma(3); rows += [[20] * pw] * 3; y += 3; continue
            bw.put(0, 1)
            cur = b.row_syntax(pw, up, rng, gap8=True)
            rows.append(cur); y += 1
        for row in rows: raw += bytes(row)
    st, ex = finish_yuv(b, raw)
    check(o, n, "yuva_rowrun_mix_w3_h9", "yuva", 3, 9, st, ex)
    # random YUVA / I420 token programs
    widths = [1,2,3,4,5,6,7,8,9,10,15,16,17,18,23,24,25,31,32,33,39,40,41,47,48,49,63,64,65,127,128,129,255,256,257]
    heights = [1,2,3,4,5,7,8,9,17]
    for fmt in ("i420", "yuva"):
        for w in widths:
            for h in heights:
                for seed in range(2):
                    rng = random.Random((0 if fmt == "i420" else 500000) + w * 31 + h * 7 + seed)
                    b = C.YuvBuilder(fmt, w, h)
                    st, ex = b.stream_tokens(rng)
                    check(o, n, "%sprog_%dx%d_s%d" % (fmt, w, h, seed), fmt, w, h, st, ex)
        for w, h in ((512, 16), (1023, 5), (1024, 9), (1025, 3), (2048, 2), (2049, 3)):
            rng = random.Random(77000 + w + h)
            b = C.YuvBuilder(fmt, w, h)
            st, ex = b.stream_tokens(rng)
            check(o, n, "%sprog_%dx%d" % (fmt, w, h), fmt, w, h, st, ex)

def main():
    t0 = time.time()
    newexe = os.environ.get("QN_VERIFY_NEW", "cli798_new")
    tag = os.environ.get("QN_VERIFY_TAG", "")
    o = V.Client(os.path.join(V.BUILD, "cli798_old"))
    n = V.Client(os.path.join(V.BUILD, newexe))
    rgb_targeted(o, n)
    print("RGB targeted/crafted:", COUNT, "fails", len(FAILS), "t", round(time.time() - t0, 1), flush=True)
    yuv_targeted(o, n)
    print("YUV targeted/crafted:", COUNT, "fails", len(FAILS), "t", round(time.time() - t0, 1), flush=True)
    st = {"crafted_cases": COUNT, "by_format": BY_FMT, "failures": len(FAILS), "failure_detail": FAILS[:30],
          "elapsed_s": round(time.time() - t0, 2)}
    with open(os.path.join(V.RESULTS, "crafted_diff%s.json" % tag), "w", encoding="utf-8") as f:
        json.dump(st, f, indent=2, ensure_ascii=False)
    print(json.dumps(st, indent=2))
    return 0 if not FAILS else 1

if __name__ == "__main__":
    sys.exit(main())
