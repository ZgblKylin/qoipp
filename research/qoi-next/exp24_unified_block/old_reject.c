/* old_reject.c - frozen release22 QNC4 decoder must reject the new exp24 RGB/RGBA flags
 * (0x00 / 0x24) and the exp23 16x1 flags, and accept the old 420/422/444 32x1 flags. */
#define QOI_NEXT_IMPLEMENTATION
#include "qoi_yuv.h"
#include <stdio.h>
#include <string.h>
int main(void) {
    unsigned char hd[14] = { 'Q','N','C','4', 0x00, 0, 4,0,0,0, 4,0,0,0 };
    unsigned fl[9] = { 0x00u, 0x24u, 0x01u, 0x15u, 0x41u, 0x55u, 0x81u, 0x95u, 0x89u };
    int i, bad = 0;
    for (i = 0; i < 9; i++) {
        qoi_next_header h; qoi_next_desc d; void *p = 0;
        size_t sn; unsigned char stream[128];
        int pr, dr;
        hd[4] = (unsigned char)fl[i];
        pr = qoi_next_parse_header(hd, sizeof hd, &h);
        memset(stream, 0, sizeof stream);
        memcpy(stream, hd, sizeof hd);
        sn = 14;
        /* attempt decode of an empty-body stream: old must fail for both flags and grammar */
        dr = qoi_next_decode(stream, sn, &d, QOI_NEXT_KEEP, &p);
        printf("flags=0x%02X parse=%d decode=%d\n", fl[i], pr, dr);
        if (fl[i] == 0x00u || fl[i] == 0x24u || fl[i] == 0x81u || fl[i] == 0x95u || fl[i] == 0x89u) { if (pr == 0) bad++; }
        else { if (pr == 4) bad++; }
    }
    printf("%s\n", bad ? "OLD_REJECT_FAIL" : "OLD_REJECT_OK");
    return bad ? 1 : 0;
}
