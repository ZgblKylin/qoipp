/* Bench-only perf14 plugin ABI wrapper for the unified QOI-Plus trait codec. */
#include "perf_plugin.h"
#define QOI_UNIFIED_IMPLEMENTATION
#include "qoi_unified.h"
#include <stdlib.h>
#include <string.h>
#ifndef P14_NAME
#define P14_NAME "qpu_unified"
#endif
#ifndef P14_INFO
#define P14_INFO "Round21 unified QOI-Plus trait core: RGB24/RGBA32 packed fast path; I444/YUVA444P + view API not in this plugin"
#endif
static uint32_t p14_rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static int p14_header_ok(const uint8_t *in, size_t n, uint32_t w, uint32_t h, int fmt) {
    if (!in || n < QPU_HEADER_SIZE) return 0;
    return in[0] == 0x51u && in[1] == 0x50u && in[2] == (fmt == P14_FMT_RGB24 ? 3u : 4u) &&
           in[3] == QPU_MODEL_RGB && p14_rd32(in + 4) == w && p14_rd32(in + 8) == h;
}
static size_t p14_raw_size(uint32_t w, uint32_t h, int fmt) {
    uint64_t n = (uint64_t)w * h;
    if (n == 0u || n > 400000000u) return 0u;
    return (size_t)(n * (fmt == P14_FMT_RGB24 ? 3u : 4u));
}
int p14_mask(void) {
    return (1 << P14_FMT_RGB24) | (1 << P14_FMT_RGBA32) |
           (1 << (P14_FMT_RGB24 + 4)) | (1 << (P14_FMT_RGBA32 + 4));
}
const char *p14_name(void) { return P14_NAME; }
const char *p14_info(void) { return P14_INFO; }
int p14_encode(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt,
               void **out, size_t *out_size) {
    unsigned ch = fmt == P14_FMT_RGB24 ? 3u : 4u;
    size_t raw = p14_raw_size(width, height, fmt), cap, n;
    uint8_t *buf;
    if (!out || !out_size || (fmt != P14_FMT_RGB24 && fmt != P14_FMT_RGBA32)) return 2;
    if (!in || raw == 0u || in_size != raw) return 3;
    cap = QPU_HEADER_SIZE + (size_t)((uint64_t)width * height * 5u);
    buf = (uint8_t *)malloc(cap);
    if (!buf) return 1;
    n = qpu_encode(in, width, height, ch, buf, cap);
    if (n == 0u) { free(buf); return 1; }
    *out = buf; *out_size = n; return 0;
}
int p14_decode(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt,
               size_t expected_size, void **out, size_t *out_size) {
    size_t raw = p14_raw_size(width, height, fmt), n;
    uint8_t *buf;
    if (!out || !out_size || (fmt != P14_FMT_RGB24 && fmt != P14_FMT_RGBA32)) return 2;
    if (raw == 0u || !p14_header_ok(in, in_size, width, height, fmt)) return 3;
    if (expected_size && expected_size != raw) return 3;
    buf = (uint8_t *)malloc(raw);
    if (!buf) return 1;
    n = qpu_decode(in, in_size, buf, raw);
    if (n != raw) { free(buf); return 1; }
    *out = buf; *out_size = n; return 0;
}
void p14_free(void *p) { free(p); }
int p14_encode_into(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt,
                    uint8_t *out, size_t out_cap, uint8_t *workspace, size_t workspace_cap, size_t *out_size) {
    unsigned ch = fmt == P14_FMT_RGB24 ? 3u : 4u;
    size_t raw = p14_raw_size(width, height, fmt), n;
    (void)workspace; (void)workspace_cap;
    if (!out || !out_size || (fmt != P14_FMT_RGB24 && fmt != P14_FMT_RGBA32)) return 2;
    if (!in || raw == 0u || in_size != raw) return 3;
    n = qpu_encode(in, width, height, ch, out, out_cap);
    if (n == 0u) return 1;
    *out_size = n; return 0;
}
int p14_decode_into(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt,
                    size_t expected_size, uint8_t *out, size_t out_cap, uint8_t *workspace,
                    size_t workspace_cap, size_t *out_size) {
    size_t raw = p14_raw_size(width, height, fmt), n;
    (void)workspace; (void)workspace_cap;
    if (!out || !out_size || (fmt != P14_FMT_RGB24 && fmt != P14_FMT_RGBA32)) return 2;
    if (raw == 0u || (expected_size && expected_size != raw)) return 3;
    if (!p14_header_ok(in, in_size, width, height, fmt)) return 3;
    if (out_cap < raw) return 4;
    n = qpu_decode(in, in_size, out, out_cap);
    if (n != raw) return 1;
    *out_size = n; return 0;
}
