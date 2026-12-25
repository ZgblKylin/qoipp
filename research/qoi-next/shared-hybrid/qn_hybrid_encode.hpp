// QOI Next round-4 "shared-hybrid" experimental codec (encoder).
// EXPERIMENT ONLY -- emits the stream defined in qn_hybrid_decode.hpp for a
// fixed compile-time (tier mask, grouped, groupraw) combination.
//
// For a full 16-sample block the encoder picks RUN when every sample equals
// the left predictor, otherwise the smallest enabled tier whose signed
// residual range holds every sample, otherwise RAW.  A complete scan group
// (six full blocks) is staged in one BlockRec[6] and then written as one
// group header + payload.  The stream is strictly single pass: input is read
// once in scan-group order, every output byte goes through Writer::put at a
// monotonic offset, and the 32-byte header (including geometry-derived
// full_blocks) is written once before the first payload byte.  There is no
// seek, no back-fill and no cross-group buffering.
#ifndef QN_HYBRID_ENCODE_HPP
#define QN_HYBRID_ENCODE_HPP

#include "qn_hybrid_decode.hpp"

namespace qnhybrid {
namespace detail {

struct Writer {
    uint8_t* dst;
    size_t cap;
    size_t pos;
    int err;
    Writer(uint8_t* d, size_t c) : dst(d), cap(c), pos(0), err(DEC_OK) {}
    QNH_ALWAYS_INLINE void put(const void* src, size_t n) {
        if (err != DEC_OK) return;
        if (n > cap - pos) { err = DEC_ERR_CAPACITY; return; }
        if (n != 0) std::memcpy(dst + pos, src, n);
        pos += n;
    }
    QNH_ALWAYS_INLINE void put8(uint8_t v) {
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

template <int MASK, bool GROUPED, bool GROUPRAW>
inline void write_header(Writer& w, uint32_t W, uint32_t H, uint32_t slice_rows) {
    uint8_t hdr[32];
    std::memset(hdr, 0, sizeof hdr);
    hdr[0] = 'Q'; hdr[1] = 'N'; hdr[2] = 'X'; hdr[3] = 'T';
    hdr[4] = 1u;
    hdr[5] = 1u;  // model YUV
    hdr[6] = 2u;  // sampling 4:2:0
    hdr[7] = 0u;  // alpha = 0
    put32le(hdr + 8, W);
    put32le(hdr + 12, H);
    put32le(hdr + 16, stream_flags_ex(MASK, GROUPED, GROUPRAW));
    hdr[20] = (uint8_t)slice_rows;
    hdr[21] = GROUPED ? GROUP_N : 0u;
    put32le(hdr + 24, (uint32_t)expected_full_blocks(W, H));
    w.put(hdr, 32u);
}

struct BlockRec {
    uint8_t plen;     // payload bytes: 0 RUN, 4 DIFF2, 8 DIFF4, 10 DIFF5, 16 RAW
    uint8_t rec[17];  // rec[0] = tag, rec[1..plen] = payload
};

// Packs 16 residuals of B bits LSB-first at bit offsets i*B into 2*B bytes.
template <int B>
QNH_ALWAYS_INLINE void pack_residual_bits(const uint8_t* res, uint8_t* out) {
    const uint32_t mask = (1u << B) - 1u;
    uint64_t acc = 0;
    int bits = 0;
    uint8_t* q = out;
    for (int i = 0; i < 16; ++i) {
        acc |= (uint64_t)(res[i] & mask) << bits;
        bits += B;
        while (bits >= 8) {
            *q++ = (uint8_t)acc;
            acc >>= 8;
            bits -= 8;
        }
    }
    if (bits) *q++ = (uint8_t)acc;
}

template <int MASK>
inline void classify_scalar(const uint8_t* vals, uint8_t& left, BlockRec& rec) {
    uint8_t prev = left;
    bool run = true, can2 = true, can4 = true, can5 = true;
    uint32_t w2 = 0;
    uint64_t w4 = 0;
    uint8_t res[16];
    for (int i = 0; i < 16; ++i) {
        const uint8_t db = (uint8_t)(vals[i] - prev);
        const int r = (db <= 127u) ? (int)db : ((int)db - 256);
        res[i] = db;
        if (db != 0u) run = false;
        if (r < -2 || r > 1) can2 = false;
        if (r < -8 || r > 7) can4 = false;
        if (r < -16 || r > 15) can5 = false;
        w2 |= (uint32_t)(db & 3u) << (2 * i);
        w4 |= (uint64_t)(db & 15u) << (4 * i);
        prev = vals[i];
    }
    if (run) {
        rec.plen = 0; rec.rec[0] = TAG_RUN;
    } else if (can2) {
        rec.plen = 4; rec.rec[0] = TAG_DIFF2;
        std::memcpy(rec.rec + 1, &w2, 4u);
    } else if (can4) {
        rec.plen = 8; rec.rec[0] = TAG_DIFF4;
        std::memcpy(rec.rec + 1, &w4, 8u);
    } else if ((MASK & 0x08) && can5) {
        rec.plen = 10; rec.rec[0] = TAG_DIFF5;
        pack_residual_bits<5>(res, rec.rec + 1);
    } else {
        rec.plen = 16; rec.rec[0] = TAG_RAW;
        std::memcpy(rec.rec + 1, vals, 16u);
    }
    left = vals[15];
}

#if QNH_HAVE_SSE2
QNH_ALWAYS_INLINE int bad_mask(__m128i res, int hi, int lo) {
    const __m128i bhi = _mm_cmpgt_epi8(res, _mm_set1_epi8((char)hi));
    const __m128i blo = _mm_cmpgt_epi8(_mm_set1_epi8((char)lo), res);
    return _mm_movemask_epi8(_mm_or_si128(bhi, blo));
}

template <int MASK>
QNH_ALWAYS_INLINE void classify_simd(const uint8_t* vals, uint8_t& left, BlockRec& rec) {
    const __m128i v = _mm_loadu_si128(reinterpret_cast<const __m128i*>(vals));
    __m128i prevv = _mm_slli_si128(v, 1);
    prevv = _mm_or_si128(prevv, _mm_cvtsi32_si128((int)left));
    const __m128i res = _mm_sub_epi8(v, prevv);
    if (_mm_movemask_epi8(_mm_cmpeq_epi8(res, _mm_setzero_si128())) == 0xFFFF) {
        rec.plen = 0; rec.rec[0] = TAG_RUN;
        left = vals[15];
        return;
    }
    if (bad_mask(res, 1, -2) == 0) {
        rec.plen = 4; rec.rec[0] = TAG_DIFF2;
        uint32_t w2 = 0;
        int pv = left;
        for (int i = 0; i < 16; ++i) {
            const uint8_t db = (uint8_t)(vals[i] - (uint8_t)pv);
            w2 |= (uint32_t)(db & 3u) << (2 * i);
            pv = vals[i];
        }
        std::memcpy(rec.rec + 1, &w2, 4u);
    } else if (bad_mask(res, 7, -8) == 0) {
        rec.plen = 8; rec.rec[0] = TAG_DIFF4;
        const __m128i lo = _mm_and_si128(res, _mm_set1_epi16(0x000F));
        const __m128i hi = _mm_and_si128(_mm_srli_epi16(res, 4), _mm_set1_epi16(0x00F0));
        const __m128i packed = _mm_packus_epi16(_mm_or_si128(lo, hi), _mm_setzero_si128());
        const uint64_t w4 = (uint64_t)_mm_cvtsi128_si64(packed);
        std::memcpy(rec.rec + 1, &w4, 8u);
    } else if ((MASK & 0x08) && bad_mask(res, 15, -16) == 0) {
        rec.plen = 10; rec.rec[0] = TAG_DIFF5;
        alignas(16) uint8_t r[16];
        _mm_store_si128(reinterpret_cast<__m128i*>(r), res);
        pack_residual_bits<5>(r, rec.rec + 1);
    } else {
        rec.plen = 16; rec.rec[0] = TAG_RAW;
        std::memcpy(rec.rec + 1, vals, 16u);
    }
    left = vals[15];
}

QNH_ALWAYS_INLINE void deinterleave_uv16(const uint8_t* uv, uint8_t* ub, uint8_t* vb) {
    const __m128i a = _mm_loadu_si128(reinterpret_cast<const __m128i*>(uv));
    const __m128i b = _mm_loadu_si128(reinterpret_cast<const __m128i*>(uv + 16));
    const __m128i mask = _mm_set1_epi16(0x00FF);
    _mm_storeu_si128(reinterpret_cast<__m128i*>(ub),
                     _mm_packus_epi16(_mm_and_si128(a, mask), _mm_and_si128(b, mask)));
    _mm_storeu_si128(reinterpret_cast<__m128i*>(vb),
                     _mm_packus_epi16(_mm_srli_epi16(a, 8), _mm_srli_epi16(b, 8)));
}
#endif

// Fixed-size direct stores for one staged record (tag + payload).
QNH_ALWAYS_INLINE void store_rec_bytes(uint8_t*& out, const BlockRec& r) {
    switch (r.plen) {
    case 0: *out++ = r.rec[0]; return;
    case 4: std::memcpy(out, r.rec, 5u); out += 5u; return;
    case 8: std::memcpy(out, r.rec, 9u); out += 9u; return;
    case 10: std::memcpy(out, r.rec, 11u); out += 11u; return;
    default: std::memcpy(out, r.rec, 17u); out += 17u; return;
    }
}

// Checked Writer variant used by the generic geometry path (tails/odd sizes).
QNH_ALWAYS_INLINE void emit_rec_writer(Writer& w, const BlockRec& r) {
    w.put8(r.rec[0]);
    if (r.plen != 0u) w.put(r.rec + 1, r.plen);
}

template <int MASK, bool GROUPED, bool GROUPRAW>
QNH_ALWAYS_INLINE void store_group(uint8_t*& out, const BlockRec recs[6]) {
    if (GROUPED) {
        bool all4 = true, allraw = true;
        for (int k = 0; k < 6; ++k) {
            if (recs[k].plen != 8) all4 = false;
            if (recs[k].plen != 16) allraw = false;
        }
        if (all4) {
            *out++ = GROUP_DIFF4;
            for (int k = 0; k < 6; ++k) { std::memcpy(out, recs[k].rec + 1, 8u); out += 8u; }
            return;
        }
        if (GROUPRAW && allraw) {
            *out++ = GROUP_RAW;
            for (int k = 0; k < 6; ++k) { std::memcpy(out, recs[k].rec + 1, 16u); out += 16u; }
            return;
        }
        *out++ = GROUP_MIXED;
    }
    for (int k = 0; k < 6; ++k) store_rec_bytes(out, recs[k]);
}

// Strict single-pass group emission: one capacity check for the whole group,
// then append exactly the group's bytes.  Writes never go past w.cap; when
// the group does not fit, earlier groups may already have been appended.
template <int MASK, bool GROUPED, bool GROUPRAW>
QNH_ALWAYS_INLINE void emit_group_checked(Writer& w, const BlockRec recs[6]) {
    if (w.err != DEC_OK) return;
    size_t n;
    if (GROUPED) {
        bool all4 = true, allraw = true;
        for (int k = 0; k < 6; ++k) {
            if (recs[k].plen != 8) all4 = false;
            if (recs[k].plen != 16) allraw = false;
        }
        if (all4) n = 1u + 48u;
        else if (GROUPRAW && allraw) n = 1u + 96u;
        else { n = 1u; for (int k = 0; k < 6; ++k) n += 1u + recs[k].plen; }
    } else {
        n = 0u;
        for (int k = 0; k < 6; ++k) n += 1u + recs[k].plen;
    }
    if (n > w.cap - w.pos) { w.err = DEC_ERR_CAPACITY; return; }
    uint8_t* out = w.dst + w.pos;
    store_group<MASK, GROUPED, GROUPRAW>(out, recs);
    w.pos += n;
}

// Fast path for complete geometry: W % 32 == 0 and H even.
template <bool NV12, int MASK, bool GROUPED, bool GROUPRAW>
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
#if QNH_HAVE_SSE2
            classify_simd<MASK>(row0 + x0, lY0, recs[0]);
            classify_simd<MASK>(row0 + x0 + 16u, lY0, recs[1]);
            classify_simd<MASK>(row1 + x0, lY1, recs[2]);
            classify_simd<MASK>(row1 + x0 + 16u, lY1, recs[3]);
            if (NV12) {
                alignas(16) uint8_t ub[16], vb[16];
                deinterleave_uv16(urow + (size_t)cx * 2u, ub, vb);
                classify_simd<MASK>(ub, lU, recs[4]);
                classify_simd<MASK>(vb, lV, recs[5]);
            } else {
                classify_simd<MASK>(urow + cx, lU, recs[4]);
                classify_simd<MASK>(vrow + cx, lV, recs[5]);
            }
#else
            classify_scalar<MASK>(row0 + x0, lY0, recs[0]);
            classify_scalar<MASK>(row0 + x0 + 16u, lY0, recs[1]);
            classify_scalar<MASK>(row1 + x0, lY1, recs[2]);
            classify_scalar<MASK>(row1 + x0 + 16u, lY1, recs[3]);
            if (NV12) {
                uint8_t ub[16], vb[16];
                const uint8_t* uv = urow + (size_t)cx * 2u;
                for (int i = 0; i < 16; ++i) { ub[i] = uv[2 * i]; vb[i] = uv[2 * i + 1]; }
                classify_scalar<MASK>(ub, lU, recs[4]);
                classify_scalar<MASK>(vb, lV, recs[5]);
            } else {
                classify_scalar<MASK>(urow + cx, lU, recs[4]);
                classify_scalar<MASK>(vrow + cx, lV, recs[5]);
            }
#endif
            emit_group_checked<MASK, GROUPED, GROUPRAW>(w, recs);
            if (w.err != DEC_OK) return w.err;
        }
    }
    return DEC_OK;
}

template <bool NV12, int MASK, bool GROUPED, bool GROUPRAW>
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
                classify_scalar<MASK>(vals, left, r);
                emit_rec_writer(w, r);
            };
            if (GROUPED && complete) {
                BlockRec recs[6];
                classify_scalar<MASK>(row0 + x0, lY0, recs[0]);
                classify_scalar<MASK>(row0 + x1, lY0, recs[1]);
                classify_scalar<MASK>(row1 + x0, lY1, recs[2]);
                classify_scalar<MASK>(row1 + x1, lY1, recs[3]);
                if (NV12) {
                    uint8_t ub[16], vb[16];
                    const uint8_t* uv = urow + (size_t)cx * 2u;
                    for (int i = 0; i < 16; ++i) { ub[i] = uv[2 * i]; vb[i] = uv[2 * i + 1]; }
                    classify_scalar<MASK>(ub, lU, recs[4]);
                    classify_scalar<MASK>(vb, lV, recs[5]);
                } else {
                    classify_scalar<MASK>(urow + cx, lU, recs[4]);
                    classify_scalar<MASK>(vrow + cx, lV, recs[5]);
                }
                emit_group_checked<MASK, GROUPED, GROUPRAW>(w, recs);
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

template <bool NV12, int MASK, bool GROUPED, bool GROUPRAW>
int encode_420_impl(const uint8_t* src, uint32_t W, uint32_t H, uint8_t* dst, size_t cap,
                    size_t* out_size, uint32_t slice_rows) {
    if (out_size) *out_size = 0;
    if (!src || !dst) return DEC_ERR_ARGUMENT;
    if (W == 0u || H == 0u) return DEC_ERR_DIMENSION;
    if (slice_rows > 255u || (slice_rows & 1u) != 0u) return DEC_ERR_FORMAT;
    if (expected_full_blocks(W, H) > 0xFFFFFFFFULL) return DEC_ERR_UNSUPPORTED;
    Writer w(dst, cap);
    write_header<MASK, GROUPED, GROUPRAW>(w, W, H, slice_rows);
    if (w.err != DEC_OK) return w.err;
    int e;
    if ((W % 32u == 0u) && ((H & 1u) == 0u)) {
        e = encode_420_full<NV12, MASK, GROUPED, GROUPRAW>(src, W, H, w);
    } else {
        e = encode_420_generic<NV12, MASK, GROUPED, GROUPRAW>(src, W, H, w);
    }
    if (e != DEC_OK) return e;
    if (w.err != DEC_OK) return w.err;
    if (out_size) *out_size = w.pos;
    return DEC_OK;
}

} // namespace detail

inline int encode_i420(const uint8_t* src, uint32_t W, uint32_t H, uint8_t* dst, size_t cap,
                       size_t* out_size, int mode, uint32_t slice_rows = 0) {
    switch (mode) {
    case MODE_BASE24: return detail::encode_420_impl<false, 0x05, false, false>(src, W, H, dst, cap, out_size, slice_rows);
    case MODE_SHARED24: return detail::encode_420_impl<false, 0x05, true, false>(src, W, H, dst, cap, out_size, slice_rows);
    case MODE_BASE245: return detail::encode_420_impl<false, 0x0D, false, false>(src, W, H, dst, cap, out_size, slice_rows);
    case MODE_SHARED245: return detail::encode_420_impl<false, 0x0D, true, false>(src, W, H, dst, cap, out_size, slice_rows);
    case MODE_SHARED24RAW: return detail::encode_420_impl<false, 0x05, true, true>(src, W, H, dst, cap, out_size, slice_rows);
    case MODE_SHARED245RAW: return detail::encode_420_impl<false, 0x0D, true, true>(src, W, H, dst, cap, out_size, slice_rows);
    default: return DEC_ERR_UNSUPPORTED;
    }
}
inline int encode_nv12(const uint8_t* src, uint32_t W, uint32_t H, uint8_t* dst, size_t cap,
                       size_t* out_size, int mode, uint32_t slice_rows = 0) {
    switch (mode) {
    case MODE_BASE24: return detail::encode_420_impl<true, 0x05, false, false>(src, W, H, dst, cap, out_size, slice_rows);
    case MODE_SHARED24: return detail::encode_420_impl<true, 0x05, true, false>(src, W, H, dst, cap, out_size, slice_rows);
    case MODE_BASE245: return detail::encode_420_impl<true, 0x0D, false, false>(src, W, H, dst, cap, out_size, slice_rows);
    case MODE_SHARED245: return detail::encode_420_impl<true, 0x0D, true, false>(src, W, H, dst, cap, out_size, slice_rows);
    case MODE_SHARED24RAW: return detail::encode_420_impl<true, 0x05, true, true>(src, W, H, dst, cap, out_size, slice_rows);
    case MODE_SHARED245RAW: return detail::encode_420_impl<true, 0x0D, true, true>(src, W, H, dst, cap, out_size, slice_rows);
    default: return DEC_ERR_UNSUPPORTED;
    }
}
inline int encode_frame(int layout, const uint8_t* src, uint32_t W, uint32_t H, uint8_t* dst,
                        size_t cap, size_t* out_size, int mode, uint32_t slice_rows = 0) {
    if (layout == LAYOUT_I420) return encode_i420(src, W, H, dst, cap, out_size, mode, slice_rows);
    if (layout == LAYOUT_NV12) return encode_nv12(src, W, H, dst, cap, out_size, mode, slice_rows);
    return DEC_ERR_ARGUMENT;
}

} // namespace qnhybrid

#endif // QN_HYBRID_ENCODE_HPP
