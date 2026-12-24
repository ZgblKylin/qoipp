// QOI Next 统计分析工具（E1/E2/E3/E4/E5/E6/E8）。
//
// 直接编译并链接仓库 benchmark 的确定性生成器与 QOI/QOY 参考编码器：
//   benchmark/bench_image.cpp       -> RGB/RGBA 生成图像
//   benchmark/qoypp_bench_image.cpp -> I420/YUVA420P 生成图像与参考块布局
//   benchmark/qoi_ref.cpp, qoy_ref.c -> 逐像素 QOI/QOY 实际字节数对照
// 输入由 argv[1] 指定的仓库根目录解析，结果 JSON 写入 argv[2]。
// 统计语义见 research/qoi-next/PLAN.md（暂定原型约定）与 REPORT.md 的「口径」一节。

#include "bench_image.hpp"
#include "qoypp_bench_image.hpp"
#include "qoi_ref.hpp"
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
#include <initializer_list>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

using u8 = std::uint8_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;

// ---------------------------------------------------------------------------
// 最小 JSON 值类型：对象保持插入顺序，数值统一按 double 保存；本工具的计数
// 远小于 2^53，整数打印不丢精度。
// ---------------------------------------------------------------------------
struct J {
    enum Type { NUL, BOOL, NUM, STR, ARR, OBJ } type = NUL;
    bool b = false;
    double n = 0;
    std::string s;
    std::vector<J> a;
    std::vector<std::pair<std::string, J>> o;

    J() = default;
    J(std::nullptr_t) {}
    J(bool v) : type(BOOL), b(v) {}
    template <typename T, typename std::enable_if<std::is_integral<T>::value && !std::is_same<T, bool>::value, int>::type = 0>
    J(T v) : type(NUM), n(static_cast<double>(v)) {}
    J(double v) : type(NUM), n(v) {}
    J(const char* v) : type(STR), s(v) {}
    J(std::string v) : type(STR), s(std::move(v)) {}

    static J arr() { J j; j.type = ARR; return j; }
    static J obj() { J j; j.type = OBJ; return j; }
    static J obj(std::initializer_list<std::pair<std::string, J>> init) {
        J j; j.type = OBJ;
        for (const auto& kv : init) j.o.emplace_back(kv.first, kv.second);
        return j;
    }
    J& add(J v) { a.push_back(std::move(v)); return a.back(); }
    J& put(const std::string& k, J v) {
        for (auto& kv : o) if (kv.first == k) { kv.second = std::move(v); return kv.second; }
        o.emplace_back(k, std::move(v)); return o.back().second;
    }
};

static std::string json_quote(const std::string& s) {
    std::string o = "\"";
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') { o += '\\'; o += static_cast<char>(c); }
        else if (c == '\n') o += "\\n";
        else if (c < 0x20) { char buf[8]; std::snprintf(buf, sizeof buf, "\\u%04x", c); o += buf; }
        else o += static_cast<char>(c);
    }
    o += '"';
    return o;
}

static void dump_json(const J& v, std::ostream& os, int ind = 0) {
    auto pad = [&](int k) { for (int i = 0; i < k; ++i) os << ' '; };
    switch (v.type) {
    case J::NUL: os << "null"; break;
    case J::BOOL: os << (v.b ? "true" : "false"); break;
    case J::NUM:
        if (std::isfinite(v.n) && v.n == std::floor(v.n) && std::fabs(v.n) < 9e15) {
            os << static_cast<long long>(v.n);
        } else if (!std::isfinite(v.n)) {
            os << "null";
        } else {
            char buf[64]; std::snprintf(buf, sizeof buf, "%.9g", v.n); os << buf;
        }
        break;
    case J::STR: os << json_quote(v.s); break;
    case J::ARR: {
        bool flat = true;
        for (const auto& x : v.a) if (x.type == J::ARR || x.type == J::OBJ) { flat = false; break; }
        if (flat) {
            os << '[';
            for (size_t i = 0; i < v.a.size(); ++i) { if (i) os << ", "; dump_json(v.a[i], os); }
            os << ']';
        } else {
            os << "[\n";
            for (size_t i = 0; i < v.a.size(); ++i) {
                pad(ind + 2); dump_json(v.a[i], os, ind + 2);
                os << (i + 1 < v.a.size() ? ",\n" : "\n");
            }
            pad(ind); os << ']';
        }
        break;
    }
    case J::OBJ: {
        if (v.o.empty()) { os << "{}"; break; }
        os << "{\n";
        for (size_t i = 0; i < v.o.size(); ++i) {
            pad(ind + 2); os << json_quote(v.o[i].first) << ": ";
            dump_json(v.o[i].second, os, ind + 2);
            os << (i + 1 < v.o.size() ? ",\n" : "\n");
        }
        pad(ind); os << '}';
        break;
    }
    }
}

static std::string pretty(const J& j) {
    std::ostringstream os; dump_json(j, os); os << "\n"; return os.str();
}

// ---------------------------------------------------------------------------
// 图像表示
// ---------------------------------------------------------------------------
struct Plane { std::string name; u32 w = 0, h = 0; std::vector<u8> d; };

struct Image {
    std::string id, label, source, family, content, layout;
    u32 w = 0, h = 0, cw = 0, ch = 0;
    bool rgb = false;      // interleaved RGB/RGBA (all planes full resolution)
    bool is420 = false;    // logical 4:2:0: planes Y, U, V[, A]
    bool hasAlpha = false;
    int channels = 0;      // interleaved channels (RGB) / stream channels (YUV)
    std::vector<u8> pixels; // RGB/RGBA only
    std::vector<Plane> planes;
};

static u64 pixel_count(const Image& im) { return static_cast<u64>(im.w) * im.h; }

static std::vector<u8> read_exact(const std::string& path, u64 expect, const std::string& what) {
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f) { std::cerr << "cannot open " << path << " (" << what << ")\n"; std::exit(3); }
    std::streamoff sz = f.tellg();
    if (sz < 0 || static_cast<u64>(sz) != expect) {
        std::cerr << "unexpected size for " << path << ": " << sz << " != " << expect << " (" << what << ")\n";
        std::exit(3);
    }
    f.seekg(0, std::ios::beg);
    std::vector<u8> d(static_cast<size_t>(expect));
    if (!f.read(reinterpret_cast<char*>(d.data()), static_cast<std::streamsize>(expect))) {
        std::cerr << "short read " << path << "\n"; std::exit(3);
    }
    return d;
}

static Image make_image_from_case(const qoipp_bench::image_case& c) {
    Image im;
    im.id = "gen/rgb/" + c.id; im.label = c.id; im.source = "generated";
    im.family = (c.channels == 4) ? "rgba32" : "rgb24";
    im.content = c.id.substr(0, c.id.find('_'));
    im.layout = (c.channels == 4) ? "interleaved RGBA" : "interleaved RGB";
    im.w = c.width; im.h = c.height; im.cw = c.width; im.ch = c.height;
    im.rgb = true; im.is420 = false; im.hasAlpha = (c.channels == 4); im.channels = c.channels;
    im.pixels = c.pixels;
    static const char* names[4] = {"R", "G", "B", "A"};
    im.planes.resize(static_cast<size_t>(c.channels));
    for (int k = 0; k < c.channels; ++k) {
        Plane p; p.name = names[k]; p.w = c.width; p.h = c.height; p.d.resize(static_cast<size_t>(c.width) * c.height);
        for (size_t i = 0; i < p.d.size(); ++i) p.d[i] = c.pixels[i * static_cast<size_t>(c.channels) + static_cast<size_t>(k)];
        im.planes[static_cast<size_t>(k)] = std::move(p);
    }
    return im;
}

static Image make_image_from_planar(const qoypp_bench::image_spec& spec, const qoypp_bench::planar_image& p) {
    Image im;
    im.id = "gen/yuv420/" + spec.id; im.label = spec.id; im.source = "generated";
    im.family = spec.alpha_varying ? "yuva420p" : "i420";
    im.content = spec.id;
    im.layout = spec.alpha_varying ? "planar YUVA420P" : "planar I420";
    im.w = p.width; im.h = p.height; im.cw = p.cw; im.ch = p.ch;
    im.rgb = false; im.is420 = true; im.hasAlpha = spec.alpha_varying; im.channels = spec.alpha_varying ? 4 : 3;
    Plane y; y.name = "Y"; y.w = p.width; y.h = p.height; y.d = p.y; im.planes.push_back(std::move(y));
    Plane u; u.name = "U"; u.w = p.cw; u.h = p.ch; u.d = p.u; im.planes.push_back(std::move(u));
    Plane v; v.name = "V"; v.w = p.cw; v.h = p.ch; v.d = p.v; im.planes.push_back(std::move(v));
    if (spec.alpha_varying) { Plane a; a.name = "A"; a.w = p.width; a.h = p.height; a.d = p.a; im.planes.push_back(std::move(a)); }
    return im;
}

static Image make_real_rgb(const std::string& name, u32 w, u32 h, const std::string& path) {
    Image im;
    im.id = "real/" + name + "/rgb24"; im.label = name + "/rgb24"; im.source = "real";
    im.family = "rgb24"; im.content = "real"; im.layout = "interleaved RGB24 (external raw)";
    im.w = w; im.h = h; im.cw = w; im.ch = h; im.rgb = true; im.is420 = false; im.hasAlpha = false; im.channels = 3;
    im.pixels = read_exact(path, static_cast<u64>(w) * h * 3, name + " rgb24");
    static const char* names[3] = {"R", "G", "B"};
    im.planes.resize(3);
    for (int k = 0; k < 3; ++k) {
        Plane p; p.name = names[k]; p.w = w; p.h = h; p.d.resize(static_cast<size_t>(w) * h);
        for (size_t i = 0; i < p.d.size(); ++i) p.d[i] = im.pixels[i * 3 + static_cast<size_t>(k)];
        im.planes[static_cast<size_t>(k)] = std::move(p);
    }
    return im;
}

static Image make_real_i420(const std::string& name, u32 w, u32 h, u32 cw, u32 ch, const std::string& path) {
    Image im;
    im.id = "real/" + name + "/i420"; im.label = name + "/i420"; im.source = "real";
    im.family = "i420"; im.content = "real"; im.layout = "planar I420 (external raw)";
    im.w = w; im.h = h; im.cw = cw; im.ch = ch; im.rgb = false; im.is420 = true; im.hasAlpha = false; im.channels = 3;
    const u64 ysz = static_cast<u64>(w) * h, csz = static_cast<u64>(cw) * ch;
    std::vector<u8> raw = read_exact(path, ysz + 2 * csz, name + " i420");
    Plane y; y.name = "Y"; y.w = w; y.h = h; y.d.assign(raw.begin(), raw.begin() + static_cast<std::ptrdiff_t>(ysz)); im.planes.push_back(std::move(y));
    Plane u; u.name = "U"; u.w = cw; u.h = ch; u.d.assign(raw.begin() + static_cast<std::ptrdiff_t>(ysz), raw.begin() + static_cast<std::ptrdiff_t>(ysz + csz)); im.planes.push_back(std::move(u));
    Plane v; v.name = "V"; v.w = cw; v.h = ch; v.d.assign(raw.begin() + static_cast<std::ptrdiff_t>(ysz + csz), raw.begin() + static_cast<std::ptrdiff_t>(ysz + 2 * csz)); im.planes.push_back(std::move(v));
    return im;
}

// ---------------------------------------------------------------------------
// 残差与块分类
// ---------------------------------------------------------------------------
enum Kind : u8 { K_RUN = 0, K_DIFF2 = 1, K_DIFF4 = 2, K_RAW = 3, K_TAIL = 4 };
static const char* kind_name(Kind k) {
    switch (k) { case K_RUN: return "RUN"; case K_DIFF2: return "DIFF2"; case K_DIFF4: return "DIFF4"; case K_RAW: return "RAW"; default: return "TAIL"; }
}

static inline int sdiff(int x, int left) {
    int d = (x - left) & 255;
    return d >= 128 ? d - 256 : d;
}

// 全块分类（顺序 RUN -> DIFF2 -> DIFF4 -> RAW）。left 为块首样本的左预测值。
static Kind classify_full(const u8* p, int n, int left) {
    bool z = true, d2 = true, d4 = true;
    int prev = left;
    for (int i = 0; i < n; ++i) {
        int r = sdiff(p[i], prev);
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

static u64 cost16(Kind k) {
    switch (k) { case K_RUN: return 1; case K_DIFF2: return 5; case K_DIFF4: return 9; case K_RAW: return 17; default: return 0; }
}

static std::vector<std::string> g_failures;

// ---------------------------------------------------------------------------
// 扫描组块序列（N=16 基线）：RGB/RGBA 为 16x1；4:2:0 为 32x2。
// 4:2:0 组内顺序：上行 Y 左/右、下行 Y 左/右、U、V，若有 A 则追加 4 个
// 与像素网格对应的 A 块（上左、上右、下左、下右）。
// ---------------------------------------------------------------------------
struct Block { int plane; u32 row; u32 x0; u8 len; u8 kind; };

static std::vector<Block> build_scan_blocks(const std::vector<Plane>& planes, u32 W, u32 H, u32 cw, u32 ch, bool is420) {
    std::vector<Block> out;
    const int N = 16;
    auto add = [&](int pi, u32 row, u32 x0) {
        const Plane& pl = planes[static_cast<size_t>(pi)];
        u32 len = std::min<u32>(static_cast<u32>(N), pl.w - x0);
        Kind k;
        if (len < static_cast<u32>(N)) k = K_TAIL;
        else {
            const u8* q = pl.d.data() + static_cast<size_t>(row) * pl.w + x0;
            int left = x0 ? q[-1] : 0;
            k = classify_full(q, N, left);
        }
        out.push_back(Block{pi, row, x0, static_cast<u8>(len), static_cast<u8>(k)});
    };
    if (!is420) {
        for (u32 y = 0; y < H; ++y)
            for (u32 x0 = 0; x0 < W; x0 += 16)
                for (int pi = 0; pi < static_cast<int>(planes.size()); ++pi) add(pi, y, x0);
    } else {
        for (u32 gy = 0; gy < ch; ++gy) {
            const u32 yt = 2 * gy, yb = yt + 1;
            const bool has_bot = yb < H;
            for (u32 gx = 0; gx < cw; gx += 16) {
                const u32 lx = 2 * gx;
                for (int half = 0; half < 2; ++half) { u32 x = lx + 16 * static_cast<u32>(half); if (x < W) add(0, yt, x); }
                if (has_bot) for (int half = 0; half < 2; ++half) { u32 x = lx + 16 * static_cast<u32>(half); if (x < W) add(0, yb, x); }
                add(1, gy, gx); add(2, gy, gx);
                if (planes.size() > 3) {
                    for (int half = 0; half < 2; ++half) { u32 x = lx + 16 * static_cast<u32>(half); if (x < W) add(3, yt, x); }
                    if (has_bot) for (int half = 0; half < 2; ++half) { u32 x = lx + 16 * static_cast<u32>(half); if (x < W) add(3, yb, x); }
                }
            }
        }
    }
    return out;
}

// 通用块序列（块大小 N，按平面 -> 行 -> 块的顺序），用于 E5 的块大小理论模型。
static std::vector<Block> build_rowmajor_blocks(const std::vector<Plane>& planes, int N) {
    std::vector<Block> out;
    for (int pi = 0; pi < static_cast<int>(planes.size()); ++pi) {
        const Plane& pl = planes[static_cast<size_t>(pi)];
        for (u32 y = 0; y < pl.h; ++y) {
            for (u32 x0 = 0; x0 < pl.w; x0 += static_cast<u32>(N)) {
                u32 len = std::min<u32>(static_cast<u32>(N), pl.w - x0);
                Kind k;
                if (len < static_cast<u32>(N)) k = K_TAIL;
                else {
                    const u8* q = pl.d.data() + static_cast<size_t>(y) * pl.w + x0;
                    int left = x0 ? q[-1] : 0;
                    k = classify_full(q, static_cast<int>(N), left);
                }
                out.push_back(Block{pi, y, x0, static_cast<u8>(len), static_cast<u8>(k)});
            }
        }
    }
    return out;
}

// ---------------------------------------------------------------------------
// 字典流水线
// ---------------------------------------------------------------------------
enum class HK { SUM = 0, FNV1A = 1, FMIX = 2 };
static const char* hk_name(HK h) { return h == HK::SUM ? "sum" : (h == HK::FNV1A ? "fnv1a" : "fnv1a_fmix"); }

static u32 hash_block(const u8* p, int n, HK h) {
    if (h == HK::SUM) {
        u32 s = 0; for (int i = 0; i < n; ++i) s += p[i]; return s & 63u;
    }
    u32 v = 2166136261u;
    for (int i = 0; i < n; ++i) { v ^= p[i]; v *= 16777619u; }
    if (h == HK::FNV1A) return v & 63u;
    v ^= v >> 16; v *= 0x85ebca6bu; v ^= v >> 13; v *= 0xc2b2ae35u; v ^= v >> 16;
    return v & 63u;
}

struct ModeCounts {
    u64 full = 0, tails = 0, tail_samples = 0;
    u64 RUN = 0, INDEX = 0, DIFF2 = 0, DIFF4 = 0, RAW = 0;
};
struct PipeStats {
    ModeCounts mc;
    u64 lookups = 0, hits = 0, inserts = 0, overwrites = 0, collisions = 0;
    u64 final_occupied = 0, distinct_inserted = 0;
};

static u64 mode_bytes(const ModeCounts& m, int N) {
    return m.RUN * 1 + m.INDEX * 1 + m.DIFF2 * static_cast<u64>(1 + N / 4) +
           m.DIFF4 * static_cast<u64>(1 + N / 2) + m.RAW * static_cast<u64>(1 + N) + m.tail_samples;
}

// policy: 0 无字典, 1 直接映射 64 槽, 2 FIFO 64 槽（精确查找 64 槽，命中率为该
// 替换规则下的上限）。仅非 RUN、非 INDEX 且为完整块的 DIFF/RAW 写入字典。
static PipeStats run_pipeline(const std::vector<Block>& blocks, const std::vector<Plane>& planes, int N, int policy, HK hk) {
    PipeStats st;
    std::vector<std::array<u8, 32>> tab(64);
    std::array<bool, 64> valid{};
    u32 wp = 0, fifo_count = 0;
    std::unordered_set<std::string> uniq;
    for (const Block& b : blocks) {
        const Plane& pl = planes[static_cast<size_t>(b.plane)];
        if (b.kind == K_TAIL) { st.mc.tails++; st.mc.tail_samples += b.len; continue; }
        st.mc.full++;
        const u8* p = pl.d.data() + static_cast<size_t>(b.row) * pl.w + b.x0;
        if (b.kind == K_RUN) { st.mc.RUN++; continue; }
        if (policy != 0) {
            st.lookups++;
            bool hit = false;
            u32 slot = 0;
            if (policy == 1) {
                slot = hash_block(p, N, hk);
                hit = valid[slot] && std::memcmp(tab[slot].data(), p, static_cast<size_t>(N)) == 0;
            } else {
                for (u32 i = 0; i < 64; ++i) if (valid[i] && std::memcmp(tab[i].data(), p, static_cast<size_t>(N)) == 0) { hit = true; break; }
            }
            if (hit) { st.hits++; st.mc.INDEX++; continue; }
            st.inserts++;
            if (policy == 1) {
                if (valid[slot]) { st.overwrites++; st.collisions++; }
                std::memcpy(tab[slot].data(), p, static_cast<size_t>(N));
                valid[slot] = true;
            } else {
                if (valid[wp]) st.overwrites++;
                std::memcpy(tab[wp].data(), p, static_cast<size_t>(N));
                valid[wp] = true;
                wp = (wp + 1) & 63u;
                if (fifo_count < 64) fifo_count++;
            }
            uniq.insert(std::string(reinterpret_cast<const char*>(p), static_cast<size_t>(N)));
        }
        switch (b.kind) {
        case K_DIFF2: st.mc.DIFF2++; break;
        case K_DIFF4: st.mc.DIFF4++; break;
        case K_RAW: st.mc.RAW++; break;
        default: g_failures.push_back("run_pipeline: unexpected full block kind"); break;
        }
    }
    if (policy == 1) { u32 c = 0; for (u32 i = 0; i < 64; ++i) c += valid[i] ? 1u : 0u; st.final_occupied = c; }
    else if (policy == 2) st.final_occupied = fifo_count;
    st.distinct_inserted = uniq.size();
    return st;
}

struct PipeSpec { const char* name; int policy; HK hk; };
static const PipeSpec kPipes[5] = {
    {"none", 0, HK::FMIX},
    {"direct_sum", 1, HK::SUM},
    {"direct_fnv1a", 1, HK::FNV1A},
    {"direct_fmix", 1, HK::FMIX},
    {"fifo", 2, HK::FMIX},
};

static J pipe_json(const PipeStats& st, int N, u64 pixels, const PipeSpec& spec) {
    J o = J::obj();
    o.put("policy", spec.policy == 0 ? "none" : (spec.policy == 1 ? "direct" : "fifo"));
    o.put("hash", spec.policy == 2 ? "exact_scan" : (spec.policy == 0 ? "n/a" : hk_name(spec.hk)));
    o.put("blocks", J::obj({{"full", st.mc.full}, {"tails", st.mc.tails}, {"tail_samples", st.mc.tail_samples}}));
    o.put("modes", J::obj({{"RUN", st.mc.RUN}, {"INDEX", st.mc.INDEX}, {"DIFF2", st.mc.DIFF2}, {"DIFF4", st.mc.DIFF4}, {"RAW", st.mc.RAW}}));
    const u64 bytes = mode_bytes(st.mc, N);
    const u64 b_run = st.mc.RUN, b_index = st.mc.INDEX;
    const u64 b_d2 = st.mc.DIFF2 * static_cast<u64>(1 + N / 4);
    const u64 b_d4 = st.mc.DIFF4 * static_cast<u64>(1 + N / 2);
    const u64 b_raw = st.mc.RAW * static_cast<u64>(1 + N);
    o.put("bytes", J::obj({{"RUN", b_run}, {"INDEX", b_index}, {"DIFF2", b_d2}, {"DIFF4", b_d4}, {"RAW", b_raw}, {"TAIL", st.mc.tail_samples}, {"total", bytes}}));
    o.put("bpp", static_cast<double>(bytes) * 8.0 / static_cast<double>(pixels));
    if (spec.policy != 0) {
        o.put("lookups", st.lookups);
        o.put("hits", st.hits);
        o.put("hit_rate", st.lookups ? static_cast<double>(st.hits) / static_cast<double>(st.lookups) : 0.0);
        o.put("index_share", st.mc.full ? static_cast<double>(st.hits) / static_cast<double>(st.mc.full) : 0.0);
        o.put("inserts", st.inserts);
        o.put("overwrites", st.overwrites);
        if (spec.policy == 1) o.put("collisions", st.collisions);
        o.put("final_occupied_slots", st.final_occupied);
        o.put("distinct_inserted_contents", st.distinct_inserted);
    }
    return o;
}

// ---------------------------------------------------------------------------
// E3b 诊断：把写字典规则从「仅 DIFF/RAW miss 写入」改为「所有完整块都写入」
// （RUN 也写；INDEX 命中后按写指针再写一次；miss 照旧）。短尾仍不写、不查。
// 只比较 direct_fmix 与 FIFO 两个策略。此为写入策略诊断，不是基线语义。
// ---------------------------------------------------------------------------
static PipeStats run_pipeline_writeall(const std::vector<Block>& blocks, const std::vector<Plane>& planes, int N, int policy, HK hk) {
    PipeStats st;
    std::vector<std::array<u8, 32>> tab(64);
    std::array<bool, 64> valid{};
    u32 wp = 0, fifo_count = 0;
    std::unordered_set<std::string> uniq;
    auto write_entry = [&](const u8* q) {
        st.inserts++;
        if (policy == 1) {
            const u32 slot = hash_block(q, N, hk);
            if (valid[slot] && std::memcmp(tab[slot].data(), q, static_cast<size_t>(N)) != 0) { st.overwrites++; st.collisions++; }
            std::memcpy(tab[slot].data(), q, static_cast<size_t>(N));
            valid[slot] = true;
        } else {
            if (valid[wp]) st.overwrites++;
            std::memcpy(tab[wp].data(), q, static_cast<size_t>(N));
            valid[wp] = true;
            wp = (wp + 1) & 63u;
            if (fifo_count < 64) fifo_count++;
        }
        uniq.insert(std::string(reinterpret_cast<const char*>(q), static_cast<size_t>(N)));
    };
    for (const Block& b : blocks) {
        const Plane& pl = planes[static_cast<size_t>(b.plane)];
        if (b.kind == K_TAIL) { st.mc.tails++; st.mc.tail_samples += b.len; continue; }
        st.mc.full++;
        const u8* p = pl.d.data() + static_cast<size_t>(b.row) * pl.w + b.x0;
        if (b.kind == K_RUN) { st.mc.RUN++; write_entry(p); continue; }
        st.lookups++;
        bool hit = false;
        if (policy == 1) {
            const u32 slot = hash_block(p, N, hk);
            hit = valid[slot] && std::memcmp(tab[slot].data(), p, static_cast<size_t>(N)) == 0;
        } else {
            for (u32 i = 0; i < 64; ++i) if (valid[i] && std::memcmp(tab[i].data(), p, static_cast<size_t>(N)) == 0) { hit = true; break; }
        }
        if (hit) { st.hits++; st.mc.INDEX++; write_entry(p); continue; }
        write_entry(p);
        switch (b.kind) {
        case K_DIFF2: st.mc.DIFF2++; break;
        case K_DIFF4: st.mc.DIFF4++; break;
        case K_RAW: st.mc.RAW++; break;
        default: g_failures.push_back("run_pipeline_writeall: unexpected full block kind"); break;
        }
    }
    if (policy == 1) { u32 c = 0; for (u32 i = 0; i < 64; ++i) c += valid[i] ? 1u : 0u; st.final_occupied = c; }
    else if (policy == 2) st.final_occupied = fifo_count;
    st.distinct_inserted = uniq.size();
    return st;
}

static J e3b_dict_json(const PipeStats& st, u64 pixels, bool write_all) {
    J q = J::obj();
    q.put("bpp", static_cast<double>(mode_bytes(st.mc, 16)) * 8.0 / static_cast<double>(pixels));
    q.put("bytes_total", mode_bytes(st.mc, 16));
    q.put("modes", J::obj({{"RUN", st.mc.RUN}, {"INDEX", st.mc.INDEX}, {"DIFF2", st.mc.DIFF2}, {"DIFF4", st.mc.DIFF4}, {"RAW", st.mc.RAW}}));
    q.put("lookups", st.lookups);
    q.put("hits", st.hits);
    q.put("hit_rate", st.lookups ? static_cast<double>(st.hits) / static_cast<double>(st.lookups) : 0.0);
    q.put("index_share", st.mc.full ? static_cast<double>(st.hits) / static_cast<double>(st.mc.full) : 0.0);
    q.put("dictionary_writes", st.inserts);
    q.put("overwrites", st.overwrites);
    q.put("collisions", st.collisions);
    q.put("final_occupied_slots", st.final_occupied);
    q.put("distinct_inserted_contents", st.distinct_inserted);
    if (write_all) {
        q.put("run_writes", st.mc.RUN);
        q.put("hit_rewrites", st.hits);
        q.put("miss_writes", st.mc.full - st.mc.RUN - st.hits);
    }
    return q;
}

// ---------------------------------------------------------------------------
// E2：逐样本残差直方图与 16 样本块分类
// ---------------------------------------------------------------------------
struct ResidualSummary {
    std::array<u64, 256> hist{};
    u64 samples = 0, zero = 0, in2 = 0, in4 = 0;
    u64 abs_sum = 0, sq_sum = 0;
    int max_abs = 0;
    double mean_abs() const { return samples ? static_cast<double>(abs_sum) / static_cast<double>(samples) : 0.0; }
    double variance() const {
        if (!samples) return 0.0;
        double m = static_cast<double>(abs_sum) / static_cast<double>(samples);
        double v = static_cast<double>(sq_sum) / static_cast<double>(samples) - m * m;
        return v > 0 ? v : 0.0;
    }
};

static ResidualSummary residual_summary(const Plane& pl) {
    ResidualSummary rs;
    for (u32 y = 0; y < pl.h; ++y) {
        const u8* row = pl.d.data() + static_cast<size_t>(y) * pl.w;
        int prev = 0;
        for (u32 x = 0; x < pl.w; ++x) {
            int r = sdiff(row[x], prev);
            prev = row[x];
            rs.hist[static_cast<size_t>(r + 128)]++;
            rs.samples++;
            if (r == 0) rs.zero++;
            if (r >= -2 && r <= 1) rs.in2++;
            if (r >= -8 && r <= 7) rs.in4++;
            const u64 a = static_cast<u64>(r < 0 ? -r : r);
            rs.abs_sum += a; rs.sq_sum += a * a;
            if (static_cast<int>(a) > rs.max_abs) rs.max_abs = static_cast<int>(a);
        }
    }
    return rs;
}

static J hist_json(const ResidualSummary& rs) {
    J a = J::arr();
    for (u64 v : rs.hist) a.add(v);
    return a;
}

static J residual_json(const ResidualSummary& rs) {
    return J::obj({
        {"samples", rs.samples},
        {"zero", rs.zero},
        {"zero_share", rs.samples ? static_cast<double>(rs.zero) / static_cast<double>(rs.samples) : 0.0},
        {"mean_abs", rs.mean_abs()},
        {"stddev", std::sqrt(rs.variance())},
        {"max_abs", rs.max_abs},
        {"in_diff2_samples", rs.in2},
        {"in_diff2_sample_share", rs.samples ? static_cast<double>(rs.in2) / static_cast<double>(rs.samples) : 0.0},
        {"in_diff4_samples", rs.in4},
        {"in_diff4_sample_share", rs.samples ? static_cast<double>(rs.in4) / static_cast<double>(rs.samples) : 0.0},
        {"outside_diff4_samples", rs.samples - rs.in4},
        {"outside_diff4_sample_share", rs.samples ? static_cast<double>(rs.samples - rs.in4) / static_cast<double>(rs.samples) : 0.0},
    });
}

static ModeCounts count_plane_blocks(const Plane& pl, int N) {
    ModeCounts mc;
    for (u32 y = 0; y < pl.h; ++y) {
        const u8* row = pl.d.data() + static_cast<size_t>(y) * pl.w;
        for (u32 x0 = 0; x0 < pl.w; x0 += static_cast<u32>(N)) {
            u32 len = std::min<u32>(static_cast<u32>(N), pl.w - x0);
            if (len < static_cast<u32>(N)) { mc.tails++; mc.tail_samples += len; continue; }
            Kind k = classify_full(row + x0, N, x0 ? row[x0 - 1] : 0);
            mc.full++;
            switch (k) { case K_RUN: mc.RUN++; break; case K_DIFF2: mc.DIFF2++; break; case K_DIFF4: mc.DIFF4++; break; case K_RAW: mc.RAW++; break; default: break; }
        }
    }
    return mc;
}

struct CompE2 { std::string name; ResidualSummary rs; ModeCounts mc; };
struct E2Img { std::vector<CompE2> comps; ModeCounts total; };

static E2Img compute_e2(const std::vector<Plane>& planes) {
    E2Img r;
    for (const Plane& pl : planes) {
        CompE2 c; c.name = pl.name;
        c.rs = residual_summary(pl);
        c.mc = count_plane_blocks(pl, 16);
        r.total.full += c.mc.full; r.total.tails += c.mc.tails; r.total.tail_samples += c.mc.tail_samples;
        r.total.RUN += c.mc.RUN; r.total.DIFF2 += c.mc.DIFF2; r.total.DIFF4 += c.mc.DIFF4; r.total.RAW += c.mc.RAW;
        r.comps.push_back(std::move(c));
    }
    return r;
}

static u64 variant_diff4_only_bytes(const ModeCounts& mc) {
    return mc.RUN + (mc.DIFF2 + mc.DIFF4) * 9 + mc.RAW * 17 + mc.tail_samples;
}
static u64 variant_diff2_only_bytes(const ModeCounts& mc) {
    return mc.RUN + mc.DIFF2 * 5 + (mc.DIFF4 + mc.RAW) * 17 + mc.tail_samples;
}

static void put_image_meta(J& o, const Image& im) {
    o.put("id", im.id); o.put("label", im.label); o.put("source", im.source);
    o.put("family", im.family); o.put("content", im.content); o.put("layout", im.layout);
    o.put("width", im.w); o.put("height", im.h); o.put("pixels", pixel_count(im));
}

static J e2_component_json(const CompE2& c, u64 pixels) {
    J o = J::obj();
    o.put("name", c.name);
    o.put("samples", c.rs.samples);
    o.put("hist", hist_json(c.rs));
    o.put("residual", residual_json(c.rs));
    o.put("full_blocks", c.mc.full);
    o.put("tails", c.mc.tails);
    o.put("tail_samples", c.mc.tail_samples);
    o.put("modes", J::obj({{"RUN", c.mc.RUN}, {"DIFF2", c.mc.DIFF2}, {"DIFF4", c.mc.DIFF4}, {"RAW", c.mc.RAW}}));
    const u64 bytes = mode_bytes(c.mc, 16);
    o.put("bytes_by_mode", J::obj({{"RUN", c.mc.RUN}, {"DIFF2", c.mc.DIFF2 * 5}, {"DIFF4", c.mc.DIFF4 * 9}, {"RAW", c.mc.RAW * 17}, {"TAIL", c.mc.tail_samples}, {"total", bytes}}));
    o.put("bytes_total", bytes);
    o.put("bpp", static_cast<double>(bytes) * 8.0 / static_cast<double>(pixels));
    return o;
}

static J e2_totals_json(const ModeCounts& t, u64 pixels) {
    const u64 bytes = mode_bytes(t, 16);
    J o = J::obj();
    o.put("full_blocks", t.full); o.put("tails", t.tails); o.put("tail_samples", t.tail_samples);
    o.put("modes", J::obj({{"RUN", t.RUN}, {"DIFF2", t.DIFF2}, {"DIFF4", t.DIFF4}, {"RAW", t.RAW}}));
    o.put("bytes_by_mode", J::obj({{"RUN", t.RUN}, {"DIFF2", t.DIFF2 * 5}, {"DIFF4", t.DIFF4 * 9}, {"RAW", t.RAW * 17}, {"TAIL", t.tail_samples}, {"total", bytes}}));
    o.put("bytes_total", bytes);
    o.put("bpp", static_cast<double>(bytes) * 8.0 / static_cast<double>(pixels));
    const u64 b4 = variant_diff4_only_bytes(t), b2 = variant_diff2_only_bytes(t);
    o.put("variants", J::obj({
        {"baseline", J::obj({{"bytes", bytes}, {"bpp", static_cast<double>(bytes) * 8.0 / static_cast<double>(pixels)}})},
        {"diff4_only", J::obj({{"bytes", b4}, {"bpp", static_cast<double>(b4) * 8.0 / static_cast<double>(pixels)}})},
        {"diff2_only", J::obj({{"bytes", b2}, {"bpp", static_cast<double>(b2) * 8.0 / static_cast<double>(pixels)}})},
    }));
    return o;
}



// ---------------------------------------------------------------------------
// E1：逐像素 QOI 统计（镜像 third_party/qoi.h 的参考编码器）
// ---------------------------------------------------------------------------
struct QoiStats {
    u64 total_bytes = 0, own_total_bytes = 0, ref_total_bytes = 0;
    bool size_match = false;
    u64 run_chunks = 0, index_chunks = 0, diff_chunks = 0, luma_chunks = 0, rgb_chunks = 0, rgba_chunks = 0;
    u64 run_pixels = 0, lookups = 0, index_conflicts = 0, index_overwrites = 0;
    u64 unique_colors = 0;
};

static u64 qoi_reference_bytes(const Image& im) {
    const size_t n = static_cast<size_t>(im.w) * im.h;
    std::vector<u8> arena(n * static_cast<size_t>(im.channels + 1) + 14 + 8 + 64);
    qoipp_bench::qoi_ref_set_arena(arena.data());
    qoi_desc d{};
    d.width = im.w; d.height = im.h; d.channels = static_cast<unsigned char>(im.channels); d.colorspace = 0;
    int len = 0;
    void* out = qoi_encode(im.pixels.data(), &d, &len);
    if (out == nullptr || out != arena.data() || len <= 0) { g_failures.push_back("qoi reference encode failed: " + im.id); return 0; }
    return static_cast<u64>(len);
}

static QoiStats qoi_stats(const Image& im) {
    QoiStats st;
    const size_t n = static_cast<size_t>(im.w) * im.h;
    const int ch = im.channels;
    std::array<u32, 64> index{};
    std::array<bool, 64> written{};
    u32 px_prev = (255u << 24); // r=0,g=0,b=0,a=255
    int run = 0;
    u64 p = 0;
    std::vector<u32> colors; colors.reserve(n);
    for (size_t i = 0; i < n; ++i) {
        const u8* q = im.pixels.data() + i * static_cast<size_t>(ch);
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
                if (written[static_cast<size_t>(idx)]) { st.index_conflicts++; st.index_overwrites++; }
                index[static_cast<size_t>(idx)] = cur; written[static_cast<size_t>(idx)] = true;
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
    st.ref_total_bytes = qoi_reference_bytes(im);
    st.size_match = (st.ref_total_bytes == st.own_total_bytes);
    st.total_bytes = st.ref_total_bytes;
    if (!st.size_match) g_failures.push_back("qoi own bytes != reference: " + im.id);
    if ((st.run_chunks + st.index_chunks + st.diff_chunks + st.luma_chunks + st.rgb_chunks + st.rgba_chunks) == 0) g_failures.push_back("qoi no chunks: " + im.id);
    return st;
}

static J qoi_json(const QoiStats& s, const Image& im) {
    const u64 px = pixel_count(im);
    J o = J::obj();
    o.put("encoder", "third_party/qoi.h reference via benchmark/qoi_ref.cpp (arena)");
    o.put("total_bytes", s.total_bytes);
    o.put("total_bpp", static_cast<double>(s.total_bytes) * 8.0 / static_cast<double>(px));
    o.put("header_bytes", 14); o.put("padding_bytes", 8);
    o.put("payload_bytes", s.own_total_bytes - 22);
    o.put("payload_bpp", static_cast<double>(s.own_total_bytes - 22) * 8.0 / static_cast<double>(px));
    o.put("own_total_bytes", s.own_total_bytes);
    o.put("reference_total_bytes", s.ref_total_bytes);
    o.put("size_match", s.size_match);
    o.put("chunks", J::obj({{"RUN", s.run_chunks}, {"INDEX", s.index_chunks}, {"DIFF", s.diff_chunks}, {"LUMA", s.luma_chunks}, {"RGB", s.rgb_chunks}, {"RGBA", s.rgba_chunks}}));
    o.put("chunk_bytes", J::obj({{"RUN", s.run_chunks}, {"INDEX", s.index_chunks}, {"DIFF", s.diff_chunks}, {"LUMA", s.luma_chunks * 2}, {"RGB", s.rgb_chunks * 4}, {"RGBA", s.rgba_chunks * 5}}));
    o.put("run_pixels", s.run_pixels);
    o.put("run_pixel_share", static_cast<double>(s.run_pixels) / static_cast<double>(px));
    o.put("non_run_pixels", s.lookups);
    o.put("index_hits", s.index_chunks);
    o.put("index_hit_rate_non_run", s.lookups ? static_cast<double>(s.index_chunks) / static_cast<double>(s.lookups) : 0.0);
    o.put("index_share_all_pixels", static_cast<double>(s.index_chunks) / static_cast<double>(px));
    o.put("index_slot_conflicts", s.index_conflicts);
    o.put("index_overwrites", s.index_overwrites);
    o.put("unique_colors", s.unique_colors);
    o.put("unique_color_share", static_cast<double>(s.unique_colors) / static_cast<double>(px));
    return o;
}

// QOY 参考编码器实际字节数（仅 4:2:0；输入沿用 benchmark 的块交错参考布局）。
static u64 qoy_reference_bytes(const Image& im, bool& ok) {
    qoypp_bench::planar_image pim;
    pim.width = im.w; pim.height = im.h; pim.cw = im.cw; pim.ch = im.ch;
    pim.y = im.planes[0].d; pim.u = im.planes[1].d; pim.v = im.planes[2].d;
    const bool alpha = im.hasAlpha;
    if (alpha) pim.a = im.planes[3].d; else pim.a.assign(static_cast<size_t>(im.w) * im.h, 255);
    pim.alpha_varying = alpha;
    auto blocks = qoypp_bench::make_reference_blocks(pim, alpha);
    const size_t arena_sz = static_cast<size_t>(im.w) * im.h * 5 + (1u << 20);
    std::vector<u8> arena(arena_sz, 0);
    qoy_ref_set_arena(arena.data());
    int len = qoy_ref_encode_blocks(blocks.data(), im.w, im.h, alpha ? 4u : 3u, 0u);
    if (len <= 0) { ok = false; g_failures.push_back("qoy reference encode failed: " + im.id); return 0; }
    ok = true;
    return static_cast<u64>(len);
}

// ---------------------------------------------------------------------------
// E4：RGB 跨通道变换（G、R-G、B-G、A 独立；所有运算按模 256）
// ---------------------------------------------------------------------------
static std::vector<Plane> make_cross_planes(const Image& im) {
    std::vector<Plane> out;
    const size_t n = static_cast<size_t>(im.w) * im.h;
    const Plane& R = im.planes[0]; const Plane& G = im.planes[1]; const Plane& B = im.planes[2];
    Plane g; g.name = "G"; g.w = im.w; g.h = im.h; g.d = G.d; out.push_back(std::move(g));
    Plane rg; rg.name = "R-G"; rg.w = im.w; rg.h = im.h; rg.d.resize(n);
    Plane bg; bg.name = "B-G"; bg.w = im.w; bg.h = im.h; bg.d.resize(n);
    for (size_t i = 0; i < n; ++i) {
        rg.d[i] = static_cast<u8>((static_cast<int>(R.d[i]) - static_cast<int>(G.d[i])) & 255);
        bg.d[i] = static_cast<u8>((static_cast<int>(B.d[i]) - static_cast<int>(G.d[i])) & 255);
    }
    out.push_back(std::move(rg)); out.push_back(std::move(bg));
    if (im.hasAlpha) { Plane a = im.planes[3]; a.name = "A"; out.push_back(std::move(a)); }
    return out;
}

static J e4_domain_json(const Image& im, const std::vector<Plane>& planes) {
    const u64 px = pixel_count(im);
    const E2Img e2 = compute_e2(planes);
    J comps = J::arr();
    for (const CompE2& c : e2.comps) comps.add(e2_component_json(c, px));
    const auto blocks = build_scan_blocks(planes, im.w, im.h, im.cw, im.ch, im.is420);
    J dict = J::obj();
    const int idx[3] = {0, 3, 4};
    for (int i = 0; i < 3; ++i) {
        const PipeSpec& spec = kPipes[idx[i]];
        const PipeStats st = run_pipeline(blocks, planes, 16, spec.policy, spec.hk);
        dict.put(spec.name, pipe_json(st, 16, px, spec));
    }
    J o = J::obj();
    o.put("components", comps);
    o.put("totals", e2_totals_json(e2.total, px));
    o.put("dict", dict);
    return o;
}

// ---------------------------------------------------------------------------
// E5：块大小 8/16/32 的标签 + 载荷理论成本模型。
// 成本：RUN 1 B，INDEX 1 B，DIFF2 1+ceil(N*2/8) B，DIFF4 1+ceil(N*4/8) B，
// RAW 1+N B，短尾 n B。N=8/16/32 时 N 为 4 的倍数，公式取 N/4、N/2。
// 字典灵敏度采用统一的「平面 -> 行 -> 块」顺序（不与 E3 的组交错顺序比较）。
// ---------------------------------------------------------------------------
static J e5_sizes_json(const Image& im) {
    const u64 px = pixel_count(im);
    J sizes = J::obj();
    const int ns[3] = {8, 16, 32};
    const int idx[3] = {0, 3, 4};
    for (int ni = 0; ni < 3; ++ni) {
        const int N = ns[ni];
        const auto blocks = build_rowmajor_blocks(im.planes, N);
        J pipes = J::obj();
        for (int i = 0; i < 3; ++i) {
            const PipeSpec& spec = kPipes[idx[i]];
            const PipeStats st = run_pipeline(blocks, im.planes, N, spec.policy, spec.hk);
            pipes.put(spec.name, pipe_json(st, N, px, spec));
        }
        sizes.put(std::to_string(N), pipes);
    }
    return sizes;
}

// ---------------------------------------------------------------------------
// E6：4:2:0 下行 Y 的 2D 预测器。仅对下行 (y = 1,3,5,...) 的 Y 样本统计；
// 上/左/左上均取原始无损重建值（等价于逐样本无损还原后的邻居）。
// 边界：行首左值 L=0；缺少左上 UL 的预测器在 x=0 回退 LEFT；UP 总有 U。
// Paeth 平局顺序 L、U、UL；Gradient 使用有符号 32 位中间值不截断。
// ---------------------------------------------------------------------------
enum Pred { P_LEFT = 0, P_UP, P_UPLEFT, P_GRAD, P_AVG, P_PAETH, P_COUNT };
static const char* pred_name(Pred p) {
    switch (p) {
    case P_LEFT: return "LEFT"; case P_UP: return "UP"; case P_UPLEFT: return "UP_LEFT";
    case P_GRAD: return "Gradient"; case P_AVG: return "Average"; default: return "Paeth";
    }
}

static int predictor_value(Pred p, int l, int u, int ul, bool has_ul) {
    switch (p) {
    case P_LEFT: return l;
    case P_UP: return u;
    case P_UPLEFT: return has_ul ? ul : l;
    case P_GRAD: return has_ul ? (l + u - ul) : l;
    case P_AVG: return (l + u) >> 1;
    case P_PAETH: {
        if (!has_ul) return l;
        const int g = l + u - ul;
        const int pa = std::abs(g - l), pb = std::abs(g - u), pc = std::abs(g - ul);
        if (pa <= pb && pa <= pc) return l;
        if (pb <= pc) return u;
        return ul;
    }
    }
    return l;
}

struct PredEval { ResidualSummary rs; ModeCounts mc; u64 lower_rows = 0; u64 fallback_samples = 0; };

static PredEval eval_pred(const std::vector<u8>& y, u32 W, u32 H, Pred p) {
    PredEval e;
    const bool needs_ul = (p == P_UPLEFT || p == P_GRAD || p == P_PAETH);
    std::vector<int> res(W);
    for (u32 row = 1; row < H; row += 2) {
        e.lower_rows++;
        const u8* cur = y.data() + static_cast<size_t>(row) * W;
        const u8* up = y.data() + static_cast<size_t>(row - 1) * W;
        for (u32 x = 0; x < W; ++x) {
            const int l = x ? cur[x - 1] : 0;
            const int u = up[x];
            const int ul = x ? up[x - 1] : 0;
            const bool has_ul = x > 0;
            if (needs_ul && !has_ul) e.fallback_samples++;
            const int pv = predictor_value(p, l, u, ul, has_ul);
            const int r = sdiff(cur[x], pv);
            res[x] = r;
            e.rs.hist[static_cast<size_t>(r + 128)]++;
            e.rs.samples++;
            if (r == 0) e.rs.zero++;
            if (r >= -2 && r <= 1) e.rs.in2++;
            if (r >= -8 && r <= 7) e.rs.in4++;
            const u64 a = static_cast<u64>(r < 0 ? -r : r);
            e.rs.abs_sum += a; e.rs.sq_sum += a * a;
            if (static_cast<int>(a) > e.rs.max_abs) e.rs.max_abs = static_cast<int>(a);
        }
        for (u32 x0 = 0; x0 < W; x0 += 16) {
            const u32 len = std::min<u32>(16u, W - x0);
            if (len < 16u) { e.mc.tails++; e.mc.tail_samples += len; continue; }
            bool z = true, d2 = true, d4 = true;
            for (u32 i = 0; i < 16u; ++i) {
                const int r = res[x0 + i];
                if (r != 0) z = false;
                if (r < -2 || r > 1) d2 = false;
                if (r < -8 || r > 7) d4 = false;
            }
            e.mc.full++;
            if (z) e.mc.RUN++;
            else if (d2) e.mc.DIFF2++;
            else if (d4) e.mc.DIFF4++;
            else e.mc.RAW++;
        }
    }
    return e;
}

static J e6_image_json(const Image& im, const E2Img& e2) {
    const u64 px = pixel_count(im);
    const u64 baseline_total = mode_bytes(e2.total, 16);
    const std::vector<u8>& y = im.planes[0].d;
    std::array<PredEval, P_COUNT> ev;
    for (int pi = 0; pi < static_cast<int>(P_COUNT); ++pi) ev[static_cast<size_t>(pi)] = eval_pred(y, im.w, im.h, static_cast<Pred>(pi));
    const u64 left_lower_bytes = mode_bytes(ev[P_LEFT].mc, 16);
    J preds = J::obj();
    for (int pi = 0; pi < static_cast<int>(P_COUNT); ++pi) {
        const PredEval& e = ev[static_cast<size_t>(pi)];
        const u64 lb = mode_bytes(e.mc, 16);
        J q = J::obj();
        q.put("fallback_samples", e.fallback_samples);
        q.put("residual", residual_json(e.rs));
        q.put("hist", hist_json(e.rs));
        q.put("blocks", J::obj({{"full", e.mc.full}, {"tails", e.mc.tails}, {"tail_samples", e.mc.tail_samples}, {"RUN", e.mc.RUN}, {"DIFF2", e.mc.DIFF2}, {"DIFF4", e.mc.DIFF4}, {"RAW", e.mc.RAW}}));
        q.put("lower_y_bytes", lb);
        q.put("bits_per_lower_y_sample", e.rs.samples ? static_cast<double>(lb) * 8.0 / static_cast<double>(e.rs.samples) : 0.0);
        const u64 est = baseline_total - left_lower_bytes + lb;
        q.put("estimated_total_bytes", est);
        q.put("estimated_bpp", static_cast<double>(est) * 8.0 / static_cast<double>(px));
        preds.put(pred_name(static_cast<Pred>(pi)), q);
    }
    J o = J::obj();
    put_image_meta(o, im);
    o.put("lower_rows", ev[P_LEFT].lower_rows);
    o.put("lower_samples", ev[P_LEFT].rs.samples);
    o.put("baseline_nodict_total_bytes", baseline_total);
    o.put("baseline_nodict_bpp", static_cast<double>(baseline_total) * 8.0 / static_cast<double>(px));
    o.put("left_lower_y_bytes", left_lower_bytes);
    o.put("predictors", preds);
    return o;
}



// ---------------------------------------------------------------------------
// E8：组级长匹配（当前完整组与同组行左侧完整组完全相同）。
// 组：RGB/RGBA 16x1 像素；4:2:0 32x2 像素（含 Y 两块/行 + U/V 各一块，A 追加）。
// 完整组：组内所有分量块均为全长 16 样本。行首组不参与匹配；尾部不完整组
// 不参与匹配也不计入完整组分母。主口径比较全部逻辑分量；次口径对 4:2:0 只
// 比较 Y，对 RGBA 忽略 A。
// ---------------------------------------------------------------------------
struct E8Stats {
    u64 pixels = 0;
    u64 group_rows = 0, complete_rows = 0;
    u64 complete_groups = 0, incomplete_groups = 0;
    u64 eligible_groups = 0, repeats = 0;
    u64 sec_eligible = 0, sec_repeats = 0;
    u64 complete_group_baseline_bytes = 0, repeated_baseline_bytes = 0, ideal_savings = 0;
    u64 nodict_total_bytes = 0;
    std::vector<u64> runs, sec_runs;
};

static u64 cost_block16(const Plane& pl, u32 row, u32 x0) {
    const u8* q = pl.d.data() + static_cast<size_t>(row) * pl.w + x0;
    const int left = x0 ? q[-1] : 0;
    return cost16(classify_full(q, 16, left));
}

static J run_stats_json(const std::vector<u64>& runs) {
    std::array<u64, 9> buckets{};
    u64 total = 0, mx = 0;
    for (u64 l : runs) {
        total += l;
        if (l > mx) mx = l;
        int bi;
        if (l <= 4) bi = static_cast<int>(l) - 1;
        else if (l <= 8) bi = 4;
        else if (l <= 16) bi = 5;
        else if (l <= 32) bi = 6;
        else if (l <= 64) bi = 7;
        else bi = 8;
        buckets[static_cast<size_t>(bi)]++;
    }
    static const char* labels[9] = {"1", "2", "3", "4", "5-8", "9-16", "17-32", "33-64", "65+"};
    J b = J::obj();
    for (int i = 0; i < 9; ++i) b.put(labels[i], buckets[static_cast<size_t>(i)]);
    J o = J::obj();
    o.put("count", runs.size());
    o.put("total_groups", total);
    o.put("mean", runs.empty() ? 0.0 : static_cast<double>(total) / static_cast<double>(runs.size()));
    o.put("max", mx);
    o.put("buckets", b);
    return o;
}

static E8Stats compute_e8(const Image& im, u64 nodict_total_bytes) {
    E8Stats st;
    st.pixels = pixel_count(im);
    st.nodict_total_bytes = nodict_total_bytes;
    const size_t P = im.planes.size();
    if (!im.is420) {
        const u32 ng = im.w / 16;
        for (u32 y = 0; y < im.h; ++y) {
            st.group_rows++;
            if (im.w % 16 != 0) st.incomplete_groups++;
            if (ng == 0) continue;
            st.complete_rows++;
            u64 streak = 0, sstreak = 0;
            for (u32 gx = 0; gx < ng; ++gx) {
                st.complete_groups++;
                bool repeat = false, srepeat = false;
                if (gx > 0) {
                    st.eligible_groups++;
                    bool all = true;
                    for (size_t pi = 0; pi < P; ++pi) {
                        const Plane& pl = im.planes[pi];
                        const u8* p = pl.d.data() + static_cast<size_t>(y) * pl.w + static_cast<size_t>(gx) * 16;
                        if (std::memcmp(p, p - 16, 16) != 0) { all = false; break; }
                    }
                    repeat = all;
                    if (repeat) st.repeats++;
                    st.sec_eligible++;
                    const size_t secP = im.hasAlpha ? P - 1 : P;
                    bool sec = true;
                    for (size_t pi = 0; pi < secP; ++pi) {
                        const Plane& pl = im.planes[pi];
                        const u8* p = pl.d.data() + static_cast<size_t>(y) * pl.w + static_cast<size_t>(gx) * 16;
                        if (std::memcmp(p, p - 16, 16) != 0) { sec = false; break; }
                    }
                    srepeat = sec;
                    if (srepeat) st.sec_repeats++;
                }
                u64 gb = 0;
                for (size_t pi = 0; pi < P; ++pi) gb += cost_block16(im.planes[pi], y, gx * 16);
                st.complete_group_baseline_bytes += gb;
                if (repeat) {
                    st.repeated_baseline_bytes += gb;
                    st.ideal_savings += (gb > 1 ? gb - 1 : 0);
                    streak++;
                } else if (streak) { st.runs.push_back(streak); streak = 0; }
                if (srepeat) sstreak++;
                else if (sstreak) { st.sec_runs.push_back(sstreak); sstreak = 0; }
            }
            if (streak) st.runs.push_back(streak);
            if (sstreak) st.sec_runs.push_back(sstreak);
        }
        return st;
    }
    const Plane& Y = im.planes[0]; const Plane& U = im.planes[1]; const Plane& V = im.planes[2];
    const u32 ng = im.w / 32;
    const u32 ngchroma = (im.cw + 15) / 16;
    for (u32 gy = 0; gy < im.ch; ++gy) {
        st.group_rows++;
        const u32 yt = 2 * gy, yb = yt + 1;
        if (yb >= im.h) { st.incomplete_groups += ngchroma; continue; }
        st.complete_rows++;
        if (ngchroma > ng) st.incomplete_groups += ngchroma - ng;
        u64 streak = 0, sstreak = 0;
        for (u32 gx = 0; gx < ng; ++gx) {
            st.complete_groups++;
            bool repeat = false, srepeat = false;
            if (gx > 0) {
                st.eligible_groups++;
                bool all = true;
                const u8* yt0 = Y.d.data() + static_cast<size_t>(yt) * im.w + static_cast<size_t>(gx) * 32;
                const u8* yt1 = yt0 - 32;
                const u8* yb0 = Y.d.data() + static_cast<size_t>(yb) * im.w + static_cast<size_t>(gx) * 32;
                const u8* yb1 = yb0 - 32;
                if (std::memcmp(yt0, yt1, 32) != 0) all = false;
                if (all && std::memcmp(yb0, yb1, 32) != 0) all = false;
                const u8* u0 = U.d.data() + static_cast<size_t>(gy) * im.cw + static_cast<size_t>(gx) * 16;
                const u8* v0 = V.d.data() + static_cast<size_t>(gy) * im.cw + static_cast<size_t>(gx) * 16;
                if (all && std::memcmp(u0, u0 - 16, 16) != 0) all = false;
                if (all && std::memcmp(v0, v0 - 16, 16) != 0) all = false;
                if (all && P > 3) {
                    const Plane& A = im.planes[3];
                    const u8* at0 = A.d.data() + static_cast<size_t>(yt) * im.w + static_cast<size_t>(gx) * 32;
                    const u8* ab0 = A.d.data() + static_cast<size_t>(yb) * im.w + static_cast<size_t>(gx) * 32;
                    if (std::memcmp(at0, at0 - 32, 32) != 0) all = false;
                    if (all && std::memcmp(ab0, ab0 - 32, 32) != 0) all = false;
                }
                repeat = all;
                if (repeat) st.repeats++;
                st.sec_eligible++;
                srepeat = (std::memcmp(yt0, yt1, 32) == 0 && std::memcmp(yb0, yb1, 32) == 0);
                if (srepeat) st.sec_repeats++;
            }
            u64 gb = 0;
            gb += cost_block16(Y, yt, 32 * gx); gb += cost_block16(Y, yt, 32 * gx + 16);
            gb += cost_block16(Y, yb, 32 * gx); gb += cost_block16(Y, yb, 32 * gx + 16);
            gb += cost_block16(U, gy, 16 * gx); gb += cost_block16(V, gy, 16 * gx);
            if (P > 3) {
                const Plane& A = im.planes[3];
                gb += cost_block16(A, yt, 32 * gx); gb += cost_block16(A, yt, 32 * gx + 16);
                gb += cost_block16(A, yb, 32 * gx); gb += cost_block16(A, yb, 32 * gx + 16);
            }
            st.complete_group_baseline_bytes += gb;
            if (repeat) {
                st.repeated_baseline_bytes += gb;
                st.ideal_savings += (gb > 1 ? gb - 1 : 0);
                streak++;
            } else if (streak) { st.runs.push_back(streak); streak = 0; }
            if (srepeat) sstreak++;
            else if (sstreak) { st.sec_runs.push_back(sstreak); sstreak = 0; }
        }
        if (streak) st.runs.push_back(streak);
        if (sstreak) st.sec_runs.push_back(sstreak);
    }
    return st;
}

static J e8_image_json(const Image& im, const E8Stats& st) {
    J o = J::obj();
    put_image_meta(o, im);
    o.put("group_pixels", im.is420 ? 64 : 16);
    o.put("group_rows", st.group_rows);
    o.put("complete_rows", st.complete_rows);
    o.put("complete_groups", st.complete_groups);
    o.put("incomplete_groups", st.incomplete_groups);
    o.put("eligible_groups", st.eligible_groups);
    o.put("repeats", st.repeats);
    o.put("repeat_ratio_all_complete", st.complete_groups ? static_cast<double>(st.repeats) / static_cast<double>(st.complete_groups) : 0.0);
    o.put("repeat_ratio_eligible", st.eligible_groups ? static_cast<double>(st.repeats) / static_cast<double>(st.eligible_groups) : 0.0);
    o.put("repeated_group_pixels", st.repeats * (im.is420 ? 64 : 16));
    o.put("repeated_pixel_share", static_cast<double>(st.repeats * (im.is420 ? 64 : 16)) / static_cast<double>(st.pixels));
    o.put("complete_group_baseline_bytes", st.complete_group_baseline_bytes);
    o.put("repeated_baseline_bytes", st.repeated_baseline_bytes);
    o.put("ideal_savings_bytes", st.ideal_savings);
    o.put("nodict_total_bytes", st.nodict_total_bytes);
    o.put("ideal_lower_bound_bpp", (static_cast<double>(st.nodict_total_bytes) - static_cast<double>(st.ideal_savings)) * 8.0 / static_cast<double>(st.pixels));
    o.put("all_match_runs", run_stats_json(st.runs));
    o.put("secondary_match_rule", im.is420 ? "Y only (alpha ignored)" : (im.hasAlpha ? "R,G,B (alpha ignored)" : "R,G,B (same as primary)"));
    o.put("secondary", J::obj({{"eligible_groups", st.sec_eligible}, {"repeats", st.sec_repeats},
        {"repeat_ratio_all_complete", st.complete_groups ? static_cast<double>(st.sec_repeats) / static_cast<double>(st.complete_groups) : 0.0},
        {"repeat_ratio_eligible", st.sec_eligible ? static_cast<double>(st.sec_repeats) / static_cast<double>(st.sec_eligible) : 0.0},
        {"runs", run_stats_json(st.sec_runs)}}));
    return o;
}

// ---------------------------------------------------------------------------
// E2b：每个完整 16 样本块的「所需最大有符号位宽」与多档位标签+载荷模型。
// needed_bits = 0 表示全零残差（RUN）；否则为最小的 b∈1..8，使全部残差落入
// 有符号 b bit 范围 [-2^(b-1), 2^(b-1)-1]（b=2 与基线 DIFF2 的 [-2,1] 一致，
// b=4 与 DIFF4 的 [-8,7] 一致）。档位载荷 = 1 B 标签 + ceil(16*b/8) B = 1+2b B；
// 档位集合：{4}、{2,4}、{2,3,4,5,6}、{2,3,4,5,6,7}；超出集合回退 RAW (17 B)。
// RUN 固定 1 B；短尾 n 个样本 n B（无标签）。RUN 仍按基线优先判定。
// ---------------------------------------------------------------------------
struct E2bComp {
    std::string name;
    u64 full_blocks = 0, tails = 0, tail_samples = 0;
    std::array<u64, 9> need_hist{};
    std::array<u64, 4> variant_bytes{};
    std::array<std::array<u64, 8>, 4> tier_blocks{}; // [variant][0=RUN,1=2bit,2=3bit,3=4bit,4=5bit,5=6bit,6=7bit,7=RAW]
};
struct E2bImg { std::vector<E2bComp> comps; E2bComp total; };
static const u64 kTierCost[8] = {1, 5, 7, 9, 11, 13, 15, 17};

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

static int e2b_tier_for(int need, int variant) {
    if (need == 0) return 0;
    if (variant == 0) return need <= 4 ? 3 : 7;
    if (need <= 2) return 1;
    if (variant == 1) return need <= 4 ? 3 : 7;
    if (need == 3) return 2;
    if (need == 4) return 3;
    if (need == 5) return 4;
    if (need == 6) return 5;
    if (variant == 2) return 7;
    if (need == 7) return 6;
    return 7;
}

static E2bImg compute_e2b(const std::vector<Plane>& planes, const std::string& image_id) {
    E2bImg r;
    for (const Plane& pl : planes) {
        E2bComp c; c.name = pl.name;
        for (u32 y = 0; y < pl.h; ++y) {
            const u8* row = pl.d.data() + static_cast<size_t>(y) * pl.w;
            for (u32 x0 = 0; x0 < pl.w; x0 += 16) {
                const u32 len = std::min<u32>(16u, pl.w - x0);
                if (len < 16u) { c.tails++; c.tail_samples += len; continue; }
                c.full_blocks++;
                const int need = needed_bits_block(row + x0, x0 ? row[x0 - 1] : 0);
                c.need_hist[static_cast<size_t>(need)]++;
                for (int v = 0; v < 4; ++v) {
                    const int tier = e2b_tier_for(need, v);
                    c.tier_blocks[static_cast<size_t>(v)][static_cast<size_t>(tier)]++;
                    c.variant_bytes[static_cast<size_t>(v)] += kTierCost[tier];
                }
            }
        }
        for (int v = 0; v < 4; ++v) {
            c.variant_bytes[static_cast<size_t>(v)] += c.tail_samples;
            u64 sum_tiers = 0, sum_cost = 0;
            for (int t = 0; t < 8; ++t) { sum_tiers += c.tier_blocks[static_cast<size_t>(v)][static_cast<size_t>(t)]; sum_cost += c.tier_blocks[static_cast<size_t>(v)][static_cast<size_t>(t)] * kTierCost[t]; }
            if (sum_tiers != c.full_blocks) g_failures.push_back("E2b tier sum: " + image_id + "/" + c.name + "/v" + std::to_string(v));
            if (sum_cost + c.tail_samples != c.variant_bytes[static_cast<size_t>(v)]) g_failures.push_back("E2b bytes sum: " + image_id + "/" + c.name + "/v" + std::to_string(v));
        }
        u64 hs = 0; for (u64 h : c.need_hist) hs += h;
        if (hs != c.full_blocks) g_failures.push_back("E2b need hist: " + image_id + "/" + c.name);
        if (c.full_blocks * 16 + c.tail_samples != static_cast<u64>(pl.w) * pl.h) g_failures.push_back("E2b sample conservation: " + image_id + "/" + c.name);
        if (r.comps.empty()) r.total.name = "ALL";
        r.total.full_blocks += c.full_blocks; r.total.tails += c.tails; r.total.tail_samples += c.tail_samples;
        for (int b = 0; b < 9; ++b) r.total.need_hist[static_cast<size_t>(b)] += c.need_hist[static_cast<size_t>(b)];
        for (int v = 0; v < 4; ++v) {
            r.total.variant_bytes[static_cast<size_t>(v)] += c.variant_bytes[static_cast<size_t>(v)];
            for (int t = 0; t < 8; ++t) r.total.tier_blocks[static_cast<size_t>(v)][static_cast<size_t>(t)] += c.tier_blocks[static_cast<size_t>(v)][static_cast<size_t>(t)];
        }
        r.comps.push_back(std::move(c));
    }
    return r;
}

static J e2b_comp_json(const E2bComp& c, u64 pixels) {
    J o = J::obj();
    o.put("name", c.name);
    o.put("full_blocks", c.full_blocks); o.put("tails", c.tails); o.put("tail_samples", c.tail_samples);
    J h = J::obj(), hs = J::obj();
    for (int b = 0; b <= 8; ++b) {
        h.put(std::to_string(b), c.need_hist[static_cast<size_t>(b)]);
        hs.put(std::to_string(b), c.full_blocks ? static_cast<double>(c.need_hist[static_cast<size_t>(b)]) / static_cast<double>(c.full_blocks) : 0.0);
    }
    o.put("needed_bits_blocks", h);
    o.put("needed_bits_share", hs);
    static const char* vnames[4] = {"only4_raw", "two_four_raw", "tiers_2_3_4_5_6_raw", "tiers_2_to_7_raw"};
    static const char* tnames[8] = {"RUN", "T2", "T3", "T4", "T5", "T6", "T7", "RAW"};
    J vs = J::obj();
    for (int v = 0; v < 4; ++v) {
        J q = J::obj();
        const u64 b = c.variant_bytes[static_cast<size_t>(v)];
        q.put("bytes", b);
        q.put("bpp", static_cast<double>(b) * 8.0 / static_cast<double>(pixels));
        J tb = J::obj(), ts = J::obj();
        for (int t = 0; t < 8; ++t) {
            tb.put(tnames[t], c.tier_blocks[static_cast<size_t>(v)][static_cast<size_t>(t)]);
            ts.put(tnames[t], c.full_blocks ? static_cast<double>(c.tier_blocks[static_cast<size_t>(v)][static_cast<size_t>(t)]) / static_cast<double>(c.full_blocks) : 0.0);
        }
        q.put("tier_blocks", tb);
        q.put("tier_share", ts);
        vs.put(vnames[v], q);
    }
    o.put("variants", vs);
    return o;
}

// ---------------------------------------------------------------------------
// 主程序
// ---------------------------------------------------------------------------
static void write_text(const std::string& path, const std::string& text) {
    std::ofstream f(path, std::ios::binary);
    if (!f) { std::cerr << "cannot write " << path << "\n"; std::exit(4); }
    f.write(text.data(), static_cast<std::streamsize>(text.size()));
    if (!f.good()) { std::cerr << "write failed " << path << "\n"; std::exit(4); }
}

static J component_block_summary_json(const std::map<std::string, PipeStats>& ps, u64 px) {
    J cb = J::obj();
    const char* names[5] = {"none", "direct_sum", "direct_fnv1a", "direct_fmix", "fifo"};
    for (const char* n : names) cb.put(std::string(n) + "_bpp", static_cast<double>(mode_bytes(ps.at(n).mc, 16)) * 8.0 / static_cast<double>(px));
    std::string best; double bestbpp = 1e300;
    for (int i = 1; i < 5; ++i) {
        const double b = static_cast<double>(mode_bytes(ps.at(names[i]).mc, 16)) * 8.0 / static_cast<double>(px);
        if (b < bestbpp) { bestbpp = b; best = names[i]; }
    }
    cb.put("best_dict", best);
    cb.put("best_dict_bpp", bestbpp);
    cb.put("assumed_header_bytes", 32);
    cb.put("none_total_bpp_with_header_32b", static_cast<double>(mode_bytes(ps.at("none").mc, 16) + 32) * 8.0 / static_cast<double>(px));
    cb.put("best_dict_total_bpp_with_header_32b", static_cast<double>(mode_bytes(ps.at(best).mc, 16) + 32) * 8.0 / static_cast<double>(px));
    return cb;
}

int main(int argc, char** argv) {
    if (argc < 3) { std::cerr << "usage: stats_tool <repo-root> <output-dir>\n"; return 2; }
    const std::string root = argv[1];
    const std::string outdir = argv[2];
    const std::string realdir = root + "/bin/qoi-next-research/data/real";
    std::filesystem::create_directories(outdir);

    std::vector<Image> images;
    for (const auto& sp : qoipp_bench::image_specs()) {
        auto c = qoipp_bench::generate_image(sp, 1024);
        images.push_back(make_image_from_case(c));
    }
    for (const auto& sp : qoypp_bench::image_specs()) {
        if (sp.odd || sp.content == qoypp_bench::content_kind::external_nv12) continue;
        auto p = qoypp_bench::generate_planar(sp, 1024, 1024);
        images.push_back(make_image_from_planar(sp, p));
    }
    struct RealDesc { const char* name; u32 w, h, cw, ch; };
    const RealDesc real[] = {
        {"win_img0", 3840, 2400, 1920, 1200},
        {"win_img28", 3840, 2400, 1920, 1200},
        {"win_img50", 280, 175, 140, 88},
    };
    for (const auto& r : real) images.push_back(make_real_rgb(r.name, r.w, r.h, realdir + "/" + r.name + "_rgb24.raw"));
    for (const auto& r : real) images.push_back(make_real_i420(r.name, r.w, r.h, r.cw, r.ch, realdir + "/" + r.name + "_i420.raw"));

    // NV12 仅用于布局等价性核对：去交错后的 U/V 应与 I420 逐字节一致。
    J nv12check = J::obj();
    for (const auto& r : real) {
        const Image i420 = make_real_i420(r.name, r.w, r.h, r.cw, r.ch, realdir + "/" + r.name + "_i420.raw");
        const u64 ysz = static_cast<u64>(r.w) * r.h, csz = static_cast<u64>(r.cw) * r.ch;
        const std::vector<u8> raw = read_exact(realdir + "/" + r.name + "_nv12.raw", ysz + 2 * csz, std::string(r.name) + " nv12");
        bool ok = true;
        for (u64 i = 0; i < csz && ok; ++i) {
            if (raw[static_cast<size_t>(ysz + 2 * i)] != i420.planes[1].d[static_cast<size_t>(i)] ||
                raw[static_cast<size_t>(ysz + 2 * i + 1)] != i420.planes[2].d[static_cast<size_t>(i)]) ok = false;
        }
        bool yok = (std::memcmp(raw.data(), i420.planes[0].d.data(), static_cast<size_t>(ysz)) == 0);
        nv12check.put(r.name, J::obj({{"y_equals_i420_y", yok}, {"u_equals_i420_u", ok}, {"v_equals_i420_v", ok}}));
        if (!ok || !yok) g_failures.push_back(std::string("NV12/I420 logical mismatch: ") + r.name);
    }

    J e1i = J::arr(), e2i = J::arr(), e2bi = J::arr(), e3i = J::arr(), e3bi = J::arr(), e4i = J::arr(), e5i = J::arr(), e6i = J::arr(), e8i = J::arr();
    for (const Image& im : images) {
        const u64 px = pixel_count(im);
        const auto blocks = build_scan_blocks(im.planes, im.w, im.h, im.cw, im.ch, im.is420);
        const E2Img e2 = compute_e2(im.planes);
        {
            J o = J::obj(); put_image_meta(o, im);
            J comps = J::arr();
            for (const CompE2& c : e2.comps) comps.add(e2_component_json(c, px));
            o.put("components", comps);
            o.put("totals", e2_totals_json(e2.total, px));
            e2i.add(o);
        }
        {
            const E2bImg e2b = compute_e2b(im.planes, im.id);
            J o = J::obj(); put_image_meta(o, im);
            J comps = J::arr();
            for (const E2bComp& c : e2b.comps) comps.add(e2b_comp_json(c, px));
            o.put("components", comps);
            o.put("totals", e2b_comp_json(e2b.total, px));
            e2bi.add(o);
        }
        std::map<std::string, PipeStats> ps;
        {
            J pipes = J::obj();
            for (const auto& spec : kPipes) {
                const PipeStats st = run_pipeline(blocks, im.planes, 16, spec.policy, spec.hk);
                ps[spec.name] = st;
                pipes.put(spec.name, pipe_json(st, 16, px, spec));
            }
            J o = J::obj(); put_image_meta(o, im); o.put("pipelines", pipes); e3i.add(o);
            const PipeStats& s = ps["none"];
            const bool ok = s.mc.full == e2.total.full && s.mc.tails == e2.total.tails && s.mc.tail_samples == e2.total.tail_samples &&
                s.mc.RUN == e2.total.RUN && s.mc.DIFF2 == e2.total.DIFF2 && s.mc.DIFF4 == e2.total.DIFF4 && s.mc.RAW == e2.total.RAW &&
                mode_bytes(s.mc, 16) == mode_bytes(e2.total, 16);
            if (!ok) g_failures.push_back("E3 none != E2: " + im.id);
            for (const auto& kv : ps) {
                const PipeStats& t = kv.second;
                if (t.mc.RUN + t.mc.INDEX + t.mc.DIFF2 + t.mc.DIFF4 + t.mc.RAW != t.mc.full) g_failures.push_back("mode sum: " + im.id + "/" + kv.first);
                if (t.mc.full != e2.total.full || t.mc.tails != e2.total.tails || t.mc.tail_samples != e2.total.tail_samples) g_failures.push_back("block counts: " + im.id + "/" + kv.first);
            }
        }
        {
            u64 total_samples = 0;
            for (const CompE2& c : e2.comps) total_samples += c.rs.samples;
            const u64 expect = im.is420 ? (static_cast<u64>(im.w) * im.h + 2 * static_cast<u64>(im.cw) * im.ch + (im.hasAlpha ? static_cast<u64>(im.w) * im.h : 0))
                                        : static_cast<u64>(im.w) * im.h * im.planes.size();
            if (total_samples != expect) g_failures.push_back("sample sum: " + im.id);
        }
        {
            J o = J::obj(); put_image_meta(o, im);
            J bp = J::obj();
            struct WSpec { const char* name; int policy; HK hk; };
            const WSpec ws[2] = {{"direct_fmix", 1, HK::FMIX}, {"fifo", 2, HK::FMIX}};
            for (const WSpec& w : ws) {
                const PipeStats& base = ps.at(w.name);
                const PipeStats wa = run_pipeline_writeall(blocks, im.planes, 16, w.policy, w.hk);
                if (wa.mc.RUN + wa.mc.INDEX + wa.mc.DIFF2 + wa.mc.DIFF4 + wa.mc.RAW != wa.mc.full) g_failures.push_back("E3b mode sum: " + im.id + "/" + w.name);
                if (wa.mc.full != base.mc.full) g_failures.push_back("E3b full mismatch: " + im.id + "/" + w.name);
                if (wa.lookups != wa.mc.full - wa.mc.RUN) g_failures.push_back("E3b lookups: " + im.id + "/" + w.name);
                if (wa.hits != wa.mc.INDEX) g_failures.push_back("E3b hits: " + im.id + "/" + w.name);
                if (wa.inserts != wa.mc.full) g_failures.push_back("E3b writes != full: " + im.id + "/" + w.name);
                J pj = J::obj();
                pj.put("baseline", e3b_dict_json(base, px, false));
                pj.put("write_all", e3b_dict_json(wa, px, true));
                pj.put("delta_bpp", static_cast<double>(mode_bytes(wa.mc, 16)) * 8.0 / static_cast<double>(px) - static_cast<double>(mode_bytes(base.mc, 16)) * 8.0 / static_cast<double>(px));
                pj.put("delta_hits", static_cast<long long>(wa.hits) - static_cast<long long>(base.hits));
                pj.put("delta_hit_rate", (wa.lookups ? static_cast<double>(wa.hits) / static_cast<double>(wa.lookups) : 0.0) - (base.lookups ? static_cast<double>(base.hits) / static_cast<double>(base.lookups) : 0.0));
                bp.put(w.name, pj);
            }
            o.put("pipelines", bp);
            e3bi.add(o);
        }
        {
            J o = J::obj(); put_image_meta(o, im);
            if (im.rgb) {
                const QoiStats q = qoi_stats(im);
                o.put("codec", "qoi");
                o.put("qoi", qoi_json(q, im));
            } else {
                bool ok = false;
                const u64 qoy = qoy_reference_bytes(im, ok);
                o.put("codec", "qoy");
                o.put("qoy", J::obj({{"encoder", "third_party/qoy.h reference via benchmark/qoy_ref.cpp (arena)"}, {"total_bytes", qoy}, {"total_bpp", static_cast<double>(qoy) * 8.0 / static_cast<double>(px)}, {"channels", im.hasAlpha ? 4 : 3}, {"encode_ok", ok}}));
            }
            o.put("component_block", component_block_summary_json(ps, px));
            e1i.add(o);
        }
        if (im.rgb) {
            J o = J::obj(); put_image_meta(o, im);
            J d = J::obj();
            d.put("identity", e4_domain_json(im, im.planes));
            d.put("cross", e4_domain_json(im, make_cross_planes(im)));
            o.put("domains", d);
            e4i.add(o);
        }
        {
            J o = J::obj(); put_image_meta(o, im);
            o.put("sizes", e5_sizes_json(im));
            e5i.add(o);
        }
        if (im.is420) e6i.add(e6_image_json(im, e2));
        {
            const E8Stats es = compute_e8(im, mode_bytes(e2.total, 16));
            e8i.add(e8_image_json(im, es));
        }
        std::cerr << "[stats] " << im.id << " done\n";
    }

    auto top = [](const char* exp, const char* title, J arr) {
        J o = J::obj();
        o.put("experiment", exp);
        o.put("title", title);
        o.put("images", std::move(arr));
        return o;
    };
    write_text(outdir + "/e1_pixel_vs_block.json", pretty(top("E1", "逐像素 QOI/QOY 对照与 16 样本分量块估算/实际 bpp", std::move(e1i))));
    write_text(outdir + "/e2_residuals_and_blocks.json", pretty(top("E2", "逐样本水平差分残差直方图与 16 样本块 RUN/DIFF2/DIFF4/RAW 分布", std::move(e2i))));
    write_text(outdir + "/e2b_tier_width.json", pretty(top("E2b", "完整 16 样本块所需最大有符号位宽与多档位标签+载荷模型", std::move(e2bi))));
    write_text(outdir + "/e3_dictionary.json", pretty(top("E3", "64 槽块字典：无/直接映射(3 种哈希)/FIFO", std::move(e3i))));
    write_text(outdir + "/e3b_write_policy.json", pretty(top("E3b", "字典写入策略诊断：仅 DIFF/RAW miss 写入 vs 所有完整块写入（direct_fmix、FIFO）", std::move(e3bi))));
    write_text(outdir + "/e4_rgb_transform.json", pretty(top("E4", "RGB 跨通道 G,R-G,B-G 与原始 R,G,B 对照", std::move(e4i))));
    write_text(outdir + "/e5_block_size.json", pretty(top("E5", "块大小 8/16/32 的标签+载荷理论成本模型", std::move(e5i))));
    write_text(outdir + "/e6_predict_y.json", pretty(top("E6", "4:2:0 下行 Y 的 LEFT/UP/UP_LEFT/Gradient/Average/Paeth", std::move(e6i))));
    write_text(outdir + "/e8_group_match.json", pretty(top("E8", "组级左侧完整组重复占比与连续长度", std::move(e8i))));

    J checks = J::obj();
    checks.put("nv12_matches_i420", nv12check);
    J fails = J::arr(); for (const auto& s : g_failures) fails.add(s);
    checks.put("failures", fails);
    checks.put("passed", g_failures.empty());
    checks.put("image_count", images.size());
    J ids = J::arr(); for (const auto& im : images) ids.add(im.id);
    checks.put("image_ids", ids);
    write_text(outdir + "/tool_checks.json", pretty(checks));

    if (!g_failures.empty()) {
        std::cerr << "tool_checks: " << g_failures.size() << " failure(s)\n";
        for (const auto& s : g_failures) std::cerr << "  - " << s << "\n";
        return 5;
    }
    std::cerr << "tool_checks: all passed (" << images.size() << " images)\n";
    return 0;
}
