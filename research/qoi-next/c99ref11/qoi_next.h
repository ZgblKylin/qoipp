/* qoi_next.h - QOI Next round-11 formal C99 reference core.
 * Formal container QNC2: magic "QNC2", 1-byte layoutflags, ULEB128 width and
 * height (1..65536), LSB-first payload, 4-byte CRC-32/ISO-HDLC tail over
 * [0,total-4). layoutflags: bits0..1 base layout (0 packed RGB, 1 planar
 * I420), bit2 ALPHA, bits3..5 SYNTAX (0 = this baseline), bits6..7 zero.
 *   RGB24    -> 0x00   RGBA32 -> 0x24   I420 -> 0x01   YUVA420P -> 0x15
 * YUVA420P has one form, SYNTAX=2 ROWRUN+gap8 (layoutflags 0x15), selected by
 * desc.flags=QOI_NEXT_ROW_RUN: Y,U,V,A planes; row envelope 0=CODED_ROW,
 * 10=REPEAT_RUN+gamma(n), 11=CONST_RUN+value+gamma(n); gap8 block extension.
 * I420 keeps flags7: y>0 COPY_ROW bit, shared GH/Rice blocks, zero RUN, LEFT/UP;
 * no ROW RUN/gap8. Old 0x04/0x05/0x0D are not formal entries (ERR_FLAGS).
 * Payloads: RGB24 = RGB8 four-mode groups; RGBA32 = RGBA10 plus a zeroed
 * 256-slot secondary table (12-bit direct reference, first byte 0xE0..0xEF);
 * its 64-entry color table, 64-byte hint and 17-bit single-probe references
 * are kept; A full resolution after V.
 * Experimental QNRG/QNY9/QNA9/QNC1 streams are rejected (tool layer migrates).
 * Whole-image in-memory API only: no streaming feed, fixed history or heap-free mode.
 * No performance/SIMD/CUDA claims; formal core accepts only the four flags above. */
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
    QOI_NEXT_ERR_FLAGS, QOI_NEXT_ERR_UNSUPPORTED, QOI_NEXT_ERR_GRAMMAR,
    QOI_NEXT_ERR_LIMIT, QOI_NEXT_ERR_DIMENSIONS, QOI_NEXT_ERR_TRUNCATED,
    QOI_NEXT_ERR_TRAILING, QOI_NEXT_ERR_PADDING, QOI_NEXT_ERR_CRC,
    QOI_NEXT_ERR_BITS, QOI_NEXT_ERR_PREFIX, QOI_NEXT_ERR_RUN, QOI_NEXT_ERR_CAPACITY
};
#define QOI_NEXT_KEEP 0xFFFFFFFFu
#define QOI_NEXT_ROW_RUN 1u  /* desc.flags: encode YUVA420P as QNC2 0x0D */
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

typedef struct { uint8_t *p; size_t n, cap; uint64_t acc, bits; unsigned have; int err; } QnBW;
typedef struct { const uint8_t *d; uint64_t bits, pos; int code; } QnBR;

static uint32_t qn_rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static void qn_wr32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}
static uint32_t qn_crc32(const uint8_t *p, size_t n) {
    uint32_t c = 0xFFFFFFFFu;
    while (n--) {
        c ^= *p++;
        for (int k = 0; k < 8; k++) c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
    }
    return c ^ 0xFFFFFFFFu;
}

static int qn_grow(QnBW *w, size_t extra) {
    if (w->err) return 0;
    if (w->cap - w->n >= extra) return 1;
    {
        size_t cap = w->cap ? w->cap : 256;
        uint8_t *np;
        while (cap - w->n < extra) cap *= 2;
        np = (uint8_t *)realloc(w->p, cap);
        if (!np) { w->err = 1; return 0; }
        w->p = np; w->cap = cap;
    }
    return 1;
}
static int qn_raw(QnBW *w, const uint8_t *p, size_t n) {
    if (!qn_grow(w, n)) return 0;
    memcpy(w->p + w->n, p, n);
    w->n += n;
    return 1;
}
static void qn_put(QnBW *w, uint32_t v, int n) {
    uint64_t mask;
    if (n <= 0 || w->err) return;
    mask = n >= 32 ? 0xFFFFFFFFull : ((1ull << n) - 1ull);
    w->acc |= (((uint64_t)v) & mask) << w->have;
    w->have += (unsigned)n;
    w->bits += (uint64_t)n;
    while (w->have >= 8) {
        if (!qn_grow(w, 1)) return;
        w->p[w->n++] = (uint8_t)w->acc;
        w->acc >>= 8;
        w->have -= 8;
    }
}
static void qn_put_zero(QnBW *w, int n) {
    while (n >= 32) { qn_put(w, 0, 32); n -= 32; }
    if (n > 0) qn_put(w, 0, n);
}
static void qn_putv(QnBW *w, uint64_t v, int n) {
    while (n > 32) { qn_put(w, (uint32_t)v, 32); v >>= 32; n -= 32; }
    qn_put(w, (uint32_t)v, n);
}
static int qn_finish(QnBW *w) {
    if (w->err) return 0;
    if (w->have > 0) {
        if (!qn_grow(w, 1)) return 0;
        w->p[w->n++] = (uint8_t)w->acc;
        w->acc = 0; w->have = 0;
    }
    return 1;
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
    for (i = 0; i < 5; i++) {
        if (byte + (uint64_t)i >= (r->bits >> 3)) break;
        v |= (uint64_t)r->d[byte + (uint64_t)i] << (8 * i);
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
static int qn_gpix(QnBR *br, int ch, QnState *s, uint8_t *px) {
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
            if (b == 0xFEu) {
                if (!qn_get(br, 8, &t)) return 0;
                r = (uint8_t)t;
                if (!qn_get(br, 8, &t)) return 0;
                g = (uint8_t)t;
                if (!qn_get(br, 8, &t)) return 0;
                bl = (uint8_t)t;
            } else if (ch == 4 && b == 0xFFu) {
                if (!qn_get(br, 8, &t)) return 0;
                r = (uint8_t)t;
                if (!qn_get(br, 8, &t)) return 0;
                g = (uint8_t)t;
                if (!qn_get(br, 8, &t)) return 0;
                bl = (uint8_t)t;
                if (!qn_get(br, 8, &t)) return 0;
                a = (uint8_t)t;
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
    px[0] = (uint8_t)r; px[1] = (uint8_t)g; px[2] = (uint8_t)bl; if (ch == 4) px[3] = (uint8_t)a;
    return 1;
}

/* ---- RGB24 / RGBA32: eight-pixel four-mode groups ---- */
static void qn_run_put(QnBW *w, int *run) {
    if (*run) { qn_put(w, 1, 2); qn_put(w, (uint32_t)(*run - 1), 8); *run = 0; }
}
static int qn_rgb_put(QnBW *w, const uint8_t *px, uint32_t width, uint32_t height, int ch) {
    QnState st;
    size_t row = (size_t)width * (size_t)ch;
    int nc = ch == 4 ? 4 : 3, hist = row <= 49152u;
    qn_init(&st, ch);
    for (uint32_t y = 0; y < height; y++) {
        const uint8_t *r = px + (size_t)y * row;
        unsigned lv[4] = {0, 0, 0, 0};
        uint32_t x = 0;
        int run = 0;
        for (; x + 8u <= width; x += 8u) {
            unsigned z[4][8], a[4] = {0, 0, 0, 0}, qb[8], mask = 0;
            uint64_t qc[8];
            uint32_t pxbits = 0;
            int changes = 0;
            for (int k = 0; k < 8; k++) {
                const uint8_t *p = r + (size_t)(x + (uint32_t)k) * (size_t)ch;
                unsigned rr = p[0], gg = p[1], bb = p[2], aa = ch == 4 ? p[3] : 255u, vv[4];
                uint32_t v;
                vv[0] = (rr - gg) & 255u; vv[1] = gg; vv[2] = (bb - gg) & 255u; vv[3] = aa;
                for (int j = 0; j < nc; j++) {
                    z[j][k] = (uint8_t)qn_zz(vv[j] - lv[j]);
                    a[j] |= z[j][k]; lv[j] = vv[j];
                }
                v = qn_pack(ch, rr, gg, bb, aa);
                if (v == st.prev) continue;
                mask |= 1u << k; changes++;
                qc[k] = qn_code(&st, ch, v, &qb[k]);
                pxbits += qb[k];
            }
            if (changes == 0) { if (run == 256) qn_run_put(w, &run); run++; continue; }
            qn_run_put(w, &run);
            {
                int up = y > 0 && hist && memcmp(r + (size_t)x * (size_t)ch,
                           px + (size_t)(y - 1) * row + (size_t)x * (size_t)ch, (size_t)8 * (size_t)ch) == 0;
                unsigned cg = ch == 4 ? 13u : 10u;
                int ww[4];
                for (int j = 0; j < nc; j++) { ww[j] = (int)qn_width_val(a[j]); cg += 8u * (unsigned)ww[j]; }
                if (up) qn_put(w, 7, 3);
                else if (cg <= 11u + pxbits) {
                    qn_put(w, 0, 1);
                    for (int j = 0; j < nc; j++) qn_put(w, (uint32_t)(ww[j] ? ww[j] - 1 : 0), 3);
                    for (int k = 0; k < 8; k++) for (int j = 0; j < nc; j++) if (ww[j]) qn_put(w, z[j][k], ww[j]);
                } else {
                    qn_put(w, 3, 3); qn_put(w, mask, 8);
                    for (int k = 0; k < 8; k++) if ((mask >> k) & 1u) qn_putv(w, qc[k], (int)qb[k]);
                }
            }
        }
        qn_run_put(w, &run);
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
                qn_putv(w, code, (int)nb);
            }
        }
    }
    return !w->err;
}
static int qn_rgb_get(QnBR *br, uint8_t *out, uint32_t width, uint32_t height, int ch) {
    QnState st;
    size_t row = (size_t)width * (size_t)ch;
    int nc = ch == 4 ? 4 : 3, hist = row <= 49152u;
    qn_init(&st, ch);
    for (uint32_t y = 0; y < height; y++) {
        uint8_t *ro = out + (size_t)y * row;
        unsigned lv[4] = {0, 0, 0, 0};
        uint32_t x = 0;
        while (x + 8u <= width) {
            uint32_t b0;
            if (!qn_get(br, 1, &b0)) return 0;
            if (b0 == 0u) {
                uint32_t cw[4], zz;
                int ww[4];
                unsigned z[4][8];
                for (int j = 0; j < nc; j++) {
                    if (!qn_get(br, 3, &cw[j])) return 0;
                    ww[j] = cw[j] ? (int)cw[j] + 1 : 0;
                }
                for (int k = 0; k < 8; k++) for (int j = 0; j < nc; j++) {
                    zz = 0;
                    if (ww[j] && !qn_get(br, ww[j], &zz)) return 0;
                    z[j][k] = (uint8_t)zz;
                }
                for (int k = 0; k < 8; k++) {
                    uint8_t *p = ro + (size_t)(x + (uint32_t)k) * (size_t)ch;
                    unsigned tv[4];
                    for (int j = 0; j < nc; j++) tv[j] = (lv[j] + (unsigned)qn_unzz(z[j][k])) & 255u;
                    p[0] = (uint8_t)(tv[0] + tv[1]); p[1] = (uint8_t)tv[1]; p[2] = (uint8_t)(tv[2] + tv[1]);
                    if (ch == 4) p[3] = (uint8_t)tv[3];
                    for (int j = 0; j < nc; j++) lv[j] = tv[j];
                    qn_note(&st, ch, qn_pack(ch, p[0], p[1], p[2], ch == 4 ? p[3] : 255u));
                }
                x += 8u;
            } else {
                uint32_t b1;
                if (!qn_get(br, 1, &b1)) return 0;
                if (b1 == 0u) {
                    uint32_t cm1, cnt;
                    if (!qn_get(br, 8, &cm1)) return 0;
                    cnt = cm1 + 1u;
                    if (cnt > width / 8u - x / 8u) { br->code = QOI_NEXT_ERR_RUN; return 0; }
                    for (uint32_t i = 0; i < cnt; i++) {
                        for (uint32_t k = 0; k < 8u; k++) {
                            uint8_t *p = ro + (size_t)(x + k) * (size_t)ch;
                            for (int j = 0; j < ch; j++) p[j] = (uint8_t)(st.prev >> (8 * (ch - 1 - j)));
                        }
                        x += 8u;
                    }
                } else {
                    uint32_t b2;
                    if (!qn_get(br, 1, &b2)) return 0;
                    if (b2 == 0u) {
                        uint32_t mask;
                        if (!qn_get(br, 8, &mask)) return 0;
                        for (int k = 0; k < 8; k++) {
                            uint8_t p[4];
                            for (int j = 0; j < ch; j++) p[j] = (uint8_t)(st.prev >> (8 * (ch - 1 - j)));
                            if ((mask >> k) & 1u) { if (!qn_gpix(br, ch, &st, p)) return 0; }
                            memcpy(ro + (size_t)(x + (uint32_t)k) * (size_t)ch, p, (size_t)ch);
                        }
                        x += 8u;
                    } else {
                        if (y == 0 || !hist) { br->code = QOI_NEXT_ERR_PREFIX; return 0; }
                        memcpy(ro + (size_t)x * (size_t)ch,
                               out + (size_t)(y - 1) * row + (size_t)x * (size_t)ch, (size_t)8 * (size_t)ch);
                        for (int k = 0; k < 8; k++) {
                            const uint8_t *p = ro + (size_t)(x + (uint32_t)k) * (size_t)ch;
                            qn_note(&st, ch, qn_pack(ch, p[0], p[1], p[2], ch == 4 ? p[3] : 255u));
                        }
                        x += 8u;
                    }
                }
            }
            {
                const uint8_t *last = ro + (size_t)(x - 1u) * (size_t)ch;
                lv[0] = (unsigned)((last[0] - last[1]) & 255); lv[1] = last[1];
                lv[2] = (unsigned)((last[2] - last[1]) & 255); lv[3] = ch == 4 ? last[3] : 0;
            }
        }
        if (ch == 4) {
            for (; x < width; x++) {
                uint32_t same;
                uint8_t pix[4];
                if (!qn_get(br, 1, &same)) return 0;
                pix[0] = (uint8_t)(st.prev >> 24); pix[1] = (uint8_t)(st.prev >> 16);
                pix[2] = (uint8_t)(st.prev >> 8); pix[3] = (uint8_t)st.prev;
                if (same == 0u && !qn_gpix(br, 4, &st, pix)) return 0;
                memcpy(ro + (size_t)x * 4u, pix, 4u);
            }
        } else {
            for (; x < width; x++) {
                uint8_t pix[3];
                uint32_t t;
                for (int j = 0; j < 3; j++) { if (!qn_get(br, 8, &t)) return 0; pix[j] = (uint8_t)t; }
                memcpy(ro + (size_t)x * 3u, pix, 3u);
                qn_note(&st, 3, qn_pack(3, pix[0], pix[1], pix[2], 255u));
            }
        }
    }
    return 1;
}

/* ---- I420 / YUVA420P: one flags7 plane codec shared by Y, U, V and A ---- */
typedef struct { int tag, bits; } QnPlan;
static QnPlan qn_plan(const uint8_t *u, int n) {
    unsigned m = 0;
    int sums[6] = {0, 0, 0, 0, 0, 0}, best, tag, c14 = 0;
    QnPlan p;
    for (int i = 0; i < n; i++) {
        unsigned v = u[i];
        m |= v;
        for (int k = 0; k < 6; k++) sums[k] += (int)(v >> k);
        c14 += v < 4 ? (int)v + 1 : 12;
    }
    {
        unsigned wv = qn_width_val(m);
        best = n * (int)wv; tag = wv == 0 ? 0 : (int)wv - 1;
    }
    for (int k = 0; k < 6; k++) {
        int c = n * (1 + k) + sums[k];
        if (c < best) { best = c; tag = 8 + k; }
    }
    if (c14 < best) { best = c14; tag = 14; }
    p.tag = tag; p.bits = 4 + best;
    return p;
}
static void qn_gh_put(QnBW *w, const uint8_t *u, int n, QnPlan p) {
    int tag = p.tag;
    qn_put(w, (uint32_t)tag, 4);
    if (tag < 8) {
        int wv = qn_wtab[tag];
        if (wv) for (int i = 0; i < n; i++) qn_put(w, u[i], wv);
    } else if (tag < 14) {
        int k = tag - 8;
        for (int i = 0; i < n; i++) {
            unsigned v = u[i];
            qn_put_zero(w, (int)(v >> k)); qn_put(w, 1, 1);
            if (k) qn_put(w, v & ((1u << k) - 1u), k);
        }
    } else {
        for (int i = 0; i < n; i++) {
            unsigned v = u[i];
            if (v < 4) { qn_put_zero(w, (int)v); qn_put(w, 1, 1); }
            else { qn_put_zero(w, 4); qn_put(w, v, 8); }
        }
    }
}
static int qn_gh_get(QnBR *br, int tag, int n, uint8_t *cur, const uint8_t *up, uint32_t x) {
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
    qn_put_zero(w, k);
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
static unsigned qn_gap_len(const uint8_t *u, int n) {
    unsigned bits = 0;
    int i = 0;
    while (i < n) {
        uint32_t g = 0;
        while (i < n && u[i] == 0) { g++; i++; }
        bits += (unsigned)(2 * qn_gamma_k(g + 1u) + 1);
        if (i < n) { bits += 8u; i++; }
    }
    return bits;
}
static void qn_gap_put(QnBW *w, const uint8_t *u, int n) {
    int i = 0;
    while (i < n) {
        uint32_t g = 0;
        while (i < n && u[i] == 0) { g++; i++; }
        qn_gamma_put(w, g + 1u);
        if (i < n) qn_put(w, u[i++], 8);
    }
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
    unsigned gl = qn_gap_len(ul, n), gu = 0, pred_up = 0;
    int useup = 0;
    if (up) {
        for (int i = 0; i < n; i++) uu[i] = (uint8_t)qn_zz((unsigned)((int)cur[x + (uint32_t)i] - (int)up[x + (uint32_t)i]));
        pu = qn_plan(uu, n);
        useup = pu.bits + 5 < lp.bits;
        gu = qn_gap_len(uu, n);
        pred_up = gu < gl;
    }
    if (gap8 && 10u + (pred_up ? gu : gl) < (unsigned)(useup ? pu.bits + 5 : lp.bits)) {
        qn_put(w, 15, 4); qn_put(w, 1, 1); qn_put(w, 15, 4); qn_put(w, pred_up, 1);
        qn_gap_put(w, pred_up ? uu : ul, n);
        return;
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
static void qn_rowrun_flush(QnBW *w, uint32_t kind, uint32_t v, uint32_t n) {
    if (!n) return;
    qn_put(w, kind == 2 ? 3u : 1u, 2);
    if (kind == 2) qn_put(w, v, 8);
    qn_gamma_put(w, n);
}
static int qn_yuv_put(QnBW *w, const uint8_t *px, uint32_t width, uint32_t height, int np, int rowrun) {
    uint32_t cw = (width + 1u) / 2u, chh = (height + 1u) / 2u;
    uint32_t tw[4] = {width, cw, cw, width}, th[4] = {height, chh, chh, height};
    size_t off = 0;
    for (int c = 0; c < np; c++) {
        uint32_t pw = tw[c], ph = th[c], rkind = 0, rv = 0, rn = 0;
        for (uint32_t y = 0; y < ph; y++) {
            const uint8_t *cur = px + off + (size_t)y * pw;
            const uint8_t *up = y ? cur - pw : 0;
            uint32_t kind = 0, v = 0, i;
            if (!rowrun) {
                int same = y && memcmp(cur, up, pw) == 0;
                if (y) qn_put(w, (uint32_t)same, 1);
                if (same) continue;
            } else {
                for (i = 1; i < pw; i++) if (cur[i] != cur[0]) break;
                if (i == pw) { kind = 2; v = cur[0]; }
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
static int qn_yuv_get(QnBR *br, uint8_t *out, uint32_t width, uint32_t height, int np, int rowrun) {
    uint32_t cw = (width + 1u) / 2u, chh = (height + 1u) / 2u;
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
static int qn_fmt_flags(uint32_t fmt) {
    static const uint8_t lf[4] = {0x00, 0x24, 0x01, 0x15};
    return fmt < 4u ? (int)lf[fmt] : -1;
}
static uint32_t qn_flags_fmt(unsigned lf) {
    static const uint8_t keys[4] = {0x00, 0x24, 0x01, 0x15};
    static const uint8_t vals[4] = {QOI_NEXT_RGB, QOI_NEXT_RGBA, QOI_NEXT_I420, QOI_NEXT_YUVA420P};
    for (int i = 0; i < 4; i++) if (keys[i] == lf) return vals[i];
    return QOI_NEXT_KEEP;
}
static int qn_raw_size(uint32_t fmt, uint32_t w, uint32_t h, uint64_t *out) {
    uint64_t cw = ((uint64_t)w + 1u) / 2u, chh = ((uint64_t)h + 1u) / 2u, raw;
    if (fmt == QOI_NEXT_RGB || fmt == QOI_NEXT_RGBA) raw = (uint64_t)w * h * (fmt == QOI_NEXT_RGBA ? 4u : 3u);
    else raw = (uint64_t)w * h + 2u * cw * chh + (fmt == QOI_NEXT_YUVA420P ? (uint64_t)w * h : 0u);
    if (raw > 0xFFFFFFFFull || raw > (uint64_t)(size_t)-1) return 0;
    *out = raw;
    return 1;
}
static void qn_leb_put(QnBW *w, uint32_t v) {
    do {
        uint8_t b = (uint8_t)(v & 127u);
        v >>= 7;
        if (v) b = (uint8_t)(b | 128u);
        qn_raw(w, &b, 1);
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
    fmt = qn_flags_fmt(stream[4]);
    if (fmt == QOI_NEXT_KEEP) return QOI_NEXT_ERR_FLAGS;
    r = qn_leb_get(stream, size, &pos, &w);
    if (r != QOI_NEXT_OK) return r;
    r = qn_leb_get(stream, size, &pos, &hh);
    if (r != QOI_NEXT_OK) return r;
    if (!qn_raw_size(fmt, w, hh, &raw)) return QOI_NEXT_ERR_LIMIT;
    h->width = w; h->height = hh; h->format = fmt; h->flags = stream[4] == 0x15u ? QOI_NEXT_ROW_RUN : 0u; h->header_size = pos;
    return QOI_NEXT_OK;
}
int qoi_next_encode(const void *pixels, const qoi_next_desc *d, uint8_t **out_stream, size_t *out_size) {
    QnBW w;
    uint8_t lf, tail[4];
    int ok;
    uint64_t raw;
    if (!pixels || !d || !out_stream || !out_size) return QOI_NEXT_ERR_ARG;
    if (d->width == 0 || d->height == 0) return QOI_NEXT_ERR_DIMENSIONS;
    if (d->width > 65536u || d->height > 65536u) return QOI_NEXT_ERR_LIMIT;
    if (qn_fmt_flags(d->format) < 0) return QOI_NEXT_ERR_FLAGS;
    if (d->flags > QOI_NEXT_ROW_RUN || (d->flags == QOI_NEXT_ROW_RUN) != (d->format == QOI_NEXT_YUVA420P)) return QOI_NEXT_ERR_FLAGS;
    if (!qn_raw_size(d->format, d->width, d->height, &raw)) return QOI_NEXT_ERR_LIMIT;
    lf = (uint8_t)qn_fmt_flags(d->format);
    memset(&w, 0, sizeof w);
    qn_raw(&w, (const uint8_t *)"QNC2", 4);
    qn_raw(&w, &lf, 1);
    qn_leb_put(&w, d->width);
    qn_leb_put(&w, d->height);
    if (w.err) goto bad;
    if (d->format == QOI_NEXT_RGB || d->format == QOI_NEXT_RGBA)
        ok = qn_rgb_put(&w, (const uint8_t *)pixels, d->width, d->height, d->format == QOI_NEXT_RGBA ? 4 : 3);
    else
        ok = qn_yuv_put(&w, (const uint8_t *)pixels, d->width, d->height, d->format == QOI_NEXT_YUVA420P ? 4 : 3, d->flags == QOI_NEXT_ROW_RUN);
    if (!ok || !qn_finish(&w)) goto bad;
    qn_wr32(tail, qn_crc32(w.p, w.n));
    if (!qn_raw(&w, tail, 4)) goto bad;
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
        ok = qn_yuv_get(&br, out, h.width, h.height, h.format == QOI_NEXT_YUVA420P ? 4 : 3, h.flags == QOI_NEXT_ROW_RUN);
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
