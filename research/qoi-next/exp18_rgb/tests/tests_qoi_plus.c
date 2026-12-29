/* QOI-Plus synthetic + negative + spec-semantics tests (C99, no external libs). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#define QOI_PLUS_IMPLEMENTATION
#include "qoi_plus.h"

#ifndef QOI_PLUS_EDGE
#define QOI_PLUS_EDGE 0
#endif

static long g_checks;
static long g_fails;

static void check(int cond, const char *msg, int line) {
    g_checks++;
    if (!cond) {
        g_fails++;
        printf("FAIL line %d: %s\n", line, msg);
    }
}
#define CHECK(cond, msg) check((cond) ? 1 : 0, msg, __LINE__)

static uint32_t rd32(const unsigned char *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void wr32(unsigned char *p, uint32_t v) {
    p[0] = (unsigned char)v;
    p[1] = (unsigned char)(v >> 8);
    p[2] = (unsigned char)(v >> 16);
    p[3] = (unsigned char)(v >> 24);
}

static size_t mk_hdr(unsigned char *b, unsigned fmt, uint32_t w, uint32_t h) {
    b[0] = 0x51u;
    b[1] = 0x50u;
    b[2] = (unsigned char)fmt;
    b[3] = 0u;
    wr32(b + 4, w);
    wr32(b + 8, h);
    return 12u;
}

static uint32_t t_hash(uint32_t v) {
    return ((v ^ (v >> 16)) * 0x45D9F3Bu) >> 26;
}

/* ---- deterministic patterns ------------------------------------------- */
static uint32_t g_rng = 0x12345678u;
static uint32_t rnd(void) {
    uint32_t x = g_rng;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    g_rng = x;
    return x;
}

static void putpx(unsigned char *raw, size_t i, int ch, unsigned r, unsigned g, unsigned b, unsigned a) {
    raw[i * (size_t)ch + 0u] = (unsigned char)r;
    raw[i * (size_t)ch + 1u] = (unsigned char)g;
    raw[i * (size_t)ch + 2u] = (unsigned char)b;
    if (ch == 4) raw[i * (size_t)ch + 3u] = (unsigned char)a;
}

static void gen_pattern(unsigned char *raw, uint32_t w, uint32_t h, int ch, int pattern) {
    size_t n = (size_t)w * h, i;
    unsigned cr = (unsigned)(rnd() & 255u), cg = (unsigned)(rnd() & 255u), cb = (unsigned)(rnd() & 255u);
    if (pattern == 0) {
        for (i = 0; i < n; i++) putpx(raw, i, ch, cr, cg, cb, 255);
    } else if (pattern == 1) {
        for (i = 0; i < n; i++) {
            uint32_t x = (uint32_t)(i % w);
            putpx(raw, i, ch, (cr + x * 3u) & 255u, (cg + x * 5u) & 255u, (cb + x * 7u) & 255u, 255);
        }
        for (i = (size_t)w; i < n; i++) memcpy(raw + i * (size_t)ch, raw + (i % w) * (size_t)ch, (size_t)ch);
    } else if (pattern == 2) {
        uint32_t y, x;
        for (y = 0; y < h; y++) for (x = 0; x < w; x++) {
            i = (size_t)y * w + x;
            putpx(raw, i, ch, (cr + x * 3u + y * 5u) & 255u, (cg + x * 7u + y * 11u) & 255u,
                  (cb + x * 13u + y * 17u) & 255u, 255u);
        }
    } else if (pattern == 3) {
        for (i = 0; i < n * (size_t)ch; i++) raw[i] = (unsigned char)rnd();
    } else if (pattern == 4) {
        unsigned pal[4][4];
        int k;
        for (k = 0; k < 4; k++) {
            pal[k][0] = rnd() & 255u; pal[k][1] = rnd() & 255u; pal[k][2] = rnd() & 255u;
            pal[k][3] = (k & 1) ? 255u : (rnd() & 255u);
        }
        for (i = 0; i < n; i++) {
            k = (int)(rnd() & 3u);
            putpx(raw, i, ch, pal[k][0], pal[k][1], pal[k][2], pal[k][3]);
        }
    } else if (pattern == 5) {
        for (i = 0; i < n; i++) {
            unsigned a = (rnd() % 4u == 0u) ? 0u : ((rnd() % 3u == 0u) ? (rnd() & 255u) : 255u);
            putpx(raw, i, ch, rnd() & 255u, rnd() & 255u, rnd() & 255u, a);
        }
    } else if (pattern == 6) {
        uint32_t y, x;
        for (y = 0; y < h; y++) for (x = 0; x < w; x++) {
            i = (size_t)y * w + x;
            if (ch == 4) putpx(raw, i, ch, 17u, 99u, 201u, (x * 5u + y * 3u) & 255u);
            else putpx(raw, i, ch, (cr + x + y) & 255u, (cg + x * 2u + y) & 255u, (cb + x + y * 2u) & 255u, 255u);
        }
    } else if (pattern == 7) {
        uint32_t y, x;
        for (y = 0; y < h; y++) for (x = 0; x < w; x++) {
            i = (size_t)y * w + x;
            if (((x ^ y) & 1u) != 0u) putpx(raw, i, ch, 250u, 20u, 40u, 255u);
            else putpx(raw, i, ch, 10u, 200u, 90u, 128u);
        }
    } else if (pattern == 8) {
        uint32_t y, x;
        for (i = 0; i < n; i++) putpx(raw, i, ch, rnd() & 255u, rnd() & 255u, rnd() & 255u, 255u);
        for (y = 1; y < h; y++) for (x = 0; x < w; x++) {
            i = (size_t)y * w + x;
            memcpy(raw + i * (size_t)ch, raw + (i - w) * (size_t)ch, (size_t)ch);
            if ((x % 7u) == 0u) raw[i * (size_t)ch] = (unsigned char)(raw[i * (size_t)ch] + 1u);
        }
    } else if (pattern == 9) {
        uint32_t y, x;
        for (y = 0; y < h; y++) for (x = 0; x < w; x++) {
            i = (size_t)y * w + x;
            putpx(raw, i, ch, (cr + x / 4u + y / 3u) & 255u, (cg + x / 6u + y / 2u) & 255u,
                  (cb + x / 8u + y / 5u) & 255u, 255);
        }
    } else {
        for (i = 0; i < n; i++) {
            if ((i % 50u) == 0u) putpx(raw, i, ch, rnd() & 255u, rnd() & 255u, rnd() & 255u, 200u);
            else putpx(raw, i, ch, cr, cg, cb, 255u);
        }
    }
}

static void check_prefix_fail(const unsigned char *enc, size_t n, unsigned char *out, size_t out_n, size_t limit) {
    size_t len;
    if (n <= limit) {
        for (len = 0; len < n; len++) CHECK(qoi_plus_decode(enc, len, out, out_n) == 0u, "truncated stream accepted");
    } else {
        for (len = 0; len < 80u && len < n; len++) CHECK(qoi_plus_decode(enc, len, out, out_n) == 0u, "short prefix accepted");
        for (len = (n > 80u ? n - 80u : 0u); len < n; len++) CHECK(qoi_plus_decode(enc, len, out, out_n) == 0u, "tail prefix accepted");
        CHECK(qoi_plus_decode(enc, n / 2u, out, out_n) == 0u, "mid prefix accepted");
    }
}

static void roundtrip_one(uint32_t w, uint32_t h, int ch, int pattern) {
    size_t px = (size_t)w * h, raw_n = px * (size_t)ch, cap = 12u + px * 5u;
    unsigned char *raw = (unsigned char *)malloc(raw_n);
    unsigned char *dec = (unsigned char *)malloc(raw_n);
    unsigned char *enc = (unsigned char *)malloc(cap + 8u);
    unsigned char *enc2 = (unsigned char *)malloc(cap + 8u);
    size_t n, n2;
    long fails_before = g_fails;
    if (!raw || !dec || !enc || !enc2) {
        printf("OOM\n");
        exit(2);
    }
    gen_pattern(raw, w, h, ch, pattern);
    n = qoi_plus_encode(raw, w, h, (unsigned)ch, enc, cap);
    CHECK(n >= 12u && n <= cap, "encode size out of range");
    CHECK(enc[0] == 0x51u && enc[1] == 0x50u && enc[2] == (unsigned)ch && enc[3] == 0u, "container header");
    CHECK(rd32(enc + 4) == w && rd32(enc + 8) == h, "container dims");
    memset(dec, 0xAA, raw_n);
    CHECK(qoi_plus_decode(enc, n, dec, raw_n) == raw_n, "decode length");
    CHECK(memcmp(raw, dec, raw_n) == 0, "roundtrip bytes");
    n2 = qoi_plus_encode(raw, w, h, (unsigned)ch, enc2, cap);
    CHECK(n2 == n && memcmp(enc, enc2, n) == 0, "encode determinism");
    CHECK(qoi_plus_encode(raw, w, h, (unsigned)ch, enc2, 12u + px * (size_t)(ch + 1) - 1u) == 0u, "undersized encode cap accepted");
    if (raw_n > 0u) CHECK(qoi_plus_decode(enc, n, dec, raw_n - 1u) == 0u, "undersized decode cap accepted");
    enc[n] = 0x00u;
    CHECK(qoi_plus_decode(enc, n + 1u, dec, raw_n) == 0u, "trailing byte accepted");
    enc[n] = 0x51u;
    CHECK(qoi_plus_decode(enc, n + 1u, dec, raw_n) == 0u, "trailing byte2 accepted");
    check_prefix_fail(enc, n, dec, raw_n, 400u);
    if (g_fails != fails_before) {
        size_t di;
        printf("  context: w=%u h=%u ch=%d pattern=%d encoded=%zu raw=%zu\n",
               (unsigned)w, (unsigned)h, ch, pattern, n, raw_n);
        printf("  enc:");
        for (di = 0; di < n && di < 64u; di++) printf(" %02X", enc[di]);
        printf("\n  raw:");
        for (di = 0; di < raw_n && di < 48u; di++) printf(" %02X", raw[di]);
        printf("\n  dec:");
        for (di = 0; di < raw_n && di < 48u; di++) printf(" %02X", dec[di]);
        printf("\n");
    }
    free(raw); free(dec); free(enc); free(enc2);
}

static void test_synthetic(void) {
    static const uint32_t sizes[][2] = {
        {1,1},{1,2},{2,1},{2,2},{3,3},{4,4},{5,7},{7,5},{8,8},{16,16},
        {31,1},{32,1},{33,1},{287,2},{288,1},{300,1},{271,2},{272,2},{272,3},{273,1},
        {400,3},{129,65},{64,64},{255,3},{3,255},{513,1},{1,513},{9,17},{256,4},{17,19}
    };
    size_t s;
    int pat, ch;
    for (s = 0; s < sizeof(sizes) / sizeof(sizes[0]); s++) {
        for (ch = 3; ch <= 4; ch++) {
            for (pat = 0; pat < 11; pat++) {
                roundtrip_one(sizes[s][0], sizes[s][1], ch, pat);
            }
        }
    }
}

/* ---- negative tests ---------------------------------------------------- */
static void expect_bad(const unsigned char *s, size_t n, const char *msg, int line) {
    unsigned char out[256];
    size_t cap = 256u;
    CHECK(qoi_plus_decode(s, n, out, cap) == 0u, msg);
    (void)line;
}
#define BAD(s, n, msg) expect_bad((s), (n), msg, __LINE__)

static void test_negative(void) {
    unsigned char b[64];
    unsigned char out[256];
    size_t n;
    int i;
    CHECK(qoi_plus_decode(NULL, 12u, out, 256u) == 0u, "null input accepted");
    n = mk_hdr(b, 3u, 1u, 1u);
    CHECK(qoi_plus_decode(b, n, NULL, 256u) == 0u, "null output accepted");
    BAD(b, 0u, "empty input accepted");
    BAD(b, 11u, "short header accepted");
    for (i = 0; i < 4; i++) {
        n = mk_hdr(b, 3u, 1u, 1u);
        b[i] ^= 0x40u;
        if (i == 2) b[i] = 5u;
        BAD(b, n, "bad header magic/fmt/reserved accepted");
    }
    n = mk_hdr(b, 3u, 1u, 1u);
    b[2] = 2u; BAD(b, n, "fmt 2 accepted");
    b[2] = 5u; BAD(b, n, "fmt 5 accepted");
    b[2] = 3u; b[3] = 1u; BAD(b, n, "reserved byte accepted");
    n = mk_hdr(b, 3u, 0u, 1u); BAD(b, n, "width 0 accepted");
    n = mk_hdr(b, 3u, 1u, 0u); BAD(b, n, "height 0 accepted");
    n = mk_hdr(b, 3u, 20001u, 20000u); BAD(b, n, "pixel max overflow accepted");
    n = mk_hdr(b, 3u, 0xFFFFFFFFu, 0xFFFFFFFFu); BAD(b, n, "dimension overflow accepted");
    n = mk_hdr(b, 3u, 1u, 1u); b[n++] = 0xFDu; BAD(b, n, "reserved opcode FD accepted");
    n = mk_hdr(b, 3u, 1u, 1u); b[n++] = 0xE0u; BAD(b, n, "UP_RUN at y=0 accepted");
    n = mk_hdr(b, 3u, 1u, 1u); b[n++] = 0xEFu; b[n++] = 0xFFu; BAD(b, n, "long UP_RUN at y=0 accepted");
    n = mk_hdr(b, 3u, 1u, 1u); b[n++] = 0xC1u; BAD(b, n, "RUN overrun accepted");
    n = mk_hdr(b, 4u, 1u, 1u); b[n++] = 0xDFu; b[n++] = 0xFFu; BAD(b, n, "long RUN overrun accepted");
    n = mk_hdr(b, 3u, 1u, 1u); b[n++] = 0x80u; BAD(b, n, "truncated LUMA accepted");
    n = mk_hdr(b, 3u, 1u, 1u); b[n++] = 0xF0u; b[n++] = 0x00u; BAD(b, n, "truncated WIDE_LUMA accepted");
    n = mk_hdr(b, 4u, 1u, 1u); b[n++] = 0xF8u; b[n++] = 0x00u; BAD(b, n, "truncated LUMA_A accepted");
    n = mk_hdr(b, 4u, 1u, 1u); b[n++] = 0xFCu; BAD(b, n, "truncated OP_A accepted");
    n = mk_hdr(b, 3u, 1u, 1u); b[n++] = 0xFEu; b[n++] = 0x01u; b[n++] = 0x02u; BAD(b, n, "truncated RGB accepted");
    n = mk_hdr(b, 4u, 1u, 1u); b[n++] = 0xFFu; b[n++] = 0x01u; b[n++] = 0x02u; b[n++] = 0x03u; BAD(b, n, "truncated RGBA accepted");
    n = mk_hdr(b, 3u, 1u, 1u); b[n++] = 0xF8u; b[n++] = 0x00u; b[n++] = 0x00u; BAD(b, n, "LUMA_A in RGB accepted");
    n = mk_hdr(b, 3u, 1u, 1u); b[n++] = 0xFCu; b[n++] = 0x80u; BAD(b, n, "OP_A in RGB accepted");
    n = mk_hdr(b, 3u, 1u, 1u); b[n++] = 0xFFu; b[n++] = 1u; b[n++] = 2u; b[n++] = 3u; b[n++] = 4u; BAD(b, n, "RGBA literal in RGB accepted");
    n = mk_hdr(b, 3u, 2u, 2u);
    b[n++] = 0xFEu; b[n++] = 1u; b[n++] = 2u; b[n++] = 3u;
    b[n++] = 0xFEu; b[n++] = 4u; b[n++] = 5u; b[n++] = 6u;
    b[n++] = 0xE0u; b[n++] = 0xE1u;
    BAD(b, n, "UP_RUN crossing row accepted");
    n = mk_hdr(b, 3u, 2u, 2u);
    b[n++] = 0xFEu; b[n++] = 1u; b[n++] = 2u; b[n++] = 3u;
    b[n++] = 0xFEu; b[n++] = 4u; b[n++] = 5u; b[n++] = 6u;
    b[n++] = 0xEFu; b[n++] = 0x00u;
    BAD(b, n, "long UP_RUN crossing row accepted");
    n = mk_hdr(b, 3u, 1u, 1u); b[n++] = 0xFEu; b[n++] = 1u; b[n++] = 2u; b[n++] = 3u;
    CHECK(qoi_plus_decode(b, n, out, 2u) == 0u, "RGB out_cap 2 accepted");
    b[n++] = 0x00u;
    BAD(b, n, "trailing zero accepted");
    CHECK(qoi_plus_encode(NULL, 1u, 1u, 3u, out, 256u) == 0u, "encode null pixels accepted");
    CHECK(qoi_plus_encode(out, 1u, 1u, 3u, NULL, 256u) == 0u, "encode null out accepted");
    CHECK(qoi_plus_encode(out, 1u, 1u, 2u, out, 256u) == 0u, "encode channels 2 accepted");
    CHECK(qoi_plus_encode(out, 1u, 1u, 5u, out, 256u) == 0u, "encode channels 5 accepted");
    CHECK(qoi_plus_encode(out, 0u, 1u, 3u, out, 256u) == 0u, "encode width 0 accepted");
    CHECK(qoi_plus_encode(out, 1u, 0u, 3u, out, 256u) == 0u, "encode height 0 accepted");
    CHECK(qoi_plus_encode(out, 20001u, 20000u, 3u, out, 256u) == 0u, "encode huge dims accepted");
}

/* ---- hand-crafted spec semantics --------------------------------------- */
static size_t build(const unsigned char *ops, size_t nops, unsigned fmt, uint32_t w, uint32_t h, unsigned char *b) {
    size_t n = mk_hdr(b, fmt, w, h);
    memcpy(b + n, ops, nops);
    return n + nops;
}

static void test_ops(void) {
    static const unsigned char rgb_diff[] = {0x71u};
    static const unsigned char rgb_luma[] = {0xA5u, 0x5Fu};
    static const unsigned char rgb_wide[] = {0xF0u, 0x0Fu, 0xC0u};
    static const unsigned char rgb_luma_max[] = {0xBFu, 0x0Fu};
    static const unsigned char rgb_wide_max[] = {0xF7u, 0xFFu, 0xC0u};
    static const unsigned char rgb_diff_neg[] = {0x4Cu};
    static const unsigned char rgb_luma_a[] = {0xF8u, 0x07u, 0x12u};
    static const unsigned char rgb_op_a[] = {0xFCu, 0x77u};
    static const unsigned char rgb_fe_keep[] = {0xFFu, 0x10u, 0x20u, 0x30u, 0x40u, 0xFEu, 0x50u, 0x60u, 0x70u};
    static const unsigned char rgba_lit[] = {0xFFu, 0x01u, 0x02u, 0x03u, 0x04u};
    unsigned char b[128];
    unsigned char out[64];
    size_t n;
    uint32_t hp = t_hash(0xFF000000u);
    unsigned char ops[8];
    n = build(rgb_diff, sizeof rgb_diff, 3u, 1u, 1u, b);
    CHECK(qoi_plus_decode(b, n, out, 3u) == 3u && out[0] == 2u && out[1] == 255u && out[2] == 0u, "DIFF decode");
    n = build(rgb_luma, sizeof rgb_luma, 3u, 1u, 1u, b);
    CHECK(qoi_plus_decode(b, n, out, 3u) == 3u && out[0] == 2u && out[1] == 5u && out[2] == 12u, "LUMA decode");
    n = build(rgb_wide, sizeof rgb_wide, 3u, 1u, 1u, b);
    CHECK(qoi_plus_decode(b, n, out, 3u) == 3u && out[0] == 223u && out[1] == 192u && out[2] == 160u, "WIDE_LUMA decode");
    n = build(rgb_luma_max, sizeof rgb_luma_max, 3u, 1u, 1u, b);
    CHECK(qoi_plus_decode(b, n, out, 3u) == 3u && out[0] == 23u && out[1] == 31u && out[2] == 38u, "LUMA max decode");
    n = build(rgb_wide_max, sizeof rgb_wide_max, 3u, 1u, 1u, b);
    CHECK(qoi_plus_decode(b, n, out, 3u) == 3u && out[0] == 94u && out[1] == 63u && out[2] == 31u, "WIDE max decode");
    n = build(rgb_diff_neg, sizeof rgb_diff_neg, 3u, 1u, 1u, b);
    CHECK(qoi_plus_decode(b, n, out, 3u) == 3u && out[0] == 255u && out[1] == 2u && out[2] == 255u, "DIFF negative decode");
    n = build(rgb_luma_a, sizeof rgb_luma_a, 4u, 1u, 1u, b);
    CHECK(qoi_plus_decode(b, n, out, 4u) == 4u && out[0] == 244u && out[1] == 248u && out[2] == 251u && out[3] == 18u, "LUMA_A decode");
    n = build(rgb_op_a, sizeof rgb_op_a, 4u, 1u, 1u, b);
    CHECK(qoi_plus_decode(b, n, out, 4u) == 4u && out[0] == 0u && out[1] == 0u && out[2] == 0u && out[3] == 119u, "OP_A decode");
    n = build(rgb_fe_keep, sizeof rgb_fe_keep, 4u, 2u, 1u, b);
    CHECK(qoi_plus_decode(b, n, out, 8u) == 8u && out[3] == 64u && out[7] == 64u && out[4] == 80u && out[5] == 96u && out[6] == 112u, "FE keeps alpha");
    n = build(rgba_lit, sizeof rgba_lit, 4u, 1u, 1u, b);
    CHECK(qoi_plus_decode(b, n, out, 4u) == 4u && out[0] == 1u && out[1] == 2u && out[2] == 3u && out[3] == 4u, "RGBA literal decode");
    ops[0] = (unsigned char)hp;
    n = build(ops, 1u, 4u, 1u, 1u, b);
    CHECK(qoi_plus_decode(b, n, out, 4u) == 4u && out[0] == 0u && out[1] == 0u && out[2] == 0u && out[3] == 255u, "INDEX preset RGBA");
    n = build(ops, 1u, 3u, 1u, 1u, b);
    CHECK(qoi_plus_decode(b, n, out, 3u) == 3u && out[0] == 0u && out[1] == 0u && out[2] == 0u, "INDEX preset RGB");
    ops[0] = (unsigned char)((hp + 1u) & 63u);
    n = build(ops, 1u, 4u, 1u, 1u, b);
    CHECK(qoi_plus_decode(b, n, out, 4u) == 4u && out[3] == 0u, "INDEX untouched RGBA");
    n = build(ops, 1u, 3u, 1u, 1u, b);
    CHECK(qoi_plus_decode(b, n, out, 3u) == 3u && out[0] == 0u && out[1] == 0u && out[2] == 0u, "INDEX untouched RGB");
}

static void test_runs(void) {
    unsigned char b[4096];
    unsigned char *out = (unsigned char *)malloc(4096u);
    unsigned char ops[2048];
    size_t n, i, k;
    if (!out) exit(2);
    ops[0] = 0xFEu; ops[1] = 10u; ops[2] = 11u; ops[3] = 12u; ops[4] = 0xC0u;
    n = build(ops, 5u, 3u, 1u, 2u, b);
    CHECK(qoi_plus_decode(b, n, out, 6u) == 6u && out[0] == 10u && out[3] == 10u && out[5] == 12u, "RUN 1 decode");
    ops[0] = 0xFEu; ops[1] = 1u; ops[2] = 2u; ops[3] = 3u; ops[4] = 0xDFu; ops[5] = 0x00u;
    n = build(ops, 6u, 3u, 1u, 33u, b);
    CHECK(qoi_plus_decode(b, n, out, 99u) == 99u, "RUN 32 decode length");
    for (i = 0; i < 33u; i++) CHECK(out[i * 3u] == 1u && out[i * 3u + 1u] == 2u && out[i * 3u + 2u] == 3u, "RUN 32 decode value");
    ops[0] = 0xFEu; ops[1] = 1u; ops[2] = 2u; ops[3] = 3u; ops[4] = 0xDFu; ops[5] = 0xFFu;
    n = build(ops, 6u, 3u, 1u, 288u, b);
    CHECK(qoi_plus_decode(b, n, out, 864u) == 864u, "RUN 287 decode length");
    for (i = 0; i < 288u; i++) CHECK(out[i * 3u] == 1u && out[i * 3u + 1u] == 2u && out[i * 3u + 2u] == 3u, "RUN 287 decode value");
    ops[0] = 0xFEu; ops[1] = 1u; ops[2] = 2u; ops[3] = 3u; ops[4] = 0xFEu; ops[5] = 4u; ops[6] = 5u; ops[7] = 6u; ops[8] = 0xE1u;
    n = build(ops, 9u, 3u, 2u, 2u, b);
    CHECK(qoi_plus_decode(b, n, out, 12u) == 12u && out[6] == 1u && out[7] == 2u && out[8] == 3u && out[9] == 4u && out[10] == 5u && out[11] == 6u, "UP_RUN 2 decode");
    for (k = 0; k < 20u; k++) {
        ops[k * 4u] = 0xFEu; ops[k * 4u + 1u] = (unsigned char)(k + 1u); ops[k * 4u + 2u] = (unsigned char)(k + 2u); ops[k * 4u + 3u] = (unsigned char)(k + 3u);
    }
    ops[80] = 0xEFu; ops[81] = 4u;
    n = build(ops, 82u, 3u, 20u, 2u, b);
    CHECK(qoi_plus_decode(b, n, out, 120u) == 120u && memcmp(out, out + 60u, 60u) == 0, "UP_RUN 20 ext decode");
    for (k = 0; k < 271u; k++) {
        ops[k * 4u] = 0xFEu; ops[k * 4u + 1u] = (unsigned char)(k & 255u); ops[k * 4u + 2u] = (unsigned char)((k * 3) & 255u); ops[k * 4u + 3u] = (unsigned char)((k * 7) & 255u);
    }
    ops[1084] = 0xEFu; ops[1085] = 255u;
    n = build(ops, 1086u, 3u, 271u, 2u, b);
    CHECK(qoi_plus_decode(b, n, out, 1626u) == 1626u && memcmp(out, out + 813u, 813u) == 0, "UP_RUN 271 ext decode");
    free(out);
}

static void test_predictor(void) {
    unsigned char b[128], out[64];
    size_t n = 0u, i;
    static const unsigned char row0[] = {
        0xFEu, 10u, 20u, 30u, 0xFEu, 40u, 50u, 60u, 0xFEu, 40u, 50u, 60u,
        0x63u, 0x55u, 0x55u
    };
    int px0[4], px1[4], px2[4], p[3];
    n = build(row0, sizeof row0, 4u, 3u, 2u, b);
    CHECK(qoi_plus_decode(b, n, out, 24u) == 24u, "predictor stream decode");
    CHECK(out[0] == 10u && out[1] == 20u && out[2] == 30u && out[3] == 255u, "predictor row0 untouched");
#if QOI_PLUS_EDGE
    px0[0] = 11; px0[1] = 19; px0[2] = 32; px0[3] = 255;
#else
    px0[0] = 26; px0[1] = 34; px0[2] = 47; px0[3] = 255;
#endif
    CHECK(out[12] == (unsigned char)px0[0] && out[13] == (unsigned char)px0[1] && out[14] == (unsigned char)px0[2] && out[15] == (unsigned char)px0[3], "predictor row1 x0");
    /* x1: U(40,50,60) != UL(10,20,30), L != UL -> both predictors use AVG(L, U). */
    for (i = 0; i < 3u; i++) p[i] = (px0[i] + (int)(i == 0 ? 40 : (i == 1 ? 50 : 60))) / 2;
    px1[0] = p[0]; px1[1] = p[1]; px1[2] = p[2]; px1[3] = 255;
    CHECK(out[16] == (unsigned char)px1[0] && out[17] == (unsigned char)px1[1] && out[18] == (unsigned char)px1[2] && out[19] == (unsigned char)px1[3], "predictor row1 x1");
    /* x2: U == UL == (40,50,60): EDGE copies L; AVG averages L and U. */
#if QOI_PLUS_EDGE
    px2[0] = px1[0]; px2[1] = px1[1]; px2[2] = px1[2];
#else
    px2[0] = (px1[0] + 40) / 2; px2[1] = (px1[1] + 50) / 2; px2[2] = (px1[2] + 60) / 2;
#endif
    px2[3] = 255;
    CHECK(out[20] == (unsigned char)px2[0] && out[21] == (unsigned char)px2[1] && out[22] == (unsigned char)px2[2] && out[23] == (unsigned char)px2[3], "predictor row1 x2 edge/avg");
}

static void test_cache_rules(void) {
    unsigned char b[128], out[64], ops[64];
    uint32_t A = 0u, B = 0u, C = 0u, h = 0u, hp = t_hash(0xFF000000u);
    uint32_t v, i, j;
    size_t n;
    int found = 0;
    for (v = 0xFF000001u; v < 0xFF400000u && !found; v++) {
        uint32_t hv = t_hash(v);
        if (hv == hp) continue;
        for (j = v + 1u; j < v + 4096u; j++) {
            if (t_hash(j) == hv) { A = v; B = j; h = hv; found = 1; break; }
        }
    }
    CHECK(found, "hash collision pair found");
    if (!found) return;
    for (v = 0xFF000001u; v < 0xFFFFFFFFu; v++) {
        if (t_hash(v) != h && t_hash(v) != hp) { C = v; break; }
    }
    CHECK(C != 0u, "third color found");
    ops[0] = 0xFEu; ops[1] = (unsigned char)A; ops[2] = (unsigned char)(A >> 8); ops[3] = (unsigned char)(A >> 16);
    ops[4] = 0xFEu; ops[5] = (unsigned char)B; ops[6] = (unsigned char)(B >> 8); ops[7] = (unsigned char)(B >> 16);
    ops[8] = 0xE0u;
    ops[9] = (unsigned char)h;
    n = build(ops, 10u, 4u, 2u, 2u, b);
    CHECK(qoi_plus_decode(b, n, out, 16u) == 16u, "cache UP_RUN stream decode");
    CHECK(memcmp(out + 8u, &A, 3u) == 0 && memcmp(out + 12u, &B, 3u) == 0, "UP_RUN does not refresh cache");
    ops[0] = 0xFEu; ops[1] = (unsigned char)A; ops[2] = (unsigned char)(A >> 8); ops[3] = (unsigned char)(A >> 16);
    ops[4] = 0xFEu; ops[5] = (unsigned char)B; ops[6] = (unsigned char)(B >> 8); ops[7] = (unsigned char)(B >> 16);
    ops[8] = 0xFEu; ops[9] = (unsigned char)C; ops[10] = (unsigned char)(C >> 8); ops[11] = (unsigned char)(C >> 16);
    ops[12] = 0xE0u;
    ops[13] = 0xC0u;
    ops[14] = (unsigned char)h;
    n = build(ops, 15u, 4u, 3u, 2u, b);
    CHECK(qoi_plus_decode(b, n, out, 24u) == 24u, "cache RUN stream decode");
    CHECK(memcmp(out + 12u, &A, 3u) == 0 && memcmp(out + 16u, &A, 3u) == 0 && memcmp(out + 20u, &B, 3u) == 0, "RUN does not refresh cache");
    (void)i; (void)v;
}

static void test_encoder_bytes(void) {
    unsigned char raw[64], out[256];
    unsigned char b[64];
    static const unsigned char exp_rgb_luma[] = {0xA2u, 0x79u};
    static const unsigned char exp_rgba_opa[] = {0xA2u, 0x79u, 0xFCu, 0x80u};
    static const unsigned char exp_rgb_run[] = {0xC0u};
    static const unsigned char exp_rgb_solid2[] = {0xA6u, 0x79u, 0xC0u};
    static const unsigned char exp_rgb_up[] = {0xA2u, 0x79u, 0xA3u, 0x88u, 0xE1u};
    static const unsigned char exp_rgba_luma_a[] = {0xFAu, 0x9Du, 0x80u};
    static const unsigned char exp_rgb_wide[] = {0xF6u, 0x8Du, 0x0Cu};
    size_t n;
    raw[0] = 0u; raw[1] = 0u; raw[2] = 0u;
    n = qoi_plus_encode(raw, 1u, 1u, 3u, out, sizeof out);
    CHECK(n == 12u + sizeof exp_rgb_run && memcmp(out + 12u, exp_rgb_run, sizeof exp_rgb_run) == 0, "encoder RUN 1");
    raw[0] = 1u; raw[1] = 2u; raw[2] = 3u;
    n = qoi_plus_encode(raw, 1u, 1u, 3u, out, sizeof out);
    CHECK(n == 12u + sizeof exp_rgb_luma && memcmp(out + 12u, exp_rgb_luma, sizeof exp_rgb_luma) == 0, "encoder LUMA 1x1");
    raw[0] = 5u; raw[1] = 6u; raw[2] = 7u; raw[3] = 5u; raw[4] = 6u; raw[5] = 7u;
    n = qoi_plus_encode(raw, 2u, 1u, 3u, out, sizeof out);
    CHECK(n == 12u + sizeof exp_rgb_solid2 && memcmp(out + 12u, exp_rgb_solid2, sizeof exp_rgb_solid2) == 0, "encoder RUN 2");
    raw[0] = 1u; raw[1] = 2u; raw[2] = 3u; raw[3] = 100u; raw[4] = 120u; raw[5] = 140u;
    n = qoi_plus_encode(raw, 2u, 1u, 3u, out, sizeof out);
    CHECK(n == 12u + sizeof exp_rgb_luma + 4u && out[14] == 0xFEu && out[15] == 100u && out[16] == 120u && out[17] == 140u, "encoder FE fallback");
    raw[0] = 1u; raw[1] = 2u; raw[2] = 3u; raw[3] = 4u; raw[4] = 5u; raw[5] = 6u;
    raw[6] = 1u; raw[7] = 2u; raw[8] = 3u; raw[9] = 4u; raw[10] = 5u; raw[11] = 6u;
    n = qoi_plus_encode(raw, 2u, 2u, 3u, out, sizeof out);
    CHECK(n == 12u + sizeof exp_rgb_up && memcmp(out + 12u, exp_rgb_up, sizeof exp_rgb_up) == 0, "encoder UP_RUN");
    raw[0] = 1u; raw[1] = 2u; raw[2] = 3u; raw[3] = 255u; raw[4] = 1u; raw[5] = 2u; raw[6] = 3u; raw[7] = 128u;
    n = qoi_plus_encode(raw, 2u, 1u, 4u, out, sizeof out);
    CHECK(n == 12u + sizeof exp_rgba_opa && memcmp(out + 12u, exp_rgba_opa, sizeof exp_rgba_opa) == 0, "encoder OP_A");
    raw[0] = 1u; raw[1] = 2u; raw[2] = 3u; raw[3] = 128u;
    n = qoi_plus_encode(raw, 1u, 1u, 4u, out, sizeof out);
    CHECK(n == 12u + sizeof exp_rgba_luma_a && memcmp(out + 12u, exp_rgba_luma_a, sizeof exp_rgba_luma_a) == 0, "encoder LUMA_A");
    raw[0] = 60u; raw[1] = 40u; raw[2] = 20u;
    n = qoi_plus_encode(raw, 1u, 1u, 3u, out, sizeof out);
    CHECK(n == 12u + sizeof exp_rgb_wide && memcmp(out + 12u, exp_rgb_wide, sizeof exp_rgb_wide) == 0, "encoder WIDE_LUMA");
    (void)b;
}

int main(void) {
    printf("QOI-Plus tests: QOI_PLUS_EDGE=%d\n", QOI_PLUS_EDGE);
    test_ops();
    test_runs();
    test_predictor();
    test_cache_rules();
    test_encoder_bytes();
    test_negative();
    test_synthetic();
    printf("checks=%ld failures=%ld\n", g_checks, g_fails);
    return g_fails == 0 ? 0 : 1;
}
