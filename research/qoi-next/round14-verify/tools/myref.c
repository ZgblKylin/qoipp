/* Independent round14 verification driver; built against candidate and baseline headers. */
#define QOI_NEXT_IMPLEMENTATION
#include "qoi_next.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned long long raw_len(int f, unsigned long long w, unsigned long long h) {
    unsigned long long sx = (f == 2 || f == 3 || f == 4 || f == 5) ? 2ull : 1ull;
    unsigned long long sy = (f == 2 || f == 3) ? 2ull : 1ull;
    unsigned long long cw = (w + sx - 1ull) / sx, ch = (h + sy - 1ull) / sy;
    int alpha = (f == 1 || f == 3 || f == 5 || f == 7);
    if (f == 0) return w * h * 3ull;
    if (f == 1) return w * h * 4ull;
    return w * h + 2ull * cw * ch + (alpha ? w * h : 0ull);
}
static unsigned char *slurp(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb"); unsigned char *p; long sz;
    if (!f) return 0;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return 0; }
    sz = ftell(f); if (sz < 0) { fclose(f); return 0; }
    rewind(f); p = (unsigned char *)malloc((size_t)sz ? (size_t)sz : 1);
    if (p && sz && fread(p, 1, (size_t)sz, f) != (size_t)sz) { free(p); p = 0; }
    fclose(f); *n = (size_t)sz; return p;
}
static int dump(const char *path, const void *p, size_t n) {
    FILE *f = fopen(path, "wb"); if (!f) return 0;
    if (n && fwrite(p, 1, n, f) != n) { fclose(f); return 0; }
    return fclose(f) == 0;
}
int main(int argc, char **argv) {
    if (argc < 2) return 2;
    if (!strcmp(argv[1], "rawlen") && argc == 5) {
        int f = atoi(argv[2]); unsigned long long w = strtoull(argv[3], 0, 10), h = strtoull(argv[4], 0, 10);
        printf("%llu\n", raw_len(f, w, h)); return 0;
    }
    if (!strcmp(argv[1], "flags") && argc == 2) {
        for (unsigned f = 0; f < 256u; f++) {
            unsigned char h[7] = {'Q','N','C','2',(unsigned char)f,1,1};
            qoi_next_header hd; int r = qoi_next_parse_header(h, 7, &hd);
            if (r == QOI_NEXT_OK) printf("%02X fmt=%u flags=%u hsize=%zu\n", f, hd.format, hd.flags, hd.header_size);
        }
        return 0;
    }
    if (!strcmp(argv[1], "info") && argc == 3) {
        size_t n = 0; unsigned char *s = slurp(argv[2], &n); qoi_next_header hd; int r;
        if (!s) return 3;
        memset(&hd, 0, sizeof hd);
        r = qoi_next_parse_header(s, n, &hd);
        printf("status=%d width=%u height=%u format=%u flags=%u header_size=%zu\n", r, hd.width, hd.height, hd.format, hd.flags, hd.header_size);
        free(s); return 0;
    }
    if (!strcmp(argv[1], "encode") && argc == 7) {
        uint32_t fmt = (uint32_t)atoi(argv[2]); unsigned w = (unsigned)strtoul(argv[3], 0, 10), h = (unsigned)strtoul(argv[4], 0, 10);
        size_t rn = 0, sn = 0; unsigned char *raw = slurp(argv[5], &rn), *out = 0; qoi_next_desc d; int r;
        if (!raw) return 3;
        if (rn != (size_t)raw_len((int)fmt, w, h)) { free(raw); fprintf(stderr, "raw size mismatch\n"); return 4; }
        memset(&d, 0, sizeof d); d.width = w; d.height = h; d.format = fmt;
        if (fmt == 3u || fmt == 5u || fmt == 7u) d.flags = QOI_NEXT_ROW_RUN;
        r = qoi_next_encode(raw, &d, &out, &sn); free(raw);
        if (r != QOI_NEXT_OK) { fprintf(stderr, "encode status=%d\n", r); return r > 0 && r < 100 ? r : 1; }
        if (!dump(argv[6], out, sn)) { free(out); return 5; }
        printf("OK encode fmt=%u w=%u h=%u bytes=%zu\n", fmt, w, h, sn); free(out); return 0;
    }
    if (!strcmp(argv[1], "decode") && (argc == 4 || argc == 5)) {
        size_t sn = 0; unsigned char *s = slurp(argv[2], &sn); void *out = 0; qoi_next_desc d;
        uint32_t want = QOI_NEXT_KEEP; int r;
        if (!s) return 3;
        if (argc == 5) want = (uint32_t)atoi(argv[4]);
        memset(&d, 0, sizeof d);
        r = qoi_next_decode(s, sn, &d, want, &out); free(s);
        if (r != QOI_NEXT_OK) { fprintf(stderr, "decode status=%d\n", r); return r > 0 && r < 100 ? r : 1; }
        if (d.format > 7u) { free(out); return 6; }
        if (!dump(argv[3], out, (size_t)raw_len((int)d.format, d.width, d.height))) { free(out); return 5; }
        printf("OK decode fmt=%u flags=%u w=%u h=%u bytes=%llu\n", d.format, d.flags, d.width, d.height, raw_len((int)d.format, d.width, d.height));
        free(out); return 0;
    }
    if (!strcmp(argv[1], "rt") && argc == 7) {
        uint32_t fmt = (uint32_t)atoi(argv[2]); unsigned w = (unsigned)strtoul(argv[3], 0, 10), h = (unsigned)strtoul(argv[4], 0, 10);
        size_t rn = 0, sn = 0; unsigned char *raw = slurp(argv[5], &rn), *s = 0; void *out1 = 0, *out2 = 0;
        qoi_next_desc d, dd, d2; int r; unsigned wantflags = (fmt == 3u || fmt == 5u || fmt == 7u) ? QOI_NEXT_ROW_RUN : 0u;
        if (!raw) return 3;
        if (rn != (size_t)raw_len((int)fmt, w, h)) { free(raw); fprintf(stderr, "raw size mismatch\n"); return 4; }
        memset(&d, 0, sizeof d); d.width = w; d.height = h; d.format = fmt; d.flags = wantflags;
        r = qoi_next_encode(raw, &d, &s, &sn);
        if (r != QOI_NEXT_OK) { fprintf(stderr, "encode status=%d\n", r); free(raw); return 4; }
        if (!dump(argv[6], s, sn)) { free(raw); free(s); return 5; }
        memset(&dd, 0, sizeof dd);
        r = qoi_next_decode(s, sn, &dd, QOI_NEXT_KEEP, &out1);
        if (r != QOI_NEXT_OK) { fprintf(stderr, "decode KEEP status=%d\n", r); free(raw); free(s); return 6; }
        if (dd.width != w || dd.height != h || dd.format != fmt || dd.flags != wantflags ||
            (size_t)raw_len((int)fmt, w, h) != rn || memcmp(raw, out1, rn) != 0) {
            fprintf(stderr, "rt mismatch fmt=%u w=%u h=%u desc=%u,%u,%u,%u\n", fmt, w, h, dd.width, dd.height, dd.format, dd.flags);
            free(raw); free(s); free(out1); return 7;
        }
        memset(&d2, 0, sizeof d2);
        r = qoi_next_decode(s, sn, &d2, fmt, &out2);
        if (r != QOI_NEXT_OK || memcmp(raw, out2, rn) != 0 || d2.format != fmt || d2.width != w || d2.height != h || d2.flags != wantflags) {
            fprintf(stderr, "rt native-format decode failed status=%d\n", r); free(raw); free(s); free(out1); free(out2); return 8;
        }
        printf("OK rt fmt=%u w=%u h=%u flags=%u raw=%zu bytes=%zu\n", fmt, w, h, wantflags, rn, sn);
        free(raw); free(s); free(out1); free(out2); return 0;
    }
    fprintf(stderr, "usage: myref rawlen|flags|info|encode|decode|rt ...\n"); return 2;
}
