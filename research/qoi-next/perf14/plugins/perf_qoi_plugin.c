/* Upstream phoboslab qoi.h C plugin with bench-only runtime allocator switch. */
#include "perf_plugin.h"
#include <stdlib.h>
#include <string.h>
static uint8_t *p14_qoi_buf;
static size_t p14_qoi_cap;
static int p14_qoi_pre;
static void *p14_qoi_alloc(size_t n) {
    if (!p14_qoi_pre) return malloc(n);
    if (n > p14_qoi_cap) return NULL;
    return p14_qoi_buf;
}
static void __attribute__((unused)) p14_qoi_dealloc(void *p) {
    if (!p14_qoi_pre) free(p);
}
#define QOI_MALLOC(sz) p14_qoi_alloc(sz)
#define QOI_FREE(p) p14_qoi_dealloc(p)
#define QOI_NO_STDIO
#define QOI_IMPLEMENTATION
#include "qoi.h"
int p14_mask(void) {
    return (1 << P14_FMT_RGB24) | (1 << P14_FMT_RGBA32) |
           (1 << (P14_FMT_RGB24 + 4)) | (1 << (P14_FMT_RGBA32 + 4));
}
const char *p14_name(void) { return "qoi_c"; }
const char *p14_info(void) {
    return "third_party/qoi.h C; public mode per-call malloc via runtime hook; prealloc mode returns caller buffer; no workspace used";
}
int p14_encode(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt,
               void **out, size_t *out_size) {
    qoi_desc d; int n = 0; void *p; (void)in_size;
    if (!out || !out_size || (fmt != P14_FMT_RGB24 && fmt != P14_FMT_RGBA32)) return 2;
    memset(&d, 0, sizeof d);
    d.width = width; d.height = height;
    d.channels = (unsigned char)(fmt == P14_FMT_RGB24 ? 3 : 4); d.colorspace = QOI_SRGB;
    p14_qoi_pre = 0;
    p = qoi_encode(in, &d, &n);
    if (!p || n <= 0) { if (p) free(p); return 1; }
    *out = p; *out_size = (size_t)n; return 0;
}
int p14_decode(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt,
               size_t expected_size, void **out, size_t *out_size) {
    qoi_desc d; void *p; size_t n; (void)width; (void)height;
    if (!out || !out_size || (fmt != P14_FMT_RGB24 && fmt != P14_FMT_RGBA32)) return 2;
    memset(&d, 0, sizeof d);
    p14_qoi_pre = 0;
    p = qoi_decode(in, (int)in_size, &d, fmt == P14_FMT_RGB24 ? 3 : 4);
    if (!p) return 1;
    n = (size_t)d.width * (size_t)d.height * (fmt == P14_FMT_RGB24 ? 3u : 4u);
    if (expected_size && n != expected_size) { free(p); return 3; }
    *out = p; *out_size = n; return 0;
}
void p14_free(void *p) { free(p); }
int p14_encode_into(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt,
                    uint8_t *out, size_t out_cap, uint8_t *workspace, size_t workspace_cap, size_t *out_size) {
    qoi_desc d; int n = 0; void *p;
    uint64_t need; (void)in_size; (void)workspace; (void)workspace_cap;
    if (!out || !out_size || (fmt != P14_FMT_RGB24 && fmt != P14_FMT_RGBA32)) return 2;
    need = (uint64_t)width * height * (fmt == P14_FMT_RGB24 ? 4u : 5u) + 22u;
    if (need > out_cap) return 4;
    memset(&d, 0, sizeof d);
    d.width = width; d.height = height;
    d.channels = (unsigned char)(fmt == P14_FMT_RGB24 ? 3 : 4); d.colorspace = QOI_SRGB;
    p14_qoi_buf = out; p14_qoi_cap = out_cap; p14_qoi_pre = 1;
    p = qoi_encode(in, &d, &n);
    p14_qoi_pre = 0;
    if (p != out || n <= 0) return 1;
    *out_size = (size_t)n; return 0;
}
int p14_decode_into(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt,
                    size_t expected_size, uint8_t *out, size_t out_cap, uint8_t *workspace,
                    size_t workspace_cap, size_t *out_size) {
    qoi_desc d; void *p; size_t n; (void)width; (void)height; (void)workspace; (void)workspace_cap;
    if (!out || !out_size || (fmt != P14_FMT_RGB24 && fmt != P14_FMT_RGBA32)) return 2;
    if (out_cap < expected_size) return 4;
    memset(&d, 0, sizeof d);
    p14_qoi_buf = out; p14_qoi_cap = out_cap; p14_qoi_pre = 1;
    p = qoi_decode(in, (int)in_size, &d, fmt == P14_FMT_RGB24 ? 3 : 4);
    p14_qoi_pre = 0;
    if (p != out) return 1;
    n = (size_t)d.width * (size_t)d.height * (fmt == P14_FMT_RGB24 ? 3u : 4u);
    if (n != expected_size) return 3;
    *out_size = n; return 0;
}