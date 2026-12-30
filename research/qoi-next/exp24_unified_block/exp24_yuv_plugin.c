/* exp24_yuv_plugin.c - perf14 plugin built against exp24 qoi_unified_block_exp.h, exposing
 * the legacy I420/YUVA420P formats to compare 420 throughput/instr against frozen ref21yuv.so.
 * Bench-only (side-effect check). */
#include "perf_plugin.h"
#define QOI_NEXT_IMPLEMENTATION
#include "qoi_unified_block_exp.h"
#include <stdlib.h>
#include <string.h>
#ifndef QY_NAME
#define QY_NAME "exp24yuv"
#endif
static int qy_plugin_fmt(int fmt) {
    if (fmt == P14_FMT_I420) return QOI_NEXT_I420;
    if (fmt == P14_FMT_YUVA420P) return QOI_NEXT_YUVA420P;
    return -1;
}
int p14_mask(void) {
    return (1 << P14_FMT_I420) | (1 << P14_FMT_YUVA420P)
        | (1 << (P14_FMT_I420 + 4)) | (1 << (P14_FMT_YUVA420P + 4));
}
const char *p14_name(void) { return QY_NAME; }
const char *p14_info(void) { return "exp24 YUV: copied QNC4 core + 444/RGB; 420 exposed"; }
int p14_encode(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt, void **out, size_t *out_size) {
    qoi_next_desc d; uint8_t *s = 0; size_t n = 0; int f = qy_plugin_fmt(fmt), r;
    (void)in_size;
    if (!in || !out || !out_size || f < 0) return 250;
    memset(&d, 0, sizeof d); d.width = width; d.height = height; d.format = (uint32_t)f;
    r = qoi_next_encode(in, &d, &s, &n);
    if (r != QOI_NEXT_OK) return r ? r : 252;
    *out = s; *out_size = n; return 0;
}
int p14_decode(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt, size_t expected_size, void **out, size_t *out_size) {
    qoi_next_desc d; void *p = 0; int f = qy_plugin_fmt(fmt), r;
    uint64_t cw, ch, rn;
    (void)width; (void)height;
    if (!in || !out || !out_size || f < 0) return 250;
    r = qoi_next_decode(in, in_size, &d, QOI_NEXT_KEEP, &p);
    if (r != QOI_NEXT_OK) return r ? r : 251;
    if (d.format != (uint32_t)f) { free(p); return 252; }
    cw = ((uint64_t)d.width + 1u) / 2u; ch = ((uint64_t)d.height + 1u) / 2u;
    rn = (uint64_t)d.width * d.height + 2u * cw * ch + (d.format == QOI_NEXT_YUVA420P ? (uint64_t)d.width * d.height : 0u);
    if (expected_size && expected_size != rn) { free(p); return 253; }
    *out = p; *out_size = (size_t)rn; return 0;
}
void p14_free(void *p) { free(p); }
int p14_encode_into(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt, uint8_t *out, size_t out_cap, uint8_t *workspace, size_t workspace_cap, size_t *out_size) { (void)in; (void)in_size; (void)width; (void)height; (void)fmt; (void)out; (void)out_cap; (void)workspace; (void)workspace_cap; (void)out_size; return 253; }
int p14_decode_into(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt, size_t expected_size, uint8_t *out, size_t out_cap, uint8_t *workspace, size_t workspace_cap, size_t *out_size) { (void)in; (void)in_size; (void)width; (void)height; (void)fmt; (void)expected_size; (void)out; (void)out_cap; (void)workspace; (void)workspace_cap; (void)out_size; return 253; }
