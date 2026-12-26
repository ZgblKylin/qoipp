// Workspace / allocation probe for the round-8 codecs and the round-9 streaming decoder.
// Global operator new is counted while a codec call is in flight. Test harness
// buffers are preallocated with reserve() so they do not contaminate the counts.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <new>
#include <string>
#include <vector>
#include <malloc.h>

#include "qnc_container.hpp"
#include "qnc_stream.hpp"
#include "../yuv8/src/yuv8_codec.hpp"
#include "../yuv9/src/yuv9_codec.hpp"

namespace {
bool g_track = false;
size_t g_alloc_count = 0, g_alloc_bytes = 0, g_live_bytes = 0, g_live_count = 0, g_peak_bytes = 0;
void reset_counters() {
    g_alloc_count = g_alloc_bytes = g_live_bytes = g_live_count = g_peak_bytes = 0;
}
void* counted_alloc(size_t n) {
    void* p = std::malloc(n ? n : 1);
    if (!p) throw std::bad_alloc();
    if (g_track) {
        const size_t usable = malloc_usable_size(p);
        ++g_alloc_count; g_alloc_bytes += n; g_live_bytes += usable; ++g_live_count;
        if (g_live_bytes > g_peak_bytes) g_peak_bytes = g_live_bytes;
    }
    return p;
}
void counted_free(void* p) {
    if (p && g_track) {
        const size_t usable = malloc_usable_size(p);
        g_live_bytes = g_live_bytes >= usable ? g_live_bytes - usable : 0;
        if (g_live_count) --g_live_count;
    }
    std::free(p);
}
}  // namespace

void* operator new(std::size_t n) { return counted_alloc(n); }
void* operator new[](std::size_t n) { return counted_alloc(n); }
void operator delete(void* p) noexcept { counted_free(p); }
void operator delete[](void* p) noexcept { counted_free(p); }
void operator delete(void* p, std::size_t) noexcept { counted_free(p); }
void operator delete[](void* p, std::size_t) noexcept { counted_free(p); }

namespace {
struct CountingSink8 : yuv8::ByteSink {
    std::vector<uint8_t>* out; size_t pos = 0;
    explicit CountingSink8(std::vector<uint8_t>* o) : out(o) {}
    void write(const uint8_t* d, size_t n) override {
        if (pos + n > out->size()) out->resize(pos + n);
        std::memcpy(out->data() + pos, d, n); pos += n;
    }
};
struct CountingSink9 : yuv9::ByteSink {
    std::vector<uint8_t>* out; size_t pos = 0;
    explicit CountingSink9(std::vector<uint8_t>* o) : out(o) {}
    void write(const uint8_t* d, size_t n) override {
        if (pos + n > out->size()) out->resize(pos + n);
        std::memcpy(out->data() + pos, d, n); pos += n;
    }
};
struct RawSource8 : yuv8::RowSource {
    const uint8_t* p; size_t pos = 0;
    explicit RawSource8(const uint8_t* q) : p(q) {}
    void read(uint8_t* d, size_t n) override { std::memcpy(d, p + pos, n); pos += n; }
};
struct RawSource9 : yuv9::RowSource {
    const uint8_t* p; size_t pos = 0;
    explicit RawSource9(const uint8_t* q) : p(q) {}
    void read(uint8_t* d, size_t n) override { std::memcpy(d, p + pos, n); pos += n; }
};
struct OutSink8 : yuv8::ByteSink {
    uint8_t* out; size_t pos = 0;
    explicit OutSink8(uint8_t* o) : out(o) {}
    void write(const uint8_t* d, size_t n) override { std::memcpy(out + pos, d, n); pos += n; }
};
struct OutSink9 : yuv9::ByteSink {
    uint8_t* out; size_t pos = 0;
    explicit OutSink9(uint8_t* o) : out(o) {}
    void write(const uint8_t* d, size_t n) override { std::memcpy(out + pos, d, n); pos += n; }
};
bool rgb_sink_write(void* ctx, const uint8_t* d, size_t n) {
    auto* v = static_cast<std::vector<uint8_t>*>(ctx);
    v->insert(v->end(), d, d + n);
    return true;
}

double ms_since(std::chrono::steady_clock::time_point t0) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
}

std::vector<uint8_t> make_i420(uint32_t w, uint32_t h) {
    const uint32_t cw = (w + 1) / 2, ch = (h + 1) / 2;
    std::vector<uint8_t> raw((size_t)w * h + 2u * cw * ch);
    for (uint32_t y = 0; y < h; ++y)
        for (uint32_t x = 0; x < w; ++x)
            raw[(size_t)y * w + x] = (uint8_t)((x * 5u + y * 3u) ^ ((x * y) >> 4) ^ (x >> 4));
    uint8_t* U = raw.data() + (size_t)w * h;
    uint8_t* V = U + (size_t)cw * ch;
    for (uint32_t y = 0; y < ch; ++y)
        for (uint32_t x = 0; x < cw; ++x) {
            U[(size_t)y * cw + x] = (uint8_t)(128 + ((x + y) & 15) - 8 + (x >> 3));
            V[(size_t)y * cw + x] = (uint8_t)(80 + ((x * 2 + y) & 15) + (y >> 2));
        }
    return raw;
}
std::vector<uint8_t> make_rgb(uint32_t w, uint32_t h) {
    std::vector<uint8_t> raw((size_t)w * h * 3u);
    for (uint32_t y = 0; y < h; ++y)
        for (uint32_t x = 0; x < w; ++x) {
            uint8_t* p = raw.data() + ((size_t)y * w + x) * 3u;
            p[0] = (uint8_t)((x * 7u + y * 3u) ^ ((x * y) >> 5));
            p[1] = (uint8_t)((x * 3u + y * 5u) + ((x >> 3) & 15));
            p[2] = (uint8_t)((x + y * 7u) ^ (y >> 4));
        }
    return raw;
}

void write_row(std::ofstream& f, const char* codec, const char* op, uint32_t w, uint32_t h,
               uint64_t raw_bytes, uint64_t stream_bytes, uint64_t alloc_count, uint64_t alloc_bytes,
               uint64_t peak_bytes, uint64_t live_count_end, double ms, const char* note) {
    f << codec << ',' << op << ',' << w << ',' << h << ',' << (uint64_t)w * h << ',' << raw_bytes << ','
      << stream_bytes << ',' << alloc_count << ',' << alloc_bytes << ',' << peak_bytes << ','
      << live_count_end << ',' << ms << ',' << note << '\n';
}

}  // namespace

int main(int argc, char** argv) {
    const std::string out_csv = argc > 1 ? argv[1] : "research/qoi-next/container9/results/workspace_measurements.csv";
    std::ofstream f(out_csv);
    f << "codec,op,width,height,pixels,raw_bytes,stream_bytes,alloc_count,alloc_bytes,peak_live_bytes,"
         "live_allocs_end,time_ms,note\n";

    std::printf("sizeof(qnrgb8::Encoder)=%zu\n", sizeof(qnrgb8::Encoder));
    std::printf("sizeof(qnrgb8::Stats)=%zu sizeof(yuv8::EncodeStats)=%zu sizeof(yuv8::DecodeStats)=%zu\n",
                sizeof(qnrgb8::Stats), sizeof(yuv8::EncodeStats), sizeof(yuv8::DecodeStats));
    std::printf("sizeof(qnc::StreamDecoder)=%zu (contains Rgb8PayloadParser::history[49152] + bitbuf[2048])\n",
                sizeof(qnc::StreamDecoder));
    std::printf("sizeof(yuv9::EncodeStats)=%zu\n", sizeof(yuv9::EncodeStats));

    const uint32_t widths[] = {64, 640, 1920, 4096, 8192, 16384, 65536};
    for (uint32_t w : widths) {
        const uint32_t h = std::max(1u, 1000000u / w);
        // ---- YUV8 ----
        {
            std::vector<uint8_t> raw = make_i420(w, h);
            std::vector<uint8_t> stream; stream.resize(raw.size() * 2u + 4096u);
            CountingSink8 sink(&stream);
            RawSource8 src(raw.data());
            reset_counters(); g_track = true;
            const auto t0 = std::chrono::steady_clock::now();
            yuv8::EncodeStats est;
            try { est = yuv8::encodeI420(w, h, src, sink); } catch (const std::exception& e) { std::printf("enc8 %u: %s\n", w, e.what()); g_track = false; continue; }
            const double ems = ms_since(t0);
            g_track = false;
            const uint64_t alloc_c = g_alloc_count, alloc_b = g_alloc_bytes, peak = g_peak_bytes;
            const size_t stream_len = sink.pos;
            write_row(f, "yuv8", "encode", w, h, raw.size(), stream_len, alloc_c, alloc_b, peak, g_live_count, ems,
                      "PayloadWriter 64KiB + prevRow(w)+curRow(w)");

            std::vector<uint8_t> dec(raw.size(), 0);
            OutSink8 os(dec.data());
            reset_counters(); g_track = true;
            const auto t1 = std::chrono::steady_clock::now();
            try { yuv8::decodeI420(stream.data(), stream_len, os); } catch (const std::exception& e) { std::printf("dec8 %u: %s\n", w, e.what()); g_track = false; continue; }
            const double dms = ms_since(t1);
            g_track = false;
            const uint64_t da_c = g_alloc_count, da_b = g_alloc_bytes, dp = g_peak_bytes;
            const bool eq = os.pos == raw.size() && std::memcmp(dec.data(), raw.data(), raw.size()) == 0;
            write_row(f, "yuv8", "decode", w, h, raw.size(), stream_len, da_c, da_b, dp, g_live_count, dms,
                      eq ? "prevRow(w)+curRow(w); output preallocated caller buffer" : "MISMATCH");
        }
        // ---- YUV9 flags 7 ----
        {
            std::vector<uint8_t> raw = make_i420(w, h);
            std::vector<uint8_t> stream; stream.resize(raw.size() * 2u + 4096u);
            CountingSink9 sink(&stream);
            RawSource9 src(raw.data());
            reset_counters(); g_track = true;
            const auto t0 = std::chrono::steady_clock::now();
            try { yuv9::encodeI420(w, h, 7, src, sink); } catch (const std::exception& e) { std::printf("enc9 %u: %s\n", w, e.what()); g_track = false; continue; }
            const double ems = ms_since(t0);
            g_track = false;
            const uint64_t alloc_c = g_alloc_count, alloc_b = g_alloc_bytes, peak = g_peak_bytes;
            const size_t stream_len = sink.pos;
            write_row(f, "yuv9", "encode", w, h, raw.size(), stream_len, alloc_c, alloc_b, peak, g_live_count, ems,
                      "same 64KiB+2*w row workspace (flags=7)");
            std::vector<uint8_t> dec(raw.size(), 0);
            OutSink9 os(dec.data());
            reset_counters(); g_track = true;
            const auto t1 = std::chrono::steady_clock::now();
            try { yuv9::decodeI420(stream.data(), stream_len, os); } catch (const std::exception& e) { std::printf("dec9 %u: %s\n", w, e.what()); g_track = false; continue; }
            const double dms = ms_since(t1);
            g_track = false;
            const uint64_t da_c = g_alloc_count, da_b = g_alloc_bytes, dp = g_peak_bytes;
            const bool eq = os.pos == raw.size() && std::memcmp(dec.data(), raw.data(), raw.size()) == 0;
            write_row(f, "yuv9", "decode", w, h, raw.size(), stream_len, da_c, da_b, dp, g_live_count, dms,
                      eq ? "same 2*w rows (flags=7)" : "MISMATCH");
        }
        // ---- RGB8 ----
        {
            std::vector<uint8_t> raw = make_rgb(w, h);
            std::vector<uint8_t> stream; stream.reserve(raw.size() * 2u + 4096u);
            qnrgb8::Encoder enc;
            qnrgb8::Sink sink{&stream, rgb_sink_write};
            reset_counters(); g_track = true;
            const auto t0 = std::chrono::steady_clock::now();
            qnrgb8::Status st = enc.begin(sink, w, h);
            for (uint32_t y = 0; st == qnrgb8::OK && y < h; ++y)
                st = enc.push_row(raw.data() + (size_t)y * w * 3u, w * 3u);
            if (st == qnrgb8::OK) st = enc.finish();
            const double ems = ms_since(t0);
            g_track = false;
            const uint64_t alloc_c = g_alloc_count, alloc_b = g_alloc_bytes, peak = g_peak_bytes;
            const char* note = ((uint64_t)w * 3u <= qnrgb8::kCopyUpBudget) ? "fixed 53776B Encoder; COPY_UP enabled"
                                                                             : "fixed 53776B Encoder; COPY_UP disabled by width";
            write_row(f, "rgb8", "encode", w, h, raw.size(), stream.size(), alloc_c, alloc_b, peak, g_live_count, ems, note);
            std::vector<uint8_t> dec(raw.size(), 0);
            size_t raw_len = 0;
            reset_counters(); g_track = true;
            const auto t1 = std::chrono::steady_clock::now();
            qnrgb8::Status ds = qnrgb8::decode(stream.data(), stream.size(), dec.data(), dec.size(), &raw_len, nullptr);
            const double dms = ms_since(t1);
            g_track = false;
            const uint64_t da_c = g_alloc_count, da_b = g_alloc_bytes, dp = g_peak_bytes;
            const bool eq = ds == qnrgb8::OK && raw_len == raw.size() && dec == raw;
            write_row(f, "rgb8", "decode", w, h, raw.size(), stream.size(), da_c, da_b, dp, g_live_count, dms,
                      eq ? "caller raw output (3wh) + 49152B stack history; no heap" : "MISMATCH");
        }
    }
    f.close();
    return 0;
}
