/* tests_exp24.c - correctness/negative tests for exp24 unified block prototype:
 * RGB24 (flags 0x00) and RGBA32 (flags 0x24) on the 32x1 six-block geometry, plus 420/422
 * regression roundtrips. Uses the copied QNC4 block primitives; QN_RGB_K1 selects the
 * colour transform (1 default, 0 independent components). */
#define QOI_NEXT_IMPLEMENTATION
#include "qoi_unified_block_exp.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned long checks, failures;
static uint64_t rng_s = 0x9E3779B97F4A7C15ull;
static unsigned rnd(void) { uint64_t x = rng_s; x ^= x >> 12; x ^= x << 25; x ^= x >> 27; rng_s = x; return (unsigned)((x * 2685821657736338717ull) >> 32); }
static void fail(const char *what, unsigned w, unsigned h, unsigned flags, int pat, const char *extra) {
    failures++;
    if (failures <= 40) printf("FAIL %s w=%u h=%u flags=0x%02X pat=%d %s\n", what, w, h, flags, pat, extra ? extra : "");
}
static void ok(void) { checks++; }

/* fill packed RGB24/RGBA32 */
static void fillrgb(uint8_t *raw, unsigned w, unsigned h, unsigned flags, int pat) {
    size_t px = (size_t)w * h, i;
    int alpha = (flags & 0x04u) != 0;
    size_t st = alpha ? 4u : 3u;
    for (i = 0; i < px; i++) {
        unsigned x = (unsigned)(i % w), y = (unsigned)(i / w);
        uint8_t *p = raw + i * st;
        unsigned r = 0, g = 0, b = 0, a = alpha ? 255u : 0u;
        switch (pat) {
        case 0: break;
        case 1: r = 37; g = 200; b = 99; a = alpha ? 7u : 0u; break;
        case 2: r = (unsigned)((x * 5u + y * 3u) & 255u); g = (unsigned)((128u + (x & 63u) - 32u) & 255u);
            b = (unsigned)((96u + y * 7u) & 255u); if (alpha) a = (unsigned)((30u + (x & 15u) + (y & 7u)) & 255u); break;
        case 3: r = rnd() & 255u; g = rnd() & 255u; b = rnd() & 255u; if (alpha) a = rnd() & 255u; break;
        case 4: { const uint8_t *q = raw + (y ? (size_t)(i - w) * st : 0u);
            r = y ? q[0] : (rnd() & 255u); g = y ? q[1] : (rnd() & 255u); b = y ? q[2] : (rnd() & 255u);
            if (alpha) { a = y ? q[3] : (rnd() & 255u); } break; }
        case 5: { const uint8_t *q = y ? raw + (size_t)(i - w) * st : 0; unsigned bb = y ? q[0] : 100u, gg = y ? q[1] : 120u, b0 = y ? q[2] : 80u;
            r = (unsigned)((int)bb + (int)(rnd() % 5u) - 2) & 255u; g = (unsigned)((int)gg + (int)(rnd() % 5u) - 2) & 255u;
            b = (unsigned)((int)b0 + (int)(rnd() % 5u) - 2) & 255u;
            if (alpha) { a = y ? q[3] : 0u; } break; }
        case 6: r = rnd() & 255u; g = rnd() & 255u; b = rnd() & 255u; if (alpha) a = (i % 97u == 0u) ? (rnd() & 255u) : 0u; break;
        default: r = rnd() & 255u; g = rnd() & 255u; b = rnd() & 255u; if (alpha) a = (uint8_t)(x & 3u); break;
        }
        p[0] = (uint8_t)r; p[1] = (uint8_t)g; p[2] = (uint8_t)b;
        if (alpha) p[3] = (uint8_t)a;
    }
}
static int roundtrip(unsigned w, unsigned h, unsigned flags, const uint8_t *raw, int pat, int container) {
    size_t px = (size_t)w * h, n = px * ((flags & 0x04u) ? 4u : 3u), cap = n * 2u + 4096u, sn;
    uint8_t *s = (uint8_t *)malloc(cap), *d = (uint8_t *)malloc(n + 64u);
    int r;
    if (!s || !d) { free(s); free(d); fail("alloc", w, h, flags, pat, 0); return 0; }
    sn = qy_yuv_encode(raw, w, h, flags, s);
    memset(d, 0xA5, n + 64u);
    r = sn ? qy_yuv_decode(s, sn, w, h, flags, d) : 1;
    if (r != 0) fail("decode_rc", w, h, flags, pat, "headerless");
    else if (memcmp(d, raw, n) != 0) fail("roundtrip", w, h, flags, pat, "headerless");
    else ok();
    free(s); free(d);
    if (container) {
        qoi_next_desc desc, got;
        uint8_t *cs = 0, *cd = 0;
        size_t cn = 0;
        uint32_t fmt = (flags & 0x04u) ? QOI_NEXT_RGBA : QOI_NEXT_RGB;
        memset(&desc, 0, sizeof desc);
        desc.width = w; desc.height = h; desc.format = fmt;
        r = qoi_next_encode(raw, &desc, &cs, &cn);
        if (r != QOI_NEXT_OK || !cs) { fail("container_encode", w, h, flags, pat, 0); }
        else {
            r = qoi_next_decode(cs, cn, &got, QOI_NEXT_KEEP, (void **)&cd);
            if (r != QOI_NEXT_OK || got.format != fmt || got.width != w || got.height != h || !cd || memcmp(cd, raw, n) != 0)
                fail("container_roundtrip", w, h, flags, pat, 0);
            else ok();
        }
        free(cs); free(cd);
    }
    return 1;
}
static int rt420(unsigned w, unsigned h, unsigned flags, int pat) {
    size_t px = (size_t)w * h, cw = (w + 1u) / 2u, ch = (flags & 0x40u) ? (size_t)h : ((size_t)h + 1u) / 2u;
    int alpha = (flags & 0x10u) != 0;
    size_t n = px + 2u * cw * ch + (alpha ? px : 0u), cap = n * 2u + 4096u, i, sn;
    uint8_t *raw = (uint8_t *)malloc(n), *s = (uint8_t *)malloc(cap), *d = (uint8_t *)malloc(n + 64u);
    int r;
    if (!raw || !s || !d) { free(raw); free(s); free(d); fail("alloc420", w, h, flags, pat, 0); return 0; }
    for (i = 0; i < n; i++) raw[i] = pat == 0 ? 0 : pat == 1 ? (uint8_t)(17u + (i & 31u)) : (uint8_t)rnd();
    sn = qy_yuv_encode(raw, w, h, flags, s);
    r = qy_yuv_decode(s, sn, w, h, flags, d);
    if (r != 0 || memcmp(d, raw, n) != 0) fail("rt420", w, h, flags, pat, 0); else ok();
    free(raw); free(s); free(d);
    return 1;
}
static void neg_stream(const char *name, const uint8_t *s, size_t sn, unsigned w, unsigned h, unsigned flags, int want_err) {
    uint8_t *d = (uint8_t *)malloc((size_t)w * h * 4u + 64u);
    int r;
    if (!d) { fail("allocneg", w, h, flags, 0, name); return; }
    r = qy_yuv_decode(s, sn, w, h, flags, d);
    if (want_err ? (r == 0) : (r != 0)) fail(name, w, h, flags, 0, "unexpected decode result"); else ok();
    free(d);
}
static void test_manual(void) {
    /* 32x1 RGB: 4-byte zero header = 1x1 black; empty second-half fields must be zero. */
    { uint8_t s[16]; memset(s, 0, sizeof s);
      neg_stream("rgb_hdr_ok", s, 4, 1, 1, 0x00, 0);
      s[0] = 0x80; neg_stream("rgb_empty_f1", s, 4, 1, 1, 0x00, 1); s[0] = 0;
      s[2] = 0x02; neg_stream("rgb_empty_f3", s, 4, 1, 1, 0x00, 1); s[2] = 0;
      s[3] = 0x08; neg_stream("rgb_empty_f5", s, 4, 1, 1, 0x00, 1); s[3] = 0;
      s[3] = 0x08; neg_stream("rgba_empty_f5", s, 4, 1, 1, 0x24, 1); s[3] = 0;
      s[0] = 3; neg_stream("rgba_kind3_noa", s, 4, 1, 1, 0x00, 1); s[0] = 0;
      s[0] = 0x02; neg_stream("k2_ok_rgb", s, 1, 1, 1, 0x00, 0);
      s[0] = 0x06; neg_stream("k2_rsv_b2", s, 1, 1, 1, 0x00, 1);
      s[0] = 0x22; neg_stream("k2_rsv_b5", s, 1, 1, 1, 0x00, 1);
      s[0] = 0x42; neg_stream("k2_rsv_b6", s, 1, 1, 1, 0x00, 1);
      s[0] = 0x82; neg_stream("k2_rsv_b7", s, 1, 1, 1, 0x00, 1);
      s[0] = 0x12; neg_stream("k2_yup_row0", s, 1, 1, 1, 0x00, 1);
      s[0] = 0x0A; neg_stream("k2_achg_noa", s, 1, 1, 1, 0x00, 1);
      s[0] = 0x0A; neg_stream("k2_achg_rgba_nodata", s, 1, 1, 1, 0x24, 1);
      s[0] = 0x11; neg_stream("run_overrun", s, 1, 1, 1, 0x00, 1);
      s[0] = 0x01; neg_stream("run_zero_count", s, 1, 1, 1, 0x00, 1);
      s[0] = 0x0D; neg_stream("run_up_row0", s, 1, 1, 1, 0x00, 1);
      s[0] = 0xF9; neg_stream("run_ext_trunc", s, 1, 1, 1, 0x00, 1);
      s[0] = 0xF9; s[1] = 0; neg_stream("run_ext_overrun", s, 2, 1, 1, 0x00, 1);
      s[0] = 0; s[1] = 0; s[2] = 0; neg_stream("hdr_trunc", s, 3, 1, 1, 0x00, 1);
    }
    /* 32x1 RGBA alpha subheader grammar on a 1x1 image with zero color blocks. */
    { uint8_t s[16]; size_t n = 4;
      memset(s, 0, sizeof s); s[0] = 3; s[1] = 0; s[2] = 0; s[3] = 0;
      s[4] = 0; neg_stream("a_am0_noup", s, n + 1, 1, 1, 0x24, 1);
      s[4] = 1; s[5] = 0x2A; neg_stream("a_am1_valid", s, n + 2, 1, 1, 0x24, 0);
      s[4] = 2; s[5] = 0; neg_stream("a_am2_n1_zero", s, n + 2, 1, 1, 0x24, 0);
      s[4] = 0x82; s[5] = 0; neg_stream("a_am2_n1_field", s, n + 2, 1, 1, 0x24, 1);
      s[4] = 2; s[5] = 0x10; neg_stream("a_am2_high", s, n + 2, 1, 1, 0x24, 1);
      s[4] = 0x07; s[5] = 0; neg_stream("a_am3_slot1_n1", s, n + 1, 1, 1, 0x24, 1);
      s[4] = 0x17; s[5] = 0; neg_stream("a_am3_slot1_n1b", s, n + 1, 1, 1, 0x24, 1);
      s[4] = 0x04; s[5] = 0; neg_stream("a_am0_bits", s, n + 1, 1, 1, 0x24, 1);
      s[4] = 0x05; s[5] = 0; neg_stream("a_am1_bits", s, n + 2, 1, 1, 0x24, 1);
      s[4] = 0x13; s[5] = 0x50; neg_stream("a_am3_valid", s, n + 2, 1, 1, 0x24, 0);
      s[4] = 0x4A; s[5] = 0; s[6] = 0x50; neg_stream("a_am2_valid", s, n + 3, 1, 1, 0x24, 0);
      s[4] = 2; neg_stream("a_am2_trunc", s, n + 1, 1, 1, 0x24, 1);
      s[4] = 0; neg_stream("a_am0_trunc_ok", s, n + 1, 1, 1, 0x24, 1);
    }
    /* trailing byte and truncation of a real stream */
    { size_t n = 3u * 33u * 5u, sn, fi; uint8_t *raw = (uint8_t *)malloc(n), *s = (uint8_t *)malloc(n * 2u + 4096u);
      fillrgb(raw, 33, 5, 0x00, 3);
      sn = qy_yuv_encode(raw, 33, 5, 0x00, s);
      s[sn] = 0; neg_stream("trailing", s, sn + 1u, 33, 5, 0x00, 2);
      for (fi = 0; fi < sn; fi += (fi < 32u || sn - fi < 8u) ? 1u : (unsigned)(sn / 16u + 1u)) {
          neg_stream("truncated", s, fi, 33, 5, 0x00, 1);
      }
      free(raw); free(s);
    }
    /* container negative checks */
    { qoi_next_header h; uint8_t hd[14] = { 'Q','N','C','4', 0x00, 0, 4,0,0,0, 4,0,0,0 }; qoi_next_desc dd; void *p = 0;
      if (qoi_next_parse_header(hd, sizeof hd, &h) != QOI_NEXT_OK || h.format != QOI_NEXT_RGB) fail("parse_rgb", 1, 1, 0, 0, 0); else ok();
      hd[4] = 0x24; if (qoi_next_parse_header(hd, sizeof hd, &h) != QOI_NEXT_OK || h.format != QOI_NEXT_RGBA) fail("parse_rgba", 1, 1, 0, 0, 0); else ok();
      hd[4] = 0x04; if (qoi_next_parse_header(hd, sizeof hd, &h) == QOI_NEXT_OK) fail("parse04_reject", 1, 1, 0, 0, 0); else ok();
      hd[4] = 0x20; if (qoi_next_parse_header(hd, sizeof hd, &h) == QOI_NEXT_OK) fail("parse20_reject", 1, 1, 0, 0, 0); else ok();
      hd[4] = 0x89; if (qoi_next_parse_header(hd, sizeof hd, &h) == QOI_NEXT_OK) fail("parse16x1_reject", 1, 1, 0, 0, 0); else ok();
      hd[4] = 0x00; hd[5] = 1; if (qoi_next_parse_header(hd, sizeof hd, &h) == QOI_NEXT_OK) fail("parse_hflags", 1, 1, 0, 0, 0); else ok();
      hd[5] = 0; hd[6] = 0; if (qoi_next_parse_header(hd, sizeof hd, &h) == QOI_NEXT_OK) fail("parse_dim0", 1, 1, 0, 0, 0); else ok();
      hd[6] = 4; if (qoi_next_decode(hd, 5, &dd, QOI_NEXT_KEEP, &p) == QOI_NEXT_OK) fail("decode_trunc_hdr", 1, 1, 0, 0, 0); else ok();
    }
}
static void test_matrix(void) {
    static const unsigned ws[] = { 1,2,3,4,5,7,8,9,15,16,17,23,31,32,33,47,48,49,63,64,65,95,96,97,127,128,129 };
    static const unsigned hs[] = { 1,2,3,4,5,7 };
    static const unsigned fl[] = { 0x00u, 0x24u };
    size_t wi, hi, fi; int pat;
    for (wi = 0; wi < sizeof ws / sizeof ws[0]; wi++) for (hi = 0; hi < sizeof hs / sizeof hs[0]; hi++) {
        unsigned w = ws[wi], h = ws[hi];
        for (fi = 0; fi < 2u; fi++) {
            unsigned flags = fl[fi];
            size_t n = (size_t)w * h * ((flags & 0x04u) ? 4u : 3u);
            uint8_t *raw = (uint8_t *)malloc(n);
            if (!raw) { fail("alloc", w, h, flags, 0, 0); continue; }
            for (pat = 0; pat < 8; pat++) {
                for (size_t z = 0; z < n; z++) raw[z] = 0; /* patterns needing prior row/left need valid memory */
                fillrgb(raw, w, h, flags, pat);
                roundtrip(w, h, flags, raw, pat, (wi % 7u == 0u && hi == 0u) || (w == 33u && h == 5u));
            }
            free(raw);
        }
    }
    /* 420/422 regression roundtrips */
    { static const unsigned fl420[] = { 0x01u, 0x15u, 0x41u, 0x55u };
      static const unsigned w2[] = { 1,2,15,16,17,31,32,33 }; static const unsigned h2[] = { 1,2,3 };
      size_t a, b, c; int p;
      for (a = 0; a < 4u; a++) for (b = 0; b < 8u; b++) for (c = 0; c < 3u; c++) for (p = 0; p < 3; p++) rt420(w2[b], h2[c], fl420[a], p);
    }
}
static void test_longruns(void) {
    /* long row-zero runs (kind1) across multiple flush tokens */
    { unsigned w = 10000, h = 2; unsigned fl[2] = { 0x00u, 0x24u }; size_t i, fi;
      for (fi = 0; fi < 2u; fi++) { size_t n = (size_t)w * h * ((fl[fi] & 0x04u) ? 4u : 3u);
        uint8_t *raw = (uint8_t *)calloc(n, 1);
        roundtrip(w, h, fl[fi], raw, 0, 0);
        for (i = 0; i < n; i++) raw[i] = 3;
        roundtrip(w, h, fl[fi], raw, 1, 0);
        free(raw);
      }
    }
    /* long cross-row UP runs (kind2): row 0 random, all later rows identical */
    { unsigned w = 64, h = 600; unsigned fl[2] = { 0x00u, 0x24u }; size_t fi, i;
      for (fi = 0; fi < 2u; fi++) { size_t n = (size_t)w * h * ((fl[fi] & 0x04u) ? 4u : 3u);
        uint8_t *raw = (uint8_t *)malloc(n);
        fillrgb(raw, w, h, fl[fi], 3);
        for (i = 0; i < n; i++) raw[i] = raw[i % ((size_t)w * ((fl[fi] & 0x04u) ? 4u : 3u))];
        roundtrip(w, h, fl[fi], raw, 4, 0);
        free(raw);
      }
    }
    /* UP-run colors with changing alpha rows: kind2 achg, 2-block alpha subheader */
    { unsigned w = 64, h = 8; size_t y, x; size_t px = (size_t)w * h;
      uint8_t *raw = (uint8_t *)malloc(px * 4u);
      fillrgb(raw, w, h, 0x24, 3);
      for (y = 1; y < h; y++) for (x = 0; x < w; x++) memcpy(raw + (y * w + x) * 4u, raw + x * 4u, 4u);
      roundtrip(w, h, 0x24, raw, 6, 0);
      for (y = 0; y < h; y++) for (x = 0; x < w; x++) raw[(y * w + x) * 4u + 3u] = (uint8_t)((y * 17u + x) & 255u);
      roundtrip(w, h, 0x24, raw, 6, 0);
      for (y = 0; y < h; y++) for (x = 0; x < w; x++) raw[(y * w + x) * 4u + 3u] = (uint8_t)(y * 11u + 5u);
      roundtrip(w, h, 0x24, raw, 6, 0);
      for (y = 0; y < h; y++) for (x = 0; x < w; x++) raw[(y * w + x) * 4u + 3u] = (uint8_t)rnd();
      roundtrip(w, h, 0x24, raw, 6, 0);
      free(raw);
    }
    /* alpha subheader coverage: am=2 / am=3 two-half cases */
    { static const unsigned ws[] = { 32u, 40u, 48u, 17u, 33u }; size_t wi, y, x;
      for (wi = 0; wi < 5u; wi++) { unsigned w = ws[wi], h = 4; size_t px = (size_t)w * h;
        uint8_t *raw = (uint8_t *)malloc(px * 4u);
        fillrgb(raw, w, h, 0x24, 3);
        for (y = 0; y < h; y++) for (x = 0; x < w; x++) {
            uint8_t *a = raw + (y * w + x) * 4u + 3u;
            if (y == 0) *a = (uint8_t)(x < 16u ? 5u : 9u);
            else if (y == 1) *a = (uint8_t)(x < 16u ? 0u : 9u);
            else if (y == 2) *a = (uint8_t)(x < 16u ? 5u : 5u);
            else *a = 0u;
        }
        roundtrip(w, h, 0x24, raw, 1, 0);
        for (y = 0; y < h; y++) for (x = 0; x < w; x++) raw[(y * w + x) * 4u + 3u] = (uint8_t)((x * 13u + y * 7u) & 255u);
        roundtrip(w, h, 0x24, raw, 2, 0);
        free(raw);
      }
    }
    /* all-alpha-zero hidden RGB must survive */
    { unsigned w = 100, h = 9; size_t px = (size_t)w * h, i;
      uint8_t *raw = (uint8_t *)malloc(px * 4u);
      fillrgb(raw, w, h, 0x24, 3);
      for (i = 0; i < px; i++) raw[i * 4u + 3u] = 0;
      roundtrip(w, h, 0x24, raw, 7, 0);
      free(raw);
    }
}
int main(void) {
    test_matrix();
    test_manual();
    test_longruns();
    printf("EXP24 tests: K1=%d UP=%d checks=%lu failures=%lu\n", QN_RGB_K1, QN_RGB_UP, checks, failures);
    return failures ? 1 : 0;
}
