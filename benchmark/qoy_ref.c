#include "qoy_ref.h"

#include <stddef.h>

static unsigned char* g_qoy_ref_arena = NULL;

static unsigned char* bench_qoy_ref_alloc(size_t size) {
    (void)size;
    return g_qoy_ref_arena;
}

static void bench_qoy_ref_free(void* ptr) {
    (void)ptr;
}

#define QOY_MALLOC(sz) bench_qoy_ref_alloc(sz)
#define QOY_FREE(p) bench_qoy_ref_free(p)
#define QOY_IMPLEMENTATION
#define QOY_NO_STDIO
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wsign-compare"
#endif
#include "qoy.h"
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic pop
#endif

void qoy_ref_set_arena(unsigned char* arena) {
    g_qoy_ref_arena = arena;
}

int qoy_ref_encode_blocks(const unsigned char* blocks, unsigned int width, unsigned int height,
                          unsigned int channels, unsigned int colorspace) {
    qoy_desc d;
    int len = 0;
    void* p;
    d.width = width;
    d.height = height;
    d.channels = (unsigned char)channels;
    d.colorspace = (unsigned char)colorspace;
    p = qoy_encode(blocks, &d, &len, (int)channels, QOY_FORMAT_YCBCR420A);
    if (p == NULL || len <= 0) return -1;
    if ((unsigned char*)p != g_qoy_ref_arena) return -1;
    return len;
}

int qoy_ref_decode_blocks(const unsigned char* encoded, int size, unsigned int out_channels) {
    qoy_desc d;
    void* p;
    p = qoy_decode(encoded, size, &d, (int)out_channels, QOY_FORMAT_YCBCR420A);
    if (p == NULL) return -1;
    if ((unsigned char*)p != g_qoy_ref_arena) return -1;
    return 0;
}
