#include "qoypp.hpp"
#include <cstdint>
void f(const std::uint8_t* in, std::uint32_t* y, std::uint32_t* u, std::uint32_t* v) {
    qoypp::decode_range(in, in + 32, y, u, v, nullptr);
}
