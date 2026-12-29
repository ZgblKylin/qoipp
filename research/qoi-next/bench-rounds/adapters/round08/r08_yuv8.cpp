/* bench-rounds adapter: research/qoi-next/yuv8/src/yuv8_codec.hpp (round 8, scalar).
 * Supports I420 only (QNB fmt 2); RGB24 / RGBA32 / YUVA420P are N/A.
 * Official config: encodeI420/decodeI420 with default CodecLimits{} (max_dimension=65536,
 * max_raw_bytes=256MiB), flags=0, 20 B header + 12 B tail + CRC32. RowSource is fed
 * sequentially from the whole-image planar I420 raw (Y rows, then U rows, then V rows,
 * exactly the sequence encodeI420 reads). ByteSink for encode is a growable malloc/realloc
 * buffer with initial capacity raw_size + raw_size/16 + 4096; decode writes into a
 * preallocated exact-size raw buffer (w*h + 2*ceil(w/2)*ceil(h/2)) via a bounds-checked
 * sink. CodecError (and std::exception) are caught and converted to non-zero returns.
 * Build (C++20 is the implementation's own formal build standard in yuv8/src/run_all.sh):
 *   g++ -O2 -std=c++20 -DNDEBUG -fPIC -shared -Wall -Wextra \
 *     -Iresearch/qoi-next/bench-rounds/template -Iresearch/qoi-next/yuv8/src \
 *     -o .../r08_yuv8.so research/qoi-next/bench-rounds/adapters/round08/r08_yuv8.cpp
 * No SIMD switches, no -march=native. */
#include "bench_plugin.h"
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <exception>
#include "yuv8_codec.hpp"

static size_t qnb_raw_bytes(int fmt, uint32_t w, uint32_t h) {
    if (fmt != QNB_FMT_I420 || w == 0u || h == 0u) return 0;
    uint64_t cw = ((uint64_t)w + 1u) / 2u;
    uint64_t ch = ((uint64_t)h + 1u) / 2u;
    return (size_t)((uint64_t)w * (uint64_t)h + 2u * cw * ch);
}

struct QnbRowSource : public yuv8::RowSource {
    const uint8_t *p;
    size_t remaining;
    void read(uint8_t *dst, size_t len) override {
        if (len > remaining) throw yuv8::CodecError("source_underflow");
        std::memcpy(dst, p, len);
        p += len;
        remaining -= len;
    }
};

struct QnbGrowSink : public yuv8::ByteSink {
    uint8_t *data;
    size_t len;
    size_t cap;
    uint8_t *reserve(size_t want) {
        if (want <= cap) return data;
        uint8_t *np = (uint8_t *)realloc(data, want);
        if (!np) throw yuv8::CodecError("oom");
        data = np;
        cap = want;
        return data;
    }
    void write(const uint8_t *d, size_t n) override {
        if (n > cap - len) {
            size_t need = len + n;
            size_t ncap = cap ? cap : 4096u;
            while (ncap < need) {
                if (ncap > (size_t)-1 / 2) { ncap = need; break; }
                ncap = ncap + ncap / 2 + 4096u;
            }
            reserve(ncap);
        }
        std::memcpy(data + len, d, n);
        len += n;
    }
};

struct QnbFixedSink : public yuv8::ByteSink {
    uint8_t *data;
    size_t cap;
    size_t len;
    void write(const uint8_t *d, size_t n) override {
        if (n > cap - len) throw yuv8::CodecError("output_overflow");
        std::memcpy(data + len, d, n);
        len += n;
    }
};

int qnb_mask(void) {
    return (1 << QNB_FMT_I420) | (1 << (QNB_FMT_I420 + 4));
}

const char *qnb_name(void) { return "yuv8"; }

const char *qnb_info(void) {
    return "research/qoi-next/yuv8/src/yuv8_codec.hpp (round 8 scalar); I420 only; "
           "encodeI420/decodeI420 default CodecLimits (max_dimension=65536 max_raw_bytes=256MiB); flags=0; "
           "20B header + 12B tail + CRC32; whole-image RowSource/ByteSink adapter; growable sink buffer; "
           "CodecError caught; C++20 build; no SIMD";
}

int qnb_encode(const uint8_t *raw, size_t raw_size, uint32_t w, uint32_t h, int fmt,
               void **out, size_t *out_size) {
    size_t need = 0;
    QnbGrowSink sink;
    QnbRowSource src;
    if (!raw || !out || !out_size) return 2;
    *out = nullptr;
    *out_size = 0;
    need = qnb_raw_bytes(fmt, w, h);
    if (need == 0 || raw_size != need) return 3;
    sink.data = nullptr;
    sink.len = 0;
    sink.cap = 0;
    try {
        sink.reserve(need + need / 16u + 4096u);
        src.p = raw;
        src.remaining = raw_size;
        yuv8::encodeI420(w, h, src, sink, yuv8::CodecLimits(), nullptr);
        if (src.remaining != 0) throw yuv8::CodecError("source_underflow");
    } catch (const std::exception &) {
        free(sink.data);
        return 100;
    }
    if (sink.len == 0) { free(sink.data); return 4; }
    *out = sink.data;
    *out_size = sink.len;
    return 0;
}

int qnb_decode(const uint8_t *stream, size_t stream_size, uint32_t w, uint32_t h, int fmt,
               void **out, size_t *out_size) {
    size_t need = 0;
    uint8_t *raw = nullptr;
    QnbFixedSink sink;
    if (!stream || !out || !out_size) return 2;
    *out = nullptr;
    *out_size = 0;
    need = qnb_raw_bytes(fmt, w, h);
    if (need == 0) return 3;
    raw = (uint8_t *)malloc(need);
    if (!raw) return 5;
    sink.data = raw;
    sink.cap = need;
    sink.len = 0;
    try {
        yuv8::decodeI420(stream, stream_size, sink, yuv8::CodecLimits(), nullptr);
    } catch (const std::exception &) {
        free(raw);
        return 100;
    }
    if (sink.len != need || stream_size < yuv8::kHeaderBytes ||
        yuv8::rd32(stream + 8) != w || yuv8::rd32(stream + 12) != h) {
        free(raw);
        return 3;
    }
    *out = raw;
    *out_size = need;
    return 0;
}

void qnb_free(void *p) { free(p); }
