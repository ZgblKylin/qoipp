/* Allocation-failure injection for encode realloc growth and decode output malloc.
 * Compiled once against old 873 and once against new 798 header. The macro
 * replaces only allocation calls inside the header implementation. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stddef.h>
void *qn_lim_malloc(size_t n);
void *qn_lim_realloc(void *p, size_t n);
static long calls = 0, limit = -1;

#define QOI_NEXT_IMPLEMENTATION
#define malloc qn_lim_malloc
#define realloc qn_lim_realloc
#include "qoi_next.h"
#undef malloc
#undef realloc

void *qn_lim_malloc(size_t n) {
    calls++;
    if (limit >= 0 && calls > limit) return NULL;
    return malloc(n);
}
void *qn_lim_realloc(void *p, size_t n) {
    calls++;
    if (limit >= 0 && calls > limit) return NULL;
    return realloc(p, n);
}

static uint64_t rs = 0xD1B54A32D192ED03ull;
static uint32_t rnd32(void) {
    rs ^= rs >> 12; rs ^= rs << 25; rs ^= rs >> 27;
    return (uint32_t)((rs * 0x2545F4914F6CDD1Dull) >> 32);
}
static size_t raw_length(int fmt, uint32_t w, uint32_t h) {
    uint64_t cw = ((uint64_t)w + 1u) / 2u, ch = ((uint64_t)h + 1u) / 2u;
    if (fmt == 0) return (size_t)((uint64_t)w * h * 3u);
    if (fmt == 1) return (size_t)((uint64_t)w * h * 4u);
    if (fmt == 2) return (size_t)((uint64_t)w * h + 2u * cw * ch);
    return (size_t)(2u * (uint64_t)w * h + 2u * cw * ch);
}
static unsigned char *make_raw(int fmt, uint32_t w, uint32_t h, int pat) {
    size_t n = raw_length(fmt, w, h), i;
    unsigned char *p = (unsigned char *)malloc(n ? n : 1u);
    if (!p) exit(9);
    if (pat == 0) {
        for (i = 0; i < n; i++) p[i] = (unsigned char)rnd32();
    } else if (pat == 1) {
        for (i = 0; i < n; i++) p[i] = (unsigned char)((i * 37u + (i >> 3) * 11u) & 255u);
    } else {
        size_t rw = (fmt == 0 ? (size_t)w * 3u : fmt == 1 ? (size_t)w * 4u : (size_t)w);
        for (i = 0; i < n; i++) {
            size_t x = rw ? (i % rw) : 0;
            if (rw && (i / rw) % 2 == 1) p[i] = p[i - rw];
            else p[i] = (unsigned char)((x * 13u + (i / 8u) * 7u + (x / 8u)) & 255u);
        }
    }
    return p;
}

struct Case { const char *name; int fmt; uint32_t w, h; int pat; };

int main(void) {
    static const struct Case cases[] = {
        {"rgb_1x1", 0, 1, 1, 0}, {"rgb_9x5", 0, 9, 5, 0}, {"rgb_40x9", 0, 40, 9, 1},
        {"rgb_200x50", 0, 200, 50, 0}, {"rgb_1024x8", 0, 1024, 8, 2},
        {"rgba_1x1", 1, 1, 1, 0}, {"rgba_13x7", 1, 13, 7, 0}, {"rgba_96x32", 1, 96, 32, 0},
        {"rgba_512x16", 1, 512, 16, 2},
        {"i420_1x1", 2, 1, 1, 0}, {"i420_17x9", 2, 17, 9, 0}, {"i420_128x64", 2, 128, 64, 0},
        {"i420_1000x16", 2, 1000, 16, 2},
        {"yuva_1x1", 3, 1, 1, 0}, {"yuva_17x9", 3, 17, 9, 0}, {"yuva_96x64", 3, 96, 64, 0},
        {"yuva_500x16", 3, 500, 16, 0},
    };
    size_t ci;
    int all_ok = 1;
    for (ci = 0; ci < sizeof(cases) / sizeof(cases[0]); ci++) {
        const struct Case *c = &cases[ci];
        unsigned char *raw = make_raw(c->fmt, c->w, c->h, c->pat);
        qoi_next_desc d;
        uint8_t *out1 = NULL; size_t sz1 = 0;
        long total, lim; int r1, ok = 1, codes_ok = 1;
        char codes[1024]; size_t cpos = 0;
        d.width = c->w; d.height = c->h; d.format = (uint32_t)c->fmt; d.colorspace = 0; d.flags = (c->fmt == 3 ? 1u : 0u);
        calls = 0; limit = -1;
        r1 = qoi_next_encode(raw, &d, &out1, &sz1);
        total = calls;
        if (r1 != 0 || !out1 || sz1 == 0) { ok = 0; r1 = -99; }
        codes[cpos++] = '[';
        for (lim = 0; lim <= total + 2; lim++) {
            uint8_t *out2 = NULL; size_t sz2 = 0; long c0 = calls;
            int r2;
            calls = 0; limit = lim;
            r2 = qoi_next_encode(raw, &d, &out2, &sz2);
            if (lim < total) {
                if (r2 != QOI_NEXT_ERR_CAPACITY || out2 != NULL || sz2 != 0) ok = 0;
            } else {
                if (r2 != 0 || !out2 || sz2 != sz1 || memcmp(out1, out2, sz1) != 0) ok = 0;
                free(out2);
            }
            if (cpos + 16 < sizeof codes) cpos += (size_t)snprintf(codes + cpos, sizeof codes - cpos, "%s%d", lim ? "," : "", r2);
            (void)c0;
        }
        codes[cpos++] = ']'; codes[cpos] = 0;
        /* decode capacity: exactly one malloc for the raw output */
        {
            qoi_next_desc dd; void *dec1 = NULL; long dtotal; long dl;
            int dr, decok = 1; char dcodes[128]; size_t dpos = 0;
            memset(&dd, 0xA5, sizeof dd);
            calls = 0; limit = -1;
            dr = qoi_next_decode(out1, sz1, &dd, QOI_NEXT_KEEP, &dec1);
            dtotal = calls;
            if (dr != 0 || !dec1 || memcmp(dec1, raw, raw_length(c->fmt, c->w, c->h)) != 0 || dtotal != 1) decok = 0;
            dcodes[dpos++] = '[';
            for (dl = 0; dl <= dtotal + 1; dl++) {
                qoi_next_desc de; void *o2 = (void *)(uintptr_t)1u;
                long dc0 = calls;
                int rr;
                memset(&de, 0xA5, sizeof de);
                calls = 0; limit = dl;
                rr = qoi_next_decode(out1, sz1, &de, QOI_NEXT_KEEP, &o2);
                if (dl < dtotal) {
                    if (rr != QOI_NEXT_ERR_CAPACITY || o2 != NULL || de.width != 0 || de.height != 0 || de.format != 0 || de.colorspace != 0 || de.flags != 0) decok = 0;
                } else if (rr != 0 || !o2 || memcmp(o2, raw, raw_length(c->fmt, c->w, c->h)) != 0 || dc0 == 0) decok = 0;
                if (rr == 0 && o2) free(o2);
                if (dpos + 8 < sizeof dcodes) dpos += (size_t)snprintf(dcodes + dpos, sizeof dcodes - dpos, "%s%d", dl ? "," : "", rr);
            }
            dcodes[dpos++] = ']'; dcodes[dpos] = 0;
            if (!decok) ok = 0;
            printf("CASE %s total=%ld enc_ok=%d enc_codes=%s dec_total=%ld dec_ok=%d dec_codes=%s\n", c->name, total, ok, codes, dtotal, decok, dcodes);
            if (dec1) free(dec1);
        }
        all_ok = all_ok && ok;
        free(out1); free(raw);
        (void)codes_ok;
    }
    printf("ALL_OK=%d\n", all_ok);
    return all_ok ? 0 : 1;
}
