#!/usr/bin/env python3
"""QNC3 spec16 independent-decoder cross-check against c99ref16 (reference C encoder/decoder).

Writes crosscheck_results.json next to the spec. Build the C harness first:
  gcc -std=c99 -O2 -Iresearch/qoi-next/c99ref16 bin/qoi-next-research/build-spec16/qnc3_harness.c -o bin/qoi-next-research/build-spec16/qnc3_harness
Run with system python3 from the worktree root (WSL paths are fine):
  python3 -B research/qoi-next/qnc3-spec16/crosscheck_ref.py
"""
import json, os, random, subprocess, sys, hashlib
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
BUILD = ROOT / 'bin/qoi-next-research/build-spec16'
HARNESS = BUILD / 'qnc3_harness'
WORK = BUILD / 'crosscheck'
sys.path.insert(0, str(HERE))
import qnc3_decode as qd

ENUM = {0x00: 0, 0x24: 1, 0x01: 2, 0x15: 3}
FLAG = {0: 0x00, 1: 0x24, 2: 0x01, 3: 0x15}
NAME = {0x00: 'RGB24', 0x24: 'RGBA32', 0x01: 'I420', 0x15: 'YUVA420P'}
CCODE = {0: 'OK', 1: 'ARG', 2: 'MAGIC', 3: 'LEGACY', 4: 'FLAGS', 5: 'UNSUPPORTED', 6: 'GRAMMAR', 7: 'LIMIT',
         8: 'DIMENSIONS', 9: 'TRUNCATED', 10: 'TRAILING', 11: 'PADDING', 12: 'CRC', 13: 'BITS', 14: 'PREFIX', 15: 'RUN', 16: 'CAPACITY'}
PY2C = {'ARG': 1, 'MAGIC': 2, 'FLAGS': 4, 'GRAMMAR': 6, 'LIMIT': 7, 'DIMENSIONS': 8, 'TRUNCATED': 9, 'TRAILING': 10}


def merge_stats(dst, src):
    for k, v in src.items():
        if isinstance(v, dict):
            merge_stats(dst.setdefault(k, {}), v)
        else:
            dst[k] = dst.get(k, 0) + v


def increment(stats, section, key):
    d = stats.setdefault(section, {})
    d[key] = d.get(key, 0) + 1


def run_harness(args):
    p = subprocess.run([str(HARNESS)] + [str(a) for a in args], capture_output=True, text=True)
    return p


def encode_ref(flag, W, H, raw):
    rp = WORK / 'cur.raw'
    sp = WORK / 'cur.qnc'
    rp.write_bytes(raw)
    p = run_harness(['encode', ENUM[flag], W, H, rp, sp])
    out = p.stdout.strip()
    if not out.startswith('OK '):
        return None, out or p.stderr.strip()
    return sp.read_bytes(), out


def decode_ref(stream):
    sp = WORK / 'cur.qnc'
    op = WORK / 'cur.out'
    sp.write_bytes(stream)
    if op.exists(): op.unlink()
    p = run_harness(['decode', sp, op])
    out = p.stdout.strip()
    if out.startswith('OK '):
        return 0, op.read_bytes()
    if out.startswith('ERR '):
        return int(out.split()[1]), None
    return -1, None


def decode_py(stream, stats=None):
    return qd.decode(stream, stats)


def raw_size(flag, W, H):
    cw, ch = (W + 1) // 2, (H + 1) // 2
    if flag == 0x00: return W * H * 3
    if flag == 0x24: return W * H * 4
    if flag == 0x01: return W * H + 2 * cw * ch
    return 2 * W * H + 2 * cw * ch


def gen_rgb(W, H, pat, rng):
    nch = 3 if pat.startswith('rgb') else 0
    # handled by caller (separate functions below)
    raise NotImplementedError


def px_at(arr, W, x, y, nch):
    o = (y * W + x) * nch
    return arr[o:o + nch]


def set_px(arr, W, x, y, nch, px):
    o = (y * W + x) * nch
    arr[o:o + nch] = bytes(px[:nch])


def gen_packed(flag, W, H, pat, rng):
    nch = 3 if flag == 0x00 else 4
    buf = bytearray(W * H * nch)
    if pat == 'rand':
        for i in range(len(buf)): buf[i] = rng.randrange(256)
        return bytes(buf)
    if pat == 'small':
        for i in range(len(buf)): buf[i] = rng.randrange(8)
        return bytes(buf)
    if pat == 'flat':
        px = (200, 100, 50, 255) if nch == 4 else (200, 100, 50)
        for y in range(H):
            for x in range(W): set_px(buf, W, x, y, nch, px)
        return bytes(buf)
    if pat == 'black':
        px = (0, 0, 0, 255) if nch == 4 else (0, 0, 0)
        for y in range(H):
            for x in range(W): set_px(buf, W, x, y, nch, px)
        return bytes(buf)
    if pat == 'rowconst':
        for y in range(H):
            px = (y * 37 & 255, y * 11 & 255, y * 5 & 255, 255 if y % 3 else 128)[:nch]
            for x in range(W): set_px(buf, W, x, y, nch, px)
        return bytes(buf)
    if pat == 'upsame':
        row = bytearray(W * nch)
        for x in range(W):
            px = ((x * 13) & 255, 80, 200, (x * 7) & 255) if nch == 4 else ((x * 13) & 255, 80, 200)
            row[x * nch:(x + 1) * nch] = bytes(px)
        for y in range(H): buf[y * W * nch:(y + 1) * W * nch] = row
        return bytes(buf)
    if pat == 'ramp':
        for y in range(H):
            for x in range(W):
                px = ((x * 3 + y * 5) & 255, (x * 7 + y * 2) & 255, (x + y * 11) & 255, (x * 5 + y * 3) & 255)
                set_px(buf, W, x, y, nch, px)
        return bytes(buf)
    if pat == 'sparse':
        for y in range(H):
            for x in range(W):
                if (x * 3 + y * 5) % 11 == 0:
                    set_px(buf, W, x, y, nch, (rng.randrange(256), rng.randrange(256), rng.randrange(256), rng.randrange(256)))
        return bytes(buf)
    if pat == 'alpha0':
        for y in range(H):
            for x in range(W):
                set_px(buf, W, x, y, nch, (rng.randrange(256), rng.randrange(256), rng.randrange(256), 0))
        return bytes(buf)
    if pat == 'palette':
        pal = [(10, 20, 30, 255), (10, 20, 31, 255), (40, 50, 60, 128), (40, 50, 61, 128), (200, 0, 0, 0), (0, 0, 0, 255)]
        for y in range(H):
            for x in range(W):
                px = pal[(x // 2 + y * 3) % len(pal)]
                set_px(buf, W, x, y, nch, px[:nch])
        return bytes(buf)
    if pat == 'vertical':
        for x in range(W): set_px(buf, W, x, 0, nch, (rng.randrange(256), rng.randrange(256), rng.randrange(256), rng.randrange(256)))
        for y in range(1, H):
            for x in range(W):
                px = list(px_at(buf, W, x, y - 1, nch))
                px[0] = (px[0] + (1 if x % 5 == 0 else 0)) & 255
                if nch == 4 and x % 7 == 0: px[3] = (px[3] + 1) & 255
                set_px(buf, W, x, y, nch, tuple(px))
        return bytes(buf)
    if pat == 'aconst':
        for y in range(H):
            for x in range(W):
                set_px(buf, W, x, y, nch, ((x * 3 + y * 5) & 255, (x * 7 + y * 2) & 255, (x + y * 11) & 255, 77))
        return bytes(buf)
    if pat == 'arand':
        for y in range(H):
            for x in range(W):
                set_px(buf, W, x, y, nch, ((x * 3 + y * 5) & 255, (x * 7 + y * 2) & 255, (x + y * 11) & 255, rng.randrange(256)))
        return bytes(buf)
    raise ValueError(pat)


def gen_planar(flag, W, H, pat, rng):
    yuva = flag == 0x15
    cw, ch = (W + 1) // 2, (H + 1) // 2
    Y = bytearray(W * H); U = bytearray(cw * ch); V = bytearray(cw * ch); A = bytearray(W * H) if yuva else None
    if pat == 'rand':
        for i in range(len(Y)): Y[i] = rng.randrange(256)
        for i in range(len(U)): U[i] = rng.randrange(256); V[i] = rng.randrange(256)
        if A is not None:
            for i in range(len(A)): A[i] = rng.randrange(256)
    elif pat == 'small':
        for i in range(len(Y)): Y[i] = rng.randrange(8)
        for i in range(len(U)): U[i] = rng.randrange(8); V[i] = rng.randrange(8)
        if A is not None:
            for i in range(len(A)): A[i] = rng.randrange(8)
    elif pat == 'flat':
        for i in range(len(Y)): Y[i] = 100
        for i in range(len(U)): U[i] = 50; V[i] = 150
        if A is not None:
            for i in range(len(A)): A[i] = 200
    elif pat == 'black':
        pass
    elif pat == 'rowconst':
        for y in range(H):
            for x in range(W): Y[y * W + x] = (y * 29) & 255
        for gy in range(ch):
            for x in range(cw): U[gy * cw + x] = (gy * 13) & 255; V[gy * cw + x] = (gy * 17) & 255
        if A is not None:
            for y in range(H):
                for x in range(W): A[y * W + x] = (y * 7) & 255
    elif pat == 'uprows':
        rowY = bytes(rng.randrange(256) for _ in range(W)); rowU = bytes(rng.randrange(256) for _ in range(cw)); rowV = bytes(rng.randrange(256) for _ in range(cw))
        for y in range(H): Y[y * W:(y + 1) * W] = rowY
        for gy in range(ch): U[gy * cw:(gy + 1) * cw] = rowU; V[gy * cw:(gy + 1) * cw] = rowV
        if A is not None:
            rowA = bytes(rng.randrange(256) for _ in range(W))
            for y in range(H): A[y * W:(y + 1) * W] = rowA
    elif pat == 'ramp':
        for y in range(H):
            for x in range(W): Y[y * W + x] = (x * 3 + y * 5) & 255
        for gy in range(ch):
            for x in range(cw): U[gy * cw + x] = (x * 7 + gy * 2) & 255; V[gy * cw + x] = (x + gy * 11) & 255
        if A is not None:
            for y in range(H):
                for x in range(W): A[y * W + x] = (x * 5 + y * 3) & 255
    elif pat == 'sparse':
        for y in range(H):
            for x in range(W):
                if (x * 3 + y * 5) % 13 == 0: Y[y * W + x] = rng.randrange(256)
        for i in range(len(U)):
            if i % 17 == 0: U[i] = rng.randrange(256); V[i] = rng.randrange(256)
        if A is not None:
            for i in range(len(A)):
                if i % 19 == 0: A[i] = rng.randrange(256)
    elif pat == 'aconst':
        for i in range(len(Y)): Y[i] = rng.randrange(256)
        for i in range(len(U)): U[i] = rng.randrange(256); V[i] = rng.randrange(256)
        if A is not None:
            for i in range(len(A)): A[i] = 77
    elif pat == 'arand':
        for i in range(len(Y)): Y[i] = rng.randrange(64)
        for i in range(len(U)): U[i] = rng.randrange(64); V[i] = rng.randrange(64)
        if A is not None:
            for i in range(len(A)): A[i] = rng.randrange(256)
    elif pat == 'alpha0':
        for i in range(len(Y)): Y[i] = rng.randrange(256)
        for i in range(len(U)): U[i] = rng.randrange(256); V[i] = rng.randrange(256)
        # A stays zero: hidden YUV under A=0
    elif pat == 'aup_rows':
        for i in range(len(Y)): Y[i] = rng.randrange(64)
        for i in range(len(U)): U[i] = rng.randrange(64); V[i] = rng.randrange(64)
        if A is not None:
            rowA = bytes(rng.randrange(1, 64) for _ in range(W))
            for y in range(H): A[y * W:(y + 1) * W] = rowA
    elif pat == 'yup_rows':
        # Y and chroma rows copy the previous macro-row's row1; A random (blocks YUVA UP run, gives short yup+achg)
        for y in range(H):
            for x in range(W): Y[y * W + x] = (x * 7 + (0 if y == 0 else 1) * (y // 2) * 13) & 255
        if H >= 2:
            for y in range(2, H):
                Y[y * W:(y + 1) * W] = Y[(y - 1) * W:y * W] if y % 2 == 0 else Y[(y - 2) * W:(y - 1) * W]
        for gy in range(ch):
            for x in range(cw): U[gy * cw + x] = (x * 5 + gy * 7) & 255; V[gy * cw + x] = (x * 9 + gy * 3) & 255
        if ch >= 2:
            for gy in range(1, ch):
                U[gy * cw:(gy + 1) * cw] = U[(gy - 1) * cw:gy * cw]; V[gy * cw:(gy + 1) * cw] = V[(gy - 1) * cw:gy * cw]
        if A is not None:
            for i in range(len(A)): A[i] = rng.randrange(256)
    else:
        raise ValueError(pat)
    out = bytes(Y + U + V + (A if A is not None else b''))
    return out


def make_raw(flag, W, H, pat, rng):
    if flag in (0x00, 0x24): return gen_packed(flag, W, H, pat, rng)
    return gen_planar(flag, W, H, pat, rng)


def stat_path(st, path):
    d = st
    for k in path:
        if not isinstance(d, dict) or str(k) not in d:
            return 0
        d = d[str(k)]
    return d if isinstance(d, (int, float)) else 0


def main():
    WORK.mkdir(parents=True, exist_ok=True)
    if not HARNESS.exists():
        raise SystemExit('missing harness: ' + str(HARNESS))
    rng = random.Random(20261230)
    stats = {}
    counts = {NAME[f]: 0 for f in (0x00, 0x24, 0x01, 0x15)}
    errors = []
    targeted = []
    handcraft_valid = []
    handcraft_invalid = []
    cases = 0
    encoded_cases = 0
    handcraft_cases = 0

    def add_encoded(name, flag, W, H, raw, expect=None):
        nonlocal cases, encoded_cases
        cases += 1; encoded_cases += 1
        stream, msg = encode_ref(flag, W, H, raw)
        if stream is None:
            errors.append({'case': name, 'stage': 'encode', 'msg': msg}); return None
        st = {}
        try:
            out = decode_py(stream, st)
        except Exception as ex:
            errors.append({'case': name, 'stage': 'python_decode', 'msg': repr(ex), 'stream_sha': hashlib.sha256(stream).hexdigest()[:16]}); return None
        if out != raw:
            errors.append({'case': name, 'stage': 'mismatch', 'raw_len': len(raw), 'out_len': len(out), 'stream_sha': hashlib.sha256(stream).hexdigest()[:16]})
        counts[NAME[flag]] += 1
        merge_stats(stats, st)
        if expect:
            for path in expect:
                if stat_path(st, path) <= 0:
                    errors.append({'case': name, 'stage': 'coverage_expect', 'path': [str(x) for x in path], 'stats': st})
        return st

    def add_hand(name, stream, expect_ok, expect_stats=None):
        nonlocal cases, handcraft_cases
        cases += 1; handcraft_cases += 1
        cc, craw = decode_ref(stream)
        st = {}
        try:
            pyraw = decode_py(stream, st)
            pyok = True; pyerr = None
        except qd.DecodeError as ex:
            pyok = False; pyerr = ex.code; pyraw = None
        if expect_ok:
            ok = cc == 0 and pyok and craw == pyraw
            if not ok:
                errors.append({'case': name, 'stage': 'handcraft_valid', 'c_code': CCODE.get(cc, cc), 'pyerr': pyerr, 'raw_equal': (craw == pyraw)})
            else:
                handcraft_valid.append(name); merge_stats(stats, st)
                if expect_stats:
                    for path in expect_stats:
                        if stat_path(st, path) <= 0:
                            errors.append({'case': name, 'stage': 'handcraft_coverage', 'path': [str(x) for x in path], 'stats': st})
        else:
            ok = (cc != 0) and (not pyok) and (PY2C.get(pyerr, -99) == cc)
            if not ok:
                errors.append({'case': name, 'stage': 'handcraft_invalid', 'c_code': CCODE.get(cc, cc), 'pyerr': pyerr})
            else:
                handcraft_invalid.append(name)
        return st

    # ---------- 1. broad corpus: four profiles x sizes x patterns ----------
    sizes = [(1, 1), (2, 2), (3, 3), (7, 5), (15, 2), (16, 1), (17, 1), (17, 5), (31, 3), (32, 2),
             (33, 4), (47, 3), (48, 2), (49, 5), (63, 2), (64, 3), (65, 7), (33, 17)]
    patterns = {
        0x00: ['rand', 'small', 'flat', 'rowconst', 'upsame', 'ramp', 'sparse', 'palette', 'vertical', 'black'],
        0x24: ['rand', 'small', 'flat', 'rowconst', 'upsame', 'ramp', 'sparse', 'alpha0', 'palette', 'vertical', 'aconst', 'arand'],
        0x01: ['rand', 'small', 'flat', 'rowconst', 'uprows', 'ramp', 'sparse', 'black'],
        0x15: ['rand', 'small', 'flat', 'uprows', 'ramp', 'aconst', 'arand', 'alpha0', 'aup_rows', 'yup_rows', 'black'],
    }
    for flag in (0x00, 0x24, 0x01, 0x15):
        for W, H in sizes:
            for pat in patterns[flag]:
                raw = make_raw(flag, W, H, pat, rng)
                add_encoded('broad/%s/%dx%d/%s' % (NAME[flag], W, H, pat), flag, W, H, raw)

    # ---------- 2. targeted encoder cases for tags/kinds/branches ----------
    def cum(d):
        p = 0; out = []
        for x in d:
            p = (p + x) & 255; out.append(p)
        return out

    TAG_D = {
        1: [-1, 0] * 8,
        2: [1, -2] * 8,
        3: [2, 3, -3, -4] * 4,
        4: [4, 5, -5, -6] * 4,
        5: [8, 9, -9, -10] * 4,
        6: [16, 17] * 8,
        7: [32, 33] * 8,
        8: [64, 65] * 8,
        9: [0, 1] + [0] * 14,
        10: [2, -3] + [0] * 14,
        11: [50, 10, -70] + [0] * 13,
        12: [50, -70] + [0] * 14,
        13: [-1] * 15 + [100],
        14: [5] * 7 + [8] + [0] * 8,
        15: [-1] * 10 + [-4] * 3 + [4] + [0] * 2,
    }
    # 2a. YUV: force tags 1..15 in the first 16-sample Y block (width=32, height=1, I420)
    for tag in range(1, 16):
        d = TAG_D[tag]; assert len(d) == 16
        s = cum(d); last = s[-1]
        Y = bytes(s) + bytes([last]) * 16
        U = bytes(16); V = bytes(16)
        raw = Y + U + V
        st = add_encoded('tag/I420/Y/%d' % tag, 0x01, 32, 1, raw, expect=[('tags', 'I420', str(tag))])
        targeted.append({'case': 'I420 Y tag %d' % tag, 'stats': ({k: st[k] for k in ('tags',) if k in st} if st else {})})
    # 2a2. YUVA: same Y tags with A=0 (A left fill, kind0)
    for tag in range(1, 16):
        d = TAG_D[tag]; s = cum(d); last = s[-1]
        Y = bytes(s) + bytes([last]) * 16
        raw = Y + bytes(16) + bytes(16) + bytes(32)
        add_encoded('tag/YUVA/Y/%d' % tag, 0x15, 32, 1, raw, expect=[('tags', 'YUVA420P', str(tag))])
    # 2b. RGB24/RGBA32 force colour tags 1..13 via G channel (R=B=G keeps R'=B'=0; alpha=255 so normal header)
    for flag in (0x00, 0x24):
        for tag in range(1, 14):
            d = [1] * 16 if tag == 13 else TAG_D[tag]; s = cum(d)
            nch = 3 if flag == 0x00 else 4
            buf = bytearray(16 * nch)
            sR = cum([1, -2] * 8) if tag == 9 else [0] * 16
            for i, g in enumerate(s):
                r = (g + sR[i]) & 255
                px = (r, g, g) if nch == 3 else (r, g, g, 255)
                buf[i * nch:(i + 1) * nch] = bytes(px)
            raw = bytes(buf)
            add_encoded('tag/%s/G/%d' % (NAME[flag], tag), flag, 16, 1, raw,
                        expect=[('tags', NAME[flag], str(tag))])
    # 2c. RGBA32 force alpha block tags 1..13 (RGB=0, alpha = 255 + cum(d))
    for tag in range(1, 14):
        d = [1] * 16 if tag == 13 else TAG_D[tag]; s = cum(d)
        buf = bytearray(16 * 4)
        sR = cum([1, -2] * 8) if tag == 9 else [0] * 16
        for i, dv in enumerate(s):
            a = (255 + dv) & 255
            buf[i * 4:(i + 1) * 4] = bytes((sR[i], 0, 0, a))
        raw = bytes(buf)
        add_encoded('tag/RGBA/A/%d' % tag, 0x24, 16, 1, raw,
                    expect=[('tags', 'RGBA32', str(tag)), ('rgb_sub', '0')])
    # 2d. YUV runs: long LEFT (ext byte), long UP (ext byte), RGB long LEFT/UP runs
    add_encoded('run/I420/left-long', 0x01, 64, 40, bytes(64 * 40 + 2 * 32 * 20),
                expect=[('run_dir', 'YUV_LEFT'), ('run_ext', 'YUV')])
    # UP run I420/YUVA: all rows after row0 copy row0 (Y/U/V), A copies row0 too
    W, H = 64, 40; cw, ch = W // 2, H // 2
    Y0 = bytes((x * 7 + 3) & 255 for x in range(W))
    U0 = bytes((x * 5 + 9) & 255 for x in range(cw)); V0 = bytes((x * 3 + 11) & 255 for x in range(cw))
    raw = Y0 * H + U0 * ch + V0 * ch
    add_encoded('run/I420/up-long', 0x01, W, H, raw, expect=[('run_dir', 'YUV_UP'), ('run_ext', 'YUV')])
    A0 = bytes((x * 11 + 5) & 255 for x in range(W))
    raw = Y0 * H + U0 * ch + V0 * ch + A0 * H
    add_encoded('run/YUVA/up-long', 0x15, W, H, raw, expect=[('run_dir', 'YUV_UP'), ('run_ext', 'YUV')])
    W, H = 16, 100
    raw = bytes((0, 0, 0)) * (W * H)
    add_encoded('run/RGB24/left-long', 0x00, W, H, raw, expect=[('run_dir', 'RGB_LEFT'), ('run_ext', 'RGB')])
    raw = bytes((0, 0, 0, 255)) * (W * H)
    add_encoded('run/RGBA32/left-long', 0x24, W, H, raw, expect=[('run_dir', 'RGB_LEFT'), ('run_ext', 'RGB')])
    # RGB/RGBA UP long: row0 constant non-prev, rows 1.. copy row0
    W, H = 16, 100
    row = b''.join(bytes(((x * 11) & 255, (x * 7) & 255, 50)) for x in range(W))
    add_encoded('run/RGB24/up-long', 0x00, W, H, row * H, expect=[('run_dir', 'RGB_UP'), ('run_ext', 'RGB')])
    row = b''.join(bytes(((x * 11) & 255, (x * 7) & 255, 50, 128 + (x & 3))) for x in range(W))
    add_encoded('run/RGBA32/up-long', 0x24, W, H, row * H, expect=[('run_dir', 'RGB_UP'), ('run_ext', 'RGB')])
    # 2e. YUV short groups: yconst (I420 and YUVA with/without achg), leftzero+achg, yup+achg
    Y = bytes([5]) * 64; U = bytes([3]) * 16; V = bytes([7]) * 16
    add_encoded('kind2/I420/yconst', 0x01, 32, 2, Y + U + V, expect=[('short_flags', 'yconst')])
    A = bytes(64)
    add_encoded('kind2/YUVA/yconst-achg0', 0x15, 32, 2, Y + U + V + A, expect=[('short_flags', 'yconst')])
    Ar = bytes((i * 7 + 1) & 255 for i in range(64))
    add_encoded('kind2/YUVA/yconst-achg1', 0x15, 32, 2, Y + U + V + Ar, expect=[('short_flags', 'yconst+achg'), ('a_sub', '2')])
    add_encoded('kind2/YUVA/leftzero-achg1', 0x15, 32, 2, bytes(64) + bytes(16) + bytes(16) + Ar,
                expect=[('short_flags', 'leftzero+achg')])
    # yup + achg (YUVA): gy=1 YUV equals above (rows2=row1, row3=row1, chroma row1=row0), A random
    W, H = 32, 4; cw, ch = 16, 2
    Y = bytearray(W * H); U = bytearray(cw * ch); V = bytearray(cw * ch); A = bytearray(W * H)
    r = random.Random(7)
    rowY = bytes(r.randrange(256) for _ in range(W)); rowU = bytes(r.randrange(256) for _ in range(cw)); rowV = bytes(r.randrange(256) for _ in range(cw))
    Y[0:W] = rowY; Y[W:2 * W] = bytes(r.randrange(256) for _ in range(W))
    Y[2 * W:3 * W] = Y[W:2 * W]; Y[3 * W:4 * W] = Y[W:2 * W]
    U[0:cw] = rowU; U[cw:2 * cw] = rowU; V[0:cw] = rowV; V[cw:2 * cw] = rowV
    for i in range(len(A)): A[i] = r.randrange(256)
    add_encoded('kind2/YUVA/yup-achg1', 0x15, W, H, bytes(Y + U + V + A), expect=[('short_flags', 'yup+achg')])
    # 2f. A subheader modes 0..3 (YUVA, random YUV so groups are normal kind3)
    rr = random.Random(11)
    def rand_yuv(W, H):
        cw, ch = (W + 1) // 2, (H + 1) // 2
        return bytearray(rr.randrange(256) for _ in range(W * H)), bytearray(rr.randrange(256) for _ in range(cw * ch)), bytearray(rr.randrange(256) for _ in range(cw * ch))
    W, H = 32, 4
    Yp, Up, Vp = rand_yuv(W, H)
    A = bytearray(W * H)
    P = bytes(((i * 13 + 7) & 255) or 1 for i in range(W))
    A[W:2 * W] = P; A[2 * W:3 * W] = P; A[3 * W:4 * W] = P
    add_encoded('asub/YUVA/am0', 0x15, W, H, bytes(Yp + Up + Vp + A), expect=[('a_sub', '0')])
    W, H = 32, 2
    Yp, Up, Vp = rand_yuv(W, H)
    add_encoded('asub/YUVA/am1', 0x15, W, H, bytes(Yp + Up + Vp + bytes([7]) * (W * H)), expect=[('a_sub', '1')])
    W, H = 32, 2
    A = bytearray(W * H)
    A[0:16] = bytes([1]) * 16; A[16:32] = bytes([1]) * 16
    Yp, Up, Vp = rand_yuv(W, H)
    add_encoded('asub/YUVA/am3-k1', 0x15, W, H, bytes(Yp + Up + Vp + A), expect=[('a_sub', '3'), ('a_sub3_k', '1')])
    W, H = 32, 2
    A = bytearray(W * H)
    A[0:16] = bytes([1]) * 16; A[16:32] = bytes([1]) * 16; A[32:48] = bytes(16); A[48:64] = bytes([2]) * 16
    Yp, Up, Vp = rand_yuv(W, H)
    add_encoded('asub/YUVA/am3-k2', 0x15, W, H, bytes(Yp + Up + Vp + A), expect=[('a_sub', '3'), ('a_sub3_k', '2')])
    W, H = 32, 2
    A = bytearray(W * H)
    A[0:16] = bytes([1]) * 16; A[16:32] = bytes([2]) * 16; A[32:48] = bytes([3]) * 16; A[48:64] = bytes([4]) * 16
    Yp, Up, Vp = rand_yuv(W, H)
    add_encoded('asub/YUVA/am2', 0x15, W, H, bytes(Yp + Up + Vp + A), expect=[('a_sub', '2')])

    # 2g. RGB pred=UP and RGBA sub0 apred=UP (row1 correlated with row0, not equal -> no UP run)
    W, H = 16, 2
    r2 = random.Random(21)
    row0 = bytes(r2.randrange(256) for _ in range(W * 3))
    row1 = bytearray(row0)
    row1[0] = (row1[0] + 1) & 255
    add_encoded('pred/RGB24-up', 0x00, W, H, row0 + bytes(row1), expect=[('rgb_pred', 'UP')])
    a0 = bytes(r2.randrange(1, 255) for _ in range(W))
    rgba0 = bytearray()
    for x in range(W):
        rgba0 += bytes((row0[x * 3], row0[x * 3 + 1], row0[x * 3 + 2], a0[x]))
    row0rgb = bytes(rgba0)
    row1 = bytearray(row0rgb)
    row1[0] = (row1[0] + 1) & 255
    add_encoded('pred/RGBA32-apred-up', 0x24, W, H, row0rgb + bytes(row1), expect=[('rgb_sub', '0'), ('rgba_apred', 'UP')])

    # ---------- 3. handcrafted streams (valid and invalid) ----------
    def hdr(flag, W, H):
        return b'QNC3' + bytes([flag, 0]) + W.to_bytes(4, 'little') + H.to_bytes(4, 'little')

    # minimal RGB 1x1 (all zero tags): header 00 00 -> pixel (0,0,0)
    s = hdr(0x00, 1, 1) + bytes([0x00, 0x00])
    add_hand('min/RGB24', s, True)
    # minimal RGBA 1x1 normal implicit alpha: 00 00 -> (0,0,0,255)
    s = hdr(0x24, 1, 1) + bytes([0x00, 0x00])
    add_hand('min/RGBA32-normal', s, True, expect_stats=[('rgba_normal_implicit_alpha', '1')])
    # RGBA sub0 1x1 header 03 00 00 00 (tags all 0) -> alpha block tag0 left => (0,0,0,255)
    s = hdr(0x24, 1, 1) + bytes([0x03, 0x00, 0x00, 0x00])
    add_hand('min/RGBA32-sub0', s, True, expect_stats=[('rgb_sub', '0')])
    # minimal I420 16x1 (n1=0): normal header 00 00 00 00, fields all 0, nc=8
    s = hdr(0x01, 16, 1) + bytes([0x00, 0x00, 0x00, 0x00])
    add_hand('min/I420', s, True, expect_stats=[('yuv_kind', '0')])
    # minimal YUVA 16x2 normal kind0: header 00 00 00 00, A left fill
    s = hdr(0x15, 16, 2) + bytes([0x00, 0x00, 0x00, 0x00])
    add_hand('min/YUVA-kind0', s, True)
    # YUVA normal kind3 with am0 at gy0 is invalid (no above row): token 03 00 00 00 + a0=0
    s = hdr(0x15, 16, 2) + bytes([0x03, 0x00, 0x00, 0x00, 0x00])
    add_hand('yuv/A-am0-gy0-invalid', s, False)
    # YUVA 16x2 kind3 + am0 valid at gy>0: 2 macro rows (height 4), gy0 normal, gy1 am0
    s = hdr(0x15, 16, 4) + bytes([0x00, 0x00, 0x00, 0x00, 0x03, 0x00, 0x00, 0x00, 0x00])
    add_hand('yuv/A-am0-gy1-valid', s, True, expect_stats=[('a_sub', '0')])
    # YUVA am3 k=0 quirk: a0=0xC3, second header byte 0 -> accepted by reference (all A LEFT, reads b1)
    s = hdr(0x15, 32, 2) + bytes([0x03, 0x00, 0x00, 0x00, 0xC3, 0x00])
    add_hand('quirk/YUVA-am3-k0', s, True, expect_stats=[('a_sub', '3'), ('a_sub3_k', '0')])
    # YUVA am3 low-nibble mask zero with high bits zero -> rejected (a0=0x03)
    s = hdr(0x15, 32, 2) + bytes([0x03, 0x00, 0x00, 0x00, 0x03, 0x00])
    add_hand('yuv/A-am3-mask0-invalid', s, False)
    # YUVA 16x2 am3 with mask bits for n=0 slots 1 and 3 (k=2), fields ignored, OK
    # mask low4=0b1010 -> a0=3|(10<<2)=0x2B; b1=0 -> fields 0 ignored; slots0,2 fill LEFT (n0=16)
    s = hdr(0x15, 16, 2) + bytes([0x03, 0x00, 0x00, 0x00, 0x2B, 0x00])
    add_hand('permissive/YUVA-am3-empty-slot-mask', s, True, expect_stats=[('a_sub', '3')])
    # YUVA 32x2 am2 with bits22..23 nonzero (ignored): a0=2, b1=0, b2=0xC0
    s = hdr(0x15, 32, 2) + bytes([0x03, 0x00, 0x00, 0x00, 0x02, 0x00, 0xC0])
    add_hand('permissive/YUVA-am2-reserved-bits', s, True, expect_stats=[('a_sub', '2')])
    # YUV 16x2 normal header with n=0 slot fields pred=1/tag15 (31) ignored: f1=31, f3=31
    hdr32 = 0 | (0 << 2) | (31 << 7) | (0 << 12) | (31 << 17) | (0 << 22) | (0 << 27)
    s = hdr(0x01, 16, 2) + bytes([hdr32 & 255, (hdr32 >> 8) & 255, (hdr32 >> 16) & 255, (hdr32 >> 24) & 255])
    add_hand('permissive/YUV-n0-fields', s, True)
    # YUV kind2 yup at gy>0 (I420 handcraft; encoder may not emit): gy0 normal zeros then 0x12
    s = hdr(0x01, 32, 4) + bytes([0x00, 0x00, 0x00, 0x00, 0x12])
    add_hand('yuv/kind2-yup-I420', s, True, expect_stats=[('short_flags', 'yup')])
    # I420 32x62 run ext=0 count31: token 0xFB ext 0x00
    s = hdr(0x01, 32, 62) + bytes([0xF9, 0x00])
    add_hand('yuv/run-left-count31-ext0', s, True, expect_stats=[('run_dir', 'YUV_LEFT'), ('run_ext', 'YUV')])
    # same but count=32 exceeds 31 groups -> run leftover GRAMMAR
    s = hdr(0x01, 32, 62) + bytes([0xF9, 0x01])
    add_hand('invalid/YUV-run-past-end', s, False)
    # YUV run count=1 LEFT (0x09) valid; UP at gy0 count=1 (0x0D) invalid
    add_hand('yuv/run-left-count1', hdr(0x01, 32, 2) + bytes([0x09]), True)
    add_hand('invalid/YUV-run-up-gy0', hdr(0x01, 32, 2) + bytes([0x0D]), False)
    # YUV run count5=0 invalid
    add_hand('invalid/YUV-run-count0', hdr(0x01, 32, 2) + bytes([0x01]), False)
    # RGB 16x63 LEFT run count63 ext=0: token 0xFD ext 0x00
    s = hdr(0x00, 16, 63) + bytes([0xFD, 0x00])
    add_hand('rgb/run-left-count63-ext0', s, True, expect_stats=[('run_dir', 'RGB_LEFT'), ('run_ext', 'RGB')])
    s = hdr(0x00, 16, 63) + bytes([0xFD, 0x01])
    add_hand('invalid/RGB-run-past-end', s, False)
    add_hand('invalid/RGB-run-count0', hdr(0x00, 16, 1) + bytes([0x01, 0x00, 0x00, 0x00]), False)
    # RGB 16x2 UP run at row0 invalid; LEFT run count1 valid
    add_hand('invalid/RGB-run-up-row0', hdr(0x00, 16, 1) + bytes([0x0A]), False)  # kind=2,count6=0? no: 0x0A=10 -> kind2 count2; still invalid row0
    add_hand('rgb/run-left-count1', hdr(0x00, 16, 1) + bytes([0x05]), True)
    # RGB normal header bit15 set invalid; valid reference stream for row0 then UP run ext etc. via encoder above
    add_hand('invalid/RGB-normal-bit15', hdr(0x00, 1, 1) + bytes([0x00, 0x80]), False)
    add_hand('invalid/RGBA-sub0-reserved-bits', hdr(0x24, 1, 1) + bytes([0x03, 0x00, 0x00, 0x04]), False)
    # B2R handcrafted RGBA 16x1: FF, INDEX0, DIFF, LUMA, RUN3, FE, FF, ... need 16 pixels; verify with C
    ops = bytearray([0x13, 0x01])
    ops += bytes([0xFF, 10, 20, 30, 40])        # 1 pixel: (10,20,30,40), hash=12
    ops += bytes([0x00])                         # INDEX 0: cache[0] = (0,0,0,0) (if untouched) -> 1 pixel
    ops += bytes([0x7F])                         # DIFF +1,+1,+1 from (0,0,0,0) -> (1,1,1,0)
    ops += bytes([0xA5, 0x52])                   # LUMA dg=5,dr=2,db=-1 from (1,1,1,0) -> (3,6,0,0)
    ops += bytes([0xC2])                         # RUN 3 -> 3 pixels (3,6,0,0)
    ops += bytes([0xFE, 9, 8, 7])                # FE RGB -> (9,8,7,0), 1 pixel
    ops += bytes([0xFF, 50, 60, 70, 80])         # FF -> 1 pixel (50,60,70,80)
    ops += bytes([0xC6])                         # RUN 7 -> 7 pixels (50,60,70,80) total 1+1+1+1+3+1+1+7=16
    s = hdr(0x24, 16, 1) + bytes(ops)
    add_hand('b2r/RGBA-all-ops', s, True, expect_stats=[('b2r_ops', 'INDEX'), ('b2r_ops', 'DIFF'), ('b2r_ops', 'LUMA'), ('b2r_ops', 'RUN'), ('b2r_ops', 'FE'), ('b2r_ops', 'FF')])
    # B2R RGB 16x1: FF invalid; use INDEX, DIFF, LUMA, RUN, FE (16 pixels)
    ops = bytearray([0x13, 0x01])
    ops += bytes([0xFE, 1, 2, 3])                # 1 pixel
    ops += bytes([0x7F])                         # DIFF +1,+1,+1 -> (2,3,4)
    ops += bytes([0xA5, 0x52])                   # LUMA dg=5,dr=2,db=-1 -> (4,8,3)
    ops += bytes([0xC1])                         # RUN 2
    ops += bytes([0x00])                         # INDEX 0 (cache zero -> RGB forces alpha 255) 1 pixel (0,0,0)
    ops += bytes([0xC9])                         # RUN 10
    s = hdr(0x00, 16, 1) + bytes(ops)
    add_hand('b2r/RGB-ops', s, True, expect_stats=[('b2r_ops', 'INDEX'), ('b2r_ops', 'DIFF'), ('b2r_ops', 'LUMA'), ('b2r_ops', 'RUN'), ('b2r_ops', 'FE')])
    # B2R region spanning 2 rows/groups: RGB 16x2, cntg=2, RUN 32
    s = hdr(0x00, 16, 2) + bytes([0x13, 0x02, 0xDF])
    add_hand('b2r/RGB-multi-group-run', s, True)
    # invalid B2R cases
    add_hand('invalid/B2R-cntg0', hdr(0x00, 16, 1) + bytes([0x13, 0x00]), False)
    add_hand('invalid/B2R-FC', hdr(0x00, 16, 1) + bytes([0x13, 0x01, 0xFC]), False)
    add_hand('invalid/B2R-FD', hdr(0x00, 16, 1) + bytes([0x13, 0x01, 0xFD]), False)
    add_hand('invalid/B2R-FF-in-RGB', hdr(0x00, 16, 1) + bytes([0x13, 0x01, 0xFF, 1, 2, 3, 4]), False)
    add_hand('invalid/B2R-overshoot', hdr(0x00, 16, 1) + bytes([0x13, 0x01, 0xFB]), False)
    add_hand('invalid/B2R-cntg-past-end', hdr(0x00, 16, 1) + bytes([0x13, 0x02]), False)
    # container / payload error cases (also compared to C error codes)
    good_rgb = hdr(0x00, 1, 1) + bytes([0x00, 0x00])
    add_hand('invalid/empty', b'', False)
    add_hand('invalid/magic', b'QNC2' + bytes(10), False)
    add_hand('invalid/header-truncated', b'QNC3' + bytes(8), False)
    add_hand('invalid/magic-len4', b'QNC2', False)
    add_hand('invalid/magic-len8', b'QNC2' + bytes(4), False)
    add_hand('invalid/magic-vs-flags-len14', b'QNC2' + bytes([0x04, 1]) + bytes(8), False)
    add_hand('invalid/header-len3', b'QNC', False)
    add_hand('invalid/header-len13-magic-ok', b'QNC3' + bytes(9), False)
    add_hand('invalid/header-len13-hflags1', b'QNC3' + bytes([0x00, 1]) + bytes(7), False)
    add_hand('invalid/hflags', hdr(0x00, 1, 1)[:5] + bytes([1]) + hdr(0x00, 1, 1)[6:] + bytes([0, 0]), False)
    badfmt = bytearray(hdr(0x00, 1, 1)); badfmt[4] = 0x04
    add_hand('invalid/fmt', bytes(badfmt) + bytes([0, 0]), False)
    badw = bytearray(hdr(0x00, 1, 1)); badw[6:10] = (0).to_bytes(4, 'little')
    add_hand('invalid/width0', bytes(badw) + bytes([0, 0]), False)
    badw2 = bytearray(hdr(0x00, 1, 1)); badw2[6:10] = (65536).to_bytes(4, 'little')
    add_hand('invalid/width-too-big', bytes(badw2) + bytes([0, 0]), False)
    add_hand('invalid/trailing-byte', good_rgb + bytes([0x00]), False)
    add_hand('invalid/truncated-payload', good_rgb[:-1], False)
    # invalid tag14/15 in RGB, sparse pos, bitmap zero/out-of-range, sparse2 positions
    # RGB 16x1 single group: header h16 tag t0=14 -> bits3..6=14 -> h16=14<<3; header 2 bytes; no payload needed? tag14 rejected before payload
    h16 = 14 << 3
    add_hand('invalid/RGB-tag14', hdr(0x00, 16, 1) + bytes([h16 & 255, h16 >> 8]), False)
    h16 = 15 << 3
    add_hand('invalid/RGB-tag15', hdr(0x00, 16, 1) + bytes([h16 & 255, h16 >> 8]), False)
    # YUV 16x1: first Y0 n0=16 tag9 (f0=9<<1=18), payload sparse1 pos=15<n ok; pos=16 invalid cannot encode in nibble; n0=16 so pos always <n; use width=16 n0=16? use width=15 n0=15: pos=15 invalid
    # I420 15x1: group pw=15 n0=15 n1=0, U/V nc=8. f0 tag9 pred0 => 18; payload one byte pos=15,val=1 -> pos>=15 invalid
    hdr32 = (18 << 2)
    s = hdr(0x01, 15, 1) + bytes([hdr32 & 255, (hdr32 >> 8) & 255, 0, 0, 0x1F])
    add_hand('invalid/YUV-tag9-pos', s, False)
    # YUV tag10 bitmap zero: I420 15x1 f0 tag10 -> 20; payload bitmap 2 bytes 00 00 invalid (also missing residual but bitmap zero first)
    hdr32 = (20 << 2)
    s = hdr(0x01, 15, 1) + bytes([hdr32 & 255, (hdr32 >> 8) & 255, 0, 0, 0x00, 0x00])
    add_hand('invalid/YUV-tag10-bitmap0', s, False)
    # YUV tag10 bitmap bit>=n set: n=15, bitmap 0x00 0x80 (bit15 set) -> invalid
    s = hdr(0x01, 15, 1) + bytes([hdr32 & 255, (hdr32 >> 8) & 255, 0, 0, 0x00, 0x80])
    add_hand('invalid/YUV-tag10-bitmap-bit15', s, False)
    # YUV tag12 positions p1<=p0: I420 15x1 f0 tag12 -> 24; payload 3 bytes: byte0=0x11 (p0=1,p1=1) invalid
    hdr32 = (24 << 2)
    s = hdr(0x01, 15, 1) + bytes([hdr32 & 255, (hdr32 >> 8) & 255, 0, 0, 0x11, 1, 2])
    add_hand('invalid/YUV-tag12-p1le', s, False)
    # YUV tag12 p1>=n: n=15, byte0=0xFE (p0=14,p1=15) invalid
    s = hdr(0x01, 15, 1) + bytes([hdr32 & 255, (hdr32 >> 8) & 255, 0, 0, 0xFE, 1, 2])
    add_hand('invalid/YUV-tag12-p1ge', s, False)
    # YUV short flags: reserved bit5 set; achg on I420; yup+yconst; yup gy0
    s = hdr(0x01, 32, 2) + bytes([0x22, 0, 0, 0, 0, 0, 0])   # kind2 tok=0x22 (bit5 set) + 6 yconst? invalid at tok
    add_hand('invalid/YUV-kind2-reserved', s, False)
    s = hdr(0x01, 32, 2) + bytes([0x0A])   # kind2 achg=1 (bit3) on I420
    add_hand('invalid/YUV-kind2-achg-I420', s, False)
    s = hdr(0x15, 32, 2) + bytes([0x16])   # YUVA kind2 yconst(bit2)+yup(bit4)=0x16 -> invalid; plus bytes?
    add_hand('invalid/YUV-kind2-yup-yconst', s, False)
    s = hdr(0x15, 32, 2) + bytes([0x12])   # YUVA kind2 yup at gy0 -> invalid
    add_hand('invalid/YUV-kind2-yup-gy0', s, False)
    s = hdr(0x01, 32, 2) + bytes([0x03])   # I420 kind3 invalid
    add_hand('invalid/YUV-kind3-I420', s, False)
    s = hdr(0x15, 32, 2) + bytes([0x03])   # YUVA kind3 header truncated
    add_hand('invalid/YUV-kind3-truncated', s, False)
    # YUV A am1 bad a0 (0x05 low2=1 but a0!=1) invalid; am0 nonzero invalid
    s = hdr(0x15, 32, 2) + bytes([0x03, 0, 0, 0, 0x05, 7])
    add_hand('invalid/YUV-am1-a0', s, False)
    s = hdr(0x15, 32, 2) + bytes([0x03, 0, 0, 0, 0x04])
    add_hand('invalid/YUV-am0-nonzero', s, False)
    s = hdr(0x15, 32, 2) + bytes([0x03, 0, 0, 0, 0x02, 0])
    add_hand('invalid/YUV-am2-truncated', s, False)
    # RGB/RGBA B2R region with no following op but target>0 -> truncated grammar
    s = hdr(0x00, 16, 1) + bytes([0x13, 0x01])
    add_hand('invalid/B2R-no-ops', s, False)

    # permissive padding / odd nibble / absent-segment bytes / am3 edge cases
    # I420 15x1, Y0 tag1 (w=1, 15 samples -> 2 packed bytes); unused high bit set in last byte is ignored
    hdr32 = (2 << 2)  # f0 = tag1<<1 = 2 at bits2..6
    s = hdr(0x01, 15, 1) + bytes([hdr32 & 255, (hdr32 >> 8) & 255, 0, 0, 0x00, 0x80])
    add_hand('permissive/fixed-width-padding-bit', s, True)
    # tag10 odd residual: high nibble of the last residual byte ignored (bitmap pos0 only, low nibble=5)
    hdr32 = ((10 << 1) << 2)
    s = hdr(0x01, 15, 1) + bytes([hdr32 & 255, (hdr32 >> 8) & 255, 0, 0, 0x01, 0x00, 0xA5])
    add_hand('permissive/tag10-odd-high-nibble', s, True)
    # ESCAPE2 n=15: packed 4 bytes, last byte high 2 bits unused set; all codes 0 => d=-2
    hdr32 = ((13 << 1) << 2)
    s = hdr(0x01, 15, 1) + bytes([hdr32 & 255, (hdr32 >> 8) & 255, 0, 0, 0x00, 0x00, 0x00, 0xC0])
    add_hand('permissive/escape2-padding-bits', s, True)
    # yconst absent segments: I420 16x1 (rows=1, n1=0) q1/q2/q3 must be ignored, only q0,q4,q5 used
    s = hdr(0x01, 16, 1) + bytes([0x06, 5, 99, 88, 77, 3, 7])
    add_hand('permissive/yconst-absent-bytes', s, True)
    # YUVA kind2 yup with achg=0 at gy>0: A fills LEFT; valid handcraft (encoder may not emit it)
    s = hdr(0x15, 32, 4) + bytes([0x00, 0x00, 0x00, 0x00, 0x12])
    add_hand('yuv/kind2-yup-YUVA-achg0', s, True, expect_stats=[('short_flags', 'yup')])
    # am3 k=4 (>2) -> invalid
    s = hdr(0x15, 32, 2) + bytes([0x03, 0x00, 0x00, 0x00, 0x3F])
    add_hand('invalid/YUVA-am3-k4', s, False)
    # am3 k=1 with unused header bits 11..15 set -> accepted; field0 is 0 (tag0 pred0), other slots LEFT
    s = hdr(0x15, 32, 2) + bytes([0x03, 0x00, 0x00, 0x00, 0x07, 0xF8])
    add_hand('permissive/YUVA-am3-unused-bits', s, True, expect_stats=[('a_sub', '3'), ('a_sub3_k', '1')])

    # ---------- 4. coverage assertions ----------
    def need(section, key, third=None):
        if section == 'tags' and third is not None:
            path = [section, key, third]; label = None
        else:
            path = [section, key]; label = third
        if stat_path(stats, path) <= 0:
            errors.append({'stage': 'coverage_missing', 'section': section, 'key': str(key), 'third': third, 'label': label, 'path': [str(x) for x in path]})

    for tag in range(0, 16): need('tags', 'I420', str(tag))
    for tag in range(0, 14):
        need('tags', 'RGB24', str(tag)); need('tags', 'RGBA32', str(tag))
    need('tags', 'YUVA420P', '0'); need('tags', 'YUVA420P', '13')
    for kind in range(4):
        need('yuv_kind', str(kind), 'yuv kind')
    for kind in range(4):
        need('rgb_kind', str(kind), 'rgb kind')
    for sub in ('0', '4'): need('rgb_sub', sub)
    for d in ('YUV_LEFT', 'YUV_UP', 'RGB_LEFT', 'RGB_UP'): need('run_dir', d)
    need('run_ext', 'YUV'); need('run_ext', 'RGB')
    for a in ('0', '1', '2', '3'): need('a_sub', a)
    for k in ('0', '1', '2'): need('a_sub3_k', k)
    for flag in ('yconst', 'yconst+achg', 'leftzero+achg', 'yup+achg', 'yup'):
        need('short_flags', flag)
    for op in ('INDEX', 'DIFF', 'LUMA', 'RUN', 'FE', 'FF'): need('b2r_ops', op)
    for p in ('UP', 'LEFT'): need('block_pred', p); need('rgb_pred', p)
    need('rgba_apred', 'LEFT'); need('rgba_apred', 'UP')
    need('rgba_normal_implicit_alpha', '1'); need('rgba_sub0', '1')
    need('profiles', 'RGB24'); need('profiles', 'RGBA32'); need('profiles', 'I420'); need('profiles', 'YUVA420P')

    result = {
        'task': 'qnc3-spec16',
        'formats': {f: {'count': counts[f]} for f in counts},
        'encoded_cases': encoded_cases,
        'handcraft_cases': handcraft_cases,
        'total_cases': cases,
        'errors': errors,
        'handcraft_valid': handcraft_valid,
        'handcraft_invalid': handcraft_invalid,
        'counts': {'handcraft_valid': len(handcraft_valid), 'handcraft_invalid': len(handcraft_invalid)},
        'stats': stats,
        'ok': len(errors) == 0
    }
    (HERE / 'crosscheck_results.json').write_text(json.dumps(result, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
    print(json.dumps({'encoded_cases': encoded_cases, 'handcraft_cases': handcraft_cases, 'total_cases': cases, 'formats': result['formats'], 'handcraft_valid': len(handcraft_valid),
                      'handcraft_invalid': len(handcraft_invalid), 'errors': errors[:20], 'error_count': len(errors),
                      'tags': stats.get('tags'), 'yuv_kind': stats.get('yuv_kind'), 'rgb_kind': stats.get('rgb_kind'),
                      'rgb_sub': stats.get('rgb_sub'), 'run_dir': stats.get('run_dir'), 'run_ext': stats.get('run_ext'),
                      'a_sub': stats.get('a_sub'), 'a_sub3_k': stats.get('a_sub3_k'), 'short_flags': stats.get('short_flags'),
                      'b2r_ops': stats.get('b2r_ops'), 'block_pred': stats.get('block_pred'), 'rgb_pred': stats.get('rgb_pred'),
                      'rgba_apred': stats.get('rgba_apred'), 'rgba_normal': stats.get('rgba_normal_implicit_alpha'),
                      'rgba_sub0': stats.get('rgba_sub0')}, ensure_ascii=False, indent=2))
    return 0 if not errors else 1


if __name__ == '__main__':
    sys.exit(main())