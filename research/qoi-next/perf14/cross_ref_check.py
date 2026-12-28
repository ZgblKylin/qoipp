#!/usr/bin/env python3
"""Cross-decode optimized streams with the formal 798 decoder (public API) and compare raw bytes."""
import csv, ctypes, json, sys
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
P = ROOT / 'research/qoi-next/perf14'
B = ROOT / 'bin/qoi-next-research/build-perf14'
FMT = {'rgb': 0, 'rgba': 1, 'i420': 2, 'yuva': 3}
GROUPS = [('rgba_full148','rgba_full148.tsv','rgba'),('yuva_full119','yuva_full119.tsv','yuva'),
          ('i420_full320','i420_full320.tsv','i420'),('rgb_full59','rgb_full59.tsv','rgb'),
          ('new4_rgba','new4_rgba.tsv','rgba'),('new4_i420','new4_i420.tsv','i420'),('new4_yuva','new4_yuva.tsv','yuva'),
          ('bear_rgba','bear_rgba.tsv','rgba'),('bear_i420','bear_i420.tsv','i420'),('bear_yuva','bear_yuva.tsv','yuva')]
def rows(path):
    with open(path, encoding='utf-8', newline='') as f: return list(csv.DictReader(f, delimiter='\t'))
def main():
    lib = ctypes.CDLL(str(B / 'plugins' / 'qn798.so'))
    lib.p14_decode.argtypes = [ctypes.c_void_p, ctypes.c_size_t, ctypes.c_uint32, ctypes.c_uint32, ctypes.c_int,
                               ctypes.c_size_t, ctypes.POINTER(ctypes.c_void_p), ctypes.POINTER(ctypes.c_size_t)]
    lib.p14_decode.restype = ctypes.c_int
    lib.p14_free.argtypes = [ctypes.c_void_p]
    out_doc = {'decoder': 'qn798 (research/qoi-next/c99ref12/qoi_next.h public API)', 'groups': {}, 'failures': []}
    for gname, manifest, fmt in GROUPS:
        dump = B / 'verify' / (gname + '_probes') / 'streams'
        if not dump.exists():
            out_doc['groups'][gname] = {'skipped': 'no probe dumps'}; continue
        mrows = rows(P / 'manifests' / manifest)
        labels = ['qn_base'] + (['qn_nogap'] if fmt == 'yuva' else [])
        g = {'items': len(mrows), 'labels': {}, 'raw_bytes': sum(int(r['raw_bytes']) for r in mrows)}
        for label in labels:
            ok = 0; bad = []
            for r in mrows:
                raw = (ROOT / r['raw_path']).read_bytes(); stream = (dump / label / (r['id'] + '.stream')).read_bytes()
                inbuf = ctypes.create_string_buffer(stream, len(stream))
                out = ctypes.c_void_p(); n = ctypes.c_size_t(0)
                ret = lib.p14_decode(inbuf, len(stream), int(r['width']), int(r['height']), FMT[fmt], len(raw), ctypes.byref(out), ctypes.byref(n))
                good = ret == 0 and bool(out.value) and n.value == len(raw) and ctypes.string_at(out.value, n.value) == raw
                if out.value: lib.p14_free(out)
                if good: ok += 1
                else: bad.append({'item': r['id'], 'ret': ret, 'out_bytes': n.value, 'raw_bytes': len(raw)})
            g['labels'][label] = {'ok': ok, 'total': len(mrows), 'bad': bad[:10]}
            if bad: out_doc['failures'].append({'group': gname, 'label': label, 'count': len(bad)})
            print(gname, label, ok, '/', len(mrows), flush=True)
        out_doc['groups'][gname] = g
    (P / 'results' / 'cross_decode_798.json').write_text(json.dumps(out_doc, ensure_ascii=False, indent=1) + '\n', encoding='utf-8')
    return 0 if not out_doc['failures'] else 1
if __name__ == '__main__': sys.exit(main())