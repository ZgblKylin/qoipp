// QOI Next integrate-core correctness suite: canonical header/flags, merged
// isa-opt(opt_avx2)+geometry decoder, unified lean-hot encoder.
// Build variants: default (-O2 -mavx2), scalar (-DQN_LEAN_NO_SIMD),
// forced-general (-DQN_CORE_FORCE_GENERAL=1), optional NT.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <map>
#include <string>
#include <vector>

#include "qn_core_encode.hpp"

extern "C" int qnref_geom_decode(int layout, const uint8_t* src, size_t src_size, uint8_t* dst,
                                  size_t dst_size, uint32_t W, uint32_t H, int unpack, int policy);
extern "C" int qnref_isa_decode(int layout, const uint8_t* src, size_t src_size, uint8_t* dst,
                                 size_t dst_size, uint32_t W, uint32_t H, int unpack, int policy);
extern "C" int qnref_hot_encode(int layout, const uint8_t* src, uint32_t W, uint32_t H,
                                 uint8_t* dst, size_t cap, size_t* out_size, int policy);

#ifndef QN_CORE_BUILD_FLAGS
#define QN_CORE_BUILD_FLAGS "unspecified"
#endif

namespace {

static const size_t GUARD = 64;
static const uint8_t OUT_SENTINEL = 0xC7;

struct Checker {
    long long checks = 0, failures = 0;
    const char* phase = "init";
    std::map<std::string, std::pair<long long, long long> > per_phase;
    std::vector<std::string> fail_msgs;
    void ck(const std::string& name, bool ok, const std::string& where, const std::string& detail = std::string()) {
        ++checks;
        std::pair<long long, long long>& e = per_phase[phase];
        ++e.first;
        if (!ok) {
            ++failures; ++e.second;
            if (fail_msgs.size() < 40u) {
                std::string m = std::string("[") + phase + "] " + name + " @ " + where;
                if (!detail.empty()) m += " :: " + detail;
                fail_msgs.push_back(m);
                std::printf("[FAIL] %s\n", m.c_str());
            }
        }
    }
};
static Checker C;

struct Coverage {
    long long main_streams = 0, main_decodes = 0, sweep_streams = 0, sweep_decodes = 0;
    long long trunc_cuts = 0, trunc_decodes = 0, corrupt_mut = 0, tag_swaps = 0;
    long long header_mutations = 0, legacy_streams = 0, alpha_headers = 0;
    long long full_streams = 0, full_diff3_tags = 0, full_diff6_tags = 0, full_diff5_tags = 0;
    long long disabled_tag_mutations = 0, mask_swap_ok = 0, mask_swap_reject = 0;
};
static Coverage cov;

static bool all_eq(const uint8_t* p, uint8_t v, size_t n) {
    for (size_t i = 0; i < n; ++i) if (p[i] != v) return false;
    return true;
}
static uint64_t mix64(uint64_t x) {
    x ^= x >> 30; x *= 0xBF58476D1CE4E5B9ull; x ^= x >> 27; x *= 0x94D049BB133111EBull; x ^= x >> 31;
    return x;
}
static std::string utc_now() {
    std::time_t t = std::time(0); std::tm tm; gmtime_r(&t, &tm);
    char b[40]; std::strftime(b, sizeof b, "%Y-%m-%dT%H:%M:%SZ", &tm); return std::string(b);
}

// Patterns: 0 flat, 1 smooth (DIFF2), 2 runs, 3 mixed, 4 full (forces DIFF3/DIFF6).
static const int PAT_COUNT = 5;
static const char* kPatternNames[5] = { "flat", "smooth", "runs", "mixed", "full" };
static const int kDelta[7][16] = {
    { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { 1, -2, 1, 0, -1, 1, -2, 0, 1, -1, 0, 1, -2, 1, -1, 0 },
    { 3, -4, 2, -3, 1, -2, 0, 3, -4, 2, -3, 1, -1, 3, -4, 0 },
    { 5, -8, 7, -6, 4, -5, 3, -4, 2, -3, 1, -2, 6, -7, 8, -1 },
    { 12, -16, 15, -14, 13, -12, 11, -10, 9, -8, 10, -11, 14, -15, 16, -9 },
    { 24, -32, 31, -30, 29, -28, 27, -26, 25, -24, 23, -22, 21, -20, 19, -18 },
    { 60, -70, 80, -90, 50, -60, 70, -80, 40, -50, 60, -70, 45, -55, 85, -95 }
};

static void gen_row(uint8_t* dst, uint32_t len, int pattern, uint64_t seed, uint32_t row, uint32_t plane) {
    if (pattern == 0) {
        const uint8_t v = (uint8_t)(0x80u ^ (uint8_t)(plane * 11u));
        for (uint32_t i = 0; i < len; ++i) dst[i] = v;
        return;
    }
    uint64_t s = mix64(seed ^ ((uint64_t)(row + 1u) * 0x9E3779B97F4A7C15ull) ^ ((uint64_t)(plane + 1u) * 0xD1B54A32D192ED03ull));
    uint8_t v = 0;
    for (uint32_t i = 0; i < len; ) {
        const uint32_t blen = std::min<uint32_t>(16u, len - i);
        int mode;
        if (pattern == 1) mode = 1;
        else if (pattern == 2) mode = (((i / 16u) + row + plane) % 3u == 0u) ? 6 : 0;
        else if (pattern == 3) {
            static const int seq[10] = { 0, 1, 3, 4, 6, 1, 0, 4, 3, 6 };
            mode = seq[(size_t)(mix64(s ^ i) % 10u)];
        } else {
            static const int seq2[8] = { 2, 5, 4, 3, 2, 5, 6, 1 };
            mode = seq2[(size_t)((row + i / 16u + plane) % 8u)];
        }
        for (uint32_t k = 0; k < blen; ++k) {
            v = (uint8_t)(v + (uint8_t)(int8_t)kDelta[mode][k]);
            dst[i + k] = v;
        }
        i += blen;
    }
}

static std::vector<uint8_t> make_raw(int layout, uint32_t w, uint32_t h, int pattern, uint64_t seed) {
    std::vector<uint8_t> out;
    if (layout == qncanon::LAYOUT_RGB24) {
        out.assign((size_t)w * h * 3u, 0u);
        for (int pl = 0; pl < 3; ++pl) {
            std::vector<uint8_t> tmp(w);
            for (uint32_t y = 0; y < h; ++y) {
                gen_row(tmp.data(), w, pattern, seed, y, (uint32_t)pl);
                for (uint32_t x = 0; x < w; ++x) out[((size_t)y * w + x) * 3u + (size_t)pl] = tmp[x];
            }
        }
        return out;
    }
    const uint32_t cw = (w + 1u) / 2u, ch = (h + 1u) / 2u;
    std::vector<uint8_t> yp((size_t)w * h), up((size_t)cw * ch), vp((size_t)cw * ch);
    std::vector<uint8_t> tmp(std::max(w, cw));
    for (uint32_t y = 0; y < h; ++y) { gen_row(tmp.data(), w, pattern, seed, y, 0u); std::memcpy(yp.data() + (size_t)y * w, tmp.data(), w); }
    for (uint32_t y = 0; y < ch; ++y) { gen_row(tmp.data(), cw, pattern, seed, y, 1u); std::memcpy(up.data() + (size_t)y * cw, tmp.data(), cw); }
    for (uint32_t y = 0; y < ch; ++y) { gen_row(tmp.data(), cw, pattern, seed, y, 2u); std::memcpy(vp.data() + (size_t)y * cw, tmp.data(), cw); }
    if (layout == qncanon::LAYOUT_I420) {
        out.insert(out.end(), yp.begin(), yp.end());
        out.insert(out.end(), up.begin(), up.end());
        out.insert(out.end(), vp.begin(), vp.end());
    } else {
        out.insert(out.end(), yp.begin(), yp.end());
        for (size_t i = 0; i < up.size(); ++i) { out.push_back(up[i]); out.push_back(vp[i]); }
    }
    return out;
}

static int tag_payload_bytes(uint8_t tag) {
    switch (tag) {
    case 0x00u: return 0;
    case 0x01u: return 4;
    case 0x02u: return 8;
    case 0x03u: return 16;
    case 0x06u: return 6;
    case 0x07u: return 10;
    case 0x08u: return 12;
    default: return -1;
    }
}
struct ScanResult {
    bool ok = false;
    std::string err;
    uint64_t full = 0, tails = 0, tail_samples = 0;
    uint64_t cnt[256] = { 0 };
    std::vector<size_t> pos[256];
};
static void scan_block(const uint8_t* base, const uint8_t*& p, const uint8_t* end, uint32_t len, ScanResult& r) {
    if (!r.ok) return;
    if (len < 16u) {
        if ((size_t)(end - p) < len) { r.ok = false; r.err = "truncated tail"; return; }
        p += len; ++r.tails; r.tail_samples += len; return;
    }
    if (p >= end) { r.ok = false; r.err = "missing tag"; return; }
    const uint8_t tag = *p;
    const int pb = tag_payload_bytes(tag);
    if (pb < 0) { r.ok = false; r.err = "invalid tag " + std::to_string((int)tag); return; }
    r.pos[tag].push_back((size_t)(p - base));
    ++r.cnt[tag]; ++r.full;
    if ((size_t)(end - p) < (size_t)(1 + pb)) { r.ok = false; r.err = "truncated block"; return; }
    p += 1 + pb;
}
static ScanResult scan_stream(const std::vector<uint8_t>& s, int layout, uint32_t W, uint32_t H) {
    ScanResult r; r.ok = true;
    if (s.size() < 32u) { r.ok = false; r.err = "short stream"; return r; }
    const uint8_t* base = s.data() + 32u;  // tag positions are payload-relative (test uses stream[32 + pos])
    const uint8_t* p = s.data() + 32u;
    const uint8_t* end = s.data() + s.size();
    if (layout == qncanon::LAYOUT_RGB24) {
        for (uint32_t y = 0; y < H && r.ok; ++y)
            for (uint32_t x = 0; x < W && r.ok; x += 16u) {
                const uint32_t len = std::min<uint32_t>(16u, W - x);
                scan_block(base, p, end, len, r);
                scan_block(base, p, end, len, r);
                scan_block(base, p, end, len, r);
            }
    } else {
        const uint32_t cw = (W + 1u) / 2u;
        const uint32_t group_rows = (H + 1u) / 2u;
        const uint32_t groups_x = (W + 31u) / 32u;
        for (uint32_t gy = 0; gy < group_rows && r.ok; ++gy) {
            const uint32_t y0 = gy * 2u;
            const bool lower = y0 + 1u < H;
            for (uint32_t gx = 0; gx < groups_x && r.ok; ++gx) {
                const uint32_t x0 = gx * 32u;
                const uint32_t l0 = std::min<uint32_t>(16u, W - x0);
                const uint32_t x1 = x0 + 16u;
                const uint32_t l1 = x1 < W ? std::min<uint32_t>(16u, W - x1) : 0u;
                const uint32_t cx = gx * 16u;
                const uint32_t lc = cx < cw ? std::min<uint32_t>(16u, cw - cx) : 0u;
                scan_block(base, p, end, l0, r);
                if (l1) scan_block(base, p, end, l1, r);
                if (lower) { scan_block(base, p, end, l0, r); if (l1) scan_block(base, p, end, l1, r); }
                if (lc) { scan_block(base, p, end, lc, r); scan_block(base, p, end, lc, r); }
            }
        }
    }
    if (r.ok && p != end) { r.ok = false; r.err = "trailing bytes"; }
    return r;
}

struct GuardBuf {
    std::vector<uint8_t> b;
    uint8_t* out = nullptr;
    size_t need = 0;
    explicit GuardBuf(size_t n) : b(GUARD + n + GUARD, OUT_SENTINEL), out(b.data() + GUARD), need(n) { reset(); }
    void reset() {
        std::memset(b.data(), 0x11, GUARD);
        std::memset(out, OUT_SENTINEL, need);
        std::memset(out + need, 0x22, GUARD);
    }
    bool guards_ok() const { return all_eq(b.data(), 0x11, GUARD) && all_eq(out + need, 0x22, GUARD); }
};

static std::vector<uint8_t> retag_legacy(const std::vector<uint8_t>& s, int layout, uint32_t mask) {
    std::vector<uint8_t> v(s);
    v[0] = 'Q'; v[1] = 'N'; v[2] = 'X'; v[3] = 'T';
    v[4] = 1u;
    v[5] = (uint8_t)(layout == qncanon::LAYOUT_RGB24 ? 0u : 1u);
    v[6] = (uint8_t)(layout == qncanon::LAYOUT_RGB24 ? 0u : 2u);
    v[7] = 0u;
    qncanon::wr32le(v.data() + 16, 4u | 0x400u | 0x800u | (mask << 12));
    return v;
}

static uint64_t alpha_ref_tags(int layout, int alpha, uint32_t W, uint32_t H) {
    if (W == 0u || H == 0u) return 0u;
    if (layout == qncanon::LAYOUT_RGB24) return (uint64_t)H * (W / 16u) * (alpha ? 4u : 3u);
    const uint32_t cw = (W + 1u) / 2u;
    uint64_t t = 0;
    for (uint32_t y0 = 0; y0 < H; y0 += 2u) {
        for (uint32_t x0 = 0; x0 < W; x0 += 32u) {
            const uint32_t l0 = std::min<uint32_t>(16u, W - x0);
            const uint32_t x1 = x0 + 16u;
            const uint32_t l1 = x1 < W ? std::min<uint32_t>(16u, W - x1) : 0u;
            const uint32_t cx = x0 / 2u;
            const uint32_t lc = cx < cw ? std::min<uint32_t>(16u, cw - cx) : 0u;
            for (int row = 0; row < 2; ++row) {
                if (row == 1 && y0 + 1u >= H) break;
                if (l0 == 16u) ++t;
                if (l1 == 16u) ++t;
                if (alpha) { if (l0 == 16u) ++t; if (l1 == 16u) ++t; }
            }
            if (lc == 16u) t += 2u;
        }
    }
    return t;
}

static void test_stream(int layout, uint32_t w, uint32_t h, int pattern, int policy, uint64_t seed,
                        int ref_level, bool sweep, bool do_trunc, bool exhaustive_trunc, int do_corrupt) {
    const std::string where = std::string(qncanon::layout_name(layout)) + "/" + std::to_string(w) + "x" + std::to_string(h) + "/" + kPatternNames[pattern] + "/" + qncanon::policy_name(policy);
    const uint32_t mask = (uint32_t)qncanon::policy_mask(policy);
    const uint64_t pixels = (uint64_t)w * (uint64_t)h;
    if (sweep) ++cov.sweep_streams; else ++cov.main_streams;
    std::vector<uint8_t> raw = make_raw(layout, w, h, pattern, seed);
    const size_t need = raw.size();
    const uint64_t rb = qncanon::raw_bytes_for(layout, 0, w, h);
    C.ck("raw.size", (uint64_t)need == rb, where);
    const uint64_t exp_tags = qncanon::expected_full_tags(layout, 0, w, h);
    const uint64_t bound64 = qncanon::encode_bound(layout, 0, w, h);
    C.ck("encode_bound", bound64 == 32ull + rb + exp_tags, where);
    C.ck("expected_tags.alpha_ref", exp_tags == alpha_ref_tags(layout, 0, w, h), where);
    const size_t bound = (size_t)bound64;
    std::vector<uint8_t> stream(bound, 0xA5);
    size_t n = 0;
    const int e = qncore::encode_frame(layout, raw.data(), w, h, stream.data(), bound, &n, policy);
    C.ck("encode.status", e == 0, where, qncanon::status_name(e));
    C.ck("encode.n", n >= 32u && n <= bound, where, "n=" + std::to_string(n));
    C.ck("encode.sentinel", n <= bound && all_eq(stream.data() + n, 0xA5, bound - n), where);
    if (e != 0 || n < 32u || n > bound) return;
    stream.resize(n);
    qncanon::Header hd;
    const int pe = qncanon::parse_header(stream.data(), n, &hd);
    C.ck("header.parse", pe == 0, where, qncanon::status_name(pe));
    C.ck("header.fields", hd.version == 1u && hd.layout == (uint8_t)layout &&
          hd.model == (uint8_t)qncanon::layout_model(layout) && hd.alpha == 0u &&
          hd.width == w && hd.height == h && hd.tier_mask == mask && hd.total_tags == (uint32_t)exp_tags, where);
    C.ck("header.flags", hd.flags == (0x80000000u | mask), where);
    bool hdrbytes = std::memcmp(stream.data(), "QNXC", 4) == 0 && stream[4] == 1u &&
        stream[5] == (uint8_t)layout && stream[6] == (uint8_t)qncanon::layout_model(layout) && stream[7] == 0u &&
        all_eq(stream.data() + 20, 0u, 4u) && all_eq(stream.data() + 28, 0u, 4u);
    C.ck("header.bytes", hdrbytes, where);
    const ScanResult sr = scan_stream(stream, layout, w, h);
    C.ck("scan.ok", sr.ok, where, sr.err);
    C.ck("scan.full", sr.ok && sr.full == exp_tags && sr.full == hd.total_tags, where,
          "full=" + std::to_string(sr.full) + " exp=" + std::to_string(exp_tags));
    if (pattern == 4 && policy == qncanon::POLICY_FULL) {
        if (layout == qncanon::LAYOUT_RGB24 && pixels > 64u) {} // no extra requirement for RGB sweep
        if (pixels >= 1024u || sweep) {
            C.ck("full.has_diff3", sr.cnt[0x06] > 0, where, "t3=" + std::to_string(sr.cnt[0x06]));
            C.ck("full.has_diff6", sr.cnt[0x08] > 0, where, "t6=" + std::to_string(sr.cnt[0x08]));
            C.ck("full.has_diff5", sr.cnt[0x07] > 0, where, "t5=" + std::to_string(sr.cnt[0x07]));
        }
    }
    if (ref_level > 0) {
        std::vector<uint8_t> hb(bound, 0x5C);
        size_t hn = 0;
        const int he = qnref_hot_encode(layout, raw.data(), w, h, hb.data(), bound, &hn, policy);
        C.ck("refencode.status", he == 0 && hn == n, where);
        C.ck("refencode.payload_eq", he == 0 && hn == n && n >= 32u && std::memcmp(hb.data() + 32, stream.data() + 32, n - 32u) == 0, where);
        std::vector<uint8_t> legacy = retag_legacy(stream, layout, mask);
        C.ck("refencode.header_retag_eq", he == 0 && hn == n && std::memcmp(legacy.data(), hb.data(), n) == 0, where);
    }
    GuardBuf gb(need);
    int a = qncore::decode_frame(stream.data(), n, gb.out, need, qncore::UNPACK_SIMD);
    const bool g1 = gb.guards_ok();
    const bool eq1 = a == 0 && std::memcmp(gb.out, raw.data(), need) == 0;
    C.ck("decode.simd.status", a == 0, where, qncanon::status_name(a));
    C.ck("decode.simd.bytes", eq1, where);
    C.ck("decode.simd.guard", g1, where);
    gb.reset();
    int b = qncore::decode_frame(stream.data(), n, gb.out, need, qncore::UNPACK_SCALAR);
    const bool g2 = gb.guards_ok();
    const bool eq2 = b == 0 && std::memcmp(gb.out, raw.data(), need) == 0;
    C.ck("decode.scalar.status", b == 0, where, qncanon::status_name(b));
    C.ck("decode.scalar.bytes", eq2, where);
    C.ck("decode.scalar.guard", g2, where);
    if (sweep) cov.sweep_decodes += 2; else cov.main_decodes += 2;
    const std::vector<uint8_t> legacy = retag_legacy(stream, layout, mask);
    if (ref_level >= 1) {
        std::vector<uint8_t> ref(need, 0xCC);
        int rg = qnref_geom_decode(layout, legacy.data(), n, ref.data(), need, w, h, qncore::UNPACK_SIMD, policy);
        C.ck("ref.geom_simd.status", rg == 0, where, qncanon::status_name(rg));
        C.ck("ref.geom_simd.bytes", rg == 0 && std::memcmp(ref.data(), raw.data(), need) == 0, where);
        std::fill(ref.begin(), ref.end(), 0xCC);
        int ri = qnref_isa_decode(layout, legacy.data(), n, ref.data(), need, w, h, qncore::UNPACK_SIMD, policy);
        C.ck("ref.isa_simd.status", ri == 0, where, qncanon::status_name(ri));
        C.ck("ref.isa_simd.bytes", ri == 0 && std::memcmp(ref.data(), raw.data(), need) == 0, where);
    }
    if (ref_level >= 2) {
        std::vector<uint8_t> ref(need, 0xCC);
        int rg = qnref_geom_decode(layout, legacy.data(), n, ref.data(), need, w, h, qncore::UNPACK_SCALAR, policy);
        C.ck("ref.geom_scalar.status", rg == 0, where, qncanon::status_name(rg));
        C.ck("ref.geom_scalar.bytes", rg == 0 && std::memcmp(ref.data(), raw.data(), need) == 0, where);
        std::fill(ref.begin(), ref.end(), 0xCC);
        int ri = qnref_isa_decode(layout, legacy.data(), n, ref.data(), need, w, h, qncore::UNPACK_SCALAR, policy);
        C.ck("ref.isa_scalar.status", ri == 0, where, qncanon::status_name(ri));
        C.ck("ref.isa_scalar.bytes", ri == 0 && std::memcmp(ref.data(), raw.data(), need) == 0, where);
    }

    // ---- capacity / argument / header boundary checks ----
    {
        GuardBuf small(need - 1u);
        const int ca = qncore::decode_frame(stream.data(), n, small.out, need - 1u, qncore::UNPACK_SIMD);
        const int cb = qncore::decode_frame(stream.data(), n, small.out, need - 1u, qncore::UNPACK_SCALAR);
        C.ck("capacity.status", ca == qncanon::DEC_ERR_CAPACITY && cb == qncanon::DEC_ERR_CAPACITY, where, std::string(qncanon::status_name(ca)) + "/" + qncanon::status_name(cb));
        C.ck("capacity.nowrite", small.guards_ok() && all_eq(small.out, OUT_SENTINEL, small.need), where);
    }
    {
        gb.reset();
        const int na = qncore::decode_frame(stream.data(), n, nullptr, need, qncore::UNPACK_SIMD);
        const int nb = qncore::decode_frame(stream.data(), n, nullptr, need, qncore::UNPACK_SCALAR);
        const int nc = qncore::decode_frame(nullptr, n, gb.out, need, qncore::UNPACK_SIMD);
        const int nd = qncore::decode_frame(nullptr, n, gb.out, need, qncore::UNPACK_SCALAR);
        C.ck("argument.null", na == qncanon::DEC_ERR_ARGUMENT && nb == qncanon::DEC_ERR_ARGUMENT &&
              nc == qncanon::DEC_ERR_ARGUMENT && nd == qncanon::DEC_ERR_ARGUMENT, where);
        C.ck("argument.null.guard", gb.guards_ok(), where);
    }
    {
        gb.reset();
        const int pa = qncore::decode_frame(stream.data(), 31u, gb.out, need, qncore::UNPACK_SIMD);
        const int pb = qncore::decode_frame(stream.data(), 15u, gb.out, need, qncore::UNPACK_SCALAR);
        C.ck("header.prefix", pa == qncanon::DEC_ERR_TRUNCATED && pb == qncanon::DEC_ERR_TRUNCATED, where, std::string(qncanon::status_name(pa)) + "/" + qncanon::status_name(pb));
        C.ck("header.prefix.guard", gb.guards_ok(), where);
    }
    {
        std::vector<uint8_t> app(stream); app.push_back(0u);
        gb.reset();
        const int ta = qncore::decode_frame(app.data(), app.size(), gb.out, need, qncore::UNPACK_SIMD);
        const bool tg1 = gb.guards_ok();
        const int tb = qncore::decode_frame(app.data(), app.size(), gb.out, need, qncore::UNPACK_SCALAR);
        C.ck("header.trailing", ta == qncanon::DEC_ERR_TRAILING && tb == qncanon::DEC_ERR_TRAILING, where, std::string(qncanon::status_name(ta)) + "/" + qncanon::status_name(tb));
        C.ck("header.trailing.guard", tg1 && gb.guards_ok(), where);
    }
    {
        std::vector<uint8_t> mut(stream);
        qncanon::wr32le(mut.data() + 24, (uint32_t)(exp_tags + 1u));
        gb.reset();
        const int ta = qncore::decode_frame(mut.data(), mut.size(), gb.out, need, qncore::UNPACK_SIMD);
        const int tb = qncore::decode_frame(mut.data(), mut.size(), gb.out, need, qncore::UNPACK_SCALAR);
        C.ck("header.total_tags_plus1", ta == qncanon::DEC_ERR_CORRUPT && tb == qncanon::DEC_ERR_CORRUPT, where, std::string(qncanon::status_name(ta)) + "/" + qncanon::status_name(tb));
        qncanon::wr32le(mut.data() + 24, (uint32_t)(exp_tags - 1u));
        gb.reset();
        const int ua = qncore::decode_frame(mut.data(), mut.size(), gb.out, need, qncore::UNPACK_SIMD);
        const int ub = qncore::decode_frame(mut.data(), mut.size(), gb.out, need, qncore::UNPACK_SCALAR);
        C.ck("header.total_tags_minus1", ua == qncanon::DEC_ERR_CORRUPT && ub == qncanon::DEC_ERR_CORRUPT, where, std::string(qncanon::status_name(ua)) + "/" + qncanon::status_name(ub));
    }
    {
        std::vector<uint8_t> mut(stream);
        mut[20] = 1u;
        gb.reset();
        const int ra = qncore::decode_frame(mut.data(), mut.size(), gb.out, need, qncore::UNPACK_SIMD);
        const int rb = qncore::decode_frame(mut.data(), mut.size(), gb.out, need, qncore::UNPACK_SCALAR);
        C.ck("header.reserved0", ra == qncanon::DEC_ERR_CORRUPT && rb == qncanon::DEC_ERR_CORRUPT, where, qncanon::status_name(ra));
        mut = stream; mut[31] = 0x80u;
        gb.reset();
        const int sa = qncore::decode_frame(mut.data(), mut.size(), gb.out, need, qncore::UNPACK_SIMD);
        const int sb = qncore::decode_frame(mut.data(), mut.size(), gb.out, need, qncore::UNPACK_SCALAR);
        C.ck("header.reserved1", sa == qncanon::DEC_ERR_CORRUPT && sb == qncanon::DEC_ERR_CORRUPT, where, qncanon::status_name(sa));
    }
    // ---- wrong-layout entry points ----
    {
        const int others[2] = { (layout + 1) % 3, (layout + 2) % 3 };
        for (int oi = 0; oi < 2; ++oi) {
            const int ol = others[oi];
            gb.reset();
            int st;
            if (ol == qncanon::LAYOUT_RGB24) {
                st = qncore::decode_rgb24(stream.data(), n, gb.out, need, qncore::UNPACK_SIMD);
                const int st2 = qncore::decode_rgb24(stream.data(), n, gb.out, need, qncore::UNPACK_SCALAR);
                C.ck("wrong_layout.rgb24", st == qncanon::DEC_ERR_FORMAT && st2 == qncanon::DEC_ERR_FORMAT, where, qncanon::status_name(st));
            } else if (ol == qncanon::LAYOUT_I420) {
                st = qncore::decode_i420(stream.data(), n, gb.out, need, qncore::UNPACK_SIMD);
                const int st2 = qncore::decode_i420(stream.data(), n, gb.out, need, qncore::UNPACK_SCALAR);
                C.ck("wrong_layout.i420", st == qncanon::DEC_ERR_FORMAT && st2 == qncanon::DEC_ERR_FORMAT, where, qncanon::status_name(st));
            } else {
                st = qncore::decode_nv12(stream.data(), n, gb.out, need, qncore::UNPACK_SIMD);
                const int st2 = qncore::decode_nv12(stream.data(), n, gb.out, need, qncore::UNPACK_SCALAR);
                C.ck("wrong_layout.nv12", st == qncanon::DEC_ERR_FORMAT && st2 == qncanon::DEC_ERR_FORMAT, where, qncanon::status_name(st));
            }
            C.ck("wrong_layout.guard", gb.guards_ok(), where);
        }
    }

    // ---- legal tier_mask swaps: superset decodes, non-superset rejects ----
    for (int op = 0; op < qncanon::POLICY_COUNT; ++op) {
        if (op == policy) continue;
        const uint32_t om = (uint32_t)qncanon::policy_mask(op);
        bool all_allowed = true;
        for (int tg = 0; tg < 256; ++tg) if (sr.cnt[tg] != 0 && !qncanon::tag_allowed(om, (uint32_t)tg)) all_allowed = false;
        std::vector<uint8_t> mut(stream);
        qncanon::wr32le(mut.data() + 16, qncanon::canonical_flags((int)om));
        gb.reset();
        const int ma = qncore::decode_frame(mut.data(), mut.size(), gb.out, need, qncore::UNPACK_SIMD);
        const bool mg1 = gb.guards_ok();
        if (all_allowed) {
            C.ck("maskswap.ok.simd", ma == 0 && mg1 && std::memcmp(gb.out, raw.data(), need) == 0, where,
                  std::string(qncanon::policy_name(op)) + " " + qncanon::status_name(ma));
            ++cov.mask_swap_ok;
            if (pixels <= 2000000ull) {
                gb.reset();
                const int mb = qncore::decode_frame(mut.data(), mut.size(), gb.out, need, qncore::UNPACK_SCALAR);
                C.ck("maskswap.ok.scalar", mb == 0 && gb.guards_ok() && std::memcmp(gb.out, raw.data(), need) == 0, where, qncanon::status_name(mb));
            }
        } else {
            C.ck("maskswap.reject.simd", ma == qncanon::DEC_ERR_CORRUPT && mg1, where,
                  std::string(qncanon::policy_name(op)) + " " + qncanon::status_name(ma));
            gb.reset();
            const int mb = qncore::decode_frame(mut.data(), mut.size(), gb.out, need, qncore::UNPACK_SCALAR);
            C.ck("maskswap.reject.scalar", mb == qncanon::DEC_ERR_CORRUPT && gb.guards_ok(), where, qncanon::status_name(mb));
            ++cov.mask_swap_reject;
        }
    }

    // ---- strict-prefix truncation ----
    if (do_trunc) {
        std::vector<size_t> cuts;
        if (exhaustive_trunc || n <= 600u) {
            cuts.reserve(n);
            for (size_t c = 0; c < n; ++c) cuts.push_back(c);
        } else {
            for (size_t c = 0; c < 41u && c < n; ++c) cuts.push_back(c);
            const size_t tails[] = { 1u, 2u, 4u, 8u, 16u, 32u };
            for (int k = 0; k < 6; ++k) if (n > tails[k]) cuts.push_back(n - tails[k]);
            for (size_t k = 1; k < 14u; ++k) { const size_t c = (n * k) / 14u; if (c > 0u && c < n) cuts.push_back(c); }
            std::sort(cuts.begin(), cuts.end());
            cuts.erase(std::unique(cuts.begin(), cuts.end()), cuts.end());
        }
        for (size_t ci = 0; ci < cuts.size(); ++ci) {
            const size_t cut = cuts[ci];
            gb.reset();
            const int ca = qncore::decode_frame(stream.data(), cut, gb.out, need, qncore::UNPACK_SIMD);
            const bool cg1 = gb.guards_ok();
            gb.reset();
            const int cb = qncore::decode_frame(stream.data(), cut, gb.out, need, qncore::UNPACK_SCALAR);
            const bool cg2 = gb.guards_ok();
            const std::string wh2 = where + "/cut=" + std::to_string(cut);
            C.ck("trunc.non_ok", ca != qncanon::DEC_OK && cb != qncanon::DEC_OK, wh2, std::string(qncanon::status_name(ca)) + "/" + qncanon::status_name(cb));
            C.ck("trunc.parity", ca == cb, wh2, std::string(qncanon::status_name(ca)) + "/" + qncanon::status_name(cb));
            C.ck("trunc.guard", cg1 && cg2, wh2);
            ++cov.trunc_cuts; cov.trunc_decodes += 2;
        }
    }

    // ---- disabled / unknown tag mutations and enabled tag swaps ----
    if ((do_corrupt & 1) != 0 && (pattern == 3 || pattern == 4)) {
        std::vector<size_t> allpos;
        for (int tg = 0; tg < 256; ++tg) {
            for (size_t k = 0; k < sr.pos[tg].size(); ++k) allpos.push_back(sr.pos[tg][k]);
        }
        std::sort(allpos.begin(), allpos.end());
        allpos.erase(std::unique(allpos.begin(), allpos.end()), allpos.end());
        std::vector<size_t> use;
        if (!allpos.empty()) {
            use.push_back(allpos.front());
            if (allpos.size() > 2u) use.push_back(allpos[allpos.size() / 2u]);
            if (allpos.size() > 1u) use.push_back(allpos.back());
            std::sort(use.begin(), use.end());
            use.erase(std::unique(use.begin(), use.end()), use.end());
        }
        for (size_t ui = 0; ui < use.size(); ++ui) {
            const size_t pos = use[ui];
            std::vector<uint8_t> bad;
            const uint8_t always_bad[] = { 0x04u, 0x05u, 0x09u, 0x3Fu, 0x40u, 0x41u, 0x7Fu, 0x80u, 0xFFu };
            for (int k = 0; k < 9; ++k) bad.push_back(always_bad[k]);
            if ((mask & 0x02u) == 0u) bad.push_back(0x06u);
            if ((mask & 0x08u) == 0u) bad.push_back(0x07u);
            if ((mask & 0x10u) == 0u) bad.push_back(0x08u);
            for (size_t bi = 0; bi < bad.size(); ++bi) {
                std::vector<uint8_t> mut(stream);
                mut[32u + pos] = bad[bi];
                gb.reset();
                const int da = qncore::decode_frame(mut.data(), mut.size(), gb.out, need, qncore::UNPACK_SIMD);
                const bool dg1 = gb.guards_ok();
                gb.reset();
                const int db = qncore::decode_frame(mut.data(), mut.size(), gb.out, need, qncore::UNPACK_SCALAR);
                const bool dg2 = gb.guards_ok();
                const std::string wh2 = where + "/badTag@" + std::to_string(pos) + "=0x" + std::to_string((unsigned)bad[bi]);
                C.ck("corrupt.reject", da == qncanon::DEC_ERR_CORRUPT && db == qncanon::DEC_ERR_CORRUPT, wh2,
                      std::string(qncanon::status_name(da)) + "/" + qncanon::status_name(db));
                C.ck("corrupt.guard", dg1 && dg2, wh2);
                ++cov.corrupt_mut;
                if (bad[bi] == 0x06u || bad[bi] == 0x07u || bad[bi] == 0x08u) ++cov.disabled_tag_mutations;
            }
        }
        if (!allpos.empty()) {
            const size_t pos = allpos.front();
            const uint8_t orig = stream[32u + pos];
            for (int tg = 0; tg < 256; ++tg) {
                if (!qncanon::tag_allowed(mask, (uint32_t)tg)) continue;
                if ((uint8_t)tg == orig) continue;
                std::vector<uint8_t> mut(stream);
                mut[32u + pos] = (uint8_t)tg;
                gb.reset();
                const int sa = qncore::decode_frame(mut.data(), mut.size(), gb.out, need, qncore::UNPACK_SIMD);
                const bool sg1 = gb.guards_ok();
                std::vector<uint8_t> ref1(gb.out, gb.out + need);
                gb.reset();
                const int sb = qncore::decode_frame(mut.data(), mut.size(), gb.out, need, qncore::UNPACK_SCALAR);
                const bool sg2 = gb.guards_ok();
                bool same = (sa == sb) && (sa != 0 || std::memcmp(ref1.data(), gb.out, need) == 0);
                const std::string wh2 = where + "/swapTag@" + std::to_string(pos) + "=0x" + std::to_string(tg);
                C.ck("swap.parity", same && sg1 && sg2, wh2, std::string(qncanon::status_name(sa)) + "/" + qncanon::status_name(sb));
                if (ref_level > 0) {
                    std::vector<uint8_t> leg = legacy; leg[32u + pos] = (uint8_t)tg;
                    std::vector<uint8_t> rout(need, 0xCC);
                    const int rs = qnref_geom_decode(layout, leg.data(), leg.size(), rout.data(), need, w, h, qncore::UNPACK_SIMD, policy);
                    const bool ro = rs != 0 || std::memcmp(rout.data(), ref1.data(), need) == 0;
                    C.ck("swap.ref_parity", rs == sa && ro, wh2, std::string(qncanon::status_name(rs)) + "/" + qncanon::status_name(sa));
                }
                ++cov.tag_swaps;
            }
        }
    }

    // ---- full tiers: DIFF3/DIFF5/DIFF6 cannot masquerade as a lean mask ----
    if ((do_corrupt & 2) != 0 && pattern == 4 && policy == qncanon::POLICY_FULL && pixels >= 256u) {
        ++cov.full_streams;
        cov.full_diff3_tags += (long long)sr.cnt[0x06];
        cov.full_diff6_tags += (long long)sr.cnt[0x08];
        cov.full_diff5_tags += (long long)sr.cnt[0x07];
        const struct { uint8_t tag; int nm; uint32_t masks[4]; } cases[] = {
            { 0x06u, 2, { 0x05u, 0x0Du, 0u, 0u } },
            { 0x07u, 1, { 0x05u, 0u, 0u, 0u } },
            { 0x08u, 4, { 0x05u, 0x07u, 0x0Du, 0x0Fu } }
        };
        for (int ci = 0; ci < 3; ++ci) {
            const std::vector<size_t>& pv = sr.pos[cases[ci].tag];
            if (pv.empty()) continue;
            std::vector<size_t> picks;
            picks.push_back(pv.front());
            if (pv.size() > 1u) picks.push_back(pv.back());
            for (size_t pi = 0; pi < picks.size(); ++pi) {
                for (int mi = 0; mi < cases[ci].nm; ++mi) {
                    std::vector<uint8_t> mut(stream);
                    qncanon::wr32le(mut.data() + 16, qncanon::canonical_flags((int)cases[ci].masks[mi]));
                    gb.reset();
                    const int ma = qncore::decode_frame(mut.data(), mut.size(), gb.out, need, qncore::UNPACK_SIMD);
                    const bool mg1 = gb.guards_ok();
                    gb.reset();
                    const int mb = qncore::decode_frame(mut.data(), mut.size(), gb.out, need, qncore::UNPACK_SCALAR);
                    const bool mg2 = gb.guards_ok();
                    const std::string wh2 = where + "/masquerade/tag0x" + std::to_string((unsigned)cases[ci].tag) + "@" + std::to_string(picks[pi]) + "/mask0x" + std::to_string((unsigned)cases[ci].masks[mi]);
                    C.ck("masquerade.reject", ma == qncanon::DEC_ERR_CORRUPT && mb == qncanon::DEC_ERR_CORRUPT, wh2,
                          std::string(qncanon::status_name(ma)) + "/" + qncanon::status_name(mb));
                    C.ck("masquerade.guard", mg1 && mg2, wh2);
                    ++cov.disabled_tag_mutations;
                }
            }
        }
    }
}

static void header_tests() {
    C.phase = "header";
    const int layouts[3] = { qncanon::LAYOUT_RGB24, qncanon::LAYOUT_I420, qncanon::LAYOUT_NV12 };
    uint8_t okh[32];
    for (int li = 0; li < 3; ++li) for (int alpha = 0; alpha <= 1; ++alpha) for (int p = 0; p < qncanon::POLICY_COUNT; ++p) {
        const uint32_t mask = (uint32_t)qncanon::policy_mask(p);
        uint8_t hdr[32]; std::memset(hdr, 0xEE, sizeof hdr);
        const int be = qncanon::build_header(hdr, layouts[li], alpha, 33u, 17u, (int)mask);
        qncanon::Header h;
        const int pe = qncanon::parse_header(hdr, 32u, &h);
        const uint64_t et = qncanon::expected_full_tags(layouts[li], alpha, 33u, 17u);
        bool ok = be == 0 && pe == 0 && h.version == 1u && h.layout == (uint8_t)layouts[li] &&
            h.model == (uint8_t)qncanon::layout_model(layouts[li]) && h.alpha == (uint8_t)alpha &&
            h.width == 33u && h.height == 17u && h.tier_mask == mask && h.flags == (0x80000000u | mask) &&
            h.total_tags == (uint32_t)et &&
            std::memcmp(hdr, "QNXC", 4) == 0 && hdr[4] == 1u && hdr[5] == (uint8_t)layouts[li] &&
            hdr[6] == (uint8_t)qncanon::layout_model(layouts[li]) && hdr[7] == (uint8_t)alpha &&
            all_eq(hdr + 20, 0u, 4u) && all_eq(hdr + 28, 0u, 4u) && qncanon::rd32le(hdr + 8) == 33u && qncanon::rd32le(hdr + 12) == 17u;
        C.ck("build_parse.layout_alpha_policy", ok, std::string(qncanon::layout_name_ex(layouts[li], alpha)) + "/" + qncanon::policy_name(p), std::string(qncanon::status_name(be)) + "/" + qncanon::status_name(pe));
        if (li == 1 && alpha == 0 && p == 2) std::memcpy(okh, hdr, 32u);
        if (alpha == 1) ++cov.alpha_headers;
    }
    {
        const struct { int layout, alpha; uint32_t w, h; uint64_t tags; } k[] = {
            { 0, 0, 16, 1, 3 }, { 0, 0, 15, 1, 0 }, { 0, 1, 16, 1, 4 }, { 0, 1, 33, 2, 16 },
            { 1, 0, 32, 2, 6 }, { 1, 0, 32, 3, 10 }, { 2, 0, 17, 1, 1 }, { 1, 1, 32, 2, 10 }, { 2, 1, 32, 2, 10 }
        };
        for (size_t i = 0; i < sizeof(k) / sizeof(k[0]); ++i) {
            const uint64_t g = qncanon::expected_full_tags(k[i].layout, k[i].alpha, k[i].w, k[i].h);
            C.ck("expected_tags.hand", g == k[i].tags && g == alpha_ref_tags(k[i].layout, k[i].alpha, k[i].w, k[i].h),
                  std::to_string(k[i].w) + "x" + std::to_string(k[i].h) + "/a" + std::to_string(k[i].alpha),
                  "got=" + std::to_string(g));
        }
        const uint32_t dims[][2] = { {1,1}, {17,3}, {32,2}, {33,3}, {64,8}, {1200,800}, {3841,2400}, {6400,4000} };
        for (size_t di = 0; di < sizeof(dims) / sizeof(dims[0]); ++di) for (int li = 0; li < 3; ++li) for (int alpha = 0; alpha <= 1; ++alpha) {
            const uint64_t g = qncanon::expected_full_tags(layouts[li], alpha, dims[di][0], dims[di][1]);
            C.ck("expected_tags.alpha_ref", g == alpha_ref_tags(layouts[li], alpha, dims[di][0], dims[di][1]),
                  std::to_string(dims[di][0]) + "x" + std::to_string(dims[di][1]) + "/" + qncanon::layout_name_ex(layouts[li], alpha));
        }
    }
    // legal tier masks / tag sets / flags
    {
        int badmask = 0;
        for (int m = 0; m < 32; ++m) {
            const bool legal = (m == 0x05 || m == 0x07 || m == 0x0D || m == 0x0F || m == 0x1F);
            if (qncanon::tier_mask_allowed((uint32_t)m) != legal) ++badmask;
            if ((qncanon::canonical_flags(m) != 0u) != legal) ++badmask;
            if (legal && qncanon::canonical_flags(m) != (0x80000000u | (uint32_t)m)) ++badmask;
        }
        C.ck("tier_mask.table", badmask == 0, "0..31", "bad=" + std::to_string(badmask));
        int badtag = 0;
        for (int pi = 0; pi < qncanon::POLICY_COUNT; ++pi) {
            const int mask = qncanon::policy_mask(pi);
            for (int t = 0; t < 256; ++t) {
                bool expect = (t == 0x00 || t == 0x01 || t == 0x02 || t == 0x03);
                if (t == 0x06) expect = (mask & 0x02) != 0;
                if (t == 0x07) expect = (mask & 0x08) != 0;
                if (t == 0x08) expect = (mask & 0x10) != 0;
                if (qncanon::tag_allowed((uint32_t)mask, (uint32_t)t) != expect) ++badtag;
            }
        }
        C.ck("tag_allowed.table", badtag == 0, "all_masks/all_tags", "bad=" + std::to_string(badtag));
    }
    // invalid builds
    {
        uint8_t h[32]; int bad = 0;
        if (qncanon::build_header(h, -1, 0, 8, 8, 5) == 0) ++bad;
        if (qncanon::build_header(h, 3, 0, 8, 8, 5) == 0) ++bad;
        if (qncanon::build_header(h, 0, -1, 8, 8, 5) == 0) ++bad;
        if (qncanon::build_header(h, 0, 2, 8, 8, 5) == 0) ++bad;
        if (qncanon::build_header(h, 0, 0, 0, 8, 5) == 0) ++bad;
        if (qncanon::build_header(h, 0, 0, 8, 0, 5) == 0) ++bad;
        const int illegal[] = { 0, 1, 2, 3, 4, 6, 8, 9, 10, 11, 12, 16, 17, 29, 30, 30 };
        for (int i = 0; i < 15; ++i) if (qncanon::build_header(h, 0, 0, 8, 8, illegal[i]) == 0) ++bad;
        if (qncanon::build_header(nullptr, 0, 0, 8, 8, 5) == 0) ++bad;
        C.ck("build.invalid", bad == 0, "argument_checks", "bad=" + std::to_string(bad));
        qncanon::Header hh;
        C.ck("parse.argument", qncanon::parse_header(nullptr, 32, &hh) == qncanon::DEC_ERR_ARGUMENT &&
              qncanon::parse_header(okh, 32, nullptr) == qncanon::DEC_ERR_ARGUMENT, "null");
    }

    // header field mutations from a valid canonical header
    {
        uint8_t h[32]; std::memcpy(h, okh, 32u);
        int bad = 0;
        for (size_t n = 0; n < 32u; ++n) {
            qncanon::Header hh;
            if (qncanon::parse_header(okh, n, &hh) != qncanon::DEC_ERR_TRUNCATED) ++bad;
            ++cov.header_mutations;
        }
        C.ck("header.prefix_lengths", bad == 0, "0..31", "bad=" + std::to_string(bad));
        std::vector<uint8_t> dst(33u * 17u + 2u * 17u * 9u, 0xCCu);
        const size_t dn[4] = { 0u, 1u, 15u, 31u };
        for (int i = 0; i < 4; ++i) {
            const int de = qncore::decode_frame(okh, dn[i], dst.data(), dst.size(), qncore::UNPACK_SIMD);
            C.ck("decode.truncated_header", de == qncanon::DEC_ERR_TRUNCATED, std::to_string(dn[i]), qncanon::status_name(de));
        }
    }
    {
        uint8_t h[32]; qncanon::Header hh;
        std::vector<uint8_t> dst(901u, 0xCCu);
        const char* wrong_magic[4] = { "QNXX", "QNCX", "QNC1", "\0\0\0\0" };
        for (int i = 0; i < 4; ++i) {
            std::memcpy(h, okh, 32u); std::memcpy(h, wrong_magic[i], 4u);
            C.ck("magic.reject", qncanon::parse_header(h, 32u, &hh) == qncanon::DEC_ERR_MAGIC, std::string(wrong_magic[i]), qncanon::status_name(qncanon::parse_header(h, 32u, &hh)));
            qncanon::wr32le(h + 16, 0x8000000Du);
            C.ck("magic.reject.flags", qncanon::parse_header(h, 32u, &hh) == qncanon::DEC_ERR_MAGIC, std::string(wrong_magic[i]) + "+flags");
        }
        std::memcpy(h, okh, 32u); h[0] = 'Q'; h[1] = 'N'; h[2] = 'X'; h[3] = 'T';
        C.ck("legacy.magic.parse", qncanon::parse_header(h, 32u, &hh) == qncanon::DEC_ERR_LEGACY, "QNXT");
        C.ck("legacy.magic.decode", qncore::decode_frame(h, 32u, dst.data(), dst.size(), qncore::UNPACK_SIMD) == qncanon::DEC_ERR_LEGACY, "QNXT");
        const uint8_t vers[3] = { 0u, 2u, 255u };
        for (int i = 0; i < 3; ++i) {
            std::memcpy(h, okh, 32u); h[4] = vers[i];
            C.ck("version.reject", qncanon::parse_header(h, 32u, &hh) == qncanon::DEC_ERR_VERSION, std::to_string((int)vers[i]));
            ++cov.header_mutations;
        }
    }
    {
        uint8_t h[32]; qncanon::Header hh; std::vector<uint8_t> dst(901u, 0xCCu);
        const uint32_t legacy_flags[] = { 4u, 5u, 6u, 0x404u, 0x405u, 0x406u, 0x805u, 0xC05u, 0x5C04u, 0x7C04u, 0xDC04u, 0xFC04u, 0x1FC04u };
        for (size_t i = 0; i < sizeof(legacy_flags) / sizeof(legacy_flags[0]); ++i) {
            std::memcpy(h, okh, 32u);
            qncanon::wr32le(h + 16, legacy_flags[i]);
            const int pe = qncanon::parse_header(h, 32u, &hh);
            const int de = qncore::decode_frame(h, 32u, dst.data(), dst.size(), qncore::UNPACK_SIMD);
            C.ck("legacy.flags.reject", pe == qncanon::DEC_ERR_FORMAT && de == qncanon::DEC_ERR_FORMAT, std::string("0x") + std::to_string((unsigned)legacy_flags[i]), std::string(qncanon::status_name(pe)) + "/" + qncanon::status_name(de));
            ++cov.header_mutations;
        }
        const char* origins = nullptr;
        for (size_t i = 0; i < sizeof(legacy_flags) / sizeof(legacy_flags[0]); ++i) { origins = qncanon::legacy_flags_origin(legacy_flags[i]); if (!origins) break; }
        C.ck("legacy.flags.table", origins != nullptr, "legacy_flags_origin");
        int badbits = 0;
        for (int bit = 5; bit <= 30; ++bit) {
            std::memcpy(h, okh, 32u);
            qncanon::wr32le(h + 16, 0x8000000Du | (1u << bit));
            if (qncanon::parse_header(h, 32u, &hh) != qncanon::DEC_ERR_FORMAT) ++badbits;
            ++cov.header_mutations;
        }
        C.ck("flags.reserved_bits", badbits == 0, "bits5..30", "bad=" + std::to_string(badbits));
        std::memcpy(h, okh, 32u); qncanon::wr32le(h + 16, 0x0000000Du);
        C.ck("flags.no_marker", qncanon::parse_header(h, 32u, &hh) == qncanon::DEC_ERR_FORMAT &&
              qncore::decode_frame(h, 32u, dst.data(), dst.size(), qncore::UNPACK_SIMD) == qncanon::DEC_ERR_FORMAT, "0x0000000D");
        std::memcpy(h, okh, 32u); qncanon::wr32le(h + 16, 0u);
        C.ck("flags.zero", qncanon::parse_header(h, 32u, &hh) == qncanon::DEC_ERR_FORMAT, "0");
        int badmasks = 0;
        for (int m = 0; m < 32; ++m) {
            if (qncanon::tier_mask_allowed((uint32_t)m)) continue;
            std::memcpy(h, okh, 32u); qncanon::wr32le(h + 16, 0x80000000u | (uint32_t)m);
            if (qncanon::parse_header(h, 32u, &hh) != qncanon::DEC_ERR_FORMAT) ++badmasks;
            ++cov.header_mutations;
        }
        C.ck("flags.illegal_tier_masks", badmasks == 0, "all", "bad=" + std::to_string(badmasks));
        int badfields = 0;
        const uint8_t badlayouts[3] = { 3u, 4u, 255u };
        for (int i = 0; i < 3; ++i) { std::memcpy(h, okh, 32u); h[5] = badlayouts[i]; if (qncanon::parse_header(h, 32u, &hh) != qncanon::DEC_ERR_FORMAT) ++badfields; }
        for (int i = 0; i < 3; ++i) { std::memcpy(h, okh, 32u); h[6] = (uint8_t)(okh[6] ^ 1u); if (qncanon::parse_header(h, 32u, &hh) != qncanon::DEC_ERR_FORMAT) ++badfields; }
        const uint8_t badalpha[2] = { 2u, 255u };
        for (int i = 0; i < 2; ++i) { std::memcpy(h, okh, 32u); h[7] = badalpha[i]; if (qncanon::parse_header(h, 32u, &hh) != qncanon::DEC_ERR_FORMAT) ++badfields; }
        C.ck("header.bad_layout_model_alpha", badfields == 0, "fields", "bad=" + std::to_string(badfields));
        int baddims = 0;
        const uint32_t bd[3] = { 0u, 0x80000000u, 0xFFFFFFFFu };
        for (int i = 0; i < 3; ++i) {
            std::memcpy(h, okh, 32u); qncanon::wr32le(h + 8, bd[i]); if (qncanon::parse_header(h, 32u, &hh) != qncanon::DEC_ERR_DIMENSION) ++baddims;
            std::memcpy(h, okh, 32u); qncanon::wr32le(h + 12, bd[i]); if (qncanon::parse_header(h, 32u, &hh) != qncanon::DEC_ERR_DIMENSION) ++baddims;
        }
        C.ck("header.dimension", baddims == 0, "zero_and_high_bit", "bad=" + std::to_string(baddims));
        int badres = 0;
        for (int i = 0; i < 4; ++i) {
            std::memcpy(h, okh, 32u); h[20 + i] = 1u; if (qncanon::parse_header(h, 32u, &hh) != qncanon::DEC_ERR_CORRUPT) ++badres;
            std::memcpy(h, okh, 32u); h[28 + i] = 1u; if (qncanon::parse_header(h, 32u, &hh) != qncanon::DEC_ERR_CORRUPT) ++badres;
        }
        C.ck("header.reserved", badres == 0, "20..23,28..31", "bad=" + std::to_string(badres));
    }
    // alpha=1 canonical headers: valid grammar, unsupported by the core decoder
    {
        std::vector<uint8_t> dst(33u * 17u + 2u * 17u * 9u + 33u * 17u, 0xCCu);
        for (int li = 0; li < 3; ++li) for (int p = 0; p < qncanon::POLICY_COUNT; ++p) {
            uint8_t h[32];
            const int be = qncanon::build_header(h, layouts[li], 1, 33u, 17u, qncanon::policy_mask(p));
            qncanon::Header hh;
            const int pe = qncanon::parse_header(h, 32u, &hh);
            const bool ok = be == 0 && pe == 0 && hh.alpha == 1u && hh.layout == (uint8_t)layouts[li] &&
                hh.total_tags == (uint32_t)alpha_ref_tags(layouts[li], 1, 33u, 17u);
            C.ck("alpha1.header", ok, std::string(qncanon::layout_name_ex(layouts[li], 1)) + "/" + qncanon::policy_name(p));
            const int de = qncore::decode_frame(h, 32u, dst.data(), dst.size(), qncore::UNPACK_SIMD);
            const int de2 = qncore::decode_frame(h, 32u, dst.data(), dst.size(), qncore::UNPACK_SCALAR);
            int dl = 0;
            if (layouts[li] == qncanon::LAYOUT_RGB24) dl = qncore::decode_rgb24(h, 32u, dst.data(), dst.size(), qncore::UNPACK_SIMD);
            else if (layouts[li] == qncanon::LAYOUT_I420) dl = qncore::decode_i420(h, 32u, dst.data(), dst.size(), qncore::UNPACK_SIMD);
            else dl = qncore::decode_nv12(h, 32u, dst.data(), dst.size(), qncore::UNPACK_SIMD);
            C.ck("alpha1.unsupported", de == qncanon::DEC_ERR_UNSUPPORTED && de2 == qncanon::DEC_ERR_UNSUPPORTED && dl == qncanon::DEC_ERR_UNSUPPORTED,
                  std::string(qncanon::layout_name_ex(layouts[li], 1)) + "/" + qncanon::policy_name(p), qncanon::status_name(de));
        }
    }
    // legacy streams emitted by the untouched lean-hot encoder are rejected; rewriting
    // only the 32-byte header to canonical makes the same payload decode.
    {
        for (int li = 0; li < 3; ++li) for (int p = 0; p < qncanon::POLICY_COUNT; ++p) {
            const int layout = layouts[li];
            const uint32_t w = 33u, hgt = 17u;
            std::vector<uint8_t> raw = make_raw(layout, w, hgt, 3, 0x1234u + (uint64_t)li * 13u + (uint64_t)p * 7u);
            std::vector<uint8_t> hs(qncanon::encode_bound(layout, 0, w, hgt), 0x5Cu);
            size_t hn = 0;
            const int he = qnref_hot_encode(layout, raw.data(), w, hgt, hs.data(), hs.size(), &hn, p);
            const std::string where = std::string("legacy/") + qncanon::layout_name(layout) + "/" + qncanon::policy_name(p);
            C.ck("legacy.encode", he == 0 && hn >= 32u, where);
            if (he != 0 || hn < 32u) continue;
            hs.resize(hn);
            qncanon::Header hh;
            C.ck("legacy.parse_legacy", qncanon::parse_header(hs.data(), hn, &hh) == qncanon::DEC_ERR_LEGACY, where);
            C.ck("legacy.decode_legacy", qncore::decode_frame(hs.data(), hn, nullptr, raw.size(), qncore::UNPACK_SIMD) == qncanon::DEC_ERR_LEGACY, where);
            std::vector<uint8_t> patch_magic(hs); std::memcpy(patch_magic.data(), "QNXC", 4u);
            C.ck("legacy.patch_magic_oldflags", qncanon::parse_header(patch_magic.data(), hn, &hh) == qncanon::DEC_ERR_FORMAT, where);
            std::vector<uint8_t> canon(hs);
            qncanon::build_header(canon.data(), layout, 0, w, hgt, qncanon::policy_mask(p));
            GuardBuf gb(raw.size());
            const int ds = qncore::decode_frame(canon.data(), hn, gb.out, raw.size(), qncore::UNPACK_SIMD);
            const bool deq = ds == 0 && std::memcmp(gb.out, raw.data(), raw.size()) == 0;
            gb.reset();
            const int dsc = qncore::decode_frame(canon.data(), hn, gb.out, raw.size(), qncore::UNPACK_SCALAR);
            const bool deq2 = dsc == 0 && gb.guards_ok() && std::memcmp(gb.out, raw.data(), raw.size()) == 0;
            C.ck("legacy.header_rewrite_only", deq && deq2, where, std::string(qncanon::status_name(ds)) + "/" + qncanon::status_name(dsc));
            C.ck("legacy.payload_unchanged", hn >= 32u && std::memcmp(canon.data() + 32, hs.data() + 32, hn - 32u) == 0, where);
            ++cov.legacy_streams;
        }
    }
}

static const char* kBuildFlagsText = QN_CORE_BUILD_FLAGS;

} // namespace

int main(int argc, char** argv) {
    std::string out_path = "research/qoi-next/integrate-core/results/test_summary.json";
    bool do_header = true, do_main = true, do_sweep = true;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--out" && i + 1 < argc) out_path = argv[++i];
        else if (a == "--no-header") do_header = false;
        else if (a == "--no-main") do_main = false;
        else if (a == "--no-sweep") do_sweep = false;
        else { std::fprintf(stderr, "unknown argument: %s\n", a.c_str()); return 2; }
    }
    const std::string start_utc = utc_now();
    std::printf("[core_test] build_flags=%s simd=%d general=%d nt=%d\n", kBuildFlagsText, (int)QNL_HAVE_SSE2, (int)QN_CORE_FORCE_GENERAL, (int)QN_ISA_NT);
    std::fflush(stdout);
    if (do_header) header_tests();
    if (do_main) {
        C.phase = "main";
        struct SizeCase { uint32_t w, h; const char* tag; };
        static const SizeCase kSizes[] = {
            {1,1,"tiny_1x1"}, {1,2,"tiny_1x2"}, {2,1,"tiny_2x1"}, {3,3,"tiny_3x3"}, {7,5,"tiny_7x5"},
            {15,3,"w15_h3"}, {16,1,"w16_h1"}, {17,2,"w17_h2"}, {23,4,"w23_h4"}, {31,5,"w31_h5"},
            {32,1,"w32_h1"}, {33,3,"w33_h3"}, {40,5,"w40_h5"}, {47,9,"w47_h9"}, {48,2,"w48_h2"},
            {56,4,"w56_h4"}, {63,17,"w63_h17"}, {64,3,"w64_h3"}, {1200,800,"syn_chart_1200x800"},
            {891,800,"real_shot_891x800"}, {2736,1539,"real_silk_2736x1539"}, {3839,2400,"real_ribbon_3839x2400"},
            {3840,2401,"real_ribbon_3840x2401"}, {3841,2400,"real_paper_3841x2400"}, {6400,4000,"real_hires_6400x4000"},
            {3840,2400,"even_control_3840x2400"}
        };
        const size_t nsz = sizeof(kSizes) / sizeof(kSizes[0]);
        for (size_t si = 0; si < nsz; ++si) {
            const SizeCase& sc = kSizes[si];
            const uint64_t pixels = (uint64_t)sc.w * (uint64_t)sc.h;
            const bool heavy = pixels > 300000ull;
            const int pats[2] = { 3, 4 };
            for (int pi = 0; pi < (heavy ? 2 : PAT_COUNT); ++pi) {
                const int pattern = heavy ? pats[pi] : pi;
                for (int layout = 0; layout < 3; ++layout) {
                    for (int policy = 0; policy < qncanon::POLICY_COUNT; ++policy) {
                        const uint64_t seed = mix64(0x9E3779B97F4A7C15ull * (uint64_t)(si + 1u) ^
                            (uint64_t)(pattern + 1u) * 0xBF58476D1CE4E5B9ull ^ (uint64_t)(layout + 1u) * 0x94D049BB133111EBull ^
                            (uint64_t)(policy + 1u) * 0x2545F4914F6CDD1Dull);
                        const int ref_level = heavy ? 1 : 2;
                        const bool do_trunc = pixels <= 1000000ull;
                        int extra = 0;
                        if (!heavy && (pattern == 3 || pattern == 4)) extra |= 1;
                        if (pattern == 4 && policy == qncanon::POLICY_FULL && pixels >= 256u) extra |= 2;
                        test_stream(layout, sc.w, sc.h, pattern, policy, seed, ref_level, false, do_trunc, false, extra);
                    }
                }
            }
            if ((si + 1u) % 5u == 0u) {
                std::printf("[main] size=%s checks=%lld failures=%lld\n", sc.tag, C.checks, C.failures);
                std::fflush(stdout);
            }
        }
    }
    if (do_sweep) {
        C.phase = "sweep";
        for (uint32_t hgt = 1; hgt <= 24u; ++hgt) for (uint32_t w = 1; w <= 24u; ++w) {
            for (int li = 0; li < 2; ++li) {
                const int layout = li == 0 ? qncanon::LAYOUT_I420 : qncanon::LAYOUT_NV12;
                for (int policy = 0; policy < qncanon::POLICY_COUNT; ++policy) {
                    const uint64_t seed = mix64(0x51ED270Bull * (hgt * 32u + w) ^ (uint64_t)(li + 1u) * 0x9E3779B97F4A7C15ull ^ (uint64_t)(policy + 1u) * 0xC6BC279692B5C323ull);
                    test_stream(layout, w, hgt, 3, policy, seed, 1, true, (w <= 8u && hgt <= 8u), false, 0);
                }
            }
        }
        for (uint32_t hgt = 1; hgt <= 16u; ++hgt) for (uint32_t w = 1; w <= 16u; ++w) {
            for (int policy = 0; policy < qncanon::POLICY_COUNT; ++policy) {
                const uint64_t seed = mix64(0x7F4A7C15ull * (hgt * 32u + w) ^ (uint64_t)(policy + 1u) * 0xD6E8FEB86659FD93ull);
                test_stream(qncanon::LAYOUT_RGB24, w, hgt, 3, policy, seed, 1, true, (w <= 8u && hgt <= 8u), false, 0);
            }
        }
        std::printf("[sweep] streams=%lld decodes=%lld checks=%lld failures=%lld\n", cov.sweep_streams, cov.sweep_decodes, C.checks, C.failures);
        std::fflush(stdout);
    }
    const std::string end_utc = utc_now();
    std::printf("[core_test] build_flags=%s checks=%lld failures=%lld main_streams=%lld main_decodes=%lld sweep_streams=%lld sweep_decodes=%lld trunc_cuts=%lld trunc_decodes=%lld corrupt_mut=%lld tag_swaps=%lld header_mutations=%lld legacy_streams=%lld alpha_headers=%lld full_streams=%lld full_t3=%lld full_t5=%lld full_t6=%lld disabled_mut=%lld mask_swap_ok=%lld mask_swap_reject=%lld\n",
                kBuildFlagsText, C.checks, C.failures, cov.main_streams, cov.main_decodes, cov.sweep_streams, cov.sweep_decodes,
                cov.trunc_cuts, cov.trunc_decodes, cov.corrupt_mut, cov.tag_swaps, cov.header_mutations, cov.legacy_streams,
                cov.alpha_headers, cov.full_streams, cov.full_diff3_tags, cov.full_diff5_tags, cov.full_diff6_tags,
                cov.disabled_tag_mutations, cov.mask_swap_ok, cov.mask_swap_reject);
    if (!C.fail_msgs.empty()) {
        std::printf("[core_test] first failures:\n");
        for (size_t i = 0; i < C.fail_msgs.size(); ++i) std::printf("  %s\n", C.fail_msgs[i].c_str());
    }
    if (!out_path.empty()) {
        FILE* f = std::fopen(out_path.c_str(), "wb");
        if (!f) { std::fprintf(stderr, "cannot write %s\n", out_path.c_str()); return 1; }
        std::fprintf(f, "{\n  \"schema\": \"qoi-next-integrate-core-test-v1\",\n");
        std::fprintf(f, "  \"build_flags\": \"%s\", \"simd\": %d, \"force_general\": %d, \"nt\": %d,\n",
                     kBuildFlagsText, (int)QNL_HAVE_SSE2, (int)QN_CORE_FORCE_GENERAL, (int)QN_ISA_NT);
        std::fprintf(f, "  \"start_utc\": \"%s\", \"end_utc\": \"%s\",\n", start_utc.c_str(), end_utc.c_str());
        std::fprintf(f, "  \"checks\": %lld, \"failures\": %lld,\n", C.checks, C.failures);
        std::fprintf(f, "  \"coverage\": {\"main_streams\": %lld, \"main_decodes\": %lld, \"sweep_streams\": %lld, \"sweep_decodes\": %lld, \"trunc_cuts\": %lld, \"trunc_decodes\": %lld, \"corrupt_mut\": %lld, \"tag_swaps\": %lld, \"header_mutations\": %lld, \"legacy_streams\": %lld, \"alpha_headers\": %lld, \"full_streams\": %lld, \"full_diff3_tags\": %lld, \"full_diff5_tags\": %lld, \"full_diff6_tags\": %lld, \"disabled_tag_mutations\": %lld, \"mask_swap_ok\": %lld, \"mask_swap_reject\": %lld},\n",
                     cov.main_streams, cov.main_decodes, cov.sweep_streams, cov.sweep_decodes, cov.trunc_cuts, cov.trunc_decodes,
                     cov.corrupt_mut, cov.tag_swaps, cov.header_mutations, cov.legacy_streams, cov.alpha_headers, cov.full_streams,
                     cov.full_diff3_tags, cov.full_diff5_tags, cov.full_diff6_tags, cov.disabled_tag_mutations, cov.mask_swap_ok, cov.mask_swap_reject);
        std::fprintf(f, "  \"phases\": {");
        bool first = true;
        for (std::map<std::string, std::pair<long long, long long> >::const_iterator it = C.per_phase.begin(); it != C.per_phase.end(); ++it) {
            std::fprintf(f, "%s\n    \"%s\": {\"checks\": %lld, \"failures\": %lld}", first ? "" : ",", it->first.c_str(), it->second.first, it->second.second);
            first = false;
        }
        std::fprintf(f, "\n  },\n  \"failures_sample\": [");
        for (size_t i = 0; i < C.fail_msgs.size(); ++i) {
            std::fprintf(f, "%s\n    \"%s\"", i ? "," : "", C.fail_msgs[i].c_str());
        }
        std::fprintf(f, "\n  ]\n}\n");
        std::fclose(f);
    }
    return C.failures == 0 ? 0 : 1;
}

