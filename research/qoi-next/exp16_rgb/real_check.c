/* EX16 RGB/RGBA real-data roundtrip checker. Usage: real_check manifest.tsv [...] */
#include "ex16_rgb.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

int main(int argc, char **argv) {
    int ai, items = 0, fails = 0;
    size_t total = 0;
    if (argc < 2) { fprintf(stderr, "manifest?\n"); return 2; }
    for (ai = 1; ai < argc; ai++) {
        FILE *f = fopen(argv[ai], "r");
        char line[8192];
        if (!f) { perror("manifest"); return 2; }
        if (!fgets(line, sizeof line, f)) { fclose(f); return 2; }
        while (fgets(line, sizeof line, f)) {
            char id[128], layout[32], stratum[128], category[128], path[2048];
            unsigned w = 0, h = 0, rb = 0;
            FILE *rf;
            uint8_t *raw, *pix = 0, *s = 0;
            size_t sn = 0, dn = 0;
            uint32_t dw = 0, dh = 0; int dc = 0, nch, r;
            if (sscanf(line, "%127[^\t]\t%31[^\t]\t%127[^\t]\t%127[^\t]\t%u\t%u\t%2047[^\t]\t%u", id, layout, stratum, category, &w, &h, path, &rb) != 8) {
                fprintf(stderr, "bad line in %s\n", argv[ai]); fails++; continue;
            }
            nch = (strcmp(layout, "rgb24") == 0) ? 3 : ((strcmp(layout, "rgba32") == 0) ? 4 : 0);
            if (!nch) { fprintf(stderr, "unsupported layout %s\n", layout); fails++; continue; }
            rf = fopen(path, "rb");
            if (!rf) { fprintf(stderr, "raw open fail %s\n", path); fails++; continue; }
            raw = (uint8_t *)malloc(rb);
            if (!raw || fread(raw, 1, rb, rf) != rb) { fprintf(stderr, "raw read fail %s\n", id); free(raw); fclose(rf); fails++; continue; }
            fclose(rf);
            if (rb != (size_t)w * (size_t)h * (size_t)nch) { fprintf(stderr, "raw size mismatch %s\n", id); fails++; free(raw); continue; }
            r = ex16rgb_encode(raw, w, h, nch, &s, &sn);
            if (r != EX16_OK) { fprintf(stderr, "encode fail %s %d\n", id, r); fails++; free(raw); continue; }
            r = ex16rgb_decode(s, sn, &dw, &dh, &dc, &pix, &dn);
            if (r != EX16_OK || dw != w || dh != h || dc != nch || dn != rb || memcmp(pix, raw, rb) != 0) {
                fprintf(stderr, "decode/mismatch %s r=%d %ux%u dn=%zu rb=%u\n", id, r, dw, dh, dn, rb); fails++;
            }
            items++; total += sn;
            free(raw); free(s); free(pix);
        }
        fclose(f);
    }
    printf("real items=%d failures=%d stream_bytes=%zu\n", items, fails, total);
    return fails ? 1 : 0;
}
