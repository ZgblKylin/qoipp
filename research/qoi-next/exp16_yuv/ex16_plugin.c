/* perf14 plugin for the EX16 YUV prototype (I420 + YUVA420P). Bench-only. */
#include "perf_plugin.h"
#include "ex16_yuv.h"
#include <stdlib.h>
#include <string.h>

#ifndef EX16_NAME
#define EX16_NAME "ex16"
#endif

static int ex16_plugin_fmt(int fmt) {
    if (fmt == P14_FMT_I420) return EX16_FMT_I420;
    if (fmt == P14_FMT_YUVA420P) return EX16_FMT_YUVA420P;
    return -1;
}

int p14_mask(void) {
    return (1 << P14_FMT_I420) | (1 << P14_FMT_YUVA420P) |
           (1 << (P14_FMT_I420 + 4)) | (1 << (P14_FMT_YUVA420P + 4));
}
const char *p14_name(void) { return EX16_NAME; }
const char *p14_info(void) { return "EX16 YUV prototype: 32x2 macro-group, 16-sample byte-aligned SWAR blocks"; }

int p14_encode(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt,
               void **out, size_t *out_size) {
    uint8_t *s = 0;
    size_t n = 0;
    int f = ex16_plugin_fmt(fmt), r;
    if (!out || !out_size || f < 0) return 250;
    if (in_size != ex16_yuv_raw_size(width, height, f)) return 251;
    r = ex16_yuv_encode(in, width, height, f, &s, &n);
    if (r != EX16_OK) return r ? r : 252;
    *out = s;
    *out_size = n;
    return 0;
}
int p14_decode(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt,
               size_t expected_size, void **out, size_t *out_size) {
    uint8_t *p = 0;
    size_t n = 0;
    uint32_t w = 0, h = 0;
    int f = 0, r;
    (void)width; (void)height;
    if (!out || !out_size) return 250;
    r = ex16_yuv_decode(in, in_size, &w, &h, &f, &p, &n);
    if (r != EX16_OK) return r ? r : 252;
    if (f != ex16_plugin_fmt(fmt) || (expected_size && n != expected_size)) { free(p); return 253; }
    *out = p;
    *out_size = n;
    return 0;
}
void p14_free(void *p) { free(p); }
#ifdef EX16_COUNTERS
size_t p14_counters(uint64_t *out, size_t n) {
    size_t i, m = 64;
    if (n < m) m = n;
    for (i = 0; i < m; i++) out[i] = ex16_stat[i];
    return 64;
}
void p14_counters_reset(void) { memset(ex16_stat, 0, sizeof ex16_stat); }
#endif
