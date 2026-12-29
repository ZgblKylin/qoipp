/* bench_kernel.c - short-screening benchmark: scalar vs AVX2 16-sample kernels (NON-FINAL).
 * Pin to one core externally: taskset -c 13 <binary>. Uses rdtsc + CLOCK_MONOTONIC. */
#define _GNU_SOURCE
#include "qn_kernel.h"
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <x86intrin.h>

#define FIXED_BLOCKS 2048u
#define PIX_BLOCKS 1024u
#define MAX_REPS 200000u
#define ROUNDS 7

static uint8_t fix_in[FIXED_BLOCKS * 16u], fix_dst_s[FIXED_BLOCKS * 16u], fix_dst_v[FIXED_BLOCKS * 16u];
static uint8_t fix_src[FIXED_BLOCKS * 16u], fix_out_s[FIXED_BLOCKS * 16u], fix_out_v[FIXED_BLOCKS * 16u];
static uint8_t up_u[FIXED_BLOCKS * 16u], up_dst_s[FIXED_BLOCKS * 16u], up_dst_v[FIXED_BLOCKS * 16u];
static uint8_t up_src[FIXED_BLOCKS * 16u], up_out_s[FIXED_BLOCKS * 16u], up_out_v[FIXED_BLOCKS * 16u];
static uint8_t rgb_px[PIX_BLOCKS * 48u], rgb_planes[PIX_BLOCKS * 48u], rgb_fwd_s[PIX_BLOCKS * 48u], rgb_fwd_v[PIX_BLOCKS * 48u], rgb_inv_s[PIX_BLOCKS * 48u], rgb_inv_v[PIX_BLOCKS * 48u];
static uint8_t rgba_px[PIX_BLOCKS * 64u], rgba_planes[PIX_BLOCKS * 64u], rgba_fwd_s[PIX_BLOCKS * 64u], rgba_fwd_v[PIX_BLOCKS * 64u], rgba_inv_s[PIX_BLOCKS * 64u], rgba_inv_v[PIX_BLOCKS * 64u];
static volatile unsigned long long sink = 0;

static uint64_t rng_s = 0xD1B54A32D192ED03ull;
static uint64_t rng_next(void) { uint64_t x = rng_s; x ^= x >> 12; x ^= x << 25; x ^= x >> 27; rng_s = x; return x * 2685821657736338717ull; }
static void fill_rand(uint8_t *p, size_t n) { size_t i; for (i = 0; i < n; i++) p[i] = (uint8_t)(rng_next() >> 24); }
static double now_ns(void) { struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return (double)ts.tv_sec * 1e9 + (double)ts.tv_nsec; }
static void print_affinity(void) {
    cpu_set_t set; int c, n = 0;
    CPU_ZERO(&set);
    if (sched_getaffinity(0, sizeof set, &set) != 0) { perror("sched_getaffinity"); return; }
    printf("affinity:");
    for (c = 0; c < CPU_SETSIZE; c++) if (CPU_ISSET(c, &set)) { printf(" %d", c); n++; }
    printf(" (count=%d, running_cpu=%d)\n", n, sched_getcpu());
}

typedef void (*FnPrev)(uint8_t *, const uint8_t *, unsigned, size_t);
typedef void (*FnAux)(uint8_t *, const uint8_t *, const uint8_t *, size_t);
typedef void (*Fn2)(uint8_t *, const uint8_t *, size_t);

typedef struct { double ns, cyc; int reps; unsigned long long chk; } Meas;

static Meas measure_prev(FnPrev fn, uint8_t *dst, const uint8_t *src, unsigned prev, size_t nblocks) {
    int warm, r; Meas m;
    double t0 = now_ns();
    fn(dst, src, prev, nblocks);
    { double dt = now_ns() - t0; int reps = (int)(2.0e7 / (dt > 1.0 ? dt : 1.0));
      if (reps < 1) reps = 1;
      if (reps > (int)MAX_REPS) reps = (int)MAX_REPS;
      m.reps = reps; }
    for (warm = 0; warm < 2; warm++) fn(dst, src, prev, nblocks);
    { double best_ns = 0; double best_cyc = 0; (void)r;
      for (r = 0; r < ROUNDS; r++) {
        int k; double t1 = now_ns(); unsigned long long c1 = __rdtsc();
        for (k = 0; k < m.reps; k++) fn(dst, src, prev, nblocks);
        { double dt = now_ns() - t1; unsigned long long dc = __rdtsc() - c1; double nsb = dt / ((double)nblocks * m.reps), cycb = (double)dc / ((double)nblocks * m.reps);
          if (r == 0 || nsb < best_ns) { best_ns = nsb; best_cyc = cycb; } }
      }
      m.ns = best_ns; m.cyc = best_cyc; }
    { unsigned long long s2 = 0; size_t i; for (i = 0; i < nblocks * 16u; i += 97u) s2 = s2 * 131u + dst[i]; m.chk = s2; sink ^= s2; }
    return m;
}

static Meas measure_aux(FnAux fn, uint8_t *dst, const uint8_t *src, const uint8_t *aux, size_t nblocks) {
    int warm, r; Meas m;
    double t0 = now_ns();
    fn(dst, src, aux, nblocks);
    { double dt = now_ns() - t0; int reps = (int)(2.0e7 / (dt > 1.0 ? dt : 1.0));
      if (reps < 1) reps = 1;
      if (reps > (int)MAX_REPS) reps = (int)MAX_REPS;
      m.reps = reps; }
    for (warm = 0; warm < 2; warm++) fn(dst, src, aux, nblocks);
    { double best_ns = 0, best_cyc = 0;
      for (r = 0; r < ROUNDS; r++) {
        int k; double t1 = now_ns(); unsigned long long c1 = __rdtsc();
        for (k = 0; k < m.reps; k++) fn(dst, src, aux, nblocks);
        { double dt = now_ns() - t1; unsigned long long dc = __rdtsc() - c1; double nsb = dt / ((double)nblocks * m.reps), cycb = (double)dc / ((double)nblocks * m.reps);
          if (r == 0 || nsb < best_ns) { best_ns = nsb; best_cyc = cycb; } }
      }
      m.ns = best_ns; m.cyc = best_cyc; }
    { unsigned long long s2 = 0; size_t i; for (i = 0; i < nblocks * 16u; i += 97u) s2 = s2 * 131u + dst[i]; m.chk = s2; sink ^= s2; }
    return m;
}

static Meas measure_pix(Fn2 fn, uint8_t *dst, const uint8_t *src, size_t nblocks, size_t stride) {
    int warm, r; Meas m;
    double t0 = now_ns();
    fn(dst, src, nblocks);
    { double dt = now_ns() - t0; int reps = (int)(2.0e7 / (dt > 1.0 ? dt : 1.0));
      if (reps < 1) reps = 1;
      if (reps > (int)MAX_REPS) reps = (int)MAX_REPS;
      m.reps = reps; }
    for (warm = 0; warm < 2; warm++) fn(dst, src, nblocks);
    { double best_ns = 0, best_cyc = 0;
      for (r = 0; r < ROUNDS; r++) {
        int k; double t1 = now_ns(); unsigned long long c1 = __rdtsc();
        for (k = 0; k < m.reps; k++) fn(dst, src, nblocks);
        { double dt = now_ns() - t1; unsigned long long dc = __rdtsc() - c1; double nsb = dt / ((double)nblocks * m.reps), cycb = (double)dc / ((double)nblocks * m.reps);
          if (r == 0 || nsb < best_ns) { best_ns = nsb; best_cyc = cycb; } }
      }
      m.ns = best_ns; m.cyc = best_cyc; }
    { unsigned long long s2 = 0; size_t i; for (i = 0; i < nblocks * stride; i += 97u) s2 = s2 * 131u + dst[i]; m.chk = s2; sink ^= s2; }
    return m;
}

static int verify_enc_fixed(const uint8_t *a, const uint8_t *b, size_t nblocks) {
    size_t i;
    for (i = 0; i < nblocks; i++) { unsigned w = (unsigned)(i & 7u) + 1u; if (memcmp(a + 16u * i, b + 16u * i, 2u * w) != 0) return 0; }
    return 1;
}
static int verify_buf(const uint8_t *a, const uint8_t *b, size_t n) { return memcmp(a, b, n) == 0; }

static void row_prev(const char *name, Meas ms, Meas mv, double bytes_per_block) {
    printf("BENCH %-14s scalar_cyc=%8.2f simd_cyc=%8.2f ratio_cyc=%6.3f scalar_ns=%7.3f simd_ns=%7.3f ratio_wall=%6.3f scalar_MBps=%8.1f simd_MBps=%8.1f\n",
           name, ms.cyc, mv.cyc, ms.cyc / mv.cyc, ms.ns, mv.ns, ms.ns / mv.ns, bytes_per_block / ms.ns * 1e3, bytes_per_block / mv.ns * 1e3);
}

int main(void) {
    size_t i; int fail = 0;
    Meas ms, mv;
    printf("QN AVX2 kernel benchmark (SHORT SCREENING, NON-FINAL) blocks: fixed=%u pix=%u rounds=%d\n", FIXED_BLOCKS, PIX_BLOCKS, ROUNDS);
    print_affinity();
    fill_rand(fix_in, sizeof fix_in); fill_rand(up_u, sizeof up_u); fill_rand(rgb_px, sizeof rgb_px); fill_rand(rgba_px, sizeof rgba_px);
    for (i = 0; i < FIXED_BLOCKS; i++) {
        unsigned w = (unsigned)(i & 7u) + 1u; uint8_t d[16]; unsigned j, prev = 0x5Au;
        for (j = 0; j < 16u; j++) d[j] = (uint8_t)(fix_in[16u * i + j] - (j == 0u ? prev : fix_in[16u * i + j - 1u]));
        qn_fixed_pack_scalar(fix_src + 16u * i, d, 16, w);
        for (j = 0; j < 16u; j++) d[j] = (uint8_t)(fix_in[16u * i + j] - up_u[16u * i + j]);
        qn_fixed_pack_scalar(up_src + 16u * i, d, 16, w);
    }
    /* rgb/rgba planes from scalar forward */
    for (i = 0; i < PIX_BLOCKS; i++) {
        qn_rgb_forward_scalar(rgb_planes + 48u * i, rgb_planes + 48u * i + 16u, rgb_planes + 48u * i + 32u, rgb_px + 48u * i);
        qn_rgba_forward_scalar(rgba_planes + 64u * i, rgba_planes + 64u * i + 16u, rgba_planes + 64u * i + 32u, rgba_planes + 64u * i + 48u, rgba_px + 64u * i);
    }
    /* --- correctness cross-check of the benchmark harness --- */
    qn_bench_enc_fixed_scalar(fix_dst_s, fix_in, 0x5Au, FIXED_BLOCKS); qn_bench_enc_fixed_avx2(fix_dst_v, fix_in, 0x5Au, FIXED_BLOCKS);
    if (!verify_enc_fixed(fix_dst_s, fix_dst_v, FIXED_BLOCKS)) { printf("VERIFY enc_fixed FAIL\n"); fail = 1; }
    qn_bench_enc_up_scalar(up_dst_s, fix_in, up_u, FIXED_BLOCKS); qn_bench_enc_up_avx2(up_dst_v, fix_in, up_u, FIXED_BLOCKS);
    if (!verify_enc_fixed(up_dst_s, up_dst_v, FIXED_BLOCKS)) { printf("VERIFY enc_up FAIL\n"); fail = 1; }
    qn_bench_dec_fixed_scalar(fix_out_s, fix_src, 0x5Au, FIXED_BLOCKS); qn_bench_dec_fixed_avx2(fix_out_v, fix_src, 0x5Au, FIXED_BLOCKS);
    if (!verify_buf(fix_out_s, fix_out_v, sizeof fix_out_s)) { printf("VERIFY dec_fixed FAIL\n"); fail = 1; }
    qn_bench_dec_up_scalar(up_out_s, up_src, up_u, FIXED_BLOCKS); qn_bench_dec_up_avx2(up_out_v, up_src, up_u, FIXED_BLOCKS);
    if (!verify_buf(up_out_s, up_out_v, sizeof up_out_s)) { printf("VERIFY dec_up FAIL\n"); fail = 1; }
    qn_bench_rgb_fwd_scalar(rgb_fwd_s, rgb_px, PIX_BLOCKS); qn_bench_rgb_fwd_avx2(rgb_fwd_v, rgb_px, PIX_BLOCKS);
    if (!verify_buf(rgb_fwd_s, rgb_fwd_v, sizeof rgb_fwd_s) || memcmp(rgb_fwd_s, rgb_planes, sizeof rgb_planes) != 0) { printf("VERIFY rgb_fwd FAIL\n"); fail = 1; }
    qn_bench_rgb_inv_scalar(rgb_inv_s, rgb_planes, PIX_BLOCKS); qn_bench_rgb_inv_avx2(rgb_inv_v, rgb_planes, PIX_BLOCKS);
    if (!verify_buf(rgb_inv_s, rgb_inv_v, sizeof rgb_inv_s) || memcmp(rgb_inv_s, rgb_px, sizeof rgb_px) != 0) { printf("VERIFY rgb_inv FAIL\n"); fail = 1; }
    qn_bench_rgba_fwd_scalar(rgba_fwd_s, rgba_px, PIX_BLOCKS); qn_bench_rgba_fwd_avx2(rgba_fwd_v, rgba_px, PIX_BLOCKS);
    if (!verify_buf(rgba_fwd_s, rgba_fwd_v, sizeof rgba_fwd_s) || memcmp(rgba_fwd_s, rgba_planes, sizeof rgba_planes) != 0) { printf("VERIFY rgba_fwd FAIL\n"); fail = 1; }
    qn_bench_rgba_inv_scalar(rgba_inv_s, rgba_planes, PIX_BLOCKS); qn_bench_rgba_inv_avx2(rgba_inv_v, rgba_planes, PIX_BLOCKS);
    if (!verify_buf(rgba_inv_s, rgba_inv_v, sizeof rgba_inv_s) || memcmp(rgba_inv_s, rgba_px, sizeof rgba_px) != 0) { printf("VERIFY rgba_inv FAIL\n"); fail = 1; }
    printf("VERIFY_ALL=%s\n", fail ? "FAIL" : "PASS");
    if (fail) return 1;
    /* --- timing pairs --- */
    ms = measure_prev(qn_bench_enc_fixed_scalar, fix_dst_s, fix_in, 0x5Au, FIXED_BLOCKS);
    mv = measure_prev(qn_bench_enc_fixed_avx2, fix_dst_v, fix_in, 0x5Au, FIXED_BLOCKS);
    row_prev("enc_fixed", ms, mv, 16.0);
    ms = measure_prev(qn_bench_dec_fixed_scalar, fix_out_s, fix_src, 0x5Au, FIXED_BLOCKS);
    mv = measure_prev(qn_bench_dec_fixed_avx2, fix_out_v, fix_src, 0x5Au, FIXED_BLOCKS);
    row_prev("dec_fixed", ms, mv, 16.0);
    ms = measure_aux(qn_bench_enc_up_scalar, up_dst_s, fix_in, up_u, FIXED_BLOCKS);
    mv = measure_aux(qn_bench_enc_up_avx2, up_dst_v, fix_in, up_u, FIXED_BLOCKS);
    row_prev("enc_up", ms, mv, 16.0);
    ms = measure_aux(qn_bench_dec_up_scalar, up_out_s, up_src, up_u, FIXED_BLOCKS);
    mv = measure_aux(qn_bench_dec_up_avx2, up_out_v, up_src, up_u, FIXED_BLOCKS);
    row_prev("dec_up", ms, mv, 16.0);
    ms = measure_pix(qn_bench_rgb_fwd_scalar, rgb_fwd_s, rgb_px, PIX_BLOCKS, 48u);
    mv = measure_pix(qn_bench_rgb_fwd_avx2, rgb_fwd_v, rgb_px, PIX_BLOCKS, 48u);
    row_prev("rgb_fwd", ms, mv, 48.0);
    ms = measure_pix(qn_bench_rgb_inv_scalar, rgb_inv_s, rgb_planes, PIX_BLOCKS, 48u);
    mv = measure_pix(qn_bench_rgb_inv_avx2, rgb_inv_v, rgb_planes, PIX_BLOCKS, 48u);
    row_prev("rgb_inv", ms, mv, 48.0);
    ms = measure_pix(qn_bench_rgba_fwd_scalar, rgba_fwd_s, rgba_px, PIX_BLOCKS, 64u);
    mv = measure_pix(qn_bench_rgba_fwd_avx2, rgba_fwd_v, rgba_px, PIX_BLOCKS, 64u);
    row_prev("rgba_fwd", ms, mv, 64.0);
    ms = measure_pix(qn_bench_rgba_inv_scalar, rgba_inv_s, rgba_planes, PIX_BLOCKS, 64u);
    mv = measure_pix(qn_bench_rgba_inv_avx2, rgba_inv_v, rgba_planes, PIX_BLOCKS, 64u);
    row_prev("rgba_inv", ms, mv, 64.0);
    printf("sink=%llu\n", (unsigned long long)sink);
    printf("NOTE: SHORT SCREENING (NON-FINAL); single-thread pinned CPU; best-of-%d rounds after 2 warmups.\n", ROUNDS);
    return 0;
}
