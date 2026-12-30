/* real_check_exp23.c - derive 449 full-resolution 4:4:4 items from bin/data rgb24/rgba32
 * (BT.601 limited-range integer formula from c99ref21_yuv/monotonic444.c), encode/decode
 * I444/YUVA444P with the 32x1 and 16x1 geometries, compare against frozen QP baseline. */
#define QOI_NEXT_IMPLEMENTATION
#include "qoi_yuv444_exp.h"
#ifndef EXP23_NO_QP
#define QOI_UNIFIED_IMPLEMENTATION
#include "qoi_unified.h"
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned char clamp8(int v) { if (v < 0) return 0u; if (v > 255) return 255u; return (unsigned char)v; }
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
    const char *manifest, *out_path, *mono_path = 0;
    int step = 1, use_qp = 0;
    FILE *in, *out, *mono = 0;
    char line[16384];
    int hdr = 1, n = 0, bad = 0, rt_fail = 0, qp_mismatch = 0, mono_hdr = 1;
    uint64_t sum_i420 = 0, sum_i422 = 0, sum_qp_i444 = 0, sum_qp_yuva = 0;
    uint64_t sum_i444_32 = 0, sum_yuva_32 = 0, sum_i444_16 = 0, sum_yuva_16 = 0;
    uint64_t sum_px = 0;
    uint64_t sum_i444_32_c = 0, sum_yuva_32_c = 0, sum_i444_16_c = 0, sum_yuva_16_c = 0;
    int win_i444_32 = 0, win_i444_16 = 0, win_yuva_32 = 0, win_yuva_16 = 0;
    int loss_i444_32 = 0, loss_i444_16 = 0, loss_yuva_32 = 0, loss_yuva_16 = 0;
    int rgb_n = 0, rgba_n = 0, rgb_wi32 = 0, rgba_wi32 = 0;
    if (argc < 4) { fprintf(stderr, "usage: real_check EXP23_MANIFEST OUT_CSV MONO_CSV|- [STEP]\n"); return 2; }
    manifest = argv[1]; out_path = argv[2]; mono_path = argv[3];
    if (argc > 4) step = atoi(argv[4]);
    if (step < 1) step = 1;
    in = fopen(manifest, "rb"); out = fopen(out_path, "wb");
    if (!in || !out) { fprintf(stderr, "cannot open manifest/out\n"); return 2; }
    if (strcmp(mono_path, "-") != 0) { mono = fopen(mono_path, "rb"); if (!mono) { fprintf(stderr, "cannot open mono %s\n", mono_path); return 2; } }
#ifndef EXP23_NO_QP
    use_qp = mono != 0;
#endif
    fprintf(out, "id,source_layout,category,width,height,raw_i444,raw_yuva444p,");
    fprintf(out, "i444_32,yuva_32,i444_16,yuva_16,i444_32_c,yuva_32_c,i444_16_c,yuva_16_c,");
    fprintf(out, "qp_i444,qp_yuva444p,rt_fail,qp_match\n");
    while (fgets(line, sizeof line, in)) {
        char *c[20]; int nc, idx;
        size_t len = strlen(line);
        while (len && (line[len - 1] == '\n' || line[len - 1] == '\r')) line[--len] = 0;
        if (!len) continue;
        nc = split_fields(line, c, 20);
        if (hdr) { hdr = 0; continue; }
        if (nc < 11) continue;
        if (strcmp(c[1], "raw") != 0) continue;
        if (strcmp(c[2], "rgb24") != 0 && strcmp(c[2], "rgba32") != 0) continue;
        idx = n; n++;
        if ((idx % step) != 0) continue;
        {
            uint32_t W = (uint32_t)strtoul(c[5], 0, 10), H = (uint32_t)strtoul(c[6], 0, 10);
            size_t px = (size_t)W * H, src_n = 0, x, y;
            int alpha = strcmp(c[2], "rgba32") == 0;
            char srcpath[8192];
            unsigned char *s, *raw, *Y, *U, *V, *A;
            size_t cap = 4u * px * 2u + 4096u, sn, dn, i;
            unsigned char *stream = (unsigned char *)malloc(cap), *dec = (unsigned char *)malloc(4u * px + 64u);
            uint64_t b32i = 0, b32y = 0, b16i = 0, b16y = 0, c32i = 0, c32y = 0, c16i = 0, c16y = 0;
            uint64_t qpi = 0, qpy = 0;
            int fails = 0, qpm = 1;
            snprintf(srcpath, sizeof srcpath, "bin/data/%s", c[10]);
            s = read_file(srcpath, &src_n);
            if (!s || src_n != px * (alpha ? 4u : 3u)) { bad++; free(s); free(stream); free(dec); continue; }
            raw = (unsigned char *)malloc(4u * px);
            if (!raw) { bad++; free(s); free(stream); free(dec); continue; }
            Y = raw; U = raw + px; V = raw + 2u * px; A = raw + 3u * px;
            for (i = 0; i < px; i++) {
                const unsigned char *p = s + i * (alpha ? 4u : 3u);
                int R = p[0], G = p[1], B = p[2];
                Y[i] = clamp8(((66 * R + 129 * G + 25 * B + 128) >> 8) + 16);
                U[i] = clamp8(((-38 * R - 74 * G + 112 * B + 128) >> 8) + 128);
                V[i] = clamp8(((112 * R - 94 * G - 18 * B + 128) >> 8) + 128);
                A[i] = alpha ? p[3] : 255u;
            }
            {
                unsigned flags[4] = { 0x81u, 0x95u, 0x89u, 0x9Du };
                size_t raw_n[4] = { 3u * px, 4u * px, 3u * px, 4u * px };
                uint64_t *sinks[4] = { &b32i, &b32y, &b16i, &b16y };
                uint64_t *csinks[4] = { &c32i, &c32y, &c16i, &c16y };
                int vi;
                for (vi = 0; vi < 4; vi++) {
                    sn = qy_yuv_encode(raw, W, H, flags[vi], stream);
                    memset(dec, 0xA5, raw_n[vi] + 64u);
                    dn = raw_n[vi];
                    if (qy_yuv_decode(stream, sn, W, H, flags[vi], dec) != 0 || memcmp(dec, raw, raw_n[vi]) != 0) fails++;
                    *sinks[vi] = sn;
                    if ((idx % 8) == 0) {
                        qoi_next_desc d, g; uint8_t *cs = 0, *cp = 0; size_t cn = 0; uint32_t fmt = vi == 0 ? QOI_NEXT_I444 : vi == 1 ? QOI_NEXT_YUVA444P
                            : vi == 2 ? QOI_NEXT_I444_16 : QOI_NEXT_YUVA444P_16;
                        memset(&d, 0, sizeof d); d.width = W; d.height = H; d.format = fmt;
                        if (qoi_next_encode(raw, &d, &cs, &cn) != QOI_NEXT_OK || !cs) fails++;
                        else if (qoi_next_decode(cs, cn, &g, QOI_NEXT_KEEP, (void **)&cp) != QOI_NEXT_OK || g.format != fmt || !cp || memcmp(cp, raw, raw_n[vi]) != 0) fails++;
                        free(cs); free(cp); *csinks[vi] = cn;
                    }
                    (void)dn;
                }
            }
#ifndef EXP23_NO_QP
            if (use_qp) {
                size_t capq = 12u + px * 6u;
                unsigned char *qb = (unsigned char *)malloc(capq);
                if (!qb) { bad++; }
                else {
                    size_t q1 = qpu_encode_planar444(Y, U, V, 0, W, H, qb, capq);
                    size_t q2 = qpu_encode_planar444(Y, U, V, A, W, H, qb, capq);
                    if (!q1 || !q2) fails++;
                    qpi = q1; qpy = q2;
                    free(qb);
                }
            }
#endif
            if (mono) {
                char ml[16384];
                char idbuf[1024];
                snprintf(idbuf, sizeof idbuf, "%s__%s", c[0], c[2]);
                if (mono_hdr) mono_hdr = 0;
                rewind(mono);
                while (fgets(ml, sizeof ml, mono)) {
                    char *m[20]; int mcn, ml2 = (int)strlen(ml);
                    if (ml2 && ml[ml2 - 1] == '\n') ml[--ml2] = 0;
                    if (ml2 && ml[ml2 - 1] == '\r') ml[--ml2] = 0;
                    mcn = split_fields(ml, m, 20);
                    if (mcn >= 16 && strcmp(m[0], idbuf) == 0) {
                        uint64_t mi = strtoull(m[12], 0, 10), my = strtoull(m[15], 0, 10);
                        if (use_qp && (mi != qpi || my != qpy)) qpm = 0;
                        sum_i420 += strtoull(m[10], 0, 10);
                        sum_i422 += strtoull(m[11], 0, 10);
                        sum_qp_i444 += mi; sum_qp_yuva += my;
                        break;
                    }
                }
            }
            if (qpm == 0) qp_mismatch++;
            if (fails) rt_fail++;
            sum_px += px;
            sum_i444_32 += b32i; sum_yuva_32 += b32y; sum_i444_16 += b16i; sum_yuva_16 += b16y;
            sum_i444_32_c += c32i; sum_yuva_32_c += c32y; sum_i444_16_c += c16i; sum_yuva_16_c += c16y;
            if (qpi) {
                if (b32i < qpi) win_i444_32++; else if (b32i > qpi) loss_i444_32++;
                if (b16i < qpi) win_i444_16++; else if (b16i > qpi) loss_i444_16++;
                if (alpha) rgba_n++; else rgb_n++;
                if (alpha) { if (b32i < qpi) rgba_wi32++; } else { if (b32i < qpi) rgb_wi32++; }
            }
            if (qpy) { if (b32y < qpy) win_yuva_32++; else if (b32y > qpy) loss_yuva_32++;
                if (b16y < qpy) win_yuva_16++; else if (b16y > qpy) loss_yuva_16++; }
            fprintf(out, "%s__%s,%s,%s,%u,%u,%zu,%zu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%d,%d\n",
                c[0], c[2], c[2], c[3], W, H, 3u * px, 4u * px,
                (unsigned long long)b32i, (unsigned long long)b32y, (unsigned long long)b16i, (unsigned long long)b16y,
                (unsigned long long)c32i, (unsigned long long)c32y, (unsigned long long)c16i, (unsigned long long)c16y,
                (unsigned long long)qpi, (unsigned long long)qpy, fails, qpm);
            free(raw); free(s); free(stream); free(dec);
            (void)x; (void)y;
        }
        if ((n % 50) == 0) fprintf(stderr, "processed %d\n", n);
    }
    fclose(in); fclose(out); if (mono) fclose(mono);
    printf("SUMMARY items=%d bad=%d rt_fail=%d qp_mismatch=%d pixels=%llu\n", n, bad, rt_fail, qp_mismatch, (unsigned long long)sum_px);
    printf("BYTES i420=%llu i422=%llu qp_i444=%llu qp_yuva444p=%llu\n", (unsigned long long)sum_i420, (unsigned long long)sum_i422,
        (unsigned long long)sum_qp_i444, (unsigned long long)sum_qp_yuva);
    printf("BYTES i444_32=%llu yuva444p_32=%llu i444_16=%llu yuva444p_16=%llu\n",
        (unsigned long long)sum_i444_32, (unsigned long long)sum_yuva_32, (unsigned long long)sum_i444_16, (unsigned long long)sum_yuva_16);
    printf("CONTAINER i444_32=%llu yuva444p_32=%llu i444_16=%llu yuva444p_16=%llu\n",
        (unsigned long long)sum_i444_32_c, (unsigned long long)sum_yuva_32_c, (unsigned long long)sum_i444_16_c, (unsigned long long)sum_yuva_16_c);
    if (sum_px) {
        double px = (double)sum_px;
        printf("BPP i420=%.4f i422=%.4f qp_i444=%.4f qp_yuva444p=%.4f i444_32=%.4f yuva444p_32=%.4f i444_16=%.4f yuva444p_16=%.4f\n",
            8.0 * (double)sum_i420 / px, 8.0 * (double)sum_i422 / px,
            8.0 * (double)sum_qp_i444 / px, 8.0 * (double)sum_qp_yuva / px,
            8.0 * (double)sum_i444_32 / px, 8.0 * (double)sum_yuva_32 / px,
            8.0 * (double)sum_i444_16 / px, 8.0 * (double)sum_yuva_16 / px);
    }
    printf("WINS i444_32=%d loss=%d i444_16=%d loss=%d yuva_32=%d loss=%d yuva_16=%d loss=%d rgb=%d(rgb24 wins %d) rgba=%d(rgba32 wins %d)\n",
        win_i444_32, loss_i444_32, win_i444_16, loss_i444_16, win_yuva_32, loss_yuva_32, win_yuva_16, loss_yuva_16,
        rgb_n, rgb_wi32, rgba_n, rgba_wi32);
    return (bad || rt_fail || qp_mismatch) ? 1 : 0;
}
