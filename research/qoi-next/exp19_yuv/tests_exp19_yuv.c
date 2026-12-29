/* Synthetic + negative tests for the exp19 YUV fast core. */
#define QOI_NEXT_IMPLEMENTATION
#include "qoi_yuv_api.h"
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
    static const unsigned period[4] = { 9u, 17u, 33u, 64u };
case 5:
        return (uint8_t)(((x / period[plane & 3u]) * 23u + y * 11u + plane) & 255u);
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
static void fill_image(uint8_t *raw, uint32_t w, uint32_t h, int yuva, int pat) {
    uint32_t cw = (w + 1u) / 2u, ch = (h + 1u) / 2u;
    size_t ysz = (size_t)w * h, csz = (size_t)cw * ch;
    fill_plane(raw, w, h, 0u, pat, 0);
    fill_plane(raw + ysz, cw, ch, 1u, pat, 0);
    fill_plane(raw + ysz + csz, cw, ch, 2u, pat, 0);
    if (yuva) fill_plane(raw + ysz + 2u * csz, w, h, 3u, pat, 1);
}
static size_t raw_bytes(uint32_t w, uint32_t h, int yuva) {
    uint64_t cw = ((uint64_t)w + 1u) / 2u, ch = ((uint64_t)h + 1u) / 2u;
    return (size_t)((uint64_t)w * h + 2u * cw * ch + (yuva ? (uint64_t)w * h : 0u));
}
static void roundtrip(uint32_t w, uint32_t h, int yuva, int pat) {
    size_t rn = raw_bytes(w, h, yuva), sn = 0;
    uint8_t *raw = (uint8_t *)malloc(rn + 1u);
    uint8_t *stream = 0;
    void *dec = 0;
    qoi_next_desc d, dd;
    int r;
    fill_image(raw, w, h, yuva, pat);
    memset(&d, 0, sizeof d);
    d.width = w;
    d.height = h;
    d.format = yuva ? QOI_NEXT_YUVA420P : QOI_NEXT_I420;
    r = qoi_next_encode(raw, &d, &stream, &sn);
    CHECK(r == QOI_NEXT_OK && stream != 0 && sn >= 14u, "encode %ux%u yuva=%d pat=%d r=%d", w, h, yuva, pat, r);
    if (r != QOI_NEXT_OK) { free(raw); return; }
    r = qoi_next_decode(stream, sn, &dd, QOI_NEXT_KEEP, &dec);
    CHECK(r == QOI_NEXT_OK && dd.width == w && dd.height == h && dd.format == d.format && memcmp(raw, dec, rn) == 0,
          "roundtrip %ux%u yuva=%d pat=%d r=%d sn=%zu", w, h, yuva, pat, r, sn);
    free(dec);
    dec = 0;
    {
        uint8_t *s2 = (uint8_t *)malloc(sn + 1u);
        qoi_next_desc d2;
        void *p2 = 0;
        memcpy(s2, stream, sn);
        s2[sn] = 0;
        r = qoi_next_decode(s2, sn + 1u, &d2, QOI_NEXT_KEEP, &p2);
        CHECK(r == QOI_NEXT_ERR_TRAILING, "trailing %ux%u yuva=%d pat=%d r=%d", w, h, yuva, pat, r);
        free(p2);
        free(s2);
    }
    {
        qoi_next_desc d3;
        void *p3 = 0;
        r = qoi_next_decode(stream, sn - 1u, &d3, QOI_NEXT_KEEP, &p3);
        CHECK(r != QOI_NEXT_OK, "trunc1 %ux%u yuva=%d pat=%d r=%d", w, h, yuva, pat, r);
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
    d.format = QOI_NEXT_I420;
    r = qoi_next_encode(raw, &d, &stream, &sn);
    CHECK(r == QOI_NEXT_OK, "api encode unit r=%d", r);
    bad = (uint8_t *)malloc(sn + 32u);
    for (i = 0; i < sn; i++) {
        memcpy(bad, stream, sn);
        bad[0] = bad[0] == 'Q' ? 'X' : bad[0];
        r = qoi_next_decode(bad, sn, &dd, QOI_NEXT_KEEP, &p);
        CHECK(r == QOI_NEXT_ERR_MAGIC, "bad magic r=%d", r);
        free(p);
        p = 0;
        memcpy(bad, stream, sn);
        bad[4] = 0x00u;
        r = qoi_next_decode(bad, sn, &dd, QOI_NEXT_KEEP, &p);
        CHECK(r == QOI_NEXT_ERR_FLAGS, "bad flags r=%d", r);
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
    d.format = QOI_NEXT_YUVA420P;
    d.flags = QOI_NEXT_ROW_RUN;
    stream = 0;
    r = qoi_next_encode(raw, &d, &stream, &sn);
    CHECK(r == QOI_NEXT_OK, "yuva row_run alias r=%d", r);
    free(stream);
}

/* ---------------- block level tests ---------------- */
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
static void expect_block(const uint8_t *cur, unsigned n, unsigned prev, const uint8_t *up, unsigned want_tag) {
    uint8_t enc[64], out[16];
    uint8_t *p = enc;
    uint32_t field = 0;
    const uint8_t *rp = enc;
    int ok;
    memset(enc, 0xAA, sizeof enc);
    qn_enc_block(&p, &field, cur, n, prev, up);
    ok = qn_dec_blk(&rp, p, field, out, n, prev, up);
    CHECK(ok == 1 && rp == p && memcmp(out, cur, n) == 0, "block n=%u tag=%u want=%u field=%u", n, field >> 1, want_tag, field);
    if (want_tag != 999u) CHECK((field >> 1) == want_tag, "tag n=%u got=%u want=%u", n, field >> 1, want_tag);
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
            expect_block(cur, n, prev, 0, 999u);
            make_res_up(cur, d, up, n);
            expect_block(cur, n, prev, up, 999u);
        }
        for (i = 0; i < 16u; i++) cur[i] = (uint8_t)prev;
        expect_block(cur, n, prev, 0, 0);
        for (i = 0; i < 16u; i++) cur[i] = up[i];
        expect_block(cur, n, prev, up, 0);
    }
    /* required tags on n=16 */
    memset(d, 0, 16);
    make_res_left(cur, d, 16, 0);
    prev = 0;
    expect_block(cur, 16, 0, 0, 0);
    memset(d, 0, 16);
    d[5] = 7u;
    make_res_left(cur, d, 16, prev);
    expect_block(cur, 16, prev, 0, 9);
    memset(d, 0, 16);
    d[1] = 3u; d[4] = 4u; d[9] = 5u; d[15] = 6u;
    make_res_left(cur, d, 16, prev);
    expect_block(cur, 16, prev, 0, 10);
    memset(d, 0, 16);
    d[0] = 15u; d[5] = 15u; d[10] = 15u;
    make_res_left(cur, d, 16, prev);
    expect_block(cur, 16, prev, 0, 11);
    memset(d, 0, 16);
    d[3] = 100u; d[12] = 100u;
    make_res_left(cur, d, 16, prev);
    expect_block(cur, 16, prev, 0, 12);
    memset(d, 0, 16);
    for (i = 0; i < 16u; i++) d[i] = 0xFEu; /* -2 */
    d[7] = 2u;
    make_res_left(cur, d, 16, prev);
    expect_block(cur, 16, prev, 0, 13);
    memset(d, 0, 16);
    for (i = 0; i < 16u; i++) d[i] = 0xFEu; /* -2 */
    d[11] = 6u;
    make_res_left(cur, d, 16, prev);
    expect_block(cur, 16, prev, 0, 13);
    memset(d, 0, 16);
    for (i = 0; i < 16u; i++) d[i] = 1u;
    d[0] = 16u; d[8] = 16u;
    make_res_left(cur, d, 16, prev);
    expect_block(cur, 16, prev, 0, 14);
    memset(d, 0, 16);
    for (i = 8u; i < 16u; i++) d[i] = (i & 1u) ? 5u : 0xFBu; /* +5, -5 */
    make_res_left(cur, d, 16, prev);
    expect_block(cur, 16, prev, 0, 15);
    memset(d, 0, 16);
    for (i = 0; i < 8u; i++) d[i] = 1u;
    for (i = 8u; i < 16u; i++) d[i] = 15u;
    make_res_left(cur, d, 16, prev);
    expect_block(cur, 16, prev, 0, 15);
    /* FIXED widths w=2..8 */
    for (w = 2u; w <= 8u; w++) {
        unsigned v = (1u << (w - 1u)) - 1u;
        memset(d, 0, 16);
        for (i = 0; i < 16u; i++) d[i] = (i & 1u) ? (uint8_t)v : (uint8_t)(-(int)v);
        make_res_left(cur, d, 16, prev);
        expect_block(cur, 16, prev, 0, w);
    }
    /* FIXED w=1 decode (crafted: all codes 0 -> residual -1) */
    {
        uint8_t payload[4] = { 0, 0, 0, 0 }, out[16];
        const uint8_t *rp = payload;
        uint8_t want[16];
        int ok;
        for (i = 0; i < 16u; i++) want[i] = (uint8_t)(prev - (i + 1u));
        ok = qn_dec16(&rp, payload + 2, 1u, 0u, out, 0, prev);
        CHECK(ok == 1 && rp == payload + 2 && memcmp(out, want, 16) == 0, "fixed w1 decode");
    }
    /* HALF_FIXED crafted decode for n=9..16, w0,w1 in 0..8 */
    for (n = 9u; n <= 16u; n++) {
        unsigned w0, w1;
        for (w0 = 0; w0 <= 8u; w0++) {
            for (w1 = 0; w1 <= 8u; w1++) {
                uint8_t payload[32], out[16], want[16];
                const uint8_t *rp = payload;
                unsigned m = n - 8u, nb1 = (m * w1 + 7u) >> 3;
                uint64_t lo = 0, hi = 0;
                int ok;
                memset(payload, 0, sizeof payload);
                payload[0] = (uint8_t)(w0 | (w1 << 4));
                for (i = 0; i < 8u; i++) {
                    uint64_t code = w0 ? (rnd() & ((1u << w0) - 1u)) : 0u;
                    lo |= code << (8u * i);
                }
                for (i = 0; i < m; i++) {
                    uint64_t code = w1 ? (rnd() & ((1u << w1) - 1u)) : 0u;
                    hi |= code << (8u * i);
                }
                if (w0) {
                    uint64_t q = qn_pack8(lo, w0);
                    memcpy(payload + 1, &q, 8);
                }
                if (w1) {
                    uint64_t q = qn_pack8(hi, w1);
                    memcpy(payload + 1 + w0, &q, 8);
                }
                {
                    unsigned s = prev, k;
                    for (k = 0; k < 8u; k++) {
                        int dv = w0 ? (int)((lo >> (8u * k)) & 255u) - (int)(1u << (w0 - 1u)) : 0;
                        s = (s + dv) & 255u;
                        want[k] = (uint8_t)s;
                    }
                    for (k = 0; k < m; k++) {
                        int dv = w1 ? (int)((hi >> (8u * k)) & 255u) - (int)(1u << (w1 - 1u)) : 0;
                        s = (s + dv) & 255u;
                        want[8u + k] = (uint8_t)s;
                    }
                }
                if (n == 16u) ok = qn_dec16(&rp, payload + 1 + w0 + nb1, 15u, 0u, out, 0, prev);
                else ok = qn_dec_tail(&rp, payload + 1 + w0 + nb1, 15u, 0u, out, n, 0, prev);
                if (!(ok == 1 && memcmp(out, want, n) == 0)) {
                    failures++;
                    printf("FAIL half decode n=%u w0=%u w1=%u ok=%d\n", n, w0, w1, ok);
                }
                checks++;
            }
        }
    }
    /* HALF_FIXED rejections */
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
    /* negative payloads for dec16 / dec_tail */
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
        b[0] = 0x01u; /* pos 1 >= n=1 */
        rp = b;
        CHECK(qn_dec_tail(&rp, b + 1, 9u, 0u, out, 1u, 0, 0) == 0, "tail sp1 pos>=n reject");
        b[0] = 0x40u; /* bm bit 6 >= n=4 */
        rp = b;
        CHECK(qn_dec_tail(&rp, b + 2, 10u, 0u, out, 4u, 0, 0) == 0, "tail sparse bm high reject");
        b[0] = 0x11u;
        rp = b;
        CHECK(qn_dec_tail(&rp, b + 3, 12u, 0u, out, 2u, 0, 0) == 0, "tail sp2 p1>=n reject");
        b[0] = 0xFFu;
        rp = b;
        CHECK(qn_dec_tail(&rp, b + 2, 13u, 0u, out, 4u, 0, 0) == 0, "tail esc trunc reject");
    }
    /* predictor zero shortcuts with nonzero up/prev */
    {
        for (i = 0; i < 16u; i++) cur[i] = 9u;
        expect_block(cur, 16, 9u, 0, 0);
        for (i = 0; i < 16u; i++) cur[i] = up[i];
        expect_block(cur, 16, 0u, up, 0);
    }
}
static void alpha_negative(void) {
    uint8_t a0buf[32], ar0[32], ar1[32], pbuf[32];
    const uint8_t *p;
    int ok;
    memset(ar0, 1, sizeof ar0);
    memset(ar1, 1, sizeof ar1);
    memset(pbuf, 0, sizeof pbuf);
    pbuf[0] = 3u; /* am=3, mask=0 */
    p = pbuf;
    ok = qn_dec_alpha(&p, pbuf + 2, ar0, ar1, 16u, 16u, 32u, 2u, 0u, 1, 32u, 0u, 0u);
    CHECK(ok == 0, "am3 k=0 reject");
    pbuf[0] = (uint8_t)(3u | (7u << 2)); /* mask 7 -> k=3 */
    p = pbuf;
    ok = qn_dec_alpha(&p, pbuf + 3, ar0, ar1, 16u, 16u, 32u, 2u, 0u, 1, 32u, 0u, 0u);
    CHECK(ok == 0, "am3 k=3 reject");
    pbuf[0] = (uint8_t)(3u | (1u << 2));
    pbuf[1] = 0x08u; /* k=1 unused high bits nonzero */
    p = pbuf;
    ok = qn_dec_alpha(&p, pbuf + 2, ar0, ar1, 16u, 16u, 32u, 2u, 0u, 1, 32u, 0u, 0u);
    CHECK(ok == 0, "am3 k=1 high bits reject");
    pbuf[0] = 0u;
    pbuf[1] = 0u;
    p = pbuf;
    ok = qn_dec_alpha(&p, pbuf + 2, ar0, ar1, 16u, 16u, 32u, 2u, 0u, 0, 32u, 0u, 0u);
    CHECK(ok == 0, "am0 no up reject");
    pbuf[0] = 5u;
    pbuf[1] = 0u;
    p = pbuf;
    ok = qn_dec_alpha(&p, pbuf + 2, ar0, ar1, 16u, 16u, 32u, 2u, 0u, 1, 32u, 0u, 0u);
    CHECK(ok == 0, "am1 bad a0 reject");
    pbuf[0] = 2u;
    p = pbuf;
    ok = qn_dec_alpha(&p, pbuf + 2, ar0, ar1, 16u, 16u, 32u, 2u, 0u, 1, 32u, 0u, 0u);
    CHECK(ok == 0, "am2 trunc reject");
    /* am=3 round trip k=1 and k=2 */
    {
        uint8_t a[64], out0[64], out1[64], tmpbuf[128];
        uint8_t *pp = tmpbuf;
        unsigned i;
        const uint8_t *rp;
        for (i = 0; i < 64u; i++) a[i] = (uint8_t)(i * 3u + 1u);
        /* rows==2, pw=32, n0=n1=16; leave all slots at left except slot 1 and slot 3 changed */
        memset(out0, 0xEE, sizeof out0);
        memset(out1, 0xEE, sizeof out1);
        memcpy(out0, a, 32);
        memcpy(out1, a, 32);
        out0[0] = 5u; /* slot0 first row changed */
        memcpy(out0 + 32, a, 32);
        memcpy(out1 + 32, a, 32);
        out1[3] = 9u;
        /* encoder with have_up=1 requires up row for pred; use have_up=0 for simplicity */
        qn_enc_alpha(&pp, out0, out1, 0u, 0u, 32u, 2u, 32u, 0);
        rp = tmpbuf;
        memset(ar0, 0, sizeof ar0);
        memset(ar1, 0, sizeof ar1);
        ok = qn_dec_alpha(&rp, pp, ar0, ar1, 16u, 16u, 32u, 2u, 0u, 0, 32u, 0u, 0u);
        CHECK(ok == 1 && rp == pp && memcmp(ar0, out0, 32u) == 0 && memcmp(ar1, out1, 32u) == 0, "am3 roundtrip k1/k2");
    }
    (void)a0buf;
}
static void yuv_raw_negative(void) {
    uint8_t payload[32], pix[64];
    int r;
    /* 1x1 I420: one group, pw=1, rows=1, n0=1, nc=1 (cw=1,ch=1) */
    /* kind10 bit2 set */
    payload[0] = (uint8_t)(2u | 4u);
    r = qy_yuv_decode(payload, 1u, 1u, 1u, 0, pix);
    CHECK(r == 1, "kind10 bit2 reject r=%d", r);
    payload[0] = (uint8_t)(2u | 32u);
    r = qy_yuv_decode(payload, 1u, 1u, 1u, 0, pix);
    CHECK(r == 1, "kind10 bit5 reject r=%d", r);
    payload[0] = (uint8_t)(2u | 8u); /* achg on I420 */
    r = qy_yuv_decode(payload, 1u, 1u, 1u, 0, pix);
    CHECK(r == 1, "kind10 achg i420 reject r=%d", r);
    payload[0] = (uint8_t)(2u | 16u); /* yup on gy=0 */
    r = qy_yuv_decode(payload, 1u, 1u, 1u, 0, pix);
    CHECK(r == 1, "kind10 yup gy0 reject r=%d", r);
    payload[0] = 1u; /* kind1 count 0 */
    r = qy_yuv_decode(payload, 1u, 1u, 1u, 0, pix);
    CHECK(r == 1, "run count0 reject r=%d", r);
    payload[0] = (uint8_t)(1u | (31u << 3)); /* count 31 needs ext byte */
    r = qy_yuv_decode(payload, 1u, 1u, 1u, 0, pix);
    CHECK(r == 1, "short stream reject r=%d", r);
    payload[0] = 1u | (2u << 3); /* count 2 for a 1-group image -> leftover run */
    r = qy_yuv_decode(payload, 1u, 1u, 1u, 0, pix);
    CHECK(r == 1, "overlong run reject r=%d", r);
    payload[0] = 3u; /* kind3 on i420 */
    payload[1] = payload[2] = payload[3] = 0;
    r = qy_yuv_decode(payload, 4u, 1u, 1u, 0, pix);
    CHECK(r == 1, "kind3 i420 reject r=%d", r);
    payload[0] = 2u; /* kind10 left-zero short group, valid */
    r = qy_yuv_decode(payload, 1u, 1u, 1u, 0, pix);
    CHECK(r == 0, "kind10 valid r=%d", r);
}

int main(void) {
    static const uint32_t sizes[][2] = {
        {1,1},{2,1},{1,2},{2,2},{3,3},{7,5},{15,9},{16,2},{17,3},{31,2},{32,1},{33,2},
        {47,5},{63,7},{64,4},{65,9},{95,3},{96,2},{127,5},{129,7},{255,9},{257,3},{320,2},{513,11}
    };
    unsigned si, pat;
    int yuva;
    for (yuva = 0; yuva < 2; yuva++) {
        for (si = 0; si < sizeof(sizes) / sizeof(sizes[0]); si++) {
            for (pat = 0; pat < 9u; pat++) roundtrip(sizes[si][0], sizes[si][1], yuva, (int)pat);
        }
    }
    roundtrip(512u, 32u, 0, 6);
    roundtrip(512u, 32u, 1, 6);
    roundtrip(1024u, 64u, 0, 7);
    roundtrip(600u, 3u, 0, 8);
    roundtrip(600u, 3u, 1, 8);
    roundtrip(1920u, 8u, 1, 4);
    api_negative();
    block_tests();
    alpha_negative();
    yuv_raw_negative();
    printf("SUMMARY checks=%d failures=%d\n", checks, failures);
    return failures ? 1 : 0;
}
