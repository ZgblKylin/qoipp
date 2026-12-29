/* bench-rounds ablation adapter: c99ref12 qoi_next.h with gap8 encoding disabled.
 * Identical to adapters/round12/plugin_c99ref12.c except the copied header
 * (ignored groups/ablation/include/r12_nogap/qoi_next.h) calls qn_row_put with
 * gap8=0 from qn_yuv_put, so the gap8 candidate is neither estimated nor
 * emitted. ROW_RUN envelope, 0x15 layout flags and the gap8-capable decoder
 * remain unchanged, so the output stays legal and r12 receives it.
 * desc: RGB/RGBA/I420 flags=0; YUVA420P flags=QOI_NEXT_ROW_RUN(1); colorspace=0.
 * decode: QOI_NEXT_KEEP (no cross-layout conversion). qnb_free = free. */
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
    return (1 << QNB_FMT_RGB24) | (1 << QNB_FMT_RGBA32) | (1 << QNB_FMT_I420) | (1 << QNB_FMT_YUVA420P) |
           (1 << (QNB_FMT_RGB24 + 4)) | (1 << (QNB_FMT_RGBA32 + 4)) | (1 << (QNB_FMT_I420 + 4)) |
           (1 << (QNB_FMT_YUVA420P + 4));
}
const char *qnb_name(void) { return "c99ref12_nogap"; }
const char *qnb_info(void) {
    return "ablation r12_nogap: c99ref12/qoi_next.h with qn_yuv_put calling qn_row_put(..., 0) (gap8 encoding candidate disabled; decoder still accepts gap8); QNC2; RGB24/RGBA32/I420 flags=0; YUVA420P flags=ROW_RUN(1) layoutflags 0x15; colorspace=0; decode KEEP; whole-image malloc API; scalar C99";
}

int qnb_encode(const uint8_t *raw, size_t raw_size, uint32_t w, uint32_t h, int fmt,
               void **out, size_t *out_size) {
    qoi_next_desc d;
    uint8_t *s = 0;
    size_t n = 0;
    size_t need;
    int r;
    if (!raw || !out || !out_size || fmt < 0 || fmt >= QNB_FMT_COUNT) return 2;
    need = qnb_raw_bytes(fmt, w, h);
    if (!need || raw_size != need) return 3;
    memset(&d, 0, sizeof d);
    d.width = w;
    d.height = h;
    d.format = (uint32_t)fmt;
    d.colorspace = 0;
    d.flags = fmt == QNB_FMT_YUVA420P ? QOI_NEXT_ROW_RUN : 0;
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
    size_t need;
    int r;
    if (!stream || !out || !out_size || fmt < 0 || fmt >= QNB_FMT_COUNT) return 2;
    need = qnb_raw_bytes(fmt, w, h);
    if (!need) return 3;
    memset(&d, 0, sizeof d);
    r = qoi_next_decode(stream, stream_size, &d, (uint32_t)fmt, &p);
    if (r != QOI_NEXT_OK || !p) { free(p); return r ? r : 1; }
    if (d.width != w || d.height != h || d.format != (uint32_t)fmt) { free(p); return 4; }
    if (qnb_raw_bytes(fmt, d.width, d.height) != need) { free(p); return 4; }
    *out = p;
    *out_size = need;
    return 0;
}

void qnb_free(void *p) { free(p); }
