// Correctness / validation suite for the round-6 headerless shared-tag codec.
// The syntax has no group header byte: only at the first block position of a
// complete 32x2 (six-block) scan group may the reserved tag TAG_GROUP_DIFF4
// (0x10) appear; it means all six blocks are DIFF4 and is followed by 48 B of
// payload.  TAG_GROUP_RAW (0x11, 96 B payload) is allowed only when the
// sharedraw flag bit 21 is set.  Ordinary first tags decode block 0 normally,
// mixed and incomplete groups carry zero extra bytes.
//
// Covers: an independent reference encoder (bit-by-bit packing plus its own
// header/group decisions), an independent stream scanner, exact single-group
// byte counts and tier boundaries, exhaustive small geometry, named odd/tail
// sizes, generated 1024^2 fixtures and real win_img28 with locked bytes,
// NV12/I420 layout conversion, reserved-tag illegal-position rejection,
// rejection of old round-4 group-header streams, header/payload corruption,
// every strict truncated prefix, capacity/Writer behaviour, total_tags
// semantics and mmap PROT_NONE page-guard runs.
#include "qn_hless_decode.hpp"
#include "qn_hless_encode.hpp"
#include "../shared-hybrid/qn_hybrid_encode.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "qoypp_bench_image.hpp"

#if defined(__linux__)
#include <sys/mman.h>
#include <unistd.h>
#endif

namespace {
namespace qn = qnhless;
namespace qo = qnhybrid;

// Encoder staging budget: one BlockRec (tag + max 16 B payload = 18 B) per
// member of the current scan group -> 6 * 18 = 108 B on the stack.
static_assert(sizeof(qn::detail::BlockRec) == 18, "BlockRec is 18 bytes");
static_assert(sizeof(qn::detail::BlockRec) * 6 == 108, "one scan group stages 108 bytes");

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

// Deterministic block generator (same style as the earlier round suites):
// per-block pattern choice covering RUN, DIFF2, DIFF4, DIFF5/RAW boundaries,
// block copies and row copies.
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
// (all DIFF4); 4: +10 residual ramp (all DIFF5 under {2,4,5}); 5: uniform
// random (all RAW).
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
// Independent reference model: geometry, headerless grouping, bit-by-bit
// payload packing.  Nothing here calls the codec's encoder or scanner.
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
    uint64_t groups = 0, g_mixed = 0, g_diff4 = 0, g_raw = 0;
    uint64_t ordinary_tags = 0, shared_tags = 0, total_tags = 0;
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

void ref_acc_tag(RefStats& st, uint8_t tag) {
    st.full++;
    if (tag == qn::TAG_RUN) st.run++;
    else if (tag == qn::TAG_DIFF2) st.t2++;
    else if (tag == qn::TAG_DIFF4) st.t4++;
    else if (tag == qn::TAG_DIFF5) st.t5++;
    else st.raw++;
}

void ref_gather(const Frame& f, int which, uint32_t gy, uint32_t gx, uint8_t* dst) {
    const uint32_t W = f.w, H = f.h;
    (void)H;
    const uint32_t cw = (W + 1u) / 2u, ch = (f.h + 1u) / 2u;
    const size_t ys = (size_t)W * f.h, cs = (size_t)cw * ch;
    const uint8_t* yp = f.raw.data();
    const uint8_t* up = yp + ys;
    const uint8_t* vp = (f.fmt == F_I420) ? (up + cs) : nullptr;
    if (which < 4) {
        const uint32_t row = gy * 2u + (which >= 2 ? 1u : 0u);
        const uint32_t x = gx * 32u + ((which & 1) ? 16u : 0u);
        std::memcpy(dst, yp + (size_t)row * W + x, 16);
    } else {
        const uint32_t cx = gx * 16u;
        for (uint32_t i = 0; i < 16; ++i) {
            if (f.fmt == F_I420) dst[i] = (which == 4 ? up : vp)[(size_t)gy * cw + cx + i];
            else dst[i] = up[(size_t)gy * cw * 2u + (size_t)(cx + i) * 2u + (which == 4 ? 0u : 1u)];
        }
    }
}

std::vector<uint8_t> ref_encode(const Frame& f, int mode, RefStats& st) {
    st = RefStats();
    const int mask = qn::mode_mask(mode);
    const bool hl = qn::mode_headerless(mode);
    const bool sharedraw = qn::mode_sharedraw(mode);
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
                           (hl ? (1u << 20) : 0u) | (sharedraw ? (1u << 21) : 0u);
    hdr[16] = (uint8_t)(flags & 255); hdr[17] = (uint8_t)((flags >> 8) & 255);
    hdr[18] = (uint8_t)((flags >> 16) & 255); hdr[19] = (uint8_t)((flags >> 24) & 255);
    hdr[21] = hl ? 6u : 0u;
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
                ref_acc_tag(st, b.tag);
                st.ordinary_tags++; st.total_tags++;
                out.push_back(b.tag);
                out.insert(out.end(), b.payload.begin(), b.payload.end());
            };
            if (hl && complete) {
                // Headerless shared-tag decision: classify all six, then pick
                // 0x10 (all DIFF4) / 0x11 (all RAW if enabled) / plain six.
                uint8_t blobs[6][16];
                for (int k = 0; k < 6; ++k) ref_gather(f, k, gy, gx, blobs[k]);
                RefBlock recs[6];
                recs[0] = ref_classify(blobs[0], lY0, mask);
                recs[1] = ref_classify(blobs[1], lY0, mask);
                recs[2] = ref_classify(blobs[2], lY1, mask);
                recs[3] = ref_classify(blobs[3], lY1, mask);
                recs[4] = ref_classify(blobs[4], lU, mask);
                recs[5] = ref_classify(blobs[5], lV, mask);
                bool all4 = true, allraw = true;
                for (int k = 0; k < 6; ++k) {
                    ref_acc_tag(st, recs[k].tag);
                    if (recs[k].tag != qn::TAG_DIFF4) all4 = false;
                    if (recs[k].tag != qn::TAG_RAW) allraw = false;
                }
                st.groups++;
                if (all4) {
                    st.g_diff4++; st.shared_tags++; st.total_tags++;
                    out.push_back(qn::TAG_GROUP_DIFF4);
                    for (int k = 0; k < 6; ++k) out.insert(out.end(), recs[k].payload.begin(), recs[k].payload.end());
                } else if (sharedraw && allraw) {
                    st.g_raw++; st.shared_tags++; st.total_tags++;
                    out.push_back(qn::TAG_GROUP_RAW);
                    for (int k = 0; k < 6; ++k) out.insert(out.end(), recs[k].payload.begin(), recs[k].payload.end());
                } else {
                    st.g_mixed++;
                    for (int k = 0; k < 6; ++k) {
                        out.push_back(recs[k].tag);
                        out.insert(out.end(), recs[k].payload.begin(), recs[k].payload.end());
                        st.ordinary_tags++; st.total_tags++;
                    }
                }
                continue;
            }
            if (l0 == 16u) {
                uint8_t b[16]; ref_gather(f, 0, gy, gx, b); emit_block(b, 16u, lY0);
            } else emit_block(yp + (size_t)(gy * 2u) * W + x0, l0, lY0);
            if (l1 != 0u) {
                if (l1 == 16u) {
                    uint8_t b[16]; ref_gather(f, 1, gy, gx, b); emit_block(b, 16u, lY0);
                } else emit_block(yp + (size_t)(gy * 2u) * W + x0 + 16u, l1, lY0);
            }
            if (lower) {
                if (l0 == 16u) {
                    uint8_t b[16]; ref_gather(f, 2, gy, gx, b); emit_block(b, 16u, lY1);
                } else emit_block(yp + (size_t)(gy * 2u + 1u) * W + x0, l0, lY1);
                if (l1 != 0u) {
                    if (l1 == 16u) {
                        uint8_t b[16]; ref_gather(f, 3, gy, gx, b); emit_block(b, 16u, lY1);
                    } else emit_block(yp + (size_t)(gy * 2u + 1u) * W + x0 + 16u, l1, lY1);
                }
            }
            if (lc != 0u) {
                if (lc == 16u) {
                    uint8_t bu[16], bv[16];
                    ref_gather(f, 4, gy, gx, bu); ref_gather(f, 5, gy, gx, bv);
                    emit_block(bu, 16u, lU);
                    emit_block(bv, 16u, lV);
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
// Independent stream scanner for the headerless syntax.
// ---------------------------------------------------------------------------
struct ScanStats {
    uint64_t full = 0, run = 0, t2 = 0, t4 = 0, t5 = 0, raw = 0;
    uint64_t tail_blocks = 0, tail_samples = 0;
    uint64_t groups = 0, g_mixed = 0, g_diff4 = 0, g_raw = 0;
    uint64_t ordinary_tags = 0, shared_tags = 0, total_tags = 0;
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
    const bool hl = qn::mode_headerless(mode);
    const bool sharedraw = qn::mode_sharedraw(mode);
    if (s[21] != (hl ? 6u : 0u)) { err = "group_n"; return false; }
    const int mask = qn::mode_mask(mode);
    const uint8_t* p = s.data() + 32u;
    const uint8_t* const end = s.data() + s.size();
    auto tagged = [&]() -> bool {
        if (p >= end) { err = "tag truncated"; return false; }
        const uint8_t t = *p++;
        st.full++; st.ordinary_tags++; st.total_tags++;
        if (t == qn::TAG_RUN) { st.run++; return true; }
        if (t == qn::TAG_DIFF2) { if (end - p < 4) { err = "t2"; return false; } st.t2++; p += 4; return true; }
        if (t == qn::TAG_DIFF4) { if (end - p < 8) { err = "t4"; return false; } st.t4++; p += 8; return true; }
        if (t == qn::TAG_RAW) { if (end - p < 16) { err = "raw"; return false; } st.raw++; p += 16; return true; }
        if (t == qn::TAG_DIFF5) {
            if (!(mask & 0x08)) { err = "t5 disabled"; return false; }
            if (end - p < 10) { err = "t5"; return false; }
            st.t5++; p += 10; return true;
        }
        err = "bad tag 0x" + std::to_string((unsigned)t);
        return false;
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
            if (hl && complete) {
                if (p >= end) { err = "group tag missing"; return false; }
                const uint8_t t = *p;
                if (t == qn::TAG_GROUP_DIFF4) {
                    if ((size_t)(end - p) < 49u) { err = "shared diff4 payload"; return false; }
                    p += 49u; st.full += 6u; st.t4 += 6u; st.g_diff4++; st.groups++;
                    st.shared_tags++; st.total_tags++;
                    continue;
                }
                if (t == qn::TAG_GROUP_RAW) {
                    if (!sharedraw) { err = "shared raw tag without flag"; return false; }
                    if ((size_t)(end - p) < 97u) { err = "shared raw payload"; return false; }
                    p += 97u; st.full += 6u; st.raw += 6u; st.g_raw++; st.groups++;
                    st.shared_tags++; st.total_tags++;
                    continue;
                }
                st.g_mixed++; st.groups++;
                for (int k = 0; k < 6; ++k) if (!tagged()) return false;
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
           a.g_raw == b.g_raw && a.ordinary_tags == b.ordinary_tags && a.shared_tags == b.shared_tags &&
           a.total_tags == b.total_tags;
}

// Encode with sentinel guarding, header checks and independent-model equality.
std::vector<uint8_t> encode_checked(const Frame& f, int mode, const std::string& label,
                                    ScanStats* scan_out = nullptr) {
    const size_t bound = qn::encode_bound(f.w, f.h, mode);
    uint64_t rfull = 0, rgroups = 0;
    ref_geometry(f.w, f.h, rfull, rgroups);
    // Headerless syntax adds no per-group byte, so the bound equals the
    // per-block bound 32 + raw_bytes + full_blocks.
    const size_t want_bound = 32u + f.raw.size() + (size_t)rfull;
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
    check(out[21] == (qn::mode_headerless(mode) ? 6u : 0u), "header group_n " + label);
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
    if (sok) {
        check(stats_equal(sst, rst), "independent stats " + label);
        // group_n is 6 exactly when the headerless family flag is set
        check((out[21] == 6u) == qn::mode_headerless(mode), "group_n matches flags " + label);
    }
    if (scan_out) *scan_out = sst;
    return out;
}

int decode_both(const Frame& f, const std::vector<uint8_t>& s, int mode, const std::string& label,
                uint32_t expected_tags, bool check_cap = true) {
    int es = qn::DEC_OK;
    for (int u = 0; u < 2; ++u) {
        std::vector<uint8_t> d(f.raw.size(), 0xCCu);
        uint32_t tt = 0xDEADBEEFu;
        const int e = qn::decode_frame(f.fmt, s.data(), s.size(), d.data(), d.size(), f.w, f.h,
                                       u == 0 ? qn::UNPACK_SCALAR : qn::UNPACK_SIMD, mode, &tt);
        check(e == qn::DEC_OK && d == f.raw, std::string(u == 0 ? "scalar" : "simd") + " decode " + label +
              " " + qn::status_name(e));
        check(tt == expected_tags, std::string(u == 0 ? "scalar" : "simd") + " total_tags " + label +
              " got=" + std::to_string(tt) + " want=" + std::to_string(expected_tags));
        if (u == 0) es = e;
    }
    if (check_cap && f.raw.size() > 0) {
        std::vector<uint8_t> small(f.raw.size() - 1u, 0xCCu);
        uint32_t tt = 0xDEADBEEFu;
        const int ec = qn::decode_frame(f.fmt, s.data(), s.size(), small.data(), small.size(), f.w, f.h,
                                        qn::UNPACK_SIMD, mode, &tt);
        check(ec == qn::DEC_ERR_CAPACITY, "decode capacity " + label);
        check(tt == 0xDEADBEEFu, "capacity error leaves total_tags untouched " + label);
        bool untouched = true;
        for (size_t i = 0; i < small.size(); ++i) if (small[i] != 0xCCu) { untouched = false; break; }
        check(untouched, "decode capacity writes nothing " + label);
    }
    return es;
}

void verify_frame(const Frame& f, const std::string& tag) {
    std::vector<uint8_t> base_stream;
    for (int p = 0; p < qn::MODE_COUNT; ++p) {
        const std::string label = tag + "/" + fmt_name(f.fmt) + "/" + qn::mode_name(p);
        ScanStats st;
        const std::vector<uint8_t> s = encode_checked(f, p, label, &st);
        if (s.empty()) continue;
        uint64_t rfull = 0, rgroups = 0;
        ref_geometry(f.w, f.h, rfull, rgroups);
        check(st.full == rfull, "full block count identity " + label);
        check(st.run + st.t2 + st.t4 + st.t5 + st.raw == st.full, "tag count identity " + label);
        check(16u * st.full + st.tail_samples == f.raw.size(), "sample count identity " + label);
        if (qn::mode_headerless(p)) {
            check(st.groups == rgroups, "group count " + label);
            check(st.g_mixed + st.g_diff4 + st.g_raw == st.groups, "group category " + label);
            if (!qn::mode_sharedraw(p)) check(st.g_raw == 0, "shared RAW absent without flag " + label);
            check(st.total_tags == st.full - 5u * (st.g_diff4 + st.g_raw), "total_tags identity " + label);
            check(st.ordinary_tags == st.full - 6u * (st.g_diff4 + st.g_raw), "ordinary tags identity " + label);
            check(st.total_tags == st.ordinary_tags + st.shared_tags, "total_tags = ordinary + shared " + label);
            check(st.shared_tags == st.g_diff4 + st.g_raw, "shared tag count " + label);
        } else {
            check(st.groups == 0 && st.g_diff4 == 0 && st.g_raw == 0 && st.g_mixed == 0, "base has no groups " + label);
            check(st.total_tags == st.full && st.ordinary_tags == st.full, "base tags " + label);
        }
        if (p == qn::MODE_BASE245) base_stream = s;
        else if (!base_stream.empty()) {
            check(s.size() + 5u * (st.g_diff4 + st.g_raw) == base_stream.size(),
                  "bytes = base245 - 5*shared_groups " + label);
        }
        decode_both(f, s, p, label, (uint32_t)st.total_tags);
    }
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

void put32(std::vector<uint8_t>& b, size_t off, uint32_t v) {
    b[off] = (uint8_t)(v & 255u); b[off + 1] = (uint8_t)((v >> 8) & 255u);
    b[off + 2] = (uint8_t)((v >> 16) & 255u); b[off + 3] = (uint8_t)((v >> 24) & 255u);
}
uint32_t get32(const std::vector<uint8_t>& b, size_t off) {
    return (uint32_t)b[off] | ((uint32_t)b[off + 1] << 8) | ((uint32_t)b[off + 2] << 16) | ((uint32_t)b[off + 3] << 24);
}
// Payload equality ignores the 32-byte header (mode flags and group_n differ
// between per-block and headerless streams by design).
bool payload_equal(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b) {
    if (a.size() != b.size() || a.size() < 32u) return false;
    for (size_t i = 32u; i < a.size(); ++i) if (a[i] != b[i]) return false;
    return true;
}
// Re-label a stream with another mode's header flags (keeps payload bytes).
std::vector<uint8_t> as_mode(std::vector<uint8_t> b, int mode) {
    put32(b, 16, qn::stream_flags(mode));
    b[21] = qn::mode_headerless(mode) ? 6u : 0u;
    return b;
}
void expect_reject(const Frame& f, const std::vector<uint8_t>& s, int mode, const std::string& what) {
    for (int u = 0; u < 2; ++u) {
        std::vector<uint8_t> d(f.raw.size(), 0xCCu);
        uint32_t tt = 0xDEADBEEFu;
        const int e = qn::decode_frame(f.fmt, s.data(), s.size(), d.data(), d.size(), f.w, f.h,
                                       u == 0 ? qn::UNPACK_SCALAR : qn::UNPACK_SIMD, mode, &tt);
        check(e != qn::DEC_OK, what + " [" + qn::unpack_name(u) + "] unexpectedly " + qn::status_name(e));
        check(tt == 0xDEADBEEFu, what + " total_tags untouched on reject");
    }
}

void expect_code(const Frame& f, const std::vector<uint8_t>& s, int mode, int want, const std::string& what) {
    for (int u = 0; u < 2; ++u) {
        std::vector<uint8_t> d(f.raw.size(), 0xCCu);
        uint32_t tt = 0xDEADBEEFu;
        const int e = qn::decode_frame(f.fmt, s.data(), s.size(), d.data(), d.size(), f.w, f.h,
                                       u == 0 ? qn::UNPACK_SCALAR : qn::UNPACK_SIMD, mode, &tt);
        check(e == want, what + " [" + qn::unpack_name(u) + "] got=" + qn::status_name(e) + " want=" + qn::status_name(want));
        if (want != qn::DEC_OK) check(tt == 0xDEADBEEFu, what + " total_tags untouched on error");
    }
}

uint8_t residual_tag(int r) {
    if (r == 0) return qn::TAG_RUN;
    if (r >= -2 && r <= 1) return qn::TAG_DIFF2;
    if (r >= -8 && r <= 7) return qn::TAG_DIFF4;
    if (r >= -16 && r <= 15) return qn::TAG_DIFF5;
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

// 32x2 NV12 frame (one complete scan group) whose six blocks all carry
// residual r relative to the left predictor.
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

// 32x2 NV12: all-DIFF4 except the V block, which is DIFF2 (+1 residuals).
Frame mixed_one_diff2_frame() {
    Frame f = residual_frame(3);
    for (int i = 0; i < 16; ++i) f.raw[64u + 2u * (size_t)i + 1u] = (uint8_t)(i + 1);
    return f;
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
        else { raw.insert(raw.end(), li.uv.begin(), li.uv.end()); }
        return raw;
    }
    return std::vector<uint8_t>();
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

    // 1) One complete 32x2 group: exact syntax, tier boundaries, mixed group.
    {
        const int resids[] = {0, 1, 2, -1, -2, -3, 3, 7, 8, -8, -9, 15, 16, -16, -17, 127, -128};
        const int nr = (int)(sizeof(resids) / sizeof(resids[0]));
        for (int ri = 0; ri < nr; ++ri) {
            const int r = resids[ri];
            Frame f = residual_frame(r);
            const uint8_t want = residual_tag(r);
            const uint32_t plen = tag_payload_len(want);
            for (int m = 0; m < qn::MODE_COUNT; ++m) {
                const std::string label = "boundary-r" + std::to_string(r) + "/" + qn::mode_name(m);
                ScanStats st;
                const std::vector<uint8_t> s = encode_checked(f, m, label, &st);
                if (s.empty()) continue;
                const bool shared4 = qn::mode_headerless(m) && want == qn::TAG_DIFF4;
                const bool sharedraw = qn::mode_sharedraw(m) && want == qn::TAG_RAW;
                size_t want_size;
                if (shared4) want_size = 32u + 1u + 48u;
                else if (sharedraw) want_size = 32u + 1u + 96u;
                else want_size = 32u + 6u * (1u + plen);
                check(s.size() == want_size, label + " exact size got=" + std::to_string(s.size()) +
                      " want=" + std::to_string(want_size));
                const uint64_t hist = want == qn::TAG_RUN ? st.run : want == qn::TAG_DIFF2 ? st.t2 :
                                      want == qn::TAG_DIFF4 ? st.t4 : want == qn::TAG_DIFF5 ? st.t5 : st.raw;
                check(hist == 6u, label + " tag histogram");
                if (qn::mode_headerless(m)) {
                    check(st.groups == 1u, label + " groups");
                    check(st.g_diff4 == (shared4 ? 1u : 0u), label + " g_diff4");
                    check(st.g_raw == (sharedraw ? 1u : 0u), label + " g_raw");
                    check(st.total_tags == ((shared4 || sharedraw) ? 1u : 6u), label + " total_tags");
                } else {
                    check(st.groups == 0u && st.total_tags == 6u, label + " base tags");
                }
                const uint8_t first = shared4 ? qn::TAG_GROUP_DIFF4 : (sharedraw ? qn::TAG_GROUP_RAW : want);
                check(s[32] == first, label + " first payload byte");
            }
        }
        // Mixed group: five DIFF4 + one DIFF2 -> hl bytes identical to base.
        Frame f = mixed_one_diff2_frame();
        ScanStats sb, sh, shr;
        const std::vector<uint8_t> base = encode_checked(f, qn::MODE_BASE245, "mixed-diff2/base", &sb);
        const std::vector<uint8_t> hl = encode_checked(f, qn::MODE_HL245, "mixed-diff2/hl", &sh);
        const std::vector<uint8_t> hr = encode_checked(f, qn::MODE_HL245RAW, "mixed-diff2/hlraw", &shr);
        check(base.size() == 82u, "mixed group base bytes 82 got=" + std::to_string(base.size()));
        check(payload_equal(hl, base), "mixed group hl payload identical to base (no header byte)");
        check(payload_equal(hr, base), "mixed group hlraw payload identical to base (no header byte)");
        check(sh.g_mixed == 1u && sh.t2 == 1u && sh.t4 == 5u && sh.total_tags == 6u, "mixed group stats");
        check(sh.g_diff4 == 0u && shr.g_raw == 0u, "mixed group not shared");
        std::printf("[boundary] residuals=%d modes=%d checks=%d fail=%d\n", nr, (int)qn::MODE_COUNT, g_checks, g_fail);
    }

    // 2) Exhaustive small geometry (every W x H in a rectangle, both layouts).
    {
        uint64_t frames = 0;
        for (int fi = 0; fi < 2; ++fi) {
            const int F = fi == 0 ? F_NV12 : F_I420;
            for (uint32_t H = 1; H <= 6; ++H) {
                for (uint32_t W = 1; W <= 48; ++W) {
                    Frame f; f.w = W; f.h = H; f.fmt = F;
                    fill_frame(f, 1);
                    verify_frame(f, "exh/" + std::to_string(W) + "x" + std::to_string(H));
                    frames++;
                }
            }
        }
        std::printf("[exhaustive-mixed] frames=%llu checks=%d fail=%d\n",
                    (unsigned long long)frames, g_checks, g_fail);
        uint64_t frames2 = 0;
        for (int fi = 0; fi < 2; ++fi) {
            const int F = fi == 0 ? F_NV12 : F_I420;
            for (uint32_t H = 1; H <= 4; ++H) {
                for (uint32_t W = 1; W <= 40; ++W) {
                    Frame f; f.w = W; f.h = H; f.fmt = F;
                    fill_frame(f, 3);
                    verify_frame(f, "exh-ramp/" + std::to_string(W) + "x" + std::to_string(H));
                    frames2++;
                }
            }
        }
        std::printf("[exhaustive-ramp] frames=%llu checks=%d fail=%d\n",
                    (unsigned long long)frames2, g_checks, g_fail);
    }

    // 3) Named sizes x patterns x modes, both layouts.
    {
        struct Sz { uint32_t w, h; };
        const Sz sizes[] = {
            {1,1},{1,2},{2,1},{2,2},{3,2},{15,1},{16,1},{17,1},{31,2},{31,3},{32,2},{33,2},{33,3},
            {37,19},{47,3},{48,3},{63,5},{64,1},{64,64},{65,65},{96,3},{97,4},{127,5},{128,4},{280,175}
        };
        const int ns = (int)(sizeof(sizes) / sizeof(sizes[0]));
        for (int si = 0; si < ns; ++si) {
            for (int fi = 0; fi < 2; ++fi) {
                for (int pat = 0; pat <= 5; ++pat) {
                    Frame f; f.w = sizes[si].w; f.h = sizes[si].h; f.fmt = fi == 0 ? F_NV12 : F_I420;
                    fill_frame(f, pat);
                    verify_frame(f, "size/" + std::to_string(f.w) + "x" + std::to_string(f.h) +
                                "/p" + std::to_string(pat));
                }
            }
        }
        std::printf("[named-sizes] sizes=%d patterns=6 layouts=2 checks=%d fail=%d\n", ns, g_checks, g_fail);
    }

    // 4) Generated 1024^2 fixtures and real win_img28: locked bytes.
    {
        Frame photo = [] { Frame f; f.w = 1024; f.h = 1024; f.fmt = F_NV12; f.raw = generated_planar_frame("photo", F_NV12, 1024); return f; }();
        Frame photo_i = [] { Frame f; f.w = 1024; f.h = 1024; f.fmt = F_I420; f.raw = generated_planar_frame("photo", F_I420, 1024); return f; }();
        Frame ui = [] { Frame f; f.w = 1024; f.h = 1024; f.fmt = F_NV12; f.raw = generated_planar_frame("ui", F_NV12, 1024); return f; }();
        Frame grad = [] { Frame f; f.w = 1024; f.h = 1024; f.fmt = F_NV12; f.raw = generated_planar_frame("gradient", F_NV12, 1024); return f; }();
        Frame noise = [] { Frame f; f.w = 1024; f.h = 1024; f.fmt = F_NV12; f.raw = generated_planar_frame("noise", F_NV12, 1024); return f; }();
        struct Locked { const char* name; Frame* f; size_t bytes[3]; uint64_t g4; uint64_t graw; };
        const size_t photo_bytes[3] = {908650u, 846825u, 846825u};
        const size_t ui_bytes[3] = {290866u, 290866u, 290866u};
        const size_t grad_bytes[3] = {388228u, 388228u, 388228u};
        const size_t noise_bytes[3] = {1671200u, 1671200u, 1589280u};
        Locked locks[5] = {
            {"photo/nv12", &photo, {photo_bytes[0], photo_bytes[1], photo_bytes[2]}, 12365u, 0u},
            {"photo/i420", &photo_i, {photo_bytes[0], photo_bytes[1], photo_bytes[2]}, 12365u, 0u},
            {"ui/nv12", &ui, {ui_bytes[0], ui_bytes[1], ui_bytes[2]}, 0u, 0u},
            {"gradient/nv12", &grad, {grad_bytes[0], grad_bytes[1], grad_bytes[2]}, 0u, 0u},
            {"noise/nv12", &noise, {noise_bytes[0], noise_bytes[1], noise_bytes[2]}, 0u, 16384u}
        };
        for (int li = 0; li < 5; ++li) {
            for (int p = 0; p < qn::MODE_COUNT; ++p) {
                ScanStats st;
                const std::string label = std::string("locked/") + locks[li].name + "/" + qn::mode_name(p);
                const std::vector<uint8_t> s = encode_checked(*locks[li].f, p, label, &st);
                check(s.size() == locks[li].bytes[p], label + " locked bytes got=" + std::to_string(s.size()) +
                      " want=" + std::to_string(locks[li].bytes[p]));
                if (p == qn::MODE_BASE245) check(st.groups == 0u, label + " base no groups");
                if (p == qn::MODE_HL245) {
                    check(st.g_diff4 == locks[li].g4, label + " g_diff4=" + std::to_string(st.g_diff4));
                    check(st.g_raw == 0u, label + " g_raw=0");
                }
                if (p == qn::MODE_HL245RAW) {
                    check(st.g_diff4 == locks[li].g4, label + " g_diff4=" + std::to_string(st.g_diff4));
                    check(st.g_raw == locks[li].graw, label + " g_raw=" + std::to_string(st.g_raw));
                }
                decode_both(*locks[li].f, s, p, label, (uint32_t)st.total_tags);
            }
        }
        std::printf("[locked] generated fixtures checked=%d fail=%d\n", g_checks, g_fail);

        for (int fi = 0; fi < 2; ++fi) {
            const int F = fi == 0 ? F_NV12 : F_I420;
            const std::string path = std::string("bin/qoi-next-research/data/real/win_img28_") + fmt_name(F) + ".raw";
            Frame w;
            if (!load_real_file(path, F, w)) { std::printf("[real] skipped %s\n", path.c_str()); continue; }
            const size_t lock28[3] = {6057162u, 6051947u, 6051002u};
            const uint64_t g4_28[3] = {0u, 1043u, 1043u};
            const uint64_t graw_28[3] = {0u, 0u, 189u};
            for (int p = 0; p < qn::MODE_COUNT; ++p) {
                ScanStats st;
                const std::string label = std::string("real-win28/") + fmt_name(F) + "/" + qn::mode_name(p);
                const std::vector<uint8_t> s = encode_checked(w, p, label, &st);
                check(s.size() == lock28[p], label + " locked bytes got=" + std::to_string(s.size()) +
                      " want=" + std::to_string(lock28[p]));
                if (qn::mode_headerless(p)) {
                    check(st.g_diff4 == g4_28[p], label + " g_diff4=" + std::to_string(st.g_diff4));
                    check(st.g_raw == graw_28[p], label + " g_raw=" + std::to_string(st.g_raw));
                }
                decode_both(w, s, p, label, (uint32_t)st.total_tags);
            }
            std::printf("[real] win_img28/%s checked=%d fail=%d\n", fmt_name(F), g_checks, g_fail);
        }
    }

    // 5) NV12 <-> I420 logical layout conversion, identical streams.
    {
        const uint32_t sw[9] = {1,2,16,17,31,33,37,64,280};
        const uint32_t sh[9] = {1,2,1,1,3,3,19,64,175};
        for (int si = 0; si < 9; ++si) {
            Frame fi; fi.w = sw[si]; fi.h = sh[si]; fi.fmt = F_I420; fill_frame(fi, 1);
            Frame fn; fn.w = fi.w; fn.h = fi.h; fn.fmt = F_NV12; fill_frame(fn, 1);
            for (int p = 0; p < qn::MODE_COUNT; ++p) {
                const std::string label = "layout/" + std::to_string(fi.w) + "x" + std::to_string(fi.h) + "/" + qn::mode_name(p);
                ScanStats si_st, sn_st;
                const std::vector<uint8_t> si_s = encode_checked(fi, p, label + "/i420", &si_st);
                const std::vector<uint8_t> sn_s = encode_checked(fn, p, label + "/nv12", &sn_st);
                check(si_s == sn_s, "layout-identical stream " + label);
                decode_both(fi, si_s, p, label + "/i420", (uint32_t)si_st.total_tags);
                decode_both(fn, sn_s, p, label + "/nv12", (uint32_t)sn_st.total_tags);
                // I420 stream -> NV12 decoder must produce the logical NV12 frame.
                std::vector<uint8_t> nv(fn.raw.size(), 0xCCu);
                const int en = qn::decode_frame(F_NV12, si_s.data(), si_s.size(), nv.data(), nv.size(), fi.w, fi.h,
                                                qn::UNPACK_SIMD, p);
                check(en == qn::DEC_OK && nv == fn.raw, "decode i420 stream as nv12 " + label);
                // NV12 stream -> I420 decoder must produce the logical I420 frame.
                std::vector<uint8_t> pl(fi.raw.size(), 0xCCu);
                const int ei = qn::decode_frame(F_I420, sn_s.data(), sn_s.size(), pl.data(), pl.size(), fi.w, fi.h,
                                                qn::UNPACK_SCALAR, p);
                check(ei == qn::DEC_OK && pl == fi.raw, "decode nv12 stream as i420 " + label);
                check(i420_to_nv12(fi.raw, fi.w, fi.h) == fn.raw, "fixture i420->nv12 " + label);
                check(nv12_to_i420(fn.raw, fn.w, fn.h) == fi.raw, "fixture nv12->i420 " + label);
            }
        }
        std::printf("[layout] pairs=9 modes=3 checks=%d fail=%d\n", g_checks, g_fail);
    }

    // 6) Reserved tag values: illegal positions and flag gating.
    {
        // (a) all-DIFF4 32x2: base stream has six 0x02 tags at 32+9k.  Move a
        // reserved tag into block positions 1..5 -> DEC_ERR_CORRUPT for all.
        Frame r4 = residual_frame(3);
        const std::vector<uint8_t> base4 = encode_checked(r4, qn::MODE_BASE245, "reserved/base4");
        const std::vector<uint8_t> hl4 = encode_checked(r4, qn::MODE_HL245, "reserved/hl4");
        const std::vector<uint8_t> hr4 = encode_checked(r4, qn::MODE_HL245RAW, "reserved/hr4");
        check(base4.size() == 86u && hl4.size() == 81u && hr4.size() == 81u, "reserved r4 sizes");
        check(hl4[32] == qn::TAG_GROUP_DIFF4 && hr4[32] == qn::TAG_GROUP_DIFF4, "reserved r4 group tag");
        for (int k = 1; k < 6; ++k) {
            for (int ri = 0; ri < 2; ++ri) {
                const uint8_t rtag = ri == 0 ? qn::TAG_GROUP_DIFF4 : qn::TAG_GROUP_RAW;
                check(base4[32u + 9u * (size_t)k] == qn::TAG_DIFF4, "reserved r4 base layout k=" + std::to_string(k));
                for (int tm = 1; tm < qn::MODE_COUNT; ++tm) {
                    // Re-label the per-block payload as headerless so the header
                    // passes; only the reserved tag's illegal position remains.
                    std::vector<uint8_t> b = as_mode(base4, tm);
                    b[32u + 9u * (size_t)k] = rtag;
                    expect_code(r4, b, tm, qn::DEC_ERR_CORRUPT,
                                "reserved tag at block " + std::to_string(k) + " value " +
                                std::to_string((int)rtag) + " in " + qn::mode_name(tm));
                }
            }
        }
        // (b) per-block stream: a reserved tag at block 0 is not a block tag.
        {
            Frame fm; fm.w = 32; fm.h = 2; fm.fmt = F_NV12; fill_frame(fm, 1);
            const std::vector<uint8_t> b = encode_checked(fm, qn::MODE_BASE245, "reserved/base-mixed");
            for (int ri = 0; ri < 2; ++ri) {
                std::vector<uint8_t> x = b;
                x[32] = ri == 0 ? qn::TAG_GROUP_DIFF4 : qn::TAG_GROUP_RAW;
                expect_code(fm, x, qn::MODE_BASE245, qn::DEC_ERR_CORRUPT, "reserved tag in per-block stream");
            }
            // Same first byte under headerless flags (sharedraw off): 0x10 would
            // start a 48 B shared payload (here misaligned -> rejected); 0x11 is
            // rejected outright because sharedraw is off.
            std::vector<uint8_t> y = as_mode(b, qn::MODE_HL245);
            y[32] = qn::TAG_GROUP_RAW;
            expect_code(fm, y, qn::MODE_HL245, qn::DEC_ERR_CORRUPT, "0x11 without sharedraw flag (hl245)");
            std::vector<uint8_t> z = as_mode(b, qn::MODE_HL245);
            z[32] = qn::TAG_GROUP_DIFF4;
            expect_reject(fm, z, qn::MODE_HL245, "0x10 on a misaligned mixed payload");
        }
        // (c) incomplete geometry: reserved tags are not allowed at all.
        {
            Frame t1; t1.w = 16; t1.h = 2; t1.fmt = F_NV12; fill_frame(t1, 3);
            const std::vector<uint8_t> b1 = encode_checked(t1, qn::MODE_BASE245, "reserved/tail-base");
            const std::vector<uint8_t> h1 = encode_checked(t1, qn::MODE_HL245, "reserved/tail-hl");
            const std::vector<uint8_t> h1r = encode_checked(t1, qn::MODE_HL245RAW, "reserved/tail-hlr");
            check(payload_equal(b1, h1) && payload_equal(h1, h1r),
                  "incomplete 16x2: hl payload identical to base (no group tag)");
            check(h1.size() == 66u, "incomplete 16x2 size got=" + std::to_string(h1.size()));
            check(h1[32] == qn::TAG_DIFF4, "incomplete 16x2 first byte is ordinary DIFF4 tag");
            std::vector<uint8_t> x1 = h1; x1[32] = qn::TAG_GROUP_DIFF4;
            expect_code(t1, x1, qn::MODE_HL245, qn::DEC_ERR_CORRUPT, "0x10 in incomplete 16x2 group");
            std::vector<uint8_t> x1r = as_mode(x1, qn::MODE_HL245RAW);
            expect_code(t1, x1r, qn::MODE_HL245RAW, qn::DEC_ERR_CORRUPT, "0x10 in incomplete 16x2 group (raw)");
            std::vector<uint8_t> x2 = as_mode(h1, qn::MODE_HL245RAW); x2[32] = qn::TAG_GROUP_RAW;
            expect_code(t1, x2, qn::MODE_HL245RAW, qn::DEC_ERR_CORRUPT, "0x11 in incomplete 16x2 group");

            Frame t2; t2.w = 17; t2.h = 1; t2.fmt = F_I420; fill_frame(t2, 3);
            const std::vector<uint8_t> b2 = encode_checked(t2, qn::MODE_BASE245, "reserved/tail17-base");
            const std::vector<uint8_t> h2 = encode_checked(t2, qn::MODE_HL245, "reserved/tail17-hl");
            check(payload_equal(b2, h2), "incomplete 17x1: hl payload identical to base");
            std::vector<uint8_t> x3 = h2; x3[32] = qn::TAG_GROUP_DIFF4;
            expect_code(t2, x3, qn::MODE_HL245, qn::DEC_ERR_CORRUPT, "0x10 in incomplete 17x1 row tail");
        }
        // (d) 0x11 gated by the sharedraw flag; 0x10 allowed in both hl modes.
        {
            Frame rr = residual_frame(16); // all RAW
            const std::vector<uint8_t> b = encode_checked(rr, qn::MODE_BASE245, "reserved/raw-base");
            const std::vector<uint8_t> hl = encode_checked(rr, qn::MODE_HL245, "reserved/raw-hl");
            const std::vector<uint8_t> hr = encode_checked(rr, qn::MODE_HL245RAW, "reserved/raw-hr");
            check(b.size() == 134u && hl.size() == 134u && hr.size() == 129u, "all-RAW 32x2 sizes");
            check(payload_equal(hl, b), "all-RAW hl payload identical to base");
            check(hr[32] == qn::TAG_GROUP_RAW, "hlraw first byte 0x11");
            // forged: per-block RAW payload relabelled as hl245 then 0x11 tag.
            std::vector<uint8_t> forged = as_mode(b, qn::MODE_HL245); forged[32] = qn::TAG_GROUP_RAW;
            expect_code(rr, forged, qn::MODE_HL245, qn::DEC_ERR_CORRUPT, "forged 0x11 under hl245 flags");
            // same payload under hlraw flags: tag is legal but payload alignment is not.
            std::vector<uint8_t> forged_r = as_mode(b, qn::MODE_HL245RAW); forged_r[32] = qn::TAG_GROUP_RAW;
            expect_reject(rr, forged_r, qn::MODE_HL245RAW, "forged 0x11 under hlraw flags");
            // Rewrite hlraw header flags to hl245 flags: header passes, 0x11 rejected.
            std::vector<uint8_t> rew = as_mode(hr, qn::MODE_HL245);
            expect_code(rr, rew, qn::MODE_HL245, qn::DEC_ERR_CORRUPT, "0x11 rejected when sharedraw bit off");
            // Rewrite hl245 all-DIFF4 flags to hlraw: still valid and identical decode.
            std::vector<uint8_t> rew4 = as_mode(hl4, qn::MODE_HL245RAW);
            std::vector<uint8_t> d4(r4.raw.size(), 0u);
            const int e4 = qn::decode_frame(r4.fmt, rew4.data(), rew4.size(), d4.data(), d4.size(), r4.w, r4.h,
                                            qn::UNPACK_SIMD, qn::MODE_HL245RAW);
            check(e4 == qn::DEC_OK && d4 == r4.raw, "hlraw accepts the 0x10 group tag");
        }
        std::printf("[reserved-tags] checks=%d fail=%d\n", g_checks, g_fail);
    }

    // 6b) Old round-4 group-header streams are rejected by the new decoder.
    {
        int old_rejected = 0, old_payload_checked = 0, old_payload_accepted = 0;
        Frame fixtures[5];
        fixtures[0] = residual_frame(3);                    // 32x2 all DIFF4 -> old GROUP_DIFF4
        fixtures[1] = residual_frame(16);                   // 32x2 all RAW -> old GROUP_RAW / mixed
        { Frame f; f.w = 64; f.h = 64; f.fmt = F_NV12; fill_frame(f, 1); fixtures[2] = f; }
        { Frame f; f.w = 37; f.h = 19; f.fmt = F_NV12; fill_frame(f, 1); fixtures[3] = f; }
        { Frame f; f.w = 256; f.h = 256; f.fmt = F_NV12; f.raw = generated_planar_frame("photo", F_NV12, 256); fixtures[4] = f; }
        const int old_modes[3] = {qo::MODE_BASE245, qo::MODE_SHARED245, qo::MODE_SHARED245RAW};
        for (int fi = 0; fi < 5; ++fi) {
            const Frame& f = fixtures[fi];
            std::vector<uint8_t> new_base = encode_checked(f, qn::MODE_BASE245, "old/newbase");
            for (int oi = 0; oi < 3; ++oi) {
                std::vector<uint8_t> old_out(qo::encode_bound(f.w, f.h, old_modes[oi]), 0xA5u);
                size_t old_n = 0;
                const int oe = qo::encode_frame(f.fmt, f.raw.data(), f.w, f.h, old_out.data(), old_out.size(),
                                                &old_n, old_modes[oi]);
                check(oe == qo::DEC_OK && old_n > 32u, "old codec encode");
                old_out.resize(old_n);
                if (oi == 0) {
                    check(old_out == new_base, "old base245 stream == new base245 stream");
                    // old base245 stream (same flags/syntax) still decodes.
                    std::vector<uint8_t> d(f.raw.size(), 0u);
                    const int de = qn::decode_frame(f.fmt, old_out.data(), old_out.size(), d.data(), d.size(),
                                                    f.w, f.h, qn::UNPACK_SIMD, qn::MODE_BASE245);
                    check(de == qn::DEC_OK && d == f.raw, "old base245 stream decodes with new base245");
                    continue;
                }
                // Old grouped stream: rejected at the flags word.
                for (int nm = 0; nm < qn::MODE_COUNT; ++nm) {
                    expect_code(f, old_out, nm, qn::DEC_ERR_FORMAT, "old grouped stream flags rejected");
                    old_rejected++;
                }
                // Payload-level: rewrite only the flags word to the new
                // headerless flags.  group_n is already 6.  Must not decode.
                for (int tm = 1; tm < qn::MODE_COUNT; ++tm) {
                    std::vector<uint8_t> b = old_out;
                    put32(b, 16, qn::stream_flags(tm));
                    for (int u = 0; u < 2; ++u) {
                        std::vector<uint8_t> d(f.raw.size(), 0xCCu);
                        const int e = qn::decode_frame(f.fmt, b.data(), b.size(), d.data(), d.size(), f.w, f.h,
                                                       u == 0 ? qn::UNPACK_SCALAR : qn::UNPACK_SIMD, tm);
                        old_payload_checked++;
                        if (e == qn::DEC_OK) old_payload_accepted++;
                        check(e != qn::DEC_OK, "old group-header payload rejected under new flags f" + std::to_string(fi) +
                              " old=" + qo::mode_name(old_modes[oi]) + " new=" + qn::mode_name(tm));
                    }
                }
            }
        }
        std::printf("[old-streams] header-rejects=%d payload-cases=%d payload-accepted=%d\n",
                    old_rejected, old_payload_checked, old_payload_accepted);
        // Old shared245 photo 1024^2 locked bytes (kept separately in round 4).
        Frame photo; photo.w = photo.h = 1024; photo.fmt = F_NV12; photo.raw = generated_planar_frame("photo", F_NV12, 1024);
        for (int oi = 1; oi < 3; ++oi) {
            std::vector<uint8_t> o(qo::encode_bound(1024, 1024, old_modes[oi]), 0xA5u); size_t on = 0;
            const int oe = qo::encode_frame(photo.fmt, photo.raw.data(), 1024, 1024, o.data(), o.size(), &on, old_modes[oi]);
            check(oe == qo::DEC_OK && on == 850844u, std::string("old ") + qo::mode_name(old_modes[oi]) + " photo bytes 850,844 got=" + std::to_string(on));
        }
    }

    // 7) Header/payload error handling, flags combinations, arguments.
    {
        Frame f; f.w = 64; f.h = 64; f.fmt = F_NV12; fill_frame(f, 1);
        uint64_t rfull = 0, rgroups = 0;
        ref_geometry(f.w, f.h, rfull, rgroups);
        for (int mode = 0; mode < qn::MODE_COUNT; ++mode) {
            const std::string mn = qn::mode_name(mode);
            ScanStats st;
            const std::vector<uint8_t> good = encode_checked(f, mode, "errors/good/" + mn, &st);
            const uint8_t* first = good.data();
            // magic / version / model / sampling / alpha
            { auto b = good; b[0] = 'X'; expect_code(f, b, mode, qn::DEC_ERR_MAGIC, "bad magic " + mn); }
            { auto b = good; b[4] = 2; expect_code(f, b, mode, qn::DEC_ERR_VERSION, "bad version " + mn); }
            { auto b = good; b[5] = 2; expect_code(f, b, mode, qn::DEC_ERR_FORMAT, "bad model " + mn); }
            { auto b = good; b[6] = 1; expect_code(f, b, mode, qn::DEC_ERR_FORMAT, "bad sampling " + mn); }
            { auto b = good; b[7] = 1; expect_code(f, b, mode, qn::DEC_ERR_FORMAT, "alpha nonzero " + mn); }
            // flags word: old/prototype/foreign values and mutations
            const uint32_t badflags[] = {
                0x6D004u, 0xED004u, 0x65004u, 0xE5004u, 0x25004u, 4u, 5u, 6u,
                23556u, 56324u, 0x804u, 0x1804u, 0x3804u,
                qn::stream_flags(mode) & ~(1u << 17), qn::stream_flags(mode) & ~(1u << 2),
                qn::stream_flags(mode) | (1u << 30), qn::stream_flags(mode) | (1u << 18),
                qn::stream_flags(mode) | (1u << 19), qn::stream_flags(mode) ^ (1u << 31),
                (1u << 2) | (1u << 17) | (0x05u << 12), (1u << 2) | (1u << 17) | (0x0Fu << 12),
                (1u << 2) | (1u << 17) | (0x0Du << 12) | (1u << 20) | (1u << 21) | (1u << 22)
            };
            for (size_t bi = 0; bi < sizeof(badflags) / sizeof(badflags[0]); ++bi) {
                if (badflags[bi] == qn::stream_flags(mode)) continue;
                auto b = good; put32(b, 16, badflags[bi]);
                expect_code(f, b, mode, qn::DEC_ERR_FORMAT, "bad flags " + std::to_string(badflags[bi]) + " " + mn);
            }
            // cross-mode: every other mode's flags word is rejected
            for (int om = 0; om < qn::MODE_COUNT; ++om) {
                if (om == mode) continue;
                auto b = good; put32(b, 16, qn::stream_flags(om));
                expect_code(f, b, mode, qn::DEC_ERR_FORMAT, "cross flags " + mn + " as " + qn::mode_name(om));
            }
            // group_n semantics
            { auto b = good; b[21] = (qn::mode_headerless(mode) ? 0u : 6u); expect_code(f, b, mode, qn::DEC_ERR_FORMAT, "wrong group_n " + mn); }
            { auto b = good; b[21] = 5u; expect_code(f, b, mode, qn::DEC_ERR_FORMAT, "group_n=5 " + mn); }
            { auto b = good; b[21] = 7u; expect_code(f, b, mode, qn::DEC_ERR_FORMAT, "group_n=7 " + mn); }
            // reserved header bytes
            for (size_t ri = 0; ri < 6; ++ri) {
                static const size_t idx[6] = {22, 23, 28, 29, 30, 31};
                auto b = good; b[idx[ri]] = 1u;
                expect_code(f, b, mode, qn::DEC_ERR_CORRUPT, "reserved header byte " + std::to_string(idx[ri]) + " " + mn);
            }
            // full_blocks field
            { auto b = good; put32(b, 24, get32(b, 24) + 1u); expect_code(f, b, mode, qn::DEC_ERR_CORRUPT, "full_blocks+1 " + mn); }
            { auto b = good; put32(b, 24, get32(b, 24) - 1u); expect_code(f, b, mode, qn::DEC_ERR_CORRUPT, "full_blocks-1 " + mn); }
            // slice_rows: odd rejected in header; even accepted
            { auto b = good; b[20] = 1u; expect_code(f, b, mode, qn::DEC_ERR_FORMAT, "odd slice_rows header " + mn); }
            { auto b = good; b[20] = 2u; expect_code(f, b, mode, qn::DEC_OK, "even slice_rows header " + mn); }
            // dimension mismatches and zero dims
            {
                std::vector<uint8_t> d(f.raw.size() + 1024u, 0xCCu);
                const int e1 = qn::decode_frame(f.fmt, good.data(), good.size(), d.data(), d.size(), f.w + 16u, f.h, qn::UNPACK_SIMD, mode);
                check(e1 == qn::DEC_ERR_DIMENSION, "decode W+16 mismatch " + mn);
                const int e2 = qn::decode_frame(f.fmt, good.data(), good.size(), d.data(), d.size(), f.w, f.h + 1u, qn::UNPACK_SIMD, mode);
                check(e2 == qn::DEC_ERR_DIMENSION, "decode H+1 mismatch " + mn);
                const int e3 = qn::decode_frame(f.fmt, good.data(), good.size(), d.data(), d.size(), 0u, f.h, qn::UNPACK_SIMD, mode);
                check(e3 == qn::DEC_ERR_DIMENSION, "decode zero W " + mn);
                const int e4 = qn::decode_frame(f.fmt, good.data(), good.size(), d.data(), d.size(), f.w, 0u, qn::UNPACK_SIMD, mode);
                check(e4 == qn::DEC_ERR_DIMENSION, "decode zero H " + mn);
                const int e5 = qn::decode_frame(f.fmt, good.data(), good.size(), d.data(), d.size(), f.w, f.h, 7, mode);
                check(e5 == qn::DEC_ERR_ARGUMENT, "decode bad unpack " + mn);
                const int e6 = qn::decode_frame(99, good.data(), good.size(), d.data(), d.size(), f.w, f.h, qn::UNPACK_SIMD, mode);
                check(e6 == qn::DEC_ERR_ARGUMENT, "decode bad layout " + mn);
                const int e7 = qn::decode_frame(f.fmt, good.data(), good.size(), d.data(), d.size(), f.w, f.h, qn::UNPACK_SIMD, 99);
                check(e7 == qn::DEC_ERR_UNSUPPORTED, "decode bad mode " + mn);
                const int e8 = qn::decode_frame(f.fmt, nullptr, 0, d.data(), d.size(), f.w, f.h, qn::UNPACK_SIMD, mode);
                check(e8 == qn::DEC_ERR_ARGUMENT, "decode null src " + mn);
                const int e9 = qn::decode_frame(f.fmt, good.data(), good.size(), nullptr, 0, f.w, f.h, qn::UNPACK_SIMD, mode);
                check(e9 == qn::DEC_ERR_ARGUMENT, "decode null dst " + mn);
                const int e10 = qn::decode_frame(f.fmt, good.data(), 31u, d.data(), d.size(), f.w, f.h, qn::UNPACK_SIMD, mode);
                check(e10 == qn::DEC_ERR_TRUNCATED, "decode 31-byte header " + mn);
            }
            // trailing bytes
            {
                auto b = good; b.push_back(0u);
                expect_code(f, b, mode, qn::DEC_ERR_TRAILING, "trailing byte " + mn);
                auto b2 = good; b2.push_back(0x10u);
                expect_code(f, b2, mode, qn::DEC_ERR_TRAILING, "trailing 0x10 " + mn);
            }
            // slice_rows even accepted on the encoder and identical payload
            for (uint32_t sr = 2; sr <= 8; sr += 2) {
                std::vector<uint8_t> o(qn::encode_bound(f.w, f.h, mode), 0xA5u); size_t n = 0;
                const int e = qn::encode_frame(f.fmt, f.raw.data(), f.w, f.h, o.data(), o.size(), &n, mode, sr);
                check(e == qn::DEC_OK && n == good.size(), "encode even slice_rows " + std::to_string(sr) + " " + mn);
                if (e == qn::DEC_OK) {
                    o.resize(n);
                    check(o.size() == good.size() &&
                          std::equal(good.begin() + 32, good.end(), o.begin() + 32),
                          "payload identical for slice_rows " + std::to_string(sr) + " " + mn);
                    o[20] = (uint8_t)sr;
                    decode_both(f, o, mode, "slice_rows/" + std::to_string(sr) + "/" + mn, (uint32_t)st.total_tags);
                }
            }
            for (uint32_t sr = 1; sr <= 3; sr += 2) {
                std::vector<uint8_t> o(qn::encode_bound(f.w, f.h, mode), 0xA5u); size_t n = 0;
                const int e = qn::encode_frame(f.fmt, f.raw.data(), f.w, f.h, o.data(), o.size(), &n, mode, sr);
                check(e == qn::DEC_ERR_FORMAT, "encode odd slice_rows " + std::to_string(sr) + " " + mn);
            }
            {
                std::vector<uint8_t> o(qn::encode_bound(f.w, f.h, mode), 0xA5u); size_t n = 0;
                check(qn::encode_frame(f.fmt, f.raw.data(), f.w, f.h, o.data(), o.size(), &n, mode, 256u) == qn::DEC_ERR_FORMAT,
                      "encode slice_rows 256 " + mn);
                check(qn::encode_frame(f.fmt, nullptr, f.w, f.h, o.data(), o.size(), &n, mode) == qn::DEC_ERR_ARGUMENT, "encode null src " + mn);
                check(qn::encode_frame(f.fmt, f.raw.data(), f.w, f.h, nullptr, 0, &n, mode) == qn::DEC_ERR_ARGUMENT, "encode null dst " + mn);
                check(qn::encode_frame(f.fmt, f.raw.data(), 0, f.h, o.data(), o.size(), &n, mode) == qn::DEC_ERR_DIMENSION, "encode zero W " + mn);
                check(qn::encode_frame(f.fmt, f.raw.data(), f.w, 0, o.data(), o.size(), &n, mode) == qn::DEC_ERR_DIMENSION, "encode zero H " + mn);
                check(qn::encode_frame(f.fmt, f.raw.data(), f.w, f.h, o.data(), o.size(), &n, 99) == qn::DEC_ERR_UNSUPPORTED, "encode bad mode " + mn);
                check(qn::encode_frame(99, f.raw.data(), f.w, f.h, o.data(), o.size(), &n, mode) == qn::DEC_ERR_ARGUMENT, "encode bad layout " + mn);
            }
            (void)first;
        }
        // payload corruption (specific codes)
        Frame rr4 = residual_frame(3);
        { auto b = encode_checked(rr4, qn::MODE_HL245, "corrupt/r4"); auto x = b; x[32] = 0x3Fu; expect_code(rr4, x, qn::MODE_HL245, qn::DEC_ERR_CORRUPT, "reserved-other first tag"); }
        { auto b = encode_checked(rr4, qn::MODE_HL245, "corrupt/r4b"); auto x = b; x[40] = 0x0Fu; // inside payload, only bytes change
          // A payload bit flip must not make the decoder return a non-OK status
          // other than OK: here we only require scalar/SIMD agreement.
          std::vector<uint8_t> ds(rr4.raw.size(), 0), dv(rr4.raw.size(), 0);
          const int es = qn::decode_frame(rr4.fmt, x.data(), x.size(), ds.data(), ds.size(), rr4.w, rr4.h, qn::UNPACK_SCALAR, qn::MODE_HL245);
          const int ev = qn::decode_frame(rr4.fmt, x.data(), x.size(), dv.data(), dv.size(), rr4.w, rr4.h, qn::UNPACK_SIMD, qn::MODE_HL245);
          check(es == qn::DEC_OK && ev == qn::DEC_OK && ds == dv, "payload bit flip scalar==simd"); }
        // truncation just inside a shared payload: header + 0x10 only
        { auto b = encode_checked(rr4, qn::MODE_HL245, "corrupt/r4c");
          std::vector<uint8_t> t(b.begin(), b.begin() + 33);
          expect_code(rr4, t, qn::MODE_HL245, qn::DEC_ERR_TRUNCATED, "shared DIFF4 payload missing"); }
        // truncation just inside shared RAW payload
        { Frame rr = residual_frame(16); auto b = encode_checked(rr, qn::MODE_HL245RAW, "corrupt/rawr");
          std::vector<uint8_t> t(b.begin(), b.begin() + 33);
          expect_code(rr, t, qn::MODE_HL245RAW, qn::DEC_ERR_TRUNCATED, "shared RAW payload missing"); }
        std::printf("[errors] checks=%d fail=%d\n", g_checks, g_fail);
    }

    // 8) Strict truncated prefixes: no prefix is accepted; scalar/SIMD agree.
    {
        struct TF { Frame f; int mode; const char* name; };
        std::vector<TF> tf;
        { Frame f; f.w = 64; f.h = 64; f.fmt = F_NV12; fill_frame(f, 1); tf.push_back({f, qn::MODE_BASE245, "64x64-mixed-base"}); tf.push_back({f, qn::MODE_HL245, "64x64-mixed-hl"}); tf.push_back({f, qn::MODE_HL245RAW, "64x64-mixed-hlr"}); }
        { Frame f; f.w = 37; f.h = 19; f.fmt = F_NV12; fill_frame(f, 1); tf.push_back({f, qn::MODE_HL245, "37x19-hl"}); }
        { Frame f; f.w = 33; f.h = 3; f.fmt = F_NV12; fill_frame(f, 1); tf.push_back({f, qn::MODE_HL245RAW, "33x3-hlr"}); }
        { Frame f = residual_frame(3); tf.push_back({f, qn::MODE_HL245, "32x2-diff4-hl"}); }
        { Frame f = residual_frame(16); tf.push_back({f, qn::MODE_HL245RAW, "32x2-raw-hlr"}); }
        { Frame f; f.w = 17; f.h = 1; f.fmt = F_I420; fill_frame(f, 1); tf.push_back({f, qn::MODE_HL245, "17x1-i420-hl"}); }
        { Frame f; f.w = 64; f.h = 64; f.fmt = F_I420; fill_frame(f, 3); tf.push_back({f, qn::MODE_HL245RAW, "64x64-ramp-hlr"}); }
        uint64_t prefixes = 0, cases = 0, accepted = 0, mismatch = 0;
        for (size_t ti = 0; ti < tf.size(); ++ti) {
            const Frame& f = tf[ti].f;
            const int mode = tf[ti].mode;
            ScanStats st;
            const std::vector<uint8_t> s = encode_checked(f, mode, std::string("trunc/") + tf[ti].name, &st);
            std::vector<uint8_t> ds(f.raw.size(), 0xCCu), dv(f.raw.size(), 0xCCu);
            for (size_t cut = 32u; cut < s.size(); ++cut) {
                prefixes++;
                const int es = qn::decode_frame(f.fmt, s.data(), cut, ds.data(), ds.size(), f.w, f.h, qn::UNPACK_SCALAR, mode);
                const int ev = qn::decode_frame(f.fmt, s.data(), cut, dv.data(), dv.size(), f.w, f.h, qn::UNPACK_SIMD, mode);
                cases += 2;
                if (es == qn::DEC_OK || ev == qn::DEC_OK) accepted++;
                if (es != ev) mismatch++;
                if (((cut - 32u) & 127u) == 0u) { check(es != qn::DEC_OK && ev != qn::DEC_OK, std::string("truncated accepted ") + tf[ti].name); }
            }
        }
        check(accepted == 0, "strict truncated prefixes accepted=" + std::to_string(accepted));
        check(mismatch == 0, "strict truncated prefix scalar/simd mismatch=" + std::to_string(mismatch));
        std::printf("[truncation] streams=%d prefixes=%llu cases=%llu accepted=%llu mismatch=%llu\n",
                    (int)tf.size(), (unsigned long long)prefixes, (unsigned long long)cases,
                    (unsigned long long)accepted, (unsigned long long)mismatch);
    }

    // 9) Capacity and Writer behaviour.
    {
        Frame f; f.w = 64; f.h = 64; f.fmt = F_NV12; fill_frame(f, 1);
        for (int mode = 0; mode < qn::MODE_COUNT; ++mode) {
            const std::string mn = qn::mode_name(mode);
            const std::vector<uint8_t> ref = encode_checked(f, mode, "writer/ref/" + mn);
            const size_t actual = ref.size();
            const size_t bound = qn::encode_bound(f.w, f.h, mode);
            check(actual <= bound, "actual <= bound " + mn);
            // exact capacity succeeds and does not touch the tail
            {
                std::vector<uint8_t> buf(bound, 0x5Au); size_t n = 0;
                const int e = qn::encode_frame(f.fmt, f.raw.data(), f.w, f.h, buf.data(), actual, &n, mode);
                check(e == qn::DEC_OK && n == actual, "encode cap=actual " + mn);
                check(std::memcmp(buf.data(), ref.data(), actual) == 0, "encode cap=actual bytes " + mn);
                bool clean = true;
                for (size_t i = actual; i < bound; ++i) if (buf[i] != 0x5Au) { clean = false; break; }
                check(clean, "encode cap=actual tail untouched " + mn);
            }
            // actual - 1: capacity error, only a prefix of the reference written
            {
                std::vector<uint8_t> buf(bound, 0x5Au); size_t n = 12345;
                const int e = qn::encode_frame(f.fmt, f.raw.data(), f.w, f.h, buf.data(), actual - 1u, &n, mode);
                check(e == qn::DEC_ERR_CAPACITY && n == 0u, "encode cap=actual-1 " + mn);
                size_t k = 0;
                while (k < actual && buf[k] == ref[k]) ++k;
                bool rest = true;
                for (size_t i = k; i < bound; ++i) if (buf[i] != 0x5Au) { rest = false; break; }
                check(rest, "encode cap=actual-1 writes only a full-group prefix " + mn);
                check(k < actual - 1u, "encode cap=actual-1 stopped before cap " + mn);
            }
            // tiny capacities
            {
                std::vector<uint8_t> buf(bound, 0x5Au); size_t n = 12345;
                const int e = qn::encode_frame(f.fmt, f.raw.data(), f.w, f.h, buf.data(), 40u, &n, mode);
                check(e == qn::DEC_ERR_CAPACITY && n == 0u, "encode cap=40 " + mn);
                check(std::memcmp(buf.data(), ref.data(), 32u) == 0, "encode cap=40 header matches " + mn);
                bool tail = true;
                for (size_t i = 40u; i < bound; ++i) if (buf[i] != 0x5Au) { tail = false; break; }
                check(tail, "encode cap=40 bytes >= cap untouched " + mn);

                std::vector<uint8_t> b31(bound, 0x5Au); size_t n2 = 12345;
                const int e2 = qn::encode_frame(f.fmt, f.raw.data(), f.w, f.h, b31.data(), 31u, &n2, mode);
                check(e2 == qn::DEC_ERR_CAPACITY && n2 == 0u, "encode cap=31 " + mn);
                bool untouched = true;
                for (size_t i = 0; i < bound; ++i) if (b31[i] != 0x5Au) { untouched = false; break; }
                check(untouched, "encode cap=31 writes nothing " + mn);
            }
            // cap = bound succeeds
            {
                std::vector<uint8_t> buf(bound, 0x5Au); size_t n = 0;
                const int e = qn::encode_frame(f.fmt, f.raw.data(), f.w, f.h, buf.data(), bound, &n, mode);
                check(e == qn::DEC_OK && n == actual && std::memcmp(buf.data(), ref.data(), actual) == 0, "encode cap=bound " + mn);
            }
        }
        std::printf("[capacity-writer] checks=%d fail=%d\n", g_checks, g_fail);
    }

    // 10) mmap PROT_NONE page-guard roundtrips.
#if defined(__linux__)
    {
        struct GF { Frame f; const char* name; };
        std::vector<GF> gf;
        { Frame f; f.w = 64; f.h = 64; f.fmt = F_NV12; fill_frame(f, 1); gf.push_back({f, "64x64-mixed"}); }
        { Frame f; f.w = 37; f.h = 19; f.fmt = F_NV12; fill_frame(f, 1); gf.push_back({f, "37x19-mixed"}); }
        { gf.push_back({residual_frame(3), "32x2-diff4"}); }
        { gf.push_back({residual_frame(16), "32x2-raw"}); }
        { Frame f; f.w = 17; f.h = 1; f.fmt = F_NV12; fill_frame(f, 1); gf.push_back({f, "17x1"}); }
        int runs = 0;
        for (size_t i = 0; i < gf.size(); ++i) {
            for (int mode = 0; mode < qn::MODE_COUNT; ++mode) {
                guarded_roundtrip(gf[i].f, mode, std::string("guard/") + gf[i].name + "/" + qn::mode_name(mode));
                runs++;
            }
        }
        std::printf("[page-guard] guarded runs=%d checks=%d fail=%d\n", runs, g_checks, g_fail);
    }
#endif

    std::printf("headerless_codec_test: %d checks, %d failures\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
