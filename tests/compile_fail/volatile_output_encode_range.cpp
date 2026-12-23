#include "qoipp.hpp"
#include <cstdint>

int main() {
    const qoipp::desc d = {1, 1, 3, 0};
    const std::uint8_t in[3] = {};
    volatile std::uint8_t out[64] = {};
    qoipp::encode_range(d, in, in + 3, out);
    return 0;
}
