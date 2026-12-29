/* C99 benchmark. Input (space separated) on stdin: id class layout w h path.
 * Use the upstream native blocks, including edge replication, outside timing.
 * Never convert RGB to YUV. Keep a separate compressed buffer per codec. */
#define _POSIX_C_SOURCE 200809L
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <time.h>
#endif

static unsigned char *arena;
static size_t capacity;
#define QOI_MALLOC(n) ((size_t)(n) <= capacity ? arena : NULL)
#define QOI_FREE(p) ((void)(p))
#define QOI_IMPLEMENTATION
#define QOI_NO_STDIO
#include "qoi.h"

#define QOY_MALLOC QOI_MALLOC
#define QOY_FREE QOI_FREE
#define QOY_IMPLEMENTATION
#define QOY_NO_STDIO
#include "qoy.h"

#ifdef HAVE_LZ4
#include <lz4.h>
#endif

#ifdef HAVE_NEXT
#include "qoi_next.h"
#endif
#ifdef HAVE_PREVIOUS
/* Built with the same API in a separate translation unit. */
size_t prev_encode_into(void *, size_t, const void *, size_t, const qoi_next_desc *);
int prev_decode_into(void *, size_t, const void *, size_t, qoi_next_desc *, int);
#endif

typedef unsigned char byte;
typedef struct {
    const char *name;
    int fmt, alpha, semi;
} layout;

static const layout layouts[] = {
    {"rgb24", 3, 0, 0}, {"rgba32", 4, 1, 0},
    {"i420", 0xd0, 0, 0}, {"yuva420p", 0xd4, 1, 0},
    {"nv12", 0xb0, 0, 1}, {"nv12a", 0xb4, 1, 1}
};

static void check(int ok, const char *what) {
    if (!ok) {
        fprintf(stderr, "error: %s\n", what);
        exit(1);
    }
}

static void *allocate(size_t len) {
    void *p = calloc(1, len);
    check(p != NULL, "allocation");
    return p;
}

static double now(void) {
#ifdef _WIN32
    static LARGE_INTEGER frequency;
    LARGE_INTEGER ticks;
    if (!frequency.QuadPart) check(QueryPerformanceFrequency(&frequency), "timer frequency");
    check(QueryPerformanceCounter(&ticks), "timer");
    return (double)ticks.QuadPart / frequency.QuadPart;
#else
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec * 1e-9;
#endif
}

static int order(const void *a, const void *b) {
    double diff = *(const double *)a - *(const double *)b;
    return (diff > 0) - (diff < 0);
}

static void native_blocks(byte *dst, const byte *src, unsigned w, unsigned h, layout l) {
    unsigned cw = (w+1)/2, ch = (h+1)/2;
    const byte *u = src + w*h, *v = u + (l.semi ? 1 : cw*ch), *a = u + 2*cw*ch;
    for (unsigned y = 0; y < h; y += 2) {
        for (unsigned x = 0; x < w; x += 2) {
            unsigned c = (y/2*cw + x/2) * (1+l.semi);
            for (unsigned i = 0; i < 4; i++) {
                unsigned px = x + ((i>>1) && x+1 < w);
                unsigned py = y + ((i & 1) && y+1 < h);
                dst[i] = src[py*w+px];
                if (l.alpha) dst[6+i] = a[py*w+px];
            }
            dst[4] = u[c];
            dst[5] = v[c];
            dst += l.alpha ? 10 : 6;
        }
    }
}

enum codec { upstream, lz4, previous, next };
typedef struct {
    enum codec id;
    const char *name;
    byte *src, *encoded, *decoded;
    size_t size, bound, len;
    double enc[101], dec[101];
} run;

static size_t encode(run *r, unsigned w, unsigned h, layout l) {
    int n = 0;
    if (r->id == upstream) {
        arena = r->encoded;
        capacity = r->bound;
        if (l.fmt < 128) {
            qoi_desc d = {w, h, 3+l.alpha, 0};
            if (!qoi_encode(r->src, &d, &n)) return 0;
        } else {
            qoy_desc d = {w, h, 3+l.alpha, 0};
            if (!qoy_encode(r->src, &d, &n, d.channels, QOY_FORMAT_YCBCR420A)) return 0;
        }
        return n;
    }
#ifdef HAVE_LZ4
    if (r->id == lz4)
        return LZ4_compress_fast((const char *)r->src, (char *)r->encoded, r->size, r->bound, 1);
#endif
#ifdef HAVE_NEXT
    qoi_next_desc d = {w, h, l.fmt, 0};
#ifdef HAVE_PREVIOUS
    if (r->id == previous)
        return prev_encode_into(r->encoded, r->bound, r->src, r->size, &d);
#endif
    return qoi_next_encode_into(r->encoded, r->bound, r->src, r->size, &d);
#else
    return 0;
#endif
}

static int decode(run *r, layout l) {
    if (r->id == upstream) {
        arena = r->decoded;
        capacity = r->size + 4;
        if (l.fmt < 128) {
            qoi_desc d;
            return qoi_decode(r->encoded, r->len, &d, 3+l.alpha) == arena;
        } else {
            qoy_desc d;
            return qoy_decode(r->encoded, r->len, &d, 3+l.alpha, QOY_FORMAT_YCBCR420A) == arena;
        }
    }
#ifdef HAVE_LZ4
    if (r->id == lz4)
        return LZ4_decompress_safe((const char *)r->encoded, (char *)r->decoded,
                                   r->len, r->size) == (int)r->size;
#endif
#ifdef HAVE_NEXT
    qoi_next_desc d;
#ifdef HAVE_PREVIOUS
    if (r->id == previous)
        return prev_decode_into(r->decoded, r->size, r->encoded, r->len, &d, l.fmt);
#endif
    return qoi_next_decode_into(r->decoded, r->size, r->encoded, r->len, &d, l.fmt);
#else
    return 0;
#endif
}

static void measure(const char *id, const char *group, layout l,
                    unsigned w, unsigned h, const char *path, int samples) {
    size_t pixels = (size_t)w*h, chroma = (size_t)((w+1)/2)*((h+1)/2);
    size_t size = pixels*(3+l.alpha);
    if (l.fmt >= 128) size = pixels*(1+l.alpha) + 2*chroma;
    byte *src = allocate(size);
    FILE *f = fopen(path, "rb");
    check(f && fread(src, 1, size, f) == size && fgetc(f) == EOF, path);
    fclose(f);
    run runs[] = {
#ifndef SKIP_UPSTREAM
        {.id = upstream, .name = "upstream"},
#endif
#ifdef HAVE_LZ4
        {.id = lz4, .name = "lz4"},
#endif
#ifdef HAVE_PREVIOUS
        {.id = previous, .name = "previous"},
#endif
#ifdef HAVE_NEXT
        {.id = next, .name = "next"},
#endif
    };
    int count = sizeof runs / sizeof runs[0], passes = 1;
    run *slots[sizeof runs / sizeof runs[0]];
    for (int i = 0; i < count; i++) {
        run *r = runs+i;
        slots[i] = r;
        r->src = src;
        r->size = size;
        if (r->id == upstream && l.fmt >= 128) {
            r->size = chroma*(l.alpha ? 10 : 6);
            r->src = allocate(r->size+4);
            native_blocks(r->src, src, w, h, l);
        }
        r->bound = r->size * 2 + 1024;
        r->encoded = allocate(r->bound);
        r->decoded = allocate(r->size + 4);
        r->len = encode(r, w, h, l);
        check(r->len > 0 && r->len <= r->bound && decode(r, l), path);
        check(!memcmp(r->src, r->decoded, r->size), r->name);
#ifdef CHECK_IDENTICAL
        if (r->id == next) {
            check(i && runs[i-1].id == previous && r->len == runs[i-1].len &&
                  !memcmp(r->encoded, runs[i-1].encoded, r->len), path);
        }
#endif
    }
#if defined(HAVE_PREVIOUS) && defined(HAVE_NEXT)
    /* The two QOI Next versions have identical input and buffer bounds.
     * Alternate AB/BA and BA/AB between samples. Each version gets the
     * same two schedule positions and buffers before taking medians. */
    check(runs[count-2].id == previous && runs[count-1].id == next &&
          runs[count-2].bound == runs[count-1].bound, "matched pair");
    passes = 2;
#endif
    int loops = (int)(262144 / size) + 1;
    for (int k = 0; k < samples; k++) {
        for (int pass = 0; pass < passes; pass++) {
            if (pass) {
                run *a = slots[count-2], *b = slots[count-1];
                byte *encoded = a->encoded, *decoded = a->decoded;
                a->encoded = b->encoded;
                a->decoded = b->decoded;
                b->encoded = encoded;
                b->decoded = decoded;
                slots[count-2] = b;
                slots[count-1] = a;
            }
            for (int j = 0; j < count; j++) {
                run *r = slots[(j+k)%count];
                double a = now();
                for (int i = 0; i < loops; i++)
                    check(encode(r, w, h, l) == r->len, "unstable size");
                double b = now();
                for (int i = 0; i < loops; i++) check(decode(r, l), "decode");
                double c = now();
                r->enc[k] += (b-a)*1e9/(loops*passes);
                r->dec[k] += (c-b)*1e9/(loops*passes);
            }
        }
    }
    for (int i = 0; i < count; i++) {
        run *r = runs+i;
        check(!memcmp(r->src, r->decoded, r->size), path);
        qsort(r->enc, samples, sizeof(double), order);
        qsort(r->dec, samples, sizeof(double), order);
        printf("%s,%s,%s,%u,%u,%zu,%s,%zu,%.1f,%.1f\n", id, group, l.name, w, h,
               size, r->name, r->len, r->enc[samples/2], r->dec[samples/2]);
        if (r->src != src) free(r->src);
        free(r->encoded);
        free(r->decoded);
    }
    fflush(stdout);
    free(src);
}

int main(int argc, char **argv) {
    int samples = argc == 2 ? atoi(argv[1]) : 7;
    check(samples >= 1 && samples <= 101 && (samples & 1), "expected odd sample count 1..101");
    char id[128], group[128], name[32], path[1024];
    unsigned w, h;
    puts("id,category,layout,w,h,raw,codec,bytes,encode_ns,decode_ns");
    int n;
    while ((n = scanf("%127s%127s%31s%u%u%1023s", id, group, name, &w, &h, path)) == 6) {
        size_t i = 0;
        while (i < sizeof layouts / sizeof *layouts && strcmp(name, layouts[i].name)) i++;
        check(i < sizeof layouts / sizeof *layouts && w && h &&
              (uint64_t)w*h <= 100000000, "unsupported benchmark case");
        measure(id, group, layouts[i], w, h, path, samples);
    }
    check(n == EOF && !ferror(stdin), "bad manifest");
    return 0;
}
