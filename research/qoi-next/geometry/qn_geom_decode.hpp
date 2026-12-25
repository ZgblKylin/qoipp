// QOI Next "lean-hot" experimental codec (decoder).
//
// EXPERIMENT ONLY, not the prototype bitstream and not a frozen format.
// Copy of lean-tiers/qn_lean_decode.hpp with the hotpath non-DIFF4 inlining
// merged in: every enabled residual tier (DIFF2/DIFF3/DIFF4/DIFF5/DIFF6), RUN
// and RAW are handled inline in the SIMD block loop (vector RUN store, 16-byte
// RAW load/store, SSE2 unpack + prefix sum).  Only short tails, the sub-17-byte
// boundary and malformed/disabled tags leave the hot loop.  There is no
// dictionary, so there are no dictionary writes and no speculative re-run.
// One templated implementation covers five compile-time tier masks over the
// fixed subset: LEFT prediction, no dictionary, alpha=0, single slice,
// 16-sample blocks, 32-byte header, RUN and RAW retained.
//
// Stream header: magic QNXT, version 1, model 0/1, sampling 0/2, alpha 0,
// width/height, flags at offset 16, total_tags at offset 24, other reserved
// bytes zero.  flags = (1<<2) | (1<<10) | (1<<11) | (mask << 12), where the
// five low bits of mask enable DIFF2..DIFF6 (bit 0 = DIFF2, bit 4 = DIFF6).
// The mask is part of the header so streams of different policies are
// distinguishable and cannot be confused with prototype or tiers-fast
// streams.  total_tags is computed from geometry before the first payload
// byte is written; the encoder never returns to the header.
//
// Tags: RUN 0x00, DIFF2 0x01, DIFF4 0x02, RAW 0x03, DIFF3 0x06, DIFF5 0x07,
// DIFF6 0x08.  An enabled b-bit tier carries ceil(16*b/8) = 2*b payload bytes,
// 16 two's-complement residuals packed LSB-first, one per sample bit offset
// i*b.  Tags of disabled tiers and dictionary/index tags are rejected.
#ifndef QN_GEOM_DECODE_HPP
#define QN_GEOM_DECODE_HPP

#include <cstddef>
#include <cstdint>
#include <cstring>

#if defined(__SSE2__) && !defined(QN_LEAN_NO_SIMD)
#include <emmintrin.h>
#define QNL_HAVE_SSE2 1
#else
#define QNL_HAVE_SSE2 0
#endif

#if defined(__GNUC__) || defined(__clang__)
#define QNL_ALWAYS_INLINE __attribute__((always_inline)) inline
#define QNL_NOINLINE __attribute__((noinline))
#define QNL_RESTRICT __restrict
#else
#define QNL_ALWAYS_INLINE inline
#define QNL_NOINLINE
#define QNL_RESTRICT
#endif

// Geometry experiment knob: force even W%32==0/H-even frames through the
// generalized arbitrary-geometry SIMD path (used only by the parity suite to
// exercise that path on even geometries; the default build keeps the original
// even-geometry fast loop byte-for-byte).
#ifndef QN_GEOM_FORCE_GENERAL
#define QN_GEOM_FORCE_GENERAL 0
#endif

namespace qngeom {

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
    DEC_ERR_UNSUPPORTED = 11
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
    default: return "unknown";
    }
}

enum UnpackKind { UNPACK_SCALAR = 0, UNPACK_SIMD = 1 };
inline const char* unpack_name(int u) { return u == UNPACK_SCALAR ? "scalar" : (u == UNPACK_SIMD ? "simd" : "unknown"); }

// Mask bits: bit (b-2) enables the b-bit tier, b in 2..6.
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
// Lookup bytes used by the SIMD unpacker for one policy (static tables).
inline size_t policy_lut_bytes(int p) {
    const int m = policy_mask(p);
    return 1024u + ((m & 0x08) ? 2048u : 0u) + ((m & 0x10) ? 8192u : 0u);
}

enum Layout { LAYOUT_RGB24 = 0, LAYOUT_I420 = 1, LAYOUT_NV12 = 2 };
inline const char* layout_name(int l) {
    return l == LAYOUT_RGB24 ? "rgb24" : (l == LAYOUT_I420 ? "i420" : (l == LAYOUT_NV12 ? "nv12" : "unknown"));
}

static const uint32_t kFlagDiff2 = 1u << 2;
static const uint32_t kFlagTiers = 1u << 10;
static const uint32_t kFlagLean = 1u << 11;
static const uint32_t kPolicyMaskShift = 12;
static const uint8_t TAG_RUN = 0x00u;
static const uint8_t TAG_DIFF2 = 0x01u;
static const uint8_t TAG_DIFF4 = 0x02u;
static const uint8_t TAG_RAW = 0x03u;
static const uint8_t TAG_DIFF3 = 0x06u;
static const uint8_t TAG_DIFF5 = 0x07u;
static const uint8_t TAG_DIFF6 = 0x08u;

inline uint32_t stream_flags(int mask) {
    return kFlagDiff2 | kFlagTiers | kFlagLean | ((uint32_t)mask << kPolicyMaskShift);
}

// Number of tagged full blocks implied by geometry.  The encoder writes this
// value into the header before emitting payload; the decoder counts tags
// while decoding and checks the count at the end of the frame.
inline uint64_t expected_full_tags(int layout, uint32_t W, uint32_t H) {
    if (W == 0u || H == 0u) return 0u;
    if (layout == LAYOUT_RGB24) return (uint64_t)H * (uint64_t)(W / 16u) * 3u;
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
        }
    }
    return t;
}

inline uint64_t raw_bytes_for(int layout, uint32_t W, uint32_t H) {
    if (layout == LAYOUT_RGB24) return (uint64_t)W * H * 3u;
    const uint32_t cw = (W + 1u) / 2u, ch = (H + 1u) / 2u;
    return (uint64_t)W * H + 2u * (uint64_t)cw * ch;
}

// Worst-case stream size: header + raw samples + one tag per full block.
inline size_t encode_bound(int layout, uint32_t W, uint32_t H) {
    return (size_t)(32u + raw_bytes_for(layout, W, H) + expected_full_tags(layout, W, H));
}

// Small lookup tables, sized by the policy mask.  Built once per process.
template <int MASK>
struct LeanTables {
    uint32_t lut2[256];
    uint16_t lut10[(MASK & 0x08) ? 1024 : 1];
    uint16_t lut12[(MASK & 0x10) ? 4096 : 1];
    LeanTables() {
        for (uint32_t x = 0; x < 256u; ++x) {
            uint32_t r = 0;
            for (int i = 0; i < 4; ++i) {
                const uint32_t v = (x >> (2 * i)) & 3u;
                const int s = (v >= 2u) ? (int)v - 4 : (int)v;
                r |= (uint32_t)(uint8_t)(int8_t)s << (8 * i);
            }
            lut2[x] = r;
        }
        for (uint32_t x = 0; x < ((MASK & 0x08) ? 1024u : 1u); ++x) {
            const uint32_t a = x & 31u, b = (x >> 5) & 31u;
            const int sa = (a >= 16u) ? (int)a - 32 : (int)a;
            const int sb = (b >= 16u) ? (int)b - 32 : (int)b;
            lut10[x] = (uint16_t)((uint32_t)(uint8_t)(int8_t)sa | ((uint32_t)(uint8_t)(int8_t)sb << 8));
        }
        for (uint32_t x = 0; x < ((MASK & 0x10) ? 4096u : 1u); ++x) {
            const uint32_t a = x & 63u, b = (x >> 6) & 63u;
            const int sa = (a >= 32u) ? (int)a - 64 : (int)a;
            const int sb = (b >= 32u) ? (int)b - 64 : (int)b;
            lut12[x] = (uint16_t)((uint32_t)(uint8_t)(int8_t)sa | ((uint32_t)(uint8_t)(int8_t)sb << 8));
        }
    }
};
template <int MASK>
inline const LeanTables<MASK>& lean_tables() {
    static const LeanTables<MASK> t;
    return t;
}

namespace detail {

inline uint32_t rd32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
inline uint64_t ld64(const uint8_t* p) {
    uint64_t v;
    std::memcpy(&v, p, sizeof v);
    return v;
}
inline void st64(uint8_t* p, uint64_t v) { std::memcpy(p, &v, sizeof v); }
inline void st32(uint8_t* p, uint32_t v) { std::memcpy(p, &v, sizeof v); }

template <int B>
QNL_ALWAYS_INLINE uint8_t unpack_scalar_tier(const uint8_t* p, uint8_t left, uint8_t* out) {
    const uint32_t mask = (1u << B) - 1u;
    const int sign = 1 << (B - 1);
    uint8_t acc = left;
    uint32_t buf = 0;
    int nbits = 0;
    int q = 0;
    for (int i = 0; i < 16; ++i) {
        while (nbits < B) {
            buf |= (uint32_t)p[q++] << nbits;
            nbits += 8;
        }
        const uint32_t raw = buf & mask;
        buf >>= B;
        nbits -= B;
        const int r = ((int)raw & sign) ? (int)raw - (1 << B) : (int)raw;
        acc = (uint8_t)(acc + r);
        out[i] = acc;
    }
    return acc;
}

// Extracts the 16 signed residuals without accumulation (same bit order).
template <int B>
QNL_ALWAYS_INLINE void unpack_scalar_residuals(const uint8_t* p, uint8_t* res) {
    const uint32_t mask = (1u << B) - 1u;
    const int sign = 1 << (B - 1);
    uint32_t buf = 0;
    int nbits = 0;
    int q = 0;
    for (int i = 0; i < 16; ++i) {
        while (nbits < B) {
            buf |= (uint32_t)p[q++] << nbits;
            nbits += 8;
        }
        const uint32_t raw = buf & mask;
        buf >>= B;
        nbits -= B;
        res[i] = (uint8_t)(uint16_t)(((int)raw & sign) ? (int)raw - (1 << B) : (int)raw);
    }
}

#if QNL_HAVE_SSE2
namespace simd {

QNL_ALWAYS_INLINE __m128i bcast(uint8_t v) { return _mm_set1_epi8((char)v); }
QNL_ALWAYS_INLINE __m128i bcast_last(__m128i x) {
    __m128i t = _mm_srli_si128(x, 15);
    t = _mm_unpacklo_epi8(t, t);
    t = _mm_unpacklo_epi16(t, t);
    return _mm_shuffle_epi32(t, 0);
}
// Inclusive byte prefix sum of 16 signed residuals, add left, store, return
// the broadcast of the last output byte for the next block.
QNL_ALWAYS_INLINE __m128i finish(__m128i x, __m128i leftv, uint8_t* out) {
    x = _mm_add_epi8(x, _mm_slli_si128(x, 1));
    x = _mm_add_epi8(x, _mm_slli_si128(x, 2));
    x = _mm_add_epi8(x, _mm_slli_si128(x, 4));
    x = _mm_add_epi8(x, _mm_slli_si128(x, 8));
    x = _mm_add_epi8(x, leftv);
    _mm_storeu_si128(reinterpret_cast<__m128i*>(out), x);
    return bcast_last(x);
}

template <int MASK>
QNL_ALWAYS_INLINE __m128i expand2(const uint8_t* p) {
    uint32_t w;
    std::memcpy(&w, p, 4);
    const LeanTables<MASK>& t = lean_tables<MASK>();
    const uint64_t lo = (uint64_t)t.lut2[w & 255u] | ((uint64_t)t.lut2[(w >> 8) & 255u] << 32);
    const uint64_t hi = (uint64_t)t.lut2[(w >> 16) & 255u] | ((uint64_t)t.lut2[(w >> 24) & 255u] << 32);
    return _mm_set_epi64x((long long)hi, (long long)lo);
}

template <int MASK>
QNL_ALWAYS_INLINE __m128i expand3(const uint8_t* p) {
    uint64_t w;
    std::memcpy(&w, p, 8);
    const uint32_t g0 = (uint32_t)(w & 0xFFFu);
    const uint32_t g1 = (uint32_t)((w >> 12) & 0xFFFu);
    const uint32_t g2 = (uint32_t)((w >> 24) & 0xFFFu);
    const uint32_t g3 = (uint32_t)((w >> 36) & 0xFFFu);
    const uint64_t d0 = (uint64_t)(g0 << 1) * 0x0001000100010001ULL;
    const uint64_t d1 = (uint64_t)(g1 << 1) * 0x0001000100010001ULL;
    const uint64_t d2 = (uint64_t)(g2 << 1) * 0x0001000100010001ULL;
    const uint64_t d3 = (uint64_t)(g3 << 1) * 0x0001000100010001ULL;
    const __m128i a = _mm_set_epi64x((long long)d1, (long long)d0);
    const __m128i b = _mm_set_epi64x((long long)d3, (long long)d2);
    const __m128i mm = _mm_set_epi16(64, 512, 4096, 32768, 64, 512, 4096, 32768);
    const __m128i seven = _mm_set1_epi16(7);
    const __m128i four = _mm_set1_epi16(4);
    __m128i va = _mm_sub_epi16(_mm_xor_si128(_mm_and_si128(_mm_mulhi_epu16(a, mm), seven), four), four);
    __m128i vb = _mm_sub_epi16(_mm_xor_si128(_mm_and_si128(_mm_mulhi_epu16(b, mm), seven), four), four);
    return _mm_packs_epi16(va, vb);
}

QNL_ALWAYS_INLINE __m128i expand4(const uint8_t* p) {
    const __m128i v = _mm_loadl_epi64(reinterpret_cast<const __m128i*>(p));
    const __m128i m = _mm_set1_epi8(0x0F);
    const __m128i lo = _mm_and_si128(v, m);
    const __m128i hi = _mm_and_si128(_mm_srli_epi16(v, 4), m);
    __m128i x = _mm_unpacklo_epi8(lo, hi);
    const __m128i s8 = _mm_set1_epi8(0x08);
    x = _mm_sub_epi8(_mm_xor_si128(x, s8), s8);
    return x;
}

template <int MASK>
QNL_ALWAYS_INLINE __m128i expand5(const uint8_t* p) {
    uint64_t lo;
    std::memcpy(&lo, p, 8);
    uint16_t tail;
    std::memcpy(&tail, p + 8, 2);
    const uint32_t w0 = (uint32_t)lo;
    const uint32_t w1 = (uint32_t)(lo >> 32);
    const uint32_t t = (uint32_t)tail;
    const uint32_t g0 = w0 & 0x3FFu;
    const uint32_t g1 = (w0 >> 10) & 0x3FFu;
    const uint32_t g2 = (w0 >> 20) & 0x3FFu;
    const uint32_t g3 = (uint32_t)((lo >> 30) & 0x3FFu);
    const uint32_t g4 = (w1 >> 8) & 0x3FFu;
    const uint32_t g5 = (w1 >> 18) & 0x3FFu;
    const uint32_t g6 = ((w1 >> 28) & 0xFu) | ((t & 0x3Fu) << 4);
    const uint32_t g7 = (t >> 6) & 0x3FFu;
    const uint16_t* lut = lean_tables<MASK>().lut10;
    const uint64_t a = (uint64_t)lut[g0] | ((uint64_t)lut[g1] << 16) | ((uint64_t)lut[g2] << 32) | ((uint64_t)lut[g3] << 48);
    const uint64_t b = (uint64_t)lut[g4] | ((uint64_t)lut[g5] << 16) | ((uint64_t)lut[g6] << 32) | ((uint64_t)lut[g7] << 48);
    return _mm_set_epi64x((long long)b, (long long)a);
}

template <int MASK>
QNL_ALWAYS_INLINE __m128i expand6(const uint8_t* p) {
    uint64_t w0, w1;
    std::memcpy(&w0, p, 8);
    std::memcpy(&w1, p + 4, 8);
    const uint32_t g0 = (uint32_t)(w0 & 0xFFFu);
    const uint32_t g1 = (uint32_t)((w0 >> 12) & 0xFFFu);
    const uint32_t g2 = (uint32_t)((w0 >> 24) & 0xFFFu);
    const uint32_t g3 = (uint32_t)((w0 >> 36) & 0xFFFu);
    const uint32_t g4 = (uint32_t)((w0 >> 48) & 0xFFFu);
    const uint32_t g5 = (uint32_t)((w0 >> 60) & 0xFu) | (((uint32_t)(w1 >> 32) & 0xFFu) << 4);
    const uint32_t g6 = (uint32_t)((w1 >> 40) & 0xFFFu);
    const uint32_t g7 = (uint32_t)((w1 >> 52) & 0xFFFu);
    const uint16_t* lut = lean_tables<MASK>().lut12;
    const uint64_t a = (uint64_t)lut[g0] | ((uint64_t)lut[g1] << 16) | ((uint64_t)lut[g2] << 32) | ((uint64_t)lut[g3] << 48);
    const uint64_t b = (uint64_t)lut[g4] | ((uint64_t)lut[g5] << 16) | ((uint64_t)lut[g6] << 32) | ((uint64_t)lut[g7] << 48);
    return _mm_set_epi64x((long long)b, (long long)a);
}

} // namespace simd
#endif

struct ColdResult {
    int err;
    const uint8_t* p;
    uint8_t left;
};

// RUN / RAW and error handling; no dictionary exists in this subset.
QNL_NOINLINE ColdResult decode_other_slow(const uint8_t* p, const uint8_t* end, uint8_t tag,
                                          uint8_t left, uint8_t* QNL_RESTRICT out) {
    if (tag == TAG_RUN) {
        std::memset(out, left, 16u);
        return ColdResult{DEC_OK, p, left};
    }
    if (tag == TAG_RAW) {
        if ((size_t)(end - p) < 16u) return ColdResult{DEC_ERR_TRUNCATED, p, left};
        std::memcpy(out, p, 16u);
        return ColdResult{DEC_OK, p + 16u, out[15]};
    }
    return ColdResult{DEC_ERR_CORRUPT, p, left};
}

// Fully bounds-checked scalar block decoder (edge blocks and generic geometry).
template <int MASK>
QNL_ALWAYS_INLINE int decode_block_scalar(const uint8_t*& p, const uint8_t* end, uint32_t& tags,
                                          uint8_t& left, uint8_t* out) {
    if (p >= end) return DEC_ERR_TRUNCATED;
    const uint8_t tag = *p++;
    tags++;
    if (tag == TAG_RUN) { std::memset(out, left, 16u); return DEC_OK; }
    if (tag == TAG_DIFF2) {
        if ((size_t)(end - p) < 4u) return DEC_ERR_TRUNCATED;
        left = unpack_scalar_tier<2>(p, left, out); p += 4u; return DEC_OK;
    }
    if (tag == TAG_DIFF4) {
        if ((size_t)(end - p) < 8u) return DEC_ERR_TRUNCATED;
        left = unpack_scalar_tier<4>(p, left, out); p += 8u; return DEC_OK;
    }
    if ((MASK & 0x02) && tag == TAG_DIFF3) {
        if ((size_t)(end - p) < 6u) return DEC_ERR_TRUNCATED;
        left = unpack_scalar_tier<3>(p, left, out); p += 6u; return DEC_OK;
    }
    if ((MASK & 0x08) && tag == TAG_DIFF5) {
        if ((size_t)(end - p) < 10u) return DEC_ERR_TRUNCATED;
        left = unpack_scalar_tier<5>(p, left, out); p += 10u; return DEC_OK;
    }
    if ((MASK & 0x10) && tag == TAG_DIFF6) {
        if ((size_t)(end - p) < 12u) return DEC_ERR_TRUNCATED;
        left = unpack_scalar_tier<6>(p, left, out); p += 12u; return DEC_OK;
    }
    if (tag == TAG_RAW) {
        if ((size_t)(end - p) < 16u) return DEC_ERR_TRUNCATED;
        std::memcpy(out, p, 16u);
        p += 16u;
        left = out[15];
        return DEC_OK;
    }
    return DEC_ERR_CORRUPT;
}

template <int MASK>
QNL_NOINLINE int decode_block_edge_scalar(const uint8_t*& p, const uint8_t* end, uint32_t& tags,
                                          uint8_t& left, uint8_t* out) {
    return decode_block_scalar<MASK>(p, end, tags, left, out);
}

#if QNL_HAVE_SSE2
// SIMD inlining policy, chosen at compile time (ablation knob):
//   0: inline DIFF4 only.
//   1: inline DIFF2/DIFF3/DIFF4 when enabled; DIFF5/DIFF6 cold.
//   2 (default): inline every enabled tier.
//   3: inline DIFF4 and DIFF3 when enabled; DIFF2/DIFF5/DIFF6 cold.
#ifndef QNL_SIMD_LAYOUT
#define QNL_SIMD_LAYOUT 2
#endif

template <int MASK, int B>
struct InlineTier {
    static const bool enabled = (MASK & (1 << (B - 2))) != 0;
    static const bool value = enabled && (
        (QNL_SIMD_LAYOUT == 2) ||
        (QNL_SIMD_LAYOUT == 1 && B <= 4) ||
        (QNL_SIMD_LAYOUT == 0 && B == 4) ||
        (QNL_SIMD_LAYOUT == 3 && (B == 4 || B == 3)));
};

// Out-of-line handler for enabled tiers that are not inlined, plus RUN/RAW.
// Entry contract: at least 16 payload bytes remain after the tag, so every
// fixed tier payload and the 16-byte RAW payload can be loaded safely.
template <int MASK>
QNL_NOINLINE ColdResult decode_noninline_simd(const uint8_t* p, const uint8_t* end, uint8_t tag,
                                              uint8_t left, uint8_t* out) {
    if ((MASK & 0x02) && !InlineTier<MASK, 3>::value && tag == TAG_DIFF3) {
        const __m128i last = simd::finish(simd::expand3<MASK>(p), simd::bcast(left), out);
        return ColdResult{DEC_OK, p + 6u, (uint8_t)_mm_cvtsi128_si32(last)};
    }
    if ((MASK & 0x08) && !InlineTier<MASK, 5>::value && tag == TAG_DIFF5) {
        const __m128i last = simd::finish(simd::expand5<MASK>(p), simd::bcast(left), out);
        return ColdResult{DEC_OK, p + 10u, (uint8_t)_mm_cvtsi128_si32(last)};
    }
    if ((MASK & 0x10) && !InlineTier<MASK, 6>::value && tag == TAG_DIFF6) {
        const __m128i last = simd::finish(simd::expand6<MASK>(p), simd::bcast(left), out);
        return ColdResult{DEC_OK, p + 12u, (uint8_t)_mm_cvtsi128_si32(last)};
    }
    if ((MASK & 0x01) && !InlineTier<MASK, 2>::value && tag == TAG_DIFF2) {
        const __m128i last = simd::finish(simd::expand2<MASK>(p), simd::bcast(left), out);
        return ColdResult{DEC_OK, p + 4u, (uint8_t)_mm_cvtsi128_si32(last)};
    }
    return decode_other_slow(p, end, tag, left, out);
}

// Hot SIMD block handler: DIFF4, RUN, DIFF2, RAW, DIFF5 (and whichever of
// DIFF3/DIFF6 the layout macro inlines) are all handled inline.  RUN is a
// vector store of the broadcast left state (a filled 16-byte block, leftv is
// unchanged); RAW is a 16-byte load/store with the broadcast of its last byte
// as the new left; DIFF2/DIFF4/DIFF5 unpack to residuals and prefix-sum in
// registers.  The 4:2:0 loop below calls this for both Y rows and for the U/V
// blocks (NV12 interleaves the two 16-byte blocks on write-back).
// Only the sub-17-byte boundary/tail (scalar bounds-checked path), enabled
// tiers left out by the compile-time layout and malformed or disabled tags
// leave the inline loop.  This subset has no dictionary: every block is
// decoded exactly once, in order, and output bytes are never read back.
// GUARD=false is only used by the 4:2:0 full-geometry SIMD loop after a
// group-level check has proved that six blocks worth of worst-case payload
// (6 x 17 = 102 bytes) remain, so every inline 16-byte RAW load below stays
// inside the caller's buffer.  GUARD=true keeps the per-block boundary check
// used for short tails and all generic geometry.
template <int MASK, bool GUARD = true>
QNL_ALWAYS_INLINE int decode_block_simd(const uint8_t*& p, const uint8_t* end, uint32_t& tags,
                                        __m128i& leftv, uint8_t* QNL_RESTRICT out) {
    if (GUARD) {
        if (__builtin_expect((size_t)(end - p) < 17u, 0)) {
            uint8_t left = (uint8_t)_mm_cvtsi128_si32(leftv);
            const int e = decode_block_edge_scalar<MASK>(p, end, tags, left, out);
            leftv = simd::bcast(left);
            return e;
        }
    }
    const uint8_t tag = *p++;
    tags++;
    if (__builtin_expect(tag == TAG_DIFF4, 1)) {
        leftv = simd::finish(simd::expand4(p), leftv, out); p += 8u;
        return DEC_OK;
    }
    if (tag == TAG_RUN) {
        // leftv is already a broadcast of the current left sample, so a RUN
        // block (16 copies of left) is one vector store; leftv stays as is.
        _mm_storeu_si128(reinterpret_cast<__m128i*>(out), leftv);
        return DEC_OK;
    }
    if (InlineTier<MASK, 2>::value && tag == TAG_DIFF2) {
        leftv = simd::finish(simd::expand2<MASK>(p), leftv, out); p += 4u;
        return DEC_OK;
    }
    if (tag == TAG_RAW) {
        // end - p >= 16 was established above (17 bytes before the tag).
        const __m128i v = _mm_loadu_si128(reinterpret_cast<const __m128i*>(p));
        _mm_storeu_si128(reinterpret_cast<__m128i*>(out), v);
        leftv = simd::bcast_last(v);
        p += 16u;
        return DEC_OK;
    }
    if (InlineTier<MASK, 5>::value && tag == TAG_DIFF5) {
        leftv = simd::finish(simd::expand5<MASK>(p), leftv, out); p += 10u;
        return DEC_OK;
    }
    if (InlineTier<MASK, 3>::value && tag == TAG_DIFF3) {
        leftv = simd::finish(simd::expand3<MASK>(p), leftv, out); p += 6u;
        return DEC_OK;
    }
    if (InlineTier<MASK, 6>::value && tag == TAG_DIFF6) {
        leftv = simd::finish(simd::expand6<MASK>(p), leftv, out); p += 12u;
        return DEC_OK;
    }
    const uint8_t left = (uint8_t)_mm_cvtsi128_si32(leftv);
    ColdResult r = decode_noninline_simd<MASK>(p, end, tag, left, out);
    p = r.p;
    leftv = simd::bcast(r.left);
    return r.err;
}
#endif

template <int MASK>
inline int parse_header(const uint8_t* src, size_t n, uint32_t model, uint32_t sampling,
                        uint32_t W, uint32_t H, const uint8_t** payload, size_t* payload_size) {
    if (!src) return DEC_ERR_ARGUMENT;
    if (n < 32u) return DEC_ERR_TRUNCATED;
    if (src[0] != 'Q' || src[1] != 'N' || src[2] != 'X' || src[3] != 'T') return DEC_ERR_MAGIC;
    if (src[4] != 1u) return DEC_ERR_VERSION;
    if (src[5] != model || src[6] != sampling || src[7] != 0u) return DEC_ERR_FORMAT;
    if (W == 0u || H == 0u) return DEC_ERR_DIMENSION;
    if (rd32(src + 8) != W || rd32(src + 12) != H) return DEC_ERR_DIMENSION;
    if (rd32(src + 16) != stream_flags(MASK)) return DEC_ERR_FORMAT;
    if (src[20] != 0u || src[21] != 0u || src[22] != 0u || src[23] != 0u) return DEC_ERR_CORRUPT;
    if (src[28] != 0u || src[29] != 0u || src[30] != 0u || src[31] != 0u) return DEC_ERR_CORRUPT;
    *payload = src + 32u;
    *payload_size = n - 32u;
    return DEC_OK;
}

QNL_ALWAYS_INLINE int read_tail(const uint8_t*& p, const uint8_t* end, uint32_t len,
                                uint8_t& left, uint8_t* out) {
    if ((size_t)(end - p) < len) return DEC_ERR_TRUNCATED;
    std::memcpy(out, p, len);
    p += len;
    left = out[len - 1u];
    return DEC_OK;
}

QNL_ALWAYS_INLINE void interleave_uv16(const uint8_t* u, const uint8_t* v, uint8_t* out) {
#if QNL_HAVE_SSE2
    __m128i a = _mm_loadu_si128(reinterpret_cast<const __m128i*>(u));
    __m128i b = _mm_loadu_si128(reinterpret_cast<const __m128i*>(v));
    _mm_storeu_si128(reinterpret_cast<__m128i*>(out), _mm_unpacklo_epi8(a, b));
    _mm_storeu_si128(reinterpret_cast<__m128i*>(out + 16), _mm_unpackhi_epi8(a, b));
#else
    for (int i = 0; i < 16; ++i) { out[2 * i] = u[i]; out[2 * i + 1] = v[i]; }
#endif
}

QNL_ALWAYS_INLINE void interleave_rgb16(const uint8_t* r, const uint8_t* g, const uint8_t* b, uint8_t* out) {
    for (int i = 0; i < 16; ++i) { out[3 * i + 0] = r[i]; out[3 * i + 1] = g[i]; out[3 * i + 2] = b[i]; }
}

#if QNL_HAVE_SSE2
// One 32x2 scan group of the full-geometry 4:2:0 SIMD loop: two Y blocks on
// each of the two rows, then the U/V pair (NV12 writes them interleaved, I420
// writes the two planar blocks directly).  GUARANTEED=true skips the per-block
// boundary check because the caller has verified that >= 102 payload bytes
// remain at the start of the group; otherwise the checked block handler is
// used block by block (short tails, last groups of a frame, truncated input).
template <bool NV12, int MASK, bool GUARANTEED>
QNL_ALWAYS_INLINE int decode_group_simd(const uint8_t*& p, const uint8_t* end, uint32_t& tags,
                                        uint32_t gx, uint8_t* row0, uint8_t* row1,
                                        uint8_t* urow, uint8_t* vrow,
                                        __m128i& lY0, __m128i& lY1, __m128i& lU, __m128i& lV) {
    const uint32_t x0 = gx * 32u;
    const uint32_t cx = gx * 16u;
    int e;
    e = decode_block_simd<MASK, !GUARANTEED>(p, end, tags, lY0, row0 + x0); if (e != DEC_OK) return e;
    e = decode_block_simd<MASK, !GUARANTEED>(p, end, tags, lY0, row0 + x0 + 16u); if (e != DEC_OK) return e;
    e = decode_block_simd<MASK, !GUARANTEED>(p, end, tags, lY1, row1 + x0); if (e != DEC_OK) return e;
    e = decode_block_simd<MASK, !GUARANTEED>(p, end, tags, lY1, row1 + x0 + 16u); if (e != DEC_OK) return e;
    if (NV12) {
        alignas(16) uint8_t ub[16], vb[16];
        e = decode_block_simd<MASK, !GUARANTEED>(p, end, tags, lU, ub); if (e != DEC_OK) return e;
        e = decode_block_simd<MASK, !GUARANTEED>(p, end, tags, lV, vb); if (e != DEC_OK) return e;
        interleave_uv16(ub, vb, urow + (size_t)cx * 2u);
    } else {
        e = decode_block_simd<MASK, !GUARANTEED>(p, end, tags, lU, urow + cx); if (e != DEC_OK) return e;
        e = decode_block_simd<MASK, !GUARANTEED>(p, end, tags, lV, vrow + cx); if (e != DEC_OK) return e;
    }
    return DEC_OK;
}

// Final single row (H odd): two full Y blocks on row0 followed by the U/V
// pair.  At most 4 x 17 = 68 payload bytes are consumed.
template <bool NV12, int MASK, bool GUARANTEED>
QNL_ALWAYS_INLINE int decode_group_row0_simd(const uint8_t*& p, const uint8_t* end, uint32_t& tags,
                                             uint32_t gx, uint8_t* row0,
                                             uint8_t* urow, uint8_t* vrow,
                                             __m128i& lY0, __m128i& lU, __m128i& lV) {
    const uint32_t x0 = gx * 32u;
    const uint32_t cx = gx * 16u;
    int e;
    e = decode_block_simd<MASK, !GUARANTEED>(p, end, tags, lY0, row0 + x0); if (e != DEC_OK) return e;
    e = decode_block_simd<MASK, !GUARANTEED>(p, end, tags, lY0, row0 + x0 + 16u); if (e != DEC_OK) return e;
    if (NV12) {
        alignas(16) uint8_t ub[16], vb[16];
        e = decode_block_simd<MASK, !GUARANTEED>(p, end, tags, lU, ub); if (e != DEC_OK) return e;
        e = decode_block_simd<MASK, !GUARANTEED>(p, end, tags, lV, vb); if (e != DEC_OK) return e;
        interleave_uv16(ub, vb, urow + (size_t)cx * 2u);
    } else {
        e = decode_block_simd<MASK, !GUARANTEED>(p, end, tags, lU, urow + cx); if (e != DEC_OK) return e;
        e = decode_block_simd<MASK, !GUARANTEED>(p, end, tags, lV, vrow + cx); if (e != DEC_OK) return e;
    }
    return DEC_OK;
}

// Worst-case bytes consumed by the final (tail) group of one 32-column strip:
// 17 bytes for every full block (tag + RAW payload) plus the exact raw bytes
// of every short tail block.  With at least this many payload bytes left at
// the start of the group, all full-block loads in decode_tail_group_simd are
// in bounds even when tails are interleaved with full blocks (row1 follows a
// row0 tail).  Otherwise the checked per-block handler and read_tail are used.
QNL_ALWAYS_INLINE size_t tail_group_guard_bytes(uint32_t W, uint32_t cw, uint32_t gx, bool lower) {
    const uint32_t x0 = gx * 32u;
    const uint32_t x1 = x0 + 16u;
    const uint32_t cx = gx * 16u;
    uint32_t l0 = W - x0; if (l0 > 16u) l0 = 16u;
    const uint32_t l1 = (x1 < W) ? ((W - x1 > 16u) ? 16u : (W - x1)) : 0u;
    const uint32_t lc = (cx < cw) ? ((cw - cx > 16u) ? 16u : (cw - cx)) : 0u;
    const uint32_t full_y = ((l0 == 16u) ? 1u : 0u) + ((l1 == 16u) ? 1u : 0u);
    const uint32_t tail_y = ((l0 < 16u) ? l0 : 0u) + ((l1 < 16u) ? l1 : 0u);
    const uint32_t full_c = (lc == 16u) ? 2u : 0u;
    const uint32_t tail_c = (lc < 16u) ? 2u * lc : 0u;
    return (size_t)((lower ? 2u : 1u) * (17u * full_y + tail_y) + 17u * full_c + tail_c);
}

// Tail group of an arbitrary-width 4:2:0 frame.  Full 16-sample blocks use the
// SIMD inline block handler; short blocks are raw samples without a tag (as
// produced by enc_block for len < 16) and are copied/read in place.  The left
// predictor state for each plane/row is carried in the same broadcast
// registers as the full-group loop; no output byte is ever read back.
template <bool NV12, int MASK, bool GUARANTEED>
QNL_ALWAYS_INLINE int decode_tail_group_simd(const uint8_t*& p, const uint8_t* end, uint32_t& tags,
                                             uint32_t gx, uint32_t W, uint32_t cw,
                                             uint8_t* row0, uint8_t* row1, bool lower,
                                             uint8_t* urow, uint8_t* vrow,
                                             __m128i& lY0, __m128i& lY1, __m128i& lU, __m128i& lV) {
    const uint32_t x0 = gx * 32u;
    const uint32_t x1 = x0 + 16u;
    const uint32_t cx = gx * 16u;
    uint32_t l0 = W - x0; if (l0 > 16u) l0 = 16u;
    const uint32_t l1 = (x1 < W) ? ((W - x1 > 16u) ? 16u : (W - x1)) : 0u;
    const uint32_t lc = (cx < cw) ? ((cw - cx > 16u) ? 16u : (cw - cx)) : 0u;
    int e;
    alignas(16) uint8_t buf[16];
    if (l0 == 16u) {
        e = decode_block_simd<MASK, !GUARANTEED>(p, end, tags, lY0, row0 + x0); if (e != DEC_OK) return e;
    } else if (l0 != 0u) {
        uint8_t left = (uint8_t)_mm_cvtsi128_si32(lY0);
        e = read_tail(p, end, l0, left, buf); if (e != DEC_OK) return e;
        std::memcpy(row0 + x0, buf, l0);
        lY0 = simd::bcast(left);
    }
    if (l1 == 16u) {
        e = decode_block_simd<MASK, !GUARANTEED>(p, end, tags, lY0, row0 + x1); if (e != DEC_OK) return e;
    } else if (l1 != 0u) {
        uint8_t left = (uint8_t)_mm_cvtsi128_si32(lY0);
        e = read_tail(p, end, l1, left, buf); if (e != DEC_OK) return e;
        std::memcpy(row0 + x1, buf, l1);
        lY0 = simd::bcast(left);
    }
    if (lower) {
        if (l0 == 16u) {
            e = decode_block_simd<MASK, !GUARANTEED>(p, end, tags, lY1, row1 + x0); if (e != DEC_OK) return e;
        } else if (l0 != 0u) {
            uint8_t left = (uint8_t)_mm_cvtsi128_si32(lY1);
            e = read_tail(p, end, l0, left, buf); if (e != DEC_OK) return e;
            std::memcpy(row1 + x0, buf, l0);
            lY1 = simd::bcast(left);
        }
        if (l1 == 16u) {
            e = decode_block_simd<MASK, !GUARANTEED>(p, end, tags, lY1, row1 + x1); if (e != DEC_OK) return e;
        } else if (l1 != 0u) {
            uint8_t left = (uint8_t)_mm_cvtsi128_si32(lY1);
            e = read_tail(p, end, l1, left, buf); if (e != DEC_OK) return e;
            std::memcpy(row1 + x1, buf, l1);
            lY1 = simd::bcast(left);
        }
    }
    if (lc == 16u) {
        if (NV12) {
            alignas(16) uint8_t ub[16], vb[16];
            e = decode_block_simd<MASK, !GUARANTEED>(p, end, tags, lU, ub); if (e != DEC_OK) return e;
            e = decode_block_simd<MASK, !GUARANTEED>(p, end, tags, lV, vb); if (e != DEC_OK) return e;
            interleave_uv16(ub, vb, urow + (size_t)cx * 2u);
        } else {
            e = decode_block_simd<MASK, !GUARANTEED>(p, end, tags, lU, urow + cx); if (e != DEC_OK) return e;
            e = decode_block_simd<MASK, !GUARANTEED>(p, end, tags, lV, vrow + cx); if (e != DEC_OK) return e;
        }
    } else if (lc != 0u) {
        alignas(16) uint8_t ub[16], vb[16];
        uint8_t leftU = (uint8_t)_mm_cvtsi128_si32(lU);
        uint8_t leftV = (uint8_t)_mm_cvtsi128_si32(lV);
        e = read_tail(p, end, lc, leftU, ub); if (e != DEC_OK) return e;
        e = read_tail(p, end, lc, leftV, vb); if (e != DEC_OK) return e;
        lU = simd::bcast(leftU);
        lV = simd::bcast(leftV);
        if (NV12) {
            uint8_t* o = urow + (size_t)cx * 2u;
            for (uint32_t i = 0; i < lc; ++i) { o[2u * i + 0u] = ub[i]; o[2u * i + 1u] = vb[i]; }
        } else {
            std::memcpy(urow + cx, ub, lc);
            std::memcpy(vrow + cx, vb, lc);
        }
    }
    return DEC_OK;
}
#endif

template <int MASK>
int decode_rgb24_impl(const uint8_t* src, size_t src_size, uint8_t* dst, size_t dst_size,
                      uint32_t W, uint32_t H, int unpack) {
    const uint8_t* payload = nullptr;
    size_t psize = 0;
    int e = parse_header<MASK>(src, src_size, 0u, 0u, W, H, &payload, &psize);
    if (e != DEC_OK) return e;
    if (!dst) return DEC_ERR_ARGUMENT;
    const size_t need = (size_t)W * (size_t)H * 3u;
    if (dst_size < need) return DEC_ERR_CAPACITY;
    const uint8_t* p = payload;
    const uint8_t* const end = payload + psize;
    uint32_t tags = 0;
    const uint32_t full_groups = W / 16u;
    const uint32_t rem = W % 16u;
#if QNL_HAVE_SSE2
    if (unpack == UNPACK_SIMD) {
        for (uint32_t y = 0; y < H; ++y) {
            __m128i lr = _mm_setzero_si128();
            __m128i lg = lr, lb = lr;
            uint8_t* row = dst + (size_t)y * (size_t)W * 3u;
            for (uint32_t gx = 0; gx < full_groups; ++gx) {
                alignas(16) uint8_t r[16], g[16], b[16];
                const uint32_t x0 = gx * 16u;
                e = decode_block_simd<MASK>(p, end, tags, lr, r); if (e != DEC_OK) return e;
                e = decode_block_simd<MASK>(p, end, tags, lg, g); if (e != DEC_OK) return e;
                e = decode_block_simd<MASK>(p, end, tags, lb, b); if (e != DEC_OK) return e;
                interleave_rgb16(r, g, b, row + (size_t)x0 * 3u);
            }
            if (rem != 0u) {
                alignas(16) uint8_t r[16], g[16], b[16];
                const uint32_t x0 = full_groups * 16u;
                uint8_t lrs = (uint8_t)_mm_cvtsi128_si32(lr);
                uint8_t lgs = (uint8_t)_mm_cvtsi128_si32(lg);
                uint8_t lbs = (uint8_t)_mm_cvtsi128_si32(lb);
                e = read_tail(p, end, rem, lrs, r); if (e != DEC_OK) return e;
                e = read_tail(p, end, rem, lgs, g); if (e != DEC_OK) return e;
                e = read_tail(p, end, rem, lbs, b); if (e != DEC_OK) return e;
                uint8_t* o = row + (size_t)x0 * 3u;
                for (uint32_t i = 0; i < rem; ++i) {
                    o[3u * i + 0u] = r[i]; o[3u * i + 1u] = g[i]; o[3u * i + 2u] = b[i];
                }
            }
        }
    } else
#endif
    {
        for (uint32_t y = 0; y < H; ++y) {
            uint8_t lr = 0, lg = 0, lb = 0;
            uint8_t* row = dst + (size_t)y * (size_t)W * 3u;
            for (uint32_t gx = 0; gx < full_groups; ++gx) {
                alignas(16) uint8_t r[16], g[16], b[16];
                const uint32_t x0 = gx * 16u;
                e = decode_block_scalar<MASK>(p, end, tags, lr, r); if (e != DEC_OK) return e;
                e = decode_block_scalar<MASK>(p, end, tags, lg, g); if (e != DEC_OK) return e;
                e = decode_block_scalar<MASK>(p, end, tags, lb, b); if (e != DEC_OK) return e;
                interleave_rgb16(r, g, b, row + (size_t)x0 * 3u);
            }
            if (rem != 0u) {
                alignas(16) uint8_t r[16], g[16], b[16];
                const uint32_t x0 = full_groups * 16u;
                e = read_tail(p, end, rem, lr, r); if (e != DEC_OK) return e;
                e = read_tail(p, end, rem, lg, g); if (e != DEC_OK) return e;
                e = read_tail(p, end, rem, lb, b); if (e != DEC_OK) return e;
                uint8_t* o = row + (size_t)x0 * 3u;
                for (uint32_t i = 0; i < rem; ++i) {
                    o[3u * i + 0u] = r[i]; o[3u * i + 1u] = g[i]; o[3u * i + 2u] = b[i];
                }
            }
        }
    }
    if (p != end) return DEC_ERR_TRAILING;
    if (tags != rd32(src + 24u)) return DEC_ERR_CORRUPT;
    return DEC_OK;
}

template <bool NV12, int MASK>
int decode_420_impl(const uint8_t* src, size_t src_size, uint8_t* dst, size_t dst_size,
                    uint32_t W, uint32_t H, int unpack) {
    const uint8_t* payload = nullptr;
    size_t psize = 0;
    int e = parse_header<MASK>(src, src_size, 1u, 2u, W, H, &payload, &psize);
    if (e != DEC_OK) return e;
    if (!dst) return DEC_ERR_ARGUMENT;
    const uint32_t cw = (W + 1u) / 2u;
    const uint32_t ch = (H + 1u) / 2u;
    const size_t ysize = (size_t)W * (size_t)H;
    const size_t csize = (size_t)cw * (size_t)ch;
    const size_t need = ysize + 2u * csize;
    if (dst_size < need) return DEC_ERR_CAPACITY;
    uint8_t* yp = dst;
    uint8_t* up = dst + ysize;
    uint8_t* vp = up + csize;
    const uint8_t* p = payload;
    const uint8_t* const end = payload + psize;
    uint32_t tags = 0;
    const bool even_geometry = (W % 32u == 0u) && ((H & 1u) == 0u);
#if QNL_HAVE_SSE2
    // The original even-geometry fast loop is kept for even W%32==0/H-even
    // frames.  Every other geometry uses the generalized SIMD path below.
    // QN_GEOM_FORCE_GENERAL=1 (parity build only) routes even frames through
    // the generalized path as well.
    const bool use_general_simd = (unpack == UNPACK_SIMD) &&
        ((QN_GEOM_FORCE_GENERAL != 0) || !even_geometry);
#else
    const bool use_general_simd = false;
#endif
    if (even_geometry && !use_general_simd) {
        const uint32_t groups_x = W / 32u;
        const uint32_t group_rows = H / 2u;
#if QNL_HAVE_SSE2
        if (unpack == UNPACK_SIMD) {
            for (uint32_t gy = 0; gy < group_rows; ++gy) {
                __m128i lY0 = _mm_setzero_si128();
                __m128i lY1 = lY0, lU = lY0, lV = lY0;
                uint8_t* row0 = yp + (size_t)(gy * 2u) * W;
                uint8_t* row1 = row0 + W;
                uint8_t* urow = NV12 ? (up + (size_t)gy * (size_t)cw * 2u) : (up + (size_t)gy * cw);
                uint8_t* vrow = NV12 ? nullptr : (vp + (size_t)gy * cw);
                for (uint32_t gx = 0; gx < groups_x; ++gx) {
                    // Group-level boundary check: six blocks consume at most
                    // 6 x 17 = 102 bytes, so with >= 102 bytes left every one
                    // of the six blocks is safe without its own end-p test.
                    // Otherwise fall back to the per-block checked handler.
                    if (__builtin_expect((size_t)(end - p) >= 102u, 1)) {
                        e = decode_group_simd<NV12, MASK, true>(p, end, tags, gx, row0, row1, urow, vrow, lY0, lY1, lU, lV);
                    } else {
                        e = decode_group_simd<NV12, MASK, false>(p, end, tags, gx, row0, row1, urow, vrow, lY0, lY1, lU, lV);
                    }
                    if (e != DEC_OK) return e;
                }
            }
        } else
#endif
        {
            for (uint32_t gy = 0; gy < group_rows; ++gy) {
                uint8_t lY0 = 0, lY1 = 0, lU = 0, lV = 0;
                uint8_t* row0 = yp + (size_t)(gy * 2u) * W;
                uint8_t* row1 = row0 + W;
                uint8_t* urow = NV12 ? (up + (size_t)gy * (size_t)cw * 2u) : (up + (size_t)gy * cw);
                uint8_t* vrow = NV12 ? nullptr : (vp + (size_t)gy * cw);
                for (uint32_t gx = 0; gx < groups_x; ++gx) {
                    const uint32_t x0 = gx * 32u;
                    const uint32_t cx = gx * 16u;
                    e = decode_block_scalar<MASK>(p, end, tags, lY0, row0 + x0); if (e != DEC_OK) return e;
                    e = decode_block_scalar<MASK>(p, end, tags, lY0, row0 + x0 + 16u); if (e != DEC_OK) return e;
                    e = decode_block_scalar<MASK>(p, end, tags, lY1, row1 + x0); if (e != DEC_OK) return e;
                    e = decode_block_scalar<MASK>(p, end, tags, lY1, row1 + x0 + 16u); if (e != DEC_OK) return e;
                    if (NV12) {
                        alignas(16) uint8_t ub[16], vb[16];
                        e = decode_block_scalar<MASK>(p, end, tags, lU, ub); if (e != DEC_OK) return e;
                        e = decode_block_scalar<MASK>(p, end, tags, lV, vb); if (e != DEC_OK) return e;
                        interleave_uv16(ub, vb, urow + (size_t)cx * 2u);
                    } else {
                        e = decode_block_scalar<MASK>(p, end, tags, lU, urow + cx); if (e != DEC_OK) return e;
                        e = decode_block_scalar<MASK>(p, end, tags, lV, vrow + cx); if (e != DEC_OK) return e;
                    }
                }
            }
        }
    } else {
#if QNL_HAVE_SSE2
        if (unpack == UNPACK_SIMD) {
            // Generalized 4:2:0 SIMD path for arbitrary W/H.  Interior
            // 32-column groups (gx < W/32) run the same six-block inline
            // handler as the original even loop.  The final strip when
            // W%32 != 0 and the final single row when H is odd use the
            // checked tail helpers above; the scalar fallback below is the
            // untouched original generic-geometry loop.
            const uint32_t full_gx = W / 32u;
            const bool has_tail_group = (W % 32u) != 0u;
            const uint32_t pair_rows = H / 2u;
            for (uint32_t gy = 0; gy < pair_rows; ++gy) {
                __m128i lY0 = _mm_setzero_si128();
                __m128i lY1 = lY0, lU = lY0, lV = lY0;
                uint8_t* row0 = yp + (size_t)(gy * 2u) * W;
                uint8_t* row1 = row0 + W;
                uint8_t* urow = NV12 ? (up + (size_t)gy * (size_t)cw * 2u) : (up + (size_t)gy * cw);
                uint8_t* vrow = NV12 ? nullptr : (vp + (size_t)gy * cw);
                for (uint32_t gx = 0; gx < full_gx; ++gx) {
                    if (__builtin_expect((size_t)(end - p) >= 102u, 1)) {
                        e = decode_group_simd<NV12, MASK, true>(p, end, tags, gx, row0, row1, urow, vrow, lY0, lY1, lU, lV);
                    } else {
                        e = decode_group_simd<NV12, MASK, false>(p, end, tags, gx, row0, row1, urow, vrow, lY0, lY1, lU, lV);
                    }
                    if (e != DEC_OK) return e;
                }
                if (has_tail_group) {
                    const uint32_t gx = full_gx;
                    const size_t guard = tail_group_guard_bytes(W, cw, gx, true);
                    if (__builtin_expect((size_t)(end - p) >= guard, 1)) {
                        e = decode_tail_group_simd<NV12, MASK, true>(p, end, tags, gx, W, cw, row0, row1, true, urow, vrow, lY0, lY1, lU, lV);
                    } else {
                        e = decode_tail_group_simd<NV12, MASK, false>(p, end, tags, gx, W, cw, row0, row1, true, urow, vrow, lY0, lY1, lU, lV);
                    }
                    if (e != DEC_OK) return e;
                }
            }
            if ((H & 1u) != 0u) {
                const uint32_t gy = pair_rows;
                __m128i lY0 = _mm_setzero_si128();
                __m128i lY1 = lY0, lU = lY0, lV = lY0;
                uint8_t* row0 = yp + (size_t)(H - 1u) * W;
                uint8_t* urow = NV12 ? (up + (size_t)gy * (size_t)cw * 2u) : (up + (size_t)gy * cw);
                uint8_t* vrow = NV12 ? nullptr : (vp + (size_t)gy * cw);
                for (uint32_t gx = 0; gx < full_gx; ++gx) {
                    if (__builtin_expect((size_t)(end - p) >= 68u, 1)) {
                        e = decode_group_row0_simd<NV12, MASK, true>(p, end, tags, gx, row0, urow, vrow, lY0, lU, lV);
                    } else {
                        e = decode_group_row0_simd<NV12, MASK, false>(p, end, tags, gx, row0, urow, vrow, lY0, lU, lV);
                    }
                    if (e != DEC_OK) return e;
                }
                if (has_tail_group) {
                    const uint32_t gx = full_gx;
                    const size_t guard = tail_group_guard_bytes(W, cw, gx, false);
                    if (__builtin_expect((size_t)(end - p) >= guard, 1)) {
                        e = decode_tail_group_simd<NV12, MASK, true>(p, end, tags, gx, W, cw, row0, nullptr, false, urow, vrow, lY0, lY1, lU, lV);
                    } else {
                        e = decode_tail_group_simd<NV12, MASK, false>(p, end, tags, gx, W, cw, row0, nullptr, false, urow, vrow, lY0, lY1, lU, lV);
                    }
                    if (e != DEC_OK) return e;
                }
            }
        } else
#endif
        {
        // Generic geometry with tails / odd height: bounds-checked scalar blocks.
        const uint32_t groups_x = (W + 31u) / 32u;
        const uint32_t group_rows = (H + 1u) / 2u;
        for (uint32_t gy = 0; gy < group_rows; ++gy) {
            uint8_t lY0 = 0, lY1 = 0, lU = 0, lV = 0;
            const uint32_t y0 = gy * 2u;
            const bool lower = (y0 + 1u < H);
            uint8_t* row0 = yp + (size_t)y0 * W;
            uint8_t* row1 = lower ? (yp + (size_t)(y0 + 1u) * W) : nullptr;
            uint8_t* urow = NV12 ? (up + (size_t)gy * (size_t)cw * 2u) : (up + (size_t)gy * cw);
            uint8_t* vrow = NV12 ? nullptr : (vp + (size_t)gy * cw);
            for (uint32_t gx = 0; gx < groups_x; ++gx) {
                const uint32_t x0 = gx * 32u;
                uint32_t l0 = W - x0; if (l0 > 16u) l0 = 16u;
                const uint32_t x1 = x0 + 16u;
                const uint32_t l1 = (x1 < W) ? ((W - x1 > 16u) ? 16u : (W - x1)) : 0u;
                const uint32_t cx = gx * 16u;
                const uint32_t lc = (cx < cw) ? ((cw - cx > 16u) ? 16u : (cw - cx)) : 0u;
                uint8_t vals[16];
                if (l0 == 16u) {
                    e = decode_block_scalar<MASK>(p, end, tags, lY0, vals); if (e != DEC_OK) return e;
                    std::memcpy(row0 + x0, vals, 16u);
                } else if (l0 != 0u) {
                    e = read_tail(p, end, l0, lY0, vals); if (e != DEC_OK) return e;
                    std::memcpy(row0 + x0, vals, l0);
                }
                if (l1 == 16u) {
                    e = decode_block_scalar<MASK>(p, end, tags, lY0, vals); if (e != DEC_OK) return e;
                    std::memcpy(row0 + x1, vals, 16u);
                } else if (l1 != 0u) {
                    e = read_tail(p, end, l1, lY0, vals); if (e != DEC_OK) return e;
                    std::memcpy(row0 + x1, vals, l1);
                }
                if (lower) {
                    if (l0 == 16u) {
                        e = decode_block_scalar<MASK>(p, end, tags, lY1, vals); if (e != DEC_OK) return e;
                        std::memcpy(row1 + x0, vals, 16u);
                    } else if (l0 != 0u) {
                        e = read_tail(p, end, l0, lY1, vals); if (e != DEC_OK) return e;
                        std::memcpy(row1 + x0, vals, l0);
                    }
                    if (l1 == 16u) {
                        e = decode_block_scalar<MASK>(p, end, tags, lY1, vals); if (e != DEC_OK) return e;
                        std::memcpy(row1 + x1, vals, 16u);
                    } else if (l1 != 0u) {
                        e = read_tail(p, end, l1, lY1, vals); if (e != DEC_OK) return e;
                        std::memcpy(row1 + x1, vals, l1);
                    }
                }
                if (lc != 0u) {
                    uint8_t ub[16], vb[16];
                    if (lc == 16u) {
                        e = decode_block_scalar<MASK>(p, end, tags, lU, ub); if (e != DEC_OK) return e;
                        e = decode_block_scalar<MASK>(p, end, tags, lV, vb); if (e != DEC_OK) return e;
                    } else {
                        e = read_tail(p, end, lc, lU, ub); if (e != DEC_OK) return e;
                        e = read_tail(p, end, lc, lV, vb); if (e != DEC_OK) return e;
                    }
                    if (NV12) {
                        uint8_t* o = urow + (size_t)cx * 2u;
                        for (uint32_t i = 0; i < lc; ++i) { o[2u * i + 0u] = ub[i]; o[2u * i + 1u] = vb[i]; }
                    } else {
                        std::memcpy(urow + cx, ub, lc);
                        std::memcpy(vrow + cx, vb, lc);
                    }
                }
            }
        }
        }
    }
    if (p != end) return DEC_ERR_TRAILING;
    if (tags != rd32(src + 24u)) return DEC_ERR_CORRUPT;
    return DEC_OK;
}

} // namespace detail

#define QNL_DECODE_POLICY_CASES(FN) \
    case POLICY_2_4: return detail::FN<0x05>(src, src_size, dst, dst_size, W, H, unpack); \
    case POLICY_2_3_4: return detail::FN<0x07>(src, src_size, dst, dst_size, W, H, unpack); \
    case POLICY_2_4_5: return detail::FN<0x0D>(src, src_size, dst, dst_size, W, H, unpack); \
    case POLICY_2_3_4_5: return detail::FN<0x0F>(src, src_size, dst, dst_size, W, H, unpack); \
    case POLICY_FULL: return detail::FN<0x1F>(src, src_size, dst, dst_size, W, H, unpack);

inline int decode_rgb24(const uint8_t* src, size_t src_size, uint8_t* dst, size_t dst_size,
                        uint32_t W, uint32_t H, int unpack, int policy) {
    switch (policy) { QNL_DECODE_POLICY_CASES(decode_rgb24_impl) default: break; }
    return DEC_ERR_UNSUPPORTED;
}
inline int decode_i420(const uint8_t* src, size_t src_size, uint8_t* dst, size_t dst_size,
                       uint32_t W, uint32_t H, int unpack, int policy) {
    switch (policy) {
    case POLICY_2_4: return detail::decode_420_impl<false, 0x05>(src, src_size, dst, dst_size, W, H, unpack);
    case POLICY_2_3_4: return detail::decode_420_impl<false, 0x07>(src, src_size, dst, dst_size, W, H, unpack);
    case POLICY_2_4_5: return detail::decode_420_impl<false, 0x0D>(src, src_size, dst, dst_size, W, H, unpack);
    case POLICY_2_3_4_5: return detail::decode_420_impl<false, 0x0F>(src, src_size, dst, dst_size, W, H, unpack);
    case POLICY_FULL: return detail::decode_420_impl<false, 0x1F>(src, src_size, dst, dst_size, W, H, unpack);
    default: break;
    }
    return DEC_ERR_UNSUPPORTED;
}
inline int decode_nv12(const uint8_t* src, size_t src_size, uint8_t* dst, size_t dst_size,
                       uint32_t W, uint32_t H, int unpack, int policy) {
    switch (policy) {
    case POLICY_2_4: return detail::decode_420_impl<true, 0x05>(src, src_size, dst, dst_size, W, H, unpack);
    case POLICY_2_3_4: return detail::decode_420_impl<true, 0x07>(src, src_size, dst, dst_size, W, H, unpack);
    case POLICY_2_4_5: return detail::decode_420_impl<true, 0x0D>(src, src_size, dst, dst_size, W, H, unpack);
    case POLICY_2_3_4_5: return detail::decode_420_impl<true, 0x0F>(src, src_size, dst, dst_size, W, H, unpack);
    case POLICY_FULL: return detail::decode_420_impl<true, 0x1F>(src, src_size, dst, dst_size, W, H, unpack);
    default: break;
    }
    return DEC_ERR_UNSUPPORTED;
}
#undef QNL_DECODE_POLICY_CASES

inline int decode_frame(int layout, const uint8_t* src, size_t src_size, uint8_t* dst, size_t dst_size,
                        uint32_t W, uint32_t H, int unpack, int policy) {
    if (layout == LAYOUT_RGB24) return decode_rgb24(src, src_size, dst, dst_size, W, H, unpack, policy);
    if (layout == LAYOUT_I420) return decode_i420(src, src_size, dst, dst_size, W, H, unpack, policy);
    if (layout == LAYOUT_NV12) return decode_nv12(src, src_size, dst, dst_size, W, H, unpack, policy);
    return DEC_ERR_ARGUMENT;
}

} // namespace qngeom

#endif // QN_GEOM_DECODE_HPP
