/* Minimal upstream QOI RGBA32 encoder/decoder for exact actual streams. */
#define QOI_IMPLEMENTATION
#define QOI_NO_STDIO
#include "qoi.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static unsigned char *slurp(const char *p, size_t *n) {
    FILE *f = fopen(p, "rb"); unsigned char *b; long sz;
    if (!f) return 0;
    fseek(f, 0, SEEK_END); sz = ftell(f); rewind(f);
    b = (unsigned char *)malloc((size_t)sz ? (size_t)sz : 1);
    if (!b || (sz && fread(b, 1, (size_t)sz, f) != (size_t)sz)) { free(b); b = 0; }
    fclose(f); *n = (size_t)sz; return b;
}
int main(int argc, char **argv) {
    size_t n = 0, sn = 0, dn = 0; unsigned char *raw, *s, *d;
    qoi_desc desc; memset(&desc, 0, sizeof desc);
    if (argc != 5) return 2;
    desc.width = (unsigned)strtoul(argv[1], 0, 10);
    desc.height = (unsigned)strtoul(argv[2], 0, 10);
    desc.channels = 4; desc.colorspace = QOI_SRGB;
    raw = slurp(argv[3], &n);
    if (!raw || n != (size_t)desc.width * desc.height * 4u) return 3;
    int ilen = 0;
    s = qoi_encode(raw, &desc, &ilen);
    sn = (size_t)ilen;
    if (!s) return 4;
    { FILE *f = fopen(argv[4], "wb"); if (!f || fwrite(s, 1, sn, f) != sn) return 5; fclose(f); }
    d = qoi_decode(s, (int)sn, &desc, 4);
    if (!d || (dn = (size_t)desc.width * desc.height * 4u) != n || memcmp(d, raw, n)) return 6;
    if (s[12] != 4 || s[13] != 0) return 7;
    printf("OK qoi bytes=%zu width=%u height=%u channels=4 raw_equal=1\n", sn, desc.width, desc.height);
    free(raw); free(s); free(d); return 0;
}