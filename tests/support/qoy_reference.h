#ifndef QOYPP_TEST_QOY_REFERENCE_H
#define QOYPP_TEST_QOY_REFERENCE_H

#ifdef __cplusplus
extern "C" {
#endif

unsigned qoy_ref_block_size(unsigned width, unsigned height, unsigned channels);
int qoy_ref_encode_block(const unsigned char* block, unsigned width, unsigned height,
                         unsigned channels, unsigned colorspace,
                         unsigned char* out, int out_cap);
int qoy_ref_decode_block(const unsigned char* encoded, int size, unsigned out_channels,
                         unsigned char* out_block, int out_cap);

#ifdef __cplusplus
}
#endif

#endif
