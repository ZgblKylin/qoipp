/* tests_exp20_pack.c - roundtrip/negative tests for the optional path-B I420 packer. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define QOI_420P_IMPLEMENTATION
#include "qoi_420_pack.h"
static unsigned long checks, fails;
static unsigned rng_state = 0x87654321u;
static unsigned rnd(void) {
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 17;
    rng_state ^= rng_state << 5;
    return rng_state;
}
static void ck(int ok, const char *msg) {
    checks++;
    if (!ok) { fails++; printf("FAIL %s\n", msg); }
}
static void run(uint32_t w, uint32_t h, int pat) {
    size_t raw_n = qoi420p_raw_size(w, h), cw = ((size_t)w + 1u) >> 1, chh = ((size_t)h + 1u) >> 1;
    size_t cap = QOI_PLUS_HEADER_SIZE + 2u * cw * chh * 5u, n, i;
    uint8_t *raw = (uint8_t *)malloc(raw_n), *out = (uint8_t *)malloc(raw_n);
    uint8_t *st = (uint8_t *)malloc(cap);
    if (!raw || !out || !st) { ck(0, "alloc"); free(raw); free(out); free(st); return; }
    for (i = 0; i < raw_n; i++) {
        if (pat == 0) raw[i] = (uint8_t)rnd();
        else if (pat == 1) raw[i] = 0x33u;
        else raw[i] = (uint8_t)(i * 5u + (i >> 3));
    }
    n = qoi420p_encode(raw, w, h, st, cap);
    ck(n > QOI_PLUS_HEADER_SIZE, "encode nonzero");
    if (n > QOI_PLUS_HEADER_SIZE) {
        ck(st[2] == 4u && st[3] == 1u, "header ch/flag");
        ck(qoi420p_decode(st, n, w, h, out, raw_n) == 1, "decode ok");
        ck(memcmp(raw, out, raw_n) == 0, "roundtrip exact");
        ck(qoi420p_decode(st, n - 1u, w, h, out, raw_n) == 0, "truncated rejected");
        ck(qoi420p_decode(st, n, w + 1u, h, out, raw_n) == 0, "wrong width rejected");
        ck(qoi420p_decode(st, n, w, h, out, raw_n - 1u) == 0, "small cap rejected");
    }
    ck(qoi420p_encode(raw, w, h, st, cap - 1u) == 0u, "small stream cap rejected");
    free(raw); free(out); free(st);
}
int main(void) {
    static const uint32_t dims[][2] = {
        {1u, 1u}, {1u, 7u}, {7u, 1u}, {2u, 2u}, {2u, 5u}, {5u, 2u}, {3u, 3u},
        {4u, 4u}, {5u, 3u}, {16u, 16u}, {17u, 9u}, {31u, 17u}, {32u, 32u}, {63u, 5u}
    };
    size_t i; int pat;
    for (i = 0; i < sizeof(dims) / sizeof(dims[0]); i++)
        for (pat = 0; pat < 3; pat++) run(dims[i][0], dims[i][1], pat);
    printf("SUMMARY checks=%lu failures=%lu\n", checks, fails);
    return fails != 0;
}
