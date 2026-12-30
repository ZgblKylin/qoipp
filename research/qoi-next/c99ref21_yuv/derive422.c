/* Deterministic RGB24/RGBA32 -> planar YUV derivation for c99ref21 4:2:2 testing.
 * Frozen BT.601 limited-range integer formula (same as bin/data); 2x2 box for 4:2:0,
 * pure horizontal 2x1 box for 4:2:2 (odd width replicates the last column); rgb24 alpha = 255.
 * Usage: derive422 TOOL_TSV OUTROOT. TSV rows: id<TAB>src_path<TAB>layout<TAB>w<TAB>h. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned char clamp8(int v) {
    if (v < 0) return 0u;
    if (v > 255) return 255u;
    return (unsigned char)v;
}
static int write_file(const char *path, const unsigned char *y, size_t yn, const unsigned char *u,
    size_t un, const unsigned char *v, const unsigned char *a) {
    FILE *f = fopen(path, "wb");
    int ok;
    if (!f) return 0;
    ok = fwrite(y, 1, yn, f) == yn && fwrite(u, 1, un, f) == un && fwrite(v, 1, un, f) == un;
    if (ok && a) ok = fwrite(a, 1, yn, f) == yn;
    if (fclose(f) != 0) ok = 0;
    return ok;
}
static int derive_one(const char *id, const char *src, const char *layout, uint32_t W, uint32_t H,
    const char *outroot) {
    size_t px = (size_t)W * H, cw = ((size_t)W + 1u) / 2u, ch = ((size_t)H + 1u) / 2u;
    size_t ch422 = H, bpp = strcmp(layout, "rgba32") == 0 ? 4u : 3u;
    size_t sn = px * bpp, i;
    unsigned char *s = 0, *Y = 0, *A = 0, *U4 = 0, *V4 = 0, *U2 = 0, *V2 = 0, *ru = 0, *rv = 0;
    FILE *f = fopen(src, "rb");
    int ok = 0;
    char path[4096];
    if (!f) return 0;
    s = (unsigned char *)malloc(sn);
    if (!s || fread(s, 1, sn, f) != sn) { fclose(f); free(s); return 0; }
    fclose(f);
    Y = (unsigned char *)malloc(px);
    A = (unsigned char *)malloc(px);
    U4 = (unsigned char *)malloc(cw * ch);
    V4 = (unsigned char *)malloc(cw * ch);
    U2 = (unsigned char *)malloc(cw * ch422);
    V2 = (unsigned char *)malloc(cw * ch422);
    ru = (unsigned char *)malloc(2u * W);
    rv = (unsigned char *)malloc(2u * W);
    if (!Y || !A || !U4 || !V4 || !U2 || !V2 || !ru || !rv) goto done;
    {
        uint32_t y;
        size_t xc;
        for (y = 0; y < H; y += 2u) {
            unsigned r;
            for (r = 0; r < 2u; r++) {
                uint32_t yy = y + r;
                unsigned char *urow = ru + r * W, *vrow = rv + r * W;
                if (yy >= H) {
                    memcpy(urow, ru, W);
                    memcpy(vrow, rv, W);
                    continue;
                }
                for (i = 0; i < W; i++) {
                    const unsigned char *p = s + ((size_t)yy * W + i) * bpp;
                    int R = p[0], G = p[1], B = p[2];
                    Y[(size_t)yy * W + i] = clamp8(((66 * R + 129 * G + 25 * B + 128) >> 8) + 16);
                    urow[i] = clamp8(((-38 * R - 74 * G + 112 * B + 128) >> 8) + 128);
                    vrow[i] = clamp8(((112 * R - 94 * G - 18 * B + 128) >> 8) + 128);
                    A[(size_t)yy * W + i] = bpp == 4u ? p[3] : 255u;
                }
                for (xc = 0; xc < cw; xc++) {
                    size_t x0 = 2u * xc, x1 = x0 + 1u < W ? x0 + 1u : W - 1u;
                    U2[(size_t)yy * cw + xc] = (unsigned char)((urow[x0] + urow[x1] + 1u) >> 1);
                    V2[(size_t)yy * cw + xc] = (unsigned char)((vrow[x0] + vrow[x1] + 1u) >> 1);
                }
            }
            for (xc = 0; xc < cw; xc++) {
                size_t x0 = 2u * xc, x1 = x0 + 1u < W ? x0 + 1u : W - 1u;
                unsigned us = ru[x0] + ru[x1] + ru[W + x0] + ru[W + x1];
                unsigned vs = rv[x0] + rv[x1] + rv[W + x0] + rv[W + x1];
                U4[(size_t)(y / 2u) * cw + xc] = (unsigned char)((us + 2u) >> 2);
                V4[(size_t)(y / 2u) * cw + xc] = (unsigned char)((vs + 2u) >> 2);
            }
        }
    }
    snprintf(path, sizeof path, "%s/i420/%s.raw", outroot, id);
    if (!write_file(path, Y, px, U4, cw * ch, V4, 0)) goto done;
    snprintf(path, sizeof path, "%s/yuva420p/%s.raw", outroot, id);
    if (!write_file(path, Y, px, U4, cw * ch, V4, A)) goto done;
    snprintf(path, sizeof path, "%s/i422/%s.raw", outroot, id);
    if (!write_file(path, Y, px, U2, cw * ch422, V2, 0)) goto done;
    snprintf(path, sizeof path, "%s/yuva422p/%s.raw", outroot, id);
    if (!write_file(path, Y, px, U2, cw * ch422, V2, A)) goto done;
    ok = 1;
done:
    free(s); free(Y); free(A); free(U4); free(V4); free(U2); free(V2); free(ru); free(rv);
    return ok;
}
int main(int argc, char **argv) {
    FILE *f;
    char line[8192];
    int header = 1, n = 0, bad = 0;
    if (argc != 3) { fprintf(stderr, "usage: derive422 TASK_TSV OUTROOT\n"); return 2; }
    f = fopen(argv[1], "rb");
    if (!f) { fprintf(stderr, "cannot open %s\n", argv[1]); return 2; }
    while (fgets(line, sizeof line, f)) {
        char *c[6];
        int nc = 0;
        char *q = line;
        size_t len = strlen(line);
        while (len && (line[len - 1] == '\n' || line[len - 1] == '\r')) line[--len] = 0;
        if (!len) continue;
        c[nc++] = q;
        while (*q && nc < 6) { if (*q == '\t') { *q = 0; c[nc++] = q + 1; } q++; }
        if (header) { header = 0; continue; }
        if (nc < 5) continue;
        if (!derive_one(c[0], c[1], c[2], (uint32_t)strtoul(c[3], 0, 10), (uint32_t)strtoul(c[4], 0, 10),
            argv[2])) {
            fprintf(stderr, "derive failed: %s\n", c[0]);
            bad++;
        }
        n++;
        if ((n % 50) == 0) fprintf(stderr, "derived %d items\n", n);
    }
    fclose(f);
    printf("DERIVE items=%d failures=%d\n", n, bad);
    return bad ? 1 : 0;
}
