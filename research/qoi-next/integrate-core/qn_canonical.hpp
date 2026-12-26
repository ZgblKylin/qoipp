// QOI Next canonical frame header and flags (draft v1).
//
// One 32-byte little-endian frame header:
//   offset size field       rule
//   0      4    magic       "QNXC" (51 4E 58 43)
//   4      1    version     1
//   5      1    layout      0 = RGB interleaved, 1 = I420 planar, 2 = NV12 semi-planar
//   6      1    model       0 for layout 0, 1 for layouts 1 and 2 (must match layout)
//   7      1    alpha       0 = no A, 1 = full-resolution 8-bit A appended
//   8      4    width       u32 LE, 1 .. 0x7FFFFFFF
//   12     4    height      u32 LE, 1 .. 0x7FFFFFFF
//   16     4    flags       u32 LE, canonical flags below
//   20     4    reserved0   must be 0
//   24     4    total_tags  number of full 16-sample blocks (tags) implied by layout+alpha+geometry
//   28     4    reserved1   must be 0
//
// flags:
//   bit 31       canonical marker, must be 1 (0x80000000)
//   bits 24..30  reserved, must be 0
//   bits 20..23  slice_mode   0 = single slice; other values reserved
//   bits 16..19  shared_mode  0 = per-block tags; other values reserved for shared-group syntax
//   bits 12..15  alpha_coding 0 = full-resolution 8-bit A selected by the alpha byte; other values reserved
//   bits 8..11   dict_mode    0 = no dictionary; other values reserved
//   bits 5..7    reserved, must be 0
//   bits 0..4    tier_mask    bit 0 DIFF2, bit 1 DIFF3, bit 2 DIFF4, bit 3 DIFF5, bit 4 DIFF6
//
// Legal tier_mask values (policy -> mask): 2_4 -> 0x05, 2_3_4 -> 0x07, 2_4_5 -> 0x0D,
// 2_3_4_5 -> 0x0F, full (2_3_4_5_6) -> 0x1F.  No other part of flags may be set, so
// the flags word of a canonical v1 stream is always 0x80000000 | tier_mask and every
// legacy experimental flags word (all of them are < 0x100000) is invalid by construction.
//
// The legacy 32-byte QNXT v1 header is not accepted.  parse_header() returns
// DEC_ERR_LEGACY for magic QNXT and DEC_ERR_MAGIC for any other wrong magic; old
// flag values under the QNXC magic fail validation with DEC_ERR_FORMAT.
#ifndef QN_CANONICAL_HPP
#define QN_CANONICAL_HPP

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace qncanon {

enum Status {
    DEC_OK = 0,
    DEC_ERR_ARGUMENT = 1,
    DEC_ERR_TRUNCATED = 2,
    DEC_ERR_MAGIC = 3,
    DEC_ERR_VERSION = 4,
    DEC_ERR_FORMAT = 5,
    DEC_ERR_DIMENSION = 6,
    DEC_ERR_CORRUPT = 7,
    DEC_ERR_INDEX = 8,
    DEC_ERR_TRAILING = 9,
    DEC_ERR_CAPACITY = 10,
    DEC_ERR_UNSUPPORTED = 11,
    DEC_ERR_LEGACY = 12
};

inline const char* status_name(int s) {
    switch (s) {
    case DEC_OK: return "ok";
    case DEC_ERR_ARGUMENT: return "argument";
    case DEC_ERR_TRUNCATED: return "truncated";
    case DEC_ERR_MAGIC: return "magic";
    case DEC_ERR_VERSION: return "version";
    case DEC_ERR_FORMAT: return "format";
    case DEC_ERR_DIMENSION: return "dimension";
    case DEC_ERR_CORRUPT: return "corrupt";
    case DEC_ERR_INDEX: return "index";
    case DEC_ERR_TRAILING: return "trailing";
    case DEC_ERR_CAPACITY: return "capacity";
    case DEC_ERR_UNSUPPORTED: return "unsupported";
    case DEC_ERR_LEGACY: return "legacy";
    default: return "unknown";
    }
}

static const uint32_t kHeaderBytes = 32u;
static const uint8_t kVersion = 1u;
static const uint8_t kMagic[4] = { 'Q', 'N', 'X', 'C' };
static const uint8_t kLegacyMagic[4] = { 'Q', 'N', 'X', 'T' };

// Header byte offsets.
enum Offset {
    OFF_MAGIC = 0,
    OFF_VERSION = 4,
    OFF_LAYOUT = 5,
    OFF_MODEL = 6,
    OFF_ALPHA = 7,
    OFF_WIDTH = 8,
    OFF_HEIGHT = 12,
    OFF_FLAGS = 16,
    OFF_RESERVED0 = 20,
    OFF_TOTAL_TAGS = 24,
    OFF_RESERVED1 = 28
};

// Layout is the base memory layout.  alpha=1 adds the full-resolution A plane:
//   layout 0 + alpha 1 -> RGBA32 (R,G,B,A interleaved)
//   layout 1 + alpha 1 -> YUVA420P (Y | U | V | A)
//   layout 2 + alpha 1 -> NV12A (Y | UV | A)
enum Layout { LAYOUT_RGB24 = 0, LAYOUT_I420 = 1, LAYOUT_NV12 = 2, LAYOUT_COUNT = 3 };
inline const char* layout_name(int l) {
    return l == LAYOUT_RGB24 ? "rgb24" : (l == LAYOUT_I420 ? "i420" : (l == LAYOUT_NV12 ? "nv12" : "unknown"));
}
inline const char* layout_name_ex(int l, int alpha) {
    if (alpha == 0) return layout_name(l);
    if (l == LAYOUT_RGB24) return "rgba32";
    if (l == LAYOUT_I420) return "yuva420p";
    if (l == LAYOUT_NV12) return "nv12a";
    return "unknown";
}
inline int layout_model(int l) { return l == LAYOUT_RGB24 ? 0 : 1; }
inline int layout_sampling(int l) { return l == LAYOUT_RGB24 ? 0 : 2; }
inline bool layout_is_420(int l) { return l == LAYOUT_I420 || l == LAYOUT_NV12; }
inline bool layout_is_nv12(int l) { return l == LAYOUT_NV12; }

// Tier policy: the five legal tier masks of canonical v1.
enum Policy {
    POLICY_2_4 = 0,
    POLICY_2_3_4 = 1,
    POLICY_2_4_5 = 2,
    POLICY_2_3_4_5 = 3,
    POLICY_FULL = 4,
    POLICY_COUNT = 5
};
inline int policy_mask(int p) {
    switch (p) {
    case POLICY_2_4: return 0x05;
    case POLICY_2_3_4: return 0x07;
    case POLICY_2_4_5: return 0x0D;
    case POLICY_2_3_4_5: return 0x0F;
    case POLICY_FULL: return 0x1F;
    default: return 0;
    }
}
inline int mask_policy(int mask) {
    switch (mask) {
    case 0x05: return POLICY_2_4;
    case 0x07: return POLICY_2_3_4;
    case 0x0D: return POLICY_2_4_5;
    case 0x0F: return POLICY_2_3_4_5;
    case 0x1F: return POLICY_FULL;
    default: return -1;
    }
}
inline const char* policy_name(int p) {
    switch (p) {
    case POLICY_2_4: return "2_4";
    case POLICY_2_3_4: return "2_3_4";
    case POLICY_2_4_5: return "2_4_5";
    case POLICY_2_3_4_5: return "2_3_4_5";
    case POLICY_FULL: return "full";
    default: return "unknown";
    }
}
inline bool tier_mask_allowed(uint32_t m) {
    return m == 0x05u || m == 0x07u || m == 0x0Du || m == 0x0Fu || m == 0x1Fu;
}

// Tag values (identical to the tier prototype for RUN/DIFF2/DIFF4/RAW).
static const uint8_t TAG_RUN = 0x00u;
static const uint8_t TAG_DIFF2 = 0x01u;
static const uint8_t TAG_DIFF4 = 0x02u;
static const uint8_t TAG_RAW = 0x03u;
static const uint8_t TAG_DIFF3 = 0x06u;
static const uint8_t TAG_DIFF5 = 0x07u;
static const uint8_t TAG_DIFF6 = 0x08u;
inline const char* tag_name(uint32_t t) {
    switch (t) {
    case TAG_RUN: return "RUN";
    case TAG_DIFF2: return "DIFF2";
    case TAG_DIFF4: return "DIFF4";
    case TAG_RAW: return "RAW";
    case TAG_DIFF3: return "DIFF3";
    case TAG_DIFF5: return "DIFF5";
    case TAG_DIFF6: return "DIFF6";
    default: return "invalid";
    }
}
// Canonical v1 tag set for a tier mask: RUN, DIFF2, DIFF4 and RAW always; DIFF3
// requires mask bit 1 (0x02), DIFF5 bit 3 (0x08), DIFF6 bit 4 (0x10).  Every other
// tag byte (0x04, 0x05, 0x09..0x3F, 0x40..0x7F INDEX, 0x80..0xFF) is invalid.
inline bool tag_allowed(uint32_t mask, uint32_t tag) {
    switch (tag) {
    case TAG_RUN: case TAG_DIFF2: case TAG_DIFF4: case TAG_RAW: return true;
    case TAG_DIFF3: return (mask & 0x02u) != 0u;
    case TAG_DIFF5: return (mask & 0x08u) != 0u;
    case TAG_DIFF6: return (mask & 0x10u) != 0u;
    default: return false;
    }
}

// Flags bit layout.
static const uint32_t FLAG_CANONICAL = 0x80000000u;
static const uint32_t FLAG_TIER_MASK = 0x0000001Fu;
static const uint32_t FLAG_RESERVED0 = 0x000000E0u;
static const uint32_t FLAG_DICT_SHIFT = 8;
static const uint32_t FLAG_DICT_MASK = 0x00000F00u;
static const uint32_t FLAG_ALPHA_CODING_SHIFT = 12;
static const uint32_t FLAG_ALPHA_CODING_MASK = 0x0000F000u;
static const uint32_t FLAG_SHARED_SHIFT = 16;
static const uint32_t FLAG_SHARED_MASK = 0x000F0000u;
static const uint32_t FLAG_SLICE_SHIFT = 20;
static const uint32_t FLAG_SLICE_MASK = 0x00F00000u;
static const uint32_t FLAG_RESERVED1 = 0x7F000000u;
static const uint32_t FLAG_DEFINED = FLAG_CANONICAL | FLAG_TIER_MASK;

inline uint32_t rd32le(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
inline void wr32le(uint8_t* p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFFu); p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu); p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

// Canonical v1 flags for a legal tier mask (returns 0 for an illegal mask).
inline uint32_t canonical_flags(int tier_mask) {
    if (!tier_mask_allowed((uint32_t)tier_mask)) return 0u;
    return FLAG_CANONICAL | (uint32_t)tier_mask;
}

// Number of full 16-sample blocks (tagged blocks) implied by layout+alpha+geometry.
// Short tails of length < 16 carry raw samples without a tag and are not counted.
// Alpha blocks (RGBA32: R,G,B,A; 420+alpha: Y blocks repeated for the full-resolution A
// plane) are included, matching the alpha workstream's block order.
inline uint64_t expected_full_tags(int layout, int alpha, uint32_t W, uint32_t H) {
    if (W == 0u || H == 0u) return 0u;
    if (layout == LAYOUT_RGB24) {
        return (uint64_t)H * (uint64_t)(W / 16u) * (alpha ? 4u : 3u);
    }
    const uint32_t cw = (W + 1u) / 2u;
    const uint32_t group_rows = (H + 1u) / 2u;
    const uint32_t groups_x = (W + 31u) / 32u;
    uint64_t t = 0;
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
            if (l0 == 16u) ++t;
            if (l1 == 16u) ++t;
            if (lower) { if (l0 == 16u) ++t; if (l1 == 16u) ++t; }
            if (lc == 16u) t += 2u;
            if (alpha) {
                if (l0 == 16u) ++t;
                if (l1 == 16u) ++t;
                if (lower) { if (l0 == 16u) ++t; if (l1 == 16u) ++t; }
            }
        }
    }
    return t;
}

// Raw sample bytes of the decoded frame for a layout+alpha.
inline uint64_t raw_bytes_for(int layout, int alpha, uint32_t W, uint32_t H) {
    if (layout == LAYOUT_RGB24) return (uint64_t)W * (uint64_t)H * (alpha ? 4u : 3u);
    const uint32_t cw = (W + 1u) / 2u, ch = (H + 1u) / 2u;
    uint64_t n = (uint64_t)W * H + 2u * (uint64_t)cw * ch;
    if (alpha) n += (uint64_t)W * H;
    return n;
}

// Worst-case canonical stream size: 32-byte header + raw samples + one tag per full block.
inline uint64_t encode_bound(int layout, int alpha, uint32_t W, uint32_t H) {
    return (uint64_t)kHeaderBytes + raw_bytes_for(layout, alpha, W, H) + expected_full_tags(layout, alpha, W, H);
}

struct Header {
    uint8_t version = 0;
    uint8_t layout = 0;
    uint8_t model = 0;
    uint8_t alpha = 0;
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t flags = 0;
    uint32_t tier_mask = 0;
    uint32_t dict_mode = 0;
    uint32_t alpha_coding = 0;
    uint32_t shared_mode = 0;
    uint32_t slice_mode = 0;
    uint32_t total_tags = 0;
};

// Validate a canonical v1 header.  Order of checks (and therefore the error code
// for a header with several defects): size -> magic -> version -> flags -> layout ->
// model/alpha -> dimensions -> reserved bytes.  total_tags is not compared here:
// the decoder checks it after consuming the payload so that truncation errors keep
// precedence over a wrong tag count, as in the experimental decoders.
inline int parse_header(const uint8_t* src, size_t n, Header* out) {
    if (!src || !out) return DEC_ERR_ARGUMENT;
    if (n < (size_t)kHeaderBytes) return DEC_ERR_TRUNCATED;
    if (std::memcmp(src, kLegacyMagic, 4) == 0) return DEC_ERR_LEGACY;
    if (std::memcmp(src, kMagic, 4) != 0) return DEC_ERR_MAGIC;
    if (src[OFF_VERSION] != kVersion) return DEC_ERR_VERSION;
    const uint32_t flags = rd32le(src + OFF_FLAGS);
    if ((flags & ~FLAG_DEFINED) != 0u) return DEC_ERR_FORMAT;
    if ((flags & FLAG_CANONICAL) == 0u) return DEC_ERR_FORMAT;
    const uint32_t mask = flags & FLAG_TIER_MASK;
    if (!tier_mask_allowed(mask)) return DEC_ERR_FORMAT;
    const uint8_t layout = src[OFF_LAYOUT];
    if (layout >= (uint8_t)LAYOUT_COUNT) return DEC_ERR_FORMAT;
    const uint8_t model = src[OFF_MODEL];
    if ((int)model != layout_model((int)layout)) return DEC_ERR_FORMAT;
    const uint8_t alpha = src[OFF_ALPHA];
    if (alpha > 1u) return DEC_ERR_FORMAT;
    const uint32_t W = rd32le(src + OFF_WIDTH);
    const uint32_t H = rd32le(src + OFF_HEIGHT);
    if (W == 0u || H == 0u || W > 0x7FFFFFFFu || H > 0x7FFFFFFFu) return DEC_ERR_DIMENSION;
    for (int i = 0; i < 4; ++i) {
        if (src[OFF_RESERVED0 + i] != 0u) return DEC_ERR_CORRUPT;
        if (src[OFF_RESERVED1 + i] != 0u) return DEC_ERR_CORRUPT;
    }
    out->version = src[OFF_VERSION];
    out->layout = layout;
    out->model = model;
    out->alpha = alpha;
    out->width = W;
    out->height = H;
    out->flags = flags;
    out->tier_mask = mask;
    out->dict_mode = (flags & FLAG_DICT_MASK) >> FLAG_DICT_SHIFT;
    out->alpha_coding = (flags & FLAG_ALPHA_CODING_MASK) >> FLAG_ALPHA_CODING_SHIFT;
    out->shared_mode = (flags & FLAG_SHARED_MASK) >> FLAG_SHARED_SHIFT;
    out->slice_mode = (flags & FLAG_SLICE_MASK) >> FLAG_SLICE_SHIFT;
    out->total_tags = rd32le(src + OFF_TOTAL_TAGS);
    // expected_full_tags() is O(W/32 * H/2) and is therefore NOT called here: the
    // decoder checks the tag count against total_tags at the end, and the encoder
    // calls expected_full_tags() once when building the header.
    return DEC_OK;
}

// Write the complete 32-byte canonical header.  The encoder computes total_tags
// from geometry before the first payload byte and never rewrites the header.
inline int build_header(uint8_t* dst, int layout, int alpha, uint32_t W, uint32_t H, int tier_mask) {
    if (!dst) return DEC_ERR_ARGUMENT;
    if (layout < 0 || layout >= (int)LAYOUT_COUNT) return DEC_ERR_ARGUMENT;
    if (alpha != 0 && alpha != 1) return DEC_ERR_ARGUMENT;
    if (!tier_mask_allowed((uint32_t)tier_mask)) return DEC_ERR_UNSUPPORTED;
    if (W == 0u || H == 0u || W > 0x7FFFFFFFu || H > 0x7FFFFFFFu) return DEC_ERR_DIMENSION;
    const uint64_t tags = expected_full_tags(layout, alpha, W, H);
    if (tags > 0xFFFFFFFFull) return DEC_ERR_UNSUPPORTED;
    std::memset(dst, 0, kHeaderBytes);
    std::memcpy(dst, kMagic, 4);
    dst[OFF_VERSION] = kVersion;
    dst[OFF_LAYOUT] = (uint8_t)layout;
    dst[OFF_MODEL] = (uint8_t)layout_model(layout);
    dst[OFF_ALPHA] = (uint8_t)alpha;
    wr32le(dst + OFF_WIDTH, W);
    wr32le(dst + OFF_HEIGHT, H);
    wr32le(dst + OFF_FLAGS, canonical_flags(tier_mask));
    wr32le(dst + OFF_TOTAL_TAGS, (uint32_t)tags);
    return DEC_OK;
}

// Legacy experimental flags values (all < 0x100000, never canonical).  Kept as a
// documented rejection table for tests and for CANONICAL_FLAGS.md.
inline const char* legacy_flags_origin(uint32_t flags) {
    switch (flags) {
    case 4u: return "prototype/dict-opt/lean-tiers {2,4} none";
    case 5u: return "prototype/dict-opt {2,4} direct-FNV";
    case 6u: return "prototype/dict-opt {2,4} FIFO";
    case 0x404u: return "tiers-fast/dict-tiers {2,4,5} none (bit10)";
    case 0x405u: return "tiers-fast/dict-tiers {2,4,5} direct-FNV";
    case 0x406u: return "tiers-fast/dict-tiers {2,4,5} FIFO";
    case 0x805u: return "dict-opt/dict-tiers {2,4} direct-fast (bit11)";
    case 0xC05u: return "dict-tiers {2,4,5} direct-fast";
    case 0x5C04u: return "lean-hot/lean-tiers/geometry/isa-opt/alpha {2,4}";
    case 0x7C04u: return "lean {2,3,4}";
    case 0xDC04u: return "lean-hot/alpha {2,4,5}";
    case 0xFC04u: return "lean {2,3,4,5}";
    case 0x1FC04u: return "lean full {2,3,4,5,6}";
    default: return nullptr;
    }
}

} // namespace qncanon

#endif // QN_CANONICAL_HPP
