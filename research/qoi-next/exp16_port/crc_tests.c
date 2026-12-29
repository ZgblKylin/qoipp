/* CRC/checksum kernel correctness + error-detection tests (C99). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "crc_kernels.h"

static uint32_t bitwise_crc32(const uint8_t *p, size_t n) {
    uint32_t c = 0xFFFFFFFFu;
    size_t i;
    int k;
    for (i = 0; i < n; i++) {
        c ^= p[i];
        for (k = 0; k < 8; k++) c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
    }
    return c ^ 0xFFFFFFFFu;
}
static uint32_t ref_swar(const uint8_t *p, size_t n) { return kc_swar_sum(p, n); }

typedef uint32_t (*fn_t)(const uint8_t *, size_t);
static const char *names[4] = {"crc_serial", "crc_slice4", "crc_slice8", "swar4"};

static void fill(uint8_t *p, size_t n, uint32_t seed) {
    size_t i;
    uint32_t x = seed ? seed : 1u;
    for (i = 0; i < n; i++) {
        x ^= x << 13; x ^= x >> 17; x ^= x << 5;
        p[i] = (uint8_t)x;
    }
}

int main(void) {
    static uint8_t buf[4096];
    size_t lens[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 15, 16, 17, 31, 32, 33, 63, 64, 65, 127, 128, 255, 256, 257, 1000, 4095, 4096};
    fn_t fns[4];
    size_t li;
    int fi, fail = 0;
    const char *vec = "123456789";
    fns[0] = kc_crc32_serial; fns[1] = kc_crc32_slice4; fns[2] = kc_crc32_slice8; fns[3] = kc_swar_sum;
    kc_init();
    for (fi = 0; fi < 3; fi++) {
        uint32_t v = fns[fi]((const uint8_t *)vec, 9);
        printf("vector %s: %08x (expect cbf43926) %s\n", names[fi], (unsigned)v, v == 0xCBF43926u ? "PASS" : "FAIL");
        if (v != 0xCBF43926u) fail = 1;
    }
    for (li = 0; li < sizeof(lens) / sizeof(lens[0]); li++) {
        size_t n = lens[li];
        uint32_t ref;
        fill(buf, n ? n : 1u, 17u + (uint32_t)n);
        ref = bitwise_crc32(buf, n);
        for (fi = 0; fi < 3; fi++) {
            uint32_t v = fns[fi](buf, n);
            if (v != ref) { printf("len %zu %s: %08x != %08x FAIL\n", n, names[fi], (unsigned)v, (unsigned)ref); fail = 1; }
        }
    }
    printf("crc cross-check lengths=%zu: %s\n", sizeof(lens) / sizeof(lens[0]), fail ? "FAIL" : "PASS");
    if (fail) return 1;

    /* Exhaustive single-bit errors on 512 B. */
    {
        size_t L = 512, bits = L * 8u, t;
        uint32_t base[4];
        unsigned miss[4] = {0, 0, 0, 0};
        fill(buf, L, 101u);
        for (fi = 0; fi < 4; fi++) base[fi] = fns[fi](buf, L);
        for (t = 0; t < bits; t++) {
            size_t bi = t >> 3; uint8_t mask = (uint8_t)(1u << (t & 7u));
            buf[bi] ^= mask;
            for (fi = 0; fi < 4; fi++) if (fns[fi](buf, L) == base[fi]) miss[fi]++;
            buf[bi] ^= mask;
        }
        printf("single-bit errors len=512 bits=%zu", bits);
        for (fi = 0; fi < 4; fi++) printf(" %s=%u", names[fi], miss[fi]);
        printf("\n");
    }
    /* Exhaustive double-bit errors on 256 B. */
    {
        size_t L = 256, bits = L * 8u, i, j;
        uint32_t base[4];
        unsigned miss[4] = {0, 0, 0, 0};
        unsigned long long tot = 0;
        fill(buf, L, 202u);
        for (fi = 0; fi < 4; fi++) base[fi] = fns[fi](buf, L);
        for (i = 0; i < bits; i++) {
            uint8_t mi = (uint8_t)(1u << (i & 7u));
            buf[i >> 3] ^= mi;
            for (j = i + 1; j < bits; j++) {
                uint8_t mj = (uint8_t)(1u << (j & 7u));
                buf[j >> 3] ^= mj;
                tot++;
                for (fi = 0; fi < 4; fi++) if (fns[fi](buf, L) == base[fi]) miss[fi]++;
                buf[j >> 3] ^= mj;
            }
            buf[i >> 3] ^= mi;
        }
        printf("double-bit errors len=256 pairs=%llu", tot);
        for (fi = 0; fi < 4; fi++) printf(" %s=%u", names[fi], miss[fi]);
        printf("\n");
    }
    /* Burst errors: contiguous 2..24 bits in a 1024 B buffer. */
    {
        size_t L = 1024, bits = L * 8u, s;
        unsigned len;
        uint32_t base[4];
        unsigned miss[4] = {0, 0, 0, 0};
        unsigned long long tot = 0;
        fill(buf, L, 303u);
        for (fi = 0; fi < 4; fi++) base[fi] = fns[fi](buf, L);
        for (len = 2; len <= 24; len++) {
            for (s = 0; s + len <= bits; s++) {
                unsigned k;
                for (k = 0; k < len; k++) buf[(s + k) >> 3] ^= (uint8_t)(1u << ((s + k) & 7u));
                tot++;
                for (fi = 0; fi < 4; fi++) if (fns[fi](buf, L) == base[fi]) miss[fi]++;
                for (k = 0; k < len; k++) buf[(s + k) >> 3] ^= (uint8_t)(1u << ((s + k) & 7u));
            }
        }
        printf("burst errors len=1024 bits=2..24 tests=%llu", tot);
        for (fi = 0; fi < 4; fi++) printf(" %s=%u", names[fi], miss[fi]);
        printf("\n");
    }
    /* Random 2..8 bit errors in a 4096 B buffer. */
    {
        size_t L = 4096, bits = L * 8u;
        uint32_t base[4];
        unsigned miss[4] = {0, 0, 0, 0};
        unsigned long long tot = 0;
        uint32_t x = 0x12345678u;
        int trial;
        fill(buf, L, 404u);
        for (fi = 0; fi < 4; fi++) base[fi] = fns[fi](buf, L);
        for (trial = 0; trial < 20000; trial++) {
            size_t pos[8];
            int m, k;
            x ^= x << 13; x ^= x >> 17; x ^= x << 5;
            m = 2 + (int)(x % 7u);
            for (k = 0; k < m; k++) {
                x ^= x << 13; x ^= x >> 17; x ^= x << 5;
                pos[k] = (size_t)(x % bits);
            }
            for (k = 0; k < m; k++) buf[pos[k] >> 3] ^= (uint8_t)(1u << (pos[k] & 7u));
            tot++;
            for (fi = 0; fi < 4; fi++) if (fns[fi](buf, L) == base[fi]) miss[fi]++;
            for (k = 0; k < m; k++) buf[pos[k] >> 3] ^= (uint8_t)(1u << (pos[k] & 7u));
        }
        printf("random 2..8 bit errors len=4096 trials=%llu", tot);
        for (fi = 0; fi < 4; fi++) printf(" %s=%u", names[fi], miss[fi]);
        printf("\n");
    }
    (void)ref_swar;
    return 0;
}