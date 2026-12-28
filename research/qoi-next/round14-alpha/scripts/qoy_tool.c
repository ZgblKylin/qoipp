/* Upstream QOY YCbCr420A encoder/decoder with raw planar roundtrip.
 * Uses unmodified third_party/qoy.h; layout pack/unpack mirrors the benchmark plugin. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define QOY_NO_STDIO
#define QOY_IMPLEMENTATION
#include "qoy.h"

static unsigned char *slurp(const char *p, size_t *n) {
    FILE *f = fopen(p, "rb"); unsigned char *b; long sz;
    if (!f) return 0;
    fseek(f, 0, SEEK_END); sz = ftell(f); rewind(f);
    b = (unsigned char *)malloc((size_t)sz ? (size_t)sz : 1);
    if (!b || (sz && fread(b, 1, (size_t)sz, f) != (size_t)sz)) { free(b); b = 0; }
    fclose(f); *n = (size_t)sz; return b;
}
static size_t need_bytes(unsigned w, unsigned h, int ch) {
    size_t cw = (w + 1u) / 2u, chh = (h + 1u) / 2u;
    return ch == 4 ? 2u * (size_t)w * h + 2u * cw * chh : (size_t)w * h + 2u * cw * chh;
}
/* planar -> native block layout (identical to perf_qoy_plugin.c p13_prepare) */
static unsigned char *pack_blocks(const unsigned char *raw, unsigned w, unsigned h, int ch) {
    size_t cw = (w + 1u) / 2u, chh = (h + 1u) / 2u, ysz = (size_t)w * h, csz = cw * chh;
    size_t nb = (size_t)qoy_ycbcra_size((int)w, (int)h, ch);
    unsigned char *out = (unsigned char *)calloc(nb + 4u, 1u), *dst = out;
    const unsigned char *Y = raw, *U = raw + ysz, *V = U + csz, *A = ch == 4 ? V + csz : 0;
    if (!out) return 0;
    for (unsigned by = 0; by < chh; ++by) {
        unsigned yt = 2u * by, yb = yt + 1u < h ? yt + 1u : h - 1u;
        for (unsigned bx = 0; bx < cw; ++bx) {
            unsigned x0 = 2u * bx, x1 = x0 + 1u < w ? x0 + 1u : w - 1u;
            size_t i0 = (size_t)yt * w + x0, i1 = (size_t)yb * w + x0;
            size_t i2 = (size_t)yt * w + x1, i3 = (size_t)yb * w + x1;
            size_t ci = (size_t)by * cw + bx;
            dst[0] = Y[i0]; dst[1] = Y[i1]; dst[2] = Y[i2]; dst[3] = Y[i3];
            dst[4] = U[ci]; dst[5] = V[ci];
            if (ch == 4) { dst[6] = A[i0]; dst[7] = A[i1]; dst[8] = A[i2]; dst[9] = A[i3]; }
            dst += ch == 4 ? 10u : 6u;
        }
    }
    return out;
}
/* native block layout -> planar */
static unsigned char *unpack_blocks(const unsigned char *src, unsigned w, unsigned h, int ch) {
    size_t cw = (w + 1u) / 2u, chh = (h + 1u) / 2u, ysz = (size_t)w * h, csz = cw * chh;
    unsigned char *raw = (unsigned char *)calloc(need_bytes(w, h, ch), 1u);
    unsigned char *Y = raw, *U = raw + ysz, *V = U + csz, *A = ch == 4 ? V + csz : 0;
    if (!raw) return 0;
    for (unsigned by = 0; by < chh; ++by) {
        unsigned yt = 2u * by, yb = yt + 1u < h ? yt + 1u : h - 1u;
        for (unsigned bx = 0; bx < cw; ++bx) {
            unsigned x0 = 2u * bx, x1 = x0 + 1u < w ? x0 + 1u : w - 1u;
            size_t i0 = (size_t)yt * w + x0, i1 = (size_t)yb * w + x0;
            size_t i2 = (size_t)yt * w + x1, i3 = (size_t)yb * w + x1;
            size_t ci = (size_t)by * cw + bx;
            Y[i0] = src[0]; Y[i1] = src[1]; Y[i2] = src[2]; Y[i3] = src[3];
            U[ci] = src[4]; V[ci] = src[5];
            if (ch == 4) { A[i0] = src[6]; A[i1] = src[7]; A[i2] = src[8]; A[i3] = src[9]; }
            src += ch == 4 ? 10u : 6u;
        }
    }
    return raw;
}
int main(int argc, char **argv) {
    if (argc != 6) return 2;
    int ch = atoi(argv[1]);
    unsigned w = (unsigned)strtoul(argv[2], 0, 10), h = (unsigned)strtoul(argv[3], 0, 10);
    size_t n = 0;
    if (ch != 3 && ch != 4) return 2;
    unsigned char *raw = slurp(argv[4], &n);
    if (!raw || n != need_bytes(w, h, ch)) return 3;
    unsigned char *prepared = pack_blocks(raw, w, h, ch);
    if (!prepared) return 4;
    qoy_desc d; memset(&d, 0, sizeof d);
    d.width = w; d.height = h; d.channels = (unsigned char)ch; d.colorspace = QOY_COLORSPACE_SRGB;
    int len = 0;
    void *stream = qoy_encode(prepared, &d, &len, ch, QOY_FORMAT_YCBCR420A);
    if (!stream || len <= 0) return 5;
    { FILE *f = fopen(argv[5], "wb"); if (!f || fwrite(stream, 1, (size_t)len, f) != (size_t)len) return 6; fclose(f); }
    qoy_desc d2; memset(&d2, 0, sizeof d2);
    void *dec = qoy_decode(stream, len, &d2, ch, QOY_FORMAT_YCBCR420A);
    if (!dec) return 7;
    size_t nb = (size_t)qoy_ycbcra_size((int)w, (int)h, ch);
    if (d2.width != w || d2.height != h || memcmp(dec, prepared, nb)) return 8;
    unsigned char *back = unpack_blocks((const unsigned char *)dec, w, h, ch);
    if (!back || memcmp(back, raw, n)) return 9;
    { const unsigned char *sb = (const unsigned char *)stream;
      if (!(sb[0]=='q'&&sb[1]=='o'&&sb[2]=='y'&&sb[3]=='f')) return 10; }
    printf("OK qoy channels=%d bytes=%d width=%u height=%u native_and_planar_equal=1\n", ch, len, w, h);
    QOY_FREE(stream); QOY_FREE(dec); free(prepared); free(back); free(raw);
    return 0;
}
