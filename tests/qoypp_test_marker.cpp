#include "test_framework.hpp"
#include "qoypp_test_util.hpp"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <tuple>
#include <vector>

using namespace qoypp_test_util;

namespace {

int ec(qoypp::error e) { return static_cast<int>(e); }

qoypp::bytes_view bytes_of(const std::vector<std::uint8_t>& s) {
    return qoypp::bytes_view{s.empty() ? nullptr : s.data(), s.size()};
}

image nv12_fixture() {
    image im;
    im.width = 2u; im.height = 2u; im.format = qoypp::nv12; im.colorspace = 0u;
    im.y = {1u, 3u, 2u, 4u};
    im.uv = {10u, 20u};
    im.u = {10u};
    im.v = {20u};
    return im;
}

void check_output_equal(const std::vector<std::uint8_t>& y,
                        const std::vector<std::uint8_t>& uv,
                        const image& expected) {
    QOIPP_CHECK(y == expected.y);
    QOIPP_CHECK(uv == expected.uv);
}

void check_yuv_output_equal(const std::vector<std::uint8_t>& y,
                            const std::vector<std::uint8_t>& u,
                            const std::vector<std::uint8_t>& v,
                            const image& expected) {
    QOIPP_CHECK(y == expected.y);
    QOIPP_CHECK(u == expected.u);
    QOIPP_CHECK(v == expected.v);
}

void check_marker_case(const std::vector<std::uint8_t>& stream,
                       qoypp::error expected_ec, const image& expected) {
    const bool expect_ok = expected_ec == qoypp::error::ok;
    const bool expect_truncated = expected_ec == qoypp::error::truncated;
    const bool expect_invalid = expected_ec == qoypp::error::invalid_data;
    QOIPP_CHECK(expect_ok || expect_truncated || expect_invalid);
    const qoypp::error expected_append = expect_truncated ? qoypp::error::ok : expected_ec;
    const std::uint64_t full_bytes = 6u;

    // Whole-image decode to NV12.
    qoypp::result whole_result{};
    {
        std::vector<std::uint8_t> y(4u, 0xAAu), uv(2u, 0xAAu);
        qoypp::desc d{7u, 7u, 7u, 7u};
        const qoypp::result r = qoypp::decode(bytes_of(stream), d,
            {y.data(), y.size()}, {uv.data(), uv.size()});
        whole_result = r;
        QOIPP_CHECK_EQ(ec(r.ec), ec(expected_ec));
        QOIPP_CHECK_EQ(r.size, full_bytes);
        check_output_equal(y, uv, expected);
        QOIPP_CHECK_EQ(d.width, 2u);
        QOIPP_CHECK_EQ(d.height, 2u);
        QOIPP_CHECK_EQ(static_cast<int>(d.format), static_cast<int>(qoypp::yuv420p));
    }

    // Whole-image decode to YUV420P.
    {
        std::vector<std::uint8_t> y(4u, 0xAAu), u(1u, 0xAAu), v(1u, 0xAAu);
        qoypp::desc d{};
        const qoypp::result r = qoypp::decode(bytes_of(stream), d,
            {y.data(), y.size()}, {u.data(), u.size()}, {v.data(), v.size()});
        QOIPP_CHECK_EQ(ec(r.ec), ec(expected_ec));
        QOIPP_CHECK_EQ(r.size, whole_result.size);
        check_yuv_output_equal(y, u, v, expected);
    }

    // Range: pointer input and pointer output (NV12).
    {
        std::uint8_t y[4] = {0xAAu, 0xAAu, 0xAAu, 0xAAu};
        std::uint8_t uv[2] = {0xAAu, 0xAAu};
        qoypp::desc d{7u, 7u, 7u, 7u};
        const std::uint8_t* const first = stream.empty() ? nullptr : stream.data();
        const std::uint8_t* const last = stream.empty() ? nullptr : stream.data() + stream.size();
        const auto r = qoypp::decode_range(first, last, y, uv, &d);
        QOIPP_CHECK_EQ(ec(r.ec), ec(expected_ec));
        QOIPP_CHECK_EQ(r.size, whole_result.size);
        QOIPP_CHECK_EQ(std::get<0>(r.out), y + 4);
        QOIPP_CHECK_EQ(std::get<1>(r.out), uv + 2);
        QOIPP_CHECK_EQ(d.width, 2u);
        QOIPP_CHECK_EQ(static_cast<int>(d.format), static_cast<int>(qoypp::yuv420p));
        const std::vector<std::uint8_t> yv(y, y + 4);
        const std::vector<std::uint8_t> uvv(uv, uv + 2);
        check_output_equal(yv, uvv, expected);
    }

    // Range: vector input and vector output (NV12).
    {
        std::vector<std::uint8_t> y(4u, 0xAAu), uv(2u, 0xAAu);
        qoypp::desc d{};
        const auto r = qoypp::decode_range(stream.begin(), stream.end(),
                                           y.begin(), uv.begin(), &d);
        QOIPP_CHECK_EQ(ec(r.ec), ec(expected_ec));
        QOIPP_CHECK_EQ(r.size, whole_result.size);
        QOIPP_CHECK(std::get<0>(r.out) == y.begin() + 4);
        QOIPP_CHECK(std::get<1>(r.out) == uv.begin() + 2);
        QOIPP_CHECK_EQ(d.width, 2u);
        check_output_equal(y, uv, expected);
    }

    // Range: deque input and deque output (NV12).
    {
        std::deque<std::uint8_t> input(stream.begin(), stream.end());
        std::deque<std::uint8_t> y(4u, 0xAAu), uv(2u, 0xAAu);
        qoypp::desc d{};
        const auto r = qoypp::decode_range(input.begin(), input.end(),
                                           y.begin(), uv.begin(), &d);
        QOIPP_CHECK_EQ(ec(r.ec), ec(expected_ec));
        QOIPP_CHECK_EQ(r.size, whole_result.size);
        QOIPP_CHECK(std::get<0>(r.out) == y.begin() + 4);
        QOIPP_CHECK(std::get<1>(r.out) == uv.begin() + 2);
        const std::vector<std::uint8_t> yv(y.begin(), y.end());
        const std::vector<std::uint8_t> uvv(uv.begin(), uv.end());
        check_output_equal(yv, uvv, expected);
    }

    // Range: pointer input and vector output (YUV420P).
    {
        std::vector<std::uint8_t> y(4u, 0xAAu), u(1u, 0xAAu), v(1u, 0xAAu);
        qoypp::desc d{};
        const std::uint8_t* const first = stream.empty() ? nullptr : stream.data();
        const std::uint8_t* const last = stream.empty() ? nullptr : stream.data() + stream.size();
        const auto r = qoypp::decode_range(first, last, y.begin(), u.begin(), v.begin(), &d);
        QOIPP_CHECK_EQ(ec(r.ec), ec(expected_ec));
        QOIPP_CHECK_EQ(r.size, whole_result.size);
        QOIPP_CHECK(std::get<0>(r.out) == y.begin() + 4);
        QOIPP_CHECK(std::get<1>(r.out) == u.begin() + 1);
        QOIPP_CHECK(std::get<2>(r.out) == v.begin() + 1);
        QOIPP_CHECK_EQ(d.width, 2u);
        check_yuv_output_equal(y, u, v, expected);
    }

    // Streaming decoder: single pointer append.
    {
        std::vector<std::uint8_t> y(4u, 0xAAu), uv(2u, 0xAAu);
        qoypp::decoder dec = qoypp::decode_begin({y.data(), y.size()}, {uv.data(), uv.size()});
        const std::uint8_t* const data = stream.empty() ? nullptr : stream.data();
        const qoypp::error ae = dec.append(data, stream.size());
        QOIPP_CHECK_EQ(ec(ae), ec(expected_append));
        const qoypp::result er = dec.end();
        QOIPP_CHECK_EQ(ec(er.ec), ec(expected_ec));
        QOIPP_CHECK_EQ(er.size, whole_result.size);
        QOIPP_CHECK(dec.image_desc() != nullptr);
        if (dec.image_desc() != nullptr) {
            QOIPP_CHECK_EQ(dec.image_desc()->width, 2u);
            QOIPP_CHECK_EQ(static_cast<int>(dec.image_desc()->format),
                           static_cast<int>(qoypp::yuv420p));
        }
        check_output_equal(y, uv, expected);
    }

    // Streaming decoder: byte-by-byte pointer appends.
    {
        std::vector<std::uint8_t> y(4u, 0xAAu), uv(2u, 0xAAu);
        qoypp::decoder dec = qoypp::decode_begin({y.data(), y.size()}, {uv.data(), uv.size()});
        qoypp::error first_error = qoypp::error::ok;
        for (std::size_t i = 0; i < stream.size(); ++i) {
            const qoypp::error e = dec.append(stream.data() + i, 1u);
            if (e != qoypp::error::ok) {
                first_error = e;
                break;
            }
        }
        const qoypp::error expected_first = expect_invalid ? qoypp::error::invalid_data : qoypp::error::ok;
        QOIPP_CHECK_EQ(ec(first_error), ec(expected_first));
        const qoypp::result er = dec.end();
        QOIPP_CHECK_EQ(ec(er.ec), ec(expected_ec));
        QOIPP_CHECK_EQ(er.size, whole_result.size);
        check_output_equal(y, uv, expected);
    }

    // Streaming decoder: single iterator append.
    {
        std::vector<std::uint8_t> y(4u, 0xAAu), uv(2u, 0xAAu);
        qoypp::decoder dec = qoypp::decode_begin({y.data(), y.size()}, {uv.data(), uv.size()});
        const qoypp::error ae = dec.append(stream.begin(), stream.end());
        QOIPP_CHECK_EQ(ec(ae), ec(expected_append));
        const qoypp::result er = dec.end();
        QOIPP_CHECK_EQ(ec(er.ec), ec(expected_ec));
        QOIPP_CHECK_EQ(er.size, whole_result.size);
        check_output_equal(y, uv, expected);
    }
}

} // namespace

QOIPP_TEST(marker_prefix_and_truncation) {
    const image expected = nv12_fixture();
    std::vector<std::uint8_t> base;
    QOIPP_CHECK_EQ(ec(encode_whole(expected, base).ec), ec(qoypp::error::ok));
    QOIPP_CHECK(base.size() > 22u);
    for (std::size_t i = base.size() - 8u; i < base.size(); ++i) QOIPP_CHECK_EQ(base[i], 0xFFu);
    const std::vector<std::uint8_t> body(base.begin(), base.begin() + static_cast<std::ptrdiff_t>(base.size() - 8u));
    for (std::size_t prefix = 0; prefix < 8u; ++prefix) {
        std::vector<std::uint8_t> stream = body;
        stream.insert(stream.end(), prefix, 0xFFu);
        check_marker_case(stream, qoypp::error::truncated, expected);
    }
    check_marker_case(base, qoypp::error::ok, expected);
}

QOIPP_TEST(marker_corruption_positions) {
    const image expected = nv12_fixture();
    std::vector<std::uint8_t> base;
    QOIPP_CHECK_EQ(ec(encode_whole(expected, base).ec), ec(qoypp::error::ok));
    const std::vector<std::uint8_t> body(base.begin(), base.begin() + static_cast<std::ptrdiff_t>(base.size() - 8u));
    const std::uint8_t bad_values[2] = {0x00u, 0xFEu};
    for (std::size_t pos = 0; pos < 8u; ++pos) {
        for (int bi = 0; bi < 2; ++bi) {
            const std::uint8_t bad = bad_values[bi];
            {
                std::vector<std::uint8_t> stream = body;
                for (std::size_t i = 0; i < 8u; ++i) stream.push_back(i == pos ? bad : 0xFFu);
                check_marker_case(stream, qoypp::error::invalid_data, expected);
            }
            {
                std::vector<std::uint8_t> stream = body;
                stream.insert(stream.end(), pos, 0xFFu);
                stream.push_back(bad);
                check_marker_case(stream, qoypp::error::invalid_data, expected);
            }
        }
    }
}

QOIPP_TEST(marker_trailing_data) {
    const image expected = nv12_fixture();
    std::vector<std::uint8_t> base;
    QOIPP_CHECK_EQ(ec(encode_whole(expected, base).ec), ec(qoypp::error::ok));
    const std::uint8_t extras[][2] = {{0x00u, 0u}, {0xFFu, 0u}, {0x00u, 0xFFu}, {0xFFu, 0xFFu}};
    const std::size_t extra_lengths[4] = {1u, 1u, 2u, 2u};
    for (std::size_t i = 0; i < 4u; ++i) {
        std::vector<std::uint8_t> stream = base;
        stream.insert(stream.end(), extras[i], extras[i] + extra_lengths[i]);
        check_marker_case(stream, qoypp::error::invalid_data, expected);
    }
}
