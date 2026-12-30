/* Non-final short-screen throughput for c99ref21 420/422 public API + LZ4 Fast raw-block reference.
 * Usage: bench_yuv MANIFEST FLAG OUT_JSON [samples=3] [target_ms=80] [warmup_ms=20] [cpu=9]
 * FLAG is the QNC4 flags byte: 0x01 I420, 0x15 YUVA420P, 0x41 I422, 0x55 YUVA422P. */
#define _GNU_SOURCE
#define QOI_NEXT_IMPLEMENTATION
#include "qoi_yuv.h"
#include <lz4.h>
#include <errno.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef struct {
    unsigned char *raw, *stream;
    size_t raw_n, stream_n;
    uint32_t w, h;
} Item;

static uint64_t now_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC_RAW, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}
static unsigned char *read_file(const char *path, size_t *out_n) {
    FILE *f = fopen(path, "rb");
    long sz;
    unsigned char *p;
    if (!f) { fprintf(stderr, "cannot open %s: %s\n", path, strerror(errno)); return 0; }
    if (fseek(f, 0, SEEK_END) != 0 || (sz = ftell(f)) < 0 || fseek(f, 0, SEEK_SET) != 0) { fclose(f); return 0; }
    p = (unsigned char *)malloc((size_t)sz ? (size_t)sz : 1u);
    if (!p) { fclose(f); return 0; }
    if (fread(p, 1, (size_t)sz, f) != (size_t)sz) { free(p); fclose(f); return 0; }
    fclose(f);
    *out_n = (size_t)sz;
    return p;
}
static uint32_t fmt_of_flag(unsigned fl) {
    if (fl == 0x01u) return QOI_NEXT_I420;
    if (fl == 0x15u) return QOI_NEXT_YUVA420P;
    if (fl == 0x41u) return QOI_NEXT_I422;
    return QOI_NEXT_YUVA422P;
}
static double median3(const double *v, int n) {
    double a[16];
    int i, j;
    for (i = 0; i < n; i++) a[i] = v[i];
    for (i = 1; i < n; i++) {
        double x = a[i];
        for (j = i - 1; j >= 0 && a[j] > x; j--) a[j + 1] = a[j];
        a[j + 1] = x;
    }
    return n % 2 ? a[n / 2] : 0.5 * (a[n / 2 - 1] + a[n / 2]);
}
int main(int argc, char **argv) {
    const char *manifest, *out_path;
    unsigned flag;
    int samples = argc > 4 ? atoi(argv[4]) : 3;
    int target_ms = argc > 5 ? atoi(argv[5]) : 80;
    int warmup_ms = argc > 6 ? atoi(argv[6]) : 20;
    int cpu = argc > 7 ? atoi(argv[7]) : 9;
    uint32_t fmt;
    FILE *f, *out;
    char line[8192];
    Item *items = 0;
    size_t n_items = 0, cap = 0, total_raw = 0, total_stream = 0, total_lz4 = 0;
    uint64_t target_ns, warm_ns;
    double qenc[16], qdec[16], lenc[16], ldec[16];
    char la1[128] = "?", la2[128] = "?";
    int s, i;
    if (argc < 4) { fprintf(stderr, "usage: bench_yuv MANIFEST FLAG OUT_JSON [samples] [target_ms] [warmup_ms] [cpu]\n"); return 2; }
    manifest = argv[1];
    flag = (unsigned)strtoul(argv[2], 0, 0);
    out_path = argv[3];
    fmt = fmt_of_flag(flag);
    if (samples < 1 || samples > 16) samples = 3;
    {
        cpu_set_t set;
        CPU_ZERO(&set);
        CPU_SET(cpu, &set);
        if (sched_setaffinity(0, sizeof set, &set) != 0) {
            fprintf(stderr, "sched_setaffinity %d failed: %s\n", cpu, strerror(errno));
            return 3;
        }
    }
    { FILE *lf = fopen("/proc/loadavg", "rb"); if (lf) { if (!fgets(la1, sizeof la1, lf)) la1[0] = 0; fclose(lf); } }
    { size_t l = strlen(la1); while (l && (la1[l - 1] == '\n' || la1[l - 1] == '\r')) la1[--l] = 0; }
    f = fopen(manifest, "rb");
    if (!f) { fprintf(stderr, "cannot open manifest %s\n", manifest); return 2; }
    {
        int hdr = 1;
        while (fgets(line, sizeof line, f)) {
            char *c[12];
            int nc = 0;
            char *q = line;
            size_t len = strlen(line);
            while (len && (line[len - 1] == '\n' || line[len - 1] == '\r')) line[--len] = 0;
            if (!len) continue;
            if (hdr) { hdr = 0; continue; }
            c[nc++] = q;
            while (*q && nc < 12) { if (*q == '\t') { *q = 0; c[nc++] = q + 1; } q++; }
            if (nc < 8) continue;
            if (n_items == cap) {
                cap = cap ? cap * 2u : 64u;
                items = (Item *)realloc(items, cap * sizeof(Item));
                if (!items) return 4;
            }
            memset(&items[n_items], 0, sizeof(Item));
            items[n_items].w = (uint32_t)strtoul(c[4], 0, 10);
            items[n_items].h = (uint32_t)strtoul(c[5], 0, 10);
            items[n_items].raw = read_file(c[6], &items[n_items].raw_n);
            if (!items[n_items].raw) { fprintf(stderr, "raw load failed %s\n", c[0]); return 4; }
            if ((size_t)strtoull(c[7], 0, 10) != items[n_items].raw_n) { fprintf(stderr, "raw size mismatch %s\n", c[0]); return 4; }
            total_raw += items[n_items].raw_n;
            n_items++;
        }
    }
    fclose(f);
    if (!n_items) { fprintf(stderr, "empty manifest\n"); return 4; }
    /* verify once and keep streams for decode timing */
    for (i = 0; i < (int)n_items; i++) {
        qoi_next_desc d;
        unsigned char *s = 0, *dec = 0;
        size_t sn = 0;
        qoi_next_desc dd;
        int r;
        memset(&d, 0, sizeof d);
        d.width = items[i].w;
        d.height = items[i].h;
        d.format = fmt;
        r = qoi_next_encode(items[i].raw, &d, &s, &sn);
        if (r != QOI_NEXT_OK || !s) { fprintf(stderr, "encode verify failed %d r=%d\n", i, r); return 5; }
        r = qoi_next_decode(s, sn, &dd, QOI_NEXT_KEEP, (void **)&dec);
        if (r != QOI_NEXT_OK || dd.format != fmt || !dec || memcmp(dec, items[i].raw, items[i].raw_n) != 0) {
            fprintf(stderr, "roundtrip verify failed %d r=%d\n", i, r);
            return 5;
        }
        free(dec);
        items[i].stream = s;
        items[i].stream_n = sn;
        total_stream += sn;
    }
    target_ns = (uint64_t)target_ms * 1000000ull;
    warm_ns = (uint64_t)warmup_ms * 1000000ull;
    for (s = -1; s < samples; s++) {
        uint64_t t0, t1, bytes = 0;
        t0 = now_ns();
        while (now_ns() - t0 < (s < 0 ? warm_ns : target_ns)) {
            uint64_t p0 = now_ns();
            for (i = 0; i < (int)n_items; i++) {
                qoi_next_desc d;
                unsigned char *o = 0;
                size_t on = 0;
                memset(&d, 0, sizeof d);
                d.width = items[i].w; d.height = items[i].h; d.format = fmt;
                if (qoi_next_encode(items[i].raw, &d, &o, &on) != QOI_NEXT_OK) return 5;
                free(o);
            }
            (void)p0;
            bytes += total_raw;
        }
        t1 = now_ns();
        if (s >= 0) qenc[s] = (double)bytes * 1000.0 / (double)(t1 - t0);
    }
    for (s = -1; s < samples; s++) {
        uint64_t t0, t1, bytes = 0;
        t0 = now_ns();
        while (now_ns() - t0 < (s < 0 ? warm_ns : target_ns)) {
            for (i = 0; i < (int)n_items; i++) {
                qoi_next_desc d;
                unsigned char *o = 0;
                if (qoi_next_decode(items[i].stream, items[i].stream_n, &d, QOI_NEXT_KEEP, (void **)&o) != QOI_NEXT_OK) return 5;
                free(o);
            }
            bytes += total_raw;
        }
        t1 = now_ns();
        if (s >= 0) qdec[s] = (double)bytes * 1000.0 / (double)(t1 - t0);
    }
    /* warmup for LZ4 phase (our timed loops already ran; free streams to lower peak memory) */
    for (i = 0; i < (int)n_items; i++) { free(items[i].stream); items[i].stream = 0; }
    for (s = -1; s < samples; s++) {
        uint64_t t0, t1, bytes = 0;
        t0 = now_ns();
        while (now_ns() - t0 < (s < 0 ? warm_ns : target_ns)) {
            for (i = 0; i < (int)n_items; i++) {
                int bound = LZ4_compressBound((int)items[i].raw_n);
                unsigned char *o = (unsigned char *)malloc((size_t)bound);
                int n;
                if (!o) return 6;
                n = LZ4_compress_fast((const char *)items[i].raw, (char *)o, (int)items[i].raw_n, bound, 1);
                if (n <= 0) return 6;
                free(o);
            }
            bytes += total_raw;
        }
        t1 = now_ns();
        if (s >= 0) lenc[s] = (double)bytes * 1000.0 / (double)(t1 - t0);
    }
    for (i = 0; i < (int)n_items; i++) {
        int bound = LZ4_compressBound((int)items[i].raw_n);
        unsigned char *o = (unsigned char *)malloc((size_t)bound);
        int n;
        if (!o) return 6;
        n = LZ4_compress_fast((const char *)items[i].raw, (char *)o, (int)items[i].raw_n, bound, 1);
        if (n <= 0) return 6;
        items[i].stream = o;
        items[i].stream_n = (size_t)n;
        total_lz4 += (size_t)n;
    }
    {
        unsigned char *tmp = (unsigned char *)malloc((size_t)items[0].raw_n ? (size_t)items[0].raw_n : 1u);
        for (i = 0; i < (int)n_items; i++) {
            if (!tmp || items[i].raw_n > items[0].raw_n) {
                free(tmp);
                tmp = (unsigned char *)malloc(items[i].raw_n ? items[i].raw_n : 1u);
            }
            if (!tmp || LZ4_decompress_safe((const char *)items[i].stream, (char *)tmp, (int)items[i].stream_n,
                (int)items[i].raw_n) != (int)items[i].raw_n || memcmp(tmp, items[i].raw, items[i].raw_n) != 0) {
                fprintf(stderr, "lz4 verify failed %d\n", i);
                return 6;
            }
        }
        free(tmp);
    }
    for (s = -1; s < samples; s++) {
        uint64_t t0, t1, bytes = 0;
        t0 = now_ns();
        while (now_ns() - t0 < (s < 0 ? warm_ns : target_ns)) {
            for (i = 0; i < (int)n_items; i++) {
                unsigned char *o = (unsigned char *)malloc(items[i].raw_n ? items[i].raw_n : 1u);
                int n;
                if (!o) return 6;
                n = LZ4_decompress_safe((const char *)items[i].stream, (char *)o, (int)items[i].stream_n, (int)items[i].raw_n);
                if (n != (int)items[i].raw_n) return 6;
                free(o);
            }
            bytes += total_raw;
        }
        t1 = now_ns();
        if (s >= 0) ldec[s] = (double)bytes * 1000.0 / (double)(t1 - t0);
    }
    { FILE *lf = fopen("/proc/loadavg", "rb"); if (lf) { if (!fgets(la2, sizeof la2, lf)) la2[0] = 0; fclose(lf); } }
    { size_t l = strlen(la2); while (l && (la2[l - 1] == '\n' || la2[l - 1] == '\r')) la2[--l] = 0; }
    out = fopen(out_path, "wb");
    if (!out) { fprintf(stderr, "cannot write %s\n", out_path); return 7; }
    {
        const char *name = flag == 0x01u ? "i420" : flag == 0x15u ? "yuva420p" : flag == 0x41u ? "i422" : "yuva422p";
        fprintf(out, "{\n  \"manifest\": \"%s\",\n  \"format\": \"%s\",\n  \"flag\": %u,\n", manifest, name, flag);
        fprintf(out, "  \"items\": %zu,\n  \"raw_bytes\": %zu,\n  \"stream_bytes\": %zu,\n  \"lz4_stream_bytes\": %zu,\n", n_items, total_raw, total_stream, total_lz4);
        fprintf(out, "  \"cpu\": %d,\n  \"samples\": %d,\n  \"target_ms\": %d,\n  \"warmup_ms\": %d,\n", cpu, samples, target_ms, warmup_ms);
        fprintf(out, "  \"loadavg_before\": \"%s\",\n  \"loadavg_after\": \"%s\",\n", la1, la2);
        fprintf(out, "  \"codec\": {\"encode_mbps\": [");
        for (s = 0; s < samples; s++) fprintf(out, "%s%.3f", s ? ", " : "", qenc[s]);
        fprintf(out, "], \"decode_mbps\": [");
        for (s = 0; s < samples; s++) fprintf(out, "%s%.3f", s ? ", " : "", qdec[s]);
        fprintf(out, "]},\n  \"lz4_fast\": {\"encode_mbps\": [");
        for (s = 0; s < samples; s++) fprintf(out, "%s%.3f", s ? ", " : "", lenc[s]);
        fprintf(out, "], \"decode_mbps\": [");
        for (s = 0; s < samples; s++) fprintf(out, "%s%.3f", s ? ", " : "", ldec[s]);
        fprintf(out, "]},\n");
        fprintf(out, "  \"note\": \"SHORT SCREENING NOT FINAL; public API; raw-byte MB/s\",\n");
        fprintf(out, "  \"medians\": {\"codec_encode\": %.3f, \"codec_decode\": %.3f, \"lz4_encode\": %.3f, \"lz4_decode\": %.3f}\n}\n",
            median3(qenc, samples), median3(qdec, samples), median3(lenc, samples), median3(ldec, samples));
    }
    fclose(out);
    printf("BENCH %s items=%zu raw=%zu qenc=%.2f qdec=%.2f lenc=%.2f ldec=%.2f loadavg=%s\n",
        manifest, n_items, total_raw, median3(qenc, samples), median3(qdec, samples), median3(lenc, samples),
        median3(ldec, samples), la2);
    return 0;
}
