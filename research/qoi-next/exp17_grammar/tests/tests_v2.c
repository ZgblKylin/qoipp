/* tests_v2.c - QNC3 v2 syntax prototype self-tests (exp17-grammar). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#define QOI_NEXT_IMPLEMENTATION
#include "qoi_next_v2.h"

static int g_cases, g_fail, g_neg, g_negfail;
static uint64_t g_rs = 0x9E3779B97F4A7C15ull;
static uint32_t rnd32(void) { g_rs ^= g_rs << 13; g_rs ^= g_rs >> 7; g_rs ^= g_rs << 17; return (uint32_t)(g_rs >> 32); }
static const char *fname(uint32_t f) { static const char *n[4] = {"rgb24","rgba32","i420","yuva420p"}; return f < 4 ? n[f] : "?"; }
static size_t raw_n(uint32_t fmt, uint32_t w, uint32_t h) {
    uint64_t cw = ((uint64_t)w + 1) / 2, ch = ((uint64_t)h + 1) / 2;
    if (fmt == 0) return (size_t)((uint64_t)w * h * 3);
    if (fmt == 1) return (size_t)((uint64_t)w * h * 4);
    return (size_t)((uint64_t)w * h + 2 * cw * ch + (fmt == 3 ? (uint64_t)w * h : 0));
}
static void put32le(uint8_t *p, uint32_t v) { p[0]=(uint8_t)v; p[1]=(uint8_t)(v>>8); p[2]=(uint8_t)(v>>16); p[3]=(uint8_t)(v>>24); }
static uint32_t phash(uint32_t x, uint32_t y, uint32_t s) {
    uint32_t v = x * 0x9E3779B1u ^ y * 0x85EBCA77u ^ s * 0xC2B2AE3Du;
    v ^= v >> 15; v *= 0x2C1B3C6Du; v ^= v >> 12; v *= 0x297A2D39u; v ^= v >> 15; return v;
}
static uint8_t hv(uint32_t x, uint32_t y, uint32_t s, uint32_t k) { return (uint8_t)(phash(x, y, s) >> (8u * (k & 3u))); }

static void fill_rgb(uint8_t *p, uint32_t w, uint32_t h, int nch, int pat) {
    uint32_t x, y;
    for (y = 0; y < h; y++) for (x = 0; x < w; x++) {
        uint8_t *q = p + ((size_t)y * w + x) * (size_t)nch;
        unsigned r = 0, g = 0, b = 0, a = 255;
        switch (pat) {
            case 0: r = g = b = 0; a = 0; break;
            case 1: r = g = b = 255; a = 255; break;
            case 2: r = hv(x, y, 11, 0); g = hv(x, y, 11, 1); b = hv(x, y, 11, 2); a = 0; break;
            case 3: r = hv(x, y, 21, 0); g = hv(x, y, 21, 1); b = hv(x, y, 21, 2); a = 255; break;
            case 4: r = hv(0, y, 31, 0); g = hv(0, y, 31, 1); b = hv(0, y, 31, 2); a = 255; break;
            case 5: r = (uint8_t)rnd32(); g = (uint8_t)rnd32(); b = (uint8_t)rnd32(); a = 0; break;
            case 6: r = (uint8_t)(rnd32() & 3); g = (uint8_t)(rnd32() & 3); b = (uint8_t)(rnd32() & 3); a = (uint8_t)(rnd32() & 3); break;
            case 7: if (((x * 7u + y * 13u) % 97u) == 0) { r = hv(x, y, 41, 0); g = hv(x, y, 41, 1); b = hv(x, y, 41, 2); a = 0; } else { r = g = b = 0; a = 0; } break;
            default: r = (uint8_t)(x * 3 + y * 5); g = (uint8_t)(x * 5 + y * 3); b = (uint8_t)(x * 7 + y * 11); a = ((x + y) & 1u) ? 0 : 255; break;
        }
        q[0] = (uint8_t)r; q[1] = (uint8_t)g; q[2] = (uint8_t)b; if (nch == 4) q[3] = (uint8_t)a;
    }
}
static uint8_t yuv_val(int pat, int pl, uint32_t x, uint32_t y) {
    switch (pat) {
        case 0: return 0;
        case 1: return 200;
        case 2: return hv(x, y, (uint32_t)pl * 13u + 5u, (x + y + (uint32_t)pl) & 3u);
        case 3: return hv(x, y, (uint32_t)pl * 17u + 1u, 0);
        case 4: return hv(0, 0, (uint32_t)pl * 17u + 3u, 1);
        case 5: return (uint8_t)rnd32();
        case 6: return (uint8_t)(rnd32() & 3);
        case 7: return (((x * 7u + y * 13u + (uint32_t)pl * 31u) % 97u) == 0) ? hv(x, y, (uint32_t)pl + 9u, 0) : 0;
        default: return (uint8_t)(pl == 0 ? (x * 3u + y * 5u) : (pl == 1 ? 40u : 200u));
    }
}
static uint8_t a_val(int pat, uint32_t x, uint32_t y) {
    switch (pat) {
        case 0: return 0;
        case 1: return 200;
        case 2: return 0;
        case 3: return 255;
        case 4: return 255;
        case 5: return (uint8_t)rnd32();
        case 6: return (uint8_t)(rnd32() & 3);
        case 7: return 255;
        default: return ((x / 8u + y / 4u) & 1u) ? 0 : 255;
    }
}
static void fill_raw(uint8_t *raw, uint32_t fmt, uint32_t w, uint32_t h, int pat) {
    if (fmt <= 1) { fill_rgb(raw, w, h, fmt == 0 ? 3 : 4, pat); return; }
    { uint32_t cw = (w + 1) / 2, ch = (h + 1) / 2, x, y; int yuva = fmt == 3;
      uint8_t *Y = raw, *U = raw + (size_t)w * h, *V = U + (size_t)cw * ch, *A = yuva ? V + (size_t)cw * ch : 0;
      for (y = 0; y < h; y++) for (x = 0; x < w; x++) { Y[(size_t)y * w + x] = yuv_val(pat, 0, x, y); if (A) A[(size_t)y * w + x] = a_val(pat, x, y); }
      for (y = 0; y < ch; y++) for (x = 0; x < cw; x++) { U[(size_t)y * cw + x] = yuv_val(pat, 1, x, y); V[(size_t)y * cw + x] = yuv_val(pat, 2, x, y); } }
}
static size_t mk(uint8_t *b, uint8_t flag, uint32_t w, uint32_t h, const uint8_t *pl, size_t n) {
    memcpy(b, "QNC3", 4); b[4] = flag; b[5] = 0; put32le(b + 6, w); put32le(b + 10, h);
    if (n) memcpy(b + 14, pl, n);
    return 14 + n;
}
static int expect_fail(const char *name, const uint8_t *s, size_t n) {
    qoi_next_desc d; void *out = (void *)0x1; int r;
    memset(&d, 0xAA, sizeof d);
    r = qoi_next_decode(s, n, &d, QOI_NEXT_KEEP, &out);
    g_neg++;
    if (r == QOI_NEXT_OK || out != 0 || d.width || d.height || d.format || d.colorspace || d.flags) {
        printf("NEG-FAIL %-34s r=%d out=%p size=%zu\n", name, r, out, n);
        if (r == QOI_NEXT_OK && out) free(out);
        g_negfail++; return 1;
    }
    return 0;
}
static int expect_ok(const char *name, const uint8_t *s, size_t n, const uint8_t *want, size_t wn) {
    qoi_next_desc d; void *out = 0; int r;
    g_cases++;
    memset(&d, 0xAA, sizeof d);
    r = qoi_next_decode(s, n, &d, QOI_NEXT_KEEP, &out);
    if (r != QOI_NEXT_OK || !out) { printf("OK-FAIL %-34s r=%d size=%zu\n", name, r, n); g_fail++; if (out) free(out); return 1; }
    if (wn && memcmp(want, out, wn)) { size_t k; for (k = 0; k < wn && ((uint8_t *)out)[k] == want[k]; k++) ; printf("OK-MISMATCH %-34s at %zu got %u want %u\n", name, k, ((uint8_t *)out)[k], want[k]); g_fail++; free(out); return 1; }
    free(out); return 0;
}

static int roundtrip(uint32_t w, uint32_t h, uint32_t fmt, int pat) {
    size_t rn = raw_n(fmt, w, h), n1 = 0, n2 = 0;
    uint8_t *raw = (uint8_t *)malloc(rn ? rn : 1), *s1 = 0, *s2 = 0; int r, fail = 0; qoi_next_desc d, dd; void *out = 0;
    g_cases++;
    if (!raw) return 0;
    fill_raw(raw, fmt, w, h, pat);
    memset(&d, 0, sizeof d); d.width = w; d.height = h; d.format = fmt;
    r = qoi_next_encode(raw, &d, &s1, &n1);
    if (r != QOI_NEXT_OK || !s1 || n1 < 14) { printf("RT-ENC-FAIL %ux%u %s pat=%d r=%d\n", w, h, fname(fmt), pat, r); fail = 1; goto done; }
    r = qoi_next_encode(raw, &d, &s2, &n2);
    if (r != QOI_NEXT_OK || n2 != n1 || (n1 && memcmp(s1, s2, n1))) { printf("RT-NONDET %ux%u %s pat=%d\n", w, h, fname(fmt), pat); fail = 1; goto done; }
    r = qoi_next_decode(s1, n1, &dd, QOI_NEXT_KEEP, &out);
    if (r != QOI_NEXT_OK || !out) { printf("RT-DEC-FAIL %ux%u %s pat=%d r=%d n1=%zu\n", w, h, fname(fmt), pat, r, n1); fail = 1; goto done; }
    if (dd.width != w || dd.height != h || dd.format != fmt) { printf("RT-DESC-FAIL %ux%u %s pat=%d\n", w, h, fname(fmt), pat); fail = 1; goto done; }
    if (rn && memcmp(raw, out, rn)) { size_t k; for (k = 0; k < rn && ((uint8_t*)out)[k] == raw[k]; k++) ; printf("RT-MISMATCH %ux%u %s pat=%d at %zu got %u want %u\n", w, h, fname(fmt), pat, k, ((uint8_t*)out)[k], raw[k]); fail = 1; goto done; }
    free(out); out = 0;
    { qoi_next_desc d2; r = qoi_next_decode(s1, n1 - 1, &d2, QOI_NEXT_KEEP, &out); if (r == QOI_NEXT_OK || out) { printf("RT-TRUNC-ACCEPT %ux%u %s pat=%d\n", w, h, fname(fmt), pat); fail = 1; if (out) free(out); out = 0; } }
    { uint8_t *tr = (uint8_t *)malloc(n1 + 1); if (tr) { qoi_next_desc d4; memcpy(tr, s1, n1); tr[n1] = 0; r = qoi_next_decode(tr, n1 + 1, &d4, QOI_NEXT_KEEP, &out); if (r == QOI_NEXT_OK || out) { printf("RT-TRAILING-ACCEPT %ux%u %s pat=%d\n", w, h, fname(fmt), pat); fail = 1; if (out) free(out); out = 0; } free(tr); } }
done:
    if (fail) g_fail++;
    free(out); free(raw); free(s1); free(s2);
    return fail;
}

/* ---------- HALF_FIXED direct block tests ---------- */
static void test_half_direct(void) {
    unsigned n, it; uint8_t buf[64];
    for (it = 0; it < 4000; it++) {
        uint64_t d0, d1; QnPlan pl; const uint8_t *p, *end; uint64_t r0, r1;
        unsigned mode = it % 5;
        d0 = ((uint64_t)rnd32() << 32) | rnd32(); d1 = ((uint64_t)rnd32() << 32) | rnd32();
        n = 1u + (it % 16u);
        if (mode == 0) { d0 &= 0x0101010101010101ull * 0x00FF00FFu; d1 &= 0x0F0F0F0F0F0F0F0Full; }
        else if (mode == 1) { d0 &= 0x00000000000000FFull; d1 = 0; }
        else if (mode == 2) { d0 = 0; d1 &= 0x0101010101010101ull * 0xFF; }
        else if (mode == 3) { d0 &= 0x7F7F7F7F7F7F7F7Full; d1 &= 0x7F7F7F7F7F7F7F7Full; }
        d0 &= qn_lomask(n); d1 &= qn_himask(n);
        if (n <= 8u) d1 = 0;
        qn_plan(&pl, d0, d1, n, 1);
        g_cases++;
        if (pl.tag == 12u && n <= 8u) { printf("HALF-PLAN-SHORT n=%u\n", n); g_fail++; continue; }
        p = buf; end = buf + sizeof buf;
        p = qn_emit(buf, &pl, n, 0);
        { const uint8_t *q = buf; uint64_t a, b;
          if (!qn_get_block(&q, end, pl.tag, n, &a, &b, 0)) { printf("HALF-GET-FAIL n=%u tag=%u\n", n, pl.tag); g_fail++; continue; }
          if (q != p) { printf("HALF-CONSUME n=%u tag=%u d=%ld\n", n, pl.tag, (long)(q - p)); g_fail++; }
          if (a != d0 || b != d1) { printf("HALF-MISMATCH n=%u tag=%u\n", n, pl.tag); g_fail++; }
          r0 = a; r1 = b; (void)r0; (void)r1;
        }
        if (pl.tag == 12u) {
            unsigned w0 = buf[0] & 15u, w1 = buf[0] >> 4, m = n - 8u, cost = 1u + w0 + (m * w1 + 7u) / 8u;
            if (w0 > 8u || w1 > 8u || cost != pl.cost || (size_t)(p - buf) != cost) { printf("HALF-HDR n=%u hdr=%02x cost=%u/%u len=%ld\n", n, buf[0], pl.cost, cost, (long)(p - buf)); g_fail++; }
        }
    }
    /* illegal n<=8 and w>8 */
    { static const uint8_t bad[][1] = {{0x00},{0x11},{0x88},{0x99},{0x09},{0x90}}; unsigned bi; const uint8_t *q; uint64_t a, b; uint8_t bbuf[2];
      for (bi = 0; bi < sizeof bad / sizeof bad[0]; bi++) {
        bbuf[0] = bad[bi][0]; bbuf[1] = 0;
        for (n = 1; n <= 8u; n++) { q = bbuf; g_neg++; if (qn_get_block(&q, bbuf + 2, 12u, n, &a, &b, 0)) { printf("HALF-ACCEPT-SHORT n=%u hdr=%02x\n", n, bbuf[0]); g_negfail++; } }
        if (bad[bi][0] >> 4 > 8u || (bad[bi][0] & 15u) > 8u) {
            q = bbuf; g_neg++; if (qn_get_block(&q, bbuf + 2, 12u, 16u, &a, &b, 0)) { printf("HALF-ACCEPT-WIDE hdr=%02x\n", bbuf[0]); g_negfail++; }
        }
      }
      /* w=0 halves legal: header 0x00, n=9..16 -> all zero */
      for (n = 9; n <= 16u; n++) { uint8_t z = 0; q = &z; g_cases++; if (!qn_get_block(&q, &z + 1, 12u, n, &a, &b, 0) || a || b || q != &z + 1) { printf("HALF-ZERO-FAIL n=%u\n", n); g_fail++; } }
    }
}

/* ---------- public HALF_FIXED / tag12 tests ---------- */
static void test_half_public(void) {
    uint8_t b[128], pl[32], want[64]; size_t n;
    memset(pl, 0, sizeof pl);
    pl[0] = 0x60; pl[1] = 0x00; pl[2] = 0x10; pl[3] = 0x00; n = mk(b, 0x00, 16, 1, pl, 4);
    memset(want, 0, sizeof want);
    for (unsigned i = 8; i < 16u; i++) want[3u * i] = (uint8_t)(256u - (i - 7u));
    expect_ok("rgb_half_n16_w0_0_w1_1", b, n, want, 48);
    memset(pl, 0, sizeof pl); pl[0] = 0x60; pl[1] = 0x00; pl[2] = 0x99; n = mk(b, 0x00, 16, 1, pl, 3);
    expect_fail("rgb_half_w9", b, n);
    pl[2] = 0x09; n = mk(b, 0x00, 16, 1, pl, 3); expect_fail("rgb_half_w0_9", b, n);
    pl[2] = 0x90; n = mk(b, 0x00, 16, 1, pl, 3); expect_fail("rgb_half_w1_9", b, n);
    memset(pl, 0, sizeof pl); pl[0] = 0x60; pl[1] = 0x00; pl[2] = 0x11; n = mk(b, 0x00, 8, 1, pl, 3); expect_fail("rgb_half_n8", b, n);
    n = mk(b, 0x00, 4, 1, pl, 3); expect_fail("rgb_half_n4", b, n);
    /* encoder should emit HALF_FIXED for the engineered 16x1 RGB image */
    { uint8_t raw[48]; qoi_next_desc d; uint8_t *s = 0; size_t sn = 0; int r;
      memset(raw, 0, sizeof raw);
      for (unsigned i = 0; i < 8u; i++) raw[3u * (8u + i)] = (i & 1u) ? 0u : 7u;
      memset(&d, 0, sizeof d); d.width = 16; d.height = 1; d.format = 0;
      r = qoi_next_encode(raw, &d, &s, &sn);
      g_cases++;
      if (r != QOI_NEXT_OK || sn < 18) { printf("HALF-ENC-FAIL r=%d sn=%zu\n", r, sn); g_fail++; }
      else {
          unsigned h16 = s[14] | ((unsigned)s[15] << 8), t0 = (h16 >> 3) & 15u;
          if (t0 != 12u || s[16] != 0x40) { printf("HALF-ENC-NOT-CHOSEN t0=%u hdr=%02x sn=%zu\n", t0, s[16], sn); g_fail++; }
          { qoi_next_desc dd; void *out = 0; int rr = qoi_next_decode(s, sn, &dd, QOI_NEXT_KEEP, &out);
            if (rr != QOI_NEXT_OK || !out || memcmp(raw, out, 48)) { printf("HALF-ENC-RT-FAIL rr=%d\n", rr); g_fail++; }
            free(out); }
      }
      free(s);
    }
}

/* ---------- YUV sparse group tests ---------- */
static void sparse_tests(void) {
    uint8_t b[128], pl[128], want[512]; size_t n;
    memset(want, 0, sizeof want);
    memset(pl, 0, sizeof pl); pl[0] = 0x22; pl[1] = 0x00; n = mk(b, 0x01, 32, 2, pl, 2);
    expect_ok("yuv_sparse1_idx0_tag0", b, n, want, 96);
    memset(pl, 0, sizeof pl); pl[0] = 0x22; pl[1] = 0x10; pl[2] = 0x00; pl[3] = 0x00; n = mk(b, 0x01, 32, 2, pl, 4);
    { unsigned i; memset(want, 0, sizeof want); for (i = 0; i < 16u; i++) want[i] = (uint8_t)(255u - i); for (i = 0; i < 16u; i++) want[16u + i] = 240u; }
    expect_ok("yuv_sparse1_y0_fixed1", b, n, want, 96);
    memset(pl, 0, sizeof pl); pl[0] = 0x42; pl[1] = 0x00; pl[2] = 0x05; n = mk(b, 0x01, 32, 2, pl, 3);
    memset(want, 0, sizeof want); expect_ok("yuv_sparse2_0_5", b, n, want, 96);
    pl[1] = 0x02; n = mk(b, 0x01, 32, 2, pl, 3); expect_ok("yuv_sparse2_2_5", b, n, want, 96);
    memset(pl, 0, sizeof pl); pl[0] = 0x42; pl[1] = 0x09; pl[2] = 0x02; n = mk(b, 0x01, 16, 2, pl, 3);
    memset(want, 0, sizeof want); expect_ok("yuv_sparse2_n0_slot_ignored", b, n, want, 48);
    /* invalid sparse headers */
    memset(pl, 0, sizeof pl); pl[0] = 0x22; pl[1] = 0x06; n = mk(b, 0x01, 32, 2, pl, 2); expect_fail("yuv_sparse1_idx6", b, n);
    pl[1] = 0x07; n = mk(b, 0x01, 32, 2, pl, 2); expect_fail("yuv_sparse1_idx7", b, n);
    pl[0] = 0x42; pl[1] = 0x00; pl[2] = 0x06; n = mk(b, 0x01, 32, 2, pl, 3); expect_fail("yuv_sparse2_idx1_6", b, n);
    pl[1] = 0x02; pl[2] = 0x01; n = mk(b, 0x01, 32, 2, pl, 3); expect_fail("yuv_sparse2_unordered", b, n);
    pl[1] = 0x01; pl[2] = 0x01; n = mk(b, 0x01, 32, 2, pl, 3); expect_fail("yuv_sparse2_equal", b, n);
    pl[0] = 0x42; pl[1] = 0x00; n = mk(b, 0x01, 32, 2, pl, 2); expect_fail("yuv_sparse2_trunc_pair", b, n);
    pl[0] = 0x22; n = mk(b, 0x01, 32, 2, pl, 1); expect_fail("yuv_sparse1_trunc_pair", b, n);
    pl[0] = 0x62; pl[1] = 0x00; n = mk(b, 0x01, 32, 2, pl, 2); expect_fail("yuv_sparse_sub3", b, n);
    pl[0] = 0x82; pl[1] = 0x00; n = mk(b, 0x01, 32, 2, pl, 2); expect_fail("yuv_sparse_sub4", b, n);
    pl[0] = 0x26; pl[1] = 0x00; n = mk(b, 0x01, 32, 2, pl, 2); expect_fail("yuv_sparse1_yconst", b, n);
    pl[0] = 0x32; pl[1] = 0x00; n = mk(b, 0x01, 32, 2, pl, 2); expect_fail("yuv_sparse1_yup", b, n);
    pl[0] = 0x2A; pl[1] = 0x00; n = mk(b, 0x01, 32, 2, pl, 2); expect_fail("yuv_sparse1_i420_achg", b, n);
    pl[0] = 0x46; pl[1] = 0x00; pl[2] = 0x05; n = mk(b, 0x01, 32, 2, pl, 3); expect_fail("yuv_sparse2_yconst", b, n);
    pl[0] = 0x52; pl[1] = 0x00; pl[2] = 0x05; n = mk(b, 0x01, 32, 2, pl, 3); expect_fail("yuv_sparse2_yup", b, n);
    pl[0] = 0x4A; pl[1] = 0x00; pl[2] = 0x05; n = mk(b, 0x01, 32, 2, pl, 3); expect_fail("yuv_sparse2_i420_achg", b, n);
    pl[0] = 0x22; pl[1] = 0x08; n = mk(b, 0x01, 32, 2, pl, 2); expect_fail("yuv_sparse1_pred1_gy0", b, n);
    /* YUVA sparse with A changed */
    memset(pl, 0, sizeof pl); pl[0] = 0x2A; pl[1] = 0x00; pl[2] = 0x05; pl[3] = 0x22; n = mk(b, 0x15, 32, 2, pl, 4);
    { unsigned i; memset(want, 0, sizeof want); for (i = 0; i < 64u; i++) want[96u + i] = 0x22u; }
    expect_ok("yuva_sparse1_achg_const", b, n, want, 160);
}

/* ---------- A subheader tests (am=0 table, am=1, am=3) ---------- */
static void pack_bits(uint8_t *out, const uint8_t *vals, unsigned n, unsigned w) {
    unsigned bits = n * w, nb = (bits + 7u) / 8u, i, b;
    memset(out, 0, nb);
    for (i = 0; i < n; i++) { unsigned c = vals[i] & ((1u << w) - 1u); for (b = 0; b < w; b++) if ((c >> b) & 1u) out[(i * w + b) >> 3] |= (uint8_t)(1u << ((i * w + b) & 7u)); }
}
static unsigned quick_pl(unsigned code4, uint8_t *pl, uint8_t d[16]) {
    unsigned mode = code4 & 7u, i;
    for (i = 0; i < 16u; i++) d[i] = 0;
    if (mode < 4u) {
        unsigned w = mode + 1u; int lo = -(int)(1u << (w - 1u)), hi = (int)(1u << (w - 1u)) - 1; uint8_t vals[16];
        for (i = 0; i < 16u; i++) { int v = (int)(i % 3u) - 1; if (v < lo) v = lo; if (v > hi) v = hi; d[i] = (uint8_t)v; vals[i] = (uint8_t)((v + (int)(1u << (w - 1u))) & ((1u << w) - 1u)); }
        pack_bits(pl, vals, 16u, w); return (16u * w + 7u) / 8u;
    }
    if (mode == 4u) { d[3] = 0xFF; pl[0] = (uint8_t)(3u | (0xFu << 4)); return 1; }
    if (mode == 5u) { d[0] = 0x01; d[2] = 0xFF; pl[0] = 0x05; pl[1] = 0x00; pl[2] = (uint8_t)(0x01 | (0x0Fu << 4)); return 3; }
    if (mode == 6u) { d[0] = 0x01; d[2] = 0xFF; pl[0] = 0x05; pl[1] = 0x00; pl[2] = 0x01; pl[3] = 0xFF; return 4; }
    for (i = 0; i < 8u; i++) d[i] = 0xFF;
    for (i = 8u; i < 16u; i++) d[i] = 0xFE;
    pl[0] = 0x21; pl[1] = 0x00; pl[2] = 0x00; pl[3] = 0x00; return 4;
}
static void sim_a_group(uint8_t A[4][32], unsigned sel, unsigned pred, const uint8_t d[16]) {
    unsigned s, j;
    for (s = 0; s < 4u; s++) {
        unsigned y = s < 2u ? 2u : 3u, x0 = (s & 1u) * 16u, pv;
        const uint8_t *up; unsigned upx;
        if (s == 0u) { pv = A[1][31]; up = A[0]; upx = 0; }
        else if (s == 1u) { pv = A[2][15]; up = A[0]; upx = 16; }
        else if (s == 2u) { pv = 0; up = A[2]; upx = 0; }
        else { pv = A[3][15]; up = A[2]; upx = 16; }
        if (s == sel) {
            unsigned cur = pv;
            for (j = 0; j < 16u; j++) {
                unsigned val = pred ? (unsigned)(A[s < 2u ? 0u : 2u][upx + j] + d[j]) & 255u : (cur = (cur + d[j]) & 255u);
                A[y][x0 + j] = (uint8_t)val;
            }
        } else {
            for (j = 0; j < 16u; j++) A[y][x0 + j] = (uint8_t)pv;
        }
        (void)up;
    }
}
static void build_and_check_a(const char *name, unsigned code4, unsigned slot) {
    uint8_t b[512], d[16], pay[64], q[96], want[512], A[4][32];
    unsigned pn = quick_pl(code4, pay, d), pred = code4 >> 3, j, qn = 0;
    size_t n;
    memset(want, 0, sizeof want);
    memset(A, 0, sizeof A);
    for (j = 0; j < 32u; j++) { A[0][j] = 0x30u; A[1][j] = 0x30u; }
    sim_a_group(A, slot, pred, d);
    memcpy(want + 192, A, sizeof A);
    q[qn++] = 0x0A; q[qn++] = 0x05; q[qn++] = 0x30;
    q[qn++] = 0x0A; q[qn++] = (uint8_t)((code4 << 4) | (slot << 2));
    for (j = 0; j < pn; j++) q[qn++] = pay[j];
    n = mk(b, 0x15, 32, 4, q, qn);
    expect_ok(name, b, n, want, 320);
}
static void test_a_subheader(void) {
    uint8_t b[256], want[512]; size_t n; unsigned i;
    char nm[64];
    for (i = 0; i < 16u; i++) { snprintf(nm, sizeof nm, "yuva_am0_code%02u_slot0", i); build_and_check_a(nm, i, 0); }
    build_and_check_a("yuva_am0_code00_slot1", 0, 1);
    build_and_check_a("yuva_am0_code07_slot2", 7, 2);
    build_and_check_a("yuva_am0_code12_slot3", 12, 3);
    build_and_check_a("yuva_am0_code15_slot1", 15, 1);
    /* am=1 up-zero at gy=1 (32x4 YUVA raw size 320, A at offset 192) */
    memset(want, 0, sizeof want); for (i = 0; i < 128u; i++) want[192u + i] = 0x44u;
    { uint8_t q[8]; q[0] = 0x0A; q[1] = 0x05; q[2] = 0x44; q[3] = 0x0A; q[4] = 0x01; n = mk(b, 0x15, 32, 4, q, 5); expect_ok("yuva_am1_upzero_gy1", b, n, want, 320); }
    /* am=1 up-zero at gy=0 -> reject */
    { uint8_t q[2]; q[0] = 0x0A; q[1] = 0x01; n = mk(b, 0x15, 32, 2, q, 2); expect_fail("yuva_am1_upzero_gy0", b, n); }
    /* am=1 illegal values */
    { static const uint8_t bad[] = {0x09, 0x0D, 0x11, 0x15, 0x19, 0x1D, 0x21, 0x25, 0x29, 0x2D};
      for (i = 0; i < sizeof bad; i++) { uint8_t q[2]; q[0] = 0x0A; q[1] = bad[i]; n = mk(b, 0x15, 32, 2, q, 2); snprintf(nm, sizeof nm, "yuva_am1_bad_%02x", bad[i]); expect_fail(nm, b, n); } }
    { uint8_t q[2]; q[0] = 0x0A; q[1] = 0x05; n = mk(b, 0x15, 32, 2, q, 2); expect_fail("yuva_am1_const_trunc", b, n); }
    /* am=3 strict */
    { uint8_t q[4]; q[0] = 0x0A; q[1] = 0xC3; q[2] = 0x00; n = mk(b, 0x15, 32, 2, q, 3); expect_fail("yuva_am3_k0_c3", b, n);
      q[1] = 0x03; q[2] = 0x00; n = mk(b, 0x15, 32, 2, q, 3); expect_fail("yuva_am3_k0_03", b, n);
      q[1] = 0x1F; q[2] = 0x00; n = mk(b, 0x15, 32, 2, q, 3); expect_fail("yuva_am3_k3", b, n);
      q[1] = 0x3F; q[2] = 0x00; n = mk(b, 0x15, 32, 2, q, 3); expect_fail("yuva_am3_k4", b, n);
      q[1] = 0x07; n = mk(b, 0x15, 32, 2, q, 2); expect_fail("yuva_am3_b1_trunc", b, n); }
    /* am=3 valid k=1, field bits6..7 nonzero (a0=0x87 -> field 2 = pred0 tag1) */
    { uint8_t A[4][32], d[16], pay[8], q[16]; unsigned pn; size_t sn = 0;
      memset(A, 0, sizeof A); for (i = 0; i < 32u; i++) { A[0][i] = 0x30u; A[1][i] = 0x30u; }
      pn = quick_pl(0, pay, d); sim_a_group(A, 0, 0, d);
      memset(want, 0, sizeof want); memcpy(want + 192, A, sizeof A);
      q[sn++] = 0x0A; q[sn++] = 0x05; q[sn++] = 0x30; q[sn++] = 0x0A; q[sn++] = 0x87; q[sn++] = 0x00;
      for (i = 0; i < pn; i++) q[sn++] = pay[i];
      n = mk(b, 0x15, 32, 4, q, sn); expect_ok("yuva_am3_field_bits67", b, n, want, 320);
    }
    /* am=2 bits22..23 tolerance */
    memset(want, 0, sizeof want);
    { uint8_t q[4]; q[0] = 0x0A; q[1] = 0x02; q[2] = 0x00; q[3] = 0xC0; n = mk(b, 0x15, 32, 2, q, 4); expect_ok("yuva_am2_bits22_23", b, n, want, 160); }
    /* am=0 slot with n=0: accepted, no payload */
    { uint8_t q[3]; q[0] = 0x0A; q[1] = 0x04; n = mk(b, 0x15, 16, 2, q, 2); expect_ok("yuva_am0_n0_slot1", b, n, want, 80);
      q[1] = 0x84; n = mk(b, 0x15, 16, 2, q, 2); expect_ok("yuva_am0_n0_slot1_pred1", b, n, want, 80); }
}

/* ---------- B2R pending RUN encoder fix ---------- */
static void test_b2r_pending(void) {
    uint8_t raw[16 * 3], *s = 0; size_t sn = 0; qoi_next_desc d; int r; unsigned i;
    for (i = 0; i < sizeof raw; i++) raw[i] = 5;
    memset(&d, 0, sizeof d); d.width = 16; d.height = 1; d.format = 0;
    r = qoi_next_encode(raw, &d, &s, &sn); g_cases++;
    /* c99ref16 emits B2R 13 01 a5 88 ce (19 B) for this group; v2 emits normal 80 04 50 (17 B). */
    if (r != QOI_NEXT_OK || sn != 17) { printf("B2R-FIX-FAIL r=%d sn=%zu (expected 17)\n", r, sn); g_fail++; }
    if (s) { qoi_next_desc dd; void *out = 0; int rr = qoi_next_decode(s, sn, &dd, QOI_NEXT_KEEP, &out);
        if (rr != QOI_NEXT_OK || !out || memcmp(raw, out, sizeof raw)) { printf("B2R-FIX-RT-FAIL rr=%d\n", rr); g_fail++; }
        free(out); }
    free(s);
}

int main(void) {
    static const uint32_t dims[][2] = {
        {1,1},{1,2},{2,1},{1,7},{2,2},{3,5},{7,9},{8,8},{9,1},{9,7},{10,2},{11,3},{12,5},{13,7},{14,9},{15,11},{16,16},
        {17,3},{31,3},{32,2},{33,3},{33,19},{47,5},{48,33},{64,2},{120,120},{16,340},{257,3}
    };
    size_t di; uint32_t f; int pat;
    for (f = 0; f < 4; f++) for (di = 0; di < sizeof dims / sizeof dims[0]; di++) for (pat = 0; pat < 9; pat++) roundtrip(dims[di][0], dims[di][1], f, pat);
    test_half_direct();
    test_half_public();
    sparse_tests();
    test_a_subheader();
    test_b2r_pending();
    printf("tests_v2: cases=%d failures=%d negative=%d negative_failures=%d\n", g_cases, g_fail, g_neg, g_negfail);
    return (g_fail || g_negfail) ? 1 : 0;
}
