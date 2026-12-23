#include "qoypp.hpp"

#include <cstdint>

bool qoypp_odr_second_tu(std::size_t& out_size) {
    const qoypp::desc d{2, 2, qoypp::yuv420p, 0};
    const qoypp::result r = qoypp::encode_bound(d);
    out_size = static_cast<std::size_t>(r.size);
    return r.ec == qoypp::error::ok;
}
