/* bench-rounds ablation adapter: c99ref14 qoi_next.h with table-driven CRC-32.
 * Identical to adapters/round14/r14_c99ref14.c except qn_crc32 in the copied
 * header (ignored groups/ablation/include/r14_crc_table/qoi_next.h) uses the
 * 256-entry lookup table from c99ref/qoi_next.h. Wire format, CRC call sites
 * and encode/decode profile are unchanged.
 * Encode: colorspace=0; desc.flags: RGB24/RGBA32/I420=0, YUVA420P=ROW_RUN(1).
 * Decode: out_format=QOI_NEXT_KEEP (stream native layout checked against expected w/h/fmt).
 * Whole-image public API only; encode/decode allocate the output buffer; free via qnb_free. */
#include "bench_plugin.h"
#include <stdlib.h>
#include <string.h>

#define QOI_NEXT_IMPLEMENTATION
#include "qoi_next.h"

#define QNB_ADAPTER_NAME "c99ref14_crctable"
#define QNB_ADAPTER_INFO "ablation r14_crc_table: c99ref14/qoi_next.h with c99ref 256-entry table CRC-32; C99 scalar, gcc -O2 -std=c99, no ISA flags; ABI layouts RGB24/RGBA32/I420/YUVA420P; colorspace=0; desc.flags=0 except YUVA420P=QOI_NEXT_ROW_RUN(1); decode out_format=QOI_NEXT_KEEP; whole-image malloc API"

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
