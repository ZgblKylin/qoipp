/* bench-rounds adapter: research/qoi-next/alpha9/alpha9_buffers.hpp (round 9, RGBA32/YUVA420P).
 * Uses the public buffer APIs encode_rgba9_buffer/decode_rgba9_alloc and
 * encode_yuva9_buffer/decode_yuva9_alloc (QNA9 v1 legacy container, fixed flags).
 * C++ scalar; compiled -O2 -std=c++14 -DNDEBUG (original build.sh uses same).
 * Build: g++ -O2 -std=c++14 -DNDEBUG -fPIC -shared -Wall -Wextra -Wno-unused-parameter \
 *   -Iresearch/qoi-next/bench-rounds/template -Iresearch/qoi-next/alpha9 \
 *   -o bin/qoi-next-research/build-bench-rounds/groups/g5/plugins/r09_alpha9.so \
 *   research/qoi-next/bench-rounds/adapters/round09/r09_alpha9.cpp */
#include "bench_plugin.h"
#include <cstdlib>
#include <cstring>
#include <vector>
#include "alpha9_buffers.hpp"

static size_t qnb_raw_bytes(int fmt, uint32_t w, uint32_t h) {
    uint64_t cw = ((uint64_t)w + 1u) / 2u;
    uint64_t ch = ((uint64_t)h + 1u) / 2u;
    if (fmt == QNB_FMT_RGBA32) return (size_t)((uint64_t)w * h * 4u);
    if (fmt == QNB_FMT_YUVA420P) return (size_t)(2u * (uint64_t)w * h + 2u * cw * ch);
    return 0;
}

int qnb_mask(void) {
    return (1 << QNB_FMT_RGBA32) | (1 << QNB_FMT_YUVA420P) |
           (1 << (QNB_FMT_RGBA32 + 4)) | (1 << (QNB_FMT_YUVA420P + 4));
}
const char *qnb_name(void) { return "alpha9"; }
const char *qnb_info(void) {
    return "research/qoi-next/alpha9/alpha9_buffers.hpp (round 9, QNA9 v1 legacy); "
           "RGBA32 + YUVA420P only; encode_rgba9_buffer/encode_yuva9_buffer; "
           "decode_*_alloc; C++ scalar; no SIMD flags";
}

int qnb_encode(const uint8_t *raw, size_t raw_size, uint32_t w, uint32_t h, int fmt,
               void **out, size_t *out_size) {
    if (!raw || !out || !out_size) return 2;
    if (fmt != QNB_FMT_RGBA32 && fmt != QNB_FMT_YUVA420P) return 2;
    if (raw_size != qnb_raw_bytes(fmt, w, h)) return 3;
    try {
        std::vector<uint8_t> enc;
        qna9::Status st = fmt == QNB_FMT_RGBA32
            ? qna9::encode_rgba9_buffer(raw, raw_size, w, h, enc)
            : qna9::encode_yuva9_buffer(raw, raw_size, w, h, enc);
        if (st != qna9::OK || enc.empty()) return st != qna9::OK ? (int)st : 1;
        void *buf = std::malloc(enc.size());
        if (!buf) return 4;
        std::memcpy(buf, enc.data(), enc.size());
        *out = buf;
        *out_size = enc.size();
        return 0;
    } catch (...) {
        return 5;
    }
}

int qnb_decode(const uint8_t *stream, size_t stream_size, uint32_t w, uint32_t h, int fmt,
               void **out, size_t *out_size) {
    if (!stream || !out || !out_size) return 2;
    if (fmt != QNB_FMT_RGBA32 && fmt != QNB_FMT_YUVA420P) return 2;
    try {
        std::vector<uint8_t> dec;
        uint32_t ww = 0, hh = 0;
        qna9::Status st = fmt == QNB_FMT_RGBA32
            ? qna9::decode_rgba9_alloc(stream, stream_size, dec, &ww, &hh)
            : qna9::decode_yuva9_alloc(stream, stream_size, dec, &ww, &hh);
        if (st != qna9::OK) return st != qna9::OK ? (int)st : 1;
        if (ww != w || hh != h) return 3;
        if (dec.size() != qnb_raw_bytes(fmt, w, h)) return 3;
        void *buf = std::malloc(dec.size());
        if (!buf) return 4;
        std::memcpy(buf, dec.data(), dec.size());
        *out = buf;
        *out_size = dec.size();
        return 0;
    } catch (...) {
        return 5;
    }
}

void qnb_free(void *p) { std::free(p); }
