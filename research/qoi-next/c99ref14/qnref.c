/* qnref.c - optional whole-image CLI for the c99ref14 candidate (not counted in the core budget).
 * Supports the eight profiles and prints numeric status codes on errors. */
#define QOI_NEXT_IMPLEMENTATION
#include "qoi_next.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int parse_fmt(const char *s, uint32_t *f) {
    static const char *const names[8] = {
        "rgb", "rgba", "i420", "yuva", "i422", "yuva422p", "i444", "yuva444p"
    };
    for (uint32_t i = 0; i < 8u; i++) {
        if (!strcmp(s, names[i])) { *f = i; return 1; }
    }
    return 0;
}
static unsigned long long raw_bytes(uint32_t f, uint32_t w, uint32_t h) {
    unsigned long long sx = (f == 2u || f == 3u || f == 4u || f == 5u) ? 2ull : 1ull;
    unsigned long long sy = (f == 2u || f == 3u) ? 2ull : 1ull;
    unsigned long long cw = (w + sx - 1ull) / sx, ch = (h + sy - 1ull) / sy;
    if (f == QOI_NEXT_RGB) return (unsigned long long)w * h * 3ull;
    if (f == QOI_NEXT_RGBA) return (unsigned long long)w * h * 4ull;
    return (unsigned long long)w * h + 2ull * cw * ch
        + ((f == 3u || f == 5u || f == 7u) ? (unsigned long long)w * h : 0ull);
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
    if (!strcmp(argv[1], "flags") && argc == 2) {
        for (unsigned f = 0; f < 256u; f++) {
            unsigned char h[7] = {'Q', 'N', 'C', '2', (unsigned char)f, 1, 1};
            qoi_next_header hd;
            int r = qoi_next_parse_header(h, 7, &hd);
            if (r == QOI_NEXT_OK) printf("%02X OK fmt=%u flags=%u\n", f, hd.format, hd.flags);
        }
        return 0;
    }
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
        if (rn != (size_t)raw_bytes(fmt, w, h)) { free(raw); fprintf(stderr, "encode status=arg\n"); return 1; }
        memset(&d, 0, sizeof d); d.width = w; d.height = h; d.format = fmt;
        if (fmt == QOI_NEXT_YUVA420P || fmt == QOI_NEXT_YUVA422P || fmt == QOI_NEXT_YUVA444P) d.flags = QOI_NEXT_ROW_RUN;
        r = qoi_next_encode(raw, &d, &out, &sn);
        free(raw);
        if (r != QOI_NEXT_OK) { fprintf(stderr, "encode status=%d\n", r); return r > 0 && r < 100 ? r : 1; }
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
        memset(&d, 0, sizeof d);
        r = qoi_next_decode(s, sn, &d, want, &out);
        free(s);
        if (r != QOI_NEXT_OK) { fprintf(stderr, "decode status=%d\n", r); return r > 0 && r < 100 ? r : 1; }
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
        if (fmt == QOI_NEXT_YUVA420P || fmt == QOI_NEXT_YUVA422P || fmt == QOI_NEXT_YUVA444P) d.flags = QOI_NEXT_ROW_RUN;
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
    fprintf(stderr, "usage: qnref flags | header stream | encode fmt w h raw stream | decode stream raw [fmt] | roundtrip fmt w h raw stream\n");
    return 2;
}
