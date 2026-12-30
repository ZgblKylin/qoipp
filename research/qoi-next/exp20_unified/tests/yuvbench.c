/* yuvbench.c - non-final short-screen timing and real-data I444/YUVA444P harness for exp20_unified.
 * Build: gcc -std=c99 -O2 -Iresearch/qoi-next/exp20_unified -Ithird_party tests/yuvbench.c -o ...
 * Modes: time <raw444> <w> <h> <ch> <out.csv> [rounds] [target_ms] [warmup_ms] [cpu]
 *        real <items.tsv> <out.csv>
 *        convert <src> <layout:i420|yuva420p> <w> <h> <out444>
 * raw444 is tight planar Y|U|V[|A]; real TSV rows: id layout(i420|yuva420p) w h raw_path. */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <errno.h>
#include <sched.h>
#include <unistd.h>
#include <time.h>
#include <sys/ioctl.h>
#include <sys/syscall.h>
#include <linux/perf_event.h>
#define QOI_UNIFIED_IMPLEMENTATION
#include "qoi_unified.h"
#define QOI_NO_STDIO
#define QOI_IMPLEMENTATION
#include "qoi.h"

typedef struct {
    int fd_ins, fd_cyc;
    int available;
} Hw;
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
static void hw_init(Hw *h) {
    h->fd_ins = hw_open_one(PERF_COUNT_HW_INSTRUCTIONS);
    h->fd_cyc = hw_open_one(PERF_COUNT_HW_CPU_CYCLES);
    h->available = h->fd_ins >= 0 && h->fd_cyc >= 0;
    fprintf(stderr, "hw counters: instr_fd=%d cycles_fd=%d available=%d\n", h->fd_ins, h->fd_cyc, h->available);
}
static void hw_arm(Hw *h) {
    if (!h->available) return;
    ioctl(h->fd_ins, PERF_EVENT_IOC_RESET, 0);
    ioctl(h->fd_cyc, PERF_EVENT_IOC_RESET, 0);
    ioctl(h->fd_ins, PERF_EVENT_IOC_ENABLE, 0);
    ioctl(h->fd_cyc, PERF_EVENT_IOC_ENABLE, 0);
}
static void hw_read(Hw *h, uint64_t *ins, uint64_t *cyc, uint64_t *ok) {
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
static unsigned char *read_file(const char *path, size_t *out_n) {
    FILE *f = fopen(path, "rb");
    unsigned char *p;
    long n;
    if (!f) { fprintf(stderr, "cannot open %s: %s\n", path, strerror(errno)); return NULL; }
    if (fseek(f, 0, SEEK_END) != 0 || (n = ftell(f)) < 0 || fseek(f, 0, SEEK_SET) != 0) { fclose(f); return NULL; }
    p = (unsigned char *)malloc((size_t)n ? (size_t)n : 1u);
    if (!p) { fclose(f); return NULL; }
    if (fread(p, 1, (size_t)n, f) != (size_t)n) { free(p); fclose(f); return NULL; }
    fclose(f);
    *out_n = (size_t)n;
    return p;
}

/* ---------- time mode ---------- */
enum { J_ENC_PLANAR, J_DEC_PLANAR, J_ENC_PACKED, J_DEC_PACKED, J_ENC_QOI, J_DEC_QOI, NJOBS };
typedef struct {
    const char *model;
    uint32_t w, h; unsigned ch;
    size_t raw_n, cap, cap2;
    unsigned char *y, *u, *v, *a, *dy, *du, *dv, *da;
    unsigned char *enc, *enc2, *dec2, *packed;
    size_t enc_n, enc2_n, qoi_n;
    unsigned char *qoi_stream;
    qoi_desc desc;
} Bench;
static int job_pass(Bench *b, int job) {
    switch (job) {
    case J_ENC_PLANAR:
        return qpu_encode_planar444(b->y, b->u, b->v, b->ch == 4u ? b->a : NULL, b->w, b->h, b->enc, b->cap) == b->enc_n;
    case J_DEC_PLANAR:
        return qpu_decode_planar444(b->enc, b->enc_n, b->dy, b->du, b->dv, b->ch == 4u ? b->da : NULL, b->w, b->h) == b->raw_n;
    case J_ENC_PACKED:
        return qpu_encode(b->packed, b->w, b->h, b->ch, b->enc2, b->cap2) == b->enc2_n;
    case J_DEC_PACKED:
        return qpu_decode(b->enc2, b->enc2_n, b->dec2, b->raw_n) == b->raw_n;
    case J_ENC_QOI: {
        int len = 0;
        void *p = qoi_encode(b->packed, &b->desc, &len);
        int ok = p != NULL && len > 0 && (size_t)len == b->qoi_n;
        free(p);
        return ok;
    }
    default: {
        qoi_desc d;
        void *p = qoi_decode(b->qoi_stream, (int)b->qoi_n, &d, (int)b->ch);
        int ok = p != NULL && d.width == b->w && d.height == b->h;
        free(p);
        return ok;
    }
    }
}
static const char *job_op(int job) {
    return (job == J_ENC_PLANAR || job == J_ENC_PACKED || job == J_ENC_QOI) ? "encode" : "decode";
}
static const char *job_label(int job, const char *model) {
    if (job == J_ENC_PLANAR || job == J_DEC_PLANAR) {
        return (job == J_ENC_PLANAR) ? model : model;
    }
    if (job == J_ENC_PACKED || job == J_DEC_PACKED) return "qpu_rgb_ref";
    return "qoi_rgb_ref";
}
static int cmd_time(const char *path, uint32_t w, uint32_t h, unsigned ch, const char *out_csv,
                    int rounds, long target_ms, long warmup_ms, int cpu) {
    size_t raw_file_n;
    unsigned char *raw = read_file(path, &raw_file_n);
    size_t n = (size_t)w * h, raw_n = n * ch, cap = QPU_HEADER_SIZE + n * 5u;
    size_t k;
    size_t stream_packed_n, stream_qoi_n;
    Bench b;
    Hw hw;
    FILE *f;
    int jobs[NJOBS] = {J_ENC_PLANAR, J_DEC_PLANAR, J_ENC_PACKED, J_DEC_PACKED, J_ENC_QOI, J_DEC_QOI};
    cpu_set_t set;
    int ji, r;
    if (!raw) return 2;
    if (raw_file_n != raw_n) { fprintf(stderr, "raw444 size %zu != expected %zu\n", raw_file_n, raw_n); free(raw); return 3; }
    memset(&b, 0, sizeof b);
    b.w = w; b.h = h; b.ch = ch; b.raw_n = raw_n; b.cap = cap; b.cap2 = cap;
    b.y = raw;
    b.u = raw + n;
    b.v = raw + 2u * n;
    b.a = ch == 4u ? raw + 3u * n : NULL;
    b.dy = (unsigned char *)malloc(n);
    b.du = (unsigned char *)malloc(n);
    b.dv = (unsigned char *)malloc(n);
    b.da = (unsigned char *)malloc(n);
    b.enc = (unsigned char *)malloc(cap);
    b.enc2 = (unsigned char *)malloc(cap);
    b.dec2 = (unsigned char *)malloc(raw_n);
    b.packed = (unsigned char *)malloc(raw_n);
    if (!b.dy || !b.du || !b.dv || !b.da || !b.enc || !b.enc2 || !b.dec2 || !b.packed) { free(raw); return 4; }
    for (k = 0; k < n; k++) {
        b.packed[k * ch] = b.y[k];
        b.packed[k * ch + 1u] = b.u[k];
        b.packed[k * ch + 2u] = b.v[k];
        if (ch == 4u) b.packed[k * ch + 3u] = b.a[k];
    }
    b.enc_n = qpu_encode_planar444(b.y, b.u, b.v, ch == 4u ? b.a : NULL, w, h, b.enc, cap);
    b.enc2_n = qpu_encode(b.packed, w, h, ch, b.enc2, cap);
    memset(&b.desc, 0, sizeof b.desc);
    b.desc.width = w; b.desc.height = h; b.desc.channels = (unsigned char)ch; b.desc.colorspace = QOI_SRGB;
    {
        int len = 0;
        void *qp = qoi_encode(b.packed, &b.desc, &len);
        if (!qp || len <= 0) { fprintf(stderr, "qoi_encode failed\n"); free(raw); return 5; }
        b.qoi_stream = (unsigned char *)qp;
        b.qoi_n = (size_t)len;
    }
    stream_packed_n = b.enc2_n;
    stream_qoi_n = b.qoi_n;
    if (b.enc_n == 0u || b.enc2_n == 0u) { fprintf(stderr, "encode failed\n"); return 5; }
    if (ch == 4u) {
        if (qpu_decode_planar444(b.enc, b.enc_n, b.dy, b.du, b.dv, b.da, w, h) != raw_n) { fprintf(stderr, "planar decode failed\n"); return 6; }
    } else {
        if (qpu_decode_planar444(b.enc, b.enc_n, b.dy, b.du, b.dv, NULL, w, h) != raw_n) { fprintf(stderr, "planar decode failed\n"); return 6; }
    }
    if (memcmp(b.dy, b.y, n) != 0 || memcmp(b.du, b.u, n) != 0 || memcmp(b.dv, b.v, n) != 0 ||
        (ch == 4u && memcmp(b.da, b.a, n) != 0)) { fprintf(stderr, "planar roundtrip mismatch\n"); return 7; }
    CPU_ZERO(&set); CPU_SET(cpu, &set);
    if (sched_setaffinity(0, sizeof set, &set) != 0) { fprintf(stderr, "sched_setaffinity failed: %s\n", strerror(errno)); return 8; }
    hw_init(&hw);
    f = fopen(out_csv, "wb");
    if (!f) { fprintf(stderr, "cannot write %s\n", out_csv); return 9; }
    fprintf(f, "label,op,round,passes,total_bytes,elapsed_ns,mbps,instructions,cycles,hw_ok,cpu,stream_bytes,raw_bytes,model\n");
    for (ji = 0; ji < NJOBS; ji++) {
        int job = jobs[ji];
        uint64_t t0, t1;
        if (warmup_ms > 0) {
            t0 = now_ns();
            do {
                if (!job_pass(&b, job)) { fprintf(stderr, "warmup pass failed\n"); return 10; }
            } while (now_ns() - t0 < (uint64_t)warmup_ms * 1000000ull);
        } else if (!job_pass(&b, job)) { fprintf(stderr, "pass failed\n"); return 10; }
        for (r = 0; r < rounds; r++) {
            uint64_t passes = 0, ins = 0, cyc = 0, ok = 0;
            double mbps;
            hw_arm(&hw);
            t0 = now_ns();
            do {
                if (!job_pass(&b, job)) { fprintf(stderr, "timed pass failed\n"); return 10; }
                passes++;
                t1 = now_ns();
            } while (t1 - t0 < (uint64_t)target_ms * 1000000ull);
            hw_read(&hw, &ins, &cyc, &ok);
            mbps = (double)(passes * (uint64_t)raw_n) * 1000.0 / (double)(t1 - t0);
            fprintf(f, "%s,%s,%d,%llu,%llu,%llu,%.6f,%llu,%llu,%llu,%d,%zu,%zu,%s\n",
                    job_label(job, ch == 4u ? "qpu_yuva444p" : "qpu_i444"), job_op(job), r,
                    (unsigned long long)passes, (unsigned long long)(passes * (uint64_t)raw_n),
                    (unsigned long long)(t1 - t0), mbps, (unsigned long long)ins, (unsigned long long)cyc,
                    (unsigned long long)ok, sched_getcpu(),
                    (job == J_ENC_PLANAR) ? b.enc_n : (job == J_ENC_PACKED) ? stream_packed_n :
                    (job == J_ENC_QOI) ? stream_qoi_n : raw_n, raw_n, ch == 4u ? "yuva444p" : "i444");
            fprintf(stderr, "[time] %-16s %-6s r=%d passes=%llu mbps=%.2f ins/B=%.2f hw_ok=%llu cpu=%d\n",
                    job_label(job, ch == 4u ? "qpu_yuva444p" : "qpu_i444"), job_op(job), r,
                    (unsigned long long)passes, mbps,
                    ok ? (double)ins / (double)(passes * (uint64_t)raw_n) : 0.0,
                    (unsigned long long)ok, sched_getcpu());
        }
    }
    fclose(f);
    fprintf(stderr, "streams: planar=%zu packed_rgb=%zu qoi_rgb=%zu raw=%zu (n=%zu)\n",
            b.enc_n, stream_packed_n, stream_qoi_n, raw_n, n);
    free(b.qoi_stream); free(b.dy); free(b.du); free(b.dv); free(b.da);
    free(b.enc); free(b.enc2); free(b.dec2); free(b.packed); free(raw);
    return 0;
}

/* ---------- real-data mode: I420 / YUVA420P -> 444 nearest upsample -> roundtrip, bytes ---------- */
static int cmd_real(const char *tsv, const char *out_csv) {
    FILE *in = fopen(tsv, "rb");
    FILE *out = fopen(out_csv, "wb");
    char line[4096];
    int n_items = 0, n_fail = 0;
    uint64_t tot_raw444 = 0, tot_stream = 0, tot_qoi = 0, tot_rgb = 0, tot_src = 0;
    uint64_t tot_raw_i = 0, tot_stream_i = 0, tot_qoi_i = 0;
    uint64_t tot_raw_a = 0, tot_stream_a = 0, tot_qoi_a = 0;
    if (!in || !out) { fprintf(stderr, "cannot open tsv/out\n"); return 2; }
    fprintf(out, "item,layout,w,h,src_bytes,raw444_bytes,stream_bytes,bytes_per_px,qoi_bytes,qpu_rgb_bytes,roundtrip_ok,nv_view_ok\n");
    while (fgets(line, sizeof line, in) != NULL) {
        char id[256], layout[32], path[2048];
        uint32_t w, h, cw, chh, x, y;
        unsigned ch;
        size_t raw_n, src_n, cap, n1, n2, n3, qoi_n, n;
        unsigned char *src, *ypl, *upl, *vpl, *apl, *dy, *du, *dv, *da, *enc, *enc2, *enc3;
        unsigned char *yv, *uv, *av, *packed;
        qpu_view v;
        qoi_desc d;
        int qlen = 0, rt = 0, vok = 0;
        void *qp;
        if (sscanf(line, "%255s %31s %u %u %2047s", id, layout, &w, &h, path) != 5) continue;
        ch = strcmp(layout, "yuva420p") == 0 ? 4u : 3u;
        src = read_file(path, &src_n);
        if (!src) { n_fail++; continue; }
        cw = (w + 1u) / 2u; chh = (h + 1u) / 2u;
        raw_n = (size_t)w * h * ch;
        if (src_n != (size_t)w * h + 2u * (size_t)cw * chh + (ch == 4u ? (size_t)w * h : 0u)) {
            fprintf(stderr, "bad src size %s\n", id); free(src); n_fail++; continue;
        }
        n = (size_t)w * h;
        ypl = (unsigned char *)malloc(n); upl = (unsigned char *)malloc(n); vpl = (unsigned char *)malloc(n);
        apl = ch == 4u ? (unsigned char *)malloc(n) : NULL;
        dy = (unsigned char *)malloc(n); du = (unsigned char *)malloc(n); dv = (unsigned char *)malloc(n);
        da = (unsigned char *)malloc(n);
        cap = QPU_HEADER_SIZE + n * 5u;
        enc = (unsigned char *)malloc(cap); enc2 = (unsigned char *)malloc(cap); enc3 = (unsigned char *)malloc(cap);
        yv = (unsigned char *)malloc(n); uv = (unsigned char *)malloc(2u * n); av = (unsigned char *)malloc(n);
        packed = (unsigned char *)malloc(raw_n);
        if (!ypl || !upl || !vpl || !dy || !du || !dv || !da || !enc || !enc2 || !enc3 || !yv || !uv || !av || !packed ||
            (ch == 4u && !apl)) { fprintf(stderr, "OOM %s\n", id); return 4; }
        memcpy(ypl, src, n);
        for (y = 0; y < h; y++) {
            for (x = 0; x < w; x++) {
                size_t di = (size_t)y * w + x;
                size_t si = (size_t)(y / 2u) * cw + (x / 2u);
                upl[di] = src[n + si];
                vpl[di] = src[n + (size_t)cw * chh + si];
                if (ch == 4u) apl[di] = src[n + 2u * (size_t)cw * chh + di];
            }
        }
        n1 = qpu_encode_planar444(ypl, upl, vpl, ch == 4u ? apl : NULL, w, h, enc, cap);
        if (ch == 4u) {
            if (qpu_decode_planar444(enc, n1, dy, du, dv, da, w, h) == raw_n) rt = 1;
        } else {
            if (qpu_decode_planar444(enc, n1, dy, du, dv, NULL, w, h) == raw_n) rt = 1;
        }
        if (rt) {
            rt = memcmp(dy, ypl, n) == 0 && memcmp(du, upl, n) == 0 && memcmp(dv, vpl, n) == 0 &&
                 (ch == 3u || memcmp(da, apl, n) == 0);
        }
        /* NV24 / AYUV-style view interchange: same stream as fast planar path */
        for (size_t i = 0; i < n; i++) {
            yv[i] = ypl[i];
            uv[2u * i] = upl[i];
            uv[2u * i + 1u] = vpl[i];
            if (ch == 4u) av[i] = apl[i];
        }
        memset(&v, 0, sizeof v); v.channels = (unsigned char)ch; v.model = QPU_MODEL_YUV444;
        v.plane[0] = yv; v.stride[0] = w; v.step[0] = 1u;
        v.plane[1] = uv; v.stride[1] = (size_t)w * 2u; v.step[1] = 2u;
        v.plane[2] = uv; v.stride[2] = (size_t)w * 2u; v.step[2] = 2u; v.offset[2] = 1u;
        if (ch == 4u) { v.plane[3] = av; v.stride[3] = w; v.step[3] = 1u; }
        n2 = qpu_encode_view(&v, w, h, enc2, cap);
        vok = n2 == n1 && memcmp(enc, enc2, n1) == 0;
        for (size_t i = 0; i < n; i++) {
            packed[i * ch] = ypl[i];
            packed[i * ch + 1u] = upl[i];
            packed[i * ch + 2u] = vpl[i];
            if (ch == 4u) packed[i * ch + 3u] = apl[i];
        }
        n3 = qpu_encode(packed, w, h, ch, enc3, cap);
        memset(&d, 0, sizeof d); d.width = w; d.height = h; d.channels = (unsigned char)ch; d.colorspace = QOI_SRGB;
        qp = qoi_encode(packed, &d, &qlen);
        qoi_n = (qp && qlen > 0) ? (size_t)qlen : 0u;
        free(qp);
        if (n1 == 0u || n2 == 0u || n3 == 0u || qoi_n == 0u || !rt || !vok) n_fail++;
        fprintf(out, "%s,%s,%u,%u,%zu,%zu,%zu,%.6f,%zu,%zu,%d,%d\n", id, layout, w, h, src_n, raw_n, n1,
                raw_n ? (double)n1 / (double)n : 0.0, qoi_n, n3, rt, vok);
        tot_src += src_n; tot_raw444 += raw_n; tot_stream += n1; tot_qoi += qoi_n; tot_rgb += n3;
        if (ch == 3u) { tot_raw_i += raw_n; tot_stream_i += n1; tot_qoi_i += qoi_n; }
        else { tot_raw_a += raw_n; tot_stream_a += n1; tot_qoi_a += qoi_n; }
        n_items++;
        free(src); free(ypl); free(upl); free(vpl); if (apl) free(apl);
        free(dy); free(du); free(dv); free(da); free(enc); free(enc2); free(enc3);
        free(yv); free(uv); free(av); free(packed);
    }
    fprintf(out, "TOTAL,,0,0,%llu,%llu,%llu,0,0,0,0,0\n", (unsigned long long)tot_src,
            (unsigned long long)tot_raw444, (unsigned long long)tot_stream);
    fclose(in); fclose(out);
    printf("real items=%d failures=%d src_bytes=%llu raw444=%llu stream=%llu (%.4f B/px) qoi_ref=%llu (%.4f B/px) qpu_rgb_ref=%llu\n",
           n_items, n_fail, (unsigned long long)tot_src, (unsigned long long)tot_raw444,
           (unsigned long long)tot_stream, tot_raw444 ? (double)tot_stream / (double)(tot_raw444 / 3u) : 0.0,
           (unsigned long long)tot_qoi, tot_raw444 ? (double)tot_qoi / (double)(tot_raw444 / 3u) : 0.0,
           (unsigned long long)tot_rgb);
    printf("real I444:  raw=%llu stream=%llu (%.4f B/px) qoi_ref=%llu\n", (unsigned long long)tot_raw_i,
           (unsigned long long)tot_stream_i, tot_raw_i ? (double)tot_stream_i / (double)(tot_raw_i / 3u) : 0.0,
           (unsigned long long)tot_qoi_i);
    printf("real YUVA444P: raw=%llu stream=%llu (%.4f B/px) qoi_ref=%llu\n", (unsigned long long)tot_raw_a,
           (unsigned long long)tot_stream_a, tot_raw_a ? (double)tot_stream_a / (double)(tot_raw_a / 4u) : 0.0,
           (unsigned long long)tot_qoi_a);
    return n_fail == 0 && n_items > 0 ? 0 : 1;
}

/* ---------- convert mode: I420 / YUVA420P raw -> tight I444 / YUVA444P raw ---------- */
static int cmd_convert(const char *src_path, const char *layout, uint32_t w, uint32_t h, const char *out_path) {
    size_t src_n, n = (size_t)w * h;
    unsigned ch = strcmp(layout, "yuva420p") == 0 ? 4u : 3u;
    uint32_t cw = (w + 1u) / 2u, chh = (h + 1u) / 2u, x, y;
    unsigned char *src = read_file(src_path, &src_n);
    unsigned char *out;
    FILE *f;
    if (!src) return 2;
    if (src_n != n + 2u * (size_t)cw * chh + (ch == 4u ? n : 0u)) {
        fprintf(stderr, "bad src size for %s\n", src_path); free(src); return 3;
    }
    out = (unsigned char *)malloc(n * ch);
    if (!out) { free(src); return 4; }
    memcpy(out, src, n);
    for (y = 0; y < h; y++) for (x = 0; x < w; x++) {
        size_t di = (size_t)y * w + x;
        size_t si = (size_t)(y / 2u) * cw + (x / 2u);
        out[n + di] = src[n + si];
        out[2u * n + di] = src[n + (size_t)cw * chh + si];
        if (ch == 4u) out[3u * n + di] = src[n + 2u * (size_t)cw * chh + di];
    }
    f = fopen(out_path, "wb");
    if (!f) { free(src); free(out); return 5; }
    if (fwrite(out, 1, n * ch, f) != n * ch) { fclose(f); free(src); free(out); return 6; }
    fclose(f);
    free(src); free(out);
    return 0;
}

int main(int argc, char **argv) {
    if (argc >= 2 && strcmp(argv[1], "time") == 0) {
        if (argc < 7) { fprintf(stderr, "usage: time raw444 w h ch out.csv [rounds] [target_ms] [warmup_ms] [cpu]\n"); return 2; }
        return cmd_time(argv[2], (uint32_t)strtoul(argv[3], NULL, 10), (uint32_t)strtoul(argv[4], NULL, 10),
                        (unsigned)strtoul(argv[5], NULL, 10), argv[6],
                        argc > 7 ? atoi(argv[7]) : 3, argc > 8 ? atol(argv[8]) : 80,
                        argc > 9 ? atol(argv[9]) : 20, argc > 10 ? atoi(argv[10]) : 11);
    }
    if (argc >= 7 && strcmp(argv[1], "convert") == 0) {
        return cmd_convert(argv[2], argv[3], (uint32_t)strtoul(argv[4], NULL, 10), (uint32_t)strtoul(argv[5], NULL, 10), argv[6]);
    }
    if (argc >= 4 && strcmp(argv[1], "real") == 0) return cmd_real(argv[2], argv[3]);
    fprintf(stderr, "usage: yuvbench time|real ...\n");
    return 2;
}
