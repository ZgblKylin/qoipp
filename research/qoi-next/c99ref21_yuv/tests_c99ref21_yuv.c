/* Synthetic, block, alpha, grammar-negative and fuzz tests for c99ref21_yuv. */
#define QOI_NEXT_IMPLEMENTATION
#include "qoi_yuv.h"
#include <stdio.h>
#include <stdlib.h>

static uint32_t rng_state = 0x12345678u;
static uint32_t rnd(void) {
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 17;
    rng_state ^= rng_state << 5;
    return rng_state;
}
static int failures = 0;
static int checks = 0;
#define CHECK(cond, ...) do { checks++; if (!(cond)) { failures++; printf("FAIL "); printf(__VA_ARGS__); printf("\n"); } } while (0)

static uint8_t patval(int pat, unsigned x, unsigned y, unsigned plane) {
    switch (pat) {
    case 0: return (uint8_t)((x * 3u + y * 5u + plane * 71u) & 255u);
    case 1: return (uint8_t)rnd();
    case 2: return (uint8_t)((x * 2u + y + plane * 7u) & 255u);
    case 3: return (uint8_t)((((x / 7u) * 13u + (y / 3u) * 29u + plane) & 255u));
    case 4: return (uint8_t)(((x ^ y) + plane * 33u) & 255u);
    case 5: return (uint8_t)(((x / (plane == 0u ? 33u : 9u)) * 23u + y * 11u + plane) & 255u);
    default: return (uint8_t)((x + y + plane) & 255u);
    }
}
static void fill_plane(uint8_t *p, uint32_t w, uint32_t h, unsigned plane, int pat, int alpha) {
    uint32_t x, y;
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            unsigned v;
            if (alpha) {
                v = (pat == 4) ? (((x + y * 3u) % 5u) == 0u ? 0u : 255u) : (255u - ((x * 5u + y * 3u) & 255u));
                if (pat == 1) v = rnd() & 255u;
                if (pat == 7) v = 0u;
                if (pat == 8) v = (uint8_t)(y * 17u + x);
            } else if (pat == 6) {
                v = (y / 2u) * 37u;
            } else if (pat == 7) {
                v = 0u;
            } else if (pat == 8 && ((x * 37u + y * 91u) % 53u) != 0u) {
                v = 0u;
            } else {
                v = patval(pat, x, y, plane);
            }
            p[(size_t)y * w + x] = (uint8_t)v;
        }
    }
}
static size_t raw_bytes(uint32_t fmt, uint32_t w, uint32_t h) {
    uint64_t cw = ((uint64_t)w + 1u) / 2u;
    uint64_t ch = (fmt == QOI_NEXT_I420 || fmt == QOI_NEXT_YUVA420P) ? ((uint64_t)h + 1u) / 2u : h;
    int alpha = fmt == QOI_NEXT_YUVA420P || fmt == QOI_NEXT_YUVA422P;
    return (size_t)((uint64_t)w * h + 2u * cw * ch + (alpha ? (uint64_t)w * h : 0u));
}
static void fill_image(uint8_t *raw, uint32_t fmt, uint32_t w, uint32_t h, int pat) {
    uint32_t cw = (w + 1u) / 2u;
    uint32_t ch = (fmt == QOI_NEXT_I420 || fmt == QOI_NEXT_YUVA420P) ? (h + 1u) / 2u : h;
    size_t ysz = (size_t)w * h, csz = (size_t)cw * ch;
    fill_plane(raw, w, h, 0u, pat, 0);
    fill_plane(raw + ysz, cw, ch, 1u, pat, 0);
    fill_plane(raw + ysz + csz, cw, ch, 2u, pat, 0);
    if (fmt == QOI_NEXT_YUVA420P || fmt == QOI_NEXT_YUVA422P) {
        fill_plane(raw + ysz + 2u * csz, w, h, 3u, pat, 1);
    }
}
static void roundtrip(uint32_t w, uint32_t h, uint32_t fmt, int pat) {
    size_t rn = raw_bytes(fmt, w, h), sn = 0;
    uint8_t *raw = (uint8_t *)malloc(rn + 1u), *stream = 0;
    void *dec = 0;
    qoi_next_desc d, dd;
    int r;
    fill_image(raw, fmt, w, h, pat);
    memset(&d, 0, sizeof d);
    d.width = w;
    d.height = h;
    d.format = fmt;
    r = qoi_next_encode(raw, &d, &stream, &sn);
    CHECK(r == QOI_NEXT_OK && stream != 0 && sn >= 14u, "encode %ux%u fmt=%u pat=%d r=%d", w, h, fmt, pat, r);
    if (r != QOI_NEXT_OK) { free(raw); return; }
    r = qoi_next_decode(stream, sn, &dd, QOI_NEXT_KEEP, &dec);
    CHECK(r == QOI_NEXT_OK && dd.width == w && dd.height == h && dd.format == fmt && memcmp(raw, dec, rn) == 0,
        "roundtrip %ux%u fmt=%u pat=%d r=%d sn=%zu", w, h, fmt, pat, r, sn);
    free(dec);
    dec = 0;
    {
        uint8_t *s2 = (uint8_t *)malloc(sn + 1u);
        qoi_next_desc d2;
        void *p2 = 0;
        memcpy(s2, stream, sn);
        s2[sn] = 0;
        r = qoi_next_decode(s2, sn + 1u, &d2, QOI_NEXT_KEEP, &p2);
        CHECK(r == QOI_NEXT_ERR_TRAILING, "trailing %ux%u fmt=%u r=%d", w, h, fmt, r);
        free(p2);
        free(s2);
    }
    {
        qoi_next_desc d3;
        void *p3 = 0;
        r = qoi_next_decode(stream, sn - 1u, &d3, QOI_NEXT_KEEP, &p3);
        CHECK(r != QOI_NEXT_OK, "trunc1 %ux%u fmt=%u r=%d", w, h, fmt, r);
        free(p3);
    }
    free(stream);
    free(raw);
}
static void api_negative(void) {
    uint8_t raw[64];
    unsigned ri;
    for (ri = 0; ri < 64u; ri++) raw[ri] = (uint8_t)(ri + 1u);
    qoi_next_desc d, dd;
    uint8_t *stream = 0, *bad;
    size_t sn = 0, i;
    void *p = 0;
    int r;
    memset(&d, 0, sizeof d);
    d.width = 2;
    d.height = 1;
    d.format = QOI_NEXT_I422;
    r = qoi_next_encode(raw, &d, &stream, &sn);
    CHECK(r == QOI_NEXT_OK && sn >= 14u && stream && memcmp(stream, "QNC4", 4) == 0 && stream[4] == 0x41u,
          "api encode i422 r=%d flag=%u magic=%02x%02x%02x%02x", r, stream ? stream[4] : 0u,
          stream ? stream[0] : 0u, stream ? stream[1] : 0u, stream ? stream[2] : 0u, stream ? stream[3] : 0u);
    bad = (uint8_t *)malloc(sn + 32u);
    for (i = 0; i < sn; i++) {
        memcpy(bad, stream, sn);
        bad[0] = bad[0] == 'Q' ? 'X' : bad[0];
        r = qoi_next_decode(bad, sn, &dd, QOI_NEXT_KEEP, &p);
        if (r == QOI_NEXT_ERR_MAGIC) {
            free(p);
            p = 0;
            memcpy(bad, "QNC3", 4);
            r = qoi_next_decode(bad, sn, &dd, QOI_NEXT_KEEP, &p);
        }
        CHECK(r == QOI_NEXT_ERR_MAGIC, "bad magic X/old QNC3 r=%d", r);
        free(p);
        p = 0;
        memcpy(bad, stream, sn);
        bad[4] = 0x00u;
        r = qoi_next_decode(bad, sn, &dd, QOI_NEXT_KEEP, &p);
        CHECK(r == QOI_NEXT_ERR_FLAGS, "bad flags r=%d", r);
        free(p);
        p = 0;
        memcpy(bad, stream, sn);
        bad[4] = 0x42u;
        r = qoi_next_decode(bad, sn, &dd, QOI_NEXT_KEEP, &p);
        CHECK(r == QOI_NEXT_ERR_FLAGS, "bad flags 42 r=%d", r);
        free(p);
        p = 0;
        memcpy(bad, stream, sn);
        bad[5] = 1u;
        r = qoi_next_decode(bad, sn, &dd, QOI_NEXT_KEEP, &p);
        CHECK(r == QOI_NEXT_ERR_FLAGS, "bad hflags r=%d", r);
        free(p);
        p = 0;
        r = qoi_next_decode(stream, sn, &dd, QOI_NEXT_YUVA420P, &p);
        CHECK(r == QOI_NEXT_ERR_ARG, "out_format mismatch r=%d", r);
        free(p);
        p = 0;
        r = qoi_next_decode(stream, 3u, &dd, QOI_NEXT_KEEP, &p);
        CHECK(r == QOI_NEXT_ERR_TRUNCATED, "short stream r=%d", r);
        free(p);
        p = 0;
        break;
    }
    free(bad);
    free(stream);
    d.width = 0;
    stream = 0;
    r = qoi_next_encode(raw, &d, &stream, &sn);
    CHECK(r == QOI_NEXT_ERR_DIMENSIONS, "zero width r=%d", r);
    d.width = 2;
    d.format = QOI_NEXT_RGB;
    r = qoi_next_encode(raw, &d, &stream, &sn);
    CHECK(r == QOI_NEXT_ERR_FLAGS, "rgb rejected r=%d", r);
    d.format = QOI_NEXT_YUVA422P;
    d.flags = QOI_NEXT_ROW_RUN;
    stream = 0;
    r = qoi_next_encode(raw, &d, &stream, &sn);
    CHECK(r == QOI_NEXT_OK && stream[4] == 0x55u, "yuva422 row_run alias r=%d", r);
    free(stream);
    d.format = QOI_NEXT_I422;
    stream = 0;
    d.flags = QOI_NEXT_ROW_RUN;
    r = qoi_next_encode(raw, &d, &stream, &sn);
    CHECK(r == QOI_NEXT_ERR_FLAGS, "row_run rejected for no-alpha r=%d", r);
}

static void make_res_left(uint8_t *cur, const uint8_t *d, unsigned n, unsigned prev) {
    unsigned i, s = prev;
    for (i = 0; i < n; i++) {
        s = (s + d[i]) & 255u;
        cur[i] = (uint8_t)s;
    }
}
static void make_res_up(uint8_t *cur, const uint8_t *d, const uint8_t *up, unsigned n) {
    unsigned i;
    for (i = 0; i < n; i++) cur[i] = (uint8_t)(up[i] + d[i]);
}
static void expect_block(const uint8_t *cur, unsigned n, unsigned prev, const uint8_t *up, unsigned want_tag, unsigned fast) {
    uint8_t enc[64], out[16];
    uint8_t *p = enc;
    uint32_t field = 0;
    const uint8_t *rp = enc;
    int ok;
    memset(enc, 0xAA, sizeof enc);
    if (fast) qn_enc16(&p, &field, cur, prev, up);
    else qn_enc_block(&p, &field, cur, n, prev, up);
    ok = qn_dec_blk(&rp, p, field, out, n, prev, up);
    CHECK(ok == 1 && rp == p && memcmp(out, cur, n) == 0, "block n=%u tag=%u want=%u field=%u fast=%u",
        n, field >> 1, want_tag, field, fast);
    if (want_tag != 999u) CHECK((field >> 1) == want_tag, "tag n=%u got=%u want=%u fast=%u", n, field >> 1, want_tag, fast);
}
static void block_tests(void) {
    uint8_t cur[16], up[16], d[16];
    unsigned n, w, i, prev = 77u;
    for (i = 0; i < 16u; i++) up[i] = (uint8_t)(i * 19u + 5u);
    for (n = 1u; n <= 16u; n++) {
        for (w = 0; w < 40u; w++) {
            for (i = 0; i < n; i++) d[i] = (uint8_t)(rnd() >> (w % 8u));
            prev = rnd() & 255u;
            make_res_left(cur, d, n, prev);
            expect_block(cur, n, prev, 0, 999u, 0u);
            make_res_up(cur, d, up, n);
            expect_block(cur, n, prev, up, 999u, 0u);
            if (n == 16u) {
                make_res_left(cur, d, n, prev);
                expect_block(cur, n, prev, 0, 999u, 1u);
                make_res_up(cur, d, up, n);
                expect_block(cur, n, prev, up, 999u, 1u);
            }
        }
        for (i = 0; i < 16u; i++) cur[i] = (uint8_t)prev;
        expect_block(cur, n, prev, 0, 0, 0u);
        for (i = 0; i < 16u; i++) cur[i] = up[i];
        expect_block(cur, n, prev, up, 0, 0u);
    }
    memset(d, 0, 16);
    prev = 0;
    d[5] = 7u;
    make_res_left(cur, d, 16, prev);
    expect_block(cur, 16, prev, 0, 9, 1u);
    memset(d, 0, 16);
    d[1] = 3u; d[4] = 4u; d[9] = 5u; d[15] = 6u;
    make_res_left(cur, d, 16, prev);
    expect_block(cur, 16, prev, 0, 10, 1u);
    memset(d, 0, 16);
    d[0] = 15u; d[5] = 15u; d[10] = 15u;
    make_res_left(cur, d, 16, prev);
    expect_block(cur, 16, prev, 0, 11, 1u);
    memset(d, 0, 16);
    d[3] = 100u; d[12] = 100u;
    make_res_left(cur, d, 16, prev);
    expect_block(cur, 16, prev, 0, 12, 1u);
    memset(d, 0, 16);
    for (i = 0; i < 16u; i++) d[i] = 0xFEu;
    d[7] = 6u;
    make_res_left(cur, d, 16, prev);
    expect_block(cur, 16, prev, 0, 13, 1u);
    memset(d, 0, 16);
    for (i = 0; i < 16u; i++) d[i] = 1u;
    d[0] = 16u; d[8] = 16u;
    make_res_left(cur, d, 16, prev);
    expect_block(cur, 16, prev, 0, 14, 1u);
    memset(d, 0, 16);
    for (i = 8u; i < 16u; i++) d[i] = (i & 1u) ? 5u : 0xFBu;
    make_res_left(cur, d, 16, prev);
    expect_block(cur, 16, prev, 0, 15, 1u);
    memset(d, 0, 16);
    for (i = 0; i < 16u; i++) d[i] = 0xFEu;
    d[7] = 2u;
    make_res_left(cur, d, 16, prev);
    expect_block(cur, 16, prev, 0, 13, 0u);
    {
        uint8_t payload[32], out[16];
        const uint8_t *rp;
        int ok;
        memset(payload, 0, sizeof payload);
        payload[0] = 0x00u;
        rp = payload;
        ok = qn_dec_tail(&rp, payload + 1, 15u, 0u, out, 8u, 0, 0);
        CHECK(ok == 0, "half n=8 reject");
        payload[0] = 0x09u;
        rp = payload;
        ok = qn_dec16(&rp, payload + 1, 15u, 0u, out, 0, 0);
        CHECK(ok == 0, "half w0=9 reject");
        payload[0] = 0x90u;
        rp = payload;
        ok = qn_dec16(&rp, payload + 1, 15u, 0u, out, 0, 0);
        CHECK(ok == 0, "half w1=9 reject");
        payload[0] = 0x88u;
        rp = payload;
        ok = qn_dec16(&rp, payload + 9, 15u, 0u, out, 0, 0);
        CHECK(ok == 0, "half trunc reject");
    }
    {
        uint8_t out[16], b[32];
        const uint8_t *rp;
        memset(b, 0, sizeof b);
        rp = b;
        CHECK(qn_dec16(&rp, b + 2, 10u, 0u, out, 0, 0) == 0, "sparse bm=0 reject");
        rp = b;
        CHECK(qn_dec16(&rp, b + 2, 12u, 0u, out, 0, 0) == 0, "sp2 p1<=p0 reject");
        b[0] = 0x12u;
        rp = b;
        CHECK(qn_dec16(&rp, b + 3, 12u, 0u, out, 0, 0) == 0, "sp2 p1>=n reject");
        b[0] = 0x00u;
        rp = b;
        CHECK(qn_dec_tail(&rp, b + 2, 10u, 0u, out, 4u, 0, 0) == 0, "tail sparse bm=0 reject");
        b[0] = 0x01u;
        rp = b;
        CHECK(qn_dec_tail(&rp, b + 1, 9u, 0u, out, 1u, 0, 0) == 0, "tail sp1 pos>=n reject");
        b[0] = 0x40u;
        rp = b;
        CHECK(qn_dec_tail(&rp, b + 2, 10u, 0u, out, 4u, 0, 0) == 0, "tail sparse bm high reject");
        b[0] = 0xFFu;
        rp = b;
        CHECK(qn_dec_tail(&rp, b + 2, 13u, 0u, out, 4u, 0, 0) == 0, "tail esc trunc reject");
    }
}
static void alpha_negative(void) {
    uint8_t abuf[128], *ar0 = abuf + 32, *ar1 = abuf + 64, pbuf[32], tmpbuf[256], out0[64], out1[64];
    const uint8_t *p, *rp;
    uint8_t *pp = tmpbuf;
    int ok;
    unsigned i;
    memset(abuf, 1, sizeof abuf);
    memset(pbuf, 0, sizeof pbuf);
    pbuf[0] = 3u;
    p = pbuf;
    ok = qn_dec_alpha(&p, pbuf + 2, ar0, ar1, 16u, 16u, 32u, 2u, 0u, 1, 32u, 0u, 0u, 2u);
    CHECK(ok == 0, "420 am3 k=0 reject");
    pbuf[0] = (uint8_t)(3u | (7u << 2));
    p = pbuf;
    ok = qn_dec_alpha(&p, pbuf + 3, ar0, ar1, 16u, 16u, 32u, 2u, 0u, 1, 32u, 0u, 0u, 2u);
    CHECK(ok == 0, "420 am3 k=3 reject");
    pbuf[0] = (uint8_t)(3u | (1u << 2));
    pbuf[1] = 0x08u;
    p = pbuf;
    ok = qn_dec_alpha(&p, pbuf + 2, ar0, ar1, 16u, 16u, 32u, 2u, 0u, 1, 32u, 0u, 0u, 2u);
    CHECK(ok == 0, "420 am3 k=1 high bits reject");
    pbuf[0] = 2u;
    pbuf[1] = 0u;
    pbuf[2] = 0x40u;
    p = pbuf;
    ok = qn_dec_alpha(&p, pbuf + 3, ar0, ar1, 16u, 16u, 32u, 2u, 0u, 1, 32u, 0u, 0u, 2u);
    CHECK(ok == 0, "420 am2 reserved bit reject");
    pbuf[0] = 0u;
    p = pbuf;
    ok = qn_dec_alpha(&p, pbuf + 2, ar0, ar1, 16u, 16u, 32u, 2u, 0u, 0, 32u, 0u, 0u, 2u);
    CHECK(ok == 0, "420 am0 no up reject");
    pbuf[0] = 5u;
    p = pbuf;
    ok = qn_dec_alpha(&p, pbuf + 2, ar0, ar1, 16u, 16u, 32u, 2u, 0u, 1, 32u, 0u, 0u, 2u);
    CHECK(ok == 0, "420 am1 bad a0 reject");
    pbuf[0] = 2u;
    p = pbuf;
    ok = qn_dec_alpha(&p, pbuf + 2, ar0, ar1, 16u, 16u, 32u, 2u, 0u, 1, 32u, 0u, 0u, 2u);
    CHECK(ok == 0, "420 am2 trunc reject");
    memset(out0, 0xEE, sizeof out0);
    memset(out1, 0xEE, sizeof out1);
    for (i = 0; i < 64u; i++) out0[i] = (uint8_t)(i * 3u + 1u);
    memcpy(out1, out0, 64u);
    out0[0] = 5u;
    out1[3] = 9u;
    qn_enc_alpha(&pp, out0, out1, 0u, 0u, 32u, 2u, 32u, 0, 2u);
    rp = tmpbuf;
    memset(abuf, 0, sizeof abuf);
    ok = qn_dec_alpha(&rp, pp, ar0, ar1, 16u, 16u, 32u, 2u, 0u, 0, 32u, 0u, 0u, 2u);
    CHECK(ok == 1 && rp == pp && memcmp(ar0, out0, 32u) == 0 && memcmp(ar1, out1, 32u) == 0, "420 am3 roundtrip");
    memset(pbuf, 0, sizeof pbuf);
    pbuf[0] = 2u;
    p = pbuf;
    ok = qn_dec_alpha(&p, pbuf + 1, ar0, ar1, 16u, 16u, 32u, 1u, 0u, 0, 32u, 0u, 0u, 1u);
    CHECK(ok == 0, "422 am2 trunc reject");
    pbuf[0] = 2u;
    pbuf[1] = 0x10u;
    p = pbuf;
    ok = qn_dec_alpha(&p, pbuf + 2, ar0, ar1, 16u, 16u, 32u, 1u, 0u, 0, 32u, 0u, 0u, 1u);
    CHECK(ok == 0, "422 am2 reserved high reject");
    pbuf[0] = 2u;
    pbuf[1] = 0x08u;
    p = pbuf;
    ok = qn_dec_alpha(&p, pbuf + 2, ar0, ar1, 8u, 0u, 8u, 1u, 0u, 0, 32u, 0u, 0u, 1u);
    CHECK(ok == 0, "422 am2 unused field reject");
    pbuf[0] = 7u;
    p = pbuf;
    ok = qn_dec_alpha(&p, pbuf + 2, ar0, ar1, 8u, 0u, 8u, 1u, 0u, 0, 32u, 0u, 0u, 1u);
    CHECK(ok == 0, "422 am3 slot1 n1=0 reject");
    pbuf[0] = 0u;
    p = pbuf;
    ok = qn_dec_alpha(&p, pbuf + 2, ar0, ar1, 16u, 16u, 32u, 1u, 0u, 0, 32u, 0u, 0u, 1u);
    CHECK(ok == 0, "422 am0 no up reject");
    pbuf[0] = 1u;
    pbuf[1] = 9u;
    p = pbuf;
    ok = qn_dec_alpha(&p, pbuf + 2, ar0, ar1, 16u, 16u, 32u, 1u, 0u, 0, 32u, 0u, 0u, 1u);
    CHECK(ok == 1 && ar0[0] == 9u && ar0[31] == 9u, "422 am1 const decode");
    pp = tmpbuf;
    for (i = 0; i < 32u; i++) out0[i] = (uint8_t)(i * 5u + 3u);
    out0[1] = 4u;
    qn_enc_alpha(&pp, out0, out0, 0u, 0u, 32u, 1u, 32u, 0, 1u);
    rp = tmpbuf;
    memset(abuf, 0, sizeof abuf);
    ok = qn_dec_alpha(&rp, pp, ar0, ar0, 16u, 16u, 32u, 1u, 0u, 0, 32u, 0u, 0u, 1u);
    CHECK(ok == 1 && rp == pp && memcmp(ar0, out0, 32u) == 0, "422 alpha roundtrip");
}
static void yuv_raw_negative(void) {
    uint8_t payload[64], pix[64];
    int r;
    memset(payload, 0, sizeof payload);
    payload[0] = (uint8_t)(2u | 4u);
    r = qy_yuv_decode(payload, 1u, 1u, 1u, 0x01u, pix);
    CHECK(r == 1, "420 kind10 bit2 reject r=%d", r);
    r = qy_yuv_decode(payload, 1u, 1u, 1u, 0x41u, pix);
    CHECK(r == 1, "422 kind10 bit2 reject r=%d", r);
    payload[0] = (uint8_t)(2u | 8u);
    r = qy_yuv_decode(payload, 1u, 1u, 1u, 0x41u, pix);
    CHECK(r == 1, "422 kind10 achg i422 reject r=%d", r);
    payload[0] = (uint8_t)(2u | 16u);
    r = qy_yuv_decode(payload, 1u, 1u, 1u, 0x41u, pix);
    CHECK(r == 1, "422 kind10 yup gy0 reject r=%d", r);
    payload[0] = 1u;
    r = qy_yuv_decode(payload, 1u, 1u, 1u, 0x41u, pix);
    CHECK(r == 1, "422 run count0 reject r=%d", r);
    payload[0] = (uint8_t)(1u | (2u << 3));
    r = qy_yuv_decode(payload, 1u, 1u, 1u, 0x41u, pix);
    CHECK(r == 1, "422 overlong run reject r=%d", r);
    payload[0] = 3u;
    r = qy_yuv_decode(payload, 1u, 1u, 1u, 0x41u, pix);
    CHECK(r == 1, "422 kind3 i422 reject r=%d", r);
    payload[0] = 2u;
    r = qy_yuv_decode(payload, 1u, 1u, 1u, 0x41u, pix);
    CHECK(r == 0, "422 kind10 valid r=%d", r);
    payload[0] = 0u;
    payload[1] = 0u;
    payload[2] = 0x40u;
    r = qy_yuv_decode(payload, 3u, 1u, 1u, 0x41u, pix);
    CHECK(r == 1, "422 header reserved high reject r=%d", r);
    payload[0] = 0u;
    payload[1] = 0u;
    r = qy_yuv_decode(payload, 2u, 1u, 1u, 0x41u, pix);
    CHECK(r == 1, "422 truncated 3B header reject r=%d", r);
    payload[0] = 0u;
    payload[1] = 0u;
    payload[2] = 0u;
    r = qy_yuv_decode(payload, 3u, 1u, 1u, 0x41u, pix);
    CHECK(r == 0, "422 3B zero header valid r=%d", r);
    r = qy_yuv_decode(payload, 4u, 1u, 1u, 0x41u, pix);
    CHECK(r == 2, "422 trailing reject r=%d", r);
    payload[0] = 0u; payload[1] = 0u; payload[2] = 0u; payload[3] = 0u;
    r = qy_yuv_decode(payload, 4u, 1u, 1u, 0x01u, pix);
    CHECK(r == 0, "420 4B zero header valid r=%d", r);
}
static void fuzz_roundtrips(void) {
    unsigned k;
    for (k = 0; k < 240u; k++) {
        uint32_t w = 1u + (rnd() % 70u), h = 1u + (rnd() % 23u);
        uint32_t fmts[4] = { QOI_NEXT_I420, QOI_NEXT_YUVA420P, QOI_NEXT_I422, QOI_NEXT_YUVA422P };
        roundtrip(w, h, fmts[k & 3u], (int)(rnd() % 9u));
    }
}

int main(void) {
    static const uint32_t sizes[][2] = {
        {1,1},{2,1},{1,2},{2,2},{3,3},{7,5},{15,9},{16,2},{17,3},{31,2},{32,1},{33,2},
        {47,5},{63,7},{64,4},{65,9},{95,3},{96,2},{127,5},{129,7},{255,9},{257,3},{320,2},{513,11}
    };
    static const uint32_t fmts[4] = { QOI_NEXT_I420, QOI_NEXT_YUVA420P, QOI_NEXT_I422, QOI_NEXT_YUVA422P };
    unsigned si, pat, fi;
    int alpha0;
    for (fi = 0; fi < 4u; fi++) {
        for (si = 0; si < sizeof(sizes) / sizeof(sizes[0]); si++) {
            for (pat = 0; pat < 9u; pat++) roundtrip(sizes[si][0], sizes[si][1], fmts[fi], (int)pat);
        }
    }
    roundtrip(512u, 32u, QOI_NEXT_I420, 6);
    roundtrip(512u, 32u, QOI_NEXT_YUVA420P, 6);
    roundtrip(512u, 32u, QOI_NEXT_I422, 6);
    roundtrip(512u, 32u, QOI_NEXT_YUVA422P, 6);
    roundtrip(1024u, 64u, QOI_NEXT_I422, 7);
    roundtrip(1024u, 64u, QOI_NEXT_YUVA422P, 7);
    roundtrip(2048u, 1u, QOI_NEXT_I422, 8);
    roundtrip(2048u, 1u, QOI_NEXT_YUVA422P, 8);
    roundtrip(600u, 3u, QOI_NEXT_YUVA422P, 8);
    roundtrip(1920u, 8u, QOI_NEXT_YUVA422P, 4);
    for (alpha0 = 0; alpha0 < 2; alpha0++) {
        uint32_t w = 67u, h = 9u, fmt = alpha0 ? QOI_NEXT_YUVA422P : QOI_NEXT_YUVA420P;
        size_t rn = raw_bytes(fmt, w, h), sn = 0;
        uint8_t *raw = (uint8_t *)malloc(rn), *stream = 0;
        void *dec = 0;
        qoi_next_desc d, dd;
        int r;
        fill_image(raw, fmt, w, h, 0);
        if (alpha0) memset(raw + rn - (size_t)w * h, 0, (size_t)w * h);
        memset(&d, 0, sizeof d);
        d.width = w; d.height = h; d.format = fmt;
        r = qoi_next_encode(raw, &d, &stream, &sn);
        CHECK(r == QOI_NEXT_OK, "alpha0 encode r=%d", r);
        r = qoi_next_decode(stream, sn, &dd, QOI_NEXT_KEEP, &dec);
        CHECK(r == QOI_NEXT_OK && memcmp(raw, dec, rn) == 0, "alpha0 hidden rgb roundtrip r=%d", r);
        free(dec); free(stream); free(raw);
    }
    api_negative();
    block_tests();
    alpha_negative();
    yuv_raw_negative();
    fuzz_roundtrips();
    printf("SUMMARY checks=%d failures=%d\n", checks, failures);
    return failures ? 1 : 0;
}
