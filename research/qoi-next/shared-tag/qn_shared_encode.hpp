// QOI Next round-3 "shared-tag" experiment encoder (C++14, WSL x86-64).
//
// EXPERIMENT ONLY (see qn_shared_decode.hpp for the bitstream description).
// The encoder is strictly single-pass: it reads each input byte once, keeps
// only one six-block scan group (96 samples plus block records) buffered, and
// appends every output byte through Writer::put at monotonically increasing
// offsets.  The 32-byte header, including the geometry-derived full-block
// count at offset 24, is written before any payload byte; no header or length
// is backfilled after the fact.
#ifndef QN_SHARED_ENCODE_HPP
#define QN_SHARED_ENCODE_HPP

#include "qn_shared_decode.hpp"

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace qnshared {

struct Writer {
    uint8_t* dst;
    size_t cap;
    size_t pos;
    int err;
    Writer(uint8_t* d, size_t c) : dst(d), cap(c), pos(0), err(DEC_OK) {}
    QNS_ALWAYS_INLINE void put(const void* src, size_t n) {
        if (err != DEC_OK) return;
        if (n > cap - pos) { err = DEC_ERR_CAPACITY; return; }
        if (n != 0) std::memcpy(dst + pos, src, n);
        pos += n;
    }
    QNS_ALWAYS_INLINE void put8(uint8_t v) {
        if (err != DEC_OK) return;
        if (cap - pos < 1u) { err = DEC_ERR_CAPACITY; return; }
        dst[pos++] = v;
    }
};

inline void put32le(uint8_t* p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu);
    p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

inline uint32_t stream_flags(int mode) {
    uint32_t f = kFlagDiff2 | kFlagShared;
    if (mode != MODE_BASE) f |= kFlagGrouped;
    if (mode == MODE_SHARED_RAW) f |= kFlagGroupRaw;
    return f;
}

inline void write_header(Writer& w, uint32_t W, uint32_t H, uint32_t slice_rows, int mode) {
    uint8_t hdr[32];
    std::memset(hdr, 0, sizeof hdr);
    hdr[0] = 'Q'; hdr[1] = 'N'; hdr[2] = 'X'; hdr[3] = 'T';
    hdr[4] = 1u;
    hdr[5] = 1u;   // model YUV
    hdr[6] = 2u;   // sampling 4:2:0
    hdr[7] = 0u;   // alpha=0
    put32le(hdr + 8, W);
    put32le(hdr + 12, H);
    put32le(hdr + 16, stream_flags(mode));
    hdr[20] = (uint8_t)slice_rows;
    hdr[21] = (mode == MODE_BASE) ? 0u : (uint8_t)kGroupN;
    put32le(hdr + 24, expected_full_blocks(W, H));
    w.put(hdr, 32u);
}

// Worst-case encoded size (includes the 32-byte header).  Grouped streams add
// one bytes per complete geometric group because a mixed group is 1 byte
// larger than the same six blocks in per-block syntax.
inline size_t encode_bound_420(uint32_t W, uint32_t H, int mode) {
    if (W == 0u || H == 0u) return 0u;
    if (mode != MODE_BASE && mode != MODE_SHARED && mode != MODE_SHARED_RAW) return 0u;
    if ((uint64_t)W * (uint64_t)H > (1ULL << 60)) return 0u;
    const uint32_t cw = (W + 1u) / 2u;
    const uint32_t ch = (H + 1u) / 2u;
    const uint64_t raw = (uint64_t)W * H + 2ULL * cw * ch;
    const uint64_t full = expected_full_blocks(W, H);
    const uint64_t groups = (mode == MODE_BASE) ? 0ULL : complete_group_count(W, H);
    const uint64_t total = 32ULL + raw + full + groups;
    if (total > (uint64_t)(size_t)-1) return 0u;
    return (size_t)total;
}

struct BlockRec {
    uint8_t tag;
    uint8_t plen;
    uint8_t payload[16];
};

inline void classify_scalar(const uint8_t* vals, uint8_t& left, BlockRec& rec) {
    uint8_t prev = left;
    bool can2 = true, can4 = true, allzero = true;
    uint32_t w2 = 0;
    uint64_t w4 = 0;
    for (int i = 0; i < 16; ++i) {
        const uint8_t db = (uint8_t)(vals[i] - prev);
        const int r = (db <= 127u) ? (int)db : ((int)db - 256);
        if (r < -2 || r > 1) can2 = false;
        if (r < -8 || r > 7) can4 = false;
        if (r != 0) allzero = false;
        w2 |= (uint32_t)(db & 3u) << (2 * i);
        w4 |= (uint64_t)(db & 15u) << (4 * i);
        prev = vals[i];
    }
    if (can2) {
        if (allzero) { rec.tag = TAG_RUN; rec.plen = 0; }
        else {
            rec.tag = TAG_DIFF2;
            rec.plen = 4;
            std::memcpy(rec.payload, &w2, 4u);
        }
    } else if (can4) {
        rec.tag = TAG_DIFF4;
        rec.plen = 8;
        std::memcpy(rec.payload, &w4, 8u);
    } else {
        rec.tag = TAG_RAW;
        rec.plen = 16;
        std::memcpy(rec.payload, vals, 16u);
    }
    left = vals[15];
}

#if defined(__SSE2__)
QNS_ALWAYS_INLINE void classify_simd(const uint8_t* vals, uint8_t& left, BlockRec& rec) {
    const __m128i v = _mm_loadu_si128(reinterpret_cast<const __m128i*>(vals));
    const __m128i prev = _mm_or_si128(_mm_slli_si128(v, 1), _mm_cvtsi32_si128(left));
    const __m128i res = _mm_sub_epi8(v, prev);
    const __m128i bad2 = _mm_or_si128(_mm_cmpgt_epi8(res, _mm_set1_epi8(1)),
                                      _mm_cmpgt_epi8(_mm_set1_epi8(-2), res));
    const __m128i bad4 = _mm_or_si128(_mm_cmpgt_epi8(res, _mm_set1_epi8(7)),
                                      _mm_cmpgt_epi8(_mm_set1_epi8(-8), res));
    const bool can2 = _mm_movemask_epi8(bad2) == 0;
    const bool can4 = _mm_movemask_epi8(bad4) == 0;
    if (can2) {
        if (_mm_movemask_epi8(_mm_cmpeq_epi8(res, _mm_setzero_si128())) == 0xFFFF) {
            rec.tag = TAG_RUN;
            rec.plen = 0;
        } else {
            rec.tag = TAG_DIFF2;
            rec.plen = 4;
            uint32_t w2 = 0;
            int pv = left;
            for (int i = 0; i < 16; ++i) {
                const uint8_t db = (uint8_t)(vals[i] - (uint8_t)pv);
                w2 |= (uint32_t)(db & 3u) << (2 * i);
                pv = vals[i];
            }
            std::memcpy(rec.payload, &w2, 4u);
        }
    } else if (can4) {
        rec.tag = TAG_DIFF4;
        rec.plen = 8;
        const __m128i lo = _mm_and_si128(res, _mm_set1_epi16(0x000F));
        const __m128i hi = _mm_and_si128(_mm_srli_epi16(res, 4), _mm_set1_epi16(0x00F0));
        const __m128i packed = _mm_packus_epi16(_mm_or_si128(lo, hi), _mm_setzero_si128());
        const uint64_t w4 = (uint64_t)_mm_cvtsi128_si64(packed);
        std::memcpy(rec.payload, &w4, 8u);
    } else {
        rec.tag = TAG_RAW;
        rec.plen = 16;
        std::memcpy(rec.payload, vals, 16u);
    }
    left = vals[15];
}

QNS_ALWAYS_INLINE void deinterleave_uv16(const uint8_t* uv, uint8_t* ub, uint8_t* vb) {
    const __m128i a = _mm_loadu_si128(reinterpret_cast<const __m128i*>(uv));
    const __m128i b = _mm_loadu_si128(reinterpret_cast<const __m128i*>(uv + 16));
    const __m128i mask = _mm_set1_epi16(0x00FF);
    _mm_storeu_si128(reinterpret_cast<__m128i*>(ub),
                     _mm_packus_epi16(_mm_and_si128(a, mask), _mm_and_si128(b, mask)));
    _mm_storeu_si128(reinterpret_cast<__m128i*>(vb),
                     _mm_packus_epi16(_mm_srli_epi16(a, 8), _mm_srli_epi16(b, 8)));
}
#endif

QNS_ALWAYS_INLINE void emit_rec(Writer& w, const BlockRec& r) {
    w.put8(r.tag);
    if (r.plen != 0u) w.put(r.payload, r.plen);
}

QNS_ALWAYS_INLINE void emit_group(Writer& w, const BlockRec* recs, bool groupraw_enabled) {
    bool all4 = true, allraw = true;
    for (int k = 0; k < 6; ++k) {
        if (recs[k].tag != TAG_DIFF4) all4 = false;
        if (recs[k].tag != TAG_RAW) allraw = false;
    }
    if (all4) {
        w.put8(GROUP_DIFF4);
        for (int k = 0; k < 6; ++k) w.put(recs[k].payload, 8u);
        return;
    }
    if (groupraw_enabled && allraw) {
        w.put8(GROUP_RAW);
        for (int k = 0; k < 6; ++k) w.put(recs[k].payload, 16u);
        return;
    }
    w.put8(GROUP_MIXED);
    for (int k = 0; k < 6; ++k) emit_rec(w, recs[k]);
}

// Fast path for complete geometry: W % 32 == 0 and H even.
template <bool NV12, int MODE>
int encode_420_full(const uint8_t* src, uint32_t W, uint32_t H, Writer& w) {
    const uint32_t cw = W / 2u;
    const uint32_t ch = H / 2u;
    const uint32_t groups_x = W / 32u;
    const uint8_t* const yp = src;
    const uint8_t* const up = src + (size_t)W * (size_t)H;
    const uint8_t* const vp = NV12 ? nullptr : (up + (size_t)cw * (size_t)ch);
    for (uint32_t gy = 0; gy < ch; ++gy) {
        uint8_t lY0 = 0, lY1 = 0, lU = 0, lV = 0;
        const uint8_t* const row0 = yp + (size_t)(2u * gy) * W;
        const uint8_t* const row1 = row0 + W;
        const uint8_t* const urow = NV12 ? (up + (size_t)gy * (size_t)cw * 2u) : (up + (size_t)gy * cw);
        const uint8_t* const vrow = NV12 ? nullptr : (vp + (size_t)gy * cw);
        for (uint32_t gx = 0; gx < groups_x; ++gx) {
            const uint32_t x0 = gx * 32u;
            const uint32_t cx = gx * 16u;
            BlockRec recs[6];
#if defined(__SSE2__)
            classify_simd(row0 + x0, lY0, recs[0]);
            classify_simd(row0 + x0 + 16u, lY0, recs[1]);
            classify_simd(row1 + x0, lY1, recs[2]);
            classify_simd(row1 + x0 + 16u, lY1, recs[3]);
            if (NV12) {
                alignas(16) uint8_t ub[16];
                alignas(16) uint8_t vb[16];
                deinterleave_uv16(urow + (size_t)cx * 2u, ub, vb);
                classify_simd(ub, lU, recs[4]);
                classify_simd(vb, lV, recs[5]);
            } else {
                classify_simd(urow + cx, lU, recs[4]);
                classify_simd(vrow + cx, lV, recs[5]);
            }
#else
            classify_scalar(row0 + x0, lY0, recs[0]);
            classify_scalar(row0 + x0 + 16u, lY0, recs[1]);
            classify_scalar(row1 + x0, lY1, recs[2]);
            classify_scalar(row1 + x0 + 16u, lY1, recs[3]);
            if (NV12) {
                uint8_t ub[16], vb[16];
                const uint8_t* uv = urow + (size_t)cx * 2u;
                for (int i = 0; i < 16; ++i) { ub[i] = uv[2 * i]; vb[i] = uv[2 * i + 1]; }
                classify_scalar(ub, lU, recs[4]);
                classify_scalar(vb, lV, recs[5]);
            } else {
                classify_scalar(urow + cx, lU, recs[4]);
                classify_scalar(vrow + cx, lV, recs[5]);
            }
#endif
            if (MODE == MODE_BASE) {
                for (int k = 0; k < 6; ++k) emit_rec(w, recs[k]);
            } else {
                emit_group(w, recs, MODE == MODE_SHARED_RAW);
            }
            if (w.err != DEC_OK) return w.err;
        }
    }
    return DEC_OK;
}

template <bool NV12, int MODE>
int encode_420_generic(const uint8_t* src, uint32_t W, uint32_t H, Writer& w) {
    const uint32_t cw = (W + 1u) / 2u;
    const uint32_t ch = (H + 1u) / 2u;
    const uint8_t* const yp = src;
    const uint8_t* const up = src + (size_t)W * (size_t)H;
    const uint8_t* const vp = NV12 ? nullptr : (up + (size_t)cw * (size_t)ch);
    const uint32_t groups_x = (W + 31u) / 32u;
    for (uint32_t gy = 0; gy < ch; ++gy) {
        uint8_t lY0 = 0, lY1 = 0, lU = 0, lV = 0;
        const uint32_t y0 = gy * 2u;
        const bool lower = (y0 + 1u < H);
        const uint8_t* const row0 = yp + (size_t)y0 * W;
        const uint8_t* const row1 = lower ? (yp + (size_t)(y0 + 1u) * W) : nullptr;
        const uint8_t* const urow = NV12 ? (up + (size_t)gy * (size_t)cw * 2u) : (up + (size_t)gy * cw);
        const uint8_t* const vrow = NV12 ? nullptr : (vp + (size_t)gy * cw);
        for (uint32_t gx = 0; gx < groups_x; ++gx) {
            const uint32_t x0 = gx * 32u;
            const uint32_t x1 = x0 + 16u;
            const uint32_t l0 = (W - x0 > 16u) ? 16u : (W - x0);
            const uint32_t l1 = (x1 < W) ? ((W - x1 > 16u) ? 16u : (W - x1)) : 0u;
            const uint32_t cx = gx * 16u;
            const uint32_t lc = (cx < cw) ? ((cw - cx > 16u) ? 16u : (cw - cx)) : 0u;
            const bool complete = (l0 == 16u && l1 == 16u && lower && lc == 16u);
            auto emit_plain = [&](const uint8_t* vals, uint32_t len, uint8_t& left) {
                if (len == 0u) return;
                if (len < 16u) {
                    w.put(vals, len);
                    left = vals[len - 1u];
                    return;
                }
                BlockRec r;
                classify_scalar(vals, left, r);
                emit_rec(w, r);
            };
            if (MODE != MODE_BASE && complete) {
                BlockRec recs[6];
                classify_scalar(row0 + x0, lY0, recs[0]);
                classify_scalar(row0 + x1, lY0, recs[1]);
                classify_scalar(row1 + x0, lY1, recs[2]);
                classify_scalar(row1 + x1, lY1, recs[3]);
                if (NV12) {
                    uint8_t ub[16], vb[16];
                    const uint8_t* uv = urow + (size_t)cx * 2u;
                    for (int i = 0; i < 16; ++i) { ub[i] = uv[2 * i]; vb[i] = uv[2 * i + 1]; }
                    classify_scalar(ub, lU, recs[4]);
                    classify_scalar(vb, lV, recs[5]);
                } else {
                    classify_scalar(urow + cx, lU, recs[4]);
                    classify_scalar(vrow + cx, lV, recs[5]);
                }
                emit_group(w, recs, MODE == MODE_SHARED_RAW);
                if (w.err != DEC_OK) return w.err;
                continue;
            }
            emit_plain(row0 + x0, l0, lY0);
            if (l1 != 0u) emit_plain(row0 + x1, l1, lY0);
            if (lower) {
                emit_plain(row1 + x0, l0, lY1);
                if (l1 != 0u) emit_plain(row1 + x1, l1, lY1);
            }
            if (lc != 0u) {
                if (NV12) {
                    uint8_t ub[16], vb[16];
                    const uint8_t* uv = urow + (size_t)cx * 2u;
                    for (uint32_t i = 0; i < lc; ++i) { ub[i] = uv[2u * i]; vb[i] = uv[2u * i + 1u]; }
                    emit_plain(ub, lc, lU);
                    emit_plain(vb, lc, lV);
                } else {
                    emit_plain(urow + cx, lc, lU);
                    emit_plain(vrow + cx, lc, lV);
                }
            }
            if (w.err != DEC_OK) return w.err;
        }
    }
    return DEC_OK;
}

template <bool NV12>
inline int encode_420_impl(const uint8_t* src, uint32_t W, uint32_t H, uint8_t* dst, size_t cap,
                           size_t* out_size, int mode, uint32_t slice_rows) {
    if (out_size) *out_size = 0;
    if (!src || !dst) return DEC_ERR_ARGUMENT;
    if (W == 0u || H == 0u) return DEC_ERR_DIMENSION;
    if (mode != MODE_BASE && mode != MODE_SHARED && mode != MODE_SHARED_RAW) return DEC_ERR_UNSUPPORTED;
    if ((slice_rows & 1u) != 0u) return DEC_ERR_FORMAT;
    const size_t bound = encode_bound_420(W, H, mode);
    if (bound == 0u) return DEC_ERR_DIMENSION;
    Writer w(dst, cap);
    write_header(w, W, H, slice_rows, mode);
    if (w.err != DEC_OK) return w.err;
    int e;
    if ((W % 32u == 0u) && ((H & 1u) == 0u)) {
        if (mode == MODE_BASE) e = encode_420_full<NV12, MODE_BASE>(src, W, H, w);
        else if (mode == MODE_SHARED) e = encode_420_full<NV12, MODE_SHARED>(src, W, H, w);
        else e = encode_420_full<NV12, MODE_SHARED_RAW>(src, W, H, w);
    } else {
        if (mode == MODE_BASE) e = encode_420_generic<NV12, MODE_BASE>(src, W, H, w);
        else if (mode == MODE_SHARED) e = encode_420_generic<NV12, MODE_SHARED>(src, W, H, w);
        else e = encode_420_generic<NV12, MODE_SHARED_RAW>(src, W, H, w);
    }
    if (e != DEC_OK) return e;
    if (w.err != DEC_OK) return w.err;
    if (out_size) *out_size = w.pos;
    return DEC_OK;
}

inline int encode_nv12(const uint8_t* src, uint32_t W, uint32_t H, uint8_t* dst, size_t cap,
                       size_t* out_size, int mode, uint32_t slice_rows = 0) {
    return encode_420_impl<true>(src, W, H, dst, cap, out_size, mode, slice_rows);
}
inline int encode_i420(const uint8_t* src, uint32_t W, uint32_t H, uint8_t* dst, size_t cap,
                       size_t* out_size, int mode, uint32_t slice_rows = 0) {
    return encode_420_impl<false>(src, W, H, dst, cap, out_size, mode, slice_rows);
}

}  // namespace qnshared

#endif  // QN_SHARED_ENCODE_HPP
