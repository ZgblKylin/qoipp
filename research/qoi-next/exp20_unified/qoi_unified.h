/* qoi_unified.h - unified QOI-Plus trait core + 4:4:4 layout/API layer (C99 reference prototype).
 * Logical models: RGB24, RGBA32, I444 (YUV 4:4:4 planar) and YUVA444P (YUV 4:4:4 + alpha).
 * Trait switches (compile-time, one core template): RGB green-relative LUMA vs YUV identity
 * transform, initial pixel RGB(0,0,0,255) vs YUV(0,128,128,255), 3/4 channels. Container:
 * "QP", channels (3/4), model (0=RGB, 1=YUV 4:4:4), LE32 width, LE32 height (12 bytes).
 * RGB/RGBA streams are byte-identical to research/qoi-next/exp19_rgb/qoi_plus.h.
 * Layout layer: fast tight packed RGB/RGBA, fast tight planar I444/YUVA444P, and qpu_view
 * channel-offset table (planes, strides, pixel steps, offsets) for other 4:4:4 layouts.
 * 4:2:0 is intentionally outside this core; see REPORT.md. */
#ifndef QOI_UNIFIED_H
#define QOI_UNIFIED_H
#include <stddef.h>
#include <stdint.h>
#define QPU_HEADER_SIZE 12u
#define QPU_MODEL_RGB 0u
#define QPU_MODEL_YUV444 1u
typedef struct {
    unsigned char *plane[4];
    size_t stride[4];
    unsigned char step[4];
    unsigned char offset[4];
    unsigned char channels;
    unsigned char model;
} qpu_view;
size_t qpu_encode(const void *pixels, uint32_t width, uint32_t height, unsigned channels,
                  void *out, size_t out_cap);
size_t qpu_decode(const void *data, size_t size, void *out, size_t out_cap);
size_t qpu_encode_planar444(const unsigned char *y, const unsigned char *u, const unsigned char *v,
                            const unsigned char *a, uint32_t width, uint32_t height,
                            void *out, size_t out_cap);
size_t qpu_decode_planar444(const void *data, size_t size, unsigned char *y, unsigned char *u,
                            unsigned char *v, unsigned char *a, uint32_t width, uint32_t height);
size_t qpu_encode_view(const qpu_view *view, uint32_t width, uint32_t height,
                       void *out, size_t out_cap);
size_t qpu_decode_view(const void *data, size_t size, const qpu_view *view,
                       uint32_t width, uint32_t height);
#endif

#ifdef QOI_UNIFIED_IMPLEMENTATION
#include <string.h>
#if defined(__GNUC__)
#define QP_FORCE_INLINE static inline __attribute__((always_inline))
#else
#define QP_FORCE_INLINE static inline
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
/* ---- logical pixel adapters: tight planar I444 / YUVA444P (pa==NULL = 3 channels) */
QP_FORCE_INLINE uint32_t qpu_planar_load(const unsigned char *py, const unsigned char *pu,
                                        const unsigned char *pv, const unsigned char *pa, size_t pos) {
    uint32_t v = (uint32_t)py[pos] | ((uint32_t)pu[pos] << 8) | ((uint32_t)pv[pos] << 16);
    if (pa) return v | ((uint32_t)pa[pos] << 24);
    return v | 0xFF000000u;
}
QP_FORCE_INLINE void qpu_planar_store(unsigned char *py, unsigned char *pu, unsigned char *pv,
                                      unsigned char *pa, size_t pos, uint32_t v) {
    py[pos] = (unsigned char)v;
    pu[pos] = (unsigned char)(v >> 8);
    pv[pos] = (unsigned char)(v >> 16);
    if (pa) pa[pos] = (unsigned char)(v >> 24);
}
QP_FORCE_INLINE void qpu_planar_fill(unsigned char *py, unsigned char *pu, unsigned char *pv,
                                     unsigned char *pa, size_t pos, size_t n, uint32_t v) {
    memset(py + pos, (int)(v & 0xFFu), n);
    memset(pu + pos, (int)((v >> 8) & 0xFFu), n);
    memset(pv + pos, (int)((v >> 16) & 0xFFu), n);
    if (pa) memset(pa + pos, (int)(v >> 24), n);
}
QP_FORCE_INLINE void qpu_planar_upcopy(unsigned char *py, unsigned char *pu, unsigned char *pv,
                                       unsigned char *pa, size_t pos, size_t n, uint32_t w) {
    memcpy(py + pos, py + pos - w, n);
    memcpy(pu + pos, pu + pos - w, n);
    memcpy(pv + pos, pv + pos - w, n);
    if (pa) memcpy(pa + pos, pa + pos - w, n);
}
/* ---- logical pixel adapters: generic channel-offset view (all 4:4:4 layouts) */
QP_FORCE_INLINE unsigned char *qpu_view_addr(const qpu_view *vw, unsigned k, size_t y, uint32_t x) {
    return vw->plane[k] + y * vw->stride[k] + (size_t)x * vw->step[k] + vw->offset[k];
}
QP_FORCE_INLINE uint32_t qpu_view_load_at(const qpu_view *vw, size_t pos, uint32_t w) {
    size_t y = pos / w;
    uint32_t x = (uint32_t)(pos - y * w);
    uint32_t v = (uint32_t)*qpu_view_addr(vw, 0u, y, x);
    v |= (uint32_t)*qpu_view_addr(vw, 1u, y, x) << 8;
    v |= (uint32_t)*qpu_view_addr(vw, 2u, y, x) << 16;
    if (vw->channels == 4u) v |= (uint32_t)*qpu_view_addr(vw, 3u, y, x) << 24;
    else v |= 0xFF000000u;
    return v;
}
QP_FORCE_INLINE void qpu_view_store_at(const qpu_view *vw, size_t pos, uint32_t w, uint32_t v) {
    size_t y = pos / w;
    uint32_t x = (uint32_t)(pos - y * w);
    *qpu_view_addr(vw, 0u, y, x) = (unsigned char)v;
    *qpu_view_addr(vw, 1u, y, x) = (unsigned char)(v >> 8);
    *qpu_view_addr(vw, 2u, y, x) = (unsigned char)(v >> 16);
    if (vw->channels == 4u) *qpu_view_addr(vw, 3u, y, x) = (unsigned char)(v >> 24);
}
QP_FORCE_INLINE void qpu_view_fill(const qpu_view *vw, size_t pos, uint32_t w, size_t n, uint32_t v) {
    size_t y = pos / w;
    uint32_t x = (uint32_t)(pos - y * w);
    while (n != 0u) {
        *qpu_view_addr(vw, 0u, y, x) = (unsigned char)v;
        *qpu_view_addr(vw, 1u, y, x) = (unsigned char)(v >> 8);
        *qpu_view_addr(vw, 2u, y, x) = (unsigned char)(v >> 16);
        if (vw->channels == 4u) *qpu_view_addr(vw, 3u, y, x) = (unsigned char)(v >> 24);
        n--;
        x++;
        if (x == w) {
            x = 0u;
            y++;
        }
    }
}
QP_FORCE_INLINE void qpu_view_upcopy(const qpu_view *vw, size_t pos, uint32_t w, size_t n) {
    size_t y = pos / w;
    uint32_t x = (uint32_t)(pos - y * w);
    while (n != 0u) {
        unsigned k;
        for (k = 0; k < vw->channels; k++) {
            unsigned char *d = qpu_view_addr(vw, k, y, x);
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
/* ---- trait transforms: RGB (G-relative) vs YUV (identity), biased fields */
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
QP_FORCE_INLINE uint32_t qpu_dd_luma_yuv(uint32_t q, uint32_t t1, uint32_t t2) {
    uint32_t raw = q | (t1 << 8) | (t2 << 16);
    return (raw + 0x00787860u) ^ 0x00808080u;
}
QP_FORCE_INLINE uint32_t qpu_dd_wide_yuv(uint32_t q, uint32_t t1, uint32_t t2) {
    uint32_t raw = q | (t1 << 8) | (t2 << 16);
    return qpu_pack_add(raw, 0x00E0E0C0u);
}
QP_FORCE_INLINE uint32_t qpu_dd_luma_a_yuv(uint32_t q, uint32_t t1, uint32_t t2) {
    uint32_t raw = q | (t1 << 8) | (t2 << 16);
    return (raw + 0x007C7C78u) ^ 0x00808080u;
}
/* ---- 1. RGB24 tight packed */
#define QPU_ENC_FN qpu_enc_rgb24
#define QPU_DEC_FN qpu_dec_rgb24
#define QPU_ENC_SIG (const void *pixels, uint32_t width, uint32_t height, void *out)
#define QPU_DEC_SIG (const unsigned char *src, size_t size, unsigned char *dst, uint32_t width, uint32_t height)
#define QPU_CH 3u
#define QPU_YUV 0u
#define QPU_INIT 0xFF000000u
#define QPU_ENC_LOAD_AT(i, total) qpu_load_rgb((const unsigned char *)(pixels), (i), (total))
#define QPU_ENC_LOAD_POS(i) (qpu_get32((const unsigned char *)(pixels) + (i) * 3u) | 0xFF000000u)
#include "qpu_dec_packed.h"
#define QPU_DEC_STORE(px) (dp = qpu_store_rgb_ptr(dp, dend - 3u, (px)))
#define QPU_DEC_RUN(n) (dp = qpu_fill_rgb_ptr(dp, (n), dend, prev))
#define QPU_DEC_AFTER_UP (qpu_get32(dp - 3u) | 0xFF000000u)
#define QPU_DD_LUMA(q, t1, t2) qpu_dd_luma_rgb((q), (t1), (t2))
#define QPU_DD_WIDE(q, t1, t2) qpu_dd_wide_rgb((q), (t1), (t2))
#include "qoi_unified_core.h"
#include "qoi_unified_reset.h"
/* ---- 2. RGBA32 tight packed */
#define QPU_ENC_FN qpu_enc_rgba32
#define QPU_DEC_FN qpu_dec_rgba32
#define QPU_ENC_SIG (const void *pixels, uint32_t width, uint32_t height, void *out)
#define QPU_DEC_SIG (const unsigned char *src, size_t size, unsigned char *dst, uint32_t width, uint32_t height)
#define QPU_CH 4u
#define QPU_YUV 0u
#define QPU_INIT 0xFF000000u
#define QPU_ENC_LOAD_AT(i, total) qpu_get32((const unsigned char *)(pixels) + (i) * 4u)
#define QPU_ENC_LOAD_POS(i) qpu_get32((const unsigned char *)(pixels) + (i) * 4u)
#include "qpu_dec_packed.h"
#define QPU_DEC_STORE(px) (dp = qpu_store_rgba_ptr(dp, (px)))
#define QPU_DEC_RUN(n) (dp = qpu_fill_rgba_ptr(dp, (n), prev))
#define QPU_DEC_AFTER_UP qpu_get32(dp - 4u)
#define QPU_DD_LUMA(q, t1, t2) qpu_dd_luma_rgb((q), (t1), (t2))
#define QPU_DD_WIDE(q, t1, t2) qpu_dd_wide_rgb((q), (t1), (t2))
#define QPU_DD_LUMA_A(q, t1, t2) qpu_dd_luma_a_rgb((q), (t1), (t2))
#include "qoi_unified_core.h"
#include "qoi_unified_reset.h"
/* ---- 3. I444 tight planar (Y, U, V) */
#define QPU_ENC_FN qpu_enc_i444
#define QPU_DEC_FN qpu_dec_i444
#define QPU_ENC_SIG (const unsigned char *py, const unsigned char *pu, const unsigned char *pv, \
                     uint32_t width, uint32_t height, void *out)
#define QPU_DEC_SIG (const unsigned char *src, size_t size, unsigned char *py, unsigned char *pu, \
                     unsigned char *pv, uint32_t width, uint32_t height)
#define QPU_CH 3u
#define QPU_YUV 1u
#define QPU_INIT 0xFF808000u
#define QPU_ENC_LOAD_AT(i, total) qpu_planar_load(py, pu, pv, 0, (i))
#define QPU_ENC_LOAD_POS(i) qpu_planar_load(py, pu, pv, 0, (i))
#define QPU_DEC_UP_VALUE qpu_planar_load(py, pu, pv, 0, (pos) - width)
#define QPU_DEC_STORE(px) qpu_planar_store(py, pu, pv, 0, pos, (px))
#define QPU_DEC_RUN(n) qpu_planar_fill(py, pu, pv, 0, pos, (n), prev)
#define QPU_DEC_UPCOPY(n) qpu_planar_upcopy(py, pu, pv, 0, pos, (n), width)
#define QPU_DEC_AFTER_UP qpu_planar_load(py, pu, pv, 0, pos - 1u)
#define QPU_DD_LUMA(q, t1, t2) qpu_dd_luma_yuv((q), (t1), (t2))
#define QPU_DD_WIDE(q, t1, t2) qpu_dd_wide_yuv((q), (t1), (t2))
#include "qpu_dec_pos.h"
#include "qoi_unified_core.h"
#include "qoi_unified_reset.h"
/* ---- 4. YUVA444P tight planar (Y, U, V, A) */
#define QPU_ENC_FN qpu_enc_yuva444p
#define QPU_DEC_FN qpu_dec_yuva444p
#define QPU_ENC_SIG (const unsigned char *py, const unsigned char *pu, const unsigned char *pv, \
                     const unsigned char *pa, uint32_t width, uint32_t height, void *out)
#define QPU_DEC_SIG (const unsigned char *src, size_t size, unsigned char *py, unsigned char *pu, \
                     unsigned char *pv, unsigned char *pa, uint32_t width, uint32_t height)
#define QPU_CH 4u
#define QPU_YUV 1u
#define QPU_INIT 0xFF808000u
#define QPU_ENC_LOAD_AT(i, total) qpu_planar_load(py, pu, pv, pa, (i))
#define QPU_ENC_LOAD_POS(i) qpu_planar_load(py, pu, pv, pa, (i))
#define QPU_DEC_UP_VALUE qpu_planar_load(py, pu, pv, pa, (pos) - width)
#define QPU_DEC_STORE(px) qpu_planar_store(py, pu, pv, pa, pos, (px))
#define QPU_DEC_RUN(n) qpu_planar_fill(py, pu, pv, pa, pos, (n), prev)
#define QPU_DEC_UPCOPY(n) qpu_planar_upcopy(py, pu, pv, pa, pos, (n), width)
#define QPU_DEC_AFTER_UP qpu_planar_load(py, pu, pv, pa, pos - 1u)
#define QPU_DD_LUMA(q, t1, t2) qpu_dd_luma_yuv((q), (t1), (t2))
#define QPU_DD_WIDE(q, t1, t2) qpu_dd_wide_yuv((q), (t1), (t2))
#define QPU_DD_LUMA_A(q, t1, t2) qpu_dd_luma_a_yuv((q), (t1), (t2))
#include "qpu_dec_pos.h"
#include "qoi_unified_core.h"
#include "qoi_unified_reset.h"
/* ---- 5. Generic view, RGB 3 channels */
#define QPU_ENC_FN qpu_enc_v_rgb3
#define QPU_DEC_FN qpu_dec_v_rgb3
#define QPU_ENC_SIG (const qpu_view *vw, uint32_t width, uint32_t height, void *out)
#define QPU_DEC_SIG (const unsigned char *src, size_t size, const qpu_view *vw, uint32_t width, uint32_t height)
#define QPU_CH 3u
#define QPU_YUV 0u
#define QPU_INIT 0xFF000000u
#define QPU_ENC_LOAD_AT(i, total) qpu_view_load_at(vw, (i), width)
#define QPU_ENC_LOAD_POS(i) qpu_view_load_at(vw, (i), width)
#define QPU_DEC_UP_VALUE qpu_view_load_at(vw, (pos) - width, width)
#define QPU_DEC_STORE(px) qpu_view_store_at(vw, pos, width, (px))
#define QPU_DEC_RUN(n) qpu_view_fill(vw, pos, width, (n), prev)
#define QPU_DEC_UPCOPY(n) qpu_view_upcopy(vw, pos, width, (n))
#define QPU_DEC_AFTER_UP qpu_view_load_at(vw, pos - 1u, width)
#define QPU_DD_LUMA(q, t1, t2) qpu_dd_luma_rgb((q), (t1), (t2))
#define QPU_DD_WIDE(q, t1, t2) qpu_dd_wide_rgb((q), (t1), (t2))
#include "qpu_dec_pos.h"
#include "qoi_unified_core.h"
#include "qoi_unified_reset.h"
/* ---- 6. Generic view, RGB 4 channels */
#define QPU_ENC_FN qpu_enc_v_rgb4
#define QPU_DEC_FN qpu_dec_v_rgb4
#define QPU_ENC_SIG (const qpu_view *vw, uint32_t width, uint32_t height, void *out)
#define QPU_DEC_SIG (const unsigned char *src, size_t size, const qpu_view *vw, uint32_t width, uint32_t height)
#define QPU_CH 4u
#define QPU_YUV 0u
#define QPU_INIT 0xFF000000u
#define QPU_ENC_LOAD_AT(i, total) qpu_view_load_at(vw, (i), width)
#define QPU_ENC_LOAD_POS(i) qpu_view_load_at(vw, (i), width)
#define QPU_DEC_UP_VALUE qpu_view_load_at(vw, (pos) - width, width)
#define QPU_DEC_STORE(px) qpu_view_store_at(vw, pos, width, (px))
#define QPU_DEC_RUN(n) qpu_view_fill(vw, pos, width, (n), prev)
#define QPU_DEC_UPCOPY(n) qpu_view_upcopy(vw, pos, width, (n))
#define QPU_DEC_AFTER_UP qpu_view_load_at(vw, pos - 1u, width)
#define QPU_DD_LUMA(q, t1, t2) qpu_dd_luma_rgb((q), (t1), (t2))
#define QPU_DD_WIDE(q, t1, t2) qpu_dd_wide_rgb((q), (t1), (t2))
#define QPU_DD_LUMA_A(q, t1, t2) qpu_dd_luma_a_rgb((q), (t1), (t2))
#include "qpu_dec_pos.h"
#include "qoi_unified_core.h"
#include "qoi_unified_reset.h"
/* ---- 7. Generic view, YUV 3 channels */
#define QPU_ENC_FN qpu_enc_v_yuv3
#define QPU_DEC_FN qpu_dec_v_yuv3
#define QPU_ENC_SIG (const qpu_view *vw, uint32_t width, uint32_t height, void *out)
#define QPU_DEC_SIG (const unsigned char *src, size_t size, const qpu_view *vw, uint32_t width, uint32_t height)
#define QPU_CH 3u
#define QPU_YUV 1u
#define QPU_INIT 0xFF808000u
#define QPU_ENC_LOAD_AT(i, total) qpu_view_load_at(vw, (i), width)
#define QPU_ENC_LOAD_POS(i) qpu_view_load_at(vw, (i), width)
#define QPU_DEC_UP_VALUE qpu_view_load_at(vw, (pos) - width, width)
#define QPU_DEC_STORE(px) qpu_view_store_at(vw, pos, width, (px))
#define QPU_DEC_RUN(n) qpu_view_fill(vw, pos, width, (n), prev)
#define QPU_DEC_UPCOPY(n) qpu_view_upcopy(vw, pos, width, (n))
#define QPU_DEC_AFTER_UP qpu_view_load_at(vw, pos - 1u, width)
#define QPU_DD_LUMA(q, t1, t2) qpu_dd_luma_yuv((q), (t1), (t2))
#define QPU_DD_WIDE(q, t1, t2) qpu_dd_wide_yuv((q), (t1), (t2))
#include "qpu_dec_pos.h"
#include "qoi_unified_core.h"
#include "qoi_unified_reset.h"
/* ---- 8. Generic view, YUV 4 channels */
#define QPU_ENC_FN qpu_enc_v_yuv4
#define QPU_DEC_FN qpu_dec_v_yuv4
#define QPU_ENC_SIG (const qpu_view *vw, uint32_t width, uint32_t height, void *out)
#define QPU_DEC_SIG (const unsigned char *src, size_t size, const qpu_view *vw, uint32_t width, uint32_t height)
#define QPU_CH 4u
#define QPU_YUV 1u
#define QPU_INIT 0xFF808000u
#define QPU_ENC_LOAD_AT(i, total) qpu_view_load_at(vw, (i), width)
#define QPU_ENC_LOAD_POS(i) qpu_view_load_at(vw, (i), width)
#define QPU_DEC_UP_VALUE qpu_view_load_at(vw, (pos) - width, width)
#define QPU_DEC_STORE(px) qpu_view_store_at(vw, pos, width, (px))
#define QPU_DEC_RUN(n) qpu_view_fill(vw, pos, width, (n), prev)
#define QPU_DEC_UPCOPY(n) qpu_view_upcopy(vw, pos, width, (n))
#define QPU_DEC_AFTER_UP qpu_view_load_at(vw, pos - 1u, width)
#define QPU_DD_LUMA(q, t1, t2) qpu_dd_luma_yuv((q), (t1), (t2))
#define QPU_DD_WIDE(q, t1, t2) qpu_dd_wide_yuv((q), (t1), (t2))
#define QPU_DD_LUMA_A(q, t1, t2) qpu_dd_luma_a_yuv((q), (t1), (t2))
#include "qpu_dec_pos.h"
#include "qoi_unified_core.h"
#include "qoi_unified_reset.h"
/* ---- container parsing and public API */
static int qpu_parse(const void *data, size_t size, uint32_t *w, uint32_t *h,
                     unsigned *ch, unsigned *model) {
    const unsigned char *s = (const unsigned char *)data;
    if (!s || size < QPU_HEADER_SIZE) return 0;
    if (s[0] != 0x51u || s[1] != 0x50u) return 0;
    if (s[2] != 3u && s[2] != 4u) return 0;
    if (s[3] > 1u) return 0;
    *ch = s[2];
    *model = s[3];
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
    unsigned ch, model;
    size_t total;
    if (!out || !qpu_parse(data, size, &w, &h, &ch, &model) || model != QPU_MODEL_RGB) return 0u;
    total = (size_t)w * h;
    if (total * ch > out_cap) return 0u;
    if (ch == 3u) return qpu_dec_rgb24((const unsigned char *)data, size, (unsigned char *)out, w, h)
                           ? total * 3u : 0u;
    return qpu_dec_rgba32((const unsigned char *)data, size, (unsigned char *)out, w, h)
               ? total * 4u : 0u;
}
size_t qpu_encode_planar444(const unsigned char *y, const unsigned char *u, const unsigned char *v,
                            const unsigned char *a, uint32_t width, uint32_t height,
                            void *out, size_t out_cap) {
    unsigned ch = a ? 4u : 3u;
    size_t total;
    if (!y || !u || !v || !out || !qpu_dims_ok(width, height)) return 0u;
    total = (size_t)width * height;
    if (out_cap < QPU_HEADER_SIZE + total * (ch + 1u)) return 0u;
    if (a) return qpu_enc_yuva444p(y, u, v, a, width, height, out);
    return qpu_enc_i444(y, u, v, width, height, out);
}
size_t qpu_decode_planar444(const void *data, size_t size, unsigned char *y, unsigned char *u,
                            unsigned char *v, unsigned char *a, uint32_t width, uint32_t height) {
    uint32_t w, h;
    unsigned ch, model;
    if (!y || !u || !v || !qpu_parse(data, size, &w, &h, &ch, &model)) return 0u;
    if (model != QPU_MODEL_YUV444 || w != width || h != height) return 0u;
    if ((ch == 4u) != (a != 0)) return 0u;
    if (a) return qpu_dec_yuva444p((const unsigned char *)data, size, y, u, v, a, w, h) ? (size_t)w * h * 4u : 0u;
    return qpu_dec_i444((const unsigned char *)data, size, y, u, v, w, h) ? (size_t)w * h * 3u : 0u;
}
static int qpu_view_ok(const qpu_view *view) {
    unsigned k;
    if (!view || (view->channels != 3u && view->channels != 4u) || view->model > 1u) return 0;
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
    if (view->model == QPU_MODEL_RGB) {
        if (view->channels == 3u) return qpu_enc_v_rgb3(view, width, height, out);
        return qpu_enc_v_rgb4(view, width, height, out);
    }
    if (view->channels == 3u) return qpu_enc_v_yuv3(view, width, height, out);
    return qpu_enc_v_yuv4(view, width, height, out);
}
size_t qpu_decode_view(const void *data, size_t size, const qpu_view *view,
                       uint32_t width, uint32_t height) {
    uint32_t w, h;
    unsigned ch, model;
    if (!qpu_view_ok(view) || !qpu_parse(data, size, &w, &h, &ch, &model)) return 0u;
    if (w != width || h != height || model != view->model || ch != view->channels) return 0u;
    {
        size_t total = (size_t)w * h * ch;
        if (model == QPU_MODEL_RGB) {
            if (ch == 3u) return qpu_dec_v_rgb3((const unsigned char *)data, size, view, w, h) ? total : 0u;
            return qpu_dec_v_rgb4((const unsigned char *)data, size, view, w, h) ? total : 0u;
        }
        if (ch == 3u) return qpu_dec_v_yuv3((const unsigned char *)data, size, view, w, h) ? total : 0u;
        return qpu_dec_v_yuv4((const unsigned char *)data, size, view, w, h) ? total : 0u;
    }
}
#endif