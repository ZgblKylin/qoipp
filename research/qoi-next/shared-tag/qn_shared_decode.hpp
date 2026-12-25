// QOI Next round-3 "shared-tag" experiment decoder (C++14, WSL x86-64).
//
// EXPERIMENT ONLY.  This is not the prototype bitstream and not a frozen
// format.  Everything here is 4:2:0 (NV12 / I420), alpha=0, LEFT predictor,
// no dictionary, 16-sample component blocks, 32-byte header.
//
// Relative to the prototype baseline the header flags use three experiment
// bits (the prototype rejects them; this decoder rejects prototype streams):
//   bit 2  (0x0004) DIFF2 enabled (same meaning as the prototype);
//   bit 11 (0x0800) shared-tag experiment family (required);
//   bit 12 (0x1000) grouped syntax, group_n (header byte 21) must be 6;
//   bit 13 (0x2000) ALL_RAW group header enabled (requires bit 12);
// dict bits 0-1 and every other flag bit must be zero.
//
// Block tags keep the prototype values: RUN=0x00, DIFF2=0x01, DIFF4=0x02,
// RAW=0x03.  A complete geometric scan group (32x2: top Y left/right, bottom
// Y left/right, U, V) begins with a one-byte group header when bit 12 is set:
//   0x00 GROUP_MIXED : six ordinary block records follow (tag + payload);
//   0x01 GROUP_DIFF4 : six 8-byte DIFF4 payloads follow, no block tags;
//   0x02 GROUP_RAW   : six 16-byte RAW payloads follow, no block tags
//                      (only when bit 13 is set).
// Incomplete geometric groups (tail blocks or a missing bottom Y row) carry no
// group header and use ordinary per-block syntax for all their blocks, tails
// included.  Groups never cross a Slice: for 4:2:0 slice_rows must be zero or
// even and slice boundaries fall between group rows (LEFT state is per row).
// Header byte 24..27 holds the geometry-derived number of full 16-sample
// blocks; it is validated, never used as a parsing length.
#ifndef QN_SHARED_DECODE_HPP
#define QN_SHARED_DECODE_HPP

#include <cstddef>
#include <cstdint>
#include <cstring>

#if defined(__SSE2__)
#include <emmintrin.h>
#endif

#if defined(__GNUC__) || defined(__clang__)
#define QNS_ALWAYS_INLINE __attribute__((always_inline)) inline
#define QNS_NOINLINE __attribute__((noinline))
#else
#define QNS_ALWAYS_INLINE inline
#define QNS_NOINLINE
#endif

namespace qnshared {

enum Status {
    DEC_OK = 0,
    DEC_ERR_ARGUMENT = 1,
    DEC_ERR_TRUNCATED = 2,
    DEC_ERR_MAGIC = 3,
    DEC_ERR_VERSION = 4,
    DEC_ERR_FORMAT = 5,
    DEC_ERR_DIMENSION = 6,
    DEC_ERR_CORRUPT = 7,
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
    case DEC_ERR_TRAILING: return "trailing";
    case DEC_ERR_CAPACITY: return "capacity";
    case DEC_ERR_UNSUPPORTED: return "unsupported";
    default: return "unknown";
    }
}

enum UnpackKind { UNPACK_SCALAR = 0, UNPACK_SIMD = 2 };
inline const char* unpack_name(int u) {
    return u == UNPACK_SCALAR ? "scalar" : (u == UNPACK_SIMD ? "simd" : "unknown");
}

static const uint32_t kFlagDiff2 = 1u << 2;
static const uint32_t kFlagShared = 1u << 11;
static const uint32_t kFlagGrouped = 1u << 12;
static const uint32_t kFlagGroupRaw = 1u << 13;

static const uint8_t TAG_RUN = 0x00u;
static const uint8_t TAG_DIFF2 = 0x01u;
static const uint8_t TAG_DIFF4 = 0x02u;
static const uint8_t TAG_RAW = 0x03u;

static const uint8_t GROUP_MIXED = 0x00u;
static const uint8_t GROUP_DIFF4 = 0x01u;
static const uint8_t GROUP_RAW = 0x02u;

static const uint8_t kGroupN = 6u;
static const uint32_t kHeaderSize = 32u;

enum Mode { MODE_BASE = 0, MODE_SHARED = 1, MODE_SHARED_RAW = 2 };

inline const char* mode_name(int m) {
    return m == MODE_SHARED_RAW ? "shared6+groupraw" : (m == MODE_SHARED ? "shared6" : (m == MODE_BASE ? "base24" : "unknown"));
}

inline uint32_t rd32le(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

// Number of full 16-sample component blocks implied by the geometry.  O(1).
inline uint32_t expected_full_blocks(uint32_t W, uint32_t H) {
    const uint32_t cw = (W + 1u) / 2u;
    const uint32_t ch = (H + 1u) / 2u;
    return (uint32_t)((uint64_t)H * (W / 16u) + 2ULL * ch * (cw / 16u));
}

// Complete 32x2 geometric groups (all six blocks have 16 samples).  O(1).
inline uint64_t complete_group_count(uint32_t W, uint32_t H) {
    return (uint64_t)(W / 32u) * (uint64_t)(H / 2u);
}

inline size_t frame_bytes_420(uint32_t W, uint32_t H) {
    const uint32_t cw = (W + 1u) / 2u;
    const uint32_t ch = (H + 1u) / 2u;
    return (size_t)W * (size_t)H + 2u * (size_t)cw * (size_t)ch;
}

struct HeaderInfo {
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t flags = 0;
    uint32_t full_blocks = 0;
    uint32_t slice_rows = 0;
    uint32_t group_n = 0;
    int mode = MODE_BASE;
};

inline int parse_header(const uint8_t* src, size_t n, HeaderInfo* out) {
    if (!src || !out) return DEC_ERR_ARGUMENT;
    if (n < kHeaderSize) return DEC_ERR_TRUNCATED;
    if (src[0] != 'Q' || src[1] != 'N' || src[2] != 'X' || src[3] != 'T') return DEC_ERR_MAGIC;
    if (src[4] != 1u) return DEC_ERR_VERSION;
    if (src[5] != 1u || src[6] != 2u || src[7] != 0u) return DEC_ERR_FORMAT;
    const uint32_t W = rd32le(src + 8);
    const uint32_t H = rd32le(src + 12);
    if (W == 0u || H == 0u) return DEC_ERR_DIMENSION;
    if ((uint64_t)W * (uint64_t)H > (1ULL << 60)) return DEC_ERR_DIMENSION;
    const uint32_t flags = rd32le(src + 16);
    const uint32_t base = kFlagDiff2 | kFlagShared;
    if ((flags & base) != base) return DEC_ERR_FORMAT;
    if ((flags & ~(kFlagDiff2 | kFlagShared | kFlagGrouped | kFlagGroupRaw)) != 0u) return DEC_ERR_FORMAT;
    const bool grouped = (flags & kFlagGrouped) != 0u;
    const bool groupraw = (flags & kFlagGroupRaw) != 0u;
    if (groupraw && !grouped) return DEC_ERR_FORMAT;
    const uint32_t slice_rows = src[20];
    if ((slice_rows & 1u) != 0u) return DEC_ERR_FORMAT;  // 4:2:0 requires even slice rows
    const uint32_t group_n = src[21];
    if (grouped) {
        if (group_n != kGroupN) return DEC_ERR_FORMAT;
    } else if (group_n != 0u) {
        return DEC_ERR_FORMAT;
    }
    if (src[22] != 0u || src[23] != 0u) return DEC_ERR_CORRUPT;
    for (uint32_t i = 28; i < 32; ++i) if (src[i] != 0u) return DEC_ERR_CORRUPT;
    if (rd32le(src + 24) != expected_full_blocks(W, H)) return DEC_ERR_CORRUPT;
    out->width = W;
    out->height = H;
    out->flags = flags;
    out->full_blocks = rd32le(src + 24);
    out->slice_rows = slice_rows;
    out->group_n = group_n;
    out->mode = !grouped ? MODE_BASE : (groupraw ? MODE_SHARED_RAW : MODE_SHARED);
    return DEC_OK;
}

// ---------------------------------------------------------------------------
// Scalar reference helpers
// ---------------------------------------------------------------------------

QNS_ALWAYS_INLINE uint8_t expand2_scalar(const uint8_t* p, uint8_t left, uint8_t* out) {
    const uint32_t w = rd32le(p);
    uint8_t acc = left;
    for (int i = 0; i < 16; ++i) {
        const uint32_t v = (w >> (2 * i)) & 3u;
        const int r = (v >= 2u) ? (int)v - 4 : (int)v;
        acc = (uint8_t)(acc + r);
        out[i] = acc;
    }
    return acc;
}

QNS_ALWAYS_INLINE uint8_t expand4_scalar(const uint8_t* p, uint8_t left, uint8_t* out) {
    const uint64_t w = (uint64_t)rd32le(p) | ((uint64_t)rd32le(p + 4) << 32);
    uint8_t acc = left;
    for (int i = 0; i < 16; ++i) {
        const uint32_t v = (uint32_t)((w >> (4 * i)) & 15u);
        const int r = (v >= 8u) ? (int)v - 16 : (int)v;
        acc = (uint8_t)(acc + r);
        out[i] = acc;
    }
    return acc;
}

inline int decode_block_scalar(const uint8_t*& p, const uint8_t* end, uint8_t& left, uint8_t* out) {
    if (p >= end) return DEC_ERR_TRUNCATED;
    const uint8_t tag = *p++;
    switch (tag) {
    case TAG_RUN:
        std::memset(out, left, 16u);
        return DEC_OK;
    case TAG_DIFF2:
        if ((size_t)(end - p) < 4u) return DEC_ERR_TRUNCATED;
        left = expand2_scalar(p, left, out);
        p += 4u;
        return DEC_OK;
    case TAG_DIFF4:
        if ((size_t)(end - p) < 8u) return DEC_ERR_TRUNCATED;
        left = expand4_scalar(p, left, out);
        p += 8u;
        return DEC_OK;
    case TAG_RAW:
        if ((size_t)(end - p) < 16u) return DEC_ERR_TRUNCATED;
        std::memcpy(out, p, 16u);
        p += 16u;
        left = out[15];
        return DEC_OK;
    default:
        return DEC_ERR_CORRUPT;
    }
}

QNS_NOINLINE int decode_block_scalar_slow(const uint8_t*& p, const uint8_t* end, uint8_t& left, uint8_t* out) {
    return decode_block_scalar(p, end, left, out);
}

QNS_ALWAYS_INLINE int read_raw_len(const uint8_t*& p, const uint8_t* end, uint32_t len, uint8_t& left, uint8_t* out) {
    if ((size_t)(end - p) < len) return DEC_ERR_TRUNCATED;
    std::memcpy(out, p, len);
    p += len;
    left = out[len - 1u];
    return DEC_OK;
}

QNS_ALWAYS_INLINE void store_uv_scalar(bool nv12, uint8_t* urow, uint8_t* vrow, uint32_t cx,
                                       const uint8_t* ub, const uint8_t* vb, uint32_t len) {
    if (nv12) {
        uint8_t* o = urow + (size_t)cx * 2u;
        for (uint32_t i = 0; i < len; ++i) {
            o[2u * i + 0u] = ub[i];
            o[2u * i + 1u] = vb[i];
        }
    } else {
        std::memcpy(urow + cx, ub, len);
        std::memcpy(vrow + cx, vb, len);
    }
}

// Decodes one complete geometric group that uses the grouped syntax.
template <bool NV12, bool GROUPRAW>
inline int decode_group_scalar(const uint8_t*& p, const uint8_t* end,
                               uint8_t* r0, uint8_t* r1, uint32_t cx,
                               uint8_t& lY0, uint8_t& lY1, uint8_t& lU, uint8_t& lV,
                               uint8_t* urow, uint8_t* vrow) {
    if (p >= end) return DEC_ERR_TRUNCATED;
    const uint8_t gh = *p++;
    alignas(16) uint8_t ub[16];
    alignas(16) uint8_t vb[16];
    if (gh == GROUP_MIXED) {
        int e;
        e = decode_block_scalar(p, end, lY0, r0); if (e != DEC_OK) return e;
        e = decode_block_scalar(p, end, lY0, r0 + 16u); if (e != DEC_OK) return e;
        e = decode_block_scalar(p, end, lY1, r1); if (e != DEC_OK) return e;
        e = decode_block_scalar(p, end, lY1, r1 + 16u); if (e != DEC_OK) return e;
        e = decode_block_scalar(p, end, lU, ub); if (e != DEC_OK) return e;
        e = decode_block_scalar(p, end, lV, vb); if (e != DEC_OK) return e;
        store_uv_scalar(NV12, urow, vrow, cx, ub, vb, 16u);
        return DEC_OK;
    }
    uint8_t* outs[6] = {r0, r0 + 16u, r1, r1 + 16u, ub, vb};
    uint8_t* lefts[6] = {&lY0, &lY0, &lY1, &lY1, &lU, &lV};
    if (gh == GROUP_DIFF4) {
        for (int k = 0; k < 6; ++k) {
            if ((size_t)(end - p) < 8u) return DEC_ERR_TRUNCATED;
            *lefts[k] = expand4_scalar(p, *lefts[k], outs[k]);
            p += 8u;
        }
        store_uv_scalar(NV12, urow, vrow, cx, ub, vb, 16u);
        return DEC_OK;
    }
    if (GROUPRAW && gh == GROUP_RAW) {
        for (int k = 0; k < 6; ++k) {
            if ((size_t)(end - p) < 16u) return DEC_ERR_TRUNCATED;
            std::memcpy(outs[k], p, 16u);
            p += 16u;
            *lefts[k] = outs[k][15];
        }
        store_uv_scalar(NV12, urow, vrow, cx, ub, vb, 16u);
        return DEC_OK;
    }
    return DEC_ERR_CORRUPT;
}

// Geometry-aware scalar decoder used for odd/tail geometry and as the scalar
// reference for every stream (also covers groups that are not complete).
template <bool NV12>
int decode_420_scalar_generic(const HeaderInfo& hi, const uint8_t*& p, const uint8_t* end, uint8_t* dst) {
    const uint32_t W = hi.width;
    const uint32_t H = hi.height;
    const uint32_t cw = (W + 1u) / 2u;
    const uint32_t ch = (H + 1u) / 2u;
    uint8_t* const yp = dst;
    uint8_t* const up = dst + (size_t)W * (size_t)H;
    uint8_t* const vp = NV12 ? nullptr : (up + (size_t)cw * (size_t)ch);
    const uint32_t groups_x = (W + 31u) / 32u;
    const bool grouped = hi.mode != MODE_BASE;
    const bool groupraw = hi.mode == MODE_SHARED_RAW;
    for (uint32_t gy = 0; gy < ch; ++gy) {
        uint8_t lY0 = 0, lY1 = 0, lU = 0, lV = 0;
        const uint32_t y0 = gy * 2u;
        const bool lower = (y0 + 1u < H);
        uint8_t* const row0 = yp + (size_t)y0 * W;
        uint8_t* const row1 = lower ? (yp + (size_t)(y0 + 1u) * W) : nullptr;
        uint8_t* const urow = NV12 ? (up + (size_t)gy * (size_t)cw * 2u) : (up + (size_t)gy * cw);
        uint8_t* const vrow = NV12 ? nullptr : (vp + (size_t)gy * cw);
        for (uint32_t gx = 0; gx < groups_x; ++gx) {
            const uint32_t x0 = gx * 32u;
            const uint32_t x1 = x0 + 16u;
            const uint32_t l0 = (W - x0 > 16u) ? 16u : (W - x0);
            const uint32_t l1 = (x1 < W) ? ((W - x1 > 16u) ? 16u : (W - x1)) : 0u;
            const uint32_t cx = gx * 16u;
            const uint32_t lc = (cx < cw) ? ((cw - cx > 16u) ? 16u : (cw - cx)) : 0u;
            const bool complete = (l0 == 16u && l1 == 16u && lower && lc == 16u);
            if (grouped && complete) {
                int e = groupraw
                    ? decode_group_scalar<NV12, true>(p, end, row0 + x0, row1 + x0, cx, lY0, lY1, lU, lV, urow, vrow)
                    : decode_group_scalar<NV12, false>(p, end, row0 + x0, row1 + x0, cx, lY0, lY1, lU, lV, urow, vrow);
                if (e != DEC_OK) return e;
                continue;
            }
            int e;
            // top row, left then right
            if (l0 == 16u) { e = decode_block_scalar(p, end, lY0, row0 + x0); if (e != DEC_OK) return e; }
            else { e = read_raw_len(p, end, l0, lY0, row0 + x0); if (e != DEC_OK) return e; }
            if (l1 == 16u) { e = decode_block_scalar(p, end, lY0, row0 + x1); if (e != DEC_OK) return e; }
            else if (l1 != 0u) { e = read_raw_len(p, end, l1, lY0, row0 + x1); if (e != DEC_OK) return e; }
            if (lower) {
                if (l0 == 16u) { e = decode_block_scalar(p, end, lY1, row1 + x0); if (e != DEC_OK) return e; }
                else { e = read_raw_len(p, end, l0, lY1, row1 + x0); if (e != DEC_OK) return e; }
                if (l1 == 16u) { e = decode_block_scalar(p, end, lY1, row1 + x1); if (e != DEC_OK) return e; }
                else if (l1 != 0u) { e = read_raw_len(p, end, l1, lY1, row1 + x1); if (e != DEC_OK) return e; }
            }
            if (lc != 0u) {
                alignas(16) uint8_t ub[16];
                alignas(16) uint8_t vb[16];
                if (lc == 16u) {
                    e = decode_block_scalar(p, end, lU, ub); if (e != DEC_OK) return e;
                    e = decode_block_scalar(p, end, lV, vb); if (e != DEC_OK) return e;
                } else {
                    e = read_raw_len(p, end, lc, lU, ub); if (e != DEC_OK) return e;
                    e = read_raw_len(p, end, lc, lV, vb); if (e != DEC_OK) return e;
                }
                store_uv_scalar(NV12, urow, vrow, cx, ub, vb, lc);
            }
        }
    }
    return DEC_OK;
}

#if defined(__SSE2__)
namespace simd {

QNS_ALWAYS_INLINE __m128i ld(const uint8_t* p) { return _mm_loadu_si128(reinterpret_cast<const __m128i*>(p)); }
QNS_ALWAYS_INLINE void st(uint8_t* p, __m128i v) { _mm_storeu_si128(reinterpret_cast<__m128i*>(p), v); }
QNS_ALWAYS_INLINE __m128i bcast(uint8_t v) { return _mm_set1_epi8((char)v); }
QNS_ALWAYS_INLINE int last_byte(__m128i x) { return _mm_cvtsi128_si32(_mm_srli_si128(x, 15)); }

QNS_ALWAYS_INLINE __m128i finish_value(__m128i x, __m128i leftv) {
    x = _mm_add_epi8(x, _mm_slli_si128(x, 1));
    x = _mm_add_epi8(x, _mm_slli_si128(x, 2));
    x = _mm_add_epi8(x, _mm_slli_si128(x, 4));
    x = _mm_add_epi8(x, _mm_slli_si128(x, 8));
    return _mm_add_epi8(x, leftv);
}
QNS_ALWAYS_INLINE __m128i finish_store(__m128i x, __m128i leftv, uint8_t* out) {
    x = finish_value(x, leftv);
    st(out, x);
    return x;
}

QNS_ALWAYS_INLINE __m128i expand4(const uint8_t* p) {
    const __m128i v = _mm_loadl_epi64(reinterpret_cast<const __m128i*>(p));
    const __m128i m = _mm_set1_epi8(0x0F);
    const __m128i lo = _mm_and_si128(v, m);
    const __m128i hi = _mm_and_si128(_mm_srli_epi16(v, 4), m);
    __m128i x = _mm_unpacklo_epi8(lo, hi);
    const __m128i s8 = _mm_set1_epi8(0x08);
    x = _mm_sub_epi8(_mm_xor_si128(x, s8), s8);
    return x;
}

struct Tables2 {
    uint32_t lut2[256];
    Tables2() {
        for (uint32_t x = 0; x < 256u; ++x) {
            uint32_t r = 0;
            for (int i = 0; i < 4; ++i) {
                const uint32_t v = (x >> (2 * i)) & 3u;
                const int sv = (v >= 2u) ? (int)v - 4 : (int)v;
                r |= (uint32_t)(uint8_t)(int8_t)sv << (8 * i);
            }
            lut2[x] = r;
        }
    }
};
inline const Tables2& tables2() { static const Tables2 t; return t; }

QNS_ALWAYS_INLINE __m128i expand2(const uint8_t* p) {
    uint32_t w;
    std::memcpy(&w, p, 4);
    const uint32_t* lut = tables2().lut2;
    const uint64_t lo = (uint64_t)lut[w & 255u] | ((uint64_t)lut[(w >> 8) & 255u] << 32);
    const uint64_t hi = (uint64_t)lut[(w >> 16) & 255u] | ((uint64_t)lut[(w >> 24) & 255u] << 32);
    return _mm_set_epi64x((long long)hi, (long long)lo);
}

QNS_ALWAYS_INLINE void interleave_uv(const uint8_t* ub, const uint8_t* vb, uint8_t* out) {
    const __m128i a = ld(ub);
    const __m128i b = ld(vb);
    st(out, _mm_unpacklo_epi8(a, b));
    st(out + 16, _mm_unpackhi_epi8(a, b));
}

// One tag-led block with no bounds checks; the caller guarantees >= 17 bytes
// remain (tag + worst-case 16-byte payload).
QNS_ALWAYS_INLINE int block_any(const uint8_t*& p, uint8_t* out, uint8_t& left) {
    const uint8_t tag = *p++;
    if (tag == TAG_DIFF4) {
        const __m128i x = finish_store(expand4(p), bcast(left), out);
        left = (uint8_t)last_byte(x);
        p += 8u;
        return DEC_OK;
    }
    if (tag == TAG_RAW) {
        const __m128i x = ld(p);
        st(out, x);
        left = (uint8_t)last_byte(x);
        p += 16u;
        return DEC_OK;
    }
    if (tag == TAG_RUN) {
        st(out, bcast(left));
        return DEC_OK;
    }
    if (tag == TAG_DIFF2) {
        const __m128i x = finish_store(expand2(p), bcast(left), out);
        left = (uint8_t)last_byte(x);
        p += 4u;
        return DEC_OK;
    }
    return DEC_ERR_CORRUPT;
}

}  // namespace simd

template <bool NV12, int MODE>
int decode_420_full_simd(const uint8_t*& p, const uint8_t* end, uint8_t* dst, uint32_t W, uint32_t H) {
    const uint32_t cw = W / 2u;
    const uint32_t ch = H / 2u;
    const uint32_t groups_x = W / 32u;
    uint8_t* const yp = dst;
    uint8_t* const up = dst + (size_t)W * (size_t)H;
    uint8_t* const vp = NV12 ? nullptr : (up + (size_t)cw * (size_t)ch);
    const bool groupraw_enabled = (MODE == MODE_SHARED_RAW);
    for (uint32_t gy = 0; gy < ch; ++gy) {
        uint8_t lY0 = 0, lY1 = 0, lU = 0, lV = 0;
        uint8_t* const row0 = yp + (size_t)(2u * gy) * W;
        uint8_t* const row1 = row0 + W;
        uint8_t* const urow = NV12 ? (up + (size_t)gy * (size_t)cw * 2u) : (up + (size_t)gy * cw);
        uint8_t* const vrow = NV12 ? nullptr : (vp + (size_t)gy * cw);
        for (uint32_t gx = 0; gx < groups_x; ++gx) {
            const uint32_t x0 = gx * 32u;
            const uint32_t cx = gx * 16u;
            uint8_t* const r0 = row0 + x0;
            uint8_t* const r1 = row1 + x0;
            if (MODE == MODE_BASE) {
                if (__builtin_expect((size_t)(end - p) >= 6u * 17u, 1)) {
                    int e;
                    e = simd::block_any(p, r0, lY0); if (e != DEC_OK) return e;
                    e = simd::block_any(p, r0 + 16u, lY0); if (e != DEC_OK) return e;
                    e = simd::block_any(p, r1, lY1); if (e != DEC_OK) return e;
                    e = simd::block_any(p, r1 + 16u, lY1); if (e != DEC_OK) return e;
                    if (NV12) {
                        alignas(16) uint8_t ub[16];
                        alignas(16) uint8_t vb[16];
                        e = simd::block_any(p, ub, lU); if (e != DEC_OK) return e;
                        e = simd::block_any(p, vb, lV); if (e != DEC_OK) return e;
                        simd::interleave_uv(ub, vb, urow + (size_t)cx * 2u);
                    } else {
                        e = simd::block_any(p, urow + cx, lU); if (e != DEC_OK) return e;
                        e = simd::block_any(p, vrow + cx, lV); if (e != DEC_OK) return e;
                    }
                } else {
                    uint8_t l0 = lY0, l1v = lY1, lu = lU, lv = lV;
                    int e;
                    e = decode_block_scalar_slow(p, end, l0, r0); if (e != DEC_OK) return e;
                    e = decode_block_scalar_slow(p, end, l0, r0 + 16u); if (e != DEC_OK) return e;
                    e = decode_block_scalar_slow(p, end, l1v, r1); if (e != DEC_OK) return e;
                    e = decode_block_scalar_slow(p, end, l1v, r1 + 16u); if (e != DEC_OK) return e;
                    if (NV12) {
                        alignas(16) uint8_t ub[16];
                        alignas(16) uint8_t vb[16];
                        e = decode_block_scalar_slow(p, end, lu, ub); if (e != DEC_OK) return e;
                        e = decode_block_scalar_slow(p, end, lv, vb); if (e != DEC_OK) return e;
                        store_uv_scalar(true, urow, vrow, cx, ub, vb, 16u);
                    } else {
                        e = decode_block_scalar_slow(p, end, lu, urow + cx); if (e != DEC_OK) return e;
                        e = decode_block_scalar_slow(p, end, lv, vrow + cx); if (e != DEC_OK) return e;
                    }
                    lY0 = l0; lY1 = l1v; lU = lu; lV = lv;
                }
                continue;
            }
            // Grouped modes (N = 6): fast path needs room for one group header
            // plus six worst-case per-block records (1 + 6*17 = 103 bytes).
            if (__builtin_expect((size_t)(end - p) < 103u, 0)) {
                int e = groupraw_enabled
                    ? decode_group_scalar<NV12, true>(p, end, r0, r1, cx, lY0, lY1, lU, lV, urow, vrow)
                    : decode_group_scalar<NV12, false>(p, end, r0, r1, cx, lY0, lY1, lU, lV, urow, vrow);
                if (e != DEC_OK) return e;
                continue;
            }
            const uint8_t gh = *p++;
            if (gh == GROUP_DIFF4) {
                __m128i o;
                o = simd::finish_store(simd::expand4(p), simd::bcast(lY0), r0); lY0 = (uint8_t)simd::last_byte(o); p += 8u;
                o = simd::finish_store(simd::expand4(p), simd::bcast(lY0), r0 + 16u); lY0 = (uint8_t)simd::last_byte(o); p += 8u;
                o = simd::finish_store(simd::expand4(p), simd::bcast(lY1), r1); lY1 = (uint8_t)simd::last_byte(o); p += 8u;
                o = simd::finish_store(simd::expand4(p), simd::bcast(lY1), r1 + 16u); lY1 = (uint8_t)simd::last_byte(o); p += 8u;
                if (NV12) {
                    const __m128i ux = simd::finish_value(simd::expand4(p), simd::bcast(lU)); lU = (uint8_t)simd::last_byte(ux); p += 8u;
                    const __m128i vx = simd::finish_value(simd::expand4(p), simd::bcast(lV)); lV = (uint8_t)simd::last_byte(vx); p += 8u;
                    uint8_t* const o2 = urow + (size_t)cx * 2u;
                    simd::st(o2, _mm_unpacklo_epi8(ux, vx));
                    simd::st(o2 + 16u, _mm_unpackhi_epi8(ux, vx));
                } else {
                    o = simd::finish_store(simd::expand4(p), simd::bcast(lU), urow + cx); lU = (uint8_t)simd::last_byte(o); p += 8u;
                    o = simd::finish_store(simd::expand4(p), simd::bcast(lV), vrow + cx); lV = (uint8_t)simd::last_byte(o); p += 8u;
                }
                continue;
            }
            if (gh == GROUP_MIXED) {
                int e;
                e = simd::block_any(p, r0, lY0); if (e != DEC_OK) return e;
                e = simd::block_any(p, r0 + 16u, lY0); if (e != DEC_OK) return e;
                e = simd::block_any(p, r1, lY1); if (e != DEC_OK) return e;
                e = simd::block_any(p, r1 + 16u, lY1); if (e != DEC_OK) return e;
                if (NV12) {
                    alignas(16) uint8_t ub[16];
                    alignas(16) uint8_t vb[16];
                    e = simd::block_any(p, ub, lU); if (e != DEC_OK) return e;
                    e = simd::block_any(p, vb, lV); if (e != DEC_OK) return e;
                    simd::interleave_uv(ub, vb, urow + (size_t)cx * 2u);
                } else {
                    e = simd::block_any(p, urow + cx, lU); if (e != DEC_OK) return e;
                    e = simd::block_any(p, vrow + cx, lV); if (e != DEC_OK) return e;
                }
                continue;
            }
            if (groupraw_enabled && gh == GROUP_RAW) {
                __m128i o = simd::ld(p); simd::st(r0, o); lY0 = (uint8_t)simd::last_byte(o); p += 16u;
                o = simd::ld(p); simd::st(r0 + 16u, o); lY0 = (uint8_t)simd::last_byte(o); p += 16u;
                o = simd::ld(p); simd::st(r1, o); lY1 = (uint8_t)simd::last_byte(o); p += 16u;
                o = simd::ld(p); simd::st(r1 + 16u, o); lY1 = (uint8_t)simd::last_byte(o); p += 16u;
                if (NV12) {
                    alignas(16) uint8_t ub[16];
                    alignas(16) uint8_t vb[16];
                    o = simd::ld(p); simd::st(ub, o); lU = (uint8_t)simd::last_byte(o); p += 16u;
                    o = simd::ld(p); simd::st(vb, o); lV = (uint8_t)simd::last_byte(o); p += 16u;
                    simd::interleave_uv(ub, vb, urow + (size_t)cx * 2u);
                } else {
                    o = simd::ld(p); simd::st(urow + cx, o); lU = (uint8_t)simd::last_byte(o); p += 16u;
                    o = simd::ld(p); simd::st(vrow + cx, o); lV = (uint8_t)simd::last_byte(o); p += 16u;
                }
                continue;
            }
            return DEC_ERR_CORRUPT;
        }
    }
    return DEC_OK;
}
#endif  // __SSE2__

template <bool NV12>
int decode_420_impl(const uint8_t* src, size_t src_size, uint8_t* dst, size_t dst_size,
                    uint32_t W, uint32_t H, int unpack) {
    if (unpack != UNPACK_SCALAR && unpack != UNPACK_SIMD) return DEC_ERR_UNSUPPORTED;
    HeaderInfo hi;
    int e = parse_header(src, src_size, &hi);
    if (e != DEC_OK) return e;
    if (W != hi.width || H != hi.height) return DEC_ERR_DIMENSION;
    if (!dst) return DEC_ERR_ARGUMENT;
    const uint32_t cw = (W + 1u) / 2u;
    const uint32_t ch = (H + 1u) / 2u;
    const uint64_t need64 = (uint64_t)W * H + 2ULL * cw * ch;
    if (need64 > (uint64_t)(size_t)-1) return DEC_ERR_DIMENSION;
    if (dst_size < (size_t)need64) return DEC_ERR_CAPACITY;
    const uint8_t* p = src + kHeaderSize;
    const uint8_t* const end = src + src_size;
#if defined(__SSE2__)
    if (unpack == UNPACK_SIMD && (W % 32u == 0u) && ((H & 1u) == 0u)) {
        if (hi.mode == MODE_BASE) e = decode_420_full_simd<NV12, MODE_BASE>(p, end, dst, W, H);
        else if (hi.mode == MODE_SHARED) e = decode_420_full_simd<NV12, MODE_SHARED>(p, end, dst, W, H);
        else e = decode_420_full_simd<NV12, MODE_SHARED_RAW>(p, end, dst, W, H);
        if (e != DEC_OK) return e;
        return (p == end) ? DEC_OK : DEC_ERR_TRAILING;
    }
#endif
    e = decode_420_scalar_generic<NV12>(hi, p, end, dst);
    if (e != DEC_OK) return e;
    return (p == end) ? DEC_OK : DEC_ERR_TRAILING;
}

inline int decode_nv12(const uint8_t* src, size_t src_size, uint8_t* dst, size_t dst_size,
                       uint32_t W, uint32_t H, int unpack) {
    return decode_420_impl<true>(src, src_size, dst, dst_size, W, H, unpack);
}
inline int decode_i420(const uint8_t* src, size_t src_size, uint8_t* dst, size_t dst_size,
                       uint32_t W, uint32_t H, int unpack) {
    return decode_420_impl<false>(src, src_size, dst, dst_size, W, H, unpack);
}

}  // namespace qnshared

#endif  // QN_SHARED_DECODE_HPP
