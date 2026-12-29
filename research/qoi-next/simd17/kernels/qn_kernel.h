/* qn_kernel.h - 16-sample QNC3 block primitives for scalar, AVX2 and NEON.
 *
 * Semantics: c99ref16 block codec plus the pre_round17 HALF_FIXED (tag 12) definition.
 * Residual bytes are d = s - pred (mod 256); sample order is increasing byte lane.
 * All kernels are pure functions over fixed-size blocks; they do not allocate or
 * touch global mutable state.
 */
#ifndef QN_KERNEL_H
#define QN_KERNEL_H
#include <stddef.h>
#include <stdint.h>

/* FIXED (tag 1..8), n in 1..16, w in 1..8. Payload = ceil(n*w/8) bytes, LSB-first.
 * Input d is residual bytes; the kernel adds bias 1<<(w-1) and keeps the low w bits.
 * n==16: first 8 samples -> dst[0..w-1], next 8 -> dst[w..2w-1], written as two
 * 8-byte stores (dst must have 16 writable bytes; bytes beyond 2w are unspecified).
 * n<16: writes exactly ceil(n*w/8) bytes and leaves unused high bits zero.
 * unpack writes 16 residual bytes (lanes >= n are zero). For n==16 the caller must
 * guarantee src has w+8 readable bytes (8-byte loads at src and src+w); for n<16
 * the kernel copies ceil(n*w/8) bytes into a zero-padded local buffer first. */
void qn_fixed_pack_scalar(uint8_t *dst, const uint8_t *d, unsigned n, unsigned w);
void qn_fixed_unpack_scalar(uint8_t *d, const uint8_t *src, unsigned n, unsigned w);
void qn_fixed_pack_avx2(uint8_t *dst, const uint8_t *d, unsigned n, unsigned w);
void qn_fixed_unpack_avx2(uint8_t *d, const uint8_t *src, unsigned n, unsigned w);
void qn_fixed_pack_neon(uint8_t *dst, const uint8_t *d, unsigned n, unsigned w);
void qn_fixed_unpack_neon(uint8_t *d, const uint8_t *src, unsigned n, unsigned w);

/* HALF_FIXED (tag 12): legal only for 9 <= n <= 16 and w0,w1 in 0..8.
 * Header byte = w0 | (w1<<4). Samples 0..7 use w0 -> w0 payload bytes; samples
 * 8..n-1 use w1 -> ceil((n-8)*w1/8) bytes. A width of 0 means an all-zero half
 * with no payload bytes. Bias per half is 1<<(w-1). emit returns header+payload
 * bytes or 0 on invalid arguments. get returns consumed bytes (>=1) or -1 on
 * invalid header/n/truncation; lanes >= n are zero. */
int qn_half_emit_scalar(uint8_t *dst, const uint8_t *d, unsigned n, unsigned w0, unsigned w1);
int qn_half_get_scalar(uint8_t *d, const uint8_t *src, size_t avail, unsigned n);
int qn_half_emit_avx2(uint8_t *dst, const uint8_t *d, unsigned n, unsigned w0, unsigned w1);
int qn_half_get_avx2(uint8_t *d, const uint8_t *src, size_t avail, unsigned n);
int qn_half_emit_neon(uint8_t *dst, const uint8_t *d, unsigned n, unsigned w0, unsigned w1);
int qn_half_get_neon(uint8_t *d, const uint8_t *src, size_t avail, unsigned n);

/* 16-sample predictor primitives (n = 16). LEFT uses prev for sample 0. */
void qn_left_residual_scalar(uint8_t d[16], const uint8_t s[16], unsigned prev);
void qn_left_recon_scalar(uint8_t s[16], const uint8_t d[16], unsigned prev);
void qn_left_residual_avx2(uint8_t d[16], const uint8_t s[16], unsigned prev);
void qn_left_recon_avx2(uint8_t s[16], const uint8_t d[16], unsigned prev);
void qn_left_residual_neon(uint8_t d[16], const uint8_t s[16], unsigned prev);
void qn_left_recon_neon(uint8_t s[16], const uint8_t d[16], unsigned prev);
void qn_up_residual_scalar(uint8_t d[16], const uint8_t s[16], const uint8_t u[16]);
void qn_up_recon_scalar(uint8_t s[16], const uint8_t d[16], const uint8_t u[16]);
void qn_up_residual_avx2(uint8_t d[16], const uint8_t s[16], const uint8_t u[16]);
void qn_up_recon_avx2(uint8_t s[16], const uint8_t d[16], const uint8_t u[16]);
void qn_up_residual_neon(uint8_t d[16], const uint8_t s[16], const uint8_t u[16]);
void qn_up_recon_neon(uint8_t s[16], const uint8_t d[16], const uint8_t u[16]);

/* RGB/RGBA 16-pixel batch transform: forward outputs (R-G, G, B-G, [A]);
 * inverse consumes those planes and restores packed pixels. */
void qn_rgb_forward_scalar(uint8_t r[16], uint8_t g[16], uint8_t b[16], const uint8_t px[48]);
void qn_rgb_inverse_scalar(uint8_t px[48], const uint8_t r[16], const uint8_t g[16], const uint8_t b[16]);
void qn_rgba_forward_scalar(uint8_t r[16], uint8_t g[16], uint8_t b[16], uint8_t a[16], const uint8_t px[64]);
void qn_rgba_inverse_scalar(uint8_t px[64], const uint8_t r[16], const uint8_t g[16], const uint8_t b[16], const uint8_t a[16]);
void qn_rgb_forward_avx2(uint8_t r[16], uint8_t g[16], uint8_t b[16], const uint8_t px[48]);
void qn_rgb_inverse_avx2(uint8_t px[48], const uint8_t r[16], const uint8_t g[16], const uint8_t b[16]);
void qn_rgba_forward_avx2(uint8_t r[16], uint8_t g[16], uint8_t b[16], uint8_t a[16], const uint8_t px[64]);
void qn_rgba_inverse_avx2(uint8_t px[64], const uint8_t r[16], const uint8_t g[16], const uint8_t b[16], const uint8_t a[16]);
void qn_rgb_forward_neon(uint8_t r[16], uint8_t g[16], uint8_t b[16], const uint8_t px[48]);
void qn_rgb_inverse_neon(uint8_t px[48], const uint8_t r[16], const uint8_t g[16], const uint8_t b[16]);
void qn_rgba_forward_neon(uint8_t r[16], uint8_t g[16], uint8_t b[16], uint8_t a[16], const uint8_t px[64]);
void qn_rgba_inverse_neon(uint8_t px[64], const uint8_t r[16], const uint8_t g[16], const uint8_t b[16], const uint8_t a[16]);

/* x86-64 benchmark loops (same semantics scalar vs AVX2). Block strides:
 * fixed/up: 16 B in/out; rgb: 48 B (r,g,b planes or packed RGB); rgba: 64 B.
 * FIXED/UP loops cycle w = (block & 7) + 1. */
void qn_bench_enc_fixed_scalar(uint8_t *dst, const uint8_t *s, unsigned prev, size_t nblocks);
void qn_bench_dec_fixed_scalar(uint8_t *s, const uint8_t *src, unsigned prev, size_t nblocks);
void qn_bench_enc_fixed_avx2(uint8_t *dst, const uint8_t *s, unsigned prev, size_t nblocks);
void qn_bench_dec_fixed_avx2(uint8_t *s, const uint8_t *src, unsigned prev, size_t nblocks);
void qn_bench_enc_up_scalar(uint8_t *dst, const uint8_t *s, const uint8_t *u, size_t nblocks);
void qn_bench_dec_up_scalar(uint8_t *s, const uint8_t *src, const uint8_t *u, size_t nblocks);
void qn_bench_enc_up_avx2(uint8_t *dst, const uint8_t *s, const uint8_t *u, size_t nblocks);
void qn_bench_dec_up_avx2(uint8_t *s, const uint8_t *src, const uint8_t *u, size_t nblocks);
void qn_bench_rgb_fwd_scalar(uint8_t *dst, const uint8_t *px, size_t nblocks);
void qn_bench_rgb_inv_scalar(uint8_t *px, const uint8_t *planes, size_t nblocks);
void qn_bench_rgb_fwd_avx2(uint8_t *dst, const uint8_t *px, size_t nblocks);
void qn_bench_rgb_inv_avx2(uint8_t *px, const uint8_t *planes, size_t nblocks);
void qn_bench_rgba_fwd_scalar(uint8_t *dst, const uint8_t *px, size_t nblocks);
void qn_bench_rgba_inv_scalar(uint8_t *px, const uint8_t *planes, size_t nblocks);
void qn_bench_rgba_fwd_avx2(uint8_t *dst, const uint8_t *px, size_t nblocks);
void qn_bench_rgba_inv_avx2(uint8_t *px, const uint8_t *planes, size_t nblocks);
#endif
