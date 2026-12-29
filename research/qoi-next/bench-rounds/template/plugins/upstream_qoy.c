/* Upstream qoy.h YCbCrA wrapped in the bench-rounds plugin ABI.
 * Layout end-to-end semantics (same as perf14 qoy_e2e): the timed encode call
 * converts the planar raw layout to QOY's native 2x2 block layout before
 * qoy_encode; the timed decode call converts qoy_decode's native output back
 * to planar. I420 = 3 channels, YUVA420P = 4 channels, sRGB. Per-call malloc. */
#include "../bench_plugin.h"
#include <stdlib.h>
#include <string.h>

#define QOY_NO_STDIO
#define QOY_IMPLEMENTATION
#include "qoy.h"

static size_t qnb_qoy_raw_bytes(int fmt, uint32_t w, uint32_t h) {
    uint64_t cw = ((uint64_t)w + 1u) / 2u;
    uint64_t ch = ((uint64_t)h + 1u) / 2u;
    if (fmt == QNB_FMT_I420) return (size_t)((uint64_t)w * h + 2u * cw * ch);
    if (fmt == QNB_FMT_YUVA420P) return (size_t)(2u * (uint64_t)w * h + 2u * cw * ch);
    return 0;
}

static int qnb_qoy_channels(int fmt) {
    return fmt == QNB_FMT_I420 ? 3 : (fmt == QNB_FMT_YUVA420P ? 4 : 0);
}

static void qnb_planar_to_native(const uint8_t *raw, uint32_t w, uint32_t h, int channels, uint8_t *native) {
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

static void qnb_native_to_planar(const uint8_t *native, uint32_t w, uint32_t h, int channels, uint8_t *raw) {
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

int qnb_mask(void) {
    return (1 << QNB_FMT_I420) | (1 << QNB_FMT_YUVA420P) |
           (1 << (QNB_FMT_I420 + 4)) | (1 << (QNB_FMT_YUVA420P + 4));
}
const char *qnb_name(void) { return "upstream_qoy"; }
const char *qnb_info(void) {
    return "third_party/qoy.h YCbCrA (QOY_FORMAT_YCBCR420A); I420=3/YUVA420P=4; planar<->native conversion inside timed call (layout e2e); sRGB; per-call malloc";
}

int qnb_encode(const uint8_t *raw, size_t raw_size, uint32_t w, uint32_t h, int fmt,
               void **out, size_t *out_size) {
    qoy_desc d;
    void *p;
    int len = 0;
    int channels = qnb_qoy_channels(fmt);
    size_t native_size;
    uint8_t *native;
    if (!channels || !raw || !out || !out_size) return 2;
    if (raw_size != qnb_qoy_raw_bytes(fmt, w, h)) return 3;
    /* All manifests use even dimensions: QOY native layout size equals raw bytes. */
    native_size = (size_t)qoy_ycbcra_size((int)w, (int)h, channels);
    if (native_size != raw_size) return 5;
    native = (uint8_t *)malloc(native_size);
    if (!native) return 4;
    qnb_planar_to_native(raw, w, h, channels, native);
    memset(&d, 0, sizeof d);
    d.width = w;
    d.height = h;
    d.channels = (unsigned char)channels;
    d.colorspace = QOY_COLORSPACE_SRGB;
    p = qoy_encode(native, &d, &len, channels, QOY_FORMAT_YCBCR420A);
    free(native);
    if (!p || len <= 0) { if (p) free(p); return 1; }
    *out = p;
    *out_size = (size_t)len;
    return 0;
}

int qnb_decode(const uint8_t *stream, size_t stream_size, uint32_t w, uint32_t h, int fmt,
               void **out, size_t *out_size) {
    qoy_desc d;
    void *native;
    uint8_t *planar;
    size_t raw_size, native_size;
    int channels = qnb_qoy_channels(fmt);
    if (!channels || !stream || !out || !out_size) return 2;
    if (stream_size > (size_t)0x7fffffff) return 4;
    memset(&d, 0, sizeof d);
    native = qoy_decode(stream, (int)stream_size, &d, channels, QOY_FORMAT_YCBCR420A);
    if (!native) return 1;
    if (d.width != w || d.height != h || d.channels != (unsigned char)channels || d.colorspace > 1) {
        free(native);
        return 3;
    }
    raw_size = qnb_qoy_raw_bytes(fmt, w, h);
    native_size = (size_t)qoy_ycbcra_size((int)w, (int)h, channels);
    if (native_size != raw_size) { free(native); return 5; }
    planar = (uint8_t *)malloc(raw_size);
    if (!planar) { free(native); return 4; }
    qnb_native_to_planar((const uint8_t *)native, w, h, channels, planar);
    free(native);
    *out = planar;
    *out_size = raw_size;
    return 0;
}

void qnb_free(void *p) { free(p); }
