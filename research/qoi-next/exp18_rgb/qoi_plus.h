/* qoi_plus.h - QOI-Plus single-pass RGB24/RGBA32 codec (C99 reference).
 * Container: "QP" magic (2B), channels (1B: 3/4), reserved 0 (1B), LE32 width,
 * LE32 height (12 bytes). No trailer/CRC; decode requires exact consumption.
 * Op table, predictor, hash and cache rules: REPORT.md section 1. */
#ifndef QOI_PLUS_H
#define QOI_PLUS_H
#include <stddef.h>
#include <stdint.h>
#define QOI_PLUS_HEADER_SIZE 12u
size_t qoi_plus_encode(const void *pixels, uint32_t width, uint32_t height, unsigned channels, void *out, size_t out_cap);
size_t qoi_plus_decode(const void *data, size_t size, void *out, size_t out_cap);
#endif

#ifdef QOI_PLUS_IMPLEMENTATION
#include <string.h>
/* 0 = AVG predictor (final format); 1 = AVG-Edge (ablation variant only). */
#ifndef QOI_PLUS_EDGE
#define QOI_PLUS_EDGE 0
#endif

static inline int qp_dims_ok(uint32_t w, uint32_t h) { return w != 0u && h != 0u && (uint64_t)w * h <= 400000000u; }
static inline uint32_t qp_get32(const unsigned char *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static inline uint32_t qp_hash(uint32_t v) { return ((v ^ (v >> 16)) * 0x45D9F3Bu) >> 26; }

static inline uint32_t qp_load(const unsigned char *p, unsigned ch) {
    uint32_t v = qp_get32(p);
    return ch == 4u ? v : (v & 0x00FFFFFFu) | 0xFF000000u;
}

static inline uint32_t qp_load_at(const unsigned char *src, size_t idx, unsigned ch, size_t total) {
    const unsigned char *p = src + idx * ch;
    if (ch == 4u || idx + 1u < total) return qp_load(p, ch);
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | 0xFF000000u;
}

static inline void qp_put4(unsigned char *p, uint32_t v) {
#if defined(__BYTE_ORDER__) && (__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__)
    memcpy(p, &v, 4u);
#else
    p[0] = (unsigned char)v;
    p[1] = (unsigned char)(v >> 8);
    p[2] = (unsigned char)(v >> 16);
    p[3] = (unsigned char)(v >> 24);
#endif
}

static inline void qp_store(unsigned char *p, uint32_t v, unsigned ch, int last) {
    if (ch == 4u || !last) {
        qp_put4(p, v);
    } else {
        p[0] = (unsigned char)v;
        p[1] = (unsigned char)(v >> 8);
        p[2] = (unsigned char)(v >> 16);
    }
}

static inline void qp_fill(unsigned char *d, uint32_t v, size_t n, unsigned ch, int tail) {
    if (ch == 4u) {
        while (n >= 2u) {
            qp_put4(d, v);
            qp_put4(d + 4u, v);
            d += 8;
            n -= 2u;
        }
        if (n != 0u) qp_put4(d, v);
        return;
    }
    if (tail && n != 0u) n--;
    while (n != 0u) {
        qp_put4(d, v);
        d += 3;
        n--;
    }
    if (tail) {
        d[0] = (unsigned char)v;
        d[1] = (unsigned char)(v >> 8);
        d[2] = (unsigned char)(v >> 16);
    }
}

static inline unsigned char *qp_bytes(unsigned char *p, uint32_t v, unsigned n) {
    while (n-- != 0u) {
        *p++ = (unsigned char)v;
        v >>= 8;
    }
    return p;
}

static inline uint32_t qp_pred(uint32_t l, uint32_t u, uint32_t ul) {
    uint32_t av = ((l & u) + (((l ^ u) & 0x00FEFEFEu) >> 1)) & 0x00FFFFFFu;
#if QOI_PLUS_EDGE
    uint32_t lm = l & 0x00FFFFFFu, um = u & 0x00FFFFFFu, ulm = ul & 0x00FFFFFFu;
    return um == ulm ? lm : (lm == ulm ? um : av);
#else
    (void)ul;
    return av;
#endif
}

static inline uint32_t qp_add3(uint32_t p, int dr, int dg, int db) {
    uint32_t r = (uint32_t)(((int)(p & 0xFFu) + dr) & 0xFF);
    uint32_t g = (uint32_t)(((int)((p >> 8) & 0xFFu) + dg) & 0xFF);
    uint32_t b = (uint32_t)(((int)((p >> 16) & 0xFFu) + db) & 0xFF);
    return r | (g << 8) | (b << 16);
}

#if defined(__GNUC__)
#define QP_FORCE_INLINE static inline __attribute__((always_inline))
#else
#define QP_FORCE_INLINE static inline
#endif

static inline uint32_t qp_dec_pred(const unsigned char *dst, uint32_t w, unsigned ch, size_t pos,
                            uint32_t x, uint32_t y, uint32_t prev) {
    if (y == 0u) return prev & 0x00FFFFFFu;
#if QOI_PLUS_EDGE
    return qp_pred(prev, qp_load(dst + (pos - w) * ch, ch),
                   x != 0u ? qp_load(dst + (pos - w - 1u) * ch, ch) : prev);
#else
    (void)x;
    return qp_pred(prev, qp_load(dst + (pos - w) * ch, ch), prev);
#endif
}

QP_FORCE_INLINE size_t qp_encode_core(const void *pixels, uint32_t width, uint32_t height,
                                      unsigned ch, void *out) {
    const unsigned char *src = (const unsigned char *)pixels;
    unsigned char *dst = (unsigned char *)out, *p;
    uint32_t cache[64], prev = 0xFF000000u, x = 0u, y = 0u;
    size_t total, pos = 0u;
    total = (size_t)width * height;
    memset(cache, 0, sizeof cache);
    cache[qp_hash(prev)] = prev;
    p = qp_bytes(dst, 0x51u | (0x50u << 8) | (ch << 16), 4u);
    p = qp_bytes(p, width, 4u);
    p = qp_bytes(p, height, 4u);
    while (pos < total) {
        uint32_t px = qp_load_at(src, pos, ch, total), u = 0u, ul = prev;
        if (px == prev) {
            size_t n = 1u, run;
            while (pos + n < total && qp_load_at(src, pos + n, ch, total) == prev) n++;
            for (run = n; run != 0u; ) {
                size_t k = run > 287u ? 287u : run;
                if (k <= 31u) *p++ = (unsigned char)(0xC0u + k - 1u);
                else p = qp_bytes(p, 0xDFu | ((k - 32u) << 8), 2u);
                run -= k;
            }
            pos += n;
            x = (uint32_t)(pos % width);
            y = (uint32_t)(pos / width);
            continue;
        }
        if (y != 0u) {
            u = qp_load(src + (pos - width) * ch, ch);
#if QOI_PLUS_EDGE
            ul = x != 0u ? qp_load(src + (pos - width - 1u) * ch, ch) : prev;
#endif
            if (px == u) {
                size_t n = 1u;
                while (x + n < width && qp_load_at(src, pos + n, ch, total) == qp_load(src + (pos - width + n) * ch, ch)) n++;
                if (n > 271u) n = 271u;
                if (n <= 15u) *p++ = (unsigned char)(0xE0u + n - 1u);
                else p = qp_bytes(p, 0xEFu | ((n - 16u) << 8), 2u);
                pos += n;
                prev = qp_load_at(src, pos - 1u, ch, total);
                x += (uint32_t)n;
                if (x == width) {
                    x = 0u;
                    y++;
                }
                continue;
            }
        }
        uint32_t h = qp_hash(px);
        if (cache[h] == px) {
            *p++ = (unsigned char)h;
        } else {
            uint32_t P = y == 0u ? (prev & 0x00FFFFFFu) : qp_pred(prev, u, ul);
            uint32_t ar = ((px & 0xFFu) - (P & 0xFFu)) & 0xFFu;
            uint32_t ag = (((px >> 8) & 0xFFu) - ((P >> 8) & 0xFFu)) & 0xFFu;
            uint32_t ab = (((px >> 16) & 0xFFu) - ((P >> 16) & 0xFFu)) & 0xFFu;
            if (ch == 4u && ((px ^ prev) & 0xFF000000u)) {
                uint32_t dgr = (ar - ag) & 0xFFu, dgb = (ab - ag) & 0xFFu;
                uint32_t tg = (ag + 8u) & 0xFFu, tr = (dgr + 4u) & 0xFFu, tb = (dgb + 4u) & 0xFFu;
                if (((px ^ prev) & 0x00FFFFFFu) == 0u) {
                    p = qp_bytes(p, 0xFCu | ((px >> 24) << 8), 2u);
                } else if (tg < 16u && tr < 8u && tb < 8u) {
                    uint32_t v = (tg << 6) | (tr << 3) | tb;
                        p = qp_bytes(p, (0xF8u | (v >> 8)) | ((v & 0xFFu) << 8) | ((px >> 8) & 0xFF0000u), 3u);
                } else {
                    p = qp_bytes(p, 0xFFu | (px << 8), 4u);
                    *p++ = (unsigned char)(px >> 24);
                }
            } else {
                uint32_t t = ((ar + 1u) & 0xFFu) | (((ag + 1u) & 0xFFu) << 8) | (((ab + 1u) & 0xFFu) << 16);
                if ((t & 0xFCFCFCu) == 0u) {
                    *p++ = (unsigned char)(0x40u | ((t << 4) & 0x30u) | ((t >> 6) & 0x0Cu) | ((t >> 16) & 3u));
                } else {
                    uint32_t dgr = (ar - ag) & 0xFFu, dgb = (ab - ag) & 0xFFu;
                    uint32_t tlg = (ag + 32u) & 0xFFu, tlr = (dgr + 8u) & 0xFFu, tlb = (dgb + 8u) & 0xFFu;
                    if (tlg < 64u && tlr < 16u && tlb < 16u) {
                        p = qp_bytes(p, (0x80u | tlg) | (((tlr << 4) | tlb) << 8), 2u);
                    } else {
                        uint32_t wg = (ag + 64u) & 0xFFu, wr = (dgr + 32u) & 0xFFu, wb = (dgb + 32u) & 0xFFu;
                        if (wg < 128u && wr < 64u && wb < 64u) {
                            uint32_t v = (wg << 12) | (wr << 6) | wb;
                            p = qp_bytes(p, (0xF0u | (v >> 16)) | (((v >> 8) & 0xFFu) << 8) | ((v & 0xFFu) << 16), 3u);
                        } else {
                            p = qp_bytes(p, 0xFEu | (px << 8), 4u);
                        }
                    }
                }
            }
            cache[h] = px;
        }
        prev = px;
        pos++;
        x++;
        if (x == width) {
            x = 0u;
            y++;
        }
    }
    return (size_t)(p - dst);
}

size_t qoi_plus_encode(const void *pixels, uint32_t width, uint32_t height, unsigned ch,
                       void *out, size_t out_cap) {
    if (!pixels || !out || (ch != 3u && ch != 4u) || !qp_dims_ok(width, height)) return 0u;
    if (out_cap < QOI_PLUS_HEADER_SIZE + (size_t)width * height * (ch + 1u)) return 0u;
    return ch == 3u ? qp_encode_core(pixels, width, height, 3u, out)
                    : qp_encode_core(pixels, width, height, 4u, out);
}

QP_FORCE_INLINE size_t qp_decode_core(const unsigned char *src, size_t size, unsigned char *dst,
                                      uint32_t w, size_t total, unsigned ch) {
    uint32_t cache[64], prev = 0xFF000000u, x = 0u, y = 0u;
    size_t pos = 0u, ip = QOI_PLUS_HEADER_SIZE;
    memset(cache, 0, sizeof cache);
    cache[qp_hash(prev)] = prev;
    while (pos < total) {
        unsigned b0;
        uint32_t px;
        if (ip >= size) return 0u;
        b0 = src[ip++];
        if (b0 < 0x40u) {
            px = cache[b0];
            if (ch == 3u) px |= 0xFF000000u;
        } else if (b0 < 0xC0u) {
            int dr, dg, db;
            if (b0 < 0x80u) {
                dr = (int)((b0 >> 4) & 3u) - 1;
                dg = (int)((b0 >> 2) & 3u) - 1;
                db = (int)(b0 & 3u) - 1;
            } else {
                uint32_t b1;
                if (ip >= size) return 0u;
                b1 = src[ip++];
                dg = (int)(b0 & 0x3Fu) - 32;
                dr = dg + (int)((b1 >> 4) & 15u) - 8;
                db = dg + (int)(b1 & 15u) - 8;
            }
            px = qp_add3(qp_dec_pred(dst, w, ch, pos, x, y, prev), dr, dg, db) | (prev & 0xFF000000u);
            cache[qp_hash(px)] = px;
        } else if (b0 < 0xE0u) {
            size_t n;
            if (b0 == 0xDFu) {
                if (ip >= size) return 0u;
                n = (size_t)src[ip++] + 32u;
            } else {
                n = (size_t)b0 - 0xBFu;
            }
            if (n > total - pos) return 0u;
            qp_fill(dst + pos * ch, prev, n, ch, pos + n == total);
            pos += n;
            x = (uint32_t)(pos % w);
            y = (uint32_t)(pos / w);
            continue;
        } else if (b0 < 0xF0u) {
            size_t n;
            if (y == 0u) return 0u;
            if (b0 == 0xEFu) {
                if (ip >= size) return 0u;
                n = (size_t)src[ip++] + 16u;
            } else {
                n = (size_t)b0 - 0xDFu;
            }
            if (n > (size_t)w - x) return 0u;
            memcpy(dst + pos * ch, dst + (pos - w) * ch, n * ch);
            pos += n;
            x += (uint32_t)n;
            if (x == w) {
                x = 0u;
                y++;
            }
            prev = qp_load_at(dst, pos - 1u, ch, total);
            continue;
        } else {
            uint32_t a = prev & 0xFF000000u;
            int dr, dg, db;
            if (b0 < 0xFCu) {
                uint32_t raw, v;
                int is_a = b0 >= 0xF8u;
                if (size - ip < 2u || (is_a && ch != 4u)) return 0u;
                raw = ((b0 & 7u) << 16) | ((uint32_t)src[ip] << 8) | src[ip + 1];
                ip += 2u;
                v = is_a ? raw >> 8 : raw;
                dg = (int)((v >> (is_a ? 6 : 12)) & (is_a ? 15u : 0x7Fu)) - (is_a ? 8 : 64);
                dr = dg + (int)((v >> (is_a ? 3 : 6)) & (is_a ? 7u : 0x3Fu)) - (is_a ? 4 : 32);
                db = dg + (int)(v & (is_a ? 7u : 0x3Fu)) - (is_a ? 4 : 32);
                px = qp_add3(qp_dec_pred(dst, w, ch, pos, x, y, prev), dr, dg, db) |
                     (is_a ? ((raw & 0xFFu) << 24) : a);
            } else if (b0 == 0xFCu) {
                if (ch != 4u || ip >= size) return 0u;
                px = (prev & 0x00FFFFFFu) | ((uint32_t)src[ip++] << 24);
            } else if (b0 == 0xFEu) {
                if (size - ip < 3u) return 0u;
                px = (prev & 0xFF000000u) | src[ip] | ((uint32_t)src[ip + 1] << 8) | ((uint32_t)src[ip + 2] << 16);
                ip += 3u;
            } else if (b0 == 0xFFu) {
                if (ch != 4u || size - ip < 4u) return 0u;
                px = qp_get32(src + ip);
                ip += 4u;
            } else {
                return 0u;
            }
            cache[qp_hash(px)] = px;
        }
        qp_store(dst + pos * ch, px, ch, pos + 1u == total);
        prev = px;
        pos++;
        x++;
        if (x == w) {
            x = 0u;
            y++;
        }
    }
    if (ip != size) return 0u;
    return total * ch;
}

size_t qoi_plus_decode(const void *data, size_t size, void *out, size_t out_cap) {
    const unsigned char *src = (const unsigned char *)data;
    uint32_t w, h;
    unsigned ch;
    size_t total;
    if (!src || !out || size < QOI_PLUS_HEADER_SIZE) return 0u;
    ch = src[2];
    w = qp_get32(src + 4);
    h = qp_get32(src + 8);
    if ((qp_get32(src) & 0xFF00FFFFu) != 0x00005051u || (ch != 3u && ch != 4u) ||
        !qp_dims_ok(w, h)) return 0u;
    total = (size_t)w * h;
    if (total * ch > out_cap) return 0u;
    return ch == 3u ? qp_decode_core(src, size, (unsigned char *)out, w, total, 3u)
                    : qp_decode_core(src, size, (unsigned char *)out, w, total, 4u);
}
#endif
