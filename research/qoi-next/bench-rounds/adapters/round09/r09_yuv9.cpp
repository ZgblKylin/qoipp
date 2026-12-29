/* bench-rounds adapter: research/qoi-next/yuv9/src/yuv9_codec.hpp (round 9, I420 only).
 * Config: flags=7 (kFlagShortTail|kFlagTag14|kFlagRowCopy); encodeI420 RowSource/ByteSink
 * whole-image wrapper; decodeI420 -> ByteSink; malloc final output copied from vector.
 * Scalar C++ (no explicit SIMD); compiled -O2 -std=c++17 (header uses inline constexpr
 * variables; original run_all.sh uses -std=c++20, no ISA flags).
 * Build: g++ -O2 -std=c++17 -fPIC -shared -Wall -Wextra -Wpedantic -Wshadow -Werror \
 *   -Iresearch/qoi-next/bench-rounds/template -Iresearch/qoi-next/yuv9/src \
 *   -o bin/qoi-next-research/build-bench-rounds/groups/g5/plugins/r09_yuv9.so \
 *   research/qoi-next/bench-rounds/adapters/round09/r09_yuv9.cpp */
#include "bench_plugin.h"
#include <cstdlib>
#include <cstring>
#include <new>
#include <vector>
#include "yuv9_codec.hpp"

static size_t qnb_raw_bytes_i420(uint32_t w, uint32_t h) {
    uint64_t cw = ((uint64_t)w + 1u) / 2u;
    uint64_t ch = ((uint64_t)h + 1u) / 2u;
    return (size_t)((uint64_t)w * h + 2u * cw * ch);
}
static uint32_t qnb_rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
namespace {
struct RawRowSource : yuv9::RowSource {
    const uint8_t *raw;
    size_t size, pos;
    RawRowSource(const uint8_t *r, size_t n) : raw(r), size(n), pos(0) {}
    void read(uint8_t *dst, size_t len) override {
        if (len > size - pos) throw yuv9::CodecError("adapter_short_raw");
        std::memcpy(dst, raw + pos, len);
        pos += len;
    }
};
struct VecSink : yuv9::ByteSink {
    std::vector<uint8_t> data;
    void write(const uint8_t *p, size_t n) override { data.insert(data.end(), p, p + n); }
};
}  // namespace

int qnb_mask(void) {
    return (1 << QNB_FMT_I420) | (1 << (QNB_FMT_I420 + 4));
}
const char *qnb_name(void) { return "yuv9"; }
const char *qnb_info(void) {
    return "research/qoi-next/yuv9/src/yuv9_codec.hpp (round 9, QNY9 v2, I420 only); "
           "flags=7 (short-tail GH + tag14 + row COPY); encodeI420/decodeI420 RowSource/ByteSink; "
           "C++ scalar wrapper with vector->malloc final copy; no SIMD flags";
}

int qnb_encode(const uint8_t *raw, size_t raw_size, uint32_t w, uint32_t h, int fmt,
               void **out, size_t *out_size) {
    if (!raw || !out || !out_size || fmt != QNB_FMT_I420) return 2;
    if (raw_size != qnb_raw_bytes_i420(w, h)) return 3;
    try {
        RawRowSource src(raw, raw_size);
        VecSink sink;
        yuv9::encodeI420(w, h, 7u, src, sink);
        if (src.pos != raw_size || sink.data.empty()) return 1;
        void *buf = std::malloc(sink.data.size());
        if (!buf) return 4;
        std::memcpy(buf, sink.data.data(), sink.data.size());
        *out = buf;
        *out_size = sink.data.size();
        return 0;
    } catch (...) {
        return 5;
    }
}

int qnb_decode(const uint8_t *stream, size_t stream_size, uint32_t w, uint32_t h, int fmt,
               void **out, size_t *out_size) {
    if (!stream || !out || !out_size || fmt != QNB_FMT_I420) return 2;
    if (stream_size < 20u || std::memcmp(stream, "QNY9", 4) != 0) return 3;
    if (qnb_rd32(stream + 8) != w || qnb_rd32(stream + 12) != h) return 3;
    if (stream[6] != 7u) return 3;
    try {
        VecSink sink;
        yuv9::decodeI420(stream, stream_size, sink);
        if (sink.data.size() != qnb_raw_bytes_i420(w, h)) return 3;
        void *buf = std::malloc(sink.data.size());
        if (!buf) return 4;
        std::memcpy(buf, sink.data.data(), sink.data.size());
        *out = buf;
        *out_size = sink.data.size();
        return 0;
    } catch (...) {
        return 5;
    }
}

void qnb_free(void *p) { std::free(p); }
