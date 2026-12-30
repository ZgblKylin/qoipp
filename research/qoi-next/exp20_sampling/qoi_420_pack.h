/* qoi_420_pack.h - path-B 2x2 group packing over the 4-channel YUV-trait core.
 * I420 only: each 2x2 group becomes two logical 4-byte pixels:
 *   P0 = (Y00,Y01,Y10,255), P1 = (Y11,U,V,255).
 * The alpha byte stays constant so only channels 0..2 carry samples. This no
 * longer represents a 4:4:4 pixel (channels mix spatial samples/chroma), but it
 * reuses the same pixel kernel without changing core code. Experimental. */
#ifndef QOI_420_PACK_H
#define QOI_420_PACK_H
#include <stddef.h>
#include <stdint.h>
#define QOI_420P_MAX_PIXELS 400000000u
size_t qoi420p_raw_size(uint32_t width, uint32_t height);
size_t qoi420p_encode(const uint8_t *raw, uint32_t width, uint32_t height,
                      uint8_t *out, size_t out_cap);
int qoi420p_decode(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height,
                   uint8_t *out, size_t out_cap);
#endif

#ifdef QOI_420P_IMPLEMENTATION
#ifndef QP_YUV
#define QP_YUV 1
#endif
#ifndef QOI_PLUS_IMPLEMENTATION
#define QOI_PLUS_IMPLEMENTATION
#endif
#include "qoi_plus_yuv.h"
#include <stdlib.h>

size_t qoi420p_raw_size(uint32_t width, uint32_t height) {
    uint64_t n = (uint64_t)width * height, cw, ch;
    if (n == 0u || n > QOI_420P_MAX_PIXELS) return 0u;
    cw = ((uint64_t)width + 1u) / 2u;
    ch = ((uint64_t)height + 1u) / 2u;
    return (size_t)(n + 2u * cw * ch);
}

static void q420p_pack(const uint8_t *raw, uint32_t w, uint32_t h, uint8_t *px) {
    size_t ysz = (size_t)w * h, cw = ((size_t)w + 1u) >> 1, chh = ((size_t)h + 1u) >> 1;
    size_t lw = 2u * cw;
    const uint8_t *Y = raw, *U = Y + ysz, *V = U + cw * chh;
    uint32_t by, bx;
    for (by = 0u; by < chh; by++) {
        for (bx = 0u; bx < cw; bx++) {
            uint32_t x0 = 2u * bx, y0 = 2u * by;
            uint32_t x1 = x0 + 1u < w ? x0 + 1u : x0;
            uint32_t y1 = y0 + 1u < h ? y0 + 1u : y0;
            uint8_t *p0 = px + ((size_t)by * lw + 2u * bx) * 4u;
            uint8_t *p1 = p0 + 4u;
            size_t ci = (size_t)by * cw + bx;
            p0[0] = Y[(size_t)y0 * w + x0]; p0[1] = Y[(size_t)y0 * w + x1];
            p0[2] = Y[(size_t)y1 * w + x0]; p0[3] = 0xFFu;
            p1[0] = Y[(size_t)y1 * w + x1]; p1[1] = U[ci];
            p1[2] = V[ci]; p1[3] = 0xFFu;
        }
    }
}

static void q420p_unpack(const uint8_t *px, uint32_t w, uint32_t h, uint8_t *raw) {
    size_t ysz = (size_t)w * h, cw = ((size_t)w + 1u) >> 1, chh = ((size_t)h + 1u) >> 1;
    size_t lw = 2u * cw;
    uint8_t *Y = raw, *U = Y + ysz, *V = U + cw * chh;
    uint32_t by, bx;
    for (by = 0u; by < chh; by++) {
        for (bx = 0u; bx < cw; bx++) {
            uint32_t x0 = 2u * bx, y0 = 2u * by;
            uint32_t x1 = x0 + 1u < w ? x0 + 1u : x0;
            uint32_t y1 = y0 + 1u < h ? y0 + 1u : y0;
            const uint8_t *p0 = px + ((size_t)by * lw + 2u * bx) * 4u;
            const uint8_t *p1 = p0 + 4u;
            size_t ci = (size_t)by * cw + bx;
            Y[(size_t)y0 * w + x0] = p0[0]; Y[(size_t)y0 * w + x1] = p0[1];
            Y[(size_t)y1 * w + x0] = p0[2]; Y[(size_t)y1 * w + x1] = p1[0];
            U[ci] = p1[1]; V[ci] = p1[2];
        }
    }
}

size_t qoi420p_encode(const uint8_t *raw, uint32_t width, uint32_t height,
                      uint8_t *out, size_t out_cap) {
    uint64_t cw, ch, lp;
    size_t cap;
    uint8_t *px;
    if (!raw || !out) return 0u;
    if (width == 0u || height == 0u || (uint64_t)width * height > QOI_420P_MAX_PIXELS) return 0u;
    cw = ((uint64_t)width + 1u) / 2u;
    ch = ((uint64_t)height + 1u) / 2u;
    lp = 2u * cw * ch;
    if (out_cap < QOI_PLUS_HEADER_SIZE + (size_t)lp * 5u) return 0u;
    px = (uint8_t *)malloc((size_t)lp * 4u);
    if (!px) return 0u;
    q420p_pack(raw, width, height, px);
    cap = qoi_plus_encode(px, (uint32_t)(2u * cw), (uint32_t)ch, 4u, out, out_cap);
    free(px);
    return cap;
}

int qoi420p_decode(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height,
                   uint8_t *out, size_t out_cap) {
    uint64_t cw, ch, lp;
    size_t want;
    uint8_t *px;
    if (!in || !out) return 0;
    if (width == 0u || height == 0u || (uint64_t)width * height > QOI_420P_MAX_PIXELS) return 0;
    if (out_cap < qoi420p_raw_size(width, height)) return 0;
    cw = ((uint64_t)width + 1u) / 2u;
    ch = ((uint64_t)height + 1u) / 2u;
    lp = 2u * cw * ch;
    want = (size_t)lp * 4u;
    if (in_size < QOI_PLUS_HEADER_SIZE || in[0] != 0x51u || in[1] != 0x50u ||
        in[2] != 4u || in[3] != 1u || qp_get32(in + 4) != (uint32_t)(2u * cw) ||
        qp_get32(in + 8) != (uint32_t)ch) return 0;
    px = (uint8_t *)malloc(want);
    if (!px) return 0;
    if (qoi_plus_decode(in, in_size, px, want) != want) { free(px); return 0; }
    q420p_unpack(px, width, height, out);
    free(px);
    return 1;
}
#endif
