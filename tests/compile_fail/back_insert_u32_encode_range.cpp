#include "qoipp.hpp"
#include <cstdint>
#include <iterator>
#include <vector>

int main() {
    const qoipp::desc d = {1, 1, 3, 0};
    const std::uint8_t in[3] = {};
    std::vector<std::uint32_t> out;
    qoipp::encode_range(d, in, in + 3, std::back_inserter(out));
    return 0;
}
