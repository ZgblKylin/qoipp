/* Byte-equivalence and round-trip harness: c99ref16 vs c99ref17. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
int ref16_enc(const void *raw, uint32_t w, uint32_t h, uint32_t fmt, uint8_t **out, size_t *n);
int ref17_enc(const void *raw, uint32_t w, uint32_t h, uint32_t fmt, uint8_t **out, size_t *n);
int ref17_dec(const uint8_t *s, size_t n, void **out);
static char *slurp(const char *path, size_t *n)
{
    FILE *f = fopen(path, "rb");
    char *b;
    long sz;
    if (!f) return 0;
    fseek(f, 0, SEEK_END);
    sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    b = (char *)malloc((size_t)sz + 1);
    if (!b) { fclose(f); return 0; }
    if (sz > 0 && fread(b, 1, (size_t)sz, f) != (size_t)sz) { free(b); fclose(f); return 0; }
    fclose(f);
    *n = (size_t)sz;
    return b;
}
static uint32_t fmt_of(const char *s)
{
    if (!strcmp(s, "rgb24")) return 0;
    if (!strcmp(s, "rgba32")) return 1;
    if (!strcmp(s, "i420")) return 2;
    if (!strcmp(s, "yuva420p")) return 3;
    return 99;
}
int main(int argc, char **argv)
{
    int i, items = 0, fail = 0, diff = 0;
    unsigned long long bytes = 0;
    for (i = 1; i < argc; i++) {
        FILE *f = fopen(argv[i], "rb");
        char line[8192];
        int header = 1;
        if (!f) { fprintf(stderr, "open fail %s\n", argv[i]); fail++; continue; }
        while (fgets(line, sizeof line, f)) {
            char *c[12];
            int nc = 0;
            char *q = line;
            size_t len = strlen(line), k;
            while (len && (line[len-1] == '\n' || line[len-1] == '\r')) line[--len] = 0;
            if (!len) continue;
            c[nc++] = q;
            for (k = 0; q[k]; k++) if (q[k] == '\t' && nc < 12) { q[k] = 0; c[nc++] = q + k + 1; }
            if (header) { header = 0; continue; }
            if (nc < 8) continue;
            {
                const char *id = c[0];
                uint32_t w = (uint32_t)strtoul(c[4], 0, 10), h = (uint32_t)strtoul(c[5], 0, 10);
                uint32_t fmt = fmt_of(c[1]);
                size_t rn = 0, n16 = 0, n17 = 0;
                char *raw = slurp(c[6], &rn);
                uint8_t *s16 = 0, *s17 = 0;
                void *dec = 0;
                int r16, r17, rd;
                if (fmt > 3 || !raw) { fail++; free(raw); continue; }
                r16 = ref16_enc(raw, w, h, fmt, &s16, &n16);
                r17 = ref17_enc(raw, w, h, fmt, &s17, &n17);
                rd = r17 == 0 ? ref17_dec(s16 ? s17 : s17, n17, &dec) : -1;
                items++;
                if (r16 != 0 || r17 != 0) { printf("ROW %s %s encfail %d %d\n", argv[i], id, r16, r17); fail++; }
                else if (n16 != n17 || memcmp(s16, s17, n16) != 0) {
                    size_t p = 0;
                    while (p < n16 && p < n17 && s16[p] == s17[p]) p++;
                    printf("DIFF %s %s sizes %zu %zu first %zu\n", argv[i], id, n16, n17, p);
                    diff++;
                } else if (rd != 0 || !dec || memcmp(dec, raw, rn) != 0) {
                    printf("ROW %s %s decodefail %d\n", argv[i], id, rd);
                    fail++;
                } else bytes += n16;
                free(dec); free(s16); free(s17); free(raw);
            }
        }
        fclose(f);
    }
    printf("SUMMARY items=%d failures=%d diffs=%d stream_bytes=%llu\n", items, fail, diff, bytes);
    return (fail || diff) ? 1 : 0;
}
