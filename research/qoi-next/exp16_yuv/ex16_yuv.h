/* EX16 YUV prototype: I420 / YUVA420P macro-group codec (EX16 experiment; not QNC3 yet).
 * 32x2 macro group = 4 Y + 1 U + 1 V 16-sample blocks (+4 full-resolution A blocks for YUVA).
 * 4-byte header: 2-bit kind + 6 x 5-bit (1-bit pred + 4-bit tag) fields; YUVA A changes add an
 * A subheader (1/2/3 bytes). Every block payload is byte aligned (16 samples width w -> 2*w B).
 * Cross-row LEFT/UP zero-runs share the 2-bit kind space and coalesce short tails.
 * Pure C99 scalar 64-bit SWAR; little-endian byte loads via memcpy.
 */
#ifndef EX16_YUV_H
#define EX16_YUV_H
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#define EX16_FMT_I420 0
#define EX16_FMT_YUVA420P 1
#define EX16_OK 0
#define EX16_ERR_ARG 1
#define EX16_ERR_ALLOC 2
#define EX16_ERR_HEADER 3
#define EX16_ERR_STREAM 4
#define EX16_ERR_CAP 5

#ifndef EX16_NO_SPARSE
#define EX16_NO_SPARSE 0
#endif
#ifndef EX16_NO_ESC
#define EX16_NO_ESC 0
#endif
#ifndef EX16_NO_ESC3
#define EX16_NO_ESC3 0
#endif
#ifndef EX16_NO_ESC4
#define EX16_NO_ESC4 0
#endif
#ifndef EX16_NO_SP2
#define EX16_NO_SP2 0
#endif
#ifndef EX16_BEST_PRED
#define EX16_BEST_PRED 1
#endif

#ifdef EX16_COUNTERS
static uint64_t ex16_stat[128];
static unsigned x16_role;
#define X16_C(i) (ex16_stat[(i)]++)
#define X16_CADD(i, v) (ex16_stat[(i)] += (uint64_t)(v))
#else
#define X16_C(i) ((void)0)
#define X16_CADD(i, v) ((void)0)
#endif

#define X16_LO 0x7f7f7f7f7f7f7f7full
#define X16_HI 0x8080808080808080ull
#define X16_ONE 0x0101010101010101ull

static inline uint64_t x16_ld64(const uint8_t *p) { uint64_t v; memcpy(&v, p, 8); return v; }
static inline void x16_st64(uint8_t *p, uint64_t v) { memcpy(p, &v, 8); }
static inline uint32_t x16_ld32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
static inline void x16_st32(uint8_t *p, uint32_t v) { memcpy(p, &v, 4); }

static inline uint64_t x16_add8(uint64_t a, uint64_t b) {
    return ((a & X16_LO) + (b & X16_LO)) ^ ((a ^ b) & X16_HI);
}
static inline uint64_t x16_sub8(uint64_t a, uint64_t b) {
    return ((a | X16_HI) - (b & X16_LO)) ^ ((a ^ ~b) & X16_HI);
}
static inline uint64_t x16_prefix8(uint64_t r) {
    r = x16_add8(r, r << 8);
    r = x16_add8(r, r << 16);
    r = x16_add8(r, r << 32);
    return r;
}
static inline uint64_t x16_signfold(uint64_t d) {
    return d ^ (((d & X16_HI) >> 7) * 0xFFull);
}
static inline uint64_t x16_bias(unsigned w) {
    return (uint64_t)(1u << (w - 1u)) * X16_ONE;
}
static const uint8_t x16_wtab[128] = {
    1, 2, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 5, 5, 5, 5,
    6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6,
    7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7,
    7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7,
    8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8,
    8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8,
    8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8,
    8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8
};
static inline unsigned x16_width_or(uint64_t o) {
    o |= o >> 32;
    o |= o >> 16;
    o |= o >> 8;
    return x16_wtab[o & 0x7Fu];
}
static const uint64_t x16_negvec[6] = {
    0ull,
    0xF8F9FAFBFCFDFEFFull, 0xF0F2F4F6F8FAFCFEull, 0xE0E4E8ECF0F4F8FCull,
    0xC0C8D0D8E0E8F0F8ull, 0x8090A0B0C0D0E0F0ull
};
static const uint8_t x16_ctz_tab[32] = {
    0, 1, 28, 2, 29, 14, 24, 3, 30, 22, 20, 15, 25, 17, 4, 8,
    31, 27, 13, 23, 21, 19, 16, 7, 26, 12, 18, 6, 11, 5, 10, 9
};
static inline unsigned x16_ctz16(unsigned m) {
    return x16_ctz_tab[((m & (0u - m)) * 0x077CB531u) >> 27];
}
static inline uint64_t x16_nzmask(uint64_t d) {
    return (d | ((d & X16_LO) + 0x7F7F7F7F7F7F7F7Full)) & X16_HI;
}
static inline unsigned x16_count_msb2(uint64_t g0, uint64_t g1) {
    return (unsigned)((((g0 >> 7) + (g1 >> 7)) * X16_ONE) >> 56);
}
static inline unsigned x16_count_nz(uint64_t d0, uint64_t d1) {
    return x16_count_msb2(x16_nzmask(d0), x16_nzmask(d1));
}
static inline uint64_t x16_ge(uint64_t u, unsigned t) {
    uint64_t c = (uint64_t)(0x80u - t) * X16_ONE;
    return (u & X16_HI) | (((u & X16_LO) + c) & X16_HI);
}
static inline unsigned x16_bm8(uint64_t g) {
    return (unsigned)(((g >> 7) * 0x0102040810204080ull) >> 56);
}
static inline unsigned x16_byte_at(uint64_t d0, uint64_t d1, unsigned pos) {
    return (pos < 8u) ? (unsigned)((d0 >> (8u * pos)) & 0xFFu)
                      : (unsigned)((d1 >> (8u * (pos - 8u))) & 0xFFu);
}
static inline void x16_put_byte(uint64_t *lo, uint64_t *hi, unsigned pos, uint64_t v) {
    v &= 0xFFu;
    if (pos < 8u) *lo = (*lo & ~(0xFFull << (8u * pos))) | (v << (8u * pos));
    else *hi = (*hi & ~(0xFFull << (8u * (pos - 8u)))) | (v << (8u * (pos - 8u)));
}
static inline uint64_t x16_pack8(uint64_t x, unsigned w) {
    uint64_t fm = (1ull << w) - 1ull;
    x &= fm * X16_ONE;
    x = (x & 0x00FF00FF00FF00FFull) | ((x & 0xFF00FF00FF00FF00ull) >> (8u - w));
    x = (x & 0x0000FFFF0000FFFFull) | ((x & 0xFFFF0000FFFF0000ull) >> (16u - 2u * w));
    x = (x & 0x00000000FFFFFFFFull) | ((x & 0xFFFFFFFF00000000ull) >> (32u - 4u * w));
    return x;
}
static inline uint64_t x16_unpack8(uint64_t p, unsigned w) {
    uint64_t m4 = (1ull << (4u * w)) - 1ull;
    uint64_t m2 = ((1ull << (2u * w)) - 1ull) * 0x0000000100000001ull;
    uint64_t mw = ((1ull << w) - 1ull) * 0x0001000100010001ull;
    uint64_t y = (p & m4) | (((p >> (4u * w)) & m4) << 32);
    uint64_t z = (y & m2) | ((y & (m2 << (2u * w))) << (16u - 2u * w));
    return (z & mw) | ((z & (mw << w)) << (8u - w));
}
static inline unsigned x16_count_ge2(uint64_t d0, uint64_t d1, unsigned bias, unsigned thr) {
    uint64_t u0 = x16_add8(d0, (uint64_t)bias * X16_ONE);
    uint64_t u1 = x16_add8(d1, (uint64_t)bias * X16_ONE);
    return x16_count_msb2(x16_ge(u0, thr), x16_ge(u1, thr));
}

static int x16_alleq(const uint8_t *p, uint32_t n, unsigned v) {
    uint64_t vv = (uint64_t)v * X16_ONE;
    while (n >= 8u) { if (x16_ld64(p) != vv) return 0; p += 8; n -= 8u; }
    if (n >= 4u) { uint32_t x; memcpy(&x, p, 4); if (x != (uint32_t)vv) return 0; p += 4; n -= 4u; }
    if (n >= 2u) { uint16_t x; memcpy(&x, p, 2); if (x != (uint16_t)vv) return 0; p += 2; n -= 2u; }
    if (n && p[0] != (uint8_t)v) return 0;
    return 1;
}
static int x16_eqn(const uint8_t *a, const uint8_t *b, uint32_t n) {
    while (n >= 8u) { if (x16_ld64(a) != x16_ld64(b)) return 0; a += 8; b += 8; n -= 8u; }
    if (n >= 4u) { uint32_t x, y; memcpy(&x, a, 4); memcpy(&y, b, 4); if (x != y) return 0; a += 4; b += 4; n -= 4u; }
    if (n >= 2u) { uint16_t x, y; memcpy(&x, a, 2); memcpy(&y, b, 2); if (x != y) return 0; a += 2; b += 2; n -= 2u; }
    return !n || a[0] == b[0];
}

static void x16_flush_run(uint8_t **pp, uint32_t *pend, int *pkind) {
    uint32_t p = *pend;
    unsigned k = (unsigned)*pkind;
    while (p) {
        uint32_t c = p > 286u ? 286u : p;
        unsigned dir = (unsigned)(k == 2);
        if (c <= 30u) *(*pp)++ = (uint8_t)(1u | (dir << 2) | (c << 3));
        else { *(*pp)++ = (uint8_t)(1u | (dir << 2) | (31u << 3)); *(*pp)++ = (uint8_t)(c - 31u); }
        X16_C(k == 1u ? 37u : 38u);
        X16_CADD(k == 1u ? 39u : 40u, c);
        p -= c;
    }
    *pend = 0;
    *pkind = 0;
}

/* ---------------- encode ---------------- */
static inline unsigned x16_score16(uint64_t d0, uint64_t d1, unsigned w) {
    unsigned c = x16_count_nz(d0, d1), best = 2u * w;
    (void)c;
    if (w <= 4u) {
#if !EX16_NO_SPARSE
        if (c == 1u) return 1u;
        if (w == 2u) { if (c == 2u && 3u < best) best = 3u; }
        else if (w == 3u) { if (c <= 6u) { unsigned cs = 2u + ((c + 1u) >> 1); if (cs < best) best = cs; } }
        else { if (c <= 10u) { unsigned cs = 2u + ((c + 1u) >> 1); if (cs < best) best = cs; } }
#endif
#if !EX16_NO_ESC
        if (w >= 3u && (c > 6u || EX16_NO_SPARSE)) {
            unsigned c2 = x16_count_ge2(d0, d1, 2u, 3u);
            if (4u + c2 < best) best = 4u + c2;
            if (w == 4u) {
#if !EX16_NO_ESC3
                unsigned c3 = x16_count_ge2(d0, d1, 4u, 7u);
                if (6u + c3 < best) best = 6u + c3;
#endif
            }
        }
#endif
    } else {
#if !EX16_NO_SPARSE
        if (c == 2u && !EX16_NO_SP2) best = 3u;
        else if (2u + c < best) best = 2u + c;
#endif
#if !EX16_NO_ESC
        if (c >= 4u) {
            unsigned c2 = x16_count_ge2(d0, d1, 2u, 3u);
            if (4u + c2 < best) best = 4u + c2;
#if !EX16_NO_ESC4
            unsigned c4 = x16_count_ge2(d0, d1, 8u, 15u);
            if (8u + c4 < best) best = 8u + c4;
#endif
#if !EX16_NO_ESC3
            unsigned c3 = x16_count_ge2(d0, d1, 4u, 7u);
            if (6u + c3 < best) best = 6u + c3;
#endif
        }
#endif
    }
    return best;
}
static inline void x16_emit16(uint8_t **pp, uint32_t *field, unsigned pred,
                              uint64_t d0, uint64_t d1, unsigned w) {
    uint8_t *p = *pp;
    unsigned tag = w, mode = 0, best = 2u * w;
    unsigned c = x16_count_nz(d0, d1);
    (void)c;
    if (w <= 4u) {
#if !EX16_NO_SPARSE
        if (c == 1u) { mode = 1; best = 1u; }
        else if (w == 2u) { if (c == 2u) { mode = 3; best = 3u; } }
        else if (c <= 6u) { mode = 3; best = 2u + ((c + 1u) >> 1); }
        else if (w == 4u && c <= 10u) { mode = 3; best = 2u + ((c + 1u) >> 1); }
#endif
#if !EX16_NO_ESC
        if (w >= 3u && (c > 6u || EX16_NO_SPARSE)) {
            unsigned c2 = x16_count_ge2(d0, d1, 2u, 3u);
            if (4u + c2 < best) { mode = 8; best = 4u + c2; }
            if (w == 4u) {
#if !EX16_NO_ESC3
                unsigned c3 = x16_count_ge2(d0, d1, 4u, 7u);
                if (6u + c3 < best) { mode = 7; best = 6u + c3; }
#endif
            }
        }
#endif
    } else {
#if !EX16_NO_SPARSE
        if (c == 2u && !EX16_NO_SP2) { mode = 5; best = 3u; }
        else if (2u + c < best) { mode = 4; best = 2u + c; }
#endif
#if !EX16_NO_ESC
        if (c >= 4u) {
            unsigned c2 = x16_count_ge2(d0, d1, 2u, 3u);
            if (4u + c2 < best) { mode = 8; best = 4u + c2; }
#if !EX16_NO_ESC4
            unsigned c4 = x16_count_ge2(d0, d1, 8u, 15u);
            if (8u + c4 < best) { mode = 6; best = 8u + c4; }
#endif
#if !EX16_NO_ESC3
            unsigned c3 = x16_count_ge2(d0, d1, 4u, 7u);
            if (6u + c3 < best) { mode = 7; best = 6u + c3; }
#endif
        }
#endif
    }
    (void)best;
    if (mode == 0u) {
        uint64_t bv = x16_bias(w);
        uint64_t u0 = x16_add8(d0, bv), u1 = x16_add8(d1, bv);
        uint64_t v0, v1;
        if (w == 8u) { v0 = u0; v1 = u1; }
        else if (w <= 4u) { v0 = x16_pack8(u0, w) | (x16_pack8(u1, w) << (8u * w)); v1 = 0; }
        else {
            uint64_t q0 = x16_pack8(u0, w), q1 = x16_pack8(u1, w);
            v0 = q0 | (q1 << (8u * w));
            v1 = q1 >> (64u - 8u * w);
        }
        x16_st64(p, v0); x16_st64(p + 8, v1);
        p += 2u * w;
        tag = w;
    } else if (mode == 1u) {
        uint64_t g0 = x16_nzmask(d0), g1 = x16_nzmask(d1);
        unsigned bm = x16_bm8(g0) | (x16_bm8(g1) << 8);
        unsigned pos = x16_ctz16(bm);
        unsigned dv = x16_byte_at(d0, d1, pos);
        *p++ = (uint8_t)((pos & 15u) | ((dv & 15u) << 4));
        tag = 10u;
    } else if (mode == 3u) {
        uint64_t g0 = x16_nzmask(d0), g1 = x16_nzmask(d1);
        unsigned bm = x16_bm8(g0) | (x16_bm8(g1) << 8);
        unsigned k = 0, m = bm, cur = 0;
        uint8_t *q;
        p[0] = (uint8_t)bm; p[1] = (uint8_t)(bm >> 8);
        q = p + 2;
        while (m) {
            unsigned pos = x16_ctz16(m); m &= m - 1u;
            unsigned dv = x16_byte_at(d0, d1, pos) & 15u;
            if ((k & 1u) == 0u) cur = dv; else { *q++ = (uint8_t)(cur | (dv << 4)); }
            k++;
        }
        if (k & 1u) *q++ = (uint8_t)cur;
        p = q;
        tag = 11u;
    } else if (mode == 4u) {
        uint64_t g0 = x16_nzmask(d0), g1 = x16_nzmask(d1);
        unsigned bm = x16_bm8(g0) | (x16_bm8(g1) << 8), m = bm;
        p[0] = (uint8_t)bm; p[1] = (uint8_t)(bm >> 8); p += 2;
        while (m) {
            unsigned pos = x16_ctz16(m); m &= m - 1u;
            *p++ = (uint8_t)x16_byte_at(d0, d1, pos);
        }
        tag = 12u;
    } else if (mode == 5u) {
        uint64_t g0 = x16_nzmask(d0), g1 = x16_nzmask(d1);
        unsigned bm = x16_bm8(g0) | (x16_bm8(g1) << 8);
        unsigned p0 = x16_ctz16(bm), p1;
        bm &= bm - 1u;
        p1 = x16_ctz16(bm);
        p[0] = (uint8_t)((p0 & 15u) | ((p1 & 15u) << 4));
        p[1] = (uint8_t)x16_byte_at(d0, d1, p0);
        p[2] = (uint8_t)x16_byte_at(d0, d1, p1);
        p += 3;
        tag = 13u;
    } else if (mode == 8u) {
        uint64_t u0 = x16_add8(d0, 2u * X16_ONE), u1 = x16_add8(d1, 2u * X16_ONE);
        uint64_t g0 = x16_ge(u0, 3u), g1 = x16_ge(u1, 3u);
        uint64_t mk0 = (g0 >> 7) * 0xFFull, mk1 = (g1 >> 7) * 0xFFull;
        unsigned bm, m;
        u0 = (u0 & ~mk0) | (3u * X16_ONE & mk0);
        u1 = (u1 & ~mk1) | (3u * X16_ONE & mk1);
        x16_st64(p, x16_pack8(u0, 2u) | (x16_pack8(u1, 2u) << 16));
        p += 4;
        bm = x16_bm8(g0) | (x16_bm8(g1) << 8); m = bm;
        while (m) { unsigned pos = x16_ctz16(m); m &= m - 1u; *p++ = (uint8_t)x16_byte_at(d0, d1, pos); }
        tag = 9u;
    } else if (mode == 6u) {
        uint64_t u0 = x16_add8(d0, 8u * X16_ONE), u1 = x16_add8(d1, 8u * X16_ONE);
        uint64_t g0 = x16_ge(u0, 15u), g1 = x16_ge(u1, 15u);
        uint64_t mk0 = (g0 >> 7) * 0xFFull, mk1 = (g1 >> 7) * 0xFFull;
        unsigned bm, m;
        u0 = (u0 & ~mk0) | (15u * X16_ONE & mk0);
        u1 = (u1 & ~mk1) | (15u * X16_ONE & mk1);
        x16_st64(p, x16_pack8(u0, 4u) | (x16_pack8(u1, 4u) << 32));
        p += 8;
        bm = x16_bm8(g0) | (x16_bm8(g1) << 8); m = bm;
        while (m) { unsigned pos = x16_ctz16(m); m &= m - 1u; *p++ = (uint8_t)x16_byte_at(d0, d1, pos); }
        tag = 14u;
    } else {
        uint64_t u0 = x16_add8(d0, 4u * X16_ONE), u1 = x16_add8(d1, 4u * X16_ONE);
        uint64_t g0 = x16_ge(u0, 7u), g1 = x16_ge(u1, 7u);
        uint64_t mk0 = (g0 >> 7) * 0xFFull, mk1 = (g1 >> 7) * 0xFFull;
        unsigned bm, m;
        u0 = (u0 & ~mk0) | (7u * X16_ONE & mk0);
        u1 = (u1 & ~mk1) | (7u * X16_ONE & mk1);
        x16_st64(p, x16_pack8(u0, 3u) | (x16_pack8(u1, 3u) << 24));
        p += 6;
        bm = x16_bm8(g0) | (x16_bm8(g1) << 8); m = bm;
        while (m) { unsigned pos = x16_ctz16(m); m &= m - 1u; *p++ = (uint8_t)x16_byte_at(d0, d1, pos); }
        tag = 15u;
    }
    *field = (uint32_t)pred | ((uint32_t)tag << 1);
    *pp = p;
}

static inline void x16_enc16(uint8_t **pp, uint32_t *field, const uint8_t *cur, unsigned prev, const uint8_t *up) {
    uint64_t a = x16_ld64(cur), b = x16_ld64(cur + 8);
    uint64_t pv = (uint64_t)prev * X16_ONE;
    uint64_t ua = 0, ub = 0, d0, d1, m0, m1;
    unsigned w, pred = 0;
    if (((a ^ pv) | (b ^ pv)) == 0) { *field = 0; return; }
    if (up) {
        ua = x16_ld64(up); ub = x16_ld64(up + 8);
        if (((a ^ ua) | (b ^ ub)) == 0) { *field = 1u; return; }
    }
    d0 = x16_sub8(a, (a << 8) | (uint64_t)prev);
    d1 = x16_sub8(b, (b << 8) | (a >> 56));
    m0 = x16_signfold(d0); m1 = x16_signfold(d1);
    w = x16_width_or(m0 | m1);
    if (up) {
        uint64_t e0 = x16_sub8(a, ua), e1 = x16_sub8(b, ub);
        uint64_t n0 = x16_signfold(e0), n1 = x16_signfold(e1);
        unsigned wu = x16_width_or(n0 | n1);
#if EX16_BEST_PRED
        if (x16_score16(e0, e1, wu) < x16_score16(d0, d1, w)) { w = wu; pred = 1; d0 = e0; d1 = e1; m0 = n0; m1 = n1; }
#else
        if (wu < w) { w = wu; pred = 1; d0 = e0; d1 = e1; m0 = n0; m1 = n1; }
#endif
    }
    x16_emit16(pp, field, pred, d0, d1, w);
}

static unsigned x16_tail_width(const uint8_t *d, unsigned n) {
    unsigned o = 0, i;
    for (i = 0; i < n; i++) { unsigned v = d[i]; o |= (v & 0x80u) ? (v ^ 0xFFu) : v; }
    return x16_wtab[o];
}
static void x16_pack_bits(uint8_t *dst, const uint8_t *vals, unsigned n, unsigned w) {
    unsigned bits = n * w, nb = (bits + 7u) / 8u, i;
    memset(dst, 0, nb);
    for (i = 0; i < n; i++) {
        unsigned bit = i * w, bi = bit >> 3, sh = bit & 7u;
        unsigned v = ((unsigned)vals[i] & ((1u << w) - 1u)) << sh;
        dst[bi] |= (uint8_t)(v & 0xFFu);
        if (sh + w > 8u) dst[bi + 1] |= (uint8_t)((v >> 8) & 0xFFu);
    }
}
static unsigned x16_get_bits(const uint8_t *src, unsigned bit, unsigned w) {
    unsigned bi = bit >> 3, sh = bit & 7u, v = src[bi];
    if (sh + w > 8u) v |= (unsigned)src[bi + 1] << 8;
    return (v >> sh) & ((1u << w) - 1u);
}

static unsigned x16_tail_score(const uint8_t *d, unsigned n, unsigned w) {
    unsigned c = 0, c2 = 0, c3 = 0, c4 = 0, i, bm = (n + 7u) / 8u, best = (n * w + 7u) / 8u;
    for (i = 0; i < n; i++) {
        unsigned di = d[i];
        if (di) c++;
        if (((di + 2u) & 255u) >= 3u) c2++;
        if (((di + 4u) & 255u) >= 7u) c3++;
        if (((di + 8u) & 255u) >= 15u) c4++;
    }
    (void)c; (void)c2; (void)c3; (void)c4; (void)bm;
#if !EX16_NO_SPARSE
    if (w <= 4u && c == 1u) return 1u;
    if (c == 2u && 3u < best && !EX16_NO_SP2) best = 3u;
    if (w <= 4u) { unsigned cs = bm + ((c + 1u) >> 1); if (cs < best) best = cs; }
    { unsigned cs = bm + c; if (cs < best) best = cs; }
#endif
#if !EX16_NO_ESC
    { unsigned e2 = (2u * n + 7u) / 8u + c2; if (e2 < best) best = e2; }
#if !EX16_NO_ESC4
    { unsigned e4 = (4u * n + 7u) / 8u + c4; if (e4 < best) best = e4; }
#endif
#if !EX16_NO_ESC3
    { unsigned e3 = (3u * n + 7u) / 8u + c3; if (e3 < best) best = e3; }
#endif
#endif
    return best;
}
static void x16_enc_tail(uint8_t **pp, uint32_t *field, const uint8_t *cur, uint32_t n, unsigned prev, const uint8_t *up) {
    uint8_t d[16], best_d[16], tmp[16];
    unsigned i, w, pred = 0;
    {
        unsigned v = prev;
        int z = 1;
        for (i = 0; i < n; i++) { if (cur[i] != v) { z = 0; break; } v = cur[i]; }
        if (z) { *field = 0; return; }
    }
    if (up) {
        int z = 1;
        for (i = 0; i < n; i++) if (cur[i] != up[i]) { z = 0; break; }
        if (z) { *field = 1u; return; }
    }
    for (i = 0; i < n; i++) d[i] = (uint8_t)(cur[i] - (i ? cur[i - 1u] : prev));
    w = x16_tail_width(d, n);
    memcpy(best_d, d, n);
    if (up) {
        for (i = 0; i < n; i++) d[i] = (uint8_t)(cur[i] - up[i]);
        {
            unsigned wu = x16_tail_width(d, n);
            if (x16_tail_score(d, n, wu) < x16_tail_score(best_d, n, w)) { w = wu; pred = 1; memcpy(best_d, d, n); }
        }
    }
    {
        unsigned c = 0, c2 = 0, c4 = 0, c3 = 0, mode = 0, cost = (n * w + 7u) / 8u, sp2c, e2c, e4c, e3c, sp8c, spsc, sp1c;
        for (i = 0; i < n; i++) {
            unsigned di = best_d[i];
            if (di) c++;
            if (((di + 2u) & 255u) >= 3u) c2++;
            if (((di + 8u) & 255u) >= 15u) c4++;
            if (((di + 4u) & 255u) >= 7u) c3++;
        }
        {
            unsigned bm = (n + 7u) / 8u;
            sp1c = (w <= 4u && c == 1u) ? 1u : 99u;
            spsc = (w <= 4u) ? (bm + ((c + 1u) >> 1)) : 99u;
            sp8c = bm + c;
        }
        sp2c = (c == 2u) ? 3u : 99u;
        e2c = (2u * n + 7u) / 8u + c2;
        e4c = (4u * n + 7u) / 8u + c4;
        e3c = (3u * n + 7u) / 8u + c3;
#if EX16_NO_SP2
        sp2c = 99u;
#endif
#if EX16_NO_ESC4
        e4c = 99u;
#endif
#if EX16_NO_ESC3
        e3c = 99u;
#endif
#if EX16_NO_SPARSE
        sp1c = spsc = sp8c = sp2c = 99u;
#endif
#if EX16_NO_ESC
        e2c = e4c = e3c = 99u;
#endif
        if (sp1c < cost) { mode = 1; cost = sp1c; }
        if (spsc < cost) { mode = 3; cost = spsc; }
        if (sp8c < cost) { mode = 4; cost = sp8c; }
        if (sp2c < cost) { mode = 5; cost = sp2c; }
        if (e2c < cost) { mode = 8; cost = e2c; }
        if (e4c < cost) { mode = 6; cost = e4c; }
        if (e3c < cost) { mode = 7; cost = e3c; }
        (void)cost;
        if (mode == 0u) {
            unsigned nb = (n * w + 7u) / 8u, bv = 1u << (w - 1u);
            for (i = 0; i < n; i++) tmp[i] = (uint8_t)(best_d[i] + bv);
            x16_pack_bits((*pp) + 0, tmp, n, w);
            *pp += nb;
            *field = (uint32_t)pred | ((uint32_t)w << 1);
            return;
        }
        if (mode == 1u) {
            unsigned pos = 0, dv = 0;
            for (i = 0; i < n; i++) if (best_d[i]) { pos = i; dv = best_d[i]; }
            *(*pp)++ = (uint8_t)(pos | ((dv & 15u) << 4));
            *field = (uint32_t)pred | (10u << 1);
            return;
        }
        if (mode == 3u || mode == 4u) {
            unsigned bm = 0, k = 0, cur2 = 0;
            uint8_t *q;
            unsigned bmb = (n + 7u) / 8u;
            for (i = 0; i < n; i++) if (best_d[i]) bm |= 1u << i;
            (*pp)[0] = (uint8_t)bm;
            if (bmb == 2u) (*pp)[1] = (uint8_t)(bm >> 8);
            q = (*pp) + bmb;
            if (mode == 3u) {
                for (i = 0; i < n; i++) if (best_d[i]) {
                    unsigned dv = best_d[i] & 15u;
                    if ((k & 1u) == 0u) cur2 = dv; else { *q++ = (uint8_t)(cur2 | (dv << 4)); }
                    k++;
                }
                if (k & 1u) *q++ = (uint8_t)cur2;
            } else {
                for (i = 0; i < n; i++) if (best_d[i]) *q++ = best_d[i];
            }
            *pp = q;
            *field = (uint32_t)pred | ((mode == 3u ? 11u : 12u) << 1);
            return;
        }
        if (mode == 5u) {
            unsigned p0 = 0, p1 = 0, k = 0, v0 = 0, v1 = 0;
            for (i = 0; i < n; i++) if (best_d[i]) {
                if (k == 0) { p0 = i; v0 = best_d[i]; }
                else { p1 = i; v1 = best_d[i]; }
                k++;
            }
            *(*pp)++ = (uint8_t)((p0 & 15u) | ((p1 & 15u) << 4));
            *(*pp)++ = (uint8_t)v0;
            *(*pp)++ = (uint8_t)v1;
            *field = (uint32_t)pred | (13u << 1);
            return;
        }
        {
            unsigned kbits = mode == 8u ? 2u : (mode == 6u ? 4u : 3u);
            unsigned esc = (1u << kbits) - 1u, bv = 1u << (kbits - 1u);
            unsigned nb = (n * kbits + 7u) / 8u;
            for (i = 0; i < n; i++) {
                unsigned u = (best_d[i] + bv) & 255u;
                tmp[i] = (uint8_t)(u >= esc ? esc : u);
            }
            x16_pack_bits(*pp, tmp, n, kbits);
            *pp += nb;
            for (i = 0; i < n; i++) {
                unsigned u = (best_d[i] + bv) & 255u;
                if (u >= esc) *(*pp)++ = best_d[i];
            }
            *field = (uint32_t)pred | ((mode == 8u ? 9u : (mode == 6u ? 14u : 15u)) << 1);
        }
    }
}

static inline void x16_enc_blk(uint8_t **pp, uint32_t *field, const uint8_t *cur, uint32_t n, unsigned prev, const uint8_t *up) {
#ifdef EX16_COUNTERS
    uint8_t *p0 = *pp;
#endif
    if (n == 16u) x16_enc16(pp, field, cur, prev, up);
    else if (n == 0u) *field = 0;
    else x16_enc_tail(pp, field, cur, n, prev, up);
#ifdef EX16_COUNTERS
    if (n) {
        unsigned tg = *field >> 1;
        ex16_stat[tg]++;
        ex16_stat[16u + tg] += (uint64_t)(*pp - p0);
        if (x16_role < 10u) { ex16_stat[41u + x16_role] += (uint64_t)(*pp - p0); ex16_stat[51u + x16_role]++; }
        if (n == 16u) ex16_stat[64u + tg]++;
        else { ex16_stat[80u + tg]++; ex16_stat[96u + tg] += (uint64_t)(*pp - p0); }
    }
    x16_role++;
#endif
}

typedef struct {
    uint32_t w, h, cw, ch, ngx, ngy;
    int yuva;
    const uint8_t *Y, *U, *V, *A;
} X16EncCtx;

static void x16_enc_alpha(const X16EncCtx *c, uint8_t **pp, const uint8_t *ar0, const uint8_t *ar1,
                          unsigned pa0, unsigned pa1, uint32_t n0, uint32_t n1, uint32_t pw, uint32_t rows, int have_up) {
    uint32_t w = c->w;
    uint8_t *p = *pp;
    if (have_up && x16_eqn(ar0, ar0 - w, pw) && (rows == 1u || x16_eqn(ar1, ar0, pw))) {
        *p++ = 0;
        X16_C(34);
    } else {
        unsigned v = ar0[0];
        if (x16_alleq(ar0, pw, v) && (rows == 1u || x16_alleq(ar1, pw, v))) {
            *p++ = 1; *p++ = (uint8_t)v;
            X16_C(35);
        } else {
            unsigned amask = 0, ak;
            if (!x16_alleq(ar0, n0, pa0)) amask |= 1u;
            if (n1 && !x16_alleq(ar0 + 16, n1, (unsigned)ar0[15])) amask |= 2u;
            if (rows == 2u && !x16_alleq(ar1, n0, pa1)) amask |= 4u;
            if (rows == 2u && n1 && !x16_alleq(ar1 + 16, n1, (unsigned)ar1[15])) amask |= 8u;
            ak = (amask & 1u) + ((amask >> 1) & 1u) + ((amask >> 2) & 1u) + ((amask >> 3) & 1u);
            if (ak >= 1u && ak <= 2u) {
                uint8_t *sp = p;
                uint32_t ah = 3u | (amask << 2), af;
                unsigned j = 0;
                p += 2;
                if (amask & 1u) { x16_enc_blk(&p, &af, ar0, n0, pa0, (have_up && n0) ? ar0 - w : 0); ah |= af << (6u + 5u * j); j++; }
                if (amask & 2u) { x16_enc_blk(&p, &af, ar0 + 16, n1, (unsigned)ar0[15], (have_up && n1) ? ar0 - w + 16 : 0); ah |= af << (6u + 5u * j); j++; }
                if (amask & 4u) { x16_enc_blk(&p, &af, ar1, n0, pa1, have_up ? ar0 : 0); ah |= af << (6u + 5u * j); j++; }
                if (amask & 8u) { x16_enc_blk(&p, &af, ar1 + 16, n1, (unsigned)ar1[15], (have_up && n1) ? ar0 + 16 : 0); ah |= af << (6u + 5u * j); j++; }
                sp[0] = (uint8_t)ah; sp[1] = (uint8_t)(ah >> 8);
                X16_C(36);
            } else {
                uint32_t af[4];
                uint8_t *sp = p;
                p += 3;
                x16_enc_blk(&p, &af[0], ar0, n0, pa0, (have_up && n0) ? ar0 - w : 0);
                x16_enc_blk(&p, &af[1], n1 ? ar0 + 16 : ar0, n1, n1 ? ar0[15] : pa0, (have_up && n1) ? ar0 - w + 16 : 0);
                x16_enc_blk(&p, &af[2], rows == 2u ? ar1 : ar0, rows == 2u ? n0 : 0u, pa1, (have_up && rows == 2u) ? ar0 : 0);
                x16_enc_blk(&p, &af[3], (rows == 2u && n1) ? ar1 + 16 : (rows == 2u ? ar1 : ar0), rows == 2u ? n1 : 0u,
                            (rows == 2u && n1) ? ar1[15] : pa1, (have_up && rows == 2u && n1) ? ar0 + 16 : 0);
                {
                    uint32_t ah = 2u | (af[0] << 2) | (af[1] << 7) | (af[2] << 12) | (af[3] << 17);
                    sp[0] = (uint8_t)ah; sp[1] = (uint8_t)(ah >> 8); sp[2] = (uint8_t)(ah >> 16);
                }
                X16_C(36);
            }
        }
    }
    *pp = p;
}

static void x16_enc_normal(const X16EncCtx *c, uint8_t **pp, uint32_t gy, uint32_t gx) {
    uint32_t w = c->w, cw = c->cw;
    uint32_t x0 = gx * 32u, y0 = gy * 2u;
    uint32_t pw = (w - x0 < 32u) ? w - x0 : 32u;
    uint32_t rows = (y0 + 1u < c->h) ? 2u : 1u;
    uint32_t n0 = pw < 16u ? pw : 16u;
    uint32_t n1 = pw > 16u ? pw - 16u : 0u;
    uint32_t xc = gx * 16u;
    uint32_t nc = (cw - xc < 16u) ? cw - xc : 16u;
    int have_up = gy > 0;
    const uint8_t *yr0 = c->Y + (size_t)y0 * w + x0;
    const uint8_t *yr1 = rows == 2u ? yr0 + w : yr0;
    const uint8_t *ur = c->U + (size_t)gy * cw + xc;
    const uint8_t *vr = c->V + (size_t)gy * cw + xc;
    const uint8_t *ar0 = c->yuva ? c->A + (size_t)y0 * w + x0 : yr0;
    const uint8_t *ar1 = (c->yuva && rows == 2u) ? ar0 + w : ar0;
    unsigned py0 = (gx || y0) ? yr0[-1] : 0u;
    unsigned py1 = (gx && rows == 2u) ? yr1[-1] : 0u;
    unsigned pu = (gx || gy) ? ur[-1] : 0u;
    unsigned pv = (gx || gy) ? vr[-1] : 0u;
    unsigned pa0 = (c->yuva && (gx || y0)) ? ar0[-1] : 0u;
    unsigned pa1 = (c->yuva && gx && rows == 2u) ? ar1[-1] : 0u;
#ifdef EX16_COUNTERS
    x16_role = 0;
#endif
    uint8_t *p = *pp, *hp = p;
    uint32_t hdr = 0, f;
    unsigned kind = 0;
    p += 4;
    x16_enc_blk(&p, &f, yr0, n0, py0, have_up ? yr0 - w : 0);
    hdr |= f << 2;
    x16_enc_blk(&p, &f, n1 ? yr0 + 16 : yr0, n1, n1 ? yr0[15] : py0, (have_up && n1) ? yr0 - w + 16 : 0);
    hdr |= f << 7;
    x16_enc_blk(&p, &f, rows == 2u ? yr1 : yr0, rows == 2u ? n0 : 0u, py1, (have_up && rows == 2u) ? yr0 : 0);
    hdr |= f << 12;
    x16_enc_blk(&p, &f, (rows == 2u && n1) ? yr1 + 16 : (rows == 2u ? yr1 : yr0), rows == 2u ? n1 : 0u,
                (rows == 2u && n1) ? yr1[15] : py1, (have_up && rows == 2u && n1) ? yr0 + 16 : 0);
    hdr |= f << 17;
    x16_enc_blk(&p, &f, ur, nc, pu, have_up ? ur - cw : 0);
    hdr |= f << 22;
    x16_enc_blk(&p, &f, vr, nc, pv, have_up ? vr - cw : 0);
    hdr |= f << 27;
    if (c->yuva) {
        int a_left = x16_alleq(ar0, pw, pa0) && (rows == 1u || x16_alleq(ar1, pw, pa1));
        if (!a_left) {
            x16_enc_alpha(c, &p, ar0, ar1, pa0, pa1, n0, n1, pw, rows, have_up);
            kind = 3;
        }
    }
    hdr |= kind;
    x16_st32(hp, hdr);
    X16_C(32);
    if (kind == 3u) X16_C(33);
    *pp = p;
}

int ex16_yuv_encode(const uint8_t *raw, uint32_t width, uint32_t height, int fmt, uint8_t **out, size_t *out_n) {
    uint32_t cw, ch, ngx, ngy, gy, gx;
    uint64_t ysz, csz, raw_n, groups, cap;
    uint8_t *buf, *p;
    int yuva;
    X16EncCtx ctx;
    uint32_t run = 0;
    int rkind = 0;
    if (!raw || !out || !out_n) return EX16_ERR_ARG;
    if (fmt != EX16_FMT_I420 && fmt != EX16_FMT_YUVA420P) return EX16_ERR_ARG;
    if (width == 0u || height == 0u || width > 65535u || height > 65535u) return EX16_ERR_ARG;
    yuva = fmt == EX16_FMT_YUVA420P;
    cw = (width + 1u) / 2u; ch = (height + 1u) / 2u;
    ysz = (uint64_t)width * height; csz = (uint64_t)cw * ch;
    raw_n = ysz + 2u * csz + (yuva ? ysz : 0u);
    ngx = (width + 31u) / 32u; ngy = (height + 1u) / 2u;
    groups = (uint64_t)ngx * ngy;
    cap = 14u + raw_n + groups * (yuva ? 8u : 4u) + 64u;
    if (raw_n > (uint64_t)SIZE_MAX - 4096u || cap > (uint64_t)SIZE_MAX) return EX16_ERR_CAP;
    buf = (uint8_t *)malloc((size_t)cap);
    if (!buf) return EX16_ERR_ALLOC;
    memcpy(buf, "EX16", 4);
    buf[4] = (uint8_t)fmt; buf[5] = 0;
    buf[6] = (uint8_t)width; buf[7] = (uint8_t)(width >> 8); buf[8] = (uint8_t)(width >> 16); buf[9] = (uint8_t)(width >> 24);
    buf[10] = (uint8_t)height; buf[11] = (uint8_t)(height >> 8); buf[12] = (uint8_t)(height >> 16); buf[13] = (uint8_t)(height >> 24);
    p = buf + 14;
    ctx.w = width; ctx.h = height; ctx.cw = cw; ctx.ch = ch; ctx.ngx = ngx; ctx.ngy = ngy; ctx.yuva = yuva;
    ctx.Y = raw; ctx.U = raw + ysz; ctx.V = ctx.U + csz; ctx.A = yuva ? raw + ysz + 2u * csz : 0;
    for (gy = 0; gy < ngy; gy++) {
        uint32_t y0 = gy * 2u;
        uint32_t rows = (y0 + 1u < height) ? 2u : 1u;
        for (gx = 0; gx < ngx; gx++) {
            uint32_t x0 = gx * 32u;
            uint32_t pw = (width - x0 < 32u) ? width - x0 : 32u;
            uint32_t xc = gx * 16u;
            uint32_t nc = (cw - xc < 16u) ? cw - xc : 16u;
            const uint8_t *yr0 = ctx.Y + (size_t)y0 * width + x0;
            const uint8_t *yr1 = rows == 2u ? yr0 + width : yr0;
            const uint8_t *ur = ctx.U + (size_t)gy * cw + xc;
            const uint8_t *vr = ctx.V + (size_t)gy * cw + xc;
            unsigned py0 = (gx || y0) ? yr0[-1] : 0u;
            unsigned py1 = (gx && rows == 2u) ? yr1[-1] : 0u;
            unsigned pu = (gx || gy) ? ur[-1] : 0u;
            unsigned pv = (gx || gy) ? vr[-1] : 0u;
            const uint8_t *ar0 = yuva ? ctx.A + (size_t)y0 * width + x0 : yr0;
            const uint8_t *ar1 = (yuva && rows == 2u) ? ar0 + width : ar0;
            unsigned pa0 = (yuva && (gx || y0)) ? ar0[-1] : 0u;
            unsigned pa1 = (yuva && gx && rows == 2u) ? ar1[-1] : 0u;
            uint32_t n0 = pw < 16u ? pw : 16u, n1 = pw > 16u ? pw - 16u : 0u;
            int lz_yuv = x16_alleq(yr0, pw, py0) &&
                         (rows == 1u || x16_alleq(yr1, pw, py1)) &&
                         x16_alleq(ur, nc, pu) && x16_alleq(vr, nc, pv);
            int a_left = 1;
            int lz = lz_yuv;
            if (lz_yuv && yuva) {
                a_left = x16_alleq(ar0, pw, pa0) && (rows == 1u || x16_alleq(ar1, pw, pa1));
                lz = a_left;
            }
            int uz_yuv = 0;
            if (gy > 0 && (!lz || rkind == 2)) {
                uz_yuv = x16_eqn(yr0, yr0 - width, pw) &&
                         (rows == 1u || x16_eqn(yr1, yr0, pw)) &&
                         x16_eqn(ur, ur - cw, nc) && x16_eqn(vr, vr - cw, nc);
            }
            int uz = uz_yuv;
            if (uz && yuva) {
                uz = x16_eqn(ar0, ar0 - width, pw) && (rows == 1u || x16_eqn(ar1, ar0, pw));
            }
            if (lz && !(uz && rkind == 2)) {
                if (rkind != 1) { if (run) x16_flush_run(&p, &run, &rkind); rkind = 1; }
                run++;
                continue;
            }
            if (uz && (rkind == 2 || !lz)) {
                if (rkind != 2) { if (run) x16_flush_run(&p, &run, &rkind); rkind = 2; }
                run++;
                continue;
            }
            if (run) x16_flush_run(&p, &run, &rkind);
            {
                int yconst = 0, yup = 0;
                if (gy > 0 && uz_yuv) yup = 1;
                if (!lz_yuv && !yup) {
                    int ok = x16_alleq(yr0, n0, yr0[0]);
                    if (ok && n1) ok = x16_alleq(yr0 + 16, n1, yr0[16]);
                    if (ok && rows == 2u) {
                        ok = x16_alleq(yr1, n0, yr1[0]);
                        if (ok && n1) ok = x16_alleq(yr1 + 16, n1, yr1[16]);
                    }
                    if (ok) ok = x16_alleq(ur, nc, ur[0]) && x16_alleq(vr, nc, vr[0]);
                    yconst = ok;
                }
                if (lz_yuv || yconst || yup) {
                    unsigned a_changed;
                    uint8_t *p2 = p;
                    if (yuva && !lz_yuv) a_left = x16_alleq(ar0, pw, pa0) && (rows == 1u || x16_alleq(ar1, pw, pa1));
                    a_changed = yuva && !a_left ? 1u : 0u;
                    *p2++ = (uint8_t)(2u | ((unsigned)yconst << 2) | (a_changed << 3) | ((unsigned)yup << 4));
                    if (yconst) {
                        *p2++ = yr0[0];
                        *p2++ = n1 ? yr0[16] : 0u;
                        *p2++ = rows == 2u ? yr1[0] : 0u;
                        *p2++ = (rows == 2u && n1) ? yr1[16] : 0u;
                        *p2++ = ur[0];
                        *p2++ = vr[0];
                    }
                    if (a_changed) {
#ifdef EX16_COUNTERS
                        x16_role = 0;
#endif
                        x16_enc_alpha(&ctx, &p2, ar0, ar1, pa0, pa1, n0, n1, pw, rows, gy > 0);
                    }
                    p = p2;
                    X16_C(32);
                    continue;
                }
            }
            x16_enc_normal(&ctx, &p, gy, gx);
        }
    }
    if (run) x16_flush_run(&p, &run, &rkind);
    if ((size_t)(p - buf) > (size_t)cap) { free(buf); return EX16_ERR_CAP; }
    *out = buf;
    *out_n = (size_t)(p - buf);
    return EX16_OK;
}

/* ---------------- decode ---------------- */
static inline void x16_recon_left_d(uint8_t *dst, uint64_t d0, uint64_t d1, unsigned prev) {
    uint64_t s0 = x16_add8(x16_prefix8(d0), (uint64_t)prev * X16_ONE);
    uint64_t s1 = x16_add8(x16_prefix8(d1), (s0 >> 56) * X16_ONE);
    x16_st64(dst, s0); x16_st64(dst + 8, s1);
}
static inline void x16_recon_up_d(uint8_t *dst, const uint8_t *up, uint64_t d0, uint64_t d1) {
    x16_st64(dst, x16_add8(x16_ld64(up), d0));
    x16_st64(dst + 8, x16_add8(x16_ld64(up + 8), d1));
}

static int x16_dec_fixed16(const uint8_t **pp, const uint8_t *end, unsigned w, unsigned pred, uint8_t *dst, const uint8_t *up, unsigned prev) {
    const uint8_t *p = *pp;
    unsigned need = 2u * w;
    uint64_t v0, v1, u0, u1;
    if ((size_t)(end - p) >= 16u) {
        v0 = x16_ld64(p); v1 = x16_ld64(p + 8);
    } else {
        uint8_t tmp[16];
        if ((size_t)(end - p) < need) return 0;
        memset(tmp, 0, 16);
        memcpy(tmp, p, need);
        v0 = x16_ld64(tmp); v1 = x16_ld64(tmp + 8);
    }
    if (pred && !up) return 0;
    if (w == 8u) { u0 = v0; u1 = v1; }
    else if (w <= 4u) {
        uint64_t mask = (1ull << (8u * w)) - 1ull;
        u0 = x16_unpack8(v0 & mask, w);
        u1 = x16_unpack8((v0 >> (8u * w)) & mask, w);
    } else {
        uint64_t mask = (1ull << (8u * w)) - 1ull;
        u0 = x16_unpack8(v0 & mask, w);
        u1 = x16_unpack8((v0 >> (8u * w)) | (v1 << (64u - 8u * w)), w);
    }
    *pp = p + need;
    if (pred) {
        uint64_t bv = x16_bias(w);
        x16_st64(dst, x16_sub8(x16_add8(x16_ld64(up), u0), bv));
        x16_st64(dst + 8, x16_sub8(x16_add8(x16_ld64(up + 8), u1), bv));
    } else if (w <= 5u) {
        uint64_t s0 = x16_add8(x16_add8(u0 * X16_ONE, (uint64_t)prev * X16_ONE), x16_negvec[w]);
        uint64_t s1 = x16_add8(x16_add8(u1 * X16_ONE, (s0 >> 56) * X16_ONE), x16_negvec[w]);
        x16_st64(dst, s0); x16_st64(dst + 8, s1);
    } else {
        uint64_t bv = x16_bias(w);
        uint64_t d0 = x16_sub8(u0, bv), d1 = x16_sub8(u1, bv);
        uint64_t s0 = x16_add8(x16_prefix8(d0), (uint64_t)prev * X16_ONE);
        uint64_t s1 = x16_add8(x16_prefix8(d1), (s0 >> 56) * X16_ONE);
        x16_st64(dst, s0); x16_st64(dst + 8, s1);
    }
    return 1;
}

static int x16_dec16(const uint8_t **pp, const uint8_t *end, unsigned tag, unsigned pred, uint8_t *dst, const uint8_t *up, unsigned prev) {
    const uint8_t *p = *pp;
    if (tag == 0u) {
        if (pred) { if (!up) return 0; memcpy(dst, up, 16); }
        else memset(dst, prev, 16);
        return 1;
    }
    if (tag <= 8u) return x16_dec_fixed16(pp, end, tag, pred, dst, up, prev);
    if (tag == 9u) {
        uint32_t x;
        uint64_t u0, u1, g0, g1, d0, d1;
        unsigned bm;
        if ((size_t)(end - p) < 4u) return 0;
        x = x16_ld32(p); p += 4;
        u0 = x16_unpack8((uint64_t)(x & 0xFFFFu), 2u);
        u1 = x16_unpack8((uint64_t)(x >> 16), 2u);
        g0 = x16_ge(u0, 3u); g1 = x16_ge(u1, 3u);
        d0 = x16_sub8(u0, 2u * X16_ONE); d1 = x16_sub8(u1, 2u * X16_ONE);
        bm = x16_bm8(g0) | (x16_bm8(g1) << 8);
        while (bm) {
            unsigned pos = x16_ctz16(bm); bm &= bm - 1u;
            if (p >= end) return 0;
            x16_put_byte(&d0, &d1, pos, *p++);
        }
        if (pred) { if (!up) return 0; x16_recon_up_d(dst, up, d0, d1); }
        else x16_recon_left_d(dst, d0, d1, prev);
        *pp = p;
        return 1;
    }
    if (tag == 10u) {
        unsigned b, pos, dv;
        if (p >= end) return 0;
        b = *p++;
        pos = b & 15u; dv = b >> 4;
        if (dv >= 8u) dv -= 16u;
        if (pred) {
            if (!up) return 0;
            memcpy(dst, up, 16);
            dst[pos] = (uint8_t)(dst[pos] + dv);
        } else {
            unsigned i;
            memset(dst, prev, 16);
            for (i = pos; i < 16u; i++) dst[i] = (uint8_t)(prev + dv);
        }
        *pp = p;
        return 1;
    }
    if (tag == 11u || tag == 12u) {
        unsigned bm, m, k = 0, cur = 0;
        uint64_t d0 = 0, d1 = 0;
        if ((size_t)(end - p) < 2u) return 0;
        bm = (unsigned)p[0] | ((unsigned)p[1] << 8); p += 2;
        if (!bm) return 0;
        m = bm;
        while (m) {
            unsigned pos = x16_ctz16(m);
            unsigned dv;
            m &= m - 1u;
            if (tag == 11u) {
                if ((k & 1u) == 0u) {
                    if (p >= end) return 0;
                    cur = *p++;
                }
                dv = (k & 1u) ? (cur >> 4) : (cur & 15u);
                if (dv & 8u) dv |= 0xF0u;
                k++;
            } else {
                if (p >= end) return 0;
                dv = *p++;
            }
            x16_put_byte(&d0, &d1, pos, dv);
        }
        if (pred) { if (!up) return 0; x16_recon_up_d(dst, up, d0, d1); }
        else x16_recon_left_d(dst, d0, d1, prev);
        *pp = p;
        return 1;
    }
    if (tag == 15u) {
        uint64_t x, u0, u1, g0, g1, d0, d1;
        unsigned bm;
        if ((size_t)(end - p) < 6u) return 0;
        if ((size_t)(end - p) >= 8u) x = x16_ld64(p);
        else { uint8_t tmp[8]; memcpy(tmp, p, 6); tmp[6] = 0; tmp[7] = 0; x = x16_ld64(tmp); }
        p += 6;
        u0 = x16_unpack8(x & 0xFFFFFFull, 3u);
        u1 = x16_unpack8((x >> 24) & 0xFFFFFFull, 3u);
        g0 = x16_ge(u0, 7u); g1 = x16_ge(u1, 7u);
        d0 = x16_sub8(u0, 4u * X16_ONE); d1 = x16_sub8(u1, 4u * X16_ONE);
        bm = x16_bm8(g0) | (x16_bm8(g1) << 8);
        while (bm) {
            unsigned pos = x16_ctz16(bm); bm &= bm - 1u;
            if (p >= end) return 0;
            x16_put_byte(&d0, &d1, pos, *p++);
        }
        if (pred) { if (!up) return 0; x16_recon_up_d(dst, up, d0, d1); }
        else x16_recon_left_d(dst, d0, d1, prev);
        *pp = p;
        return 1;
    }
    if (tag == 13u) {
        unsigned b, p0, p1;
        uint64_t d0 = 0, d1 = 0;
        if ((size_t)(end - p) < 3u) return 0;
        b = p[0]; p0 = b & 15u; p1 = b >> 4;
        if (p1 <= p0) return 0;
        x16_put_byte(&d0, &d1, p0, p[1]);
        x16_put_byte(&d0, &d1, p1, p[2]);
        p += 3;
        if (pred) { if (!up) return 0; x16_recon_up_d(dst, up, d0, d1); }
        else x16_recon_left_d(dst, d0, d1, prev);
        *pp = p;
        return 1;
    }
    {
        uint64_t x, u0, u1, g0, g1, d0, d1;
        unsigned bm;
        if ((size_t)(end - p) < 8u) return 0;
        x = x16_ld64(p); p += 8;
        u0 = x16_unpack8((uint64_t)(uint32_t)x, 4u);
        u1 = x16_unpack8((uint64_t)(uint32_t)(x >> 32), 4u);
        g0 = x16_ge(u0, 15u); g1 = x16_ge(u1, 15u);
        d0 = x16_sub8(u0, 8u * X16_ONE); d1 = x16_sub8(u1, 8u * X16_ONE);
        bm = x16_bm8(g0) | (x16_bm8(g1) << 8);
        while (bm) {
            unsigned pos = x16_ctz16(bm); bm &= bm - 1u;
            if (p >= end) return 0;
            x16_put_byte(&d0, &d1, pos, *p++);
        }
        if (pred) { if (!up) return 0; x16_recon_up_d(dst, up, d0, d1); }
        else x16_recon_left_d(dst, d0, d1, prev);
        *pp = p;
        return 1;
    }
}

static int x16_dec_tail(const uint8_t **pp, const uint8_t *end, unsigned tag, unsigned pred, uint8_t *dst, uint32_t n, const uint8_t *up, unsigned prev) {
    const uint8_t *p = *pp;
    uint8_t rd[16];
    unsigned i;
    if (tag == 0u) {
        if (pred) { if (!up) return 0; memcpy(dst, up, n); }
        else memset(dst, prev, n);
        return 1;
    }
    if (tag <= 8u) {
        unsigned w = tag, nb = (n * w + 7u) / 8u, pv = prev;
        uint8_t tmp[18];
        if ((size_t)(end - p) < nb) return 0;
        memset(tmp, 0, sizeof tmp);
        memcpy(tmp, p, nb);
        *pp = p + nb;
        for (i = 0; i < n; i++) {
            unsigned code = x16_get_bits(tmp, i * w, w);
            unsigned s = (unsigned)((int)code - (1 << (w - 1u)));
            s = pred ? (up[i] + s) : (pv + s);
            s &= 255u;
            dst[i] = (uint8_t)s;
            pv = s;
        }
        return 1;
    }
    memset(rd, 0, 16);
    if (tag == 10u) {
        unsigned pos, dv;
        if (p >= end) return 0;
        pos = p[0] & 15u; dv = p[0] >> 4;
        if (dv & 8u) dv |= 0xF0u;
        p += 1;
        if (pos >= n) return 0;
        rd[pos] = (uint8_t)dv;
    } else if (tag == 11u || tag == 12u) {
        unsigned bm, m, bmb = (n + 7u) / 8u;
        if ((size_t)(end - p) < bmb) return 0;
        bm = bmb == 1u ? (unsigned)p[0] : ((unsigned)p[0] | ((unsigned)p[1] << 8));
        p += bmb;
        if (!bm || (bm >> n)) return 0;
        m = bm;
        if (tag == 11u) {
            unsigned k = 0, cur = 0;
            while (m) {
                unsigned pos = x16_ctz16(m), dv;
                m &= m - 1u;
                if ((k & 1u) == 0u) {
                    if (p >= end) return 0;
                    cur = *p++;
                }
                dv = (k & 1u) ? (cur >> 4) : (cur & 15u);
                if (dv & 8u) dv |= 0xF0u;
                rd[pos] = (uint8_t)dv;
                k++;
            }
        } else {
            while (m) {
                unsigned pos = x16_ctz16(m);
                m &= m - 1u;
                if (p >= end) return 0;
                rd[pos] = *p++;
            }
        }
    } else if (tag == 13u) {
        unsigned b, p0, p1;
        if ((size_t)(end - p) < 3u) return 0;
        b = p[0]; p0 = b & 15u; p1 = b >> 4;
        if (p1 <= p0 || p1 >= n) return 0;
        rd[p0] = p[1]; rd[p1] = p[2];
        p += 3;
    } else {
        unsigned kbits = tag == 14u ? 4u : (tag == 9u ? 2u : 3u);
        unsigned esc = (1u << kbits) - 1u, bv = 1u << (kbits - 1u);
        unsigned nb = (n * kbits + 7u) / 8u;
        uint8_t tmp[18];
        if ((size_t)(end - p) < nb) return 0;
        memset(tmp, 0, sizeof tmp);
        memcpy(tmp, p, nb);
        p += nb;
        for (i = 0; i < n; i++) {
            unsigned code = x16_get_bits(tmp, i * kbits, kbits);
            if (code == esc) {
                if (p >= end) return 0;
                rd[i] = *p++;
            } else {
                rd[i] = (uint8_t)(code - bv);
            }
        }
    }
    {
        unsigned s = prev;
        for (i = 0; i < n; i++) {
            s = pred ? (up[i] + rd[i]) : (s + rd[i]);
            s &= 255u;
            dst[i] = (uint8_t)s;
        }
    }
    *pp = p;
    return 1;
}

static inline int x16_dec_blk(const uint8_t **pp, const uint8_t *end, uint32_t field, uint8_t *dst, uint32_t n, unsigned prev, const uint8_t *up) {
    if (n == 0u) return 1;
    if (n == 16u) return x16_dec16(pp, end, field >> 1, field & 1u, dst, up, prev);
    return x16_dec_tail(pp, end, field >> 1, field & 1u, dst, n, up, prev);
}

static int x16_fill_run(uint8_t *Y, uint8_t *U, uint8_t *V, uint8_t *A, uint32_t w, uint32_t h, uint32_t cw, uint32_t gy, uint32_t gx, unsigned kind) {
    uint32_t x0 = gx * 32u, y0 = gy * 2u;
    uint32_t pw = (w - x0 < 32u) ? w - x0 : 32u;
    uint32_t rows = (y0 + 1u < h) ? 2u : 1u;
    uint32_t xc = gx * 16u;
    uint32_t nc = (cw - xc < 16u) ? cw - xc : 16u;
    uint8_t *yr0 = Y + (size_t)y0 * w + x0;
    uint8_t *yr1 = yr0 + w;
    uint8_t *ur = U + (size_t)gy * cw + xc;
    uint8_t *vr = V + (size_t)gy * cw + xc;
    uint8_t *ar0 = A ? A + (size_t)y0 * w + x0 : 0;
    uint8_t *ar1 = ar0 ? ar0 + w : 0;
    if (kind == 1u) {
        memset(yr0, (gx || y0) ? yr0[-1] : 0, pw);
        if (rows == 2u) memset(yr1, gx ? yr1[-1] : 0, pw);
        memset(ur, (gx || gy) ? ur[-1] : 0, nc);
        memset(vr, (gx || gy) ? vr[-1] : 0, nc);
        if (ar0) {
            memset(ar0, (gx || y0) ? ar0[-1] : 0, pw);
            if (rows == 2u) memset(ar1, gx ? ar1[-1] : 0, pw);
        }
        return 1;
    }
    if (kind == 2u) {
        if (gy == 0u) return 0;
        memcpy(yr0, yr0 - w, pw);
        if (rows == 2u) memcpy(yr1, yr0, pw);
        memcpy(ur, ur - cw, nc);
        memcpy(vr, vr - cw, nc);
        if (ar0) {
            memcpy(ar0, ar0 - w, pw);
            if (rows == 2u) memcpy(ar1, ar0, pw);
        }
        return 1;
    }
    return 0;
}

static int x16_dec_alpha(const uint8_t **pp, const uint8_t *end, uint8_t *ar0, uint8_t *ar1,
                         uint32_t n0, uint32_t n1, uint32_t pw, uint32_t rows, uint32_t gx,
                         int have_up, uint32_t width, unsigned pa0, unsigned pa1) {
    const uint8_t *p = *pp;
    unsigned a0, am;
    if (p >= end) return 0;
    a0 = *p++;
    am = a0 & 3u;
    if (am == 0u) {
        if (a0 != 0u || !have_up) return 0;
        memcpy(ar0, ar0 - width, pw);
        if (rows == 2u) memcpy(ar1, ar0, pw);
    } else if (am == 1u) {
        unsigned av;
        if (a0 != 1u || p >= end) return 0;
        av = *p++;
        memset(ar0, av, pw);
        if (rows == 2u) memset(ar1, av, pw);
    } else if (am == 2u) {
        uint32_t ah;
        uint8_t *as1, *as2, *as3;
        if ((size_t)(end - p) < 2u) return 0;
        ah = a0 | ((uint32_t)p[0] << 8) | ((uint32_t)p[1] << 16);
        p += 2;
        as1 = n1 ? ar0 + 16 : ar0;
        as2 = rows == 2u ? ar1 : ar0;
        as3 = (rows == 2u && n1) ? ar1 + 16 : as2;
        if (!x16_dec_blk(&p, end, (ah >> 2) & 31u, ar0, n0, pa0, have_up ? ar0 - width : 0)) return 0;
        if (!x16_dec_blk(&p, end, (ah >> 7) & 31u, as1, n1, n1 ? (unsigned)ar0[15] : 0u, (have_up && n1) ? ar0 - width + 16 : 0)) return 0;
        if (!x16_dec_blk(&p, end, (ah >> 12) & 31u, as2, rows == 2u ? n0 : 0u, (rows == 2u && gx) ? pa1 : 0u, have_up ? ar0 : 0)) return 0;
        if (!x16_dec_blk(&p, end, (ah >> 17) & 31u, as3, rows == 2u ? n1 : 0u, (rows == 2u && n1) ? (unsigned)ar1[15] : 0u, (have_up && rows == 2u && n1) ? ar0 + 16 : 0)) return 0;
    } else {
        unsigned mask = a0 >> 2, k, j = 0, slot;
        uint32_t ah;
        k = (mask & 1u) + ((mask >> 1) & 1u) + ((mask >> 2) & 1u) + ((mask >> 3) & 1u);
        if (mask == 0u || k > 2u) return 0;
        if (p >= end) return 0;
        ah = a0 | ((uint32_t)*p++ << 8);
        for (slot = 0; slot < 4u; slot++) {
            uint8_t *dst;
            uint32_t nn;
            unsigned pv;
            const uint8_t *up;
            uint32_t fld = 0;
            if (mask & (1u << slot)) { fld = (ah >> (6u + 5u * j)) & 31u; j++; }
            if (slot == 0u) { dst = ar0; nn = n0; pv = pa0; up = have_up ? ar0 - width : 0; }
            else if (slot == 1u) { dst = n1 ? ar0 + 16 : ar0; nn = n1; pv = n1 ? (unsigned)ar0[15] : 0u; up = (have_up && n1) ? ar0 - width + 16 : 0; }
            else if (slot == 2u) { dst = rows == 2u ? ar1 : ar0; nn = rows == 2u ? n0 : 0u; pv = (rows == 2u && gx) ? pa1 : 0u; up = have_up ? ar0 : 0; }
            else { dst = (rows == 2u && n1) ? ar1 + 16 : (rows == 2u ? ar1 : ar0); nn = rows == 2u ? n1 : 0u; pv = (rows == 2u && n1) ? (unsigned)ar1[15] : 0u; up = (have_up && rows == 2u && n1) ? ar0 + 16 : 0; }
            if (!x16_dec_blk(&p, end, fld, dst, nn, pv, up)) return 0;
        }
    }
    *pp = p;
    return 1;
}

int ex16_yuv_decode(const uint8_t *in, size_t in_n, uint32_t *out_w, uint32_t *out_h, int *out_fmt, uint8_t **out, size_t *out_n) {
    uint32_t width, height, cw, ch, ngx, ngy, gy, gx;
    uint64_t ysz, csz, raw_n;
    int fmt, yuva, bad = 0;
    uint8_t *pix, *Y, *U, *V, *A;
    const uint8_t *p, *end;
    uint32_t run = 0;
    unsigned run_kind = 0;
    if (!in || !out || !out_n) return EX16_ERR_ARG;
    if (in_n < 14u || memcmp(in, "EX16", 4) != 0) return EX16_ERR_HEADER;
    fmt = in[4];
    if ((fmt != EX16_FMT_I420 && fmt != EX16_FMT_YUVA420P) || in[5] != 0) return EX16_ERR_HEADER;
    width = x16_ld32(in + 6); height = x16_ld32(in + 10);
    if (width == 0u || height == 0u || width > 65535u || height > 65535u) return EX16_ERR_HEADER;
    yuva = fmt == EX16_FMT_YUVA420P;
    cw = (width + 1u) / 2u; ch = (height + 1u) / 2u;
    ysz = (uint64_t)width * height; csz = (uint64_t)cw * ch;
    raw_n = ysz + 2u * csz + (yuva ? ysz : 0u);
    if (raw_n > (uint64_t)SIZE_MAX) return EX16_ERR_HEADER;
    pix = (uint8_t *)malloc((size_t)raw_n);
    if (!pix) return EX16_ERR_ALLOC;
    Y = pix; U = pix + ysz; V = U + csz; A = yuva ? V + csz : 0;
    ngx = (width + 31u) / 32u; ngy = (height + 1u) / 2u;
    p = in + 14; end = in + in_n;
    for (gy = 0; gy < ngy && !bad; gy++) {
        uint32_t y0 = gy * 2u;
        uint32_t rows = (y0 + 1u < height) ? 2u : 1u;
        int have_up = gy > 0;
        for (gx = 0; gx < ngx; gx++) {
            uint32_t x0 = gx * 32u, pw = (width - x0 < 32u) ? width - x0 : 32u;
            uint32_t n0 = pw < 16u ? pw : 16u, n1 = pw > 16u ? pw - 16u : 0u;
            uint32_t xc = gx * 16u, nc = (cw - xc < 16u) ? cw - xc : 16u;
            uint8_t *yr0 = Y + (size_t)y0 * width + x0;
            uint8_t *yr1 = yr0 + width;
            uint8_t *ur = U + (size_t)gy * cw + xc;
            uint8_t *vr = V + (size_t)gy * cw + xc;
            uint8_t *ar0 = yuva ? A + (size_t)y0 * width + x0 : 0;
            uint8_t *ar1 = ar0 ? ar0 + width : 0;
            unsigned tok, kind;
            uint32_t hdr;
            if (run) {
                if (!x16_fill_run(Y, U, V, A, width, height, cw, gy, gx, run_kind)) { bad = 1; break; }
                run--;
                continue;
            }
            if (p >= end) { bad = 1; break; }
            tok = *p++;
            kind = tok & 3u;
            if (kind == 1u) {
                unsigned dir = (tok >> 2) & 1u, cnt = tok >> 3;
                if (cnt == 0u) { bad = 1; break; }
                if (cnt == 31u) {
                    if (p >= end) { bad = 1; break; }
                    cnt = 31u + *p++;
                }
                run = cnt - 1u; run_kind = dir ? 2u : 1u;
                if (!x16_fill_run(Y, U, V, A, width, height, cw, gy, gx, run_kind)) { bad = 1; break; }
                continue;
            }
            if (kind == 2u) {
                unsigned yconst = (tok >> 2) & 1u, achg = (tok >> 3) & 1u, yup = (tok >> 4) & 1u;
                if (tok & 0xE0u) { bad = 1; break; }
                if (achg && !yuva) { bad = 1; break; }
                if (yup && (yconst || gy == 0u)) { bad = 1; break; }
                if (yconst) {
                    const uint8_t *q;
                    if ((size_t)(end - p) < 6u) { bad = 1; break; }
                    q = p;
                    memset(yr0, q[0], n0);
                    if (n1) memset(yr0 + 16, q[1], n1);
                    if (rows == 2u) {
                        memset(yr1, q[2], n0);
                        if (n1) memset(yr1 + 16, q[3], n1);
                    }
                    memset(ur, q[4], nc);
                    memset(vr, q[5], nc);
                    p += 6;
                } else if (yup) {
                    memcpy(yr0, yr0 - width, pw);
                    if (rows == 2u) memcpy(yr1, yr0, pw);
                    memcpy(ur, ur - cw, nc);
                    memcpy(vr, vr - cw, nc);
                } else {
                    memset(yr0, (gx || y0) ? yr0[-1] : 0, pw);
                    if (rows == 2u) memset(yr1, gx ? yr1[-1] : 0, pw);
                    memset(ur, (gx || gy) ? ur[-1] : 0, nc);
                    memset(vr, (gx || gy) ? vr[-1] : 0, nc);
                }
                if (yuva) {
                    unsigned pa0 = (gx || y0) ? (unsigned)ar0[-1] : 0u;
                    unsigned pa1 = (gx && rows == 2u) ? (unsigned)ar1[-1] : 0u;
                    if (achg) {
                        if (!x16_dec_alpha(&p, end, ar0, ar1, n0, n1, pw, rows, gx, have_up, width, pa0, pa1)) { bad = 1; break; }
                    } else {
                        memset(ar0, pa0, pw);
                        if (rows == 2u) memset(ar1, pa1, pw);
                    }
                }
                continue;
            }
            if (kind == 3u && !yuva) { bad = 1; break; }
            if ((size_t)(end - p) < 3u) { bad = 1; break; }
            hdr = (uint32_t)tok | ((uint32_t)p[0] << 8) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 24);
            p += 3;
            {
                uint8_t *s1 = n1 ? yr0 + 16 : yr0;
                uint8_t *s2 = rows == 2u ? yr1 : yr0;
                uint8_t *s3 = (rows == 2u && n1) ? yr1 + 16 : s2;
                if (!x16_dec_blk(&p, end, (hdr >> 2) & 31u, yr0, n0, (gx || y0) ? (unsigned)yr0[-1] : 0u, have_up ? yr0 - width : 0)) { bad = 1; break; }
                if (!x16_dec_blk(&p, end, (hdr >> 7) & 31u, s1, n1, n1 ? (unsigned)yr0[15] : 0u, (have_up && n1) ? yr0 - width + 16 : 0)) { bad = 1; break; }
                if (!x16_dec_blk(&p, end, (hdr >> 12) & 31u, s2, rows == 2u ? n0 : 0u,
                                 (rows == 2u && gx) ? (unsigned)yr1[-1] : 0u, have_up ? yr0 : 0)) { bad = 1; break; }
                if (!x16_dec_blk(&p, end, (hdr >> 17) & 31u, s3, rows == 2u ? n1 : 0u,
                                 (rows == 2u && n1) ? (unsigned)yr1[15] : 0u, (have_up && rows == 2u && n1) ? yr0 + 16 : 0)) { bad = 1; break; }
                if (!x16_dec_blk(&p, end, (hdr >> 22) & 31u, ur, nc, (gx || gy) ? (unsigned)ur[-1] : 0u, have_up ? ur - cw : 0)) { bad = 1; break; }
                if (!x16_dec_blk(&p, end, (hdr >> 27) & 31u, vr, nc, (gx || gy) ? (unsigned)vr[-1] : 0u, have_up ? vr - cw : 0)) { bad = 1; break; }
            }
            if (yuva) {
                unsigned pa0 = (gx || y0) ? (unsigned)ar0[-1] : 0u;
                unsigned pa1 = (gx && rows == 2u) ? (unsigned)ar1[-1] : 0u;
                if (kind == 0u) {
                    memset(ar0, pa0, pw);
                    if (rows == 2u) memset(ar1, pa1, pw);
                } else {
                    if (!x16_dec_alpha(&p, end, ar0, ar1, n0, n1, pw, rows, gx, have_up, width, pa0, pa1)) { bad = 1; break; }
                }
            }
        }
    }
    if (!bad && (run != 0u || p != end)) bad = 1;
    if (bad) { free(pix); return EX16_ERR_STREAM; }
    if (out_w) *out_w = width;
    if (out_h) *out_h = height;
    if (out_fmt) *out_fmt = fmt;
    *out = pix;
    *out_n = (size_t)raw_n;
    return EX16_OK;
}

size_t ex16_yuv_raw_size(uint32_t width, uint32_t height, int fmt) {
    uint64_t cw = ((uint64_t)width + 1u) / 2u, ch = ((uint64_t)height + 1u) / 2u;
    uint64_t n = (uint64_t)width * height + 2u * cw * ch;
    if (fmt == EX16_FMT_YUVA420P) n += (uint64_t)width * height;
    return (size_t)n;
}

#endif
