/* System liblz4 raw-block plugin: LZ4_compress_fast(acceleration=1) + LZ4_decompress_safe. Bench-only. */
#include "perf_plugin.h"
#include <lz4.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int p13_mask(void) { return 0xFF; }
const char *p13_name(void) { return "lz4_fast"; }
const char *p13_info(void) {
    static char info[256];
    if (!info[0]) snprintf(info, sizeof info, "system liblz4 %s; raw LZ4 block API; LZ4_compress_fast acceleration=1; LZ4_decompress_safe; per-call malloc(bound)/malloc(raw) included; no frame/checksum", LZ4_versionString());
    return info;
}
int p13_encode(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt,
               void **out, size_t *out_size) {
    int cap, n; uint8_t *dst;
    (void)width; (void)height; (void)fmt;
    if (!out || !out_size || in_size == 0u || in_size > 0x7FFFFFFFu) return 2;
    cap = LZ4_compressBound((int)in_size);
    if (cap <= 0) return 3;
    dst = (uint8_t *)malloc((size_t)cap);
    if (!dst) return 4;
    n = LZ4_compress_fast((const char *)in, (char *)dst, (int)in_size, cap, 1);
    if (n <= 0) { free(dst); return 5; }
    *out = dst; *out_size = (size_t)n; return 0;
}
int p13_decode(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt,
               size_t expected_size, void **out, size_t *out_size) {
    uint8_t *dst; int n;
    (void)width; (void)height; (void)fmt;
    if (!out || !out_size || in_size == 0u || in_size > 0x7FFFFFFFu || expected_size == 0u || expected_size > 0x7FFFFFFFu) return 2;
    dst = (uint8_t *)malloc(expected_size);
    if (!dst) return 4;
    n = LZ4_decompress_safe((const char *)in, (char *)dst, (int)in_size, (int)expected_size);
    if (n < 0 || (size_t)n != expected_size) { free(dst); return 5; }
    *out = dst; *out_size = expected_size; return 0;
}
void p13_free(void *p) { free(p); }
