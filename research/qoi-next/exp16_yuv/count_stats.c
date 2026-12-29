/* EX16 mode counters over manifests (counting build only; never for timing). */
#define EX16_COUNTERS 1
#include "ex16_yuv.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *read_file(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb");
    char *buf; long sz;
    if (!f) return 0;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return 0; }
    sz = ftell(f);
    if (sz < 0 || fseek(f, 0, SEEK_SET) != 0) { fclose(f); return 0; }
    buf = (char *)malloc((size_t)sz + 1u);
    if (!buf) { fclose(f); return 0; }
    if (sz > 0 && fread(buf, 1, (size_t)sz, f) != (size_t)sz) { free(buf); fclose(f); return 0; }
    fclose(f); *n = (size_t)sz; return buf;
}

static int run_manifest(const char *path, unsigned long long *bytes, unsigned *items) {
    FILE *f = fopen(path, "rb");
    char line[4096];
    int header_done = 0;
    if (!f) return 1;
    while (fgets(line, sizeof line, f)) {
        char *cols[16]; int nc = 0, i; char *p = line; size_t len = strlen(line);
        while (len && (line[len - 1] == '\n' || line[len - 1] == '\r')) line[--len] = 0;
        if (!len) continue;
        cols[nc++] = p;
        for (i = 0; p[i]; i++) if (p[i] == '\t' && nc < 16) { p[i] = 0; cols[nc++] = p + i + 1; }
        if (!header_done) { header_done = 1; continue; }
        if (nc < 7) continue;
        {
            const char *layout = cols[1];
            uint32_t w = (uint32_t)strtoul(cols[4], 0, 10), h = (uint32_t)strtoul(cols[5], 0, 10);
            size_t raw_n = 0, sn = 0;
            char *raw = read_file(cols[6], &raw_n);
            uint8_t *st = 0;
            int fmt = strcmp(layout, "yuva420p") == 0 ? EX16_FMT_YUVA420P : EX16_FMT_I420;
            if (!raw) continue;
            if (ex16_yuv_encode((const uint8_t *)raw, w, h, fmt, &st, &sn) == EX16_OK) { *bytes += sn; (*items)++; }
            free(st); free(raw);
        }
    }
    fclose(f);
    return 0;
}

int main(int argc, char **argv) {
    int i;
    unsigned long long bytes = 0;
    unsigned items = 0;
    for (i = 1; i < argc; i++) run_manifest(argv[i], &bytes, &items);
    printf("{\"items\":%u,\"stream_bytes\":%llu,\"counters\":[", items, bytes);
    for (i = 0; i < 128; i++) printf("%s%llu", i ? "," : "", (unsigned long long)ex16_stat[i]);
    printf("]}\n");
    return 0;
}
