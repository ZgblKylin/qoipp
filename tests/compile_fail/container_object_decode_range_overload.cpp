#include "qoipp.hpp"
#include <vector>

int main() {
    std::vector<std::uint8_t> in(32, 0);
    std::vector<std::uint8_t> out(16, 0);
    qoipp::decode_range(in, out);
    return 0;
}
