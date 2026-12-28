/* Independent round14 error-order / negative probe against c99ref14 header. */
#define QOI_NEXT_IMPLEMENTATION
#include "qoi_next.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int checks = 0, fails = 0;
#define CK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %d: %s\n", __LINE__, #c); } } while (0)
static uint32_t crc32x(const uint8_t *p, size_t n) {
    uint32_t c = 0xFFFFFFFFu;
    while (n--) { c ^= *p++; for (int k = 0; k < 8; k++) c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1); }
    return c ^ 0xFFFFFFFFu;
}
static int allzero(const void *p, size_t n) { const uint8_t *b = (const uint8_t *)p; for (size_t i = 0; i < n; i++) if (b[i]) return 0; return 1; }
static int allA5(const void *p, size_t n) { const uint8_t *b = (const uint8_t *)p; for (size_t i = 0; i < n; i++) if (b[i] != 0xA5) return 0; return 1; }
static void expect(const char *tag, const uint8_t *s, size_t n, int want) {
    qoi_next_desc d; void *out = (void *)1; memset(&d, 0xA5, sizeof d);
    int r = qoi_next_decode(s, n, &d, QOI_NEXT_KEEP, &out);
    int ok = r == want && out == 0 && allzero(&d, sizeof d);
    if (!ok) printf("expect fail %s r=%d want=%d out=%p dzero=%d\n", tag, r, want, out, (int)allzero(&d, sizeof d));
    CK(ok);
}
static void expectfmt(const char *tag, const uint8_t *s, size_t n, uint32_t fmt, int want) {
    qoi_next_desc d; void *out = (void *)1; memset(&d, 0xA5, sizeof d);
    int r = qoi_next_decode(s, n, &d, fmt, &out);
    int ok = r == want && out == 0 && allzero(&d, sizeof d);
    if (!ok) printf("expectfmt fail %s r=%d want=%d out=%p dzero=%d\n", tag, r, want, out, (int)allzero(&d, sizeof d));
    CK(ok);
}
static int parse_ret(const uint8_t *s, size_t n) { qoi_next_header h; memset(&h, 0xCC, sizeof h); return qoi_next_parse_header(s, n, &h); }
static size_t hex2bin(uint8_t *out, const char *h) { size_t n = strlen(h) / 2; for (size_t i = 0; i < n; i++) { unsigned v; sscanf(h + 2 * i, "%2x", &v); out[i] = (uint8_t)v; } return n; }
static void putu32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }
int main(void) {
    uint8_t b[256], ex[32];
    qoi_next_desc d; void *o;
    /* NULL argument semantics: ERR_ARG and no writes to d / out_pixels */
    memset(&d, 0xA5, sizeof d); o = (void *)1;
    CK(qoi_next_decode(0, 7, &d, QOI_NEXT_KEEP, &o) == QOI_NEXT_ERR_ARG);
    CK(o == (void *)1); CK(allA5(&d, sizeof d));
    memset(&d, 0xA5, sizeof d); o = (void *)1;
    CK(qoi_next_decode((const uint8_t *)"QNC2\0\1\1", 7, 0, QOI_NEXT_KEEP, &o) == QOI_NEXT_ERR_ARG);
    CK(o == (void *)1);
    memset(&d, 0xA5, sizeof d);
    CK(qoi_next_decode((const uint8_t *)"QNC2\0\1\1", 7, &d, QOI_NEXT_KEEP, 0) == QOI_NEXT_ERR_ARG);
    CK(allA5(&d, sizeof d));
    /* len<4 -> TRUNCATED regardless of bytes */
    for (size_t n = 0; n < 4; n++) { memset(b, 'X', sizeof b); expect("len<4", b, n, QOI_NEXT_ERR_TRUNCATED); }
    memcpy(b, "QNC2", 4); expect("len4 magic", b, 4, QOI_NEXT_ERR_TRUNCATED);
    memcpy(b, "QNC1", 4); expect("len4 legacy", b, 4, QOI_NEXT_ERR_LEGACY);
    memcpy(b, "XXXX", 4); expect("len4 badmagic", b, 4, QOI_NEXT_ERR_MAGIC);
    memcpy(b, "QNC1\0", 5); expect("len5 legacy", b, 5, QOI_NEXT_ERR_LEGACY);
    memcpy(b, "QNC3\0", 5); expect("len5 badmagic", b, 5, QOI_NEXT_ERR_MAGIC);
    memcpy(b, "QNC2\4", 5); expect("len5 badflags", b, 5, QOI_NEXT_ERR_FLAGS);
    memcpy(b, "QNC2\0", 5); expect("len5 goodflags nodims", b, 5, QOI_NEXT_ERR_TRUNCATED);
    memcpy(b, "QNC2\x41", 5); expect("len5 newflag nodims", b, 5, QOI_NEXT_ERR_TRUNCATED);
    /* flags checked before ULEB garbage */
    { uint8_t s[9] = {'Q','N','C','2',0x04,0x80,0x00,0x01,0x00}; expect("flags before uleb", s, sizeof s, QOI_NEXT_ERR_FLAGS); }
    /* ULEB vectors */
    { static const struct { uint8_t s[16]; size_t n; int want; } t[] = {
        {{'Q','N','C','2',0}, 5, QOI_NEXT_ERR_TRUNCATED},
        {{'Q','N','C','2',0,0x80}, 6, QOI_NEXT_ERR_TRUNCATED},
        {{'Q','N','C','2',0,0x80,0x00,0x01}, 8, QOI_NEXT_ERR_GRAMMAR},
        {{'Q','N','C','2',0,0x00,0x01}, 7, QOI_NEXT_ERR_DIMENSIONS},
        {{'Q','N','C','2',0,0x01,0x00}, 7, QOI_NEXT_ERR_DIMENSIONS},
        {{'Q','N','C','2',0,0x81,0x80,0x04,0x01}, 9, QOI_NEXT_ERR_LIMIT},
        {{'Q','N','C','2',0,0x80,0x80,0x80,0x01}, 9, QOI_NEXT_ERR_LIMIT},
        {{'Q','N','C','2',0,0x80,0x80,0x04,0x01}, 9, QOI_NEXT_OK},
        {{'Q','N','C','2',0x24,0x80,0x80,0x04,0x80,0x80,0x04}, 12, QOI_NEXT_ERR_LIMIT},
        {{'Q','N','C','2',0x81,0x80,0x80,0x04,0x80,0x80,0x04}, 12, QOI_NEXT_ERR_LIMIT},
    };
      for (size_t i = 0; i < sizeof t / sizeof t[0]; i++) { int r = parse_ret(t[i].s, t[i].n); if (r != t[i].want) printf("uleb %zu got %d want %d\n", i, r, t[i].want); CK(r == t[i].want); } }
    /* accepted flags: header-only / zero-payload / wrong format / truncated payload */
    { static const uint8_t fl[8] = {0x00,0x01,0x15,0x24,0x41,0x55,0x81,0x95};
      for (int i = 0; i < 8; i++) {
          uint8_t h[12] = {'Q','N','C','2',fl[i],1,1,0,0,0,0,0};
          expect("header-only", h, 7, QOI_NEXT_ERR_TRUNCATED);
          expect("header+3 crc bytes", h, 10, QOI_NEXT_ERR_TRUNCATED);
          expect("zero payload", h, 11, QOI_NEXT_ERR_LIMIT);
          { uint32_t wrong = fl[i] == 0x00 ? 1u : 0u; expectfmt("out_format wrong header-only", h, 7, wrong, QOI_NEXT_ERR_ARG); }
          expectfmt("out_format wrong full", h, 11, fl[i] == 0x00 ? 1u : 0u, QOI_NEXT_ERR_ARG);
          h[7] = 0x00; expect("one zero payload byte", h, 12, QOI_NEXT_ERR_TRUNCATED);
      } }
    /* valid stream precedence */
    { size_t n = hex2bin(ex, "514e433200080101009f2b0b5e");
      qoi_next_desc dd; void *out = 0; memset(&dd, 0, sizeof dd);
      CK(qoi_next_decode(ex, n, &dd, QOI_NEXT_KEEP, &out) == QOI_NEXT_OK && out != 0);
      if (out) { CK(dd.width == 8 && dd.height == 1 && dd.format == 0 && dd.flags == 0 && allzero(out, 24)); free(out); }
      for (int k = 0; k < 4; k++) { uint8_t s[32]; memcpy(s, ex, n); s[n - 4 + (size_t)k] ^= 1u; expect("crc flip", s, n, QOI_NEXT_ERR_CRC); }
      { uint8_t s[32]; memcpy(s, ex, n); s[7 + 1] |= 0x80u; expect("padding+badcrc -> padding", s, n, QOI_NEXT_ERR_PADDING); }
      { uint8_t s[32]; memcpy(s, ex, n); s[7 + 1] |= 0x04u; expect("padding first unused bit -> padding", s, n, QOI_NEXT_ERR_PADDING); }
      { uint8_t s[32]; memcpy(s, ex, n); s[n] = 0; expect("trailing+badcrc -> trailing", s, n + 1, QOI_NEXT_ERR_TRAILING); }
      { uint8_t s[32]; memcpy(s, ex, n); s[n] = 0; putu32(s + n - 3, crc32x(s, n)); expect("trailing goodcrc -> trailing", s, n + 1, QOI_NEXT_ERR_TRAILING); }
      { uint8_t s[32]; memcpy(s, ex, n - 1); expect("payload trunc -> truncated", s, n - 1, QOI_NEXT_ERR_TRUNCATED); }
      { uint8_t s[32]; memcpy(s, ex, n); s[4] = 0x04; expect("flag mutated invalid -> flags", s, n, QOI_NEXT_ERR_FLAGS); }
      expectfmt("valid stream wrong fmt", ex, n, 2, QOI_NEXT_ERR_ARG);
    }
    printf("checks=%d fails=%d\n", checks, fails);
    return fails ? 1 : 0;
}
