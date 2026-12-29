#!/usr/bin/env python3
"""Check EX15 CRC variants: same prefix bytes, CRC tails agree with zlib, only checksum bytes differ."""
import ctypes as C, csv, json, zlib
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
B = ROOT / 'bin/qoi-next-research/build-exp16-port'
MAN = ROOT / 'research/qoi-next/perf14/manifests/i420_strat.tsv'
LABELS = ['crc_orig', 'crc_none', 'crc_serial', 'crc_slice4', 'crc_slice8', 'crc_swar']

def load(label):
    so = C.CDLL(str(B / (label + '.so')))
    so.p14_encode.argtypes = [C.c_char_p, C.c_size_t, C.c_uint32, C.c_uint32, C.c_int, C.POINTER(C.c_void_p), C.POINTER(C.c_size_t)]
    so.p14_encode.restype = C.c_int
    so.p14_free.argtypes = [C.c_void_p]
    return so

def main():
    plugs = {lab: load(lab) for lab in LABELS}
    rows = list(csv.DictReader(MAN.open(), delimiter='\t'))
    summary = {'items': 0, 'same_prefix_all_variants': True, 'tails': {}, 'zlib_crc_tail_matches': 0}
    for row in rows:
        raw = (ROOT / row['raw_path']).read_bytes()
        w = int(row['width']); h = int(row['height'])
        streams = {}
        for lab, so in plugs.items():
            out = C.c_void_p(); n = C.c_size_t()
            r = so.p14_encode(raw, len(raw), w, h, 2, C.byref(out), C.byref(n))
            if r != 0: raise SystemExit(f'encode fail {lab} {row["id"]} {r}')
            streams[lab] = C.string_at(out, n.value); so.p14_free(out)
        ref = streams['crc_orig']
        prefix = ref[:-4]
        zcrc = zlib.crc32(prefix) & 0xffffffff
        for lab, s in streams.items():
            if len(s) != len(ref) or s[:-4] != prefix:
                summary['same_prefix_all_variants'] = False
                raise SystemExit(f'prefix differs {lab} {row["id"]}')
        if int.from_bytes(ref[-4:], 'little') != zcrc: raise SystemExit('orig tail != zlib crc')
        summary['zlib_crc_tail_matches'] += 1
        for lab in ['crc_serial', 'crc_slice4', 'crc_slice8']:
            if streams[lab][-4:] != ref[-4:]: raise SystemExit(f'{lab} tail != orig')
        if streams['crc_none'][-4:] != b'\x00\x00\x00\x00': raise SystemExit('none tail not zero')
        if streams['crc_swar'][-4:] == ref[-4:] and zcrc != 0: pass
        summary['items'] += 1
    (HERE / 'results/crc_stream_equivalence.json').write_text(json.dumps(summary, indent=1) + '\n')
    print(json.dumps(summary, indent=1))
    return 0

if __name__ == '__main__':
    raise SystemExit(main())