#!/usr/bin/env python3
"""Generate ablation variants of c99ref16/qoi_next.h inside simd17/ablation/work/."""
from pathlib import Path
ROOT = Path(__file__).resolve().parents[4]
SRC = ROOT / 'research/qoi-next/c99ref16/qoi_next.h'
OUT = Path(__file__).resolve().parent / 'work'
OUT.mkdir(parents=True, exist_ok=True)
base = SRC.read_text()
assert base.count('b[5] = 0;') == 1
assert base.count('int have_up = gy > 0;') == 2
assert base.count('(gx || y0) ? yr0[-1] : 0u') == 1
assert base.count('if (stream[5] != 0) return QOI_NEXT_ERR_FLAGS;') == 1

def rep(t, old, new, count=1):
    got = t.count(old)
    if got != count:
        raise SystemExit('replacement count %d != %d for: %r' % (got, count, old[:90]))
    return t.replace(old, new)

def region(t, start, end):
    a = t.index(start); b = t.index(end, a)
    return a, b

(OUT / 'qoi_next_base.h').write_text(base)

# ---- Variant A: YUV row-start LEFT fixed 0 (no cross-row yr0[-1]/ur[-1]/ar0[-1] wrap) ----
a = base
a = rep(a,
    '            unsigned py0 = (gx || y0) ? yr0[-1] : 0u, py1 = (gx && rows == 2u) ? yr1[-1] : 0u, pu = (gx || gy) ? ur[-1] : 0u, pv = (gx || gy) ? vr[-1] : 0u;\n            unsigned pa0 = (yuva && (gx || y0)) ? ar0[-1] : 0u, pa1 = (yuva && gx && rows == 2u) ? ar1[-1] : 0u;',
    '            unsigned py0 = gx ? yr0[-1] : 0u, py1 = (gx && rows == 2u) ? yr1[-1] : 0u, pu = gx ? ur[-1] : 0u, pv = gx ? vr[-1] : 0u;\n            unsigned pa0 = (yuva && gx) ? ar0[-1] : 0u, pa1 = (yuva && gx && rows == 2u) ? ar1[-1] : 0u;')
a = rep(a,
    '        memset(yr0, (gx || y0) ? yr0[-1] : 0, pw); if (rows == 2u) memset(yr1, gx ? yr1[-1] : 0, pw);\n        memset(ur, (gx || gy) ? ur[-1] : 0, nc); memset(vr, (gx || gy) ? vr[-1] : 0, nc);\n        if (ar0) { memset(ar0, (gx || y0) ? ar0[-1] : 0, pw); if (rows == 2u) memset(ar1, gx ? ar1[-1] : 0, pw); } return 1;',
    '        memset(yr0, gx ? yr0[-1] : 0, pw); if (rows == 2u) memset(yr1, gx ? yr1[-1] : 0, pw);\n        memset(ur, gx ? ur[-1] : 0, nc); memset(vr, gx ? vr[-1] : 0, nc);\n        if (ar0) { memset(ar0, gx ? ar0[-1] : 0, pw); if (rows == 2u) memset(ar1, gx ? ar1[-1] : 0, pw); } return 1;')
a = rep(a,
    '                else { memset(yr0, (gx || y0) ? yr0[-1] : 0, pw); if (rows == 2u) memset(yr1, gx ? yr1[-1] : 0, pw); memset(ur, (gx || gy) ? ur[-1] : 0, nc); memset(vr, (gx || gy) ? vr[-1] : 0, nc); }',
    '                else { memset(yr0, gx ? yr0[-1] : 0, pw); if (rows == 2u) memset(yr1, gx ? yr1[-1] : 0, pw); memset(ur, gx ? ur[-1] : 0, nc); memset(vr, gx ? vr[-1] : 0, nc); }')
a = rep(a, 'unsigned pa0 = (gx || y0) ? ar0[-1] : 0u, pa1 = (gx && rows == 2u) ? ar1[-1] : 0u;', 'unsigned pa0 = gx ? ar0[-1] : 0u, pa1 = (gx && rows == 2u) ? ar1[-1] : 0u;', 2)
a = rep(a, '(gx || y0) ? (unsigned)yr0[-1] : 0u', 'gx ? (unsigned)yr0[-1] : 0u')
a = rep(a, '(gx || gy) ? (unsigned)ur[-1] : 0u', 'gx ? (unsigned)ur[-1] : 0u')
a = rep(a, '(gx || gy) ? (unsigned)vr[-1] : 0u', 'gx ? (unsigned)vr[-1] : 0u')
(OUT / 'qoi_next_rowzero.h').write_text(a)

# ---- Variant B: hflags bit0 = every 64 rows independent strip reset (prev/cache/run, truncate UP) ----
b = base
b = rep(b, 'b[5] = 0;', 'b[5] = 1;')
b = rep(b, 'if (stream[5] != 0) return QOI_NEXT_ERR_FLAGS;', 'if (stream[5] > 1u) return QOI_NEXT_ERR_FLAGS;')
b = rep(b, 'h->width = w; h->height = hh; h->format = fmt; h->flags = 0; h->header_size = 14;', 'h->width = w; h->height = hh; h->format = fmt; h->flags = stream[5]; h->header_size = 14;')
b = rep(b, 'd->width = h.width; d->height = h.height; d->format = h.format; d->colorspace = 0; d->flags = 0; *out_pixels = pix;', 'd->width = h.width; d->height = h.height; d->format = h.format; d->colorspace = 0; d->flags = h.flags; *out_pixels = pix;')
# YUV encoder region
s = b.index('static int qn_yuv_encode'); e = b.index('static int qn_fill_run', s)
r = b[s:e]
r = rep(r, 'int have_up = gy > 0;', 'int have_up = (gy > 0u) && ((gy & 31u) != 0u);')
r = rep(r, 'int have_up = (gy > 0u) && ((gy & 31u) != 0u);\n        for (gx = 0; gx < ngx; gx++) {', 'int have_up = (gy > 0u) && ((gy & 31u) != 0u);\n        if ((gy & 31u) == 0u && gy > 0u && run) qn_flush_run(&p, &run, &rkind);\n        for (gx = 0; gx < ngx; gx++) {')
r = rep(r,
    '            unsigned py0 = (gx || y0) ? yr0[-1] : 0u, py1 = (gx && rows == 2u) ? yr1[-1] : 0u, pu = (gx || gy) ? ur[-1] : 0u, pv = (gx || gy) ? vr[-1] : 0u;\n            unsigned pa0 = (yuva && (gx || y0)) ? ar0[-1] : 0u, pa1 = (yuva && gx && rows == 2u) ? ar1[-1] : 0u;',
    '            unsigned py0 = (gx || (gy & 31u) != 0u) ? yr0[-1] : 0u, py1 = (gx && rows == 2u) ? yr1[-1] : 0u, pu = (gx || (gy & 31u) != 0u) ? ur[-1] : 0u, pv = (gx || (gy & 31u) != 0u) ? vr[-1] : 0u;\n            unsigned pa0 = (yuva && (gx || (gy & 31u) != 0u)) ? ar0[-1] : 0u, pa1 = (yuva && gx && rows == 2u) ? ar1[-1] : 0u;')
r = rep(r, 'if (gy > 0 && (!lz || rkind == 2)) uz_yuv =', 'if (have_up && (!lz || rkind == 2)) uz_yuv =')
r = rep(r, 'if (gy > 0 && uz_yuv) yup = 1;', 'if (have_up && uz_yuv) yup = 1;')
b = b[:s] + r + b[e:]
# YUV fill_run region
s = b.index('static int qn_fill_run'); e = b.index('static int qn_dec_yuv_block', s)
r = b[s:e]
r = rep(r,
    '        memset(yr0, (gx || y0) ? yr0[-1] : 0, pw); if (rows == 2u) memset(yr1, gx ? yr1[-1] : 0, pw);\n        memset(ur, (gx || gy) ? ur[-1] : 0, nc); memset(vr, (gx || gy) ? vr[-1] : 0, nc);\n        if (ar0) { memset(ar0, (gx || y0) ? ar0[-1] : 0, pw); if (rows == 2u) memset(ar1, gx ? ar1[-1] : 0, pw); } return 1;',
    '        memset(yr0, (gx || (gy & 31u) != 0u) ? yr0[-1] : 0, pw); if (rows == 2u) memset(yr1, gx ? yr1[-1] : 0, pw);\n        memset(ur, (gx || (gy & 31u) != 0u) ? ur[-1] : 0, nc); memset(vr, (gx || (gy & 31u) != 0u) ? vr[-1] : 0, nc);\n        if (ar0) { memset(ar0, (gx || (gy & 31u) != 0u) ? ar0[-1] : 0, pw); if (rows == 2u) memset(ar1, gx ? ar1[-1] : 0, pw); } return 1;')
r = rep(r, '        if (gy == 0u) return 0;', '        if (gy == 0u || (gy & 31u) == 0u) return 0;')
b = b[:s] + r + b[e:]
# YUV decoder region
s = b.index('static int qn_yuv_decode'); e = b.index('/* ---- QNC3 container', s)
r = b[s:e]
r = rep(r, 'int have_up = gy > 0;', 'int have_up = (gy > 0u) && ((gy & 31u) != 0u);')
r = rep(r,
    '                else { memset(yr0, (gx || y0) ? yr0[-1] : 0, pw); if (rows == 2u) memset(yr1, gx ? yr1[-1] : 0, pw); memset(ur, (gx || gy) ? ur[-1] : 0, nc); memset(vr, (gx || gy) ? vr[-1] : 0, nc); }',
    '                else { memset(yr0, (gx || (gy & 31u) != 0u) ? yr0[-1] : 0, pw); if (rows == 2u) memset(yr1, gx ? yr1[-1] : 0, pw); memset(ur, (gx || (gy & 31u) != 0u) ? ur[-1] : 0, nc); memset(vr, (gx || (gy & 31u) != 0u) ? vr[-1] : 0, nc); }')
r = rep(r, 'unsigned pa0 = (gx || y0) ? ar0[-1] : 0u, pa1 = (gx && rows == 2u) ? ar1[-1] : 0u;', 'unsigned pa0 = (gx || (gy & 31u) != 0u) ? ar0[-1] : 0u, pa1 = (gx && rows == 2u) ? ar1[-1] : 0u;', 2)
r = rep(r, '(gx || y0) ? (unsigned)yr0[-1] : 0u', '(gx || (gy & 31u) != 0u) ? (unsigned)yr0[-1] : 0u')
r = rep(r, '(gx || gy) ? (unsigned)ur[-1] : 0u', '(gx || (gy & 31u) != 0u) ? (unsigned)ur[-1] : 0u')
r = rep(r, '(gx || gy) ? (unsigned)vr[-1] : 0u', '(gx || (gy & 31u) != 0u) ? (unsigned)vr[-1] : 0u')
b = b[:s] + r + b[e:]
# RGB/RGBA encoder region
s = b.index('static int qn_rgb_encode'); e = b.index('static int qn_rgb_b1', s)
r = b[s:e]
r = rep(r, '    while (y < h) {\n        unsigned n = (w - x < 16u) ? (w - x) : 16u;', '    while (y < h) {\n        if (y > 0u && (y & 63u) == 0u) {\n            QN_RQ_CLOSE();\n            memset(cache, 0, sizeof cache);\n            prev[0] = 0u; prev[1] = 0u; prev[2] = 0u; prev[3] = 255u;\n        }\n        unsigned n = (w - x < 16u) ? (w - x) : 16u;')
r = rep(r, 'int alpha_const = 1, hasup = y > 0u, pred, apred = 0, c;', 'int alpha_const = 1, hasup = y > 0u && (y & 63u) != 0u, pred, apred = 0, c;')
r = rep(r, 'if (!leftz && y > 0u && ((n == 16u) ? qn_eq_up16(p, rowbytes, nch)', 'if (!leftz && y > 0u && (y & 63u) != 0u && ((n == 16u) ? qn_eq_up16(p, rowbytes, nch)')
r = rep(r, 'while (sg < 12u && fy < h) {', 'while (sg < 12u && fy < h && (fy >> 6) == (y >> 6)) {')
r = rep(r, 'while (cnt < 318u && cy < h) {', 'while (cnt < 318u && cy < h && (cy >> 6) == (y >> 6)) {', 2)
b = b[:s] + r + b[e:]
# RGB decoder region
s = b.index('static int qn_rgb_decode'); e = b.index('/* ---- I420 / YUVA420P', s)
r = b[s:e]
r = rep(r, '    while (y < h) {\n        unsigned n = (w - x < 16u) ? (w - x) : 16u, b0, kind;', '    while (y < h) {\n        if (y > 0u && (y & 63u) == 0u) {\n            prev[0] = 0u; prev[1] = 0u; prev[2] = 0u; prev[3] = 255u;\n            memset(cache, 0, sizeof cache);\n        }\n        unsigned n = (w - x < 16u) ? (w - x) : 16u, b0, kind;')
r = rep(r, 'for (gi = 0; gi < cntg; gi++) { unsigned nn; if (ry >= h) return QOI_NEXT_ERR_GRAMMAR; nn =', 'for (gi = 0; gi < cntg; gi++) { unsigned nn; if (ry >= h) return QOI_NEXT_ERR_GRAMMAR; if ((ry >> 6) != (y >> 6)) return QOI_NEXT_ERR_GRAMMAR; nn =')
b = b[:s] + r + b[e:]
(OUT / 'qoi_next_strip64.h').write_text(b)
# ---- Combined: strip64 + row-start LEFT=0 (all YUV row starts use prev 0) ----
c = b
cnt = c.count('(gx || (gy & 31u) != 0u)')
assert cnt > 0, cnt
c = c.replace('(gx || (gy & 31u) != 0u)', 'gx')
(OUT / 'qoi_next_rowzero_strip64.h').write_text(c)
(OUT / 'qoi_next_combined.h').write_text(c)
print('wrote base, rowzero, strip64, rowzero_strip64 into', OUT)
print('sizes', len(base.splitlines()), len(a.splitlines()), len(b.splitlines()), len(c.splitlines()), 'combined_prev_sites', cnt)
