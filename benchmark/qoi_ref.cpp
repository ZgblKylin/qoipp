#include "qoi_ref.hpp"

#include <cstddef>
#include <cstdint>

namespace {

std::uint8_t* g_arena = nullptr;

void* bench_qoi_alloc(std::size_t size) noexcept {
    (void)size;
    return g_arena;
}

__attribute__((unused)) void bench_qoi_free(void* ptr) noexcept {
    (void)ptr;
}

} // namespace

#define QOI_MALLOC(sz) bench_qoi_alloc((sz))
#define QOI_FREE(p) bench_qoi_free((p))
#define QOI_IMPLEMENTATION
#include "qoi.h"

namespace qoipp_bench {

void qoi_ref_set_arena(std::uint8_t* arena) noexcept {
    g_arena = arena;
}

} // namespace qoipp_bench
