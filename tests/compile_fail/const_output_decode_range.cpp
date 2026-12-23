#include "qoipp.hpp"
#include <cstdint>

int main() {
    const std::uint8_t in[32] = {};
    const std::uint8_t out[16] = {};
    qoipp::decode_range(in, in + 32, out);
    return 0;
}
