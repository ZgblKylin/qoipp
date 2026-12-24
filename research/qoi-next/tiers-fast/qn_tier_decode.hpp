// QOI Next "tiers-fast" experimental codec (decoder): fixed-layout C++14
// scalar / SWAR / SSE2 kernels for 16-sample blocks with adaptive signed
// bit-width tiers {2,3,4,5,6} plus RUN / INDEX / RAW.
//
// EXPERIMENT ONLY.  This is NOT the prototype bitstream and NOT a frozen
// format.  Relative to the prototype baseline:
//   * flags bit 10 (0x400) must be set => new experimental tier stream;
//   * DIFF2 (0x01), DIFF4 (0x02), RAW (0x03), RUN (0x00), INDEX (0x40..0x7F)
//     keep their baseline meaning and payload packing;
//   * new tags: DIFF3 = 0x06 (6 B payload), DIFF5 = 0x07 (10 B), DIFF6 = 0x08
//     (12 B).  A full 16-sample block with b-bit signed residuals uses
//     ceil(16*b/8) = 2*b payload bytes, LSB-first little-endian bit packing.
// The prototype rejects bit 10 as an unsupported flag; this decoder rejects
// prototype streams (flags = 4/5/6) as DEC_ERR_FORMAT.
#ifndef QN_TIER_DECODE_HPP
#define QN_TIER_DECODE_HPP

#include <cstddef>
#include <cstdint>
#include <cstring>

#if defined(__SSE2__)
#include <emmintrin.h>
#endif
#if defined(__SSSE3__)
#include <tmmintrin.h>
#endif

#if defined(__GNUC__) || defined(__clang__)
#define QNT_ALWAYS_INLINE __attribute__((always_inline)) inline
#define QNT_NOINLINE __attribute__((noinline))
#define QNT_RESTRICT __restrict
#else
#define QNT_ALWAYS_INLINE inline
#define QNT_NOINLINE
#define QNT_RESTRICT
#endif

namespace qntier {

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

inline const char* decode_status_name(int s) {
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

enum UnpackKind { UNPACK_SCALAR = 0, UNPACK_SWAR = 1, UNPACK_SIMD = 2 };
enum DictKind { DICT_NONE = 0, DICT_DIRECT = 1, DICT_FIFO = 2 };
enum TierPolicy { TIERS_FULL = 0, TIERS_2_4 = 1 };

inline const char* unpack_kind_name(int u) {
    return u == UNPACK_SCALAR ? "scalar" : (u == UNPACK_SWAR ? "swar" : (u == UNPACK_SIMD ? "simd" : "unknown"));
}
inline const char* dict_kind_name(int d) {
    return d == DICT_FIFO ? "fifo" : (d == DICT_NONE ? "none" : (d == DICT_DIRECT ? "direct" : "unknown"));
}

// Experimental header bits and tags.
static const uint32_t kFlagDiff2 = 1u << 2;
static const uint32_t kFlagTiers = 1u << 10;  // experimental tiers extension
static const uint8_t TAG_RUN = 0x00u;
static const uint8_t TAG_DIFF2 = 0x01u;
static const uint8_t TAG_DIFF4 = 0x02u;
static const uint8_t TAG_RAW = 0x03u;
static const uint8_t TAG_DIFF3 = 0x06u;
static const uint8_t TAG_DIFF5 = 0x07u;
static const uint8_t TAG_DIFF6 = 0x08u;
static const uint8_t TAG_INDEX_BASE = 0x40u;

inline uint32_t stream_flags(int dict) {
    return (uint32_t)dict | kFlagDiff2 | kFlagTiers;
}
inline int tier_payload_bytes(int b) { return 2 * b; }

// Small lookup tables shared by SWAR/SIMD unpackers.  Built once at startup.
struct TierTables {
    uint32_t lut2[256];   // 4 x 2-bit residuals -> 4 sign-extended bytes
    uint16_t lut10[1024]; // 2 x 5-bit residuals -> 2 sign-extended bytes
    uint16_t lut12[4096]; // 2 x 6-bit residuals -> 2 sign-extended bytes
    TierTables() {
        for (uint32_t x = 0; x < 256u; ++x) {
            uint32_t r = 0;
            for (int i = 0; i < 4; ++i) {
                const uint32_t v = (x >> (2 * i)) & 3u;
                const int s = (v >= 2u) ? (int)v - 4 : (int)v;
                r |= (uint32_t)(uint8_t)(int8_t)s << (8 * i);
            }
            lut2[x] = r;
        }
        for (uint32_t x = 0; x < 1024u; ++x) {
            const uint32_t a = x & 31u, b = (x >> 5) & 31u;
            const int sa = (a >= 16u) ? (int)a - 32 : (int)a;
            const int sb = (b >= 16u) ? (int)b - 32 : (int)b;
            lut10[x] = (uint16_t)((uint32_t)(uint8_t)(int8_t)sa | ((uint32_t)(uint8_t)(int8_t)sb << 8));
        }
        for (uint32_t x = 0; x < 4096u; ++x) {
            const uint32_t a = x & 63u, b = (x >> 6) & 63u;
            const int sa = (a >= 32u) ? (int)a - 64 : (int)a;
            const int sb = (b >= 32u) ? (int)b - 64 : (int)b;
            lut12[x] = (uint16_t)((uint32_t)(uint8_t)(int8_t)sa | ((uint32_t)(uint8_t)(int8_t)sb << 8));
        }
    }
};
inline const TierTables& tier_tables() {
    static const TierTables t;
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

// Prototype direct-mapped dictionary slot: FNV-1a over the 16 block bytes,
// folded with h ^ (h >> 32) to six bits.  Same as qn_fast_decode.hpp.
QNT_ALWAYS_INLINE uint32_t fnv_slot(const uint8_t* b) {
    const uint64_t prime = 1099511628211ULL;
    uint64_t h = 1469598103934665603ULL;
    for (int i = 0; i < 16; ++i) h = (h ^ (uint64_t)b[i]) * prime;
    h ^= h >> 32;
    return (uint32_t)(h & 63u);
}

// --- SWAR byte-wise add / prefix sum (little-endian x86-64) ---
QNT_ALWAYS_INLINE uint64_t badd64(uint64_t a, uint64_t b) {
    return ((a & 0x7F7F7F7F7F7F7F7FULL) + (b & 0x7F7F7F7F7F7F7F7FULL)) ^
           ((a ^ b) & 0x8080808080808080ULL);
}
QNT_ALWAYS_INLINE uint64_t bcast8(uint8_t v) {
    return 0x0101010101010101ULL * (uint64_t)v;
}
QNT_ALWAYS_INLINE uint64_t prefix8(uint64_t x) {
    x = badd64(x, x << 8);
    x = badd64(x, x << 16);
    x = badd64(x, x << 32);
    return x;
}

// Scalar reference unpacker for all tiers: LSB-first bit reader, sign-extend.
template <int B>
QNT_ALWAYS_INLINE uint8_t unpack_scalar_tier(const uint8_t* p, uint8_t left, uint8_t* out) {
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

// Extract the 16 signed residuals (without accumulation) with the same
// LSB-first bit order.
template <int B>
QNT_ALWAYS_INLINE void unpack_scalar_residuals(const uint8_t* p, uint8_t* res) {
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
        res[i] = (uint8_t)(((int)raw & sign) ? (int)raw - (1 << B) : (int)raw);
    }
}

// SWAR unpacker: scalar bit expansion + 64-bit byte-wise prefix sum.
template <int B>
QNT_ALWAYS_INLINE uint8_t unpack_swar_tier(const uint8_t* p, uint8_t left, uint8_t* out) {
    alignas(16) uint8_t res[16];
    unpack_scalar_residuals<B>(p, res);
    uint64_t w1 = ld64(res);
    uint64_t w2 = ld64(res + 8);
    w1 = badd64(prefix8(w1), bcast8(left));
    w2 = badd64(prefix8(w2), bcast8((uint8_t)((w1 >> 56) & 0xFFu)));
    st64(out, w1);
    st64(out + 8, w2);
    return (uint8_t)((w2 >> 56) & 0xFFu);
}

template <int U, int B>
QNT_ALWAYS_INLINE uint8_t unpack_tier(const uint8_t* p, uint8_t left, uint8_t* out) {
    return U == UNPACK_SWAR ? unpack_swar_tier<B>(p, left, out)
                            : unpack_scalar_tier<B>(p, left, out);
}

#if defined(__SSE2__)
namespace simd {

QNT_ALWAYS_INLINE __m128i bcast(uint8_t v) {
#if defined(__SSSE3__)
    return _mm_shuffle_epi8(_mm_cvtsi32_si128((int)v), _mm_setzero_si128());
#else
    return _mm_set1_epi8((char)v);
#endif
}
QNT_ALWAYS_INLINE __m128i bcast_last(__m128i x) {
#if defined(__SSSE3__)
    return _mm_shuffle_epi8(x, _mm_set1_epi8(15));
#else
    __m128i t = _mm_srli_si128(x, 15);
    t = _mm_unpacklo_epi8(t, t);
    t = _mm_unpacklo_epi16(t, t);
    return _mm_shuffle_epi32(t, 0);
#endif
}

// Inclusive byte prefix sum of 16 signed residuals, add left, store, and
// return the broadcast of the last output byte for the next block.
QNT_ALWAYS_INLINE __m128i finish(__m128i x, __m128i leftv, uint8_t* out) {
    x = _mm_add_epi8(x, _mm_slli_si128(x, 1));
    x = _mm_add_epi8(x, _mm_slli_si128(x, 2));
    x = _mm_add_epi8(x, _mm_slli_si128(x, 4));
    x = _mm_add_epi8(x, _mm_slli_si128(x, 8));
    x = _mm_add_epi8(x, leftv);
    _mm_storeu_si128(reinterpret_cast<__m128i*>(out), x);
    return bcast_last(x);
}

// 4-byte payload -> 16 sign-extended 2-bit residuals (one 256-entry LUT).
QNT_ALWAYS_INLINE __m128i expand2(const uint8_t* p) {
    uint32_t w;
    std::memcpy(&w, p, 4);
    const TierTables& t = tier_tables();
    const uint64_t lo = (uint64_t)t.lut2[w & 255u] | ((uint64_t)t.lut2[(w >> 8) & 255u] << 32);
    const uint64_t hi = (uint64_t)t.lut2[(w >> 16) & 255u] | ((uint64_t)t.lut2[(w >> 24) & 255u] << 32);
    return _mm_set_epi64x((long long)hi, (long long)lo);
}

// 6-byte payload -> 16 signed 3-bit residuals.  Each 12-bit group holds four
// residuals; pmulhuw with per-lane multiplier 2^(15-3i) extracts (g >> 3i),
// then bias-subtract and packsswb produce the 16 bytes.
QNT_ALWAYS_INLINE __m128i expand3(const uint8_t* p) {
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
    // Two's-complement sign extension of the 3-bit raw values: (raw ^ 4) - 4.
    __m128i va = _mm_sub_epi16(_mm_xor_si128(_mm_and_si128(_mm_mulhi_epu16(a, mm), seven), four), four);
    __m128i vb = _mm_sub_epi16(_mm_xor_si128(_mm_and_si128(_mm_mulhi_epu16(b, mm), seven), four), four);
    return _mm_packs_epi16(va, vb);
}

// 8-byte payload -> 16 signed 4-bit residuals (same as the fastpath DIFF4).
QNT_ALWAYS_INLINE __m128i expand4(const uint8_t* p) {
    const __m128i v = _mm_loadl_epi64(reinterpret_cast<const __m128i*>(p));
    const __m128i m = _mm_set1_epi8(0x0F);
    const __m128i lo = _mm_and_si128(v, m);
    const __m128i hi = _mm_and_si128(_mm_srli_epi16(v, 4), m);
    __m128i x = _mm_unpacklo_epi8(lo, hi);
    const __m128i s8 = _mm_set1_epi8(0x08);
    x = _mm_sub_epi8(_mm_xor_si128(x, s8), s8);
    return x;
}

// 10-byte payload -> 16 signed 5-bit residuals via 8 x 10-bit LUT lookups.
QNT_ALWAYS_INLINE __m128i expand5(const uint8_t* p) {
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
    const uint32_t g3 = (uint32_t)((lo >> 30) & 0x3FFu);  // bits 30..39 cross the 32-bit boundary
    const uint32_t g4 = (w1 >> 8) & 0x3FFu;
    const uint32_t g5 = (w1 >> 18) & 0x3FFu;
    const uint32_t g6 = ((w1 >> 28) & 0xFu) | ((t & 0x3Fu) << 4);
    const uint32_t g7 = (t >> 6) & 0x3FFu;
    const uint16_t* lut = tier_tables().lut10;
    const uint64_t a = (uint64_t)lut[g0] | ((uint64_t)lut[g1] << 16) | ((uint64_t)lut[g2] << 32) | ((uint64_t)lut[g3] << 48);
    const uint64_t b = (uint64_t)lut[g4] | ((uint64_t)lut[g5] << 16) | ((uint64_t)lut[g6] << 32) | ((uint64_t)lut[g7] << 48);
    return _mm_set_epi64x((long long)b, (long long)a);
}

// 12-byte payload -> 16 signed 6-bit residuals via 8 x 12-bit LUT lookups.
QNT_ALWAYS_INLINE __m128i expand6(const uint8_t* p) {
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
    const uint16_t* lut = tier_tables().lut12;
    const uint64_t a = (uint64_t)lut[g0] | ((uint64_t)lut[g1] << 16) | ((uint64_t)lut[g2] << 32) | ((uint64_t)lut[g3] << 48);
    const uint64_t b = (uint64_t)lut[g4] | ((uint64_t)lut[g5] << 16) | ((uint64_t)lut[g6] << 32) | ((uint64_t)lut[g7] << 48);
    return _mm_set_epi64x((long long)b, (long long)a);
}

} // namespace simd
#endif

struct DictState {
    alignas(16) uint8_t dict[64][16];
    uint8_t valid[64];
    uint8_t wptr;
};

template <int D>
QNT_ALWAYS_INLINE void dict_write(DictState& d, const uint8_t* vals) {
    if (D == DICT_NONE) return;
    if (D == DICT_FIFO) {
        const uint32_t slot = d.wptr;
        d.wptr = (uint8_t)((slot + 1u) & 63u);
        std::memcpy(d.dict[slot], vals, 16u);
        d.valid[slot] = 1u;
    } else {
        const uint32_t slot = fnv_slot(vals);
        std::memcpy(d.dict[slot], vals, 16u);
        d.valid[slot] = 1u;
    }
}

struct ColdResult {
    int err;
    const uint8_t* p;
    uint8_t left;
};

// Slow handler for non-tier tags: RUN / RAW / INDEX and errors.
template <int D>
QNT_NOINLINE ColdResult decode_other_slow(DictState& d, const uint8_t* p, const uint8_t* end,
                                          uint8_t tag, uint8_t left, uint8_t* QNT_RESTRICT out) {
    if (tag == TAG_RUN) {
        std::memset(out, left, 16u);
        return ColdResult{DEC_OK, p, left};
    }
    if (tag == TAG_RAW) {
        if ((size_t)(end - p) < 16u) return ColdResult{DEC_ERR_TRUNCATED, p, left};
        std::memcpy(out, p, 16u);
        p += 16u;
        dict_write<D>(d, out);
        return ColdResult{DEC_OK, p, out[15]};
    }
    if (tag >= TAG_INDEX_BASE) {
        if (tag >= 0x80u) return ColdResult{DEC_ERR_CORRUPT, p, left};
        const uint32_t slot = (uint32_t)(tag - TAG_INDEX_BASE);
        if (!d.valid[slot]) return ColdResult{DEC_ERR_INDEX, p, left};
        std::memcpy(out, d.dict[slot], 16u);
        return ColdResult{DEC_OK, p, out[15]};
    }
    return ColdResult{DEC_ERR_CORRUPT, p, left};
}

// Fully bounds-checked scalar block decoder (edge blocks, generic geometry).
template <int D>
QNT_ALWAYS_INLINE int decode_block_scalar(DictState& d, const uint8_t*& p, const uint8_t* end,
                                          uint32_t& tags, uint8_t& left, uint8_t* out) {
    if (p >= end) return DEC_ERR_TRUNCATED;
    const uint8_t tag = *p++;
    tags++;
    switch (tag) {
    case TAG_RUN:
        std::memset(out, left, 16u);
        return DEC_OK;
    case TAG_DIFF2:
        if ((size_t)(end - p) < 4u) return DEC_ERR_TRUNCATED;
        left = unpack_scalar_tier<2>(p, left, out); p += 4u; dict_write<D>(d, out);
        return DEC_OK;
    case TAG_DIFF3:
        if ((size_t)(end - p) < 6u) return DEC_ERR_TRUNCATED;
        left = unpack_scalar_tier<3>(p, left, out); p += 6u; dict_write<D>(d, out);
        return DEC_OK;
    case TAG_DIFF4:
        if ((size_t)(end - p) < 8u) return DEC_ERR_TRUNCATED;
        left = unpack_scalar_tier<4>(p, left, out); p += 8u; dict_write<D>(d, out);
        return DEC_OK;
    case TAG_DIFF5:
        if ((size_t)(end - p) < 10u) return DEC_ERR_TRUNCATED;
        left = unpack_scalar_tier<5>(p, left, out); p += 10u; dict_write<D>(d, out);
        return DEC_OK;
    case TAG_DIFF6:
        if ((size_t)(end - p) < 12u) return DEC_ERR_TRUNCATED;
        left = unpack_scalar_tier<6>(p, left, out); p += 12u; dict_write<D>(d, out);
        return DEC_OK;
    default: {
        ColdResult r = decode_other_slow<D>(d, p, end, tag, left, out);
        p = r.p; left = r.left;
        return r.err;
    }
    }
}

// Out-of-line edge wrapper: keeps the cold bounds-checked scalar decoder out
// of the hot loop's instruction footprint (the fastpath did the same with
// decode_block_edge).
template <int D>
QNT_NOINLINE int decode_block_edge_scalar(DictState& d, const uint8_t*& p, const uint8_t* end,
                                          uint32_t& tags, uint8_t& left, uint8_t* out) {
    return decode_block_scalar<D>(d, p, end, tags, left, out);
}

// Fast unrolled block decoder for the scalar and SWAR variants.
template <int U, int D>
QNT_ALWAYS_INLINE int decode_block_tier(DictState& d, const uint8_t*& p, const uint8_t* end,
                                        uint32_t& tags, uint8_t& left, uint8_t* out) {
    if (__builtin_expect((size_t)(end - p) < 17u, 0))
        return decode_block_edge_scalar<D>(d, p, end, tags, left, out);
    const uint8_t tag = *p++;
    tags++;
    if (tag == TAG_DIFF4) {
        left = unpack_tier<U, 4>(p, left, out); p += 8u; dict_write<D>(d, out); return DEC_OK;
    }
    if (tag == TAG_DIFF3) {
        left = unpack_tier<U, 3>(p, left, out); p += 6u; dict_write<D>(d, out); return DEC_OK;
    }
    if (tag == TAG_DIFF2) {
        left = unpack_tier<U, 2>(p, left, out); p += 4u; dict_write<D>(d, out); return DEC_OK;
    }
    if (tag == TAG_DIFF5) {
        left = unpack_tier<U, 5>(p, left, out); p += 10u; dict_write<D>(d, out); return DEC_OK;
    }
    if (tag == TAG_DIFF6) {
        left = unpack_tier<U, 6>(p, left, out); p += 12u; dict_write<D>(d, out); return DEC_OK;
    }
    ColdResult r = decode_other_slow<D>(d, p, end, tag, left, out);
    p = r.p; left = r.left;
    return r.err;
}

#if defined(__SSE2__)
// SIMD dispatch layout (compile-time ablation; see REPORT.md):
//   0 : DIFF4 inline; DIFF3/2/5/6 + RUN/RAW/INDEX/errors in one noinline
//       handler (keeps the hot loop small; fastpath-like).
//   1 : DIFF4 + DIFF3 inline; the rest in the noinline handler.  DEFAULT:
//       measured best for the full tier stream on generated photo.
//   2 : all five tiers inlined (largest code, kept for comparison).
//   3 : all five tiers inline but share one prefix-sum/store/dict tail.
#ifndef QNT_SIMD_DISPATCH
#define QNT_SIMD_DISPATCH 1
#endif

#if QNT_SIMD_DISPATCH != 2
// Non-DIFF4 tag handler.  Entry contract: at least 16 payload bytes remain
// after the tag (the caller verified >= 17 bytes before consuming it), so all
// fixed tier payloads and the 16-byte RAW payload can be loaded safely.
template <int D>
QNT_NOINLINE ColdResult decode_non4_simd(DictState& d, const uint8_t* p, const uint8_t* end,
                                         uint8_t tag, uint8_t left, uint8_t* out) {
    if (tag == TAG_DIFF3) {
        const __m128i last = simd::finish(simd::expand3(p), simd::bcast(left), out);
        dict_write<D>(d, out);
        return ColdResult{DEC_OK, p + 6u, (uint8_t)_mm_cvtsi128_si32(last)};
    }
    if (tag == TAG_DIFF5) {
        const __m128i last = simd::finish(simd::expand5(p), simd::bcast(left), out);
        dict_write<D>(d, out);
        return ColdResult{DEC_OK, p + 10u, (uint8_t)_mm_cvtsi128_si32(last)};
    }
    if (tag == TAG_DIFF2) {
        const __m128i last = simd::finish(simd::expand2(p), simd::bcast(left), out);
        dict_write<D>(d, out);
        return ColdResult{DEC_OK, p + 4u, (uint8_t)_mm_cvtsi128_si32(last)};
    }
    if (tag == TAG_DIFF6) {
        const __m128i last = simd::finish(simd::expand6(p), simd::bcast(left), out);
        dict_write<D>(d, out);
        return ColdResult{DEC_OK, p + 12u, (uint8_t)_mm_cvtsi128_si32(last)};
    }
    return decode_other_slow<D>(d, p, end, tag, left, out);
}
#endif

template <int D>
QNT_ALWAYS_INLINE int decode_block_tier_simd(DictState& d, const uint8_t*& p, const uint8_t* end,
                                             uint32_t& tags, __m128i& leftv, uint8_t* out) {
    if (__builtin_expect((size_t)(end - p) < 17u, 0)) {
        uint8_t left = (uint8_t)_mm_cvtsi128_si32(leftv);
        const int e = decode_block_edge_scalar<D>(d, p, end, tags, left, out);
        leftv = simd::bcast(left);
        return e;
    }
    const uint8_t tag = *p++;
    tags++;
    if (__builtin_expect(tag == TAG_DIFF4, 1)) {
        leftv = simd::finish(simd::expand4(p), leftv, out); p += 8u; dict_write<D>(d, out);
        return DEC_OK;
    }
#if QNT_SIMD_DISPATCH == 1
    if (tag == TAG_DIFF3) {
        leftv = simd::finish(simd::expand3(p), leftv, out); p += 6u; dict_write<D>(d, out);
        return DEC_OK;
    }
#endif
#if QNT_SIMD_DISPATCH == 2
    if (tag == TAG_DIFF3) {
        leftv = simd::finish(simd::expand3(p), leftv, out); p += 6u; dict_write<D>(d, out);
        return DEC_OK;
    }
    if (tag == TAG_DIFF2) {
        leftv = simd::finish(simd::expand2(p), leftv, out); p += 4u; dict_write<D>(d, out);
        return DEC_OK;
    }
    if (tag == TAG_DIFF5) {
        leftv = simd::finish(simd::expand5(p), leftv, out); p += 10u; dict_write<D>(d, out);
        return DEC_OK;
    }
    if (tag == TAG_DIFF6) {
        leftv = simd::finish(simd::expand6(p), leftv, out); p += 12u; dict_write<D>(d, out);
        return DEC_OK;
    }
    const uint8_t left = (uint8_t)_mm_cvtsi128_si32(leftv);
    ColdResult r = decode_other_slow<D>(d, p, end, tag, left, out);
    p = r.p;
    leftv = simd::bcast(r.left);
    return r.err;
#elif QNT_SIMD_DISPATCH == 3
    // All tiers inline but share one prefix-sum/store/dictionary tail to
    // keep the per-call-site footprint small.
    __m128i res;
    uint32_t adv;
    if (tag == TAG_DIFF4) { res = simd::expand4(p); adv = 8u; }
    else if (tag == TAG_DIFF3) { res = simd::expand3(p); adv = 6u; }
    else if (tag == TAG_DIFF2) { res = simd::expand2(p); adv = 4u; }
    else if (tag == TAG_DIFF5) { res = simd::expand5(p); adv = 10u; }
    else if (tag == TAG_DIFF6) { res = simd::expand6(p); adv = 12u; }
    else {
        const uint8_t left = (uint8_t)_mm_cvtsi128_si32(leftv);
        ColdResult r = decode_other_slow<D>(d, p, end, tag, left, out);
        p = r.p;
        leftv = simd::bcast(r.left);
        return r.err;
    }
    leftv = simd::finish(res, leftv, out);
    p += adv;
    dict_write<D>(d, out);
    return DEC_OK;
#else
    const uint8_t left = (uint8_t)_mm_cvtsi128_si32(leftv);
    ColdResult r = decode_non4_simd<D>(d, p, end, tag, left, out);
    p = r.p;
    leftv = simd::bcast(r.left);
    return r.err;
#endif
}
#endif

// Validates the experimental tiers header.  Requires bit 10 and diff2 bit.
inline int parse_header(const uint8_t* src, size_t n, uint32_t model, uint32_t sampling, int dict,
                        uint32_t W, uint32_t H, const uint8_t** payload, size_t* payload_size) {
    if (!src) return DEC_ERR_ARGUMENT;
    if (n < 32u) return DEC_ERR_TRUNCATED;
    if (src[0] != 'Q' || src[1] != 'N' || src[2] != 'X' || src[3] != 'T') return DEC_ERR_MAGIC;
    if (src[4] != 1u) return DEC_ERR_VERSION;
    if (src[5] != model || src[6] != sampling || src[7] != 0u) return DEC_ERR_FORMAT;
    if (W == 0u || H == 0u) return DEC_ERR_DIMENSION;
    if (rd32(src + 8) != W || rd32(src + 12) != H) return DEC_ERR_DIMENSION;
    if (rd32(src + 16) != stream_flags(dict)) return DEC_ERR_FORMAT;
    if (src[20] != 0u || src[21] != 0u || src[22] != 0u || src[23] != 0u) return DEC_ERR_CORRUPT;
    if (src[28] != 0u || src[29] != 0u || src[30] != 0u || src[31] != 0u) return DEC_ERR_CORRUPT;
    *payload = src + 32u;
    *payload_size = n - 32u;
    return DEC_OK;
}

QNT_ALWAYS_INLINE int read_tail(const uint8_t*& p, const uint8_t* end, uint32_t len,
                                uint8_t& left, uint8_t* out) {
    if ((size_t)(end - p) < len) return DEC_ERR_TRUNCATED;
    std::memcpy(out, p, len);
    p += len;
    left = out[len - 1u];
    return DEC_OK;
}

QNT_ALWAYS_INLINE void interleave_uv16(const uint8_t* u, const uint8_t* v, uint8_t* out) {
#if defined(__SSE2__)
    __m128i a = _mm_loadu_si128(reinterpret_cast<const __m128i*>(u));
    __m128i b = _mm_loadu_si128(reinterpret_cast<const __m128i*>(v));
    _mm_storeu_si128(reinterpret_cast<__m128i*>(out), _mm_unpacklo_epi8(a, b));
    _mm_storeu_si128(reinterpret_cast<__m128i*>(out + 16), _mm_unpackhi_epi8(a, b));
#else
    for (int i = 0; i < 16; ++i) { out[2 * i] = u[i]; out[2 * i + 1] = v[i]; }
#endif
}

#if defined(__SSSE3__)
alignas(16) static const uint8_t kRgbShuffle[9][16] = {
    {0x0u, 0x80u, 0x80u, 0x1u, 0x80u, 0x80u, 0x2u, 0x80u, 0x80u, 0x3u, 0x80u, 0x80u, 0x4u, 0x80u, 0x80u, 0x5u},
    {0x80u, 0x0u, 0x80u, 0x80u, 0x1u, 0x80u, 0x80u, 0x2u, 0x80u, 0x80u, 0x3u, 0x80u, 0x80u, 0x4u, 0x80u, 0x80u},
    {0x80u, 0x80u, 0x0u, 0x80u, 0x80u, 0x1u, 0x80u, 0x80u, 0x2u, 0x80u, 0x80u, 0x3u, 0x80u, 0x80u, 0x4u, 0x80u},
    {0x80u, 0x80u, 0x6u, 0x80u, 0x80u, 0x7u, 0x80u, 0x80u, 0x8u, 0x80u, 0x80u, 0x9u, 0x80u, 0x80u, 0xau, 0x80u},
    {0x5u, 0x80u, 0x80u, 0x6u, 0x80u, 0x80u, 0x7u, 0x80u, 0x80u, 0x8u, 0x80u, 0x80u, 0x9u, 0x80u, 0x80u, 0xau},
    {0x80u, 0x5u, 0x80u, 0x80u, 0x6u, 0x80u, 0x80u, 0x7u, 0x80u, 0x80u, 0x8u, 0x80u, 0x80u, 0x9u, 0x80u, 0x80u},
    {0x80u, 0xbu, 0x80u, 0x80u, 0xcu, 0x80u, 0x80u, 0xdu, 0x80u, 0x80u, 0xeu, 0x80u, 0x80u, 0xfu, 0x80u, 0x80u},
    {0x80u, 0x80u, 0xbu, 0x80u, 0x80u, 0xcu, 0x80u, 0x80u, 0xdu, 0x80u, 0x80u, 0xeu, 0x80u, 0x80u, 0xfu, 0x80u},
    {0xau, 0x80u, 0x80u, 0xbu, 0x80u, 0x80u, 0xcu, 0x80u, 0x80u, 0xdu, 0x80u, 0x80u, 0xeu, 0x80u, 0x80u, 0xfu}
};
#endif

QNT_ALWAYS_INLINE void interleave_rgb16(const uint8_t* r, const uint8_t* g, const uint8_t* b, uint8_t* out) {
#if defined(__SSSE3__)
    const __m128i R = _mm_loadu_si128(reinterpret_cast<const __m128i*>(r));
    const __m128i G = _mm_loadu_si128(reinterpret_cast<const __m128i*>(g));
    const __m128i B = _mm_loadu_si128(reinterpret_cast<const __m128i*>(b));
    for (int c = 0; c < 3; ++c) {
        __m128i x = _mm_or_si128(
            _mm_or_si128(
                _mm_shuffle_epi8(R, _mm_load_si128(reinterpret_cast<const __m128i*>(kRgbShuffle[3 * c + 0]))),
                _mm_shuffle_epi8(G, _mm_load_si128(reinterpret_cast<const __m128i*>(kRgbShuffle[3 * c + 1])))),
            _mm_shuffle_epi8(B, _mm_load_si128(reinterpret_cast<const __m128i*>(kRgbShuffle[3 * c + 2]))));
        _mm_storeu_si128(reinterpret_cast<__m128i*>(out + 16 * c), x);
    }
#else
    for (int i = 0; i < 16; ++i) { out[3 * i + 0] = r[i]; out[3 * i + 1] = g[i]; out[3 * i + 2] = b[i]; }
#endif
}

template <int U, int D>
int decode_rgb24_impl(const uint8_t* src, size_t src_size, uint8_t* dst, size_t dst_size,
                      uint32_t W, uint32_t H) {
    const uint8_t* payload = nullptr;
    size_t psize = 0;
    int e = parse_header(src, src_size, 0u, 0u, D, W, H, &payload, &psize);
    if (e != DEC_OK) return e;
    if (!dst) return DEC_ERR_ARGUMENT;
    const size_t need = (size_t)W * (size_t)H * 3u;
    if (dst_size < need) return DEC_ERR_CAPACITY;
    DictState ds;
    std::memset(&ds, 0, sizeof ds);
    const uint8_t* p = payload;
    const uint8_t* const end = payload + psize;
    uint32_t tags = 0;
    const uint32_t full_groups = W / 16u;
    const uint32_t rem = W % 16u;
#if defined(__SSE2__)
    if (U == UNPACK_SIMD) {
        for (uint32_t y = 0; y < H; ++y) {
            __m128i lr = _mm_setzero_si128();
            __m128i lg = lr, lb = lr;
            uint8_t* row = dst + (size_t)y * (size_t)W * 3u;
            for (uint32_t gx = 0; gx < full_groups; ++gx) {
                alignas(16) uint8_t r[16], g[16], b[16];
                const uint32_t x0 = gx * 16u;
                e = decode_block_tier_simd<D>(ds, p, end, tags, lr, r); if (e != DEC_OK) return e;
                e = decode_block_tier_simd<D>(ds, p, end, tags, lg, g); if (e != DEC_OK) return e;
                e = decode_block_tier_simd<D>(ds, p, end, tags, lb, b); if (e != DEC_OK) return e;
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
                e = decode_block_tier<U, D>(ds, p, end, tags, lr, r); if (e != DEC_OK) return e;
                e = decode_block_tier<U, D>(ds, p, end, tags, lg, g); if (e != DEC_OK) return e;
                e = decode_block_tier<U, D>(ds, p, end, tags, lb, b); if (e != DEC_OK) return e;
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

template <bool NV12, int U, int D>
int decode_420_impl(const uint8_t* src, size_t src_size, uint8_t* dst, size_t dst_size,
                    uint32_t W, uint32_t H) {
    const uint8_t* payload = nullptr;
    size_t psize = 0;
    int e = parse_header(src, src_size, 1u, 2u, D, W, H, &payload, &psize);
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
    DictState ds;
    std::memset(&ds, 0, sizeof ds);
    const uint8_t* p = payload;
    const uint8_t* const end = payload + psize;
    uint32_t tags = 0;
    if ((W % 32u == 0u) && ((H & 1u) == 0u)) {
        const uint32_t groups_x = W / 32u;
        const uint32_t group_rows = H / 2u;
#if defined(__SSE2__)
        if (U == UNPACK_SIMD) {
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
                    e = decode_block_tier_simd<D>(ds, p, end, tags, lY0, row0 + x0); if (e != DEC_OK) return e;
                    e = decode_block_tier_simd<D>(ds, p, end, tags, lY0, row0 + x0 + 16u); if (e != DEC_OK) return e;
                    e = decode_block_tier_simd<D>(ds, p, end, tags, lY1, row1 + x0); if (e != DEC_OK) return e;
                    e = decode_block_tier_simd<D>(ds, p, end, tags, lY1, row1 + x0 + 16u); if (e != DEC_OK) return e;
                    if (NV12) {
                        alignas(16) uint8_t ub[16], vb[16];
                        e = decode_block_tier_simd<D>(ds, p, end, tags, lU, ub); if (e != DEC_OK) return e;
                        e = decode_block_tier_simd<D>(ds, p, end, tags, lV, vb); if (e != DEC_OK) return e;
                        interleave_uv16(ub, vb, urow + (size_t)cx * 2u);
                    } else {
                        e = decode_block_tier_simd<D>(ds, p, end, tags, lU, urow + cx); if (e != DEC_OK) return e;
                        e = decode_block_tier_simd<D>(ds, p, end, tags, lV, vrow + cx); if (e != DEC_OK) return e;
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
                    e = decode_block_tier<U, D>(ds, p, end, tags, lY0, row0 + x0); if (e != DEC_OK) return e;
                    e = decode_block_tier<U, D>(ds, p, end, tags, lY0, row0 + x0 + 16u); if (e != DEC_OK) return e;
                    e = decode_block_tier<U, D>(ds, p, end, tags, lY1, row1 + x0); if (e != DEC_OK) return e;
                    e = decode_block_tier<U, D>(ds, p, end, tags, lY1, row1 + x0 + 16u); if (e != DEC_OK) return e;
                    if (NV12) {
                        alignas(16) uint8_t ub[16], vb[16];
                        e = decode_block_tier<U, D>(ds, p, end, tags, lU, ub); if (e != DEC_OK) return e;
                        e = decode_block_tier<U, D>(ds, p, end, tags, lV, vb); if (e != DEC_OK) return e;
                        interleave_uv16(ub, vb, urow + (size_t)cx * 2u);
                    } else {
                        e = decode_block_tier<U, D>(ds, p, end, tags, lU, urow + cx); if (e != DEC_OK) return e;
                        e = decode_block_tier<U, D>(ds, p, end, tags, lV, vrow + cx); if (e != DEC_OK) return e;
                    }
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
                uint32_t l1 = 0u;
                if (x1 < W) { l1 = W - x1; if (l1 > 16u) l1 = 16u; }
                const uint32_t cx = gx * 16u;
                uint32_t lc = 0u;
                if (cx < cw) { lc = cw - cx; if (lc > 16u) lc = 16u; }
                uint8_t vals[16];
                if (l0 == 16u) {
                    e = decode_block_scalar<D>(ds, p, end, tags, lY0, vals); if (e != DEC_OK) return e;
                    std::memcpy(row0 + x0, vals, 16u);
                } else if (l0 != 0u) {
                    e = read_tail(p, end, l0, lY0, vals); if (e != DEC_OK) return e;
                    std::memcpy(row0 + x0, vals, l0);
                }
                if (l1 == 16u) {
                    e = decode_block_scalar<D>(ds, p, end, tags, lY0, vals); if (e != DEC_OK) return e;
                    std::memcpy(row0 + x1, vals, 16u);
                } else if (l1 != 0u) {
                    e = read_tail(p, end, l1, lY0, vals); if (e != DEC_OK) return e;
                    std::memcpy(row0 + x1, vals, l1);
                }
                if (lower) {
                    if (l0 == 16u) {
                        e = decode_block_scalar<D>(ds, p, end, tags, lY1, vals); if (e != DEC_OK) return e;
                        std::memcpy(row1 + x0, vals, 16u);
                    } else if (l0 != 0u) {
                        e = read_tail(p, end, l0, lY1, vals); if (e != DEC_OK) return e;
                        std::memcpy(row1 + x0, vals, l0);
                    }
                    if (l1 == 16u) {
                        e = decode_block_scalar<D>(ds, p, end, tags, lY1, vals); if (e != DEC_OK) return e;
                        std::memcpy(row1 + x1, vals, 16u);
                    } else if (l1 != 0u) {
                        e = read_tail(p, end, l1, lY1, vals); if (e != DEC_OK) return e;
                        std::memcpy(row1 + x1, vals, l1);
                    }
                }
                if (lc != 0u) {
                    uint8_t ub[16], vb[16];
                    if (lc == 16u) {
                        e = decode_block_scalar<D>(ds, p, end, tags, lU, ub); if (e != DEC_OK) return e;
                        e = decode_block_scalar<D>(ds, p, end, tags, lV, vb); if (e != DEC_OK) return e;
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
    if (tags != rd32(src + 24u)) return DEC_ERR_CORRUPT;
    return DEC_OK;
}

template <int U, int D>
int dispatch_rgb24(const uint8_t* s, size_t n, uint8_t* d, size_t dn, uint32_t w, uint32_t h) {
    return decode_rgb24_impl<U, D>(s, n, d, dn, w, h);
}
template <int U, int D>
int dispatch_i420(const uint8_t* s, size_t n, uint8_t* d, size_t dn, uint32_t w, uint32_t h) {
    return decode_420_impl<false, U, D>(s, n, d, dn, w, h);
}
template <int U, int D>
int dispatch_nv12(const uint8_t* s, size_t n, uint8_t* d, size_t dn, uint32_t w, uint32_t h) {
    return decode_420_impl<true, U, D>(s, n, d, dn, w, h);
}

#define QNT_DECODE_CASE(FN, UK, DK) \
    if (dict == DK && unpack == UK) return detail::dispatch_##FN<UK, DK>(src, src_size, dst, dst_size, W, H)

} // namespace detail

inline int decode_rgb24(const uint8_t* src, size_t src_size, uint8_t* dst, size_t dst_size,
                        uint32_t W, uint32_t H, int unpack, int dict) {
    QNT_DECODE_CASE(rgb24, UNPACK_SCALAR, DICT_NONE);
    QNT_DECODE_CASE(rgb24, UNPACK_SWAR, DICT_NONE);
    QNT_DECODE_CASE(rgb24, UNPACK_SIMD, DICT_NONE);
    QNT_DECODE_CASE(rgb24, UNPACK_SCALAR, DICT_DIRECT);
    QNT_DECODE_CASE(rgb24, UNPACK_SWAR, DICT_DIRECT);
    QNT_DECODE_CASE(rgb24, UNPACK_SIMD, DICT_DIRECT);
    QNT_DECODE_CASE(rgb24, UNPACK_SCALAR, DICT_FIFO);
    QNT_DECODE_CASE(rgb24, UNPACK_SWAR, DICT_FIFO);
    QNT_DECODE_CASE(rgb24, UNPACK_SIMD, DICT_FIFO);
    return DEC_ERR_UNSUPPORTED;
}
inline int decode_i420(const uint8_t* src, size_t src_size, uint8_t* dst, size_t dst_size,
                       uint32_t W, uint32_t H, int unpack, int dict) {
    QNT_DECODE_CASE(i420, UNPACK_SCALAR, DICT_NONE);
    QNT_DECODE_CASE(i420, UNPACK_SWAR, DICT_NONE);
    QNT_DECODE_CASE(i420, UNPACK_SIMD, DICT_NONE);
    QNT_DECODE_CASE(i420, UNPACK_SCALAR, DICT_DIRECT);
    QNT_DECODE_CASE(i420, UNPACK_SWAR, DICT_DIRECT);
    QNT_DECODE_CASE(i420, UNPACK_SIMD, DICT_DIRECT);
    QNT_DECODE_CASE(i420, UNPACK_SCALAR, DICT_FIFO);
    QNT_DECODE_CASE(i420, UNPACK_SWAR, DICT_FIFO);
    QNT_DECODE_CASE(i420, UNPACK_SIMD, DICT_FIFO);
    return DEC_ERR_UNSUPPORTED;
}
inline int decode_nv12(const uint8_t* src, size_t src_size, uint8_t* dst, size_t dst_size,
                       uint32_t W, uint32_t H, int unpack, int dict) {
    QNT_DECODE_CASE(nv12, UNPACK_SCALAR, DICT_NONE);
    QNT_DECODE_CASE(nv12, UNPACK_SWAR, DICT_NONE);
    QNT_DECODE_CASE(nv12, UNPACK_SIMD, DICT_NONE);
    QNT_DECODE_CASE(nv12, UNPACK_SCALAR, DICT_DIRECT);
    QNT_DECODE_CASE(nv12, UNPACK_SWAR, DICT_DIRECT);
    QNT_DECODE_CASE(nv12, UNPACK_SIMD, DICT_DIRECT);
    QNT_DECODE_CASE(nv12, UNPACK_SCALAR, DICT_FIFO);
    QNT_DECODE_CASE(nv12, UNPACK_SWAR, DICT_FIFO);
    QNT_DECODE_CASE(nv12, UNPACK_SIMD, DICT_FIFO);
    return DEC_ERR_UNSUPPORTED;
}

#undef QNT_DECODE_CASE

} // namespace qntier

#endif // QN_TIER_DECODE_HPP
