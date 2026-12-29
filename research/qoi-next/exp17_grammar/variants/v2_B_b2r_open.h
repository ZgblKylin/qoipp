/* qoi_next.h - QNC3 v1 unified C99 reference for RGB24, RGBA32, I420, YUVA420P.
 * Little-endian host required for the 64-bit SWAR paths; pure ISO C99, no builtins.
 *
 * Container (14 B): "QNC3" | fmt flag | hflags=0 | u32le width | u32le height.
 * fmt flags keep c99ref15 values: RGB24 0x00, RGBA32 0x24, I420 0x01, YUVA420P 0x15.
 * Raw layouts: RGB24 packed RGB; RGBA32 packed RGBA; I420 planes Y,U,V; YUVA420P
 * planes Y,U,V,A (A full resolution, last). A=0 pixels keep hidden RGB verbatim.
 *
 * Shared residual block (n<=16 samples, byte aligned, offset-binary, 4-bit tag):
 *   0 zero | 1..8 fixed width w (ceil(n*w/8) B) | 9 SPARSE1 (1 B: pos|d nibbles)
 *   10 SPARSE-SMALL (ceil(n/8) B bitmap + 4-bit residuals) | 11 SPARSE8 (bitmap + bytes)
 *   12 HALF_FIXED (n>8 only; 1 B w0|(w1<<4), w0,w1<=8; first 8 samples w0 B, last
 *      n-8 samples ceil((n-8)*w1/8) B; w=0 means that half is zero)
 *   13 ESCAPE2 (base k=2 + exception bytes) | 14 ESCAPE4 (base k=4 + exception bytes)
 *   15 ESCAPE3 (base k=3 + exception bytes)
 *   RGB/RGBA reuse the unused escape tags: 13 = CONST (1 B constant residual), 14/15 reject.
 * Residuals d = s - pred (mod 256), pred = LEFT (previous sample; raster prev at block
 * start) or UP (sample above); fixed width stores d + 2^(w-1). Bitmap bits and packed
 * fields are LSB-first. Block payloads are byte aligned with no padding bits for n=16;
 * short blocks pack ceil(n*w/8) bytes (unused high bits of the last byte are ignored).
 *
 * YUV macro group 32x2 = 4 Y + 1 U + 1 V blocks (+4 full-res A blocks for YUVA):
 *   kind 00 normal: 4 B header = 2b kind + 6 x 5b fields (pred | tag<<1); YUVA A unchanged.
 *   kind 01 zero-run: [2b 01][dir][count5], count 31 + ext byte; cross-row coalesced.
 *   kind 10 short group: [2b 10][yconst][a_changed][yup][3b sub]; sub=0: yconst => 6 bytes,
 *        yup => copy UP, else LEFT-zero; sub=1/2 sparse group (yconst=yup=0, a_changed
 *        unchanged): sub=1 => 1 B pair idx(3b,0..5)|f(5b), sub=2 => 2 B pairs with
 *        idx0<idx1; idx maps to Y0,Y1,Y2,Y3,U,V, unselected blocks fill LEFT-zero.
 *   kind 11 (YUVA only) normal YUV blocks + A subheader.
 *   A subheader: am=0: 1 B single-slot quick code (slot=(a0>>2)&3, code4=a0>>4;
 *       qn_am0_tab maps code4 = pred*8 + {FIXED w1..w4, SPARSE1, SPARSE-SMALL, SPARSE8,
 *       HALF_FIXED}), other slots LEFT; am=1: 0x01 UP-zero, 0x05 CONST+1 B; am=2: 4x5b
 *       A fields (3 B); am=3: 4b mask + k(1..2) 5b fields (2 B); unset slots fill LEFT.
 * RGB/RGBA macro group 16x1 = 3 colour blocks (R-G,G,B-G) (+ A block for RGBA):
 *   00 normal: 2 B [2b 00][pred][t0][t1][t2][0]; RGBA alpha implicit prev.
 *   01/10 LEFT/UP zero-run: [2b kind][6b count], count 63 + ext byte; cross-row.
 *   11 sub 0: RGBA alpha change (byte 3 then 3 B fields, 18 bits used).
 *   11 sub 4: B2R region: 1 B group count (1..255) then byte-aligned QOI-style pixel ops:
 *       00..3F INDEX | 40..7F DIFF | 80..BF LUMA+1B | C0..FB RUN(1..60) | FE+RGB | FF+RGBA
 *       (FC/FD rejected). 64-entry cache starts zeroed, updated by every region op, every
 *       group's last pixel, and per pixel for RGBA sub0 groups.
 *
 * API: whole-image encode/decode with one upper-bound malloc; no CRC; strict payload
 * consumption (truncation, trailing bytes, reserved fields, bad sparse maps fail). */
#ifndef QOI_NEXT_H
#define QOI_NEXT_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
enum { QOI_NEXT_RGB = 0, QOI_NEXT_RGBA = 1, QOI_NEXT_I420 = 2, QOI_NEXT_YUVA420P = 3 };
enum { QOI_NEXT_OK = 0, QOI_NEXT_ERR_ARG, QOI_NEXT_ERR_MAGIC, QOI_NEXT_ERR_LEGACY, QOI_NEXT_ERR_FLAGS,
       QOI_NEXT_ERR_UNSUPPORTED, QOI_NEXT_ERR_GRAMMAR, QOI_NEXT_ERR_LIMIT, QOI_NEXT_ERR_DIMENSIONS,
       QOI_NEXT_ERR_TRUNCATED, QOI_NEXT_ERR_TRAILING, QOI_NEXT_ERR_PADDING, QOI_NEXT_ERR_CRC,
       QOI_NEXT_ERR_BITS, QOI_NEXT_ERR_PREFIX, QOI_NEXT_ERR_RUN, QOI_NEXT_ERR_CAPACITY };
#define QOI_NEXT_KEEP 0xFFFFFFFFu
#define QOI_NEXT_ROW_RUN 1u /* accepted as a no-op alias for YUVA420P encode flags */
typedef struct qoi_next_desc { uint32_t width, height, format, colorspace, flags; } qoi_next_desc;
typedef struct qoi_next_header { uint32_t width, height, format, flags; size_t header_size; } qoi_next_header;
int qoi_next_parse_header(const uint8_t *stream, size_t size, qoi_next_header *h);
int qoi_next_encode(const void *pixels, const qoi_next_desc *d, uint8_t **out_stream, size_t *out_size);
int qoi_next_decode(const uint8_t *stream, size_t size, qoi_next_desc *d, uint32_t out_format, void **out_pixels);
#ifdef __cplusplus
}
#endif
#endif /* QOI_NEXT_H */
#ifdef QOI_NEXT_IMPLEMENTATION
#include <stdlib.h>
#include <string.h>
#define QN_MAX_DIM 65535u
#define QN_LO 0x7f7f7f7f7f7f7f7full
#define QN_HI 0x8080808080808080ull
#define QN_ONE 0x0101010101010101ull
static const uint8_t qn_flags[4] = {0x00, 0x24, 0x01, 0x15};
static const uint8_t qn_bl[16] = {0, 1, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 4, 4, 4, 4};
static const uint8_t qn_ctz_tab[32] = {0, 1, 28, 2, 29, 14, 24, 3, 30, 22, 20, 15, 25, 17, 4, 8, 31, 27, 13, 23, 21, 19, 16, 7, 26, 12, 18, 6, 11, 5, 10, 9};
/* am=0 single-slot quick code: idx = pred*8 + mode; mode=FIXED w1..w4, SPARSE1, SPARSE-SMALL, SPARSE8, HALF_FIXED. */
static const uint8_t qn_am0_tab[16] = {2, 4, 6, 8, 18, 20, 22, 24, 3, 5, 7, 9, 19, 21, 23, 25};

/* ---- shared 64-bit SWAR helpers and 16-sample block codec ---- */
static uint32_t qn_rd32le(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
static void qn_wr32le(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }
static uint64_t qn_ld64(const uint8_t *p) { uint64_t v; memcpy(&v, p, 8); return v; }
static void qn_st64(uint8_t *p, uint64_t v) { memcpy(p, &v, 8); }
static void qn_st32(uint8_t *p, uint32_t v) { memcpy(p, &v, 4); }
static void qn_put_header(uint8_t *b, unsigned flag, uint32_t w, uint32_t h) { b[0] = 'Q'; b[1] = 'N'; b[2] = 'C'; b[3] = '3'; b[4] = (uint8_t)flag; b[5] = 0; qn_wr32le(b + 6, w); qn_wr32le(b + 10, h); }
static uint64_t qn_add8(uint64_t a, uint64_t b) { return ((a & QN_LO) + (b & QN_LO)) ^ ((a ^ b) & QN_HI); }
static uint64_t qn_sub8(uint64_t a, uint64_t b) { return ((a | QN_HI) - (b & QN_LO)) ^ ((a ^ ~b) & QN_HI); }
static uint64_t qn_prefix8(uint64_t r) { r = qn_add8(r, r << 8); r = qn_add8(r, r << 16); r = qn_add8(r, r << 32); return r; }
static uint64_t qn_signfold(uint64_t d) { return d ^ (((d & QN_HI) >> 7) * 0xFFull); }
static unsigned qn_width(uint64_t d0, uint64_t d1) { uint64_t z = qn_signfold(d0) | qn_signfold(d1); unsigned o; z |= z >> 32; z |= z >> 16; z |= z >> 8; o = (unsigned)(z & 0xFFu); return 1u + (o >= 16u ? 4u + (unsigned)qn_bl[o >> 4] : (unsigned)qn_bl[o & 15u]); }
static uint64_t qn_pack8(uint64_t x, unsigned w) {
    x &= ((1ull << w) - 1ull) * QN_ONE;
    x = (x & 0x00ff00ff00ff00ffull) | ((x & 0xff00ff00ff00ff00ull) >> (8u - w));
    x = (x & 0x0000ffff0000ffffull) | ((x & 0xffff0000ffff0000ull) >> (16u - 2u * w));
    return (x & 0x00000000ffffffffull) | ((x & 0xffffffff00000000ull) >> (32u - 4u * w));
}
static uint64_t qn_unpack8(uint64_t p, unsigned w) {
    uint64_t m4 = (1ull << (4u * w)) - 1ull, m2 = ((1ull << (2u * w)) - 1ull) * 0x0000000100000001ull;
    uint64_t mw = ((1ull << w) - 1ull) * 0x0001000100010001ull, y = (p & m4) | (((p >> (4u * w)) & m4) << 32);
    uint64_t z = (y & m2) | ((y & (m2 << (2u * w))) << (16u - 2u * w));
    return (z & mw) | ((z & (mw << w)) << (8u - w));
}
static uint64_t qn_nzmask(uint64_t d) { return (((d & QN_LO) + QN_LO) | d) & QN_HI; }
static unsigned qn_sum_msb(uint64_t msb) { return (unsigned)(((msb >> 7) * QN_ONE) >> 56); }
static unsigned qn_compact_msb(uint64_t msb) { return (unsigned)(((msb >> 7) * 0x0102040810204080ull) >> 56); }
static uint64_t qn_ge(uint64_t u, unsigned t) { return (u & QN_HI) | (((u & QN_LO) + (uint64_t)(0x80u - t) * QN_ONE) & QN_HI); }
static unsigned qn_ctz16(unsigned m) { return qn_ctz_tab[((m & (0u - m)) * 0x077CB531u) >> 27]; }
static uint64_t qn_lomask(unsigned n) { return n >= 8u ? ~0ull : ((1ull << (8u * n)) - 1ull); }
static uint64_t qn_himask(unsigned n) { return n >= 16u ? ~0ull : (n <= 8u ? 0ull : ((1ull << (8u * (n - 8u))) - 1ull)); }
static unsigned qn_byte(uint64_t lo, uint64_t hi, unsigned pos) { return (unsigned)(((pos < 8u ? lo : hi) >> (8u * (pos & 7u))) & 0xFFu); }
static void qn_putb(uint64_t *lo, uint64_t *hi, unsigned pos, unsigned v) { if (pos < 8u) *lo = (*lo & ~(0xFFull << (8u * pos))) | ((uint64_t)(v & 0xFFu) << (8u * pos)); else *hi = (*hi & ~(0xFFull << (8u * (pos - 8u)))) | ((uint64_t)(v & 0xFFu) << (8u * (pos - 8u))); }
static void qn_load_n(const uint8_t *p, unsigned n, uint64_t *lo, uint64_t *hi) {
    if (n == 16u) { *lo = qn_ld64(p); *hi = qn_ld64(p + 8); return; }
    { uint64_t a = 0, b = 0; unsigned i; for (i = 0; i < n; i++) { if (i < 8u) a |= (uint64_t)p[i] << (8u * i); else b |= (uint64_t)p[i] << (8u * (i - 8u)); } *lo = a; *hi = b; }
}
static void qn_store_n(uint8_t *p, unsigned n, uint64_t lo, uint64_t hi) {
    if (n == 16u) { qn_st64(p, lo); qn_st64(p + 8, hi); return; }
    { unsigned i; for (i = 0; i < n; i++) p[i] = (uint8_t)((i < 8u ? lo : hi) >> (8u * (i & 7u))); }
}
static void qn_res_left(uint64_t s0, uint64_t s1, unsigned prev, unsigned n, uint64_t *d0, uint64_t *d1) { *d0 = qn_sub8(s0, (s0 << 8) | (uint64_t)prev) & qn_lomask(n); *d1 = qn_sub8(s1, (s1 << 8) | (s0 >> 56)) & qn_himask(n); }
static void qn_res_up(uint64_t s0, uint64_t s1, uint64_t u0, uint64_t u1, unsigned n, uint64_t *d0, uint64_t *d1) { *d0 = qn_sub8(s0, u0) & qn_lomask(n); *d1 = qn_sub8(s1, u1) & qn_himask(n); }
static void qn_recon_left(uint64_t d0, uint64_t d1, unsigned prev, uint64_t *s0, uint64_t *s1) { uint64_t a = qn_add8(qn_prefix8(d0), (uint64_t)prev * QN_ONE); *s0 = a; *s1 = qn_add8(qn_prefix8(d1), (a >> 56) * QN_ONE); }
static void qn_recon_up(uint64_t d0, uint64_t d1, uint64_t u0, uint64_t u1, uint64_t *s0, uint64_t *s1) { *s0 = qn_add8(d0, u0); *s1 = qn_add8(d1, u1); }
static void qn_pack_bits(uint8_t *dst, const uint8_t *vals, unsigned n, unsigned w) {
    unsigned bits = n * w, nb = (bits + 7u) / 8u, i;
    memset(dst, 0, nb);
    for (i = 0; i < n; i++) { unsigned bit = i * w, sh = bit & 7u, v = (unsigned)vals[i] << sh; dst[bit >> 3] |= (uint8_t)v; if (sh + w > 8u) dst[(bit >> 3) + 1] |= (uint8_t)(v >> 8); }
}
static unsigned qn_get_bits(const uint8_t *src, unsigned bit, unsigned w) { unsigned v = src[bit >> 3]; if ((bit & 7u) + w > 8u) v |= (unsigned)src[(bit >> 3) + 1] << 8; return (v >> (bit & 7u)) & ((1u << w) - 1u); }
typedef struct { uint64_t lo, hi; uint8_t tag, w, cost; } QnPlan;
static void qn_plan(QnPlan *pl, uint64_t lo, uint64_t hi, unsigned n, int esc) {
    unsigned w, best, tag, c;
    pl->lo = lo; pl->hi = hi; pl->tag = 0; pl->w = 0; pl->cost = 0;
    if ((lo | hi) == 0ull) return;
    if (!esc) { unsigned b0 = (unsigned)(lo & 0xFFu); if (b0 != 0u && (((lo ^ (b0 * QN_ONE)) & qn_lomask(n)) == 0ull) && (((hi ^ (b0 * QN_ONE)) & qn_himask(n)) == 0ull)) { pl->tag = 13; pl->cost = 1; return; } }
    w = qn_width(lo, hi); best = (n * w + 7u) / 8u; tag = w;
    c = qn_sum_msb(qn_nzmask(lo)) + qn_sum_msb(qn_nzmask(hi));
    if (c == 1u && w <= 4u) { pl->tag = 9; pl->cost = 1; return; }
    if (w <= 4u) { unsigned cs = (n + 7u) / 8u + ((c + 1u) >> 1); if (cs < best) { best = cs; tag = 10; } }
    if (n > 8u) {
        unsigned w0 = lo ? qn_width(lo, 0) : 0u, w1 = (hi & qn_himask(n)) ? qn_width(hi & qn_himask(n), 0) : 0u;
        unsigned cs = 1u + w0 + (w1 ? ((n - 8u) * w1 + 7u) / 8u : 0u);
        if (cs < best) { best = cs; tag = 15; pl->w = (uint8_t)(w0 | (w1 << 4)); }
    }
    if (c == 2u && 3u < best) { best = 3u; tag = 12; }
    { unsigned cs = (n + 7u) / 8u + c; if (cs < best) { best = cs; tag = 11; } }
    if (esc && (n != 16u || (w <= 4u ? (w >= 3u && c > 6u) : (c >= 4u)))) {
        uint64_t u0 = qn_add8(lo, 2u * QN_ONE), u1 = qn_add8(hi, 2u * QN_ONE); unsigned cs;
        cs = (2u * n + 7u) / 8u + qn_sum_msb(qn_ge(u0, 3u)) + qn_sum_msb(qn_ge(u1, 3u)); if (cs < best) { best = cs; tag = 13; }
        if (w > 4u) { u0 = qn_add8(lo, 8u * QN_ONE); u1 = qn_add8(hi, 8u * QN_ONE); cs = (4u * n + 7u) / 8u + qn_sum_msb(qn_ge(u0, 15u)) + qn_sum_msb(qn_ge(u1, 15u)); if (cs < best) { best = cs; tag = 14; } }
    }
    pl->tag = (uint8_t)tag; pl->cost = (uint8_t)best;
    if (tag != 15u) pl->w = (uint8_t)(tag <= 8u ? w : (tag == 13u ? 2u : (tag == 14u ? 4u : 0u)));
}
static uint8_t *qn_emit(uint8_t *p, const QnPlan *pl, unsigned n, int rgb) {
    uint64_t lo = pl->lo, hi = pl->hi;
    unsigned tag = pl->tag, w = pl->w, chunks = (n + 7u) >> 3, i;
    if (tag == 0u) return p;
    if (tag <= 8u) {
        unsigned bias = 1u << (w - 1u);
        if (n == 16u) { qn_st64(p, qn_pack8(qn_add8(lo, (uint64_t)bias * QN_ONE), w)); qn_st64(p + w, qn_pack8(qn_add8(hi, (uint64_t)bias * QN_ONE), w)); return p + 2u * w; }
        { uint8_t tmp[16] = {0}; unsigned nb = (n * w + 7u) / 8u; for (i = 0; i < n; i++) tmp[i] = (uint8_t)(qn_byte(lo, hi, i) + bias); qn_pack_bits(p, tmp, n, w); return p + nb; }
    }
    if (tag == 9u) { unsigned pos = qn_ctz16(qn_compact_msb(qn_nzmask(lo)) | (qn_compact_msb(qn_nzmask(hi)) << 8)); *p++ = (uint8_t)((pos & 15u) | ((qn_byte(lo, hi, pos) & 15u) << 4)); return p; }
    if (tag == 12u) { unsigned bm = qn_compact_msb(qn_nzmask(lo)) | (qn_compact_msb(qn_nzmask(hi)) << 8), p0 = qn_ctz16(bm); bm &= bm - 1u; p[0] = (uint8_t)((p0 & 15u) | ((qn_ctz16(bm) & 15u) << 4)); p[1] = (uint8_t)qn_byte(lo, hi, p0); p[2] = (uint8_t)qn_byte(lo, hi, qn_ctz16(bm)); return p + 3; }
    if (tag == 15u) {
        unsigned w0 = w & 15u, w1 = w >> 4, m = n - 8u, nb = (m * w1 + 7u) / 8u;
        *p++ = (uint8_t)(w0 | (w1 << 4));
        if (w0) { uint8_t t[8]; qn_st64(t, qn_pack8(qn_add8(lo, (uint64_t)(1u << (w0 - 1u)) * QN_ONE), w0)); memcpy(p, t, w0); p += w0; }
        if (w1) { uint64_t v = qn_pack8(qn_add8(hi, (uint64_t)(1u << (w1 - 1u)) * QN_ONE), w1); for (i = 0; i < nb; i++) p[i] = (uint8_t)(v >> (8u * i)); p += nb; }
        return p;
    }
    if (tag == 10u || tag == 11u) {
        unsigned bm = qn_compact_msb(qn_nzmask(lo)) | (qn_compact_msb(qn_nzmask(hi)) << 8), k = 0, cur = 0, m = bm;
        for (i = 0; i < chunks; i++) { p[i] = (uint8_t)(bm >> (8u * i)); } p += chunks;
        if (tag == 10u) { while (m) { unsigned pos = qn_ctz16(m), dv; m &= m - 1u; dv = qn_byte(lo, hi, pos) & 15u; if ((k & 1u) == 0u) cur = dv; else *p++ = (uint8_t)(cur | (dv << 4)); k++; } if (k & 1u) *p++ = (uint8_t)cur; }
        else while (m) { unsigned pos = qn_ctz16(m); m &= m - 1u; *p++ = (uint8_t)qn_byte(lo, hi, pos); }
        return p;
    }
    if (tag == 13u && rgb) { *p++ = (uint8_t)(lo & 0xFFu); return p; }
    { unsigned k = tag == 13u ? 2u : 4u, bias = 1u << (k - 1u), esc = (1u << k) - 1u, bm;
      if (n == 16u) {
          uint64_t u0 = qn_add8(lo, (uint64_t)bias * QN_ONE), u1 = qn_add8(hi, (uint64_t)bias * QN_ONE), g0, g1, mk0, mk1;
          g0 = qn_ge(u0, esc); g1 = qn_ge(u1, esc); mk0 = (g0 >> 7) * 0xFFull; mk1 = (g1 >> 7) * 0xFFull;
          u0 = (u0 & ~mk0) | ((uint64_t)esc * QN_ONE & mk0); u1 = (u1 & ~mk1) | ((uint64_t)esc * QN_ONE & mk1);
          qn_st64(p, qn_pack8(u0, k)); qn_st64(p + k, qn_pack8(u1, k)); p += 2u * k; bm = qn_compact_msb(g0) | (qn_compact_msb(g1) << 8);
      } else {
          uint8_t tmp[16] = {0}; unsigned nb = (k * n + 7u) / 8u;
          for (i = 0; i < n; i++) { unsigned u = (qn_byte(lo, hi, i) + bias) & 255u; tmp[i] = (uint8_t)(u >= esc ? esc : u); }
          qn_pack_bits(p, tmp, n, k); p += nb; bm = 0;
          for (i = 0; i < n; i++) { unsigned u = (qn_byte(lo, hi, i) + bias) & 255u; if (u >= esc) bm |= 1u << i; }
      }
      while (bm) { unsigned pos = qn_ctz16(bm); bm &= bm - 1u; *p++ = (uint8_t)qn_byte(lo, hi, pos); }
      return p; }
}
static int qn_get_block(const uint8_t **pp, const uint8_t *end, unsigned tag, unsigned n, uint64_t *lo, uint64_t *hi, int rgb) {
    const uint8_t *p = *pp; uint64_t a = 0, b = 0; unsigned i, chunks = (n + 7u) >> 3;
    if (tag == 0u) { *lo = 0; *hi = 0; return 1; }
    if (rgb && tag == 14u) return 0;
    if (tag <= 8u) {
        unsigned w = tag, bias = 1u << (w - 1u);
        if (n == 16u) {
            uint64_t c0, c1;
            if ((size_t)(end - p) < 2u * w) return 0;
            if ((size_t)(end - p) >= (size_t)w + 8u) { c0 = qn_ld64(p); c1 = qn_ld64(p + w); }
            else { c0 = 0; c1 = 0; for (i = 0; i < w; i++) { c0 |= (uint64_t)p[i] << (8u * i); c1 |= (uint64_t)p[w + i] << (8u * i); } }
            *pp = p + 2u * w; *lo = qn_sub8(qn_unpack8(c0, w), (uint64_t)bias * QN_ONE); *hi = qn_sub8(qn_unpack8(c1, w), (uint64_t)bias * QN_ONE); return 1;
        }
        { uint8_t tmp[18]; unsigned nb = (n * w + 7u) / 8u;
          if ((size_t)(end - p) < nb) { return 0; } memset(tmp, 0, sizeof tmp); memcpy(tmp, p, nb); *pp = p + nb;
          for (i = 0; i < n; i++) qn_putb(&a, &b, i, ((int)qn_get_bits(tmp, i * w, w) - (int)bias) & 255);
          *lo = a & qn_lomask(n); *hi = b & qn_himask(n); return 1; }
    }
    if (tag == 9u) { unsigned byte; if (p >= end) return 0; byte = *p++; if ((byte & 15u) >= n) return 0; { unsigned dv = byte >> 4; qn_putb(&a, &b, byte & 15u, (dv & 8u) ? (dv | 0xF0u) : dv); } }
    else if (tag == 10u || tag == 11u) {
        unsigned bm = 0, m;
        if ((size_t)(end - p) < chunks) return 0;
        for (i = 0; i < chunks; i++) { bm |= (unsigned)p[i] << (8u * i); } p += chunks;
        if (!bm || (bm >> n) != 0u) { return 0; } m = bm;
        if (tag == 10u) { unsigned k = 0, cur = 0; while (m) { unsigned pos = qn_ctz16(m), dv; m &= m - 1u; if ((k & 1u) == 0u) { if (p >= end) return 0; cur = *p++; } dv = (k & 1u) ? (cur >> 4) : (cur & 15u); qn_putb(&a, &b, pos, (dv & 8u) ? (dv | 0xF0u) : dv); k++; } }
        else while (m) { unsigned pos = qn_ctz16(m); m &= m - 1u; if (p >= end) return 0; qn_putb(&a, &b, pos, *p++); }
    } else if (tag == 12u) { unsigned byte, p0, p1; if ((size_t)(end - p) < 3u) return 0; byte = p[0]; p0 = byte & 15u; p1 = byte >> 4; if (p1 <= p0 || p1 >= n) return 0; qn_putb(&a, &b, p0, p[1]); qn_putb(&a, &b, p1, p[2]); p += 3; }
    else if (tag == 15u) {
        unsigned byte, w0, w1, m = n - 8u, nb; uint64_t c0 = 0, c1 = 0;
        if (n <= 8u || p >= end) return 0;
        byte = *p++; w0 = byte & 15u; w1 = byte >> 4;
        if (w0 > 8u || w1 > 8u) return 0;
        nb = (m * w1 + 7u) / 8u;
        if ((size_t)(end - p) < (size_t)w0 + nb) return 0;
        for (i = 0; i < w0; i++) c0 |= (uint64_t)p[i] << (8u * i);
        p += w0;
        for (i = 0; i < nb; i++) c1 |= (uint64_t)p[i] << (8u * i);
        p += nb;
        a = w0 ? qn_sub8(qn_unpack8(c0, w0), (uint64_t)(1u << (w0 - 1u)) * QN_ONE) : 0ull;
        b = w1 ? qn_sub8(qn_unpack8(c1, w1), (uint64_t)(1u << (w1 - 1u)) * QN_ONE) : 0ull;
        a &= qn_lomask(n); b &= qn_himask(n);
    }
    else if (tag == 13u && rgb) { unsigned v; if (p >= end) return 0; v = *p++; *pp = p; *lo = (uint64_t)v * QN_ONE & qn_lomask(n); *hi = (uint64_t)v * QN_ONE & qn_himask(n); return 1; }
    else {
        unsigned k = tag == 13u ? 2u : 4u, bias = 1u << (k - 1u), esc = (1u << k) - 1u, bm;
        if (n == 16u) {
            uint64_t c0, c1, u0, u1, g0, g1;
            if ((size_t)(end - p) < 2u * k) return 0;
            if ((size_t)(end - p) >= (size_t)k + 8u) { c0 = qn_ld64(p); c1 = qn_ld64(p + k); }
            else { c0 = 0; c1 = 0; for (i = 0; i < k; i++) { c0 |= (uint64_t)p[i] << (8u * i); c1 |= (uint64_t)p[k + i] << (8u * i); } }
            p += 2u * k; u0 = qn_unpack8(c0, k); u1 = qn_unpack8(c1, k); g0 = qn_ge(u0, esc); g1 = qn_ge(u1, esc);
            a = qn_sub8(u0, (uint64_t)bias * QN_ONE); b = qn_sub8(u1, (uint64_t)bias * QN_ONE); bm = qn_compact_msb(g0) | (qn_compact_msb(g1) << 8);
        } else {
            uint8_t tmp[18]; unsigned nb = (k * n + 7u) / 8u;
            if ((size_t)(end - p) < nb) { return 0; } memset(tmp, 0, sizeof tmp); memcpy(tmp, p, nb); p += nb; bm = 0;
            for (i = 0; i < n; i++) { unsigned code = qn_get_bits(tmp, i * k, k); if (code == esc) bm |= 1u << i; qn_putb(&a, &b, i, (code - bias) & 255u); }
        }
        while (bm) { unsigned pos = qn_ctz16(bm); bm &= bm - 1u; if (p >= end) return 0; qn_putb(&a, &b, pos, *p++); }
    }
    *pp = p; *lo = a & qn_lomask(n); *hi = b & qn_himask(n); return 1;
}
static void qn_enc_block(uint8_t **pp, uint32_t *field, const uint8_t *cur, unsigned n, unsigned prev, const uint8_t *up, int esc) {
    uint64_t s0, s1, d0, d1, u0 = 0, u1 = 0; QnPlan pl, pu; unsigned pred = 0;
    if (n == 0u) { *field = 0; return; }
    qn_load_n(cur, n, &s0, &s1);
    if (n == 16u) { uint64_t pv = (uint64_t)prev * QN_ONE; if (((s0 ^ pv) | (s1 ^ pv)) == 0ull) { *field = 0; return; } if (up) { u0 = qn_ld64(up); u1 = qn_ld64(up + 8); if (((s0 ^ u0) | (s1 ^ u1)) == 0ull) { *field = 1u; return; } } }
    else { unsigned i; int zl = 1, zu = up ? 1 : 0; for (i = 0; i < n; i++) { if (cur[i] != (uint8_t)prev) zl = 0; if (up && cur[i] != up[i]) zu = 0; } if (zl) { *field = 0; return; } if (zu) { *field = 1u; return; } }
    qn_res_left(s0, s1, prev, n, &d0, &d1); qn_plan(&pl, d0, d1, n, esc);
    if (up) { qn_load_n(up, n, &u0, &u1); qn_res_up(s0, s1, u0, u1, n, &d0, &d1); qn_plan(&pu, d0, d1, n, esc); if (pu.cost < pl.cost) { pl = pu; pred = 1; } }
    *field = pred | ((uint32_t)pl.tag << 1); *pp = qn_emit(*pp, &pl, n, 0);
}
static int qn_alleq(const uint8_t *p, uint32_t n, unsigned v) { uint64_t vv = (uint64_t)v * QN_ONE; while (n >= 8u) { if (qn_ld64(p) != vv) return 0; p += 8; n -= 8u; } while (n--) if (*p++ != (uint8_t)v) return 0; return 1; }
static int qn_eqn(const uint8_t *a, const uint8_t *b, uint32_t n) { while (n >= 8u) { if (qn_ld64(a) != qn_ld64(b)) return 0; a += 8; b += 8; n -= 8u; } while (n--) if (*a++ != *b++) return 0; return 1; }

/* ---- RGB24 / RGBA32: 16x1 macro groups, colour transform, B2R region ---- */
static void qn_tr4(uint32_t x0, uint32_t x1, uint32_t x2, uint32_t x3, uint32_t *y0, uint32_t *y1, uint32_t *y2, uint32_t *y3) {
    uint32_t t0 = (x0 & 0x00ff00ffu) | ((x1 & 0x00ff00ffu) << 8), t1 = ((x0 >> 8) & 0x00ff00ffu) | (x1 & 0xff00ff00u);
    uint32_t t2 = (x2 & 0x00ff00ffu) | ((x3 & 0x00ff00ffu) << 8), t3 = ((x2 >> 8) & 0x00ff00ffu) | (x3 & 0xff00ff00u);
    *y0 = (t0 & 0xffffu) | ((t2 & 0xffffu) << 16); *y1 = ((t0 >> 16) & 0xffffu) | (t2 & 0xffff0000u);
    *y2 = (t1 & 0xffffu) | ((t3 & 0xffffu) << 16); *y3 = ((t1 >> 16) & 0xffffu) | (t3 & 0xffff0000u);
}
static uint32_t qn_ldpx(const uint8_t *p, const uint8_t *end) { uint32_t v; if (p + 4 <= end) { memcpy(&v, p, 4); return v; } return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16); }
static void qn_ext4_rgb(const uint8_t *p, const uint8_t *end, uint32_t *r, uint32_t *g, uint32_t *b) { uint32_t x0 = qn_ldpx(p, end), x1 = qn_ldpx(p + 3, end), x2 = qn_ldpx(p + 6, end), x3 = qn_ldpx(p + 9, end), y0, y1, y2, y3; qn_tr4(x0, x1, x2, x3, &y0, &y1, &y2, &y3); *r = y0; *g = y2; *b = y1; (void)y3; }
static void qn_ext4_rgba(const uint8_t *p, uint32_t *r, uint32_t *g, uint32_t *b, uint32_t *a) { uint32_t x0, x1, x2, x3, y0, y1, y2, y3; memcpy(&x0, p, 4); memcpy(&x1, p + 4, 4); memcpy(&x2, p + 8, 4); memcpy(&x3, p + 12, 4); qn_tr4(x0, x1, x2, x3, &y0, &y1, &y2, &y3); *r = y0; *g = y2; *b = y1; *a = y3; }
static void qn_extract(const uint8_t *p, const uint8_t *end, unsigned n, int nch, uint64_t *w0, uint64_t *w1) {
    unsigned i;
    if (nch == 4) {
        if (n == 16u) {
            uint32_t r[4], g[4], b[4], a[4];
            qn_ext4_rgba(p, &r[0], &g[0], &b[0], &a[0]); qn_ext4_rgba(p + 16, &r[1], &g[1], &b[1], &a[1]); qn_ext4_rgba(p + 32, &r[2], &g[2], &b[2], &a[2]); qn_ext4_rgba(p + 48, &r[3], &g[3], &b[3], &a[3]);
            w0[0] = (uint64_t)r[0] | ((uint64_t)r[1] << 32); w1[0] = (uint64_t)r[2] | ((uint64_t)r[3] << 32); w0[1] = (uint64_t)g[0] | ((uint64_t)g[1] << 32); w1[1] = (uint64_t)g[2] | ((uint64_t)g[3] << 32);
            w0[2] = (uint64_t)b[0] | ((uint64_t)b[1] << 32); w1[2] = (uint64_t)b[2] | ((uint64_t)b[3] << 32); w0[3] = (uint64_t)a[0] | ((uint64_t)a[1] << 32); w1[3] = (uint64_t)a[2] | ((uint64_t)a[3] << 32);
            return;
        }
        { uint64_t r0 = 0, r1 = 0, g0 = 0, g1 = 0, b0 = 0, b1 = 0, a0 = 0, a1 = 0;
          for (i = 0; i < n; i++) { const uint8_t *q = p + 4u * i; unsigned sh = (i & 7u) * 8u; if (i < 8u) { r0 |= (uint64_t)q[0] << sh; g0 |= (uint64_t)q[1] << sh; b0 |= (uint64_t)q[2] << sh; a0 |= (uint64_t)q[3] << sh; } else { r1 |= (uint64_t)q[0] << sh; g1 |= (uint64_t)q[1] << sh; b1 |= (uint64_t)q[2] << sh; a1 |= (uint64_t)q[3] << sh; } }
          w0[0] = r0; w1[0] = r1; w0[1] = g0; w1[1] = g1; w0[2] = b0; w1[2] = b1; w0[3] = a0; w1[3] = a1; }
        return;
    }
    if (n == 16u) {
        uint32_t r[4], g[4], b[4];
        qn_ext4_rgb(p, end, &r[0], &g[0], &b[0]); qn_ext4_rgb(p + 12, end, &r[1], &g[1], &b[1]); qn_ext4_rgb(p + 24, end, &r[2], &g[2], &b[2]); qn_ext4_rgb(p + 36, end, &r[3], &g[3], &b[3]);
        w0[0] = (uint64_t)r[0] | ((uint64_t)r[1] << 32); w1[0] = (uint64_t)r[2] | ((uint64_t)r[3] << 32); w0[1] = (uint64_t)g[0] | ((uint64_t)g[1] << 32); w1[1] = (uint64_t)g[2] | ((uint64_t)g[3] << 32);
        w0[2] = (uint64_t)b[0] | ((uint64_t)b[1] << 32); w1[2] = (uint64_t)b[2] | ((uint64_t)b[3] << 32); return;
    }
    { uint64_t r0 = 0, r1 = 0, g0 = 0, g1 = 0, b0 = 0, b1 = 0;
      for (i = 0; i < n; i++) { const uint8_t *q = p + 3u * i; unsigned sh = (i & 7u) * 8u; if (i < 8u) { r0 |= (uint64_t)q[0] << sh; g0 |= (uint64_t)q[1] << sh; b0 |= (uint64_t)q[2] << sh; } else { r1 |= (uint64_t)q[0] << sh; g1 |= (uint64_t)q[1] << sh; b1 |= (uint64_t)q[2] << sh; } }
      w0[0] = r0; w1[0] = r1; w0[1] = g0; w1[1] = g1; w0[2] = b0; w1[2] = b1; }
}
static void qn_fwd(uint64_t *w0, uint64_t *w1) { uint64_t g0 = w0[1], g1 = w1[1]; w0[0] = qn_sub8(w0[0], g0); w1[0] = qn_sub8(w1[0], g1); w0[2] = qn_sub8(w0[2], g0); w1[2] = qn_sub8(w1[2], g1); }
static void qn_store_group(uint8_t *dst, const uint64_t *w0, const uint64_t *w1, unsigned n, int nch) {
    uint64_t r0 = qn_add8(w0[0], w0[1]), r1 = qn_add8(w1[0], w1[1]), g0 = w0[1], g1 = w1[1], b0 = qn_add8(w0[2], w0[1]), b1 = qn_add8(w1[2], w1[1]);
    uint64_t a0 = nch == 4 ? w0[3] : 0ull, a1 = nch == 4 ? w1[3] : 0ull;
    unsigned k, i;
    if (n == 16u) {
        uint32_t r[4], g[4], b[4], a[4];
        r[0] = (uint32_t)r0; r[1] = (uint32_t)(r0 >> 32); r[2] = (uint32_t)r1; r[3] = (uint32_t)(r1 >> 32); g[0] = (uint32_t)g0; g[1] = (uint32_t)(g0 >> 32); g[2] = (uint32_t)g1; g[3] = (uint32_t)(g1 >> 32);
        b[0] = (uint32_t)b0; b[1] = (uint32_t)(b0 >> 32); b[2] = (uint32_t)b1; b[3] = (uint32_t)(b1 >> 32);
        if (nch == 4) { a[0] = (uint32_t)a0; a[1] = (uint32_t)(a0 >> 32); a[2] = (uint32_t)a1; a[3] = (uint32_t)(a1 >> 32); }
        for (k = 0; k < 4u; k++) {
            uint32_t y0, y1, y2, y3;
            if (nch == 4) { qn_tr4(r[k], g[k], b[k], a[k], &y0, &y1, &y2, &y3); qn_st32(dst + 16u * k, y0); qn_st32(dst + 16u * k + 4u, y2); qn_st32(dst + 16u * k + 8u, y1); qn_st32(dst + 16u * k + 12u, y3); }
            else { qn_tr4(r[k], g[k], b[k], 0u, &y0, &y1, &y2, &y3); qn_st32(dst + 12u * k, y0); qn_st32(dst + 12u * k + 3u, y2); qn_st32(dst + 12u * k + 6u, y1); qn_st32(dst + 12u * k + 9u, y3); }
        }
        return;
    }
    for (i = 0; i < n; i++) { uint8_t *q = dst + (size_t)i * nch; unsigned sh = (i & 7u) * 8u; uint64_t rw = i < 8u ? r0 : r1, gw = i < 8u ? g0 : g1, bw = i < 8u ? b0 : b1; q[0] = (uint8_t)(rw >> sh); q[1] = (uint8_t)(gw >> sh); q[2] = (uint8_t)(bw >> sh); if (nch == 4) q[3] = (uint8_t)((i < 8u ? a0 : a1) >> sh); }
}
static int qn_eq_prev16(const uint8_t *p, int nch, const uint8_t prev[4]) {
    uint64_t acc = 0; unsigned i;
    if (nch == 4) { uint64_t pat = (uint64_t)qn_rd32le(prev) | ((uint64_t)qn_rd32le(prev) << 32); for (i = 0; i < 8u; i++) acc |= qn_ld64(p + 8u * i) ^ pat; return acc == 0ull; }
    { uint64_t v = (uint64_t)prev[0] | ((uint64_t)prev[1] << 8) | ((uint64_t)prev[2] << 16), p0 = v | (v << 24) | ((v & 0xFFFFull) << 48);
      uint64_t p1 = (v >> 16) | (v << 8) | (v << 32) | ((v & 0xFFull) << 56), p2 = (v >> 8) | (v << 16) | (v << 40);
      for (i = 0; i < 2u; i++) { acc |= qn_ld64(p + 24u * i) ^ p0; acc |= qn_ld64(p + 24u * i + 8u) ^ p1; acc |= qn_ld64(p + 24u * i + 16u) ^ p2; } return acc == 0ull; }
}
static int qn_eq_prev_n(const uint8_t *p, unsigned n, int nch, const uint8_t prev[4]) { unsigned i; for (i = 0; i < n; i++) { const uint8_t *q = p + (size_t)i * nch; if (q[0] != prev[0] || q[1] != prev[1] || q[2] != prev[2]) return 0; if (nch == 4 && q[3] != prev[3]) return 0; } return 1; }
static int qn_eq_up16(const uint8_t *p, size_t rowbytes, int nch) { const uint8_t *u = p - rowbytes; uint64_t acc = 0; unsigned i, words = nch == 4 ? 8u : 6u; for (i = 0; i < words; i++) acc |= qn_ld64(p + 8u * i) ^ qn_ld64(u + 8u * i); return acc == 0ull; }
static int qn_eq_up_n(const uint8_t *p, size_t rowbytes, unsigned n, int nch) { return memcmp(p, p - rowbytes, (size_t)n * nch) == 0; }
static uint8_t *qn_emit_run(uint8_t *dst, unsigned kind, unsigned cnt) { if (cnt < 63u) *dst++ = (uint8_t)(kind | (cnt << 2)); else { *dst++ = (uint8_t)(kind | (63u << 2)); *dst++ = (uint8_t)(cnt - 63u); } return dst; }
static void qn_adv(uint32_t *x, uint32_t *y, uint32_t w, unsigned n) { *x += n; if (*x >= w) { *x = 0; (*y)++; } }
static void qn_fill_prev(uint8_t *d, unsigned n, int nch, const uint8_t prev[4]) {
    unsigned i;
    if (nch == 4) { uint32_t v = qn_rd32le(prev); if (n == 16u) { uint64_t pat = (uint64_t)v | ((uint64_t)v << 32); for (i = 0; i < 8u; i++) qn_st64(d + 8u * i, pat); } else for (i = 0; i < n; i++) qn_st32(d + 4u * i, v); return; }
    if (n == 16u) {
        uint64_t v = (uint64_t)prev[0] | ((uint64_t)prev[1] << 8) | ((uint64_t)prev[2] << 16), p0 = v | (v << 24) | ((v & 0xFFFFull) << 48);
        uint64_t p1 = (v >> 16) | (v << 8) | (v << 32) | ((v & 0xFFull) << 56), p2 = (v >> 8) | (v << 16) | (v << 40);
        qn_st64(d, p0); qn_st64(d + 8, p1); qn_st64(d + 16, p2); qn_st64(d + 24, p0); qn_st64(d + 32, p1); qn_st64(d + 40, p2); return;
    }
    for (i = 0; i < n; i++) { d[3u * i] = prev[0]; d[3u * i + 1u] = prev[1]; d[3u * i + 2u] = prev[2]; }
}
static void qn_cache_note(uint8_t cache[64][4], const uint8_t px[4]) { unsigned h = ((unsigned)px[0] * 3u + (unsigned)px[1] * 5u + (unsigned)px[2] * 7u + (unsigned)px[3] * 11u) & 63u; memcpy(cache[h], px, 4); }
static void qn_cache_group(uint8_t cache[64][4], const uint8_t *p, unsigned n, int nch) { unsigned i; uint8_t t[4]; for (i = 0; i < n; i++) { const uint8_t *q = p + (size_t)i * nch; t[0] = q[0]; t[1] = q[1]; t[2] = q[2]; t[3] = nch == 4 ? q[3] : 255; qn_cache_note(cache, t); } }
static unsigned qn_est(uint64_t d0, uint64_t d1, unsigned chunks) { return ((d0 | d1) == 0ull) ? 0u : chunks * qn_width(d0, d1); }
static int qn_region_build(const uint8_t *p, unsigned n, int nch, const uint8_t start_prev[4], const uint8_t cache_in[64][4], uint8_t cache_tmp[64][4], uint8_t *out, unsigned *run_io) {
    uint8_t cur[4];
    unsigned i, len = 0, run = *run_io, h;
    memcpy(cur, start_prev, 4); if (nch == 3) cur[3] = 255; memcpy(cache_tmp, cache_in, 64u * 4u);
    for (i = 0; i < n; i++) {
        const uint8_t *q = p + (size_t)i * nch;
        uint8_t px[4]; int dr, dg, db, da;
        px[0] = q[0]; px[1] = q[1]; px[2] = q[2]; px[3] = (nch == 4) ? q[3] : 255;
        if (px[0] == cur[0] && px[1] == cur[1] && px[2] == cur[2] && px[3] == cur[3]) { run++; if (run == 60u) { out[len++] = (uint8_t)(0xC0u | (run - 1u)); h = ((unsigned)cur[0] * 3u + (unsigned)cur[1] * 5u + (unsigned)cur[2] * 7u + (unsigned)cur[3] * 11u) & 63u; memcpy(cache_tmp[h], cur, 4); run = 0; } continue; }
        if (run > 0u) { out[len++] = (uint8_t)(0xC0u | (run - 1u)); h = ((unsigned)cur[0] * 3u + (unsigned)cur[1] * 5u + (unsigned)cur[2] * 7u + (unsigned)cur[3] * 11u) & 63u; memcpy(cache_tmp[h], cur, 4); run = 0; }
        h = ((unsigned)px[0] * 3u + (unsigned)px[1] * 5u + (unsigned)px[2] * 7u + (unsigned)px[3] * 11u) & 63u;
        if (cache_tmp[h][0] == px[0] && cache_tmp[h][1] == px[1] && cache_tmp[h][2] == px[2] && cache_tmp[h][3] == px[3]) out[len++] = (uint8_t)h;
        else {
            dr = (int)px[0] - (int)cur[0]; dg = (int)px[1] - (int)cur[1]; db = (int)px[2] - (int)cur[2]; da = (int)px[3] - (int)cur[3];
            if (da == 0) {
                if (dr >= -2 && dr <= 1 && dg >= -2 && dg <= 1 && db >= -2 && db <= 1) out[len++] = (uint8_t)(0x40u | ((dr + 2) << 4) | ((dg + 2) << 2) | (db + 2));
                else if (dg >= -32 && dg <= 31 && dr - dg >= -8 && dr - dg <= 7 && db - dg >= -8 && db - dg <= 7) { out[len++] = (uint8_t)(0x80u | (dg + 32)); out[len++] = (uint8_t)(((dr - dg + 8) << 4) | (db - dg + 8)); }
                else { out[len++] = 0xFEu; out[len++] = px[0]; out[len++] = px[1]; out[len++] = px[2]; }
            } else { out[len++] = 0xFFu; out[len++] = px[0]; out[len++] = px[1]; out[len++] = px[2]; out[len++] = px[3]; }
            memcpy(cache_tmp[h], px, 4);
        }
        memcpy(cur, px, 4);
    }
    *run_io = run; return (int)len;
}

static int qn_rgb_encode(const uint8_t *px, uint32_t w, uint32_t h, int nch, uint8_t **out, size_t *out_n) {
    uint64_t groups, raw_n, cap; uint8_t *buf, *dst, prev[4] = {0, 0, 0, 255}, cache[64][4];
    uint32_t gpr = (w + 15u) >> 4, x = 0, y = 0; size_t rowbytes = (size_t)w * (size_t)nch;
    int rq_open = 0; unsigned rq_count = 0, rq_run = 0; uint8_t *rq_count_pos = 0;
    raw_n = (uint64_t)w * h * nch; groups = (uint64_t)gpr * h; cap = 14ull + groups * (nch == 3 ? 56ull : 74ull) + 64ull;
    if (cap > (uint64_t)SIZE_MAX) return QOI_NEXT_ERR_LIMIT;
    buf = (uint8_t *)malloc((size_t)cap); if (!buf) return QOI_NEXT_ERR_CAPACITY;
    qn_put_header(buf, qn_flags[nch == 3 ? 0 : 1], w, h); dst = buf + 14; memset(cache, 0, sizeof cache);
#define QN_RQ_CLOSE() do { if (rq_open) { if (rq_run > 0u) { *dst++ = (uint8_t)(0xC0u | (rq_run - 1u)); qn_cache_note(cache, prev); rq_run = 0; } *rq_count_pos = (uint8_t)rq_count; rq_open = 0; rq_count = 0; } } while (0)
    while (y < h) {
        unsigned n = (w - x < 16u) ? (w - x) : 16u;
        const uint8_t *p = px + ((size_t)y * w + x) * nch;
        { int leftz = (n == 16u) ? qn_eq_prev16(p, nch, prev) : qn_eq_prev_n(p, n, nch, prev), flat_long = 0;
        if (leftz && rq_open) {
            unsigned sg = 1; uint32_t fx = x, fy = y; qn_adv(&fx, &fy, w, n);
            while (sg < 12u && fy < h) { unsigned nn = (w - fx < 16u) ? (w - fx) : 16u; const uint8_t *q = px + ((size_t)fy * w + fx) * nch; if (!((nn == 16u) ? qn_eq_prev16(q, nch, prev) : qn_eq_prev_n(q, nn, nch, prev))) break; sg++; qn_adv(&fx, &fy, w, nn); }
            flat_long = sg >= 12u;
        }
        if (leftz && (!rq_open || flat_long)) {
            unsigned cnt = 1; uint32_t cx = x, cy = y; qn_adv(&cx, &cy, w, n);
            while (cnt < 318u && cy < h) { unsigned nn = (w - cx < 16u) ? (w - cx) : 16u; const uint8_t *q = px + ((size_t)cy * w + cx) * nch; if (!((nn == 16u) ? qn_eq_prev16(q, nch, prev) : qn_eq_prev_n(q, nn, nch, prev))) break; cnt++; qn_adv(&cx, &cy, w, nn); }
            QN_RQ_CLOSE(); dst = qn_emit_run(dst, 1u, cnt); qn_cache_note(cache, prev); x = cx; y = cy; continue;
        }
        if (!leftz && y > 0u && ((n == 16u) ? qn_eq_up16(p, rowbytes, nch) : qn_eq_up_n(p, rowbytes, n, nch))) {
            unsigned cnt = 1; uint32_t cx = x, cy = y; const uint8_t *lp = p + (size_t)(n - 1u) * nch; qn_adv(&cx, &cy, w, n);
            while (cnt < 318u && cy < h) { unsigned nn = (w - cx < 16u) ? (w - cx) : 16u; const uint8_t *q = px + ((size_t)cy * w + cx) * nch; if (!((nn == 16u) ? qn_eq_up16(q, rowbytes, nch) : qn_eq_up_n(q, rowbytes, nn, nch))) break; lp = q + (size_t)(nn - 1u) * nch; cnt++; qn_adv(&cx, &cy, w, nn); }
            QN_RQ_CLOSE(); dst = qn_emit_run(dst, 2u, cnt); memcpy(prev, lp, (size_t)nch); if (nch == 3) prev[3] = 255; qn_cache_note(cache, prev); x = cx; y = cy; continue;
        } }
        {
            uint64_t w0[4], w1[4], up0[4] = {0, 0, 0, 0}, up1[4] = {0, 0, 0, 0}, dl0[4], dl1[4], du0[4], du1[4];
            QnPlan pl[4]; unsigned chunks = (n + 7u) >> 3, estl = 0, estu = 0, pt[3], base_cost, prev_a = prev[3], rqrun_next, rqc;
            int alpha_const = 1, hasup = y > 0u, pred, apred = 0, c;
            const uint8_t *up_p = hasup ? px + ((size_t)(y - 1u) * w + x) * nch : 0;
            uint8_t rqbuf[96], rqcache[64][4]; int rqlen;
            qn_extract(p, px + raw_n, n, nch, w0, w1);
            if (nch == 4) { uint64_t a0 = w0[3] & qn_lomask(n), a1 = w1[3] & qn_himask(n), pa = (uint64_t)prev_a * QN_ONE; alpha_const = ((a0 ^ pa) == 0ull && (a1 ^ pa) == 0ull); }
            qn_fwd(w0, w1);
            if (hasup) { qn_extract(up_p, px + raw_n, n, nch, up0, up1); qn_fwd(up0, up1); for (c = 0; c < nch; c++) qn_res_up(w0[c], w1[c], up0[c], up1[c], n, &du0[c], &du1[c]); }
            pt[0] = (prev[0] - prev[1]) & 255u; pt[1] = prev[1]; pt[2] = (prev[2] - prev[1]) & 255u;
            for (c = 0; c < 3; c++) qn_res_left(w0[c], w1[c], pt[c], n, &dl0[c], &dl1[c]);
            if (nch == 4) qn_res_left(w0[3], w1[3], prev_a, n, &dl0[3], &dl1[3]);
            for (c = 0; c < 3; c++) { estl += qn_est(dl0[c], dl1[c], chunks); if (hasup) estu += qn_est(du0[c], du1[c], chunks); }
            pred = (hasup && estu < estl) ? 1 : 0;
            if (nch == 4) { unsigned al = qn_est(dl0[3], dl1[3], chunks), au = hasup ? qn_est(du0[3], du1[3], chunks) : 0u; apred = (hasup && au < al) ? 1 : 0; }
            for (c = 0; c < 3; c++) qn_plan(&pl[c], pred ? du0[c] : dl0[c], pred ? du1[c] : dl1[c], n, 0);
            if (nch == 4 && !alpha_const) { qn_plan(&pl[3], apred ? du0[3] : dl0[3], apred ? du1[3] : dl1[3], n, 0); base_cost = 4u + pl[0].cost + pl[1].cost + pl[2].cost + pl[3].cost; }
            else base_cost = 2u + pl[0].cost + pl[1].cost + pl[2].cost;
            rqrun_next = rq_open ? rq_run : 0u; rqlen = qn_region_build(p, n, nch, prev, (const uint8_t (*)[4])cache, rqcache, rqbuf, &rqrun_next); rqc = (unsigned)rqlen + (rq_open ? 0u : 2u) + ((!rq_open && rqrun_next) ? 1u : 0u);
            if (rqc <= base_cost + 1u) {
                if (!rq_open) { *dst++ = 0x13u; rq_count_pos = dst; *dst++ = 0; rq_open = 1; rq_count = 0; rq_run = 0; }
                memcpy(dst, rqbuf, (size_t)rqlen); dst += rqlen; rq_count++; rq_run = rqrun_next; memcpy(cache, rqcache, sizeof cache);
                memcpy(prev, p + (size_t)(n - 1u) * nch, (size_t)nch); if (nch == 3) prev[3] = 255;
                x += n; if (x >= w) { x = 0; y++; }
                if (rq_count == 255u) QN_RQ_CLOSE();
                continue;
            }
            QN_RQ_CLOSE();
            if (nch == 3 || alpha_const) { unsigned hh = (unsigned)(pred << 2) | ((unsigned)pl[0].tag << 3) | ((unsigned)pl[1].tag << 7) | ((unsigned)pl[2].tag << 11); dst[0] = (uint8_t)hh; dst[1] = (uint8_t)(hh >> 8); dst += 2; }
            else { unsigned h24 = (unsigned)pred | ((unsigned)pl[0].tag << 1) | ((unsigned)pl[1].tag << 5) | ((unsigned)pl[2].tag << 9) | ((unsigned)apred << 13) | ((unsigned)pl[3].tag << 14); *dst++ = 3u; dst[0] = (uint8_t)h24; dst[1] = (uint8_t)(h24 >> 8); dst[2] = (uint8_t)(h24 >> 16); dst += 3; }
            for (c = 0; c < 3; c++) dst = qn_emit(dst, &pl[c], n, 1);
            if (nch == 4 && !alpha_const) dst = qn_emit(dst, &pl[3], n, 1);
            memcpy(prev, p + (size_t)(n - 1u) * nch, (size_t)nch); if (nch == 3) prev[3] = 255; qn_cache_note(cache, prev);
            if (nch == 4 && !alpha_const) qn_cache_group(cache, p, n, nch);
            x += n; if (x >= w) { x = 0; y++; }
        }
    }
    QN_RQ_CLOSE();
#undef QN_RQ_CLOSE
    if ((size_t)(dst - buf) > (size_t)cap) { free(buf); return QOI_NEXT_ERR_LIMIT; }
    *out = buf; *out_n = (size_t)(dst - buf); return QOI_NEXT_OK;
}
static int qn_rgb_b1(const uint8_t **pp, const uint8_t *end, uint8_t *dst, const uint8_t *up, const uint8_t *guard, unsigned n, int nch, const uint8_t prev[4], unsigned pred, unsigned apred, unsigned t0, unsigned t1, unsigned t2, unsigned atag) {
    uint64_t up0[4], up1[4], cw0[4], cw1[4], d0, d1; unsigned pt[3], tags[3], c;
    if ((pred || apred) && !up) return 0;
    if (pred || apred) { qn_extract(up, guard, n, nch, up0, up1); qn_fwd(up0, up1); }
    pt[0] = (prev[0] - prev[1]) & 255u; pt[1] = prev[1]; pt[2] = (prev[2] - prev[1]) & 255u; tags[0] = t0; tags[1] = t1; tags[2] = t2;
    for (c = 0; c < 3; c++) { if (!qn_get_block(pp, end, tags[c], n, &d0, &d1, 1)) return 0; if (pred) qn_recon_up(d0, d1, up0[c], up1[c], &cw0[c], &cw1[c]); else qn_recon_left(d0, d1, pt[c], &cw0[c], &cw1[c]); }
    if (nch == 4) { if (!qn_get_block(pp, end, atag, n, &d0, &d1, 1)) return 0; if (apred) qn_recon_up(d0, d1, up0[3], up1[3], &cw0[3], &cw1[3]); else qn_recon_left(d0, d1, prev[3], &cw0[3], &cw1[3]); }
    qn_store_group(dst, cw0, cw1, n, nch); return 1;
}
static void qn_put_px(uint8_t **d, uint32_t *cx, uint32_t *cy, uint32_t w, int nch, const uint8_t cur[4], unsigned count) {
    unsigned k, c2;
    for (k = 0; k < count; k++) { for (c2 = 0; c2 < (unsigned)nch; c2++) (*d)[c2] = cur[c2]; *d += nch; (*cx)++; if (*cx >= w) { *cx = 0; (*cy)++; } }
}
static int qn_rgb_decode(const uint8_t *in, size_t in_n, uint8_t *pix, uint32_t w, uint32_t h, int nch) {
    const uint8_t *p = in, *end = in + in_n; uint8_t prev[4] = {0, 0, 0, 255}, cache[64][4];
    uint32_t gpr = (w + 15u) >> 4, x = 0, y = 0; uint64_t raw_n = (uint64_t)w * h * nch; const uint8_t *guard = pix + raw_n + 32u;
    memset(cache, 0, sizeof cache);
    while (y < h) {
        unsigned n = (w - x < 16u) ? (w - x) : 16u, b0, kind;
        uint8_t *dst = pix + ((size_t)y * w + x) * nch;
        if (p >= end) return QOI_NEXT_ERR_GRAMMAR;
        b0 = *p++; kind = b0 & 3u;
        if (kind == 1u || kind == 2u) {
            unsigned c6 = b0 >> 2, cnt;
            if (c6 == 0u) return QOI_NEXT_ERR_GRAMMAR;
            if (c6 == 63u) { if (p >= end) return QOI_NEXT_ERR_GRAMMAR; cnt = 63u + *p++; } else cnt = c6;
            if (kind == 2u && y == 0u) return QOI_NEXT_ERR_GRAMMAR;
            if ((uint64_t)cnt > (uint64_t)(gpr - (x >> 4)) + (uint64_t)(h - 1u - y) * gpr) return QOI_NEXT_ERR_GRAMMAR;
            while (cnt--) {
                unsigned nn = (w - x < 16u) ? (w - x) : 16u; uint8_t *d = pix + ((size_t)y * w + x) * nch;
                if (kind == 1u) qn_fill_prev(d, nn, nch, prev);
                else { if (y == 0u) return QOI_NEXT_ERR_GRAMMAR; memcpy(d, d - (size_t)w * nch, (size_t)nn * nch); memcpy(prev, d + (size_t)(nn - 1u) * nch, (size_t)nch); }
                x += nn; if (x >= w) { x = 0; y++; }
            }
            qn_cache_note(cache, prev); continue;
        }
        if (kind == 3u) {
            unsigned sub = b0 >> 2;
            if (sub == 0u) {
                unsigned h24, pred, apred, t0, t1, t2, atag; const uint8_t *up = 0;
                if (nch != 4) return QOI_NEXT_ERR_GRAMMAR;
                if ((size_t)(end - p) < 3u) return QOI_NEXT_ERR_GRAMMAR;
                h24 = (unsigned)p[0] | ((unsigned)p[1] << 8) | ((unsigned)p[2] << 16); p += 3;
                if (h24 >> 18) return QOI_NEXT_ERR_GRAMMAR;
                pred = h24 & 1u; t0 = (h24 >> 1) & 15u; t1 = (h24 >> 5) & 15u; t2 = (h24 >> 9) & 15u; apred = (h24 >> 13) & 1u; atag = (h24 >> 14) & 15u;
                if ((pred || apred) && y == 0u) return QOI_NEXT_ERR_GRAMMAR;
                if (pred || apred) up = pix + ((size_t)(y - 1u) * w + x) * nch;
                if (!qn_rgb_b1(&p, end, dst, up, guard, n, nch, prev, pred, apred, t0, t1, t2, atag)) return QOI_NEXT_ERR_GRAMMAR;
                memcpy(prev, dst + (size_t)(n - 1u) * nch, (size_t)nch); qn_cache_note(cache, prev); qn_cache_group(cache, dst, n, nch);
                x += n; if (x >= w) { x = 0; y++; } continue;
            }
            if (sub == 4u) {
                unsigned cntg, gi, count = 1; uint64_t target = 0, done = 0; uint32_t cx = x, cy = y, rx = x, ry = y;
                uint8_t cur[4], *d;
                if (p >= end) return QOI_NEXT_ERR_GRAMMAR;
                cntg = *p++; if (cntg == 0u) return QOI_NEXT_ERR_GRAMMAR;
                for (gi = 0; gi < cntg; gi++) { unsigned nn; if (ry >= h) return QOI_NEXT_ERR_GRAMMAR; nn = (w - rx < 16u) ? (w - rx) : 16u; target += nn; rx += nn; if (rx >= w) { rx = 0; ry++; } }
                memcpy(cur, prev, 4); if (nch == 3) cur[3] = 255; d = dst;
                while (done < target) {
                    unsigned code;
                    if (p >= end) return QOI_NEXT_ERR_GRAMMAR;
                    code = *p++; count = 1;
                    if (code == 0xFEu) { if ((size_t)(end - p) < 3u) return QOI_NEXT_ERR_GRAMMAR; cur[0] = p[0]; cur[1] = p[1]; cur[2] = p[2]; p += 3; if (nch == 3) cur[3] = 255; }
                    else if (code == 0xFFu) { if (nch != 4 || (size_t)(end - p) < 4u) return QOI_NEXT_ERR_GRAMMAR; memcpy(cur, p, 4); p += 4; }
                    else if (code < 0x40u) { memcpy(cur, cache[code & 63u], 4); if (nch == 3) cur[3] = 255; }
                    else if (code < 0x80u) { int dr = (int)((code >> 4) & 3u) - 2, dg = (int)((code >> 2) & 3u) - 2, db = (int)(code & 3u) - 2; cur[0] = (uint8_t)(cur[0] + dr); cur[1] = (uint8_t)(cur[1] + dg); cur[2] = (uint8_t)(cur[2] + db); }
                    else if (code < 0xC0u) { unsigned b2; int dg, dr, db; if (p >= end) return QOI_NEXT_ERR_GRAMMAR; b2 = *p++; dg = (int)(code & 0x3Fu) - 32; dr = dg - 8 + (int)((b2 >> 4) & 15u); db = dg - 8 + (int)(b2 & 15u); cur[0] = (uint8_t)(cur[0] + dr); cur[1] = (uint8_t)(cur[1] + dg); cur[2] = (uint8_t)(cur[2] + db); }
                    else if (code >= 0xFCu) return QOI_NEXT_ERR_GRAMMAR;
                    else count = (code & 63u) + 1u;
                    if (done + count > target) return QOI_NEXT_ERR_GRAMMAR;
                    qn_cache_note(cache, cur); qn_put_px(&d, &cx, &cy, w, nch, cur, count); done += count;
                }
                memcpy(prev, cur, (size_t)nch); if (nch == 3) prev[3] = 255; x = cx; y = cy; continue;
            }
            return QOI_NEXT_ERR_GRAMMAR;
        }
        {
            unsigned h16, pred, t0, t1, t2; const uint8_t *up = 0;
            if (p >= end) return QOI_NEXT_ERR_GRAMMAR;
            h16 = b0 | ((unsigned)(*p++) << 8); if (h16 >> 15) return QOI_NEXT_ERR_GRAMMAR;
            pred = (h16 >> 2) & 1u; t0 = (h16 >> 3) & 15u; t1 = (h16 >> 7) & 15u; t2 = (h16 >> 11) & 15u;
            if (pred && y == 0u) return QOI_NEXT_ERR_GRAMMAR;
            if (pred) up = pix + ((size_t)(y - 1u) * w + x) * nch;
            if (!qn_rgb_b1(&p, end, dst, up, guard, n, nch, prev, pred, 0u, t0, t1, t2, 0u)) return QOI_NEXT_ERR_GRAMMAR;
            memcpy(prev, dst + (size_t)(n - 1u) * nch, (size_t)nch); if (nch == 3) prev[3] = 255; qn_cache_note(cache, prev);
            x += n; if (x >= w) { x = 0; y++; }
        }
    }
    if (p != end) return QOI_NEXT_ERR_TRAILING;
    return QOI_NEXT_OK;
}

/* ---- I420 / YUVA420P: 32x2 macro groups, 4Y+1U+1V(+4A) blocks ---- */
static void qn_flush_run(uint8_t **pp, uint32_t *pend, int *pkind) {
    uint32_t p = *pend; unsigned k = (unsigned)*pkind;
    while (p) { uint32_t c = p > 286u ? 286u : p; unsigned dir = (unsigned)(k == 2); if (c <= 30u) *(*pp)++ = (uint8_t)(1u | (dir << 2) | (c << 3)); else { *(*pp)++ = (uint8_t)(1u | (dir << 2) | (31u << 3)); *(*pp)++ = (uint8_t)(c - 31u); } p -= c; }
    *pend = 0; *pkind = 0;
}
static void qn_enc_alpha(uint8_t **pp, const uint8_t *ar0, const uint8_t *ar1, unsigned pa0, unsigned pa1, uint32_t n0, uint32_t n1, uint32_t pw, uint32_t rows, uint32_t w, int have_up) {
    uint8_t *p = *pp;
    if (have_up && qn_eqn(ar0, ar0 - w, pw) && (rows == 1u || qn_eqn(ar1, ar0, pw))) *p++ = 1;
    else if (qn_alleq(ar0, pw, ar0[0]) && (rows == 1u || qn_alleq(ar1, pw, ar0[0]))) { *p++ = 5; *p++ = ar0[0]; }
    else {
        unsigned mask = 0, k, slot;
        if (!qn_alleq(ar0, n0, pa0)) mask |= 1u;
        if (n1 && !qn_alleq(ar0 + 16, n1, (unsigned)ar0[15])) mask |= 2u;
        if (rows == 2u && !qn_alleq(ar1, n0, pa1)) mask |= 4u;
        if (rows == 2u && n1 && !qn_alleq(ar1 + 16, n1, (unsigned)ar1[15])) mask |= 8u;
        k = (mask & 1u) + ((mask >> 1) & 1u) + ((mask >> 2) & 1u) + ((mask >> 3) & 1u);
        if (k == 1u) {
            uint8_t tmp[32], *tp = tmp; const uint8_t *bx, *bup; uint32_t af; unsigned bn, bprev, pred, tag, code;
            for (slot = 0; slot < 4u; slot++) if (mask & (1u << slot)) break;
            if (slot == 0u) { bx = ar0; bn = n0; bprev = pa0; bup = have_up ? ar0 - w : 0; }
            else if (slot == 1u) { bx = ar0 + 16; bn = n1; bprev = (unsigned)ar0[15]; bup = (have_up && n1) ? ar0 - w + 16 : 0; }
            else if (slot == 2u) { bx = ar1; bn = n0; bprev = pa1; bup = have_up ? ar0 : 0; }
            else { bx = ar1 + 16; bn = n1; bprev = (unsigned)ar1[15]; bup = (have_up && n1) ? ar0 + 16 : 0; }
            qn_enc_block(&tp, &af, bx, bn, bprev, bup, 1);
            pred = af & 1u; tag = af >> 1;
            if (tag >= 1u && tag <= 4u) code = tag - 1u; else if (tag >= 9u && tag <= 12u) code = tag - 5u; else code = 9u;
            if (code < 8u) *p++ = (uint8_t)(((code + 8u * pred) << 4) | (slot << 2));
            else { uint32_t ah = 3u | (mask << 2) | (af << 6); *p++ = (uint8_t)ah; *p++ = (uint8_t)(ah >> 8); }
            memcpy(p, tmp, (size_t)(tp - tmp)); p += tp - tmp;
        } else if (k == 2u) {
            uint8_t *sp = p; uint32_t ah = 3u | (mask << 2), af; unsigned j = 0; p += 2;
            if (mask & 1u) { qn_enc_block(&p, &af, ar0, n0, pa0, have_up ? ar0 - w : 0, 1); ah |= af << (6u + 5u * j); j++; }
            if (mask & 2u) { qn_enc_block(&p, &af, ar0 + 16, n1, (unsigned)ar0[15], (have_up && n1) ? ar0 - w + 16 : 0, 1); ah |= af << (6u + 5u * j); j++; }
            if (mask & 4u) { qn_enc_block(&p, &af, ar1, n0, pa1, have_up ? ar0 : 0, 1); ah |= af << (6u + 5u * j); j++; }
            if (mask & 8u) { qn_enc_block(&p, &af, ar1 + 16, n1, (unsigned)ar1[15], (have_up && n1) ? ar0 + 16 : 0, 1); ah |= af << (6u + 5u * j); j++; }
            sp[0] = (uint8_t)ah; sp[1] = (uint8_t)(ah >> 8);
        } else {
            uint32_t af[4], ah; uint8_t *sp = p; p += 3;
            qn_enc_block(&p, &af[0], ar0, n0, pa0, (have_up && n0) ? ar0 - w : 0, 1);
            qn_enc_block(&p, &af[1], n1 ? ar0 + 16 : ar0, n1, n1 ? ar0[15] : pa0, (have_up && n1) ? ar0 - w + 16 : 0, 1);
            qn_enc_block(&p, &af[2], rows == 2u ? ar1 : ar0, rows == 2u ? n0 : 0u, pa1, (have_up && rows == 2u) ? ar0 : 0, 1);
            qn_enc_block(&p, &af[3], (rows == 2u && n1) ? ar1 + 16 : (rows == 2u ? ar1 : ar0), rows == 2u ? n1 : 0u, (rows == 2u && n1) ? ar1[15] : pa1, (have_up && rows == 2u && n1) ? ar0 + 16 : 0, 1);
            ah = 2u | (af[0] << 2) | (af[1] << 7) | (af[2] << 12) | (af[3] << 17); sp[0] = (uint8_t)ah; sp[1] = (uint8_t)(ah >> 8); sp[2] = (uint8_t)(ah >> 16);
        }
    }
    *pp = p;
}
static int qn_yuv_encode(const uint8_t *raw, uint32_t W, uint32_t H, int yuva, uint8_t **out, size_t *out_n) {
    uint32_t cw = (W + 1u) / 2u, ch = (H + 1u) / 2u, ngx = (W + 31u) / 32u, ngy = (H + 1u) / 2u, gy, gx, run = 0;
    uint64_t ysz = (uint64_t)W * H, csz = (uint64_t)cw * ch, raw_n = ysz + 2u * csz + (yuva ? ysz : 0u), groups = (uint64_t)ngx * ngy, cap;
    const uint8_t *Y = raw, *U = raw + ysz, *V = U + csz, *A = yuva ? V + csz : 0;
    uint8_t *buf, *p; int rkind = 0;
    cap = 14ull + raw_n + groups * (yuva ? 12ull : 8ull) + 64ull;
    if (cap > (uint64_t)SIZE_MAX || raw_n > (uint64_t)SIZE_MAX - 64u) return QOI_NEXT_ERR_LIMIT;
    buf = (uint8_t *)malloc((size_t)cap); if (!buf) return QOI_NEXT_ERR_CAPACITY;
    qn_put_header(buf, qn_flags[yuva ? 3 : 2], W, H); p = buf + 14;
    for (gy = 0; gy < ngy; gy++) {
        uint32_t y0 = gy * 2u, rows = (y0 + 1u < H) ? 2u : 1u; int have_up = gy > 0;
        for (gx = 0; gx < ngx; gx++) {
            uint32_t x0 = gx * 32u, pw = (W - x0 < 32u) ? W - x0 : 32u, n0 = pw < 16u ? pw : 16u, n1 = pw > 16u ? pw - 16u : 0u;
            uint32_t xc = gx * 16u, nc = (cw - xc < 16u) ? cw - xc : 16u;
            const uint8_t *yr0 = Y + (size_t)y0 * W + x0, *yr1 = rows == 2u ? yr0 + W : yr0, *ur = U + (size_t)gy * cw + xc, *vr = V + (size_t)gy * cw + xc;
            const uint8_t *ar0 = yuva ? A + (size_t)y0 * W + x0 : yr0, *ar1 = (yuva && rows == 2u) ? ar0 + W : ar0;
            unsigned py0 = (gx || y0) ? yr0[-1] : 0u, py1 = (gx && rows == 2u) ? yr1[-1] : 0u, pu = (gx || gy) ? ur[-1] : 0u, pv = (gx || gy) ? vr[-1] : 0u;
            unsigned pa0 = (yuva && (gx || y0)) ? ar0[-1] : 0u, pa1 = (yuva && gx && rows == 2u) ? ar1[-1] : 0u;
            int lz_yuv, a_left, lz, uz_yuv, uz, yconst = 0, yup = 0;
            lz_yuv = qn_alleq(yr0, pw, py0) && (rows == 1u || qn_alleq(yr1, pw, py1)) && qn_alleq(ur, nc, pu) && qn_alleq(vr, nc, pv);
            a_left = !yuva || (qn_alleq(ar0, pw, pa0) && (rows == 1u || qn_alleq(ar1, pw, pa1)));
            lz = lz_yuv && a_left;
            uz_yuv = 0;
            if (gy > 0 && (!lz || rkind == 2)) uz_yuv = qn_eqn(yr0, yr0 - W, pw) && (rows == 1u || qn_eqn(yr1, yr0, pw)) && qn_eqn(ur, ur - cw, nc) && qn_eqn(vr, vr - cw, nc);
            uz = uz_yuv;
            if (uz && yuva) uz = qn_eqn(ar0, ar0 - W, pw) && (rows == 1u || qn_eqn(ar1, ar0, pw));
            if (lz && !(uz && rkind == 2)) { if (rkind != 1) { if (run) qn_flush_run(&p, &run, &rkind); rkind = 1; } run++; continue; }
            if (uz && (rkind == 2 || !lz)) { if (rkind != 2) { if (run) qn_flush_run(&p, &run, &rkind); rkind = 2; } run++; continue; }
            if (run) qn_flush_run(&p, &run, &rkind);
            if (gy > 0 && uz_yuv) yup = 1;
            if (!lz_yuv && !yup) {
                int ok = qn_alleq(yr0, n0, yr0[0]);
                if (ok && n1) ok = qn_alleq(yr0 + 16, n1, yr0[16]);
                if (ok && rows == 2u) { ok = qn_alleq(yr1, n0, yr1[0]); if (ok && n1) ok = qn_alleq(yr1 + 16, n1, yr1[16]); }
                if (ok) ok = qn_alleq(ur, nc, ur[0]) && qn_alleq(vr, nc, vr[0]);
                yconst = ok;
            }
            {
                unsigned achg = (yuva && !a_left) ? 1u : 0u;
                if (lz_yuv || yup) {
                    uint8_t *p2 = p;
                    *p2++ = (uint8_t)(2u | (achg << 3) | ((unsigned)yup << 4));
                    if (achg) qn_enc_alpha(&p2, ar0, ar1, pa0, pa1, n0, n1, pw, rows, W, have_up);
                    p = p2; continue;
                }
                {
                    uint8_t blk[6][32], *bp; uint32_t bfld[6]; unsigned blen[6], bn[6], bprev[6], ns = 0, sc, c;
                    const uint8_t *bptr[6], *bup[6];
                    bptr[0] = yr0; bn[0] = n0; bprev[0] = py0; bup[0] = have_up ? yr0 - W : 0;
                    bptr[1] = n1 ? yr0 + 16 : yr0; bn[1] = n1; bprev[1] = n1 ? (unsigned)yr0[15] : py0; bup[1] = (have_up && n1) ? yr0 - W + 16 : 0;
                    bptr[2] = rows == 2u ? yr1 : yr0; bn[2] = rows == 2u ? n0 : 0u; bprev[2] = py1; bup[2] = (have_up && rows == 2u) ? yr0 : 0;
                    bptr[3] = (rows == 2u && n1) ? yr1 + 16 : (rows == 2u ? yr1 : yr0); bn[3] = rows == 2u ? n1 : 0u; bprev[3] = (rows == 2u && n1) ? (unsigned)yr1[15] : py1; bup[3] = (have_up && rows == 2u && n1) ? yr0 + 16 : 0;
                    bptr[4] = ur; bn[4] = nc; bprev[4] = pu; bup[4] = have_up ? ur - cw : 0;
                    bptr[5] = vr; bn[5] = nc; bprev[5] = pv; bup[5] = have_up ? vr - cw : 0;
                    for (c = 0; c < 6u; c++) {
                        if (qn_alleq(bptr[c], bn[c], bprev[c])) { bfld[c] = 0; blen[c] = 0; }
                        else { bp = blk[c]; qn_enc_block(&bp, &bfld[c], bptr[c], bn[c], bprev[c], bup[c], 1); blen[c] = (unsigned)(bp - blk[c]); }
                        if (bfld[c]) ns++;
                    }
                    sc = 1u + ns;
                    for (c = 0; c < 6u; c++) if (bfld[c]) sc += blen[c];
                    if (yconst) {
                        if (!(ns >= 1u && ns <= 2u && sc < 7u)) {
                            uint8_t *p2 = p;
                            *p2++ = (uint8_t)(2u | 4u | (achg << 3));
                            *p2++ = yr0[0]; *p2++ = n1 ? yr0[16] : 0u; *p2++ = rows == 2u ? yr1[0] : 0u; *p2++ = (rows == 2u && n1) ? yr1[16] : 0u; *p2++ = ur[0]; *p2++ = vr[0];
                            if (achg) qn_enc_alpha(&p2, ar0, ar1, pa0, pa1, n0, n1, pw, rows, W, have_up);
                            p = p2; continue;
                        }
                    }
                    if (ns >= 1u && ns <= 2u) {
                        *p++ = (uint8_t)(2u | (achg << 3) | (ns << 5));
                        for (c = 0; c < 6u; c++) if (bfld[c]) *p++ = (uint8_t)(c | (bfld[c] << 3));
                        for (c = 0; c < 6u; c++) if (bfld[c]) { memcpy(p, blk[c], blen[c]); p += blen[c]; }
                        if (achg) qn_enc_alpha(&p, ar0, ar1, pa0, pa1, n0, n1, pw, rows, W, have_up);
                        continue;
                    }
                    {
                        uint8_t *hp = p; uint32_t hdr = 0; unsigned kind = 0; p += 4;
                        for (c = 0; c < 6u; c++) { memcpy(p, blk[c], blen[c]); p += blen[c]; hdr |= bfld[c] << (2u + 5u * c); }
                        if (achg) { qn_enc_alpha(&p, ar0, ar1, pa0, pa1, n0, n1, pw, rows, W, have_up); kind = 3u; }
                        hdr |= kind; qn_wr32le(hp, hdr);
                    }
                }
            }
        }
    }
    if (run) qn_flush_run(&p, &run, &rkind);
    *out = buf; *out_n = (size_t)(p - buf); return QOI_NEXT_OK;
}
static int qn_fill_run(uint8_t *Y, uint8_t *U, uint8_t *V, uint8_t *A, uint32_t w, uint32_t h, uint32_t cw, uint32_t gy, uint32_t gx, unsigned kind) {
    uint32_t x0 = gx * 32u, y0 = gy * 2u, pw = (w - x0 < 32u) ? w - x0 : 32u, xc = gx * 16u, rows = (y0 + 1u < h) ? 2u : 1u, nc = (cw - xc < 16u) ? cw - xc : 16u;
    uint8_t *yr0 = Y + (size_t)y0 * w + x0, *yr1 = yr0 + w, *ur = U + (size_t)gy * cw + xc, *vr = V + (size_t)gy * cw + xc, *ar0 = A ? A + (size_t)y0 * w + x0 : 0, *ar1 = ar0 ? ar0 + w : 0;
    if (kind == 1u) {
        memset(yr0, (gx || y0) ? yr0[-1] : 0, pw); if (rows == 2u) memset(yr1, gx ? yr1[-1] : 0, pw);
        memset(ur, (gx || gy) ? ur[-1] : 0, nc); memset(vr, (gx || gy) ? vr[-1] : 0, nc);
        if (ar0) { memset(ar0, (gx || y0) ? ar0[-1] : 0, pw); if (rows == 2u) memset(ar1, gx ? ar1[-1] : 0, pw); } return 1;
    }
    if (kind == 2u) {
        if (gy == 0u) return 0;
        memcpy(yr0, yr0 - w, pw); if (rows == 2u) memcpy(yr1, yr0, pw); memcpy(ur, ur - cw, nc); memcpy(vr, vr - cw, nc);
        if (ar0) { memcpy(ar0, ar0 - w, pw); if (rows == 2u) memcpy(ar1, ar0, pw); } return 1;
    }
    return 0;
}
static int qn_dec_yuv_block(const uint8_t **pp, const uint8_t *end, uint32_t field, uint8_t *dst, unsigned n, unsigned prev, const uint8_t *up) {
    uint64_t d0, d1, s0, s1, u0 = 0, u1 = 0; unsigned pred = field & 1u, tag = field >> 1;
    if (n == 0u) return 1;
    if (!qn_get_block(pp, end, tag, n, &d0, &d1, 0)) return 0;
    if (pred) { if (!up) return 0; qn_load_n(up, n, &u0, &u1); qn_recon_up(d0, d1, u0, u1, &s0, &s1); } else qn_recon_left(d0, d1, prev, &s0, &s1);
    qn_store_n(dst, n, s0, s1); return 1;
}
static int qn_dec_a_slots(const uint8_t **pp, const uint8_t *end, uint8_t *ar0, uint8_t *ar1, uint32_t n0, uint32_t n1, uint32_t rows, uint32_t gx, int have_up, uint32_t w, unsigned pa0, unsigned pa1, unsigned mask, unsigned f0, unsigned f1) {
    const uint8_t *p = *pp; unsigned slot, j = 0;
    for (slot = 0; slot < 4u; slot++) {
        uint8_t *dst; uint32_t nn; unsigned pv, fld = 0; const uint8_t *up;
        if (mask & (1u << slot)) { fld = j ? f1 : f0; j++; }
        if (slot == 0u) { dst = ar0; nn = n0; pv = pa0; up = have_up ? ar0 - w : 0; }
        else if (slot == 1u) { dst = n1 ? ar0 + 16 : ar0; nn = n1; pv = n1 ? (unsigned)ar0[15] : 0u; up = (have_up && n1) ? ar0 - w + 16 : 0; }
        else if (slot == 2u) { dst = rows == 2u ? ar1 : ar0; nn = rows == 2u ? n0 : 0u; pv = (rows == 2u && gx) ? pa1 : 0u; up = have_up ? ar0 : 0; }
        else { dst = (rows == 2u && n1) ? ar1 + 16 : (rows == 2u ? ar1 : ar0); nn = rows == 2u ? n1 : 0u; pv = (rows == 2u && n1) ? (unsigned)ar1[15] : 0u; up = (have_up && rows == 2u && n1) ? ar0 + 16 : 0; }
        if (!qn_dec_yuv_block(&p, end, fld, dst, nn, pv, up)) return 0;
    }
    *pp = p; return 1;
}
static int qn_dec_alpha(const uint8_t **pp, const uint8_t *end, uint8_t *ar0, uint8_t *ar1, uint32_t n0, uint32_t n1, uint32_t pw, uint32_t rows, uint32_t gx, int have_up, uint32_t w, unsigned pa0, unsigned pa1) {
    const uint8_t *p = *pp; unsigned a0, am;
    if (p >= end) return 0;
    a0 = *p++; am = a0 & 3u;
    if (am == 0u) {
        if (!qn_dec_a_slots(&p, end, ar0, ar1, n0, n1, rows, gx, have_up, w, pa0, pa1, 1u << ((a0 >> 2) & 3u), qn_am0_tab[a0 >> 4], 0u)) return 0;
    } else if (am == 1u) {
        if (a0 == 1u) { if (!have_up) return 0; memcpy(ar0, ar0 - w, pw); if (rows == 2u) memcpy(ar1, ar0, pw); }
        else if (a0 == 5u) { unsigned av; if (p >= end) return 0; av = *p++; memset(ar0, (int)av, pw); if (rows == 2u) memset(ar1, (int)av, pw); }
        else return 0;
    } else if (am == 2u) {
        uint32_t ah; uint8_t *as1, *as2, *as3;
        if ((size_t)(end - p) < 2u) return 0;
        ah = a0 | ((uint32_t)p[0] << 8) | ((uint32_t)p[1] << 16); p += 2;
        as1 = n1 ? ar0 + 16 : ar0; as2 = rows == 2u ? ar1 : ar0; as3 = (rows == 2u && n1) ? ar1 + 16 : as2;
        if (!qn_dec_yuv_block(&p, end, (ah >> 2) & 31u, ar0, n0, pa0, have_up ? ar0 - w : 0)) return 0;
        if (!qn_dec_yuv_block(&p, end, (ah >> 7) & 31u, as1, n1, n1 ? (unsigned)ar0[15] : 0u, (have_up && n1) ? ar0 - w + 16 : 0)) return 0;
        if (!qn_dec_yuv_block(&p, end, (ah >> 12) & 31u, as2, rows == 2u ? n0 : 0u, (rows == 2u && gx) ? pa1 : 0u, have_up ? ar0 : 0)) return 0;
        if (!qn_dec_yuv_block(&p, end, (ah >> 17) & 31u, as3, rows == 2u ? n1 : 0u, (rows == 2u && n1) ? (unsigned)ar1[15] : 0u, (have_up && rows == 2u && n1) ? ar0 + 16 : 0)) return 0;
    } else {
        unsigned mask = (a0 >> 2) & 15u, k; uint32_t ah;
        k = (mask & 1u) + ((mask >> 1) & 1u) + ((mask >> 2) & 1u) + ((mask >> 3) & 1u);
        if (mask == 0u || k > 2u || p >= end) return 0;
        ah = a0 | ((uint32_t)*p++ << 8);
        if (!qn_dec_a_slots(&p, end, ar0, ar1, n0, n1, rows, gx, have_up, w, pa0, pa1, mask, (ah >> 6) & 31u, (ah >> 11) & 31u)) return 0;
    }
    *pp = p; return 1;
}
static int qn_yuv_decode(const uint8_t *in, size_t in_n, uint32_t W, uint32_t H, int yuva, uint8_t *pix) {
    uint32_t cw = (W + 1u) / 2u, ch = (H + 1u) / 2u, ngx = (W + 31u) / 32u, ngy = (H + 1u) / 2u, gy, gx, run = 0;
    uint64_t ysz = (uint64_t)W * H, csz = (uint64_t)cw * ch;
    uint8_t *Y = pix, *U = Y + ysz, *V = U + csz, *A = yuva ? V + csz : 0;
    const uint8_t *p = in, *end = in + in_n; unsigned run_kind = 0;
    for (gy = 0; gy < ngy; gy++) {
        uint32_t y0 = gy * 2u, rows = (y0 + 1u < H) ? 2u : 1u; int have_up = gy > 0;
        for (gx = 0; gx < ngx; gx++) {
            uint32_t x0 = gx * 32u, pw = (W - x0 < 32u) ? W - x0 : 32u, n0 = pw < 16u ? pw : 16u, n1 = pw > 16u ? pw - 16u : 0u, xc = gx * 16u, nc = (cw - xc < 16u) ? cw - xc : 16u;
            uint8_t *yr0 = Y + (size_t)y0 * W + x0, *yr1 = yr0 + W, *ur = U + (size_t)gy * cw + xc, *vr = V + (size_t)gy * cw + xc, *ar0 = yuva ? A + (size_t)y0 * W + x0 : 0, *ar1 = ar0 ? ar0 + W : 0;
            unsigned tok, kind; uint32_t hdr;
            if (run) { if (!qn_fill_run(Y, U, V, A, W, H, cw, gy, gx, run_kind)) return QOI_NEXT_ERR_GRAMMAR; run--; continue; }
            if (p >= end) return QOI_NEXT_ERR_GRAMMAR;
            tok = *p++; kind = tok & 3u;
            if (kind == 1u) {
                unsigned dir = (tok >> 2) & 1u, cnt = tok >> 3;
                if (cnt == 0u) return QOI_NEXT_ERR_GRAMMAR;
                if (cnt == 31u) { if (p >= end) return QOI_NEXT_ERR_GRAMMAR; cnt = 31u + *p++; }
                run = cnt - 1u; run_kind = dir ? 2u : 1u;
                if (!qn_fill_run(Y, U, V, A, W, H, cw, gy, gx, run_kind)) return QOI_NEXT_ERR_GRAMMAR;
                continue;
            }
            if (kind == 2u) {
                unsigned yconst = (tok >> 2) & 1u, achg = (tok >> 3) & 1u, yup = (tok >> 4) & 1u, sub = tok >> 5;
                if ((achg && !yuva) || sub >= 3u) return QOI_NEXT_ERR_GRAMMAR;
                if (sub != 0u) {
                    uint8_t *bd[6]; unsigned bn[6], idx[2], fld[2], j = 0, s; const uint8_t *bu[6];
                    if (yconst || yup || (size_t)(end - p) < sub) return QOI_NEXT_ERR_GRAMMAR;
                    idx[0] = p[0] & 7u; fld[0] = p[0] >> 3;
                    if (sub == 2u) { idx[1] = p[1] & 7u; fld[1] = p[1] >> 3; }
                    p += sub;
                    if (idx[0] > 5u || (sub == 2u && (idx[1] > 5u || idx[0] >= idx[1]))) return QOI_NEXT_ERR_GRAMMAR;
                    bd[0] = yr0; bn[0] = n0; bu[0] = have_up ? yr0 - W : 0;
                    bd[1] = n1 ? yr0 + 16 : yr0; bn[1] = n1; bu[1] = (have_up && n1) ? yr0 - W + 16 : 0;
                    bd[2] = rows == 2u ? yr1 : yr0; bn[2] = rows == 2u ? n0 : 0u; bu[2] = have_up ? yr0 : 0;
                    bd[3] = (rows == 2u && n1) ? yr1 + 16 : (rows == 2u ? yr1 : yr0); bn[3] = rows == 2u ? n1 : 0u; bu[3] = (have_up && rows == 2u && n1) ? yr0 + 16 : 0;
                    bd[4] = ur; bn[4] = nc; bu[4] = have_up ? ur - cw : 0;
                    bd[5] = vr; bn[5] = nc; bu[5] = have_up ? vr - cw : 0;
                    for (s = 0; s < 6u; s++) {
                        uint32_t f = 0; unsigned pv;
                        if (j < sub && idx[j] == s) { f = fld[j]; j++; }
                        if (s == 0u) pv = (gx || y0) ? (unsigned)yr0[-1] : 0u;
                        else if (s == 1u) pv = n1 ? (unsigned)yr0[15] : 0u;
                        else if (s == 2u) pv = (rows == 2u && gx) ? (unsigned)yr1[-1] : 0u;
                        else if (s == 3u) pv = (rows == 2u && n1) ? (unsigned)yr1[15] : 0u;
                        else if (s == 4u) pv = (gx || gy) ? (unsigned)ur[-1] : 0u;
                        else pv = (gx || gy) ? (unsigned)vr[-1] : 0u;
                        if (!qn_dec_yuv_block(&p, end, f, bd[s], bn[s], pv, bu[s])) return QOI_NEXT_ERR_GRAMMAR;
                    }
                } else {
                    if (yup && (yconst || gy == 0u)) return QOI_NEXT_ERR_GRAMMAR;
                    if (yconst) {
                        const uint8_t *q;
                        if ((size_t)(end - p) < 6u) return QOI_NEXT_ERR_GRAMMAR;
                        q = p; memset(yr0, q[0], n0); if (n1) memset(yr0 + 16, q[1], n1);
                        if (rows == 2u) { memset(yr1, q[2], n0); if (n1) memset(yr1 + 16, q[3], n1); }
                        memset(ur, q[4], nc); memset(vr, q[5], nc); p += 6;
                    } else if (yup) { memcpy(yr0, yr0 - W, pw); if (rows == 2u) memcpy(yr1, yr0, pw); memcpy(ur, ur - cw, nc); memcpy(vr, vr - cw, nc); }
                    else { memset(yr0, (gx || y0) ? yr0[-1] : 0, pw); if (rows == 2u) memset(yr1, gx ? yr1[-1] : 0, pw); memset(ur, (gx || gy) ? ur[-1] : 0, nc); memset(vr, (gx || gy) ? vr[-1] : 0, nc); }
                }
                if (yuva) {
                    unsigned pa0 = (gx || y0) ? ar0[-1] : 0u, pa1 = (gx && rows == 2u) ? ar1[-1] : 0u;
                    if (achg) { if (!qn_dec_alpha(&p, end, ar0, ar1, n0, n1, pw, rows, gx, have_up, W, pa0, pa1)) return QOI_NEXT_ERR_GRAMMAR; }
                    else { memset(ar0, pa0, pw); if (rows == 2u) memset(ar1, pa1, pw); }
                }
                continue;
            }
            if (kind == 3u && !yuva) return QOI_NEXT_ERR_GRAMMAR;
            if ((size_t)(end - p) < 3u) return QOI_NEXT_ERR_GRAMMAR;
            hdr = (uint32_t)tok | ((uint32_t)p[0] << 8) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 24); p += 3;
            {
                uint8_t *s1 = n1 ? yr0 + 16 : yr0, *s2 = rows == 2u ? yr1 : yr0, *s3 = (rows == 2u && n1) ? yr1 + 16 : s2;
                if (!qn_dec_yuv_block(&p, end, (hdr >> 2) & 31u, yr0, n0, (gx || y0) ? (unsigned)yr0[-1] : 0u, have_up ? yr0 - W : 0)) return QOI_NEXT_ERR_GRAMMAR;
                if (!qn_dec_yuv_block(&p, end, (hdr >> 7) & 31u, s1, n1, n1 ? (unsigned)yr0[15] : 0u, (have_up && n1) ? yr0 - W + 16 : 0)) return QOI_NEXT_ERR_GRAMMAR;
                if (!qn_dec_yuv_block(&p, end, (hdr >> 12) & 31u, s2, rows == 2u ? n0 : 0u, (rows == 2u && gx) ? (unsigned)yr1[-1] : 0u, have_up ? yr0 : 0)) return QOI_NEXT_ERR_GRAMMAR;
                if (!qn_dec_yuv_block(&p, end, (hdr >> 17) & 31u, s3, rows == 2u ? n1 : 0u, (rows == 2u && n1) ? (unsigned)yr1[15] : 0u, (have_up && rows == 2u && n1) ? yr0 + 16 : 0)) return QOI_NEXT_ERR_GRAMMAR;
                if (!qn_dec_yuv_block(&p, end, (hdr >> 22) & 31u, ur, nc, (gx || gy) ? (unsigned)ur[-1] : 0u, have_up ? ur - cw : 0)) return QOI_NEXT_ERR_GRAMMAR;
                if (!qn_dec_yuv_block(&p, end, (hdr >> 27) & 31u, vr, nc, (gx || gy) ? (unsigned)vr[-1] : 0u, have_up ? vr - cw : 0)) return QOI_NEXT_ERR_GRAMMAR;
            }
            if (yuva) {
                unsigned pa0 = (gx || y0) ? ar0[-1] : 0u, pa1 = (gx && rows == 2u) ? ar1[-1] : 0u;
                if (kind == 0u) { memset(ar0, pa0, pw); if (rows == 2u) memset(ar1, pa1, pw); }
                else if (!qn_dec_alpha(&p, end, ar0, ar1, n0, n1, pw, rows, gx, have_up, W, pa0, pa1)) return QOI_NEXT_ERR_GRAMMAR;
            }
        }
    }
    if (run != 0u) return QOI_NEXT_ERR_GRAMMAR;
    if (p != end) return QOI_NEXT_ERR_TRAILING;
    return QOI_NEXT_OK;
}

/* ---- QNC3 container and public API ---- */
static int qn_raw_size(uint32_t fmt, uint32_t w, uint32_t h, uint64_t *out) {
    uint64_t cw = ((uint64_t)w + 1u) / 2u, ch = ((uint64_t)h + 1u) / 2u, n;
    if (fmt >= 4u) return 0;
    if (fmt < 2u) n = (uint64_t)w * h * (fmt == 0u ? 3u : 4u);
    else n = (uint64_t)w * h + 2u * cw * ch + (fmt == 3u ? (uint64_t)w * h : 0u);
    if (n > (uint64_t)SIZE_MAX - 32u) return 0;
    *out = n; return 1;
}
int qoi_next_parse_header(const uint8_t *stream, size_t size, qoi_next_header *h) {
    uint32_t fmt, w, hh;
    if (!stream || !h) return QOI_NEXT_ERR_ARG;
    if (size < 4u) return QOI_NEXT_ERR_TRUNCATED;
    if (memcmp(stream, "QNC3", 4) != 0) return QOI_NEXT_ERR_MAGIC;
    if (size < 14u) return QOI_NEXT_ERR_TRUNCATED;
    if (stream[5] != 0) return QOI_NEXT_ERR_FLAGS;
    for (fmt = 0; fmt < 4u; fmt++) if (qn_flags[fmt] == stream[4]) break;
    if (fmt == 4u) return QOI_NEXT_ERR_FLAGS;
    w = qn_rd32le(stream + 6); hh = qn_rd32le(stream + 10);
    if (!w || !hh) return QOI_NEXT_ERR_DIMENSIONS;
    if (w > QN_MAX_DIM || hh > QN_MAX_DIM) return QOI_NEXT_ERR_LIMIT;
    h->width = w; h->height = hh; h->format = fmt; h->flags = 0; h->header_size = 14;
    return QOI_NEXT_OK;
}
int qoi_next_encode(const void *pixels, const qoi_next_desc *d, uint8_t **out_stream, size_t *out_size) {
    uint64_t raw;
    if (!pixels || !d || !out_stream || !out_size) return QOI_NEXT_ERR_ARG;
    *out_stream = 0; *out_size = 0;
    if (d->width == 0u || d->height == 0u) return QOI_NEXT_ERR_DIMENSIONS;
    if (d->width > QN_MAX_DIM || d->height > QN_MAX_DIM) return QOI_NEXT_ERR_LIMIT;
    if (d->format >= 4u) return QOI_NEXT_ERR_FLAGS;
    if (!(d->flags == 0u || (d->format == QOI_NEXT_YUVA420P && d->flags == QOI_NEXT_ROW_RUN))) return QOI_NEXT_ERR_FLAGS;
    if (!qn_raw_size(d->format, d->width, d->height, &raw)) return QOI_NEXT_ERR_LIMIT;
    if (d->format == QOI_NEXT_RGB || d->format == QOI_NEXT_RGBA) return qn_rgb_encode((const uint8_t *)pixels, d->width, d->height, d->format == QOI_NEXT_RGB ? 3 : 4, out_stream, out_size);
    return qn_yuv_encode((const uint8_t *)pixels, d->width, d->height, d->format == QOI_NEXT_YUVA420P, out_stream, out_size);
}
int qoi_next_decode(const uint8_t *stream, size_t size, qoi_next_desc *d, uint32_t out_format, void **out_pixels) {
    qoi_next_header h; uint64_t raw; uint8_t *pix; int r;
    if (!stream || !d || !out_pixels) return QOI_NEXT_ERR_ARG;
    memset(d, 0, sizeof *d); *out_pixels = 0;
    r = qoi_next_parse_header(stream, size, &h);
    if (r != QOI_NEXT_OK) return r;
    if (out_format != QOI_NEXT_KEEP && out_format != h.format) return QOI_NEXT_ERR_ARG;
    if (!qn_raw_size(h.format, h.width, h.height, &raw) || raw > (uint64_t)SIZE_MAX - 32u) return QOI_NEXT_ERR_LIMIT;
    pix = (uint8_t *)malloc((size_t)raw + 32u); if (!pix) return QOI_NEXT_ERR_CAPACITY;
    if (h.format == QOI_NEXT_RGB || h.format == QOI_NEXT_RGBA) r = qn_rgb_decode(stream + h.header_size, size - h.header_size, pix, h.width, h.height, h.format == QOI_NEXT_RGB ? 3 : 4);
    else r = qn_yuv_decode(stream + h.header_size, size - h.header_size, h.width, h.height, h.format == QOI_NEXT_YUVA420P, pix);
    if (r != QOI_NEXT_OK) { free(pix); return r; }
    d->width = h.width; d->height = h.height; d->format = h.format; d->colorspace = 0; d->flags = 0; *out_pixels = pix;
    return QOI_NEXT_OK;
}
#endif /* QOI_NEXT_IMPLEMENTATION */
