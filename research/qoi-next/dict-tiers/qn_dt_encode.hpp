// QOI Next dict-tiers {2,4}/{2,4,5} 4:2:0 encoder (experimental).
// Derived from the tiers-fast encoder's baseline policy but written as a
// standalone strict append-only encoder for the dictionary study:
//   * tag set RUN(0x00) / DIFF2(0x01) / DIFF4(0x02) / DIFF5(0x07) /
//     RAW(0x03) / INDEX(0x40..0x7F), 16-sample full blocks, raw short tails;
//     policy {2,4} keeps dict-opt's baseline tag set (flags 4/5/6/0x805);
//     policy {2,4,5} adds DIFF5 (10 B payload) and flag bit 10 (0x400);
//   * 4:2:0 NV12 / I420, LEFT prediction, alpha=0, single Slice, 32 B header;
//   * header total_tags is computed up front from the geometry (number of full
//     blocks), so the encoder never writes into the header again: output is
//     append-only, one forward pass over the input, no re-run, no read-back.
//
// Dictionary modes match the decoder:
//   DICT_NONE, DICT_DIRECT_FNV (prototype FNV-1a slot), DICT_FIFO (ring),
//   DICT_DIRECT_FAST (shared qn_dt_hash.hpp slot; flags 0x800|5 = 2053).
// FIFO lookup strategies (encoder only; stream format identical):
//   FIFO_LINEAR       baseline linear scan of 64 slots (reference)
//   FIFO_HASH128      128 one-way buckets -> slot id, content validated
//   FIFO_HASH256      256 one-way buckets -> slot id, content validated
//   FIFO_HASH256_2WAY 256 two-way MRU buckets -> slot ids, content validated
// A bucket entry is only a hint: every hit verifies st.valid[slot] and the 16
// slot bytes.  A slot overwritten by the ring yields a content mismatch
// (miss), never a wrong INDEX.  Misses are safe: the block is emitted as
// DIFF/RAW and written at the FIFO write pointer.
#ifndef QN_DT_ENCODE_HPP
#define QN_DT_ENCODE_HPP

#include <cstddef>
#include <cstdint>
#include <cstring>

#include "qn_dt_decode.hpp"
#include "qn_dt_hash.hpp"

#if defined(QNDT_ENC_TRACE)
extern "C" void qndt_enc_trace_span(const uint8_t* p, size_t n);
#define QNDT_ENC_TRACE_SPAN(p, n) qndt_enc_trace_span((p), (n))
#else
#define QNDT_ENC_TRACE_SPAN(p, n) ((void)0)
#endif

namespace qndt {

enum FifoLookupKind {
    FIFO_LINEAR = 0,
    FIFO_HASH128 = 1,
    FIFO_HASH256 = 2,
    FIFO_HASH256_2WAY = 3
};

inline const char* fifo_lookup_name(int k) {
    switch (k) {
    case FIFO_LINEAR: return "linear";
    case FIFO_HASH128: return "hash128";
    case FIFO_HASH256: return "hash256";
    case FIFO_HASH256_2WAY: return "hash256x2";
    default: return "unknown";
    }
}

// Statistics from the encoder (optional; timing calls pass STATS=false so the
// counters do not perturb the measured instructions).
struct EncStats {
    uint64_t full_blocks = 0;   // full 16-sample blocks (= total_tags)
    uint64_t run = 0, index = 0, diff2 = 0, diff4 = 0, diff5 = 0, raw = 0;
    uint64_t tail_blocks = 0, tail_samples = 0;
    uint64_t lookups = 0;       // non-RUN full blocks presented to the dictionary
    uint64_t content_checks = 0; // slot/bucket entries whose 16 bytes were compared
    uint64_t slot_conflict = 0; // DIRECT: lookup slot valid but holding a different block
    uint64_t stale_entries = 0; // FIFO hash: bucket entry pointed to different content
    uint64_t empty_misses = 0;  // FIFO hash: bucket had no recorded entry
    uint64_t overwrites = 0;    // dictionary writes replacing a valid different block
};

namespace detail {

static const uint8_t DT_TAG_RUN = 0x00u;
static const uint8_t DT_TAG_DIFF2 = 0x01u;
static const uint8_t DT_TAG_DIFF4 = 0x02u;
static const uint8_t DT_TAG_RAW = 0x03u;
static const uint8_t DT_TAG_DIFF5 = 0x07u;
static const uint8_t DT_TAG_INDEX_BASE = 0x40u;

inline void dt_put32le(uint8_t* p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu);
    p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

// Host-word load used only for the RUN equality test (x86-64/aarch64 are
// little-endian; byte-order-independent hash loading lives in qn_dt_hash.hpp).
inline uint64_t enc_ld64(const uint8_t* p) {
    uint64_t v;
    std::memcpy(&v, p, sizeof v);
    return v;
}

inline void dt_put64le(uint8_t* p, uint64_t v) {
    for (int i = 0; i < 8; ++i) p[i] = (uint8_t)((v >> (8 * i)) & 0xFFu);
}

struct EncState {
    alignas(16) uint8_t dict[64][16];
    uint8_t valid[64];
    uint8_t wptr;
    // Encoder-only FIFO lookup hints (never part of the stream):
    //   b1[b]    one-way bucket -> slot id (0xFF = never written)
    //   b2[b][0] most recent slot id for the two-way bucket, [1] the previous.
    uint8_t b1[256];
    uint8_t b2[256][2];
    uint32_t tags;
    EncStats stats;
};

inline void enc_state_init(EncState& st) {
    std::memset(st.dict, 0, sizeof st.dict);
    std::memset(st.valid, 0, sizeof st.valid);
    st.wptr = 0u;
    std::memset(st.b1, 0xFF, sizeof st.b1);
    std::memset(st.b2, 0xFF, sizeof st.b2);
    st.tags = 0u;
    st.stats = EncStats();
}

inline void enc_write_header(uint8_t* dst, uint32_t model, uint32_t sampling,
                             uint32_t W, uint32_t H, uint32_t flags, uint32_t total_tags) {
    std::memset(dst, 0, 32u);
    dst[0] = 'Q'; dst[1] = 'N'; dst[2] = 'X'; dst[3] = 'T';
    dst[4] = 1u; dst[5] = (uint8_t)model; dst[6] = (uint8_t)sampling; dst[7] = 0u;
    dt_put32le(dst + 8, W);
    dt_put32le(dst + 12, H);
    dt_put32le(dst + 16, flags);
    dt_put32le(dst + 24, total_tags);
}

// Number of 16-sample full blocks in a 4:2:0 frame (equals total_tags).
inline uint64_t full_blocks_420(uint32_t W, uint32_t H) {
    const uint32_t cw = (W + 1u) / 2u;
    const uint32_t ch = (H + 1u) / 2u;
    return (uint64_t)H * (uint64_t)(W / 16u) + 2u * (uint64_t)ch * (uint64_t)(cw / 16u);
}

inline size_t enc_bound_420(uint32_t W, uint32_t H) {
    const uint32_t cw = (W + 1u) / 2u;
    const uint32_t ch = (H + 1u) / 2u;
    const size_t samples = (size_t)W * (size_t)H + 2u * (size_t)cw * (size_t)ch;
    const size_t full = (size_t)H * (size_t)(W / 16u) + 2u * (size_t)ch * (size_t)(cw / 16u);
    return 32u + samples + full + 8u;
}

// ----- payload emitters ----------------------------------------------------

QNDT_ALWAYS_INLINE void emit_diff2_scalar(const uint8_t* vals, uint8_t left, uint8_t*& out) {
    uint32_t w = 0;
    uint8_t prev = left;
    for (int i = 0; i < 16; ++i) {
        const uint8_t db = (uint8_t)(vals[i] - prev);
        w |= (uint32_t)(db & 3u) << (2 * i);
        prev = vals[i];
    }
    out[0] = DT_TAG_DIFF2;
    dt_put32le(out + 1, w);
    out += 5u;
}

// Scalar DIFF5 payload writer: 16 signed 5-bit residuals (two's complement,
// low 5 bits of the byte residual) packed LSB-first starting at out[1]; total
// tag + payload = 11 bytes.  Byte-compatible with tiers-fast / lean-hot.
QNDT_ALWAYS_INLINE void emit_diff5_bits(const uint8_t* res, uint8_t*& out) {
    uint64_t acc = 0;
    int bits = 0;
    uint8_t* q = out + 1;
    for (int i = 0; i < 16; ++i) {
        acc |= (uint64_t)(res[i] & 31u) << bits;
        bits += 5;
        while (bits >= 8) {
            *q++ = (uint8_t)acc;
            acc >>= 8;
            bits -= 8;
        }
    }
    if (bits) *q++ = (uint8_t)acc;
    out = q;
}

#if defined(__SSE2__)
// SSE2 DIFF5: residuals already live in the 16-byte register; store them to a
// small aligned stack buffer and run the exact scalar LSB-first bit packer.
// Fits the RAX/RDX 64-bit accumulator; 16*5 = 80 bits = 10 payload bytes.
QNDT_ALWAYS_INLINE void emit_diff5_sse2(__m128i res, uint8_t*& out) {
    alignas(16) uint8_t r[16];
    _mm_store_si128(reinterpret_cast<__m128i*>(r), res);
    out[0] = DT_TAG_DIFF5;
    emit_diff5_bits(r, out);
}
#endif

QNDT_ALWAYS_INLINE void emit_diff4_scalar(const uint8_t* vals, uint8_t left, uint8_t*& out) {
    uint8_t payload[8] = {0, 0, 0, 0, 0, 0, 0, 0};
    uint8_t prev = left;
    for (int i = 0; i < 16; ++i) {
        const uint8_t db = (uint8_t)(vals[i] - prev);
        payload[i >> 1] |= (uint8_t)((db & 15u) << (4 * (i & 1)));
        prev = vals[i];
    }
    out[0] = DT_TAG_DIFF4;
    std::memcpy(out + 1, payload, 8u);
    out += 9u;
}

#if defined(__SSE2__)
// Pack 16 signed residual bytes (res & 3) into the 32-bit little-endian
// DIFF2 payload word w = sum_i ((res[i] & 3) << (2*i)).
//   nib[j]  = res[2j]&3 | (res[2j+1]&3)<<2          (pmaddwd-free, shifts)
//   weighted lanes j = nib[j] << (4*(j&3))
//   madd(ones) sums lane pairs -> 4 dwords; add the (1,0,3,2) shuffle to get
//   the low 16-bit word in lane 0 and the high 16-bit word in lane 2.
QNDT_ALWAYS_INLINE void emit_diff2_sse2(__m128i res, uint8_t*& out) {
    const __m128i m = _mm_and_si128(res, _mm_set1_epi8(3));
    const __m128i lo = _mm_and_si128(m, _mm_set1_epi16(0x00FF));
    const __m128i hi = _mm_srli_epi16(m, 8);
    const __m128i nib = _mm_or_si128(lo, _mm_slli_epi16(hi, 2));
    const __m128i wt = _mm_setr_epi16(1, 16, 256, 4096, 1, 16, 256, 4096);
    const __m128i weighted = _mm_mullo_epi16(nib, wt);
    const __m128i p = _mm_madd_epi16(weighted, _mm_set1_epi16(1));
    const __m128i q = _mm_add_epi32(p, _mm_shuffle_epi32(p, _MM_SHUFFLE(2, 3, 0, 1)));
    const uint32_t lo16 = (uint32_t)_mm_cvtsi128_si32(q) & 0xFFFFu;
    const uint32_t hi16 = (uint32_t)_mm_cvtsi128_si32(_mm_srli_si128(q, 8)) & 0xFFFFu;
    out[0] = DT_TAG_DIFF2;
    dt_put32le(out + 1, lo16 | (hi16 << 16));
    out += 5u;
}

QNDT_ALWAYS_INLINE void emit_diff4_sse2(__m128i res, uint8_t*& out) {
    const __m128i lo = _mm_and_si128(res, _mm_set1_epi16(0x000F));
    const __m128i hi = _mm_and_si128(_mm_srli_epi16(res, 4), _mm_set1_epi16(0x00F0));
    const __m128i packed = _mm_packus_epi16(_mm_or_si128(lo, hi), _mm_setzero_si128());
    const uint64_t w4 = (uint64_t)_mm_cvtsi128_si64(packed);
    out[0] = DT_TAG_DIFF4;
    // Two explicit 32-bit little-endian stores: GCC does not fold a naive
    // 8-byte shift loop into one store (it measured ~40 instructions/block).
    dt_put32le(out + 1, (uint32_t)w4);
    dt_put32le(out + 5, (uint32_t)(w4 >> 32));
    out += 9u;
}
#endif

// ----- encoder-only FIFO lookup index -------------------------------------
// Returns a slot with content equal to vals, or -1.  Every candidate is
// validated with st.valid[s] && memcmp(dict[s], vals, 16) == 0: a bucket entry
// is only a hint, so stale (ring-overwritten) or colliding entries are misses.
template <int FIDX, bool STATS>
QNDT_ALWAYS_INLINE int fifo_lookup(EncState& st, const uint8_t* vals) {
    if (FIDX == FIFO_LINEAR) {
        for (uint32_t s = 0; s < 64u; ++s) {
            if (!st.valid[s]) continue;
            if (STATS) st.stats.content_checks++;
            if (std::memcmp(st.dict[s], vals, 16u) == 0) return (int)s;
        }
        return -1;
    }
    const uint64_t h = dt_hash_block64(vals);
    if (FIDX == FIFO_HASH128 || FIDX == FIFO_HASH256) {
        const uint32_t mask = (FIDX == FIFO_HASH128) ? 127u : 255u;
        const uint32_t s = st.b1[h & mask];
        if (s >= 64u) {
            if (STATS) st.stats.empty_misses++;
            return -1;
        }
        if (STATS) st.stats.content_checks++;
        if (st.valid[s] && std::memcmp(st.dict[s], vals, 16u) == 0) return (int)s;
        if (STATS) st.stats.stale_entries++;
        return -1;
    }
    const uint32_t b = (uint32_t)(h & 255u);
    const uint32_t s0 = st.b2[b][0];
    const uint32_t s1 = st.b2[b][1];
    if (s0 < 64u) {
        if (STATS) st.stats.content_checks++;
        if (st.valid[s0] && std::memcmp(st.dict[s0], vals, 16u) == 0) return (int)s0;
        if (s1 < 64u) {
            if (STATS) st.stats.content_checks++;
            if (st.valid[s1] && std::memcmp(st.dict[s1], vals, 16u) == 0) return (int)s1;
        }
        if (STATS) {
            st.stats.stale_entries++;
            if (s1 < 64u) st.stats.stale_entries++;
        }
        return -1;
    }
    if (STATS) st.stats.empty_misses++;
    return -1;
}

template <int FIDX, bool STATS>
QNDT_ALWAYS_INLINE void fifo_write(EncState& st, const uint8_t* vals) {
    const uint32_t s = st.wptr;
    st.wptr = (uint8_t)((s + 1u) & 63u);
    if (STATS && st.valid[s] && std::memcmp(st.dict[s], vals, 16u) != 0) st.stats.overwrites++;
    std::memcpy(st.dict[s], vals, 16u);
    st.valid[s] = 1u;
    if (FIDX == FIFO_LINEAR) return;
    const uint64_t h = dt_hash_block64(vals);
    if (FIDX == FIFO_HASH128) { st.b1[h & 127u] = (uint8_t)s; return; }
    if (FIDX == FIFO_HASH256) { st.b1[h & 255u] = (uint8_t)s; return; }
    const uint32_t b = (uint32_t)(h & 255u);
    st.b2[b][1] = st.b2[b][0];
    st.b2[b][0] = (uint8_t)s;
}

// Scalar residual classifier + emitter (used by the SIMD=false cross-check
// path and by non-SSE2 builds).  Residuals are int8(vals[i] - prev) mod 256.
template <bool STATS, int POLICY>
QNDT_ALWAYS_INLINE void emit_diff_scalar_common(EncState& st, const uint8_t* vals,
                                               uint8_t left, uint8_t*& out) {
    bool can2 = true, can4 = true, can5 = true;
    uint8_t prev = left;
    for (int i = 0; i < 16; ++i) {
        const uint8_t rb = (uint8_t)(vals[i] - prev);
        prev = vals[i];
        const int r = (int)(int8_t)rb;
        if (r < -2 || r > 1) can2 = false;
        if (r < -8 || r > 7) can4 = false;
        if (r < -16 || r > 15) can5 = false;
    }
    if (can2) {
        emit_diff2_scalar(vals, left, out);
        if (STATS) st.stats.diff2++;
    } else if (can4) {
        emit_diff4_scalar(vals, left, out);
        if (STATS) st.stats.diff4++;
    } else if (POLICY == POLICY_2_4_5 && can5) {
        uint8_t res[16];
        prev = left;
        for (int i = 0; i < 16; ++i) { res[i] = (uint8_t)(vals[i] - prev); prev = vals[i]; }
        out[0] = DT_TAG_DIFF5;
        emit_diff5_bits(res, out);
        if (STATS) st.stats.diff5++;
    } else {
        out[0] = DT_TAG_RAW;
        std::memcpy(out + 1, vals, 16u);
        out += 17u;
        if (STATS) st.stats.raw++;
    }
}

// ----- block encoder -------------------------------------------------------
template <int DICT, int FIDX, bool STATS, bool SIMD, int POLICY>
QNDT_ALWAYS_INLINE void enc_block(EncState& st, const uint8_t* vals, uint32_t len,
                                 uint8_t& left, uint8_t*& out) {
    uint8_t* const span_start = out;
    (void)span_start;
    if (len < 16u) {
        std::memcpy(out, vals, len);
        out += len;
        left = vals[len - 1u];
        if (STATS) { st.stats.tail_blocks++; st.stats.tail_samples += len; }
        QNDT_ENC_TRACE_SPAN(span_start, (size_t)(out - span_start));
        return;
    }
    if (STATS) st.stats.full_blocks++;
    st.tags++;
    {
        const uint64_t lb = 0x0101010101010101ULL * (uint64_t)left;
        if (enc_ld64(vals) == lb && enc_ld64(vals + 8) == lb) {
            *out++ = DT_TAG_RUN;
            if (STATS) st.stats.run++;
            QNDT_ENC_TRACE_SPAN(span_start, 1u);
            return;
        }
    }
    if (DICT != DICT_NONE) {
        if (STATS) st.stats.lookups++;
        int hit = -1;
        if (DICT == DICT_DIRECT_FNV) {
            const uint32_t slot = fnv_slot(vals);
            if (st.valid[slot]) {
                if (std::memcmp(st.dict[slot], vals, 16u) == 0) hit = (int)slot;
                else if (STATS) st.stats.slot_conflict++;
            }
        } else if (DICT == DICT_DIRECT_FAST) {
            const uint32_t slot = dt_hash_slot(vals);
            if (st.valid[slot]) {
                if (std::memcmp(st.dict[slot], vals, 16u) == 0) hit = (int)slot;
                else if (STATS) st.stats.slot_conflict++;
            }
        } else {
            hit = fifo_lookup<FIDX, STATS>(st, vals);
        }
        if (hit >= 0) {
            *out++ = (uint8_t)(DT_TAG_INDEX_BASE + (uint32_t)hit);
            left = vals[15];
            if (STATS) st.stats.index++;
            QNDT_ENC_TRACE_SPAN(span_start, 1u);
            return;
        }
    }
    if (SIMD) {
#if defined(__SSE2__)
        const __m128i v = _mm_loadu_si128(reinterpret_cast<const __m128i*>(vals));
        __m128i prevv = _mm_slli_si128(v, 1);
        prevv = _mm_or_si128(prevv, _mm_cvtsi32_si128((int)left));
        const __m128i res = _mm_sub_epi8(v, prevv);
        const __m128i hi1 = _mm_cmpgt_epi8(res, _mm_set1_epi8(1));
        const __m128i lo1 = _mm_cmpgt_epi8(_mm_set1_epi8(-2), res);
        if (_mm_movemask_epi8(_mm_or_si128(hi1, lo1)) == 0) {
            emit_diff2_sse2(res, out);
            if (STATS) st.stats.diff2++;
        } else {
            const __m128i hi4 = _mm_cmpgt_epi8(res, _mm_set1_epi8(7));
            const __m128i lo4 = _mm_cmpgt_epi8(_mm_set1_epi8(-8), res);
            if (_mm_movemask_epi8(_mm_or_si128(hi4, lo4)) == 0) {
                emit_diff4_sse2(res, out);
                if (STATS) st.stats.diff4++;
            } else if (POLICY == POLICY_2_4_5 &&
                       _mm_movemask_epi8(_mm_or_si128(
                           _mm_cmpgt_epi8(res, _mm_set1_epi8(15)),
                           _mm_cmpgt_epi8(_mm_set1_epi8(-16), res))) == 0) {
                emit_diff5_sse2(res, out);
                if (STATS) st.stats.diff5++;
            } else {
                out[0] = DT_TAG_RAW;
                std::memcpy(out + 1, vals, 16u);
                out += 17u;
                if (STATS) st.stats.raw++;
            }
        }
#else
        // no SSE2: fall through to the scalar classifier below
        emit_diff_scalar_common<STATS, POLICY>(st, vals, left, out);
#endif
    } else {
        emit_diff_scalar_common<STATS, POLICY>(st, vals, left, out);
    }
    left = vals[15];
    if (DICT == DICT_FIFO) {
        fifo_write<FIDX, STATS>(st, vals);
    } else if (DICT != DICT_NONE) {
        const uint32_t slot = (DICT == DICT_DIRECT_FAST) ? dt_hash_slot(vals) : fnv_slot(vals);
        if (STATS && st.valid[slot] && std::memcmp(st.dict[slot], vals, 16u) != 0) st.stats.overwrites++;
        std::memcpy(st.dict[slot], vals, 16u);
        st.valid[slot] = 1u;
    }
    QNDT_ENC_TRACE_SPAN(span_start, (size_t)(out - span_start));
}

#if defined(__SSE2__)
// 32 interleaved NV12 UV bytes -> sixteen U and sixteen V bytes.  noinline so
// its vector temporaries do not compete with the hot block loop registers.
QNDT_NOINLINE void deinterleave_uv16_sse2(const uint8_t* p, uint8_t* ub, uint8_t* vb) {
    const __m128i a = _mm_loadu_si128(reinterpret_cast<const __m128i*>(p));
    const __m128i b = _mm_loadu_si128(reinterpret_cast<const __m128i*>(p + 16));
    const __m128i m = _mm_set1_epi16(0x00FF);
    const __m128i u16 = _mm_packus_epi16(_mm_and_si128(a, m), _mm_and_si128(b, m));
    const __m128i v16 = _mm_packus_epi16(_mm_srli_epi16(a, 8), _mm_srli_epi16(b, 8));
    _mm_store_si128(reinterpret_cast<__m128i*>(ub), u16);
    _mm_store_si128(reinterpret_cast<__m128i*>(vb), v16);
}
#endif

template <bool NV12, int DICT, int FIDX, bool STATS, bool SIMD, int POLICY>
QNDT_NOINLINE uint8_t* encode_420_full(EncState& st, const uint8_t* yp, const uint8_t* up, const uint8_t* vp,
                                      uint32_t W, uint32_t H, uint8_t* out) {
    // Full-geometry fast loop: 32x2 group = Y0a,Y0b,Y1a,Y1b,U,V.
    // Kept in its own noinline function so register allocation of the hot loop
    // is independent from the generic/tail paths.
    const uint32_t cw = (W + 1u) / 2u;
    const uint32_t groups_x = W / 32u;
    const uint32_t group_rows = H / 2u;
    for (uint32_t gy = 0; gy < group_rows; ++gy) {
        uint8_t lY0 = 0, lY1 = 0, lU = 0, lV = 0;
        const uint8_t* row0 = yp + (size_t)(gy * 2u) * W;
        const uint8_t* row1 = row0 + W;
        const uint8_t* urow = NV12 ? (up + (size_t)gy * (size_t)cw * 2u) : (up + (size_t)gy * cw);
        const uint8_t* vrow = NV12 ? nullptr : (vp + (size_t)gy * cw);
        for (uint32_t gx = 0; gx < groups_x; ++gx) {
            const uint32_t x0 = gx * 32u;
            const uint32_t cx = gx * 16u;
            enc_block<DICT, FIDX, STATS, SIMD, POLICY>(st, row0 + x0, 16u, lY0, out);
            enc_block<DICT, FIDX, STATS, SIMD, POLICY>(st, row0 + x0 + 16u, 16u, lY0, out);
            enc_block<DICT, FIDX, STATS, SIMD, POLICY>(st, row1 + x0, 16u, lY1, out);
            enc_block<DICT, FIDX, STATS, SIMD, POLICY>(st, row1 + x0 + 16u, 16u, lY1, out);
            if (NV12) {
                alignas(16) uint8_t ub[16], vb[16];
                const uint8_t* p = urow + (size_t)cx * 2u;
#if defined(__SSE2__)
                if (SIMD) {
                    deinterleave_uv16_sse2(p, ub, vb);
                } else
#endif
                {
                    for (int i = 0; i < 16; ++i) { ub[i] = p[2 * i + 0]; vb[i] = p[2 * i + 1]; }
                }
                enc_block<DICT, FIDX, STATS, SIMD, POLICY>(st, ub, 16u, lU, out);
                enc_block<DICT, FIDX, STATS, SIMD, POLICY>(st, vb, 16u, lV, out);
            } else {
                enc_block<DICT, FIDX, STATS, SIMD, POLICY>(st, urow + cx, 16u, lU, out);
                enc_block<DICT, FIDX, STATS, SIMD, POLICY>(st, vrow + cx, 16u, lV, out);
            }
        }
    }
    return out;
}

template <bool NV12, int DICT, int FIDX, bool STATS, bool SIMD, int POLICY>
QNDT_NOINLINE uint8_t* encode_420_generic(EncState& st, const uint8_t* yp, const uint8_t* up, const uint8_t* vp,
                                      uint32_t W, uint32_t H, uint8_t*& out) {
    // Generic geometry: odd widths/heights, short tails and the last odd Y row.
    const uint32_t cw = (W + 1u) / 2u;
    const uint32_t groups_x = (W + 31u) / 32u;
    const uint32_t group_rows = (H + 1u) / 2u;
    for (uint32_t gy = 0; gy < group_rows; ++gy) {
        uint8_t lY0 = 0, lY1 = 0, lU = 0, lV = 0;
        const uint32_t y0 = gy * 2u;
        const bool lower = (y0 + 1u < H);
        const uint8_t* row0 = yp + (size_t)y0 * W;
        const uint8_t* row1 = lower ? (yp + (size_t)(y0 + 1u) * W) : nullptr;
        const uint8_t* urow = NV12 ? (up + (size_t)gy * (size_t)cw * 2u) : (up + (size_t)gy * cw);
        const uint8_t* vrow = NV12 ? nullptr : (vp + (size_t)gy * cw);
        for (uint32_t gx = 0; gx < groups_x; ++gx) {
            const uint32_t x0 = gx * 32u;
            const uint32_t l0 = (W - x0 > 16u) ? 16u : (W - x0);
            const uint32_t x1 = x0 + 16u;
            const uint32_t l1 = (x1 < W) ? ((W - x1 > 16u) ? 16u : (W - x1)) : 0u;
            const uint32_t cx = gx * 16u;
            const uint32_t lc = (cx < cw) ? ((cw - cx > 16u) ? 16u : (cw - cx)) : 0u;
            enc_block<DICT, FIDX, STATS, SIMD, POLICY>(st, row0 + x0, l0, lY0, out);
            if (l1) enc_block<DICT, FIDX, STATS, SIMD, POLICY>(st, row0 + x1, l1, lY0, out);
            if (lower) {
                enc_block<DICT, FIDX, STATS, SIMD, POLICY>(st, row1 + x0, l0, lY1, out);
                if (l1) enc_block<DICT, FIDX, STATS, SIMD, POLICY>(st, row1 + x1, l1, lY1, out);
            }
            if (lc) {
                if (NV12) {
                    alignas(16) uint8_t ub[16], vb[16];
                    const uint8_t* p = urow + (size_t)cx * 2u;
                    for (uint32_t i = 0; i < lc; ++i) { ub[i] = p[2u * i + 0u]; vb[i] = p[2u * i + 1u]; }
                    enc_block<DICT, FIDX, STATS, SIMD, POLICY>(st, ub, lc, lU, out);
                    enc_block<DICT, FIDX, STATS, SIMD, POLICY>(st, vb, lc, lV, out);
                } else {
                    enc_block<DICT, FIDX, STATS, SIMD, POLICY>(st, urow + cx, lc, lU, out);
                    enc_block<DICT, FIDX, STATS, SIMD, POLICY>(st, vrow + cx, lc, lV, out);
                }
            }
        }
    }
    return out;
}

template <bool NV12, int DICT, int FIDX, bool STATS, bool SIMD, int POLICY>
int encode_420_impl(const uint8_t* src, uint32_t W, uint32_t H, uint8_t* dst, size_t cap,
                    size_t* out_size, EncStats* stats) {
    if (!src || !dst) return DEC_ERR_ARGUMENT;
    if (W == 0u || H == 0u || W > 65535u || H > 65535u) return DEC_ERR_DIMENSION;
    const uint32_t cw = (W + 1u) / 2u;
    const uint32_t ch = (H + 1u) / 2u;
    const size_t ysize = (size_t)W * (size_t)H;
    const size_t csize = (size_t)cw * (size_t)ch;
    const size_t bound = enc_bound_420(W, H);
    if (cap < bound) return DEC_ERR_CAPACITY;
    enc_write_header(dst, 1u, 2u, W, H, dict_stream_flags(DICT, POLICY), (uint32_t)full_blocks_420(W, H));
    EncState st;
    enc_state_init(st);
    uint8_t* out = dst + 32u;
    const uint8_t* yp = src;
    const uint8_t* up = src + ysize;
    const uint8_t* vp = NV12 ? nullptr : (up + csize);
    if ((W % 32u == 0u) && ((H & 1u) == 0u)) {
        out = encode_420_full<NV12, DICT, FIDX, STATS, SIMD, POLICY>(st, yp, up, vp, W, H, out);
    } else {
        out = encode_420_generic<NV12, DICT, FIDX, STATS, SIMD, POLICY>(st, yp, up, vp, W, H, out);
    }
    if (out_size) *out_size = (size_t)(out - dst);
    if (STATS && stats) *stats = st.stats;
    return DEC_OK;
}

template <bool NV12, bool STATS, int POLICY>
inline int encode_typed(const uint8_t* src, uint32_t W, uint32_t H, uint8_t* dst, size_t cap,
                        size_t* out_size, int dict, int fifo_lookup, EncStats* stats, bool simd) {
#define QNDT_ENC_CALL(DK, FI) \
    do { \
        if (simd) return encode_420_impl<NV12, DK, FI, STATS, true, POLICY>(src, W, H, dst, cap, out_size, stats); \
        return encode_420_impl<NV12, DK, FI, STATS, false, POLICY>(src, W, H, dst, cap, out_size, stats); \
    } while (0)
    if (dict == DICT_NONE) QNDT_ENC_CALL(DICT_NONE, FIFO_LINEAR);
    if (dict == DICT_DIRECT_FNV) QNDT_ENC_CALL(DICT_DIRECT_FNV, FIFO_LINEAR);
    if (dict == DICT_DIRECT_FAST) QNDT_ENC_CALL(DICT_DIRECT_FAST, FIFO_LINEAR);
    if (dict == DICT_FIFO) {
        switch (fifo_lookup) {
        case FIFO_LINEAR: QNDT_ENC_CALL(DICT_FIFO, FIFO_LINEAR);
        case FIFO_HASH128: QNDT_ENC_CALL(DICT_FIFO, FIFO_HASH128);
        case FIFO_HASH256: QNDT_ENC_CALL(DICT_FIFO, FIFO_HASH256);
        case FIFO_HASH256_2WAY: QNDT_ENC_CALL(DICT_FIFO, FIFO_HASH256_2WAY);
        default: return DEC_ERR_UNSUPPORTED;
        }
    }
#undef QNDT_ENC_CALL
    return DEC_ERR_UNSUPPORTED;
}

template <bool NV12, bool STATS>
inline int encode_typed_policy(const uint8_t* src, uint32_t W, uint32_t H, uint8_t* dst, size_t cap,
                               size_t* out_size, int dict, int fifo_lookup, EncStats* stats, bool simd,
                               int policy) {
    if (policy == POLICY_2_4)
        return encode_typed<NV12, STATS, POLICY_2_4>(src, W, H, dst, cap, out_size, dict, fifo_lookup, stats, simd);
    if (policy == POLICY_2_4_5)
        return encode_typed<NV12, STATS, POLICY_2_4_5>(src, W, H, dst, cap, out_size, dict, fifo_lookup, stats, simd);
    return DEC_ERR_UNSUPPORTED;
}

} // namespace detail

inline int encode_nv12(const uint8_t* src, uint32_t W, uint32_t H, uint8_t* dst, size_t cap,
                       size_t* out_size, int dict, int fifo_lookup = FIFO_LINEAR,
                       EncStats* stats = nullptr, bool simd = true, int policy = POLICY_2_4) {
    if (stats) return detail::encode_typed_policy<true, true>(src, W, H, dst, cap, out_size, dict, fifo_lookup, stats, simd, policy);
    return detail::encode_typed_policy<true, false>(src, W, H, dst, cap, out_size, dict, fifo_lookup, nullptr, simd, policy);
}

inline int encode_i420(const uint8_t* src, uint32_t W, uint32_t H, uint8_t* dst, size_t cap,
                       size_t* out_size, int dict, int fifo_lookup = FIFO_LINEAR,
                       EncStats* stats = nullptr, bool simd = true, int policy = POLICY_2_4) {
    if (stats) return detail::encode_typed_policy<false, true>(src, W, H, dst, cap, out_size, dict, fifo_lookup, stats, simd, policy);
    return detail::encode_typed_policy<false, false>(src, W, H, dst, cap, out_size, dict, fifo_lookup, nullptr, simd, policy);
}

} // namespace qndt

#endif // QN_DT_ENCODE_HPP
