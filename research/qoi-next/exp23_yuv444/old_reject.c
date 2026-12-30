/* old_reject.c - frozen QNC4 header must reject exp23 444 flags and accept its own. */
#define QOI_NEXT_IMPLEMENTATION
#include "qoi_yuv.h"
#include <stdio.h>
#include <string.h>
int main(void) {
    unsigned fl[8] = { 0x81u, 0x95u, 0x89u, 0x9Du, 0x01u, 0x15u, 0x41u, 0x55u };
    int i, fail = 0;
    for (i = 0; i < 8; i++) {
        unsigned char hd[14] = { 'Q','N','C','4', 0, 0, 4,0,0,0, 4,0,0,0 };
        qoi_next_header h; qoi_next_desc d; void *p = 0; int r, rr;
        unsigned char payload[1] = { 0 };
        hd[4] = (unsigned char)fl[i];
        r = qoi_next_parse_header(hd, sizeof hd, &h);
        rr = qoi_next_decode(hd, sizeof hd, &d, QOI_NEXT_KEEP, &p);
        (void)payload;
        if (i < 4) {
            if (r != QOI_NEXT_ERR_FLAGS || rr == QOI_NEXT_OK) { printf("FAIL old decoder accepted 0x%02X (parse=%d decode=%d)\n", fl[i], r, rr); fail++; }
            else printf("OK old decoder rejects 0x%02X parse=%d decode=%d\n", fl[i], r, rr);
        } else {
            if (r != QOI_NEXT_OK) { printf("FAIL old decoder rejects legacy 0x%02X parse=%d\n", fl[i], r); fail++; }
            else printf("OK old decoder accepts 0x%02X\n", fl[i]);
        }
    }
    return fail ? 1 : 0;
}
