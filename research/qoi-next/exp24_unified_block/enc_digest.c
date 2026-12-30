/* enc_digest.c - encode every row of a derived QNC4 TSV manifest and print per-layout item
 * count, total bytes and FNV-1a hash of full qoi_next_encode streams. Compiled once against
 * frozen release22 qoi_yuv.h and once against exp24 qoi_unified_block_exp.h to prove that the
 * copied block core + 420/422/444 paths keep 420/422 byte identity. */
#define QOI_NEXT_IMPLEMENTATION
#ifdef USE_EXP
#include "qoi_unified_block_exp.h"
#else
#include "qoi_yuv.h"
#endif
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
static uint32_t fmt_of(const char *lay) {
    if (strcmp(lay, "i420") == 0) return QOI_NEXT_I420;
    if (strcmp(lay, "yuva420p") == 0) return QOI_NEXT_YUVA420P;
    if (strcmp(lay, "i422") == 0) return QOI_NEXT_I422;
    if (strcmp(lay, "yuva422p") == 0) return QOI_NEXT_YUVA422P;
    return 99u;
}
int main(int argc, char **argv) {
    FILE *in; char line[16384]; int hdr = 1, bad = 0, n = 0;
    unsigned long long tot[4] = {0}, cnt[4] = {0};
    unsigned long long hsh[4] = {1469598103934665603ull,1469598103934665603ull,1469598103934665603ull,1469598103934665603ull};
    if (argc != 2) { fprintf(stderr, "usage: enc_digest MANIFEST.tsv\n"); return 2; }
    in = fopen(argv[1], "rb"); if (!in) { fprintf(stderr, "cannot open %s\n", argv[1]); return 2; }
    while (fgets(line, sizeof line, in)) {
        char *c[12]; int nc = 0; char *q = line; size_t len = strlen(line), si = 0;
        uint32_t W, H, fmt; unsigned char *raw, *out = 0; qoi_next_desc d; size_t sn = 0; int r, li;
        while (len && (line[len - 1] == '\n' || line[len - 1] == '\r')) line[--len] = 0;
        if (!len) continue;
        c[nc++] = q; while (*q && nc < 12) { if (*q == '\t') { *q = 0; c[nc++] = q + 1; } q++; }
        if (hdr) { hdr = 0; continue; }
        if (nc < 8) continue;
        fmt = fmt_of(c[1]);
        if (fmt == 99u) continue;
        W = (uint32_t)strtoul(c[4], 0, 10); H = (uint32_t)strtoul(c[5], 0, 10);
        raw = read_file(c[6], &si);
        if (!raw || si != (size_t)strtoull(c[7], 0, 10)) { bad++; free(raw); continue; }
        memset(&d, 0, sizeof d); d.width = W; d.height = H; d.format = fmt;
        r = qoi_next_encode(raw, &d, &out, &sn);
        if (r != QOI_NEXT_OK || !out) { bad++; free(raw); free(out); continue; }
        li = fmt == QOI_NEXT_I420 ? 0 : fmt == QOI_NEXT_YUVA420P ? 1 : fmt == QOI_NEXT_I422 ? 2 : 3;
        { size_t k; for (k = 0; k < sn; k++) { hsh[li] ^= out[k]; hsh[li] *= 1099511628211ull; } }
        tot[li] += sn; cnt[li]++; n++;
        free(out); free(raw);
    }
    fclose(in);
    printf("items=%d bad=%d\n", n, bad);
    { const char *nm[4] = {"i420","yuva420p","i422","yuva422p"}; int i;
      for (i = 0; i < 4; i++) printf("%s count=%llu bytes=%llu hash=%016llx\n", nm[i], cnt[i], tot[i], hsh[i]); }
    printf("TOTAL bytes=%llu\n", tot[0]+tot[1]+tot[2]+tot[3]);
    return bad ? 1 : 0;
}
