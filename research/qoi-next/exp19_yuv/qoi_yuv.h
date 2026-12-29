/* qoi_yuv.h - QNC3 v2 YUV fast core (I420 / YUVA420P), 32x2 macro groups, 16-sample SWAR blocks.
 * YUV-only block tags: 0 ZERO | 1..8 FIXED w | 9 SPARSE1 | 10 SPARSE-SMALL | 11 SPARSE8 |
 * 12 SPARSE2 | 13 ESCAPE2 | 14 ESCAPE4 | 15 HALF_FIXED (n>8 only: 1 B w0|(w1<<4),
 * w0,w1 in 0..8, first 8 samples w0 B, last n-8 samples ceil((n-8)*w1/8) B, w=0 half zero).
 * Macro group 32x2 = 4 Y + 1 U + 1 V blocks (+4 A blocks for YUVA); 4 B normal header kind 00
 * (6 x 5-bit pred|tag<<1 fields), kind 01 cross-row LEFT/UP zero run, kind 10 short {@yup,
 * @a_changed} group (bits 2,5..7 zero), kind 11 normal + A subheader. Row starts (gx==0) use
 * LEFT predecessor 0. A subheader: 0 UP-zero (copy row above), 1 CONST, 2 four 5-bit fields
 * (3 B), 3 mask (4 b) + k in 1..2 5-bit fields (2 B); unused k=1 field bits must be 0.
 * Residuals d = s - pred (mod 256), pred = LEFT (raster prev) or UP; FIXED stores d + 2^(w-1).
 * Little-endian host required for the 64-bit SWAR paths; pure ISO C99, no builtins. */
#ifndef QOI_YUV_H
#define QOI_YUV_H
#include <stddef.h>
#include <stdint.h>
#include <string.h>

size_t qy_yuv_encode(const uint8_t *raw, uint32_t w, uint32_t h, int yuva, uint8_t *out);
int qy_yuv_decode(const uint8_t *in, size_t in_len, uint32_t w, uint32_t h, int yuva, uint8_t *pix);

#ifdef QOI_YUV_IMPLEMENTATION
#define QN_LO 0x7f7f7f7f7f7f7f7full
#define QN_HI 0x8080808080808080ull
#define QN_ONE 0x0101010101010101ull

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
static const uint8_t qn_tagtab[8] = { 0, 9, 10, 15, 12, 11, 13, 14 };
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

typedef struct {
    uint64_t d0, d1;
    unsigned tag, w, c, cost, aux;
} QnBlk;

static inline void qn_plan(QnBlk *pl, uint64_t d0, uint64_t d1, uint64_t m0, uint64_t m1, unsigned n, unsigned w) {
    unsigned c = qn_count_msb2(qn_nzmask(d0), qn_nzmask(d1));
    unsigned chunks = (n + 7u) >> 3;
    unsigned best = (n * w + 7u) >> 3;
    unsigned tag = w;
    unsigned cs;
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
        if (n > 8u && (w >= 3u || d0 == 0ull || d1 == 0ull)) {
            unsigned w0 = d0 ? qn_width_or(m0) : 0u;
            unsigned w1 = d1 ? qn_width_or(m1) : 0u;
            cs = 1u + w0 + (((n - 8u) * w1 + 7u) >> 3);
            if (cs < best) {
                best = cs;
                tag = 15u;
                pl->aux = w0 | (w1 << 4);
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
        if ((w == 3u || w == 4u) && c > 6u) {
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
    pl->d0 = d0;
    pl->d1 = d1;
    pl->tag = tag;
    pl->w = w;
    pl->c = c;
    pl->cost = best;
}

static inline uint8_t *qn_emit(uint8_t *p, const QnBlk *pl, unsigned n) {
    uint64_t d0 = pl->d0, d1 = pl->d1;
    unsigned tag = pl->tag, w = pl->w;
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
        unsigned w0 = pl->aux & 15u, w1 = pl->aux >> 4;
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

static inline __attribute__((always_inline)) unsigned qn_plan16(uint64_t d0, uint64_t d1, uint64_t m0,
    uint64_t m1, unsigned w, unsigned c, unsigned *ptag, unsigned *paux) {
    unsigned best = 2u * w, tag = w, aux = 0, cs;
    if (w <= 4u && c == 1u) {
        best = 1u;
        tag = 9u;
    } else {
        if (w <= 4u) {
            cs = 2u + ((c + 1u) >> 1);
            if (cs < best) {
                best = cs;
                tag = 10u;
            }
        }
        {
            uint64_t hm = qn_halfmask[w];
            if (!(m0 & hm) || !(m1 & hm)) {
                unsigned w0 = d0 ? qn_width_or(m0) : 0u;
                unsigned w1 = d1 ? qn_width_or(m1) : 0u;
                cs = 1u + w0 + w1;
                if (cs < best) {
                    best = cs;
                    tag = 15u;
                    aux = w0 | (w1 << 4);
                }
            }
        }
        if (c == 2u && 3u < best) {
            best = 3u;
            tag = 12u;
        }
        cs = 2u + c;
        if (cs < best) {
            best = cs;
            tag = 11u;
        }
        if (w == 4u && c > 6u) {
            cs = 4u + qn_count_ge2(d0, d1, 2u, 3u);
            if (cs < best) {
                best = cs;
                tag = 13u;
            }
        } else if (w >= 5u && c >= 4u) {
            unsigned k = c <= 8u ? 2u : 4u;
            cs = (k == 2u ? 4u : 8u) + qn_count_ge2(d0, d1, k == 2u ? 2u : 8u, k == 2u ? 3u : 15u);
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

static inline __attribute__((always_inline)) uint8_t *qn_emit16(uint8_t *p, uint64_t d0, uint64_t d1,
    unsigned tag, unsigned w, unsigned aux) {
    if (tag <= 8u) {
        if (w == 8u) {
            qn_st64(p, qn_add8(d0, 0x8080808080808080ull));
            qn_st64(p + 8, qn_add8(d1, 0x8080808080808080ull));
            return p + 16;
        }
        {
            uint64_t bv = (uint64_t)(1u << (w - 1u)) * QN_ONE;
            uint64_t q0 = qn_pack8(qn_add8(d0, bv), w);
            uint64_t q1 = qn_pack8(qn_add8(d1, bv), w);
            qn_st64(p, q0 | (q1 << (8u * w)));
            if (w > 4u) qn_st64(p + 8, q1 >> (64u - 8u * w));
            return p + 2u * w;
        }
    }
    if (tag == 9u) {
        unsigned bm = qn_bm8(qn_nzmask(d0)) | (qn_bm8(qn_nzmask(d1)) << 8);
        unsigned pos = qn_ctz16(bm);
        *p++ = (uint8_t)(pos | ((qn_byte_at(d0, d1, pos) & 15u) << 4));
        return p;
    }
    if (tag == 10u || tag == 11u || tag == 12u) {
        unsigned bm = qn_bm8(qn_nzmask(d0)) | (qn_bm8(qn_nzmask(d1)) << 8), m = bm;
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
        p[1] = (uint8_t)(bm >> 8);
        p += 2;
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
        unsigned bm;
        u0 = (u0 & ~mk0) | ((uint64_t)esc * QN_ONE & mk0);
        u1 = (u1 & ~mk1) | ((uint64_t)esc * QN_ONE & mk1);
        qn_st64(p, qn_pack8(u0, k) | (qn_pack8(u1, k) << (8u * k)));
        p += 2u * k;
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
            p += w1;
        }
        return p;
    }
}

static inline void qn_enc16(uint8_t **pp, uint32_t *field, const uint8_t *cur, unsigned prev,
    const uint8_t *up) {
    uint64_t s0 = qn_ld64(cur), s1 = qn_ld64(cur + 8), pv = (uint64_t)prev * QN_ONE;
    uint64_t d0, d1, m0, m1, u0 = 0, u1 = 0, e0, e1, k0, k1;
    unsigned w, c, tag, aux, pred = 0;
    int planned = 0;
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
    d0 = qn_sub8(s0, (s0 << 8) | (uint64_t)prev);
    d1 = qn_sub8(s1, (s1 << 8) | (s0 >> 56));
    m0 = qn_signfold(d0);
    m1 = qn_signfold(d1);
    w = qn_width_or(m0 | m1);
    c = qn_count_msb2(qn_nzmask(d0), qn_nzmask(d1));
    if (up) {
        unsigned wu, cu;
        e0 = qn_sub8(s0, u0);
        e1 = qn_sub8(s1, u1);
        k0 = qn_signfold(e0);
        k1 = qn_signfold(e1);
        wu = qn_width_or(k0 | k1);
        if (wu == w) {
            cu = qn_count_msb2(qn_nzmask(e0), qn_nzmask(e1));
            if (w >= 3u && w <= 4u) {
                unsigned tagl, auxl, tu;
                unsigned tl = qn_plan16(d0, d1, m0, m1, w, c, &tagl, &auxl);
                tu = qn_plan16(e0, e1, k0, k1, w, cu, &tag, &aux);
                if (tu < tl) {
                    pred = 1;
                    d0 = e0;
                    d1 = e1;
                    c = cu;
                } else {
                    tag = tagl;
                    aux = auxl;
                }
                planned = 1;
            } else if (cu < c) {
                pred = 1;
                d0 = e0;
                d1 = e1;
                m0 = k0;
                m1 = k1;
                c = cu;
            }
        } else if (w >= 5u && wu >= 5u && (w > wu ? w - wu : wu - w) == 1u) {
            unsigned cu2 = qn_count_msb2(qn_nzmask(e0), qn_nzmask(e1));
            unsigned tagl, auxl, tagu, auxu, tl, tu;
            tl = qn_plan16(d0, d1, m0, m1, w, c, &tagl, &auxl);
            tu = qn_plan16(e0, e1, k0, k1, wu, cu2, &tagu, &auxu);
            if (tu < tl) {
                pred = 1;
                d0 = e0;
                d1 = e1;
                w = wu;
                c = cu2;
                tag = tagu;
                aux = auxu;
            } else {
                tag = tagl;
                aux = auxl;
            }
            planned = 1;
        } else if (wu < w) {
            pred = 1;
            d0 = e0;
            d1 = e1;
            m0 = k0;
            m1 = k1;
            w = wu;
            c = qn_count_msb2(qn_nzmask(e0), qn_nzmask(e1));
        }
    }
    if (!planned) qn_plan16(d0, d1, m0, m1, w, c, &tag, &aux);
    *field = pred | (tag << 1);
    *pp = qn_emit16(*pp, d0, d1, tag, w, aux);
}

static inline void qn_enc_block(uint8_t **pp, uint32_t *field, const uint8_t *cur, unsigned n, unsigned prev,
    const uint8_t *up) {
    uint64_t s0, s1, u0 = 0, u1 = 0, d0, d1, e0, e1, m0, m1, k0 = 0, k1 = 0;
    QnBlk pl, pu;
    unsigned pred = 0;
    if (n == 0u) {
        *field = 0;
        return;
    }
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
    if (!up) {
        qn_plan(&pl, d0, d1, m0, m1, n, qn_width_or(m0 | m1));
    } else {
        unsigned wl, wu;
        int eval = 0;
        e0 = qn_sub8(s0, u0) & qn_lomask(n);
        e1 = qn_sub8(s1, u1) & qn_himask(n);
        k0 = qn_signfold(e0);
        k1 = qn_signfold(e1);
        wl = qn_width_or(m0 | m1);
        wu = qn_width_or(k0 | k1);
        if (wl == wu) {
            if (wl <= 2u) {
                pred = qn_count_msb2(qn_nzmask(e0), qn_nzmask(e1)) < qn_count_msb2(qn_nzmask(d0), qn_nzmask(d1));
            } else {
                eval = 1;
            }
        } else if (wl >= 5u && wu >= 5u && (wl > wu ? wl - wu : wu - wl) == 1u) {
            eval = 1;
        } else {
            pred = wu < wl;
        }
        if (eval) {
            qn_plan(&pl, d0, d1, m0, m1, n, wl);
            qn_plan(&pu, e0, e1, k0, k1, n, wu);
            if (pu.cost < pl.cost) {
                pl = pu;
                pred = 1;
            }
        } else if (pred) {
            qn_plan(&pl, e0, e1, k0, k1, n, wu);
        } else {
            qn_plan(&pl, d0, d1, m0, m1, n, wl);
        }
    }
    *field = pred | ((uint32_t)pl.tag << 1);
    *pp = qn_emit(*pp, &pl, n);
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

static inline void qn_enc_alpha(uint8_t **pp, const uint8_t *ar0, const uint8_t *ar1, unsigned pa0, unsigned pa1,
    uint32_t pw, uint32_t rows, uint32_t W, int have_up) {
    uint8_t *p = *pp;
    if (have_up && qn_eqn(ar0, ar0 - W, pw) && (rows == 1u || qn_eqn(ar1, ar0, pw))) {
        *p++ = 0;
    } else if (qn_alleq(ar0, pw, ar0[0]) && (rows == 1u || qn_alleq(ar1, pw, ar0[0]))) {
        *p++ = 1;
        *p++ = ar0[0];
    } else {
        uint32_t n0 = pw < 16u ? pw : 16u, n1 = pw > 16u ? pw - 16u : 0u;
        unsigned mask = 0, k, j = 0;
        uint32_t ah, af;
        uint8_t *sp;
        if (!qn_alleq(ar0, n0, pa0)) mask |= 1u;
        if (n1 && !qn_alleq(ar0 + 16, n1, ar0[15])) mask |= 2u;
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
    }
    *pp = p;
}

size_t qy_yuv_encode(const uint8_t *raw, uint32_t W, uint32_t H, int yuva, uint8_t *out) {
    uint32_t cw = (W + 1u) / 2u, ch = (H + 1u) / 2u, ngx = (W + 31u) / 32u, ngy = (H + 1u) / 2u, gy, gx, run = 0;
    uint64_t ysz = (uint64_t)W * H, csz = (uint64_t)cw * ch;
    const uint8_t *Y = raw, *U = raw + ysz, *V = U + csz, *A = yuva ? V + csz : 0;
    uint8_t *p = out;
    int rkind = 0;
    for (gy = 0; gy < ngy; gy++) {
        uint32_t y0 = gy * 2u, rows = (y0 + 1u < H) ? 2u : 1u;
        int have_up = gy > 0;
        for (gx = 0; gx < ngx; gx++) {
            uint32_t x0 = gx * 32u, pw = (W - x0 < 32u) ? W - x0 : 32u;
            uint32_t xc = gx * 16u, nc = (cw - xc < 16u) ? cw - xc : 16u;
            uint32_t n0 = pw < 16u ? pw : 16u, n1 = pw > 16u ? pw - 16u : 0u;
            const uint8_t *yr0 = Y + (size_t)y0 * W + x0;
            const uint8_t *yr1 = rows == 2u ? yr0 + W : yr0;
            const uint8_t *ur = U + (size_t)gy * cw + xc;
            const uint8_t *vr = V + (size_t)gy * cw + xc;
            const uint8_t *ar0 = yuva ? A + (size_t)y0 * W + x0 : yr0;
            const uint8_t *ar1 = (yuva && rows == 2u) ? ar0 + W : ar0;
            unsigned py0 = gx ? yr0[-1] : 0u;
            unsigned py1 = (gx && rows == 2u) ? yr1[-1] : 0u;
            unsigned pu = gx ? ur[-1] : 0u;
            unsigned pv = gx ? vr[-1] : 0u;
            unsigned pa0 = (yuva && gx) ? ar0[-1] : 0u;
            unsigned pa1 = (yuva && gx && rows == 2u) ? ar1[-1] : 0u;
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
                if (achg) qn_enc_alpha(&p, ar0, ar1, pa0, pa1, pw, rows, W, have_up);
                continue;
            }
            {
                uint8_t *hp = p;
                uint32_t hdr = 0, f;
                unsigned kind = 0;
                p += 4;
                if (pw == 32u && rows == 2u) {
                    qn_enc16(&p, &f, yr0, py0, have_up ? yr0 - W : 0);
                    hdr |= f << 2;
                    qn_enc16(&p, &f, yr0 + 16, (unsigned)yr0[15], have_up ? yr0 - W + 16 : 0);
                    hdr |= f << 7;
                    qn_enc16(&p, &f, yr1, py1, have_up ? yr0 : 0);
                    hdr |= f << 12;
                    qn_enc16(&p, &f, yr1 + 16, (unsigned)yr1[15], have_up ? yr0 + 16 : 0);
                    hdr |= f << 17;
                    qn_enc16(&p, &f, ur, pu, have_up ? ur - cw : 0);
                    hdr |= f << 22;
                    qn_enc16(&p, &f, vr, pv, have_up ? vr - cw : 0);
                    hdr |= f << 27;
                } else {
                    qn_enc_block(&p, &f, yr0, n0, py0, have_up ? yr0 - W : 0);
                    hdr |= f << 2;
                    qn_enc_block(&p, &f, n1 ? yr0 + 16 : yr0, n1, n1 ? (unsigned)yr0[15] : py0,
                        (have_up && n1) ? yr0 - W + 16 : 0);
                    hdr |= f << 7;
                    qn_enc_block(&p, &f, rows == 2u ? yr1 : yr0, rows == 2u ? n0 : 0u, py1,
                        (have_up && rows == 2u) ? yr0 : 0);
                    hdr |= f << 12;
                    qn_enc_block(&p, &f, (rows == 2u && n1) ? yr1 + 16 : (rows == 2u ? yr1 : yr0), rows == 2u ? n1 : 0u,
                                 (rows == 2u && n1) ? (unsigned)yr1[15] : py1,
                                     (have_up && rows == 2u && n1) ? yr0 + 16 : 0);
                    hdr |= f << 17;
                    qn_enc_block(&p, &f, ur, nc, pu, have_up ? ur - cw : 0);
                    hdr |= f << 22;
                    qn_enc_block(&p, &f, vr, nc, pv, have_up ? vr - cw : 0);
                    hdr |= f << 27;
                }
                if (yuva && !(qn_alleq(ar0, pw, pa0) && (rows == 1u || qn_alleq(ar1, pw, pa1)))) {
                    qn_enc_alpha(&p, ar0, ar1, pa0, pa1, pw, rows, W, have_up);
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

static inline int qn_fill_run(uint8_t *Y, uint8_t *U, uint8_t *V, uint8_t *A, uint32_t w, uint32_t h, uint32_t cw,
    uint32_t gy, uint32_t gx, unsigned kind) {
    uint32_t x0 = gx * 32u, y0 = gy * 2u, pw = (w - x0 < 32u) ? w - x0 : 32u;
    uint32_t xc = gx * 16u, rows = (y0 + 1u < h) ? 2u : 1u, nc = (cw - xc < 16u) ? cw - xc : 16u;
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

static inline int qn_dec_alpha(const uint8_t **pp, const uint8_t *end, uint8_t *ar0, uint8_t *ar1, uint32_t n0,
    uint32_t n1, uint32_t pw, uint32_t rows, uint32_t gx, int have_up, uint32_t W, unsigned pa0, unsigned pa1) {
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
    } else if (am == 2u) {
        uint32_t ah;
        uint8_t *as1, *as2, *as3;
        if ((size_t)(end - p) < 2u) return 0;
        ah = a0 | ((uint32_t)p[0] << 8) | ((uint32_t)p[1] << 16);
        p += 2;
        as1 = n1 ? ar0 + 16 : ar0;
        as2 = rows == 2u ? ar1 : ar0;
        as3 = (rows == 2u && n1) ? ar1 + 16 : as2;
        if (!qn_dec_blk(&p, end, (ah >> 2) & 31u, ar0, n0, pa0, have_up ? ar0 - W : 0)) return 0;
        if (!qn_dec_blk(&p, end, (ah >> 7) & 31u, as1, n1, n1 ? (unsigned)ar0[15] : 0u,
            (have_up && n1) ? ar0 - W + 16 : 0)) return 0;
        if (!qn_dec_blk(&p, end, (ah >> 12) & 31u, as2, rows == 2u ? n0 : 0u,
            (rows == 2u && gx) ? pa1 : 0u, have_up ? ar0 : 0)) return 0;
        if (!qn_dec_blk(&p, end, (ah >> 17) & 31u, as3, rows == 2u ? n1 : 0u,
            (rows == 2u && n1) ? (unsigned)ar1[15] : 0u, (have_up && rows == 2u && n1) ? ar0 + 16 : 0)) return 0;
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
    *pp = p;
    return 1;
}

int qy_yuv_decode(const uint8_t *in, size_t in_len, uint32_t W, uint32_t H, int yuva, uint8_t *pix) {
    uint32_t cw = (W + 1u) / 2u, ch = (H + 1u) / 2u, ngx = (W + 31u) / 32u, ngy = (H + 1u) / 2u, gy, gx, run = 0;
    uint64_t ysz = (uint64_t)W * H, csz = (uint64_t)cw * ch;
    uint8_t *Y = pix, *U = Y + ysz, *V = U + csz, *A = yuva ? V + csz : 0;
    const uint8_t *p = in, *end = in + in_len;
    unsigned run_kind = 0;
    for (gy = 0; gy < ngy; gy++) {
        uint32_t y0 = gy * 2u, rows = (y0 + 1u < H) ? 2u : 1u;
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
                if (!qn_fill_run(Y, U, V, A, W, H, cw, gy, gx, run_kind)) return 1;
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
                if (!qn_fill_run(Y, U, V, A, W, H, cw, gy, gx, run_kind)) return 1;
                continue;
            }
            if (kind == 2u) {
                unsigned achg = (tok >> 3) & 1u, yup = (tok >> 4) & 1u;
                if ((tok & 0xE4u) || (achg && !yuva) || (yup && gy == 0u)) return 1;
                if (!qn_fill_run(Y, U, V, 0, W, H, cw, gy, gx, yup ? 2u : 1u)) return 1;
                if (yuva) {
                    unsigned pa0 = gx ? (unsigned)ar0[-1] : 0u, pa1 = (gx && rows == 2u) ? (unsigned)ar1[-1] : 0u;
                    if (achg) {
                        if (!qn_dec_alpha(&p, end, ar0, ar1, n0, n1, pw, rows, gx, have_up, W, pa0, pa1)) return 1;
                    } else {
                        memset(ar0, pa0, pw);
                        if (rows == 2u) memset(ar1, pa1, pw);
                    }
                }
                continue;
            }
            if (kind == 3u && !yuva) return 1;
            if ((size_t)(end - p) < 3u) return 1;
            hdr = (uint32_t)tok | ((uint32_t)p[0] << 8) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 24);
            p += 3;
            {
                uint8_t *s1 = n1 ? yr0 + 16 : yr0;
                uint8_t *s2 = rows == 2u ? yr1 : yr0;
                uint8_t *s3 = (rows == 2u && n1) ? yr1 + 16 : s2;
                if (!qn_dec_blk(&p, end, (hdr >> 2) & 31u, yr0, n0, gx ? (unsigned)yr0[-1] : 0u,
                    have_up ? yr0 - W : 0)) return 1;
                if (!qn_dec_blk(&p, end, (hdr >> 7) & 31u, s1, n1, n1 ? (unsigned)yr0[15] : 0u,
                    (have_up && n1) ? yr0 - W + 16 : 0)) return 1;
                if (!qn_dec_blk(&p, end, (hdr >> 12) & 31u, s2, rows == 2u ? n0 : 0u,
                    (rows == 2u && gx) ? (unsigned)yr1[-1] : 0u, have_up ? yr0 : 0)) return 1;
                if (!qn_dec_blk(&p, end, (hdr >> 17) & 31u, s3, rows == 2u ? n1 : 0u,
                    (rows == 2u && n1) ? (unsigned)yr1[15] : 0u,
                        (have_up && rows == 2u && n1) ? yr0 + 16 : 0)) return 1;
                if (!qn_dec_blk(&p, end, (hdr >> 22) & 31u, ur, nc, gx ? (unsigned)ur[-1] : 0u,
                    have_up ? ur - cw : 0)) return 1;
                if (!qn_dec_blk(&p, end, (hdr >> 27) & 31u, vr, nc, gx ? (unsigned)vr[-1] : 0u,
                    have_up ? vr - cw : 0)) return 1;
            }
            if (yuva) {
                unsigned pa0 = gx ? (unsigned)ar0[-1] : 0u, pa1 = (gx && rows == 2u) ? (unsigned)ar1[-1] : 0u;
                if (kind == 0u) {
                    memset(ar0, pa0, pw);
                    if (rows == 2u) memset(ar1, pa1, pw);
                } else if (!qn_dec_alpha(&p, end, ar0, ar1, n0, n1, pw, rows, gx, have_up, W, pa0, pa1)) {
                    return 1;
                }
            }
        }
    }
    if (run != 0u) return 1;
    if (p != end) return 2;
    return 0;
}
#endif
#endif
