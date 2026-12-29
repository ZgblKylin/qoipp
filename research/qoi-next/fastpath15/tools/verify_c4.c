/* Exhaustive/random check: C4 low-width rule (m<4) vs reference qn_plan. */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
static unsigned width_val(unsigned m) { return m == 0 ? 0 : m < 4 ? 2 : m < 8 ? 3 : m < 16 ? 4 : m < 32 ? 5 : m < 64 ? 6 : m < 128 ? 7 : 8; }
typedef struct { int tag, bits; } Plan;
static Plan plan_ref(const uint8_t *u, int n) {
    unsigned m = 0; int sums[6] = {0,0,0,0,0,0}, best, tag, c14 = 0;
    for (int i = 0; i < n; i++) { unsigned v = u[i]; m |= v; for (int k = 0; k < 6; k++) sums[k] += (int)(v >> k); c14 += v < 4 ? (int)v + 1 : 12; }
    { unsigned wv = width_val(m); best = n * (int)wv; tag = wv == 0 ? 0 : (int)wv - 1; }
    for (int k = 0; k < 6; k++) { int c = n * (1 + k) + sums[k]; if (c < best) { best = c; tag = 8 + k; } }
    if (c14 < best) { best = c14; tag = 14; }
    Plan p; p.tag = tag; p.bits = 4 + best; return p;
}
static Plan plan_c4(const uint8_t *u, int n, int *hit) {
    unsigned m = 0, s = 0;
    for (int i = 0; i < n; i++) { m |= u[i]; s += u[i]; }
    Plan p; *hit = 0; p.tag = -1; p.bits = -1;
    if (m >= 4u) return p;
    *hit = 1;
    if (m == 0u) { p.tag = 0; p.bits = 4; }
    else if ((int)s < n) { p.tag = 8; p.bits = 4 + n + (int)s; }
    else { p.tag = 1; p.bits = 4 + 2 * n; }
    return p;
}
static uint64_t rng = 0x9E3779B97F4A7C15ull;
static uint32_t rnd(void) { rng ^= rng << 7; rng ^= rng >> 9; return (uint32_t)rng; }
int main(void) {
    uint64_t tested = 0, hits = 0, bad = 0;
    for (int n = 1; n <= 10; n++) {
        uint64_t total = 1; for (int i = 0; i < n; i++) total *= 4;
        for (uint64_t code = 0; code < total; code++) {
            uint8_t u[16]; uint64_t c = code; for (int i = 0; i < n; i++) { u[i] = (uint8_t)(c & 3u); c >>= 2; }
            int hit; Plan r = plan_ref(u, n), q = plan_c4(u, n, &hit);
            tested++; if (hit) { hits++; if (r.tag != q.tag || r.bits != q.bits) { bad++; if (bad < 5) printf("BAD n=%d code=%llu ref=%d/%d rule=%d/%d\n", n, (unsigned long long)code, r.tag, r.bits, q.tag, q.bits); } }
        }
    }
    for (int it = 0; it < 4000000; it++) {
        int n = 11 + (int)(rnd() % 6); uint8_t u[16];
        int mode = (int)(rnd() % 4);
        for (int i = 0; i < n; i++) {
            unsigned v = rnd() & 3u;
            if (mode == 1 && i > 1) v = 0;
            else if (mode == 2) v = (unsigned)(rnd() & 1u);
            else if (mode == 3) v = (i == (int)(rnd() % (unsigned)n)) ? (unsigned)(1 + rnd() % 3) : 0;
            u[i] = (uint8_t)v;
        }
        int hit; Plan r = plan_ref(u, n), q = plan_c4(u, n, &hit);
        tested++; if (hit) { hits++; if (r.tag != q.tag || r.bits != q.bits) bad++; }
    }
    printf("tested=%llu hits=%llu mismatches=%llu\n", (unsigned long long)tested, (unsigned long long)hits, (unsigned long long)bad);
    return bad ? 1 : 0;
}
