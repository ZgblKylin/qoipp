// QOI Next round-3 corpus baseline statistics.
//
// Reads a TSV produced by build_corpus.py (name, layout, width, height, raw path)
// and computes, per item/layout, with the same conventions as research/qoi-next/analysis/stats_tool.cpp:
//   * per-sample horizontal residual summary (left predictor, row head = 0);
//   * E2 baseline: 16-sample component blocks, RUN -> DIFF2 -> DIFF4 -> RAW, no dictionary,
//     payload bytes = RUN*1 + DIFF2*5 + DIFF4*9 + RAW*17 + tail samples; bpp = bytes*8 / (w*h);
//     also bpp including a hypothetical 32-byte frame header;
//   * E2b width/tier byte models: {4}, {2,4}, {2,3,4}, {2,4,5}, {2,3,4,5}, {2,3,4,5,6}, {2..7};
//   * RGB/RGBA: QOI reference encoder bytes via benchmark/qoi_ref.cpp (third_party/qoi.h), plus
//     an independent chunk counter mirroring stats_tool.cpp (must match the reference length);
//   * I420: QOY reference encoder bytes via benchmark/qoy_ref.c + qoypp_bench::make_reference_blocks.
// NV12 has the same logical Y/U/V samples as I420 (verified in build_corpus.py), so it shares the I420 row.
//
// Usage: corpus_stats <dataset.tsv> <out.json>

#include "qoi_ref.hpp"
#include "qoypp_bench_image.hpp"
#include "qoy_ref.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

using u8 = std::uint8_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;

namespace {

struct Plane {
    std::string name;
    u32 w = 0, h = 0;
    std::vector<u8> d;
};

struct Layout {
    std::string name, layout;
    u32 w = 0, h = 0, cw = 0, ch = 0;
    int channels = 0;
    bool has_alpha = false;
    bool is420 = false;
    std::vector<u8> pixels;  // interleaved RGB/RGBA for rgb24/rgba32 layouts
    std::vector<Plane> planes;
};

std::vector<std::string> g_failures;

static std::string num(double v) {
    if (!std::isfinite(v)) return "null";
    char b[64];
    std::snprintf(b, sizeof b, "%.12g", v);
    return std::string(b);
}

static std::string js(const std::string& s) {
    std::string o = "\"";
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') { o += '\\'; o += static_cast<char>(c); }
        else if (c == '\n') o += "\\n";
        else if (c < 0x20) { char b[8]; std::snprintf(b, sizeof b, "\\u%04x", c); o += b; }
        else o += static_cast<char>(c);
    }
    o += '"';
    return o;
}

static std::vector<u8> read_exact(const std::string& path, u64 expect) {
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f) { std::cerr << "cannot open " << path << "\n"; std::exit(3); }
    std::streamoff sz = f.tellg();
    if (sz < 0 || static_cast<u64>(sz) != expect) {
        std::cerr << "unexpected size for " << path << ": " << sz << " != " << expect << "\n";
        std::exit(3);
    }
    f.seekg(0, std::ios::beg);
    std::vector<u8> d(static_cast<size_t>(expect));
    if (!f.read(reinterpret_cast<char*>(d.data()), static_cast<std::streamsize>(expect))) {
        std::cerr << "short read " << path << "\n";
        std::exit(3);
    }
    return d;
}

static Layout load_layout(const std::string& name, const std::string& layout, u32 w, u32 h,
                          const std::string& path) {
    Layout L;
    L.name = name; L.layout = layout; L.w = w; L.h = h;
    const u64 px = static_cast<u64>(w) * h;
    if (layout == "rgb24" || layout == "rgba32") {
        const int ch = (layout == "rgba32") ? 4 : 3;
        L.channels = ch;
        L.has_alpha = (ch == 4);
        L.cw = w; L.ch = h;
        L.pixels = read_exact(path, px * static_cast<u64>(ch));
        static const char* names[4] = {"R", "G", "B", "A"};
        L.planes.resize(static_cast<size_t>(ch));
        for (int k = 0; k < ch; ++k) {
            Plane p; p.name = names[k]; p.w = w; p.h = h; p.d.resize(static_cast<size_t>(px));
            for (size_t i = 0; i < p.d.size(); ++i) p.d[i] = L.pixels[i * static_cast<size_t>(ch) + static_cast<size_t>(k)];
            L.planes[static_cast<size_t>(k)] = std::move(p);
        }
    } else if (layout == "i420") {
        L.channels = 3; L.is420 = true;
        L.cw = (w + 1) / 2; L.ch = (h + 1) / 2;
        const u64 ysz = px, csz = static_cast<u64>(L.cw) * L.ch;
        std::vector<u8> raw = read_exact(path, ysz + 2 * csz);
        static const char* names[3] = {"Y", "U", "V"};
        const u32 pw[3] = {w, L.cw, L.cw};
        const u32 ph[3] = {h, L.ch, L.ch};
        u64 off = 0;
        const u64 sz[3] = {ysz, csz, csz};
        for (int k = 0; k < 3; ++k) {
            Plane p; p.name = names[k]; p.w = pw[k]; p.h = ph[k];
            p.d.assign(raw.begin() + static_cast<std::ptrdiff_t>(off), raw.begin() + static_cast<std::ptrdiff_t>(off + sz[k]));
            off += sz[k];
            L.planes.push_back(std::move(p));
        }
    } else {
        std::cerr << "unknown layout: " << layout << "\n";
        std::exit(2);
    }
    return L;
}

// ---------------------------------------------------------------------------
// Residual summary (mirrors stats_tool.cpp residual_summary)
// ---------------------------------------------------------------------------
struct Resid {
    u64 samples = 0, zero = 0, in2 = 0, in4 = 0;
    u64 abs_sum = 0, sq_sum = 0;
    int max_abs = 0;
};

static inline int sdiff(int x, int left) {
    int d = (x - left) & 255;
    return d >= 128 ? d - 256 : d;
}

static Resid residual_of(const Plane& pl) {
    Resid r;
    for (u32 y = 0; y < pl.h; ++y) {
        const u8* row = pl.d.data() + static_cast<size_t>(y) * pl.w;
        int prev = 0;
        for (u32 x = 0; x < pl.w; ++x) {
            const int v = sdiff(row[x], prev);
            prev = row[x];
            r.samples++;
            if (v == 0) r.zero++;
            if (v >= -2 && v <= 1) r.in2++;
            if (v >= -8 && v <= 7) r.in4++;
            const u64 a = static_cast<u64>(v < 0 ? -v : v);
            r.abs_sum += a;
            r.sq_sum += a * a;
            if (static_cast<int>(a) > r.max_abs) r.max_abs = static_cast<int>(a);
        }
    }
    return r;
}

static void add_resid(Resid& t, const Resid& r) {
    t.samples += r.samples; t.zero += r.zero; t.in2 += r.in2; t.in4 += r.in4;
    t.abs_sum += r.abs_sum; t.sq_sum += r.sq_sum;
    if (r.max_abs > t.max_abs) t.max_abs = r.max_abs;
}

static std::string resid_json(const Resid& r) {
    const double mean_abs = r.samples ? static_cast<double>(r.abs_sum) / static_cast<double>(r.samples) : 0.0;
    double var = 0.0;
    if (r.samples) {
        var = static_cast<double>(r.sq_sum) / static_cast<double>(r.samples) - mean_abs * mean_abs;
        if (var < 0) var = 0;
    }
    std::string s = "{";
    s += "\"samples\": " + std::to_string(r.samples);
    s += ", \"zero_share\": " + num(r.samples ? static_cast<double>(r.zero) / r.samples : 0.0);
    s += ", \"mean_abs\": " + num(mean_abs);
    s += ", \"stddev_abs\": " + num(std::sqrt(var));
    s += ", \"max_abs\": " + std::to_string(r.max_abs);
    s += ", \"in_diff2_sample_share\": " + num(r.samples ? static_cast<double>(r.in2) / r.samples : 0.0);
    s += ", \"in_diff4_sample_share\": " + num(r.samples ? static_cast<double>(r.in4) / r.samples : 0.0);
    s += "}";
    return s;
}

// ---------------------------------------------------------------------------
// E2 baseline 16-sample blocks
// ---------------------------------------------------------------------------
enum Kind : u8 { K_RUN = 0, K_DIFF2 = 1, K_DIFF4 = 2, K_RAW = 3 };

static Kind classify_full(const u8* p, int n, int left) {
    bool z = true, d2 = true, d4 = true;
    int prev = left;
    for (int i = 0; i < n; ++i) {
        const int r = sdiff(p[i], prev);
        prev = p[i];
        if (r != 0) z = false;
        if (r < -2 || r > 1) d2 = false;
        if (r < -8 || r > 7) d4 = false;
    }
    if (z) return K_RUN;
    if (d2) return K_DIFF2;
    if (d4) return K_DIFF4;
    return K_RAW;
}

struct ModeCounts {
    u64 full = 0, tails = 0, tail_samples = 0;
    u64 RUN = 0, DIFF2 = 0, DIFF4 = 0, RAW = 0;
};

static ModeCounts count_plane_blocks(const Plane& pl) {
    ModeCounts mc;
    for (u32 y = 0; y < pl.h; ++y) {
        const u8* row = pl.d.data() + static_cast<size_t>(y) * pl.w;
        for (u32 x0 = 0; x0 < pl.w; x0 += 16) {
            const u32 len = std::min<u32>(16, pl.w - x0);
            if (len < 16) { mc.tails++; mc.tail_samples += len; continue; }
            const Kind k = classify_full(row + x0, 16, x0 ? row[x0 - 1] : 0);
            mc.full++;
            switch (k) {
                case K_RUN: mc.RUN++; break;
                case K_DIFF2: mc.DIFF2++; break;
                case K_DIFF4: mc.DIFF4++; break;
                case K_RAW: mc.RAW++; break;
            }
        }
    }
    return mc;
}

static void add_modes(ModeCounts& t, const ModeCounts& m) {
    t.full += m.full; t.tails += m.tails; t.tail_samples += m.tail_samples;
    t.RUN += m.RUN; t.DIFF2 += m.DIFF2; t.DIFF4 += m.DIFF4; t.RAW += m.RAW;
}

static u64 baseline_bytes(const ModeCounts& m) {
    return m.RUN * 1 + m.DIFF2 * 5 + m.DIFF4 * 9 + m.RAW * 17 + m.tail_samples;
}

static std::string modes_json(const ModeCounts& m) {
    return "{\"RUN\": " + std::to_string(m.RUN) + ", \"DIFF2\": " + std::to_string(m.DIFF2) +
           ", \"DIFF4\": " + std::to_string(m.DIFF4) + ", \"RAW\": " + std::to_string(m.RAW) + "}";
}

static std::string baseline_json(const ModeCounts& m, u64 pixels) {
    const u64 bytes = baseline_bytes(m);
    std::string s = "{";
    s += "\"bytes\": " + std::to_string(bytes);
    s += ", \"bpp\": " + num(static_cast<double>(bytes) * 8.0 / static_cast<double>(pixels));
    s += ", \"bpp_with_32b_header\": " + num(static_cast<double>(bytes + 32) * 8.0 / static_cast<double>(pixels));
    s += ", \"full_blocks\": " + std::to_string(m.full);
    s += ", \"tails\": " + std::to_string(m.tails);
    s += ", \"tail_samples\": " + std::to_string(m.tail_samples);
    s += ", \"modes\": " + modes_json(m);
    s += ", \"bytes_by_mode\": {\"RUN\": " + std::to_string(m.RUN) + ", \"DIFF2\": " + std::to_string(m.DIFF2 * 5) +
         ", \"DIFF4\": " + std::to_string(m.DIFF4 * 9) + ", \"RAW\": " + std::to_string(m.RAW * 17) +
         ", \"TAIL\": " + std::to_string(m.tail_samples) + "}";
    s += "}";
    return s;
}

// ---------------------------------------------------------------------------
// E2b width / tier models
// ---------------------------------------------------------------------------
static int needed_bits_block(const u8* p, int left) {
    int mn = 0, mx = 0, prev = left;
    for (int i = 0; i < 16; ++i) {
        const int r = sdiff(p[i], prev); prev = p[i];
        if (i == 0) { mn = mx = r; } else { if (r < mn) mn = r; if (r > mx) mx = r; }
    }
    if (mn == 0 && mx == 0) return 0;
    for (int b = 1; b <= 8; ++b) {
        const int lo = -(1 << (b - 1)), hi = (1 << (b - 1)) - 1;
        if (mn >= lo && mx <= hi) return b;
    }
    return 8;
}

struct TierDef { const char* name; std::vector<int> bits; };
static const std::vector<TierDef> kTiers = {
    {"4_only", {4}},
    {"2_4", {2, 4}},
    {"2_3_4", {2, 3, 4}},
    {"2_4_5", {2, 4, 5}},
    {"2_3_4_5", {2, 3, 4, 5}},
    {"2_3_4_5_6", {2, 3, 4, 5, 6}},
    {"2_3_4_5_6_7", {2, 3, 4, 5, 6, 7}},
};
static const u64 kTierCost[8] = {1, 5, 7, 9, 11, 13, 15, 17};  // [RUN, T2..T7, RAW]

struct TierCounts {
    std::array<u64, 8> blocks{};
    u64 full = 0, tails = 0, tail_samples = 0;
};

static std::vector<TierCounts> compute_tiers(const std::vector<Plane>& planes) {
    std::vector<TierCounts> out(kTiers.size());
    for (const Plane& pl : planes) {
        for (u32 y = 0; y < pl.h; ++y) {
            const u8* row = pl.d.data() + static_cast<size_t>(y) * pl.w;
            for (u32 x0 = 0; x0 < pl.w; x0 += 16) {
                const u32 len = std::min<u32>(16u, pl.w - x0);
                if (len < 16u) {
                    for (auto& t : out) { t.tails++; t.tail_samples += len; }
                    continue;
                }
                const int need = needed_bits_block(row + x0, x0 ? row[x0 - 1] : 0);
                for (size_t ti = 0; ti < kTiers.size(); ++ti) {
                    auto& t = out[ti];
                    t.full++;
                    int idx = 7;  // RAW
                    if (need == 0) idx = 0;
                    else {
                        for (int b : kTiers[ti].bits) {
                            if (need <= b) { idx = b - 1; break; }  // b=2 -> 1 (T2), ..., b=7 -> 6 (T7)
                        }
                    }
                    t.blocks[static_cast<size_t>(idx)]++;
                }
            }
        }
    }
    return out;
}

static u64 tier_bytes(const TierCounts& t) {
    u64 b = t.tail_samples;
    for (size_t i = 0; i < 8; ++i) b += t.blocks[i] * kTierCost[i];
    return b;
}

static std::string tiers_json(const std::vector<TierCounts>& tiers, u64 pixels) {
    static const char* names[8] = {"RUN", "T2", "T3", "T4", "T5", "T6", "T7", "RAW"};
    std::string s = "{";
    for (size_t ti = 0; ti < kTiers.size(); ++ti) {
        if (ti) s += ", ";
        const TierCounts& t = tiers[ti];
        const u64 bytes = tier_bytes(t);
        s += "\"" + std::string(kTiers[ti].name) + "\": {";
        s += "\"bytes\": " + std::to_string(bytes);
        s += ", \"bpp\": " + num(static_cast<double>(bytes) * 8.0 / static_cast<double>(pixels));
        s += ", \"bpp_with_32b_header\": " + num(static_cast<double>(bytes + 32) * 8.0 / static_cast<double>(pixels));
        s += ", \"blocks\": {";
        for (int i = 0; i < 8; ++i) {
            if (i) s += ", ";
            s += "\"" + std::string(names[i]) + "\": " + std::to_string(t.blocks[static_cast<size_t>(i)]);
        }
        s += "}}";
    }
    s += "}";
    return s;
}

// ---------------------------------------------------------------------------
// QOI reference encoder + independent chunk counter (mirrors stats_tool.cpp)
// ---------------------------------------------------------------------------
struct QoiStats {
    u64 total_bytes = 0, own_total_bytes = 0, ref_total_bytes = 0;
    bool size_match = false;
    u64 run_chunks = 0, index_chunks = 0, diff_chunks = 0, luma_chunks = 0, rgb_chunks = 0, rgba_chunks = 0;
    u64 run_pixels = 0, lookups = 0, index_conflicts = 0, unique_colors = 0;
};

static u64 qoi_reference_bytes(const Layout& L) {
    const size_t n = static_cast<size_t>(L.w) * L.h;
    std::vector<u8> arena(n * static_cast<size_t>(L.channels + 1) + 14 + 8 + 64);
    qoipp_bench::qoi_ref_set_arena(arena.data());
    qoi_desc d{};
    d.width = L.w; d.height = L.h; d.channels = static_cast<unsigned char>(L.channels); d.colorspace = 0;
    int len = 0;
    void* out = qoi_encode(L.pixels.data(), &d, &len);
    if (out == nullptr || out != arena.data() || len <= 0) { g_failures.push_back("qoi reference encode failed: " + L.name + "/" + L.layout); return 0; }
    return static_cast<u64>(len);
}

static QoiStats qoi_stats(const Layout& L) {
    QoiStats st;
    const size_t n = static_cast<size_t>(L.w) * L.h;
    const int ch = L.channels;
    std::array<u32, 64> index{};
    u32 px_prev = (255u << 24);
    int run = 0;
    u64 p = 0;
    std::vector<u32> colors; colors.reserve(n);
    for (size_t i = 0; i < n; ++i) {
        const u8* q = L.pixels.data() + i * static_cast<size_t>(ch);
        const u32 a = (ch == 4) ? q[3] : 255u;
        const u32 cur = static_cast<u32>(q[0]) | (static_cast<u32>(q[1]) << 8) | (static_cast<u32>(q[2]) << 16) | (a << 24);
        const bool last = (i + 1 == n);
        if (cur == px_prev) {
            run++;
            if (run == 62 || last) { st.run_chunks++; st.run_pixels += static_cast<u64>(run); p += 1; run = 0; }
        } else {
            if (run > 0) { st.run_chunks++; st.run_pixels += static_cast<u64>(run); p += 1; run = 0; }
            const int idx = static_cast<int>((static_cast<u32>(q[0]) * 3u + static_cast<u32>(q[1]) * 5u + static_cast<u32>(q[2]) * 7u + a * 11u) & 63u);
            if (index[static_cast<size_t>(idx)] == cur) {
                st.index_chunks++; p += 1;
            } else {
                if (index[static_cast<size_t>(idx)] != 0u) st.index_conflicts++;
                index[static_cast<size_t>(idx)] = cur;
                const int pr = static_cast<int>(px_prev & 255u), pg = static_cast<int>((px_prev >> 8) & 255u), pb = static_cast<int>((px_prev >> 16) & 255u);
                const u32 prev_a = px_prev >> 24;
                if (a == prev_a) {
                    const std::int8_t vr = static_cast<std::int8_t>(static_cast<int>(q[0]) - pr);
                    const std::int8_t vg = static_cast<std::int8_t>(static_cast<int>(q[1]) - pg);
                    const std::int8_t vb = static_cast<std::int8_t>(static_cast<int>(q[2]) - pb);
                    const std::int8_t vgr = static_cast<std::int8_t>(static_cast<int>(vr) - static_cast<int>(vg));
                    const std::int8_t vgb = static_cast<std::int8_t>(static_cast<int>(vb) - static_cast<int>(vg));
                    if (vr > -3 && vr < 2 && vg > -3 && vg < 2 && vb > -3 && vb < 2) { st.diff_chunks++; p += 1; }
                    else if (vgr > -9 && vgr < 8 && vg > -33 && vg < 32 && vgb > -9 && vgb < 8) { st.luma_chunks++; p += 2; }
                    else { st.rgb_chunks++; p += 4; }
                } else { st.rgba_chunks++; p += 5; }
            }
        }
        px_prev = cur;
        colors.push_back(cur);
    }
    st.lookups = static_cast<u64>(n) - st.run_pixels;
    st.own_total_bytes = 14 + p + 8;
    std::sort(colors.begin(), colors.end());
    st.unique_colors = static_cast<u64>(std::unique(colors.begin(), colors.end()) - colors.begin());
    st.ref_total_bytes = qoi_reference_bytes(L);
    st.size_match = (st.ref_total_bytes == st.own_total_bytes);
    st.total_bytes = st.ref_total_bytes;
    if (!st.size_match) g_failures.push_back("qoi own bytes != reference: " + L.name + "/" + L.layout);
    if ((st.run_chunks + st.index_chunks + st.diff_chunks + st.luma_chunks + st.rgb_chunks + st.rgba_chunks) == 0)
        g_failures.push_back("qoi no chunks: " + L.name + "/" + L.layout);
    return st;
}

static std::string qoi_json(const QoiStats& s, const Layout& L) {
    const u64 px = static_cast<u64>(L.w) * L.h;
    std::string o = "{";
    o += "\"encoder\": \"third_party/qoi.h reference via benchmark/qoi_ref.cpp (arena)\"";
    o += ", \"channels\": " + std::to_string(L.channels);
    o += ", \"total_bytes\": " + std::to_string(s.total_bytes);
    o += ", \"total_bpp\": " + num(static_cast<double>(s.total_bytes) * 8.0 / static_cast<double>(px));
    o += ", \"header_bytes\": 14, \"padding_bytes\": 8";
    o += ", \"payload_bytes\": " + std::to_string(s.total_bytes - 22);
    o += ", \"payload_bpp\": " + num(static_cast<double>(s.total_bytes - 22) * 8.0 / static_cast<double>(px));
    o += ", \"own_total_bytes\": " + std::to_string(s.own_total_bytes);
    o += ", \"reference_total_bytes\": " + std::to_string(s.ref_total_bytes);
    o += ", \"size_match\": " + std::string(s.size_match ? "true" : "false");
    o += ", \"chunks\": {\"RUN\": " + std::to_string(s.run_chunks) + ", \"INDEX\": " + std::to_string(s.index_chunks) +
         ", \"DIFF\": " + std::to_string(s.diff_chunks) + ", \"LUMA\": " + std::to_string(s.luma_chunks) +
         ", \"RGB\": " + std::to_string(s.rgb_chunks) + ", \"RGBA\": " + std::to_string(s.rgba_chunks) + "}";
    o += ", \"chunk_bytes\": {\"RUN\": " + std::to_string(s.run_chunks) + ", \"INDEX\": " + std::to_string(s.index_chunks) +
         ", \"DIFF\": " + std::to_string(s.diff_chunks) + ", \"LUMA\": " + std::to_string(s.luma_chunks * 2) +
         ", \"RGB\": " + std::to_string(s.rgb_chunks * 4) + ", \"RGBA\": " + std::to_string(s.rgba_chunks * 5) + "}";
    o += ", \"run_pixels\": " + std::to_string(s.run_pixels);
    o += ", \"run_pixel_share\": " + num(static_cast<double>(s.run_pixels) / static_cast<double>(px));
    o += ", \"non_run_pixels\": " + std::to_string(s.lookups);
    o += ", \"index_hits\": " + std::to_string(s.index_chunks);
    o += ", \"index_hit_rate_non_run\": " + num(s.lookups ? static_cast<double>(s.index_chunks) / static_cast<double>(s.lookups) : 0.0);
    o += ", \"index_share_all_pixels\": " + num(static_cast<double>(s.index_chunks) / static_cast<double>(px));
    o += ", \"unique_colors\": " + std::to_string(s.unique_colors);
    o += ", \"unique_color_share\": " + num(static_cast<double>(s.unique_colors) / static_cast<double>(px));
    o += "}";
    return o;
}

// ---------------------------------------------------------------------------
// QOY reference encoder bytes for I420 (mirrors stats_tool.cpp qoy_reference_bytes)
// ---------------------------------------------------------------------------
static u64 qoy_reference_bytes(const Layout& L, bool& ok) {
    qoypp_bench::planar_image pim;
    pim.width = L.w; pim.height = L.h; pim.cw = L.cw; pim.ch = L.ch;
    pim.y = L.planes[0].d; pim.u = L.planes[1].d; pim.v = L.planes[2].d;
    pim.a.assign(static_cast<size_t>(L.w) * L.h, 255);
    pim.alpha_varying = false;
    auto blocks = qoypp_bench::make_reference_blocks(pim, false);
    const size_t arena_sz = static_cast<size_t>(L.w) * L.h * 5 + (1u << 20);
    std::vector<u8> arena(arena_sz, 0);
    qoy_ref_set_arena(arena.data());
    const int len = qoy_ref_encode_blocks(blocks.data(), L.w, L.h, 3u, 0u);
    if (len <= 0) { ok = false; g_failures.push_back("qoy reference encode failed: " + L.name + "/" + L.layout); return 0; }
    ok = true;
    return static_cast<u64>(len);
}

static std::string qoy_json(u64 bytes, bool ok, const Layout& L) {
    const u64 px = static_cast<u64>(L.w) * L.h;
    std::string o = "{";
    o += "\"encoder\": \"third_party/qoy.h reference via benchmark/qoy_ref.c + qoypp_bench::make_reference_blocks (I420 planar input)\"";
    o += ", \"channels\": 3";
    o += ", \"total_bytes\": " + std::to_string(bytes);
    o += ", \"total_bpp\": " + num(static_cast<double>(bytes) * 8.0 / static_cast<double>(px));
    o += ", \"encode_ok\": " + std::string(ok ? "true" : "false");
    o += "}";
    return o;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        std::cerr << "usage: corpus_stats <dataset.tsv> <out.json>\n";
        return 2;
    }
    const std::filesystem::path tsv = std::filesystem::absolute(argv[1]);
    const std::string out_path = argv[2];
    const std::filesystem::path base = tsv.parent_path();
    std::ifstream in(tsv);
    if (!in) { std::cerr << "cannot open " << tsv.u8string() << "\n"; return 2; }

    std::string line;
    int line_no = 0;
    bool first = true;
    struct Rec { std::string name, layout; u32 w = 0, h = 0; std::string path; };
    std::vector<Rec> recs;
    while (std::getline(in, line)) {
        line_no++;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        if (first) { first = false; if (line.rfind("name\t", 0) == 0) continue; }
        std::vector<std::string> f;
        size_t start = 0;
        while (true) {
            size_t tab = line.find('\t', start);
            if (tab == std::string::npos) { f.push_back(line.substr(start)); break; }
            f.push_back(line.substr(start, tab - start));
            start = tab + 1;
        }
        if (f.size() < 5) { std::cerr << "bad TSV row " << line_no << "\n"; return 2; }
        Rec r; r.name = f[0]; r.layout = f[1];
        r.w = static_cast<u32>(std::stoul(f[2])); r.h = static_cast<u32>(std::stoul(f[3]));
        r.path = (base / std::filesystem::u8path(f[4])).string();
        recs.push_back(std::move(r));
    }
    if (recs.empty()) { std::cerr << "no rows in " << tsv.u8string() << "\n"; return 2; }

    std::ofstream os(out_path, std::ios::binary);
    if (!os) { std::cerr << "cannot write " << out_path << "\n"; return 4; }
    os << "{\n";
    os << "  \"tool\": \"corpus_stats\",\n";
    os << "  \"schema\": 1,\n";
    os << "  \"tsv\": " << js(tsv.filename().string()) << ",\n";
    os << "  \"items\": [\n";

    for (size_t ri = 0; ri < recs.size(); ++ri) {
        const Rec& rec = recs[ri];
        const Layout L = load_layout(rec.name, rec.layout, rec.w, rec.h, rec.path);
        const u64 pixels = static_cast<u64>(L.w) * L.h;

        Resid total_res;
        ModeCounts total_mc;
        std::vector<Resid> comps_r;
        std::vector<ModeCounts> comps_mc;
        for (const Plane& pl : L.planes) {
            const Resid rr = residual_of(pl);
            const ModeCounts mm = count_plane_blocks(pl);
            add_resid(total_res, rr);
            add_modes(total_mc, mm);
            comps_r.push_back(rr);
            comps_mc.push_back(mm);
        }
        const auto tiers = compute_tiers(L.planes);

        // internal checks
        if (total_res.samples != (L.is420 ? pixels + 2 * static_cast<u64>(L.cw) * L.ch : pixels * static_cast<u64>(L.channels)))
            g_failures.push_back("sample conservation: " + L.name + "/" + L.layout);
        if (total_mc.RUN + total_mc.DIFF2 + total_mc.DIFF4 + total_mc.RAW != total_mc.full)
            g_failures.push_back("mode sum: " + L.name + "/" + L.layout);
        if ((total_mc.full * 16 + total_mc.tail_samples) != (pixels + (L.is420 ? 2 * static_cast<u64>(L.cw) * L.ch : pixels * static_cast<u64>(L.channels - 1))))
            g_failures.push_back("block sample conservation: " + L.name + "/" + L.layout);
        for (size_t ti = 0; ti < tiers.size(); ++ti) {
            u64 sum = 0;
            for (u64 c : tiers[ti].blocks) sum += c;
            if (sum != tiers[ti].full) g_failures.push_back("tier sum: " + L.name + "/" + L.layout + "/" + kTiers[ti].name);
        }

        std::string qoi_s, qoy_s;
        if (rec.layout == "rgb24" || rec.layout == "rgba32") {
            const QoiStats qs = qoi_stats(L);
            qoi_s = qoi_json(qs, L);
        } else {
            bool ok = false;
            const u64 qb = qoy_reference_bytes(L, ok);
            qoy_s = qoy_json(qb, ok, L);
        }

        os << "    {\n";
        os << "      \"name\": " << js(rec.name) << ",\n";
        os << "      \"layout\": " << js(rec.layout) << ",\n";
        os << "      \"width\": " << L.w << ", \"height\": " << L.h << ", \"pixels\": " << pixels << ",\n";
        os << "      \"residual\": " << resid_json(total_res) << ",\n";
        os << "      \"components\": {";
        for (size_t ci = 0; ci < L.planes.size(); ++ci) {
            if (ci) os << ", ";
            os << js(L.planes[ci].name) << ": {\"residual\": " << resid_json(comps_r[ci])
               << ", \"full_blocks\": " << comps_mc[ci].full << ", \"tails\": " << comps_mc[ci].tails
               << ", \"tail_samples\": " << comps_mc[ci].tail_samples
               << ", \"modes\": " << modes_json(comps_mc[ci]) << "}";
        }
        os << "},\n";
        os << "      \"baseline\": " << baseline_json(total_mc, pixels) << ",\n";
        os << "      \"tiers\": " << tiers_json(tiers, pixels) << ",\n";
        if (!qoi_s.empty()) os << "      \"qoi\": " << qoi_s << "\n";
        else os << "      \"qoy\": " << qoy_s << "\n";
        os << "    }" << (ri + 1 < recs.size() ? ",\n" : "\n");
        std::cerr << "[corpus_stats] " << rec.name << "/" << rec.layout << " done\n";
    }
    os << "  ],\n";
    os << "  \"checks\": {\"passed\": " << (g_failures.empty() ? "true" : "false") << ", \"failure_count\": " << g_failures.size() << ", \"failures\": [";
    for (size_t i = 0; i < g_failures.size(); ++i) {
        if (i) os << ", ";
        os << js(g_failures[i]);
    }
    os << "]}\n";
    os << "}\n";
    os.close();
    if (!g_failures.empty()) {
        std::cerr << "corpus_stats: " << g_failures.size() << " failure(s)\n";
        for (const auto& s : g_failures) std::cerr << "  - " << s << "\n";
        return 5;
    }
    std::cerr << "corpus_stats: OK (" << recs.size() << " rows)\n";
    return 0;
}
