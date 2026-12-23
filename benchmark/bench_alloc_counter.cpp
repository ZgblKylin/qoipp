#include "bench_alloc_counter.hpp"

#include <cstddef>
#include <cstdlib>
#include <new>

static std::uint64_t g_bench_new_calls = 0;
static std::uint64_t g_bench_malloc_calls = 0;
static std::uint64_t g_bench_free_calls = 0;

#if defined(QOIPP_BENCH_MALLOC_WRAP)
extern "C" {
void* __real_malloc(std::size_t);
void* __real_calloc(std::size_t, std::size_t);
void* __real_realloc(void*, std::size_t);
void __real_free(void*);

void* __wrap_malloc(std::size_t size) {
    ++g_bench_malloc_calls;
    return __real_malloc(size);
}

void* __wrap_calloc(std::size_t count, std::size_t size) {
    ++g_bench_malloc_calls;
    return __real_calloc(count, size);
}

void* __wrap_realloc(void* ptr, std::size_t size) {
    ++g_bench_malloc_calls;
    return __real_realloc(ptr, size);
}

void __wrap_free(void* ptr) {
    ++g_bench_free_calls;
    __real_free(ptr);
}
}

static void* bench_raw_malloc(std::size_t size) {
    return __real_malloc(size);
}

static void bench_raw_free(void* ptr) {
    __real_free(ptr);
}
#else
static void* bench_raw_malloc(std::size_t size) {
    return std::malloc(size);
}

static void bench_raw_free(void* ptr) {
    std::free(ptr);
}
#endif

void* operator new(std::size_t size) {
    ++g_bench_new_calls;
    void* p = bench_raw_malloc(size != 0 ? size : 1);
    if (p == nullptr) throw std::bad_alloc();
    return p;
}

void* operator new[](std::size_t size) {
    return ::operator new(size);
}

void* operator new(std::size_t size, const std::nothrow_t&) noexcept {
    ++g_bench_new_calls;
    return bench_raw_malloc(size != 0 ? size : 1);
}

void* operator new[](std::size_t size, const std::nothrow_t&) noexcept {
    return ::operator new(size, std::nothrow);
}

void operator delete(void* ptr) noexcept {
    if (ptr != nullptr) ++g_bench_free_calls;
    bench_raw_free(ptr);
}

void operator delete[](void* ptr) noexcept {
    ::operator delete(ptr);
}

void operator delete(void* ptr, std::size_t) noexcept {
    ::operator delete(ptr);
}

void operator delete[](void* ptr, std::size_t) noexcept {
    ::operator delete[](ptr);
}

namespace qoipp_bench {

void alloc_counter_reset() noexcept {
    g_bench_new_calls = 0;
    g_bench_malloc_calls = 0;
    g_bench_free_calls = 0;
}

std::uint64_t alloc_new_count() noexcept {
    return g_bench_new_calls;
}

std::uint64_t alloc_malloc_count() noexcept {
    return g_bench_malloc_calls;
}

std::uint64_t alloc_free_count() noexcept {
    return g_bench_free_calls;
}

std::uint64_t alloc_total_count() noexcept {
    return g_bench_new_calls + g_bench_malloc_calls;
}

} // namespace qoipp_bench
