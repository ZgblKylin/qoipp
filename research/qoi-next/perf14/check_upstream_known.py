#!/usr/bin/env python3
"""Cross-check upstream/QOY/merged probe streams on r12n00 against recorded perf13/copy799 hashes and QOY core/e2e equality."""
import ctypes, csv, hashlib, json, sys
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
P = ROOT / 'research/qoi-next/perf14'
B = ROOT / 'bin/qoi-next-research/build-perf14'
RES = P / 'results'
FMT = {'rgb': 0, 'rgba': 1, 'i420': 2, 'yuva': 3}
def rows(path, delimiter=','):
    with open(path, encoding='utf-8-sig', newline='') as f: return list(csv.DictReader(f, delimiter=delimiter))
def load(name):
    lib = ctypes.CDLL(str(B / 'plugins' / (name + '.so')))
    lib.p14_encode.argtypes = [ctypes.c_void_p, ctypes.c_size_t, ctypes.c_uint32, ctypes.c_uint32, ctypes.c_int,
                               ctypes.POINTER(ctypes.c_void_p), ctypes.POINTER(ctypes.c_size_t)]
    lib.p14_encode.restype = ctypes.c_int
    lib.p14_free.argtypes = [ctypes.c_void_p]
    if hasattr(lib, 'p14_prepare'):
        lib.p14_prepare.argtypes = [ctypes.c_void_p, ctypes.c_size_t, ctypes.c_uint32, ctypes.c_uint32, ctypes.c_int,
                                   ctypes.POINTER(ctypes.c_void_p), ctypes.POINTER(ctypes.c_size_t)]
        lib.p14_prepare.restype = ctypes.c_int
    return lib
def prepare(lib, raw, w, h, fmt):
    buf = ctypes.create_string_buffer(raw, len(raw)); out = ctypes.c_void_p(); n = ctypes.c_size_t(0)
    r = lib.p14_prepare(buf, len(raw), w, h, fmt, ctypes.byref(out), ctypes.byref(n))
    if r != 0 or not out.value: raise RuntimeError(f'prepare failed r={r}')
    data = ctypes.string_at(out.value, n.value); lib.p14_free(out)
    return data
def enc(lib, raw, w, h, fmt):
    buf = ctypes.create_string_buffer(raw, len(raw)); out = ctypes.c_void_p(); n = ctypes.c_size_t(0)
    r = lib.p14_encode(buf, len(raw), w, h, fmt, ctypes.byref(out), ctypes.byref(n))
    if r != 0 or not out.value: raise RuntimeError(f'encode failed r={r}')
    data = ctypes.string_at(out.value, n.value); lib.p14_free(out)
    return data
def item(manifest, iid):
    for r in rows(P / 'manifests' / manifest, '\t'):
        if r['id'] == iid: return (ROOT / r['raw_path']).read_bytes(), int(r['width']), int(r['height'])
    raise KeyError(iid)
def main():
    libs = {n: load(n) for n in ('qoi_c', 'qoy_core', 'qoy_e2e', 'qn_merged', 'qn_base')}
    expected = json.loads((RES / 'expected_full.json').read_text(encoding='utf-8'))
    out = []; failures = []
    def row(layout, label, data, raw_len, expected_bytes=None, expected_sha=None):
        sha = hashlib.sha256(data).hexdigest()
        ok = True
        if expected_bytes is not None: ok = ok and (len(data) == expected_bytes)
        if expected_sha is not None: ok = ok and (sha == expected_sha)
        rec = {'layout': layout, 'label': label, 'items': 1, 'raw_bytes': raw_len, 'stream_bytes': len(data),
               'stream_sha256': sha, 'expected_bytes': expected_bytes or '', 'expected_sha256': expected_sha or '', 'match': int(ok)}
        out.append(rec)
        if not ok: failures.append(f'{layout}:{label}')
        return rec
    # RGBA r12n00: QOI recorded 27386/af31..., qn798 recorded 21686/7e9c..., copy799 expected from expected_full.
    raw, w, h = item('new4_rgba.tsv', 'r12n00'); fmt = FMT['rgba']
    qoi = enc(libs['qoi_c'], raw, w, h, fmt)
    row('rgba32', 'qoi_c', qoi, len(raw), 27386, 'af318a61e58df62ef707cac3f7c60b256385e71d2101aa74f3ee83eb83e466b8')
    m = enc(libs['qn_merged'], raw, w, h, fmt); base = enc(libs['qn_base'], raw, w, h, fmt)
    e = expected['rgba_full148']['r12n00']
    row('rgba32', 'qn_merged', m, len(raw), e['copy799_bytes'], e['copy799_sha256'])
    row('rgba32', 'qn_base', base, len(raw), e['copy799_bytes'], e['copy799_sha256'])
    if m != base: failures.append('rgba32:qn_merged!=qn_base')
    # YUVA r12n00: qn798/copy799 recorded 11399/36b8...; QOY4 recorded 11849/459e...
    raw, w, h = item('new4_yuva.tsv', 'r12n00'); fmt = FMT['yuva']
    qc = enc(libs['qoy_core'], prepare(libs['qoy_core'], raw, w, h, fmt), w, h, fmt); qe = enc(libs['qoy_e2e'], raw, w, h, fmt)
    row('yuva420p', 'qoy_core', qc, len(raw), 11849, '459e0b605f5af5b5bd933c52605305f541aaea4b36fe152c0f6859ecc49e9f64')
    row('yuva420p', 'qoy_e2e', qe, len(raw))
    if qc != qe: failures.append('yuva420p:qoy_e2e!=qoy_core')
    m = enc(libs['qn_merged'], raw, w, h, fmt); base = enc(libs['qn_base'], raw, w, h, fmt)
    e = expected['yuva_full119']['r12n00'] if 'r12n00' in expected['yuva_full119'] else None
    row('yuva420p', 'qn_merged', m, len(raw), 11399, '36b823488bdc981569451dd10c41d3d15914dd8a54c4235685a5af0d2f57facb')
    row('yuva420p', 'qn_base', base, len(raw), 11399, '36b823488bdc981569451dd10c41d3d15914dd8a54c4235685a5af0d2f57facb')
    if m != base: failures.append('yuva420p:qn_merged!=qn_base')
    # I420 r12n00: QOY core (3 channels) and e2e must produce the identical stream; merged equals copy799/base.
    raw, w, h = item('new4_i420.tsv', 'r12n00'); fmt = FMT['i420']
    qc = enc(libs['qoy_core'], prepare(libs['qoy_core'], raw, w, h, fmt), w, h, fmt); qe = enc(libs['qoy_e2e'], raw, w, h, fmt)
    row('i420', 'qoy_core', qc, len(raw)); row('i420', 'qoy_e2e', qe, len(raw))
    if qc != qe: failures.append('i420:qoy_e2e!=qoy_core')
    m = enc(libs['qn_merged'], raw, w, h, fmt); base = enc(libs['qn_base'], raw, w, h, fmt)
    row('i420', 'qn_merged', m, len(raw)); row('i420', 'qn_base', base, len(raw))
    if m != base: failures.append('i420:qn_merged!=qn_base')
    fields = ['layout', 'label', 'items', 'raw_bytes', 'stream_bytes', 'stream_sha256', 'expected_bytes', 'expected_sha256', 'match']
    with open(RES / 'upstream_known_check.csv', 'w', encoding='utf-8', newline='\n') as f:
        wr = csv.DictWriter(f, fieldnames=fields); wr.writeheader(); wr.writerows(out)
    (RES / 'upstream_known_check.json').write_text(json.dumps({'rows': out, 'failures': failures}, ensure_ascii=False, indent=1) + '\n', encoding='utf-8')
    print(json.dumps({'rows': len(out), 'failures': failures}, ensure_ascii=False))
    return 0 if not failures else 1
if __name__ == '__main__': sys.exit(main())