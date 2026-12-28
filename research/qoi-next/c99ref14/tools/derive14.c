/* derive14.c - deterministic derivations of new-layout raw images from existing raw corpora.
 * Tooling only; not part of the reference core or its line budget. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned char *slurp(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb");
    unsigned char *p;
    long sz;
    if (!f) return 0;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return 0; }
    sz = ftell(f);
    if (sz < 0) { fclose(f); return 0; }
    rewind(f);
    p = (unsigned char *)malloc((size_t)sz ? (size_t)sz : 1);
    if (p && sz && fread(p, 1, (size_t)sz, f) != (size_t)sz) { free(p); p = 0; }
    fclose(f);
    *n = (size_t)sz;
    return p;
}
static int dump(const char *path, const void *p, size_t n) {
    FILE *f = fopen(path, "wb");
    if (!f) return 0;
    if (n && fwrite(p, 1, n, f) != n) { fclose(f); return 0; }
    return fclose(f) == 0;
}
static uint8_t clamp8(int v) { return (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v); }

int main(int argc, char **argv) {
    uint32_t w, h;
    size_t n = 0;
    unsigned char *in, *out;
    if (argc != 6) {
        fprintf(stderr, "usage: derive14 rgb_to_i444|rgba_to_yuva444p|i420_to_i422|yuva_to_yuva422p w h in out\n");
        return 2;
    }
    w = (uint32_t)strtoul(argv[2], 0, 10);
    h = (uint32_t)strtoul(argv[3], 0, 10);
    in = slurp(argv[4], &n);
    if (!in) return 3;
    if (!strcmp(argv[1], "rgb_to_i444") || !strcmp(argv[1], "rgba_to_yuva444p")) {
        int rgba = !strcmp(argv[1], "rgba_to_yuva444p");
        size_t px = (size_t)w * h, osz = px * (rgba ? 4u : 3u);
        if (n != px * (rgba ? 4u : 3u)) { free(in); return 4; }
        out = (unsigned char *)malloc(osz);
        if (!out) { free(in); return 5; }
        for (size_t i = 0; i < px; i++) {
            int r = in[i * (rgba ? 4u : 3u)], g = in[i * (rgba ? 4u : 3u) + 1u], b = in[i * (rgba ? 4u : 3u) + 2u];
            int y = (77 * r + 150 * g + 29 * b + 128) >> 8;
            int u = ((-43 * r - 85 * g + 128 * b + 128) >> 8) + 128;
            int v = ((128 * r - 107 * g - 21 * b + 128) >> 8) + 128;
            out[i] = (uint8_t)y; out[px + i] = clamp8(u); out[2u * px + i] = clamp8(v);
            if (rgba) out[3u * px + i] = in[i * 4u + 3u];
        }
        if (!dump(argv[5], out, osz)) { free(in); free(out); return 6; }
        free(in); free(out);
        return 0;
    }
    {
        int alpha = !strcmp(argv[1], "yuva_to_yuva422p");
        int is422 = !strcmp(argv[1], "i420_to_i422");
        uint32_t cw = (w + 1u) / 2u, ch = (h + 1u) / 2u;
        size_t ysz = (size_t)w * h, csz = (size_t)cw * ch, osz = ysz + 2u * (size_t)cw * h + (alpha ? ysz : 0u);
        if ((!alpha && !is422) || n != ysz + 2u * csz + (alpha ? ysz : 0u)) { free(in); return 4; }
        out = (unsigned char *)malloc(osz);
        if (!out) { free(in); return 5; }
        memcpy(out, in, ysz);
        for (uint32_t y = 0; y < h; y++) {
            memcpy(out + ysz + (size_t)y * cw, in + ysz + (size_t)(y / 2u) * cw, cw);
            memcpy(out + ysz + (size_t)cw * h + (size_t)y * cw, in + ysz + csz + (size_t)(y / 2u) * cw, cw);
        }
        if (alpha) memcpy(out + ysz + 2u * (size_t)cw * h, in + ysz + 2u * csz, ysz);
        if (!dump(argv[5], out, osz)) { free(in); free(out); return 6; }
        free(in); free(out);
        return 0;
    }
}
