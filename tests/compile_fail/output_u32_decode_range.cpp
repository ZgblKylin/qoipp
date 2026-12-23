#include "qoipp.hpp"
#include <cstdint>

int main() {
    const std::uint8_t in[32] = {};
    std::uint32_t out[8] = {};
    qoipp::decode_range(in, in + 32, out);
    return 0;
}
