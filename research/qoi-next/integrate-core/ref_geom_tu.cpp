// Reference decoder TU (geometry, SSE2 -O2, no AVX2): legacy QNXT header.
#include "qngeom_decode.hpp"
extern "C" int qnref_geom_decode(int layout, const uint8_t* src, size_t src_size, uint8_t* dst,
                                  size_t dst_size, uint32_t W, uint32_t H, int unpack, int policy) {
    return qngeom::decode_frame(layout, src, src_size, dst, dst_size, W, H, unpack, policy);
}
