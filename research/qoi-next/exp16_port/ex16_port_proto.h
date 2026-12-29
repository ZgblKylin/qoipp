/* EX16 portability prototype: byte-aligned 16-sample block codec, pure ISO C99.
 * NOT a QNC3/QNC4 format proposal: private demo format (1-byte block tag, I420 Y-plane only).
 * Exercises: rd64/wr64 via memcpy, 5-op SWAR bsub8, Offset-Binary biasing,
 * 16-entry nibble width table, w<=5 multiply prefix sum, byte-aligned pack8/unpack8,
 * 8-byte-slack 64-bit payload stores/loads. No __int128, no GNU builtins, no CRC.
 */
#ifndef EX16_PORT_PROTO_H
#define EX16_PORT_PROTO_H
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#define PROTO_OK 0
#define PROTO_ERR_ARG 1
#define PROTO_ERR_MEM 2
#define PROTO_ERR_STREAM 3

#define P_LO 0x7f7f7f7f7f7f7f7full
#define P_HI 0x8080808080808080ull
#define P_ONE 0x0101010101010101ull

static const uint8_t proto_bl4[16] = {0,1,2,2,3,3,3,3,4,4,4,4,4,4,4,4};
static const uint8_t proto_cbias[9] = {0,127,126,124,120,112,96,64,0};

static inline uint64_t proto_rd64(const uint8_t *p) { uint64_t v; memcpy(&v, p, 8); return v; }
static inline void proto_wr64(uint8_t *p, uint64_t v) { memcpy(p, &v, 8); }
static inline uint32_t proto_rd32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
static inline void proto_wr32(uint8_t *p, uint32_t v) { memcpy(p, &v, 4); }

static inline uint64_t proto_badd(uint64_t a, uint64_t b) {
    return ((a & P_LO) + (b & P_LO)) ^ ((a ^ b) & P_HI);
}
static inline uint64_t proto_bsub8(uint64_t a, uint64_t b) {
    return ((a | P_HI) - (b & P_LO)) ^ ((a ^ ~b) & P_HI);
}
static inline uint64_t proto_mag64(uint64_t d) {
    return d ^ (((d & P_HI) >> 7) * 0xFFull);
}
static inline uint64_t proto_bias64(uint64_t d, unsigned w) {
    return (d ^ P_HI) - (uint64_t)proto_cbias[w] * P_ONE;
}
static inline uint64_t proto_unbias64(uint64_t u, unsigned w) {
    return (u + (uint64_t)proto_cbias[w] * P_ONE) ^ P_HI;
}
static inline unsigned proto_width_d(uint64_t d0, uint64_t d1) {
    uint64_t m = proto_mag64(d0) | proto_mag64(d1);
    unsigned b;
    m |= m >> 32; m |= m >> 16; m |= m >> 8;
    b = (unsigned)(m & 255u);
    b = b < 16u ? proto_bl4[b] : 4u + proto_bl4[b >> 4];
    return b + 1u;
}
static inline uint64_t proto_pack8(uint64_t x, unsigned w) {
    uint64_t fm = ((uint64_t)1 << w) - 1u;
    x &= fm * P_ONE;
    x = (x & 0x00FF00FF00FF00FFull) | ((x & 0xFF00FF00FF00FF00ull) >> (8u - w));
    x = (x & 0x0000FFFF0000FFFFull) | ((x & 0xFFFF0000FFFF0000ull) >> (16u - 2u * w));
    x = (x & 0x00000000FFFFFFFFull) | ((x & 0xFFFFFFFF00000000ull) >> (32u - 4u * w));
    return x;
}
static inline uint64_t proto_unpack8(uint64_t p, unsigned w) {
    uint64_t m4 = ((uint64_t)1 << (4u * w)) - 1u;
    uint64_t m2 = (((uint64_t)1 << (2u * w)) - 1u) * 0x0000000100000001ull;
    uint64_t mw = (((uint64_t)1 << w) - 1u) * 0x0001000100010001ull;
    uint64_t y = (p & m4) | (((p >> (4u * w)) & m4) << 32);
    uint64_t z = (y & m2) | ((y & (m2 << (2u * w))) << (16u - 2u * w));
    return (z & mw) | ((z & (mw << w)) << (8u - w));
}
static inline void proto_put16(uint8_t *d, uint64_t lo, uint64_t hi, unsigned w) {
    if (w <= 4u) {
        proto_wr64(d, proto_pack8(lo, w) | (proto_pack8(hi, w) << (8u * w)));
    } else {
        proto_wr64(d, proto_pack8(lo, w));
        proto_wr64(d + w, proto_pack8(hi, w));
    }
}
static inline void proto_get16(const uint8_t *s, unsigned w, uint64_t *lo, uint64_t *hi) {
    if (w <= 4u) {
        uint64_t p = proto_rd64(s);
        uint64_t mask = w == 4u ? ~(uint64_t)0 : (((uint64_t)1 << (8u * w)) - 1u);
        *lo = proto_unpack8(p & mask, w);
        *hi = proto_unpack8(p >> (8u * w), w);
    } else {
        *lo = proto_unpack8(proto_rd64(s), w);
        *hi = proto_unpack8(proto_rd64(s + w), w);
    }
}
static inline uint64_t proto_prefix8(uint64_t r) {
    r = proto_badd(r, r << 8);
    r = proto_badd(r, r << 16);
    r = proto_badd(r, r << 32);
    return r;
}
static inline uint64_t proto_line8(uint64_t u, uint64_t pv, unsigned w) {
    if (w <= 5u) {
        uint64_t b = (uint64_t)1 << (w - 1u);
        return proto_badd(u * P_ONE, proto_bsub8(pv * P_ONE, b * 0x0807060504030201ull));
    }
    return proto_badd(proto_prefix8(proto_unbias64(u, w)), pv * P_ONE);
}
static inline int proto_enc_block(uint8_t *dst, const uint8_t *cur, const uint8_t *up, unsigned prev, int allow_up) {
    uint64_t a = proto_rd64(cur), b = proto_rd64(cur + 8), d0, d1, pred;
    uint64_t e0 = 0, e1 = 0, u0, u1;
    unsigned w, use_up = 0;
    pred = (a << 8) | prev; d0 = proto_bsub8(a, pred);
    pred = (b << 8) | (a >> 56); d1 = proto_bsub8(b, pred);
    if ((d0 | d1) == 0) { dst[0] = 0; return 1; }
    w = proto_width_d(d0, d1);
    if (allow_up) {
        e0 = proto_bsub8(a, proto_rd64(up)); e1 = proto_bsub8(b, proto_rd64(up + 8));
        if ((e0 | e1) == 0) { dst[0] = 0x40; return 1; }
        { unsigned wu = proto_width_d(e0, e1); if (wu < w) { w = wu; d0 = e0; d1 = e1; use_up = 1; } }
    }
    u0 = proto_bias64(d0, w); u1 = proto_bias64(d1, w);
    dst[0] = (uint8_t)((use_up ? 0x40u : 0u) | w);
    proto_put16(dst + 1, u0, u1, w);
    return 1 + (int)(2u * w);
}
static inline int proto_dec_block(const uint8_t *src, size_t avail, uint8_t *cur, const uint8_t *up, unsigned prev, int allow_up) {
    uint64_t u0, u1, a, b;
    unsigned tag, w, upflag;
    if (avail < 1u) return 0;
    tag = src[0];
    if ((tag & 0xB0u) != 0u) return 0;
    upflag = (tag >> 6) & 1u; w = tag & 15u;
    if (w > 8u || (upflag && !allow_up)) return 0;
    if (w == 0u) {
        uint64_t fill = upflag ? proto_rd64(up) : prev * P_ONE;
        uint64_t fill2 = upflag ? proto_rd64(up + 8) : fill;
        proto_wr64(cur, fill); proto_wr64(cur + 8, fill2);
        return 1;
    }
    if (avail < 1u + 2u * w) return 0;
    proto_get16(src + 1, w, &u0, &u1);
    if (upflag) {
        a = proto_badd(proto_unbias64(u0, w), proto_rd64(up));
        b = proto_badd(proto_unbias64(u1, w), proto_rd64(up + 8));
    } else {
        a = proto_line8(u0, prev, w);
        b = proto_line8(u1, a >> 56, w);
    }
    proto_wr64(cur, a); proto_wr64(cur + 8, b);
    return 1 + (int)(2u * w);
}
static inline int proto_encode(const uint8_t *pix, uint32_t w, uint32_t h, uint8_t **out, size_t *out_size) {
    uint64_t raw;
    size_t cap, pos = 12;
    uint8_t *buf;
    uint32_t y, x;
    if (!pix || !out || !out_size || !w || !h || w > 65536u || h > 65536u) return PROTO_ERR_ARG;
    raw = (uint64_t)w * h;
    if (raw > 0xFFFFFFFFull || raw > (uint64_t)(size_t)-1) return PROTO_ERR_ARG;
    cap = ((size_t)w * h / 16u + (size_t)h + 2u) * 17u + 64u;
    buf = (uint8_t *)malloc(cap);
    if (!buf) return PROTO_ERR_MEM;
    memcpy(buf, "P16P", 4); proto_wr32(buf + 4, w); proto_wr32(buf + 8, h);
    for (y = 0; y < h; y++) {
        const uint8_t *row = pix + (size_t)y * w;
        const uint8_t *up = y ? row - w : 0;
        for (x = 0; x < w; x += 16u) {
            uint32_t n = w - x < 16u ? w - x : 16u;
            unsigned prev = x ? row[x - 1u] : 0u;
            if (n == 16u) {
                pos += (size_t)proto_enc_block(buf + pos, row + x, up ? up + x : 0, prev, y != 0u);
            } else {
                uint8_t tc[16], tu[16];
                uint32_t i;
                for (i = 0; i < n; i++) { tc[i] = row[x + i]; if (up) tu[i] = up[x + i]; }
                for (; i < 16u; i++) { tc[i] = tc[n - 1u]; if (up) tu[i] = tu[n - 1u]; }
                pos += (size_t)proto_enc_block(buf + pos, tc, up ? tu : 0, prev, y != 0u);
            }
        }
    }
    *out = buf; *out_size = pos;
    return PROTO_OK;
}
static inline int proto_decode(const uint8_t *s, size_t n, uint32_t *ow, uint32_t *oh, uint8_t **out, size_t *out_size) {
    uint32_t w, h, y, x;
    uint64_t raw;
    size_t body, pos = 0;
    uint8_t *pad, *pix;
    if (!s || !out || !out_size || n < 12u) return PROTO_ERR_STREAM;
    if (memcmp(s, "P16P", 4) != 0) return PROTO_ERR_STREAM;
    w = proto_rd32(s + 4); h = proto_rd32(s + 8);
    if (!w || !h || w > 65536u || h > 65536u) return PROTO_ERR_STREAM;
    raw = (uint64_t)w * h; body = n - 12u;
    if (raw > 0xFFFFFFFFull || raw > (uint64_t)(size_t)-1 || body > (size_t)-1 - 16u) return PROTO_ERR_STREAM;
    pad = (uint8_t *)malloc(body + 16u);
    if (!pad) return PROTO_ERR_MEM;
    memcpy(pad, s + 12, body); memset(pad + body, 0, 16u);
    pix = (uint8_t *)malloc((size_t)raw ? (size_t)raw : 1u);
    if (!pix) { free(pad); return PROTO_ERR_MEM; }
    for (y = 0; y < h; y++) {
        uint8_t *row = pix + (size_t)y * w;
        const uint8_t *up = y ? row - w : 0;
        for (x = 0; x < w; x += 16u) {
            uint32_t nb = w - x < 16u ? w - x : 16u;
            unsigned prev = x ? row[x - 1u] : 0u;
            int used;
            if (nb == 16u) {
                used = proto_dec_block(pad + pos, body - pos, row + x, up ? up + x : 0, prev, y != 0u);
            } else {
                uint8_t tc[16], tu[16];
                uint32_t i;
                if (up) { memset(tu, 0, sizeof tu); memcpy(tu, up + x, nb); }
                used = proto_dec_block(pad + pos, body - pos, tc, up ? tu : 0, prev, y != 0u);
                if (used) for (i = 0; i < nb; i++) row[x + i] = tc[i];
            }
            if (!used) { free(pad); free(pix); return PROTO_ERR_STREAM; }
            pos += (size_t)used;
        }
    }
    free(pad);
    if (pos != body) { free(pix); return PROTO_ERR_STREAM; }
    if (ow) *ow = w;
    if (oh) *oh = h;
    *out = pix; *out_size = (size_t)raw;
    return PROTO_OK;
}
#endif
