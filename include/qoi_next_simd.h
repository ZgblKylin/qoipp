/* Internal optional kernels. Use QOI_NEXT_SIMD before qoi_next.h, with a
 * target that provides AVX2 or AArch64 NEON. No run-time ISA dispatch. */
#if defined(__AVX2__)
#include <immintrin.h>
#define QN_VECTOR
#if defined(__BMI2__) && defined(__POPCNT__) && defined(__x86_64__)
#define QN_BMI2
#endif

static inline __m256i qn_vload(const void *p) {
    return _mm256_loadu_si256((const __m256i *)p);
}

static inline void qn_vstore(void *p, __m256i v) {
    _mm256_storeu_si256((__m256i *)p, v);
}

#ifndef QN_BMI2
#define QN_PACK32
/* Try four dense octets together. The scalar path handles sparse patches
 * and repeated values so both encoders make exactly the same decisions. */
static inline int qn_vpack32(const qn_byte *src, qn_byte *tags, qn_byte **dst) {
    __m256i z = qn_vload(src);
    __m256i broadcast = _mm256_set_epi64x(0x0808080808080808LL,0,0x0808080808080808LL,0);
    __m256i constant = _mm256_cmpeq_epi64(z, _mm256_shuffle_epi8(z, broadcast));
    if (_mm256_movemask_epi8(constant)) return 0;
    __m256i used = _mm256_or_si256(z, _mm256_srli_epi64(z,32));
    used = _mm256_or_si256(used, _mm256_srli_epi64(used,16));
    used = _mm256_or_si256(used, _mm256_srli_epi64(used,8));
    const __m256i nibble = _mm256_set1_epi8(15);
    const __m128i low = _mm_setr_epi8(0,1,2,2,3,3,3,3,4,4,4,4,4,4,4,4);
    const __m128i high = _mm_setr_epi8(0,5,6,6,7,7,7,7,8,8,8,8,8,8,8,8);
    __m256i a = _mm256_shuffle_epi8(_mm256_broadcastsi128_si256(low),
                                    _mm256_and_si256(used,nibble));
    __m256i b = _mm256_shuffle_epi8(_mm256_broadcastsi128_si256(high),
                                    _mm256_and_si256(_mm256_srli_epi16(used,4),nibble));
    __m256i k = _mm256_and_si256(_mm256_max_epu8(a,b), _mm256_set1_epi64x(255));
    __m256i empty = _mm256_cmpeq_epi8(z, _mm256_setzero_si256());
    __m256i ones = _mm256_andnot_si256(empty, _mm256_set1_epi8(1));
    __m256i count = _mm256_sad_epu8(ones, _mm256_setzero_si256());
    __m256i patched = _mm256_cmpgt_epi64(k, _mm256_add_epi64(count, _mm256_set1_epi64x(1)));
    if (_mm256_movemask_epi8(patched)) return 0;
    __m256i s = _mm256_sub_epi64(_mm256_set1_epi64x(8),k);
    __m256i odd = _mm256_set1_epi16(-256);
    a = _mm256_srlv_epi64(_mm256_and_si256(z,odd),s);
    z = _mm256_or_si256(_mm256_andnot_si256(odd,z),a);
    odd = _mm256_set1_epi32(-65536);
    a = _mm256_srlv_epi64(_mm256_and_si256(z,odd),_mm256_slli_epi64(s,1));
    z = _mm256_or_si256(_mm256_andnot_si256(odd,z),a);
    odd = _mm256_set1_epi64x(-4294967296LL);
    a = _mm256_srlv_epi64(_mm256_and_si256(z,odd),_mm256_slli_epi64(s,2));
    z = _mm256_or_si256(_mm256_andnot_si256(odd,z),a);
    qn_word widths[4], bits[4];
    qn_vstore(widths, k);
    qn_vstore(bits, z);
    tags[0] = (qn_byte)(widths[0] | widths[1]<<4);
    tags[1] = (qn_byte)(widths[2] | widths[3]<<4);
    qn_byte *p = *dst;
    for (unsigned i = 0; i < 4; i++) {
        memcpy(p, &bits[i], 8);
        p += widths[i];
    }
    *dst = p;
    return 1;
}
#endif

/* Zigzag and its inverse work on bytes, including the -128 endpoint. */
static void qn_vdelta(qn_byte *z, const qn_byte *row, const qn_byte *up, unsigned n) {
    unsigned i = 0;
    for (; i+32 <= n; i += 32) {
        __m256i d = _mm256_sub_epi8(qn_vload(row+i), qn_vload(up+i));
        __m256i sign = _mm256_cmpgt_epi8(_mm256_setzero_si256(), d);
        qn_vstore(z+i, _mm256_xor_si256(_mm256_add_epi8(d, d), sign));
    }
    for (; i < n; i++) {
        unsigned v = (qn_byte)(row[i]-up[i]);
        z[i] = (qn_byte)((v+v) ^ (0u-(v>>7)));
    }
}

static inline void qn_vrestore32(qn_byte *row, const qn_byte *up, const qn_byte *p,
                                 unsigned a, unsigned b, unsigned c, unsigned d) {
    long long u, v, w, x;
    memcpy(&u, p, 8);
    memcpy(&v, p+a, 8);
    memcpy(&w, p+a+b, 8);
    memcpy(&x, p+a+b+c, 8);
#ifdef QN_BMI2
    const qn_word ones = UINT64_C(0x0101010101010101);
    __m256i z = _mm256_set_epi64x(_pdep_u64(x, ones*((1u<<d)-1)),
                                   _pdep_u64(w, ones*((1u<<c)-1)),
                                   _pdep_u64(v, ones*((1u<<b)-1)),
                                   _pdep_u64(u, ones*((1u<<a)-1)));
#else
    /* Open four independent packed octets in parallel. */
    __m256i z = _mm256_set_epi64x(x, w, v, u);
    __m256i k = _mm256_set_epi64x(d, c, b, a);
    __m256i s = _mm256_sub_epi64(_mm256_set1_epi64x(8), k);
    __m256i one = _mm256_set1_epi8(1);
    __m256i mask = _mm256_sub_epi64(_mm256_sllv_epi64(one, k), one);
    z = _mm256_blend_epi32(z, _mm256_sllv_epi64(z, _mm256_slli_epi64(s,2)), 0xaa);
    z = _mm256_blend_epi16(z, _mm256_sllv_epi64(z, _mm256_slli_epi64(s,1)), 0xaa);
    z = _mm256_blendv_epi8(z, _mm256_sllv_epi64(z,s), _mm256_set1_epi16(-256));
    z = _mm256_and_si256(z, mask);
#endif
    __m256i sign = _mm256_sub_epi8(_mm256_setzero_si256(),
                                    _mm256_and_si256(z, _mm256_set1_epi8(1)));
    __m256i mag = _mm256_and_si256(_mm256_srli_epi16(z, 1), _mm256_set1_epi8(127));
    qn_vstore(row, _mm256_add_epi8(qn_vload(up), _mm256_xor_si256(sign, mag)));
}

/* Deinterleave a semi-planar plane or the alternating Y bytes of YUYV. */
static void qn_vtake2(qn_byte *out, const qn_byte *s, unsigned n) {
    unsigned i = 0;
    __m256i low = _mm256_set1_epi16(255);
    /* Leave one sample for the tail. The last input may be the second byte
     * of a pair, so a vector read up to 2*n would cross the plane boundary. */
    for (; i+32 < n; i += 32) {
        __m256i a = _mm256_and_si256(qn_vload(s+2*i), low);
        __m256i b = _mm256_and_si256(qn_vload(s+2*i+32), low);
        qn_vstore(out+i, _mm256_permute4x64_epi64(_mm256_packus_epi16(a,b), 0xd8));
    }
    for (; i < n; i++) out[i] = s[2*i];
}

#elif defined(__aarch64__) && defined(__ARM_NEON) && !defined(__AARCH64EB__)
#include <arm_neon.h>
#define QN_VECTOR

static void qn_vdelta(qn_byte *z, const qn_byte *row, const qn_byte *up, unsigned n) {
    for (unsigned i = 0; i < n; i += 16) {
        uint8x16_t d = vsubq_u8(vld1q_u8(row+i), vld1q_u8(up+i));
        uint8x16_t sign = vcltq_s8(vreinterpretq_s8_u8(d), vdupq_n_s8(0));
        vst1q_u8(z+i, veorq_u8(vaddq_u8(d,d), sign));
    }
}

static inline void qn_vrestore16(qn_byte *row, const qn_byte *up,
                                 const qn_byte *p, unsigned a, unsigned b) {
    uint64x2_t x = vcombine_u64(vreinterpret_u64_u8(vld1_u8(p)),
                                 vreinterpret_u64_u8(vld1_u8(p+a)));
    int64x2_t k = vcombine_s64(vdup_n_s64(a), vdup_n_s64(b));
    int64x2_t s = vsubq_s64(vdupq_n_s64(8), k);
    uint64x2_t one = vreinterpretq_u64_u8(vdupq_n_u8(1));
    uint64x2_t mask = vsubq_u64(vshlq_u64(one, k), one);
    x = vbslq_u64(vdupq_n_u64(0xffffffff), x, vshlq_u64(x, vshlq_n_s64(s,2)));
    x = vbslq_u64(vreinterpretq_u64_u32(vdupq_n_u32(65535)), x, vshlq_u64(x, vshlq_n_s64(s,1)));
    x = vbslq_u64(vreinterpretq_u64_u16(vdupq_n_u16(255)), x, vshlq_u64(x,s));
    uint8x16_t z = vreinterpretq_u8_u64(vandq_u64(x, mask));
    uint8x16_t sign = vsubq_u8(vdupq_n_u8(0), vandq_u8(z, vdupq_n_u8(1)));
    uint8x16_t d = veorq_u8(vshrq_n_u8(z, 1), sign);
    vst1q_u8(row, vaddq_u8(vld1q_u8(up), d));
}

static inline void qn_vrestore32(qn_byte *row, const qn_byte *up, const qn_byte *p,
                                 unsigned a, unsigned b, unsigned c, unsigned d) {
    qn_vrestore16(row, up, p, a, b);
    qn_vrestore16(row+16, up+16, p+a+b, c, d);
}

static void qn_vtake2(qn_byte *out, const qn_byte *s, unsigned n) {
    unsigned i = 0;
    for (; i+16 < n; i += 16) vst1q_u8(out+i, vld2q_u8(s+2*i).val[0]);
    for (; i < n; i++) out[i] = s[2*i];
}
#endif
