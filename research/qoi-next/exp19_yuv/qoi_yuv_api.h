/* qoi_yuv_api.h - QNC3 container + public API wrapper for the YUV fast core (qoi_yuv.h). */
#ifndef QOI_YUV_API_H
#define QOI_YUV_API_H
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif
enum { QOI_NEXT_RGB = 0, QOI_NEXT_RGBA = 1, QOI_NEXT_I420 = 2, QOI_NEXT_YUVA420P = 3 };
enum {
    QOI_NEXT_OK = 0, QOI_NEXT_ERR_ARG, QOI_NEXT_ERR_MAGIC, QOI_NEXT_ERR_LEGACY, QOI_NEXT_ERR_FLAGS,
    QOI_NEXT_ERR_UNSUPPORTED, QOI_NEXT_ERR_GRAMMAR, QOI_NEXT_ERR_LIMIT, QOI_NEXT_ERR_DIMENSIONS,
    QOI_NEXT_ERR_TRUNCATED, QOI_NEXT_ERR_TRAILING, QOI_NEXT_ERR_PADDING, QOI_NEXT_ERR_CRC,
    QOI_NEXT_ERR_BITS, QOI_NEXT_ERR_PREFIX, QOI_NEXT_ERR_RUN, QOI_NEXT_ERR_CAPACITY
};
#define QOI_NEXT_KEEP 0xFFFFFFFFu
#define QOI_NEXT_ROW_RUN 1u
typedef struct qoi_next_desc {
    uint32_t width, height, format, colorspace, flags;
} qoi_next_desc;
typedef struct qoi_next_header {
    uint32_t width, height, format, flags;
    size_t header_size;
} qoi_next_header;
int qoi_next_parse_header(const uint8_t *stream, size_t size, qoi_next_header *h);
int qoi_next_encode(const void *pixels, const qoi_next_desc *d, uint8_t **out_stream, size_t *out_size);
int qoi_next_decode(const uint8_t *stream, size_t size, qoi_next_desc *d, uint32_t out_format, void **out_pixels);
#ifdef __cplusplus
}
#endif

#ifdef QOI_NEXT_IMPLEMENTATION
#define QOI_YUV_IMPLEMENTATION
#include "qoi_yuv.h"
#define QN_MAX_DIM 65535u

static int qy_raw_size(uint32_t fmt, uint32_t w, uint32_t h, uint64_t *out) {
    uint64_t cw = ((uint64_t)w + 1u) / 2u, ch = ((uint64_t)h + 1u) / 2u, n;
    if (fmt != QOI_NEXT_I420 && fmt != QOI_NEXT_YUVA420P) return 0;
    n = (uint64_t)w * h + 2u * cw * ch + (fmt == QOI_NEXT_YUVA420P ? (uint64_t)w * h : 0u);
    if (n > (uint64_t)SIZE_MAX - 32u) return 0;
    *out = n;
    return 1;
}

int qoi_next_parse_header(const uint8_t *stream, size_t size, qoi_next_header *h) {
    uint32_t fmt, w, hh;
    if (!stream || !h) return QOI_NEXT_ERR_ARG;
    if (size < 4u) return QOI_NEXT_ERR_TRUNCATED;
    if (memcmp(stream, "QNC3", 4) != 0) return QOI_NEXT_ERR_MAGIC;
    if (size < 14u) return QOI_NEXT_ERR_TRUNCATED;
    if (stream[5] != 0) return QOI_NEXT_ERR_FLAGS;
    fmt = stream[4] == 0x01u ? QOI_NEXT_I420 : (stream[4] == 0x15u ? QOI_NEXT_YUVA420P : 4u);
    if (fmt == 4u) return QOI_NEXT_ERR_FLAGS;
    w = qn_rd32(stream + 6);
    hh = qn_rd32(stream + 10);
    if (!w || !hh) return QOI_NEXT_ERR_DIMENSIONS;
    if (w > QN_MAX_DIM || hh > QN_MAX_DIM) return QOI_NEXT_ERR_LIMIT;
    h->width = w;
    h->height = hh;
    h->format = fmt;
    h->flags = 0;
    h->header_size = 14;
    return QOI_NEXT_OK;
}

int qoi_next_encode(const void *pixels, const qoi_next_desc *d, uint8_t **out_stream, size_t *out_size) {
    uint64_t raw, ngx, ngy, cap;
    uint8_t *buf;
    int yuva;
    if (!pixels || !d || !out_stream || !out_size) return QOI_NEXT_ERR_ARG;
    *out_stream = 0;
    *out_size = 0;
    if (d->width == 0u || d->height == 0u) return QOI_NEXT_ERR_DIMENSIONS;
    if (d->width > QN_MAX_DIM || d->height > QN_MAX_DIM) return QOI_NEXT_ERR_LIMIT;
    if (d->format != QOI_NEXT_I420 && d->format != QOI_NEXT_YUVA420P) return QOI_NEXT_ERR_FLAGS;
    if (!(d->flags == 0u || (d->format == QOI_NEXT_YUVA420P && d->flags == QOI_NEXT_ROW_RUN))) {
        return QOI_NEXT_ERR_FLAGS;
    }
    if (!qy_raw_size(d->format, d->width, d->height, &raw)) return QOI_NEXT_ERR_LIMIT;
    yuva = d->format == QOI_NEXT_YUVA420P;
    ngx = (d->width + 31u) / 32u;
    ngy = (d->height + 1u) / 2u;
    cap = 14ull + raw + ngx * ngy * (yuva ? 12ull : 8ull) + 64ull;
    if (cap > (uint64_t)SIZE_MAX) return QOI_NEXT_ERR_LIMIT;
    buf = (uint8_t *)malloc((size_t)cap);
    if (!buf) return QOI_NEXT_ERR_CAPACITY;
    buf[0] = 'Q';
    buf[1] = 'N';
    buf[2] = 'C';
    buf[3] = '3';
    buf[4] = yuva ? 0x15u : 0x01u;
    buf[5] = 0;
    qn_wr32(buf + 6, d->width);
    qn_wr32(buf + 10, d->height);
    *out_stream = buf;
    *out_size = 14u + qy_yuv_encode((const uint8_t *)pixels, d->width, d->height, yuva, buf + 14);
    return QOI_NEXT_OK;
}

int qoi_next_decode(const uint8_t *stream, size_t size, qoi_next_desc *d, uint32_t out_format, void **out_pixels) {
    qoi_next_header h;
    uint64_t raw;
    uint8_t *pix;
    int r;
    if (!stream || !d || !out_pixels) return QOI_NEXT_ERR_ARG;
    memset(d, 0, sizeof *d);
    *out_pixels = 0;
    r = qoi_next_parse_header(stream, size, &h);
    if (r != QOI_NEXT_OK) return r;
    if (out_format != QOI_NEXT_KEEP && out_format != h.format) return QOI_NEXT_ERR_ARG;
    if (!qy_raw_size(h.format, h.width, h.height, &raw)) return QOI_NEXT_ERR_LIMIT;
    pix = (uint8_t *)malloc((size_t)raw + 32u);
    if (!pix) return QOI_NEXT_ERR_CAPACITY;
    r = qy_yuv_decode(stream + h.header_size, size - h.header_size, h.width, h.height,
        h.format == QOI_NEXT_YUVA420P, pix);
    if (r != 0) {
        free(pix);
        return r == 2 ? QOI_NEXT_ERR_TRAILING : QOI_NEXT_ERR_GRAMMAR;
    }
    d->width = h.width;
    d->height = h.height;
    d->format = h.format;
    d->colorspace = 0;
    d->flags = 0;
    *out_pixels = pix;
    return QOI_NEXT_OK;
}
#endif
#endif
