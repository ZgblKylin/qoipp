/* Minimal CLI used to cross-check geom13 prototype against c99ref12 baseline. */
#define QOI_NEXT_IMPLEMENTATION
#include "qoi_next.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint64_t raw_size(unsigned fmt, uint32_t w, uint32_t h) {
    uint64_t cw, ch;
    uint32_t sx = (fmt == 2u || fmt == 3u || fmt == 4u || fmt == 5u) ? 2u : 1u;
    uint32_t sy = (fmt == 2u || fmt == 3u) ? 2u : 1u;
    if (fmt < 2u) return (uint64_t)w * h * (fmt == 1u ? 4u : 3u);
    cw = ((uint64_t)w + sx - 1u) / sx;
    ch = ((uint64_t)h + sy - 1u) / sy;
    return (uint64_t)w * h + 2u * cw * ch + ((fmt == 3u || fmt == 5u || fmt == 7u) ? (uint64_t)w * h : 0u);
}

static unsigned char *read_file(const char *path, size_t *len) {
    FILE *f = fopen(path, "rb");
    unsigned char *p;
    long n;
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    n = ftell(f);
    if (n < 0 || fseek(f, 0, SEEK_SET) != 0) { fclose(f); return NULL; }
    p = (unsigned char *)malloc((size_t)n ? (size_t)n : 1u);
    if (!p) { fclose(f); return NULL; }
    if (n && fread(p, 1, (size_t)n, f) != (size_t)n) { free(p); fclose(f); return NULL; }
    fclose(f);
    *len = (size_t)n;
    return p;
}

static int write_file(const char *path, const void *p, size_t n) {
    FILE *f = fopen(path, "wb");
    if (!f) return 0;
    if (n && fwrite(p, 1, n, f) != n) { fclose(f); return 0; }
    return fclose(f) == 0;
}

int main(int argc, char **argv) {
    if (argc >= 2 && strcmp(argv[1], "flags") == 0) {
        for (unsigned f = 0; f < 256u; f++) {
            unsigned char h[7] = {'Q', 'N', 'C', '2', (unsigned char)f, 1, 1};
            qoi_next_header hd;
            int r = qoi_next_parse_header(h, 7, &hd);
            if (r == QOI_NEXT_OK) printf("%02X OK fmt=%u flags=%u\n", f, hd.format, hd.flags);
        }
        return 0;
    }
    if (argc == 8 && strcmp(argv[1], "encode") == 0) {
        unsigned fmt = (unsigned)strtoul(argv[2], NULL, 0);
        uint32_t w = (uint32_t)strtoul(argv[3], NULL, 0), h = (uint32_t)strtoul(argv[4], NULL, 0);
        uint32_t fl = (uint32_t)strtoul(argv[5], NULL, 0);
        size_t n = 0, sz = 0;
        unsigned char *raw = read_file(argv[6], &n), *st = NULL;
        qoi_next_desc d;
        int r;
        if (!raw || n != (size_t)raw_size(fmt, w, h)) { free(raw); printf("r=arg\n"); return 1; }
        memset(&d, 0, sizeof d); d.width = w; d.height = h; d.format = fmt; d.flags = fl;
        r = qoi_next_encode(raw, &d, &st, &sz);
        if (r == QOI_NEXT_OK && !write_file(argv[7], st, sz)) r = -1;
        printf("r=%d bytes=%zu\n", r, r == QOI_NEXT_OK ? sz : (size_t)0);
        free(raw); free(st);
        return r == QOI_NEXT_OK ? 0 : (r > 0 && r < 100 ? r : 1);
    }
    if (argc == 4 && strcmp(argv[1], "decode") == 0) {
        size_t n = 0;
        unsigned char *st = read_file(argv[2], &n), *out = NULL;
        qoi_next_desc d;
        int r;
        if (!st) { printf("r=arg\n"); return 1; }
        memset(&d, 0, sizeof d);
        r = qoi_next_decode(st, n, &d, QOI_NEXT_KEEP, (void **)&out);
        if (r == QOI_NEXT_OK) {
            uint64_t rs = raw_size(d.format, d.width, d.height);
            if (!write_file(argv[3], out, (size_t)rs)) r = -1;
        }
        printf("r=%d fmt=%u w=%u h=%u flags=%u\n", r, d.format, d.width, d.height, d.flags);
        free(st); free(out);
        return r == QOI_NEXT_OK ? 0 : (r > 0 && r < 100 ? r : 1);
    }
    fprintf(stderr, "usage: cli flags | cli encode fmt w h flags raw out | cli decode stream out\n");
    return 2;
}
