/* bench-rounds adapter for research/qoi-next/stream12/stream12_codec.hpp (stream12).
 * C++14 streaming engineering layer, planar I420 (0x01) and YUVA420P (0x15).
 * Whole-image wrapper: encode pushes every plane row via RowEncoder::push_row
 * (staged=true, outputStageBytes=0, malloc'd sink); decode uses DecodeWholeRaw
 * with a single feed() of the whole stream plus finish(). The stream12 caller
 * workspace is malloc'd/free'd inside the timed call; encode output is malloc'd.
 * Decode output is malloc'd directly (plugin-owned, qnb_free=free). */
#include "bench_plugin.h"
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include "stream12_codec.hpp"

namespace {
const uint32_t kMaxDim = 65536u;
size_t raw_bytes_planar(int fmt, uint32_t w, uint32_t h) {
    if (w == 0u || h == 0u || w > kMaxDim || h > kMaxDim) return 0u;
    const uint64_t cw = ((uint64_t)w + 1u) / 2u;
    const uint64_t ch = ((uint64_t)h + 1u) / 2u;
    const uint64_t wh = (uint64_t)w * (uint64_t)h;
    if (fmt == QNB_FMT_I420) return (size_t)(wh + 2ull * cw * ch);
    if (fmt == QNB_FMT_YUVA420P) return (size_t)(2ull * wh + 2ull * cw * ch);
    return 0u;
}
struct SinkCtx {
    uint8_t *p;
    size_t cap;
    size_t pos;
};
bool sink_write(void *ctx, const uint8_t *data, size_t n) {
    SinkCtx *s = (SinkCtx *)ctx;
    if (!s) return false;
    if (n == 0u) return true;
    if (n > s->cap - s->pos) {
        if (n > SIZE_MAX - s->pos) return false;
        const size_t need = s->pos + n;
        size_t cap = s->cap ? s->cap : 1024u;
        while (cap < need) {
            if (cap > SIZE_MAX / 2u) { cap = need; break; }
            cap *= 2u;
        }
        uint8_t *np = (uint8_t *)std::realloc(s->p, cap);
        if (!np) return false;
        s->p = np;
        s->cap = cap;
    }
    std::memcpy(s->p + s->pos, data, n);
    s->pos += n;
    return true;
}
void *alloc_aligned(size_t alignment, size_t size) {
    const size_t a = alignment < 16u ? 16u : alignment;
    void *p = nullptr;
    if (::posix_memalign(&p, a, size ? size : 1u) != 0) return nullptr;
    return p;
}
int encode_fail(stream12::Status s) { return s == stream12::OK ? 1 : 100 + (int)s; }
} /* namespace */

extern "C" int qnb_mask(void) {
    return (1 << QNB_FMT_I420) | (1 << QNB_FMT_YUVA420P) |
           (1 << (QNB_FMT_I420 + 4)) | (1 << (QNB_FMT_YUVA420P + 4));
}
extern "C" const char *qnb_name(void) { return "stream12"; }
extern "C" const char *qnb_info(void) {
    return "research/qoi-next/stream12/stream12_codec.hpp; C++14; I420 profile 0x01, YUVA420P profile 0x15; RowEncoder staged=true outputStage=0 push_row whole image; StreamDecoder DecodeWholeRaw single feed+finish; caller workspace malloc/free per call";
}

extern "C" int qnb_encode(const uint8_t *raw, size_t raw_size, uint32_t w, uint32_t h, int fmt,
                          void **out, size_t *out_size) {
    if (!raw || !out || !out_size) return 2;
    const bool is_i420 = fmt == QNB_FMT_I420;
    const bool is_yuva = fmt == QNB_FMT_YUVA420P;
    if (!is_i420 && !is_yuva) return 3;
    const size_t need = raw_bytes_planar(fmt, w, h);
    if (!need || raw_size != need) return 4;
    if (raw_size > (SIZE_MAX - 4096u) / 2u) return 5;
    const stream12::Profile prof = is_i420 ? stream12::Profile_I420_0x01 : stream12::Profile_Yuva_0x15;
    stream12::EncodePlan ep;
    if (stream12::RowEncoder::plan(prof, w, h, true, 0u, &ep) != stream12::OK) return 6;
    void *block = alloc_aligned(ep.alignment, ep.totalBytes);
    if (!block) return 7;
    SinkCtx sc;
    sc.cap = raw_size * 2u + 4096u;
    sc.pos = 0u;
    sc.p = (uint8_t *)std::malloc(sc.cap);
    if (!sc.p) { std::free(block); return 8; }
    stream12::ByteSink sink = {&sc, sink_write};
    stream12::EncodeWorkspace ws;
    uint8_t *base = (uint8_t *)block;
    ws.history = base + ep.historyOffset;
    ws.historyCapacity = ep.historyBytes;
    ws.prefixStage = base + ep.prefixStageOffset;
    ws.prefixStageCapacity = ep.prefixStageBytes;
    ws.outputStage = nullptr;
    ws.outputStageCapacity = 0u;
    stream12::RowEncoder *enc = stream12::RowEncoder::attach(block, ep.totalBytes, ep);
    if (!enc) { std::free(sc.p); std::free(block); return 9; }
    stream12::Status st = enc->begin(prof, w, h, sink, ws, true);
    const uint32_t cw = (w + 1u) / 2u;
    const uint32_t ch = (h + 1u) / 2u;
    const uint32_t pws[4] = {w, cw, cw, w};
    const uint32_t phs[4] = {h, ch, ch, h};
    const int planes = is_i420 ? 3 : 4;
    size_t off = 0;
    for (int c = 0; c < planes && st == stream12::OK; ++c) {
        for (uint32_t y = 0; y < phs[c] && st == stream12::OK; ++y) {
            st = enc->push_row(raw + off + (size_t)y * pws[c], pws[c]);
        }
        off += (size_t)pws[c] * phs[c];
    }
    if (st == stream12::OK) st = enc->finish();
    std::free(block);
    if (st != stream12::OK) { std::free(sc.p); return encode_fail(st); }
    *out = sc.p;
    *out_size = sc.pos;
    return 0;
}

extern "C" int qnb_decode(const uint8_t *stream, size_t stream_size, uint32_t w, uint32_t h, int fmt,
                          void **out, size_t *out_size) {
    if (!stream || !out || !out_size) return 2;
    const bool is_i420 = fmt == QNB_FMT_I420;
    const bool is_yuva = fmt == QNB_FMT_YUVA420P;
    if (!is_i420 && !is_yuva) return 3;
    const size_t need = raw_bytes_planar(fmt, w, h);
    if (!need) return 4;
    stream12::DecodePlan dp;
    if (stream12::StreamDecoder::plan(stream12::DecodeWholeRaw, w, &dp) != stream12::OK) return 5;
    void *block = alloc_aligned(dp.alignment, dp.totalBytes);
    if (!block) return 6;
    uint8_t *p = (uint8_t *)std::malloc(need);
    if (!p) { std::free(block); return 7; }
    uint8_t *base = (uint8_t *)block;
    stream12::DecodeWorkspace ws;
    ws.output = p;
    ws.outputCapacity = need;
    ws.history = nullptr;
    ws.historyCapacity = 0u;
    ws.rowSink.ctx = nullptr;
    ws.rowSink.write = nullptr;
    ws.inputScratch = base + dp.inputScratchOffset;
    ws.inputScratchCapacity = dp.inputScratchBytes;
    ws.maxRawBytes = 0u;
    stream12::StreamDecoder *dec = stream12::StreamDecoder::attach(block, dp.totalBytes, dp);
    if (!dec) { std::free(p); std::free(block); return 8; }
    stream12::Status st = dec->begin(ws, stream12::DecodeWholeRaw);
    if (st == stream12::OK) {
        const stream12::Status fs = dec->feed(stream, stream_size);
        if (fs != stream12::OK && fs != stream12::NEED_MORE) st = fs;
    }
    if (st == stream12::OK) st = dec->finish();
    bool good = (st == stream12::OK) && dec->committed();
    if (good) {
        const stream12::DecodeInfo &info = dec->info();
        const uint8_t want_flags = is_i420 ? 0x01u : 0x15u;
        if (info.width != w || info.height != h || info.layoutflags != want_flags ||
            info.rawBytes != (uint64_t)need) good = false;
    }
    std::free(block);
    if (!good) { std::free(p); return st == stream12::OK ? 9 : 100 + (int)st; }
    *out = p;
    *out_size = need;
    return 0;
}

extern "C" void qnb_free(void *p) { std::free(p); }
