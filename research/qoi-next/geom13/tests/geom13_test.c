/* geom13 geometry-extension prototype tests (not a formal profile). */
#define QOI_NEXT_IMPLEMENTATION
#include "../proto/qoi_next.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *NAME[8] = {"RGB24", "RGBA32", "I420", "YUVA420P", "I422", "YUVA422P", "I444", "YUVA444P"};
static const uint8_t E_FLAGS[8] = {0x00, 0x24, 0x01, 0x15, 0x41, 0x55, 0x81, 0x95};
static const uint8_t E_SX[8] = {1, 1, 2, 2, 2, 2, 1, 1};
static const uint8_t E_SY[8] = {1, 1, 2, 2, 1, 1, 1, 1};
static const uint8_t E_ALPHA[8] = {0, 1, 0, 1, 0, 1, 0, 1};
static const uint8_t E_ROW[8] = {0, 0, 0, 1, 0, 1, 0, 1};

typedef struct { uint32_t w, h, pw[4], ph[4]; int np; uint8_t flags, sx, sy, alpha, rowrun; size_t raw; } Geo;

static int checks, fails;

static void ck(int cond, const char *what, unsigned fmt, uint32_t w, uint32_t h, int pat) {
    checks++;
    if (!cond) {
        fails++;
        if (fails <= 50) printf("FAIL fmt=%u(%s) w=%u h=%u pat=%d: %s\n", fmt, fmt < 8u ? NAME[fmt] : "?", w, h, pat, what);
    }
}

static uint8_t h8(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
    return (uint8_t)x;
}

static int build_geo(unsigned fmt, uint32_t w, uint32_t h, Geo *g) {
    if (fmt >= 8u || w == 0 || h == 0) return 0;
    memset(g, 0, sizeof *g);
    g->w = w; g->h = h; g->flags = E_FLAGS[fmt]; g->sx = E_SX[fmt]; g->sy = E_SY[fmt];
    g->alpha = E_ALPHA[fmt]; g->rowrun = E_ROW[fmt];
    if (fmt < 2u) {
        g->np = 1; g->pw[0] = w; g->ph[0] = h;
        g->raw = (size_t)w * h * (fmt == 1u ? 4u : 3u);
        return 1;
    }
    {
        uint32_t cw = (w + g->sx - 1u) / g->sx, ch = (h + g->sy - 1u) / g->sy;
        g->np = g->alpha ? 4 : 3;
        g->pw[0] = w; g->ph[0] = h; g->pw[1] = cw; g->ph[1] = ch; g->pw[2] = cw; g->ph[2] = ch;
        g->pw[3] = w; g->ph[3] = h;
        g->raw = (size_t)w * h + 2u * (size_t)cw * ch + (g->alpha ? (size_t)w * h : 0u);
    }
    return 1;
}

static uint8_t sample_val(int pat, uint32_t x, uint32_t y, unsigned c, uint32_t seed, uint32_t pw) {
    (void)pw;
    switch (pat) {
        case 0: return 0;
        case 1: return (uint8_t)(0x31u + c * 17u + seed);
        case 2: return (uint8_t)(x * 7u + y * 13u + c * 29u + seed);
        case 3: return h8(seed + x * 0x85ebca6bu + y * 0x9e3779b9u + c * 0x27d4eb2du);
        case 4: {
            uint32_t yy = y >= 2u ? (y & 1u) : y;
            return h8(0x400u + c * 0x100u + yy * 0x9e3779b9u + x * 0x85ebca6bu + seed);
        }
        default: return ((x + y * 3u + c * 5u + (seed & 15u)) % 11u == 0u)
                    ? h8(seed + x * 31u + y * 17u + c * 7u) : 0;
    }
}

static void fill_raw(unsigned fmt, const Geo *g, int pat, uint32_t seed, uint8_t *buf) {
    if (fmt < 2u) {
        unsigned ch = fmt == 1u ? 4u : 3u;
        for (uint32_t y = 0; y < g->h; y++)
            for (uint32_t x = 0; x < g->w; x++)
                for (unsigned c = 0; c < ch; c++)
                    buf[((size_t)y * g->w + x) * ch + c] = sample_val(pat, x, y, c, seed, g->w);
        return;
    }
    {
        size_t off = 0;
        for (int p = 0; p < g->np; p++) {
            for (uint32_t y = 0; y < g->ph[p]; y++)
                for (uint32_t x = 0; x < g->pw[p]; x++)
                    buf[off + (size_t)y * g->pw[p] + x] = sample_val(pat, x, y, (unsigned)p, seed + (uint32_t)p * 0x9e3779b9u, g->pw[p]);
            off += (size_t)g->pw[p] * g->ph[p];
        }
    }
}

static void roundtrip(unsigned fmt, uint32_t w, uint32_t h, int pat) {
    Geo g;
    uint8_t *raw, *st = NULL, *dec = NULL;
    size_t sz = 0;
    qoi_next_desc d, dd;
    qoi_next_header hd;
    int r;
    if (!build_geo(fmt, w, h, &g)) return;
    raw = (uint8_t *)malloc(g.raw ? g.raw : 1u);
    if (!raw) { printf("OOM raw\n"); exit(2); }
    fill_raw(fmt, &g, pat, 0x1234u + (uint32_t)pat, raw);
    memset(&d, 0, sizeof d);
    d.width = w; d.height = h; d.format = fmt; d.flags = g.rowrun ? QOI_NEXT_ROW_RUN : 0u;
    r = qoi_next_encode(raw, &d, &st, &sz);
    ck(r == QOI_NEXT_OK && st && sz >= 11u, "encode OK", fmt, w, h, pat);
    if (r != QOI_NEXT_OK || !st) { free(raw); return; }
    ck(st[4] == g.flags, "layoutflags byte", fmt, w, h, pat);
    memset(&hd, 0, sizeof hd);
    r = qoi_next_parse_header(st, sz, &hd);
    ck(r == QOI_NEXT_OK && hd.width == w && hd.height == h && hd.format == fmt && hd.header_size >= 7u,
       "parse_header fields", fmt, w, h, pat);
    ck(hd.flags == (g.rowrun ? QOI_NEXT_ROW_RUN : 0u), "parse_header flags", fmt, w, h, pat);
    memset(&dd, 0, sizeof dd);
    r = qoi_next_decode(st, sz, &dd, QOI_NEXT_KEEP, (void **)&dec);
    ck(r == QOI_NEXT_OK && dec, "decode OK", fmt, w, h, pat);
    if (r == QOI_NEXT_OK && dec) {
        ck(dd.width == w && dd.height == h && dd.format == fmt && dd.colorspace == 0, "decode desc", fmt, w, h, pat);
        ck(dd.flags == d.flags, "decode flags", fmt, w, h, pat);
        ck(memcmp(dec, raw, g.raw) == 0, "roundtrip bytes", fmt, w, h, pat);
        free(dec);
    }
    free(st);
    free(raw);
}

static void test_roundtrips(void) {
    static const uint32_t dims[][2] = {
        {1, 1}, {1, 2}, {2, 1}, {2, 2}, {1, 7}, {7, 1}, {2, 7}, {7, 2}, {3, 3},
        {4, 1}, {5, 7}, {7, 5}, {8, 8}, {15, 17}, {16, 16}, {16, 1}, {17, 5},
        {31, 3}, {32, 2}, {33, 3}, {65, 2}, {127, 3}, {129, 1}, {257, 1}, {1024, 1}, {65536, 1}
    };
    unsigned fi;
    size_t di;
    for (fi = 0; fi < 8u; fi++) {
        for (di = 0; di < sizeof dims / sizeof dims[0]; di++) {
            uint32_t w = dims[di][0], h = dims[di][1];
            int pat, maxpat = (w >= 1024u) ? 4 : 5;
            for (pat = 0; pat <= maxpat; pat++) {
                if (w >= 1024u && (pat == 0 || pat == 1) && di != sizeof dims / sizeof dims[0] - 1u) continue;
                roundtrip(fi, w, h, pat);
            }
        }
    }
}

static void test_flags_and_limits(void) {
    static const uint8_t accepted[8] = {0x00, 0x01, 0x15, 0x24, 0x41, 0x55, 0x81, 0x95};
    uint8_t hdr[11];
    unsigned f;
    checks++;
    for (f = 0; f < 256u; f++) {
        int want = 0, k;
        qoi_next_header hd;
        int r;
        for (k = 0; k < 8; k++) if (accepted[k] == (uint8_t)f) want = 1;
        memcpy(hdr, "QNC2", 4); hdr[4] = (uint8_t)f; hdr[5] = 1; hdr[6] = 1;
        r = qoi_next_parse_header(hdr, 7, &hd);
        checks++;
        if (want) {
            if (!(r == QOI_NEXT_OK && hd.format < 8u)) { fails++; printf("FAIL flag 0x%02X should be accepted (r=%d)\n", f, r); }
            else if (hd.flags != ((hd.format == 3u || hd.format == 5u || hd.format == 7u) ? QOI_NEXT_ROW_RUN : 0u)) {
                fails++; printf("FAIL flag 0x%02X desc.flags=%u\n", f, hd.flags);
            }
        } else if (r != QOI_NEXT_ERR_FLAGS) {
            fails++; printf("FAIL flag 0x%02X should be ERR_FLAGS (r=%d)\n", f, r);
        }
    }
    /* 65536 x 65536 raw exceeds 0xFFFFFFFF for every profile. */
    {
        uint8_t dummy[16] = {0};
        for (f = 0; f < 8u; f++) {
            qoi_next_desc d;
            uint8_t *st = NULL;
            size_t sz = 0;
            int r;
            memset(&d, 0, sizeof d);
            d.width = 65536; d.height = 65536; d.format = f; d.flags = E_ROW[f] ? 1u : 0u;
            r = qoi_next_encode(dummy, &d, &st, &sz);
            ck(r == QOI_NEXT_ERR_LIMIT, "encode max raw limit", f, 65536, 65536, -1);
            free(st);
            memcpy(hdr, "QNC2", 4); hdr[4] = E_FLAGS[f];
            hdr[5] = 0x80; hdr[6] = 0x80; hdr[7] = 0x04;
            hdr[8] = 0x80; hdr[9] = 0x80; hdr[10] = 0x04;
            { qoi_next_header hd; r = qoi_next_parse_header(hdr, 11, &hd); }
            ck(r == QOI_NEXT_ERR_LIMIT, "parse max raw limit", f, 65536, 65536, -1);
        }
    }
    /* Width 65537 is rejected by ULEB limit. */
    memcpy(hdr, "QNC2", 4); hdr[4] = 0x41; hdr[5] = 0x81; hdr[6] = 0x80; hdr[7] = 0x04; hdr[8] = 1;
    {
        qoi_next_header hd; int r = qoi_next_parse_header(hdr, 9, &hd);
        ck(r == QOI_NEXT_ERR_LIMIT, "width 65537 limit", 4, 65537, 1, -1);
    }
    /* Encode flags validation and unknown format. */
    {
        uint8_t raw[8 * 8 * 4] = {0};
        static const uint32_t bad[] = {0, 1, 2, 3, 0xFF, 0xFFFFFFFFu};
        for (f = 0; f < 8u; f++) {
            unsigned bi;
            for (bi = 0; bi < sizeof bad / sizeof bad[0]; bi++) {
                qoi_next_desc d;
                uint8_t *st = NULL; size_t sz = 0; int r;
                memset(&d, 0, sizeof d);
                d.width = 8; d.height = 8; d.format = f; d.flags = bad[bi];
                r = qoi_next_encode(raw, &d, &st, &sz);
                if (bad[bi] == (E_ROW[f] ? 1u : 0u)) ck(r == QOI_NEXT_OK && st, "encode allowed flags", f, 8, 8, -1);
                else ck(r == QOI_NEXT_ERR_FLAGS, "encode illegal flags", f, 8, 8, -1);
                free(st);
            }
        }
        for (f = 8u; f < 16u; f++) {
            qoi_next_desc d;
            uint8_t *st = NULL; size_t sz = 0; int r;
            memset(&d, 0, sizeof d);
            d.width = 8; d.height = 8; d.format = f;
            r = qoi_next_encode(raw, &d, &st, &sz);
            ck(r == QOI_NEXT_ERR_FLAGS, "encode unknown format", f, 8, 8, -1);
            free(st);
        }
    }
    /* New streams: every truncation must fail, trailing byte/CRC flip rejected, out_format mismatch rejected. */
    for (f = 4u; f < 8u; f++) {
        Geo g;
        uint8_t *raw, *st = NULL, *tmp, *dec = NULL;
        size_t sz = 0, cut;
        int r;
        qoi_next_desc d, dd;
        if (!build_geo(f, 7, 5, &g)) { fails++; continue; }
        raw = (uint8_t *)malloc(g.raw); fill_raw(f, &g, 3, 0x77u, raw);
        memset(&d, 0, sizeof d);
        d.width = 7; d.height = 5; d.format = f; d.flags = g.rowrun ? 1u : 0u;
        r = qoi_next_encode(raw, &d, &st, &sz);
        ck(r == QOI_NEXT_OK && st && sz > 16u, "neg encode", f, 7, 5, 3);
        if (r == QOI_NEXT_OK && st) {
            for (cut = 0; cut <= sz - 2u; cut++) {
                memset(&dd, 0, sizeof dd); dec = NULL;
                r = qoi_next_decode(st, cut, &dd, QOI_NEXT_KEEP, (void **)&dec);
                ck(r != QOI_NEXT_OK && dec == NULL, "truncated rejected", f, 7, 5, 3);
                free(dec);
            }
            tmp = (uint8_t *)malloc(sz + 1u);
            memcpy(tmp, st, sz); tmp[sz] = 0;
            memset(&dd, 0, sizeof dd); dec = NULL;
            r = qoi_next_decode(tmp, sz + 1u, &dd, QOI_NEXT_KEEP, (void **)&dec);
            ck(r == QOI_NEXT_ERR_TRAILING && dec == NULL, "trailing rejected", f, 7, 5, 3);
            free(dec); free(tmp);
            tmp = (uint8_t *)malloc(sz);
            memcpy(tmp, st, sz); tmp[sz - 1u] ^= 1u;
            memset(&dd, 0, sizeof dd); dec = NULL;
            r = qoi_next_decode(tmp, sz, &dd, QOI_NEXT_KEEP, (void **)&dec);
            ck(r == QOI_NEXT_ERR_CRC && dec == NULL, "CRC flip rejected", f, 7, 5, 3);
            free(dec); free(tmp);
            memset(&dd, 0, sizeof dd); dec = NULL;
            r = qoi_next_decode(st, sz, &dd, f == 4u ? 5u : 4u, (void **)&dec);
            ck(r == QOI_NEXT_ERR_ARG && dec == NULL, "out_format mismatch", f, 7, 5, 3);
            free(dec);
            memset(&dd, 0, sizeof dd); dec = NULL;
            r = qoi_next_decode(st, sz, &dd, f, (void **)&dec);
            ck(r == QOI_NEXT_OK && dec && memcmp(dec, raw, g.raw) == 0, "decode native format", f, 7, 5, 3);
            free(dec);
        }
        free(st); free(raw);
    }
}

int main(void) {
    test_roundtrips();
    test_flags_and_limits();
    printf("SUMMARY checks=%d failures=%d\n", checks, fails);
    return fails ? 1 : 0;
}
