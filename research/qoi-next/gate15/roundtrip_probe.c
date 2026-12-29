/* gate15 roundtrip diff probe (verification only; no timing).
 * usage: roundtrip_probe FORMAT(0=rgb,1=rgba,2=i420,3=yuva) W H RAW
 * prints encoded bytes, first differing raw byte offset, diff count, sample bytes. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define QOI_NEXT_IMPLEMENTATION
#include "qoi_next.h"
static size_t raw_size(int fmt, unsigned w, unsigned h) {
    size_t cw = (w + 1u) / 2u, ch = (h + 1u) / 2u;
    if (fmt == 0) return (size_t)w * h * 3u;
    if (fmt == 1) return (size_t)w * h * 4u;
    if (fmt == 2) return (size_t)w * h + 2u * cw * ch;
    return 2u * (size_t)w * h + 2u * cw * ch;
}
int main(int argc, char **argv) {
    if (argc != 5) { fprintf(stderr, "usage: roundtrip_probe fmt W H RAW\n"); return 2; }
    int fmt = atoi(argv[1]); unsigned w = (unsigned)strtoul(argv[2], 0, 10), h = (unsigned)strtoul(argv[3], 0, 10);
    size_t n = raw_size(fmt, w, h);
    FILE *f = fopen(argv[4], "rb"); if (!f) { fprintf(stderr, "open fail\n"); return 2; }
    unsigned char *raw = (unsigned char*)malloc(n); if (!raw || fread(raw, 1, n, f) != n) { fprintf(stderr, "read fail\n"); return 2; } fclose(f);
    qoi_next_desc d; memset(&d, 0, sizeof d); d.width = w; d.height = h; d.format = (uint32_t)fmt; d.flags = (fmt == 3) ? QOI_NEXT_ROW_RUN : 0u;
    unsigned char *s = 0; size_t sn = 0; int r = qoi_next_encode(raw, &d, &s, &sn);
    if (r != QOI_NEXT_OK) { printf("encode_rc=%d\n", r); return 0; }
    qoi_next_desc dd; memset(&dd, 0, sizeof dd); void *out = 0; int rr = qoi_next_decode(s, sn, &dd, (uint32_t)fmt, &out);
    size_t dn = raw_size(fmt, dd.width, dd.height);
    size_t first = (size_t)-1, cnt = 0;
    if (rr == QOI_NEXT_OK && out) { const unsigned char *o = (const unsigned char*)out; for (size_t i = 0; i < n && i < dn; i++) if (o[i] != raw[i]) { if (first == (size_t)-1) first = i; cnt++; } }
    printf("fmt=%d w=%u h=%u raw=%zu stream=%zu flags=0x%02X decode_rc=%d dn=%zu first_diff=%zu diff_count=%zu", fmt, w, h, n, sn, sn > 4 ? s[4] : 0, rr, dn, first, cnt);
    if (first != (size_t)-1) { const unsigned char *o = (const unsigned char*)out; size_t i = first; printf(" raw[%zu]=0x%02X dec=0x%02X dec_w=%u dec_h=%u dec_fmt=%u", i, raw[i], o[i], dd.width, dd.height, dd.format); }
    printf("\n");
    if (out) free(out); if (s) free(s); free(raw);
    return 0;
}
