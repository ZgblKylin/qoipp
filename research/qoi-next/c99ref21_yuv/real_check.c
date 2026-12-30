/* Manifest encode->decode round-trip for c99ref21_yuv (I420/YUVA420P/I422/YUVA422P). */
#define QOI_NEXT_IMPLEMENTATION
#include "qoi_yuv.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *slurp(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb");
    char *b;
    long sz;
    if (!f) return 0;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return 0; }
    sz = ftell(f);
    if (sz < 0 || fseek(f, 0, SEEK_SET) != 0) { fclose(f); return 0; }
    b = (char *)malloc((size_t)sz + 1u);
    if (!b) { fclose(f); return 0; }
    if (sz > 0 && fread(b, 1, (size_t)sz, f) != (size_t)sz) { free(b); fclose(f); return 0; }
    fclose(f);
    *n = (size_t)sz;
    return b;
}
static uint32_t fmt_of(const char *layout) {
    if (!strcmp(layout, "i420")) return QOI_NEXT_I420;
    if (!strcmp(layout, "yuva420p")) return QOI_NEXT_YUVA420P;
    if (!strcmp(layout, "i422")) return QOI_NEXT_I422;
    if (!strcmp(layout, "yuva422p")) return QOI_NEXT_YUVA422P;
    return 99u;
}
static size_t raw_size(uint32_t f, uint32_t w, uint32_t h) {
    uint64_t cw = ((uint64_t)w + 1) / 2, ch = (f == QOI_NEXT_I420 || f == QOI_NEXT_YUVA420P) ?
        ((uint64_t)h + 1) / 2 : h;
    int alpha = f == QOI_NEXT_YUVA420P || f == QOI_NEXT_YUVA422P;
    return (size_t)((uint64_t)w * h + 2 * cw * ch + (alpha ? (uint64_t)w * h : 0));
}
int main(int argc, char **argv) {
    int i, failures = 0, items = 0;
    unsigned long long bytes = 0;
    if (argc < 2) { fprintf(stderr, "usage: real_check MANIFEST...\n"); return 2; }
    for (i = 1; i < argc; i++) {
        FILE *f = fopen(argv[i], "rb");
        char line[8192];
        int header = 1;
        if (!f) { fprintf(stderr, "cannot open %s\n", argv[i]); failures++; continue; }
        while (fgets(line, sizeof line, f)) {
            char *c[12];
            int nc = 0;
            char *q = line;
            size_t len = strlen(line);
            while (len && (line[len - 1] == '\n' || line[len - 1] == '\r')) line[--len] = 0;
            if (!len) continue;
            c[nc++] = q;
            { size_t k; for (k = 0; q[k]; k++) if (q[k] == '\t' && nc < 12) { q[k] = 0; c[nc++] = q + k + 1; } }
            if (header) { header = 0; continue; }
            if (nc < 8) continue;
            {
                const char *id = c[0], *layout = c[1];
                uint32_t w = (uint32_t)strtoul(c[4], 0, 10), h = (uint32_t)strtoul(c[5], 0, 10);
                uint32_t fmt = fmt_of(layout);
                size_t rn = 0, sn = 0, esz;
                char *raw;
                uint8_t *stream = 0;
                void *dec = 0;
                qoi_next_desc d, dd;
                int r;
                if (fmt > 5u) { continue; }
                esz = raw_size(fmt, w, h);
                raw = slurp(c[6], &rn);
                if (!raw || rn != esz) {
                    fprintf(stderr, "%s: raw read/size fail (%zu vs %zu)\n", id, rn, esz);
                    failures++;
                    free(raw);
                    continue;
                }
                memset(&d, 0, sizeof d);
                d.width = w;
                d.height = h;
                d.format = fmt;
                r = qoi_next_encode(raw, &d, &stream, &sn);
                if (r != QOI_NEXT_OK) {
                    fprintf(stderr, "%s: encode r=%d\n", id, r);
                    failures++;
                    free(raw);
                    continue;
                }
                memset(&dd, 0, sizeof dd);
                r = qoi_next_decode(stream, sn, &dd, QOI_NEXT_KEEP, &dec);
                if (r != QOI_NEXT_OK || dd.width != w || dd.height != h || dd.format != fmt ||
                    memcmp(raw, dec, esz) != 0) {
                    fprintf(stderr, "%s: decode/mismatch r=%d\n", id, r);
                    failures++;
                } else {
                    printf("ROW,%s,%s,%s,%u,%u,%zu,%zu\n", argv[i], id, layout, w, h, rn, sn);
                    bytes += sn;
                    items++;
                }
                free(dec);
                free(stream);
                free(raw);
            }
        }
        fclose(f);
    }
    printf("SUMMARY items=%d failures=%d stream_bytes=%llu\n", items, failures, bytes);
    return failures ? 1 : 0;
}
