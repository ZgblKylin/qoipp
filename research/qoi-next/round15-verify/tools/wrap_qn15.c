/* verify15: minimal public-API wrapper used to compare reference and engineering headers in-process. */
#define QOI_NEXT_IMPLEMENTATION
#include "qoi_next.h"
#include <stdlib.h>
#include <string.h>

static size_t w15_raw_size(unsigned fmt, unsigned w, unsigned h) {
    unsigned sx = (fmt == 2u || fmt == 3u || fmt == 4u || fmt == 5u) ? 2u : 1u;
    unsigned sy = (fmt == 2u || fmt == 3u) ? 2u : 1u;
    size_t cw = (w + sx - 1u) / sx, ch = (h + sy - 1u) / sy;
    if (fmt == 0u) return (size_t)w * h * 3u;
    if (fmt == 1u) return (size_t)w * h * 4u;
    return (size_t)w * h + 2u * cw * ch + ((fmt == 3u || fmt == 5u || fmt == 7u) ? (size_t)w * h : 0u);
}

int w15_encode(const unsigned char *raw, size_t rn, unsigned fmt, unsigned w, unsigned h,
               unsigned char **out, size_t *on) {
    qoi_next_desc d; int r;
    (void)rn;
    if (!raw || !out || !on) return -1;
    memset(&d, 0, sizeof d);
    d.width = w; d.height = h; d.format = fmt;
    if (fmt == 3u || fmt == 5u || fmt == 7u) d.flags = QOI_NEXT_ROW_RUN;
    r = qoi_next_encode(raw, &d, out, on);
    return r;
}

int w15_decode(const unsigned char *s, size_t sn, unsigned char **out, size_t *on, unsigned *fmt) {
    qoi_next_desc d; int r;
    if (!s || !out || !on) return -1;
    memset(&d, 0, sizeof d);
    r = qoi_next_decode(s, sn, &d, QOI_NEXT_KEEP, (void **)out);
    if (r == QOI_NEXT_OK) {
        *on = w15_raw_size(d.format, d.width, d.height);
        if (fmt) *fmt = d.format;
    }
    return r;
}

void w15_free(void *p) { free(p); }
