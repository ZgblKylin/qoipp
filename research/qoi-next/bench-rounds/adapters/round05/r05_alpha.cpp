/* Round 5 adapter: research/qoi-next/alpha/qn_alpha_encode.hpp +
 * qn_alpha_decode.hpp wrapped as a bench-rounds plugin.
 * Supported layouts: RGB24, RGBA32, I420, YUVA420P (alpha=0/1, NV12/NV12A not exposed).
 * Main configuration: policy = POLICY_2_4_5 (2, stream mask 0x0D), unpack = SCALAR.
 * Whole-image API: the adapter mallocs the encoded stream from the codec bound and
 * mallocs decoded raw output; qnb_free() uses free().
 * Build: g++ -O2 -std=c++14 -DNDEBUG -fPIC -shared (x86-64 baseline SSE2). */
#include "bench_plugin.h"
#include <cstdlib>
#include <cstdint>
#include "qn_alpha_encode.hpp"

namespace {
const int kPolicy = qnalpha::POLICY_2_4_5;
const int kUnpack = qnalpha::UNPACK_SCALAR;
const int kMask = 0x0D;

int r05_layout(int fmt) {
    switch (fmt) {
    case QNB_FMT_RGB24: return qnalpha::LAYOUT_RGB24;
    case QNB_FMT_RGBA32: return qnalpha::LAYOUT_RGBA32;
    case QNB_FMT_I420: return qnalpha::LAYOUT_I420;
    case QNB_FMT_YUVA420P: return qnalpha::LAYOUT_YUVA420P;
    default: return -1;
    }
}
} // namespace

int qnb_mask(void) {
    return (1 << QNB_FMT_RGB24) | (1 << QNB_FMT_RGBA32) | (1 << QNB_FMT_I420) | (1 << QNB_FMT_YUVA420P) |
           (1 << (QNB_FMT_RGB24 + 4)) | (1 << (QNB_FMT_RGBA32 + 4)) | (1 << (QNB_FMT_I420 + 4)) |
           (1 << (QNB_FMT_YUVA420P + 4));
}

const char *qnb_name(void) { return "qnalpha"; }

const char *qnb_info(void) {
    return "research/qoi-next/alpha/qn_alpha_encode.hpp+qn_alpha_decode.hpp; RGB24/RGBA32/I420/YUVA420P;"
           " policy=POLICY_2_4_5(2, mask 0x0D), unpack=SCALAR; whole-image API; output malloc+free;"
           " C++14 (-O2, x86-64 SSE2 baseline, no extra ISA flags)";
}

int qnb_encode(const uint8_t *raw, size_t raw_size, uint32_t w, uint32_t h, int fmt,
               void **out, size_t *out_size) {
    if (!raw || !out || !out_size || fmt < 0 || fmt >= QNB_FMT_COUNT) return 1;
    int layout = r05_layout(fmt);
    if (layout < 0) return 2;
    if (w == 0u || h == 0u) return 3;
    size_t raw_bytes = (size_t)qnalpha::raw_bytes_for(layout, w, h);
    if (raw_bytes == 0 || raw_size != raw_bytes) return 3;
    size_t cap = qnalpha::encode_bound(layout, w, h);
    uint8_t *dst = (uint8_t *)std::malloc(cap);
    if (!dst) return 6;
    size_t n = 0;
    int rc = qnalpha::encode_frame(layout, raw, w, h, dst, cap, &n, kPolicy);
    if (rc != qnalpha::DEC_OK || n == 0 || n > cap) { std::free(dst); return rc ? rc : 7; }
    *out = dst;
    *out_size = n;
    return 0;
}

int qnb_decode(const uint8_t *stream, size_t stream_size, uint32_t w, uint32_t h, int fmt,
               void **out, size_t *out_size) {
    if (!stream || !out || !out_size || fmt < 0 || fmt >= QNB_FMT_COUNT) return 1;
    int layout = r05_layout(fmt);
    if (layout < 0) return 2;
    if (w == 0u || h == 0u) return 3;
    size_t raw_bytes = (size_t)qnalpha::raw_bytes_for(layout, w, h);
    if (raw_bytes == 0) return 3;
    uint8_t *dst = (uint8_t *)std::malloc(raw_bytes);
    if (!dst) return 6;
    int rc = qnalpha::decode_frame(layout, stream, stream_size, dst, raw_bytes, w, h, kUnpack, kPolicy);
    if (rc != qnalpha::DEC_OK) { std::free(dst); return rc; }
    *out = dst;
    *out_size = raw_bytes;
    return 0;
}

void qnb_free(void *p) { std::free(p); }
