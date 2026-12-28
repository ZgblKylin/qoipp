/* Independent flags/encode/decode probe for round14 verification (header selected by -I). */
#define QOI_NEXT_IMPLEMENTATION
#include "qoi_next.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(int argc, char **argv) {
    if (argc < 2) return 2;
    if (!strcmp(argv[1], "header")) {
        for (unsigned f = 0; f < 256u; f++) {
            uint8_t h[7] = {'Q','N','C','2',(uint8_t)f,1,1};
            qoi_next_header hd; memset(&hd, 0, sizeof hd);
            int r = qoi_next_parse_header(h, 7, &hd);
            printf("%u,%d,%u,%u,%u,%u,%zu\n", f, r, r == 0 ? hd.width : 0u, r == 0 ? hd.height : 0u,
                   r == 0 ? hd.format : 0u, r == 0 ? hd.flags : 0u, r == 0 ? hd.header_size : (size_t)0);
        }
        return 0;
    }
    if (!strcmp(argv[1], "decode_hdr")) {
        for (unsigned f = 0; f < 256u; f++) {
            uint8_t h[7] = {'Q','N','C','2',(uint8_t)f,1,1};
            qoi_next_desc d; void *out = (void *)1; memset(&d, 0xA5, sizeof d);
            int r = qoi_next_decode(h, 7, &d, QOI_NEXT_KEEP, &out);
            int dzero = 1; const unsigned char *db = (const unsigned char *)&d;
            for (size_t i = 0; i < sizeof d; i++) if (db[i]) dzero = 0;
            printf("%u,%d,%d,%d,%u,%u\n", f, r, out == 0, dzero, d.format, d.flags);
        }
        return 0;
    }
    if (!strcmp(argv[1], "encode_matrix")) {
        uint8_t raw[1024]; memset(raw, 0, sizeof raw);
        for (unsigned fmt = 0; fmt < 8u; fmt++) {
            for (unsigned fl = 0; fl < 3u; fl++) {
                qoi_next_desc d; memset(&d, 0, sizeof d);
                d.width = 2; d.height = 1; d.format = fmt; d.flags = fl;
                uint8_t *os = (uint8_t *)1; size_t on = 12345;
                int r = qoi_next_encode(raw, &d, &os, &on);
                printf("%u,%u,%d,%zu\n", fmt, fl, r, r == 0 ? on : (size_t)0);
                if (r == 0) free(os);
            }
        }
        return 0;
    }
    return 2;
}
