/* bench_v2.c - byte comparison bench for QNC3 v2 prototype.
 * Compile with -DBENCH_HEADER='"path/to/qoi_next.h"' -DQN_LABEL='"v2"'.
 * Reads a perf14 manifest TSV and writes id,layout,...,qn_ok,qn_bytes,up_name,up_ok,up_bytes.
 * Upstream: qoi.h for RGB/RGBA, qoy.h for I420/YUVA420P (native layout prepared outside). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#define QOI_NEXT_IMPLEMENTATION
#include BENCH_HEADER
#define QOI_IMPLEMENTATION
#define QOI_NO_STDIO
#include "qoi.h"
#define QOY_IMPLEMENTATION
#define QOY_NO_STDIO
#include "qoy.h"

static uint32_t qoy_planar_to_native(const uint8_t *raw, uint32_t w, uint32_t h, int channels, uint8_t **out, size_t *out_n) {
    uint32_t cw = (w + 1u) / 2u, ch = (h + 1u) / 2u, by, bx;
    size_t ysz = (size_t)w * h, csz = (size_t)cw * ch, n = (size_t)qoy_ycbcra_size((int)w, (int)h, channels);
    const uint8_t *Y = raw, *U = raw + ysz, *V = U + csz, *A = channels == 4 ? V + csz : 0;
    uint8_t *dst = (uint8_t *)calloc(n + 4u, 1u), *p = dst; /* upstream qoy may read a few bytes past n on odd sizes (perf14 plugin also pads 4) */
    if (!dst) return 1;
    for (by = 0; by < ch; by++) {
        uint32_t yt = 2u * by, yb = yt + 1u < h ? yt + 1u : h - 1u;
        for (bx = 0; bx < cw; bx++) {
            uint32_t x0 = 2u * bx, x1 = x0 + 1u < w ? x0 + 1u : w - 1u;
            size_t i0 = (size_t)yt * w + x0, i1 = (size_t)yb * w + x0, i2 = (size_t)yt * w + x1, i3 = (size_t)yb * w + x1, ci = (size_t)by * cw + bx;
            p[0] = Y[i0]; p[1] = Y[i1]; p[2] = Y[i2]; p[3] = Y[i3]; p[4] = U[ci]; p[5] = V[ci];
            if (channels == 4) { p[6] = A[i0]; p[7] = A[i1]; p[8] = A[i2]; p[9] = A[i3]; }
            p += channels == 4 ? 10u : 6u;
        }
    }
    *out = dst; *out_n = n; return 0;
}
static int layout_id(const char *s) {
    if (!strcmp(s, "rgb24")) return 0;
    if (!strcmp(s, "rgba32")) return 1;
    if (!strcmp(s, "i420")) return 2;
    if (!strcmp(s, "yuva420p")) return 3;
    return -1;
}
int main(int argc, char **argv) {
    FILE *in, *out; char line[4096];
    if (argc < 3) { fprintf(stderr, "usage: %s manifest.tsv out.tsv\n", argv[0]); return 2; }
    in = fopen(argv[1], "rb"); if (!in) { perror("manifest"); return 2; }
    out = fopen(argv[2], "wb"); if (!out) { perror("out"); fclose(in); return 2; }
    fprintf(out, "id\tlayout\tstratum\tcategory\twidth\theight\traw_bytes\tqn_ok\tqn_bytes\tup_name\tup_ok\tup_bytes\n");
    if (!fgets(line, sizeof line, in)) { fclose(in); fclose(out); return 2; }
    while (fgets(line, sizeof line, in)) {
        char *f[9]; int nf = 0; char *tok = strtok(line, "\t\r\n");
        while (tok && nf < 9) { f[nf++] = tok; tok = strtok(0, "\t\r\n"); }
        if (nf < 9) continue;
        { const char *id = f[0], *layout = f[1], *stratum = f[2], *cat = f[3];
          uint32_t w = (uint32_t)strtoul(f[4], 0, 10), h = (uint32_t)strtoul(f[5], 0, 10);
          const char *raw_path = f[6]; size_t raw_bytes = (size_t)strtoull(f[7], 0, 10);
          int fmt = layout_id(layout);
          uint8_t *raw = (uint8_t *)malloc(raw_bytes ? raw_bytes : 1);
          uint8_t *qn = 0; size_t qn_n = 0; int qn_ok = 0, up_ok = 0; size_t up_n = 0; const char *up_name = "-";
          FILE *rf;
          if (!raw) return 3;
          rf = fopen(raw_path, "rb");
          if (!rf || fread(raw, 1, raw_bytes, rf) != raw_bytes) { fprintf(stderr, "raw read fail %s\n", raw_path); if (rf) fclose(rf); free(raw); return 4; }
          fclose(rf);
          if (fmt >= 0) {
              qoi_next_desc d, dd; void *dec = 0; int r;
              memset(&d, 0, sizeof d); d.width = w; d.height = h; d.format = (uint32_t)fmt;
              r = qoi_next_encode(raw, &d, &qn, &qn_n);
              if (r == QOI_NEXT_OK && qn) {
                  r = qoi_next_decode(qn, qn_n, &dd, QOI_NEXT_KEEP, &dec);
                  if (r == QOI_NEXT_OK && dec && dd.width == w && dd.height == h && dd.format == (uint32_t)fmt && memcmp(raw, dec, raw_bytes) == 0) qn_ok = 1;
              }
              if (dec) free(dec);
              free(qn);
          }
          if (!getenv("BENCH_SKIP_UPSTREAM") && (fmt == 0 || fmt == 1)) {
              qoi_desc qd; int len = 0; void *enc, *dec; unsigned ch = fmt == 0 ? 3u : 4u;
              memset(&qd, 0, sizeof qd); qd.width = w; qd.height = h; qd.channels = (unsigned char)ch; qd.colorspace = QOI_SRGB;
              enc = qoi_encode(raw, &qd, &len);
              if (enc && len > 0) {
                  dec = qoi_decode(enc, len, &qd, (int)ch);
                  if (dec && memcmp(dec, raw, raw_bytes) == 0) up_ok = 1;
                  if (dec) free(dec);
                  up_n = (size_t)len; up_name = "qoi";
              }
              if (enc) free(enc);
          } else if (!getenv("BENCH_SKIP_UPSTREAM") && (fmt == 2 || fmt == 3)) {
              int channels = fmt == 2 ? 3 : 4; uint8_t *nat = 0; size_t nat_n = 0, rn = (size_t)qoy_ycbcra_size((int)w, (int)h, channels);
              if (qoy_planar_to_native(raw, w, h, channels, &nat, &nat_n) == 0) {
                  qoy_desc qd; int len = 0; void *enc, *dec;
                  memset(&qd, 0, sizeof qd); qd.width = w; qd.height = h; qd.channels = (unsigned char)channels; qd.colorspace = QOY_COLORSPACE_SRGB;
                  enc = qoy_encode(nat, &qd, &len, channels, QOY_FORMAT_YCBCR420A);
                  if (enc && len > 0) {
                      dec = qoy_decode(enc, len, &qd, channels, QOY_FORMAT_YCBCR420A);
                      if (dec && qoy_ycbcra_size((int)w, (int)h, channels) == (int)nat_n && memcmp(dec, nat, nat_n) == 0) up_ok = 1;
                      if (dec) free(dec);
                      up_n = (size_t)len; up_name = "qoy";
                  }
                  if (enc) free(enc);
                  free(nat);
              }
              (void)rn;
          }
          fprintf(out, "%s\t%s\t%s\t%s\t%u\t%u\t%zu\t%d\t%zu\t%s\t%d\t%zu\n", id, layout, stratum, cat, w, h, raw_bytes, qn_ok, qn_n, up_name, up_ok, up_n);
          free(raw);
        }
    }
    fclose(in); fclose(out);
    return 0;
}
