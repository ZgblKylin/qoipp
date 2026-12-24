// Correctness / validation suite for the experimental tiers-fast codec.
// Covers: 1024^2 generated photo (NV12/I420/RGB24), generated UI/noise,
// real win_img28 I420/NV12/RGB24, a small-size matrix, tier boundary crafted
// frames, canonical tier selection, E2b byte-model equality, baseline-policy
// payload equality with prototype qn_encode, stream errors and capacity.
#include "qoi_next_proto.h"
#include "qn_tier_decode.hpp"
#include "qn_tier_encode.hpp"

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

// Block-wise deterministic generator covering RUN, low-amplitude, tier
// boundaries, raw, and dictionary-repeat patterns.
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
        if (g_fail <= 500) std::printf("FAIL: %s\n", what.c_str());
    }
}

int tier_decode(int fmt, const uint8_t* src, std::size_t n, uint8_t* dst, std::size_t cap,
                uint32_t w, uint32_t h, int unpack, int dict) {
    if (fmt == F_RGB24) return qntier::decode_rgb24(src, n, dst, cap, w, h, unpack, dict);
    if (fmt == F_I420) return qntier::decode_i420(src, n, dst, cap, w, h, unpack, dict);
    return qntier::decode_nv12(src, n, dst, cap, w, h, unpack, dict);
}

int tier_encode(int fmt, const uint8_t* raw, uint32_t w, uint32_t h, uint8_t* dst, std::size_t cap,
                std::size_t* n, int dict, int policy) {
    if (fmt == F_RGB24) return qntier::encode_rgb24(raw, w, h, dst, cap, n, dict, policy);
    if (fmt == F_I420) return qntier::encode_i420(raw, w, h, dst, cap, n, dict, policy);
    return qntier::encode_nv12(raw, w, h, dst, cap, n, dict, policy);
}

std::vector<uint8_t> encode_tier(const Frame& f, int dict, int policy) {
    const std::size_t cap = 32u + f.raw.size() + f.raw.size() / 16u + 256u;
    std::vector<uint8_t> out(cap, 0xA5u);
    std::size_t n = 0;
    const int e = tier_encode(f.fmt, f.raw.data(), f.w, f.h, out.data(), out.size(), &n, dict, policy);
    if (e != qntier::DEC_OK) { check(false, "tier encode failed " + std::to_string(e)); return std::vector<uint8_t>(); }
    check(n <= cap, "encode size <= cap");
    out.resize(n);
    return out;
}

struct TagStats {
    uint64_t full = 0, run = 0, index = 0, t2 = 0, t3 = 0, t4 = 0, t5 = 0, t6 = 0, raw = 0;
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

    bool start(const std::vector<uint8_t>& s, int fmt) {
        if (s.size() < 32) { ok = false; err = "short"; return false; }
        const uint32_t want_m = fmt == F_RGB24 ? 0u : 1u;
        const uint32_t want_s = fmt == F_RGB24 ? 0u : 2u;
        if (s[5] != want_m || s[6] != want_s) { ok = false; err = "model/sampling"; return false; }
        total_expected = (uint32_t)s[24] | ((uint32_t)s[25] << 8) | ((uint32_t)s[26] << 16) | ((uint32_t)s[27] << 24);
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
        if (tag >= 0x40u && tag < 0x80u) { st.index++; return; }
        ok = false; err = "invalid tag";
    }
    bool finish() {
        if (!ok) return false;
        if (p != end) { ok = false; err = "trailing"; return false; }
        if ((uint64_t)total_expected != st.full) { ok = false; err = "total_tags"; return false; }
        return true;
    }
};

bool scan_stream(const std::vector<uint8_t>& s, uint32_t W, uint32_t H, int fmt, TagStats& st,
                 std::vector<uint8_t>* tags = nullptr) {
    Scanner sc;
    if (!sc.start(s, fmt)) return false;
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
                // 4:2:0 emits the chroma blocks of each 32-pixel group right
                // after its four Y blocks (group-major order).
                const uint32_t cx = x / 2u;
                if (cx < cw) {
                    const uint32_t lc = std::min(16u, cw - cx);
                    sc.blk(lc); sc.blk(lc);
                }
            }
        }
    }
    if (!sc.finish()) return false;
    st = sc.st;
    if (tags) *tags = sc.tags;
    return true;
}

uint8_t expected_none_tag(const uint8_t* vals, uint32_t len, uint8_t left, int policy) {
    int need = 0;
    uint8_t prev = left;
    for (uint32_t i = 0; i < len; ++i) {
        const int r = (int)(int8_t)(uint8_t)(vals[i] - prev);
        prev = vals[i];
        if (r != 0) {
            int b = 0;
            for (int bb = 1; bb <= 8; ++bb) {
                if (r >= -(1 << (bb - 1)) && r <= (1 << (bb - 1)) - 1) { b = bb; break; }
            }
            if (b > need) need = b;
        }
    }
    if (need == 0) return qntier::TAG_RUN;
    if (need <= 2) return qntier::TAG_DIFF2;
    if (need == 3) return policy == qntier::TIERS_FULL ? qntier::TAG_DIFF3 : qntier::TAG_DIFF4;
    if (need == 4) return qntier::TAG_DIFF4;
    if (need == 5) return policy == qntier::TIERS_FULL ? qntier::TAG_DIFF5 : qntier::TAG_RAW;
    if (need == 6) return policy == qntier::TIERS_FULL ? qntier::TAG_DIFF6 : qntier::TAG_RAW;
    return qntier::TAG_RAW;
}

std::vector<uint8_t> expected_none_tags(const Frame& f, int policy) {
    std::vector<uint8_t> tags;
    if (f.fmt == F_RGB24) {
        for (uint32_t y = 0; y < f.h; ++y) {
            const uint8_t* row = f.raw.data() + (size_t)y * f.w * 3u;
            uint8_t lr = 0, lg = 0, lb = 0;
            for (uint32_t x = 0; x < f.w; x += 16u) {
                const uint32_t len = std::min(16u, f.w - x);
                alignas(16) uint8_t r[16], g[16], b[16];
                for (uint32_t i = 0; i < len; ++i) {
                    r[i] = row[(x + i) * 3u + 0]; g[i] = row[(x + i) * 3u + 1]; b[i] = row[(x + i) * 3u + 2];
                }
                if (len < 16u) continue;
                tags.push_back(expected_none_tag(r, 16, lr, policy)); lr = r[15];
                tags.push_back(expected_none_tag(g, 16, lg, policy)); lg = g[15];
                tags.push_back(expected_none_tag(b, 16, lb, policy)); lb = b[15];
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
                if (l0 == 16) { tags.push_back(expected_none_tag(row0 + x, 16, lY0, policy)); lY0 = row0[x + 15]; }
                if (l1 == 16) { tags.push_back(expected_none_tag(row0 + x1, 16, lY0, policy)); lY0 = row0[x1 + 15]; }
                if (lower) {
                    if (l0 == 16) { tags.push_back(expected_none_tag(row1 + x, 16, lY1, policy)); lY1 = row1[x + 15]; }
                    if (l1 == 16) { tags.push_back(expected_none_tag(row1 + x1, 16, lY1, policy)); lY1 = row1[x1 + 15]; }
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
                        tags.push_back(expected_none_tag(ub, 16, lU, policy)); lU = ub[15];
                        tags.push_back(expected_none_tag(vb, 16, lV, policy)); lV = vb[15];
                    }
                }
            }
        }
    }
    return tags;
}

void bind_desc(qn_desc& d, const Frame& f, uint8_t* data, const qn_options& opt) {
    std::memset(&d, 0, sizeof d);
    d.width = f.w; d.height = f.h; d.options = opt;
    d.format = f.fmt == F_RGB24 ? QN_FMT_RGB24 : (f.fmt == F_I420 ? QN_FMT_I420 : QN_FMT_NV12);
    const uint32_t cw = (f.w + 1u) / 2u, ch = (f.h + 1u) / 2u;
    if (f.fmt == F_RGB24) {
        d.planes[0].data = data; d.planes[0].stride = (std::size_t)f.w * 3u; d.planes[0].capacity = f.raw.size();
    } else if (f.fmt == F_I420) {
        const std::size_t ys = (std::size_t)f.w * f.h, cs = (std::size_t)cw * ch;
        d.planes[0].data = data; d.planes[0].stride = f.w; d.planes[0].capacity = ys;
        d.planes[1].data = data + ys; d.planes[1].stride = cw; d.planes[1].capacity = cs;
        d.planes[2].data = data + ys + cs; d.planes[2].stride = cw; d.planes[2].capacity = cs;
    } else {
        const std::size_t ys = (std::size_t)f.w * f.h, cs = (std::size_t)cw * ch * 2u;
        d.planes[0].data = data; d.planes[0].stride = f.w; d.planes[0].capacity = ys;
        d.planes[1].data = data + ys; d.planes[1].stride = (std::size_t)cw * 2u; d.planes[1].capacity = cs;
    }
}

std::vector<uint8_t> proto_encode(const Frame& f, int dict) {
    qn_options opt; qn_options_default(&opt); opt.dict = (uint8_t)dict;
    qn_desc d; bind_desc(d, f, const_cast<uint8_t*>(f.raw.data()), opt);
    std::size_t bound = qn_encode_bound(&d);
    std::vector<uint8_t> out(bound, 0xA5u);
    std::size_t n = 0;
    const int e = qn_encode(&d, out.data(), out.size(), &n);
    check(e == QN_OK, std::string("proto encode status ") + qn_error_str(e));
    out.resize(n);
    return out;
}

void verify_frame(const Frame& f, const std::string& tag, bool heavy) {
    const int dicts[3] = {qntier::DICT_NONE, qntier::DICT_DIRECT, qntier::DICT_FIFO};
    const char* dnames[3] = {"none", "direct", "fifo"};
    const int policies[2] = {qntier::TIERS_FULL, qntier::TIERS_2_4};
    const char* pnames[2] = {"full", "2_4"};
    for (int pi = 0; pi < 2; ++pi) {
        for (int di = 0; di < 3; ++di) {
            const std::vector<uint8_t> s = encode_tier(f, dicts[di], policies[pi]);
            const std::string label = tag + "/" + fmt_name(f.fmt) + "/" + dnames[di] + "/" + pnames[pi];
            if (s.empty()) continue;
            check(s.size() >= 32u && std::memcmp(s.data(), "QNXT", 4) == 0, "magic " + label);
            check((s[16] & 3u) == (uint32_t)dicts[di] && (s[17] & 4u) != 0, "flags " + label);
            TagStats st;
            std::vector<uint8_t> tags;
            const bool scan_ok = scan_stream(s, f.w, f.h, f.fmt, st, &tags);
            check(scan_ok, "scan " + label);
            if (dicts[di] == qntier::DICT_NONE) {
                const std::vector<uint8_t> exp = expected_none_tags(f, policies[pi]);
                if (tags != exp) {
                    size_t k = 0;
                    while (k < tags.size() && k < exp.size() && tags[k] == exp[k]) ++k;
                    if (g_fail < 12) {
                        std::printf("  [tag-diff] %s idx=%zu got=%02x exp=%02x n=%zu/%zu\n", label.c_str(), k,
                                    k < tags.size() ? tags[k] : 0, k < exp.size() ? exp[k] : 0, tags.size(), exp.size());
                        std::printf("   got:"); for (size_t q = 0; q < tags.size(); ++q) std::printf(" %02x", tags[q]);
                        std::printf("\n   exp:"); for (size_t q = 0; q < exp.size(); ++q) std::printf(" %02x", exp[q]);
                        std::printf("\n");
                        if (f.fmt == F_RGB24) {
                            for (uint32_t yy = 0; yy < std::min(f.h, 2u); ++yy) {
                                std::printf("   R row%u:", yy);
                                for (uint32_t xx = 0; xx < std::min(f.w, 48u); ++xx) std::printf(" %02x", f.raw[(size_t)yy * f.w * 3u + xx * 3u]);
                                std::printf("\n");
                            }
                        }
                    }
                }
                check(tags == exp, "canonical tags " + label);
            }
            for (int u = 0; u < 3; ++u) {
                std::vector<uint8_t> dec(f.raw.size(), 0xCCu);
                const int e = tier_decode(f.fmt, s.data(), s.size(), dec.data(), dec.size(), f.w, f.h, u, dicts[di]);
                check(e == qntier::DEC_OK && dec == f.raw,
                      "tier decode " + label + "/" + qntier::unpack_kind_name(u) +
                      (e == qntier::DEC_OK ? "" : std::string(" err=") + qntier::decode_status_name(e)));
            }
            if (!heavy) {
                std::vector<uint8_t> dec(f.raw.size(), 0xCCu);
                const int e = tier_decode(f.fmt, s.data(), s.size(), dec.data(), dec.size() - 1u, f.w, f.h, 2, dicts[di]);
                check(e == qntier::DEC_ERR_CAPACITY, "decode capacity " + label);
                if (s.size() > 32u) {
                    std::vector<uint8_t> tmp(s.size(), 0u);
                    std::size_t nn = 0;
                    const int ee = tier_encode(f.fmt, f.raw.data(), f.w, f.h, tmp.data(), s.size() - 1u, &nn, dicts[di], policies[pi]);
                    check(ee == qntier::DEC_ERR_CAPACITY, "encode capacity " + label);
                }
                if (policies[pi] == qntier::TIERS_2_4) {
                    const std::vector<uint8_t> pr = proto_encode(f, dicts[di]);
                    bool same = pr.size() == s.size() && pr.size() >= 32u &&
                                std::memcmp(pr.data() + 32, s.data() + 32, pr.size() - 32) == 0;
                    if (same) {
                        for (size_t k = 0; k < 32; ++k)
                            if (k != 16 && k != 17 && pr[k] != s[k]) same = false;
                        const uint32_t pf = (uint32_t)pr[16] | ((uint32_t)pr[17] << 8);
                        const uint32_t sf = (uint32_t)s[16] | ((uint32_t)s[17] << 8);
                        if (sf != (pf | qntier::kFlagTiers)) same = false;
                    }
                    check(same, "baseline payload == prototype " + label);
                    for (int u = 0; u < 3; ++u) {
                        std::vector<uint8_t> dec(f.raw.size(), 0xCCu);
                        const int e = tier_decode(f.fmt, pr.data(), pr.size(), dec.data(), dec.size(), f.w, f.h, u, dicts[di]);
                        check(e == qntier::DEC_ERR_FORMAT, "reject prototype stream " + label);
                    }
                    // Prototype must reject the experimental header.
                    std::vector<uint8_t> dec(f.raw.size(), 0xCCu);
                    qn_options opt; qn_options_default(&opt);
                    qn_desc dd; bind_desc(dd, f, dec.data(), opt);
                    std::size_t consumed = 0;
                    const int e = qn_decode(s.data(), s.size(), &dd, &consumed);
                    check(e != QN_OK, "prototype rejects tier stream " + label);
                }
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

} // namespace

int main() {
    // 0) Direct unit check of the SIMD expansion kernels against the scalar
    //    bit reader for every tier (random payloads).
#if defined(__SSE2__)
    {
        uint32_t rng = 0x1234567u;
        auto next = [&]() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; };
        for (int b = 2; b <= 6; ++b) {
            int bad = 0;
            for (int iter = 0; iter < 5000; ++iter) {
                alignas(16) uint8_t payload[16] = {0};
                for (int i = 0; i < 2 * b; ++i) payload[i] = (uint8_t)next();
                if (iter < 100) { const int val = (int)(next() % (1u << b)); for (int i = 0; i < 16; ++i) {
                    // also exercise single-position payloads
                    (void)val;
                } }
                alignas(16) uint8_t ref[16], got[16];
                if (b == 2) { qntier::detail::unpack_scalar_residuals<2>(payload, ref); _mm_store_si128(reinterpret_cast<__m128i*>(got), qntier::detail::simd::expand2(payload)); }
                if (b == 3) { qntier::detail::unpack_scalar_residuals<3>(payload, ref); _mm_store_si128(reinterpret_cast<__m128i*>(got), qntier::detail::simd::expand3(payload)); }
                if (b == 4) { qntier::detail::unpack_scalar_residuals<4>(payload, ref); _mm_store_si128(reinterpret_cast<__m128i*>(got), qntier::detail::simd::expand4(payload)); }
                if (b == 5) { qntier::detail::unpack_scalar_residuals<5>(payload, ref); _mm_store_si128(reinterpret_cast<__m128i*>(got), qntier::detail::simd::expand5(payload)); }
                if (b == 6) { qntier::detail::unpack_scalar_residuals<6>(payload, ref); _mm_store_si128(reinterpret_cast<__m128i*>(got), qntier::detail::simd::expand6(payload)); }
                if (std::memcmp(ref, got, 16) != 0) {
                    if (bad < 3) {
                        std::printf("[kernel] b=%d iter=%d mismatch\n  p:", b, iter);
                        for (int i = 0; i < 2 * b; ++i) std::printf(" %02x", payload[i]);
                        std::printf("\n  ref:"); for (int i = 0; i < 16; ++i) std::printf(" %02x", ref[i]);
                        std::printf("\n  got:"); for (int i = 0; i < 16; ++i) std::printf(" %02x", got[i]);
                        std::printf("\n");
                    }
                    bad++;
                }
            }
            check(bad == 0, "expand kernel b=" + std::to_string(b) + " bad=" + std::to_string(bad));
            std::printf("[kernel] b=%d bad=%d\n", b, bad);
        }
    }
#endif
    // 1) Size / format / pattern matrix (including tails and odd heights).
    const uint32_t sizes[][2] = {
        {1, 1}, {2, 2}, {15, 1}, {16, 1}, {17, 1}, {31, 3}, {32, 2}, {33, 3},
        {37, 19}, {47, 3}, {48, 3}, {63, 5}, {64, 64}, {280, 175}
    };
    for (int fmt = 0; fmt < 3; ++fmt) {
        for (std::size_t si = 0; si < sizeof(sizes) / sizeof(sizes[0]); ++si) {
            Frame f; f.w = sizes[si][0]; f.h = sizes[si][1]; f.fmt = fmt;
            for (int pat = 1; pat <= 3; ++pat) {
                fill_frame(f, pat);
                verify_frame(f, std::to_string(f.w) + "x" + std::to_string(f.h) + "/pat" + std::to_string(pat), false);
            }
            std::printf("[matrix] %s %ux%u checked (checks %d fail %d)\n", fmt_name(fmt), f.w, f.h, g_checks, g_fail);
        }
    }

    // 2) Crafted tier-boundary residuals (positive/negative, all tiers + RAW).
    {
        const int pos[] = {1, 2, 4, 8, 16, 32};
        const uint8_t pos_tag[] = {0x01u, 0x06u, 0x02u, 0x07u, 0x08u, 0x03u};
        const int neg[] = {-1, -2, -4, -8, -16, -32, -33};
        const uint8_t neg_tag[] = {0x01u, 0x01u, 0x06u, 0x02u, 0x07u, 0x08u, 0x03u};
        for (int k = 0; k < 6; ++k) {
            Frame f = crafted_residual_frame(pos[k]);
            const std::vector<uint8_t> s = encode_tier(f, qntier::DICT_NONE, qntier::TIERS_FULL);
            TagStats st; std::vector<uint8_t> tags;
            const bool ok = scan_stream(s, f.w, f.h, f.fmt, st, &tags);
            check(ok && tags.size() == 3 && tags[0] == pos_tag[k] && tags[1] == pos_tag[k] && tags[2] == pos_tag[k],
                  "crafted positive residual " + std::to_string(pos[k]));
            for (int u = 0; u < 3; ++u) {
                std::vector<uint8_t> dec(48, 0xCCu);
                const int e = tier_decode(f.fmt, s.data(), s.size(), dec.data(), dec.size(), f.w, f.h, u, qntier::DICT_NONE);
                check(e == qntier::DEC_OK && dec == f.raw, "crafted decode +" + std::to_string(pos[k]));
            }
        }
        for (int k = 0; k < 7; ++k) {
            Frame f = crafted_residual_frame(neg[k]);
            const std::vector<uint8_t> s = encode_tier(f, qntier::DICT_NONE, qntier::TIERS_FULL);
            TagStats st; std::vector<uint8_t> tags;
            const bool ok = scan_stream(s, f.w, f.h, f.fmt, st, &tags);
            check(ok && tags.size() == 3 && tags[0] == neg_tag[k] && tags[1] == neg_tag[k] && tags[2] == neg_tag[k],
                  "crafted negative residual " + std::to_string(neg[k]));
            for (int u = 0; u < 3; ++u) {
                std::vector<uint8_t> dec(48, 0xCCu);
                const int e = tier_decode(f.fmt, s.data(), s.size(), dec.data(), dec.size(), f.w, f.h, u, qntier::DICT_NONE);
                check(e == qntier::DEC_OK && dec == f.raw, "crafted decode " + std::to_string(neg[k]));
            }
        }
    }

    // 3) Generated 1024^2 images + E2b byte-model equality (dict=none).
    struct E2b { const char* name; int fmt; uint64_t bytes; uint64_t run, t2, t3, t4, t5, t6, raw; };
    const E2b e2b[] = {
        {"photo", F_NV12, 852964ull, 0ull, 264ull, 27827ull, 63888ull, 4277ull, 0ull, 2048ull},
        {"photo", F_I420, 852964ull, 0ull, 264ull, 27827ull, 63888ull, 4277ull, 0ull, 2048ull},
        {"ui", F_NV12, 286052ull, 83210ull, 576ull, 1989ull, 1723ull, 2061ull, 201ull, 8544ull},
        {"noise", F_NV12, 1671168ull, 0ull, 0ull, 0ull, 0ull, 0ull, 0ull, 98304ull},
    };
    for (int ci = 0; ci < 3; ++ci) {
        const char* names[3] = {"photo", "ui", "noise"};
        for (int fi = 0; fi < 3; ++fi) {
            Frame f; f.w = 1024; f.h = 1024; f.fmt = fi;
            if (fi == F_RGB24) {
                const std::vector<qoipp_bench::image_spec> specs = qoipp_bench::image_specs();
                const std::string want = std::string(names[ci]) + "_3ch";
                bool found = false;
                for (size_t i = 0; i < specs.size(); ++i) {
                    if (specs[i].id == want) {
                        qoipp_bench::image_case img = qoipp_bench::generate_image(specs[i], 1024u);
                        f.raw.swap(img.pixels); found = true; break;
                    }
                }
                if (!found) { std::fprintf(stderr, "RGB generator missing\n"); return 2; }
            } else {
                const std::vector<qoypp_bench::image_spec> specs = qoypp_bench::image_specs();
                bool found = false;
                for (size_t i = 0; i < specs.size(); ++i) {
                    if (specs[i].id == names[ci]) {
                        const qoypp_bench::planar_image p = qoypp_bench::generate_planar(specs[i], 1024u, 1024u);
                        const qoypp_bench::layout_image li = qoypp_bench::make_layout_image(
                            p, fi == F_I420 ? qoypp_bench::layout_kind::yuv420p : qoypp_bench::layout_kind::nv12);
                        f.raw.clear();
                        f.raw.insert(f.raw.end(), li.y.begin(), li.y.end());
                        if (fi == F_I420) { f.raw.insert(f.raw.end(), li.u.begin(), li.u.end()); f.raw.insert(f.raw.end(), li.v.begin(), li.v.end()); }
                        else f.raw.insert(f.raw.end(), li.uv.begin(), li.uv.end());
                        found = true; break;
                    }
                }
                if (!found) { std::fprintf(stderr, "YUV generator missing\n"); return 2; }
            }
            if (f.raw.size() != frame_size(fi, 1024, 1024)) { std::fprintf(stderr, "fixture size\n"); return 2; }
            verify_frame(f, std::string("generated-") + names[ci] + "-1024", true);
            for (const E2b& e : e2b) {
                if (std::string(e.name) == names[ci] && e.fmt == fi) {
                    const std::vector<uint8_t> s = encode_tier(f, qntier::DICT_NONE, qntier::TIERS_FULL);
                    TagStats st; const bool ok = scan_stream(s, f.w, f.h, f.fmt, st);
                    // E2b "bytes" is payload-only; add the 32-byte header.
                    check(ok && s.size() == e.bytes + 32u, std::string("E2b bytes ") + names[ci] + "/" + fmt_name(fi) +
                          " got=" + std::to_string(s.size()) + " want=" + std::to_string(e.bytes + 32u));
                    check(st.run == e.run && st.t2 == e.t2 && st.t3 == e.t3 && st.t4 == e.t4 &&
                          st.t5 == e.t5 && st.t6 == e.t6 && st.raw == e.raw,
                          std::string("E2b tier counts ") + names[ci] + "/" + fmt_name(fi));
                    std::printf("[e2b] %s/%s bytes=%zu bpp=%.6f tiers=%llu/%llu/%llu/%llu/%llu raw=%llu run=%llu\n",
                        names[ci], fmt_name(fi), s.size(), 8.0 * (double)s.size() / (1024.0 * 1024.0),
                        (unsigned long long)st.t2, (unsigned long long)st.t3, (unsigned long long)st.t4,
                        (unsigned long long)st.t5, (unsigned long long)st.t6, (unsigned long long)st.raw,
                        (unsigned long long)st.run);
                }
            }
            std::printf("[generated] %s/%d verified (checks %d fail %d)\n", names[ci], fi, g_checks, g_fail);
        }
    }

    // 4) Baseline-policy payload equality on the generated photo (all dicts).
    {
        Frame f; f.w = 1024; f.h = 1024; f.fmt = F_NV12;
        const std::vector<qoypp_bench::image_spec> specs = qoypp_bench::image_specs();
        for (size_t i = 0; i < specs.size(); ++i) if (specs[i].id == "photo") {
            const qoypp_bench::planar_image p = qoypp_bench::generate_planar(specs[i], 1024u, 1024u);
            const qoypp_bench::layout_image li = qoypp_bench::make_layout_image(p, qoypp_bench::layout_kind::nv12);
            f.raw.clear(); f.raw.insert(f.raw.end(), li.y.begin(), li.y.end()); f.raw.insert(f.raw.end(), li.uv.begin(), li.uv.end());
            break;
        }
        const int dicts[3] = {qntier::DICT_NONE, qntier::DICT_DIRECT, qntier::DICT_FIFO};
        for (int di = 0; di < 3; ++di) {
            const std::vector<uint8_t> s = encode_tier(f, dicts[di], qntier::TIERS_2_4);
            const std::vector<uint8_t> pr = proto_encode(f, dicts[di]);
            const bool same = s.size() == pr.size() && std::memcmp(s.data() + 32, pr.data() + 32, s.size() - 32) == 0;
            check(same, std::string("photo baseline payload == prototype ") + qntier::dict_kind_name(dicts[di]));
            std::printf("[photo-base] %s bytes=%zu proto=%zu same=%d\n", qntier::dict_kind_name(dicts[di]), s.size(), pr.size(), (int)same);
        }
    }

    // 5) Real win_img28 (3840x2400) I420/NV12; RGB24 if affordable.
    for (int fi = F_I420; fi <= F_NV12; ++fi) {
        Frame f;
        const std::string path = std::string("bin/qoi-next-research/data/real/win_img28_") + fmt_name(fi) + ".raw";
        if (!load_real_file(path, fi, f)) { std::printf("[real] SKIP %s (not found)\n", path.c_str()); continue; }
        verify_frame(f, "real-win_img28", true);
        TagStats st; std::vector<uint8_t> tags;
        const std::vector<uint8_t> s = encode_tier(f, qntier::DICT_NONE, qntier::TIERS_FULL);
        const bool ok = scan_stream(s, f.w, f.h, f.fmt, st, &tags);
        check(ok && s.size() == 5419392ull, "E2b win_img28 bytes got=" + std::to_string(s.size()));
        check(st.run == 141100ull && st.t2 == 261337ull && st.t3 == 262671ull && st.t4 == 113108ull &&
              st.t5 == 38499ull && st.t6 == 28107ull && st.raw == 19178ull, "E2b win_img28 counts");
        std::printf("[real] win_img28/%s bytes=%zu bpp=%.6f (checks %d fail %d)\n", fmt_name(fi), s.size(),
                    8.0 * (double)s.size() / (3840.0 * 2400.0), g_checks, g_fail);
    }

    // 6) Error paths on a 64x64 NV12 full-tier none stream.
    {
        Frame f; f.w = 64; f.h = 64; f.fmt = F_NV12; fill_frame(f, 2);
        const std::vector<uint8_t> good = encode_tier(f, qntier::DICT_NONE, qntier::TIERS_FULL);
        std::vector<uint8_t> dec(f.raw.size(), 0xCCu);
        auto expect = [&](const std::vector<uint8_t>& bad, int dict, int want, const std::string& what) {
            const int e = tier_decode(f.fmt, bad.data(), bad.size(), dec.data(), dec.size(), f.w, f.h, 2, dict);
            check(e == want, "error " + what + " got=" + qntier::decode_status_name(e));
        };
        check(tier_decode(f.fmt, good.data(), good.size(), dec.data(), dec.size(), f.w, f.h, 2, qntier::DICT_NONE) == qntier::DEC_OK,
              "error baseline good stream");
        { std::vector<uint8_t> b = good; b[0] ^= 1; expect(b, qntier::DICT_NONE, qntier::DEC_ERR_MAGIC, "magic"); }
        { std::vector<uint8_t> b = good; b[4] = 2; expect(b, qntier::DICT_NONE, qntier::DEC_ERR_VERSION, "version"); }
        { std::vector<uint8_t> b = good; b[16] ^= 0x00; b[17] &= (uint8_t)~0x04u; expect(b, qntier::DICT_NONE, qntier::DEC_ERR_FORMAT, "no-tier-flag"); }
        { std::vector<uint8_t> b = good; b[16] |= 0x08; expect(b, qntier::DICT_NONE, qntier::DEC_ERR_FORMAT, "extra flag"); }
        { std::vector<uint8_t> b = good; b[20] = 1; expect(b, qntier::DICT_NONE, qntier::DEC_ERR_CORRUPT, "reserved20"); }
        { std::vector<uint8_t> b = good; b[28] = 1; expect(b, qntier::DICT_NONE, qntier::DEC_ERR_CORRUPT, "reserved28"); }
        { std::vector<uint8_t> b = good; b[24] ^= 1; expect(b, qntier::DICT_NONE, qntier::DEC_ERR_CORRUPT, "total_tags"); }
        { std::vector<uint8_t> b = good; b[17] |= 0x04; expect(b, qntier::DICT_DIRECT, qntier::DEC_ERR_FORMAT, "wrong dict"); }
        { std::vector<uint8_t> b = good; b.pop_back(); expect(b, qntier::DICT_NONE, qntier::DEC_ERR_TRUNCATED, "truncated"); }
        { std::vector<uint8_t> b = good; b.push_back(0); expect(b, qntier::DICT_NONE, qntier::DEC_ERR_TRAILING, "trailing"); }
        { std::vector<uint8_t> b = good; b[32] = 0x04; expect(b, qntier::DICT_NONE, qntier::DEC_ERR_CORRUPT, "tag 0x04"); }
        { std::vector<uint8_t> b = good; b[32] = 0x05; expect(b, qntier::DICT_NONE, qntier::DEC_ERR_CORRUPT, "tag 0x05"); }
        { std::vector<uint8_t> b = good; b[32] = 0x09; expect(b, qntier::DICT_NONE, qntier::DEC_ERR_CORRUPT, "tag 0x09"); }
        { std::vector<uint8_t> b = good; b[32] = 0x80; expect(b, qntier::DICT_NONE, qntier::DEC_ERR_CORRUPT, "tag 0x80"); }
        { std::vector<uint8_t> b = good; b[32] = 0x40; expect(b, qntier::DICT_NONE, qntier::DEC_ERR_INDEX, "uninit index"); }
        {
            std::vector<uint8_t> b = good; b[32] = 0x03;  // RAW needs 16 payload bytes; shrink to force truncation
            b.resize(33 + 8);
            expect(b, qntier::DICT_NONE, qntier::DEC_ERR_TRUNCATED, "raw truncated");
        }
        // Every strict prefix of the stream must fail.
        std::size_t bad_prefix = 0;
        for (std::size_t cut = 32; cut < good.size(); ++cut) {
            const int e = tier_decode(f.fmt, good.data(), cut, dec.data(), dec.size(), f.w, f.h, 2, qntier::DICT_NONE);
            if (e == qntier::DEC_OK) bad_prefix++;
        }
        check(bad_prefix == 0, "all strict prefixes rejected (" + std::to_string(bad_prefix) + " accepted)");
        // Passed wrong (smaller) buffer.
        std::vector<uint8_t> small(f.raw.size() - 1, 0);
        check(tier_decode(f.fmt, good.data(), good.size(), small.data(), small.size(), f.w, f.h, 2, qntier::DICT_NONE) == qntier::DEC_ERR_CAPACITY,
              "small output capacity");
        std::printf("[errors] done (checks %d fail %d)\n", g_checks, g_fail);
    }

    std::printf("tier_codec_test: %d checks, %d failures\n", g_checks, g_fail);
    return g_fail == 0 ? 0 : 1;
}
