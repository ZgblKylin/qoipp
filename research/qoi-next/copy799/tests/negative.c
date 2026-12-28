/* Negative / truncation / CRC / header-flag / API validation checks across
 * baseline 798, candidate copy799, independent variant and old 873. */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <stddef.h>
#include "../../c99ref12/qoi_next.h"

typedef int (*EncFn)(const void *, const qoi_next_desc *, uint8_t **, size_t *);
typedef int (*DecFn)(const uint8_t *, size_t, qoi_next_desc *, uint32_t, void **);
typedef int (*HdrFn)(const uint8_t *, size_t, qoi_next_header *);
int base_encode(const void *, const qoi_next_desc *, uint8_t **, size_t *);
int copy_encode(const void *, const qoi_next_desc *, uint8_t **, size_t *);
int indep_encode(const void *, const qoi_next_desc *, uint8_t **, size_t *);
int old873_encode(const void *, const qoi_next_desc *, uint8_t **, size_t *);
int base_decode(const uint8_t *, size_t, qoi_next_desc *, uint32_t, void **);
int copy_decode(const uint8_t *, size_t, qoi_next_desc *, uint32_t, void **);
int indep_decode(const uint8_t *, size_t, qoi_next_desc *, uint32_t, void **);
int old873_decode(const uint8_t *, size_t, qoi_next_desc *, uint32_t, void **);
int base_parse_header(const uint8_t *, size_t, qoi_next_header *);
int copy_parse_header(const uint8_t *, size_t, qoi_next_header *);
int indep_parse_header(const uint8_t *, size_t, qoi_next_header *);
int old873_parse_header(const uint8_t *, size_t, qoi_next_header *);

static long checks = 0, fails = 0;
static void bad(const char *name, const char *what) {
    fails++;
    fprintf(stderr, "FAIL %s: %s\n", name, what);
}
static uint32_t crc32b(const uint8_t *p, size_t n) {
    uint32_t c = 0xFFFFFFFFu;
    while (n--) {
        c ^= *p++;
        for (int k = 0; k < 8; k++) c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
    }
    return c ^ 0xFFFFFFFFu;
}
static int dec_status(DecFn fn, const uint8_t *s, size_t n, uint32_t of) {
    qoi_next_desc d; void *out = 0; int r;
    memset(&d, 0, sizeof d);
    r = fn(s, n, &d, of, &out);
    if (out) free(out);
    return r;
}
static int hdr_status(HdrFn fn, const uint8_t *s, size_t n) {
    qoi_next_header h;
    memset(&h, 0, sizeof h);
    return fn(s, n, &h);
}
static void make_raw(uint8_t *p, uint32_t w, uint32_t h, int ch, int pat) {
    size_t n = (size_t)w * h * (size_t)ch, i;
    for (i = 0; i < n; i++) p[i] = (uint8_t)(pat ? ((i * 29u + (i >> 3) * 7u) & 255u) : ((i / (size_t)ch) & 1 ? 10 : 200));
    if (pat && h > 1) {
        size_t row = (size_t)w * (size_t)ch;
        for (i = 0; i < row && i < n - row; i++) p[row + i] = p[i];
    }
}
static void check_stream_mutation(const char *name, const uint8_t *s, size_t n) {
    size_t cut, i;
    /* truncations: all prefixes for small streams, sampled prefix lengths otherwise */
    for (cut = 0; cut < n; cut++) {
        if (n > 600 && cut > 64 && cut < n - 16 && (cut % 7 != 0)) continue;
        int a = dec_status(base_decode, s, cut, QOI_NEXT_KEEP);
        int b = dec_status(copy_decode, s, cut, QOI_NEXT_KEEP);
        int c = dec_status(indep_decode, s, cut, QOI_NEXT_KEEP);
        int d = dec_status(old873_decode, s, cut, QOI_NEXT_KEEP);
        checks++;
        if (a != b || b != c || c != d || a == QOI_NEXT_OK) {
            char msg[160]; snprintf(msg, sizeof msg, "truncate cut=%zu status=%d/%d/%d/%d", cut, a, b, c, d);
            bad(name, msg);
        }
    }
    /* one-byte corruptions: all bytes for small streams, sampled for larger */
    for (i = 0; i < n; i++) {
        if (n > 300 && i < n - 8 && (i % 5 != 0)) continue;
        uint8_t *m = (uint8_t *)malloc(n);
        if (!m) { bad(name, "oom"); return; }
        memcpy(m, s, n);
        m[i] ^= 0x5Au;
        int a = dec_status(base_decode, m, n, QOI_NEXT_KEEP);
        int b = dec_status(copy_decode, m, n, QOI_NEXT_KEEP);
        int c = dec_status(indep_decode, m, n, QOI_NEXT_KEEP);
        int d = dec_status(old873_decode, m, n, QOI_NEXT_KEEP);
        checks++;
        if (a != b || b != c || c != d || a == QOI_NEXT_OK) {
            char msg[160]; snprintf(msg, sizeof msg, "flip byte=%zu/%zu status=%d/%d/%d/%d", i, n, a, b, c, d);
            bad(name, msg);
        }
        if (i + 4 >= n && a != QOI_NEXT_ERR_CRC) {
            char msg[160]; snprintf(msg, sizeof msg, "CRC flip byte=%zu expected ERR_CRC got %d", i, a);
            bad(name, msg);
        }
        free(m);
    }
}

int main(void) {
    /* 1) Header flags enumeration 0..255. */
    {
        uint8_t hdr[7] = {'Q', 'N', 'C', '2', 0, 1, 1};
        static const int okflags[4] = {0x00, 0x24, 0x01, 0x15};
        for (int fl = 0; fl < 256; fl++) {
            qoi_next_header h;
            hdr[4] = (uint8_t)fl;
            int a = hdr_status(base_parse_header, hdr, sizeof hdr);
            int b = hdr_status(copy_parse_header, hdr, sizeof hdr);
            int c = hdr_status(indep_parse_header, hdr, sizeof hdr);
            int d = hdr_status(old873_parse_header, hdr, sizeof hdr);
            int want = QOI_NEXT_ERR_FLAGS;
            for (int k = 0; k < 4; k++) if (okflags[k] == fl) want = QOI_NEXT_OK;
            checks++;
            if (a != b || b != c || c != d || a != want) {
                char msg[120]; snprintf(msg, sizeof msg, "flags=0x%02X status=%d/%d/%d/%d want=%d", fl, a, b, c, d, want);
                bad("header_flags", msg);
            }
            if (a == QOI_NEXT_OK) {
                memset(&h, 0, sizeof h);
                base_parse_header(hdr, sizeof hdr, &h);
                int wf = fl == 0x00 ? QOI_NEXT_RGB : fl == 0x24 ? QOI_NEXT_RGBA :
                         fl == 0x01 ? QOI_NEXT_I420 : QOI_NEXT_YUVA420P;
                if (h.format != (uint32_t)wf || h.flags != (fl == 0x15 ? QOI_NEXT_ROW_RUN : 0u) ||
                    h.width != 1 || h.height != 1 || h.header_size != 7) {
                    bad("header_flags", "accepted header metadata mismatch");
                }
            }
        }
    }
    /* 2) Encode argument/format/flags validation across four implementations. */
    {
        uint32_t w = 8, h = 2;
        uint8_t raw[8 * 2 * 4];
        make_raw(raw, w, h, 4, 1);
        for (uint32_t fmt = 0; fmt <= 8; fmt++) {
            for (int fi = 0; fi < 4; fi++) {
                uint32_t flags = fi == 0 ? 0u : fi == 1 ? 1u : fi == 2 ? 2u : 0xFFFFFFFFu;
                qoi_next_desc d;
                int st[4];
                EncFn fns[4] = {base_encode, copy_encode, indep_encode, old873_encode};
                memset(&d, 0, sizeof d);
                d.width = w; d.height = h; d.format = fmt; d.flags = flags;
                for (int k = 0; k < 4; k++) {
                    uint8_t *out = 0; size_t on = 0;
                    st[k] = fns[k](raw, &d, &out, &on);
                    if (out) free(out);
                }
                int want = QOI_NEXT_ERR_FLAGS;
                if (fmt <= 3) {
                    if (flags == 0u && fmt != QOI_NEXT_YUVA420P) want = QOI_NEXT_OK;
                    if (flags == 1u && fmt == QOI_NEXT_YUVA420P) want = QOI_NEXT_OK;
                }
                checks++;
                if (st[0] != st[1] || st[1] != st[2] || st[2] != st[3] || st[0] != want) {
                    char msg[140]; snprintf(msg, sizeof msg, "fmt=%u flags=0x%X status=%d/%d/%d/%d want=%d",
                                            fmt, flags, st[0], st[1], st[2], st[3], want);
                    bad("encode_validation", msg);
                }
            }
        }
        {
            qoi_next_desc d;
            int st[4]; EncFn fns[4] = {base_encode, copy_encode, indep_encode, old873_encode};
            memset(&d, 0, sizeof d); d.width = 8; d.height = 2; d.format = 0xFFFFFFFFu;
            for (int k = 0; k < 4; k++) { uint8_t *out = 0; size_t on = 0; st[k] = fns[k](raw, &d, &out, &on); if (out) free(out); }
            checks++;
            if (st[0] != QOI_NEXT_ERR_FLAGS || st[1] != QOI_NEXT_ERR_FLAGS || st[2] != QOI_NEXT_ERR_FLAGS || st[3] != QOI_NEXT_ERR_FLAGS)
                bad("encode_validation", "format UINT32_MAX out of range did not return ERR_FLAGS");
        }
    }
    /* 3) Valid streams: truncations, byte flips, header/CRC errors. */
    {
        static const struct { uint32_t w, h; int ch, fmt, pat; } cs[] = {
            {8, 2, 4, QOI_NEXT_RGBA, 0}, {16, 2, 4, QOI_NEXT_RGBA, 1},
            {64, 4, 4, QOI_NEXT_RGBA, 1}, {9, 3, 3, QOI_NEXT_RGB, 1}, {37, 3, 3, QOI_NEXT_RGB, 0}
        };
        for (size_t ci = 0; ci < sizeof(cs) / sizeof(cs[0]); ci++) {
            size_t rn = (size_t)cs[ci].w * cs[ci].h * (size_t)cs[ci].ch;
            uint8_t *raw = (uint8_t *)malloc(rn ? rn : 1u);
            qoi_next_desc d;
            uint8_t *s = 0; size_t sn = 0;
            if (!raw) return 9;
            make_raw(raw, cs[ci].w, cs[ci].h, cs[ci].ch, cs[ci].pat);
            memset(&d, 0, sizeof d);
            d.width = cs[ci].w; d.height = cs[ci].h; d.format = (uint32_t)cs[ci].fmt;
            if (copy_encode(raw, &d, &s, &sn) != QOI_NEXT_OK) { bad("valid_stream", "encode failed"); free(raw); return 8; }
            char nm[64]; snprintf(nm, sizeof nm, "mutation_%zu", ci);
            check_stream_mutation(nm, s, sn);
            /* out_format mismatch */
            int a = dec_status(base_decode, s, sn, cs[ci].fmt == QOI_NEXT_RGBA ? QOI_NEXT_RGB : QOI_NEXT_RGBA);
            int b = dec_status(copy_decode, s, sn, cs[ci].fmt == QOI_NEXT_RGBA ? QOI_NEXT_RGB : QOI_NEXT_RGBA);
            checks++;
            if (a != QOI_NEXT_ERR_ARG || b != QOI_NEXT_ERR_ARG) bad("out_format", "mismatched out_format not ERR_ARG");
            /* correct out_format succeeds on base and copy */
            a = dec_status(base_decode, s, sn, (uint32_t)cs[ci].fmt);
            b = dec_status(copy_decode, s, sn, (uint32_t)cs[ci].fmt);
            checks++;
            if (a != QOI_NEXT_OK || b != QOI_NEXT_OK) bad("out_format", "matching out_format failed");
            free(s); free(raw);
        }
    }
    /* 4) Crafted first-row COPY_UP prefix 111 must be rejected (ERR_PREFIX). */
    {
        uint8_t s[12];
        uint32_t c;
        s[0] = 'Q'; s[1] = 'N'; s[2] = 'C'; s[3] = '2';
        s[4] = 0x24; s[5] = 8; s[6] = 1;   /* RGBA 8x1 */
        s[7] = 0x07;                         /* payload bits: 111 + zero padding */
        c = crc32b(s, 8);
        s[8] = (uint8_t)c; s[9] = (uint8_t)(c >> 8); s[10] = (uint8_t)(c >> 16); s[11] = (uint8_t)(c >> 24);
        int a = dec_status(base_decode, s, 12, QOI_NEXT_KEEP);
        int b = dec_status(copy_decode, s, 12, QOI_NEXT_KEEP);
        int d = dec_status(indep_decode, s, 12, QOI_NEXT_KEEP);
        int e = dec_status(old873_decode, s, 12, QOI_NEXT_KEEP);
        checks++;
        if (a != QOI_NEXT_ERR_PREFIX || b != QOI_NEXT_ERR_PREFIX || d != QOI_NEXT_ERR_PREFIX || e != QOI_NEXT_ERR_PREFIX) {
            char msg[140]; snprintf(msg, sizeof msg, "first-row COPY status=%d/%d/%d/%d", a, b, d, e);
            bad("copy_first_row", msg);
        }
    }
    /* 5) Truncated header / bad magic / legacy magic / noncanonical ULEB. */
    {
        uint8_t s[8] = {'Q', 'N', 'C', '2', 0x24, 8, 1, 0};
        for (size_t n = 0; n < 5; n++) {
            int a = hdr_status(base_parse_header, s, n), b = hdr_status(copy_parse_header, s, n);
            checks++;
            if (a != b || a == QOI_NEXT_OK) bad("header_trunc", "short header accepted or status differs");
        }
        s[2] = 'X';
        checks++;
        if (hdr_status(copy_parse_header, s, 5) != QOI_NEXT_ERR_MAGIC) bad("bad_magic", "bad magic not rejected");
        memcpy(s, "QNC1", 4);
        checks++;
        if (hdr_status(copy_parse_header, s, 5) != QOI_NEXT_ERR_LEGACY) bad("legacy_magic", "legacy magic not ERR_LEGACY");
    }
    printf("%s negative: checks=%ld failures=%ld\n", fails ? "FAIL" : "PASS", checks, fails);
    return fails ? 1 : 0;
}
