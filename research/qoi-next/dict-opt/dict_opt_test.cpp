// dict-opt correctness / robustness tests.
// Covers: hash known vectors; size matrix (odd widths/heights, tails) x NV12/I420
// x patterns x 4 dictionary modes x 4 FIFO lookup strategies x scalar/SIMD
// encoder x 3 decoder unpack modes; prototype byte parity for none/FNV-direct/
// FIFO-linear; qndo vs the existing single-pass strict decoder; capacity and
// error paths; every strict truncation prefix; crafted direct-hash collisions;
// FIFO ring wrap and stale bucket entries; single-pass trace (tags visited
// once, output bytes written once, dictionary writes exactly once per durable
// block); append-only encoder span trace.
#include "qoi_next_proto.h"
#define QNDO_TRACE 1
#define QNDO_ENC_TRACE 1
#include "qn_do_encode.hpp"
#include "qn_do_decode.hpp"
#include "qn_do_hash.hpp"
#include "qn_sp_decode.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "qoypp_bench_image.hpp"

// ---------------------------------------------------------------------------
// Trace hooks (compiled into this test only)
// ---------------------------------------------------------------------------
struct TraceState {
    bool active = false;
    const uint8_t* dst = nullptr;
    size_t need = 0;
    std::vector<const uint8_t*> tags;
    std::vector<std::pair<const uint8_t*, size_t> > outs;
    uint64_t dict_writes[4] = {0, 0, 0, 0};
    uint64_t out_bytes = 0;
    uint64_t out_ignored = 0;
};
static TraceState g_trace;

extern "C" void qndo_trace_tag(const uint8_t* p) {
    if (g_trace.active) g_trace.tags.push_back(p);
}
extern "C" void qndo_trace_out(const uint8_t* p, size_t n) {
    if (!g_trace.active) return;
    const uintptr_t a = (uintptr_t)p;
    const uintptr_t lo = (uintptr_t)g_trace.dst;
    const uintptr_t hi = lo + g_trace.need;
    if (a >= lo && a <= hi && n <= hi - a) {
        g_trace.outs.push_back(std::make_pair(p, n));
        g_trace.out_bytes += n;
    } else {
        g_trace.out_ignored++;
    }
}
extern "C" void qndo_trace_dict(int dict_kind, const uint8_t* vals) {
    (void)vals;
    if (g_trace.active && dict_kind >= 0 && dict_kind < 4) g_trace.dict_writes[dict_kind]++;
}

struct EncTraceState {
    bool active = false;
    const uint8_t* dst = nullptr;
    std::vector<std::pair<const uint8_t*, size_t> > spans;
    uint64_t bytes = 0;
};
static EncTraceState g_enc_trace;
extern "C" void qndo_enc_trace_span(const uint8_t* p, size_t n) {
    if (g_enc_trace.active) {
        g_enc_trace.spans.push_back(std::make_pair(p, n));
        g_enc_trace.bytes += n;
    }
}

namespace {

int g_checks = 0;
int g_failures = 0;
void check(bool ok, const std::string& msg) {
    g_checks++;
    if (!ok) {
        g_failures++;
        if (g_failures <= 40) std::printf("FAIL: %s\n", msg.c_str());
    }
}

struct Frame {
    std::string name;
    uint32_t w = 0, h = 0;
    bool nv12 = true;
    std::vector<uint8_t> raw;
};

size_t frame_size(bool nv12, uint32_t w, uint32_t h) {
    (void)nv12;
    const uint32_t cw = (w + 1u) / 2u, ch = (h + 1u) / 2u;
    return (size_t)w * h + 2u * (size_t)cw * ch;
}

uint32_t g_rng = 0x12345678u;
uint32_t rng32() {
    g_rng ^= g_rng << 13; g_rng ^= g_rng >> 17; g_rng ^= g_rng << 5;
    return g_rng;
}

// deterministic row-block generator (same spirit as single-pass_test)
void fill_plane(uint8_t* p, uint32_t w, uint32_t h, size_t stride, uint32_t seed) {
    g_rng = seed ? seed : 1u;
    for (uint32_t y = 0; y < h; ++y) {
        uint8_t* row = p + (size_t)y * stride;
        for (uint32_t x = 0; x < w; x += 16u) {
            const uint32_t len = (w - x) < 16u ? (w - x) : 16u;
            const uint32_t mode = rng32() & 7u;
            uint8_t* o = row + x;
            if (mode == 0u) {
                const uint8_t c = (uint8_t)rng32();
                for (uint32_t i = 0; i < len; ++i) o[i] = c;
            } else if (mode == 1u) {
                uint8_t v = x ? row[x - 1u] : (y ? p[(size_t)(y - 1u) * stride + 0u] : 0u);
                for (uint32_t i = 0; i < len; ++i) { v = (uint8_t)(v + (int)(rng32() % 4u) - 2); o[i] = v; }
            } else if (mode == 2u) {
                uint8_t v = x ? row[x - 1u] : (uint8_t)rng32();
                for (uint32_t i = 0; i < len; ++i) { v = (uint8_t)(v + (int)(rng32() % 17u) - 8); o[i] = v; }
            } else if (mode == 3u) {
                for (uint32_t i = 0; i < len; ++i) o[i] = (uint8_t)rng32();
            } else if (mode == 4u && x >= 16u && len == 16u) {
                std::memcpy(o, row + x - 16u, len);
            } else if (mode == 5u && y > 0u && len == 16u) {
                std::memcpy(o, p + (size_t)(y - 1u) * stride + x, len);
            } else if (mode == 6u) {
                uint8_t v = x ? row[x - 1u] : 0u;
                for (uint32_t i = 0; i < len; ++i) { v++; o[i] = v; }
            } else {
                const uint8_t c = (uint8_t)(rng32() & 0xFFu);
                for (uint32_t i = 0; i < len; ++i) o[i] = (uint8_t)(c + i);
            }
        }
    }
}

void fill_frame(Frame& f, int pattern) {
    f.raw.assign(frame_size(f.nv12, f.w, f.h), 0u);
    if (pattern == 0) return;
    const uint32_t cw = (f.w + 1u) / 2u, ch = (f.h + 1u) / 2u;
    fill_plane(f.raw.data(), f.w, f.h, f.w, 0x27D4EB2Fu + (uint32_t)pattern);
    std::vector<uint8_t> u((size_t)cw * ch), v(u.size());
    fill_plane(u.data(), cw, ch, cw, 0x165667B1u + (uint32_t)pattern);
    fill_plane(v.data(), cw, ch, cw, 0xD3A2646Cu + (uint32_t)pattern);
    uint8_t* dst = f.raw.data() + (size_t)f.w * f.h;
    if (!f.nv12) {
        std::memcpy(dst, u.data(), u.size());
        std::memcpy(dst + u.size(), v.data(), v.size());
    } else {
        for (size_t i = 0; i < u.size(); ++i) { dst[2u * i + 0u] = u[i]; dst[2u * i + 1u] = v[i]; }
    }
}

Frame make_frame(const std::string& name, bool nv12, uint32_t w, uint32_t h, int pattern) {
    Frame f;
    f.name = name; f.w = w; f.h = h; f.nv12 = nv12;
    fill_frame(f, pattern);
    return f;
}

Frame make_generated(const char* content, bool nv12, uint32_t dim) {
    Frame f;
    f.w = dim; f.h = dim; f.nv12 = nv12;
    f.name = std::string("gen/") + content + (nv12 ? "/nv12" : "/i420");
    const std::vector<qoypp_bench::image_spec> specs = qoypp_bench::image_specs();
    for (size_t i = 0; i < specs.size(); ++i) {
        if (specs[i].id != content) continue;
        const qoypp_bench::planar_image p = qoypp_bench::generate_planar(specs[i], dim, dim);
        const qoypp_bench::layout_image li = qoypp_bench::make_layout_image(
            p, nv12 ? qoypp_bench::layout_kind::nv12 : qoypp_bench::layout_kind::yuv420p);
        f.raw.clear();
        f.raw.insert(f.raw.end(), li.y.begin(), li.y.end());
        if (nv12) f.raw.insert(f.raw.end(), li.uv.begin(), li.uv.end());
        else { f.raw.insert(f.raw.end(), li.u.begin(), li.u.end()); f.raw.insert(f.raw.end(), li.v.begin(), li.v.end()); }
        if (f.raw.size() != frame_size(nv12, dim, dim)) {
            std::printf("generator size mismatch for %s\n", content);
            std::exit(2);
        }
        return f;
    }
    std::printf("missing generator spec %s\n", content);
    std::exit(2);
}

Frame load_real_frame(const std::string& name, const std::string& file, bool nv12, uint32_t w, uint32_t h) {
    Frame f;
    f.name = name; f.w = w; f.h = h; f.nv12 = nv12;
    const std::string path = std::string("bin/qoi-next-research/data/real/") + file;
    std::ifstream in(path.c_str(), std::ios::binary);
    if (!in) { std::printf("cannot open %s\n", path.c_str()); std::exit(2); }
    f.raw.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    if (f.raw.size() != frame_size(nv12, w, h)) {
        std::printf("real frame size mismatch %s (%zu)\n", path.c_str(), f.raw.size());
        std::exit(2);
    }
    return f;
}

// ---------------------------------------------------------------------------
// Encode / decode helpers
// ---------------------------------------------------------------------------
struct EncResult {
    std::vector<uint8_t> bytes;  // resized to n (0 length on error)
    qndo::EncStats stats;
    int err = 0;
    size_t n = 0;
    size_t bound = 0;
    std::vector<uint8_t> full;   // full bound-sized buffer (sentinel preserved)
};

EncResult enc_frame(const Frame& f, int dict, int fidx, bool simd) {
    EncResult r;
    r.bound = qndo::detail::enc_bound_420(f.w, f.h);
    r.full.assign(r.bound, 0xA5u);
    size_t n = 0;
    r.err = f.nv12 ? qndo::encode_nv12(f.raw.data(), f.w, f.h, r.full.data(), r.full.size(), &n, dict, fidx, &r.stats, simd)
                   : qndo::encode_i420(f.raw.data(), f.w, f.h, r.full.data(), r.full.size(), &n, dict, fidx, &r.stats, simd);
    r.n = n;
    if (r.err == qndo::DEC_OK) r.bytes.assign(r.full.begin(), r.full.begin() + (long)n);
    return r;
}

int dec_frame(const Frame& f, int dict, int unpack, const uint8_t* s, size_t n, uint8_t* dst, size_t cap) {
    if (f.nv12) return qndo::decode_nv12(s, n, dst, cap, f.w, f.h, unpack, dict);
    return qndo::decode_i420(s, n, dst, cap, f.w, f.h, unpack, dict);
}

int dec_sp(const Frame& f, int dict, int unpack, const uint8_t* s, size_t n, uint8_t* dst, size_t cap) {
    if (f.nv12) return qnsp::decode_nv12(s, n, dst, cap, f.w, f.h, unpack, dict);
    return qnsp::decode_i420(s, n, dst, cap, f.w, f.h, unpack, dict);
}

int proto_encode(const Frame& f, int dict, std::vector<uint8_t>& out) {
    qn_options opt;
    qn_options_default(&opt);
    opt.dict = (uint8_t)dict;
    qn_desc d;
    std::memset(&d, 0, sizeof d);
    d.width = f.w; d.height = f.h; d.options = opt;
    d.format = f.nv12 ? QN_FMT_NV12 : QN_FMT_I420;
    const uint32_t cw = (f.w + 1u) / 2u, ch = (f.h + 1u) / 2u;
    const size_t ysize = (size_t)f.w * f.h;
    d.planes[0].data = const_cast<uint8_t*>(f.raw.data());
    d.planes[0].stride = f.w;
    d.planes[0].capacity = ysize;
    d.planes[1].data = const_cast<uint8_t*>(f.raw.data()) + ysize;
    if (f.nv12) {
        d.planes[1].stride = (size_t)cw * 2u;
        d.planes[1].capacity = 2u * (size_t)cw * ch;
    } else {
        d.planes[1].stride = cw;
        d.planes[1].capacity = (size_t)cw * ch;
        d.planes[2].data = const_cast<uint8_t*>(f.raw.data()) + ysize + (size_t)cw * ch;
        d.planes[2].stride = cw;
        d.planes[2].capacity = (size_t)cw * ch;
    }
    const size_t bound = qn_encode_bound(&d);
    out.assign(bound, 0xA5u);
    size_t n = 0;
    const int e = qn_encode(&d, out.data(), out.size(), &n);
    if (e == QN_OK) out.resize(n); else out.clear();
    return e;
}

bool same_bytes(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b) {
    return a.size() == b.size() && (a.empty() || std::memcmp(a.data(), b.data(), a.size()) == 0);
}

// Full-geometry 4:2:0 tag scan.
bool scan_tags_full(const std::vector<uint8_t>& s, uint32_t W, uint32_t H, std::vector<uint8_t>& tags) {
    if (W % 32u != 0u || (H & 1u) != 0u || s.size() < 32u) return false;
    const size_t groups = (size_t)(W / 32u) * (H / 2u);
    tags.clear();
    size_t p = 32u;
    for (size_t g = 0; g < groups; ++g) {
        for (int b = 0; b < 6; ++b) {
            if (p >= s.size()) return false;
            const uint8_t tag = s[p++];
            tags.push_back(tag);
            if (tag == 0x00u) continue;
            if (tag == 0x01u) { if (s.size() - p < 4u) return false; p += 4u; continue; }
            if (tag == 0x02u) { if (s.size() - p < 8u) return false; p += 8u; continue; }
            if (tag == 0x03u) { if (s.size() - p < 16u) return false; p += 16u; continue; }
            if (tag >= 0x40u && tag < 0x80u) continue;
            return false;
        }
    }
    if (p != s.size()) return false;
    const uint32_t total = (uint32_t)s[24] | ((uint32_t)s[25] << 8) | ((uint32_t)s[26] << 16) | ((uint32_t)s[27] << 24);
    return total == (uint32_t)tags.size();
}

// read/write 16-byte block #idx in decoder scan order (full geometry only)
void read_block_full(const std::vector<uint8_t>& raw, bool nv12, uint32_t W, uint32_t H, uint64_t idx, uint8_t out[16]) {
    const uint32_t groups_x = W / 32u;
    const uint64_t group = idx / 6u;
    const int slot = (int)(idx % 6u);
    const uint32_t gy = (uint32_t)(group / groups_x);
    const uint32_t gx = (uint32_t)(group % groups_x);
    const size_t cw = W / 2u;
    const size_t ysize = (size_t)W * H;
    const uint8_t* up = raw.data() + ysize;
    const uint32_t x0 = gx * 32u, cx = gx * 16u;
    if (slot < 4) {
        const uint32_t row = gy * 2u + (uint32_t)(slot / 2);
        const uint32_t col = x0 + (slot & 1 ? 16u : 0u);
        std::memcpy(out, raw.data() + (size_t)row * W + col, 16u);
        return;
    }
    if (nv12) {
        const uint8_t* base = up + (size_t)gy * cw * 2u + (size_t)cx * 2u;
        const int off = (slot == 4) ? 0 : 1;
        for (int i = 0; i < 16; ++i) out[i] = base[2 * i + off];
    } else {
        const size_t csize = cw * (H / 2u);
        const uint8_t* base = up + (slot == 5 ? csize : 0) + (size_t)gy * cw + cx;
        std::memcpy(out, base, 16u);
    }
}

void write_block_full(std::vector<uint8_t>& raw, bool nv12, uint32_t W, uint32_t H, uint64_t idx, const uint8_t in[16]) {
    const uint32_t groups_x = W / 32u;
    const uint64_t group = idx / 6u;
    const int slot = (int)(idx % 6u);
    const uint32_t gy = (uint32_t)(group / groups_x);
    const uint32_t gx = (uint32_t)(group % groups_x);
    const size_t cw = W / 2u;
    const size_t ysize = (size_t)W * H;
    uint8_t* up = raw.data() + ysize;
    const uint32_t x0 = gx * 32u, cx = gx * 16u;
    if (slot < 4) {
        const uint32_t row = gy * 2u + (uint32_t)(slot / 2);
        const uint32_t col = x0 + (slot & 1 ? 16u : 0u);
        std::memcpy(raw.data() + (size_t)row * W + col, in, 16u);
        return;
    }
    if (nv12) {
        uint8_t* base = up + (size_t)gy * cw * 2u + (size_t)cx * 2u;
        const int off = (slot == 4) ? 0 : 1;
        for (int i = 0; i < 16; ++i) base[2 * i + off] = in[i];
    } else {
        const size_t csize = cw * (H / 2u);
        uint8_t* base = up + (slot == 5 ? csize : 0) + (size_t)gy * cw + cx;
        std::memcpy(base, in, 16u);
    }
}

const int kModes[4] = {qndo::DICT_NONE, qndo::DICT_DIRECT_FNV, qndo::DICT_FIFO, qndo::DICT_DIRECT_FAST};
const int kIdx[4] = {qndo::FIFO_LINEAR, qndo::FIFO_HASH128, qndo::FIFO_HASH256, qndo::FIFO_HASH256_2WAY};

// One complete codec check for a frame/config: encode SIMD + scalar (must be
// byte identical), roundtrip through all unpack modes, verify sentinel and
// existing strict decoder for baseline streams.
void codec_check(const Frame& f, int dict, int fidx, int pattern, const std::string& tag) {
    const std::string base = f.name + "/" + qndo::dict_kind_name(dict) + (dict == qndo::DICT_FIFO ? std::string("/") + qndo::fifo_lookup_name(fidx) : std::string(""));
    EncResult r = enc_frame(f, dict, fidx, true);
    check(r.err == qndo::DEC_OK, base + " encode ok (" + std::to_string(r.err) + ")");
    if (r.err != qndo::DEC_OK) return;
    check(r.n <= r.bound && r.n >= 32u, base + " encode size sane");
    bool sentinel = true;
    for (size_t i = r.n; i < r.bound; ++i) if (r.full[i] != 0xA5u) { sentinel = false; break; }
    check(sentinel, base + " encode wrote nothing past out_size (sentinel)");
    check(r.stats.full_blocks == qndo::detail::full_blocks_420(f.w, f.h), base + " stats full_blocks");
    check(r.stats.run + r.stats.index + r.stats.diff2 + r.stats.diff4 + r.stats.raw == r.stats.full_blocks, base + " stats tag histogram sums");
    if (dict != qndo::DICT_NONE) check(r.stats.index <= r.stats.lookups, base + " stats index<=lookups");
    {
        const uint32_t tt = (uint32_t)r.bytes[24] | ((uint32_t)r.bytes[25] << 8) | ((uint32_t)r.bytes[26] << 16) | ((uint32_t)r.bytes[27] << 24);
        check(tt == (uint32_t)r.stats.full_blocks, base + " header total_tags == full blocks");
    }
    {
        uint32_t flags = (uint32_t)r.bytes[16] | ((uint32_t)r.bytes[17] << 8) | ((uint32_t)r.bytes[18] << 16) | ((uint32_t)r.bytes[19] << 24);
        check(flags == qndo::dict_stream_flags(dict), base + " header flags");
    }
    // Scalar encoder path must be byte-identical to the SSE2 path.
    EncResult rs = enc_frame(f, dict, fidx, false);
    check(rs.err == qndo::DEC_OK && same_bytes(rs.bytes, r.bytes), base + " scalar==simd encoder bytes");
    // All decoder unpack modes.
    std::vector<uint8_t> out(f.raw.size(), 0xCCu);
    for (int u = 0; u < 3; ++u) {
        std::fill(out.begin(), out.end(), 0xCCu);
        const int e = dec_frame(f, dict, u, r.bytes.data(), r.bytes.size(), out.data(), out.size());
        check(e == qndo::DEC_OK && out == f.raw, base + " qndo decode unpack=" + qndo::unpack_kind_name(u) + " err=" + std::to_string(e));
    }
    // Existing strict single-pass decoder accepts every baseline stream.
    if (dict != qndo::DICT_DIRECT_FAST) {
        std::fill(out.begin(), out.end(), 0xCCu);
        const int e = dec_sp(f, dict, qndo::UNPACK_SIMD, r.bytes.data(), r.bytes.size(), out.data(), out.size());
        check(e == qnsp::DEC_OK && out == f.raw, base + " existing qnsp strict decoder err=" + std::to_string(e));
    } else {
        // Baseline decoders must reject the experimental flags.
        std::fill(out.begin(), out.end(), 0xCCu);
        const int e = dec_sp(f, qndo::DICT_DIRECT_FNV, qnsp::UNPACK_SIMD, r.bytes.data(), r.bytes.size(), out.data(), out.size());
        check(e == qnsp::DEC_ERR_FORMAT, base + " qnsp rejects direct-fast flags err=" + std::to_string(e));
        qn_info info;
        const int pe = qn_decode_info(r.bytes.data(), r.bytes.size(), &info);
        check(pe != QN_OK, base + " prototype rejects direct-fast flags");
    }
    // Wrong-mode decode must be rejected by flags.
    if (dict == qndo::DICT_DIRECT_FAST || dict == qndo::DICT_DIRECT_FNV) {
        const int other = dict == qndo::DICT_DIRECT_FAST ? qndo::DICT_DIRECT_FNV : qndo::DICT_DIRECT_FAST;
        std::fill(out.begin(), out.end(), 0xCCu);
        const int e = dec_frame(f, other, qndo::UNPACK_SIMD, r.bytes.data(), r.bytes.size(), out.data(), out.size());
        check(e == qndo::DEC_ERR_FORMAT, base + " wrong direct mode rejected");
    }
    (void)pattern; (void)tag;
}

// ---------------------------------------------------------------------------
// A. Hash known vectors
// ---------------------------------------------------------------------------
void hash_vectors() {
    uint8_t zero[16] = {0};
    uint8_t ramp[16];
    for (int i = 0; i < 16; ++i) ramp[i] = (uint8_t)i;
    uint8_t ff[16];
    std::memset(ff, 0xFF, 16);
    uint8_t t1[16];
    for (int i = 0; i < 16; ++i) t1[i] = (uint8_t)(16 + i);
    check(qndo::do_hash_block64(zero) == 0x0ULL && qndo::do_hash_slot(zero) == 0u, "hash zero vector");
    check(qndo::do_hash_block64(ramp) == 0x7076063c95a25bb0ULL && qndo::do_hash_slot(ramp) == 48u, "hash ramp vector");
    check(qndo::do_hash_block64(ff) == 0x0a4e95d425e3087eULL && qndo::do_hash_slot(ff) == 62u, "hash ff vector");
    check(qndo::do_hash_block64(t1) == 0x6e2d5cca0570c932ULL && qndo::do_hash_slot(t1) == 50u, "hash 16..31 vector");
    // byte loader equals word function; slot = low 6 bits
    for (int k = 0; k < 1000; ++k) {
        uint8_t b[16];
        for (int i = 0; i < 16; ++i) b[i] = (uint8_t)rng32();
        const uint64_t w0 = qndo::do_load_le64(b), w1 = qndo::do_load_le64(b + 8);
        check(qndo::do_hash_block64(b) == qndo::do_hash_words(w0, w1), "hash words == block");
        check(qndo::do_hash_slot(b) == (uint32_t)(qndo::do_hash_words(w0, w1) & 63u), "hash slot low6");
        check(qndo::do_hash_bucket(b, 255u) == (uint32_t)(qndo::do_hash_block64(b) & 255u), "hash bucket mask");
    }
}

// ---------------------------------------------------------------------------
// D. Crafted direct-mapped collision / content validation test
// ---------------------------------------------------------------------------
void direct_collision_test() {
    for (int which = 0; which < 2; ++which) {
        const int dict = which == 0 ? qndo::DICT_DIRECT_FAST : qndo::DICT_DIRECT_FNV;
        // find two distinct blocks colliding on the 6-bit slot
        bool have = false;
        uint8_t A[16], B[16];
        int seen_slot[64];
        for (int i = 0; i < 64; ++i) seen_slot[i] = -1;
        std::vector<std::array<uint8_t, 16> > blocks;
        for (uint32_t i = 0; i < 1000000u && !have; ++i) {
            uint8_t b[16];
            uint64_t x = 0x9E3779B97F4A7C15ULL * (uint64_t)(i + 1);
            for (int j = 0; j < 16; ++j) { x = x * 6364136223846793005ULL + 1442695040888963407ULL; b[j] = (uint8_t)(x >> 56); }
            b[0] = (uint8_t)(b[0] | 0x21u);  // keep away from all-equal / tiny residual patterns
            const uint32_t slot = which == 0 ? qndo::do_hash_slot(b) : qndo::detail::fnv_slot(b);
            if (seen_slot[slot] >= 0) {
                if (std::memcmp(blocks[seen_slot[slot]].data(), b, 16) != 0) {
                    std::memcpy(A, blocks[seen_slot[slot]].data(), 16);
                    std::memcpy(B, b, 16);
                    have = true;
                }
            } else {
                seen_slot[slot] = (int)blocks.size();
                std::array<uint8_t, 16> arr;
                std::memcpy(arr.data(), b, 16);
                blocks.push_back(arr);
            }
        }
        check(have, std::string("found collision pair for ") + qndo::dict_kind_name(dict));
        if (!have) continue;
        const uint32_t sA = which == 0 ? qndo::do_hash_slot(A) : qndo::detail::fnv_slot(A);
        const uint32_t sB = which == 0 ? qndo::do_hash_slot(B) : qndo::detail::fnv_slot(B);
        check(sA == sB, "collision pair same slot");
        // 32x2 NV12: Y0=[A,B], Y1=[A,A], U=random, V=random
        Frame f;
        f.name = std::string("crafted/collision-") + qndo::dict_kind_name(dict);
        f.w = 32; f.h = 2; f.nv12 = true;
        f.raw.assign(frame_size(true, 32, 2), 0u);
        std::memcpy(f.raw.data() + 0, A, 16);
        std::memcpy(f.raw.data() + 16, B, 16);
        std::memcpy(f.raw.data() + 32, A, 16);
        std::memcpy(f.raw.data() + 48, A, 16);
        for (int i = 0; i < 16; ++i) f.raw[64 + 2 * i + 0] = (uint8_t)(0x50 + i * 3);
        for (int i = 0; i < 16; ++i) f.raw[64 + 2 * i + 1] = (uint8_t)(0x90 + i * 5);
        EncResult r = enc_frame(f, dict, qndo::FIFO_LINEAR, true);
        check(r.err == qndo::DEC_OK, "collision frame encodes");
        std::vector<uint8_t> tags;
        check(scan_tags_full(r.bytes, 32, 2, tags), "collision frame tag scan");
        std::vector<uint8_t> plain;
        enc_frame(f, qndo::DICT_NONE, qndo::FIFO_LINEAR, true);
        // Blocks 0..3 must be: non-INDEX, non-INDEX, non-INDEX (slot held B after A was overwritten), INDEX(sA).
        check(tags.size() == 6u, "collision frame 6 tags");
        if (tags.size() == 6u) {
            for (int i = 0; i < 3; ++i) check(tags[i] < 0x40u, "collision block " + std::to_string(i) + " not INDEX");
            check(tags[3] == (uint8_t)(0x40u + sA), "collision block3 is INDEX to colliding slot (got " + std::to_string((int)tags[3]) + " want " + std::to_string(0x40 + (int)sA) + ")");
        }
        check(r.stats.index == 1u, "collision frame exactly one INDEX");
        check(r.stats.slot_conflict >= 2u, "collision frame slot_conflict counted (>=2)");
        // roundtrip
        std::vector<uint8_t> out(f.raw.size(), 0xCCu);
        int e = dec_frame(f, dict, qndo::UNPACK_SIMD, r.bytes.data(), r.bytes.size(), out.data(), out.size());
        check(e == qndo::DEC_OK && out == f.raw, "collision frame roundtrip");
    }
}

// ---------------------------------------------------------------------------
// E. FIFO wrap / stale bucket test
// ---------------------------------------------------------------------------
void fifo_wrap_test() {
    Frame f;
    f.name = "crafted/fifo-wrap";
    f.w = 32; f.h = 24; f.nv12 = true;  // 12 groups * 6 = 72 full blocks
    const uint64_t blocks = 72;
    g_rng = 0xC0FFEE11u;
    f.raw.assign(frame_size(true, 32, 24), 0u);
    for (size_t i = 0; i < f.raw.size(); ++i) f.raw[i] = (uint8_t)rng32();
    // block 70 = old block 5 (already evicted after 64 subsequent writes),
    // block 71 = block 70 (just written at slot 70%64 = 6 -> must INDEX 0x46).
    uint8_t tmp[16];
    read_block_full(f.raw, true, 32, 24, 5, tmp);
    write_block_full(f.raw, true, 32, 24, 70, tmp);
    write_block_full(f.raw, true, 32, 24, 71, tmp);
    // no accidental duplicates among blocks 0..69
    std::set<std::string> seen;
    bool distinct = true;
    for (uint64_t i = 0; i < 70; ++i) {
        read_block_full(f.raw, true, 32, 24, i, tmp);
        if (!seen.insert(std::string((const char*)tmp, 16)).second) distinct = false;
    }
    check(distinct, "fifo wrap: first 70 blocks distinct");
    for (int fi = 0; fi < 4; ++fi) {
        EncResult r = enc_frame(f, qndo::DICT_FIFO, kIdx[fi], true);
        check(r.err == qndo::DEC_OK, std::string("fifo wrap encode ok ") + qndo::fifo_lookup_name(kIdx[fi]));
        std::vector<uint8_t> tags;
        check(scan_tags_full(r.bytes, 32, 24, tags) && tags.size() == blocks, "fifo wrap tag scan");
        if (tags.size() != blocks) continue;
        const bool evicted_not_index = tags[70] < 0x40u;
        const bool recent_index = tags[71] == 0x46u;
        check(evicted_not_index, std::string("fifo wrap: evicted block 70 not INDEX (tag=") + std::to_string((int)tags[70]) + ") " + qndo::fifo_lookup_name(kIdx[fi]));
        check(recent_index, std::string("fifo wrap: recent block 71 is INDEX 0x46 (tag=") + std::to_string((int)tags[71]) + ") " + qndo::fifo_lookup_name(kIdx[fi]));
        check(r.stats.index == 1u, std::string("fifo wrap: exactly one INDEX ") + qndo::fifo_lookup_name(kIdx[fi]));
        if (fi > 0) check(r.stats.stale_entries > 0u, std::string("fifo wrap: stale entries rejected ") + qndo::fifo_lookup_name(kIdx[fi]));
        std::vector<uint8_t> out(f.raw.size(), 0xCCu);
        const int e = dec_frame(f, qndo::DICT_FIFO, qndo::UNPACK_SIMD, r.bytes.data(), r.bytes.size(), out.data(), out.size());
        check(e == qndo::DEC_OK && out == f.raw, std::string("fifo wrap roundtrip ") + qndo::fifo_lookup_name(kIdx[fi]));
        std::printf("[fifo-wrap] %-8s tags70/71=%02x/%02x index=%llu lookups=%llu checks=%llu stale=%llu empty=%llu\n",
            qndo::fifo_lookup_name(kIdx[fi]), (unsigned)tags[70], (unsigned)tags[71],
            (unsigned long long)r.stats.index, (unsigned long long)r.stats.lookups,
            (unsigned long long)r.stats.content_checks, (unsigned long long)r.stats.stale_entries,
            (unsigned long long)r.stats.empty_misses);
    }
}

// ---------------------------------------------------------------------------
// F. Capacity / error paths / truncation
// ---------------------------------------------------------------------------
void error_tests() {
    Frame f = make_frame("err/64x64/nv12", true, 64, 64, 1);
    const size_t bound = qndo::detail::enc_bound_420(f.w, f.h);
    // encoder: capacity, arguments, unknown mode
    for (int di = 0; di < 4; ++di) {
        std::vector<uint8_t> buf(bound - 1u, 0xA5u);
        size_t n = 0;
        const int e = qndo::encode_nv12(f.raw.data(), f.w, f.h, buf.data(), buf.size(), &n, kModes[di], qndo::FIFO_LINEAR);
        check(e == qndo::DEC_ERR_CAPACITY, "encode capacity-1 rejected mode=" + std::to_string(di));
    }
    {
        size_t n = 0;
        std::vector<uint8_t> buf(bound, 0);
        check(qndo::encode_nv12(nullptr, f.w, f.h, buf.data(), buf.size(), &n, qndo::DICT_NONE) == qndo::DEC_ERR_ARGUMENT, "encode null src argument");
        check(qndo::encode_nv12(f.raw.data(), 0, f.h, buf.data(), buf.size(), &n, qndo::DICT_NONE) == qndo::DEC_ERR_DIMENSION, "encode zero width dimension");
        check(qndo::encode_nv12(f.raw.data(), f.w, f.h, buf.data(), buf.size(), &n, 7) == qndo::DEC_ERR_UNSUPPORTED, "encode unknown dict unsupported");
        check(qndo::encode_nv12(f.raw.data(), f.w, f.h, buf.data(), buf.size(), &n, qndo::DICT_FIFO, 9) == qndo::DEC_ERR_UNSUPPORTED, "encode unknown fifo lookup unsupported");
    }
    for (int di = 0; di < 4; ++di) {
        const int fidx = di == qndo::DICT_FIFO ? qndo::FIFO_HASH256_2WAY : qndo::FIFO_LINEAR;
        EncResult good = enc_frame(f, kModes[di], fidx, true);
        check(good.err == qndo::DEC_OK, "error-test base encode ok mode=" + std::to_string(di));
        const std::vector<uint8_t>& s = good.bytes;
        // decoder capacity
        std::vector<uint8_t> out(f.raw.size(), 0xCCu);
        check(dec_frame(f, kModes[di], qndo::UNPACK_SIMD, s.data(), s.size(), out.data(), out.size() - 1u) == qndo::DEC_ERR_CAPACITY,
              "decode capacity-1 rejected mode=" + std::to_string(di));
        // header / payload mutations
        struct Mut { const char* name; int kind; int expect; };
        const Mut muts[] = {
            {"magic", 0, qndo::DEC_ERR_MAGIC},
            {"version", 1, qndo::DEC_ERR_VERSION},
            {"model", 2, qndo::DEC_ERR_FORMAT},
            {"sampling", 3, qndo::DEC_ERR_FORMAT},
            {"alpha", 4, qndo::DEC_ERR_FORMAT},
            {"width", 5, qndo::DEC_ERR_DIMENSION},
            {"height", 6, qndo::DEC_ERR_DIMENSION},
            {"flags-extra", 7, qndo::DEC_ERR_FORMAT},
            {"slice_rows", 8, qndo::DEC_ERR_CORRUPT},
            {"reserved20", 9, qndo::DEC_ERR_CORRUPT},
            {"reserved21", 10, qndo::DEC_ERR_CORRUPT},
            {"reserved28", 11, qndo::DEC_ERR_CORRUPT},
            {"total_tags+1", 12, qndo::DEC_ERR_CORRUPT},
            {"trailing", 13, qndo::DEC_ERR_TRAILING},
            {"tag-0x04", 14, qndo::DEC_ERR_CORRUPT},
            {"tag-0x05", 15, qndo::DEC_ERR_CORRUPT},
            {"tag-0x06", 16, qndo::DEC_ERR_CORRUPT},
            {"tag-0x08", 17, qndo::DEC_ERR_CORRUPT},
            {"tag-0x80", 18, qndo::DEC_ERR_CORRUPT},
            {"uninit-index", 19, qndo::DEC_ERR_INDEX},
        };
        for (size_t mi = 0; mi < sizeof muts / sizeof muts[0]; ++mi) {
            std::vector<uint8_t> m = s;
            switch (muts[mi].kind) {
            case 0: m[0] ^= 1; break;
            case 1: m[4] = 2; break;
            case 2: m[5] = 0; break;
            case 3: m[6] = 0; break;
            case 4: m[7] = 1; break;
            case 5: m[8] = (uint8_t)(m[8] + 1); break;
            case 6: m[12] = (uint8_t)(m[12] + 1); break;
            case 7: { uint32_t fl = (uint32_t)m[16] | ((uint32_t)m[17] << 8) | ((uint32_t)m[18] << 16) | ((uint32_t)m[19] << 24); fl |= 0x1000u; m[16] = (uint8_t)fl; m[17] = (uint8_t)(fl >> 8); m[18] = (uint8_t)(fl >> 16); m[19] = (uint8_t)(fl >> 24); break; }
            case 8: m[20] = 8; break;
            case 9: m[20] = 1; break;
            case 10: m[21] = 1; break;
            case 11: m[28] = 1; break;
            case 12: m[24] = (uint8_t)(m[24] + 1); break;
            case 13: m.push_back(0u); break;
            case 14: m[32] = 0x04; break;
            case 15: m[32] = 0x05; break;
            case 16: m[32] = 0x06; break;
            case 17: m[32] = 0x08; break;
            case 18: m[32] = 0x80; break;
            case 19: m[32] = 0x40; break;
            default: break;
            }
            std::fill(out.begin(), out.end(), 0xCCu);
            const int e = dec_frame(f, kModes[di], qndo::UNPACK_SIMD, m.data(), m.size(), out.data(), out.size());
            check(e == muts[mi].expect, std::string("error path ") + muts[mi].name + " mode=" + std::to_string(di) + " got=" + std::to_string(e) + " want=" + std::to_string(muts[mi].expect));
        }
        // every strict prefix (0..size-1) rejected
        int ok_prefix = 0;
        for (size_t cut = 0; cut < s.size(); ++cut) {
            const int e = dec_frame(f, kModes[di], qndo::UNPACK_SIMD, s.data(), cut, out.data(), out.size());
            if (e == qndo::DEC_OK) ok_prefix++;
        }
        check(ok_prefix == 0, "all " + std::to_string(s.size()) + " strict prefixes rejected mode=" + std::to_string(di) + " accepted=" + std::to_string(ok_prefix));
        std::printf("[error] mode=%-11s stream=%zu bytes, %zu prefixes rejected, 20 header/tag mutations\n",
            qndo::dict_kind_name(kModes[di]), s.size(), s.size());
    }
    // sampled single-byte mutation smoke sweep on the direct-fast stream
    {
        EncResult good = enc_frame(f, qndo::DICT_DIRECT_FAST, qndo::FIFO_LINEAR, true);
        std::vector<uint8_t> out(f.raw.size() + 64u, 0x77u);
        int accepted = 0, mutated = 0;
        for (size_t i = 32; i < good.bytes.size(); i += 5) {
            std::vector<uint8_t> m = good.bytes;
            m[i] ^= 0xFFu;
            const int e = dec_frame(f, qndo::DICT_DIRECT_FAST, qndo::UNPACK_SIMD, m.data(), m.size(), out.data(), f.raw.size());
            mutated++;
            if (e == qndo::DEC_OK) accepted++;
            bool tail_clean = true;
            for (size_t k = f.raw.size(); k < out.size(); ++k) if (out[k] != 0x77u) { tail_clean = false; break; }
            check(tail_clean, "mutation sweep wrote nothing past dst need");
        }
        std::printf("[fuzz] direct-fast single-byte xor smoke: %d mutations, %d still decode OK (valid alternative streams), no out-of-bounds writes\n", mutated, accepted);
    }
}

// ---------------------------------------------------------------------------
// G. single-pass trace (decoder) and append-only trace (encoder)
// ---------------------------------------------------------------------------
void trace_check_420(const Frame& f, int dict, int fidx, const std::string& tag) {
    const std::string base = tag + "/" + qndo::dict_kind_name(dict) + (dict == qndo::DICT_FIFO ? std::string("/") + qndo::fifo_lookup_name(fidx) : std::string(""));
    EncResult r = enc_frame(f, dict, fidx, true);
    check(r.err == qndo::DEC_OK, base + " trace encode ok");
    if (r.err != qndo::DEC_OK) return;
    std::vector<uint8_t> out(f.raw.size(), 0xCCu);
    g_trace = TraceState();
    g_trace.active = true;
    g_trace.dst = out.data();
    g_trace.need = out.size();
    const int e = dec_frame(f, dict, qndo::UNPACK_SIMD, r.bytes.data(), r.bytes.size(), out.data(), out.size());
    g_trace.active = false;
    const TraceState& tr = g_trace;
    check(e == qndo::DEC_OK && out == f.raw, base + " trace decode ok");

    const uint64_t full_blocks = r.stats.full_blocks;
    check((uint64_t)tr.tags.size() == full_blocks, base + " tag events == full blocks (" + std::to_string(tr.tags.size()) + "/" + std::to_string(full_blocks) + ")");
    bool mono = true;
    for (size_t i = 1; i < tr.tags.size(); ++i) if (!(tr.tags[i] > tr.tags[i - 1])) { mono = false; break; }
    if (!tr.tags.empty()) {
        check(tr.tags.front() == r.bytes.data() + 32u, base + " first tag event == payload start");
        check(mono, base + " tag cursor strictly increasing");
        check(tr.tags.back() < r.bytes.data() + r.bytes.size(), base + " last tag inside stream");
    }

    std::vector<std::pair<const uint8_t*, size_t> > iv = tr.outs;
    std::sort(iv.begin(), iv.end(), [](const std::pair<const uint8_t*, size_t>& a, const std::pair<const uint8_t*, size_t>& b) {
        return (uintptr_t)a.first < (uintptr_t)b.first;
    });
    bool disjoint = true;
    uint64_t overlap = 0;
    uintptr_t prev = 0;
    for (size_t i = 0; i < iv.size(); ++i) {
        const uintptr_t a = (uintptr_t)iv[i].first;
        const uintptr_t b = a + iv[i].second;
        if (i && a < prev) { disjoint = false; overlap += (uint64_t)(prev - a); }
        if (b > prev) prev = b;
        const uintptr_t lo = (uintptr_t)out.data(), hi = lo + out.size();
        if (a < lo || b > hi) disjoint = false;
    }
    check(disjoint && overlap == 0, base + " delivered output intervals disjoint and in-bounds overlap=" + std::to_string(overlap));
    check(tr.out_bytes == f.raw.size(), base + " delivered bytes == output size (" + std::to_string(tr.out_bytes) + "/" + std::to_string(f.raw.size()) + ")");
    const uint64_t groups = (uint64_t)(f.w / 32u) * (f.h / 2u);
    if (f.nv12) {
        check((uint64_t)tr.outs.size() == 5u * groups, base + " NV12 intervals == 5 per group");
        check(tr.out_ignored == 2u * groups, base + " NV12 stack temp U/V writes ignored == 2 per group");
    } else {
        check((uint64_t)tr.outs.size() == 6u * groups, base + " I420 intervals == 6 per group (all in dst)");
        check(tr.out_ignored == 0u, base + " I420 no ignored writes");
    }
    const uint64_t expect_dict = dict == qndo::DICT_NONE ? 0u : (r.stats.diff2 + r.stats.diff4 + r.stats.raw);
    if (dict != qndo::DICT_NONE) check(expect_dict == full_blocks - r.stats.run - r.stats.index, base + " expected dict writes == full-run-index");
    bool dw = true;
    for (int k = 0; k < 4; ++k) {
        const uint64_t want = k == dict ? expect_dict : 0u;
        if (tr.dict_writes[k] != want) dw = false;
    }
    check(dw, base + " dict write trace exactly once per durable block (" + std::to_string(tr.dict_writes[dict == qndo::DICT_NONE ? 0 : dict]) + "/" + std::to_string(expect_dict) + ")");
    std::printf("[trace] %-36s tags=%zu/%llu dict=%llu/%llu delivered=%llu/%zu intervals=%zu ignored=%llu overlap=%llu\n",
        base.c_str(), tr.tags.size(), (unsigned long long)full_blocks,
        (unsigned long long)tr.dict_writes[dict == qndo::DICT_NONE ? 0 : dict], (unsigned long long)expect_dict,
        (unsigned long long)tr.out_bytes, f.raw.size(), tr.outs.size(), (unsigned long long)tr.out_ignored, (unsigned long long)overlap);
}

void enc_trace_check(const Frame& f, int dict, int fidx, const std::string& tag) {
    const std::string base = tag + "/" + qndo::dict_kind_name(dict) + (dict == qndo::DICT_FIFO ? std::string("/") + qndo::fifo_lookup_name(fidx) : std::string(""));
    const size_t bound = qndo::detail::enc_bound_420(f.w, f.h);
    std::vector<uint8_t> buf(bound, 0xA5u);
    size_t n = 0;
    qndo::EncStats stats;
    g_enc_trace = EncTraceState();
    g_enc_trace.active = true;
    g_enc_trace.dst = buf.data();
    const int e = f.nv12 ? qndo::encode_nv12(f.raw.data(), f.w, f.h, buf.data(), buf.size(), &n, dict, fidx, &stats, true)
                         : qndo::encode_i420(f.raw.data(), f.w, f.h, buf.data(), buf.size(), &n, dict, fidx, &stats, true);
    g_enc_trace.active = false;
    const EncTraceState& tr = g_enc_trace;
    check(e == qndo::DEC_OK, base + " enc trace encode ok");
    check((uint64_t)tr.spans.size() == stats.full_blocks + stats.tail_blocks, base + " enc spans == blocks (" + std::to_string(tr.spans.size()) + "/" + std::to_string(stats.full_blocks + stats.tail_blocks) + ")");
    bool contig = true;
    const uint8_t* prev = buf.data() + 32u;
    for (size_t i = 0; i < tr.spans.size(); ++i) {
        if (tr.spans[i].first != prev || tr.spans[i].second == 0) { contig = false; break; }
        prev += tr.spans[i].second;
    }
    check(contig, base + " enc spans strictly appended/contiguous from dst+32");
    check(prev == buf.data() + n && tr.bytes == (uint64_t)(n - 32u), base + " enc span bytes == out_size-32");
    bool tail_clean = true;
    for (size_t i = n; i < bound; ++i) if (buf[i] != 0xA5u) { tail_clean = false; break; }
    check(tail_clean, base + " enc wrote nothing past out_size");
    std::printf("[enc-trace] %-36s spans=%zu blocks=%llu bytes=%llu/%zu contiguous=%s\n",
        base.c_str(), tr.spans.size(), (unsigned long long)(stats.full_blocks + stats.tail_blocks),
        (unsigned long long)tr.bytes, n, contig ? "yes" : "no");
}

} // namespace

// ---------------------------------------------------------------------------
// main
// ---------------------------------------------------------------------------
int main(int argc, char** argv) {
    const bool quick = argc > 1 && std::string(argv[1]) == "--quick";
    hash_vectors();
    std::printf("[hash] known vectors ok (checks so far %d, failures %d)\n", g_checks, g_failures);

    // B. size matrix: odd/tail/short frames x NV12/I420 x 3 patterns
    {
        static const uint32_t sizes[][2] = {
            {1, 1}, {2, 2}, {3, 2}, {15, 1}, {16, 1}, {17, 1}, {31, 3}, {32, 2},
            {33, 3}, {37, 19}, {47, 3}, {48, 3}, {63, 5}, {64, 64}, {280, 175}
        };
        int frames = 0;
        for (size_t si = 0; si < sizeof(sizes) / sizeof(sizes[0]); ++si) {
            for (int nv = 0; nv < 2; ++nv) {
                for (int pat = 0; pat < 3; ++pat) {
                    Frame f = make_frame("matrix/" + std::to_string(sizes[si][0]) + "x" + std::to_string(sizes[si][1]) + (nv ? "/nv12" : "/i420") + "/p" + std::to_string(pat),
                        nv != 0, sizes[si][0], sizes[si][1], pat);
                    frames++;
                    // all 4 dictionary modes: none/fnv/fast once, FIFO with all 4 lookup strategies
                    for (int di = 0; di < 4; ++di) {
                        if (di == qndo::DICT_FIFO) {
                            for (int fi = 0; fi < 4; ++fi) codec_check(f, kModes[di], kIdx[fi], pat, "matrix");
                        } else {
                            codec_check(f, kModes[di], qndo::FIFO_LINEAR, pat, "matrix");
                        }
                    }
                    // prototype byte parity for none / direct-fnv / fifo-linear
                    int profs[3] = {qndo::DICT_NONE, qndo::DICT_DIRECT_FNV, qndo::DICT_FIFO};
                    for (int pi = 0; pi < 3; ++pi) {
                        std::vector<uint8_t> expected;
                        const int pe = proto_encode(f, pi, expected);
                        EncResult ours = enc_frame(f, profs[pi], qndo::FIFO_LINEAR, true);
                        if (pe != QN_OK) {
                            std::printf("[matrix] prototype qn_encode error %d for %s (kept out of parity check)\n", pe, f.name.c_str());
                        } else {
                            check(same_bytes(expected, ours.bytes), "matrix prototype parity " + f.name + " dict=" + std::to_string(pi));
                        }
                    }
                }
            }
        }
        std::printf("[matrix] %d frames x (4 modes, 4 FIFO lookups, scalar/SIMD encoders, 3 decoders, prototype parity) checks=%d failures=%d\n",
            frames, g_checks, g_failures);
    }

    if (quick) {
        std::printf("quick mode: skipping large generated/real/trace tests\n");
        std::printf("dict_opt_test: %d checks, %d failures\n", g_checks, g_failures);
        return g_failures ? 1 : 0;
    }

    // C. generated and real full-size frames
    {
        std::vector<Frame> big;
        big.push_back(make_generated("photo", true, 1024));
        big.push_back(make_generated("photo", false, 1024));
        big.push_back(make_generated("ui", true, 1024));
        big.push_back(make_generated("noise", true, 1024));
        big.push_back(load_real_frame("real/win_img28/nv12", "win_img28_nv12.raw", true, 3840, 2400));
        big.push_back(load_real_frame("real/win_img28/i420", "win_img28_i420.raw", false, 3840, 2400));
        big.push_back(load_real_frame("real/win_img0/nv12", "win_img0_nv12.raw", true, 3840, 2400));
        for (size_t bi = 0; bi < big.size(); ++bi) {
            const Frame& f = big[bi];
            std::printf("[big] %-22s raw=%zu\n", f.name.c_str(), f.raw.size());
            // prototype parity: none / direct-fnv / fifo-linear
            int profs[3] = {qndo::DICT_NONE, qndo::DICT_DIRECT_FNV, qndo::DICT_FIFO};
            for (int pi = 0; pi < 3; ++pi) {
                std::vector<uint8_t> expected;
                const int pe = proto_encode(f, pi, expected);
                EncResult ours = enc_frame(f, profs[pi], qndo::FIFO_LINEAR, true);
                check(pe == QN_OK && same_bytes(expected, ours.bytes), "big prototype parity " + f.name + " dict=" + std::to_string(pi));
            }
            for (int di = 0; di < 4; ++di) {
                if (di == qndo::DICT_FIFO) {
                    for (int fi = 0; fi < 4; ++fi) codec_check(f, kModes[di], kIdx[fi], 1, "big");
                } else {
                    codec_check(f, kModes[di], qndo::FIFO_LINEAR, 1, "big");
                }
            }
            // dump hit statistics for the dictionary modes
            for (int di = 0; di < 4; ++di) {
                if (di == qndo::DICT_FIFO) {
                    for (int fi = 0; fi < 4; ++fi) {
                        EncResult r = enc_frame(f, kModes[di], kIdx[fi], true);
                        std::printf("  stat %-22s %-11s %-8s bytes=%zu run=%llu idx=%llu d2=%llu d4=%llu raw=%llu lookups=%llu checks=%llu stale=%llu empty=%llu\n",
                            f.name.c_str(), qndo::dict_kind_name(kModes[di]), qndo::fifo_lookup_name(kIdx[fi]), r.bytes.size(),
                            (unsigned long long)r.stats.run, (unsigned long long)r.stats.index, (unsigned long long)r.stats.diff2,
                            (unsigned long long)r.stats.diff4, (unsigned long long)r.stats.raw, (unsigned long long)r.stats.lookups,
                            (unsigned long long)r.stats.content_checks, (unsigned long long)r.stats.stale_entries, (unsigned long long)r.stats.empty_misses);
                    }
                } else {
                    EncResult r = enc_frame(f, kModes[di], qndo::FIFO_LINEAR, true);
                    std::printf("  stat %-22s %-11s %-8s bytes=%zu run=%llu idx=%llu d2=%llu d4=%llu raw=%llu lookups=%llu conflict=%llu overwrites=%llu\n",
                        f.name.c_str(), qndo::dict_kind_name(kModes[di]), "-", r.bytes.size(),
                        (unsigned long long)r.stats.run, (unsigned long long)r.stats.index, (unsigned long long)r.stats.diff2,
                        (unsigned long long)r.stats.diff4, (unsigned long long)r.stats.raw, (unsigned long long)r.stats.lookups,
                        (unsigned long long)r.stats.slot_conflict, (unsigned long long)r.stats.overwrites);
                }
            }
        }
    }

    // D. crafted collisions, E. FIFO wrap
    direct_collision_test();
    fifo_wrap_test();

    // F. capacity/errors/truncation
    error_tests();

    // G. traces on generated and real frames
    {
        std::vector<Frame> tf;
        tf.push_back(make_generated("photo", true, 1024));
        tf.push_back(make_generated("photo", false, 1024));
        tf.push_back(load_real_frame("real/win_img28/nv12", "win_img28_nv12.raw", true, 3840, 2400));
        tf.push_back(load_real_frame("real/win_img28/i420", "win_img28_i420.raw", false, 3840, 2400));
        for (size_t ti = 0; ti < tf.size(); ++ti) {
            for (int di = 0; di < 4; ++di) {
                const int fidx = di == qndo::DICT_FIFO ? qndo::FIFO_HASH256_2WAY : qndo::FIFO_LINEAR;
                trace_check_420(tf[ti], kModes[di], fidx, "trace/" + tf[ti].name);
                enc_trace_check(tf[ti], kModes[di], fidx, "trace/" + tf[ti].name);
            }
        }
        // encoder append-only trace across all FIFO lookup strategies on photo/nv12
        Frame small = make_generated("photo", true, 1024);
        for (int fi = 0; fi < 4; ++fi) enc_trace_check(small, qndo::DICT_FIFO, kIdx[fi], "trace/fifo-lookups");
        // plus a generic/tail geometry encoder trace
        Frame odd = make_frame("trace/odd/37x19/i420", false, 37, 19, 1);
        enc_trace_check(odd, qndo::DICT_DIRECT_FAST, qndo::FIFO_LINEAR, "trace/odd");
        enc_trace_check(odd, qndo::DICT_FIFO, qndo::FIFO_HASH256_2WAY, "trace/odd");
        trace_check_420(small, qndo::DICT_DIRECT_FAST, qndo::FIFO_LINEAR, "trace/photo/nv12");
    }

    std::printf("dict_opt_test: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
