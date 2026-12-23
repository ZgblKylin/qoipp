#ifndef QOIPP_BENCH_ALLOC_COUNTER_HPP
#define QOIPP_BENCH_ALLOC_COUNTER_HPP

#include <cstdint>

namespace qoipp_bench {

// Heap allocation counters used to record end-to-end allocation counts.
// operator new/delete are always intercepted; on GNU/Linux the benchmark is
// linked with --wrap for malloc/calloc/realloc/free as well.
void alloc_counter_reset() noexcept;
std::uint64_t alloc_new_count() noexcept;
std::uint64_t alloc_malloc_count() noexcept;
std::uint64_t alloc_free_count() noexcept;
std::uint64_t alloc_total_count() noexcept;

} // namespace qoipp_bench

#endif
