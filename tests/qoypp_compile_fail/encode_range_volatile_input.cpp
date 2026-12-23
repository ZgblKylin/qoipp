#include "qoypp.hpp"
#include <cstdint>
void f(volatile std::uint8_t* p) {
    qoypp::desc d{2, 2, qoypp::yuv420p, 0};
    std::uint8_t out[64];
    qoypp::encode_range(d, p, p + 4, p, p + 1, p, p + 1, out);
}
