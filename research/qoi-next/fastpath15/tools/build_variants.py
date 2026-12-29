#!/usr/bin/env python3
"""Build fastpath15 variant headers/.so + perf driver in ignored build-fastpath15.
Reads review-rate14 probes read-only; does not modify tracked headers."""
import sys, hashlib, json, subprocess as sp
from pathlib import Path
ROOT = Path(__file__).resolve().parents[4]
OUT = ROOT / 'bin/qoi-next-research/build-fastpath15'
sys.path.insert(0, str(ROOT / 'bin/qoi-next-research/review-rate14'))
import probe as pr  # noqa: E402  (module-level strings only; no writes)
R = ROOT / 'research/qoi-next'
P = R / 'perf14'
ref = (R / 'c99ref14/qoi_next.h').read_text()
base = pr.base
packed = pr.packed
exact = pr.exact
# bitio only: exact with the original (unpacked) qn_plan from base
plan_orig = base[base.index('static QnPlan qn_plan('):base.index('static void qn_gh_put(')]
ci = exact.index('static const uint64_t qn_cost[256]')
gi = exact.index('static void qn_gh_put_orig(')
bitio = exact[:ci] + plan_orig + exact[gi:]
assert 'static const uint64_t qn_cost' not in bitio and 'qn_gh_put_orig' in bitio
variants = {
    'ref': ref,
    'pruned': base,
    'bitio': bitio,
    'packed': packed,
    'exact': exact,
    'combined': (ROOT / 'bin/qoi-next-research/review-rate14/combined/qoi_next.h').read_text(),
}
# --- prototype YUV simple-data fast path (C3 + C2-Y) on top of exact / packed bit I/O ---
row_start = exact.index('static void qn_row_put(')
row_end = exact.index('static int qn_row_get(', row_start)
row_new = '''static void qn_row_put(QnBW *w, const uint8_t *cur, const uint8_t *up, uint32_t pw, int gap8) {
    uint32_t pending = 0, x = 0;
    while (x < pw) {
        uint32_t n = pw - x < 16u ? pw - x : 16u;
        if (n == 16u) {
            int prev0 = x ? cur[x - 1] : 0;
            uint64_t p8 = (uint64_t)(unsigned)(uint8_t)prev0 * 0x0101010101010101ull, a, b;
            memcpy(&a, cur + x, 8); memcpy(&b, cur + x + 8, 8);
            if (((a ^ p8) | (b ^ p8)) == 0) { pending++; x += 16u; continue; }
            if (up && !memcmp(cur + x, up + x, 16u)) {
                qn_zero_run(w, &pending);
                qn_put(w, 15, 4); qn_put(w, 1, 1); qn_put(w, 0, 4);
                x += 16u; continue;
            }
        }
        uint8_t ul[16];
        unsigned ml = 0;
        int prev = x ? cur[x - 1] : 0;
        for (uint32_t j = 0; j < n; j++) {
            ul[j] = (uint8_t)qn_zz((unsigned)((int)cur[x + j] - prev));
            prev = cur[x + j]; ml |= ul[j];
        }
        if (n == 16u && ml == 0) { pending++; x += 16u; continue; }
        if (n < 16u && up && !memcmp(cur + x, up + x, n)) {
            qn_zero_run(w, &pending);
            QnPlan lp = qn_plan(ul, (int)n);
            if (9u < (unsigned)lp.bits) { qn_put(w, 15, 4); qn_put(w, 1, 1); qn_put(w, 0, 4); }
            else qn_gh_put(w, ul, (int)n, lp);
            x += n; continue;
        }
        qn_zero_run(w, &pending);
        qn_block(w, cur, up, x, (int)n, ul, gap8);
        x += n;
    }
    qn_zero_run(w, &pending);
}
'''
fpyuv = exact[:row_start] + row_new + exact[row_end:]
assert 'if (((a ^ p8) | (b ^ p8)) == 0)' in fpyuv
variants['fpyuv'] = fpyuv
# --- prototype adds C4 hybrid qn_plan early exit (m<4) ---
plan_start = exact.index('static QnPlan qn_plan(')
plan_end = exact.index('static void qn_gh_put_orig(', plan_start)
plan_c4 = '''static QnPlan qn_plan(const uint8_t *u, int n) {
    unsigned m = 0, s = 0, nz = 0;
    for (int i = 0; i < n; i++) { unsigned v = u[i]; m |= v; s += v; nz += v != 0; }
    if (m < 4u) {
        QnPlan p;
        if (m == 0u) { p.tag = 0; p.bits = 4; }
        else if ((int)s < n) { p.tag = 8; p.bits = 4 + n + (int)s; }
        else { p.tag = 1; p.bits = 4 + 2 * n; }
        p.nz = nz;
        return p;
    }
    uint64_t sums = 0;
    int c14 = 0;
    for (int i = 0; i < n; ++i) {
        unsigned v = u[i];
        sums += qn_cost[v];
        c14 += v < 4 ? (int)v + 1 : 12;
    }
    int w = (int)qn_width_val(m);
    int best = n * w, tag = w ? w - 1 : 0, c;
    c = n * 1 + (int)((sums >> 0) & 4095u); if (c < best) { best = c; tag = 8; }
    c = n * 2 + (int)((sums >> 12) & 2047u); if (c < best) { best = c; tag = 9; }
    c = n * 3 + (int)((sums >> 23) & 1023u); if (c < best) { best = c; tag = 10; }
    c = n * 4 + (int)((sums >> 33) & 511u); if (c < best) { best = c; tag = 11; }
    c = n * 5 + (int)((sums >> 42) & 255u); if (c < best) { best = c; tag = 12; }
    c = n * 6 + (int)((sums >> 50) & 127u); if (c < best) { best = c; tag = 13; }
    if (c14 < best) { best = c14; tag = 14; }
    QnPlan p = {tag, best + 4, (unsigned)(sums >> 57)};
    return p;
}
'''
fpyuv_c4 = fpyuv[:plan_start] + plan_c4 + fpyuv[plan_end:]
assert 'if (m < 4u) {' in fpyuv_c4
variants['fpyuv_c4'] = fpyuv_c4
V = OUT / 'variants'
V.mkdir(parents=True, exist_ok=True)
meta = {}
cflags = ['-std=c99', '-O2', '-Wall', '-Wextra', '-Wshadow', '-Werror', '-shared', '-fPIC', '-DP14_NO_INTO']
for name, text in variants.items():
    d = V / name
    d.mkdir(parents=True, exist_ok=True)
    (d / 'qoi_next.h').write_text(text, newline='\n')
    sp.run(['gcc'] + cflags + ['-I' + str(d), str(P / 'plugins/perf_qn_plugin.c'), '-o', str(V / (name + '.so'))], check=True)
    meta[name] = {'sha256': hashlib.sha256(text.encode()).hexdigest(), 'physical_lines': len(text.splitlines()), 'bytes': len(text.encode())}
sp.run(['g++', '-O2', '-std=c++14', str(P / 'perf_driver.cpp'), '-ldl', '-o', str(OUT / 'driver')], check=True)
sp.run(['gcc', '-std=c99', '-O2', '-fPIC', '-shared', '-I' + str(ROOT / 'third_party'), '-DP14_QOY_E2E=1', str(P / 'plugins/perf_qoy_plugin.c'), '-o', str(V / 'qoy.so')], check=True)
sp.run(['gcc', '-std=c99', '-O2', '-fPIC', '-shared', '-I' + str(ROOT / 'third_party'), str(P / 'plugins/perf_qoi_plugin.c'), '-o', str(V / 'qoi.so')], check=True)
(V / 'variants.json').write_text(json.dumps(meta, indent=2) + '\n')
print(json.dumps(meta, indent=2))