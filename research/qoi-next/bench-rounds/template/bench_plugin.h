/* qoi-next bench-rounds plugin ABI (C99, shared object).
 * The plugin owns all codec state and must not rely on driver globals.
 * Every output buffer returned via out/out_size is allocated by the plugin
 * and released by the driver through qnb_free(). */
#ifndef QNB_BENCH_PLUGIN_H
#define QNB_BENCH_PLUGIN_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    QNB_FMT_RGB24 = 0,
    QNB_FMT_RGBA32 = 1,
    QNB_FMT_I420 = 2,
    QNB_FMT_YUVA420P = 3,
    QNB_FMT_COUNT = 4
};

/* bit (0..3): encode supported for fmt 0..3; bit (4..7): decode supported. */
int qnb_mask(void);
const char *qnb_name(void);
const char *qnb_info(void);

/* Whole-image public API. Return 0 on success and fill the out and out_size
 * pointers with a plugin-allocated buffer (free with qnb_free). raw_size is the
 * exact byte size of the planar/packed raw layout described by fmt. */
int qnb_encode(const uint8_t *raw, size_t raw_size, uint32_t w, uint32_t h, int fmt,
               void **out, size_t *out_size);
int qnb_decode(const uint8_t *stream, size_t stream_size, uint32_t w, uint32_t h, int fmt,
               void **out, size_t *out_size);

/* Release a buffer returned by qnb_encode/qnb_decode. */
void qnb_free(void *p);

#ifdef __cplusplus
}
#endif

#endif /* QNB_BENCH_PLUGIN_H */
