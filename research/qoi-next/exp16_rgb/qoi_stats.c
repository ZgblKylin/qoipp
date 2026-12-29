/* QOI op statistics for comparison. Usage: qoi_stats manifest.tsv [id] */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdint.h>
#define QOI_NO_STDIO
#define QOI_IMPLEMENTATION
#include "qoi.h"

int main(int argc, char **argv) {
    FILE *f;
    char line[8192];
    const char *only = argc > 2 ? argv[2] : 0;
    unsigned long long cnt[6] = {0}, byt[6] = {0};
    if (argc < 2) { fprintf(stderr, "manifest?\n"); return 2; }
    f = fopen(argv[1], "r");
    if (!f) { perror("manifest"); return 2; }
    if (!fgets(line, sizeof line, f)) { fclose(f); return 2; }
    while (fgets(line, sizeof line, f)) {
        char id[128], layout[32], stratum[128], category[128], path[2048];
        unsigned w = 0, h = 0, rb = 0;
        FILE *rf; uint8_t *raw, *s; int n = 0, nch, i; qoi_desc d;
        if (sscanf(line, "%127[^\t]\t%31[^\t]\t%127[^\t]\t%127[^\t]\t%u\t%u\t%2047[^\t]\t%u", id, layout, stratum, category, &w, &h, path, &rb) != 8) continue;
        if (only && strcmp(only, id) != 0) continue;
        nch = (strcmp(layout, "rgb24") == 0) ? 3 : ((strcmp(layout, "rgba32") == 0) ? 4 : 0);
        if (!nch) continue;
        rf = fopen(path, "rb"); if (!rf) continue;
        raw = (uint8_t *)malloc(rb);
        if (!raw || fread(raw, 1, rb, rf) != rb) { fclose(rf); free(raw); continue; }
        fclose(rf);
        memset(&d, 0, sizeof d); d.width = w; d.height = h; d.channels = (unsigned char)nch; d.colorspace = QOI_SRGB;
        s = (uint8_t *)qoi_encode(raw, &d, &n);
        if (!s) { free(raw); continue; }
        {
            unsigned long long lc[6] = {0}, lb[6] = {0};
            int p = 14, end = n - 8;
            while (p < end) {
                uint8_t b = s[p];
                if (b == QOI_OP_RGB) { lc[4]++; lb[4] += 4; p += 4; }
                else if (b == QOI_OP_RGBA) { lc[5]++; lb[5] += 5; p += 5; }
                else if ((b & 0xC0) == QOI_OP_INDEX) { lc[0]++; lb[0] += 1; p += 1; }
                else if ((b & 0xC0) == QOI_OP_DIFF) { lc[1]++; lb[1] += 1; p += 1; }
                else if ((b & 0xC0) == QOI_OP_LUMA) { lc[2]++; lb[2] += 2; p += 2; }
                else { lc[3]++; lb[3] += 1; p += 1; }
            }
            if (only) {
                printf("item %s qoi_bytes=%d ops INDEX=%llu(%lluB) DIFF=%llu(%lluB) LUMA=%llu(%lluB) RUN=%llu(%lluB) RGB=%llu(%lluB) RGBA=%llu(%lluB)\n",
                       id, n, lc[0], lb[0], lc[1], lb[1], lc[2], lb[2], lc[3], lb[3], lc[4], lb[4], lc[5], lb[5]);
            }
            for (i = 0; i < 6; i++) { cnt[i] += lc[i]; byt[i] += lb[i]; }
        }
        free(s); free(raw);
    }
    fclose(f);
    printf("qoi ops INDEX=%llu(%lluB) DIFF=%llu(%lluB) LUMA=%llu(%lluB) RUN=%llu(%lluB) RGB=%llu(%lluB) RGBA=%llu(%lluB)\n",
           cnt[0], byt[0], cnt[1], byt[1], cnt[2], byt[2], cnt[3], byt[3], cnt[4], byt[4], cnt[5], byt[5]);
    return 0;
}
