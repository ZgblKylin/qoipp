#include "qoi_ref_default.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>

namespace {

std::uint64_t g_alloc_calls = 0;
std::uint64_t g_free_calls = 0;

void* bench_default_alloc(std::size_t size) noexcept {
    ++g_alloc_calls;
    return std::malloc(size);
}

__attribute__((unused)) void bench_default_free(void* ptr) noexcept {
    if (ptr != nullptr) ++g_free_calls;
    std::free(ptr);
}

} // namespace

#define qoi_encode qoi_encode_alloc
#define qoi_decode qoi_decode_alloc
#define QOI_MALLOC(sz) bench_default_alloc((sz))
#define QOI_FREE(p) bench_default_free((p))
#define QOI_IMPLEMENTATION
#include "qoi.h"

namespace qoipp_bench {

void qoi_default_reset_counts() noexcept {
    g_alloc_calls = 0;
    g_free_calls = 0;
}

std::uint64_t qoi_default_alloc_count() noexcept {
    return g_alloc_calls;
}

std::uint64_t qoi_default_free_count() noexcept {
    return g_free_calls;
}

void qoi_default_encode_run(const void* data, const qoi_desc* desc, int* out_len) noexcept {
    int len = 0;
    void* p = qoi_encode_alloc(data, desc, &len);
    *out_len = (p != nullptr) ? len : 0;
    if (p != nullptr) bench_default_free(p);
}

void qoi_default_decode_run(const void* data, int size, qoi_desc* desc, int channels) noexcept {
    void* p = qoi_decode_alloc(data, size, desc, channels);
    if (p != nullptr) bench_default_free(p);
}

int qoi_default_encode_copy(const void* data, const qoi_desc* desc, std::uint8_t* out, std::size_t cap) noexcept {
    int len = 0;
    void* p = qoi_encode_alloc(data, desc, &len);
    if (p == nullptr) return -1;
    if (len < 0 || static_cast<std::size_t>(len) > cap) {
        bench_default_free(p);
        return -2;
    }
    std::memcpy(out, p, static_cast<std::size_t>(len));
    bench_default_free(p);
    return len;
}

int qoi_default_decode_copy(const void* data, int size, int channels, qoi_desc* desc,
                            std::uint8_t* out, std::size_t cap) noexcept {
    void* p = qoi_decode_alloc(data, size, desc, channels);
    if (p == nullptr) return -1;
    const unsigned out_channels = (channels == 0) ? desc->channels : static_cast<unsigned>(channels);
    const std::size_t bytes = static_cast<std::size_t>(desc->width) * desc->height * out_channels;
    if (bytes > cap) {
        bench_default_free(p);
        return -2;
    }
    std::memcpy(out, p, bytes);
    bench_default_free(p);
    return static_cast<int>(bytes);
}

} // namespace qoipp_bench
