/* EX16 RGB/RGBA synthetic correctness tests: roundtrip + malformed streams. */
#include "ex16_rgb.h"
#include <stdio.h>
#include <string.h>

static uint32_t rs = 0x12345678u;
static uint32_t rnd(void) { rs = rs * 1664525u + 1013904223u; return rs; }

static void fill_pattern(uint8_t *raw, uint32_t w, uint32_t h, int nch, int pat) {
    size_t n = (size_t)w * (size_t)h * (size_t)nch, i;
    switch (pat) {
    case 0: for (i = 0; i < n; i++) raw[i] = 0; break;
    case 1: for (i = 0; i < n; i++) raw[i] = (uint8_t)((i % (size_t)nch == 3) ? 255 : 200); break;
    case 2: for (i = 0; i < n; i++) raw[i] = (uint8_t)i; break;
    case 3: for (i = 0; i < n; i++) raw[i] = (uint8_t)(rnd() >> 24); break;
    case 4:
        if (w) {
            for (i = 0; i < (size_t)w * (size_t)nch; i++) raw[i] = (uint8_t)((i * 37u + 11u) & 255u);
            for (i = (size_t)w * (size_t)nch; i < n; i++) raw[i] = raw[i - (size_t)w * (size_t)nch];
        }
        break;
    case 5: {
        unsigned p[4] = {10, 20, 30, 255};
        size_t k;
        for (k = 0; k < (size_t)w * (size_t)h; k++) {
            int c;
            for (c = 0; c < nch; c++) {
                p[c] = (unsigned)((int)p[c] + (int)(rnd() % 5u) - 2) & 255u;
                raw[k * (size_t)nch + (size_t)c] = (uint8_t)p[c];
            }
        }
        break;
    }
    case 6:
        for (i = 0; i < n; i++) raw[i] = (uint8_t)((i % 97u == 0u) ? (rnd() >> 24) : 77u);
        break;
    case 7:
        for (i = 0; i < (size_t)w * (size_t)h; i++) {
            unsigned v = (unsigned)((i / 5u) & 1u) ? 255u : 0u;
            int c; for (c = 0; c < nch; c++) raw[i * (size_t)nch + (size_t)c] = (uint8_t)(c == 3 ? 255 : v);
        }
        break;
    case 8:
        for (i = 0; i < (size_t)w * (size_t)h; i++) {
            uint32_t v = (rnd() >> 16) & 3u;
            int c; for (c = 0; c < nch; c++) raw[i * (size_t)nch + (size_t)c] = (uint8_t)(v * 60u + (unsigned)c * 13u);
        }
        break;
    case 9:
        for (i = 0; i < (size_t)w * (size_t)h; i++) {
            uint32_t v = (rnd() >> 16) & 7u;
            int c; for (c = 0; c < nch; c++) raw[i * (size_t)nch + (size_t)c] = (uint8_t)(v * 29u + (unsigned)c * 17u);
        }
        break;
    case 10:
        for (i = 0; i < (size_t)w * (size_t)h; i++) {
            int c;
            for (c = 0; c < nch; c++) raw[i * (size_t)nch + (size_t)c] = (uint8_t)((i * 11u + (unsigned)c * 71u) & 255u);
            if (nch == 4) raw[i * 4u + 3u] = (uint8_t)(rnd() >> 24);
        }
        break;
    case 11:
        for (i = 0; i < (size_t)w * (size_t)h; i++) {
            int c; for (c = 0; c < nch; c++) raw[i * (size_t)nch + (size_t)c] = (uint8_t)(rnd() >> 24);
            if (nch == 4) raw[i * 4u + 3u] = 0;
        }
        break;
    case 12:
        for (i = 0; i < (size_t)w; i++) raw[i] = (uint8_t)(i * 3u);
        if ((size_t)w < n) memcpy(raw + w, raw, w);
        for (i = (size_t)w; i < n; i++) raw[i] = raw[i - (size_t)w];
        break;
    default:
        for (i = 0; i < (size_t)w * (size_t)h; i++) {
            int c;
            for (c = 0; c < nch; c++) raw[i * (size_t)nch + (size_t)c] = (uint8_t)((i * 5u + (unsigned)c * 17u) & 255u);
        }
        for (i = 0; i < n; i++) if ((rnd() & 31u) == 0u) raw[i] = (uint8_t)(rnd() >> 24);
        break;
    }
}

static int roundtrip(const uint8_t *raw, uint32_t w, uint32_t h, int nch, int pat) {
    uint8_t *s = 0, *d = 0;
    size_t sn = 0, dn = 0;
    uint32_t dw = 0, dh = 0; int dc = 0;
    int r = ex16rgb_encode(raw, w, h, nch, &s, &sn);
    size_t rn = (size_t)w * (size_t)h * (size_t)nch;
    if (r != EX16_OK) { printf("FAIL encode %ux%u nch=%d pat=%d r=%d\n", w, h, nch, pat, r); return 1; }
    r = ex16rgb_decode(s, sn, &dw, &dh, &dc, &d, &dn);
    if (r != EX16_OK || dw != w || dh != h || dc != nch || dn != rn) {
        printf("FAIL decode %ux%u nch=%d pat=%d r=%d dw=%u dh=%u dc=%d dn=%zu rn=%zu\n", w, h, nch, pat, r, dw, dh, dc, dn, rn);
        free(s); free(d); return 1;
    }
    if (memcmp(d, raw, rn) != 0) {
        size_t k; for (k = 0; k < rn; k++) if (d[k] != raw[k]) break;
        printf("FAIL pixels %ux%u nch=%d pat=%d at %zu\n", w, h, nch, pat, k);
        free(s); free(d); return 1;
    }
    free(s); free(d);
    return 0;
}

static int truncation_test(uint32_t w, uint32_t h, int nch, int pat) {
    size_t rn = (size_t)w * (size_t)h * (size_t)nch, sn = 0, cut;
    uint8_t *raw = (uint8_t *)malloc(rn), *s = 0;
    int fails = 0;
    uint32_t dw, dh; int dc; uint8_t *d = 0; size_t dn;
    fill_pattern(raw, w, h, nch, pat);
    if (ex16rgb_encode(raw, w, h, nch, &s, &sn) != EX16_OK) { free(raw); return 1; }
    for (cut = 0; cut < sn; cut++) {
        if (ex16rgb_decode(s, cut, &dw, &dh, &dc, &d, &dn) == EX16_OK) {
            printf("FAIL truncation accepted %ux%u nch=%d pat=%d cut=%zu/%zu\n", w, h, nch, pat, cut, sn);
            free(d); fails++; break;
        }
    }
    /* trailing byte must be rejected */
    {
        uint8_t *s2 = (uint8_t *)malloc(sn + 1);
        memcpy(s2, s, sn); s2[sn] = 0x5a;
        if (ex16rgb_decode(s2, sn + 1, &dw, &dh, &dc, &d, &dn) == EX16_OK) { printf("FAIL trailing accepted\n"); free(d); fails++; }
        free(s2);
    }
    /* random single-byte mutations must not crash (ASan) */
    {
        int k;
        for (k = 0; k < 64 && sn > 0; k++) {
            size_t pos = (size_t)(rnd() % (uint32_t)sn);
            uint8_t mask = (uint8_t)(1u << (rnd() & 7u));
            s[pos] ^= mask;
            if (ex16rgb_decode(s, sn, &dw, &dh, &dc, &d, &dn) == EX16_OK) free(d);
            s[pos] ^= mask;
        }
    }
    free(s); free(raw);
    return fails;
}

int main(void) {
    static const uint32_t dims[][2] = {
        {1,1},{1,7},{1,16},{1,17},{1,33},{2,1},{2,2},{3,5},{7,9},{8,8},{15,17},{16,16},
        {17,5},{31,17},{33,19},{48,33},{64,48},{80,80},{123,77},{257,129},{5000,3},{3,5000}
    };
    int fails = 0, cases = 0, di, pat, nch;
    for (di = 0; di < (int)(sizeof dims / sizeof dims[0]); di++) {
        uint32_t w = dims[di][0], h = dims[di][1];
        for (nch = 3; nch <= 4; nch++) {
            size_t rn = (size_t)w * (size_t)h * (size_t)nch;
            uint8_t *raw = (uint8_t *)malloc(rn);
            if (!raw) return 2;
            for (pat = 0; pat < 14; pat++) {
                rs = 0x12345678u + (uint32_t)(di * 31 + pat * 7 + nch);
                fill_pattern(raw, w, h, nch, pat);
                fails += roundtrip(raw, w, h, nch, pat);
                cases++;
            }
            free(raw);
        }
    }
    printf("synthetic cases=%d failures=%d\n", cases, fails);
    fails += truncation_test(16, 16, 4, 3);
    fails += truncation_test(16, 16, 3, 3);
    fails += truncation_test(33, 19, 4, 8);
    fails += truncation_test(33, 19, 3, 5);
    fails += truncation_test(17, 5, 4, 7);
    fails += truncation_test(1, 33, 4, 5);
    printf("negative failures=%d\n", fails);
    return fails ? 1 : 0;
}
