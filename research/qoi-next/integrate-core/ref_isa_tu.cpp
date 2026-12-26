// Reference decoder TU (isa-opt opt_avx2: -O2 -mavx2, no geometry path): legacy QNXT header.
#include "qnisa_decode.hpp"
extern "C" int qnref_isa_decode(int layout, const uint8_t* src, size_t src_size, uint8_t* dst,
                                 size_t dst_size, uint32_t W, uint32_t H, int unpack, int policy) {
    return qnisa::decode_frame(layout, src, src_size, dst, dst_size, W, H, unpack, policy);
}
