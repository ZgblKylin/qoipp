/* gate22 supplementary 422/420 interleaved timing harness (bench-only, no codec changes).
 * Usage: bench_gate422 MANIFEST_DIR OUT_CSV SAMPLES TARGET_MS WARMUP_MS SEED CPU
 * MANIFEST_DIR holds i420.tsv i422.tsv yuva420p.tsv yuva422p.tsv (fixed 102-item subset).
 * Public QNC4 API qoi_next_encode/decode (per-call allocation) + system liblz4 raw block accel=1.
 * Raw-byte MB/s; CLOCK_MONOTONIC_RAW; hw instructions/cycles via perf_event_open;
 * single-threaded, pinned CPU; all 16 layout x codec/LZ4 x encode/decode jobs randomly
 * interleaved per round (xorshift64* Fisher-Yates). */
#define _GNU_SOURCE
#define QOI_NEXT_IMPLEMENTATION
#include "qoi_yuv.h"
#include <lz4.h>
#include <errno.h>
#include <linux/perf_event.h>
#include <sched.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

#define G22_NLAYOUT 4
#define G22_NKIND 4
#define G22_NJOBS (G22_NLAYOUT * G22_NKIND)

typedef struct {
    uint32_t w, h;
    uint8_t *raw;
    size_t raw_n;
    uint8_t *stream;
    size_t stream_n;
    uint8_t *lz4;
    size_t lz4_n;
} G22Item;

typedef struct {
    const char *name;
    uint32_t fmt;
    G22Item *items;
    size_t n_items, cap;
    size_t raw_total, stream_total, lz4_total;
} G22Layout;

typedef struct { int fd_ins, fd_cyc, available; } G22Hw;
typedef struct { int li, kind; } G22Job;

static const char *kLayoutNames[G22_NLAYOUT] = {"i420", "i422", "yuva420p", "yuva422p"};
static const uint32_t kLayoutFmt[G22_NLAYOUT] = {QOI_NEXT_I420, QOI_NEXT_I422, QOI_NEXT_YUVA420P, QOI_NEXT_YUVA422P};

static int hw_open_one(uint32_t config) {
    struct perf_event_attr a;
    memset(&a, 0, sizeof a);
    a.type = PERF_TYPE_HARDWARE;
    a.size = (uint32_t)sizeof a;
    a.config = config;
    a.exclude_kernel = 1;
    a.exclude_hv = 1;
    return (int)syscall(__NR_perf_event_open, &a, 0, -1, -1, 0);
}
static void hw_init(G22Hw *h) {
    h->fd_ins = hw_open_one(PERF_COUNT_HW_INSTRUCTIONS);
    h->fd_cyc = hw_open_one(PERF_COUNT_HW_CPU_CYCLES);
    h->available = h->fd_ins >= 0 && h->fd_cyc >= 0;
    fprintf(stderr, "hw counters requested: instr_fd=%d cycles_fd=%d available=%d\n", h->fd_ins, h->fd_cyc, h->available);
}
static void hw_arm(G22Hw *h) {
    if (!h->available) return;
    ioctl(h->fd_ins, PERF_EVENT_IOC_RESET, 0);
    ioctl(h->fd_cyc, PERF_EVENT_IOC_RESET, 0);
    ioctl(h->fd_ins, PERF_EVENT_IOC_ENABLE, 0);
    ioctl(h->fd_cyc, PERF_EVENT_IOC_ENABLE, 0);
}
static void hw_read(G22Hw *h, uint64_t *ins, uint64_t *cyc, uint64_t *ok) {
    uint64_t a = 0, b = 0;
    *ins = 0; *cyc = 0; *ok = 0;
    if (!h->available) return;
    ioctl(h->fd_ins, PERF_EVENT_IOC_DISABLE, 0);
    ioctl(h->fd_cyc, PERF_EVENT_IOC_DISABLE, 0);
    if (read(h->fd_ins, &a, sizeof a) == (ssize_t)sizeof a && read(h->fd_cyc, &b, sizeof b) == (ssize_t)sizeof b) {
        *ins = a; *cyc = b; *ok = 1;
    }
}
static uint64_t now_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC_RAW, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}
static uint8_t *read_file(const char *path, size_t *out_n) {
    FILE *f = fopen(path, "rb");
    long sz;
    uint8_t *p;
    if (!f) { fprintf(stderr, "cannot open %s: %s\n", path, strerror(errno)); return 0; }
    if (fseek(f, 0, SEEK_END) != 0 || (sz = ftell(f)) < 0 || fseek(f, 0, SEEK_SET) != 0) { fclose(f); return 0; }
    p = (uint8_t *)malloc((size_t)sz ? (size_t)sz : 1u);
    if (!p) { fclose(f); return 0; }
    if (fread(p, 1, (size_t)sz, f) != (size_t)sz) { free(p); fclose(f); return 0; }
    fclose(f);
    *out_n = (size_t)sz;
    return p;
}
static uint64_t g_rng;
static uint64_t rng_next(void) {
    uint64_t x = g_rng;
    x ^= x >> 12;
    x ^= x << 25;
    x ^= x >> 27;
    g_rng = x;
    return x * 2685821657736338717ull;
}

static int load_layout(const char *dir, int li, G22Layout *lay) {
    char path[4096];
    FILE *f;
    char line[8192];
    int hdr = 1;
    snprintf(path, sizeof path, "%s/%s.tsv", dir, kLayoutNames[li]);
    f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "cannot open manifest %s\n", path); return 0; }
    memset(lay, 0, sizeof *lay);
    lay->name = kLayoutNames[li];
    lay->fmt = kLayoutFmt[li];
    while (fgets(line, sizeof line, f) != NULL) {
        size_t len = strlen(line);
        char *c[12];
        int nc = 0;
        char *q = line;
        uint32_t w, h;
        size_t declared, rn = 0;
        uint8_t *raw;
        qoi_next_desc d, dd;
        G22Item *it;
        void *dec = 0;
        int r, bound, n;
        uint8_t *tmp;
        while (len && (line[len - 1] == '\n' || line[len - 1] == '\r')) line[--len] = 0;
        if (!len) continue;
        if (hdr) { hdr = 0; continue; }
        c[nc++] = q;
        while (*q && nc < 12) { if (*q == '\t') { *q = 0; c[nc++] = q + 1; } q++; }
        if (nc < 8) { fprintf(stderr, "bad manifest row in %s\n", path); fclose(f); return 0; }
        w = (uint32_t)strtoul(c[4], 0, 10);
        h = (uint32_t)strtoul(c[5], 0, 10);
        declared = (size_t)strtoull(c[7], 0, 10);
        raw = read_file(c[6], &rn);
        if (!raw) { fclose(f); return 0; }
        if (rn != declared) { fprintf(stderr, "raw size mismatch %s\n", c[0]); free(raw); fclose(f); return 0; }
        if (lay->n_items == lay->cap) {
            size_t ncap = lay->cap ? lay->cap * 2u : 64u;
            G22Item *ni = (G22Item *)realloc(lay->items, ncap * sizeof(G22Item));
            if (!ni) { free(raw); fclose(f); return 0; }
            lay->items = ni;
            lay->cap = ncap;
        }
        it = &lay->items[lay->n_items];
        memset(it, 0, sizeof *it);
        it->w = w; it->h = h; it->raw = raw; it->raw_n = rn;
        memset(&d, 0, sizeof d);
        d.width = w; d.height = h; d.format = lay->fmt;
        r = qoi_next_encode(it->raw, &d, &it->stream, &it->stream_n);
        if (r != QOI_NEXT_OK || !it->stream || it->stream_n == 0) { fprintf(stderr, "encode verify failed %s\n", c[0]); fclose(f); return 0; }
        memset(&dd, 0, sizeof dd);
        r = qoi_next_decode(it->stream, it->stream_n, &dd, QOI_NEXT_KEEP, &dec);
        if (r != QOI_NEXT_OK || !dec || dd.format != lay->fmt || dd.width != w || dd.height != h ||
            memcmp(dec, it->raw, it->raw_n) != 0) { fprintf(stderr, "roundtrip verify failed %s\n", c[0]); free(dec); fclose(f); return 0; }
        free(dec);
        bound = LZ4_compressBound((int)it->raw_n);
        it->lz4 = (uint8_t *)malloc((size_t)bound);
        if (!it->lz4) { fclose(f); return 0; }
        n = LZ4_compress_fast((const char *)it->raw, (char *)it->lz4, (int)it->raw_n, bound, 1);
        if (n <= 0) { fprintf(stderr, "lz4 encode failed %s\n", c[0]); fclose(f); return 0; }
        it->lz4_n = (size_t)n;
        tmp = (uint8_t *)malloc(it->raw_n ? it->raw_n : 1u);
        if (!tmp) { fclose(f); return 0; }
        n = LZ4_decompress_safe((const char *)it->lz4, (char *)tmp, (int)it->lz4_n, (int)it->raw_n);
        if (n != (int)it->raw_n || memcmp(tmp, it->raw, it->raw_n) != 0) { fprintf(stderr, "lz4 verify failed %s\n", c[0]); free(tmp); fclose(f); return 0; }
        free(tmp);
        lay->raw_total += it->raw_n;
        lay->stream_total += it->stream_n;
        lay->lz4_total += it->lz4_n;
        lay->n_items++;
    }
    fclose(f);
    if (!lay->n_items) { fprintf(stderr, "empty manifest %s\n", path); return 0; }
    printf("VERIFY layout=%s items=%zu raw_bytes=%zu stream_bytes=%zu lz4_bytes=%zu\n",
           lay->name, lay->n_items, lay->raw_total, lay->stream_total, lay->lz4_total);
    fflush(stdout);
    return 1;
}

static int do_pass(G22Layout *lay, int kind) {
    size_t i;
    for (i = 0; i < lay->n_items; i++) {
        G22Item *it = &lay->items[i];
        if (kind == 0) {
            qoi_next_desc d;
            uint8_t *o = 0;
            size_t on = 0;
            memset(&d, 0, sizeof d);
            d.width = it->w; d.height = it->h; d.format = lay->fmt;
            if (qoi_next_encode(it->raw, &d, &o, &on) != QOI_NEXT_OK || !o) return 0;
            free(o);
        } else if (kind == 1) {
            qoi_next_desc d;
            void *o = 0;
            if (qoi_next_decode(it->stream, it->stream_n, &d, QOI_NEXT_KEEP, &o) != QOI_NEXT_OK || !o) return 0;
            free(o);
        } else if (kind == 2) {
            int bound = LZ4_compressBound((int)it->raw_n);
            uint8_t *o = (uint8_t *)malloc((size_t)bound);
            int n;
            if (!o) return 0;
            n = LZ4_compress_fast((const char *)it->raw, (char *)o, (int)it->raw_n, bound, 1);
            free(o);
            if (n <= 0) return 0;
        } else {
            uint8_t *o = (uint8_t *)malloc(it->raw_n ? it->raw_n : 1u);
            int n;
            if (!o) return 0;
            n = LZ4_decompress_safe((const char *)it->lz4, (char *)o, (int)it->lz4_n, (int)it->raw_n);
            free(o);
            if (n != (int)it->raw_n) return 0;
        }
    }
    return 1;
}

int main(int argc, char **argv) {
    const char *mdir, *out_csv;
    int samples, target_ms, warmup_ms, cpu;
    unsigned long seed;
    G22Layout lay[G22_NLAYOUT];
    G22Job jobs[G22_NJOBS];
    G22Hw hw;
    int order[G22_NJOBS];
    uint64_t target_ns, warm_ns;
    FILE *out;
    int li, kind, i, r, ji;
    if (argc < 8) { fprintf(stderr, "usage: bench_gate422 MANIFEST_DIR OUT_CSV SAMPLES TARGET_MS WARMUP_MS SEED CPU\n"); return 2; }
    mdir = argv[1]; out_csv = argv[2];
    samples = atoi(argv[3]); target_ms = atoi(argv[4]); warmup_ms = atoi(argv[5]);
    seed = strtoul(argv[6], 0, 10); cpu = atoi(argv[7]);
    if (samples < 0 || samples > 32 || target_ms < 1) { fprintf(stderr, "bad samples/target\n"); return 2; }
    {
        cpu_set_t set;
        CPU_ZERO(&set);
        CPU_SET(cpu, &set);
        if (sched_setaffinity(0, sizeof set, &set) != 0) { fprintf(stderr, "sched_setaffinity %d failed: %s\n", cpu, strerror(errno)); return 3; }
    }
    for (li = 0; li < G22_NLAYOUT; li++) {
        if (!load_layout(mdir, li, &lay[li])) return 4;
    }
    if (samples == 0) { fprintf(stderr, "verification-only run (samples=0)\n"); return 0; }
    for (li = 0; li < G22_NLAYOUT; li++)
        for (kind = 0; kind < G22_NKIND; kind++) jobs[li * G22_NKIND + kind].li = li, jobs[li * G22_NKIND + kind].kind = kind;
    target_ns = (uint64_t)target_ms * 1000000ull;
    warm_ns = (uint64_t)warmup_ms * 1000000ull;
    for (ji = 0; ji < G22_NJOBS; ji++) {
        G22Job *jb = &jobs[ji];
        if (warm_ns > 0) {
            uint64_t t0 = now_ns();
            do { if (!do_pass(&lay[jb->li], jb->kind)) { fprintf(stderr, "warmup pass failed\n"); return 5; } } while (now_ns() - t0 < warm_ns);
        } else {
            if (!do_pass(&lay[jb->li], jb->kind)) { fprintf(stderr, "warmup pass failed\n"); return 5; }
        }
    }
    hw_init(&hw);
    g_rng = (uint64_t)seed ? (uint64_t)seed : 1ull;
    out = fopen(out_csv, "wb");
    if (!out) { fprintf(stderr, "cannot write %s\n", out_csv); return 6; }
    fprintf(out, "round,order,layout,label,op,format,passes,items,raw_bytes_per_pass,total_bytes,elapsed_ns,mbps,instructions,cycles,hw_ok,cpu,seed,target_ms,warmup_ms\n");
    for (r = 0; r < samples; r++) {
        for (i = 0; i < G22_NJOBS; i++) order[i] = i;
        for (i = G22_NJOBS - 1; i > 0; i--) {
            int j = (int)(rng_next() % (uint64_t)(i + 1));
            int t = order[i]; order[i] = order[j]; order[j] = t;
        }
        for (i = 0; i < G22_NJOBS; i++) {
            G22Job *jb = &jobs[order[i]];
            G22Layout *ly = &lay[jb->li];
            uint64_t passes = 0, ins = 0, cyc = 0, ok = 0, t0, t1;
            const char *label = jb->kind < 2 ? "ref21yuv" : "lz4_fast";
            const char *op = (jb->kind == 0 || jb->kind == 2) ? "encode" : "decode";
            double mbps;
            hw_arm(&hw);
            t0 = now_ns();
            do {
                if (!do_pass(ly, jb->kind)) { fprintf(stderr, "timed pass failed\n"); return 5; }
                passes++;
                t1 = now_ns();
            } while (t1 - t0 < target_ns);
            hw_read(&hw, &ins, &cyc, &ok);
            mbps = (double)(passes * (uint64_t)ly->raw_total) * 1000.0 / (double)(t1 - t0);
            fprintf(out, "%d,%d,%s,%s,%s,%s,%llu,%zu,%zu,%llu,%llu,%.6f,%llu,%llu,%llu,%d,%lu,%d,%d\n",
                    r, i, ly->name, label, op, ly->name, (unsigned long long)passes, ly->n_items, ly->raw_total,
                    (unsigned long long)(passes * (uint64_t)ly->raw_total), (unsigned long long)(t1 - t0), mbps,
                    (unsigned long long)ins, (unsigned long long)cyc, (unsigned long long)ok, sched_getcpu(),
                    seed, target_ms, warmup_ms);
        }
    }
    fclose(out);
    fprintf(stderr, "gate422 done rows=%d jobs=%d samples=%d target_ms=%d warmup_ms=%d seed=%lu\n",
            samples * G22_NJOBS, G22_NJOBS, samples, target_ms, warmup_ms, seed);
    return 0;
}
