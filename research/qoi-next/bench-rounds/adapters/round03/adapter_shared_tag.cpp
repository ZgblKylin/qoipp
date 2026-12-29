// bench-rounds adapter: qoi-next round-3 shared-tag.
// Source: research/qoi-next/shared-tag/qn_shared_encode.hpp + qn_shared_decode.hpp.
// Primary config: mode=MODE_SHARED (shared6 grouped syntax), slice_rows=0,
// decode unpack=UNPACK_SCALAR. Bench layout: I420 only (RGB24/RGBA32/YUVA420P N/A;
// the header also implements NV12, which is not a bench-rounds ABI layout).
#include "bench_plugin.h"
#include <cstdlib>

#include "qn_shared_encode.hpp"

#ifndef QNB_SHARED_UNPACK
#define QNB_SHARED_UNPACK 0
#endif

namespace {
const int kMode = qnshared::MODE_SHARED;
// Primary build: unpack=UNPACK_SCALAR. Supplements compiled with
// -DQNB_SHARED_UNPACK=1 use the round's SIMD unpack path.
const int kUnpack = QNB_SHARED_UNPACK ? qnshared::UNPACK_SIMD : qnshared::UNPACK_SCALAR;

size_t raw_bytes_i420(uint32_t w, uint32_t h) {
    const uint64_t cw = ((uint64_t)w + 1u) / 2u;
    const uint64_t ch = ((uint64_t)h + 1u) / 2u;
    return (size_t)((uint64_t)w * (uint64_t)h + 2u * cw * ch);
}
}  // namespace

extern "C" {
int qnb_mask(void) {
    return (1 << QNB_FMT_I420) | (1 << (QNB_FMT_I420 + 4));
}
const char *qnb_name(void) { return QNB_SHARED_UNPACK ? "shared-tag-simd" : "shared-tag"; }
const char *qnb_info(void) {
    return QNB_SHARED_UNPACK
        ? "research/qoi-next/shared-tag/qn_shared_{encode,decode}.hpp; mode=MODE_SHARED (shared6, slice_rows=0); decode unpack=SIMD (supplemental); I420; RGB24/RGBA32/YUVA420P N/A; encode_i420/decode_i420"
        : "research/qoi-next/shared-tag/qn_shared_{encode,decode}.hpp; mode=MODE_SHARED (shared6, slice_rows=0); decode unpack=SCALAR; I420; RGB24/RGBA32/YUVA420P N/A; encode_i420/decode_i420";
}

int qnb_encode(const uint8_t *raw, size_t raw_size, uint32_t w, uint32_t h, int fmt,
               void **out, size_t *out_size) {
    if (!raw || !out || !out_size) return 2;
    if (fmt != QNB_FMT_I420 || w == 0u || h == 0u) return 2;
    if (raw_size != raw_bytes_i420(w, h)) return 3;
    const size_t cap = qnshared::encode_bound_420(w, h, kMode);
    if (cap == 0u) return 2;
    uint8_t *buf = (uint8_t *)std::malloc(cap);
    if (!buf) return 4;
    size_t n = 0;
    const int r = qnshared::encode_i420(raw, w, h, buf, cap, &n, kMode, 0u);
    if (r != qnshared::DEC_OK || n == 0u || n > cap) { std::free(buf); return r ? r : 1; }
    *out = buf;
    *out_size = n;
    return 0;
}

int qnb_decode(const uint8_t *stream, size_t stream_size, uint32_t w, uint32_t h, int fmt,
               void **out, size_t *out_size) {
    if (!stream || !out || !out_size) return 2;
    if (fmt != QNB_FMT_I420 || w == 0u || h == 0u) return 2;
    const size_t need = raw_bytes_i420(w, h);
    if (need == 0u) return 2;
    uint8_t *buf = (uint8_t *)std::malloc(need);
    if (!buf) return 4;
    const int r = qnshared::decode_i420(stream, stream_size, buf, need, w, h, kUnpack);
    if (r != qnshared::DEC_OK) { std::free(buf); return r ? r : 1; }
    *out = buf;
    *out_size = need;
    return 0;
}

void qnb_free(void *p) { std::free(p); }
}
