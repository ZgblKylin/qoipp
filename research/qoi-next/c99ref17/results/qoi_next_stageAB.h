/* qoi_next.h - QNC3 v1 unified C99 reference for RGB24, RGBA32, I420, YUVA420P.
 * Little-endian host required for the 64-bit SWAR paths; pure ISO C99, no builtins.
 * Container (14 B): "QNC3" | fmt flag | hflags=0 | u32le width | u32le height.
 * Raw layouts: RGB24 packed RGB; RGBA32 packed RGBA; I420 planes Y,U,V;
 * YUVA420P planes Y,U,V,A (A full resolution last). A=0 keeps hidden RGB verbatim.
 * Shared 16-sample residual blocks, YUV 32x2 macro groups, RGB 16x1 groups and the
 * B2R region op set are specified in research/qoi-next/qnc3-spec16/QNC3-spec.md.
 */
#ifndef QOI_NEXT_H
#define QOI_NEXT_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
enum { QOI_NEXT_RGB = 0, QOI_NEXT_RGBA = 1, QOI_NEXT_I420 = 2, QOI_NEXT_YUVA420P = 3 };
enum {
    QOI_NEXT_OK = 0, QOI_NEXT_ERR_ARG, QOI_NEXT_ERR_MAGIC, QOI_NEXT_ERR_LEGACY,
    QOI_NEXT_ERR_FLAGS, QOI_NEXT_ERR_UNSUPPORTED, QOI_NEXT_ERR_GRAMMAR, QOI_NEXT_ERR_LIMIT,
    QOI_NEXT_ERR_DIMENSIONS, QOI_NEXT_ERR_TRUNCATED, QOI_NEXT_ERR_TRAILING,
    QOI_NEXT_ERR_PADDING, QOI_NEXT_ERR_CRC, QOI_NEXT_ERR_BITS, QOI_NEXT_ERR_PREFIX,
    QOI_NEXT_ERR_RUN, QOI_NEXT_ERR_CAPACITY
};
#define QOI_NEXT_KEEP 0xFFFFFFFFu
#define QOI_NEXT_ROW_RUN 1u /* accepted as a no-op alias for YUVA420P encode flags */
typedef struct qoi_next_desc {
    uint32_t width, height, format, colorspace, flags;
} qoi_next_desc;
typedef struct qoi_next_header {
    uint32_t width, height, format, flags;
    size_t header_size;
} qoi_next_header;
int qoi_next_parse_header(const uint8_t *stream, size_t size, qoi_next_header *h);
int qoi_next_encode(const void *pixels, const qoi_next_desc *d, uint8_t **out_stream, size_t *out_size);
int qoi_next_decode(const uint8_t *stream, size_t size, qoi_next_desc *d, uint32_t out_format, void **out_pixels);
#ifdef __cplusplus
}
#endif
#endif /* QOI_NEXT_H */
#ifdef QOI_NEXT_IMPLEMENTATION
#include <stdlib.h>
#include <string.h>
#define QN_MAX_DIM 65535u
#define QN_LO 0x7f7f7f7f7f7f7f7full
#define QN_HI 0x8080808080808080ull
#define QN_ONE 0x0101010101010101ull
#define QN_ADD8(a, b) ((((a) & QN_LO) + ((b) & QN_LO)) ^ (((a) ^ (b)) & QN_HI))
#define QN_SUB8(a, b) ((((a) | QN_HI) - ((b) & QN_LO)) ^ (((a) ^ ~(b)) & QN_HI))
#define QN_SIGNFOLD(d) ((d) ^ (((((d) & QN_HI) >> 7) * 0xFFull)))
#define QN_NZMASK(d) (((((d) & QN_LO) + QN_LO) | (d)) & QN_HI)
#define QN_GE(u, t) (((u) & QN_HI) | ((((u) & QN_LO) + (uint64_t)(0x80u - (t)) * QN_ONE) & QN_HI))
#define QN_LOMASK(n) ((n) >= 8u ? ~0ull : ((1ull << (8u * (n))) - 1ull))
#define QN_HIMASK(n) ((n) >= 16u ? ~0ull : ((n) <= 8u ? 0ull : ((1ull << (8u * ((n) - 8u))) - 1ull)))
static const uint8_t qn_flags[4] = {0x00, 0x24, 0x01, 0x15};
static const uint8_t qn_ctz_tab[32] = {
    0, 1, 28, 2, 29, 14, 24, 3, 30, 22, 20, 15, 25, 17, 4, 8,
    31, 27, 13, 23, 21, 19, 16, 7, 26, 12, 18, 6, 11, 5, 10, 9
};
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

/* ---- shared 64-bit SWAR helpers and 16-sample block codec ---- */
static uint32_t qn_rd32le(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static void qn_wr32le(uint8_t *p, uint32_t v)
{
        p[0] = (uint8_t)v, p[1] = (uint8_t)(v >> 8), p[2] = (uint8_t)(v >> 16), p[3] = (uint8_t)(v >> 24);
}
static uint64_t qn_ld64(const uint8_t *p)
{
    uint64_t v;
    memcpy(&v, p, 8);
    return v;
}
static void qn_st64(uint8_t *p, uint64_t v)
{
    memcpy(p, &v, 8);
}
static void qn_put_header(uint8_t *b, unsigned flag, uint32_t w, uint32_t h)
{
        b[0] = 'Q', b[1] = 'N', b[2] = 'C', b[3] = '3', b[4] = (uint8_t)flag, b[5] = 0, qn_wr32le(b + 6, w);
    qn_wr32le(b + 10, h);
}
static uint64_t qn_prefix8(uint64_t r)
{
        r = QN_ADD8(r, r << 8), r = QN_ADD8(r, r << 16), r = QN_ADD8(r, r << 32);
    return r;
}
static unsigned qn_width(uint64_t d0, uint64_t d1)
{
    uint64_t z = QN_SIGNFOLD(d0) | QN_SIGNFOLD(d1);
        z |= z >> 32, z |= z >> 16, z |= z >> 8;
    return qn_wtab[z & 0x7Fu];
}
static uint64_t qn_pack8(uint64_t x, unsigned w)
{
        x &= ((1ull << w) - 1ull) * QN_ONE, x = (x & 0x00ff00ff00ff00ffull) | ((x & 0xff00ff00ff00ff00ull) >> (8u - w));
    x = (x & 0x0000ffff0000ffffull) | ((x & 0xffff0000ffff0000ull) >> (16u - 2u * w));
    return (x & 0x00000000ffffffffull) | ((x & 0xffffffff00000000ull) >> (32u - 4u * w));
}
static uint64_t qn_unpack8(uint64_t p, unsigned w)
{
    uint64_t m4 = (1ull << (4u * w)) - 1ull;
    uint64_t m2 = ((1ull << (2u * w)) - 1ull) * 0x0000000100000001ull;
    uint64_t mw = ((1ull << w) - 1ull) * 0x0001000100010001ull;
    uint64_t y = (p & m4) | (((p >> (4u * w)) & m4) << 32);
    uint64_t z = (y & m2) | ((y & (m2 << (2u * w))) << (16u - 2u * w));
    return (z & mw) | ((z & (mw << w)) << (8u - w));
}
static unsigned qn_ctz16(unsigned m)
{
    return qn_ctz_tab[((m & (0u - m)) * 0x077CB531u) >> 27];
}
static unsigned qn_compact(uint64_t g)
{
    return (unsigned)(((g >> 7) * 0x0102040810204080ull) >> 56);
}
static unsigned qn_count2(uint64_t g0, uint64_t g1)
{
    return (unsigned)((((g0 >> 7) + (g1 >> 7)) * QN_ONE) >> 56);
}
static void qn_load_n(const uint8_t *p, unsigned n, uint64_t *lo, uint64_t *hi)
{
    if (n == 16u) {
                *lo = qn_ld64(p), *hi = qn_ld64(p + 8);
        return;
    }
    {
        uint8_t b[16];
                memset(b, 0, sizeof b), memcpy(b, p, n), *lo = qn_ld64(b), *hi = qn_ld64(b + 8);
    }
}
static void qn_store_n(uint8_t *p, unsigned n, uint64_t lo, uint64_t hi)
{
    if (n == 16u) {
                qn_st64(p, lo), qn_st64(p + 8, hi);
        return;
    }
    {
        uint8_t b[16];
                qn_st64(b, lo), qn_st64(b + 8, hi), memcpy(p, b, n);
    }
}
static void qn_recon_left(uint64_t d0, uint64_t d1, unsigned prev, uint64_t *s0, uint64_t *s1)
{
    uint64_t a = QN_ADD8(qn_prefix8(d0), (uint64_t)prev * QN_ONE);
        *s0 = a, *s1 = QN_ADD8(qn_prefix8(d1), (a >> 56) * QN_ONE);
}
typedef struct {
    uint64_t lo, hi;
    uint8_t tag, w, cost;
} QnPlan;
static unsigned qn_esc_cost(uint64_t lo, uint64_t hi, unsigned n, unsigned k)
{
    unsigned bias = 1u << (k - 1u), esc = (1u << k) - 1u;
    unsigned base = n == 16u ? 2u * k : (k * n + 7u) / 8u;
    uint64_t u0 = QN_ADD8(lo, (uint64_t)bias * QN_ONE);
    uint64_t u1 = QN_ADD8(hi, (uint64_t)bias * QN_ONE);
    return base + qn_count2(QN_GE(u0, esc), QN_GE(u1, esc));
}
static void qn_plan(QnPlan *pl, uint64_t lo, uint64_t hi, unsigned n, int esc)
{
    unsigned w, best, tag, c, cs, chunks = (n + 7u) >> 3;
        pl->lo = lo, pl->hi = hi, pl->tag = 0, pl->w = 0, pl->cost = 0;
    if ((lo | hi) == 0ull) return;
    if (!esc) {
        unsigned b0 = (unsigned)(lo & 0xFFu);
        if (b0 != 0u && ((lo ^ (b0 * QN_ONE)) & QN_LOMASK(n)) == 0ull &&
            ((hi ^ (b0 * QN_ONE)) & QN_HIMASK(n)) == 0ull) {
                        pl->tag = 13, pl->cost = 1;
            return;
        }
    }
        w = qn_width(lo, hi), best = n == 16u ? 2u * w : (n * w + 7u) / 8u, tag = w;
    c = qn_count2(QN_NZMASK(lo), QN_NZMASK(hi));
    if (c == 1u && w <= 4u) {
                pl->tag = 9, pl->cost = 1;
        return;
    }
    if (w <= 4u) {
        cs = chunks + ((c + 1u) >> 1);
        if (cs < best) {
                        best = cs, tag = 10u;
        }
    }
    if (c == 2u && 3u < best) {
                best = 3u, tag = 12u;
    }
    cs = chunks + c;
    if (cs < best) {
                best = cs, tag = 11u;
    }
    if (esc && (n != 16u || (w <= 4u ? (w >= 3u && c > 6u) : (c >= 4u)))) {
        cs = qn_esc_cost(lo, hi, n, 2u);
        if (cs < best) {
                        best = cs, tag = 13u;
        }
        if (w > 4u) {
            cs = qn_esc_cost(lo, hi, n, 4u);
            if (cs < best) {
                                best = cs, tag = 14u;
            }
        }
        if (w >= 4u) {
            cs = qn_esc_cost(lo, hi, n, 3u);
            if (cs < best) {
                                best = cs, tag = 15u;
            }
        }
    }
    pl->tag = (uint8_t)tag;
    pl->w = (uint8_t)(tag <= 8u ? w : (tag == 13u ? 2u : (tag == 14u ? 4u : (tag == 15u ? 3u : 0u))));
    pl->cost = (uint8_t)best;
}
static uint8_t *qn_emit(uint8_t *p, const QnPlan *pl, unsigned n, int rgb)
{
    uint64_t lo = pl->lo, hi = pl->hi;
    unsigned tag = pl->tag, w = pl->w, chunks = (n + 7u) >> 3, nb, i;
    if (tag == 0u) return p;
    if (tag <= 8u) {
        uint64_t bv = (uint64_t)(1u << (w - 1u)) * QN_ONE;
        uint64_t u0 = QN_ADD8(lo, bv), u1 = QN_ADD8(hi, bv);
        if (n == 16u) {
                        qn_st64(p, qn_pack8(u0, w)), qn_st64(p + w, qn_pack8(u1, w));
            return p + 2u * w;
        }
                nb = (n * w + 7u) / 8u, u0 &= QN_LOMASK(n), u1 &= QN_HIMASK(n);
        {
            uint8_t t[16];
                        qn_st64(t, qn_pack8(u0, w)), qn_st64(t + w, qn_pack8(u1, w)), memcpy(p, t, nb);
        }
        return p + nb;
    }
    {
        uint8_t b[16];
                qn_st64(b, lo), qn_st64(b + 8, hi);
        if (tag == 9u) {
            unsigned bm = qn_compact(QN_NZMASK(lo)) | (qn_compact(QN_NZMASK(hi)) << 8);
            unsigned pos = qn_ctz16(bm);
            *p++ = (uint8_t)((pos & 15u) | ((b[pos] & 15u) << 4));
            return p;
        }
        if (tag == 12u) {
            unsigned bm = qn_compact(QN_NZMASK(lo)) | (qn_compact(QN_NZMASK(hi)) << 8);
            unsigned p0 = qn_ctz16(bm), p1;
                        bm &= bm - 1u, p1 = qn_ctz16(bm), p[0] = (uint8_t)((p0 & 15u) | ((p1 & 15u) << 4)), p[1] = b[p0];
            p[2] = b[p1];
            return p + 3;
        }
        if (tag == 10u || tag == 11u) {
            unsigned bm = qn_compact(QN_NZMASK(lo)) | (qn_compact(QN_NZMASK(hi)) << 8);
            unsigned m = bm, k = 0, cur = 0;
            for (i = 0; i < chunks; i++)
                p[i] = (uint8_t)(bm >> (8u * i));
            p += chunks;
            if (tag == 10u) {
                while (m) {
                    unsigned pos = qn_ctz16(m), dv;
                                        m &= m - 1u, dv = b[pos] & 15u;
                    if ((k & 1u) == 0u) cur = dv;
                    else
                        *p++ = (uint8_t)(cur | (dv << 4));
                    k++;
                }
                if (k & 1u) *p++ = (uint8_t)cur;
            } else {
                while (m) {
                    unsigned pos = qn_ctz16(m);
                                        m &= m - 1u, *p++ = b[pos];
                }
            }
            return p;
        }
        if (tag == 13u && rgb) {
            *p++ = b[0];
            return p;
        }
        {
            unsigned k = tag == 13u ? 2u : (tag == 14u ? 4u : 3u);
            unsigned bias = 1u << (k - 1u), esc = (1u << k) - 1u;
            uint64_t u0 = QN_ADD8(lo, (uint64_t)bias * QN_ONE);
            uint64_t u1 = QN_ADD8(hi, (uint64_t)bias * QN_ONE);
            uint64_t g0 = QN_GE(u0, esc), g1 = QN_GE(u1, esc);
            uint64_t m0 = (g0 >> 7) * 0xFFull, m1 = (g1 >> 7) * 0xFFull;
            unsigned bm;
                        u0 = (u0 & ~m0) | ((uint64_t)esc * QN_ONE & m0), u1 = (u1 & ~m1) | ((uint64_t)esc * QN_ONE & m1);
            bm = qn_compact(g0) | (qn_compact(g1) << 8);
            if (n == 16u) {
                                qn_st64(p, qn_pack8(u0, k)), qn_st64(p + k, qn_pack8(u1, k)), p += 2u * k;
            } else {
                uint8_t t[16];
                                nb = (n * k + 7u) / 8u, u0 &= QN_LOMASK(n), u1 &= QN_HIMASK(n), qn_st64(t, qn_pack8(u0, k));
                                qn_st64(t + k, qn_pack8(u1, k)), memcpy(p, t, nb), p += nb;
            }
            while (bm) {
                unsigned pos = qn_ctz16(bm);
                                bm &= bm - 1u, *p++ = b[pos];
            }
            return p;
        }
    }
}
static int qn_get_block(const uint8_t **pp, const uint8_t *end, unsigned tag, unsigned n, int rgb, uint64_t *lo, uint64_t *hi)
{
    const uint8_t *p = *pp;
    uint8_t b[16] = {0};
    unsigned i, chunks = (n + 7u) >> 3;
    if (tag < 10u || (rgb && tag >= 14u)) return 0;
    if (tag == 10u || tag == 11u) {
        unsigned bm = 0, m;
        if ((size_t)(end - p) < chunks) return 0;
        for (i = 0; i < chunks; i++)
            bm |= (unsigned)p[i] << (8u * i);
        p += chunks;
        if (!bm || (bm >> n) != 0u) return 0;
        m = bm;
        if (tag == 10u) {
            unsigned k = 0, cur = 0;
            while (m) {
                unsigned pos = qn_ctz16(m), dv;
                m &= m - 1u;
                if ((k & 1u) == 0u) {
                    if (p >= end) return 0;
                    cur = *p++;
                }
                                dv = (k & 1u) ? (cur >> 4) : (cur & 15u), b[pos] = (uint8_t)((dv & 8u) ? (dv | 0xF0u) : dv), k++;
            }
        } else {
            while (m) {
                unsigned pos = qn_ctz16(m);
                m &= m - 1u;
                if (p >= end) return 0;
                b[pos] = *p++;
            }
        }
    } else if (tag == 12u) {
        unsigned byte, p0, p1;
        if ((size_t)(end - p) < 3u) return 0;
                byte = p[0], p0 = byte & 15u, p1 = byte >> 4;
        if (p1 <= p0 || p1 >= n) return 0;
                b[p0] = p[1], b[p1] = p[2], p += 3;
    } else if (tag == 13u && rgb) {
        if (p >= end) return 0;
        memset(b, *p++, 16);
    } else {
        unsigned k = tag == 13u ? 2u : (tag == 14u ? 4u : 3u);
        unsigned bias = 1u << (k - 1u), esc = (1u << k) - 1u;
        unsigned nb = (n * k + 7u) / 8u, bm;
        uint8_t c[16] = {0};
        uint64_t u0, u1, g0, g1;
        if (tag < 13u || tag > 15u) return 0;
        if ((size_t)(end - p) < nb) return 0;
                memcpy(c, p, nb), p += nb, u0 = qn_unpack8(qn_ld64(c), k), u1 = qn_unpack8(qn_ld64(c + k), k);
                g0 = QN_GE(u0, esc), g1 = QN_GE(u1, esc), bm = qn_compact(g0) | (qn_compact(g1) << 8);
                u0 = QN_SUB8(u0, (uint64_t)bias * QN_ONE), u1 = QN_SUB8(u1, (uint64_t)bias * QN_ONE);
        while (bm) {
            unsigned pos = qn_ctz16(bm), sh;
            uint64_t m;
            bm &= bm - 1u;
            if (p >= end) return 0;
                        sh = (pos & 7u) * 8u, m = 0xFFull << sh;
            if (pos < 8u) u0 = (u0 & ~m) | ((uint64_t)*p++ << sh);
            else
                u1 = (u1 & ~m) | ((uint64_t)*p++ << sh);
        }
                *lo = u0, *hi = u1, *pp = p;
        return 1;
    }
        *lo = qn_ld64(b), *hi = qn_ld64(b + 8), *pp = p;
    return 1;
}
static int qn_decode_chan(const uint8_t **pp, const uint8_t *end, unsigned tag, unsigned n, unsigned pred, uint64_t up0, uint64_t up1, unsigned prev, uint64_t *o0, uint64_t *o1, int rgb)
{
    const uint8_t *p = *pp;
    if (tag == 0u) {
        if (pred) {
                        *o0 = up0, *o1 = up1;
        } else {
                        *o0 = (uint64_t)prev * QN_ONE, *o1 = *o0;
        }
        return 1;
    }
    if (tag == 9u) {
        unsigned byte, pos, dv;
        if (p >= end) return 0;
                byte = *p++, pos = byte & 15u;
        if (pos >= n) return 0;
        dv = byte >> 4;
        if (dv & 8u) dv |= 0xF0u;
        if (pred) {
            unsigned sh = (pos & 7u) * 8u;
            uint64_t d0 = 0, d1 = 0;
            if (pos < 8u) d0 = (uint64_t)dv << sh;
            else
                d1 = (uint64_t)dv << sh;
                        *o0 = QN_ADD8(up0, d0), *o1 = QN_ADD8(up1, d1);
        } else {
            unsigned i;
            uint64_t v0 = 0, v1 = 0;
            for (i = 0; i < 16u; i++) {
                unsigned v = (i < pos) ? prev : ((prev + dv) & 255u);
                if (i < 8u) v0 |= (uint64_t)v << (8u * i);
                else
                    v1 |= (uint64_t)v << (8u * (i - 8u));
            }
                        *o0 = v0, *o1 = v1;
        }
        *pp = p;
        return 1;
    }
    if (tag <= 8u) {
        unsigned w = tag;
        uint64_t c0, c1, bv = (uint64_t)(1u << (w - 1u)) * QN_ONE;
        if (n == 16u) {
            if (w <= 4u) {
                uint64_t v;
                if ((size_t)(end - p) < 2u * w) return 0;
                if ((size_t)(end - p) >= 8u) {
                    v = qn_ld64(p);
                } else {
                    uint8_t t[8] = {0};
                                        memcpy(t, p, 2u * w), v = qn_ld64(t);
                }
                                c0 = qn_unpack8(v, w), c1 = qn_unpack8(v >> (8u * w), w);
            } else {
                uint64_t v0, v1;
                if ((size_t)(end - p) < 2u * w) return 0;
                if ((size_t)(end - p) >= (size_t)w + 8u) {
                                        v0 = qn_ld64(p), v1 = qn_ld64(p + w);
                } else {
                    uint8_t t[16];
                                        memset(t, 0, sizeof t), memcpy(t, p, 2u * w), v0 = qn_ld64(t), v1 = qn_ld64(t + w);
                }
                                c0 = qn_unpack8(v0, w), c1 = qn_unpack8(v1, w);
            }
            p += 2u * w;
            if (pred) {
                                *o0 = QN_SUB8(QN_ADD8(up0, c0), bv), *o1 = QN_SUB8(QN_ADD8(up1, c1), bv);
            } else if (w <= 5u) {
                *o0 = QN_ADD8(QN_ADD8(c0 * QN_ONE, (uint64_t)prev * QN_ONE), qn_negvec[w]);
                *o1 = QN_ADD8(QN_ADD8(c1 * QN_ONE, (*o0 >> 56) * QN_ONE), qn_negvec[w]);
            } else {
                uint64_t d0 = QN_SUB8(c0, bv), d1 = QN_SUB8(c1, bv);
                qn_recon_left(d0, d1, prev, o0, o1);
            }
        } else {
            uint8_t t[16];
            unsigned nb = (n * w + 7u) / 8u;
            if ((size_t)(end - p) < nb) return 0;
                        memset(t, 0, sizeof t), memcpy(t, p, nb), p += nb, c0 = qn_ld64(t), c1 = qn_ld64(t + w);
                        c0 = QN_SUB8(qn_unpack8(c0, w), bv), c1 = QN_SUB8(qn_unpack8(c1, w), bv);
            if (pred) {
                                *o0 = QN_ADD8(up0, c0), *o1 = QN_ADD8(up1, c1);
            } else
                qn_recon_left(c0, c1, prev, o0, o1);
        }
        *pp = p;
        return 1;
    }
    {
        uint64_t d0 = 0, d1 = 0;
        if (!qn_get_block(&p, end, tag, n, rgb, &d0, &d1)) return 0;
        if (pred) {
                        *o0 = QN_ADD8(up0, d0), *o1 = QN_ADD8(up1, d1);
        } else
            qn_recon_left(d0, d1, prev, o0, o1);
        *pp = p;
        return 1;
    }
}
static void qn_enc_block(uint8_t **pp, uint32_t *field, const uint8_t *cur, unsigned n, unsigned prev, const uint8_t *up, int esc)
{
    uint64_t s0, s1, d0, d1, u0 = 0, u1 = 0;
    QnPlan pl, pu;
    unsigned pred = 0;
    if (n == 0u) {
        *field = 0;
        return;
    }
    qn_load_n(cur, n, &s0, &s1);
    if (n == 16u) {
        uint64_t pv = (uint64_t)prev * QN_ONE;
        if (((s0 ^ pv) | (s1 ^ pv)) == 0ull) {
            *field = 0;
            return;
        }
        if (up) {
                        u0 = qn_ld64(up), u1 = qn_ld64(up + 8);
            if (((s0 ^ u0) | (s1 ^ u1)) == 0ull) {
                *field = 1u;
                return;
            }
        }
    } else {
        unsigned i;
        int zl = 1, zu = up ? 1 : 0;
        for (i = 0; i < n; i++) {
            if (cur[i] != (uint8_t)prev) zl = 0;
            if (up && cur[i] != up[i]) zu = 0;
        }
        if (zl) {
            *field = 0;
            return;
        }
        if (zu) {
            *field = 1u;
            return;
        }
    }
    d0 = QN_SUB8(s0, (s0 << 8) | (uint64_t)prev) & QN_LOMASK(n);
        d1 = QN_SUB8(s1, (s1 << 8) | (s0 >> 56)) & QN_HIMASK(n), qn_plan(&pl, d0, d1, n, esc);
    if (up) {
                qn_load_n(up, n, &u0, &u1), d0 = QN_SUB8(s0, u0) & QN_LOMASK(n), d1 = QN_SUB8(s1, u1) & QN_HIMASK(n);
        qn_plan(&pu, d0, d1, n, esc);
        if (pu.cost < pl.cost) {
                        pl = pu, pred = 1;
        }
    }
        *field = pred | ((uint32_t)pl.tag << 1), *pp = qn_emit(*pp, &pl, n, 0);
}

/* ---- RGB24 / RGBA32: 16x1 macro groups, colour transform, B2R region ---- */
static void qn_tr4(uint32_t x0, uint32_t x1, uint32_t x2, uint32_t x3, uint32_t *y0, uint32_t *y1, uint32_t *y2, uint32_t *y3)
{
    uint32_t t0 = (x0 & 0x00ff00ffu) | ((x1 & 0x00ff00ffu) << 8);
    uint32_t t1 = ((x0 >> 8) & 0x00ff00ffu) | (x1 & 0xff00ff00u);
    uint32_t t2 = (x2 & 0x00ff00ffu) | ((x3 & 0x00ff00ffu) << 8);
    uint32_t t3 = ((x2 >> 8) & 0x00ff00ffu) | (x3 & 0xff00ff00u);
        *y0 = (t0 & 0xffffu) | ((t2 & 0xffffu) << 16), *y1 = ((t0 >> 16) & 0xffffu) | (t2 & 0xffff0000u);
        *y2 = (t1 & 0xffffu) | ((t3 & 0xffffu) << 16), *y3 = ((t1 >> 16) & 0xffffu) | (t3 & 0xffff0000u);
}
static uint32_t qn_ldpx(const uint8_t *p, const uint8_t *end)
{
    if (!end || p + 4 <= end) return qn_rd32le(p);
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16);
}
static void qn_extract(const uint8_t *p, const uint8_t *end, unsigned n, int nch, uint64_t *w0, uint64_t *w1)
{
    unsigned i;
    uint64_t w[4][2] = {{0}};
    if (n == 16u) {
        for (i = 0; i < 4u; i++) {
            const uint8_t *q = p + (size_t)i * 4u * (size_t)nch;
            uint32_t x0, x1, x2, x3, r, g, b, a;
            if (nch == 4) {
                                x0 = qn_rd32le(q), x1 = qn_rd32le(q + 4), x2 = qn_rd32le(q + 8), x3 = qn_rd32le(q + 12);
            } else {
                                x0 = qn_ldpx(q, end), x1 = qn_ldpx(q + 3, end), x2 = qn_ldpx(q + 6, end), x3 = qn_ldpx(q + 9, end);
            }
                        qn_tr4(x0, x1, x2, x3, &r, &b, &g, &a), w[0][i >> 1] |= (uint64_t)r << ((i & 1u) * 32u);
                        w[1][i >> 1] |= (uint64_t)g << ((i & 1u) * 32u), w[2][i >> 1] |= (uint64_t)b << ((i & 1u) * 32u);
            w[3][i >> 1] |= (uint64_t)a << ((i & 1u) * 32u);
        }
    } else {
        for (i = 0; i < n; i++) {
            const uint8_t *q = p + (size_t)i * (size_t)nch;
            unsigned sh = (i & 7u) * 8u, k = i >> 3;
                        w[0][k] |= (uint64_t)q[0] << sh, w[1][k] |= (uint64_t)q[1] << sh, w[2][k] |= (uint64_t)q[2] << sh;
            if (nch == 4) w[3][k] |= (uint64_t)q[3] << sh;
        }
    }
        w0[0] = w[0][0], w1[0] = w[0][1], w0[1] = w[1][0], w1[1] = w[1][1], w0[2] = w[2][0], w1[2] = w[2][1];
    if (nch == 4) {
                w0[3] = w[3][0], w1[3] = w[3][1];
    }
}
static void qn_fwd(uint64_t *w0, uint64_t *w1)
{
    uint64_t g0 = w0[1], g1 = w1[1];
        w0[0] = QN_SUB8(w0[0], g0), w1[0] = QN_SUB8(w1[0], g1), w0[2] = QN_SUB8(w0[2], g0), w1[2] = QN_SUB8(w1[2], g1);
}
static void qn_store_group(uint8_t *dst, const uint64_t *w0, const uint64_t *w1, unsigned n, int nch)
{
    uint64_t r0 = QN_ADD8(w0[0], w0[1]), r1 = QN_ADD8(w1[0], w1[1]);
    uint64_t g0 = w0[1], g1 = w1[1];
    uint64_t b0 = QN_ADD8(w0[2], w0[1]), b1 = QN_ADD8(w1[2], w1[1]);
    uint64_t a0 = nch == 4 ? w0[3] : 0ull, a1 = nch == 4 ? w1[3] : 0ull;
    unsigned k, i;
    if (n == 16u) {
        uint32_t r[4], g[4], b[4], a[4];
                r[0] = (uint32_t)r0, r[1] = (uint32_t)(r0 >> 32), r[2] = (uint32_t)r1, r[3] = (uint32_t)(r1 >> 32);
                g[0] = (uint32_t)g0, g[1] = (uint32_t)(g0 >> 32), g[2] = (uint32_t)g1, g[3] = (uint32_t)(g1 >> 32);
                b[0] = (uint32_t)b0, b[1] = (uint32_t)(b0 >> 32), b[2] = (uint32_t)b1, b[3] = (uint32_t)(b1 >> 32);
        if (nch == 4) {
                        a[0] = (uint32_t)a0, a[1] = (uint32_t)(a0 >> 32), a[2] = (uint32_t)a1, a[3] = (uint32_t)(a1 >> 32);
        }
        for (k = 0; k < 4u; k++) {
            uint32_t y0, y1, y2, y3;
            if (nch == 4) {
                                qn_tr4(r[k], g[k], b[k], a[k], &y0, &y1, &y2, &y3), qn_wr32le(dst + 16u * k, y0);
                                qn_wr32le(dst + 16u * k + 4u, y2), qn_wr32le(dst + 16u * k + 8u, y1);
                qn_wr32le(dst + 16u * k + 12u, y3);
            } else {
                                qn_tr4(r[k], g[k], b[k], 0u, &y0, &y1, &y2, &y3), qn_wr32le(dst + 12u * k, y0);
                                qn_wr32le(dst + 12u * k + 3u, y2), qn_wr32le(dst + 12u * k + 6u, y1);
                if (k < 3u) {
                    qn_wr32le(dst + 12u * k + 9u, y3);
                } else {
                                        dst[45] = (uint8_t)y3, dst[46] = (uint8_t)(y3 >> 8), dst[47] = (uint8_t)(y3 >> 16);
                }
            }
        }
        return;
    }
    for (i = 0; i < n; i++) {
        uint8_t *q = dst + (size_t)i * (size_t)nch;
        unsigned sh = (i & 7u) * 8u;
        uint64_t rw = i < 8u ? r0 : r1, gw = i < 8u ? g0 : g1, bw = i < 8u ? b0 : b1;
                q[0] = (uint8_t)(rw >> sh), q[1] = (uint8_t)(gw >> sh), q[2] = (uint8_t)(bw >> sh);
        if (nch == 4) q[3] = (uint8_t)((i < 8u ? a0 : a1) >> sh);
    }
}
static int qn_eq_prev(const uint8_t *p, unsigned n, int nch, const uint8_t prev[4])
{
    unsigned i;
    if (n == 16u) {
        uint64_t acc = 0;
        if (nch == 4) {
            uint64_t v = qn_rd32le(prev), pat = v | (v << 32);
            for (i = 0; i < 8u; i++)
                acc |= qn_ld64(p + 8u * i) ^ pat;
            return acc == 0ull;
        }
        {
            uint64_t v = (uint64_t)prev[0] | ((uint64_t)prev[1] << 8) | ((uint64_t)prev[2] << 16);
            uint64_t p0 = v | (v << 24) | ((v & 0xFFFFull) << 48);
            uint64_t p1 = (v >> 16) | (v << 8) | (v << 32) | ((v & 0xFFull) << 56);
            uint64_t p2 = (v >> 8) | (v << 16) | (v << 40);
            for (i = 0; i < 2u; i++) {
                                acc |= qn_ld64(p + 24u * i) ^ p0, acc |= qn_ld64(p + 24u * i + 8u) ^ p1;
                acc |= qn_ld64(p + 24u * i + 16u) ^ p2;
            }
            return acc == 0ull;
        }
    }
    for (i = 0; i < n; i++) {
        const uint8_t *q = p + (size_t)i * (size_t)nch;
        if (q[0] != prev[0] || q[1] != prev[1] || q[2] != prev[2]) return 0;
        if (nch == 4 && q[3] != prev[3]) return 0;
    }
    return 1;
}
static int qn_eq_up(const uint8_t *p, size_t rowbytes, unsigned n, int nch)
{
    if (n == 16u) {
        const uint8_t *u = p - rowbytes;
        uint64_t acc = 0;
        unsigned i, words = nch == 4 ? 8u : 6u;
        for (i = 0; i < words; i++)
            acc |= qn_ld64(p + 8u * i) ^ qn_ld64(u + 8u * i);
        return acc == 0ull;
    }
    return memcmp(p, p - rowbytes, (size_t)n * (size_t)nch) == 0;
}
static void qn_fill_prev(uint8_t *d, unsigned n, int nch, const uint8_t prev[4])
{
    unsigned i;
    if (nch == 4) {
        uint32_t v = qn_rd32le(prev);
        if (n == 16u) {
            uint64_t pat = (uint64_t)v | ((uint64_t)v << 32);
            for (i = 0; i < 8u; i++)
                qn_st64(d + 8u * i, pat);
        } else {
            for (i = 0; i < n; i++)
                qn_wr32le(d + 4u * i, v);
        }
        return;
    }
    if (n == 16u) {
        uint64_t v = (uint64_t)prev[0] | ((uint64_t)prev[1] << 8) | ((uint64_t)prev[2] << 16);
        uint64_t p0 = v | (v << 24) | ((v & 0xFFFFull) << 48);
        uint64_t p1 = (v >> 16) | (v << 8) | (v << 32) | ((v & 0xFFull) << 56);
        uint64_t p2 = (v >> 8) | (v << 16) | (v << 40);
                qn_st64(d, p0), qn_st64(d + 8, p1), qn_st64(d + 16, p2), qn_st64(d + 24, p0), qn_st64(d + 32, p1);
        qn_st64(d + 40, p2);
        return;
    }
    for (i = 0; i < n; i++) {
                d[3u * i] = prev[0], d[3u * i + 1u] = prev[1], d[3u * i + 2u] = prev[2];
    }
}
static unsigned qn_hash(uint32_t px)
{
    return ((px & 0xFFu) * 3u + ((px >> 8) & 0xFFu) * 5u +
            ((px >> 16) & 0xFFu) * 7u + (px >> 24) * 11u) & 63u;
}
static void qn_cache_note(uint32_t cache[64], uint32_t px)
{
    cache[qn_hash(px)] = px;
}
static void qn_cache_group(uint32_t cache[64], const uint8_t *p, unsigned n)
{
    unsigned i;
    for (i = 0; i < n; i++)
        qn_cache_note(cache, qn_rd32le(p + 4u * i));
}
static int qn_region_build(const uint8_t *p, const uint8_t *end, unsigned n, int nch, const uint8_t start_prev[4], uint32_t cache[64], uint8_t *uidx, uint32_t *uval, unsigned *un, uint8_t *out, unsigned *run_io)
{
    uint32_t cur = qn_rd32le(start_prev);
    unsigned i, len = 0, run = *run_io;
    if (nch == 3) cur |= 0xFF000000u;
    for (i = 0; i < n; i++) {
        const uint8_t *q = p + (size_t)i * (size_t)nch;
        uint32_t px;
        unsigned h;
        int dr, dg, db, da;
        if (nch == 4) px = qn_rd32le(q);
        else
            px = (qn_ldpx(q, end) & 0xFFFFFFu) | 0xFF000000u;
        if (px == cur) {
            run++;
            if (run == 60u) {
                                out[len++] = (uint8_t)(0xC0u | (run - 1u)), run = 0;
            }
            continue;
        }
        if (run > 0u) {
                        out[len++] = (uint8_t)(0xC0u | (run - 1u)), run = 0;
        }
        h = qn_hash(px);
        if (cache[h] == px) {
            out[len++] = (uint8_t)h;
        } else {
                        dr = (int)(px & 0xFFu) - (int)(cur & 0xFFu), dg = (int)((px >> 8) & 0xFFu) - (int)((cur >> 8) & 0xFFu);
                        db = (int)((px >> 16) & 0xFFu) - (int)((cur >> 16) & 0xFFu), da = (int)(px >> 24) - (int)(cur >> 24);
            if (da == 0) {
                if (dr >= -2 && dr <= 1 && dg >= -2 && dg <= 1 && db >= -2 && db <= 1) {
                    out[len++] = (uint8_t)(0x40u | ((dr + 2) << 4) | ((dg + 2) << 2) | (db + 2));
                } else if (dg >= -32 && dg <= 31 && dr - dg >= -8 && dr - dg <= 7 &&
                           db - dg >= -8 && db - dg <= 7) {
                    out[len++] = (uint8_t)(0x80u | (dg + 32));
                    out[len++] = (uint8_t)(((dr - dg + 8) << 4) | (db - dg + 8));
                } else {
                                        out[len++] = 0xFEu, out[len++] = (uint8_t)px, out[len++] = (uint8_t)(px >> 8);
                    out[len++] = (uint8_t)(px >> 16);
                }
            } else {
                                out[len++] = 0xFFu, qn_wr32le(out + len, px), len += 4;
            }
                        uidx[*un] = (uint8_t)h, uval[*un] = cache[h], (*un)++, cache[h] = px;
        }
        cur = px;
    }
    *run_io = run;
    return (int)len;
}
static uint8_t *qn_emit_run(uint8_t *dst, unsigned kind, unsigned cnt)
{
    if (cnt < 63u) {
        *dst++ = (uint8_t)(kind | (cnt << 2));
        return dst;
    }
        *dst++ = (uint8_t)(kind | (63u << 2)), *dst++ = (uint8_t)(cnt - 63u);
    return dst;
}
static void qn_adv(uint32_t *x, uint32_t *y, uint32_t w, unsigned n)
{
    *x += n;
    if (*x >= w) {
                *x = 0, (*y)++;
    }
}
static unsigned qn_est(uint64_t d0, uint64_t d1, unsigned chunks)
{
    if ((d0 | d1) == 0ull) return 0u;
    return chunks * qn_width(d0, d1);
}
static unsigned qn_scan_left(const uint8_t *px, uint32_t w, uint32_t h, uint32_t *cx, uint32_t *cy, unsigned n, int nch, const uint8_t prev[4], unsigned limit)
{
    unsigned cnt = 1;
    uint32_t x = *cx, y = *cy;
    qn_adv(&x, &y, w, n);
    while (cnt < limit && y < h) {
        unsigned nn = (w - x < 16u) ? (w - x) : 16u;
        const uint8_t *q = px + ((size_t)y * w + x) * (size_t)nch;
        if (!qn_eq_prev(q, nn, nch, prev)) break;
                cnt++, qn_adv(&x, &y, w, nn);
    }
        *cx = x, *cy = y;
    return cnt;
}
static unsigned qn_scan_up(const uint8_t *px, uint32_t w, uint32_t h, size_t rowbytes, uint32_t *cx, uint32_t *cy, unsigned n, int nch, const uint8_t **lp)
{
    unsigned cnt = 1;
    uint32_t x = *cx, y = *cy;
    qn_adv(&x, &y, w, n);
    while (cnt < 318u && y < h) {
        unsigned nn = (w - x < 16u) ? (w - x) : 16u;
        const uint8_t *q = px + ((size_t)y * w + x) * (size_t)nch;
        if (!qn_eq_up(q, rowbytes, nn, nch)) break;
                *lp = q + (size_t)(nn - 1u) * (size_t)nch, cnt++, qn_adv(&x, &y, w, nn);
    }
        *cx = x, *cy = y;
    return cnt;
}
static int qn_rgb_encode(const uint8_t *px, uint32_t w, uint32_t h, int nch, uint8_t **out, size_t *out_n)
{
    uint64_t groups, raw_n, cap;
    uint8_t *buf, *dst, prev[4] = {0, 0, 0, 255};
    uint32_t cache[64];
    uint32_t gpr = (w + 15u) >> 4, x = 0, y = 0;
    size_t rowbytes = (size_t)w * (size_t)nch;
    int rq_open = 0;
    unsigned rq_count = 0, rq_run = 0;
    uint8_t *rq_count_pos = 0;
    const uint8_t *raw_end;
        raw_n = (uint64_t)w * h * nch, groups = (uint64_t)gpr * h;
    cap = 14ull + groups * (nch == 3 ? 56ull : 74ull) + 64ull;
    if (cap > (uint64_t)SIZE_MAX) return QOI_NEXT_ERR_LIMIT;
    buf = (uint8_t *)malloc((size_t)cap);
    if (!buf) return QOI_NEXT_ERR_CAPACITY;
        qn_put_header(buf, qn_flags[nch == 3 ? 0 : 1], w, h), dst = buf + 14, memset(cache, 0, sizeof cache);
    raw_end = px + (size_t)raw_n;
#define QN_RQ_CLOSE() \
    do { \
        if (rq_open) { \
            if (rq_run > 0u) \
                *dst++ = (uint8_t)(0xC0u | (rq_run - 1u)); \
            *rq_count_pos = (uint8_t)rq_count; \
            rq_open = 0; \
            rq_count = 0; \
            rq_run = 0; \
        } \
    } while (0)
    while (y < h) {
        unsigned n = (w - x < 16u) ? (w - x) : 16u;
        const uint8_t *p = px + ((size_t)y * w + x) * (size_t)nch;
        const uint8_t *gend = (nch == 3 && p + (size_t)n * 3u >= raw_end) ? raw_end : 0;
        int leftz = qn_eq_prev(p, n, nch, prev);
        if (leftz && rq_open) {
            uint32_t fx = x, fy = y;
            unsigned sg = qn_scan_left(px, w, h, &fx, &fy, n, nch, prev, 12u);
            if (sg >= 12u) {
                uint32_t cx = x, cy = y;
                unsigned cnt = qn_scan_left(px, w, h, &cx, &cy, n, nch, prev, 318u);
                QN_RQ_CLOSE();
                dst = qn_emit_run(dst, 1u, cnt), qn_cache_note(cache, qn_rd32le(prev)), x = cx, y = cy;
                continue;
            }
        }
        if (leftz && !rq_open) {
            uint32_t cx = x, cy = y;
            unsigned cnt = qn_scan_left(px, w, h, &cx, &cy, n, nch, prev, 318u);
            QN_RQ_CLOSE();
            dst = qn_emit_run(dst, 1u, cnt), qn_cache_note(cache, qn_rd32le(prev)), x = cx, y = cy;
            continue;
        }
        if (!leftz && y > 0u && qn_eq_up(p, rowbytes, n, nch)) {
            const uint8_t *lp = p + (size_t)(n - 1u) * (size_t)nch;
            uint32_t cx = x, cy = y;
            unsigned cnt = qn_scan_up(px, w, h, rowbytes, &cx, &cy, n, nch, &lp);
            QN_RQ_CLOSE();
            dst = qn_emit_run(dst, 2u, cnt), memcpy(prev, lp, (size_t)nch);
            if (nch == 3) prev[3] = 255;
            qn_cache_note(cache, qn_rd32le(prev)), x = cx, y = cy;
            continue;
        }
        {
            uint64_t w0[4], w1[4], up0[4] = {0}, up1[4] = {0};
            uint64_t dl0[4], dl1[4], du0[4], du1[4];
            QnPlan pl[4];
            unsigned chunks = (n + 7u) >> 3, estl = 0, estu = 0, pt[3];
            unsigned base_cost, rqrun_next, rqc, c, un = 0;
            int alpha_const = 1, hasup = y > 0u, pred, apred = 0;
            const uint8_t *up_p = hasup ? px + ((size_t)(y - 1u) * w + x) * (size_t)nch : 0;
            uint8_t rqbuf[96], uidx[16];
            uint32_t uval[16];
            int rqlen;
            qn_extract(p, gend, n, nch, w0, w1);
            if (nch == 4) {
                uint64_t a0 = w0[3] & QN_LOMASK(n), a1 = w1[3] & QN_HIMASK(n);
                uint64_t pa = (uint64_t)prev[3] * QN_ONE;
                alpha_const = ((a0 ^ pa) == 0ull && (a1 ^ pa) == 0ull);
            }
            qn_fwd(w0, w1);
            if (hasup) {
                                qn_extract(up_p, 0, n, nch, up0, up1), qn_fwd(up0, up1);
                for (c = 0; c < (unsigned)nch; c++) {
                                        du0[c] = QN_SUB8(w0[c], up0[c]) & QN_LOMASK(n), du1[c] = QN_SUB8(w1[c], up1[c]) & QN_HIMASK(n);
                }
            }
                        pt[0] = (prev[0] - prev[1]) & 255u, pt[1] = prev[1], pt[2] = (prev[2] - prev[1]) & 255u;
            for (c = 0; c < 3u; c++) {
                dl0[c] = QN_SUB8(w0[c], (w0[c] << 8) | (uint64_t)pt[c]) & QN_LOMASK(n);
                dl1[c] = QN_SUB8(w1[c], (w1[c] << 8) | (w0[c] >> 56)) & QN_HIMASK(n);
                estl += qn_est(dl0[c], dl1[c], chunks);
                if (hasup) estu += qn_est(du0[c], du1[c], chunks);
            }
            if (nch == 4) {
                dl0[3] = QN_SUB8(w0[3], (w0[3] << 8) | (uint64_t)prev[3]) & QN_LOMASK(n);
                dl1[3] = QN_SUB8(w1[3], (w1[3] << 8) | (w0[3] >> 56)) & QN_HIMASK(n);
            }
            pred = (hasup && estu < estl) ? 1 : 0;
            if (nch == 4) {
                unsigned al = qn_est(dl0[3], dl1[3], chunks);
                unsigned au = hasup ? qn_est(du0[3], du1[3], chunks) : 0u;
                apred = (hasup && au < al) ? 1 : 0;
            }
            for (c = 0; c < 3u; c++)
                qn_plan(&pl[c], pred ? du0[c] : dl0[c], pred ? du1[c] : dl1[c], n, 0);
            if (nch == 4 && !alpha_const) {
                qn_plan(&pl[3], apred ? du0[3] : dl0[3], apred ? du1[3] : dl1[3], n, 0);
                base_cost = 4u + pl[0].cost + pl[1].cost + pl[2].cost + pl[3].cost;
            } else {
                base_cost = 2u + pl[0].cost + pl[1].cost + pl[2].cost;
            }
            rqrun_next = rq_open ? rq_run : 0u;
            rqlen = qn_region_build(p, gend, n, nch, prev, cache, uidx, uval, &un, rqbuf, &rqrun_next);
            rqc = (unsigned)rqlen + (rq_open ? 0u : 2u);
            if (rqc <= base_cost + 1u) {
                if (!rq_open) {
                                        *dst++ = 0x13u, rq_count_pos = dst, *dst++ = 0, rq_open = 1, rq_count = 0, rq_run = 0;
                }
                                memcpy(dst, rqbuf, (size_t)rqlen), dst += rqlen, rq_count++, rq_run = rqrun_next;
                memcpy(prev, p + (size_t)(n - 1u) * (size_t)nch, (size_t)nch);
                if (nch == 3) prev[3] = 255;
                x += n;
                if (x >= w) {
                                        x = 0, y++;
                }
                if (rq_count == 255u) QN_RQ_CLOSE();
                continue;
            }
            while (un > 0u) {
                                un--, cache[uidx[un]] = uval[un];
            }
            QN_RQ_CLOSE();
            {
                unsigned hh, h24;
                if (nch == 3 || alpha_const) {
                    hh = (unsigned)(pred << 2) | ((unsigned)pl[0].tag << 3) |
                         ((unsigned)pl[1].tag << 7) | ((unsigned)pl[2].tag << 11);
                                        dst[0] = (uint8_t)hh, dst[1] = (uint8_t)(hh >> 8), dst += 2;
                } else {
                    h24 = (unsigned)pred | ((unsigned)pl[0].tag << 1) |
                          ((unsigned)pl[1].tag << 5) | ((unsigned)pl[2].tag << 9) |
                          ((unsigned)apred << 13) | ((unsigned)pl[3].tag << 14);
                                        *dst++ = 3u, dst[0] = (uint8_t)h24, dst[1] = (uint8_t)(h24 >> 8), dst[2] = (uint8_t)(h24 >> 16);
                    dst += 3;
                }
            }
            for (c = 0; c < 3u; c++)
                dst = qn_emit(dst, &pl[c], n, 1);
            if (nch == 4 && !alpha_const) dst = qn_emit(dst, &pl[3], n, 1);
            memcpy(prev, p + (size_t)(n - 1u) * (size_t)nch, (size_t)nch);
            if (nch == 3) prev[3] = 255;
            qn_cache_note(cache, qn_rd32le(prev));
            if (nch == 4 && !alpha_const) qn_cache_group(cache, p, n);
            x += n;
            if (x >= w) {
                                x = 0, y++;
            }
        }
    }
    QN_RQ_CLOSE();
#undef QN_RQ_CLOSE
    if ((size_t)(dst - buf) > (size_t)cap) {
        free(buf);
        return QOI_NEXT_ERR_LIMIT;
    }
        *out = buf, *out_n = (size_t)(dst - buf);
    return QOI_NEXT_OK;
}
static int qn_rgb_b1(const uint8_t **pp, const uint8_t *end, uint8_t *dst, const uint8_t *up, unsigned n, int nch, const uint8_t prev[4], unsigned pred, unsigned apred, unsigned t0, unsigned t1, unsigned t2, unsigned atag)
{
    uint64_t up0[4], up1[4], cw0[4], cw1[4];
    unsigned pt[3], tags[3], c;
    if ((pred || apred) && !up) return 0;
    if (pred || apred) {
                qn_extract(up, 0, n, nch, up0, up1), qn_fwd(up0, up1);
    }
        pt[0] = (prev[0] - prev[1]) & 255u, pt[1] = prev[1], pt[2] = (prev[2] - prev[1]) & 255u, tags[0] = t0, tags[1] = t1;
    tags[2] = t2;
    for (c = 0; c < 3u; c++) {
        if (!qn_decode_chan(pp, end, tags[c], n, pred, up0[c], up1[c], pt[c], &cw0[c], &cw1[c], 1)) return 0;
    }
    if (nch == 4) {
        if (!qn_decode_chan(pp, end, atag, n, apred, up0[3], up1[3], prev[3], &cw0[3], &cw1[3], 1)) return 0;
    }
    qn_store_group(dst, cw0, cw1, n, nch);
    return 1;
}
static void qn_put_px(uint8_t **d, uint32_t *cx, uint32_t *cy, uint32_t w, int nch, uint32_t px, unsigned count)
{
    uint8_t *q = *d;
    while (count > 0u) {
        unsigned take = count, avail = w - *cx;
        if (take > avail) take = avail;
        if (nch == 4) {
            unsigned i;
            for (i = 0; i < take; i++)
                qn_wr32le(q + 4u * i, px);
            q += 4u * take;
        } else {
            unsigned i;
            uint8_t r = (uint8_t)px, g = (uint8_t)(px >> 8), b = (uint8_t)(px >> 16);
            for (i = 0; i < take; i++) {
                                q[0] = r, q[1] = g, q[2] = b, q += 3;
            }
        }
                *cx += take, count -= take;
        if (*cx >= w) {
                        *cx = 0, (*cy)++;
        }
    }
    *d = q;
}
static int qn_rgb_decode(const uint8_t *in, size_t in_n, uint8_t *pix, uint32_t w, uint32_t h, int nch)
{
    const uint8_t *p = in, *end = in + in_n;
    uint8_t prev[4] = {0, 0, 0, 255};
    uint32_t cache[64];
    uint32_t gpr = (w + 15u) >> 4, x = 0, y = 0;
    memset(cache, 0, sizeof cache);
    while (y < h) {
        unsigned n = (w - x < 16u) ? (w - x) : 16u, b0, kind;
        uint8_t *dst = pix + ((size_t)y * w + x) * (size_t)nch;
        if (p >= end) return QOI_NEXT_ERR_GRAMMAR;
                b0 = *p++, kind = b0 & 3u;
        if (kind == 1u || kind == 2u) {
            unsigned c6 = b0 >> 2, cnt;
            if (c6 == 0u) return QOI_NEXT_ERR_GRAMMAR;
            if (c6 == 63u) {
                if (p >= end) return QOI_NEXT_ERR_GRAMMAR;
                cnt = 63u + *p++;
            } else
                cnt = c6;
            if (kind == 2u && y == 0u) return QOI_NEXT_ERR_GRAMMAR;
            if ((uint64_t)cnt > (uint64_t)(gpr - (x >> 4)) + (uint64_t)(h - 1u - y) * gpr) return QOI_NEXT_ERR_GRAMMAR;
            while (cnt--) {
                unsigned nn = (w - x < 16u) ? (w - x) : 16u;
                uint8_t *d = pix + ((size_t)y * w + x) * (size_t)nch;
                if (kind == 1u) {
                    qn_fill_prev(d, nn, nch, prev);
                } else {
                    if (y == 0u) return QOI_NEXT_ERR_GRAMMAR;
                    memcpy(d, d - (size_t)w * (size_t)nch, (size_t)nn * (size_t)nch);
                    memcpy(prev, d + (size_t)(nn - 1u) * (size_t)nch, (size_t)nch);
                }
                x += nn;
                if (x >= w) {
                                        x = 0, y++;
                }
            }
            qn_cache_note(cache, qn_rd32le(prev));
            continue;
        }
        if (kind == 3u) {
            unsigned sub = b0 >> 2;
            if (sub == 0u) {
                unsigned h24, pred, apred, t0, t1, t2, atag;
                const uint8_t *up = 0;
                if (nch != 4) return QOI_NEXT_ERR_GRAMMAR;
                if ((size_t)(end - p) < 3u) return QOI_NEXT_ERR_GRAMMAR;
                                h24 = (unsigned)p[0] | ((unsigned)p[1] << 8) | ((unsigned)p[2] << 16), p += 3;
                if (h24 >> 18) return QOI_NEXT_ERR_GRAMMAR;
                                pred = h24 & 1u, t0 = (h24 >> 1) & 15u, t1 = (h24 >> 5) & 15u, t2 = (h24 >> 9) & 15u;
                                apred = (h24 >> 13) & 1u, atag = (h24 >> 14) & 15u;
                if ((pred || apred) && y == 0u) return QOI_NEXT_ERR_GRAMMAR;
                if (pred || apred) up = pix + ((size_t)(y - 1u) * w + x) * (size_t)nch;
                if (!qn_rgb_b1(&p, end, dst, up, n, nch, prev, pred, apred, t0, t1, t2, atag))
                    return QOI_NEXT_ERR_GRAMMAR;
                                memcpy(prev, dst + (size_t)(n - 1u) * (size_t)nch, (size_t)nch), qn_cache_note(cache, qn_rd32le(prev));
                                qn_cache_group(cache, dst, n), x += n;
                if (x >= w) {
                                        x = 0, y++;
                }
                continue;
            }
            if (sub == 4u) {
                unsigned cntg, gi, count = 1;
                uint64_t target = 0, done = 0;
                uint32_t cx = x, cy = y, rx = x, ry = y, cur;
                uint8_t *d;
                if (p >= end) return QOI_NEXT_ERR_GRAMMAR;
                cntg = *p++;
                if (cntg == 0u) return QOI_NEXT_ERR_GRAMMAR;
                for (gi = 0; gi < cntg; gi++) {
                    unsigned nn;
                    if (ry >= h) return QOI_NEXT_ERR_GRAMMAR;
                                        nn = (w - rx < 16u) ? (w - rx) : 16u, target += nn, rx += nn;
                    if (rx >= w) {
                                                rx = 0, ry++;
                    }
                }
                cur = qn_rd32le(prev);
                if (nch == 3) cur |= 0xFF000000u;
                d = dst;
                while (done < target) {
                    unsigned code;
                    if (p >= end) return QOI_NEXT_ERR_GRAMMAR;
                                        code = *p++, count = 1;
                    if (code == 0xFEu) {
                        if ((size_t)(end - p) < 3u) return QOI_NEXT_ERR_GRAMMAR;
                        cur = (cur & 0xFF000000u) | (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16);
                        if (nch == 3) cur |= 0xFF000000u;
                        p += 3;
                    } else if (code == 0xFFu) {
                        if (nch != 4 || (size_t)(end - p) < 4u) return QOI_NEXT_ERR_GRAMMAR;
                                                cur = qn_rd32le(p), p += 4;
                    } else if (code < 0x40u) {
                        cur = cache[code & 63u];
                        if (nch == 3) cur |= 0xFF000000u;
                    } else if (code < 0x80u) {
                        int dr = (int)((code >> 4) & 3u) - 2, dg = (int)((code >> 2) & 3u) - 2, db = (int)(code & 3u) - 2;
                        cur = (uint32_t)((int)(cur & 0xFFu) + dr) | ((uint32_t)((int)((cur >> 8) & 0xFFu) + dg) << 8) |
                              ((uint32_t)((int)((cur >> 16) & 0xFFu) + db) << 16) | (cur & 0xFF000000u);
                    } else if (code < 0xC0u) {
                        unsigned b2;
                        int dg, dr, db;
                        if (p >= end) return QOI_NEXT_ERR_GRAMMAR;
                                                b2 = *p++, dg = (int)(code & 0x3Fu) - 32, dr = dg - 8 + (int)((b2 >> 4) & 15u);
                        db = dg - 8 + (int)(b2 & 15u);
                        cur = (uint32_t)((int)(cur & 0xFFu) + dr) | ((uint32_t)((int)((cur >> 8) & 0xFFu) + dg) << 8) |
                              ((uint32_t)((int)((cur >> 16) & 0xFFu) + db) << 16) | (cur & 0xFF000000u);
                    } else if (code >= 0xFCu) {
                        return QOI_NEXT_ERR_GRAMMAR;
                    } else
                        count = (code & 63u) + 1u;
                    if (done + count > target) return QOI_NEXT_ERR_GRAMMAR;
                                        qn_cache_note(cache, cur), qn_put_px(&d, &cx, &cy, w, nch, cur, count);
                    done += count;
                }
                qn_wr32le(prev, cur);
                if (nch == 3) prev[3] = 255;
                                x = cx, y = cy;
                continue;
            }
            return QOI_NEXT_ERR_GRAMMAR;
        }
        {
            unsigned h16, pred, t0, t1, t2;
            const uint8_t *up = 0;
            if (p >= end) return QOI_NEXT_ERR_GRAMMAR;
            h16 = b0 | ((unsigned)(*p++) << 8);
            if (h16 >> 15) return QOI_NEXT_ERR_GRAMMAR;
                        pred = (h16 >> 2) & 1u, t0 = (h16 >> 3) & 15u, t1 = (h16 >> 7) & 15u, t2 = (h16 >> 11) & 15u;
            if (pred && y == 0u) return QOI_NEXT_ERR_GRAMMAR;
            if (pred) up = pix + ((size_t)(y - 1u) * w + x) * (size_t)nch;
            if (!qn_rgb_b1(&p, end, dst, up, n, nch, prev, pred, 0u, t0, t1, t2, 0u)) return QOI_NEXT_ERR_GRAMMAR;
            memcpy(prev, dst + (size_t)(n - 1u) * (size_t)nch, (size_t)nch);
            if (nch == 3) prev[3] = 255;
                        qn_cache_note(cache, qn_rd32le(prev)), x += n;
            if (x >= w) {
                                x = 0, y++;
            }
        }
    }
    if (p != end) return QOI_NEXT_ERR_TRAILING;
    return QOI_NEXT_OK;
}

/* ---- I420 / YUVA420P: 32x2 macro groups, 4Y+1U+1V(+4A) blocks ---- */
typedef struct {
    const uint8_t *cur;
    const uint8_t *up;
    unsigned n, prev;
} QnSlot;
static void qn_yuv_slots(QnSlot s[6], const uint8_t *yr0, const uint8_t *yr1, const uint8_t *ur, const uint8_t *vr, uint32_t W, uint32_t cw, uint32_t n0, uint32_t n1, uint32_t nc, uint32_t rows, unsigned py0, unsigned py1, unsigned pu, unsigned pv, int have_up)
{
        s[0].cur = yr0, s[0].n = n0, s[0].prev = py0, s[0].up = have_up ? yr0 - W : 0, s[1].cur = n1 ? yr0 + 16 : yr0;
        s[1].n = n1, s[1].prev = n1 ? (unsigned)yr0[15] : py0, s[1].up = (have_up && n1) ? yr0 - W + 16 : 0;
        s[2].cur = rows == 2u ? yr1 : yr0, s[2].n = rows == 2u ? n0 : 0u, s[2].prev = py1;
        s[2].up = (have_up && rows == 2u) ? yr0 : 0, s[3].cur = (rows == 2u && n1) ? yr1 + 16 : (rows == 2u ? yr1 : yr0);
        s[3].n = rows == 2u ? n1 : 0u, s[3].prev = (rows == 2u && n1) ? (unsigned)yr1[15] : py1;
        s[3].up = (have_up && rows == 2u && n1) ? yr0 + 16 : 0, s[4].cur = ur, s[4].n = nc, s[4].prev = pu;
        s[4].up = have_up ? ur - cw : 0, s[5].cur = vr, s[5].n = nc, s[5].prev = pv, s[5].up = have_up ? vr - cw : 0;
}
static void qn_alpha_slots(QnSlot s[4], const uint8_t *ar0, const uint8_t *ar1, uint32_t n0, uint32_t n1, uint32_t rows, uint32_t gx, int have_up, uint32_t w, unsigned pa0, unsigned pa1)
{
        s[0].cur = ar0, s[0].n = n0, s[0].prev = pa0, s[0].up = have_up ? ar0 - w : 0, s[1].cur = n1 ? ar0 + 16 : ar0;
        s[1].n = n1, s[1].prev = n1 ? (unsigned)ar0[15] : 0u, s[1].up = (have_up && n1) ? ar0 - w + 16 : 0;
        s[2].cur = rows == 2u ? ar1 : ar0, s[2].n = rows == 2u ? n0 : 0u, s[2].prev = (rows == 2u && gx) ? pa1 : 0u;
        s[2].up = (have_up && rows == 2u) ? ar0 : 0, s[3].cur = (rows == 2u && n1) ? ar1 + 16 : (rows == 2u ? ar1 : ar0);
        s[3].n = rows == 2u ? n1 : 0u, s[3].prev = (rows == 2u && n1) ? (unsigned)ar1[15] : 0u;
    s[3].up = (have_up && rows == 2u && n1) ? ar0 + 16 : 0;
}
static void qn_flush_run(uint8_t **pp, uint32_t *pend, int *pkind)
{
    uint32_t p = *pend;
    unsigned k = (unsigned)*pkind;
    while (p) {
        uint32_t c = p > 286u ? 286u : p;
        unsigned dir = (unsigned)(k == 2);
        if (c <= 30u) {
            *(*pp)++ = (uint8_t)(1u | (dir << 2) | (c << 3));
        } else {
                        *(*pp)++ = (uint8_t)(1u | (dir << 2) | (31u << 3)), *(*pp)++ = (uint8_t)(c - 31u);
        }
        p -= c;
    }
        *pend = 0, *pkind = 0;
}
static int qn_alleq(const uint8_t *p, uint32_t n, unsigned v)
{
    uint64_t vv = (uint64_t)v * QN_ONE;
    while (n >= 8u) {
        if (qn_ld64(p) != vv) return 0;
                p += 8, n -= 8u;
    }
    while (n--)
        if (*p++ != (uint8_t)v) return 0;
    return 1;
}
static int qn_eqn(const uint8_t *a, const uint8_t *b, uint32_t n)
{
    while (n >= 8u) {
        if (qn_ld64(a) != qn_ld64(b)) return 0;
                a += 8, b += 8, n -= 8u;
    }
    while (n--)
        if (*a++ != *b++) return 0;
    return 1;
}
static void qn_enc_alpha(uint8_t **pp, const uint8_t *ar0, const uint8_t *ar1, unsigned pa0, unsigned pa1, uint32_t n0, uint32_t n1, uint32_t pw, uint32_t rows, uint32_t gx, uint32_t w, int have_up)
{
    uint8_t *p = *pp;
    if (have_up && qn_eqn(ar0, ar0 - w, pw) && (rows == 1u || qn_eqn(ar1, ar0, pw))) {
        *p++ = 0;
    } else if (qn_alleq(ar0, pw, ar0[0]) &&
               (rows == 1u || qn_alleq(ar1, pw, ar0[0]))) {
                *p++ = 1, *p++ = ar0[0];
    } else {
        QnSlot s[4];
        unsigned mask = 0, k, j = 0, slot;
        if (!qn_alleq(ar0, n0, pa0)) mask |= 1u;
        if (n1 && !qn_alleq(ar0 + 16, n1, (unsigned)ar0[15])) mask |= 2u;
        if (rows == 2u && !qn_alleq(ar1, n0, pa1)) mask |= 4u;
        if (rows == 2u && n1 && !qn_alleq(ar1 + 16, n1, (unsigned)ar1[15])) mask |= 8u;
        qn_alpha_slots(s, ar0, ar1, n0, n1, rows, gx, have_up, w, pa0, pa1);
        k = (mask & 1u) + ((mask >> 1) & 1u) + ((mask >> 2) & 1u) + ((mask >> 3) & 1u);
        if (k >= 1u && k <= 2u) {
            uint8_t *sp = p;
            uint32_t ah = 3u | (mask << 2), af;
            p += 2;
            for (slot = 0; slot < 4u; slot++) {
                if (mask & (1u << slot)) {
                    qn_enc_block(&p, &af, s[slot].cur, s[slot].n, s[slot].prev, s[slot].up, 1);
                                        ah |= af << (6u + 5u * j), j++;
                }
            }
                        sp[0] = (uint8_t)ah, sp[1] = (uint8_t)(ah >> 8);
        } else {
            uint32_t af[4], ah;
            uint8_t *sp = p;
            p += 3;
            for (slot = 0; slot < 4u; slot++)
                qn_enc_block(&p, &af[slot], s[slot].cur, s[slot].n, s[slot].prev, s[slot].up, 1);
                        ah = 2u | (af[0] << 2) | (af[1] << 7) | (af[2] << 12) | (af[3] << 17), sp[0] = (uint8_t)ah;
                        sp[1] = (uint8_t)(ah >> 8), sp[2] = (uint8_t)(ah >> 16);
        }
    }
    *pp = p;
}
static int qn_yuv_encode(const uint8_t *raw, uint32_t W, uint32_t H, int yuva, uint8_t **out, size_t *out_n)
{
    uint32_t cw = (W + 1u) / 2u, ch = (H + 1u) / 2u;
    uint32_t ngx = (W + 31u) / 32u, ngy = (H + 1u) / 2u, gy, gx, run = 0;
    uint64_t ysz = (uint64_t)W * H, csz = (uint64_t)cw * ch;
    uint64_t raw_n = ysz + 2u * csz + (yuva ? ysz : 0u);
    uint64_t groups = (uint64_t)ngx * ngy, cap;
    const uint8_t *Y = raw, *U = raw + ysz, *V = U + csz, *A = yuva ? V + csz : 0;
    uint8_t *buf, *p;
    int rkind = 0;
    cap = 14ull + raw_n + groups * (yuva ? 12ull : 8ull) + 64ull;
    if (cap > (uint64_t)SIZE_MAX || raw_n > (uint64_t)SIZE_MAX - 64u) return QOI_NEXT_ERR_LIMIT;
    buf = (uint8_t *)malloc((size_t)cap);
    if (!buf) return QOI_NEXT_ERR_CAPACITY;
        qn_put_header(buf, qn_flags[yuva ? 3 : 2], W, H), p = buf + 14;
    for (gy = 0; gy < ngy; gy++) {
        uint32_t y0 = gy * 2u, rows = (y0 + 1u < H) ? 2u : 1u;
        int have_up = gy > 0;
        for (gx = 0; gx < ngx; gx++) {
            uint32_t x0 = gx * 32u, pw = (W - x0 < 32u) ? W - x0 : 32u;
            uint32_t n0 = pw < 16u ? pw : 16u, n1 = pw > 16u ? pw - 16u : 0u;
            uint32_t xc = gx * 16u, nc = (cw - xc < 16u) ? cw - xc : 16u;
            const uint8_t *yr0 = Y + (size_t)y0 * W + x0;
            const uint8_t *yr1 = rows == 2u ? yr0 + W : yr0;
            const uint8_t *ur = U + (size_t)gy * cw + xc;
            const uint8_t *vr = V + (size_t)gy * cw + xc;
            const uint8_t *ar0 = yuva ? A + (size_t)y0 * W + x0 : yr0;
            const uint8_t *ar1 = (yuva && rows == 2u) ? ar0 + W : ar0;
            unsigned py0 = (gx || y0) ? yr0[-1] : 0u;
            unsigned py1 = (gx && rows == 2u) ? yr1[-1] : 0u;
            unsigned pu = (gx || gy) ? ur[-1] : 0u;
            unsigned pv = (gx || gy) ? vr[-1] : 0u;
            unsigned pa0 = (yuva && (gx || y0)) ? ar0[-1] : 0u;
            unsigned pa1 = (yuva && gx && rows == 2u) ? ar1[-1] : 0u;
            int lz_yuv, a_left = 1, lz, uz_yuv, uz, yconst = 0, yup = 0;
            lz_yuv = qn_alleq(yr0, pw, py0) &&
                     (rows == 1u || qn_alleq(yr1, pw, py1)) &&
                     qn_alleq(ur, nc, pu) && qn_alleq(vr, nc, pv);
            lz = lz_yuv;
            if (lz_yuv && yuva) {
                a_left = qn_alleq(ar0, pw, pa0) &&
                         (rows == 1u || qn_alleq(ar1, pw, pa1));
                lz = a_left;
            }
            uz_yuv = 0;
            if (gy > 0 && (!lz || rkind == 2))
                uz_yuv = qn_eqn(yr0, yr0 - W, pw) &&
                         (rows == 1u || qn_eqn(yr1, yr0, pw)) &&
                         qn_eqn(ur, ur - cw, nc) && qn_eqn(vr, vr - cw, nc);
            uz = uz_yuv;
            if (uz && yuva)
                uz = qn_eqn(ar0, ar0 - W, pw) &&
                     (rows == 1u || qn_eqn(ar1, ar0, pw));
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
            if (gy > 0 && uz_yuv) yup = 1;
            if (!lz_yuv && !yup) {
                int ok = qn_alleq(yr0, n0, yr0[0]);
                if (ok && n1) ok = qn_alleq(yr0 + 16, n1, yr0[16]);
                if (ok && rows == 2u) {
                    ok = qn_alleq(yr1, n0, yr1[0]);
                    if (ok && n1) ok = qn_alleq(yr1 + 16, n1, yr1[16]);
                }
                if (ok) ok = qn_alleq(ur, nc, ur[0]) && qn_alleq(vr, nc, vr[0]);
                yconst = ok;
            }
            if (lz_yuv || yconst || yup) {
                uint8_t *p2 = p;
                unsigned achg;
                if (yuva && !lz_yuv)
                    a_left = qn_alleq(ar0, pw, pa0) &&
                             (rows == 1u || qn_alleq(ar1, pw, pa1));
                achg = (yuva && !a_left) ? 1u : 0u;
                *p2++ = (uint8_t)(2u | ((unsigned)yconst << 2) | (achg << 3) | ((unsigned)yup << 4));
                if (yconst) {
                                        *p2++ = yr0[0], *p2++ = n1 ? yr0[16] : 0u, *p2++ = rows == 2u ? yr1[0] : 0u;
                                        *p2++ = (rows == 2u && n1) ? yr1[16] : 0u, *p2++ = ur[0], *p2++ = vr[0];
                }
                if (achg) qn_enc_alpha(&p2, ar0, ar1, pa0, pa1, n0, n1, pw, rows, gx, W, have_up);
                p = p2;
                continue;
            }
            {
                QnSlot s[6];
                uint8_t *hp = p;
                uint32_t hdr = 0, f;
                unsigned i, kind = 0;
                                qn_yuv_slots(s, yr0, yr1, ur, vr, W, cw, n0, n1, nc, rows, py0, py1, pu, pv, have_up), p += 4;
                for (i = 0; i < 6u; i++) {
                                        qn_enc_block(&p, &f, s[i].cur, s[i].n, s[i].prev, s[i].up, 1), hdr |= f << (2u + 5u * i);
                }
                if (yuva && !(qn_alleq(ar0, pw, pa0) &&
                              (rows == 1u || qn_alleq(ar1, pw, pa1)))) {
                                        qn_enc_alpha(&p, ar0, ar1, pa0, pa1, n0, n1, pw, rows, gx, W, have_up), kind = 3;
                }
                                hdr |= kind, qn_wr32le(hp, hdr);
            }
        }
    }
    if (run) qn_flush_run(&p, &run, &rkind);
        *out = buf, *out_n = (size_t)(p - buf);
    return QOI_NEXT_OK;
}
static int qn_fill_run(uint8_t *Y, uint8_t *U, uint8_t *V, uint8_t *A, uint32_t w, uint32_t h, uint32_t cw, uint32_t gy, uint32_t gx, unsigned kind)
{
    uint32_t x0 = gx * 32u, y0 = gy * 2u, pw = (w - x0 < 32u) ? w - x0 : 32u;
    uint32_t xc = gx * 16u, rows = (y0 + 1u < h) ? 2u : 1u;
    uint32_t nc = (cw - xc < 16u) ? cw - xc : 16u;
    uint8_t *yr0 = Y + (size_t)y0 * w + x0, *yr1 = yr0 + w;
    uint8_t *ur = U + (size_t)gy * cw + xc, *vr = V + (size_t)gy * cw + xc;
    uint8_t *ar0 = A ? A + (size_t)y0 * w + x0 : 0, *ar1 = ar0 ? ar0 + w : 0;
    if (kind == 1u) {
        memset(yr0, (gx || y0) ? yr0[-1] : 0, pw);
        if (rows == 2u) memset(yr1, gx ? yr1[-1] : 0, pw);
                memset(ur, (gx || gy) ? ur[-1] : 0, nc), memset(vr, (gx || gy) ? vr[-1] : 0, nc);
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
                memcpy(ur, ur - cw, nc), memcpy(vr, vr - cw, nc);
        if (ar0) {
            memcpy(ar0, ar0 - w, pw);
            if (rows == 2u) memcpy(ar1, ar0, pw);
        }
        return 1;
    }
    return 0;
}
static int qn_dec_yuv_block(const uint8_t **pp, const uint8_t *end, uint32_t field, uint8_t *dst, unsigned n, unsigned prev, const uint8_t *up)
{
    unsigned pred = field & 1u, tag = field >> 1;
    uint64_t s0, s1, up0 = 0, up1 = 0;
    if (n == 0u) return 1;
    if (tag == 0u) {
        if (pred) {
            if (!up) return 0;
            memcpy(dst, up, n);
        } else {
            memset(dst, (int)prev, n);
        }
        return 1;
    }
    if (pred) {
        if (!up) return 0;
        qn_load_n(up, n, &up0, &up1);
    }
    if (!qn_decode_chan(pp, end, tag, n, pred, up0, up1, prev, &s0, &s1, 0)) return 0;
    qn_store_n(dst, n, s0, s1);
    return 1;
}
static int qn_dec_alpha(const uint8_t **pp, const uint8_t *end, uint8_t *ar0, uint8_t *ar1, uint32_t n0, uint32_t n1, uint32_t pw, uint32_t rows, uint32_t gx, int have_up, uint32_t w, unsigned pa0, unsigned pa1)
{
    const uint8_t *p = *pp;
    QnSlot s[4];
    unsigned a0, am;
    if (p >= end) return 0;
        a0 = *p++, am = a0 & 3u;
    if (am == 0u) {
        if (a0 != 0u || !have_up) return 0;
        memcpy(ar0, ar0 - w, pw);
        if (rows == 2u) memcpy(ar1, ar0, pw);
    } else if (am == 1u) {
        unsigned av;
        if (a0 != 1u || p >= end) return 0;
                av = *p++, memset(ar0, (int)av, pw);
        if (rows == 2u) memset(ar1, (int)av, pw);
    } else if (am == 2u) {
        uint32_t ah;
        unsigned i;
        if ((size_t)(end - p) < 2u) return 0;
                ah = a0 | ((uint32_t)p[0] << 8) | ((uint32_t)p[1] << 16), p += 2;
        qn_alpha_slots(s, ar0, ar1, n0, n1, rows, gx, have_up, w, pa0, pa1);
        for (i = 0; i < 4u; i++) {
            unsigned pv = (i == 1u || i == 3u) ? (s[i].n ? (unsigned)s[i].cur[-1] : 0u) : s[i].prev;
            if (!qn_dec_yuv_block(&p, end, (ah >> (2u + 5u * i)) & 31u,
                                  (uint8_t *)s[i].cur, s[i].n, pv, s[i].up))
                return 0;
        }
    } else {
        unsigned mask = a0 >> 2, k, j = 0, slot;
        uint32_t ah;
        k = (mask & 1u) + ((mask >> 1) & 1u) + ((mask >> 2) & 1u) + ((mask >> 3) & 1u);
        if (mask == 0u || k > 2u || p >= end) return 0;
                ah = a0 | ((uint32_t)*p++ << 8), qn_alpha_slots(s, ar0, ar1, n0, n1, rows, gx, have_up, w, pa0, pa1);
        for (slot = 0; slot < 4u; slot++) {
            uint32_t fld = 0;
            if (mask & (1u << slot)) {
                                fld = (ah >> (6u + 5u * j)) & 31u, j++;
            }
            unsigned pv = (slot == 1u || slot == 3u) ? (s[slot].n ? (unsigned)s[slot].cur[-1] : 0u) : s[slot].prev;
            if (!qn_dec_yuv_block(&p, end, fld, (uint8_t *)s[slot].cur, s[slot].n, pv, s[slot].up)) return 0;
        }
    }
    *pp = p;
    return 1;
}
static int qn_yuv_decode(const uint8_t *in, size_t in_n, uint32_t W, uint32_t H, int yuva, uint8_t *pix)
{
    uint32_t cw = (W + 1u) / 2u, ch = (H + 1u) / 2u;
    uint32_t ngx = (W + 31u) / 32u, ngy = (H + 1u) / 2u, gy, gx, run = 0;
    uint64_t ysz = (uint64_t)W * H, csz = (uint64_t)cw * ch;
    uint8_t *Y = pix, *U = Y + ysz, *V = U + csz, *A = yuva ? V + csz : 0;
    const uint8_t *p = in, *end = in + in_n;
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
            unsigned py0 = (gx || y0) ? yr0[-1] : 0u;
            unsigned py1 = (gx && rows == 2u) ? yr1[-1] : 0u;
            unsigned pu = (gx || gy) ? ur[-1] : 0u;
            unsigned pv = (gx || gy) ? vr[-1] : 0u;
            unsigned tok, kind;
            uint32_t hdr;
            if (run) {
                if (!qn_fill_run(Y, U, V, A, W, H, cw, gy, gx, run_kind)) return QOI_NEXT_ERR_GRAMMAR;
                run--;
                continue;
            }
            if (p >= end) return QOI_NEXT_ERR_GRAMMAR;
                        tok = *p++, kind = tok & 3u;
            if (kind == 1u) {
                unsigned dir = (tok >> 2) & 1u, cnt = tok >> 3;
                if (cnt == 0u) return QOI_NEXT_ERR_GRAMMAR;
                if (cnt == 31u) {
                    if (p >= end) return QOI_NEXT_ERR_GRAMMAR;
                    cnt = 31u + *p++;
                }
                                run = cnt - 1u, run_kind = dir ? 2u : 1u;
                if (!qn_fill_run(Y, U, V, A, W, H, cw, gy, gx, run_kind)) return QOI_NEXT_ERR_GRAMMAR;
                continue;
            }
            if (kind == 2u) {
                unsigned yconst = (tok >> 2) & 1u, achg = (tok >> 3) & 1u, yup = (tok >> 4) & 1u;
                if ((tok & 0xE0u) || (achg && !yuva) || (yup && (yconst || gy == 0u))) return QOI_NEXT_ERR_GRAMMAR;
                if (yconst) {
                    const uint8_t *q;
                    if ((size_t)(end - p) < 6u) return QOI_NEXT_ERR_GRAMMAR;
                                        q = p, memset(yr0, q[0], n0);
                    if (n1) memset(yr0 + 16, q[1], n1);
                    if (rows == 2u) {
                        memset(yr1, q[2], n0);
                        if (n1) memset(yr1 + 16, q[3], n1);
                    }
                                        memset(ur, q[4], nc), memset(vr, q[5], nc), p += 6;
                } else if (yup) {
                    if (!qn_fill_run(Y, U, V, 0, W, H, cw, gy, gx, 2u)) return QOI_NEXT_ERR_GRAMMAR;
                } else {
                    if (!qn_fill_run(Y, U, V, 0, W, H, cw, gy, gx, 1u)) return QOI_NEXT_ERR_GRAMMAR;
                }
                if (yuva) {
                    unsigned pa0 = (gx || y0) ? ar0[-1] : 0u, pa1 = (gx && rows == 2u) ? ar1[-1] : 0u;
                    if (achg) {
                        if (!qn_dec_alpha(&p, end, ar0, ar1, n0, n1, pw, rows, gx, have_up, W, pa0, pa1))
                            return QOI_NEXT_ERR_GRAMMAR;
                    } else {
                        memset(ar0, pa0, pw);
                        if (rows == 2u) memset(ar1, pa1, pw);
                    }
                }
                continue;
            }
            if (kind == 3u && !yuva) return QOI_NEXT_ERR_GRAMMAR;
            if ((size_t)(end - p) < 3u) return QOI_NEXT_ERR_GRAMMAR;
                        hdr = (uint32_t)tok | ((uint32_t)p[0] << 8) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 24), p += 3;
            {
                QnSlot s[6];
                unsigned i;
                qn_yuv_slots(s, yr0, yr1, ur, vr, W, cw, n0, n1, nc, rows, py0, py1, pu, pv, have_up);
                for (i = 0; i < 6u; i++) {
                    unsigned pv = (i == 1u || i == 3u) ? (s[i].n ? (unsigned)s[i].cur[-1] : 0u) : s[i].prev;
                    if (!qn_dec_yuv_block(&p, end, (hdr >> (2u + 5u * i)) & 31u,
                                          (uint8_t *)s[i].cur, s[i].n, pv, s[i].up))
                        return QOI_NEXT_ERR_GRAMMAR;
                }
            }
            if (yuva) {
                unsigned pa0 = (gx || y0) ? ar0[-1] : 0u, pa1 = (gx && rows == 2u) ? ar1[-1] : 0u;
                if (kind == 0u) {
                    memset(ar0, pa0, pw);
                    if (rows == 2u) memset(ar1, pa1, pw);
                } else if (!qn_dec_alpha(&p, end, ar0, ar1, n0, n1, pw, rows, gx, have_up, W, pa0, pa1)) {
                    return QOI_NEXT_ERR_GRAMMAR;
                }
            }
        }
    }
    if (run != 0u) return QOI_NEXT_ERR_GRAMMAR;
    if (p != end) return QOI_NEXT_ERR_TRAILING;
    return QOI_NEXT_OK;
}

/* ---- QNC3 container and public API ---- */
static int qn_raw_size(uint32_t fmt, uint32_t w, uint32_t h, uint64_t *out)
{
    uint64_t cw = ((uint64_t)w + 1u) / 2u, ch = ((uint64_t)h + 1u) / 2u, n;
    if (fmt >= 4u) return 0;
    if (fmt < 2u) n = (uint64_t)w * h * (fmt == 0u ? 3u : 4u);
    else
        n = (uint64_t)w * h + 2u * cw * ch + (fmt == 3u ? (uint64_t)w * h : 0u);
    if (n > (uint64_t)SIZE_MAX) return 0;
    *out = n;
    return 1;
}
int qoi_next_parse_header(const uint8_t *stream, size_t size, qoi_next_header *h)
{
    uint32_t fmt, w, hh;
    if (!stream || !h) return QOI_NEXT_ERR_ARG;
    if (size < 4u) return QOI_NEXT_ERR_TRUNCATED;
    if (memcmp(stream, "QNC3", 4) != 0) return QOI_NEXT_ERR_MAGIC;
    if (size < 14u) return QOI_NEXT_ERR_TRUNCATED;
    if (stream[5] != 0) return QOI_NEXT_ERR_FLAGS;
    for (fmt = 0; fmt < 4u; fmt++)
        if (qn_flags[fmt] == stream[4]) break;
    if (fmt == 4u) return QOI_NEXT_ERR_FLAGS;
        w = qn_rd32le(stream + 6), hh = qn_rd32le(stream + 10);
    if (!w || !hh) return QOI_NEXT_ERR_DIMENSIONS;
    if (w > QN_MAX_DIM || hh > QN_MAX_DIM) return QOI_NEXT_ERR_LIMIT;
        h->width = w, h->height = hh, h->format = fmt, h->flags = 0, h->header_size = 14;
    return QOI_NEXT_OK;
}
int qoi_next_encode(const void *pixels, const qoi_next_desc *d, uint8_t **out_stream, size_t *out_size)
{
    uint64_t raw;
    if (!pixels || !d || !out_stream || !out_size) return QOI_NEXT_ERR_ARG;
        *out_stream = 0, *out_size = 0;
    if (d->width == 0u || d->height == 0u) return QOI_NEXT_ERR_DIMENSIONS;
    if (d->width > QN_MAX_DIM || d->height > QN_MAX_DIM) return QOI_NEXT_ERR_LIMIT;
    if (d->format >= 4u) return QOI_NEXT_ERR_FLAGS;
    if (!(d->flags == 0u || (d->format == QOI_NEXT_YUVA420P && d->flags == QOI_NEXT_ROW_RUN)))
        return QOI_NEXT_ERR_FLAGS;
    if (!qn_raw_size(d->format, d->width, d->height, &raw)) return QOI_NEXT_ERR_LIMIT;
    if (d->format == QOI_NEXT_RGB || d->format == QOI_NEXT_RGBA) {
        int nch = d->format == QOI_NEXT_RGB ? 3 : 4;
        return qn_rgb_encode((const uint8_t *)pixels, d->width, d->height, nch, out_stream, out_size);
    }
    return qn_yuv_encode((const uint8_t *)pixels, d->width, d->height, d->format == QOI_NEXT_YUVA420P,
                         out_stream, out_size);
}
int qoi_next_decode(const uint8_t *stream, size_t size, qoi_next_desc *d, uint32_t out_format, void **out_pixels)
{
    qoi_next_header h;
    uint64_t raw;
    uint8_t *pix;
    int r;
    if (!stream || !d || !out_pixels) return QOI_NEXT_ERR_ARG;
        memset(d, 0, sizeof *d), *out_pixels = 0, r = qoi_next_parse_header(stream, size, &h);
    if (r != QOI_NEXT_OK) return r;
    if (out_format != QOI_NEXT_KEEP && out_format != h.format) return QOI_NEXT_ERR_ARG;
    if (!qn_raw_size(h.format, h.width, h.height, &raw)) return QOI_NEXT_ERR_LIMIT;
    pix = (uint8_t *)malloc((size_t)raw);
    if (!pix) return QOI_NEXT_ERR_CAPACITY;
    if (h.format == QOI_NEXT_RGB || h.format == QOI_NEXT_RGBA) {
        int nch = h.format == QOI_NEXT_RGB ? 3 : 4;
        r = qn_rgb_decode(stream + h.header_size, size - h.header_size, pix, h.width, h.height, nch);
    } else {
        r = qn_yuv_decode(stream + h.header_size, size - h.header_size, h.width, h.height,
                          h.format == QOI_NEXT_YUVA420P, pix);
    }
    if (r != QOI_NEXT_OK) {
        free(pix);
        return r;
    }
        d->width = h.width, d->height = h.height, d->format = h.format, d->colorspace = 0, d->flags = 0, *out_pixels = pix;
    return QOI_NEXT_OK;
}
#endif /* QOI_NEXT_IMPLEMENTATION */
