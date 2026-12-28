/* Uniform plugin ABI for the perf14 scalar measurement harness (bench-only). */
#ifndef PERF14_PLUGIN_H
#define PERF14_PLUGIN_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define P14_FMT_RGB24 0
#define P14_FMT_RGBA32 1
#define P14_FMT_I420 2
#define P14_FMT_YUVA420P 3
/* mask: bit (fmt) = encode supported, bit (fmt+4) = decode supported */
int p14_mask(void);
const char *p14_name(void);
const char *p14_info(void);
/* Public whole-image API: per-call output allocation; free with p14_free. */
int p14_encode(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt,
               void **out, size_t *out_size);
int p14_decode(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt,
               size_t expected_size, void **out, size_t *out_size);
void p14_free(void *p);
/* Caller-owned output/workspace, reused across calls; no codec heap allocation. */
int p14_encode_into(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt,
                    uint8_t *out, size_t out_cap, uint8_t *workspace, size_t workspace_cap, size_t *out_size);
int p14_decode_into(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt,
                    size_t expected_size, uint8_t *out, size_t out_cap, uint8_t *workspace,
                    size_t workspace_cap, size_t *out_size);
/* Optional: prepare native input outside the core timing loop (QOY core only). */
int p14_prepare(const uint8_t *raw, size_t raw_size, uint32_t width, uint32_t height, int fmt,
                uint8_t **out, size_t *out_size);
/* Optional: pruned gap8 counters (counting build only). */
size_t p14_counters(uint64_t *out, size_t n);
void p14_counters_reset(void);
#ifdef __cplusplus
}
#endif
#endif