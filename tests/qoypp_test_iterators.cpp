#include "test_framework.hpp"
#include "qoypp_test_util.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <iterator>
#include <vector>

using namespace qoypp_test_util;

namespace {

int ec(qoypp::error e) { return static_cast<int>(e); }

image make_yuv420p_2x2() {
    image im;
    im.width = 2u; im.height = 2u; im.format = qoypp::yuv420p; im.colorspace = 0u;
    im.y = {1u, 3u, 2u, 4u};
    im.u = {10u};
    im.v = {20u};
    return im;
}

image make_yuva420p_2x2() {
    image im = make_yuv420p_2x2();
    im.format = qoypp::yuva420p;
    im.a = {100u, 120u, 140u, 160u};
    return im;
}

void check_stream_done(const qoypp::result& r, const std::uint8_t* out,
                       const std::vector<std::uint8_t>& expected) {
    QOIPP_CHECK_EQ(ec(r.ec), ec(qoypp::error::ok));
    QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(expected.size()));
    QOIPP_CHECK(std::equal(expected.begin(), expected.end(), out));
}

std::vector<std::uint8_t> encode_stream_pointer(const image& im) {
    const std::size_t bound = static_cast<std::size_t>(qoypp::encode_bound(im.desc()).size);
    std::vector<std::uint8_t> out(bound, 0xCCu);
    qoypp::encoder<qoypp::buffer_sink> e = qoypp::encode_begin(im.desc(),
        qoypp::buffer_sink{qoypp::byte_buffer{out.data(), out.size()}});
    qoypp::error ae;
    if (im.format == qoypp::yuv420p) {
        ae = e.append(im.y.data(), im.y.size(), im.u.data(), im.u.size(),
                      im.v.data(), im.v.size());
    } else if (im.format == qoypp::yuva420p) {
        ae = e.append(im.y.data(), im.y.size(), im.u.data(), im.u.size(),
                      im.v.data(), im.v.size(), im.a.data(), im.a.size());
    } else {
        ae = e.append(im.y.data(), im.y.size(), im.uv.data(), im.uv.size());
    }
    QOIPP_CHECK_EQ(ec(ae), ec(qoypp::error::ok));
    const qoypp::result r = e.end();
    QOIPP_CHECK_EQ(ec(r.ec), ec(qoypp::error::ok));
    out.resize(static_cast<std::size_t>(r.size));
    return out;
}

std::vector<std::uint8_t> encode_stream_vector(const image& im) {
    const std::size_t bound = static_cast<std::size_t>(qoypp::encode_bound(im.desc()).size);
    std::vector<std::uint8_t> out(bound, 0xCCu);
    qoypp::encoder<qoypp::buffer_sink> e = qoypp::encode_begin(im.desc(),
        qoypp::buffer_sink{qoypp::byte_buffer{out.data(), out.size()}});
    qoypp::error ae;
    if (im.format == qoypp::yuv420p) {
        ae = e.append(im.y.begin(), im.y.end(), im.u.begin(), im.u.end(),
                      im.v.begin(), im.v.end());
    } else if (im.format == qoypp::yuva420p) {
        ae = e.append(im.y.begin(), im.y.end(), im.u.begin(), im.u.end(),
                      im.v.begin(), im.v.end(), im.a.begin(), im.a.end());
    } else {
        ae = e.append(im.y.begin(), im.y.end(), im.uv.begin(), im.uv.end());
    }
    QOIPP_CHECK_EQ(ec(ae), ec(qoypp::error::ok));
    const qoypp::result r = e.end();
    QOIPP_CHECK_EQ(ec(r.ec), ec(qoypp::error::ok));
    out.resize(static_cast<std::size_t>(r.size));
    return out;
}

} // namespace

QOIPP_TEST(mixed_iterators_stream_2x2_yuv420p) {
    const image im = make_yuv420p_2x2();
    const std::vector<std::uint8_t> expected = encode_stream_pointer(im);
    QOIPP_CHECK(expected == encode_stream_vector(im));
    const std::size_t bound = static_cast<std::size_t>(qoypp::encode_bound(im.desc()).size);

    // Review example: Y and U are pointer ranges, V is a vector iterator range.
    {
        std::uint8_t y[4] = {1u, 3u, 2u, 4u};
        std::uint8_t u[1] = {10u};
        std::uint8_t out[64] = {0u};
        std::vector<std::uint8_t> v(1u, 20u);
        qoypp::encoder<qoypp::buffer_sink> e = qoypp::encode_begin(
            {2u, 2u, qoypp::yuv420p, 0u},
            qoypp::buffer_sink({out, sizeof(out)}));
        QOIPP_CHECK_EQ(ec(e.append(y, y + 4, u, u + 1, v.begin(), v.end())), ec(qoypp::error::ok));
        const qoypp::result r = e.end();
        check_stream_done(r, out, expected);
    }
    // Y and U are vector iterators, V is a pointer range.
    {
        std::vector<std::uint8_t> y = im.y, u = im.u;
        const std::uint8_t v[1] = {20u};
        std::vector<std::uint8_t> out(bound, 0xCCu);
        qoypp::encoder<qoypp::buffer_sink> e = qoypp::encode_begin(im.desc(),
            qoypp::buffer_sink{qoypp::byte_buffer{out.data(), out.size()}});
        QOIPP_CHECK_EQ(ec(e.append(y.begin(), y.end(), u.begin(), u.end(), v, v + 1)),
                       ec(qoypp::error::ok));
        const qoypp::result r = e.end();
        check_stream_done(r, out.data(), expected);
    }
    // Y uses array iterators, U is a pointer, V uses deque iterators.
    {
        const std::array<std::uint8_t, 4u> y = {{1u, 3u, 2u, 4u}};
        const std::uint8_t u[1] = {10u};
        const std::deque<std::uint8_t> v(1u, 20u);
        std::vector<std::uint8_t> out(bound, 0xCCu);
        qoypp::encoder<qoypp::buffer_sink> e = qoypp::encode_begin(im.desc(),
            qoypp::buffer_sink{qoypp::byte_buffer{out.data(), out.size()}});
        QOIPP_CHECK_EQ(ec(e.append(y.begin(), y.end(), u, u + 1, v.begin(), v.end())),
                       ec(qoypp::error::ok));
        const qoypp::result r = e.end();
        check_stream_done(r, out.data(), expected);
    }
    // Y uses deque iterators, U uses array iterators, V uses vector iterators.
    {
        const std::deque<std::uint8_t> y(im.y.begin(), im.y.end());
        const std::array<std::uint8_t, 1u> u = {{10u}};
        const std::vector<std::uint8_t> v = im.v;
        std::vector<std::uint8_t> out(bound, 0xCCu);
        qoypp::encoder<qoypp::buffer_sink> e = qoypp::encode_begin(im.desc(),
            qoypp::buffer_sink{qoypp::byte_buffer{out.data(), out.size()}});
        QOIPP_CHECK_EQ(ec(e.append(y.begin(), y.end(), u.begin(), u.end(), v.begin(), v.end())),
                       ec(qoypp::error::ok));
        const qoypp::result r = e.end();
        check_stream_done(r, out.data(), expected);
    }
}

QOIPP_TEST(mixed_iterators_stream_2x2_yuva420p) {
    const image im = make_yuva420p_2x2();
    const std::vector<std::uint8_t> expected = encode_stream_pointer(im);
    QOIPP_CHECK(expected == encode_stream_vector(im));
    const std::size_t bound = static_cast<std::size_t>(qoypp::encode_bound(im.desc()).size);

    // Y, U and A are pointer ranges, V is a vector iterator range.
    {
        const std::uint8_t y[4] = {1u, 3u, 2u, 4u};
        const std::uint8_t u[1] = {10u};
        const std::uint8_t a[4] = {100u, 120u, 140u, 160u};
        const std::vector<std::uint8_t> v = im.v;
        std::vector<std::uint8_t> out(bound, 0xCCu);
        qoypp::encoder<qoypp::buffer_sink> e = qoypp::encode_begin(im.desc(),
            qoypp::buffer_sink{qoypp::byte_buffer{out.data(), out.size()}});
        QOIPP_CHECK_EQ(ec(e.append(y, y + 4, u, u + 1, v.begin(), v.end(), a, a + 4)),
                       ec(qoypp::error::ok));
        const qoypp::result r = e.end();
        check_stream_done(r, out.data(), expected);
    }
    // Y is a vector iterator range, U and A use array iterators, V is a pointer range.
    {
        const std::vector<std::uint8_t> y = im.y;
        const std::array<std::uint8_t, 1u> u = {{10u}};
        const std::uint8_t v[1] = {20u};
        const std::array<std::uint8_t, 4u> a = {{100u, 120u, 140u, 160u}};
        std::vector<std::uint8_t> out(bound, 0xCCu);
        qoypp::encoder<qoypp::buffer_sink> e = qoypp::encode_begin(im.desc(),
            qoypp::buffer_sink{qoypp::byte_buffer{out.data(), out.size()}});
        QOIPP_CHECK_EQ(ec(e.append(y.begin(), y.end(), u.begin(), u.end(), v, v + 1,
                                       a.begin(), a.end())), ec(qoypp::error::ok));
        const qoypp::result r = e.end();
        check_stream_done(r, out.data(), expected);
    }
    // Y uses deque iterators, U uses vector iterators, V uses array iterators, A uses a pointer.
    {
        const std::deque<std::uint8_t> y(im.y.begin(), im.y.end());
        const std::vector<std::uint8_t> u = im.u;
        const std::array<std::uint8_t, 1u> v = {{20u}};
        const std::uint8_t a[4] = {100u, 120u, 140u, 160u};
        std::vector<std::uint8_t> out(bound, 0xCCu);
        qoypp::encoder<qoypp::buffer_sink> e = qoypp::encode_begin(im.desc(),
            qoypp::buffer_sink{qoypp::byte_buffer{out.data(), out.size()}});
        QOIPP_CHECK_EQ(ec(e.append(y.begin(), y.end(), u.begin(), u.end(), v.begin(), v.end(),
                                       a, a + 4)), ec(qoypp::error::ok));
        const qoypp::result r = e.end();
        check_stream_done(r, out.data(), expected);
    }
    // Y uses a pointer, U uses a vector iterator, V uses deque iterators, A uses array iterators.
    {
        const std::uint8_t* const y = im.y.data();
        const std::vector<std::uint8_t> u = im.u;
        const std::deque<std::uint8_t> v(im.v.begin(), im.v.end());
        const std::array<std::uint8_t, 4u> a = {{100u, 120u, 140u, 160u}};
        std::vector<std::uint8_t> out(bound, 0xCCu);
        qoypp::encoder<qoypp::buffer_sink> e = qoypp::encode_begin(im.desc(),
            qoypp::buffer_sink{qoypp::byte_buffer{out.data(), out.size()}});
        QOIPP_CHECK_EQ(ec(e.append(y, y + 4, u.begin(), u.end(), v.begin(), v.end(),
                                       a.begin(), a.end())), ec(qoypp::error::ok));
        const qoypp::result r = e.end();
        check_stream_done(r, out.data(), expected);
    }
}

QOIPP_TEST(mixed_iterators_range_2x2) {
    {
        const image im = make_yuv420p_2x2();
        const std::vector<std::uint8_t> expected = encode_stream_pointer(im);
        QOIPP_CHECK(expected == encode_stream_vector(im));
        const std::size_t bound = static_cast<std::size_t>(qoypp::encode_bound(im.desc()).size);
        const std::uint8_t* const y = im.y.data();
        const std::vector<std::uint8_t> u = im.u;
        const std::array<std::uint8_t, 1u> v = {{20u}};
        {
            std::vector<std::uint8_t> out(bound, 0xCCu);
            const auto r = qoypp::encode_range(im.desc(), y, y + 4, u.begin(), u.end(),
                                               v.begin(), v.end(), out.data());
            QOIPP_CHECK_EQ(ec(r.ec), ec(qoypp::error::ok));
            QOIPP_CHECK_EQ(r.size, expected.size());
            QOIPP_CHECK_EQ(r.out, out.data() + r.size);
            QOIPP_CHECK(std::equal(expected.begin(), expected.end(), out.begin()));
        }
        {
            const std::vector<std::uint8_t> vy = im.y;
            const std::deque<std::uint8_t> dv(im.v.begin(), im.v.end());
            std::vector<std::uint8_t> out(bound, 0xCCu);
            const auto r = qoypp::encode_range(im.desc(), vy.begin(), vy.end(),
                                               im.u.data(), im.u.data() + im.u.size(),
                                               dv.begin(), dv.end(), out.begin());
            QOIPP_CHECK_EQ(ec(r.ec), ec(qoypp::error::ok));
            QOIPP_CHECK_EQ(r.size, expected.size());
            QOIPP_CHECK(r.out == out.begin() + static_cast<std::ptrdiff_t>(r.size));
            QOIPP_CHECK(std::equal(expected.begin(), expected.end(), out.begin()));
        }
        {
            const std::deque<std::uint8_t> dy(im.y.begin(), im.y.end());
            const std::array<std::uint8_t, 1u> au = {{10u}};
            const std::vector<std::uint8_t> vv = im.v;
            std::vector<std::uint8_t> out;
            out.reserve(bound);
            const auto r = qoypp::encode_range(im.desc(), dy.begin(), dy.end(),
                                               au.begin(), au.end(), vv.begin(), vv.end(),
                                               std::back_inserter(out));
            QOIPP_CHECK_EQ(ec(r.ec), ec(qoypp::error::ok));
            QOIPP_CHECK_EQ(r.size, expected.size());
            QOIPP_CHECK(out == expected);
        }
    }
    {
        const image im = make_yuva420p_2x2();
        const std::vector<std::uint8_t> expected = encode_stream_pointer(im);
        QOIPP_CHECK(expected == encode_stream_vector(im));
        const std::size_t bound = static_cast<std::size_t>(qoypp::encode_bound(im.desc()).size);
        {
            std::vector<std::uint8_t> out(bound, 0xCCu);
            const std::vector<std::uint8_t> u = im.u;
            const std::array<std::uint8_t, 1u> v = {{20u}};
            const std::deque<std::uint8_t> da(im.a.begin(), im.a.end());
            const auto r = qoypp::encode_range(im.desc(), im.y.data(), im.y.data() + im.y.size(),
                                               u.begin(), u.end(), v.begin(), v.end(),
                                               da.begin(), da.end(), out.data());
            QOIPP_CHECK_EQ(ec(r.ec), ec(qoypp::error::ok));
            QOIPP_CHECK_EQ(r.size, expected.size());
            QOIPP_CHECK_EQ(r.out, out.data() + r.size);
            QOIPP_CHECK(std::equal(expected.begin(), expected.end(), out.begin()));
        }
        {
            const std::vector<std::uint8_t> vy = im.y;
            const std::array<std::uint8_t, 4u> aa = {{100u, 120u, 140u, 160u}};
            std::vector<std::uint8_t> out(bound, 0xCCu);
            const auto r = qoypp::encode_range(im.desc(), vy.begin(), vy.end(),
                                               im.u.data(), im.u.data() + im.u.size(),
                                               im.v.begin(), im.v.end(),
                                               aa.begin(), aa.end(), out.begin());
            QOIPP_CHECK_EQ(ec(r.ec), ec(qoypp::error::ok));
            QOIPP_CHECK_EQ(r.size, expected.size());
            QOIPP_CHECK(r.out == out.begin() + static_cast<std::ptrdiff_t>(r.size));
            QOIPP_CHECK(std::equal(expected.begin(), expected.end(), out.begin()));
        }
        {
            const std::deque<std::uint8_t> dy(im.y.begin(), im.y.end());
            const std::array<std::uint8_t, 1u> au = {{10u}};
            const std::vector<std::uint8_t> av = im.a;
            std::vector<std::uint8_t> out;
            out.reserve(bound);
            const auto r = qoypp::encode_range(im.desc(), dy.begin(), dy.end(),
                                               au.begin(), au.end(), im.v.data(), im.v.data() + im.v.size(),
                                               av.begin(), av.end(), std::back_inserter(out));
            QOIPP_CHECK_EQ(ec(r.ec), ec(qoypp::error::ok));
            QOIPP_CHECK_EQ(r.size, expected.size());
            QOIPP_CHECK(out == expected);
        }
    }
}

QOIPP_TEST(mixed_iterators_odd_sizes) {
    const std::uint8_t formats[2] = {qoypp::yuv420p, qoypp::yuva420p};
    const std::uint32_t sizes[][2] = {{3u, 3u}, {5u, 4u}, {7u, 6u}};
    for (int fi = 0; fi < 2; ++fi) {
        for (std::size_t si = 0; si < 3u; ++si) {
            const image im = make_image(sizes[si][0], sizes[si][1], formats[fi], 2,
                                        static_cast<std::uint32_t>(fi * 11 + si + 1));
            const std::vector<std::uint8_t> expected = encode_stream_pointer(im);
            QOIPP_CHECK(expected == encode_stream_vector(im));
            const std::size_t bound = static_cast<std::size_t>(qoypp::encode_bound(im.desc()).size);
            const std::vector<std::uint8_t> vy = im.y;
            const std::deque<std::uint8_t> du(im.u.begin(), im.u.end());
            if (formats[fi] == qoypp::yuv420p) {
                std::vector<std::uint8_t> out(bound, 0xCCu);
                qoypp::encoder<qoypp::buffer_sink> e = qoypp::encode_begin(im.desc(),
                    qoypp::buffer_sink{qoypp::byte_buffer{out.data(), out.size()}});
                QOIPP_CHECK_EQ(ec(e.append(vy.begin(), vy.end(), du.begin(), du.end(),
                                               im.v.data(), im.v.data() + im.v.size())),
                               ec(qoypp::error::ok));
                const qoypp::result r = e.end();
                check_stream_done(r, out.data(), expected);
            } else {
                const std::vector<std::uint8_t> aa = im.a;
                std::vector<std::uint8_t> out(bound, 0xCCu);
                qoypp::encoder<qoypp::buffer_sink> e = qoypp::encode_begin(im.desc(),
                    qoypp::buffer_sink{qoypp::byte_buffer{out.data(), out.size()}});
                QOIPP_CHECK_EQ(ec(e.append(im.y.data(), im.y.data() + im.y.size(),
                                               du.begin(), du.end(), im.v.data(), im.v.data() + im.v.size(),
                                               aa.begin(), aa.end())), ec(qoypp::error::ok));
                const qoypp::result r = e.end();
                check_stream_done(r, out.data(), expected);
            }
            std::vector<std::uint8_t> out(bound, 0xCCu);
            if (formats[fi] == qoypp::yuv420p) {
                const auto r = qoypp::encode_range(im.desc(), vy.begin(), vy.end(),
                                                   du.begin(), du.end(),
                                                   im.v.data(), im.v.data() + im.v.size(),
                                                   out.begin());
                QOIPP_CHECK_EQ(ec(r.ec), ec(qoypp::error::ok));
                QOIPP_CHECK_EQ(r.size, expected.size());
                QOIPP_CHECK(std::equal(expected.begin(), expected.end(), out.begin()));
            } else {
                const std::vector<std::uint8_t> av = im.a;
                const auto r = qoypp::encode_range(im.desc(), im.y.data(), im.y.data() + im.y.size(),
                                                   du.begin(), du.end(), im.v.begin(), im.v.end(),
                                                   av.begin(), av.end(), out.data());
                QOIPP_CHECK_EQ(ec(r.ec), ec(qoypp::error::ok));
                QOIPP_CHECK_EQ(r.size, expected.size());
                QOIPP_CHECK_EQ(r.out, out.data() + r.size);
                QOIPP_CHECK(std::equal(expected.begin(), expected.end(), out.begin()));
            }
        }
    }
}
