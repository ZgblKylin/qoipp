#include "qoypp.hpp"
#include <list>
#include <cstdint>
void f(std::list<std::uint8_t>& l) {
    qoypp::desc d{2, 2, qoypp::yuv420p, 0};
    std::uint8_t out[64];
    qoypp::encode_range(d, l.begin(), l.end(), l.begin(), l.end(), l.begin(), l.end(), out);
}
