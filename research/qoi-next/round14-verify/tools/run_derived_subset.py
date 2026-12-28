#!/usr/bin/env python3
# Independent actual-material-derived raw checks for the four new profiles (subset).
import csv, hashlib, json, os, struct, subprocess, sys, zlib
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
import spec_decoder as sd
ROOT = Path('/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next')
V = ROOT / 'research/qoi-next/round14-verify'
B = ROOT / 'bin/qoi-next-research/build-verify14'
TMP = ROOT / 'bin/qoi-next-research/round14-verify/tmp_derived'

def read_csv(path, delim=','):
    with open(path, encoding='utf-8-sig', newline='') as f: return list(csv.DictReader(f, delimiter=delim))
def raw_len(fmt, w, h):
    sx, sy, alpha, rowrun = sd.GEOM[fmt]
    cw = (w + sx - 1) // sx; ch = (h + sy - 1) // sy
    if fmt == 0: return w * h * 3
    if fmt == 1: return w * h * 4
    return w * h + 2 * cw * ch + (w * h if alpha else 0)
def raw_index(suffix):
    idx = {}
    for base, dirs, files in os.walk(ROOT / 'bin/qoi-next-research/data'):
        for f in files:
            if f.endswith(suffix): idx.setdefault(f[:-len(suffix)], Path(base) / f)
    return idx
def run(cmd): return subprocess.run([str(x) for x in cmd], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, timeout=7200)
def parse_hdr(s):
    assert s[:4] == b'QNC2'; flags = s[4]; pos = 5; vals = []
    for _ in range(2):
        v = 0
        for i in range(3):
            c = s[pos]; pos += 1; v |= (c & 127) << (7 * i)
            if not (c & 128): break
        vals.append(v)
    return flags, vals[0], vals[1], pos

def main():
    TMP.mkdir(parents=True, exist_ok=True)
    rawmap = {r['item']: (ROOT / r['raw_path'], r['raw_sha256']) for r in read_csv(ROOT / 'research/qoi-next/rgba11/results/raw_inputs.csv')}
    r11 = {r['id']: r for r in read_csv(ROOT / 'research/qoi-next/round11-newdata/results/r11_items.csv')}
    r12 = {r['id']: r for r in read_csv(ROOT / 'research/qoi-next/round12-newdata/results/r12_items.csv')}
    rgb_rows = {r['id']: r for r in read_csv(ROOT / 'research/qoi-next/rgb8/results/rgb8_round8_holdout_streams.csv')}
    rgba_rows = {r['item']: r for r in read_csv(ROOT / 'research/qoi-next/copy799/actual_148.csv')}
    i420_rows = {r['id']: r for r in read_csv(ROOT / 'bin/qoi-next-research/review-rate8/i420.csv')}
    video_rows = {r['id']: r for r in read_csv(ROOT / 'research/qoi-next/yuv9/results/round9_newdata_flags7.csv')}
    yuva_rows = {r['item']: r for r in read_csv(ROOT / 'research/qoi-next/yuva11/results/comparison.csv')}
    yman = {r['id']: r for r in read_csv(ROOT / 'research/qoi-next/perf13/manifests/yuva_full119.tsv', '\t')}
    ridx_rgb = raw_index('_rgb24.raw'); ridx_i420 = raw_index('_i420.raw')
    def rgba_src(iid):
        if iid in rawmap: return rawmap[iid][0]
        if iid in r11: return ROOT / ('bin/qoi-next-research/build-round11-newdata/raw/%s/rgba32.raw' % iid)
        if iid in r12: return ROOT / ('bin/qoi-next-research/build-round12-newdata/raw/%s/rgba32.raw' % iid)
        return None
    def i420_src(iid):
        p = ridx_i420.get(iid)
        if p is None and iid.startswith('auto_cam'): p = ROOT / 'bin/qoi-next-research/data/round6/raw/auto' / (iid[len('auto_'):] + '_i420.raw')
        return p
    cases = []
    for iid in ['r8screen03', 'r8screen06', 'r8photo03', 'r8photo04']:
        r = rgb_rows[iid]; cases.append(('rgb', iid, int(r['width']), int(r['height']), ridx_rgb.get(iid)))
    for iid in ['r9a04', 'r9a05', 'r9a06', 'r9a07', 'real_icon_answer']:
        r = rgba_rows[iid]; cases.append(('rgba', iid, int(r['width']), int(r['height']), rgba_src(iid)))
    for iid in ['win02', 'r8screen03', 'r8screen06', 'win13']:
        r = i420_rows[iid]; cases.append(('i420', iid, int(r['width']), int(r['height']), i420_src(iid)))
    for iid in ['r9v00', 'r9v07', 'r9v13']:
        r = video_rows[iid]; cases.append(('i420', iid, int(r['width']), int(r['height']), i420_src(iid)))
    for iid in ['r9a04', 'r9a05', 'r9a06', 'r9a07', 'real_icon_answer']:
        r = yuva_rows[iid]; m = yman.get(iid); cases.append(('yuva', iid, int(r['width']), int(r['height']), (ROOT / m['raw_path']) if m else None))
    plan = {'rgb': ('rgb_to_i444', 6, 0x81), 'rgba': ('rgba_to_yuva444p', 7, 0x95), 'i420': ('i420_to_i422', 4, 0x41), 'yuva': ('yuva_to_yuva422p', 5, 0x55)}
    results = []; okn = 0; total = 0
    for idx, (kind, iid, w, h, src) in enumerate(cases):
        total += 1; err = None; checks = {}
        mode, fmt, wantflag = plan[kind]
        if src is None or not Path(src).exists(): err = 'source missing'
        rawp = TMP / ('d_%d.raw' % idx); sp = TMP / ('d_%d.qnc2' % idx)
        if err is None:
            p = run([B / 'myderive', mode, w, h, src, rawp])
            checks['derive'] = p.returncode == 0
            if p.returncode != 0: err = 'derive: ' + p.stderr.strip()
        if err is None:
            want = raw_len(fmt, w, h)
            checks['derived_size'] = rawp.stat().st_size == want
            if not checks['derived_size']: err = 'derived size'
        if err is None:
            p = run([B / 'myref_cand', 'rt', fmt, w, h, rawp, sp])
            checks['c_roundtrip'] = p.returncode == 0
            if p.returncode != 0: err = 'rt: ' + p.stderr.strip()
        if err is None:
            s = sp.read_bytes(); fl, sw, sh, L = parse_hdr(s)
            checks['header'] = fl == wantflag and sw == w and sh == h
            P = len(s) - L - 4
            c = zlib.crc32(s[:-4]) & 0xFFFFFFFF
            checks['crc'] = c == struct.unpack('<I', s[-4:])[0]
            checks['length'] = P > 0
            results.append({'kind': kind, 'id': iid, 'w': w, 'h': h, 'fmt': fmt, 'flags': '0x%02X' % fl, 'raw_bytes': rawp.stat().st_size, 'stream_bytes': len(s), 'stream_sha256': hashlib.sha256(s).hexdigest(), 'checks': checks})
            if rawp.stat().st_size <= 20000:
                try:
                    d = sd.decode_stream(s)
                    checks['py_decode'] = d['raw'] == rawp.read_bytes() and d['format'] == fmt and d['width'] == w and d['height'] == h
                    results[-1]['payload_bits'] = d['payload_bits']
                except Exception as ex: checks['py_decode'] = False; err = 'py decode ' + repr(ex)
        if err is None and all(checks.values()): okn += 1
        else:
            results.append({'kind': kind, 'id': iid, 'w': w, 'h': h, 'error': err, 'checks': checks})
        for p in (rawp, sp):
            if p.exists(): p.unlink()
    out = {'total': total, 'ok': okn, 'failed': total - okn, 'note': 'actual-material-derived raws with independent transforms; C roundtrip; Python decode only for derived raw <=20000 bytes', 'results': results}
    (V / 'results/derived_subset.json').write_text(json.dumps(out, indent=2) + '\n', encoding='utf-8')
    print(json.dumps({'total': total, 'ok': okn, 'failed': total - okn}))
    for r in results:
        if 'error' in r: print('FAIL', r)
    return 0 if okn == total else 1

if __name__ == '__main__':
    sys.exit(main())
