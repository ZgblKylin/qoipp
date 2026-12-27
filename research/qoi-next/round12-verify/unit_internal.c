/* Direct static-function unit tests for the 798-line simplified header:
 * bit-writer against an independent bit-by-bit reference, long zero fills,
 * qn_gap measure/emit identity, gamma roundtrip/boundaries, qn_grow overflow
 * guard, table helpers. Compiled with strict C99 and optionally UBSan. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <inttypes.h>
#define QOI_NEXT_IMPLEMENTATION
#include "qoi_next.h"

typedef struct { unsigned char b[1 << 17]; size_t nbits; } RefBW;
static void ref_put(RefBW *r, uint64_t v, int n) {
    int i;
    for (i = 0; i < n; i++) {
        size_t pos = r->nbits;
        if ((pos & 7u) == 0) r->b[pos >> 3] = 0;
        if (i < 64 && ((v >> i) & 1u)) r->b[pos >> 3] |= (unsigned char)(1u << (pos & 7u));
        r->nbits++;
    }
}
static int same_bits(const QnBW *w, const RefBW *r) {
    size_t full = r->nbits >> 3, rem = r->nbits & 7u;
    if (w->n != full) return 0;
    if (full && memcmp(w->p, r->b, full) != 0) return 0;
    if (w->have != rem) return 0;
    if (rem) {
        unsigned char mask = (unsigned char)((1u << rem) - 1u);
        if (((unsigned char)w->acc & mask) != (r->b[full] & mask)) return 0;
    } else if (w->acc != 0) return 0;
    return 1;
}
static uint64_t rs = 0x9E3779B97F4A7C15ull;
static uint64_t rnd64(void) {
    rs ^= rs >> 12; rs ^= rs << 25; rs ^= rs >> 27;
    return rs * 0x2545F4914F6CDD1Dull;
}
static int fails = 0, checks = 0;
static void expect(int cond, const char *what, long long a, long long b) {
    checks++;
    if (!cond) {
        fails++;
        printf("FAIL %s got=%lld want=%lld\n", what, a, b);
    }
}
int main(void) {
    int i, it;
    /* 1. qn_grow overflow guards */
    {
        QnBW w; uint8_t dummy = 0;
        memset(&w, 0, sizeof w);
        w.p = &dummy; w.cap = (SIZE_MAX / 2u) + 2u; w.n = w.cap - 1u; w.err = 0;
        expect(qn_grow(&w, 2) == 0, "grow_guard_near_half_returns0", 0, 0);
        expect(w.err == 1, "grow_guard_sets_err", w.err, 1);
        expect(w.cap == (SIZE_MAX / 2u) + 2u, "grow_guard_cap_unchanged", (long long)w.cap, 0);
        expect(qn_grow(&w, 1) == 0, "grow_after_err_stays0", 0, 0);
    }
    {
        QnBW w; memset(&w, 0, sizeof w);
        expect(qn_grow(&w, SIZE_MAX / 2u + 3u) == 0, "grow_guard_huge_extra", 0, 0);
        expect(w.err == 1 && w.p == NULL, "grow_guard_huge_err", w.err, 1);
    }
    {
        QnBW w; memset(&w, 0, sizeof w);
        expect(qn_grow(&w, 10000) == 1 && w.p != NULL && w.cap >= 10000, "grow_normal_ok", 0, 0);
        free(w.p);
    }
    /* 2. qn_put random sequence vs bit-by-bit reference (nonzero <=40 bits, zeros up to 300) */
    {
        QnBW w; RefBW r; memset(&w, 0, sizeof w); memset(&r, 0, sizeof r);
        for (it = 0; it < 40000; it++) {
            uint64_t kind = rnd64() % 10u, v = 0; int n = 0;
            if (kind < 6u) {
                n = 1 + (int)(rnd64() % 40u);
                v = rnd64() & (((uint64_t)1 << n) - 1u);
            } else if (kind < 9u) {
                n = (rnd64() % 31u == 0u) ? 64 + (int)(rnd64() % 237u) : (int)(rnd64() % 64u);
                v = 0;
            } else {
                n = 1 + (int)(rnd64() % 40u);
                v = (rnd64() & (((uint64_t)1 << n) - 1u)) | 1u;
            }
            qn_put(&w, v, n);
            ref_put(&r, v, n);
            if (it % 79 == 0) {
                expect(same_bits(&w, &r), "put_random_prefix", it, r.nbits);
                if (!same_bits(&w, &r)) break;
            }
        }
        expect(same_bits(&w, &r), "put_random_final", (long long)w.n, (long long)r.nbits);
        free(w.p);
    }
    /* 2b. explicit bit writer boundaries at have=0..7 with 1, 7, 8, 32, 40-bit fields and 255/300 zero fills */
    for (i = 1; i <= 7; i++) {
        QnBW w; RefBW r; memset(&w, 0, sizeof w); memset(&r, 0, sizeof r);
        qn_put(&w, (uint64_t)((1u << i) - 1u), i); ref_put(&r, (uint64_t)((1u << i) - 1u), i);
        qn_put(&w, (uint64_t)0xFFFFFFFFFFull, 40); ref_put(&r, (uint64_t)0xFFFFFFFFFFull, 40);
        qn_put(&w, (uint64_t)0x123456789Aull, 40); ref_put(&r, (uint64_t)0x123456789Aull, 40);
        qn_put(&w, 0, 255); ref_put(&r, 0, 255);
        qn_put(&w, 1, 1); ref_put(&r, 1, 1);
        qn_put(&w, 0, 300); ref_put(&r, 0, 300);
        qn_put(&w, 0xFFFFFFFFFFFFFFFFull & 0x7FFFFFFF, 31); ref_put(&r, 0x7FFFFFFFull, 31);
        qn_put(&w, 0xFFFFFFFFull, 32); ref_put(&r, 0xFFFFFFFFull, 32);
        expect(same_bits(&w, &r), "put_explicit_boundary", i, (long long)r.nbits);
        free(w.p);
    }
    /* 3. qn_gap NULL-measure vs emission vs independent reference */
    {
        unsigned char u[256]; int n, k;
        for (it = 0; it < 8000; it++) {
            QnBW w; RefBW r; unsigned m1, m2; int j;
            memset(&w, 0, sizeof w); memset(&r, 0, sizeof r);
            n = (it % 50 == 0) ? 17 + (int)(rnd64() % 240u) : 1 + (int)(rnd64() % 16u);
            for (j = 0; j < n; j++) u[j] = (rnd64() % 4u == 0u) ? (unsigned char)(1u + rnd64() % 255u) : 0;
            if (it % 7 == 0 && n >= 4) { u[n/2] = 0; u[0] = 0; u[n-1] = 0; }
            m1 = qn_gap(NULL, u, n);
            m2 = qn_gap(&w, u, n);
            expect(m1 == m2, "gap_measure_emit_same_len", m1, m2);
            expect(w.n * 8u + w.have == m1, "gap_emitted_bits_equal_measure", (long long)(w.n * 8u + w.have), m1);
            /* reference encoding */
            {
                int x = 0;
                while (x < n) {
                    int st = x; uint32_t g;
                    while (x < n && u[x] == 0) x++;
                    g = (uint32_t)(x - st) + 1u;
                    {
                        int kk = qn_gamma_k(g);
                        ref_put(&r, 0, kk);
                        for (j = kk; j >= 0; j--) ref_put(&r, (g >> j) & 1u, 1);
                    }
                    if (x == n) break;
                    ref_put(&r, u[x], 8); x++;
                }
            }
            expect(same_bits(&w, &r), "gap_reference_bits", it, (long long)r.nbits);
            free(w.p);
            if (fails) break;
        }
        (void)k;
    }
    /* 4. gamma roundtrip / length / boundary k; k=17 reject */
    {
        static const uint32_t vals[] = {1,2,3,4,5,7,8,9,15,16,17,31,32,33,63,64,65,127,128,129,255,256,257,511,512,1023,1024,2047,2048,4095,4096,32767,32768,65535,65536,131071};
        size_t qi;
        for (qi = 0; qi < sizeof(vals)/sizeof(vals[0]); qi++) {
            uint32_t n = vals[qi]; int k = qn_gamma_k(n), kk = 0; uint32_t x = n;
            QnBW w; QnBR br; uint32_t got = 0; int r; unsigned char gbuf[16];
            while (x > 1u) { x >>= 1; kk++; }
            expect(k == kk, "gamma_k_floorlog2", k, kk);
            memset(&w, 0, sizeof w); memset(gbuf, 0, sizeof gbuf);
            qn_gamma_put(&w, n);
            expect((int)(w.n * 8u + w.have) == 2 * k + 1, "gamma_bitlen", (long long)(w.n * 8u + w.have), 2 * k + 1);
            if (w.n) memcpy(gbuf, w.p, w.n);
            if (w.have) gbuf[w.n] = (unsigned char)w.acc;
            {
                uint64_t nb = (uint64_t)(w.n * 8u + w.have);
                memset(&br, 0, sizeof br);
                br.d = gbuf; br.bits = (nb + 7u) / 8u * 8u; br.pos = 0; br.code = 0;
                r = qn_gamma_get(&br, &got);
                expect(r == 1 && got == n, "gamma_roundtrip", (long long)got, n);
                expect(br.pos == nb, "gamma_consumed_all", (long long)br.pos, (long long)nb);
            }
            free(w.p);
        }
        /* k=16 accepted for 65536; 17 leading zeros then 1 must be rejected with RUN */
        {
            QnBW w; QnBR br; uint32_t got = 0; int r, z; unsigned char buf[8];
            memset(&w, 0, sizeof w); memset(buf, 0, sizeof buf);
            for (z = 0; z < 17; z++) qn_put(&w, 0, 1);
            qn_put(&w, 1, 1);
            if (w.n) memcpy(buf, w.p, w.n);
            if (w.have) buf[w.n] = (unsigned char)w.acc;
            memset(&br, 0, sizeof br); br.d = buf; br.bits = ((uint64_t)(w.n * 8u + w.have) + 7u) / 8u * 8u; br.pos = 0; br.code = 0;
            r = qn_gamma_get(&br, &got);
            expect(r == 0 && br.code == QOI_NEXT_ERR_RUN, "gamma_k17_reject_run", br.code, QOI_NEXT_ERR_RUN);
            free(w.p);
        }
    }
    /* 5. format reverse mapping and width table consistency */
    {
        uint32_t f;
        for (f = 0; f < 4; f++) {
            int lf = qn_fmt_flags(f);
            expect(qn_flags_fmt((unsigned)lf) == f, "fmt_flags_inverse", (long long)f, (long long)qn_flags_fmt((unsigned)lf));
        }
        expect(qn_flags_fmt(0x04) == QOI_NEXT_KEEP, "flags_fmt_invalid04", (long long)qn_flags_fmt(0x04), (long long)QOI_NEXT_KEEP);
        expect(qn_flags_fmt(0x0D) == QOI_NEXT_KEEP, "flags_fmt_invalid0d", (long long)qn_flags_fmt(0x0D), (long long)QOI_NEXT_KEEP);
        expect(qn_flags_fmt(0x1C) == QOI_NEXT_KEEP, "flags_fmt_invalid1c", (long long)qn_flags_fmt(0x1C), (long long)QOI_NEXT_KEEP);
        expect(qn_flags_fmt(0x2C) == QOI_NEXT_KEEP, "flags_fmt_invalid2c", (long long)qn_flags_fmt(0x2C), (long long)QOI_NEXT_KEEP);
        for (i = 0; i < 8; i++) expect(qn_width_val((1u << qn_wtab[i]) - 1u) == (unsigned)qn_wtab[i], "width_val_wtab", i, 0);
        expect(qn_wtab[0] == 0 && qn_wtab[1] == 2 && qn_wtab[7] == 8, "wtab_values", qn_wtab[7], 8);
    }
    printf("unit_internal checks=%d fails=%d\n", checks, fails);
    return fails ? 1 : 0;
}
