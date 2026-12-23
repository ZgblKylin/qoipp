#include "qoypp.hpp"
#include <vector>
void f(std::vector<std::uint8_t>& y, std::vector<std::uint8_t>& out) {
    qoypp::desc d{2, 2, qoypp::yuv420p, 0};
    qoypp::encode_range(d, y, y, y, y, y, y, out);
}
