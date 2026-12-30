#!/usr/bin/env python3
"""QP spec21 independent-decoder cross-check against c99ref21_core (reference C).

Run from the worktree root in WSL:
  python3 -B research/qoi-next/qp-spec21/crosscheck_qp.py
Build the harness first (see REPORT.md). Writes crosscheck_results.json.
"""
import hashlib
import json
import os
import random
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = Path("/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next")
BUILD = ROOT / 'bin/qoi-next-research/build-verify21/spec21'
HARNESS = BUILD / 'qp_harness'
WORK = BUILD / 'qp_work'
sys.path.insert(0, str(HERE))
import qp_decode as qd

MODES = {'rgb3': (0, 3), 'rgb4': (0, 4), 'i444': (1, 3), 'yuva444p': (1, 4)}
MODE_NAME = {0: {3: 'RGB24', 4: 'RGBA32'}, 1: {3: 'I444', 4: 'YUVA444P'}}


def fnv64(b):
    h = 0xcbf29ce484222325
    for x in b:
        h ^= x
        h = (h * 0x100000001b3) & 0xFFFFFFFFFFFFFFFF
    return '%016x' % h


def run(args):
    return subprocess.run([str(HARNESS)] + [str(a) for a in args], capture_output=True, text=True)


def encode(mode, w, h, raw):
    rp = WORK / 'enc.raw'
    sp = WORK / 'enc.qp'
    rp.write_bytes(raw)
    if sp.exists():
        sp.unlink()
    p = run(['enc', mode, w, h, rp, sp])
    out = (p.stdout or '').strip()
    if not out.startswith('OK '):
        return None, out or p.stderr.strip()
    return sp.read_bytes(), out


def c_decode(stream, tag='dec'):
    sp = WORK / 'dec.qp'
    op = WORK / 'dec.raw'
    sp.write_bytes(stream)
    if op.exists():
        op.unlink()
    p = run(['dec', sp, op])
    out = (p.stdout or '').strip()
    if out.startswith('OK '):
        return True, op.read_bytes(), out
    return False, None, out or p.stderr.strip()


def c_view_encode(layout, model, ch, w, h, raw):
    rp = WORK / 'v.raw'
    sp = WORK / 'v.qp'
    rp.write_bytes(raw)
    if sp.exists(): sp.unlink()
    p = run(['venc', layout, model, ch, w, h, rp, sp])
    out = (p.stdout or '').strip()
    if not out.startswith('OK '):
        return None, out or p.stderr.strip()
    return sp.read_bytes(), out


def c_view_decode(layout, stream):
    sp = WORK / 'vd.qp'
    op = WORK / 'vd.raw'
    sp.write_bytes(stream)
    if op.exists(): op.unlink()
    p = run(['vdec', layout, sp, op])
    out = (p.stdout or '').strip()
    if not out.startswith('OK '):
        return False, None, out or p.stderr.strip(), False
    return True, op.read_bytes(), out, 'pad=1' in out


def gen_packed(w, h, ch, pat, rng):
    n = w * h * ch
    if pat == 'rand':
        return bytes(rng.randrange(256) for _ in range(n))
    if pat == 'small':
        return bytes(rng.randrange(8) for _ in range(n))
    buf = bytearray(n)
    for y in range(h):
        for x in range(w):
            i = (y * w + x) * ch
            if pat == 'flat':
                px = (200, 100, 50, 255)[:ch]
            elif pat == 'ramp':
                px = ((x * 3 + y * 5) & 255, (x * 7 + y * 2) & 255, (x + y * 11) & 255, (x * 5 + y * 3) & 255)[:ch]
            elif pat == 'rowconst':
                px = (y * 37 & 255, y * 11 & 255, y * 5 & 255, 200 if y % 2 else 40)[:ch]
            elif pat == 'upsame':
                px = ((x * 13) & 255, 80, 200, (x * 7) & 255)[:ch]
            elif pat == 'hidden':
                px = (rng.randrange(256), rng.randrange(256), rng.randrange(256), 0)[:ch]
            elif pat == 'sparse':
                b = (x * 3 + y * 5) % 11 == 0
                px = tuple(rng.randrange(256) for _ in range(ch)) if b else ((y * 3) & 255, 10, 20, 255)[:ch]
            else:
                raise ValueError(pat)
            buf[i:i + ch] = bytes(px)
    return bytes(buf)


def gen_planar(w, h, ch, pat, rng):
    total = w * h
    planes = []
    for k in range(ch):
        if ch == 4 and k == 3 and pat == 'hidden':
            planes.append(bytes(total))
            continue
        p = bytearray(total)
        for y in range(h):
            for x in range(w):
                i = y * w + x
                if pat == 'rand':
                    v = rng.randrange(256)
                elif pat == 'small':
                    v = rng.randrange(8)
                elif pat == 'flat':
                    v = (0, 128, 128, 255)[k]
                elif pat == 'ramp':
                    v = (x * 5 + y * 3 + k * 41) & 255
                elif pat == 'rowconst':
                    v = ((y * 17 + k * 23) if k < 3 else (y * 9 + k * 5)) & 255
                elif pat == 'upsame':
                    v = (x * 7 + k * 31) & 255
                elif pat == 'sparse':
                    v = rng.randrange(256) if ((x * 3 + y * 5 + k) % 13 == 0) else ((x + y + k * 17) & 255)
                elif pat == 'hidden':
                    v = rng.randrange(256)
                else:
                    raise ValueError(pat)
                p[i] = v
        planes.append(bytes(p))
    return b''.join(planes)


def gen_raw(mode, w, h, pat, rng):
    model, ch = MODES[mode]
    if model == 0:
        return gen_packed(w, h, ch, pat, rng)
    return gen_planar(w, h, ch, pat, rng)


def header_bytes(ch, model, w, h):
    return b'QP' + bytes([ch, model]) + w.to_bytes(4, 'little') + h.to_bytes(4, 'little')


def raw_from_pixels(pxs, ch, model, w, h):
    total = w * h
    if model == 0:
        out = bytearray(total * ch)
        for i, px in enumerate(pxs):
            out[i * ch] = px & 255
            out[i * ch + 1] = (px >> 8) & 255
            out[i * ch + 2] = (px >> 16) & 255
            if ch == 4:
                out[i * ch + 3] = (px >> 24) & 255
        return bytes(out)
    out = bytearray(total * ch)
    for k in range(ch):
        for i, px in enumerate(pxs):
            out[k * total + i] = (px >> (8 * k)) & 255
    return bytes(out)


def craft_cases():
    cases = []
    h = qd.qhash
    INIT0, INIT1 = 0xFF000000, 0xFF808000
    slot0, slot1 = h(INIT0), h(INIT1)

    def add(name, model, ch, w, hh, payload, expect_ok, expect=None, note=''):
        cases.append({'name': name, 'stream': header_bytes(ch, model, w, hh) + payload,
                      'expect_ok': expect_ok, 'expect': expect, 'note': note})

    # --- valid op vectors (RGB model, 3 ch) ---
    add('index/init-rgb3', 0, 3, 1, 1, bytes([slot0]), True, bytes([0, 0, 0]))
    add('diff/rgb3', 0, 3, 1, 1, bytes([0x63]), True, bytes([1, 255, 2]))
    add('luma/rgb3', 0, 3, 1, 1, bytes([0xA1, 0xA5]), True, bytes([3, 1, 254]))
    v = (59 << 12) | (47 << 6) | 57
    add('wide/rgb3', 0, 3, 1, 1, bytes([0xF0 | (v >> 16), (v >> 8) & 255, v & 255]), True,
        bytes([10, 251, 20]))
    add('run/short', 0, 3, 3, 1, bytes([slot0, 0xC1]), True, bytes(9))
    add('run/long', 0, 3, 33, 1, bytes([slot0, 0xDF, 0x00]), True, bytes(99))
    add('uprun/short', 0, 3, 2, 2, bytes([slot0, 0x6A, 0xE1]), True,
        bytes([0, 0, 0, 1, 1, 1, 0, 0, 0, 1, 1, 1]))
    add('uprun/long', 0, 3, 16, 2, bytes([slot0] + [slot0] * 15 + [0xEF, 0x00]), True, bytes(96))
    # LUMA_A: dG=0,dR=1,dB=-1,A=7 -> q=8,t1=5,t2=3; v=(8<<6)|(5<<3)|3=555
    v = (8 << 6) | (5 << 3) | 3
    add('luma_a/rgba', 0, 4, 1, 1, bytes([0xF8 | (v >> 8), v & 255, 7]), True,
        bytes([1, 0, 255, 7]))
    add('op_a/rgba', 0, 4, 1, 1, bytes([0xFC, 9]), True, bytes([0, 0, 0, 9]))
    add('rgb/op-rgb3', 0, 3, 1, 1, bytes([0xFE, 0x10, 0x20, 0x30]), True, bytes([0x10, 0x20, 0x30]))
    add('rgba/op-rgba', 0, 4, 1, 1, bytes([0xFF, 1, 2, 3, 4]), True, bytes([1, 2, 3, 4]))
    # two-row AVG predictor: row0 = rgb ops (10,20,30),(30,40,50); row1 diff from avg
    add('predictor/avg', 0, 3, 2, 2,
        bytes([0xFE, 10, 20, 30, 0xFE, 30, 40, 50, 0x7F, 0x40]), True,
        bytes([10, 20, 30, 30, 40, 50, 22, 32, 42, 25, 35, 45]))
    # --- YUV model ---
    add('index/init-yuv3', 1, 3, 1, 1, bytes([slot1]), True, bytes([0, 128, 128]))
    add('diff/yuv3', 1, 3, 1, 1, bytes([0x63]), True, bytes([1, 127, 130]))
    add('luma/yuv3', 1, 3, 1, 1, bytes([0xA1, 0x7A]), True, bytes([1, 127, 130]))
    v = (59 << 12) | (42 << 6) | 52
    add('wide/yuv3', 1, 3, 1, 1, bytes([0xF0 | (v >> 16), (v >> 8) & 255, v & 255]), True,
        bytes([251, 138, 148]))
    v = (9 << 6) | (3 << 3) | 6
    add('luma_a/yuva444p', 1, 4, 1, 1, bytes([0xF8 | (v >> 8), v & 255, 9]), True,
        bytes([1, 127, 130, 9]))
    add('index/zero-slot-yuv3', 1, 3, 1, 1, bytes([5]), True, bytes([0, 0, 0]))
    # --- invalid cases ---
    add('invalid/empty-payload', 0, 3, 1, 1, b'', False)
    add('invalid/truncated-luma', 0, 3, 1, 1, bytes([0x80]), False)
    add('invalid/truncated-wide', 0, 3, 1, 1, bytes([0xF0, 0]), False)
    add('invalid/truncated-luma_a', 0, 4, 1, 1, bytes([0xFA, 0]), False)
    add('invalid/truncated-rgb', 0, 3, 1, 1, bytes([0xFE, 1]), False)
    add('invalid/truncated-rgba', 0, 4, 1, 1, bytes([0xFF, 1, 2]), False)
    add('invalid/truncated-run-long', 0, 3, 1, 1, bytes([slot0, 0xDF]), False)
    add('invalid/truncated-uprun-long', 0, 3, 1, 2, bytes([slot0, 0xEF]), False)
    add('invalid/trailing', 0, 3, 1, 1, bytes([slot0, 0x00]), False)
    add('invalid/reserved-fd', 0, 3, 1, 1, bytes([0xFD]), False)
    add('invalid/luma_a-in-3ch', 0, 3, 1, 1, bytes([0xFA, 0x00, 0x01]), False)
    add('invalid/op_a-in-3ch', 0, 3, 1, 1, bytes([0xFC, 0x01]), False)
    add('invalid/rgba-in-3ch', 0, 3, 1, 1, bytes([0xFF, 1, 2, 3, 4]), False)
    add('invalid/uprun-first-row', 0, 3, 1, 1, bytes([0xE0]), False)
    add('invalid/uprun-cross-row', 0, 3, 2, 2, bytes([slot0, slot0, slot0, 0xE1]), False)
    add('invalid/uprun-cross-row-long', 0, 3, 2, 2, bytes([slot0, slot0, 0xEF, 0x00]), False)
    add('invalid/run-past-end', 0, 3, 1, 1, bytes([slot0, 0xC1]), False)
    add('invalid/run-past-end-long', 0, 3, 2, 1, bytes([slot0, 0xDF, 0x00]), False)
    add('invalid/uprun-at-last-row-x1', 0, 3, 2, 2,
        bytes([slot0, slot0, slot0, 0xE1]), False)
    bad = [
        ('invalid/header-short', b'QP\x03\x00\x01\x00\x00\x00', False),
        ('invalid/magic', b'QO' + bytes([3, 0]) + (1).to_bytes(4, 'little') * 2, False),
        ('invalid/channels', header_bytes(2, 0, 1, 1) + bytes([0]), False),
        ('invalid/model2', header_bytes(3, 2, 1, 1) + bytes([0]), False),
        ('invalid/model3-strip64', header_bytes(3, 3, 1, 1) + bytes([0]), False),
        ('invalid/w0', header_bytes(3, 0, 0, 1) + bytes([0]), False),
        ('invalid/h0', header_bytes(3, 0, 1, 0) + bytes([0]), False),
        ('invalid/large-product', header_bytes(3, 0, 20000, 20001) + bytes([0]), False),
    ]
    for name, stream, ok in bad:
        cases.append({'name': name, 'stream': stream, 'expect_ok': ok, 'expect': None, 'note': ''})
    return cases


def mutate(base, rng, allow_header=True):
    b = bytearray(base)
    op = rng.randrange(8)
    if op == 0:  # truncate
        if len(b) <= 1:
            return bytes(b)
        return bytes(b[:rng.randrange(1, len(b))])
    if op == 1:  # append
        return bytes(b) + bytes(rng.randrange(256) for _ in range(rng.randrange(1, 4)))
    if op == 2:  # delete range
        if len(b) <= 2:
            return bytes(b)
        i = rng.randrange(len(b)); j = min(len(b), i + rng.randrange(1, 4))
        return bytes(b[:i] + b[j:])
    if op == 3:  # flip bits
        for _ in range(rng.randrange(1, 5)):
            if b:
                i = rng.randrange(len(b))
                b[i] ^= 1 << rng.randrange(8)
        return bytes(b)
    if op == 4:  # set random byte
        for _ in range(rng.randrange(1, 4)):
            if b:
                b[rng.randrange(len(b))] = rng.randrange(256)
        return bytes(b)
    if op == 5:  # insert random bytes
        i = rng.randrange(len(b) + 1)
        return bytes(b[:i]) + bytes(rng.randrange(256) for _ in range(rng.randrange(1, 4))) + bytes(b[i:])
    if op == 6:  # duplicate slice
        if len(b) <= 2:
            return bytes(b)
        i = rng.randrange(len(b)); j = min(len(b), i + rng.randrange(1, 8))
        return bytes(b[:j] + b[i:j] + b[j:])
    # random payload preserving header or fully random
    if allow_header and len(b) >= 12 and rng.random() < 0.7:
        hdr = bytes(b[:12])
        return hdr + bytes(rng.randrange(256) for _ in range(rng.randrange(0, 24)))
    return bytes(rng.randrange(256) for _ in range(rng.randrange(0, 40)))


def main():
    WORK.mkdir(parents=True, exist_ok=True)
    rng = random.Random(20261230)
    errors = []
    counts = {'encode_cases': 0, 'decode_ok': 0, 'roundtrip_ok': 0, 'view_encode_cases': 0,
              'view_decode_cases': 0, 'view_pad_ok': 0, 'handcraft_ok': 0, 'handcraft_cases': 0,
              'fuzz_cases': 0, 'fuzz_skipped': 0, 'fuzz_accept': 0, 'fuzz_reject': 0}
    ops = {}
    streams = []
    sizes = [(1, 1), (2, 1), (1, 2), (2, 2), (3, 3), (7, 5), (16, 4), (17, 3), (31, 2), (32, 2), (33, 5), (64, 16)]
    patterns = ['rand', 'small', 'flat', 'ramp', 'rowconst', 'upsame', 'hidden', 'sparse']
    encoded = []
    for mode in ['rgb3', 'rgb4', 'i444', 'yuva444p']:
        model, ch = MODES[mode]
        for (w, hh) in sizes:
            for pat in patterns:
                raw = gen_raw(mode, w, hh, pat, rng)
                stream, out = encode(mode, w, hh, raw)
                counts['encode_cases'] += 1
                if stream is None:
                    errors.append({'kind': 'encode', 'mode': mode, 'w': w, 'h': hh, 'pat': pat, 'out': out})
                    continue
                if stream[:4] != b'QP' + bytes([ch, model]) or stream[4:12] != w.to_bytes(4, 'little') + hh.to_bytes(4, 'little'):
                    errors.append({'kind': 'header', 'mode': mode, 'w': w, 'h': hh, 'pat': pat})
                try:
                    pyraw = qd.decode(stream, None)
                except qd.DecodeError as ex:
                    errors.append({'kind': 'py-decode', 'mode': mode, 'w': w, 'h': hh, 'pat': pat, 'err': ex.code})
                    continue
                if pyraw != raw:
                    errors.append({'kind': 'py-mismatch', 'mode': mode, 'w': w, 'h': hh, 'pat': pat})
                ok, craw, cout = c_decode(stream)
                if not ok or craw != raw:
                    errors.append({'kind': 'c-roundtrip', 'mode': mode, 'w': w, 'h': hh, 'pat': pat, 'out': cout})
                if ok and craw == raw:
                    counts['roundtrip_ok'] += 1
                counts['decode_ok'] += 1
                st = { }
                qd.decode(stream, st)
                for k, v in st.get('ops', {}).items():
                    ops[k] = ops.get(k, 0) + v
                encoded.append({'mode': mode, 'model': model, 'ch': ch, 'w': w, 'h': hh, 'pat': pat,
                                'raw': raw, 'stream': stream})
                streams.append(stream)
    # view/layout cross-checks on a deterministic subset
    view_subset = [e for e in encoded if e['w'] * e['h'] <= 1024][::5]
    for e in view_subset:
        for layout in range(5):
            counts['view_encode_cases'] += 1
            vs, vout = c_view_encode(layout, e['model'], e['ch'], e['w'], e['h'], e['raw'])
            if vs is None:
                errors.append({'kind': 'view-encode', 'layout': layout, 'mode': e['mode'], 'w': e['w'], 'h': e['h'], 'out': vout})
                continue
            if vs != e['stream']:
                errors.append({'kind': 'view-stream-diff', 'layout': layout, 'mode': e['mode'], 'w': e['w'], 'h': e['h'], 'pat': e['pat']})
            try:
                pyraw = qd.decode(vs)
            except qd.DecodeError as ex:
                errors.append({'kind': 'view-py-decode', 'layout': layout, 'mode': e['mode'], 'err': ex.code})
                pyraw = None
            if pyraw is not None and pyraw != e['raw']:
                errors.append({'kind': 'view-py-mismatch', 'layout': layout, 'mode': e['mode']})
            ok, raw2, out2, pad = c_view_decode(layout, e['stream'])
            counts['view_decode_cases'] += 1
            if not ok:
                errors.append({'kind': 'view-decode', 'layout': layout, 'mode': e['mode'], 'out': out2})
            else:
                if raw2 != e['raw']:
                    errors.append({'kind': 'view-decode-mismatch', 'layout': layout, 'mode': e['mode']})
                if pad:
                    counts['view_pad_ok'] += 1
                else:
                    errors.append({'kind': 'view-padding-touched', 'layout': layout, 'mode': e['mode']})
    # hand-crafted vectors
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
        cok, craw, cout = c_decode(c['stream'])
        if pyok != cok:
            errors.append({'kind': 'handcraft-accept', 'name': c['name'], 'py': pyok, 'c': cok, 'pyerr': pyerr, 'cout': cout})
        elif pyok and c['expect'] is not None:
            if pyraw != c['expect'] or craw != c['expect']:
                errors.append({'kind': 'handcraft-value', 'name': c['name'], 'py': pyraw.hex(), 'c': craw.hex() if craw else None, 'want': c['expect'].hex()})
            else:
                counts['handcraft_ok'] += 1
        elif not pyok and c['expect_ok']:
            errors.append({'kind': 'handcraft-unexpected-reject', 'name': c['name'], 'pyerr': pyerr, 'cout': cout})
        elif pyok and not c['expect_ok']:
            errors.append({'kind': 'handcraft-unexpected-accept', 'name': c['name']})
        if pyok and (c['expect_ok'] if c['expect'] is not None else True):
            hand_ok.append(c['name'])
        if not pyok and not c['expect_ok']:
            hand_bad.append(c['name'])
    # fuzz corpus + fuzz cases
    fuzz_errors = []
    fuzz_count = 10500
    corpus = [e['stream'] for e in encoded if len(e['stream']) <= 512]
    if not corpus:
        corpus = [e['stream'] for e in encoded]
    cases = []
    # 500 pure random streams with valid small headers (varied model/ch/w/h)
    for _ in range(500):
        model = rng.randrange(2); ch = rng.choice([3, 4])
        w = rng.randrange(1, 9); hh = rng.randrange(1, 9)
        payload = bytes(rng.randrange(256) for _ in range(rng.randrange(0, 32)))
        cases.append(header_bytes(ch, model, w, hh) + payload)
    while len(cases) < fuzz_count:
        base = rng.choice(corpus)
        cases.append(mutate(base, rng))
    cases_path = WORK / 'qp_fuzz_cases.bin'
    with open(cases_path, 'wb') as f:
        for c in cases:
            f.write(len(c).to_bytes(4, 'little')); f.write(c)
    for name in ['decfuzz', 'vfuzz']:
        pass
    p = run(['decfuzz', cases_path, WORK / 'qp_fuzz_dec.txt'])
    if p.returncode != 0:
        errors.append({'kind': 'decfuzz-run', 'stderr': p.stderr})
    p = run(['vfuzz', 0, cases_path, WORK / 'qp_fuzz_v0.txt'])
    p = run(['vfuzz', 1, cases_path, WORK / 'qp_fuzz_v1.txt'])
    dec_lines = (WORK / 'qp_fuzz_dec.txt').read_text().splitlines()
    v0_lines = (WORK / 'qp_fuzz_v0.txt').read_text().splitlines()
    v1_lines = (WORK / 'qp_fuzz_v1.txt').read_text().splitlines()
    if not (len(dec_lines) == len(v0_lines) == len(v1_lines) == len(cases)):
        errors.append({'kind': 'fuzz-line-count', 'cases': len(cases), 'dec': len(dec_lines), 'v0': len(v0_lines), 'v1': len(v1_lines)})
    for i, c in enumerate(cases):
        counts['fuzz_cases'] += 1
        # mirror the oversized-skip rule of the C harness
        skip = False
        try:
            model, ch, W, H = qd.parse_header(c)
            if W * H * ch > 64 * 1024 * 1024:
                skip = True
        except qd.DecodeError:
            pass
        if skip:
            counts['fuzz_skipped'] += 1
            continue
        try:
            pyraw = qd.decode(c)
            pyok = True; pyerr = ''
        except qd.DecodeError as ex:
            pyraw = None; pyok = False; pyerr = ex.code
        if pyok:
            counts['fuzz_accept'] += 1
        else:
            counts['fuzz_reject'] += 1
        parts = dec_lines[i].split() if i < len(dec_lines) else ['?']
        cok = len(parts) >= 2 and parts[1] == 'OK'
        if parts[1:2] == ['SKIP']:
            counts['fuzz_skipped'] += 1
            continue
        if pyok != cok:
            errors.append({'kind': 'fuzz-accept', 'i': i, 'py': pyok, 'pyerr': pyerr, 'c': dec_lines[i] if i < len(dec_lines) else None})
            continue
        if pyok:
            if parts[2] != str(len(pyraw)) or parts[3] != fnv64(pyraw):
                errors.append({'kind': 'fuzz-hash', 'i': i})
            for name, lines in (('v0', v0_lines), ('v1', v1_lines)):
                vp = lines[i].split() if i < len(lines) else ['?']
                if vp[1:2] != ['OK'] or vp[2] != str(len(pyraw)) or vp[3] != fnv64(pyraw):
                    errors.append({'kind': 'fuzz-view-' + name, 'i': i, 'line': lines[i] if i < len(lines) else None})
        else:
            for name, lines in (('v0', v0_lines), ('v1', v1_lines)):
                vp = lines[i].split() if i < len(lines) else ['?']
                if vp[1:2] != ['ERR']:
                    errors.append({'kind': 'fuzz-view-' + name, 'i': i, 'line': lines[i] if i < len(lines) else None})
    # best-effort op stats for fuzz accepted streams
    for c in cases[:0]:
        pass
    out = {
        'task': 'qp-spec21',
        'reference': {'header': 'research/qoi-next/c99ref21_core/qoi_unified.h',
                      'header_sha256': hashlib.sha256((ROOT / 'research/qoi-next/c99ref21_core/qoi_unified.h').read_bytes()).hexdigest(),
                      'core_sha256': hashlib.sha256((ROOT / 'research/qoi-next/c99ref21_core/qoi_unified_core.h').read_bytes()).hexdigest()},
        'models': {'RGB24': 0, 'RGBA32': 0, 'I444': 0, 'YUVA444P': 0},
        'counts': counts,
        'op_coverage_encoded': ops,
        'handcraft_valid': hand_ok,
        'handcraft_invalid': hand_bad,
        'errors': errors,
        'ok': len(errors) == 0,
    }
    for e in encoded:
        out['models'][MODE_NAME[e['model']][e['ch']]] += 1
    (Path('/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/round21-verify/spec21_qp_results.json')).write_text(json.dumps(out, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
    print(json.dumps({'counts': counts, 'op_coverage_encoded': ops, 'errors': errors[:10], 'ok': out['ok']},
                     ensure_ascii=False, indent=2))
    return 0 if out['ok'] else 1


if __name__ == '__main__':
    sys.exit(main())