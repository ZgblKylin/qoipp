/* fastpath15 detector microbenchmark (screening only; not an acceptance run).
 * Measures candidate detection kernels (C1/C2 RGB, C3/C2-Y YUV, C4 low-width plan)
 * over real manifests. No streams are produced.
 * Build: gcc -std=c99 -O2 -Wall -Wextra -o <ignored>/detect_bench tools/detect_bench.c
 */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <sched.h>
#include <time.h>
#include <sys/types.h>
#include <sys/ioctl.h>
#include <linux/perf_event.h>
#include <sys/syscall.h>
#include <unistd.h>

typedef struct { char id[128]; uint32_t w, h; uint64_t bytes; uint8_t *raw; } Item;

/* ---- selection helpers copied from c99ref14 (plan equivalents) ---- */
static unsigned width_val(unsigned m) {
    return m == 0 ? 0 : m < 4 ? 2 : m < 8 ? 3 : m < 16 ? 4 : m < 32 ? 5 : m < 64 ? 6 : m < 128 ? 7 : 8;
}
typedef struct { int tag, bits; unsigned nz; } Plan;
static Plan plan_ref(const uint8_t *u, int n) {
    unsigned m = 0;
    int sums[6] = {0, 0, 0, 0, 0, 0}, best, tag, c14 = 0, nz = 0;
    for (int i = 0; i < n; i++) {
        unsigned v = u[i]; m |= v;
        for (int k = 0; k < 6; k++) sums[k] += (int)(v >> k);
        c14 += v < 4 ? (int)v + 1 : 12; nz += v != 0;
    }
    { unsigned wv = width_val(m); best = n * (int)wv; tag = wv == 0 ? 0 : (int)wv - 1; }
    for (int k = 0; k < 6; k++) { int c = n * (1 + k) + sums[k]; if (c < best) { best = c; tag = 8 + k; } }
    if (c14 < best) { best = c14; tag = 14; }
    Plan p; p.tag = tag; p.bits = 4 + best; p.nz = (unsigned)nz; return p;
}
static Plan plan_base(const uint8_t *u, int n) {
    unsigned m = 0, nz = 0;
    int sums[6] = {0, 0, 0, 0, 0, 0}, best, tag, c14 = 0;
    for (int i = 0; i < n; i++) {
        unsigned v = u[i]; m |= v;
        sums[0] += (int)(v >> 0); sums[1] += (int)(v >> 1); sums[2] += (int)(v >> 2);
        sums[3] += (int)(v >> 3); sums[4] += (int)(v >> 4); sums[5] += (int)(v >> 5);
        c14 += v < 4 ? (int)v + 1 : 12; nz += v != 0;
    }
    { unsigned wv = width_val(m); best = n * (int)wv; tag = wv == 0 ? 0 : (int)wv - 1; }
    for (int k = 0; k < 6; k++) { int c = n * (1 + k) + sums[k]; if (c < best) { best = c; tag = 8 + k; } }
    if (c14 < best) { best = c14; tag = 14; }
    Plan p; p.tag = tag; p.bits = 4 + best; p.nz = nz; return p;
}
static uint64_t cost[256];
static void init_cost(void) {
    static const int sh[6] = {0, 12, 23, 33, 42, 50};
    for (int i = 0; i < 256; i++) { uint64_t v = 0; for (int k = 0; k < 6; k++) v += (uint64_t)(i >> k) << sh[k]; cost[i] = v + ((uint64_t)(i != 0) << 57); }
}
static Plan plan_packed(const uint8_t *u, int n) {
    uint64_t sums = 0; unsigned m = 0; int c14 = 0;
    for (int i = 0; i < n; i++) { unsigned v = u[i]; sums += cost[v]; m |= v; c14 += v < 4 ? (int)v + 1 : 12; }
    int w = (int)width_val(m), best = n * w, tag = w ? w - 1 : 0;
    static const int sh[6] = {0, 12, 23, 33, 42, 50};
    for (int k = 0; k < 6; k++) { int c = n * (k + 1) + (int)((sums >> sh[k]) & ((1u << (12 - k)) - 1u)); if (c < best) { best = c; tag = 8 + k; } }
    if (c14 < best) { best = c14; tag = 14; }
    Plan p; p.tag = tag; p.bits = 4 + best; p.nz = (unsigned)(sums >> 57); return p;
}
static Plan plan_c4(const uint8_t *u, int n, int *hit) {
    unsigned m = 0, s = 0, nz = 0;
    for (int i = 0; i < n; i++) { unsigned v = u[i]; m |= v; s += v; nz += v != 0; }
    Plan p; p.nz = nz;
    if (m >= 4u) { *hit = 0; p.tag = -1; p.bits = -1; return p; }
    *hit = 1;
    if (m == 0u) { p.tag = 0; p.bits = 4; }
    else if ((int)s < n) { p.tag = 8; p.bits = 4 + n + (int)s; }
    else { p.tag = 1; p.bits = 4 + 2 * n; }
    return p;
}

typedef struct { int fd_ins, fd_cyc, avail; } Hw;
static int perf_open(uint32_t config) {
    struct perf_event_attr a; memset(&a, 0, sizeof a);
    a.type = PERF_TYPE_HARDWARE; a.size = sizeof a; a.config = config;
    a.exclude_kernel = 1; a.exclude_hv = 1;
    return (int)syscall(__NR_perf_event_open, &a, 0, -1, -1, 0);
}
static void hw_init(Hw *h) {
    h->fd_ins = perf_open(PERF_COUNT_HW_INSTRUCTIONS);
    h->fd_cyc = perf_open(PERF_COUNT_HW_CPU_CYCLES);
    h->avail = (h->fd_ins >= 0 && h->fd_cyc >= 0);
    fprintf(stderr, "hw avail=%d\n", h->avail);
}
static void hw_arm(Hw *h) {
    if (!h->avail) return;
    ioctl(h->fd_ins, PERF_EVENT_IOC_RESET, 0); ioctl(h->fd_cyc, PERF_EVENT_IOC_RESET, 0);
    ioctl(h->fd_ins, PERF_EVENT_IOC_ENABLE, 0); ioctl(h->fd_cyc, PERF_EVENT_IOC_ENABLE, 0);
}
static int hw_read(Hw *h, uint64_t *ins, uint64_t *cyc) {
    *ins = 0; *cyc = 0;
    if (!h->avail) return 0;
    ioctl(h->fd_ins, PERF_EVENT_IOC_DISABLE, 0); ioctl(h->fd_cyc, PERF_EVENT_IOC_DISABLE, 0);
    uint64_t a = 0, b = 0;
    ssize_t ra = read(h->fd_ins, &a, sizeof a), rb = read(h->fd_cyc, &b, sizeof b);
    if (ra == (ssize_t)sizeof a && rb == (ssize_t)sizeof b) { *ins = a; *cyc = b; return 1; }
    return 0;
}
static uint64_t now_ns(void) { struct timespec ts; clock_gettime(CLOCK_MONOTONIC_RAW, &ts); return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec; }

static inline uint32_t pack_rgb(int ch, const uint8_t *p) {
    return ch == 4 ? ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3] : ((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | p[2];
}
static uint64_t rgb_loop(const Item *its, int ni, int ch, uint64_t *units) {
    uint64_t sum = 0, u = 0;
    for (int it = 0; it < ni; it++) {
        const Item *I = &its[it]; size_t row = (size_t)I->w * (size_t)ch;
        for (uint32_t y = 0; y < I->h; y++) {
            const uint8_t *r = I->raw + (size_t)y * row; uint32_t x = 0;
            for (; x + 8u <= I->w; x += 8u) { const uint8_t *g = r + (size_t)x * ch; sum += pack_rgb(ch, g + 7 * ch); u++; }
            for (; x < I->w; x++) { sum += pack_rgb(ch, r + (size_t)x * ch); u++; }
        }
    }
    if (units) *units = u;
    return sum;
}
static uint64_t rgb_detect(const Item *its, int ni, int ch, uint64_t *units, uint64_t *hits) {
    uint64_t sum = 0, u = 0, rep = 0, upn = 0;
    for (int it = 0; it < ni; it++) {
        const Item *I = &its[it]; size_t row = (size_t)I->w * (size_t)ch; int hist = row <= 49152u;
        uint32_t prev = ch == 4 ? 0x000000FFu : 0u;
        for (uint32_t y = 0; y < I->h; y++) {
            const uint8_t *r = I->raw + (size_t)y * row; uint32_t x = 0;
            for (; x + 8u <= I->w; x += 8u) {
                const uint8_t *g = r + (size_t)x * ch;
                if (pack_rgb(ch, g) == prev && !memcmp(g + ch, g, 7u * (size_t)ch)) { rep++; sum += 1; }
                else if (y && hist && !memcmp(g, g - row, 8u * (size_t)ch)) { upn++; sum += 2; }
                prev = pack_rgb(ch, g + 7 * ch); u++;
            }
            for (; x < I->w; x++) prev = pack_rgb(ch, r + (size_t)x * ch);
        }
    }
    if (units) *units = u; if (hits) { hits[0] = rep; hits[1] = upn; }
    return sum;
}

typedef struct { uint8_t u[16]; uint8_t n; } Vec;
typedef struct { Vec *v; size_t n, cap; } Vecs;
static void vecs_push(Vecs *vs, const uint8_t *u, int n) {
    if (vs->n == vs->cap) { vs->cap = vs->cap ? vs->cap * 2 : 1024; vs->v = (Vec *)realloc(vs->v, vs->cap * sizeof(Vec)); if (!vs->v) exit(9); }
    memcpy(vs->v[vs->n].u, u, (size_t)n); vs->v[vs->n].n = (uint8_t)n; vs->n++;
}
static inline unsigned zz(unsigned d) { d &= 255u; return d < 128u ? d * 2u : 511u - d * 2u; }
static uint64_t yuv_loop(const Item *its, int ni, int alpha, int rowrun, uint64_t *units) {
    uint64_t sum = 0, u = 0;
    for (int it = 0; it < ni; it++) {
        const Item *I = &its[it]; uint32_t W = I->w, H = I->h, cw = (W + 1u) / 2u, chh = (H + 1u) / 2u;
        uint32_t tw[4] = {W, cw, cw, W}, th[4] = {H, chh, chh, H}; int np = alpha ? 4 : 3; size_t off = 0;
        for (int c = 0; c < np; c++) {
            const uint8_t *pl = I->raw + off; uint32_t pw = tw[c], ph = th[c];
            for (uint32_t y = 0; y < ph; y++) {
                const uint8_t *cur = pl + (size_t)y * pw;
                uint32_t x = 0;
                while (x < pw) { uint32_t n = pw - x < 16u ? pw - x : 16u; sum += cur[x]; x += n; u++; }
            }
            off += (size_t)pw * ph;
        }
    }
    if (units) *units = u; return sum;
}
static uint64_t yuv_detect(const Item *its, int ni, int alpha, int rowrun, uint64_t *units, uint64_t *hits, Vecs *ulv, Vecs *uuv) {
    uint64_t sum = 0, u = 0, hconst = 0, hup = 0, hzero = 0, hupeq = 0;
    for (int it = 0; it < ni; it++) {
        const Item *I = &its[it]; uint32_t W = I->w, H = I->h, cw = (W + 1u) / 2u, chh = (H + 1u) / 2u;
        uint32_t tw[4] = {W, cw, cw, W}, th[4] = {H, chh, chh, H}; int np = alpha ? 4 : 3; size_t off = 0;
        for (int c = 0; c < np; c++) {
            const uint8_t *pl = I->raw + off; uint32_t pw = tw[c], ph = th[c];
            for (uint32_t y = 0; y < ph; y++) {
                const uint8_t *cur = pl + (size_t)y * pw; const uint8_t *up = y ? cur - pw : 0;
                if (rowrun) {
                    uint32_t i; for (i = 1; i < pw; i++) if (cur[i] != cur[0]) break;
                    if (i == pw) { hconst++; continue; }
                    if (up && memcmp(cur, up, pw) == 0) { hup++; continue; }
                } else {
                    if (up && memcmp(cur, up, pw) == 0) { hup++; continue; }
                }
                uint32_t x = 0;
                while (x < pw) {
                    uint32_t n = pw - x < 16u ? pw - x : 16u;
                    int prev = x ? cur[x - 1] : 0;
                    int zero = 1;
                    if (n == 16u) {
                        uint64_t p8 = (uint64_t)(uint8_t)prev * 0x0101010101010101ull, a, b;
                        memcpy(&a, cur + x, 8); memcpy(&b, cur + x + 8, 8);
                        zero = ((a ^ p8) == 0 && (b ^ p8) == 0);
                    } else {
                        for (uint32_t j = 0; j < n; j++) if (cur[x + j] != (uint8_t)prev) { zero = 0; break; }
                    }
                    if (zero) { hzero++; x += n; u++; continue; }
                    if (up && memcmp(cur + x, up + x, n) == 0) hupeq++;
                    if (ulv) { uint8_t ul[16]; int pv = prev; for (uint32_t j = 0; j < n; j++) { ul[j] = (uint8_t)zz((unsigned)((int)cur[x + j] - pv)); pv = cur[x + j]; } vecs_push(ulv, ul, (int)n); }
                    if (uuv && up) { uint8_t uu[16]; for (uint32_t j = 0; j < n; j++) uu[j] = (uint8_t)zz((unsigned)((int)cur[x + j] - (int)up[x + j])); vecs_push(uuv, uu, (int)n); }
                    x += n; u++;
                }
            }
            off += (size_t)pw * ph;
        }
    }
    if (units) *units = u; if (hits) { hits[0] = hconst; hits[1] = hup; hits[2] = hzero; hits[3] = hupeq; }
    return sum + hconst + hup + hzero + hupeq;
}
static uint64_t kernel_plan(const Vecs *vs, int mode, uint64_t *hits) {
    uint64_t sum = 0, h = 0;
    for (size_t i = 0; i < vs->n; i++) {
        const Vec *v = &vs->v[i]; int n = v->n;
        if (mode == 0) { Plan p = plan_ref(v->u, n); sum += (uint64_t)p.tag * 1000u + (uint64_t)p.bits; }
        else if (mode == 1) { Plan p = plan_base(v->u, n); sum += (uint64_t)p.tag * 1000u + (uint64_t)p.bits; }
        else if (mode == 2) { Plan p = plan_packed(v->u, n); sum += (uint64_t)p.tag * 1000u + (uint64_t)p.bits; }
        else if (mode == 3) { int hit; Plan p = plan_c4(v->u, n, &hit); h += (uint64_t)hit; sum += hit ? (uint64_t)p.tag * 1000u + (uint64_t)p.bits : (uint64_t)n; }
        else if (mode == 4) { int hit; Plan p = plan_c4(v->u, n, &hit); if (hit) sum += (uint64_t)p.tag * 1000u + (uint64_t)p.bits; else { Plan q = plan_packed(v->u, n); sum += (uint64_t)q.tag * 1000u + (uint64_t)q.bits; } }
        else { int hit; Plan p = plan_c4(v->u, n, &hit); if (hit) sum += (uint64_t)p.tag * 1000u + (uint64_t)p.bits; else { Plan q = plan_base(v->u, n); sum += (uint64_t)q.tag * 1000u + (uint64_t)q.bits; } }
    }
    if (hits) *hits = h; return sum;
}
static int verify_plans(const Vecs *vs, uint64_t *mismatch, uint64_t *hits) {
    int bad = 0; uint64_t h = 0;
    for (size_t i = 0; i < vs->n; i++) {
        const Vec *v = &vs->v[i]; int n = v->n;
        Plan r = plan_ref(v->u, n), pk = plan_packed(v->u, n), bs = plan_base(v->u, n); int hit; Plan c = plan_c4(v->u, n, &hit);
        if (r.tag != pk.tag || r.bits != pk.bits) bad++;
        if (r.tag != bs.tag || r.bits != bs.bits || r.nz != bs.nz) bad++;
        if (hit) { h++; if (r.tag != c.tag || r.bits != c.bits) bad++; }
        else { Plan hy = plan_packed(v->u, n); if (hy.tag != r.tag || hy.bits != r.bits) bad++; }
    }
    *mismatch += (uint64_t)bad; *hits += h; return bad;
}

static int load_manifest(const char *path, Item **out, int *nout) {
    FILE *f = fopen(path, "rb"); if (!f) { perror(path); return -1; }
    char *line = 0; size_t cap = 0; ssize_t len; int line_no = 0, n = 0, alloc = 0; Item *its = 0;
    int c_id = -1, c_w = -1, c_h = -1, c_path = -1, c_bytes = -1; char *cols[64]; int ncol = 0;
    while ((len = getline(&line, &cap, f)) > 0) {
        line_no++; if (len && line[len - 1] == '\n') line[--len] = 0; if (!len) continue;
        char *fields[64]; int nf = 0; char *p = line;
        while (nf < 64) { fields[nf++] = p; char *t = strchr(p, '\t'); if (!t) break; *t = 0; p = t + 1; }
        if (line_no == 1) {
            ncol = nf; for (int j = 0; j < nf; j++) { cols[j] = strdup(fields[j]); if (!strcmp(cols[j], "id")) c_id = j; else if (!strcmp(cols[j], "width")) c_w = j; else if (!strcmp(cols[j], "height")) c_h = j; else if (!strcmp(cols[j], "raw_path")) c_path = j; else if (!strcmp(cols[j], "raw_bytes")) c_bytes = j; }
            continue;
        }
        if (n == alloc) { alloc = alloc ? alloc * 2 : 16; its = (Item *)realloc(its, (size_t)alloc * sizeof(Item)); if (!its) exit(9); }
        Item *I = &its[n]; memset(I, 0, sizeof *I);
        strncpy(I->id, fields[c_id], sizeof I->id - 1);
        I->w = (uint32_t)strtoul(fields[c_w], 0, 10); I->h = (uint32_t)strtoul(fields[c_h], 0, 10);
        I->bytes = strtoull(fields[c_bytes], 0, 10);
        FILE *rf = fopen(fields[c_path], "rb"); if (!rf) { perror(fields[c_path]); return -1; }
        I->raw = (uint8_t *)malloc((size_t)I->bytes); if (!I->raw) return -1;
        if (fread(I->raw, 1, (size_t)I->bytes, rf) != I->bytes) { fprintf(stderr, "short read %s\n", fields[c_path]); return -1; }
        fclose(rf); n++;
    }
    fclose(f); free(line); *out = its; *nout = n; return 0;
}

static volatile uint64_t sink;
int main(int argc, char **argv) {
    const char *manifest = 0, *layout = 0, *outp = 0; int rounds = 3, do_plans = 0, cpu = 6;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--manifest") && i + 1 < argc) manifest = argv[++i];
        else if (!strcmp(argv[i], "--layout") && i + 1 < argc) layout = argv[++i];
        else if (!strcmp(argv[i], "--out") && i + 1 < argc) outp = argv[++i];
        else if (!strcmp(argv[i], "--rounds") && i + 1 < argc) rounds = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--plans")) do_plans = 1;
        else if (!strcmp(argv[i], "--cpu") && i + 1 < argc) cpu = atoi(argv[++i]);
        else { fprintf(stderr, "unknown arg %s\n", argv[i]); return 2; }
    }
    if (!manifest || !layout || !outp) { fprintf(stderr, "need --manifest --layout --out\n"); return 2; }
    int ch = 0, alpha = 0, rowrun = 0;
    if (!strcmp(layout, "rgb")) ch = 3; else if (!strcmp(layout, "rgba")) ch = 4;
    else if (!strcmp(layout, "i420")) rowrun = 0; else if (!strcmp(layout, "yuva")) { alpha = 1; rowrun = 1; }
    else return 2;
    init_cost();
    cpu_set_t set; CPU_ZERO(&set); CPU_SET(cpu, &set); if (sched_setaffinity(0, sizeof(set), &set) != 0) { perror("sched_setaffinity"); return 3; }
    Item *its = 0; int ni = 0; if (load_manifest(manifest, &its, &ni) != 0) return 4;
    FILE *of = fopen(outp, "wb"); if (!of) { perror(outp); return 4; }
    fprintf(of, "kernel,round,units,ns,instructions,cycles,hw_ok,hits0,hits1,hits2,hits3,checksum\n");
    Hw hw; hw_init(&hw);
    uint64_t units_b = 0; ch ? (void)rgb_loop(its, ni, ch, &units_b) : (void)yuv_loop(its, ni, alpha, rowrun, &units_b);
    for (int r = 0; r < rounds; r++) {
        for (int k = 0; k < 2; k++) {
            uint64_t units = 0, hits[4] = {0, 0, 0, 0}, ins = 0, cyc = 0, val, t0, t1; int ok;
            hw_arm(&hw); t0 = now_ns();
            if (ch) val = k == 0 ? rgb_loop(its, ni, ch, &units) : rgb_detect(its, ni, ch, &units, hits);
            else val = k == 0 ? yuv_loop(its, ni, alpha, rowrun, &units) : yuv_detect(its, ni, alpha, rowrun, &units, hits, 0, 0);
            t1 = now_ns(); ok = hw_read(&hw, &ins, &cyc); sink = val;
            fprintf(of, "%s,%d,%llu,%llu,%llu,%llu,%d,%llu,%llu,%llu,%llu,%llu\n", ch ? (k ? "rgb_detect" : "rgb_loop") : (k ? "yuv_detect" : "yuv_loop"), r, (unsigned long long)units, (unsigned long long)(t1 - t0), (unsigned long long)ins, (unsigned long long)cyc, ok, (unsigned long long)hits[0], (unsigned long long)hits[1], (unsigned long long)hits[2], (unsigned long long)hits[3], (unsigned long long)val);
        }
    }
    if (do_plans) {
        Vecs ulv = {0, 0, 0}, uuv = {0, 0, 0};
        uint64_t units = 0, hits[4] = {0, 0, 0, 0};
        (void)yuv_detect(its, ni, alpha, rowrun, &units, hits, &ulv, &uuv);
        fprintf(stderr, "plans ul=%zu uu=%zu\n", ulv.n, uuv.n);
        Vecs *arrs[2] = {&ulv, &uuv}; const char *names[2] = {"plan_ul", "plan_uu"};
        for (int a = 0; a < 2; a++) {
            uint64_t mis = 0, h = 0; verify_plans(arrs[a], &mis, &h);
            fprintf(stderr, "%s verify mismatch=%llu c4hits=%llu / %zu\n", names[a], (unsigned long long)mis, (unsigned long long)h, arrs[a]->n);
            const char *kn[6] = {"ref", "base", "packed", "c4det", "hybrid", "hybrid_base"};
            for (int r = 0; r < rounds; r++) for (int m = 0; m < 6; m++) {
                uint64_t h2 = 0, ins = 0, cyc = 0, t0, t1; int ok;
                hw_arm(&hw); t0 = now_ns(); uint64_t val = kernel_plan(arrs[a], m, &h2); t1 = now_ns(); ok = hw_read(&hw, &ins, &cyc); sink = val;
                fprintf(of, "%s_%s,%d,%zu,%llu,%llu,%llu,%d,%llu,0,0,0,%llu\n", names[a], kn[m], r, arrs[a]->n, (unsigned long long)(t1 - t0), (unsigned long long)ins, (unsigned long long)cyc, ok, (unsigned long long)h2, (unsigned long long)val);
            }
            fprintf(of, "%s_mismatch,0,%zu,0,0,0,1,%llu,0,0,0,0\n", names[a], arrs[a]->n, (unsigned long long)mis);
        }
    }
    fclose(of);
    for (int i = 0; i < ni; i++) free(its[i].raw); free(its);
    return 0;
}