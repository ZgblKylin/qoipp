/* Boundary / state synthetic verification for copy799.
 * Links baseline 798, candidate copy799, independent variant and old 873,
 * all with renamed exported symbols, into one process. */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <stddef.h>
#include "../../c99ref12/qoi_next.h"

typedef int (*EncFn)(const void *, const qoi_next_desc *, uint8_t **, size_t *);
typedef int (*DecFn)(const uint8_t *, size_t, qoi_next_desc *, uint32_t, void **);
int base_encode(const void *, const qoi_next_desc *, uint8_t **, size_t *);
int copy_encode(const void *, const qoi_next_desc *, uint8_t **, size_t *);
int indep_encode(const void *, const qoi_next_desc *, uint8_t **, size_t *);
int old873_encode(const void *, const qoi_next_desc *, uint8_t **, size_t *);
int base_decode(const uint8_t *, size_t, qoi_next_desc *, uint32_t, void **);
int copy_decode(const uint8_t *, size_t, qoi_next_desc *, uint32_t, void **);
int indep_decode(const uint8_t *, size_t, qoi_next_desc *, uint32_t, void **);
int old873_decode(const uint8_t *, size_t, qoi_next_desc *, uint32_t, void **);

static long ncase = 0, nfail = 0;
static FILE *csvf = NULL;

static size_t raw_bytes(int fmt, uint32_t w, uint32_t h) {
    return (size_t)w * (size_t)h * (fmt == QOI_NEXT_RGBA ? 4u : 3u);
}
static void put_px(uint8_t *p, int ch, const unsigned px[4]) {
    p[0] = (uint8_t)px[0]; p[1] = (uint8_t)px[1]; p[2] = (uint8_t)px[2];
    if (ch == 4) p[3] = (uint8_t)px[3];
}
static int eq(const uint8_t *a, size_t an, const uint8_t *b, size_t bn) {
    return an == bn && (an == 0 || memcmp(a, b, an) == 0);
}
static int dec_ok(DecFn fn, const uint8_t *s, size_t n, int fmt, uint32_t w, uint32_t h, const uint8_t *raw) {
    qoi_next_desc d; void *out = 0; int r;
    memset(&d, 0, sizeof d);
    r = fn(s, n, &d, QOI_NEXT_KEEP, &out);
    if (r != QOI_NEXT_OK) { if (out) free(out); return 0; }
    {
        size_t rn = raw_bytes(fmt, w, h);
        int ok = out != 0 && d.width == w && d.height == h && d.format == (uint32_t)fmt &&
                 d.flags == 0u && (rn == 0 || memcmp(out, raw, rn) == 0);
        free(out);
        return ok;
    }
}

static void record(const char *name, int fmt, uint32_t w, uint32_t h,
                   size_t bn, size_t cn, size_t in, size_t on,
                   int b_c, int b_i, int b_873, int d_oc, int d_sc, int d_bo, int full, int ok) {
    ncase++;
    if (!ok) {
        nfail++;
        fprintf(stderr, "FAIL %s fmt=%d %ux%u base=%zu copy=%zu indep=%zu old873=%zu eqBC=%d eqBI=%d eqB873=%d decOld=%d decSelf=%d decBaseByCopy=%d\n",
                name, fmt, w, h, bn, cn, in, on, b_c, b_i, b_873, d_oc, d_sc, d_bo);
    }
    if (csvf) {
        fprintf(csvf, "%s,%d,%u,%u,%zu,%zu,%zu,%zu,%zu,%d,%d,%d,%d,%d,%d,%d,%d\n",
                name, fmt, w, h, raw_bytes(fmt, w, h), bn, cn, in, on,
                b_c, b_i, b_873, d_oc, d_sc, d_bo, full, ok);
    }
}

static void check_case(const char *name, int fmt, uint32_t w, uint32_t h, const uint8_t *raw,
                       int expect_equal, int full) {
    qoi_next_desc d;
    uint8_t *bs = 0, *cs = 0, *is = 0, *os = 0;
    size_t bn = 0, cn = 0, in = 0, on = 0;
    int rb, rc, ri, ro, ok = 1;
    int b_c = 0, b_i = 0, b_873 = 0, d_oc = 0, d_sc = 0, d_bo = 0;
    memset(&d, 0, sizeof d);
    d.width = w; d.height = h; d.format = (uint32_t)fmt;
    rb = base_encode(raw, &d, &bs, &bn);
    rc = copy_encode(raw, &d, &cs, &cn);
    ri = indep_encode(raw, &d, &is, &in);
    ro = old873_encode(raw, &d, &os, &on);
    if (rb != QOI_NEXT_OK || rc != QOI_NEXT_OK || ri != QOI_NEXT_OK || ro != QOI_NEXT_OK) {
        ok = 0;
    } else {
        b_c = eq(bs, bn, cs, cn);
        b_i = eq(bs, bn, is, in);
        b_873 = eq(bs, bn, os, on);
        if (!eq(cs, cn, is, in)) ok = 0;
        if (!b_873) ok = 0;
        if (cn > bn) ok = 0;
        if (fmt == QOI_NEXT_RGB && !b_c) ok = 0;
        if (expect_equal == 1 && !b_c) ok = 0;
        if (expect_equal == 0 && b_c) ok = 0;
        d_oc = dec_ok(base_decode, cs, cn, fmt, w, h, raw);
        d_sc = dec_ok(copy_decode, cs, cn, fmt, w, h, raw);
        if (!d_oc || !d_sc) ok = 0;
        if (full) {
            if (!dec_ok(indep_decode, cs, cn, fmt, w, h, raw)) ok = 0;
            if (!dec_ok(old873_decode, cs, cn, fmt, w, h, raw)) ok = 0;
            if (!dec_ok(base_decode, bs, bn, fmt, w, h, raw)) ok = 0;
            d_bo = dec_ok(copy_decode, bs, bn, fmt, w, h, raw);
            if (!d_bo) ok = 0;
            if (!dec_ok(base_decode, is, in, fmt, w, h, raw)) ok = 0;
            if (!dec_ok(base_decode, os, on, fmt, w, h, raw)) ok = 0;
            if (!dec_ok(copy_decode, os, on, fmt, w, h, raw)) ok = 0;
        } else {
            d_bo = 1; /* base self decode is exercised in targeted/full cases */
        }
    }
    record(name, fmt, w, h, bn, cn, in, on, b_c, b_i, b_873, d_oc, d_sc, d_bo, full, ok);
    if (bs) free(bs);
    if (cs) free(cs);
    if (is) free(is);
    if (os) free(os);
}

/* Row pattern generator: row 0 all X, later rows start with k X groups
 * (k = 1,2,3,2,4,1,5,3,4,2 cycling) and end in X, with palette elsewhere. */
static void gen_pattern(uint8_t *raw, uint32_t w, uint32_t h, int fmt) {
    static const int kseq[10] = {1, 2, 3, 2, 4, 1, 5, 3, 4, 2};
    static const unsigned pal[5][4] = {
        {50, 60, 70, 80}, {90, 100, 110, 120}, {130, 140, 150, 160},
        {170, 180, 190, 200}, {210, 220, 230, 240}
    };
    static const unsigned X[4] = {10, 20, 30, 40};
    int ch = fmt == QOI_NEXT_RGBA ? 4 : 3;
    uint32_t g = w / 8u, y, x;
    for (y = 0; y < h; y++) {
        int k = y == 0 ? (int)g : kseq[(y - 1) % 10];
        if (k > (int)g) k = (int)g;
        for (x = 0; x < w; x++) {
            uint32_t gi = x / 8u;
            const unsigned *px;
            if (gi < (uint32_t)k || x == w - 1u) px = X;
            else px = pal[(y * 3u + gi * 5u + x) % 5u];
            put_px(raw + ((size_t)y * w + x) * (size_t)ch, ch, px);
        }
    }
}
static void gen_allx(uint8_t *raw, uint32_t w, uint32_t h, int fmt) {
    static const unsigned X[4] = {10, 20, 30, 40};
    int ch = fmt == QOI_NEXT_RGBA ? 4 : 3;
    uint32_t y, x;
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++)
            put_px(raw + ((size_t)y * w + x) * (size_t)ch, ch, X);
}
/* Short eligible row-start run: first group X, palette middle, last pixel X. */
static void gen_shortrun(uint8_t *raw, uint32_t w, uint32_t h, int fmt) {
    static const unsigned pal[5][4] = {
        {50, 60, 70, 80}, {90, 100, 110, 120}, {130, 140, 150, 160},
        {170, 180, 190, 200}, {210, 220, 230, 240}
    };
    static const unsigned X[4] = {10, 20, 30, 40};
    int ch = fmt == QOI_NEXT_RGBA ? 4 : 3;
    uint32_t y, x;
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            uint32_t gi = x / 8u;
            const unsigned *px;
            if (gi == 0 || x == w - 1u) px = X;
            else px = pal[(y * 3u + gi * 5u + x) % 5u];
            put_px(raw + ((size_t)y * w + x) * (size_t)ch, ch, px);
        }
    }
}
static void gen_state(uint8_t *raw, uint32_t w, uint32_t h) {
    static const unsigned X[4] = {10, 20, 30, 40};
    static const unsigned C[8][4] = {
        {100, 120, 140, 10}, {100, 120, 140, 200}, {7, 33, 99, 1}, {7, 33, 99, 250},
        {200, 100, 50, 128}, {50, 150, 200, 255}, {201, 100, 50, 128}, {100, 120, 140, 10}
    };
    static const int seq[6][8] = {
        {-1, -2, -3, 0, 1, 2, 0, 3},
        {-1, -2, 0, 1, 0, 3, 2, 4},
        {-1, 1, 0, 2, 3, 0, 1, 5},
        {-1, -2, -3, 1, 0, 1, 0, 6},
        {-1, -2, -3, 0, 1, 2, 3, 0},
        {-1, 0, 1, 0, 2, 3, 0, 1}
    };
    uint32_t y, x;
    (void)w; (void)h;
    /* w=64,h=6: 8 groups per row; -1=X, -2=X, -3=X, else C[idx]. Last pixel X. */
    for (y = 0; y < 6; y++) {
        for (x = 0; x < 64; x++) {
            unsigned g = x / 8u;
            const unsigned *px = seq[y][g] < 0 ? X : C[seq[y][g]];
            put_px(raw + ((size_t)y * 64u + x) * 4u, 4, px);
        }
        put_px(raw + ((size_t)y * 64u + 63u) * 4u, 4, X);
    }
}
static uint64_t rngstate = 0xD1B54A32D192ED03ull;
static uint32_t rnd32(void) {
    rngstate ^= rngstate >> 12; rngstate ^= rngstate << 25; rngstate ^= rngstate >> 27;
    return (uint32_t)((rngstate * 0x2545F4914F6CDD1Dull) >> 32);
}
static void gen_fuzz(uint8_t *raw, uint32_t w, uint32_t h, int fmt) {
    unsigned X[4], pal[12][4];
    int ch = fmt == QOI_NEXT_RGBA ? 4 : 3;
    uint32_t g = w / 8u, y, x;
    int i;
    X[0] = rnd32() & 255u; X[1] = rnd32() & 255u; X[2] = rnd32() & 255u; X[3] = rnd32() & 255u;
    for (i = 0; i < 12; i++) {
        pal[i][0] = rnd32() & 255u; pal[i][1] = rnd32() & 255u;
        pal[i][2] = rnd32() & 255u; pal[i][3] = rnd32() & 255u;
    }
    for (y = 0; y < h; y++) {
        uint32_t k = (y == 0) ? 0u : (rnd32() % 6u);
        if (k > g) k = g;
        for (x = 0; x < w; x++) {
            const unsigned *px;
            if (x / 8u < k) px = X;
            else px = pal[rnd32() % 12u];
            put_px(raw + ((size_t)y * w + x) * (size_t)ch, ch, px);
        }
        put_px(raw + ((size_t)y * w + (w - 1u)) * (size_t)ch, ch, X);
    }
}

static int fast_width(uint32_t w) {
    static const uint32_t sel[] = {120, 127, 128, 129, 255, 256, 257, 511, 512, 513, 1023, 1024,
                                   2040, 2047, 2048, 2056, 2064, 4096, 8192, 12280, 12281, 12282,
                                   12283, 12284, 12285, 12286, 12287, 12288, 12289, 12290, 12291,
                                   12292, 12293, 12294, 12295, 12296};
    if (w <= 64u) return 1;
    for (size_t i = 0; i < sizeof(sel) / sizeof(sel[0]); i++) if (sel[i] == w) return 1;
    return 0;
}

int main(int argc, char **argv) {
    uint32_t w, y;
    int fast = getenv("BOUNDARY_FAST") != NULL;
    csvf = fopen(argc > 1 ? argv[1] : "boundary_cases.csv", "w");
    if (csvf) fprintf(csvf, "case,fmt,w,h,raw_bytes,base_bytes,copy_bytes,indep_bytes,old873_bytes,eq_base_copy,eq_base_indep,eq_base_old873,copy_old798_dec,copy_self_dec,base_copy_dec,full,ok\n");

    /* 1) Full RGBA width sweep 1..12296 (row bytes 4..49184). */
    for (w = 1; w <= 12296u; w++) {
        uint32_t h = 6;
        uint8_t *raw;
        if (fast && !fast_width(w)) continue;
        raw = (uint8_t *)malloc(raw_bytes(QOI_NEXT_RGBA, w, h));
        if (!raw) return 9;
        gen_pattern(raw, w, h, QOI_NEXT_RGBA);
        check_case(w > 12288u ? "rgba_w_over_hist" : "rgba_w_sweep", QOI_NEXT_RGBA, w, h, raw,
                   w > 12288u ? 1 : -1, 0);
        free(raw);
    }
    fprintf(stderr, "rgba width sweep done cases=%ld failures=%ld\n", ncase, nfail);
    /* 2) Full RGB width sweep 1..12296, plus history-threshold widths 16384/16385. */
    for (w = 1; w <= 12296u; w++) {
        uint32_t h = 2;
        uint8_t *raw;
        if (fast && !fast_width(w)) continue;
        raw = (uint8_t *)malloc(raw_bytes(QOI_NEXT_RGB, w, h));
        if (!raw) return 9;
        gen_pattern(raw, w, h, QOI_NEXT_RGB);
        check_case("rgb_w_sweep", QOI_NEXT_RGB, w, h, raw, 1, 0);
        free(raw);
    }
    for (w = 16384u; w <= 16385u; w++) {
        uint32_t h = 2;
        uint8_t *raw = (uint8_t *)malloc(raw_bytes(QOI_NEXT_RGB, w, h));
        if (!raw) return 9;
        gen_pattern(raw, w, h, QOI_NEXT_RGB);
        check_case("rgb_hist_boundary", QOI_NEXT_RGB, w, h, raw, 1, 1);
        free(raw);
    }
    fprintf(stderr, "rgb width sweep done cases=%ld failures=%ld\n", ncase, nfail);

    /* 3) First row: COPY_UP must never replace a run on y=0. */
    for (w = 8; w <= 64; w += 8) {
        uint8_t *raw = (uint8_t *)malloc(raw_bytes(QOI_NEXT_RGBA, w, 1));
        if (!raw) return 9;
        gen_allx(raw, w, 1, QOI_NEXT_RGBA);
        check_case("first_row_only", QOI_NEXT_RGBA, w, 1, raw, 1, 1);
        free(raw);
    }
    /* 4) Exact run lengths 1..6 full groups, with and without tail. */
    for (int k = 1; k <= 6; k++) {
        for (int tail = 0; tail < 2; tail++) {
            w = (uint32_t)(8 * k + (tail ? 2 : 0));
            uint8_t *raw = (uint8_t *)malloc(raw_bytes(QOI_NEXT_RGBA, w, 2));
            if (!raw) return 9;
            gen_allx(raw, w, 2, QOI_NEXT_RGBA);
            check_case(tail ? "run_tail" : "run_exact", QOI_NEXT_RGBA, w, 2, raw, k >= 4 ? 1 : 0, 1);
            free(raw);
        }
    }
    /* 5) 256-group RUN split (2048/2056/2064 px wide). */
    for (int g = 256; g <= 258; g++) {
        w = (uint32_t)(8 * g);
        uint8_t *raw = (uint8_t *)malloc(raw_bytes(QOI_NEXT_RGBA, w, 2));
        if (!raw) return 9;
        gen_allx(raw, w, 2, QOI_NEXT_RGBA);
        check_case("run_256_split", QOI_NEXT_RGBA, w, 2, raw, g == 256 ? 1 : 0, 1);
        free(raw);
    }
    /* 6) Partial mismatch within a would-be short RUN segment -> fallback RUN. */
    {
        static const unsigned X[4] = {10, 20, 30, 40}, Y[4] = {50, 60, 70, 80},
                              Z[4] = {90, 100, 110, 120}, Wc[4] = {130, 140, 150, 160};
        /* Crafted fallback cases: a would-be 2/3-group RUN has one group not matching the row above. */
        {
            /* width 32 fallback */
            unsigned r0[4][4], r1[4][4];
            memcpy(r0[0], X, sizeof X); memcpy(r0[1], X, sizeof X); memcpy(r0[2], Y, sizeof Y); memcpy(r0[3], Wc, sizeof Wc);
            memcpy(r1[0], X, sizeof X); memcpy(r1[1], X, sizeof X); memcpy(r1[2], X, sizeof X); memcpy(r1[3], Z, sizeof Z);
            uint8_t *raw = (uint8_t *)malloc(raw_bytes(QOI_NEXT_RGBA, 32, 2));
            if (!raw) return 9;
            for (y = 0; y < 2; y++) for (uint32_t gi = 0; gi < 4; gi++)
                for (uint32_t xx = 0; xx < 8; xx++) {
                    uint32_t xpos = gi * 8 + xx;
                    if (y == 0) put_px(raw + (xpos) * 4u, 4, r0[gi]);
                    else put_px(raw + (32u * 4u) + xpos * 4u, 4, r1[gi]);
                }
            put_px(raw + 31u * 4u, 4, X);
            put_px(raw + (32u + 31u) * 4u, 4, X);
            check_case("partial_fallback_w32", QOI_NEXT_RGBA, 32, 2, raw, 1, 1);
            free(raw);
        }
        {
            /* width 24 fallback: row0 X Y Y, row1 X X X */
            uint8_t *raw = (uint8_t *)malloc(raw_bytes(QOI_NEXT_RGBA, 24, 2));
            if (!raw) return 9;
            for (uint32_t gi = 0; gi < 3; gi++) {
                unsigned p0[4], p1[4];
                memcpy(p0, gi == 0 ? X : Y, sizeof X);
                memcpy(p1, X, sizeof X);
                for (uint32_t xx = 0; xx < 8; xx++) {
                    uint32_t xpos = gi * 8 + xx;
                    put_px(raw + xpos * 4u, 4, p0);
                    put_px(raw + (24u + xpos) * 4u, 4, p1);
                }
            }
            put_px(raw + 23u * 4u, 4, X);
            put_px(raw + (24u + 23u) * 4u, 4, X);
            check_case("partial_fallback_w24", QOI_NEXT_RGBA, 24, 2, raw, 1, 1);
            free(raw);
        }
        {
            /* width 16 fallback: row0 X Y, row1 X X */
            uint8_t *raw = (uint8_t *)malloc(raw_bytes(QOI_NEXT_RGBA, 16, 2));
            if (!raw) return 9;
            for (uint32_t gi = 0; gi < 2; gi++) {
                unsigned p0[4], p1[4];
                memcpy(p0, gi == 0 ? X : Y, sizeof X);
                memcpy(p1, X, sizeof X);
                for (uint32_t xx = 0; xx < 8; xx++) {
                    put_px(raw + (gi * 8 + xx) * 4u, 4, p0);
                    put_px(raw + (16u + gi * 8 + xx) * 4u, 4, p1);
                }
            }
            put_px(raw + 15u * 4u, 4, X);
            put_px(raw + (16u + 15u) * 4u, 4, X);
            check_case("partial_fallback_w16", QOI_NEXT_RGBA, 16, 2, raw, 1, 1);
            free(raw);
        }
    }
    /* 7) 49152 history threshold: RGBA width 12288/12289, RGB 16384/16385. */
    for (w = 12288u; w <= 12289u; w++) {
        uint8_t *raw = (uint8_t *)malloc(raw_bytes(QOI_NEXT_RGBA, w, 2));
        if (!raw) return 9;
        gen_shortrun(raw, w, 2, QOI_NEXT_RGBA);
        check_case("rgba_hist_boundary", QOI_NEXT_RGBA, w, 2, raw, w == 12288u ? 0 : 1, 1);
        free(raw);
    }
    /* 8) State after eligible runs: repeated colors, same RGB/different alpha, hint/tab2. */
    {
        uint8_t *raw = (uint8_t *)malloc(raw_bytes(QOI_NEXT_RGBA, 64, 6));
        if (!raw) return 9;
        gen_state(raw, 64, 6);
        check_case("state_after_run", QOI_NEXT_RGBA, 64, 6, raw, -1, 1);
        free(raw);
    }
    /* 9) Random structured fuzz (forced row-start runs, palette states). */
    for (int i = 0; i < (fast ? 40 : 400); i++) {
        w = 1u + (rnd32() % 260u);
        uint32_t h = 1u + (rnd32() % 10u);
        int f = (i % 5 == 0) ? QOI_NEXT_RGB : QOI_NEXT_RGBA;
        uint8_t *raw = (uint8_t *)malloc(raw_bytes(f, w, h));
        if (!raw) return 9;
        gen_fuzz(raw, w, h, f);
        check_case("fuzz", f, w, h, raw, f == QOI_NEXT_RGB ? 1 : -1, 0);
        free(raw);
    }
    fprintf(stderr, "boundary: cases=%ld failures=%ld\n", ncase, nfail);
    if (csvf) fclose(csvf);
    return nfail ? 1 : 0;
}
