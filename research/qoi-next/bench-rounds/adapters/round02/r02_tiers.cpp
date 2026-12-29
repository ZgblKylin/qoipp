/* Round 2 adapter: research/qoi-next/tiers-fast/qn_tier_encode.hpp +
 * qn_tier_decode.hpp wrapped as a bench-rounds plugin.
 * Supported layouts: RGB24 and I420 (RGBA32/YUVA420P are N/A: alpha=0 codec).
 * Main configuration: dict=DIRECT, unpack=SCALAR, policy=TIERS_FULL.
 * Defining R02_POLICY_2_4=1 builds the optional TIERS_2_4 policy variant.
 * Whole-image API: adapter mallocs the encoded stream using the encoder's
 * published bound and mallocs decoded raw output; qnb_free() uses free(). */
#include "bench_plugin.h"
#include <cstdlib>
#include <cstdint>
#include <cstring>
#include "qn_tier_encode.hpp"

#ifndef R02_POLICY_2_4
#define R02_POLICY_2_4 0
#endif

namespace {
const int kPolicy = R02_POLICY_2_4 ? qntier::TIERS_2_4 : qntier::TIERS_FULL;
const int kDict = qntier::DICT_DIRECT;
const int kUnpack = qntier::UNPACK_SCALAR;

size_t r02_raw_bytes(int fmt, uint32_t w, uint32_t h) {
    uint64_t cw = ((uint64_t)w + 1u) / 2u;
    uint64_t ch = ((uint64_t)h + 1u) / 2u;
    if (fmt == QNB_FMT_RGB24) return (size_t)((uint64_t)w * h * 3u);
    if (fmt == QNB_FMT_I420) return (size_t)((uint64_t)w * h + 2u * cw * ch);
    return 0;
}

size_t r02_encode_cap(int fmt, uint32_t w, uint32_t h, size_t raw_size) {
    uint32_t cw = (w + 1u) / 2u;
    uint32_t ch = (h + 1u) / 2u;
    size_t cap = 32u + raw_size;
    if (fmt == QNB_FMT_RGB24) {
        cap += (size_t)h * (size_t)(w / 16u) * 3u;
    } else {
        cap += (size_t)h * (size_t)(w / 16u) + 2u * (size_t)ch * (size_t)(cw / 16u);
    }
    return cap;
}
} // namespace

int qnb_mask(void) {
    return (1 << QNB_FMT_RGB24) | (1 << QNB_FMT_I420) |
           (1 << (QNB_FMT_RGB24 + 4)) | (1 << (QNB_FMT_I420 + 4));
}

const char *qnb_name(void) {
#if R02_POLICY_2_4
    return "tiers_fast_2_4";
#else
    return "tiers_fast";
#endif
}

const char *qnb_info(void) {
#if R02_POLICY_2_4
    return "research/qoi-next/tiers-fast/qn_tier_encode.hpp+qn_tier_decode.hpp; RGB24/I420;"
           " dict=DIRECT(1), unpack=SCALAR, policy=TIERS_2_4 (ablation policy); experimental stream"
           " flags=0x400|dict|DIFF2; whole-image API; output malloc+free; C++14 (-O2, x86-64 SSE2 baseline)";
#else
    return "research/qoi-next/tiers-fast/qn_tier_encode.hpp+qn_tier_decode.hpp; RGB24/I420;"
           " dict=DIRECT(1), unpack=SCALAR, policy=TIERS_FULL (main); experimental stream"
           " flags=0x400|dict|DIFF2; whole-image API; output malloc+free; C++14 (-O2, x86-64 SSE2 baseline)";
#endif
}

int qnb_encode(const uint8_t *raw, size_t raw_size, uint32_t w, uint32_t h, int fmt,
               void **out, size_t *out_size) {
    if (!raw || !out || !out_size) return 1;
    if (fmt != QNB_FMT_RGB24 && fmt != QNB_FMT_I420) return 2;
    if (w == 0u || h == 0u) return 3;
    size_t raw_bytes = r02_raw_bytes(fmt, w, h);
    if (raw_size != raw_bytes) return 3;
    size_t cap = r02_encode_cap(fmt, w, h, raw_bytes);
    uint8_t *dst = (uint8_t *)std::malloc(cap);
    if (!dst) return 6;
    size_t n = 0;
    int rc = fmt == QNB_FMT_RGB24
        ? qntier::encode_rgb24(raw, w, h, dst, cap, &n, kDict, kPolicy)
        : qntier::encode_i420(raw, w, h, dst, cap, &n, kDict, kPolicy);
    if (rc != qntier::DEC_OK || n == 0 || n > cap) { std::free(dst); return rc ? rc : 7; }
    *out = dst;
    *out_size = n;
    return 0;
}

int qnb_decode(const uint8_t *stream, size_t stream_size, uint32_t w, uint32_t h, int fmt,
               void **out, size_t *out_size) {
    if (!stream || !out || !out_size) return 1;
    if (fmt != QNB_FMT_RGB24 && fmt != QNB_FMT_I420) return 2;
    if (w == 0u || h == 0u) return 3;
    size_t raw_bytes = r02_raw_bytes(fmt, w, h);
    if (raw_bytes == 0) return 3;
    uint8_t *dst = (uint8_t *)std::malloc(raw_bytes);
    if (!dst) return 6;
    int rc = fmt == QNB_FMT_RGB24
        ? qntier::decode_rgb24(stream, stream_size, dst, raw_bytes, w, h, kUnpack, kDict)
        : qntier::decode_i420(stream, stream_size, dst, raw_bytes, w, h, kUnpack, kDict);
    if (rc != qntier::DEC_OK) { std::free(dst); return rc; }
    *out = dst;
    *out_size = raw_bytes;
    return 0;
}

void qnb_free(void *p) { std::free(p); }
