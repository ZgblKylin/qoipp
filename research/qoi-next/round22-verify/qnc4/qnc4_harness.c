/* qnc4_harness.c - spec22 QNC4 cross-check harness for c99ref21_yuv/qoi_yuv.h (verification only). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#define QOI_NEXT_IMPLEMENTATION
#include "qoi_yuv.h"

static const char *errname(int c) {
    switch (c) {
    case QOI_NEXT_OK: return "OK"; case QOI_NEXT_ERR_ARG: return "ARG"; case QOI_NEXT_ERR_MAGIC: return "MAGIC";
    case QOI_NEXT_ERR_LEGACY: return "LEGACY"; case QOI_NEXT_ERR_FLAGS: return "FLAGS";
    case QOI_NEXT_ERR_UNSUPPORTED: return "UNSUPPORTED"; case QOI_NEXT_ERR_GRAMMAR: return "GRAMMAR";
    case QOI_NEXT_ERR_LIMIT: return "LIMIT"; case QOI_NEXT_ERR_DIMENSIONS: return "DIMENSIONS";
    case QOI_NEXT_ERR_TRUNCATED: return "TRUNCATED"; case QOI_NEXT_ERR_TRAILING: return "TRAILING";
    case QOI_NEXT_ERR_PADDING: return "PADDING"; case QOI_NEXT_ERR_CRC: return "CRC";
    case QOI_NEXT_ERR_BITS: return "BITS"; case QOI_NEXT_ERR_PREFIX: return "PREFIX";
    case QOI_NEXT_ERR_RUN: return "RUN"; case QOI_NEXT_ERR_CAPACITY: return "CAPACITY";
    default: return "UNKNOWN";
    }
}
static uint64_t fnv64(const unsigned char *p, size_t n) {
    uint64_t h = 0xcbf29ce484222325ULL; size_t i;
    for (i = 0; i < n; i++) { h ^= (uint64_t)p[i]; h *= 0x100000001b3ULL; }
    return h;
}
static unsigned char *rd_all(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb"); long sz; unsigned char *b;
    if (!f) return 0;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return 0; }
    sz = ftell(f); if (sz < 0) { fclose(f); return 0; }
    if (fseek(f, 0, SEEK_SET) != 0) { fclose(f); return 0; }
    b = (unsigned char *)malloc((size_t)sz ? (size_t)sz : 1u);
    if (!b) { fclose(f); return 0; }
    if (sz > 0 && fread(b, 1, (size_t)sz, f) != (size_t)sz) { free(b); fclose(f); return 0; }
    fclose(f); *n = (size_t)sz; return b;
}
static int wr_all(const char *path, const unsigned char *b, size_t n) {
    FILE *f = fopen(path, "wb"); int ok;
    if (!f) return 0;
    ok = n ? (fwrite(b, 1, n, f) == n) : 1;
    fclose(f); return ok;
}
static int raw_size_of(unsigned fmt, uint32_t w, uint32_t h, uint64_t *out) {
    uint64_t cw = ((uint64_t)w + 1u) / 2u, ch, n; int alpha;
    if (fmt != 0x01u && fmt != 0x15u && fmt != 0x41u && fmt != 0x55u) return 0;
    alpha = fmt == 0x15u || fmt == 0x55u;
    ch = (fmt == 0x41u || fmt == 0x55u) ? h : ((uint64_t)h + 1u) / 2u;
    n = (uint64_t)w * h + 2u * cw * ch + (alpha ? (uint64_t)w * h : 0u);
    *out = n; return 1;
}
static int fmt_enum(unsigned fmt) {
    switch (fmt) { case 0x01u: return 2; case 0x15u: return 3; case 0x41u: return 4; case 0x55u: return 5; default: return -1; }
}
static uint32_t rd32(const unsigned char *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static int too_big(const unsigned char *b, size_t len) {
    uint64_t raw;
    if (len < 14u || memcmp(b, "QNC4", 4) != 0) return 0;
    if (b[5] != 0) return 0;
    {
        uint32_t w = rd32(b + 6), h = rd32(b + 10);
        if (w == 0u || h == 0u || w > 65535u || h > 65535u) return 0;
    }
    if (!raw_size_of(b[4], rd32(b + 6), rd32(b + 10), &raw)) return 0;
    return raw > 16ULL * 1024ULL * 1024ULL;
}
int main(int argc, char **argv) {
    if (argc < 2) return 2;
    if (!strcmp(argv[1], "enc") && argc == 8) {
        unsigned fmt = (unsigned)strtoul(argv[2], 0, 0), w = (unsigned)strtoul(argv[3], 0, 10), h = (unsigned)strtoul(argv[4], 0, 10);
        unsigned fl = (unsigned)strtoul(argv[5], 0, 0);
        size_t n, rsize = 0; unsigned char *in = rd_all(argv[6], &n), *stream = 0;
        size_t out_size = 0; qoi_next_desc d; int fi, r; uint64_t raw = 0;
        if (!in) { printf("ERR read\n"); return 1; }
        fi = fmt_enum(fmt); if (fi < 0 || !raw_size_of(fmt, w, h, &raw)) { free(in); printf("ERR fmt\n"); return 1; }
        rsize = (size_t)raw;
        memset(&d, 0, sizeof d); d.width = w; d.height = h; d.format = (uint32_t)fi; d.colorspace = 0; d.flags = fl;
        r = qoi_next_encode(in, &d, &stream, &out_size);
        if (r != QOI_NEXT_OK) { free(in); printf("ERR %s\n", errname(r)); return 1; }
        if (n != rsize) { free(in); free(stream); printf("ERR rawsize %zu %zu\n", n, rsize); return 1; }
        if (!wr_all(argv[7], stream, out_size)) { free(in); free(stream); printf("ERR write\n"); return 1; }
        printf("OK %zu\n", out_size);
        free(in); free(stream);
        return 0;
    }
    if (!strcmp(argv[1], "dec") && argc == 4) {
        size_t n; unsigned char *data = rd_all(argv[2], &n), *pix = 0; qoi_next_desc d; int r;
        uint64_t raw = 0;
        if (!data) { printf("ERR read\n"); return 1; }
        r = qoi_next_decode(data, n, &d, QOI_NEXT_KEEP, (void **)&pix);
        if (r != QOI_NEXT_OK) { free(data); printf("ERR %s\n", errname(r)); return 1; }
        if (!raw_size_of(d.format == 2u ? 0x01u : d.format == 3u ? 0x15u : d.format == 4u ? 0x41u : 0x55u, d.width, d.height, &raw)) { free(data); free(pix); printf("ERR raws\n"); return 1; }
        if (!wr_all(argv[3], pix, (size_t)raw)) { printf("ERR write\n"); free(data); free(pix); return 1; }
        printf("OK %lu %016llx\n", (unsigned long)raw, (unsigned long long)fnv64(pix, (size_t)raw));
        free(data); free(pix);
        return 0;
    }
    if (!strcmp(argv[1], "decfuzz") && argc == 4) {
        FILE *f = fopen(argv[2], "rb"); FILE *o = fopen(argv[3], "wb"); unsigned idx = 0;
        if (!f || !o) return 2;
        for (;;) {
            uint32_t len; unsigned char *b;
            if (fread(&len, 4, 1, f) != 1) break;
            if (len > (16u << 20)) break;
            b = (unsigned char *)malloc(len ? len : 1u);
            if (!b) break;
            if (len && fread(b, 1, len, f) != len) { free(b); break; }
            if (too_big(b, len)) fprintf(o, "%u SKIP\n", idx);
            else {
                qoi_next_desc d; unsigned char *pix = 0; int r = qoi_next_decode(b, len, &d, QOI_NEXT_KEEP, (void **)&pix);
                if (r == QOI_NEXT_OK) {
                    uint64_t raw = 0;
                    raw_size_of(d.format == 2u ? 0x01u : d.format == 3u ? 0x15u : d.format == 4u ? 0x41u : 0x55u, d.width, d.height, &raw);
                    fprintf(o, "%u OK %lu %016llx\n", idx, (unsigned long)raw, (unsigned long long)fnv64(pix, (size_t)raw));
                    free(pix);
                } else {
                    if (r == QOI_NEXT_ERR_CAPACITY) fprintf(o, "%u SKIP\n", idx);
                    else fprintf(o, "%u ERR %s\n", idx, errname(r));
                }
            }
            free(b); idx++;
        }
        fclose(f); fclose(o);
        return 0;
    }
    fprintf(stderr, "unknown command\n");
    return 2;
}