// QOI Next round-6 "headerless" shared-tag experimental codec (decoder).
// EXPERIMENT ONLY -- not the prototype bitstream and not a frozen format.
//
// Same-mode shared tag N=6 without any per-group header byte.  The syntax is
// selected by a distinct flags word (not by trial decoding).  Fixed subset:
// YUV 4:2:0, alpha=0, LEFT, no dictionary, single slice (slice_rows is only
// an even alignment hint), 16-sample blocks, RUN and RAW retained, 32-byte
// header, tiers {2,4,5}.
//
// Header (32 B, little endian):
//   0   magic "QNXT"                    4  version 1
//   5   model 1 (YUV)                   6  sampling 2 (4:2:0)
//   7   alpha 0                         8  width u32      12 height u32
//   16  flags u32                       20 slice_rows u8 (0 or even)
//   21  group_n u8 (6 shared / 0 base)  22..23 reserved 0
//   24  full_blocks u32 (geometry)       28..31 reserved 0
//
// flags = (1<<2) | (1<<17) | (mask << 12)
//         | (headerless ? 1<<20 : 0) | (sharedraw ? 1<<21 : 0)
//   mask bit0 = DIFF2 (always set), bit3 = DIFF5; only mask 0x0D is defined.
//   Bit 17 is the hybrid experimental family marker.  Bit 20 selects this
//   headerless shared-tag syntax; bit 21 additionally allows the reserved
//   all-RAW group tag.  Old round-4 shared-hybrid grouped streams used bits
//   18/19 and are rejected by the exact flags check (DEC_ERR_FORMAT), so
//   there is no trial decoding of two syntaxes.  Prototype/lean/shared-tag
//   flags are rejected the same way.  full_blocks is geometry-derived and
//   written before the first payload byte; nothing is back-filled.
//
// Ordinary block tags (one per complete 16-sample block): RUN 0x00,
// DIFF2 0x01, DIFF4 0x02, RAW 0x03, DIFF5 0x07.  DIFFb = tag + 2*b bytes,
// 16 two's-complement residuals packed LSB-first at bit offset i*b.
//
// Headerless shared-tag syntax (only when flag bit 20 is set): at the FIRST
// block position of a complete geometric scan group only (six blocks:
// top-left Y, top-right Y, bottom-left Y, bottom-right Y, U, V of a 32x2
// area), one reserved byte may replace the six ordinary tags:
//   0x10 TAG_GROUP_DIFF4  all six blocks are DIFF4; 48 B of DIFF4 payload
//                         follow (six 8-byte payloads, no tags).
//   0x11 TAG_GROUP_RAW    all six blocks are RAW; 96 B of RAW payload follow
//                         (six 16-byte payloads, no tags); accepted only
//                         when flag bit 21 (sharedraw) is set, otherwise
//                         rejected as corrupt.
// Any ordinary first tag (including DIFF4 0x02) is decoded as block 0 of a
// six-block mixed group; blocks 1..5 then follow as ordinary tagged blocks.
// Mixed groups and incomplete groups therefore carry zero extra bytes.
// A reserved tag at any other position - blocks 1..5 of a group, any block
// of an incomplete geometric group, any position in a per-block stream, or
// a short tail - is rejected (DEC_ERR_CORRUPT).  Incomplete groups and tails
// never use shared tags.  Short tails (<16 samples) are raw bytes without a
// tag.  Per-block mode (flag bit 20 clear) never accepts 0x10 / 0x11.
//
// total_tags semantics (also returned by the optional total_tags out
// argument): number of tag bytes consumed in the payload, i.e. every
// ordinary block tag plus one for each reserved group tag (0x10 or 0x11).
// The 32-byte header and raw tail bytes are not tags.  A shared DIFF4 group
// contributes 1 tag instead of 6, so total_tags = full_blocks - 5*(number
// of shared groups).  The optional total_tags is only written on DEC_OK.
//
// Capacity bound: encode_bound = 32 + raw_bytes_420(W,H) + expected_full_blocks
// (same as the per-block {2,4,5} stream).  A shared tag replaces six tags
// and keeps the same payload bytes, so it never needs extra capacity.
#ifndef QN_HLESS_DECODE_HPP
#define QN_HLESS_DECODE_HPP

#include <cstddef>
#include <cstdint>
#include <cstring>

#if defined(__SSE2__) && !defined(QNH_NO_SIMD)
#include <emmintrin.h>
#define QNH_HAVE_SSE2 1
#else
#define QNH_HAVE_SSE2 0
#endif

#if defined(__GNUC__) || defined(__clang__)
#define QNH_ALWAYS_INLINE __attribute__((always_inline)) inline
#define QNH_NOINLINE __attribute__((noinline))
#define QNH_RESTRICT __restrict
#else
#define QNH_ALWAYS_INLINE inline
#define QNH_NOINLINE
#define QNH_RESTRICT
#endif

namespace qnhless {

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

enum Layout { LAYOUT_I420 = 1, LAYOUT_NV12 = 2 };
inline const char* layout_name(int l) { return l == LAYOUT_I420 ? "i420" : (l == LAYOUT_NV12 ? "nv12" : "unknown"); }

enum Mode {
    MODE_BASE245 = 0,
    MODE_HL245 = 1,
    MODE_HL245RAW = 2,
    MODE_COUNT = 3
};
inline int mode_mask(int m) {
    switch (m) {
    case MODE_BASE245: case MODE_HL245: case MODE_HL245RAW: return 0x0D;
    default: return 0;
    }
}
inline bool mode_headerless(int m) { return m == MODE_HL245 || m == MODE_HL245RAW; }
inline bool mode_sharedraw(int m) { return m == MODE_HL245RAW; }
inline const char* mode_name(int m) {
    switch (m) {
    case MODE_BASE245: return "base245";
    case MODE_HL245: return "hl245";
    case MODE_HL245RAW: return "hl245raw";
    default: return "unknown";
    }
}

static const uint32_t kFlagDiff2 = 1u << 2;
static const uint32_t kFlagHybrid = 1u << 17;
static const uint32_t kPolicyMaskShift = 12;
static const uint32_t kFlagHeaderless = 1u << 20;
static const uint32_t kFlagSharedRaw = 1u << 21;
static const uint8_t TAG_RUN = 0x00u;
static const uint8_t TAG_DIFF2 = 0x01u;
static const uint8_t TAG_DIFF4 = 0x02u;
static const uint8_t TAG_RAW = 0x03u;
static const uint8_t TAG_DIFF5 = 0x07u;
// Reserved shared-group tags: legal only as the first tag of a complete
// 32x2 six-block scan group in headerless modes.
static const uint8_t TAG_GROUP_DIFF4 = 0x10u;
static const uint8_t TAG_GROUP_RAW = 0x11u;
static const uint8_t SCAN_GROUP_N = 6u;

inline uint32_t stream_flags_ex(int mask, bool headerless, bool sharedraw) {
    return kFlagDiff2 | kFlagHybrid | ((uint32_t)mask << kPolicyMaskShift)
         | (headerless ? kFlagHeaderless : 0u) | (sharedraw ? kFlagSharedRaw : 0u);
}
inline uint32_t stream_flags(int mode) {
    return stream_flags_ex(mode_mask(mode), mode_headerless(mode), mode_sharedraw(mode));
}
inline size_t mode_static_lut_bytes(int mode) {
    const int m = mode_mask(mode);
    return 1024u + ((m & 0x08) ? 2048u : 0u);
}

// Number of full 16-sample blocks implied by geometry alone.
inline uint64_t expected_full_blocks(uint32_t W, uint32_t H) {
    if (W == 0u || H == 0u) return 0u;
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

// Number of complete geometric scan groups (six full blocks: the only
// positions where a headerless shared group tag may appear).
inline uint64_t complete_group_count(uint32_t W, uint32_t H) {
    if (W == 0u || H == 0u) return 0u;
    const uint32_t cw = (W + 1u) / 2u;
    const uint32_t group_rows = (H + 1u) / 2u;
    const uint32_t groups_x = (W + 31u) / 32u;
    uint64_t g = 0;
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
            if (l0 == 16u && l1 == 16u && lower && lc == 16u) ++g;
        }
    }
    return g;
}

inline uint64_t raw_bytes_420(uint32_t W, uint32_t H) {
    const uint32_t cw = (W + 1u) / 2u, ch = (H + 1u) / 2u;
    return (uint64_t)W * H + 2ULL * cw * ch;
}

// Worst-case encoded size (including the 32-byte header): every full block
// may be RAW (17 B).  Headerless shared tags replace six tags with one and
// keep the payload, and mixed/incomplete groups carry no extra byte, so no
// per-group overhead is added.
inline size_t encode_bound(uint32_t W, uint32_t H, int mode) {
    if (W == 0u || H == 0u) return 0u;
    if (mode < 0 || mode >= MODE_COUNT) return 0u;
    uint64_t total = 32ULL + raw_bytes_420(W, H) + expected_full_blocks(W, H);
    if (total > (uint64_t)(size_t)-1) return 0u;
    return (size_t)total;
}

template <int MASK>
struct HybridTables {
    uint32_t lut2[256];
    uint16_t lut10[(MASK & 0x08) ? 1024 : 1];
    HybridTables() {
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
    }
};
template <int MASK>
inline const HybridTables<MASK>& hybrid_tables() {
    static const HybridTables<MASK> t;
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
QNH_ALWAYS_INLINE uint8_t unpack_scalar_tier(const uint8_t* p, uint8_t left, uint8_t* out) {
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

#if QNH_HAVE_SSE2
namespace simd {

QNH_ALWAYS_INLINE __m128i bcast(uint8_t v) { return _mm_set1_epi8((char)v); }
QNH_ALWAYS_INLINE __m128i bcast_last(__m128i x) {
    __m128i t = _mm_srli_si128(x, 15);
    t = _mm_unpacklo_epi8(t, t);
    t = _mm_unpacklo_epi16(t, t);
    return _mm_shuffle_epi32(t, 0);
}
QNH_ALWAYS_INLINE __m128i finish(__m128i x, __m128i leftv, uint8_t* out) {
    x = _mm_add_epi8(x, _mm_slli_si128(x, 1));
    x = _mm_add_epi8(x, _mm_slli_si128(x, 2));
    x = _mm_add_epi8(x, _mm_slli_si128(x, 4));
    x = _mm_add_epi8(x, _mm_slli_si128(x, 8));
    x = _mm_add_epi8(x, leftv);
    _mm_storeu_si128(reinterpret_cast<__m128i*>(out), x);
    return bcast_last(x);
}

template <int MASK>
QNH_ALWAYS_INLINE __m128i expand2(const uint8_t* p) {
    uint32_t w;
    std::memcpy(&w, p, 4);
    const HybridTables<MASK>& t = hybrid_tables<MASK>();
    const uint64_t lo = (uint64_t)t.lut2[w & 255u] | ((uint64_t)t.lut2[(w >> 8) & 255u] << 32);
    const uint64_t hi = (uint64_t)t.lut2[(w >> 16) & 255u] | ((uint64_t)t.lut2[(w >> 24) & 255u] << 32);
    return _mm_set_epi64x((long long)hi, (long long)lo);
}

QNH_ALWAYS_INLINE __m128i expand4(const uint8_t* p) {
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
QNH_ALWAYS_INLINE __m128i expand5(const uint8_t* p) {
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
    const uint16_t* lut = hybrid_tables<MASK>().lut10;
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

QNH_NOINLINE ColdResult decode_other_slow(const uint8_t* p, const uint8_t* end, uint8_t tag,
                                          uint8_t left, uint8_t* QNH_RESTRICT out) {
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

template <int MASK>
QNH_ALWAYS_INLINE int decode_block_scalar(const uint8_t*& p, const uint8_t* end, uint32_t& tags,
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
    if ((MASK & 0x08) && tag == TAG_DIFF5) {
        if ((size_t)(end - p) < 10u) return DEC_ERR_TRUNCATED;
        left = unpack_scalar_tier<5>(p, left, out); p += 10u; return DEC_OK;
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
QNH_NOINLINE int decode_block_edge_scalar(const uint8_t*& p, const uint8_t* end, uint32_t& tags,
                                          uint8_t& left, uint8_t* out) {
    return decode_block_scalar<MASK>(p, end, tags, left, out);
}

#if QNH_HAVE_SSE2
template <int MASK>
QNH_ALWAYS_INLINE int decode_block_simd(const uint8_t*& p, const uint8_t* end, uint32_t& tags,
                                        __m128i& leftv, uint8_t* out) {
    if (__builtin_expect((size_t)(end - p) < 17u, 0)) {
        uint8_t left = (uint8_t)_mm_cvtsi128_si32(leftv);
        const int e = decode_block_edge_scalar<MASK>(p, end, tags, left, out);
        leftv = simd::bcast(left);
        return e;
    }
    const uint8_t tag = *p++;
    tags++;
    if (__builtin_expect(tag == TAG_DIFF4, 1)) {
        leftv = simd::finish(simd::expand4(p), leftv, out); p += 8u;
        return DEC_OK;
    }
    if (tag == TAG_DIFF2) {
        leftv = simd::finish(simd::expand2<MASK>(p), leftv, out); p += 4u;
        return DEC_OK;
    }
    if ((MASK & 0x08) && tag == TAG_DIFF5) {
        leftv = simd::finish(simd::expand5<MASK>(p), leftv, out); p += 10u;
        return DEC_OK;
    }
    const uint8_t left = (uint8_t)_mm_cvtsi128_si32(leftv);
    ColdResult r = decode_other_slow(p, end, tag, left, out);
    p = r.p;
    leftv = simd::bcast(r.left);
    return r.err;
}
#endif

// One complete scan group, scalar reference path.  left[0]/left[2] are the
// row states for Y row 0/1; left[1]/left[3] are kept in sync with them as the
// right block continues the same row.  left[4]/left[5] are U/V column states.
//
// Headerless syntax: only at this group's first block position may a
// reserved tag appear.  TAG_GROUP_DIFF4 -> six DIFF4 payloads; TAG_GROUP_RAW
// (only with SHAREDRAW) -> six RAW payloads.  Otherwise the first byte is an
// ordinary tag for block 0 and all six blocks are decoded normally.  Reserved
// tags at block positions 1..5 fail inside decode_block_scalar.
template <int MASK, bool HLESS, bool SHAREDRAW>
inline int decode_group_scalar(const uint8_t*& p, const uint8_t* end, uint32_t& tags,
                               uint8_t left[6], uint8_t* out[6]) {
    if (HLESS) {
        if (p >= end) return DEC_ERR_TRUNCATED;
        const uint8_t t0 = *p;
        if (t0 == TAG_GROUP_DIFF4) {
            if ((size_t)(end - p) < 49u) return DEC_ERR_TRUNCATED;
            ++p;
            tags++;
            for (int k = 0; k < 6; ++k) {
                if (k == 1) left[1] = left[0];
                else if (k == 3) left[3] = left[2];
                left[k] = unpack_scalar_tier<4>(p, left[k], out[k]);
                p += 8u;
            }
            return DEC_OK;
        }
        if (SHAREDRAW && t0 == TAG_GROUP_RAW) {
            if ((size_t)(end - p) < 97u) return DEC_ERR_TRUNCATED;
            ++p;
            tags++;
            for (int k = 0; k < 6; ++k) {
                if (k == 1) left[1] = left[0];
                else if (k == 3) left[3] = left[2];
                std::memcpy(out[k], p, 16u);
                left[k] = out[k][15];
                p += 16u;
            }
            return DEC_OK;
        }
    }
    for (int k = 0; k < 6; ++k) {
        if (k == 1) left[1] = left[0];
        else if (k == 3) left[3] = left[2];
        const int e = decode_block_scalar<MASK>(p, end, tags, left[k], out[k]);
        if (e != DEC_OK) return e;
    }
    return DEC_OK;
}

template <int MASK, bool HLESS, bool SHAREDRAW>
inline int parse_header(const uint8_t* src, size_t n, uint32_t W, uint32_t H,
                        const uint8_t** payload, size_t* payload_size) {
    if (!src) return DEC_ERR_ARGUMENT;
    if (n < 32u) return DEC_ERR_TRUNCATED;
    if (src[0] != 'Q' || src[1] != 'N' || src[2] != 'X' || src[3] != 'T') return DEC_ERR_MAGIC;
    if (src[4] != 1u) return DEC_ERR_VERSION;
    if (src[5] != 1u || src[6] != 2u || src[7] != 0u) return DEC_ERR_FORMAT;
    if (W == 0u || H == 0u) return DEC_ERR_DIMENSION;
    if (rd32(src + 8) != W || rd32(src + 12) != H) return DEC_ERR_DIMENSION;
    if (rd32(src + 16) != stream_flags_ex(MASK, HLESS, SHAREDRAW)) return DEC_ERR_FORMAT;
    if ((src[20] & 1u) != 0u) return DEC_ERR_FORMAT;
    if (src[21] != (HLESS ? SCAN_GROUP_N : 0u)) return DEC_ERR_FORMAT;
    if (src[22] != 0u || src[23] != 0u) return DEC_ERR_CORRUPT;
    if (rd32(src + 24) != (uint32_t)expected_full_blocks(W, H)) return DEC_ERR_CORRUPT;
    if (rd32(src + 28) != 0u) return DEC_ERR_CORRUPT;
    *payload = src + 32u;
    *payload_size = n - 32u;
    return DEC_OK;
}

QNH_ALWAYS_INLINE int read_tail(const uint8_t*& p, const uint8_t* end, uint32_t len,
                                uint8_t& left, uint8_t* out) {
    if ((size_t)(end - p) < len) return DEC_ERR_TRUNCATED;
    std::memcpy(out, p, len);
    p += len;
    left = out[len - 1u];
    return DEC_OK;
}

QNH_ALWAYS_INLINE void interleave_uv16(const uint8_t* u, const uint8_t* v, uint8_t* out) {
#if QNH_HAVE_SSE2
    __m128i a = _mm_loadu_si128(reinterpret_cast<const __m128i*>(u));
    __m128i b = _mm_loadu_si128(reinterpret_cast<const __m128i*>(v));
    _mm_storeu_si128(reinterpret_cast<__m128i*>(out), _mm_unpacklo_epi8(a, b));
    _mm_storeu_si128(reinterpret_cast<__m128i*>(out + 16), _mm_unpackhi_epi8(a, b));
#else
    for (int i = 0; i < 16; ++i) { out[2 * i] = u[i]; out[2 * i + 1] = v[i]; }
#endif
}

template <bool NV12, int MASK, bool HLESS, bool SHAREDRAW>
int decode_420_impl(const uint8_t* src, size_t src_size, uint8_t* dst, size_t dst_size,
                    uint32_t W, uint32_t H, int unpack, uint32_t* total_tags) {
    if (unpack != UNPACK_SCALAR && unpack != UNPACK_SIMD) return DEC_ERR_ARGUMENT;
    const uint8_t* payload = nullptr;
    size_t psize = 0;
    int e = parse_header<MASK, HLESS, SHAREDRAW>(src, src_size, W, H, &payload, &psize);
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
    (void)tags;
    if ((W % 32u == 0u) && ((H & 1u) == 0u)) {
        const uint32_t groups_x = W / 32u;
        const uint32_t group_rows = H / 2u;
#if QNH_HAVE_SSE2
        if (unpack == UNPACK_SIMD) {
            // Fast path: no left/out arrays, six blocks unrolled per scan
            // group so left values stay in vector registers.
            for (uint32_t gy = 0; gy < group_rows; ++gy) {
                __m128i lY0 = _mm_setzero_si128();
                __m128i lY1 = lY0, lU = lY0, lV = lY0;
                uint8_t* row0 = yp + (size_t)(gy * 2u) * W;
                uint8_t* row1 = row0 + W;
                uint8_t* urow = NV12 ? (up + (size_t)gy * (size_t)cw * 2u) : (up + (size_t)gy * cw);
                uint8_t* vrow = NV12 ? nullptr : (vp + (size_t)gy * cw);
                for (uint32_t gx = 0; gx < groups_x; ++gx) {
                    const uint32_t x0 = gx * 32u;
                    const uint32_t cx = gx * 16u;
                    uint8_t* const o0 = row0 + x0;
                    uint8_t* const o1 = o0 + 16u;
                    uint8_t* const o2 = row1 + x0;
                    uint8_t* const o3 = o2 + 16u;
                    alignas(16) uint8_t ub[16], vb[16];
                    if (HLESS) {
                        // Only the first block position of a complete group may
                        // hold a reserved shared-group tag.  No group header
                        // byte exists; an ordinary first tag decodes block 0
                        // and blocks 1..5 follow normally.
                        if (p >= end) return DEC_ERR_TRUNCATED;
                        const uint8_t t0 = *p;
                        if (t0 == TAG_GROUP_DIFF4) {
                            if ((size_t)(end - p) < 49u) return DEC_ERR_TRUNCATED;
                            ++p;
                            tags++;
                            lY0 = simd::finish(simd::expand4(p), lY0, o0); p += 8u;
                            lY0 = simd::finish(simd::expand4(p), lY0, o1); p += 8u;
                            lY1 = simd::finish(simd::expand4(p), lY1, o2); p += 8u;
                            lY1 = simd::finish(simd::expand4(p), lY1, o3); p += 8u;
                            if (NV12) {
                                lU = simd::finish(simd::expand4(p), lU, ub); p += 8u;
                                lV = simd::finish(simd::expand4(p), lV, vb); p += 8u;
                                interleave_uv16(ub, vb, urow + (size_t)cx * 2u);
                            } else {
                                lU = simd::finish(simd::expand4(p), lU, urow + cx); p += 8u;
                                lV = simd::finish(simd::expand4(p), lV, vrow + cx); p += 8u;
                            }
                            continue;
                        }
                        if (SHAREDRAW && t0 == TAG_GROUP_RAW) {
                            if ((size_t)(end - p) < 97u) return DEC_ERR_TRUNCATED;
                            ++p;
                            tags++;
                            std::memcpy(o0, p, 16u); p += 16u;
                            std::memcpy(o1, p, 16u); p += 16u;
                            std::memcpy(o2, p, 16u); p += 16u;
                            std::memcpy(o3, p, 16u); p += 16u;
                            lY0 = simd::bcast(o1[15]);
                            lY1 = simd::bcast(o3[15]);
                            if (NV12) {
                                std::memcpy(ub, p, 16u); p += 16u;
                                std::memcpy(vb, p, 16u); p += 16u;
                                lU = simd::bcast(ub[15]);
                                lV = simd::bcast(vb[15]);
                                interleave_uv16(ub, vb, urow + (size_t)cx * 2u);
                            } else {
                                std::memcpy(urow + cx, p, 16u); p += 16u;
                                std::memcpy(vrow + cx, p, 16u); p += 16u;
                                lU = simd::bcast(urow[cx + 15u]);
                                lV = simd::bcast(vrow[cx + 15u]);
                            }
                            continue;
                        }
                        // Any other tag (including reserved tags beyond the
                        // group start) goes through the normal block decoder,
                        // which rejects the reserved values as corrupt.
                    }
                    e = decode_block_simd<MASK>(p, end, tags, lY0, o0); if (e != DEC_OK) return e;
                    e = decode_block_simd<MASK>(p, end, tags, lY0, o1); if (e != DEC_OK) return e;
                    e = decode_block_simd<MASK>(p, end, tags, lY1, o2); if (e != DEC_OK) return e;
                    e = decode_block_simd<MASK>(p, end, tags, lY1, o3); if (e != DEC_OK) return e;
                    if (NV12) {
                        e = decode_block_simd<MASK>(p, end, tags, lU, ub); if (e != DEC_OK) return e;
                        e = decode_block_simd<MASK>(p, end, tags, lV, vb); if (e != DEC_OK) return e;
                        interleave_uv16(ub, vb, urow + (size_t)cx * 2u);
                    } else {
                        e = decode_block_simd<MASK>(p, end, tags, lU, urow + cx); if (e != DEC_OK) return e;
                        e = decode_block_simd<MASK>(p, end, tags, lV, vrow + cx); if (e != DEC_OK) return e;
                    }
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
                    uint8_t lv[6] = {lY0, lY0, lY1, lY1, lU, lV};
                    alignas(16) uint8_t ub[16], vb[16];
                    uint8_t* outs[6] = {row0 + x0, row0 + x0 + 16u, row1 + x0, row1 + x0 + 16u,
                                        NV12 ? ub : (urow + cx), NV12 ? vb : (vrow + cx)};
                    e = decode_group_scalar<MASK, HLESS, SHAREDRAW>(p, end, tags, lv, outs);
                    if (e != DEC_OK) return e;
                    if (NV12) interleave_uv16(ub, vb, urow + (size_t)cx * 2u);
                    lY0 = lv[1]; lY1 = lv[3]; lU = lv[4]; lV = lv[5];
                }
            }
        }
    } else {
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
                const bool complete = (l0 == 16u && l1 == 16u && lower && lc == 16u);
                if (complete) {
                    uint8_t lv[6] = {lY0, lY0, lY1, lY1, lU, lV};
                    alignas(16) uint8_t y0a[16], y0b[16], y1a[16], y1b[16], ub[16], vb[16];
                    uint8_t* outs[6] = {y0a, y0b, y1a, y1b, ub, vb};
                    e = decode_group_scalar<MASK, HLESS, SHAREDRAW>(p, end, tags, lv, outs);
                    if (e != DEC_OK) return e;
                    std::memcpy(row0 + x0, y0a, 16u);
                    std::memcpy(row0 + x1, y0b, 16u);
                    std::memcpy(row1 + x0, y1a, 16u);
                    std::memcpy(row1 + x1, y1b, 16u);
                    if (NV12) {
                        uint8_t* o = urow + (size_t)cx * 2u;
                        for (int i = 0; i < 16; ++i) { o[2 * i] = ub[i]; o[2 * i + 1] = vb[i]; }
                    } else {
                        std::memcpy(urow + cx, ub, 16u);
                        std::memcpy(vrow + cx, vb, 16u);
                    }
                    lY0 = lv[1]; lY1 = lv[3]; lU = lv[4]; lV = lv[5];
                    continue;
                }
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
    if (p != end) return DEC_ERR_TRAILING;
    if (total_tags) *total_tags = tags;
    return DEC_OK;
}

} // namespace detail

inline int decode_i420(const uint8_t* src, size_t src_size, uint8_t* dst, size_t dst_size,
                       uint32_t W, uint32_t H, int unpack, int mode, uint32_t* total_tags = nullptr) {
    switch (mode) {
    case MODE_BASE245: return detail::decode_420_impl<false, 0x0D, false, false>(src, src_size, dst, dst_size, W, H, unpack, total_tags);
    case MODE_HL245: return detail::decode_420_impl<false, 0x0D, true, false>(src, src_size, dst, dst_size, W, H, unpack, total_tags);
    case MODE_HL245RAW: return detail::decode_420_impl<false, 0x0D, true, true>(src, src_size, dst, dst_size, W, H, unpack, total_tags);
    default: return DEC_ERR_UNSUPPORTED;
    }
}
inline int decode_nv12(const uint8_t* src, size_t src_size, uint8_t* dst, size_t dst_size,
                       uint32_t W, uint32_t H, int unpack, int mode, uint32_t* total_tags = nullptr) {
    switch (mode) {
    case MODE_BASE245: return detail::decode_420_impl<true, 0x0D, false, false>(src, src_size, dst, dst_size, W, H, unpack, total_tags);
    case MODE_HL245: return detail::decode_420_impl<true, 0x0D, true, false>(src, src_size, dst, dst_size, W, H, unpack, total_tags);
    case MODE_HL245RAW: return detail::decode_420_impl<true, 0x0D, true, true>(src, src_size, dst, dst_size, W, H, unpack, total_tags);
    default: return DEC_ERR_UNSUPPORTED;
    }
}
inline int decode_frame(int layout, const uint8_t* src, size_t src_size, uint8_t* dst, size_t dst_size,
                        uint32_t W, uint32_t H, int unpack, int mode, uint32_t* total_tags = nullptr) {
    if (layout == LAYOUT_I420) return decode_i420(src, src_size, dst, dst_size, W, H, unpack, mode, total_tags);
    if (layout == LAYOUT_NV12) return decode_nv12(src, src_size, dst, dst_size, W, H, unpack, mode, total_tags);
    return DEC_ERR_ARGUMENT;
}
} // namespace qnhless

#endif // QN_HLESS_DECODE_HPP
