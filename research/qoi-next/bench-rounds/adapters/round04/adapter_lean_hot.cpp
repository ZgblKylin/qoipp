// bench-rounds adapter: qoi-next round-4 lean-hot.
// Source: research/qoi-next/lean-hot/qn_lean_encode.hpp + qn_lean_decode.hpp.
// Same API/stream as lean-tiers; the decoder merges RUN/RAW/DIFF2/3/4/5/6 into the
// SIMD block loop. Primary config: policy=POLICY_2_4_5 (tier mask 0x0D),
// decode unpack=UNPACK_SCALAR. Bench layouts: RGB24 and I420 only (RGBA32/YUVA420P N/A).
#include "bench_plugin.h"
#include <cstdlib>

#include "qn_lean_encode.hpp"

#ifndef QNB_LEAN_UNPACK
#define QNB_LEAN_UNPACK 0
#endif

namespace {
const int kPolicy = qnlean::POLICY_2_4_5;
// Primary build: unpack=UNPACK_SCALAR. Supplements compiled with
// -DQNB_LEAN_UNPACK=1 use the round's own SIMD unpack path (where the
// round-4 hot-loop inlining lives).
const int kUnpack = QNB_LEAN_UNPACK ? qnlean::UNPACK_SIMD : qnlean::UNPACK_SCALAR;

size_t raw_bytes(int fmt, uint32_t w, uint32_t h) {
    const uint64_t cw = ((uint64_t)w + 1u) / 2u;
    const uint64_t ch = ((uint64_t)h + 1u) / 2u;
    if (fmt == QNB_FMT_RGB24) return (size_t)((uint64_t)w * (uint64_t)h * 3u);
    if (fmt == QNB_FMT_I420) return (size_t)((uint64_t)w * (uint64_t)h + 2u * cw * ch);
    return 0;
}

int layout_of(int fmt) {
    if (fmt == QNB_FMT_RGB24) return qnlean::LAYOUT_RGB24;
    if (fmt == QNB_FMT_I420) return qnlean::LAYOUT_I420;
    return -1;
}
}  // namespace

extern "C" {
int qnb_mask(void) {
    return (1 << QNB_FMT_RGB24) | (1 << QNB_FMT_I420) |
           (1 << (QNB_FMT_RGB24 + 4)) | (1 << (QNB_FMT_I420 + 4));
}
const char *qnb_name(void) { return QNB_LEAN_UNPACK ? "lean-hot-simd" : "lean-hot"; }
const char *qnb_info(void) {
    return QNB_LEAN_UNPACK
        ? "research/qoi-next/lean-hot/qn_lean_{encode,decode}.hpp; policy=POLICY_2_4_5 (mask 0x0D); decode unpack=SIMD (supplemental; hot loop inline); RGB24/I420; RGBA32/YUVA420P N/A; encode_frame/decode_frame"
        : "research/qoi-next/lean-hot/qn_lean_{encode,decode}.hpp; policy=POLICY_2_4_5 (mask 0x0D); decode unpack=SCALAR; RGB24/I420; RGBA32/YUVA420P N/A; encode_frame/decode_frame";
}

int qnb_encode(const uint8_t *raw, size_t raw_size, uint32_t w, uint32_t h, int fmt,
               void **out, size_t *out_size) {
    if (!raw || !out || !out_size || fmt < 0 || fmt >= QNB_FMT_COUNT) return 2;
    const int layout = layout_of(fmt);
    if (layout < 0 || w == 0u || h == 0u) return 2;
    if (raw_size != raw_bytes(fmt, w, h)) return 3;
    const size_t cap = qnlean::encode_bound(layout, w, h);
    if (cap == 0u) return 2;
    uint8_t *buf = (uint8_t *)std::malloc(cap);
    if (!buf) return 4;
    size_t n = 0;
    const int r = qnlean::encode_frame(layout, raw, w, h, buf, cap, &n, kPolicy);
    if (r != qnlean::DEC_OK || n == 0u || n > cap) { std::free(buf); return r ? r : 1; }
    *out = buf;
    *out_size = n;
    return 0;
}

int qnb_decode(const uint8_t *stream, size_t stream_size, uint32_t w, uint32_t h, int fmt,
               void **out, size_t *out_size) {
    if (!stream || !out || !out_size || fmt < 0 || fmt >= QNB_FMT_COUNT) return 2;
    const int layout = layout_of(fmt);
    if (layout < 0 || w == 0u || h == 0u) return 2;
    const size_t need = raw_bytes(fmt, w, h);
    if (need == 0u) return 2;
    uint8_t *buf = (uint8_t *)std::malloc(need);
    if (!buf) return 4;
    const int r = qnlean::decode_frame(layout, stream, stream_size, buf, need, w, h, kUnpack, kPolicy);
    if (r != qnlean::DEC_OK) { std::free(buf); return r ? r : 1; }
    *out = buf;
    *out_size = need;
    return 0;
}

void qnb_free(void *p) { std::free(p); }
}
