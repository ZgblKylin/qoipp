/* bench-rounds adapter: research/qoi-next/rgb8/qn_rgb8.hpp (round 8, C++17 scalar).
 * Supports RGB24 only (QNB fmt 0); RGBA32 / I420 / YUVA420P are N/A.
 * Official config: sole v1 profile FLAG_GROUP8=0x01 (8-pixel groups: GW8 / long RUN /
 * MASK+QOI / COPY_UP with kCopyUpBudget=49152); 20 B header + 12 B tail + payload CRC32;
 * decode is whole-image qnrgb8::decode(). Encoder uses begin/push_row/finish; the
 * adapter loops the rows of the whole-image raw input inside the timed encode call
 * (each push_row gets raw + y*3*w, w*3 bytes). Output: growable malloc/realloc buffer
 * fed through qnrgb8::Sink; initial capacity raw_size + raw_size/8 + 4096, grows by
 * 1.5x + 4096 if a stream ever exceeds it. decode allocates raw_size = w*h*3 exactly.
 * Build:
 *   g++ -O2 -std=c++17 -DNDEBUG -fPIC -shared -Wall -Wextra \
 *     -Iresearch/qoi-next/bench-rounds/template -Iresearch/qoi-next/rgb8 \
 *     -o .../r08_rgb8.so research/qoi-next/bench-rounds/adapters/round08/r08_rgb8.cpp
 * No SIMD switches, no -march=native. */
#include "bench_plugin.h"
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include "qn_rgb8.hpp"

static size_t qnb_raw_bytes(int fmt, uint32_t w, uint32_t h) {
    if (fmt != QNB_FMT_RGB24 || w == 0u || h == 0u) return 0;
    return (size_t)((uint64_t)w * (uint64_t)h * 3u);
}

struct QnbGrowBuf {
    uint8_t *data;
    size_t len;
    size_t cap;
    bool ok;
};

static bool qnb_sink_write(void *ctx, const uint8_t *data, size_t len) {
    QnbGrowBuf *b = (QnbGrowBuf *)ctx;
    if (!b->ok || len == 0) return b->ok;
    if (len > b->cap - b->len) {
        size_t need = b->len + len;
        size_t ncap = b->cap ? b->cap : 4096u;
        while (ncap < need) {
            if (ncap > (size_t)-1 / 2) { ncap = need; break; }
            ncap = ncap + ncap / 2 + 4096u;
        }
        uint8_t *np = (uint8_t *)realloc(b->data, ncap);
        if (!np) { b->ok = false; return false; }
        b->data = np;
        b->cap = ncap;
    }
    std::memcpy(b->data + b->len, data, len);
    b->len += len;
    return true;
}

int qnb_mask(void) {
    return (1 << QNB_FMT_RGB24) | (1 << (QNB_FMT_RGB24 + 4));
}

const char *qnb_name(void) { return "rgb8"; }

const char *qnb_info(void) {
    return "research/qoi-next/rgb8/qn_rgb8.hpp (round 8 C++17 scalar); RGB24 only; GROUP8 profile flags=0x01; "
           "20B header + 12B tail + CRC32; streaming Encoder begin/push_row/finish over whole-image rows; "
           "growable adapter sink buffer (malloc/realloc); decode whole-image; no SIMD";
}

int qnb_encode(const uint8_t *raw, size_t raw_size, uint32_t w, uint32_t h, int fmt,
               void **out, size_t *out_size) {
    QnbGrowBuf buf;
    qnrgb8::Encoder enc;
    qnrgb8::Sink sink;
    qnrgb8::Status st;
    size_t need = 0;
    if (!raw || !out || !out_size) return 2;
    *out = nullptr;
    *out_size = 0;
    need = qnb_raw_bytes(fmt, w, h);
    if (need == 0 || raw_size != need) return 3;
    buf.data = (uint8_t *)malloc(need + need / 8u + 4096u);
    if (!buf.data) return 5;
    buf.len = 0;
    buf.cap = need + need / 8u + 4096u;
    buf.ok = true;
    sink.ctx = &buf;
    sink.write = qnb_sink_write;
    st = enc.begin(sink, w, h);
    if (st == qnrgb8::OK) {
        for (uint32_t y = 0; y < h; ++y) {
            st = enc.push_row(raw + (size_t)y * (size_t)w * 3u, (size_t)w * 3u);
            if (st != qnrgb8::OK) break;
        }
    }
    if (st == qnrgb8::OK) st = enc.finish();
    if (st != qnrgb8::OK || !buf.ok || buf.len == 0) {
        free(buf.data);
        return st != qnrgb8::OK ? 100 + (int)st : 4;
    }
    *out = buf.data;
    *out_size = buf.len;
    return 0;
}

int qnb_decode(const uint8_t *stream, size_t stream_size, uint32_t w, uint32_t h, int fmt,
               void **out, size_t *out_size) {
    size_t need = 0;
    size_t raw_len = 0;
    uint8_t *raw = nullptr;
    qnrgb8::Status st;
    if (!stream || !out || !out_size) return 2;
    *out = nullptr;
    *out_size = 0;
    need = qnb_raw_bytes(fmt, w, h);
    if (need == 0) return 3;
    raw = (uint8_t *)malloc(need);
    if (!raw) return 5;
    st = qnrgb8::decode(stream, stream_size, raw, need, &raw_len, nullptr);
    if (st != qnrgb8::OK) { free(raw); return 100 + (int)st; }
    if (raw_len != need || stream_size < qnrgb8::kHeaderBytes ||
        qnrgb8::get32le(stream + 8) != w || qnrgb8::get32le(stream + 12) != h) {
        free(raw);
        return 3;
    }
    *out = raw;
    *out_size = need;
    return 0;
}

void qnb_free(void *p) { free(p); }
