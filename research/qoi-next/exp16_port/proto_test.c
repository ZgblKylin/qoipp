/* EX16-style prototype roundtrip tests (synthetic planes + real Y planes). */
#include "ex16_port_proto.h"
#include <stdio.h>

static uint32_t rs = 0x12345678u;
static uint32_t rnd(void) { rs = rs * 1664525u + 1013904223u; return rs; }

static int roundtrip(const uint8_t *raw, uint32_t w, uint32_t h, const char *tag) {
    uint8_t *s = 0, *d = 0;
    size_t sn = 0, dn = 0;
    uint32_t dw = 0, dh = 0;
    size_t rn = (size_t)w * h;
    int r = proto_encode(raw, w, h, &s, &sn);
    if (r != PROTO_OK) { printf("FAIL encode %s %ux%u r=%d\n", tag, w, h, r); return 1; }
    r = proto_decode(s, sn, &dw, &dh, &d, &dn);
    if (r != PROTO_OK || dw != w || dh != h || dn != rn || memcmp(d, raw, rn) != 0) {
        printf("FAIL roundtrip %s %ux%u r=%d sn=%zu dn=%zu\n", tag, w, h, r, sn, dn);
        free(s); free(d); return 1;
    }
    if (sn > 13u && proto_decode(s, sn - 1u, &dw, &dh, &d, &dn) == PROTO_OK) {
        printf("FAIL truncation accepted %s %ux%u\n", tag, w, h);
        free(s); free(d); return 1;
    }
    free(s); free(d);
    return 0;
}

static int real_plane(const char *path, uint32_t w, uint32_t h) {
    FILE *f = fopen(path, "rb");
    uint8_t *raw;
    size_t n = (size_t)w * h;
    int fail;
    if (!f) { printf("SKIP real %s\n", path); return 0; }
    raw = (uint8_t *)malloc(n);
    if (!raw || fread(raw, 1, n, f) != n) { printf("FAIL read %s\n", path); fclose(f); free(raw); return 1; }
    fclose(f);
    fail = roundtrip(raw, w, h, path);
    printf("real %s %ux%u %s\n", path, w, h, fail ? "FAIL" : "PASS");
    free(raw);
    return fail;
}

int main(void) {
    static const uint32_t dims[][2] = {
        {1,1},{1,7},{2,1},{2,2},{3,5},{7,9},{8,8},{15,17},{16,16},{17,5},
        {31,17},{32,32},{33,19},{48,33},{64,48},{123,77},{120,120},{257,129},{4096,2},{5000,3}
    };
    int fails = 0, cases = 0, real = 0;
    size_t di;
    uint64_t total_stream = 0, total_raw = 0;
    for (di = 0; di < sizeof(dims) / sizeof(dims[0]); di++) {
        uint32_t w = dims[di][0], h = dims[di][1], k;
        size_t rn = (size_t)w * h, i;
        uint8_t *raw = (uint8_t *)malloc(rn);
        if (!raw) return 2;
        for (k = 0; k < 8u; k++) {
            for (i = 0; i < rn; i++) {
                switch (k) {
                case 0: raw[i] = 0; break;
                case 1: raw[i] = 77; break;
                case 2: raw[i] = (uint8_t)i; break;
                case 3: raw[i] = (uint8_t)(rnd() >> 24); break;
                case 4: raw[i] = (uint8_t)(((i / w) & 1u) ? 40 : 200); break;
                case 5: raw[i] = (uint8_t)(rnd() & 3u); break;
                case 6: raw[i] = (uint8_t)((i * 17u) & 255u); break;
                default: raw[i] = (uint8_t)(((rnd() >> 24) & 15u) ? (i & 255u) : 250u); break;
                }
            }
            fails += roundtrip(raw, w, h, "synthetic");
            cases++;
        }
        free(raw);
    }
    /* One real Y plane through the prototype, if the dataset file is present. */
    fails += real_plane("bin/qoi-next-research/data/round6/raw/photos/photo06_i420.raw", 1024, 768); real++;
    fails += real_plane("bin/qoi-next-research/data/round7/raw/photos/hphoto01_i420.raw", 1920, 1200); real++;
    (void)total_stream; (void)total_raw;
    printf("proto cases=%d real_probes=%d failures=%d\n", cases, real, fails);
    return fails ? 1 : 0;
}