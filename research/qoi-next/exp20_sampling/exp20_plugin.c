/* perf14 plugin for the exp20 path-A 4:2:0 adapter over the QOI-Plus YUV444 trait. */
#include "perf_plugin.h"
#define QOI_420_IMPLEMENTATION
#include "qoi_420_iface.h"
#include <stdlib.h>
#ifndef P14_NAME
#define P14_NAME "exp20qoi444"
#endif
static int p20_yuva(int fmt) {
    if (fmt == P14_FMT_I420) return 0;
    if (fmt == P14_FMT_YUVA420P) return 1;
    return -1;
}
int p14_mask(void) {
    return (1 << P14_FMT_I420) | (1 << P14_FMT_YUVA420P) |
           (1 << (P14_FMT_I420 + 4)) | (1 << (P14_FMT_YUVA420P + 4));
}
const char *p14_name(void) { return P14_NAME; }
const char *p14_info(void) {
    return "QOI-Plus YUV444 trait + path-A nearest-neighbour 4:2:0 adapter; malloc per call; e2e";
}
int p14_encode(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt,
               void **out, size_t *out_size) {
    int yuva = p20_yuva(fmt);
    size_t raw, cap, n;
    uint8_t *buf;
    if (yuva < 0 || !in || !out || !out_size) return 2;
    raw = qoi420_raw_size(width, height, yuva);
    if (raw == 0u || in_size != raw) return 3;
    cap = QOI_PLUS_HEADER_SIZE + (size_t)((uint64_t)width * height * 5u);
    buf = (uint8_t *)malloc(cap);
    if (!buf) return 1;
    n = qoi420_encode(in, width, height, yuva, buf, cap);
    if (n == 0u) { free(buf); return 1; }
    *out = buf; *out_size = n;
    return 0;
}
int p14_decode(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt,
               size_t expected_size, void **out, size_t *out_size) {
    int yuva = p20_yuva(fmt);
    size_t raw;
    uint8_t *buf;
    if (yuva < 0 || !in || !out || !out_size) return 2;
    raw = qoi420_raw_size(width, height, yuva);
    if (raw == 0u || (expected_size && expected_size != raw)) return 3;
    buf = (uint8_t *)malloc(raw);
    if (!buf) return 1;
    if (!qoi420_decode(in, in_size, width, height, yuva, buf, raw)) { free(buf); return 1; }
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