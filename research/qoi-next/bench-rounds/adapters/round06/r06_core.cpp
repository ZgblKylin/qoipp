/* Round 6 optional adapter: research/qoi-next/integrate-core/qn_core_encode.hpp +
 * qn_core_decode.hpp wrapped as a bench-rounds plugin.
 * Supported layouts: RGB24, I420 (RGBA32/YUVA420P are N/A: alpha=0 codec).
 * Configuration: policy = POLICY_2_4_5 (2, canonical flags 0x8000000D),
 * unpack = SCALAR. Built with the documented default -O2 -mavx2 (ISA/SIMD variant;
 * not directly comparable with pure scalar builds).
 * Whole-image API: adapter mallocs output; qnb_free() uses free(). */
#include "bench_plugin.h"
#include <cstdlib>
#include <cstdint>
#include "qn_core_encode.hpp"

namespace {
const int kPolicy = qncanon::POLICY_2_4_5;
const int kUnpack = qncore::UNPACK_SCALAR;

int r06c_layout(int fmt) {
    switch (fmt) {
    case QNB_FMT_RGB24: return qncanon::LAYOUT_RGB24;
    case QNB_FMT_I420: return qncanon::LAYOUT_I420;
    default: return -1;
    }
}
} // namespace

int qnb_mask(void) {
    return (1 << QNB_FMT_RGB24) | (1 << QNB_FMT_I420) |
           (1 << (QNB_FMT_RGB24 + 4)) | (1 << (QNB_FMT_I420 + 4));
}

const char *qnb_name(void) { return "qncore"; }

const char *qnb_info(void) {
    return "research/qoi-next/integrate-core/qn_core_encode.hpp+qn_core_decode.hpp (canonical QNXC);"
           " RGB24/I420; policy=POLICY_2_4_5(2, flags 0x8000000D), unpack=SCALAR;"
           " ISA/SIMD variant built -O2 -mavx2 (documented default); whole-image API; output malloc+free";
}

int qnb_encode(const uint8_t *raw, size_t raw_size, uint32_t w, uint32_t h, int fmt,
               void **out, size_t *out_size) {
    if (!raw || !out || !out_size || fmt < 0 || fmt >= QNB_FMT_COUNT) return 1;
    int layout = r06c_layout(fmt);
    if (layout < 0) return 2;
    if (w == 0u || h == 0u) return 3;
    size_t raw_bytes = (size_t)qncanon::raw_bytes_for(layout, 0, w, h);
    if (raw_bytes == 0 || raw_size != raw_bytes) return 3;
    size_t cap = (size_t)qncanon::encode_bound(layout, 0, w, h);
    uint8_t *dst = (uint8_t *)std::malloc(cap);
    if (!dst) return 6;
    size_t n = 0;
    int rc = qncore::encode_frame(layout, raw, w, h, dst, cap, &n, kPolicy);
    if (rc != qncore::DEC_OK || n == 0 || n > cap) { std::free(dst); return rc ? rc : 7; }
    *out = dst;
    *out_size = n;
    return 0;
}

int qnb_decode(const uint8_t *stream, size_t stream_size, uint32_t w, uint32_t h, int fmt,
               void **out, size_t *out_size) {
    if (!stream || !out || !out_size || fmt < 0 || fmt >= QNB_FMT_COUNT) return 1;
    int layout = r06c_layout(fmt);
    if (layout < 0) return 2;
    if (w == 0u || h == 0u) return 3;
    qncanon::Header hd;
    int pe = qncanon::parse_header(stream, stream_size, &hd);
    if (pe != qncanon::DEC_OK) return pe;
    if (hd.layout != (uint8_t)layout || hd.alpha != 0u) return qncore::DEC_ERR_FORMAT;
    if (hd.width != w || hd.height != h) return qncore::DEC_ERR_DIMENSION;
    size_t raw_bytes = (size_t)qncanon::raw_bytes_for(layout, 0, w, h);
    if (raw_bytes == 0) return 3;
    uint8_t *dst = (uint8_t *)std::malloc(raw_bytes);
    if (!dst) return 6;
    int rc = qncore::decode_frame(stream, stream_size, dst, raw_bytes, kUnpack);
    if (rc != qncore::DEC_OK) { std::free(dst); return rc; }
    *out = dst;
    *out_size = raw_bytes;
    return 0;
}

void qnb_free(void *p) { std::free(p); }
