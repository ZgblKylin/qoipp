/* EX16 RGB24/RGBA32 experimental prototype codec (QOI Next round 16).
 * 16x1 macro groups, 16-sample byte-aligned channel blocks, offset-binary
 * fixed widths, sparse/escape modes, cross-row LEFT/UP zero-runs and local
 * 2/4-colour palettes. Prototype only; not the formal QNC3 reference.
 * Little-endian hosts only (x86-64 / aarch64). Pure C99 + 64-bit SWAR.
 */
#ifndef EX16_RGB_H
#define EX16_RGB_H
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#ifndef EX16RGB_TRANSFORM
#define EX16RGB_TRANSFORM 1
#endif
#ifndef EX16RGB_PALETTE
#define EX16RGB_PALETTE 1
#endif
#ifndef EX16RGB_PAL_GATE_RGB
#define EX16RGB_PAL_GATE_RGB 18
#endif
#ifndef EX16RGB_PAL_GATE_RGBA
#define EX16RGB_PAL_GATE_RGBA 20
#endif
#ifndef EX16RGB_B2
#define EX16RGB_B2 0
#endif
#ifndef EX16RGB_B2R
#define EX16RGB_B2R 0
#endif
#ifndef EX16RGB_FORCE_R
#define EX16RGB_FORCE_R 0
#endif
#ifndef EX16RGB_UP
#define EX16RGB_UP 1
#endif
#ifndef EX16RGB_ESCAPE
#define EX16RGB_ESCAPE 1
#endif
#ifndef EX16RGB_SPARSE
#define EX16RGB_SPARSE 1
#endif

#define EX16_OK 0
#define EX16_ERR_ARG 1
#define EX16_ERR_ALLOC 2
#define EX16_ERR_HEADER 3
#define EX16_ERR_STREAM 4

#ifdef EX16RGB_COUNTERS
static uint64_t ex16rgb_stat[48];
#define E16_STAT(i) (ex16rgb_stat[(i)]++)
#define E16_STAT_ADD(i, v) (ex16rgb_stat[(i)] += (uint64_t)(v))
#else
#define E16_STAT(i) ((void)0)
#define E16_STAT_ADD(i, v) ((void)(v))
#endif

#define E16_LO 0x7f7f7f7f7f7f7f7full
#define E16_HI 0x8080808080808080ull
#define E16_ONE 0x0101010101010101ull

static const uint8_t e16_bl[16] = {0,1,2,2,3,3,3,3,4,4,4,4,4,4,4,4};
static const uint64_t e16_cvec[9] = {
    0ull,
    0x7f7f7f7f7f7f7f7full, 0x7e7e7e7e7e7e7e7eull, 0x7c7c7c7c7c7c7c7cull,
    0x7878787878787878ull, 0x7070707070707070ull, 0x6060606060606060ull,
    0x4040404040404040ull, 0ull
};

#if defined(__GNUC__) || defined(__clang__)
#define E16_CTZ(x) __builtin_ctz(x)
#else
static inline unsigned e16_ctz_fb(unsigned x) { unsigned n = 0; while (!(x & 1u)) { x >>= 1; ++n; } return n; }
#define E16_CTZ(x) e16_ctz_fb(x)
#endif

static inline uint64_t e16_badd(uint64_t a, uint64_t b) {
    return ((a & E16_LO) + (b & E16_LO)) ^ ((a ^ b) & E16_HI);
}
static inline uint64_t e16_bsub(uint64_t a, uint64_t b) {
    return ((a | E16_HI) - (b & E16_LO)) ^ ((a ^ ~b) & E16_HI);
}
static inline uint64_t e16_prefix8(uint64_t r) {
    r = e16_badd(r, r << 8);
    r = e16_badd(r, r << 16);
    r = e16_badd(r, r << 32);
    return r;
}
static inline uint64_t e16_ld64(const uint8_t *p) { uint64_t v; memcpy(&v, p, 8); return v; }
static inline void e16_st64(uint8_t *p, uint64_t v) { memcpy(p, &v, 8); }
static inline void e16_st32(uint8_t *p, uint32_t v) { memcpy(p, &v, 4); }
static inline void e16_wr16(uint8_t *p, unsigned v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static inline void e16_wr24(uint8_t *p, unsigned v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); }
static inline void e16_wr32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }
static inline unsigned e16_rd16(const uint8_t *p) { return (unsigned)p[0] | ((unsigned)p[1] << 8); }
static inline unsigned e16_rd24(const uint8_t *p) { return (unsigned)p[0] | ((unsigned)p[1] << 8) | ((unsigned)p[2] << 16); }
static inline uint32_t e16_rd32(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }

static inline uint64_t e16_pk8(uint64_t x, unsigned w) {
    x = (x & 0x00ff00ff00ff00ffull) | (((x >> 8) & 0x00ff00ff00ff00ffull) << w);
    x = (x & 0x0000ffff0000ffffull) | (((x >> 16) & 0x0000ffff0000ffffull) << (2u * w));
    x = (x & 0x00000000ffffffffull) | (((x >> 32) & 0x00000000ffffffffull) << (4u * w));
    return x;
}
static inline uint64_t e16_exp8(uint64_t p, unsigned w) {
    uint64_t m4 = (w == 8u) ? 0xffffffffull : ((1ull << (4u * w)) - 1ull);
    uint64_t m2 = (1ull << (2u * w)) - 1ull;
    uint64_t mw = (1ull << w) - 1ull;
    uint64_t x = (p & m4) | (((p >> (4u * w)) & m4) << 32);
    uint64_t m2x = m2 | (m2 << 32);
    x = (x & m2x) | (((x >> (2u * w)) & m2x) << 16);
    x = (x & (mw * 0x0001000100010001ull)) | (((x >> w) & (mw * 0x0001000100010001ull)) << 8);
    return x;
}
static inline uint64_t e16_lomask(unsigned n) { return n >= 8u ? ~0ull : ((1ull << (8u * n)) - 1ull); }
static inline uint64_t e16_himask(unsigned n) { return n >= 16u ? ~0ull : (n <= 8u ? 0ull : ((1ull << (8u * (n - 8u))) - 1ull)); }

static inline unsigned e16_width(uint64_t lo, uint64_t hi) {
    uint64_t z = (lo ^ (((lo & E16_HI) >> 7) * 0xffull)) | (hi ^ (((hi & E16_HI) >> 7) * 0xffull));
    z |= z >> 32; z |= z >> 16; z |= z >> 8;
    {
        unsigned o = (unsigned)(z & 0xffu), hi = o >> 4;
        return 1u + (hi ? 4u + (unsigned)e16_bl[hi] : (unsigned)e16_bl[o & 15u]);
    }
}
static inline uint64_t e16_nzmsb(uint64_t d) { return (((d & E16_LO) + E16_LO) | d) & E16_HI; }
static inline unsigned e16_sum_msb(uint64_t msb) { return (unsigned)(((msb >> 7) * E16_ONE) >> 56); }
static inline unsigned e16_compact_msb(uint64_t msb) { return (unsigned)(((msb >> 7) * 0x0102040810204080ull) >> 56); }
static inline int e16_small_ok(uint64_t d) {
    return (e16_badd(d, 0x0808080808080808ull) & 0xf0f0f0f0f0f0f0f0ull) == 0;
}
static inline uint64_t e16_esc_msb(uint64_t t, unsigned k) {
    uint64_t K = (uint64_t)(0x7fu - ((1u << k) - 2u)) * E16_ONE;
    return (t & E16_HI) | (((t & E16_LO) + K) & E16_HI);
}

typedef struct {
    uint64_t lo, hi;
    uint8_t tag;
    uint8_t w;
    uint8_t cost;
} E16Plan;

static void e16_plan(E16Plan *pl, uint64_t lo, uint64_t hi, unsigned n) {
    unsigned chunks = (n + 7u) >> 3, w, best, tag, c;
    uint64_t nzb0, nzb1;
    pl->lo = lo; pl->hi = hi;
    if ((lo | hi) == 0ull) { pl->tag = 0; pl->w = 0; pl->cost = 0; return; }
    w = e16_width(lo, hi);
    best = chunks * w; tag = w;
    {
        uint64_t b = (lo & 0xffu) * E16_ONE;
        if (lo == b && hi == b) { pl->tag = 9; pl->w = 0; pl->cost = 1; return; }
    }
    (void)nzb0; (void)nzb1; (void)c;
#if EX16RGB_SPARSE
    nzb0 = e16_nzmsb(lo); nzb1 = e16_nzmsb(hi);
    c = e16_sum_msb(nzb0) + e16_sum_msb(nzb1);
    if (best > 1u) {
        if (e16_small_ok(lo) && e16_small_ok(hi)) {
            if (c == 1u) { pl->tag = 10; pl->w = 0; pl->cost = 1; return; }
            if (best > 2u) {
                unsigned cost = 2u + ((c + 1u) >> 1);
                if (cost < best) { best = cost; tag = 11u; }
            }
        } else if (best > 2u) {
            unsigned cost = 2u + c;
            if (cost < best) { best = cost; tag = 12u; }
        }
    }
#endif
    #if EX16RGB_ESCAPE
    if (best > 4u && w >= 3u) {
        uint64_t t0 = e16_bsub(lo ^ E16_HI, e16_cvec[2]);
        uint64_t t1 = e16_bsub(hi ^ E16_HI, e16_cvec[2]);
        unsigned cost = 4u + e16_sum_msb(e16_esc_msb(t0, 2)) + e16_sum_msb(e16_esc_msb(t1, 2));
        if (cost < best) { best = cost; tag = 13u; }
    }
    if (best > 8u && w >= 5u) {
        uint64_t t0 = e16_bsub(lo ^ E16_HI, e16_cvec[4]);
        uint64_t t1 = e16_bsub(hi ^ E16_HI, e16_cvec[4]);
        unsigned cost = 8u + e16_sum_msb(e16_esc_msb(t0, 4)) + e16_sum_msb(e16_esc_msb(t1, 4));
        if (cost < best) { best = cost; tag = 14u; }
    }
    #endif
    pl->tag = (uint8_t)tag;
    pl->w = (uint8_t)(tag <= 8u ? w : (tag == 13u ? 2u : (tag == 14u ? 4u : 0u)));
    pl->cost = (uint8_t)best;
}
static inline unsigned e16_est(uint64_t d0, uint64_t d1, unsigned chunks) {
    if ((d0 | d1) == 0ull) return 0;
    return chunks * e16_width(d0, d1);
}

static uint8_t *e16_emit_fixed(uint8_t *dst, uint64_t lo, uint64_t hi, unsigned w, unsigned n) {
    uint64_t C = e16_cvec[w];
    uint64_t p0 = e16_pk8(e16_bsub(lo ^ E16_HI, C), w);
    e16_st64(dst, p0);
    if (n > 8u) {
        uint64_t p1 = e16_pk8(e16_bsub(hi ^ E16_HI, C), w);
        e16_st64(dst + w, p1);
        return dst + 2u * w;
    }
    return dst + w;
}

static uint8_t *e16_emit_block(uint8_t *dst, const E16Plan *pl, unsigned n) {
    uint64_t lo = pl->lo, hi = pl->hi;
    unsigned tag = pl->tag, w = pl->w;
    E16_STAT(9u + (tag < 16u ? tag : 15u));
    E16_STAT_ADD(34u, 1u);
    if (tag == 0u) return dst;
    if (tag == 9u) { *dst++ = (uint8_t)(lo & 0xffu); return dst; }
    if (tag <= 8u) return e16_emit_fixed(dst, lo, hi, w, n);
    {
        uint64_t nz0 = e16_nzmsb(lo), nz1 = e16_nzmsb(hi);
        unsigned map = e16_compact_msb(nz0) | (e16_compact_msb(nz1) << 8);
        if (tag == 10u) {
            unsigned pos = E16_CTZ(map);
            unsigned d = (unsigned)(pos < 8u ? ((lo >> (8u * pos)) & 0xffu) : ((hi >> (8u * (pos - 8u))) & 0xffu));
            *dst++ = (uint8_t)((pos << 4) | ((d + 8u) & 15u));
            return dst;
        }
        if (tag == 11u) {
            uint64_t s0 = e16_badd(lo, 0x0808080808080808ull) & 0x0f0f0f0f0f0f0f0full;
            uint64_t s1 = e16_badd(hi, 0x0808080808080808ull) & 0x0f0f0f0f0f0f0f0full;
            unsigned m = map, k = 0; uint8_t acc = 0;
            e16_wr16(dst, map); dst += 2;
            while (m) {
                unsigned pos = E16_CTZ(m); unsigned v;
                m &= m - 1u;
                v = (unsigned)(pos < 8u ? ((s0 >> (8u * pos)) & 15u) : ((s1 >> (8u * (pos - 8u))) & 15u));
                if (k & 1u) *dst++ = (uint8_t)(acc | (v << 4)); else acc = (uint8_t)v;
                k++;
            }
            if (k & 1u) *dst++ = acc;
            return dst;
        }
        if (tag == 12u) {
            unsigned m = map;
            e16_wr16(dst, map); dst += 2;
            while (m) {
                unsigned pos = E16_CTZ(m); m &= m - 1u;
                *dst++ = (uint8_t)(pos < 8u ? ((lo >> (8u * pos)) & 0xffu) : ((hi >> (8u * (pos - 8u))) & 0xffu));
            }
            return dst;
        }
        {
            unsigned k = w;
            uint64_t C = e16_cvec[k];
            uint64_t t0 = e16_bsub(lo ^ E16_HI, C), t1 = e16_bsub(hi ^ E16_HI, C);
            uint64_t e0 = e16_esc_msb(t0, k), e1 = e16_esc_msb(t1, k);
            uint64_t f0 = (e0 >> 7) * 0xffull, f1 = (e1 >> 7) * 0xffull;
            uint64_t ev = (uint64_t)((1u << k) - 1u) * E16_ONE;
            uint64_t b0 = (t0 & ~f0) | (ev & f0), b1 = (t1 & ~f1) | (ev & f1);
            unsigned em;
            e16_st64(dst, e16_pk8(b0, k));
            e16_st64(dst + k, e16_pk8(b1, k));
            dst += 2u * k;
            em = e16_compact_msb(e0) | (e16_compact_msb(e1) << 8);
            while (em) {
                unsigned pos = E16_CTZ(em); em &= em - 1u;
                *dst++ = (uint8_t)(pos < 8u ? ((lo >> (8u * pos)) & 0xffu) : ((hi >> (8u * (pos - 8u))) & 0xffu));
            }
            return dst;
        }
    }
}

static inline void e16_left_res(uint64_t s0, uint64_t s1, unsigned prev_byte, unsigned n, uint64_t *d0, uint64_t *d1) {
    uint64_t p0 = (s0 << 8) | (uint64_t)prev_byte;
    uint64_t p1 = (s1 << 8) | (s0 >> 56);
    *d0 = e16_bsub(s0, p0) & e16_lomask(n);
    *d1 = e16_bsub(s1, p1) & e16_himask(n);
}
static inline void e16_up_res(uint64_t s0, uint64_t s1, uint64_t u0, uint64_t u1, unsigned n, uint64_t *d0, uint64_t *d1) {
    *d0 = e16_bsub(s0, u0) & e16_lomask(n);
    *d1 = e16_bsub(s1, u1) & e16_himask(n);
}
static inline void e16_recon_left(uint64_t d0, uint64_t d1, unsigned prev_byte, uint64_t *s0, uint64_t *s1) {
    uint64_t a = e16_prefix8(d0);
    a = e16_badd(a, (uint64_t)prev_byte * E16_ONE);
    {
        uint64_t b = e16_prefix8(d1);
        b = e16_badd(b, ((a >> 56) & 0xffu) * E16_ONE);
        *s0 = a; *s1 = b;
    }
}
static inline void e16_recon_up(uint64_t d0, uint64_t d1, uint64_t u0, uint64_t u1, uint64_t *s0, uint64_t *s1) {
    *s0 = e16_badd(d0, u0); *s1 = e16_badd(d1, u1);
}

#define E16_TR4(x0, x1, x2, x3, y0, y1, y2, y3) do { \
    uint32_t t0_ = ((x0) & 0x00ff00ffu) | (((x1) & 0x00ff00ffu) << 8); \
    uint32_t t1_ = (((x0) >> 8) & 0x00ff00ffu) | ((x1) & 0xff00ff00u); \
    uint32_t t2_ = ((x2) & 0x00ff00ffu) | (((x3) & 0x00ff00ffu) << 8); \
    uint32_t t3_ = (((x2) >> 8) & 0x00ff00ffu) | ((x3) & 0xff00ff00u); \
    (y0) = (t0_ & 0xffffu) | ((t2_ & 0xffffu) << 16); \
    (y1) = ((t0_ >> 16) & 0xffffu) | (t2_ & 0xffff0000u); \
    (y2) = (t1_ & 0xffffu) | ((t3_ & 0xffffu) << 16); \
    (y3) = ((t1_ >> 16) & 0xffffu) | (t3_ & 0xffff0000u); \
} while (0)

static inline uint32_t e16_ldpx(const uint8_t *p, const uint8_t *end) {
    if (p + 4 <= end) { uint32_t v; memcpy(&v, p, 4); return v; }
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16);
}
static void e16_ext4_rgb(const uint8_t *p, const uint8_t *end, uint32_t *r, uint32_t *g, uint32_t *b) {
    uint32_t x0 = e16_ldpx(p, end), x1 = e16_ldpx(p + 3, end), x2 = e16_ldpx(p + 6, end), x3 = e16_ldpx(p + 9, end);
    uint32_t y0, y1, y2, y3;
    E16_TR4(x0, x1, x2, x3, y0, y1, y2, y3);
    (void)y3;
    *r = y0; *g = y2; *b = y1;
}
static void e16_ext4_rgba(const uint8_t *p, uint32_t *r, uint32_t *g, uint32_t *b, uint32_t *a) {
    uint32_t x0, x1, x2, x3, y0, y1, y2, y3;
    memcpy(&x0, p, 4); memcpy(&x1, p + 4, 4); memcpy(&x2, p + 8, 4); memcpy(&x3, p + 12, 4);
    E16_TR4(x0, x1, x2, x3, y0, y1, y2, y3);
    *r = y0; *g = y2; *b = y1; *a = y3;
}
static void e16_extract(const uint8_t *p, const uint8_t *end, unsigned n, int nch, uint64_t *w0, uint64_t *w1) {
    if (nch == 4) {
        if (n == 16u) {
            uint32_t r[4], g[4], b[4], a[4];
            e16_ext4_rgba(p,      &r[0], &g[0], &b[0], &a[0]);
            e16_ext4_rgba(p + 16, &r[1], &g[1], &b[1], &a[1]);
            e16_ext4_rgba(p + 32, &r[2], &g[2], &b[2], &a[2]);
            e16_ext4_rgba(p + 48, &r[3], &g[3], &b[3], &a[3]);
            w0[0] = (uint64_t)r[0] | ((uint64_t)r[1] << 32); w1[0] = (uint64_t)r[2] | ((uint64_t)r[3] << 32);
            w0[1] = (uint64_t)g[0] | ((uint64_t)g[1] << 32); w1[1] = (uint64_t)g[2] | ((uint64_t)g[3] << 32);
            w0[2] = (uint64_t)b[0] | ((uint64_t)b[1] << 32); w1[2] = (uint64_t)b[2] | ((uint64_t)b[3] << 32);
            w0[3] = (uint64_t)a[0] | ((uint64_t)a[1] << 32); w1[3] = (uint64_t)a[2] | ((uint64_t)a[3] << 32);
            return;
        }
        {
            uint64_t r0 = 0, r1 = 0, g0 = 0, g1 = 0, b0 = 0, b1 = 0, a0 = 0, a1 = 0;
            unsigned i;
            for (i = 0; i < n; i++) {
                const uint8_t *q = p + 4u * i;
                if (i < 8u) {
                    r0 |= (uint64_t)q[0] << (8u * i); g0 |= (uint64_t)q[1] << (8u * i);
                    b0 |= (uint64_t)q[2] << (8u * i); a0 |= (uint64_t)q[3] << (8u * i);
                } else {
                    r1 |= (uint64_t)q[0] << (8u * (i - 8u)); g1 |= (uint64_t)q[1] << (8u * (i - 8u));
                    b1 |= (uint64_t)q[2] << (8u * (i - 8u)); a1 |= (uint64_t)q[3] << (8u * (i - 8u));
                }
            }
            w0[0] = r0; w1[0] = r1; w0[1] = g0; w1[1] = g1; w0[2] = b0; w1[2] = b1; w0[3] = a0; w1[3] = a1;
        }
        return;
    }
    if (n == 16u) {
        uint32_t r[4], g[4], b[4];
        e16_ext4_rgb(p,      end, &r[0], &g[0], &b[0]);
        e16_ext4_rgb(p + 12, end, &r[1], &g[1], &b[1]);
        e16_ext4_rgb(p + 24, end, &r[2], &g[2], &b[2]);
        e16_ext4_rgb(p + 36, end, &r[3], &g[3], &b[3]);
        w0[0] = (uint64_t)r[0] | ((uint64_t)r[1] << 32); w1[0] = (uint64_t)r[2] | ((uint64_t)r[3] << 32);
        w0[1] = (uint64_t)g[0] | ((uint64_t)g[1] << 32); w1[1] = (uint64_t)g[2] | ((uint64_t)g[3] << 32);
        w0[2] = (uint64_t)b[0] | ((uint64_t)b[1] << 32); w1[2] = (uint64_t)b[2] | ((uint64_t)b[3] << 32);
        return;
    }
    {
        uint64_t r0 = 0, r1 = 0, g0 = 0, g1 = 0, b0 = 0, b1 = 0;
        unsigned i;
        for (i = 0; i < n; i++) {
            const uint8_t *q = p + 3u * i;
            if (i < 8u) {
                r0 |= (uint64_t)q[0] << (8u * i); g0 |= (uint64_t)q[1] << (8u * i); b0 |= (uint64_t)q[2] << (8u * i);
            } else {
                r1 |= (uint64_t)q[0] << (8u * (i - 8u)); g1 |= (uint64_t)q[1] << (8u * (i - 8u)); b1 |= (uint64_t)q[2] << (8u * (i - 8u));
            }
        }
        w0[0] = r0; w1[0] = r1; w0[1] = g0; w1[1] = g1; w0[2] = b0; w1[2] = b1;
    }
}
static inline void e16_fwd(uint64_t *w0, uint64_t *w1) {
#if EX16RGB_TRANSFORM
    uint64_t g0 = w0[1], g1 = w1[1];
    w0[0] = e16_bsub(w0[0], g0); w1[0] = e16_bsub(w1[0], g1);
    w0[2] = e16_bsub(w0[2], g0); w1[2] = e16_bsub(w1[2], g1);
#else
    (void)w0; (void)w1;
#endif
}

static void e16_store_group(uint8_t *dst, uint64_t *w0, uint64_t *w1, unsigned n, int nch) {
    uint64_t r0 = w0[0], r1 = w1[0], g0 = w0[1], g1 = w1[1], b0 = w0[2], b1 = w1[2];
    uint64_t a0 = nch == 4 ? w0[3] : 0ull, a1 = nch == 4 ? w1[3] : 0ull;
#if EX16RGB_TRANSFORM
    r0 = e16_badd(r0, g0); r1 = e16_badd(r1, g1);
    b0 = e16_badd(b0, g0); b1 = e16_badd(b1, g1);
#endif
    if (n == 16u) {
        uint32_t r[4], g[4], b[4], a[4];
        unsigned k;
        r[0] = (uint32_t)r0; r[1] = (uint32_t)(r0 >> 32); r[2] = (uint32_t)r1; r[3] = (uint32_t)(r1 >> 32);
        g[0] = (uint32_t)g0; g[1] = (uint32_t)(g0 >> 32); g[2] = (uint32_t)g1; g[3] = (uint32_t)(g1 >> 32);
        b[0] = (uint32_t)b0; b[1] = (uint32_t)(b0 >> 32); b[2] = (uint32_t)b1; b[3] = (uint32_t)(b1 >> 32);
        if (nch == 4) { a[0] = (uint32_t)a0; a[1] = (uint32_t)(a0 >> 32); a[2] = (uint32_t)a1; a[3] = (uint32_t)(a1 >> 32); }
        for (k = 0; k < 4u; k++) {
            uint32_t y0, y1, y2, y3;
            if (nch == 4) {
                E16_TR4(r[k], g[k], b[k], a[k], y0, y1, y2, y3);
                e16_st32(dst + (16u * k + 0u), y0); e16_st32(dst + (16u * k + 4u), y2);
                e16_st32(dst + (16u * k + 8u), y1); e16_st32(dst + (16u * k + 12u), y3);
            } else {
                E16_TR4(r[k], g[k], b[k], 0u, y0, y1, y2, y3);
                e16_st32(dst + 12u * k + 0u, y0); e16_st32(dst + 12u * k + 3u, y2);
                e16_st32(dst + 12u * k + 6u, y1); e16_st32(dst + 12u * k + 9u, y3);
            }
        }
        return;
    }
    {
        unsigned i;
        for (i = 0; i < n; i++) {
            uint8_t *q = dst + (size_t)i * (size_t)nch;
            unsigned sh = (i & 7u) * 8u;
            uint64_t rw = i < 8u ? r0 : r1, gw = i < 8u ? g0 : g1, bw = i < 8u ? b0 : b1;
            q[0] = (uint8_t)(rw >> sh); q[1] = (uint8_t)(gw >> sh); q[2] = (uint8_t)(bw >> sh);
            if (nch == 4) q[3] = (uint8_t)((i < 8u ? a0 : a1) >> sh);
        }
    }
}

static inline int e16_eq_prev16(const uint8_t *p, int nch, const uint8_t prev[4]) {
    if (nch == 4) {
        uint64_t pat = (uint64_t)e16_rd32(prev) | ((uint64_t)e16_rd32(prev) << 32);
        uint64_t acc = 0;
        acc |= e16_ld64(p) ^ pat; acc |= e16_ld64(p + 8) ^ pat; acc |= e16_ld64(p + 16) ^ pat; acc |= e16_ld64(p + 24) ^ pat;
        acc |= e16_ld64(p + 32) ^ pat; acc |= e16_ld64(p + 40) ^ pat; acc |= e16_ld64(p + 48) ^ pat; acc |= e16_ld64(p + 56) ^ pat;
        return acc == 0ull;
    }
    {
        uint64_t v = (uint64_t)prev[0] | ((uint64_t)prev[1] << 8) | ((uint64_t)prev[2] << 16);
        uint64_t p0 = v | (v << 24) | ((v & 0xffffull) << 48);
        uint64_t p1 = (v >> 16) | (v << 8) | (v << 32) | ((v & 0xffull) << 56);
        uint64_t p2 = (v >> 8) | (v << 16) | (v << 40);
        uint64_t acc = 0;
        acc |= e16_ld64(p) ^ p0; acc |= e16_ld64(p + 8) ^ p1; acc |= e16_ld64(p + 16) ^ p2;
        acc |= e16_ld64(p + 24) ^ p0; acc |= e16_ld64(p + 32) ^ p1; acc |= e16_ld64(p + 40) ^ p2;
        return acc == 0ull;
    }
}
static int e16_eq_prev_n(const uint8_t *p, unsigned n, int nch, const uint8_t prev[4]) {
    unsigned i;
    for (i = 0; i < n; i++) {
        const uint8_t *q = p + (size_t)i * (size_t)nch;
        if (q[0] != prev[0] || q[1] != prev[1] || q[2] != prev[2]) return 0;
        if (nch == 4 && q[3] != prev[3]) return 0;
    }
    return 1;
}
static inline int e16_eq_up16(const uint8_t *p, size_t rowbytes, int nch) {
    const uint8_t *u = p - rowbytes;
    uint64_t acc = 0;
    if (nch == 4) {
        acc |= e16_ld64(p) ^ e16_ld64(u); acc |= e16_ld64(p + 8) ^ e16_ld64(u + 8);
        acc |= e16_ld64(p + 16) ^ e16_ld64(u + 16); acc |= e16_ld64(p + 24) ^ e16_ld64(u + 24);
        acc |= e16_ld64(p + 32) ^ e16_ld64(u + 32); acc |= e16_ld64(p + 40) ^ e16_ld64(u + 40);
        acc |= e16_ld64(p + 48) ^ e16_ld64(u + 48); acc |= e16_ld64(p + 56) ^ e16_ld64(u + 56);
    } else {
        acc |= e16_ld64(p) ^ e16_ld64(u); acc |= e16_ld64(p + 8) ^ e16_ld64(u + 8);
        acc |= e16_ld64(p + 16) ^ e16_ld64(u + 16); acc |= e16_ld64(p + 24) ^ e16_ld64(u + 24);
        acc |= e16_ld64(p + 32) ^ e16_ld64(u + 32); acc |= e16_ld64(p + 40) ^ e16_ld64(u + 40);
    }
    return acc == 0ull;
}
static int e16_eq_up_n(const uint8_t *p, size_t rowbytes, unsigned n, int nch) {
    return memcmp(p, p - rowbytes, (size_t)n * (size_t)nch) == 0;
}
static uint8_t *e16_emit_run(uint8_t *dst, unsigned kind, unsigned cnt) {
    if (cnt < 63u) { *dst++ = (uint8_t)(kind | (cnt << 2)); }
    else { *dst++ = (uint8_t)(kind | (63u << 2)); *dst++ = (uint8_t)(cnt - 63u); }
    return dst;
}
static inline void e16_adv(uint32_t *x, uint32_t *y, uint32_t w, unsigned n) {
    *x += n; if (*x >= w) { *x = 0; (*y)++; }
}
static void e16_fill_prev(uint8_t *d, unsigned n, int nch, const uint8_t prev[4]) {
    unsigned i;
    if (nch == 4) {
        uint32_t v = e16_rd32(prev);
        uint64_t pat = (uint64_t)v | ((uint64_t)v << 32);
        if (n == 16u) {
            unsigned k; for (k = 0; k < 8u; k++) e16_st64(d + 8u * k, pat);
        } else {
            for (i = 0; i < n; i++) e16_st32(d + 4u * i, v);
        }
        return;
    }
    if (n == 16u) {
        uint64_t v = (uint64_t)prev[0] | ((uint64_t)prev[1] << 8) | ((uint64_t)prev[2] << 16);
        uint64_t p0 = v | (v << 24) | ((v & 0xffffull) << 48);
        uint64_t p1 = (v >> 16) | (v << 8) | (v << 32) | ((v & 0xffull) << 56);
        uint64_t p2 = (v >> 8) | (v << 16) | (v << 40);
        e16_st64(d, p0); e16_st64(d + 8, p1); e16_st64(d + 16, p2);
        e16_st64(d + 24, p0); e16_st64(d + 32, p1); e16_st64(d + 40, p2);
        return;
    }
    for (i = 0; i < n; i++) { d[3u * i] = prev[0]; d[3u * i + 1u] = prev[1]; d[3u * i + 2u] = prev[2]; }
}

#if EX16RGB_PALETTE
typedef struct { uint32_t col[4]; uint8_t code[16]; int nnew; } E16Pal;
static void e16_pal_scan(const uint8_t *p, unsigned n, int nch, const uint8_t prev[4], E16Pal *pl) {
    unsigned i; int k;
    memset(pl, 0, sizeof *pl);
    pl->col[0] = (nch == 4) ? e16_rd32(prev)
        : ((uint32_t)prev[0] | ((uint32_t)prev[1] << 8) | ((uint32_t)prev[2] << 16));
    for (i = 0; i < n; i++) {
        const uint8_t *q = p + (size_t)i * (size_t)nch;
        uint32_t v = (nch == 4) ? ((uint32_t)q[0] | ((uint32_t)q[1] << 8) | ((uint32_t)q[2] << 16) | ((uint32_t)q[3] << 24))
                                : ((uint32_t)q[0] | ((uint32_t)q[1] << 8) | ((uint32_t)q[2] << 16));
        if (v == pl->col[0]) { pl->code[i] = 0; continue; }
        for (k = 1; k <= pl->nnew; k++) if (pl->col[k] == v) break;
        if (k > pl->nnew) {
            if (pl->nnew >= 3) { pl->nnew = -1; return; }
            pl->nnew++; pl->col[pl->nnew] = v;
        }
        pl->code[i] = (uint8_t)k;
    }
}
static inline unsigned e16_pal_cost(const E16Pal *pl, int nch) {
    if (pl->nnew < 0) return 0xffffu;
    if (pl->nnew <= 1) return 1u + (unsigned)nch + 2u;
    return 1u + 3u * (unsigned)nch + 4u;
}
static uint8_t *e16_pal_emit(uint8_t *dst, const E16Pal *pl, int nch) {
    unsigned i, k;
    if (pl->nnew <= 1) {
        *dst++ = (uint8_t)(3u | (1u << 2));
        for (i = 0; i < (unsigned)nch; i++) *dst++ = (uint8_t)(pl->col[1] >> (8u * i));
        {
            uint32_t bm = 0;
            for (i = 0; i < 16u; i++) bm |= (uint32_t)(pl->code[i] & 1u) << i;
            e16_wr16(dst, bm & 0xffffu); dst += 2;
        }
        return dst;
    }
    *dst++ = (uint8_t)(3u | (2u << 2));
    for (k = 1; k <= 3u; k++) for (i = 0; i < (unsigned)nch; i++) *dst++ = (uint8_t)(pl->col[k] >> (8u * i));
    {
        uint32_t bm = 0;
        for (i = 0; i < 16u; i++) bm |= (uint32_t)(pl->code[i] & 3u) << (2u * i);
        e16_wr32(dst, bm); dst += 4;
    }
    return dst;
}
#endif

#if EX16RGB_B2
static int e16_b2_build(const uint8_t *p, unsigned n, int nch, const uint8_t start_prev[4],
                        const uint8_t cache_in[64][4], uint8_t cache_tmp[64][4], uint8_t *out) {
    uint8_t cur[4];
    unsigned i, len = 3u, mask = 0;
    memcpy(cur, start_prev, 4); if (nch == 3) cur[3] = 255;
    memcpy(cache_tmp, cache_in, 64u * 4u);
    out[0] = (uint8_t)(3u | (3u << 2));
    for (i = 0; i < n; i++) {
        const uint8_t *q = p + (size_t)i * (size_t)nch;
        uint8_t px[4];
        unsigned h;
        px[0] = q[0]; px[1] = q[1]; px[2] = q[2]; px[3] = (nch == 4) ? q[3] : 255;
        if (px[0] == cur[0] && px[1] == cur[1] && px[2] == cur[2] && px[3] == cur[3]) continue;
        mask |= 1u << i;
        E16_STAT(44);
        h = ((unsigned)px[0] * 3u + (unsigned)px[1] * 5u + (unsigned)px[2] * 7u + (unsigned)px[3] * 11u) & 63u;
        if (cache_tmp[h][0] == px[0] && cache_tmp[h][1] == px[1] && cache_tmp[h][2] == px[2] && cache_tmp[h][3] == px[3]) {
            out[len++] = (uint8_t)h;
            E16_STAT(39);
        } else {
            int dr = (int)px[0] - (int)cur[0], dg = (int)px[1] - (int)cur[1];
            int db = (int)px[2] - (int)cur[2], da = (int)px[3] - (int)cur[3];
            if (da == 0 && dr >= -2 && dr <= 1 && dg >= -2 && dg <= 1 && db >= -2 && db <= 1) {
                out[len++] = (uint8_t)(0x40u | ((dr + 2) << 4) | ((dg + 2) << 2) | (db + 2));
                E16_STAT(40);
            } else if (da == 0 && dg >= -32 && dg <= 31 && dr - dg >= -8 && dr - dg <= 7 && db - dg >= -8 && db - dg <= 7) {
                out[len++] = (uint8_t)(0x80u | (dg + 32));
                out[len++] = (uint8_t)(((dr - dg + 8) << 4) | (db - dg + 8));
                E16_STAT(41);
            } else if (da == 0) {
                out[len++] = 0xFEu; out[len++] = px[0]; out[len++] = px[1]; out[len++] = px[2];
                E16_STAT(42);
            } else {
                out[len++] = 0xFFu; out[len++] = px[0]; out[len++] = px[1]; out[len++] = px[2]; out[len++] = px[3];
                E16_STAT(43);
            }
        }
        memcpy(cur, px, 4);
        memcpy(cache_tmp[h], px, 4);
    }
    out[1] = (uint8_t)mask; out[2] = (uint8_t)(mask >> 8);
    { unsigned h = ((unsigned)cur[0] * 3u + (unsigned)cur[1] * 5u + (unsigned)cur[2] * 7u + (unsigned)cur[3] * 11u) & 63u;
      memcpy(cache_tmp[h], cur, 4); }
    return (int)len;
}
#endif

#if EX16RGB_B2 || EX16RGB_B2R
#define E16_CACHE_NOTE(cache_, px_) do { unsigned h_ = ((unsigned)(px_)[0] * 3u + (unsigned)(px_)[1] * 5u + (unsigned)(px_)[2] * 7u + (unsigned)(px_)[3] * 11u) & 63u; memcpy((cache_)[h_], (px_), 4); } while (0)
#else
#define E16_CACHE_NOTE(cache_, px_) ((void)0)
#endif

#ifndef EX16RGB_CACHE_ALL
#define EX16RGB_CACHE_ALL 0
#endif
#ifndef EX16RGB_CACHE_SUB0
#define EX16RGB_CACHE_SUB0 (EX16RGB_CACHE_ALL || EX16RGB_B2R)
#endif
#ifndef EX16RGB_CACHE_KIND0
#define EX16RGB_CACHE_KIND0 (EX16RGB_CACHE_ALL || EX16RGB_B2R)
#endif
#ifndef EX16RGB_CACHE_PAL
#define EX16RGB_CACHE_PAL (EX16RGB_CACHE_ALL || EX16RGB_B2R)
#endif

#if EX16RGB_B2 || EX16RGB_B2R
static inline void e16_cache_group_fn(uint8_t cache[64][4], const uint8_t *p, unsigned n, int nch) {
    unsigned i; uint8_t t4[4];
    for (i = 0; i < n; i++) {
        const uint8_t *q = p + (size_t)i * (size_t)nch;
        t4[0] = q[0]; t4[1] = q[1]; t4[2] = q[2]; t4[3] = (nch == 4) ? q[3] : 255;
        E16_CACHE_NOTE(cache, t4);
    }
}
#else
#endif
#if (EX16RGB_B2 || EX16RGB_B2R) && EX16RGB_CACHE_SUB0
#define E16_CACHE_GROUP_SUB0(cache_, p_, n_, nch_) e16_cache_group_fn((cache_), (p_), (n_), (nch_))
#define E16_CACHE_GROUP_DEC_SUB0(cache_, p_, n_, nch_) e16_cache_group_fn((cache_), (p_), (n_), (nch_))
#else
#define E16_CACHE_GROUP_SUB0(cache_, p_, n_, nch_) ((void)0)
#define E16_CACHE_GROUP_DEC_SUB0(cache_, p_, n_, nch_) ((void)0)
#endif
#if (EX16RGB_B2 || EX16RGB_B2R) && EX16RGB_CACHE_KIND0
#define E16_CACHE_GROUP_KIND0(cache_, p_, n_, nch_) e16_cache_group_fn((cache_), (p_), (n_), (nch_))
#define E16_CACHE_GROUP_DEC_KIND0(cache_, p_, n_, nch_) e16_cache_group_fn((cache_), (p_), (n_), (nch_))
#else
#define E16_CACHE_GROUP_KIND0(cache_, p_, n_, nch_) ((void)0)
#define E16_CACHE_GROUP_DEC_KIND0(cache_, p_, n_, nch_) ((void)0)
#endif
#if (EX16RGB_B2 || EX16RGB_B2R) && EX16RGB_CACHE_PAL
#define E16_CACHE_GROUP_PAL(cache_, p_, n_, nch_) e16_cache_group_fn((cache_), (p_), (n_), (nch_))
#define E16_CACHE_GROUP_DEC_PAL(cache_, p_, n_, nch_) e16_cache_group_fn((cache_), (p_), (n_), (nch_))
#else
#define E16_CACHE_GROUP_PAL(cache_, p_, n_, nch_) ((void)0)
#define E16_CACHE_GROUP_DEC_PAL(cache_, p_, n_, nch_) ((void)0)
#endif

#if EX16RGB_B2R
/* Byte-aligned QOI-style pixel op stream for one macro group (no framing).
 * *run_io carries a pending RUN across groups; flush it when the region closes. */
static int e16_qoi_build(const uint8_t *p, unsigned n, int nch, const uint8_t start_prev[4],
                         const uint8_t cache_in[64][4], uint8_t cache_tmp[64][4], uint8_t *out,
                         unsigned *run_io) {
    uint8_t cur[4];
    unsigned i, len = 0, run = *run_io, h;
    memcpy(cur, start_prev, 4); if (nch == 3) cur[3] = 255;
    memcpy(cache_tmp, cache_in, 64u * 4u);
    for (i = 0; i < n; i++) {
        const uint8_t *q = p + (size_t)i * (size_t)nch;
        uint8_t px[4];
        px[0] = q[0]; px[1] = q[1]; px[2] = q[2]; px[3] = (nch == 4) ? q[3] : 255;
        if (px[0] == cur[0] && px[1] == cur[1] && px[2] == cur[2] && px[3] == cur[3]) {
            run++;
            if (run == 60u) {
                out[len++] = (uint8_t)(0xc0u | (run - 1u));
                h = ((unsigned)cur[0] * 3u + (unsigned)cur[1] * 5u + (unsigned)cur[2] * 7u + (unsigned)cur[3] * 11u) & 63u;
                memcpy(cache_tmp[h], cur, 4);
                run = 0;
            }
            continue;
        }
        if (run > 0u) {
            out[len++] = (uint8_t)(0xc0u | (run - 1u));
            h = ((unsigned)cur[0] * 3u + (unsigned)cur[1] * 5u + (unsigned)cur[2] * 7u + (unsigned)cur[3] * 11u) & 63u;
            memcpy(cache_tmp[h], cur, 4);
            run = 0;
        }
        h = ((unsigned)px[0] * 3u + (unsigned)px[1] * 5u + (unsigned)px[2] * 7u + (unsigned)px[3] * 11u) & 63u;
        if (cache_tmp[h][0] == px[0] && cache_tmp[h][1] == px[1] && cache_tmp[h][2] == px[2] && cache_tmp[h][3] == px[3]) {
            out[len++] = (uint8_t)h;
        } else {
            int dr = (int)px[0] - (int)cur[0], dg = (int)px[1] - (int)cur[1];
            int db = (int)px[2] - (int)cur[2], da = (int)px[3] - (int)cur[3];
            if (da == 0) {
                if (dr >= -2 && dr <= 1 && dg >= -2 && dg <= 1 && db >= -2 && db <= 1) {
                    out[len++] = (uint8_t)(0x40u | ((dr + 2) << 4) | ((dg + 2) << 2) | (db + 2));
                } else if (dg >= -32 && dg <= 31 && dr - dg >= -8 && dr - dg <= 7 && db - dg >= -8 && db - dg <= 7) {
                    out[len++] = (uint8_t)(0x80u | (dg + 32));
                    out[len++] = (uint8_t)(((dr - dg + 8) << 4) | (db - dg + 8));
                } else {
                    out[len++] = 0xFEu; out[len++] = px[0]; out[len++] = px[1]; out[len++] = px[2];
                }
            } else {
                out[len++] = 0xFFu; out[len++] = px[0]; out[len++] = px[1]; out[len++] = px[2]; out[len++] = px[3];
            }
            memcpy(cache_tmp[h], px, 4);
        }
        memcpy(cur, px, 4);
    }
    *run_io = run;
    return (int)len;
}
#endif

static int ex16rgb_encode(const uint8_t *px, uint32_t w, uint32_t h, int nch, uint8_t **out, size_t *out_size) {
    uint64_t groups, raw_n, cap;
    uint8_t *buf, *dst;
    uint32_t gpr, x = 0, y = 0;
    uint8_t prev[4] = {0, 0, 0, 255};
    size_t rowbytes;
#if EX16RGB_B2 || EX16RGB_B2R
    uint8_t cache[64][4];
    memset(cache, 0, sizeof cache);
#endif
    if (!px || !out || !out_size || w == 0u || h == 0u || (nch != 3 && nch != 4)) return EX16_ERR_ARG;
    if ((uint64_t)w > 0x7fffffffu || (uint64_t)h > 0x7fffffffu) return EX16_ERR_ARG;
    raw_n = (uint64_t)w * (uint64_t)h * (uint64_t)nch;
    if (raw_n > (uint64_t)(size_t)-1 - 128ull) return EX16_ERR_ARG;
    gpr = (w + 15u) >> 4;
    groups = (uint64_t)gpr * (uint64_t)h;
    cap = 13ull + groups * (nch == 3 ? 50ull : 68ull) + 64ull;
    if (cap > (uint64_t)(size_t)-1) return EX16_ERR_ARG;
    buf = (uint8_t *)malloc((size_t)cap);
    if (!buf) return EX16_ERR_ALLOC;
    memcpy(buf, "EX16", 4); buf[4] = (uint8_t)nch; e16_wr32(buf + 5, w); e16_wr32(buf + 9, h);
    dst = buf + 13;
    rowbytes = (size_t)w * (size_t)nch;
#if EX16RGB_B2R
    { int rq_open = 0; unsigned rq_count = 0, rq_run = 0; uint8_t *rq_count_pos = 0;
#define E16_RQ_CLOSE() do { if (rq_open) { \
        if (rq_run > 0u) { *dst++ = (uint8_t)(0xc0u | (rq_run - 1u)); E16_CACHE_NOTE(cache, prev); rq_run = 0; } \
        *rq_count_pos = (uint8_t)rq_count; rq_open = 0; rq_count = 0; } } while (0)
#else
#define E16_RQ_CLOSE() ((void)0)
#endif
    while (y < h) {
        unsigned n = (w - x < 16u) ? (w - x) : 16u;
        const uint8_t *p = px + ((size_t)y * (size_t)w + (size_t)x) * (size_t)nch;
        int leftz = (n == 16u) ? e16_eq_prev16(p, nch, prev) : e16_eq_prev_n(p, n, nch, prev);
        int skip_up = 0;
        if (leftz) {
#if EX16RGB_B2R
            if (rq_open) {
                unsigned span_g = 1, span_px = n;
                uint32_t cx = x, cy = y;
                e16_adv(&cx, &cy, w, n);
                while (rq_count + span_g < 255u && cy < h) {
                    unsigned nn = (w - cx < 16u) ? (w - cx) : 16u;
                    const uint8_t *q = px + ((size_t)cy * (size_t)w + (size_t)cx) * (size_t)nch;
                    int ok;
                    if (span_px + nn > 65536u - rq_run) break;
                    ok = (nn == 16u) ? e16_eq_prev16(q, nch, prev) : e16_eq_prev_n(q, nn, nch, prev);
                    if (!ok) break;
                    span_g++; span_px += nn; e16_adv(&cx, &cy, w, nn);
                }
                if (rq_run + span_px > 180u) {
                    unsigned total = rq_run + span_px - 1u;
                    *dst++ = 0xfdu;
                    *dst++ = (uint8_t)(total & 0xffu);
                    *dst++ = (uint8_t)((total >> 8) & 0xffu);
                    E16_CACHE_NOTE(cache, prev);
                    rq_run = 0;
                    rq_count += span_g;
                    E16_STAT(5); E16_STAT_ADD(7u, span_g);
                    x = cx; y = cy;
                    if (rq_count == 255u) E16_RQ_CLOSE();
                    continue;
                }
                skip_up = 1; /* short flat span: encode by region RUN ops in the mixed path */
            } else {
#endif
            E16_RQ_CLOSE();
            unsigned cnt = 1; uint32_t cx = x, cy = y;
            e16_adv(&cx, &cy, w, n);
            while (cnt < 318u && cy < h) {
                unsigned nn = (w - cx < 16u) ? (w - cx) : 16u;
                const uint8_t *q = px + ((size_t)cy * (size_t)w + (size_t)cx) * (size_t)nch;
                int ok = (nn == 16u) ? e16_eq_prev16(q, nch, prev) : e16_eq_prev_n(q, nn, nch, prev);
                if (!ok) break;
                cnt++; e16_adv(&cx, &cy, w, nn);
            }
            { uint8_t *rb = dst; dst = e16_emit_run(dst, 1u, cnt);
              E16_STAT(5); E16_STAT_ADD(7u, cnt); E16_STAT_ADD(31u, dst - rb); }
            E16_CACHE_NOTE(cache, prev);
            x = cx; y = cy; continue;
#if EX16RGB_B2R
            }
#endif
        }
        if (!skip_up && y > 0u) {
            int upz = (n == 16u) ? e16_eq_up16(p, rowbytes, nch) : e16_eq_up_n(p, rowbytes, n, nch);
            if (upz) {
#if EX16RGB_B2R
                if (rq_open) {
                    unsigned span_g = 1, span_px = n;
                    uint32_t cx = x, cy = y;
                    const uint8_t *lp = p + (size_t)(n - 1u) * (size_t)nch;
                    e16_adv(&cx, &cy, w, n);
                    while (rq_count + span_g < 255u && cy < h) {
                        unsigned nn = (w - cx < 16u) ? (w - cx) : 16u;
                        const uint8_t *q = px + ((size_t)cy * (size_t)w + (size_t)cx) * (size_t)nch;
                        int ok;
                        if (span_px + nn > 65536u) break;
                        ok = (nn == 16u) ? e16_eq_up16(q, rowbytes, nch) : e16_eq_up_n(q, rowbytes, nn, nch);
                        if (!ok) break;
                        lp = q + (size_t)(nn - 1u) * (size_t)nch;
                        span_g++; span_px += nn; e16_adv(&cx, &cy, w, nn);
                    }
                    if (rq_run > 0u) {
                        *dst++ = (uint8_t)(0xc0u | (rq_run - 1u));
                        E16_CACHE_NOTE(cache, prev);
                        rq_run = 0;
                    }
                    {
                        unsigned cnt = span_px - 1u;
                        *dst++ = 0xfcu;
                        *dst++ = (uint8_t)(cnt & 0xffu);
                        *dst++ = (uint8_t)((cnt >> 8) & 0xffu);
                    }
                    memcpy(prev, lp, (size_t)nch); if (nch == 3) prev[3] = 255;
                    E16_CACHE_NOTE(cache, prev);
                    rq_count += span_g;
                    E16_STAT(6); E16_STAT_ADD(8u, span_g);
                    x = cx; y = cy;
                    if (rq_count == 255u) E16_RQ_CLOSE();
                    continue;
                }
#endif
                E16_RQ_CLOSE();
                unsigned cnt = 1; uint32_t cx = x, cy = y;
                const uint8_t *lp = p + (size_t)(n - 1u) * (size_t)nch;
                e16_adv(&cx, &cy, w, n);
                while (cnt < 318u && cy < h) {
                    unsigned nn = (w - cx < 16u) ? (w - cx) : 16u;
                    const uint8_t *q = px + ((size_t)cy * (size_t)w + (size_t)cx) * (size_t)nch;
                    int ok = (nn == 16u) ? e16_eq_up16(q, rowbytes, nch) : e16_eq_up_n(q, rowbytes, nn, nch);
                    if (!ok) break;
                    lp = q + (size_t)(nn - 1u) * (size_t)nch;
                    cnt++; e16_adv(&cx, &cy, w, nn);
                }
                { uint8_t *rb = dst; dst = e16_emit_run(dst, 2u, cnt);
                  E16_STAT(6); E16_STAT_ADD(8u, cnt); E16_STAT_ADD(32u, dst - rb); }
                memcpy(prev, lp, (size_t)nch); if (nch == 3) prev[3] = 255;
                E16_CACHE_NOTE(cache, prev);
                x = cx; y = cy; continue;
            }
        }
        {
            uint8_t *start_dst = dst;
            uint64_t w0[4], w1[4], up0[4], up1[4], dl0[4], dl1[4], du0[4], du1[4];
            E16Plan pl[4];
            unsigned chunks = (n + 7u) >> 3;
            unsigned estl = 0, estu = 0, pt[3];
            unsigned prev_a = prev[3];
            int alpha_const = 1, hasup = (y > 0u) && EX16RGB_UP;
            int pred, apred, c;
            unsigned base_cost;
            const uint8_t *up_p = hasup ? (px + ((size_t)(y - 1u) * (size_t)w + (size_t)x) * (size_t)nch) : 0;
            e16_extract(p, px + raw_n, n, nch, w0, w1);
            if (nch == 4) {
                uint64_t a0 = w0[3] & e16_lomask(n), a1 = w1[3] & e16_himask(n);
                uint64_t pa = (uint64_t)prev_a * E16_ONE;
                alpha_const = ((a0 ^ pa) == 0ull && (a1 ^ pa) == 0ull);
            }
            e16_fwd(w0, w1);
            if (hasup) {
                e16_extract(up_p, px + raw_n, n, nch, up0, up1);
                e16_fwd(up0, up1);
                for (c = 0; c < nch; c++) e16_up_res(w0[c], w1[c], up0[c], up1[c], n, &du0[c], &du1[c]);
            }
#if EX16RGB_TRANSFORM
            pt[0] = (unsigned)((prev[0] - prev[1]) & 255); pt[1] = prev[1]; pt[2] = (unsigned)((prev[2] - prev[1]) & 255);
#else
            pt[0] = prev[0]; pt[1] = prev[1]; pt[2] = prev[2];
#endif
            for (c = 0; c < 3; c++) e16_left_res(w0[c], w1[c], pt[c], n, &dl0[c], &dl1[c]);
            if (nch == 4) e16_left_res(w0[3], w1[3], prev_a, n, &dl0[3], &dl1[3]);
            for (c = 0; c < 3; c++) {
                estl += e16_est(dl0[c], dl1[c], chunks);
                if (hasup) estu += e16_est(du0[c], du1[c], chunks);
            }
            pred = (hasup && estu < estl) ? 1 : 0;
            {
                unsigned estal = e16_est(dl0[3], dl1[3], chunks);
                unsigned estau = hasup ? e16_est(du0[3], du1[3], chunks) : 0u;
                apred = (hasup && estau < estal) ? 1 : 0;
            }
            for (c = 0; c < 3; c++) {
                e16_plan(&pl[c], pred ? du0[c] : dl0[c], pred ? du1[c] : dl1[c], n);
            }
            if (nch == 4 && !alpha_const) {
                e16_plan(&pl[3], apred ? du0[3] : dl0[3], apred ? du1[3] : dl1[3], n);
                base_cost = 4u + pl[0].cost + pl[1].cost + pl[2].cost + pl[3].cost;
            } else {
                base_cost = 2u + pl[0].cost + pl[1].cost + pl[2].cost;
            }
            {
                int mode = 0;
                unsigned best_cost = base_cost;
                unsigned gate = (nch == 3) ? EX16RGB_PAL_GATE_RGB : EX16RGB_PAL_GATE_RGBA;
#if EX16RGB_PALETTE
                E16Pal pal;
#endif
#if EX16RGB_B2
                uint8_t b2buf[96], b2cache[64][4];
                int b2len = 0;
#endif
#if EX16RGB_B2R
                uint8_t rqbuf[96], rqcache[64][4];
                int rqlen = 0; unsigned rqrun_next = 0;
#endif
                (void)mode; (void)best_cost; (void)gate;
                if (base_cost > gate) {
#if EX16RGB_PALETTE
                    unsigned pc;
                    E16_STAT(35);
                    e16_pal_scan(p, n, nch, prev, &pal);
                    pc = e16_pal_cost(&pal, nch);
                    if (pc < best_cost) { best_cost = pc; mode = (pal.nnew <= 1) ? 1 : 2; }
#endif
#if EX16RGB_B2
                    b2len = e16_b2_build(p, n, nch, prev, (const uint8_t (*)[4])cache, b2cache, b2buf);
                    if ((unsigned)b2len < best_cost) { best_cost = (unsigned)b2len; mode = 3; }
#endif
                } else {
                    E16_STAT(36);
                }
#if EX16RGB_B2R
                rqrun_next = rq_open ? rq_run : 0u;
                rqlen = e16_qoi_build(p, n, nch, prev, (const uint8_t (*)[4])cache, rqcache, rqbuf, &rqrun_next);
                {
                    unsigned rqc = (unsigned)rqlen + (rq_open ? 0u : 2u);
                    unsigned limit = best_cost + 2u;
                    if (rqc <= limit) { best_cost = rqc; mode = 4; }
                }
#if EX16RGB_FORCE_R
                mode = 4;
#endif
#endif
#if EX16RGB_B2R
                if (mode == 4) {
                    if (!rq_open) {
                        *dst++ = (uint8_t)(3u | (4u << 2));
                        rq_count_pos = dst; *dst++ = 0;
                        rq_open = 1; rq_count = 0; rq_run = 0;
                    }
                    memcpy(dst, rqbuf, (size_t)rqlen);
                    dst += rqlen;
                    rq_count++;
                    rq_run = rqrun_next;
                    memcpy(cache, rqcache, sizeof cache);
                    E16_STAT(46); E16_STAT_ADD(47u, rqlen);
                    memcpy(prev, p + (size_t)(n - 1u) * (size_t)nch, (size_t)nch);
                    if (nch == 3) prev[3] = 255;
                    x += n; if (x >= w) { x = 0; y++; }
                    if (rq_count == 255u) E16_RQ_CLOSE();
                    continue;
                }
                E16_RQ_CLOSE();
#endif
#if EX16RGB_PALETTE
                if (mode == 1 || mode == 2) {
                    dst = e16_pal_emit(dst, &pal, nch);
                    E16_STAT(mode == 1 ? 3u : 4u); E16_STAT_ADD(mode == 1 ? 29u : 30u, dst - start_dst);
                    memcpy(prev, p + (size_t)(n - 1u) * (size_t)nch, (size_t)nch);
                    if (nch == 3) prev[3] = 255;
                    E16_CACHE_NOTE(cache, prev);
                    E16_CACHE_GROUP_PAL(cache, p, n, nch);
                    x += n; if (x >= w) { x = 0; y++; }
                    continue;
                }
#endif
#if EX16RGB_B2
                if (mode == 3) {
                    memcpy(cache, b2cache, sizeof cache);
                    memcpy(dst, b2buf, (size_t)b2len);
                    dst += b2len;
                    E16_STAT(37); E16_STAT_ADD(38u, dst - start_dst);
                    memcpy(prev, p + (size_t)(n - 1u) * (size_t)nch, (size_t)nch);
                    if (nch == 3) prev[3] = 255;
                    E16_CACHE_NOTE(cache, prev);
                    x += n; if (x >= w) { x = 0; y++; }
                    continue;
                }
#endif
            }
            if (nch == 3 || alpha_const) {
                uint16_t hh = (uint16_t)((pred << 2) | ((unsigned)pl[0].tag << 3) | ((unsigned)pl[1].tag << 7) | ((unsigned)pl[2].tag << 11));
                e16_wr16(dst, hh); dst += 2;
            } else {
                unsigned h24 = (unsigned)pred | ((unsigned)pl[0].tag << 1) | ((unsigned)pl[1].tag << 5) | ((unsigned)pl[2].tag << 9)
                                | ((unsigned)apred << 13) | ((unsigned)pl[3].tag << 14);
                *dst++ = 3u; e16_wr24(dst, h24); dst += 3;
            }
            dst = e16_emit_block(dst, &pl[0], n);
            dst = e16_emit_block(dst, &pl[1], n);
            dst = e16_emit_block(dst, &pl[2], n);
            if (nch == 4 && !alpha_const) dst = e16_emit_block(dst, &pl[3], n);
            if (nch == 3) { E16_STAT(0); E16_STAT_ADD(26u, dst - start_dst); }
            else if (alpha_const) { E16_STAT(1); E16_STAT_ADD(27u, dst - start_dst); }
            else { E16_STAT(2); E16_STAT_ADD(28u, dst - start_dst); }
            memcpy(prev, p + (size_t)(n - 1u) * (size_t)nch, (size_t)nch);
            if (nch == 3) prev[3] = 255;
            E16_CACHE_NOTE(cache, prev);
            if (nch == 4 && !alpha_const) E16_CACHE_GROUP_SUB0(cache, p, n, nch);
            else E16_CACHE_GROUP_KIND0(cache, p, n, nch);
            x += n; if (x >= w) { x = 0; y++; }
        }
    }
#if EX16RGB_B2R
    E16_RQ_CLOSE();
    }
#endif
    *out = buf;
    *out_size = (size_t)(dst - buf);
    return EX16_OK;
}

typedef struct { const uint8_t *p; const uint8_t *end; } E16Rd;
static int e16_get_block(E16Rd *r, uint64_t *dlo, uint64_t *dhi, unsigned n, unsigned tag) {
    uint64_t lo = 0, hi = 0;
    if (tag == 0u) { *dlo = 0; *dhi = 0; return 1; }
    if (tag <= 8u) {
        unsigned w = tag, chunks = (n + 7u) >> 3;
        uint64_t c0 = 0, c1 = 0, u0;
        if ((size_t)(r->end - r->p) >= (size_t)w + 8u) {
            c0 = e16_ld64(r->p);
            if (chunks == 2u) c1 = e16_ld64(r->p + w);
            r->p += w * chunks;
        } else {
            unsigned i;
            if ((size_t)(r->end - r->p) < (size_t)w * (size_t)chunks) return 0;
            for (i = 0; i < w; i++) c0 |= (uint64_t)r->p[i] << (8u * i);
            if (chunks == 2u) for (i = 0; i < w; i++) c1 |= (uint64_t)r->p[w + i] << (8u * i);
            r->p += w * chunks;
        }
        {
            uint64_t C = e16_cvec[w];
            u0 = e16_exp8(c0, w);
            lo = e16_badd(u0, C) ^ E16_HI;
            if (chunks == 2u) {
                uint64_t u1 = e16_exp8(c1, w);
                hi = e16_badd(u1, C) ^ E16_HI;
            }
        }
        *dlo = lo; *dhi = hi; return 1;
    }
    if (tag == 9u) {
        uint64_t v;
        if (r->p >= r->end) return 0;
        v = (uint64_t)(*r->p++) * E16_ONE;
        *dlo = v; *dhi = v; return 1;
    }
    if (tag == 10u) {
        unsigned b, pos; uint8_t d;
        if (r->p >= r->end) return 0;
        b = *r->p++; pos = b >> 4; d = (uint8_t)(((b & 15u) - 8u) & 0xffu);
        if (pos >= n) return 0;
        if (pos < 8u) lo = (uint64_t)d << (8u * pos); else hi = (uint64_t)d << (8u * (pos - 8u));
        *dlo = lo; *dhi = hi; return 1;
    }
    if (tag == 11u || tag == 12u) {
        unsigned m, c, mm, k;
        if (r->end - r->p < 2) return 0;
        m = e16_rd16(r->p); r->p += 2;
        if (n < 16u && (m >> n) != 0u) return 0;
        c = 0; { unsigned t = m; while (t) { t &= t - 1u; c++; } }
        if (tag == 11u) {
            unsigned bytes = (c + 1u) >> 1;
            if (r->end - r->p < (ptrdiff_t)bytes) return 0;
            mm = m; k = 0;
            while (mm) {
                unsigned pos = E16_CTZ(mm); uint8_t d;
                mm &= mm - 1u;
                d = (uint8_t)((((r->p[k >> 1] >> (4u * (k & 1u))) & 15u) - 8u) & 0xffu);
                if (pos < 8u) lo |= (uint64_t)d << (8u * pos); else hi |= (uint64_t)d << (8u * (pos - 8u));
                k++;
            }
            r->p += bytes;
        } else {
            if (r->end - r->p < (ptrdiff_t)c) return 0;
            mm = m; k = 0;
            while (mm) {
                unsigned pos = E16_CTZ(mm); uint8_t d;
                mm &= mm - 1u; d = r->p[k++];
                if (pos < 8u) lo |= (uint64_t)d << (8u * pos); else hi |= (uint64_t)d << (8u * (pos - 8u));
            }
            r->p += c;
        }
        *dlo = lo; *dhi = hi; return 1;
    }
    if (tag == 13u || tag == 14u) {
        unsigned k = (tag == 13u) ? 2u : 4u, bytes = (tag == 13u) ? 4u : 8u;
        uint64_t v, c0, c1, u0, u1, C, e0, e1;
        unsigned m, mm;
        if (r->end - r->p < (ptrdiff_t)bytes) return 0;
        if (tag == 13u) {
            v = (uint64_t)e16_rd32(r->p); c0 = v & 0xffffu; c1 = v >> 16;
        } else {
            v = e16_ld64(r->p); c0 = v & 0xffffffffull; c1 = v >> 32;
        }
        r->p += bytes;
        u0 = e16_exp8(c0, k); u1 = e16_exp8(c1, k);
        C = e16_cvec[k];
        lo = e16_badd(u0, C) ^ E16_HI;
        hi = e16_badd(u1, C) ^ E16_HI;
        e0 = e16_esc_msb(u0, k); e1 = e16_esc_msb(u1, k);
        m = e16_compact_msb(e0) | (e16_compact_msb(e1) << 8);
        if (n < 16u && (m >> n) != 0u) return 0;
        mm = m;
        while (mm) {
            unsigned pos = E16_CTZ(mm); uint8_t d;
            mm &= mm - 1u;
            if (r->p >= r->end) return 0;
            d = *r->p++;
            if (pos < 8u) lo = (lo & ~(0xffull << (8u * pos))) | ((uint64_t)d << (8u * pos));
            else hi = (hi & ~(0xffull << (8u * (pos - 8u)))) | ((uint64_t)d << (8u * (pos - 8u)));
        }
        *dlo = lo; *dhi = hi; return 1;
    }
    return 0;
}

static int ex16rgb_decode(const uint8_t *in, size_t in_size, uint32_t *out_w, uint32_t *out_h, int *out_nch, uint8_t **out, size_t *out_size) {
    uint32_t w, h, gpr, x = 0, y = 0;
    int nch;
    uint64_t raw_n;
    uint8_t *pix;
    E16Rd r;
    uint8_t prev[4] = {0, 0, 0, 255};
#if EX16RGB_B2 || EX16RGB_B2R
    uint8_t cache[64][4];
    memset(cache, 0, sizeof cache);
#endif
    if (!in || !out || !out_size || in_size < 13u) return EX16_ERR_HEADER;
    if (memcmp(in, "EX16", 4) != 0) return EX16_ERR_HEADER;
    nch = in[4];
    if (nch != 3 && nch != 4) return EX16_ERR_HEADER;
    w = e16_rd32(in + 5); h = e16_rd32(in + 9);
    if (w == 0u || h == 0u || w > 0x7fffffffu || h > 0x7fffffffu) return EX16_ERR_HEADER;
    raw_n = (uint64_t)w * (uint64_t)h * (uint64_t)nch;
    if (raw_n > (uint64_t)(size_t)-1 - 64ull) return EX16_ERR_HEADER;
    pix = (uint8_t *)malloc((size_t)raw_n + 32u);
    if (!pix) return EX16_ERR_ALLOC;
    r.p = in + 13; r.end = in + in_size;
    gpr = (w + 15u) >> 4;
    while (y < h) {
        unsigned n = (w - x < 16u) ? (w - x) : 16u;
        unsigned b0, kind;
        if (r.p >= r.end) goto fail;
        b0 = *r.p++; kind = b0 & 3u;
        if (kind == 1u || kind == 2u) {
            unsigned c6 = b0 >> 2, cnt;
            if (c6 == 0u) goto fail;
            if (c6 == 63u) { if (r.p >= r.end) goto fail; cnt = 63u + (unsigned)*r.p++; }
            else cnt = c6;
            if (kind == 2u && y == 0u) goto fail;
            {
                uint64_t rem = (uint64_t)(gpr - (x >> 4)) + (uint64_t)(h - 1u - y) * (uint64_t)gpr;
                if ((uint64_t)cnt > rem) goto fail;
            }
            while (cnt--) {
                unsigned nn = (w - x < 16u) ? (w - x) : 16u;
                uint8_t *d = pix + ((size_t)y * (size_t)w + (size_t)x) * (size_t)nch;
                if (kind == 1u) {
                    e16_fill_prev(d, nn, nch, prev);
                } else {
                    if (y == 0u) goto fail;
                    memcpy(d, d - (size_t)w * (size_t)nch, (size_t)nn * (size_t)nch);
                    memcpy(prev, d + (size_t)(nn - 1u) * (size_t)nch, (size_t)nch);
                }
                x += nn; if (x >= w) { x = 0; y++; }
            }
            E16_CACHE_NOTE(cache, prev);
            continue;
        }
        if (kind == 3u) {
            unsigned sub = b0 >> 2;
            if (sub == 1u || sub == 2u) {
                unsigned nnew = (sub == 1u) ? 1u : 3u;
                unsigned i, j, base_len = (sub == 1u) ? 2u : 4u;
                uint8_t pal[4][4];
                uint32_t bits = 0;
                if (r.end - r.p < (ptrdiff_t)(nnew * (unsigned)nch + base_len)) goto fail;
                memcpy(pal[0], prev, (size_t)nch); if (nch == 3) pal[0][3] = 255;
                for (j = 1; j <= nnew; j++) {
                    for (i = 0; i < (unsigned)nch; i++) pal[j][i] = *r.p++;
                    if (nch == 3) pal[j][3] = 255;
                }
                if (sub == 1u) {
                    bits = e16_rd16(r.p); r.p += 2;
                    if (n < 16u && (bits >> n) != 0u) goto fail;
                } else {
                    bits = e16_rd32(r.p); r.p += 4;
                    if (n < 16u && (bits >> (2u * n)) != 0u) goto fail;
                }
                for (i = 0; i < n; i++) {
                    unsigned code = (sub == 1u) ? ((bits >> i) & 1u) : ((bits >> (2u * i)) & 3u);
                    uint8_t *d = pix + ((size_t)y * (size_t)w + (size_t)x + i) * (size_t)nch;
                    memcpy(d, pal[code], (size_t)nch);
                }
                memcpy(prev, pix + ((size_t)y * (size_t)w + (size_t)x + n - 1u) * (size_t)nch, (size_t)nch);
                if (nch == 3) prev[3] = 255;
                E16_CACHE_NOTE(cache, prev);
                E16_CACHE_GROUP_DEC_PAL(cache, pix + ((size_t)y * (size_t)w + (size_t)x) * (size_t)nch, n, nch);
                x += n; if (x >= w) { x = 0; y++; }
                continue;
            }
            if (sub == 0u) {
                unsigned h24, pred, t0, t1, t2, apred, atag, c;
                unsigned pt[3];
                uint64_t up0[4], up1[4], cw0[4], cw1[4], d0, d1;
                if (nch != 4) goto fail;
                if (r.end - r.p < 3) goto fail;
                h24 = e16_rd24(r.p); r.p += 3;
                if (h24 >> 18) goto fail;
                pred = h24 & 1u; t0 = (h24 >> 1) & 15u; t1 = (h24 >> 5) & 15u; t2 = (h24 >> 9) & 15u;
                apred = (h24 >> 13) & 1u; atag = (h24 >> 14) & 15u;
                if ((pred && y == 0u) || (apred && y == 0u)) goto fail;
                if (pred || apred) {
                    const uint8_t *up = pix + ((size_t)(y - 1u) * (size_t)w + (size_t)x) * (size_t)nch;
                    e16_extract(up, pix + raw_n + 32u, n, nch, up0, up1);
                    e16_fwd(up0, up1);
                }
#if EX16RGB_TRANSFORM
                pt[0] = (unsigned)((prev[0] - prev[1]) & 255); pt[1] = prev[1]; pt[2] = (unsigned)((prev[2] - prev[1]) & 255);
#else
                pt[0] = prev[0]; pt[1] = prev[1]; pt[2] = prev[2];
#endif
                {
                    unsigned tags[3]; tags[0] = t0; tags[1] = t1; tags[2] = t2;
                    for (c = 0; c < 3; c++) {
                        if (!e16_get_block(&r, &d0, &d1, n, tags[c])) goto fail;
                        if (pred) e16_recon_up(d0, d1, up0[c], up1[c], &cw0[c], &cw1[c]);
                        else e16_recon_left(d0, d1, pt[c], &cw0[c], &cw1[c]);
                    }
                    if (!e16_get_block(&r, &d0, &d1, n, atag)) goto fail;
                    if (apred) e16_recon_up(d0, d1, up0[3], up1[3], &cw0[3], &cw1[3]);
                    else e16_recon_left(d0, d1, prev[3], &cw0[3], &cw1[3]);
                }
                e16_store_group(pix + ((size_t)y * (size_t)w + (size_t)x) * (size_t)nch, cw0, cw1, n, nch);
                memcpy(prev, pix + ((size_t)y * (size_t)w + (size_t)x + n - 1u) * (size_t)nch, (size_t)nch);
                E16_CACHE_NOTE(cache, prev);
                E16_CACHE_GROUP_DEC_SUB0(cache, pix + ((size_t)y * (size_t)w + (size_t)x) * (size_t)nch, n, nch);
                x += n; if (x >= w) { x = 0; y++; }
                continue;
            }
            if (sub == 3u) {
#if EX16RGB_B2
                unsigned mask, i;
                uint8_t cur[4];
                if (r.end - r.p < 2) goto fail;
                mask = e16_rd16(r.p); r.p += 2;
                if (n < 16u && (mask >> n) != 0u) goto fail;
                memcpy(cur, prev, 4); if (nch == 3) cur[3] = 255;
                for (i = 0; i < n; i++) {
                    uint8_t px[4];
                    if ((mask >> i) & 1u) {
                        unsigned code;
                        if (r.p >= r.end) goto fail;
                        code = *r.p++;
                        if (code < 0x40u) {
                            memcpy(px, cache[code & 63u], 4);
                        } else if (code < 0x80u) {
                            int dr = (int)((code >> 4) & 3u) - 2, dg = (int)((code >> 2) & 3u) - 2;
                            int db = (int)(code & 3u) - 2;
                            px[0] = (uint8_t)(cur[0] + dr); px[1] = (uint8_t)(cur[1] + dg);
                            px[2] = (uint8_t)(cur[2] + db); px[3] = cur[3];
                        } else if (code < 0xc0u) {
                            unsigned b2; int dg, dr, db;
                            if (r.p >= r.end) goto fail;
                            b2 = *r.p++;
                            dg = (int)(code & 0x3fu) - 32;
                            dr = dg - 8 + (int)((b2 >> 4) & 15u);
                            db = dg - 8 + (int)(b2 & 15u);
                            px[0] = (uint8_t)(cur[0] + dr); px[1] = (uint8_t)(cur[1] + dg);
                            px[2] = (uint8_t)(cur[2] + db); px[3] = cur[3];
                        } else if (code == 0xfeu) {
                            if (r.end - r.p < 3) goto fail;
                            px[0] = r.p[0]; px[1] = r.p[1]; px[2] = r.p[2]; px[3] = cur[3];
                            r.p += 3;
                        } else if (code == 0xffu && nch == 4) {
                            if (r.end - r.p < 4) goto fail;
                            px[0] = r.p[0]; px[1] = r.p[1]; px[2] = r.p[2]; px[3] = r.p[3];
                            r.p += 4;
                        } else goto fail;
                        if (nch == 3) px[3] = 255;
                        memcpy(cur, px, 4);
                        {
                            unsigned h = ((unsigned)px[0] * 3u + (unsigned)px[1] * 5u + (unsigned)px[2] * 7u + (unsigned)px[3] * 11u) & 63u;
                            memcpy(cache[h], px, 4);
                        }
                    } else {
                        memcpy(px, cur, 4);
                    }
                    {
                        uint8_t *d = pix + ((size_t)y * (size_t)w + (size_t)x + i) * (size_t)nch;
                        unsigned k;
                        for (k = 0; k < (unsigned)nch; k++) d[k] = px[k];
                    }
                }
                memcpy(prev, cur, (size_t)nch); if (nch == 3) prev[3] = 255;
                E16_CACHE_NOTE(cache, prev);
                x += n; if (x >= w) { x = 0; y++; }
                continue;
#else
                goto fail;
#endif
            }
            if (sub == 4u) {
#if EX16RGB_B2R
                unsigned cntg, gi, k, nch_u = (unsigned)nch;
                uint64_t target = 0, done = 0;
                uint32_t cx = x, cy = y, rx = x, ry = y;
                uint8_t cur[4];
                uint8_t *d;
                if (r.p >= r.end) goto fail;
                cntg = *r.p++;
                if (cntg == 0u) goto fail;
                for (gi = 0; gi < cntg; gi++) {
                    unsigned nn;
                    if (ry >= h) goto fail;
                    nn = (w - rx < 16u) ? (w - rx) : 16u;
                    target += nn;
                    rx += nn; if (rx >= w) { rx = 0; ry++; }
                }
                memcpy(cur, prev, 4); if (nch == 3) cur[3] = 255;
                d = pix + ((size_t)y * (size_t)w + (size_t)x) * (size_t)nch;
                while (done < target) {
                    unsigned code, count = 1;
                    if (r.p >= r.end) goto fail;
                    code = *r.p++;
                    if (code == 0xfeu) {
                        if (r.end - r.p < 3) goto fail;
                        cur[0] = r.p[0]; cur[1] = r.p[1]; cur[2] = r.p[2]; r.p += 3;
                        if (nch == 3) cur[3] = 255;
                    } else if (code == 0xffu) {
                        if (nch != 4 || r.end - r.p < 4) goto fail;
                        cur[0] = r.p[0]; cur[1] = r.p[1]; cur[2] = r.p[2]; cur[3] = r.p[3]; r.p += 4;
                    } else if (code < 0x40u) {
                        memcpy(cur, cache[code & 63u], 4);
                        if (nch == 3) cur[3] = 255;
                    } else if (code < 0x80u) {
                        int dr = (int)((code >> 4) & 3u) - 2, dg = (int)((code >> 2) & 3u) - 2;
                        int db = (int)(code & 3u) - 2;
                        cur[0] = (uint8_t)(cur[0] + dr); cur[1] = (uint8_t)(cur[1] + dg); cur[2] = (uint8_t)(cur[2] + db);
                    } else if (code < 0xc0u) {
                        unsigned b2; int dg, dr, db;
                        if (r.p >= r.end) goto fail;
                        b2 = *r.p++;
                        dg = (int)(code & 0x3fu) - 32;
                        dr = dg - 8 + (int)((b2 >> 4) & 15u);
                        db = dg - 8 + (int)(b2 & 15u);
                        cur[0] = (uint8_t)(cur[0] + dr); cur[1] = (uint8_t)(cur[1] + dg); cur[2] = (uint8_t)(cur[2] + db);
                    } else if (code == 0xfcu) {
                        unsigned cnt;
                        uint8_t *upd;
                        if (cy == 0u || r.end - r.p < 2) goto fail;
                        cnt = 1u + ((unsigned)r.p[0] | ((unsigned)r.p[1] << 8));
                        r.p += 2;
                        if (done + cnt > target) goto fail;
                        upd = d - (size_t)w * (size_t)nch_u;
                        for (k = 0; k < cnt; k++) {
                            unsigned c2;
                            for (c2 = 0; c2 < nch_u; c2++) d[c2] = upd[c2];
                            d += nch_u; upd += nch_u; cx++; if (cx >= w) { cx = 0; cy++; }
                        }
                        memcpy(cur, d - nch_u, (size_t)nch_u); if (nch == 3) cur[3] = 255;
                        {
                            unsigned h = ((unsigned)cur[0] * 3u + (unsigned)cur[1] * 5u + (unsigned)cur[2] * 7u + (unsigned)cur[3] * 11u) & 63u;
                            memcpy(cache[h], cur, 4);
                        }
                        done += cnt;
                        continue;
                    } else if (code == 0xfdu) {
                        unsigned cnt;
                        if (r.end - r.p < 2) goto fail;
                        cnt = 1u + ((unsigned)r.p[0] | ((unsigned)r.p[1] << 8));
                        r.p += 2;
                        if (done + cnt > target) goto fail;
                        for (k = 0; k < cnt; k++) {
                            unsigned c2;
                            for (c2 = 0; c2 < nch_u; c2++) d[c2] = cur[c2];
                            d += nch_u; cx++; if (cx >= w) { cx = 0; cy++; }
                        }
                        {
                            unsigned h = ((unsigned)cur[0] * 3u + (unsigned)cur[1] * 5u + (unsigned)cur[2] * 7u + (unsigned)cur[3] * 11u) & 63u;
                            memcpy(cache[h], cur, 4);
                        }
                        done += cnt;
                        continue;
                    } else {
                        count = (code & 63u) + 1u;
                    }
                    if (done + count > target) goto fail;
                    {
                        unsigned h = ((unsigned)cur[0] * 3u + (unsigned)cur[1] * 5u + (unsigned)cur[2] * 7u + (unsigned)cur[3] * 11u) & 63u;
                        memcpy(cache[h], cur, 4);
                    }
                    for (k = 0; k < count; k++) {
                        unsigned c2;
                        for (c2 = 0; c2 < nch_u; c2++) d[c2] = cur[c2];
                        d += nch_u; cx++; if (cx >= w) { cx = 0; cy++; }
                    }
                    done += count;
                }
                if (done != target) goto fail;
                memcpy(prev, cur, (size_t)nch); if (nch == 3) prev[3] = 255;
                x = cx; y = cy;
                continue;
#else
                goto fail;
#endif
            }
            goto fail;
        }
        {
            unsigned h16, pred, t0, t1, t2, c;
            unsigned pt[3];
            uint64_t up0[4], up1[4], cw0[4], cw1[4], d0, d1;
            if (r.p >= r.end) goto fail;
            h16 = b0 | ((unsigned)(*r.p++) << 8);
            if (h16 >> 15) goto fail;
            pred = (h16 >> 2) & 1u; t0 = (h16 >> 3) & 15u; t1 = (h16 >> 7) & 15u; t2 = (h16 >> 11) & 15u;
            if (pred && y == 0u) goto fail;
            if (pred) {
                const uint8_t *up = pix + ((size_t)(y - 1u) * (size_t)w + (size_t)x) * (size_t)nch;
                e16_extract(up, pix + raw_n + 32u, n, nch, up0, up1);
                e16_fwd(up0, up1);
            }
#if EX16RGB_TRANSFORM
            pt[0] = (unsigned)((prev[0] - prev[1]) & 255); pt[1] = prev[1]; pt[2] = (unsigned)((prev[2] - prev[1]) & 255);
#else
            pt[0] = prev[0]; pt[1] = prev[1]; pt[2] = prev[2];
#endif
            {
                unsigned tags[3]; tags[0] = t0; tags[1] = t1; tags[2] = t2;
                for (c = 0; c < 3; c++) {
                    if (!e16_get_block(&r, &d0, &d1, n, tags[c])) goto fail;
                    if (pred) e16_recon_up(d0, d1, up0[c], up1[c], &cw0[c], &cw1[c]);
                    else e16_recon_left(d0, d1, pt[c], &cw0[c], &cw1[c]);
                }
            }
            if (nch == 4) {
                cw0[3] = (uint64_t)prev[3] * E16_ONE;
                cw1[3] = cw0[3];
            }
            e16_store_group(pix + ((size_t)y * (size_t)w + (size_t)x) * (size_t)nch, cw0, cw1, n, nch);
            memcpy(prev, pix + ((size_t)y * (size_t)w + (size_t)x + n - 1u) * (size_t)nch, (size_t)nch);
            if (nch == 3) prev[3] = 255;
            E16_CACHE_NOTE(cache, prev);
            E16_CACHE_GROUP_DEC_KIND0(cache, pix + ((size_t)y * (size_t)w + (size_t)x) * (size_t)nch, n, nch);
            x += n; if (x >= w) { x = 0; y++; }
        }
    }
    if (r.p != r.end) goto fail;
    if (out_w) *out_w = w;
    if (out_h) *out_h = h;
    if (out_nch) *out_nch = nch;
    *out = pix;
    *out_size = (size_t)raw_n;
    return EX16_OK;
fail:
    free(pix);
    return EX16_ERR_STREAM;
}

#endif /* EX16_RGB_H */
