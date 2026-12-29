/* Experimental scalar measurement only. GCC/Clang, little-endian.
 * Combines two probes. No change to the eight profile wire rules.
 * Derived from c99ref14 with perf14 common paths. Not the reference header. */
#if !defined(__BYTE_ORDER__) || __BYTE_ORDER__ != __ORDER_LITTLE_ENDIAN__
#error "This bench prototype needs little-endian byte order."
#endif
#ifndef QOI_NEXT_H
#define QOI_NEXT_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { QOI_NEXT_RGB = 0, QOI_NEXT_RGBA = 1, QOI_NEXT_I420 = 2, QOI_NEXT_YUVA420P = 3,
       QOI_NEXT_I422 = 4, QOI_NEXT_YUVA422P = 5, QOI_NEXT_I444 = 6, QOI_NEXT_YUVA444P = 7 };
enum {
    QOI_NEXT_OK = 0, QOI_NEXT_ERR_ARG, QOI_NEXT_ERR_MAGIC, QOI_NEXT_ERR_LEGACY,
    QOI_NEXT_ERR_FLAGS, QOI_NEXT_ERR_UNSUPPORTED, QOI_NEXT_ERR_GRAMMAR,
    QOI_NEXT_ERR_LIMIT, QOI_NEXT_ERR_DIMENSIONS, QOI_NEXT_ERR_TRUNCATED,
    QOI_NEXT_ERR_TRAILING, QOI_NEXT_ERR_PADDING, QOI_NEXT_ERR_CRC,
    QOI_NEXT_ERR_BITS, QOI_NEXT_ERR_PREFIX, QOI_NEXT_ERR_RUN, QOI_NEXT_ERR_CAPACITY
};
#define QOI_NEXT_KEEP 0xFFFFFFFFu
#define QOI_NEXT_ROW_RUN 1u  /* desc.flags: encode an alpha YUV profile's syntax2 */
typedef struct qoi_next_desc { uint32_t width, height, format, colorspace, flags; } qoi_next_desc;
typedef struct qoi_next_header { uint32_t width, height, format, flags; size_t header_size; } qoi_next_header;

/* Parse a QNC2 header without touching payload bytes. */
int qoi_next_parse_header(const uint8_t *stream, size_t size, qoi_next_header *h);
/* Whole-image encode/decode. encode returns a malloc'd QNC2 stream; decode
 * returns malloc'd raw only after syntax, padding, length and CRC all pass.
 * out_format is QOI_NEXT_KEEP or the stream's native format. */
int qoi_next_encode(const void *pixels, const qoi_next_desc *d, uint8_t **out_stream, size_t *out_size);
int qoi_next_decode(const uint8_t *stream, size_t size, qoi_next_desc *d, uint32_t out_format, void **out_pixels);

#ifdef __cplusplus
}
#endif
#endif /* QOI_NEXT_H */

#ifdef QOI_NEXT_IMPLEMENTATION
#include <stdlib.h>
#include <string.h>
#ifdef QN_PROBE_COUNTERS
static uint64_t qn_pstat[8];
#define QN_STAT(i) (qn_pstat[(i)]++)
#else
#define QN_STAT(i) ((void)0)
#endif

typedef struct { uint8_t flags, sx, sy, alpha, rowrun; } QnFmt;
static const QnFmt qn_fmts[8] = {
    {0x00, 1, 1, 0, 0}, {0x24, 1, 1, 1, 0}, {0x01, 2, 2, 0, 0}, {0x15, 2, 2, 1, 1},
    {0x41, 2, 1, 0, 0}, {0x55, 2, 1, 1, 1}, {0x81, 1, 1, 0, 0}, {0x95, 1, 1, 1, 1}
};

typedef struct { uint8_t *p; size_t n, cap; uint64_t acc; unsigned have; int err; } QnBW;
typedef struct { const uint8_t *d; uint64_t bits, pos; int code; } QnBR;

static uint32_t qn_rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static void qn_wr32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}
static uint32_t qn_crc32(const uint8_t *p, size_t n) {
    static const uint32_t table[256] = {
        0x00000000u, 0x77073096u, 0xEE0E612Cu, 0x990951BAu, 0x076DC419u, 0x706AF48Fu, 0xE963A535u, 0x9E6495A3u,
        0x0EDB8832u, 0x79DCB8A4u, 0xE0D5E91Eu, 0x97D2D988u, 0x09B64C2Bu, 0x7EB17CBDu, 0xE7B82D07u, 0x90BF1D91u,
        0x1DB71064u, 0x6AB020F2u, 0xF3B97148u, 0x84BE41DEu, 0x1ADAD47Du, 0x6DDDE4EBu, 0xF4D4B551u, 0x83D385C7u,
        0x136C9856u, 0x646BA8C0u, 0xFD62F97Au, 0x8A65C9ECu, 0x14015C4Fu, 0x63066CD9u, 0xFA0F3D63u, 0x8D080DF5u,
        0x3B6E20C8u, 0x4C69105Eu, 0xD56041E4u, 0xA2677172u, 0x3C03E4D1u, 0x4B04D447u, 0xD20D85FDu, 0xA50AB56Bu,
        0x35B5A8FAu, 0x42B2986Cu, 0xDBBBC9D6u, 0xACBCF940u, 0x32D86CE3u, 0x45DF5C75u, 0xDCD60DCFu, 0xABD13D59u,
        0x26D930ACu, 0x51DE003Au, 0xC8D75180u, 0xBFD06116u, 0x21B4F4B5u, 0x56B3C423u, 0xCFBA9599u, 0xB8BDA50Fu,
        0x2802B89Eu, 0x5F058808u, 0xC60CD9B2u, 0xB10BE924u, 0x2F6F7C87u, 0x58684C11u, 0xC1611DABu, 0xB6662D3Du,
        0x76DC4190u, 0x01DB7106u, 0x98D220BCu, 0xEFD5102Au, 0x71B18589u, 0x06B6B51Fu, 0x9FBFE4A5u, 0xE8B8D433u,
        0x7807C9A2u, 0x0F00F934u, 0x9609A88Eu, 0xE10E9818u, 0x7F6A0DBBu, 0x086D3D2Du, 0x91646C97u, 0xE6635C01u,
        0x6B6B51F4u, 0x1C6C6162u, 0x856530D8u, 0xF262004Eu, 0x6C0695EDu, 0x1B01A57Bu, 0x8208F4C1u, 0xF50FC457u,
        0x65B0D9C6u, 0x12B7E950u, 0x8BBEB8EAu, 0xFCB9887Cu, 0x62DD1DDFu, 0x15DA2D49u, 0x8CD37CF3u, 0xFBD44C65u,
        0x4DB26158u, 0x3AB551CEu, 0xA3BC0074u, 0xD4BB30E2u, 0x4ADFA541u, 0x3DD895D7u, 0xA4D1C46Du, 0xD3D6F4FBu,
        0x4369E96Au, 0x346ED9FCu, 0xAD678846u, 0xDA60B8D0u, 0x44042D73u, 0x33031DE5u, 0xAA0A4C5Fu, 0xDD0D7CC9u,
        0x5005713Cu, 0x270241AAu, 0xBE0B1010u, 0xC90C2086u, 0x5768B525u, 0x206F85B3u, 0xB966D409u, 0xCE61E49Fu,
        0x5EDEF90Eu, 0x29D9C998u, 0xB0D09822u, 0xC7D7A8B4u, 0x59B33D17u, 0x2EB40D81u, 0xB7BD5C3Bu, 0xC0BA6CADu,
        0xEDB88320u, 0x9ABFB3B6u, 0x03B6E20Cu, 0x74B1D29Au, 0xEAD54739u, 0x9DD277AFu, 0x04DB2615u, 0x73DC1683u,
        0xE3630B12u, 0x94643B84u, 0x0D6D6A3Eu, 0x7A6A5AA8u, 0xE40ECF0Bu, 0x9309FF9Du, 0x0A00AE27u, 0x7D079EB1u,
        0xF00F9344u, 0x8708A3D2u, 0x1E01F268u, 0x6906C2FEu, 0xF762575Du, 0x806567CBu, 0x196C3671u, 0x6E6B06E7u,
        0xFED41B76u, 0x89D32BE0u, 0x10DA7A5Au, 0x67DD4ACCu, 0xF9B9DF6Fu, 0x8EBEEFF9u, 0x17B7BE43u, 0x60B08ED5u,
        0xD6D6A3E8u, 0xA1D1937Eu, 0x38D8C2C4u, 0x4FDFF252u, 0xD1BB67F1u, 0xA6BC5767u, 0x3FB506DDu, 0x48B2364Bu,
        0xD80D2BDAu, 0xAF0A1B4Cu, 0x36034AF6u, 0x41047A60u, 0xDF60EFC3u, 0xA867DF55u, 0x316E8EEFu, 0x4669BE79u,
        0xCB61B38Cu, 0xBC66831Au, 0x256FD2A0u, 0x5268E236u, 0xCC0C7795u, 0xBB0B4703u, 0x220216B9u, 0x5505262Fu,
        0xC5BA3BBEu, 0xB2BD0B28u, 0x2BB45A92u, 0x5CB36A04u, 0xC2D7FFA7u, 0xB5D0CF31u, 0x2CD99E8Bu, 0x5BDEAE1Du,
        0x9B64C2B0u, 0xEC63F226u, 0x756AA39Cu, 0x026D930Au, 0x9C0906A9u, 0xEB0E363Fu, 0x72076785u, 0x05005713u,
        0x95BF4A82u, 0xE2B87A14u, 0x7BB12BAEu, 0x0CB61B38u, 0x92D28E9Bu, 0xE5D5BE0Du, 0x7CDCEFB7u, 0x0BDBDF21u,
        0x86D3D2D4u, 0xF1D4E242u, 0x68DDB3F8u, 0x1FDA836Eu, 0x81BE16CDu, 0xF6B9265Bu, 0x6FB077E1u, 0x18B74777u,
        0x88085AE6u, 0xFF0F6A70u, 0x66063BCAu, 0x11010B5Cu, 0x8F659EFFu, 0xF862AE69u, 0x616BFFD3u, 0x166CCF45u,
        0xA00AE278u, 0xD70DD2EEu, 0x4E048354u, 0x3903B3C2u, 0xA7672661u, 0xD06016F7u, 0x4969474Du, 0x3E6E77DBu,
        0xAED16A4Au, 0xD9D65ADCu, 0x40DF0B66u, 0x37D83BF0u, 0xA9BCAE53u, 0xDEBB9EC5u, 0x47B2CF7Fu, 0x30B5FFE9u,
        0xBDBDF21Cu, 0xCABAC28Au, 0x53B39330u, 0x24B4A3A6u, 0xBAD03605u, 0xCDD70693u, 0x54DE5729u, 0x23D967BFu,
        0xB3667A2Eu, 0xC4614AB8u, 0x5D681B02u, 0x2A6F2B94u, 0xB40BBE37u, 0xC30C8EA1u, 0x5A05DF1Bu, 0x2D02EF8Du,
    };
    uint32_t c = 0xFFFFFFFFu;
    while (n--) c = table[(c ^ *p++) & 255u] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

static int qn_grow(QnBW *w, size_t extra) {
    if (w->err) return 0;
    if (w->cap - w->n >= extra) return 1;
    size_t cap = w->cap ? w->cap : 256;
    while (cap - w->n < extra) {
        if (cap > SIZE_MAX / 2) { w->err = 1; return 0; }
        cap *= 2;
    }
    uint8_t *np = (uint8_t *)realloc(w->p, cap);
    if (!np) { w->err = 1; return 0; }
    w->p = np;
    w->cap = cap;
    return 1;
}
/* Nonzero fields are at most 40 bits. Only unary zero runs can be longer. */
static void qn_put(QnBW *w, uint64_t v, int n) {
    if (n <= 0 || w->err) return;
    if (v) w->acc |= (v & ((1ull << n) - 1)) << w->have;
    w->have += (unsigned)n;
    while (w->have >= 8) {
        if (!qn_grow(w, 1)) return;
        w->p[w->n++] = (uint8_t)w->acc;
        w->acc >>= 8;
        w->have -= 8;
    }
}
static int qn_get(QnBR *r, int n, uint32_t *out) {
    uint64_t byte, v = 0, mask;
    int shift, i;
    if (n < 0 || n > 32) return 0;
    if (n == 0) { *out = 0; return 1; }
    if (r->pos + (uint64_t)n > r->bits) {
        if (!r->code) r->code = QOI_NEXT_ERR_TRUNCATED;
        return 0;
    }
    byte = r->pos >> 3; shift = (int)(r->pos & 7u);
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
    if (byte + 8u <= (r->bits >> 3)) {
        memcpy(&v, r->d + byte, 8);
    } else
#endif
    {
        uint64_t avail = (r->bits >> 3) - byte;
        int need = (n + shift + 7) >> 3;
        if ((uint64_t)need > avail) need = (int)avail;
        for (i = 0; i < need; i++) v |= (uint64_t)r->d[byte + (uint64_t)i] << (8 * i);
    }
    mask = n == 32 ? 0xFFFFFFFFull : ((1ull << n) - 1ull);
    *out = (uint32_t)((v >> shift) & mask);
    r->pos += (uint64_t)n;
    return 1;
}


/* ---- shared sample transforms and color state (RGB24 / RGBA32) ---- */
static unsigned qn_width_val(unsigned m) {
    return m == 0 ? 0 : m < 4 ? 2 : m < 8 ? 3 : m < 16 ? 4 : m < 32 ? 5 : m < 64 ? 6 : m < 128 ? 7 : 8;
}
static const int qn_wtab[8] = {0, 2, 3, 4, 5, 6, 7, 8};
static unsigned qn_zz(unsigned d) { d &= 255u; return d < 128u ? d * 2u : 511u - d * 2u; }
static int qn_unzz(unsigned u) { return (u & 1u) ? -(int)((u >> 1) + 1u) : (int)(u >> 1); }

typedef struct { uint32_t color[64], prev, tab2[256]; uint8_t hint[64]; } QnState;
static uint32_t qn_pack(int ch, unsigned r, unsigned g, unsigned b, unsigned a) {
    return ch == 4 ? (r << 24) | (g << 16) | (b << 8) | a : (r << 16) | (g << 8) | b;
}
static unsigned qn_hash(unsigned r, unsigned g, unsigned b, unsigned a) {
    return (3u * r + 5u * g + 7u * b + 11u * a) & 63u;
}
static unsigned qn_slot(uint32_t v, int ch) {
    if (ch == 4) return qn_hash(v >> 24, (v >> 16) & 255u, (v >> 8) & 255u, v & 255u);
    return qn_hash((v >> 16) & 255u, (v >> 8) & 255u, v & 255u, 255u);
}
static void qn_init(QnState *s, int ch) {
    for (int i = 0; i < 64; i++) s->color[i] = ch == 4 ? 0u : 0xFFFFFFFFu;
    memset(s->hint, 0, sizeof s->hint);
    memset(s->tab2, 0, sizeof s->tab2);
    s->prev = ch == 4 ? 0x000000FFu : 0u;
}
static void qn_note(QnState *s, int ch, uint32_t v) {
    if (v == s->prev) return;
    if (ch == 4) {
        unsigned r = v >> 24, g = (v >> 16) & 255u, b = (v >> 8) & 255u, k = qn_hash(r, g, b, v & 255u);
        s->tab2[(v * 2654435761u) >> 24] = v;
        s->color[k] = v; s->hint[qn_hash(r, g, b, 0)] = (uint8_t)k;
    } else s->color[qn_slot(v, 3)] = v;
    s->prev = v;
}
/* Emit the codeword for a changed pixel and update color/prev/hint. */
static uint64_t qn_code(QnState *s, int ch, uint32_t v, unsigned *outbits) {
    unsigned r, g, b, a = 255u, k, bits = 8;
    uint32_t pv = s->prev;
    unsigned pr, pg, pb, pa = 255u;
    uint64_t code = 0;
    if (ch == 4) { r = v >> 24; g = (v >> 16) & 255u; b = (v >> 8) & 255u; a = v & 255u; }
    else { r = (v >> 16) & 255u; g = (v >> 8) & 255u; b = v & 255u; }
    if (ch == 4) { pr = pv >> 24; pg = (pv >> 16) & 255u; pb = (pv >> 8) & 255u; pa = pv & 255u; }
    else { pr = (pv >> 16) & 255u; pg = (pv >> 8) & 255u; pb = pv & 255u; }
    k = qn_hash(r, g, b, a);
    if (s->color[k] == v) code = k;
    else {
        int dr = (int)((r - pr) & 255u), dg = (int)((g - pg) & 255u), db = (int)((b - pb) & 255u), rd, bd;
        if (dr >= 128) dr -= 256;
        if (dg >= 128) dg -= 256;
        if (db >= 128) db -= 256;
        rd = (dr - dg) & 255; bd = (db - dg) & 255;
        if (rd >= 128) rd -= 256;
        if (bd >= 128) bd -= 256;
        if (ch == 4 && a != pa) {
            unsigned slot = s->hint[qn_hash(r, g, b, 0)];
            if ((s->color[slot] >> 8) == (v >> 8)) {
                code = (0xC0u | (slot & 31u)) | ((uint64_t)(slot >> 5) << 8) | ((uint64_t)a << 9);
                bits = 17;
            } else {
                code = 0xFFu | ((uint64_t)r << 8) | ((uint64_t)g << 16) | ((uint64_t)b << 24) | ((uint64_t)a << 32);
                bits = 40;
            }
        } else if (dr >= -2 && dr <= 1 && dg >= -2 && dg <= 1 && db >= -2 && db <= 1) {
            code = 0x40u | (unsigned)((dr + 2) << 4) | (unsigned)((dg + 2) << 2) | (unsigned)(db + 2);
        } else if (dg >= -32 && dg < 32 && rd >= -8 && rd < 8 && bd >= -8 && bd < 8) {
            code = (0x80u | (unsigned)(dg + 32)) | ((uint64_t)(((rd + 8) << 4) | (bd + 8)) << 8);
            bits = 16;
        } else {
            code = 0xFEu | ((uint64_t)r << 8) | ((uint64_t)g << 16) | ((uint64_t)b << 24);
            bits = 32;
        }
    }
    if (ch == 4) {
        unsigned i2 = (unsigned)((v * 2654435761u) >> 24);
        if (s->tab2[i2] == v && bits > 12u) {
            code = (0xE0u | (i2 & 15u)) | ((uint64_t)(i2 >> 4) << 8);
            bits = 12;
        }
    }
    qn_note(s, ch, v);
    *outbits = bits;
    return code;
}
/* Read one QOI pixel codeword (including the v2 17-bit color reference). */
static int qn_gpix(QnBR *br, int ch, QnState *s) {
    uint32_t b, t, pv = s->prev, v;
    unsigned pr, pg, pb, pa = 255u, r, g, bl, a;
    if (!qn_get(br, 8, &b)) return 0;
    if (ch == 4) { pr = pv >> 24; pg = (pv >> 16) & 255u; pb = (pv >> 8) & 255u; pa = pv & 255u; }
    else { pr = (pv >> 16) & 255u; pg = (pv >> 8) & 255u; pb = pv & 255u; }
    r = pr; g = pg; bl = pb; a = pa;
    switch (b >> 6) {
        case 0:
            v = s->color[b & 63u];
            if (ch == 3 && v == 0xFFFFFFFFu) { br->code = QOI_NEXT_ERR_GRAMMAR; return 0; }
            if (ch == 4) { r = v >> 24; g = (v >> 16) & 255u; bl = (v >> 8) & 255u; a = v & 255u; }
            else { r = (v >> 16) & 255u; g = (v >> 8) & 255u; bl = v & 255u; }
            break;
        case 1:
            r = (uint8_t)((int)pr + (int)((b >> 4) & 3u) - 2);
            g = (uint8_t)((int)pg + (int)((b >> 2) & 3u) - 2);
            bl = (uint8_t)((int)pb + (int)(b & 3u) - 2);
            break;
        case 2: {
            int dg;
            if (!qn_get(br, 8, &t)) return 0;
            dg = (int)(b & 63u) - 32;
            r = (uint8_t)((int)pr + dg + (int)((t >> 4) & 15u) - 8);
            g = (uint8_t)((int)pg + dg);
            bl = (uint8_t)((int)pb + dg + (int)(t & 15u) - 8);
            break;
        }
        default:
            if (b == 0xFEu || (ch == 4 && b == 0xFFu)) {
                if (!qn_get(br, 24, &t)) return 0;
                r = t & 255u;
                g = (t >> 8) & 255u;
                bl = t >> 16;
                if (b == 0xFFu) {
                    if (!qn_get(br, 8, &t)) return 0;
                    a = t;
                }
            } else if (ch == 4 && b >= 0xC0u && b <= 0xDFu) {
                uint32_t hi, da;
                if (!qn_get(br, 1, &hi)) return 0;
                if (!qn_get(br, 8, &da)) return 0;
                v = s->color[(b & 31u) | (hi << 5)];
                r = v >> 24; g = (v >> 16) & 255u; bl = (v >> 8) & 255u; a = da & 255u;
            } else if (ch == 4 && b >= 0xE0u && b <= 0xEFu) {
                uint32_t hi, idx;
                if (!qn_get(br, 4, &hi)) return 0;
                idx = (b & 15u) | (hi << 4);
                v = s->tab2[idx];
                if (idx != ((v * 2654435761u) >> 24)) { br->code = QOI_NEXT_ERR_GRAMMAR; return 0; }
                r = v >> 24; g = (v >> 16) & 255u; bl = (v >> 8) & 255u; a = v & 255u;
            } else { br->code = QOI_NEXT_ERR_GRAMMAR; return 0; }
    }
    /* QOI codewords assign color/prev unconditionally, even if v==prev. */
    v = qn_pack(ch, r, g, bl, a);
    if (ch == 4 && v != s->prev) s->tab2[(v * 2654435761u) >> 24] = v;
    s->color[qn_slot(v, ch)] = v;
    s->prev = v;
    return 1;
}

/* ---- RGB24 / RGBA32: eight-pixel four-mode groups ---- */
static unsigned qn_pop8(unsigned x) {
    x = x - ((x >> 1) & 0x55u);
    x = (x & 0x33u) + ((x >> 2) & 0x33u);
    return (x + (x >> 4)) & 15u;
}
/* Emit a GW record (0 prefix, 3-bit widths, z fields) in one bit-writer pass. */
static void qn_gw_put(QnBW *w, unsigned z[4][8], const int ww[4], int nc) {
    unsigned h, bits;
    uint64_t a, v;
    uint8_t *ptr;
    int j, k;
    if (w->err || !qn_grow(w, 48)) return;
    h = w->have + 1;
    a = w->acc;
    for (j = 0; j < nc; ++j) {
        a |= (uint64_t)(ww[j] ? (unsigned)ww[j] - 1u : 0u) << h;
        h += 3;
    }
    ptr = w->p + w->n;
    for (k = 0; k < 8; ++k) {
        v = 0; bits = 0;
        for (j = 0; j < nc; ++j) { v |= (uint64_t)z[j][k] << bits; bits += (unsigned)ww[j]; }
        if (bits) {
            if (h + bits > 64u) {
                unsigned adv = h >> 3;
                memcpy(ptr, &a, 8);
                ptr += adv;
                a >>= adv * 8u;
                h &= 7u;
            }
            a |= v << h;
            h += bits;
            if (h >= 56) {
                memcpy(ptr, &a, 8);
                ptr += 7;
                a >>= 56;
                h -= 56;
            }
        }
    }
    memcpy(ptr, &a, 8);
    w->n = (size_t)(ptr - w->p) + (h >> 3);
    w->acc = a >> (h & ~7u);
    w->have = h & 7u;
}
/* Alternative encoder policy. Decoder and wire format unchanged. */
static void qn_run_put(QnBW *w, int *run, int copy) {
    if (copy && *run <= 3) qn_put(w, 0x1FFu, 3 * *run);
    else if (*run) qn_put(w, 1u | ((uint32_t)(*run - 1) << 2), 10);
    *run = 0;
}
static int qn_rgb_put3(QnBW *w, const uint8_t *px, uint32_t width, uint32_t height) {
    const int ch = 3;
    QnState st;
    size_t row = (size_t)width * (size_t)ch;
    int nc = ch == 4 ? 4 : 3, hist = row <= 49152u;
    qn_init(&st, ch);
    for (uint32_t y = 0; y < height; y++) {
        const uint8_t *r = px + (size_t)y * row;
        unsigned lv[4] = {0, 0, 0, 0};
        uint32_t x = 0;
        int run = 0, copy = 0;
        for (; x + 8u <= width; x += 8u) {
            const uint8_t *group = r + (size_t)x * ch;
            int up = y && hist && !memcmp(group, group - row, 8u * ch);
            uint32_t first = qn_pack(ch,group[0],group[1],group[2],ch==4?group[3]:255u);
            int repeat = first == st.prev && !memcmp(group,group+ch,7u*ch);
            if (up || repeat) {
                const uint8_t *last = group + 7*ch;
                lv[0] = (last[0]-last[1])&255u; lv[1] = last[1]; lv[2] = (last[2]-last[1])&255u;
                if (ch==4) lv[3] = last[3];
                if (repeat) {
                    if (run==256) qn_run_put(w,&run,copy);
                    copy = ch==4 && up && (!run || copy);
                    run++;
                } else {
                    qn_run_put(w,&run,copy);
                    qn_put(w,7,3);
                    for(int i=0;i<8;i++) {
                        const uint8_t *p=group+i*ch;
                        qn_note(&st,ch,qn_pack(ch,p[0],p[1],p[2],ch==4?p[3]:255u));
                    }
                }
                continue;
            }
            unsigned z[4][8], a[4] = {0, 0, 0, 0}, qb[8], mask = 0;
            uint64_t qc[8];
            uint32_t pv0[8];
            for (int k = 0; k < 8; k++) {
                const uint8_t *p = r + (size_t)(x + (uint32_t)k) * (size_t)ch;
                unsigned rr = p[0], gg = p[1], bb = p[2], aa = ch == 4 ? p[3] : 255u, vv[4];
                vv[0] = (rr - gg) & 255u; vv[1] = gg; vv[2] = (bb - gg) & 255u; vv[3] = aa;
                for (int j = 0; j < nc; j++) {
                    z[j][k] = (uint8_t)qn_zz(vv[j] - lv[j]);
                    a[j] |= z[j][k]; lv[j] = vv[j];
                }
                pv0[k] = qn_pack(ch, rr, gg, bb, aa);
            }
            {
                uint32_t pv = st.prev;
                for (int k = 0; k < 8; k++) if (pv0[k] != pv) { mask |= 1u << k; pv = pv0[k]; }
            }

            qn_run_put(w, &run, copy);
            unsigned cg = ch == 4 ? 13u : 10u;
            int ww[4];
            for (int j = 0; j < nc; j++) { ww[j] = (int)qn_width_val(a[j]); cg += 8u * (unsigned)ww[j]; }
            if (cg <= 11u + 8u * qn_pop8(mask)) {
                for (int k = 0; k < 8; k++) qn_note(&st, ch, pv0[k]);
                qn_gw_put(w, z, ww, nc);
            } else {
                uint32_t maskCost = 11;
                for (int k = 0; k < 8; k++) if ((mask >> k) & 1u) {
                    qc[k] = qn_code(&st, ch, pv0[k], &qb[k]);
                    maskCost += qb[k];
                }
                if (cg <= maskCost) {
                    qn_gw_put(w, z, ww, nc);
                } else {
                    qn_put(w, 3, 3); qn_put(w, mask, 8);
                    for (int k = 0; k < 8; k++) if ((mask >> k) & 1u) qn_put(w, qc[k], (int)qb[k]);
                }
            }
        }
        qn_run_put(w, &run, copy);
        for (; x < width; x++) {
            const uint8_t *p = r + (size_t)x * (size_t)ch;
            uint32_t v = qn_pack(ch, p[0], p[1], p[2], ch == 4 ? p[3] : 255u);
            if (ch == 3) { qn_put(w, p[0], 8); qn_put(w, p[1], 8); qn_put(w, p[2], 8); qn_note(&st, 3, v); }
            else {
                unsigned nb;
                uint64_t code;
                if (v == st.prev) { qn_put(w, 1, 1); continue; }
                qn_put(w, 0, 1);
                code = qn_code(&st, 4, v, &nb);
                qn_put(w, code, (int)nb);
            }
        }
    }
    return !w->err;
}
/* Group prefixes 0, 10, 110, 111. Tails share the pixel output path. */
static int qn_rgb_put4(QnBW *w, const uint8_t *px, uint32_t width, uint32_t height) {
    const int ch = 4;
    QnState st;
    size_t row = (size_t)width * (size_t)ch;
    int nc = ch == 4 ? 4 : 3, hist = row <= 49152u;
    qn_init(&st, ch);
    for (uint32_t y = 0; y < height; y++) {
        const uint8_t *r = px + (size_t)y * row;
        unsigned lv[4] = {0, 0, 0, 0};
        uint32_t x = 0;
        int run = 0, copy = 0;
        for (; x + 8u <= width; x += 8u) {
            const uint8_t *group = r + (size_t)x * ch;
            int up = y && hist && !memcmp(group, group - row, 8u * ch);
            uint32_t first = qn_pack(ch,group[0],group[1],group[2],ch==4?group[3]:255u);
            int repeat = first == st.prev && !memcmp(group,group+ch,7u*ch);
            if (up || repeat) {
                const uint8_t *last = group + 7*ch;
                lv[0] = (last[0]-last[1])&255u; lv[1] = last[1]; lv[2] = (last[2]-last[1])&255u;
                if (ch==4) lv[3] = last[3];
                if (repeat) {
                    if (run==256) qn_run_put(w,&run,copy);
                    copy = ch==4 && up && (!run || copy);
                    run++;
                } else {
                    qn_run_put(w,&run,copy);
                    qn_put(w,7,3);
                    for(int i=0;i<8;i++) {
                        const uint8_t *p=group+i*ch;
                        qn_note(&st,ch,qn_pack(ch,p[0],p[1],p[2],ch==4?p[3]:255u));
                    }
                }
                continue;
            }
            unsigned z[4][8], a[4] = {0, 0, 0, 0}, qb[8], mask = 0;
            uint64_t qc[8];
            uint32_t pv0[8];
            for (int k = 0; k < 8; k++) {
                const uint8_t *p = r + (size_t)(x + (uint32_t)k) * (size_t)ch;
                unsigned rr = p[0], gg = p[1], bb = p[2], aa = ch == 4 ? p[3] : 255u, vv[4];
                vv[0] = (rr - gg) & 255u; vv[1] = gg; vv[2] = (bb - gg) & 255u; vv[3] = aa;
                for (int j = 0; j < nc; j++) {
                    z[j][k] = (uint8_t)qn_zz(vv[j] - lv[j]);
                    a[j] |= z[j][k]; lv[j] = vv[j];
                }
                pv0[k] = qn_pack(ch, rr, gg, bb, aa);
            }
            {
                uint32_t pv = st.prev;
                for (int k = 0; k < 8; k++) if (pv0[k] != pv) { mask |= 1u << k; pv = pv0[k]; }
            }

            qn_run_put(w, &run, copy);
            unsigned cg = ch == 4 ? 13u : 10u;
            int ww[4];
            for (int j = 0; j < nc; j++) { ww[j] = (int)qn_width_val(a[j]); cg += 8u * (unsigned)ww[j]; }
            if (cg <= 11u + 8u * qn_pop8(mask)) {
                for (int k = 0; k < 8; k++) qn_note(&st, ch, pv0[k]);
                qn_gw_put(w, z, ww, nc);
            } else {
                uint32_t maskCost = 11;
                for (int k = 0; k < 8; k++) if ((mask >> k) & 1u) {
                    qc[k] = qn_code(&st, ch, pv0[k], &qb[k]);
                    maskCost += qb[k];
                }
                if (cg <= maskCost) {
                    qn_gw_put(w, z, ww, nc);
                } else {
                    qn_put(w, 3, 3); qn_put(w, mask, 8);
                    for (int k = 0; k < 8; k++) if ((mask >> k) & 1u) qn_put(w, qc[k], (int)qb[k]);
                }
            }
        }
        qn_run_put(w, &run, copy);
        for (; x < width; x++) {
            const uint8_t *p = r + (size_t)x * (size_t)ch;
            uint32_t v = qn_pack(ch, p[0], p[1], p[2], ch == 4 ? p[3] : 255u);
            if (ch == 3) { qn_put(w, p[0], 8); qn_put(w, p[1], 8); qn_put(w, p[2], 8); qn_note(&st, 3, v); }
            else {
                unsigned nb;
                uint64_t code;
                if (v == st.prev) { qn_put(w, 1, 1); continue; }
                qn_put(w, 0, 1);
                code = qn_code(&st, 4, v, &nb);
                qn_put(w, code, (int)nb);
            }
        }
    }
    return !w->err;
}
/* Group prefixes 0, 10, 110, 111. Tails share the pixel output path. */
static int qn_rgb_put(QnBW *w, const uint8_t *px, uint32_t width, uint32_t height, int ch) {
    return ch==3 ? qn_rgb_put3(w, px, width, height) : qn_rgb_put4(w, px, width, height);
}
static int qn_rgb_get3(QnBR *br, uint8_t *out, uint32_t width, uint32_t height) {
    const int ch = 3;
    QnState st;
    size_t row = (size_t)width * ch;
    qn_init(&st, ch);
    for (uint32_t y = 0; y < height; y++) {
        uint8_t *p = out + (size_t)y * row;
        for (uint32_t left = width; left;) {
            enum { GW, RUN, MASK, COPY, TAIL };
            int mode = left < 8 ? TAIL : GW;
            uint32_t n = mode == TAIL ? 1u : 8u, bits, mask = 0;
            int widths[4] = {0};
            while (mode < COPY) {
                if (br->pos <= br->bits && br->bits - br->pos >= 16u) {
                    uint32_t pv = ((uint32_t)br->d[br->pos >> 3] | ((uint32_t)br->d[(br->pos >> 3) + 1u] << 8)) >> (br->pos & 7u);
                    if (!(pv & 1u)) { br->pos += 1u; break; }
                    if (!(pv & 2u)) { mode = RUN; br->pos += 2u; break; }
                    if (!(pv & 4u)) { mode = MASK; br->pos += 3u; break; }
                    mode = COPY; br->pos += 3u; break;
                }
                if (!qn_get(br, 1, &bits)) return 0;
                if (!bits) break;
                mode++;
            }
            if (mode == GW) {
                for (int j = 0; j < ch; j++) {
                    if (!qn_get(br, 3, &bits)) return 0;
                    widths[j] = qn_wtab[bits];
                }
            } else if (mode == RUN) {
                if (!qn_get(br, 8, &bits)) return 0;
                n = 8 * (bits + 1);
                if (n > left) { br->code = QOI_NEXT_ERR_RUN; return 0; }
            } else if (mode == MASK) {
                if (!qn_get(br, 8, &mask)) return 0;
            } else if (mode == COPY) {
                if (!y || row > 49152u) { br->code = QOI_NEXT_ERR_PREFIX; return 0; }
                memcpy(p, p - row, 8u * ch);
            } else if (ch == 4) {
                if (!qn_get(br, 1, &bits)) return 0;
                mask = !bits;
            } else {
                if (!qn_get(br, 24, &bits)) return 0;
                for (int j = 0; j < ch; j++) p[j] = (uint8_t)(bits >> (8 * j));
            }
            if (mode==RUN) {
                uint32_t bytes=n*ch;
                for(int j=0;j<ch;++j) p[j]=(uint8_t)(st.prev>>(8*(ch-j-1)));
                for(uint32_t done=ch;done<bytes;done*=2)
                    memcpy(p+done,p,bytes-done<done?bytes-done:done);
                p+=bytes; left-=n; continue;
            }
            if (mode == GW) {
                int total=widths[0]+widths[1]+widths[2]+widths[3];
                if (total && br->pos <= br->bits && br->bits - br->pos >= (uint64_t)total * 8u + 64u) {
                    uint64_t pos = br->pos, a = 0;
                    unsigned have = 0;
                    uint32_t msk = total == 32 ? 0xFFFFFFFFu : ((1u << total) - 1u);
                    for (uint32_t k = 0; k < n; k++, p += ch) {
                        if (have < (unsigned)total) {
                            unsigned sh = (unsigned)(pos & 7u);
                            memcpy(&a, br->d + (pos >> 3), 8);
                            a >>= sh;
                            have = 64u - sh;
                        }
                        bits = (uint32_t)a & msk;
                        a >>= total; have -= (unsigned)total; pos += (uint64_t)total;
                        int d[4] = {0};
                        for (int j = 0; j < ch; j++) { d[j] = qn_unzz(bits & ((1u << widths[j]) - 1u)); bits >>= widths[j]; }
                        d[0] += d[1]; d[2] += d[1];
                        for (int j = 0; j < ch; j++) p[j] = (uint8_t)(d[j] + (left == width && !k ? 0 : p[j - ch]));
                        qn_note(&st, ch, qn_pack(ch, p[0], p[1], p[2], ch == 4 ? p[3] : 255u));
                    }
                    br->pos = pos;
                    left -= n;
                    continue;
                }
            }
            for (uint32_t k = 0; k < n; k++, p += ch) {
                if (mode == GW) {
                    /* A linear change of coordinates commutes with modular addition. */
                    int d[4] = {0};
                    int total=widths[0]+widths[1]+widths[2]+widths[3];
                    if(!qn_get(br,total,&bits)) return 0;
                    for(int j=0;j<ch;j++) {
                        d[j]=qn_unzz(bits&((1u<<widths[j])-1u)); bits>>=widths[j];
                    }
                    d[0] += d[1];
                    d[2] += d[1];
                    for (int j = 0; j < ch; j++)
                        p[j] = (uint8_t)(d[j] + (left == width && !k ? 0 : p[j - ch]));
                } else if (mode == RUN || mode == MASK || (mode == TAIL && ch == 4)) {
                    if ((mask & 1u) && !qn_gpix(br, ch, &st)) return 0;
                    mask >>= 1;
                    for (int j = 0; j < ch; j++) p[j] = (uint8_t)(st.prev >> (8 * (ch - j - 1)));
                    continue;
                }
                qn_note(&st, ch, qn_pack(ch, p[0], p[1], p[2], ch == 4 ? p[3] : 255u));
            }
            left -= n;
        }
    }
    return 1;
}

static int qn_rgb_get4(QnBR *br, uint8_t *out, uint32_t width, uint32_t height) {
    const int ch = 4;
    QnState st;
    size_t row = (size_t)width * ch;
    qn_init(&st, ch);
    for (uint32_t y = 0; y < height; y++) {
        uint8_t *p = out + (size_t)y * row;
        for (uint32_t left = width; left;) {
            enum { GW, RUN, MASK, COPY, TAIL };
            int mode = left < 8 ? TAIL : GW;
            uint32_t n = mode == TAIL ? 1u : 8u, bits, mask = 0;
            int widths[4] = {0};
            while (mode < COPY) {
                if (br->pos <= br->bits && br->bits - br->pos >= 16u) {
                    uint32_t pv = ((uint32_t)br->d[br->pos >> 3] | ((uint32_t)br->d[(br->pos >> 3) + 1u] << 8)) >> (br->pos & 7u);
                    if (!(pv & 1u)) { br->pos += 1u; break; }
                    if (!(pv & 2u)) { mode = RUN; br->pos += 2u; break; }
                    if (!(pv & 4u)) { mode = MASK; br->pos += 3u; break; }
                    mode = COPY; br->pos += 3u; break;
                }
                if (!qn_get(br, 1, &bits)) return 0;
                if (!bits) break;
                mode++;
            }
            if (mode == GW) {
                for (int j = 0; j < ch; j++) {
                    if (!qn_get(br, 3, &bits)) return 0;
                    widths[j] = qn_wtab[bits];
                }
            } else if (mode == RUN) {
                if (!qn_get(br, 8, &bits)) return 0;
                n = 8 * (bits + 1);
                if (n > left) { br->code = QOI_NEXT_ERR_RUN; return 0; }
            } else if (mode == MASK) {
                if (!qn_get(br, 8, &mask)) return 0;
            } else if (mode == COPY) {
                if (!y || row > 49152u) { br->code = QOI_NEXT_ERR_PREFIX; return 0; }
                memcpy(p, p - row, 8u * ch);
            } else if (ch == 4) {
                if (!qn_get(br, 1, &bits)) return 0;
                mask = !bits;
            } else {
                if (!qn_get(br, 24, &bits)) return 0;
                for (int j = 0; j < ch; j++) p[j] = (uint8_t)(bits >> (8 * j));
            }
            if (mode==RUN) {
                uint32_t bytes=n*ch;
                for(int j=0;j<ch;++j) p[j]=(uint8_t)(st.prev>>(8*(ch-j-1)));
                for(uint32_t done=ch;done<bytes;done*=2)
                    memcpy(p+done,p,bytes-done<done?bytes-done:done);
                p+=bytes; left-=n; continue;
            }
            if (mode == GW) {
                int total=widths[0]+widths[1]+widths[2]+widths[3];
                if (total && br->pos <= br->bits && br->bits - br->pos >= (uint64_t)total * 8u + 64u) {
                    uint64_t pos = br->pos, a = 0;
                    unsigned have = 0;
                    uint32_t msk = total == 32 ? 0xFFFFFFFFu : ((1u << total) - 1u);
                    for (uint32_t k = 0; k < n; k++, p += ch) {
                        if (have < (unsigned)total) {
                            unsigned sh = (unsigned)(pos & 7u);
                            memcpy(&a, br->d + (pos >> 3), 8);
                            a >>= sh;
                            have = 64u - sh;
                        }
                        bits = (uint32_t)a & msk;
                        a >>= total; have -= (unsigned)total; pos += (uint64_t)total;
                        int d[4] = {0};
                        for (int j = 0; j < ch; j++) { d[j] = qn_unzz(bits & ((1u << widths[j]) - 1u)); bits >>= widths[j]; }
                        d[0] += d[1]; d[2] += d[1];
                        for (int j = 0; j < ch; j++) p[j] = (uint8_t)(d[j] + (left == width && !k ? 0 : p[j - ch]));
                        qn_note(&st, ch, qn_pack(ch, p[0], p[1], p[2], ch == 4 ? p[3] : 255u));
                    }
                    br->pos = pos;
                    left -= n;
                    continue;
                }
            }
            for (uint32_t k = 0; k < n; k++, p += ch) {
                if (mode == GW) {
                    /* A linear change of coordinates commutes with modular addition. */
                    int d[4] = {0};
                    int total=widths[0]+widths[1]+widths[2]+widths[3];
                    if(!qn_get(br,total,&bits)) return 0;
                    for(int j=0;j<ch;j++) {
                        d[j]=qn_unzz(bits&((1u<<widths[j])-1u)); bits>>=widths[j];
                    }
                    d[0] += d[1];
                    d[2] += d[1];
                    for (int j = 0; j < ch; j++)
                        p[j] = (uint8_t)(d[j] + (left == width && !k ? 0 : p[j - ch]));
                } else if (mode == RUN || mode == MASK || (mode == TAIL && ch == 4)) {
                    if ((mask & 1u) && !qn_gpix(br, ch, &st)) return 0;
                    mask >>= 1;
                    for (int j = 0; j < ch; j++) p[j] = (uint8_t)(st.prev >> (8 * (ch - j - 1)));
                    continue;
                }
                qn_note(&st, ch, qn_pack(ch, p[0], p[1], p[2], ch == 4 ? p[3] : 255u));
            }
            left -= n;
        }
    }
    return 1;
}

static int qn_rgb_get(QnBR *br, uint8_t *out, uint32_t width, uint32_t height, int ch) {
    return ch==3 ? qn_rgb_get3(br, out, width, height) : qn_rgb_get4(br, out, width, height);
}

/* ---- I420 / YUVA420P: one flags7 plane codec shared by Y, U, V and A ---- */
typedef struct { int tag, bits; unsigned nz; } QnPlan;
static const uint64_t qn_cost[256] = {
    0x0000000000000000ull,0x0200000000000001ull,0x0200000000001002ull,0x0200000000001003ull,
    0x0200000000802004ull,0x0200000000802005ull,0x0200000000803006ull,0x0200000000803007ull,
    0x0200000201004008ull,0x0200000201004009ull,0x020000020100500aull,0x020000020100500bull,
    0x020000020180600cull,0x020000020180600dull,0x020000020180700eull,0x020000020180700full,
    0x0200040402008010ull,0x0200040402008011ull,0x0200040402009012ull,0x0200040402009013ull,
    0x020004040280a014ull,0x020004040280a015ull,0x020004040280b016ull,0x020004040280b017ull,
    0x020004060300c018ull,0x020004060300c019ull,0x020004060300d01aull,0x020004060300d01bull,
    0x020004060380e01cull,0x020004060380e01dull,0x020004060380f01eull,0x020004060380f01full,
    0x0204080804010020ull,0x0204080804010021ull,0x0204080804011022ull,0x0204080804011023ull,
    0x0204080804812024ull,0x0204080804812025ull,0x0204080804813026ull,0x0204080804813027ull,
    0x0204080a05014028ull,0x0204080a05014029ull,0x0204080a0501502aull,0x0204080a0501502bull,
    0x0204080a0581602cull,0x0204080a0581602dull,0x0204080a0581702eull,0x0204080a0581702full,
    0x02040c0c06018030ull,0x02040c0c06018031ull,0x02040c0c06019032ull,0x02040c0c06019033ull,
    0x02040c0c0681a034ull,0x02040c0c0681a035ull,0x02040c0c0681b036ull,0x02040c0c0681b037ull,
    0x02040c0e0701c038ull,0x02040c0e0701c039ull,0x02040c0e0701d03aull,0x02040c0e0701d03bull,
    0x02040c0e0781e03cull,0x02040c0e0781e03dull,0x02040c0e0781f03eull,0x02040c0e0781f03full,
    0x0208101008020040ull,0x0208101008020041ull,0x0208101008021042ull,0x0208101008021043ull,
    0x0208101008822044ull,0x0208101008822045ull,0x0208101008823046ull,0x0208101008823047ull,
    0x0208101209024048ull,0x0208101209024049ull,0x020810120902504aull,0x020810120902504bull,
    0x020810120982604cull,0x020810120982604dull,0x020810120982704eull,0x020810120982704full,
    0x020814140a028050ull,0x020814140a028051ull,0x020814140a029052ull,0x020814140a029053ull,
    0x020814140a82a054ull,0x020814140a82a055ull,0x020814140a82b056ull,0x020814140a82b057ull,
    0x020814160b02c058ull,0x020814160b02c059ull,0x020814160b02d05aull,0x020814160b02d05bull,
    0x020814160b82e05cull,0x020814160b82e05dull,0x020814160b82f05eull,0x020814160b82f05full,
    0x020c18180c030060ull,0x020c18180c030061ull,0x020c18180c031062ull,0x020c18180c031063ull,
    0x020c18180c832064ull,0x020c18180c832065ull,0x020c18180c833066ull,0x020c18180c833067ull,
    0x020c181a0d034068ull,0x020c181a0d034069ull,0x020c181a0d03506aull,0x020c181a0d03506bull,
    0x020c181a0d83606cull,0x020c181a0d83606dull,0x020c181a0d83706eull,0x020c181a0d83706full,
    0x020c1c1c0e038070ull,0x020c1c1c0e038071ull,0x020c1c1c0e039072ull,0x020c1c1c0e039073ull,
    0x020c1c1c0e83a074ull,0x020c1c1c0e83a075ull,0x020c1c1c0e83b076ull,0x020c1c1c0e83b077ull,
    0x020c1c1e0f03c078ull,0x020c1c1e0f03c079ull,0x020c1c1e0f03d07aull,0x020c1c1e0f03d07bull,
    0x020c1c1e0f83e07cull,0x020c1c1e0f83e07dull,0x020c1c1e0f83f07eull,0x020c1c1e0f83f07full,
    0x0210202010040080ull,0x0210202010040081ull,0x0210202010041082ull,0x0210202010041083ull,
    0x0210202010842084ull,0x0210202010842085ull,0x0210202010843086ull,0x0210202010843087ull,
    0x0210202211044088ull,0x0210202211044089ull,0x021020221104508aull,0x021020221104508bull,
    0x021020221184608cull,0x021020221184608dull,0x021020221184708eull,0x021020221184708full,
    0x0210242412048090ull,0x0210242412048091ull,0x0210242412049092ull,0x0210242412049093ull,
    0x021024241284a094ull,0x021024241284a095ull,0x021024241284b096ull,0x021024241284b097ull,
    0x021024261304c098ull,0x021024261304c099ull,0x021024261304d09aull,0x021024261304d09bull,
    0x021024261384e09cull,0x021024261384e09dull,0x021024261384f09eull,0x021024261384f09full,
    0x02142828140500a0ull,0x02142828140500a1ull,0x02142828140510a2ull,0x02142828140510a3ull,
    0x02142828148520a4ull,0x02142828148520a5ull,0x02142828148530a6ull,0x02142828148530a7ull,
    0x0214282a150540a8ull,0x0214282a150540a9ull,0x0214282a150550aaull,0x0214282a150550abull,
    0x0214282a158560acull,0x0214282a158560adull,0x0214282a158570aeull,0x0214282a158570afull,
    0x02142c2c160580b0ull,0x02142c2c160580b1ull,0x02142c2c160590b2ull,0x02142c2c160590b3ull,
    0x02142c2c1685a0b4ull,0x02142c2c1685a0b5ull,0x02142c2c1685b0b6ull,0x02142c2c1685b0b7ull,
    0x02142c2e1705c0b8ull,0x02142c2e1705c0b9ull,0x02142c2e1705d0baull,0x02142c2e1705d0bbull,
    0x02142c2e1785e0bcull,0x02142c2e1785e0bdull,0x02142c2e1785f0beull,0x02142c2e1785f0bfull,
    0x02183030180600c0ull,0x02183030180600c1ull,0x02183030180610c2ull,0x02183030180610c3ull,
    0x02183030188620c4ull,0x02183030188620c5ull,0x02183030188630c6ull,0x02183030188630c7ull,
    0x02183032190640c8ull,0x02183032190640c9ull,0x02183032190650caull,0x02183032190650cbull,
    0x02183032198660ccull,0x02183032198660cdull,0x02183032198670ceull,0x02183032198670cfull,
    0x021834341a0680d0ull,0x021834341a0680d1ull,0x021834341a0690d2ull,0x021834341a0690d3ull,
    0x021834341a86a0d4ull,0x021834341a86a0d5ull,0x021834341a86b0d6ull,0x021834341a86b0d7ull,
    0x021834361b06c0d8ull,0x021834361b06c0d9ull,0x021834361b06d0daull,0x021834361b06d0dbull,
    0x021834361b86e0dcull,0x021834361b86e0ddull,0x021834361b86f0deull,0x021834361b86f0dfull,
    0x021c38381c0700e0ull,0x021c38381c0700e1ull,0x021c38381c0710e2ull,0x021c38381c0710e3ull,
    0x021c38381c8720e4ull,0x021c38381c8720e5ull,0x021c38381c8730e6ull,0x021c38381c8730e7ull,
    0x021c383a1d0740e8ull,0x021c383a1d0740e9ull,0x021c383a1d0750eaull,0x021c383a1d0750ebull,
    0x021c383a1d8760ecull,0x021c383a1d8760edull,0x021c383a1d8770eeull,0x021c383a1d8770efull,
    0x021c3c3c1e0780f0ull,0x021c3c3c1e0780f1ull,0x021c3c3c1e0790f2ull,0x021c3c3c1e0790f3ull,
    0x021c3c3c1e87a0f4ull,0x021c3c3c1e87a0f5ull,0x021c3c3c1e87b0f6ull,0x021c3c3c1e87b0f7ull,
    0x021c3c3e1f07c0f8ull,0x021c3c3e1f07c0f9ull,0x021c3c3e1f07d0faull,0x021c3c3e1f07d0fbull,
    0x021c3c3e1f87e0fcull,0x021c3c3e1f87e0fdull,0x021c3c3e1f87f0feull,0x021c3c3e1f87f0ffull
};
static QnPlan qn_plan(const uint8_t *u, int n) {
    uint64_t sums = 0;
    unsigned m = 0;
    int c14 = 0;
    for (int i = 0; i < n; ++i) {
        unsigned v = u[i];
        sums += qn_cost[v];
        m |= v;
        c14 += v < 4 ? (int)v + 1 : 12;
    }
    int w = (int)qn_width_val(m);
    int best = n*w, tag = w ? w-1 : 0, c;
    c = n*1 + (int)((sums >> 0) & 4095u);
    if (c < best) { best = c; tag = 8; }
    c = n*2 + (int)((sums >> 12) & 2047u);
    if (c < best) { best = c; tag = 9; }
    c = n*3 + (int)((sums >> 23) & 1023u);
    if (c < best) { best = c; tag = 10; }
    c = n*4 + (int)((sums >> 33) & 511u);
    if (c < best) { best = c; tag = 11; }
    c = n*5 + (int)((sums >> 42) & 255u);
    if (c < best) { best = c; tag = 12; }
    c = n*6 + (int)((sums >> 50) & 127u);
    if (c < best) { best = c; tag = 13; }

    if (c14 < best) { best = c14; tag = 14; }
    QnPlan p = {tag, best+4, (unsigned)(sums>>57)};
    return p;
}

static void qn_gh_put_orig(QnBW *w, const uint8_t *u, int n, QnPlan p) {
    int tag = p.tag;
    qn_put(w, (uint32_t)tag, 4);
    if (tag < 8) {
        int wv = qn_wtab[tag];
        if (wv) for (int i = 0; i < n; i++) qn_put(w, u[i], wv);
    } else if (tag < 14) {
        int k = tag - 8;
        for (int i = 0; i < n; i++) {
            unsigned v = u[i];
            qn_put(w, 0, (int)(v >> k)); qn_put(w, 1, 1);
            if (k) qn_put(w, v & ((1u << k) - 1u), k);
        }
    } else {
        for (int i = 0; i < n; i++) {
            unsigned v = u[i];
            if (v < 4) { qn_put(w, 0, (int)v); qn_put(w, 1, 1); }
            else { qn_put(w, 0, 4); qn_put(w, v, 8); }
        }
    }
}

static inline void qn_gh_put(QnBW *w, const uint8_t *u, int n, QnPlan p) {
    if (w->err || !qn_grow(w, 32)) return;
    unsigned h = w->have + 4;
    uint64_t a = w->acc | ((uint64_t)p.tag << w->have);
    uint8_t *ptr = w->p + w->n;
    if (p.tag < 8) {
        unsigned k = qn_wtab[p.tag];
        if (k) for (int i = 0; i < n; ++i) {
            a |= (uint64_t)u[i] << h;
            h += k;
            if (h >= 56) { memcpy(ptr,&a,8); ptr += 7; a >>= 56; h -= 56; }
        }
    } else {
        if (h >= 8) { *ptr++=(uint8_t)a; a>>=8; h-=8; }
        unsigned k = p.tag-8;
        for (int i = 0; i < n; ++i) {
            unsigned v = u[i], bits;
            uint64_t word;
            if (k == 6) {
                bits = v < 4 ? v+1 : 12;
                word = v < 4 ? 1u << v : v << 4;
            } else {
                unsigned q = v >> k;
                bits = q+1+k;
                if (bits>56) { qn_gh_put_orig(w,u,n,p); return; }
                word = (uint64_t)(1u | ((v & ((1u<<k)-1u))<<1)) << q;
            }
            a |= word << h;
            h += bits;
            memcpy(ptr,&a,8);
            ptr += h>>3;
            a >>= h&~7u;
            h &= 7u;
        }
    }
    memcpy(ptr,&a,8);
    w->n = (size_t)(ptr-w->p) + (h>>3);
    w->acc = a >> (h&~7u);
    w->have = h&7u;
}

static int qn_gh_get_orig(QnBR *br, int tag, int n, uint8_t *cur, const uint8_t *up, uint32_t x) {
    int prev;
    if (tag < 0 || tag > 14) { br->code = QOI_NEXT_ERR_GRAMMAR; return 0; }
    prev = up || x == 0 ? 0 : cur[x - 1];
    for (int i = 0; i < n; i++) {
        uint32_t u = 0, bit;
        if (tag < 8) {
            if (qn_wtab[tag] && !qn_get(br, qn_wtab[tag], &u)) return 0;
        } else if (tag < 14) {
            int k = tag - 8, q = 0;
            for (;;) { if (!qn_get(br, 1, &bit)) return 0; if (bit) break; if (++q > 255) { br->code = QOI_NEXT_ERR_BITS; return 0; } }
            if (k && !qn_get(br, k, &u)) return 0;
            u |= (uint32_t)q << k;
            if (u > 255u) { br->code = QOI_NEXT_ERR_BITS; return 0; }
        } else {
            int z = 0;
            while (z < 4) { if (!qn_get(br, 1, &bit)) return 0; if (bit) break; z++; }
            if (z < 4) u = (uint32_t)z;
            else {
                if (!qn_get(br, 8, &u)) return 0;
                if (u < 4u) { br->code = QOI_NEXT_ERR_GRAMMAR; return 0; }
            }
        }
        {
            int val = (up ? (int)up[x + (uint32_t)i] : prev) + qn_unzz(u);
            cur[x + (uint32_t)i] = (uint8_t)val;
            if (!up) prev = val;
        }
    }
    return 1;
}

static int qn_gh_get(QnBR *br, int tag, int n, uint8_t *cur, const uint8_t *up, uint32_t x) {
    if (tag < 0 || tag > 14 || br->bits - br->pos < 200)
        return qn_gh_get_orig(br,tag,n,cur,up,x);
    int prev = up || !x ? 0 : cur[x-1];
    uint64_t pos = br->pos;
    if (tag < 8) {
        unsigned k = (unsigned)qn_wtab[tag];
        if (!k) {
            for (int i = 0; i < n; ++i) {
                int val = up ? (int)up[x + (uint32_t)i] : prev;
                cur[x + (uint32_t)i] = (uint8_t)val;
                if (!up) prev = val;
            }
        } else {
            int i = 0;
            unsigned mask = (1u << k) - 1u;
            while (i < n) {
                uint64_t a;
                unsigned sh = (unsigned)(pos & 7u);
                memcpy(&a, br->d + (pos >> 3), 8);
                a >>= sh;
                int m = (int)((64u - sh) / k);
                if (m > n - i) m = n - i;
                for (int j = 0; j < m; ++j) {
                    unsigned v = (unsigned)a & mask; a >>= k;
                    int val = (up ? (int)up[x + (uint32_t)(i + j)] : prev) + qn_unzz(v);
                    cur[x + (uint32_t)(i + j)] = (uint8_t)val;
                    if (!up) prev = val;
                }
                pos += (uint64_t)m * k;
                i += m;
            }
        }
        br->pos = pos;
        return 1;
    }
    for (int i = 0; i < n; ++i) {
        uint64_t a;
        if (pos > br->bits-64) return qn_gh_get_orig(br,tag,n,cur,up,x);
        memcpy(&a,br->d+(pos>>3),8);
        a >>= pos&7;
        unsigned v;
        if (tag < 8) {
            unsigned k = qn_wtab[tag];
            v = (unsigned)a & ((1u<<k)-1);
            pos += k;
        } else if (tag == 14) {
            v = (unsigned)__builtin_ctzll(a|16u);
            if (v < 4) pos += v+1;
            else {
                v=(a>>4)&255u;
                if (v<4) return qn_gh_get_orig(br,tag,n,cur,up,x);
                pos+=12;
            }
        } else {
            unsigned k=tag-8;
            unsigned q=(unsigned)__builtin_ctzll(a|(1ull<<51));
            if (q>=51) return qn_gh_get_orig(br,tag,n,cur,up,x);
            v=(q<<k)|((unsigned)(a>>(q+1))&((1u<<k)-1));
            if(v>255) return qn_gh_get_orig(br,tag,n,cur,up,x);
            pos+=q+1+k;
        }
        int val=(up?up[x+i]:prev)+qn_unzz(v);
        cur[x+i]=(uint8_t)val;
        if(!up) prev=val;
    }
    br->pos=pos;
    return 1;
}

/* gap8: 9-bit (1111|1|1111) + 1-bit predictor (0 LEFT, 1 UP); then
 * gamma(g+1) per zero run and an 8-bit nonzero ZigZag residual when the block
 * does not end in zeros. All-zero full blocks never reach this candidate. */
static int qn_gamma_k(uint32_t n) {
    int k = 0;
    while ((1u << (k + 1)) <= n) k++;
    return k;
}
/* gamma(n): k=floor(log2 n) zero bits then n in k+1 bits MSB-first. */
static void qn_gamma_put(QnBW *w, uint32_t n) {
    int k = qn_gamma_k(n);
    qn_put(w, 0, k);
    for (int i = k; i >= 0; i--) qn_put(w, (n >> i) & 1u, 1);
}
static int qn_gamma_get(QnBR *br, uint32_t *out) {
    int k = 0;
    uint32_t bit, r = 0;
    for (;;) {
        if (!qn_get(br, 1, &bit)) return 0;
        if (bit) break;
        if (++k > 16) { br->code = QOI_NEXT_ERR_RUN; return 0; }
    }
    for (int i = 0; i < k; i++) {
        if (!qn_get(br, 1, &bit)) return 0;
        r = (r << 1) | bit;
    }
    *out = (1u << k) | r;
    return 1;
}
/* w == NULL measures the exact same sequence used for emission. */
static unsigned qn_gap(QnBW *w, const uint8_t *u, int n) {
    unsigned bits = 0;
    for (int i = 0; i < n;) {
        int start = i;
        while (i < n && !u[i]) i++;
        uint32_t g = (uint32_t)(i - start) + 1u;
        if (w) qn_gamma_put(w, g);
        bits += 2u * qn_gamma_k(g) + 1u;
        if (i == n) break;
        if (w) qn_put(w, u[i], 8);
        bits += 8;
        i++;
    }
    return bits;
}
static int qn_gap_get(QnBR *br, int n, uint8_t *cur, const uint8_t *up, uint32_t x, int pred_up) {
    int i = 0;
    unsigned pv = pred_up ? 0u : (x ? cur[x - 1u] : 0u);
    while (i < n) {
        uint32_t g, u;
        if (!qn_gamma_get(br, &g)) return 0;
        if (g - 1u > (uint32_t)(n - i)) { br->code = QOI_NEXT_ERR_RUN; return 0; }
        for (uint32_t j = 1; j < g; j++) {
            cur[x + (uint32_t)i + j - 1u] = pred_up ? up[x + (uint32_t)i + j - 1u] : (uint8_t)pv;
        }
        i += (int)(g - 1u);
        if (i == n) break;
        if (!qn_get(br, 8, &u)) return 0;
        if (u == 0u) { br->code = QOI_NEXT_ERR_GRAMMAR; return 0; }
        {
            unsigned p = pred_up ? up[x + (uint32_t)i] : pv;
            cur[x + (uint32_t)i] = (uint8_t)((int)p + qn_unzz(u));
            pv = cur[x + (uint32_t)i];
        }
        i++;
    }
    return 1;
}
static void qn_zero_run(QnBW *w, uint32_t *pending) {
    uint32_t p = *pending;
    while (p) {
        if (p >= 256u) { qn_put(w, 15, 4); qn_put(w, 0, 1); qn_put(w, 255, 8); p -= 256u; }
        else if (p >= 4u) { qn_put(w, 15, 4); qn_put(w, 0, 1); qn_put(w, p - 1u, 8); p = 0; }
        else { while (p) { qn_put(w, 0, 4); p--; } }
    }
    *pending = 0;
}
static void qn_block(QnBW *w, const uint8_t *cur, const uint8_t *up, uint32_t x, int n, const uint8_t *ul, int gap8) {
    QnPlan lp = qn_plan(ul, n), pu;
    uint8_t uu[16];
    unsigned gl = 0, gu = 0, best = (unsigned)lp.bits;
    int useup = 0, have_gl = 0, have_gu = 0, pred_up = 0;
    if (gap8) {
        QN_STAT(0); QN_STAT(1);
        if (10u + 9u * lp.nz < (unsigned)lp.bits) {
            gl = qn_gap(NULL, ul, n); have_gl = 1; QN_STAT(3);
        } else QN_STAT(2);
    }
    if (up) {
        if (!memcmp(cur + x, up + x, (size_t)n)) {
            pu.tag = 0; pu.bits = 4; pu.nz = 0;
            useup = 9 < lp.bits;
            best = (unsigned)(useup ? 9 : lp.bits);
            QN_STAT(4); QN_STAT(5);
        } else {
            for (int i = 0; i < n; i++) uu[i] = (uint8_t)qn_zz((unsigned)((int)cur[x + (uint32_t)i] - (int)up[x + (uint32_t)i]));
            pu = qn_plan(uu, n);
            useup = pu.bits + 5 < lp.bits;
            best = (unsigned)(useup ? pu.bits + 5 : lp.bits);
            if (gap8) {
                QN_STAT(4);
                if (10u + 9u * pu.nz < best) {
                    gu = qn_gap(NULL, uu, n); have_gu = 1; QN_STAT(6);
                    pred_up = have_gl ? (int)(gu < gl) : 1;
                } else QN_STAT(5);
            }
        }
    }
    if (gap8 && (have_gl || have_gu)) {
        unsigned gb = pred_up ? gu : gl;
        if (10u + gb < best) {
            QN_STAT(7);
            qn_put(w, 15, 4); qn_put(w, 1, 1); qn_put(w, 15, 4); qn_put(w, pred_up, 1);
            qn_gap(w, pred_up ? uu : ul, n);
            return;
        }
    }
    if (useup) {
        qn_put(w, 15, 4); qn_put(w, 1, 1);
        qn_gh_put(w, uu, n, pu);
        return;
    }
    qn_gh_put(w, ul, n, lp);
}

static void qn_row_put(QnBW *w, const uint8_t *cur, const uint8_t *up, uint32_t pw, int gap8) {
    uint32_t pending = 0, x = 0;
    while (x < pw) {
        uint32_t n = pw - x < 16u ? pw - x : 16u;
        uint8_t ul[16];
        unsigned ml = 0;
        int prev = x ? cur[x - 1] : 0;
        for (uint32_t j = 0; j < n; j++) {
            ul[j] = (uint8_t)qn_zz((unsigned)((int)cur[x + j] - prev));
            prev = cur[x + j]; ml |= ul[j];
        }
        if (n == 16u && ml == 0) { pending++; x += 16u; continue; }
        qn_zero_run(w, &pending);
        qn_block(w, cur, up, x, (int)n, ul, gap8);
        x += n;
    }
    qn_zero_run(w, &pending);
}
static int qn_row_get(QnBR *br, uint8_t *cur, const uint8_t *up, uint32_t pw, int gap8) {
    uint32_t x = 0;
    while (x < pw) {
        uint32_t n = pw - x < 16u ? pw - x : 16u, tag;
        if (!qn_get(br, 4, &tag)) return 0;
        if (tag == 15u) {
            uint32_t ext;
            if (!qn_get(br, 1, &ext)) return 0;
            if (ext == 0u) {
                uint32_t cm1, cnt, pv;
                if (n != 16u) { br->code = QOI_NEXT_ERR_RUN; return 0; }
                if (!qn_get(br, 8, &cm1)) return 0;
                cnt = cm1 + 1u;
                if (cnt > (pw - x) / 16u) { br->code = QOI_NEXT_ERR_RUN; return 0; }
                pv = x ? cur[x - 1] : 0;
                for (uint32_t i = 0; i < cnt; i++) { memset(cur + x, (int)pv, 16); x += 16u; }
                continue;
            }
            {
                uint32_t bt, pred;
                if (!qn_get(br, 4, &bt)) return 0;
                if (bt == 15u) {
                    if (!gap8) { br->code = QOI_NEXT_ERR_GRAMMAR; return 0; }
                    if (!qn_get(br, 1, &pred)) return 0;
                    if (pred && !up) { br->code = QOI_NEXT_ERR_PREFIX; return 0; }
                    if (!qn_gap_get(br, (int)n, cur, up, x, pred != 0u)) return 0;
                } else {
                    if (!up) { br->code = QOI_NEXT_ERR_PREFIX; return 0; }
                    if (!qn_gh_get(br, (int)bt, (int)n, cur, up, x)) return 0;
                }
            }
        } else if (!qn_gh_get(br, (int)tag, (int)n, cur, 0, x)) return 0;
        x += n;
    }
    return 1;
}
/* ---- YUVA420P ROWRUN+gap8 (SYNTAX=2, layoutflags 0x15): row envelope ---- */
static int qn_all_same(const uint8_t *p, uint32_t n) {
    uint64_t w = 0x0101010101010101ull * (uint64_t)p[0];
    uint32_t i = 1;
    while (i + 8u <= n) {
        uint64_t v;
        memcpy(&v, p + i, 8);
        if (v != w) return 0;
        i += 8u;
    }
    while (i < n) { if (p[i] != p[0]) return 0; i++; }
    return 1;
}
static void qn_rowrun_flush(QnBW *w, uint32_t kind, uint32_t v, uint32_t n) {
    if (!n) return;
    qn_put(w, kind == 2 ? 3u : 1u, 2);
    if (kind == 2) qn_put(w, v, 8);
    qn_gamma_put(w, n);
}
static int qn_yuv_put(QnBW *w, const uint8_t *px, uint32_t width, uint32_t height, const QnFmt *f) {
    int np = f->alpha ? 4 : 3, rowrun = f->rowrun;
    uint32_t cw = (width + f->sx - 1u) / f->sx, chh = (height + f->sy - 1u) / f->sy;
    uint32_t tw[4] = {width, cw, cw, width}, th[4] = {height, chh, chh, height};
    size_t off = 0;
    for (int c = 0; c < np; c++) {
        uint32_t pw = tw[c], ph = th[c], rkind = 0, rv = 0, rn = 0;
        for (uint32_t y = 0; y < ph; y++) {
            const uint8_t *cur = px + off + (size_t)y * pw;
            const uint8_t *up = y ? cur - pw : 0;
            uint32_t kind = 0, v = 0;
            if (!rowrun) {
                int same = y && memcmp(cur, up, pw) == 0;
                if (y) qn_put(w, (uint32_t)same, 1);
                if (same) continue;
            } else {
                if (qn_all_same(cur, pw)) { kind = 2; v = cur[0]; }
                else if (up && memcmp(cur, up, pw) == 0) kind = 1;
                if (kind && kind == rkind && (kind == 1 || v == rv)) { rn++; continue; }
                qn_rowrun_flush(w, rkind, rv, rn);
                rn = 0;
                if (kind) { rkind = kind; rv = v; rn = 1; continue; }
                qn_put(w, 0, 1);
            }
            qn_row_put(w, cur, up, pw, rowrun);
        }
        if (rowrun) qn_rowrun_flush(w, rkind, rv, rn);
        off += (size_t)pw * (size_t)ph;
    }
    return !w->err;
}
static int qn_yuv_get(QnBR *br, uint8_t *out, uint32_t width, uint32_t height, const QnFmt *f) {
    int np = f->alpha ? 4 : 3, rowrun = f->rowrun;
    uint32_t cw = (width + f->sx - 1u) / f->sx, chh = (height + f->sy - 1u) / f->sy;
    uint32_t tw[4] = {width, cw, cw, width}, th[4] = {height, chh, chh, height};
    size_t off = 0;
    for (int c = 0; c < np; c++) {
        uint32_t pw = tw[c], ph = th[c], y = 0;
        while (y < ph) {
            uint8_t *cur = out + off + (size_t)y * pw;
            const uint8_t *up = y ? cur - pw : 0;
            uint32_t p, n, v;
            if (!rowrun) {
                if (y) {
                    if (!qn_get(br, 1, &p)) return 0;
                    if (p) { memcpy(cur, up, pw); y++; continue; }
                }
            } else {
                if (!qn_get(br, 1, &p)) return 0;
                if (p == 0) {
                    if (!qn_row_get(br, cur, up, pw, rowrun)) return 0;
                    y++; continue;
                }
                if (!qn_get(br, 1, &p)) return 0;
                if (p == 0) {
                    if (y == 0) { br->code = QOI_NEXT_ERR_PREFIX; return 0; }
                    if (!qn_gamma_get(br, &n)) return 0;
                    if (n > ph - y) { br->code = QOI_NEXT_ERR_RUN; return 0; }
                    for (uint32_t i = 0; i < n; i++) memcpy(out + off + (size_t)(y + i) * pw, up, pw);
                    y += n; continue;
                }
                if (!qn_get(br, 8, &v) || !qn_gamma_get(br, &n)) return 0;
                if (n > ph - y) { br->code = QOI_NEXT_ERR_RUN; return 0; }
                for (uint32_t i = 0; i < n; i++) memset(out + off + (size_t)(y + i) * pw, (int)v, pw);
                y += n; continue;
            }
            if (!qn_row_get(br, cur, up, pw, rowrun)) return 0;
            y++;
        }
        off += (size_t)pw * (size_t)ph;
    }
    return 1;
}


/* ---- QNC2 container: header, ULEB128, CRC tail, public API ---- */
static const char qn_old_magic[7][5] = {"QNC1", "QNRG", "QNRY", "QNY8", "QNY9", "QNA9", "QNXT"};
static int qn_raw_size(uint32_t fmt, uint32_t w, uint32_t h, uint64_t *out) {
    const QnFmt *f = &qn_fmts[fmt];
    uint64_t cw = ((uint64_t)w + f->sx - 1u) / f->sx, chh = ((uint64_t)h + f->sy - 1u) / f->sy, raw;
    if (fmt < 2u) raw = (uint64_t)w * h * (f->alpha ? 4u : 3u);
    else raw = (uint64_t)w * h + 2u * cw * chh + (f->alpha ? (uint64_t)w * h : 0u);
    if (raw > 0xFFFFFFFFull || raw > (uint64_t)(size_t)-1) return 0;
    *out = raw;
    return 1;
}
static void qn_leb_put(QnBW *w, uint32_t v) {
    do {
        qn_put(w, (v & 127u) | (v >= 128u ? 128u : 0u), 8);
        v >>= 7;
    } while (v);
}
static int qn_leb_get(const uint8_t *s, size_t n, size_t *pos, uint32_t *out) {
    uint32_t v = 0;
    for (int i = 0; i < 3; i++) {
        uint8_t b;
        if (*pos >= n) return QOI_NEXT_ERR_TRUNCATED;
        b = s[(*pos)++];
        v |= (uint32_t)(b & 127u) << (7 * i);
        if (!(b & 128u)) {
            if (i > 0 && b == 0) return QOI_NEXT_ERR_GRAMMAR;
            if (v == 0u) return QOI_NEXT_ERR_DIMENSIONS;
            if (v > 65536u) return QOI_NEXT_ERR_LIMIT;
            *out = v;
            return QOI_NEXT_OK;
        }
    }
    return QOI_NEXT_ERR_LIMIT;
}
int qoi_next_parse_header(const uint8_t *stream, size_t size, qoi_next_header *h) {
    uint32_t w, hh, fmt;
    size_t pos = 5;
    uint64_t raw;
    int r;
    if (!stream || !h) return QOI_NEXT_ERR_ARG;
    if (size < 4u) return QOI_NEXT_ERR_TRUNCATED;
    if (memcmp(stream, "QNC2", 4) != 0) {
        for (int i = 0; i < 7; i++) if (memcmp(stream, qn_old_magic[i], 4) == 0) return QOI_NEXT_ERR_LEGACY;
        return QOI_NEXT_ERR_MAGIC;
    }
    if (size < 5u) return QOI_NEXT_ERR_TRUNCATED;
    for (fmt = 0; fmt < 8u; fmt++) if (qn_fmts[fmt].flags == stream[4]) break;
    if (fmt == 8u) return QOI_NEXT_ERR_FLAGS;
    r = qn_leb_get(stream, size, &pos, &w);
    if (r != QOI_NEXT_OK) return r;
    r = qn_leb_get(stream, size, &pos, &hh);
    if (r != QOI_NEXT_OK) return r;
    if (!qn_raw_size(fmt, w, hh, &raw)) return QOI_NEXT_ERR_LIMIT;
    h->width = w; h->height = hh; h->format = fmt; h->flags = qn_fmts[fmt].rowrun ? QOI_NEXT_ROW_RUN : 0u; h->header_size = pos;
    return QOI_NEXT_OK;
}
int qoi_next_encode(const void *pixels, const qoi_next_desc *d, uint8_t **out_stream, size_t *out_size) {
    QnBW w = {0};
    int ok;
    uint64_t raw;
    if (!pixels || !d || !out_stream || !out_size) return QOI_NEXT_ERR_ARG;
    if (d->width == 0 || d->height == 0) return QOI_NEXT_ERR_DIMENSIONS;
    if (d->width > 65536u || d->height > 65536u) return QOI_NEXT_ERR_LIMIT;
    if (d->format >= 8u) return QOI_NEXT_ERR_FLAGS;
    if (d->flags != (qn_fmts[d->format].rowrun ? QOI_NEXT_ROW_RUN : 0u)) return QOI_NEXT_ERR_FLAGS;
    if (!qn_raw_size(d->format, d->width, d->height, &raw)) return QOI_NEXT_ERR_LIMIT;
    if (!qn_grow(&w, 5)) goto bad;
    memcpy(w.p, "QNC2", 4);
    w.p[4] = qn_fmts[d->format].flags;
    w.n = 5;
    qn_leb_put(&w, d->width);
    qn_leb_put(&w, d->height);
    if (w.err) goto bad;
    if (d->format == QOI_NEXT_RGB || d->format == QOI_NEXT_RGBA)
        ok = qn_rgb_put(&w, (const uint8_t *)pixels, d->width, d->height, d->format == QOI_NEXT_RGBA ? 4 : 3);
    else
        ok = qn_yuv_put(&w, (const uint8_t *)pixels, d->width, d->height, &qn_fmts[d->format]);
    if (w.have) qn_put(&w, 0, 8 - (int)w.have);
    if (!ok || w.err) goto bad;
    if (!qn_grow(&w, 4)) goto bad;
    qn_wr32(w.p + w.n, qn_crc32(w.p, w.n));
    w.n += 4;
    *out_stream = w.p; *out_size = w.n;
    return QOI_NEXT_OK;
bad:
    free(w.p);
    return QOI_NEXT_ERR_CAPACITY;
}
int qoi_next_decode(const uint8_t *stream, size_t size, qoi_next_desc *d, uint32_t out_format, void **out_pixels) {
    qoi_next_header h;
    QnBR br;
    uint8_t *out;
    uint64_t raw, payload_bytes, need;
    int r, ok;
    if (!stream || !d || !out_pixels) return QOI_NEXT_ERR_ARG;
    memset(d, 0, sizeof *d); *out_pixels = 0;
    r = qoi_next_parse_header(stream, size, &h);
    if (r != QOI_NEXT_OK) return r;
    if (out_format != QOI_NEXT_KEEP && out_format != h.format) return QOI_NEXT_ERR_ARG;
    if (size < h.header_size + 4u) return QOI_NEXT_ERR_TRUNCATED;
    payload_bytes = (uint64_t)(size - h.header_size - 4u);
    if (payload_bytes == 0 || payload_bytes > 0x1FFFFFFFFFFFFFFFull) return QOI_NEXT_ERR_LIMIT;
    if (!qn_raw_size(h.format, h.width, h.height, &raw)) return QOI_NEXT_ERR_LIMIT;
    out = (uint8_t *)malloc((size_t)raw ? (size_t)raw : 1u);
    if (!out) return QOI_NEXT_ERR_CAPACITY;
    br.d = stream + h.header_size; br.bits = payload_bytes * 8u; br.pos = 0; br.code = 0;
    if (h.format == QOI_NEXT_RGB || h.format == QOI_NEXT_RGBA)
        ok = qn_rgb_get(&br, out, h.width, h.height, h.format == QOI_NEXT_RGBA ? 4 : 3);
    else
        ok = qn_yuv_get(&br, out, h.width, h.height, &qn_fmts[h.format]);
    if (!ok) { free(out); return br.code ? br.code : QOI_NEXT_ERR_BITS; }
    need = (br.pos + 7u) / 8u;
    if (need != payload_bytes) { free(out); return need < payload_bytes ? QOI_NEXT_ERR_TRAILING : QOI_NEXT_ERR_TRUNCATED; }
    if ((br.pos & 7u) != 0u && (stream[h.header_size + (size_t)payload_bytes - 1u] >> (br.pos & 7u)) != 0u) {
        free(out); return QOI_NEXT_ERR_PADDING;
    }
    if (qn_crc32(stream, size - 4u) != qn_rd32(stream + size - 4u)) { free(out); return QOI_NEXT_ERR_CRC; }
    d->width = h.width; d->height = h.height; d->format = h.format; d->colorspace = 0; d->flags = h.flags;
    *out_pixels = out;
    return QOI_NEXT_OK;
}
#endif /* QOI_NEXT_IMPLEMENTATION */
