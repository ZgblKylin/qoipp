#include <stdint.h>
#include <stddef.h>
#include <string.h>
#define qoi_next_parse_header ref16_parse_header
#define qoi_next_encode ref16_encode
#define qoi_next_decode ref16_decode
#define QOI_NEXT_IMPLEMENTATION
#include "../../c99ref16/qoi_next.h"
int ref16_enc(const void *raw, uint32_t w, uint32_t h, uint32_t fmt, uint8_t **out, size_t *n)
{
    qoi_next_desc d;
    memset(&d, 0, sizeof d);
    d.width = w;
    d.height = h;
    d.format = fmt;
    return qoi_next_encode(raw, &d, out, n);
}
int ref16_dec(const uint8_t *s, size_t n, void **out)
{
    qoi_next_desc d;
    return qoi_next_decode(s, n, &d, QOI_NEXT_KEEP, out);
}
