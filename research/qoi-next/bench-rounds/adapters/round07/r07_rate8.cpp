/* bench-rounds adapter: research/qoi-next/rate8/qn_rate8.hpp (round 7, C++14 scalar).
 * Supports RGB24 (QNB fmt 0) and I420 (QNB fmt 2); RGBA32 / YUVA420P are N/A.
 * Official config: BLOCK8 W8 profile (FLAG_BLOCK8=1). RGB24 green_transform=false
 * for the r07_w8 plugin and true for the r07_gw8 plugin (GW8); I420 always uses
 * green_transform=false (the flag is RGB24-only and rejected for other layouts).
 * Stream = 32 B header (magic/version/layout/flags/width/height/payload_bits/
 * payload CRC32/header CRC32) + LSB-first payload; decode verifies both CRCs.
 * Output allocation: qn_rate8::encode() takes a caller-provided buffer and reports
 * the exact need in out_len. The adapter allocates the worst-case bound in one
 * malloc: 32 + N + ceil(3*N/64) + 8 bytes (N = raw bytes = total plane samples;
 * full 8-sample blocks cost at most 3+64 bits, tails 8 bits/sample), then keeps
 * the allocation as-is (no shrink). decode allocates the exact raw size.
 * Build (W8):
 *   g++ -O2 -std=c++14 -DNDEBUG -fPIC -shared -Wall -Wextra \
 *     -Iresearch/qoi-next/bench-rounds/template -Iresearch/qoi-next/rate8 \
 *     -o .../r07_w8.so research/qoi-next/bench-rounds/adapters/round07/r07_rate8.cpp
 * Build (GW8): same command plus -DQNB_RATE8_GREEN_TRANSFORM=1 and output r07_gw8.so.
 * No SIMD switches, no -march=native. */
#include "bench_plugin.h"
#include <cstdlib>
#include <cstring>

#include "qn_rate8.hpp"

#ifndef QNB_RATE8_GREEN_TRANSFORM
#define QNB_RATE8_GREEN_TRANSFORM 0
#endif

static size_t qnb_raw_bytes(int fmt, uint32_t w, uint32_t h) {
    if (w == 0u || h == 0u) return 0;
    if (fmt == QNB_FMT_RGB24) return (size_t)((uint64_t)w * (uint64_t)h * 3u);
    if (fmt == QNB_FMT_I420) {
        uint64_t cw = ((uint64_t)w + 1u) / 2u;
        uint64_t ch = ((uint64_t)h + 1u) / 2u;
        return (size_t)((uint64_t)w * (uint64_t)h + 2u * cw * ch);
    }
    return 0;
}

static bool qnb_layout(int fmt, uint8_t *layout) {
    if (fmt == QNB_FMT_RGB24) { *layout = qnrate8::LAYOUT_RGB24; return true; }
    if (fmt == QNB_FMT_I420) { *layout = qnrate8::LAYOUT_I420; return true; }
    return false;
}

int qnb_mask(void) {
    return (1 << QNB_FMT_RGB24) | (1 << QNB_FMT_I420) |
           (1 << (QNB_FMT_RGB24 + 4)) | (1 << (QNB_FMT_I420 + 4));
}

const char *qnb_name(void) {
#if QNB_RATE8_GREEN_TRANSFORM
    return "rate8_gw8";
#else
    return "rate8_w8";
#endif
}

const char *qnb_info(void) {
#if QNB_RATE8_GREEN_TRANSFORM
    return "research/qoi-next/rate8/qn_rate8.hpp (round 7 C++14 scalar); RGB24 green_transform=true (GW8); "
           "I420 green_transform=false (equivalent to W8 for I420); block8 profile FLAG_BLOCK8=1; "
           "32B header + payload/header CRC32; encode buffers allocated by adapter then freed via qnb_free; no SIMD";
#else
    return "research/qoi-next/rate8/qn_rate8.hpp (round 7 C++14 scalar); RGB24 green_transform=false (W8); "
           "I420 green_transform=false; block8 profile FLAG_BLOCK8=1; "
           "32B header + payload/header CRC32; encode buffers allocated by adapter then freed via qnb_free; no SIMD";
#endif
}

int qnb_encode(const uint8_t *raw, size_t raw_size, uint32_t w, uint32_t h, int fmt,
               void **out, size_t *out_size) {
    uint8_t layout = 0;
    size_t need = 0;
    uint8_t *buf = nullptr;
    size_t cap = 0;
    size_t out_len = 0;
    bool green = false;
    qnrate8::Status st;
    if (!raw || !out || !out_size) return 2;
    *out = nullptr;
    *out_size = 0;
    if (!qnb_layout(fmt, &layout)) return 2;
    need = qnb_raw_bytes(fmt, w, h);
    if (need == 0 || raw_size != need) return 3;
    green = (fmt == QNB_FMT_RGB24) && (QNB_RATE8_GREEN_TRANSFORM != 0);
    cap = 32u + need + (size_t)((3u * (uint64_t)need + 63u) / 64u) + 8u;
    buf = (uint8_t *)malloc(cap);
    if (!buf) return 5;
    st = qnrate8::encode(layout, w, h, green, raw, raw_size, buf, cap, &out_len, nullptr);
    if (st != qnrate8::OK || out_len == 0 || out_len > cap) {
        free(buf);
        return st != qnrate8::OK ? 100 + (int)st : 4;
    }
    *out = buf;
    *out_size = out_len;
    return 0;
}

int qnb_decode(const uint8_t *stream, size_t stream_size, uint32_t w, uint32_t h, int fmt,
               void **out, size_t *out_size) {
    uint8_t layout = 0;
    size_t need = 0;
    uint8_t *raw = nullptr;
    size_t raw_len = 0;
    qnrate8::Header hd;
    qnrate8::Status st;
    if (!stream || !out || !out_size) return 2;
    *out = nullptr;
    *out_size = 0;
    if (!qnb_layout(fmt, &layout)) return 2;
    need = qnb_raw_bytes(fmt, w, h);
    if (need == 0) return 3;
    raw = (uint8_t *)malloc(need);
    if (!raw) return 5;
    st = qnrate8::decode(stream, stream_size, raw, need, &raw_len, nullptr, &hd);
    if (st != qnrate8::OK) { free(raw); return 100 + (int)st; }
    if (raw_len != need || hd.width != w || hd.height != h || hd.layout != layout) {
        free(raw);
        return 3;
    }
    *out = raw;
    *out_size = need;
    return 0;
}

void qnb_free(void *p) { free(p); }
