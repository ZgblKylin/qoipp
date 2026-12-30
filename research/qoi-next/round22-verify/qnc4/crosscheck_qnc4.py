#!/usr/bin/env python3
"""QNC4 spec22 independent-decoder cross-check against c99ref21_yuv (reference C).

Run from the worktree root in WSL:
  python3 -B research/qoi-next/qnc4-spec22/crosscheck_qnc4.py
Writes crosscheck_results.json.
"""
import hashlib
import json
import random
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
BUILD = ROOT / 'bin/qoi-next-research/build-verify22/qnc4'
HARNESS = BUILD / 'qnc4_harness'
WORK = BUILD / 'qnc4_work'
sys.path.insert(0, str(HERE))
import qnc4_decode as qd

FORMATS = [('I420', 0x01, 2), ('YUVA420P', 0x15, 3), ('I422', 0x41, 4), ('YUVA422P', 0x55, 5)]


def fnv64(b):
    h = 0xcbf29ce484222325
    for x in b:
        h ^= x
        h = (h * 0x100000001b3) & 0xFFFFFFFFFFFFFFFF
    return '%016x' % h


HARNESS_FLAGS = ['-std=c99', '-O2', '-Wall', '-Wextra', '-Wpedantic', '-Werror']


def build_harness():
    BUILD.mkdir(parents=True, exist_ok=True)
    cmd = ['gcc'] + HARNESS_FLAGS + ['-I', str(ROOT / 'research/qoi-next/c99ref21_yuv'),
                                     str(HERE / 'qnc4_harness.c'), '-o', str(HARNESS)]
    p = subprocess.run(cmd, capture_output=True, text=True)
    (BUILD / 'qnc4_harness_build.log').write_text(' '.join(cmd) + '\n' + p.stdout + p.stderr, encoding='utf-8')
    if p.returncode != 0 or p.stdout.strip() or p.stderr.strip():
        raise SystemExit('harness build failed or not warning-free: ' + p.stdout + p.stderr)
    return {'command': ' '.join(cmd), 'stdout': p.stdout, 'stderr': p.stderr, 'warning_free': True}


def run(args):
    return subprocess.run([str(HARNESS)] + [str(a) for a in args], capture_output=True, text=True)


def encode(fmt, w, h, raw, flags=0):
    rp = WORK / 'enc.raw'
    sp = WORK / 'enc.qnc'
    rp.write_bytes(raw)
    if sp.exists():
        sp.unlink()
    p = run(['enc', hex(fmt), w, h, flags, rp, sp])
    out = (p.stdout or '').strip()
    if not out.startswith('OK '):
        return None, out or p.stderr.strip()
    return sp.read_bytes(), out


def c_decode(stream):
    sp = WORK / 'dec.qnc'
    op = WORK / 'dec.raw'
    sp.write_bytes(stream)
    if op.exists():
        op.unlink()
    p = run(['dec', sp, op])
    out = (p.stdout or '').strip()
    if out.startswith('OK '):
        return True, op.read_bytes(), out, 'OK'
    code = out.split()[1] if out.startswith('ERR ') and len(out.split()) > 1 else 'ERR'
    return False, None, out or p.stderr.strip(), code


def gen_raw(flag, w, h, pat, rng):
    sy = 1 if flag in (0x41, 0x55) else 2
    yuva = flag in (0x15, 0x55)
    cw = (w + 1) // 2
    chh = h if sy == 1 else (h + 1) // 2
    planes = []
    for k, (pw, ph) in enumerate([(w, h), (cw, chh), (cw, chh)] + ([(w, h)] if yuva else [])):
        p = bytearray(pw * ph)
        for y in range(ph):
            for x in range(pw):
                i = y * pw + x
                if pat == 'rand':
                    v = rng.randrange(256)
                elif pat == 'small':
                    v = rng.randrange(8)
                elif pat == 'flat':
                    v = (0, 128, 128, 255)[k]
                elif pat == 'ramp':
                    v = (x * 5 + y * 3 + k * 41) & 255
                elif pat == 'rowconst':
                    v = (y * 17 + k * 23) & 255
                elif pat == 'upsame':
                    v = (x * 7 + k * 31) & 255
                elif pat == 'sparse':
                    v = rng.randrange(256) if ((x * 3 + y * 5 + k) % 13 == 0) else ((x + y + k * 17) & 255)
                elif pat == 'hidden':
                    v = 0 if (yuva and k == 3) else ((x * 5 + y * 3 + k * 41) & 255)
                elif pat == 'alpha':
                    v = 128 if k < 3 else ((x * 11 + y * 7) & 255)
                else:
                    raise ValueError(pat)
                p[i] = v
        planes.append(bytes(p))
    return b''.join(planes)


def hdr(flag, w, h):
    return b'QNC4' + bytes([flag, 0]) + w.to_bytes(4, 'little') + h.to_bytes(4, 'little')


def h420(tok, fields):
    v = tok
    for i, f in enumerate(fields):
        v |= (f & 31) << (2 + 5 * i)
    return v.to_bytes(4, 'little')


def h422(tok, fields):
    v = tok
    for i, f in enumerate(fields):
        v |= (f & 31) << (2 + 5 * i)
    return v.to_bytes(3, 'little')


def blk_payload(tag, n):
    if tag == 0:
        return b''
    if 1 <= tag <= 8:
        return bytes((n * tag + 7) // 8)
    if tag == 9:
        return bytes([0])
    if tag == 10 or tag == 11:
        B = (n + 7) // 8
        return bytes([1]) + bytes(B - 1) + bytes(1)
    if tag == 12:
        return bytes([0x10, 0, 0])
    if tag == 13:
        return bytes((n * 2 + 7) // 8)
    if tag == 14:
        return bytes((n * 4 + 7) // 8)
    if tag == 15:
        return bytes([0x11]) + bytes(1) + bytes(((n - 8) + 7) // 8)
    raise ValueError(tag)


def craft_cases():
    cases = []

    def add(name, flag, w, h, payload, note=''):
        cases.append({'name': name, 'stream': hdr(flag, w, h) + payload, 'note': note})

    # --- tag 0..15 on n=16 path (I420 16x1: Y0 n=16, U/V n=8) ---
    for tag in range(16):
        payload = h420(0, [tag << 1, 0, 0, 0, 0, 0]) + blk_payload(tag, 16)
        add('tag16/t%d' % tag, 0x01, 16, 1, payload)
    # --- tag 0..15 on tail n=9 path (I422 25x1: Y0 n=16, Y1 n=9, U/V n=13) ---
    for tag in range(16):
        payload = h422(0, [0, tag << 1, 0, 0]) + blk_payload(tag, 9)
        add('tag9/t%d' % tag, 0x41, 25, 1, payload)
    # --- tag invalid on n=1 (I422 17x1: Y1 n=1) ---
    for tag in (12, 15):
        payload = h422(0, [0, tag << 1, 0, 0]) + bytes(3)
        add('tag1-invalid/t%d' % tag, 0x41, 17, 1, payload)
    add('min/i420-1x1-tag0', 0x01, 1, 1, h420(0, [0] * 6))
    add('min/i422-25x1-y1-tag1-anchor', 0x41, 25, 1, h422(0, [0, 2, 0, 0]) + bytes(2))
    # --- YUV 420 second row / multiple groups ---
    add('geom/i420-17x3', 0x01, 17, 3, h420(0, [0] * 6) + h420(0, [0] * 6))
    add('geom/i422-33x2', 0x41, 33, 2, (h422(0, [0] * 4) + h422(0, [0] * 4)) * 2)
    add('geom/yuv-65535x1-empty', 0x01, 65535, 1, b'')
    # --- runs ---
    add('run/left-2groups', 0x01, 64, 1, bytes([0x11]))
    add('run/left-1group', 0x01, 32, 1, bytes([0x09]))
    add('run/left-past-end', 0x01, 64, 1, bytes([0x19]))
    add('run/count0', 0x01, 32, 1, bytes([0x01]))
    add('run/ext-past-end', 0x01, 32, 1, bytes([0x01 | (31 << 3) | 0]))
    add('run/up-first-group', 0x01, 32, 1, bytes([0x0D]))
    add('run/up-cross-row-valid', 0x01, 64, 3, h420(0, [0] * 6) + bytes([0x0D]))
    add('run/left-cross-row-valid', 0x01, 32, 3, bytes([0x11]))
    add('run/up-cross-row-invalid', 0x01, 32, 3, bytes([0x15]))
    # --- short groups ---
    add('short/left-i420', 0x01, 32, 1, bytes([0x02]))
    add('short/achg-i420-invalid', 0x01, 32, 1, bytes([0x0A]))
    add('short/yup-gy0-invalid', 0x01, 32, 1, bytes([0x12]))
    add('short/reserved-bit2', 0x01, 32, 1, bytes([0x06]))
    add('short/reserved-bit5', 0x01, 32, 1, bytes([0x22]))
    add('short/yuva-left', 0x15, 1, 1, bytes([0x02]))
    add('short/yuva-achg-am1', 0x15, 1, 1, bytes([0x0A, 0x01, 0x07]))
    add('short/yuva-yup-gy1', 0x15, 32, 3, h420(3, [0] * 6) + bytes([0x01, 0x05]) + bytes([0x12]))
    # --- YUVA 420 alpha ---
    base = h420(3, [0] * 6)
    add('a420/am1', 0x15, 1, 1, base + bytes([0x01, 0x07]))
    add('a420/am0-gy0-invalid', 0x15, 1, 1, base + bytes([0x00]))
    add('a420/am0-valid-gy1', 0x15, 1, 3, h420(0, [0] * 6) + base + bytes([0x00]))
    add('a420/am0-nonzero-invalid', 0x15, 1, 1, base + bytes([0x04]))
    add('a420/am1-a0-invalid', 0x15, 1, 1, base + bytes([0x05, 0x07]))
    add('a420/am1-missing-value', 0x15, 1, 1, base + bytes([0x01]))
    add('a420/am2-valid', 0x15, 1, 1, base + bytes([0x02, 0, 0]))
    add('a420/am2-reserved', 0x15, 1, 1, base + bytes([0x02, 0, 0x40]))
    add('a420/am2-truncated', 0x15, 1, 1, base + bytes([0x02, 0]))
    add('a420/am3-k1-valid', 0x15, 1, 1, base + bytes([0x07, 0]))
    add('a420/am3-mask0-invalid', 0x15, 1, 1, base + bytes([0x03, 0]))
    add('a420/am3-k3-invalid', 0x15, 1, 1, base + bytes([0x1F, 0]))
    add('a420/am3-k1-reserved', 0x15, 1, 1, base + bytes([0x07, 0x08]))
    add('a420/am3-slot1-n1-valid', 0x15, 32, 1, h420(3, [0] * 6) + bytes([0x0B, 0]))
    add('a420/am2-slot-fields-valid', 0x15, 32, 1, h420(3, [0] * 6) + bytes([0x0A, 0x02, 0x00]) + bytes(6))
    # --- YUVA 422 alpha ---
    base22 = h422(3, [0] * 4)
    add('a422/am1', 0x55, 1, 1, base22 + bytes([0x01, 0x09]))
    add('a422/am0-gy0-invalid', 0x55, 1, 1, base22 + bytes([0x00]))
    add('a422/am2-valid', 0x55, 1, 1, base22 + bytes([0x02, 0]))
    add('a422/am2-right-field-invalid', 0x55, 1, 1, base22 + bytes([0x82, 0]))
    add('a422/am2-reserved', 0x55, 1, 1, base22 + bytes([0x02, 0x10]))
    add('a422/am3-slot0-valid', 0x55, 1, 1, base22 + bytes([0x03]))
    add('a422/am3-slot1-n1-invalid', 0x55, 1, 1, base22 + bytes([0x07]))
    add('a422/am3-slot1-n1-valid', 0x55, 32, 1, h422(3, [0] * 4) + bytes([0x07]))
    add('a422/am2-right-field-valid', 0x55, 32, 1, h422(3, [0] * 4) + bytes([0x02, 0x01]) + bytes(2))
    # --- normal group / header / n=0 / misc ---
    add('normal/n0-fields-ignored', 0x01, 16, 1, h420(0, [0, 1 | (15 << 1), 1 | (15 << 1), 0, 0, 0]))
    add('normal/422-header-reserved', 0x41, 32, 1, bytes([0, 0, 0x40]))
    add('normal/kind3-i420-invalid', 0x01, 16, 1, h420(3, [0] * 6))
    add('normal/422-truncated-header', 0x41, 16, 1, bytes([0, 0]))
    add('normal/tag15-w9-invalid', 0x41, 25, 1, h422(0, [0, 15 << 1, 0, 0]) + bytes([0x91, 0, 0]))
    add('normal/sparse1-pos-invalid', 0x41, 17, 1, h422(0, [0, 9 << 1, 0, 0]) + bytes([0x01]))
    add('normal/sparse2-n1-invalid', 0x41, 17, 1, h422(0, [0, 12 << 1, 0, 0]) + bytes([0x10, 0, 0]))
    add('normal/sparse-bitmap-beyond-invalid', 0x41, 17, 1, h422(0, [0, 10 << 1, 0, 0]) + bytes([0x02, 0]))
    add('normal/empty-payload', 0x01, 1, 1, b'')
    add('normal/trailing', 0x01, 1, 1, h420(0, [0] * 6) + bytes([0x00]))
    add('normal/truncated-group', 0x01, 16, 1, bytes([0, 0, 0]))
    add('normal/half-fixed-tail9', 0x41, 25, 1, h422(0, [0, 15 << 1, 0, 0]) + blk_payload(15, 9))
    return cases


def mutate(base, rng):
    b = bytearray(base)
    op = rng.randrange(8)
    if op == 0:
        return bytes(b[:rng.randrange(0, len(b))]) if len(b) > 1 else bytes(b)
    if op == 1:
        return bytes(b) + bytes(rng.randrange(256) for _ in range(rng.randrange(1, 5)))
    if op == 2:
        if len(b) <= 2:
            return bytes(b)
        i = rng.randrange(len(b)); j = min(len(b), i + rng.randrange(1, 4))
        return bytes(b[:i] + b[j:])
    if op == 3:
        for _ in range(rng.randrange(1, 5)):
            if b:
                i = rng.randrange(len(b))
                b[i] ^= 1 << rng.randrange(8)
        return bytes(b)
    if op == 4:
        for _ in range(rng.randrange(1, 5)):
            if b:
                b[rng.randrange(len(b))] = rng.randrange(256)
        return bytes(b)
    if op == 5:
        i = rng.randrange(len(b) + 1)
        return bytes(b[:i]) + bytes(rng.randrange(256) for _ in range(rng.randrange(1, 5))) + bytes(b[i:])
    if op == 6:
        if len(b) <= 2:
            return bytes(b)
        i = rng.randrange(len(b)); j = min(len(b), i + rng.randrange(1, 10))
        return bytes(b[:j] + b[i:j] + b[j:])
    if len(b) >= 14 and rng.random() < 0.75:
        return bytes(b[:14]) + bytes(rng.randrange(256) for _ in range(rng.randrange(0, 32)))
    return bytes(rng.randrange(256) for _ in range(rng.randrange(0, 48)))


def merge_stats(dst, src):
    for k, v in src.items():
        if isinstance(v, dict):
            merge_stats(dst.setdefault(k, {}), v)
        else:
            dst[k] = dst.get(k, 0) + v


def main():
    WORK.mkdir(parents=True, exist_ok=True)
    harness_build = build_harness()
    rng = random.Random(20261231)
    errors = []
    counts = {'encode_cases': 0, 'decode_ok': 0, 'roundtrip_ok': 0, 'handcraft_cases': 0,
              'handcraft_ok': 0, 'fuzz_cases': 0, 'fuzz_skipped': 0, 'fuzz_accept': 0, 'fuzz_reject': 0}
    stats = {}
    sizes = [(1, 1), (2, 1), (1, 2), (2, 2), (3, 3), (15, 2), (16, 2), (17, 3), (31, 2), (32, 2),
             (33, 5), (47, 5), (64, 16), (65, 7)]
    patterns = ['rand', 'small', 'flat', 'ramp', 'rowconst', 'upsame', 'sparse', 'hidden', 'alpha']
    encoded = []
    for name, flag, enumv in FORMATS:
        for (w, h) in sizes:
            for pat in patterns:
                raw = gen_raw(flag, w, h, pat, rng)
                stream, out = encode(flag, w, h, raw)
                counts['encode_cases'] += 1
                if stream is None:
                    errors.append({'kind': 'encode', 'fmt': name, 'w': w, 'h': h, 'pat': pat, 'out': out})
                    continue
                if stream[:4] != b'QNC4' or stream[4] != flag or stream[5] != 0 or stream[6:14] != w.to_bytes(4, 'little') + h.to_bytes(4, 'little'):
                    errors.append({'kind': 'header', 'fmt': name, 'w': w, 'h': h, 'pat': pat})
                st = {}
                try:
                    pyraw = qd.decode(stream, st)
                except qd.DecodeError as ex:
                    errors.append({'kind': 'py-decode', 'fmt': name, 'w': w, 'h': h, 'pat': pat, 'err': ex.code})
                    continue
                if pyraw != raw:
                    errors.append({'kind': 'py-mismatch', 'fmt': name, 'w': w, 'h': h, 'pat': pat})
                ok, craw, cout, code = c_decode(stream)
                if not ok or craw != raw:
                    errors.append({'kind': 'c-roundtrip', 'fmt': name, 'w': w, 'h': h, 'pat': pat, 'out': cout})
                else:
                    counts['roundtrip_ok'] += 1
                counts['decode_ok'] += 1
                merge_stats(stats, st)
                encoded.append({'fmt': name, 'flag': flag, 'w': w, 'h': h, 'pat': pat, 'raw': raw, 'stream': stream})
    # desc flags behaviour: YUVA row-run hint accepted and does not change the stream; non-YUVA rejected
    flag_checks = []
    for name, flag, enumv in FORMATS:
        w, h = 7, 3
        raw = gen_raw(flag, w, h, 'ramp', rng)
        if flag in (0x15, 0x55):
            s1, o1 = encode(flag, w, h, raw, 1)
            s0, o0 = encode(flag, w, h, raw, 0)
            ok = s1 is not None and s0 is not None and s1 == s0
            flag_checks.append({'fmt': name, 'flags1_accepted_equal_stream': ok})
            if not ok:
                errors.append({'kind': 'desc-flags-yuva', 'fmt': name, 'o1': o1})
        else:
            s1, o1 = encode(flag, w, h, raw, 1)
            ok = s1 is None and o1.startswith('ERR FLAGS')
            flag_checks.append({'fmt': name, 'flags1_rejected': ok})
            if not ok:
                errors.append({'kind': 'desc-flags-nonalpha', 'fmt': name, 'out': o1})
    bad_flags = encode(0x15, 2, 2, gen_raw(0x15, 2, 2, 'flat', rng), 2)
    if not (bad_flags[0] is None and bad_flags[1].startswith('ERR FLAGS')):
        errors.append({'kind': 'desc-flags-2', 'out': bad_flags[1]})
    # handcraft
    handcraft = craft_cases()
    hand_ok = []
    hand_bad = []
    for c in handcraft:
        counts['handcraft_cases'] += 1
        pyok = True; pyraw = None; pyerr = ''
        try:
            pyraw = qd.decode(c['stream'])
        except qd.DecodeError as ex:
            pyok = False; pyerr = ex.code
        cok, craw, cout, code = c_decode(c['stream'])
        if pyok != cok:
            errors.append({'kind': 'handcraft-accept', 'name': c['name'], 'py': pyok, 'c': cok, 'pyerr': pyerr, 'cout': cout})
        elif pyok:
            if pyraw != craw:
                errors.append({'kind': 'handcraft-value', 'name': c['name']})
            else:
                counts['handcraft_ok'] += 1
                hand_ok.append(c['name'])
        else:
            if pyerr != code:
                errors.append({'kind': 'handcraft-code', 'name': c['name'], 'py': pyerr, 'c': code})
            else:
                hand_bad.append(c['name'])
    # header negative cases
    hdr_cases = [
        ('hdr/size0', b'', 'TRUNCATED'),
        ('hdr/size3', b'QNC', 'TRUNCATED'),
        ('hdr/magic-len4', b'QNC3', 'MAGIC'),
        ('hdr/magic-len8', b'QNC3' + bytes(4), 'MAGIC'),
        ('hdr/magic-len14', b'QNC3' + bytes([1, 0]) + (1).to_bytes(4, 'little') * 2, 'MAGIC'),
        ('hdr/magic-vs-flags', b'QNC3' + bytes([0xFF, 0xFF]) + (1).to_bytes(4, 'little') * 2, 'MAGIC'),
        ('hdr/trunc13-magic-ok', b'QNC4' + bytes([1, 0]) + (1).to_bytes(4, 'little') + bytes(2), 'TRUNCATED'),
        ('hdr/trunc13-hflags', b'QNC4' + bytes([1, 1]) + (1).to_bytes(4, 'little') + bytes(3), 'TRUNCATED'),
        ('hdr/hflags', hdr(0x01, 1, 1)[:5] + bytes([1]) + hdr(0x01, 1, 1)[6:] + bytes(4), 'FLAGS'),
        ('hdr/fmt0', hdr(0x00, 1, 1) + bytes(4), 'FLAGS'),
        ('hdr/fmt24', hdr(0x24, 1, 1) + bytes(4), 'FLAGS'),
        ('hdr/fmt2', hdr(0x02, 1, 1) + bytes(4), 'FLAGS'),
        ('hdr/w0', hdr(0x01, 0, 1) + bytes(4), 'DIMENSIONS'),
        ('hdr/h0', hdr(0x01, 1, 0) + bytes(4), 'DIMENSIONS'),
        ('hdr/w65536', hdr(0x01, 65536, 1) + bytes(4), 'LIMIT'),
        ('hdr/h65536', hdr(0x41, 1, 65536) + bytes(4), 'LIMIT'),
    ]
    for name, stream, want in hdr_cases:
        counts['handcraft_cases'] += 1
        pyerr = ''
        try:
            qd.decode(stream)
        except qd.DecodeError as ex:
            pyerr = ex.code
        cok, craw, cout, code = c_decode(stream)
        if cok or pyerr != want or code != want:
            errors.append({'kind': 'header-case', 'name': name, 'py': pyerr, 'c': code, 'want': want})
        else:
            hand_bad.append(name)
    # fuzz
    cases = []
    for _ in range(600):
        flag = rng.choice([0x01, 0x15, 0x41, 0x55])
        w = rng.randrange(1, 10); h = rng.randrange(1, 10)
        payload = bytes(rng.randrange(256) for _ in range(rng.randrange(0, 48)))
        if rng.random() < 0.2:
            flag = rng.randrange(256)
        cases.append(hdr(flag, w, h) + payload)
    corpus = [e['stream'] for e in encoded if len(e['stream']) <= 512]
    if not corpus:
        corpus = [e['stream'] for e in encoded]
    fuzz_count = 10500
    while len(cases) < fuzz_count:
        cases.append(mutate(rng.choice(corpus), rng))
    cases_path = WORK / 'qnc4_fuzz_cases.bin'
    with open(cases_path, 'wb') as f:
        for c in cases:
            f.write(len(c).to_bytes(4, 'little')); f.write(c)
    p = run(['decfuzz', cases_path, WORK / 'qnc4_fuzz_out.txt'])
    if p.returncode != 0:
        errors.append({'kind': 'decfuzz-run', 'stderr': p.stderr})
    lines = (WORK / 'qnc4_fuzz_out.txt').read_text().splitlines()
    if len(lines) != len(cases):
        errors.append({'kind': 'fuzz-line-count', 'cases': len(cases), 'lines': len(lines)})
    fuzz_stats = {}
    for i, c in enumerate(cases):
        counts['fuzz_cases'] += 1
        skip = False
        try:
            fmt, W, H = qd.parse_header(c)
            if qd.raw_size(fmt, W, H) > 16 * 1024 * 1024:
                skip = True
        except qd.DecodeError:
            pass
        if skip:
            counts['fuzz_skipped'] += 1
            continue
        st = {}
        try:
            pyraw = qd.decode(c, st)
            pyok = True; pyerr = ''
        except qd.DecodeError as ex:
            pyraw = None; pyok = False; pyerr = ex.code
        parts = lines[i].split() if i < len(lines) else ['?']
        if parts[1:2] == ['SKIP']:
            counts['fuzz_skipped'] += 1
            if pyok:
                errors.append({'kind': 'fuzz-skip-accepted-py', 'i': i})
            continue
        cok = parts[1:2] == ['OK']
        if pyok != cok:
            errors.append({'kind': 'fuzz-accept', 'i': i, 'py': pyok, 'pyerr': pyerr, 'c': lines[i] if i < len(lines) else None})
            continue
        if pyok:
            counts['fuzz_accept'] += 1
            if parts[2] != str(len(pyraw)) or parts[3] != fnv64(pyraw):
                errors.append({'kind': 'fuzz-hash', 'i': i})
            merge_stats(fuzz_stats, st)
        else:
            counts['fuzz_reject'] += 1
            ccode = parts[2] if len(parts) > 2 else '?'
            if pyerr != ccode:
                errors.append({'kind': 'fuzz-code', 'i': i, 'py': pyerr, 'c': ccode})
    merge_stats(stats, fuzz_stats)
    out = {
        'task': 'qnc4-spec22',
        'harness': harness_build,
        'reference': {'header': 'research/qoi-next/c99ref21_yuv/qoi_yuv.h',
                      'header_sha256': hashlib.sha256((ROOT / 'research/qoi-next/c99ref21_yuv/qoi_yuv.h').read_bytes()).hexdigest()},
        'formats': {'I420': 0, 'YUVA420P': 0, 'I422': 0, 'YUVA422P': 0},
        'counts': counts,
        'desc_flags': flag_checks,
        'handcraft_valid': hand_ok,
        'handcraft_invalid': hand_bad,
        'stats_encoded_and_fuzz': stats,
        'errors': errors,
        'ok': len(errors) == 0,
    }
    for e in encoded:
        out['formats'][e['fmt']] += 1
    (HERE / 'crosscheck_results.json').write_text(json.dumps(out, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
    print(json.dumps({'counts': counts, 'errors': errors[:12], 'ok': out['ok'],
                      'tags': sorted(stats.get('tags', {}).keys(), key=int),
                      'kinds': stats.get('yuv_kind'), 'a_sub': stats.get('a_sub')},
                     ensure_ascii=False, indent=2, default=str))
    return 0 if out['ok'] else 1


if __name__ == '__main__':
    sys.exit(main())