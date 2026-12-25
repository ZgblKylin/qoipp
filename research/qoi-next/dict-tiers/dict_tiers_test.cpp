// dict-tiers correctness / robustness tests.
// Covers: hash known vectors; DIFF5 unpack kernels (scalar/SWAR/SIMD) and tag
// boundaries; size matrix (odd widths/heights, tails) x NV12/I420 x patterns x
// 2 tier policies x 4 dictionary modes x 4 FIFO lookup strategies x
// scalar/SIMD encoder x 3 decoder unpack modes; byte parity with the dict-opt
// {2,4} reference encoder and with prototype qn_encode for none/FNV/FIFO;
// payload parity with lean-hot {2,4}/{2,4,5}; interop with dict-opt/qnsp/
// tiers-fast decoders; capacity and error paths; every strict truncation
// prefix; crafted direct-hash collisions; FIFO ring wrap and stale bucket
// entries; single-pass decoder trace (tags visited once, output bytes written
// once, dictionary writes exactly once per durable block including DIFF5);
// append-only encoder span trace.
#include "qoi_next_proto.h"
#define QNDT_TRACE 1
#define QNDT_ENC_TRACE 1
#include "qn_dt_encode.hpp"
#include "qn_dt_decode.hpp"
#include "qn_dt_hash.hpp"
#include "qn_sp_decode.hpp"
#include "qn_do_encode.hpp"      // unchanged dict-opt reference (namespace qndo)
#include "../lean-hot/qn_lean_encode.hpp"     // lean-hot payload reference
#include "../tiers-fast/qn_tier_decode.hpp"  // tiers-fast decoder interop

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

extern "C" void qndt_trace_tag(const uint8_t* p) {
    if (g_trace.active) g_trace.tags.push_back(p);
}
extern "C" void qndt_trace_out(const uint8_t* p, size_t n) {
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
extern "C" void qndt_trace_dict(int dict_kind, const uint8_t* vals) {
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
extern "C" void qndt_enc_trace_span(const uint8_t* p, size_t n) {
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
        if (g_failures <= 50) std::printf("FAIL: %s\n", msg.c_str());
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
const int kPolicies[2] = {qndt::POLICY_2_4, qndt::POLICY_2_4_5};
const int kModes[4] = {qndt::DICT_NONE, qndt::DICT_DIRECT_FNV, qndt::DICT_FIFO, qndt::DICT_DIRECT_FAST};
const int kIdx[4] = {qndt::FIFO_LINEAR, qndt::FIFO_HASH128, qndt::FIFO_HASH256, qndt::FIFO_HASH256_2WAY};

std::string mode_label(int dict, int fidx) {
    std::string s = qndt::dict_kind_name(dict);
    if (dict == qndt::DICT_FIFO) s += std::string("/") + qndt::fifo_lookup_name(fidx);
    return s;
}

struct EncResult {
    std::vector<uint8_t> bytes;
    qndt::EncStats stats;
    int err = 0;
    size_t n = 0;
    size_t bound = 0;
    std::vector<uint8_t> full;
};

EncResult enc_frame(const Frame& f, int dict, int fidx, bool simd, int policy) {
    EncResult r;
    r.bound = qndt::detail::enc_bound_420(f.w, f.h);
    r.full.assign(r.bound, 0xA5u);
    size_t n = 0;
    r.err = f.nv12 ? qndt::encode_nv12(f.raw.data(), f.w, f.h, r.full.data(), r.full.size(), &n, dict, fidx, &r.stats, simd, policy)
                   : qndt::encode_i420(f.raw.data(), f.w, f.h, r.full.data(), r.full.size(), &n, dict, fidx, &r.stats, simd, policy);
    r.n = n;
    if (r.err == qndt::DEC_OK) r.bytes.assign(r.full.begin(), r.full.begin() + (long)n);
    return r;
}

int dec_frame(const Frame& f, int dict, int unpack, int policy, const uint8_t* s, size_t n, uint8_t* dst, size_t cap) {
    if (f.nv12) return qndt::decode_nv12(s, n, dst, cap, f.w, f.h, unpack, dict, policy);
    return qndt::decode_i420(s, n, dst, cap, f.w, f.h, unpack, dict, policy);
}

int dec_sp(const Frame& f, int dict, int unpack, const uint8_t* s, size_t n, uint8_t* dst, size_t cap) {
    if (f.nv12) return qnsp::decode_nv12(s, n, dst, cap, f.w, f.h, unpack, dict);
    return qnsp::decode_i420(s, n, dst, cap, f.w, f.h, unpack, dict);
}

// unchanged dict-opt reference decoder/encoder (namespace qndo)
int dec_ref(const Frame& f, int dict, int unpack, const uint8_t* s, size_t n, uint8_t* dst, size_t cap) {
    if (f.nv12) return qndo::decode_nv12(s, n, dst, cap, f.w, f.h, unpack, dict);
    return qndo::decode_i420(s, n, dst, cap, f.w, f.h, unpack, dict);
}

EncResult enc_frame_ref(const Frame& f, int dict, int fidx, bool simd) {
    EncResult r;
    r.bound = qndo::detail::enc_bound_420(f.w, f.h);
    r.full.assign(r.bound, 0xA5u);
    size_t n = 0;
    qndo::EncStats ref_stats;
    r.err = f.nv12 ? qndo::encode_nv12(f.raw.data(), f.w, f.h, r.full.data(), r.full.size(), &n, dict, fidx, &ref_stats, simd)
                   : qndo::encode_i420(f.raw.data(), f.w, f.h, r.full.data(), r.full.size(), &n, dict, fidx, &ref_stats, simd);
    r.n = n;
    if (r.err == qndo::DEC_OK) r.bytes.assign(r.full.begin(), r.full.begin() + (long)n);
    return r;
}

// tiers-fast decoder interop (namespace qntier)
int dec_tiers(const Frame& f, int dict, int unpack, const uint8_t* s, size_t n, uint8_t* dst, size_t cap) {
    if (f.nv12) return qntier::decode_nv12(s, n, dst, cap, f.w, f.h, unpack, dict);
    return qntier::decode_i420(s, n, dst, cap, f.w, f.h, unpack, dict);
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

int proto_decode(const Frame& f, const uint8_t* s, size_t n, uint8_t* dst) {
    qn_desc d;
    std::memset(&d, 0, sizeof d);
    d.width = f.w; d.height = f.h;
    d.format = f.nv12 ? QN_FMT_NV12 : QN_FMT_I420;
    const uint32_t cw = (f.w + 1u) / 2u, ch = (f.h + 1u) / 2u;
    const size_t ysize = (size_t)f.w * f.h;
    d.planes[0].data = dst;
    d.planes[0].stride = f.w;
    d.planes[0].capacity = ysize;
    d.planes[1].data = dst + ysize;
    if (f.nv12) {
        d.planes[1].stride = (size_t)cw * 2u;
        d.planes[1].capacity = 2u * (size_t)cw * ch;
    } else {
        d.planes[1].stride = cw;
        d.planes[1].capacity = (size_t)cw * ch;
        d.planes[2].data = dst + ysize + (size_t)cw * ch;
        d.planes[2].stride = cw;
        d.planes[2].capacity = (size_t)cw * ch;
    }
    return qn_decode(s, n, &d, nullptr);
}

bool same_bytes(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b) {
    return a.size() == b.size() && (a.empty() || std::memcmp(a.data(), b.data(), a.size()) == 0);
}

// Full-geometry 4:2:0 tag scan.
bool scan_tags_full(const std::vector<uint8_t>& s, uint32_t W, uint32_t H, std::vector<uint8_t>& tags, int policy) {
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
            if (tag == 0x07u && policy == qndt::POLICY_2_4_5) { if (s.size() - p < 10u) return false; p += 10u; continue; }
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

// Write 16 samples produced by applying residuals to a known left value;
// returns the last sample (the new left state).
uint8_t write_block_from_res(Frame& f, uint64_t idx, uint8_t left, const int res[16]) {
    uint8_t vals[16];
    uint8_t acc = left;
    for (int i = 0; i < 16; ++i) { acc = (uint8_t)(acc + res[i]); vals[i] = acc; }
    write_block_full(f.raw, f.nv12, f.w, f.h, idx, vals);
    return vals[15];
}

// 32x2 NV12 frame with six crafted blocks (Y0a,Y0b,Y1a,Y1b,U,V):
//   block0 DIFF5 (residuals +15,-16), block1 RAW (+16), block2 DIFF4 (-8,7),
//   block3 RAW (-17), block4 DIFF2 (-2,1), block5 RUN (zeros).
Frame make_diff5_boundary_frame() {
    Frame f;
    f.name = "crafted/diff5-boundary";
    f.w = 32; f.h = 2; f.nv12 = true;
    f.raw.assign(frame_size(true, 32, 2), 0u);
    int res[16];
    for (int i = 0; i < 16; ++i) res[i] = 0;
    res[0] = 15; res[1] = -16; res[2] = 15; res[3] = -16;
    write_block_from_res(f, 0, 0, res);
    for (int i = 0; i < 16; ++i) res[i] = 0;
    res[0] = 16;
    write_block_from_res(f, 1, 254, res);
    for (int i = 0; i < 16; ++i) res[i] = 0;
    res[0] = -8; res[1] = 7;
    write_block_from_res(f, 2, 0, res);
    for (int i = 0; i < 16; ++i) res[i] = 0;
    res[0] = -17;
    write_block_from_res(f, 3, 255, res);
    for (int i = 0; i < 16; ++i) res[i] = 0;
    res[0] = -2; res[1] = 1;
    write_block_from_res(f, 4, 0, res);
    for (int i = 0; i < 16; ++i) res[i] = 0;
    write_block_from_res(f, 5, 0, res);
    return f;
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
    check(qndt::dt_hash_block64(zero) == 0x0ULL && qndt::dt_hash_slot(zero) == 0u, "hash zero vector");
    check(qndt::dt_hash_block64(ramp) == 0x7076063c95a25bb0ULL && qndt::dt_hash_slot(ramp) == 48u, "hash ramp vector");
    check(qndt::dt_hash_block64(ff) == 0x0a4e95d425e3087eULL && qndt::dt_hash_slot(ff) == 62u, "hash ff vector");
    check(qndt::dt_hash_block64(t1) == 0x6e2d5cca0570c932ULL && qndt::dt_hash_slot(t1) == 50u, "hash 16..31 vector");
    for (int k = 0; k < 1000; ++k) {
        uint8_t b[16];
        for (int i = 0; i < 16; ++i) b[i] = (uint8_t)rng32();
        const uint64_t w0 = qndt::dt_load_le64(b), w1 = qndt::dt_load_le64(b + 8);
        check(qndt::dt_hash_block64(b) == qndt::dt_hash_words(w0, w1), "hash words == block");
        check(qndt::dt_hash_slot(b) == (uint32_t)(qndt::dt_hash_words(w0, w1) & 63u), "hash slot low6");
        check(qndt::dt_hash_bucket(b, 255u) == (uint32_t)(qndt::dt_hash_block64(b) & 255u), "hash bucket mask");
    }
}

// ---------------------------------------------------------------------------
// B. DIFF5 unpack kernels (scalar / SWAR / SIMD) and lut10 table
// ---------------------------------------------------------------------------
void diff5_kernel_tests() {
    const uint16_t* lut = qndt::detail::dt_diff5_pair_table();
    bool table_ok = true;
    for (uint32_t x = 0; x < 1024u; ++x) {
        const uint32_t a = x & 31u, b = (x >> 5) & 31u;
        const int sa = (a >= 16u) ? (int)a - 32 : (int)a;
        const int sb = (b >= 16u) ? (int)b - 32 : (int)b;
        const uint16_t want = (uint16_t)((uint32_t)(uint8_t)(int8_t)sa | ((uint32_t)(uint8_t)(int8_t)sb << 8));
        if (lut[x] != want) table_ok = false;
    }
    check(table_ok, "diff5 lut10 table 1024 entries match sign extension");
    {
        uint8_t p[10] = {0}, o1[16], o2[16], o3[16];
        const uint8_t c1 = qndt::detail::Unpack<qndt::UNPACK_SCALAR>::diff5(p, 0x5Au, o1);
        const uint8_t c2 = qndt::detail::Unpack<qndt::UNPACK_SWAR>::diff5(p, 0x5Au, o2);
        const uint8_t c3 = qndt::detail::Unpack<qndt::UNPACK_SIMD>::diff5(p, 0x5Au, o3);
        bool same = c1 == 0x5Au && c2 == 0x5Au && c3 == 0x5Au;
        for (int i = 0; i < 16; ++i) if (o1[i] != 0x5Au || o2[i] != 0x5Au || o3[i] != 0x5Au) same = false;
        check(same, "diff5 all-zero payload keeps left for all unpackers");
    }
    {
        uint8_t p[10];
        std::memset(p, 0xFF, sizeof p);
        uint8_t o1[16], o2[16], o3[16];
        const uint8_t c1 = qndt::detail::Unpack<qndt::UNPACK_SCALAR>::diff5(p, 0x80u, o1);
        const uint8_t c2 = qndt::detail::Unpack<qndt::UNPACK_SWAR>::diff5(p, 0x80u, o2);
        const uint8_t c3 = qndt::detail::Unpack<qndt::UNPACK_SIMD>::diff5(p, 0x80u, o3);
        bool same = c1 == 0x70u && c2 == 0x70u && c3 == 0x70u;
        for (int i = 0; i < 16; ++i) if (o1[i] != (uint8_t)(0x80 - 1 - i) || o2[i] != o1[i] || o3[i] != o1[i]) same = false;
        check(same, "diff5 all-ones payload = 16 x -1 for all unpackers");
    }
    int bad = 0;
    for (int k = 0; k < 5000; ++k) {
        uint8_t p[10];
        for (int i = 0; i < 10; ++i) p[i] = (uint8_t)rng32();
        const uint8_t left = (uint8_t)rng32();
        uint8_t o1[16], o2[16], o3[16];
        const uint8_t c1 = qndt::detail::Unpack<qndt::UNPACK_SCALAR>::diff5(p, left, o1);
        const uint8_t c2 = qndt::detail::Unpack<qndt::UNPACK_SWAR>::diff5(p, left, o2);
        const uint8_t c3 = qndt::detail::Unpack<qndt::UNPACK_SIMD>::diff5(p, left, o3);
        if (std::memcmp(o1, o2, 16) != 0 || std::memcmp(o1, o3, 16) != 0 || c1 != c2 || c1 != c3) {
            if (bad < 3) std::printf("FAIL diff5 kernel mismatch k=%d scalar/swar/simd\n", k);
            bad++;
        }
    }
    check(bad == 0, "diff5 5000 random payloads: scalar == SWAR == SIMD output/left");
    // explicit LSB-first bit layout check against an independent bit reader
    {
        uint8_t p[10];
        for (int i = 0; i < 10; ++i) p[i] = (uint8_t)(0xA5u + (uint32_t)i * 37u);
        uint8_t res[16];
        qndt::detail::dt_unpack5_residuals(p, res);
        bool layout_ok = true;
        for (int i = 0; i < 16; ++i) {
            const int bit = i * 5;
            uint32_t rawv = 0;
            for (int b = 0; b < 5; ++b) rawv |= (uint32_t)((p[(bit + b) >> 3] >> ((bit + b) & 7)) & 1u) << b;
            const int sv = (rawv & 16u) ? (int)rawv - 32 : (int)rawv;
            if (res[i] != (uint8_t)(int8_t)sv) layout_ok = false;
        }
        check(layout_ok, "diff5 residual bit layout LSB-first matches independent reader");
    }
    std::printf("[diff5-kernel] lut10 1024 entries + 5000 random payloads scalar==SWAR==SIMD, checks=%d failures=%d\n", g_checks, g_failures);
}

// ---------------------------------------------------------------------------
// C. DIFF5 boundary frame: tags, payload parity, truncation
// ---------------------------------------------------------------------------
void diff5_boundary_test() {
    Frame f = make_diff5_boundary_frame();
    for (int pi = 0; pi < 2; ++pi) {
        const int policy = kPolicies[pi];
        const std::string base = std::string("diff5-boundary/") + qndt::policy_name(policy);
        EncResult r = enc_frame(f, qndt::DICT_NONE, qndt::FIFO_LINEAR, true, policy);
        check(r.err == qndt::DEC_OK, base + " encode ok");
        if (r.err != qndt::DEC_OK) continue;
        std::vector<uint8_t> tags;
        check(scan_tags_full(r.bytes, 32, 2, tags, policy), base + " tag scan");
        std::vector<uint8_t> want;
        if (policy == qndt::POLICY_2_4) { const uint8_t w[] = {0x03, 0x03, 0x02, 0x03, 0x01, 0x00}; want.assign(w, w + 6); }
        else { const uint8_t w[] = {0x07, 0x03, 0x02, 0x03, 0x01, 0x00}; want.assign(w, w + 6); }
        check(tags == want, base + " tag sequence expected");
        if (tags != want && tags.size() == 6) std::printf("  got tags %02x %02x %02x %02x %02x %02x\n", tags[0], tags[1], tags[2], tags[3], tags[4], tags[5]);
        check(r.stats.diff2 == 1 && r.stats.diff4 == 1 && r.stats.run == 1 && r.stats.index == 0, base + " DIFF2/DIFF4/RUN counts");
        check(r.stats.diff5 == (policy == qndt::POLICY_2_4_5 ? 1u : 0u), base + " DIFF5 count");
        check(r.stats.raw == (policy == qndt::POLICY_2_4_5 ? 2u : 3u), base + " RAW count");
        check(r.stats.run + r.stats.index + r.stats.diff2 + r.stats.diff4 + r.stats.diff5 + r.stats.raw == 6u, base + " tag histogram sums to 6");
        EncResult rs = enc_frame(f, qndt::DICT_NONE, qndt::FIFO_LINEAR, false, policy);
        check(rs.err == qndt::DEC_OK && same_bytes(rs.bytes, r.bytes), base + " scalar==simd encoder");
        std::vector<uint8_t> out(f.raw.size(), 0xCCu);
        for (int u = 0; u < 3; ++u) {
            std::fill(out.begin(), out.end(), 0xCCu);
            const int e = dec_frame(f, qndt::DICT_NONE, u, policy, r.bytes.data(), r.bytes.size(), out.data(), out.size());
            check(e == qndt::DEC_OK && out == f.raw, base + " roundtrip unpack=" + std::string(qndt::unpack_kind_name(u)));
        }
        // independent lean-hot payload parity
        {
            std::vector<uint8_t> lb(r.bound + 128); size_t ln = 0;
            const int lp = policy == qndt::POLICY_2_4 ? qnlean::POLICY_2_4 : qnlean::POLICY_2_4_5;
            const int le = qnlean::encode_nv12(f.raw.data(), f.w, f.h, lb.data(), lb.size(), &ln, lp);
            check(le == qnlean::DEC_OK && ln == r.n && std::memcmp(lb.data() + 32, r.bytes.data() + 32, r.n - 32) == 0, base + " lean-hot payload parity");
        }
        if (policy == qndt::POLICY_2_4_5) {
            check(r.bytes[32] == 0x07u, base + " first tag is DIFF5");
            uint8_t exp[10] = {0};
            const int res[16] = {15, -16, 15, -16, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
            int bit = 0;
            for (int i = 0; i < 16; ++i) {
                const uint32_t rv = (uint32_t)res[i] & 31u;
                for (int b = 0; b < 5; ++b) { if ((rv >> b) & 1u) exp[(bit + b) >> 3] |= (uint8_t)(1u << ((bit + b) & 7)); }
                bit += 5;
            }
            check(std::memcmp(exp, r.bytes.data() + 33, 10) == 0, base + " DIFF5 payload equals independent bit packer");
            // explicit truncation error codes at the DIFF5 block (32 B header, tag at 32, payload 33..42)
            for (int u = 0; u < 3; ++u) {
                std::fill(out.begin(), out.end(), 0xCCu);
                const int e33 = dec_frame(f, qndt::DICT_NONE, u, policy, r.bytes.data(), 33, out.data(), out.size());
                const int e41 = dec_frame(f, qndt::DICT_NONE, u, policy, r.bytes.data(), 41, out.data(), out.size());
                const int e42 = dec_frame(f, qndt::DICT_NONE, u, policy, r.bytes.data(), 42, out.data(), out.size());
                const int e43 = dec_frame(f, qndt::DICT_NONE, u, policy, r.bytes.data(), 43, out.data(), out.size());
                check(e33 == qndt::DEC_ERR_TRUNCATED, base + " cut=33 truncated payload -> TRUNCATED u=" + std::to_string(u) + " got=" + std::to_string(e33));
                check(e41 == qndt::DEC_ERR_TRUNCATED, base + " cut=41 (9 B payload) -> TRUNCATED u=" + std::to_string(u) + " got=" + std::to_string(e41));
                check(e42 == qndt::DEC_ERR_TRUNCATED, base + " cut=42 (10 B payload, 9 after tag) -> TRUNCATED u=" + std::to_string(u) + " got=" + std::to_string(e42));
                check(e43 == qndt::DEC_ERR_TRUNCATED, base + " cut=43 (complete DIFF5 block, next tag missing) -> TRUNCATED u=" + std::to_string(u) + " got=" + std::to_string(e43));
            }
            int okp = 0, parity = 0;
            for (size_t cut = 0; cut < r.bytes.size(); ++cut) {
                int es[3];
                for (int u = 0; u < 3; ++u) es[u] = dec_frame(f, qndt::DICT_NONE, u, policy, r.bytes.data(), cut, out.data(), out.size());
                for (int u = 0; u < 3; ++u) if (es[u] == qndt::DEC_OK) okp++;
                if (!(es[0] == es[1] && es[0] == es[2])) parity++;
            }
            check(okp == 0, base + " all " + std::to_string(r.bytes.size()) + " strict prefixes rejected");
            check(parity == 0, base + " prefix error parity scalar==SWAR==SIMD");
            std::printf("[diff5-boundary] %s bytes=%zu tags=07,03,02,03,01,00 prefixes=%zu accepted=%d parity_bad=%d\n", base.c_str(), r.bytes.size(), r.bytes.size(), okp, parity);
        }
    }
}

// ---------------------------------------------------------------------------
// One complete codec check for a frame/config (both policies call this).
// ---------------------------------------------------------------------------
void codec_check(const Frame& f, int dict, int fidx, int policy, const std::string& tag) {
    (void)tag;
    const std::string base = f.name + "/" + qndt::policy_name(policy) + "/" + mode_label(dict, fidx);
    EncResult r = enc_frame(f, dict, fidx, true, policy);
    check(r.err == qndt::DEC_OK, base + " encode ok (" + std::to_string(r.err) + ")");
    if (r.err != qndt::DEC_OK) return;
    check(r.n <= r.bound && r.n >= 32u, base + " encode size sane");
    bool sentinel = true;
    for (size_t i = r.n; i < r.bound; ++i) if (r.full[i] != 0xA5u) { sentinel = false; break; }
    check(sentinel, base + " encode wrote nothing past out_size (sentinel)");
    check(r.stats.full_blocks == qndt::detail::full_blocks_420(f.w, f.h), base + " stats full_blocks");
    check(r.stats.run + r.stats.index + r.stats.diff2 + r.stats.diff4 + r.stats.diff5 + r.stats.raw == r.stats.full_blocks, base + " stats tag histogram sums (incl diff5)");
    if (policy == qndt::POLICY_2_4) check(r.stats.diff5 == 0u, base + " {2,4} emits no DIFF5");
    if (dict != qndt::DICT_NONE) check(r.stats.index <= r.stats.lookups, base + " stats index<=lookups");
    {
        const uint32_t tt = (uint32_t)r.bytes[24] | ((uint32_t)r.bytes[25] << 8) | ((uint32_t)r.bytes[26] << 16) | ((uint32_t)r.bytes[27] << 24);
        check(tt == (uint32_t)r.stats.full_blocks, base + " header total_tags == full blocks");
    }
    {
        uint32_t flags = (uint32_t)r.bytes[16] | ((uint32_t)r.bytes[17] << 8) | ((uint32_t)r.bytes[18] << 16) | ((uint32_t)r.bytes[19] << 24);
        check(flags == qndt::dict_stream_flags(dict, policy), base + " header flags");
    }
    // Scalar encoder path must be byte-identical to the SSE2 path.
    EncResult rs = enc_frame(f, dict, fidx, false, policy);
    check(rs.err == qndt::DEC_OK && same_bytes(rs.bytes, r.bytes), base + " scalar==simd encoder bytes");
    // All three decoder unpack modes.
    std::vector<uint8_t> out(f.raw.size(), 0xCCu);
    for (int u = 0; u < 3; ++u) {
        std::fill(out.begin(), out.end(), 0xCCu);
        const int e = dec_frame(f, dict, u, policy, r.bytes.data(), r.bytes.size(), out.data(), out.size());
        check(e == qndt::DEC_OK && out == f.raw, base + " qndt decode unpack=" + std::string(qndt::unpack_kind_name(u)) + " err=" + std::to_string(e));
    }
    // Clean tag scan (full geometry only) and disabled-tag invariant.
    if (f.w % 32u == 0u && (f.h & 1u) == 0u) {
        std::vector<uint8_t> tags;
        check(scan_tags_full(r.bytes, f.w, f.h, tags, policy), base + " tag scan");
        if (policy == qndt::POLICY_2_4) {
            bool has7 = false;
            for (size_t i = 0; i < tags.size(); ++i) if (tags[i] == 0x07u) has7 = true;
            check(!has7, base + " {2,4} tag stream contains no 0x07");
        }
    }
    // lean-hot payload parity for dict=none (both policies).
    if (dict == qndt::DICT_NONE) {
        std::vector<uint8_t> lb(r.bound + 128); size_t ln = 0;
        const int lp = policy == qndt::POLICY_2_4 ? qnlean::POLICY_2_4 : qnlean::POLICY_2_4_5;
        const int le = f.nv12 ? qnlean::encode_nv12(f.raw.data(), f.w, f.h, lb.data(), lb.size(), &ln, lp)
                              : qnlean::encode_i420(f.raw.data(), f.w, f.h, lb.data(), lb.size(), &ln, lp);
        check(le == 0 && ln == r.n && std::memcmp(lb.data() + 32, r.bytes.data() + 32, r.n - 32) == 0, base + " lean-hot payload parity");
    }
    if (policy == qndt::POLICY_2_4) {
        // Integrated {2,4} stream must be byte-identical to unchanged dict-opt.
        EncResult rr = enc_frame_ref(f, dict, fidx, true);
        check(rr.err == qndt::DEC_OK && same_bytes(rr.bytes, r.bytes), base + " dict-opt reference encoder byte parity");
        // dict-opt reference decoder must accept our stream.
        std::fill(out.begin(), out.end(), 0xCCu);
        int e = dec_ref(f, dict, qndt::UNPACK_SIMD, r.bytes.data(), r.bytes.size(), out.data(), out.size());
        check(e == qndo::DEC_OK && out == f.raw, base + " dict-opt reference decoder interop err=" + std::to_string(e));
        if (dict != qndt::DICT_DIRECT_FAST) {
            // existing single-pass strict decoder (qnsp) accepts none/FNV/FIFO baseline flags
            std::fill(out.begin(), out.end(), 0xCCu);
            e = dec_sp(f, dict, qndt::UNPACK_SIMD, r.bytes.data(), r.bytes.size(), out.data(), out.size());
            check(e == qnsp::DEC_OK && out == f.raw, base + " existing qnsp strict decoder err=" + std::to_string(e));
        } else {
            std::fill(out.begin(), out.end(), 0xCCu);
            e = dec_sp(f, qndt::DICT_DIRECT_FNV, qnsp::UNPACK_SIMD, r.bytes.data(), r.bytes.size(), out.data(), out.size());
            check(e == qnsp::DEC_ERR_FORMAT, base + " qnsp rejects direct-fast flags err=" + std::to_string(e));
            qn_info info;
            check(qn_decode_info(r.bytes.data(), r.bytes.size(), &info) != QN_OK, base + " prototype rejects direct-fast flags");
        }
        if (dict != qndt::DICT_DIRECT_FAST && (dict != qndt::DICT_FIFO || fidx == qndt::FIFO_LINEAR)) {
            std::vector<uint8_t> expected;
            const int pe = proto_encode(f, dict, expected);
            check(pe == QN_OK && same_bytes(expected, r.bytes), base + " prototype qn_encode byte parity");
            std::fill(out.begin(), out.end(), 0xCCu);
            const int pd = proto_decode(f, r.bytes.data(), r.bytes.size(), out.data());
            check(pd == QN_OK && out == f.raw, base + " prototype qn_decode interop err=" + std::to_string(pd));
        }
        // A {2,4} stream must be rejected by the {2,4,5} decoder (flags bit 10).
        std::fill(out.begin(), out.end(), 0xCCu);
        e = dec_frame(f, dict, qndt::UNPACK_SIMD, qndt::POLICY_2_4_5, r.bytes.data(), r.bytes.size(), out.data(), out.size());
        check(e == qndt::DEC_ERR_FORMAT, base + " policy {2,4,5} rejects {2,4} stream err=" + std::to_string(e));
    } else {
        // {2,4,5}: prototype / qnsp / dict-opt reference reject the bit-10 flags.
        qn_info info;
        check(qn_decode_info(r.bytes.data(), r.bytes.size(), &info) != QN_OK, base + " prototype rejects {2,4,5} flags");
        if (dict != qndt::DICT_DIRECT_FAST) {
            std::fill(out.begin(), out.end(), 0xCCu);
            int e = dec_sp(f, dict, qndt::UNPACK_SIMD, r.bytes.data(), r.bytes.size(), out.data(), out.size());
            check(e == qnsp::DEC_ERR_FORMAT, base + " qnsp rejects {2,4,5} flags err=" + std::to_string(e));
            std::fill(out.begin(), out.end(), 0xCCu);
            e = dec_ref(f, dict, qndt::UNPACK_SIMD, r.bytes.data(), r.bytes.size(), out.data(), out.size());
            check(e == qndo::DEC_ERR_FORMAT, base + " dict-opt rejects {2,4,5} flags err=" + std::to_string(e));
            // tiers-fast decoder accepts none/FNV/FIFO {2,4,5} streams and decodes all 3 unpacks.
            for (int u = 0; u < 3; ++u) {
                std::fill(out.begin(), out.end(), 0xCCu);
                e = dec_tiers(f, dict, u, r.bytes.data(), r.bytes.size(), out.data(), out.size());
                check(e == qntier::DEC_OK && out == f.raw, base + " tiers-fast decoder interop unpack=" + std::to_string(u) + " err=" + std::to_string(e));
            }
        } else {
            std::fill(out.begin(), out.end(), 0xCCu);
            const int e = dec_tiers(f, qntier::DICT_FIFO, qntier::UNPACK_SIMD, r.bytes.data(), r.bytes.size(), out.data(), out.size());
            check(e == qntier::DEC_ERR_FORMAT, base + " tiers-fast rejects direct-fast flags err=" + std::to_string(e));
        }
        // A {2,4,5} stream must be rejected by the {2,4} decoder (missing bit 10).
        std::fill(out.begin(), out.end(), 0xCCu);
        const int e = dec_frame(f, dict, qndt::UNPACK_SIMD, qndt::POLICY_2_4, r.bytes.data(), r.bytes.size(), out.data(), out.size());
        check(e == qndt::DEC_ERR_FORMAT, base + " policy {2,4} rejects {2,4,5} stream err=" + std::to_string(e));
    }
    // Wrong direct mode must be rejected by flags.
    if (dict == qndt::DICT_DIRECT_FAST || dict == qndt::DICT_DIRECT_FNV) {
        const int other = dict == qndt::DICT_DIRECT_FAST ? qndt::DICT_DIRECT_FNV : qndt::DICT_DIRECT_FAST;
        std::fill(out.begin(), out.end(), 0xCCu);
        const int e = dec_frame(f, other, qndt::UNPACK_SIMD, policy, r.bytes.data(), r.bytes.size(), out.data(), out.size());
        check(e == qndt::DEC_ERR_FORMAT, base + " wrong direct mode rejected");
    }
}

// ---------------------------------------------------------------------------
// D. Crafted direct-mapped collision / content validation test (both policies)
// ---------------------------------------------------------------------------
void direct_collision_test(int policy) {
    for (int which = 0; which < 2; ++which) {
        const int dict = which == 0 ? qndt::DICT_DIRECT_FAST : qndt::DICT_DIRECT_FNV;
        const std::string pfx = std::string("crafted/collision-") + qndt::dict_kind_name(dict) + "/" + qndt::policy_name(policy);
        bool have = false;
        uint8_t A[16], B[16];
        int seen_slot[64];
        for (int i = 0; i < 64; ++i) seen_slot[i] = -1;
        std::vector<std::array<uint8_t, 16> > blocks;
        for (uint32_t i = 0; i < 1000000u && !have; ++i) {
            uint8_t b[16];
            uint64_t x = 0x9E3779B97F4A7C15ULL * (uint64_t)(i + 1);
            for (int j = 0; j < 16; ++j) { x = x * 6364136223846793005ULL + 1442695040888963407ULL; b[j] = (uint8_t)(x >> 56); }
            b[0] = (uint8_t)(b[0] | 0x21u);
            const uint32_t slot = which == 0 ? qndt::dt_hash_slot(b) : qndt::detail::fnv_slot(b);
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
        check(have, pfx + " found collision pair");
        if (!have) continue;
        const uint32_t sA = which == 0 ? qndt::dt_hash_slot(A) : qndt::detail::fnv_slot(A);
        const uint32_t sB = which == 0 ? qndt::dt_hash_slot(B) : qndt::detail::fnv_slot(B);
        check(sA == sB, pfx + " collision pair same slot");
        Frame f;
        f.name = std::string("crafted/collision-") + qndt::dict_kind_name(dict);
        f.w = 32; f.h = 2; f.nv12 = true;
        f.raw.assign(frame_size(true, 32, 2), 0u);
        std::memcpy(f.raw.data() + 0, A, 16);
        std::memcpy(f.raw.data() + 16, B, 16);
        std::memcpy(f.raw.data() + 32, A, 16);
        std::memcpy(f.raw.data() + 48, A, 16);
        for (int i = 0; i < 16; ++i) f.raw[64 + 2 * i + 0] = (uint8_t)(0x50 + i * 3);
        for (int i = 0; i < 16; ++i) f.raw[64 + 2 * i + 1] = (uint8_t)(0x90 + i * 5);
        EncResult r = enc_frame(f, dict, qndt::FIFO_LINEAR, true, policy);
        check(r.err == qndt::DEC_OK, pfx + " frame encodes");
        std::vector<uint8_t> tags;
        check(scan_tags_full(r.bytes, 32, 2, tags, policy), pfx + " tag scan");
        check(tags.size() == 6u, pfx + " 6 tags");
        if (tags.size() == 6u) {
            for (int i = 0; i < 3; ++i) check(tags[i] < 0x40u, pfx + " block " + std::to_string(i) + " not INDEX");
            check(tags[3] == (uint8_t)(0x40u + sA), pfx + " block3 is INDEX to colliding slot (got " + std::to_string((int)tags[3]) + " want " + std::to_string(0x40 + (int)sA) + ")");
        }
        check(r.stats.index == 1u, pfx + " exactly one INDEX");
        check(r.stats.slot_conflict >= 2u, pfx + " slot_conflict counted (>=2)");
        for (int u = 0; u < 3; ++u) {
            std::vector<uint8_t> out(f.raw.size(), 0xCCu);
            const int e = dec_frame(f, dict, u, policy, r.bytes.data(), r.bytes.size(), out.data(), out.size());
            check(e == qndt::DEC_OK && out == f.raw, pfx + " roundtrip unpack=" + std::to_string(u));
        }
    }
}

// ---------------------------------------------------------------------------
// E. FIFO wrap / stale bucket test (both policies, 4 lookup strategies)
// ---------------------------------------------------------------------------
void fifo_wrap_test(int policy) {
    Frame f;
    f.name = "crafted/fifo-wrap";
    f.w = 32; f.h = 24; f.nv12 = true;  // 12 groups * 6 = 72 full blocks
    const uint64_t blocks = 72;
    g_rng = 0xC0FFEE11u;
    f.raw.assign(frame_size(true, 32, 24), 0u);
    for (size_t i = 0; i < f.raw.size(); ++i) f.raw[i] = (uint8_t)rng32();
    uint8_t tmp[16];
    read_block_full(f.raw, true, 32, 24, 5, tmp);
    write_block_full(f.raw, true, 32, 24, 70, tmp);
    write_block_full(f.raw, true, 32, 24, 71, tmp);
    std::set<std::string> seen;
    bool distinct = true;
    for (uint64_t i = 0; i < 70; ++i) {
        read_block_full(f.raw, true, 32, 24, i, tmp);
        if (!seen.insert(std::string((const char*)tmp, 16)).second) distinct = false;
    }
    check(distinct, "fifo wrap: first 70 blocks distinct");
    for (int fi = 0; fi < 4; ++fi) {
        const std::string base = std::string("fifo-wrap/") + qndt::policy_name(policy) + "/" + qndt::fifo_lookup_name(kIdx[fi]);
        EncResult r = enc_frame(f, qndt::DICT_FIFO, kIdx[fi], true, policy);
        check(r.err == qndt::DEC_OK, base + " encode ok");
        std::vector<uint8_t> tags;
        check(scan_tags_full(r.bytes, 32, 24, tags, policy) && tags.size() == blocks, base + " tag scan");
        if (tags.size() != blocks) continue;
        check(tags[70] < 0x40u, base + " evicted block 70 not INDEX (tag=" + std::to_string((int)tags[70]) + ")");
        check(tags[71] == 0x46u, base + " recent block 71 is INDEX 0x46 (tag=" + std::to_string((int)tags[71]) + ")");
        check(r.stats.index == 1u, base + " exactly one INDEX");
        if (fi > 0) check(r.stats.stale_entries > 0u, base + " stale entries rejected");
        for (int u = 0; u < 3; ++u) {
            std::vector<uint8_t> out(f.raw.size(), 0xCCu);
            const int e = dec_frame(f, qndt::DICT_FIFO, u, policy, r.bytes.data(), r.bytes.size(), out.data(), out.size());
            check(e == qndt::DEC_OK && out == f.raw, base + " roundtrip unpack=" + std::to_string(u));
        }
        if (policy == qndt::POLICY_2_4_5) {
            std::vector<uint8_t> out(f.raw.size(), 0xCCu);
            const int te = dec_tiers(f, qntier::DICT_FIFO, qntier::UNPACK_SIMD, r.bytes.data(), r.bytes.size(), out.data(), out.size());
            check(te == qntier::DEC_OK && out == f.raw, base + " tiers-fast interop");
        }
        std::printf("[fifo-wrap] %-7s %-9s tags70/71=%02x/%02x index=%llu lookups=%llu checks=%llu stale=%llu empty=%llu\n",
            qndt::policy_name(policy), qndt::fifo_lookup_name(kIdx[fi]), (unsigned)tags[70], (unsigned)tags[71],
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
    const size_t bound = qndt::detail::enc_bound_420(f.w, f.h);
    qndt::EncStats scratch;
    Frame d5 = make_diff5_boundary_frame();
    for (int pi = 0; pi < 2; ++pi) {
        const int policy = kPolicies[pi];
        const std::string pp = qndt::policy_name(policy);
        for (int di = 0; di < 4; ++di) {
            std::vector<uint8_t> buf(bound - 1u, 0xA5u);
            size_t n = 0;
            const int ce = qndt::encode_nv12(f.raw.data(), f.w, f.h, buf.data(), buf.size(), &n, kModes[di], qndt::FIFO_LINEAR, &scratch, true, policy);
            check(ce == qndt::DEC_ERR_CAPACITY, "encode capacity-1 rejected policy=" + pp + " mode=" + std::to_string(di));
        }
        {
            size_t n = 0;
            std::vector<uint8_t> buf(bound, 0);
            check(qndt::encode_nv12(nullptr, f.w, f.h, buf.data(), buf.size(), &n, qndt::DICT_NONE, qndt::FIFO_LINEAR, &scratch, true, policy) == qndt::DEC_ERR_ARGUMENT, "encode null src argument policy=" + pp);
            check(qndt::encode_nv12(f.raw.data(), 0, f.h, buf.data(), buf.size(), &n, qndt::DICT_NONE, qndt::FIFO_LINEAR, &scratch, true, policy) == qndt::DEC_ERR_DIMENSION, "encode zero width dimension policy=" + pp);
            check(qndt::encode_nv12(f.raw.data(), f.w, f.h, buf.data(), buf.size(), &n, 7, qndt::FIFO_LINEAR, &scratch, true, policy) == qndt::DEC_ERR_UNSUPPORTED, "encode unknown dict unsupported policy=" + pp);
            check(qndt::encode_nv12(f.raw.data(), f.w, f.h, buf.data(), buf.size(), &n, qndt::DICT_FIFO, 9, &scratch, true, policy) == qndt::DEC_ERR_UNSUPPORTED, "encode unknown fifo lookup unsupported policy=" + pp);
            check(qndt::encode_nv12(f.raw.data(), f.w, f.h, buf.data(), buf.size(), &n, qndt::DICT_NONE, qndt::FIFO_LINEAR, &scratch, true, 7) == qndt::DEC_ERR_UNSUPPORTED, "encode unknown policy unsupported");
        }
        for (int di = 0; di < 4; ++di) {
            const int fidx = di == qndt::DICT_FIFO ? qndt::FIFO_HASH256_2WAY : qndt::FIFO_LINEAR;
            const std::string base = std::string("error/") + pp + "/" + mode_label(kModes[di], fidx);
            EncResult good = enc_frame(f, kModes[di], fidx, true, policy);
            check(good.err == qndt::DEC_OK, base + " base encode ok");
            if (good.err != qndt::DEC_OK) continue;
            const std::vector<uint8_t>& s = good.bytes;
            std::vector<uint8_t> out(f.raw.size(), 0xCCu);
            check(dec_frame(f, kModes[di], qndt::UNPACK_SIMD, policy, s.data(), s.size(), out.data(), out.size() - 1u) == qndt::DEC_ERR_CAPACITY, base + " decode capacity-1 rejected");
            check(dec_frame(f, kModes[di], qndt::UNPACK_SIMD, policy, s.data(), s.size(), nullptr, out.size()) == qndt::DEC_ERR_ARGUMENT, base + " decode null dst argument");
            check(dec_frame(f, kModes[di], qndt::UNPACK_SIMD, 7, s.data(), s.size(), out.data(), out.size()) == qndt::DEC_ERR_UNSUPPORTED, base + " decode unknown policy unsupported");
            struct Mut { const char* name; int kind; int expect; };
            const Mut muts[] = {
                {"magic", 0, qndt::DEC_ERR_MAGIC},
                {"version", 1, qndt::DEC_ERR_VERSION},
                {"model", 2, qndt::DEC_ERR_FORMAT},
                {"sampling", 3, qndt::DEC_ERR_FORMAT},
                {"alpha", 4, qndt::DEC_ERR_FORMAT},
                {"width", 5, qndt::DEC_ERR_DIMENSION},
                {"height", 6, qndt::DEC_ERR_DIMENSION},
                {"flags-extra", 7, qndt::DEC_ERR_FORMAT},
                {"flags-bit10", 20, qndt::DEC_ERR_FORMAT},
                {"flags-bit11", 21, qndt::DEC_ERR_FORMAT},
                {"slice_rows", 8, qndt::DEC_ERR_CORRUPT},
                {"reserved20", 9, qndt::DEC_ERR_CORRUPT},
                {"reserved21", 10, qndt::DEC_ERR_CORRUPT},
                {"reserved28", 11, qndt::DEC_ERR_CORRUPT},
                {"reserved31", 24, qndt::DEC_ERR_CORRUPT},
                {"total_tags+1", 12, qndt::DEC_ERR_CORRUPT},
                {"total_tags-1", 23, qndt::DEC_ERR_CORRUPT},
                {"trailing", 13, qndt::DEC_ERR_TRAILING},
                {"tag-0x04", 14, qndt::DEC_ERR_CORRUPT},
                {"tag-0x05", 15, qndt::DEC_ERR_CORRUPT},
                {"tag-0x06", 16, qndt::DEC_ERR_CORRUPT},
                {"tag-0x08", 17, qndt::DEC_ERR_CORRUPT},
                {"tag-0x09", 25, qndt::DEC_ERR_CORRUPT},
                {"tag-0x3f", 26, qndt::DEC_ERR_CORRUPT},
                {"tag-0x80", 18, qndt::DEC_ERR_CORRUPT},
                {"uninit-index", 19, qndt::DEC_ERR_INDEX},
            };
            for (size_t mi = 0; mi < sizeof muts / sizeof muts[0]; ++mi) {
                std::vector<uint8_t> m = s;
                uint32_t fl = (uint32_t)m[16] | ((uint32_t)m[17] << 8) | ((uint32_t)m[18] << 16) | ((uint32_t)m[19] << 24);
                switch (muts[mi].kind) {
                case 0: m[0] ^= 1; break;
                case 1: m[4] = 2; break;
                case 2: m[5] = 0; break;
                case 3: m[6] = 0; break;
                case 4: m[7] = 1; break;
                case 5: m[8] = (uint8_t)(m[8] + 1); break;
                case 6: m[12] = (uint8_t)(m[12] + 1); break;
                case 7: fl |= 0x1000u; break;
                case 20: fl ^= 0x400u; break;
                case 21: fl ^= 0x800u; break;
                case 8: m[20] = 8; break;
                case 9: m[20] = 1; break;
                case 10: m[21] = 1; break;
                case 11: m[28] = 1; break;
                case 24: m[31] = 1; break;
                case 12: m[24] = (uint8_t)(m[24] + 1); break;
                case 23: m[24] = (uint8_t)(m[24] - 1); break;
                case 13: m.push_back(0u); break;
                case 14: m[32] = 0x04; break;
                case 15: m[32] = 0x05; break;
                case 16: m[32] = 0x06; break;
                case 17: m[32] = 0x08; break;
                case 18: m[32] = 0x80; break;
                case 19: m[32] = 0x40; break;
                case 25: m[32] = 0x09; break;
                case 26: m[32] = 0x3F; break;
                default: break;
                }
                if (muts[mi].kind == 7 || muts[mi].kind == 20 || muts[mi].kind == 21) {
                    m[16] = (uint8_t)fl; m[17] = (uint8_t)(fl >> 8); m[18] = (uint8_t)(fl >> 16); m[19] = (uint8_t)(fl >> 24);
                }
                std::fill(out.begin(), out.end(), 0xCCu);
                const int e = dec_frame(f, kModes[di], qndt::UNPACK_SIMD, policy, m.data(), m.size(), out.data(), out.size());
                check(e == muts[mi].expect, base + " " + muts[mi].name + " got=" + std::to_string(e) + " want=" + std::to_string(muts[mi].expect));
            }
            if (policy == qndt::POLICY_2_4) {
                std::vector<uint8_t> m = s;
                m[32] = 0x07u;
                std::fill(out.begin(), out.end(), 0xCCu);
                const int e = dec_frame(f, kModes[di], qndt::UNPACK_SIMD, policy, m.data(), m.size(), out.data(), out.size());
                check(e == qndt::DEC_ERR_CORRUPT, base + " disabled DIFF5 tag 0x07 under {2,4} -> CORRUPT got=" + std::to_string(e));
            }
            // every strict prefix (0..size-1) rejected with identical error for all 3 unpacks
            int ok_prefix = 0, parity = 0, baderr = 0;
            int n_trunc = 0, n_corrupt = 0;
            for (size_t cut = 0; cut < s.size(); ++cut) {
                int es[3];
                for (int u = 0; u < 3; ++u) es[u] = dec_frame(f, kModes[di], u, policy, s.data(), cut, out.data(), out.size());
                for (int u = 0; u < 3; ++u) if (es[u] == qndt::DEC_OK) ok_prefix++;
                if (!(es[0] == es[1] && es[0] == es[2])) parity++;
                if (es[0] == qndt::DEC_ERR_TRUNCATED) n_trunc++;
                else if (es[0] == qndt::DEC_ERR_CORRUPT) n_corrupt++;
                else baderr++;
            }
            check(ok_prefix == 0, base + " all " + std::to_string(s.size()) + " strict prefixes rejected accepted=" + std::to_string(ok_prefix));
            check(parity == 0, base + " prefix error parity scalar==SWAR==SIMD bad=" + std::to_string(parity));
            check(baderr == 0, base + " prefix errors only TRUNCATED/CORRUPT bad=" + std::to_string(baderr));
            std::printf("[error] %-5s %-26s stream=%zu bytes, %zu prefixes rejected (trunc=%d corrupt=%d parity_bad=%d), 26 header/tag mutations\n",
                pp.c_str(), mode_label(kModes[di], fidx).c_str(), s.size(), s.size(), n_trunc, n_corrupt, parity);
        }
        // sampled single-byte mutation smoke: direct-fast + fifo-h256x2
        for (int which = 0; which < 2; ++which) {
            const int dict = which == 0 ? qndt::DICT_DIRECT_FAST : qndt::DICT_FIFO;
            const int fidx = which == 0 ? qndt::FIFO_LINEAR : qndt::FIFO_HASH256_2WAY;
            EncResult good = enc_frame(f, dict, fidx, true, policy);
            std::vector<uint8_t> out(f.raw.size() + 64u, 0x77u);
            std::vector<uint8_t> out2(f.raw.size() + 64u, 0x77u);
            std::vector<uint8_t> out3(f.raw.size() + 64u, 0x77u);
            int accepted = 0, mutated = 0, mismatch = 0, ref_mismatch = 0, tail_bad = 0;
            for (size_t i = 32; i < good.bytes.size(); i += 3) {
                std::vector<uint8_t> m = good.bytes;
                m[i] ^= 0xFFu;
                std::fill(out.begin(), out.end(), 0x77u);
                std::fill(out2.begin(), out2.end(), 0x77u);
                const int e1 = dec_frame(f, dict, qndt::UNPACK_SIMD, policy, m.data(), m.size(), out.data(), f.raw.size());
                const int e2 = dec_frame(f, dict, qndt::UNPACK_SCALAR, policy, m.data(), m.size(), out2.data(), f.raw.size());
                mutated++;
                if (e1 == qndt::DEC_OK) accepted++;
                if (!((e1 == qndt::DEC_OK) == (e2 == qndt::DEC_OK)) || e1 != e2) mismatch++;
                else if (e1 == qndt::DEC_OK && std::memcmp(out.data(), out2.data(), f.raw.size()) != 0) mismatch++;
                for (size_t k = f.raw.size(); k < out.size(); ++k) if (out[k] != 0x77u) { tail_bad++; break; }
                for (size_t k = f.raw.size(); k < out2.size(); ++k) if (out2[k] != 0x77u) { tail_bad++; break; }
                if (policy == qndt::POLICY_2_4) {
                    std::fill(out3.begin(), out3.end(), 0x77u);
                    const int e3 = dec_ref(f, dict, qndt::UNPACK_SIMD, m.data(), m.size(), out3.data(), f.raw.size());
                    if (e3 != e1) ref_mismatch++;
                    else if (e3 == qndt::DEC_OK && std::memcmp(out.data(), out3.data(), f.raw.size()) != 0) ref_mismatch++;
                    for (size_t k = f.raw.size(); k < out3.size(); ++k) if (out3[k] != 0x77u) { tail_bad++; break; }
                }
            }
            const std::string fb = std::string("fuzz/") + pp + "/" + mode_label(dict, fidx);
            check(mismatch == 0, fb + " SIMD vs scalar mutation parity bad=" + std::to_string(mismatch));
            check(tail_bad == 0, fb + " no out-of-bounds writes past dst need");
            if (policy == qndt::POLICY_2_4) check(ref_mismatch == 0, fb + " vs dict-opt reference mutation parity bad=" + std::to_string(ref_mismatch));
            std::printf("[fuzz] %-5s %-26s %d single-byte xor mutations, %d still decode OK, parity_bad=%d%s\n",
                pp.c_str(), mode_label(dict, fidx).c_str(), mutated, accepted, mismatch,
                policy == qndt::POLICY_2_4 ? (" ref_bad=" + std::to_string(ref_mismatch)).c_str() : "");
        }
    }
    // DIFF5-specific explicit truncation tests (policy {2,4,5})
    {
        EncResult g = enc_frame(d5, qndt::DICT_NONE, qndt::FIFO_LINEAR, true, qndt::POLICY_2_4_5);
        std::vector<uint8_t> out(d5.raw.size(), 0xCCu);
        const size_t size = g.bytes.size();
        check(size == 32 + 11 + 17 + 9 + 17 + 5 + 1, "diff5 truncation: crafted stream size 92 (got " + std::to_string(size) + ")");
        for (int u = 0; u < 3; ++u) {
            check(dec_frame(d5, qndt::DICT_NONE, u, qndt::POLICY_2_4_5, g.bytes.data(), 32, out.data(), out.size()) == qndt::DEC_ERR_TRUNCATED, "diff5 truncation cut=32 -> TRUNCATED u=" + std::to_string(u));
            for (size_t cut = 33; cut <= 42; ++cut) {
                const int e = dec_frame(d5, qndt::DICT_NONE, u, qndt::POLICY_2_4_5, g.bytes.data(), cut, out.data(), out.size());
                check(e == qndt::DEC_ERR_TRUNCATED, "diff5 truncation cut=" + std::to_string(cut) + " -> TRUNCATED u=" + std::to_string(u) + " got=" + std::to_string(e));
            }
            check(dec_frame(d5, qndt::DICT_NONE, u, qndt::POLICY_2_4_5, g.bytes.data(), 43, out.data(), out.size()) == qndt::DEC_ERR_TRUNCATED, "diff5 truncation cut=43 -> TRUNCATED u=" + std::to_string(u));
        }
    }
}

// ---------------------------------------------------------------------------
// G. single-pass trace (decoder) and append-only trace (encoder)
// ---------------------------------------------------------------------------
void trace_check_420(const Frame& f, int dict, int fidx, int policy, const std::string& tag) {
    const std::string base = tag + "/" + qndt::policy_name(policy) + "/" + mode_label(dict, fidx);
    EncResult r = enc_frame(f, dict, fidx, true, policy);
    check(r.err == qndt::DEC_OK, base + " trace encode ok");
    if (r.err != qndt::DEC_OK) return;
    std::vector<uint8_t> out(f.raw.size(), 0xCCu);
    g_trace = TraceState();
    g_trace.active = true;
    g_trace.dst = out.data();
    g_trace.need = out.size();
    const int e = dec_frame(f, dict, qndt::UNPACK_SIMD, policy, r.bytes.data(), r.bytes.size(), out.data(), out.size());
    g_trace.active = false;
    const TraceState& tr = g_trace;
    check(e == qndt::DEC_OK && out == f.raw, base + " trace decode ok");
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
    const uint64_t expect_dict = dict == qndt::DICT_NONE ? 0u : (r.stats.diff2 + r.stats.diff4 + r.stats.diff5 + r.stats.raw);
    if (dict != qndt::DICT_NONE) check(expect_dict == full_blocks - r.stats.run - r.stats.index, base + " expected dict writes == full-run-index");
    bool dw = true;
    for (int k = 0; k < 4; ++k) {
        const uint64_t want = k == dict ? expect_dict : 0u;
        if (tr.dict_writes[k] != want) dw = false;
    }
    check(dw, base + " dict write trace exactly once per durable block (incl DIFF5) (" + std::to_string(tr.dict_writes[dict == qndt::DICT_NONE ? 0 : dict]) + "/" + std::to_string(expect_dict) + ")");
    std::printf("[trace] %-44s tags=%zu/%llu dict=%llu/%llu delivered=%llu/%zu intervals=%zu ignored=%llu overlap=%llu d5=%llu\n",
        base.c_str(), tr.tags.size(), (unsigned long long)full_blocks,
        (unsigned long long)tr.dict_writes[dict == qndt::DICT_NONE ? 0 : dict], (unsigned long long)expect_dict,
        (unsigned long long)tr.out_bytes, f.raw.size(), tr.outs.size(), (unsigned long long)tr.out_ignored, (unsigned long long)overlap,
        (unsigned long long)r.stats.diff5);
}

void enc_trace_check(const Frame& f, int dict, int fidx, int policy, const std::string& tag) {
    const std::string base = tag + "/" + qndt::policy_name(policy) + "/" + mode_label(dict, fidx);
    const size_t bound = qndt::detail::enc_bound_420(f.w, f.h);
    std::vector<uint8_t> buf(bound, 0xA5u);
    size_t n = 0;
    qndt::EncStats stats;
    g_enc_trace = EncTraceState();
    g_enc_trace.active = true;
    g_enc_trace.dst = buf.data();
    const int e = f.nv12 ? qndt::encode_nv12(f.raw.data(), f.w, f.h, buf.data(), buf.size(), &n, dict, fidx, &stats, true, policy)
                         : qndt::encode_i420(f.raw.data(), f.w, f.h, buf.data(), buf.size(), &n, dict, fidx, &stats, true, policy);
    g_enc_trace.active = false;
    const EncTraceState& tr = g_enc_trace;
    check(e == qndt::DEC_OK, base + " enc trace encode ok");
    check((uint64_t)tr.spans.size() == stats.full_blocks + stats.tail_blocks, base + " enc spans == blocks (" + std::to_string(tr.spans.size()) + "/" + std::to_string(stats.full_blocks + stats.tail_blocks) + ")");
    bool contig = true;
    const uint8_t* prev = buf.data() + 32u;
    for (size_t i = 0; i < tr.spans.size(); ++i) {
        if (tr.spans[i].first != prev || tr.spans[i].second == 0) { contig = false; break; }
        prev += tr.spans[i].second;
    }
    check(contig, base + " enc spans strictly appended/contiguous from dst+32 (header never backfilled)");
    check(prev == buf.data() + n && tr.bytes == (uint64_t)(n - 32u), base + " enc span bytes == out_size-32");
    bool tail_clean = true;
    for (size_t i = n; i < bound; ++i) if (buf[i] != 0xA5u) { tail_clean = false; break; }
    check(tail_clean, base + " enc wrote nothing past out_size");
    std::printf("[enc-trace] %-44s spans=%zu blocks=%llu bytes=%llu/%zu contiguous=%s\n",
        base.c_str(), tr.spans.size(), (unsigned long long)(stats.full_blocks + stats.tail_blocks),
        (unsigned long long)tr.bytes, n, contig ? "yes" : "no");
}

} // namespace

// ---------------------------------------------------------------------------
// main
// ---------------------------------------------------------------------------
struct StreamDef { const char* key; int dict; int fidx; };
static const StreamDef kStreams7[] = {
    {"none", qndt::DICT_NONE, qndt::FIFO_LINEAR},
    {"direct-fnv", qndt::DICT_DIRECT_FNV, qndt::FIFO_LINEAR},
    {"direct-fast", qndt::DICT_DIRECT_FAST, qndt::FIFO_LINEAR},
    {"fifo-linear", qndt::DICT_FIFO, qndt::FIFO_LINEAR},
    {"fifo-h128", qndt::DICT_FIFO, qndt::FIFO_HASH128},
    {"fifo-h256", qndt::DICT_FIFO, qndt::FIFO_HASH256},
    {"fifo-h256x2", qndt::DICT_FIFO, qndt::FIFO_HASH256_2WAY},
};

int main(int argc, char** argv) {
    const bool quick = argc > 1 && std::string(argv[1]) == "--quick";
    hash_vectors();
    std::printf("[hash] known vectors ok (checks so far %d, failures %d)\n", g_checks, g_failures);
    diff5_kernel_tests();
    diff5_boundary_test();

    // B. size matrix: odd/tail/short frames x NV12/I420 x 3 patterns x 2 policies
    {
        static const uint32_t sizes[][2] = {
            {1, 1}, {2, 2}, {3, 2}, {15, 1}, {16, 1}, {17, 1}, {31, 3}, {32, 2},
            {33, 3}, {37, 19}, {47, 3}, {48, 3}, {63, 5}, {64, 64}, {280, 175}
        };
        int frames = 0, configs = 0;
        for (size_t si = 0; si < sizeof(sizes) / sizeof(sizes[0]); ++si) {
            for (int nv = 0; nv < 2; ++nv) {
                for (int pat = 0; pat < 3; ++pat) {
                    Frame f = make_frame("matrix/" + std::to_string(sizes[si][0]) + "x" + std::to_string(sizes[si][1]) + (nv ? "/nv12" : "/i420") + "/p" + std::to_string(pat),
                        nv != 0, sizes[si][0], sizes[si][1], pat);
                    frames++;
                    for (int pi = 0; pi < 2; ++pi) {
                        const int policy = kPolicies[pi];
                        for (int di = 0; di < 4; ++di) {
                            if (di == qndt::DICT_FIFO) {
                                for (int fi = 0; fi < 4; ++fi) { codec_check(f, kModes[di], kIdx[fi], policy, "matrix"); configs++; }
                            } else {
                                codec_check(f, kModes[di], qndt::FIFO_LINEAR, policy, "matrix"); configs++;
                            }
                        }
                    }
                }
            }
        }
        std::printf("[matrix] %d frames x 2 policies x (4 modes, 4 FIFO lookups, scalar/SIMD encoders, 3 decoders, dict-opt/prototype/lean-hot/tiers-fast interop) configs=%d checks=%d failures=%d\n",
            frames, configs, g_checks, g_failures);
    }

    if (quick) {
        std::printf("quick mode: skipping large generated/real/trace tests\n");
        std::printf("dict_tiers_test: %d checks, %d failures\n", g_checks, g_failures);
        return g_failures ? 1 : 0;
    }

    // C. generated and real full-size frames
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
        for (int pi = 0; pi < 2; ++pi) {
            const int policy = kPolicies[pi];
            for (int di = 0; di < 4; ++di) {
                if (di == qndt::DICT_FIFO) {
                    for (int fi = 0; fi < 4; ++fi) codec_check(f, kModes[di], kIdx[fi], policy, "big");
                } else {
                    codec_check(f, kModes[di], qndt::FIFO_LINEAR, policy, "big");
                }
            }
        }
        for (int pi = 0; pi < 2; ++pi) {
            const int policy = kPolicies[pi];
            for (size_t k = 0; k < sizeof(kStreams7) / sizeof(kStreams7[0]); ++k) {
                EncResult r = enc_frame(f, kStreams7[k].dict, kStreams7[k].fidx, true, policy);
                const double lk = (double)r.stats.lookups;
                const double hit = lk > 0 ? 100.0 * (double)r.stats.index / lk : 0.0;
                std::printf("  stat %-18s %-5s %-12s bytes=%zu run=%llu idx=%llu d2=%llu d4=%llu d5=%llu raw=%llu lookups=%llu hit%%=%.2f checks=%llu stale=%llu empty=%llu conflict=%llu overwrites=%llu\n",
                    f.name.c_str(), qndt::policy_name(policy), kStreams7[k].key, r.bytes.size(),
                    (unsigned long long)r.stats.run, (unsigned long long)r.stats.index, (unsigned long long)r.stats.diff2,
                    (unsigned long long)r.stats.diff4, (unsigned long long)r.stats.diff5, (unsigned long long)r.stats.raw,
                    (unsigned long long)r.stats.lookups, hit, (unsigned long long)r.stats.content_checks,
                    (unsigned long long)r.stats.stale_entries, (unsigned long long)r.stats.empty_misses,
                    (unsigned long long)r.stats.slot_conflict, (unsigned long long)r.stats.overwrites);
            }
        }
    }

    // D. crafted collisions, E. FIFO wrap
    for (int pi = 0; pi < 2; ++pi) direct_collision_test(kPolicies[pi]);
    for (int pi = 0; pi < 2; ++pi) fifo_wrap_test(kPolicies[pi]);

    // F. capacity/errors/truncation/fuzz
    error_tests();

    // G. traces on generated and real frames, both policies
    {
        const size_t tfi[] = {0, 1, 4, 5};
        for (size_t ti = 0; ti < sizeof(tfi) / sizeof(tfi[0]); ++ti) {
            const Frame& f = big[tfi[ti]];
            for (int pi = 0; pi < 2; ++pi) {
                const int policy = kPolicies[pi];
                for (int di = 0; di < 4; ++di) {
                    const int fidx = di == qndt::DICT_FIFO ? qndt::FIFO_HASH256_2WAY : qndt::FIFO_LINEAR;
                    trace_check_420(f, kModes[di], fidx, policy, "trace/" + f.name);
                    enc_trace_check(f, kModes[di], fidx, policy, "trace/" + f.name);
                }
            }
        }
        // encoder append-only trace across all FIFO lookup strategies on photo/nv12, both policies
        for (int pi = 0; pi < 2; ++pi) {
            const int policy = kPolicies[pi];
            for (int fi = 0; fi < 4; ++fi) enc_trace_check(big[0], qndt::DICT_FIFO, kIdx[fi], policy, "trace/fifo-lookups");
            // generic/tail geometry encoder trace
            Frame odd = make_frame("trace/odd/37x19/i420", false, 37, 19, 1);
            enc_trace_check(odd, qndt::DICT_DIRECT_FAST, qndt::FIFO_LINEAR, policy, "trace/odd");
            enc_trace_check(odd, qndt::DICT_FIFO, qndt::FIFO_HASH256_2WAY, policy, "trace/odd");
        }
        // decoder trace for generic geometry is not hooked (same normal-write structure, roundtrip covered above)
    }

    std::printf("dict_tiers_test: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
