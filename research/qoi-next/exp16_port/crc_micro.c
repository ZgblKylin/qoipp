/* CRC/checksum kernel microbenchmark (C99 + Linux perf_event_open; host x86-64 only).
 * Usage: crc_micro streams.tsv [target_ms]
 * streams.tsv: item<TAB>stream_bytes<TAB>raw_bytes<TAB>path
 * Pins to CPU13 (override KC_CPU). Non-final screening only.
 */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <time.h>
#include <sched.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/syscall.h>
#include <linux/perf_event.h>
#include "crc_kernels.h"

typedef struct { uint8_t *p; size_t n; uint64_t raw; } Stream;
typedef uint32_t (*fn_t)(const uint8_t *, size_t);

static int fd_ins = -1, fd_cyc = -1;
static int open_one(uint32_t config) {
    struct perf_event_attr a;
    memset(&a, 0, sizeof a);
    a.type = PERF_TYPE_HARDWARE; a.size = (uint32_t)sizeof a; a.config = config;
    a.exclude_kernel = 1; a.exclude_hv = 1;
    return (int)syscall(__NR_perf_event_open, &a, 0, -1, -1, 0);
}
static uint64_t now_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC_RAW, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}
static void bench(const char *name, fn_t f, const Stream *ss, size_t ns, uint64_t total_stream, uint64_t total_raw, uint64_t target_ns) {
    uint64_t t0, t1, ins = 0, cyc = 0, bytes, passes = 0;
    size_t i; uint32_t acc = 0;
    volatile uint32_t sink;
    int k;
    for (k = 0; k < 2; k++) for (i = 0; i < ns; i++) acc ^= f(ss[i].p, ss[i].n);
    if (fd_ins >= 0) { ioctl(fd_ins, PERF_EVENT_IOC_RESET, 0); ioctl(fd_cyc, PERF_EVENT_IOC_RESET, 0); ioctl(fd_ins, PERF_EVENT_IOC_ENABLE, 0); ioctl(fd_cyc, PERF_EVENT_IOC_ENABLE, 0); }
    t0 = now_ns();
    do {
        for (i = 0; i < ns; i++) acc ^= f(ss[i].p, ss[i].n);
        passes++;
        t1 = now_ns();
    } while (t1 - t0 < target_ns);
    if (fd_ins >= 0) {
        uint64_t a = 0, b = 0;
        ioctl(fd_ins, PERF_EVENT_IOC_DISABLE, 0); ioctl(fd_cyc, PERF_EVENT_IOC_DISABLE, 0);
        if (read(fd_ins, &a, sizeof a) == (ssize_t)sizeof a && read(fd_cyc, &b, sizeof b) == (ssize_t)sizeof b) { ins = a; cyc = b; }
    }
    sink = acc; (void)sink;
    bytes = passes * total_stream;
    printf("%s passes=%llu stream_bytes=%llu raw_bytes=%llu seconds=%.4f digest=%08x",
           name, (unsigned long long)passes, (unsigned long long)total_stream,
           (unsigned long long)total_raw, (double)(t1 - t0) / 1e9, (unsigned)acc);
    printf(" ns_per_streamB=%.4f MBps_stream=%.1f", (double)(t1 - t0) / (double)bytes, (double)bytes * 1000.0 / (double)(t1 - t0));
    if (fd_ins >= 0) printf(" instr_per_streamB=%.4f cycles_per_streamB=%.4f instr_per_rawB=%.4f cycles_per_rawB=%.4f",
                            (double)ins / (double)bytes, (double)cyc / (double)bytes,
                            (double)ins / ((double)passes * (double)total_raw), (double)cyc / ((double)passes * (double)total_raw));
    else printf(" hw_counters=UNAVAILABLE");
    printf("\n");
}

int main(int argc, char **argv) {
    FILE *f; char line[4096];
    Stream *ss = NULL; size_t ns = 0, cap = 0;
    uint64_t total_stream = 0, total_raw = 0;
    const char *tsv = argc > 1 ? argv[1] : "bin/qoi-next-research/build-exp16-port/streams/streams.tsv";
    uint64_t target_ns = (uint64_t)(argc > 2 ? atol(argv[2]) : 300) * 1000000ull;
    const char *cpu_s = getenv("KC_CPU");
    int cpu = cpu_s ? atoi(cpu_s) : 13;
    cpu_set_t set;
    CPU_ZERO(&set);
    CPU_SET(cpu, &set);
    if (sched_setaffinity(0, sizeof set, &set) != 0) fprintf(stderr, "affinity cpu %d failed\n", cpu);
    f = fopen(tsv, "rb");
    if (!f) { fprintf(stderr, "cannot open %s\n", tsv); return 2; }
    while (fgets(line, sizeof line, f)) {
        char item[512], path[3000]; unsigned long long sb, rb;
        FILE *sf; long sz; uint8_t *p;
        if (sscanf(line, "%511[^\t]\t%llu\t%llu\t%2999[^\r\n]", item, &sb, &rb, path) != 4) continue;
        sf = fopen(path, "rb");
        if (!sf) { fprintf(stderr, "cannot open stream %s\n", path); return 2; }
        fseek(sf, 0, SEEK_END); sz = ftell(sf); fseek(sf, 0, SEEK_SET);
        if (sz < 0 || (unsigned long long)sz != sb) { fprintf(stderr, "size mismatch %s\n", item); return 2; }
        p = (uint8_t *)malloc((size_t)sz ? (size_t)sz : 1u);
        if (!p || (sz && fread(p, 1, (size_t)sz, sf) != (size_t)sz)) { fprintf(stderr, "read fail %s\n", item); return 2; }
        fclose(sf);
        if (ns == cap) { cap = cap ? cap * 2 : 32; ss = (Stream *)realloc(ss, cap * sizeof *ss); if (!ss) return 3; }
        ss[ns].p = p; ss[ns].n = (size_t)sz; ss[ns].raw = rb; ns++;
        total_stream += sb; total_raw += rb;
    }
    fclose(f);
    printf("streams=%zu total_stream_bytes=%llu total_raw_bytes=%llu cpu=%d target_ms=%llu\n", ns,
           (unsigned long long)total_stream, (unsigned long long)total_raw, sched_getcpu(), (unsigned long long)(target_ns / 1000000ull));
    kc_init();
    fd_ins = open_one(PERF_COUNT_HW_INSTRUCTIONS);
    fd_cyc = open_one(PERF_COUNT_HW_CPU_CYCLES);
    printf("perf_event_open: instructions_fd=%d cycles_fd=%d available=%d\n", fd_ins, fd_cyc, (fd_ins >= 0 && fd_cyc >= 0) ? 1 : 0);
    bench("crc_serial", kc_crc32_serial, ss, ns, total_stream, total_raw, target_ns);
    bench("crc_slice4", kc_crc32_slice4, ss, ns, total_stream, total_raw, target_ns);
    bench("crc_slice8", kc_crc32_slice8, ss, ns, total_stream, total_raw, target_ns);
    bench("swar4", kc_swar_sum, ss, ns, total_stream, total_raw, target_ns);
    return 0;
}
