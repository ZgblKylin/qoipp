/* test_equiv.c - byte-for-byte equivalence of scalar / SIMD 16-sample kernels
 * against the c99ref16 block oracle and the pre_round17 HALF_FIXED definition.
 * x86:   -DQN_TEST_AVX2, link qn_kernel_scalar.c + qn_kernel_avx2.c
 * arm64: link qn_kernel_scalar.c + qn_kernel_neon.c (static, run under QEMU). */
#define QOI_NEXT_IMPLEMENTATION
#include "qoi_next.h"
#include "qn_kernel.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(QN_TEST_AVX2)
#define QN_SIMD_NAME "avx2"
static void s_fixed_pack(uint8_t *d, const uint8_t *s, unsigned n, unsigned w) { qn_fixed_pack_avx2(d, s, n, w); }
static void s_fixed_unpack(uint8_t *d, const uint8_t *s, unsigned n, unsigned w) { qn_fixed_unpack_avx2(d, s, n, w); }
static int s_half_emit(uint8_t *d, const uint8_t *s, unsigned n, unsigned w0, unsigned w1) { return qn_half_emit_avx2(d, s, n, w0, w1); }
static int s_half_get(uint8_t *d, const uint8_t *s, size_t av, unsigned n) { return qn_half_get_avx2(d, s, av, n); }
static void s_left_res(uint8_t *d, const uint8_t *s, unsigned p) { qn_left_residual_avx2(d, s, p); }
static void s_left_rec(uint8_t *s, const uint8_t *d, unsigned p) { qn_left_recon_avx2(s, d, p); }
static void s_up_res(uint8_t *d, const uint8_t *s, const uint8_t *u) { qn_up_residual_avx2(d, s, u); }
static void s_up_rec(uint8_t *s, const uint8_t *d, const uint8_t *u) { qn_up_recon_avx2(s, d, u); }
static void s_rgb_fwd(uint8_t *r, uint8_t *g, uint8_t *b, const uint8_t *p) { qn_rgb_forward_avx2(r, g, b, p); }
static void s_rgb_inv(uint8_t *p, const uint8_t *r, const uint8_t *g, const uint8_t *b) { qn_rgb_inverse_avx2(p, r, g, b); }
static void s_rgba_fwd(uint8_t *r, uint8_t *g, uint8_t *b, uint8_t *a, const uint8_t *p) { qn_rgba_forward_avx2(r, g, b, a, p); }
static void s_rgba_inv(uint8_t *p, const uint8_t *r, const uint8_t *g, const uint8_t *b, const uint8_t *a) { qn_rgba_inverse_avx2(p, r, g, b, a); }
#elif defined(__ARM_NEON)
#define QN_SIMD_NAME "neon"
static void s_fixed_pack(uint8_t *d, const uint8_t *s, unsigned n, unsigned w) { qn_fixed_pack_neon(d, s, n, w); }
static void s_fixed_unpack(uint8_t *d, const uint8_t *s, unsigned n, unsigned w) { qn_fixed_unpack_neon(d, s, n, w); }
static int s_half_emit(uint8_t *d, const uint8_t *s, unsigned n, unsigned w0, unsigned w1) { return qn_half_emit_neon(d, s, n, w0, w1); }
static int s_half_get(uint8_t *d, const uint8_t *s, size_t av, unsigned n) { return qn_half_get_neon(d, s, av, n); }
static void s_left_res(uint8_t *d, const uint8_t *s, unsigned p) { qn_left_residual_neon(d, s, p); }
static void s_left_rec(uint8_t *s, const uint8_t *d, unsigned p) { qn_left_recon_neon(s, d, p); }
static void s_up_res(uint8_t *d, const uint8_t *s, const uint8_t *u) { qn_up_residual_neon(d, s, u); }
static void s_up_rec(uint8_t *s, const uint8_t *d, const uint8_t *u) { qn_up_recon_neon(s, d, u); }
static void s_rgb_fwd(uint8_t *r, uint8_t *g, uint8_t *b, const uint8_t *p) { qn_rgb_forward_neon(r, g, b, p); }
static void s_rgb_inv(uint8_t *p, const uint8_t *r, const uint8_t *g, const uint8_t *b) { qn_rgb_inverse_neon(p, r, g, b); }
static void s_rgba_fwd(uint8_t *r, uint8_t *g, uint8_t *b, uint8_t *a, const uint8_t *p) { qn_rgba_forward_neon(r, g, b, a, p); }
static void s_rgba_inv(uint8_t *p, const uint8_t *r, const uint8_t *g, const uint8_t *b, const uint8_t *a) { qn_rgba_inverse_neon(p, r, g, b, a); }
#else
#error "define QN_TEST_AVX2 or build for AArch64 NEON"
#endif

static uint64_t rng_s = 0x9E3779B97F4A7C15ull;
static uint64_t rng_next(void) { uint64_t x = rng_s; x ^= x >> 12; x ^= x << 25; x ^= x >> 27; rng_s = x; return x * 2685821657736338717ull; }
static void fill_rand(uint8_t *p, size_t n) { size_t i; for (i = 0; i < n; i++) p[i] = (uint8_t)(rng_next() >> 24); }

typedef struct { const char *name; unsigned long long n, bad; } Cat;
static Cat cats[48];
static int ncats = 0;
static int shown = 0;
static void note(const char *name, int ok) {
    int i;
    for (i = 0; i < ncats; i++) if (strcmp(cats[i].name, name) == 0) break;
    if (i == ncats) { cats[ncats].name = name; cats[ncats].n = 0; cats[ncats].bad = 0; ncats++; }
    cats[i].n++; if (!ok) cats[i].bad++;
}
static void show_mismatch(const char *what, unsigned long long idx, const uint8_t *a, const uint8_t *b, size_t n) {
    size_t i, cnt = 0;
    if (shown >= 8) return;
    shown++;
    printf("FAIL %s at #%llu (len %u):", what, idx, (unsigned)n);
    for (i = 0; i < n && cnt < 12; i++) if (a[i] != b[i]) { printf(" [%u] %02X!=%02X", (unsigned)i, a[i], b[i]); cnt++; }
    printf("\n");
}

/* ---- HALF_FIXED oracle built from c99ref16 qn_pack8/qn_unpack8 helpers ---- */
static int half_oracle_emit(uint8_t *dst, const uint8_t *d, unsigned n, unsigned w0, unsigned w1) {
    uint8_t t[24] = {0}, s8[8] = {0};
    unsigned k, nb1, i;
    if (n < 9u || n > 16u || w0 > 8u || w1 > 8u) return 0;
    k = n - 8u; nb1 = (k * w1 + 7u) / 8u;
    t[0] = (uint8_t)(w0 | (w1 << 4));
    if (w0 != 0u) qn_st64(t + 1, qn_pack8(qn_add8(qn_ld64(d), (uint64_t)(1u << (w0 - 1u)) * QN_ONE), w0));
    if (w1 != 0u) {
        for (i = 0; i < k; i++) s8[i] = (uint8_t)((d[8u + i] + (1u << (w1 - 1u))) & 0xFFu);
        qn_st64(t + 1 + w0, qn_pack8(qn_ld64(s8), w1));
    }
    memcpy(dst, t, 1u + w0 + nb1);
    return (int)(1u + w0 + nb1);
}
static int half_oracle_get(uint8_t *d, const uint8_t *src, size_t avail, unsigned n) {
    unsigned w0, w1, k, nb1, i; uint8_t t8[8] = {0};
    if (n < 9u || n > 16u || avail < 1u) return -1;
    w0 = src[0] & 15u; w1 = src[0] >> 4;
    if (w0 > 8u || w1 > 8u) return -1;
    k = n - 8u; nb1 = (k * w1 + 7u) / 8u;
    if (avail < (size_t)(1u + w0 + nb1)) return -1;
    memset(d, 0, 16);
    if (w0 != 0u) { uint64_t y; memset(t8, 0, sizeof t8); memcpy(t8, src + 1, w0); y = qn_sub8(qn_unpack8(qn_ld64(t8), w0), (uint64_t)(1u << (w0 - 1u)) * QN_ONE); for (i = 0; i < 8u; i++) d[i] = (uint8_t)(y >> (8u * i)); }
    if (w1 != 0u) { uint64_t y; memset(t8, 0, sizeof t8); memcpy(t8, src + 1 + w0, nb1); y = qn_sub8(qn_unpack8(qn_ld64(t8), w1), (uint64_t)(1u << (w1 - 1u)) * QN_ONE); for (i = 0; i < k; i++) d[8u + i] = (uint8_t)(y >> (8u * i)); }
    return (int)(1u + w0 + nb1);
}

/* ---- FIXED pack/unpack, n=1..16, w=1..8 ---- */
static void test_fixed(void) {
    uint8_t d[16], dd[16], oref[32], osc[32], osi[32], exp[16], dsc[16], dsi[16];
    unsigned t, n, w, i;
    for (n = 1; n <= 16u; n++) {
        unsigned reps = (n == 16u) ? 600u : 40u;
        for (t = 0; t < reps; t++) {
            fill_rand(d, 16);
            for (w = 1; w <= 8u; w++) {
                uint64_t lo, hi; QnPlan pl; uint8_t *pe; const uint8_t *pp; uint64_t rlo, rhi; int ok = 1;
                unsigned nb = (n * w + 7u) / 8u;
                /* c99ref16's n<16 FIXED path packs unmasked value bytes; valid FIXED blocks
                 * have (d + bias) < 2^w. n==16 goes through pack8 which masks, so any bytes work. */
                if (n < 16u) { unsigned m = (1u << w) - 1u, bias = 1u << (w - 1u); for (i = 0; i < 16u; i++) dd[i] = (uint8_t)(((((unsigned)d[i]) & m) - bias) & 0xFFu); }
                else memcpy(dd, d, 16);
                memset(&pl, 0, sizeof pl);
                lo = qn_ld64(dd); hi = qn_ld64(dd + 8);
                pl.lo = lo; pl.hi = hi; pl.tag = (uint8_t)w; pl.w = (uint8_t)w; pl.cost = (uint8_t)(n == 16u ? 2u * w : nb);
                memset(oref, 0xA5, sizeof oref); memset(osc, 0x5A, sizeof osc); memset(osi, 0x3C, sizeof osi);
                pe = qn_emit(oref, &pl, n, 0);
                if ((size_t)(pe - oref) != (n == 16u ? 2u * w : nb)) ok = 0;
                qn_fixed_pack_scalar(osc, dd, n, w);
                s_fixed_pack(osi, dd, n, w);
                if (memcmp(oref, osc, nb) != 0 || memcmp(oref, osi, nb) != 0) { ok = 0; show_mismatch("fixed-pack", t, oref, osi, nb); }
                pp = oref;
                if (!qn_get_block(&pp, oref + 32, w, n, &rlo, &rhi, 0)) ok = 0;
                for (i = 0; i < 16u; i++) exp[i] = i < n ? (uint8_t)qn_byte(rlo, rhi, i) : 0u;
                qn_fixed_unpack_scalar(dsc, oref, n, w);
                s_fixed_unpack(dsi, oref, n, w);
                if (memcmp(exp, dsc, 16) != 0 || memcmp(exp, dsi, 16) != 0) { ok = 0; show_mismatch("fixed-unpack", t, exp, dsi, 16); }
                note(n == 16u ? "fixed_n16" : "fixed_short", ok);
            }
        }
    }
}

/* ---- HALF_FIXED 8+8 (n=9..16, w0/w1=0..8) ---- */
static void test_half(void) {
    uint8_t d[16], oref[32], osc[32], osi[32], do_[16], dsc[16], dsi[16], bad[32];
    unsigned t, n, w0, w1;
    int ir, is, iv;
    for (n = 9; n <= 16u; n++) {
        for (w0 = 0; w0 <= 8u; w0++) {
            for (w1 = 0; w1 <= 8u; w1++) {
                for (t = 0; t < 24u; t++) {
                    int len_ref, len_sc, len_si, ok = 1;
                    fill_rand(d, 16);
                    memset(oref, 0x11, sizeof oref); memset(osc, 0x22, sizeof osc); memset(osi, 0x33, sizeof osi);
                    len_ref = half_oracle_emit(oref, d, n, w0, w1);
                    len_sc = qn_half_emit_scalar(osc, d, n, w0, w1);
                    len_si = s_half_emit(osi, d, n, w0, w1);
                    if (len_ref <= 0 || len_ref != len_sc || len_ref != len_si) ok = 0;
                    else if (memcmp(oref, osc, (size_t)len_ref) != 0 || memcmp(oref, osi, (size_t)len_ref) != 0) { ok = 0; show_mismatch("half-emit", t, oref, osi, (size_t)len_ref); }
                    if (ok) {
                        if (half_oracle_get(do_, oref, (size_t)len_ref, n) != len_ref) ok = 0;
                        if (qn_half_get_scalar(dsc, oref, (size_t)len_ref, n) != len_ref) ok = 0;
                        if (s_half_get(dsi, oref, (size_t)len_ref, n) != len_ref) ok = 0;
                        if (memcmp(do_, dsc, 16) != 0 || memcmp(do_, dsi, 16) != 0) { ok = 0; show_mismatch("half-get", t, do_, dsi, 16); }
                        if (len_ref > 1) {
                            if (qn_half_get_scalar(bad, oref, (size_t)len_ref - 1u, n) != -1) ok = 0;
                            if (s_half_get(bad, oref, (size_t)len_ref - 1u, n) != -1) ok = 0;
                        }
                    }
                    note("half_fixed", ok);
                }
            }
        }
    }
    fill_rand(d, 16);
    ir = half_oracle_emit(oref, d, 8, 1, 1); is = qn_half_emit_scalar(osc, d, 8, 1, 1); iv = s_half_emit(osi, d, 8, 1, 1);
    note("half_invalid", ir == 0 && is == 0 && iv == 0);
    ir = half_oracle_emit(oref, d, 16, 9, 1); is = qn_half_emit_scalar(osc, d, 16, 9, 1); iv = s_half_emit(osi, d, 16, 9, 1);
    note("half_invalid", ir == 0 && is == 0 && iv == 0);
    oref[0] = 0x01; oref[1] = 0;
    ir = half_oracle_get(do_, oref, 1, 16); is = qn_half_get_scalar(dsc, oref, 1, 16); iv = s_half_get(dsi, oref, 1, 16);
    note("half_invalid", ir == -1 && is == -1 && iv == -1);
    oref[0] = 0x91; oref[1] = 0;
    ir = half_oracle_get(do_, oref, sizeof oref, 16); is = qn_half_get_scalar(dsc, oref, sizeof oref, 16); iv = s_half_get(dsi, oref, sizeof oref, 16);
    note("half_invalid", ir == -1 && is == -1 && iv == -1);
}

/* ---- LEFT/UP residual and reconstruction (n=16) ---- */
static void test_pred(void) {
    uint8_t s[16], u[16], expd[16], expd_sc[16], expd_si[16], rec[16], rec_sc[16], rec_si[16];
    unsigned t, prev, i;
    for (t = 0; t < 4096u; t++) {
        uint64_t s0, s1, u0, u1, d0, d1, r0, r1; int ok;
        fill_rand(s, 16); fill_rand(u, 16); prev = (unsigned)(rng_next() & 255u);
        qn_load_n(s, 16, &s0, &s1); qn_load_n(u, 16, &u0, &u1);
        qn_res_left(s0, s1, prev, 16, &d0, &d1);
        for (i = 0; i < 16u; i++) expd[i] = (uint8_t)qn_byte(d0, d1, i);
        qn_left_residual_scalar(expd_sc, s, prev); s_left_res(expd_si, s, prev);
        ok = memcmp(expd, expd_sc, 16) == 0 && memcmp(expd, expd_si, 16) == 0;
        if (!ok) show_mismatch("left-res", t, expd, expd_si, 16);
        note("left_residual", ok);
        qn_recon_left(d0, d1, prev, &r0, &r1);
        for (i = 0; i < 16u; i++) rec[i] = (uint8_t)qn_byte(r0, r1, i);
        qn_left_recon_scalar(rec_sc, expd, prev); s_left_rec(rec_si, expd, prev);
        ok = memcmp(rec, rec_sc, 16) == 0 && memcmp(rec, rec_si, 16) == 0 && memcmp(rec, s, 16) == 0;
        if (!ok) show_mismatch("left-rec", t, rec, rec_si, 16);
        note("left_recon", ok);
        qn_res_up(s0, s1, u0, u1, 16, &d0, &d1);
        for (i = 0; i < 16u; i++) expd[i] = (uint8_t)qn_byte(d0, d1, i);
        qn_up_residual_scalar(expd_sc, s, u); s_up_res(expd_si, s, u);
        ok = memcmp(expd, expd_sc, 16) == 0 && memcmp(expd, expd_si, 16) == 0;
        if (!ok) show_mismatch("up-res", t, expd, expd_si, 16);
        note("up_residual", ok);
        qn_recon_up(d0, d1, u0, u1, &r0, &r1);
        for (i = 0; i < 16u; i++) rec[i] = (uint8_t)qn_byte(r0, r1, i);
        qn_up_recon_scalar(rec_sc, expd, u); s_up_rec(rec_si, expd, u);
        ok = memcmp(rec, rec_sc, 16) == 0 && memcmp(rec, rec_si, 16) == 0 && memcmp(rec, s, 16) == 0;
        if (!ok) show_mismatch("up-rec", t, rec, rec_si, 16);
        note("up_recon", ok);
    }
}

/* ---- RGB/RGBA 16-pixel batch transform ---- */
static void test_rgb(void) {
    uint8_t px[64], ex[64], r[16], g[16], b[16], a[16], sr[16], sg[16], sb[16], sa[16], buf[80], oref[64], vout[64];
    uint64_t w0[4], w1[4];
    unsigned t, i; int ok;
    for (t = 0; t < 4096u; t++) {
        fill_rand(px, 48);
        qn_extract(px, px + 48, 16, 3, w0, w1); qn_fwd(w0, w1);
        for (i = 0; i < 16u; i++) { oref[i] = (uint8_t)qn_byte(w0[0], w1[0], i); oref[16u + i] = (uint8_t)qn_byte(w0[1], w1[1], i); oref[32u + i] = (uint8_t)qn_byte(w0[2], w1[2], i); }
        qn_rgb_forward_scalar(r, g, b, px); s_rgb_fwd(sr, sg, sb, px);
        ok = memcmp(oref, r, 16) == 0 && memcmp(oref, sr, 16) == 0 && memcmp(oref + 16, g, 16) == 0 && memcmp(oref + 16, sg, 16) == 0 && memcmp(oref + 32, b, 16) == 0 && memcmp(oref + 32, sb, 16) == 0;
        if (!ok) show_mismatch("rgb-fwd", t, oref, sr, 16);
        note("rgb_forward", ok);
        fill_rand(px, 48);
        for (i = 0; i < 16u; i++) { r[i] = px[3u * i]; g[i] = px[3u * i + 1u]; b[i] = px[3u * i + 2u]; }
        memset(w0, 0, sizeof w0); memset(w1, 0, sizeof w1);
        for (i = 0; i < 8u; i++) { w0[0] |= (uint64_t)r[i] << (8u * i); w0[1] |= (uint64_t)g[i] << (8u * i); w0[2] |= (uint64_t)b[i] << (8u * i);
            w1[0] |= (uint64_t)r[8u + i] << (8u * i); w1[1] |= (uint64_t)g[8u + i] << (8u * i); w1[2] |= (uint64_t)b[8u + i] << (8u * i); }
        memset(buf, 0xEE, sizeof buf); qn_store_group(buf, w0, w1, 16, 3);
        qn_rgb_inverse_scalar(ex, r, g, b); s_rgb_inv(vout, r, g, b);
        ok = memcmp(buf, ex, 48) == 0 && memcmp(buf, vout, 48) == 0;
        if (!ok) show_mismatch("rgb-inv", t, buf, sr, 48);
        note("rgb_inverse", ok);
        fill_rand(px, 64);
        qn_extract(px, px + 64, 16, 4, w0, w1); qn_fwd(w0, w1);
        for (i = 0; i < 16u; i++) { oref[i] = (uint8_t)qn_byte(w0[0], w1[0], i); oref[16u + i] = (uint8_t)qn_byte(w0[1], w1[1], i); oref[32u + i] = (uint8_t)qn_byte(w0[2], w1[2], i); oref[48u + i] = (uint8_t)qn_byte(w0[3], w1[3], i); }
        qn_rgba_forward_scalar(r, g, b, a, px); s_rgba_fwd(sr, sg, sb, sa, px);
        ok = memcmp(oref, r, 16) == 0 && memcmp(oref, sr, 16) == 0 && memcmp(oref + 16, g, 16) == 0 && memcmp(oref + 16, sg, 16) == 0 && memcmp(oref + 32, b, 16) == 0 && memcmp(oref + 32, sb, 16) == 0 && memcmp(oref + 48, a, 16) == 0 && memcmp(oref + 48, sa, 16) == 0;
        if (!ok) show_mismatch("rgba-fwd", t, oref, sr, 16);
        note("rgba_forward", ok);
        fill_rand(px, 64);
        for (i = 0; i < 16u; i++) { r[i] = (uint8_t)(px[4u * i] - px[4u * i + 1u]); g[i] = px[4u * i + 1u]; b[i] = (uint8_t)(px[4u * i + 2u] - px[4u * i + 1u]); a[i] = px[4u * i + 3u]; }
        memset(w0, 0, sizeof w0); memset(w1, 0, sizeof w1);
        for (i = 0; i < 8u; i++) { w0[0] |= (uint64_t)r[i] << (8u * i); w0[1] |= (uint64_t)g[i] << (8u * i); w0[2] |= (uint64_t)b[i] << (8u * i); w0[3] |= (uint64_t)a[i] << (8u * i);
            w1[0] |= (uint64_t)r[8u + i] << (8u * i); w1[1] |= (uint64_t)g[8u + i] << (8u * i); w1[2] |= (uint64_t)b[8u + i] << (8u * i); w1[3] |= (uint64_t)a[8u + i] << (8u * i); }
        memset(buf, 0xEE, sizeof buf); qn_store_group(buf, w0, w1, 16, 4);
        qn_rgba_inverse_scalar(ex, r, g, b, a); s_rgba_inv(vout, r, g, b, a);
        ok = memcmp(buf, ex, 64) == 0 && memcmp(buf, vout, 64) == 0 && memcmp(buf, px, 64) == 0;
        if (!ok) show_mismatch("rgba-inv", t, buf, sr, 64);
        note("rgba_inverse", ok);
    }
}

/* ---- real-data manifest blocks ---- */
static int split_tabs(char *line, char *cols[], int maxc) {
    int nc = 0; char *q = line;
    cols[nc++] = q;
    while (*q) { if (*q == '\t' && nc < maxc) { *q = 0; cols[nc++] = q + 1; } q++; }
    return nc;
}
static unsigned char *slurp_file(const char *path, size_t *out_n) {
    FILE *f = fopen(path, "rb"); long sz; unsigned char *b;
    if (!f) return 0;
    if (fseek(f, 0, SEEK_END)) { fclose(f); return 0; }
    sz = ftell(f); if (sz < 0) { fclose(f); return 0; }
    rewind(f);
    b = (unsigned char *)malloc((size_t)sz + 1u);
    if (!b) { fclose(f); return 0; }
    if (sz > 0 && fread(b, 1, (size_t)sz, f) != (size_t)sz) { free(b); fclose(f); return 0; }
    fclose(f); *out_n = (size_t)sz; return b;
}

static void check_real_pred(const uint8_t *s, const uint8_t *u, unsigned prev, unsigned long long idx) {
    uint8_t exp[16], sc[16], si[16], rec[16], rsc[16], rsi[16], oref[32], osc[32], osi[32], expd[16], dsc[16], dsi[16];
    uint64_t s0, s1, u0, u1, d0, d1, r0, r1; unsigned i, w; int ok;
    qn_load_n(s, 16, &s0, &s1); qn_load_n(u, 16, &u0, &u1);
    qn_res_left(s0, s1, prev, 16, &d0, &d1);
    for (i = 0; i < 16u; i++) exp[i] = (uint8_t)qn_byte(d0, d1, i);
    qn_left_residual_scalar(sc, s, prev); s_left_res(si, s, prev);
    ok = memcmp(exp, sc, 16) == 0 && memcmp(exp, si, 16) == 0;
    if (!ok) show_mismatch("real-left-res", idx, exp, si, 16);
    note("real_left_residual", ok);
    qn_recon_left(d0, d1, prev, &r0, &r1);
    for (i = 0; i < 16u; i++) rec[i] = (uint8_t)qn_byte(r0, r1, i);
    qn_left_recon_scalar(rsc, exp, prev); s_left_rec(rsi, exp, prev);
    ok = memcmp(rec, rsc, 16) == 0 && memcmp(rec, rsi, 16) == 0 && memcmp(rec, s, 16) == 0;
    if (!ok) show_mismatch("real-left-rec", idx, rec, rsi, 16);
    note("real_left_recon", ok);
    qn_res_up(s0, s1, u0, u1, 16, &d0, &d1);
    for (i = 0; i < 16u; i++) expd[i] = (uint8_t)qn_byte(d0, d1, i);
    qn_up_residual_scalar(sc, s, u); s_up_res(si, s, u);
    ok = memcmp(expd, sc, 16) == 0 && memcmp(expd, si, 16) == 0;
    if (!ok) show_mismatch("real-up-res", idx, expd, si, 16);
    note("real_up_residual", ok);
    qn_recon_up(d0, d1, u0, u1, &r0, &r1);
    for (i = 0; i < 16u; i++) rec[i] = (uint8_t)qn_byte(r0, r1, i);
    qn_up_recon_scalar(rsc, expd, u); s_up_rec(rsi, expd, u);
    ok = memcmp(rec, rsc, 16) == 0 && memcmp(rec, rsi, 16) == 0 && memcmp(rec, s, 16) == 0;
    if (!ok) show_mismatch("real-up-rec", idx, rec, rsi, 16);
    note("real_up_recon", ok);
    for (w = 1; w <= 8u; w++) {
        QnPlan pl; uint8_t *pe; const uint8_t *pp; uint64_t rlo, rhi; unsigned nb = 2u * w;
        memset(&pl, 0, sizeof pl); pl.lo = d0;
        qn_load_n(expd, 16, &pl.lo, &pl.hi);
        pl.tag = (uint8_t)w; pl.w = (uint8_t)w; pl.cost = (uint8_t)nb;
        memset(oref, 0xA5, sizeof oref); memset(osc, 0x5A, sizeof osc); memset(osi, 0x3C, sizeof osi);
        pe = qn_emit(oref, &pl, 16, 0); ok = (size_t)(pe - oref) == nb;
        qn_fixed_pack_scalar(osc, expd, 16, w); s_fixed_pack(osi, expd, 16, w);
        if (memcmp(oref, osc, nb) != 0 || memcmp(oref, osi, nb) != 0) { ok = 0; show_mismatch("real-fixed-pack", idx, oref, osi, nb); }
        pp = oref;
        if (!qn_get_block(&pp, oref + 32, w, 16, &rlo, &rhi, 0)) ok = 0;
        for (i = 0; i < 16u; i++) exp[i] = (uint8_t)qn_byte(rlo, rhi, i);
        qn_fixed_unpack_scalar(dsc, oref, 16, w); s_fixed_unpack(dsi, oref, 16, w);
        if (memcmp(exp, dsc, 16) != 0 || memcmp(exp, dsi, 16) != 0) { ok = 0; show_mismatch("real-fixed-unpack", idx, exp, dsi, 16); }
        note("real_fixed", ok);
    }
    {
        unsigned w0 = (unsigned)(idx % 9u), w1 = (unsigned)((idx / 9u) % 9u); int lr, ls, lv, ok;
        memset(oref, 0x11, sizeof oref); memset(osc, 0x22, sizeof osc); memset(osi, 0x33, sizeof osi);
        lr = half_oracle_emit(oref, expd, 16, w0, w1); ls = qn_half_emit_scalar(osc, expd, 16, w0, w1); lv = s_half_emit(osi, expd, 16, w0, w1);
        ok = lr > 0 && lr == ls && lr == lv && memcmp(oref, osc, (size_t)lr) == 0 && memcmp(oref, osi, (size_t)lr) == 0;
        if (ok) {
            if (half_oracle_get(exp, oref, (size_t)lr, 16) != lr) ok = 0;
            if (qn_half_get_scalar(dsc, oref, (size_t)lr, 16) != lr) ok = 0;
            if (s_half_get(dsi, oref, (size_t)lr, 16) != lr) ok = 0;
            if (memcmp(exp, dsc, 16) != 0 || memcmp(exp, dsi, 16) != 0) ok = 0;
        }
        note("real_half_fixed", ok);
    }
}

static void check_real_rgb(const uint8_t *px, int nch, unsigned long long idx) {
    uint8_t r[16], g[16], b[16], a[16], sr[16], sg[16], sb[16], sa[16], buf[96], oref[64], ex[64], vout[64], s[16], u[16];
    uint64_t w0[4], w1[4]; unsigned i; int ok;
    qn_extract(px, px + (nch == 4 ? 64 : 48) + 16, 16, nch, w0, w1); qn_fwd(w0, w1);
    for (i = 0; i < 16u; i++) { oref[i] = (uint8_t)qn_byte(w0[0], w1[0], i); oref[16u + i] = (uint8_t)qn_byte(w0[1], w1[1], i); oref[32u + i] = (uint8_t)qn_byte(w0[2], w1[2], i); if (nch == 4) oref[48u + i] = (uint8_t)qn_byte(w0[3], w1[3], i); }
    if (nch == 4) {
        qn_rgba_forward_scalar(r, g, b, a, px); s_rgba_fwd(sr, sg, sb, sa, px);
        ok = memcmp(oref, r, 16) == 0 && memcmp(oref, sr, 16) == 0 && memcmp(oref + 16, g, 16) == 0 && memcmp(oref + 16, sg, 16) == 0 && memcmp(oref + 32, b, 16) == 0 && memcmp(oref + 32, sb, 16) == 0 && memcmp(oref + 48, a, 16) == 0 && memcmp(oref + 48, sa, 16) == 0;
        if (!ok) show_mismatch("real-rgba-fwd", idx, oref, sr, 16);
        note("real_rgba_forward", ok);
        for (i = 0; i < 16u; i++) { r[i] = oref[i]; g[i] = oref[16u + i]; b[i] = oref[32u + i]; a[i] = oref[48u + i]; }
        memset(w0, 0, sizeof w0); memset(w1, 0, sizeof w1);
        for (i = 0; i < 8u; i++) { w0[0] |= (uint64_t)r[i] << (8u * i); w0[1] |= (uint64_t)g[i] << (8u * i); w0[2] |= (uint64_t)b[i] << (8u * i); w0[3] |= (uint64_t)a[i] << (8u * i); w1[0] |= (uint64_t)r[8u + i] << (8u * i); w1[1] |= (uint64_t)g[8u + i] << (8u * i); w1[2] |= (uint64_t)b[8u + i] << (8u * i); w1[3] |= (uint64_t)a[8u + i] << (8u * i); }
        memset(buf, 0xEE, sizeof buf); qn_store_group(buf, w0, w1, 16, 4);
        qn_rgba_inverse_scalar(ex, r, g, b, a); s_rgba_inv(vout, r, g, b, a);
        ok = memcmp(buf, ex, 64) == 0 && memcmp(buf, vout, 64) == 0 && memcmp(buf, px, 64) == 0;
        if (!ok) show_mismatch("real-rgba-inv", idx, buf, sr, 64);
        note("real_rgba_inverse", ok);
    } else {
        qn_rgb_forward_scalar(r, g, b, px); s_rgb_fwd(sr, sg, sb, px);
        ok = memcmp(oref, r, 16) == 0 && memcmp(oref, sr, 16) == 0 && memcmp(oref + 16, g, 16) == 0 && memcmp(oref + 16, sg, 16) == 0 && memcmp(oref + 32, b, 16) == 0 && memcmp(oref + 32, sb, 16) == 0;
        if (!ok) show_mismatch("real-rgb-fwd", idx, oref, sr, 16);
        note("real_rgb_forward", ok);
        for (i = 0; i < 16u; i++) { r[i] = oref[i]; g[i] = oref[16u + i]; b[i] = oref[32u + i]; }
        memset(w0, 0, sizeof w0); memset(w1, 0, sizeof w1);
        for (i = 0; i < 8u; i++) { w0[0] |= (uint64_t)r[i] << (8u * i); w0[1] |= (uint64_t)g[i] << (8u * i); w0[2] |= (uint64_t)b[i] << (8u * i); w1[0] |= (uint64_t)r[8u + i] << (8u * i); w1[1] |= (uint64_t)g[8u + i] << (8u * i); w1[2] |= (uint64_t)b[8u + i] << (8u * i); }
        memset(buf, 0xEE, sizeof buf); qn_store_group(buf, w0, w1, 16, 3);
        qn_rgb_inverse_scalar(ex, r, g, b); s_rgb_inv(vout, r, g, b);
        ok = memcmp(buf, ex, 48) == 0 && memcmp(buf, vout, 48) == 0 && memcmp(buf, px, 48) == 0;
        if (!ok) show_mismatch("real-rgb-inv", idx, buf, sr, 48);
        note("real_rgb_inverse", ok);
    }
    for (i = 0; i < 16u; i++) { s[i] = px[(size_t)i * (unsigned)nch]; u[i] = px[(size_t)i * (unsigned)nch + 1u]; }
    check_real_pred(s, u, (unsigned)(idx & 255u), idx);
}

static void test_real_rgb_manifest(const char *manifest, int nch) {
    FILE *f = fopen(manifest, "rb"); char line[4096]; int header = 1; unsigned long long budget = 0;
    if (!f) { printf("WARN cannot open %s\n", manifest); return; }
    while (fgets(line, sizeof line, f) && budget < 48u) {
        char *cols[12]; int nc; size_t len = strlen(line), raw_n = 0; unsigned w, h, y; unsigned char *raw;
        if (header) { header = 0; continue; }
        while (len && (line[len - 1] == '\n' || line[len - 1] == '\r')) line[--len] = 0;
        if (!len) continue;
        nc = split_tabs(line, cols, 12);
        if (nc < 8) continue;
        if (strtoull(cols[7], 0, 10) > 64000000ull) continue;
        w = (unsigned)strtoul(cols[4], 0, 10); h = (unsigned)strtoul(cols[5], 0, 10);
        raw = slurp_file(cols[6], &raw_n);
        if (!raw) { printf("WARN cannot read %s\n", cols[6]); continue; }
        if (raw_n != (size_t)w * h * (unsigned)nch) { free(raw); continue; }
        for (y = 0; y < h && budget < 48u; y++) {
            unsigned x;
            for (x = 0; x + 16u <= w && budget < 48u; x += 16u) {
                check_real_rgb(raw + ((size_t)y * w + x) * (unsigned)nch, nch, budget);
                budget++;
            }
        }
        free(raw);
    }
    fclose(f);
    printf("real rgb manifest %s: blocks=%llu\n", manifest, budget);
}

static void test_real_yuv_manifest(const char *manifest, int yuva) {
    FILE *f = fopen(manifest, "rb"); char line[4096]; int header = 1; unsigned long long budget = 0;
    if (!f) { printf("WARN cannot open %s\n", manifest); return; }
    while (fgets(line, sizeof line, f) && budget < 48u) {
        char *cols[12]; int nc; size_t len = strlen(line), raw_n = 0; unsigned w, h, y, cw, ch; unsigned char *raw, *Y, *U, *V, *A = 0;
        if (header) { header = 0; continue; }
        while (len && (line[len - 1] == '\n' || line[len - 1] == '\r')) line[--len] = 0;
        if (!len) continue;
        nc = split_tabs(line, cols, 12);
        if (nc < 8) continue;
        if (strtoull(cols[7], 0, 10) > 64000000ull) continue;
        w = (unsigned)strtoul(cols[4], 0, 10); h = (unsigned)strtoul(cols[5], 0, 10);
        cw = (w + 1u) / 2u; ch = (h + 1u) / 2u;
        raw = slurp_file(cols[6], &raw_n);
        if (!raw) { printf("WARN cannot read %s\n", cols[6]); continue; }
        if (raw_n != (size_t)w * h + 2u * (size_t)cw * ch + (yuva ? (size_t)w * h : 0u)) { free(raw); continue; }
        Y = raw; U = Y + (size_t)w * h; V = U + (size_t)cw * ch; A = yuva ? V + (size_t)cw * ch : 0;
        for (y = 0; y < h && budget < 48u; y++) {
            unsigned x;
            for (x = 0; x + 16u <= w && budget < 48u; x += 16u) {
                const uint8_t *s = Y + (size_t)y * w + x, *u = y > 0u ? s - w : s;
                check_real_pred(s, u, x > 0u ? (unsigned)s[-1] : 0u, budget);
                budget++;
            }
        }
        for (y = 0; y < ch && budget < 48u; y++) {
            unsigned x;
            for (x = 0; x + 16u <= cw && budget < 48u; x += 16u) {
                const uint8_t *s = U + (size_t)y * cw + x, *u = y > 0u ? s - cw : s;
                check_real_pred(s, u, x > 0u ? (unsigned)s[-1] : 0u, budget);
                budget++;
            }
        }
        if (A) {
            for (y = 0; y < h && budget < 48u; y++) {
                unsigned x;
                for (x = 0; x + 16u <= w && budget < 48u; x += 16u) {
                    const uint8_t *s = A + (size_t)y * w + x, *u = y > 0u ? s - w : s;
                    check_real_pred(s, u, x > 0u ? (unsigned)s[-1] : 0u, budget);
                    budget++;
                }
            }
        }
        free(raw);
    }
    fclose(f);
    printf("real yuv manifest %s: blocks=%llu\n", manifest, budget);
}

int main(void) {
    int i; unsigned long long total = 0, bad = 0;
    printf("QN 16-sample kernel equivalence harness (simd=%s)\n", QN_SIMD_NAME);
    test_fixed();
    test_half();
    test_pred();
    test_rgb();
    test_real_rgb_manifest("research/qoi-next/perf14/manifests/rgb_strat.tsv", 3);
    test_real_rgb_manifest("research/qoi-next/perf14/manifests/rgba_strat.tsv", 4);
    test_real_yuv_manifest("research/qoi-next/perf14/manifests/i420_strat.tsv", 0);
    test_real_yuv_manifest("research/qoi-next/perf14/manifests/yuva_strat.tsv", 1);
    printf("%-24s %12s %10s\n", "category", "blocks", "failures");
    for (i = 0; i < ncats; i++) { printf("%-24s %12llu %10llu\n", cats[i].name, cats[i].n, cats[i].bad); total += cats[i].n; bad += cats[i].bad; }
    printf("TOTAL blocks=%llu failures=%llu\n", total, bad);
    printf("RESULT: %s\n", (bad == 0u && total >= 10000u) ? "PASS" : "FAIL");
    return (bad == 0u && total >= 10000u) ? 0 : 1;
}
