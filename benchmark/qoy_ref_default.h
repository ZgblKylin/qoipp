#ifndef QOYPP_BENCH_QOY_REF_DEFAULT_H
#define QOYPP_BENCH_QOY_REF_DEFAULT_H

#ifdef __cplusplus
extern "C" {
#endif

// Reference end-to-end path: third_party/qoy.h pure YCbCr420A with the original
// default malloc/free. Explicit counters record QOY_MALLOC/QOY_FREE calls; the
// surrounding layout conversion is done by the benchmark harness.
// Three-channel block buffers must provide four extra readable bytes because
// upstream qoy.h reads the last 6-byte block as a 10-byte qoy_ycbcr420a_t.
void qoy_default_reset_counts(void);
unsigned long long qoy_default_alloc_count(void);
unsigned long long qoy_default_free_count(void);

// Encode blocks, free the allocated output, and return its length or -1.
int qoy_default_encode_run(const unsigned char* blocks, unsigned int width, unsigned int height,
                           unsigned int channels, unsigned int colorspace);

// Verification helper: encode blocks into a caller buffer (copy before free).
int qoy_default_encode_copy(const unsigned char* blocks, unsigned int width, unsigned int height,
                            unsigned int channels, unsigned int colorspace,
                            unsigned char* out, int out_cap);

// Allocate and decode into a block buffer using default malloc; the caller
// converts the blocks and calls qoy_default_free().
unsigned char* qoy_default_decode_alloc(const unsigned char* encoded, int size,
                                        unsigned int out_channels);
void qoy_default_free(unsigned char* blocks);

#ifdef __cplusplus
}
#endif

#endif
