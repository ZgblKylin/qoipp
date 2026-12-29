/* qn_kernel_neon.c - AArch64 NEON 16-sample kernels (vld3q/vld4q, vextq, ushl). */
#include "qn_kernel.h"
#include <arm_neon.h>
#include <string.h>

static uint64x2_t qn_shl(uint64x2_t v, unsigned k) { return vshlq_u64(v, vdupq_n_s64((int64_t)k)); }
static uint64x2_t qn_shr(uint64x2_t v, unsigned k) { return vshlq_u64(v, vdupq_n_s64(-(int64_t)k)); }

/* pack two independent 8-sample 64-bit lanes: LSB-first w-bit fields, low w bytes valid */
static uint64x2_t qn_neon_pack(uint8x16_t x, unsigned w) {
    uint64x2_t q;
    x = vandq_u8(x, vdupq_n_u8((uint8_t)((1u << w) - 1u)));
    q = vreinterpretq_u64_u8(x);
    q = vorrq_u64(vandq_u64(q, vdupq_n_u64(0x00ff00ff00ff00ffull)),
                  qn_shr(vandq_u64(q, vdupq_n_u64(0xff00ff00ff00ff00ull)), 8u - w));
    q = vorrq_u64(vandq_u64(q, vdupq_n_u64(0x0000ffff0000ffffull)),
                  qn_shr(vandq_u64(q, vdupq_n_u64(0xffff0000ffff0000ull)), 16u - 2u * w));
    return vorrq_u64(vandq_u64(q, vdupq_n_u64(0x00000000ffffffffull)),
                     qn_shr(vandq_u64(q, vdupq_n_u64(0xffffffff00000000ull)), 32u - 4u * w));
}

/* expand two independent 8-sample 64-bit lanes from LSB-first packed words */
static uint64x2_t qn_neon_unpack(uint64x2_t c, unsigned w) {
    uint64x2_t m4 = vdupq_n_u64((1ull << (4u * w)) - 1ull);
    uint64x2_t m2 = vdupq_n_u64(((1ull << (2u * w)) - 1ull) * 0x0000000100000001ull);
    uint64x2_t mw = vdupq_n_u64(((1ull << w) - 1ull) * 0x0001000100010001ull);
    uint64x2_t y = vorrq_u64(vandq_u64(c, m4), qn_shl(vandq_u64(qn_shr(c, 4u * w), m4), 32u));
    uint64x2_t z = vorrq_u64(vandq_u64(y, m2), qn_shl(vandq_u64(y, qn_shl(m2, 2u * w)), 16u - 2u * w));
    return vorrq_u64(vandq_u64(z, mw), qn_shl(vandq_u64(z, qn_shl(mw, w)), 8u - w));
}

void qn_fixed_pack_neon(uint8_t *dst, const uint8_t *d, unsigned n, unsigned w) {
    if (n == 16u) {
        uint8x16_t x = vld1q_u8(d);
        uint8x16_t o;
        x = vaddq_u8(x, vdupq_n_u8((uint8_t)(1u << (w - 1u))));
        o = vreinterpretq_u8_u64(qn_neon_pack(x, w));
        vst1_u8(dst, vget_low_u8(o));
        vst1_u8(dst + w, vget_high_u8(o));
        return;
    }
    { uint8_t in[16] = {0}, t[24]; unsigned nb = (n * w + 7u) / 8u, rem = (n * w) & 7u;
      uint8x16_t x, o;
      memcpy(in, d, n);
      x = vaddq_u8(vld1q_u8(in), vdupq_n_u8((uint8_t)(1u << (w - 1u))));
      o = vreinterpretq_u8_u64(qn_neon_pack(x, w));
      vst1_u8(t, vget_low_u8(o));
      vst1_u8(t + w, vget_high_u8(o));
      if (rem != 0u) t[nb - 1u] &= (uint8_t)((1u << rem) - 1u);
      memcpy(dst, t, nb); }
}

void qn_fixed_unpack_neon(uint8_t *d, const uint8_t *src, unsigned n, unsigned w) {
    uint64x2_t c;
    uint8x16_t o;
    if (n == 16u) c = vreinterpretq_u64_u8(vcombine_u8(vld1_u8(src), vld1_u8(src + w)));
    else { uint8_t t[16] = {0}; unsigned nb = (n * w + 7u) / 8u; memcpy(t, src, nb); c = vreinterpretq_u64_u8(vcombine_u8(vld1_u8(t), vld1_u8(t + w))); }
    o = vsubq_u8(vreinterpretq_u8_u64(qn_neon_unpack(c, w)), vdupq_n_u8((uint8_t)(1u << (w - 1u))));
    if (n < 16u) { uint8_t m[16]; unsigned i; for (i = 0; i < 16u; i++) m[i] = (uint8_t)(i < n ? 0xFFu : 0u); o = vandq_u8(o, vld1q_u8(m)); }
    vst1q_u8(d, o);
}

int qn_half_emit_neon(uint8_t *dst, const uint8_t *d, unsigned n, unsigned w0, unsigned w1) {
    uint8_t t[24] = {0}, s8[8] = {0};
    unsigned k, nb1, i;
    if (n < 9u || n > 16u || w0 > 8u || w1 > 8u) return 0;
    k = n - 8u; nb1 = (k * w1 + 7u) / 8u;
    t[0] = (uint8_t)(w0 | (w1 << 4));
    if (w0 != 0u) {
        uint8x16_t x = vaddq_u8(vcombine_u8(vld1_u8(d), vdup_n_u8(0)), vdupq_n_u8((uint8_t)(1u << (w0 - 1u))));
        vst1_u8(t + 1, vget_low_u8(vreinterpretq_u8_u64(qn_neon_pack(x, w0))));
    }
    if (w1 != 0u) {
        for (i = 0; i < k; i++) s8[i] = (uint8_t)((d[8u + i] + (1u << (w1 - 1u))) & 0xFFu);
        { uint8x16_t x = vcombine_u8(vld1_u8(s8), vdup_n_u8(0));
          vst1_u8(t + 1 + w0, vget_low_u8(vreinterpretq_u8_u64(qn_neon_pack(x, w1)))); }
    }
    memcpy(dst, t, 1u + w0 + nb1);
    return (int)(1u + w0 + nb1);
}

int qn_half_get_neon(uint8_t *d, const uint8_t *src, size_t avail, unsigned n) {
    uint8_t out[16] = {0};
    unsigned w0, w1, k, nb1, i;
    if (n < 9u || n > 16u || avail < 1u) return -1;
    w0 = src[0] & 15u; w1 = src[0] >> 4;
    if (w0 > 8u || w1 > 8u) return -1;
    k = n - 8u; nb1 = (k * w1 + 7u) / 8u;
    if (avail < (size_t)(1u + w0 + nb1)) return -1;
    if (w0 != 0u) {
        uint8_t t8[8] = {0}; uint64x2_t c; uint8x16_t o;
        memcpy(t8, src + 1, w0);
        c = vreinterpretq_u64_u8(vcombine_u8(vld1_u8(t8), vdup_n_u8(0)));
        o = vsubq_u8(vreinterpretq_u8_u64(qn_neon_unpack(c, w0)), vdupq_n_u8((uint8_t)(1u << (w0 - 1u))));
        vst1_u8(out, vget_low_u8(o));
    }
    if (w1 != 0u) {
        uint8_t t8[8] = {0}, q[16]; uint64x2_t c; uint8x16_t o;
        memcpy(t8, src + 1 + w0, nb1);
        c = vreinterpretq_u64_u8(vcombine_u8(vld1_u8(t8), vdup_n_u8(0)));
        o = vsubq_u8(vreinterpretq_u8_u64(qn_neon_unpack(c, w1)), vdupq_n_u8((uint8_t)(1u << (w1 - 1u))));
        vst1q_u8(q, o);
        for (i = 0; i < k; i++) out[8u + i] = q[i];
    }
    memcpy(d, out, 16);
    return (int)(1u + w0 + nb1);
}

void qn_left_residual_neon(uint8_t d[16], const uint8_t s[16], unsigned prev) {
    uint8x16_t v = vld1q_u8(s);
    uint8x16_t pred = vextq_u8(vdupq_n_u8((uint8_t)prev), v, 15);
    vst1q_u8(d, vsubq_u8(v, pred));
}

void qn_left_recon_neon(uint8_t s[16], const uint8_t d[16], unsigned prev) {
    const uint8x16_t z = vdupq_n_u8(0);
    uint8x16_t v = vld1q_u8(d);
    v = vaddq_u8(v, vextq_u8(z, v, 15));
    v = vaddq_u8(v, vextq_u8(z, v, 14));
    v = vaddq_u8(v, vextq_u8(z, v, 12));
    v = vaddq_u8(v, vextq_u8(z, v, 8));
    vst1q_u8(s, vaddq_u8(v, vdupq_n_u8((uint8_t)prev)));
}

void qn_up_residual_neon(uint8_t d[16], const uint8_t s[16], const uint8_t u[16]) {
    vst1q_u8(d, vsubq_u8(vld1q_u8(s), vld1q_u8(u)));
}

void qn_up_recon_neon(uint8_t s[16], const uint8_t d[16], const uint8_t u[16]) {
    vst1q_u8(s, vaddq_u8(vld1q_u8(d), vld1q_u8(u)));
}

void qn_rgb_forward_neon(uint8_t r[16], uint8_t g[16], uint8_t b[16], const uint8_t px[48]) {
    uint8x16x3_t p = vld3q_u8(px);
    uint8x16_t gv = p.val[1];
    vst1q_u8(r, vsubq_u8(p.val[0], gv));
    vst1q_u8(g, gv);
    vst1q_u8(b, vsubq_u8(p.val[2], gv));
}

void qn_rgb_inverse_neon(uint8_t px[48], const uint8_t r[16], const uint8_t g[16], const uint8_t b[16]) {
    uint8x16x3_t p;
    p.val[1] = vld1q_u8(g);
    p.val[0] = vaddq_u8(vld1q_u8(r), p.val[1]);
    p.val[2] = vaddq_u8(vld1q_u8(b), p.val[1]);
    vst3q_u8(px, p);
}

void qn_rgba_forward_neon(uint8_t r[16], uint8_t g[16], uint8_t b[16], uint8_t a[16], const uint8_t px[64]) {
    uint8x16x4_t p = vld4q_u8(px);
    uint8x16_t gv = p.val[1];
    vst1q_u8(r, vsubq_u8(p.val[0], gv));
    vst1q_u8(g, gv);
    vst1q_u8(b, vsubq_u8(p.val[2], gv));
    vst1q_u8(a, p.val[3]);
}

void qn_rgba_inverse_neon(uint8_t px[64], const uint8_t r[16], const uint8_t g[16], const uint8_t b[16], const uint8_t a[16]) {
    uint8x16x4_t p;
    p.val[1] = vld1q_u8(g);
    p.val[0] = vaddq_u8(vld1q_u8(r), p.val[1]);
    p.val[2] = vaddq_u8(vld1q_u8(b), p.val[1]);
    p.val[3] = vld1q_u8(a);
    vst4q_u8(px, p);
}
