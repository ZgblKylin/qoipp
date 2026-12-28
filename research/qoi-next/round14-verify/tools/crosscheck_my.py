#!/usr/bin/env python3
# Independent C-encoder <-> spec-decoder cross-check for all 8 profiles.
import json, subprocess, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
import spec_decoder as sd
ROOT = Path('/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next')
V = ROOT / 'research/qoi-next/round14-verify'
B = ROOT / 'bin/qoi-next-research/build-verify14'
TMP = ROOT / 'bin/qoi-next-research/round14-verify/tmp_cross'
FMT_FLAGS = [0x00, 0x24, 0x01, 0x15, 0x41, 0x55, 0x81, 0x95]
NAMES = ['rgb','rgba','i420','yuva420p','i422','yuva422p','i444','yuva444p']

def raw_len(fmt, w, h):
    sx, sy, alpha, rowrun = sd.GEOM[fmt]
    cw = (w + sx - 1) // sx; ch = (h + sy - 1) // sy
    if fmt == 0: return w * h * 3
    if fmt == 1: return w * h * 4
    return w * h + 2 * cw * ch + (w * h if alpha else 0)

def planes(fmt, w, h):
    sx, sy, alpha, rowrun = sd.GEOM[fmt]
    cw = (w + sx - 1) // sx; ch = (h + sy - 1) // sy
    if fmt == 0: return [(w*3, h)]
    if fmt == 1: return [(w*4, h)]
    out = [(w, h), (cw, ch), (cw, ch)]
    if alpha: out.append((w, h))
    return out

class Rng:
    def __init__(self, seed): self.x = (seed * 2654435761) & 0xFFFFFFFF or 1
    def next(self):
        x = self.x; x ^= (x << 13) & 0xFFFFFFFF; x ^= x >> 17; x ^= (x << 5) & 0xFFFFFFFF; self.x = x & 0xFFFFFFFF; return self.x

def gen_raw(fmt, w, h, pat, seed):
    out = bytearray()
    for pi, (pw, ph) in enumerate(planes(fmt, w, h)):
        rows = []
        for y in range(ph):
            if pat == 'rowrep' and y >= 3 and y % 3 != 0:
                rows.append(rows[y % 3]); continue
            row = bytearray()
            for x in range(pw):
                idx = y * pw + x
                if pat == 'zero': v = 0
                elif pat == 'fill': v = 0xA5
                elif pat == 'rows': v = (y * 37 + pi * 11) & 255
                elif pat == 'grad': v = (x * 3 + y * 5 + pi * 53 + 7) & 255
                elif pat == 'few': v = [0, 1, 2, 3, 127, 128, 255][(idx + pi) % 7]
                elif pat in ('rand', 'smallrand', 'rowrep'):
                    r = Rng(seed + pi * 7919 + y * 131 + x * 17 + (y % 3) * 3).next()
                    v = (r & 3) if pat == 'smallrand' else ((r >> 8) & 255)
                else: v = 0
                row.append(v)
            rows.append(row)
        for row in rows: out.extend(row)
    return bytes(out)

def main():
    TMP.mkdir(parents=True, exist_ok=True)
    sizes = [(1,1),(2,1),(1,2),(2,3),(3,1),(7,5),(8,1),(9,2),(15,3),(16,1),(17,4),(23,7),(24,3),(31,2),(32,5),(33,3),(64,1)]
    pats = ['zero','fill','rows','grad','few','rand','smallrand','rowrep']
    ok = 0; total = 0; fails = []
    by_fmt = {n: [0, 0] for n in NAMES}
    for fmt in range(8):
        for (w, h) in sizes:
            for pi, pat in enumerate(pats):
                total += 1; by_fmt[NAMES[fmt]][1] += 1
                raw = gen_raw(fmt, w, h, pat, fmt * 4099 + w * 97 + h * 13 + pi)
                rp = TMP / 'in.raw'; sp = TMP / 'out.qnc2'
                rp.write_bytes(raw)
                p = subprocess.run([str(B / 'myref_cand'), 'encode', str(fmt), str(w), str(h), str(rp), str(sp)], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
                err = None; checks = []
                if p.returncode != 0: err = 'encode: ' + p.stderr.strip()
                else:
                    s = sp.read_bytes()
                    try:
                        if s[:4] != b'QNC2' or s[4] != FMT_FLAGS[fmt]: err = 'header flags'
                        d = sd.decode_stream(s)
                        checks.append(('raw', d['raw'] == raw)); checks.append(('fmt', d['format'] == fmt))
                        checks.append(('dims', d['width'] == w and d['height'] == h))
                        checks.append(('dflags', d['flags'] == (1 if fmt in (3,5,7) else 0)))
                        checks.append(('rawlen', len(d['raw']) == raw_len(fmt, w, h)))
                        if not all(v for _, v in checks): err = 'mismatch ' + str([k for k, v in checks if not v])
                    except Exception as ex: err = 'decode ' + repr(ex)
                if err is None: ok += 1; by_fmt[NAMES[fmt]][0] += 1
                else:
                    fails.append({'fmt': NAMES[fmt], 'w': w, 'h': h, 'pat': pat, 'error': err})
                    if len(fails) <= 10: print('FAIL', fails[-1], flush=True)
    for f in TMP.glob('*'):
        if f.is_file(): f.unlink()
    out = {'total': total, 'ok': ok, 'failed': total - ok, 'by_format': {k: {'ok': v[0], 'total': v[1]} for k, v in by_fmt.items()}, 'failures': fails[:50]}
    (V / 'results/crosscheck_my.json').write_text(json.dumps(out, indent=2) + '\n', encoding='utf-8')
    print(json.dumps({k: out[k] for k in ('total','ok','failed','by_format')}, indent=2))
    return 0 if ok == total else 1

if __name__ == '__main__':
    sys.exit(main())
