#include "qoy_ref_default.h"

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

static unsigned long long g_qoy_default_allocs = 0;
static unsigned long long g_qoy_default_frees = 0;

static unsigned char* bench_qoy_default_alloc(size_t size) {
    ++g_qoy_default_allocs;
    return (unsigned char*)malloc(size);
}

static void bench_qoy_default_free(void* ptr) {
    if (ptr != NULL) ++g_qoy_default_frees;
    free(ptr);
}

#define QOY_MALLOC(sz) bench_qoy_default_alloc(sz)
#define QOY_FREE(p) bench_qoy_default_free(p)

// Keep the second qoy.h implementation out of the arena reference symbols.
#define qoy_write_32 qoy_bench_core_write_32
#define qoy_read_32 qoy_bench_core_read_32
#define qoy_ycbcra_size qoy_bench_core_ycbcra_size
#define qoy_rgba_to_ycbcra qoy_bench_core_rgba_to_ycbcra
#define qoy_ycbcra_to_rgba qoy_bench_core_ycbcra_to_rgba
#define qoy_encode qoy_bench_core_encode
#define qoy_decode qoy_bench_core_decode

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

void qoy_default_reset_counts(void) {
    g_qoy_default_allocs = 0;
    g_qoy_default_frees = 0;
}

unsigned long long qoy_default_alloc_count(void) {
    return g_qoy_default_allocs;
}

unsigned long long qoy_default_free_count(void) {
    return g_qoy_default_frees;
}

int qoy_default_encode_run(const unsigned char* blocks, unsigned int width, unsigned int height,
                           unsigned int channels, unsigned int colorspace) {
    qoy_desc d;
    int len = 0;
    void* p;
    d.width = width;
    d.height = height;
    d.channels = (unsigned char)channels;
    d.colorspace = (unsigned char)colorspace;
    p = qoy_bench_core_encode(blocks, &d, &len, (int)channels, QOY_FORMAT_YCBCR420A);
    if (p == NULL || len <= 0) {
        if (p != NULL) bench_qoy_default_free(p);
        return -1;
    }
    bench_qoy_default_free(p);
    return len;
}

int qoy_default_encode_copy(const unsigned char* blocks, unsigned int width, unsigned int height,
                            unsigned int channels, unsigned int colorspace,
                            unsigned char* out, int out_cap) {
    qoy_desc d;
    int len = 0;
    void* p;
    d.width = width;
    d.height = height;
    d.channels = (unsigned char)channels;
    d.colorspace = (unsigned char)colorspace;
    p = qoy_bench_core_encode(blocks, &d, &len, (int)channels, QOY_FORMAT_YCBCR420A);
    if (p == NULL) return -1;
    if (len <= 0 || len > out_cap) {
        bench_qoy_default_free(p);
        return -2;
    }
    memcpy(out, p, (size_t)len);
    bench_qoy_default_free(p);
    return len;
}

unsigned char* qoy_default_decode_alloc(const unsigned char* encoded, int size,
                                        unsigned int out_channels) {
    qoy_desc d;
    void* p;
    p = qoy_bench_core_decode(encoded, size, &d, (int)out_channels, QOY_FORMAT_YCBCR420A);
    if (p == NULL) return NULL;
    return (unsigned char*)p;
}

void qoy_default_free(unsigned char* blocks) {
    bench_qoy_default_free(blocks);
}
