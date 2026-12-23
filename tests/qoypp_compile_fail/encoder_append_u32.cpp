#include "qoypp.hpp"
#include <cstdint>
void f(qoypp::encoder<qoypp::buffer_sink>& e, std::uint32_t* p) {
    e.append(p, p + 4, p, p + 1, p, p + 1);
}
