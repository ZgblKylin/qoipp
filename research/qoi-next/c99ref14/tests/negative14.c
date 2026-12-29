/* negative14.c - negative, crafted, API and policy checks for c99ref14.
 * Built with the candidate header in the same translation unit. */
#define QOI_NEXT_IMPLEMENTATION
#include "../qoi_next.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int checks, fails;

static void ck(int cond, const char *what) {
    checks++;
    if (!cond) {
        fails++;
        if (fails <= 80) printf("FAIL %s (check %d)\n", what, checks);
    }
}

static unsigned long long raw_size(unsigned fmt, uint32_t w, uint32_t h) {
    unsigned long long sx = (fmt == 2u || fmt == 3u || fmt == 4u || fmt == 5u) ? 2ull : 1ull;
    unsigned long long sy = (fmt == 2u || fmt == 3u) ? 2ull : 1ull;
    unsigned long long cw = (w + sx - 1ull) / sx, ch = (h + sy - 1ull) / sy;
    if (fmt < 2u) return (unsigned long long)w * h * (fmt == 1u ? 4ull : 3ull);
    return (unsigned long long)w * h + 2ull * cw * ch
        + ((fmt == 3u || fmt == 5u || fmt == 7u) ? (unsigned long long)w * h : 0ull);
}

static uint8_t h8(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
    return (uint8_t)x;
}

static void fill_raw(unsigned fmt, uint32_t w, uint32_t h, int pat, uint8_t *buf) {
    size_t n = (size_t)raw_size(fmt, w, h);
    if (pat == 0) { memset(buf, 0, n); return; }
    if (pat == 1) { memset(buf, 0x5Au, n); return; }
    for (size_t i = 0; i < n; i++) buf[i] = h8((uint32_t)i * 2654435761u + (uint32_t)fmt * 97u + 1234u);
}

static void set_desc(qoi_next_desc *d, unsigned fmt, uint32_t w, uint32_t h) {
    memset(d, 0, sizeof *d);
    d->width = w; d->height = h; d->format = fmt;
    if (fmt == 3u || fmt == 5u || fmt == 7u) d->flags = QOI_NEXT_ROW_RUN;
}

static int encode_raw(unsigned fmt, uint32_t w, uint32_t h, int pat,
                      uint8_t **st, size_t *sz, uint8_t **raw_out) {
    size_t n = (size_t)raw_size(fmt, w, h);
    uint8_t *raw = (uint8_t *)malloc(n ? n : 1u);
    qoi_next_desc d;
    int r;
    if (!raw) return -1;
    fill_raw(fmt, w, h, pat, raw);
    set_desc(&d, fmt, w, h);
    r = qoi_next_encode(raw, &d, st, sz);
    if (raw_out) *raw_out = raw; else free(raw);
    return r;
}

typedef struct { uint8_t b[8192]; size_t bits; } BW;
static void bp(BW *w, uint32_t v, int n) {
    for (int i = 0; i < n; i++) {
        if (i < 32 && w->bits < sizeof w->b * 8u && ((v >> i) & 1u)) w->b[w->bits >> 3] |= (uint8_t)(1u << (w->bits & 7u));
        w->bits++;
    }
}
static void bgamma(BW *w, uint32_t n) {
    int k = 0;
    while ((1u << (k + 1)) <= n) k++;
    bp(w, 0, k);
    for (int i = k; i >= 0; i--) bp(w, (n >> i) & 1u, 1);
}
static size_t wrap_bits(uint8_t *out, unsigned flags, uint32_t w, uint32_t h, const BW *bw) {
    size_t len = 0, pb = (bw->bits + 7u) / 8u;
    out[len++] = 'Q'; out[len++] = 'N'; out[len++] = 'C'; out[len++] = '2';
    out[len++] = (uint8_t)flags;
    out[len++] = (uint8_t)(w & 127u); w >>= 7;
    if (w) { out[len - 1] = (uint8_t)(out[len - 1] | 128u); while (w) { out[len++] = (uint8_t)(w & 127u); w >>= 7; if (w) out[len - 1] = (uint8_t)(out[len - 1] | 128u); } }
    out[len++] = (uint8_t)(h & 127u); h >>= 7;
    if (h) { out[len - 1] = (uint8_t)(out[len - 1] | 128u); while (h) { out[len++] = (uint8_t)(h & 127u); h >>= 7; if (h) out[len - 1] = (uint8_t)(out[len - 1] | 128u); } }
    memcpy(out + len, bw->b, pb);
    len += pb;
    qn_wr32(out + len, qn_crc32(out, len));
    return len + 4u;
}

static int decode_expect(const uint8_t *s, size_t n, uint32_t want, uint8_t **out, size_t *outn) {
    qoi_next_desc d;
    void *p = NULL;
    int r;
    memset(&d, 0x77, sizeof d);
    r = qoi_next_decode(s, n, &d, want, &p);
    if (r != QOI_NEXT_OK) {
        ck(p == NULL, "failed decode leaves out_pixels NULL");
        ck(d.width == 0 && d.height == 0 && d.format == 0 && d.flags == 0 && d.colorspace == 0,
           "failed decode clears desc");
        if (out) *out = NULL;
        if (outn) *outn = 0;
        return r;
    }
    if (out) *out = (uint8_t *)p; else free(p);
    if (outn) *outn = (size_t)raw_size(d.format, d.width, d.height);
    return r;
}

static void group_report(const char *name, int c0, int f0) {
    printf("GROUP %-22s checks=%d failures=%d\n", name, checks - c0, fails - f0);
}

static void test_flags_headers(void) {
    int c0 = checks, f0 = fails;
    static const uint8_t acc[8] = {0x00, 0x24, 0x01, 0x15, 0x41, 0x55, 0x81, 0x95};
    static const uint8_t row[8] = {0, 0, 0, 1, 0, 1, 0, 1};
    for (unsigned f = 0; f < 256u; f++) {
        uint8_t hdr[7] = {'Q', 'N', 'C', '2', (uint8_t)f, 1, 1};
        qoi_next_header hd;
        int r;
        memset(&hd, 0, sizeof hd);
        r = qoi_next_parse_header(hdr, 7, &hd);
        int want = 0;
        for (int k = 0; k < 8; k++) if (acc[k] == (uint8_t)f) want = k + 1;
        if (want) ck(r == QOI_NEXT_OK && hd.format == (uint32_t)(want - 1) && hd.flags == row[want - 1]
                     && hd.width == 1 && hd.height == 1 && hd.header_size == 7, "accepted flags table");
        else ck(r == QOI_NEXT_ERR_FLAGS, "rejected flags table");
    }
    for (unsigned k = 0; k < 5u; k++) {
        static const uint8_t old[5] = {0x04, 0x05, 0x0D, 0x1C, 0x2C};
        uint8_t hdr[7] = {'Q', 'N', 'C', '2', old[k], 1, 1};
        qoi_next_header hd;
        ck(qoi_next_parse_header(hdr, 7, &hd) == QOI_NEXT_ERR_FLAGS, "historical flags rejected");
    }
    {
        static const uint8_t oldmagic[7][4] = {
            {'Q','N','C','1'}, {'Q','N','R','G'}, {'Q','N','R','Y'}, {'Q','N','Y','8'},
            {'Q','N','Y','9'}, {'Q','N','A','9'}, {'Q','N','X','T'}
        };
        for (unsigned k = 0; k < 7u; k++) {
            uint8_t hdr[24]; qoi_next_header hd;
            memset(hdr, 0, sizeof hdr); memcpy(hdr, oldmagic[k], 4);
            hd.width = 99; hd.height = 99; hd.format = 99; hd.flags = 99; hd.header_size = 99;
            ck(qoi_next_parse_header(hdr, sizeof hdr, &hd) == QOI_NEXT_ERR_LEGACY, "legacy magic");
        }
        {
            uint8_t hdr[7] = {'X','N','C','2',0,1,1}; qoi_next_header hd;
            ck(qoi_next_parse_header(hdr, 7, &hd) == QOI_NEXT_ERR_MAGIC, "bad magic");
            ck(qoi_next_parse_header(hdr, 3, &hd) == QOI_NEXT_ERR_TRUNCATED, "short magic");
            ck(qoi_next_parse_header(hdr, 0, &hd) == QOI_NEXT_ERR_TRUNCATED, "empty header");
            hdr[0] = 'Q'; hdr[1] = 'N'; hdr[2] = 'C'; hdr[3] = '2';
            ck(qoi_next_parse_header(hdr, 4, &hd) == QOI_NEXT_ERR_TRUNCATED, "4-byte header");
            ck(qoi_next_parse_header(hdr, 5, &hd) == QOI_NEXT_ERR_TRUNCATED, "5-byte header");
            ck(qoi_next_parse_header(NULL, 7, &hd) == QOI_NEXT_ERR_ARG, "parse NULL stream");
            ck(qoi_next_parse_header(hdr, 7, NULL) == QOI_NEXT_ERR_ARG, "parse NULL output");
        }
        {
            static const uint8_t wanted[10] = {
                QOI_NEXT_ERR_GRAMMAR, QOI_NEXT_ERR_GRAMMAR, QOI_NEXT_ERR_DIMENSIONS, QOI_NEXT_ERR_DIMENSIONS,
                QOI_NEXT_ERR_LIMIT, QOI_NEXT_ERR_LIMIT, QOI_NEXT_ERR_TRUNCATED, QOI_NEXT_ERR_LIMIT,
                QOI_NEXT_ERR_LIMIT, QOI_NEXT_ERR_LIMIT
            };
            static const uint8_t cases[10][16] = {
                {'Q','N','C','2',0x00,0x81,0x00,0x01,0,0,0,0,0,0,0,0},
                {'Q','N','C','2',0x00,0x01,0x80,0x00,0,0,0,0,0,0,0,0},
                {'Q','N','C','2',0x00,0x00,0x01,0,0,0,0,0,0,0,0,0},
                {'Q','N','C','2',0x00,0x01,0x00,0,0,0,0,0,0,0,0,0},
                {'Q','N','C','2',0x00,0x81,0x80,0x04,0x01,0,0,0,0,0,0,0},
                {'Q','N','C','2',0x00,0x81,0x80,0x80,0x00,0x01,0,0,0,0,0,0},
                {'Q','N','C','2',0x00,0x80,0,0,0,0,0,0,0,0,0,0},
                {'Q','N','C','2',0x00,0x80,0x80,0x80,0,0,0,0,0,0,0,0},
                {'Q','N','C','2',0x24,0x80,0x80,0x04,0x80,0x80,0x04,0,0,0,0,0},
                {'Q','N','C','2',0x95,0x80,0x80,0x04,0x80,0x80,0x04,0,0,0,0,0}
            };
            static const uint8_t lens[10] = {8, 8, 8, 8, 9, 11, 6, 8, 11, 11};
            for (unsigned k = 0; k < 10u; k++) {
                qoi_next_header hd;
                ck(qoi_next_parse_header(cases[k], lens[k], &hd) == wanted[k], "ULEB/limit header cases");
            }
            ck(qoi_next_parse_header(cases[4], 8, &(qoi_next_header){0}) == QOI_NEXT_ERR_LIMIT, "width 65537 limit");
        }
        {
            static const uint32_t dims[4][3] = {{1,1,7},{128,1,8},{65536,1,9},{65536,16384,11}};
            for (unsigned k = 0; k < 4u; k++) {
                uint8_t hdr[16] = {'Q','N','C','2',0x41}; size_t n = 5; uint32_t w = dims[k][0], h = dims[k][1];
                for (int pass = 0; pass < 2; pass++) {
                    uint32_t v = pass ? h : w;
                    do { uint8_t b = (uint8_t)(v & 127u); v >>= 7; if (v) b = (uint8_t)(b | 128u); hdr[n++] = b; } while (v);
                }
                qoi_next_header hd;
                ck(qoi_next_parse_header(hdr, n, &hd) == QOI_NEXT_OK && hd.header_size == dims[k][2]
                   && hd.width == dims[k][0] && hd.height == dims[k][1] && hd.format == 4 && hd.flags == 0,
                   "ULEB header sizes");
            }
        }
    }
    group_report("flags_headers", c0, f0);
}

static void test_decode_flags_entry(void) {
    int c0 = checks, f0 = fails;
    static const uint8_t acc[8] = {0x00, 0x24, 0x01, 0x15, 0x41, 0x55, 0x81, 0x95};
    int unsupported_seen = 0;
    for (unsigned f = 0; f < 256u; f++) {
        uint8_t hdr[7] = {'Q', 'N', 'C', '2', (uint8_t)f, 1, 1};
        qoi_next_desc d; void *out = (void *)0x1;
        int r, accepted = 0;
        for (int k = 0; k < 8; k++) if (acc[k] == (uint8_t)f) accepted = 1;
        memset(&d, 0x5A, sizeof d);
        r = qoi_next_decode(hdr, sizeof hdr, &d, QOI_NEXT_KEEP, &out);
        if (r == QOI_NEXT_ERR_UNSUPPORTED) unsupported_seen = 1;
        if (accepted) ck(r == QOI_NEXT_ERR_TRUNCATED && out == NULL, "decode accepts 8 flags -> length check");
        else ck(r == QOI_NEXT_ERR_FLAGS && out == NULL, "decode rejects non-8 flags with ERR_FLAGS");
        ck(d.width == 0 && d.height == 0 && d.format == 0 && d.flags == 0 && d.colorspace == 0,
           "decode flags failure clears desc");
        ck(r != QOI_NEXT_ERR_UNSUPPORTED, "complete reference never returns ERR_UNSUPPORTED");
    }
    ck(!unsupported_seen, "no ERR_UNSUPPORTED across all 256 flags");
    {
        static const uint8_t old[5] = {0x04, 0x05, 0x0D, 0x1C, 0x2C};
        for (unsigned k = 0; k < 5u; k++) {
            uint8_t hdr[7] = {'Q', 'N', 'C', '2', old[k], 1, 1};
            qoi_next_desc d; void *out = (void *)0x1;
            memset(&d, 0x5A, sizeof d);
            ck(qoi_next_decode(hdr, sizeof hdr, &d, QOI_NEXT_KEEP, &out) == QOI_NEXT_ERR_FLAGS
               && out == NULL && d.width == 0 && d.height == 0, "decode historical flags ERR_FLAGS");
        }
    }
    ck(QOI_NEXT_ERR_UNSUPPORTED != QOI_NEXT_ERR_FLAGS && QOI_NEXT_ERR_UNSUPPORTED != QOI_NEXT_OK,
       "ERR_UNSUPPORTED is distinct and reserved");
    group_report("decode_flags", c0, f0);
}

static void test_encode_args(void) {
    int c0 = checks, f0 = fails;
    uint8_t raw[8 * 8 * 4];
    memset(raw, 0, sizeof raw);
    static const uint32_t badflags[6] = {0, 1, 2, 3, 0xFF, 0xFFFFFFFFu};
    for (unsigned fmt = 0; fmt < 8u; fmt++) {
        for (unsigned k = 0; k < 6u; k++) {
            qoi_next_desc d; uint8_t *st = NULL; size_t sz = 0;
            set_desc(&d, fmt, 8, 8); d.flags = badflags[k];
            int r = qoi_next_encode(raw, &d, &st, &sz);
            if (badflags[k] == ((fmt == 3u || fmt == 5u || fmt == 7u) ? 1u : 0u))
                ck(r == QOI_NEXT_OK && st && sz > 10u, "encode allowed flags");
            else ck(r == QOI_NEXT_ERR_FLAGS && st == NULL, "encode illegal flags");
            free(st);
        }
        {
            qoi_next_desc d; uint8_t *st = NULL; size_t sz = 0;
            int r;
            set_desc(&d, fmt, 0, 1);
            r = qoi_next_encode(raw, &d, &st, &sz); ck(r == QOI_NEXT_ERR_DIMENSIONS, "encode width zero"); free(st); st = NULL;
            set_desc(&d, fmt, 1, 0);
            r = qoi_next_encode(raw, &d, &st, &sz); ck(r == QOI_NEXT_ERR_DIMENSIONS, "encode height zero"); free(st); st = NULL;
            set_desc(&d, fmt, 65537, 1);
            r = qoi_next_encode(raw, &d, &st, &sz); ck(r == QOI_NEXT_ERR_LIMIT, "encode width >65536"); free(st); st = NULL;
            set_desc(&d, fmt, 1, 65537);
            r = qoi_next_encode(raw, &d, &st, &sz); ck(r == QOI_NEXT_ERR_LIMIT, "encode height >65536"); free(st); st = NULL;
            set_desc(&d, fmt, 65536, 65536);
            r = qoi_next_encode(raw, &d, &st, &sz); ck(r == QOI_NEXT_ERR_LIMIT, "encode raw >4GiB"); free(st); st = NULL;
        }
    }
    for (unsigned fmt = 8; fmt < 16u; fmt++) {
        qoi_next_desc d; uint8_t *st = NULL; size_t sz = 0;
        set_desc(&d, fmt, 8, 8);
        ck(qoi_next_encode(raw, &d, &st, &sz) == QOI_NEXT_ERR_FLAGS && st == NULL, "unknown format");
    }
    {
        qoi_next_desc d; uint8_t *st = NULL; size_t sz = 0;
        set_desc(&d, 1, 8, 8);
        ck(qoi_next_encode(NULL, &d, &st, &sz) == QOI_NEXT_ERR_ARG, "encode NULL pixels");
        ck(qoi_next_encode(raw, NULL, &st, &sz) == QOI_NEXT_ERR_ARG, "encode NULL desc");
        ck(qoi_next_encode(raw, &d, NULL, &sz) == QOI_NEXT_ERR_ARG, "encode NULL out_stream");
        ck(qoi_next_encode(raw, &d, &st, NULL) == QOI_NEXT_ERR_ARG, "encode NULL out_size");
    }
    group_report("encode_args", c0, f0);
}

static void test_truncation_format(void) {
    int c0 = checks, f0 = fails;
    long prefixes = 0;
    size_t total_bytes = 0;
    for (unsigned fmt = 0; fmt < 8u; fmt++) {
        uint8_t *st = NULL, *raw = NULL; size_t sz = 0;
        int r = encode_raw(fmt, 9, 4, 2, &st, &sz, &raw);
        ck(r == QOI_NEXT_OK && st && sz > 14u, "truncation encode");
        if (r != QOI_NEXT_OK || !st) continue;
        total_bytes += sz;
        for (size_t cut = 0; cut < sz; cut++) {
            uint8_t *out = (uint8_t *)0x1;
            int d = decode_expect(st, cut, QOI_NEXT_KEEP, &out, NULL);
            ck(d != QOI_NEXT_OK && out == NULL, "every truncated prefix rejected");
            prefixes++;
        }
        {
            qoi_next_desc d;
            void *out = (void *)0x1;
            int a = qoi_next_decode(st, sz, &d, QOI_NEXT_KEEP, &out);
            ck(a == QOI_NEXT_OK && out != NULL && memcmp(out, raw, (size_t)raw_size(fmt, 9, 4)) == 0, "prefix base decodes");
            free(out);
        }
        free(st); free(raw);
    }
    printf("INFO prefixes=%ld bytes_of_bases=%zu\n", prefixes, total_bytes);
    group_report("truncation_all_formats", c0, f0);
}

static void test_trailing_crc_padding(void) {
    int c0 = checks, f0 = fails;
    for (unsigned fmt = 0; fmt < 8u; fmt++) {
        uint8_t *st = NULL, *raw = NULL; size_t sz = 0;
        int r = encode_raw(fmt, 9, 4, 2, &st, &sz, &raw);
        ck(r == QOI_NEXT_OK && st && sz > 14u, "tail encode");
        if (r != QOI_NEXT_OK || !st) continue;
        {
            uint8_t *tmp = (uint8_t *)malloc(sz + 1u);
            memcpy(tmp, st, sz); tmp[sz] = 0;
            ck(decode_expect(tmp, sz + 1u, QOI_NEXT_KEEP, NULL, NULL) == QOI_NEXT_ERR_TRAILING, "trailing 00");
            tmp[sz] = 0xFF;
            ck(decode_expect(tmp, sz + 1u, QOI_NEXT_KEEP, NULL, NULL) == QOI_NEXT_ERR_TRAILING, "trailing FF");
            free(tmp);
        }
        for (size_t k = 0; k < 4u; k++) {
            uint8_t *tmp = (uint8_t *)malloc(sz);
            memcpy(tmp, st, sz); tmp[sz - 1u - k] ^= 1u;
            ck(decode_expect(tmp, sz, QOI_NEXT_KEEP, NULL, NULL) == QOI_NEXT_ERR_CRC, "CRC tail byte flip");
            free(tmp);
        }
        {
            size_t rn = (size_t)raw_size(fmt, 8, 1), vs = 0;
            uint8_t *vr = (uint8_t *)calloc(rn ? rn : 1u, 1u);
            uint8_t *vp = NULL;
            qoi_next_desc vd;
            int vrc;
            if (fmt == 1u) for (unsigned px = 0; px < 8u; px++) vr[px * 4u + 3u] = 255u;
            set_desc(&vd, fmt, 8, 1);
            vrc = qoi_next_encode(vr, &vd, &vp, &vs);
            ck(vrc == QOI_NEXT_OK && vp, "padding base encode");
            if (vrc == QOI_NEXT_OK && vp) {
                vp[vs - 5u] |= 0x80u;
                qn_wr32(vp + vs - 4u, qn_crc32(vp, vs - 4u));
                ck(decode_expect(vp, vs, QOI_NEXT_KEEP, NULL, NULL) == QOI_NEXT_ERR_PADDING, "nonzero frame padding rejected");
            }
            free(vp); free(vr);
        }
        free(st); free(raw);
    }
    group_report("trailing_crc_padding", c0, f0);
}

static void test_copyup_policy(void) {
    int c0 = checks, f0 = fails;
    static const unsigned widths[4] = {8, 16, 24, 32};
    static const unsigned ngroup[4] = {1, 2, 3, 4};
    for (unsigned t = 0; t < 4u; t++) {
        unsigned w = widths[t], g = ngroup[t];
        size_t rawlen = (size_t)w * 2u * 4u;
        uint8_t *raw = (uint8_t *)malloc(rawlen);
        for (size_t i = 0; i < rawlen; i += 4) { raw[i] = 0; raw[i + 1] = 0; raw[i + 2] = 0; raw[i + 3] = 255; }
        {
            uint8_t *st = NULL; size_t sz = 0; qoi_next_desc d;
            set_desc(&d, 1, w, 2);
            ck(qoi_next_encode(raw, &d, &st, &sz) == QOI_NEXT_OK && st, "copyup policy encode");
            {
                BW bw; memset(&bw, 0, sizeof bw);
                bp(&bw, 1, 2); bp(&bw, g - 1u, 8);
                if (g <= 3u) for (unsigned k = 0; k < g; k++) bp(&bw, 7, 3);
                else { bp(&bw, 1, 2); bp(&bw, g - 1u, 8); }
                uint8_t ex[128]; size_t en = wrap_bits(ex, 0x24, w, 2, &bw);
                ck(st && sz == en && memcmp(st, ex, sz) == 0, "RGBA E: 1-3 groups COPY_UP, >=4 RUN");
                ck(decode_expect(ex, en, QOI_NEXT_KEEP, NULL, NULL) == QOI_NEXT_OK, "RGBA expected stream decodes");
            }
            if (g <= 3u) {
                BW bw; memset(&bw, 0, sizeof bw);
                bp(&bw, 1, 2); bp(&bw, g - 1u, 8);
                bp(&bw, 1, 2); bp(&bw, g - 1u, 8);
                uint8_t alt[128]; size_t an = wrap_bits(alt, 0x24, w, 2, &bw);
                uint8_t *out = NULL; size_t on = 0;
                ck(decode_expect(alt, an, QOI_NEXT_KEEP, &out, &on) == QOI_NEXT_OK && on == rawlen && memcmp(out, raw, rawlen) == 0,
                   "old RUN representation remains legal");
                free(out);
            }
            free(st);
        }
        {
            size_t rgbrawlen = (size_t)w * 2u * 3u;
            uint8_t *rraw = (uint8_t *)calloc(rgbrawlen ? rgbrawlen : 1u, 1u);
            uint8_t *st = NULL; size_t sz = 0; qoi_next_desc d;
            set_desc(&d, 0, w, 2);
            ck(qoi_next_encode(rraw, &d, &st, &sz) == QOI_NEXT_OK && st, "RGB policy encode");
            {
                BW bw; memset(&bw, 0, sizeof bw);
                bp(&bw, 1, 2); bp(&bw, g - 1u, 8);
                bp(&bw, 1, 2); bp(&bw, g - 1u, 8);
                uint8_t ex[128]; size_t en = wrap_bits(ex, 0x00, w, 2, &bw);
                ck(st && sz == en && memcmp(st, ex, sz) == 0, "RGB E keeps RUN");
                ck(decode_expect(ex, en, QOI_NEXT_KEEP, NULL, NULL) == QOI_NEXT_OK, "RGB RUN decodes");
            }
            if (t == 0) {
                uint8_t *st2 = NULL; size_t sz2 = 0; qoi_next_desc d2;
                BW bw; memset(&bw, 0, sizeof bw);
                bp(&bw, 1, 2); bp(&bw, 0, 8); bp(&bw, 7, 3);
                uint8_t ex[32]; size_t en = wrap_bits(ex, 0x00, 8, 2, &bw);
                uint8_t *out = NULL; size_t on = 0;
                set_desc(&d2, 0, 8, 2);
                ck(qoi_next_encode(rraw, &d2, &st2, &sz2) == QOI_NEXT_OK, "RGB black encode");
                ck(decode_expect(ex, en, QOI_NEXT_KEEP, &out, &on) == QOI_NEXT_OK && on == rgbrawlen && memcmp(out, rraw, rgbrawlen) == 0,
                   "RGB syntactically legal COPY_UP accepted");
                free(out); free(st2);
            }
            free(st);
            free(rraw);
        }
        free(raw);
    }
    {
        /* 256-group RUN flush boundary: remaining 1 or 2 groups can become COPY_UP. */
        static const unsigned sw[2] = {2056u, 2064u};
        for (unsigned t = 0; t < 2u; t++) {
            unsigned w = sw[t], g = w / 8u, rem = g - 256u;
            size_t rawlen = (size_t)w * 2u * 4u;
            uint8_t *raw = (uint8_t *)malloc(rawlen);
            uint8_t *st = NULL; size_t sz = 0; qoi_next_desc d;
            for (size_t i = 0; i < rawlen; i += 4) { raw[i] = 0; raw[i+1] = 0; raw[i+2] = 0; raw[i+3] = 255; }
            set_desc(&d, 1, w, 2);
            {
                BW bw; memset(&bw, 0, sizeof bw);
                bp(&bw, 1, 2); bp(&bw, 255, 8);
                bp(&bw, 1, 2); bp(&bw, rem - 1u, 8);
                bp(&bw, 1, 2); bp(&bw, 255, 8);
                for (unsigned k = 0; k < rem; k++) bp(&bw, 7, 3);
                uint8_t ex[128]; size_t en = wrap_bits(ex, 0x24, w, 2, &bw);
                uint8_t *out = NULL; size_t on = 0;
                ck(qoi_next_encode(raw, &d, &st, &sz) == QOI_NEXT_OK && st && sz == en && memcmp(st, ex, sz) == 0,
                   "256-group RUN flush then short COPY_UP");
                ck(decode_expect(ex, en, QOI_NEXT_KEEP, &out, &on) == QOI_NEXT_OK && on == rawlen
                   && memcmp(out, raw, rawlen) == 0, "256-group split stream decodes");
                free(out); free(st);
            }
            free(raw);
        }
    }
    {
        BW bw; memset(&bw, 0, sizeof bw); bp(&bw, 7, 3);
        uint8_t s[64]; size_t n = wrap_bits(s, 0x24, 8, 1, &bw);
        ck(decode_expect(s, n, QOI_NEXT_KEEP, NULL, NULL) == QOI_NEXT_ERR_PREFIX, "COPY_UP first row PREFIX");
    }
    {
        BW bw; memset(&bw, 0, sizeof bw); bp(&bw, 1, 2); bp(&bw, 1, 8);
        uint8_t s[64]; size_t n = wrap_bits(s, 0x24, 8, 1, &bw);
        ck(decode_expect(s, n, QOI_NEXT_KEEP, NULL, NULL) == QOI_NEXT_ERR_RUN, "RUN over row RUN");
    }
    {
        static const unsigned W = 12288u;
        BW bw; memset(&bw, 0, sizeof bw);
        for (int k = 0; k < 6; k++) { bp(&bw, 1, 2); bp(&bw, 255, 8); }
        for (unsigned g = 0; g < 1536u; g++) bp(&bw, 7, 3);
        uint8_t *s = (uint8_t *)malloc((bw.bits + 7u) / 8u + 16u);
        size_t n = wrap_bits(s, 0x24, W, 2, &bw);
        uint8_t *out = NULL; size_t on = 0;
        ck(decode_expect(s, n, QOI_NEXT_KEEP, &out, &on) == QOI_NEXT_OK && on == (size_t)W * 2u * 4u, "COPY_UP at row_bytes 49152 legal");
        if (out) {
            int good = 1;
            for (size_t i = 0; i + 4u <= on; i += 4) {
                if (out[i] || out[i+1] || out[i+2] || out[i+3] != 255) { good = 0; break; }
            }
            ck(good, "COPY_UP 49152 row content");
        }
        free(out); free(s);
    }
    {
        static const unsigned W = 12289u;
        BW bw; memset(&bw, 0, sizeof bw);
        for (int k = 0; k < 6; k++) { bp(&bw, 1, 2); bp(&bw, 255, 8); }
        bp(&bw, 1, 1); /* RGBA short tail same=1 */
        bp(&bw, 7, 3); /* second row COPY_UP, row_bytes=49156 */
        uint8_t s[256]; size_t n = wrap_bits(s, 0x24, W, 2, &bw);
        ck(decode_expect(s, n, QOI_NEXT_KEEP, NULL, NULL) == QOI_NEXT_ERR_PREFIX, "COPY_UP over 49152 PREFIX");
    }
    group_report("copyup_policy", c0, f0);
}

static void test_crafted(void) {
    int c0 = checks, f0 = fails;
    {
        BW bw; memset(&bw, 0, sizeof bw); bp(&bw, 0, 1); bp(&bw, 0xE1, 8); bp(&bw, 0, 4);
        uint8_t s[32]; size_t n = wrap_bits(s, 0x24, 1, 1, &bw);
        ck(decode_expect(s, n, QOI_NEXT_KEEP, NULL, NULL) == QOI_NEXT_ERR_GRAMMAR, "INDEX2 unwritten nonzero slot");
    }
    {
        BW bw; memset(&bw, 0, sizeof bw); bp(&bw, 3, 3); bp(&bw, 1, 8); bp(&bw, 0, 8);
        uint8_t s[32]; size_t n = wrap_bits(s, 0x00, 8, 1, &bw);
        ck(decode_expect(s, n, QOI_NEXT_KEEP, NULL, NULL) == QOI_NEXT_ERR_GRAMMAR, "RGB INDEX EMPTY");
    }
    for (unsigned x = 0xF0; x <= 0xFD; x++) {
        BW bw; memset(&bw, 0, sizeof bw); bp(&bw, 0, 1); bp(&bw, x, 8);
        uint8_t s[24]; size_t n = wrap_bits(s, 0x24, 1, 1, &bw);
        ck(decode_expect(s, n, QOI_NEXT_KEEP, NULL, NULL) == QOI_NEXT_ERR_GRAMMAR, "RGBA illegal codeword F0-FD");
    }
    {
        BW bw; memset(&bw, 0, sizeof bw); bp(&bw, 0, 1); bp(&bw, 0xC0, 8); bp(&bw, 0, 1); bp(&bw, 0x80, 8);
        uint8_t s[32]; size_t n = wrap_bits(s, 0x24, 1, 1, &bw);
        uint8_t *out = NULL; size_t on = 0; uint8_t want[4] = {0,0,0,0x80};
        ck(decode_expect(s, n, QOI_NEXT_KEEP, &out, &on) == QOI_NEXT_OK && on == 4 && memcmp(out, want, 4) == 0, "REF17 zero slot legal");
        free(out);
    }
    {
        BW bw; memset(&bw, 0, sizeof bw); bp(&bw, 0, 1); bp(&bw, 0xE0, 8); bp(&bw, 0, 4);
        uint8_t s[32]; size_t n = wrap_bits(s, 0x24, 1, 1, &bw);
        uint8_t *out = NULL; size_t on = 0; uint8_t want[4] = {0,0,0,0};
        ck(decode_expect(s, n, QOI_NEXT_KEEP, &out, &on) == QOI_NEXT_OK && on == 4 && memcmp(out, want, 4) == 0, "INDEX2 zero slot legal");
        free(out);
    }
    {
        BW bw; memset(&bw, 0, sizeof bw);
        bp(&bw, 15, 4); bp(&bw, 1, 1); bp(&bw, 0, 4);
        uint8_t s[32]; size_t n = wrap_bits(s, 0x01, 1, 1, &bw);
        ck(decode_expect(s, n, QOI_NEXT_KEEP, NULL, NULL) == QOI_NEXT_ERR_PREFIX, "I420 first-row UP PREFIX");
    }
    {
        BW bw; memset(&bw, 0, sizeof bw); bp(&bw, 15, 4); bp(&bw, 1, 1); bp(&bw, 15, 4);
        uint8_t s[32]; size_t n = wrap_bits(s, 0x01, 1, 1, &bw);
        ck(decode_expect(s, n, QOI_NEXT_KEEP, NULL, NULL) == QOI_NEXT_ERR_GRAMMAR, "I420 inner 15 GRAMMAR before prefix");
    }
    {
        BW bw; memset(&bw, 0, sizeof bw); bp(&bw, 14, 4); bp(&bw, 0, 4); bp(&bw, 1, 8);
        uint8_t s[32]; size_t n = wrap_bits(s, 0x01, 1, 1, &bw);
        ck(decode_expect(s, n, QOI_NEXT_KEEP, NULL, NULL) == QOI_NEXT_ERR_GRAMMAR, "tag14 escaped u<4 GRAMMAR");
    }
    {
        /* Rice k=0 with 256 leading zero bits: q>255 -> ERR_BITS. */
        BW bw; memset(&bw, 0, sizeof bw); bp(&bw, 8, 4); bp(&bw, 0, 256);
        uint8_t s[64]; size_t n = wrap_bits(s, 0x01, 1, 1, &bw);
        ck(decode_expect(s, n, QOI_NEXT_KEEP, NULL, NULL) == QOI_NEXT_ERR_BITS, "Rice q>255 ERR_BITS");
    }
    {
        /* Rice k=2, q=64, low=0: u=(64<<2)|0=256 > 255 -> ERR_BITS. */
        BW bw; memset(&bw, 0, sizeof bw); bp(&bw, 10, 4);
        bp(&bw, 0, 64); bp(&bw, 1, 1); bp(&bw, 0, 2);
        uint8_t s[32]; size_t n = wrap_bits(s, 0x01, 1, 1, &bw);
        ck(decode_expect(s, n, QOI_NEXT_KEEP, NULL, NULL) == QOI_NEXT_ERR_BITS, "Rice u>255 ERR_BITS");
    }
    for (unsigned fmt = 4; fmt <= 6; fmt += 2) {
        BW bw; memset(&bw, 0, sizeof bw); bp(&bw, 0, 4); bp(&bw, 0, 4); bp(&bw, 0, 4);
        uint8_t s[32]; size_t n = wrap_bits(s, fmt == 4 ? 0x41 : 0x81, 1, 1, &bw);
        uint8_t *out = NULL; size_t on = 0; uint8_t want[3] = {0,0,0};
        ck(decode_expect(s, n, QOI_NEXT_KEEP, &out, &on) == QOI_NEXT_OK && on == 3 && memcmp(out, want, 3) == 0, "I42x/I444 1x1 all-zero");
        free(out);
    }
    for (unsigned k = 0; k < 3u; k++) {
        static const unsigned fls[3] = {0x15, 0x55, 0x95};
        BW bw; memset(&bw, 0, sizeof bw);
        for (unsigned v = 1; v <= 4; v++) { bp(&bw, 3, 2); bp(&bw, v, 8); bp(&bw, 1, 1); }
        uint8_t s[64]; size_t n = wrap_bits(s, fls[k], 1, 1, &bw);
        uint8_t *out = NULL; size_t on = 0; uint8_t want[4] = {1,2,3,4};
        ck(decode_expect(s, n, QOI_NEXT_KEEP, &out, &on) == QOI_NEXT_OK && on == 4 && memcmp(out, want, 4) == 0, "alpha YUV 1x1 CONST_RUNs");
        free(out);
    }
    {
        BW bw; memset(&bw, 0, sizeof bw);
        bp(&bw, 0, 1); bp(&bw, 15, 4); bp(&bw, 1, 1); bp(&bw, 15, 4); bp(&bw, 1, 1);
        uint8_t s[64]; size_t n = wrap_bits(s, 0x15, 1, 1, &bw);
        ck(decode_expect(s, n, QOI_NEXT_KEEP, NULL, NULL) == QOI_NEXT_ERR_PREFIX, "gap8 first-row pred=1 PREFIX");
    }
    {
        BW bw; memset(&bw, 0, sizeof bw);
        bp(&bw, 0, 1); bp(&bw, 15, 4); bp(&bw, 1, 1); bp(&bw, 15, 4); bp(&bw, 0, 1); bgamma(&bw, 2);
        for (unsigned k = 0; k < 3; k++) { bp(&bw, 3, 2); bp(&bw, 0, 8); bp(&bw, 1, 1); }
        uint8_t s[128]; size_t n = wrap_bits(s, 0x15, 1, 1, &bw);
        uint8_t *out = NULL; size_t on = 0; uint8_t want[4] = {0,0,0,0};
        ck(decode_expect(s, n, QOI_NEXT_KEEP, &out, &on) == QOI_NEXT_OK && on == 4 && memcmp(out, want, 4) == 0, "legal non-minimal gap8 accepted");
        free(out);
    }
    {
        BW bw; memset(&bw, 0, sizeof bw);
        bp(&bw, 0, 1); bp(&bw, 15, 4); bp(&bw, 1, 1); bp(&bw, 15, 4); bp(&bw, 0, 1); bgamma(&bw, 1); bp(&bw, 0, 8);
        uint8_t s[64]; size_t n = wrap_bits(s, 0x15, 1, 1, &bw);
        ck(decode_expect(s, n, QOI_NEXT_KEEP, NULL, NULL) == QOI_NEXT_ERR_GRAMMAR, "gap8 u==0 GRAMMAR");
    }
    {
        BW bw; memset(&bw, 0, sizeof bw);
        bp(&bw, 0, 1); bp(&bw, 15, 4); bp(&bw, 1, 1); bp(&bw, 15, 4); bp(&bw, 0, 1); bgamma(&bw, 3);
        uint8_t s[64]; size_t n = wrap_bits(s, 0x15, 1, 1, &bw);
        ck(decode_expect(s, n, QOI_NEXT_KEEP, NULL, NULL) == QOI_NEXT_ERR_RUN, "gap8 zero segment overrun RUN");
    }
    {
        BW bw; memset(&bw, 0, sizeof bw);
        bp(&bw, 0, 1); bp(&bw, 15, 4); bp(&bw, 1, 1); bp(&bw, 15, 4); bp(&bw, 0, 1); bp(&bw, 0, 17); bp(&bw, 1, 1);
        uint8_t s[64]; size_t n = wrap_bits(s, 0x15, 1, 1, &bw);
        ck(decode_expect(s, n, QOI_NEXT_KEEP, NULL, NULL) == QOI_NEXT_ERR_RUN, "gamma k>16 RUN");
    }
    {
        BW bw; memset(&bw, 0, sizeof bw); bp(&bw, 1, 1); bp(&bw, 0, 1);
        uint8_t s[32]; size_t n = wrap_bits(s, 0x15, 1, 1, &bw);
        ck(decode_expect(s, n, QOI_NEXT_KEEP, NULL, NULL) == QOI_NEXT_ERR_PREFIX, "REPEAT_RUN y=0 PREFIX");
    }
    {
        BW bw; memset(&bw, 0, sizeof bw); bp(&bw, 3, 2); bp(&bw, 0, 8); bgamma(&bw, 2);
        uint8_t s[32]; size_t n = wrap_bits(s, 0x15, 1, 1, &bw);
        ck(decode_expect(s, n, QOI_NEXT_KEEP, NULL, NULL) == QOI_NEXT_ERR_RUN, "CONST_RUN overrun RUN");
    }
    {
        BW bw; memset(&bw, 0, sizeof bw); bp(&bw, 0, 1); bp(&bw, 15, 4); bp(&bw, 1, 1); bp(&bw, 0, 4);
        uint8_t s[32]; size_t n = wrap_bits(s, 0x15, 1, 1, &bw);
        ck(decode_expect(s, n, QOI_NEXT_KEEP, NULL, NULL) == QOI_NEXT_ERR_PREFIX, "0x15 legacy UP first row PREFIX");
    }
    {
        BW bw; memset(&bw, 0, sizeof bw); bp(&bw, 0, 1); bp(&bw, 15, 4); bp(&bw, 0, 1); bp(&bw, 0, 8);
        uint8_t s[32]; size_t n = wrap_bits(s, 0x15, 1, 1, &bw);
        ck(decode_expect(s, n, QOI_NEXT_KEEP, NULL, NULL) == QOI_NEXT_ERR_RUN, "ext0 RUN in short tail RUN");
    }
    group_report("crafted", c0, f0);
}

static void test_api(void) {
    int c0 = checks, f0 = fails;
    uint8_t *st = NULL, *raw = NULL; size_t sz = 0;
    encode_raw(1, 9, 4, 2, &st, &sz, &raw);
    ck(st != NULL, "api base encode");
    if (st) {
        for (unsigned k = 0; k < 8u; k++) {
            qoi_next_desc d; void *out = NULL;
            int r = qoi_next_decode(st, sz, &d, k, &out);
            if (k == 1u) ck(r == QOI_NEXT_OK && out != NULL, "native out_format accepted");
            else ck(r == QOI_NEXT_ERR_ARG && out == NULL && d.width == 0 && d.height == 0, "mismatched out_format ERR_ARG");
            free(out);
        }
        {
            qoi_next_desc d; void *out = NULL;
            ck(qoi_next_decode(st, sz, &d, QOI_NEXT_KEEP, &out) == QOI_NEXT_OK && out != NULL, "KEEP out_format accepted");
            free(out);
        }
        {
            qoi_next_desc d; void *out = (void *)0x1234;
            memset(&d, 0x5A, sizeof d);
            ck(qoi_next_decode(NULL, sz, &d, QOI_NEXT_KEEP, &out) == QOI_NEXT_ERR_ARG && out == (void *)0x1234
               && d.width == 0x5A5A5A5Au, "NULL stream leaves outputs untouched");
            ck(qoi_next_decode(st, sz, NULL, QOI_NEXT_KEEP, &out) == QOI_NEXT_ERR_ARG, "NULL d ERR_ARG");
            out = (void *)0x1234;
            ck(qoi_next_decode(st, sz, &d, QOI_NEXT_KEEP, NULL) == QOI_NEXT_ERR_ARG, "NULL out_pixels ERR_ARG");
        }
        {
            size_t cut = sz - 1u;
            qoi_next_desc d; void *out = (void *)0x1234;
            memset(&d, 0x5A, sizeof d);
            ck(qoi_next_decode(st, cut, &d, QOI_NEXT_KEEP, &out) != QOI_NEXT_OK && out == NULL
               && d.width == 0 && d.height == 0 && d.format == 0, "failure clears outputs");
        }
        {
            uint8_t z[16]; size_t zn = 0;
            z[zn++] = 'Q'; z[zn++] = 'N'; z[zn++] = 'C'; z[zn++] = '2'; z[zn++] = 0;
            z[zn++] = 1; z[zn++] = 1;
            qn_wr32(z + zn, qn_crc32(z, zn)); zn += 4u;
            qoi_next_desc d; void *out = NULL;
            ck(qoi_next_decode(z, zn, &d, QOI_NEXT_KEEP, &out) == QOI_NEXT_ERR_LIMIT && out == NULL, "zero payload ERR_LIMIT");
        }
        free(st); free(raw);
    }
    group_report("api", c0, f0);
}

int main(void) {
    test_flags_headers();
    test_decode_flags_entry();
    test_encode_args();
    test_truncation_format();
    test_trailing_crc_padding();
    test_copyup_policy();
    test_crafted();
    test_api();
    printf("SUMMARY checks=%d failures=%d\n", checks, fails);
    return fails ? 1 : 0;
}
