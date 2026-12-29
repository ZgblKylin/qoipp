/* Round 1 adapter: research/qoi-next/prototype/qoi_next_proto.h + qoi_next_proto.c
 * Wrapped as a bench-rounds plugin. Encode uses qn_options_default() (dict=direct,
 * diff2=1; every other option 0) and the whole-image qn_encode/qn_decode API.
 * The prototype API takes caller-provided output buffers, so the adapter
 * allocates the encoded stream (qn_encode_bound) or decoded raw image itself
 * and releases it through qnb_free(). Four layouts: RGB24/RGBA32/I420/YUVA420P. */
#include "bench_plugin.h"
#include <stdlib.h>
#include <string.h>
#include "qoi_next_proto.h"

static size_t r01_raw_bytes(int fmt, uint32_t w, uint32_t h) {
    uint64_t cw = ((uint64_t)w + 1u) / 2u;
    uint64_t ch = ((uint64_t)h + 1u) / 2u;
    switch (fmt) {
    case QNB_FMT_RGB24: return (size_t)((uint64_t)w * h * 3u);
    case QNB_FMT_RGBA32: return (size_t)((uint64_t)w * h * 4u);
    case QNB_FMT_I420: return (size_t)((uint64_t)w * h + 2u * cw * ch);
    case QNB_FMT_YUVA420P: return (size_t)(2u * (uint64_t)w * h + 2u * cw * ch);
    default: return 0;
    }
}

/* Fill qn_desc format + planes for the tight-packed raw layout. */
static void r01_fill_desc(qn_desc *d, uint8_t *buf, uint32_t w, uint32_t h, int fmt) {
    uint32_t cw = (w + 1u) / 2u;
    uint32_t ch = (h + 1u) / 2u;
    size_t ysz = (size_t)w * h;
    size_t csz = (size_t)cw * ch;
    switch (fmt) {
    case QNB_FMT_RGB24:
        d->format = QN_FMT_RGB24;
        d->planes[0].data = buf;
        d->planes[0].stride = (size_t)w * 3u;
        d->planes[0].capacity = ysz * 3u;
        break;
    case QNB_FMT_RGBA32:
        d->format = QN_FMT_RGBA32;
        d->planes[0].data = buf;
        d->planes[0].stride = (size_t)w * 4u;
        d->planes[0].capacity = ysz * 4u;
        break;
    case QNB_FMT_I420:
        d->format = QN_FMT_I420;
        d->planes[0].data = buf;
        d->planes[0].stride = (size_t)w;
        d->planes[0].capacity = ysz;
        d->planes[1].data = buf + ysz;
        d->planes[1].stride = (size_t)cw;
        d->planes[1].capacity = csz;
        d->planes[2].data = buf + ysz + csz;
        d->planes[2].stride = (size_t)cw;
        d->planes[2].capacity = csz;
        break;
    case QNB_FMT_YUVA420P:
        d->format = QN_FMT_YUVA420;
        d->planes[0].data = buf;
        d->planes[0].stride = (size_t)w;
        d->planes[0].capacity = ysz;
        d->planes[1].data = buf + ysz;
        d->planes[1].stride = (size_t)cw;
        d->planes[1].capacity = csz;
        d->planes[2].data = buf + ysz + csz;
        d->planes[2].stride = (size_t)cw;
        d->planes[2].capacity = csz;
        d->planes[3].data = buf + ysz + 2u * csz;
        d->planes[3].stride = (size_t)w;
        d->planes[3].capacity = ysz;
        break;
    default:
        break;
    }
}

static int r01_valid_dims(int fmt, uint32_t w, uint32_t h) {
    if (w == 0u || h == 0u || w > 65535u || h > 65535u) return 0;
    if ((fmt == QNB_FMT_I420 || fmt == QNB_FMT_YUVA420P) && ((w & 1u) || (h & 1u))) return 0;
    return 1;
}

int qnb_mask(void) {
    return (1 << QNB_FMT_RGB24) | (1 << QNB_FMT_RGBA32) | (1 << QNB_FMT_I420) | (1 << QNB_FMT_YUVA420P) |
           (1 << (QNB_FMT_RGB24 + 4)) | (1 << (QNB_FMT_RGBA32 + 4)) | (1 << (QNB_FMT_I420 + 4)) |
           (1 << (QNB_FMT_YUVA420P + 4));
}

const char *qnb_name(void) { return "prototype"; }

const char *qnb_info(void) {
    return "research/qoi-next/prototype/qoi_next_proto.h+.c; qn_options_default() = {dict=direct(1), diff2=1,"
           " rgb_transform=0, pred420=0, raw_skip=0, long_match=0, tag_group=0, swar=0, slice_rows=0};"
           " RGB24/RGBA32/I420/YUVA420P; whole-image qn_encode/qn_decode; output malloc+free; C99 scalar";
}

int qnb_encode(const uint8_t *raw, size_t raw_size, uint32_t w, uint32_t h, int fmt,
               void **out, size_t *out_size) {
    qn_desc d;
    qn_options opt;
    uint8_t *dst;
    size_t bound, n = 0;
    int rc;
    if (!raw || !out || !out_size) return 1;
    if (fmt < 0 || fmt >= QNB_FMT_COUNT) return 2;
    if (raw_size != r01_raw_bytes(fmt, w, h)) return 3;
    if (!r01_valid_dims(fmt, w, h)) return 4;
    memset(&d, 0, sizeof d);
    d.width = w;
    d.height = h;
    qn_options_default(&opt);
    d.options = opt;
    r01_fill_desc(&d, (uint8_t *)raw, w, h, fmt);
    bound = qn_encode_bound(&d);
    if (bound == 0) return 5;
    dst = (uint8_t *)malloc(bound);
    if (!dst) return 6;
    rc = qn_encode(&d, dst, bound, &n);
    if (rc != QN_OK || n == 0 || n > bound) { free(dst); return rc ? rc : 7; }
    *out = dst;
    *out_size = n;
    return 0;
}

int qnb_decode(const uint8_t *stream, size_t stream_size, uint32_t w, uint32_t h, int fmt,
               void **out, size_t *out_size) {
    qn_desc d;
    qn_options opt;
    uint8_t *dst;
    size_t raw_size, consumed = 0;
    int rc;
    if (!stream || !out || !out_size) return 1;
    if (fmt < 0 || fmt >= QNB_FMT_COUNT) return 2;
    if (!r01_valid_dims(fmt, w, h)) return 4;
    raw_size = r01_raw_bytes(fmt, w, h);
    if (raw_size == 0) return 3;
    memset(&d, 0, sizeof d);
    d.width = w;
    d.height = h;
    qn_options_default(&opt);
    d.options = opt; /* only swar is read by qn_decode; default gives swar=0 */
    dst = (uint8_t *)malloc(raw_size);
    if (!dst) return 6;
    r01_fill_desc(&d, dst, w, h, fmt);
    rc = qn_decode(stream, stream_size, &d, &consumed);
    if (rc != QN_OK || consumed != stream_size || d.width != w || d.height != h) {
        free(dst);
        return rc ? rc : 7;
    }
    *out = dst;
    *out_size = raw_size;
    return 0;
}

void qnb_free(void *p) { free(p); }
