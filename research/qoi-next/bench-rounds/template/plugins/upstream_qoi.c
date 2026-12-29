/* Upstream phoboslab qoi.h wrapped in the bench-rounds plugin ABI.
 * Supports RGB24/RGBA32 via the public qoi_encode/qoi_decode API, sRGB, one
 * malloc per call (freed by the caller through qnb_free). */
#include "../bench_plugin.h"
#include <stdlib.h>
#include <string.h>

#define QOI_NO_STDIO
#define QOI_IMPLEMENTATION
#include "qoi.h"

static size_t qnb_qoi_raw_bytes(int fmt, uint32_t w, uint32_t h) {
    if (fmt == QNB_FMT_RGB24) return (size_t)((uint64_t)w * h * 3u);
    if (fmt == QNB_FMT_RGBA32) return (size_t)((uint64_t)w * h * 4u);
    return 0;
}

int qnb_mask(void) {
    return (1 << QNB_FMT_RGB24) | (1 << QNB_FMT_RGBA32) |
           (1 << (QNB_FMT_RGB24 + 4)) | (1 << (QNB_FMT_RGBA32 + 4));
}
const char *qnb_name(void) { return "upstream_qoi"; }
const char *qnb_info(void) {
    return "third_party/qoi.h public qoi_encode/qoi_decode; RGB24/RGBA32; sRGB (colorspace=0); per-call malloc";
}

int qnb_encode(const uint8_t *raw, size_t raw_size, uint32_t w, uint32_t h, int fmt,
               void **out, size_t *out_size) {
    qoi_desc d;
    int len = 0;
    void *p;
    if (!raw || !out || !out_size || fmt < 0 || fmt > 3) return 2;
    if (fmt != QNB_FMT_RGB24 && fmt != QNB_FMT_RGBA32) return 2;
    if (raw_size != qnb_qoi_raw_bytes(fmt, w, h)) return 3;
    memset(&d, 0, sizeof d);
    d.width = w;
    d.height = h;
    d.channels = (unsigned char)(fmt == QNB_FMT_RGB24 ? 3 : 4);
    d.colorspace = QOI_SRGB;
    p = qoi_encode(raw, &d, &len);
    if (!p || len <= 0) { if (p) free(p); return 1; }
    *out = p;
    *out_size = (size_t)len;
    return 0;
}

int qnb_decode(const uint8_t *stream, size_t stream_size, uint32_t w, uint32_t h, int fmt,
               void **out, size_t *out_size) {
    qoi_desc d;
    void *p;
    size_t n;
    int channels;
    if (!stream || !out || !out_size || fmt < 0 || fmt > 3) return 2;
    if (fmt != QNB_FMT_RGB24 && fmt != QNB_FMT_RGBA32) return 2;
    if (stream_size > (size_t)0x7fffffff) return 4;
    channels = fmt == QNB_FMT_RGB24 ? 3 : 4;
    memset(&d, 0, sizeof d);
    p = qoi_decode(stream, (int)stream_size, &d, channels);
    if (!p) return 1;
    if (d.width != w || d.height != h || d.channels != (unsigned char)channels) { free(p); return 3; }
    n = qnb_qoi_raw_bytes(fmt, d.width, d.height);
    if (!n) { free(p); return 3; }
    *out = p;
    *out_size = n;
    return 0;
}

void qnb_free(void *p) { free(p); }
