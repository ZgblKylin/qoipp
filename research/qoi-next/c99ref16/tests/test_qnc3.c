/* QNC3 synthetic round-trip and negative tests (RGB24, RGBA32, I420, YUVA420P). */
#include "qoi_next.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define QOI_NEXT_IMPLEMENTATION
#include "qoi_next.h"

static uint32_t rng = 0x12345678u;
static unsigned rnd(void) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }
static void fill_rgb(uint8_t *p, uint32_t w, uint32_t h, int nch, int pat) {
    uint32_t x, y;
    for (y = 0; y < h; y++) for (x = 0; x < w; x++) {
        uint8_t *q = p + ((size_t)y * w + x) * (size_t)nch;
        unsigned r = 0, g = 0, b = 0, a = 255;
        switch (pat) {
            case 0: break;
            case 1: r = g = b = 255; break;
            case 2: r = (x * 3 + y * 5) & 255; g = (x + y * 2) & 255; b = (x * 7 + y) & 255; break;
            case 3: r = rnd() & 255; g = rnd() & 255; b = rnd() & 255; a = rnd() & 255; break;
            case 4: r = (y * 11) & 255; g = (x * 13) & 255; b = ((x ^ y) * 7) & 255; break;
            case 5: r = rnd() & 3; g = rnd() & 3; b = rnd() & 3; a = rnd() & 3; break;
            case 6: r = ((x & 15) == (y & 7)) ? (rnd() & 255) : 0; g = ((x & 15) == (y & 7)) ? (rnd() & 255) : 0; break;
            case 7: r = (x * 31 + y * 17) & 255; g = (x * 5 + y * 29 + 7) & 255; b = (((x + y) & 3) == 0) ? (rnd() & 255) : ((x * 3) & 255); break;
            case 8: r = (x * 37 + y * 11 + 91) & 255; g = (x * 13 + y * 23 + 17) & 255; b = rnd() & 255; a = (x & 1) ? 0 : 255; break;
            case 9: r = (x + y) & 255; g = (x * 2) & 255; b = (y * 2) & 255; a = (((x / 7 + y / 5) & 3) == 0) ? 0 : ((x * 3 + y * 5) & 255); break;
            case 10: r = g = b = 0; a = 0; break;
            default: if (y % 5 == 0) { r = g = b = 0; } else if ((x / 16 + y / 4) % 7 == 0) { r = 200; g = 100; b = 50; } else { r = rnd() & 255; g = rnd() & 255; b = rnd() & 255; a = rnd() & 255; } break;
        }
        q[0] = (uint8_t)r; q[1] = (uint8_t)g; q[2] = (uint8_t)b; if (nch == 4) q[3] = (uint8_t)a;
    }
}
static void fill_plane(uint8_t *p, uint32_t pw, uint32_t ph, int plane, int pat, int special) {
    uint32_t x, y;
    for (y = 0; y < ph; y++) for (x = 0; x < pw; x++) {
        unsigned v = 0;
        switch (pat) {
            case 0: break;
            case 1: v = 255; break;
            case 2: v = (x + y * 3 + (unsigned)plane * 29) & 255; break;
            case 3: v = rnd() & 255; break;
            case 4: v = (x * 5 + (unsigned)plane * 41 + 7) & 255; break;
            case 5: v = (rnd() & 3) + (unsigned)plane * 7; break;
            case 6: v = (x * 7 + y * 13 + (unsigned)plane * 31) & 255; if ((x & 15) == (y & 7)) v = (v + 100) & 255; break;
            case 7: v = (x * 3 + y * 5 + (unsigned)plane * 17) & 255; if ((x & 7) == 0 && (y & 3) == 0) v ^= 64; break;
            case 8: v = ((y * 17 + x * 131 + (unsigned)plane * 7) % 23 == 0) ? (rnd() & 255) : 0; break;
            case 9: if (plane == 3) { unsigned q = ((x / 7) + (y / 5)) & 3; v = q == 0 ? 0 : (q == 1 ? 255 : ((x * 3 + y * 5) & 255)); } else v = (x * 3 + y * 5) & 255; break;
            case 10: v = y % 4 == 0 ? 0 : (rnd() & 255); break;
            default: v = (special && plane == 3) ? 0 : (rnd() & 255); break;
        }
        p[(size_t)y * pw + x] = (uint8_t)v;
    }
}
static void fill_yuv(uint8_t *raw, uint32_t w, uint32_t h, int yuva, int pat) {
    uint32_t cw = (w + 1) / 2, ch = (h + 1) / 2;
    fill_plane(raw, w, h, 0, pat, 0);
    fill_plane(raw + (size_t)w * h, cw, ch, 1, pat, 0);
    fill_plane(raw + (size_t)w * h + (size_t)cw * ch, cw, ch, 2, pat, 0);
    if (yuva) fill_plane(raw + (size_t)w * h + 2u * (size_t)cw * ch, w, h, 3, pat, 1);
}
static int run_case(uint32_t w, uint32_t h, uint32_t fmt, int pat) {
    qoi_next_desc d, dd; void *dec = 0; uint8_t *stream = 0; size_t sn = 0; uint64_t raw_n = 0; int r, fail = 0;
    int nch = fmt == 0 ? 3 : 4;
    uint8_t *raw;
    if (fmt == 0 || fmt == 1) { raw_n = (uint64_t)w * h * (uint64_t)nch; }
    else { uint64_t cw = ((uint64_t)w + 1) / 2, ch = ((uint64_t)h + 1) / 2; raw_n = (uint64_t)w * h + 2 * cw * ch + (fmt == 3 ? (uint64_t)w * h : 0); }
    raw = (uint8_t *)malloc((size_t)raw_n);
    if (!raw) return 1;
    if (fmt == 0 || fmt == 1) fill_rgb(raw, w, h, nch, pat); else fill_yuv(raw, w, h, fmt == 3, pat);
    memset(&d, 0, sizeof d); d.width = w; d.height = h; d.format = fmt;
    if (fmt == 3 && (pat & 1)) d.flags = QOI_NEXT_ROW_RUN;
    r = qoi_next_encode(raw, &d, &stream, &sn);
    if (r != QOI_NEXT_OK || !stream) { printf("encode fail %ux%u fmt=%u pat=%d r=%d\n", w, h, fmt, pat, r); fail = 1; }
    if (!fail) {
        memset(&dd, 0xAA, sizeof dd);
        r = qoi_next_decode(stream, sn, &dd, QOI_NEXT_KEEP, &dec);
        if (r != QOI_NEXT_OK || !dec || dd.width != w || dd.height != h || dd.format != fmt || dd.colorspace != 0 || dd.flags != 0) { printf("decode fail %ux%u fmt=%u pat=%d r=%d\n", w, h, fmt, pat, r); fail = 1; }
        else if (memcmp(raw, dec, (size_t)raw_n) != 0) { printf("mismatch %ux%u fmt=%u pat=%d\n", w, h, fmt, pat); fail = 1; }
        {
            uint32_t want = fmt, got = QOI_NEXT_KEEP;
            qoi_next_desc d2; void *dec2 = 0;
            if (fmt == 3) got = fmt;
            if (qoi_next_decode(stream, sn, &d2, got, &dec2) != QOI_NEXT_OK) { printf("decode out_format fail fmt=%u\n", fmt); fail = 1; }
            if (dec2) free(dec2);
            if (qoi_next_decode(stream, sn, &d2, (want + 1u) & 3u, &dec2) == QOI_NEXT_OK) { printf("decode wrong out_format accepted\n"); fail = 1; if (dec2) free(dec2); }
        }
    }
    free(dec); free(stream); free(raw);
    return fail;
}
static size_t raw_size(uint32_t w, uint32_t h, uint32_t fmt) {
    uint64_t cw = ((uint64_t)w + 1) / 2, ch = ((uint64_t)h + 1) / 2;
    if (fmt == 0) return (size_t)((uint64_t)w * h * 3);
    if (fmt == 1) return (size_t)((uint64_t)w * h * 4);
    return (size_t)((uint64_t)w * h + 2 * cw * ch + (fmt == 3 ? (uint64_t)w * h : 0));
}
static int enc_small(uint32_t w, uint32_t h, uint32_t fmt, uint8_t **out, size_t *n) {
    qoi_next_desc d; size_t rn = raw_size(w, h, fmt); uint8_t *raw = (uint8_t *)malloc(rn); int r;
    if (!raw) return 1;
    if (fmt < 2) fill_rgb(raw, w, h, fmt == 0 ? 3 : 4, 3); else fill_yuv(raw, w, h, fmt == 3, 3);
    memset(&d, 0, sizeof d); d.width = w; d.height = h; d.format = fmt;
    r = qoi_next_encode(raw, &d, out, n); free(raw);
    return r != QOI_NEXT_OK;
}
static int test_negative(void) {
    static const uint32_t dims[][2] = {{1, 1}, {1, 7}, {16, 16}, {33, 19}, {64, 48}, {120, 120}};
    int fail = 0; unsigned f, di;
    for (f = 0; f < 4; f++) for (di = 0; di < sizeof dims / sizeof dims[0]; di++) {
        uint8_t *s = 0, *bad = 0; size_t n = 0, i, step; qoi_next_desc d; void *o = 0;
        if (enc_small(dims[di][0], dims[di][1], f, &s, &n)) { fail++; continue; }
        step = n > 4096 ? n / 512 : 1;
        for (i = 0; i < n; i += (i == 0 ? 1 : step)) {
            if (qoi_next_decode(s, i, &d, QOI_NEXT_KEEP, &o) == QOI_NEXT_OK) { printf("neg: prefix %zu/%zu fmt=%u accepted\n", i, n, f); fail++; free(o); o = 0; break; }
        }
        bad = (uint8_t *)malloc(n + 8); memcpy(bad, s, n); bad[n] = 0;
        if (qoi_next_decode(bad, n + 1, &d, QOI_NEXT_KEEP, &o) == QOI_NEXT_OK) { printf("neg: trailing accepted fmt=%u\n", f); fail++; free(o); o = 0; }
        bad[0] = 'X';
        if (qoi_next_decode(bad, n, &d, QOI_NEXT_KEEP, &o) == QOI_NEXT_OK) { printf("neg: bad magic accepted\n"); fail++; free(o); o = 0; }
        bad[0] = 'Q'; bad[5] = 1;
        if (qoi_next_decode(bad, n, &d, QOI_NEXT_KEEP, &o) == QOI_NEXT_OK) { printf("neg: header flags accepted\n"); fail++; free(o); o = 0; }
        bad[5] = 0; bad[4] = 0x25;
        if (qoi_next_decode(bad, n, &d, QOI_NEXT_KEEP, &o) == QOI_NEXT_OK) { printf("neg: bad fmt accepted\n"); fail++; free(o); o = 0; }
        memcpy(bad, s, n);
        { uint32_t r = 0x9E3779B9u; size_t k; for (k = 0; k < 200; k++) { size_t pos = (r = r * 1664525u + 1013904223u) % n; uint8_t old = bad[pos]; bad[pos] ^= (uint8_t)(1u << (r >> 28)); if (qoi_next_decode(bad, n, &d, QOI_NEXT_KEEP, &o) == QOI_NEXT_OK) { free(o); o = 0; } bad[pos] = old; } }
        free(bad); free(s);
    }
    { /* header rejects */
        static const uint8_t hdr[14] = {'Q','N','C','3',0,0,1,0,0,0,1,0,0,0};
        uint8_t h[14]; size_t i; void *o = 0; qoi_next_desc d; qoi_next_header hh;
        for (i = 0; i < 14; i++) { memcpy(h, hdr, 14); if (qoi_next_parse_header(h, i, &hh) == QOI_NEXT_OK) { printf("neg: short header %zu accepted\n", i); fail++; } }
        memcpy(h, hdr, 14); h[6] = 0; h[7] = 0; h[8] = 0; h[9] = 0;
        if (qoi_next_decode(h, 14, &d, QOI_NEXT_KEEP, &o) == QOI_NEXT_OK) { printf("neg: zero width accepted\n"); fail++; }
        memcpy(h, hdr, 14); h[10] = 0; h[11] = 1;
        if (qoi_next_decode(h, 14, &d, QOI_NEXT_KEEP, &o) == QOI_NEXT_OK) { printf("neg: huge height accepted\n"); fail++; }
        if (qoi_next_parse_header(hdr, 14, &hh) != QOI_NEXT_OK || hh.width != 1 || hh.height != 1 || hh.format != 0 || hh.header_size != 14) { printf("neg: parse_header good failed\n"); fail++; }
        if (qoi_next_parse_header(0, 14, &hh) == QOI_NEXT_OK || qoi_next_encode(0, 0, 0, 0) == QOI_NEXT_OK || qoi_next_decode(0, 0, 0, 0, 0) == QOI_NEXT_OK) { printf("neg: null args accepted\n"); fail++; }
    }
    { /* reserved tag 12, zero sparse map, out-of-range SP1 pos, rejected FC/FD region op */
        uint8_t s[64]; qoi_next_desc d; void *o = 0; size_t n;
        memcpy(s, "QNC3", 4); s[4] = 0x00; s[5] = 0; memset(s + 6, 0, 4); s[6] = 16; memset(s + 10, 0, 4); s[10] = 1; n = 14;
        s[n++] = 0x00; s[n++] = 0x60; /* t0=12 */
        if (qoi_next_decode(s, n, &d, QOI_NEXT_KEEP, &o) == QOI_NEXT_OK) { printf("neg: tag 12 accepted\n"); fail++; free(o); o = 0; }
        n = 14; s[n++] = 0x00; s[n++] = 0x50; s[n++] = 0; s[n++] = 0; /* t0=10, zero map */
        if (qoi_next_decode(s, n, &d, QOI_NEXT_KEEP, &o) == QOI_NEXT_OK) { printf("neg: zero sparse map accepted\n"); fail++; free(o); o = 0; }
        s[6] = 1; n = 14; s[n++] = 0x00; s[n++] = 0x48; s[n++] = 0x05; /* t0=9, pos=5 >= n=1 */
        if (qoi_next_decode(s, n, &d, QOI_NEXT_KEEP, &o) == QOI_NEXT_OK) { printf("neg: SP1 pos accepted\n"); fail++; free(o); o = 0; }
        s[6] = 16; n = 14; s[n++] = 0x13; s[n++] = 0x01; s[n++] = 0xFC;
        if (qoi_next_decode(s, n, &d, QOI_NEXT_KEEP, &o) == QOI_NEXT_OK) { printf("neg: FC region op accepted\n"); fail++; free(o); o = 0; }
        s[4] = 0x15; n = 14; s[n++] = 0x07; /* YUVA kind3 truncated/asymmetric */
        if (qoi_next_decode(s, n, &d, QOI_NEXT_KEEP, &o) == QOI_NEXT_OK) { printf("neg: short YUVA kind3 accepted\n"); fail++; free(o); o = 0; }
    }
    return fail;
}
int main(void) {
    static const uint32_t dims[][2] = {
        {1, 1}, {1, 7}, {2, 1}, {2, 2}, {3, 5}, {7, 9}, {8, 8}, {15, 17}, {16, 16}, {17, 3}, {17, 5}, {31, 17},
        {32, 32}, {33, 19}, {48, 33}, {64, 48}, {123, 77}, {257, 129}, {4096, 2}, {8192, 2}, {5000, 3},
        {13000, 2}, {32, 600}, {120, 120}, {5200, 1}, {16, 340}, {33, 257}
    };
    unsigned f, di, pat; int fail = 0, cases = 0, neg;
    for (f = 0; f < 4; f++) for (di = 0; di < sizeof dims / sizeof dims[0]; di++) for (pat = 0; pat < 12; pat++) {
        cases++; fail += run_case(dims[di][0], dims[di][1], f, (int)pat);
    }
    neg = test_negative();
    printf("synthetic cases=%d failures=%d negative_failures=%d\n", cases, fail, neg);
    return (fail || neg) ? 1 : 0;
}
