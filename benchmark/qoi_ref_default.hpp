#ifndef QOIPP_BENCH_QOI_REF_DEFAULT_HPP
#define QOIPP_BENCH_QOI_REF_DEFAULT_HPP

#include "qoi_ref.hpp"

#include <cstddef>
#include <cstdint>

namespace qoipp_bench {

// Reference implementation with the original default malloc/free allocator.
// Used only for the supplementary end-to-end comparison (design 5.3).
void qoi_default_reset_counts() noexcept;
std::uint64_t qoi_default_alloc_count() noexcept;
std::uint64_t qoi_default_free_count() noexcept;

void qoi_default_encode_run(const void* data, const qoi_desc* desc, int* out_len) noexcept;
void qoi_default_decode_run(const void* data, int size, qoi_desc* desc, int channels) noexcept;

int qoi_default_encode_copy(const void* data, const qoi_desc* desc, std::uint8_t* out, std::size_t cap) noexcept;
int qoi_default_decode_copy(const void* data, int size, int channels, qoi_desc* desc,
                            std::uint8_t* out, std::size_t cap) noexcept;

} // namespace qoipp_bench

#endif
