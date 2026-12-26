// Reference encoder TU (untouched lean-hot encoder, legacy QNXT header).
#include "qnhot_encode.hpp"
extern "C" int qnref_hot_encode(int layout, const uint8_t* src, uint32_t W, uint32_t H,
                                 uint8_t* dst, size_t cap, size_t* out_size, int policy) {
    return qnhot::encode_frame(layout, src, W, H, dst, cap, out_size, policy);
}
