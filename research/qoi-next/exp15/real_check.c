/* EX15 real-data roundtrip checker (for sanitizer runs). Usage: real_check manifest.tsv */
#include "ex15.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

int main(int argc, char **argv) {
    FILE *f;
    char line[4096];
    int items = 0, fails = 0;
    size_t total = 0;
    if (argc < 2) { fprintf(stderr, "manifest?\n"); return 2; }
    f = fopen(argv[1], "r");
    if (!f) { perror("manifest"); return 2; }
    if (!fgets(line, sizeof line, f)) { fclose(f); return 2; }
    while (fgets(line, sizeof line, f)) {
        char id[128], layout[32], stratum[128], category[128], path[2048];
        unsigned w = 0, h = 0, rb = 0;
        FILE *rf;
        uint8_t *raw, *pix = 0, *s = 0;
        size_t sn = 0, dn = 0;
        uint32_t dw = 0, dh = 0;
        int r;
        if (sscanf(line, "%127[^\t]\t%31[^\t]\t%127[^\t]\t%127[^\t]\t%u\t%u\t%2047[^\t]\t%u", id, layout, stratum, category, &w, &h, path, &rb) != 8) {
            fprintf(stderr, "bad line\n"); fails++; continue;
        }
        rf = fopen(path, "rb");
        if (!rf) { fprintf(stderr, "raw open fail %s %s\n", id, path); fails++; continue; }
        raw = (uint8_t *)malloc(rb);
        if (!raw || fread(raw, 1, rb, rf) != rb) { fprintf(stderr, "raw read fail %s\n", id); free(raw); fclose(rf); fails++; continue; }
        fclose(rf);
        r = ex15_encode(raw, w, h, &s, &sn);
        if (r != EX15_OK) { fprintf(stderr, "encode fail %s %d\n", id, r); fails++; free(raw); continue; }
        r = ex15_decode(s, sn, &dw, &dh, &pix, &dn);
        if (r != EX15_OK || dw != w || dh != h || dn != rb || memcmp(pix, raw, rb) != 0) {
            fprintf(stderr, "decode/mismatch %s r=%d %ux%u dn=%zu rb=%u\n", id, r, dw, dh, dn, rb); fails++;
        }
        items++; total += sn;
        free(raw); free(s); free(pix);
    }
    fclose(f);
    printf("real items=%d failures=%d stream_bytes=%zu\n", items, fails, total);
    return fails ? 1 : 0;
}
