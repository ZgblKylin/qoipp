#include "qoypp.hpp"
#include <list>
#include <cstdint>
void f(qoypp::encoder<qoypp::buffer_sink>& e, std::list<std::uint8_t>& l) {
    e.append(l.begin(), l.end(), l.begin(), l.end(), l.begin(), l.end());
}
