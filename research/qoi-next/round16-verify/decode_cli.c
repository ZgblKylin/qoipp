/* decode_cli.c - minimal decoder CLI for differential checks (verify16). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#define QOI_NEXT_IMPLEMENTATION
#include "qoi_next.h"
static const char *enames[] = {"OK","ARG","MAGIC","LEGACY","FLAGS","UNSUPPORTED","GRAMMAR","LIMIT","DIMENSIONS","TRUNCATED","TRAILING","PADDING","CRC","BITS","PREFIX","RUN","CAPACITY"};
int main(int argc, char **argv) {
    FILE *f; long sz; uint8_t *buf; size_t n; qoi_next_desc d; void *out = 0; int r;
    if (argc < 2) return 2;
    f = fopen(argv[1], "rb"); if (!f) return 3;
    fseek(f, 0, SEEK_END); sz = ftell(f); fseek(f, 0, SEEK_SET);
    buf = (uint8_t *)malloc((size_t)sz + 1); if (!buf) return 4;
    n = fread(buf, 1, (size_t)sz, f); fclose(f);
    r = qoi_next_decode(buf, n, &d, QOI_NEXT_KEEP, &out);
    printf("%s", r >= 0 && r <= 16 ? enames[r] : "?");
    if (r == QOI_NEXT_OK && argc > 2) { FILE *o = fopen(argv[2], "wb"); uint64_t cw = ((uint64_t)d.width + 1) / 2, ch = ((uint64_t)d.height + 1) / 2, rn;
        if (d.format == 0) rn = (uint64_t)d.width * d.height * 3; else if (d.format == 1) rn = (uint64_t)d.width * d.height * 4;
        else rn = (uint64_t)d.width * d.height + 2 * cw * ch + (d.format == 3 ? (uint64_t)d.width * d.height : 0);
        if (o) { fwrite(out, 1, (size_t)rn, o); fclose(o); } }
    printf(" %u %u %u\n", d.width, d.height, d.format);
    free(out); free(buf); return 0;
}