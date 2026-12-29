#!/usr/bin/env python3
"""Encode i420_strat with the crc_none EX15 variant, verify roundtrip, dump streams."""
import ctypes as C, csv, json, sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
B = ROOT / 'bin/qoi-next-research/build-exp16-port'
MAN = ROOT / 'research/qoi-next/perf14/manifests/i420_strat.tsv'

def main():
    so = C.CDLL(str(B / 'crc_none.so'))
    so.p14_encode.argtypes = [C.c_char_p, C.c_size_t, C.c_uint32, C.c_uint32, C.c_int, C.POINTER(C.c_void_p), C.POINTER(C.c_size_t)]
    so.p14_encode.restype = C.c_int
    so.p14_decode.argtypes = [C.c_char_p, C.c_size_t, C.c_uint32, C.c_uint32, C.c_int, C.c_size_t, C.POINTER(C.c_void_p), C.POINTER(C.c_size_t)]
    so.p14_decode.restype = C.c_int
    so.p14_free.argtypes = [C.c_void_p]
    outdir = B / 'streams'
    outdir.mkdir(parents=True, exist_ok=True)
    rows = list(csv.DictReader(MAN.open(), delimiter='\t'))
    tsv = []
    total_s = total_r = 0
    for row in rows:
        raw = (ROOT / row['raw_path']).read_bytes()
        w = int(row['width']); h = int(row['height'])
        assert len(raw) == int(row['raw_bytes'])
        out = C.c_void_p(); n = C.c_size_t()
        r = so.p14_encode(raw, len(raw), w, h, 2, C.byref(out), C.byref(n))
        if r != 0: raise SystemExit(f'encode fail {row["id"]} {r}')
        stream = C.string_at(out, n.value); so.p14_free(out)
        dout = C.c_void_p(); dn = C.c_size_t()
        r = so.p14_decode(stream, len(stream), w, h, 2, len(raw), C.byref(dout), C.byref(dn))
        if r != 0 or C.string_at(dout, dn.value) != raw: raise SystemExit(f'roundtrip fail {row["id"]} r={r}')
        so.p14_free(dout)
        p = outdir / (row['id'] + '.stream')
        p.write_bytes(stream)
        tsv.append(f'{row["id"]}\t{len(stream)}\t{len(raw)}\t{p.relative_to(ROOT)}')
        total_s += len(stream); total_r += len(raw)
    (outdir / 'streams.tsv').write_text('\n'.join(tsv) + '\n', encoding='utf-8')
    info = {'variant': 'crc_none', 'items': len(rows), 'stream_bytes': total_s, 'raw_bytes': total_r, 'compression_ratio': total_s / total_r}
    (outdir / 'streams_info.json').write_text(json.dumps(info, indent=1) + '\n', encoding='utf-8')
    print(json.dumps(info, indent=1))
    return 0

if __name__ == '__main__':
    sys.exit(main())