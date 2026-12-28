// perf13 benchmark plugin for stream13 C++14 prototype (bench-only, not linked into library).
#include "perf_plugin.h"
#include "stream13_codec.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>

#ifndef P13_STREAM_STAGED
#define P13_STREAM_STAGED 1
#endif
#ifndef P13_STREAM_MODE
#define P13_STREAM_MODE 0
#endif
#ifndef P13_STREAM_CHUNK
#define P13_STREAM_CHUNK 0
#endif
#ifndef P13_NAME
#define P13_NAME "stream13"
#endif
#ifndef P13_INFO
#define P13_INFO "stream13 C++14 prototype"
#endif
#ifndef P13_STREAM_SRC
#define P13_STREAM_SRC "unknown"
#endif

using namespace stream13;

namespace {
struct SinkCtx { uint8_t* p; size_t cap; size_t pos; };
static bool sink_write(void* ctx, const uint8_t* d, size_t n) {
    SinkCtx* s = (SinkCtx*)ctx;
    if (!s || n > s->cap - s->pos) return false;
    if (n) std::memcpy(s->p + s->pos, d, n);
    s->pos += n;
    return true;
}
constexpr size_t kWorkspaceBytes = 1u << 20;
uint8_t* g_eblock = nullptr;
uint8_t* g_dblock = nullptr;
uint8_t* g_outbuf = nullptr;
size_t g_outcap = 0;
uint8_t* g_decbuf = nullptr;
size_t g_deccap = 0;
bool ensure_blocks() {
    if (!g_eblock && posix_memalign((void**)&g_eblock, 64, kWorkspaceBytes) != 0) return false;
    if (!g_dblock && posix_memalign((void**)&g_dblock, 64, kWorkspaceBytes) != 0) return false;
    return true;
}
bool ensure_out(size_t need) {
    if (need <= g_outcap) return true;
    uint8_t* p = (uint8_t*)std::realloc(g_outbuf, need);
    if (!p) return false;
    g_outbuf = p; g_outcap = need; return true;
}
bool ensure_dec(size_t need) {
    if (need <= g_deccap) return true;
    uint8_t* p = (uint8_t*)std::realloc(g_decbuf, need);
    if (!p) return false;
    g_decbuf = p; g_deccap = need; return true;
}
int profile_for(int fmt) {
    if (fmt == P13_FMT_RGB24) return (int)RgbProfile_Rgb24_0x00;
    if (fmt == P13_FMT_RGBA32) return (int)RgbProfile_Rgba32_0x24;
    if (fmt == P13_FMT_I420) return (int)Profile_I420_0x01;
    if (fmt == P13_FMT_YUVA420P) return (int)Profile_Yuva_0x15;
    return -1;
}
} // namespace

extern "C" int p13_mask(void) { return 0xFF; }
extern "C" const char* p13_name(void) { return P13_NAME; }
extern "C" const char* p13_info(void) {
    static char info[512];
    if (!info[0]) std::snprintf(info, sizeof info, "%s; staged=%d; decode_mode=%s; feed_chunk=%d; stream13_codec.hpp sha256=%s", P13_INFO, P13_STREAM_STAGED, P13_STREAM_MODE ? "RowSink" : "WholeRaw", (int)P13_STREAM_CHUNK, P13_STREAM_SRC);
    return info;
}
extern "C" int p13_encode(const uint8_t* in, size_t in_size, uint32_t width, uint32_t height, int fmt,
                           void** out, size_t* out_size) {
    if (!out || !out_size || profile_for(fmt) < 0 || width == 0u || height == 0u) return 2;
    if (!ensure_blocks()) return 3;
    if (in_size > (SIZE_MAX - 65536u) / 2u) return 4;
    if (!ensure_out(in_size * 2u + 65536u)) return 5;
    SinkCtx sc = {g_outbuf, g_outcap, 0};
    ByteSink bs = {&sc, sink_write};
    if (fmt == P13_FMT_RGB24 || fmt == P13_FMT_RGBA32) {
        RgbProfile prof = (RgbProfile)profile_for(fmt);
        RgbEncodePlan ep;
        if (RgbRowEncoder::plan(prof, width, height, 0u, &ep) != OK) return 10;
        if (ep.totalBytes > kWorkspaceBytes) return 11;
        RgbEncodeWorkspace ws;
        ws.history = g_eblock + ep.historyOffset; ws.historyCapacity = ep.historyBytes;
        ws.outputStage = nullptr; ws.outputStageCapacity = 0u;
        RgbRowEncoder* enc = RgbRowEncoder::attach(g_eblock, kWorkspaceBytes, ep);
        if (!enc) return 12;
        Status st = enc->begin(prof, width, height, bs, ws);
        const size_t rowBytes = (size_t)width * (fmt == P13_FMT_RGBA32 ? 4u : 3u);
        for (uint32_t y = 0; st == OK && y < height; ++y)
            st = enc->push_row(in + (size_t)y * rowBytes, rowBytes);
        if (st == OK) st = enc->finish();
        if (st != OK) return 20 + (int)st;
    } else {
        Profile prof = (Profile)profile_for(fmt);
        const bool staged = P13_STREAM_STAGED != 0;
        EncodePlan ep;
        if (RowEncoder::plan(prof, width, height, staged, 0u, &ep) != OK) return 30;
        if (ep.totalBytes > kWorkspaceBytes) return 31;
        EncodeWorkspace ws;
        ws.history = g_eblock + ep.historyOffset; ws.historyCapacity = ep.historyBytes;
        ws.prefixStage = staged ? (g_eblock + ep.prefixStageOffset) : nullptr;
        ws.prefixStageCapacity = ep.prefixStageBytes;
        ws.outputStage = nullptr; ws.outputStageCapacity = 0u;
        RowEncoder* enc = RowEncoder::attach(g_eblock, kWorkspaceBytes, ep);
        if (!enc) return 32;
        Status st = enc->begin(prof, width, height, bs, ws, staged);
        const uint32_t cw = (width + 1u) / 2u, ch = (height + 1u) / 2u;
        const uint32_t pws[4] = {width, cw, cw, width}, phs[4] = {height, ch, ch, height};
        const int planes = fmt == P13_FMT_I420 ? 3 : 4;
        size_t off = 0;
        for (int c = 0; st == OK && c < planes; ++c) {
            for (uint32_t y = 0; st == OK && y < phs[c]; ++y)
                st = enc->push_row(in + off + (size_t)y * pws[c], pws[c]);
            off += (size_t)pws[c] * phs[c];
        }
        if (st == OK) st = enc->finish();
        if (st != OK) return 40 + (int)st;
    }
    *out = g_outbuf; *out_size = sc.pos; return 0;
}
extern "C" int p13_decode(const uint8_t* in, size_t in_size, uint32_t width, uint32_t height, int fmt,
                           size_t expected_size, void** out, size_t* out_size) {
    (void)width; (void)height;
    if (!out || !out_size || profile_for(fmt) < 0 || expected_size == 0u || in_size == 0u) return 2;
    if (!ensure_blocks()) return 3;
    if (!ensure_dec(expected_size)) return 4;
    const DecodeOutputMode mode = P13_STREAM_MODE ? DecodeRowSink : DecodeWholeRaw;
    const size_t chunk = (size_t)P13_STREAM_CHUNK;
    SinkCtx sc = {g_decbuf, expected_size, 0};
    uint8_t* result = g_decbuf;
    size_t result_size = expected_size;
    if (fmt == P13_FMT_RGB24 || fmt == P13_FMT_RGBA32) {
        RgbProfile prof = (RgbProfile)profile_for(fmt);
        DecodePlan dp;
        if (RgbStreamDecoder::plan(prof, mode, 65536u, &dp) != OK || dp.totalBytes > kWorkspaceBytes) return 10;
        DecodeWorkspace ws;
        ws.inputScratch = g_dblock + dp.inputScratchOffset; ws.inputScratchCapacity = dp.inputScratchBytes;
        ws.maxRawBytes = 0u;
        if (mode == DecodeWholeRaw) { ws.output = g_decbuf; ws.outputCapacity = expected_size; }
        else {
            ws.output = g_dblock + dp.rowOffset; ws.outputCapacity = dp.rowBytes;
            ws.history = g_dblock + dp.historyOffset; ws.historyCapacity = dp.historyBytes;
            ws.rowSink.ctx = &sc; ws.rowSink.write = sink_write;
        }
        RgbStreamDecoder* dec = RgbStreamDecoder::attach(g_dblock, kWorkspaceBytes, dp);
        if (!dec) return 11;
        Status st = dec->begin(ws, mode);
        if (st == OK) {
            if (chunk == 0u) {
                Status fs = dec->feed(in, in_size);
                if (fs != NEED_MORE && fs != OK) st = fs;
            } else {
                for (size_t off = 0; off < in_size && st == OK; ) {
                    size_t n = in_size - off < chunk ? in_size - off : chunk;
                    Status fs = dec->feed(in + off, n);
                    off += n;
                    if (fs != NEED_MORE && fs != OK) st = fs;
                }
            }
        }
        if (st == OK) st = dec->finish();
        if (st != OK || !dec->committed()) return 20 + (int)(st != OK ? st : ERR_ARG);
        if (mode == DecodeRowSink) {
            if (sc.pos != expected_size) return 29;
            result = g_decbuf;
        }
    } else {
        Profile prof = (Profile)profile_for(fmt);
        DecodePlan dp;
        if (StreamDecoder::plan(mode, 65536u, &dp) != OK || dp.totalBytes > kWorkspaceBytes) return 30;
        DecodeWorkspace ws;
        ws.inputScratch = g_dblock + dp.inputScratchOffset; ws.inputScratchCapacity = dp.inputScratchBytes;
        ws.maxRawBytes = 0u;
        if (mode == DecodeWholeRaw) { ws.output = g_decbuf; ws.outputCapacity = expected_size; }
        else {
            ws.output = g_dblock + dp.rowOffset; ws.outputCapacity = dp.rowBytes;
            ws.history = g_dblock + dp.historyOffset; ws.historyCapacity = dp.historyBytes;
            ws.rowSink.ctx = &sc; ws.rowSink.write = sink_write;
        }
        StreamDecoder* dec = StreamDecoder::attach(g_dblock, kWorkspaceBytes, dp);
        if (!dec) return 31;
        Status st = dec->begin(ws, mode);
        (void)prof;
        if (st == OK) {
            if (chunk == 0u) {
                Status fs = dec->feed(in, in_size);
                if (fs != NEED_MORE && fs != OK) st = fs;
            } else {
                for (size_t off = 0; off < in_size && st == OK; ) {
                    size_t n = in_size - off < chunk ? in_size - off : chunk;
                    Status fs = dec->feed(in + off, n);
                    off += n;
                    if (fs != NEED_MORE && fs != OK) st = fs;
                }
            }
        }
        if (st == OK) st = dec->finish();
        if (st != OK || !dec->committed()) return 40 + (int)(st != OK ? st : ERR_ARG);
        if (mode == DecodeRowSink) {
            if (sc.pos != expected_size) return 49;
            result = g_decbuf;
        }
    }
    *out = result; *out_size = result_size; return 0;
}
extern "C" void p13_free(void* p) { (void)p; }
