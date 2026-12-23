#include "qoipp.hpp"
#include <cstdint>

int main() {
    std::uint32_t in[32] = {};
    std::uint8_t out[16] = {};
    qoipp::decode_range(in, in + 32, out);
    return 0;
}
