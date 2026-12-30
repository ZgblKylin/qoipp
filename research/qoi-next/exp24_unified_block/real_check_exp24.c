/* real_check_exp24.c - encode/decode all 449 rgb24/rgba32 items from bin/data/manifest.csv with
 * the exp24 32x1 six-block prototype. Outputs per-item headerless payload bytes; container
 * bytes are payload + 14 B QNC4 header (verified on every 8th item via qoi_next_encode/decode).
 * Compile with -DQN_RGB_K1=0 for the K0 (independent components) ablation. */
#define QOI_NEXT_IMPLEMENTATION
#include "qoi_unified_block_exp.h"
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
static int split_fields(char *line, char **c, int maxc) {
    int nc = 0; char *q = line;
    c[nc++] = q;
    while (*q && nc < maxc) { if (*q == ',') { *q = 0; c[nc++] = q + 1; } q++; }
    return nc;
}
int main(int argc, char **argv) {
    const char *manifest, *out_path;
    int step = 1, hdr = 1, n = 0, bad = 0, rt_fail = 0, cok = 0;
    uint64_t sum3 = 0, sum4 = 0, px3 = 0, px4 = 0, pxn = 0;
    FILE *in, *out;
    char line[16384];
    if (argc < 3) { fprintf(stderr, "usage: real_check_exp24 MANIFEST.csv OUT_CSV [STEP]\n"); return 2; }
    manifest = argv[1]; out_path = argv[2];
    if (argc > 3) step = atoi(argv[3]);
    if (step < 1) step = 1;
    in = fopen(manifest, "rb"); out = fopen(out_path, "wb");
    if (!in || !out) { fprintf(stderr, "cannot open manifest/out\n"); return 2; }
    fprintf(out, "id,layout,category,provenance,group,width,height,raw_bytes,exp24_bytes,exp24_container,rt_fail,container_ok\n");
    while (fgets(line, sizeof line, in)) {
        char *c[20]; int nc;
        size_t len = strlen(line);
        while (len && (line[len - 1] == '\n' || line[len - 1] == '\r')) line[--len] = 0;
        if (!len) continue;
        nc = split_fields(line, c, 20);
        if (hdr) { hdr = 0; continue; }
        if (nc < 11 || strcmp(c[1], "raw") != 0) continue;
        if (strcmp(c[2], "rgb24") != 0 && strcmp(c[2], "rgba32") != 0) continue;
        n++;
        if ((n - 1) % step != 0) continue;
        {
            uint32_t W = (uint32_t)strtoul(c[5], 0, 10), H = (uint32_t)strtoul(c[6], 0, 10);
            int alpha = strcmp(c[2], "rgba32") == 0;
            size_t px = (size_t)W * H, raw_n = px * (alpha ? 4u : 3u), src_n = 0, sn, fails = 0;
            char srcpath[8192], id[1024];
            unsigned char *s, *stream, *dec;
            unsigned fl = alpha ? 0x24u : 0x00u;
            int container_ok = 0;
            snprintf(srcpath, sizeof srcpath, "bin/data/%s", c[10]);
            snprintf(id, sizeof id, "%s__%s", c[0], c[2]);
            s = read_file(srcpath, &src_n);
            stream = (unsigned char *)malloc(raw_n * 2u + 4096u);
            dec = (unsigned char *)malloc(raw_n + 64u);
            if (!s || src_n != raw_n || !stream || !dec) {
                bad++; free(s); free(stream); free(dec);
                fprintf(out, "%s,%s,%s,%s,%s,%u,%u,%zu,0,0,1,0\n", id, c[2], c[3], c[11], c[4], W, H, raw_n);
                continue;
            }
            sn = qy_yuv_encode(s, W, H, fl, stream);
            memset(dec, 0xA5, raw_n + 64u);
            if (!sn || qy_yuv_decode(stream, sn, W, H, fl, dec) != 0 || memcmp(dec, s, raw_n) != 0) fails++;
            if ((n - 1) % 8 == 0) {
                qoi_next_desc d, g; uint8_t *cs = 0, *cp = 0; size_t cn = 0;
                uint32_t fmt = alpha ? QOI_NEXT_RGBA : QOI_NEXT_RGB;
                memset(&d, 0, sizeof d); d.width = W; d.height = H; d.format = fmt;
                if (qoi_next_encode(s, &d, &cs, &cn) != QOI_NEXT_OK || !cs) fails++;
                else if (qoi_next_decode(cs, cn, &g, QOI_NEXT_KEEP, (void **)&cp) != QOI_NEXT_OK || g.format != fmt
                    || !cp || memcmp(cp, s, raw_n) != 0) fails++;
                else if (cn == sn + 14u && cs[4] == (uint8_t)fl) container_ok = 1;
                else fails++;
                free(cs); free(cp);
            } else {
                container_ok = 2;
            }
            if (fails) rt_fail++;
            if (container_ok == 1) cok++;
            if (alpha) { sum4 += sn + 14u; px4 += px; } else { sum3 += sn + 14u; px3 += px; }
            pxn += px;
            fprintf(out, "%s,%s,%s,%s,%s,%u,%u,%zu,%zu,%zu,%zu,%d\n", id, c[2], c[3], c[11], c[4], W, H, raw_n,
                sn, sn + 14u, fails, container_ok);
            free(s); free(stream); free(dec);
        }
        if ((n % 50) == 0) fprintf(stderr, "processed %d\n", n);
    }
    fclose(in); fclose(out);
    printf("SUMMARY items=%d bad=%d rt_fail=%d container_checked=%d pixels=%llu K1=%d\n", n, bad, (int)rt_fail, cok,
        (unsigned long long)pxn, QN_RGB_K1);
    printf("BYTES rgb24=%llu rgba32=%llu total=%llu\n", (unsigned long long)sum3, (unsigned long long)sum4,
        (unsigned long long)(sum3 + sum4));
    if (pxn) printf("BPP rgb24=%.4f rgba32=%.4f total=%.4f\n", px3 ? 8.0 * (double)sum3 / (double)px3 : 0.0,
        px4 ? 8.0 * (double)sum4 / (double)px4 : 0.0, 8.0 * (double)(sum3 + sum4) / (double)pxn);
    return (bad || rt_fail) ? 1 : 0;
}
