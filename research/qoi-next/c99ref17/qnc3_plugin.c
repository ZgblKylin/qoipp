/* perf14 plugin for the QNC3 reference (RGB24/RGBA32/I420/YUVA420P). Bench-only. */
#include "perf_plugin.h"
#define QOI_NEXT_IMPLEMENTATION
#include "qoi_next.h"
#include <stdlib.h>
#include <string.h>
#ifndef QNC3_NAME
#define QNC3_NAME "qnc3"
#endif
static int qnc_fmt(int fmt) {
    if (fmt == P14_FMT_RGB24) return QOI_NEXT_RGB;
    if (fmt == P14_FMT_RGBA32) return QOI_NEXT_RGBA;
    if (fmt == P14_FMT_I420) return QOI_NEXT_I420;
    if (fmt == P14_FMT_YUVA420P) return QOI_NEXT_YUVA420P;
    return -1;
}
static size_t qnc_raw(uint32_t w, uint32_t h, int f) {
    uint64_t cw = ((uint64_t)w + 1) / 2, ch = ((uint64_t)h + 1) / 2;
    if (f == QOI_NEXT_RGB) return (size_t)((uint64_t)w * h * 3);
    if (f == QOI_NEXT_RGBA) return (size_t)((uint64_t)w * h * 4);
    return (size_t)((uint64_t)w * h + 2 * cw * ch + (f == QOI_NEXT_YUVA420P ? (uint64_t)w * h : 0));
}
int p14_mask(void) { return (1 << P14_FMT_RGB24) | (1 << P14_FMT_RGBA32) | (1 << P14_FMT_I420) | (1 << P14_FMT_YUVA420P) | (1 << (P14_FMT_RGB24 + 4)) | (1 << (P14_FMT_RGBA32 + 4)) | (1 << (P14_FMT_I420 + 4)) | (1 << (P14_FMT_YUVA420P + 4)); }
const char *p14_name(void) { return QNC3_NAME; }
const char *p14_info(void) { return "QNC3 unified C99 reference: shared 16-sample blocks, YUV macro groups, RGB B2R regions"; }
int p14_encode(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt, void **out, size_t *out_size) {
    qoi_next_desc d; uint8_t *s = 0; size_t n = 0; int f = qnc_fmt(fmt), r;
    if (!in || !out || !out_size || f < 0) return 250;
    if (in_size != qnc_raw(width, height, f)) return 251;
    memset(&d, 0, sizeof d); d.width = width; d.height = height; d.format = (uint32_t)f;
    r = qoi_next_encode(in, &d, &s, &n);
    if (r != QOI_NEXT_OK) return r ? r : 252;
    *out = s; *out_size = n; return 0;
}
int p14_decode(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt, size_t expected_size, void **out, size_t *out_size) {
    qoi_next_desc d; void *p = 0; int f = qnc_fmt(fmt), r; size_t rn;
    if (!in || !out || !out_size || f < 0) return 250;
    r = qoi_next_decode(in, in_size, &d, QOI_NEXT_KEEP, &p);
    if (r != QOI_NEXT_OK) return r ? r : 251;
    rn = qnc_raw(width, height, f);
    if (d.format != (uint32_t)f || d.width != width || d.height != height || (expected_size && expected_size != rn)) { free(p); return 252; }
    *out = p; *out_size = rn; return 0;
}
void p14_free(void *p) { free(p); }
int p14_encode_into(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt, uint8_t *out, size_t out_cap, uint8_t *workspace, size_t workspace_cap, size_t *out_size) { (void)in; (void)in_size; (void)width; (void)height; (void)fmt; (void)out; (void)out_cap; (void)workspace; (void)workspace_cap; (void)out_size; return 253; }
int p14_decode_into(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt, size_t expected_size, uint8_t *out, size_t out_cap, uint8_t *workspace, size_t workspace_cap, size_t *out_size) { (void)in; (void)in_size; (void)width; (void)height; (void)fmt; (void)expected_size; (void)out; (void)out_cap; (void)workspace; (void)workspace_cap; (void)out_size; return 253; }
