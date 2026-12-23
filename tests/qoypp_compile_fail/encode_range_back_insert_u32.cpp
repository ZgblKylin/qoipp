#include "qoypp.hpp"
#include <cstdint>
#include <iterator>
#include <vector>
void f(const std::uint8_t* y, const std::uint8_t* u, const std::uint8_t* v, std::vector<std::uint32_t>& out) {
    qoypp::desc d{2, 2, qoypp::yuv420p, 0};
    qoypp::encode_range(d, y, y + 4, u, u + 1, v, v + 1, std::back_inserter(out));
}
