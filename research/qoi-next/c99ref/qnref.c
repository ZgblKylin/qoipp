/* qnref.c - command line driver for the minimal C99 QOI Next reference.
 * Whole-image buffers only; no streaming or optional file wrappers in the header.
 * Usage:
 *   qnref encode <rgb|rgba|i420|yuva> <w> <h> <flags> <in.raw> <out.qn>
 *   qnref decode <in.qn> <out.raw> [rgb|rgba|i420|yuva|keep]
 *   qnref roundtrip <rgb|rgba|i420|yuva> <w> <h> <flags> <in.raw>
 */
#include "qoi_next.h"
#define QOI_NEXT_IMPLEMENTATION
#include "qoi_next.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned char *slurp(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb");
    unsigned char *p;
    long sz;
    if (!f) return 0;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return 0; }
    sz = ftell(f);
    if (sz < 0) { fclose(f); return 0; }
    rewind(f);
    p = (unsigned char *)malloc((size_t)sz + 1u);
    if (!p) { fclose(f); return 0; }
    if (sz && fread(p, 1, (size_t)sz, f) != (size_t)sz) { free(p); fclose(f); return 0; }
    fclose(f);
    *n = (size_t)sz;
    return p;
}

static int spit(const char *path, const unsigned char *p, size_t n) {
    FILE *f = fopen(path, "wb");
    if (!f) return 0;
    if (n && fwrite(p, 1, n, f) != n) { fclose(f); return 0; }
    return fclose(f) == 0;
}

static int fmt_of(const char *s) {
    if (!strcmp(s, "rgb")) return QOI_NEXT_RGB;
    if (!strcmp(s, "rgba")) return QOI_NEXT_RGBA;
    if (!strcmp(s, "i420")) return QOI_NEXT_I420;
    if (!strcmp(s, "yuva")) return QOI_NEXT_YUVA420P;
    return -1;
}

static const char *fmt_name(uint32_t f) {
    switch (f) {
        case QOI_NEXT_RGB: return "rgb";
        case QOI_NEXT_RGBA: return "rgba";
        case QOI_NEXT_I420: return "i420";
        case QOI_NEXT_YUVA420P: return "yuva";
        default: return "?";
    }
}

static size_t raw_bytes(const qoi_next_desc *d) {
    uint64_t w = d->width, h = d->height, cw = (w + 1u) / 2u, ch = (h + 1u) / 2u;
    if (d->format == QOI_NEXT_RGB) return (size_t)(w * h * 3u);
    if (d->format == QOI_NEXT_RGBA) return (size_t)(w * h * 4u);
    if (d->format == QOI_NEXT_I420) return (size_t)(w * h + 2u * cw * ch);
    if (d->format == QOI_NEXT_YUVA420P) return (size_t)(2u * w * h + 2u * cw * ch);
    return 0;
}

int main(int argc, char **argv) {
    if (argc == 8 && !strcmp(argv[1], "encode")) {
        int fmt = fmt_of(argv[2]);
        qoi_next_desc d;
        unsigned char *raw, *enc;
        size_t rn, en;
        if (fmt < 0) return 2;
        memset(&d, 0, sizeof d);
        d.width = (uint32_t)strtoul(argv[3], 0, 10);
        d.height = (uint32_t)strtoul(argv[4], 0, 10);
        d.format = (uint32_t)fmt;
        d.flags = (uint32_t)strtoul(argv[5], 0, 10);
        raw = slurp(argv[6], &rn);
        if (!raw) { fprintf(stderr, "cannot read %s\n", argv[6]); return 2; }
        if (rn != raw_bytes(&d)) { fprintf(stderr, "raw size mismatch %zu != %zu\n", rn, raw_bytes(&d)); free(raw); return 2; }
        enc = qoi_next_encode(raw, &d, &en);
        free(raw);
        if (!enc) { fprintf(stderr, "encode failed\n"); return 1; }
        if (!spit(argv[7], enc, en)) { fprintf(stderr, "cannot write %s\n", argv[7]); free(enc); return 2; }
        printf("encoded %s %ux%u flags=%u bytes=%zu\n", argv[2], d.width, d.height, d.flags, en);
        free(enc);
        return 0;
    }
    if ((argc == 4 || argc == 5) && !strcmp(argv[1], "decode")) {
        unsigned char *in, *out;
        size_t in_n = 0, want_n;
        qoi_next_desc d;
        uint32_t want = QOI_NEXT_KEEP;
        if (argc == 5) {
            if (strcmp(argv[4], "keep")) {
                int f = fmt_of(argv[4]);
                if (f < 0) return 2;
                want = (uint32_t)f;
            }
        }
        in = slurp(argv[2], &in_n);
        if (!in) { fprintf(stderr, "cannot read %s\n", argv[2]); return 2; }
        out = (unsigned char *)qoi_next_decode(in, in_n, &d, want);
        free(in);
        if (!out) { fprintf(stderr, "decode failed\n"); return 1; }
        want_n = raw_bytes(&d);
        printf("decoded %s %ux%u flags=%u raw_bytes=%zu\n", fmt_name(d.format), d.width, d.height, d.flags, want_n);
        if (!spit(argv[3], out, want_n)) { fprintf(stderr, "cannot write %s\n", argv[3]); free(out); return 2; }
        free(out);
        return 0;
    }
    if (argc == 7 && !strcmp(argv[1], "roundtrip")) {
        int fmt = fmt_of(argv[2]);
        qoi_next_desc d, got;
        unsigned char *raw, *enc, *dec;
        size_t rn, en, dn;
        if (fmt < 0) return 2;
        memset(&d, 0, sizeof d);
        d.width = (uint32_t)strtoul(argv[3], 0, 10);
        d.height = (uint32_t)strtoul(argv[4], 0, 10);
        d.format = (uint32_t)fmt;
        d.flags = (uint32_t)strtoul(argv[5], 0, 10);
        raw = slurp(argv[6], &rn);
        if (!raw) { fprintf(stderr, "cannot read %s\n", argv[6]); return 2; }
        if (rn != raw_bytes(&d)) { fprintf(stderr, "raw size mismatch\n"); free(raw); return 2; }
        enc = qoi_next_encode(raw, &d, &en);
        if (!enc) { fprintf(stderr, "encode failed\n"); free(raw); return 1; }
        dec = (unsigned char *)qoi_next_decode(enc, en, &got, (uint32_t)fmt);
        dn = raw_bytes(&got);
        if (!dec || got.width != d.width || got.height != d.height || got.format != d.format ||
            dn != rn || (rn && memcmp(dec, raw, rn) != 0)) {
            fprintf(stderr, "roundtrip failed\n");
            free(dec); free(enc); free(raw);
            return 1;
        }
        printf("ok %s %ux%u flags=%u raw=%zu stream=%zu\n", argv[2], d.width, d.height, d.flags, rn, en);
        free(dec); free(enc); free(raw);
        return 0;
    }
    fprintf(stderr, "usage: qnref encode|decode|roundtrip ... (see qnref.c)\n");
    return 2;
}