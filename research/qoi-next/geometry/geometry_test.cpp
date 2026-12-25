// QOI Next geometry experiment: correctness / parity suite.
//
// Covers: 25 sizes (tiny boundaries through 3840x2401/3839x2400/3841x2400/
// 2736x1539/6400x4000) x 5 patterns x 3 layouts x policies {2,4}/{2,4,5};
// geometry encoder vs untouched lean-hot encoder; geometry SIMD/scalar
// vs untouched lean-hot and lean-tiers decoders; independent payload/tag
// scan; tail-count formula; capacity / argument / header / truncation /
// disabled+unknown tag corruption / enabled tag swaps; exhaustive small
// geometry sweep (W=1..96, H=1..8 for 420; W=1..48, H=1..3 for RGB24).
//
// All output distances are checked with guard bytes before and after dst;
// every valid decode starts with sentinel-filled dst and must reproduce raw.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "geometry_dispatch.hpp"

namespace qng = qngeom;
namespace qnh = qnhot;
namespace qnt = qntiers;

static const size_t GUARD = 64;
static const uint8_t PREFIX_BYTE = 0x11;
static const uint8_t SUFFIX_BYTE = 0x22;
static const uint8_t OUT_SENTINEL = 0xC7;

static uint32_t rd32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static void put32(uint8_t* p, uint32_t v) {
    p[0] = (uint8_t)(v & 255u); p[1] = (uint8_t)((v >> 8) & 255u);
    p[2] = (uint8_t)((v >> 16) & 255u); p[3] = (uint8_t)((v >> 24) & 255u);
}
static bool all_eq(const uint8_t* p, uint8_t v, size_t n) {
    for (size_t i = 0; i < n; ++i) if (p[i] != v) return false;
    return true;
}
static uint64_t rng_next(uint64_t& s) {
    s += 0x9E3779B97F4A7C15ull;
    uint64_t z = s;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}

struct Checker {
    long long checks = 0, failures = 0;
    std::map<std::string, std::pair<long long, long long> > cats;
    std::vector<std::string> messages;
    std::string phase = "main";
    void ck(const std::string& category, bool ok, const std::string& where, const std::string& detail = std::string()) {
        ++checks;
        const std::string key = phase + "/" + category;
        std::pair<long long, long long>& c = cats[key];
        ++c.first;
        if (!ok) {
            ++c.second; ++failures;
            if (messages.size() < 80u) {
                std::string m = key + " @ " + where;
                if (!detail.empty()) m += " : " + detail;
                messages.push_back(m);
            }
        }
    }
};

struct Coverage {
    long long main_streams = 0, main_decodes = 0;
    long long exhaustive_streams = 0, exhaustive_decodes = 0;
    long long truncation_cuts = 0, truncation_decodes = 0;
    long long corrupt_mutations = 0, tag_swaps = 0, reencodes = 0;
    long long tiers_scalar_decodes = 0;
    std::map<std::string, long long> mixed_tags;
};

static int call_dec(int which, int layout, const uint8_t* src, size_t n, uint8_t* dst, size_t dsz,
                    uint32_t w, uint32_t h, int unpack, int policy) {
    return gdisp::decode(which, layout, src, n, dst, dsz, w, h, unpack, policy);
}
static std::string append_status(std::string s, int a, int b, int c) {
    s += "simd=" + std::string(qng::status_name(a)) + ",scalar=" + std::string(qng::status_name(b))
         + ",hot=" + std::string(qng::status_name(c));
    return s;
}

// ---------------------------------------------------------------------------
// Deterministic raw-frame patterns
// ---------------------------------------------------------------------------
enum PatternId { PAT_FLAT = 0, PAT_SMOOTH = 1, PAT_RUNS = 2, PAT_MIXED = 3, PAT_NOISE = 4, PAT_COUNT = 5 };
static const char* kPatternNames[PAT_COUNT] = { "flat", "smooth", "runs", "mixed", "noise" };

enum MixedMode { MM_RUN = 0, MM_D2 = 1, MM_D4 = 2, MM_D5 = 3, MM_RAW = 4 };
static const uint8_t kModeSeq[10] = { MM_RUN, MM_D2, MM_D4, MM_D5, MM_RAW, MM_D2, MM_RUN, MM_D5, MM_D4, MM_RAW };
// Signed residual sequences for one full 16-sample block; the target tier is
// the narrowest enabled tier that contains every residual (or RAW for MM_RAW).
static const int8_t kDeltaD2[16] = { 1, -1, -2, 1, 0, -1, 1, -2, 0, 1, -1, 0, -2, 1, -1, 1 };
static const int8_t kDeltaD4[16] = { 5, -6, 7, -8, 3, -4, 1, -2, 6, -7, 2, -3, 4, -5, 0, 1 };
static const int8_t kDeltaD5[16] = { 12, -14, 15, -16, 9, -10, 11, -12, 13, -15, 8, -9, 10, -11, 14, 0 };
static const int8_t kDeltaRaw[16] = { 50, -60, 80, -90, 40, -50, 70, -80, 30, -40, 60, -70, 45, -55, 85, -95 };

static void fill_plane(uint8_t* dst, uint32_t w, uint32_t h, int pattern, uint32_t plane_id, uint64_t seed) {
    const size_t n = (size_t)w * (size_t)h;
    if (pattern == PAT_FLAT) { std::memset(dst, 0, n); return; }
    if (pattern == PAT_SMOOTH) {
        for (uint32_t y = 0; y < h; ++y) {
            const uint8_t base = (uint8_t)(seed * 29u + plane_id * 61u + y * 43u);
            const uint32_t step = 1u + ((y + plane_id + (uint32_t)(seed & 0xFFu)) % 3u) * 4u;
            for (uint32_t x = 0; x < w; ++x) dst[(size_t)y * w + x] = (uint8_t)(base + x * step);
        }
        return;
    }
    if (pattern == PAT_RUNS) {
        for (uint32_t y = 0; y < h; ++y) {
            uint64_t s = seed ^ (0xD1B54A32D192ED03ull * (uint64_t)(y + 1u) + (uint64_t)plane_id * 0x9E3779B97F4A7C15ull);
            uint8_t val = (uint8_t)(seed * 17u + plane_id * 43u + y * 11u);
            uint32_t x = 0, ri = 0;
            while (x < w) {
                uint32_t len = 16u + (uint32_t)(rng_next(s) % 49u);
                if (len > w - x) len = w - x;
                const uint32_t m = (ri + y + plane_id * 2u) % 7u;
                if (m == 1u) val = (uint8_t)(val + 1u);
                else if (m == 2u) val = (uint8_t)(val - 2u);
                else if (m == 3u) val = (uint8_t)(val + 5u);
                else if (m == 4u) val = (uint8_t)(val + 13u);
                else if (m == 5u) val = (uint8_t)(val + 80u);
                std::memset(dst + (size_t)y * w + x, val, len);
                x += len; ++ri;
            }
        }
        return;
    }
    if (pattern == PAT_MIXED) {
        for (uint32_t y = 0; y < h; ++y) {
            uint8_t cur = 0;
            uint32_t x = 0, b = 0;
            while (x < w) {
                uint32_t len = w - x; if (len > 16u) len = 16u;
                uint8_t* row = dst + (size_t)y * w + x;
                if (len == 16u) {
                    const uint32_t mi = (b + y * 3u + plane_id * 5u + (uint32_t)(seed & 0xFFFFu)) % 10u;
                    const uint32_t mode = kModeSeq[mi];
                    const int8_t* d = kDeltaD2;
                    if (mode == MM_RUN) d = kDeltaD2;
                    else if (mode == MM_D2) d = kDeltaD2;
                    else if (mode == MM_D4) d = kDeltaD4;
                    else if (mode == MM_D5) d = kDeltaD5;
                    else d = kDeltaRaw;
                    for (uint32_t i = 0; i < 16u; ++i) {
                        if (mode == MM_RUN) { row[i] = cur; }
                        else { cur = (uint8_t)(cur + (uint8_t)d[i]); row[i] = cur; }
                    }
                } else {
                    uint64_t s = seed ^ (0xA0761D6478BD642Full * (uint64_t)((size_t)y * w + x + plane_id * 7u + 1u));
                    for (uint32_t i = 0; i < len; ++i) row[i] = (uint8_t)(rng_next(s) >> 56);
                }
                x += len; ++b;
            }
        }
        return;
    }
    // PAT_NOISE: independent pseudo-random bytes.
    uint64_t s = seed ^ (0xA0761D6478BD642Full * (uint64_t)(plane_id + 1u));
    for (size_t i = 0; i < n; ++i) dst[i] = (uint8_t)(rng_next(s) >> 56);
}

static std::vector<uint8_t> make_raw(int layout, uint32_t w, uint32_t h, int pattern, uint64_t seed) {
    if (layout == qng::LAYOUT_RGB24) {
        const size_t npix = (size_t)w * (size_t)h;
        std::vector<uint8_t> r(npix), g(npix), b(npix);
        fill_plane(r.data(), w, h, pattern, 0u, seed ^ 0x1111111111111111ull);
        fill_plane(g.data(), w, h, pattern, 1u, seed ^ 0x2222222222222222ull);
        fill_plane(b.data(), w, h, pattern, 2u, seed ^ 0x3333333333333333ull);
        std::vector<uint8_t> raw(npix * 3u);
        for (size_t i = 0; i < npix; ++i) { raw[3u * i + 0u] = r[i]; raw[3u * i + 1u] = g[i]; raw[3u * i + 2u] = b[i]; }
        return raw;
    }
    const uint32_t cw = (w + 1u) / 2u, ch = (h + 1u) / 2u;
    const size_t ysize = (size_t)w * (size_t)h;
    const size_t csize = (size_t)cw * (size_t)ch;
    std::vector<uint8_t> raw(ysize + 2u * csize);
    fill_plane(raw.data(), w, h, pattern, 0u, seed ^ 0x1111111111111111ull);
    std::vector<uint8_t> u(csize), v(csize);
    fill_plane(u.data(), cw, ch, pattern, 1u, seed ^ 0x2222222222222222ull);
    fill_plane(v.data(), cw, ch, pattern, 2u, seed ^ 0x3333333333333333ull);
    if (layout == qng::LAYOUT_I420) {
        std::memcpy(raw.data() + ysize, u.data(), csize);
        std::memcpy(raw.data() + ysize + csize, v.data(), csize);
    } else {
        for (uint32_t y = 0; y < ch; ++y) {
            uint8_t* o = raw.data() + ysize + (size_t)y * (size_t)cw * 2u;
            const uint8_t* ur = u.data() + (size_t)y * cw;
            const uint8_t* vr = v.data() + (size_t)y * cw;
            for (uint32_t x = 0; x < cw; ++x) { o[2u * x + 0u] = ur[x]; o[2u * x + 1u] = vr[x]; }
        }
    }
    return raw;
}

// ---------------------------------------------------------------------------
// Independent payload/tag scanner (mirrors the documented block order)
// ---------------------------------------------------------------------------
struct ScanStats {
    bool ok = false;
    std::string err;
    size_t pos = 0;
    uint64_t full = 0, run = 0, t2 = 0, t4 = 0, t5 = 0, raw = 0;
    uint64_t tail_blocks = 0, tail_samples = 0;
    std::vector<size_t> first_tags, last_tags, first_tail_full_tags;
    std::vector<size_t> first_tail_offsets, last_tail_offsets;
    std::vector<size_t> first_tail_groups, last_tail_groups;
    std::vector<size_t> first_row_starts, last_row_starts;
};
static void add_fl(std::vector<size_t>& first, std::vector<size_t>& last, size_t v, size_t cap = 8u) {
    if (first.size() < cap) first.push_back(v);
    last.push_back(v);
    if (last.size() > cap) last.erase(last.begin());
}

struct Scanner {
    const uint8_t* d;
    size_t n;
    int layout;
    uint32_t W, H, cw, ch;
    uint32_t mask;
    size_t pos;
    ScanStats st;
    Scanner(const uint8_t* payload, size_t plen, int lay, uint32_t w, uint32_t h, int policy)
        : d(payload), n(plen), layout(lay), W(w), H(h), cw((w + 1u) / 2u), ch((h + 1u) / 2u),
          mask((uint32_t)qng::policy_mask(policy)), pos(0) {}
    bool block16(bool in_tail_group) {
        if (pos >= n) { st.err = "tag eof"; return false; }
        const size_t tp = pos;
        const uint8_t tag = d[pos++];
        add_fl(st.first_tags, st.last_tags, tp, 8u);
        if (in_tail_group && st.first_tail_full_tags.size() < 4u) st.first_tail_full_tags.push_back(tp);
        ++st.full;
        size_t need = 0;
        bool enabled = true;
        switch (tag) {
        case qng::TAG_RUN: ++st.run; need = 0; break;
        case qng::TAG_DIFF2: ++st.t2; need = 4; enabled = (mask & 0x01u) != 0; break;
        case qng::TAG_DIFF4: ++st.t4; need = 8; enabled = (mask & 0x04u) != 0; break;
        case qng::TAG_RAW: ++st.raw; need = 16; break;
        case qng::TAG_DIFF3: need = 6; enabled = (mask & 0x02u) != 0; break;
        case qng::TAG_DIFF5: ++st.t5; need = 10; enabled = (mask & 0x08u) != 0; break;
        case qng::TAG_DIFF6: need = 12; enabled = (mask & 0x10u) != 0; break;
        default: st.err = "unknown tag 0x" + std::to_string((unsigned)tag); return false;
        }
        if (!enabled) { st.err = "disabled tag 0x" + std::to_string((unsigned)tag); return false; }
        if (need > n - pos) { st.err = "payload truncated"; return false; }
        pos += need;
        return true;
    }
    bool tail(uint32_t len, bool in_tail_group) {
        if (len > n - pos) { st.err = "tail truncated"; return false; }
        if (in_tail_group) add_fl(st.first_tail_offsets, st.last_tail_offsets, pos, 8u);
        ++st.tail_blocks; st.tail_samples += len;
        pos += len;
        return true;
    }
    ScanStats run() {
        if (layout == qng::LAYOUT_RGB24) {
            const uint32_t full = W / 16u, rem = W % 16u;
            for (uint32_t y = 0; y < H; ++y) {
                add_fl(st.first_row_starts, st.last_row_starts, pos, 8u);
                for (uint32_t gx = 0; gx < full; ++gx) for (int c = 0; c < 3; ++c) if (!block16(false)) return st;
                if (rem) for (int c = 0; c < 3; ++c) if (!tail(rem, true)) return st;
            }
        } else {
            const uint32_t full_gx = W / 32u, groups_x = (W + 31u) / 32u;
            const uint32_t group_rows = (H + 1u) / 2u;
            const bool has_tail = groups_x > full_gx;
            for (uint32_t gy = 0; gy < group_rows; ++gy) {
                const bool lower = (gy * 2u + 1u) < H;
                add_fl(st.first_row_starts, st.last_row_starts, pos, 8u);
                for (uint32_t gx = 0; gx < full_gx; ++gx) {
                    if (!block16(false)) return st; if (!block16(false)) return st;
                    if (lower) { if (!block16(false)) return st; if (!block16(false)) return st; }
                    if (!block16(false)) return st; if (!block16(false)) return st;
                }
                if (has_tail) {
                    add_fl(st.first_tail_groups, st.last_tail_groups, pos, 4u);
                    const uint32_t x0 = full_gx * 32u, x1 = x0 + 16u, cx = full_gx * 16u;
                    uint32_t l0 = W - x0; if (l0 > 16u) l0 = 16u;
                    const uint32_t l1 = (x1 < W) ? ((W - x1 > 16u) ? 16u : (W - x1)) : 0u;
                    const uint32_t lc = (cx < cw) ? ((cw - cx > 16u) ? 16u : (cw - cx)) : 0u;
                    if (l0 == 16u) { if (!block16(true)) return st; }
                    else if (l0) { if (!tail(l0, true)) return st; }
                    if (l1 == 16u) { if (!block16(true)) return st; }
                    else if (l1) { if (!tail(l1, true)) return st; }
                    if (lower) {
                        if (l0 == 16u) { if (!block16(true)) return st; }
                        else if (l0) { if (!tail(l0, true)) return st; }
                        if (l1 == 16u) { if (!block16(true)) return st; }
                        else if (l1) { if (!tail(l1, true)) return st; }
                    }
                    if (lc == 16u) { if (!block16(true)) return st; if (!block16(true)) return st; }
                    else if (lc) { if (!tail(lc, true)) return st; if (!tail(lc, true)) return st; }
                }
            }
        }
        st.pos = pos;
        if (pos != n) { st.err = "trailing payload"; return st; }
        st.ok = true;
        return st;
    }
};

struct TailExpect { uint64_t blocks = 0, samples = 0; };
static TailExpect expected_tails(int layout, uint32_t W, uint32_t H) {
    TailExpect t;
    if (layout == qng::LAYOUT_RGB24) {
        const uint32_t rem = W % 16u;
        if (rem) { t.blocks = 3ull * H; t.samples = 3ull * rem * H; }
        return t;
    }
    const uint32_t cw = (W + 1u) / 2u, full_gx = W / 32u, groups_x = (W + 31u) / 32u;
    if (groups_x == full_gx) return t;
    const uint32_t x0 = full_gx * 32u, x1 = x0 + 16u, cx = full_gx * 16u;
    uint32_t l0 = W - x0; if (l0 > 16u) l0 = 16u;
    const uint32_t l1 = (x1 < W) ? ((W - x1 > 16u) ? 16u : (W - x1)) : 0u;
    const uint32_t lc = (cx < cw) ? ((cw - cx > 16u) ? 16u : (cw - cx)) : 0u;
    const uint32_t group_rows = (H + 1u) / 2u, lower_rows = H / 2u;
    for (uint32_t gy = 0; gy < group_rows; ++gy) {
        const uint32_t rows = (gy < lower_rows) ? 2u : 1u;
        if (l0 < 16u && l0 != 0u) { t.blocks += rows; t.samples += (uint64_t)rows * l0; }
        if (l1 < 16u && l1 != 0u) { t.blocks += rows; t.samples += (uint64_t)rows * l1; }
        if (lc < 16u && lc != 0u) { t.blocks += 2u; t.samples += 2ull * lc; }
    }
    return t;
}

// sizes: 24 edge/focus sizes + one explicit even control
struct SizeCase { uint32_t w, h; const char* tag; };
static const SizeCase kSizes[] = {
    {1, 1, "tiny_1x1"}, {1, 2, "tiny_1x2"}, {2, 1, "tiny_2x1"}, {3, 3, "tiny_3x3"}, {7, 5, "tiny_7x5"},
    {15, 3, "w15_h3"}, {16, 1, "w16_h1"}, {17, 2, "w17_h2"}, {23, 4, "w23_h4"}, {31, 5, "w31_h5"},
    {32, 1, "w32_h1"}, {33, 3, "w33_h3"}, {40, 5, "w40_h5"}, {47, 9, "w47_h9"}, {48, 2, "w48_h2"},
    {56, 4, "w56_h4"}, {63, 17, "w63_h17"}, {64, 3, "w64_h3"},
    {891, 800, "real_shot_891x800"}, {2736, 1539, "real_silk_2736x1539"},
    {3839, 2400, "real_ribbon_3839x2400"}, {3840, 2401, "real_ribbon_3840x2401"},
    {3841, 2400, "real_paper_3841x2400"}, {6400, 4000, "real_hires_6400x4000"},
    {3840, 2400, "even_control_3840x2400"}
};
static const size_t kSizeCount = sizeof(kSizes) / sizeof(kSizes[0]);
static const int kLayouts[3] = { qng::LAYOUT_RGB24, qng::LAYOUT_I420, qng::LAYOUT_NV12 };
static const int kPolicies[2] = { qng::POLICY_2_4, qng::POLICY_2_4_5 };

static std::string utc_now() {
    std::time_t t = std::time(0);
    std::tm tm;
    gmtime_r(&t, &tm);
    char b[40]; std::strftime(b, sizeof b, "%Y-%m-%dT%H:%M:%SZ", &tm);
    return std::string(b);
}

static std::vector<std::string> split_csv(const std::string& s) {
    std::vector<std::string> out;
    size_t p = 0;
    while (p <= s.size()) {
        size_t c = s.find(',', p); if (c == std::string::npos) c = s.size();
        std::string t = s.substr(p, c - p);
        if (!t.empty()) out.push_back(t);
        p = c + 1;
    }
    return out;
}

int main(int argc, char** argv) {
    std::string out_path, filter;
    bool do_sweep = true, do_trunc = true, do_corrupt = true;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto need = [&]() -> std::string { if (i + 1 >= argc) { std::fprintf(stderr, "missing value for %s\n", a.c_str()); std::exit(1); } return std::string(argv[++i]); };
        if (a == "--out") out_path = need();
        else if (a == "--filter") filter = need();
        else if (a == "--no-sweep") do_sweep = false;
        else if (a == "--no-trunc") do_trunc = false;
        else if (a == "--no-corrupt") do_corrupt = false;
        else { std::fprintf(stderr, "unknown argument: %s\n", a.c_str()); return 2; }
    }
    const std::string t_start = utc_now();
    Checker ck;
    Coverage cov;
    std::printf("[geometry_test] flags=%s general=%d simd=%d sizes=%zu patterns=%d\n",
                QN_GEOM_BUILD_FLAGS, (int)QN_GEOM_FORCE_GENERAL, (int)QNL_HAVE_SSE2, kSizeCount, (int)PAT_COUNT);
    std::fflush(stdout);

    for (size_t si = 0; si < kSizeCount; ++si) {
        const SizeCase& sc = kSizes[si];
        if (!filter.empty() && std::string(sc.tag).find(filter) == std::string::npos) continue;
        const uint64_t pixels = (uint64_t)sc.w * (uint64_t)sc.h;
        for (int pi = 0; pi < PAT_COUNT; ++pi) {
            for (int li = 0; li < 3; ++li) {
                const int layout = kLayouts[li];
                for (int pol = 0; pol < 2; ++pol) {
                    const int policy = kPolicies[pol];
                    ck.phase = "main";
                    const std::string where = std::string(sc.tag) + "/" + kPatternNames[pi] + "/" + qng::layout_name(layout) + "/" + qng::policy_name(policy);
                    const uint64_t seed = 0x9E3779B97F4A7C15ull * (uint64_t)(si + 1u)
                        ^ 0xBF58476D1CE4E5B9ull * (uint64_t)(pi + 1u)
                        ^ 0x94D049BB133111EBull * (uint64_t)(li + 1u)
                        ^ 0x2545F4914F6CDD1Dull * (uint64_t)(pol + 1u);
                    std::vector<uint8_t> raw = make_raw(layout, sc.w, sc.h, pi, seed);
                    const size_t need = qng::raw_bytes_for(layout, sc.w, sc.h);
                    ck.ck("raw.size", raw.size() == need, where);
                    ++cov.main_streams;
                    const size_t bound = qng::encode_bound(layout, sc.w, sc.h);
                    ck.ck("encode.bound", bound == qnh::encode_bound(layout, sc.w, sc.h) && bound == qnt::encode_bound(layout, sc.w, sc.h) &&
                          qng::raw_bytes_for(layout, sc.w, sc.h) == qnh::raw_bytes_for(layout, sc.w, sc.h), where);
                    const uint64_t exp_tags64 = qng::expected_full_tags(layout, sc.w, sc.h);
                    const uint32_t exp_tags = (uint32_t)exp_tags64;
                    ck.ck("encode.expected_tags", exp_tags64 == qnh::expected_full_tags(layout, sc.w, sc.h) &&
                          exp_tags64 == qnt::expected_full_tags(layout, sc.w, sc.h) && exp_tags64 <= 0xFFFFFFFFull, where);

                    std::vector<uint8_t> stream(bound, 0xA5);
                    size_t n = 0;
                    const int enc = gdisp::encode(gdisp::REF_GEOM, layout, raw.data(), sc.w, sc.h, stream.data(), bound, &n, policy);
                    ck.ck("encode.status", enc == qng::DEC_OK, where, qng::status_name(enc));
                    ck.ck("encode.n", n >= 32u && n <= bound, where, "n=" + std::to_string(n));
                    ck.ck("encode.sentinel", n <= bound && all_eq(stream.data() + n, 0xA5, bound - n), where);
                    stream.resize(n);
                    if (n >= 32u) {
                        bool hdr = stream[0] == 'Q' && stream[1] == 'N' && stream[2] == 'X' && stream[3] == 'T';
                        hdr = hdr && stream[4] == 1u && stream[7] == 0u;
                        hdr = hdr && stream[5] == (layout == qng::LAYOUT_RGB24 ? 0u : 1u);
                        hdr = hdr && stream[6] == (layout == qng::LAYOUT_RGB24 ? 0u : 2u);
                        hdr = hdr && rd32(stream.data() + 8) == sc.w && rd32(stream.data() + 12) == sc.h;
                        hdr = hdr && rd32(stream.data() + 16) == qng::stream_flags(qng::policy_mask(policy));
                        hdr = hdr && stream[20] == 0u && stream[21] == 0u && stream[22] == 0u && stream[23] == 0u;
                        hdr = hdr && rd32(stream.data() + 24) == exp_tags;
                        hdr = hdr && stream[28] == 0u && stream[29] == 0u && stream[30] == 0u && stream[31] == 0u;
                        ck.ck("encode.header", hdr, where);
                    }
                    {
                        std::vector<uint8_t> hb(bound, 0xA5);
                        size_t hn = 0;
                        const int he = gdisp::encode(gdisp::REF_HOT, layout, raw.data(), sc.w, sc.h, hb.data(), bound, &hn, policy);
                        ck.ck("encode.original_hot", he == qng::DEC_OK && hn == n && n <= bound && std::memcmp(hb.data(), stream.data(), n) == 0,
                              where, "he=" + std::to_string(he) + " hn=" + std::to_string(hn) + " n=" + std::to_string(n));
                        ck.ck("encode.original_hot_sentinel", hn <= bound && all_eq(hb.data() + hn, 0xA5, bound - hn), where);
                    }
                    if (n <= 4096u) {
                        std::vector<uint8_t> tb(bound, 0x5C);
                        size_t tn = 0;
                        const int te = gdisp::encode(gdisp::REF_TIERS, layout, raw.data(), sc.w, sc.h, tb.data(), bound, &tn, policy);
                        ck.ck("encode.original_tiers", te == qng::DEC_OK && tn == n && std::memcmp(tb.data(), stream.data(), n) == 0, where);
                    }
                    if (n <= 65536u) {
                        std::vector<uint8_t> rb(bound, 0x3C);
                        size_t rn = 0;
                        const int re = gdisp::encode(gdisp::REF_GEOM, layout, raw.data(), sc.w, sc.h, rb.data(), bound, &rn, policy);
                        ck.ck("encode.reencode", re == qng::DEC_OK && rn == n && std::memcmp(rb.data(), stream.data(), n) == 0, where);
                        ++cov.reencodes;
                    }

                    if (n < 32u) { ck.ck("scan.skip", false, where, "stream shorter than header"); continue; }
                    Scanner scanner(stream.data() + 32u, n - 32u, layout, sc.w, sc.h, policy);
                    ScanStats ss = scanner.run();
                    ck.ck("scan.ok", ss.ok, where, ss.err);
                    ck.ck("scan.end", ss.pos == n - 32u, where, "pos=" + std::to_string(ss.pos));
                    ck.ck("scan.full", ss.full == exp_tags64 && ss.full == rd32(stream.data() + 24u), where,
                          "full=" + std::to_string(ss.full) + " exp=" + std::to_string(exp_tags64));
                    const TailExpect te = expected_tails(layout, sc.w, sc.h);
                    ck.ck("scan.tails", ss.tail_blocks == te.blocks && ss.tail_samples == te.samples, where,
                          "blocks=" + std::to_string(ss.tail_blocks) + "/" + std::to_string(te.blocks) +
                          " samples=" + std::to_string(ss.tail_samples) + "/" + std::to_string(te.samples));
                    if (pi == PAT_MIXED) {
                        const std::string kb = std::string(qng::policy_name(policy)) + "/" + qng::layout_name(layout) + "/";
                        cov.mixed_tags[kb + "run"] += (long long)ss.run;
                        cov.mixed_tags[kb + "diff2"] += (long long)ss.t2;
                        cov.mixed_tags[kb + "diff4"] += (long long)ss.t4;
                        cov.mixed_tags[kb + "diff5"] += (long long)ss.t5;
                        cov.mixed_tags[kb + "raw"] += (long long)ss.raw;
                        cov.mixed_tags[kb + "tail_blocks"] += (long long)ss.tail_blocks;
                        cov.mixed_tags[kb + "tail_samples"] += (long long)ss.tail_samples;
                    }

                    // ---- valid decode parity: geometry SIMD/scalar, original hot SIMD/scalar, tiers SIMD(/scalar) ----
                    std::vector<uint8_t> dbuf(GUARD + need + GUARD, OUT_SENTINEL);
                    auto prep_valid = [&](uint8_t fill) {
                        std::memset(dbuf.data(), PREFIX_BYTE, GUARD);
                        std::memset(dbuf.data() + GUARD, fill, need);
                        std::memset(dbuf.data() + GUARD + need, SUFFIX_BYTE, GUARD);
                    };
                    auto prep_guards = [&]() {
                        std::memset(dbuf.data(), PREFIX_BYTE, GUARD);
                        std::memset(dbuf.data() + GUARD + need, SUFFIX_BYTE, GUARD);
                    };
                    auto guards_ok = [&]() -> bool {
                        return all_eq(dbuf.data(), PREFIX_BYTE, GUARD) && all_eq(dbuf.data() + GUARD + need, SUFFIX_BYTE, GUARD);
                    };
                    auto run_valid = [&](int which, int unpack, const char* name) {
                        prep_valid(OUT_SENTINEL);
                        const int st = call_dec(which, layout, stream.data(), n, dbuf.data() + GUARD, need, sc.w, sc.h, unpack, policy);
                        const std::string cat = std::string("decode.") + name;
                        ck.ck(cat + ".status", st == qng::DEC_OK, where, qng::status_name(st));
                        ck.ck(cat + ".guard", guards_ok(), where);
                        ck.ck(cat + ".bytes", st == qng::DEC_OK && std::memcmp(dbuf.data() + GUARD, raw.data(), need) == 0, where);
                        ++cov.main_decodes;
                    };
                    run_valid(0, qng::UNPACK_SIMD, "geom_simd");
                    run_valid(0, qng::UNPACK_SCALAR, "geom_scalar");
                    run_valid(1, qng::UNPACK_SIMD, "hot_simd");
                    run_valid(1, qng::UNPACK_SCALAR, "hot_scalar");
                    run_valid(2, qng::UNPACK_SIMD, "tiers_simd");
                    if (pixels <= 1048576ull) { run_valid(2, qng::UNPACK_SCALAR, "tiers_scalar"); ++cov.tiers_scalar_decodes; }

                    // ---- capacity / argument / header boundary checks ----
                    {
                        std::vector<uint8_t> b(GUARD + need + GUARD, 0x6B);
                        const int a = call_dec(0, layout, stream.data(), n, b.data() + GUARD, need - 1u, sc.w, sc.h, qng::UNPACK_SIMD, policy);
                        const int c = call_dec(0, layout, stream.data(), n, b.data() + GUARD, need - 1u, sc.w, sc.h, qng::UNPACK_SCALAR, policy);
                        ck.ck("capacity.dst", a == qng::DEC_ERR_CAPACITY && c == qng::DEC_ERR_CAPACITY, where, append_status(std::string(), a, c, -1));
                        ck.ck("capacity.dst.nowrite", all_eq(b.data(), 0x6B, b.size()), where);
                    }
                    {
                        prep_guards();
                        const int a = call_dec(0, layout, 0, 0, dbuf.data() + GUARD, need, sc.w, sc.h, qng::UNPACK_SIMD, policy);
                        const int b = call_dec(0, layout, 0, 0, dbuf.data() + GUARD, need, sc.w, sc.h, qng::UNPACK_SCALAR, policy);
                        const int c = call_dec(0, layout, stream.data(), n, 0, 0, sc.w, sc.h, qng::UNPACK_SIMD, policy);
                        const int d = call_dec(0, layout, stream.data(), n, 0, 0, sc.w, sc.h, qng::UNPACK_SCALAR, policy);
                        ck.ck("argument.decode_null", a == qng::DEC_ERR_ARGUMENT && b == qng::DEC_ERR_ARGUMENT && c == qng::DEC_ERR_ARGUMENT && d == qng::DEC_ERR_ARGUMENT,
                              where, append_status(std::string(), a, b, c));
                        ck.ck("argument.decode_null.guard", guards_ok(), where);
                    }
                    {
                        prep_guards();
                        const int a = call_dec(0, layout, stream.data(), 31u, dbuf.data() + GUARD, need, sc.w, sc.h, qng::UNPACK_SIMD, policy);
                        const int b = call_dec(0, layout, stream.data(), 31u, dbuf.data() + GUARD, need, sc.w, sc.h, qng::UNPACK_SCALAR, policy);
                        ck.ck("header.prefix31", a == qng::DEC_ERR_TRUNCATED && b == qng::DEC_ERR_TRUNCATED, where, append_status(std::string(), a, b, -1));
                        ck.ck("header.prefix31.guard", guards_ok(), where);
                    }
                    if (do_trunc) {
                        // ---- truncation prefixes: exhaustive for tiny streams, targeted around tails/rows otherwise ----
                        std::set<size_t> cutset;
                        auto addcut = [&](long long v) { if (v >= 0 && (size_t)v < n) cutset.insert((size_t)v); };
                        for (size_t c = 0; c < 41u && c < n; ++c) cutset.insert(c);
                        const bool detailed = (pi == PAT_MIXED) || (pixels <= 300000ull);
                        if (n <= 2048u) {
                            for (size_t c = 0; c < n; ++c) cutset.insert(c);
                        } else {
                            if (detailed) {
                                const long long ends[] = { 1, 2, 4, 8, 16, 32, 64, 128 };
                                for (int k = 0; k < 8; ++k) addcut((long long)n - ends[k]);
                                if (!ss.last_row_starts.empty()) {
                                    const size_t rs = ss.last_row_starts.back();
                                    addcut(32 + (long long)rs); addcut(32 + (long long)rs + 1);
                                    if (ss.last_row_starts.size() >= 2u) addcut(32 + (long long)ss.last_row_starts[ss.last_row_starts.size() - 2u] + 1);
                                }
                                if (ss.first_row_starts.size() >= 2u) { addcut(32 + (long long)ss.first_row_starts[1]); addcut(32 + (long long)ss.first_row_starts[1] + 1); }
                                if (!ss.first_tail_groups.empty()) { for (int d = 0; d < 3; ++d) addcut(32 + (long long)ss.first_tail_groups[0] + d); }
                                if (!ss.last_tail_groups.empty()) { const size_t tg = ss.last_tail_groups.back(); addcut(32 + (long long)tg); addcut(32 + (long long)tg + 1); }
                                if (!ss.first_tail_offsets.empty()) { const size_t t = ss.first_tail_offsets[0]; addcut(32 + (long long)t); addcut(32 + (long long)t + 1); }
                                if (!ss.last_tail_offsets.empty()) { const size_t t = ss.last_tail_offsets.back(); addcut(32 + (long long)t); addcut(32 + (long long)t + 1); }
                                if (!ss.last_tags.empty()) { const size_t t = ss.last_tags.back(); addcut(32 + (long long)t); addcut(32 + (long long)t + 1); }
                            } else {
                                const long long ends[] = { 1, 2, 8, 32 };
                                for (int k = 0; k < 4; ++k) addcut((long long)n - ends[k]);
                            }
                        }
                        for (std::set<size_t>::const_iterator it = cutset.begin(); it != cutset.end(); ++it) {
                            const size_t cut = *it;
                            prep_guards();
                            const int s_simd = call_dec(0, layout, stream.data(), cut, dbuf.data() + GUARD, need, sc.w, sc.h, qng::UNPACK_SIMD, policy);
                            const bool g1 = guards_ok();
                            const int s_scalar = call_dec(0, layout, stream.data(), cut, dbuf.data() + GUARD, need, sc.w, sc.h, qng::UNPACK_SCALAR, policy);
                            const bool g2 = guards_ok();
                            const int s_hot = call_dec(1, layout, stream.data(), cut, dbuf.data() + GUARD, need, sc.w, sc.h, qng::UNPACK_SIMD, policy);
                            const bool g3 = guards_ok();
                            const std::string wh = where + "/cut=" + std::to_string(cut);
                            ck.ck("trunc.non_ok", s_simd != qng::DEC_OK, wh, qng::status_name(s_simd));
                            ck.ck("trunc.parity_scalar", s_simd == s_scalar, wh, append_status(std::string(), s_simd, s_scalar, s_hot));
                            ck.ck("trunc.parity_original", s_simd == s_hot, wh, append_status(std::string(), s_simd, s_scalar, s_hot));
                            ck.ck("trunc.guard", g1 && g2 && g3, wh);
                            ++cov.truncation_cuts; cov.truncation_decodes += 3;
                        }
                    }
                    {
                        std::vector<uint8_t> app(stream); app.push_back(0u);
                        prep_guards();
                        const int a = call_dec(0, layout, app.data(), app.size(), dbuf.data() + GUARD, need, sc.w, sc.h, qng::UNPACK_SIMD, policy);
                        const int b = call_dec(0, layout, app.data(), app.size(), dbuf.data() + GUARD, need, sc.w, sc.h, qng::UNPACK_SCALAR, policy);
                        const int h = call_dec(1, layout, app.data(), app.size(), dbuf.data() + GUARD, need, sc.w, sc.h, qng::UNPACK_SIMD, policy);
                        ck.ck("header.trailing", a == qng::DEC_ERR_TRAILING && b == qng::DEC_ERR_TRAILING && h == a, where, append_status(std::string(), a, b, h));
                        ck.ck("header.trailing.guard", guards_ok(), where);
                    }
                    {
                        std::vector<uint8_t> mut(stream);
                        put32(mut.data() + 24u, rd32(stream.data() + 24u) + 1u);
                        prep_guards();
                        const int a = call_dec(0, layout, mut.data(), mut.size(), dbuf.data() + GUARD, need, sc.w, sc.h, qng::UNPACK_SIMD, policy);
                        const int b = call_dec(0, layout, mut.data(), mut.size(), dbuf.data() + GUARD, need, sc.w, sc.h, qng::UNPACK_SCALAR, policy);
                        const int h = call_dec(1, layout, mut.data(), mut.size(), dbuf.data() + GUARD, need, sc.w, sc.h, qng::UNPACK_SIMD, policy);
                        ck.ck("header.total_tags", a == qng::DEC_ERR_CORRUPT && b == qng::DEC_ERR_CORRUPT && h == a, where, append_status(std::string(), a, b, h));
                        ck.ck("header.total_tags.guard", guards_ok(), where);
                    }
                    {
                        prep_guards();
                        const int a = call_dec(0, layout, stream.data(), n, dbuf.data() + GUARD, need, sc.w + 1u, sc.h, qng::UNPACK_SIMD, policy);
                        const int b = call_dec(0, layout, stream.data(), n, dbuf.data() + GUARD, need, sc.w, sc.h + 1u, qng::UNPACK_SCALAR, policy);
                        ck.ck("header.dimension", a == qng::DEC_ERR_DIMENSION && b == qng::DEC_ERR_DIMENSION, where, append_status(std::string(), a, b, -1));
                        ck.ck("header.dimension.guard", guards_ok(), where);
                    }
                    {
                        const int other = (policy == qng::POLICY_2_4) ? qng::POLICY_2_4_5 : qng::POLICY_2_4;
                        prep_guards();
                        const int a = call_dec(0, layout, stream.data(), n, dbuf.data() + GUARD, need, sc.w, sc.h, qng::UNPACK_SIMD, other);
                        const int b = call_dec(0, layout, stream.data(), n, dbuf.data() + GUARD, need, sc.w, sc.h, qng::UNPACK_SCALAR, other);
                        ck.ck("header.wrong_policy", a == qng::DEC_ERR_FORMAT && b == qng::DEC_ERR_FORMAT, where, append_status(std::string(), a, b, -1));
                        ck.ck("header.wrong_policy.guard", guards_ok(), where);
                    }
                    {
                        std::vector<uint8_t> mut(stream); mut[20] = 1u;
                        prep_guards();
                        const int a = call_dec(0, layout, mut.data(), mut.size(), dbuf.data() + GUARD, need, sc.w, sc.h, qng::UNPACK_SIMD, policy);
                        const int b = call_dec(0, layout, mut.data(), mut.size(), dbuf.data() + GUARD, need, sc.w, sc.h, qng::UNPACK_SCALAR, policy);
                        const int h = call_dec(1, layout, mut.data(), mut.size(), dbuf.data() + GUARD, need, sc.w, sc.h, qng::UNPACK_SIMD, policy);
                        ck.ck("header.reserved", a == qng::DEC_ERR_CORRUPT && b == qng::DEC_ERR_CORRUPT && h == a, where, append_status(std::string(), a, b, h));
                        ck.ck("header.reserved.guard", guards_ok(), where);
                    }
                    {
                        std::vector<uint8_t> capbuf(bound, 0xA5); size_t cn = 0;
                        const int ce = gdisp::encode(gdisp::REF_GEOM, layout, raw.data(), sc.w, sc.h, capbuf.data(), bound - 1u, &cn, policy);
                        ck.ck("capacity.encode", ce == qng::DEC_ERR_CAPACITY, where, qng::status_name(ce));
                        ck.ck("capacity.encode.nowrite", all_eq(capbuf.data(), 0xA5, capbuf.size()), where);
                        const int e1 = gdisp::encode(gdisp::REF_GEOM, layout, 0, sc.w, sc.h, capbuf.data(), bound, &cn, policy);
                        const int e2 = gdisp::encode(gdisp::REF_GEOM, layout, raw.data(), sc.w, sc.h, 0, bound, &cn, policy);
                        ck.ck("argument.encode_null", e1 == qng::DEC_ERR_ARGUMENT && e2 == qng::DEC_ERR_ARGUMENT, where);
                    }

                    // ---- corrupt/disabled/unknown tag parity + enabled tag swaps ----
                    if (do_corrupt && pi == PAT_MIXED) {
                        std::vector<size_t> tagpos;
                        if (!ss.first_tags.empty()) tagpos.push_back(ss.first_tags[0]);
                        if (!ss.first_tail_full_tags.empty()) tagpos.push_back(ss.first_tail_full_tags[0]);
                        if (pixels <= 300000ull && !ss.last_tags.empty()) tagpos.push_back(ss.last_tags.back());
                        std::sort(tagpos.begin(), tagpos.end());
                        tagpos.erase(std::unique(tagpos.begin(), tagpos.end()), tagpos.end());
                        uint8_t bad[6]; int nbad = 0;
                        bad[nbad++] = 0x06u; // DIFF3 disabled in both target policies
                        if (policy == qng::POLICY_2_4) bad[nbad++] = 0x07u; // DIFF5 disabled
                        bad[nbad++] = 0x08u; // DIFF6 disabled
                        bad[nbad++] = 0x04u; bad[nbad++] = 0x05u; bad[nbad++] = 0xFFu;
                        for (size_t ti = 0; ti < tagpos.size(); ++ti) {
                            const size_t tp = tagpos[ti];
                            for (int bi = 0; bi < nbad; ++bi) {
                                std::vector<uint8_t> mut(stream);
                                mut[32u + tp] = bad[bi];
                                prep_guards();
                                const int a = call_dec(0, layout, mut.data(), mut.size(), dbuf.data() + GUARD, need, sc.w, sc.h, qng::UNPACK_SIMD, policy);
                                const bool g1 = guards_ok();
                                const int b = call_dec(0, layout, mut.data(), mut.size(), dbuf.data() + GUARD, need, sc.w, sc.h, qng::UNPACK_SCALAR, policy);
                                const bool g2 = guards_ok();
                                const int h = call_dec(1, layout, mut.data(), mut.size(), dbuf.data() + GUARD, need, sc.w, sc.h, qng::UNPACK_SIMD, policy);
                                const bool g3 = guards_ok();
                                const std::string wh = where + "/badTag@" + std::to_string(tp) + "=0x" + std::to_string((unsigned)bad[bi]);
                                ck.ck("corrupt.non_ok", a != qng::DEC_OK, wh, qng::status_name(a));
                                ck.ck("corrupt.parity_scalar", a == b, wh, append_status(std::string(), a, b, h));
                                ck.ck("corrupt.parity_original", a == h, wh, append_status(std::string(), a, b, h));
                                ck.ck("corrupt.guard", g1 && g2 && g3, wh);
                                ++cov.corrupt_mutations;
                            }
                        }
                        if (!ss.first_tags.empty()) {
                            const size_t tp = ss.first_tags[0];
                            const uint8_t orig = stream[32u + tp];
                            const uint8_t enabled[5] = { qng::TAG_RUN, qng::TAG_DIFF2, qng::TAG_DIFF4, qng::TAG_RAW, qng::TAG_DIFF5 };
                            const int ne = (policy == qng::POLICY_2_4_5) ? 5 : 4;
                            for (int k = 0; k < ne; ++k) {
                                if (enabled[k] == orig) continue;
                                std::vector<uint8_t> mut(stream);
                                mut[32u + tp] = enabled[k];
                                const std::string wh = where + "/swapTag@" + std::to_string(tp) + "=0x" + std::to_string((unsigned)enabled[k]);
                                prep_valid(OUT_SENTINEL);
                                const int a = call_dec(0, layout, mut.data(), mut.size(), dbuf.data() + GUARD, need, sc.w, sc.h, qng::UNPACK_SIMD, policy);
                                const bool g1 = guards_ok();
                                std::vector<uint8_t> ref;
                                if (a == qng::DEC_OK) ref.assign(dbuf.begin() + GUARD, dbuf.begin() + GUARD + need);
                                prep_valid(OUT_SENTINEL);
                                const int b = call_dec(0, layout, mut.data(), mut.size(), dbuf.data() + GUARD, need, sc.w, sc.h, qng::UNPACK_SCALAR, policy);
                                const bool g2 = guards_ok();
                                const bool scalar_same = (a == b) && (a != qng::DEC_OK || std::memcmp(ref.data(), dbuf.data() + GUARD, need) == 0);
                                prep_valid(OUT_SENTINEL);
                                const int h = call_dec(1, layout, mut.data(), mut.size(), dbuf.data() + GUARD, need, sc.w, sc.h, qng::UNPACK_SIMD, policy);
                                const bool g3 = guards_ok();
                                const bool hot_same = (a == h) && (a != qng::DEC_OK || std::memcmp(ref.data(), dbuf.data() + GUARD, need) == 0);
                                ck.ck("swap.parity_status", a == b && a == h, wh, append_status(std::string(), a, b, h));
                                ck.ck("swap.parity_output", scalar_same && hot_same, wh);
                                ck.ck("swap.guard", g1 && g2 && g3, wh);
                                ++cov.tag_swaps;
                            }
                        }
                    }
                    if ((si + 1u) % 5u == 0u && pol == 1 && li == 2) {
                        std::printf("[main] size=%s pattern=%s checks=%lld failures=%lld\n", sc.tag, kPatternNames[pi], ck.checks, ck.failures);
                        std::fflush(stdout);
                    }
                }
            }
        }
    }

    // ---- exhaustive small-geometry sweep: every width residue x small heights ----
    if (do_sweep && filter.empty()) {
        ck.phase = "sweep";
        auto sweep_one = [&](int layout, uint32_t w, uint32_t h, int pattern, uint64_t seed) {
            const std::string where = std::string("sweep/") + qng::layout_name(layout) + "/" + std::to_string(w) + "x" + std::to_string(h) + "/" + kPatternNames[pattern];
            std::vector<uint8_t> raw = make_raw(layout, w, h, pattern, seed);
            const size_t need = qng::raw_bytes_for(layout, w, h);
            ck.ck("raw.size", raw.size() == need, where);
            for (int pol = 0; pol < 2; ++pol) {
                const int policy = kPolicies[pol];
                ++cov.exhaustive_streams;
                const size_t bound = qng::encode_bound(layout, w, h);
                std::vector<uint8_t> stream(bound, 0xA5);
                size_t n = 0;
                const int enc = gdisp::encode(gdisp::REF_GEOM, layout, raw.data(), w, h, stream.data(), bound, &n, policy);
                ck.ck("encode.status", enc == qng::DEC_OK, where + "/" + qng::policy_name(policy), qng::status_name(enc));
                std::vector<uint8_t> hb(bound, 0xA5); size_t hn = 0;
                const int he = gdisp::encode(gdisp::REF_HOT, layout, raw.data(), w, h, hb.data(), bound, &hn, policy);
                ck.ck("encode.original_hot", he == qng::DEC_OK && hn == n && std::memcmp(hb.data(), stream.data(), n) == 0, where + "/" + qng::policy_name(policy));
                Scanner scanner(stream.data() + 32u, n - 32u, layout, w, h, policy);
                ScanStats ss = scanner.run();
                const uint64_t exp_tags = qng::expected_full_tags(layout, w, h);
                ck.ck("scan.ok", ss.ok && ss.pos == n - 32u && ss.full == exp_tags, where + "/" + qng::policy_name(policy), ss.err);
                const TailExpect te = expected_tails(layout, w, h);
                ck.ck("scan.tails", ss.tail_blocks == te.blocks && ss.tail_samples == te.samples, where + "/" + qng::policy_name(policy));
                std::vector<uint8_t> dbuf(GUARD + need + GUARD, OUT_SENTINEL);
                auto prep = [&]() {
                    std::memset(dbuf.data(), PREFIX_BYTE, GUARD);
                    std::memset(dbuf.data() + GUARD, OUT_SENTINEL, need);
                    std::memset(dbuf.data() + GUARD + need, SUFFIX_BYTE, GUARD);
                };
                auto g_ok = [&]() -> bool {
                    return all_eq(dbuf.data(), PREFIX_BYTE, GUARD) && all_eq(dbuf.data() + GUARD + need, SUFFIX_BYTE, GUARD);
                };
                auto run = [&](int which, int unpack, const char* name) {
                    prep();
                    const int st = call_dec(which, layout, stream.data(), n, dbuf.data() + GUARD, need, w, h, unpack, policy);
                    const std::string cat = std::string("decode.") + name;
                    ck.ck(cat + ".status", st == qng::DEC_OK, where + "/" + qng::policy_name(policy), qng::status_name(st));
                    ck.ck(cat + ".guard", g_ok(), where + "/" + qng::policy_name(policy));
                    ck.ck(cat + ".bytes", st == qng::DEC_OK && std::memcmp(dbuf.data() + GUARD, raw.data(), need) == 0, where + "/" + qng::policy_name(policy));
                    ++cov.exhaustive_decodes;
                };
                run(0, qng::UNPACK_SIMD, "geom_simd");
                run(0, qng::UNPACK_SCALAR, "geom_scalar");
                run(1, qng::UNPACK_SIMD, "hot_simd");
                run(1, qng::UNPACK_SCALAR, "hot_scalar");
                run(2, qng::UNPACK_SIMD, "tiers_simd");
                run(2, qng::UNPACK_SCALAR, "tiers_scalar");
                std::vector<uint8_t> capb(GUARD + need + GUARD, 0x6B);
                const int cs = call_dec(0, layout, stream.data(), n, capb.data() + GUARD, need - 1u, w, h, qng::UNPACK_SIMD, policy);
                ck.ck("capacity.dst", cs == qng::DEC_ERR_CAPACITY && all_eq(capb.data(), 0x6B, capb.size()), where + "/" + qng::policy_name(policy));
            }
        };
        for (uint32_t w = 1; w <= 96u; ++w) {
            for (uint32_t h = 1; h <= 8u; ++h) {
                const uint64_t seed = 0x9E3779B97F4A7C15ull * (w + 101u) ^ 0xD1B54A32D192ED03ull * (h + 7u);
                sweep_one(qng::LAYOUT_I420, w, h, PAT_MIXED, seed);
                sweep_one(qng::LAYOUT_NV12, w, h, PAT_MIXED, seed ^ 0x123456789ABCDEFull);
            }
        }
        for (uint32_t w = 1; w <= 48u; ++w) {
            for (uint32_t h = 1; h <= 3u; ++h) {
                const uint64_t seed = 0xA5A5A5A5A5A5A5A5ull * (w + 3u) ^ 0x5A5A5A5A5A5A5A5Aull * (h + 11u);
                sweep_one(qng::LAYOUT_RGB24, w, h, PAT_MIXED, seed);
            }
        }
        std::printf("[sweep] streams=%lld decodes=%lld checks=%lld failures=%lld\n", cov.exhaustive_streams, cov.exhaustive_decodes, ck.checks, ck.failures);
        std::fflush(stdout);
    }

    // ---- aggregate tag coverage checks for the mixed pattern ----
    ck.phase = "coverage";
    if (filter.empty()) {
        for (int pol = 0; pol < 2; ++pol) {
            for (int li = 0; li < 3; ++li) {
                const std::string kb = std::string(qng::policy_name(kPolicies[pol])) + "/" + qng::layout_name(kLayouts[li]) + "/";
                const char* always[4] = { "run", "diff2", "diff4", "raw" };
                for (int t = 0; t < 4; ++t) ck.ck("mixed_tags." + std::string(always[t]), cov.mixed_tags[kb + always[t]] > 0, kb);
                const long long t5 = cov.mixed_tags[kb + "diff5"];
                ck.ck("mixed_tags.diff5", (kPolicies[pol] == qng::POLICY_2_4_5) ? (t5 > 0) : (t5 == 0), kb, std::to_string(t5));
            }
        }
    }

    const std::string t_end = utc_now();
    std::printf("[geometry_test] checks=%lld failures=%lld main_streams=%lld main_decodes=%lld trunc_cuts=%lld trunc_decodes=%lld corrupt=%lld swaps=%lld sweep_streams=%lld sweep_decodes=%lld\n",
                ck.checks, ck.failures, cov.main_streams, cov.main_decodes, cov.truncation_cuts, cov.truncation_decodes,
                cov.corrupt_mutations, cov.tag_swaps, cov.exhaustive_streams, cov.exhaustive_decodes);
    if (!ck.messages.empty()) {
        std::printf("[geometry_test] first failures:\n");
        for (size_t i = 0; i < ck.messages.size(); ++i) std::printf("  FAIL: %s\n", ck.messages[i].c_str());
    }
    if (!out_path.empty()) {
        FILE* f = std::fopen(out_path.c_str(), "wb");
        if (!f) { std::fprintf(stderr, "cannot write %s\n", out_path.c_str()); return 1; }
        std::fprintf(f, "{\n  \"schema\": \"qoi-next-geometry-test-v1\",\n");
        std::fprintf(f, "  \"started_utc\": \"%s\", \"finished_utc\": \"%s\",\n", t_start.c_str(), t_end.c_str());
        std::fprintf(f, "  \"build_flags\": \"%s\", \"force_general\": %d, \"simd_available\": %d,\n", QN_GEOM_BUILD_FLAGS, (int)QN_GEOM_FORCE_GENERAL, (int)QNL_HAVE_SSE2);
        std::fprintf(f, "  \"checks\": %lld, \"failures\": %lld,\n", ck.checks, ck.failures);
        std::fprintf(f, "  \"sizes\": %zu, \"patterns\": [\"flat\", \"smooth\", \"runs\", \"mixed\", \"noise\"], \"layouts\": [\"rgb24\", \"i420\", \"nv12\"], \"policies\": [\"2_4\", \"2_4_5\"],\n", kSizeCount);
        std::fprintf(f, "  \"coverage\": {\"main_streams\": %lld, \"main_decodes\": %lld, \"truncation_cuts\": %lld, \"truncation_decodes\": %lld, \"corrupt_mutations\": %lld, \"tag_swaps\": %lld, \"reencodes\": %lld, \"tiers_scalar_decodes\": %lld, \"exhaustive_streams\": %lld, \"exhaustive_decodes\": %lld},\n",
                    cov.main_streams, cov.main_decodes, cov.truncation_cuts, cov.truncation_decodes, cov.corrupt_mutations, cov.tag_swaps,
                    cov.reencodes, cov.tiers_scalar_decodes, cov.exhaustive_streams, cov.exhaustive_decodes);
        std::fprintf(f, "  \"mixed_tag_totals\": {");
        bool first = true;
        for (std::map<std::string, long long>::const_iterator it = cov.mixed_tags.begin(); it != cov.mixed_tags.end(); ++it) {
            std::fprintf(f, "%s\"%s\": %lld", first ? "" : ", ", it->first.c_str(), it->second);
            first = false;
        }
        std::fprintf(f, "},\n  \"categories\": {\n");
        first = true;
        for (std::map<std::string, std::pair<long long, long long> >::const_iterator it = ck.cats.begin(); it != ck.cats.end(); ++it) {
            std::fprintf(f, "%s    \"%s\": {\"checks\": %lld, \"failures\": %lld}", first ? "" : ",\n", it->first.c_str(), it->second.first, it->second.second);
            first = false;
        }
        std::fprintf(f, "\n  },\n  \"failures_sample\": [");
        for (size_t i = 0; i < ck.messages.size(); ++i) {
            std::string esc; for (size_t j = 0; j < ck.messages[i].size(); ++j) { const char c = ck.messages[i][j]; if (c == '\\' || c == '\"') esc += '\\'; esc += c; }
            std::fprintf(f, "%s\"%s\"", i ? ", " : "", esc.c_str());
        }
        std::fprintf(f, "]\n}\n");
        std::fclose(f);
        std::printf("[geometry_test] wrote %s\n", out_path.c_str());
    }
    return ck.failures == 0 ? 0 : 1;
}
