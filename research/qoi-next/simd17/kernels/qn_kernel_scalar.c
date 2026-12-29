/* qn_kernel_scalar.c - pure C99 SWAR reference for the 16-sample kernels.
 * Mirrors the scalar block helpers in c99ref16/qoi_next.h; compiled without AVX2. */
#include "qn_kernel.h"
#include <string.h>

#define QN_ONE 0x0101010101010101ull
#define QN_LO 0x7f7f7f7f7f7f7f7full
#define QN_HI 0x8080808080808080ull

static inline uint64_t qn_ld64(const uint8_t *p) { uint64_t v; memcpy(&v, p, 8); return v; }
static inline void qn_st64(uint8_t *p, uint64_t v) { memcpy(p, &v, 8); }
static inline uint64_t qn_add8(uint64_t a, uint64_t b) { return ((a & QN_LO) + (b & QN_LO)) ^ ((a ^ b) & QN_HI); }
static inline uint64_t qn_sub8(uint64_t a, uint64_t b) { return ((a | QN_HI) - (b & QN_LO)) ^ ((a ^ ~b) & QN_HI); }
static inline uint64_t qn_prefix8(uint64_t r) { r = qn_add8(r, r << 8); r = qn_add8(r, r << 16); r = qn_add8(r, r << 32); return r; }

static inline uint64_t qn_pack8(uint64_t x, unsigned w) {
    x &= ((1ull << w) - 1ull) * QN_ONE;
    x = (x & 0x00ff00ff00ff00ffull) | ((x & 0xff00ff00ff00ff00ull) >> (8u - w));
    x = (x & 0x0000ffff0000ffffull) | ((x & 0xffff0000ffff0000ull) >> (16u - 2u * w));
    return (x & 0x00000000ffffffffull) | ((x & 0xffffffff00000000ull) >> (32u - 4u * w));
}

static inline uint64_t qn_unpack8(uint64_t p, unsigned w) {
    uint64_t m4 = (1ull << (4u * w)) - 1ull, m2 = ((1ull << (2u * w)) - 1ull) * 0x0000000100000001ull;
    uint64_t mw = ((1ull << w) - 1ull) * 0x0001000100010001ull, y = (p & m4) | (((p >> (4u * w)) & m4) << 32);
    uint64_t z = (y & m2) | ((y & (m2 << (2u * w))) << (16u - 2u * w));
    return (z & mw) | ((z & (mw << w)) << (8u - w));
}

void qn_fixed_pack_scalar(uint8_t *dst, const uint8_t *d, unsigned n, unsigned w) {
    uint64_t bias = (uint64_t)(1u << (w - 1u));
    if (n == 16u) {
        uint64_t lo = qn_add8(qn_ld64(d), bias * QN_ONE), hi = qn_add8(qn_ld64(d + 8), bias * QN_ONE);
        qn_st64(dst, qn_pack8(lo, w));
        qn_st64(dst + w, qn_pack8(hi, w));
        return;
    }
    { uint8_t t[16] = {0}; unsigned i, nb = (n * w + 7u) / 8u;
      for (i = 0; i < n; i++) t[i] = (uint8_t)((d[i] + (1u << (w - 1u))) & 0xFFu);
      { uint64_t lo = qn_pack8(qn_ld64(t), w), hi = qn_pack8(qn_ld64(t + 8), w);
        qn_st64(t, lo); qn_st64(t + w, hi); }
      memcpy(dst, t, nb); }
}

void qn_fixed_unpack_scalar(uint8_t *d, const uint8_t *src, unsigned n, unsigned w) {
    uint64_t bias = (uint64_t)(1u << (w - 1u)), c0, c1, r0, r1;
    if (n == 16u) { c0 = qn_ld64(src); c1 = qn_ld64(src + w); }
    else { uint8_t t[16] = {0}; unsigned nb = (n * w + 7u) / 8u; memcpy(t, src, nb); c0 = qn_ld64(t); c1 = qn_ld64(t + w); }
    r0 = qn_sub8(qn_unpack8(c0, w), bias * QN_ONE);
    r1 = qn_sub8(qn_unpack8(c1, w), bias * QN_ONE);
    if (n < 8u) r0 &= (1ull << (8u * n)) - 1ull;
    if (n <= 8u) r1 = 0ull;
    else if (n < 16u) r1 &= (1ull << (8u * (n - 8u))) - 1ull;
    qn_st64(d, r0); qn_st64(d + 8, r1);
}

int qn_half_emit_scalar(uint8_t *dst, const uint8_t *d, unsigned n, unsigned w0, unsigned w1) {
    uint8_t t[24] = {0}; unsigned k, nb1, i;
    if (n < 9u || n > 16u || w0 > 8u || w1 > 8u) return 0;
    k = n - 8u; nb1 = (k * w1 + 7u) / 8u;
    t[0] = (uint8_t)(w0 | (w1 << 4));
    if (w0 != 0u) {
        uint64_t x = qn_add8(qn_ld64(d), (uint64_t)(1u << (w0 - 1u)) * QN_ONE);
        qn_st64(t + 1, qn_pack8(x, w0));
    }
    if (w1 != 0u) {
        uint8_t s8[8] = {0};
        for (i = 0; i < k; i++) s8[i] = (uint8_t)((d[8u + i] + (1u << (w1 - 1u))) & 0xFFu);
        qn_st64(t + 1 + w0, qn_pack8(qn_ld64(s8), w1));
    }
    memcpy(dst, t, 1u + w0 + nb1);
    return (int)(1u + w0 + nb1);
}

int qn_half_get_scalar(uint8_t *d, const uint8_t *src, size_t avail, unsigned n) {
    unsigned w0, w1, k, nb1, i;
    if (n < 9u || n > 16u || avail < 1u) return -1;
    w0 = src[0] & 15u; w1 = src[0] >> 4;
    if (w0 > 8u || w1 > 8u) return -1;
    k = n - 8u; nb1 = (k * w1 + 7u) / 8u;
    if (avail < (size_t)(1u + w0 + nb1)) return -1;
    memset(d, 0, 16);
    if (w0 != 0u) {
        uint8_t t8[8] = {0}; uint64_t y;
        memcpy(t8, src + 1, w0);
        y = qn_sub8(qn_unpack8(qn_ld64(t8), w0), (uint64_t)(1u << (w0 - 1u)) * QN_ONE);
        for (i = 0; i < 8u; i++) d[i] = (uint8_t)(y >> (8u * i));
    }
    if (w1 != 0u) {
        uint8_t t8[8] = {0}; uint64_t y;
        memcpy(t8, src + 1 + w0, nb1);
        y = qn_sub8(qn_unpack8(qn_ld64(t8), w1), (uint64_t)(1u << (w1 - 1u)) * QN_ONE);
        for (i = 0; i < k; i++) d[8u + i] = (uint8_t)(y >> (8u * i));
    }
    return (int)(1u + w0 + nb1);
}

void qn_left_residual_scalar(uint8_t d[16], const uint8_t s[16], unsigned prev) {
    uint64_t s0 = qn_ld64(s), s1 = qn_ld64(s + 8);
    qn_st64(d, qn_sub8(s0, (s0 << 8) | (uint64_t)prev));
    qn_st64(d + 8, qn_sub8(s1, (s1 << 8) | (s0 >> 56)));
}

void qn_left_recon_scalar(uint8_t s[16], const uint8_t d[16], unsigned prev) {
    uint64_t d0 = qn_ld64(d), d1 = qn_ld64(d + 8);
    uint64_t a = qn_add8(qn_prefix8(d0), (uint64_t)prev * QN_ONE);
    qn_st64(s, a);
    qn_st64(s + 8, qn_add8(qn_prefix8(d1), (a >> 56) * QN_ONE));
}

void qn_up_residual_scalar(uint8_t d[16], const uint8_t s[16], const uint8_t u[16]) {
    qn_st64(d, qn_sub8(qn_ld64(s), qn_ld64(u)));
    qn_st64(d + 8, qn_sub8(qn_ld64(s + 8), qn_ld64(u + 8)));
}

void qn_up_recon_scalar(uint8_t s[16], const uint8_t d[16], const uint8_t u[16]) {
    qn_st64(s, qn_add8(qn_ld64(d), qn_ld64(u)));
    qn_st64(s + 8, qn_add8(qn_ld64(d + 8), qn_ld64(u + 8)));
}

void qn_rgb_forward_scalar(uint8_t r[16], uint8_t g[16], uint8_t b[16], const uint8_t px[48]) {
    unsigned i;
    for (i = 0; i < 16u; i++) {
        unsigned gv = px[3u * i + 1u];
        r[i] = (uint8_t)((px[3u * i] - gv) & 0xFFu);
        g[i] = (uint8_t)gv;
        b[i] = (uint8_t)((px[3u * i + 2u] - gv) & 0xFFu);
    }
}

void qn_rgb_inverse_scalar(uint8_t px[48], const uint8_t r[16], const uint8_t g[16], const uint8_t b[16]) {
    unsigned i;
    for (i = 0; i < 16u; i++) {
        unsigned gv = g[i];
        px[3u * i] = (uint8_t)((r[i] + gv) & 0xFFu);
        px[3u * i + 1u] = (uint8_t)gv;
        px[3u * i + 2u] = (uint8_t)((b[i] + gv) & 0xFFu);
    }
}

void qn_rgba_forward_scalar(uint8_t r[16], uint8_t g[16], uint8_t b[16], uint8_t a[16], const uint8_t px[64]) {
    unsigned i;
    for (i = 0; i < 16u; i++) {
        unsigned gv = px[4u * i + 1u];
        r[i] = (uint8_t)((px[4u * i] - gv) & 0xFFu);
        g[i] = (uint8_t)gv;
        b[i] = (uint8_t)((px[4u * i + 2u] - gv) & 0xFFu);
        a[i] = px[4u * i + 3u];
    }
}

void qn_rgba_inverse_scalar(uint8_t px[64], const uint8_t r[16], const uint8_t g[16], const uint8_t b[16], const uint8_t a[16]) {
    unsigned i;
    for (i = 0; i < 16u; i++) {
        unsigned gv = g[i];
        px[4u * i] = (uint8_t)((r[i] + gv) & 0xFFu);
        px[4u * i + 1u] = (uint8_t)gv;
        px[4u * i + 2u] = (uint8_t)((b[i] + gv) & 0xFFu);
        px[4u * i + 3u] = a[i];
    }
}

/* ---- fused benchmark loops (scalar) ---- */
void qn_bench_enc_fixed_scalar(uint8_t *dst, const uint8_t *s, unsigned prev, size_t nblocks) {
    size_t i;
    for (i = 0; i < nblocks; i++) {
        unsigned w = (unsigned)(i & 7u) + 1u;
        uint64_t s0 = qn_ld64(s + 16u * i), s1 = qn_ld64(s + 16u * i + 8u);
        uint64_t d0 = qn_sub8(s0, (s0 << 8) | (uint64_t)prev), d1 = qn_sub8(s1, (s1 << 8) | (s0 >> 56));
        uint64_t bias = (uint64_t)(1u << (w - 1u));
        qn_st64(dst + 16u * i, qn_pack8(qn_add8(d0, bias * QN_ONE), w));
        qn_st64(dst + 16u * i + w, qn_pack8(qn_add8(d1, bias * QN_ONE), w));
    }
}

void qn_bench_dec_fixed_scalar(uint8_t *s, const uint8_t *src, unsigned prev, size_t nblocks) {
    size_t i;
    for (i = 0; i < nblocks; i++) {
        unsigned w = (unsigned)(i & 7u) + 1u;
        uint64_t bias = (uint64_t)(1u << (w - 1u));
        uint64_t d0 = qn_sub8(qn_unpack8(qn_ld64(src + 16u * i), w), bias * QN_ONE);
        uint64_t d1 = qn_sub8(qn_unpack8(qn_ld64(src + 16u * i + w), w), bias * QN_ONE);
        uint64_t a = qn_add8(qn_prefix8(d0), (uint64_t)prev * QN_ONE);
        qn_st64(s + 16u * i, a);
        qn_st64(s + 16u * i + 8u, qn_add8(qn_prefix8(d1), (a >> 56) * QN_ONE));
    }
}

void qn_bench_enc_up_scalar(uint8_t *dst, const uint8_t *s, const uint8_t *u, size_t nblocks) {
    size_t i;
    for (i = 0; i < nblocks; i++) {
        unsigned w = (unsigned)(i & 7u) + 1u;
        uint64_t bias = (uint64_t)(1u << (w - 1u));
        uint64_t d0 = qn_sub8(qn_ld64(s + 16u * i), qn_ld64(u + 16u * i));
        uint64_t d1 = qn_sub8(qn_ld64(s + 16u * i + 8u), qn_ld64(u + 16u * i + 8u));
        qn_st64(dst + 16u * i, qn_pack8(qn_add8(d0, bias * QN_ONE), w));
        qn_st64(dst + 16u * i + w, qn_pack8(qn_add8(d1, bias * QN_ONE), w));
    }
}

void qn_bench_dec_up_scalar(uint8_t *s, const uint8_t *src, const uint8_t *u, size_t nblocks) {
    size_t i;
    for (i = 0; i < nblocks; i++) {
        unsigned w = (unsigned)(i & 7u) + 1u;
        uint64_t bias = (uint64_t)(1u << (w - 1u));
        uint64_t d0 = qn_sub8(qn_unpack8(qn_ld64(src + 16u * i), w), bias * QN_ONE);
        uint64_t d1 = qn_sub8(qn_unpack8(qn_ld64(src + 16u * i + w), w), bias * QN_ONE);
        qn_st64(s + 16u * i, qn_add8(d0, qn_ld64(u + 16u * i)));
        qn_st64(s + 16u * i + 8u, qn_add8(d1, qn_ld64(u + 16u * i + 8u)));
    }
}

void qn_bench_rgb_fwd_scalar(uint8_t *dst, const uint8_t *px, size_t nblocks) {
    size_t i;
    for (i = 0; i < nblocks; i++) qn_rgb_forward_scalar(dst + 48u * i, dst + 48u * i + 16u, dst + 48u * i + 32u, px + 48u * i);
}

void qn_bench_rgb_inv_scalar(uint8_t *px, const uint8_t *planes, size_t nblocks) {
    size_t i;
    for (i = 0; i < nblocks; i++) qn_rgb_inverse_scalar(px + 48u * i, planes + 48u * i, planes + 48u * i + 16u, planes + 48u * i + 32u);
}

void qn_bench_rgba_fwd_scalar(uint8_t *dst, const uint8_t *px, size_t nblocks) {
    size_t i;
    for (i = 0; i < nblocks; i++) qn_rgba_forward_scalar(dst + 64u * i, dst + 64u * i + 16u, dst + 64u * i + 32u, dst + 64u * i + 48u, px + 64u * i);
}

void qn_bench_rgba_inv_scalar(uint8_t *px, const uint8_t *planes, size_t nblocks) {
    size_t i;
    for (i = 0; i < nblocks; i++) qn_rgba_inverse_scalar(px + 64u * i, planes + 64u * i, planes + 64u * i + 16u, planes + 64u * i + 32u, planes + 64u * i + 48u);
}
