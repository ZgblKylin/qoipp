/* CRC/checksum ablation kernels for EX16 portability study. C99, static inline.
 * kc_init() fills 8 x 256 CRC-32/IEEE tables (slice-by-4/8); serial uses table 0.
 * kc_swar_sum() is a 4-lane 64-bit word checksum, NOT CRC-equivalent.
 */
#ifndef KC_KERNELS_H
#define KC_KERNELS_H
#include <stdint.h>
#include <stddef.h>
#include <string.h>

static uint32_t kc_tab[8][256];
static int kc_ready;
static inline void kc_init(void) {
    uint32_t i;
    int k, n;
    if (kc_ready) return;
    for (i = 0; i < 256u; i++) {
        uint32_t c = i;
        for (n = 0; n < 8; n++) c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
        kc_tab[0][i] = c;
    }
    for (k = 1; k < 8; k++)
        for (i = 0; i < 256u; i++) {
            uint32_t c = kc_tab[k - 1][i];
            kc_tab[k][i] = (c >> 8) ^ kc_tab[0][c & 255u];
        }
    kc_ready = 1;
}
static inline uint32_t kc_crc32_serial(const uint8_t *p, size_t n) {
    const uint32_t *t = kc_tab[0];
    uint32_t c = 0xFFFFFFFFu;
    while (n--) c = t[(c ^ *p++) & 255u] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}
static inline uint32_t kc_crc32_slice4(const uint8_t *p, size_t n) {
    uint32_t c = 0xFFFFFFFFu;
    while (n >= 4u) {
        uint32_t w = (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
        c ^= w;
        c = kc_tab[3][c & 255u] ^ kc_tab[2][(c >> 8) & 255u] ^ kc_tab[1][(c >> 16) & 255u] ^ kc_tab[0][c >> 24];
        p += 4; n -= 4u;
    }
    while (n--) c = kc_tab[0][(c ^ *p++) & 255u] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}
static inline uint32_t kc_crc32_slice8(const uint8_t *p, size_t n) {
    uint32_t c = 0xFFFFFFFFu;
    while (n >= 8u) {
        uint32_t lo = (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
        uint32_t hi = (uint32_t)p[4] | ((uint32_t)p[5] << 8) | ((uint32_t)p[6] << 16) | ((uint32_t)p[7] << 24);
        c ^= lo;
        c = kc_tab[7][c & 255u] ^ kc_tab[6][(c >> 8) & 255u] ^ kc_tab[5][(c >> 16) & 255u] ^ kc_tab[4][c >> 24]
          ^ kc_tab[3][hi & 255u] ^ kc_tab[2][(hi >> 8) & 255u] ^ kc_tab[1][(hi >> 16) & 255u] ^ kc_tab[0][hi >> 24];
        p += 8; n -= 8u;
    }
    while (n--) c = kc_tab[0][(c ^ *p++) & 255u] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}
static inline uint64_t kc_rotl64(uint64_t x, unsigned r) {
    return (x << r) | (x >> (64u - r));
}
static inline uint32_t kc_swar_sum(const uint8_t *p, size_t n) {
    uint64_t a = 0x243F6A8885A308D3ull, b = 0x13198A2E03707344ull;
    uint64_t c = 0xA4093822299F31D0ull, d = 0x082EFA98EC4E6C89ull;
    size_t i = 0;
    uint64_t x;
    for (; i + 32u <= n; i += 32u) {
        uint64_t w0, w1, w2, w3;
        memcpy(&w0, p + i, 8); memcpy(&w1, p + i + 8, 8);
        memcpy(&w2, p + i + 16, 8); memcpy(&w3, p + i + 24, 8);
        a += w0; b += w1; c += w2; d += w3;
        a ^= kc_rotl64(b, 13); b ^= kc_rotl64(c, 29);
        c ^= kc_rotl64(d, 47); d ^= kc_rotl64(a, 7);
    }
    for (; i + 8u <= n; i += 8u) {
        uint64_t w;
        memcpy(&w, p + i, 8);
        a += w; b ^= kc_rotl64(w, 17); c += kc_rotl64(w, 31); d ^= w;
        a = kc_rotl64(a, 9);
    }
    if (i < n) {
        uint64_t w = 0;
        unsigned sh = 0;
        for (; i < n; i++, sh += 8u) w |= (uint64_t)p[i] << sh;
        a += w; b ^= kc_rotl64(w, 11); c += w; d ^= kc_rotl64(w, 23);
    }
    x = a ^ kc_rotl64(b, 17) ^ kc_rotl64(c, 31) ^ kc_rotl64(d, 47) ^ (uint64_t)n;
    x ^= x >> 33; x *= 0xFF51AFD7ED558CCDull;
    x ^= x >> 33; x *= 0xC4CEB9FE1A85EC53ull;
    x ^= x >> 33;
    return (uint32_t)x;
}
#endif