/* perf14 plugin for the EX16 RGB/RGBA prototype codec (bench-only). */
#include "perf_plugin.h"
#include "ex16_rgb.h"
#include <stdlib.h>
#include <string.h>

#ifndef EX16RGB_NAME
#define EX16RGB_NAME "ex16rgb"
#endif
int p14_mask(void) { return (1 << P14_FMT_RGB24) | (1 << P14_FMT_RGBA32) | (1 << (P14_FMT_RGB24 + 4)) | (1 << (P14_FMT_RGBA32 + 4)); }
const char *p14_name(void) { return EX16RGB_NAME; }
const char *p14_info(void) { return "EX16 RGB/RGBA 16x1 macro-group prototype"; }
int p14_encode(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt,
               void **out, size_t *out_size) {
    uint8_t *s = 0; size_t n = 0; int r, nch;
    if (!in || !out || !out_size) return 250;
    if (fmt != P14_FMT_RGB24 && fmt != P14_FMT_RGBA32) return 250;
    nch = (fmt == P14_FMT_RGB24) ? 3 : 4;
    if (in_size != (size_t)width * (size_t)height * (size_t)nch) return 254;
    r = ex16rgb_encode(in, width, height, nch, &s, &n);
    if (r != EX16_OK) return r ? r : 251;
    *out = s; *out_size = n; return 0;
}
int p14_decode(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt,
               size_t expected_size, void **out, size_t *out_size) {
    uint8_t *p = 0; size_t n = 0; uint32_t dw = 0, dh = 0; int dc = 0, r;
    if (!in || !out || !out_size) return 250;
    if (fmt != P14_FMT_RGB24 && fmt != P14_FMT_RGBA32) return 250;
    r = ex16rgb_decode(in, in_size, &dw, &dh, &dc, &p, &n);
    if (r != EX16_OK) return r ? r : 251;
    if (dw != width || dh != height || dc != ((fmt == P14_FMT_RGB24) ? 3 : 4)) { free(p); return 252; }
    if (expected_size && n != expected_size) { free(p); return 252; }
    *out = p; *out_size = n; return 0;
}
void p14_free(void *p) { free(p); }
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
