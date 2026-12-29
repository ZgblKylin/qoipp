/* ablate_run.c - encode+roundtrip all 14 perf14 manifests (762 items) with the
 * header selected by -DQN_HEADER=\"...\", printing per-item CSV and totals. */
#define QOI_NEXT_IMPLEMENTATION
#include QN_HEADER
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *MANIFESTS[14] = {
    "i420_strat", "i420_full320", "yuva_strat", "yuva_full119", "bear_i420", "bear_yuva",
    "new4_i420", "new4_yuva", "rgb_strat", "rgb_full59", "rgba_strat", "rgba_full148",
    "bear_rgba", "new4_rgba"
};
static unsigned char *slurp(const char *path, size_t *out_n) {
    FILE *f = fopen(path, "rb"); long sz; unsigned char *b;
    if (!f) return 0;
    if (fseek(f, 0, SEEK_END)) { fclose(f); return 0; }
    sz = ftell(f); if (sz < 0) { fclose(f); return 0; }
    rewind(f);
    b = (unsigned char *)malloc((size_t)sz + 1u);
    if (!b) { fclose(f); return 0; }
    if (sz > 0 && fread(b, 1, (size_t)sz, f) != (size_t)sz) { free(b); fclose(f); return 0; }
    fclose(f); *out_n = (size_t)sz; return b;
}
static uint32_t fmt_of(const char *layout) {
    if (!strcmp(layout, "rgb24")) return QOI_NEXT_RGB;
    if (!strcmp(layout, "rgba32")) return QOI_NEXT_RGBA;
    if (!strcmp(layout, "i420")) return QOI_NEXT_I420;
    if (!strcmp(layout, "yuva420p")) return QOI_NEXT_YUVA420P;
    return 99u;
}
int main(int argc, char **argv) {
    FILE *out = argc > 1 ? fopen(argv[1], "w") : stdout;
    unsigned long long items = 0, bad = 0, total_raw = 0, total_stream = 0;
    int mi;
    if (!out) { perror("out"); return 2; }
    fprintf(out, "manifest,id,layout,width,height,raw_bytes,stream_bytes,rt_ok\n");
    for (mi = 0; mi < 14; mi++) {
        char path[512], line[8192]; FILE *f; int header = 1; unsigned long long m_items = 0, m_raw = 0, m_stream = 0, m_bad = 0;
        snprintf(path, sizeof path, "research/qoi-next/perf14/manifests/%s.tsv", MANIFESTS[mi]);
        f = fopen(path, "rb");
        if (!f) { fprintf(stderr, "cannot open %s\n", path); return 2; }
        while (fgets(line, sizeof line, f)) {
            char *cols[12]; int nc = 0; char *q = line; size_t len = strlen(line);
            while (len && (line[len - 1] == '\n' || line[len - 1] == '\r')) line[--len] = 0;
            if (!len) continue;
            cols[nc++] = q;
            while (*q) { if (*q == '\t' && nc < 12) { *q = 0; cols[nc++] = q + 1; } q++; }
            if (header) { header = 0; continue; }
            if (nc < 9) continue;
            {
                uint32_t w = (uint32_t)strtoul(cols[4], 0, 10), h = (uint32_t)strtoul(cols[5], 0, 10), fmt = fmt_of(cols[1]);
                size_t raw_n = 0, stream_n = 0; unsigned char *raw = slurp(cols[6], &raw_n);
                uint8_t *stream = 0; void *dec = 0; qoi_next_desc d, dd; int r, rt = 0;
                if (!raw) { fprintf(stderr, "cannot read %s\n", cols[6]); m_bad++; bad++; continue; }
                memset(&d, 0, sizeof d); d.width = w; d.height = h; d.format = fmt;
                r = qoi_next_encode(raw, &d, &stream, &stream_n);
                if (r == QOI_NEXT_OK) {
                    memset(&dd, 0, sizeof dd);
                    r = qoi_next_decode(stream, stream_n, &dd, QOI_NEXT_KEEP, &dec);
                    rt = (r == QOI_NEXT_OK && dd.width == w && dd.height == h && dd.format == fmt && memcmp(raw, dec, raw_n) == 0);
                }
                if (!rt) { m_bad++; bad++; fprintf(stderr, "FAIL %s %s r=%d\n", MANIFESTS[mi], cols[0], r); }
                fprintf(out, "%s,%s,%s,%u,%u,%zu,%zu,%d\n", MANIFESTS[mi], cols[0], cols[1], w, h, raw_n, stream_n, rt);
                m_items++; items++; m_raw += raw_n; m_stream += stream_n; total_raw += raw_n; total_stream += stream_n;
                free(stream); free(dec); free(raw);
            }
        }
        fclose(f);
        fprintf(stderr, "%-12s items=%llu raw=%llu stream=%llu bad=%llu\n", MANIFESTS[mi], m_items, m_raw, m_stream, m_bad);
    }
    if (out != stdout) fclose(out);
    fprintf(stderr, "TOTAL items=%llu raw=%llu stream=%llu bad=%llu\n", items, total_raw, total_stream, bad);
    return bad ? 1 : 0;
}