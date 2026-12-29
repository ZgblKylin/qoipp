#!/usr/bin/env python3
"""Measure counted lines of a CRC-free copy of read-only c99ref15/qoi_next.h."""
import hashlib, importlib.util, json, sys
sys.dont_write_bytecode = True
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
SRC = ROOT / 'research/qoi-next/c99ref15/qoi_next.h'
OUT = ROOT / 'bin/qoi-next-research/build-exp16-port/inc/ref15_nocrc/qoi_next.h'

def main():
    text = SRC.read_text()
    a = text.index('static uint32_t qn_rd32')
    b = text.index('static int qn_grow')
    out = text[:a] + text[b:]
    enc_old = ('    if (!ok || w.err || !qn_grow(&w, 4)) goto bad;\n'
               '    qn_wr32(w.p + w.n, qn_crc32(w.p, w.n));\n'
               '    w.n += 4;\n')
    assert enc_old in out
    out = out.replace(enc_old, '    if (!ok || w.err) goto bad;\n')
    dec_old = '    if (qn_crc32(stream, size - 4u) != qn_rd32(stream + size - 4u)) { free(out); return QOI_NEXT_ERR_CRC; }\n'
    assert dec_old in out
    out = out.replace(dec_old, '')
    OUT.parent.mkdir(parents=True, exist_ok=True)
    OUT.write_text(out)
    spec = importlib.util.spec_from_file_location('cnt15', ROOT / 'research/qoi-next/c99ref15/count_lines.py')
    cnt = importlib.util.module_from_spec(spec); spec.loader.exec_module(cnt)
    def count(p):
        lines, code = cnt.count_file(str(p))
        return sum(code), len(lines)
    c0, p0 = count(SRC); c1, p1 = count(OUT)
    info = {'source': str(SRC.relative_to(ROOT)).replace('\\', '/'),
            'source_sha256': hashlib.sha256(SRC.read_bytes()).hexdigest(),
            'source_counted': c0, 'source_physical': p0,
            'nocrc_copy': str(OUT.relative_to(ROOT)).replace('\\', '/'),
            'nocrc_sha256': hashlib.sha256(out.encode()).hexdigest(),
            'nocrc_counted': c1, 'nocrc_physical': p1,
            'crc_removal_counted_delta': c0 - c1, 'crc_removal_physical_delta': p0 - p1}
    (HERE / 'results/ref15_nocrc_lines.json').write_text(json.dumps(info, indent=1) + '\n')
    print(json.dumps(info, indent=1))
    return 0

if __name__ == '__main__':
    raise SystemExit(main())