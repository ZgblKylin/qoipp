/* Upstream qoy.h C plugin, pure QOY_FORMAT_YCBCR420A path. Bench-only. */
#include "perf_plugin.h"
#define QOY_NO_STDIO
#define QOY_IMPLEMENTATION
#include "qoy.h"
#include <stdlib.h>
#include <string.h>
static int qoy_channels(int fmt) { return fmt == P13_FMT_I420 ? 3 : (fmt == P13_FMT_YUVA420P ? 4 : 0); }
int p13_mask(void) { return (1 << P13_FMT_I420) | (1 << P13_FMT_YUVA420P) | (1 << (P13_FMT_I420 + 4)) | (1 << (P13_FMT_YUVA420P + 4)); }
const char *p13_name(void) { return "qoy_c"; }
const char *p13_info(void) { return "third_party/qoy.h C implementation; qoy_encode/qoy_decode pure QOY_FORMAT_YCBCR420A (no RGB conversion); planar->native block layout prepared once outside timing; QOY malloc/free"; }
int p13_prepare(const uint8_t *raw, size_t raw_size, uint32_t width, uint32_t height, int fmt,
                uint8_t **out, size_t *out_size) {
    uint32_t cw, ch; size_t ysz, csz, need, n; int channels = qoy_channels(fmt);
    uint8_t *buf, *dst; const uint8_t *Y, *U, *V, *A;
    if (!channels || !out || !out_size) return 2;
    cw = (width + 1u) / 2u; ch = (height + 1u) / 2u; ysz = (size_t)width * height; csz = (size_t)cw * ch;
    need = channels == 4 ? 2u * ysz + 2u * csz : ysz + 2u * csz;
    if (raw_size != need) return 3;
    n = (size_t)qoy_ycbcra_size((int)width, (int)height, channels);
    buf = (uint8_t *)calloc(n + 4u, 1u);
    if (!buf) return 4;
    Y = raw; U = raw + ysz; V = U + csz; A = channels == 4 ? V + csz : 0;
    dst = buf;
    for (uint32_t by = 0; by < ch; ++by) {
        uint32_t yt = 2u * by, yb = yt + 1u < height ? yt + 1u : height - 1u;
        for (uint32_t bx = 0; bx < cw; ++bx) {
            uint32_t x0 = 2u * bx, x1 = x0 + 1u < width ? x0 + 1u : width - 1u;
            size_t i0 = (size_t)yt * width + x0, i1 = (size_t)yb * width + x0;
            size_t i2 = (size_t)yt * width + x1, i3 = (size_t)yb * width + x1;
            size_t ci = (size_t)by * cw + bx;
            dst[0] = Y[i0]; dst[1] = Y[i1]; dst[2] = Y[i2]; dst[3] = Y[i3];
            dst[4] = U[ci]; dst[5] = V[ci];
            if (channels == 4) { dst[6] = A[i0]; dst[7] = A[i1]; dst[8] = A[i2]; dst[9] = A[i3]; }
            dst += channels == 4 ? 10u : 6u;
        }
    }
    *out = buf; *out_size = n; return 0;
}
int p13_encode(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt,
               void **out, size_t *out_size) {
    qoy_desc d; void *p; int len = 0, channels = qoy_channels(fmt);
    (void)in_size;
    if (!channels || !out || !out_size) return 2;
    memset(&d, 0, sizeof d);
    d.width = width; d.height = height; d.channels = (unsigned char)channels; d.colorspace = QOY_COLORSPACE_SRGB;
    p = qoy_encode(in, &d, &len, channels, QOY_FORMAT_YCBCR420A);
    if (!p || len <= 0) { if (p) QOY_FREE(p); return 1; }
    *out = p; *out_size = (size_t)len; return 0;
}
int p13_decode(const uint8_t *in, size_t in_size, uint32_t width, uint32_t height, int fmt,
               size_t expected_size, void **out, size_t *out_size) {
    qoy_desc d; void *p; size_t n; int channels = qoy_channels(fmt);
    (void)width; (void)height;
    if (!channels || !out || !out_size) return 2;
    memset(&d, 0, sizeof d);
    p = qoy_decode(in, (int)in_size, &d, channels, QOY_FORMAT_YCBCR420A);
    if (!p) return 1;
    n = (size_t)qoy_ycbcra_size((int)d.width, (int)d.height, channels);
    if (expected_size && n != expected_size) { QOY_FREE(p); return 3; }
    *out = p; *out_size = n; return 0;
}
void p13_free(void *p) { QOY_FREE(p); }
