/* wide22 derived 4:2:2 verification runner (verification only, no timing).
 * Full QNC4 encode->decode round-trip over derived i422/yuva422p manifests.
 * Uses the frozen research/qoi-next/c99ref21_yuv/qoi_yuv.h
 * (SHA-256 553f4bb6d868e0b4013e16e4effb256e24ff257289cf1784df06066c5cf250b3, QNC4 magic).
 * Reads manifests under ignored bin/qoi-next-research/build-c99ref21-yuv/derived/manifests/
 * and writes a per-item TSV. Does not modify the frozen header.
 * Usage:
 *   derived_runner --manifest TSV --layout i422|yuva422p --out TSV
 */
#define _POSIX_C_SOURCE 200809L
#define QOI_NEXT_IMPLEMENTATION
#include "qoi_yuv.h"
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

static uint32_t rd32le(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static int split_tab(char *line, char **fields, int max_fields) {
    int n = 0;
    char *p = line;
    if (!line) return 0;
    for (;;) {
        if (n >= max_fields) return -1;
        fields[n++] = p;
        {
            char *t = strchr(p, '\t');
            if (!t) break;
            *t = '\0';
            p = t + 1;
        }
    }
    {
        char *last = fields[n - 1];
        size_t len = strlen(last);
        while (len > 0 && (last[len - 1] == '\n' || last[len - 1] == '\r')) last[--len] = '\0';
    }
    return n;
}
static int find_col(char **fields, int n, const char *name) {
    int i;
    for (i = 0; i < n; ++i) if (strcmp(fields[i], name) == 0) return i;
    return -1;
}
static int parse_u64(const char *s, uint64_t *out, uint64_t maxv) {
    char *end = NULL;
    unsigned long long v;
    if (!s || !*s) return 0;
    errno = 0;
    v = strtoull(s, &end, 10);
    if (errno != 0 || end == s || *end != '\0' || (uint64_t)v > maxv) return 0;
    *out = (uint64_t)v;
    return 1;
}
static int layout_fmt(const char *s, uint32_t *fmt) {
    if (strcmp(s, "i422") == 0) { *fmt = QOI_NEXT_I422; return 1; }
    if (strcmp(s, "yuva422p") == 0) { *fmt = QOI_NEXT_YUVA422P; return 1; }
    return 0;
}
static uint64_t yuv_raw_size(uint32_t fmt, uint32_t w, uint32_t h) {
    uint64_t cw = ((uint64_t)w + 1u) / 2u;
    uint64_t ch = (fmt == QOI_NEXT_I420 || fmt == QOI_NEXT_YUVA420P) ? ((uint64_t)h + 1u) / 2u : (uint64_t)h;
    uint64_t n = (uint64_t)w * h + 2u * cw * ch;
    if (fmt == QOI_NEXT_YUVA420P || fmt == QOI_NEXT_YUVA422P) n += (uint64_t)w * h;
    return n;
}
static int qnc4_header_ok(const uint8_t *s, size_t n, uint32_t w, uint32_t h, uint32_t fmt) {
    unsigned want = fmt == QOI_NEXT_I422 ? 0x41u : 0x55u;
    if (!s || n < 14u) return 0;
    if (memcmp(s, "QNC4", 4) != 0) return 0;
    if (s[4] != (uint8_t)want || s[5] != 0u) return 0;
    if (rd32le(s + 6) != w || rd32le(s + 10) != h) return 0;
    return 1;
}
static uint8_t *read_raw(const char *path, size_t expected) {
    struct stat st;
    FILE *f;
    uint8_t *buf;
    size_t got;
    if (stat(path, &st) != 0) {
        fprintf(stderr, "stat failed %s: %s\n", path, strerror(errno));
        return NULL;
    }
    if (!S_ISREG(st.st_mode)) {
        fprintf(stderr, "not a regular file: %s\n", path);
        return NULL;
    }
    if ((size_t)st.st_size != expected) {
        fprintf(stderr, "size mismatch %s: %zu != %zu\n", path, (size_t)st.st_size, expected);
        return NULL;
    }
    f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "open failed %s: %s\n", path, strerror(errno));
        return NULL;
    }
    buf = (uint8_t *)malloc(expected ? expected : 1u);
    if (!buf) { fclose(f); fprintf(stderr, "out of memory reading %s\n", path); exit(2); }
    got = fread(buf, 1, expected, f);
    if (got != expected) {
        fprintf(stderr, "short read %s: %zu/%zu\n", path, got, expected);
        free(buf); fclose(f); return NULL;
    }
    fclose(f);
    return buf;
}
static void sanitize_field(char *dst, size_t cap, const char *src) {
    size_t i = 0;
    if (!src) src = "";
    while (*src && i + 1u < cap) {
        char c = *src++;
        if (c == '\t' || c == '\n' || c == '\r') c = ' ';
        dst[i++] = c;
    }
    dst[i] = '\0';
}

int main(int argc, char **argv) {
    const char *manifest_path = NULL, *out_path = NULL, *layout = NULL;
    uint32_t fmt = 0;
    FILE *mf = NULL, *of = NULL;
    char *line = NULL;
    size_t linecap = 0;
    ssize_t linelen;
    char *hfields[32];
    int header_fields_n = 0;
    int c_id = -1, c_layout = -1, c_category = -1, c_width = -1, c_height = -1, c_path = -1, c_bytes = -1;
    unsigned long long total_items = 0, total_failures = 0, total_raw = 0, total_stream = 0, total_pixels = 0;
    int argi;
    time_t t_start = time(NULL);

    for (argi = 1; argi < argc; ++argi) {
        const char *a = argv[argi];
        const char *v = (argi + 1 < argc) ? argv[argi + 1] : NULL;
        if (strcmp(a, "--manifest") == 0 && v) { manifest_path = v; ++argi; }
        else if (strcmp(a, "--layout") == 0 && v) { layout = v; ++argi; }
        else if (strcmp(a, "--out") == 0 && v) { out_path = v; ++argi; }
        else if (strcmp(a, "--help") == 0) {
            printf("usage: derived_runner --manifest TSV --layout i422|yuva422p --out TSV\n");
            return 0;
        } else {
            fprintf(stderr, "unknown argument or missing value: %s\n", a);
            return 2;
        }
    }
    if (!manifest_path || !out_path || !layout) {
        fprintf(stderr, "need --manifest --layout --out\n");
        return 2;
    }
    if (!layout_fmt(layout, &fmt)) {
        fprintf(stderr, "unsupported derived layout %s (expected i422|yuva422p)\n", layout);
        return 2;
    }
    mf = fopen(manifest_path, "r");
    if (!mf) { fprintf(stderr, "cannot open manifest %s: %s\n", manifest_path, strerror(errno)); return 2; }
    linelen = getline(&line, &linecap, mf);
    if (linelen <= 0) { fprintf(stderr, "empty manifest %s\n", manifest_path); return 2; }
    header_fields_n = split_tab(line, hfields, 32);
    if (header_fields_n <= 0) { fprintf(stderr, "bad manifest header\n"); return 2; }
    c_id = find_col(hfields, header_fields_n, "id");
    c_layout = find_col(hfields, header_fields_n, "layout");
    c_category = find_col(hfields, header_fields_n, "category");
    c_width = find_col(hfields, header_fields_n, "width");
    c_height = find_col(hfields, header_fields_n, "height");
    c_path = find_col(hfields, header_fields_n, "raw_path");
    c_bytes = find_col(hfields, header_fields_n, "raw_bytes");
    if (c_id < 0 || c_layout < 0 || c_category < 0 || c_width < 0 || c_height < 0 || c_path < 0 || c_bytes < 0) {
        fprintf(stderr, "manifest header missing required columns\n");
        return 2;
    }
    of = fopen(out_path, "w");
    if (!of) { fprintf(stderr, "cannot open output %s: %s\n", out_path, strerror(errno)); return 2; }
    if (fprintf(of, "layout\tid\tcategory\twidth\theight\traw_bytes\tstream_bytes\tmagic\tflags\tencode_rc\tdecode_rc\tdecoded_bytes\troundtrip_ok\theader_ok\terror\n") < 0) {
        fprintf(stderr, "output write failed\n"); return 2;
    }

    while ((linelen = getline(&line, &linecap, mf)) > 0) {
        char *f[32];
        int nf = split_tab(line, f, 32);
        char *id, *lay_s, *cat, *path;
        uint64_t w64 = 0, h64 = 0, b64 = 0;
        uint32_t w, h;
        size_t raw_bytes, expect_size;
        uint8_t *raw = NULL;
        uint8_t *stream = NULL;
        void *dec = NULL;
        size_t sn = 0, dn = 0;
        int erc = -1, drc = -1;
        int rt_ok = 0, header_ok = 0;
        char err[160];
        char cat_s[256];
        char magic[8], flags_s[16];
        qoi_next_desc d, dd;
        err[0] = '\0';
        magic[0] = '-'; magic[1] = '\0';
        flags_s[0] = '-'; flags_s[1] = '\0';

        if (nf <= 0 || nf <= c_id || nf <= c_layout || nf <= c_category || nf <= c_width ||
            nf <= c_height || nf <= c_path || nf <= c_bytes) {
            fprintf(stderr, "bad manifest row at item %llu\n", total_items + 1u);
            return 2;
        }
        id = f[c_id]; lay_s = f[c_layout]; cat = f[c_category]; path = f[c_path];
        if (strcmp(lay_s, layout) != 0) {
            fprintf(stderr, "manifest layout %s != --layout %s (id=%s)\n", lay_s, layout, id);
            return 2;
        }
        if (!parse_u64(f[c_width], &w64, UINT32_MAX) || !parse_u64(f[c_height], &h64, UINT32_MAX) ||
            !parse_u64(f[c_bytes], &b64, SIZE_MAX)) {
            fprintf(stderr, "bad numeric field in manifest row id=%s\n", id);
            return 2;
        }
        w = (uint32_t)w64; h = (uint32_t)h64; raw_bytes = (size_t)b64;
        expect_size = (size_t)yuv_raw_size(fmt, w, h);
        if (expect_size != raw_bytes) {
            fprintf(stderr, "manifest raw_bytes mismatch id=%s: %zu vs expected %zu for %ux%u %s\n",
                    id, raw_bytes, expect_size, w, h, lay_s);
            return 2;
        }
        raw = read_raw(path, raw_bytes);
        if (!raw) {
            fprintf(stderr, "raw read/size failed %s (expected %zu)\n", path, raw_bytes);
            return 2;
        }
        memset(&d, 0, sizeof d);
        d.width = w;
        d.height = h;
        d.format = fmt;
        erc = qoi_next_encode(raw, &d, &stream, &sn);
        if (stream && sn >= 4u) {
            memcpy(magic, stream, 4u);
            magic[4] = '\0';
        }
        if (stream && sn >= 5u) snprintf(flags_s, sizeof flags_s, "0x%02x", (unsigned)stream[4]);
        header_ok = (erc == QOI_NEXT_OK && stream && sn >= 14u && qnc4_header_ok(stream, sn, w, h, fmt));
        if (erc == QOI_NEXT_OK && stream && sn > 0u) {
            memset(&dd, 0, sizeof dd);
            drc = qoi_next_decode(stream, sn, &dd, QOI_NEXT_KEEP, &dec);
            if (drc == QOI_NEXT_OK && dec) {
                dn = (size_t)raw_bytes;
                rt_ok = (dd.width == w && dd.height == h && dd.format == fmt &&
                         memcmp(dec, raw, raw_bytes) == 0);
            } else {
                dn = 0;
                snprintf(err, sizeof err, "decode_failed rc=%d", drc);
            }
        } else if (!err[0]) {
            snprintf(err, sizeof err, "encode_failed rc=%d sn=%zu", erc, sn);
        }
        if (!rt_ok || !header_ok) {
            if (!err[0]) {
                if (!header_ok) snprintf(err, sizeof err, "qnc4_header_mismatch");
                else snprintf(err, sizeof err, "roundtrip_mismatch");
            }
            ++total_failures;
            fprintf(stderr, "FAIL layout=%s id=%s stream_bytes=%zu err=%s\n", lay_s, id, sn, err);
        }
        if (erc == QOI_NEXT_OK && sn > 0u) total_stream += (unsigned long long)sn;
        total_raw += (unsigned long long)raw_bytes;
        total_pixels += (unsigned long long)w * (unsigned long long)h;
        sanitize_field(cat_s, sizeof cat_s, cat);
        if (fprintf(of, "%s\t%s\t%s\t%u\t%u\t%zu\t%zu\t%s\t%s\t%d\t%d\t%zu\t%d\t%d\t%s\n",
                    lay_s, id, cat_s, w, h, raw_bytes, sn, magic, flags_s,
                    erc, drc, dn, rt_ok, header_ok, err) < 0) {
            fprintf(stderr, "output write failed\n");
            return 2;
        }
        free(dec);
        free(stream);
        free(raw);
        ++total_items;
        if ((total_items % 50u) == 0u) {
            fprintf(stderr, "[%s] processed %llu items, failures=%llu, raw_bytes=%llu, elapsed=%lds\n",
                    layout, total_items, total_failures, total_raw, (long)(time(NULL) - t_start));
        }
    }
    fclose(of);
    fclose(mf);
    free(line);
    fprintf(stderr, "SUMMARY layout=%s items=%llu failures=%llu raw_bytes=%llu stream_bytes=%llu pixels=%llu elapsed=%lds\n",
            layout, total_items, total_failures, total_raw, total_stream, total_pixels,
            (long)(time(NULL) - t_start));
    return total_failures == 0 ? 0 : 1;
}
