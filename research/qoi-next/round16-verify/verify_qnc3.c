/* verify_qnc3.c - independent verification harness for QNC3 (round16 verify16).
 * Round-trip for 4 layouts, many dimensions/patterns (incl. A=0 hidden RGB/YUV),
 * strict header checks, negative payload cases, mutation fuzzing, and
 * non-canonical-stream tolerance cases for spec/decoder cross-checking.
 * Usage: verify_qnc3 [dumpdir]   (env VERIFY_QUICK=1 -> reduced dims)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#define QOI_NEXT_IMPLEMENTATION
#include "qoi_next.h"

static uint64_t g_rs = 0x9E3779B97F4A7C15ull;
static uint32_t rnd32(void) { g_rs ^= g_rs << 13; g_rs ^= g_rs >> 7; g_rs ^= g_rs << 17; return (uint32_t)(g_rs >> 32); }
static int g_cases, g_fail, g_neg, g_negfail, g_fuzz, g_fuzzfail, g_tol, g_tolfail;
static const char *g_dumpdir = 0;

static const char *fname(uint32_t f) { static const char *n[4] = {"rgb24","rgba32","i420","yuva420p"}; return f < 4 ? n[f] : "?"; }
static size_t raw_n(uint32_t fmt, uint32_t w, uint32_t h) {
    uint64_t cw = ((uint64_t)w + 1) / 2, ch = ((uint64_t)h + 1) / 2;
    if (fmt == 0) return (size_t)((uint64_t)w * h * 3);
    if (fmt == 1) return (size_t)((uint64_t)w * h * 4);
    return (size_t)((uint64_t)w * h + 2 * cw * ch + (fmt == 3 ? (uint64_t)w * h : 0));
}
static uint8_t flag_of(uint32_t f) { static const uint8_t fl[4] = {0x00,0x24,0x01,0x15}; return fl[f & 3]; }
static uint32_t ld32le(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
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
            case 3: r = hv(0, y, 21, 0); g = hv(0, y, 21, 1); b = hv(0, y, 21, 2); a = 255; break;
            case 4: { uint32_t half = h / 2; r = hv(0, y < half ? 0 : 1, 31, 0); g = hv(0, y < half ? 0 : 1, 31, 1); b = hv(0, y < half ? 0 : 1, 31, 2); a = 255; } break;
            case 5: r = (uint8_t)rnd32(); g = (uint8_t)rnd32(); b = (uint8_t)rnd32(); a = (uint8_t)rnd32(); break;
            case 6: r = (uint8_t)(rnd32() & 3); g = (uint8_t)(rnd32() & 3); b = (uint8_t)(rnd32() & 3); a = (uint8_t)(rnd32() & 3); break;
            case 7: if (((x * 7u + y * 13u) % 97u) == 0) { r = hv(x, y, 41, 0); g = hv(x, y, 41, 1); b = hv(x, y, 41, 2); a = 255; } else { r = g = b = 0; a = 0; } break;
            case 8: r = (uint8_t)(x * 3 + y * 5); g = (uint8_t)(x * 5 + y * 3); b = (uint8_t)(x * 7 + y * 11); a = 255; break;
            case 9: r = hv(x, y, 51, 0); g = hv(x, y, 51, 1); b = hv(x, y, 51, 2); a = (((x / 8u) + (y / 4u)) & 1u) ? 0 : 255; break;
            case 10: { uint32_t bx = x / 16u, by = y; r = hv(bx, by, 61, 0); g = hv(bx, by, 61, 1); b = hv(bx, by, 61, 2); a = (hv(bx, by, 63, 0) & 1u) ? 255 : 0; } break;
            case 11: r = hv(0, y, 71, 0); g = hv(0, y, 71, 1); b = hv(0, y, 71, 2); a = ((y & 1u) ? 0 : 255); break;
            default: r = hv(x, y, 81, 0); g = hv(x, y, 81, 1); b = hv(x, y, 81, 2); a = hv(x, y, 81, 3); break;
        }
        q[0] = (uint8_t)r; q[1] = (uint8_t)g; q[2] = (uint8_t)b; if (nch == 4) q[3] = (uint8_t)a;
    }
}
static uint8_t yuv_val(int pat, int pl, uint32_t x, uint32_t y, uint32_t w, uint32_t h) {
    (void)w; (void)h;
    switch (pat) {
        case 0: return 0;
        case 1: return 255;
        case 2: return hv(x, y, (uint32_t)pl * 13u + 5u, (x + y + (uint32_t)pl) & 3u);
        case 3: return hv(0, 0, (uint32_t)pl * 17u + 1u, 0);
        case 4: return hv(0, 0, (uint32_t)pl * 17u + 3u, 1);
        case 5: return (uint8_t)rnd32();
        case 6: return (uint8_t)(rnd32() & 3);
        case 7: return (((x * 7u + y * 13u + (uint32_t)pl * 31u) % 97u) == 0) ? hv(x, y, (uint32_t)pl + 9u, 0) : 0;
        case 8: return (uint8_t)(pl == 0 ? (x * 3u + y * 5u) : (pl == 1 ? 40u : 200u));
        case 9: return hv(x, y, (uint32_t)pl * 13u + 21u, 0);
        case 10: { uint32_t bx = (pl == 0) ? x / 32u : x / 16u, by = y / 2u; return hv(bx, by, (uint32_t)pl + 77u, 0); }
        case 11: { uint32_t gy = y / 2u; return hv(gy, 0, (uint32_t)pl + 3u, 1); }
        default: return hv(x, y, (uint32_t)pl + (uint32_t)pat * 7u, 0);
    }
}
static uint8_t a_val(int pat, uint32_t x, uint32_t y) {
    switch (pat) {
        case 0: return 0;
        case 1: return 255;
        case 2: return 0;
        case 3: return 255;
        case 4: return 255;
        case 5: return (uint8_t)rnd32();
        case 6: return (uint8_t)(rnd32() & 3);
        case 7: return 255;
        case 8: return 255;
        case 9: return (uint8_t)((((x / 8u) + (y / 4u)) & 1u) ? 0 : 255);
        case 10: return (uint8_t)(((hv(x / 32u, y / 2u, 777u, 0) & 1u) ? 255 : 0));
        case 11: return 0;
        default: return 255;
    }
}
static void fill_yuv(uint8_t *raw, uint32_t w, uint32_t h, int yuva, int pat) {
    uint32_t cw = (w + 1) / 2, ch = (h + 1) / 2, x, y;
    uint8_t *Y = raw, *U = raw + (size_t)w * h, *V = U + (size_t)cw * ch, *A = yuva ? V + (size_t)cw * ch : 0;
    for (y = 0; y < h; y++) for (x = 0; x < w; x++) { Y[(size_t)y * w + x] = yuv_val(pat, 0, x, y, w, h); if (A) A[(size_t)y * w + x] = a_val(pat, x, y); }
    for (y = 0; y < ch; y++) for (x = 0; x < cw; x++) { U[(size_t)y * cw + x] = yuv_val(pat, 1, x, y, cw, ch); V[(size_t)y * cw + x] = yuv_val(pat, 2, x, y, cw, ch); }
}
static void fill_raw(uint8_t *raw, uint32_t fmt, uint32_t w, uint32_t h, int pat) {
    if (fmt <= 1) fill_rgb(raw, w, h, fmt == 0 ? 3 : 4, pat); else fill_yuv(raw, w, h, fmt == 3, pat);
}

static size_t mk(uint8_t *b, uint8_t flag, uint32_t w, uint32_t h, const uint8_t *pl, size_t n) {
    memcpy(b, "QNC3", 4); b[4] = flag; b[5] = 0; put32le(b + 6, w); put32le(b + 10, h);
    if (n) memcpy(b + 14, pl, n);
    return 14 + n;
}
static int expect_fail(const char *name, const uint8_t *s, size_t n, uint32_t outfmt) {
    qoi_next_desc d; void *out = (void *)0x1; int r;
    memset(&d, 0xAA, sizeof d);
    r = qoi_next_decode(s, n, &d, outfmt, &out);
    g_neg++;
    if (r == QOI_NEXT_OK || out != 0 || d.width || d.height || d.format || d.colorspace || d.flags) {
        printf("NEG-FAIL %-28s r=%d out=%p d=%u,%u,%u,%u,%u (size %zu)\n", name, r, out, d.width, d.height, d.format, d.colorspace, d.flags, n);
        if (r == QOI_NEXT_OK && out) free(out);
        g_negfail++; return 1;
    }
    return 0;
}

static void write_file(const char *name, const uint8_t *data, size_t n) {
    char path[1024]; FILE *f;
    if (!g_dumpdir) return;
    snprintf(path, sizeof path, "%s/%s", g_dumpdir, name);
    f = fopen(path, "wb"); if (!f) return; fwrite(data, 1, n, f); fclose(f);
}
static void dump_case(const char *name, const uint8_t *s, size_t n, const uint8_t *raw, size_t rn) {
    char na[256], nb[256]; if (!g_dumpdir) return;
    snprintf(na, sizeof na, "%s.qnc", name); snprintf(nb, sizeof nb, "%s.raw", name);
    write_file(na, s, n); if (raw) write_file(nb, raw, rn);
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
    if (memcmp(s1, "QNC3", 4) || s1[4] != flag_of(fmt) || s1[5] != 0 || ld32le(s1 + 6) != w || ld32le(s1 + 10) != h) { printf("RT-HDR-FAIL %ux%u %s pat=%d\n", w, h, fname(fmt), pat); fail = 1; goto done; }
    r = qoi_next_encode(raw, &d, &s2, &n2);
    if (r != QOI_NEXT_OK || n2 != n1 || (n1 && memcmp(s1, s2, n1))) { printf("RT-NONDET %ux%u %s pat=%d\n", w, h, fname(fmt), pat); fail = 1; goto done; }
    memset(&dd, 0xAA, sizeof dd); out = 0;
    r = qoi_next_decode(s1, n1, &dd, QOI_NEXT_KEEP, &out);
    if (r != QOI_NEXT_OK || !out) { printf("RT-DEC-FAIL %ux%u %s pat=%d r=%d n1=%zu\n", w, h, fname(fmt), pat, r, n1); fail = 1; goto done; }
    if (dd.width != w || dd.height != h || dd.format != fmt || dd.colorspace != 0 || dd.flags != 0) { printf("RT-DESC-FAIL %ux%u %s pat=%d\n", w, h, fname(fmt), pat); fail = 1; goto done; }
    if (rn && memcmp(raw, out, rn)) { size_t k; for (k = 0; k < rn && ((uint8_t*)out)[k] == raw[k]; k++) ; printf("RT-MISMATCH %ux%u %s pat=%d at %zu got %u want %u\n", w, h, fname(fmt), pat, k, ((uint8_t*)out)[k], raw[k]); fail = 1; goto done; }
    free(out); out = 0;
    { qoi_next_desc d2; r = qoi_next_decode(s1, n1, &d2, fmt, &out); if (r != QOI_NEXT_OK || !out || (rn && memcmp(raw, out, rn))) { printf("RT-OUTFMT-FAIL %ux%u %s pat=%d r=%d\n", w, h, fname(fmt), pat, r); fail = 1; goto done; } free(out); out = 0; }
    { qoi_next_desc d3; r = qoi_next_decode(s1, n1, &d3, (fmt + 1u) & 3u, &out); if (r == QOI_NEXT_OK || out) { printf("RT-WRONG-OUTFMT-ACCEPT %ux%u %s pat=%d\n", w, h, fname(fmt), pat); fail = 1; if (out) free(out); out = 0; goto done; } }
    { uint8_t *tr = (uint8_t *)malloc(n1 + 1); if (tr) { qoi_next_desc d4; memcpy(tr, s1, n1); tr[n1] = 0; r = qoi_next_decode(tr, n1 + 1, &d4, QOI_NEXT_KEEP, &out); if (r == QOI_NEXT_OK || out) { printf("RT-TRAILING-ACCEPT %ux%u %s pat=%d\n", w, h, fname(fmt), pat); fail = 1; if (out) free(out); out = 0; } free(tr); } }
    { qoi_next_desc d5; r = qoi_next_decode(s1, n1 - 1, &d5, QOI_NEXT_KEEP, &out); if (r == QOI_NEXT_OK || out) { printf("RT-TRUNC-ACCEPT %ux%u %s pat=%d\n", w, h, fname(fmt), pat); fail = 1; if (out) free(out); out = 0; } }
    { qoi_next_desc df; uint8_t *sf = 0; size_t nf = 0; memset(&df, 0, sizeof df); df.width = w; df.height = h; df.format = fmt; df.flags = QOI_NEXT_ROW_RUN;
      r = qoi_next_encode(raw, &df, &sf, &nf);
      if (fmt == 3) { if (r != QOI_NEXT_OK || nf != n1 || memcmp(sf, s1, n1)) { printf("RT-ROW-RUN-ALIAS-FAIL %ux%u pat=%d r=%d\n", w, h, pat, r); fail = 1; } }
      else if (r == QOI_NEXT_OK || sf) { printf("RT-FLAGS-ACCEPT %ux%u %s pat=%d\n", w, h, fname(fmt), pat); fail = 1; }
      free(sf); sf = 0; nf = 0;
      df.flags = 2; r = qoi_next_encode(raw, &df, &sf, &nf); if (r == QOI_NEXT_OK || sf) { printf("RT-FLAGS2-ACCEPT %ux%u %s pat=%d\n", w, h, fname(fmt), pat); fail = 1; } free(sf); sf = 0;
      df.flags = 0; df.colorspace = 7; r = qoi_next_encode(raw, &df, &sf, &nf); if (r != QOI_NEXT_OK || nf != n1 || memcmp(sf, s1, n1)) { printf("RT-COLORSPACE-IGNORED-FAIL %ux%u %s pat=%d r=%d\n", w, h, fname(fmt), pat, r); fail = 1; } free(sf); }
done:
    if (fail) g_fail++;
    free(out); free(raw); free(s1); free(s2);
    return fail;
}

static void neg_crafted(void) {
    uint8_t b[256], pl[128]; size_t n;
    memset(pl, 0, sizeof pl); pl[0] = 0x70; pl[1] = 0x00; n = mk(b, 0x00, 16, 1, pl, 2); expect_fail("rgb_t0_tag14", b, n, QOI_NEXT_KEEP);
    pl[0] = 0x78; n = mk(b, 0x00, 16, 1, pl, 2); expect_fail("rgb_t0_tag15", b, n, QOI_NEXT_KEEP);
    pl[0] = 0x00; pl[1] = 0x80; n = mk(b, 0x00, 16, 1, pl, 2); expect_fail("rgb_bit15", b, n, QOI_NEXT_KEEP);
    memset(pl, 0, sizeof pl); pl[0] = 0x03; n = mk(b, 0x00, 16, 1, pl, 4); expect_fail("rgb_sub0", b, n, QOI_NEXT_KEEP);
    pl[0] = 0x07; n = mk(b, 0x00, 16, 1, pl, 1); expect_fail("rgb_sub1", b, n, QOI_NEXT_KEEP);
    pl[0] = 0x0B; n = mk(b, 0x00, 16, 1, pl, 1); expect_fail("rgb_sub2", b, n, QOI_NEXT_KEEP);
    pl[0] = 0x0F; n = mk(b, 0x00, 16, 1, pl, 1); expect_fail("rgb_sub3", b, n, QOI_NEXT_KEEP);
    pl[0] = 0x13; pl[1] = 0x00; n = mk(b, 0x00, 16, 1, pl, 2); expect_fail("rgb_b2r_cntg0", b, n, QOI_NEXT_KEEP);
    pl[0] = 0x13; pl[1] = 0x01; pl[2] = 0xFC; n = mk(b, 0x00, 16, 1, pl, 3); expect_fail("rgb_b2r_fc", b, n, QOI_NEXT_KEEP);
    pl[0] = 0x13; pl[1] = 0x01; pl[2] = 0xFD; n = mk(b, 0x00, 16, 1, pl, 3); expect_fail("rgb_b2r_fd", b, n, QOI_NEXT_KEEP);
    pl[0] = 0x13; pl[1] = 0x01; pl[2] = 0xFF; pl[3] = pl[4] = pl[5] = pl[6] = 0; n = mk(b, 0x00, 16, 1, pl, 7); expect_fail("rgb_b2r_ff", b, n, QOI_NEXT_KEEP);
    pl[0] = 0x13; pl[1] = 0x01; n = mk(b, 0x00, 16, 1, pl, 2); expect_fail("rgb_b2r_trunc", b, n, QOI_NEXT_KEEP);
    pl[0] = 0x01; n = mk(b, 0x00, 16, 1, pl, 1); expect_fail("rgb_run0", b, n, QOI_NEXT_KEEP);
    pl[0] = 0x06; n = mk(b, 0x00, 16, 1, pl, 1); expect_fail("rgb_up_run_y0", b, n, QOI_NEXT_KEEP);
    pl[0] = 0xFD; pl[1] = 0xFF; n = mk(b, 0x00, 16, 1, pl, 2); expect_fail("rgb_run_too_long", b, n, QOI_NEXT_KEEP);
    memset(pl, 0, sizeof pl); pl[0] = 0x04; n = mk(b, 0x01, 16, 16, pl, 4); expect_fail("i420_pred_up_y0", b, n, QOI_NEXT_KEEP);
    pl[0] = 0x60; n = mk(b, 0x01, 16, 16, pl, 7); expect_fail("i420_tag12_bad", b, n, QOI_NEXT_KEEP);
    pl[0] = 0x50; n = mk(b, 0x01, 16, 16, pl, 6); expect_fail("i420_tag10_zero_bm", b, n, QOI_NEXT_KEEP);
    pl[0] = 0x58; n = mk(b, 0x01, 16, 16, pl, 6); expect_fail("i420_tag11_zero_bm", b, n, QOI_NEXT_KEEP);
    pl[0] = 0x48; pl[1] = pl[2] = pl[3] = 0; pl[4] = 0x05; n = mk(b, 0x01, 1, 16, pl, 5); expect_fail("i420_tag9_pos_oob", b, n, QOI_NEXT_KEEP);
    pl[0] = 0x50; pl[1] = pl[2] = pl[3] = 0; pl[4] = 0x02; n = mk(b, 0x01, 1, 16, pl, 5); expect_fail("i420_tag10_bm_oob", b, n, QOI_NEXT_KEEP);
    pl[0] = 0x68; pl[1] = pl[2] = pl[3] = 0; n = mk(b, 0x01, 16, 2, pl, 7); expect_fail("i420_tag13_trunc", b, n, QOI_NEXT_KEEP);
    memset(pl, 0, sizeof pl); pl[0] = 0x68; pl[4] = pl[5] = pl[6] = pl[7] = 0xFF; n = mk(b, 0x01, 16, 2, pl, 8); expect_fail("i420_tag13_missing_exc", b, n, QOI_NEXT_KEEP);
    memset(pl, 0, sizeof pl); pl[0] = 0x60; pl[4] = 0x81; n = mk(b, 0x01, 8, 2, pl, 7); expect_fail("i420_tag12_p1_oob", b, n, QOI_NEXT_KEEP);
    memset(pl, 0, sizeof pl); pl[0] = 0x01; n = mk(b, 0x01, 16, 16, pl, 1); expect_fail("i420_run0", b, n, QOI_NEXT_KEEP);
    pl[0] = 0xF9; pl[1] = 0xFF; n = mk(b, 0x01, 16, 16, pl, 2); expect_fail("i420_run_too_long", b, n, QOI_NEXT_KEEP);
    pl[0] = 0x22; n = mk(b, 0x01, 16, 16, pl, 1); expect_fail("i420_kind2_bit5", b, n, QOI_NEXT_KEEP);
    pl[0] = 0x0A; n = mk(b, 0x01, 16, 16, pl, 1); expect_fail("i420_kind2_achg", b, n, QOI_NEXT_KEEP);
    pl[0] = 0x16; n = mk(b, 0x01, 16, 16, pl, 1); expect_fail("i420_kind2_yup_yconst", b, n, QOI_NEXT_KEEP);
    pl[0] = 0x12; n = mk(b, 0x01, 16, 16, pl, 1); expect_fail("i420_kind2_yup_gy0", b, n, QOI_NEXT_KEEP);
    pl[0] = 0x03; n = mk(b, 0x01, 16, 16, pl, 4); expect_fail("i420_kind3", b, n, QOI_NEXT_KEEP);
    pl[0] = 0x00; n = mk(b, 0x01, 16, 16, pl, 1); expect_fail("i420_hdr_trunc", b, n, QOI_NEXT_KEEP);
    memset(pl, 0, sizeof pl); pl[0] = 0x03; pl[1] = pl[2] = pl[3] = 0; pl[4] = 0x00; n = mk(b, 0x15, 16, 2, pl, 5); expect_fail("yuva_am0_gy0", b, n, QOI_NEXT_KEEP);
    pl[4] = 0x04; n = mk(b, 0x15, 16, 2, pl, 5); expect_fail("yuva_am0_nonzero", b, n, QOI_NEXT_KEEP);
    pl[4] = 0x05; n = mk(b, 0x15, 16, 2, pl, 5); expect_fail("yuva_am1_wrong", b, n, QOI_NEXT_KEEP);
    pl[4] = 0x01; n = mk(b, 0x15, 16, 2, pl, 5); expect_fail("yuva_am1_trunc", b, n, QOI_NEXT_KEEP);
    pl[4] = 0x02; n = mk(b, 0x15, 16, 2, pl, 5); expect_fail("yuva_am2_trunc", b, n, QOI_NEXT_KEEP);
    pl[4] = 0x03; pl[5] = 0x00; n = mk(b, 0x15, 16, 2, pl, 6); expect_fail("yuva_am3_mask0", b, n, QOI_NEXT_KEEP);
    pl[4] = 0x1F; pl[5] = 0x00; n = mk(b, 0x15, 16, 2, pl, 6); expect_fail("yuva_am3_k3", b, n, QOI_NEXT_KEEP);
    pl[4] = 0x07; n = mk(b, 0x15, 16, 2, pl, 5); expect_fail("yuva_am3_b1_missing", b, n, QOI_NEXT_KEEP);
    pl[0] = 0x06; memset(pl + 1, 0, 5); n = mk(b, 0x15, 16, 2, pl, 6); expect_fail("yuva_yconst_trunc", b, n, QOI_NEXT_KEEP);
    pl[0] = 0x22; n = mk(b, 0x15, 16, 2, pl, 1); expect_fail("yuva_kind2_reserved", b, n, QOI_NEXT_KEEP);
    pl[0] = 0x72; pl[1] = 0; pl[2] = 0; n = mk(b, 0x15, 16, 2, pl, 3); expect_fail("yuva_am2_esc_trunc", b, n, QOI_NEXT_KEEP);
    { uint8_t h[14]; n = mk(h, 0x00, 1, 1, 0, 0); h[0] = 'X'; expect_fail("hdr_magic", h, 14, QOI_NEXT_KEEP);
      n = mk(h, 0x00, 1, 1, 0, 0); h[5] = 1; expect_fail("hdr_hflags", h, 14, QOI_NEXT_KEEP);
      n = mk(h, 0x25, 1, 1, 0, 0); expect_fail("hdr_fmt", h, 14, QOI_NEXT_KEEP);
      n = mk(h, 0x00, 0, 1, 0, 0); expect_fail("hdr_w0", h, 14, QOI_NEXT_KEEP);
      n = mk(h, 0x00, 1, 0, 0, 0); expect_fail("hdr_h0", h, 14, QOI_NEXT_KEEP);
      n = mk(h, 0x00, 65536, 1, 0, 0); expect_fail("hdr_w65536", h, 14, QOI_NEXT_KEEP);
      n = mk(h, 0x00, 1, 65536, 0, 0); expect_fail("hdr_h65536", h, 14, QOI_NEXT_KEEP);
      n = mk(h, 0x00, 1, 1, 0, 0); expect_fail("hdr_13", h, 13, QOI_NEXT_KEEP);
      expect_fail("hdr_3", h, 3, QOI_NEXT_KEEP);
      n = mk(h, 0x00, 1, 1, 0, 0); h[0] = 'X'; { qoi_next_header hh; if (qoi_next_parse_header(h, 14, &hh) == QOI_NEXT_OK) { g_negfail++; printf("NEG-FAIL parse_header magic\n"); } }
    }
    { static const uint32_t d[][2] = {{1,1},{3,5},{16,16},{17,3},{32,2},{33,19}}; unsigned di, f; int pat;
      for (f = 0; f < 4; f++) for (di = 0; di < sizeof d / sizeof d[0]; di++) for (pat = 0; pat < 2; pat++) {
        uint8_t *raw, *s = 0, *tr; size_t rn = raw_n(f, d[di][0], d[di][1]), sn = 0, i, step; qoi_next_desc dd; int r;
        raw = (uint8_t *)malloc(rn); fill_raw(raw, f, d[di][0], d[di][1], pat + 2);
        memset(&dd, 0, sizeof dd); dd.width = d[di][0]; dd.height = d[di][1]; dd.format = f;
        r = qoi_next_encode(raw, &dd, &s, &sn); free(raw);
        if (r != QOI_NEXT_OK) { printf("NEG-ENC-FAIL %ux%u %s\n", d[di][0], d[di][1], fname(f)); g_negfail++; continue; }
        step = sn > 2048 ? sn / 1024 : 1;
        for (i = 0; i < sn; i += (i == 0 ? 1 : step)) { qoi_next_desc d2; void *o = 0; r = qoi_next_decode(s, i, &d2, QOI_NEXT_KEEP, &o); g_neg++; if (r == QOI_NEXT_OK || o) { printf("NEG-FAIL trunc %s %ux%u at %zu accepted r=%d\n", fname(f), d[di][0], d[di][1], i, r); g_negfail++; if (o) free(o); } }
        tr = (uint8_t *)malloc(sn + 1); memcpy(tr, s, sn); tr[sn] = 0x5A; { qoi_next_desc d2; void *o = 0; r = qoi_next_decode(tr, sn + 1, &d2, QOI_NEXT_KEEP, &o); g_neg++; if (r == QOI_NEXT_OK || o) { printf("NEG-FAIL trailing %s\n", fname(f)); g_negfail++; if (o) free(o); } }
        free(tr); free(s);
      } }
    { uint8_t *s = 0; size_t sn = 0; qoi_next_desc dd; uint8_t raw[3] = {0,0,0};
      memset(&dd, 0, sizeof dd); dd.width = 1; dd.height = 1; dd.format = 0;
      if (qoi_next_encode(0, &dd, &s, &sn) == QOI_NEXT_OK) { g_negfail++; printf("NEG-FAIL encode null pixels\n"); }
      if (qoi_next_encode(raw, 0, &s, &sn) == QOI_NEXT_OK) { g_negfail++; printf("NEG-FAIL encode null desc\n"); }
      if (qoi_next_encode(raw, &dd, 0, &sn) == QOI_NEXT_OK) { g_negfail++; printf("NEG-FAIL encode null out\n"); }
      dd.width = 0; if (qoi_next_encode(raw, &dd, &s, &sn) == QOI_NEXT_OK) { g_negfail++; printf("NEG-FAIL encode w0\n"); }
      dd.width = 1; dd.format = 4; if (qoi_next_encode(raw, &dd, &s, &sn) == QOI_NEXT_OK) { g_negfail++; printf("NEG-FAIL encode fmt4\n"); }
      dd.format = 0; dd.flags = 1; if (qoi_next_encode(raw, &dd, &s, &sn) == QOI_NEXT_OK) { g_negfail++; printf("NEG-FAIL encode flags\n"); }
      dd.flags = 0; if (qoi_next_encode(raw, &dd, &s, &sn) == QOI_NEXT_OK) { free(s); }
      if (qoi_next_decode(0, 0, &dd, QOI_NEXT_KEEP, (void **)&s) == QOI_NEXT_OK) { g_negfail++; printf("NEG-FAIL decode null stream\n"); }
      if (qoi_next_decode((const uint8_t *)"QNC3", 4, 0, QOI_NEXT_KEEP, (void **)&s) == QOI_NEXT_OK) { g_negfail++; printf("NEG-FAIL decode null desc\n"); }
      if (qoi_next_decode((const uint8_t *)"QNC3", 4, &dd, QOI_NEXT_KEEP, 0) == QOI_NEXT_OK) { g_negfail++; printf("NEG-FAIL decode null out\n"); }
      { qoi_next_header hh; if (qoi_next_parse_header(0, 14, &hh) == QOI_NEXT_OK || qoi_next_parse_header((const uint8_t *)"QNC3", 14, 0) == QOI_NEXT_OK) { g_negfail++; printf("NEG-FAIL parse_header null\n"); } }
    }
}

static void fuzz_stream(const char *tag, uint32_t w, uint32_t h, uint32_t fmt, int pat) {
    uint8_t *raw, *s = 0, *buf = 0; size_t rn = raw_n(fmt, w, h), sn = 0, i; qoi_next_desc d; int r, k;
    raw = (uint8_t *)malloc(rn); fill_raw(raw, fmt, w, h, pat); memset(&d, 0, sizeof d); d.width = w; d.height = h; d.format = fmt;
    r = qoi_next_encode(raw, &d, &s, &sn); free(raw); if (r != QOI_NEXT_OK) return;
    buf = (uint8_t *)malloc(sn + 64); if (!buf) { free(s); return; }
    for (i = 0; i < sn; i++) for (k = 0; k < 2; k++) { qoi_next_desc d2; void *o = 0; memcpy(buf, s, sn); buf[i] = (uint8_t)(k ? rnd32() : (buf[i] ^ (1u << (rnd32() & 7u)))); r = qoi_next_decode(buf, sn, &d2, QOI_NEXT_KEEP, &o); g_fuzz++; if (o) free(o); (void)r; (void)tag; }
    for (i = 0; i < 60; i++) { size_t len = rnd32() % (sn + 16), j; qoi_next_desc d2; void *o = 0; for (j = 0; j < len; j++) buf[j] = (uint8_t)rnd32(); if (len >= 14) { memcpy(buf, "QNC3", 4); buf[4] = flag_of(fmt); buf[5] = 0; put32le(buf + 6, w); put32le(buf + 10, h); } else { if (len > 0) buf[0] = 'Q'; } r = qoi_next_decode(buf, len, &d2, QOI_NEXT_KEEP, &o); g_fuzz++; if (o) free(o); (void)r; }
    free(buf); free(s);
}

static void tol_case(const char *name, const uint8_t *s, size_t n, const uint8_t *want, size_t wn, int expect_ok) {
    qoi_next_desc d; void *out = 0; int r;
    g_tol++; memset(&d, 0xAA, sizeof d); r = qoi_next_decode(s, n, &d, QOI_NEXT_KEEP, &out);
    if (expect_ok) {
        if (r != QOI_NEXT_OK || !out) { printf("TOL-FAIL %-28s rejected r=%d (n=%zu)\n", name, r, n); g_tolfail++; dump_case(name, s, n, 0, 0); if (out) free(out); return; }
        if (out && wn && memcmp(want, out, wn)) { printf("TOL-FAIL %-28s mismatch\n", name); g_tolfail++; }
        dump_case(name, s, n, (const uint8_t *)out, wn);
    } else {
        if (r == QOI_NEXT_OK) { printf("TOL-FAIL %-28s accepted (expected reject)\n", name); g_tolfail++; }
        dump_case(name, s, n, 0, 0);
    }
    free(out);
}
static void tol_tests(void) {
    uint8_t b[256], pl[64], want[256]; size_t n;
    memset(want, 0, sizeof want); memset(pl, 0, sizeof pl); pl[0] = 0x20; pl[1] = 0x00; pl[2] = 0xF8; n = mk(b, 0x00, 1, 1, pl, 3); tol_case("t_fixed_pad_rgb1", b, n, want, 3, 1);
    pl[0] = 0x50; pl[1] = 0x00; pl[2] = 0x01; pl[3] = 0xF3; n = mk(b, 0x00, 1, 1, pl, 4); want[0] = 3; want[1] = 0; want[2] = 0; tol_case("t_sparse_small_nibble", b, n, want, 3, 1);
    pl[0] = 0x08; pl[1] = 0x00; pl[2] = 0xFF; pl[3] = 0xFF; n = mk(b, 0x00, 16, 1, pl, 4); memset(want, 0, 48); tol_case("t_nonminimal_fixed_rgb16", b, n, want, 48, 1);
    pl[0] = 0x68; pl[1] = 0x00; pl[2] = 0x05; n = mk(b, 0x00, 16, 1, pl, 3); { size_t i; for (i = 0; i < 16; i++) { want[3*i] = (uint8_t)(5u * (i + 1u)); want[3*i+1] = 0; want[3*i+2] = 0; } } tol_case("t_const_rgb16", b, n, want, 48, 1);
    pl[0] = 0x00; pl[1] = 0x00; n = mk(b, 0x24, 1, 1, pl, 2); want[0] = 0; want[1] = 0; want[2] = 0; want[3] = 255; tol_case("t_rgba_implicit_alpha", b, n, want, 4, 1);
    pl[0] = 0x68; pl[1] = 0x00; pl[2] = 0x00; pl[3] = 0x00; pl[4] = 0xAA; pl[5] = 0xAA; pl[6] = 0xAA; pl[7] = 0xAA; n = mk(b, 0x01, 16, 2, pl, 8); memset(want, 0, 48); tol_case("t_yuv_escape_nonmin", b, n, want, 48, 1);
    { uint32_t hdr = (31u << 7) | (31u << 17); pl[0] = (uint8_t)hdr; pl[1] = (uint8_t)(hdr >> 8); pl[2] = (uint8_t)(hdr >> 16); pl[3] = (uint8_t)(hdr >> 24); n = mk(b, 0x01, 16, 2, pl, 4); memset(want, 0, 48); tol_case("t_yuv_n0_fields", b, n, want, 48, 1); }
    pl[0] = 0x20; pl[1] = 0x00; pl[2] = 0x00; pl[3] = 0x00; pl[4] = 0xF8; n = mk(b, 0x01, 1, 1, pl, 5); memset(want, 0, 3); tol_case("t_fixed_pad_yuv1", b, n, want, 3, 1);
    pl[0] = 0x50; pl[1] = 0x00; pl[2] = 0x00; pl[3] = 0x00; pl[4] = 0x01; pl[5] = 0xF3; n = mk(b, 0x01, 1, 1, pl, 6); want[0] = 3; want[1] = 0; want[2] = 0; tol_case("t_sparse_small_yuv1", b, n, want, 3, 1);
    memset(pl, 0, sizeof pl); pl[0] = 0x03; pl[4] = 0x87; pl[5] = 0x00; pl[6] = 0xFE; pl[7] = 0xFF; n = mk(b, 0x15, 16, 2, pl, 8);
    memset(want, 0, 80); { size_t i; for (i = 0; i < 16; i++) want[48 + i] = 255; } tol_case("t_yuva_am3_k1", b, n, want, 80, 1);
    memset(pl, 0, sizeof pl); pl[0] = 0x03; pl[4] = 0xC3; pl[5] = 0x00; n = mk(b, 0x15, 16, 2, pl, 6); memset(want, 0, 80); tol_case("t_yuva_am3_fieldonly", b, n, want, 80, 1);
    memset(pl, 0, sizeof pl); pl[0] = 0x03; pl[4] = 0x0F; pl[5] = 0x00; n = mk(b, 0x15, 16, 2, pl, 6); memset(want, 0, 80); tol_case("t_yuva_am3_mask3", b, n, want, 80, 1);
    memset(pl, 0, sizeof pl); pl[0] = 0x03; pl[4] = 0x07; pl[5] = 0x07; n = mk(b, 0x15, 16, 2, pl, 6); tol_case("t_yuva_am3_esc_trunc", b, n, 0, 0, 0);
}

static void cross_dump_sample(uint32_t w, uint32_t h, uint32_t fmt, int pat) {
    size_t rn = raw_n(fmt, w, h), sn = 0; uint8_t *raw = (uint8_t *)malloc(rn), *s = 0; qoi_next_desc d; int r; char nm[128];
    if (!g_dumpdir) { free(raw); return; }
    fill_raw(raw, fmt, w, h, pat); memset(&d, 0, sizeof d); d.width = w; d.height = h; d.format = fmt;
    r = qoi_next_encode(raw, &d, &s, &sn);
    if (r == QOI_NEXT_OK) { snprintf(nm, sizeof nm, "c_%s_%ux%u_p%d", fname(fmt), w, h, pat); dump_case(nm, s, sn, raw, rn); }
    free(s); free(raw);
}

int main(int argc, char **argv) {
    static const uint32_t dims_full[][2] = {
        {1,1},{1,2},{2,1},{1,7},{7,1},{2,2},{3,5},{5,3},{7,9},{8,8},{9,7},
        {15,16},{16,15},{16,16},{17,1},{17,3},{31,3},{32,2},{33,3},{33,19},
        {47,5},{48,33},{63,2},{64,2},{65,3},{123,77},{127,3},{128,3},{129,5},
        {255,3},{256,2},{257,129},{511,2},{1024,2},{4096,2},{5200,1},{8192,2},
        {13000,2},{32,600},{33,257},{120,120},{16,340},{1,65535},{65535,1},{65535,2},{64,64}
    };
    static const uint32_t dims_quick[][2] = {
        {1,1},{1,2},{2,1},{1,7},{3,5},{7,9},{16,16},{17,3},{31,3},{33,3},{33,19},{120,120},{32,600},{257,129},{16,340}
    };
    const int quick = getenv("VERIFY_QUICK") != 0;
    const uint32_t (*dims)[2] = quick ? dims_quick : dims_full;
    size_t ndims = quick ? sizeof dims_quick / sizeof dims_quick[0] : sizeof dims_full / sizeof dims_full[0];
    uint32_t f; int pat; size_t di;
    if (argc > 1) g_dumpdir = argv[1];
    for (f = 0; f < 4; f++) for (di = 0; di < ndims; di++) for (pat = 0; pat < 12; pat++) roundtrip(dims[di][0], dims[di][1], f, pat);
    neg_crafted();
    { static const uint32_t fd[][2] = {{1,1},{3,5},{16,16},{17,3},{32,2},{33,19}}; size_t i; unsigned ff;
      for (ff = 0; ff < 4; ff++) for (i = 0; i < sizeof fd / sizeof fd[0]; i++) { fuzz_stream("f", fd[i][0], fd[i][1], ff, 2 + (int)(i & 1)); fuzz_stream("f", fd[i][0], fd[i][1], ff, 5); } }
    tol_tests();
    if (g_dumpdir) { static const uint32_t cw[][2] = {{1,1},{3,5},{7,9},{16,16},{17,3},{33,19},{48,33},{120,120},{13,7},{31,3}}; static const int cp[] = {0,2,4,5,9,11}; size_t i; int k;
        for (f = 0; f < 4; f++) for (i = 0; i < sizeof cw / sizeof cw[0]; i++) for (k = 0; k < 6; k++) cross_dump_sample(cw[i][0], cw[i][1], f, cp[k]); }
    printf("verify16 harness: cases=%d failures=%d negative=%d negative_failures=%d fuzz=%d fuzz_failures=%d tolerance=%d tolerance_failures=%d\n", g_cases, g_fail, g_neg, g_negfail, g_fuzz, g_fuzzfail, g_tol, g_tolfail);
    return (g_fail || g_negfail || g_fuzzfail || g_tolfail) ? 1 : 0;
}
