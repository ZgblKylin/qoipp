/* bench-rounds plugin adapter for qoi-next round-13 geom13 prototype.
 * Source: geom13/proto/qoi_next.h (single C99 header, QOI_NEXT_IMPLEMENTATION).
 * Non-formal prototype: header knows eight formats (0..7); this ABI plugin
 * exposes only the four old layouts 0=rgb24,1=rgba32,2=i420,3=yuva420p.
 * Build: gcc -O2 -std=c99 -fPIC -shared -Wall -Wextra
 *        -I research/qoi-next/bench-rounds/template -I research/qoi-next/geom13/proto
 *        -o <plugin>.so <this file>
 * Encode: colorspace=0; desc.flags 0 except YUVA420P=QOI_NEXT_ROW_RUN(1).
 * Decode: out_format=QOI_NEXT_KEEP; whole-image malloc API; free via qnb_free. */
#include "bench_plugin.h"
#include <stdlib.h>
#include <string.h>

#define QOI_NEXT_IMPLEMENTATION
#include "qoi_next.h"

#define QNB_ADAPTER_NAME "geom13"
#define QNB_ADAPTER_INFO "r13_geom13 (optional): geom13/proto/qoi_next.h eight-layout prototype (non-formal), C99 scalar gcc -O2 -std=c99, no ISA flags; ABI exposes old four layouts RGB24/RGBA32/I420/YUVA420P only; colorspace=0; desc.flags=0 except YUVA420P=QOI_NEXT_ROW_RUN(1); decode out_format=QOI_NEXT_KEEP; whole-image malloc API"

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
    return (1 << QNB_FMT_RGB24) | (1 << QNB_FMT_RGBA32) | (1 << QNB_FMT_I420) | (1 << QNB_FMT_YUVA420P) |
           (1 << (QNB_FMT_RGB24 + 4)) | (1 << (QNB_FMT_RGBA32 + 4)) | (1 << (QNB_FMT_I420 + 4)) |
           (1 << (QNB_FMT_YUVA420P + 4));
}
const char *qnb_name(void) { return QNB_ADAPTER_NAME; }
const char *qnb_info(void) { return QNB_ADAPTER_INFO; }

int qnb_encode(const uint8_t *raw, size_t raw_size, uint32_t w, uint32_t h, int fmt,
               void **out, size_t *out_size) {
    qoi_next_desc d;
    uint8_t *s = 0;
    size_t n = 0;
    int r;
    if (!raw || !out || !out_size || fmt < 0 || fmt >= QNB_FMT_COUNT) return 2;
    if (w == 0 || h == 0) return 2;
    if (raw_size != qnb_raw_bytes(fmt, w, h)) return 3;
    memset(&d, 0, sizeof d);
    d.width = w;
    d.height = h;
    d.format = (uint32_t)fmt;
    d.colorspace = 0;
    d.flags = fmt == QNB_FMT_YUVA420P ? QOI_NEXT_ROW_RUN : 0u;
    r = qoi_next_encode(raw, &d, &s, &n);
    if (r != QOI_NEXT_OK || !s || n == 0) { free(s); return r ? r : 1; }
    *out = s;
    *out_size = n;
    return 0;
}

int qnb_decode(const uint8_t *stream, size_t stream_size, uint32_t w, uint32_t h, int fmt,
               void **out, size_t *out_size) {
    qoi_next_desc d;
    void *p = 0;
    size_t n;
    int r;
    if (!stream || !out || !out_size || fmt < 0 || fmt >= QNB_FMT_COUNT) return 2;
    memset(&d, 0, sizeof d);
    r = qoi_next_decode(stream, stream_size, &d, QOI_NEXT_KEEP, &p);
    if (r != QOI_NEXT_OK || !p) { free(p); return r ? r : 1; }
    if (d.width != w || d.height != h || d.format != (uint32_t)fmt) { free(p); return 3; }
    n = qnb_raw_bytes(fmt, d.width, d.height);
    if (!n) { free(p); return 3; }
    *out = p;
    *out_size = n;
    return 0;
}

void qnb_free(void *p) { free(p); }
