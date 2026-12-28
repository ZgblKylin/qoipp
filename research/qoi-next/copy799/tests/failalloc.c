/* Allocation-failure injection. Compile once per header:
 *   gcc ... -DQN_TEST_HEADER='"../qoi_next.h"' failalloc.c
 * The macros remap only allocation calls inside the header implementation
 * because the C library headers are included before the macros. */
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
#if defined(QN_TEST_BASE)
#include "../../c99ref12/qoi_next.h"
#elif defined(QN_TEST_INDEP)
#include "../indep/qoi_next.h"
#else
#include "../qoi_next.h"
#endif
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
static void make_raw(uint8_t *p, uint32_t w, uint32_t h, int ch) {
    size_t n = (size_t)w * h * (size_t)ch, i;
    for (i = 0; i < n; i++) p[i] = (uint8_t)((i * 29u + (i >> 3) * 7u) & 255u);
    /* force a repeated row region so runs/COPY_UP code paths are allocated too */
    if (h > 1) {
        size_t row = (size_t)w * (size_t)ch;
        for (i = 0; i < row && i < n - row; i++) p[row + i] = p[i];
    }
}
int main(void) {
    static const struct { uint32_t w, h; int ch, fmt; } cs[] = {
        {13, 5, 4, QOI_NEXT_RGBA}, {64, 4, 4, QOI_NEXT_RGBA}, {257, 3, 4, QOI_NEXT_RGBA},
        {9, 4, 3, QOI_NEXT_RGB}, {130, 3, 3, QOI_NEXT_RGB}
    };
    size_t ci;
    int all_ok = 1;
    for (ci = 0; ci < sizeof(cs) / sizeof(cs[0]); ci++) {
        size_t rn = (size_t)cs[ci].w * cs[ci].h * (size_t)cs[ci].ch;
        uint8_t *raw = (uint8_t *)malloc(rn ? rn : 1u);
        qoi_next_desc d;
        uint8_t *stream = 0;
        size_t sn = 0;
        long enc_calls, lim;
        if (!raw) return 9;
        make_raw(raw, cs[ci].w, cs[ci].h, cs[ci].ch);
        memset(&d, 0, sizeof d);
        d.width = cs[ci].w; d.height = cs[ci].h; d.format = (uint32_t)cs[ci].fmt;
        calls = 0; limit = -1;
        if (qoi_next_encode(raw, &d, &stream, &sn) != QOI_NEXT_OK) { printf("encode baseline failed\n"); return 8; }
        enc_calls = calls;
        free(stream); stream = 0; sn = 0;
        /* fail every allocation point of encode */
        for (lim = 0; lim <= enc_calls + 1; lim++) {
            int r;
            calls = 0; limit = lim;
            stream = 0; sn = 0;
            r = qoi_next_encode(raw, &d, &stream, &sn);
            if (r == QOI_NEXT_OK) { free(stream); break; }
            if (r != QOI_NEXT_ERR_CAPACITY || stream != 0) {
                printf("FAIL encode limit=%ld r=%d stream=%p case=%zu\n", lim, r, (void *)stream, ci);
                all_ok = 0;
            }
        }
        if (lim > enc_calls + 1) { printf("FAIL encode never succeeded case=%zu\n", ci); all_ok = 0; }
        /* get a good stream, then fail decode allocation (single malloc) */
        limit = -1; calls = 0; stream = 0; sn = 0;
        if (qoi_next_encode(raw, &d, &stream, &sn) != QOI_NEXT_OK) { printf("encode2 failed\n"); return 8; }
        for (lim = 0; lim <= 2; lim++) {
            qoi_next_desc dd; void *out = (void *)1;
            int r;
            calls = 0; limit = lim;
            memset(&dd, 0, sizeof dd);
            r = qoi_next_decode(stream, sn, &dd, QOI_NEXT_KEEP, &out);
            if (r == QOI_NEXT_OK) {
                if (out == (void *)1) { printf("FAIL decode null output\n"); all_ok = 0; }
                free(out);
                break;
            }
            if (r != QOI_NEXT_ERR_CAPACITY || out != 0) {
                printf("FAIL decode limit=%ld r=%d out=%p case=%zu\n", lim, r, out, ci);
                all_ok = 0;
            }
        }
        if (lim > 2) { printf("FAIL decode never succeeded case=%zu\n", ci); all_ok = 0; }
        free(stream);
        free(raw);
    }
    printf("%s failalloc\n", all_ok ? "PASS" : "FAIL");
    return all_ok ? 0 : 1;
}
