/* Generic QOI Next whole-image plugin; header selected with -I. Bench-only. */
#include "perf_plugin.h"
#define QOI_NEXT_IMPLEMENTATION
#include "qoi_next.h"
#include <stdlib.h>
#include <string.h>
#ifndef P13_INFO
#define P13_INFO "qoi_next generic whole-image plugin"
#endif
#ifndef P13_NAME
#define P13_NAME "qn"
#endif
static size_t p13_raw_bytes(uint32_t fmt, uint32_t w, uint32_t h) {
    uint64_t cw = ((uint64_t)w + 1u) / 2u, ch = ((uint64_t)h + 1u) / 2u;
    if (fmt == QOI_NEXT_RGB) return (size_t)((uint64_t)w * h * 3u);
    if (fmt == QOI_NEXT_RGBA) return (size_t)((uint64_t)w * h * 4u);
    if (fmt == QOI_NEXT_I420) return (size_t)((uint64_t)w * h + 2ull * cw * ch);
    return (size_t)(2ull * (uint64_t)w * h + 2ull * cw * ch);
}
int p13_mask(void) { return 0xFF; }
const char *p13_name(void) { return P13_NAME; }
const char *p13_info(void) { return P13_INFO; }
int p13_encode(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt,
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
int p13_decode(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt,
               size_t expected_size, void **out, size_t *out_size) {
    qoi_next_desc d; void *p = 0; int r; size_t n;
    (void)width; (void)height;
    if (!out || !out_size || fmt < 0 || fmt > 3) return 250;
    memset(&d, 0, sizeof d);
    r = qoi_next_decode(in, in_size, &d, (uint32_t)fmt, &p);
    if (r != QOI_NEXT_OK) return r ? r : 251;
    n = p13_raw_bytes(d.format, d.width, d.height);
    if (expected_size && n != expected_size) { free(p); return 252; }
    *out = p; *out_size = n; return 0;
}
void p13_free(void *p) { free(p); }
