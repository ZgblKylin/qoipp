/* System liblz4 raw-block plugin: public malloc wrapper and preallocated extState/out. */
#include "perf_plugin.h"
#include <lz4.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int p14_mask(void) { return 0xFF; }
const char *p14_name(void) { return "lz4_fast"; }
const char *p14_info(void) {
    static char info[320];
    if (!info[0]) snprintf(info, sizeof info,
        "liblz4 %s; raw block; accel=1; public mode malloc(bound)/malloc(raw) per call; prealloc mode LZ4_compress_fast_extState(LZ4_sizeofState in caller workspace)+LZ4_decompress_safe into caller output; no frame/checksum",
        LZ4_versionString());
    return info;
}
int p14_encode(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt,
               void **out, size_t *out_size) {
    int cap, n; uint8_t *dst; (void)width; (void)height; (void)fmt;
    if (!out || !out_size || in_size == 0u || in_size > 0x7FFFFFFFu) return 2;
    cap = LZ4_compressBound((int)in_size); if (cap <= 0) return 3;
    dst = (uint8_t *)malloc((size_t)cap); if (!dst) return 4;
    n = LZ4_compress_fast((const char *)in, (char *)dst, (int)in_size, cap, 1);
    if (n <= 0) { free(dst); return 5; }
    *out = dst; *out_size = (size_t)n; return 0;
}
int p14_decode(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt,
               size_t expected_size, void **out, size_t *out_size) {
    uint8_t *dst; int n; (void)width; (void)height; (void)fmt;
    if (!out || !out_size || in_size == 0u || in_size > 0x7FFFFFFFu || expected_size == 0u || expected_size > 0x7FFFFFFFu) return 2;
    dst = (uint8_t *)malloc(expected_size); if (!dst) return 4;
    n = LZ4_decompress_safe((const char *)in, (char *)dst, (int)in_size, (int)expected_size);
    if (n < 0 || (size_t)n != expected_size) { free(dst); return 5; }
    *out = dst; *out_size = expected_size; return 0;
}
void p14_free(void *p) { free(p); }
int p14_encode_into(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt,
                    uint8_t *out, size_t out_cap, uint8_t *workspace, size_t workspace_cap, size_t *out_size) {
    int n; (void)width; (void)height; (void)fmt;
    if (!out || !out_size || in_size == 0u || in_size > 0x7FFFFFFFu) return 2;
    if (!workspace || workspace_cap < (size_t)LZ4_sizeofState()) return 4;
    if (out_cap < (size_t)LZ4_compressBound((int)in_size)) return 4;
    n = LZ4_compress_fast_extState(workspace, (const char *)in, (char *)out, (int)in_size, (int)out_cap, 1);
    if (n <= 0) return 5;
    *out_size = (size_t)n; return 0;
}
int p14_decode_into(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt,
                    size_t expected_size, uint8_t *out, size_t out_cap, uint8_t *workspace,
                    size_t workspace_cap, size_t *out_size) {
    int n; (void)width; (void)height; (void)fmt; (void)workspace; (void)workspace_cap;
    if (!out || !out_size || in_size == 0u || in_size > 0x7FFFFFFFu || expected_size == 0u || expected_size > 0x7FFFFFFFu) return 2;
    if (out_cap < expected_size) return 4;
    n = LZ4_decompress_safe((const char *)in, (char *)out, (int)in_size, (int)expected_size);
    if (n < 0 || (size_t)n != expected_size) return 5;
    *out_size = expected_size; return 0;
}