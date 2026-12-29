/* batch_decode.c - read length-prefixed streams from stdin, decode, print code+len+FNV64 */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#define QOI_NEXT_IMPLEMENTATION
#include "qoi_next.h"
static uint64_t fnv64(const uint8_t *p, size_t n) { uint64_t h = 1469598103934665603ull; size_t i; for (i = 0; i < n; i++) { h ^= p[i]; h *= 1099511628211ull; } return h; }
static const char *enames[] = {"OK","ARG","MAGIC","LEGACY","FLAGS","UNSUPPORTED","GRAMMAR","LIMIT","DIMENSIONS","TRUNCATED","TRAILING","PADDING","CRC","BITS","PREFIX","RUN","CAPACITY"};
int main(void) {
    uint8_t *buf = (uint8_t *)malloc(1u << 20);
    for (;;) {
        uint32_t len; qoi_next_desc d; void *out = 0; int r; uint64_t rn = 0; uint64_t cw, ch;
        if (fread(&len, 1, 4, stdin) != 4) break;
        if (len > (1u << 20)) return 2;
        if (len && fread(buf, 1, len, stdin) != len) return 3;
        r = qoi_next_decode(buf, len, &d, QOI_NEXT_KEEP, &out);
        if (r == QOI_NEXT_OK) { cw = ((uint64_t)d.width + 1) / 2; ch = ((uint64_t)d.height + 1) / 2;
            if (d.format == 0) rn = (uint64_t)d.width * d.height * 3; else if (d.format == 1) rn = (uint64_t)d.width * d.height * 4;
            else rn = (uint64_t)d.width * d.height + 2 * cw * ch + (d.format == 3 ? (uint64_t)d.width * d.height : 0); }
        printf("%s %llu %llu\n", r >= 0 && r <= 16 ? enames[r] : "?", (unsigned long long)rn, (unsigned long long)(r == QOI_NEXT_OK ? fnv64((const uint8_t *)out, (size_t)rn) : 0));
        free(out);
    }
    free(buf); return 0;
}