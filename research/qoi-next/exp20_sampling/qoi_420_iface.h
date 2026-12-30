/* qoi_420_iface.h - 4:2:0 interface adapter (path A) over the QOI-Plus pixel core.
 * I420 / YUVA420P -> nearest-neighbour 4:4:4 logical pixel stream (Y,U,V[,A]),
 * encode/decode through the YUV-trait core, then resample chroma back to the
 * original 2x2 grid. Experimental memory-owning public API; not a reference. */
#ifndef QOI_420_IFACE_H
#define QOI_420_IFACE_H
#include <stddef.h>
#include <stdint.h>
#define QOI_420_MAX_PIXELS 400000000u
size_t qoi420_raw_size(uint32_t width, uint32_t height, int yuva);
size_t qoi420_encode(const uint8_t *raw, uint32_t width, uint32_t height, int yuva,
                     uint8_t *out, size_t out_cap);
int qoi420_decode(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int yuva,
                  uint8_t *out, size_t out_cap);
#endif

#ifdef QOI_420_IMPLEMENTATION
#ifndef QP_YUV
#define QP_YUV 1
#endif
#ifndef QOI_PLUS_IMPLEMENTATION
#define QOI_PLUS_IMPLEMENTATION
#endif
#include "qoi_plus_yuv.h"
#include <stdlib.h>

size_t qoi420_raw_size(uint32_t width, uint32_t height, int yuva) {
    uint64_t n = (uint64_t)width * height, cw, ch;
    if (n == 0u || n > QOI_420_MAX_PIXELS || (yuva != 0 && yuva != 1)) return 0u;
    cw = ((uint64_t)width + 1u) / 2u;
    ch = ((uint64_t)height + 1u) / 2u;
    return (size_t)(n + 2u * cw * ch + (yuva ? n : 0u));
}

static void q420_upsample(const uint8_t *raw, uint32_t w, uint32_t h, int yuva, uint8_t *px) {
    size_t ysz = (size_t)w * h, cw = ((size_t)w + 1u) >> 1, chh = ((size_t)h + 1u) >> 1;
    const uint8_t *Y = raw, *U = Y + ysz, *V = U + cw * chh;
    uint32_t y, x;
    if (yuva) {
        const uint8_t *A = V + cw * chh;
        for (y = 0u; y < h; y++) {
            const uint8_t *yr = Y + (size_t)y * w;
            const uint8_t *ur = U + (size_t)(y >> 1) * cw;
            const uint8_t *vr = V + (size_t)(y >> 1) * cw;
            const uint8_t *ar = A + (size_t)y * w;
            uint8_t *d = px + (size_t)y * w * 4u;
            for (x = 0u; x + 1u < w; x += 2u) {
                uint8_t u = ur[x >> 1], v = vr[x >> 1];
                d[0] = yr[x]; d[1] = u;
                d[2] = v; d[3] = ar[x];
                d[4] = yr[x + 1u]; d[5] = u;
                d[6] = v; d[7] = ar[x + 1u];
                d += 8;
            }
            if (x < w) {
                d[0] = yr[x]; d[1] = ur[x >> 1];
                d[2] = vr[x >> 1]; d[3] = ar[x];
            }
        }
        return;
    }
    for (y = 0u; y < h; y++) {
        const uint8_t *yr = Y + (size_t)y * w;
        const uint8_t *ur = U + (size_t)(y >> 1) * cw;
        const uint8_t *vr = V + (size_t)(y >> 1) * cw;
        uint8_t *d = px + (size_t)y * w * 3u;
        for (x = 0u; x + 1u < w; x += 2u) {
            uint8_t u = ur[x >> 1], v = vr[x >> 1];
            d[0] = yr[x]; d[1] = u;
            d[2] = v; d[3] = yr[x + 1u];
            d[4] = u; d[5] = v;
            d += 6;
        }
        if (x < w) {
            d[0] = yr[x]; d[1] = ur[x >> 1];
            d[2] = vr[x >> 1];
        }
    }
}

static void q420_downsample(const uint8_t *px, uint32_t w, uint32_t h, int yuva, uint8_t *raw) {
    size_t ysz = (size_t)w * h, cw = ((size_t)w + 1u) >> 1, chh = ((size_t)h + 1u) >> 1;
    unsigned stride = yuva ? 4u : 3u;
    uint8_t *Y = raw, *U = Y + ysz, *V = U + cw * chh, *A = yuva ? V + cw * chh : 0;
    uint32_t y, x, cy, cx;
    for (y = 0u; y < h; y++) {
        const uint8_t *p = px + (size_t)y * w * stride;
        uint8_t *yr = Y + (size_t)y * w;
        uint8_t *ar = A ? A + (size_t)y * w : 0;
        for (x = 0u; x < w; x++, p += stride) {
            yr[x] = p[0];
            if (ar) ar[x] = p[3];
        }
    }
    for (cy = 0u; cy < chh; cy++) {
        for (cx = 0u; cx < cw; cx++) {
            const uint8_t *p = px + (((size_t)(2u * cy) * w) + (size_t)(2u * cx)) * stride;
            U[(size_t)cy * cw + cx] = p[1];
            V[(size_t)cy * cw + cx] = p[2];
        }
    }
}

size_t qoi420_encode(const uint8_t *raw, uint32_t width, uint32_t height, int yuva,
                     uint8_t *out, size_t out_cap) {
    size_t n, cap;
    unsigned chn = yuva ? 4u : 3u;
    uint8_t *px;
    if (!raw || !out || (yuva != 0 && yuva != 1)) return 0u;
    if (width == 0u || height == 0u || (uint64_t)width * height > QOI_420_MAX_PIXELS) return 0u;
    n = (size_t)width * height;
    if (out_cap < QOI_PLUS_HEADER_SIZE + n * (chn + 1u)) return 0u;
    px = (uint8_t *)malloc(n * chn);
    if (!px) return 0u;
    q420_upsample(raw, width, height, yuva, px);
    cap = qoi_plus_encode(px, width, height, chn, out, out_cap);
    free(px);
    return cap;
}

int qoi420_decode(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int yuva,
                  uint8_t *out, size_t out_cap) {
    unsigned chn = yuva ? 4u : 3u;
    size_t want;
    uint8_t *px;
    if (!in || !out || (yuva != 0 && yuva != 1)) return 0;
    if (width == 0u || height == 0u || (uint64_t)width * height > QOI_420_MAX_PIXELS) return 0;
    if (out_cap < qoi420_raw_size(width, height, yuva)) return 0;
    want = (size_t)width * height * chn;
    if (in_size < QOI_PLUS_HEADER_SIZE || in[0] != 0x51u || in[1] != 0x50u ||
        in[2] != (uint8_t)chn || in[3] != 1u || qp_get32(in + 4) != width ||
        qp_get32(in + 8) != height) return 0;
    px = (uint8_t *)malloc(want);
    if (!px) return 0;
    if (qoi_plus_decode(in, in_size, px, want) != want) { free(px); return 0; }
    q420_downsample(px, width, height, yuva, out);
    free(px);
    return 1;
}
#endif