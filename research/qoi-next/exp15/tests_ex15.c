/* EX15 correctness tests: synthetic roundtrip + malformed stream rejection. */
#include "ex15.h"
#include <stdio.h>
#include <string.h>

static uint32_t rs = 0x12345678u;
static uint32_t rnd(void) { rs = rs * 1664525u + 1013904223u; return rs; }

static int roundtrip(const uint8_t *raw, uint32_t w, uint32_t h, const char *tag) {
    uint8_t *s = 0, *d = 0; size_t sn = 0, dn = 0; uint32_t dw = 0, dh = 0;
    int r = ex15_encode(raw, w, h, &s, &sn);
    if (r != EX15_OK) { printf("FAIL encode %s %ux%u r=%d\n", tag, w, h, r); return 1; }
    r = ex15_decode(s, sn, &dw, &dh, &d, &dn);
    if (r != EX15_OK || dw != w || dh != h) { printf("FAIL decode %s %ux%u r=%d\n", tag, w, h, r); free(s); free(d); return 1; }
    uint64_t cw = ((uint64_t)w + 1) / 2, ch = ((uint64_t)h + 1) / 2;
    size_t rn = (size_t)((uint64_t)w * h + 2 * cw * ch);
    if (dn != rn || memcmp(d, raw, rn) != 0) { printf("FAIL pixels %s %ux%u sn=%zu dn=%zu rn=%zu\n", tag, w, h, sn, dn, rn); free(s); free(d); return 1; }
    /* CRC corruption must fail. */
    if (sn > 20) { s[sn - 1] ^= 0x5Au; if (ex15_decode(s, sn, &dw, &dh, &d, &dn) == EX15_OK) { printf("FAIL crc %s\n", tag); free(s); return 1; } s[sn - 1] ^= 0x5Au; }
    /* Truncation must fail. */
    if (sn > 20 && ex15_decode(s, sn - 1, &dw, &dh, &d, &dn) == EX15_OK) { printf("FAIL trunc %s\n", tag); free(s); return 1; }
    free(d);
    free(s);
    return 0;
}

int main(void) {
    static const uint32_t dims[][2] = { {1,1},{1,7},{1,33},{2,1},{2,2},{2,31},{3,5},{4,4},{5,3},{7,9},{8,8},{15,17},{16,16},{17,5},{31,17},{32,32},{33,19},{48,33},{64,48},{123,77},{257,129},{4096,2},{8192,2},{5000,3} };
    int fails = 0, cases = 0;
    size_t di;
    for (di = 0; di < sizeof(dims)/sizeof(dims[0]); di++) {
        uint32_t w = dims[di][0], h = dims[di][1];
        uint64_t cw = ((uint64_t)w + 1) / 2, ch = ((uint64_t)h + 1) / 2;
        size_t rn = (size_t)((uint64_t)w * h + 2 * cw * ch);
        uint8_t *raw = (uint8_t *)malloc(rn);
        uint32_t k;
        for (k = 0; k < 8; k++) {
            size_t i;
            for (i = 0; i < rn; i++) {
                switch (k) {
                case 0: raw[i] = 0; break;
                case 1: raw[i] = 77; break;
                case 2: raw[i] = (uint8_t)i; break;
                case 3: raw[i] = (uint8_t)(rnd() >> 24); break;
                case 4: raw[i] = (uint8_t)((i / (w ? w : 1)) & 1 ? 40 : 200); break;
                case 5: raw[i] = (uint8_t)(rnd() & 3); break;
                case 6: raw[i] = (uint8_t)((i * 17u) & 255u); break;
                default: raw[i] = (uint8_t)((rnd() >> 24) & 15 ? (i & 255) : 250); break;
                }
            }
            fails += roundtrip(raw, w, h, "synthetic");
            cases++;
        }
        free(raw);
    }
    printf("synthetic cases=%d failures=%d\n", cases, fails);
    return fails ? 1 : 0;
}
