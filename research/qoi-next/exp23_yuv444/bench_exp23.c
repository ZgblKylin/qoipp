/* bench_exp23.c - NON-FINAL short-screening throughput for exp23 4:4:4 vs frozen QP I444/YUVA444P
 * and LZ4 fast (raw block). CPU-pinned, 3x target_ms windows over a fixed item subset.
 * exp23 and QP encode are core whole-image calls into caller buffers; exp23 stream bytes are
 * headerless (14 B container header added for bpp); QP stream includes its 12 B header. */
#define _GNU_SOURCE
#define QOI_NEXT_IMPLEMENTATION
#include "qoi_yuv444_exp.h"
#define QOI_UNIFIED_IMPLEMENTATION
#include "qoi_unified.h"
#include <lz4.h>
#include <errno.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/syscall.h>
#include <linux/perf_event.h>

#define NCFG 8
static const char *cfg_name[NCFG] = { "exp32_i444", "exp32_yuva444p", "exp16_i444", "exp16_yuva444p",
    "qp_i444", "qp_yuva444p", "lz4_i444", "lz4_yuva444p" };
static volatile uint64_t sink;
typedef struct {
    uint32_t w, h; size_t px, raw_n;
    unsigned char *raw;
    unsigned char *stream[NCFG]; size_t stream_n[NCFG];
} Item;
static uint64_t now_ns(void) { struct timespec ts; clock_gettime(CLOCK_MONOTONIC_RAW, &ts); return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec; }
static uint64_t rdtsc(void) {
#if defined(__x86_64__) || defined(__i386__)
    unsigned a, d; __asm__ __volatile__("rdtsc" : "=a"(a), "=d"(d)); return ((uint64_t)d << 32) | a;
#else
    return now_ns();
#endif
}
static unsigned char clamp8(int v) { if (v < 0) return 0u; if (v > 255) return 255u; return (unsigned char)v; }
static unsigned char *read_file(const char *path, size_t *out_n) {
    FILE *f = fopen(path, "rb"); long sz; unsigned char *p;
    if (!f) return 0;
    if (fseek(f, 0, SEEK_END) != 0 || (sz = ftell(f)) < 0 || fseek(f, 0, SEEK_SET) != 0) { fclose(f); return 0; }
    p = (unsigned char *)malloc((size_t)sz ? (size_t)sz : 1u);
    if (!p) { fclose(f); return 0; }
    if (fread(p, 1, (size_t)sz, f) != (size_t)sz) { free(p); fclose(f); return 0; }
    fclose(f); *out_n = (size_t)sz; return p;
}
static int split_fields(char *line, char **c, int maxc) {
    int nc = 0; char *q = line; c[nc++] = q;
    while (*q && nc < maxc) { if (*q == ',') { *q = 0; c[nc++] = q + 1; } q++; }
    return nc;
}
static int perf_open(uint64_t config) {
    struct perf_event_attr pe; long fd;
    memset(&pe, 0, sizeof pe);
    pe.type = PERF_TYPE_HARDWARE; pe.size = sizeof pe; pe.config = config;
    pe.disabled = 1; pe.exclude_kernel = 1; pe.exclude_hv = 1;
    fd = syscall(__NR_perf_event_open, &pe, 0, -1, -1, 0);
    return fd < 0 ? -1 : (int)fd;
}
static double median3(const double *v, int n) {
    double a[16]; int i, j;
    for (i = 0; i < n; i++) a[i] = v[i];
    for (i = 1; i < n; i++) { double x = a[i]; for (j = i - 1; j >= 0 && a[j] > x; j--) a[j + 1] = a[j]; a[j + 1] = x; }
    return n % 2 ? a[n / 2] : 0.5 * (a[n / 2 - 1] + a[n / 2]);
}
static int encode_item(int cfg, const Item *it, unsigned char *scratch, size_t cap, unsigned char *dec) {
    size_t sn; int r = 0;
    switch (cfg) {
    case 0: sn = qy_yuv_encode(it->raw, it->w, it->h, 0x81u, scratch);
        if (qy_yuv_decode(scratch, sn, it->w, it->h, 0x81u, dec) != 0 || memcmp(dec, it->raw, 3u * it->px) != 0) r = 1;
        break;
    case 1: sn = qy_yuv_encode(it->raw, it->w, it->h, 0x95u, scratch);
        if (qy_yuv_decode(scratch, sn, it->w, it->h, 0x95u, dec) != 0 || memcmp(dec, it->raw, 4u * it->px) != 0) r = 1;
        break;
    case 2: sn = qy_yuv_encode(it->raw, it->w, it->h, 0x89u, scratch);
        if (qy_yuv_decode(scratch, sn, it->w, it->h, 0x89u, dec) != 0 || memcmp(dec, it->raw, 3u * it->px) != 0) r = 1;
        break;
    case 3: sn = qy_yuv_encode(it->raw, it->w, it->h, 0x9Du, scratch);
        if (qy_yuv_decode(scratch, sn, it->w, it->h, 0x9Du, dec) != 0 || memcmp(dec, it->raw, 4u * it->px) != 0) r = 1;
        break;
    case 4: sn = qpu_encode_planar444(it->raw, it->raw + it->px, it->raw + 2u * it->px, 0, it->w, it->h, scratch, cap);
        if (!sn || qpu_decode_planar444(scratch, sn, dec, dec + it->px, dec + 2u * it->px, 0, it->w, it->h) != 3u * it->px
            || memcmp(dec, it->raw, 3u * it->px) != 0) r = 1;
        break;
    case 5: sn = qpu_encode_planar444(it->raw, it->raw + it->px, it->raw + 2u * it->px, it->raw + 3u * it->px, it->w, it->h, scratch, cap);
        if (!sn || qpu_decode_planar444(scratch, sn, dec, dec + it->px, dec + 2u * it->px, dec + 3u * it->px, it->w, it->h) != 4u * it->px
            || memcmp(dec, it->raw, 4u * it->px) != 0) r = 1;
        break;
    case 6: sn = (size_t)LZ4_compress_fast((const char *)it->raw, (char *)scratch, (int)(3u * it->px), (int)cap, 1);
        if (!sn || LZ4_decompress_safe((const char *)scratch, (char *)dec, (int)sn, (int)(3u * it->px)) != (int)(3u * it->px)
            || memcmp(dec, it->raw, 3u * it->px) != 0) r = 1;
        break;
    default: sn = (size_t)LZ4_compress_fast((const char *)it->raw, (char *)scratch, (int)(4u * it->px), (int)cap, 1);
        if (!sn || LZ4_decompress_safe((const char *)scratch, (char *)dec, (int)sn, (int)(4u * it->px)) != (int)(4u * it->px)
            || memcmp(dec, it->raw, 4u * it->px) != 0) r = 1;
        break;
    }
    return r;
}
typedef struct { double mbps[16], instr_b[16], cycles_b[16], mbps_med, instr_med, cycles_med; int hw_ok; } Side;
static int measure(int cfg, int decode, Item *items, size_t n, unsigned char *scratch, size_t cap, unsigned char *dec,
    int samples, int target_ms, int warmup_ms, Side *out) {
    int s, i, hw_ok; uint64_t target_ns = (uint64_t)target_ms * 1000000ull, warm_ns = (uint64_t)warmup_ms * 1000000ull;
    int fdi = perf_open(PERF_COUNT_HW_INSTRUCTIONS), fdc = perf_open(PERF_COUNT_HW_CPU_CYCLES);
    hw_ok = (fdi >= 0 && fdc >= 0);
    memset(out, 0, sizeof *out);
    for (s = -1; s < samples; s++) {
        uint64_t t0, t1, c0, c1, ci = 0, cc = 0, bytes = 0;
        int hw_this = hw_ok;
        if (hw_this) {
            if (ioctl(fdi, PERF_EVENT_IOC_RESET, 0) || ioctl(fdi, PERF_EVENT_IOC_ENABLE, 0)
                || ioctl(fdc, PERF_EVENT_IOC_RESET, 0) || ioctl(fdc, PERF_EVENT_IOC_ENABLE, 0)) hw_this = 0;
        }
        t0 = now_ns(); c0 = rdtsc();
        do {
            for (i = 0; i < (int)n; i++) {
                Item *it = &items[i];
                if (!decode) {
                    switch (cfg) {
                    case 0: sink += qy_yuv_encode(it->raw, it->w, it->h, 0x81u, scratch); break;
                    case 1: sink += qy_yuv_encode(it->raw, it->w, it->h, 0x95u, scratch); break;
                    case 2: sink += qy_yuv_encode(it->raw, it->w, it->h, 0x89u, scratch); break;
                    case 3: sink += qy_yuv_encode(it->raw, it->w, it->h, 0x9Du, scratch); break;
                    case 4: sink += qpu_encode_planar444(it->raw, it->raw + it->px, it->raw + 2u * it->px, 0, it->w, it->h, scratch, cap); break;
                    case 5: sink += qpu_encode_planar444(it->raw, it->raw + it->px, it->raw + 2u * it->px, it->raw + 3u * it->px, it->w, it->h, scratch, cap); break;
                    case 6: sink += (uint64_t)LZ4_compress_fast((const char *)it->raw, (char *)scratch, (int)(3u * it->px), (int)cap, 1); break;
                    default: sink += (uint64_t)LZ4_compress_fast((const char *)it->raw, (char *)scratch, (int)(4u * it->px), (int)cap, 1); break;
                    }
                } else {
                    switch (cfg) {
                    case 0: sink += qy_yuv_decode(it->stream[cfg], it->stream_n[cfg], it->w, it->h, 0x81u, dec); break;
                    case 1: sink += qy_yuv_decode(it->stream[cfg], it->stream_n[cfg], it->w, it->h, 0x95u, dec); break;
                    case 2: sink += qy_yuv_decode(it->stream[cfg], it->stream_n[cfg], it->w, it->h, 0x89u, dec); break;
                    case 3: sink += qy_yuv_decode(it->stream[cfg], it->stream_n[cfg], it->w, it->h, 0x9Du, dec); break;
                    case 4: sink += qpu_decode_planar444(it->stream[cfg], it->stream_n[cfg], dec, dec + it->px, dec + 2u * it->px, 0, it->w, it->h); break;
                    case 5: sink += qpu_decode_planar444(it->stream[cfg], it->stream_n[cfg], dec, dec + it->px, dec + 2u * it->px, dec + 3u * it->px, it->w, it->h); break;
                    case 6: sink += (uint64_t)LZ4_decompress_safe((const char *)it->stream[cfg], (char *)dec, (int)it->stream_n[cfg], (int)(3u * it->px)); break;
                    default: sink += (uint64_t)LZ4_decompress_safe((const char *)it->stream[cfg], (char *)dec, (int)it->stream_n[cfg], (int)(4u * it->px)); break;
                    }
                }
                bytes += it->raw_n;
            }
        } while (now_ns() - t0 < (s < 0 ? warm_ns : target_ns));
        t1 = now_ns(); c1 = rdtsc();
        if (hw_this) {
            if (ioctl(fdi, PERF_EVENT_IOC_DISABLE, 0) || ioctl(fdc, PERF_EVENT_IOC_DISABLE, 0)) hw_this = 0;
            if (hw_this) {
                if (read(fdi, &ci, sizeof ci) != (ssize_t)sizeof ci || read(fdc, &cc, sizeof cc) != (ssize_t)sizeof cc) hw_this = 0;
            }
            if (!hw_this) hw_ok = 0;
        }
        if (s >= 0) {
            out->mbps[s] = (double)bytes * 1000.0 / (double)(t1 - t0);
            out->instr_b[s] = hw_this ? (double)ci / (double)bytes : 0.0;
            out->cycles_b[s] = hw_this ? (double)cc / (double)bytes : (double)(c1 - c0) / (double)bytes;
        }
    }
    if (fdi >= 0) close(fdi);
    if (fdc >= 0) close(fdc);
    out->hw_ok = hw_ok;
    out->mbps_med = median3(out->mbps, samples);
    out->instr_med = median3(out->instr_b, samples);
    out->cycles_med = median3(out->cycles_b, samples);
    return 0;
}
int main(int argc, char **argv) {
    const char *manifest, *out_path;
    int samples = argc > 3 ? atoi(argv[3]) : 3;
    int target_ms = argc > 4 ? atoi(argv[4]) : 80;
    int warmup_ms = argc > 5 ? atoi(argv[5]) : 20;
    int cpu = argc > 6 ? atoi(argv[6]) : 9;
    FILE *f, *out; char line[16384]; int hdr = 1, n = 0, capn = 0, i, cfg, bad = 0;
    Item *items = 0; size_t nitems = 0, max_cap = 0, max_raw = 0, total_px = 0;
    char la1[128] = "?", la2[128] = "?";
    double ratio[8];
    if (argc < 3) { fprintf(stderr, "usage: bench_exp23 SUBSET_CSV OUT_JSON [samples] [target_ms] [warmup_ms] [cpu]\n"); return 2; }
    manifest = argv[1]; out_path = argv[2];
    { cpu_set_t set; CPU_ZERO(&set); CPU_SET(cpu, &set); if (sched_setaffinity(0, sizeof set, &set) != 0) { fprintf(stderr, "affinity %d: %s\n", cpu, strerror(errno)); return 3; } }
    { FILE *lf = fopen("/proc/loadavg", "rb"); if (lf) { if (!fgets(la1, sizeof la1, lf)) la1[0] = 0; fclose(lf); } }
    { size_t l = strlen(la1); while (l && (la1[l - 1] == '\n' || la1[l - 1] == '\r')) la1[--l] = 0; }
    f = fopen(manifest, "rb");
    if (!f) { fprintf(stderr, "cannot open %s\n", manifest); return 2; }
    while (fgets(line, sizeof line, f)) {
        char *c[20]; int nc; size_t len = strlen(line);
        while (len && (line[len - 1] == '\n' || line[len - 1] == '\r')) line[--len] = 0;
        if (!len) continue;
        nc = split_fields(line, c, 20);
        if (hdr) { hdr = 0; continue; }
        if (nc < 11 || strcmp(c[1], "raw") != 0) continue;
        if (strcmp(c[2], "rgb24") != 0 && strcmp(c[2], "rgba32") != 0) continue;
        if (n == capn) { capn = capn ? capn * 2 : 128; items = (Item *)realloc(items, (size_t)capn * sizeof(Item)); if (!items) return 4; }
        memset(&items[n], 0, sizeof(Item));
        items[n].w = (uint32_t)strtoul(c[5], 0, 10); items[n].h = (uint32_t)strtoul(c[6], 0, 10);
        { size_t px = (size_t)items[n].w * items[n].h, si = 0; int alpha = strcmp(c[2], "rgba32") == 0; char sp[8192];
          unsigned char *s;
          snprintf(sp, sizeof sp, "bin/data/%s", c[10]);
          s = read_file(sp, &si);
          if (!s || si != px * (alpha ? 4u : 3u)) { fprintf(stderr, "source load failed %s\n", c[0]); return 4; }
          items[n].px = px; items[n].raw_n = px * (alpha ? 4u : 3u);
          items[n].raw = (unsigned char *)malloc(4u * px);
          if (!items[n].raw) return 4;
          { size_t k; for (k = 0; k < px; k++) { const unsigned char *p = s + k * (alpha ? 4u : 3u); int R = p[0], G = p[1], B = p[2];
              items[n].raw[k] = clamp8(((66 * R + 129 * G + 25 * B + 128) >> 8) + 16);
              items[n].raw[px + k] = clamp8(((-38 * R - 74 * G + 112 * B + 128) >> 8) + 128);
              items[n].raw[2u * px + k] = clamp8(((112 * R - 94 * G - 18 * B + 128) >> 8) + 128);
              items[n].raw[3u * px + k] = alpha ? p[3] : 255u; } }
          free(s); total_px += px;
          if (4u * px + 64u > max_raw) max_raw = 4u * px + 64u;
          { size_t cap = 4u * px * 2u + 4096u; if (cap > max_cap) max_cap = cap; }
        }
        n++;
    }
    fclose(f);
    nitems = (size_t)n;
    if (!nitems) { fprintf(stderr, "empty subset\n"); return 4; }
    { unsigned char *scratch = (unsigned char *)malloc(max_cap), *dec = (unsigned char *)malloc(max_raw);
      uint64_t raw3 = 0, raw4 = 0, sums[8] = {0,0,0,0,0,0,0,0};
      Side enc[8], decc[8];
      if (!scratch || !dec) return 4;
      for (i = 0; i < (int)nitems; i++) { raw3 += 3u * items[i].px; raw4 += 4u * items[i].px; }
      for (i = 0; i < (int)nitems; i++) {
          for (cfg = 0; cfg < NCFG; cfg++) {
              size_t cap = 4u * items[i].px * 2u + 4096u, sn = 0; unsigned char *sb = 0;
              if (encode_item(cfg, &items[i], scratch, cap, dec)) { fprintf(stderr, "verify failed item %d cfg %d\n", i, cfg); bad++; }
              /* encode once more to get stream bytes (scratch now holds the stream) */
              switch (cfg) {
              case 0: sn = qy_yuv_encode(items[i].raw, items[i].w, items[i].h, 0x81u, scratch); break;
              case 1: sn = qy_yuv_encode(items[i].raw, items[i].w, items[i].h, 0x95u, scratch); break;
              case 2: sn = qy_yuv_encode(items[i].raw, items[i].w, items[i].h, 0x89u, scratch); break;
              case 3: sn = qy_yuv_encode(items[i].raw, items[i].w, items[i].h, 0x9Du, scratch); break;
              case 4: sn = qpu_encode_planar444(items[i].raw, items[i].raw + items[i].px, items[i].raw + 2u * items[i].px, 0, items[i].w, items[i].h, scratch, cap); break;
              case 5: sn = qpu_encode_planar444(items[i].raw, items[i].raw + items[i].px, items[i].raw + 2u * items[i].px, items[i].raw + 3u * items[i].px, items[i].w, items[i].h, scratch, cap); break;
              case 6: sn = (size_t)LZ4_compress_fast((const char *)items[i].raw, (char *)scratch, (int)(3u * items[i].px), (int)cap, 1); break;
              default: sn = (size_t)LZ4_compress_fast((const char *)items[i].raw, (char *)scratch, (int)(4u * items[i].px), (int)cap, 1); break;
              }
              if (!sn) { fprintf(stderr, "stream encode failed %d %d\n", i, cfg); return 5; }
              sb = (unsigned char *)malloc(sn); if (!sb) return 5;
              memcpy(sb, scratch, sn); items[i].stream[cfg] = sb; items[i].stream_n[cfg] = sn; sums[cfg] += sn;
          }
      }
      if (bad) return 5;
      for (cfg = 0; cfg < NCFG; cfg++) {
          measure(cfg, 0, items, nitems, scratch, max_cap, dec, samples, target_ms, warmup_ms, &enc[cfg]);
          measure(cfg, 1, items, nitems, scratch, max_cap, dec, samples, target_ms, warmup_ms, &decc[cfg]);
      }
      { FILE *lf = fopen("/proc/loadavg", "rb"); if (lf) { if (!fgets(la2, sizeof la2, lf)) la2[0] = 0; fclose(lf); } }
      { size_t l = strlen(la2); while (l && (la2[l - 1] == '\n' || la2[l - 1] == '\r')) la2[--l] = 0; }
      out = fopen(out_path, "wb");
      if (!out) { fprintf(stderr, "cannot write %s\n", out_path); return 7; }
      fprintf(out, "{\n  \"note\": \"SHORT SCREENING NOT FINAL; exp23/QP core whole-image calls; exp23 14B container header added only in bpp; QP stream includes 12B header; LZ4 raw block level1\",\n");
      fprintf(out, "  \"manifest\": \"%s\",\n  \"cpu\": %d,\n  \"samples\": %d,\n  \"target_ms\": %d,\n  \"warmup_ms\": %d,\n", manifest, cpu, samples, target_ms, warmup_ms);
      fprintf(out, "  \"loadavg_before\": \"%s\",\n  \"loadavg_after\": \"%s\",\n  \"items\": %zu,\n  \"pixels\": %llu,\n", la1, la2, nitems, (unsigned long long)total_px);
      fprintf(out, "  \"raw_bytes_i444\": %llu,\n  \"raw_bytes_yuva444p\": %llu,\n", (unsigned long long)raw3, (unsigned long long)raw4);
      fprintf(out, "  \"hw_ok\": %d,\n  \"configs\": {\n", enc[0].hw_ok && decc[0].hw_ok);
      for (cfg = 0; cfg < NCFG; cfg++) {
          double bpp;
          size_t lay_px = total_px;
          uint64_t sb = sums[cfg];
          int s;
          if (cfg == 0 || cfg == 2 || cfg == 4 || cfg == 6) { /* i444 */ }
          if (cfg < 4) sb += 14ull * nitems;
          bpp = 8.0 * (double)sb / (double)lay_px;
          fprintf(out, "    \"%s\": {\"stream_bytes\": %llu, \"bpp\": %.4f, \"encode\": {\"mbps\": [", cfg_name[cfg], (unsigned long long)sb, bpp);
          for (s = 0; s < samples; s++) fprintf(out, "%s%.3f", s ? ", " : "", enc[cfg].mbps[s]);
          fprintf(out, "], \"instr_b\": ["); for (s = 0; s < samples; s++) fprintf(out, "%s%.4f", s ? ", " : "", enc[cfg].instr_b[s]);
          fprintf(out, "], \"cycles_b\": ["); for (s = 0; s < samples; s++) fprintf(out, "%s%.4f", s ? ", " : "", enc[cfg].cycles_b[s]);
          fprintf(out, "], \"mbps_median\": %.3f, \"instr_b_median\": %.4f, \"cycles_b_median\": %.4f, \"hw_ok\": %d}, \"decode\": {\"mbps\": [", enc[cfg].mbps_med, enc[cfg].instr_med, enc[cfg].cycles_med, enc[cfg].hw_ok);
          for (s = 0; s < samples; s++) fprintf(out, "%s%.3f", s ? ", " : "", decc[cfg].mbps[s]);
          fprintf(out, "], \"instr_b\": ["); for (s = 0; s < samples; s++) fprintf(out, "%s%.4f", s ? ", " : "", decc[cfg].instr_b[s]);
          fprintf(out, "], \"cycles_b\": ["); for (s = 0; s < samples; s++) fprintf(out, "%s%.4f", s ? ", " : "", decc[cfg].cycles_b[s]);
          fprintf(out, "], \"mbps_median\": %.3f, \"instr_b_median\": %.4f, \"cycles_b_median\": %.4f, \"hw_ok\": %d}}", decc[cfg].mbps_med, decc[cfg].instr_med, decc[cfg].cycles_med, decc[cfg].hw_ok);
          fprintf(out, "%s\n", cfg == NCFG - 1 ? "" : ",");
      }
      fprintf(out, "  },\n}\n");
      printf("\nSCREENING (NON-FINAL) cpu=%d samples=%d target_ms=%d loadavg=%s -> %s hw_ok=%d\n", cpu, samples, target_ms, la1, la2, enc[0].hw_ok && decc[0].hw_ok);
      printf("%-16s %10s %9s %8s %8s | %9s %8s %8s\n", "config", "bpp", "enc MB/s", "instr/B", "cyc/B", "dec MB/s", "instr/B", "cyc/B");
      for (cfg = 0; cfg < NCFG; cfg++) {
          uint64_t sb = sums[cfg] + (cfg < 4 ? 14ull * nitems : 0ull);
          printf("%-16s %10.4f %9.2f %8.2f %8.2f | %9.2f %8.2f %8.2f\n", cfg_name[cfg], 8.0 * (double)sb / (double)total_px,
              enc[cfg].mbps_med, enc[cfg].instr_med, enc[cfg].cycles_med, decc[cfg].mbps_med, decc[cfg].instr_med, decc[cfg].cycles_med);
      }
      ratio[0] = enc[0].mbps_med / enc[4].mbps_med; ratio[1] = decc[0].mbps_med / decc[4].mbps_med;
      ratio[2] = enc[0].mbps_med / enc[2].mbps_med; ratio[3] = decc[0].mbps_med / decc[2].mbps_med;
      ratio[4] = enc[0].mbps_med / enc[6].mbps_med; ratio[5] = decc[0].mbps_med / decc[6].mbps_med;
      ratio[6] = enc[1].mbps_med / enc[5].mbps_med; ratio[7] = decc[1].mbps_med / decc[5].mbps_med;
      printf("RATIOS exp32_i444/qp_i444 enc=%.3f dec=%.3f | exp32_i444/exp16_i444 enc=%.3f dec=%.3f | exp32_i444/lz4 enc=%.3f dec=%.3f | exp32_yuva/qp_yuva enc=%.3f dec=%.3f\n",
          ratio[0], ratio[1], ratio[2], ratio[3], ratio[4], ratio[5], ratio[6], ratio[7]);
      printf("RESULT exp32_i444 vs qp_i444: enc_ge_1.0=%d dec_ge_1.25=%d; nogos_enc_lt_0.85=%d dec_lt_1.10=%d\n",
          enc[0].mbps_med >= enc[4].mbps_med, decc[0].mbps_med >= 1.25 * decc[4].mbps_med, enc[0].mbps_med < 0.85 * enc[4].mbps_med, decc[0].mbps_med < 1.10 * decc[4].mbps_med);
      fclose(out);
      for (i = 0; i < (int)nitems; i++) { for (cfg = 0; cfg < NCFG; cfg++) free(items[i].stream[cfg]); free(items[i].raw); } free(items); free(scratch); free(dec);
    }
    return 0;
}
