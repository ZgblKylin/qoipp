/* real_check_exp20.c - real-manifest sample roundtrip under ASan/UBSan. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define QOI_420_IMPLEMENTATION
#include "qoi_420_iface.h"
static unsigned char *slurp(const char *path, size_t want) {
    FILE *f = fopen(path, "rb");
    unsigned char *buf;
    if (!f) return 0;
    buf = (unsigned char *)malloc(want ? want : 1u);
    if (!buf) { fclose(f); return 0; }
    if (fread(buf, 1u, want, f) != want) { free(buf); fclose(f); return 0; }
    fclose(f);
    return buf;
}
int main(int argc, char **argv) {
    unsigned long w, h;
    int yuva;
    size_t raw_n, cap, n;
    unsigned char *raw, *out, *stream;
    int ok;
    if (argc != 5) { fprintf(stderr, "usage: w h yuva raw_path\n"); return 2; }
    w = strtoul(argv[1], 0, 10);
    h = strtoul(argv[2], 0, 10);
    yuva = atoi(argv[3]);
    raw_n = qoi420_raw_size((uint32_t)w, (uint32_t)h, yuva);
    if (raw_n == 0u) return 3;
    raw = slurp(argv[4], raw_n);
    if (!raw) { fprintf(stderr, "read failed %s\n", argv[4]); return 3; }
    cap = QOI_PLUS_HEADER_SIZE + (size_t)w * h * (yuva ? 5u : 4u);
    out = (unsigned char *)malloc(raw_n);
    stream = (unsigned char *)malloc(cap);
    if (!out || !stream) return 4;
    n = qoi420_encode(raw, (uint32_t)w, (uint32_t)h, yuva, stream, cap);
    ok = n > QOI_PLUS_HEADER_SIZE && qoi420_decode(stream, n, (uint32_t)w, (uint32_t)h, yuva, out, raw_n) == 1 &&
         memcmp(raw, out, raw_n) == 0;
    printf("item w=%lu h=%lu yuva=%d raw=%zu stream=%zu %s\n", w, h, yuva, raw_n, n, ok ? "OK" : "FAIL");
    free(raw); free(out); free(stream);
    return ok ? 0 : 1;
}
