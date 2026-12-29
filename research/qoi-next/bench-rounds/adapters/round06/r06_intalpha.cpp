/* Round 6 adapter: research/qoi-next/integrate-alpha/qn_int_encode.hpp +
 * qn_int_decode.hpp wrapped as a bench-rounds plugin.
 * Supported layouts: RGB24, RGBA32, I420, YUVA420P (NV12/NV12A not exposed).
 * Main configuration: tier_mask = 0x0D ({2,4,5}; canonical flags 0x8000000D),
 * unpack = SCALAR. Encoder entry encode_frame (tier_mask); decoder entry
 * decode_frame with the explicit six-layout id.
 * qn_int_decode.hpp includes ../integrate-core/qn_canonical.hpp relative to its
 * own directory (current HEAD canonical header, parse O(1)).
 * Whole-image API: adapter mallocs output; qnb_free() uses free(). */
#include "bench_plugin.h"
#include <cstdlib>
#include <cstdint>
#include "qn_int_encode.hpp"

namespace {
const int kTierMask = 0x0D;
const int kUnpack = qnint::UNPACK_SCALAR;

int r06_layout(int fmt) {
    switch (fmt) {
    case QNB_FMT_RGB24: return qnint::LAYOUT_RGB24;
    case QNB_FMT_RGBA32: return qnint::LAYOUT_RGBA32;
    case QNB_FMT_I420: return qnint::LAYOUT_I420;
    case QNB_FMT_YUVA420P: return qnint::LAYOUT_YUVA420P;
    default: return -1;
    }
}
} // namespace

int qnb_mask(void) {
    return (1 << QNB_FMT_RGB24) | (1 << QNB_FMT_RGBA32) | (1 << QNB_FMT_I420) | (1 << QNB_FMT_YUVA420P) |
           (1 << (QNB_FMT_RGB24 + 4)) | (1 << (QNB_FMT_RGBA32 + 4)) | (1 << (QNB_FMT_I420 + 4)) |
           (1 << (QNB_FMT_YUVA420P + 4));
}

const char *qnb_name(void) { return "qnint"; }

const char *qnb_info(void) {
    return "research/qoi-next/integrate-alpha/qn_int_encode.hpp+qn_int_decode.hpp (canonical QNXC header from integrate-core/qn_canonical.hpp);"
           " RGB24/RGBA32/I420/YUVA420P; tier_mask=0x0D (canonical flags 0x8000000D), unpack=SCALAR;"
           " whole-image API; output malloc+free; C++14 (-O2, x86-64 SSE2 baseline, no extra ISA flags)";
}

int qnb_encode(const uint8_t *raw, size_t raw_size, uint32_t w, uint32_t h, int fmt,
               void **out, size_t *out_size) {
    if (!raw || !out || !out_size || fmt < 0 || fmt >= QNB_FMT_COUNT) return 1;
    int layout = r06_layout(fmt);
    if (layout < 0) return 2;
    if (w == 0u || h == 0u) return 3;
    size_t raw_bytes = (size_t)qnint::raw_bytes_for(layout, w, h);
    if (raw_bytes == 0 || raw_size != raw_bytes) return 3;
    size_t cap = qnint::encode_bound(layout, w, h);
    uint8_t *dst = (uint8_t *)std::malloc(cap);
    if (!dst) return 6;
    size_t n = 0;
    int rc = qnint::encode_frame(layout, raw, w, h, dst, cap, &n, kTierMask);
    if (rc != qnint::DEC_OK || n == 0 || n > cap) { std::free(dst); return rc ? rc : 7; }
    *out = dst;
    *out_size = n;
    return 0;
}

int qnb_decode(const uint8_t *stream, size_t stream_size, uint32_t w, uint32_t h, int fmt,
               void **out, size_t *out_size) {
    if (!stream || !out || !out_size || fmt < 0 || fmt >= QNB_FMT_COUNT) return 1;
    int layout = r06_layout(fmt);
    if (layout < 0) return 2;
    if (w == 0u || h == 0u) return 3;
    size_t raw_bytes = (size_t)qnint::raw_bytes_for(layout, w, h);
    if (raw_bytes == 0) return 3;
    uint8_t *dst = (uint8_t *)std::malloc(raw_bytes);
    if (!dst) return 6;
    int rc = qnint::decode_frame(layout, stream, stream_size, dst, raw_bytes, w, h, kUnpack);
    if (rc != qnint::DEC_OK) { std::free(dst); return rc; }
    *out = dst;
    *out_size = raw_bytes;
    return 0;
}

void qnb_free(void *p) { std::free(p); }
