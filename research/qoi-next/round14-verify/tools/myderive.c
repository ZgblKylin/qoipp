/* Independent deterministic transforms from actual-material raws to new layouts. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef unsigned char u8;
static u8 *slurp(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb"); long sz; u8 *p;
    if (!f) return 0;
    if (fseek(f, 0, SEEK_END) || (sz = ftell(f)) < 0) { fclose(f); return 0; }
    rewind(f); p = (u8 *)malloc((size_t)sz ? (size_t)sz : 1);
    if (p && sz && fread(p, 1, (size_t)sz, f) != (size_t)sz) { free(p); p = 0; }
    fclose(f); *n = (size_t)sz; return p;
}
static int dump(const char *path, const void *p, size_t n) {
    FILE *f = fopen(path, "wb"); if (!f) return 0;
    if (n && fwrite(p, 1, n, f) != n) { fclose(f); return 0; }
    return fclose(f) == 0;
}
static int clamp(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }
static void yuv(int r, int g, int b, int *y, int *u, int *v) {
    *y = clamp((77 * r + 150 * g + 29 * b + 128) >> 8);
    *u = clamp(((-43 * r - 85 * g + 128 * b + 128) >> 8) + 128);
    *v = clamp(((128 * r - 107 * g - 21 * b + 128) >> 8) + 128);
}
int main(int argc, char **argv) {
    if (argc != 6) return 2;
    const char *mode = argv[1]; unsigned w = (unsigned)atoi(argv[2]), h = (unsigned)atoi(argv[3]);
    size_t in_n = 0; u8 *in = slurp(argv[4], &in_n); if (!in) return 3;
    unsigned cw = (w + 1u) / 2u, ch = (h + 1u) / 2u; size_t out_n = 0;
    u8 *out = 0;
    if (!strcmp(mode, "rgb_to_i444") || !strcmp(mode, "rgba_to_yuva444p")) {
        int alpha = !strcmp(mode, "rgba_to_yuva444p");
        size_t need = (size_t)w * h * (alpha ? 4u : 3u);
        if (in_n != need) { free(in); fprintf(stderr, "input size %zu != %zu\n", in_n, need); return 4; }
        out_n = (size_t)w * h * (alpha ? 4u : 3u); out = (u8 *)malloc(out_n); if (!out) { free(in); return 5; }
        size_t p = (size_t)w * h;
        for (size_t i = 0; i < p; i++) {
            const u8 *px = in + i * (alpha ? 4u : 3u); int y, u, v;
            yuv(px[0], px[1], px[2], &y, &u, &v);
            out[i] = (u8)y; out[p + i] = (u8)u; out[2 * p + i] = (u8)v;
            if (alpha) out[3 * p + i] = px[3];
        }
    } else if (!strcmp(mode, "i420_to_i422")) {
        size_t need = (size_t)w * h + 2ull * cw * ch;
        if (in_n != need) { free(in); fprintf(stderr, "input size %zu != %zu\n", in_n, need); return 4; }
        out_n = (size_t)w * h + 2ull * cw * h; out = (u8 *)malloc(out_n); if (!out) { free(in); return 5; }
        memcpy(out, in, (size_t)w * h);
        const u8 *su = in + (size_t)w * h, *sv = su + (size_t)cw * ch;
        u8 *du = out + (size_t)w * h, *dv = du + (size_t)cw * h;
        for (unsigned y = 0; y < h; y++) { unsigned sy = y / 2u; if (sy >= ch) sy = ch - 1u; memcpy(du + (size_t)y * cw, su + (size_t)sy * cw, cw); memcpy(dv + (size_t)y * cw, sv + (size_t)sy * cw, cw); }
    } else if (!strcmp(mode, "yuva_to_yuva422p")) {
        size_t need = (size_t)w * h + 2ull * cw * ch + (size_t)w * h;
        if (in_n != need) { free(in); fprintf(stderr, "input size %zu != %zu\n", in_n, need); return 4; }
        out_n = (size_t)w * h + 2ull * cw * h + (size_t)w * h; out = (u8 *)malloc(out_n); if (!out) { free(in); return 5; }
        memcpy(out, in, (size_t)w * h);
        const u8 *su = in + (size_t)w * h, *sv = su + (size_t)cw * ch, *sa = sv + (size_t)cw * ch;
        u8 *du = out + (size_t)w * h, *dv = du + (size_t)cw * h, *da = dv + (size_t)cw * h;
        for (unsigned y = 0; y < h; y++) { unsigned sy = y / 2u; if (sy >= ch) sy = ch - 1u; memcpy(du + (size_t)y * cw, su + (size_t)sy * cw, cw); memcpy(dv + (size_t)y * cw, sv + (size_t)sy * cw, cw); }
        memcpy(da, sa, (size_t)w * h);
    } else { free(in); fprintf(stderr, "unknown mode\n"); return 2; }
    free(in);
    if (!dump(argv[5], out, out_n)) { free(out); return 6; }
    printf("OK %s %ux%u raw=%zu\n", mode, w, h, out_n);
    free(out); return 0;
}
