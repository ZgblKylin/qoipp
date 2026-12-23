#include "qoy_reference.h"

#include <stdlib.h>
#include <string.h>

#define QOY_IMPLEMENTATION
#define QOY_NO_STDIO
#include "qoy.h"

unsigned qoy_ref_block_size(unsigned width, unsigned height, unsigned channels) {
    return (unsigned)qoy_ycbcra_size((int)width, (int)height, (int)channels);
}

int qoy_ref_encode_block(const unsigned char* block, unsigned width, unsigned height,
                         unsigned channels, unsigned colorspace,
                         unsigned char* out, int out_cap) {
    qoy_desc d;
    d.width = width;
    d.height = height;
    d.channels = (unsigned char)channels;
    d.colorspace = (unsigned char)colorspace;
    int len = 0;
    void* p = NULL;
    if (channels == 3u) {
        const int logical_size = qoy_ycbcra_size((int)width, (int)height, 3);
        if (block == NULL || logical_size < 0) return -1;
        const size_t copy_size = (size_t)logical_size;
        unsigned char* padded = (unsigned char*)malloc(copy_size + 4u);
        if (padded == NULL) return -1;
        memcpy(padded, block, copy_size);
        memset(padded + copy_size, 0, 4u);
        p = qoy_encode(padded, &d, &len, (int)channels, QOY_FORMAT_YCBCR420A);
        free(padded);
    } else {
        p = qoy_encode(block, &d, &len, (int)channels, QOY_FORMAT_YCBCR420A);
    }
    if (p == NULL) return -1;
    if (len <= 0 || len > out_cap) {
        free(p);
        return -1;
    }
    memcpy(out, p, (size_t)len);
    free(p);
    return len;
}

int qoy_ref_decode_block(const unsigned char* encoded, int size, unsigned out_channels,
                         unsigned char* out_block, int out_cap) {
    qoy_desc d;
    void* p = qoy_decode(encoded, size, &d, (int)out_channels, QOY_FORMAT_YCBCR420A);
    if (p == NULL) return -1;
    unsigned need = (unsigned)qoy_ycbcra_size((int)d.width, (int)d.height, (int)out_channels);
    if ((int)need > out_cap) {
        free(p);
        return -1;
    }
    memcpy(out_block, p, need);
    free(p);
    return (int)need;
}
