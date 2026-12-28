/* Independent allocation-failure probe for round14 verification (linker wrapped malloc/realloc). */
#define QOI_NEXT_IMPLEMENTATION
#include "qoi_next.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static volatile int fail_at = -1;
static volatile int m_calls = 0, r_calls = 0;
void *__real_malloc(size_t n);
void *__real_realloc(void *p, size_t n);
void *__wrap_malloc(size_t n) { int c = m_calls++; if (fail_at >= 0 && c == fail_at) return 0; return __real_malloc(n); }
void *__wrap_realloc(void *p, size_t n) { int c = r_calls++; if (fail_at >= 0 && c == fail_at) return 0; return __real_realloc(p, n); }
static int allzero(const void *p, size_t n) { const uint8_t *b = (const uint8_t *)p; for (size_t i = 0; i < n; i++) if (b[i]) return 0; return 1; }
int main(void) {
    int checks = 0, fails = 0;
    static uint8_t raw[64 * 64 * 4];
    for (size_t i = 0; i < sizeof raw; i++) raw[i] = (uint8_t)((i * 37u + (i >> 3) * 11u) & 255u);
    qoi_next_desc d; memset(&d, 0, sizeof d); d.width = 64; d.height = 64; d.format = 1; d.flags = 0;
    uint8_t *stream = 0; size_t sn = 0;
    fail_at = -1; m_calls = 0; r_calls = 0;
    int r = qoi_next_encode(raw, &d, &stream, &sn);
    int reallocs = r_calls;
    checks++; if (r != QOI_NEXT_OK || !stream) { fails++; printf("base encode failed %d\n", r); }
    if (!stream) return 1;
    printf("base reallocs=%d stream_bytes=%zu mallocs=%d\n", reallocs, sn, m_calls);
    checks++; if (reallocs < 2) { fails++; printf("expected multiple reallocs\n"); }
    for (int i = 0; i < reallocs; i++) {
        uint8_t *os = (uint8_t *)1; size_t on = 12345; int rr;
        fail_at = i; r_calls = 0; m_calls = 0;
        rr = qoi_next_encode(raw, &d, &os, &on);
        checks++; if (rr != QOI_NEXT_ERR_CAPACITY) { fails++; printf("encode fail_at=%d r=%d\n", i, rr); }
        if (rr == QOI_NEXT_OK) free(os);
    }
    fail_at = -1; r_calls = 0;
    {{ int rr; uint8_t *os = 0; size_t on = 0; rr = qoi_next_encode(raw, &d, &os, &on); checks++; if (rr != QOI_NEXT_OK) { fails++; printf("encode nofail r=%d\n", rr); } free(os); }}
    for (int i = 0; i < 1; i++) {
        qoi_next_desc dd; void *out = (void *)1; int md;
        memset(&dd, 0xA5, sizeof dd); fail_at = i; m_calls = 0; r_calls = 0;
        md = qoi_next_decode(stream, sn, &dd, QOI_NEXT_KEEP, &out);
        checks++; if (md != QOI_NEXT_ERR_CAPACITY || out != 0 || !allzero(&dd, sizeof dd)) {
            fails++; printf("decode fail_at=%d r=%d out=%p dzero=%d\n", i, md, out, (int)allzero(&dd, sizeof dd)); }
    }
    fail_at = -1; m_calls = 0;
    { qoi_next_desc dd; void *out = 0; memset(&dd, 0, sizeof dd); int md = qoi_next_decode(stream, sn, &dd, QOI_NEXT_KEEP, &out);
      checks++; if (md != QOI_NEXT_OK || !out || memcmp(out, raw, sizeof raw) != 0) { fails++; printf("decode nofail r=%d\n", md); }
      if (out) { free(out); } }
    printf("checks=%d fails=%d\n", checks, fails);
    free(stream);
    return fails ? 1 : 0;
}
