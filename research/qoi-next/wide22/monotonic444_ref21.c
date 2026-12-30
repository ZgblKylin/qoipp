/* Same-source monotonicity check: derived I420 < I422 < I444 (and YUVA variants).
 * wide22 copy of research/qoi-next/c99ref21_yuv/monotonic444.c; the only substantive change is
 * the build include path: I444/YUVA444P now use the frozen c99ref21_core
 * qoi_unified.h qpu_encode_planar444 (was exp20_unified in round21).
 * Reads derive task TSV (id,src_path,layout,w,h); derives BT.601 samples in memory; encodes
 * I420/YUVA420P/I422/YUVA422P with c99ref21_yuv (QNC4) and I444/YUVA444P with
 * c99ref21_core qpu_encode_planar444. Usage: monotonic444 TASK_TSV OUT_CSV. */
#define QOI_NEXT_IMPLEMENTATION
#include "qoi_yuv.h"
#define QOI_UNIFIED_IMPLEMENTATION
#include "qoi_unified.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned char clamp8(int v) {
    if (v < 0) return 0u;
    if (v > 255) return 255u;
    return (unsigned char)v;
}
static unsigned char *read_file(const char *path, size_t *out_n) {
    FILE *f = fopen(path, "rb");
    long sz;
    unsigned char *p;
    if (!f) return 0;
    if (fseek(f, 0, SEEK_END) != 0 || (sz = ftell(f)) < 0 || fseek(f, 0, SEEK_SET) != 0) { fclose(f); return 0; }
    p = (unsigned char *)malloc((size_t)sz ? (size_t)sz : 1u);
    if (!p) { fclose(f); return 0; }
    if (fread(p, 1, (size_t)sz, f) != (size_t)sz) { free(p); fclose(f); return 0; }
    fclose(f);
    *out_n = (size_t)sz;
    return p;
}
static size_t enc_qnc3(const unsigned char *raw, uint32_t w, uint32_t h, uint32_t fmt) {
    qoi_next_desc d;
    unsigned char *s = 0;
    size_t sn = 0;
    int r;
    memset(&d, 0, sizeof d);
    d.width = w;
    d.height = h;
    d.format = fmt;
    r = qoi_next_encode(raw, &d, &s, &sn);
    if (r != QOI_NEXT_OK || !s) return 0;
    free(s);
    return sn;
}
int main(int argc, char **argv) {
    FILE *in, *out;
    char line[8192];
    int hdr = 1, n = 0, bad = 0;
    uint64_t sum_s[6] = { 0, 0, 0, 0, 0, 0 };
    int mono_a = 0, mono_b = 0, mono_c = 0, mono_d = 0, mono_joint = 0, mono_jointa = 0;
    if (argc != 3) { fprintf(stderr, "usage: monotonic444 TASK_TSV OUT_CSV\n"); return 2; }
    in = fopen(argv[1], "rb");
    out = fopen(argv[2], "wb");
    if (!in || !out) { fprintf(stderr, "cannot open task/out\n"); return 2; }
    fprintf(out, "id,source_layout,width,height,raw_i420,raw_i422,raw_i444,raw_yuva420p,raw_yuva422p,raw_yuva444p,");
    fprintf(out, "i420,i422,i444,yuva420p,yuva422p,yuva444p,mono_420_422,");
    fprintf(out, "mono_422_444,mono_a420_422,mono_a422_444,mono_joint,mono_joint_a\n");
    while (fgets(line, sizeof line, in)) {
        char *c[6];
        int nc = 0;
        char *q = line;
        size_t len = strlen(line), px, cw, ch, src_n = 0;
        uint32_t W, H, y, x, xc;
        unsigned char *s, *Y, *A, *U4, *V4, *U2, *V2, *Uf, *Vf, *raw420, *raw422, *raw444;
        unsigned char *capbuf;
        size_t s420, s422, s444, s_y420, s_y422, s_y444, caps;
        int m1, m2, m3, m4, j1, j2;
        while (len && (line[len - 1] == '\n' || line[len - 1] == '\r')) line[--len] = 0;
        if (!len) continue;
        c[nc++] = q;
        while (*q && nc < 6) { if (*q == '\t') { *q = 0; c[nc++] = q + 1; } q++; }
        if (hdr) { hdr = 0; continue; }
        if (nc < 5) continue;
        W = (uint32_t)strtoul(c[3], 0, 10);
        H = (uint32_t)strtoul(c[4], 0, 10);
        px = (size_t)W * H;
        cw = ((size_t)W + 1u) / 2u;
        ch = ((size_t)H + 1u) / 2u;
        s = read_file(c[1], &src_n);
        if (!s || src_n != px * (strcmp(c[2], "rgba32") == 0 ? 4u : 3u)) { bad++; free(s); continue; }
        Y = (unsigned char *)malloc(px);
        A = (unsigned char *)malloc(px);
        U4 = (unsigned char *)malloc(cw * ch);
        V4 = (unsigned char *)malloc(cw * ch);
        U2 = (unsigned char *)malloc(cw * H);
        V2 = (unsigned char *)malloc(cw * H);
        Uf = (unsigned char *)malloc(px);
        Vf = (unsigned char *)malloc(px);
        raw420 = (unsigned char *)malloc(2u * px + 2u * cw * ch);
        raw422 = (unsigned char *)malloc(2u * px + 2u * cw * H);
        raw444 = (unsigned char *)malloc(4u * px);
        caps = 12u + px * 5u;
        capbuf = (unsigned char *)malloc(caps);
        if (!Y || !A || !U4 || !V4 || !U2 || !V2 || !Uf || !Vf || !raw420 || !raw422 || !raw444 || !capbuf) {
            bad++;
            goto item_done;
        }
        {
            unsigned r;
            for (y = 0; y < H; y += 2u) {
                for (r = 0; r < 2u; r++) {
                    uint32_t yy = y + r;
                    if (yy >= H) break;
                    for (x = 0; x < W; x++) {
                        const unsigned char *p = s + ((size_t)yy * W + x) * (strcmp(c[2], "rgba32") == 0 ? 4u : 3u);
                        int R = p[0], G = p[1], B = p[2];
                        Y[(size_t)yy * W + x] = clamp8(((66 * R + 129 * G + 25 * B + 128) >> 8) + 16);
                        Uf[(size_t)yy * W + x] = clamp8(((-38 * R - 74 * G + 112 * B + 128) >> 8) + 128);
                        Vf[(size_t)yy * W + x] = clamp8(((112 * R - 94 * G - 18 * B + 128) >> 8) + 128);
                        A[(size_t)yy * W + x] = strcmp(c[2], "rgba32") == 0 ? p[3] : 255u;
                    }
                    for (xc = 0; xc < cw; xc++) {
                        size_t x0 = 2u * xc, x1 = x0 + 1u < W ? x0 + 1u : W - 1u;
                        U2[(size_t)yy * cw + xc] = (unsigned char)((Uf[(size_t)yy * W + x0] + Uf[(size_t)yy * W + x1] + 1u) >> 1);
                        V2[(size_t)yy * cw + xc] = (unsigned char)((Vf[(size_t)yy * W + x0] + Vf[(size_t)yy * W + x1] + 1u) >> 1);
                    }
                }
                {
                    uint32_t y1 = y + 1u < H ? y + 1u : y;
                    for (xc = 0; xc < cw; xc++) {
                        size_t x0 = 2u * xc, x1 = x0 + 1u < W ? x0 + 1u : W - 1u;
                        unsigned us = Uf[(size_t)y * W + x0] + Uf[(size_t)y * W + x1] + Uf[(size_t)y1 * W + x0] + Uf[(size_t)y1 * W + x1];
                        unsigned vs = Vf[(size_t)y * W + x0] + Vf[(size_t)y * W + x1] + Vf[(size_t)y1 * W + x0] + Vf[(size_t)y1 * W + x1];
                        U4[(size_t)(y / 2u) * cw + xc] = (unsigned char)((us + 2u) >> 2);
                        V4[(size_t)(y / 2u) * cw + xc] = (unsigned char)((vs + 2u) >> 2);
                    }
                }
            }
        }
        memcpy(raw420, Y, px);
        memcpy(raw420 + px, U4, cw * ch);
        memcpy(raw420 + px + cw * ch, V4, cw * ch);
        memcpy(raw420 + px + 2u * cw * ch, A, px);
        memcpy(raw422, Y, px);
        memcpy(raw422 + px, U2, cw * H);
        memcpy(raw422 + px + cw * H, V2, cw * H);
        memcpy(raw422 + px + 2u * cw * H, A, px);
        memcpy(raw444, Y, px);
        memcpy(raw444 + px, Uf, px);
        memcpy(raw444 + px * 2u, Vf, px);
        memcpy(raw444 + px * 3u, A, px);
        s420 = enc_qnc3(raw420, W, H, QOI_NEXT_I420);
        s_y420 = enc_qnc3(raw420, W, H, QOI_NEXT_YUVA420P);
        s422 = enc_qnc3(raw422, W, H, QOI_NEXT_I422);
        s_y422 = enc_qnc3(raw422, W, H, QOI_NEXT_YUVA422P);
        s444 = qpu_encode_planar444(Y, Uf, Vf, 0, W, H, capbuf, caps);
        s_y444 = qpu_encode_planar444(Y, Uf, Vf, A, W, H, capbuf, caps);
        m1 = s420 > 0 && s420 < s422;
        m2 = s422 > 0 && s422 < s444;
        m3 = s_y420 > 0 && s_y420 < s_y422;
        m4 = s_y422 > 0 && s_y422 < s_y444;
        j1 = m1 && m2;
        j2 = m3 && m4;
        if (m1) mono_a++;
        if (m2) mono_b++;
        if (m3) mono_c++;
        if (m4) mono_d++;
        if (j1) mono_joint++;
        if (j2) mono_jointa++;
        sum_s[0] += s420; sum_s[1] += s422; sum_s[2] += s444;
        sum_s[3] += s_y420; sum_s[4] += s_y422; sum_s[5] += s_y444;
        fprintf(out, "%s,%s,%u,%u,%zu,%zu,%zu,%zu,%zu,%zu,%zu,%zu,%zu,%zu,%zu,%zu,%d,%d,%d,%d,%d,%d\n",
            c[0], c[2], W, H, px + 2u * cw * ch, px + 2u * cw * H, 3u * px,
            px + 2u * cw * ch + px, px + 2u * cw * H + px, 4u * px,
            s420, s422, s444, s_y420, s_y422, s_y444, m1, m2, m3, m4, j1, j2);
        n++;
item_done:
        free(capbuf); free(raw444); free(raw422); free(raw420); free(Vf); free(Uf);
        free(V2); free(U2); free(V4); free(U4); free(A); free(Y); free(s);
        if ((n + bad) % 50 == 0) fprintf(stderr, "processed %d\n", n + bad);
    }
    fclose(in);
    fclose(out);
    printf("MONO items=%d bad=%d i420=%llu i422=%llu i444=%llu yuva420p=%llu yuva422p=%llu yuva444p=%llu\n",
        n, bad, (unsigned long long)sum_s[0], (unsigned long long)sum_s[1], (unsigned long long)sum_s[2],
        (unsigned long long)sum_s[3], (unsigned long long)sum_s[4], (unsigned long long)sum_s[5]);
    printf("MONO_COUNTS i420<i422=%d i422<i444=%d yuva420p<yuva422p=%d yuva422p<yuva444p=%d joint=%d joint_a=%d\n",
        mono_a, mono_b, mono_c, mono_d, mono_joint, mono_jointa);
    return bad ? 1 : 0;
}
