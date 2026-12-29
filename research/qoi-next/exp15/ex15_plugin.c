/* perf14 plugin for the EX15 experimental I420-only codec. Bench-only. */
#include "perf_plugin.h"
#include "ex15.h"
#include <stdlib.h>
#include <string.h>

#ifndef EX15_NAME
#define EX15_NAME "ex15"
#endif
int p14_mask(void) { return (1 << P14_FMT_I420) | (1 << (P14_FMT_I420 + 4)); }
const char *p14_name(void) { return EX15_NAME; }
const char *p14_info(void) { return "EX15 experimental I420-only block codec"; }
int p14_encode(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt,
               void **out, size_t *out_size) {
    uint8_t *s = 0; size_t n = 0; int r;
    (void)in_size;
    if (!out || !out_size || fmt != P14_FMT_I420) return 250;
    r = ex15_encode(in, width, height, &s, &n);
    if (r != EX15_OK) return r ? r : 251;
    *out = s; *out_size = n; return 0;
}
int p14_decode(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt,
               size_t expected_size, void **out, size_t *out_size) {
    uint8_t *p = 0; size_t n = 0; uint32_t w = 0, h = 0; int r;
    (void)width; (void)height;
    if (!out || !out_size || fmt != P14_FMT_I420) return 250;
    r = ex15_decode(in, in_size, &w, &h, &p, &n);
    if (r != EX15_OK) return r ? r : 251;
    if (expected_size && n != expected_size) { free(p); return 252; }
    *out = p; *out_size = n; return 0;
}
void p14_free(void *p) { free(p); }
#ifdef EX15_COUNTERS
size_t p14_counters(uint64_t *out, size_t n) {
    size_t i, m = 48;
    if (n < m) m = n;
    for (i = 0; i < m; i++) out[i] = ex15_stat[i];
    return 48;
}
void p14_counters_reset(void) { memset(ex15_stat, 0, sizeof ex15_stat); }
#endif
int p14_encode_into(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt,
                    uint8_t *out, size_t out_cap, uint8_t *workspace, size_t workspace_cap, size_t *out_size) {
    (void)in; (void)in_size; (void)width; (void)height; (void)fmt; (void)out; (void)out_cap;
    (void)workspace; (void)workspace_cap; (void)out_size; return 253;
}
int p14_decode_into(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt,
                    size_t expected_size, uint8_t *out, size_t out_cap, uint8_t *workspace,
                    size_t workspace_cap, size_t *out_size) {
    (void)in; (void)in_size; (void)width; (void)height; (void)fmt; (void)expected_size; (void)out;
    (void)out_cap; (void)workspace; (void)workspace_cap; (void)out_size; return 253;
}
