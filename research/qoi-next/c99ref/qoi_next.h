/* qoi_next.h - QOI Next round-9 minimal whole-image C99 reference.
 * Four layouts / three containers (legacy experimental magics, not QNC1):
 *   QNRG v1 layout 0  RGB24   : GW8 / RUN / MASK+QOI / COPY_UP, raw 24-bit tail.
 *   QNA9 v1 layout 0  RGBA32  : same four modes + A, QOI RGBA tail words.
 *   QNY9 v2 layout 0  I420    : GH16 LEFT/UP + zero RUN; flags bit0 short-tail GH,
 *                               bit1 truncated-Rice tag14, bit2 row COPY (0..7).
 *   QNA9 v1 layout 1  YUVA420P: 4 planes Y|U|V|A (A full resolution after V),
 *                               GH16 + zero RUN + row COPY, raw 8-bit short tail.
 * Everything (encode + decode) lives behind QOI_NEXT_IMPLEMENTATION. */
#ifndef QOI_NEXT_H
#define QOI_NEXT_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { QOI_NEXT_RGB = 0, QOI_NEXT_RGBA = 1, QOI_NEXT_I420 = 2, QOI_NEXT_YUVA420P = 3 };
#define QOI_NEXT_KEEP 0xFFFFFFFFu
#define QOI_NEXT_YUV9_TAIL 1u
#define QOI_NEXT_YUV9_TAG14 2u
#define QOI_NEXT_YUV9_ROWCOPY 4u
#define QOI_NEXT_YUV9_DEFAULT 7u

/* Whole-image buffers only:
 *   RGB24    w*h*3 bytes, RGBA32 w*h*4 bytes (straight alpha, RGBA order);
 *   I420     Y(w*h) | U(cw*ch) | V(cw*ch), cw=(w+1)/2, ch=(h+1)/2;
 *   YUVA420P Y | U | V | A(w*h), A full-resolution after V.
 * encode: flags = QNY9 profile bits (1 short-tail GH, 2 truncated tag14, 4 row
 *   COPY; 0..7) for I420 only; use QOI_NEXT_YUV9_DEFAULT (7) for the final
 *   profile. Other formats ignore flags. Returns malloc'd stream or NULL.
 * decode: out_format must be QOI_NEXT_KEEP or the stream's native format;
 *   returns malloc'd raw in that format and fills *d, or NULL with *d zeroed.
 * No file wrappers, streaming API, heap-free core or cross-layout conversion. */
typedef struct qoi_next_desc {
    uint32_t width, height, format, colorspace, flags;
} qoi_next_desc;

uint8_t *qoi_next_encode(const void *pixels, const qoi_next_desc *d, size_t *out_size);
void *qoi_next_decode(const uint8_t *stream, size_t size, qoi_next_desc *d, uint32_t out_format);

#ifdef __cplusplus
}
#endif
#endif /* QOI_NEXT_H */

#ifdef QOI_NEXT_IMPLEMENTATION
#include <stdlib.h>
#include <string.h>

typedef struct { uint8_t *p; size_t n, cap; uint64_t acc, bits; int have, err; } QnBW;
typedef struct { const uint8_t *d; uint64_t bits, pos, nbytes; } QnBR;

static uint32_t qn_rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static uint64_t qn_rd64(const uint8_t *p) {
    return (uint64_t)qn_rd32(p) | ((uint64_t)qn_rd32(p + 4) << 32);
}
static void qn_wr32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}
static void qn_wr64(uint8_t *p, uint64_t v) {
    for (int i = 0; i < 8; i++) p[i] = (uint8_t)(v >> (8 * i));
}

static uint32_t qn_crc32(const uint8_t *p, size_t n) {
    static uint32_t tab[256];
    static int have;
    if (!have) {
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t c = i;
            for (int k = 0; k < 8; k++) c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            tab[i] = c;
        }
        have = 1;
    }
    uint32_t c = 0xFFFFFFFFu;
    while (n--) c = tab[(c ^ *p++) & 255u] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

static int qn_bw_grow(QnBW *w, size_t extra) {
    if (w->err) return 0;
    if (w->cap - w->n >= extra) return 1;
    size_t cap = w->cap ? w->cap : 256;
    while (cap - w->n < extra) cap *= 2;
    uint8_t *np = (uint8_t *)realloc(w->p, cap);
    if (!np) { w->err = 1; return 0; }
    w->p = np; w->cap = cap;
    return 1;
}
static int qn_raw(QnBW *w, const uint8_t *p, size_t n) {
    if (!qn_bw_grow(w, n)) return 0;
    memcpy(w->p + w->n, p, n);
    w->n += n;
    return 1;
}
static void qn_put(QnBW *w, uint32_t v, int n) {
    if (n <= 0 || w->err) return;
    uint64_t mask = n >= 32 ? 0xFFFFFFFFull : ((1ull << n) - 1ull);
    w->acc |= (((uint64_t)v) & mask) << w->have;
    w->have += n;
    w->bits += (uint64_t)n;
    while (w->have >= 8) {
        if (!qn_bw_grow(w, 1)) return;
        w->p[w->n++] = (uint8_t)w->acc;
        w->acc >>= 8;
        w->have -= 8;
    }
}
static void qn_put_zero(QnBW *w, int n) {
    while (n >= 32) { qn_put(w, 0, 32); n -= 32; }
    if (n > 0) qn_put(w, 0, n);
}
static int qn_bw_finish(QnBW *w) {
    if (w->err) return 0;
    if (w->have > 0) {
        if (!qn_bw_grow(w, 1)) return 0;
        w->p[w->n++] = (uint8_t)w->acc;
        w->acc = 0;
        w->have = 0;
    }
    return 1;
}

static int qn_get(QnBR *r, int n, uint32_t *out) {
    if (n < 0 || n > 32) return 0;
    if (n == 0) { *out = 0; return 1; }
    if (r->pos + (uint64_t)n > r->bits) return 0;
    uint64_t byte = r->pos >> 3;
    int shift = (int)(r->pos & 7u);
    uint64_t v = 0;
    for (int i = 0; i < 5; i++) {
        if (byte + (uint64_t)i >= r->nbytes) break;
        v |= (uint64_t)r->d[byte + (uint64_t)i] << (8 * i);
    }
    uint64_t mask = n == 32 ? 0xFFFFFFFFull : ((1ull << n) - 1ull);
    *out = (uint32_t)((v >> shift) & mask);
    r->pos += (uint64_t)n;
    return 1;
}

/* ---- shared sample transforms ---- */
static unsigned qn_width_val(unsigned m) {
    return m == 0 ? 0 : m < 4 ? 2 : m < 8 ? 3 : m < 16 ? 4 : m < 32 ? 5 : m < 64 ? 6 : m < 128 ? 7 : 8;
}
static const int qn_wtab[8] = {0, 2, 3, 4, 5, 6, 7, 8};
static unsigned qn_zz(unsigned d) {
    d &= 255u;
    return d < 128u ? d * 2u : 511u - d * 2u;
}
static int qn_unzz(unsigned u) {
    return (u & 1u) ? -(int)((u >> 1) + 1u) : (int)(u >> 1);
}
static uint32_t qn_pack(int chan, unsigned r, unsigned g, unsigned b, unsigned a) {
    return chan == 4 ? (r << 24) | (g << 16) | (b << 8) | a : (r << 16) | (g << 8) | b;
}
static int qn_qslot(uint32_t v, int chan) {
    if (chan == 4)
        return (3 * (int)(v >> 24) + 5 * (int)((v >> 16) & 255u) + 7 * (int)((v >> 8) & 255u) + 11 * (int)(v & 255u)) & 63;
    return (3 * (int)((v >> 16) & 255u) + 5 * (int)((v >> 8) & 255u) + 7 * (int)(v & 255u) + 11 * 255) & 63;
}
static void qn_note(uint32_t v, int chan, uint32_t *color, uint32_t *prev) {
    if (v != *prev) { color[qn_qslot(v, chan)] = v; *prev = v; }
}

/* ---- QNRG v1 RGB24 / QNA9 v1 layout 0 RGBA32: four-mode 8-pixel groups ---- */
static void qn_run_put(QnBW *bw, int *run) {
    if (*run) {
        qn_put(bw, 1, 2);
        qn_put(bw, (uint32_t)(*run - 1), 8);
        *run = 0;
    }
}

static uint8_t *qn_rgbx_encode(const uint8_t *px, uint32_t w, uint32_t h, int chan, size_t *size_out) {
    size_t row = (size_t)w * (size_t)chan;
    int hist = row <= 49152u;
    int nc = chan == 4 ? 4 : 3;
    QnBW bw;
    uint8_t hdr[20];
    uint32_t color[64];
    uint32_t prev = chan == 4 ? 0x000000FFu : 0u;
    int run = 0;
    memset(&bw, 0, sizeof bw);
    memcpy(hdr, chan == 4 ? "QNA9" : "QNRG", 4);
    hdr[4] = 1; hdr[5] = 0; hdr[6] = 1; hdr[7] = 20;
    qn_wr32(hdr + 8, w); qn_wr32(hdr + 12, h);
    qn_wr32(hdr + 16, qn_crc32(hdr, 16));
    for (int i = 0; i < 64; i++) color[i] = chan == 4 ? 0u : 0xFFFFFFFFu;
    if (!qn_raw(&bw, hdr, 20)) goto fail;
    for (uint32_t y = 0; y < h; y++) {
        const uint8_t *r = px + (size_t)y * row;
        unsigned lv[4] = {0, 0, 0, 0};
        uint32_t x = 0;
        for (; x + 8u <= w; x += 8u) {
            uint8_t z[4][8], qb[8][5], ql[8];
            unsigned a[4] = {0, 0, 0, 0};
            unsigned mask = 0;
            int changes = 0;
            uint32_t pxbits = 0;
            for (int k = 0; k < 8; k++) {
                const uint8_t *p = r + (size_t)(x + (uint32_t)k) * (size_t)chan;
                unsigned rr = p[0], gg = p[1], bb = p[2], aa = chan == 4 ? p[3] : 255u;
                unsigned vv[4];
                vv[0] = (rr - gg) & 255u; vv[1] = gg; vv[2] = (bb - gg) & 255u; vv[3] = aa;
                for (int j = 0; j < nc; j++) {
                    z[j][k] = (uint8_t)qn_zz(vv[j] - lv[j]);
                    a[j] |= z[j][k];
                    lv[j] = vv[j];
                }
                {
                    uint32_t v = qn_pack(chan, rr, gg, bb, aa);
                    if (v == prev) continue;
                    mask |= 1u << k;
                    changes++;
                    {
                        int slot = qn_qslot(v, chan);
                        if (color[slot] == v) {
                            ql[k] = 1; qb[k][0] = (uint8_t)slot;
                        } else {
                            unsigned pr, pg, pb, pa = 255u;
                            int dr, dg, db, rd, bd;
                            color[slot] = v;
                            if (chan == 4) {
                                pr = (prev >> 24) & 255u; pg = (prev >> 16) & 255u; pb = (prev >> 8) & 255u; pa = prev & 255u;
                            } else {
                                pr = (prev >> 16) & 255u; pg = (prev >> 8) & 255u; pb = prev & 255u;
                            }
                            dr = (int)((rr - pr) & 255u); dg = (int)((gg - pg) & 255u); db = (int)((bb - pb) & 255u);
                            if (dr >= 128) dr -= 256;
                            if (dg >= 128) dg -= 256;
                            if (db >= 128) db -= 256;
                            rd = (dr - dg) & 255; bd = (db - dg) & 255;
                            if (rd >= 128) rd -= 256;
                            if (bd >= 128) bd -= 256;
                            if (chan == 4 && aa != pa) {
                                ql[k] = 5; qb[k][0] = 0xFF; qb[k][1] = (uint8_t)rr; qb[k][2] = (uint8_t)gg;
                                qb[k][3] = (uint8_t)bb; qb[k][4] = (uint8_t)aa;
                            } else if (dr >= -2 && dr <= 1 && dg >= -2 && dg <= 1 && db >= -2 && db <= 1) {
                                ql[k] = 1;
                                qb[k][0] = (uint8_t)(0x40u | (unsigned)((dr + 2) << 4) | (unsigned)((dg + 2) << 2) | (unsigned)(db + 2));
                            } else if (dg >= -32 && dg < 32 && rd >= -8 && rd < 8 && bd >= -8 && bd < 8) {
                                ql[k] = 2; qb[k][0] = (uint8_t)(0x80u | (unsigned)(dg + 32));
                                qb[k][1] = (uint8_t)((unsigned)(rd + 8) << 4 | (unsigned)(bd + 8));
                            } else {
                                ql[k] = 4; qb[k][0] = 0xFE; qb[k][1] = (uint8_t)rr; qb[k][2] = (uint8_t)gg; qb[k][3] = (uint8_t)bb;
                            }
                        }
                    }
                    pxbits += 8u * ql[k];
                    prev = v;
                }
            }
            {
                int up = y > 0 && hist && memcmp(r + (size_t)x * (size_t)chan,
                         px + (size_t)(y - 1) * row + (size_t)x * (size_t)chan, (size_t)8 * (size_t)chan) == 0;
                if (changes == 0) {
                    if (run == 256) qn_run_put(&bw, &run);
                    run++;
                    continue;
                }
                qn_run_put(&bw, &run);
                {
                    int ww[4];
                    unsigned cg = nc == 4 ? 13u : 10u;
                    unsigned cm = 11u + pxbits;
                    for (int j = 0; j < nc; j++) {
                        ww[j] = (int)qn_width_val(a[j]);
                        cg += 8u * (unsigned)ww[j];
                    }
                    if (up) {
                        qn_put(&bw, 7, 3);
                    } else if (cg <= cm) {
                        qn_put(&bw, 0, 1);
                        for (int j = 0; j < nc; j++) qn_put(&bw, (uint32_t)(ww[j] ? ww[j] - 1 : 0), 3);
                        for (int k = 0; k < 8; k++)
                            for (int j = 0; j < nc; j++)
                                if (ww[j]) qn_put(&bw, z[j][k], ww[j]);
                    } else {
                        qn_put(&bw, 3, 3);
                        qn_put(&bw, mask, 8);
                        for (int k = 0; k < 8; k++)
                            if ((mask >> k) & 1u)
                                for (int j = 0; j < ql[k]; j++) qn_put(&bw, qb[k][j], 8);
                    }
                }
            }
        }
        qn_run_put(&bw, &run);
        for (; x < w; x++) {
            const uint8_t *p = r + (size_t)x * (size_t)chan;
            if (chan == 3) {
                qn_put(&bw, p[0], 8); qn_put(&bw, p[1], 8); qn_put(&bw, p[2], 8);
                qn_note(qn_pack(3, p[0], p[1], p[2], 255), 3, color, &prev);
            } else {
                uint32_t v = qn_pack(4, p[0], p[1], p[2], p[3]);
                unsigned pr = (prev >> 24) & 255u, pg = (prev >> 16) & 255u, pb = (prev >> 8) & 255u, pa = prev & 255u;
                int slot, dr, dg, db, rd, bd;
                if (v == prev) { qn_put(&bw, 1, 1); continue; }
                qn_put(&bw, 0, 1);
                slot = qn_qslot(v, 4);
                if (color[slot] == v) {
                    qn_put(&bw, (uint32_t)slot, 8);
                } else {
                    color[slot] = v;
                    dr = (int)((p[0] - pr) & 255u); dg = (int)((p[1] - pg) & 255u); db = (int)((p[2] - pb) & 255u);
                    if (dr >= 128) dr -= 256;
                    if (dg >= 128) dg -= 256;
                    if (db >= 128) db -= 256;
                    rd = (dr - dg) & 255; bd = (db - dg) & 255;
                    if (rd >= 128) rd -= 256;
                    if (bd >= 128) bd -= 256;
                    if (p[3] != pa) {
                        qn_put(&bw, 0xFF, 8);
                        qn_put(&bw, p[0], 8); qn_put(&bw, p[1], 8); qn_put(&bw, p[2], 8); qn_put(&bw, p[3], 8);
                    } else if (dr >= -2 && dr <= 1 && dg >= -2 && dg <= 1 && db >= -2 && db <= 1) {
                        qn_put(&bw, 0x40u | (unsigned)((dr + 2) << 4) | (unsigned)((dg + 2) << 2) | (unsigned)(db + 2), 8);
                    } else if (dg >= -32 && dg < 32 && rd >= -8 && rd < 8 && bd >= -8 && bd < 8) {
                        qn_put(&bw, 0x80u | (unsigned)(dg + 32), 8);
                        qn_put(&bw, ((unsigned)(rd + 8) << 4) | (unsigned)(bd + 8), 8);
                    } else {
                        qn_put(&bw, 0xFE, 8);
                        qn_put(&bw, p[0], 8); qn_put(&bw, p[1], 8); qn_put(&bw, p[2], 8);
                    }
                }
                prev = v;
            }
        }
    }
    if (!qn_bw_finish(&bw)) goto fail;
    {
        size_t payload = bw.n - 20u;
        uint8_t tail[12];
        qn_wr64(tail, bw.bits);
        qn_wr32(tail + 8, qn_crc32(bw.p + 20, payload));
        if (!qn_raw(&bw, tail, 12)) goto fail;
        *size_out = bw.n;
        return bw.p;
    }
fail:
    free(bw.p);
    return 0;
}

static int qn_qoi(QnBR *br, int chan, uint32_t *color, uint32_t *prev, uint8_t *px) {
    uint32_t b, pv = *prev;
    unsigned pr, pg, pb, pa = 255u, r, g, bl, a;
    if (!qn_get(br, 8, &b)) return 0;
    if (chan == 4) {
        pr = (pv >> 24) & 255u; pg = (pv >> 16) & 255u; pb = (pv >> 8) & 255u; pa = pv & 255u;
    } else {
        pr = (pv >> 16) & 255u; pg = (pv >> 8) & 255u; pb = pv & 255u;
    }
    r = pr; g = pg; bl = pb; a = pa;
    switch (b >> 6) {
        case 0: {
            uint32_t v = color[b & 63u];
            if (chan == 3 && v == 0xFFFFFFFFu) return 0;
            if (chan == 4) {
                r = v >> 24; g = (v >> 16) & 255u; bl = (v >> 8) & 255u; a = v & 255u;
            } else {
                r = (v >> 16) & 255u; g = (v >> 8) & 255u; bl = v & 255u;
            }
            break;
        }
        case 1:
            r = (uint8_t)((int)pr + (int)((b >> 4) & 3u) - 2);
            g = (uint8_t)((int)pg + (int)((b >> 2) & 3u) - 2);
            bl = (uint8_t)((int)pb + (int)(b & 3u) - 2);
            break;
        case 2: {
            uint32_t b1;
            int dg;
            if (!qn_get(br, 8, &b1)) return 0;
            dg = (int)(b & 63u) - 32;
            r = (uint8_t)((int)pr + dg + (int)((b1 >> 4) & 15u) - 8);
            g = (uint8_t)((int)pg + dg);
            bl = (uint8_t)((int)pb + dg + (int)(b1 & 15u) - 8);
            break;
        }
        default:
            if (b == 0xFEu) {
                uint32_t t;
                if (!qn_get(br, 8, &t)) return 0;
                r = (uint8_t)t;
                if (!qn_get(br, 8, &t)) return 0;
                g = (uint8_t)t;
                if (!qn_get(br, 8, &t)) return 0;
                bl = (uint8_t)t;
            } else if (b == 0xFFu && chan == 4) {
                uint32_t t;
                if (!qn_get(br, 8, &t)) return 0;
                r = (uint8_t)t;
                if (!qn_get(br, 8, &t)) return 0;
                g = (uint8_t)t;
                if (!qn_get(br, 8, &t)) return 0;
                bl = (uint8_t)t;
                if (!qn_get(br, 8, &t)) return 0;
                a = (uint8_t)t;
            } else {
                return 0;
            }
    }
    {
        uint32_t v = qn_pack(chan, r, g, bl, a);
        color[qn_qslot(v, chan)] = v;
        *prev = v;
    }
    px[0] = (uint8_t)r; px[1] = (uint8_t)g; px[2] = (uint8_t)bl;
    if (chan == 4) px[3] = (uint8_t)a;
    return 1;
}

static uint8_t *qn_rgbx_decode(const uint8_t *s, size_t n, int chan, qoi_next_desc *d) {
    uint32_t w, h, crc;
    uint64_t bits, payload, rawlen;
    size_t row, x;
    uint32_t color[64];
    uint32_t prev = chan == 4 ? 0x000000FFu : 0u;
    int nc = chan == 4 ? 4 : 3;
    uint8_t *out = 0;
    QnBR br;
    if (n < 32u || memcmp(s, chan == 4 ? "QNA9" : "QNRG", 4) != 0) return 0;
    if (qn_crc32(s, 16) != qn_rd32(s + 16)) return 0;
    if (s[4] != 1 || s[5] != 0 || s[6] != 1 || s[7] != 20) return 0;
    w = qn_rd32(s + 8); h = qn_rd32(s + 12);
    if (w == 0 || h == 0 || w > (1u << 24) || h > (1u << 24)) return 0;
    bits = qn_rd64(s + n - 12);
    crc = qn_rd32(s + n - 4);
    if (bits > (uint64_t)-1 - 7u) return 0;
    payload = (bits + 7u) / 8u;
    if (payload != (uint64_t)(n - 32)) return 0;
    if (qn_crc32(s + 20, (size_t)payload) != crc) return 0;
    if ((bits & 7u) != 0u && (s[n - 13] >> (bits & 7u)) != 0u) return 0;
    rawlen = (uint64_t)w * h * (uint32_t)chan;
    if (rawlen > (uint64_t)(size_t)-1) return 0;
    out = (uint8_t *)malloc((size_t)rawlen ? (size_t)rawlen : 1u);
    if (!out) return 0;
    row = (size_t)w * (size_t)chan;
    br.d = s + 20; br.bits = bits; br.pos = 0; br.nbytes = payload;
    for (int i = 0; i < 64; i++) color[i] = chan == 4 ? 0u : 0xFFFFFFFFu;
    for (uint32_t y = 0; y < h; y++) {
        uint8_t *ro = out + (size_t)y * row;
        unsigned lv[4] = {0, 0, 0, 0};
        x = 0;
        while (x + 8u <= w) {
            uint32_t b0, b1, b2, mask;
            if (!qn_get(&br, 1, &b0)) goto bad;
            if (b0 == 0u) {
                uint32_t cw[4];
                int ww[4];
                uint8_t z[4][8];
                for (int j = 0; j < nc; j++) {
                    if (!qn_get(&br, 3, &cw[j])) goto bad;
                    ww[j] = cw[j] ? (int)cw[j] + 1 : 0;
                }
                for (int k = 0; k < 8; k++)
                    for (int j = 0; j < nc; j++) {
                        uint32_t v = 0;
                        if (ww[j] && !qn_get(&br, ww[j], &v)) goto bad;
                        z[j][k] = (uint8_t)v;
                    }
                for (int k = 0; k < 8; k++) {
                    unsigned tv[4];
                    uint8_t *p = ro + (size_t)(x + (uint32_t)k) * (size_t)chan;
                    for (int j = 0; j < nc; j++) tv[j] = (lv[j] + (unsigned)qn_unzz(z[j][k])) & 255u;
                    p[0] = (uint8_t)(tv[0] + tv[1]); p[1] = (uint8_t)tv[1]; p[2] = (uint8_t)(tv[2] + tv[1]);
                    if (chan == 4) p[3] = (uint8_t)tv[3];
                    for (int j = 0; j < nc; j++) lv[j] = tv[j];
                    qn_note(qn_pack(chan, p[0], p[1], p[2], chan == 4 ? p[3] : 0), chan, color, &prev);
                }
                x += 8u;
            } else {
                if (!qn_get(&br, 1, &b1)) goto bad;
                if (b1 == 0u) {
                    uint32_t cm1, cnt, rem;
                    if (!qn_get(&br, 8, &cm1)) goto bad;
                    cnt = cm1 + 1u;
                    rem = w / 8u - x / 8u;
                    if (cnt > rem) goto bad;
                    for (uint32_t i = 0; i < cnt; i++) {
                        for (uint32_t k = 0; k < 8u; k++) {
                            uint8_t *p = ro + (size_t)(x + k) * (size_t)chan;
                            for (int j = 0; j < chan; j++) p[j] = (uint8_t)(prev >> (8 * (chan - 1 - j)));
                        }
                        x += 8u;
                    }
                } else {
                    if (!qn_get(&br, 1, &b2)) goto bad;
                    if (b2 == 0u) {
                        if (!qn_get(&br, 8, &mask)) goto bad;
                        for (int k = 0; k < 8; k++) {
                            uint8_t px[4];
                            for (int j = 0; j < chan; j++) px[j] = (uint8_t)(prev >> (8 * (chan - 1 - j)));
                            if ((mask >> k) & 1u) {
                                if (!qn_qoi(&br, chan, color, &prev, px)) goto bad;
                            }
                            memcpy(ro + (size_t)(x + (uint32_t)k) * (size_t)chan, px, (size_t)chan);
                        }
                        x += 8u;
                    } else {
                        size_t rb = row <= 49152u ? 1u : 0u;
                        if (y == 0 || !rb) goto bad;
                        memcpy(ro + (size_t)x * (size_t)chan,
                               out + (size_t)(y - 1) * row + (size_t)x * (size_t)chan, (size_t)8 * (size_t)chan);
                        for (int k = 0; k < 8; k++) {
                            const uint8_t *p = ro + (size_t)(x + (uint32_t)k) * (size_t)chan;
                            qn_note(qn_pack(chan, p[0], p[1], p[2], chan == 4 ? p[3] : 0), chan, color, &prev);
                        }
                        x += 8u;
                    }
                }
            }
            {
                const uint8_t *last = ro + (size_t)(x - 1u) * (size_t)chan;
                lv[0] = (unsigned)((last[0] - last[1]) & 255); lv[1] = last[1];
                lv[2] = (unsigned)((last[2] - last[1]) & 255);
                lv[3] = chan == 4 ? last[3] : 0;
            }
        }
        if (chan == 4) {
            for (; x < w; x++) {
                uint32_t same;
                uint8_t px[4];
                if (!qn_get(&br, 1, &same)) goto bad;
                px[0] = (uint8_t)(prev >> 24); px[1] = (uint8_t)(prev >> 16);
                px[2] = (uint8_t)(prev >> 8); px[3] = (uint8_t)prev;
                if (same == 0u && !qn_qoi(&br, 4, color, &prev, px)) goto bad;
                memcpy(ro + (size_t)x * 4u, px, 4u);
            }
        } else {
            for (; x < w; x++) {
                uint8_t px[3];
                uint32_t t;
                for (int j = 0; j < 3; j++) {
                    if (!qn_get(&br, 8, &t)) goto bad;
                    px[j] = (uint8_t)t;
                }
                memcpy(ro + (size_t)x * 3u, px, 3u);
                qn_note(qn_pack(3, px[0], px[1], px[2], 255), 3, color, &prev);
            }
        }
    }
    if (br.pos != bits) goto bad;
    d->width = w; d->height = h; d->format = chan == 4 ? QOI_NEXT_RGBA : QOI_NEXT_RGB; d->colorspace = 0; d->flags = 1;
    return out;
bad:
    free(out);
    return 0;
}

/* ---- QNY9 v2 I420 (3 planes) / QNA9 v1 layout 1 YUVA420P (4 planes) ----
 * GH blocks: fixed width 0,2..8 or Rice k=0..6; QNY9 flags (bit0 short-tail GH,
 * bit1 truncated-Rice tag14, bit2 row COPY) select the round-9 extensions.
 * YUVA420P always has row COPY and an appended full-resolution A plane. */
typedef struct { int tag, bits; } QnPlan;

static QnPlan qn_plan(const uint8_t *u, int n, uint32_t flags) {
    unsigned m = 0;
    int sums[6];
    int best, tag;
    QnPlan p;
    for (int k = 0; k < 6; k++) sums[k] = 0;
    for (int i = 0; i < n; i++) {
        unsigned v = u[i];
        m |= v;
        for (int k = 0; k < 6; k++) sums[k] += (int)(v >> k);
    }
    {
        unsigned wv = qn_width_val(m);
        best = n * (int)wv;
        tag = wv == 0 ? 0 : (int)wv - 1;
    }
    for (int k = 0; k < 6; k++) {
        int c = n * (1 + k) + sums[k];
        if (c < best) { best = c; tag = 8 + k; }
    }
    if (flags & QOI_NEXT_YUV9_TAG14) {
        int c = 0;
        for (int i = 0; i < n; i++) c += u[i] < 4 ? (int)u[i] + 1 : 12;
        if (c < best) { best = c; tag = 14; }
    } else {
        int c = n * 7;
        for (int i = 0; i < n; i++) c += (int)(u[i] >> 6);
        if (c < best) { best = c; tag = 14; }
    }
    p.tag = tag; p.bits = 4 + best;
    return p;
}

static void qn_gh_put(QnBW *bw, const uint8_t *u, int n, QnPlan p, uint32_t flags) {
    int tag = p.tag;
    qn_put(bw, (uint32_t)tag, 4);
    if (tag < 8) {
        int wv = qn_wtab[tag];
        if (wv) for (int i = 0; i < n; i++) qn_put(bw, u[i], wv);
    } else if (tag < 14 || !(flags & QOI_NEXT_YUV9_TAG14)) {
        int k = tag - 8;
        for (int i = 0; i < n; i++) {
            unsigned v = u[i];
            qn_put_zero(bw, (int)(v >> k));
            qn_put(bw, 1, 1);
            if (k) qn_put(bw, v & ((1u << k) - 1u), k);
        }
    } else {
        for (int i = 0; i < n; i++) {
            unsigned v = u[i];
            if (v < 4) { qn_put_zero(bw, (int)v); qn_put(bw, 1, 1); }
            else { qn_put_zero(bw, 4); qn_put(bw, v, 8); }
        }
    }
}

static int qn_gh_get(QnBR *br, int tag, int n, uint32_t flags, uint8_t *cur, const uint8_t *up, uint32_t x) {
    int prev = up ? 0 : (x == 0 ? 0 : (int)cur[x - 1]);
    if (tag < 0 || tag > 14) return 0;
    if (tag < 8) {
        int wv = qn_wtab[tag];
        for (int i = 0; i < n; i++) {
            uint32_t uu = 0;
            int d, val;
            if (wv && !qn_get(br, wv, &uu)) return 0;
            d = qn_unzz(uu);
            val = up ? (int)up[x + (uint32_t)i] + d : prev + d;
            cur[x + (uint32_t)i] = (uint8_t)val;
            if (!up) prev = (int)cur[x + (uint32_t)i];
        }
    } else if (tag < 14 || !(flags & QOI_NEXT_YUV9_TAG14)) {
        int k = tag - 8;
        for (int i = 0; i < n; i++) {
            int q = 0;
            uint32_t bit, rem = 0, uu;
            int d, val;
            for (;;) {
                if (!qn_get(br, 1, &bit)) return 0;
                if (bit) break;
                if (++q > 255) return 0;
            }
            if (k && !qn_get(br, k, &rem)) return 0;
            uu = ((uint32_t)q << k) | rem;
            if (uu > 255) return 0;
            d = qn_unzz(uu);
            val = up ? (int)up[x + (uint32_t)i] + d : prev + d;
            cur[x + (uint32_t)i] = (uint8_t)val;
            if (!up) prev = (int)cur[x + (uint32_t)i];
        }
    } else {
        for (int i = 0; i < n; i++) {
            int z = 0, d, val;
            uint32_t bit, uu;
            while (z < 4) {
                if (!qn_get(br, 1, &bit)) return 0;
                if (bit) break;
                z++;
            }
            if (z < 4) uu = (uint32_t)z;
            else {
                if (!qn_get(br, 8, &uu)) return 0;
                if (uu < 4) return 0;
            }
            d = qn_unzz(uu);
            val = up ? (int)up[x + (uint32_t)i] + d : prev + d;
            cur[x + (uint32_t)i] = (uint8_t)val;
            if (!up) prev = (int)cur[x + (uint32_t)i];
        }
    }
    return 1;
}

static void qn_yuv_run(QnBW *bw, uint32_t *pending) {
    uint32_t p = *pending;
    while (p) {
        if (p >= 256u) { qn_put(bw, 15, 4); qn_put(bw, 0, 1); qn_put(bw, 255, 8); p -= 256u; }
        else if (p >= 4u) { qn_put(bw, 15, 4); qn_put(bw, 0, 1); qn_put(bw, p - 1u, 8); p = 0; }
        else { while (p) { qn_put(bw, 0, 4); p--; } }
    }
    *pending = 0;
}

static uint8_t *qn_yuvx_encode(const uint8_t *px, uint32_t w, uint32_t h, uint32_t flags, int nplanes, size_t *size_out) {
    uint32_t cw = (w + 1u) / 2u, ch = (h + 1u) / 2u;
    uint64_t ys = (uint64_t)w * h, cs = (uint64_t)cw * ch;
    int qna = nplanes == 4;
    uint32_t ghflags = qna ? 0u : flags;
    int tailgh = !qna && (flags & QOI_NEXT_YUV9_TAIL) != 0;
    int rowcopy = qna || (flags & QOI_NEXT_YUV9_ROWCOPY) != 0;
    uint64_t raw = ys + 2u * cs + (qna ? ys : 0u);
    QnBW bw;
    uint8_t hdr[20];
    size_t off = 0;
    if (!qna && (flags & ~7u)) return 0;
    if (raw > (256ull << 20) || raw > 0xFFFFFFFFull) return 0;
    memset(&bw, 0, sizeof bw);
    memset(hdr, 0, sizeof hdr);
    if (qna) {
        memcpy(hdr, "QNA9", 4);
        hdr[4] = 1; hdr[5] = 1; hdr[6] = 1; hdr[7] = 20;
        qn_wr32(hdr + 8, w); qn_wr32(hdr + 12, h);
        qn_wr32(hdr + 16, qn_crc32(hdr, 16));
    } else {
        memcpy(hdr, "QNY9", 4);
        hdr[4] = 2; hdr[5] = 0; hdr[6] = (uint8_t)flags; hdr[7] = 0;
        qn_wr32(hdr + 8, w); qn_wr32(hdr + 12, h); qn_wr32(hdr + 16, (uint32_t)raw);
    }
    if (!qn_raw(&bw, hdr, 20)) goto fail;
    {
        uint32_t tw[4] = {w, cw, cw, w}, th[4] = {h, ch, ch, h};
        for (int c = 0; c < nplanes; c++) {
            uint32_t pw = tw[c], ph = th[c];
            for (uint32_t y = 0; y < ph; y++) {
                const uint8_t *cur = px + off + (size_t)y * pw;
                const uint8_t *up = y ? cur - pw : 0;
                uint32_t pending = 0, x = 0;
                if (rowcopy && y > 0) {
                    int same = memcmp(cur, up, pw) == 0;
                    qn_put(&bw, (uint32_t)same, 1);
                    if (same) continue;
                }
                for (; x + 16u <= pw; x += 16u) {
                    uint8_t ul[16], uu[16];
                    unsigned ml = 0;
                    int prev = x == 0 ? 0 : cur[x - 1];
                    for (int j = 0; j < 16; j++) {
                        int s = cur[x + (uint32_t)j];
                        ul[j] = (uint8_t)qn_zz((unsigned)(s - prev));
                        prev = s;
                        ml |= ul[j];
                        if (y) uu[j] = (uint8_t)qn_zz((unsigned)(s - up[x + (uint32_t)j]));
                    }
                    if (ml == 0) { pending++; continue; }
                    qn_yuv_run(&bw, &pending);
                    {
                        QnPlan lp = qn_plan(ul, 16, ghflags);
                        QnPlan up_plan;
                        int take = 0;
                        if (y) { up_plan = qn_plan(uu, 16, ghflags); take = up_plan.bits + 5 < lp.bits; }
                        if (take) {
                            qn_put(&bw, 15, 4); qn_put(&bw, 1, 1);
                            qn_gh_put(&bw, uu, 16, up_plan, ghflags);
                        } else {
                            qn_gh_put(&bw, ul, 16, lp, ghflags);
                        }
                    }
                }
                qn_yuv_run(&bw, &pending);
                {
                    uint32_t rem = pw - x;
                    if (rem) {
                        if (tailgh) {
                            uint8_t ul[16], uu[16];
                            int prev = x == 0 ? 0 : cur[x - 1];
                            for (uint32_t j = 0; j < rem; j++) {
                                int s = cur[x + j];
                                ul[j] = (uint8_t)qn_zz((unsigned)(s - prev));
                                prev = s;
                                if (y) uu[j] = (uint8_t)qn_zz((unsigned)(s - up[x + j]));
                            }
                            {
                                QnPlan lp = qn_plan(ul, (int)rem, ghflags);
                                if (y) {
                                    QnPlan up_plan = qn_plan(uu, (int)rem, ghflags);
                                    if (up_plan.bits + 5 < lp.bits) {
                                        qn_put(&bw, 15, 4); qn_put(&bw, 1, 1);
                                        qn_gh_put(&bw, uu, (int)rem, up_plan, ghflags);
                                    } else {
                                        qn_gh_put(&bw, ul, (int)rem, lp, ghflags);
                                    }
                                } else {
                                    qn_gh_put(&bw, ul, (int)rem, lp, ghflags);
                                }
                            }
                        } else {
                            for (uint32_t j = 0; j < rem; j++) qn_put(&bw, cur[x + j], 8);
                        }
                    }
                }
            }
            off += (size_t)pw * ph;
        }
    }
    if (!qn_bw_finish(&bw)) goto fail;
    if (qna) {
        uint8_t tail[12];
        qn_wr64(tail, bw.bits);
        qn_wr32(tail + 8, qn_crc32(bw.p + 20, bw.n - 20u));
        if (!qn_raw(&bw, tail, 12)) goto fail;
        *size_out = bw.n;
        return bw.p;
    }
    {
        uint64_t bits = bw.bits;
        size_t payloadb = bw.n - 20u;
        uint64_t total = 20u + payloadb + 12u;
        uint8_t tail[12];
        uint32_t c;
        if (bits > 0xFFFFFFFFull || total > 0xFFFFFFFFull) goto fail;
        qn_wr32(tail, (uint32_t)bits);
        qn_wr32(tail + 4, (uint32_t)total);
        if (!qn_raw(&bw, tail, 8)) goto fail;
        c = qn_crc32(bw.p, bw.n);
        qn_wr32(tail, c);
        if (!qn_raw(&bw, tail, 4)) goto fail;
        *size_out = bw.n;
        return bw.p;
    }
fail:
    free(bw.p);
    return 0;
}

static uint8_t *qn_yuvx_decode(const uint8_t *s, size_t n, int nplanes, qoi_next_desc *d) {
    int qna = nplanes == 4;
    uint32_t w, h, cw, ch, flags = 0, crc, bits32, total;
    uint64_t ys, cs, raw, bits, payloadb;
    size_t bases[4];
    uint8_t *out = 0;
    QnBR br;
    int tailgh, rowcopy;
    uint32_t ghflags;
    if (n < 32u) return 0;
    if (qna) {
        if (memcmp(s, "QNA9", 4) != 0 || s[4] != 1 || s[5] != 1 || s[6] != 1 || s[7] != 20) return 0;
        if (qn_crc32(s, 16) != qn_rd32(s + 16)) return 0;
        w = qn_rd32(s + 8); h = qn_rd32(s + 12);
        if (w == 0 || h == 0 || w > (1u << 24) || h > (1u << 24)) return 0;
        cw = (w + 1u) / 2u; ch = (h + 1u) / 2u;
        ys = (uint64_t)w * h; cs = (uint64_t)cw * ch;
        raw = 2u * ys + 2u * cs;
        if (raw > (256ull << 20) || raw > (uint64_t)(size_t)-1) return 0;
        bits = qn_rd64(s + n - 12);
        if (bits > (uint64_t)-1 - 7u) return 0;
        payloadb = (bits + 7u) / 8u;
        if (payloadb != (uint64_t)(n - 32)) return 0;
        if (qn_crc32(s + 20, (size_t)payloadb) != qn_rd32(s + n - 4)) return 0;
        if ((bits & 7u) != 0u && (s[n - 13] >> (bits & 7u)) != 0u) return 0;
        tailgh = 0; rowcopy = 1; ghflags = 0;
    } else {
        if (memcmp(s, "QNY9", 4) != 0) return 0;
        if (s[4] != 2 || s[5] != 0 || s[7] != 0) return 0;
        flags = s[6];
        if (flags & ~7u) return 0;
        w = qn_rd32(s + 8); h = qn_rd32(s + 12);
        if (w == 0 || h == 0 || w > 65536u || h > 65536u) return 0;
        cw = (w + 1u) / 2u; ch = (h + 1u) / 2u;
        ys = (uint64_t)w * h; cs = (uint64_t)cw * ch;
        raw = ys + 2u * cs;
        if (raw > (256ull << 20) || raw > 0xFFFFFFFFull) return 0;
        if (qn_rd32(s + 16) != (uint32_t)raw) return 0;
        bits32 = qn_rd32(s + n - 12); total = qn_rd32(s + n - 8); crc = qn_rd32(s + n - 4);
        if (total != n) return 0;
        payloadb = ((uint64_t)bits32 + 7u) / 8u;
        if (20u + payloadb + 12u != (uint64_t)n) return 0;
        if (qn_crc32(s, n - 4u) != crc) return 0;
        if ((bits32 & 7u) != 0u && (s[20u + (size_t)payloadb - 1u] >> (bits32 & 7u)) != 0u) return 0;
        bits = bits32;
        tailgh = (flags & QOI_NEXT_YUV9_TAIL) != 0;
        rowcopy = (flags & QOI_NEXT_YUV9_ROWCOPY) != 0;
        ghflags = flags;
    }
    out = (uint8_t *)malloc((size_t)raw);
    if (!out) return 0;
    bases[0] = 0; bases[1] = (size_t)ys; bases[2] = (size_t)ys + (size_t)cs;
    bases[3] = (size_t)ys + 2u * (size_t)cs;
    br.d = s + 20; br.bits = bits; br.pos = 0; br.nbytes = payloadb;
    {
        uint32_t tw[4] = {w, cw, cw, w}, th[4] = {h, ch, ch, h};
        for (int c = 0; c < nplanes; c++) {
            uint32_t pw = tw[c], ph = th[c];
            for (uint32_t y = 0; y < ph; y++) {
                uint8_t *cur = out + bases[c] + (size_t)y * pw;
                const uint8_t *up = y ? cur - pw : 0;
                uint32_t x = 0;
                if (rowcopy && y > 0) {
                    uint32_t rc;
                    if (!qn_get(&br, 1, &rc)) goto bad;
                    if (rc) { memcpy(cur, up, pw); continue; }
                }
                while (x < pw) {
                    uint32_t rem = pw - x < 16u ? pw - x : 16u;
                    if (rem < 16u) {
                        if (tailgh) {
                            uint32_t tag;
                            if (!qn_get(&br, 4, &tag)) goto bad;
                            if (tag == 15u) {
                                uint32_t ext;
                                if (y == 0 || !qn_get(&br, 1, &ext) || ext != 1u) goto bad;
                                if (!qn_get(&br, 4, &tag) || tag == 15u) goto bad;
                                if (!qn_gh_get(&br, (int)tag, (int)rem, ghflags, cur, up, x)) goto bad;
                            } else if (!qn_gh_get(&br, (int)tag, (int)rem, ghflags, cur, 0, x)) {
                                goto bad;
                            }
                        } else {
                            for (uint32_t j = 0; j < rem; j++) {
                                uint32_t v;
                                if (!qn_get(&br, 8, &v)) goto bad;
                                cur[x + j] = (uint8_t)v;
                            }
                        }
                        x = pw;
                        break;
                    }
                    {
                        uint32_t tag;
                        if (!qn_get(&br, 4, &tag)) goto bad;
                        if (tag == 15u) {
                            uint32_t ext;
                            if (!qn_get(&br, 1, &ext)) goto bad;
                            if (ext == 0u) {
                                uint32_t cm1, cnt;
                                if (!qn_get(&br, 8, &cm1)) goto bad;
                                cnt = cm1 + 1u;
                                if (cnt > (pw - x) / 16u) goto bad;
                                {
                                    int prev = x == 0 ? 0 : cur[x - 1];
                                    for (uint32_t i = 0; i < cnt; i++) {
                                        memset(cur + x, prev, 16);
                                        x += 16u;
                                    }
                                }
                            } else {
                                uint32_t bt;
                                if (y == 0) goto bad;
                                if (!qn_get(&br, 4, &bt) || bt == 15u) goto bad;
                                if (!qn_gh_get(&br, (int)bt, 16, ghflags, cur, up, x)) goto bad;
                                x += 16u;
                            }
                        } else {
                            if (!qn_gh_get(&br, (int)tag, 16, ghflags, cur, 0, x)) goto bad;
                            x += 16u;
                        }
                    }
                }
            }
        }
    }
    if (br.pos != bits) goto bad;
    d->width = w; d->height = h; d->format = qna ? QOI_NEXT_YUVA420P : QOI_NEXT_I420;
    d->colorspace = 0; d->flags = qna ? 1u : flags;
    return out;
bad:
    free(out);
    return 0;
}

/* ---- public whole-image API ---- */
uint8_t *qoi_next_encode(const void *pixels, const qoi_next_desc *d, size_t *out_size) {
    if (!pixels || !d || !out_size || d->width == 0 || d->height == 0) return 0;
    if (d->format == QOI_NEXT_RGB || d->format == QOI_NEXT_RGBA) {
        int chan = d->format == QOI_NEXT_RGBA ? 4 : 3;
        if ((uint64_t)d->width * d->height * (uint32_t)chan > (uint64_t)(size_t)-1) return 0;
        return qn_rgbx_encode((const uint8_t *)pixels, d->width, d->height, chan, out_size);
    }
    if (d->format == QOI_NEXT_I420 || d->format == QOI_NEXT_YUVA420P) {
        return qn_yuvx_encode((const uint8_t *)pixels, d->width, d->height, d->flags,
                              d->format == QOI_NEXT_YUVA420P ? 4 : 3, out_size);
    }
    return 0;
}

void *qoi_next_decode(const uint8_t *stream, size_t size, qoi_next_desc *d, uint32_t out_format) {
    uint8_t *p = 0;
    if (!stream || !d) return 0;
    memset(d, 0, sizeof *d);
    if (size >= 4u && memcmp(stream, "QNRG", 4) == 0) p = qn_rgbx_decode(stream, size, 3, d);
    else if (size >= 8u && memcmp(stream, "QNA9", 4) == 0) p = stream[5] == 0 ? qn_rgbx_decode(stream, size, 4, d) : qn_yuvx_decode(stream, size, 4, d);
    else if (size >= 4u && memcmp(stream, "QNY9", 4) == 0) p = qn_yuvx_decode(stream, size, 3, d);
    if (!p) return 0;
    if (out_format != QOI_NEXT_KEEP && out_format != d->format) { free(p); return 0; }
    return p;
}

#endif /* QOI_NEXT_IMPLEMENTATION */