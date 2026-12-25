// QOI Next "lean-alpha" experimental codec (encoder).
//
// EXPERIMENT ONLY.  Emits the stream defined in qn_alpha_decode.hpp for a
// compile-time tier mask.  For a full 16-sample block the encoder picks the
// smallest enabled tier whose signed residual range holds every sample; a
// residual that fits no enabled tier is emitted as RAW.  RUN, DIFF2, DIFF4
// and RAW keep their prototype tags and payload layout; DIFF5 uses tag 0x07
// (lean extension) with 10 payload bytes.
//
// Alpha support follows prototype/README.md block order and left-value rules:
//   RGB groups:   R, G, B, A (16 pixels each; A uses its own row left);
//   4:2:0 groups: Y upper-left, Y upper-right, Y lower-left, Y lower-right,
//                 U, V, A upper-left, A upper-right, A lower-left, A lower-right.
// Short tails are raw bytes without a tag and do not enter total_tags.
//
// The header (including total_tags, computed from geometry) is written once
// before the first payload byte; the encoder never rewrites it.  Input is
// read once in scan-group order and output is only appended.
#ifndef QN_ALPHA_ENCODE_HPP
#define QN_ALPHA_ENCODE_HPP

#include "qn_alpha_decode.hpp"

namespace qnalpha {
namespace detail {

QNL_ALWAYS_INLINE uint64_t enc_bcast8(uint8_t v) { return 0x0101010101010101ULL * (uint64_t)v; }

QNL_ALWAYS_INLINE void put32(uint8_t* p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu);
    p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

template <int MASK>
QNL_ALWAYS_INLINE void enc_write_header(uint8_t* dst, int layout, uint32_t W, uint32_t H) {
    std::memset(dst, 0, 32u);
    dst[0] = 'Q'; dst[1] = 'N'; dst[2] = 'X'; dst[3] = 'T';
    dst[4] = 1u;
    dst[5] = (uint8_t)layout_model(layout);
    dst[6] = (uint8_t)layout_sampling(layout);
    dst[7] = (uint8_t)layout_alpha(layout);
    put32(dst + 8, W);
    put32(dst + 12, H);
    put32(dst + 16, stream_flags(MASK));
    put32(dst + 24, (uint32_t)expected_full_tags(layout, W, H));
}

// Scalar bit writer: tag at out[0], then 16 residuals packed LSB-first.
template <int B>
QNL_ALWAYS_INLINE void emit_residual_bits(const uint8_t* res, uint8_t*& out) {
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

QNL_ALWAYS_INLINE void emit_tier2_from_vals(const uint8_t* vals, uint8_t left, uint8_t*& out) {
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

#if QNL_HAVE_SSE2
QNL_ALWAYS_INLINE int bad_mask(__m128i res, int hi, int lo) {
    const __m128i bhi = _mm_cmpgt_epi8(res, _mm_set1_epi8((char)hi));
    const __m128i blo = _mm_cmpgt_epi8(_mm_set1_epi8((char)lo), res);
    return _mm_movemask_epi8(_mm_or_si128(bhi, blo));
}

// 3-bit packing: each 32-bit lane of (res & 7) holds four residuals; fold
// their low 3 bits into a 12-bit group, then concatenate four groups -> 6 B.
QNL_ALWAYS_INLINE void emit_tier3(__m128i res, uint8_t*& out) {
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

QNL_ALWAYS_INLINE void emit_tier4(__m128i res, uint8_t*& out) {
    const __m128i lo = _mm_and_si128(res, _mm_set1_epi16(0x000F));
    const __m128i hi = _mm_and_si128(_mm_srli_epi16(res, 4), _mm_set1_epi16(0x00F0));
    const __m128i packed = _mm_packus_epi16(_mm_or_si128(lo, hi), _mm_setzero_si128());
    const uint64_t w4 = (uint64_t)_mm_cvtsi128_si64(packed);
    out[0] = TAG_DIFF4;
    st64(out + 1, w4);
    out += 9u;
}

template <int B>
QNL_ALWAYS_INLINE void emit_tier_wide(__m128i res, uint8_t*& out) {
    alignas(16) uint8_t r[16];
    _mm_store_si128(reinterpret_cast<__m128i*>(r), res);
    out[0] = (B == 5) ? TAG_DIFF5 : TAG_DIFF6;
    emit_residual_bits<B>(r, out);
}
#endif

// Encodes one block of len <= 16 samples.  A short block is raw bytes with
// no tag; a full block is tagged and classified.  No dictionary is used.
template <int MASK>
QNL_ALWAYS_INLINE void enc_block(const uint8_t* vals, uint32_t len, uint8_t& left, uint8_t*& out) {
    if (len < 16u) {
        std::memcpy(out, vals, len);
        out += len;
        left = vals[len - 1u];
        return;
    }
    const uint64_t b8 = enc_bcast8(left);
    if (ld64(vals) == b8 && ld64(vals + 8) == b8) {
        *out++ = TAG_RUN;
        return;
    }
#if QNL_HAVE_SSE2
    const __m128i v = _mm_loadu_si128(reinterpret_cast<const __m128i*>(vals));
    __m128i prevv = _mm_slli_si128(v, 1);
    prevv = _mm_or_si128(prevv, _mm_cvtsi32_si128((int)left));
    const __m128i res = _mm_sub_epi8(v, prevv);
    if (bad_mask(res, 1, -2) == 0) {
        emit_tier2_from_vals(vals, left, out);
    } else if ((MASK & 0x02) && bad_mask(res, 3, -4) == 0) {
        emit_tier3(res, out);
    } else if (bad_mask(res, 7, -8) == 0) {
        emit_tier4(res, out);
    } else if ((MASK & 0x08) && bad_mask(res, 15, -16) == 0) {
        emit_tier_wide<5>(res, out);
    } else if ((MASK & 0x10) && bad_mask(res, 31, -32) == 0) {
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
        int bneed = 8;
        for (int bb = 1; bb <= 8; ++bb) {
            const int lo = -(1 << (bb - 1)), hi = (1 << (bb - 1)) - 1;
            if (r >= lo && r <= hi) { bneed = bb; break; }
        }
        if (bneed > need) need = bneed;
    }
    int b = 8;
    for (int cand = 2; cand <= 6; ++cand) {
        if ((MASK & (1 << (cand - 2))) && need <= cand) { b = cand; break; }
    }
    if (b == 2) emit_tier2_from_vals(vals, left, out);
    else if (b == 3) { out[0] = TAG_DIFF3; emit_residual_bits<3>(res, out); }
    else if (b == 4) { out[0] = TAG_DIFF4; emit_residual_bits<4>(res, out); }
    else if (b == 5) { out[0] = TAG_DIFF5; emit_residual_bits<5>(res, out); }
    else if (b == 6) { out[0] = TAG_DIFF6; emit_residual_bits<6>(res, out); }
    else { out[0] = TAG_RAW; std::memcpy(out + 1, vals, 16u); out += 17u; }
#endif
    left = vals[15];
}

template <bool ALPHA, int MASK>
int encode_rgb_impl(const uint8_t* src, uint32_t W, uint32_t H, uint8_t* dst,
                    size_t cap, size_t* out_size) {
    const int layout = ALPHA ? LAYOUT_RGBA32 : LAYOUT_RGB24;
    if (!src || !dst) return DEC_ERR_ARGUMENT;
    if (W == 0u || H == 0u) return DEC_ERR_DIMENSION;
    if (cap < encode_bound(layout, W, H)) return DEC_ERR_CAPACITY;
    enc_write_header<MASK>(dst, layout, W, H);
    uint8_t* out = dst + 32u;
    const uint32_t channels = ALPHA ? 4u : 3u;
    const uint32_t full = W / 16u;
    const uint32_t rem = W % 16u;
    for (uint32_t y = 0; y < H; ++y) {
        uint8_t lr = 0, lg = 0, lb = 0, la = 0;
        const uint8_t* row = src + (size_t)y * (size_t)W * channels;
        for (uint32_t gx = 0; gx < full; ++gx) {
            alignas(16) uint8_t r[16], g[16], b[16], a[16];
            const uint8_t* p = row + (size_t)gx * 16u * channels;
            for (int i = 0; i < 16; ++i) {
                r[i] = p[channels * (uint32_t)i + 0u];
                g[i] = p[channels * (uint32_t)i + 1u];
                b[i] = p[channels * (uint32_t)i + 2u];
                if (ALPHA) a[i] = p[channels * (uint32_t)i + 3u];
            }
            enc_block<MASK>(r, 16u, lr, out);
            enc_block<MASK>(g, 16u, lg, out);
            enc_block<MASK>(b, 16u, lb, out);
            if (ALPHA) enc_block<MASK>(a, 16u, la, out);
        }
        if (rem != 0u) {
            alignas(16) uint8_t r[16], g[16], b[16], a[16];
            const uint8_t* p = row + (size_t)full * 16u * channels;
            for (uint32_t i = 0; i < rem; ++i) {
                r[i] = p[channels * i + 0u];
                g[i] = p[channels * i + 1u];
                b[i] = p[channels * i + 2u];
                if (ALPHA) a[i] = p[channels * i + 3u];
            }
            enc_block<MASK>(r, rem, lr, out);
            enc_block<MASK>(g, rem, lg, out);
            enc_block<MASK>(b, rem, lb, out);
            if (ALPHA) enc_block<MASK>(a, rem, la, out);
        }
    }
    if (out_size) *out_size = (size_t)(out - dst);
    return DEC_OK;
}

template <bool NV12, bool ALPHA, int MASK>
int encode_420_impl(const uint8_t* src, uint32_t W, uint32_t H, uint8_t* dst,
                    size_t cap, size_t* out_size) {
    const int layout = ALPHA ? (NV12 ? LAYOUT_NV12A : LAYOUT_YUVA420P) : (NV12 ? LAYOUT_NV12 : LAYOUT_I420);
    if (!src || !dst) return DEC_ERR_ARGUMENT;
    if (W == 0u || H == 0u) return DEC_ERR_DIMENSION;
    if (cap < encode_bound(layout, W, H)) return DEC_ERR_CAPACITY;
    const uint32_t cw = (W + 1u) / 2u;
    const uint32_t ch = (H + 1u) / 2u;
    const size_t ysize = (size_t)W * (size_t)H;
    const size_t csize = (size_t)cw * (size_t)ch;
    const uint8_t* yp = src;
    const uint8_t* up = src + ysize;
    const uint8_t* vp = NV12 ? nullptr : (up + csize);
    const uint8_t* ap = src + ysize + 2u * csize;
    enc_write_header<MASK>(dst, layout, W, H);
    uint8_t* out = dst + 32u;
    if ((W % 32u == 0u) && ((H & 1u) == 0u)) {
        const uint32_t groups_x = W / 32u;
        const uint32_t group_rows = H / 2u;
        for (uint32_t gy = 0; gy < group_rows; ++gy) {
            uint8_t lY0 = 0, lY1 = 0, lU = 0, lV = 0, lA0 = 0, lA1 = 0;
            const uint8_t* row0 = yp + (size_t)(gy * 2u) * W;
            const uint8_t* row1 = row0 + W;
            const uint8_t* arow0 = ALPHA ? (ap + (size_t)(gy * 2u) * W) : nullptr;
            const uint8_t* arow1 = ALPHA ? (arow0 + W) : nullptr;
            const uint8_t* urow = NV12 ? (up + (size_t)gy * (size_t)cw * 2u) : (up + (size_t)gy * cw);
            const uint8_t* vrow = NV12 ? nullptr : (vp + (size_t)gy * cw);
            for (uint32_t gx = 0; gx < groups_x; ++gx) {
                const uint32_t x0 = gx * 32u;
                const uint32_t cx = gx * 16u;
                enc_block<MASK>(row0 + x0, 16u, lY0, out);
                enc_block<MASK>(row0 + x0 + 16u, 16u, lY0, out);
                enc_block<MASK>(row1 + x0, 16u, lY1, out);
                enc_block<MASK>(row1 + x0 + 16u, 16u, lY1, out);
                if (NV12) {
                    alignas(16) uint8_t ub[16], vb[16];
                    const uint8_t* p = urow + (size_t)cx * 2u;
                    for (int i = 0; i < 16; ++i) { ub[i] = p[2 * i + 0]; vb[i] = p[2 * i + 1]; }
                    enc_block<MASK>(ub, 16u, lU, out);
                    enc_block<MASK>(vb, 16u, lV, out);
                } else {
                    enc_block<MASK>(urow + cx, 16u, lU, out);
                    enc_block<MASK>(vrow + cx, 16u, lV, out);
                }
                if (ALPHA) {
                    enc_block<MASK>(arow0 + x0, 16u, lA0, out);
                    enc_block<MASK>(arow0 + x0 + 16u, 16u, lA0, out);
                    enc_block<MASK>(arow1 + x0, 16u, lA1, out);
                    enc_block<MASK>(arow1 + x0 + 16u, 16u, lA1, out);
                }
            }
        }
    } else {
        const uint32_t groups_x = (W + 31u) / 32u;
        const uint32_t group_rows = (H + 1u) / 2u;
        for (uint32_t gy = 0; gy < group_rows; ++gy) {
            uint8_t lY0 = 0, lY1 = 0, lU = 0, lV = 0, lA0 = 0, lA1 = 0;
            const uint32_t y0 = gy * 2u;
            const bool lower = (y0 + 1u < H);
            const uint8_t* row0 = yp + (size_t)y0 * W;
            const uint8_t* row1 = lower ? (yp + (size_t)(y0 + 1u) * W) : nullptr;
            const uint8_t* arow0 = ALPHA ? (ap + (size_t)y0 * W) : nullptr;
            const uint8_t* arow1 = (ALPHA && lower) ? (ap + (size_t)(y0 + 1u) * W) : nullptr;
            const uint8_t* urow = NV12 ? (up + (size_t)gy * (size_t)cw * 2u) : (up + (size_t)gy * cw);
            const uint8_t* vrow = NV12 ? nullptr : (vp + (size_t)gy * cw);
            for (uint32_t gx = 0; gx < groups_x; ++gx) {
                const uint32_t x0 = gx * 32u;
                const uint32_t l0 = (W - x0 > 16u) ? 16u : (W - x0);
                const uint32_t x1 = x0 + 16u;
                const uint32_t l1 = (x1 < W) ? ((W - x1 > 16u) ? 16u : (W - x1)) : 0u;
                const uint32_t cx = gx * 16u;
                const uint32_t lc = (cx < cw) ? ((cw - cx > 16u) ? 16u : (cw - cx)) : 0u;
                enc_block<MASK>(row0 + x0, l0, lY0, out);
                if (l1) enc_block<MASK>(row0 + x1, l1, lY0, out);
                if (lower) {
                    enc_block<MASK>(row1 + x0, l0, lY1, out);
                    if (l1) enc_block<MASK>(row1 + x1, l1, lY1, out);
                }
                if (lc) {
                    if (NV12) {
                        alignas(16) uint8_t ub[16], vb[16];
                        const uint8_t* p = urow + (size_t)cx * 2u;
                        for (uint32_t i = 0; i < lc; ++i) { ub[i] = p[2u * i + 0u]; vb[i] = p[2u * i + 1u]; }
                        enc_block<MASK>(ub, lc, lU, out);
                        enc_block<MASK>(vb, lc, lV, out);
                    } else {
                        enc_block<MASK>(urow + cx, lc, lU, out);
                        enc_block<MASK>(vrow + cx, lc, lV, out);
                    }
                }
                if (ALPHA) {
                    enc_block<MASK>(arow0 + x0, l0, lA0, out);
                    if (l1) enc_block<MASK>(arow0 + x1, l1, lA0, out);
                    if (lower) {
                        enc_block<MASK>(arow1 + x0, l0, lA1, out);
                        if (l1) enc_block<MASK>(arow1 + x1, l1, lA1, out);
                    }
                }
            }
        }
    }
    if (out_size) *out_size = (size_t)(out - dst);
    return DEC_OK;
}

} // namespace detail

inline int encode_rgb24(const uint8_t* src, uint32_t W, uint32_t H, uint8_t* dst,
                        size_t cap, size_t* out_size, int policy) {
    switch (policy) {
    case POLICY_2_4: return detail::encode_rgb_impl<false, 0x05>(src, W, H, dst, cap, out_size);
    case POLICY_2_3_4: return detail::encode_rgb_impl<false, 0x07>(src, W, H, dst, cap, out_size);
    case POLICY_2_4_5: return detail::encode_rgb_impl<false, 0x0D>(src, W, H, dst, cap, out_size);
    case POLICY_2_3_4_5: return detail::encode_rgb_impl<false, 0x0F>(src, W, H, dst, cap, out_size);
    case POLICY_FULL: return detail::encode_rgb_impl<false, 0x1F>(src, W, H, dst, cap, out_size);
    default: break;
    }
    return DEC_ERR_UNSUPPORTED;
}
inline int encode_rgba32(const uint8_t* src, uint32_t W, uint32_t H, uint8_t* dst,
                         size_t cap, size_t* out_size, int policy) {
    switch (policy) {
    case POLICY_2_4: return detail::encode_rgb_impl<true, 0x05>(src, W, H, dst, cap, out_size);
    case POLICY_2_3_4: return detail::encode_rgb_impl<true, 0x07>(src, W, H, dst, cap, out_size);
    case POLICY_2_4_5: return detail::encode_rgb_impl<true, 0x0D>(src, W, H, dst, cap, out_size);
    case POLICY_2_3_4_5: return detail::encode_rgb_impl<true, 0x0F>(src, W, H, dst, cap, out_size);
    case POLICY_FULL: return detail::encode_rgb_impl<true, 0x1F>(src, W, H, dst, cap, out_size);
    default: break;
    }
    return DEC_ERR_UNSUPPORTED;
}
inline int encode_i420(const uint8_t* src, uint32_t W, uint32_t H, uint8_t* dst,
                       size_t cap, size_t* out_size, int policy) {
    switch (policy) {
    case POLICY_2_4: return detail::encode_420_impl<false, false, 0x05>(src, W, H, dst, cap, out_size);
    case POLICY_2_3_4: return detail::encode_420_impl<false, false, 0x07>(src, W, H, dst, cap, out_size);
    case POLICY_2_4_5: return detail::encode_420_impl<false, false, 0x0D>(src, W, H, dst, cap, out_size);
    case POLICY_2_3_4_5: return detail::encode_420_impl<false, false, 0x0F>(src, W, H, dst, cap, out_size);
    case POLICY_FULL: return detail::encode_420_impl<false, false, 0x1F>(src, W, H, dst, cap, out_size);
    default: break;
    }
    return DEC_ERR_UNSUPPORTED;
}
inline int encode_nv12(const uint8_t* src, uint32_t W, uint32_t H, uint8_t* dst,
                       size_t cap, size_t* out_size, int policy) {
    switch (policy) {
    case POLICY_2_4: return detail::encode_420_impl<true, false, 0x05>(src, W, H, dst, cap, out_size);
    case POLICY_2_3_4: return detail::encode_420_impl<true, false, 0x07>(src, W, H, dst, cap, out_size);
    case POLICY_2_4_5: return detail::encode_420_impl<true, false, 0x0D>(src, W, H, dst, cap, out_size);
    case POLICY_2_3_4_5: return detail::encode_420_impl<true, false, 0x0F>(src, W, H, dst, cap, out_size);
    case POLICY_FULL: return detail::encode_420_impl<true, false, 0x1F>(src, W, H, dst, cap, out_size);
    default: break;
    }
    return DEC_ERR_UNSUPPORTED;
}
inline int encode_yuva420p(const uint8_t* src, uint32_t W, uint32_t H, uint8_t* dst,
                           size_t cap, size_t* out_size, int policy) {
    switch (policy) {
    case POLICY_2_4: return detail::encode_420_impl<false, true, 0x05>(src, W, H, dst, cap, out_size);
    case POLICY_2_3_4: return detail::encode_420_impl<false, true, 0x07>(src, W, H, dst, cap, out_size);
    case POLICY_2_4_5: return detail::encode_420_impl<false, true, 0x0D>(src, W, H, dst, cap, out_size);
    case POLICY_2_3_4_5: return detail::encode_420_impl<false, true, 0x0F>(src, W, H, dst, cap, out_size);
    case POLICY_FULL: return detail::encode_420_impl<false, true, 0x1F>(src, W, H, dst, cap, out_size);
    default: break;
    }
    return DEC_ERR_UNSUPPORTED;
}
inline int encode_nv12a(const uint8_t* src, uint32_t W, uint32_t H, uint8_t* dst,
                        size_t cap, size_t* out_size, int policy) {
    switch (policy) {
    case POLICY_2_4: return detail::encode_420_impl<true, true, 0x05>(src, W, H, dst, cap, out_size);
    case POLICY_2_3_4: return detail::encode_420_impl<true, true, 0x07>(src, W, H, dst, cap, out_size);
    case POLICY_2_4_5: return detail::encode_420_impl<true, true, 0x0D>(src, W, H, dst, cap, out_size);
    case POLICY_2_3_4_5: return detail::encode_420_impl<true, true, 0x0F>(src, W, H, dst, cap, out_size);
    case POLICY_FULL: return detail::encode_420_impl<true, true, 0x1F>(src, W, H, dst, cap, out_size);
    default: break;
    }
    return DEC_ERR_UNSUPPORTED;
}

inline int encode_frame(int layout, const uint8_t* src, uint32_t W, uint32_t H, uint8_t* dst,
                        size_t cap, size_t* out_size, int policy) {
    switch (layout) {
    case LAYOUT_RGB24: return encode_rgb24(src, W, H, dst, cap, out_size, policy);
    case LAYOUT_RGBA32: return encode_rgba32(src, W, H, dst, cap, out_size, policy);
    case LAYOUT_I420: return encode_i420(src, W, H, dst, cap, out_size, policy);
    case LAYOUT_NV12: return encode_nv12(src, W, H, dst, cap, out_size, policy);
    case LAYOUT_YUVA420P: return encode_yuva420p(src, W, H, dst, cap, out_size, policy);
    case LAYOUT_NV12A: return encode_nv12a(src, W, H, dst, cap, out_size, policy);
    default: return DEC_ERR_ARGUMENT;
    }
}

} // namespace qnalpha

#endif // QN_ALPHA_ENCODE_HPP
