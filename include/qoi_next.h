/* QOI Next. Define QOI_NEXT_IMPLEMENTATION once in a C99 translation unit.
 * Based on QOI (Dominic Szablewski) and QOY (Jorrit Jongma), see third_party.
 * The wire format is independent of both. See docs/qoi-next-spec.pdf.
 *
 * Sizes are in bytes. Images are tightly packed. Input and output must not
 * overlap. Zero / NULL means failure and the destination may be incomplete.
 * Use format 0 on decode to request RGB(A) or planar Y/U/V[/A]. No resampling
 * or implicit alpha conversion. Free successful allocating results with free().
 */
#ifndef QOI_NEXT_H
#define QOI_NEXT_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

enum {
    QOI_NEXT_SRGB = 0, QOI_NEXT_LINEAR = 1,
    QOI_NEXT_BGR = 1, QOI_NEXT_BGRA, QOI_NEXT_RGB, QOI_NEXT_RGBA,
    QOI_NEXT_ARGB, QOI_NEXT_ABGR, QOI_NEXT_RGBP = 0x43, QOI_NEXT_RGBAP,
    QOI_NEXT_YUV = 0x80, QOI_NEXT_AYUV = 0x84,
    QOI_NEXT_YUYV = 0x88, QOI_NEXT_UYVY, QOI_NEXT_YVYU, QOI_NEXT_VYUY,
    QOI_NEXT_NV24 = 0xa0, QOI_NEXT_NV42, QOI_NEXT_NV16 = 0xa8, QOI_NEXT_NV61,
    QOI_NEXT_NV12 = 0xb0, QOI_NEXT_NV21, QOI_NEXT_NV12A = 0xb4,
    QOI_NEXT_I444 = 0xc0, QOI_NEXT_I444A = 0xc4,
    QOI_NEXT_I422 = 0xc8, QOI_NEXT_I422A = 0xcc,
    QOI_NEXT_I420 = 0xd0, QOI_NEXT_YV12, QOI_NEXT_I420A = 0xd4
};
typedef struct {
    uint32_t width, height;
    uint8_t format, colorspace;
} qoi_next_desc;

size_t qoi_next_size(const qoi_next_desc *desc);
size_t qoi_next_bound(const qoi_next_desc *desc);
int qoi_next_info(const void *data, size_t len, qoi_next_desc *desc);
size_t qoi_next_encode_into(void *dst, size_t cap, const void *src, size_t len,
                            const qoi_next_desc *desc);
int qoi_next_decode_into(void *dst, size_t cap, const void *src, size_t len,
                         qoi_next_desc *desc, int format);
void *qoi_next_encode(const void *pixels, const qoi_next_desc *desc, size_t *len);
void *qoi_next_decode(const void *data, size_t len, qoi_next_desc *desc, int format);
#ifndef QOI_NEXT_NO_STDIO
int qoi_next_write(const char *path, const void *pixels, const qoi_next_desc *desc);
void *qoi_next_read(const char *path, qoi_next_desc *desc, int format);
#endif
#ifdef __cplusplus
}
#endif
#endif

#if defined(QOI_NEXT_IMPLEMENTATION) && !defined(QOI_NEXT_IMPLEMENTED)
#define QOI_NEXT_IMPLEMENTED
#include <stdlib.h>
#include <string.h>

typedef uint8_t qn_byte;
typedef uint64_t qn_word;
enum { QN_W = 256, QN_H = 64, QN_HEADER = 16 };

#ifdef QOI_NEXT_SIMD
#include "qoi_next_simd.h"
#endif

typedef struct {
    unsigned w, h, start, step; /* step 0 denotes the packed 2x2 luma grid */
} qn_plane;

typedef struct {
    qn_plane plane[4]; /* G, R, B, A or Y, U, V, A */
    unsigned model, bytes, rows, tiles;
} qn_image;

static int qn_layout(qn_image *im, const qoi_next_desc *d) {
    static const char order[][5] = {
        "", "BGR", "BGRA", "RGB", "RGBA", "ARGB", "ABGR", "RBG", "GRB",
        "GBR", "BRG", "ARBG", "AGRB", "AGBR", "ABRG", "RAGB", "RABG",
        "GARB", "GABR", "BARG", "BAGR", "RGAB", "RBAG", "GRAB", "GBAR",
        "BRAG", "BGAR", "RBGA", "GRBA", "GBRA", "BRGA"
    };
    unsigned w, h, f, layout, a, cw, ch, c;
    /* For S samples, rows <= S and tiles <= S/32 + 4 (expand the two
     * rounded-up dimensions). S <= 800M keeps the bound below 2 GiB. */
    if (!d || d->colorspace > 1 || !d->width || !d->height ||
        (uint64_t)d->width * d->height > 200000000) return 0;
    w = cw = d->width;
    h = ch = d->height;
    f = d->format;
    layout = (f >> 5) & 3;
    if (f < 128) {
        const char *s;
        if ((f & 31) == 31) return 0;
        s = order[f & 31];
        if (!s[0] || (layout != 0 && layout != 2)) return 0;
        a = s[3] != 0;
        im->model = a;
        for (c = 0; c < 3+a; c++) {
            unsigned i = (unsigned)(strchr(s, "GRBA"[c]) - s);
            im->plane[c].start = layout ? i*w*h : i;
            im->plane[c].step = layout ? 1 : 3+a;
        }
    } else {
        unsigned sampling = (f >> 3) & 3, k = f & 3;
        a = (f >> 2) & 1;
        if (sampling == 3 || layout == 3 || (k > 1 && (layout || sampling != 1)))
            return 0;
        if (sampling) cw = (w+1)/2;
        if (sampling == 2) ch = (h+1)/2;
        im->model = 2 + 2*sampling + a;
        im->plane[0].start = 0;
        im->plane[0].step = im->plane[3].step = 1;
        im->plane[3].start = w*h + 2*cw*ch;
        if (layout) {
            unsigned stride = layout == 2 ? cw*ch : 1;
            im->plane[1].start = w*h + k*stride;
            im->plane[2].start = w*h + (1-k)*stride;
            im->plane[1].step = im->plane[2].step = 3-layout;
        } else if (!sampling) {
            im->plane[0].start = a;
            im->plane[1].start = a+1+k;
            im->plane[2].start = a+2-k;
            im->plane[3].start = 0;
            for (c = 0; c < 3+a; c++) im->plane[c].step = 3+a;
        } else if (a || (w & 1) || (sampling == 2 && (h & 1))) {
            return 0;
        } else if (sampling == 1) {
            im->plane[0].start = k & 1;
            im->plane[0].step = 2;
            im->plane[1].start = 1-(k&1) + (k&2);
            im->plane[2].start = 3-(k&1) - (k&2);
            im->plane[1].step = im->plane[2].step = 4;
        } else {
            im->plane[0].step = 0;
            im->plane[1].start = 4+k;
            im->plane[2].start = 5-k;
            im->plane[1].step = im->plane[2].step = 6;
        }
    }
    im->bytes = w*h*(1+a) + 2*cw*ch;
    im->tiles = im->rows = 0;
    for (c = 0; c < 3+a; c++) {
        qn_plane *p = &im->plane[c];
        p->w = c == 1 || c == 2 ? cw : w;
        p->h = c == 1 || c == 2 ? ch : h;
        im->rows += ((p->w+QN_W-1)/QN_W)*p->h;
        if (c == 0 || im->model >= 2)
            im->tiles += ((p->w+QN_W-1)/QN_W)*((p->h+QN_H-1)/QN_H);
    }
    return 1;
}

static uint32_t qn_read32(const qn_byte *p) {
    return p[0] | p[1]<<8 | p[2]<<16 | (uint32_t)p[3]<<24;
}

static void qn_write32(qn_byte *p, uint32_t x) {
    p[0] = (qn_byte)x;
    p[1] = (qn_byte)(x >> 8);
    p[2] = (qn_byte)(x >> 16);
    p[3] = (qn_byte)(x >> 24);
}

static const qn_byte *qn_gather(const qn_byte *src, qn_byte *row, const qn_plane *p,
                                const qn_plane *green, unsigned x, unsigned y, unsigned n) {
    unsigned i, pos = y*p->w+x;
    src += p->start + pos*p->step;
    if (green) {
        const qn_byte *g = src - p->start + green->start;
        for (i = 0; i < n; i++) row[i] = (qn_byte)(src[i*p->step] - g[i*p->step]);
    } else if (p->step == 1) {
        return src;
#ifdef QN_VECTOR
    } else if (p->step == 2) {
        qn_vtake2(row, src, n);
#endif
    } else if (p->step) {
        for (i = 0; i < n; i++) row[i] = src[i*p->step];
    } else {
        src += ((y/2)*p->w+x)*3 + (y&1)*2;
        for (i = 0; i < n; i++) row[i] = src[(i/2)*6 + (i&1)];
    }
    return row;
}

static void qn_scatter(qn_byte *dst, const qn_byte *row, const qn_plane *p,
                       const qn_plane *green, unsigned x, unsigned y, unsigned n) {
    unsigned i, pos = y*p->w+x;
    dst += p->start + pos*p->step;
    if (green) {
        const qn_byte *g = dst - p->start + green->start;
        for (i = 0; i < n; i++) dst[i*p->step] = (qn_byte)(row[i] + g[i*p->step]);
    } else if (p->step == 1) {
        memcpy(dst, row, n);
    } else if (p->step) {
        for (i = 0; i < n; i++) dst[i*p->step] = row[i];
    } else {
        dst += ((y/2)*p->w+x)*3 + (y&1)*2;
        for (i = 0; i < n; i++) dst[(i/2)*6 + (i&1)] = row[i];
    }
}

/* Eight independent byte lanes in a little-endian word. Keep the high bit
 * out of each add/subtract so carries never escape to the neighbouring lane. */
#define QN_ONES UINT64_C(0x0101010101010101)
#define QN_HIGH (QN_ONES * 128)

static qn_word qn_load(const qn_byte *p) {
    const uint16_t one = 1;
    qn_word x;
    if (*(const qn_byte *)&one) memcpy(&x, p, 8);
    else x = qn_read32(p) | ((qn_word)qn_read32(p+4) << 32);
    return x;
}

static void qn_store(qn_byte *p, qn_word x) {
    const uint16_t one = 1;
    if (*(const qn_byte *)&one) memcpy(p, &x, 8);
    else {
        qn_write32(p, (uint32_t)x);
        qn_write32(p+4, (uint32_t)(x>>32));
    }
}

static qn_word qn_delta(qn_word x, qn_word y) {
    qn_word d = ((x | QN_HIGH) - (y & ~QN_HIGH)) ^ ((x ^ ~y) & QN_HIGH);
    return ((d & ~QN_HIGH) << 1) ^ (((d & QN_HIGH) >> 7)*255);
}

static qn_word qn_restore(qn_word z, qn_word y) {
    qn_word d = ((z >> 1) & ~QN_HIGH) ^ ((z & QN_ONES)*255);
    return ((d & ~QN_HIGH) + (y & ~QN_HIGH)) ^ ((d ^ y) & QN_HIGH);
}

static unsigned qn_bits(qn_word z) {
    static const qn_byte bits[256] = {
        0,1,2,2,3,3,3,3,4,4,4,4,4,4,4,4,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,
        6,6,6,6,6,6,6,6,6,6,6,6,6,6,6,6,6,6,6,6,6,6,6,6,6,6,6,6,6,6,6,6,
        7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,
        7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,
        8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,
        8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,
        8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,
        8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8
    };
    unsigned x = (unsigned)z | (unsigned)(z >> 32);
    x |= x >> 16;
    x = (x | (x >> 8)) & 255;
    return bits[x];
}

/* Close the gaps in pairs, then quads, then octets. Each octet of k-bit
 * samples takes exactly k bytes. The speculative store is into scratch. */
#define QN_PAIRS UINT64_C(0x00ff00ff00ff00ff)
#define QN_QUADS UINT64_C(0x0000ffff0000ffff)
static void qn_pack(qn_byte *dst, qn_word x, unsigned k) {
#ifdef QN_BMI2
    qn_store(dst, _pext_u64(x, QN_ONES*((1u<<k)-1)));
#else
    unsigned s = 8-k;
    x = (x & QN_PAIRS) | ((x & ~QN_PAIRS) >> s);
    x = (x & QN_QUADS) | ((x & ~QN_QUADS) >> (2*s));
    x = (uint32_t)x | ((x & UINT64_C(0xffffffff00000000)) >> (4*s));
    qn_store(dst, x);
#endif
}

static qn_word qn_unpack(const qn_byte *src, unsigned k) {
#ifdef QN_BMI2
    return _pdep_u64(qn_load(src), QN_ONES*((1u<<k)-1));
#else
    unsigned s = 8-k;
    qn_word x = qn_load(src);
    x = (uint32_t)x | ((x << (4*s)) & UINT64_C(0xffffffff00000000));
    x = (x & QN_QUADS) | ((x << (2*s)) & ~QN_QUADS);
    x = (x & QN_PAIRS) | ((x << s) & ~QN_PAIRS);
    return x & (QN_ONES * ((1u << k)-1));
#endif
}

/* Flag each nonzero byte, then collect eight flags into one byte. */
static qn_word qn_flags(qn_word z) {
    return ((((z & ~QN_HIGH) + ~QN_HIGH) | z) & QN_HIGH) >> 7;
}

static unsigned qn_mask(qn_word f) {
    return (unsigned)((f*UINT64_C(0x0102040810204080)) >> 56);
}

/* Tag 9 repeats one byte. Tags 10..15 carry a mask and 1..6 values. */
static unsigned qn_sparse(qn_byte *p, qn_word z, qn_word f, unsigned count) {
    p[0] = (qn_byte)qn_mask(f);
#ifdef QN_BMI2
    qn_store(p+1, _pext_u64(z, f*255));
#else
    unsigned n = 1;
    for (unsigned i = 0; i < 8; i++, z >>= 8) {
        p[n] = (qn_byte)z;
        n += p[n] != 0;
    }
#endif
    return count+9;
}

static inline unsigned qn_put(qn_byte *p, qn_word z, unsigned k) {
    qn_word f = qn_flags(z);
    unsigned count = (unsigned)((f*QN_ONES) >> 56);
    if (count+1 < k) return qn_sparse(p, z, f, count);
    if (z == (qn_byte)z*QN_ONES && k > 1) {
        p[0] = (qn_byte)z;
        return 9;
    }
    qn_pack(p, z, k);
    return k;
}

static unsigned qn_len(unsigned tag) {
    return tag > 8 ? tag-8 : tag;
}

static qn_word qn_get(const qn_byte *p, unsigned tag, unsigned *bad) {
    if (tag <= 8) return qn_unpack(p, tag);
    if (tag == 9) return p[0]*QN_ONES;
#ifdef QN_BMI2
    *bad |= (unsigned)_mm_popcnt_u32(p[0])+9 != tag;
    return _pdep_u64(qn_load(p+1), _pdep_u64(p[0], QN_ONES)*255);
#else
    unsigned mask = *p++, n = 0;
    qn_word x = 0;
    for (unsigned i = 0; i < 8; i++, mask >>= 1) {
        x |= (qn_word)((mask&1) ? p[n] : 0) << (i*8);
        n += mask&1;
    }
    *bad |= n+9 != tag;
    return x;
#endif
}

enum { QN_RAW = 65, QN_FILL, QN_PACKED, QN_MASK };
static unsigned qn_encode_row(qn_byte *out, const qn_byte *row,
                              const qn_byte *up, unsigned n) {
    unsigned i, blocks = (n+15)/16, mask = 0, count = 0;
    qn_byte *data = out + 1 + blocks, *p = data;
    unsigned zeros = 0;
    qn_byte residual[QN_W];
#ifdef QN_VECTOR
    qn_vdelta(residual, row, up, blocks*16);
#else
    for (i = 0; i < blocks*16; i++) {
        qn_byte v = (qn_byte)(row[i] - up[i]);
        residual[i] = (qn_byte)((v+v) ^ (0u - (v >> 7)));
    }
#endif
    for (i = 0; i < blocks; i++) {
        unsigned j = i*16;
        qn_word x = qn_load(residual+j);
        qn_word y = qn_load(residual+j+8);
        if (!(x|y)) {
            out[1+i] = 0;
            zeros++;
            continue;
        }
#ifdef QN_PACK32
        if (i+1 < blocks && qn_vpack32(residual+j, out+1+i, &p)) {
            i++;
            continue;
        }
#endif
        unsigned a = qn_put(p, x, qn_bits(x));
        p += qn_len(a);
        unsigned b = qn_put(p, y, qn_bits(y));
        p += qn_len(b);
        out[1+i] = (qn_byte)(a | b<<4);
    }
    /* Omit repeated tag pairs only when the two-byte bitmap pays off. */
    unsigned base = zeros >= 3 || (out[1]&15) > 8 ? 0 : out[1]&15;
    if (blocks == 16) {
        qn_word repeated = base*17*QN_ONES;
        qn_word lo = qn_flags(qn_load(out+1) ^ repeated);
        qn_word hi = qn_flags(qn_load(out+9) ^ repeated);
        mask = qn_mask(lo) | qn_mask(hi)<<8;
        count = (unsigned)(((lo+hi)*QN_ONES) >> 56);
    } else for (i = 0; i < blocks; i++) {
        mask |= (unsigned)(out[1+i] != base*17) << i;
        count += out[1+i] != base*17;
    }
    out[0] = QN_PACKED;
    if (count+2 < blocks) {
        qn_byte *tag = out+1;
        for (i = 0; i < blocks; i++) {
            *tag = out[1+i];
            tag += *tag != base*17;
        }
        memmove(out+3, out+1, count);
        out[0] = (qn_byte)(QN_MASK + base);
        out[1] = (qn_byte)mask;
        out[2] = (qn_byte)(mask>>8);
        memmove(out+3+count, data, (size_t)(p-data));
        p -= blocks-count-2;
    }
    if ((unsigned)(p-out) > n) {
        out[0] = QN_RAW;
        memcpy(out+1, row, n);
        return n+1;
    }
    return (unsigned)(p-out);
}

static unsigned qn_decode_row(qn_byte *row, const qn_byte *up, unsigned n,
                              const qn_byte *src, size_t len) {
    qn_byte tmp[QN_W+32], tags[QN_W/16];
    unsigned i, blocks = (n+15)/16, bad = 0;
    const qn_byte *t, *p;
    /* At most 19 tag bytes, 256 payload bytes and eight lookahead bytes.
     * Keep all speculative reads inside the tile even for malformed tags.
     * The caller checks consumed bytes before committing this row. */
    if (len < sizeof tmp) {
        memset(tmp, 0, sizeof tmp);
        memcpy(tmp, src, len);
        src = tmp;
    }
    if (src[0] == QN_RAW) {
        memcpy(row, src+1, n);
        return n+1;
    }
    if (src[0] == QN_FILL) {
        memset(row, src[1], n);
        return 2;
    }
    t = src+1;
    p = t+blocks;
    if (src[0] >= QN_MASK && src[0] <= QN_MASK+8) {
        unsigned mask = src[1] | src[2]<<8;
        if (mask >> blocks) return 0;
        p = src+3;
        for (i = 0; i < blocks; i++) {
            unsigned take = (mask >> i) & 1;
            tags[i] = take ? *p : (qn_byte)((src[0]-QN_MASK)*17);
            p += take;
        }
        t = tags;
    } else if (src[0] != QN_PACKED) return 0;
    for (i = 0; i < blocks; i++) {
        unsigned j = i*16, a = t[i]&15, b = t[i]>>4;
#ifdef QN_VECTOR
        if (i+1 < blocks && a <= 8 && b <= 8 && (t[i+1]&15) <= 8 && t[i+1] <= 0x88) {
            unsigned c = t[i+1]&15, d = t[i+1]>>4;
            qn_vrestore32(row+j, up+j, p, a, b, c, d);
            p += a+b+c+d;
            i++;
            continue;
        }
#endif
        if (!t[i]) {
            memcpy(row+j, up+j, 16);
        } else if (a <= 8 && b <= 8) {
            qn_store(row+j, qn_restore(qn_unpack(p, a), qn_load(up+j)));
            qn_store(row+j+8, qn_restore(qn_unpack(p+a, b), qn_load(up+j+8)));
            p += a+b;
        } else {
            unsigned na = qn_len(a), nb = qn_len(b);
            qn_store(row+j, qn_restore(qn_get(p, a, &bad), qn_load(up+j)));
            qn_store(row+j+8, qn_restore(qn_get(p+na, b, &bad), qn_load(up+j+8)));
            p += na+nb;
        }
    }
    return bad ? 0 : (unsigned)(p-src);
}

static int qn_noisy(const qn_byte *s, const qn_byte *up) {
    /* After a literal row, probe four octets before attempting bit packing. */
    for (unsigned i = 0; i < QN_W; i += 64) {
        qn_word z = qn_delta(qn_load(s+i), qn_load(up+i));
        if (!(z & QN_HIGH) || !(z & (QN_HIGH >> 1))) return 0;
    }
    return 1;
}

typedef qn_byte qn_row[QN_W];

/* Packed RGB can be split and recombined in one pass over a row. */
static void qn_rgb_in(qn_row *row, const qn_byte *s, unsigned n, unsigned ch) {
    unsigned i;
    for (i = 0; i < n; i++, s += ch) {
        row[0][i] = s[1];
        row[1][i] = (qn_byte)(s[0] - s[1]);
        row[2][i] = (qn_byte)(s[2] - s[1]);
        if (ch == 4) row[3][i] = s[3];
    }
}

static void qn_rgb_out(qn_byte *s, qn_row *row, unsigned n, unsigned ch) {
    unsigned i;
    for (i = 0; i < n; i++, s += ch) {
        s[1] = row[0][i];
        s[0] = (qn_byte)(row[1][i] + s[1]);
        s[2] = (qn_byte)(row[2][i] + s[1]);
        if (ch == 4) s[3] = row[3][i];
    }
}

static int qn_rgb_direct(const qn_plane *p, unsigned ch) {
    return ch > 1 && p[0].step == ch && p[0].start == 1 && !p[1].start &&
           p[2].start == 2;
}

static size_t qn_encode_tile(qn_byte *dst, size_t cap, const qn_byte *src,
                             const qn_plane *p, unsigned ch,
                             unsigned x, unsigned y, unsigned w, unsigned h) {
    qn_row buf[2][4] = {{{0}}}, *up = buf[1], *row = buf[0];
    qn_byte tmp[QN_W+32];
    size_t pos = 0;
    unsigned run = 0, i, c, raw[4] = {0};
    int packed = qn_rgb_direct(p, ch);
    int direct = ch == 1 && p->step == 1 && !(w&15);
    for (i = 0; i < h; i++) {
        int same = 1;
        const qn_byte *input = src + (direct ? p->start+(y+i)*p->w+x : 0);
        if (direct) {
            same = i && !memcmp(input, input-p->w, w);
        } else if (packed) {
            const qn_byte *s = src + ((y+i)*p->w+x)*ch;
            same = i && !memcmp(s, s-p->w*ch, w*ch);
            if (!same) qn_rgb_in(row, s, w, ch);
        } else {
            for (c = 0; c < ch; c++) {
                const qn_plane *g = c == 1 || c == 2 ? p : NULL;
                const qn_byte *s = qn_gather(src, row[c], p+c, g, x, y+i, w);
                if (s != row[c]) memcpy(row[c], s, w);
                if (memcmp(row[c], up[c], w)) same = 0;
            }
        }
        if (same && i) {
            if (!run) {
                if (pos == cap) return 0;
                pos++;
            }
            dst[pos-1] = (qn_byte)++run;
            continue;
        }
        run = 0;
        for (c = 0; c < ch; c++) {
            unsigned size;
            const qn_byte *s = direct ? input : row[c];
            const qn_byte *u = direct && i ? input-p->w : up[c];
            if (raw[c] && w == QN_W && s[0] != s[w-1] && qn_noisy(s, u)) {
                tmp[0] = QN_RAW;
                memcpy(tmp+1, s, w);
                size = w+1;
            } else if (ch > 1 && !memcmp(s, up[c], w)) {
                tmp[0] = 0;
                size = 1;
            } else if (s[0] == s[w-1] && !memcmp(s, s+1, w-1)) {
                tmp[0] = QN_FILL;
                tmp[1] = s[0];
                size = 2;
            } else {
                /* Use LEFT on the first row of a tile, then UP. */
                if (!i) memcpy(up[c]+1, s, w-1);
                size = qn_encode_row(tmp, s, u, w);
            }
            raw[c] = tmp[0] == QN_RAW;
            if (cap-pos < size) return 0;
            memcpy(dst+pos, tmp, size);
            pos += size;
        }
        up = row;
        row = row == buf[0] ? buf[1] : buf[0];
    }
    return pos;
}

static int qn_decode_tile(qn_byte *dst, const qn_byte *src, size_t len,
                          const qn_plane *p, unsigned ch,
                          unsigned x, unsigned y, unsigned w, unsigned h) {
    qn_row buf[2][4] = {{{0}}}, *up = buf[1];
    int packed = qn_rgb_direct(p, ch);
    size_t pos = 0;
    unsigned i = 0, c;
    while (i < h) {
        unsigned copies = 1;
        if (pos == len) return 0;
        if (src[pos] && src[pos] < QN_RAW) {
            copies = src[pos++];
            if (copies > h-i) return 0;
            if (packed && i) {
                qn_byte *s = dst + ((y+i)*p->w+x)*ch;
                while (copies--) {
                    memcpy(s, s-p->w*ch, w*ch);
                    if (++i < h) s += p->w*ch;
                }
                continue;
            }
        } else {
            qn_row *row = up == buf[0] ? buf[1] : buf[0];
            for (c = 0; c < ch; c++) {
                if (pos == len) return 0;
                if (src[pos] == 0) {
                    memcpy(row[c], up[c], w);
                    pos++;
                } else {
                    unsigned size = qn_decode_row(row[c], up[c], w, src+pos, len-pos);
                    if (!size || size > len-pos) return 0;
                    if (!i && src[pos] >= QN_PACKED)
                        for (unsigned j = 1; j < w; j++) row[c][j] += row[c][j-1];
                    pos += size;
                }
            }
            up = row;
        }
        do {
            if (packed) qn_rgb_out(dst+((y+i)*p->w+x)*ch, up, w, ch);
            else for (c = 0; c < ch; c++) {
                const qn_plane *g = c == 1 || c == 2 ? p : NULL;
                qn_scatter(dst, up[c], p+c, g, x, y+i, w);
            }
            i++;
        } while (--copies);
    }
    return pos == len;
}


static size_t qn_tiles(const qn_image *im, qn_byte *dst, size_t cap,
                       const qn_byte *src, size_t len, int enc) {
    size_t pos = QN_HEADER + 4*im->tiles;
    unsigned c, x, y, off = QN_HEADER;
    if (cap < (enc ? pos : im->bytes) || len < (enc ? im->bytes : pos)) return 0;
    unsigned ch = im->model < 2 ? im->model+3 : 1;
    for (c = 0; c < 3+(im->model&1); c += ch) {
        const qn_plane *p = &im->plane[c];
        for (y = 0; y < p->h; y += QN_H) {
            unsigned h = p->h-y < QN_H ? p->h-y : QN_H;
            for (x = 0; x < p->w; x += QN_W) {
                unsigned w = p->w-x < QN_W ? p->w-x : QN_W;
                if (enc) {
                    size_t n = qn_encode_tile(dst+pos, cap-pos, src, p, ch, x, y, w, h);
                    if (!n) return 0;
                    pos += n;
                    qn_write32(dst+off, (uint32_t)pos);
                } else {
                    size_t end = qn_read32(src+off);
                    if (end <= pos || end > len ||
                        !qn_decode_tile(dst, src+pos, end-pos, p, ch, x, y, w, h)) return 0;
                    pos = end;
                }
                off += 4;
            }
        }
    }
    return enc || pos == len ? pos : 0;
}

size_t qoi_next_size(const qoi_next_desc *d) {
    qn_image im;
    return qn_layout(&im, d) ? im.bytes : 0;
}

size_t qoi_next_bound(const qoi_next_desc *d) {
    qn_image im;
    return qn_layout(&im, d) ? QN_HEADER + 4*im.tiles + im.bytes + im.rows : 0;
}

int qoi_next_info(const void *data, size_t len, qoi_next_desc *desc) {
    const qn_byte *s = (const qn_byte *)data;
    static const qn_byte formats[] = {3,4,0xc0,0xc4,0xc8,0xcc,0xd0,0xd4};
    qoi_next_desc d;
    qn_image im;
    if (!s || !desc || len < QN_HEADER || memcmp(s, "qoin\1", 5) ||
        s[5] >= 8 || s[7]) return 0;
    d.format = formats[s[5]];
    d.colorspace = s[6];
    d.width = qn_read32(s+8);
    d.height = qn_read32(s+12);
    if (!qn_layout(&im, &d) || len < QN_HEADER+5*im.tiles) return 0;
    *desc = d;
    return 1;
}

size_t qoi_next_encode_into(void *dst, size_t cap, const void *src, size_t len,
                            const qoi_next_desc *desc) {
    qn_image im;
    qn_byte *s = (qn_byte *)dst;
    if (!s || !src || !qn_layout(&im, desc) || cap < QN_HEADER) return 0;
    memcpy(s, "qoin\1", 5);
    s[5] = (qn_byte)im.model;
    s[6] = desc->colorspace;
    s[7] = 0;
    qn_write32(s+8, desc->width);
    qn_write32(s+12, desc->height);
    return qn_tiles(&im, s, cap, (const qn_byte *)src, len, 1);
}

int qoi_next_decode_into(void *dst, size_t cap, const void *src, size_t len,
                         qoi_next_desc *desc, int format) {
    qn_image im;
    qoi_next_desc d;
    if (!dst || !desc || (unsigned)format > 255 || !qoi_next_info(src, len, &d)) return 0;
    if (format) d.format = (qn_byte)format;
    if (!qn_layout(&im, &d) || im.model != ((const qn_byte *)src)[5] ||
        !qn_tiles(&im, (qn_byte *)dst, cap, (const qn_byte *)src, len, 0)) return 0;
    *desc = d;
    return 1;
}

void *qoi_next_encode(const void *pixels, const qoi_next_desc *d, size_t *len) {
    size_t cap = qoi_next_bound(d);
    void *data;
    if (!cap || !pixels || !len || !(data = malloc(cap))) return NULL;
    *len = qoi_next_encode_into(data, cap, pixels, qoi_next_size(d), d);
    if (*len) return data;
    free(data);
    return NULL;
}

void *qoi_next_decode(const void *data, size_t len, qoi_next_desc *desc, int format) {
    qoi_next_desc d;
    void *pixels;
    size_t cap;
    if (!desc || !qoi_next_info(data, len, &d)) return NULL;
    cap = qoi_next_size(&d);
    if (!(pixels = malloc(cap))) return NULL;
    if (qoi_next_decode_into(pixels, cap, data, len, desc, format)) return pixels;
    free(pixels);
    return NULL;
}

#ifndef QOI_NEXT_NO_STDIO
#include <stdio.h>
int qoi_next_write(const char *path, const void *pixels, const qoi_next_desc *desc) {
    size_t n;
    FILE *f;
    void *buf;
    int ok = 0;
    if (!path || !(buf = qoi_next_encode(pixels, desc, &n))) return 0;
    f = fopen(path, "wb");
    if (f) {
        ok = fwrite(buf, 1, n, f) == n;
        if (fclose(f)) ok = 0;
    }
    free(buf);
    return ok;
}

void *qoi_next_read(const char *path, qoi_next_desc *desc, int format) {
    FILE *f;
    long n;
    void *data, *pixels = NULL;
    if (!path || !desc || !(f = fopen(path, "rb"))) return NULL;
    if (!fseek(f, 0, SEEK_END) && (n = ftell(f)) > 0 && (uintmax_t)n <= SIZE_MAX &&
        !fseek(f, 0, SEEK_SET) && (data = malloc((size_t)n))) {
        if (fread(data, 1, (size_t)n, f) == (size_t)n)
            pixels = qoi_next_decode(data, (size_t)n, desc, format);
        free(data);
    }
    fclose(f);
    return pixels;
}
#endif
#endif
