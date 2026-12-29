/* Real-stream round-trip check for EX16 YUV over perf14 manifests. */
#include "ex16_yuv.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *read_file(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb");
    char *buf;
    long sz;
    if (!f) return 0;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return 0; }
    sz = ftell(f);
    if (sz < 0) { fclose(f); return 0; }
    if (fseek(f, 0, SEEK_SET) != 0) { fclose(f); return 0; }
    buf = (char *)malloc((size_t)sz + 1u);
    if (!buf) { fclose(f); return 0; }
    if (sz > 0 && fread(buf, 1, (size_t)sz, f) != (size_t)sz) { free(buf); fclose(f); return 0; }
    fclose(f);
    *n = (size_t)sz;
    return buf;
}

static int check_manifest(const char *path, int verbose, unsigned long long *bytes_out, unsigned *items_out) {
    FILE *f = fopen(path, "rb");
    char line[4096];
    int header_done = 0, fail = 0;
    if (!f) { printf("cannot open manifest %s\n", path); return 1; }
    while (fgets(line, sizeof line, f)) {
        char *cols[16];
        int nc = 0, i;
        char *p = line;
        size_t len = strlen(line);
        while (len && (line[len - 1] == '\n' || line[len - 1] == '\r')) line[--len] = 0;
        if (!len) continue;
        cols[nc++] = p;
        for (i = 0; p[i]; i++) if (p[i] == '\t' && nc < 16) { p[i] = 0; cols[nc++] = p + i + 1; }
        if (!header_done) { header_done = 1; continue; }
        if (nc < 7) continue;
        {
            const char *id = cols[0], *layout = cols[1];
            uint32_t w = (uint32_t)strtoul(cols[4], 0, 10), h = (uint32_t)strtoul(cols[5], 0, 10);
            const char *raw_path = cols[6];
            size_t raw_n = 0, sn = 0, dn = 0;
            char *raw = read_file(raw_path, &raw_n);
            uint8_t *stream = 0, *dec = 0;
            uint32_t dw = 0, dh = 0;
            int dfmt = -1, fmt = strcmp(layout, "yuva420p") == 0 ? EX16_FMT_YUVA420P : EX16_FMT_I420;
            int r;
            if (!raw) { printf("cannot read raw %s\n", raw_path); fail++; continue; }
            if (raw_n != ex16_yuv_raw_size(w, h, fmt)) { printf("%s: raw size mismatch\n", id); fail++; free(raw); continue; }
            r = ex16_yuv_encode((const uint8_t *)raw, w, h, fmt, &stream, &sn);
            if (r != EX16_OK) { printf("%s: encode r=%d\n", id, r); fail++; free(raw); continue; }
            r = ex16_yuv_decode(stream, sn, &dw, &dh, &dfmt, &dec, &dn);
            if (r != EX16_OK || dw != w || dh != h || dfmt != fmt || dn != raw_n || memcmp(raw, dec, raw_n) != 0) {
                printf("%s: decode/mismatch r=%d dw=%u dh=%u dn=%zu\n", id, r, dw, dh, dn); fail++;
            } else {
                *bytes_out += (unsigned long long)sn;
                (*items_out)++;
                if (verbose) printf("%s\t%u\t%u\t%zu\t%zu\n", id, w, h, raw_n, sn);
            }
            free(dec); free(stream); free(raw);
        }
    }
    fclose(f);
    return fail;
}

int main(int argc, char **argv) {
    int verbose = 0, i, fail = 0;
    unsigned long long bytes = 0;
    unsigned items = 0;
    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-v") == 0) { verbose = 1; continue; }
        fail += check_manifest(argv[i], verbose, &bytes, &items);
    }
    printf("real_ok=%u failures=%d stream_bytes=%llu\n", items, fail, bytes);
    return fail ? 1 : 0;
}
