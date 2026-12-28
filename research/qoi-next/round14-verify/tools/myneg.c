/* Independent round14 negative/edge test suite against the candidate header. */
#define QOI_NEXT_IMPLEMENTATION
#include "qoi_next.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int checks = 0, fails = 0;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %d: %s\n", __LINE__, #c); } } while (0)

static uint32_t crc32x(const uint8_t *p, size_t n) {
    uint32_t c = 0xFFFFFFFFu;
    while (n--) { c ^= *p++; for (int k = 0; k < 8; k++) c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1); }
    return c ^ 0xFFFFFFFFu;
}
static unsigned long long raw_len(int f, unsigned long long w, unsigned long long h) {
    unsigned long long sx = (f == 2 || f == 3 || f == 4 || f == 5) ? 2ull : 1ull;
    unsigned long long sy = (f == 2 || f == 3) ? 2ull : 1ull;
    unsigned long long cw = (w + sx - 1ull) / sx, ch = (h + sy - 1ull) / sy;
    int alpha = (f == 1 || f == 3 || f == 5 || f == 7);
    if (f == 0) return w * h * 3ull;
    if (f == 1) return w * h * 4ull;
    return w * h + 2ull * cw * ch + (alpha ? w * h : 0ull);
}
typedef struct { uint8_t b[200000]; size_t n; } Bits;
static void putbit(Bits *s, unsigned v) { if (s->n < sizeof s->b) s->b[s->n++] = (uint8_t)(v & 1u); }
static void putv(Bits *s, uint32_t v, int n) { for (int i = 0; i < n; i++) putbit(s, v >> i); }
static void putsb(Bits *s, const char *t) { while (*t) putbit(s, (unsigned)(*t++ == '1')); }
static size_t putleb(uint8_t *p, uint32_t v) {
    size_t n = 0;
    do { uint8_t b = (uint8_t)(v & 127u); v >>= 7; if (v) b |= 128u; p[n++] = b; } while (v);
    return n;
}
static size_t wrap_bits(uint8_t *out, unsigned flags, unsigned w, unsigned h, const Bits *s, int pad_corrupt) {
    size_t pos = 0;
    out[pos++] = 'Q'; out[pos++] = 'N'; out[pos++] = 'C'; out[pos++] = '2'; out[pos++] = (uint8_t)flags;
    pos += putleb(out + pos, w); pos += putleb(out + pos, h);
    size_t L = pos, P = (s->n + 7) / 8;
    memset(out + L, 0, P);
    for (size_t i = 0; i < s->n; i++) if (s->b[i]) out[L + (i >> 3)] |= (uint8_t)(1u << (i & 7));
    if (pad_corrupt && (s->n & 7)) out[L + P - 1] |= (uint8_t)(1u << (s->n & 7));
    uint32_t c = crc32x(out, L + P);
    out[L + P] = (uint8_t)c; out[L + P + 1] = (uint8_t)(c >> 8); out[L + P + 2] = (uint8_t)(c >> 16); out[L + P + 3] = (uint8_t)(c >> 24);
    return L + P + 4;
}
static int allzero(const void *p, size_t n) { const uint8_t *b = (const uint8_t *)p; for (size_t i = 0; i < n; i++) if (b[i]) return 0; return 1; }
static void expect_err(const uint8_t *s, size_t n, int want, const char *tag) {
    qoi_next_desc d; void *out = (void *)1;
    memset(&d, 0xA5, sizeof d);
    int r = qoi_next_decode(s, n, &d, QOI_NEXT_KEEP, &out);
    int ok = (r == want) && (out == 0) && allzero(&d, sizeof d);
    if (!ok) printf("expect_err fail %s got=%d want=%d out=%p dzero=%d\n", tag, r, want, out, (int)allzero(&d, sizeof d));
    CHECK(ok);
}
static void expect_nonok(const uint8_t *s, size_t n, const char *tag) {
    qoi_next_desc d; void *out = (void *)1; memset(&d, 0xA5, sizeof d);
    int r = qoi_next_decode(s, n, &d, QOI_NEXT_KEEP, &out);
    int ok = (r != QOI_NEXT_OK) && (out == 0) && allzero(&d, sizeof d);
    if (!ok) printf("expect_nonok fail %s r=%d out=%p dzero=%d\n", tag, r, out, (int)allzero(&d, sizeof d));
    CHECK(ok);
}
static void expect_ok(const uint8_t *s, size_t n, unsigned fmt, unsigned w, unsigned h, const uint8_t *raw, const char *tag) {
    qoi_next_desc d; void *out = 0; memset(&d, 0, sizeof d);
    int r = qoi_next_decode(s, n, &d, QOI_NEXT_KEEP, &out);
    unsigned wantflags = (fmt == 3u || fmt == 5u || fmt == 7u) ? 1u : 0u;
    int ok = r == QOI_NEXT_OK && out && d.width == w && d.height == h && d.format == fmt && d.flags == wantflags && d.colorspace == 0;
    if (ok && raw) ok = memcmp(out, raw, (size_t)raw_len((int)fmt, w, h)) == 0;
    if (!ok) printf("expect_ok fail %s r=%d w=%u h=%u fmt=%u flags=%u\n", tag, r, d.width, d.height, d.format, d.flags);
    CHECK(ok); free(out);
}
static void fill_raw(uint8_t *raw, int fmt, unsigned w, unsigned h, int mode, unsigned seed) {
    size_t n = (size_t)raw_len(fmt, w, h);
    if (mode == 0) { uint32_t x = seed ? seed : 1u; for (size_t i = 0; i < n; i++) { x ^= x << 13; x ^= x >> 17; x ^= x << 5; raw[i] = (uint8_t)x; } }
    else if (mode == 1) memset(raw, 0, n);
    else if (mode == 2) memset(raw, 0xAB, n);
    else if (mode == 3) { for (size_t i = 0; i < n; i++) raw[i] = (uint8_t)(i & 255u); }
    else if (mode == 4) {
        /* Make later rows duplicate earlier rows where the layout has whole planes. */
        memset(raw, 0x5A, n);
        if (fmt <= 1) { size_t row = (size_t)w * (fmt == 1 ? 4u : 3u); if (h >= 2) memcpy(raw + row, raw, row); }
        else {
            unsigned sx = (fmt == 2 || fmt == 3 || fmt == 4 || fmt == 5) ? 2u : 1u, sy = (fmt == 2 || fmt == 3) ? 2u : 1u;
            unsigned cw = (w + sx - 1u) / sx, ch = (h + sy - 1u) / sy;
            size_t off = 0;
            for (int pl = 0; pl < ((fmt == 3 || fmt == 5 || fmt == 7) ? 4 : 3); pl++) {
                unsigned pw = pl == 3 ? w : (pl == 0 ? w : cw), ph = pl == 3 ? h : (pl == 0 ? h : ch);
                if (ph >= 2) memcpy(raw + off + pw, raw + off, pw);
                for (unsigned y = 2; y < ph; y++) memcpy(raw + off + (size_t)y * pw, raw + off, pw);
                off += (size_t)pw * ph;
            }
        }
    }
}

int main(void) {
    uint8_t buf[300000]; uint8_t raw[200000]; uint8_t out[300000];
    static const uint8_t okflags[8] = {0x00, 0x01, 0x15, 0x24, 0x41, 0x55, 0x81, 0x95};
    static const unsigned fmt4[8] = {0, 2, 3, 1, 4, 5, 6, 7};
    static const unsigned fl4[8] = {0, 0, 1, 0, 0, 1, 0, 1};
    /* flags 256 */
    for (unsigned f = 0; f < 256u; f++) {
        uint8_t h[7] = {'Q','N','C','2',(uint8_t)f,1,1}; qoi_next_header hd; memset(&hd, 0xCC, sizeof hd);
        int r = qoi_next_parse_header(h, 7, &hd);
        int k = -1; for (int j = 0; j < 8; j++) if (okflags[j] == f) k = j;
        if (k >= 0) {
            int ok = r == QOI_NEXT_OK && hd.format == fmt4[k] && hd.flags == fl4[k] && hd.header_size == 7 && hd.width == 1 && hd.height == 1;
            if (!ok) printf("flags400 fail %02X r=%d fmt=%u flags=%u\n", f, r, hd.format, hd.flags);
            CHECK(ok);
        } else {
            int ok = r == QOI_NEXT_ERR_FLAGS;
            if (!ok) printf("flags reject fail %02X r=%d\n", f, r);
            CHECK(ok);
        }
    }
    /* legacy / magic / null / short */
    { static const char *m[7] = {"QNC1","QNRG","QNRY","QNY8","QNY9","QNA9","QNXT"};
      for (int i = 0; i < 7; i++) { uint8_t h[7]; memcpy(h, m[i], 4); h[4] = 0; h[5] = 1; h[6] = 1; qoi_next_header hd; CHECK(qoi_next_parse_header(h, 7, &hd) == QOI_NEXT_ERR_LEGACY); } }
    { qoi_next_header hd; uint8_t h[7] = {'Q','N','C','3',0,1,1}; CHECK(qoi_next_parse_header(h, 7, &hd) == QOI_NEXT_ERR_MAGIC); }
    { qoi_next_header hd; uint8_t h[7] = {'Q','N','C','2',0,1,1};
      for (size_t n = 0; n < 4; n++) CHECK(qoi_next_parse_header(h, n, &hd) == QOI_NEXT_ERR_TRUNCATED);
      CHECK(qoi_next_parse_header(h, 4, &hd) == QOI_NEXT_ERR_TRUNCATED);
      CHECK(qoi_next_parse_header(h, 5, &hd) == QOI_NEXT_ERR_TRUNCATED);
      CHECK(qoi_next_parse_header(0, 7, &hd) == QOI_NEXT_ERR_ARG);
      CHECK(qoi_next_parse_header(h, 7, 0) == QOI_NEXT_ERR_ARG);
      qoi_next_header hd2; CHECK(qoi_next_parse_header(h, 7, &hd2) == QOI_NEXT_OK && hd2.header_size == 7 && hd2.format == 0);
    }
    /* ULEB vectors and raw limits */
    { struct { uint8_t b[16]; size_t n; int want; unsigned w; unsigned h; } t[] = {
        {{'Q','N','C','2',0},5,QOI_NEXT_ERR_TRUNCATED,0,0},
        {{'Q','N','C','2',0,0x01,0x01},7,QOI_NEXT_OK,1,1},
        {{'Q','N','C','2',0,0x80,0x01,0x01},8,QOI_NEXT_OK,128,1},
        {{'Q','N','C','2',0,0x80,0x02,0x01},8,QOI_NEXT_OK,256,1},
        {{'Q','N','C','2',0,0x80,0x80,0x04,0x01},9,QOI_NEXT_OK,65536,1},
        {{'Q','N','C','2',0,0x80,0x00,0x01},8,QOI_NEXT_ERR_GRAMMAR,0,0},
        {{'Q','N','C','2',0,0x00,0x01},7,QOI_NEXT_ERR_DIMENSIONS,0,0},
        {{'Q','N','C','2',0,0x81,0x80,0x04,0x01},9,QOI_NEXT_ERR_LIMIT,0,0},
        {{'Q','N','C','2',0,0x80,0x80,0x80,0x01},9,QOI_NEXT_ERR_LIMIT,0,0},
        {{'Q','N','C','2',0,0xFF,0xFF,0x7F,0x01},9,QOI_NEXT_ERR_LIMIT,0,0},
        {{'Q','N','C','2',0,0x01},6,QOI_NEXT_ERR_TRUNCATED,0,0},
        {{'Q','N','C','2',0,0x80,0x80,0x04,0x80,0x80,0x04},12,QOI_NEXT_ERR_LIMIT,0,0},
    };
      for (size_t i = 0; i < sizeof t / sizeof t[0]; i++) {
          qoi_next_header hd; memset(&hd, 0xCC, sizeof hd); int r = qoi_next_parse_header(t[i].b, t[i].n, &hd);
          int ok = r == t[i].want; if (ok && r == QOI_NEXT_OK) ok = hd.width == t[i].w && hd.height == t[i].h;
          if (!ok) printf("uleb fail %zu r=%d want=%d w=%u h=%u\n", i, r, t[i].want, hd.width, hd.height);
          CHECK(ok);
      }
    }
    /* encode args */
    { qoi_next_desc d; uint8_t *os = 0; size_t on = 0;
      memset(&d, 0, sizeof d); d.width = 8; d.height = 8; d.format = 0;
      CHECK(qoi_next_encode(0, &d, &os, &on) == QOI_NEXT_ERR_ARG);
      CHECK(qoi_next_encode(buf, 0, &os, &on) == QOI_NEXT_ERR_ARG);
      CHECK(qoi_next_encode(buf, &d, 0, &on) == QOI_NEXT_ERR_ARG);
      CHECK(qoi_next_encode(buf, &d, &os, 0) == QOI_NEXT_ERR_ARG);
      d.width = 0; CHECK(qoi_next_encode(buf, &d, &os, &on) == QOI_NEXT_ERR_DIMENSIONS); d.width = 8;
      d.height = 0; CHECK(qoi_next_encode(buf, &d, &os, &on) == QOI_NEXT_ERR_DIMENSIONS); d.height = 8;
      d.width = 65537; CHECK(qoi_next_encode(buf, &d, &os, &on) == QOI_NEXT_ERR_LIMIT); d.width = 8;
      d.height = 65537; CHECK(qoi_next_encode(buf, &d, &os, &on) == QOI_NEXT_ERR_LIMIT); d.height = 8;
      for (unsigned f = 0; f < 8; f++) {
          d.format = f; d.flags = 0;
          int r = qoi_next_encode(buf, &d, &os, &on);
          int want = (f == 3 || f == 5 || f == 7) ? QOI_NEXT_ERR_FLAGS : QOI_NEXT_OK;
          if (r == QOI_NEXT_OK) free(os);
          CHECK(r == want);
          d.flags = 1; r = qoi_next_encode(buf, &d, &os, &on);
          want = (f == 3 || f == 5 || f == 7) ? QOI_NEXT_OK : QOI_NEXT_ERR_FLAGS;
          if (r == QOI_NEXT_OK) free(os);
          CHECK(r == want);
          d.flags = 2; CHECK(qoi_next_encode(buf, &d, &os, &on) == QOI_NEXT_ERR_FLAGS);
      }
      d.format = 8; d.flags = 0; CHECK(qoi_next_encode(buf, &d, &os, &on) == QOI_NEXT_ERR_FLAGS);
      d.format = 15; CHECK(qoi_next_encode(buf, &d, &os, &on) == QOI_NEXT_ERR_FLAGS);
      for (unsigned f = 0; f < 8; f++) { d.format = f; d.flags = (f == 3 || f == 5 || f == 7) ? 1u : 0u; d.width = 65536; d.height = 65536;
          CHECK(qoi_next_encode(buf, &d, &os, &on) == QOI_NEXT_ERR_LIMIT); }
    }
    /* synthetic roundtrips all 8 formats, odd sizes, patterns */
    { static const unsigned sizes[][2] = {{1,1},{2,3},{3,1},{7,5},{8,1},{9,2},{15,3},{16,1},{17,4},{24,3},{31,2},{32,5},{33,3}};
      for (unsigned fmt = 0; fmt < 8; fmt++) {
          for (size_t si = 0; si < sizeof sizes / sizeof sizes[0]; si++) {
              unsigned w = sizes[si][0], h = sizes[si][1];
              size_t rn = (size_t)raw_len((int)fmt, w, h);
              for (int mode = 0; mode < 5; mode++) {
                  fill_raw(raw, (int)fmt, w, h, mode, (unsigned)(fmt * 100 + si * 7 + mode));
                  qoi_next_desc d; uint8_t *s = 0; size_t sn = 0;
                  memset(&d, 0, sizeof d); d.width = w; d.height = h; d.format = fmt; d.flags = (fmt == 3 || fmt == 5 || fmt == 7) ? 1u : 0u;
                  int r = qoi_next_encode(raw, &d, &s, &sn);
                  if (r != QOI_NEXT_OK) { printf("rt encode fail fmt=%u %ux%u mode=%d r=%d\n", fmt, w, h, mode, r); CHECK(0); continue; }
                  qoi_next_header hd; int pr = qoi_next_parse_header(s, sn, &hd);
                  int hok = pr == QOI_NEXT_OK && hd.width == w && hd.height == h && hd.format == fmt && hd.flags == d.flags;
                  if (!hok) { printf("header fail fmt=%u %ux%u mode=%d pr=%d flags=%u\n", fmt, w, h, mode, pr, hd.flags); CHECK(0); } else CHECK(1);
                  size_t L = hd.header_size, P = sn - L - 4;
                  uint32_t crc = crc32x(s, sn - 4);
                  uint32_t got = (uint32_t)s[sn-4] | ((uint32_t)s[sn-3] << 8) | ((uint32_t)s[sn-2] << 16) | ((uint32_t)s[sn-1] << 24);
                  if (crc != got) { CHECK(0); printf("crc fail\n"); } else CHECK(1);
                  CHECK(P > 0 && L >= 7 && L <= 11 && sn == L + P + 4);
                  expect_ok(s, sn, fmt, w, h, raw, "synthetic");
                  qoi_next_desc dd; void *o2 = 0; memset(&dd, 0, sizeof dd);
                  r = qoi_next_decode(s, sn, &dd, fmt, &o2);
                  int ok2 = r == QOI_NEXT_OK && o2 && memcmp(o2, raw, rn) == 0;
                  if (!ok2) printf("native fmt decode fail fmt=%u %ux%u\n", fmt, w, h);
                  CHECK(ok2); free(o2);
                  { qoi_next_desc de; void *oe = (void *)1; memset(&de, 0x11, sizeof de); unsigned wrong = (fmt == 0) ? 1u : 0u;
                    int re = qoi_next_decode(s, sn, &de, wrong, &oe);
                    CHECK(re == QOI_NEXT_ERR_ARG && oe == 0 && allzero(&de, sizeof de)); }
                  free(s);
              }
          }
      }
    }
    /* example streams: clean decode, CRC flips, padding corruption, trailing insertion, all prefixes */
    { struct { const char *name; const char *hex; int bits; } ex[] = {
        {"RGB24_RUN1", "514e433200080101009f2b0b5e", 10},
        {"I420_16x1_zero", "514e433201100100001e4cddef", 12},
        {"RGBA_COPY_UP_1group", "514e4332240802011c4d400d7c", 13},
        {"YUVA420P_16x1_gap8_CONST", "514e4332151001fe8bfc183fc0010e10ac0984e9", 69},
        {"I422_8x1_zero", "514e43324108010000276b8322", 12},
        {"YUVA422P_8x1_zero", "514e4332550801031ce0000708aba2a0d8", 44},
        {"I444_8x1_zero", "514e43328108010000fc8396cb", 12},
        {"YUVA444P_8x1_zero", "514e4332950801031ce0000708e3a16760", 44},
    };
      for (size_t e = 0; e < sizeof ex / sizeof ex[0]; e++) {
          size_t n = strlen(ex[e].hex) / 2;
          for (size_t i = 0; i < n; i++) { unsigned v; sscanf(ex[e].hex + 2 * i, "%2x", &v); buf[i] = (uint8_t)v; }
          qoi_next_header hd; CHECK(qoi_next_parse_header(buf, n, &hd) == QOI_NEXT_OK);
          size_t L = hd.header_size, P = n - L - 4;
          CHECK((size_t)((ex[e].bits + 7) / 8) == P);
          expect_ok(buf, n, hd.format, hd.width, hd.height, 0, ex[e].name);
          for (int k = 0; k < 4; k++) {
              memcpy(out, buf, n); out[n - 4 + (size_t)k] ^= 1u;
              expect_err(out, n, QOI_NEXT_ERR_CRC, ex[e].name);
          }
          memcpy(out, buf, n);
          out[L + P - 1] |= (uint8_t)(1u << (ex[e].bits & 7));
          { uint32_t c = crc32x(out, L + P); out[L+P] = (uint8_t)c; out[L+P+1] = (uint8_t)(c>>8); out[L+P+2] = (uint8_t)(c>>16); out[L+P+3] = (uint8_t)(c>>24); }
          expect_err(out, n, QOI_NEXT_ERR_PADDING, ex[e].name);
          memset(out, 0, sizeof out); memcpy(out, buf, n - 4); out[n - 4] = 0;
          { size_t nn = n + 1; uint32_t c = crc32x(out, nn - 4); out[nn-4] = (uint8_t)c; out[nn-3] = (uint8_t)(c>>8); out[nn-2] = (uint8_t)(c>>16); out[nn-1] = (uint8_t)(c>>24);
            expect_err(out, nn, QOI_NEXT_ERR_TRAILING, ex[e].name); }
          for (size_t cut = 0; cut < n; cut++) expect_nonok(buf, cut, ex[e].name);
          /* trailing extra byte without recomputing CRC must be non-OK */
          memcpy(out, buf, n); out[n] = 0; expect_nonok(out, n + 1, ex[e].name);
      }
    }
    /* crafted RGBA COPY at y=0 */
    { Bits s; memset(&s, 0, sizeof s); putsb(&s, "111");
      size_t n = wrap_bits(buf, 0x24, 8, 1, &s, 0); expect_err(buf, n, QOI_NEXT_ERR_PREFIX, "rgba copy y0"); }
    { Bits s; memset(&s, 0, sizeof s); putsb(&s, "111");
      size_t n = wrap_bits(buf, 0x00, 8, 1, &s, 0); expect_err(buf, n, QOI_NEXT_ERR_PREFIX, "rgb copy y0"); }
    /* crafted RGB MASK with INDEX(EMPTY) and REF17 */
    { Bits s; memset(&s, 0, sizeof s); putsb(&s, "110"); putv(&s, 1, 8); putv(&s, 0x00, 8);
      size_t n = wrap_bits(buf, 0x00, 8, 1, &s, 0); expect_err(buf, n, QOI_NEXT_ERR_GRAMMAR, "rgb index empty"); }
    { Bits s; memset(&s, 0, sizeof s); putsb(&s, "110"); putv(&s, 1, 8); putv(&s, 0xC0, 8);
      size_t n = wrap_bits(buf, 0x00, 8, 1, &s, 0); expect_err(buf, n, QOI_NEXT_ERR_GRAMMAR, "rgb ref17 illegal"); }
    /* crafted RGBA invalid INDEX2 and invalid 0xF0 code */
    { Bits s; memset(&s, 0, sizeof s); putbit(&s, 0); putv(&s, 0xE0, 8); putv(&s, 1, 4);
      size_t n = wrap_bits(buf, 0x24, 1, 1, &s, 0); expect_err(buf, n, QOI_NEXT_ERR_GRAMMAR, "index2 unwritten"); }
    { Bits s; memset(&s, 0, sizeof s); putbit(&s, 0); putv(&s, 0xF0, 8);
      size_t n = wrap_bits(buf, 0x24, 1, 1, &s, 0); expect_err(buf, n, QOI_NEXT_ERR_GRAMMAR, "rgba 0xF0"); }
    { Bits s; memset(&s, 0, sizeof s); putbit(&s, 0); putv(&s, 0xE0, 8); putv(&s, 1, 4);
      size_t n = wrap_bits(buf, 0x24, 1, 1, &s, 0); expect_err(buf, n, QOI_NEXT_ERR_GRAMMAR, "rgba index2 bucket mismatch"); }
    /* crafted RGBA INDEX0 legal on 1x1 tail */
    { Bits s; memset(&s, 0, sizeof s); putbit(&s, 0); putv(&s, 0x00, 8);
      size_t n = wrap_bits(buf, 0x24, 1, 1, &s, 0); memset(raw, 0xCC, 4); raw[0]=raw[1]=raw[2]=raw[3]=0;
      expect_ok(buf, n, 1, 1, 1, raw, "rgba index0"); }
    /* width 12288 (row_bytes=49152) COPY accepted; 12289 (49156) COPY rejected */
    { Bits s; memset(&s, 0, sizeof s);
      for (int t = 0; t < 6; t++) putv(&s, 1u | (255u << 2), 10);
      size_t first_bits = s.n;
      putsb(&s, "111");
      for (int t = 0; t < 5; t++) putv(&s, 1u | (255u << 2), 10);
      putv(&s, 1u | (254u << 2), 10);
      size_t n = wrap_bits(buf, 0x24, 12288, 2, &s, 0);
      size_t rn = (size_t)raw_len(1, 12288, 2); uint8_t *rr = (uint8_t *)malloc(rn);
      for (size_t i = 0; i < rn; i += 4) { rr[i] = 0; rr[i+1] = 0; rr[i+2] = 0; rr[i+3] = 0xFF; }
      if (first_bits != 60) printf("unexpected first row bits %zu\n", first_bits);
      CHECK(first_bits == 60);
      expect_ok(buf, n, 1, 12288, 2, rr, "rgba copy rowbytes49152"); free(rr);
    }
    { Bits s; memset(&s, 0, sizeof s);
      for (int t = 0; t < 6; t++) putv(&s, 1u | (255u << 2), 10);
      putbit(&s, 1); /* tail pixel 8160? actually W%8==1 same=1 */
      size_t first_bits = s.n; putsb(&s, "111");
      size_t n = wrap_bits(buf, 0x24, 12289, 2, &s, 0);
      CHECK(first_bits == 61);
      expect_err(buf, n, QOI_NEXT_ERR_PREFIX, "rgba copy rowbytes49156");
    }
    /* flags7 I420 first-row UP, inner15 GRAMMAR, tag14 u<4 */
    { Bits s; memset(&s, 0, sizeof s); putv(&s, 15, 4); putbit(&s, 1); putv(&s, 0, 4);
      size_t n = wrap_bits(buf, 0x01, 1, 1, &s, 0); expect_err(buf, n, QOI_NEXT_ERR_PREFIX, "i420 first-row UP"); }
    { Bits s; memset(&s, 0, sizeof s); putv(&s, 15, 4); putbit(&s, 1); putv(&s, 15, 4);
      size_t n = wrap_bits(buf, 0x01, 1, 1, &s, 0); expect_err(buf, n, QOI_NEXT_ERR_GRAMMAR, "i420 inner15"); }
    { Bits s; memset(&s, 0, sizeof s); putv(&s, 14, 4); putv(&s, 0, 4); putv(&s, 3, 8);
      size_t n = wrap_bits(buf, 0x01, 1, 1, &s, 0); expect_err(buf, n, QOI_NEXT_ERR_GRAMMAR, "i420 tag14 u3"); }
    /* GH Rice structural errors: q>255 and u>255 -> BITS */
    { Bits s; memset(&s, 0, sizeof s); putv(&s, 13, 4); for (int i = 0; i < 256; i++) putbit(&s, 0);
      size_t n = wrap_bits(buf, 0x01, 1, 1, &s, 0); expect_err(buf, n, QOI_NEXT_ERR_BITS, "i420 rice q256"); }
    { Bits s; memset(&s, 0, sizeof s); putv(&s, 13, 4); for (int i = 0; i < 8; i++) putbit(&s, 0); putbit(&s, 1); putv(&s, 0, 5);
      size_t n = wrap_bits(buf, 0x01, 1, 1, &s, 0); expect_err(buf, n, QOI_NEXT_ERR_BITS, "i420 rice u256"); }
    /* YUVA first-row gap8: pred=1 PREFIX, legal pred=0 LEFT all-zero, u==0 GRAMMAR, overrun RUN, gamma k>16 RUN */
    { Bits s; memset(&s, 0, sizeof s); putbit(&s, 0); putv(&s, 15, 4); putbit(&s, 1); putv(&s, 15, 4); putbit(&s, 1);
      size_t n = wrap_bits(buf, 0x15, 1, 1, &s, 0); expect_err(buf, n, QOI_NEXT_ERR_PREFIX, "yuva gap8 pred1 y0"); }
    { Bits s; memset(&s, 0, sizeof s);
      for (int pl = 0; pl < 4; pl++) { putbit(&s, 0); putv(&s, 15, 4); putbit(&s, 1); putv(&s, 15, 4); putbit(&s, 0); putsb(&s, "010"); }
      size_t n = wrap_bits(buf, 0x15, 1, 1, &s, 0); memset(raw, 0, 4); expect_ok(buf, n, 3, 1, 1, raw, "yuva legal gap8 y0"); }
    { Bits s; memset(&s, 0, sizeof s); putbit(&s, 0); putv(&s, 15, 4); putbit(&s, 1); putv(&s, 15, 4); putbit(&s, 0); putsb(&s, "1"); putv(&s, 0, 8);
      size_t n = wrap_bits(buf, 0x15, 1, 1, &s, 0); expect_err(buf, n, QOI_NEXT_ERR_GRAMMAR, "yuva gap8 u0"); }
    { Bits s; memset(&s, 0, sizeof s); putbit(&s, 0); putv(&s, 15, 4); putbit(&s, 1); putv(&s, 15, 4); putbit(&s, 0); putsb(&s, "011");
      size_t n = wrap_bits(buf, 0x15, 1, 1, &s, 0); expect_err(buf, n, QOI_NEXT_ERR_RUN, "yuva gap8 overrun"); }
    { Bits s; memset(&s, 0, sizeof s); putbit(&s, 0); putv(&s, 15, 4); putbit(&s, 1); putv(&s, 15, 4); putbit(&s, 0);
      for (int i = 0; i < 17; i++) putbit(&s, 0);
      size_t n = wrap_bits(buf, 0x15, 1, 1, &s, 0); expect_err(buf, n, QOI_NEXT_ERR_RUN, "yuva gamma k17"); }
    /* YUVA422P/YUVA444P first-row legal gap8 analog (different geometry) */
    { Bits s; memset(&s, 0, sizeof s);
      for (int pl = 0; pl < 4; pl++) { putbit(&s, 0); putv(&s, 15, 4); putbit(&s, 1); putv(&s, 15, 4); putbit(&s, 0); putsb(&s, "010"); }
      size_t n = wrap_bits(buf, 0x95, 1, 1, &s, 0); memset(raw, 0, 4); expect_ok(buf, n, 7, 1, 1, raw, "yuva444 legal gap8 y0"); }
    /* encoder-specific checks: COPY_UP 1/2/3, RUN 4, 256 flush + remainder COPY, compare spec examples */
    { static const unsigned ws[4] = {8, 16, 24, 32};
      static const char *hexs[4] = {"514e4332240802011c4d400d7c", "514e433224100205fc4118c62d", "514e433224180209fc07957ffa74", "514e43322420020d3400ebece57f"};
      for (int t = 0; t < 4; t++) {
          unsigned w = ws[t]; size_t rn = (size_t)raw_len(1, w, 2);
          for (size_t i = 0; i < rn; i += 4) { raw[i] = 0; raw[i+1] = 0; raw[i+2] = 0; raw[i+3] = 0xFF; }
          qoi_next_desc d; uint8_t *st = 0; size_t sn = 0; memset(&d, 0, sizeof d); d.width = w; d.height = 2; d.format = 1;
          int r = qoi_next_encode(raw, &d, &st, &sn);
          size_t en = strlen(hexs[t]) / 2;
          int eq = r == QOI_NEXT_OK && sn == en;
          for (size_t i = 0; eq && i < sn; i++) { unsigned v; sscanf(hexs[t] + 2 * i, "%2x", &v); if (st[i] != v) eq = 0; }
          if (!eq) printf("copy-up example mismatch W=%u sn=%zu r=%d\n", w, sn, r);
          CHECK(eq); free(st);
      }
    }
    { static const unsigned ws[2] = {2056, 2064};
      for (int t = 0; t < 2; t++) {
          unsigned w = ws[t]; size_t rn = (size_t)raw_len(1, w, 2);
          for (size_t i = 0; i < rn; i += 4) { raw[i] = 0; raw[i+1] = 0; raw[i+2] = 0; raw[i+3] = 0xFF; }
          qoi_next_desc d; uint8_t *st = 0; size_t sn = 0; memset(&d, 0, sizeof d); d.width = w; d.height = 2; d.format = 1;
          int r = qoi_next_encode(raw, &d, &st, &sn);
          int ok = r == QOI_NEXT_OK; if (ok) expect_ok(st, sn, 1, w, 2, raw, "256 group flush"); else CHECK(0);
          if (ok) { char path[512]; snprintf(path, sizeof path, "bin/qoi-next-research/build-verify14/flush_%u.qnc2", w); FILE *f = fopen(path, "wb"); if (f) { fwrite(st, 1, sn, f); fclose(f); } }
          free(st);
      }
    }
    printf("checks=%d fails=%d\n", checks, fails);
    return fails ? 1 : 0;
}
