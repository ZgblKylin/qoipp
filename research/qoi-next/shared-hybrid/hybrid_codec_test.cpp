// Correctness / validation suite for the experimental shared-hybrid codec.
// Combines shared-tag N=6 grouping with lean {2,4} / {2,4,5} tiers.
// Covers an independent reference encoder (bit-by-bit packing and grouping
// decisions), a size/format/pattern/mode matrix, crafted tier boundaries and
// group headers, exact group-syntax byte counts, generated 1024^2 YUV
// fixtures, real win_img28 I420/NV12, layout conversion, capacity/strict
// single-pass Writer behaviour, all strict truncated prefixes, header and
// payload corruption, and mmap PROT_NONE page-guard runs.
#include "qn_hybrid_decode.hpp"
#include "qn_hybrid_encode.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "qoypp_bench_image.hpp"

#if defined(__linux__)
#include <sys/mman.h>
#include <unistd.h>
#endif

namespace {
namespace qn = qnhybrid;

enum Fmt { F_I420 = qn::LAYOUT_I420, F_NV12 = qn::LAYOUT_NV12 };
const char* fmt_name(int f) { return f == F_I420 ? "i420" : "nv12"; }

struct Frame {
    uint32_t w = 0, h = 0;
    int fmt = F_NV12;
    std::vector<uint8_t> raw;
};

std::size_t frame_size(int fmt, uint32_t w, uint32_t h) {
    const uint32_t cw = (w + 1u) / 2u, ch = (h + 1u) / 2u;
    return (std::size_t)w * h + 2u * (std::size_t)cw * ch;
}

uint32_t g_rng = 0x12345678u;
uint32_t rng32() { g_rng ^= g_rng << 13; g_rng ^= g_rng >> 17; g_rng ^= g_rng << 5; return g_rng; }

// Deterministic block generator (same style as the lean-tiers suite and the
// round-3 shared-tag suite): per-block pattern choice covering RUN, DIFF2,
// DIFF4, DIFF5/RAW boundaries, block copies and row copies.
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

void put_planes(Frame& f, const std::vector<uint8_t>& y, const std::vector<uint8_t>& u,
                const std::vector<uint8_t>& v) {
    f.raw.clear();
    f.raw.insert(f.raw.end(), y.begin(), y.end());
    if (f.fmt == F_I420) {
        f.raw.insert(f.raw.end(), u.begin(), u.end());
        f.raw.insert(f.raw.end(), v.begin(), v.end());
    } else {
        for (std::size_t i = 0; i < u.size(); ++i) { f.raw.push_back(u[i]); f.raw.push_back(v[i]); }
    }
}

void ramp_plane(uint8_t* p, uint32_t w, uint32_t h, uint32_t stride, int step) {
    for (uint32_t y = 0; y < h; ++y) {
        uint8_t v = 0;
        uint8_t* row = p + (std::size_t)y * stride;
        for (uint32_t x = 0; x < w; ++x) { v = (uint8_t)(v + (uint8_t)(int8_t)step); row[x] = v; }
    }
}

// pattern 0: zeros; 1/2: mixed deterministic fill_plane; 3: +3 residual ramp
// (all DIFF4); 4: +10 residual ramp (all DIFF5 under {2,4,5}, all RAW under
// {2,4}); 5: uniform random (all RAW).
void fill_frame(Frame& f, int pattern) {
    f.raw.assign(frame_size(f.fmt, f.w, f.h), 0u);
    if (pattern == 0) return;
    const uint32_t cw = (f.w + 1u) / 2u, ch = (f.h + 1u) / 2u;
    std::vector<uint8_t> Y((std::size_t)f.w * f.h), U((std::size_t)cw * ch), V((std::size_t)cw * ch);
    if (pattern == 1 || pattern == 2) {
        const uint32_t salt = pattern == 1 ? 0u : 0x9E3779B1u;
        fill_plane(Y.data(), f.w, f.h, f.w, 0x27D4EB2Fu ^ salt);
        fill_plane(U.data(), cw, ch, cw, 0x165667B1u ^ salt);
        fill_plane(V.data(), cw, ch, cw, 0xD3A2646Cu ^ salt);
    } else if (pattern == 3 || pattern == 4) {
        const int step = pattern == 3 ? 3 : 10;
        ramp_plane(Y.data(), f.w, f.h, f.w, step);
        ramp_plane(U.data(), cw, ch, cw, step);
        ramp_plane(V.data(), cw, ch, cw, step);
    } else {
        g_rng = 0xA5A5F00Du;
        for (std::size_t i = 0; i < Y.size(); ++i) Y[i] = (uint8_t)rng32();
        for (std::size_t i = 0; i < U.size(); ++i) { U[i] = (uint8_t)rng32(); V[i] = (uint8_t)rng32(); }
    }
    put_planes(f, Y, U, V);
}

int g_checks = 0, g_fail = 0;
void check(bool cond, const std::string& what) {
    g_checks++;
    if (!cond) {
        g_fail++;
        if (g_fail <= 200) std::printf("FAIL: %s\n", what.c_str());
    }
}

// ---------------------------------------------------------------------------
// Independent reference model: geometry, grouping, bit-by-bit payload packing.
// ---------------------------------------------------------------------------
void ref_geometry(uint32_t W, uint32_t H, uint64_t& full, uint64_t& groups) {
    full = 0; groups = 0;
    if (W == 0u || H == 0u) return;
    const uint32_t cw = (W + 1u) / 2u, ch = (H + 1u) / 2u;
    for (uint32_t gy = 0; gy < ch; ++gy) {
        const bool lower = 2u * gy + 1u < H;
        for (uint32_t x0 = 0; x0 < W; x0 += 32u) {
            const uint32_t l0 = std::min(16u, W - x0);
            const uint32_t l1 = (x0 + 16u < W) ? std::min(16u, W - (x0 + 16u)) : 0u;
            const uint32_t cx = x0 / 2u;
            const uint32_t lc = (cx < cw) ? std::min(16u, cw - cx) : 0u;
            if (l0 == 16u) full++;
            if (l1 == 16u) full++;
            if (lower) { if (l0 == 16u) full++; if (l1 == 16u) full++; }
            if (lc == 16u) full += 2u;
            if (l0 == 16u && l1 == 16u && lower && lc == 16u) groups++;
        }
    }
}

struct RefStats {
    uint64_t full = 0, run = 0, t2 = 0, t4 = 0, t5 = 0, raw = 0;
    uint64_t tail_blocks = 0, tail_samples = 0;
    uint64_t groups = 0, g_mixed = 0, g_diff4 = 0, g_raw = 0, explicit_tags = 0;
};

struct RefBlock { uint8_t tag = 0; std::vector<uint8_t> payload; };

void ref_pack_bits(const uint8_t* res, int B, std::vector<uint8_t>& out) {
    out.assign((std::size_t)(2 * B), 0u);
    for (int i = 0; i < 16; ++i) {
        for (int b = 0; b < B; ++b) {
            const int pos = i * B + b;
            if ((res[i] >> b) & 1u) out[(std::size_t)(pos / 8)] |= (uint8_t)(1u << (pos % 8));
        }
    }
}

RefBlock ref_classify(const uint8_t* vals, uint8_t& left, int mask) {
    RefBlock r;
    int res[16];
    bool allzero = true, fit2 = true, fit4 = true, fit5 = true;
    int prev = left;
    for (int i = 0; i < 16; ++i) {
        int d = (int)vals[i] - prev;
        if (d > 127) d -= 256;
        if (d < -128) d += 256;
        res[i] = d;
        if (d != 0) allzero = false;
        if (d < -2 || d > 1) fit2 = false;
        if (d < -8 || d > 7) fit4 = false;
        if (d < -16 || d > 15) fit5 = false;
        prev = vals[i];
    }
    uint8_t rb[16];
    for (int i = 0; i < 16; ++i) rb[i] = (uint8_t)res[i];
    if (allzero) { r.tag = qn::TAG_RUN; }
    else if (fit2) { r.tag = qn::TAG_DIFF2; ref_pack_bits(rb, 2, r.payload); }
    else if (fit4) { r.tag = qn::TAG_DIFF4; ref_pack_bits(rb, 4, r.payload); }
    else if ((mask & 0x08) && fit5) { r.tag = qn::TAG_DIFF5; ref_pack_bits(rb, 5, r.payload); }
    else { r.tag = qn::TAG_RAW; r.payload.assign(vals, vals + 16); }
    left = vals[15];
    return r;
}

void acc_tag(RefStats& st, uint8_t tag) {
    if (tag == qn::TAG_RUN) st.run++;
    else if (tag == qn::TAG_DIFF2) st.t2++;
    else if (tag == qn::TAG_DIFF4) st.t4++;
    else if (tag == qn::TAG_DIFF5) st.t5++;
    else st.raw++;
}

std::vector<uint8_t> ref_encode(const Frame& f, int mode, RefStats& st) {
    st = RefStats();
    const int mask = qn::mode_mask(mode);
    const bool grouped = qn::mode_grouped(mode);
    const bool groupraw = qn::mode_groupraw(mode);
    std::vector<uint8_t> out;
    uint8_t hdr[32];
    std::memset(hdr, 0, sizeof hdr);
    hdr[0] = 'Q'; hdr[1] = 'N'; hdr[2] = 'X'; hdr[3] = 'T';
    hdr[4] = 1u; hdr[5] = 1u; hdr[6] = 2u; hdr[7] = 0u;
    hdr[8] = (uint8_t)(f.w & 255); hdr[9] = (uint8_t)((f.w >> 8) & 255);
    hdr[10] = (uint8_t)((f.w >> 16) & 255); hdr[11] = (uint8_t)((f.w >> 24) & 255);
    hdr[12] = (uint8_t)(f.h & 255); hdr[13] = (uint8_t)((f.h >> 8) & 255);
    hdr[14] = (uint8_t)((f.h >> 16) & 255); hdr[15] = (uint8_t)((f.h >> 24) & 255);
    const uint32_t flags = (1u << 2) | (1u << 17) | ((uint32_t)mask << 12) |
                           (grouped ? (1u << 18) : 0u) | (groupraw ? (1u << 19) : 0u);
    hdr[16] = (uint8_t)(flags & 255); hdr[17] = (uint8_t)((flags >> 8) & 255);
    hdr[18] = (uint8_t)((flags >> 16) & 255); hdr[19] = (uint8_t)((flags >> 24) & 255);
    hdr[21] = grouped ? 6u : 0u;
    uint64_t full = 0, groups = 0;
    ref_geometry(f.w, f.h, full, groups);
    hdr[24] = (uint8_t)(full & 255); hdr[25] = (uint8_t)((full >> 8) & 255);
    hdr[26] = (uint8_t)((full >> 16) & 255); hdr[27] = (uint8_t)((full >> 24) & 255);
    out.insert(out.end(), hdr, hdr + 32);

    const uint32_t W = f.w, H = f.h;
    const uint32_t cw = (W + 1u) / 2u, ch = (H + 1u) / 2u;
    const size_t ys = (size_t)W * H, cs = (size_t)cw * ch;
    const uint8_t* yp = f.raw.data();
    const uint8_t* up = yp + ys;
    const uint8_t* vp = (f.fmt == F_I420) ? (up + cs) : nullptr;

    auto gather = [&](int which, uint32_t gy, uint32_t gx) {
        // which: 0=Y top-left, 1=Y top-right, 2=Y bottom-left, 3=Y bottom-right, 4=U, 5=V
        std::vector<uint8_t> blob(16);
        if (which < 4) {
            const uint32_t row = gy * 2u + (which >= 2 ? 1u : 0u);
            const uint32_t x = gx * 32u + ((which & 1) ? 16u : 0u);
            std::memcpy(blob.data(), yp + (size_t)row * W + x, 16);
        } else {
            const uint32_t cx = gx * 16u;
            for (uint32_t i = 0; i < 16; ++i) {
                if (f.fmt == F_I420) blob[i] = (which == 4 ? up : vp)[(size_t)gy * cw + cx + i];
                else blob[i] = up[(size_t)gy * cw * 2u + (size_t)(cx + i) * 2u + (which == 4 ? 0u : 1u)];
            }
        }
        return blob;
    };

    for (uint32_t gy = 0; gy < ch; ++gy) {
        uint8_t lY0 = 0, lY1 = 0, lU = 0, lV = 0;
        const bool lower = 2u * gy + 1u < H;
        for (uint32_t gx = 0; gx * 32u < W; ++gx) {
            const uint32_t x0 = gx * 32u;
            const uint32_t l0 = std::min(16u, W - x0);
            const uint32_t l1 = (x0 + 16u < W) ? std::min(16u, W - (x0 + 16u)) : 0u;
            const uint32_t cx = gx * 16u;
            const uint32_t lc = (cx < cw) ? std::min(16u, cw - cx) : 0u;
            const bool complete = (l0 == 16u && l1 == 16u && lower && lc == 16u);
            auto emit_block = [&](const uint8_t* vals, uint32_t len, uint8_t& left) {
                if (len == 0u) return;
                if (len < 16u) {
                    out.insert(out.end(), vals, vals + len);
                    left = vals[len - 1u];
                    st.tail_blocks++; st.tail_samples += len;
                    return;
                }
                RefBlock b = ref_classify(vals, left, mask);
                acc_tag(st, b.tag);
                st.full++;
                st.explicit_tags++;
                out.push_back(b.tag);
                out.insert(out.end(), b.payload.begin(), b.payload.end());
            };
            if (grouped && complete) {
                uint8_t blobs[6][16];
                std::memcpy(blobs[0], yp + (size_t)(gy * 2u) * W + x0, 16);
                std::memcpy(blobs[1], yp + (size_t)(gy * 2u) * W + x0 + 16u, 16);
                std::memcpy(blobs[2], yp + (size_t)(gy * 2u + 1u) * W + x0, 16);
                std::memcpy(blobs[3], yp + (size_t)(gy * 2u + 1u) * W + x0 + 16u, 16);
                for (int k = 4; k < 6; ++k) {
                    std::vector<uint8_t> b = gather(k, gy, gx);
                    std::memcpy(blobs[k], b.data(), 16);
                }
                RefBlock recs[6];
                recs[0] = ref_classify(blobs[0], lY0, mask);
                recs[1] = ref_classify(blobs[1], lY0, mask);
                recs[2] = ref_classify(blobs[2], lY1, mask);
                recs[3] = ref_classify(blobs[3], lY1, mask);
                recs[4] = ref_classify(blobs[4], lU, mask);
                recs[5] = ref_classify(blobs[5], lV, mask);
                bool all4 = true, allraw = true;
                for (int k = 0; k < 6; ++k) {
                    acc_tag(st, recs[k].tag);
                    st.full++;
                    if (recs[k].tag != qn::TAG_DIFF4) all4 = false;
                    if (recs[k].tag != qn::TAG_RAW) allraw = false;
                }
                st.groups++;
                if (all4) {
                    st.g_diff4++;
                    out.push_back(qn::GROUP_DIFF4);
                    for (int k = 0; k < 6; ++k) out.insert(out.end(), recs[k].payload.begin(), recs[k].payload.end());
                } else if (groupraw && allraw) {
                    st.g_raw++;
                    out.push_back(qn::GROUP_RAW);
                    for (int k = 0; k < 6; ++k) out.insert(out.end(), recs[k].payload.begin(), recs[k].payload.end());
                } else {
                    st.g_mixed++;
                    out.push_back(qn::GROUP_MIXED);
                    for (int k = 0; k < 6; ++k) {
                        out.push_back(recs[k].tag);
                        out.insert(out.end(), recs[k].payload.begin(), recs[k].payload.end());
                        st.explicit_tags++;
                    }
                }
                continue;
            }
            if (l0 == 16u) {
                std::vector<uint8_t> b = gather(0, gy, gx);
                emit_block(b.data(), 16u, lY0);
            } else emit_block(yp + (size_t)(gy * 2u) * W + x0, l0, lY0);
            if (l1 != 0u) {
                if (l1 == 16u) {
                    std::vector<uint8_t> b = gather(1, gy, gx);
                    emit_block(b.data(), 16u, lY0);
                } else emit_block(yp + (size_t)(gy * 2u) * W + x0 + 16u, l1, lY0);
            }
            if (lower) {
                if (l0 == 16u) {
                    std::vector<uint8_t> b = gather(2, gy, gx);
                    emit_block(b.data(), 16u, lY1);
                } else emit_block(yp + (size_t)(gy * 2u + 1u) * W + x0, l0, lY1);
                if (l1 != 0u) {
                    if (l1 == 16u) {
                        std::vector<uint8_t> b = gather(3, gy, gx);
                        emit_block(b.data(), 16u, lY1);
                    } else emit_block(yp + (size_t)(gy * 2u + 1u) * W + x0 + 16u, l1, lY1);
                }
            }
            if (lc != 0u) {
                if (lc == 16u) {
                    std::vector<uint8_t> bu = gather(4, gy, gx), bv = gather(5, gy, gx);
                    emit_block(bu.data(), 16u, lU);
                    emit_block(bv.data(), 16u, lV);
                } else {
                    uint8_t ub[16], vb[16];
                    for (uint32_t i = 0; i < lc; ++i) {
                        if (f.fmt == F_I420) { ub[i] = up[(size_t)gy * cw + cx + i]; vb[i] = vp[(size_t)gy * cw + cx + i]; }
                        else { ub[i] = up[(size_t)gy * cw * 2u + (size_t)(cx + i) * 2u]; vb[i] = up[(size_t)gy * cw * 2u + (size_t)(cx + i) * 2u + 1u]; }
                    }
                    emit_block(ub, lc, lU);
                    emit_block(vb, lc, lV);
                }
            }
        }
    }
    return out;
}

// ---------------------------------------------------------------------------
// Independent stream scanner (group-header aware).
// ---------------------------------------------------------------------------
struct ScanStats {
    uint64_t full = 0, run = 0, t2 = 0, t4 = 0, t5 = 0, raw = 0;
    uint64_t tail_blocks = 0, tail_samples = 0;
    uint64_t groups = 0, g_mixed = 0, g_diff4 = 0, g_raw = 0, explicit_tags = 0;
};

bool scan_stream(const std::vector<uint8_t>& s, uint32_t W, uint32_t H, int mode,
                 ScanStats& st, std::string& err) {
    st = ScanStats();
    err.clear();
    if (s.size() < 32u) { err = "short"; return false; }
    if (std::memcmp(s.data(), "QNXT", 4) != 0 || s[4] != 1u) { err = "id"; return false; }
    if (s[5] != 1u || s[6] != 2u || s[7] != 0u) { err = "model"; return false; }
    uint32_t flags = (uint32_t)s[16] | ((uint32_t)s[17] << 8) | ((uint32_t)s[18] << 16) | ((uint32_t)s[19] << 24);
    if (flags != qn::stream_flags(mode)) { err = "flags"; return false; }
    if (s[21] != (qn::mode_grouped(mode) ? 6u : 0u)) { err = "group_n"; return false; }
    const int mask = qn::mode_mask(mode);
    const bool grouped = qn::mode_grouped(mode);
    const bool groupraw = qn::mode_groupraw(mode);
    const uint8_t* p = s.data() + 32u;
    const uint8_t* const end = s.data() + s.size();
    auto tagged = [&]() -> bool {
        if (p >= end) { err = "tag truncated"; return false; }
        const uint8_t t = *p++;
        st.full++; st.explicit_tags++;
        if (t == qn::TAG_RUN) { st.run++; return true; }
        if (t == qn::TAG_DIFF2) { if (end - p < 4) { err = "t2"; return false; } st.t2++; p += 4; return true; }
        if (t == qn::TAG_DIFF4) { if (end - p < 8) { err = "t4"; return false; } st.t4++; p += 8; return true; }
        if (t == qn::TAG_RAW) { if (end - p < 16) { err = "raw"; return false; } st.raw++; p += 16; return true; }
        if (t == qn::TAG_DIFF5) {
            if (!(mask & 0x08)) { err = "t5 disabled"; return false; }
            if (end - p < 10) { err = "t5"; return false; }
            st.t5++; p += 10; return true;
        }
        err = "bad tag"; return false;
    };
    auto tail = [&](uint32_t len) -> bool {
        if (len == 0u) return true;
        if ((size_t)(end - p) < len) { err = "tail truncated"; return false; }
        p += len; st.tail_blocks++; st.tail_samples += len; return true;
    };
    const uint32_t cw = (W + 1u) / 2u, ch = (H + 1u) / 2u;
    for (uint32_t gy = 0; gy < ch; ++gy) {
        const bool lower = 2u * gy + 1u < H;
        for (uint32_t x0 = 0; x0 < W; x0 += 32u) {
            const uint32_t l0 = std::min(16u, W - x0);
            const uint32_t l1 = (x0 + 16u < W) ? std::min(16u, W - (x0 + 16u)) : 0u;
            const uint32_t cx = x0 / 2u;
            const uint32_t lc = (cx < cw) ? std::min(16u, cw - cx) : 0u;
            const bool complete = (l0 == 16u && l1 == 16u && lower && lc == 16u);
            if (grouped && complete) {
                if (p >= end) { err = "group header truncated"; return false; }
                const uint8_t gh = *p++;
                st.groups++;
                if (gh == qn::GROUP_DIFF4) {
                    if (end - p < 48) { err = "group diff4"; return false; }
                    p += 48; st.full += 6; st.t4 += 6; st.g_diff4++;
                } else if (gh == qn::GROUP_RAW) {
                    if (!groupraw) { err = "group raw not allowed"; return false; }
                    if (end - p < 96) { err = "group raw"; return false; }
                    p += 96; st.full += 6; st.raw += 6; st.g_raw++;
                } else if (gh == qn::GROUP_MIXED) {
                    st.g_mixed++;
                    for (int k = 0; k < 6; ++k) if (!tagged()) return false;
                } else { err = "bad group header"; return false; }
                continue;
            }
            if (l0 == 16u) { if (!tagged()) return false; } else if (!tail(l0)) return false;
            if (l1 != 0u) { if (l1 == 16u) { if (!tagged()) return false; } else if (!tail(l1)) return false; }
            if (lower) {
                if (l0 == 16u) { if (!tagged()) return false; } else if (!tail(l0)) return false;
                if (l1 != 0u) { if (l1 == 16u) { if (!tagged()) return false; } else if (!tail(l1)) return false; }
            }
            if (lc != 0u) {
                if (lc == 16u) { if (!tagged()) return false; if (!tagged()) return false; }
                else { if (!tail(lc)) return false; if (!tail(lc)) return false; }
            }
        }
    }
    if (p != end) { err = "trailing"; return false; }
    return true;
}

bool stats_equal(const ScanStats& a, const RefStats& b) {
    return a.full == b.full && a.run == b.run && a.t2 == b.t2 && a.t4 == b.t4 && a.t5 == b.t5 &&
           a.raw == b.raw && a.tail_blocks == b.tail_blocks && a.tail_samples == b.tail_samples &&
           a.groups == b.groups && a.g_mixed == b.g_mixed && a.g_diff4 == b.g_diff4 &&
           a.g_raw == b.g_raw && a.explicit_tags == b.explicit_tags;
}

// Encode with sentinel guarding, header checks and independent-model equality.
std::vector<uint8_t> encode_checked(const Frame& f, int mode, const std::string& label,
                                    ScanStats* scan_out = nullptr) {
    const size_t bound = qn::encode_bound(f.w, f.h, mode);
    uint64_t rfull = 0, rgroups = 0;
    ref_geometry(f.w, f.h, rfull, rgroups);
    const size_t want_bound = 32u + f.raw.size() + (size_t)rfull + (qn::mode_grouped(mode) ? (size_t)rgroups : 0u);
    check(bound == want_bound, "bound formula " + label);
    std::vector<uint8_t> out(bound, 0xA5u);
    size_t n = 0;
    const int e = qn::encode_frame(f.fmt, f.raw.data(), f.w, f.h, out.data(), out.size(), &n, mode);
    check(e == qn::DEC_OK, "encode status " + label + " " + qn::status_name(e));
    check(n >= 32u && n <= bound, "encode size " + label);
    bool tail_clean = true;
    for (size_t i = n; i < bound; ++i) if (out[i] != 0xA5u) { tail_clean = false; break; }
    check(tail_clean, "bytes after stream untouched " + label);
    if (n < 32u) return std::vector<uint8_t>();
    out.resize(n);
    bool hdr_ok = std::memcmp(out.data(), "QNXT", 4) == 0 && out[4] == 1u && out[5] == 1u &&
                  out[6] == 2u && out[7] == 0u;
    check(hdr_ok, "header id " + label);
    const uint32_t w32 = (uint32_t)out[8] | ((uint32_t)out[9] << 8) | ((uint32_t)out[10] << 16) | ((uint32_t)out[11] << 24);
    const uint32_t h32 = (uint32_t)out[12] | ((uint32_t)out[13] << 8) | ((uint32_t)out[14] << 16) | ((uint32_t)out[15] << 24);
    check(w32 == f.w && h32 == f.h, "header dims " + label);
    const uint32_t flags = (uint32_t)out[16] | ((uint32_t)out[17] << 8) | ((uint32_t)out[18] << 16) | ((uint32_t)out[19] << 24);
    check(flags == qn::stream_flags(mode), "header flags " + label);
    check(out[20] == 0u, "header slice_rows " + label);
    check(out[21] == (qn::mode_grouped(mode) ? 6u : 0u), "header group_n " + label);
    check(out[22] == 0u && out[23] == 0u && out[28] == 0u && out[29] == 0u && out[30] == 0u && out[31] == 0u,
          "header reserved " + label);
    const uint32_t full32 = (uint32_t)out[24] | ((uint32_t)out[25] << 8) | ((uint32_t)out[26] << 16) | ((uint32_t)out[27] << 24);
    check((uint64_t)full32 == rfull, "precomputed full_blocks " + label);
    RefStats rst;
    const std::vector<uint8_t> ref = ref_encode(f, mode, rst);
    check(out == ref, "canonical stream equals independent model " + label);
    ScanStats sst;
    std::string err;
    const bool sok = scan_stream(out, f.w, f.h, mode, sst, err);
    if (!sok && g_fail < 20) std::printf("  [scan] %s err=%s\n", label.c_str(), err.c_str());
    check(sok, "independent scan " + label + " (" + err + ")");
    if (sok) check(stats_equal(sst, rst), "independent stats " + label);
    if (scan_out) *scan_out = sst;
    return out;
}

int decode_both(const Frame& f, const std::vector<uint8_t>& s, int mode, const std::string& label,
                bool check_cap = true) {
    std::vector<uint8_t> ds(f.raw.size(), 0xCCu), dv(f.raw.size(), 0xCCu);
    const int es = qn::decode_frame(f.fmt, s.data(), s.size(), ds.data(), ds.size(), f.w, f.h, qn::UNPACK_SCALAR, mode);
    const int ev = qn::decode_frame(f.fmt, s.data(), s.size(), dv.data(), dv.size(), f.w, f.h, qn::UNPACK_SIMD, mode);
    check(es == qn::DEC_OK && ds == f.raw, "scalar decode " + label + " " + qn::status_name(es));
    check(ev == qn::DEC_OK && dv == f.raw, "simd decode " + label + " " + qn::status_name(ev));
    check(ds == dv, "scalar==simd " + label);
    if (check_cap && f.raw.size() > 0) {
        std::vector<uint8_t> small(f.raw.size() - 1u, 0xCCu);
        const int ec = qn::decode_frame(f.fmt, s.data(), s.size(), small.data(), small.size(), f.w, f.h,
                                        qn::UNPACK_SIMD, mode);
        check(ec == qn::DEC_ERR_CAPACITY, "decode capacity " + label);
        bool untouched = true;
        for (size_t i = 0; i < small.size(); ++i) if (small[i] != 0xCCu) { untouched = false; break; }
        check(untouched, "decode capacity writes nothing " + label);
    }
    return es;
}

void verify_frame(const Frame& f, const std::string& tag, bool heavy) {
    for (int p = 0; p < qn::MODE_COUNT; ++p) {
        const std::string label = tag + "/" + fmt_name(f.fmt) + "/" + qn::mode_name(p);
        ScanStats st;
        const std::vector<uint8_t> s = encode_checked(f, p, label, &st);
        if (s.empty()) continue;
        uint64_t rfull = 0, rgroups = 0;
        ref_geometry(f.w, f.h, rfull, rgroups);
        check(st.full == rfull, "full block count identity " + label);
        check(st.run + st.t2 + st.t4 + st.t5 + st.raw == st.full, "tag count identity " + label);
        if (!(qn::mode_mask(p) & 0x08)) check(st.t5 == 0, "T5 absent " + label);
        if (qn::mode_grouped(p)) {
            check(st.groups == rgroups, "group count " + label);
            check(st.g_mixed + st.g_diff4 + st.g_raw == st.groups, "group category identity " + label);
            if (!qn::mode_groupraw(p)) check(st.g_raw == 0, "group raw absent " + label);
        } else {
            check(st.groups == 0 && st.explicit_tags == st.full, "per-block explicit tags " + label);
        }
        decode_both(f, s, p, label, !heavy);
        if (!heavy) {
            const size_t n = s.size();
            // cap = actual - 1: capacity error, nothing written at/after cap.
            {
                std::vector<uint8_t> tmp(n + 8u, 0x5Au);
                size_t nn = 12345u;
                const int ee = qn::encode_frame(f.fmt, f.raw.data(), f.w, f.h, tmp.data(), n - 1u, &nn, p);
                check(ee == qn::DEC_ERR_CAPACITY, "encode capacity actual-1 " + label + " " + qn::status_name(ee));
                bool clean = nn == 0u;
                for (size_t i = n - 1u; i < tmp.size(); ++i) if (tmp[i] != 0x5Au) { clean = false; break; }
                check(clean, "encode capacity leaves bytes at/after cap " + label);
            }
            // cap = actual: success, identical stream, tail untouched.
            {
                std::vector<uint8_t> tmp(n + 8u, 0x5Au);
                size_t nn = 0;
                const int eok = qn::encode_frame(f.fmt, f.raw.data(), f.w, f.h, tmp.data(), n, &nn, p);
                bool clean = eok == qn::DEC_OK && nn == n && std::memcmp(tmp.data(), s.data(), n) == 0;
                for (size_t i = n; i < tmp.size(); ++i) if (tmp[i] != 0x5Au) { clean = false; break; }
                check(clean, "re-encode at exact cap deterministic " + label);
            }
            // Trailing byte.
            {
                std::vector<uint8_t> b = s; b.push_back(0u);
                std::vector<uint8_t> d(f.raw.size(), 0xCCu);
                const int ee = qn::decode_frame(f.fmt, b.data(), b.size(), d.data(), d.size(), f.w, f.h, qn::UNPACK_SIMD, p);
                check(ee == qn::DEC_ERR_TRAILING, "trailing byte " + label + " got=" + qn::status_name(ee));
            }
            // Every other mode must reject the flags word (experimental family / mask).
            for (int q = 0; q < qn::MODE_COUNT; ++q) {
                if (q == p) continue;
                std::vector<uint8_t> d(f.raw.size(), 0xCCu);
                const int ex = qn::decode_frame(f.fmt, s.data(), s.size(), d.data(), d.size(), f.w, f.h, qn::UNPACK_SIMD, q);
                check(ex == qn::DEC_ERR_FORMAT, "cross-mode format reject " + label + " as " + qn::mode_name(q));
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

uint8_t residual_tag(int r, int mask) {
    if (r == 0) return qn::TAG_RUN;
    if (r >= -2 && r <= 1) return qn::TAG_DIFF2;
    if (r >= -8 && r <= 7) return qn::TAG_DIFF4;
    if ((mask & 0x08) && r >= -16 && r <= 15) return qn::TAG_DIFF5;
    return qn::TAG_RAW;
}
uint32_t tag_payload_len(uint8_t tag) {
    switch (tag) {
    case qn::TAG_RUN: return 0;
    case qn::TAG_DIFF2: return 4;
    case qn::TAG_DIFF4: return 8;
    case qn::TAG_DIFF5: return 10;
    default: return 16;
    }
}

Frame residual_frame(int r) {
    Frame f; f.w = 32; f.h = 2; f.fmt = F_NV12;
    std::vector<uint8_t> Y(64), U(16), V(16);
    for (int y = 0; y < 2; ++y) {
        uint8_t v = 0;
        for (int x = 0; x < 32; ++x) { v = (uint8_t)(v + (uint8_t)(int8_t)r); Y[y * 32 + x] = v; }
    }
    {
        uint8_t v = 0;
        for (int x = 0; x < 16; ++x) { v = (uint8_t)(v + (uint8_t)(int8_t)r); U[x] = v; V[x] = v; }
    }
    put_planes(f, Y, U, V);
    return f;
}

#if defined(__linux__)
void guarded_roundtrip(const Frame& f, int mode, const std::string& label) {
    const long ps = sysconf(_SC_PAGESIZE);
    auto run = [&](const uint8_t* data, size_t len, uint8_t** out_base, size_t* out_map) -> const uint8_t* {
        const size_t pages = (len + (size_t)ps - 1u) / (size_t)ps;
        const size_t maplen = (pages + 1u) * (size_t)ps;
        uint8_t* base = (uint8_t*)mmap(nullptr, maplen, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (base == MAP_FAILED) return nullptr;
        std::memset(base, 0, maplen);
        if (mprotect(base + pages * (size_t)ps, (size_t)ps, PROT_NONE) != 0) { munmap(base, maplen); return nullptr; }
        uint8_t* g = base + pages * (size_t)ps - len;
        std::memcpy(g, data, len);
        *out_base = base; *out_map = maplen;
        return g;
    };
    {
        uint8_t* ib = nullptr; size_t im = 0;
        const uint8_t* gi = run(f.raw.data(), f.raw.size(), &ib, &im);
        check(gi != nullptr, "guard mmap input " + label);
        if (gi) {
            const size_t bound = qn::encode_bound(f.w, f.h, mode);
            std::vector<uint8_t> out(bound, 0xA5u); size_t n = 0;
            const int e = qn::encode_frame(f.fmt, gi, f.w, f.h, out.data(), out.size(), &n, mode);
            check(e == qn::DEC_OK && n > 32u, "guarded encode " + label);
            std::vector<uint8_t> ref(bound, 0xA5u); size_t rn = 0;
            const int er = qn::encode_frame(f.fmt, f.raw.data(), f.w, f.h, ref.data(), ref.size(), &rn, mode);
            check(er == qn::DEC_OK && rn == n && std::memcmp(out.data(), ref.data(), n) == 0,
                  "guarded encode equals normal " + label);
            out.resize(n);
            munmap(ib, im);
            uint8_t* sb = nullptr; size_t sm = 0;
            const uint8_t* gs = run(out.data(), out.size(), &sb, &sm);
            check(gs != nullptr, "guard mmap stream " + label);
            if (gs) {
                for (int u = 0; u < 2; ++u) {
                    std::vector<uint8_t> d(f.raw.size(), 0xCCu);
                    const int de = qn::decode_frame(f.fmt, gs, out.size(), d.data(), d.size(), f.w, f.h,
                                                    u == 0 ? qn::UNPACK_SCALAR : qn::UNPACK_SIMD, mode);
                    check(de == qn::DEC_OK && d == f.raw, "guarded decode " + label + " " + qn::unpack_name(u));
                }
                munmap(sb, sm);
            }
        } else if (gi == nullptr && ib == nullptr) {
            // mmap failed; already recorded.
        }
    }
}
#endif

} // namespace

int main() {
    // 0) SIMD expand kernels vs a bit-by-bit scalar reader (random payloads).
#if QNH_HAVE_SSE2
    {
        uint32_t rng = 0x1234567u;
        auto next = [&]() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; };
        const int bs[3] = {2, 4, 5};
        for (int bi = 0; bi < 3; ++bi) {
            const int b = bs[bi];
            int bad = 0;
            for (int iter = 0; iter < 3000; ++iter) {
                alignas(16) uint8_t payload[16] = {0};
                for (int i = 0; i < 2 * b; ++i) payload[i] = (uint8_t)next();
                alignas(16) uint8_t ref[16], got[16];
                for (int i = 0; i < 16; ++i) {
                    int raw = 0;
                    for (int k = 0; k < b; ++k) {
                        const int pos = i * b + k;
                        if ((payload[pos / 8] >> (pos % 8)) & 1u) raw |= (1 << k);
                    }
                    const int sign = 1 << (b - 1);
                    const int r = (raw & sign) ? raw - (1 << b) : raw;
                    ref[i] = (uint8_t)(int8_t)r;
                }
                if (b == 2) _mm_store_si128(reinterpret_cast<__m128i*>(got), qn::detail::simd::expand2<0x0D>(payload));
                if (b == 4) _mm_store_si128(reinterpret_cast<__m128i*>(got), qn::detail::simd::expand4(payload));
                if (b == 5) _mm_store_si128(reinterpret_cast<__m128i*>(got), qn::detail::simd::expand5<0x0D>(payload));
                if (std::memcmp(ref, got, 16) != 0) bad++;
            }
            check(bad == 0, "expand kernel b=" + std::to_string(b) + " bad=" + std::to_string(bad));
            std::printf("[kernel] b=%d bad=%d\n", b, bad);
        }
    }
#endif

    // 1) Size / format / pattern / mode matrix.
    const uint32_t sizes[][2] = {
        {1, 1}, {1, 2}, {2, 1}, {2, 2}, {3, 2}, {15, 1}, {16, 1}, {17, 1},
        {31, 2}, {31, 3}, {32, 2}, {33, 2}, {33, 3}, {37, 19}, {47, 3}, {48, 3},
        {63, 5}, {64, 64}, {65, 65}, {280, 175}
    };
    for (int fi = 0; fi < 2; ++fi) {
        const int fmt = fi == 0 ? F_I420 : F_NV12;
        for (std::size_t si = 0; si < sizeof(sizes) / sizeof(sizes[0]); ++si) {
            Frame f; f.w = sizes[si][0]; f.h = sizes[si][1]; f.fmt = fmt;
            for (int pat = 0; pat < 6; ++pat) {
                fill_frame(f, pat);
                verify_frame(f, std::to_string(f.w) + "x" + std::to_string(f.h) + "/pat" + std::to_string(pat), false);
                if (fmt == F_NV12 && f.w == 32 && f.h == 2 && pat == 5 && g_fail == 0) {
                    // handled again explicitly in the group-syntax unit tests below
                }
            }
        }
        std::printf("[matrix] %s done (checks %d fail %d)\n", fmt_name(fmt), g_checks, g_fail);
        std::fflush(stdout);
    }

    // 2) Crafted tier-boundary residuals, every mode; also checks selected
    //    group header and exact stream length for the six-block group.
    {
        const int rs[] = {0, 1, -2, 2, 7, -8, 8, 15, -16, 16, 32, -32, -128, 127};
        for (std::size_t ri = 0; ri < sizeof(rs) / sizeof(rs[0]); ++ri) {
            const int r = rs[ri];
            Frame f = residual_frame(r);
            for (int p = 0; p < qn::MODE_COUNT; ++p) {
                const std::string label = "crafted-r" + std::to_string(r) + "/" + qn::mode_name(p);
                ScanStats st;
                const std::vector<uint8_t> s = encode_checked(f, p, label, &st);
                if (s.empty()) continue;
                const int mask = qn::mode_mask(p);
                const uint8_t want = residual_tag(r, mask);
                const bool grouped = qn::mode_grouped(p);
                const bool groupraw = qn::mode_groupraw(p);
                uint64_t cnt = 0;
                if (want == qn::TAG_RUN) cnt = st.run;
                else if (want == qn::TAG_DIFF2) cnt = st.t2;
                else if (want == qn::TAG_DIFF4) cnt = st.t4;
                else if (want == qn::TAG_DIFF5) cnt = st.t5;
                else cnt = st.raw;
                check(st.full == 6 && cnt == 6, "crafted tag " + label);
                size_t want_bytes;
                uint8_t want_gh = 0;
                if (!grouped) {
                    want_bytes = 32u + 6u * (1u + tag_payload_len(want));
                } else if (want == qn::TAG_DIFF4) {
                    want_bytes = 32u + 1u + 48u; want_gh = qn::GROUP_DIFF4;
                } else if (want == qn::TAG_RAW && groupraw) {
                    want_bytes = 32u + 1u + 96u; want_gh = qn::GROUP_RAW;
                } else {
                    want_bytes = 32u + 1u + 6u * (1u + tag_payload_len(want)); want_gh = qn::GROUP_MIXED;
                }
                check(s.size() == want_bytes, "crafted stream length " + label + " got=" + std::to_string(s.size()));
                if (grouped && s.size() > 32u) check(s[32] == want_gh, "crafted group header " + label);
                decode_both(f, s, p, label, true);
            }
        }
        std::printf("[crafted] done (checks %d fail %d)\n", g_checks, g_fail);
        std::fflush(stdout);
    }

    // 3) Exact group syntax / byte counts on a single 32x2 complete group.
    {
        struct Case { int pat; const char* name; };
        const Case cases[4] = {{0, "zeros-RUN"}, {3, "ramp3-DIFF4"}, {4, "ramp10-DIFF5"}, {5, "random-RAW"}};
        // Expected stream bytes: base24/shared24/base245/shared245/shared24raw/shared245raw
        const size_t want[4][6] = {
            {38, 39, 38, 39, 39, 39},
            {86, 81, 86, 81, 81, 81},
            {134, 135, 98, 99, 129, 99},
            {134, 135, 134, 135, 129, 129}
        };
        for (int ci = 0; ci < 4; ++ci) {
            Frame f; f.w = 32; f.h = 2; f.fmt = F_NV12; fill_frame(f, cases[ci].pat);
            for (int p = 0; p < qn::MODE_COUNT; ++p) {
                const std::string label = std::string("group-syntax/") + cases[ci].name + "/" + qn::mode_name(p);
                ScanStats st;
                const std::vector<uint8_t> s = encode_checked(f, p, label, &st);
                check(s.size() == want[ci][p], "group-syntax length " + label + " got=" + std::to_string(s.size()) + " want=" + std::to_string(want[ci][p]));
                check(st.groups == (qn::mode_grouped(p) ? 1u : 0u), "group-syntax group count " + label);
                if (cases[ci].pat == 3) check(st.t4 == 6 && st.explicit_tags == (qn::mode_grouped(p) ? 0u : 6u), "all-DIFF4 group tags " + label);
                if (cases[ci].pat == 5) {
                    check(st.raw == 6, "all-RAW group tags " + label);
                    if (qn::mode_groupraw(p)) check(st.g_raw == 1 && st.explicit_tags == 0, "GROUP_RAW chosen " + label);
                    if (qn::mode_grouped(p) && !qn::mode_groupraw(p)) check(st.g_mixed == 1, "GROUP_RAW disabled => mixed " + label);
                }
                if (cases[ci].pat == 4) check(st.t5 == ((qn::mode_mask(p) & 0x08) ? 6u : 0u), "DIFF5 boundary count " + label);
                decode_both(f, s, p, label, true);
            }
        }
        std::printf("[group-syntax] done (checks %d fail %d)\n", g_checks, g_fail);
        std::fflush(stdout);
    }

    // 4) Generated 1024^2 YUV fixtures and locked stream sizes.
    {
        const char* names[4] = {"photo", "ui", "gradient", "noise"};
        const size_t lens[4][6] = {
            {934312, 876506, 908650, 850844, 876452, 850844},
            {303232, 319616, 290866, 307250, 319106, 307250},
            {388612, 404996, 388228, 404612, 404996, 404612},
            {1671200, 1687584, 1671200, 1687584, 1589280, 1589280}
        };
        for (int ci = 0; ci < 4; ++ci) {
            const int fmts[2] = {F_NV12, F_I420};
            const int nf = (ci == 0) ? 2 : 1;
            for (int fi = 0; fi < nf; ++fi) {
                Frame f; f.w = 1024; f.h = 1024; f.fmt = fmts[fi];
                f.raw = generated_planar_frame(names[ci], f.fmt, 1024u);
                if (f.raw.size() != frame_size(f.fmt, 1024, 1024)) { std::printf("fixture size error %s\n", names[ci]); return 2; }
                verify_frame(f, std::string("generated-") + names[ci] + "-1024", true);
                for (int p = 0; p < qn::MODE_COUNT; ++p) {
                    const std::vector<uint8_t> s = encode_checked(f, p, std::string("size-") + names[ci] + "/" + qn::mode_name(p));
                    check(s.size() == lens[ci][p], std::string("locked size ") + names[ci] + "/" + qn::mode_name(p) + " got=" + std::to_string(s.size()));
                }
                std::printf("[generated] %s/%s verified (checks %d fail %d)\n", names[ci], fmt_name(f.fmt), g_checks, g_fail);
                std::fflush(stdout);
            }
        }
    }

    // 5) Real win_img28 3840x2400 I420/NV12, all modes.
    {
        const size_t want[6] = {6288156, 6425898, 6057162, 6194904, 6415380, 6193770};
        for (int fi = 0; fi < 2; ++fi) {
            const int fmt = fi == 0 ? F_I420 : F_NV12;
            Frame f;
            const std::string path = std::string("bin/qoi-next-research/data/real/win_img28_") + fmt_name(fmt) + ".raw";
            if (!load_real_file(path, fmt, f)) { std::printf("[real] SKIP %s\n", path.c_str()); continue; }
            verify_frame(f, "real-win_img28", true);
            for (int p = 0; p < qn::MODE_COUNT; ++p) {
                const std::vector<uint8_t> s = encode_checked(f, p, std::string("real-size/") + fmt_name(fmt) + "/" + qn::mode_name(p));
                check(s.size() == want[p], std::string("locked real size ") + fmt_name(fmt) + "/" + qn::mode_name(p) + " got=" + std::to_string(s.size()));
            }
            std::printf("[real] win_img28/%s verified (checks %d fail %d)\n", fmt_name(fmt), g_checks, g_fail);
            std::fflush(stdout);
        }
    }

    // 6) NV12 <-> I420 conversion: identical stream bytes and cross decode.
    {
        const uint32_t csizes[][2] = {{1, 1}, {2, 2}, {16, 1}, {17, 1}, {31, 3}, {33, 3}, {37, 19}, {64, 64}, {280, 175}};
        for (std::size_t si = 0; si < sizeof(csizes) / sizeof(csizes[0]); ++si) {
            Frame fi; fi.w = csizes[si][0]; fi.h = csizes[si][1]; fi.fmt = F_I420;
            fill_frame(fi, 2);
            Frame fn; fn.w = fi.w; fn.h = fi.h; fn.fmt = F_NV12;
            fn.raw = i420_to_nv12(fi.raw, fi.w, fi.h);
            const std::vector<uint8_t> back = nv12_to_i420(fn.raw, fn.w, fn.h);
            check(back == fi.raw, "i420->nv12->i420 " + std::to_string(fi.w) + "x" + std::to_string(fi.h));
            for (int p = 0; p < qn::MODE_COUNT; ++p) {
                const std::vector<uint8_t> si_s = encode_checked(fi, p, "conv-i420");
                const std::vector<uint8_t> sn_s = encode_checked(fn, p, "conv-nv12");
                check(si_s == sn_s, "layout-identical stream " + std::to_string(fi.w) + "x" + std::to_string(fi.h) + "/" + qn::mode_name(p));
                std::vector<uint8_t> di(fi.raw.size(), 0xCCu), dn(fn.raw.size(), 0xCCu);
                const int ei = qn::decode_frame(F_I420, si_s.data(), si_s.size(), di.data(), di.size(), fi.w, fi.h, qn::UNPACK_SIMD, p);
                const int en = qn::decode_frame(F_NV12, sn_s.data(), sn_s.size(), dn.data(), dn.size(), fn.w, fn.h, qn::UNPACK_SIMD, p);
                check(ei == qn::DEC_OK && di == fi.raw, std::string("decode i420 from layout pair ") + qn::mode_name(p));
                check(en == qn::DEC_OK && dn == fn.raw, std::string("decode nv12 from layout pair ") + qn::mode_name(p));
                check(i420_to_nv12(di, fi.w, fi.h) == dn && nv12_to_i420(dn, fn.w, fn.h) == di,
                      std::string("decoded layout conversion ") + qn::mode_name(p));
            }
        }
        std::printf("[layout] conversion done (checks %d fail %d)\n", g_checks, g_fail);
        std::fflush(stdout);
    }

    // 7) Slice alignment hint + header/mutation error tests + strict prefixes.
    {
        Frame f; f.w = 64; f.h = 64; f.fmt = F_NV12; fill_frame(f, 1);
        for (int p = 0; p < qn::MODE_COUNT; ++p) {
            const std::vector<uint8_t> good = encode_checked(f, p, std::string("errors-good/") + qn::mode_name(p));
            std::vector<uint8_t> dec(f.raw.size(), 0xCCu);
            auto expect = [&](const std::vector<uint8_t>& bad, int mode, int want, const std::string& what) {
                const int e = qn::decode_frame(f.fmt, bad.data(), bad.size(), dec.data(), dec.size(), f.w, f.h, qn::UNPACK_SIMD, mode);
                check(e == want, "error " + what + "/" + qn::mode_name(mode) + " got=" + qn::status_name(e) + " want=" + qn::status_name(want));
            };
            check(qn::decode_frame(f.fmt, good.data(), good.size(), dec.data(), dec.size(), f.w, f.h, qn::UNPACK_SIMD, p) == qn::DEC_OK,
                  "error baseline good " + std::string(qn::mode_name(p)));
            { std::vector<uint8_t> b = good; b[0] ^= 1; expect(b, p, qn::DEC_ERR_MAGIC, "magic"); }
            { std::vector<uint8_t> b = good; b[4] = 2; expect(b, p, qn::DEC_ERR_VERSION, "version"); }
            { std::vector<uint8_t> b = good; b[5] = 0; expect(b, p, qn::DEC_ERR_FORMAT, "model"); }
            { std::vector<uint8_t> b = good; b[6] = 0; expect(b, p, qn::DEC_ERR_FORMAT, "sampling"); }
            { std::vector<uint8_t> b = good; b[7] = 1; expect(b, p, qn::DEC_ERR_FORMAT, "alpha"); }
            { std::vector<uint8_t> b = good; b[16] &= (uint8_t)~0x04u; expect(b, p, qn::DEC_ERR_FORMAT, "no diff2 flag"); }
            { std::vector<uint8_t> b = good; b[18] ^= 0x02u; expect(b, p, qn::DEC_ERR_FORMAT, "no hybrid family bit"); }
            { std::vector<uint8_t> b = good; b[16] |= 0x01u; expect(b, p, qn::DEC_ERR_FORMAT, "extra dict flag"); }
            { std::vector<uint8_t> b = good; b[18] ^= 0x08u; expect(b, p, qn::DEC_ERR_FORMAT, "toggled mask bit"); }
            { std::vector<uint8_t> b = good; b[19] ^= 0x80u; expect(b, p, qn::DEC_ERR_FORMAT, "unknown high flag"); }
            { std::vector<uint8_t> b = good; b[18] ^= 0x04u; expect(b, p, qn::DEC_ERR_FORMAT, "toggled grouped flag"); }
            { std::vector<uint8_t> b = good; b[19] ^= 0x08u; expect(b, p, qn::DEC_ERR_FORMAT, "toggled groupraw flag"); }
            { // prototype / lean / shared-tag flags words must be rejected.
                std::vector<uint8_t> b = good;
                const uint32_t proto = 4u;
                b[16] = (uint8_t)proto; b[17] = 0; b[18] = 0; b[19] = 0;
                expect(b, p, qn::DEC_ERR_FORMAT, "prototype flags");
                b = good; const uint32_t lean = 23556u;
                b[16] = (uint8_t)lean; b[17] = (uint8_t)(lean >> 8); b[18] = (uint8_t)(lean >> 16); b[19] = (uint8_t)(lean >> 24);
                expect(b, p, qn::DEC_ERR_FORMAT, "lean flags");
                b = good; const uint32_t shared = 0x1804u;
                b[16] = (uint8_t)shared; b[17] = (uint8_t)(shared >> 8); b[18] = (uint8_t)(shared >> 16); b[19] = (uint8_t)(shared >> 24);
                expect(b, p, qn::DEC_ERR_FORMAT, "shared-tag flags");
            }
            { std::vector<uint8_t> b = good; b[21] = (qn::mode_grouped(p) ? 0 : 6); expect(b, p, qn::DEC_ERR_FORMAT, "group_n"); }
            { std::vector<uint8_t> b = good; b[22] = 1; expect(b, p, qn::DEC_ERR_CORRUPT, "reserved22"); }
            { std::vector<uint8_t> b = good; b[23] = 1; expect(b, p, qn::DEC_ERR_CORRUPT, "reserved23"); }
            { std::vector<uint8_t> b = good; b[28] = 1; expect(b, p, qn::DEC_ERR_CORRUPT, "reserved28"); }
            { std::vector<uint8_t> b = good; b[31] = 1; expect(b, p, qn::DEC_ERR_CORRUPT, "reserved31"); }
            { std::vector<uint8_t> b = good; b[24] ^= 1; expect(b, p, qn::DEC_ERR_CORRUPT, "full_blocks"); }
            { std::vector<uint8_t> b = good; b[8] ^= 1; expect(b, p, qn::DEC_ERR_DIMENSION, "header width"); }
            { std::vector<uint8_t> b = good; b[12] ^= 1; expect(b, p, qn::DEC_ERR_DIMENSION, "header height"); }
            { std::vector<uint8_t> b = good; b[20] = 1; expect(b, p, qn::DEC_ERR_FORMAT, "odd slice_rows"); }
            { std::vector<uint8_t> b = good; b[20] = 3; expect(b, p, qn::DEC_ERR_FORMAT, "odd slice_rows 3"); }
            { std::vector<uint8_t> b = good; b.push_back(0u); expect(b, p, qn::DEC_ERR_TRAILING, "trailing"); }
            // slice_rows values that are even: payload identical, stream decodes.
            for (uint32_t sr = 2; sr <= 32; sr += 2) {
                std::vector<uint8_t> out(good.size(), 0xA5u); size_t n = 0;
                std::vector<uint8_t> tmp(good.size() + 16u, 0x5Au);
                const int es = qn::encode_frame(f.fmt, f.raw.data(), f.w, f.h, tmp.data(), tmp.size(), &n, p, sr);
                bool ok = es == qn::DEC_OK && n == good.size();
                if (ok) {
                    tmp.resize(n);
                    ok = tmp[20] == (uint8_t)sr;
                    for (size_t i = 0; i < n && ok; ++i) if (i != 20 && tmp[i] != good[i]) ok = false;
                }
                check(ok, "slice_rows accepted/identical " + std::to_string(sr) + "/" + qn::mode_name(p));
                if (ok) decode_both(f, tmp, p, "slice_rows/" + std::to_string(sr) + "/" + qn::mode_name(p), false);
            }
            for (uint32_t sr = 1; sr <= 3; sr += 2) {
                size_t n = 0;
                std::vector<uint8_t> tmp(good.size() + 16u, 0x5Au);
                const int es = qn::encode_frame(f.fmt, f.raw.data(), f.w, f.h, tmp.data(), tmp.size(), &n, p, sr);
                check(es == qn::DEC_ERR_FORMAT, "odd slice_rows encode rejected " + std::to_string(sr) + "/" + qn::mode_name(p));
            }
            // NULL / argument / bad mode / zero dims.
            check(qn::decode_frame(f.fmt, good.data(), good.size(), nullptr, dec.size(), f.w, f.h, qn::UNPACK_SIMD, p) == qn::DEC_ERR_ARGUMENT,
                  "null dst " + std::string(qn::mode_name(p)));
            check(qn::decode_frame(f.fmt, nullptr, good.size(), dec.data(), dec.size(), f.w, f.h, qn::UNPACK_SIMD, p) == qn::DEC_ERR_ARGUMENT,
                  "null src " + std::string(qn::mode_name(p)));
            check(qn::decode_frame(f.fmt, good.data(), good.size(), dec.data(), dec.size(), f.w, 0, qn::UNPACK_SIMD, p) == qn::DEC_ERR_DIMENSION,
                  "zero height decode " + std::string(qn::mode_name(p)));
            check(qn::decode_frame(f.fmt, good.data(), good.size(), dec.data(), dec.size(), f.w, f.h, 9, p) == qn::DEC_ERR_ARGUMENT,
                  "bad unpack " + std::string(qn::mode_name(p)));
            check(qn::decode_frame(qn::LAYOUT_I420 + qn::LAYOUT_NV12, good.data(), good.size(), dec.data(), dec.size(), f.w, f.h, qn::UNPACK_SIMD, p) == qn::DEC_ERR_ARGUMENT,
                  "bad layout " + std::string(qn::mode_name(p)));
            size_t nn = 0; std::vector<uint8_t> tmp2(good.size() + 16u, 0u);
            check(qn::encode_frame(f.fmt, nullptr, f.w, f.h, tmp2.data(), tmp2.size(), &nn, p) == qn::DEC_ERR_ARGUMENT, "encode null src " + std::string(qn::mode_name(p)));
            check(qn::encode_frame(f.fmt, f.raw.data(), f.w, f.h, nullptr, 0, &nn, p) == qn::DEC_ERR_ARGUMENT, "encode null dst " + std::string(qn::mode_name(p)));
            check(qn::encode_frame(f.fmt, f.raw.data(), 0, f.h, tmp2.data(), tmp2.size(), &nn, p) == qn::DEC_ERR_DIMENSION, "encode zero w " + std::string(qn::mode_name(p)));
            check(qn::encode_frame(f.fmt, f.raw.data(), f.w, f.h, tmp2.data(), tmp2.size(), &nn, 99) == qn::DEC_ERR_UNSUPPORTED, "encode bad mode " + std::string(qn::mode_name(p)));
            check(qn::decode_frame(f.fmt, good.data(), good.size(), dec.data(), dec.size(), f.w, f.h, qn::UNPACK_SIMD, 99) == qn::DEC_ERR_UNSUPPORTED,
                  "decode bad mode " + std::string(qn::mode_name(p)));
        }
        std::printf("[errors-header] done (checks %d fail %d)\n", g_checks, g_fail);
        std::fflush(stdout);

        // Payload corruption for grouped / ungrouped forms on 32x2 fixtures.
        {
            Frame rraw; rraw.w = 32; rraw.h = 2; rraw.fmt = F_NV12; fill_frame(rraw, 5);
            Frame rr4; rr4.w = 32; rr4.h = 2; rr4.fmt = F_NV12; fill_frame(rr4, 3); // all DIFF4
            Frame rr10; rr10.w = 32; rr10.h = 2; rr10.fmt = F_NV12; fill_frame(rr10, 4); // all DIFF5
            auto expect_frame = [&](const Frame& fr, const std::vector<uint8_t>& bad, int mode, int want, const std::string& what) {
                std::vector<uint8_t> d(fr.raw.size(), 0xCCu);
                const int e = qn::decode_frame(fr.fmt, bad.data(), bad.size(), d.data(), d.size(), fr.w, fr.h, qn::UNPACK_SIMD, mode);
                check(e == want, "payload-error " + what + " got=" + qn::status_name(e) + " want=" + qn::status_name(want));
            };
            const std::vector<uint8_t> raw245 = encode_checked(rraw, qn::MODE_SHARED245, "payload-error/raw245");
            const std::vector<uint8_t> raw245r = encode_checked(rraw, qn::MODE_SHARED245RAW, "payload-error/raw245r");
            const std::vector<uint8_t> r4 = encode_checked(rr4, qn::MODE_SHARED245, "payload-error/r4");
            const std::vector<uint8_t> r10 = encode_checked(rr10, qn::MODE_BASE245, "payload-error/r10");
            const std::vector<uint8_t> r10s = encode_checked(rr10, qn::MODE_SHARED245, "payload-error/r10s");
            // Invalid group header values in a mixed group position.
            { std::vector<uint8_t> b = raw245; b[32] = 0x03; expect_frame(rraw, b, qn::MODE_SHARED245, qn::DEC_ERR_CORRUPT, "group header 0x03"); }
            { std::vector<uint8_t> b = raw245; b[32] = 0xFF; expect_frame(rraw, b, qn::MODE_SHARED245, qn::DEC_ERR_CORRUPT, "group header 0xFF"); }
            // GROUP_RAW in a stream whose header does not allow it (rewrite flags to shared245, then decode as shared245).
            {
                std::vector<uint8_t> b = raw245r;
                const uint32_t fl = qn::stream_flags(qn::MODE_SHARED245);
                b[16] = (uint8_t)fl; b[17] = (uint8_t)(fl >> 8); b[18] = (uint8_t)(fl >> 16); b[19] = (uint8_t)(fl >> 24);
                expect_frame(rraw, b, qn::MODE_SHARED245, qn::DEC_ERR_CORRUPT, "GROUP_RAW without groupraw flag");
            }
            // Opening the groupraw flag on a shared245 stream must still decode.
            {
                std::vector<uint8_t> b = raw245;
                const uint32_t fl = qn::stream_flags(qn::MODE_SHARED245RAW);
                b[16] = (uint8_t)fl; b[17] = (uint8_t)(fl >> 8); b[18] = (uint8_t)(fl >> 16); b[19] = (uint8_t)(fl >> 24);
                std::vector<uint8_t> d(rraw.raw.size(), 0xCCu), dv(rraw.raw.size(), 0xCCu);
                const int es = qn::decode_frame(rraw.fmt, b.data(), b.size(), d.data(), d.size(), rraw.w, rraw.h, qn::UNPACK_SCALAR, qn::MODE_SHARED245RAW);
                const int ev = qn::decode_frame(rraw.fmt, b.data(), b.size(), dv.data(), dv.size(), rraw.w, rraw.h, qn::UNPACK_SIMD, qn::MODE_SHARED245RAW);
                check(es == qn::DEC_OK && d == rraw.raw && ev == qn::DEC_OK && dv == rraw.raw, "opened groupraw flag accepts mixed-only stream");
            }
            // DIFF5 tag in a {2,4} stream: relabel header to base24 and decode with base24.
            {
                std::vector<uint8_t> b = r10;
                const uint32_t fl = qn::stream_flags(qn::MODE_BASE24);
                b[16] = (uint8_t)fl; b[17] = (uint8_t)(fl >> 8); b[18] = (uint8_t)(fl >> 16); b[19] = (uint8_t)(fl >> 24);
                expect_frame(rr10, b, qn::MODE_BASE24, qn::DEC_ERR_CORRUPT, "DIFF5 tag rejected under mask 24");
            }
            // Invalid tags in a mixed group (header at 32, first tag at 33).
            for (int k = 0; k < 5; ++k) {
                const uint8_t badtags[5] = {0x04, 0x05, 0x06, 0x08, 0x40};
                std::vector<uint8_t> b = r10s; // shared245: r10 -> mixed group at 32, first tag at 33 (0x07)
                check(b.size() > 33u && b[32] == qn::GROUP_MIXED && b[33] == qn::TAG_DIFF5, "payload-error r10s layout");
                b[33] = badtags[k];
                expect_frame(rr10, b, qn::MODE_SHARED245, qn::DEC_ERR_CORRUPT, "invalid tag 0x" + std::to_string(badtags[k]));
            }
            // Invalid tag in a base stream (tag at 32).
            {
                std::vector<uint8_t> b = r10; b[32] = 0x08;
                expect_frame(rr10, b, qn::MODE_BASE245, qn::DEC_ERR_CORRUPT, "DIFF6 tag invalid");
            }
            // Truncated group payloads: cut one byte from the 48-byte group body
            // and from a groupraw body.
            {
                std::vector<uint8_t> b = r4; b.erase(b.begin() + 60); // inside first 48-byte body (32+1+...)
                std::vector<uint8_t> d(rr4.raw.size(), 0xCCu);
                const int e = qn::decode_frame(rr4.fmt, b.data(), b.size(), d.data(), d.size(), rr4.w, rr4.h, qn::UNPACK_SIMD, qn::MODE_SHARED245);
                check(e == qn::DEC_ERR_TRUNCATED, "truncated group diff4 body got=" + std::string(qn::status_name(e)));
            }
            std::printf("[errors-payload] done (checks %d fail %d)\n", g_checks, g_fail);
            std::fflush(stdout);
        }

        // Strict prefixes: every cut 32..size-1 rejected by both unpackers
        // with the same status code.
        {
            struct PC { uint32_t w, h; int fmt; int pat; int mode; };
            const PC pcs[] = {
                {64, 64, F_NV12, 1, qn::MODE_BASE24}, {64, 64, F_NV12, 1, qn::MODE_SHARED24},
                {64, 64, F_NV12, 1, qn::MODE_BASE245}, {64, 64, F_NV12, 1, qn::MODE_SHARED245},
                {64, 64, F_NV12, 1, qn::MODE_SHARED245RAW}, {37, 19, F_I420, 1, qn::MODE_SHARED245},
                {33, 3, F_NV12, 3, qn::MODE_SHARED245RAW}, {32, 2, F_NV12, 4, qn::MODE_SHARED245},
                {32, 2, F_NV12, 5, qn::MODE_SHARED245RAW}, {17, 1, F_I420, 2, qn::MODE_SHARED24RAW}
            };
            std::size_t bad_prefix = 0, prefix_cases = 0, code_mismatch = 0;
            for (std::size_t pi = 0; pi < sizeof(pcs) / sizeof(pcs[0]); ++pi) {
                Frame fr; fr.w = pcs[pi].w; fr.h = pcs[pi].h; fr.fmt = pcs[pi].fmt; fill_frame(fr, pcs[pi].pat);
                const std::vector<uint8_t> good = encode_checked(fr, pcs[pi].mode, "prefix/" + std::to_string(pi));
                for (std::size_t cut = 32; cut < good.size(); ++cut) {
                    std::vector<uint8_t> d1(fr.raw.size(), 0xCCu), d2(fr.raw.size(), 0xCCu);
                    const int e1 = qn::decode_frame(fr.fmt, good.data(), cut, d1.data(), d1.size(), fr.w, fr.h, qn::UNPACK_SCALAR, pcs[pi].mode);
                    const int e2 = qn::decode_frame(fr.fmt, good.data(), cut, d2.data(), d2.size(), fr.w, fr.h, qn::UNPACK_SIMD, pcs[pi].mode);
                    prefix_cases += 2;
                    if (e1 == qn::DEC_OK) bad_prefix++;
                    if (e2 == qn::DEC_OK) bad_prefix++;
                    if (e1 != e2) code_mismatch++;
                }
            }
            check(bad_prefix == 0, "all strict prefixes rejected (" + std::to_string(bad_prefix) + " of " + std::to_string(prefix_cases) + ")");
            check(code_mismatch == 0, "scalar/simd prefix status codes agree (mismatch=" + std::to_string(code_mismatch) + ")");
            std::printf("[prefixes] cases=%zu bad=%zu mismatch=%zu\n", prefix_cases, bad_prefix, code_mismatch);
            std::fflush(stdout);
        }
    }

    // 8) Strict single-pass Writer / capacity behaviour.
    {
        Frame f; f.w = 64; f.h = 64; f.fmt = F_NV12; fill_frame(f, 1);
        const std::vector<uint8_t> ref = encode_checked(f, qn::MODE_SHARED245, "writer-ref");
        const size_t n = ref.size();
        {
            std::vector<uint8_t> buf(n + 16u, 0xA5u); size_t nn = 999;
            const int e = qn::encode_frame(f.fmt, f.raw.data(), f.w, f.h, buf.data(), 40u, &nn, qn::MODE_SHARED245);
            bool ok = e == qn::DEC_ERR_CAPACITY && nn == 0u;
            if (ok) {
                for (size_t i = 0; i < 32u; ++i) if (buf[i] != ref[i]) { ok = false; break; }
                for (size_t i = 40u; i < buf.size(); ++i) if (buf[i] != 0xA5u) { ok = false; break; }
            }
            check(ok, "Writer cap=40: header prefix matches, no writes at/after cap");
        }
        {
            std::vector<uint8_t> buf(64, 0xA5u); size_t nn = 999;
            const int e = qn::encode_frame(f.fmt, f.raw.data(), f.w, f.h, buf.data(), 31u, &nn, qn::MODE_SHARED245);
            bool untouched = e == qn::DEC_ERR_CAPACITY;
            for (size_t i = 0; i < buf.size(); ++i) if (buf[i] != 0xA5u) untouched = false;
            check(untouched, "Writer cap=31: capacity error, nothing written");
        }
        {
            std::vector<uint8_t> buf(n + 8u, 0x5Au); size_t nn = 0;
            const int e = qn::encode_frame(f.fmt, f.raw.data(), f.w, f.h, buf.data(), n, &nn, qn::MODE_SHARED245);
            bool ok = e == qn::DEC_OK && nn == n && std::memcmp(buf.data(), ref.data(), n) == 0;
            for (size_t i = n; i < buf.size(); ++i) if (buf[i] != 0x5Au) ok = false;
            check(ok, "Writer cap=actual: success, identical stream, tail untouched");
        }
        {
            // For the grouped mode with all-mixed groups, actual + groups == bound;
            // capacity exactly at the worst-case upper bound must also work.
            const size_t bound = qn::encode_bound(f.w, f.h, qn::MODE_SHARED245);
            std::vector<uint8_t> buf(bound, 0xA5u); size_t nn = 0;
            const int e = qn::encode_frame(f.fmt, f.raw.data(), f.w, f.h, buf.data(), bound, &nn, qn::MODE_SHARED245);
            check(e == qn::DEC_OK && nn == n && bound >= n, "Writer bound capacity success");
        }
        std::printf("[writer] done (checks %d fail %d)\n", g_checks, g_fail);
        std::fflush(stdout);
    }

    // 9) Page-guard runs (input immediately before a PROT_NONE page).
#if defined(__linux__)
    {
        struct GC { uint32_t w, h; int fmt; int pat; const char* name; };
        const GC gcs[] = {
            {64, 64, F_NV12, 1, "64x64-mixed"}, {37, 19, F_I420, 2, "37x19-mixed"},
            {32, 2, F_NV12, 3, "32x2-diff4"}, {32, 2, F_NV12, 4, "32x2-diff5-raw"},
            {32, 2, F_NV12, 5, "32x2-raw"}, {17, 1, F_NV12, 2, "17x1-tail"}
        };
        for (std::size_t gi = 0; gi < sizeof(gcs) / sizeof(gcs[0]); ++gi) {
            Frame f; f.w = gcs[gi].w; f.h = gcs[gi].h; f.fmt = gcs[gi].fmt; fill_frame(f, gcs[gi].pat);
            for (int p = 0; p < qn::MODE_COUNT; ++p) {
                guarded_roundtrip(f, p, std::string("guard/") + gcs[gi].name + "/" + qn::mode_name(p));
            }
        }
        std::printf("[guard] done (checks %d fail %d)\n", g_checks, g_fail);
        std::fflush(stdout);
    }
#endif

    std::printf("hybrid_codec_test: %d checks, %d failures\n", g_checks, g_fail);
    return g_fail == 0 ? 0 : 1;
}
