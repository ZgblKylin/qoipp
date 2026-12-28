/* Print detailed parse/decode status of one stream for all four implementations. */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include "../../c99ref12/qoi_next.h"
int base_encode(const void*, const qoi_next_desc*, uint8_t**, size_t*);
int base_decode(const uint8_t*, size_t, qoi_next_desc*, uint32_t, void**);
int base_parse_header(const uint8_t*, size_t, qoi_next_header*);
int copy_decode(const uint8_t*, size_t, qoi_next_desc*, uint32_t, void**);
int copy_parse_header(const uint8_t*, size_t, qoi_next_header*);
int indep_decode(const uint8_t*, size_t, qoi_next_desc*, uint32_t, void**);
int indep_parse_header(const uint8_t*, size_t, qoi_next_header*);
int old873_decode(const uint8_t*, size_t, qoi_next_desc*, uint32_t, void**);
int old873_parse_header(const uint8_t*, size_t, qoi_next_header*);
int main(int argc, char **argv) {
    FILE *f; long n; uint8_t *s; qoi_next_header h; qoi_next_desc d; void *o = 0;
    int pb, pc, pi, po, db, dc, di, doo;
    if (argc != 2) return 2;
    f = fopen(argv[1], "rb");
    if (!f) return 3;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return 3; }
    n = ftell(f);
    if (n < 0) { fclose(f); return 3; }
    rewind(f);
    s = (uint8_t *)malloc((size_t)n ? (size_t)n : 1u);
    if (!s) { fclose(f); return 3; }
    if (n && fread(s, 1, (size_t)n, f) != (size_t)n) { free(s); fclose(f); return 3; }
    fclose(f);
    memset(&h, 0, sizeof h);
    pb = base_parse_header(s, (size_t)n, &h);
    memset(&h, 0, sizeof h);
    pc = copy_parse_header(s, (size_t)n, &h);
    memset(&h, 0, sizeof h);
    pi = indep_parse_header(s, (size_t)n, &h);
    memset(&h, 0, sizeof h);
    po = old873_parse_header(s, (size_t)n, &h);
    memset(&d, 0, sizeof d); o = 0;
    db = base_decode(s, (size_t)n, &d, QOI_NEXT_KEEP, &o); if (o) free(o);
    memset(&d, 0, sizeof d); o = 0;
    dc = copy_decode(s, (size_t)n, &d, QOI_NEXT_KEEP, &o); if (o) free(o);
    memset(&d, 0, sizeof d); o = 0;
    di = indep_decode(s, (size_t)n, &d, QOI_NEXT_KEEP, &o); if (o) free(o);
    memset(&d, 0, sizeof d); o = 0;
    doo = old873_decode(s, (size_t)n, &d, QOI_NEXT_KEEP, &o); if (o) free(o);
    printf("parse base=%d copy=%d indep=%d old873=%d decode base=%d copy=%d indep=%d old873=%d\n",
           pb, pc, pi, po, db, dc, di, doo);
    free(s);
    return 0;
}
