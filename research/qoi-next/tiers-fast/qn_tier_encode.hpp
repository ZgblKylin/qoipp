// QOI Next "tiers-fast" experimental codec (encoder).
// EXPERIMENT ONLY: emits the experimental tier stream defined in
// qn_tier_decode.hpp (flags bit 10 set; DIFF3=0x06 / DIFF5=0x07 / DIFF6=0x08
// added to the baseline RUN/DIFF2/DIFF4/RAW/INDEX tags).
//
// Full policy:  RUN -> INDEX -> smallest b in {2,3,4,5,6} that fits all 16
//               signed residuals -> RAW.
// 2_4 policy:   RUN -> INDEX -> DIFF2 -> DIFF4 -> RAW (ablation only; same
//               tag/tier machinery, tiers 3/5/6 disabled; payload bytes match
//               prototype qn_encode for a given dictionary mode).
// Only full non-RUN/non-INDEX blocks write the dictionary; tails are raw.
#ifndef QN_TIER_ENCODE_HPP
#define QN_TIER_ENCODE_HPP

#include "qn_tier_decode.hpp"

namespace qntier {
namespace detail {

QNT_ALWAYS_INLINE uint64_t enc_ld64(const uint8_t* p) { return ld64(p); }

QNT_ALWAYS_INLINE void enc_put32(uint8_t* p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu);
    p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

struct EncState {
    alignas(16) uint8_t dict[64][16];
    uint8_t valid[64];
    uint8_t wptr;
    uint32_t tags;
};

QNT_ALWAYS_INLINE void enc_write_header(uint8_t* dst, uint32_t model, uint32_t sampling,
                                        uint32_t W, uint32_t H, int D) {
    std::memset(dst, 0, 32u);
    dst[0] = 'Q'; dst[1] = 'N'; dst[2] = 'X'; dst[3] = 'T';
    dst[4] = 1u; dst[5] = (uint8_t)model; dst[6] = (uint8_t)sampling; dst[7] = 0u;
    enc_put32(dst + 8, W);
    enc_put32(dst + 12, H);
    enc_put32(dst + 16, stream_flags(D));
}

// Scalar bit writer for tier payloads (used by the portable fallback and by
// the rare 5/6-bit tiers on the SSE2 path).
template <int B>
QNT_ALWAYS_INLINE void emit_residual_bits(const uint8_t* res, uint8_t*& out) {
    const uint32_t mask = (1u << B) - 1u;
    uint64_t acc = 0;
    int bits = 0;
    uint8_t* q = out + 1;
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
    out = q;
}

QNT_ALWAYS_INLINE void emit_tier2_from_vals(const uint8_t* vals, uint8_t left, uint8_t*& out) {
    uint32_t w2 = 0;
    int prev = left;
    for (int i = 0; i < 16; ++i) {
        const uint8_t db = (uint8_t)(vals[i] - (uint8_t)prev);
        w2 |= (uint32_t)(db & 3u) << (2 * i);
        prev = vals[i];
    }
    out[0] = TAG_DIFF2;
    st32(out + 1, w2);
    out += 5u;
}

#if defined(__SSE2__)
QNT_ALWAYS_INLINE int bad_mask(__m128i res, int hi, int lo) {
    const __m128i bhi = _mm_cmpgt_epi8(res, _mm_set1_epi8((char)hi));
    const __m128i blo = _mm_cmpgt_epi8(_mm_set1_epi8((char)lo), res);
    return _mm_movemask_epi8(_mm_or_si128(bhi, blo));
}

// 3-bit packing: each 32-bit lane of (res & 7) holds four residuals; fold
// their low 3 bits into a 12-bit group, then concatenate four groups -> 6 B.
QNT_ALWAYS_INLINE void emit_tier3(__m128i res, uint8_t*& out) {
    const __m128i m = _mm_and_si128(res, _mm_set1_epi8(7));
    uint32_t lanes[4];
    lanes[0] = (uint32_t)_mm_cvtsi128_si32(m);
    lanes[1] = (uint32_t)_mm_cvtsi128_si32(_mm_srli_si128(m, 4));
    lanes[2] = (uint32_t)_mm_cvtsi128_si32(_mm_srli_si128(m, 8));
    lanes[3] = (uint32_t)_mm_cvtsi128_si32(_mm_srli_si128(m, 12));
    uint64_t w = 0;
    for (int i = 0; i < 4; ++i) {
        const uint32_t v = lanes[i];
        const uint32_t p = (v & 7u) | ((v >> 5) & 0x38u) | ((v >> 10) & 0x1C0u) | ((v >> 15) & 0xE00u);
        w |= (uint64_t)p << (12 * i);
    }
    out[0] = TAG_DIFF3;
    std::memcpy(out + 1, &w, 6);
    out += 7u;
}

QNT_ALWAYS_INLINE void emit_tier4(__m128i res, uint8_t*& out) {
    const __m128i lo = _mm_and_si128(res, _mm_set1_epi16(0x000F));
    const __m128i hi = _mm_and_si128(_mm_srli_epi16(res, 4), _mm_set1_epi16(0x00F0));
    const __m128i packed = _mm_packus_epi16(_mm_or_si128(lo, hi), _mm_setzero_si128());
    const uint64_t w4 = (uint64_t)_mm_cvtsi128_si64(packed);
    out[0] = TAG_DIFF4;
    st64(out + 1, w4);
    out += 9u;
}

template <int B>
QNT_ALWAYS_INLINE void emit_tier_wide(__m128i res, uint8_t*& out) {
    alignas(16) uint8_t r[16];
    _mm_store_si128(reinterpret_cast<__m128i*>(r), res);
    out[0] = (B == 5) ? TAG_DIFF5 : TAG_DIFF6;
    emit_residual_bits<B>(r, out);
}
#endif

template <int D, int POLICY>
QNT_ALWAYS_INLINE void enc_block(EncState& st, const uint8_t* vals, uint32_t len,
                                 uint8_t& left, uint8_t*& out) {
    if (len < 16u) {
        std::memcpy(out, vals, len);
        out += len;
        left = vals[len - 1u];
        return;
    }
    st.tags++;
    const uint64_t b = bcast8(left);
    if (enc_ld64(vals) == b && enc_ld64(vals + 8) == b) {
        *out++ = TAG_RUN;
        return;
    }
    int direct_slot = -1;
    if (D == DICT_DIRECT) {
        const uint32_t slot = fnv_slot(vals);
        if (st.valid[slot] && std::memcmp(st.dict[slot], vals, 16u) == 0) {
            *out++ = (uint8_t)(TAG_INDEX_BASE + slot);
            left = vals[15];
            return;
        }
        direct_slot = (int)slot;
    } else if (D == DICT_FIFO) {
        const uint64_t a = enc_ld64(vals), c = enc_ld64(vals + 8);
        int hit = -1;
        for (int s = 0; s < 64; ++s) {
            if (st.valid[s] && enc_ld64(st.dict[s]) == a && enc_ld64(st.dict[s] + 8) == c) { hit = s; break; }
        }
        if (hit >= 0) {
            *out++ = (uint8_t)(TAG_INDEX_BASE + hit);
            left = vals[15];
            return;
        }
    }
#if defined(__SSE2__)
    const __m128i v = _mm_loadu_si128(reinterpret_cast<const __m128i*>(vals));
    __m128i prevv = _mm_slli_si128(v, 1);
    prevv = _mm_or_si128(prevv, _mm_cvtsi32_si128((int)left));
    const __m128i res = _mm_sub_epi8(v, prevv);
    if (bad_mask(res, 1, -2) == 0) {
        emit_tier2_from_vals(vals, left, out);
    } else if (POLICY == TIERS_FULL && bad_mask(res, 3, -4) == 0) {
        emit_tier3(res, out);
    } else if (bad_mask(res, 7, -8) == 0) {
        emit_tier4(res, out);
    } else if (POLICY == TIERS_FULL && bad_mask(res, 15, -16) == 0) {
        emit_tier_wide<5>(res, out);
    } else if (POLICY == TIERS_FULL && bad_mask(res, 31, -32) == 0) {
        emit_tier_wide<6>(res, out);
    } else {
        out[0] = TAG_RAW;
        std::memcpy(out + 1, vals, 16u);
        out += 17u;
    }
#else
    alignas(16) uint8_t res[16];
    int need = 0;
    uint8_t prev = left;
    for (int i = 0; i < 16; ++i) {
        res[i] = (uint8_t)(vals[i] - prev);
        prev = vals[i];
        const int r = (int)(int8_t)res[i];
        int bneed = 0;
        for (int bb = 1; bb <= 8; ++bb) {
            const int lo = -(1 << (bb - 1)), hi = (1 << (bb - 1)) - 1;
            if (r >= lo && r <= hi) { bneed = bb; break; }
        }
        if (bneed > need) need = bneed;
    }
    int b;
    if (need <= 2) b = 2;
    else if (need == 3) b = (POLICY == TIERS_FULL) ? 3 : 4;
    else if (need == 4) b = 4;
    else if (need == 5) b = (POLICY == TIERS_FULL) ? 5 : 8;
    else if (need == 6) b = (POLICY == TIERS_FULL) ? 6 : 8;
    else b = 8;
    if (b == 2) emit_tier2_from_vals(vals, left, out);
    else if (b == 3) { out[0] = TAG_DIFF3; emit_residual_bits<3>(res, out); }
    else if (b == 4) { out[0] = TAG_DIFF4; emit_residual_bits<4>(res, out); }
    else if (b == 5) { out[0] = TAG_DIFF5; emit_residual_bits<5>(res, out); }
    else if (b == 6) { out[0] = TAG_DIFF6; emit_residual_bits<6>(res, out); }
    else { out[0] = TAG_RAW; std::memcpy(out + 1, vals, 16u); out += 17u; }
#endif
    left = vals[15];
    if (D == DICT_DIRECT) {
        std::memcpy(st.dict[direct_slot], vals, 16u);
        st.valid[direct_slot] = 1u;
    } else if (D == DICT_FIFO) {
        const uint32_t s = st.wptr;
        st.wptr = (uint8_t)((s + 1u) & 63u);
        std::memcpy(st.dict[s], vals, 16u);
        st.valid[s] = 1u;
    }
}

inline size_t enc_bound_rgb(uint32_t W, uint32_t H) {
    return 32u + (size_t)W * (size_t)H * 3u + (size_t)H * (W / 16u) * 3u;
}
inline size_t enc_bound_420(uint32_t W, uint32_t H, uint32_t cw, uint32_t ch) {
    return 32u + (size_t)W * (size_t)H + 2u * (size_t)cw * (size_t)ch
           + (size_t)H * (W / 16u) + 2u * (size_t)ch * (cw / 16u);
}

template <int D, int POLICY>
int encode_rgb24_impl(const uint8_t* src, uint32_t W, uint32_t H, uint8_t* dst,
                      size_t cap, size_t* out_size) {
    if (!src || !dst) return DEC_ERR_ARGUMENT;
    if (W == 0u || H == 0u) return DEC_ERR_DIMENSION;
    if (cap < enc_bound_rgb(W, H)) return DEC_ERR_CAPACITY;
    enc_write_header(dst, 0u, 0u, W, H, D);
    EncState st;
    std::memset(&st, 0, sizeof st);
    uint8_t* out = dst + 32u;
    const uint32_t full = W / 16u;
    const uint32_t rem = W % 16u;
    for (uint32_t y = 0; y < H; ++y) {
        uint8_t lr = 0, lg = 0, lb = 0;
        const uint8_t* row = src + (size_t)y * (size_t)W * 3u;
        for (uint32_t gx = 0; gx < full; ++gx) {
            alignas(16) uint8_t r[16], g[16], b[16];
            const uint8_t* p = row + (size_t)gx * 48u;
            for (int i = 0; i < 16; ++i) { r[i] = p[3 * i + 0]; g[i] = p[3 * i + 1]; b[i] = p[3 * i + 2]; }
            enc_block<D, POLICY>(st, r, 16u, lr, out);
            enc_block<D, POLICY>(st, g, 16u, lg, out);
            enc_block<D, POLICY>(st, b, 16u, lb, out);
        }
        if (rem != 0u) {
            alignas(16) uint8_t r[16], g[16], b[16];
            const uint8_t* p = row + (size_t)full * 48u;
            for (uint32_t i = 0; i < rem; ++i) { r[i] = p[3u * i + 0u]; g[i] = p[3u * i + 1u]; b[i] = p[3u * i + 2u]; }
            enc_block<D, POLICY>(st, r, rem, lr, out);
            enc_block<D, POLICY>(st, g, rem, lg, out);
            enc_block<D, POLICY>(st, b, rem, lb, out);
        }
    }
    enc_put32(dst + 24, st.tags);
    if (out_size) *out_size = (size_t)(out - dst);
    return DEC_OK;
}

template <bool NV12, int D, int POLICY>
int encode_420_impl(const uint8_t* src, uint32_t W, uint32_t H, uint8_t* dst,
                    size_t cap, size_t* out_size) {
    if (!src || !dst) return DEC_ERR_ARGUMENT;
    if (W == 0u || H == 0u) return DEC_ERR_DIMENSION;
    const uint32_t cw = (W + 1u) / 2u;
    const uint32_t ch = (H + 1u) / 2u;
    const size_t ysize = (size_t)W * (size_t)H;
    const size_t csize = (size_t)cw * (size_t)ch;
    if (cap < enc_bound_420(W, H, cw, ch)) return DEC_ERR_CAPACITY;
    const uint8_t* yp = src;
    const uint8_t* up = src + ysize;
    const uint8_t* vp = NV12 ? nullptr : (up + csize);
    enc_write_header(dst, 1u, 2u, W, H, D);
    EncState st;
    std::memset(&st, 0, sizeof st);
    uint8_t* out = dst + 32u;
    if ((W % 32u == 0u) && ((H & 1u) == 0u)) {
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
                enc_block<D, POLICY>(st, row0 + x0, 16u, lY0, out);
                enc_block<D, POLICY>(st, row0 + x0 + 16u, 16u, lY0, out);
                enc_block<D, POLICY>(st, row1 + x0, 16u, lY1, out);
                enc_block<D, POLICY>(st, row1 + x0 + 16u, 16u, lY1, out);
                if (NV12) {
                    alignas(16) uint8_t ub[16], vb[16];
                    const uint8_t* p = urow + (size_t)cx * 2u;
                    for (int i = 0; i < 16; ++i) { ub[i] = p[2 * i + 0]; vb[i] = p[2 * i + 1]; }
                    enc_block<D, POLICY>(st, ub, 16u, lU, out);
                    enc_block<D, POLICY>(st, vb, 16u, lV, out);
                } else {
                    enc_block<D, POLICY>(st, urow + cx, 16u, lU, out);
                    enc_block<D, POLICY>(st, vrow + cx, 16u, lV, out);
                }
            }
        }
    } else {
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
                enc_block<D, POLICY>(st, row0 + x0, l0, lY0, out);
                if (l1) enc_block<D, POLICY>(st, row0 + x1, l1, lY0, out);
                if (lower) {
                    enc_block<D, POLICY>(st, row1 + x0, l0, lY1, out);
                    if (l1) enc_block<D, POLICY>(st, row1 + x1, l1, lY1, out);
                }
                if (lc) {
                    if (NV12) {
                        alignas(16) uint8_t ub[16], vb[16];
                        const uint8_t* p = urow + (size_t)cx * 2u;
                        for (uint32_t i = 0; i < lc; ++i) { ub[i] = p[2u * i + 0u]; vb[i] = p[2u * i + 1u]; }
                        enc_block<D, POLICY>(st, ub, lc, lU, out);
                        enc_block<D, POLICY>(st, vb, lc, lV, out);
                    } else {
                        enc_block<D, POLICY>(st, urow + cx, lc, lU, out);
                        enc_block<D, POLICY>(st, vrow + cx, lc, lV, out);
                    }
                }
            }
        }
    }
    enc_put32(dst + 24, st.tags);
    if (out_size) *out_size = (size_t)(out - dst);
    return DEC_OK;
}

} // namespace detail

inline int encode_rgb24(const uint8_t* src, uint32_t W, uint32_t H, uint8_t* dst,
                        size_t cap, size_t* out_size, int dict, int policy = TIERS_FULL) {
    if (policy == TIERS_FULL) {
        if (dict == DICT_DIRECT) return detail::encode_rgb24_impl<DICT_DIRECT, TIERS_FULL>(src, W, H, dst, cap, out_size);
        if (dict == DICT_NONE) return detail::encode_rgb24_impl<DICT_NONE, TIERS_FULL>(src, W, H, dst, cap, out_size);
        if (dict == DICT_FIFO) return detail::encode_rgb24_impl<DICT_FIFO, TIERS_FULL>(src, W, H, dst, cap, out_size);
    } else {
        if (dict == DICT_DIRECT) return detail::encode_rgb24_impl<DICT_DIRECT, TIERS_2_4>(src, W, H, dst, cap, out_size);
        if (dict == DICT_NONE) return detail::encode_rgb24_impl<DICT_NONE, TIERS_2_4>(src, W, H, dst, cap, out_size);
        if (dict == DICT_FIFO) return detail::encode_rgb24_impl<DICT_FIFO, TIERS_2_4>(src, W, H, dst, cap, out_size);
    }
    return DEC_ERR_UNSUPPORTED;
}

inline int encode_i420(const uint8_t* src, uint32_t W, uint32_t H, uint8_t* dst,
                       size_t cap, size_t* out_size, int dict, int policy = TIERS_FULL) {
    if (policy == TIERS_FULL) {
        if (dict == DICT_DIRECT) return detail::encode_420_impl<false, DICT_DIRECT, TIERS_FULL>(src, W, H, dst, cap, out_size);
        if (dict == DICT_NONE) return detail::encode_420_impl<false, DICT_NONE, TIERS_FULL>(src, W, H, dst, cap, out_size);
        if (dict == DICT_FIFO) return detail::encode_420_impl<false, DICT_FIFO, TIERS_FULL>(src, W, H, dst, cap, out_size);
    } else {
        if (dict == DICT_DIRECT) return detail::encode_420_impl<false, DICT_DIRECT, TIERS_2_4>(src, W, H, dst, cap, out_size);
        if (dict == DICT_NONE) return detail::encode_420_impl<false, DICT_NONE, TIERS_2_4>(src, W, H, dst, cap, out_size);
        if (dict == DICT_FIFO) return detail::encode_420_impl<false, DICT_FIFO, TIERS_2_4>(src, W, H, dst, cap, out_size);
    }
    return DEC_ERR_UNSUPPORTED;
}

inline int encode_nv12(const uint8_t* src, uint32_t W, uint32_t H, uint8_t* dst,
                       size_t cap, size_t* out_size, int dict, int policy = TIERS_FULL) {
    if (policy == TIERS_FULL) {
        if (dict == DICT_DIRECT) return detail::encode_420_impl<true, DICT_DIRECT, TIERS_FULL>(src, W, H, dst, cap, out_size);
        if (dict == DICT_NONE) return detail::encode_420_impl<true, DICT_NONE, TIERS_FULL>(src, W, H, dst, cap, out_size);
        if (dict == DICT_FIFO) return detail::encode_420_impl<true, DICT_FIFO, TIERS_FULL>(src, W, H, dst, cap, out_size);
    } else {
        if (dict == DICT_DIRECT) return detail::encode_420_impl<true, DICT_DIRECT, TIERS_2_4>(src, W, H, dst, cap, out_size);
        if (dict == DICT_NONE) return detail::encode_420_impl<true, DICT_NONE, TIERS_2_4>(src, W, H, dst, cap, out_size);
        if (dict == DICT_FIFO) return detail::encode_420_impl<true, DICT_FIFO, TIERS_2_4>(src, W, H, dst, cap, out_size);
    }
    return DEC_ERR_UNSUPPORTED;
}

} // namespace qntier

#endif // QN_TIER_ENCODE_HPP
