#!/usr/bin/env python3
# Extra independent actual-material Python-decoder checks for I444 and I422 (smallest RGB/I420 source).
import csv, hashlib, json, os, subprocess, sys, time
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
import spec_decoder as sd
ROOT = Path('/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next')
V = ROOT / 'research/qoi-next/round14-verify'
B = ROOT / 'bin/qoi-next-research/build-verify14'
T = ROOT / 'bin/qoi-next-research/round14-verify/extra'
T.mkdir(parents=True, exist_ok=True)
def raw_index(suffix):
    idx = {}
    for base, dirs, files in os.walk(ROOT / 'bin/qoi-next-research/data'):
        for f in files:
            if f.endswith(suffix): idx.setdefault(f[:-len(suffix)], Path(base) / f)
    return idx
def read_csv(p): return list(csv.DictReader(open(p, encoding='utf-8-sig', newline='')))
cases = [
  ('rgb', 'r8screen03', 675, 673, 'rgb_to_i444', 6, 0x81, raw_index('_rgb24.raw').get('r8screen03')),
  ('i420', 'r8screen03', 675, 673, 'i420_to_i422', 4, 0x41, raw_index('_i420.raw').get('r8screen03')),
  ('rgb', 'r8screen06', 768, 767, 'rgb_to_i444', 6, 0x81, raw_index('_rgb24.raw').get('r8screen06')),
  ('i420', 'r8screen06', 768, 767, 'i420_to_i422', 4, 0x41, raw_index('_i420.raw').get('r8screen06')),
]
out = []
for kind, iid, w, h, mode, fmt, flag, src in cases:
    rec = {'kind': kind, 'id': iid, 'w': w, 'h': h, 'fmt': fmt, 'flags': '0x%02X' % flag, 'src': str(src)}
    if src is None or not Path(src).exists(): rec['error'] = 'source missing'; out.append(rec); continue
    rawp = T / (kind + '_derive.raw'); sp = T / (kind + '_stream.qnc2')
    p = subprocess.run([str(B / 'myderive_fresh'), mode, str(w), str(h), str(src), str(rawp)], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    if p.returncode != 0: rec['error'] = 'derive rc=%d %s' % (p.returncode, p.stderr.strip()); out.append(rec); continue
    p = subprocess.run([str(B / 'myref_cand'), 'encode', str(fmt), str(w), str(h), str(rawp), str(sp)], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    if p.returncode != 0: rec['error'] = 'encode rc=%d %s' % (p.returncode, p.stderr.strip()); out.append(rec); continue
    s = sp.read_bytes(); rec['stream_bytes'] = len(s); rec['stream_sha256'] = hashlib.sha256(s).hexdigest()
    t0 = time.time()
    try:
        d = sd.decode_stream(s)
        rec['py_decode'] = (d['raw'] == rawp.read_bytes() and d['format'] == fmt and d['width'] == w and d['height'] == h)
        rec['payload_bits'] = d['payload_bits']
    except Exception as ex:
        rec['py_decode'] = False; rec['error'] = 'decode ' + repr(ex)
    rec['py_decode_seconds'] = round(time.time() - t0, 2)
    rawp.unlink(missing_ok=True); sp.unlink(missing_ok=True)
    out.append(rec)
doc = {'cases': out, 'ok': sum(1 for r in out if r.get('py_decode')), 'total': len(out)}
(V / 'results/derived_pydecode_extra.json').write_text(json.dumps(doc, indent=2) + '\n', encoding='utf-8')
print(json.dumps(doc, indent=2))
sys.exit(0 if doc['ok'] == doc['total'] else 1)
