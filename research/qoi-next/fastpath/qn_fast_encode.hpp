// QOI Next fast-path research encoder: fixed-layout C++14 kernels producing the
// same single-slice baseline bitstream as qn_encode with default options
// (direct 64-slot dictionary, DIFF2 enabled, LEFT predictor) or dict=NONE.
#ifndef QN_FAST_ENCODE_HPP
#define QN_FAST_ENCODE_HPP

#include "qn_fast_decode.hpp"

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace qnfast {
namespace detail {

QNF_ALWAYS_INLINE uint64_t enc_ld64(const uint8_t* p) {
    uint64_t v;
    std::memcpy(&v, p, sizeof v);
    return v;
}

QNF_ALWAYS_INLINE void enc_put32(uint8_t* p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu);
    p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

struct EncState {
    alignas(16) uint8_t dict[64][16];
    uint8_t valid[64];
    uint32_t tags;
};

QNF_ALWAYS_INLINE void enc_write_header(uint8_t* dst, uint32_t model, uint32_t sampling,
                                        uint32_t W, uint32_t H, int D) {
    std::memset(dst, 0, 32u);
    dst[0] = 'Q'; dst[1] = 'N'; dst[2] = 'X'; dst[3] = 'T';
    dst[4] = 1u; dst[5] = (uint8_t)model; dst[6] = (uint8_t)sampling; dst[7] = 0u;
    enc_put32(dst + 8, W);
    enc_put32(dst + 12, H);
    enc_put32(dst + 16, (D == DICT_NONE) ? 4u : 5u);
}

// Writes one block's samples (len 1..16) and updates left/dictionary exactly
// like the prototype encoder.  Capacity is checked once by the caller.
template <int D>
QNF_ALWAYS_INLINE void enc_block(EncState& st, const uint8_t* vals, uint32_t len,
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
        *out++ = 0x00u;  // RUN
        return;
    }
    uint32_t slot = 0;
    if (D == DICT_DIRECT) {
        slot = fnv_slot(vals);
        if (st.valid[slot] && std::memcmp(st.dict[slot], vals, 16u) == 0) {
            *out++ = (uint8_t)(0x40u + slot);  // INDEX
            left = vals[15];
            return;
        }
    }
#if defined(__SSE2__)
    const __m128i v = _mm_loadu_si128(reinterpret_cast<const __m128i*>(vals));
    __m128i prevv = _mm_slli_si128(v, 1);
    prevv = _mm_or_si128(prevv, _mm_cvtsi32_si128((int)left));
    const __m128i res = _mm_sub_epi8(v, prevv);
    const __m128i bad2 = _mm_or_si128(_mm_cmpgt_epi8(res, _mm_set1_epi8(1)),
                                      _mm_cmpgt_epi8(_mm_set1_epi8(-2), res));
    const __m128i bad4 = _mm_or_si128(_mm_cmpgt_epi8(res, _mm_set1_epi8(7)),
                                      _mm_cmpgt_epi8(_mm_set1_epi8(-8), res));
    const bool can2 = _mm_movemask_epi8(bad2) == 0;
    const bool can4 = _mm_movemask_epi8(bad4) == 0;
    if (can2) {
        uint32_t w2 = 0;
        int prev = left;
        for (int i = 0; i < 16; ++i) {
            const uint8_t db = (uint8_t)(vals[i] - (uint8_t)prev);
            w2 |= (uint32_t)(db & 3u) << (2 * i);
            prev = vals[i];
        }
        out[0] = 0x01u;
        store32(out + 1, w2);
        out += 5u;
    } else if (can4) {
        const __m128i lo = _mm_and_si128(res, _mm_set1_epi16(0x000F));
        const __m128i hi = _mm_and_si128(_mm_srli_epi16(res, 4), _mm_set1_epi16(0x00F0));
        const __m128i packed = _mm_packus_epi16(_mm_or_si128(lo, hi), _mm_setzero_si128());
        const uint64_t w4 = (uint64_t)_mm_cvtsi128_si64(packed);
        out[0] = 0x02u;
        store64(out + 1, w4);
        out += 9u;
    } else {
        out[0] = 0x03u;
        std::memcpy(out + 1, vals, 16u);
        out += 17u;
    }
#else
    int prev = left;
    bool can2 = true, can4 = true;
    uint32_t w2 = 0;
    uint64_t w4 = 0;
    for (int i = 0; i < 16; ++i) {
        const uint8_t db = (uint8_t)(vals[i] - (uint8_t)prev);
        const int r = (db <= 127u) ? (int)db : ((int)db - 256);
        if (r < -2 || r > 1) can2 = false;
        if (r < -8 || r > 7) can4 = false;
        w2 |= (uint32_t)(db & 3u) << (2 * i);
        w4 |= (uint64_t)(db & 15u) << (4 * i);
        prev = vals[i];
    }
    if (can2) {
        out[0] = 0x01u;
        store32(out + 1, w2);
        out += 5u;
    } else if (can4) {
        out[0] = 0x02u;
        store64(out + 1, w4);
        out += 9u;
    } else {
        out[0] = 0x03u;
        std::memcpy(out + 1, vals, 16u);
        out += 17u;
    }
#endif
    left = vals[15];
    if (D == DICT_DIRECT) {
        std::memcpy(st.dict[slot], vals, 16u);
        st.valid[slot] = 1u;
    }
}

inline size_t enc_bound_rgb(uint32_t W, uint32_t H) {
    return 32u + (size_t)W * (size_t)H * 3u + (size_t)H * (W / 16u) * 3u;
}
inline size_t enc_bound_420(uint32_t W, uint32_t H, uint32_t cw, uint32_t ch) {
    return 32u + (size_t)W * (size_t)H + 2u * (size_t)cw * (size_t)ch
           + (size_t)H * (W / 16u) + 2u * (size_t)ch * (cw / 16u);
}

template <int D>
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
            for (int i = 0; i < 16; ++i) {
                r[i] = p[3 * i + 0];
                g[i] = p[3 * i + 1];
                b[i] = p[3 * i + 2];
            }
            enc_block<D>(st, r, 16u, lr, out);
            enc_block<D>(st, g, 16u, lg, out);
            enc_block<D>(st, b, 16u, lb, out);
        }
        if (rem != 0u) {
            alignas(16) uint8_t r[16], g[16], b[16];
            const uint8_t* p = row + (size_t)full * 48u;
            for (uint32_t i = 0; i < rem; ++i) {
                r[i] = p[3u * i + 0u];
                g[i] = p[3u * i + 1u];
                b[i] = p[3u * i + 2u];
            }
            enc_block<D>(st, r, rem, lr, out);
            enc_block<D>(st, g, rem, lg, out);
            enc_block<D>(st, b, rem, lb, out);
        }
    }
    enc_put32(dst + 24, st.tags);
    if (out_size) *out_size = (size_t)(out - dst);
    return DEC_OK;
}

template <bool NV12, int D>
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
            const uint8_t* urow = NV12 ? (up + (size_t)gy * (size_t)cw * 2u)
                                       : (up + (size_t)gy * cw);
            const uint8_t* vrow = NV12 ? nullptr : (vp + (size_t)gy * cw);
            for (uint32_t gx = 0; gx < groups_x; ++gx) {
                const uint32_t x0 = gx * 32u;
                const uint32_t cx = gx * 16u;
                enc_block<D>(st, row0 + x0, 16u, lY0, out);
                enc_block<D>(st, row0 + x0 + 16u, 16u, lY0, out);
                enc_block<D>(st, row1 + x0, 16u, lY1, out);
                enc_block<D>(st, row1 + x0 + 16u, 16u, lY1, out);
                if (NV12) {
                    alignas(16) uint8_t ub[16], vb[16];
                    const uint8_t* p = urow + (size_t)cx * 2u;
                    for (int i = 0; i < 16; ++i) {
                        ub[i] = p[2 * i + 0];
                        vb[i] = p[2 * i + 1];
                    }
                    enc_block<D>(st, ub, 16u, lU, out);
                    enc_block<D>(st, vb, 16u, lV, out);
                } else {
                    enc_block<D>(st, urow + cx, 16u, lU, out);
                    enc_block<D>(st, vrow + cx, 16u, lV, out);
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
            const uint8_t* urow = NV12 ? (up + (size_t)gy * (size_t)cw * 2u)
                                       : (up + (size_t)gy * cw);
            const uint8_t* vrow = NV12 ? nullptr : (vp + (size_t)gy * cw);
            for (uint32_t gx = 0; gx < groups_x; ++gx) {
                const uint32_t x0 = gx * 32u;
                const uint32_t l0 = (W - x0 > 16u) ? 16u : (W - x0);
                const uint32_t x1 = x0 + 16u;
                const uint32_t l1 = (x1 < W) ? ((W - x1 > 16u) ? 16u : (W - x1)) : 0u;
                const uint32_t cx = gx * 16u;
                const uint32_t lc = (cx < cw) ? ((cw - cx > 16u) ? 16u : (cw - cx)) : 0u;
                enc_block<D>(st, row0 + x0, l0, lY0, out);
                if (l1) enc_block<D>(st, row0 + x1, l1, lY0, out);
                if (lower) {
                    enc_block<D>(st, row1 + x0, l0, lY1, out);
                    if (l1) enc_block<D>(st, row1 + x1, l1, lY1, out);
                }
                if (lc) {
                    if (NV12) {
                        alignas(16) uint8_t ub[16], vb[16];
                        const uint8_t* p = urow + (size_t)cx * 2u;
                        for (uint32_t i = 0; i < lc; ++i) {
                            ub[i] = p[2u * i + 0u];
                            vb[i] = p[2u * i + 1u];
                        }
                        enc_block<D>(st, ub, lc, lU, out);
                        enc_block<D>(st, vb, lc, lV, out);
                    } else {
                        enc_block<D>(st, urow + cx, lc, lU, out);
                        enc_block<D>(st, vrow + cx, lc, lV, out);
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
                        size_t cap, size_t* out_size, int dict) {
    if (dict == DICT_DIRECT) return detail::encode_rgb24_impl<DICT_DIRECT>(src, W, H, dst, cap, out_size);
    if (dict == DICT_NONE) return detail::encode_rgb24_impl<DICT_NONE>(src, W, H, dst, cap, out_size);
    return DEC_ERR_UNSUPPORTED;
}
inline int encode_i420(const uint8_t* src, uint32_t W, uint32_t H, uint8_t* dst,
                       size_t cap, size_t* out_size, int dict) {
    if (dict == DICT_DIRECT) return detail::encode_420_impl<false, DICT_DIRECT>(src, W, H, dst, cap, out_size);
    if (dict == DICT_NONE) return detail::encode_420_impl<false, DICT_NONE>(src, W, H, dst, cap, out_size);
    return DEC_ERR_UNSUPPORTED;
}
inline int encode_nv12(const uint8_t* src, uint32_t W, uint32_t H, uint8_t* dst,
                       size_t cap, size_t* out_size, int dict) {
    if (dict == DICT_DIRECT) return detail::encode_420_impl<true, DICT_DIRECT>(src, W, H, dst, cap, out_size);
    if (dict == DICT_NONE) return detail::encode_420_impl<true, DICT_NONE>(src, W, H, dst, cap, out_size);
    return DEC_ERR_UNSUPPORTED;
}

} // namespace qnfast

#endif // QN_FAST_ENCODE_HPP