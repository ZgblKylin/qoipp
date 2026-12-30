/* tests_exp20.c - correctness for the exp20 YUV-trait pixel core + path-A adapter. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define QOI_420_IMPLEMENTATION
#include "qoi_420_iface.h"

static unsigned long checks, fails;
static uint32_t rng_state = 0x12345678u;
static uint32_t rnd(void) {
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 17;
    rng_state ^= rng_state << 5;
    return rng_state;
}
static void ck(int ok, const char *msg) {
    checks++;
    if (!ok) { fails++; printf("FAIL %s\n", msg); }
}

static void fill_pattern(uint8_t *p, size_t n, int pat) {
    size_t i;
    for (i = 0; i < n; i++) {
        if (pat == 0) p[i] = (uint8_t)rnd();
        else if (pat == 1) p[i] = 0x5Au;
        else if (pat == 2) p[i] = (uint8_t)(i * 3u + (i >> 4));
        else p[i] = (uint8_t)((i & 63u) < 32u ? 10u : 240u);
    }
}

static void test_420(uint32_t w, uint32_t h, int yuva, int pat) {
    size_t raw_n, cap, n, i, chn = yuva ? 4u : 3u;
    uint8_t *raw, *out, *stream, *p444;
    raw_n = qoi420_raw_size(w, h, yuva);
    if (raw_n == 0u) { ck(0, "raw_size"); return; }
    cap = QOI_PLUS_HEADER_SIZE + (size_t)w * h * (chn + 1u);
    raw = (uint8_t *)malloc(raw_n);
    out = (uint8_t *)malloc(raw_n);
    stream = (uint8_t *)malloc(cap);
    p444 = (uint8_t *)malloc((size_t)w * h * chn);
    if (!raw || !out || !stream || !p444) { ck(0, "alloc"); free(raw); free(out); free(stream); free(p444); return; }
    fill_pattern(raw, raw_n, pat);
    memset(out, 0xA5, raw_n);
    if (yuva) {
        size_t ysz = (size_t)w * h, cw = ((size_t)w + 1u) / 2u, ch = ((size_t)h + 1u) / 2u;
        uint8_t *A = raw + ysz + 2u * cw * ch;
        if (pat == 1) memset(A, 0x7Fu, ysz);
        else if (pat == 2) memset(A, 0xFFu, ysz);
    }
    n = qoi420_encode(raw, w, h, yuva, stream, cap);
    ck(n > QOI_PLUS_HEADER_SIZE, "encode nonzero");
    if (n > QOI_PLUS_HEADER_SIZE) {
        ck(stream[0] == 0x51u && stream[1] == 0x50u && stream[2] == (uint8_t)(yuva ? 4u : 3u) && stream[3] == 1u, "header magic/ch/flag");
        ck(stream[4] == (uint8_t)w && stream[5] == (uint8_t)(w >> 8) && stream[8] == (uint8_t)h, "header dims");
        ck(qoi_plus_decode(stream, n, p444, (size_t)w * h * chn) == (size_t)w * h * chn, "core decode 444");
        {
            uint32_t x, y; int rep = 1;
            for (y = 0; y < h; y++) for (x = 0; x < w; x++) {
                size_t idx = (size_t)y * w + x;
                size_t top = (size_t)(2u * (y >> 1)) * w + (size_t)(2u * (x >> 1));
                if (p444[idx * chn + 1u] != p444[top * chn + 1u] ||
                    p444[idx * chn + 2u] != p444[top * chn + 2u]) rep = 0;
            }
            ck(rep, "decoded 444 chroma constant per 2x2");
        }
        ck(qoi420_decode(stream, n, w, h, yuva, out, raw_n) == 1, "adapter decode ok");
        ck(memcmp(raw, out, raw_n) == 0, "roundtrip raw byte equal");
        ck(qoi420_decode(stream, n - 1u, w, h, yuva, out, raw_n) == 0 || n < 13u, "truncated stream rejected");
        ck(qoi420_decode(stream, 5u, w, h, yuva, out, raw_n) == 0, "short stream rejected");
        ck(qoi420_decode(stream, n, w + 1u, h, yuva, out, raw_n) == 0, "wrong width rejected");
        ck(qoi420_decode(stream, n, w, h, yuva, out, raw_n - 1u) == 0, "small out cap rejected");
        ck(qoi420_decode(stream, n, w, h, !yuva, out, raw_n) == 0, "wrong mode rejected");
        for (i = 0; i < n; i += n / 7u + 1u) {
            uint8_t save = stream[i];
            stream[i] ^= 0xFFu;
            (void)qoi420_decode(stream, n, w, h, yuva, out, raw_n);
            stream[i] = save;
        }
    }
    ck(qoi420_encode(raw, w, h, yuva, stream, cap - 1u) == 0u, "small stream cap rejected");
    ck(qoi420_encode(0, w, h, yuva, stream, cap) == 0u, "null raw rejected");
    ck(qoi420_encode(raw, 0u, h, yuva, stream, cap) == 0u, "zero width rejected");
    ck((int)qoi420_raw_size(w, h, 0) > 0, "raw_size positive");
    free(raw); free(out); free(stream); free(p444);
}

static void test_444(uint32_t w, uint32_t h, unsigned ch, int pat) {
    size_t n = (size_t)w * h * ch, cap = QOI_PLUS_HEADER_SIZE + (size_t)w * h * (ch + 1u);
    uint8_t *src = (uint8_t *)malloc(n), *out = (uint8_t *)malloc(n), *stream = (uint8_t *)malloc(cap);
    size_t sn;
    if (!src || !out || !stream) { ck(0, "alloc444"); free(src); free(out); free(stream); return; }
    fill_pattern(src, n, pat);
    sn = qoi_plus_encode(src, w, h, ch, stream, cap);
    ck(sn > QOI_PLUS_HEADER_SIZE, "444 encode nonzero");
    if (sn > QOI_PLUS_HEADER_SIZE) {
        ck(stream[2] == (uint8_t)ch && stream[3] == 1u, "444 header ch/flag");
        ck(qoi_plus_decode(stream, sn, out, n) == n, "444 decode size");
        ck(memcmp(src, out, n) == 0, "444 roundtrip exact");
        ck(qoi_plus_decode(stream, sn - 1u, out, n) == 0u || sn < 13u, "444 truncated rejected");
    }
    free(src); free(out); free(stream);
}

int main(void) {
    static const uint32_t dims[][2] = {
        {1u, 1u}, {1u, 7u}, {7u, 1u}, {2u, 2u}, {2u, 5u}, {5u, 2u}, {3u, 3u},
        {4u, 4u}, {5u, 3u}, {16u, 16u}, {17u, 9u}, {31u, 17u}, {32u, 32u}, {63u, 5u}
    };
    size_t di; int pat, yuva;
    for (di = 0; di < sizeof(dims) / sizeof(dims[0]); di++) {
        for (yuva = 0; yuva <= 1; yuva++) {
            for (pat = 0; pat < 4; pat++) test_420(dims[di][0], dims[di][1], yuva, pat);
        }
        for (pat = 0; pat < 4; pat++) {
            test_444(dims[di][0], dims[di][1], 3u, pat);
            test_444(dims[di][0], dims[di][1], 4u, pat);
        }
    }
    {
        uint8_t pix[8] = {10u, 128u, 128u, 255u, 10u, 129u, 127u, 254u};
        uint8_t st[64], out[8];
        size_t n = qoi_plus_encode(pix, 2u, 1u, 4u, st, sizeof st);
        ck(n > QOI_PLUS_HEADER_SIZE && qoi_plus_decode(st, n, out, sizeof out) == sizeof out, "tiny 444 alpha");
        ck(memcmp(pix, out, sizeof pix) == 0, "tiny 444 alpha exact");
    }
    printf("SUMMARY checks=%lu failures=%lu\n", checks, fails);
    return fails != 0;
}