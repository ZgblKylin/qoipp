/* EX16 RGB/RGBA mode statistics (counting build only). Usage: mode_stats manifest.tsv [id] */
#include "ex16_rgb.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

int main(int argc, char **argv) {
    FILE *f;
    char line[8192];
    int items = 0, fails = 0, print_all = 1, list = 0;
    const char *only = argc > 2 ? argv[2] : 0;
    unsigned long long tot = 0;
    int i;
    if (argc < 2) { fprintf(stderr, "manifest?\n"); return 2; }
    f = fopen(argv[1], "r");
    if (!f) { perror("manifest"); return 2; }
    if (argc > 2 && strcmp(argv[2], "--list") == 0) { list = 1; only = 0; }
    if (!print_all) only = 0;
    if (!fgets(line, sizeof line, f)) { fclose(f); return 2; }
    memset(ex16rgb_stat, 0, sizeof ex16rgb_stat);
    while (fgets(line, sizeof line, f)) {
        char id[128], layout[32], stratum[128], category[128], path[2048];
        unsigned w = 0, h = 0, rb = 0;
        FILE *rf;
        uint8_t *raw, *s = 0;
        size_t sn = 0;
        int nch, r;
        if (sscanf(line, "%127[^\t]\t%31[^\t]\t%127[^\t]\t%127[^\t]\t%u\t%u\t%2047[^\t]\t%u", id, layout, stratum, category, &w, &h, path, &rb) != 8) { fails++; continue; }
        if (only && strcmp(only, id) != 0) continue;
        nch = (strcmp(layout, "rgb24") == 0) ? 3 : ((strcmp(layout, "rgba32") == 0) ? 4 : 0);
        if (!nch) { fails++; continue; }
        rf = fopen(path, "rb");
        if (!rf) { fails++; continue; }
        raw = (uint8_t *)malloc(rb);
        if (!raw || fread(raw, 1, rb, rf) != rb) { fclose(rf); free(raw); fails++; continue; }
        fclose(rf);
        r = ex16rgb_encode(raw, w, h, nch, &s, &sn);
        if (r != EX16_OK) { fails++; free(raw); continue; }
        tot += sn; items++;
        if (list) {
            printf("SIZE %s %zu\n", id, sn);
        } else if (only) {
            printf("item %s %ux%u nch=%d bytes=%zu\n", id, w, h, nch, sn);
            printf("groups: kind0_rgb=%llu kind0_rgba_const=%llu sub0=%llu pal2=%llu pal4=%llu | runs L=%llu(%llug) U=%llu(%llug)\n",
                   (unsigned long long)ex16rgb_stat[0], (unsigned long long)ex16rgb_stat[1], (unsigned long long)ex16rgb_stat[2],
                   (unsigned long long)ex16rgb_stat[3], (unsigned long long)ex16rgb_stat[4],
                   (unsigned long long)ex16rgb_stat[5], (unsigned long long)ex16rgb_stat[7],
                   (unsigned long long)ex16rgb_stat[6], (unsigned long long)ex16rgb_stat[8]);
            printf("byte categories: k0_rgb=%llu k0_rgba_const=%llu sub0=%llu pal2=%llu pal4=%llu runL=%llu runU=%llu\n",
                   (unsigned long long)ex16rgb_stat[26], (unsigned long long)ex16rgb_stat[27], (unsigned long long)ex16rgb_stat[28],
                   (unsigned long long)ex16rgb_stat[29], (unsigned long long)ex16rgb_stat[30],
                   (unsigned long long)ex16rgb_stat[31], (unsigned long long)ex16rgb_stat[32]);
            printf("b2: groups=%llu bytes=%llu\n", (unsigned long long)ex16rgb_stat[37], (unsigned long long)ex16rgb_stat[38]);
            printf("b2 codes: coded_px=%llu INDEX=%llu DIFF=%llu LUMA=%llu RGB=%llu RGBA=%llu\n",
                   (unsigned long long)ex16rgb_stat[44], (unsigned long long)ex16rgb_stat[39], (unsigned long long)ex16rgb_stat[40],
                   (unsigned long long)ex16rgb_stat[41], (unsigned long long)ex16rgb_stat[42], (unsigned long long)ex16rgb_stat[43]);
            printf("b2r: groups=%llu code_bytes=%llu\n", (unsigned long long)ex16rgb_stat[46], (unsigned long long)ex16rgb_stat[47]);
            printf("blocks=%llu pal_scans=%llu gate_skips=%llu tags:", (unsigned long long)ex16rgb_stat[34],
                   (unsigned long long)ex16rgb_stat[35], (unsigned long long)ex16rgb_stat[36]);
            for (i = 0; i < 16; i++) printf(" t%d=%llu", i, (unsigned long long)ex16rgb_stat[9 + i]);
            printf("\n");
        }
        free(raw); free(s);
    }
    fclose(f);
    printf("items=%d failures=%d stream_bytes=%llu\n", items, fails, tot);
    if (!only && !list) {
        printf("groups: kind0_rgb=%llu kind0_rgba_const=%llu sub0=%llu pal2=%llu pal4=%llu | runs L=%llu(%llug) U=%llu(%llug)\n",
               (unsigned long long)ex16rgb_stat[0], (unsigned long long)ex16rgb_stat[1], (unsigned long long)ex16rgb_stat[2],
               (unsigned long long)ex16rgb_stat[3], (unsigned long long)ex16rgb_stat[4],
               (unsigned long long)ex16rgb_stat[5], (unsigned long long)ex16rgb_stat[7],
               (unsigned long long)ex16rgb_stat[6], (unsigned long long)ex16rgb_stat[8]);
        printf("byte categories: k0_rgb=%llu k0_rgba_const=%llu sub0=%llu pal2=%llu pal4=%llu runL=%llu runU=%llu\n",
               (unsigned long long)ex16rgb_stat[26], (unsigned long long)ex16rgb_stat[27], (unsigned long long)ex16rgb_stat[28],
               (unsigned long long)ex16rgb_stat[29], (unsigned long long)ex16rgb_stat[30],
               (unsigned long long)ex16rgb_stat[31], (unsigned long long)ex16rgb_stat[32]);
        printf("b2: groups=%llu bytes=%llu\n", (unsigned long long)ex16rgb_stat[37], (unsigned long long)ex16rgb_stat[38]);
        printf("b2 codes: coded_px=%llu INDEX=%llu DIFF=%llu LUMA=%llu RGB=%llu RGBA=%llu\n",
               (unsigned long long)ex16rgb_stat[44], (unsigned long long)ex16rgb_stat[39], (unsigned long long)ex16rgb_stat[40],
               (unsigned long long)ex16rgb_stat[41], (unsigned long long)ex16rgb_stat[42], (unsigned long long)ex16rgb_stat[43]);
        printf("b2r: groups=%llu code_bytes=%llu\n", (unsigned long long)ex16rgb_stat[46], (unsigned long long)ex16rgb_stat[47]);
        printf("blocks=%llu pal_scans=%llu gate_skips=%llu tags:", (unsigned long long)ex16rgb_stat[34],
               (unsigned long long)ex16rgb_stat[35], (unsigned long long)ex16rgb_stat[36]);
        for (i = 0; i < 16; i++) printf(" t%d=%llu", i, (unsigned long long)ex16rgb_stat[9 + i]);
        printf("\n");
    }
    return fails ? 1 : 0;
}
