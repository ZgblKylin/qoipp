/* bench-rounds adapter: research/qoi-next/c99ref/qoi_next.h (round 9).
 * Formal profile: I420 desc.flags=QOI_NEXT_YUV9_DEFAULT(7); RGB/RGBA/YUVA420P
 * desc.flags=0; colorspace=0; decode out_format=QOI_NEXT_KEEP; whole-image
 * malloc API (qnb_free=free). C99 scalar, no SIMD switches.
 * Build: gcc -O2 -std=c99 -fPIC -shared -Wall -Wextra -Wpedantic -Wshadow -Werror \
 *   -Iresearch/qoi-next/bench-rounds/template -Iresearch/qoi-next/c99ref \
 *   -o bin/qoi-next-research/build-bench-rounds/groups/g5/plugins/r09_c99ref.so \
 *   research/qoi-next/bench-rounds/adapters/round09/r09_c99ref.c */
#include "bench_plugin.h"
#include <stdlib.h>
#include <string.h>

#define QOI_NEXT_IMPLEMENTATION
#include "qoi_next.h"

static size_t qnb_raw_bytes(int fmt, uint32_t w, uint32_t h) {
    uint64_t cw = ((uint64_t)w + 1u) / 2u;
    uint64_t ch = ((uint64_t)h + 1u) / 2u;
    if (fmt == QNB_FMT_RGB24) return (size_t)((uint64_t)w * h * 3u);
    if (fmt == QNB_FMT_RGBA32) return (size_t)((uint64_t)w * h * 4u);
    if (fmt == QNB_FMT_I420) return (size_t)((uint64_t)w * h + 2u * cw * ch);
    if (fmt == QNB_FMT_YUVA420P) return (size_t)(2u * (uint64_t)w * h + 2u * cw * ch);
    return 0;
}

int qnb_mask(void) {
    return 0xFF;
}
const char *qnb_name(void) { return "c99ref"; }
const char *qnb_info(void) {
    return "research/qoi-next/c99ref/qoi_next.h (round 9, legacy QNRG/QNA9/QNY9); "
           "RGB/RGBA flags=0; I420 flags=QOI_NEXT_YUV9_DEFAULT(7); YUVA420P flags=0; "
           "colorspace=0; decode out_format=QOI_NEXT_KEEP; malloc whole-image API; C99 scalar";
}

int qnb_encode(const uint8_t *raw, size_t raw_size, uint32_t w, uint32_t h, int fmt,
               void **out, size_t *out_size) {
    qoi_next_desc d;
    uint8_t *s;
    size_t n = 0;
    if (!raw || !out || !out_size || fmt < 0 || fmt >= QNB_FMT_COUNT) return 2;
    if (raw_size != qnb_raw_bytes(fmt, w, h)) return 3;
    memset(&d, 0, sizeof d);
    d.width = w;
    d.height = h;
    d.format = (uint32_t)fmt;
    d.colorspace = 0;
    d.flags = fmt == QNB_FMT_I420 ? QOI_NEXT_YUV9_DEFAULT : 0u;
    s = qoi_next_encode(raw, &d, &n);
    if (!s || n == 0) { free(s); return 1; }
    *out = s;
    *out_size = n;
    return 0;
}

int qnb_decode(const uint8_t *stream, size_t stream_size, uint32_t w, uint32_t h, int fmt,
               void **out, size_t *out_size) {
    qoi_next_desc d;
    void *p;
    size_t n;
    if (!stream || !out || !out_size || fmt < 0 || fmt >= QNB_FMT_COUNT) return 2;
    p = qoi_next_decode(stream, stream_size, &d, QOI_NEXT_KEEP);
    if (!p) return 1;
    if (d.width != w || d.height != h || d.format != (uint32_t)fmt) { free(p); return 3; }
    n = qnb_raw_bytes(fmt, d.width, d.height);
    if (!n) { free(p); return 3; }
    *out = p;
    *out_size = n;
    return 0;
}

void qnb_free(void *p) { free(p); }
