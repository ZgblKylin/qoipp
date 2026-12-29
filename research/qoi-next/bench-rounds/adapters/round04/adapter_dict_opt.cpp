// bench-rounds adapter: qoi-next round-4 dict-opt.
// Source: research/qoi-next/dict-opt/qn_do_encode.hpp + qn_do_decode.hpp (+ qn_do_hash.hpp).
// Config: dict=DICT_DIRECT_FAST (flags 0x805), fifo_lookup=FIFO_LINEAR (unused for
// direct), stats=nullptr, simd=true; decode unpack=UNPACK_SCALAR. Bench layout: I420 only
// (encode supports I420/NV12, decode also RGB24, but RGBA32/YUVA420P N/A and the
// ABI mask must be symmetric, so only I420 is exposed).
#include "bench_plugin.h"
#include <cstdlib>

#include "qn_do_encode.hpp"

#ifndef QNB_DICT_NONE
#define QNB_DICT_NONE 0
#endif

namespace {
// Primary build: dict=DICT_DIRECT_FAST. Supplement compiled with
// -DQNB_DICT_NONE=1 uses dict=DICT_NONE (the round's recommended choice for
// photo/noise content with no repeated blocks).
const int kDict = QNB_DICT_NONE ? qndo::DICT_NONE : qndo::DICT_DIRECT_FAST;
const int kUnpack = qndo::UNPACK_SCALAR;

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
const char *qnb_name(void) { return QNB_DICT_NONE ? "dict-opt-none" : "dict-opt"; }
const char *qnb_info(void) {
    return QNB_DICT_NONE
        ? "research/qoi-next/dict-opt/qn_do_{encode,decode,hash}.hpp; dict=DICT_NONE (flags 4), stats=nullptr, simd=true; decode unpack=SCALAR; I420; RGB24/RGBA32/YUVA420P N/A; encode_i420/decode_i420"
        : "research/qoi-next/dict-opt/qn_do_{encode,decode,hash}.hpp; dict=DICT_DIRECT_FAST (flags 0x805), fifo_lookup=FIFO_LINEAR, stats=nullptr, simd=true; decode unpack=SCALAR; I420; RGB24/RGBA32/YUVA420P N/A; encode_i420/decode_i420";
}

int qnb_encode(const uint8_t *raw, size_t raw_size, uint32_t w, uint32_t h, int fmt,
               void **out, size_t *out_size) {
    if (!raw || !out || !out_size) return 2;
    if (fmt != QNB_FMT_I420 || w == 0u || h == 0u) return 2;
    if (raw_size != raw_bytes_i420(w, h)) return 3;
    const size_t cap = qndo::detail::enc_bound_420(w, h);
    if (cap == 0u) return 2;
    uint8_t *buf = (uint8_t *)std::malloc(cap);
    if (!buf) return 4;
    size_t n = 0;
    const int r = qndo::encode_i420(raw, w, h, buf, cap, &n, kDict, qndo::FIFO_LINEAR, nullptr, true);
    if (r != qndo::DEC_OK || n == 0u || n > cap) { std::free(buf); return r ? r : 1; }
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
    const int r = qndo::decode_i420(stream, stream_size, buf, need, w, h, kUnpack, kDict);
    if (r != qndo::DEC_OK) { std::free(buf); return r ? r : 1; }
    *out = buf;
    *out_size = need;
    return 0;
}

void qnb_free(void *p) { std::free(p); }
}
