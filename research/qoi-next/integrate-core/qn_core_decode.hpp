// QOI Next canonical core decoder (draft v1): no dictionary, alpha=0,
// RGB24 / I420 / NV12, arbitrary width and height, single slice.
//
// Merged from isa-opt/qn_isa_decode.hpp (opt_avx2: constexpr LUT, per-group tag
// counting, pshufb broadcast, optional non-temporal stores) and
// geometry/qn_geom_decode.hpp (generalized 4:2:0 SIMD path for arbitrary W/H:
// interior 32-column groups, final-strip tail groups and the odd last row).
// The header is the canonical 32-byte QNXC v1 header in qn_canonical.hpp;
// the tier mask comes from the flags word and determines the legal tag set.
// Legacy QNXT headers are rejected with DEC_ERR_LEGACY, legacy flags values
// and every other non-canonical flags word with DEC_ERR_FORMAT.
//
// Tags: RUN 0x00, DIFF2 0x01, DIFF4 0x02, RAW 0x03, DIFF3 0x06, DIFF5 0x07,
// DIFF6 0x08.  An enabled b-bit tier carries ceil(16*b/8) = 2*b payload bytes,
// 16 two's-complement residuals packed LSB-first, one per sample bit offset
// i*b.  Tags of disabled tiers and dictionary/index tags are rejected.
//
// Compile-time knobs: QN_LEAN_NO_SIMD (scalar only), QN_ISA_CONST_TABLES=0,
// QN_ISA_DISPATCH=0/1/2, QN_ISA_NT=1 (+ QN_ISA_NT_MIN_BYTES),
// QN_ISA_NO_PSHUFB, QN_CORE_FORCE_GENERAL=1 (parity build: route even
// W%32==0/H-even frames through the generalized SIMD path).
#ifndef QN_CORE_DECODE_HPP
#define QN_CORE_DECODE_HPP

#include <cstddef>
#include <cstdint>
#include <cstring>

#include "qn_canonical.hpp"

#if defined(__SSE2__) && !defined(QN_LEAN_NO_SIMD)
#include <emmintrin.h>
#define QNL_HAVE_SSE2 1
#else
#define QNL_HAVE_SSE2 0
#endif

// ISA optimization switches for the isa-opt workflow.  With no extra flags
// this header behaves exactly like lean-hot/qn_lean_decode.hpp except for the
// constexpr lookup tables (QN_ISA_CONST_TABLES, default on) and the optional
// SSSE3/AVX2 code paths selected automatically by the compiler flags.
#ifndef QN_ISA_CONST_TABLES
#define QN_ISA_CONST_TABLES 1
#endif
#ifndef QN_ISA_DISPATCH
#define QN_ISA_DISPATCH 0
#endif
// Non-temporal (streaming) stores for large aligned 4:2:0 output frames.  They
// avoid the read-for-ownership cache-line fill and keep the 13.8 MiB 4K output
// from evicting the 6 MiB input stream from the shared L2/L3.  Only applied to
// final frame stores on the 16-byte-aligned full-geometry 4:2:0 SIMD path when
// the frame is at least QN_ISA_NT_MIN_BYTES bytes; NV12 U/V blocks are decoded
// into 16-byte stack blocks first and interleaved straight to the frame with
// stream stores.  0 disables the feature.
#ifndef QN_ISA_NT
#define QN_ISA_NT 0
#endif
#ifndef QN_ISA_NT_MIN_BYTES
#define QN_ISA_NT_MIN_BYTES (8u << 20)
#endif
#if QNL_HAVE_SSE2 && defined(__SSSE3__) && !defined(QN_ISA_NO_PSHUFB)
#include <tmmintrin.h>
#define QNL_HAVE_SSSE3 1
#else
#define QNL_HAVE_SSSE3 0
#endif

// Parity knob: route even W%32==0/H-even frames through the generalized
// arbitrary-geometry SIMD path (parity/verification builds only).
#ifndef QN_CORE_FORCE_GENERAL
#define QN_CORE_FORCE_GENERAL 0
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

namespace qncore {

using namespace qncanon;

enum UnpackKind { UNPACK_SCALAR = 0, UNPACK_SIMD = 1 };
inline const char* unpack_name(int u) { return u == UNPACK_SCALAR ? "scalar" : (u == UNPACK_SIMD ? "simd" : "unknown"); }

// Small lookup tables, sized by the policy mask.  The original lean-hot code
// used a function-local static with a dynamic constructor, which made every
// expand2/expand5/expand6 call site load and test a __cxa_guard variable and
// branch around the initializer.  Here the tables are built at compile time
// (C++14 constexpr) into a namespace-scope read-only object, so the expanders
// only issue the table loads.  QN_ISA_CONST_TABLES=0 restores the old shape.
template <int MASK>
struct LeanTables {
    uint32_t lut2[256];
    uint16_t lut10[(MASK & 0x08) ? 1024 : 1];
    uint16_t lut12[(MASK & 0x10) ? 4096 : 1];
};
template <int MASK>
constexpr LeanTables<MASK> build_lean_tables() {
    LeanTables<MASK> t{};
    for (uint32_t x = 0; x < 256u; ++x) {
        uint32_t r = 0;
        for (int i = 0; i < 4; ++i) {
            const uint32_t v = (x >> (2 * i)) & 3u;
            const int s = (v >= 2u) ? (int)v - 4 : (int)v;
            r |= (uint32_t)(uint8_t)(int8_t)s << (8 * i);
        }
        t.lut2[x] = r;
    }
    for (uint32_t x = 0; x < ((MASK & 0x08) ? 1024u : 1u); ++x) {
        const uint32_t a = x & 31u, b = (x >> 5) & 31u;
        const int sa = (a >= 16u) ? (int)a - 32 : (int)a;
        const int sb = (b >= 16u) ? (int)b - 32 : (int)b;
        t.lut10[x] = (uint16_t)((uint32_t)(uint8_t)(int8_t)sa | ((uint32_t)(uint8_t)(int8_t)sb << 8));
    }
    for (uint32_t x = 0; x < ((MASK & 0x10) ? 4096u : 1u); ++x) {
        const uint32_t a = x & 63u, b = (x >> 6) & 63u;
        const int sa = (a >= 32u) ? (int)a - 64 : (int)a;
        const int sb = (b >= 32u) ? (int)b - 64 : (int)b;
        t.lut12[x] = (uint16_t)((uint32_t)(uint8_t)(int8_t)sa | ((uint32_t)(uint8_t)(int8_t)sb << 8));
    }
    return t;
}
#if QN_ISA_CONST_TABLES
template <int MASK>
static constexpr LeanTables<MASK> kLeanTables = build_lean_tables<MASK>();
template <int MASK>
inline const LeanTables<MASK>& lean_tables() {
    return kLeanTables<MASK>;
}
#else
template <int MASK>
inline const LeanTables<MASK>& lean_tables() {
    static const LeanTables<MASK> t = build_lean_tables<MASK>();
    return t;
}
#endif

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

QNL_ALWAYS_INLINE __m128i bcast(uint8_t v) {
#if QNL_HAVE_SSSE3
    // pshufb broadcasts byte 0; one instruction instead of a 3-4 instruction
    // SSE2 broadcast chain (only used on cold/short-tail paths).
    return _mm_shuffle_epi8(_mm_cvtsi32_si128((int)v), _mm_setzero_si128());
#else
    return _mm_set1_epi8((char)v);
#endif
}
QNL_ALWAYS_INLINE __m128i bcast_last(__m128i x) {
#if QNL_HAVE_SSSE3
    // The block-to-block left state is a loop-carried dependency: broadcast
    // byte 15 with a single pshufb instead of the four-step SSE2 chain
    // (psrldq + punpcklbw + punpcklwd + pshufd), removing three instructions
    // from every DIFF2/DIFF4/DIFF5/RAW block and shortening the critical path.
    return _mm_shuffle_epi8(x, _mm_set1_epi8(15));
#else
    __m128i t = _mm_srli_si128(x, 15);
    t = _mm_unpacklo_epi8(t, t);
    t = _mm_unpacklo_epi16(t, t);
    return _mm_shuffle_epi32(t, 0);
#endif
}
// 16-byte block store: regular unaligned store, or non-temporal stream store
// when the caller proved the output pointer is 16-byte aligned and the frame is
// large (4K real frames).  The NT path always ends with _mm_sfence() in the
// caller before the decode returns.
template <bool NT>
QNL_ALWAYS_INLINE void store_block(uint8_t* out, __m128i x) {
#if QN_ISA_NT
    if (NT) _mm_stream_si128(reinterpret_cast<__m128i*>(out), x);
    else _mm_storeu_si128(reinterpret_cast<__m128i*>(out), x);
#else
    (void)NT;
    _mm_storeu_si128(reinterpret_cast<__m128i*>(out), x);
#endif
}
// Inclusive byte prefix sum of 16 signed residuals, add left, store, return
// the broadcast of the last output byte for the next block.
template <bool NT = false>
QNL_ALWAYS_INLINE __m128i finish(__m128i x, __m128i leftv, uint8_t* out) {
    x = _mm_add_epi8(x, _mm_slli_si128(x, 1));
    x = _mm_add_epi8(x, _mm_slli_si128(x, 2));
    x = _mm_add_epi8(x, _mm_slli_si128(x, 4));
    x = _mm_add_epi8(x, _mm_slli_si128(x, 8));
    x = _mm_add_epi8(x, leftv);
    store_block<NT>(out, x);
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
// Tag counting is done by the caller per group (4:2:0: six full blocks,
// RGB24: three full blocks per 16-pixel group).  Every non-erroring walk of a
// fixed geometry reads exactly expected_full_tags(layout, W, H) tags, so adding
// a constant per group is equivalent to tags++ per block while removing a
// memory load/add/store from every block's hot path.  The final check
// (p != end, then tags != header total_tags) keeps the exact error precedence
// and code of the reference decoder.
template <int MASK, bool GUARD = true, bool NT = false>
QNL_ALWAYS_INLINE int decode_block_simd(const uint8_t*& p, const uint8_t* end, uint32_t& tags,
                                        __m128i& leftv, uint8_t* QNL_RESTRICT out) {
    if (GUARD) {
        if (__builtin_expect((size_t)(end - p) < 17u, 0)) {
            uint8_t left = (uint8_t)_mm_cvtsi128_si32(leftv);
            uint32_t edge_tags = 0u;
            const int e = decode_block_edge_scalar<MASK>(p, end, edge_tags, left, out);
            leftv = simd::bcast(left);
            return e;
        }
    }
    const uint8_t tag = *p++;
#if QN_ISA_DISPATCH == 2
    switch (tag) {
    case TAG_DIFF4:
        leftv = simd::finish<NT>(simd::expand4(p), leftv, out); p += 8u;
        return DEC_OK;
    case TAG_RUN:
        simd::store_block<NT>(out, leftv);
        return DEC_OK;
    case TAG_DIFF2:
        if (InlineTier<MASK, 2>::value) {
            leftv = simd::finish<NT>(simd::expand2<MASK>(p), leftv, out); p += 4u;
            return DEC_OK;
        }
        break;
    case TAG_RAW: {
        const __m128i v = _mm_loadu_si128(reinterpret_cast<const __m128i*>(p));
        simd::store_block<NT>(out, v);
        leftv = simd::bcast_last(v);
        p += 16u;
        return DEC_OK;
    }
    case TAG_DIFF5:
        if (InlineTier<MASK, 5>::value) {
            leftv = simd::finish<NT>(simd::expand5<MASK>(p), leftv, out); p += 10u;
            return DEC_OK;
        }
        break;
    default:
        break;
    }
    if (InlineTier<MASK, 3>::value && tag == TAG_DIFF3) {
        leftv = simd::finish<NT>(simd::expand3<MASK>(p), leftv, out); p += 6u;
        return DEC_OK;
    }
    if (InlineTier<MASK, 6>::value && tag == TAG_DIFF6) {
        leftv = simd::finish<NT>(simd::expand6<MASK>(p), leftv, out); p += 12u;
        return DEC_OK;
    }
#else
#if QN_ISA_DISPATCH == 1
    if (__builtin_expect(tag == TAG_DIFF4, 1)) {
        leftv = simd::finish<NT>(simd::expand4(p), leftv, out); p += 8u;
        return DEC_OK;
    }
    if (InlineTier<MASK, 2>::value && tag == TAG_DIFF2) {
        leftv = simd::finish<NT>(simd::expand2<MASK>(p), leftv, out); p += 4u;
        return DEC_OK;
    }
    if (tag == TAG_RUN) {
        simd::store_block<NT>(out, leftv);
        return DEC_OK;
    }
    if (tag == TAG_RAW) {
        const __m128i v = _mm_loadu_si128(reinterpret_cast<const __m128i*>(p));
        simd::store_block<NT>(out, v);
        leftv = simd::bcast_last(v);
        p += 16u;
        return DEC_OK;
    }
    if (InlineTier<MASK, 5>::value && tag == TAG_DIFF5) {
        leftv = simd::finish<NT>(simd::expand5<MASK>(p), leftv, out); p += 10u;
        return DEC_OK;
    }
#else
    if (__builtin_expect(tag == TAG_DIFF4, 1)) {
        leftv = simd::finish<NT>(simd::expand4(p), leftv, out); p += 8u;
        return DEC_OK;
    }
    if (tag == TAG_RUN) {
        // leftv is already a broadcast of the current left sample, so a RUN
        // block (16 copies of left) is one vector store; leftv stays as is.
        simd::store_block<NT>(out, leftv);
        return DEC_OK;
    }
    if (InlineTier<MASK, 2>::value && tag == TAG_DIFF2) {
        leftv = simd::finish<NT>(simd::expand2<MASK>(p), leftv, out); p += 4u;
        return DEC_OK;
    }
    if (tag == TAG_RAW) {
        // end - p >= 16 was established above (17 bytes before the tag).
        const __m128i v = _mm_loadu_si128(reinterpret_cast<const __m128i*>(p));
        simd::store_block<NT>(out, v);
        leftv = simd::bcast_last(v);
        p += 16u;
        return DEC_OK;
    }
    if (InlineTier<MASK, 5>::value && tag == TAG_DIFF5) {
        leftv = simd::finish<NT>(simd::expand5<MASK>(p), leftv, out); p += 10u;
        return DEC_OK;
    }
#endif
    if (InlineTier<MASK, 3>::value && tag == TAG_DIFF3) {
        leftv = simd::finish<NT>(simd::expand3<MASK>(p), leftv, out); p += 6u;
        return DEC_OK;
    }
    if (InlineTier<MASK, 6>::value && tag == TAG_DIFF6) {
        leftv = simd::finish<NT>(simd::expand6<MASK>(p), leftv, out); p += 12u;
        return DEC_OK;
    }
#endif
    const uint8_t left = (uint8_t)_mm_cvtsi128_si32(leftv);
    ColdResult r = decode_noninline_simd<MASK>(p, end, tag, left, out);
    p = r.p;
    leftv = simd::bcast(r.left);
    return r.err;
}
#endif

// Canonical header validation + per-layout / per-tier-mask binding.  The
// canonical header is parsed by qncanon::parse_header; the decoder template is
// only reachable for its own tier mask, its own base layout and alpha=0.
template <int MASK>
inline int parse_header(const uint8_t* src, size_t n, int layout, uint32_t* W, uint32_t* H,
                        const uint8_t** payload, size_t* payload_size) {
    Header h;
    int e = qncanon::parse_header(src, n, &h);
    if (e != DEC_OK) return e;
    if ((int)h.layout != layout) return DEC_ERR_FORMAT;
    if (h.alpha != 0u) return DEC_ERR_UNSUPPORTED;
    if ((int)h.tier_mask != MASK) return DEC_ERR_FORMAT;
    *W = h.width;
    *H = h.height;
    *payload = src + kHeaderBytes;
    *payload_size = n - (size_t)kHeaderBytes;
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

template <bool NT = false>
QNL_ALWAYS_INLINE void interleave_uv16(const uint8_t* u, const uint8_t* v, uint8_t* out) {
#if QNL_HAVE_SSE2
    __m128i a = _mm_loadu_si128(reinterpret_cast<const __m128i*>(u));
    __m128i b = _mm_loadu_si128(reinterpret_cast<const __m128i*>(v));
    simd::store_block<NT>(out, _mm_unpacklo_epi8(a, b));
    simd::store_block<NT>(out + 16, _mm_unpackhi_epi8(a, b));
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
template <bool NV12, int MASK, bool GUARANTEED, bool NT = false>
QNL_ALWAYS_INLINE int decode_group_simd(const uint8_t*& p, const uint8_t* end, uint32_t& tags,
                                        uint32_t gx, uint8_t* row0, uint8_t* row1,
                                        uint8_t* urow, uint8_t* vrow,
                                        __m128i& lY0, __m128i& lY1, __m128i& lU, __m128i& lV) {
    const uint32_t x0 = gx * 32u;
    const uint32_t cx = gx * 16u;
    int e;
    e = decode_block_simd<MASK, !GUARANTEED, NT>(p, end, tags, lY0, row0 + x0); if (e != DEC_OK) return e;
    e = decode_block_simd<MASK, !GUARANTEED, NT>(p, end, tags, lY0, row0 + x0 + 16u); if (e != DEC_OK) return e;
    e = decode_block_simd<MASK, !GUARANTEED, NT>(p, end, tags, lY1, row1 + x0); if (e != DEC_OK) return e;
    e = decode_block_simd<MASK, !GUARANTEED, NT>(p, end, tags, lY1, row1 + x0 + 16u); if (e != DEC_OK) return e;
    if (NV12) {
        // U/V land in 16-byte stack blocks first (normal stores) and the
        // interleaved 32 bytes go straight to the frame (stream stores if NT).
        alignas(16) uint8_t ub[16], vb[16];
        e = decode_block_simd<MASK, !GUARANTEED, false>(p, end, tags, lU, ub); if (e != DEC_OK) return e;
        e = decode_block_simd<MASK, !GUARANTEED, false>(p, end, tags, lV, vb); if (e != DEC_OK) return e;
        interleave_uv16<NT>(ub, vb, urow + (size_t)cx * 2u);
    } else {
        e = decode_block_simd<MASK, !GUARANTEED, NT>(p, end, tags, lU, urow + cx); if (e != DEC_OK) return e;
        e = decode_block_simd<MASK, !GUARANTEED, NT>(p, end, tags, lV, vrow + cx); if (e != DEC_OK) return e;
    }
    return DEC_OK;
}
#endif

#if QNL_HAVE_SSE2
// Final single row (H odd): two full Y blocks on row0 followed by the U/V
// pair.  At most 4 x 17 = 68 payload bytes are consumed; the caller adds
// tags += 4 after a successful group.
template <bool NV12, int MASK, bool GUARANTEED, bool NT = false>
QNL_ALWAYS_INLINE int decode_group_row0_simd(const uint8_t*& p, const uint8_t* end, uint32_t& tags,
                                             uint32_t gx, uint8_t* row0,
                                             uint8_t* urow, uint8_t* vrow,
                                             __m128i& lY0, __m128i& lU, __m128i& lV) {
    const uint32_t x0 = gx * 32u;
    const uint32_t cx = gx * 16u;
    int e;
    (void)tags;
    e = decode_block_simd<MASK, !GUARANTEED, NT>(p, end, tags, lY0, row0 + x0); if (e != DEC_OK) return e;
    e = decode_block_simd<MASK, !GUARANTEED, NT>(p, end, tags, lY0, row0 + x0 + 16u); if (e != DEC_OK) return e;
    if (NV12) {
        alignas(16) uint8_t ub[16], vb[16];
        e = decode_block_simd<MASK, !GUARANTEED, false>(p, end, tags, lU, ub); if (e != DEC_OK) return e;
        e = decode_block_simd<MASK, !GUARANTEED, false>(p, end, tags, lV, vb); if (e != DEC_OK) return e;
        interleave_uv16<NT>(ub, vb, urow + (size_t)cx * 2u);
    } else {
        e = decode_block_simd<MASK, !GUARANTEED, NT>(p, end, tags, lU, urow + cx); if (e != DEC_OK) return e;
        e = decode_block_simd<MASK, !GUARANTEED, NT>(p, end, tags, lV, vrow + cx); if (e != DEC_OK) return e;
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
// registers as the full-group loop; no output byte is ever read back.  Tags
// are counted per group like the other 4:2:0 loops of this decoder: one per
// full block, none for short raw tails.
template <bool NV12, int MASK, bool GUARANTEED, bool NT = false>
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
        e = decode_block_simd<MASK, !GUARANTEED, NT>(p, end, tags, lY0, row0 + x0); if (e != DEC_OK) return e;
    } else if (l0 != 0u) {
        uint8_t left = (uint8_t)_mm_cvtsi128_si32(lY0);
        e = read_tail(p, end, l0, left, buf); if (e != DEC_OK) return e;
        std::memcpy(row0 + x0, buf, l0);
        lY0 = simd::bcast(left);
    }
    if (l1 == 16u) {
        e = decode_block_simd<MASK, !GUARANTEED, NT>(p, end, tags, lY0, row0 + x1); if (e != DEC_OK) return e;
    } else if (l1 != 0u) {
        uint8_t left = (uint8_t)_mm_cvtsi128_si32(lY0);
        e = read_tail(p, end, l1, left, buf); if (e != DEC_OK) return e;
        std::memcpy(row0 + x1, buf, l1);
        lY0 = simd::bcast(left);
    }
    if (lower) {
        if (l0 == 16u) {
            e = decode_block_simd<MASK, !GUARANTEED, NT>(p, end, tags, lY1, row1 + x0); if (e != DEC_OK) return e;
        } else if (l0 != 0u) {
            uint8_t left = (uint8_t)_mm_cvtsi128_si32(lY1);
            e = read_tail(p, end, l0, left, buf); if (e != DEC_OK) return e;
            std::memcpy(row1 + x0, buf, l0);
            lY1 = simd::bcast(left);
        }
        if (l1 == 16u) {
            e = decode_block_simd<MASK, !GUARANTEED, NT>(p, end, tags, lY1, row1 + x1); if (e != DEC_OK) return e;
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
            e = decode_block_simd<MASK, !GUARANTEED, false>(p, end, tags, lU, ub); if (e != DEC_OK) return e;
            e = decode_block_simd<MASK, !GUARANTEED, false>(p, end, tags, lV, vb); if (e != DEC_OK) return e;
            interleave_uv16<NT>(ub, vb, urow + (size_t)cx * 2u);
        } else {
            e = decode_block_simd<MASK, !GUARANTEED, NT>(p, end, tags, lU, urow + cx); if (e != DEC_OK) return e;
            e = decode_block_simd<MASK, !GUARANTEED, NT>(p, end, tags, lV, vrow + cx); if (e != DEC_OK) return e;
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
    const uint32_t full_y = ((l0 == 16u) ? 1u : 0u) + ((l1 == 16u) ? 1u : 0u);
    const uint32_t full_c = (lc == 16u) ? 2u : 0u;
    tags += (lower ? 2u : 1u) * full_y + full_c;
    return DEC_OK;
}

// Generalized 4:2:0 SIMD path for arbitrary W/H.  Interior 32-column groups
// run the same six-block inline handler as the original even loop; the final
// strip when W%32 != 0 and the final single row when H is odd use the checked
// tail helpers above.  NT is only enabled by the caller for W%32==0 frames
// (then has_tail_group is false and every block store is 16-byte aligned).
template <bool NV12, int MASK, bool NT>
int decode_420_general_simd(const uint8_t*& p, const uint8_t* end, uint32_t& tags,
                            uint8_t* yp, uint8_t* up, uint8_t* vp,
                            uint32_t W, uint32_t H, uint32_t cw) {
    const uint32_t full_gx = W / 32u;
    const bool has_tail_group = (W % 32u) != 0u;
    const uint32_t pair_rows = H / 2u;
    int e;
    for (uint32_t gy = 0; gy < pair_rows; ++gy) {
        __m128i lY0 = _mm_setzero_si128();
        __m128i lY1 = lY0, lU = lY0, lV = lY0;
        uint8_t* row0 = yp + (size_t)(gy * 2u) * W;
        uint8_t* row1 = row0 + W;
        uint8_t* urow = NV12 ? (up + (size_t)gy * (size_t)cw * 2u) : (up + (size_t)gy * cw);
        uint8_t* vrow = NV12 ? nullptr : (vp + (size_t)gy * cw);
        for (uint32_t gx = 0; gx < full_gx; ++gx) {
            if (__builtin_expect((size_t)(end - p) >= 102u, 1)) {
                e = decode_group_simd<NV12, MASK, true, NT>(p, end, tags, gx, row0, row1, urow, vrow, lY0, lY1, lU, lV);
            } else {
                e = decode_group_simd<NV12, MASK, false, NT>(p, end, tags, gx, row0, row1, urow, vrow, lY0, lY1, lU, lV);
            }
            if (e != DEC_OK) return e;
            tags += 6u;  // six full blocks decoded; tags are counted per group
        }
        if (has_tail_group) {
            const uint32_t gx = full_gx;
            const size_t guard = tail_group_guard_bytes(W, cw, gx, true);
            if (__builtin_expect((size_t)(end - p) >= guard, 1)) {
                e = decode_tail_group_simd<NV12, MASK, true, NT>(p, end, tags, gx, W, cw, row0, row1, true, urow, vrow, lY0, lY1, lU, lV);
            } else {
                e = decode_tail_group_simd<NV12, MASK, false, NT>(p, end, tags, gx, W, cw, row0, row1, true, urow, vrow, lY0, lY1, lU, lV);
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
                e = decode_group_row0_simd<NV12, MASK, true, NT>(p, end, tags, gx, row0, urow, vrow, lY0, lU, lV);
            } else {
                e = decode_group_row0_simd<NV12, MASK, false, NT>(p, end, tags, gx, row0, urow, vrow, lY0, lU, lV);
            }
            if (e != DEC_OK) return e;
            tags += 4u;  // two Y blocks + U + V on the last single row
        }
        if (has_tail_group) {
            const uint32_t gx = full_gx;
            const size_t guard = tail_group_guard_bytes(W, cw, gx, false);
            if (__builtin_expect((size_t)(end - p) >= guard, 1)) {
                e = decode_tail_group_simd<NV12, MASK, true, NT>(p, end, tags, gx, W, cw, row0, nullptr, false, urow, vrow, lY0, lY1, lU, lV);
            } else {
                e = decode_tail_group_simd<NV12, MASK, false, NT>(p, end, tags, gx, W, cw, row0, nullptr, false, urow, vrow, lY0, lY1, lU, lV);
            }
            if (e != DEC_OK) return e;
        }
    }
    return DEC_OK;
}
#endif

template <int MASK>
int decode_rgb24_impl(const uint8_t* src, size_t src_size, uint8_t* dst, size_t dst_size, int unpack) {
    uint32_t W = 0u, H = 0u;
    const uint8_t* payload = nullptr;
    size_t psize = 0;
    int e = parse_header<MASK>(src, src_size, LAYOUT_RGB24, &W, &H, &payload, &psize);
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
                tags += 3u;  // three full blocks decoded; tags are counted per group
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
int decode_420_impl(const uint8_t* src, size_t src_size, uint8_t* dst, size_t dst_size, int unpack) {
    uint32_t W = 0u, H = 0u;
    const uint8_t* payload = nullptr;
    size_t psize = 0;
    int e = parse_header<MASK>(src, src_size, NV12 ? LAYOUT_NV12 : LAYOUT_I420, &W, &H, &payload, &psize);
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
    // frames.  Every other geometry uses the generalized SIMD path below;
    // QN_CORE_FORCE_GENERAL=1 routes even frames through it as well (parity).
    const bool use_general_simd = (unpack == UNPACK_SIMD) &&
        ((QN_CORE_FORCE_GENERAL != 0) || !even_geometry);
#else
    const bool use_general_simd = false;
#endif
    if (even_geometry && !use_general_simd) {
        const uint32_t groups_x = W / 32u;
        const uint32_t group_rows = H / 2u;
#if QNL_HAVE_SSE2
        if (unpack == UNPACK_SIMD) {
            // Streaming stores only when the caller's frame is 16-byte aligned
            // (then every full-geometry Y/I420-U/V/NV12 row is 16-byte aligned)
            // and the frame is large enough (real 4K) to be out of cache.
            const bool use_nt =
#if QN_ISA_NT
                (((uintptr_t)dst & 15u) == 0u) && need >= (size_t)QN_ISA_NT_MIN_BYTES;
#else
                false;
#endif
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
                        if (use_nt)
                            e = decode_group_simd<NV12, MASK, true, true>(p, end, tags, gx, row0, row1, urow, vrow, lY0, lY1, lU, lV);
                        else
                            e = decode_group_simd<NV12, MASK, true, false>(p, end, tags, gx, row0, row1, urow, vrow, lY0, lY1, lU, lV);
                    } else {
                        if (use_nt)
                            e = decode_group_simd<NV12, MASK, false, true>(p, end, tags, gx, row0, row1, urow, vrow, lY0, lY1, lU, lV);
                        else
                            e = decode_group_simd<NV12, MASK, false, false>(p, end, tags, gx, row0, row1, urow, vrow, lY0, lY1, lU, lV);
                    }
                    if (e != DEC_OK) {
#if QN_ISA_NT
                        if (use_nt) _mm_sfence();
#endif
                        return e;
                    }
                    tags += 6u;  // six full blocks decoded; tags are counted per group
                }
            }
            // Make all stream stores visible before returning to the caller.
            if (use_nt) _mm_sfence();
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
#if QN_ISA_NT
            // Streaming stores need every block store 16-byte aligned: with
            // W%32==0 all Y/U/V rows and block offsets keep that alignment
            // (W%32!=0 frames keep regular stores).
            const bool use_nt_general = (((uintptr_t)dst & 15u) == 0u) && (W % 32u == 0u) &&
                need >= (size_t)QN_ISA_NT_MIN_BYTES;
#else
            const bool use_nt_general = false;
#endif
            (void)use_nt_general;
            int eg;
#if QN_ISA_NT
            if (use_nt_general) {
                eg = decode_420_general_simd<NV12, MASK, true>(p, end, tags, yp, up, vp, W, H, cw);
            } else
#endif
            {
                eg = decode_420_general_simd<NV12, MASK, false>(p, end, tags, yp, up, vp, W, H, cw);
            }
#if QN_ISA_NT
            if (use_nt_general) _mm_sfence();
#endif
            if (eg != DEC_OK) return eg;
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

// Public API: the canonical header determines layout, dimensions and tier mask.
// unpack selects the scalar or SIMD block handlers (SIMD falls back to the
// scalar path per block when QNL_HAVE_SSE2==0 or the boundary check triggers).
inline int decode_rgb24(const uint8_t* src, size_t src_size, uint8_t* dst, size_t dst_size, int unpack) {
    Header h;
    int e = qncanon::parse_header(src, src_size, &h);
    if (e != DEC_OK) return e;
    if (h.layout != LAYOUT_RGB24) return DEC_ERR_FORMAT;
    if (h.alpha != 0u) return DEC_ERR_UNSUPPORTED;
    switch (h.tier_mask) {
    case 0x05u: return detail::decode_rgb24_impl<0x05>(src, src_size, dst, dst_size, unpack);
    case 0x07u: return detail::decode_rgb24_impl<0x07>(src, src_size, dst, dst_size, unpack);
    case 0x0Du: return detail::decode_rgb24_impl<0x0D>(src, src_size, dst, dst_size, unpack);
    case 0x0Fu: return detail::decode_rgb24_impl<0x0F>(src, src_size, dst, dst_size, unpack);
    case 0x1Fu: return detail::decode_rgb24_impl<0x1F>(src, src_size, dst, dst_size, unpack);
    default: break;
    }
    return DEC_ERR_FORMAT;
}
inline int decode_i420(const uint8_t* src, size_t src_size, uint8_t* dst, size_t dst_size, int unpack) {
    Header h;
    int e = qncanon::parse_header(src, src_size, &h);
    if (e != DEC_OK) return e;
    if (h.layout != LAYOUT_I420) return DEC_ERR_FORMAT;
    if (h.alpha != 0u) return DEC_ERR_UNSUPPORTED;
    switch (h.tier_mask) {
    case 0x05u: return detail::decode_420_impl<false, 0x05>(src, src_size, dst, dst_size, unpack);
    case 0x07u: return detail::decode_420_impl<false, 0x07>(src, src_size, dst, dst_size, unpack);
    case 0x0Du: return detail::decode_420_impl<false, 0x0D>(src, src_size, dst, dst_size, unpack);
    case 0x0Fu: return detail::decode_420_impl<false, 0x0F>(src, src_size, dst, dst_size, unpack);
    case 0x1Fu: return detail::decode_420_impl<false, 0x1F>(src, src_size, dst, dst_size, unpack);
    default: break;
    }
    return DEC_ERR_FORMAT;
}
inline int decode_nv12(const uint8_t* src, size_t src_size, uint8_t* dst, size_t dst_size, int unpack) {
    Header h;
    int e = qncanon::parse_header(src, src_size, &h);
    if (e != DEC_OK) return e;
    if (h.layout != LAYOUT_NV12) return DEC_ERR_FORMAT;
    if (h.alpha != 0u) return DEC_ERR_UNSUPPORTED;
    switch (h.tier_mask) {
    case 0x05u: return detail::decode_420_impl<true, 0x05>(src, src_size, dst, dst_size, unpack);
    case 0x07u: return detail::decode_420_impl<true, 0x07>(src, src_size, dst, dst_size, unpack);
    case 0x0Du: return detail::decode_420_impl<true, 0x0D>(src, src_size, dst, dst_size, unpack);
    case 0x0Fu: return detail::decode_420_impl<true, 0x0F>(src, src_size, dst, dst_size, unpack);
    case 0x1Fu: return detail::decode_420_impl<true, 0x1F>(src, src_size, dst, dst_size, unpack);
    default: break;
    }
    return DEC_ERR_FORMAT;
}
inline int decode_frame(const uint8_t* src, size_t src_size, uint8_t* dst, size_t dst_size, int unpack) {
    Header h;
    int e = qncanon::parse_header(src, src_size, &h);
    if (e != DEC_OK) return e;
    if (h.alpha != 0u) return DEC_ERR_UNSUPPORTED;
    if (h.layout == LAYOUT_RGB24) return decode_rgb24(src, src_size, dst, dst_size, unpack);
    if (h.layout == LAYOUT_I420) return decode_i420(src, src_size, dst, dst_size, unpack);
    if (h.layout == LAYOUT_NV12) return decode_nv12(src, src_size, dst, dst_size, unpack);
    return DEC_ERR_FORMAT;
}

} // namespace qncore

#endif // QN_CORE_DECODE_HPP
