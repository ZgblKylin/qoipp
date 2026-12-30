/* perf14 plugin for the optional exp20 path-B 2x2 packed I420 variant. */
#include "perf_plugin.h"
#define QOI_420P_IMPLEMENTATION
#include "qoi_420_pack.h"
#include <stdlib.h>
#ifndef P14_NAME
#define P14_NAME "exp20pack2x2"
#endif
int p14_mask(void) {
    return (1 << P14_FMT_I420) | (1 << (P14_FMT_I420 + 4));
}
const char *p14_name(void) { return P14_NAME; }
const char *p14_info(void) {
    return "QOI-Plus YUV444 trait + path-B 2x2 packed I420 (P0=4Y-ish, P1=YUV, alpha=255); malloc per call; e2e";
}
int p14_encode(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt,
               void **out, size_t *out_size) {
    size_t raw, cap, n, cw, chh;
    uint8_t *buf;
    if (fmt != P14_FMT_I420 || !in || !out || !out_size) return 2;
    raw = qoi420p_raw_size(width, height);
    if (raw == 0u || in_size != raw) return 3;
    cw = ((size_t)width + 1u) >> 1;
    chh = ((size_t)height + 1u) >> 1;
    cap = QOI_PLUS_HEADER_SIZE + 2u * cw * chh * 5u;
    buf = (uint8_t *)malloc(cap);
    if (!buf) return 1;
    n = qoi420p_encode(in, width, height, buf, cap);
    if (n == 0u) { free(buf); return 1; }
    *out = buf; *out_size = n;
    return 0;
}
int p14_decode(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt,
               size_t expected_size, void **out, size_t *out_size) {
    size_t raw;
    uint8_t *buf;
    if (fmt != P14_FMT_I420 || !in || !out || !out_size) return 2;
    raw = qoi420p_raw_size(width, height);
    if (raw == 0u || (expected_size && expected_size != raw)) return 3;
    buf = (uint8_t *)malloc(raw);
    if (!buf) return 1;
    if (!qoi420p_decode(in, in_size, width, height, buf, raw)) { free(buf); return 1; }
    *out = buf; *out_size = raw;
    return 0;
}
void p14_free(void *p) { free(p); }
int p14_encode_into(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt,
                    uint8_t *out, size_t out_cap, uint8_t *workspace, size_t workspace_cap,
                    size_t *out_size) {
    (void)in; (void)in_size;
    (void)width; (void)height;
    (void)fmt; (void)out;
    (void)out_cap; (void)workspace;
    (void)workspace_cap; (void)out_size;
    return 253;
}
int p14_decode_into(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt,
                    size_t expected_size, uint8_t *out, size_t out_cap, uint8_t *workspace,
                    size_t workspace_cap, size_t *out_size) {
    (void)in; (void)in_size;
    (void)width; (void)height;
    (void)fmt; (void)expected_size;
    (void)out; (void)out_cap;
    (void)workspace; (void)workspace_cap;
    (void)out_size;
    return 253;
}
