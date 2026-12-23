#include "qoipp.hpp"
#include <cstdint>

struct fake_container {
    using value_type = std::uint8_t;
    std::uint8_t value;
};

int main() {
    fake_container container = {0};
    std::uint8_t out[16] = {};
    qoipp::decode_range(container, container, out, 0);
    return 0;
}
