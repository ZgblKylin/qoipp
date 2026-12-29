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
    for (unsigned i = 0; i < 4; i++) p[i] = (qn_byte)(x >> (8*i));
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
    } else if (p->step == 2) {
#ifdef QN_VECTOR
        qn_vtake2(row, src, n);
#else
        for (i = 0; i < n; i++) row[i] = src[2*i];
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
    } else if (p->step == 2) {
        for (i = 0; i < n; i++) dst[2*i] = row[i];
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

/* Write a little-endian word to scratch at a variable offset. Compilers
 * can coalesce these bytes without a checked memcpy call per octet. */
static void qn_store_scratch(qn_byte *p, qn_word x) {
    const uint16_t one = 1;
    const qn_byte *b = (const qn_byte *)&x;
    for (unsigned i = 0; i < 8; i++) p[i] = b[*(const qn_byte *)&one ? i : 7-i];
}

static void qn_store(qn_byte *p, qn_word x) {
    const uint16_t one = 1;
    if (*(const qn_byte *)&one) memcpy(p, &x, 8);
    else qn_store_scratch(p, x);
}

static qn_word qn_sub(qn_word x, qn_word y) {
    return ((x | QN_HIGH) - (y & ~QN_HIGH)) ^ ((x ^ ~y) & QN_HIGH);
}

static qn_word qn_add(qn_word d, qn_word y) {
    return ((d & ~QN_HIGH) + (y & ~QN_HIGH)) ^ ((d ^ y) & QN_HIGH);
}

static unsigned qn_bits(qn_word z) {
#define QN_16(k) k,k,k,k,k,k,k,k,k,k,k,k,k,k,k,k
    static const qn_byte bits[256] = {
        0,1,2,2,3,3,3,3,4,4,4,4,4,4,4,4, QN_16(5), QN_16(6), QN_16(6),
        QN_16(7), QN_16(7), QN_16(7), QN_16(7),
        QN_16(8), QN_16(8), QN_16(8), QN_16(8), QN_16(8), QN_16(8), QN_16(8), QN_16(8)
    };
#undef QN_16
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
    qn_store_scratch(dst, _pext_u64(x, QN_ONES*((1u<<k)-1)));
#else
    x = (x & QN_PAIRS) | (((x >> 8) & QN_PAIRS) << k);
    x = (x & QN_QUADS) | (((x >> 16) & QN_QUADS) << (2*k));
    x = (uint32_t)x | ((x >> 32) << (4*k));
    qn_store_scratch(dst, x);
#endif
}

static qn_word qn_unpack(const qn_byte *src, unsigned k) {
#ifdef QN_BMI2
    return _pdep_u64(qn_load(src), QN_ONES*((1u<<k)-1));
#else
    qn_word x = qn_load(src);
    x = (uint32_t)x | (x >> (4*k) << 32);
    unsigned s = 8-k;
    x = (x & QN_QUADS) | ((x << (2*s)) & ~QN_QUADS);
    x = (x & QN_PAIRS) | ((x << s) & ~QN_PAIRS);
    static const qn_word masks[] = {0, QN_ONES, QN_ONES*3, QN_ONES*7, QN_ONES*15,
                                    QN_ONES*31, QN_ONES*63, QN_ONES*127, QN_ONES*255};
    return x & masks[k];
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
    qn_store_scratch(p+1, _pext_u64(z, f*255));
#else
    /* Multiplication gives the prefix counts. A zero writes the same
     * scratch slot as the next nonzero byte, or unused space at the end. */
    qn_word slots = (f*QN_ONES) << 8;
    for (unsigned i = 0; i < 8; i++, slots >>= 8, z >>= 8)
        p[1 + (qn_byte)slots] = (qn_byte)z;
#endif
    return count+9;
}

static inline unsigned qn_put(qn_byte **dst, qn_word z) {
    qn_byte *p = *dst;
    if (!z) return 0;
    qn_word f = qn_flags(z);
    unsigned k = qn_bits(z), count = (unsigned)((f*QN_ONES) >> 56);
    if (count+1 < k) {
        *dst = p+count+1;
        return qn_sparse(p, z, f, count);
    }
    /* Compare all seven adjacent pairs. ROCm Clang 19 can miscompile a
     * comparison with an eight-bit rotation into an endpoint check. */
    if ((z << 8) == (z & ~UINT64_C(255)) && k > 1) {
        *dst = p+1;
        p[0] = (qn_byte)z;
        return 9;
    }
    *dst = p+k;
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
        x |= (qn_word)(p[n] & (0u-(mask&1))) << (i*8);
        n += mask&1;
    }
    *bad |= n+9 != tag;
    return x;
#endif
}

enum { QN_RAW = 65, QN_FILL, QN_PACKED, QN_MASK };
/* Slide *record within the scratch buffer. Zero requests a literal row. */
static unsigned qn_encode_row(qn_byte **record, const qn_byte *row,
                              const qn_byte *up, unsigned n, int change) {
    unsigned i, blocks = (n+15)/16, mask = 0, count = 0, zeros = 0;
    qn_byte *out = *record, *data = out + 1 + blocks, *p = data;
    qn_byte residual[QN_W], vertical[QN_W+1];
    /* GRAD differences adjacent vertical deltas. Prepend a zero so both
     * passes process entire groups of 16, including the left edge. */
    if (change) {
        for (i = 0; i < blocks*16; i++) vertical[i+1] = (qn_byte)(row[i]-up[i]);
        vertical[0] = 0;
        up = vertical;
        row = vertical+1;
    }
#ifdef QN_VECTOR
    qn_vdelta(residual, row, up, blocks*16);
#else
    for (i = 0; i < blocks*16; i++) {
        qn_byte v = (qn_byte)(row[i] - up[i]);
        residual[i] = (qn_byte)((v+v) ^ (0u - (v >> 7)));
    }
#endif
    /* Only the first padded sample can depend on a real left neighbour. */
    if (n&15) residual[n] = 0;
    /* Probe one octet per 64 samples. Equal halves (including zero) or
     * a residual wider than five bits can make repeat or sparse tags
     * worthwhile. Otherwise pack just the widths. */
    qn_word special = 0;
    if (blocks == 16) for (i = 32; i < QN_W; i += 64)
        special |= (qn_read32(residual+i) == qn_read32(residual+i+4)) |
                   (qn_load(residual+i) & (QN_ONES*224));
    if (blocks == 16 && !special) {
        for (i = 0; i < 16; i++) {
            qn_word x = qn_load(residual+16*i), y = qn_load(residual+16*i+8);
            unsigned a = qn_bits(x), b = qn_bits(y);
            qn_pack(p, x, a);
            qn_pack(p+a, y, b);
            out[1+i] = (qn_byte)(a | b<<4);
            p += a+b;
        }
    } else for (i = 0; i < blocks; i++) {
        unsigned j = i*16;
        qn_word x = qn_load(residual+j), y = qn_load(residual+j+8);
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
        unsigned a = qn_put(&p, x);
        unsigned b = qn_put(&p, y);
        out[1+i] = (qn_byte)(a | b<<4);
    }
    /* Omit repeated tag pairs only when the two-byte bitmap pays off. */
    unsigned base = zeros >= 3 || (out[1]&15) > 8 ? 0 : out[1]&15;
    if (blocks == 16) {
        qn_word x = qn_load(out+1), y = qn_load(out+9);
        /* With half the pairs empty, another base cannot save more. */
        if (zeros >= 8) {
            mask = qn_mask(qn_flags(x)) | qn_mask(qn_flags(y))<<8;
            count = 16-zeros;
        } else {
            /* Try a second width from the middle, or the first quarter on
             * a tie. Keep the original choice unless we can omit more tags. */
            unsigned alt = out[9]&15;
            if (alt == base) alt = out[5]&15;
            if (alt > 8) alt = 0;
            qn_word rep = base*17*QN_ONES, other = alt*17*QN_ONES;
            qn_word lo = qn_flags(x ^ rep), hi = qn_flags(y ^ rep);
            qn_word a = qn_flags(x ^ other), b = qn_flags(y ^ other);
            unsigned changed = (unsigned)(((a+b)*QN_ONES) >> 56);
            count = (unsigned)(((lo+hi)*QN_ONES) >> 56);
            int better = changed < count;
            mask = qn_mask(better ? a : lo) | qn_mask(better ? b : hi)<<8;
            base = better ? alt : base;
            count = better ? changed : count;
        }
    } else for (i = blocks; i; i--) {
        unsigned take = out[i] != base*17;
        mask = mask*2 + take;
        count += take;
    }
    out[0] = (qn_byte)(QN_PACKED + (change<<7));
    if (count+2 < blocks) {
        /* Compact tags backwards against the payload without moving it. */
        qn_byte *tag = data;
        if (count) for (i = blocks; i; i--) {
            tag[-1] = out[i];
            tag -= tag[-1] != base*17;
        }
        out = *record = tag-3;
        out[0] = (qn_byte)(QN_MASK + base + (change<<7));
        out[1] = (qn_byte)mask;
        out[2] = (qn_byte)(mask>>8);
    }
    unsigned bytes = (unsigned)(p-out);
    return bytes <= n ? bytes : 0;
}

static unsigned qn_decode_pair(qn_byte *row, const qn_byte *p, unsigned tag, unsigned *bad) {
    unsigned a = tag&15, b = tag>>4, na = qn_len(a);
    if (a <= 8 && b <= 8) {
        qn_store(row, qn_unpack(p, a));
        qn_store(row+8, qn_unpack(p+a, b));
        return a+b;
    }
    qn_store(row, qn_get(p, a, bad));
    qn_store(row+8, qn_get(p+na, b, bad));
    return na+qn_len(b);
}

static unsigned qn_decode_row(qn_byte *row, const qn_byte *up, unsigned n,
                              const qn_byte *src, size_t len) {
    qn_byte tmp[QN_W+32], tags[QN_W/16], z[QN_W];
    unsigned i, blocks = (n+15)/16, bad = 0;
    const qn_byte *t, *p;
    if (src[0] == QN_RAW) {
        if (len <= n) return 0;
        memcpy(row, src+1, n);
        return n+1;
    }
    if (src[0] == QN_FILL) {
        if (len < 2) return 0;
        memset(row, src[1], n);
        return 2;
    }
    /* At most 19 tag bytes, 256 payload bytes and eight lookahead bytes.
     * Keep lookahead within this tile. The caller checks consumed bytes. */
    if (len < sizeof tmp) {
        memcpy(tmp, src, len);
        memset(tmp+len, 0, sizeof tmp-len);
        src = tmp;
    }
    t = src+1;
    p = t+blocks;
    static const qn_byte zero[QN_W] = {0};
    if (src[0]&128) up = zero;
    unsigned op = src[0] & 127;
    if (op >= QN_MASK && op <= QN_MASK+8) {
        unsigned mask = src[1] | src[2]<<8;
        if (mask >> blocks) return 0;
        p = src+3;
        if (op == QN_MASK) {
            /* Count the exception tags, then visit just the set bits. */
            unsigned f = mask - ((mask>>1)&0x5555);
            f = (f&0x3333)+((f>>2)&0x3333);
            f = (f+(f>>4)) & 0x0f0f;
            t = p;
            p += (f+(f>>8)) & 31;
            memset(z, 0, sizeof z);
            while (mask) {
                /* Map the isolated low bit to 16 times its index using
                 * the four-bit de Bruijn sequence 0x09af. */
                static const qn_byte offsets[16] = {0,16,32,80,48,144,96,176,240,64,128,160,224,112,208,192};
                unsigned j = offsets[(((mask & (0u-mask))*0x09afu)>>12)&15];
                mask &= mask-1;
                p += qn_decode_pair(z+j, p, *t++, &bad);
            }
            goto restore;
        }
        unsigned base = (op-QN_MASK)*17;
        for (i = 0; i < blocks; i++, mask >>= 1) {
            unsigned take = mask & 1;
            tags[i] = (qn_byte)(base ^ ((*p ^ base) & (0u-take)));
            p += take;
        }
        t = tags;
    } else if (op != QN_PACKED) return 0;
    for (i = 0; i < blocks; i++) {
        unsigned j = i*16;
#ifdef QN_VECTOR
        unsigned a = t[i]&15, b = t[i]>>4;
        if (i+1 < blocks && a <= 8 && b <= 8 && (t[i+1]&15) <= 8 && t[i+1] <= 0x88) {
            unsigned c = t[i+1]&15, d = t[i+1]>>4;
            qn_vunpack32(z+j, p, a, b, c, d);
            p += a+b+c+d;
            i++;
            continue;
        }
#endif
        p += qn_decode_pair(z+j, p, t[i], &bad);
    }
restore:
    /* The unpacked bytes are independent here. Undo zigzag in one pass,
     * adding UP now only on rows that need no horizontal scan. */
    for (i = 0; i < blocks*16; i++)
        row[i] = (qn_byte)(up[i] + ((z[i]>>1) ^ (0u-(z[i]&1))));
    return bad ? 0 : (unsigned)(p-src);
}

static int qn_noisy(const qn_byte *s, const qn_byte *up) {
    /* After a literal row, probe four octets before attempting bit packing. */
    for (unsigned i = 0; i < QN_W; i += 64) {
        qn_word d = qn_sub(qn_load(s+i), qn_load(up+i));
        qn_word z = ((d & ~QN_HIGH) << 1) ^ (((d & QN_HIGH) >> 7)*255);
        if (!(z & QN_HIGH) || !(z & (QN_HIGH >> 1))) return 0;
    }
    return 1;
}

typedef qn_byte qn_row[QN_W];

/* In eight RGB triples, take every third byte from three 64-bit words.
 * Channel c of pixel i lands at (3*i+c) mod 8. Rotate away c first.
 * The permutation 3*i mod 8 is its own inverse (swap 1/3, 2/6, 5/7). */
static qn_word qn_thirds(qn_word x, qn_word y, qn_word z) {
    const qn_word m = UINT64_C(0x00ff0000ff0000ff);
    return (x & m) | (y & (m<<8)) | (z & (m<<16));
}

static qn_word qn_order(qn_word x) {
    const qn_word m = UINT64_C(0x000000ff000000ff);
    return (x & m) | ((x >> 16) & (m << 8)) | ((x & (m << 8)) << 16) |
           (((x >> 32) | (x << 32)) & (m << 16));
}

static void qn_rgb_in(qn_row *row, const qn_byte *s, unsigned n, unsigned ch) {
    unsigned i = 0;
    /* Load a complete RGBA pixel. RGB24 tails below use only three bytes. */
    if (ch == 4) {
        for (; i < n; i++, s += 4) {
            uint32_t v = qn_read32(s);
            qn_byte g = (qn_byte)(v >> 8);
            row[0][i] = g;
            row[1][i] = (qn_byte)(v - g);
            row[2][i] = (qn_byte)((v >> 16) - g);
            row[3][i] = (qn_byte)(v >> 24);
        }
        return;
    }
    for (; i+8 <= n; i += 8, s += 24) {
        qn_word x = qn_load(s), y = qn_load(s+8), z = qn_load(s+16);
        qn_word r = qn_thirds(x, y, z), g = qn_thirds(z, x, y), b = qn_thirds(y, z, x);
        g = (g >> 8) | (g << 56);
        b = (b >> 16) | (b << 48);
        qn_store_scratch(row[0]+i, qn_order(g));
        qn_store_scratch(row[1]+i, qn_order(qn_sub(r, g)));
        qn_store_scratch(row[2]+i, qn_order(qn_sub(b, g)));
    }
    for (; i < n; i++, s += 3) {
        qn_byte g = s[1];
        row[0][i] = g;
        row[1][i] = (qn_byte)(s[0] - g);
        row[2][i] = (qn_byte)(s[2] - g);
    }
}

static void qn_rgb_out(qn_byte *s, qn_row *row, unsigned n, unsigned ch) {
    unsigned i = 0;
    if (ch == 3) for (; i+8 <= n; i += 8, s += 24) {
        qn_word g = qn_load(row[0]+i);
        qn_word r = qn_order(qn_add(qn_load(row[1]+i), g));
        qn_word b = qn_order(qn_add(qn_load(row[2]+i), g));
        g = qn_order(g);
        g = (g << 8) | (g >> 56);
        b = (b << 16) | (b >> 48);
        qn_store(s, qn_thirds(r, g, b));
        qn_store(s+8, qn_thirds(b, r, g));
        qn_store(s+16, qn_thirds(g, b, r));
    }
    for (; i < n; i++, s += ch) {
        qn_byte g = row[0][i];
        s[0] = (qn_byte)(row[1][i] + g);
        s[1] = g;
        s[2] = (qn_byte)(row[2][i] + g);
        if (ch == 4) s[3] = row[3][i];
    }
}

static int qn_rgb_direct(const qn_plane *p, unsigned ch) {
    return ch > 1 && p[0].step == ch && p[0].start == 1 && !p[1].start &&
           p[2].start == 2;
}

static int qn_same(const qn_byte *a, const qn_byte *b, unsigned n) {
    return (n < 8 || qn_load(a) == qn_load(b)) && !memcmp(a, b, n);
}

/* Sample two octets near 1/4 and 3/4 of the row. Allow cross-byte
 * borrows when estimating vertical deltas. Sign transitions estimate
 * the bit width. Ignore each octet's first sample without a left delta.
 * Neither this heuristic nor the sample positions affect decoding. */
static int qn_adapt(const qn_byte *s, const qn_byte *u, unsigned n) {
    unsigned a = 0, b = 0;
    for (unsigned j = 1; j < 4; j += 2) {
        unsigned i = j*(n/32)*8;
        qn_word d = qn_load(s+i)-qn_load(u+i);
        qn_word e = qn_sub(d, d<<8);
        a += qn_bits((d ^ (d<<1)) >> 8);
        b += qn_bits((e ^ (e<<1)) >> 8);
    }
    return a > b+1;
}

static size_t qn_encode_tile(qn_byte *dst, size_t cap, const qn_byte *src,
                             const qn_plane *p, unsigned ch,
                             unsigned x, unsigned y, unsigned w, unsigned h) {
    qn_row buf[2][4], *up = buf[1], *row = buf[0];
    memset(up, 0, sizeof buf[1]);
    if (w&15) memset(row, 0, sizeof buf[0]);
    qn_byte tmp[QN_W+32];
    size_t pos = 0;
    unsigned run = 0, i, c, raw[4] = {0};
    int packed = qn_rgb_direct(p, ch);
    int direct = ch == 1 && p->step == 1 && !(w&15);
    for (i = 0; i < h; i++) {
        int same = 1;
        const qn_byte *input = src + (direct ? p->start+(y+i)*p->w+x : 0);
        if (direct) {
            same = qn_same(input, i ? input-p->w : up[0], w);
        } else if (packed) {
            const qn_byte *s = src + ((y+i)*p->w+x)*ch;
            const qn_byte *prev = i ? s-p->w*ch : (const qn_byte *)&buf[1];
            same = qn_same(s, prev, w*ch);
            if (!same) qn_rgb_in(row, s, w, ch);
        } else {
            for (c = 0; c < ch; c++) {
                const qn_plane *g = c == 1 || c == 2 ? p : NULL;
                const qn_byte *s = qn_gather(src, row[c], p+c, g, x, y+i, w);
                if (s != row[c]) memcpy(row[c], s, w);
                if (memcmp(row[c], up[c], w)) same = 0;
            }
        }
        /* A run at the top of the tile copies the virtual zero row. */
        if (same) {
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
            qn_byte *record = tmp;
            const qn_byte *s = direct ? input : row[c];
            const qn_byte *u = direct && i ? input-p->w : up[c];
            if (raw[c] && w == QN_W && s[0] != s[w-1] && qn_noisy(s, u)) {
                size = 0;
            } else if (ch > 1 && qn_same(s, up[c], w)) {
                tmp[0] = 0;
                size = 1;
            } else if (s[0] == s[w-1] && !memcmp(s, s+1, w-1)) {
                tmp[0] = QN_FILL;
                tmp[1] = s[0];
                size = 2;
            } else {
                int change = !i || (w >= 64 && qn_adapt(s, u, w));
                size = qn_encode_row(&record, s, u, w, change);
            }
            raw[c] = size == 0;
            if (size) {
                if (cap-pos < size) return 0;
                memcpy(dst+pos, record, size);
                pos += size;
            } else {
                if (cap-pos <= w) return 0;
                dst[pos++] = QN_RAW;
                memcpy(dst+pos, s, w);
                pos += w;
            }
        }
        up = row;
        row = row == buf[0] ? buf[1] : buf[0];
    }
    return pos;
}

/* Prefix sums of adjacent pairs in four 16-bit lanes. Subtract the second
 * byte to recover the even prefix. Adding the upper row still fits in each
 * lane (256*255 + 255 = 65535). Only the low byte of each result survives. */
static qn_word qn_prefix(qn_word d, qn_word up, unsigned *carry) {
    qn_word b = (d>>8) & QN_PAIRS;
    qn_word sums = ((d&QN_PAIRS)+b)*(QN_ONES & QN_PAIRS);
    qn_word v = sums + (QN_ONES & QN_PAIRS)*(*carry);
    *carry += (unsigned)(sums>>48);
    qn_word even = v-b+(up&QN_PAIRS), odd = v+((up>>8)&QN_PAIRS);
    return (even&QN_PAIRS) | ((odd&QN_PAIRS)<<8);
}

static int qn_decode_tile(qn_byte *dst, const qn_byte *src, size_t len,
                          const qn_plane *p, unsigned ch,
                          unsigned x, unsigned y, unsigned w, unsigned h) {
    qn_row buf[2][4], *up = buf[1];
    memset(up, 0, sizeof buf[1]);
    if (w&15) memset(buf[0], 0, sizeof buf[0]);
    int packed = qn_rgb_direct(p, ch);
    /* A partial last block needs room for 16 samples in scratch. */
    int direct = ch == 1 && p->step == 1 && !(w&15);
    size_t pos = 0;
    unsigned i = 0, c;
    while (i < h) {
        unsigned copies = 1;
        if (pos == len) return 0;
        if (src[pos] && src[pos] < QN_RAW) {
            copies = src[pos++];
            if (copies > h-i) return 0;
            if (packed || direct) {
                qn_byte *s = dst + ((y+i)*p->w+x)*ch + (direct ? p->start : 0);
                const qn_byte *prev = i ? s-p->w*ch : (const qn_byte *)&buf[1];
                while (copies--) {
                    memcpy(s, prev, w*ch);
                    if (++i < h) s += p->w*ch;
                }
                continue;
            }
        } else {
            qn_row *row = up == buf[0] ? buf[1] : buf[0];
            for (c = 0; c < ch; c++) {
                if (pos == len) return 0;
                qn_byte *r = direct ? dst+p->start+(y+i)*p->w+x : row[c];
                const qn_byte *u = direct && i ? r-p->w : up[c];
                if (src[pos] == 0) {
                    memcpy(r, u, w);
                    pos++;
                } else {
                    unsigned size = qn_decode_row(r, u, w, src+pos, len-pos);
                    if (!size || size > len-pos) return 0;
                    if (src[pos]&128) {
                        unsigned left = 0;
                        for (unsigned j = 0; j < w; j += 8)
                            qn_store(r+j, qn_prefix(qn_load(r+j), qn_load(u+j), &left));
                    }
                    pos += size;
                }
            }
            if (direct) {
                i++;
                continue;
            }
            up = row;
        }
        do {
            if (packed) {
                qn_byte *s = dst+((y+i)*p->w+x)*ch;
                if (ch == 4) qn_rgb_out(s, up, w, 4);
                else qn_rgb_out(s, up, w, 3);
            } else for (c = 0; c < ch; c++) {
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
    if (!s || !desc || len < QN_HEADER || memcmp(s, "qoin\2", 5) ||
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
    memcpy(s, "qoin\2", 5);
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
