/* QOI unified trait core tests: synthetic, layout, spec semantics, negative (C99). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#define QOI_UNIFIED_IMPLEMENTATION
#include "qoi_unified.h"

static long g_checks;
static long g_fails;

static void check(int cond, const char *msg, int line) {
    g_checks++;
    if (!cond) {
        g_fails++;
        printf("FAIL line %d: %s\n", line, msg);
    }
}
#define CHECK(cond, msg) check((cond) ? 1 : 0, (msg), __LINE__)

static unsigned char *xalloc(size_t n, unsigned char fill) {
    unsigned char *p = (unsigned char *)malloc(n ? n : 1u);
    if (!p) {
        printf("OOM\n");
        exit(2);
    }
    memset(p, fill, n);
    return p;
}

static uint32_t g_rng = 0x12345678u;
static uint32_t rnd(void) {
    uint32_t x = g_rng;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    g_rng = x;
    return x;
}

static void gen_plane(unsigned char *p, uint32_t w, uint32_t h, int kind, unsigned salt) {
    size_t n = (size_t)w * h, i;
    uint32_t x, y;
    if (kind == 0) {
        memset(p, (int)((salt * 37u + 11u) & 255u), n);
    } else if (kind == 1) {
        for (i = 0; i < n; i++) p[i] = (unsigned char)((i * 3u + salt * 17u) & 255u);
    } else if (kind == 2) {
        for (y = 0; y < h; y++) for (x = 0; x < w; x++)
            p[(size_t)y * w + x] = (unsigned char)((x * 5u + y * 7u + salt * 11u) & 255u);
    } else if (kind == 3) {
        for (i = 0; i < n; i++) p[i] = (unsigned char)(rnd() & 255u);
    } else if (kind == 4) {
        unsigned pal[4];
        int k;
        for (k = 0; k < 4; k++) pal[k] = rnd() & 255u;
        for (i = 0; i < n; i++) p[i] = (unsigned char)pal[rnd() & 3u];
    } else if (kind == 5) {
        for (x = 0; x < w; x++) p[x] = (unsigned char)((x * 9u + salt * 13u) & 255u);
        for (y = 1; y < h; y++) {
            memcpy(p + (size_t)y * w, p + (size_t)(y - 1u) * w, w);
            if ((y & 3u) == 0u && w > 2u) p[(size_t)y * w + (y % w)] ^= 0x5Au;
        }
    } else if (kind == 6) {
        memset(p, (int)((salt * 29u + 5u) & 255u), n);
        for (i = 0; i < n; i += 53u + salt) p[i] = (unsigned char)(rnd() & 255u);
    } else {
        for (y = 0; y < h; y++) for (x = 0; x < w; x++)
            p[(size_t)y * w + x] = (unsigned char)(((x / 4u) * 3u + (y / 3u) * 5u + salt) & 255u);
    }
}

/* pattern 0 RUN-heavy, 1 distinct constants, 2 x-grad, 3 y-grad, 4 random, 5 palette,
 * 6 row copy (UP_RUN), 7 sparse long RUN, 8 hidden RGB (alpha 0), 9 blocks, 10 2D grad. */
static void fill_planes(unsigned char *pl[4], uint32_t w, uint32_t h, unsigned ch, int pat) {
    unsigned k;
    for (k = 0; k < ch; k++) {
        int kind;
        unsigned salt = k + 1u;
        if (pat == 0 || pat == 1) kind = 0;
        else if (pat == 2) kind = 1;
        else if (pat == 3 || pat == 10) kind = 2;
        else if (pat == 4) kind = 3;
        else if (pat == 5) kind = 4;
        else if (pat == 6) kind = 5;
        else if (pat == 7) kind = 6;
        else if (pat == 8) kind = k == 3u ? 0 : 3;
        else kind = 7;
        if (pat == 0) salt = 1u;
        if (pat == 8 && k == 3u) salt = 0u;
        gen_plane(pl[k], w, h, kind, salt);
    }
}

static void pack_planes(unsigned char *pl[4], unsigned char *raw, size_t n, unsigned ch) {
    size_t i;
    unsigned k;
    for (i = 0; i < n; i++) for (k = 0; k < ch; k++) raw[i * ch + k] = pl[k][i];
}

static uint32_t rd32(const unsigned char *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static void wr32(unsigned char *p, uint32_t v) {
    p[0] = (unsigned char)v;
    p[1] = (unsigned char)(v >> 8);
    p[2] = (unsigned char)(v >> 16);
    p[3] = (unsigned char)(v >> 24);
}
static size_t build_stream(unsigned char *b, unsigned ch, unsigned model, uint32_t w, uint32_t h,
                           const unsigned char *ops, size_t nops) {
    b[0] = 0x51u; b[1] = 0x50u; b[2] = (unsigned char)ch; b[3] = (unsigned char)model;
    wr32(b + 4, w); wr32(b + 8, h);
    if (nops != 0u) memcpy(b + 12, ops, nops);
    return 12u + nops;
}

static void check_rows(const unsigned char *buf, size_t stride, size_t active, uint32_t h,
                       unsigned char fill, const char *msg, int line) {
    int ok = 1;
    uint32_t y;
    size_t x;
    for (y = 0; y < h; y++) for (x = active; x < stride; x++)
        if (buf[(size_t)y * stride + x] != fill) ok = 0;
    check(ok, msg, line);
}
#define CHECK_ROWS(buf, stride, active, h, fill, msg) check_rows((buf), (stride), (active), (h), (fill), (msg), __LINE__)

static void rt_packed_case(uint32_t w, uint32_t h, unsigned ch, int pat) {
    size_t n = (size_t)w * h, raw_n = n * ch, cap = QPU_HEADER_SIZE + n * (ch + 1u);
    unsigned char *pl[4], *raw = xalloc(raw_n, 0), *dec = xalloc(raw_n, 0);
    unsigned char *enc = xalloc(cap + 8u, 0), *enc2 = xalloc(cap + 8u, 0);
    size_t n1, n2;
    unsigned k;
    qpu_view v;
    int i;
    for (i = 0; i < 4; i++) pl[i] = xalloc(n, 0);
    fill_planes(pl, w, h, ch, pat);
    pack_planes(pl, raw, n, ch);
    n1 = qpu_encode(raw, w, h, ch, enc, cap);
    CHECK(n1 >= 12u && n1 <= cap, "packed encode size");
    CHECK(enc[0] == 0x51u && enc[1] == 0x50u && enc[2] == ch && enc[3] == 0u, "packed header");
    CHECK(rd32(enc + 4) == w && rd32(enc + 8) == h, "packed dims");
    memset(dec, 0xAA, raw_n);
    CHECK(qpu_decode(enc, n1, dec, raw_n) == raw_n, "packed decode len");
    CHECK(memcmp(raw, dec, raw_n) == 0, "packed roundtrip");
    n2 = qpu_encode(raw, w, h, ch, enc2, cap);
    CHECK(n2 == n1 && memcmp(enc, enc2, n1) == 0, "packed deterministic");
    CHECK(qpu_encode(raw, w, h, ch, enc2, cap - 1u) == 0u, "packed cap-1 accepted");
    CHECK(qpu_decode(enc, n1, dec, raw_n - 1u) == 0u, "packed small out accepted");
    enc[n1] = 0x00u;
    CHECK(qpu_decode(enc, n1 + 1u, dec, raw_n) == 0u, "packed trailing zero accepted");
    enc[n1] = 0x51u;
    CHECK(qpu_decode(enc, n1 + 1u, dec, raw_n) == 0u, "packed trailing 0x51 accepted");
    memset(&v, 0, sizeof v);
    v.channels = (unsigned char)ch;
    v.model = QPU_MODEL_RGB;
    for (k = 0; k < ch; k++) {
        v.plane[k] = raw;
        v.stride[k] = (size_t)w * ch;
        v.step[k] = (unsigned char)ch;
        v.offset[k] = (unsigned char)k;
    }
    n2 = qpu_encode_view(&v, w, h, enc2, cap);
    CHECK(n2 == n1 && memcmp(enc, enc2, n1) == 0, "packed tight view encode");
    memset(dec, 0x55, raw_n);
    v.plane[0] = dec; v.plane[1] = dec; v.plane[2] = dec;
    if (ch == 4u) v.plane[3] = dec;
    CHECK(qpu_decode_view(enc, n1, &v, w, h) == raw_n, "packed tight view decode len");
    CHECK(dec[0] == raw[0] && memcmp(dec, raw, raw_n) == 0, "packed tight view decode");
    for (i = 0; i < 4; i++) free(pl[i]);
    free(raw); free(dec); free(enc); free(enc2);
}

static void rt_planar_case(uint32_t w, uint32_t h, int alpha, int pat) {
    unsigned ch = alpha ? 4u : 3u;
    size_t n = (size_t)w * h, cap = QPU_HEADER_SIZE + n * (ch + 1u);
    unsigned char *pl[4], *dp[4], *enc = xalloc(cap + 8u, 0), *enc2 = xalloc(cap + 8u, 0);
    size_t n1, n2;
    unsigned k;
    qpu_view v;
    int i;
    for (i = 0; i < 4; i++) {
        pl[i] = xalloc(n, 0);
        dp[i] = xalloc(n, 0xAA);
    }
    fill_planes(pl, w, h, ch, pat);
    n1 = qpu_encode_planar444(pl[0], pl[1], pl[2], alpha ? pl[3] : NULL, w, h, enc, cap);
    CHECK(n1 >= 12u && n1 <= cap, "planar encode size");
    CHECK(enc[0] == 0x51u && enc[1] == 0x50u && enc[2] == ch && enc[3] == 1u, "planar header");
    CHECK(rd32(enc + 4) == w && rd32(enc + 8) == h, "planar dims");
    memset(dp[0], 0xAA, n); memset(dp[1], 0xAA, n); memset(dp[2], 0xAA, n);
    CHECK(qpu_decode_planar444(enc, n1, dp[0], dp[1], dp[2], alpha ? dp[3] : NULL, w, h) == n * ch,
          "planar decode len");
    for (k = 0; k < ch; k++) CHECK(memcmp(pl[k], dp[k], n) == 0, "planar roundtrip plane");
    n2 = qpu_encode_planar444(pl[0], pl[1], pl[2], alpha ? pl[3] : NULL, w, h, enc2, cap);
    CHECK(n2 == n1 && memcmp(enc, enc2, n1) == 0, "planar deterministic");
    CHECK(qpu_encode_planar444(pl[0], pl[1], pl[2], alpha ? pl[3] : NULL, w, h, enc2, cap - 1u) == 0u,
          "planar cap-1 accepted");
    CHECK(qpu_decode_planar444(enc, n1, dp[0], dp[1], dp[2], alpha ? NULL : dp[3], w, h) == 0u,
          "planar alpha mismatch accepted");
    enc[n1] = 0x00u;
    CHECK(qpu_decode_planar444(enc, n1 + 1u, dp[0], dp[1], dp[2], alpha ? dp[3] : NULL, w, h) == 0u,
          "planar trailing accepted");
    memset(&v, 0, sizeof v);
    v.channels = (unsigned char)ch;
    v.model = QPU_MODEL_YUV444;
    for (k = 0; k < ch; k++) {
        v.plane[k] = pl[k];
        v.stride[k] = w;
        v.step[k] = 1u;
    }
    n2 = qpu_encode_view(&v, w, h, enc2, cap);
    CHECK(n2 == n1 && memcmp(enc, enc2, n1) == 0, "planar tight view encode");
    for (k = 0; k < ch; k++) memset(dp[k], 0x33, n);
    for (k = 0; k < ch; k++) v.plane[k] = dp[k];
    CHECK(qpu_decode_view(enc, n1, &v, w, h) == n * ch, "planar tight view decode len");
    for (k = 0; k < ch; k++) CHECK(memcmp(pl[k], dp[k], n) == 0, "planar tight view decode");
    for (i = 0; i < 4; i++) { free(pl[i]); free(dp[i]); }
    free(enc); free(enc2);
}

static void test_synthetic(void) {
    static const uint32_t sizes[][2] = {
        {1, 1}, {1, 2}, {2, 1}, {2, 2}, {3, 3}, {4, 4}, {5, 7}, {7, 5}, {8, 8}, {16, 16},
        {31, 1}, {32, 1}, {33, 1}, {287, 2}, {288, 1}, {300, 1}, {271, 2}, {272, 2}, {272, 3},
        {273, 1}, {129, 65}, {64, 64}, {255, 3}, {3, 255}, {513, 1}, {1, 513}, {9, 17}, {256, 4},
        {17, 19}
    };
    size_t s;
    int pat, ch, alpha;
    for (s = 0; s < sizeof(sizes) / sizeof(sizes[0]); s++) {
        for (ch = 3; ch <= 4; ch++) for (pat = 0; pat < 11; pat++)
            rt_packed_case(sizes[s][0], sizes[s][1], (unsigned)ch, pat);
        for (alpha = 0; alpha <= 1; alpha++) for (pat = 0; pat < 11; pat++)
            rt_planar_case(sizes[s][0], sizes[s][1], alpha, pat);
    }
}

static void prefix_fail_packed(const unsigned char *enc, size_t n, unsigned ch,
                               uint32_t w, uint32_t h) {
    size_t cap = (size_t)w * h * ch, len;
    unsigned char *out = xalloc(cap, 0);
    if (n <= 400u) {
        for (len = 0; len < n; len++) CHECK(qpu_decode(enc, len, out, cap) == 0u, "packed prefix accepted");
    } else {
        for (len = 0; len < 80u && len < n; len++) CHECK(qpu_decode(enc, len, out, cap) == 0u, "packed head accepted");
        for (len = n > 80u ? n - 80u : 0u; len < n; len++) CHECK(qpu_decode(enc, len, out, cap) == 0u, "packed tail accepted");
        CHECK(qpu_decode(enc, n / 2u, out, cap) == 0u, "packed mid accepted");
    }
    free(out);
}

static void prefix_fail_planar(const unsigned char *enc, size_t n, int alpha,
                               uint32_t w, uint32_t h) {
    size_t sz = (size_t)w * h;
    unsigned char *a = xalloc(sz, 0), *b = xalloc(sz, 0), *c = xalloc(sz, 0), *d = xalloc(sz, 0);
    size_t len;
    if (n <= 400u) {
        for (len = 0; len < n; len++)
            CHECK(qpu_decode_planar444(enc, len, a, b, c, alpha ? d : NULL, w, h) == 0u, "planar prefix accepted");
    } else {
        for (len = 0; len < 80u && len < n; len++)
            CHECK(qpu_decode_planar444(enc, len, a, b, c, alpha ? d : NULL, w, h) == 0u, "planar head accepted");
        for (len = n > 80u ? n - 80u : 0u; len < n; len++)
            CHECK(qpu_decode_planar444(enc, len, a, b, c, alpha ? d : NULL, w, h) == 0u, "planar tail accepted");
        CHECK(qpu_decode_planar444(enc, n / 2u, a, b, c, alpha ? d : NULL, w, h) == 0u, "planar mid accepted");
    }
    free(a); free(b); free(c); free(d);
}

static void test_truncation(void) {
    static const uint32_t sizes[][2] = {
        {1, 1}, {2, 2}, {3, 3}, {5, 7}, {31, 1}, {33, 1}, {64, 64}, {287, 2}, {288, 1}, {129, 65}
    };
    size_t s;
    int pat, i, alpha;
    for (s = 0; s < sizeof(sizes) / sizeof(sizes[0]); s++) {
        uint32_t w = sizes[s][0], h = sizes[s][1];
        size_t n = (size_t)w * h;
        for (pat = 0; pat < 3; pat++) {
            unsigned char *pl[4];
            for (i = 0; i < 4; i++) pl[i] = xalloc(n, 0);
            fill_planes(pl, w, h, 4u, pat);
            for (alpha = 0; alpha <= 1; alpha++) {
                unsigned ch = alpha ? 4u : 3u;
                size_t cap = QPU_HEADER_SIZE + n * (ch + 1u);
                unsigned char *raw = xalloc(n * ch, 0), *enc = xalloc(cap, 0);
                size_t n1;
                pack_planes(pl, raw, n, ch);
                n1 = qpu_encode(raw, w, h, ch, enc, cap);
                prefix_fail_packed(enc, n1, ch, w, h);
                n1 = qpu_encode_planar444(pl[0], pl[1], pl[2], alpha ? pl[3] : NULL, w, h, enc, cap);
                prefix_fail_planar(enc, n1, alpha, w, h);
                free(raw); free(enc);
            }
            for (i = 0; i < 4; i++) free(pl[i]);
        }
    }
}

/* ---- hand-crafted op semantics (spectral checks against expected bytes) ---- */
static uint32_t t_hash(uint32_t v) {
    return ((v ^ (v >> 16)) * 0x45D9F3Bu) >> 26;
}

static void test_ops_rgb(void) {
    unsigned char b[128], out[64], ops[8];
    size_t n;
    uint32_t hp = t_hash(0xFF000000u);
    n = build_stream(b, 3u, 0u, 1u, 1u, (const unsigned char *)"\x71", 1u);
    CHECK(qpu_decode(b, n, out, 3u) == 3u && out[0] == 2u && out[1] == 255u && out[2] == 0u, "RGB DIFF");
    n = build_stream(b, 3u, 0u, 1u, 1u, (const unsigned char *)"\xA5\x5F", 2u);
    CHECK(qpu_decode(b, n, out, 3u) == 3u && out[0] == 2u && out[1] == 5u && out[2] == 12u, "RGB LUMA");
    n = build_stream(b, 3u, 0u, 1u, 1u, (const unsigned char *)"\xF0\x0F\xC0", 3u);
    CHECK(qpu_decode(b, n, out, 3u) == 3u && out[0] == 223u && out[1] == 192u && out[2] == 160u, "RGB WIDE");
    n = build_stream(b, 4u, 0u, 1u, 1u, (const unsigned char *)"\xF8\x07\x12", 3u);
    CHECK(qpu_decode(b, n, out, 4u) == 4u && out[0] == 244u && out[1] == 248u && out[2] == 251u && out[3] == 18u,
          "RGBA LUMA_A");
    n = build_stream(b, 4u, 0u, 1u, 1u, (const unsigned char *)"\xFC\x77", 2u);
    CHECK(qpu_decode(b, n, out, 4u) == 4u && out[0] == 0u && out[1] == 0u && out[2] == 0u && out[3] == 119u,
          "RGBA OP_A");
    n = build_stream(b, 4u, 0u, 2u, 1u, (const unsigned char *)"\xFF\x10\x20\x30\x40\xFE\x50\x60\x70", 9u);
    CHECK(qpu_decode(b, n, out, 8u) == 8u && out[3] == 64u && out[7] == 64u && out[4] == 80u &&
          out[5] == 96u && out[6] == 112u, "RGBA FE keeps alpha");
    n = build_stream(b, 4u, 0u, 1u, 1u, (const unsigned char *)"\xFF\x01\x02\x03\x04", 5u);
    CHECK(qpu_decode(b, n, out, 4u) == 4u && out[0] == 1u && out[1] == 2u && out[2] == 3u && out[3] == 4u,
          "RGBA literal");
    ops[0] = (unsigned char)hp;
    n = build_stream(b, 4u, 0u, 1u, 1u, ops, 1u);
    CHECK(qpu_decode(b, n, out, 4u) == 4u && out[0] == 0u && out[1] == 0u && out[2] == 0u && out[3] == 255u,
          "RGB index preset");
    ops[0] = (unsigned char)((hp + 1u) & 63u);
    n = build_stream(b, 3u, 0u, 1u, 1u, ops, 1u);
    CHECK(qpu_decode(b, n, out, 3u) == 3u && out[0] == 0u && out[1] == 0u && out[2] == 0u, "RGB untouched index");
    /* encoder byte anchors (identical to exp19_rgb tests) */
    {
        static const unsigned char px0[3] = {0, 0, 0};
        static const unsigned char px1[3] = {1, 2, 3};
        static const unsigned char px2[6] = {5, 6, 7, 5, 6, 7};
        static const unsigned char px3[12] = {1, 2, 3, 4, 5, 6, 1, 2, 3, 4, 5, 6};
        static const unsigned char px4[4] = {1, 2, 3, 128};
        static const unsigned char px5[3] = {60, 40, 20};
        static const unsigned char px6[8] = {1, 2, 3, 255, 1, 2, 3, 128};
        n = qpu_encode(px0, 1u, 1u, 3u, b, sizeof b);
        CHECK(n == 13u && b[12] == 0xC0u, "RGB enc RUN 1");
        n = qpu_encode(px1, 1u, 1u, 3u, b, sizeof b);
        CHECK(n == 14u && b[12] == 0xA2u && b[13] == 0x79u, "RGB enc LUMA 1x1");
        n = qpu_encode(px2, 2u, 1u, 3u, b, sizeof b);
        CHECK(n == 15u && b[12] == 0xA6u && b[13] == 0x79u && b[14] == 0xC0u, "RGB enc RUN 2");
        n = qpu_encode(px3, 2u, 2u, 3u, b, sizeof b);
        CHECK(n == 17u && b[12] == 0xA2u && b[13] == 0x79u && b[14] == 0xA3u && b[15] == 0x88u &&
              b[16] == 0xE1u, "RGB enc UP_RUN");
        n = qpu_encode(px4, 1u, 1u, 4u, b, sizeof b);
        CHECK(n == 15u && b[12] == 0xFAu && b[13] == 0x9Du && b[14] == 0x80u, "RGBA enc LUMA_A");
        n = qpu_encode(px5, 1u, 1u, 3u, b, sizeof b);
        CHECK(n == 15u && b[12] == 0xF6u && b[13] == 0x8Du && b[14] == 0x0Cu, "RGB enc WIDE");
        n = qpu_encode(px6, 2u, 1u, 4u, b, sizeof b);
        CHECK(n == 16u && b[12] == 0xA2u && b[13] == 0x79u && b[14] == 0xFCu && b[15] == 0x80u,
              "RGBA enc OP_A");
    }
}

static void test_ops_yuv(void) {
    unsigned char b[160], y[300], u[300], v[300], a[300], ops[64];
    size_t n, i;
    uint32_t hp = t_hash(0xFF808000u);
    for (i = 0; i < sizeof y; i++) { y[i] = 0; u[i] = 0; v[i] = 0; a[i] = 0; }
    ops[0] = (unsigned char)hp;
    n = build_stream(b, 3u, 1u, 1u, 1u, ops, 1u);
    CHECK(qpu_decode_planar444(b, n, y, u, v, NULL, 1u, 1u) == 3u && y[0] == 0u && u[0] == 128u && v[0] == 128u,
          "I444 index preset");
    ops[0] = (unsigned char)((hp + 1u) & 63u);
    n = build_stream(b, 3u, 1u, 1u, 1u, ops, 1u);
    CHECK(qpu_decode_planar444(b, n, y, u, v, NULL, 1u, 1u) == 3u && y[0] == 0u && u[0] == 0u && v[0] == 0u,
          "I444 untouched index");
    ops[0] = 0x6Au;
    n = build_stream(b, 3u, 1u, 1u, 1u, ops, 1u);
    CHECK(qpu_decode_planar444(b, n, y, u, v, NULL, 1u, 1u) == 3u && y[0] == 1u && u[0] == 129u && v[0] == 129u,
          "I444 DIFF");
    ops[0] = 0xAAu; ops[1] = 0xABu;
    n = build_stream(b, 3u, 1u, 1u, 1u, ops, 2u);
    CHECK(qpu_decode_planar444(b, n, y, u, v, NULL, 1u, 1u) == 3u && y[0] == 10u && u[0] == 130u && v[0] == 131u,
          "I444 LUMA");
    ops[0] = 0xF7u; ops[1] = 0xF0u; ops[2] = 0x3Fu;
    n = build_stream(b, 3u, 1u, 1u, 1u, ops, 3u);
    CHECK(qpu_decode_planar444(b, n, y, u, v, NULL, 1u, 1u) == 3u && y[0] == 63u && u[0] == 96u && v[0] == 159u,
          "I444 WIDE");
    ops[0] = 0xFAu; ops[1] = 0x6Du; ops[2] = 0xC8u;
    n = build_stream(b, 4u, 1u, 1u, 1u, ops, 3u);
    CHECK(qpu_decode_planar444(b, n, y, u, v, a, 1u, 1u) == 4u && y[0] == 1u && u[0] == 129u && v[0] == 129u &&
          a[0] == 200u, "YUVA LUMA_A");
    ops[0] = 0xFCu; ops[1] = 0x80u;
    n = build_stream(b, 4u, 1u, 1u, 1u, ops, 2u);
    CHECK(qpu_decode_planar444(b, n, y, u, v, a, 1u, 1u) == 4u && y[0] == 0u && u[0] == 128u && v[0] == 128u &&
          a[0] == 128u, "YUVA OP_A");
    ops[0] = 0xFCu; ops[1] = 0x80u; ops[2] = 0xFEu; ops[3] = 0x0Au; ops[4] = 0x14u; ops[5] = 0x1Eu;
    n = build_stream(b, 4u, 1u, 2u, 1u, ops, 6u);
    CHECK(qpu_decode_planar444(b, n, y, u, v, a, 2u, 1u) == 8u && y[1] == 10u && u[1] == 20u && v[1] == 30u &&
          a[1] == 128u, "YUVA FE keeps alpha");
    ops[0] = 0xFFu; ops[1] = 0x0Au; ops[2] = 0x14u; ops[3] = 0x1Eu; ops[4] = 0x28u;
    n = build_stream(b, 4u, 1u, 1u, 1u, ops, 5u);
    CHECK(qpu_decode_planar444(b, n, y, u, v, a, 1u, 1u) == 4u && y[0] == 10u && u[0] == 20u && v[0] == 30u &&
          a[0] == 40u, "YUVA literal");
    ops[0] = 0xFEu; ops[1] = 0x01u; ops[2] = 0x02u; ops[3] = 0x03u; ops[4] = 0xC0u;
    n = build_stream(b, 3u, 1u, 1u, 2u, ops, 5u);
    CHECK(qpu_decode_planar444(b, n, y, u, v, NULL, 1u, 2u) == 6u && y[0] == 1u && y[1] == 1u && v[1] == 3u,
          "I444 RUN");
    ops[0] = 0xFEu; ops[1] = 0x01u; ops[2] = 0x02u; ops[3] = 0x03u; ops[4] = 0xFEu; ops[5] = 0x04u;
    ops[6] = 0x05u; ops[7] = 0x06u; ops[8] = 0xE1u;
    n = build_stream(b, 3u, 1u, 2u, 2u, ops, 9u);
    CHECK(qpu_decode_planar444(b, n, y, u, v, NULL, 2u, 2u) == 12u && y[2] == 1u && y[3] == 4u &&
          u[3] == 5u && v[3] == 6u, "I444 UP_RUN");
    ops[0] = 0xFEu; ops[1] = 0x01u; ops[2] = 0x02u; ops[3] = 0x03u; ops[4] = 0xDFu; ops[5] = 0x00u;
    n = build_stream(b, 3u, 1u, 1u, 33u, ops, 6u);
    CHECK(qpu_decode_planar444(b, n, y, u, v, NULL, 1u, 33u) == 99u && y[32] == 1u && v[32] == 3u, "I444 RUN 32");
    /* encoder anchors: identity YUV transform, initial 0,128,128 */
    {
        static const unsigned char p0[3] = {0, 128, 128};
        static const unsigned char p1[3] = {10, 130, 131};
        static const unsigned char p2[3] = {63, 96, 159};
        static const unsigned char p3[4] = {1, 129, 129, 200};
        static const unsigned char p4[4] = {0, 128, 128, 128};
        n = qpu_encode_planar444(p0, p0 + 1, p0 + 2, NULL, 1u, 1u, b, sizeof b);
        CHECK(n == 13u && b[12] == 0xC0u, "I444 enc init RUN");
        n = qpu_encode_planar444(p1, p1 + 1, p1 + 2, NULL, 1u, 1u, b, sizeof b);
        CHECK(n == 14u && b[12] == 0xAAu && b[13] == 0xABu, "I444 enc LUMA");
        n = qpu_encode_planar444(p2, p2 + 1, p2 + 2, NULL, 1u, 1u, b, sizeof b);
        CHECK(n == 15u && b[12] == 0xF7u && b[13] == 0xF0u && b[14] == 0x3Fu, "I444 enc WIDE");
        n = qpu_encode_planar444(p3, p3 + 1, p3 + 2, p3 + 3, 1u, 1u, b, sizeof b);
        CHECK(n == 15u && b[12] == 0xFAu && b[13] == 0x6Du && b[14] == 0xC8u, "YUVA enc LUMA_A");
        n = qpu_encode_planar444(p4, p4 + 1, p4 + 2, p4 + 3, 1u, 1u, b, sizeof b);
        CHECK(n == 14u && b[12] == 0xFCu && b[13] == 0x80u, "YUVA enc OP_A");
    }
}

/* ---- negative tests ---- */
static void expect_bad(const unsigned char *s, size_t n, const char *msg, int line) {
    unsigned char out[256];
    check(qpu_decode(s, n, out, 256u) == 0u, msg, line);
}
#define BAD(s, n, msg) expect_bad((s), (n), (msg), __LINE__)

static void test_negative(void) {
    unsigned char b[128], out[256], y[64], u[64], v[64], a[64];
    size_t n;
    int i;
    qpu_view vw;
    CHECK(qpu_decode(NULL, 12u, out, 256u) == 0u, "null decode input accepted");
    n = build_stream(b, 3u, 0u, 1u, 1u, NULL, 0u);
    CHECK(qpu_decode(b, n, NULL, 256u) == 0u, "null decode output accepted");
    BAD(b, 0u, "empty input accepted");
    BAD(b, 11u, "short header accepted");
    for (i = 0; i < 4; i++) {
        n = build_stream(b, 3u, 0u, 1u, 1u, NULL, 0u);
        b[i] ^= 0x40u;
        if (i == 2) b[i] = 5u;
        BAD(b, n, "bad header byte accepted");
    }
    n = build_stream(b, 4u, 0u, 1u, 1u, NULL, 0u); b[3] = 2u; BAD(b, n, "model 2 accepted");
    n = build_stream(b, 3u, 0u, 1u, 1u, NULL, 0u); b[n++] = 0xFDu; BAD(b, n, "reserved opcode FD accepted");
    n = build_stream(b, 3u, 0u, 1u, 1u, NULL, 0u); b[n++] = 0xE0u; BAD(b, n, "UP_RUN at y=0 accepted");
    n = build_stream(b, 3u, 0u, 1u, 1u, NULL, 0u); b[n++] = 0xEFu; b[n++] = 0xFFu; BAD(b, n, "long UP_RUN y=0 accepted");
    n = build_stream(b, 3u, 0u, 1u, 1u, NULL, 0u); b[n++] = 0xC1u; BAD(b, n, "RUN overrun accepted");
    n = build_stream(b, 4u, 0u, 1u, 1u, NULL, 0u); b[n++] = 0xDFu; b[n++] = 0xFFu; BAD(b, n, "long RUN overrun accepted");
    n = build_stream(b, 3u, 0u, 1u, 1u, NULL, 0u); b[n++] = 0x80u; BAD(b, n, "truncated LUMA accepted");
    n = build_stream(b, 3u, 0u, 1u, 1u, NULL, 0u); b[n++] = 0xF0u; b[n++] = 0x00u; BAD(b, n, "truncated WIDE accepted");
    n = build_stream(b, 4u, 0u, 1u, 1u, NULL, 0u); b[n++] = 0xF8u; b[n++] = 0x00u; BAD(b, n, "truncated LUMA_A accepted");
    n = build_stream(b, 4u, 0u, 1u, 1u, NULL, 0u); b[n++] = 0xFCu; BAD(b, n, "truncated OP_A accepted");
    n = build_stream(b, 3u, 0u, 1u, 1u, NULL, 0u); b[n++] = 0xFEu; b[n++] = 1u; b[n++] = 2u; BAD(b, n, "truncated RGB accepted");
    n = build_stream(b, 4u, 0u, 1u, 1u, NULL, 0u); b[n++] = 0xFFu; b[n++] = 1u; b[n++] = 2u; b[n++] = 3u; BAD(b, n, "truncated RGBA accepted");
    n = build_stream(b, 3u, 0u, 1u, 1u, NULL, 0u); b[n++] = 0xF8u; b[n++] = 0u; b[n++] = 0u; BAD(b, n, "LUMA_A in RGB accepted");
    n = build_stream(b, 3u, 0u, 1u, 1u, NULL, 0u); b[n++] = 0xFCu; b[n++] = 0x80u; BAD(b, n, "OP_A in RGB accepted");
    n = build_stream(b, 3u, 0u, 1u, 1u, NULL, 0u); b[n++] = 0xFFu; b[n++] = 1u; b[n++] = 2u; b[n++] = 3u; b[n++] = 4u; BAD(b, n, "RGBA literal in RGB accepted");
    n = build_stream(b, 3u, 1u, 1u, 1u, NULL, 0u); b[n++] = 0xFCu; b[n++] = 0x80u;
    CHECK(qpu_decode_planar444(b, n, y, u, v, NULL, 1u, 1u) == 0u, "OP_A in I444 accepted");
    n = build_stream(b, 3u, 1u, 1u, 1u, NULL, 0u); b[n++] = 0xFFu; b[n++] = 1u; b[n++] = 2u; b[n++] = 3u; b[n++] = 4u;
    CHECK(qpu_decode_planar444(b, n, y, u, v, NULL, 1u, 1u) == 0u, "literal RGBA in I444 accepted");
    n = build_stream(b, 3u, 1u, 1u, 1u, NULL, 0u); b[n++] = 0xFD;
    CHECK(qpu_decode_planar444(b, n, y, u, v, NULL, 1u, 1u) == 0u, "reserved opcode in I444 accepted");
    n = build_stream(b, 3u, 1u, 2u, 1u, (const unsigned char *)"\xFE\x01\x02\x03\xE0", 5u);
    CHECK(qpu_decode_planar444(b, n, y, u, v, NULL, 2u, 1u) == 0u, "I444 UP_RUN at y=0 accepted");
    n = build_stream(b, 3u, 1u, 1u, 2u, (const unsigned char *)"\xFE\x01\x02\x03\xC1", 5u);
    CHECK(qpu_decode_planar444(b, n, y, u, v, NULL, 1u, 2u) == 0u, "I444 RUN overrun accepted");
    n = build_stream(b, 3u, 0u, 2u, 2u, NULL, 0u);
    {
        const unsigned char ops[] = {0xFE, 1, 2, 3, 0xFE, 4, 5, 6, 0xE0, 0xE1};
        n = build_stream(b, 3u, 0u, 2u, 2u, ops, sizeof ops);
        BAD(b, n, "UP_RUN crossing row accepted");
    }
    /* container/layout mismatches */
    n = build_stream(b, 3u, 0u, 1u, 1u, (const unsigned char *)"\xFE\x01\x02\x03", 4u);
    CHECK(qpu_decode_planar444(b, n, y, u, v, NULL, 1u, 1u) == 0u, "RGB stream decoded as I444 accepted");
    n = build_stream(b, 3u, 1u, 1u, 1u, (const unsigned char *)"\xC0", 1u);
    BAD(b, n, "YUV stream decoded as packed RGB accepted");
    CHECK(qpu_decode_planar444(b, n, y, u, v, NULL, 2u, 1u) == 0u, "planar decode wrong dims accepted");
    CHECK(qpu_decode_planar444(b, n, NULL, u, v, NULL, 1u, 1u) == 0u, "planar decode null plane accepted");
    n = build_stream(b, 4u, 1u, 1u, 1u, (const unsigned char *)"\xFF\x01\x02\x03\x04", 5u);
    CHECK(qpu_decode_planar444(b, n, y, u, v, NULL, 1u, 1u) == 0u, "YUVA stream without alpha plane accepted");
    n = build_stream(b, 3u, 1u, 1u, 1u, (const unsigned char *)"\xFE\x01\x02\x03", 4u);
    CHECK(qpu_decode_planar444(b, n, y, u, v, a, 1u, 1u) == 0u, "I444 stream with alpha plane accepted");
    CHECK(qpu_encode_planar444(NULL, u, v, NULL, 1u, 1u, out, 256u) == 0u, "planar encode null y accepted");
    CHECK(qpu_encode_planar444(y, u, v, NULL, 0u, 1u, out, 256u) == 0u, "planar encode w=0 accepted");
    CHECK(qpu_encode_planar444(y, u, v, NULL, 20001u, 20000u, out, 256u) == 0u, "planar encode huge accepted");
    CHECK(qpu_encode_planar444(y, u, v, NULL, 1u, 1u, out, 256u) <= 256u, "planar encode 1x1 ok");
    CHECK(qpu_encode_planar444(y, u, v, NULL, 1u, 1u, out, QPU_HEADER_SIZE + 4u - 1u) == 0u, "planar cap-1 accepted");
    /* packed API validation (exp19 negative set) */
    n = build_stream(b, 3u, 0u, 1u, 1u, NULL, 0u);
    CHECK(qpu_decode(b, 11u, out, 256u) == 0u, "packed short header accepted");
    BAD(b, n, "empty stream accepted");
    n = build_stream(b, 3u, 0u, 0u, 1u, NULL, 0u); BAD(b, n, "width 0 accepted");
    n = build_stream(b, 3u, 0u, 1u, 0u, NULL, 0u); BAD(b, n, "height 0 accepted");
    n = build_stream(b, 3u, 0u, 20001u, 20000u, NULL, 0u); BAD(b, n, "huge dims accepted");
    n = build_stream(b, 3u, 0u, 1u, 1u, (const unsigned char *)"\xFE\x01\x02\x03", 4u);
    CHECK(qpu_decode(b, n, out, 2u) == 0u, "packed out_cap 2 accepted");
    n = build_stream(b, 4u, 0u, 1u, 1u, (const unsigned char *)"\x71", 1u);
    CHECK(qpu_decode(b, n, out, 4u) == 4u, "RGBA DIFF decode at 1x1");
    CHECK(qpu_encode(NULL, 1u, 1u, 3u, out, 256u) == 0u, "encode null pixels accepted");
    CHECK(qpu_encode(out, 1u, 1u, 3u, NULL, 256u) == 0u, "encode null out accepted");
    CHECK(qpu_encode(out, 1u, 1u, 2u, out, 256u) == 0u, "encode channels 2 accepted");
    CHECK(qpu_encode(out, 1u, 1u, 5u, out, 256u) == 0u, "encode channels 5 accepted");
    CHECK(qpu_encode(out, 0u, 1u, 3u, out, 256u) == 0u, "encode width 0 accepted");
    CHECK(qpu_encode(out, 1u, 0u, 3u, out, 256u) == 0u, "encode height 0 accepted");
    CHECK(qpu_encode(out, 20001u, 20000u, 3u, out, 256u) == 0u, "encode huge dims accepted");
    /* view validation */
    memset(&vw, 0, sizeof vw);
    CHECK(qpu_encode_view(NULL, 1u, 1u, out, 256u) == 0u, "null view accepted");
    CHECK(qpu_encode_view(&vw, 1u, 1u, out, 256u) == 0u, "zero channels view accepted");
    vw.channels = 3u; vw.model = 0u;
    CHECK(qpu_encode_view(&vw, 1u, 1u, out, 256u) == 0u, "null planes view accepted");
    vw.plane[0] = out; vw.plane[1] = out; vw.plane[2] = out;
    CHECK(qpu_encode_view(&vw, 1u, 1u, out, 256u) == 0u, "zero step view accepted");
    vw.step[0] = 1u; vw.step[1] = 1u; vw.step[2] = 1u; vw.stride[0] = 1u; vw.stride[1] = 1u; vw.stride[2] = 1u;
    vw.model = 2u;
    CHECK(qpu_encode_view(&vw, 1u, 1u, out, 256u) == 0u, "bad model view accepted");
    vw.model = 0u;
    n = qpu_encode_view(&vw, 1u, 1u, out, 256u);
    CHECK(n > 12u, "valid view encode");
    {
        unsigned char stream[64];
        size_t sn = build_stream(stream, 3u, 0u, 1u, 1u, (const unsigned char *)"\xFE\x01\x02\x03", 4u);
        CHECK(qpu_decode_view(stream, sn, &vw, 2u, 1u) == 0u, "view wrong dims accepted");
        vw.channels = 4u;
        CHECK(qpu_decode_view(stream, sn, &vw, 1u, 1u) == 0u, "view wrong channels accepted");
        vw.channels = 3u; vw.model = 1u;
        CHECK(qpu_decode_view(stream, sn, &vw, 1u, 1u) == 0u, "view wrong model accepted");
    }
    (void)i;
}

/* ---- all 30 packed channel permutations (RGB 6 + RGBA 24) via the generic view ---- */
static void test_packed_permutations(void) {
    const uint32_t w = 11u, h = 5u;
    size_t n = (size_t)w * h;
    int ch;
    int pat;
    for (ch = 3; ch <= 4; ch++) for (pat = 2; pat <= 4; pat += 2) {
        size_t cap = QPU_HEADER_SIZE + n * ((unsigned)ch + 1u), raw_n = n * (unsigned)ch;
        unsigned char *pl[4], *raw = xalloc(raw_n, 0), *enc = xalloc(cap, 0), *enc2 = xalloc(cap, 0);
        size_t n1, n2;
        int a, b, c, d2, perm[4], count = 0;
        unsigned k;
        for (a = 0; a < 4; a++) pl[a] = xalloc(n, 0);
        fill_planes(pl, w, h, (unsigned)ch, pat);
        pack_planes(pl, raw, n, (unsigned)ch);
        n1 = qpu_encode(raw, w, h, (unsigned)ch, enc, cap);
        for (a = 0; a < ch; a++)
            for (b = 0; b < ch; b++) if (b != a)
                for (c = 0; c < ch; c++) if (c != a && c != b) {
                    d2 = 0;
                    perm[0] = a; perm[1] = b; perm[2] = c; perm[3] = 3;
                    if (ch == 4) {
                        for (d2 = 0; d2 < 4; d2++) if (d2 != a && d2 != b && d2 != c) break;
                        perm[3] = d2;
                    }
                    {
                        unsigned char *pb = xalloc(raw_n, 0), *db = xalloc(raw_n, 0xCC);
                        qpu_view v;
                        size_t i;
                        for (i = 0; i < n; i++) for (k = 0; k < (unsigned)ch; k++)
                            pb[i * (unsigned)ch + (unsigned)perm[k]] = pl[k][i];
                        memset(&v, 0, sizeof v);
                        v.channels = (unsigned char)ch; v.model = QPU_MODEL_RGB;
                        for (k = 0; k < (unsigned)ch; k++) {
                            v.plane[k] = pb; v.stride[k] = (size_t)w * (unsigned)ch; v.step[k] = (unsigned char)ch;
                            v.offset[k] = (unsigned char)perm[k];
                        }
                        n2 = qpu_encode_view(&v, w, h, enc2, cap);
                        CHECK(n2 == n1 && memcmp(enc, enc2, n1) == 0, "perm view encode == fast");
                        for (k = 0; k < (unsigned)ch; k++) v.plane[k] = db;
                        CHECK(qpu_decode_view(enc, n1, &v, w, h) == raw_n, "perm view decode len");
                        CHECK(memcmp(pb, db, raw_n) == 0, "perm view decode bytes");
                        free(pb); free(db);
                    }
                    count++;
                }
        CHECK(count == (ch == 3 ? 6 : 24), "permutation count");
        free(raw); free(enc); free(enc2);
        for (a = 0; a < 4; a++) free(pl[a]);
    }
}

/* ---- I444 / YUVA444P layout interchange with padded strides and semi-planar ---- */
static void test_yuv_layouts_i444(int pat) {
    const uint32_t w = 13u, h = 7u;
    size_t n = (size_t)w * h, cap = QPU_HEADER_SIZE + n * 5u;
    unsigned char *pl[4], *enc = xalloc(cap, 0), *enc2 = xalloc(cap, 0);
    size_t n1, n2;
    const unsigned char sent = 0xA5u, sent2 = 0x5Au;
    int i;
    unsigned k;
    uint32_t x, y;
    qpu_view v;
    for (i = 0; i < 4; i++) pl[i] = xalloc(n, 0);
    fill_planes(pl, w, h, 3u, pat);
    n1 = qpu_encode_planar444(pl[0], pl[1], pl[2], NULL, w, h, enc, cap);
    /* tight planar view */
    memset(&v, 0, sizeof v); v.channels = 3u; v.model = 1u;
    for (k = 0; k < 3u; k++) { v.plane[k] = pl[k]; v.stride[k] = w; v.step[k] = 1u; }
    n2 = qpu_encode_view(&v, w, h, enc2, cap);
    CHECK(n2 == n1 && memcmp(enc, enc2, n1) == 0, "I444 tight view");
    /* padded planar */
    {
        size_t strides[3];
        unsigned char *buf[3];
        strides[0] = w + 3u; strides[1] = w + 5u; strides[2] = w + 2u;
        for (k = 0; k < 3u; k++) buf[k] = xalloc(strides[k] * h, sent);
        for (y = 0; y < h; y++) for (k = 0; k < 3u; k++)
            memcpy(buf[k] + (size_t)y * strides[k], pl[k] + (size_t)y * w, w);
        memset(&v, 0, sizeof v); v.channels = 3u; v.model = 1u;
        for (k = 0; k < 3u; k++) { v.plane[k] = buf[k]; v.stride[k] = strides[k]; v.step[k] = 1u; }
        n2 = qpu_encode_view(&v, w, h, enc2, cap);
        CHECK(n2 == n1 && memcmp(enc, enc2, n1) == 0, "I444 padded planar view");
        for (k = 0; k < 3u; k++) memset(buf[k], sent2, strides[k] * h);
        CHECK(qpu_decode_view(enc, n1, &v, w, h) == n * 3u, "I444 padded planar decode len");
        for (y = 0; y < h; y++) for (k = 0; k < 3u; k++)
            CHECK(memcmp(buf[k] + (size_t)y * strides[k], pl[k] + (size_t)y * w, w) == 0, "I444 padded row");
        for (k = 0; k < 3u; k++) CHECK_ROWS(buf[k], strides[k], w, h, sent2, "I444 padded sentinel");
        for (k = 0; k < 3u; k++) free(buf[k]);
    }
    /* YV24: swapped U/V plane order */
    {
        unsigned char *yb = xalloc(n, sent), *vb = xalloc(n, sent), *ub = xalloc(n, sent);
        memcpy(yb, pl[0], n); memcpy(vb, pl[2], n); memcpy(ub, pl[1], n);
        memset(&v, 0, sizeof v); v.channels = 3u; v.model = 1u;
        v.plane[0] = yb; v.stride[0] = w; v.step[0] = 1u;
        v.plane[1] = ub; v.stride[1] = w; v.step[1] = 1u;
        v.plane[2] = vb; v.stride[2] = w; v.step[2] = 1u;
        n2 = qpu_encode_view(&v, w, h, enc2, cap);
        CHECK(n2 == n1 && memcmp(enc, enc2, n1) == 0, "I444 YV24 view");
        memset(yb, sent2, n); memset(vb, sent2, n); memset(ub, sent2, n);
        CHECK(qpu_decode_view(enc, n1, &v, w, h) == n * 3u, "YV24 decode len");
        CHECK(memcmp(yb, pl[0], n) == 0 && memcmp(ub, pl[1], n) == 0 && memcmp(vb, pl[2], n) == 0,
              "YV24 decode planes");
        CHECK(qpu_decode_planar444(enc, n1, yb, ub, vb, NULL, w, h) == n * 3u && memcmp(yb, pl[0], n) == 0 &&
              memcmp(ub, pl[1], n) == 0 && memcmp(vb, pl[2], n) == 0, "I444 fast decode");
        free(yb); free(vb); free(ub);
    }
    /* NV24 / NV42 semi-planar, padded */
    {
        int uv42;
        for (uv42 = 0; uv42 <= 1; uv42++) {
            size_t ys = w + 3u, uvs = 2u * (w + 2u);
            unsigned char *yb = xalloc(ys * h, sent), *uv = xalloc(uvs * h, sent);
            for (y = 0; y < h; y++) {
                memcpy(yb + (size_t)y * ys, pl[0] + (size_t)y * w, w);
                for (x = 0; x < w; x++) {
                    unsigned char uu = pl[1][(size_t)y * w + x], vv = pl[2][(size_t)y * w + x];
                    if (uv42) { uv[(size_t)y * uvs + 2u * x] = vv; uv[(size_t)y * uvs + 2u * x + 1u] = uu; }
                    else { uv[(size_t)y * uvs + 2u * x] = uu; uv[(size_t)y * uvs + 2u * x + 1u] = vv; }
                }
            }
            memset(&v, 0, sizeof v); v.channels = 3u; v.model = 1u;
            v.plane[0] = yb; v.stride[0] = ys; v.step[0] = 1u;
            v.plane[1] = uv; v.stride[1] = uvs; v.step[1] = 2u; v.offset[1] = (unsigned char)(uv42 ? 1u : 0u);
            v.plane[2] = uv; v.stride[2] = uvs; v.step[2] = 2u; v.offset[2] = (unsigned char)(uv42 ? 0u : 1u);
            n2 = qpu_encode_view(&v, w, h, enc2, cap);
            CHECK(n2 == n1 && memcmp(enc, enc2, n1) == 0, "I444 NV view");
            memset(yb, sent2, ys * h); memset(uv, sent2, uvs * h);
            CHECK(qpu_decode_view(enc, n1, &v, w, h) == n * 3u, "NV decode len");
            for (y = 0; y < h; y++) {
                CHECK(memcmp(yb + (size_t)y * ys, pl[0] + (size_t)y * w, w) == 0, "NV Y row");
                for (x = 0; x < w; x++) {
                    unsigned char uu = pl[1][(size_t)y * w + x], vv = pl[2][(size_t)y * w + x];
                    unsigned char lo = uv[(size_t)y * uvs + 2u * x], hi = uv[(size_t)y * uvs + 2u * x + 1u];
                    CHECK(uv42 ? (lo == vv && hi == uu) : (lo == uu && hi == vv), "NV UV sample");
                }
            }
            CHECK_ROWS(uv, uvs, 2u * w, h, sent2, "NV padding sentinel");
            free(yb); free(uv);
        }
    }
    /* packed YUV / YVU 3-byte interleaved, padded rows */
    {
        int yvu;
        for (yvu = 0; yvu <= 1; yvu++) {
            size_t stride = 3u * (w + 1u);
            unsigned char *buf = xalloc(stride * h, sent);
            for (y = 0; y < h; y++) for (x = 0; x < w; x++) {
                unsigned char *p = buf + (size_t)y * stride + (size_t)x * 3u;
                p[0] = pl[0][(size_t)y * w + x];
                if (yvu) { p[1] = pl[2][(size_t)y * w + x]; p[2] = pl[1][(size_t)y * w + x]; }
                else { p[1] = pl[1][(size_t)y * w + x]; p[2] = pl[2][(size_t)y * w + x]; }
            }
            memset(&v, 0, sizeof v); v.channels = 3u; v.model = 1u;
            for (k = 0; k < 3u; k++) {
                v.plane[k] = buf; v.stride[k] = stride; v.step[k] = 3u;
                v.offset[k] = (unsigned char)(yvu && k != 0u ? (k == 1u ? 2u : 1u) : k);
            }
            n2 = qpu_encode_view(&v, w, h, enc2, cap);
            CHECK(n2 == n1 && memcmp(enc, enc2, n1) == 0, "I444 packed view");
            memset(buf, sent2, stride * h);
            CHECK(qpu_decode_view(enc, n1, &v, w, h) == n * 3u, "packed YUV decode len");
            for (y = 0; y < h; y++) for (x = 0; x < w; x++) {
                unsigned char *p = buf + (size_t)y * stride + (size_t)x * 3u;
                CHECK(p[0] == pl[0][(size_t)y * w + x], "packed YUV Y");
                if (yvu) { CHECK(p[1] == pl[2][(size_t)y * w + x] && p[2] == pl[1][(size_t)y * w + x], "packed YVU UV"); }
                else { CHECK(p[1] == pl[1][(size_t)y * w + x] && p[2] == pl[2][(size_t)y * w + x], "packed YUV UV"); }
            }
            CHECK_ROWS(buf, stride, 3u * w, h, sent2, "packed YUV sentinel");
            free(buf);
        }
    }
    for (i = 0; i < 4; i++) free(pl[i]);
    free(enc); free(enc2);
}

static void test_yuv_layouts_yuva(int pat) {
    const uint32_t w = 13u, h = 7u;
    size_t n = (size_t)w * h, cap = QPU_HEADER_SIZE + n * 5u;
    unsigned char *pl[4], *enc = xalloc(cap, 0), *enc2 = xalloc(cap, 0);
    size_t n1, n2;
    const unsigned char sent = 0xA5u, sent2 = 0x5Au;
    int i;
    unsigned k;
    uint32_t x, y;
    qpu_view v;
    for (i = 0; i < 4; i++) pl[i] = xalloc(n, 0);
    fill_planes(pl, w, h, 4u, pat);
    n1 = qpu_encode_planar444(pl[0], pl[1], pl[2], pl[3], w, h, enc, cap);
    /* tight 4-plane view */
    memset(&v, 0, sizeof v); v.channels = 4u; v.model = 1u;
    for (k = 0; k < 4u; k++) { v.plane[k] = pl[k]; v.stride[k] = w; v.step[k] = 1u; }
    n2 = qpu_encode_view(&v, w, h, enc2, cap);
    CHECK(n2 == n1 && memcmp(enc, enc2, n1) == 0, "YUVA tight view");
    /* AYUV packed: A,Y,U,V */
    {
        size_t stride = 4u * (w + 1u);
        unsigned char *buf = xalloc(stride * h, sent);
        for (y = 0; y < h; y++) for (x = 0; x < w; x++) {
            unsigned char *p = buf + (size_t)y * stride + (size_t)x * 4u;
            p[0] = pl[3][(size_t)y * w + x]; p[1] = pl[0][(size_t)y * w + x];
            p[2] = pl[1][(size_t)y * w + x]; p[3] = pl[2][(size_t)y * w + x];
        }
        memset(&v, 0, sizeof v); v.channels = 4u; v.model = 1u;
        for (k = 0; k < 4u; k++) {
            v.plane[k] = buf; v.stride[k] = stride; v.step[k] = 4u;
            v.offset[k] = (unsigned char)(k == 0u ? 1u : k == 1u ? 2u : k == 2u ? 3u : 0u);
        }
        n2 = qpu_encode_view(&v, w, h, enc2, cap);
        CHECK(n2 == n1 && memcmp(enc, enc2, n1) == 0, "YUVA AYUV view encode");
        memset(buf, sent2, stride * h);
        CHECK(qpu_decode_view(enc, n1, &v, w, h) == n * 4u, "AYUV decode len");
        for (y = 0; y < h; y++) for (x = 0; x < w; x++) {
            unsigned char *p = buf + (size_t)y * stride + (size_t)x * 4u;
            CHECK(p[0] == pl[3][(size_t)y * w + x] && p[1] == pl[0][(size_t)y * w + x] &&
                  p[2] == pl[1][(size_t)y * w + x] && p[3] == pl[2][(size_t)y * w + x], "AYUV samples");
        }
        CHECK_ROWS(buf, stride, 4u * w, h, sent2, "AYUV sentinel");
        free(buf);
    }
    /* padded planar 4 planes and NV24+A semi-planar, plus fast API interchange */
    {
        size_t strides[4];
        unsigned char *buf[4];
        strides[0] = w + 3u; strides[1] = w + 2u; strides[2] = w + 4u; strides[3] = w + 1u;
        for (k = 0; k < 4u; k++) buf[k] = xalloc(strides[k] * h, sent);
        for (y = 0; y < h; y++) for (k = 0; k < 4u; k++)
            memcpy(buf[k] + (size_t)y * strides[k], pl[k] + (size_t)y * w, w);
        memset(&v, 0, sizeof v); v.channels = 4u; v.model = 1u;
        for (k = 0; k < 4u; k++) { v.plane[k] = buf[k]; v.stride[k] = strides[k]; v.step[k] = 1u; }
        n2 = qpu_encode_view(&v, w, h, enc2, cap);
        CHECK(n2 == n1 && memcmp(enc, enc2, n1) == 0, "YUVA padded planar view");
        for (k = 0; k < 4u; k++) memset(buf[k], sent2, strides[k] * h);
        CHECK(qpu_decode_view(enc, n1, &v, w, h) == n * 4u, "YUVA padded decode len");
        for (y = 0; y < h; y++) for (k = 0; k < 4u; k++)
            CHECK(memcmp(buf[k] + (size_t)y * strides[k], pl[k] + (size_t)y * w, w) == 0, "YUVA padded row");
        for (k = 0; k < 4u; k++) CHECK_ROWS(buf[k], strides[k], w, h, sent2, "YUVA padded sentinel");
        for (k = 0; k < 4u; k++) free(buf[k]);
    }
    {
        size_t ys = w + 3u, uvs = 2u * (w + 2u), as = w + 1u;
        unsigned char *yb = xalloc(ys * h, sent), *uv = xalloc(uvs * h, sent), *ab = xalloc(as * h, sent);
        unsigned char *dy = xalloc(n, 0), *du = xalloc(n, 0), *dv = xalloc(n, 0), *da = xalloc(n, 0);
        for (y = 0; y < h; y++) {
            memcpy(yb + (size_t)y * ys, pl[0] + (size_t)y * w, w);
            memcpy(ab + (size_t)y * as, pl[3] + (size_t)y * w, w);
            for (x = 0; x < w; x++) {
                uv[(size_t)y * uvs + 2u * x] = pl[1][(size_t)y * w + x];
                uv[(size_t)y * uvs + 2u * x + 1u] = pl[2][(size_t)y * w + x];
            }
        }
        memset(&v, 0, sizeof v); v.channels = 4u; v.model = 1u;
        v.plane[0] = yb; v.stride[0] = ys; v.step[0] = 1u;
        v.plane[1] = uv; v.stride[1] = uvs; v.step[1] = 2u;
        v.plane[2] = uv; v.stride[2] = uvs; v.step[2] = 2u; v.offset[2] = 1u;
        v.plane[3] = ab; v.stride[3] = as; v.step[3] = 1u;
        n2 = qpu_encode_view(&v, w, h, enc2, cap);
        CHECK(n2 == n1 && memcmp(enc, enc2, n1) == 0, "YUVA NV24+A view encode");
        CHECK(qpu_decode_planar444(enc2, n2, dy, du, dv, da, w, h) == n * 4u, "NV24+A -> fast planar decode len");
        for (k = 0; k < 4u; k++)
            CHECK(memcmp(k == 0u ? dy : k == 1u ? du : k == 2u ? dv : da, pl[k], n) == 0, "NV24+A -> planar");
        memset(yb, sent2, ys * h); memset(uv, sent2, uvs * h); memset(ab, sent2, as * h);
        CHECK(qpu_decode_view(enc, n1, &v, w, h) == n * 4u, "NV24+A decode len");
        for (y = 0; y < h; y++) {
            CHECK(memcmp(yb + (size_t)y * ys, pl[0] + (size_t)y * w, w) == 0, "NV24+A Y row");
            CHECK(memcmp(ab + (size_t)y * as, pl[3] + (size_t)y * w, w) == 0, "NV24+A A row");
            for (x = 0; x < w; x++) {
                CHECK(uv[(size_t)y * uvs + 2u * x] == pl[1][(size_t)y * w + x] &&
                      uv[(size_t)y * uvs + 2u * x + 1u] == pl[2][(size_t)y * w + x], "NV24+A UV sample");
            }
            CHECK_ROWS(yb, ys, w, h, sent2, "NV24+A Y sentinel");
            CHECK_ROWS(uv, uvs, 2u * w, h, sent2, "NV24+A UV sentinel");
            CHECK_ROWS(ab, as, w, h, sent2, "NV24+A A sentinel");
        }
        free(yb); free(uv); free(ab); free(dy); free(du); free(dv); free(da);
    }
    for (i = 0; i < 4; i++) free(pl[i]);
    free(enc); free(enc2);
}

static void test_yuv_layouts(void) {
    static const int pats[] = {0, 4, 6};
    size_t i;
    for (i = 0; i < sizeof pats / sizeof pats[0]; i++) {
        test_yuv_layouts_i444(pats[i]);
        test_yuv_layouts_yuva(pats[i]);
    }
}

int main(void) {
    printf("QPU unified trait tests\n");
    test_ops_rgb();
    test_ops_yuv();
    test_negative();
    test_packed_permutations();
    test_yuv_layouts();
    test_truncation();
    test_synthetic();
    printf("checks=%ld failures=%ld\n", g_checks, g_fails);
    return g_fails == 0 ? 0 : 1;
}
