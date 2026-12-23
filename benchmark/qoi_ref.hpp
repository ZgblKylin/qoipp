#ifndef QOIPP_BENCH_QOI_REF_HPP
#define QOIPP_BENCH_QOI_REF_HPP

#include <cstdint>

#ifndef QOI_NO_STDIO
#define QOI_NO_STDIO
#endif
#include "qoi.h"

namespace qoipp_bench {

// The reference implementation is compiled with QOI_MALLOC/QOI_FREE routed to
// this arena so the timed encode/decode loops perform no heap allocation. The
// caller must size the arena to max(encode_bound, decoded pixel bytes).
void qoi_ref_set_arena(std::uint8_t* arena) noexcept;

} // namespace qoipp_bench

#endif
