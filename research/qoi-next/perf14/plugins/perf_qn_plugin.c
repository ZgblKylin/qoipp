/* Generic QNC2 whole-image plugin. Header selected with -I; bench-only. */
#include "perf_plugin.h"
#define QOI_NEXT_IMPLEMENTATION
#include "qoi_next.h"
#include <stdlib.h>
#include <string.h>
#ifndef P14_NAME
#define P14_NAME "qn"
#endif
#ifndef P14_INFO
#define P14_INFO "QNC2 probe variant"
#endif
static size_t p14_raw_bytes(uint32_t fmt, uint32_t w, uint32_t h) {
    uint64_t cw = ((uint64_t)w + 1u) / 2u, ch = ((uint64_t)h + 1u) / 2u;
    if (fmt == QOI_NEXT_RGB) return (size_t)((uint64_t)w * h * 3u);
    if (fmt == QOI_NEXT_RGBA) return (size_t)((uint64_t)w * h * 4u);
    if (fmt == QOI_NEXT_I420) return (size_t)((uint64_t)w * h + 2ull * cw * ch);
    return (size_t)(2ull * (uint64_t)w * h + 2ull * cw * ch);
}
int p14_mask(void) { return 0xFF; }
const char *p14_name(void) { return P14_NAME; }
const char *p14_info(void) { return P14_INFO; }
int p14_encode(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt,
               void **out, size_t *out_size) {
    qoi_next_desc d;
    uint8_t *s = 0; size_t n = 0; int r;
    (void)in_size;
    if (!out || !out_size || fmt < 0 || fmt > 3) return 250;
    memset(&d, 0, sizeof d);
    d.width = width; d.height = height; d.format = (uint32_t)fmt;
    if (fmt == QOI_NEXT_YUVA420P) d.flags = QOI_NEXT_ROW_RUN;
    r = qoi_next_encode(in, &d, &s, &n);
    if (r != QOI_NEXT_OK) return r ? r : 251;
    *out = s; *out_size = n; return 0;
}
int p14_decode(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt,
               size_t expected_size, void **out, size_t *out_size) {
    qoi_next_desc d; void *p = 0; int r; size_t n;
    (void)width; (void)height;
    if (!out || !out_size || fmt < 0 || fmt > 3) return 250;
    memset(&d, 0, sizeof d);
    r = qoi_next_decode(in, in_size, &d, (uint32_t)fmt, &p);
    if (r != QOI_NEXT_OK) return r ? r : 251;
    n = p14_raw_bytes(d.format, d.width, d.height);
    if (expected_size && n != expected_size) { free(p); return 252; }
    *out = p; *out_size = n; return 0;
}
void p14_free(void *p) { free(p); }
#ifndef P14_NO_INTO
int p14_encode_into(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt,
                    uint8_t *out, size_t out_cap, uint8_t *workspace, size_t workspace_cap, size_t *out_size) {
    qoi_next_desc d; int r; (void)in_size; (void)workspace; (void)workspace_cap;
    if (!out || !out_size || fmt < 0 || fmt > 3) return 250;
    memset(&d, 0, sizeof d);
    d.width = width; d.height = height; d.format = (uint32_t)fmt;
    if (fmt == QOI_NEXT_YUVA420P) d.flags = QOI_NEXT_ROW_RUN;
    r = qoi_next_encode_into(in, &d, out, out_cap, out_size);
    return r == QOI_NEXT_OK ? 0 : (r ? r : 251);
}
int p14_decode_into(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt,
                    size_t expected_size, uint8_t *out, size_t out_cap, uint8_t *workspace,
                    size_t workspace_cap, size_t *out_size) {
    qoi_next_desc d; int r; (void)width; (void)height; (void)workspace; (void)workspace_cap;
    if (!out || !out_size || fmt < 0 || fmt > 3) return 250;
    memset(&d, 0, sizeof d);
    r = qoi_next_decode_into(in, in_size, &d, (uint32_t)fmt, out, out_cap, out_size);
    if (r != QOI_NEXT_OK) return r ? r : 251;
    if (expected_size && *out_size != expected_size) return 252;
    return 0;
}
#else
int p14_encode_into(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt,
                    uint8_t *out, size_t out_cap, uint8_t *workspace, size_t workspace_cap, size_t *out_size) {
    (void)in; (void)in_size; (void)width; (void)height; (void)fmt;
    (void)out; (void)out_cap; (void)workspace; (void)workspace_cap; (void)out_size; return 253;
}
int p14_decode_into(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt,
                    size_t expected_size, uint8_t *out, size_t out_cap, uint8_t *workspace,
                    size_t workspace_cap, size_t *out_size) {
    (void)in; (void)in_size; (void)width; (void)height; (void)fmt; (void)expected_size;
    (void)out; (void)out_cap; (void)workspace; (void)workspace_cap; (void)out_size; return 253;
}
#endif
#ifdef QN_PROBE_COUNTERS
size_t p14_counters(uint64_t *out, size_t n) {
    size_t i, m = 8; if (n < m) m = n;
    for (i = 0; i < m; i++) out[i] = qn_pstat[i];
    return 8;
}
void p14_counters_reset(void) {
    for (int i = 0; i < 8; i++) qn_pstat[i] = 0;
}
#endif