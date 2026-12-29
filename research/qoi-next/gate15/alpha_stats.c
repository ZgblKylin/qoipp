/* gate15 alpha/hidden-colour raw statistics (bench-only, reads raw bytes).
 * usage: alpha_stats rgba|yuva W H RAW
 * prints: format,alpha_pixels,alpha_zero,alpha_min,alpha_max,alpha_unique,hidden_nonzero_rgb_or_y,hidden_nonzero_chroma
 */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>

static unsigned char seen[256];
static int amin = 255, amax = 0, auniq = 0;
static void note(unsigned a) { if (!seen[a]) { seen[a] = 1; auniq++; } if ((int)a < amin) amin = (int)a; if ((int)a > amax) amax = (int)a; }

int main(int argc, char **argv) {
    if (argc != 5) { fprintf(stderr, "usage: alpha_stats rgba|yuva W H RAW\n"); return 2; }
    const char *fmt = argv[1]; uint32_t w = (uint32_t)strtoul(argv[2], 0, 10), h = (uint32_t)strtoul(argv[3], 0, 10);
    FILE *f = fopen(argv[4], "rb"); if (!f) { fprintf(stderr, "cannot open %s\n", argv[4]); return 3; }
    if (strcmp(fmt, "rgba") == 0) {
        size_t n = (size_t)w * h; unsigned char *b = (unsigned char*)malloc(n * 4);
        if (!b || fread(b, 1, n * 4, f) != n * 4) { fprintf(stderr, "read fail\n"); return 4; }
        uint64_t zero = 0, hidden = 0;
        for (size_t i = 0; i < n; i++) { unsigned char a = b[i*4+3]; note(a); if (a == 0) { zero++; if (b[i*4] || b[i*4+1] || b[i*4+2]) hidden++; } }
        printf("rgba,%zu,%llu,%d,%d,%d,%llu,0\n", n, (unsigned long long)zero, amin, amax, auniq, (unsigned long long)hidden);
        free(b); fclose(f); return 0;
    } else if (strcmp(fmt, "yuva") == 0) {
        uint32_t cw = (w + 1u) / 2u, ch = (h + 1u) / 2u; size_t ysz = (size_t)w * h, csz = (size_t)cw * ch;
        unsigned char *b = (unsigned char*)malloc(2 * ysz + 2 * csz);
        if (!b || fread(b, 1, 2 * ysz + 2 * csz, f) != 2 * ysz + 2 * csz) { fprintf(stderr, "read fail\n"); return 4; }
        const unsigned char *Y = b, *U = b + ysz, *V = U + csz, *A = V + csz;
        uint64_t zero = 0, hidden_y = 0, hidden_c = 0;
        for (size_t i = 0; i < ysz; i++) { note(A[i]); if (A[i] == 0) { zero++; if (Y[i]) hidden_y++; } }
        for (uint32_t by = 0; by < ch; by++) for (uint32_t bx = 0; bx < cw; bx++) {
            size_t ci = (size_t)by * cw + bx; if (!U[ci] && !V[ci]) continue;
            uint32_t x0 = 2u * bx, x1 = x0 + 1u < w ? x0 + 1u : x0, y0 = 2u * by, y1 = y0 + 1u < h ? y0 + 1u : y0;
            size_t i0 = (size_t)y0 * w + x0, i1 = (size_t)y0 * w + x1, i2 = (size_t)y1 * w + x0, i3 = (size_t)y1 * w + x1;
            if (!A[i0] || !A[i1] || !A[i2] || !A[i3]) hidden_c++;
        }
        printf("yuva,%zu,%llu,%d,%d,%d,%llu,%llu\n", ysz, (unsigned long long)zero, amin, amax, auniq, (unsigned long long)hidden_y, (unsigned long long)hidden_c);
        free(b); fclose(f); return 0;
    }
    fprintf(stderr, "bad format\n"); return 2;
}
