/* EX15: experimental I420-only codec for block-expression experiments.
 * NOT QNC2, not a candidate reference/spec change. New private bitstream.
 * Modes per 16-sample block: zero, fixed-width LEFT/UP, outlier split
 * (base k bits + 16-bit outlier mask + raw outlier bytes), long zero runs,
 * and row copy-up/constant fast paths. Compile-time switches below.
 * C99 scalar + GCC __int128/64-bit SWAR helpers (little-endian x86-64).
 */
#ifndef EX15_H
#define EX15_H
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#ifndef EX15_SPLIT
#define EX15_SPLIT 1
#endif
#ifndef EX15_ROWFAST
#define EX15_ROWFAST 1
#endif
#ifndef EX15_LONGZERO
#define EX15_LONGZERO 1
#endif
#ifndef EX15_SPLIT_MAXK
#define EX15_SPLIT_MAXK 5
#endif

#define EX15_OK 0
#define EX15_ERR_ARG 1
#define EX15_ERR_ALLOC 2
#define EX15_ERR_HEADER 3
#define EX15_ERR_CRC 4
#define EX15_ERR_BITS 5
#define EX15_ERR_CAP 6

#ifdef EX15_COUNTERS
static uint64_t ex15_stat[48];
#define EX15_INC(i) (ex15_stat[(i)]++)
#else
#define EX15_INC(i) ((void)0)
#endif

static uint32_t ex_crc256[256];
static int ex_tab_ready;
static void ex_init_tables(void) {
    uint32_t i;
    if (ex_tab_ready) return;
    for (i = 0; i < 256u; i++) {
        uint32_t c = i;
        int k;
        for (k = 0; k < 8; k++) c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
        ex_crc256[i] = c;
    }
    ex_tab_ready = 1;
}
static const uint8_t ex_zz[256] = {
    0x00, 0x02, 0x04, 0x06, 0x08, 0x0a, 0x0c, 0x0e, 0x10, 0x12, 0x14, 0x16, 0x18, 0x1a, 0x1c, 0x1e,
    0x20, 0x22, 0x24, 0x26, 0x28, 0x2a, 0x2c, 0x2e, 0x30, 0x32, 0x34, 0x36, 0x38, 0x3a, 0x3c, 0x3e,
    0x40, 0x42, 0x44, 0x46, 0x48, 0x4a, 0x4c, 0x4e, 0x50, 0x52, 0x54, 0x56, 0x58, 0x5a, 0x5c, 0x5e,
    0x60, 0x62, 0x64, 0x66, 0x68, 0x6a, 0x6c, 0x6e, 0x70, 0x72, 0x74, 0x76, 0x78, 0x7a, 0x7c, 0x7e,
    0x80, 0x82, 0x84, 0x86, 0x88, 0x8a, 0x8c, 0x8e, 0x90, 0x92, 0x94, 0x96, 0x98, 0x9a, 0x9c, 0x9e,
    0xa0, 0xa2, 0xa4, 0xa6, 0xa8, 0xaa, 0xac, 0xae, 0xb0, 0xb2, 0xb4, 0xb6, 0xb8, 0xba, 0xbc, 0xbe,
    0xc0, 0xc2, 0xc4, 0xc6, 0xc8, 0xca, 0xcc, 0xce, 0xd0, 0xd2, 0xd4, 0xd6, 0xd8, 0xda, 0xdc, 0xde,
    0xe0, 0xe2, 0xe4, 0xe6, 0xe8, 0xea, 0xec, 0xee, 0xf0, 0xf2, 0xf4, 0xf6, 0xf8, 0xfa, 0xfc, 0xfe,
    0xff, 0xfd, 0xfb, 0xf9, 0xf7, 0xf5, 0xf3, 0xf1, 0xef, 0xed, 0xeb, 0xe9, 0xe7, 0xe5, 0xe3, 0xe1,
    0xdf, 0xdd, 0xdb, 0xd9, 0xd7, 0xd5, 0xd3, 0xd1, 0xcf, 0xcd, 0xcb, 0xc9, 0xc7, 0xc5, 0xc3, 0xc1,
    0xbf, 0xbd, 0xbb, 0xb9, 0xb7, 0xb5, 0xb3, 0xb1, 0xaf, 0xad, 0xab, 0xa9, 0xa7, 0xa5, 0xa3, 0xa1,
    0x9f, 0x9d, 0x9b, 0x99, 0x97, 0x95, 0x93, 0x91, 0x8f, 0x8d, 0x8b, 0x89, 0x87, 0x85, 0x83, 0x81,
    0x7f, 0x7d, 0x7b, 0x79, 0x77, 0x75, 0x73, 0x71, 0x6f, 0x6d, 0x6b, 0x69, 0x67, 0x65, 0x63, 0x61,
    0x5f, 0x5d, 0x5b, 0x59, 0x57, 0x55, 0x53, 0x51, 0x4f, 0x4d, 0x4b, 0x49, 0x47, 0x45, 0x43, 0x41,
    0x3f, 0x3d, 0x3b, 0x39, 0x37, 0x35, 0x33, 0x31, 0x2f, 0x2d, 0x2b, 0x29, 0x27, 0x25, 0x23, 0x21,
    0x1f, 0x1d, 0x1b, 0x19, 0x17, 0x15, 0x13, 0x11, 0x0f, 0x0d, 0x0b, 0x09, 0x07, 0x05, 0x03, 0x01,
};
static uint32_t ex_crc32(const uint8_t *p, size_t n) {
    uint32_t c = 0xFFFFFFFFu;
    while (n--) c = ex_crc256[(c ^ *p++) & 255u] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}
static void ex_wr32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}
static uint32_t ex_rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

typedef struct { uint8_t *p; size_t n, cap; unsigned __int128 acc; unsigned have; int err; } ExBW;
static inline void ex_bw_bits(ExBW *w, uint64_t v, unsigned bits) {
    if (w->err) return;
    if (bits == 64) {
        w->acc |= (unsigned __int128)v << w->have;
        w->have += 64;
    } else {
        w->acc |= ((unsigned __int128)(v & ((1ull << bits) - 1u))) << w->have;
        w->have += bits;
    }
    if (w->have >= 64) {
        uint64_t x = (uint64_t)w->acc;
        if (w->n + 8 > w->cap) { w->err = 1; return; }
        memcpy(w->p + w->n, &x, 8);
        w->n += 8;
        w->acc >>= 64;
        w->have -= 64;
    }
}
static inline void ex_bw_wide(ExBW *w, uint64_t lo, uint64_t hi, unsigned bits) {
    if (bits <= 64) { ex_bw_bits(w, lo, bits); return; }
    ex_bw_bits(w, lo, 64);
    ex_bw_bits(w, hi, bits - 64);
}
static void ex_bw_finish(ExBW *w) {
    if (!w->have) return;
    if (w->n + 8 > w->cap) { w->err = 1; return; }
    uint64_t x = (uint64_t)w->acc;
    memcpy(w->p + w->n, &x, 8);
    w->n += (w->have + 7u) >> 3;
    w->have = 0;
    w->acc = 0;
}

typedef struct { const uint8_t *d; size_t n, next; unsigned __int128 acc; unsigned avail; int err; } ExBR;
static inline int ex_br_more(ExBR *b) {
    if (b->next + 8 <= b->n) {
        uint64_t v;
        memcpy(&v, b->d + b->next, 8);
        b->acc |= (unsigned __int128)v << b->avail;
        b->next += 8;
        b->avail += 64;
        return 1;
    }
    if (b->next < b->n) {
        b->acc |= (unsigned __int128)b->d[b->next++] << b->avail;
        b->avail += 8;
        return 1;
    }
    return 0;
}
static inline uint64_t ex_br_bits(ExBR *b, unsigned nbits) {
    uint64_t v;
    if (b->err || nbits == 0) return 0;
    while (b->avail < nbits) {
        if (!ex_br_more(b)) { b->err = 1; return 0; }
    }
    v = nbits == 64 ? (uint64_t)b->acc : ((uint64_t)b->acc & ((1ull << nbits) - 1u));
    b->acc >>= nbits;
    b->avail -= nbits;
    return v;
}

#define EX_LO 0x7f7f7f7f7f7f7f7full
#define EX_HI 0x8080808080808080ull
#define EX_ONE 0x0101010101010101ull
static inline uint64_t ex_badd(uint64_t a, uint64_t b) {
    return ((a & EX_LO) + (b & EX_LO)) ^ ((a ^ b) & EX_HI);
}
static inline uint64_t ex_unzz64(uint64_t u) {
    return ((u >> 1) & EX_LO) ^ ((u & EX_ONE) * 0xFFull);
}
static inline uint64_t ex_prefix8(uint64_t r) {
    r = ex_badd(r, r << 8);
    r = ex_badd(r, r << 16);
    r = ex_badd(r, r << 32);
    return r;
}

static inline uint64_t ex_bsub8(uint64_t a, uint64_t b) {
    return ex_badd(ex_badd(a, ~b), EX_ONE);
}
static inline uint64_t ex_zz8(uint64_t d) {
    return ((d << 1) & 0xfefefefefefefefeull) ^ (((d & EX_HI) >> 7) * 0xFFull);
}
static inline unsigned ex_fold_or(uint64_t m) {
    m |= m >> 32; m |= m >> 16; m |= m >> 8;
    return (unsigned)(m & 0xFFu);
}
static inline unsigned ex_ge8(uint64_t u, unsigned t) {
    uint64_t c = (uint64_t)(0x80u - t) * EX_ONE;
    uint64_t g = (u & EX_HI) | (((u & EX_LO) + c) & EX_HI);
    return (unsigned)(((g >> 7) * EX_ONE) >> 56);
}
static inline uint64_t ex_pack8(const uint8_t *u, int w) {
    uint64_t x;
    unsigned fm = (1u << w) - 1u;
    memcpy(&x, u, 8);
    x &= (uint64_t)fm * EX_ONE;
    x = (x & 0x00FF00FF00FF00FFull) | ((x & 0xFF00FF00FF00FF00ull) >> (8 - w));
    x = (x & 0x0000FFFF0000FFFFull) | ((x & 0xFFFF0000FFFF0000ull) >> (16 - 2 * w));
    x = (x & 0x00000000FFFFFFFFull) | ((x & 0xFFFFFFFF00000000ull) >> (32 - 4 * w));
    return x;
}
static inline uint64_t ex_unpack8(uint64_t p, int w) {
    uint64_t m4 = (1ull << (4 * w)) - 1ull;
    uint64_t m2 = ((1ull << (2 * w)) - 1ull) * 0x0000000100000001ull;
    uint64_t mw = ((1ull << w) - 1ull) * 0x0001000100010001ull;
    uint64_t y = (p & m4) | (((p >> (4 * w)) & m4) << 32);
    uint64_t z = (y & m2) | ((y & (m2 << (2 * w))) << (16 - 2 * w));
    return (z & mw) | ((z & (mw << w)) << (8 - w));
}
static inline void ex_put_byte(uint64_t *lo, uint64_t *hi, int i, uint64_t v) {
    if (i < 8) *lo = (*lo & ~(0xFFull << (8 * i))) | (v << (8 * i));
    else *hi = (*hi & ~(0xFFull << (8 * (i - 8)))) | (v << (8 * (i - 8)));
}

static inline void ex_bw_pack(ExBW *w, const uint8_t *u, int n, int width) {
    if (n == 16) {
        if (width == 8) {
            uint64_t lo, hi;
            memcpy(&lo, u, 8); memcpy(&hi, u + 8, 8);
            ex_bw_bits(w, lo, 64);
            ex_bw_bits(w, hi, 64);
        } else {
            unsigned bits = (unsigned)(8 * width);
            ex_bw_bits(w, ex_pack8(u, width), bits);
            ex_bw_bits(w, ex_pack8(u + 8, width), bits);
        }
    } else {
        int i;
        for (i = 0; i < n; i++) ex_bw_bits(w, u[i], (unsigned)width);
    }
}
static inline void ex_br_unpack(ExBR *b, int n, int width, uint64_t *plo, uint64_t *phi) {
    uint64_t lo = 0, hi = 0;
    if (n == 16) {
        if (width == 8) {
            lo = ex_br_bits(b, 64);
            hi = ex_br_bits(b, 64);
        } else {
            unsigned bits = (unsigned)(8 * width);
            lo = ex_unpack8(ex_br_bits(b, bits), width);
            hi = ex_unpack8(ex_br_bits(b, bits), width);
        }
    } else {
        int i;
        for (i = 0; i < n; i++) {
            uint64_t v = ex_br_bits(b, (unsigned)width);
            if (i < 8) lo |= v << (8 * i); else hi |= v << (8 * (i - 8));
        }
    }
    *plo = lo; *phi = hi;
}

static inline void ex_recon_left(uint8_t *cur, uint32_t x, int n, uint64_t lo, uint64_t hi) {
    int i;
    if (n == 16) {
        uint64_t a = ex_unzz64(lo), b = ex_unzz64(hi);
        uint64_t pv = x ? cur[x - 1u] : 0u;
        a = ex_prefix8(a);
        a = ex_badd(a, pv * EX_ONE);
        memcpy(cur + x, &a, 8);
        pv = (a >> 56) & 0xFFu;
        b = ex_prefix8(b);
        b = ex_badd(b, pv * EX_ONE);
        memcpy(cur + x + 8, &b, 8);
    } else {
        unsigned pv = x ? cur[x - 1u] : 0u;
        for (i = 0; i < n; i++) {
            unsigned u = (i < 8) ? (unsigned)((lo >> (8 * i)) & 0xFFu) : (unsigned)((hi >> (8 * (i - 8))) & 0xFFu);
            int d = (int)(u >> 1);
            if (u & 1u) d = -d - 1;
            pv = (pv + (unsigned)d) & 0xFFu;
            cur[x + (uint32_t)i] = (uint8_t)pv;
        }
    }
}
static inline void ex_recon_up(uint8_t *cur, const uint8_t *up, uint32_t x, int n, uint64_t lo, uint64_t hi) {
    int i;
    if (n == 16) {
        uint64_t a = ex_unzz64(lo), b = ex_unzz64(hi), al, bl;
        memcpy(&al, up + x, 8); memcpy(&bl, up + x + 8, 8);
        a = ex_badd(a, al); b = ex_badd(b, bl);
        memcpy(cur + x, &a, 8); memcpy(cur + x + 8, &b, 8);
    } else {
        for (i = 0; i < n; i++) {
            unsigned u = (i < 8) ? (unsigned)((lo >> (8 * i)) & 0xFFu) : (unsigned)((hi >> (8 * (i - 8))) & 0xFFu);
            int d = (int)(u >> 1);
            if (u & 1u) d = -d - 1;
            cur[x + (uint32_t)i] = (uint8_t)(up[x + (uint32_t)i] + d);
        }
    }
}
static inline void ex_recon_zero(uint8_t *cur, const uint8_t *up, uint32_t x, int n) {
    if (up) memcpy(cur + x, up + x, (size_t)n);
    else {
        uint8_t v = x ? cur[x - 1u] : 0u;
        memset(cur + x, v, (size_t)n);
    }
}

static void ex_flush_zeros(ExBW *w, int *kind, unsigned *pending, int y) {
    unsigned p = *pending, c;
    int k = *kind;
    *pending = 0;
    *kind = 0;
    while (p) {
        if (y > 0) ex_bw_bits(w, k == 2 ? 1u : 0u, 1);
#if EX15_LONGZERO
        if (p >= 3u) {
            c = p > 256u ? 256u : p;
            if (k == 1) EX15_INC(4); else EX15_INC(44);
            ex_bw_bits(w, 14, 4);
            ex_bw_bits(w, c - 1u, 8);
            p -= c;
            continue;
        }
#endif
        if (k == 1) EX15_INC(23);
        ex_bw_bits(w, 0, 4);
        p--;
    }
}

static void ex_put_block(ExBW *w, int n, const uint8_t *ul, unsigned ml,
                         const uint8_t *uu, unsigned mu, int y) {
    int use_up = 0, wbits, mode = -1;
    const uint8_t *u;
    unsigned m;
    int wl = ml ? 32 - __builtin_clz(ml) : 0;
    unsigned pl = ml ? 16u * (unsigned)wl : 0u;
    if (y > 0) {
        int wu = mu ? 32 - __builtin_clz(mu) : 0;
        unsigned pu = mu ? 16u * (unsigned)wu : 0u;
        use_up = pu < pl;
        if (use_up) { u = uu; m = mu; wbits = wu; }
        else { u = ul; m = ml; wbits = wl; }
    } else { u = ul; m = ml; wbits = wl; }
    if (use_up) EX15_INC(6); else EX15_INC(5);
    if (y > 0) ex_bw_bits(w, use_up ? 1u : 0u, 1);
    if (!m) {
        EX15_INC(7);
        ex_bw_bits(w, 0, 4);
        return;
    }
#if EX15_SPLIT
    if (n == 16) {
        uint64_t a, b;
        unsigned c, cost, best = 16u * (unsigned)wbits;
        memcpy(&a, u, 8); memcpy(&b, u + 8, 8);
        if (16u < best) {
            c = ex_ge8(a, 1u) + ex_ge8(b, 1u);
            cost = 16u + 8u * c;
            if (cost < best) { best = cost; mode = 0; }
        }
        if (wbits >= 3 && 32u < best) {
            c = ex_ge8(a, 3u) + ex_ge8(b, 3u);
            cost = 32u + 8u * c;
            if (cost < best) { best = cost; mode = 1; }
        }
        if (wbits >= 4 && 48u < best) {
            c = ex_ge8(a, 7u) + ex_ge8(b, 7u);
            cost = 48u + 8u * c;
            if (cost < best) { best = cost; mode = 2; }
        }
        if (wbits >= 5 && 64u < best) {
            c = ex_ge8(a, 15u) + ex_ge8(b, 15u);
            cost = 64u + 8u * c;
            if (cost < best) { best = cost; mode = 3; }
        }
        if (wbits >= 6 && 80u < best) {
            c = ex_ge8(a, 31u) + ex_ge8(b, 31u);
            cost = 80u + 8u * c;
            if (cost < best) { best = cost; mode = 4; }
        }
        if (wbits >= 7 && 96u < best) {
            c = ex_ge8(a, 63u) + ex_ge8(b, 63u);
            cost = 96u + 8u * c;
            if (cost < best) { best = cost; mode = 5; }
        }
    }
#endif
    {
        int tag = wbits;
        if (mode == 0) tag = 13;
        else if (mode == 1) tag = 9;
        else if (mode == 2) tag = 10;
        else if (mode == 3) tag = 11;
        else if (mode == 4) tag = 12;
        else if (mode == 5) tag = 15;
        ex_bw_bits(w, (uint64_t)tag, 4);
    }
    if (mode < 0) {
        EX15_INC(8);
        EX15_INC(9 + wbits - 1);
        ex_bw_pack(w, u, n, wbits);
    } else if (mode == 0) {
        unsigned mask = 0, mm;
        int i;
        EX15_INC(17); EX15_INC(43);
        for (i = 0; i < 16; i++) if (u[i]) mask |= 1u << i;
        ex_bw_bits(w, mask, 16);
        mm = mask;
        while (mm) {
            int j = __builtin_ctz(mm);
            mm &= mm - 1u;
            ex_bw_bits(w, u[j], 8);
        }
    } else {
        int k = 1 + mode, i;
        unsigned e = (1u << k) - 1u, mm = 0;
        uint8_t base[16];
        EX15_INC(17);
        if (mode == 1) EX15_INC(46);
        else if (mode == 2) EX15_INC(47);
        else if (mode == 3) EX15_INC(18);
        else if (mode == 4) EX15_INC(19);
        else EX15_INC(21);
        for (i = 0; i < 16; i++) {
            if (u[i] >= e) { base[i] = (uint8_t)e; mm |= 1u << i; }
            else base[i] = u[i];
        }
        ex_bw_pack(w, base, 16, k);
        while (mm) {
            int j = __builtin_ctz(mm);
            mm &= mm - 1u;
            ex_bw_bits(w, u[j], 8);
        }
    }
}

static void ex_put_row(ExBW *w, const uint8_t *cur, const uint8_t *up, uint32_t pw, int y) {
    uint32_t x = 0;
    unsigned pending = 0;
    int pkind = 0;
    while (x < pw) {
        uint32_t n = pw - x < 16u ? pw - x : 16u;
        uint8_t ul[16], uu[16];
        unsigned ml, mu = 0;
        if (n == 16) {
            uint64_t lo, hi, d, pred;
            memcpy(&lo, cur + x, 8);
            pred = (lo << 8) | (x ? (uint64_t)cur[x - 1u] : 0u);
            d = ex_zz8(ex_bsub8(lo, pred));
            memcpy(ul, &d, 8);
            memcpy(&hi, cur + x + 8, 8);
            pred = (hi << 8) | (lo >> 56);
            d = ex_zz8(ex_bsub8(hi, pred));
            memcpy(ul + 8, &d, 8);
            {
                uint64_t a, b;
                memcpy(&a, ul, 8); memcpy(&b, ul + 8, 8);
                ml = ex_fold_or(a | b);
            }
        } else {
            unsigned prev = x ? cur[x - 1u] : 0u, m0 = 0;
            uint32_t j;
            for (j = 0; j < n; j++) {
                unsigned c = cur[x + j];
                unsigned z = ex_zz[(c - prev) & 255u];
                ul[j] = (uint8_t)z; m0 |= z; prev = c;
            }
            ml = m0;
        }
        if (y > 0) {
            if (n == 16) {
                uint64_t a, b, d;
                memcpy(&a, cur + x, 8); memcpy(&b, up + x, 8);
                d = ex_zz8(ex_bsub8(a, b)); memcpy(uu, &d, 8);
                memcpy(&a, cur + x + 8, 8); memcpy(&b, up + x + 8, 8);
                d = ex_zz8(ex_bsub8(a, b)); memcpy(uu + 8, &d, 8);
                {
                    uint64_t a0, b0;
                    memcpy(&a0, uu, 8); memcpy(&b0, uu + 8, 8);
                    mu = ex_fold_or(a0 | b0);
                }
            } else {
                uint32_t j;
                unsigned m0 = 0;
                for (j = 0; j < n; j++) {
                    unsigned v = ex_zz[(unsigned)((int)cur[x + j] - (int)up[x + j]) & 255u];
                    uu[j] = (uint8_t)v; m0 |= v;
                }
                mu = m0;
            }
        }
        if (n == 16u && ml == 0) {
            EX15_INC(3);
            if (pkind != 1) {
                if (pending) ex_flush_zeros(w, &pkind, &pending, y);
                pkind = 1;
            }
            pending++;
            x += 16u;
            continue;
        }
        if (n == 16u && y > 0 && mu == 0) {
            EX15_INC(6); EX15_INC(7); EX15_INC(45);
            if (pkind != 2) {
                if (pending) ex_flush_zeros(w, &pkind, &pending, y);
                pkind = 2;
            }
            pending++;
            x += 16u;
            continue;
        }
        if (pending) ex_flush_zeros(w, &pkind, &pending, y);
        ex_put_block(w, (int)n, ul, ml, uu, mu, y);
        x += n;
    }
    if (pending) ex_flush_zeros(w, &pkind, &pending, y);
}

static int ex_get_block(ExBR *br, uint8_t *cur, const uint8_t *up, uint32_t x, int n, uint32_t pw, uint32_t *adv) {
    uint32_t tag;
    int pred_up = 0;
    if (up) {
        uint32_t pt = (uint32_t)ex_br_bits(br, 5);
        pred_up = (int)(pt & 1u);
        tag = pt >> 1;
    } else {
        tag = (uint32_t)ex_br_bits(br, 4);
    }
    if (tag == 0u) {
        EX15_INC(28);
        if (pred_up) EX15_INC(32); else EX15_INC(31);
        ex_recon_zero(cur, pred_up ? up : 0, x, n);
        *adv = (uint32_t)n;
        return !br->err;
    }
    if (tag <= 8u) {
        uint64_t lo, hi;
        EX15_INC(29);
        EX15_INC(35 + (int)tag - 1);
        if (pred_up) EX15_INC(32); else EX15_INC(31);
        ex_br_unpack(br, n, (int)tag, &lo, &hi);
        if (br->err) return 0;
        if (pred_up) ex_recon_up(cur, up, x, n, lo, hi);
        else ex_recon_left(cur, x, n, lo, hi);
        *adv = (uint32_t)n;
        return 1;
    }
    if (tag == 13u) {
        uint32_t mask, mm;
        uint64_t lo = 0, hi = 0;
        EX15_INC(30);
        if (pred_up) EX15_INC(32); else EX15_INC(31);
        if (n != 16) { br->err = 1; return 0; }
        mask = (uint32_t)ex_br_bits(br, 16);
        mm = mask;
        while (mm) {
            int i = __builtin_ctz(mm);
            mm &= mm - 1u;
            ex_put_byte(&lo, &hi, i, ex_br_bits(br, 8));
        }
        if (br->err) return 0;
        if (pred_up) ex_recon_up(cur, up, x, 16, lo, hi);
        else ex_recon_left(cur, x, 16, lo, hi);
        *adv = 16;
        return 1;
    }
    if (tag >= 9u && tag != 14u) {
        int k = tag == 15u ? 6 : (int)tag - 7;
        int esc = (1 << k) - 1;
        uint64_t lo, hi, e0, e1, C;
        EX15_INC(30);
        if (pred_up) EX15_INC(32); else EX15_INC(31);
        if (n != 16) { br->err = 1; return 0; }
        ex_br_unpack(br, 16, k, &lo, &hi);
        C = (uint64_t)(0x80u - (unsigned)esc) * EX_ONE;
        e0 = (lo & EX_HI) | (((lo & EX_LO) + C) & EX_HI);
        e1 = (hi & EX_HI) | (((hi & EX_LO) + C) & EX_HI);
        while (e0) {
            int j = __builtin_ctzll(e0) >> 3;
            e0 &= e0 - 1;
            ex_put_byte(&lo, &hi, j, ex_br_bits(br, 8));
        }
        while (e1) {
            int j = 8 + (__builtin_ctzll(e1) >> 3);
            e1 &= e1 - 1;
            ex_put_byte(&lo, &hi, j, ex_br_bits(br, 8));
        }
        if (br->err) return 0;
        if (pred_up) ex_recon_up(cur, up, x, 16, lo, hi);
        else ex_recon_left(cur, x, 16, lo, hi);
        *adv = 16;
        return 1;
    }
    if (n != 16 || x + 16u > pw) { br->err = 1; return 0; }
#if EX15_LONGZERO
    {
        uint32_t cnt = (uint32_t)ex_br_bits(br, 8) + 1u;
        if (br->err || (uint64_t)cnt * 16u > (uint64_t)(pw - x)) { br->err = 1; return 0; }
        if (pred_up && !up) { br->err = 1; return 0; }
        EX15_INC(27);
#ifdef EX15_COUNTERS
        if (pred_up) ex15_stat[32] += cnt; else ex15_stat[31] += cnt;
        ex15_stat[33] += cnt;
#endif
        if (pred_up) memcpy(cur + x, up + x, (size_t)cnt * 16u);
        else {
            uint8_t v = x ? cur[x - 1u] : 0u;
            memset(cur + x, v, (size_t)cnt * 16u);
        }
        *adv = cnt * 16u;
        return !br->err;
    }
#else
    br->err = 1;
    return 0;
#endif
}

static int ex_put_plane(ExBW *w, const uint8_t *px, uint32_t pw, uint32_t ph) {
    uint32_t y;
    for (y = 0; y < ph; y++) {
        const uint8_t *cur = px + (size_t)y * pw;
        const uint8_t *up = y ? cur - pw : 0;
#if EX15_ROWFAST
        if (y > 0 && memcmp(cur, up, pw) == 0) {
            ex_bw_bits(w, 1, 1); ex_bw_bits(w, 0, 1);
            EX15_INC(0);
            continue;
        }
        if (memcmp(cur + 1, cur, pw - 1u) == 0) {
            ex_bw_bits(w, 1, 1); ex_bw_bits(w, 1, 1); ex_bw_bits(w, cur[0], 8);
            EX15_INC(1);
            continue;
        }
        EX15_INC(2);
        ex_bw_bits(w, 0, 1);
#endif
        ex_put_row(w, cur, up, pw, (int)y);
    }
    return !w->err;
}

static int ex_get_plane(ExBR *br, uint8_t *px, uint32_t pw, uint32_t ph) {
    uint32_t y;
    for (y = 0; y < ph; y++) {
        uint8_t *cur = px + (size_t)y * pw;
        const uint8_t *up = y ? cur - pw : 0;
#if EX15_ROWFAST
        if (ex_br_bits(br, 1)) {
            uint32_t kind = (uint32_t)ex_br_bits(br, 1);
            if (kind == 0u) {
                EX15_INC(24);
                if (!up) { br->err = 1; return 0; }
                memcpy(cur, up, pw);
            } else {
                uint32_t v = (uint32_t)ex_br_bits(br, 8);
                EX15_INC(25);
                memset(cur, (int)v, pw);
            }
        } else
#endif
        {
            uint32_t x = 0;
            EX15_INC(26);
            while (x < pw) {
                uint32_t n = pw - x < 16u ? pw - x : 16u, adv = 0;
                if (!ex_get_block(br, cur, up, x, (int)n, pw, &adv)) return 0;
                x += adv;
            }
        }
        if (br->err) return 0;
    }
    return 1;
}

static int ex15_encode(const uint8_t *raw, uint32_t width, uint32_t height, uint8_t **out, size_t *out_size) {
    uint64_t cw, ch, raw_n;
    size_t cap;
    uint8_t *buf, *p;
    ExBW bw;
    uint32_t crc;
    uint64_t ysz, csz;
    if (!raw || !out || !out_size || !width || !height || width > 65536u || height > 65536u) return EX15_ERR_ARG;
    ex_init_tables();
    cw = ((uint64_t)width + 1u) / 2u;
    ch = ((uint64_t)height + 1u) / 2u;
    raw_n = (uint64_t)width * height + 2u * cw * ch;
    if (raw_n > 0xFFFFFFFFull || raw_n * 5u / 2u > (uint64_t)(size_t)-1 - 8192u) return EX15_ERR_CAP;
    cap = (size_t)(raw_n * 5u / 2u) + 8192u;
    buf = (uint8_t *)malloc(cap);
    if (!buf) return EX15_ERR_ALLOC;
    memcpy(buf, "EX15", 4);
    ex_wr32(buf + 4, width);
    ex_wr32(buf + 8, height);
    bw.p = buf + 12; bw.n = 0; bw.cap = cap - 12u; bw.acc = 0; bw.have = 0; bw.err = 0;
    ysz = (uint64_t)width * height;
    csz = cw * ch;
    if (!ex_put_plane(&bw, raw, width, height)) { free(buf); return EX15_ERR_CAP; }
    if (!ex_put_plane(&bw, raw + ysz, (uint32_t)cw, (uint32_t)ch)) { free(buf); return EX15_ERR_CAP; }
    if (!ex_put_plane(&bw, raw + ysz + csz, (uint32_t)cw, (uint32_t)ch)) { free(buf); return EX15_ERR_CAP; }
    ex_bw_finish(&bw);
    if (bw.err || bw.n + 16u > cap) { free(buf); return EX15_ERR_CAP; }
    p = buf + 12 + bw.n;
    crc = ex_crc32(buf, (size_t)(12u + bw.n));
    ex_wr32(p, crc);
    *out = buf;
    *out_size = 12u + bw.n + 4u;
    return EX15_OK;
}

static int ex15_decode(const uint8_t *s, size_t n, uint32_t *out_w, uint32_t *out_h, uint8_t **out, size_t *out_size) {
    uint32_t w, h, want;
    uint64_t cw, ch, raw_n, ysz, csz;
    size_t body_n;
    const uint8_t *body;
    uint8_t *pix;
    ExBR br;
    if (!s || !out || !out_size || n < 16u) return EX15_ERR_HEADER;
    if (memcmp(s, "EX15", 4) != 0) return EX15_ERR_HEADER;
    w = ex_rd32(s + 4); h = ex_rd32(s + 8);
    if (!w || !h || w > 65536u || h > 65536u) return EX15_ERR_HEADER;
    ex_init_tables();
    cw = ((uint64_t)w + 1u) / 2u;
    ch = ((uint64_t)h + 1u) / 2u;
    raw_n = (uint64_t)w * h + 2u * cw * ch;
    if (raw_n > 0xFFFFFFFFull || raw_n > (uint64_t)(size_t)-1) return EX15_ERR_HEADER;
    want = ex_rd32(s + n - 4u);
    if (ex_crc32(s, n - 4u) != want) return EX15_ERR_CRC;
    body_n = n - 16u;
    body = s + 12;
    br.d = body; br.n = body_n; br.next = 0; br.acc = 0; br.avail = 0; br.err = 0;
    pix = (uint8_t *)malloc((size_t)raw_n);
    if (!pix) return EX15_ERR_ALLOC;
    ysz = (uint64_t)w * h;
    csz = cw * ch;
    if (!ex_get_plane(&br, pix, w, h) ||
        !ex_get_plane(&br, pix + ysz, (uint32_t)cw, (uint32_t)ch) ||
        !ex_get_plane(&br, pix + ysz + csz, (uint32_t)cw, (uint32_t)ch) ||
        br.err ||
        ((uint64_t)br.next * 8u - br.avail > (uint64_t)body_n * 8u) ||
        ((uint64_t)body_n * 8u - ((uint64_t)br.next * 8u - br.avail) >= 8u)) {
        free(pix);
        return EX15_ERR_BITS;
    }
    if (out_w) *out_w = w;
    if (out_h) *out_h = h;
    *out = pix;
    *out_size = (size_t)raw_n;
    return EX15_OK;
}
#endif
