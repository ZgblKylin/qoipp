#!/usr/bin/env python3
"""Generate bench-only eng15 probe headers in ignored bin/qoi-next-research/build-eng15.
Reads review-rate14/review-ablation14 inputs without modifying them.
"""
import sys, hashlib, json
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT/'bin/qoi-next-research/review-rate14'))
import probe as pr  # read-only import: builds splice variants in memory, no file writes
R = ROOT/'research/qoi-next'
OUT = ROOT/'bin/qoi-next-research/build-eng15/variants'

ORIG_PLAN = '''static QnPlan qn_plan(const uint8_t *u, int n) {
    unsigned m = 0, nz = 0;
    int sums[6] = {0, 0, 0, 0, 0, 0}, best, tag, c14 = 0;
    QnPlan p;
    for (int i = 0; i < n; i++) {
        unsigned v = u[i];
        m |= v;
        sums[0] += (int)(v >> 0); sums[1] += (int)(v >> 1); sums[2] += (int)(v >> 2);
        sums[3] += (int)(v >> 3); sums[4] += (int)(v >> 4); sums[5] += (int)(v >> 5);
        c14 += v < 4 ? (int)v + 1 : 12;
        nz += (v != 0);
    }
    {
        unsigned wv = qn_width_val(m);
        best = n * (int)wv; tag = wv == 0 ? 0 : (int)wv - 1;
    }
    for (int k = 0; k < 6; k++) {
        int c = n * (1 + k) + sums[k];
        if (c < best) { best = c; tag = 8 + k; }
    }
    if (c14 < best) { best = c14; tag = 14; }
    p.tag = tag; p.bits = 4 + best; p.nz = nz;
    return p;
}
'''

def container15(s):
    i = s.index('static int qn_raw(QnBW *w,')
    j = s.index('/* Nonzero fields are at most 40 bits.', i)
    s = s[:i] + s[j:]
    old = ('static void qn_leb_put(QnBW *w, uint32_t v) {\n'
           '    do {\n'
           '        uint8_t b = (uint8_t)(v & 127u);\n'
           '        v >>= 7;\n'
           '        if (v) b = (uint8_t)(b | 128u);\n'
           '        qn_raw(w, &b, 1);\n'
           '    } while (v);\n'
           '}')
    new = ('static void qn_leb_put(QnBW *w, uint32_t v) {\n'
           '    do {\n'
           '        qn_put(w, (v & 127u) | (v >= 128u ? 128u : 0u), 8);\n'
           '        v >>= 7;\n'
           '    } while (v);\n'
           '}')
    assert s.count(old) == 1, 'leb'
    s = s.replace(old, new)
    old = ('    QnBW w;\n'
           '    uint8_t lf, tail[4];\n'
           '    int ok;\n'
           '    uint64_t raw;')
    new = ('    QnBW w = {0};\n'
           '    int ok;\n'
           '    uint64_t raw;')
    assert s.count(old) == 1, 'encdecl'
    s = s.replace(old, new)
    old = ('    lf = qn_fmts[d->format].flags;\n'
           '    memset(&w, 0, sizeof w);\n'
           '    qn_raw(&w, (const uint8_t *)"QNC2", 4);\n'
           '    qn_raw(&w, &lf, 1);\n'
           '    qn_leb_put(&w, d->width);\n'
           '    qn_leb_put(&w, d->height);\n'
           '    if (w.err) goto bad;')
    new = ('    if (!qn_grow(&w, 5)) goto bad;\n'
           '    memcpy(w.p, "QNC2", 4);\n'
           '    w.p[4] = qn_fmts[d->format].flags;\n'
           '    w.n = 5;\n'
           '    qn_leb_put(&w, d->width);\n'
           '    qn_leb_put(&w, d->height);\n'
           '    if (w.err) goto bad;')
    assert s.count(old) == 1, 'encheader'
    s = s.replace(old, new)
    old = ('    qn_wr32(tail, qn_crc32(w.p, w.n));\n'
           '    if (!qn_raw(&w, tail, 4)) goto bad;')
    new = ('    if (!qn_grow(&w, 4)) goto bad;\n'
           '    qn_wr32(w.p + w.n, qn_crc32(w.p, w.n));\n'
           '    w.n += 4;')
    assert s.count(old) == 1, 'enctail'
    s = s.replace(old, new)
    return s

def main():
    variants = {}
    variants['ref'] = (R/'c99ref14/qoi_next.h').read_text()
    variants['ref15'] = (R/'c99ref15/qoi_next.h').read_text()
    variants['pruned'] = pr.base
    variants['packed'] = pr.packed
    variants['exact'] = pr.exact
    # bit I/O only: exact with the original estimate (no packed table)
    s = pr.exact
    i = s.index('static const uint64_t qn_cost[256]')
    j = s.index('static void qn_gh_put_orig(', i)
    variants['bitio'] = s[:i] + ORIG_PLAN + '\n' + s[j:]
    variants['color'] = (ROOT/'bin/qoi-next-research/review-rate14/color/qoi_next.h').read_text()
    variants['combined'] = (ROOT/'bin/qoi-next-research/review-rate14/combined/qoi_next.h').read_text()
    variants['eng'] = (R/'eng15/qoi_next.h').read_text()
    OUT.mkdir(parents=True, exist_ok=True)
    meta = {}
    for name, text in variants.items():
        d = OUT/name
        d.mkdir(parents=True, exist_ok=True)
        (d/'qoi_next.h').write_text(text, newline='\n')
        meta[name] = {'sha256': hashlib.sha256(text.encode()).hexdigest(), 'physical_lines': len(text.splitlines())}
    (OUT/'variants.json').write_text(json.dumps(meta, indent=2) + '\n')
    print(json.dumps(meta, indent=2))

if __name__ == '__main__':
    main()
