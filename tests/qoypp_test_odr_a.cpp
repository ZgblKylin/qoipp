#include "test_framework.hpp"
#include "qoypp.hpp"
#include "qoypp_test_util.hpp"

#include <cstdint>
#include <vector>

bool qoypp_odr_second_tu(std::size_t& out_size);

QOIPP_TEST(odr_multiple_translation_units) {
    std::size_t s2 = 0;
    QOIPP_CHECK(qoypp_odr_second_tu(s2));
    QOIPP_CHECK_EQ(s2, 29u);
    const qoypp::desc d{2, 2, qoypp::yuv420p, 0};
    const qoypp::result b = qoypp::encode_bound(d);
    QOIPP_CHECK_EQ(b.size, 29u);
    std::vector<std::uint8_t> out(29u);
    const std::uint8_t y[4] = {1, 2, 3, 4};
    const std::uint8_t u[1] = {10};
    const std::uint8_t v[1] = {20};
    const qoypp::result r = qoypp::encode(d, {y, 4}, {u, 1}, {v, 1}, {out.data(), out.size()});
    QOIPP_CHECK_EQ(r.ec, qoypp::error::ok);
}
