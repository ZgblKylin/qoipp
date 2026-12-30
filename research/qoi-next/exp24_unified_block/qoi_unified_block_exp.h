/* qoi_yuv444_exp.h - EXPERIMENT qoi_yuv.h + YUV 4:4:4 (I444/YUVA444P): the 32x1 six-block
 * geometry (flags 0x81/0x95) and 16x1 three-block geometry (flags 0x89/0x9D) reuse the same
 * 16-sample SWAR block codec. Original QNC4 header text follows. 4:2:0 (I420/YUVA420P) and
 * 4:2:2 (I422/YUVA422P) share one
 * 16-sample SWAR block codec through a compile-time sy sampling trait (sy=2 32x2 groups, sy=1
 * 32x1 groups). Tags 0 ZERO | 1..8 FIXED w | 9 SPARSE1 | 10 SPARSE-SMALL | 11 SPARSE8 |
 * 12 SPARSE2 | 13 ESCAPE2 | 14 ESCAPE4 | 15 HALF_FIXED. 4:2:0 normal group header 4 B (kind
 * 00/11, 6 x 5-bit pred|tag<<1 fields); 4:2:2 normal group header 3 B (kind 00/11, 4 x 5-bit
 * fields at bits 2/7/12/17, bits 22..23 zero and rejected when nonzero). kind 01 is the shared
 * cross-row LEFT/UP zero run; kind 10 is the shared short group byte (bit0..1=2, bit4 yup,
 * bit3 achg, bits 2 and 5..7 zero). Alpha subheaders: 4:2:0 four-code (0 UP-copy, 1 CONST,
 * 2 four fields, 3 mask k=1..2); 4:2:2 three-code (0 UP-copy, 1 CONST, 2 two 5-bit fields in
 * 2 B with high 4 bits zero, 3 one-block 1 B = 2b am + 1b slot + 5b field). QNC4 flags bytes:
 * 0x01 I420, 0x15 YUVA420P, 0x41 I422, 0x55 YUVA422P. Residuals d = s - pred (mod 256), pred
 * LEFT or UP; FIXED stores d + 2^(w-1). Little-endian host required for 64-bit SWAR; ISO C99. */
#ifndef QOI_UNIFIED_BLOCK_EXP_H
#define QOI_UNIFIED_BLOCK_EXP_H
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif
enum { QOI_NEXT_RGB = 0, QOI_NEXT_RGBA = 1, QOI_NEXT_I420 = 2, QOI_NEXT_YUVA420P = 3,
    QOI_NEXT_I422 = 4, QOI_NEXT_YUVA422P = 5, QOI_NEXT_I444 = 6, QOI_NEXT_YUVA444P = 7,
    QOI_NEXT_I444_16 = 8, QOI_NEXT_YUVA444P_16 = 9 };
enum {
    QOI_NEXT_OK = 0, QOI_NEXT_ERR_ARG, QOI_NEXT_ERR_MAGIC, QOI_NEXT_ERR_LEGACY, QOI_NEXT_ERR_FLAGS,
    QOI_NEXT_ERR_UNSUPPORTED, QOI_NEXT_ERR_GRAMMAR, QOI_NEXT_ERR_LIMIT, QOI_NEXT_ERR_DIMENSIONS,
    QOI_NEXT_ERR_TRUNCATED, QOI_NEXT_ERR_TRAILING, QOI_NEXT_ERR_PADDING, QOI_NEXT_ERR_CRC,
    QOI_NEXT_ERR_BITS, QOI_NEXT_ERR_PREFIX, QOI_NEXT_ERR_RUN, QOI_NEXT_ERR_CAPACITY
};
#define QOI_NEXT_KEEP 0xFFFFFFFFu
#define QOI_NEXT_ROW_RUN 1u
typedef struct qoi_next_desc {
    uint32_t width, height, format, colorspace, flags;
} qoi_next_desc;
typedef struct qoi_next_header {
    uint32_t width, height, format, flags;
    size_t header_size;
} qoi_next_header;
size_t qy_yuv_encode(const uint8_t *raw, uint32_t w, uint32_t h, unsigned flags, uint8_t *out);
int qy_yuv_decode(const uint8_t *in, size_t in_len, uint32_t w, uint32_t h, unsigned flags, uint8_t *pix);
int qoi_next_parse_header(const uint8_t *stream, size_t size, qoi_next_header *h);
int qoi_next_encode(const void *pixels, const qoi_next_desc *d, uint8_t **out_stream, size_t *out_size);
int qoi_next_decode(const uint8_t *stream, size_t size, qoi_next_desc *d, uint32_t out_format, void **out_pixels);
#ifdef __cplusplus
}
#endif

#ifdef QOI_NEXT_IMPLEMENTATION
#define QN_LO 0x7f7f7f7f7f7f7f7full
#define QN_HI 0x8080808080808080ull
#define QN_ONE 0x0101010101010101ull
#if defined(__GNUC__) || defined(__clang__)
#define QN_INLINE static inline __attribute__((always_inline))
#else
#define QN_INLINE static inline
#endif

static const uint8_t qn_wtab[128] = {
    1, 2, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 5, 5, 5, 5,
    6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6,
    7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7,
    7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7,
    8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8,
    8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8,
    8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8,
    8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8
};
static const uint64_t qn_negvec[6] = {
    0ull,
    0xF8F9FAFBFCFDFEFFull, 0xF0F2F4F6F8FAFCFEull, 0xE0E4E8ECF0F4F8FCull,
    0xC0C8D0D8E0E8F0F8ull, 0x8090A0B0C0D0E0F0ull
};
static const uint8_t qn_ctz_tab[32] = {
    0, 1, 28, 2, 29, 14, 24, 3, 30, 22, 20, 15, 25, 17, 4, 8,
    31, 27, 13, 23, 21, 19, 16, 7, 26, 12, 18, 6, 11, 5, 10, 9
};
static const uint64_t qn_halfmask[9] = {
    0x7F7F7F7F7F7F7F7Full, 0x7F7F7F7F7F7F7F7Full, 0x7F7F7F7F7F7F7F7Full,
    0x7F7F7F7F7F7F7F7Full, 0x7E7E7E7E7E7E7E7Eull, 0x7C7C7C7C7C7C7C7Cull,
    0x7878787878787878ull, 0x7070707070707070ull, 0x6060606060606060ull
};

static inline uint64_t qn_ld64(const uint8_t *p) {
    uint64_t v;
    memcpy(&v, p, 8);
    return v;
}
static inline void qn_st64(uint8_t *p, uint64_t v) { memcpy(p, &v, 8); }
static inline uint32_t qn_rd32(const uint8_t *p) {
    uint32_t v;
    memcpy(&v, p, 4);
    return v;
}
static inline void qn_wr32(uint8_t *p, uint32_t v) { memcpy(p, &v, 4); }
static inline uint64_t qn_add8(uint64_t a, uint64_t b) { return ((a & QN_LO) + (b & QN_LO)) ^ ((a ^ b) & QN_HI); }
static inline uint64_t qn_sub8(uint64_t a, uint64_t b) { return ((a | QN_HI) - (b & QN_LO)) ^ ((a ^ ~b) & QN_HI); }
static inline uint64_t qn_prefix8(uint64_t r) {
    r = qn_add8(r, r << 8);
    r = qn_add8(r, r << 16);
    r = qn_add8(r, r << 32);
    return r;
}
static inline uint64_t qn_signfold(uint64_t d) { return d ^ (((d & QN_HI) >> 7) * 0xFFull); }
static inline uint64_t qn_nzmask(uint64_t d) { return (((d & QN_LO) + QN_LO) | d) & QN_HI; }
static inline unsigned qn_width_or(uint64_t o) {
    o |= o >> 32;
    o |= o >> 16;
    o |= o >> 8;
    return qn_wtab[o & 0x7Fu];
}
static inline uint64_t qn_ge(uint64_t u, unsigned t) {
    return (u & QN_HI) | (((u & QN_LO) + (uint64_t)(0x80u - t) * QN_ONE) & QN_HI);
}
static inline unsigned qn_count_msb2(uint64_t g0, uint64_t g1) {
    return (unsigned)((((g0 >> 7) + (g1 >> 7)) * QN_ONE) >> 56);
}
static inline unsigned qn_bm8(uint64_t g) { return (unsigned)(((g >> 7) * 0x0102040810204080ull) >> 56); }
static inline unsigned qn_ctz16(unsigned m) { return qn_ctz_tab[((m & (0u - m)) * 0x077CB531u) >> 27]; }
static inline unsigned qn_byte_at(uint64_t d0, uint64_t d1, unsigned pos) {
    return (unsigned)(((pos < 8u ? d0 : d1) >> (8u * (pos & 7u))) & 0xFFu);
}
static inline void qn_set_byte(uint64_t *lo, uint64_t *hi, unsigned pos, uint64_t v) {
    v &= 0xFFu;
    if (pos < 8u) *lo = (*lo & ~(0xFFull << (8u * pos))) | (v << (8u * pos));
    else *hi = (*hi & ~(0xFFull << (8u * (pos - 8u)))) | (v << (8u * (pos - 8u)));
}
static inline unsigned qn_count_ge2(uint64_t d0, uint64_t d1, unsigned bias, unsigned thr) {
    uint64_t u0 = qn_add8(d0, (uint64_t)bias * QN_ONE);
    uint64_t u1 = qn_add8(d1, (uint64_t)bias * QN_ONE);
    return qn_count_msb2(qn_ge(u0, thr), qn_ge(u1, thr));
}
static inline uint64_t qn_pack8(uint64_t x, unsigned w) {
    uint64_t fm = (1ull << w) - 1ull;
    x &= fm * QN_ONE;
    x = (x & 0x00FF00FF00FF00FFull) | ((x & 0xFF00FF00FF00FF00ull) >> (8u - w));
    x = (x & 0x0000FFFF0000FFFFull) | ((x & 0xFFFF0000FFFF0000ull) >> (16u - 2u * w));
    x = (x & 0x00000000FFFFFFFFull) | ((x & 0xFFFFFFFF00000000ull) >> (32u - 4u * w));
    return x;
}
static inline uint64_t qn_unpack8(uint64_t p, unsigned w) {
    uint64_t m4 = (1ull << (4u * w)) - 1ull;
    uint64_t m2 = ((1ull << (2u * w)) - 1ull) * 0x0000000100000001ull;
    uint64_t mw = ((1ull << w) - 1ull) * 0x0001000100010001ull;
    uint64_t y = (p & m4) | (((p >> (4u * w)) & m4) << 32);
    uint64_t z = (y & m2) | ((y & (m2 << (2u * w))) << (16u - 2u * w));
    return (z & mw) | ((z & (mw << w)) << (8u - w));
}
static inline uint64_t qn_read8(const uint8_t *p, unsigned nb) {
    uint8_t t[8];
    memset(t, 0, sizeof t);
    memcpy(t, p, nb);
    return qn_ld64(t);
}
static inline void qn_load_n(const uint8_t *p, unsigned n, uint64_t *lo, uint64_t *hi) {
    uint64_t a = 0, b = 0;
    unsigned i;
    if (n == 16u) {
        *lo = qn_ld64(p);
        *hi = qn_ld64(p + 8);
        return;
    }
    for (i = 0; i < n; i++) {
        if (i < 8u) a |= (uint64_t)p[i] << (8u * i);
        else b |= (uint64_t)p[i] << (8u * (i - 8u));
    }
    *lo = a;
    *hi = b;
}
static inline uint64_t qn_lomask(unsigned n) { return n >= 8u ? ~0ull : ((1ull << (8u * n)) - 1ull); }
static inline uint64_t qn_himask(unsigned n) {
    return n >= 16u ? ~0ull : (n <= 8u ? 0ull : ((1ull << (8u * (n - 8u))) - 1ull));
}

/* Shared block planner. n=16 fast=1 is the original qn_plan16 path: HALF gate by qn_halfmask
 * and ESCAPE2 only at w=4. n<16 or fast=0 is the original qn_plan path. */
QN_INLINE unsigned qn_plan(uint64_t d0, uint64_t d1, uint64_t m0, uint64_t m1, unsigned n,
    unsigned w, unsigned c, unsigned fast, unsigned *ptag, unsigned *paux) {
    unsigned chunks = (n + 7u) >> 3, best = (n * w + 7u) >> 3, tag = w, aux = 0, cs;
    if (w <= 4u && c == 1u) {
        best = 1u;
        tag = 9u;
    } else {
        if (w <= 4u) {
            cs = chunks + ((c + 1u) >> 1);
            if (cs < best) {
                best = cs;
                tag = 10u;
            }
        }
        if (fast ? (!(m0 & qn_halfmask[w]) || !(m1 & qn_halfmask[w]))
                : (n > 8u && (w >= 3u || d0 == 0ull || d1 == 0ull))) {
            unsigned w0 = d0 ? qn_width_or(m0) : 0u;
            unsigned w1 = d1 ? qn_width_or(m1) : 0u;
            cs = 1u + w0 + (((n - 8u) * w1 + 7u) >> 3);
            if (cs < best) {
                best = cs;
                tag = 15u;
                aux = w0 | (w1 << 4);
            }
        }
        if (c == 2u && 3u < best) {
            best = 3u;
            tag = 12u;
        }
        cs = chunks + c;
        if (cs < best) {
            best = cs;
            tag = 11u;
        }
        if ((fast ? w == 4u : (w == 3u || w == 4u)) && c > 6u) {
            cs = ((2u * n + 7u) >> 3) + qn_count_ge2(d0, d1, 2u, 3u);
            if (cs < best) {
                best = cs;
                tag = 13u;
            }
        } else if (w >= 5u && c >= 4u) {
            unsigned k = c <= 8u ? 2u : 4u;
            cs = ((k == 2u ? 2u * n : 4u * n) + 7u) / 8u + qn_count_ge2(d0, d1, k == 2u ? 2u : 8u, k == 2u ? 3u : 15u);
            if (cs < best) {
                best = cs;
                tag = k == 2u ? 13u : 14u;
            }
        }
    }
    *ptag = tag;
    *paux = aux;
    return best;
}

/* Shared dual-plan picker: plans LEFT (d) and UP (e); returns 1 when UP is strictly cheaper. */
QN_INLINE unsigned qn_pick(uint64_t d0, uint64_t d1, uint64_t m0, uint64_t m1, unsigned wl, unsigned cl,
    uint64_t e0, uint64_t e1, uint64_t k0, uint64_t k1, unsigned wu, unsigned cu, unsigned n, unsigned fast,
    unsigned *tag, unsigned *aux, unsigned *pw, uint64_t *pd0, uint64_t *pd1) {
    unsigned tagl, auxl, tagu, auxu, tl, tu;
    tl = qn_plan(d0, d1, m0, m1, n, wl, cl, fast, &tagl, &auxl);
    tu = qn_plan(e0, e1, k0, k1, n, wu, cu, fast, &tagu, &auxu);
    if (tu < tl) {
        *tag = tagu;
        *aux = auxu;
        *pw = wu;
        *pd0 = e0;
        *pd1 = e1;
        return 1u;
    }
    *tag = tagl;
    *aux = auxl;
    *pw = wl;
    *pd0 = d0;
    *pd1 = d1;
    return 0u;
}

QN_INLINE uint8_t *qn_emit(uint8_t *p, uint64_t d0, uint64_t d1, unsigned tag, unsigned w, unsigned aux,
    unsigned n) {
    if (tag <= 8u) {
        unsigned bias = 1u << (w - 1u);
        unsigned nb = n == 16u ? 2u * w : ((n * w + 7u) >> 3);
        uint64_t q0 = qn_pack8(qn_add8(d0, (uint64_t)bias * QN_ONE), w);
        uint64_t q1 = qn_pack8(qn_add8(d1, (uint64_t)bias * QN_ONE), w);
        uint64_t v0, v1;
        if (w == 8u) {
            v0 = q0;
            v1 = q1;
        } else {
            v0 = q0 | (q1 << (8u * w));
            v1 = w <= 4u ? 0ull : q1 >> (64u - 8u * w);
        }
        qn_st64(p, v0);
        if (nb > 8u) qn_st64(p + 8, v1);
        return p + nb;
    }
    if (tag == 9u) {
        unsigned bm = qn_bm8(qn_nzmask(d0)) | (qn_bm8(qn_nzmask(d1)) << 8);
        unsigned pos = qn_ctz16(bm);
        *p++ = (uint8_t)(pos | ((qn_byte_at(d0, d1, pos) & 15u) << 4));
        return p;
    }
    if (tag == 10u || tag == 11u || tag == 12u) {
        unsigned bm = qn_bm8(qn_nzmask(d0)) | (qn_bm8(qn_nzmask(d1)) << 8);
        unsigned chunks = (n + 7u) >> 3, m = bm;
        if (tag == 12u) {
            unsigned p0 = qn_ctz16(bm), p1;
            bm &= bm - 1u;
            p1 = qn_ctz16(bm);
            p[0] = (uint8_t)(p0 | (p1 << 4));
            p[1] = (uint8_t)qn_byte_at(d0, d1, p0);
            p[2] = (uint8_t)qn_byte_at(d0, d1, p1);
            return p + 3;
        }
        p[0] = (uint8_t)bm;
        if (chunks > 1u) p[1] = (uint8_t)(bm >> 8);
        p += chunks;
        if (tag == 11u) {
            while (m) {
                unsigned pos = qn_ctz16(m);
                m &= m - 1u;
                *p++ = (uint8_t)qn_byte_at(d0, d1, pos);
            }
            return p;
        }
        {
            unsigned k = 0, cur = 0;
            while (m) {
                unsigned pos = qn_ctz16(m), dv;
                m &= m - 1u;
                dv = qn_byte_at(d0, d1, pos) & 15u;
                if ((k & 1u) == 0u) cur = dv;
                else *p++ = (uint8_t)(cur | (dv << 4));
                k++;
            }
            if (k & 1u) *p++ = (uint8_t)cur;
            return p;
        }
    }
    if (tag == 13u || tag == 14u) {
        unsigned k = tag == 13u ? 2u : 4u;
        unsigned bias = 1u << (k - 1u), esc = (1u << k) - 1u;
        uint64_t u0 = qn_add8(d0, (uint64_t)bias * QN_ONE);
        uint64_t u1 = qn_add8(d1, (uint64_t)bias * QN_ONE);
        uint64_t g0 = qn_ge(u0, esc), g1 = qn_ge(u1, esc);
        uint64_t mk0 = (g0 >> 7) * 0xFFull, mk1 = (g1 >> 7) * 0xFFull;
        unsigned bm, nb = n == 16u ? 2u * k : ((k * n + 7u) >> 3);
        u0 = (u0 & ~mk0) | ((uint64_t)esc * QN_ONE & mk0);
        u1 = (u1 & ~mk1) | ((uint64_t)esc * QN_ONE & mk1);
        qn_st64(p, qn_pack8(u0, k) | (qn_pack8(u1, k) << (8u * k)));
        p += nb;
        bm = qn_bm8(g0) | (qn_bm8(g1) << 8);
        while (bm) {
            unsigned pos = qn_ctz16(bm);
            bm &= bm - 1u;
            *p++ = (uint8_t)qn_byte_at(d0, d1, pos);
        }
        return p;
    }
    {
        unsigned w0 = aux & 15u, w1 = aux >> 4;
        *p++ = (uint8_t)(w0 | (w1 << 4));
        if (w0) {
            qn_st64(p, qn_pack8(qn_add8(d0, (uint64_t)(1u << (w0 - 1u)) * QN_ONE), w0));
            p += w0;
        }
        if (w1) {
            qn_st64(p, qn_pack8(qn_add8(d1, (uint64_t)(1u << (w1 - 1u)) * QN_ONE), w1));
            p += (((n - 8u) * w1) + 7u) >> 3;
        }
        return p;
    }
}

/* Unified block encoder: fast=1 is the n=16 full-group path (original qn_enc16); fast=0 is the
 * general/tail/alpha path (original qn_enc_block), including its n=16 behavior. */
QN_INLINE void qn_enc_core(uint8_t **pp, uint32_t *field, const uint8_t *cur, unsigned n, unsigned prev,
    const uint8_t *up, unsigned fast) {
    uint64_t s0, s1, u0 = 0, u1 = 0, d0, d1, e0 = 0, e1 = 0, m0, m1, k0 = 0, k1 = 0;
    unsigned pred = 0, w, wu, c, cu = 0, tag = 0, aux = 0, planned = 0;
    if (n == 16u) {
        uint64_t pv = (uint64_t)prev * QN_ONE;
        s0 = qn_ld64(cur);
        s1 = qn_ld64(cur + 8);
        if (((s0 ^ pv) | (s1 ^ pv)) == 0ull) {
            *field = 0;
            return;
        }
        if (up) {
            u0 = qn_ld64(up);
            u1 = qn_ld64(up + 8);
            if (((s0 ^ u0) | (s1 ^ u1)) == 0ull) {
                *field = 1;
                return;
            }
        }
    } else {
        unsigned i;
        int zl = 1, zu = up ? 1 : 0;
        if (n == 0u) {
            *field = 0;
            return;
        }
        qn_load_n(cur, n, &s0, &s1);
        for (i = 0; i < n; i++) {
            if (cur[i] != (uint8_t)prev) zl = 0;
            if (up && cur[i] != up[i]) zu = 0;
        }
        if (zl) {
            *field = 0;
            return;
        }
        if (zu) {
            *field = 1;
            return;
        }
        if (up) qn_load_n(up, n, &u0, &u1);
    }
    d0 = qn_sub8(s0, (s0 << 8) | (uint64_t)prev) & qn_lomask(n);
    d1 = qn_sub8(s1, (s1 << 8) | (s0 >> 56)) & qn_himask(n);
    m0 = qn_signfold(d0);
    m1 = qn_signfold(d1);
    w = qn_width_or(m0 | m1);
    c = qn_count_msb2(qn_nzmask(d0), qn_nzmask(d1));
    if (!up) {
        qn_plan(d0, d1, m0, m1, n, w, c, fast, &tag, &aux);
    } else {
        e0 = qn_sub8(s0, u0) & qn_lomask(n);
        e1 = qn_sub8(s1, u1) & qn_himask(n);
        k0 = qn_signfold(e0);
        k1 = qn_signfold(e1);
        wu = qn_width_or(k0 | k1);
        if (fast) {
            if (wu == w) {
                cu = qn_count_msb2(qn_nzmask(e0), qn_nzmask(e1));
                if (w >= 3u && w <= 4u) {
                    pred = qn_pick(d0, d1, m0, m1, w, c, e0, e1, k0, k1, w, cu, n, 1u,
                        &tag, &aux, &w, &d0, &d1);
                    if (pred) c = cu;
                    planned = 1u;
                } else if (cu < c) {
                    pred = 1u;
                    d0 = e0;
                    d1 = e1;
                    m0 = k0;
                    m1 = k1;
                    c = cu;
                }
            } else if (w >= 5u && wu >= 5u && (w > wu ? w - wu : wu - w) == 1u) {
                cu = qn_count_msb2(qn_nzmask(e0), qn_nzmask(e1));
                pred = qn_pick(d0, d1, m0, m1, w, c, e0, e1, k0, k1, wu, cu, n, 1u,
                    &tag, &aux, &w, &d0, &d1);
                if (pred) c = cu;
                planned = 1u;
            } else if (wu < w) {
                pred = 1u;
                d0 = e0;
                d1 = e1;
                m0 = k0;
                m1 = k1;
                w = wu;
                c = qn_count_msb2(qn_nzmask(e0), qn_nzmask(e1));
            }
            if (!planned) qn_plan(d0, d1, m0, m1, n, w, c, 1u, &tag, &aux);
        } else {
            unsigned wl = w;
            int eval = 0;
            if (wl == wu) {
                if (wl <= 2u) {
                    cu = qn_count_msb2(qn_nzmask(e0), qn_nzmask(e1));
                    pred = cu < c;
                } else {
                    eval = 1;
                }
            } else if (wl >= 5u && wu >= 5u && (wl > wu ? wl - wu : wu - wl) == 1u) {
                eval = 1;
            } else {
                pred = wu < wl;
            }
            if (eval) {
                cu = qn_count_msb2(qn_nzmask(e0), qn_nzmask(e1));
                pred = qn_pick(d0, d1, m0, m1, wl, c, e0, e1, k0, k1, wu, cu, n, 0u,
                    &tag, &aux, &w, &d0, &d1);
                if (pred) c = cu;
            } else if (pred) {
                cu = qn_count_msb2(qn_nzmask(e0), qn_nzmask(e1));
                qn_plan(e0, e1, k0, k1, n, wu, cu, 0u, &tag, &aux);
                d0 = e0;
                d1 = e1;
                w = wu;
                c = cu;
            } else {
                qn_plan(d0, d1, m0, m1, n, wl, c, 0u, &tag, &aux);
            }
        }
    }
    *field = pred | (tag << 1);
    *pp = qn_emit(*pp, d0, d1, tag, w, aux, n);
}
static inline void qn_enc16(uint8_t **pp, uint32_t *field, const uint8_t *cur, unsigned prev, const uint8_t *up) {
    qn_enc_core(pp, field, cur, 16u, prev, up, 1u);
}
static inline void qn_enc_block(uint8_t **pp, uint32_t *field, const uint8_t *cur, unsigned n, unsigned prev,
    const uint8_t *up) {
    qn_enc_core(pp, field, cur, n, prev, up, 0u);
}

static inline void qn_fill16(uint8_t *dst, unsigned pred, const uint8_t *up, unsigned prev) {
    if (pred) {
        qn_st64(dst, qn_ld64(up));
        qn_st64(dst + 8, qn_ld64(up + 8));
    } else {
        uint64_t v = (uint64_t)prev * QN_ONE;
        qn_st64(dst, v);
        qn_st64(dst + 8, v);
    }
}
static inline void qn_recon16(uint8_t *dst, uint64_t d0, uint64_t d1, unsigned pred, const uint8_t *up, unsigned prev) {
    if (pred) {
        qn_st64(dst, qn_add8(qn_ld64(up), d0));
        qn_st64(dst + 8, qn_add8(qn_ld64(up + 8), d1));
    } else {
        uint64_t s0 = qn_add8(qn_prefix8(d0), (uint64_t)prev * QN_ONE);
        uint64_t s1 = qn_add8(qn_prefix8(d1), (s0 >> 56) * QN_ONE);
        qn_st64(dst, s0);
        qn_st64(dst + 8, s1);
    }
}
static inline int qn_dec16(const uint8_t **pp, const uint8_t *end, unsigned tag, unsigned pred, uint8_t *dst,
    const uint8_t *up, unsigned prev) {
    const uint8_t *p = *pp;
    uint64_t d0 = 0, d1 = 0;
    if (pred && !up) return 0;
    if (tag == 0u) {
        qn_fill16(dst, pred, up, prev);
        return 1;
    }
    if (tag <= 8u) {
        unsigned w = tag, need = 2u * w;
        uint64_t a0, a1;
        if ((size_t)(end - p) < need) return 0;
        if (w <= 4u) {
            uint64_t v = (size_t)(end - p) >= 8u ? qn_ld64(p) : qn_read8(p, need);
            uint64_t mask = (1ull << (8u * w)) - 1ull;
            a0 = qn_unpack8(v & mask, w);
            a1 = qn_unpack8((v >> (8u * w)) & mask, w);
        } else {
            uint64_t v0, v1;
            if ((size_t)(end - p) >= 16u) {
                v0 = qn_ld64(p);
                v1 = qn_ld64(p + 8);
            } else {
                uint8_t t[16];
                memset(t, 0, sizeof t);
                memcpy(t, p, need);
                v0 = qn_ld64(t);
                v1 = qn_ld64(t + 8);
            }
            if (w == 8u) {
                a0 = v0;
                a1 = v1;
            } else {
                uint64_t mask = (1ull << (8u * w)) - 1ull;
                a0 = qn_unpack8(v0 & mask, w);
                a1 = qn_unpack8((v0 >> (8u * w)) | (v1 << (64u - 8u * w)), w);
            }
        }
        p += need;
        if (pred) {
            uint64_t bv = (uint64_t)(1u << (w - 1u)) * QN_ONE;
            qn_st64(dst, qn_sub8(qn_add8(qn_ld64(up), a0), bv));
            qn_st64(dst + 8, qn_sub8(qn_add8(qn_ld64(up + 8), a1), bv));
        } else if (w <= 5u) {
            uint64_t s0 = qn_add8(qn_add8(a0 * QN_ONE, (uint64_t)prev * QN_ONE), qn_negvec[w]);
            uint64_t s1 = qn_add8(qn_add8(a1 * QN_ONE, (s0 >> 56) * QN_ONE), qn_negvec[w]);
            qn_st64(dst, s0);
            qn_st64(dst + 8, s1);
        } else {
            uint64_t bv = (uint64_t)(1u << (w - 1u)) * QN_ONE;
            qn_recon16(dst, qn_sub8(a0, bv), qn_sub8(a1, bv), 0, 0, prev);
        }
        *pp = p;
        return 1;
    }
    if (tag == 9u) {
        unsigned b, pos, dv;
        if (p >= end) return 0;
        b = *p++;
        pos = b & 15u;
        dv = b >> 4;
        if (dv & 8u) dv |= 0xF0u;
        if (pred) {
            qn_fill16(dst, 1, up, prev);
            dst[pos] = (uint8_t)(dst[pos] + dv);
        } else {
            memset(dst, (int)prev, pos);
            memset(dst + pos, (int)((prev + dv) & 255u), 16u - pos);
        }
        *pp = p;
        return 1;
    }
    if (tag == 10u || tag == 11u) {
        unsigned bm, m;
        if ((size_t)(end - p) < 2u) return 0;
        bm = (unsigned)p[0] | ((unsigned)p[1] << 8);
        p += 2;
        if (!bm) return 0;
        m = bm;
        if (tag == 11u) {
            while (m) {
                unsigned pos = qn_ctz16(m);
                m &= m - 1u;
                if (p >= end) return 0;
                qn_set_byte(&d0, &d1, pos, *p++);
            }
        } else {
            unsigned k = 0, cur = 0;
            while (m) {
                unsigned pos = qn_ctz16(m), dv;
                m &= m - 1u;
                if ((k & 1u) == 0u) {
                    if (p >= end) return 0;
                    cur = *p++;
                }
                dv = (k & 1u) ? (cur >> 4) : (cur & 15u);
                qn_set_byte(&d0, &d1, pos, (dv & 8u) ? (dv | 0xF0u) : dv);
                k++;
            }
        }
    } else if (tag == 12u) {
        unsigned b, p0, p1;
        if ((size_t)(end - p) < 3u) return 0;
        b = p[0];
        p0 = b & 15u;
        p1 = b >> 4;
        if (p1 <= p0) return 0;
        qn_set_byte(&d0, &d1, p0, p[1]);
        qn_set_byte(&d0, &d1, p1, p[2]);
        p += 3;
    } else if (tag == 13u || tag == 14u) {
        unsigned k = tag == 13u ? 2u : 4u;
        unsigned bias = 1u << (k - 1u), esc = (1u << k) - 1u, bm;
        uint64_t u0, u1, g0, g1;
        if ((size_t)(end - p) < 2u * k) return 0;
        if (k == 2u) {
            uint64_t x = (uint64_t)qn_rd32(p);
            u0 = qn_unpack8(x & 0xFFFFu, 2u);
            u1 = qn_unpack8(x >> 16, 2u);
        } else {
            uint64_t x = qn_ld64(p);
            u0 = qn_unpack8(x & 0xFFFFFFFFu, 4u);
            u1 = qn_unpack8(x >> 32, 4u);
        }
        p += 2u * k;
        g0 = qn_ge(u0, esc);
        g1 = qn_ge(u1, esc);
        d0 = qn_sub8(u0, (uint64_t)bias * QN_ONE);
        d1 = qn_sub8(u1, (uint64_t)bias * QN_ONE);
        bm = qn_bm8(g0) | (qn_bm8(g1) << 8);
        while (bm) {
            unsigned pos = qn_ctz16(bm);
            bm &= bm - 1u;
            if (p >= end) return 0;
            qn_set_byte(&d0, &d1, pos, *p++);
        }
    } else {
        unsigned b, w0, w1;
        uint64_t c0 = 0, c1 = 0, u0, u1;
        if (p >= end) return 0;
        b = *p++;
        w0 = b & 15u;
        w1 = b >> 4;
        if (w0 > 8u || w1 > 8u) return 0;
        if ((size_t)(end - p) < (size_t)w0 + (size_t)w1) return 0;
        if (w0) {
            uint64_t v = (size_t)(end - p) >= 8u ? qn_ld64(p) : qn_read8(p, w0);
            c0 = w0 == 8u ? v : (v & ((1ull << (8u * w0)) - 1ull));
        }
        p += w0;
        if (w1) {
            uint64_t v = (size_t)(end - p) >= 8u ? qn_ld64(p) : qn_read8(p, w1);
            c1 = w1 == 8u ? v : (v & ((1ull << (8u * w1)) - 1ull));
        }
        p += w1;
        u0 = w0 ? qn_unpack8(c0, w0) : 0ull;
        u1 = w1 ? qn_unpack8(c1, w1) : 0ull;
        if (pred) {
            uint64_t a0 = w0 ? qn_sub8(u0, (uint64_t)(1u << (w0 - 1u)) * QN_ONE) : 0ull;
            uint64_t a1 = w1 ? qn_sub8(u1, (uint64_t)(1u << (w1 - 1u)) * QN_ONE) : 0ull;
            qn_st64(dst, qn_add8(qn_ld64(up), a0));
            qn_st64(dst + 8, qn_add8(qn_ld64(up + 8), a1));
        } else {
            uint64_t s0, s1;
            if (w0 == 0u) s0 = (uint64_t)prev * QN_ONE;
            else if (w0 <= 5u) s0 = qn_add8(qn_add8(u0 * QN_ONE, (uint64_t)prev * QN_ONE), qn_negvec[w0]);
            else s0 = qn_add8(qn_prefix8(qn_sub8(u0, (uint64_t)(1u << (w0 - 1u)) * QN_ONE)), (uint64_t)prev * QN_ONE);
            if (w1 == 0u) s1 = (s0 >> 56) * QN_ONE;
            else if (w1 <= 5u) s1 = qn_add8(qn_add8(u1 * QN_ONE, (s0 >> 56) * QN_ONE), qn_negvec[w1]);
            else s1 = qn_add8(qn_prefix8(qn_sub8(u1, (uint64_t)(1u << (w1 - 1u)) * QN_ONE)), (s0 >> 56) * QN_ONE);
            qn_st64(dst, s0);
            qn_st64(dst + 8, s1);
        }
        *pp = p;
        return 1;
    }
    qn_recon16(dst, d0, d1, pred, up, prev);
    *pp = p;
    return 1;
}
static inline int qn_dec_tail(const uint8_t **pp, const uint8_t *end, unsigned tag, unsigned pred, uint8_t *dst,
    unsigned n, const uint8_t *up, unsigned prev) {
    const uint8_t *p = *pp;
    uint8_t rd[16], t[16];
    unsigned i;
    if (pred && !up) return 0;
    if (tag == 0u) {
        if (pred) memcpy(dst, up, n);
        else memset(dst, prev, n);
        return 1;
    }
    memset(rd, 0, sizeof rd);
    memset(t, 0, sizeof t);
    if (tag <= 8u) {
        unsigned w = tag, nb = (n * w + 7u) >> 3, bias = 1u << (w - 1u);
        uint64_t v0, v1;
        if ((size_t)(end - p) < nb) return 0;
        memcpy(t, p, nb);
        p += nb;
        v0 = qn_unpack8(qn_ld64(t), w);
        v1 = qn_unpack8(qn_ld64(t + w), w);
        for (i = 0; i < n; i++) {
            unsigned code = (unsigned)((i < 8u ? v0 : v1) >> (8u * (i & 7u))) & 255u;
            rd[i] = (uint8_t)(code - bias);
        }
    } else if (tag == 9u) {
        unsigned b, dv;
        if (p >= end) return 0;
        b = *p++;
        if ((b & 15u) >= n) return 0;
        dv = b >> 4;
        if (dv & 8u) dv |= 0xF0u;
        rd[b & 15u] = (uint8_t)dv;
    } else if (tag == 10u || tag == 11u) {
        unsigned chunks = (n + 7u) >> 3, bm, m, k = 0, cur = 0;
        if ((size_t)(end - p) < chunks) return 0;
        bm = chunks == 1u ? (unsigned)p[0] : ((unsigned)p[0] | ((unsigned)p[1] << 8));
        p += chunks;
        if (!bm || (bm >> n) != 0u) return 0;
        m = bm;
        while (m) {
            unsigned pos = qn_ctz16(m);
            m &= m - 1u;
            if (tag == 11u) {
                if (p >= end) return 0;
                rd[pos] = *p++;
            } else {
                unsigned dv;
                if ((k & 1u) == 0u) {
                    if (p >= end) return 0;
                    cur = *p++;
                }
                dv = (k & 1u) ? (cur >> 4) : (cur & 15u);
                if (dv & 8u) dv |= 0xF0u;
                rd[pos] = (uint8_t)dv;
                k++;
            }
        }
    } else if (tag == 12u) {
        unsigned b, p0, p1;
        if ((size_t)(end - p) < 3u) return 0;
        b = p[0];
        p0 = b & 15u;
        p1 = b >> 4;
        if (p1 <= p0 || p1 >= n) return 0;
        rd[p0] = p[1];
        rd[p1] = p[2];
        p += 3;
    } else if (tag == 13u || tag == 14u) {
        unsigned k = tag == 13u ? 2u : 4u, bias = 1u << (k - 1u), esc = (1u << k) - 1u;
        unsigned nb = (k * n + 7u) >> 3;
        uint64_t v0, v1;
        if ((size_t)(end - p) < nb) return 0;
        memcpy(t, p, nb);
        p += nb;
        v0 = qn_unpack8(qn_ld64(t), k);
        v1 = qn_unpack8(qn_ld64(t + k), k);
        for (i = 0; i < n; i++) {
            unsigned code = (unsigned)((i < 8u ? v0 : v1) >> (8u * (i & 7u))) & 255u;
            if (code == esc) {
                if (p >= end) return 0;
                rd[i] = *p++;
            } else {
                rd[i] = (uint8_t)(code - bias);
            }
        }
    } else {
        unsigned b, w0, w1, m = n - 8u, nb1;
        uint64_t v0, v1;
        if (n <= 8u || p >= end) return 0;
        b = *p++;
        w0 = b & 15u;
        w1 = b >> 4;
        if (w0 > 8u || w1 > 8u) return 0;
        nb1 = (m * w1 + 7u) >> 3;
        if ((size_t)(end - p) < (size_t)w0 + nb1) return 0;
        memset(t, 0, sizeof t);
        memcpy(t, p, w0);
        v0 = qn_unpack8(qn_ld64(t), w0);
        p += w0;
        memset(t, 0, sizeof t);
        memcpy(t, p, nb1);
        v1 = qn_unpack8(qn_ld64(t), w1);
        p += nb1;
        if (w0) {
            uint64_t bias = (uint64_t)(1u << (w0 - 1u)) * QN_ONE;
            v0 = qn_sub8(v0, bias);
            for (i = 0; i < 8u; i++) rd[i] = (uint8_t)(v0 >> (8u * i));
        }
        if (w1) {
            uint64_t bias = (uint64_t)(1u << (w1 - 1u)) * QN_ONE;
            v1 = qn_sub8(v1, bias);
            for (i = 0; i < m; i++) rd[8u + i] = (uint8_t)(v1 >> (8u * i));
        }
    }
    if (pred) {
        for (i = 0; i < n; i++) dst[i] = (uint8_t)(up[i] + rd[i]);
    } else {
        unsigned v = prev;
        for (i = 0; i < n; i++) {
            v = (v + rd[i]) & 255u;
            dst[i] = (uint8_t)v;
        }
    }
    *pp = p;
    return 1;
}
static inline int qn_dec_blk(const uint8_t **pp, const uint8_t *end, uint32_t field, uint8_t *dst, uint32_t n,
    unsigned prev, const uint8_t *up) {
    if (n == 0u) return 1;
    if (n == 16u) return qn_dec16(pp, end, field >> 1, field & 1u, dst, up, prev);
    return qn_dec_tail(pp, end, field >> 1, field & 1u, dst, (unsigned)n, up, prev);
}
static inline int qn_alleq(const uint8_t *p, uint32_t n, unsigned v) {
    uint64_t vv = (uint64_t)v * QN_ONE;
    while (n >= 8u) {
        if (qn_ld64(p) != vv) return 0;
        p += 8;
        n -= 8u;
    }
    while (n--) if (*p++ != (uint8_t)v) return 0;
    return 1;
}
static inline int qn_eqn(const uint8_t *a, const uint8_t *b, uint32_t n) {
    while (n >= 8u) {
        if (qn_ld64(a) != qn_ld64(b)) return 0;
        a += 8;
        b += 8;
        n -= 8u;
    }
    while (n--) if (*a++ != *b++) return 0;
    return 1;
}
static inline void qn_flush_run(uint8_t **pp, uint32_t *pend, int *pkind) {
    uint32_t p = *pend;
    unsigned k = (unsigned)*pkind;
    while (p) {
        uint32_t c = p > 286u ? 286u : p;
        unsigned dir = (unsigned)(k == 2);
        if (c <= 30u) {
            *(*pp)++ = (uint8_t)(1u | (dir << 2) | (c << 3));
        } else {
            *(*pp)++ = (uint8_t)(1u | (dir << 2) | (31u << 3));
            *(*pp)++ = (uint8_t)(c - 31u);
        }
        p -= c;
    }
    *pend = 0;
    *pkind = 0;
}

/* Alpha subheader encoder. sy=2 keeps the original 4-block four-code layout; sy=1 uses two
 * blocks: am=3 1B single slot (2b am + 1b slot + 5b field), am=2 2B two fields. */
static inline void qn_enc_alpha(uint8_t **pp, const uint8_t *ar0, const uint8_t *ar1, unsigned pa0,
    unsigned pa1, uint32_t pw, uint32_t rows, uint32_t W, int have_up, unsigned sy) {
    uint8_t *p = *pp;
    if (have_up && qn_eqn(ar0, ar0 - W, pw) && (rows == 1u || qn_eqn(ar1, ar0, pw))) {
        *p++ = 0;
    } else if (qn_alleq(ar0, pw, ar0[0]) && (rows == 1u || qn_alleq(ar1, pw, ar0[0]))) {
        *p++ = 1;
        *p++ = ar0[0];
    } else {
        uint32_t n0 = pw < 16u ? pw : 16u, n1 = pw > 16u ? pw - 16u : 0u;
        unsigned mask = 0, k, j = 0;
        uint32_t af, ah;
        uint8_t *sp;
        if (!qn_alleq(ar0, n0, pa0)) mask |= 1u;
        if (n1 && !qn_alleq(ar0 + 16, n1, ar0[15])) mask |= 2u;
        if (sy == 2u) {
            if (rows == 2u && !qn_alleq(ar1, n0, pa1)) mask |= 4u;
            if (rows == 2u && n1 && !qn_alleq(ar1 + 16, n1, ar1[15])) mask |= 8u;
            k = (mask & 1u) + ((mask >> 1) & 1u) + ((mask >> 2) & 1u) + ((mask >> 3) & 1u);
            if (k >= 1u && k <= 2u) {
                sp = p;
                ah = 3u | (mask << 2);
                p += 2;
                if (mask & 1u) {
                    qn_enc_block(&p, &af, ar0, n0, pa0, have_up ? ar0 - W : 0);
                    ah |= af << (6u + 5u * j);
                    j++;
                }
                if (mask & 2u) {
                    qn_enc_block(&p, &af, ar0 + 16, n1, (unsigned)ar0[15], (have_up && n1) ? ar0 - W + 16 : 0);
                    ah |= af << (6u + 5u * j);
                    j++;
                }
                if (mask & 4u) {
                    qn_enc_block(&p, &af, ar1, n0, pa1, have_up ? ar0 : 0);
                    ah |= af << (6u + 5u * j);
                    j++;
                }
                if (mask & 8u) {
                    qn_enc_block(&p, &af, ar1 + 16, n1, (unsigned)ar1[15], (have_up && n1) ? ar0 + 16 : 0);
                    ah |= af << (6u + 5u * j);
                    j++;
                }
                sp[0] = (uint8_t)ah;
                sp[1] = (uint8_t)(ah >> 8);
            } else {
                uint32_t af4[4];
                sp = p;
                p += 3;
                qn_enc_block(&p, &af4[0], ar0, n0, pa0, (have_up && n0) ? ar0 - W : 0);
                qn_enc_block(&p, &af4[1], n1 ? ar0 + 16 : ar0, n1, n1 ? (unsigned)ar0[15] : pa0,
                    (have_up && n1) ? ar0 - W + 16 : 0);
                qn_enc_block(&p, &af4[2], rows == 2u ? ar1 : ar0, rows == 2u ? n0 : 0u, pa1,
                    (have_up && rows == 2u) ? ar0 : 0);
                qn_enc_block(&p, &af4[3], (rows == 2u && n1) ? ar1 + 16 : (rows == 2u ? ar1 : ar0), rows == 2u ? n1 : 0u,
                    (rows == 2u && n1) ? (unsigned)ar1[15] : pa1, (have_up && rows == 2u && n1) ? ar0 + 16 : 0);
                ah = 2u | (af4[0] << 2) | (af4[1] << 7) | (af4[2] << 12) | (af4[3] << 17);
                sp[0] = (uint8_t)ah;
                sp[1] = (uint8_t)(ah >> 8);
                sp[2] = (uint8_t)(ah >> 16);
            }
        } else {
            uint32_t af0, af1;
            k = (mask & 1u) + ((mask >> 1) & 1u);
            if (k == 1u) {
                sp = p;
                *p++ = (uint8_t)(3u | ((mask & 2u) ? 4u : 0u));
                if (mask & 1u) qn_enc_block(&p, &af, ar0, n0, pa0, have_up ? ar0 - W : 0);
                else qn_enc_block(&p, &af, ar0 + 16, n1, (unsigned)ar0[15], (have_up && n1) ? ar0 - W + 16 : 0);
                *sp = (uint8_t)(*sp | (af << 3));
            } else {
                sp = p;
                p += 2;
                qn_enc_block(&p, &af0, ar0, n0, pa0, have_up ? ar0 - W : 0);
                qn_enc_block(&p, &af1, n1 ? ar0 + 16 : ar0, n1, n1 ? (unsigned)ar0[15] : pa0,
                    (have_up && n1) ? ar0 - W + 16 : 0);
                ah = 2u | (af0 << 2) | (af1 << 7);
                sp[0] = (uint8_t)ah;
                sp[1] = (uint8_t)(ah >> 8);
            }
        }
    }
    *pp = p;
}

/* One Y row = left 16-sample block + right block; used by both sampling geometries. */
QN_INLINE void qn_enc_yrow(uint8_t **pp, uint32_t *hdr, unsigned shift, const uint8_t *row, uint32_t n0,
    uint32_t n1, unsigned py0, const uint8_t *up, unsigned fast) {
    uint32_t f;
    if (fast) {
        qn_enc16(pp, &f, row, py0, up);
        *hdr |= f << shift;
        qn_enc16(pp, &f, row + 16, (unsigned)row[15], up ? up + 16 : 0);
        *hdr |= f << (shift + 5u);
        return;
    }
    qn_enc_block(pp, &f, row, n0, py0, up);
    *hdr |= f << shift;
    qn_enc_block(pp, &f, n1 ? row + 16 : row, n1, n1 ? (unsigned)row[15] : py0, (up && n1) ? up + 16 : 0);
    *hdr |= f << (shift + 5u);
}

/* Sampling-specialized encoder loop (sy=2: 32x2 groups, 4Y+1U+1V; sy=1: 32x1, 2Y+1U+1V). */
QN_INLINE size_t qn_encode_sy(const uint8_t *raw, uint32_t W, uint32_t H, unsigned flags, uint8_t *out,
    unsigned sy) {
    uint32_t cw = (W + 1u) / 2u, ch = sy == 2u ? (H + 1u) / 2u : H, ngx = (W + 31u) / 32u;
    uint32_t gy, gx, run = 0, ngy = ch;
    uint64_t ysz = (uint64_t)W * H, csz = (uint64_t)cw * ch;
    int yuva = (flags & 0x10u) != 0;
    const uint8_t *Y = raw, *U = raw + ysz, *V = U + csz, *A = yuva ? V + csz : 0;
    uint8_t *p = out;
    int rkind = 0;
    for (gy = 0; gy < ngy; gy++) {
        uint32_t y0 = gy * sy, rows = (sy == 2u && y0 + 1u < H) ? 2u : 1u;
        int have_up = gy > 0;
        for (gx = 0; gx < ngx; gx++) {
            uint32_t x0 = gx * 32u, pw = (W - x0 < 32u) ? W - x0 : 32u;
            uint32_t xc = gx * 16u, nc = (cw - xc < 16u) ? cw - xc : 16u;
            uint32_t n0 = pw < 16u ? pw : 16u, n1 = pw > 16u ? pw - 16u : 0u;
            const uint8_t *yr0 = Y + (size_t)y0 * W + x0, *yr1 = rows == 2u ? yr0 + W : yr0;
            const uint8_t *ur = U + (size_t)gy * cw + xc, *vr = V + (size_t)gy * cw + xc;
            const uint8_t *ar0 = yuva ? A + (size_t)y0 * W + x0 : yr0;
            const uint8_t *ar1 = (yuva && rows == 2u) ? ar0 + W : ar0;
            unsigned py0 = gx ? yr0[-1] : 0u, py1 = (gx && rows == 2u) ? yr1[-1] : 0u;
            unsigned pu = gx ? ur[-1] : 0u, pv = gx ? vr[-1] : 0u;
            unsigned pa0 = (yuva && gx) ? ar0[-1] : 0u, pa1 = (yuva && gx && rows == 2u) ? ar1[-1] : 0u;
            int lz_yuv = qn_alleq(yr0, pw, py0)
                && (rows == 1u || qn_alleq(yr1, pw, py1))
                && qn_alleq(ur, nc, pu) && qn_alleq(vr, nc, pv);
            int a_left = 1, lz = lz_yuv, uz_yuv = 0, uz, yup = 0;
            if (lz_yuv && yuva) {
                a_left = qn_alleq(ar0, pw, pa0) && (rows == 1u || qn_alleq(ar1, pw, pa1));
                lz = a_left;
            }
            if (have_up && (!lz || rkind == 2)) {
                uz_yuv = qn_eqn(yr0, yr0 - W, pw)
                    && (rows == 1u || qn_eqn(yr1, yr0, pw))
                    && qn_eqn(ur, ur - cw, nc) && qn_eqn(vr, vr - cw, nc);
            }
            uz = uz_yuv;
            if (uz && yuva) {
                uz = qn_eqn(ar0, ar0 - W, pw) && (rows == 1u || qn_eqn(ar1, ar0, pw));
            }
            if (lz && !(uz && rkind == 2)) {
                if (rkind != 1) {
                    if (run) qn_flush_run(&p, &run, &rkind);
                    rkind = 1;
                }
                run++;
                continue;
            }
            if (uz && (rkind == 2 || !lz)) {
                if (rkind != 2) {
                    if (run) qn_flush_run(&p, &run, &rkind);
                    rkind = 2;
                }
                run++;
                continue;
            }
            if (run) qn_flush_run(&p, &run, &rkind);
            if (have_up && uz_yuv) yup = 1;
            if (lz_yuv || yup) {
                unsigned achg;
                if (yuva && !lz_yuv) {
                    a_left = qn_alleq(ar0, pw, pa0) && (rows == 1u || qn_alleq(ar1, pw, pa1));
                }
                achg = (yuva && !a_left) ? 1u : 0u;
                *p++ = (uint8_t)(2u | ((unsigned)yup << 4) | (achg << 3));
                if (achg) qn_enc_alpha(&p, ar0, ar1, pa0, pa1, pw, rows, W, have_up, sy);
                continue;
            }
            {
                uint8_t *hp = p;
                uint32_t hdr = 0, f;
                unsigned kind = 0;
                unsigned full = sy == 2u ? (pw == 32u && rows == 2u) : (pw == 32u), ush = sy == 2u ? 22u : 12u;
                p += sy == 2u ? 4u : 3u;
                qn_enc_yrow(&p, &hdr, 2u, yr0, n0, n1, py0, have_up ? yr0 - W : 0, full ? 1u : 0u);
                if (sy == 2u && rows == 2u) {
                    qn_enc_yrow(&p, &hdr, 12u, yr1, n0, n1, py1, have_up ? yr0 : 0, full ? 1u : 0u);
                }
                if (full) {
                    qn_enc16(&p, &f, ur, pu, have_up ? ur - cw : 0);
                    hdr |= f << ush;
                    qn_enc16(&p, &f, vr, pv, have_up ? vr - cw : 0);
                    hdr |= f << (ush + 5u);
                } else {
                    qn_enc_block(&p, &f, ur, nc, pu, have_up ? ur - cw : 0);
                    hdr |= f << ush;
                    qn_enc_block(&p, &f, vr, nc, pv, have_up ? vr - cw : 0);
                    hdr |= f << (ush + 5u);
                }
                if (yuva && !(qn_alleq(ar0, pw, pa0) && (rows == 1u || qn_alleq(ar1, pw, pa1)))) {
                    qn_enc_alpha(&p, ar0, ar1, pa0, pa1, pw, rows, W, have_up, sy);
                    kind = 3u;
                }
                hdr |= kind;
                if (sy == 2u) {
                    qn_wr32(hp, hdr);
                } else {
                    hp[0] = (uint8_t)hdr;
                    hp[1] = (uint8_t)(hdr >> 8);
                    hp[2] = (uint8_t)(hdr >> 16);
                }
            }
        }
    }
    if (run) qn_flush_run(&p, &run, &rkind);
    return (size_t)(p - out);
}

static inline int qn_fill_run(uint8_t *Y, uint8_t *U, uint8_t *V, uint8_t *A, uint32_t w, uint32_t h,
    uint32_t cw, uint32_t gy, uint32_t gx, unsigned kind, unsigned sy) {
    uint32_t x0 = gx * 32u, y0 = gy * sy, pw = (w - x0 < 32u) ? w - x0 : 32u;
    uint32_t xc = gx * 16u, rows = (sy == 2u && y0 + 1u < h) ? 2u : 1u, nc = (cw - xc < 16u) ? cw - xc : 16u;
    uint8_t *yr0 = Y + (size_t)y0 * w + x0, *yr1 = yr0 + w;
    uint8_t *ur = U + (size_t)gy * cw + xc, *vr = V + (size_t)gy * cw + xc;
    uint8_t *ar0 = A ? A + (size_t)y0 * w + x0 : 0, *ar1 = ar0 ? ar0 + w : 0;
    if (kind == 1u) {
        memset(yr0, gx ? yr0[-1] : 0, pw);
        if (rows == 2u) memset(yr1, gx ? yr1[-1] : 0, pw);
        memset(ur, gx ? ur[-1] : 0, nc);
        memset(vr, gx ? vr[-1] : 0, nc);
        if (ar0) {
            memset(ar0, gx ? ar0[-1] : 0, pw);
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

/* Alpha subheader decoder; sy=2 preserves the original 4-block grammar (with reserved bits
 * 22..23 of the am=2 header rejected); sy=1 decodes the two-block grammar. */
static inline int qn_dec_alpha(const uint8_t **pp, const uint8_t *end, uint8_t *ar0, uint8_t *ar1,
    uint32_t n0, uint32_t n1, uint32_t pw, uint32_t rows, uint32_t gx, int have_up, uint32_t W,
    unsigned pa0, unsigned pa1, unsigned sy) {
    const uint8_t *p = *pp;
    unsigned a0, am;
    if (p >= end) return 0;
    a0 = *p++;
    am = a0 & 3u;
    if (am == 0u) {
        if (a0 != 0u || !have_up) return 0;
        memcpy(ar0, ar0 - W, pw);
        if (rows == 2u) memcpy(ar1, ar0, pw);
    } else if (am == 1u) {
        unsigned av;
        if (a0 != 1u || p >= end) return 0;
        av = *p++;
        memset(ar0, (int)av, pw);
        if (rows == 2u) memset(ar1, (int)av, pw);
    } else if (sy == 2u) {
        if (am == 2u) {
            uint32_t ah;
            uint8_t *as1, *as2, *as3;
            if ((size_t)(end - p) < 2u) return 0;
            ah = a0 | ((uint32_t)p[0] << 8) | ((uint32_t)p[1] << 16);
            p += 2;
            if ((ah >> 22) != 0u) return 0;
            as1 = n1 ? ar0 + 16 : ar0;
            as2 = rows == 2u ? ar1 : ar0;
            as3 = (rows == 2u && n1) ? ar1 + 16 : as2;
            if (!qn_dec_blk(&p, end, (ah >> 2) & 31u, ar0, n0, pa0, have_up ? ar0 - W : 0)) return 0;
            if (!qn_dec_blk(&p, end, (ah >> 7) & 31u, as1, n1, n1 ? (unsigned)ar0[15] : 0u,
                (have_up && n1) ? ar0 - W + 16 : 0)) return 0;
            if (!qn_dec_blk(&p, end, (ah >> 12) & 31u, as2, rows == 2u ? n0 : 0u,
                (rows == 2u && gx) ? pa1 : 0u, have_up ? ar0 : 0)) return 0;
            if (!qn_dec_blk(&p, end, (ah >> 17) & 31u, as3, rows == 2u ? n1 : 0u,
                (rows == 2u && n1) ? (unsigned)ar1[15] : 0u,
                (have_up && rows == 2u && n1) ? ar0 + 16 : 0)) return 0;
        } else {
            unsigned mask = (a0 >> 2) & 15u, k, j = 0, slot, ah;
            k = (mask & 1u) + ((mask >> 1) & 1u) + ((mask >> 2) & 1u) + ((mask >> 3) & 1u);
            if (mask == 0u || k > 2u || p >= end) return 0;
            ah = a0 | ((unsigned)*p++ << 8);
            if (k == 1u && (ah >> 11) != 0u) return 0;
            for (slot = 0; slot < 4u; slot++) {
                uint8_t *dst;
                uint32_t nn, fld = 0;
                unsigned pv;
                const uint8_t *up;
                if (mask & (1u << slot)) {
                    fld = (ah >> (6u + 5u * j)) & 31u;
                    j++;
                }
                if (slot == 0u) {
                    dst = ar0;
                    nn = n0;
                    pv = pa0;
                    up = have_up ? ar0 - W : 0;
                } else if (slot == 1u) {
                    dst = n1 ? ar0 + 16 : ar0;
                    nn = n1;
                    pv = n1 ? (unsigned)ar0[15] : 0u;
                    up = (have_up && n1) ? ar0 - W + 16 : 0;
                } else if (slot == 2u) {
                    dst = rows == 2u ? ar1 : ar0;
                    nn = rows == 2u ? n0 : 0u;
                    pv = (rows == 2u && gx) ? pa1 : 0u;
                    up = have_up ? ar0 : 0;
                } else {
                    dst = (rows == 2u && n1) ? ar1 + 16 : (rows == 2u ? ar1 : ar0);
                    nn = rows == 2u ? n1 : 0u;
                    pv = (rows == 2u && n1) ? (unsigned)ar1[15] : 0u;
                    up = (have_up && rows == 2u && n1) ? ar0 + 16 : 0;
                }
                if (!qn_dec_blk(&p, end, fld, dst, nn, pv, up)) return 0;
            }
        }
    } else if (am == 2u) {
        uint32_t ah;
        if (p >= end) return 0;
        ah = a0 | ((uint32_t)*p++ << 8);
        if ((ah >> 12) != 0u) return 0;
        if (!n1 && ((ah >> 7) & 31u)) return 0;
        if (!qn_dec_blk(&p, end, (ah >> 2) & 31u, ar0, n0, pa0, have_up ? ar0 - W : 0)) return 0;
        if (!qn_dec_blk(&p, end, (ah >> 7) & 31u, n1 ? ar0 + 16 : ar0, n1, n1 ? (unsigned)ar0[15] : 0u,
            (have_up && n1) ? ar0 - W + 16 : 0)) return 0;
    } else {
        unsigned slot = (a0 >> 2) & 1u, fld = a0 >> 3;
        if (slot && !n1) return 0;
        if (!qn_dec_blk(&p, end, slot ? 0u : fld, ar0, n0, pa0, have_up ? ar0 - W : 0)) return 0;
        if (!qn_dec_blk(&p, end, slot ? fld : 0u, n1 ? ar0 + 16 : ar0, n1, n1 ? (unsigned)ar0[15] : 0u,
            (have_up && n1) ? ar0 - W + 16 : 0)) return 0;
    }
    *pp = p;
    return 1;
}

QN_INLINE int qn_dec_yrow(const uint8_t **pp, const uint8_t *end, uint32_t f0, uint32_t f1, uint8_t *row,
    uint32_t n0, uint32_t n1, unsigned prev0, const uint8_t *up) {
    uint8_t *s1 = n1 ? row + 16 : row;
    if (!qn_dec_blk(pp, end, f0, row, n0, prev0, up)) return 0;
    if (!qn_dec_blk(pp, end, f1, s1, n1, n1 ? (unsigned)row[15] : 0u, (up && n1) ? up + 16 : 0)) return 0;
    return 1;
}
QN_INLINE int qn_dec_uv(const uint8_t **pp, const uint8_t *end, uint32_t fu, uint32_t fv, uint8_t *ur,
    uint8_t *vr, uint32_t nc, uint32_t gx, int have_up, uint32_t cw) {
    if (!qn_dec_blk(pp, end, fu, ur, nc, gx ? (unsigned)ur[-1] : 0u, have_up ? ur - cw : 0)) return 0;
    if (!qn_dec_blk(pp, end, fv, vr, nc, gx ? (unsigned)vr[-1] : 0u, have_up ? vr - cw : 0)) return 0;
    return 1;
}

/* Sampling-specialized decoder loop. */
QN_INLINE int qn_decode_sy(const uint8_t *in, size_t in_len, uint32_t W, uint32_t H, unsigned flags,
    uint8_t *pix, unsigned sy) {
    uint32_t cw = (W + 1u) / 2u, ch = sy == 2u ? (H + 1u) / 2u : H, ngx = (W + 31u) / 32u;
    uint32_t gy, gx, run = 0, ngy = ch;
    uint64_t ysz = (uint64_t)W * H, csz = (uint64_t)cw * ch;
    int yuva = (flags & 0x10u) != 0;
    uint8_t *Y = pix, *U = Y + ysz, *V = U + csz, *A = yuva ? V + csz : 0;
    const uint8_t *p = in, *end = in + in_len;
    unsigned run_kind = 0;
    for (gy = 0; gy < ngy; gy++) {
        uint32_t y0 = gy * sy, rows = (sy == 2u && y0 + 1u < H) ? 2u : 1u;
        int have_up = gy > 0;
        for (gx = 0; gx < ngx; gx++) {
            uint32_t x0 = gx * 32u, pw = (W - x0 < 32u) ? W - x0 : 32u;
            uint32_t n0 = pw < 16u ? pw : 16u, n1 = pw > 16u ? pw - 16u : 0u;
            uint32_t xc = gx * 16u, nc = (cw - xc < 16u) ? cw - xc : 16u;
            uint8_t *yr0 = Y + (size_t)y0 * W + x0, *yr1 = yr0 + W;
            uint8_t *ur = U + (size_t)gy * cw + xc, *vr = V + (size_t)gy * cw + xc;
            uint8_t *ar0 = yuva ? A + (size_t)y0 * W + x0 : 0, *ar1 = ar0 ? ar0 + W : 0;
            unsigned tok, kind;
            uint32_t hdr;
            if (run) {
                if (!qn_fill_run(Y, U, V, A, W, H, cw, gy, gx, run_kind, sy)) return 1;
                run--;
                continue;
            }
            if (p >= end) return 1;
            tok = *p++;
            kind = tok & 3u;
            if (kind == 1u) {
                unsigned dir = (tok >> 2) & 1u, cnt = tok >> 3;
                if (cnt == 0u) return 1;
                if (cnt == 31u) {
                    if (p >= end) return 1;
                    cnt = 31u + *p++;
                }
                run = cnt - 1u;
                run_kind = dir ? 2u : 1u;
                if (!qn_fill_run(Y, U, V, A, W, H, cw, gy, gx, run_kind, sy)) return 1;
                continue;
            }
            if (kind == 2u) {
                unsigned achg = (tok >> 3) & 1u, yup = (tok >> 4) & 1u;
                if ((tok & 0xE4u) || (achg && !yuva) || (yup && gy == 0u)) return 1;
                if (!qn_fill_run(Y, U, V, 0, W, H, cw, gy, gx, yup ? 2u : 1u, sy)) return 1;
                if (yuva) {
                    unsigned pa0 = gx ? (unsigned)ar0[-1] : 0u, pa1 = (gx && rows == 2u) ? (unsigned)ar1[-1] : 0u;
                    if (achg) {
                        if (!qn_dec_alpha(&p, end, ar0, ar1, n0, n1, pw, rows, gx, have_up, W, pa0, pa1, sy)) return 1;
                    } else {
                        memset(ar0, pa0, pw);
                        if (rows == 2u) memset(ar1, pa1, pw);
                    }
                }
                continue;
            }
            if (kind == 3u && !yuva) return 1;
            if (sy == 2u) {
                if ((size_t)(end - p) < 3u) return 1;
                hdr = (uint32_t)tok | ((uint32_t)p[0] << 8) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 24);
                p += 3;
            } else {
                if ((size_t)(end - p) < 2u) return 1;
                hdr = (uint32_t)tok | ((uint32_t)p[0] << 8) | ((uint32_t)p[1] << 16);
                if ((hdr >> 22) != 0u) return 1;
                p += 2;
            }
            {
                unsigned ush = sy == 2u ? 22u : 12u;
                if (!qn_dec_yrow(&p, end, (hdr >> 2) & 31u, (hdr >> 7) & 31u, yr0, n0, n1,
                    gx ? (unsigned)yr0[-1] : 0u, have_up ? yr0 - W : 0)) return 1;
                if (sy == 2u && !qn_dec_yrow(&p, end, (hdr >> 12) & 31u, (hdr >> 17) & 31u,
                    rows == 2u ? yr1 : yr0, rows == 2u ? n0 : 0u, rows == 2u ? n1 : 0u,
                    (rows == 2u && gx) ? (unsigned)yr1[-1] : 0u, have_up ? yr0 : 0)) return 1;
                if (!qn_dec_uv(&p, end, (hdr >> ush) & 31u, (hdr >> (ush + 5u)) & 31u, ur, vr, nc, gx,
                    have_up, cw)) return 1;
            }
            if (yuva) {
                unsigned pa0 = gx ? (unsigned)ar0[-1] : 0u, pa1 = (gx && rows == 2u) ? (unsigned)ar1[-1] : 0u;
                if (kind == 0u) {
                    memset(ar0, pa0, pw);
                    if (rows == 2u) memset(ar1, pa1, pw);
                } else if (!qn_dec_alpha(&p, end, ar0, ar1, n0, n1, pw, rows, gx, have_up, W, pa0, pa1, sy)) {
                    return 1;
                }
            }
        }
    }
    if (run != 0u) return 1;
    if (p != end) return 2;
    return 0;
}

/* ---- 4:4:4 experimental geometries: full-resolution Y/U/V/A planes, cw=W, ch=H ---- */
QN_INLINE int qn_fill_run444(uint8_t *Y, uint8_t *U, uint8_t *V, uint8_t *A, uint32_t w,
    uint32_t gy, uint32_t gx, unsigned kind, unsigned gw) {
    uint32_t x0 = gx * gw, pw = (w - x0 < gw) ? w - x0 : gw;
    uint8_t *yr = Y + (size_t)gy * w + x0, *ur = U + (size_t)gy * w + x0;
    uint8_t *vr = V + (size_t)gy * w + x0, *ar = A ? A + (size_t)gy * w + x0 : 0;
    if (kind == 1u) {
        memset(yr, gx ? yr[-1] : 0, pw);
        memset(ur, gx ? ur[-1] : 0, pw);
        memset(vr, gx ? vr[-1] : 0, pw);
        if (ar) memset(ar, gx ? ar[-1] : 0, pw);
        return 1;
    }
    if (kind == 2u) {
        if (gy == 0u) return 0;
        memcpy(yr, yr - w, pw);
        memcpy(ur, ur - w, pw);
        memcpy(vr, vr - w, pw);
        if (ar) memcpy(ar, ar - w, pw);
        return 1;
    }
    return 0;
}
/* 32x1 six-block geometry: 4 B header = 2b kind + Y0,Y1,U0,U1,V0,V1 (5b each, no spare bits);
 * Y/U/V payload order is Y0 Y1 U0 U1 V0 V1, then the 2-block alpha subheader when kind=3. */
static size_t qn_encode_444_32(const uint8_t *raw, uint32_t W, uint32_t H, unsigned flags, uint8_t *out) {
    uint32_t ngx = (W + 31u) / 32u, gy, gx, run = 0;
    uint64_t px = (uint64_t)W * H;
    int yuva = (flags & 0x10u) != 0;
    const uint8_t *Y = raw, *U = raw + px, *V = U + px, *A = yuva ? V + px : 0;
    uint8_t *p = out;
    int rkind = 0;
    for (gy = 0; gy < H; gy++) {
        int have_up = gy > 0;
        for (gx = 0; gx < ngx; gx++) {
            uint32_t x0 = gx * 32u, pw = (W - x0 < 32u) ? W - x0 : 32u;
            uint32_t n0 = pw < 16u ? pw : 16u, n1 = pw > 16u ? pw - 16u : 0u;
            const uint8_t *yr = Y + (size_t)gy * W + x0, *ur = U + (size_t)gy * W + x0;
            const uint8_t *vr = V + (size_t)gy * W + x0, *ar = yuva ? A + (size_t)gy * W + x0 : yr;
            unsigned py = gx ? yr[-1] : 0u, pu = gx ? ur[-1] : 0u, pv = gx ? vr[-1] : 0u;
            unsigned pa = (yuva && gx) ? ar[-1] : 0u;
            int lz_yuv = qn_alleq(yr, pw, py) && qn_alleq(ur, pw, pu) && qn_alleq(vr, pw, pv);
            int a_left = 1, lz = lz_yuv, uz_yuv = 0, uz, yup = 0;
            if (lz_yuv && yuva) { a_left = qn_alleq(ar, pw, pa); lz = a_left; }
            if (have_up && (!lz || rkind == 2)) {
                uz_yuv = qn_eqn(yr, yr - W, pw) && qn_eqn(ur, ur - W, pw) && qn_eqn(vr, vr - W, pw);
            }
            uz = uz_yuv;
            if (uz && yuva) uz = qn_eqn(ar, ar - W, pw);
            if (lz && !(uz && rkind == 2)) {
                if (rkind != 1) {
                    if (run) qn_flush_run(&p, &run, &rkind);
                    rkind = 1;
                }
                run++;
                continue;
            }
            if (uz && (rkind == 2 || !lz)) {
                if (rkind != 2) {
                    if (run) qn_flush_run(&p, &run, &rkind);
                    rkind = 2;
                }
                run++;
                continue;
            }
            if (run) qn_flush_run(&p, &run, &rkind);
            if (have_up && uz_yuv) yup = 1;
            if (lz_yuv || yup) {
                unsigned achg;
                if (yuva && !lz_yuv) a_left = qn_alleq(ar, pw, pa);
                achg = (yuva && !a_left) ? 1u : 0u;
                *p++ = (uint8_t)(2u | ((unsigned)yup << 4) | (achg << 3));
                if (achg) qn_enc_alpha(&p, ar, ar, pa, pa, pw, 1u, W, have_up, 1u);
                continue;
            }
            {
                uint8_t *hp = p;
                uint32_t hdr = 0;
                unsigned kind = 0, full = pw == 32u;
                p += 4;
                qn_enc_yrow(&p, &hdr, 2u, yr, n0, n1, py, have_up ? yr - W : 0, full ? 1u : 0u);
                qn_enc_yrow(&p, &hdr, 12u, ur, n0, n1, pu, have_up ? ur - W : 0, full ? 1u : 0u);
                qn_enc_yrow(&p, &hdr, 22u, vr, n0, n1, pv, have_up ? vr - W : 0, full ? 1u : 0u);
                if (yuva && !qn_alleq(ar, pw, pa)) {
                    qn_enc_alpha(&p, ar, ar, pa, pa, pw, 1u, W, have_up, 1u);
                    kind = 3u;
                }
                hdr |= kind;
                qn_wr32(hp, hdr);
            }
        }
    }
    if (run) qn_flush_run(&p, &run, &rkind);
    return (size_t)(p - out);
}
QN_INLINE int qn_decode_444_32(const uint8_t *in, size_t in_len, uint32_t W, uint32_t H, unsigned flags, uint8_t *pix) {
    uint32_t ngx = (W + 31u) / 32u, gy, gx, run = 0;
    uint64_t px = (uint64_t)W * H;
    int yuva = (flags & 0x10u) != 0;
    uint8_t *Y = pix, *U = Y + px, *V = U + px, *A = yuva ? V + px : 0;
    const uint8_t *p = in, *end = in + in_len;
    unsigned run_kind = 0;
    for (gy = 0; gy < H; gy++) {
        int have_up = gy > 0;
        for (gx = 0; gx < ngx; gx++) {
            uint32_t x0 = gx * 32u, pw = (W - x0 < 32u) ? W - x0 : 32u;
            uint32_t n0 = pw < 16u ? pw : 16u, n1 = pw > 16u ? pw - 16u : 0u;
            uint8_t *yr = Y + (size_t)gy * W + x0, *ur = U + (size_t)gy * W + x0;
            uint8_t *vr = V + (size_t)gy * W + x0, *ar = yuva ? A + (size_t)gy * W + x0 : 0;
            unsigned tok, kind;
            uint32_t hdr;
            if (run) {
                if (!qn_fill_run444(Y, U, V, A, W, gy, gx, run_kind, 32u)) return 1;
                run--;
                continue;
            }
            if (p >= end) return 1;
            tok = *p++;
            kind = tok & 3u;
            if (kind == 1u) {
                unsigned dir = (tok >> 2) & 1u, cnt = tok >> 3;
                if (cnt == 0u) return 1;
                if (cnt == 31u) {
                    if (p >= end) return 1;
                    cnt = 31u + *p++;
                }
                run = cnt - 1u;
                run_kind = dir ? 2u : 1u;
                if (!qn_fill_run444(Y, U, V, A, W, gy, gx, run_kind, 32u)) return 1;
                continue;
            }
            if (kind == 2u) {
                unsigned achg = (tok >> 3) & 1u, yup = (tok >> 4) & 1u;
                if ((tok & 0xE4u) || (achg && !yuva) || (yup && gy == 0u)) return 1;
                if (!qn_fill_run444(Y, U, V, 0, W, gy, gx, yup ? 2u : 1u, 32u)) return 1;
                if (yuva) {
                    unsigned pa = gx ? (unsigned)ar[-1] : 0u;
                    if (achg) {
                        if (!qn_dec_alpha(&p, end, ar, ar, n0, n1, pw, 1u, gx, have_up, W, pa, pa, 1u)) return 1;
                    } else {
                        memset(ar, (int)pa, pw);
                    }
                }
                continue;
            }
            if (kind == 3u && !yuva) return 1;
            if ((size_t)(end - p) < 3u) return 1;
            hdr = (uint32_t)tok | ((uint32_t)p[0] << 8) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 24);
            p += 3;
            if (!n1 && (((hdr >> 7) & 31u) || ((hdr >> 17) & 31u) || ((hdr >> 27) & 31u))) return 1;
            if (!qn_dec_yrow(&p, end, (hdr >> 2) & 31u, (hdr >> 7) & 31u, yr, n0, n1,
                gx ? (unsigned)yr[-1] : 0u, have_up ? yr - W : 0)) return 1;
            if (!qn_dec_yrow(&p, end, (hdr >> 12) & 31u, (hdr >> 17) & 31u, ur, n0, n1,
                gx ? (unsigned)ur[-1] : 0u, have_up ? ur - W : 0)) return 1;
            if (!qn_dec_yrow(&p, end, (hdr >> 22) & 31u, (hdr >> 27) & 31u, vr, n0, n1,
                gx ? (unsigned)vr[-1] : 0u, have_up ? vr - W : 0)) return 1;
            if (yuva) {
                unsigned pa = gx ? (unsigned)ar[-1] : 0u;
                if (kind == 0u) {
                    memset(ar, (int)pa, pw);
                } else if (!qn_dec_alpha(&p, end, ar, ar, n0, n1, pw, 1u, gx, have_up, W, pa, pa, 1u)) {
                    return 1;
                }
            }
        }
    }
    if (run != 0u) return 1;
    if (p != end) return 2;
    return 0;
}
/* ---- RGB24 / RGBA32 (flags 0x00 / 0x24) on the 32x1 six-block geometry ----
 * The 16-sample block codec above is used unchanged. Packed pixels are transposed group-wise
 * into 3 (or 4) 32-sample component planes. QN_RGB_K1=1 (default) maps (R,G,B) to
 * (G, R-G, B-G) mod 256; QN_RGB_K1=0 stores independent (R,G,B). Alpha is passed through
 * unchanged and uses the two-block sy=1 alpha subheader. Prediction, zero-runs and UP are
 * evaluated on the transformed planes; one rolling 3W/4W byte buffer holds the transformed
 * previous row and is overwritten group-by-group with the current row, so the encoder never
 * re-reads the input and the decoder never needs a second pass. */
#ifndef QN_RGB_K1
#define QN_RGB_K1 1
#endif
#ifndef QN_RGB_UP
#define QN_RGB_UP 1
#endif

QN_INLINE void qn_rgb_ld4(uint32_t x0, uint32_t x1, uint32_t x2, uint32_t x3, uint32_t *R,
    uint32_t *G, uint32_t *B, uint32_t *A) {
    uint32_t t0 = (x0 & 0x00FF00FFu) | ((x1 & 0x00FF00FFu) << 8);
    uint32_t t1 = ((x0 >> 8) & 0x00FF00FFu) | (x1 & 0xFF00FF00u);
    uint32_t t2 = (x2 & 0x00FF00FFu) | ((x3 & 0x00FF00FFu) << 8);
    uint32_t t3 = ((x2 >> 8) & 0x00FF00FFu) | (x3 & 0xFF00FF00u);
    *R = (t0 & 0xFFFFu) | ((t2 & 0xFFFFu) << 16);
    *B = (t0 >> 16) | (t2 & 0xFFFF0000u);
    *G = (t1 & 0xFFFFu) | ((t3 & 0xFFFFu) << 16);
    *A = (t1 >> 16) | (t3 & 0xFFFF0000u);
}
QN_INLINE void qn_rgb_st4(uint32_t R, uint32_t G, uint32_t B, uint32_t A, uint32_t *px) {
    uint32_t t0 = (R & 0xFFFFu) | ((B & 0xFFFFu) << 16);
    uint32_t t1 = (G & 0xFFFFu) | ((A & 0xFFFFu) << 16);
    uint32_t t2 = (R >> 16) | (B & 0xFFFF0000u);
    uint32_t t3 = (G >> 16) | (A & 0xFFFF0000u);
    px[0] = (t0 & 0x00FF00FFu) | ((t1 & 0x00FF00FFu) << 8);
    px[1] = ((t0 >> 8) & 0x00FF00FFu) | (t1 & 0xFF00FF00u);
    px[2] = (t2 & 0x00FF00FFu) | ((t3 & 0x00FF00FFu) << 8);
    px[3] = ((t2 >> 8) & 0x00FF00FFu) | (t3 & 0xFF00FF00u);
}
QN_INLINE void qn_rgb_load(const uint8_t *src, uint32_t n, int alpha, uint8_t t[4][32]) {
    uint8_t r[32], g[32], b[32], a[32];
    uint32_t i;
    memset(r, 0, sizeof r); memset(g, 0, sizeof g); memset(b, 0, sizeof b); memset(a, 0, sizeof a);
    if (alpha) {
        for (i = 0; i + 4u <= n; i += 4u) {
            uint32_t x0, x1, x2, x3, v0, v1, v2, v3;
            memcpy(&x0, src + 4u * i, 4); memcpy(&x1, src + 4u * i + 4u, 4);
            memcpy(&x2, src + 4u * i + 8u, 4); memcpy(&x3, src + 4u * i + 12u, 4);
            qn_rgb_ld4(x0, x1, x2, x3, &v0, &v1, &v2, &v3);
            memcpy(r + i, &v0, 4); memcpy(g + i, &v1, 4);
            memcpy(b + i, &v2, 4); memcpy(a + i, &v3, 4);
        }
        for (; i < n; i++) {
            const uint8_t *s = src + 4u * i;
            r[i] = s[0]; g[i] = s[1]; b[i] = s[2]; a[i] = s[3];
        }
    } else {
        for (i = 0; i < n; i++) {
            const uint8_t *s = src + 3u * i;
            r[i] = s[0]; g[i] = s[1]; b[i] = s[2];
        }
    }
#if QN_RGB_K1
    for (i = 0; i < 32u; i += 8u) {
        uint64_t vr = qn_ld64(r + i), vg = qn_ld64(g + i), vb = qn_ld64(b + i);
        qn_st64(t[0] + i, vg);
        qn_st64(t[1] + i, qn_sub8(vr, vg));
        qn_st64(t[2] + i, qn_sub8(vb, vg));
    }
#else
    memcpy(t[0], r, 32); memcpy(t[1], g, 32); memcpy(t[2], b, 32);
#endif
    if (alpha) memcpy(t[3], a, 32);
}
QN_INLINE void qn_rgb_store(uint8_t *dst, uint8_t t[4][32], uint32_t n, int alpha) {
    uint8_t r[32], g[32], b[32], a[32];
    uint32_t i;
    memset(r, 0, sizeof r); memset(g, 0, sizeof g); memset(b, 0, sizeof b); memset(a, 0, sizeof a);
#if QN_RGB_K1
    for (i = 0; i < 32u; i += 8u) {
        uint64_t c0 = qn_ld64(t[0] + i), c1 = qn_ld64(t[1] + i), c2 = qn_ld64(t[2] + i);
        qn_st64(g + i, c0);
        qn_st64(r + i, qn_add8(c1, c0));
        qn_st64(b + i, qn_add8(c2, c0));
    }
#else
    memcpy(r, t[0], 32); memcpy(g, t[1], 32); memcpy(b, t[2], 32);
#endif
    if (alpha) memcpy(a, t[3], 32);
    if (alpha) {
        for (i = 0; i + 4u <= n; i += 4u) {
            uint32_t R, G, B, A, px[4];
            memcpy(&R, r + i, 4); memcpy(&G, g + i, 4);
            memcpy(&B, b + i, 4); memcpy(&A, a + i, 4);
            qn_rgb_st4(R, G, B, A, px);
            memcpy(dst + 4u * i, px, 16);
        }
        for (; i < n; i++) {
            uint8_t *d = dst + 4u * i;
            d[0] = r[i]; d[1] = g[i]; d[2] = b[i]; d[3] = a[i];
        }
    } else {
        for (i = 0; i < n; i++) {
            uint8_t *d = dst + 3u * i;
            d[0] = r[i]; d[1] = g[i]; d[2] = b[i];
        }
    }
}
/* Two-block alpha subheader (the sy=1 grammar of QNC4) with an explicit up pointer. */
QN_INLINE void qn_enc_alpha_rgb(uint8_t **pp, const uint8_t *a, unsigned pa, uint32_t pw,
    const uint8_t *up, int have_up) {
    uint8_t *p = *pp;
    if (have_up && qn_eqn(a, up, pw)) {
        *p++ = 0;
    } else if (qn_alleq(a, pw, a[0])) {
        *p++ = 1;
        *p++ = a[0];
    } else {
        uint32_t n0 = pw < 16u ? pw : 16u, n1 = pw > 16u ? pw - 16u : 0u, af;
        uint8_t *sp;
        unsigned mask = 0, k;
        if (!qn_alleq(a, n0, pa)) mask |= 1u;
        if (n1 && !qn_alleq(a + 16, n1, a[15])) mask |= 2u;
        k = (mask & 1u) + ((mask >> 1) & 1u);
        if (k == 1u) {
            sp = p;
            *p++ = (uint8_t)(3u | ((mask & 2u) ? 4u : 0u));
            if (mask & 1u) qn_enc_block(&p, &af, a, n0, pa, have_up ? up : 0);
            else qn_enc_block(&p, &af, a + 16, n1, (unsigned)a[15], (have_up && n1) ? up + 16 : 0);
            *sp = (uint8_t)(*sp | (af << 3));
        } else {
            uint32_t af0, af1, ah;
            sp = p;
            p += 2;
            qn_enc_block(&p, &af0, a, n0, pa, have_up ? up : 0);
            qn_enc_block(&p, &af1, n1 ? a + 16 : a, n1, n1 ? (unsigned)a[15] : pa,
                (have_up && n1) ? up + 16 : 0);
            ah = 2u | (af0 << 2) | (af1 << 7);
            sp[0] = (uint8_t)ah; sp[1] = (uint8_t)(ah >> 8);
        }
    }
    *pp = p;
}
QN_INLINE int qn_dec_alpha_rgb(const uint8_t **pp, const uint8_t *end, uint8_t *a, uint32_t n0,
    uint32_t n1, uint32_t pw, unsigned pa, const uint8_t *up, int have_up) {
    const uint8_t *p = *pp;
    unsigned a0, am;
    if (p >= end) return 0;
    a0 = *p++;
    am = a0 & 3u;
    if (am == 0u) {
        if (a0 != 0u || !have_up) return 0;
        memcpy(a, up, pw);
    } else if (am == 1u) {
        unsigned av;
        if (a0 != 1u || p >= end) return 0;
        av = *p++;
        memset(a, (int)av, pw);
    } else if (am == 2u) {
        uint32_t ah;
        if (p >= end) return 0;
        ah = a0 | ((uint32_t)*p++ << 8);
        if ((ah >> 12) != 0u) return 0;
        if (!n1 && ((ah >> 7) & 31u)) return 0;
        if (!qn_dec_blk(&p, end, (ah >> 2) & 31u, a, n0, pa, have_up ? up : 0)) return 0;
        if (!qn_dec_blk(&p, end, (ah >> 7) & 31u, n1 ? a + 16 : a, n1, n1 ? (unsigned)a[15] : 0u,
            (have_up && n1) ? up + 16 : 0)) return 0;
    } else {
        unsigned slot = (a0 >> 2) & 1u, fld = a0 >> 3;
        if (slot && !n1) return 0;
        if (!qn_dec_blk(&p, end, slot ? 0u : fld, a, n0, pa, have_up ? up : 0)) return 0;
        if (!qn_dec_blk(&p, end, slot ? fld : 0u, n1 ? a + 16 : a, n1, n1 ? (unsigned)a[15] : 0u,
            (have_up && n1) ? up + 16 : 0)) return 0;
    }
    *pp = p;
    return 1;
}
static size_t qn_encode_rgb_32(const uint8_t *raw, uint32_t W, uint32_t H, unsigned flags, uint8_t *out) {
    uint32_t ngx = (W + 31u) / 32u, gy, gx, run = 0;
    int alpha = (flags & 0x04u) != 0;
    size_t stride = alpha ? 4u : 3u, pm = (size_t)(alpha ? 4u : 3u) * W;
    uint8_t *rb = (uint8_t *)calloc(pm ? pm : 1u, 1u);
    uint8_t t[4][32];
    uint8_t *p = out;
    int rkind = 0;
    if (!rb) return 0u;
    for (gy = 0; gy < H; gy++) {
        int have_up = QN_RGB_UP && gy > 0;
        const uint8_t *row = raw + (size_t)gy * W * stride;
        for (gx = 0; gx < ngx; gx++) {
            uint32_t x0 = gx * 32u, pw = (W - x0 < 32u) ? W - x0 : 32u;
            uint32_t n0 = pw < 16u ? pw : 16u, n1 = pw > 16u ? pw - 16u : 0u;
            unsigned py = gx ? (unsigned)rb[x0 - 1u] : 0u;
            unsigned pu = gx ? (unsigned)rb[W + x0 - 1u] : 0u;
            unsigned pv = gx ? (unsigned)rb[2u * W + x0 - 1u] : 0u;
            unsigned pa = (alpha && gx) ? (unsigned)rb[3u * W + x0 - 1u] : 0u;
            const uint8_t *up0 = have_up ? rb + x0 : 0;
            const uint8_t *up1 = have_up ? rb + W + x0 : 0;
            const uint8_t *up2 = have_up ? rb + 2u * W + x0 : 0;
            const uint8_t *up3 = (have_up && alpha) ? rb + 3u * W + x0 : 0;
            int lz_yuv, a_left = 1, lz, uz_yuv = 0, uz, yup = 0;
            qn_rgb_load(row + (size_t)x0 * stride, pw, alpha, t);
            lz_yuv = qn_alleq(t[0], pw, py) && qn_alleq(t[1], pw, pu) && qn_alleq(t[2], pw, pv);
            lz = lz_yuv;
            if (lz_yuv && alpha) { a_left = qn_alleq(t[3], pw, pa); lz = a_left; }
            if (have_up && (!lz || rkind == 2)) {
                uz_yuv = qn_eqn(t[0], up0, pw) && qn_eqn(t[1], up1, pw) && qn_eqn(t[2], up2, pw);
            }
            uz = uz_yuv;
            if (uz && alpha) uz = qn_eqn(t[3], up3, pw);
            if (lz && !(uz && rkind == 2)) {
                if (rkind != 1) { if (run) qn_flush_run(&p, &run, &rkind); rkind = 1; }
                run++;
                memset(rb + x0, py, pw);
                memset(rb + W + x0, pu, pw);
                memset(rb + 2u * W + x0, pv, pw);
                if (alpha) memset(rb + 3u * W + x0, pa, pw);
                continue;
            }
            if (uz && (rkind == 2 || !lz)) {
                if (rkind != 2) { if (run) qn_flush_run(&p, &run, &rkind); rkind = 2; }
                run++;
                continue;
            }
            if (run) qn_flush_run(&p, &run, &rkind);
            if (have_up && uz_yuv) yup = 1;
            if (lz_yuv || yup) {
                unsigned achg;
                if (alpha && !lz_yuv) a_left = qn_alleq(t[3], pw, pa);
                achg = (alpha && !a_left) ? 1u : 0u;
                *p++ = (uint8_t)(2u | ((unsigned)yup << 4) | (achg << 3));
                if (achg) qn_enc_alpha_rgb(&p, t[3], pa, pw, up3, have_up);
                if (!yup) {
                    memset(rb + x0, py, pw);
                    memset(rb + W + x0, pu, pw);
                    memset(rb + 2u * W + x0, pv, pw);
                }
                if (alpha) {
                    if (achg) memcpy(rb + 3u * W + x0, t[3], pw);
                    else memset(rb + 3u * W + x0, pa, pw);
                }
                continue;
            }
            {
                uint8_t *hp = p;
                uint32_t hdr = 0;
                unsigned kind = 0, full = pw == 32u;
                p += 4;
                qn_enc_yrow(&p, &hdr, 2u, t[0], n0, n1, py, up0, full ? 1u : 0u);
                qn_enc_yrow(&p, &hdr, 12u, t[1], n0, n1, pu, up1, full ? 1u : 0u);
                qn_enc_yrow(&p, &hdr, 22u, t[2], n0, n1, pv, up2, full ? 1u : 0u);
                if (alpha && !qn_alleq(t[3], pw, pa)) {
                    qn_enc_alpha_rgb(&p, t[3], pa, pw, up3, have_up);
                    kind = 3u;
                }
                hdr |= kind;
                qn_wr32(hp, hdr);
                memcpy(rb + x0, t[0], pw);
                memcpy(rb + W + x0, t[1], pw);
                memcpy(rb + 2u * W + x0, t[2], pw);
                if (alpha) {
                    if (kind == 3u) memcpy(rb + 3u * W + x0, t[3], pw);
                    else memset(rb + 3u * W + x0, pa, pw);
                }
            }
        }
    }
    if (run) qn_flush_run(&p, &run, &rkind);
    free(rb);
    return (size_t)(p - out);
}
static int qn_decode_rgb_32(const uint8_t *in, size_t in_len, uint32_t W, uint32_t H, unsigned flags, uint8_t *pix) {
    uint32_t ngx = (W + 31u) / 32u, gy, gx, run = 0;
    int alpha = (flags & 0x04u) != 0;
    size_t stride = alpha ? 4u : 3u, pm = (size_t)(alpha ? 4u : 3u) * W;
    uint8_t *rb = (uint8_t *)calloc(pm ? pm : 1u, 1u);
    uint8_t t[4][32];
    const uint8_t *p = in, *end = in + in_len;
    unsigned run_kind = 0;
    if (!rb) return 1;
    for (gy = 0; gy < H; gy++) {
        int have_up = QN_RGB_UP && gy > 0;
        uint8_t *row = pix + (size_t)gy * W * stride;
        for (gx = 0; gx < ngx; gx++) {
            uint32_t x0 = gx * 32u, pw = (W - x0 < 32u) ? W - x0 : 32u;
            uint32_t n0 = pw < 16u ? pw : 16u, n1 = pw > 16u ? pw - 16u : 0u;
            unsigned py = gx ? (unsigned)rb[x0 - 1u] : 0u;
            unsigned pu = gx ? (unsigned)rb[W + x0 - 1u] : 0u;
            unsigned pv = gx ? (unsigned)rb[2u * W + x0 - 1u] : 0u;
            unsigned pa = (alpha && gx) ? (unsigned)rb[3u * W + x0 - 1u] : 0u;
            const uint8_t *up3 = (have_up && alpha) ? rb + 3u * W + x0 : 0;
            unsigned tok, kind;
            uint32_t hdr;
            if (run) {
                if (run_kind == 1u) {
                    memset(t[0], (int)py, pw);
                    memset(t[1], (int)pu, pw);
                    memset(t[2], (int)pv, pw);
                    if (alpha) memset(t[3], (int)pa, pw);
                    memcpy(rb + x0, t[0], pw);
                    memcpy(rb + W + x0, t[1], pw);
                    memcpy(rb + 2u * W + x0, t[2], pw);
                    if (alpha) memcpy(rb + 3u * W + x0, t[3], pw);
                } else {
                    memcpy(t[0], rb + x0, pw);
                    memcpy(t[1], rb + W + x0, pw);
                    memcpy(t[2], rb + 2u * W + x0, pw);
                    if (alpha) memcpy(t[3], rb + 3u * W + x0, pw);
                }
                qn_rgb_store(row + (size_t)x0 * stride, t, pw, alpha);
                run--;
                continue;
            }
            if (p >= end) { free(rb); return 1; }
            tok = *p++;
            kind = tok & 3u;
            if (kind == 1u) {
                unsigned dir = (tok >> 2) & 1u, cnt = tok >> 3;
                if (cnt == 0u) { free(rb); return 1; }
                if (cnt == 31u) {
                    if (p >= end) { free(rb); return 1; }
                    cnt = 31u + *p++;
                }
                if (dir && !have_up) { free(rb); return 1; }
                run = cnt - 1u;
                run_kind = dir ? 2u : 1u;
                if (run_kind == 1u) {
                    memset(t[0], (int)py, pw);
                    memset(t[1], (int)pu, pw);
                    memset(t[2], (int)pv, pw);
                    if (alpha) memset(t[3], (int)pa, pw);
                    memcpy(rb + x0, t[0], pw);
                    memcpy(rb + W + x0, t[1], pw);
                    memcpy(rb + 2u * W + x0, t[2], pw);
                    if (alpha) memcpy(rb + 3u * W + x0, t[3], pw);
                } else {
                    memcpy(t[0], rb + x0, pw);
                    memcpy(t[1], rb + W + x0, pw);
                    memcpy(t[2], rb + 2u * W + x0, pw);
                    if (alpha) memcpy(t[3], rb + 3u * W + x0, pw);
                }
                qn_rgb_store(row + (size_t)x0 * stride, t, pw, alpha);
                continue;
            }
            if (kind == 2u) {
                unsigned achg = (tok >> 3) & 1u, yup = (tok >> 4) & 1u;
                if ((tok & 0xE4u) || (achg && !alpha) || (yup && !have_up)) { free(rb); return 1; }
                if (yup) {
                    memcpy(t[0], rb + x0, pw);
                    memcpy(t[1], rb + W + x0, pw);
                    memcpy(t[2], rb + 2u * W + x0, pw);
                } else {
                    memset(t[0], (int)py, pw);
                    memset(t[1], (int)pu, pw);
                    memset(t[2], (int)pv, pw);
                    memcpy(rb + x0, t[0], pw);
                    memcpy(rb + W + x0, t[1], pw);
                    memcpy(rb + 2u * W + x0, t[2], pw);
                }
                if (alpha) {
                    if (achg) {
                        if (!qn_dec_alpha_rgb(&p, end, t[3], n0, n1, pw, pa, up3, have_up)) { free(rb); return 1; }
                        memcpy(rb + 3u * W + x0, t[3], pw);
                    } else {
                        memset(t[3], (int)pa, pw);
                        memset(rb + 3u * W + x0, (int)pa, pw);
                    }
                }
                qn_rgb_store(row + (size_t)x0 * stride, t, pw, alpha);
                continue;
            }
            if (kind == 3u && !alpha) { free(rb); return 1; }
            if ((size_t)(end - p) < 3u) { free(rb); return 1; }
            hdr = (uint32_t)tok | ((uint32_t)p[0] << 8) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 24);
            p += 3;
            if (!n1 && (((hdr >> 7) & 31u) || ((hdr >> 17) & 31u) || ((hdr >> 27) & 31u))) { free(rb); return 1; }
            if (!qn_dec_yrow(&p, end, (hdr >> 2) & 31u, (hdr >> 7) & 31u, t[0], n0, n1, py,
                have_up ? rb + x0 : 0)) { free(rb); return 1; }
            if (!qn_dec_yrow(&p, end, (hdr >> 12) & 31u, (hdr >> 17) & 31u, t[1], n0, n1, pu,
                have_up ? rb + W + x0 : 0)) { free(rb); return 1; }
            if (!qn_dec_yrow(&p, end, (hdr >> 22) & 31u, (hdr >> 27) & 31u, t[2], n0, n1, pv,
                have_up ? rb + 2u * W + x0 : 0)) { free(rb); return 1; }
            memcpy(rb + x0, t[0], pw);
            memcpy(rb + W + x0, t[1], pw);
            memcpy(rb + 2u * W + x0, t[2], pw);
            if (alpha) {
                if (kind == 0u) memset(t[3], (int)pa, pw);
                else if (!qn_dec_alpha_rgb(&p, end, t[3], n0, n1, pw, pa, up3, have_up)) { free(rb); return 1; }
                memcpy(rb + 3u * W + x0, t[3], pw);
            }
            qn_rgb_store(row + (size_t)x0 * stride, t, pw, alpha);
        }
    }
    free(rb);
    if (run != 0u) return 1;
    if (p != end) return 2;
    return 0;
}
static size_t qn_encode_420(const uint8_t *raw, uint32_t w, uint32_t h, unsigned flags, uint8_t *out) {
    return qn_encode_sy(raw, w, h, flags, out, 2u);
}
static size_t qn_encode_422(const uint8_t *raw, uint32_t w, uint32_t h, unsigned flags, uint8_t *out) {
    return qn_encode_sy(raw, w, h, flags, out, 1u);
}
size_t qy_yuv_encode(const uint8_t *raw, uint32_t w, uint32_t h, unsigned flags, uint8_t *out) {
    if (flags == 0x00u || (flags & 0x20u)) return qn_encode_rgb_32(raw, w, h, flags, out);
    if (flags & 0x80u) return qn_encode_444_32(raw, w, h, flags, out);
    if (flags & 0x40u) return qn_encode_422(raw, w, h, flags, out);
    return qn_encode_420(raw, w, h, flags, out);
}
static int qn_decode_420(const uint8_t *in, size_t in_len, uint32_t w, uint32_t h, unsigned flags, uint8_t *pix) {
    return qn_decode_sy(in, in_len, w, h, flags, pix, 2u);
}
static int qn_decode_422(const uint8_t *in, size_t in_len, uint32_t w, uint32_t h, unsigned flags, uint8_t *pix) {
    return qn_decode_sy(in, in_len, w, h, flags, pix, 1u);
}
int qy_yuv_decode(const uint8_t *in, size_t in_len, uint32_t w, uint32_t h, unsigned flags, uint8_t *pix) {
    if (flags == 0x00u || (flags & 0x20u)) return qn_decode_rgb_32(in, in_len, w, h, flags, pix);
    if (flags & 0x80u) return qn_decode_444_32(in, in_len, w, h, flags, pix);
    if (flags & 0x40u) return qn_decode_422(in, in_len, w, h, flags, pix);
    return qn_decode_420(in, in_len, w, h, flags, pix);
}

#define QN_MAX_DIM 65535u
static const uint8_t qy_flags[8] = { 0x00, 0x24, 0x01, 0x15, 0x41, 0x55, 0x81, 0x95 };
static int qy_raw_size(uint32_t fmt, uint32_t w, uint32_t h, uint64_t *out) {
    uint64_t cw, ch, n;
    int alpha;
    if (fmt == QOI_NEXT_RGB || fmt == QOI_NEXT_RGBA) {
        n = (uint64_t)w * h * (fmt == QOI_NEXT_RGBA ? 4u : 3u);
        if (n > (uint64_t)SIZE_MAX - 32u) return 0;
        *out = n;
        return 1;
    }
    cw = ((uint64_t)w + 1u) / 2u;
    ch = ((uint64_t)h + 1u) / 2u;
    alpha = fmt == QOI_NEXT_YUVA420P || fmt == QOI_NEXT_YUVA422P || fmt == QOI_NEXT_YUVA444P;
    if (fmt < QOI_NEXT_I420 || fmt > QOI_NEXT_YUVA444P) return 0;
    if (fmt == QOI_NEXT_I422 || fmt == QOI_NEXT_YUVA422P) ch = h;
    else if (fmt >= QOI_NEXT_I444) { cw = w; ch = h; }
    n = (uint64_t)w * h + 2u * cw * ch + (alpha ? (uint64_t)w * h : 0u);
    if (n > (uint64_t)SIZE_MAX - 32u) return 0;
    *out = n;
    return 1;
}
int qoi_next_parse_header(const uint8_t *stream, size_t size, qoi_next_header *h) {
    uint32_t w, hh;
    int fmt;
    if (!stream || !h) return QOI_NEXT_ERR_ARG;
    if (size < 4u) return QOI_NEXT_ERR_TRUNCATED;
    if (memcmp(stream, "QNC4", 4) != 0) return QOI_NEXT_ERR_MAGIC;
    if (size < 14u) return QOI_NEXT_ERR_TRUNCATED;
    if (stream[5] != 0) return QOI_NEXT_ERR_FLAGS;
    fmt = stream[4] == 0x00u ? QOI_NEXT_RGB : stream[4] == 0x24u ? QOI_NEXT_RGBA
        : stream[4] == 0x01u ? QOI_NEXT_I420 : stream[4] == 0x15u ? QOI_NEXT_YUVA420P
        : stream[4] == 0x41u ? QOI_NEXT_I422 : stream[4] == 0x55u ? QOI_NEXT_YUVA422P
        : stream[4] == 0x81u ? QOI_NEXT_I444 : stream[4] == 0x95u ? QOI_NEXT_YUVA444P : -1;
    if (fmt < 0) return QOI_NEXT_ERR_FLAGS;
    w = qn_rd32(stream + 6);
    hh = qn_rd32(stream + 10);
    if (!w || !hh) return QOI_NEXT_ERR_DIMENSIONS;
    if (w > QN_MAX_DIM || hh > QN_MAX_DIM) return QOI_NEXT_ERR_LIMIT;
    h->width = w;
    h->height = hh;
    h->format = (uint32_t)fmt;
    h->flags = 0;
    h->header_size = 14;
    return QOI_NEXT_OK;
}
int qoi_next_encode(const void *pixels, const qoi_next_desc *d, uint8_t **out_stream, size_t *out_size) {
    uint64_t raw, ngx, ngy, cap;
    uint8_t *buf;
    int yuva;
    unsigned fl;
    if (!pixels || !d || !out_stream || !out_size) return QOI_NEXT_ERR_ARG;
    *out_stream = 0;
    *out_size = 0;
    if (d->width == 0u || d->height == 0u) return QOI_NEXT_ERR_DIMENSIONS;
    if (d->width > QN_MAX_DIM || d->height > QN_MAX_DIM) return QOI_NEXT_ERR_LIMIT;
    if (d->format > QOI_NEXT_YUVA444P) return QOI_NEXT_ERR_FLAGS;
    fl = qy_flags[d->format];
    yuva = (fl & 0x10u) != 0;
    if (!(d->flags == 0u || (yuva && d->flags == QOI_NEXT_ROW_RUN))) return QOI_NEXT_ERR_FLAGS;
    if (!qy_raw_size(d->format, d->width, d->height, &raw)) return QOI_NEXT_ERR_LIMIT;
    ngx = (d->width + 31u) / 32u;
    ngy = ((fl & 0xC0u) || (fl & 0x20u)) ? d->height : (d->height + 1u) / 2u;
    cap = 14ull + raw + ngx * ngy * (yuva ? 12ull : 8ull) + 64ull;
    if (cap > (uint64_t)SIZE_MAX) return QOI_NEXT_ERR_LIMIT;
    buf = (uint8_t *)malloc((size_t)cap);
    if (!buf) return QOI_NEXT_ERR_CAPACITY;
    memcpy(buf, "QNC4", 4);
    buf[4] = (uint8_t)fl;
    buf[5] = 0;
    qn_wr32(buf + 6, d->width);
    qn_wr32(buf + 10, d->height);
    *out_stream = buf;
    *out_size = 14u + qy_yuv_encode((const uint8_t *)pixels, d->width, d->height, fl, buf + 14);
    return QOI_NEXT_OK;
}
int qoi_next_decode(const uint8_t *stream, size_t size, qoi_next_desc *d, uint32_t out_format, void **out_pixels) {
    qoi_next_header h;
    uint64_t raw;
    uint8_t *pix;
    int r;
    unsigned fl;
    if (!stream || !d || !out_pixels) return QOI_NEXT_ERR_ARG;
    memset(d, 0, sizeof *d);
    *out_pixels = 0;
    r = qoi_next_parse_header(stream, size, &h);
    if (r != QOI_NEXT_OK) return r;
    if (out_format != QOI_NEXT_KEEP && out_format != h.format) return QOI_NEXT_ERR_ARG;
    if (!qy_raw_size(h.format, h.width, h.height, &raw)) return QOI_NEXT_ERR_LIMIT;
    fl = qy_flags[h.format];
    pix = (uint8_t *)malloc((size_t)raw + 32u);
    if (!pix) return QOI_NEXT_ERR_CAPACITY;
    r = qy_yuv_decode(stream + h.header_size, size - h.header_size, h.width, h.height, fl, pix);
    if (r != 0) {
        free(pix);
        return r == 2 ? QOI_NEXT_ERR_TRAILING : QOI_NEXT_ERR_GRAMMAR;
    }
    d->width = h.width;
    d->height = h.height;
    d->format = h.format;
    d->colorspace = 0;
    d->flags = 0;
    *out_pixels = pix;
    return QOI_NEXT_OK;
}
#endif
#endif
