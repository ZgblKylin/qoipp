#!/usr/bin/env python3
"""Byte-equivalence + decode check for fastpath15 variants against c99ref14 (ref label)."""
import argparse, csv, ctypes, hashlib, json
from pathlib import Path
ROOT = Path(__file__).resolve().parents[4]
V = ROOT / 'bin/qoi-next-research/build-fastpath15/variants'
FMT = {'rgb': 0, 'rgba': 1, 'i420': 2, 'yuva': 3}
def load(label):
    lib = ctypes.CDLL(str(V / (label + '.so')))
    lib.p14_encode.argtypes = [ctypes.c_void_p, ctypes.c_size_t, ctypes.c_uint32, ctypes.c_uint32, ctypes.c_int, ctypes.POINTER(ctypes.c_void_p), ctypes.POINTER(ctypes.c_size_t)]
    lib.p14_encode.restype = ctypes.c_int
    lib.p14_decode.argtypes = [ctypes.c_void_p, ctypes.c_size_t, ctypes.c_uint32, ctypes.c_uint32, ctypes.c_int, ctypes.c_size_t, ctypes.POINTER(ctypes.c_void_p), ctypes.POINTER(ctypes.c_size_t)]
    lib.p14_decode.restype = ctypes.c_int
    lib.p14_free.argtypes = [ctypes.c_void_p]
    lib.p14_free.restype = None
    return lib
def enc(lib, raw, w, h, fmt):
    buf = (ctypes.c_char * len(raw)).from_buffer_copy(raw)
    out = ctypes.c_void_p(); n = ctypes.c_size_t()
    r = lib.p14_encode(ctypes.cast(buf, ctypes.c_void_p), len(raw), w, h, fmt, ctypes.byref(out), ctypes.byref(n))
    if r != 0 or not out.value: raise RuntimeError('encode r=%d' % r)
    b = ctypes.string_at(out.value, n.value)
    lib.p14_free(out)
    return b
def dec(lib, stream, w, h, fmt, expected):
    buf = (ctypes.c_char * len(stream)).from_buffer_copy(stream)
    out = ctypes.c_void_p(); n = ctypes.c_size_t()
    r = lib.p14_decode(ctypes.cast(buf, ctypes.c_void_p), len(stream), w, h, fmt, expected, ctypes.byref(out), ctypes.byref(n))
    if r != 0 or not out.value: return None
    b = ctypes.string_at(out.value, n.value)
    lib.p14_free(out)
    return b
def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--manifest', required=True)
    ap.add_argument('--layout', required=True, choices=['rgb', 'rgba', 'i420', 'yuva'])
    ap.add_argument('--labels', required=True)
    ap.add_argument('--decode-labels', default='')
    ap.add_argument('--manifest-dir', default='research/qoi-next/perf14/manifests')
    ap.add_argument('--out-csv', required=True)
    ap.add_argument('--summary-json', required=True)
    a = ap.parse_args()
    labels = a.labels.split(',')
    dlabels = a.decode_labels.split(',') if a.decode_labels else []
    libs = {k: load(k) for k in labels}
    fmt = FMT[a.layout]
    rows = list(csv.DictReader((ROOT / a.manifest_dir / (a.manifest + '.tsv')).open(), delimiter='\t'))
    stats = {k: {'items': 0, 'equal': 0, 'bytes': 0, 'decode_ok': 0, 'decode_tried': 0} for k in labels}
    outpath = Path(a.out_csv); outpath.parent.mkdir(parents=True, exist_ok=True)
    with outpath.open('w', newline='') as f:
        w = csv.writer(f); w.writerow(['id', 'label', 'raw_bytes', 'stream_bytes', 'equal_ref', 'decode_tried', 'decode_ok'])
        for r in rows:
            raw = (ROOT / r['raw_path']).read_bytes()
            ww = int(r['width']); hh = int(r['height'])
            assert len(raw) == int(r['raw_bytes'])
            refs = enc(libs['ref'], raw, ww, hh, fmt)
            for k in labels:
                s = refs if k == 'ref' else enc(libs[k], raw, ww, hh, fmt)
                eq = (s == refs)
                dt = k in dlabels; dok = ''
                if dt:
                    back = dec(libs[k], refs if k == 'ref' else s, ww, hh, fmt, len(raw))
                    dok = int(back == raw)
                    stats[k]['decode_tried'] += 1; stats[k]['decode_ok'] += dok
                stats[k]['items'] += 1; stats[k]['equal'] += int(eq); stats[k]['bytes'] += len(s)
                w.writerow([r['id'], k, len(raw), len(s), int(eq), int(dt), dok])
                if not eq: raise SystemExit('MISMATCH %s %s' % (r['id'], k))
            del refs
    out = {'manifest': a.manifest, 'layout': a.layout, 'labels': labels, 'decode_labels': dlabels, 'stats': stats, 'all_equal': all(v['equal'] == v['items'] for v in stats.values())}
    Path(a.summary_json).write_text(json.dumps(out, indent=2) + '\n')
    print(json.dumps(out))
    if not out['all_equal']: raise SystemExit(1)
    for k in dlabels:
        if stats[k]['decode_ok'] != stats[k]['decode_tried']: raise SystemExit('DECODE_FAIL ' + k)
if __name__ == '__main__': main()
