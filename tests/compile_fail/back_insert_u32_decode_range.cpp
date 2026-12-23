#include "qoipp.hpp"
#include <cstdint>
#include <iterator>
#include <vector>

int main() {
    const std::uint8_t in[32] = {};
    std::vector<std::uint32_t> out;
    qoipp::decode_range(in, in + 32, std::back_inserter(out));
    return 0;
}
