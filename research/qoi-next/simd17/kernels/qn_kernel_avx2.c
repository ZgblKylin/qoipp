/* qn_kernel_avx2.c - AVX2 (VEX 128/256) 16-sample kernels; build with -mavx2. */
#include "qn_kernel.h"
#include <immintrin.h>
#include <string.h>

#define QN_ONE 0x0101010101010101ull

static const uint8_t qn_rgb_fwd_mask[3][3][16] = {
    { /* channel 0 */
      {0x00,0x03,0x06,0x09,0x0c,0x0f,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x80},
      {0x80,0x80,0x80,0x80,0x80,0x80,0x02,0x05,0x08,0x0b,0x0e,0x80,0x80,0x80,0x80,0x80},
      {0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x01,0x04,0x07,0x0a,0x0d},
    },
    { /* channel 1 */
      {0x01,0x04,0x07,0x0a,0x0d,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x80},
      {0x80,0x80,0x80,0x80,0x80,0x00,0x03,0x06,0x09,0x0c,0x0f,0x80,0x80,0x80,0x80,0x80},
      {0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x02,0x05,0x08,0x0b,0x0e},
    },
    { /* channel 2 */
      {0x02,0x05,0x08,0x0b,0x0e,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x80},
      {0x80,0x80,0x80,0x80,0x80,0x01,0x04,0x07,0x0a,0x0d,0x80,0x80,0x80,0x80,0x80,0x80},
      {0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x00,0x03,0x06,0x09,0x0c,0x0f},
    },
};
static const uint8_t qn_rgb_inv_mask[3][3][16] = {
    { /* output chunk 0 */
      {0x00,0x80,0x80,0x01,0x80,0x80,0x02,0x80,0x80,0x03,0x80,0x80,0x04,0x80,0x80,0x05},
      {0x80,0x00,0x80,0x80,0x01,0x80,0x80,0x02,0x80,0x80,0x03,0x80,0x80,0x04,0x80,0x80},
      {0x80,0x80,0x00,0x80,0x80,0x01,0x80,0x80,0x02,0x80,0x80,0x03,0x80,0x80,0x04,0x80},
    },
    { /* output chunk 1 */
      {0x80,0x80,0x06,0x80,0x80,0x07,0x80,0x80,0x08,0x80,0x80,0x09,0x80,0x80,0x0a,0x80},
      {0x05,0x80,0x80,0x06,0x80,0x80,0x07,0x80,0x80,0x08,0x80,0x80,0x09,0x80,0x80,0x0a},
      {0x80,0x05,0x80,0x80,0x06,0x80,0x80,0x07,0x80,0x80,0x08,0x80,0x80,0x09,0x80,0x80},
    },
    { /* output chunk 2 */
      {0x80,0x0b,0x80,0x80,0x0c,0x80,0x80,0x0d,0x80,0x80,0x0e,0x80,0x80,0x0f,0x80,0x80},
      {0x80,0x80,0x0b,0x80,0x80,0x0c,0x80,0x80,0x0d,0x80,0x80,0x0e,0x80,0x80,0x0f,0x80},
      {0x0a,0x80,0x80,0x0b,0x80,0x80,0x0c,0x80,0x80,0x0d,0x80,0x80,0x0e,0x80,0x80,0x0f},
    },
};

typedef uint64_t QnUnpackParams[20];
static const QnUnpackParams qn_unpack_tab[8] = {
    { /* w=1 */
      0x000000000000000full, 0x000000000000000full, 0x0000000300000003ull, 0x0000000300000003ull, 0x0000000c0000000cull, 0x0000000c0000000cull, 0x0001000100010001ull, 0x0001000100010001ull, 0x0002000200020002ull, 0x0002000200020002ull, 0x0000000000000004ull, 0x0000000000000004ull, 0x000000000000000eull, 0x000000000000000eull, 0x0000000000000007ull, 0x0000000000000007ull, 0x0101010101010101ull, 0x0101010101010101ull, 0x0000000000000000ull, 0x0000000000000000ull },
    { /* w=2 */
      0x00000000000000ffull, 0x00000000000000ffull, 0x0000000f0000000full, 0x0000000f0000000full, 0x000000f0000000f0ull, 0x000000f0000000f0ull, 0x0003000300030003ull, 0x0003000300030003ull, 0x000c000c000c000cull, 0x000c000c000c000cull, 0x0000000000000008ull, 0x0000000000000008ull, 0x000000000000000cull, 0x000000000000000cull, 0x0000000000000006ull, 0x0000000000000006ull, 0x0202020202020202ull, 0x0202020202020202ull, 0x0000000000000000ull, 0x0000000000000000ull },
    { /* w=3 */
      0x0000000000000fffull, 0x0000000000000fffull, 0x0000003f0000003full, 0x0000003f0000003full, 0x00000fc000000fc0ull, 0x00000fc000000fc0ull, 0x0007000700070007ull, 0x0007000700070007ull, 0x0038003800380038ull, 0x0038003800380038ull, 0x000000000000000cull, 0x000000000000000cull, 0x000000000000000aull, 0x000000000000000aull, 0x0000000000000005ull, 0x0000000000000005ull, 0x0404040404040404ull, 0x0404040404040404ull, 0x0000000000000000ull, 0x0000000000000000ull },
    { /* w=4 */
      0x000000000000ffffull, 0x000000000000ffffull, 0x000000ff000000ffull, 0x000000ff000000ffull, 0x0000ff000000ff00ull, 0x0000ff000000ff00ull, 0x000f000f000f000full, 0x000f000f000f000full, 0x00f000f000f000f0ull, 0x00f000f000f000f0ull, 0x0000000000000010ull, 0x0000000000000010ull, 0x0000000000000008ull, 0x0000000000000008ull, 0x0000000000000004ull, 0x0000000000000004ull, 0x0808080808080808ull, 0x0808080808080808ull, 0x0000000000000000ull, 0x0000000000000000ull },
    { /* w=5 */
      0x00000000000fffffull, 0x00000000000fffffull, 0x000003ff000003ffull, 0x000003ff000003ffull, 0x000ffc00000ffc00ull, 0x000ffc00000ffc00ull, 0x001f001f001f001full, 0x001f001f001f001full, 0x03e003e003e003e0ull, 0x03e003e003e003e0ull, 0x0000000000000014ull, 0x0000000000000014ull, 0x0000000000000006ull, 0x0000000000000006ull, 0x0000000000000003ull, 0x0000000000000003ull, 0x1010101010101010ull, 0x1010101010101010ull, 0x0000000000000000ull, 0x0000000000000000ull },
    { /* w=6 */
      0x0000000000ffffffull, 0x0000000000ffffffull, 0x00000fff00000fffull, 0x00000fff00000fffull, 0x00fff00000fff000ull, 0x00fff00000fff000ull, 0x003f003f003f003full, 0x003f003f003f003full, 0x0fc00fc00fc00fc0ull, 0x0fc00fc00fc00fc0ull, 0x0000000000000018ull, 0x0000000000000018ull, 0x0000000000000004ull, 0x0000000000000004ull, 0x0000000000000002ull, 0x0000000000000002ull, 0x2020202020202020ull, 0x2020202020202020ull, 0x0000000000000000ull, 0x0000000000000000ull },
    { /* w=7 */
      0x000000000fffffffull, 0x000000000fffffffull, 0x00003fff00003fffull, 0x00003fff00003fffull, 0x0fffc0000fffc000ull, 0x0fffc0000fffc000ull, 0x007f007f007f007full, 0x007f007f007f007full, 0x3f803f803f803f80ull, 0x3f803f803f803f80ull, 0x000000000000001cull, 0x000000000000001cull, 0x0000000000000002ull, 0x0000000000000002ull, 0x0000000000000001ull, 0x0000000000000001ull, 0x4040404040404040ull, 0x4040404040404040ull, 0x0000000000000000ull, 0x0000000000000000ull },
    { /* w=8 */
      0x00000000ffffffffull, 0x00000000ffffffffull, 0x0000ffff0000ffffull, 0x0000ffff0000ffffull, 0xffff0000ffff0000ull, 0xffff0000ffff0000ull, 0x00ff00ff00ff00ffull, 0x00ff00ff00ff00ffull, 0xff00ff00ff00ff00ull, 0xff00ff00ff00ff00ull, 0x0000000000000020ull, 0x0000000000000020ull, 0x0000000000000000ull, 0x0000000000000000ull, 0x0000000000000000ull, 0x0000000000000000ull, 0x8080808080808080ull, 0x8080808080808080ull, 0x0000000000000000ull, 0x0000000000000000ull },
};

static inline __m128i qn_bias_vec(unsigned w) {
    return _mm_loadu_si128((const __m128i *)(const void *)(qn_unpack_tab[w - 1u] + 16));
}

static __m128i qn_shuf(__m128i src, const uint8_t *mask) {
    return _mm_shuffle_epi8(src, _mm_loadu_si128((const __m128i *)(const void *)mask));
}
static __m128i qn_or3(__m128i a, __m128i b, __m128i c) { return _mm_or_si128(_mm_or_si128(a, b), c); }

/* pack two independent 8-sample 64-bit lanes: LSB-first w-bit fields, low w bytes valid */
static inline __attribute__((always_inline)) __m128i qn_pack_lanes(__m128i x, unsigned w) {
    const __m128i m1 = _mm_set1_epi64x((long long)(((1ull << w) - 1ull) * QN_ONE));
    const __m128i m00 = _mm_set1_epi64x((long long)0x00ff00ff00ff00ffull);
    const __m128i mff = _mm_set1_epi64x((long long)0xff00ff00ff00ff00ull);
    const __m128i m0 = _mm_set1_epi64x((long long)0x0000ffff0000ffffull);
    const __m128i mf = _mm_set1_epi64x((long long)0xffff0000ffff0000ull);
    const __m128i ml = _mm_set1_epi64x(0x00000000ffffffffll);
    const __m128i mh = _mm_set1_epi64x((long long)0xffffffff00000000ull);
    x = _mm_and_si128(x, m1);
    x = _mm_or_si128(_mm_and_si128(x, m00), _mm_srl_epi64(_mm_and_si128(x, mff), _mm_cvtsi32_si128((int)(8u - w))));
    x = _mm_or_si128(_mm_and_si128(x, m0), _mm_srl_epi64(_mm_and_si128(x, mf), _mm_cvtsi32_si128((int)(16u - 2u * w))));
    return _mm_or_si128(_mm_and_si128(x, ml), _mm_srl_epi64(_mm_and_si128(x, mh), _mm_cvtsi32_si128((int)(32u - 4u * w))));
}

/* expand two independent 8-sample 64-bit lanes from LSB-first packed words */
static inline __attribute__((always_inline)) __m128i qn_unpack_lanes(__m128i c, unsigned w) {
    const uint64_t *tp = qn_unpack_tab[w - 1u];
    __m128i m4 = _mm_loadu_si128((const __m128i *)(const void *)(tp + 0));
    __m128i m2 = _mm_loadu_si128((const __m128i *)(const void *)(tp + 2));
    __m128i m2s = _mm_loadu_si128((const __m128i *)(const void *)(tp + 4));
    __m128i mw = _mm_loadu_si128((const __m128i *)(const void *)(tp + 6));
    __m128i mws = _mm_loadu_si128((const __m128i *)(const void *)(tp + 8));
    __m128i c4w = _mm_loadl_epi64((const __m128i *)(const void *)(tp + 10));
    __m128i c16 = _mm_loadl_epi64((const __m128i *)(const void *)(tp + 12));
    __m128i c8 = _mm_loadl_epi64((const __m128i *)(const void *)(tp + 14));
    __m128i y = _mm_or_si128(_mm_and_si128(c, m4), _mm_slli_epi64(_mm_and_si128(_mm_srl_epi64(c, c4w), m4), 32));
    __m128i z = _mm_or_si128(_mm_and_si128(y, m2), _mm_sll_epi64(_mm_and_si128(y, m2s), c16));
    return _mm_or_si128(_mm_and_si128(z, mw), _mm_sll_epi64(_mm_and_si128(z, mws), c8));
}

void qn_fixed_pack_avx2(uint8_t *dst, const uint8_t *d, unsigned n, unsigned w) {
    uint8_t in[16], t[24];
    __m128i x;
    if (n == 16u) x = _mm_loadu_si128((const __m128i *)(const void *)d);
    else { memset(in, 0, sizeof in); memcpy(in, d, n); x = _mm_loadu_si128((const __m128i *)(const void *)in); }
    x = _mm_add_epi8(x, _mm_set1_epi8((char)(1u << (w - 1u))));
    x = qn_pack_lanes(x, w);
    if (n == 16u) {
        _mm_storel_epi64((__m128i *)(void *)dst, x);
        _mm_storel_epi64((__m128i *)(void *)(dst + w), _mm_srli_si128(x, 8));
        return;
    }
    { unsigned nb = (n * w + 7u) / 8u, rem = (n * w) & 7u;
      _mm_storel_epi64((__m128i *)(void *)t, x);
      _mm_storel_epi64((__m128i *)(void *)(t + w), _mm_srli_si128(x, 8));
      if (rem != 0u) t[nb - 1u] &= (uint8_t)((1u << rem) - 1u);
      memcpy(dst, t, nb); }
}

void qn_fixed_unpack_avx2(uint8_t *d, const uint8_t *src, unsigned n, unsigned w) {
    uint8_t t[16];
    __m128i c, r;
    if (n == 16u) c = _mm_unpacklo_epi64(_mm_loadl_epi64((const __m128i *)(const void *)src), _mm_loadl_epi64((const __m128i *)(const void *)(src + w)));
    else { unsigned nb = (n * w + 7u) / 8u; memset(t, 0, sizeof t); memcpy(t, src, nb); c = _mm_unpacklo_epi64(_mm_loadl_epi64((const __m128i *)(const void *)t), _mm_loadl_epi64((const __m128i *)(const void *)(t + w))); }
    r = _mm_sub_epi8(qn_unpack_lanes(c, w), qn_bias_vec(w));
    if (n < 16u) { uint8_t m[16]; unsigned i; for (i = 0; i < 16u; i++) m[i] = (uint8_t)(i < n ? 0xFFu : 0u); r = _mm_and_si128(r, _mm_loadu_si128((const __m128i *)(const void *)m)); }
    _mm_storeu_si128((__m128i *)(void *)d, r);
}

int qn_half_emit_avx2(uint8_t *dst, const uint8_t *d, unsigned n, unsigned w0, unsigned w1) {
    uint8_t t[24] = {0}, s8[8] = {0};
    unsigned k, nb1, i;
    if (n < 9u || n > 16u || w0 > 8u || w1 > 8u) return 0;
    k = n - 8u; nb1 = (k * w1 + 7u) / 8u;
    t[0] = (uint8_t)(w0 | (w1 << 4));
    if (w0 != 0u) {
        __m128i x = _mm_loadl_epi64((const __m128i *)(const void *)d);
        x = _mm_add_epi8(x, _mm_set1_epi8((char)(1u << (w0 - 1u))));
        _mm_storel_epi64((__m128i *)(void *)(t + 1), qn_pack_lanes(x, w0));
    }
    if (w1 != 0u) {
        for (i = 0; i < k; i++) s8[i] = (uint8_t)((d[8u + i] + (1u << (w1 - 1u))) & 0xFFu);
        _mm_storel_epi64((__m128i *)(void *)(t + 1 + w0), qn_pack_lanes(_mm_loadl_epi64((const __m128i *)(const void *)s8), w1));
    }
    memcpy(dst, t, 1u + w0 + nb1);
    return (int)(1u + w0 + nb1);
}

int qn_half_get_avx2(uint8_t *d, const uint8_t *src, size_t avail, unsigned n) {
    uint8_t out[16] = {0};
    unsigned w0, w1, k, nb1, i;
    if (n < 9u || n > 16u || avail < 1u) return -1;
    w0 = src[0] & 15u; w1 = src[0] >> 4;
    if (w0 > 8u || w1 > 8u) return -1;
    k = n - 8u; nb1 = (k * w1 + 7u) / 8u;
    if (avail < (size_t)(1u + w0 + nb1)) return -1;
    if (w0 != 0u) {
        uint8_t t8[16] = {0}; __m128i c, r;
        memcpy(t8, src + 1, w0);
        c = _mm_unpacklo_epi64(_mm_loadl_epi64((const __m128i *)(const void *)t8), _mm_setzero_si128());
        r = _mm_sub_epi8(qn_unpack_lanes(c, w0), qn_bias_vec(w0));
        _mm_storel_epi64((__m128i *)(void *)out, r);
    }
    if (w1 != 0u) {
        uint8_t t8[16] = {0}, q[16]; __m128i c, r;
        memcpy(t8, src + 1 + w0, nb1);
        c = _mm_unpacklo_epi64(_mm_loadl_epi64((const __m128i *)(const void *)t8), _mm_setzero_si128());
        r = _mm_sub_epi8(qn_unpack_lanes(c, w1), qn_bias_vec(w1));
        _mm_storeu_si128((__m128i *)(void *)q, r);
        for (i = 0; i < k; i++) out[8u + i] = q[i];
    }
    memcpy(d, out, 16);
    return (int)(1u + w0 + nb1);
}

void qn_left_residual_avx2(uint8_t d[16], const uint8_t s[16], unsigned prev) {
    __m128i v = _mm_loadu_si128((const __m128i *)(const void *)s);
    __m128i pred = _mm_alignr_epi8(v, _mm_set1_epi8((char)prev), 15);
    _mm_storeu_si128((__m128i *)(void *)d, _mm_sub_epi8(v, pred));
}

void qn_left_recon_avx2(uint8_t s[16], const uint8_t d[16], unsigned prev) {
    __m128i v = _mm_loadu_si128((const __m128i *)(const void *)d);
    v = _mm_add_epi8(v, _mm_slli_si128(v, 1));
    v = _mm_add_epi8(v, _mm_slli_si128(v, 2));
    v = _mm_add_epi8(v, _mm_slli_si128(v, 4));
    v = _mm_add_epi8(v, _mm_slli_si128(v, 8));
    v = _mm_add_epi8(v, _mm_set1_epi8((char)prev));
    _mm_storeu_si128((__m128i *)(void *)s, v);
}

void qn_up_residual_avx2(uint8_t d[16], const uint8_t s[16], const uint8_t u[16]) {
    _mm_storeu_si128((__m128i *)(void *)d, _mm_sub_epi8(_mm_loadu_si128((const __m128i *)(const void *)s), _mm_loadu_si128((const __m128i *)(const void *)u)));
}

void qn_up_recon_avx2(uint8_t s[16], const uint8_t d[16], const uint8_t u[16]) {
    _mm_storeu_si128((__m128i *)(void *)s, _mm_add_epi8(_mm_loadu_si128((const __m128i *)(const void *)d), _mm_loadu_si128((const __m128i *)(const void *)u)));
}

void qn_rgb_forward_avx2(uint8_t r[16], uint8_t g[16], uint8_t b[16], const uint8_t px[48]) {
    __m128i a = _mm_loadu_si128((const __m128i *)(const void *)px);
    __m128i c1 = _mm_loadu_si128((const __m128i *)(const void *)(px + 16));
    __m128i c2 = _mm_loadu_si128((const __m128i *)(const void *)(px + 32));
    __m128i rv = qn_or3(qn_shuf(a, qn_rgb_fwd_mask[0][0]), qn_shuf(c1, qn_rgb_fwd_mask[0][1]), qn_shuf(c2, qn_rgb_fwd_mask[0][2]));
    __m128i gv = qn_or3(qn_shuf(a, qn_rgb_fwd_mask[1][0]), qn_shuf(c1, qn_rgb_fwd_mask[1][1]), qn_shuf(c2, qn_rgb_fwd_mask[1][2]));
    __m128i bv = qn_or3(qn_shuf(a, qn_rgb_fwd_mask[2][0]), qn_shuf(c1, qn_rgb_fwd_mask[2][1]), qn_shuf(c2, qn_rgb_fwd_mask[2][2]));
    _mm_storeu_si128((__m128i *)(void *)g, gv);
    _mm_storeu_si128((__m128i *)(void *)r, _mm_sub_epi8(rv, gv));
    _mm_storeu_si128((__m128i *)(void *)b, _mm_sub_epi8(bv, gv));
}

void qn_rgb_inverse_avx2(uint8_t px[48], const uint8_t r[16], const uint8_t g[16], const uint8_t b[16]) {
    __m128i gv = _mm_loadu_si128((const __m128i *)(const void *)g);
    __m128i rv = _mm_add_epi8(_mm_loadu_si128((const __m128i *)(const void *)r), gv);
    __m128i bv = _mm_add_epi8(_mm_loadu_si128((const __m128i *)(const void *)b), gv);
    _mm_storeu_si128((__m128i *)(void *)px, qn_or3(qn_shuf(rv, qn_rgb_inv_mask[0][0]), qn_shuf(gv, qn_rgb_inv_mask[0][1]), qn_shuf(bv, qn_rgb_inv_mask[0][2])));
    _mm_storeu_si128((__m128i *)(void *)(px + 16), qn_or3(qn_shuf(rv, qn_rgb_inv_mask[1][0]), qn_shuf(gv, qn_rgb_inv_mask[1][1]), qn_shuf(bv, qn_rgb_inv_mask[1][2])));
    _mm_storeu_si128((__m128i *)(void *)(px + 32), qn_or3(qn_shuf(rv, qn_rgb_inv_mask[2][0]), qn_shuf(gv, qn_rgb_inv_mask[2][1]), qn_shuf(bv, qn_rgb_inv_mask[2][2])));
}

static const uint8_t qn_rgba_perm[16] = {0,4,8,12,1,5,9,13,2,6,10,14,3,7,11,15};

void qn_rgba_forward_avx2(uint8_t r[16], uint8_t g[16], uint8_t b[16], uint8_t a[16], const uint8_t px[64]) {
    __m256i pm = _mm256_broadcastsi128_si256(_mm_loadu_si128((const __m128i *)(const void *)qn_rgba_perm));
    __m256i A = _mm256_shuffle_epi8(_mm256_loadu_si256((const __m256i *)(const void *)px), pm);
    __m256i B = _mm256_shuffle_epi8(_mm256_loadu_si256((const __m256i *)(const void *)(px + 32)), pm);
    __m256i U = _mm256_unpacklo_epi32(A, B), V = _mm256_unpackhi_epi32(A, B);
    __m128i ul = _mm256_castsi256_si128(U), uh = _mm256_extracti128_si256(U, 1);
    __m128i vl = _mm256_castsi256_si128(V), vh = _mm256_extracti128_si256(V, 1);
    __m128i rv = _mm_unpacklo_epi32(ul, uh), gv = _mm_unpackhi_epi32(ul, uh);
    __m128i bv = _mm_unpacklo_epi32(vl, vh), av = _mm_unpackhi_epi32(vl, vh);
    _mm_storeu_si128((__m128i *)(void *)g, gv);
    _mm_storeu_si128((__m128i *)(void *)r, _mm_sub_epi8(rv, gv));
    _mm_storeu_si128((__m128i *)(void *)b, _mm_sub_epi8(bv, gv));
    _mm_storeu_si128((__m128i *)(void *)a, av);
}

void qn_rgba_inverse_avx2(uint8_t px[64], const uint8_t r[16], const uint8_t g[16], const uint8_t b[16], const uint8_t a[16]) {
    __m128i pm = _mm_loadu_si128((const __m128i *)(const void *)qn_rgba_perm);
    __m128i gv = _mm_loadu_si128((const __m128i *)(const void *)g);
    __m128i rv = _mm_add_epi8(_mm_loadu_si128((const __m128i *)(const void *)r), gv);
    __m128i bv = _mm_add_epi8(_mm_loadu_si128((const __m128i *)(const void *)b), gv);
    __m128i av = _mm_loadu_si128((const __m128i *)(const void *)a);
    __m128i t0 = _mm_unpacklo_epi32(rv, gv), t1 = _mm_unpackhi_epi32(rv, gv);
    __m128i t2 = _mm_unpacklo_epi32(bv, av), t3 = _mm_unpackhi_epi32(bv, av);
    __m128i u0 = _mm_unpacklo_epi64(t0, t2), u1 = _mm_unpackhi_epi64(t0, t2);
    __m128i u2 = _mm_unpacklo_epi64(t1, t3), u3 = _mm_unpackhi_epi64(t1, t3);
    _mm_storeu_si128((__m128i *)(void *)px, _mm_shuffle_epi8(u0, pm));
    _mm_storeu_si128((__m128i *)(void *)(px + 16), _mm_shuffle_epi8(u1, pm));
    _mm_storeu_si128((__m128i *)(void *)(px + 32), _mm_shuffle_epi8(u2, pm));
    _mm_storeu_si128((__m128i *)(void *)(px + 48), _mm_shuffle_epi8(u3, pm));
}

/* ---- fused benchmark loops (AVX2) ---- */
void qn_bench_enc_fixed_avx2(uint8_t *dst, const uint8_t *s, unsigned prev, size_t nblocks) {
    size_t i; __m128i pv = _mm_set1_epi8((char)prev);
    for (i = 0; i < nblocks; i++) {
        unsigned w = (unsigned)(i & 7u) + 1u;
        __m128i v = _mm_loadu_si128((const __m128i *)(const void *)(s + 16u * i));
        __m128i d = _mm_sub_epi8(v, _mm_alignr_epi8(v, pv, 15));
        __m128i x = _mm_add_epi8(d, _mm_set1_epi8((char)(1u << (w - 1u))));
        x = qn_pack_lanes(x, w);
        _mm_storel_epi64((__m128i *)(void *)(dst + 16u * i), x);
        _mm_storel_epi64((__m128i *)(void *)(dst + 16u * i + w), _mm_srli_si128(x, 8));
    }
}

void qn_bench_dec_fixed_avx2(uint8_t *s, const uint8_t *src, unsigned prev, size_t nblocks) {
    size_t i; __m128i pv = _mm_set1_epi8((char)prev);
    for (i = 0; i < nblocks; i++) {
        unsigned w = (unsigned)(i & 7u) + 1u;
        __m128i c = _mm_unpacklo_epi64(_mm_loadl_epi64((const __m128i *)(const void *)(src + 16u * i)), _mm_loadl_epi64((const __m128i *)(const void *)(src + 16u * i + w)));
        __m128i v = _mm_sub_epi8(qn_unpack_lanes(c, w), qn_bias_vec(w));
        v = _mm_add_epi8(v, _mm_slli_si128(v, 1));
        v = _mm_add_epi8(v, _mm_slli_si128(v, 2));
        v = _mm_add_epi8(v, _mm_slli_si128(v, 4));
        v = _mm_add_epi8(v, _mm_slli_si128(v, 8));
        _mm_storeu_si128((__m128i *)(void *)(s + 16u * i), _mm_add_epi8(v, pv));
    }
}

void qn_bench_enc_up_avx2(uint8_t *dst, const uint8_t *s, const uint8_t *u, size_t nblocks) {
    size_t i;
    for (i = 0; i < nblocks; i++) {
        unsigned w = (unsigned)(i & 7u) + 1u;
        __m128i d = _mm_sub_epi8(_mm_loadu_si128((const __m128i *)(const void *)(s + 16u * i)), _mm_loadu_si128((const __m128i *)(const void *)(u + 16u * i)));
        __m128i x = _mm_add_epi8(d, _mm_set1_epi8((char)(1u << (w - 1u))));
        x = qn_pack_lanes(x, w);
        _mm_storel_epi64((__m128i *)(void *)(dst + 16u * i), x);
        _mm_storel_epi64((__m128i *)(void *)(dst + 16u * i + w), _mm_srli_si128(x, 8));
    }
}

void qn_bench_dec_up_avx2(uint8_t *s, const uint8_t *src, const uint8_t *u, size_t nblocks) {
    size_t i;
    for (i = 0; i < nblocks; i++) {
        unsigned w = (unsigned)(i & 7u) + 1u;
        __m128i c = _mm_unpacklo_epi64(_mm_loadl_epi64((const __m128i *)(const void *)(src + 16u * i)), _mm_loadl_epi64((const __m128i *)(const void *)(src + 16u * i + w)));
        __m128i v = _mm_sub_epi8(qn_unpack_lanes(c, w), qn_bias_vec(w));
        _mm_storeu_si128((__m128i *)(void *)(s + 16u * i), _mm_add_epi8(v, _mm_loadu_si128((const __m128i *)(const void *)(u + 16u * i))));
    }
}

void qn_bench_rgb_fwd_avx2(uint8_t *dst, const uint8_t *px, size_t nblocks) {
    size_t i;
    for (i = 0; i < nblocks; i++) qn_rgb_forward_avx2(dst + 48u * i, dst + 48u * i + 16u, dst + 48u * i + 32u, px + 48u * i);
}

void qn_bench_rgb_inv_avx2(uint8_t *px, const uint8_t *planes, size_t nblocks) {
    size_t i;
    for (i = 0; i < nblocks; i++) qn_rgb_inverse_avx2(px + 48u * i, planes + 48u * i, planes + 48u * i + 16u, planes + 48u * i + 32u);
}

void qn_bench_rgba_fwd_avx2(uint8_t *dst, const uint8_t *px, size_t nblocks) {
    size_t i;
    for (i = 0; i < nblocks; i++) qn_rgba_forward_avx2(dst + 64u * i, dst + 64u * i + 16u, dst + 64u * i + 32u, dst + 64u * i + 48u, px + 64u * i);
}

void qn_bench_rgba_inv_avx2(uint8_t *px, const uint8_t *planes, size_t nblocks) {
    size_t i;
    for (i = 0; i < nblocks; i++) qn_rgba_inverse_avx2(px + 64u * i, planes + 64u * i, planes + 64u * i + 16u, planes + 64u * i + 32u, planes + 64u * i + 48u);
}
