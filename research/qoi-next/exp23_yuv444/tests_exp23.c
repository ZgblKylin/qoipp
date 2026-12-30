/* tests_exp23.c - correctness/negative tests for exp23 YUV 4:4:4 block codec. */
#define QOI_NEXT_IMPLEMENTATION
#include "qoi_yuv444_exp.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned long checks, failures;
static uint64_t rng_s = 0x9E3779B97F4A7C15ull;
static unsigned rnd(void) { uint64_t x = rng_s; x ^= x >> 12; x ^= x << 25; x ^= x >> 27; rng_s = x; return (unsigned)((x * 2685821657736338717ull) >> 32); }
static void fail(const char *what, unsigned w, unsigned h, unsigned flags, int pat, const char *extra) {
    failures++;
    if (failures <= 30) printf("FAIL %s w=%u h=%u flags=0x%02X pat=%d %s\n", what, w, h, flags, pat, extra ? extra : "");
}
static void ok(void) { checks++; }

/* fill a full-resolution 4:4:4 planar image (Y,U,V[,A]) */
static void fill444(uint8_t *raw, unsigned w, unsigned h, unsigned flags, int pat) {
    size_t px = (size_t)w * h, i;
    int alpha = (flags & 0x10u) != 0;
    uint8_t *Y = raw, *U = raw + px, *V = U + px, *A = alpha ? V + px : 0;
    for (i = 0; i < px; i++) {
        unsigned x = (unsigned)(i % w), y = (unsigned)(i / w);
        switch (pat) {
        case 0: Y[i] = 0; U[i] = 0; V[i] = 0; if (A) A[i] = 0; break;
        case 1: Y[i] = 37; U[i] = 128; V[i] = 99; if (A) A[i] = 7; break;
        case 2: Y[i] = (uint8_t)((x * 5u + y * 3u) & 255u); U[i] = (uint8_t)(128u + (x & 63u) - 32u); V[i] = (uint8_t)(96u + (y * 7u)); if (A) A[i] = (uint8_t)(30u + (x & 15u) + (y & 7u)); break;
        case 3: Y[i] = (uint8_t)rnd(); U[i] = (uint8_t)rnd(); V[i] = (uint8_t)rnd(); if (A) A[i] = (uint8_t)rnd(); break;
        case 4: Y[i] = (uint8_t)(y ? Y[i % w] : rnd()); U[i] = (uint8_t)(y ? U[i % w] : rnd()); V[i] = (uint8_t)(y ? V[i % w] : rnd()); if (A) A[i] = (uint8_t)(y ? A[i % w] : rnd()); break;
        case 5: { unsigned b = y ? Y[(size_t)(y - 1u) * w + x] : 100u; Y[i] = (uint8_t)(b + (int)(rnd() % 5u) - 2); U[i] = (uint8_t)(128u + (int)(rnd() % 3u) - 1); V[i] = (uint8_t)(96u + (int)(rnd() % 3u) - 1); if (A) A[i] = (uint8_t)(y ? A[(size_t)(y - 1u) * w + x] : 0u); break; }
        case 6: Y[i] = (uint8_t)rnd(); U[i] = (uint8_t)rnd(); V[i] = (uint8_t)rnd(); if (A) A[i] = (i % 97u == 0u) ? (uint8_t)rnd() : 0u; break;
        default: Y[i] = (uint8_t)rnd(); U[i] = (uint8_t)rnd(); V[i] = (uint8_t)rnd(); if (A) A[i] = 0; break;
        }
    }
}
static int roundtrip444(unsigned w, unsigned h, unsigned flags, const uint8_t *raw, int pat, int container) {
    size_t px = (size_t)w * h, n = px * ((flags & 0x10u) ? 4u : 3u), cap = n * 2u + 4096u, sn;
    uint8_t *s = (uint8_t *)malloc(cap), *d = (uint8_t *)malloc(n + 64u);
    int r;
    if (!s || !d) { free(s); free(d); fail("alloc", w, h, flags, pat, 0); return 0; }
    sn = qy_yuv_encode(raw, w, h, flags, s);
    memset(d, 0xA5, n + 64u);
    r = qy_yuv_decode(s, sn, w, h, flags, d);
    if (r != 0) fail("decode_rc", w, h, flags, pat, "headerless");
    else if (memcmp(d, raw, n) != 0) fail("roundtrip", w, h, flags, pat, "headerless");
    else ok();
    free(s); free(d);
    if (container) {
        qoi_next_desc desc, got;
        uint8_t *cs = 0, *cd = 0;
        size_t cn = 0;
        uint32_t fmt = flags == 0x81u ? QOI_NEXT_I444 : flags == 0x95u ? QOI_NEXT_YUVA444P
            : flags == 0x89u ? QOI_NEXT_I444_16 : QOI_NEXT_YUVA444P_16;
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
    /* 32x1 YUVA width 1 height 1: header kind3 all fields zero; alpha subheader follows. */
    { uint8_t s[16]; size_t n = 0;
      s[0] = 3; s[1] = 0; s[2] = 0; s[3] = 0; n = 4; s[4] = 0; neg_stream("a32_am0_noup", s, n + 1, 1, 1, 0x95, 9);
      s[4] = 1; s[5] = 0x2A; neg_stream("a32_am1_valid", s, n + 2, 1, 1, 0x95, 0);
      s[4] = 2; s[5] = 0; neg_stream("a32_am2_n1field_zero", s, n + 2, 1, 1, 0x95, 0);
      s[4] = 0x82; s[5] = 0; neg_stream("a32_am2_field1", s, n + 2, 1, 1, 0x95, 1);
      s[4] = 2; s[5] = 0x10; neg_stream("a32_am2_high", s, n + 2, 1, 1, 0x95, 1);
      s[4] = 0x07; s[5] = 0; neg_stream("a32_am3_slot1_n1", s, n + 1, 1, 1, 0x95, 1);
      s[4] = 0x17; s[5] = 0; neg_stream("a32_am3_bit2", s, n + 1, 1, 1, 0x95, 1);
      s[4] = 0x04; s[5] = 0; neg_stream("a32_am0_bits", s, n + 1, 1, 1, 0x95, 1);
      s[4] = 0x05; s[5] = 0; neg_stream("a32_am1_bits", s, n + 2, 1, 1, 0x95, 1);
      s[4] = 0x13; s[5] = 0x50; neg_stream("a32_am3_valid", s, n + 2, 1, 1, 0x95, 0);
      s[4] = 0x4A; s[5] = 0; s[6] = 0x50; neg_stream("a32_am2_valid", s, n + 3, 1, 1, 0x95, 0);
      s[4] = 2; neg_stream("a32_am2_trunc", s, n + 1, 1, 1, 0x95, 1);
      neg_stream("a32_hdr_trunc", s, 3, 1, 1, 0x95, 1);
    }
    /* 32x1 empty second-half fields must be zero when W <= 16. */
    { uint8_t s[8]; s[0] = 0; s[1] = 0; s[2] = 0; s[3] = 0; neg_stream("h32_empty_ok", s, 4, 1, 1, 0x81, 0);
      s[0] = 0x80; neg_stream("h32_empty_y1", s, 4, 1, 1, 0x81, 1); s[0] = 0;
      s[2] = 0x02; neg_stream("h32_empty_u1", s, 4, 1, 1, 0x81, 1); s[2] = 0;
      s[3] = 0x08; neg_stream("h32_empty_v1", s, 4, 1, 1, 0x81, 1); s[3] = 0;
      s[3] = 0x08; neg_stream("h32_empty_v1_ya", s, 4, 1, 1, 0x95, 1); s[3] = 0;
      s[0] = 3; neg_stream("h32_kind3_noa", s, 4, 1, 1, 0x81, 1); s[0] = 0;
      s[0] = 0x02; neg_stream("k2_ok", s, 1, 1, 1, 0x81, 0);
      s[0] = 0x06; neg_stream("k2_reserved_bit2", s, 1, 1, 1, 0x81, 1);
      s[0] = 0x22; neg_stream("k2_reserved_bit5", s, 1, 1, 1, 0x81, 1);
      s[0] = 0x42; neg_stream("k2_reserved_bit6", s, 1, 1, 1, 0x81, 1);
      s[0] = 0x82; neg_stream("k2_reserved_bit7", s, 1, 1, 1, 0x81, 1);
      s[0] = 0x12; neg_stream("k2_yup_first_row", s, 1, 1, 1, 0x81, 1);
      s[0] = 0x0A; neg_stream("k2_achg_noa", s, 1, 1, 1, 0x81, 1);
      s[0] = 0x11; neg_stream("run_overrun", s, 1, 1, 1, 0x81, 1);
      s[0] = 0x01; neg_stream("run_zero_count", s, 1, 1, 1, 0x81, 1);
      s[0] = 0x0D; neg_stream("run_up_first_row", s, 1, 1, 1, 0x81, 1);
      s[0] = 0xF9; neg_stream("run_ext_trunc", s, 1, 1, 1, 0x81, 1);
      s[0] = 0xF9; s[1] = 0; neg_stream("run_ext_overrun", s, 2, 1, 1, 0x81, 1);
    }
    /* 16x1 reserved bits and merged alpha field. */
    { uint8_t s[8]; s[0] = 0; s[1] = 0; s[2] = 0; neg_stream("h16_ok", s, 3, 1, 1, 0x89, 0);
      s[2] = 1; neg_stream("h16_bits17", s, 3, 1, 1, 0x89, 1); s[2] = 0;
      s[2] = 0x40; neg_stream("h16_bits22", s, 3, 1, 1, 0x89, 1); s[2] = 0;
      s[2] = 0x80; neg_stream("h16_bits23", s, 3, 1, 1, 0x89, 1); s[2] = 0;
      s[0] = 3; s[2] = 0; neg_stream("h16_kind3_noa", s, 3, 1, 1, 0x89, 1); s[0] = 0;
      s[0] = 0; s[2] = 1; neg_stream("h16a_kind0_bits17", s, 3, 1, 1, 0x9D, 1); s[2] = 0;
      s[2] = 0x40; neg_stream("h16a_bits22", s, 3, 1, 1, 0x9D, 1); s[0] = 0; s[2] = 0;
      s[0] = 3; s[1] = 0; s[2] = 0x24; s[3] = 0x50; neg_stream("h16a_kind3_valid", s, 4, 1, 1, 0x9D, 0);
      s[2] = 0x64; neg_stream("h16a_kind3_bit22", s, 4, 1, 1, 0x9D, 1);
      s[2] = 0xA4; neg_stream("h16a_kind3_bit23", s, 4, 1, 1, 0x9D, 1);
      s[0] = 0x02; s[1] = 0; s[2] = 0; neg_stream("h16_k2_ok", s, 1, 1, 1, 0x89, 0);
      s[0] = 0x12; neg_stream("h16_k2_yup_first", s, 1, 1, 1, 0x89, 1);
      s[0] = 0x0A; s[1] = 2; neg_stream("h16a_k2_am2", s, 2, 1, 1, 0x9D, 1);
      s[0] = 0x0A; s[1] = 0x07; neg_stream("h16a_k2_am3_bit2", s, 2, 1, 1, 0x9D, 1);
      s[0] = 0x0A; s[1] = 0; neg_stream("h16a_k2_am0_noup", s, 2, 1, 1, 0x9D, 1);
      s[0] = 0x0A; s[1] = 1; s[2] = 0x33; neg_stream("h16a_k2_am1_valid", s, 3, 1, 1, 0x9D, 0);
      s[0] = 0x0A; s[1] = 0x13; s[2] = 0x50; neg_stream("h16a_k2_am3_valid", s, 3, 1, 1, 0x9D, 0);
      s[0] = 0x0A; s[1] = 0x93; s[2] = 0x50; neg_stream("h16a_k2_am3_slot0", s, 3, 1, 1, 0x9D, 0);
    }
    /* trailing byte and truncation of a real stream */
    { uint8_t raw[3 * 33 * 5], *s; size_t n = sizeof raw, sn, i; s = (uint8_t *)malloc(n * 2u + 4096u);
      unsigned flags[4] = { 0x81u, 0x95u, 0x89u, 0x9Du };
      for (i = 0; i < 4u; i++) { unsigned fi; uint8_t *buf = (uint8_t *)malloc(4u * n);
        (void)raw; memset(buf, 0, 4u * n); fill444(buf, 33, 5, flags[i], 3);
        sn = qy_yuv_encode(buf, 33, 5, flags[i], s);
        s[sn] = 0; neg_stream("trailing", s, sn + 1u, 33, 5, flags[i], 2);
        for (fi = 0; fi < sn; fi += (fi < 32u || sn - fi < 8u) ? 1u : (unsigned)(sn / 16u + 1u)) {
            neg_stream("truncated", s, fi, 33, 5, flags[i], 1);
        }
        free(buf);
      }
      free(s);
    }
    /* container negative checks */
    { qoi_next_header h; uint8_t hd[14] = { 'Q','N','C','4', 0x81, 0, 4,0,0,0, 4,0,0,0 }; qoi_next_desc dd; void *p = 0;
      if (qoi_next_parse_header(hd, sizeof hd, &h) != QOI_NEXT_OK || h.format != QOI_NEXT_I444) fail("parse444", 1, 1, 0x81, 0, 0); else ok();
      hd[4] = 0x83; if (qoi_next_parse_header(hd, sizeof hd, &h) == QOI_NEXT_OK) fail("parse83_reject", 1, 1, 0, 0, 0); else ok();
      hd[4] = 0x91; if (qoi_next_parse_header(hd, sizeof hd, &h) == QOI_NEXT_OK) fail("parse91_reject", 1, 1, 0, 0, 0); else ok();
      hd[4] = 0x81; hd[5] = 1; if (qoi_next_parse_header(hd, sizeof hd, &h) == QOI_NEXT_OK) fail("parse_hflags", 1, 1, 0, 0, 0); else ok();
      hd[5] = 0; if (qoi_next_decode(hd, 5, &dd, QOI_NEXT_KEEP, &p) == QOI_NEXT_OK) fail("decode_trunc_hdr", 1, 1, 0, 0, 0); else ok();
    }
}
static void test_matrix(void) {
    static const unsigned ws[] = { 1,2,3,4,5,7,8,9,15,16,17,23,31,32,33,47,48,49,63,64,65,95,96,97,127,128,129 };
    static const unsigned hs[] = { 1,2,3,4,5,7 };
    static const unsigned fl444[] = { 0x81u, 0x95u, 0x89u, 0x9Du };
    size_t wi, hi, fi; int pat;
    for (wi = 0; wi < sizeof ws / sizeof ws[0]; wi++) for (hi = 0; hi < sizeof hs / sizeof hs[0]; hi++) {
        unsigned w = ws[wi], h = hs[hi];
        for (fi = 0; fi < 4u; fi++) {
            unsigned flags = fl444[fi];
            size_t n = (size_t)w * h * ((flags & 0x10u) ? 4u : 3u);
            uint8_t *raw = (uint8_t *)malloc(n);
            if (!raw) { fail("alloc", w, h, flags, 0, 0); continue; }
            for (pat = 0; pat < 8; pat++) {
                fill444(raw, w, h, flags, pat);
                roundtrip444(w, h, flags, raw, pat, (wi % 7u == 0u && hi == 0u));
            }
            free(raw);
        }
    }
    /* 420/422 regression roundtrips */
    { static const unsigned fl[] = { 0x01u, 0x15u, 0x41u, 0x55u };
      static const unsigned w2[] = { 1,2,15,16,17,31,32,33 }; static const unsigned h2[] = { 1,2,3 };
      size_t a, b, c; int p;
      for (a = 0; a < 4u; a++) for (b = 0; b < 8u; b++) for (c = 0; c < 3u; c++) for (p = 0; p < 3; p++) rt420(w2[b], h2[c], fl[a], p);
    }
}
static void test_longruns(void) {
    /* long row-zero runs (kind1) across multiple flush tokens */
    { unsigned w = 10000, h = 2; unsigned flags[4] = { 0x81u, 0x95u, 0x89u, 0x9Du }; size_t i, fi;
      for (fi = 0; fi < 4u; fi++) { size_t n = (size_t)w * h * ((flags[fi] & 0x10u) ? 4u : 3u);
        uint8_t *raw = (uint8_t *)calloc(n, 1);
        roundtrip444(w, h, flags[fi], raw, 0, 0);
        for (i = 0; i < n; i++) raw[i] = 3;
        roundtrip444(w, h, flags[fi], raw, 1, 0);
        free(raw);
      }
    }
    /* long cross-row UP runs (kind2): row 0 random, all later rows identical (W=64,H=600) */
    { unsigned w = 64, h = 600; unsigned flags[4] = { 0x81u, 0x95u, 0x89u, 0x9Du }; size_t fi, x, y;
      for (fi = 0; fi < 4u; fi++) { size_t n = (size_t)w * h * ((flags[fi] & 0x10u) ? 4u : 3u);
        uint8_t *raw = (uint8_t *)malloc(n);
        fill444(raw, w, h, flags[fi], 3);
        for (y = 1; y < h; y++) for (x = 0; x < w; x++) {
            raw[(size_t)y * w + x] = raw[x];
            raw[(size_t)w * h + (size_t)y * w + x] = raw[(size_t)w * h + x];
            raw[2 * (size_t)w * h + (size_t)y * w + x] = raw[2 * (size_t)w * h + x];
            if (flags[fi] & 0x10u) raw[3 * (size_t)w * h + (size_t)y * w + x] = raw[3 * (size_t)w * h + x];
        }
        roundtrip444(w, h, flags[fi], raw, 4, 0);
        free(raw);
      }
    }
    /* UP-run YUV with changing alpha rows: kind2 token with achg=1, 32x1 uses 2-block alpha,
     * 16x1 uses alpha1 (am=1 constant rows and am=3 random rows). */
    { unsigned w = 64, h = 8; unsigned flags[2] = { 0x95u, 0x9Du }; size_t fi, y, x;
      for (fi = 0; fi < 2u; fi++) { size_t px = (size_t)w * h; uint8_t *raw = (uint8_t *)malloc(px * 4u);
        fill444(raw, w, h, flags[fi], 3);
        for (y = 0; y < h; y++) for (x = 0; x < w; x++) {
            raw[(size_t)w * h + (size_t)y * w + x] = raw[x];
            raw[2 * px + (size_t)y * w + x] = raw[2 * px + x];
            raw[3 * px + (size_t)y * w + x] = (uint8_t)((y * 17u + x) & 255u);
        }
        roundtrip444(w, h, flags[fi], raw, 6, 0);
        for (y = 0; y < h; y++) for (x = 0; x < w; x++) raw[3 * px + (size_t)y * w + x] = (uint8_t)(y * 11u + 5u);
        roundtrip444(w, h, flags[fi], raw, 6, 0);
        for (y = 0; y < h; y++) for (x = 0; x < w; x++) raw[3 * px + (size_t)y * w + x] = (uint8_t)rnd();
        roundtrip444(w, h, flags[fi], raw, 6, 0);
        free(raw);
      }
    }
    /* alpha subheader coverage: am=2 / am=3 two-half cases on 32x1, alpha1 on 16x1 */
    { unsigned flags[4] = { 0x95u, 0x9Du, 0x81u, 0x89u }; size_t fi, x, y;
      static const unsigned ws[] = { 32u, 40u, 48u, 17u, 33u }; size_t wi;
      for (fi = 0; fi < 4u; fi++) for (wi = 0; wi < 5u; wi++) { unsigned w = ws[wi], h = 4; size_t px = (size_t)w * h;
        uint8_t *raw = (uint8_t *)malloc(px * ((flags[fi] & 0x10u) ? 4u : 3u));
        fill444(raw, w, h, flags[fi], 3);
        if (flags[fi] & 0x10u) {
            for (y = 0; y < h; y++) for (x = 0; x < w; x++) {
                uint8_t *a = raw + 3 * px + (size_t)y * w + x;
                if (y == 0) *a = (uint8_t)(x < 16u ? 5u : 9u);
                else if (y == 1) *a = (uint8_t)(x < 16u ? 0u : 9u);
                else if (y == 2) *a = (uint8_t)(x < 16u ? 5u : 5u);
                else *a = (uint8_t)(x < 16u ? 0u : 0u);
            }
            roundtrip444(w, h, flags[fi], raw, 1, 0);
            for (y = 0; y < h; y++) for (x = 0; x < w; x++) raw[3 * px + (size_t)y * w + x] = (uint8_t)((x * 13u + y * 7u) & 255u);
            roundtrip444(w, h, flags[fi], raw, 2, 0);
        }
        free(raw);
      }
    }
    /* all-alpha-zero hidden YUV must survive */
    { unsigned w = 100, h = 9; unsigned flags[4] = { 0x95u, 0x9Du, 0x81u, 0x89u }; size_t fi;
      for (fi = 0; fi < 4u; fi++) { size_t px = (size_t)w * h; uint8_t *raw = (uint8_t *)malloc(px * ((flags[fi] & 0x10u) ? 4u : 3u));
        fill444(raw, w, h, flags[fi], 3);
        if (flags[fi] & 0x10u) memset(raw + 3 * px, 0, px);
        roundtrip444(w, h, flags[fi], raw, 7, 0);
        free(raw);
      }
    }
}
int main(void) {
    test_matrix();
    test_manual();
    test_longruns();
    printf("EXP23 tests: checks=%lu failures=%lu\n", checks, failures);
    return failures ? 1 : 0;
}
