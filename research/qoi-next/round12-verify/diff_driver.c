/* Independent binary request/response driver for verify12.
 * Compiled once against the frozen c99ref11 873-line header (git c7fd824)
 * and once against the 798-line simplified header, with no code shared
 * between the two implementations. All products go to ignored build dirs. */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#define QOI_NEXT_IMPLEMENTATION
#include "qoi_next.h"

static int rd_all(void *p, size_t n) {
    unsigned char *b = (unsigned char *)p;
    while (n) {
        size_t k = fread(b, 1, n, stdin);
        if (!k) return 0;
        b += k; n -= k;
    }
    return 1;
}
static uint32_t rd32(void) {
    unsigned char b[4];
    if (!rd_all(b, 4)) exit(3);
    return (uint32_t)b[0] | ((uint32_t)b[1] << 8) | ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24);
}
static uint64_t rd64(void) {
    uint64_t lo = rd32();
    uint64_t hi = rd32();
    return lo | (hi << 32);
}
static void wrmem(const void *p, size_t n) { if (n) fwrite(p, 1, n, stdout); }
static void wr32(uint32_t v) {
    unsigned char b[4];
    b[0] = (unsigned char)v; b[1] = (unsigned char)(v >> 8);
    b[2] = (unsigned char)(v >> 16); b[3] = (unsigned char)(v >> 24);
    wrmem(b, 4);
}
static void wr64(uint64_t v) { wr32((uint32_t)v); wr32((uint32_t)(v >> 32)); }
#ifdef QN_USE_COV
void qn_cov_get(unsigned long long *out);
void qn_cov_reset(void);
#endif

/* Independent raw-size formula (not qn_raw_size from either implementation). */
static uint64_t drv_raw_len(uint32_t fmt, uint32_t w, uint32_t h) {
    uint64_t cw = ((uint64_t)w + 1u) / 2u, ch = ((uint64_t)h + 1u) / 2u;
    switch (fmt) {
        case 0: return (uint64_t)w * h * 3u;
        case 1: return (uint64_t)w * h * 4u;
        case 2: return (uint64_t)w * h + 2u * cw * ch;
        case 3: return 2u * (uint64_t)w * h + 2u * cw * ch;
        default: return 0;
    }
}

int main(void) {
    char mode[8];
    setvbuf(stdin, NULL, _IOFBF, 1u << 20);
    setvbuf(stdout, NULL, _IOFBF, 1u << 20);
    for (;;) {
        int c = fgetc(stdin);
        if (c == EOF || c == 'Q') break;
        if (c == 'E') {
            uint32_t fmt = rd32(), flags = rd32(), w = rd32(), h = rd32(), cs = rd32();
            uint64_t rawlen = rd64();
            void *raw = malloc(rawlen ? (size_t)rawlen : 1u);
            if (!raw) return 4;
            if (rawlen && !rd_all(raw, (size_t)rawlen)) return 5;
            qoi_next_desc d;
            uint8_t *out = NULL; size_t osz = 0; int r;
            d.width = w; d.height = h; d.format = fmt; d.colorspace = cs; d.flags = flags;
            r = qoi_next_encode(raw, &d, &out, &osz);
            wr32((uint32_t)r); wr64((uint64_t)osz); wr32(out != NULL ? 1u : 0u);
            if (r == 0) { wrmem(out, osz); free(out); }
            free(raw);
        } else if (c == 'D') {
            uint64_t slen = rd64();
            unsigned char *s = (unsigned char *)malloc(slen ? (size_t)slen : 1u);
            if (!s) return 4;
            if (slen && !rd_all(s, (size_t)slen)) return 5;
            uint32_t ofmt = rd32();
            qoi_next_desc d;
            void *out = (void *)(uintptr_t)1u; int r;
            memset(&d, 0xAB, sizeof d);
            r = qoi_next_decode(s, (size_t)slen, &d, ofmt, &out);
            wr32((uint32_t)r);
            wr32(d.width); wr32(d.height); wr32(d.format); wr32(d.colorspace); wr32(d.flags);
            wr32(out != NULL ? 1u : 0u);
            if (r == 0) {
                uint64_t rl = drv_raw_len(d.format, d.width, d.height);
                wr64(rl); wrmem(out, (size_t)rl); free(out);
            } else { wr64(0); }
            free(s);
        } else if (c == 'H') {
            uint64_t slen = rd64();
            unsigned char *s = (unsigned char *)malloc(slen ? (size_t)slen : 1u);
            if (!s) return 4;
            if (slen && !rd_all(s, (size_t)slen)) return 5;
            qoi_next_header h; int r;
            memset(&h, 0xCD, sizeof h);
            r = qoi_next_parse_header(s, (size_t)slen, &h);
            wr32((uint32_t)r); wr32(h.width); wr32(h.height); wr32(h.format); wr32(h.flags); wr64((uint64_t)h.header_size);
            free(s);
        } else if (c == 'S') {
#ifdef QN_USE_COV
            unsigned long long cv[96]; int ci;
            qn_cov_get(cv);
            for (ci = 0; ci < 96; ci++) wr64((uint64_t)cv[ci]);
#else
            int ci; for (ci = 0; ci < 96; ci++) wr64(0);
#endif
        } else if (c == 'Z') {
#ifdef QN_USE_COV
            qn_cov_reset();
#endif
        } else if (c == 'A') {
            uint32_t k = rd32();
            uint8_t raw[16]; uint8_t tiny[64]; void *out = NULL; size_t osz = 0; uint8_t *so = NULL;
            qoi_next_desc d; qoi_next_header hd;
            int r = -999;
            memset(raw, 0, sizeof raw); memset(tiny, 0, sizeof tiny); memset(&d, 0, sizeof d);
            d.width = 2; d.height = 2; d.format = 0; d.colorspace = 0; d.flags = 0;
            switch (k) {
                case 0: r = qoi_next_encode(NULL, &d, &so, &osz); break;
                case 1: r = qoi_next_encode(raw, NULL, &so, &osz); break;
                case 2: r = qoi_next_encode(raw, &d, NULL, &osz); break;
                case 3: r = qoi_next_encode(raw, &d, &so, NULL); break;
                case 4: r = qoi_next_encode(NULL, NULL, NULL, NULL); break;
                case 5: r = qoi_next_decode(NULL, 0, &d, QOI_NEXT_KEEP, &out); break;
                case 6: r = qoi_next_decode(tiny, 0, NULL, QOI_NEXT_KEEP, &out); break;
                case 7: r = qoi_next_decode(tiny, 0, &d, QOI_NEXT_KEEP, NULL); break;
                case 8: r = qoi_next_parse_header(NULL, 0, &hd); break;
                case 9: r = qoi_next_parse_header(tiny, 0, NULL); break;
                case 10: r = qoi_next_parse_header(tiny, 0, &hd); break;
                case 11: r = qoi_next_decode(tiny, 0, &d, QOI_NEXT_KEEP, &out); break;
                default: break;
            }
            wr32((uint32_t)r); wr64((uint64_t)osz); wr32(so != NULL ? 1u : 0u); wr32(out != NULL ? 1u : 0u);
            (void)mode;
        } else {
            return 6;
        }
        fflush(stdout);
    }
    return 0;
}
