// Independent geometry + tag scanner for the canonical v1 streams emitted by
// integrate-alpha (magic QNXC, layout+alpha header, flags=0x80000000|tier_mask).
//
// Deliberately standalone: it does not include qn_alpha_decode.hpp and does
// not call any codec helper.  It parses the 32-byte header, walks scan groups
// from geometry alone, and records every full block tag / short tail payload
// with its byte offset.  The codec test uses it to cross-check tag counts and
// to compare {2,4} vs {2,4,5} block sequences; the bench uses it for tag
// histograms.  Static data only; no allocation beyond the vectors.
#ifndef QN_INT_SCAN_HPP
#define QN_INT_SCAN_HPP

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace qnintscan {

enum ScanLayout {
    SL_RGB24 = 0,
    SL_I420 = 1,
    SL_NV12 = 2,
    SL_RGBA32 = 3,
    SL_YUVA420P = 4,
    SL_NV12A = 5
};

inline bool is_rgb(int l) { return l == SL_RGB24 || l == SL_RGBA32; }
inline bool is_alpha(int l) { return l == SL_RGBA32 || l == SL_YUVA420P || l == SL_NV12A; }
inline bool is_nv12(int l) { return l == SL_NV12 || l == SL_NV12A; }

inline uint32_t rd32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

inline int mask_for_policy(int p) {
    switch (p) {
    case 0: return 0x05;
    case 1: return 0x07;
    case 2: return 0x0D;
    case 3: return 0x0F;
    case 4: return 0x1F;
    default: return -1;
    }
}

struct BlockView {
    int kind;            // 0 = short tail (raw bytes, no tag); otherwise the tag byte
    size_t tag_off;      // offset of the tag byte (== data_off for a tail)
    size_t data_off;     // offset of payload / tail bytes
    uint32_t data_len;   // payload bytes (16 for RAW, 0 for RUN, len for tail)
};

struct ScanStats {
    uint64_t tags = 0;         // full blocks with a tag
    uint64_t tails = 0;        // short blocks (no tag)
    uint64_t tail_samples = 0;
    uint64_t run = 0, diff2 = 0, diff3 = 0, diff4 = 0, diff5 = 0, diff6 = 0, raw = 0;
    size_t bytes = 0;
};

inline bool parse_one(const std::vector<uint8_t>& s, size_t& p, uint32_t len, int mask,
                      std::vector<BlockView>& blocks, ScanStats& st, std::string& err) {
    const size_t n = s.size();
    if (len < 16u) {
        if (p + len > n) { err = "truncated short tail"; return false; }
        BlockView bv; bv.kind = 0; bv.tag_off = p; bv.data_off = p; bv.data_len = len;
        blocks.push_back(bv);
        p += len;
        st.tails++;
        st.tail_samples += len;
        return true;
    }
    if (p >= n) { err = "missing tag"; return false; }
    const uint8_t tag = s[p];
    uint32_t plen = 0;
    switch (tag) {
    case 0x00: plen = 0; st.run++; break;
    case 0x01: plen = 4; st.diff2++; break;
    case 0x02: plen = 8; st.diff4++; break;
    case 0x03: plen = 16; st.raw++; break;
    case 0x06: if (!(mask & 0x02)) { err = "DIFF3 used but disabled"; return false; } plen = 6; st.diff3++; break;
    case 0x07: if (!(mask & 0x08)) { err = "DIFF5 used but disabled"; return false; } plen = 10; st.diff5++; break;
    case 0x08: if (!(mask & 0x10)) { err = "DIFF6 used but disabled"; return false; } plen = 12; st.diff6++; break;
    default: err = "illegal tag"; return false;
    }
    if (p + 1u + plen > n) { err = "truncated block payload"; return false; }
    BlockView bv; bv.kind = (int)tag; bv.tag_off = p; bv.data_off = p + 1u; bv.data_len = plen;
    blocks.push_back(bv);
    p += 1u + plen;
    st.tags++;
    return true;
}

inline bool scan_geometry(const std::vector<uint8_t>& s, int layout, uint32_t W, uint32_t H,
                          std::vector<BlockView>& blocks, ScanStats& st, std::string& err) {
    const size_t n = s.size();
    if (n < 32u) { err = "stream shorter than header"; return false; }
    if (s[0] != 'Q' || s[1] != 'N' || s[2] != 'X' || s[3] != 'C') { err = "bad magic"; return false; }
    if (s[4] != 1u) { err = "bad version"; return false; }
    // Canonical v1: byte5 = layout (0 RGB, 1 planar 420, 2 semi-planar 420),
    // byte6 = model (0 RGB, 1 for 420), byte7 = alpha (0/1).
    const uint32_t cl = is_rgb(layout) ? 0u : (is_nv12(layout) ? 2u : 1u);
    const uint32_t model = is_rgb(layout) ? 0u : 1u;
    const uint32_t alpha = is_alpha(layout) ? 1u : 0u;
    if (s[5] != cl || s[6] != model || s[7] != alpha) { err = "layout/model/alpha mismatch"; return false; }
    if (rd32(s.data() + 8) != W || rd32(s.data() + 12) != H) { err = "dimension mismatch"; return false; }
    size_t p = 32u;
    if (is_rgb(layout)) {
        const uint32_t ch = is_alpha(layout) ? 4u : 3u;
        const uint32_t full = W / 16u;
        const uint32_t rem = W % 16u;
        for (uint32_t y = 0; y < H; ++y) {
            for (uint32_t gx = 0; gx < full; ++gx)
                for (uint32_t c = 0; c < ch; ++c)
                    if (!parse_one(s, p, 16u, 0x1F, blocks, st, err)) return false;
            if (rem != 0u)
                for (uint32_t c = 0; c < ch; ++c)
                    if (!parse_one(s, p, rem, 0x1F, blocks, st, err)) return false;
        }
    } else {
        const uint32_t cw = (W + 1u) / 2u;
        const uint32_t group_rows = (H + 1u) / 2u;
        const uint32_t groups_x = (W + 31u) / 32u;
        for (uint32_t gy = 0; gy < group_rows; ++gy) {
            const uint32_t y0 = gy * 2u;
            const bool lower = (y0 + 1u < H);
            for (uint32_t gx = 0; gx < groups_x; ++gx) {
                const uint32_t x0 = gx * 32u;
                const uint32_t l0 = (W - x0 > 16u) ? 16u : (W - x0);
                const uint32_t x1 = x0 + 16u;
                const uint32_t l1 = (x1 < W) ? ((W - x1 > 16u) ? 16u : (W - x1)) : 0u;
                const uint32_t cx = gx * 16u;
                const uint32_t lc = (cx < cw) ? ((cw - cx > 16u) ? 16u : (cw - cx)) : 0u;
                if (!parse_one(s, p, l0, 0x1F, blocks, st, err)) return false;
                if (l1 && !parse_one(s, p, l1, 0x1F, blocks, st, err)) return false;
                if (lower) {
                    if (!parse_one(s, p, l0, 0x1F, blocks, st, err)) return false;
                    if (l1 && !parse_one(s, p, l1, 0x1F, blocks, st, err)) return false;
                }
                if (lc) {
                    if (!parse_one(s, p, lc, 0x1F, blocks, st, err)) return false;
                    if (!parse_one(s, p, lc, 0x1F, blocks, st, err)) return false;
                }
                if (alpha) {
                    if (!parse_one(s, p, l0, 0x1F, blocks, st, err)) return false;
                    if (l1 && !parse_one(s, p, l1, 0x1F, blocks, st, err)) return false;
                    if (lower) {
                        if (!parse_one(s, p, l0, 0x1F, blocks, st, err)) return false;
                        if (l1 && !parse_one(s, p, l1, 0x1F, blocks, st, err)) return false;
                    }
                }
            }
        }
    }
    if (p != n) { err = "trailing bytes after geometry"; return false; }
    st.bytes = n;
    return true;
}

// Full scan: header expected flags/total_tags are checked against the policy mask.
inline bool scan_stream(const std::vector<uint8_t>& s, int layout, uint32_t W, uint32_t H,
                        int policy, std::vector<BlockView>& blocks, ScanStats& st, std::string& err) {
    blocks.clear();
    st = ScanStats();
    const int mask = mask_for_policy(policy);
    if (mask < 0) { err = "bad policy"; return false; }
    if (!scan_geometry(s, layout, W, H, blocks, st, err)) return false;
    const uint32_t flags = rd32(s.data() + 16);
    const uint32_t want = 0x80000000u | (uint32_t)mask;
    if (flags != want) { err = "flags mismatch (expected canonical flags)"; return false; }
    if (s[20] != 0u || s[21] != 0u || s[22] != 0u || s[23] != 0u) { err = "slice_rows reserved nonzero"; return false; }
    if (s[28] != 0u || s[29] != 0u || s[30] != 0u || s[31] != 0u) { err = "header reserved nonzero"; return false; }
    if ((uint64_t)rd32(s.data() + 24) != st.tags) { err = "total_tags mismatch"; return false; }
    return true;
}

// True when every 5-bit signed residual of a DIFF5 payload lies in [-16, 15]
// (always true for well-formed DIFF5; used to sanity-check RAW->DIFF5 swaps).
inline bool diff5_payload_in_range(const uint8_t* p, int* min_out = nullptr, int* max_out = nullptr) {
    uint32_t buf = 0;
    int nbits = 0, q = 0, mn = 127, mx = -128;
    for (int i = 0; i < 16; ++i) {
        while (nbits < 5) { buf |= (uint32_t)p[q++] << nbits; nbits += 8; }
        const uint32_t raw = buf & 31u;
        buf >>= 5;
        nbits -= 5;
        const int r = (raw & 16u) ? (int)raw - 32 : (int)raw;
        if (r < mn) mn = r;
        if (r > mx) mx = r;
    }
    if (min_out) *min_out = mn;
    if (max_out) *max_out = mx;
    return mn >= -16 && mx <= 15;
}

} // namespace qnintscan

#endif // QN_INT_SCAN_HPP
