// QOI Next dict-tiers strict single-pass decoder (4:2:0, no alpha, single
// Slice, LEFT, 16-sample blocks, 32 B header).  Derived from dict-opt's
// qn_do_decode.hpp: same dictionary modes and strict single-pass semantics,
// plus the optional DIFF5 tier (tag 0x07, 10 B payload, residuals in
// [-16, 15]) used by policy {2,4,5}.  Every full durable block (DIFF2, DIFF4,
// DIFF5, RAW) writes the dictionary for the dictionary modes on every stream,
// including streams with no INDEX.  Each input tag is visited once and each
// output block is stored once.  No optimistic elision, no re-run, no read-back.
//
// Stream flags (all experimental):
//   policy {2,4}:   none=4, direct-FNV=5, FIFO=6, direct-fast=0x805
//   policy {2,4,5}: base | 0x400 (tiers bit 10, same convention as tiers-fast):
//                   none=1028, direct-FNV=1029, FIFO=1030, direct-fast=0xC05
//   Bit 10 marks the DIFF5 tier as enabled; bit 11 remains the direct-fast
//   experiment bit.  Prototype baseline streams (flags 4/5/6) are accepted
//   only by policy {2,4}; prototype/qnsp/tiers-fast reject direct-fast flags.
//   A {2,4,5} stream with none/FNV/FIFO flags is accepted by tiers-fast's
//   decoder (it enables a superset of the tiers and reads DIFF2/DIFF4/DIFF5).
#ifndef QN_DT_DECODE_HPP
#define QN_DT_DECODE_HPP

#include <cstddef>
#include <cstdint>
#include <cstring>

#include "qn_dt_hash.hpp"

#if defined(__SSE2__)
#include <emmintrin.h>
#endif
#if defined(__SSSE3__)
#include <tmmintrin.h>
#endif

#if defined(__GNUC__) || defined(__clang__)
#define QNDT_ALWAYS_INLINE __attribute__((always_inline)) inline
#define QNDT_NOINLINE __attribute__((noinline))
#define QNDT_RESTRICT __restrict
#else
#define QNDT_ALWAYS_INLINE inline
#define QNDT_NOINLINE
#define QNDT_RESTRICT
#endif

// Optional trace hooks compiled into the correctness binary only (QNDT_TRACE).
// They observe tag cursors, delivered-output intervals and dictionary writes;
// the benchmark and production-style builds contain no hook calls.
#if defined(QNDT_TRACE)
extern "C" void qndt_trace_tag(const uint8_t* tag_ptr);
extern "C" void qndt_trace_out(const uint8_t* out_ptr, size_t len);
extern "C" void qndt_trace_dict(int dict_kind, const uint8_t* vals);
#define QNDT_TRACE_TAG(p) qndt_trace_tag((p))
#define QNDT_TRACE_OUT(p, n) qndt_trace_out((p), (n))
#define QNDT_TRACE_DICT(d, v) qndt_trace_dict((d), (v))
#else
#define QNDT_TRACE_TAG(p) ((void)0)
#define QNDT_TRACE_OUT(p, n) ((void)0)
#define QNDT_TRACE_DICT(d, v) ((void)0)
#endif

namespace qndt {

enum DecodeStatus {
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

enum UnpackKind {
    UNPACK_SCALAR = 0,
    UNPACK_SWAR = 1,
    UNPACK_SIMD = 2
};

enum DictKind {
    DICT_NONE = 0,
    DICT_DIRECT_FNV = 1,   // baseline direct mapping, FNV-1a(16 bytes) & 63
    DICT_DIRECT = DICT_DIRECT_FNV,
    DICT_FIFO = 2,         // baseline FIFO ring, write pointer order
    DICT_DIRECT_FAST = 3   // direct mapping with qndt::dt_hash_slot (flags bit 11)
};

// Tier policy: {2,4} is the dict-opt baseline tag set (DIFF2/DIFF4 only);
// {2,4,5} additionally enables DIFF5 (tag 0x07, 10 B payload).  Encoder
// decision order for {2,4,5}: RUN, INDEX, DIFF2, DIFF4, DIFF5, RAW, so a
// DIFF5 block is exactly one whose residuals fit [-16,15] but not [-8,7].
enum TierPolicy { POLICY_2_4 = 0, POLICY_2_4_5 = 1 };

inline const char* policy_name(int p) {
    switch (p) {
    case POLICY_2_4: return "2_4";
    case POLICY_2_4_5: return "2_4_5";
    default: return "unknown";
    }
}

static const uint8_t DT_TAG_RUN = 0x00u;
static const uint8_t DT_TAG_DIFF2 = 0x01u;
static const uint8_t DT_TAG_DIFF4 = 0x02u;
static const uint8_t DT_TAG_RAW = 0x03u;
static const uint8_t DT_TAG_DIFF5 = 0x07u;
static const uint8_t DT_TAG_INDEX_BASE = 0x40u;
static const uint32_t DT_FLAG_TIERS = 1u << 10;    // 0x400: {2,4,5} extension
static const uint32_t DT_FLAG_DIRECT_FAST = 0x800u; // experiment-only bit 11

// Stream header flags for a dictionary mode and tier policy.  Baseline
// {2,4} values 4/5/6 are byte-compatible with prototype and qnsp; {2,4,5}
// adds bit 10 (0x400) to the same dictionary bits.
inline uint32_t dict_stream_flags(int d, int policy = POLICY_2_4) {
    uint32_t base = 0xFFFFFFFFu;
    switch (d) {
    case DICT_NONE: base = 4u; break;
    case DICT_DIRECT_FNV: base = 5u; break;
    case DICT_FIFO: base = 6u; break;
    case DICT_DIRECT_FAST: base = DT_FLAG_DIRECT_FAST | 5u; break;
    default: return 0xFFFFFFFFu;
    }
    if (policy == POLICY_2_4) return base;
    if (policy == POLICY_2_4_5) return base | DT_FLAG_TIERS;
    return 0xFFFFFFFFu;
}

inline const char* unpack_kind_name(int u) {
    switch (u) {
    case UNPACK_SCALAR: return "scalar";
    case UNPACK_SWAR: return "swar";
    case UNPACK_SIMD: return "simd";
    default: return "unknown";
    }
}

inline const char* dict_kind_name(int d) {
    switch (d) {
    case DICT_NONE: return "none";
    case DICT_DIRECT_FNV: return "direct-fnv";
    case DICT_FIFO: return "fifo";
    case DICT_DIRECT_FAST: return "direct-fast";
    default: return "unknown";
    }
}

namespace detail {

inline uint32_t rd32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

inline uint32_t load32(const uint8_t* p) {
    uint32_t v;
    std::memcpy(&v, p, sizeof v);
    return v;
}

inline void store64(uint8_t* p, uint64_t v) {
    std::memcpy(p, &v, sizeof v);
}

inline void store32(uint8_t* p, uint32_t v) {
    std::memcpy(p, &v, sizeof v);
}

// The prototype's direct-mapped dictionary slot: FNV-1a over the 16 block bytes,
// then h ^ (h >> 32) folded to six bits.  Kept bit-exact with qoi_next_proto.c.
QNDT_ALWAYS_INLINE uint32_t fnv_slot(const uint8_t* b) {
    const uint64_t prime = 1099511628211ULL;
    uint64_t h = 1469598103934665603ULL;
    h = (h ^ (uint64_t)b[0]) * prime;
    h = (h ^ (uint64_t)b[1]) * prime;
    h = (h ^ (uint64_t)b[2]) * prime;
    h = (h ^ (uint64_t)b[3]) * prime;
    h = (h ^ (uint64_t)b[4]) * prime;
    h = (h ^ (uint64_t)b[5]) * prime;
    h = (h ^ (uint64_t)b[6]) * prime;
    h = (h ^ (uint64_t)b[7]) * prime;
    h = (h ^ (uint64_t)b[8]) * prime;
    h = (h ^ (uint64_t)b[9]) * prime;
    h = (h ^ (uint64_t)b[10]) * prime;
    h = (h ^ (uint64_t)b[11]) * prime;
    h = (h ^ (uint64_t)b[12]) * prime;
    h = (h ^ (uint64_t)b[13]) * prime;
    h = (h ^ (uint64_t)b[14]) * prime;
    h = (h ^ (uint64_t)b[15]) * prime;
    h ^= h >> 32;
    return (uint32_t)(h & 63u);
}

// --- byte-wise SWAR helpers (little-endian hosts; x86-64 target) ---
QNDT_ALWAYS_INLINE uint64_t badd64(uint64_t a, uint64_t b) {
    return ((a & 0x7F7F7F7F7F7F7F7FULL) + (b & 0x7F7F7F7F7F7F7F7FULL)) ^
           ((a ^ b) & 0x8080808080808080ULL);
}

QNDT_ALWAYS_INLINE uint64_t bcast8(uint8_t v) {
    return 0x0101010101010101ULL * (uint64_t)v;
}

QNDT_ALWAYS_INLINE uint64_t prefix8(uint64_t x) {
    x = badd64(x, x << 8);
    x = badd64(x, x << 16);
    x = badd64(x, x << 32);
    return x;
}

QNDT_ALWAYS_INLINE uint64_t unpack_nibbles32(uint32_t x) {
    uint64_t v = (uint64_t)(x & 0xFFFFu) | ((uint64_t)(x >> 16) << 32);
    v = (v & 0x000000FF000000FFULL) | ((v & 0x0000FF000000FF00ULL) << 8);
    v = (v & 0x000F000F000F000FULL) | ((v & 0x00F000F000F000F0ULL) << 4);
    return v;
}

QNDT_ALWAYS_INLINE uint64_t signext4(uint64_t v) {
    return v | ((v & 0x0808080808080808ULL) * 0x1EULL);
}

QNDT_ALWAYS_INLINE uint32_t unpack2(uint8_t x) {
    uint32_t v = (uint32_t)(x & 0x03u) | ((uint32_t)(x & 0x0Cu) << 2) |
                 ((uint32_t)(x & 0x30u) << 4) | ((uint32_t)(x & 0xC0u) << 6);
    uint32_t w = (v & 0xFFu) | ((v >> 8) << 16);
    w = (w & 0x000F000Fu) | ((w & 0x00F000F0u) << 4);
    return w | ((w & 0x02020202u) * 0x7Eu);
}

static const int8_t kRes4[16] = {0, 1, 2, 3, 4, 5, 6, 7, -8, -7, -6, -5, -4, -3, -2, -1};
static const int8_t kRes2[4] = {0, 1, -2, -1};

// DIFF5 payload: 16 signed 5-bit residuals stored two's-complement LSB-first,
// residual i at bit offset i*5, little-endian bit order (10 bytes total).
// This is the same bit layout as tiers-fast / lean-hot TAG_DIFF5 = 0x07.
QNDT_ALWAYS_INLINE void dt_unpack5_residuals(const uint8_t* p, uint8_t* res) {
    for (int i = 0; i < 16; ++i) {
        const int bit = i * 5;
        const int byte = bit >> 3;
        const int shift = bit & 7;
        uint32_t v = (uint32_t)p[byte] >> shift;
        if (shift > 3) v |= (uint32_t)p[byte + 1] << (8 - shift);
        const uint32_t raw = v & 31u;
        res[i] = (uint8_t)((raw & 16u) ? ((int)raw - 32) : (int)raw);
    }
}

// lut10[g] maps two packed 5-bit residuals (a = bits 0..4, b = bits 5..9) to
// two sign-extended residual bytes.  Used by the SWAR/SIMD DIFF5 unpackers.
inline const uint16_t* dt_diff5_pair_table() {
    struct PairTable {
        uint16_t v[1024];
        PairTable() {
            for (uint32_t x = 0; x < 1024u; ++x) {
                const uint32_t a = x & 31u, b = (x >> 5) & 31u;
                const int sa = (a >= 16u) ? (int)a - 32 : (int)a;
                const int sb = (b >= 16u) ? (int)b - 32 : (int)b;
                v[x] = (uint16_t)((uint32_t)(uint8_t)(int8_t)sa |
                                  ((uint32_t)(uint8_t)(int8_t)sb << 8));
            }
        }
    };
    static const PairTable t;
    return t.v;
}

template <int U> struct Unpack;

template <> struct Unpack<UNPACK_SCALAR> {
    static QNDT_ALWAYS_INLINE uint8_t diff4(const uint8_t* p, uint8_t left, uint8_t* out) {
        uint8_t acc = left;
        for (int i = 0; i < 16; ++i) {
            acc = (uint8_t)(acc + kRes4[(p[i >> 1] >> (4 * (i & 1))) & 15u]);
            out[i] = acc;
        }
        return acc;
    }
    static QNDT_ALWAYS_INLINE uint8_t diff2(const uint8_t* p, uint8_t left, uint8_t* out) {
        uint8_t acc = left;
        for (int i = 0; i < 16; ++i) {
            acc = (uint8_t)(acc + kRes2[(p[i >> 2] >> (2 * (i & 3))) & 3u]);
            out[i] = acc;
        }
        return acc;
    }
    static QNDT_ALWAYS_INLINE uint8_t diff5(const uint8_t* p, uint8_t left, uint8_t* out) {
        uint8_t res[16];
        dt_unpack5_residuals(p, res);
        uint8_t acc = left;
        for (int i = 0; i < 16; ++i) { acc = (uint8_t)(acc + res[i]); out[i] = acc; }
        return acc;
    }
};

template <> struct Unpack<UNPACK_SWAR> {
    static QNDT_ALWAYS_INLINE uint8_t diff4(const uint8_t* p, uint8_t left, uint8_t* out) {
        uint64_t w1 = signext4(unpack_nibbles32(load32(p)));
        uint64_t w2 = signext4(unpack_nibbles32(load32(p + 4)));
        w1 = badd64(prefix8(w1), bcast8(left));
        w2 = badd64(prefix8(w2), bcast8((uint8_t)((w1 >> 56) & 0xFFu)));
        store64(out, w1);
        store64(out + 8, w2);
        return (uint8_t)((w2 >> 56) & 0xFFu);
    }
    static QNDT_ALWAYS_INLINE uint8_t diff2(const uint8_t* p, uint8_t left, uint8_t* out) {
        uint64_t w1 = (uint64_t)unpack2(p[0]) | ((uint64_t)unpack2(p[1]) << 32);
        uint64_t w2 = (uint64_t)unpack2(p[2]) | ((uint64_t)unpack2(p[3]) << 32);
        w1 = badd64(prefix8(w1), bcast8(left));
        w2 = badd64(prefix8(w2), bcast8((uint8_t)((w1 >> 56) & 0xFFu)));
        store64(out, w1);
        store64(out + 8, w2);
        return (uint8_t)((w2 >> 56) & 0xFFu);
    }
    static QNDT_ALWAYS_INLINE uint8_t diff5(const uint8_t* p, uint8_t left, uint8_t* out) {
        uint8_t res[16];
        dt_unpack5_residuals(p, res);
        uint64_t w1, w2;
        std::memcpy(&w1, res, 8);
        std::memcpy(&w2, res + 8, 8);
        w1 = badd64(prefix8(w1), bcast8(left));
        w2 = badd64(prefix8(w2), bcast8((uint8_t)((w1 >> 56) & 0xFFu)));
        store64(out, w1);
        store64(out + 8, w2);
        return (uint8_t)((w2 >> 56) & 0xFFu);
    }
};

template <> struct Unpack<UNPACK_SIMD> {
#if defined(__SSE2__)
    static QNDT_ALWAYS_INLINE __m128i bcast(uint8_t v) {
#if defined(__SSSE3__)
        return _mm_shuffle_epi8(_mm_cvtsi32_si128((int)v), _mm_setzero_si128());
#else
        return _mm_set1_epi8((char)v);
#endif
    }
    static QNDT_ALWAYS_INLINE __m128i bcast_last(__m128i x) {
#if defined(__SSSE3__)
        return _mm_shuffle_epi8(x, _mm_set1_epi8(15));
#else
        __m128i t = _mm_srli_si128(x, 15);
        t = _mm_unpacklo_epi8(t, t);
        t = _mm_unpacklo_epi16(t, t);
        return _mm_shuffle_epi32(t, 0);
#endif
    }
    static QNDT_ALWAYS_INLINE uint8_t diff4(const uint8_t* p, uint8_t left, uint8_t* out) {
        __m128i v = _mm_loadl_epi64(reinterpret_cast<const __m128i*>(p));
        const __m128i m = _mm_set1_epi8(0x0F);
        __m128i lo = _mm_and_si128(v, m);
        __m128i hi = _mm_and_si128(_mm_srli_epi16(v, 4), m);
        __m128i x = _mm_unpacklo_epi8(lo, hi);
        const __m128i s8 = _mm_set1_epi8(0x08);
        x = _mm_sub_epi8(_mm_xor_si128(x, s8), s8);
        x = _mm_add_epi8(x, _mm_slli_si128(x, 1));
        x = _mm_add_epi8(x, _mm_slli_si128(x, 2));
        x = _mm_add_epi8(x, _mm_slli_si128(x, 4));
        x = _mm_add_epi8(x, _mm_slli_si128(x, 8));
        x = _mm_add_epi8(x, bcast(left));
        _mm_storeu_si128(reinterpret_cast<__m128i*>(out), x);
        const uint32_t t4 = (uint32_t)_mm_cvtsi128_si32(_mm_srli_si128(x, 12));
        return (uint8_t)(t4 >> 24);
    }
    // DIFF4 block as a vector (no store): the caller stores it, broadcasts the
    // last byte for the running left state, and hands the same register to the
    // dictionary write (no store->load round trip for direct/FIFO).
    static QNDT_ALWAYS_INLINE __m128i diff4_block_vec(const uint8_t* p, __m128i leftv) {
        __m128i v = _mm_loadl_epi64(reinterpret_cast<const __m128i*>(p));
        const __m128i m = _mm_set1_epi8(0x0F);
        __m128i lo = _mm_and_si128(v, m);
        __m128i hi = _mm_and_si128(_mm_srli_epi16(v, 4), m);
        __m128i x = _mm_unpacklo_epi8(lo, hi);
        const __m128i s8 = _mm_set1_epi8(0x08);
        x = _mm_sub_epi8(_mm_xor_si128(x, s8), s8);
        x = _mm_add_epi8(x, _mm_slli_si128(x, 1));
        x = _mm_add_epi8(x, _mm_slli_si128(x, 2));
        x = _mm_add_epi8(x, _mm_slli_si128(x, 4));
        x = _mm_add_epi8(x, _mm_slli_si128(x, 8));
        x = _mm_add_epi8(x, leftv);
        return x;
    }
    static QNDT_ALWAYS_INLINE __m128i diff4_vec(const uint8_t* p, __m128i leftv, uint8_t* out) {
        __m128i x = diff4_block_vec(p, leftv);
        _mm_storeu_si128(reinterpret_cast<__m128i*>(out), x);
        return bcast_last(x);
    }
    // SSE2 DIFF2: four packed bytes -> 4x4 matrix of 2-bit residuals (four
    // shifted/masked copies), transpose with punpcklbw/punpcklwd, sign-extend
    // with (^2)-2, then the same 4-step byte prefix sum as DIFF4.
    static QNDT_ALWAYS_INLINE __m128i diff2_block_vec(const uint8_t* p, __m128i leftv) {
        uint32_t v32;
        std::memcpy(&v32, p, 4);
        __m128i v = _mm_cvtsi32_si128((int)v32);
        const __m128i m3 = _mm_set1_epi32(0x03030303);
        __m128i a0 = _mm_and_si128(v, m3);
        __m128i a1 = _mm_and_si128(_mm_srli_epi32(v, 2), m3);
        __m128i a2 = _mm_and_si128(_mm_srli_epi32(v, 4), m3);
        __m128i a3 = _mm_and_si128(_mm_srli_epi32(v, 6), m3);
        __m128i lo = _mm_unpacklo_epi8(a0, a1);
        __m128i hi = _mm_unpacklo_epi8(a2, a3);
        __m128i x = _mm_unpacklo_epi16(lo, hi);
        const __m128i s2 = _mm_set1_epi8(0x02);
        x = _mm_sub_epi8(_mm_xor_si128(x, s2), s2);
        x = _mm_add_epi8(x, _mm_slli_si128(x, 1));
        x = _mm_add_epi8(x, _mm_slli_si128(x, 2));
        x = _mm_add_epi8(x, _mm_slli_si128(x, 4));
        x = _mm_add_epi8(x, _mm_slli_si128(x, 8));
        x = _mm_add_epi8(x, leftv);
        return x;
    }
    static QNDT_ALWAYS_INLINE __m128i diff2_vec(const uint8_t* p, __m128i leftv, uint8_t* out) {
        __m128i x = diff2_block_vec(p, leftv);
        _mm_storeu_si128(reinterpret_cast<__m128i*>(out), x);
        return bcast_last(x);
    }
    // DIFF5: eight 10-bit groups each hold two 5-bit residuals; lut10 expands
    // each group to two signed bytes, the two 64-bit lanes are assembled with
    // set_epi64x and accumulated with the same four-step byte prefix sum.
    static QNDT_ALWAYS_INLINE __m128i diff5_block_vec(const uint8_t* p, __m128i leftv) {
        uint64_t lo;
        uint16_t tail;
        std::memcpy(&lo, p, 8);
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
        const uint16_t* lut = dt_diff5_pair_table();
        const uint64_t a = (uint64_t)lut[g0] | ((uint64_t)lut[g1] << 16) |
                           ((uint64_t)lut[g2] << 32) | ((uint64_t)lut[g3] << 48);
        const uint64_t b = (uint64_t)lut[g4] | ((uint64_t)lut[g5] << 16) |
                           ((uint64_t)lut[g6] << 32) | ((uint64_t)lut[g7] << 48);
        __m128i x = _mm_set_epi64x((long long)b, (long long)a);
        x = _mm_add_epi8(x, _mm_slli_si128(x, 1));
        x = _mm_add_epi8(x, _mm_slli_si128(x, 2));
        x = _mm_add_epi8(x, _mm_slli_si128(x, 4));
        x = _mm_add_epi8(x, _mm_slli_si128(x, 8));
        x = _mm_add_epi8(x, leftv);
        return x;
    }
#else
    static QNDT_ALWAYS_INLINE uint8_t diff4(const uint8_t* p, uint8_t left, uint8_t* out) {
        return Unpack<UNPACK_SWAR>::diff4(p, left, out);
    }
#endif
    static QNDT_ALWAYS_INLINE uint8_t diff2(const uint8_t* p, uint8_t left, uint8_t* out) {
#if defined(__SSE2__)
        __m128i x = diff2_block_vec(p, bcast(left));
        _mm_storeu_si128(reinterpret_cast<__m128i*>(out), x);
        return (uint8_t)_mm_cvtsi128_si32(bcast_last(x));
#else
        return Unpack<UNPACK_SWAR>::diff2(p, left, out);
#endif
    }
    static QNDT_ALWAYS_INLINE uint8_t diff5(const uint8_t* p, uint8_t left, uint8_t* out) {
#if defined(__SSE2__)
        __m128i x = diff5_block_vec(p, bcast(left));
        _mm_storeu_si128(reinterpret_cast<__m128i*>(out), x);
        return (uint8_t)_mm_cvtsi128_si32(bcast_last(x));
#else
        return Unpack<UNPACK_SWAR>::diff5(p, left, out);
#endif
    }
};
inline uint32_t read_u32(const uint8_t* p) { return rd32(p); }

// Validates the fixed header (dictionary mode + tier policy flags) and
// returns the payload span.  Flags must match exactly, so a {2,4} stream is
// rejected by a {2,4,5} decoder and vice versa.
inline int parse_header(const uint8_t* src, size_t n, uint32_t model, uint32_t sampling,
                        int dict, int policy, uint32_t W, uint32_t H, const uint8_t** payload,
                        size_t* payload_size) {
    if (!src) return DEC_ERR_ARGUMENT;
    if (n < 32u) return DEC_ERR_TRUNCATED;
    if (src[0] != 'Q' || src[1] != 'N' || src[2] != 'X' || src[3] != 'T') return DEC_ERR_MAGIC;
    if (src[4] != 1u) return DEC_ERR_VERSION;
    if (src[5] != model || src[6] != sampling || src[7] != 0u) return DEC_ERR_FORMAT;
    if (W == 0u || H == 0u) return DEC_ERR_DIMENSION;
    if (rd32(src + 8) != W || rd32(src + 12) != H) return DEC_ERR_DIMENSION;
    {
        uint32_t flags = rd32(src + 16);
        uint32_t want = dict_stream_flags(dict, policy);
        if (flags != want) return DEC_ERR_FORMAT;
    }
    if (src[20] != 0u || src[21] != 0u || src[22] != 0u || src[23] != 0u) return DEC_ERR_CORRUPT;
    if (src[28] != 0u || src[29] != 0u || src[30] != 0u || src[31] != 0u) return DEC_ERR_CORRUPT;
    *payload = src + 32u;
    *payload_size = n - 32u;
    return DEC_OK;
}

struct DictState {
    alignas(16) uint8_t dict[64][16];
    uint8_t valid[64];
    uint8_t wptr;
};

template <int DICT>
QNDT_ALWAYS_INLINE void dict_write(DictState& d, const uint8_t* vals) {
    if (DICT == DICT_NONE) { return; }
    if (DICT == DICT_FIFO) {
        uint32_t slot = d.wptr;
        d.wptr = (uint8_t)((slot + 1u) & 63u);
        std::memcpy(d.dict[slot], vals, 16u);
        d.valid[slot] = 1u;
    } else if (DICT == DICT_DIRECT_FAST) {
        uint32_t slot = dt_hash_slot(vals);
        std::memcpy(d.dict[slot], vals, 16u);
        d.valid[slot] = 1u;
    } else {
        uint32_t slot = fnv_slot(vals);
        std::memcpy(d.dict[slot], vals, 16u);
        d.valid[slot] = 1u;
    }
    QNDT_TRACE_DICT(DICT, vals);
}

#if defined(__SSE2__)
// Vector-register dictionary write: FIFO stores the register directly; DIRECT
// hashes the 16 bytes at "vals" (the freshly written output block, or the RAW
// payload in place for RAW) with the baseline byte-load FNV-1a.  A register
// extracted/shift variant (fnv_slot_u64) measured ~2.8 instr/B worse for
// photo and was dropped.  DICT_DIRECT_FAST instead extracts the two 64-bit
// words from the register (little-endian x86-64) and feeds dt_hash_words();
// the resulting slot is identical to the scalar dt_hash_slot(vals) path.
template <int DICT>
QNDT_ALWAYS_INLINE void dict_write_vec(DictState& d, __m128i v, const uint8_t* vals) {
    if (DICT == DICT_NONE) { return; }
    if (DICT == DICT_FIFO) {
        uint32_t slot = d.wptr;
        d.wptr = (uint8_t)((slot + 1u) & 63u);
        _mm_store_si128(reinterpret_cast<__m128i*>(d.dict[slot]), v);
        d.valid[slot] = 1u;
    } else if (DICT == DICT_DIRECT_FAST) {
        const uint64_t w0 = (uint64_t)_mm_cvtsi128_si64(v);
        const uint64_t w1 = (uint64_t)_mm_cvtsi128_si64(_mm_srli_si128(v, 8));
        const uint32_t slot = (uint32_t)(dt_hash_words(w0, w1) & 63u);
        _mm_store_si128(reinterpret_cast<__m128i*>(d.dict[slot]), v);
        d.valid[slot] = 1u;
    } else {
        uint32_t slot = fnv_slot(vals);
        _mm_store_si128(reinterpret_cast<__m128i*>(d.dict[slot]), v);
        d.valid[slot] = 1u;
    }
    QNDT_TRACE_DICT(DICT, vals);
}
#endif

// Cold block paths (RAW/INDEX/DIFF2/RUN and errors).  Kept out of line so the
// photo-dominant DIFF4 path stays small enough for the instruction cache.  The
// cursor and left byte are passed by value and returned, so the hot loop does
// not need address-taken locals.
struct ColdResult {
    int err;
    const uint8_t* p;
    uint8_t left;
};

template <int U, int D, int P>
QNDT_NOINLINE ColdResult decode_other(DictState& d, const uint8_t* p, const uint8_t* end,
                                     uint8_t tag, uint8_t left, uint8_t* QNDT_RESTRICT out) {
    if (tag >= 0x40u) {
        if (tag >= 0x80u) return ColdResult{DEC_ERR_CORRUPT, p, left};
        const uint32_t slot = (uint32_t)(tag - 0x40u);
        if (!d.valid[slot]) return ColdResult{DEC_ERR_INDEX, p, left};
        std::memcpy(out, d.dict[slot], 16u);
        return ColdResult{DEC_OK, p, out[15]};
    }
    if (tag == 0x03u) {
        if ((size_t)(end - p) < 16u) return ColdResult{DEC_ERR_TRUNCATED, p, left};
        std::memcpy(out, p, 16u);
        p += 16u;
        dict_write<D>(d, out);
        return ColdResult{DEC_OK, p, out[15]};
    }
    if (tag == 0x01u) {
        if ((size_t)(end - p) < 4u) return ColdResult{DEC_ERR_TRUNCATED, p, left};
        left = Unpack<U>::diff2(p, left, out);
        p += 4u;
        dict_write<D>(d, out);
        return ColdResult{DEC_OK, p, left};
    }
    if (P == POLICY_2_4_5 && tag == DT_TAG_DIFF5) {
        if ((size_t)(end - p) < 10u) return ColdResult{DEC_ERR_TRUNCATED, p, left};
        left = Unpack<U>::diff5(p, left, out);
        p += 10u;
        dict_write<D>(d, out);
        return ColdResult{DEC_OK, p, left};
    }
    if (tag == 0x00u) {
        std::memset(out, left, 16u);
        return ColdResult{DEC_OK, p, left};
    }
    return ColdResult{DEC_ERR_CORRUPT, p, left};
}

// Boundary blocks: fewer than nine bytes remain, so only a tiny block can be
// valid.  Cursor, tag counter and left byte are returned by value so none of
// the hot-loop locals has its address taken.
struct EdgeResult {
    int err;
    const uint8_t* p;
    uint32_t tags;
    uint8_t left;
};

template <int U, int D, int P>
QNDT_NOINLINE EdgeResult decode_block_edge(DictState& d, const uint8_t* p, const uint8_t* end,
                                          uint32_t tags, uint8_t left, uint8_t* out) {
    if (p >= end) return EdgeResult{DEC_ERR_TRUNCATED, p, tags, left};
    const uint8_t tag = *p++;
    tags++;
    if (tag == 0x02u) {
        if ((size_t)(end - p) < 8u) return EdgeResult{DEC_ERR_TRUNCATED, p, tags, left};
        left = Unpack<U>::diff4(p, left, out);
        p += 8u;
        dict_write<D>(d, out);
        return EdgeResult{DEC_OK, p, tags, left};
    }
    ColdResult r = decode_other<U, D, P>(d, p, end, tag, left, out);
    return EdgeResult{r.err, r.p, tags, r.left};
}

template <int U, int D, int P>
QNDT_ALWAYS_INLINE int decode_block(DictState& d, const uint8_t*& p, const uint8_t* end,
                                   uint32_t& tags, uint8_t& left, uint8_t* QNDT_RESTRICT out) {
    if (__builtin_expect((size_t)(end - p) < 9u, 0)) {
        const EdgeResult r = decode_block_edge<U, D, P>(d, p, end, tags, left, out);
        p = r.p; tags = r.tags; left = r.left;
        return r.err;
    }
    const uint8_t tag = *p++;
    tags++;
    if (tag == 0x02u) {
        left = Unpack<U>::diff4(p, left, out);
        p += 8u;
        dict_write<D>(d, out);
        return DEC_OK;
    }
    if (tag == 0x00u) {
        std::memset(out, left, 16u);
        return DEC_OK;
    }
    if (tag == 0x01u) {
        if (__builtin_expect((size_t)(end - p) < 4u, 0)) return DEC_ERR_TRUNCATED;
        left = Unpack<U>::diff2(p, left, out);
        p += 4u;
        dict_write<D>(d, out);
        return DEC_OK;
    }
    if (tag == 0x03u) {
        if (__builtin_expect((size_t)(end - p) < 16u, 0)) return DEC_ERR_TRUNCATED;
        left = p[15];
        std::memcpy(out, p, 16u);
        p += 16u;
        dict_write<D>(d, out);
        return DEC_OK;
    }
    if (P == POLICY_2_4_5 && tag == DT_TAG_DIFF5) {
        if (__builtin_expect((size_t)(end - p) < 10u, 0)) return DEC_ERR_TRUNCATED;
        left = Unpack<U>::diff5(p, left, out);
        p += 10u;
        dict_write<D>(d, out);
        return DEC_OK;
    }
    if (tag >= 0x40u && tag < 0x80u) {
        const uint32_t slot = (uint32_t)(tag - 0x40u);
        if (!d.valid[slot]) return DEC_ERR_INDEX;
        left = d.dict[slot][15];
        std::memcpy(out, d.dict[slot], 16u);
        return DEC_OK;
    }
    return DEC_ERR_CORRUPT;
}
#if defined(__SSE2__)
// Edge block for the SIMD hot loop: under nine payload bytes remain, so only a
// tiny block can be valid.  Out of line (by-value struct return keeps the hot
// loop state in registers); delegates to the baseline edge/other handlers.
struct SimdBlockState {
    int err;
    const uint8_t* p;
    uint32_t tags;
    __m128i leftv;
};

template <int D, int P>
QNDT_NOINLINE SimdBlockState decode_block_edge_simd(DictState& d, const uint8_t* p, const uint8_t* end,
                                                   uint32_t tags, __m128i leftv, uint8_t* out) {
    const uint8_t left = (uint8_t)_mm_cvtsi128_si32(leftv);
    const EdgeResult r = decode_block_edge<UNPACK_SIMD, D, P>(d, p, end, tags, left, out);
    SimdBlockState s;
    s.err = r.err; s.p = r.p; s.tags = r.tags;
    s.leftv = Unpack<UNPACK_SIMD>::bcast(r.left);
    return s;
}

// Hot SIMD block handler: DIFF4, RUN, DIFF2, RAW, INDEX (and DIFF5 under policy
// {2,4,5}) are all inline; only the sub-9-byte edge and malformed/disabled tags
// leave the loop.  RUN is a vector store of the broadcast left state,
// RAW/INDEX are 16-byte load/store, DIFF2 uses the SSE2 residual transpose
// above and DIFF5 uses the lut10 pair table.  Dictionary writes take the result
// register.
template <int D, int P>
QNDT_ALWAYS_INLINE int decode_block_simd(DictState& d, const uint8_t*& p, const uint8_t* end,
                                        uint32_t& tags, __m128i& leftv, uint8_t* QNDT_RESTRICT out) {
    QNDT_TRACE_TAG(p);
    if (__builtin_expect((size_t)(end - p) < 9u, 0)) {
        QNDT_TRACE_OUT(out, 16u);
        const SimdBlockState s = decode_block_edge_simd<D, P>(d, p, end, tags, leftv, out);
        p = s.p; tags = s.tags; leftv = s.leftv;
        return s.err;
    }
    const uint8_t tag = *p++;
    tags++;
    QNDT_TRACE_OUT(out, 16u);
    if (tag == 0x02u) {
        const __m128i x = Unpack<UNPACK_SIMD>::diff4_block_vec(p, leftv);
        _mm_storeu_si128(reinterpret_cast<__m128i*>(out), x);
        leftv = Unpack<UNPACK_SIMD>::bcast_last(x);
        p += 8u;
        dict_write_vec<D>(d, x, out);
        return DEC_OK;
    }
    if (tag == 0x00u) {
        _mm_storeu_si128(reinterpret_cast<__m128i*>(out), leftv);
        return DEC_OK;
    }
    if (tag == 0x01u) {
        if (__builtin_expect((size_t)(end - p) < 4u, 0)) return DEC_ERR_TRUNCATED;
        const __m128i x = Unpack<UNPACK_SIMD>::diff2_block_vec(p, leftv);
        _mm_storeu_si128(reinterpret_cast<__m128i*>(out), x);
        leftv = Unpack<UNPACK_SIMD>::bcast_last(x);
        p += 4u;
        dict_write_vec<D>(d, x, out);
        return DEC_OK;
    }
    if (tag == 0x03u) {
        if (__builtin_expect((size_t)(end - p) < 16u, 0)) return DEC_ERR_TRUNCATED;
        const __m128i v = _mm_loadu_si128(reinterpret_cast<const __m128i*>(p));
        _mm_storeu_si128(reinterpret_cast<__m128i*>(out), v);
        leftv = Unpack<UNPACK_SIMD>::bcast_last(v);
        dict_write_vec<D>(d, v, p);
        p += 16u;
        return DEC_OK;
    }
    if (P == POLICY_2_4_5 && tag == DT_TAG_DIFF5) {
        if (__builtin_expect((size_t)(end - p) < 10u, 0)) return DEC_ERR_TRUNCATED;
        const __m128i x = Unpack<UNPACK_SIMD>::diff5_block_vec(p, leftv);
        _mm_storeu_si128(reinterpret_cast<__m128i*>(out), x);
        leftv = Unpack<UNPACK_SIMD>::bcast_last(x);
        p += 10u;
        dict_write_vec<D>(d, x, out);
        return DEC_OK;
    }
    if (tag >= 0x40u && tag < 0x80u) {
        const uint32_t slot = (uint32_t)(tag - 0x40u);
        if (!d.valid[slot]) return DEC_ERR_INDEX;
        const __m128i v = _mm_load_si128(reinterpret_cast<const __m128i*>(d.dict[slot]));
        _mm_storeu_si128(reinterpret_cast<__m128i*>(out), v);
        leftv = Unpack<UNPACK_SIMD>::bcast_last(v);
        return DEC_OK;
    }
    return DEC_ERR_CORRUPT;
}
#endif
QNDT_ALWAYS_INLINE int read_tail(const uint8_t*& p, const uint8_t* end, uint32_t len,
                                uint8_t& left, uint8_t* out) {
    if ((size_t)(end - p) < len) return DEC_ERR_TRUNCATED;
    std::memcpy(out, p, len);
    p += len;
    left = out[len - 1u];
    return DEC_OK;
}

QNDT_ALWAYS_INLINE void interleave_uv16(const uint8_t* u, const uint8_t* v, uint8_t* out) {
    QNDT_TRACE_OUT(out, 32u);
#if defined(__SSE2__)
    __m128i a = _mm_loadu_si128(reinterpret_cast<const __m128i*>(u));
    __m128i b = _mm_loadu_si128(reinterpret_cast<const __m128i*>(v));
    _mm_storeu_si128(reinterpret_cast<__m128i*>(out), _mm_unpacklo_epi8(a, b));
    _mm_storeu_si128(reinterpret_cast<__m128i*>(out + 16), _mm_unpackhi_epi8(a, b));
#else
    for (int i = 0; i < 16; ++i) { out[2 * i] = u[i]; out[2 * i + 1] = v[i]; }
#endif
}

#if defined(__SSE2__)
// Dedicated full-geometry SIMD loop for 4:2:0 (W%32==0, H even).  D is always a real dictionary mode: the loop visits each tag and each output block once.
template <bool NV12, int D, int P>
QNDT_ALWAYS_INLINE int decode_420_fast_simd(DictState& ds, const uint8_t*& p, const uint8_t* end,
                         uint32_t& tags, uint32_t W, uint32_t H,
                         uint8_t* yp, uint8_t* up, uint8_t* vp) {
    const uint32_t groups_x = W / 32u;
    const uint32_t group_rows = H / 2u;
    const uint32_t cw = (W + 1u) / 2u;
    int e = DEC_OK;
    for (uint32_t gy = 0; gy < group_rows; ++gy) {
        __m128i lY0 = _mm_setzero_si128();
        __m128i lY1 = lY0, lU = lY0, lV = lY0;
        uint8_t* row0 = yp + (size_t)(gy * 2u) * W;
        uint8_t* row1 = row0 + W;
        uint8_t* urow = NV12 ? (up + (size_t)gy * (size_t)cw * 2u)
                             : (up + (size_t)gy * cw);
        uint8_t* vrow = NV12 ? nullptr : (vp + (size_t)gy * cw);
        for (uint32_t gx = 0; gx < groups_x; ++gx) {
            const uint32_t x0 = gx * 32u;
            const uint32_t cx = gx * 16u;
            e = decode_block_simd<D, P>(ds, p, end, tags, lY0, row0 + x0); if (e != DEC_OK) return e;
            e = decode_block_simd<D, P>(ds, p, end, tags, lY0, row0 + x0 + 16u); if (e != DEC_OK) return e;
            e = decode_block_simd<D, P>(ds, p, end, tags, lY1, row1 + x0); if (e != DEC_OK) return e;
            e = decode_block_simd<D, P>(ds, p, end, tags, lY1, row1 + x0 + 16u); if (e != DEC_OK) return e;
            if (NV12) {
                alignas(16) uint8_t ub[16], vb[16];
                e = decode_block_simd<D, P>(ds, p, end, tags, lU, ub); if (e != DEC_OK) return e;
                e = decode_block_simd<D, P>(ds, p, end, tags, lV, vb); if (e != DEC_OK) return e;
                interleave_uv16(ub, vb, urow + (size_t)cx * 2u);
            } else {
                e = decode_block_simd<D, P>(ds, p, end, tags, lU, urow + cx); if (e != DEC_OK) return e;
                e = decode_block_simd<D, P>(ds, p, end, tags, lV, vrow + cx); if (e != DEC_OK) return e;
            }
        }
    }
    return DEC_OK;
}
#endif
template <bool NV12, int U, int D, int P>
int decode_420_impl(const uint8_t* src, size_t src_size, uint8_t* dst, size_t dst_size,
                    uint32_t W, uint32_t H) {
    const uint8_t* payload = nullptr;
    size_t psize = 0;
    int e = parse_header(src, src_size, 1u, 2u, D, P, W, H, &payload, &psize);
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
        // Dedicated loop: all blocks are full and every group has a lower row.
        const uint32_t groups_x = W / 32u;
        const uint32_t group_rows = H / 2u;
#if defined(__SSE2__)
        if (U == UNPACK_SIMD) {
            // Strict single pass: the dedicated loop always runs the requested
            // dictionary mode, including DICT_NONE, with no speculative pass,
            // no reset of p/tags/ds and no rewriting of output.
            e = decode_420_fast_simd<NV12, D, P>(ds, p, end, tags, W, H, yp, up, vp);
            if (e != DEC_OK) return e;
        } else
#endif
        {
            for (uint32_t gy = 0; gy < group_rows; ++gy) {
                uint8_t lY0 = 0, lY1 = 0, lU = 0, lV = 0;
                uint8_t* row0 = yp + (size_t)(gy * 2u) * W;
                uint8_t* row1 = row0 + W;
                uint8_t* urow = NV12 ? (up + (size_t)gy * (size_t)cw * 2u)
                                     : (up + (size_t)gy * cw);
                uint8_t* vrow = NV12 ? nullptr : (vp + (size_t)gy * cw);
                for (uint32_t gx = 0; gx < groups_x; ++gx) {
                    const uint32_t x0 = gx * 32u;
                    const uint32_t cx = gx * 16u;
                    e = decode_block<U, D, P>(ds, p, end, tags, lY0, row0 + x0); if (e != DEC_OK) return e;
                    e = decode_block<U, D, P>(ds, p, end, tags, lY0, row0 + x0 + 16u); if (e != DEC_OK) return e;
                    e = decode_block<U, D, P>(ds, p, end, tags, lY1, row1 + x0); if (e != DEC_OK) return e;
                    e = decode_block<U, D, P>(ds, p, end, tags, lY1, row1 + x0 + 16u); if (e != DEC_OK) return e;
                    if (NV12) {
                        alignas(16) uint8_t ub[16], vb[16];
                        e = decode_block<U, D, P>(ds, p, end, tags, lU, ub); if (e != DEC_OK) return e;
                        e = decode_block<U, D, P>(ds, p, end, tags, lV, vb); if (e != DEC_OK) return e;
                        interleave_uv16(ub, vb, urow + (size_t)cx * 2u);
                    } else {
                        e = decode_block<U, D, P>(ds, p, end, tags, lU, urow + cx); if (e != DEC_OK) return e;
                        e = decode_block<U, D, P>(ds, p, end, tags, lV, vrow + cx); if (e != DEC_OK) return e;
                    }
                }
            }
        }
    } else {
        // Generic geometry: arbitrary width/height, including tails and the last odd row.
        const uint32_t groups_x = (W + 31u) / 32u;
        const uint32_t group_rows = (H + 1u) / 2u;
        for (uint32_t gy = 0; gy < group_rows; ++gy) {
            uint8_t lY0 = 0, lY1 = 0, lU = 0, lV = 0;
            const uint32_t y0 = gy * 2u;
            const bool lower = (y0 + 1u < H);
            uint8_t* row0 = yp + (size_t)y0 * W;
            uint8_t* row1 = lower ? (yp + (size_t)(y0 + 1u) * W) : nullptr;
            uint8_t* urow = NV12 ? (up + (size_t)gy * (size_t)cw * 2u)
                                 : (up + (size_t)gy * cw);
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
                    e = decode_block<U, D, P>(ds, p, end, tags, lY0, vals); if (e != DEC_OK) return e;
                    std::memcpy(row0 + x0, vals, 16u);
                } else if (l0 != 0u) {
                    e = read_tail(p, end, l0, lY0, vals); if (e != DEC_OK) return e;
                    std::memcpy(row0 + x0, vals, l0);
                }
                if (l1 == 16u) {
                    e = decode_block<U, D, P>(ds, p, end, tags, lY0, vals); if (e != DEC_OK) return e;
                    std::memcpy(row0 + x1, vals, 16u);
                } else if (l1 != 0u) {
                    e = read_tail(p, end, l1, lY0, vals); if (e != DEC_OK) return e;
                    std::memcpy(row0 + x1, vals, l1);
                }
                if (lower) {
                    if (l0 == 16u) {
                        e = decode_block<U, D, P>(ds, p, end, tags, lY1, vals); if (e != DEC_OK) return e;
                        std::memcpy(row1 + x0, vals, 16u);
                    } else if (l0 != 0u) {
                        e = read_tail(p, end, l0, lY1, vals); if (e != DEC_OK) return e;
                        std::memcpy(row1 + x0, vals, l0);
                    }
                    if (l1 == 16u) {
                        e = decode_block<U, D, P>(ds, p, end, tags, lY1, vals); if (e != DEC_OK) return e;
                        std::memcpy(row1 + x1, vals, 16u);
                    } else if (l1 != 0u) {
                        e = read_tail(p, end, l1, lY1, vals); if (e != DEC_OK) return e;
                        std::memcpy(row1 + x1, vals, l1);
                    }
                }
                if (lc != 0u) {
                    uint8_t ub[16], vb[16];
                    if (lc == 16u) {
                        e = decode_block<U, D, P>(ds, p, end, tags, lU, ub); if (e != DEC_OK) return e;
                        e = decode_block<U, D, P>(ds, p, end, tags, lV, vb); if (e != DEC_OK) return e;
                    } else {
                        e = read_tail(p, end, lc, lU, ub); if (e != DEC_OK) return e;
                        e = read_tail(p, end, lc, lV, vb); if (e != DEC_OK) return e;
                    }
                    if (NV12) {
                        uint8_t* o = urow + (size_t)cx * 2u;
                        for (uint32_t i = 0; i < lc; ++i) {
                            o[2u * i + 0u] = ub[i];
                            o[2u * i + 1u] = vb[i];
                        }
                    } else {
                        std::memcpy(urow + cx, ub, lc);
                        std::memcpy(vrow + cx, vb, lc);
                    }
                }
            }
        }
    }
    if (p != end) return DEC_ERR_TRAILING;
    if (tags != read_u32(src + 24u)) return DEC_ERR_CORRUPT;
    return DEC_OK;
}
template <int U, int D, int P>
int dispatch_i420(const uint8_t* s, size_t n, uint8_t* d, size_t dn, uint32_t w, uint32_t h) {
    return decode_420_impl<false, U, D, P>(s, n, d, dn, w, h);
}
template <int U, int D, int P>
int dispatch_nv12(const uint8_t* s, size_t n, uint8_t* d, size_t dn, uint32_t w, uint32_t h) {
    return decode_420_impl<true, U, D, P>(s, n, d, dn, w, h);
}

// Policy dispatch: {2,4} keeps the dict-opt baseline flags/tag set; {2,4,5}
// requires flag bit 10 and accepts DIFF5 (tag 0x07, 10 B payload).
#define QNDT_DECODE_CASE(FN, UK, DK) \
    if (dict == DK && unpack == UK) { \
        if (policy == POLICY_2_4) return detail::dispatch_##FN<UK, DK, POLICY_2_4>(src, src_size, dst, dst_size, W, H); \
        if (policy == POLICY_2_4_5) return detail::dispatch_##FN<UK, DK, POLICY_2_4_5>(src, src_size, dst, dst_size, W, H); \
        return DEC_ERR_UNSUPPORTED; \
    }

} // namespace detail

// Fixed 4:2:0 subset: NV12 and I420 only (no RGB24/RGBA, alpha=0, single
// Slice, LEFT prediction, 16-sample blocks, 32 B header).
inline int decode_i420(const uint8_t* src, size_t src_size, uint8_t* dst, size_t dst_size,
                       uint32_t W, uint32_t H, int unpack, int dict, int policy = POLICY_2_4) {
    QNDT_DECODE_CASE(i420, UNPACK_SCALAR, DICT_NONE);
    QNDT_DECODE_CASE(i420, UNPACK_SWAR, DICT_NONE);
    QNDT_DECODE_CASE(i420, UNPACK_SIMD, DICT_NONE);
    QNDT_DECODE_CASE(i420, UNPACK_SCALAR, DICT_DIRECT);
    QNDT_DECODE_CASE(i420, UNPACK_SWAR, DICT_DIRECT);
    QNDT_DECODE_CASE(i420, UNPACK_SIMD, DICT_DIRECT);
    QNDT_DECODE_CASE(i420, UNPACK_SCALAR, DICT_FIFO);
    QNDT_DECODE_CASE(i420, UNPACK_SWAR, DICT_FIFO);
    QNDT_DECODE_CASE(i420, UNPACK_SIMD, DICT_FIFO);
    QNDT_DECODE_CASE(i420, UNPACK_SCALAR, DICT_DIRECT_FAST);
    QNDT_DECODE_CASE(i420, UNPACK_SWAR, DICT_DIRECT_FAST);
    QNDT_DECODE_CASE(i420, UNPACK_SIMD, DICT_DIRECT_FAST);
    return DEC_ERR_UNSUPPORTED;
}

inline int decode_nv12(const uint8_t* src, size_t src_size, uint8_t* dst, size_t dst_size,
                       uint32_t W, uint32_t H, int unpack, int dict, int policy = POLICY_2_4) {
    QNDT_DECODE_CASE(nv12, UNPACK_SCALAR, DICT_NONE);
    QNDT_DECODE_CASE(nv12, UNPACK_SWAR, DICT_NONE);
    QNDT_DECODE_CASE(nv12, UNPACK_SIMD, DICT_NONE);
    QNDT_DECODE_CASE(nv12, UNPACK_SCALAR, DICT_DIRECT);
    QNDT_DECODE_CASE(nv12, UNPACK_SWAR, DICT_DIRECT);
    QNDT_DECODE_CASE(nv12, UNPACK_SIMD, DICT_DIRECT);
    QNDT_DECODE_CASE(nv12, UNPACK_SCALAR, DICT_FIFO);
    QNDT_DECODE_CASE(nv12, UNPACK_SWAR, DICT_FIFO);
    QNDT_DECODE_CASE(nv12, UNPACK_SIMD, DICT_FIFO);
    QNDT_DECODE_CASE(nv12, UNPACK_SCALAR, DICT_DIRECT_FAST);
    QNDT_DECODE_CASE(nv12, UNPACK_SWAR, DICT_DIRECT_FAST);
    QNDT_DECODE_CASE(nv12, UNPACK_SIMD, DICT_DIRECT_FAST);
    return DEC_ERR_UNSUPPORTED;
}

#undef QNDT_DECODE_CASE

} // namespace qndt

#endif // QN_DT_DECODE_HPP
