#!/usr/bin/env python3
"""Cross-check the independent spec decoder against streams produced by the formal C99 CLI.
Run inside WSL from anywhere after building review-rate11's optional qnref:
  wsl.exe -e python3 research/qoi-next/qnc2-spec12/crosscheck_ref.py
Raw fixtures and streams stay in /tmp/spec12/xcheck; only crosscheck_results.json is written here."""
import json, os, random, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
sys.path.insert(0, HERE)
import check_examples as ce
BIN = ROOT + '/bin/qoi-next-research/review-rate11/build/qnref'
TMP = '/tmp/spec12/xcheck'
os.makedirs(TMP, exist_ok=True)
rng = random.Random(12012)

def raw_size(fmt, w, h):
    cw, ch = (w + 1) // 2, (h + 1) // 2
    return {'rgb': 3 * w * h, 'rgba': 4 * w * h, 'i420': w * h + 2 * cw * ch, 'yuva': 2 * w * h + 2 * cw * ch}[fmt]

def gen(fmt, w, h, pat):
    n = raw_size(fmt, w, h)
    if pat == 'zero': return bytes(n)
    if pat == 'fill': return bytes([rng.randrange(256)]) * n
    if pat == 'rand': return bytes(rng.randrange(256) for _ in range(n))
    if pat == 'smallrand': return bytes(rng.randrange(4) for _ in range(n))
    cw, ch = (w + 1) // 2, (h + 1) // 2
    if fmt in ('i420', 'yuva'):
        ps = [bytes(((x * 3 + (yy % 3) * 17) % 256) if pat == 'rows' else ((x * 3 + yy * 17) % 256) for x in range(w)) for yy in range(h)]
        ps += [bytes(((x * 5 + (yy % 2) * 31) % 256) for x in range(cw)) for yy in range(ch)]
        ps += [bytes(((x * 11 + (yy % 2) * 7) % 256) for x in range(cw)) for yy in range(ch)]
        if fmt == 'yuva': ps += [bytes(((x * 13 + (yy % 3) * 3) % 256) for x in range(w)) for yy in range(h)]
        return b''.join(ps)
    out = bytearray()
    for y in range(h):
        for x in range(w):
            if pat == 'rows': p = (x * 5 + y * 3) % 256
            elif pat == 'grad': p = (x * 3 + y * 7) % 256
            elif pat == 'few': p = ((x // 3 + y // 2) % 5) * 40
            p %= 256
            if fmt == 'rgb': out += bytes((p, (p * 2 + x) % 256, (p * 3 + y) % 256))
            else: out += bytes((p, (p * 2 + x) % 256, (p * 3 + y) % 256, ((x + y) % 4) * 80 if pat == 'few' else (p * 7 + x) % 256))
    return bytes(out)

def main():
    sizes = [(1, 1), (2, 3), (3, 1), (7, 5), (8, 1), (9, 2), (15, 3), (16, 1), (17, 4), (23, 7), (24, 3), (31, 2), (32, 5), (33, 3)]
    pats = ('zero', 'fill', 'rows', 'grad', 'few', 'rand', 'smallrand')
    cases = [(fmt, w, h, pat) for fmt in ('rgb', 'rgba', 'i420', 'yuva') for (w, h) in sizes for pat in pats]
    rng.shuffle(cases)
    ok = 0; errs = []; by_fmt = {}
    for fmt, w, h, pat in cases:
        raw = gen(fmt, w, h, pat); rp = TMP + '/r.raw'; sp = TMP + '/s.qnc2'
        open(rp, 'wb').write(raw)
        p = subprocess.run([BIN, 'encode', fmt, str(w), str(h), rp, sp], capture_output=True, text=True)
        if p.returncode != 0: errs.append(['encode', fmt, w, h, pat, p.stderr.strip()]); continue
        s = open(sp, 'rb').read()
        try:
            got, bits, H = ce.decode(s)
            if got != raw: errs.append(['mismatch', fmt, w, h, pat, len(got), len(raw)])
            else: ok += 1; by_fmt[fmt] = by_fmt.get(fmt, 0) + 1
        except Exception as ex:
            errs.append(['decode', fmt, w, h, pat, repr(ex)])
    print('crosscheck cases', len(cases), 'ok', ok, 'errors', len(errs), by_fmt)
    for e in errs[:10]: print(e)
    # Targeted row/plane shortcut cases: COPY_UP (RGB/RGBA), COPY_ROW (I420),
    # REPEAT_RUN and CONST_RUN-then-CODED (YUVA).
    extras = []
    for fmt, ch in (('rgb', 3), ('rgba', 4)):
        r = bytearray()
        for x in range(16):
            p = [((x * 11 + 7) & 255), ((x * 23 + 3) & 255), ((x * 37 + 5) & 255), ((x * 13 + 9) & 255)]
            r += bytes(p[:ch])
        extras.append(('COPY_UP_' + fmt, fmt, 16, 3, bytes(r) * 3))
    w, h, cw, chh = 32, 4, 16, 2
    yy = bytes((x * 7 + 3) & 255 for x in range(w)) * 4
    uu = bytes((x * 5 + 1) & 255 for x in range(cw)) * 2
    vv = bytes((x * 9 + 2) & 255 for x in range(cw)) * 2
    extras.append(('COPY_ROW_i420', 'i420', w, h, yy + uu + vv))
    y2 = bytes((x * 13 + 7) & 255 for x in range(w)) * 3 + bytes((x * 17 + 9) & 255 for x in range(w))
    a2 = bytes((x * 19 + 4) & 255 for x in range(w)) * 2 + bytes((x * 23 + 6) & 255 for x in range(w)) * 2
    extras.append(('REPEAT_RUN_yuva', 'yuva', w, h, y2 + uu + vv + a2))
    w2, h2, cw2 = 16, 2, 8
    raw2 = bytes([5]) * w2 + bytes([5]) * w2 + bytes([7]) * cw2 + bytes([8]) * cw2 + bytes([9]) * w2 + bytes([9]) * w2
    extras.append(('CONST_THEN_CODED_yuva', 'yuva', w2, h2, raw2))
    targeted = []
    for label, fmt, w, h, raw in extras:
        rp = TMP + '/r.raw'; sp = TMP + '/s.qnc2'
        open(rp, 'wb').write(raw)
        p = subprocess.run([BIN, 'encode', fmt, str(w), str(h), rp, sp], capture_output=True, text=True)
        item = {'label': label, 'format': fmt, 'width': w, 'height': h, 'ok': False}
        if p.returncode == 0:
            s = open(sp, 'rb').read()
            try:
                got, bits, H = ce.decode(s)
                item.update({'ok': got == raw, 'bytes': len(s), 'payload_bits': bits})
            except Exception as ex:
                item['error'] = repr(ex)
        else:
            item['error'] = p.stderr.strip()
        if not item['ok']: errs.append(['targeted', label, item])
        targeted.append(item)
    print('targeted row cases', sum(1 for x in targeted if x['ok']), '/', len(targeted), targeted)
    out = {'reference': 'review-rate11/build/qnref (formal C99 whole-image API)', 'seed': 12012, 'sizes': sizes,
           'patterns': list(pats), 'cases': len(cases), 'ok': ok, 'by_format_ok': by_fmt,
           'targeted_count': len(targeted), 'targeted_ok': sum(1 for x in targeted if x['ok']), 'targeted': targeted,
           'total_checked': len(cases) + len(targeted), 'total_ok': ok + sum(1 for x in targeted if x['ok']), 'errors': errs,
           'note': 'Independent Python decoder written from QNC2-spec.md; qnref only used as encoder; raw/stream scratch in /tmp/spec12/xcheck.'}
    open(os.path.join(HERE, 'crosscheck_results.json'), 'w', encoding='utf-8').write(json.dumps(out, ensure_ascii=False, indent=2) + '\n')
    if errs: sys.exit(1)

if __name__ == '__main__': main()
