/* Synthetic + negative round-trip tests for EX16 YUV (I420 + YUVA420P). */
#include "ex16_yuv.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t rng_state = 0x12345678u;
static unsigned rnd8(void) {
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 17;
    rng_state ^= rng_state << 5;
    return rng_state;
}

static void fill_plane(uint8_t *p, uint32_t pw, uint32_t ph, int plane, int pat) {
    uint32_t x, y;
    for (y = 0; y < ph; y++) {
        for (x = 0; x < pw; x++) {
            unsigned v;
            switch (pat) {
                case 0: v = 0; break;
                case 1: v = 255; break;
                case 2: v = (x + y * 3u + (unsigned)plane * 29u) & 255u; break;
                case 3: v = rnd8() & 255u; break;
                case 4: v = (x * 5u + (unsigned)plane * 41u + 7u) & 255u; break;
                case 5: v = (rnd8() & 3u) + (unsigned)plane * 7u; break;
                case 6:
                    v = (x * 7u + y * 13u + (unsigned)plane * 31u) & 255u;
                    if ((x & 15u) == (y & 7u)) v = (v + 100u) & 255u;
                    break;
                case 7:
                    if (plane == 3) {
                        unsigned q = ((x / 7u) + (y / 5u)) & 3u;
                        v = q == 0u ? 0u : (q == 1u ? 255u : ((x * 3u + y * 5u) & 255u));
                    } else {
                        v = (x * 3u + y * 5u + (unsigned)plane * 17u) & 255u;
                        if ((x & 7u) == 0u && (y & 3u) == 0u) v ^= 64u;
                    }
                    break;
                case 8: v = ((y * 17u + x * 131u + (unsigned)plane * 7u) % 23u == 0u) ? (rnd8() & 255u) : 0u; break;
                default:
                    if (plane == 3) v = 0u;
                    else { v = rnd8() & 255u; if (!v) v = 1u; }
                    break;
            }
            if (pat == 4 && y > 0) {
                /* rows repeat: same row value every row -> triggers UP zero runs */
            }
            p[(size_t)y * pw + x] = (uint8_t)v;
        }
    }
}

static int run_case(uint32_t w, uint32_t h, int fmt, int pat, int verbose) {
    size_t raw_n = ex16_yuv_raw_size(w, h, fmt);
    uint8_t *raw = (uint8_t *)malloc(raw_n);
    uint8_t *dec = 0;
    uint8_t *stream = 0;
    size_t sn = 0, dn = 0;
    uint32_t dw = 0, dh = 0;
    int dfmt = -1, r, fail = 0;
    uint32_t cw = (w + 1u) / 2u, ch = (h + 1u) / 2u;
    if (!raw) return 1;
    fill_plane(raw, w, h, 0, pat);
    fill_plane(raw + (size_t)w * h, cw, ch, 1, pat);
    fill_plane(raw + (size_t)w * h + (size_t)cw * ch, cw, ch, 2, pat);
    if (fmt == EX16_FMT_YUVA420P) fill_plane(raw + (size_t)w * h + 2u * (size_t)cw * ch, w, h, 3, pat);
    r = ex16_yuv_encode(raw, w, h, fmt, &stream, &sn);
    if (r != EX16_OK || !stream) { if (verbose) printf("encode failed %ux%u fmt=%d pat=%d r=%d\n", w, h, fmt, pat, r); fail = 1; }
    if (!fail) {
        r = ex16_yuv_decode(stream, sn, &dw, &dh, &dfmt, &dec, &dn);
        if (r != EX16_OK || dw != w || dh != h || dfmt != fmt || dn != raw_n || !dec) {
            if (verbose) printf("decode failed %ux%u fmt=%d pat=%d r=%d dn=%zu\n", w, h, fmt, pat, r, dn);
            fail = 1;
        } else if (memcmp(raw, dec, raw_n) != 0) {
            size_t i;
            for (i = 0; i < raw_n; i++) if (raw[i] != dec[i]) break;
            if (verbose) printf("mismatch %ux%u fmt=%d pat=%d at %zu (%u vs %u)\n", w, h, fmt, pat, i, raw[i], dec[i]);
            fail = 1;
        }
    }
    free(dec); free(stream); free(raw);
    return fail;
}

static int negative_case(uint32_t w, uint32_t h, int fmt, int pat) {
    size_t raw_n = ex16_yuv_raw_size(w, h, fmt);
    uint8_t *raw = (uint8_t *)malloc(raw_n);
    uint8_t *stream = 0, *bad = 0;
    size_t sn = 0;
    int fail = 0;
    uint32_t cw = (w + 1u) / 2u, ch = (h + 1u) / 2u;
    if (!raw) return 1;
    fill_plane(raw, w, h, 0, pat);
    fill_plane(raw + (size_t)w * h, cw, ch, 1, pat);
    fill_plane(raw + (size_t)w * h + (size_t)cw * ch, cw, ch, 2, pat);
    if (fmt == EX16_FMT_YUVA420P) fill_plane(raw + (size_t)w * h + 2u * (size_t)cw * ch, w, h, 3, pat);
    if (ex16_yuv_encode(raw, w, h, fmt, &stream, &sn) == EX16_OK) {
        size_t i, step = sn > 4096 ? sn / 512 : 1;
        for (i = 0; i < sn; i += step) {
            uint8_t *d = 0; size_t dn = 0; uint32_t dw, dh; int df;
            int r = ex16_yuv_decode(stream, i, &dw, &dh, &df, &d, &dn);
            if (r == EX16_OK) { printf("negative: truncated prefix %zu/%zu accepted\n", i, sn); fail = 1; free(d); break; }
        }
        if (!fail) {
            uint8_t *d = 0; size_t dn = 0; uint32_t dw, dh; int df;
            bad = (uint8_t *)malloc(sn + 1);
            memcpy(bad, stream, sn); bad[sn] = 0;
            if (ex16_yuv_decode(bad, sn + 1, &dw, &dh, &df, &d, &dn) == EX16_OK) {
                printf("negative: trailing byte accepted\n"); fail = 1; free(d);
            }
            bad[0] = 'X';
            if (ex16_yuv_decode(bad, sn, &dw, &dh, &df, &d, &dn) == EX16_OK) {
                printf("negative: bad magic accepted\n"); fail = 1; free(d);
            }
            bad[0] = 'E';
            if (sn > 13) {
                bad[4] = 7;
                if (ex16_yuv_decode(bad, sn, &dw, &dh, &df, &d, &dn) == EX16_OK) {
                    printf("negative: bad fmt accepted\n"); fail = 1; free(d);
                }
            }
            free(bad);
        }
    } else { fail = 1; }
    free(stream); free(raw);
    return fail;
}

int main(void) {
    static const uint32_t dims[][2] = {
        {1, 1}, {1, 7}, {2, 1}, {2, 2}, {3, 5}, {7, 9}, {8, 8}, {15, 17}, {16, 16}, {17, 5},
        {31, 17}, {32, 32}, {33, 19}, {48, 33}, {64, 48}, {123, 77}, {257, 129}, {4096, 2},
        {8192, 2}, {5000, 3}, {13000, 2}, {32, 640}, {120, 120}
    };
    unsigned di, pat;
    int fmt, cases = 0, fail = 0, negfail = 0;
    for (fmt = 0; fmt < 2; fmt++) {
        for (di = 0; di < sizeof(dims) / sizeof(dims[0]); di++) {
            for (pat = 0; pat < 10; pat++) {
                cases++;
                fail += run_case(dims[di][0], dims[di][1], fmt, (int)pat, 1);
            }
        }
    }
    for (fmt = 0; fmt < 2; fmt++) {
        negfail += negative_case(64, 48, fmt, 2);
        negfail += negative_case(33, 19, fmt, 3);
        negfail += negative_case(120, 120, fmt, 9);
    }
    printf("synthetic cases=%d failures=%d negative_cases=6 negative_failures=%d\n", cases, fail, negfail);
    return (fail || negfail) ? 1 : 0;
}
