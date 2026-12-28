/* Independent policy-only variant with exported symbols renamed. */
#define qoi_next_encode indep_encode
#define qoi_next_decode indep_decode
#define qoi_next_parse_header indep_parse_header
#define QOI_NEXT_IMPLEMENTATION
#include "../indep/qoi_next.h"
