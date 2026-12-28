/* Uniform plugin ABI for perf13 measurement harness (bench-only). */
#ifndef PERF13_PLUGIN_H
#define PERF13_PLUGIN_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define P13_FMT_RGB24 0
#define P13_FMT_RGBA32 1
#define P13_FMT_I420 2
#define P13_FMT_YUVA420P 3
/* mask: bit (fmt) = encode supported, bit (fmt+4) = decode supported */
int p13_mask(void);
const char *p13_name(void);
const char *p13_info(void);
int p13_encode(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt,
               void **out, size_t *out_size);
int p13_decode(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt,
               size_t expected_size, void **out, size_t *out_size);
void p13_free(void *p);
/* Optional: convert raw into the codec's native input buffer outside the timed loop. */
int p13_prepare(const uint8_t *raw, size_t raw_size, uint32_t width, uint32_t height, int fmt,
                uint8_t **out, size_t *out_size);
#ifdef __cplusplus
}
#endif
#endif
