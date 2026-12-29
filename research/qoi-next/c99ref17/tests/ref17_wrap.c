#include <stdint.h>
#include <stddef.h>
#include <string.h>
#define qoi_next_parse_header ref17_parse_header
#define qoi_next_encode ref17_encode
#define qoi_next_decode ref17_decode
#define QOI_NEXT_IMPLEMENTATION
#include "../qoi_next.h"
int ref17_enc(const void *raw, uint32_t w, uint32_t h, uint32_t fmt, uint8_t **out, size_t *n)
{
    qoi_next_desc d;
    memset(&d, 0, sizeof d);
    d.width = w;
    d.height = h;
    d.format = fmt;
    return qoi_next_encode(raw, &d, out, n);
}
int ref17_dec(const uint8_t *s, size_t n, void **out)
{
    qoi_next_desc d;
    return qoi_next_decode(s, n, &d, QOI_NEXT_KEEP, out);
}
