#include "qoypp.hpp"
#include <cstdint>
#include <iterator>
#include <vector>
void f(const std::uint8_t* in, std::vector<std::uint8_t>& y, std::vector<std::uint8_t>& u, std::vector<std::uint8_t>& v) {
    qoypp::decode_range(in, in + 32, std::back_inserter(y), std::back_inserter(u), std::back_inserter(v), nullptr);
}
