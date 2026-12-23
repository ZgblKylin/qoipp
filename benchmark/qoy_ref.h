#ifndef QOYPP_BENCH_QOY_REF_H
#define QOYPP_BENCH_QOY_REF_H

#ifdef __cplusplus
extern "C" {
#endif

// Reference core: third_party/qoy.h pure YCbCr420A path with QOY_MALLOC/QOY_FREE
// routed to a caller-provided preallocated arena. The caller sets the arena
// before encoding or decoding; timed reference calls perform no heap allocation.
void qoy_ref_set_arena(unsigned char* arena);

// Encode a pure YCbCr420A block-interleaved buffer. Returns the encoded length
// written into the arena or -1 on failure. Three-channel block buffers must
// provide four extra readable bytes (review P1).
int qoy_ref_encode_blocks(const unsigned char* blocks, unsigned int width, unsigned int height,
                          unsigned int channels, unsigned int colorspace);

// Decode into the YCbCr420A block buffer stored in the arena. Returns 0 on
// success or -1 on failure.
int qoy_ref_decode_blocks(const unsigned char* encoded, int size, unsigned int out_channels);

#ifdef __cplusplus
}
#endif

#endif
