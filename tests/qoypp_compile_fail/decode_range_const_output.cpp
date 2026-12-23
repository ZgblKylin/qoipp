#include "qoypp.hpp"
#include <cstdint>
void f(const std::uint8_t* in, const std::uint8_t* y, std::uint8_t* u, std::uint8_t* v) {
    qoypp::decode_range(in, in + 32, y, u, v, nullptr);
}
