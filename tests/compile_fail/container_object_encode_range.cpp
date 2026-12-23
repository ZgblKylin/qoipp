#include "qoipp.hpp"
#include <vector>

int main() {
    const qoipp::desc d = {1, 1, 3, 0};
    std::vector<std::uint8_t> in(3, 0);
    std::vector<std::uint8_t> out(64, 0);
    qoipp::encode_range(d, in, out);
    return 0;
}
