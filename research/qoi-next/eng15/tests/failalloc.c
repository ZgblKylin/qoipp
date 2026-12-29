/* failalloc.c - allocation-failure injection for the c99ref14 reference candidate.
 * Not counted in the core budget.  Compile with the candidate header in this
 * translation unit.  The macros remap only allocation calls inside the header
 * implementation because the C library headers are included before them. */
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
#include "../qoi_next.h"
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

static int checks, fails;
static void ck(int cond, const char *what) {
    checks++;
    if (!cond) { fails++; if (fails <= 60) printf("FAIL %s (check %d)\n", what, checks); }
}
static unsigned long long raw_size(unsigned fmt, uint32_t w, uint32_t h) {
    unsigned long long sx = (fmt == 2u || fmt == 3u || fmt == 4u || fmt == 5u) ? 2ull : 1ull;
    unsigned long long sy = (fmt == 2u || fmt == 3u) ? 2ull : 1ull;
    unsigned long long cw = (w + sx - 1ull) / sx, ch = (h + sy - 1ull) / sy;
    if (fmt < 2u) return (unsigned long long)w * h * (fmt == 1u ? 4ull : 3ull);
    return (unsigned long long)w * h + 2ull * cw * ch
        + ((fmt == 3u || fmt == 5u || fmt == 7u) ? (unsigned long long)w * h : 0ull);
}
static void set_desc(qoi_next_desc *d, unsigned fmt, uint32_t w, uint32_t h) {
    memset(d, 0, sizeof *d);
    d->width = w; d->height = h; d->format = fmt;
    if (fmt == 3u || fmt == 5u || fmt == 7u) d->flags = QOI_NEXT_ROW_RUN;
}
static uint8_t h8(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
    return (uint8_t)x;
}
static void fill_raw(unsigned fmt, uint32_t w, uint32_t h, uint8_t *buf) {
    size_t n = (size_t)raw_size(fmt, w, h), row = (size_t)w * (fmt == 0u ? 3u : fmt == 1u ? 4u : 1u);
    for (size_t i = 0; i < n; i++) buf[i] = h8((uint32_t)(i * 2654435761u) + (uint32_t)fmt * 97u + 1234u);
    /* Repeat an early complete row so COPY_UP/ROW-copy paths are exercised too. */
    if (h > 1 && fmt < 2u) {
        for (size_t i = 0; i < row && row + i < n; i++) buf[row + i] = buf[i];
    }
}

int main(void) {
    static const struct { uint32_t w, h; } cases[] = { {17, 5}, {64, 64}, {257, 3} };
    static const size_t ncase = sizeof cases / sizeof cases[0];
    for (unsigned fmt = 0; fmt < 8u; fmt++) {
        for (size_t ci = 0; ci < ncase; ci++) {
            uint32_t w = cases[ci].w, h = cases[ci].h;
            size_t rn = (size_t)raw_size(fmt, w, h);
            uint8_t *raw = (uint8_t *)malloc(rn ? rn : 1u);
            qoi_next_desc d;
            uint8_t *stream = NULL; size_t sn = 0;
            long enc_calls, lim;
            if (!raw) return 9;
            fill_raw(fmt, w, h, raw);
            set_desc(&d, fmt, w, h);
            calls = 0; limit = -1;
            if (qoi_next_encode(raw, &d, &stream, &sn) != QOI_NEXT_OK || !stream) {
                printf("encode baseline failed fmt=%u case=%zu\n", fmt, ci);
                return 8;
            }
            enc_calls = calls;
            ck(enc_calls >= 1, "encode uses allocations");
            {
                qoi_next_header hh; calls = 0; limit = -1;
                ck(qoi_next_parse_header(stream, sn, &hh) == QOI_NEXT_OK && calls == 0,
                   "parse_header does not allocate");
            }
            /* Fail every encode allocation point in order; all must clean up and
             * return ERR_CAPACITY without publishing a stream. */
            long first_ok = -1;
            for (lim = 0; lim <= enc_calls; lim++) {
                uint8_t *s2 = NULL; size_t n2 = 0;
                int r;
                calls = 0; limit = lim;
                r = qoi_next_encode(raw, &d, &s2, &n2);
                if (lim < enc_calls) {
                    ck(r == QOI_NEXT_ERR_CAPACITY && s2 == NULL,
                       "encode allocation failure -> ERR_CAPACITY, no stream");
                } else {
                    ck(r == QOI_NEXT_OK && s2 != NULL && n2 == sn && memcmp(s2, stream, sn) == 0,
                       "encode allocation recovery is byte-identical");
                    if (r == QOI_NEXT_OK) { free(s2); first_ok = lim; }
                }
            }
            ck(first_ok == enc_calls, "encode succeeds exactly at allocation count");
            /* Decode allocation failure (single output malloc). */
            {
                qoi_next_desc dd; void *out = NULL;
                long dec_calls;
                int r;
                calls = 0; limit = -1;
                r = qoi_next_decode(stream, sn, &dd, QOI_NEXT_KEEP, &out);
                ck(r == QOI_NEXT_OK && out != NULL && memcmp(out, raw, rn) == 0, "decode baseline roundtrip");
                dec_calls = calls;
                ck(dec_calls == 1, "decode allocates output once");
                free(out);
                for (lim = 0; lim <= dec_calls; lim++) {
                    qoi_next_desc d2; void *o2 = (void *)0x1;
                    calls = 0; limit = lim;
                    memset(&d2, 0x5A, sizeof d2);
                    r = qoi_next_decode(stream, sn, &d2, QOI_NEXT_KEEP, &o2);
                    if (lim < dec_calls) {
                        ck(r == QOI_NEXT_ERR_CAPACITY && o2 == NULL && d2.width == 0 && d2.height == 0
                           && d2.format == 0 && d2.flags == 0 && d2.colorspace == 0,
                           "decode allocation failure -> ERR_CAPACITY, outputs cleared");
                    } else {
                        ck(r == QOI_NEXT_OK && o2 != NULL && memcmp(o2, raw, rn) == 0,
                           "decode allocation recovery roundtrip");
                        free(o2);
                    }
                }
            }
            {
                qoi_next_desc d3; void *o3 = (void *)0x1; int r;
                uint32_t wrong = (fmt == 0u) ? 1u : 0u;
                calls = 0; limit = -1;
                r = qoi_next_decode(stream, sn, &d3, wrong, &o3);
                ck(r == QOI_NEXT_ERR_ARG && o3 == NULL && calls == 0 && d3.width == 0 && d3.height == 0,
                   "out_format mismatch rejected before allocation");
            }
            {
                qoi_next_desc d4; uint8_t *s4 = NULL; size_t n4 = 0; int r;
                set_desc(&d4, 8, 8, 8);
                calls = 0; limit = -1;
                r = qoi_next_encode(raw, &d4, &s4, &n4);
                ck(r == QOI_NEXT_ERR_FLAGS && s4 == NULL && calls == 0, "invalid encode format allocates nothing");
            }
            free(stream);
            free(raw);
        }
    }
    printf("SUMMARY checks=%d failures=%d\n", checks, fails);
    return fails ? 1 : 0;
}
