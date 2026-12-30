/* qoi_unified.h - ablation copy: QOI-Plus RGB24/RGBA32 core only (YUV traits/planar444/view
 * model 1 removed from the frozen release22 core). RGB/RGBA streams stay byte-identical. */
#ifndef QOI_UNIFIED_H
#define QOI_UNIFIED_H
#include <stddef.h>
#include <stdint.h>
#define QPU_HEADER_SIZE 12u
#define QPU_MODEL_RGB 0u
typedef struct {
    unsigned char *plane[4];
    size_t stride[4];
    unsigned char step[4];
    unsigned char offset[4];
    unsigned char channels;
} qpu_view;
size_t qpu_encode(const void *pixels, uint32_t width, uint32_t height, unsigned channels,
                  void *out, size_t out_cap);
size_t qpu_decode(const void *data, size_t size, void *out, size_t out_cap);
size_t qpu_encode_view(const qpu_view *view, uint32_t width, uint32_t height,
                       void *out, size_t out_cap);
size_t qpu_decode_view(const void *data, size_t size, const qpu_view *view,
                       uint32_t width, uint32_t height);
#endif

#ifdef QOI_UNIFIED_IMPLEMENTATION
#include <string.h>
#if defined(__GNUC__)
#define QP_FORCE_INLINE static inline __attribute__((always_inline))
#define QP_LIKELY(x) __builtin_expect(!!(x), 1)
#else
#define QP_FORCE_INLINE static inline
#define QP_LIKELY(x) (x)
#endif
QP_FORCE_INLINE int qpu_dims_ok(uint32_t w, uint32_t h) {
    return w != 0u && h != 0u && (uint64_t)w * h <= 400000000u;
}
QP_FORCE_INLINE uint32_t qpu_get32(const unsigned char *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
QP_FORCE_INLINE void qpu_put4(unsigned char *p, uint32_t v) {
#if defined(__BYTE_ORDER__) && (__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__)
    memcpy(p, &v, 4u);
#else
    p[0] = (unsigned char)v;
    p[1] = (unsigned char)(v >> 8);
    p[2] = (unsigned char)(v >> 16);
    p[3] = (unsigned char)(v >> 24);
#endif
}
QP_FORCE_INLINE unsigned char *qpu_bytes(unsigned char *p, uint32_t v, unsigned n) {
    while (n-- != 0u) {
        *p++ = (unsigned char)v;
        v >>= 8;
    }
    return p;
}
QP_FORCE_INLINE uint32_t qpu_hash(uint32_t v) {
    return ((v ^ (v >> 16)) * 0x45D9F3Bu) >> 26;
}
/* SWAR per-channel average (AVG predictor). */
QP_FORCE_INLINE uint32_t qpu_pred(uint32_t l, uint32_t u) {
    return (l & u) + (((l ^ u) & 0x00FEFEFEu) >> 1);
}
/* SWAR bytewise add modulo 256 without cross-byte carries. */
QP_FORCE_INLINE uint32_t qpu_pack_add(uint32_t a, uint32_t b) {
    return ((a & 0x007F7F7Fu) + (b & 0x007F7F7Fu)) ^ ((a ^ b) & 0x00808080u);
}
/* ---- logical pixel adapters: tight packed RGB24 / RGBA32 */
QP_FORCE_INLINE uint32_t qpu_load_rgb(const unsigned char *src, size_t idx, size_t total) {
    const unsigned char *p = src + idx * 3u;
    if (idx + 1u < total) return qpu_get32(p) | 0xFF000000u;
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | 0xFF000000u;
}
QP_FORCE_INLINE unsigned char *qpu_store_rgb_ptr(unsigned char *dp, const unsigned char *last, uint32_t v) {
    if (dp == last) {
        dp[0] = (unsigned char)v;
        dp[1] = (unsigned char)(v >> 8);
        dp[2] = (unsigned char)(v >> 16);
    } else {
        qpu_put4(dp, v);
    }
    return dp + 3u;
}
QP_FORCE_INLINE unsigned char *qpu_store_rgba_ptr(unsigned char *dp, uint32_t v) {
    qpu_put4(dp, v);
    return dp + 4u;
}
QP_FORCE_INLINE unsigned char *qpu_fill_rgb_ptr(unsigned char *d, size_t n, const unsigned char *dend, uint32_t v) {
    unsigned tail = d + n * 3u == dend ? 1u : 0u;
    if (tail != 0u) n--;
    while (n != 0u) {
        qpu_put4(d, v);
        d += 3u;
        n--;
    }
    if (tail != 0u) {
        d[0] = (unsigned char)v;
        d[1] = (unsigned char)(v >> 8);
        d[2] = (unsigned char)(v >> 16);
        d += 3u;
    }
    return d;
}
QP_FORCE_INLINE unsigned char *qpu_fill_rgba_ptr(unsigned char *d, size_t n, uint32_t v) {
    while (n >= 2u) {
        qpu_put4(d, v);
        qpu_put4(d + 4u, v);
        d += 8u;
        n -= 2u;
    }
    if (n != 0u) {
        qpu_put4(d, v);
        d += 4u;
    }
    return d;
}
QP_FORCE_INLINE unsigned char *qpu_upcopy_ptr(unsigned char *dp, size_t n, size_t stride, unsigned ch) {
    memcpy(dp, dp - stride, n * ch);
    return dp + n * ch;
}
QP_FORCE_INLINE int qpu_packed_up_ok(unsigned char **row_end, const unsigned char *dp, size_t stride,
                                     size_t n, unsigned ch) {
    while (dp >= *row_end) *row_end += stride;
    return n * ch <= (size_t)(*row_end - dp);
}
/* ---- logical pixel adapters: generic channel-offset view (all 4:4:4 layouts) */
QP_FORCE_INLINE unsigned char *qpu_view_addr(const qpu_view *vw, unsigned k, uint32_t x, size_t y) {
    return vw->plane[k] + y * vw->stride[k] + (size_t)x * vw->step[k] + vw->offset[k];
}
QP_FORCE_INLINE uint32_t qpu_view_load_xy(const qpu_view *vw, uint32_t x, size_t y) {
    uint32_t v = (uint32_t)*qpu_view_addr(vw, 0u, x, y);
    v |= (uint32_t)*qpu_view_addr(vw, 1u, x, y) << 8;
    v |= (uint32_t)*qpu_view_addr(vw, 2u, x, y) << 16;
    if (vw->channels == 4u) v |= (uint32_t)*qpu_view_addr(vw, 3u, x, y) << 24;
    else v |= 0xFF000000u;
    return v;
}
QP_FORCE_INLINE uint32_t qpu_view_load_at(const qpu_view *vw, size_t pos, uint32_t w) {
    size_t y = pos / w;
    return qpu_view_load_xy(vw, (uint32_t)(pos - y * w), y);
}
QP_FORCE_INLINE void qpu_view_store_xy(const qpu_view *vw, uint32_t x, size_t y, uint32_t v) {
    *qpu_view_addr(vw, 0u, x, y) = (unsigned char)v;
    *qpu_view_addr(vw, 1u, x, y) = (unsigned char)(v >> 8);
    *qpu_view_addr(vw, 2u, x, y) = (unsigned char)(v >> 16);
    if (vw->channels == 4u) *qpu_view_addr(vw, 3u, x, y) = (unsigned char)(v >> 24);
}
QP_FORCE_INLINE void qpu_view_fill_xy(const qpu_view *vw, uint32_t x, size_t y, uint32_t w, size_t n,
                                      uint32_t v) {
    while (n != 0u) {
        *qpu_view_addr(vw, 0u, x, y) = (unsigned char)v;
        *qpu_view_addr(vw, 1u, x, y) = (unsigned char)(v >> 8);
        *qpu_view_addr(vw, 2u, x, y) = (unsigned char)(v >> 16);
        if (vw->channels == 4u) *qpu_view_addr(vw, 3u, x, y) = (unsigned char)(v >> 24);
        n--;
        x++;
        if (x == w) {
            x = 0u;
            y++;
        }
    }
}
QP_FORCE_INLINE void qpu_view_upcopy_xy(const qpu_view *vw, uint32_t x, size_t y, uint32_t w, size_t n) {
    while (n != 0u) {
        unsigned k;
        for (k = 0; k < vw->channels; k++) {
            unsigned char *d = qpu_view_addr(vw, k, x, y);
            *d = *(d - vw->stride[k]);
        }
        n--;
        x++;
        if (x == w) {
            x = 0u;
            y++;
        }
    }
}
/* ---- trait transforms: RGB (G-relative), biased fields */
QP_FORCE_INLINE uint32_t qpu_dd_luma_rgb(uint32_t q, uint32_t t1, uint32_t t2) {
    uint32_t raw = (q + t1) | (q << 8) | ((q + t2) << 16);
    return (raw + 0x00586058u) ^ 0x00808080u;
}
QP_FORCE_INLINE uint32_t qpu_dd_wide_rgb(uint32_t q, uint32_t t1, uint32_t t2) {
    uint32_t raw = (q + t1) | (q << 8) | ((q + t2) << 16);
    return qpu_pack_add(raw, 0x00A0C0A0u);
}
QP_FORCE_INLINE uint32_t qpu_dd_luma_a_rgb(uint32_t q, uint32_t t1, uint32_t t2) {
    uint32_t raw = (q + t1) | (q << 8) | ((q + t2) << 16);
    return (raw + 0x00747874u) ^ 0x00808080u;
}
/* ---- 1. tight packed RGB24 / RGBA32 (shared hooks, QPU_CH selects 3/4 channels) */
#define QPU_ENC_SIG (const void *pixels, uint32_t width, uint32_t height, void *out)
#define QPU_DEC_SIG (const unsigned char *src, size_t size, unsigned char *dst, uint32_t width, uint32_t height)
#define QPU_ENC_LOAD_AT(i, total) \
    ((QPU_CH == 4u) ? qpu_get32((const unsigned char *)(pixels) + (i) * 4u) \
                    : qpu_load_rgb((const unsigned char *)(pixels), (i), (total)))
#define QPU_ENC_LOAD_POS(i) \
    ((QPU_CH == 4u) ? qpu_get32((const unsigned char *)(pixels) + (i) * 4u) \
                    : (qpu_get32((const unsigned char *)(pixels) + (i) * 3u) | 0xFF000000u))
#define QPU_DEC_STATE unsigned char *dp = dst, *dend = dst + total * QPU_CH; \
    unsigned char *row1 = dst + (size_t)width * QPU_CH; \
    size_t stride = (size_t)width * QPU_CH; \
    unsigned char *row_end = row1;
#define QPU_DEC_ADVANCE(n)
#define QPU_DEC_MORE (dp < dend)
#define QPU_DEC_HAS_UP (dp >= row1)
#define QPU_DEC_RUN_OK(n) ((n) * QPU_CH <= (size_t)(dend - dp))
#define QPU_DEC_UP_VALUE qpu_get32(dp - stride)
#define QPU_DEC_UPCOPY(n) (dp = qpu_upcopy_ptr(dp, (n), stride, QPU_CH))
#define QPU_DEC_STORE(px) \
    (dp = ((QPU_CH == 4u) ? qpu_store_rgba_ptr(dp, (px)) : qpu_store_rgb_ptr(dp, dend - 3u, (px))))
#define QPU_DEC_RUN(n) \
    (dp = ((QPU_CH == 4u) ? qpu_fill_rgba_ptr(dp, (n), prev) : qpu_fill_rgb_ptr(dp, (n), dend, prev)))
#define QPU_DEC_AFTER_UP ((QPU_CH == 4u) ? qpu_get32(dp - 4u) : (qpu_get32(dp - 3u) | 0xFF000000u))
#define QPU_DEC_UP_OK(n) qpu_packed_up_ok(&row_end, dp, stride, (n), QPU_CH)
#define QPU_LINKAGE QP_FORCE_INLINE
#define QPU_ENC_FN qpu_enc_rgb24
#define QPU_DEC_FN qpu_dec_rgb24
#define QPU_CH 3u
#define QPU_INIT 0xFF000000u
#include "qoi_unified_core.h"
#define QPU_ENC_FN qpu_enc_rgba32
#define QPU_DEC_FN qpu_dec_rgba32
#define QPU_CH 4u
#define QPU_INIT 0xFF000000u
#include "qoi_unified_core.h"
#undef QPU_ENC_SIG
#undef QPU_DEC_SIG
#undef QPU_ENC_LOAD_AT
#undef QPU_ENC_LOAD_POS
#undef QPU_DEC_STATE
#undef QPU_DEC_ADVANCE
#undef QPU_DEC_MORE
#undef QPU_DEC_HAS_UP
#undef QPU_DEC_RUN_OK
#undef QPU_DEC_UP_VALUE
#undef QPU_DEC_UPCOPY
#undef QPU_DEC_STORE
#undef QPU_DEC_RUN
#undef QPU_DEC_AFTER_UP
#undef QPU_DEC_UP_OK
#undef QPU_LINKAGE
/* ---- 3. generic channel-offset view (non-hot; decode advances x/y, encode divides) */
#define QPU_LINKAGE static
#define QPU_ENC_SIG (const qpu_view *vw, uint32_t width, uint32_t height, void *out)
#define QPU_DEC_SIG (const unsigned char *src, size_t size, const qpu_view *vw, uint32_t width, uint32_t height)
#define QPU_ENC_LOAD_AT(i, total) qpu_view_load_at(vw, (i), width)
#define QPU_ENC_LOAD_POS(i) qpu_view_load_at(vw, (i), width)
#define QPU_DEC_STATE size_t pos = 0u; uint32_t vx = 0u; size_t vy = 0u;
#define QPU_DEC_ADVANCE(n) do { pos += (n); vx += (uint32_t)(n); \
    if (vx >= width) { vy += vx / width; vx %= width; } } while (0)
#define QPU_DEC_MORE (pos < total)
#define QPU_DEC_HAS_UP (vy > 0u)
#define QPU_DEC_RUN_OK(n) ((n) <= total - pos)
#define QPU_DEC_UP_VALUE qpu_view_load_xy(vw, vx, vy - 1u)
#define QPU_DEC_STORE(px) qpu_view_store_xy(vw, vx, vy, (px))
#define QPU_DEC_RUN(n) qpu_view_fill_xy(vw, vx, vy, width, (n), prev)
#define QPU_DEC_UPCOPY(n) qpu_view_upcopy_xy(vw, vx, vy, width, (n))
#define QPU_DEC_UP_OK(n) ((n) <= (size_t)width - vx)
#define QPU_DEC_AFTER_UP qpu_view_load_at(vw, pos - 1u, width)
#define QPU_ENC_FN qpu_enc_v_rgb3
#define QPU_DEC_FN qpu_dec_v_rgb3
#define QPU_CH 3u
#define QPU_INIT 0xFF000000u
#include "qoi_unified_core.h"
#define QPU_ENC_FN qpu_enc_v_rgb4
#define QPU_DEC_FN qpu_dec_v_rgb4
#define QPU_CH 4u
#define QPU_INIT 0xFF000000u
#include "qoi_unified_core.h"
#undef QPU_ENC_SIG
#undef QPU_DEC_SIG
#undef QPU_ENC_LOAD_AT
#undef QPU_ENC_LOAD_POS
#undef QPU_DEC_STATE
#undef QPU_DEC_ADVANCE
#undef QPU_DEC_MORE
#undef QPU_DEC_HAS_UP
#undef QPU_DEC_RUN_OK
#undef QPU_DEC_UP_VALUE
#undef QPU_DEC_UPCOPY
#undef QPU_DEC_STORE
#undef QPU_DEC_RUN
#undef QPU_DEC_AFTER_UP
#undef QPU_DEC_UP_OK
#undef QPU_LINKAGE
/* ---- container parsing and public API */
static int qpu_parse(const void *data, size_t size, uint32_t *w, uint32_t *h, unsigned *ch) {
    const unsigned char *s = (const unsigned char *)data;
    if (!s || size < QPU_HEADER_SIZE) return 0;
    if (s[0] != 0x51u || s[1] != 0x50u) return 0;
    if (s[2] != 3u && s[2] != 4u) return 0;
    if (s[3] != QPU_MODEL_RGB) return 0;
    *ch = s[2];
    *w = qpu_get32(s + 4);
    *h = qpu_get32(s + 8);
    return qpu_dims_ok(*w, *h);
}
size_t qpu_encode(const void *pixels, uint32_t width, uint32_t height, unsigned channels,
                  void *out, size_t out_cap) {
    size_t total;
    if (!pixels || !out || (channels != 3u && channels != 4u) || !qpu_dims_ok(width, height)) return 0u;
    total = (size_t)width * height;
    if (out_cap < QPU_HEADER_SIZE + total * (channels + 1u)) return 0u;
    if (channels == 3u) return qpu_enc_rgb24(pixels, width, height, out);
    return qpu_enc_rgba32(pixels, width, height, out);
}
size_t qpu_decode(const void *data, size_t size, void *out, size_t out_cap) {
    uint32_t w, h;
    unsigned ch;
    size_t total;
    if (!out || !qpu_parse(data, size, &w, &h, &ch)) return 0u;
    total = (size_t)w * h;
    if (total * ch > out_cap) return 0u;
    if (ch == 3u) return qpu_dec_rgb24((const unsigned char *)data, size, (unsigned char *)out, w, h)
                           ? total * 3u : 0u;
    return qpu_dec_rgba32((const unsigned char *)data, size, (unsigned char *)out, w, h)
               ? total * 4u : 0u;
}
static int qpu_view_ok(const qpu_view *view) {
    unsigned k;
    if (!view || (view->channels != 3u && view->channels != 4u)) return 0;
    for (k = 0; k < view->channels; k++) {
        if (!view->plane[k] || view->step[k] == 0u) return 0;
    }
    return 1;
}
size_t qpu_encode_view(const qpu_view *view, uint32_t width, uint32_t height,
                       void *out, size_t out_cap) {
    size_t total;
    if (!out || !qpu_view_ok(view) || !qpu_dims_ok(width, height)) return 0u;
    total = (size_t)width * height;
    if (out_cap < QPU_HEADER_SIZE + total * (view->channels + 1u)) return 0u;
    if (view->channels == 3u) return qpu_enc_v_rgb3(view, width, height, out);
    return qpu_enc_v_rgb4(view, width, height, out);
}
size_t qpu_decode_view(const void *data, size_t size, const qpu_view *view,
                       uint32_t width, uint32_t height) {
    uint32_t w, h;
    unsigned ch;
    if (!qpu_view_ok(view) || !qpu_parse(data, size, &w, &h, &ch)) return 0u;
    if (w != width || h != height || ch != view->channels) return 0u;
    {
        size_t total = (size_t)w * h * ch;
        if (ch == 3u) return qpu_dec_v_rgb3((const unsigned char *)data, size, view, w, h) ? total : 0u;
        return qpu_dec_v_rgb4((const unsigned char *)data, size, view, w, h) ? total : 0u;
    }
}
#undef QP_FORCE_INLINE
#undef QP_LIKELY
#endif
