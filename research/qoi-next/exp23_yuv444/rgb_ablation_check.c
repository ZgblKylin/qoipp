/* rgb_ablation_check.c - encode/decode every RGB24/RGBA32 item of the 256-item perf14 set
 * with frozen QP or the YUV-ablated QP header; prints total bytes/hash and roundtrip failures. */
#define QOI_UNIFIED_IMPLEMENTATION
#include "qoi_unified.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static unsigned char *read_file(const char *path, size_t *out_n) {
    FILE *f = fopen(path, "rb"); long sz; unsigned char *p;
    if (!f) return 0;
    if (fseek(f, 0, SEEK_END) != 0 || (sz = ftell(f)) < 0 || fseek(f, 0, SEEK_SET) != 0) { fclose(f); return 0; }
    p = (unsigned char *)malloc((size_t)sz ? (size_t)sz : 1u);
    if (!p) { fclose(f); return 0; }
    if (fread(p, 1, (size_t)sz, f) != (size_t)sz) { free(p); fclose(f); return 0; }
    fclose(f); *out_n = (size_t)sz; return p;
}
int main(int argc, char **argv) {
    int ai, items = 0, fails = 0;
    unsigned long long total = 0, hsh = 1469598103934665603ull;
    for (ai = 1; ai < argc; ai++) {
        FILE *in = fopen(argv[ai], "rb"); char line[16384]; int hdr = 1, nitems = 0;
        unsigned long long mbytes = 0;
        if (!in) { fprintf(stderr, "cannot open %s\n", argv[ai]); return 2; }
        while (fgets(line, sizeof line, in)) {
            char *c[12]; int nc = 0; char *q = line; size_t len = strlen(line), si = 0, k, cap, sn;
            unsigned ch; uint32_t W, H; unsigned char *raw, *out, *dec;
            while (len && (line[len - 1] == '\n' || line[len - 1] == '\r')) line[--len] = 0;
            if (!len) continue;
            c[nc++] = q; while (*q && nc < 12) { if (*q == '\t') { *q = 0; c[nc++] = q + 1; } q++; }
            if (hdr) { hdr = 0; continue; }
            if (nc < 8) continue;
            if (strcmp(c[1], "rgb24") != 0 && strcmp(c[1], "rgba32") != 0) continue;
            ch = strcmp(c[1], "rgb24") == 0 ? 3u : 4u;
            W = (uint32_t)strtoul(c[4], 0, 10); H = (uint32_t)strtoul(c[5], 0, 10);
            raw = read_file(c[6], &si);
            if (!raw || si != (size_t)strtoull(c[7], 0, 10)) { fails++; free(raw); continue; }
            cap = 12u + (size_t)W * H * (ch + 1u);
            out = (unsigned char *)malloc(cap); dec = (unsigned char *)malloc(si + 16u);
            if (!out || !dec) return 3;
            sn = qpu_encode(raw, W, H, ch, out, cap);
            if (!sn || qpu_decode(out, sn, dec, si) != si || memcmp(dec, raw, si) != 0) fails++;
            for (k = 0; k < sn; k++) { hsh ^= out[k]; hsh *= 1099511628211ull; }
            total += sn; mbytes += sn; items++; nitems++;
            free(raw); free(out); free(dec);
        }
        fclose(in);
        printf("%s items=%d bytes=%llu\n", argv[ai], nitems, mbytes);
    }
    printf("TOTAL items=%d bytes=%llu hash=%016llx fails=%d\n", items, total, hsh, fails);
    return fails ? 1 : 0;
}
