// Correctness / validation suite for the experimental lean-tiers codec.
// Covers: 20-size matrix (odd widths/heights, short tails) x 3 layouts x 3
// deterministic patterns x 5 policies; crafted tier boundaries; generated
// photo/ui/gradient/noise 1024^2; real win_img28 3840x2400 I420/NV12;
// NV12<->I420 conversion; scalar/SIMD cross validation; capacity, truncated
// prefixes, trailing bytes, reserved/header corruption and disabled tags.
#include "qn_lean_decode.hpp"
#include "qn_lean_encode.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "bench_image.hpp"
#include "qoypp_bench_image.hpp"

namespace {
namespace qn = qnlean;

enum Fmt { F_RGB24 = 0, F_I420 = 1, F_NV12 = 2 };
const char* fmt_name(int f) { return f == F_RGB24 ? "rgb24" : (f == F_I420 ? "i420" : "nv12"); }

struct Frame {
    uint32_t w = 0, h = 0;
    int fmt = F_RGB24;
    std::vector<uint8_t> raw;
};

std::size_t frame_size(int fmt, uint32_t w, uint32_t h) {
    if (fmt == F_RGB24) return (std::size_t)w * h * 3u;
    const uint32_t cw = (w + 1u) / 2u, ch = (h + 1u) / 2u;
    return (std::size_t)w * h + 2u * (std::size_t)cw * ch;
}

uint32_t g_rng = 0x12345678u;
uint32_t rng32() { g_rng ^= g_rng << 13; g_rng ^= g_rng >> 17; g_rng ^= g_rng << 5; return g_rng; }

// Deterministic block generator covering RUN, low-amplitude residuals, tier
// boundaries, RAW and block/row copies.
void fill_plane(uint8_t* p, uint32_t w, uint32_t h, std::size_t stride, uint32_t seed) {
    g_rng = seed ? seed : 1u;
    for (uint32_t y = 0; y < h; ++y) {
        uint8_t* row = p + (std::size_t)y * stride;
        for (uint32_t x = 0; x < w; x += 16u) {
            const uint32_t len = (w - x) < 16u ? (w - x) : 16u;
            const uint32_t mode = rng32() & 15u;
            uint8_t* o = row + x;
            if (mode == 0u) {
                const uint8_t c = (uint8_t)rng32();
                for (uint32_t i = 0; i < len; ++i) o[i] = c;
            } else if (mode == 1u) {
                uint8_t v = x ? row[x - 1u] : (y ? p[(std::size_t)(y - 1u) * stride + 0u] : 0u);
                for (uint32_t i = 0; i < len; ++i) { v = (uint8_t)(v + (int)(rng32() % 4u) - 2); o[i] = v; }
            } else if (mode == 2u) {
                uint8_t v = x ? row[x - 1u] : (uint8_t)rng32();
                for (uint32_t i = 0; i < len; ++i) { v = (uint8_t)(v + (int)(rng32() % 17u) - 8); o[i] = v; }
            } else if (mode == 3u) {
                for (uint32_t i = 0; i < len; ++i) o[i] = (uint8_t)rng32();
            } else if (mode == 4u && x >= 16u && len == 16u) {
                std::memcpy(o, row + x - 16u, len);
            } else if (mode == 5u && y > 0u && len == 16u) {
                std::memcpy(o, p + (std::size_t)(y - 1u) * stride + x, len);
            } else if (mode == 6u) {
                uint8_t v = x ? row[x - 1u] : 0u;
                for (uint32_t i = 0; i < len; ++i) { v++; o[i] = v; }
            } else if (mode == 7u) {
                const uint8_t c = (uint8_t)(rng32() & 0xFFu);
                for (uint32_t i = 0; i < len; ++i) o[i] = (uint8_t)(c + i);
            } else if (mode == 8u) {
                uint8_t v = x ? row[x - 1u] : (uint8_t)rng32();
                for (uint32_t i = 0; i < len; ++i) { v = (uint8_t)(v + (int)(rng32() % 8u) - 4); o[i] = v; }
            } else if (mode == 9u) {
                uint8_t v = x ? row[x - 1u] : (uint8_t)rng32();
                for (uint32_t i = 0; i < len; ++i) { v = (uint8_t)(v + (int)(rng32() % 32u) - 16); o[i] = v; }
            } else if (mode == 10u) {
                uint8_t v = x ? row[x - 1u] : (uint8_t)rng32();
                for (uint32_t i = 0; i < len; ++i) { v = (uint8_t)(v + (int)(rng32() % 64u) - 32); o[i] = v; }
            } else if (mode == 11u) {
                uint8_t v = x ? row[x - 1u] : (uint8_t)rng32();
                for (uint32_t i = 0; i < len; ++i) { v = (uint8_t)(v + (int)(rng32() % 12u) - 6); o[i] = v; }
            } else if (mode == 12u && x >= 16u && len == 16u) {
                const uint8_t d = (uint8_t)(rng32() % 5u);
                for (uint32_t i = 0; i < len; ++i) o[i] = (uint8_t)(row[x - 16u + i] + d);
            } else if (mode == 13u) {
                const uint8_t c = (uint8_t)rng32();
                const uint8_t d = (uint8_t)((int)(rng32() % 3u) - 1);
                for (uint32_t i = 0; i < len; ++i) o[i] = (uint8_t)(c + (i + 1 == len ? d : 0));
            } else if (mode == 14u) {
                uint8_t v = x ? row[x - 1u] : (uint8_t)rng32();
                for (uint32_t i = 0; i < len; ++i) { v = (uint8_t)(v + ((i & 1) ? -1 : 1)); o[i] = v; }
            } else {
                uint8_t v = x ? row[x - 1u] : (uint8_t)rng32();
                for (uint32_t i = 0; i < len; ++i) { v = (uint8_t)(v + (int)(rng32() % 3u) - 1); o[i] = v; }
            }
        }
    }
}

void fill_frame(Frame& f, int pattern) {
    f.raw.assign(frame_size(f.fmt, f.w, f.h), 0u);
    const uint32_t cw = (f.w + 1u) / 2u, ch = (f.h + 1u) / 2u;
    if (pattern == 0) return;
    const uint32_t salt = pattern == 1 ? 0u : (pattern == 2 ? 0x9E3779B1u : 0x7F4A7C15u);
    if (f.fmt == F_RGB24) {
        std::vector<uint8_t> r((std::size_t)f.w * f.h), g(r.size()), b(r.size());
        fill_plane(r.data(), f.w, f.h, f.w, 0x9E3779B1u ^ salt);
        fill_plane(g.data(), f.w, f.h, f.w, 0x85EBCA77u ^ salt);
        fill_plane(b.data(), f.w, f.h, f.w, 0xC2B2AE3Du ^ salt);
        for (std::size_t i = 0; i < r.size(); ++i) {
            f.raw[3u * i + 0u] = r[i]; f.raw[3u * i + 1u] = g[i]; f.raw[3u * i + 2u] = b[i];
        }
    } else {
        fill_plane(f.raw.data(), f.w, f.h, f.w, 0x27D4EB2Fu ^ salt);
        std::vector<uint8_t> u((std::size_t)cw * ch), v(u.size());
        fill_plane(u.data(), cw, ch, cw, 0x165667B1u ^ salt);
        fill_plane(v.data(), cw, ch, cw, 0xD3A2646Cu ^ salt);
        uint8_t* dst = f.raw.data() + (std::size_t)f.w * f.h;
        if (f.fmt == F_I420) {
            std::memcpy(dst, u.data(), u.size());
            std::memcpy(dst + u.size(), v.data(), v.size());
        } else {
            for (std::size_t i = 0; i < u.size(); ++i) { dst[2u * i + 0u] = u[i]; dst[2u * i + 1u] = v[i]; }
        }
    }
}

int g_checks = 0, g_fail = 0;
void check(bool cond, const std::string& what) {
    g_checks++;
    if (!cond) {
        g_fail++;
        if (g_fail <= 200) std::printf("FAIL: %s\n", what.c_str());
    }
}

uint8_t tag_for_bits(int b) {
    switch (b) {
    case 2: return qn::TAG_DIFF2;
    case 3: return qn::TAG_DIFF3;
    case 4: return qn::TAG_DIFF4;
    case 5: return qn::TAG_DIFF5;
    case 6: return qn::TAG_DIFF6;
    default: return qn::TAG_RAW;
    }
}

uint8_t expected_tag(const uint8_t* vals, uint32_t len, uint8_t left, int mask) {
    int need = 0;
    uint8_t prev = left;
    for (uint32_t i = 0; i < len; ++i) {
        const int r = (int)(int8_t)(uint8_t)(vals[i] - prev);
        prev = vals[i];
        if (r != 0) {
            int b = 1;
            while (!(r >= -(1 << (b - 1)) && r <= (1 << (b - 1)) - 1)) ++b;
            if (b > need) need = b;
        }
    }
    if (need == 0) return qn::TAG_RUN;
    for (int cand = 2; cand <= 6; ++cand) {
        if ((mask & (1 << (cand - 2))) && need <= cand) return tag_for_bits(cand);
    }
    return qn::TAG_RAW;
}

std::vector<uint8_t> expected_tags(const Frame& f, int policy) {
    const int mask = qn::policy_mask(policy);
    std::vector<uint8_t> tags;
    if (f.fmt == F_RGB24) {
        for (uint32_t y = 0; y < f.h; ++y) {
            const uint8_t* row = f.raw.data() + (size_t)y * f.w * 3u;
            uint8_t lr = 0, lg = 0, lb = 0;
            for (uint32_t x = 0; x < f.w; x += 16u) {
                const uint32_t len = std::min(16u, f.w - x);
                if (len < 16u) continue;
                alignas(16) uint8_t r[16], g[16], b[16];
                for (uint32_t i = 0; i < 16; ++i) {
                    r[i] = row[(x + i) * 3u + 0]; g[i] = row[(x + i) * 3u + 1]; b[i] = row[(x + i) * 3u + 2];
                }
                tags.push_back(expected_tag(r, 16, lr, mask)); lr = r[15];
                tags.push_back(expected_tag(g, 16, lg, mask)); lg = g[15];
                tags.push_back(expected_tag(b, 16, lb, mask)); lb = b[15];
            }
        }
    } else {
        const uint32_t cw = (f.w + 1u) / 2u, ch = (f.h + 1u) / 2u;
        const uint8_t* yp = f.raw.data();
        const uint8_t* up = yp + (size_t)f.w * f.h;
        const uint8_t* vp = f.fmt == F_I420 ? up + (size_t)cw * ch : nullptr;
        const uint32_t gh = (f.h + 1u) / 2u;
        for (uint32_t gy = 0; gy < gh; ++gy) {
            const uint32_t y0 = gy * 2u;
            const bool lower = y0 + 1u < f.h;
            uint8_t lY0 = 0, lY1 = 0, lU = 0, lV = 0;
            for (uint32_t x = 0; x < f.w; x += 32u) {
                const uint32_t l0 = std::min(16u, f.w - x);
                const uint32_t x1 = x + 16u;
                const uint32_t l1 = x1 < f.w ? std::min(16u, f.w - x1) : 0u;
                const uint8_t* row0 = yp + (size_t)y0 * f.w;
                const uint8_t* row1 = lower ? (yp + (size_t)(y0 + 1u) * f.w) : nullptr;
                if (l0 == 16u) { tags.push_back(expected_tag(row0 + x, 16, lY0, mask)); lY0 = row0[x + 15]; }
                if (l1 == 16u) { tags.push_back(expected_tag(row0 + x1, 16, lY0, mask)); lY0 = row0[x1 + 15]; }
                if (lower) {
                    if (l0 == 16u) { tags.push_back(expected_tag(row1 + x, 16, lY1, mask)); lY1 = row1[x + 15]; }
                    if (l1 == 16u) { tags.push_back(expected_tag(row1 + x1, 16, lY1, mask)); lY1 = row1[x1 + 15]; }
                }
                const uint32_t cx = x / 2u;
                if (cx < cw) {
                    const uint32_t lc = std::min(16u, cw - cx);
                    if (lc == 16u) {
                        uint8_t ub[16], vb[16];
                        const uint8_t* urow = f.fmt == F_I420 ? (up + (size_t)gy * cw) : (up + (size_t)gy * cw * 2u);
                        const uint8_t* vrow = f.fmt == F_I420 ? (vp + (size_t)gy * cw) : nullptr;
                        if (f.fmt == F_I420) {
                            std::memcpy(ub, urow + cx, 16); std::memcpy(vb, vrow + cx, 16);
                        } else {
                            for (int i = 0; i < 16; ++i) { ub[i] = urow[(cx + i) * 2]; vb[i] = urow[(cx + i) * 2 + 1]; }
                        }
                        tags.push_back(expected_tag(ub, 16, lU, mask)); lU = ub[15];
                        tags.push_back(expected_tag(vb, 16, lV, mask)); lV = vb[15];
                    }
                }
            }
        }
    }
    return tags;
}

struct TagStats {
    uint64_t full = 0, run = 0, t2 = 0, t3 = 0, t4 = 0, t5 = 0, t6 = 0, raw = 0;
    uint64_t tail_blocks = 0, tail_samples = 0;
};

struct Scanner {
    const uint8_t* p;
    const uint8_t* end;
    uint32_t total_expected = 0;
    std::vector<uint8_t> tags;
    TagStats st;
    bool ok = true;
    std::string err;

    bool start(const std::vector<uint8_t>& s, int fmt, int policy) {
        if (s.size() < 32) { ok = false; err = "short"; return false; }
        const uint32_t want_m = fmt == F_RGB24 ? 0u : 1u;
        const uint32_t want_s = fmt == F_RGB24 ? 0u : 2u;
        if (s[5] != want_m || s[6] != want_s || s[7] != 0u) { ok = false; err = "model/sampling/alpha"; return false; }
        total_expected = (uint32_t)s[24] | ((uint32_t)s[25] << 8) | ((uint32_t)s[26] << 16) | ((uint32_t)s[27] << 24);
        if (qn::detail::rd32(s.data() + 16) != qn::stream_flags(qn::policy_mask(policy))) { ok = false; err = "flags"; return false; }
        p = s.data() + 32; end = s.data() + s.size();
        return true;
    }
    void blk(uint32_t len) {
        if (!ok) return;
        if (len < 16u) {
            if (p + len > end) { ok = false; err = "tail truncated"; return; }
            p += len; st.tail_blocks++; st.tail_samples += len; return;
        }
        if (p >= end) { ok = false; err = "tag truncated"; return; }
        const uint8_t tag = *p++; st.full++;
        tags.push_back(tag);
        if (tag == 0x00u) { st.run++; return; }
        if (tag == 0x01u) { st.t2++; if (end - p < 4) { ok = false; err = "t2"; return; } p += 4; return; }
        if (tag == 0x02u) { st.t4++; if (end - p < 8) { ok = false; err = "t4"; return; } p += 8; return; }
        if (tag == 0x03u) { st.raw++; if (end - p < 16) { ok = false; err = "raw"; return; } p += 16; return; }
        if (tag == 0x06u) { st.t3++; if (end - p < 6) { ok = false; err = "t3"; return; } p += 6; return; }
        if (tag == 0x07u) { st.t5++; if (end - p < 10) { ok = false; err = "t5"; return; } p += 10; return; }
        if (tag == 0x08u) { st.t6++; if (end - p < 12) { ok = false; err = "t6"; return; } p += 12; return; }
        ok = false; err = "unexpected tag";
    }
    bool finish() {
        if (!ok) return false;
        if (p != end) { ok = false; err = "trailing"; return false; }
        if ((uint64_t)total_expected != st.full) { ok = false; err = "total_tags"; return false; }
        return true;
    }
};

bool scan_stream(const std::vector<uint8_t>& s, uint32_t W, uint32_t H, int fmt, int policy,
                 TagStats& st, std::vector<uint8_t>* tags = nullptr) {
    Scanner sc;
    if (!sc.start(s, fmt, policy)) return false;
    if (fmt == F_RGB24) {
        for (uint32_t y = 0; y < H && sc.ok; ++y)
            for (uint32_t x = 0; x < W && sc.ok; x += 16u)
                for (int c = 0; c < 3 && sc.ok; ++c) sc.blk(std::min(16u, W - x));
    } else {
        const uint32_t cw = (W + 1u) / 2u;
        const uint32_t gh = (H + 1u) / 2u;
        for (uint32_t gy = 0; gy < gh && sc.ok; ++gy) {
            const uint32_t y0 = gy * 2u;
            const bool lower = y0 + 1u < H;
            for (uint32_t x = 0; x < W && sc.ok; x += 32u) {
                const uint32_t l0 = std::min(16u, W - x);
                const uint32_t x1 = x + 16u;
                const uint32_t l1 = x1 < W ? std::min(16u, W - x1) : 0u;
                sc.blk(l0); if (l1) sc.blk(l1);
                if (lower) { sc.blk(l0); if (l1) sc.blk(l1); }
                const uint32_t cx = x / 2u;
                if (cx < cw) {
                    const uint32_t lc = std::min(16u, cw - cx);
                    sc.blk(lc); sc.blk(lc);
                }
            }
        }
    }
    if (!sc.finish()) {
        if (g_fail < 8) std::printf("  [scan] policy=%s err=%s\n", qn::policy_name(policy), sc.err.c_str());
        return false;
    }
    st = sc.st;
    if (tags) *tags = sc.tags;
    return true;
}

// Encode with sentinel guarding and full header/tag checks.
std::vector<uint8_t> encode_checked(const Frame& f, int policy, const std::string& label) {
    const size_t bound = qn::encode_bound(f.fmt, f.w, f.h);
    check(bound == 32u + f.raw.size() + qn::expected_full_tags(f.fmt, f.w, f.h), "bound formula " + label);
    std::vector<uint8_t> out(bound, 0xA5u);
    size_t n = 0;
    const int e = qn::encode_frame(f.fmt, f.raw.data(), f.w, f.h, out.data(), out.size(), &n, policy);
    check(e == qn::DEC_OK, "encode status " + label + " " + qn::status_name(e));
    check(n >= 32u && n <= bound, "encode size " + label + " n=" + std::to_string(n));
    bool tail_clean = true;
    for (size_t i = n; i < bound; ++i) if (out[i] != 0xA5u) { tail_clean = false; break; }
    check(tail_clean, "bytes after stream untouched " + label);
    if (n < 32u) return std::vector<uint8_t>();
    out.resize(n);
    check(std::memcmp(out.data(), "QNXT", 4) == 0
          && out[4] == 1u && out[7] == 0u
          && out[5] == (f.fmt == F_RGB24 ? 0u : 1u)
          && out[6] == (f.fmt == F_RGB24 ? 0u : 2u),
          "header id " + label);
    const uint32_t want_tags = (uint32_t)qn::expected_full_tags(f.fmt, f.w, f.h);
    check(qn::detail::rd32(out.data() + 24) == want_tags, "precomputed total_tags " + label);
    check(qn::detail::rd32(out.data() + 8) == f.w && qn::detail::rd32(out.data() + 12) == f.h, "header dims " + label);
    check(qn::detail::rd32(out.data() + 16) == qn::stream_flags(qn::policy_mask(policy)), "header flags " + label);
    bool zero_res = true;
    for (int k = 20; k < 24; ++k) if (out[k] != 0u) zero_res = false;
    for (int k = 28; k < 32; ++k) if (out[k] != 0u) zero_res = false;
    check(zero_res, "header reserved " + label);
    return out;
}

void verify_frame(const Frame& f, const std::string& tag, bool heavy) {
    for (int p = 0; p < qn::POLICY_COUNT; ++p) {
        const std::string label = tag + "/" + fmt_name(f.fmt) + "/" + qn::policy_name(p);
        const std::vector<uint8_t> s = encode_checked(f, p, label);
        if (s.empty()) continue;
        TagStats st;
        std::vector<uint8_t> tags;
        const bool scan_ok = scan_stream(s, f.w, f.h, f.fmt, p, st, &tags);
        check(scan_ok, "scan " + label);
        const std::vector<uint8_t> exp = expected_tags(f, p);
        check(tags == exp, "canonical tags " + label);
        check(st.full == qn::expected_full_tags(f.fmt, f.w, f.h) && st.full == st.run + st.t2 + st.t3 + st.t4 + st.t5 + st.t6 + st.raw,
              "tag count identity " + label);
        const int mask = qn::policy_mask(p);
        if (!(mask & 0x02)) check(st.t3 == 0, "T3 absent " + label);
        if (!(mask & 0x08)) check(st.t5 == 0, "T5 absent " + label);
        if (!(mask & 0x10)) check(st.t6 == 0, "T6 absent " + label);
        std::vector<uint8_t> dec_s(f.raw.size(), 0xCCu), dec_v(f.raw.size(), 0xCCu);
        const int es = qn::decode_frame(f.fmt, s.data(), s.size(), dec_s.data(), dec_s.size(), f.w, f.h, qn::UNPACK_SCALAR, p);
        const int ev = qn::decode_frame(f.fmt, s.data(), s.size(), dec_v.data(), dec_v.size(), f.w, f.h, qn::UNPACK_SIMD, p);
        check(es == qn::DEC_OK && dec_s == f.raw, "scalar decode " + label + " " + qn::status_name(es));
        check(ev == qn::DEC_OK && dec_v == f.raw, "simd decode " + label + " " + qn::status_name(ev));
        check(dec_s == dec_v, "scalar==simd " + label);
        if (!heavy) {
            std::vector<uint8_t> small(f.raw.size() > 0 ? f.raw.size() - 1u : 0u, 0u);
            const int ec = qn::decode_frame(f.fmt, s.data(), s.size(), small.data(), small.size(), f.w, f.h, qn::UNPACK_SIMD, p);
            check(ec == qn::DEC_ERR_CAPACITY, "decode capacity " + label + " " + qn::status_name(ec));
            const size_t bound = qn::encode_bound(f.fmt, f.w, f.h);
            std::vector<uint8_t> tmp(bound, 0u);
            size_t nn = 0;
            const int ee = qn::encode_frame(f.fmt, f.raw.data(), f.w, f.h, tmp.data(), bound - 1u, &nn, p);
            check(ee == qn::DEC_ERR_CAPACITY, "encode capacity " + label + " " + qn::status_name(ee));
            const int eok = qn::encode_frame(f.fmt, f.raw.data(), f.w, f.h, tmp.data(), bound, &nn, p);
            check(eok == qn::DEC_OK && nn == s.size() && std::memcmp(tmp.data(), s.data(), s.size()) == 0, "re-encode deterministic " + label);
            for (int q = 0; q < qn::POLICY_COUNT; ++q) {
                if (q == p) continue;
                std::vector<uint8_t> d2(f.raw.size(), 0xCCu);
                const int ex = qn::decode_frame(f.fmt, s.data(), s.size(), d2.data(), d2.size(), f.w, f.h, qn::UNPACK_SIMD, q);
                check(ex == qn::DEC_ERR_FORMAT, "cross-policy format reject " + label + " as " + qn::policy_name(q));
            }
        }
    }
}

bool load_real_file(const std::string& path, int fmt, Frame& f) {
    const uint32_t w = 3840u, h = 2400u;
    std::FILE* fp = std::fopen(path.c_str(), "rb");
    if (!fp) return false;
    f.w = w; f.h = h; f.fmt = fmt;
    f.raw.assign(frame_size(fmt, w, h), 0u);
    const size_t got = std::fread(f.raw.data(), 1, f.raw.size(), fp);
    std::fclose(fp);
    return got == f.raw.size();
}

// Build a 16x1 RGB24 frame whose three channel blocks start with the given
// residual (from left=0) and then hold steady.
Frame crafted_residual_frame(int residual) {
    Frame f; f.w = 16; f.h = 1; f.fmt = F_RGB24;
    f.raw.assign(48, 0);
    const uint8_t v = (uint8_t)(int8_t)residual;
    for (int i = 0; i < 16; ++i) { f.raw[3 * i + 0] = v; f.raw[3 * i + 1] = v; f.raw[3 * i + 2] = v; }
    return f;
}

std::vector<uint8_t> i420_to_nv12(const std::vector<uint8_t>& in, uint32_t W, uint32_t H) {
    const uint32_t cw = (W + 1u) / 2u, ch = (H + 1u) / 2u;
    const size_t ys = (size_t)W * H, cs = (size_t)cw * ch;
    std::vector<uint8_t> out(ys + 2u * cs);
    std::memcpy(out.data(), in.data(), ys);
    const uint8_t* u = in.data() + ys;
    const uint8_t* v = u + cs;
    for (size_t i = 0; i < cs; ++i) { out[ys + 2u * i] = u[i]; out[ys + 2u * i + 1u] = v[i]; }
    return out;
}
std::vector<uint8_t> nv12_to_i420(const std::vector<uint8_t>& in, uint32_t W, uint32_t H) {
    const uint32_t cw = (W + 1u) / 2u, ch = (H + 1u) / 2u;
    const size_t ys = (size_t)W * H, cs = (size_t)cw * ch;
    std::vector<uint8_t> out(ys + 2u * cs);
    std::memcpy(out.data(), in.data(), ys);
    uint8_t* u = out.data() + ys;
    uint8_t* v = u + cs;
    for (size_t i = 0; i < cs; ++i) { u[i] = in[ys + 2u * i]; v[i] = in[ys + 2u * i + 1u]; }
    return out;
}

std::vector<uint8_t> generated_planar_frame(const std::string& name, int fmt, uint32_t dim) {
    const std::vector<qoypp_bench::image_spec> specs = qoypp_bench::image_specs();
    for (size_t i = 0; i < specs.size(); ++i) {
        if (specs[i].id != name) continue;
        const qoypp_bench::planar_image p = qoypp_bench::generate_planar(specs[i], dim, dim);
        const qoypp_bench::layout_image li = qoypp_bench::make_layout_image(
            p, fmt == F_I420 ? qoypp_bench::layout_kind::yuv420p : qoypp_bench::layout_kind::nv12);
        std::vector<uint8_t> raw;
        raw.insert(raw.end(), li.y.begin(), li.y.end());
        if (fmt == F_I420) { raw.insert(raw.end(), li.u.begin(), li.u.end()); raw.insert(raw.end(), li.v.begin(), li.v.end()); }
        else raw.insert(raw.end(), li.uv.begin(), li.uv.end());
        return raw;
    }
    return std::vector<uint8_t>();
}

} // namespace

int main() {
    // 0) SIMD expand kernels vs the scalar bit reader (random payloads).
#if QNL_HAVE_SSE2
    {
        uint32_t rng = 0x1234567u;
        auto next = [&]() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; };
        for (int b = 2; b <= 6; ++b) {
            int bad = 0;
            for (int iter = 0; iter < 3000; ++iter) {
                alignas(16) uint8_t payload[16] = {0};
                for (int i = 0; i < 2 * b; ++i) payload[i] = (uint8_t)next();
                alignas(16) uint8_t ref[16], got[16];
                if (b == 2) { qn::detail::unpack_scalar_residuals<2>(payload, ref); _mm_store_si128(reinterpret_cast<__m128i*>(got), qn::detail::simd::expand2<0x1F>(payload)); }
                if (b == 3) { qn::detail::unpack_scalar_residuals<3>(payload, ref); _mm_store_si128(reinterpret_cast<__m128i*>(got), qn::detail::simd::expand3<0x1F>(payload)); }
                if (b == 4) { qn::detail::unpack_scalar_residuals<4>(payload, ref); _mm_store_si128(reinterpret_cast<__m128i*>(got), qn::detail::simd::expand4(payload)); }
                if (b == 5) { qn::detail::unpack_scalar_residuals<5>(payload, ref); _mm_store_si128(reinterpret_cast<__m128i*>(got), qn::detail::simd::expand5<0x1F>(payload)); }
                if (b == 6) { qn::detail::unpack_scalar_residuals<6>(payload, ref); _mm_store_si128(reinterpret_cast<__m128i*>(got), qn::detail::simd::expand6<0x1F>(payload)); }
                if (std::memcmp(ref, got, 16) != 0) bad++;
            }
            check(bad == 0, "expand kernel b=" + std::to_string(b) + " bad=" + std::to_string(bad));
            std::printf("[kernel] b=%d bad=%d\n", b, bad);
        }
    }
#endif

    // 1) Size / format / pattern matrix: odd dimensions, short tails, empty
    //    tails, 1-sample frames and 280x175 real-size odd frames.
    const uint32_t sizes[][2] = {
        {1, 1}, {1, 2}, {2, 1}, {2, 2}, {3, 2}, {15, 1}, {16, 1}, {17, 1},
        {31, 2}, {31, 3}, {32, 2}, {33, 2}, {33, 3}, {37, 19}, {47, 3}, {48, 3},
        {63, 5}, {64, 64}, {65, 65}, {280, 175}
    };
    for (int fmt = 0; fmt < 3; ++fmt) {
        for (std::size_t si = 0; si < sizeof(sizes) / sizeof(sizes[0]); ++si) {
            Frame f; f.w = sizes[si][0]; f.h = sizes[si][1]; f.fmt = fmt;
            for (int pat = 1; pat <= 3; ++pat) {
                fill_frame(f, pat);
                verify_frame(f, std::to_string(f.w) + "x" + std::to_string(f.h) + "/pat" + std::to_string(pat), false);
            }
        }
        std::printf("[matrix] %s done (checks %d fail %d)\n", fmt_name(fmt), g_checks, g_fail);
        std::fflush(stdout);
    }

    // 2) Crafted tier-boundary residuals, per policy.
    {
        const int pos[] = {1, 2, 4, 8, 16, 32, 33};
        const int neg[] = {-1, -2, -4, -8, -16, -32, -33, -128};
        for (int p = 0; p < qn::POLICY_COUNT; ++p) {
            const int mask = qn::policy_mask(p);
            for (int k = 0; k < 7; ++k) {
                Frame f = crafted_residual_frame(pos[k]);
                const std::vector<uint8_t> s = encode_checked(f, p, "crafted+" + std::to_string(pos[k]) + "/" + qn::policy_name(p));
                TagStats st; std::vector<uint8_t> tags;
                const bool ok = scan_stream(s, f.w, f.h, f.fmt, p, st, &tags);
                const uint8_t want = expected_tag(f.raw.data(), 16, 0, mask);
                check(ok && tags.size() == 3 && tags[0] == want && tags[1] == want && tags[2] == want,
                      "crafted tag +" + std::to_string(pos[k]) + " " + qn::policy_name(p));
                std::vector<uint8_t> dec(48, 0xCCu);
                const int e = qn::decode_frame(f.fmt, s.data(), s.size(), dec.data(), dec.size(), f.w, f.h, qn::UNPACK_SIMD, p);
                check(e == qn::DEC_OK && dec == f.raw, "crafted decode +" + std::to_string(pos[k]) + " " + qn::policy_name(p));
            }
            for (int k = 0; k < 8; ++k) {
                Frame f = crafted_residual_frame(neg[k]);
                const std::vector<uint8_t> s = encode_checked(f, p, "crafted-" + std::to_string(neg[k]) + "/" + qn::policy_name(p));
                TagStats st; std::vector<uint8_t> tags;
                const bool ok = scan_stream(s, f.w, f.h, f.fmt, p, st, &tags);
                const uint8_t want = (neg[k] == -128) ? qn::TAG_RAW : expected_tag(f.raw.data(), 16, 0, mask);
                check(ok && tags.size() == 3 && tags[0] == want && tags[1] == want && tags[2] == want,
                      "crafted tag " + std::to_string(neg[k]) + " " + qn::policy_name(p));
                std::vector<uint8_t> dec(48, 0xCCu);
                const int e = qn::decode_frame(f.fmt, s.data(), s.size(), dec.data(), dec.size(), f.w, f.h, qn::UNPACK_SCALAR, p);
                check(e == qn::DEC_OK && dec == f.raw, "crafted decode " + std::to_string(neg[k]) + " " + qn::policy_name(p));
            }
        }
        std::printf("[crafted] done (checks %d fail %d)\n", g_checks, g_fail);
    }

    // 3) Disabled-tier tag rejection: a full stream of a crafted T3/T5/T6 block
    //    relabelled as a narrower policy must fail in every narrower decoder.
    {
        const int resids[] = {2, 8, 16};
        for (int ri = 0; ri < 3; ++ri) {
            Frame f = crafted_residual_frame(resids[ri]);
            const std::vector<uint8_t> full = encode_checked(f, qn::POLICY_FULL, "disabled-tag full" + std::to_string(resids[ri]));
            for (int p = 0; p < qn::POLICY_COUNT - 1; ++p) {
                std::vector<uint8_t> b = full;
                b[16] = (uint8_t)(qn::stream_flags(qn::policy_mask(p)) & 0xFFu);
                b[17] = (uint8_t)((qn::stream_flags(qn::policy_mask(p)) >> 8) & 0xFFu);
                b[18] = (uint8_t)((qn::stream_flags(qn::policy_mask(p)) >> 16) & 0xFFu);
                b[19] = (uint8_t)((qn::stream_flags(qn::policy_mask(p)) >> 24) & 0xFFu);
                std::vector<uint8_t> dec(f.raw.size(), 0xCCu);
                const int e = qn::decode_frame(f.fmt, b.data(), b.size(), dec.data(), dec.size(), f.w, f.h, qn::UNPACK_SIMD, p);
                const int mask = qn::policy_mask(p);
                const int need = resids[ri] == 2 ? 3 : (resids[ri] == 8 ? 5 : 6);
                const bool allowed = (need >= 2 && need <= 6) ? ((mask & (1 << (need - 2))) != 0) : false;
                if (!allowed) check(e != qn::DEC_OK, "disabled tag rejected " + std::to_string(resids[ri]) + " in " + qn::policy_name(p));
                else check(e == qn::DEC_OK, "enabled tag accepted " + std::to_string(resids[ri]) + " in " + qn::policy_name(p));
            }
        }
    }

    // 4) Generated 1024^2 YUV fixtures (photo/ui/gradient/noise), I420 + NV12.
    {
        const char* names[4] = {"photo", "ui", "gradient", "noise"};
        for (int ci = 0; ci < 4; ++ci) {
            for (int fi = F_I420; fi <= F_NV12; ++fi) {
                Frame f; f.w = 1024; f.h = 1024; f.fmt = fi;
                f.raw = generated_planar_frame(names[ci], fi, 1024u);
                if (f.raw.size() != frame_size(fi, 1024, 1024)) { std::fprintf(stderr, "fixture size\n"); return 2; }
                verify_frame(f, std::string("generated-") + names[ci] + "-1024", true);
                if (std::string(names[ci]) == "photo") {
                    const uint64_t want[5] = {934312ull, 878658ull, 908650ull, 852996ull, 852996ull};
                    for (int p = 0; p < 5; ++p) {
                        const std::vector<uint8_t> s = encode_checked(f, p, "photo-size" + std::to_string(p));
                        check(s.size() == want[p], std::string("photo size ") + qn::policy_name(p) + " got=" + std::to_string(s.size()) + " want=" + std::to_string(want[p]));
                    }
                }
                if (std::string(names[ci]) == "ui") {
                    TagStats st; const std::vector<uint8_t> s = encode_checked(f, qn::POLICY_FULL, "ui-full");
                    scan_stream(s, f.w, f.h, f.fmt, qn::POLICY_FULL, st);
                    check(s.size() == 286084ull && st.run == 83210ull && st.t2 == 576ull && st.t3 == 1989ull && st.t4 == 1723ull && st.t5 == 2061ull && st.t6 == 201ull && st.raw == 8544ull, "ui full E2b stats");
                }
                std::printf("[generated] %s/%s verified (checks %d fail %d)\n", names[ci], fmt_name(fi), g_checks, g_fail);
                std::fflush(stdout);
            }
        }
    }

    // 5) Real win_img28 (3840x2400) I420 / NV12, all policies.
    {
        const uint64_t want[5] = {6288156ull, 5762814ull, 6057162ull, 5531820ull, 5419392ull};
        for (int fi = F_I420; fi <= F_NV12; ++fi) {
            Frame f;
            const std::string path = std::string("bin/qoi-next-research/data/real/win_img28_") + fmt_name(fi) + ".raw";
            if (!load_real_file(path, fi, f)) { std::printf("[real] SKIP %s\n", path.c_str()); continue; }
            verify_frame(f, "real-win_img28", true);
            for (int p = 0; p < 5; ++p) {
                const std::vector<uint8_t> s = encode_checked(f, p, "real-size" + std::to_string(p));
                check(s.size() == want[p], std::string("win_img28 size ") + qn::policy_name(p) + " got=" + std::to_string(s.size()) + " want=" + std::to_string(want[p]));
            }
            std::printf("[real] win_img28/%s verified (checks %d fail %d)\n", fmt_name(fi), g_checks, g_fail);
            std::fflush(stdout);
        }
    }

    // 6) NV12 <-> I420 layout conversion: converted input encodes to the same
    //    bytes, and decoded outputs convert back to the other layout.
    {
        const uint32_t csizes[][2] = {{1, 1}, {2, 2}, {16, 1}, {17, 1}, {31, 3}, {33, 3}, {37, 19}, {64, 64}, {280, 175}};
        for (std::size_t si = 0; si < sizeof(csizes) / sizeof(csizes[0]); ++si) {
            Frame fi; fi.w = csizes[si][0]; fi.h = csizes[si][1]; fi.fmt = F_I420;
            fill_frame(fi, 2);
            Frame fn; fn.w = fi.w; fn.h = fi.h; fn.fmt = F_NV12;
            fn.raw = i420_to_nv12(fi.raw, fi.w, fi.h);
            const std::vector<uint8_t> back = nv12_to_i420(fn.raw, fn.w, fn.h);
            check(back == fi.raw, "i420->nv12->i420 " + std::to_string(fi.w) + "x" + std::to_string(fi.h));
            for (int p = 0; p < qn::POLICY_COUNT; ++p) {
                const std::vector<uint8_t> si_s = encode_checked(fi, p, "conv-i420");
                const std::vector<uint8_t> sn_s = encode_checked(fn, p, "conv-nv12");
                check(si_s == sn_s, "layout-identical stream " + std::to_string(fi.w) + "x" + std::to_string(fi.h) + "/" + qn::policy_name(p));
                std::vector<uint8_t> di(fi.raw.size(), 0xCCu), dn(fn.raw.size(), 0xCCu);
                const int ei = qn::decode_frame(F_I420, si_s.data(), si_s.size(), di.data(), di.size(), fi.w, fi.h, qn::UNPACK_SIMD, p);
                const int en = qn::decode_frame(F_NV12, sn_s.data(), sn_s.size(), dn.data(), dn.size(), fn.w, fn.h, qn::UNPACK_SIMD, p);
                check(ei == qn::DEC_OK && di == fi.raw, std::string("decode i420 from layout pair ") + qn::policy_name(p));
                check(en == qn::DEC_OK && dn == fn.raw, std::string("decode nv12 from layout pair ") + qn::policy_name(p));
                check(i420_to_nv12(di, fi.w, fi.h) == dn && nv12_to_i420(dn, fn.w, fn.h) == di, std::string("decoded layout conversion ") + qn::policy_name(p));
            }
        }
        std::printf("[layout] conversion done (checks %d fail %d)\n", g_checks, g_fail);
    }

    // 7) Error paths on a 64x64 NV12 full-tier stream.
    {
        Frame f; f.w = 64; f.h = 64; f.fmt = F_NV12; fill_frame(f, 2);
        const std::vector<uint8_t> good = encode_checked(f, qn::POLICY_FULL, "errors-good");
        std::vector<uint8_t> dec(f.raw.size(), 0xCCu);
        auto expect = [&](const std::vector<uint8_t>& bad, int policy, int want, const std::string& what) {
            const int e = qn::decode_frame(f.fmt, bad.data(), bad.size(), dec.data(), dec.size(), f.w, f.h, qn::UNPACK_SIMD, policy);
            check(e == want, "error " + what + " got=" + qn::status_name(e));
        };
        check(qn::decode_frame(f.fmt, good.data(), good.size(), dec.data(), dec.size(), f.w, f.h, qn::UNPACK_SIMD, qn::POLICY_FULL) == qn::DEC_OK, "error baseline good stream");
        { std::vector<uint8_t> b = good; b[0] ^= 1; expect(b, qn::POLICY_FULL, qn::DEC_ERR_MAGIC, "magic"); }
        { std::vector<uint8_t> b = good; b[4] = 2; expect(b, qn::POLICY_FULL, qn::DEC_ERR_VERSION, "version"); }
        { std::vector<uint8_t> b = good; b[7] = 1; expect(b, qn::POLICY_FULL, qn::DEC_ERR_FORMAT, "alpha nonzero"); }
        { std::vector<uint8_t> b = good; b[16] &= (uint8_t)~0x04u; expect(b, qn::POLICY_FULL, qn::DEC_ERR_FORMAT, "no diff2 flag"); }
        { std::vector<uint8_t> b = good; b[17] ^= 0x80u; expect(b, qn::POLICY_FULL, qn::DEC_ERR_FORMAT, "changed policy mask"); }
        { std::vector<uint8_t> b = good; b[16] |= 0x01u; expect(b, qn::POLICY_FULL, qn::DEC_ERR_FORMAT, "extra dict flag"); }
        { std::vector<uint8_t> b = good; b[20] = 1; expect(b, qn::POLICY_FULL, qn::DEC_ERR_CORRUPT, "reserved20"); }
        { std::vector<uint8_t> b = good; b[28] = 1; expect(b, qn::POLICY_FULL, qn::DEC_ERR_CORRUPT, "reserved28"); }
        { std::vector<uint8_t> b = good; b[24] ^= 1; expect(b, qn::POLICY_FULL, qn::DEC_ERR_CORRUPT, "total_tags"); }
        { std::vector<uint8_t> b = good; b[8] ^= 1; expect(b, qn::POLICY_FULL, qn::DEC_ERR_DIMENSION, "header width"); }
        { std::vector<uint8_t> b = good; b.pop_back(); expect(b, qn::POLICY_FULL, qn::DEC_ERR_TRUNCATED, "truncated"); }
        { std::vector<uint8_t> b = good; b.push_back(0); expect(b, qn::POLICY_FULL, qn::DEC_ERR_TRAILING, "trailing"); }
        { std::vector<uint8_t> b = good; b[32] = 0x04; expect(b, qn::POLICY_FULL, qn::DEC_ERR_CORRUPT, "tag 0x04"); }
        { std::vector<uint8_t> b = good; b[32] = 0x05; expect(b, qn::POLICY_FULL, qn::DEC_ERR_CORRUPT, "tag 0x05"); }
        { std::vector<uint8_t> b = good; b[32] = 0x09; expect(b, qn::POLICY_FULL, qn::DEC_ERR_CORRUPT, "tag 0x09"); }
        { std::vector<uint8_t> b = good; b[32] = 0x80; expect(b, qn::POLICY_FULL, qn::DEC_ERR_CORRUPT, "tag 0x80"); }
        { std::vector<uint8_t> b = good; b[32] = 0x40; expect(b, qn::POLICY_FULL, qn::DEC_ERR_CORRUPT, "index tag"); }
        {
            std::vector<uint8_t> b = good; b[32] = 0x03;
            b.resize(33 + 8);
            expect(b, qn::POLICY_FULL, qn::DEC_ERR_TRUNCATED, "raw truncated");
        }
        // Every strict prefix must be rejected by both unpackers.
        std::size_t bad_prefix = 0, prefix_cases = 0;
        for (int u = 0; u < 2; ++u) {
            for (std::size_t cut = 32; cut < good.size(); ++cut) {
                std::vector<uint8_t> dec2(f.raw.size(), 0xCCu);
                const int e = qn::decode_frame(f.fmt, good.data(), cut, dec2.data(), dec2.size(), f.w, f.h, u == 0 ? qn::UNPACK_SCALAR : qn::UNPACK_SIMD, qn::POLICY_FULL);
                prefix_cases++;
                if (e == qn::DEC_OK) bad_prefix++;
            }
        }
        check(bad_prefix == 0, "all strict prefixes rejected (" + std::to_string(bad_prefix) + " of " + std::to_string(prefix_cases) + " accepted)");
        std::vector<uint8_t> small(f.raw.size() - 1u, 0);
        check(qn::decode_frame(f.fmt, good.data(), good.size(), small.data(), small.size(), f.w, f.h, qn::UNPACK_SIMD, qn::POLICY_FULL) == qn::DEC_ERR_CAPACITY, "small output capacity");
        // NULL destination / zero dimension / unsupported policy.
        check(qn::decode_frame(f.fmt, good.data(), good.size(), nullptr, dec.size(), f.w, f.h, qn::UNPACK_SIMD, qn::POLICY_FULL) == qn::DEC_ERR_ARGUMENT, "null dst");
        check(qn::decode_frame(f.fmt, good.data(), good.size(), dec.data(), dec.size(), f.w, f.h, qn::UNPACK_SIMD, 99) == qn::DEC_ERR_UNSUPPORTED, "bad policy");
        check(qn::decode_frame(f.fmt, good.data(), good.size(), dec.data(), dec.size(), f.w, 0, qn::UNPACK_SIMD, qn::POLICY_FULL) == qn::DEC_ERR_DIMENSION, "zero height");
        std::printf("[errors] done (checks %d fail %d)\n", g_checks, g_fail);
    }

    std::printf("lean_codec_test: %d checks, %d failures\n", g_checks, g_fail);
    return g_fail == 0 ? 0 : 1;
}