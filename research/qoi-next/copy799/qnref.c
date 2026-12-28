/* qnref.c - optional whole-image CLI for the c99ref12 reference core (not counted in the core budget). */
#define QOI_NEXT_IMPLEMENTATION
#include "qoi_next.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int parse_fmt(const char *s, uint32_t *f) {
    if (!strcmp(s, "rgb")) *f = QOI_NEXT_RGB;
    else if (!strcmp(s, "rgba")) *f = QOI_NEXT_RGBA;
    else if (!strcmp(s, "i420")) *f = QOI_NEXT_I420;
    else if (!strcmp(s, "yuva") || !strcmp(s, "yuvar")) *f = QOI_NEXT_YUVA420P;
    else return 0;
    return 1;
}
static unsigned long long raw_bytes(uint32_t f, uint32_t w, uint32_t h) {
    unsigned long long cw = (w + 1ull) / 2, ch = (h + 1ull) / 2;
    if (f == QOI_NEXT_RGB) return (unsigned long long)w * h * 3;
    if (f == QOI_NEXT_RGBA) return (unsigned long long)w * h * 4;
    if (f == QOI_NEXT_I420) return (unsigned long long)w * h + 2ull * cw * ch;
    return 2ull * (unsigned long long)w * h + 2ull * cw * ch;
}
static unsigned char *slurp(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb");
    unsigned char *p;
    long sz;
    if (!f) return 0;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return 0; }
    sz = ftell(f);
    if (sz < 0) { fclose(f); return 0; }
    rewind(f);
    p = (unsigned char *)malloc((size_t)sz ? (size_t)sz : 1);
    if (p && sz && fread(p, 1, (size_t)sz, f) != (size_t)sz) { free(p); p = 0; }
    fclose(f);
    *n = (size_t)sz;
    return p;
}
static int dump(const char *path, const void *p, size_t n) {
    FILE *f = fopen(path, "wb");
    if (!f) return 0;
    if (n && fwrite(p, 1, n, f) != n) { fclose(f); return 0; }
    return fclose(f) == 0;
}
int main(int argc, char **argv) {
    if (argc < 2) return 2;
    if (!strcmp(argv[1], "header") && argc == 3) {
        size_t n = 0;
        unsigned char *s = slurp(argv[2], &n);
        qoi_next_header h;
        int r;
        memset(&h, 0, sizeof h);
        if (!s) return 3;
        r = qoi_next_parse_header(s, n, &h);
        printf("status=%d width=%u height=%u format=%u flags=%u header_size=%zu\n", r, h.width, h.height, h.format, h.flags, h.header_size);
        free(s);
        return 0;
    }
    if (!strcmp(argv[1], "encode") && argc == 7) {
        uint32_t fmt, w = (uint32_t)strtoul(argv[3], 0, 10), h = (uint32_t)strtoul(argv[4], 0, 10);
        size_t rn = 0, sn = 0;
        unsigned char *raw, *out = 0;
        qoi_next_desc d;
        int r;
        if (!parse_fmt(argv[2], &fmt)) return 2;
        raw = slurp(argv[5], &rn);
        if (!raw) return 3;
        memset(&d, 0, sizeof d); d.width = w; d.height = h; d.format = fmt;
        if (fmt == QOI_NEXT_YUVA420P) d.flags = QOI_NEXT_ROW_RUN;
        r = qoi_next_encode(raw, &d, &out, &sn);
        free(raw);
        if (r != QOI_NEXT_OK) { fprintf(stderr, "encode status=%d\n", r); return 4; }
        if (!dump(argv[6], out, sn)) { free(out); return 5; }
        printf("OK encode format=%u flags=%u width=%u height=%u raw=%llu stream=%zu\n", fmt, d.flags, w, h, raw_bytes(fmt, w, h), sn);
        free(out);
        return 0;
    }
    if (!strcmp(argv[1], "decode") && (argc == 4 || argc == 5)) {
        size_t sn = 0;
        unsigned char *s = slurp(argv[2], &sn);
        void *out = 0;
        qoi_next_desc d;
        uint32_t want = QOI_NEXT_KEEP;
        int r;
        if (!s) return 3;
        if (argc == 5 && !parse_fmt(argv[4], &want)) { free(s); return 2; }
        r = qoi_next_decode(s, sn, &d, want, &out);
        free(s);
        if (r != QOI_NEXT_OK) { fprintf(stderr, "decode status=%d\n", r); return 4; }
        if (!dump(argv[3], out, (size_t)raw_bytes(d.format, d.width, d.height))) { free(out); return 5; }
        printf("OK decode format=%u flags=%u width=%u height=%u raw=%llu\n", d.format, d.flags, d.width, d.height, raw_bytes(d.format, d.width, d.height));
        free(out);
        return 0;
    }
    if (!strcmp(argv[1], "roundtrip") && argc == 7) {
        uint32_t fmt, w = (uint32_t)strtoul(argv[3], 0, 10), h = (uint32_t)strtoul(argv[4], 0, 10);
        size_t rn = 0, sn = 0;
        unsigned char *raw, *s = 0, *out = 0;
        qoi_next_desc d, dd;
        int r;
        if (!parse_fmt(argv[2], &fmt)) return 2;
        raw = slurp(argv[5], &rn);
        if (!raw) return 3;
        memset(&d, 0, sizeof d); d.width = w; d.height = h; d.format = fmt;
        if (fmt == QOI_NEXT_YUVA420P) d.flags = QOI_NEXT_ROW_RUN;
        r = qoi_next_encode(raw, &d, &s, &sn);
        if (r != QOI_NEXT_OK) { fprintf(stderr, "encode status=%d\n", r); free(raw); return 4; }
        if (!dump(argv[6], s, sn)) { free(raw); free(s); return 5; }
        r = qoi_next_decode(s, sn, &dd, fmt, (void **)&out);
        if (r != QOI_NEXT_OK) { fprintf(stderr, "decode status=%d\n", r); free(raw); free(s); return 6; }
        if (rn != raw_bytes(fmt, w, h) || memcmp(raw, out, rn) != 0 || dd.width != w || dd.height != h || dd.format != fmt || dd.flags != d.flags) {
            fprintf(stderr, "roundtrip mismatch\n"); free(raw); free(s); free(out); return 7;
        }
        printf("OK roundtrip format=%u flags=%u width=%u height=%u raw=%zu stream=%zu\n", fmt, d.flags, w, h, rn, sn);
        free(raw); free(s); free(out);
        return 0;
    }
    fprintf(stderr, "usage: qnref encode fmt w h raw stream | decode stream raw | roundtrip fmt w h raw stream\n");
    return 2;
}
