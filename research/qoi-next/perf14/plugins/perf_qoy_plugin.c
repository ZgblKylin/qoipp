/* Upstream qoy.h YCbCrA plugin: core (native layout prepared) and e2e (layout conversion timed). */
#include "perf_plugin.h"
#include <stdlib.h>
#include <string.h>
#ifndef P14_QOY_E2E
#define P14_QOY_E2E 0
#endif
static uint8_t *p14_qoy_buf;
static size_t p14_qoy_cap;
static int p14_qoy_pre;
static void *p14_qoy_alloc(size_t n) {
    if (!p14_qoy_pre) return malloc(n);
    if (n > p14_qoy_cap) return NULL;
    return p14_qoy_buf;
}
static void p14_qoy_dealloc(void *p) {
    if (!p14_qoy_pre) free(p);
}
#define QOY_MALLOC(sz) p14_qoy_alloc(sz)
#define QOY_FREE(p) p14_qoy_dealloc(p)
#define QOY_NO_STDIO
#define QOY_IMPLEMENTATION
#include "qoy.h"
static size_t p14_yuv_raw(uint32_t fmt, uint32_t w, uint32_t h) {
    uint64_t cw = ((uint64_t)w + 1u) / 2u, ch = ((uint64_t)h + 1u) / 2u;
    uint64_t n = (uint64_t)w * h + 2u * cw * ch;
    if (fmt == P14_FMT_YUVA420P) n += (uint64_t)w * h;
    return (size_t)n;
}
static int p14_qoy_channels(int fmt) { return fmt == P14_FMT_I420 ? 3 : (fmt == P14_FMT_YUVA420P ? 4 : 0); }
static void p14_planar_to_native(const uint8_t *raw, uint32_t w, uint32_t h, int channels, uint8_t *native) {
    uint32_t cw = (w + 1u) / 2u, ch = (h + 1u) / 2u;
    size_t ysz = (size_t)w * h, csz = (size_t)cw * ch;
    const uint8_t *Y = raw, *U = raw + ysz, *V = U + csz, *A = channels == 4 ? V + csz : 0;
    uint8_t *dst = native;
    for (uint32_t by = 0; by < ch; ++by) {
        uint32_t yt = 2u * by, yb = yt + 1u < h ? yt + 1u : h - 1u;
        for (uint32_t bx = 0; bx < cw; ++bx) {
            uint32_t x0 = 2u * bx, x1 = x0 + 1u < w ? x0 + 1u : w - 1u;
            size_t i0 = (size_t)yt * w + x0, i1 = (size_t)yb * w + x0;
            size_t i2 = (size_t)yt * w + x1, i3 = (size_t)yb * w + x1;
            size_t ci = (size_t)by * cw + bx;
            dst[0] = Y[i0]; dst[1] = Y[i1]; dst[2] = Y[i2]; dst[3] = Y[i3];
            dst[4] = U[ci]; dst[5] = V[ci];
            if (channels == 4) { dst[6] = A[i0]; dst[7] = A[i1]; dst[8] = A[i2]; dst[9] = A[i3]; }
            dst += channels == 4 ? 10u : 6u;
        }
    }
}
#if P14_QOY_E2E
static void p14_native_to_planar(const uint8_t *native, uint32_t w, uint32_t h, int channels, uint8_t *raw) {
    uint32_t cw = (w + 1u) / 2u, ch = (h + 1u) / 2u;
    size_t ysz = (size_t)w * h, csz = (size_t)cw * ch;
    uint8_t *Y = raw, *U = raw + ysz, *V = U + csz, *A = channels == 4 ? V + csz : 0;
    const uint8_t *src = native;
    for (uint32_t by = 0; by < ch; ++by) {
        uint32_t yt = 2u * by, yb = yt + 1u < h ? yt + 1u : h - 1u;
        for (uint32_t bx = 0; bx < cw; ++bx) {
            uint32_t x0 = 2u * bx, x1 = x0 + 1u < w ? x0 + 1u : w - 1u;
            size_t i0 = (size_t)yt * w + x0, i1 = (size_t)yb * w + x0;
            size_t i2 = (size_t)yt * w + x1, i3 = (size_t)yb * w + x1;
            size_t ci = (size_t)by * cw + bx;
            Y[i0] = src[0]; Y[i1] = src[1]; Y[i2] = src[2]; Y[i3] = src[3];
            U[ci] = src[4]; V[ci] = src[5];
            if (channels == 4) { A[i0] = src[6]; A[i1] = src[7]; A[i2] = src[8]; A[i3] = src[9]; }
            src += channels == 4 ? 10u : 6u;
        }
    }
}
#endif
#if !P14_QOY_E2E
int p14_prepare(const uint8_t *raw, size_t raw_size, uint32_t width, uint32_t height, int fmt,
                uint8_t **out, size_t *out_size) {
    int channels = p14_qoy_channels(fmt); uint32_t cw, ch; size_t n; uint8_t *buf;
    if (!channels || !out || !out_size) return 2;
    if (raw_size != p14_yuv_raw((uint32_t)fmt, width, height)) return 3;
    cw = (width + 1u) / 2u; ch = (height + 1u) / 2u;
    n = (size_t)qoy_ycbcra_size((int)width, (int)height, channels);
    if (n != (size_t)cw * ch * (channels == 4 ? 10u : 6u)) return 4;
    buf = (uint8_t *)calloc(n + 4u, 1u);
    if (!buf) return 5;
    p14_planar_to_native(raw, width, height, channels, buf);
    *out = buf; *out_size = n; return 0;
}
#endif
int p14_mask(void) {
    return (1 << P14_FMT_I420) | (1 << P14_FMT_YUVA420P) |
           (1 << (P14_FMT_I420 + 4)) | (1 << (P14_FMT_YUVA420P + 4));
}
const char *p14_name(void) { return P14_QOY_E2E ? "qoy_e2e" : "qoy_core"; }
const char *p14_info(void) {
    return P14_QOY_E2E ? "qoy.h YCbCrA; I420=3/YUVA=4; planar<->native conversion inside timed call; allocator hook" :
                         "qoy.h YCbCrA; I420=3/YUVA=4; native layout prepared outside core timing; allocator hook";
}
static size_t p14_qoy_max_size(uint32_t w, uint32_t h, int channels) {
    uint64_t iw = ((uint64_t)w + 1u) & ~1ull, ih = ((uint64_t)h + 1u) & ~1ull;
    return (size_t)(((iw * ih + 3u) >> 2) * (channels == 4 ? 12u : 7u) + 64u);
}
int p14_encode(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt,
               void **out, size_t *out_size) {
    qoy_desc d; void *p; int len = 0, channels = p14_qoy_channels(fmt);
    (void)in_size;
    if (!channels || !out || !out_size) return 2;
    memset(&d, 0, sizeof d);
    d.width = width; d.height = height; d.channels = (unsigned char)channels; d.colorspace = QOY_COLORSPACE_SRGB;
    p14_qoy_pre = 0;
#if P14_QOY_E2E
    {
        size_t n = (size_t)qoy_ycbcra_size((int)width, (int)height, channels);
        uint8_t *tmp = (uint8_t *)malloc(n);
        if (!tmp) return 4;
        p14_planar_to_native(in, width, height, channels, tmp);
        p = qoy_encode(tmp, &d, &len, channels, QOY_FORMAT_YCBCR420A);
        free(tmp);
    }
#else
    p = qoy_encode(in, &d, &len, channels, QOY_FORMAT_YCBCR420A);
#endif
    if (!p || len <= 0) { if (p) free(p); return 1; }
    *out = p; *out_size = (size_t)len; return 0;
}
int p14_decode(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt,
               size_t expected_size, void **out, size_t *out_size) {
    qoy_desc d; void *p; size_t n; int channels = p14_qoy_channels(fmt);
    (void)width; (void)height; (void)n;
    if (!channels || !out || !out_size) return 2;
    memset(&d, 0, sizeof d);
    p14_qoy_pre = 0;
    p = qoy_decode(in, (int)in_size, &d, channels, QOY_FORMAT_YCBCR420A);
    if (!p) return 1;
#if P14_QOY_E2E
    {
        size_t raw = p14_yuv_raw((uint32_t)fmt, width, height);
        size_t nat = (size_t)qoy_ycbcra_size((int)width, (int)height, channels);
        uint8_t *planar = (uint8_t *)malloc(raw);
        if (!planar) { free(p); return 4; }
        (void)nat;
        p14_native_to_planar((const uint8_t *)p, width, height, channels, planar);
        free(p);
        if (expected_size && raw != expected_size) { free(planar); return 3; }
        *out = planar; *out_size = raw; return 0;
    }
#else
    n = (size_t)qoy_ycbcra_size((int)d.width, (int)d.height, channels);
    if (expected_size && n != expected_size) { free(p); return 3; }
    *out = p; *out_size = n; return 0;
#endif
}
void p14_free(void *p) { free(p); }
int p14_encode_into(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt,
                    uint8_t *out, size_t out_cap, uint8_t *workspace, size_t workspace_cap, size_t *out_size) {
    qoy_desc d; void *p; int len = 0, channels = p14_qoy_channels(fmt);
    const uint8_t *src = in;
    (void)in_size;
    if (!channels || !out || !out_size) return 2;
    if (out_cap < p14_qoy_max_size(width, height, channels)) return 4;
    memset(&d, 0, sizeof d);
    d.width = width; d.height = height; d.channels = (unsigned char)channels; d.colorspace = QOY_COLORSPACE_SRGB;
#if P14_QOY_E2E
    {
        size_t n = (size_t)qoy_ycbcra_size((int)width, (int)height, channels);
        if (!workspace || workspace_cap < n) return 4;
        p14_planar_to_native(in, width, height, channels, workspace);
        src = workspace;
    }
#else
    (void)workspace; (void)workspace_cap;
#endif
    p14_qoy_buf = out; p14_qoy_cap = out_cap; p14_qoy_pre = 1;
    p = qoy_encode(src, &d, &len, channels, QOY_FORMAT_YCBCR420A);
    p14_qoy_pre = 0;
    if (p != out || len <= 0) return 1;
    *out_size = (size_t)len; return 0;
}
int p14_decode_into(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt,
                    size_t expected_size, uint8_t *out, size_t out_cap, uint8_t *workspace,
                    size_t workspace_cap, size_t *out_size) {
    qoy_desc d; void *p; int channels = p14_qoy_channels(fmt);
    size_t nat = (size_t)qoy_ycbcra_size((int)width, (int)height, channels);
    if (!channels || !out || !out_size) return 2;
    memset(&d, 0, sizeof d);
#if P14_QOY_E2E
    {
        size_t raw = p14_yuv_raw((uint32_t)fmt, width, height);
        if (out_cap < raw || raw != expected_size) return 4;
        if (!workspace || workspace_cap < nat) return 4;
        p14_qoy_buf = workspace; p14_qoy_cap = workspace_cap; p14_qoy_pre = 1;
        p = qoy_decode(in, (int)in_size, &d, channels, QOY_FORMAT_YCBCR420A);
        p14_qoy_pre = 0;
        if (p != workspace) return 1;
        p14_native_to_planar(workspace, width, height, channels, out);
        *out_size = raw; return 0;
    }
#else
    if (out_cap < expected_size || expected_size != nat) return 4;
    (void)workspace; (void)workspace_cap;
    p14_qoy_buf = out; p14_qoy_cap = out_cap; p14_qoy_pre = 1;
    p = qoy_decode(in, (int)in_size, &d, channels, QOY_FORMAT_YCBCR420A);
    p14_qoy_pre = 0;
    if (p != out) return 1;
    *out_size = expected_size; return 0;
#endif
}