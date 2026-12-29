#define QOI_NEXT_IMPLEMENTATION
#include "qoi_next.h"
uint32_t checksum(const uint8_t *src, size_t n) { return qn_crc32(src, n); }
