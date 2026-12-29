/* gate15: check candidate QNC2 header flags for full-res RGBA / YUVA ROW_RUN. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#define QOI_NEXT_IMPLEMENTATION
#include "qoi_next.h"
int main(void) {
    unsigned char rgba[8 * 8 * 4]; unsigned char yuv[8 * 8 + 2 * 4 * 4 + 8 * 8];
    for (int i = 0; i < 8 * 8; i++) { rgba[i*4]= (unsigned char)(i*7); rgba[i*4+1]=(unsigned char)(i*13); rgba[i*4+2]=(unsigned char)(i*29); rgba[i*4+3]=(unsigned char)(i & 1 ? 0 : 255); }
    memset(yuv, 0, sizeof yuv);
    for (int i = 0; i < 8 * 8; i++) yuv[i] = (unsigned char)(i * 3);
    for (int i = 0; i < 4 * 4; i++) { yuv[64 + i] = 100; yuv[80 + i] = 150; }
    for (int i = 0; i < 8 * 8; i++) yuv[64 + 32 + i] = (unsigned char)(i & 1 ? 0 : 255);
    qoi_next_desc d; memset(&d, 0, sizeof d); d.width = 8; d.height = 8; d.format = QOI_NEXT_RGBA;
    unsigned char *s = 0; size_t n = 0; int r = qoi_next_encode(rgba, &d, &s, &n);
    printf("rgba_rc=%d bytes=%zu flags=0x%02X\n", r, n, (r == QOI_NEXT_OK && n > 4) ? s[4] : 0);
    if (s) { unsigned char *out = 0; qoi_next_desc dd; memset(&dd, 0, sizeof dd); int rr = qoi_next_decode(s, n, &dd, QOI_NEXT_RGBA, (void**)&out); printf("rgba_decode_rc=%d roundtrip=%d\n", rr, (rr == QOI_NEXT_OK && out && memcmp(out, rgba, sizeof rgba) == 0) ? 1 : 0); if (out) free(out); free(s); }
    memset(&d, 0, sizeof d); d.width = 8; d.height = 8; d.format = QOI_NEXT_YUVA420P; d.flags = QOI_NEXT_ROW_RUN; s = 0; n = 0;
    r = qoi_next_encode(yuv, &d, &s, &n);
    printf("yuva_rc=%d bytes=%zu flags=0x%02X\n", r, n, (r == QOI_NEXT_OK && n > 4) ? s[4] : 0);
    if (s) { unsigned char *out = 0; qoi_next_desc dd; memset(&dd, 0, sizeof dd); int rr = qoi_next_decode(s, n, &dd, QOI_NEXT_YUVA420P, (void**)&out); printf("yuva_decode_rc=%d roundtrip=%d\n", rr, (rr == QOI_NEXT_OK && out && memcmp(out, yuv, sizeof yuv) == 0) ? 1 : 0); if (out) free(out); free(s); }
    return 0;
}
