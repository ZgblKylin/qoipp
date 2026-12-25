// QOI Next dict-opt strict single-pass decoder (4:2:0 baseline tag set).
// Copied from single-pass/qn_sp_decode.hpp (namespace qndo): every full durable
// block writes the dictionary for the dictionary modes on every stream,
// including streams with no INDEX.  Each input tag is visited once and each
// output block is stored once.  No optimistic elision, no re-run, no read-back.
//
// Added dictionary mode:
//   DICT_DIRECT_FAST (3): same direct-mapped 64-slot dictionary as
//   DICT_DIRECT_FNV, but the slot is do_hash_slot() from qn_do_hash.hpp (the
//   16-round FNV-1a is replaced by a two-word multiply/rotate mix).  Encoder
//   and decoder share that function bit-for-bit.  A stream using it carries
//   flags = 0x800 | 5 = 2053 (experiment-only bit 11); prototype baseline
//   streams (flags 4/5/6) and the FNV direct mode reject it, and this decoder
//   rejects baseline streams under the DIRECT_FAST mode.
#ifndef QN_DO_DECODE_HPP
#define QN_DO_DECODE_HPP

#include <cstddef>
#include <cstdint>
#include <cstring>

#include "qn_do_hash.hpp"

#if defined(__SSE2__)
#include <emmintrin.h>
#endif
#if defined(__SSSE3__)
#include <tmmintrin.h>
#endif

#if defined(__GNUC__) || defined(__clang__)
#define QND_ALWAYS_INLINE __attribute__((always_inline)) inline
#define QND_NOINLINE __attribute__((noinline))
#define QND_RESTRICT __restrict
#else
#define QND_ALWAYS_INLINE inline
#define QND_NOINLINE
#define QND_RESTRICT
#endif

// Optional trace hooks compiled into the correctness binary only (QNDO_TRACE).
// They observe tag cursors, delivered-output intervals and dictionary writes;
// the benchmark and production-style builds contain no hook calls.
#if defined(QNDO_TRACE)
extern "C" void qndo_trace_tag(const uint8_t* tag_ptr);
extern "C" void qndo_trace_out(const uint8_t* out_ptr, size_t len);
extern "C" void qndo_trace_dict(int dict_kind, const uint8_t* vals);
#define QNDO_TRACE_TAG(p) qndo_trace_tag((p))
#define QNDO_TRACE_OUT(p, n) qndo_trace_out((p), (n))
#define QNDO_TRACE_DICT(d, v) qndo_trace_dict((d), (v))
#else
#define QNDO_TRACE_TAG(p) ((void)0)
#define QNDO_TRACE_OUT(p, n) ((void)0)
#define QNDO_TRACE_DICT(d, v) ((void)0)
#endif

namespace qndo {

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
    DICT_DIRECT_FAST = 3   // direct mapping with qndo::do_hash_slot (flags bit 11)
};

// Stream header flags for a dictionary mode.  Baseline: bits 0-1 = dict,
// bit 2 = diff2 (always 1 here); 0x800 is the experiment-only DIRECT_FAST bit.
inline uint32_t dict_stream_flags(int d) {
    switch (d) {
    case DICT_NONE: return 4u;
    case DICT_DIRECT_FNV: return 5u;
    case DICT_FIFO: return 6u;
    case DICT_DIRECT_FAST: return 0x800u | 5u;
    default: return 0xFFFFFFFFu;
    }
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
QND_ALWAYS_INLINE uint32_t fnv_slot(const uint8_t* b) {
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
QND_ALWAYS_INLINE uint64_t badd64(uint64_t a, uint64_t b) {
    return ((a & 0x7F7F7F7F7F7F7F7FULL) + (b & 0x7F7F7F7F7F7F7F7FULL)) ^
           ((a ^ b) & 0x8080808080808080ULL);
}

QND_ALWAYS_INLINE uint64_t bcast8(uint8_t v) {
    return 0x0101010101010101ULL * (uint64_t)v;
}

QND_ALWAYS_INLINE uint64_t prefix8(uint64_t x) {
    x = badd64(x, x << 8);
    x = badd64(x, x << 16);
    x = badd64(x, x << 32);
    return x;
}

QND_ALWAYS_INLINE uint64_t unpack_nibbles32(uint32_t x) {
    uint64_t v = (uint64_t)(x & 0xFFFFu) | ((uint64_t)(x >> 16) << 32);
    v = (v & 0x000000FF000000FFULL) | ((v & 0x0000FF000000FF00ULL) << 8);
    v = (v & 0x000F000F000F000FULL) | ((v & 0x00F000F000F000F0ULL) << 4);
    return v;
}

QND_ALWAYS_INLINE uint64_t signext4(uint64_t v) {
    return v | ((v & 0x0808080808080808ULL) * 0x1EULL);
}

QND_ALWAYS_INLINE uint32_t unpack2(uint8_t x) {
    uint32_t v = (uint32_t)(x & 0x03u) | ((uint32_t)(x & 0x0Cu) << 2) |
                 ((uint32_t)(x & 0x30u) << 4) | ((uint32_t)(x & 0xC0u) << 6);
    uint32_t w = (v & 0xFFu) | ((v >> 8) << 16);
    w = (w & 0x000F000Fu) | ((w & 0x00F000F0u) << 4);
    return w | ((w & 0x02020202u) * 0x7Eu);
}

static const int8_t kRes4[16] = {0, 1, 2, 3, 4, 5, 6, 7, -8, -7, -6, -5, -4, -3, -2, -1};
static const int8_t kRes2[4] = {0, 1, -2, -1};

template <int U> struct Unpack;

template <> struct Unpack<UNPACK_SCALAR> {
    static QND_ALWAYS_INLINE uint8_t diff4(const uint8_t* p, uint8_t left, uint8_t* out) {
        uint8_t acc = left;
        for (int i = 0; i < 16; ++i) {
            acc = (uint8_t)(acc + kRes4[(p[i >> 1] >> (4 * (i & 1))) & 15u]);
            out[i] = acc;
        }
        return acc;
    }
    static QND_ALWAYS_INLINE uint8_t diff2(const uint8_t* p, uint8_t left, uint8_t* out) {
        uint8_t acc = left;
        for (int i = 0; i < 16; ++i) {
            acc = (uint8_t)(acc + kRes2[(p[i >> 2] >> (2 * (i & 3))) & 3u]);
            out[i] = acc;
        }
        return acc;
    }
};

template <> struct Unpack<UNPACK_SWAR> {
    static QND_ALWAYS_INLINE uint8_t diff4(const uint8_t* p, uint8_t left, uint8_t* out) {
        uint64_t w1 = signext4(unpack_nibbles32(load32(p)));
        uint64_t w2 = signext4(unpack_nibbles32(load32(p + 4)));
        w1 = badd64(prefix8(w1), bcast8(left));
        w2 = badd64(prefix8(w2), bcast8((uint8_t)((w1 >> 56) & 0xFFu)));
        store64(out, w1);
        store64(out + 8, w2);
        return (uint8_t)((w2 >> 56) & 0xFFu);
    }
    static QND_ALWAYS_INLINE uint8_t diff2(const uint8_t* p, uint8_t left, uint8_t* out) {
        uint64_t w1 = (uint64_t)unpack2(p[0]) | ((uint64_t)unpack2(p[1]) << 32);
        uint64_t w2 = (uint64_t)unpack2(p[2]) | ((uint64_t)unpack2(p[3]) << 32);
        w1 = badd64(prefix8(w1), bcast8(left));
        w2 = badd64(prefix8(w2), bcast8((uint8_t)((w1 >> 56) & 0xFFu)));
        store64(out, w1);
        store64(out + 8, w2);
        return (uint8_t)((w2 >> 56) & 0xFFu);
    }
};

template <> struct Unpack<UNPACK_SIMD> {
#if defined(__SSE2__)
    static QND_ALWAYS_INLINE __m128i bcast(uint8_t v) {
#if defined(__SSSE3__)
        return _mm_shuffle_epi8(_mm_cvtsi32_si128((int)v), _mm_setzero_si128());
#else
        return _mm_set1_epi8((char)v);
#endif
    }
    static QND_ALWAYS_INLINE __m128i bcast_last(__m128i x) {
#if defined(__SSSE3__)
        return _mm_shuffle_epi8(x, _mm_set1_epi8(15));
#else
        __m128i t = _mm_srli_si128(x, 15);
        t = _mm_unpacklo_epi8(t, t);
        t = _mm_unpacklo_epi16(t, t);
        return _mm_shuffle_epi32(t, 0);
#endif
    }
    static QND_ALWAYS_INLINE uint8_t diff4(const uint8_t* p, uint8_t left, uint8_t* out) {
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
    static QND_ALWAYS_INLINE __m128i diff4_block_vec(const uint8_t* p, __m128i leftv) {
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
    static QND_ALWAYS_INLINE __m128i diff4_vec(const uint8_t* p, __m128i leftv, uint8_t* out) {
        __m128i x = diff4_block_vec(p, leftv);
        _mm_storeu_si128(reinterpret_cast<__m128i*>(out), x);
        return bcast_last(x);
    }
    // SSE2 DIFF2: four packed bytes -> 4x4 matrix of 2-bit residuals (four
    // shifted/masked copies), transpose with punpcklbw/punpcklwd, sign-extend
    // with (^2)-2, then the same 4-step byte prefix sum as DIFF4.
    static QND_ALWAYS_INLINE __m128i diff2_block_vec(const uint8_t* p, __m128i leftv) {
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
    static QND_ALWAYS_INLINE __m128i diff2_vec(const uint8_t* p, __m128i leftv, uint8_t* out) {
        __m128i x = diff2_block_vec(p, leftv);
        _mm_storeu_si128(reinterpret_cast<__m128i*>(out), x);
        return bcast_last(x);
    }
#else
    static QND_ALWAYS_INLINE uint8_t diff4(const uint8_t* p, uint8_t left, uint8_t* out) {
        return Unpack<UNPACK_SWAR>::diff4(p, left, out);
    }
#endif
    static QND_ALWAYS_INLINE uint8_t diff2(const uint8_t* p, uint8_t left, uint8_t* out) {
#if defined(__SSE2__)
        __m128i x = diff2_block_vec(p, bcast(left));
        _mm_storeu_si128(reinterpret_cast<__m128i*>(out), x);
        return (uint8_t)_mm_cvtsi128_si32(bcast_last(x));
#else
        return Unpack<UNPACK_SWAR>::diff2(p, left, out);
#endif
    }
};
inline uint32_t read_u32(const uint8_t* p) { return rd32(p); }

// Validates the fixed baseline header (plus dictionary mode) and returns payload.
inline int parse_header(const uint8_t* src, size_t n, uint32_t model, uint32_t sampling,
                        int dict, uint32_t W, uint32_t H, const uint8_t** payload,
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
        uint32_t want = dict_stream_flags(dict);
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
QND_ALWAYS_INLINE void dict_write(DictState& d, const uint8_t* vals) {
    if (DICT == DICT_NONE) { return; }
    if (DICT == DICT_FIFO) {
        uint32_t slot = d.wptr;
        d.wptr = (uint8_t)((slot + 1u) & 63u);
        std::memcpy(d.dict[slot], vals, 16u);
        d.valid[slot] = 1u;
    } else if (DICT == DICT_DIRECT_FAST) {
        uint32_t slot = do_hash_slot(vals);
        std::memcpy(d.dict[slot], vals, 16u);
        d.valid[slot] = 1u;
    } else {
        uint32_t slot = fnv_slot(vals);
        std::memcpy(d.dict[slot], vals, 16u);
        d.valid[slot] = 1u;
    }
    QNDO_TRACE_DICT(DICT, vals);
}

#if defined(__SSE2__)
// Vector-register dictionary write: FIFO stores the register directly; DIRECT
// hashes the 16 bytes at "vals" (the freshly written output block, or the RAW
// payload in place for RAW) with the baseline byte-load FNV-1a.  A register
// extracted/shift variant (fnv_slot_u64) measured ~2.8 instr/B worse for
// photo and was dropped.  DICT_DIRECT_FAST instead extracts the two 64-bit
// words from the register (little-endian x86-64) and feeds do_hash_words();
// the resulting slot is identical to the scalar do_hash_slot(vals) path.
template <int DICT>
QND_ALWAYS_INLINE void dict_write_vec(DictState& d, __m128i v, const uint8_t* vals) {
    if (DICT == DICT_NONE) { return; }
    if (DICT == DICT_FIFO) {
        uint32_t slot = d.wptr;
        d.wptr = (uint8_t)((slot + 1u) & 63u);
        _mm_store_si128(reinterpret_cast<__m128i*>(d.dict[slot]), v);
        d.valid[slot] = 1u;
    } else if (DICT == DICT_DIRECT_FAST) {
        const uint64_t w0 = (uint64_t)_mm_cvtsi128_si64(v);
        const uint64_t w1 = (uint64_t)_mm_cvtsi128_si64(_mm_srli_si128(v, 8));
        const uint32_t slot = (uint32_t)(do_hash_words(w0, w1) & 63u);
        _mm_store_si128(reinterpret_cast<__m128i*>(d.dict[slot]), v);
        d.valid[slot] = 1u;
    } else {
        uint32_t slot = fnv_slot(vals);
        _mm_store_si128(reinterpret_cast<__m128i*>(d.dict[slot]), v);
        d.valid[slot] = 1u;
    }
    QNDO_TRACE_DICT(DICT, vals);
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

template <int U, int D>
QND_NOINLINE ColdResult decode_other(DictState& d, const uint8_t* p, const uint8_t* end,
                                     uint8_t tag, uint8_t left, uint8_t* QND_RESTRICT out) {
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

template <int U, int D>
QND_NOINLINE EdgeResult decode_block_edge(DictState& d, const uint8_t* p, const uint8_t* end,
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
    ColdResult r = decode_other<U, D>(d, p, end, tag, left, out);
    return EdgeResult{r.err, r.p, tags, r.left};
}

template <int U, int D>
QND_ALWAYS_INLINE int decode_block(DictState& d, const uint8_t*& p, const uint8_t* end,
                                   uint32_t& tags, uint8_t& left, uint8_t* QND_RESTRICT out) {
    if (__builtin_expect((size_t)(end - p) < 9u, 0)) {
        const EdgeResult r = decode_block_edge<U, D>(d, p, end, tags, left, out);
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

template <int D>
QND_NOINLINE SimdBlockState decode_block_edge_simd(DictState& d, const uint8_t* p, const uint8_t* end,
                                                   uint32_t tags, __m128i leftv, uint8_t* out) {
    const uint8_t left = (uint8_t)_mm_cvtsi128_si32(leftv);
    const EdgeResult r = decode_block_edge<UNPACK_SIMD, D>(d, p, end, tags, left, out);
    SimdBlockState s;
    s.err = r.err; s.p = r.p; s.tags = r.tags;
    s.leftv = Unpack<UNPACK_SIMD>::bcast(r.left);
    return s;
}

// Hot SIMD block handler: DIFF4, RUN, DIFF2, RAW and INDEX are all inline; only
// the sub-9-byte edge and malformed tags leave the loop.  RUN is a vector store
// of the broadcast left state, RAW/INDEX are 16-byte load/store, DIFF2 uses the
// SSE2 residual transpose above.  Dictionary writes take the result register.
template <int D>
QND_ALWAYS_INLINE int decode_block_simd(DictState& d, const uint8_t*& p, const uint8_t* end,
                                        uint32_t& tags, __m128i& leftv, uint8_t* QND_RESTRICT out) {
    QNDO_TRACE_TAG(p);
    if (__builtin_expect((size_t)(end - p) < 9u, 0)) {
        QNDO_TRACE_OUT(out, 16u);
        const SimdBlockState s = decode_block_edge_simd<D>(d, p, end, tags, leftv, out);
        p = s.p; tags = s.tags; leftv = s.leftv;
        return s.err;
    }
    const uint8_t tag = *p++;
    tags++;
    QNDO_TRACE_OUT(out, 16u);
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
QND_ALWAYS_INLINE int read_tail(const uint8_t*& p, const uint8_t* end, uint32_t len,
                                uint8_t& left, uint8_t* out) {
    if ((size_t)(end - p) < len) return DEC_ERR_TRUNCATED;
    std::memcpy(out, p, len);
    p += len;
    left = out[len - 1u];
    return DEC_OK;
}

QND_ALWAYS_INLINE void interleave_uv16(const uint8_t* u, const uint8_t* v, uint8_t* out) {
    QNDO_TRACE_OUT(out, 32u);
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
// pshufb masks for 16 RGB24 pixels -> three 16-byte stores.  Each row is one
// output chunk and the three columns are R/G/B; 0x80 zeroes the lane.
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

QND_ALWAYS_INLINE void interleave_rgb16(const uint8_t* r, const uint8_t* g, const uint8_t* b, uint8_t* out) {
    QNDO_TRACE_OUT(out, 48u);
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
    for (int i = 0; i < 16; ++i) {
        out[3 * i + 0] = r[i];
        out[3 * i + 1] = g[i];
        out[3 * i + 2] = b[i];
    }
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
                e = decode_block_simd<D>(ds, p, end, tags, lr, r); if (e != DEC_OK) return e;
                e = decode_block_simd<D>(ds, p, end, tags, lg, g); if (e != DEC_OK) return e;
                e = decode_block_simd<D>(ds, p, end, tags, lb, b); if (e != DEC_OK) return e;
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
                    o[3u * i + 0u] = r[i];
                    o[3u * i + 1u] = g[i];
                    o[3u * i + 2u] = b[i];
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
                e = decode_block<U, D>(ds, p, end, tags, lr, r); if (e != DEC_OK) return e;
                e = decode_block<U, D>(ds, p, end, tags, lg, g); if (e != DEC_OK) return e;
                e = decode_block<U, D>(ds, p, end, tags, lb, b); if (e != DEC_OK) return e;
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
                    o[3u * i + 0u] = r[i];
                    o[3u * i + 1u] = g[i];
                    o[3u * i + 2u] = b[i];
                }
            }
        }
    }
    if (p != end) return DEC_ERR_TRAILING;
    if (tags != read_u32(src + 24u)) return DEC_ERR_CORRUPT;
    return DEC_OK;
}
#if defined(__SSE2__)
// Dedicated full-geometry SIMD loop for 4:2:0 (W%32==0, H even).  D is always a real dictionary mode: the loop visits each tag and each output block once.
template <bool NV12, int D>
QND_ALWAYS_INLINE int decode_420_fast_simd(DictState& ds, const uint8_t*& p, const uint8_t* end,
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
            e = decode_block_simd<D>(ds, p, end, tags, lY0, row0 + x0); if (e != DEC_OK) return e;
            e = decode_block_simd<D>(ds, p, end, tags, lY0, row0 + x0 + 16u); if (e != DEC_OK) return e;
            e = decode_block_simd<D>(ds, p, end, tags, lY1, row1 + x0); if (e != DEC_OK) return e;
            e = decode_block_simd<D>(ds, p, end, tags, lY1, row1 + x0 + 16u); if (e != DEC_OK) return e;
            if (NV12) {
                alignas(16) uint8_t ub[16], vb[16];
                e = decode_block_simd<D>(ds, p, end, tags, lU, ub); if (e != DEC_OK) return e;
                e = decode_block_simd<D>(ds, p, end, tags, lV, vb); if (e != DEC_OK) return e;
                interleave_uv16(ub, vb, urow + (size_t)cx * 2u);
            } else {
                e = decode_block_simd<D>(ds, p, end, tags, lU, urow + cx); if (e != DEC_OK) return e;
                e = decode_block_simd<D>(ds, p, end, tags, lV, vrow + cx); if (e != DEC_OK) return e;
            }
        }
    }
    return DEC_OK;
}
#endif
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
        // Dedicated loop: all blocks are full and every group has a lower row.
        const uint32_t groups_x = W / 32u;
        const uint32_t group_rows = H / 2u;
#if defined(__SSE2__)
        if (U == UNPACK_SIMD) {
            // Strict single pass: the dedicated loop always runs the requested
            // dictionary mode, including DICT_NONE, with no speculative pass,
            // no reset of p/tags/ds and no rewriting of output.
            e = decode_420_fast_simd<NV12, D>(ds, p, end, tags, W, H, yp, up, vp);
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
                    e = decode_block<U, D>(ds, p, end, tags, lY0, row0 + x0); if (e != DEC_OK) return e;
                    e = decode_block<U, D>(ds, p, end, tags, lY0, row0 + x0 + 16u); if (e != DEC_OK) return e;
                    e = decode_block<U, D>(ds, p, end, tags, lY1, row1 + x0); if (e != DEC_OK) return e;
                    e = decode_block<U, D>(ds, p, end, tags, lY1, row1 + x0 + 16u); if (e != DEC_OK) return e;
                    if (NV12) {
                        alignas(16) uint8_t ub[16], vb[16];
                        e = decode_block<U, D>(ds, p, end, tags, lU, ub); if (e != DEC_OK) return e;
                        e = decode_block<U, D>(ds, p, end, tags, lV, vb); if (e != DEC_OK) return e;
                        interleave_uv16(ub, vb, urow + (size_t)cx * 2u);
                    } else {
                        e = decode_block<U, D>(ds, p, end, tags, lU, urow + cx); if (e != DEC_OK) return e;
                        e = decode_block<U, D>(ds, p, end, tags, lV, vrow + cx); if (e != DEC_OK) return e;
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
                    e = decode_block<U, D>(ds, p, end, tags, lY0, vals); if (e != DEC_OK) return e;
                    std::memcpy(row0 + x0, vals, 16u);
                } else if (l0 != 0u) {
                    e = read_tail(p, end, l0, lY0, vals); if (e != DEC_OK) return e;
                    std::memcpy(row0 + x0, vals, l0);
                }
                if (l1 == 16u) {
                    e = decode_block<U, D>(ds, p, end, tags, lY0, vals); if (e != DEC_OK) return e;
                    std::memcpy(row0 + x1, vals, 16u);
                } else if (l1 != 0u) {
                    e = read_tail(p, end, l1, lY0, vals); if (e != DEC_OK) return e;
                    std::memcpy(row0 + x1, vals, l1);
                }
                if (lower) {
                    if (l0 == 16u) {
                        e = decode_block<U, D>(ds, p, end, tags, lY1, vals); if (e != DEC_OK) return e;
                        std::memcpy(row1 + x0, vals, 16u);
                    } else if (l0 != 0u) {
                        e = read_tail(p, end, l0, lY1, vals); if (e != DEC_OK) return e;
                        std::memcpy(row1 + x0, vals, l0);
                    }
                    if (l1 == 16u) {
                        e = decode_block<U, D>(ds, p, end, tags, lY1, vals); if (e != DEC_OK) return e;
                        std::memcpy(row1 + x1, vals, 16u);
                    } else if (l1 != 0u) {
                        e = read_tail(p, end, l1, lY1, vals); if (e != DEC_OK) return e;
                        std::memcpy(row1 + x1, vals, l1);
                    }
                }
                if (lc != 0u) {
                    uint8_t ub[16], vb[16];
                    if (lc == 16u) {
                        e = decode_block<U, D>(ds, p, end, tags, lU, ub); if (e != DEC_OK) return e;
                        e = decode_block<U, D>(ds, p, end, tags, lV, vb); if (e != DEC_OK) return e;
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

#define QND_DECODE_CASE(FN, UK, DK) \
    if (dict == DK && unpack == UK) return detail::dispatch_##FN<UK, DK>(src, src_size, dst, dst_size, W, H)

} // namespace detail

inline int decode_rgb24(const uint8_t* src, size_t src_size, uint8_t* dst, size_t dst_size,
                        uint32_t W, uint32_t H, int unpack, int dict) {
    QND_DECODE_CASE(rgb24, UNPACK_SCALAR, DICT_NONE);
    QND_DECODE_CASE(rgb24, UNPACK_SWAR, DICT_NONE);
    QND_DECODE_CASE(rgb24, UNPACK_SIMD, DICT_NONE);
    QND_DECODE_CASE(rgb24, UNPACK_SCALAR, DICT_DIRECT);
    QND_DECODE_CASE(rgb24, UNPACK_SWAR, DICT_DIRECT);
    QND_DECODE_CASE(rgb24, UNPACK_SIMD, DICT_DIRECT);
    QND_DECODE_CASE(rgb24, UNPACK_SCALAR, DICT_FIFO);
    QND_DECODE_CASE(rgb24, UNPACK_SWAR, DICT_FIFO);
    QND_DECODE_CASE(rgb24, UNPACK_SIMD, DICT_FIFO);
    QND_DECODE_CASE(rgb24, UNPACK_SCALAR, DICT_DIRECT_FAST);
    QND_DECODE_CASE(rgb24, UNPACK_SWAR, DICT_DIRECT_FAST);
    QND_DECODE_CASE(rgb24, UNPACK_SIMD, DICT_DIRECT_FAST);
    return DEC_ERR_UNSUPPORTED;
}

inline int decode_i420(const uint8_t* src, size_t src_size, uint8_t* dst, size_t dst_size,
                       uint32_t W, uint32_t H, int unpack, int dict) {
    QND_DECODE_CASE(i420, UNPACK_SCALAR, DICT_NONE);
    QND_DECODE_CASE(i420, UNPACK_SWAR, DICT_NONE);
    QND_DECODE_CASE(i420, UNPACK_SIMD, DICT_NONE);
    QND_DECODE_CASE(i420, UNPACK_SCALAR, DICT_DIRECT);
    QND_DECODE_CASE(i420, UNPACK_SWAR, DICT_DIRECT);
    QND_DECODE_CASE(i420, UNPACK_SIMD, DICT_DIRECT);
    QND_DECODE_CASE(i420, UNPACK_SCALAR, DICT_FIFO);
    QND_DECODE_CASE(i420, UNPACK_SWAR, DICT_FIFO);
    QND_DECODE_CASE(i420, UNPACK_SIMD, DICT_FIFO);
    QND_DECODE_CASE(i420, UNPACK_SCALAR, DICT_DIRECT_FAST);
    QND_DECODE_CASE(i420, UNPACK_SWAR, DICT_DIRECT_FAST);
    QND_DECODE_CASE(i420, UNPACK_SIMD, DICT_DIRECT_FAST);
    return DEC_ERR_UNSUPPORTED;
}

inline int decode_nv12(const uint8_t* src, size_t src_size, uint8_t* dst, size_t dst_size,
                       uint32_t W, uint32_t H, int unpack, int dict) {
    QND_DECODE_CASE(nv12, UNPACK_SCALAR, DICT_NONE);
    QND_DECODE_CASE(nv12, UNPACK_SWAR, DICT_NONE);
    QND_DECODE_CASE(nv12, UNPACK_SIMD, DICT_NONE);
    QND_DECODE_CASE(nv12, UNPACK_SCALAR, DICT_DIRECT);
    QND_DECODE_CASE(nv12, UNPACK_SWAR, DICT_DIRECT);
    QND_DECODE_CASE(nv12, UNPACK_SIMD, DICT_DIRECT);
    QND_DECODE_CASE(nv12, UNPACK_SCALAR, DICT_FIFO);
    QND_DECODE_CASE(nv12, UNPACK_SWAR, DICT_FIFO);
    QND_DECODE_CASE(nv12, UNPACK_SIMD, DICT_FIFO);
    QND_DECODE_CASE(nv12, UNPACK_SCALAR, DICT_DIRECT_FAST);
    QND_DECODE_CASE(nv12, UNPACK_SWAR, DICT_DIRECT_FAST);
    QND_DECODE_CASE(nv12, UNPACK_SIMD, DICT_DIRECT_FAST);
    return DEC_ERR_UNSUPPORTED;
}

#undef QND_DECODE_CASE

} // namespace qndo

#endif // QN_DO_DECODE_HPP