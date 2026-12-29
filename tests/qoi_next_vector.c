/* A second implementation in a separate TU, targeting the requested ISA. */
#define QOI_NEXT_IMPLEMENTATION
#define QOI_NEXT_SIMD
#define QOI_NEXT_NO_STDIO
#define qoi_next_encode_into vector_encode_into
#define qoi_next_decode_into vector_decode_into
#define qoi_next_encode vector_encode
#define qoi_next_decode vector_decode
#define qoi_next_size vector_size
#define qoi_next_bound vector_bound
#define qoi_next_info vector_info
#include "qoi_next.h"

#ifndef QN_VECTOR
#error Build the vector test with an AVX2 or AArch64 NEON target
#endif
