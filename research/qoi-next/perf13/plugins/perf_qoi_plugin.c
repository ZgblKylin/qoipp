/* Upstream phoboslab qoi.h C plugin (QOI_IMPLEMENTATION). Bench-only. */
#include "perf_plugin.h"
#define QOI_NO_STDIO
#define QOI_IMPLEMENTATION
#include "qoi.h"
#include <stdlib.h>
#include <string.h>
int p13_mask(void) { return (1 << P13_FMT_RGB24) | (1 << P13_FMT_RGBA32) | (1 << (P13_FMT_RGB24 + 4)) | (1 << (P13_FMT_RGBA32 + 4)); }
const char *p13_name(void) { return "qoi_c"; }
const char *p13_info(void) { return "third_party/qoi.h C implementation; qoi_encode/qoi_decode; default malloc/free; QOI_SRGB"; }
int p13_encode(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt,
               void **out, size_t *out_size) {
    qoi_desc d; int n = 0; void *p;
    (void)in_size;
    if (!out || !out_size || (fmt != P13_FMT_RGB24 && fmt != P13_FMT_RGBA32)) return 2;
    memset(&d, 0, sizeof d);
    d.width = width; d.height = height; d.channels = (unsigned char)(fmt == P13_FMT_RGB24 ? 3 : 4); d.colorspace = QOI_SRGB;
    p = qoi_encode(in, &d, &n);
    if (!p || n <= 0) { if (p) free(p); return 1; }
    *out = p; *out_size = (size_t)n; return 0;
}
int p13_decode(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt,
               size_t expected_size, void **out, size_t *out_size) {
    qoi_desc d; void *p; size_t n;
    (void)width; (void)height;
    if (!out || !out_size || (fmt != P13_FMT_RGB24 && fmt != P13_FMT_RGBA32)) return 2;
    memset(&d, 0, sizeof d);
    p = qoi_decode(in, (int)in_size, &d, fmt == P13_FMT_RGB24 ? 3 : 4);
    if (!p) return 1;
    n = (size_t)d.width * (size_t)d.height * (fmt == P13_FMT_RGB24 ? 3u : 4u);
    if (expected_size && n != expected_size) { free(p); return 3; }
    *out = p; *out_size = n; return 0;
}
void p13_free(void *p) { free(p); }
