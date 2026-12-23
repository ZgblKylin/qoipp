#include "test_framework.hpp"
#include "qoypp_test_util.hpp"

#include <cstdint>
#include <cstring>
#include <limits>
#include <tuple>
#include <vector>

using namespace qoypp_test_util;

namespace {

std::vector<std::uint8_t> header(std::uint32_t w, std::uint32_t h, std::uint8_t ch, std::uint8_t cs) {
    std::vector<std::uint8_t> s;
    s.push_back('q'); s.push_back('o'); s.push_back('y'); s.push_back('f');
    s.push_back(static_cast<std::uint8_t>(w >> 24));
    s.push_back(static_cast<std::uint8_t>(w >> 16));
    s.push_back(static_cast<std::uint8_t>(w >> 8));
    s.push_back(static_cast<std::uint8_t>(w));
    s.push_back(static_cast<std::uint8_t>(h >> 24));
    s.push_back(static_cast<std::uint8_t>(h >> 16));
    s.push_back(static_cast<std::uint8_t>(h >> 8));
    s.push_back(static_cast<std::uint8_t>(h));
    s.push_back(ch); s.push_back(cs);
    return s;
}

void append_eof(std::vector<std::uint8_t>& s) { for (int i = 0; i < 8; ++i) s.push_back(0xFFu); }

std::vector<std::uint8_t> valid_stream_2x2(std::uint8_t channels) {
    std::vector<std::uint8_t> s = header(2, 2, channels, 0);
    if (channels == 4u) { s.push_back(0xF8u); s.push_back(128u); }
    s.push_back(0xFEu);
    s.push_back(1u); s.push_back(2u); s.push_back(3u); s.push_back(4u); s.push_back(10u); s.push_back(20u);
    append_eof(s);
    return s;
}

int ec(qoypp::error e) { return static_cast<int>(e); }

} // namespace

QOIPP_TEST(errors_bound_and_size) {
    qoypp::desc d{2, 2, qoypp::yuv420p, qoypp::srgb};
    QOIPP_CHECK_EQ(qoypp::encode_bound(d).size, 29u);
    d.width = 3; d.height = 3;
    QOIPP_CHECK_EQ(qoypp::encode_bound(d).size, 50u);
    d.width = 2; d.height = 2; d.format = qoypp::yuva420p;
    QOIPP_CHECK_EQ(qoypp::encode_bound(d).size, 34u);
    d.format = qoypp::nv12;
    QOIPP_CHECK_EQ(qoypp::encode_bound(d).size, 29u);

    const std::uint8_t bad_formats[] = {0, 3, 4, 5, 7, 255};
    for (std::size_t i = 0; i < sizeof(bad_formats); ++i) {
        qoypp::desc b{2, 2, bad_formats[i], 0};
        const qoypp::result r = qoypp::encode_bound(b);
        QOIPP_CHECK_EQ(ec(r.ec), ec(qoypp::error::invalid_argument));
        QOIPP_CHECK_EQ(r.size, 0u);
    }
    QOIPP_CHECK_EQ(ec(qoypp::encode_bound(qoypp::desc{0, 2, qoypp::yuv420p, 0}).ec), ec(qoypp::error::invalid_argument));
    QOIPP_CHECK_EQ(ec(qoypp::encode_bound(qoypp::desc{2, 0, qoypp::yuv420p, 0}).ec), ec(qoypp::error::invalid_argument));
    QOIPP_CHECK_EQ(ec(qoypp::encode_bound(qoypp::desc{2, 2, qoypp::yuv420p, 2}).ec), ec(qoypp::error::invalid_argument));

    const std::uint32_t maxv = (std::numeric_limits<std::uint32_t>::max)();
    const std::uint8_t fmts[3] = {qoypp::yuv420p, qoypp::yuva420p, qoypp::nv12};
    for (int i = 0; i < 3; ++i) {
        const qoypp::result r = qoypp::encode_bound(qoypp::desc{maxv, maxv, fmts[i], 0});
        QOIPP_CHECK_EQ(ec(r.ec), ec(qoypp::error::size_overflow));
        QOIPP_CHECK_EQ(r.size, 0u);
    }
    const std::uint64_t cw = (static_cast<std::uint64_t>(maxv) + 1u) / 2u;
    const qoypp::result wide = qoypp::encode_bound(qoypp::desc{maxv, 1, qoypp::yuv420p, 0});
    QOIPP_CHECK_EQ(ec(wide.ec), ec(qoypp::error::ok));
    QOIPP_CHECK_EQ(wide.size, 14u + cw * 7u + 8u);

    std::vector<std::uint8_t> h = header(4, 2, 3, 1);
    qoypp::result r = qoypp::decode_size({h.data(), h.size()}, 0);
    QOIPP_CHECK_EQ(ec(r.ec), ec(qoypp::error::ok));
    QOIPP_CHECK_EQ(r.size, 12u);
    QOIPP_CHECK_EQ(qoypp::decode_size({h.data(), h.size()}, qoypp::nv12).size, 12u);
    QOIPP_CHECK_EQ(qoypp::decode_size({h.data(), h.size()}, qoypp::yuva420p).size, 20u);
    QOIPP_CHECK_EQ(ec(qoypp::decode_size({h.data(), h.size()}, qoypp::yuv422p).ec), ec(qoypp::error::invalid_argument));
    QOIPP_CHECK_EQ(ec(qoypp::decode_size({h.data(), h.size()}, 256u).ec), ec(qoypp::error::invalid_argument));
    QOIPP_CHECK_EQ(ec(qoypp::decode_size({h.data(), h.size()}, 257u).ec), ec(qoypp::error::invalid_argument));
    h = header(4, 2, 4, 0);
    QOIPP_CHECK_EQ(qoypp::decode_size({h.data(), h.size()}, 0).size, 20u);
    QOIPP_CHECK_EQ(qoypp::decode_size({h.data(), h.size()}, qoypp::yuv420p).size, 12u);
    QOIPP_CHECK_EQ(qoypp::decode_size({h.data(), h.size()}, qoypp::nv12).size, 12u);
    qoypp::desc pd{};
    QOIPP_CHECK_EQ(ec(qoypp::peek_header({h.data(), h.size()}, pd)), ec(qoypp::error::ok));
    QOIPP_CHECK_EQ(static_cast<int>(pd.format), static_cast<int>(qoypp::yuva420p));
    QOIPP_CHECK_EQ(pd.colorspace, 0u);
    QOIPP_CHECK_EQ(ec(qoypp::decode_size({h.data(), h.size() - 1u}, 0).ec), ec(qoypp::error::truncated));
    QOIPP_CHECK_EQ(ec(qoypp::decode_size({nullptr, 0}, 0).ec), ec(qoypp::error::truncated));
    QOIPP_CHECK_EQ(ec(qoypp::decode_size({nullptr, 4}, 0).ec), ec(qoypp::error::invalid_argument));

    const std::uint8_t bad_headers[][14] = {
        {'x','o','y','f',0,0,0,1,0,0,0,1,3,0},
        {'q','x','y','f',0,0,0,1,0,0,0,1,3,0},
        {'q','o','x','f',0,0,0,1,0,0,0,1,3,0},
        {'q','o','y','x',0,0,0,1,0,0,0,2,3,0},
        {'q','o','y','f',0,0,0,0,0,0,0,1,3,0},
        {'q','o','y','f',0,0,0,1,0,0,0,0,3,0},
        {'q','o','y','f',0,0,0,1,0,0,0,1,2,0},
        {'q','o','y','f',0,0,0,1,0,0,0,1,5,0},
        {'q','o','y','f',0,0,0,1,0,0,0,1,6,0},
        {'q','o','y','f',0,0,0,1,0,0,0,1,3,2}
    };
    for (std::size_t i = 0; i < sizeof(bad_headers) / sizeof(bad_headers[0]); ++i) {
        std::vector<std::uint8_t> s(bad_headers[i], bad_headers[i] + 14);
        qoypp::desc keep{9, 9, 9, 9};
        QOIPP_CHECK_EQ(ec(qoypp::peek_header({s.data(), s.size()}, keep)), ec(qoypp::error::invalid_header));
        QOIPP_CHECK_EQ(keep.width, 9u); QOIPP_CHECK_EQ(keep.format, 9u);
        QOIPP_CHECK_EQ(ec(qoypp::decode_size({s.data(), s.size()}, 0).ec), ec(qoypp::error::invalid_header));
    }
    std::vector<std::uint8_t> half = header(2, 2, 3, 0); half.resize(13);
    qoypp::desc keep{9, 9, 9, 9};
    QOIPP_CHECK_EQ(ec(qoypp::peek_header({half.data(), half.size()}, keep)), ec(qoypp::error::truncated));
    QOIPP_CHECK_EQ(keep.width, 9u);
    QOIPP_CHECK_EQ(ec(qoypp::peek_header({nullptr, 0}, keep)), ec(qoypp::error::truncated));
    QOIPP_CHECK_EQ(ec(qoypp::peek_header({nullptr, 1}, keep)), ec(qoypp::error::invalid_argument));

    std::vector<std::uint8_t> huge = header(maxv, maxv, 4, 0);
    QOIPP_CHECK_EQ(ec(qoypp::decode_size({huge.data(), huge.size()}, 0).ec), ec(qoypp::error::size_overflow));
}

QOIPP_TEST(errors_encode_validation) {
    const std::uint32_t W = 3, H = 3, cw = 2, ch = 2;
    std::vector<std::uint8_t> y(W * H, 1), u(cw * ch, 2), v(cw * ch, 3), a(W * H, 4), uv(cw * ch * 2, 5);
    std::vector<std::uint8_t> out(256, 0u);
    qoypp::desc d{W, H, qoypp::yuv420p, 0};
    const std::uint64_t bound = qoypp::encode_bound(d).size;
    QOIPP_CHECK_EQ(ec(qoypp::encode(qoypp::desc{W,H,qoypp::yuva420p,0},
        {y.data(),y.size()}, {u.data(),u.size()}, {v.data(),v.size()}, {out.data(),out.size()}).ec),
        ec(qoypp::error::invalid_argument));
    QOIPP_CHECK_EQ(ec(qoypp::encode(qoypp::desc{W,H,qoypp::yuv422p,0},
        {y.data(),y.size()}, {u.data(),u.size()}, {v.data(),v.size()}, {out.data(),out.size()}).ec),
        ec(qoypp::error::invalid_argument));
    QOIPP_CHECK_EQ(ec(qoypp::encode(qoypp::desc{W,H,qoypp::nv12,0},
        {y.data(),y.size()}, {u.data(),u.size()}, {v.data(),v.size()}, {out.data(),out.size()}).ec),
        ec(qoypp::error::invalid_argument));
    QOIPP_CHECK_EQ(ec(qoypp::encode(qoypp::desc{W,H,qoypp::yuv420p,0},
        {y.data(),y.size()}, {u.data(),u.size()}, {out.data(),out.size()}).ec),
        ec(qoypp::error::invalid_argument));
    QOIPP_CHECK_EQ(ec(qoypp::encode(qoypp::desc{0,H,qoypp::yuv420p,0},
        {y.data(),y.size()}, {u.data(),u.size()}, {v.data(),v.size()}, {out.data(),out.size()}).ec),
        ec(qoypp::error::invalid_argument));
    QOIPP_CHECK_EQ(ec(qoypp::encode(qoypp::desc{W,H,qoypp::yuv420p,2},
        {y.data(),y.size()}, {u.data(),u.size()}, {v.data(),v.size()}, {out.data(),out.size()}).ec),
        ec(qoypp::error::invalid_argument));

    QOIPP_CHECK_EQ(ec(qoypp::encode(d, {nullptr, y.size()}, {u.data(),u.size()},
        {v.data(),v.size()}, {out.data(),out.size()}).ec), ec(qoypp::error::invalid_argument));
    QOIPP_CHECK_EQ(ec(qoypp::encode(d, {y.data(),y.size()}, {u.data(),u.size()},
        {v.data(),v.size()}, {nullptr, out.size()}).ec), ec(qoypp::error::invalid_argument));
    QOIPP_CHECK_EQ(ec(qoypp::encode(d, {nullptr, 0}, {u.data(),u.size()},
        {v.data(),v.size()}, {out.data(), static_cast<std::size_t>(bound) - 1u}).ec),
        ec(qoypp::error::buffer_too_small));
    QOIPP_CHECK_EQ(ec(qoypp::encode(d, {nullptr, 0}, {u.data(),u.size()},
        {v.data(),v.size()}, {nullptr, 0}).ec), ec(qoypp::error::buffer_too_small));
    QOIPP_CHECK_EQ(ec(qoypp::encode(d, {nullptr, 0}, {u.data(),u.size()},
        {v.data(),v.size()}, {out.data(),out.size()}).ec), ec(qoypp::error::wrong_size));
    QOIPP_CHECK_EQ(ec(qoypp::encode(d, {y.data(),y.size()}, {u.data(),u.size()},
        {v.data(),v.size() - 1u}, {out.data(),out.size()}).ec), ec(qoypp::error::wrong_size));
    QOIPP_CHECK_EQ(ec(qoypp::encode(d, {y.data(),y.size() + 1u}, {u.data(),u.size()},
        {v.data(),v.size()}, {out.data(),out.size()}).ec), ec(qoypp::error::wrong_size));
    QOIPP_CHECK_EQ(ec(qoypp::encode(d, {y.data(),y.size()}, {u.data(),u.size()},
        {v.data(),v.size()}, {out.data(),out.size()}).ec), ec(qoypp::error::ok));

    qoypp::desc da{W, H, qoypp::yuva420p, 0};
    const std::uint64_t bnda = qoypp::encode_bound(da).size;
    QOIPP_CHECK_EQ(ec(qoypp::encode(da, {y.data(),y.size()}, {u.data(),u.size()},
        {v.data(),v.size()}, {nullptr, 1u}, {out.data(), out.size()}).ec), ec(qoypp::error::invalid_argument));
    QOIPP_CHECK_EQ(ec(qoypp::encode(da, {y.data(),y.size()}, {u.data(),u.size()},
        {v.data(),v.size()}, {a.data(), a.size()}, {out.data(), static_cast<std::size_t>(bnda) - 1u}).ec),
        ec(qoypp::error::buffer_too_small));
    QOIPP_CHECK_EQ(ec(qoypp::encode(da, {y.data(),y.size()}, {u.data(),u.size()},
        {v.data(),v.size()}, {a.data(), a.size() - 1u}, {out.data(), out.size()}).ec),
        ec(qoypp::error::wrong_size));
    QOIPP_CHECK_EQ(ec(qoypp::encode(da, {y.data(),y.size()}, {u.data(),u.size()},
        {v.data(),v.size()}, {a.data(), a.size()}, {out.data(), out.size()}).ec), ec(qoypp::error::ok));
    QOIPP_CHECK_EQ(ec(qoypp::encode(d, {y.data(),y.size()}, {u.data(),u.size()},
        {v.data(),v.size()}, {a.data(),a.size()}, {out.data(),out.size()}).ec), ec(qoypp::error::invalid_argument));
    QOIPP_CHECK_EQ(ec(qoypp::encode(qoypp::desc{W,H,qoypp::nv12,0},
        {y.data(),y.size()}, {uv.data(), uv.size()}, {out.data(), out.size()}).ec), ec(qoypp::error::ok));
    QOIPP_CHECK_EQ(ec(qoypp::encode(qoypp::desc{W,H,qoypp::nv12,0},
        {y.data(),y.size()}, {uv.data(), uv.size() - 1u}, {out.data(), out.size()}).ec),
        ec(qoypp::error::wrong_size));
    QOIPP_CHECK_EQ(ec(qoypp::encode(qoypp::desc{W,H,qoypp::nv12,0},
        {nullptr, y.size()}, {uv.data(), uv.size()}, {out.data(), out.size()}).ec),
        ec(qoypp::error::invalid_argument));
}

QOIPP_TEST(errors_decode_validation) {
    const std::uint32_t W = 2, H = 2;
    const std::size_t yn = W * H;
    std::vector<std::uint8_t> y(yn, 0x11), u(1, 0x22), v(1, 0x33), a(yn, 0x44);
    std::vector<std::uint8_t> enc = valid_stream_2x2(3);
    qoypp::desc d{0, 0, 0, 0};

    QOIPP_CHECK_EQ(ec(qoypp::decode({enc.data(), enc.size()}, d,
        {nullptr, 0}, {u.data(), u.size()}, {v.data(), v.size()}).ec), ec(qoypp::error::buffer_too_small));
    QOIPP_CHECK_EQ(d.width, 2u);
    QOIPP_CHECK_EQ(ec(qoypp::decode({enc.data(), enc.size()}, (d = qoypp::desc{}),
        {nullptr, 4u}, {u.data(), u.size()}, {v.data(), v.size()}).ec), ec(qoypp::error::invalid_argument));
    QOIPP_CHECK_EQ(ec(qoypp::decode({enc.data(), enc.size()}, (d = qoypp::desc{}),
        {y.data(), y.size()}, {u.data(), u.size()}, {v.data(), v.size() - 1u}).ec),
        ec(qoypp::error::buffer_too_small));
    QOIPP_CHECK_EQ(d.width, 2u);
    QOIPP_CHECK_EQ(ec(qoypp::decode({nullptr, 4u}, (d = qoypp::desc{}),
        {y.data(), y.size()}, {u.data(), u.size()}, {v.data(), v.size()}).ec), ec(qoypp::error::invalid_argument));
    QOIPP_CHECK_EQ(ec(qoypp::decode({nullptr, 0}, (d = qoypp::desc{}),
        {y.data(), y.size()}, {u.data(), u.size()}, {v.data(), v.size()}).ec), ec(qoypp::error::truncated));
    QOIPP_CHECK_EQ(ec(qoypp::decode({enc.data(), 13u}, (d = qoypp::desc{}),
        {y.data(), y.size()}, {u.data(), u.size()}, {v.data(), v.size()}).ec), ec(qoypp::error::truncated));
    QOIPP_CHECK_EQ(ec(qoypp::decode({enc.data(), enc.size() - 1u}, (d = qoypp::desc{}),
        {y.data(), y.size()}, {u.data(), u.size()}, {v.data(), v.size()}).ec), ec(qoypp::error::truncated));
    QOIPP_CHECK_EQ(d.width, 2u);
    // Extra trailing byte is invalid data and retains header description.
    std::vector<std::uint8_t> extra = enc; extra.push_back(0u);
    QOIPP_CHECK_EQ(ec(qoypp::decode({extra.data(), extra.size()}, (d = qoypp::desc{}),
        {y.data(), y.size()}, {u.data(), u.size()}, {v.data(), v.size()}).ec),
        ec(qoypp::error::invalid_data));
    QOIPP_CHECK_EQ(d.width, 2u);
    // Invalid header does not modify desc.
    std::vector<std::uint8_t> bad = enc; bad[0] = 'x';
    d = qoypp::desc{77, 66, 5, 9};
    QOIPP_CHECK_EQ(ec(qoypp::decode({bad.data(), bad.size()}, d,
        {y.data(), y.size()}, {u.data(), u.size()}, {v.data(), v.size()}).ec), ec(qoypp::error::invalid_header));
    QOIPP_CHECK_EQ(d.width, 77u); QOIPP_CHECK_EQ(d.height, 66u); QOIPP_CHECK_EQ(d.format, 5u);
    QOIPP_CHECK_EQ(d.colorspace, 9u);
    // Descriptor retained on later chunk failure.
    std::vector<std::uint8_t> partial = header(2, 2, 3, 0);
    partial.push_back(0xFEu); partial.push_back(1); partial.push_back(2);
    d = qoypp::desc{};
    QOIPP_CHECK_EQ(ec(qoypp::decode({partial.data(), partial.size()}, d,
        {y.data(), y.size()}, {u.data(), u.size()}, {v.data(), v.size()}).ec), ec(qoypp::error::truncated));
    QOIPP_CHECK_EQ(d.width, 2u); QOIPP_CHECK_EQ(d.height, 2u);
    QOIPP_CHECK_EQ(static_cast<int>(d.format), static_cast<int>(qoypp::yuv420p));
    // Size overflow is checked before capacity and keeps desc.
    const std::uint32_t maxv = (std::numeric_limits<std::uint32_t>::max)();
    std::vector<std::uint8_t> huge = header(maxv, maxv, 4, 0);
    d = qoypp::desc{};
    qoypp::result r = qoypp::decode({huge.data(), huge.size()}, d,
        {nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0});
    QOIPP_CHECK_EQ(ec(r.ec), ec(qoypp::error::size_overflow));
    QOIPP_CHECK_EQ(d.width, maxv); QOIPP_CHECK_EQ(d.height, maxv);
    QOIPP_CHECK_EQ(static_cast<int>(d.format), static_cast<int>(qoypp::yuva420p));
    // Forced output alpha from a 3-channel stream fills 255; desc stays yuv420p.
    {
        std::vector<std::uint8_t> yy(4), uu(1), vv(1), aa(4);
        qoypp::desc dd{};
        r = qoypp::decode({enc.data(), enc.size()}, dd, {yy.data(), yy.size()}, {uu.data(), uu.size()},
                          {vv.data(), vv.size()}, {aa.data(), aa.size()});
        QOIPP_CHECK_EQ(ec(r.ec), ec(qoypp::error::ok));
        QOIPP_CHECK_EQ(r.size, 10u);
        for (std::size_t i = 0; i < 4; ++i) QOIPP_CHECK_EQ(aa[i], 255u);
        QOIPP_CHECK_EQ(static_cast<int>(dd.format), static_cast<int>(qoypp::yuv420p));
    }
    // Forced drop alpha from a 4-channel stream; desc stays yuva420p.
    {
        std::vector<std::uint8_t> enc4 = valid_stream_2x2(4);
        std::vector<std::uint8_t> yy(4), uu(1), vv(1);
        qoypp::desc dd{};
        r = qoypp::decode({enc4.data(), enc4.size()}, dd, {yy.data(), yy.size()},
                          {uu.data(), uu.size()}, {vv.data(), vv.size()});
        QOIPP_CHECK_EQ(ec(r.ec), ec(qoypp::error::ok));
        QOIPP_CHECK_EQ(r.size, 6u);
        QOIPP_CHECK_EQ(static_cast<int>(dd.format), static_cast<int>(qoypp::yuva420p));
    }
    // 4-plane output buffer validation applies to alpha buffer too.
    {
        std::vector<std::uint8_t> enc4 = valid_stream_2x2(4);
        QOIPP_CHECK_EQ(ec(qoypp::decode({enc4.data(), enc4.size()}, (d = qoypp::desc{}),
            {y.data(), y.size()}, {u.data(), u.size()}, {v.data(), v.size()}, {nullptr, 4u}).ec),
            ec(qoypp::error::invalid_argument));
        QOIPP_CHECK_EQ(ec(qoypp::decode({enc4.data(), enc4.size()}, d,
            {y.data(), y.size()}, {u.data(), u.size()}, {v.data(), v.size()}, {a.data(), 3u}).ec),
            ec(qoypp::error::buffer_too_small));
        QOIPP_CHECK_EQ(ec(qoypp::decode({enc4.data(), enc4.size()}, (d = qoypp::desc{}),
            {y.data(), y.size()}, {u.data(), u.size()}, {v.data(), v.size()}, {a.data(), a.size()}).ec),
            ec(qoypp::error::ok));
    }
}

QOIPP_TEST(errors_malformed_priority) {
    {
        std::vector<std::uint8_t> s = header(2, 2, 3, 0);
        s.push_back(0xF8u); s.push_back(0x00u);
        qoypp::desc d{};
        std::vector<std::uint8_t> y(4, 0xAA), u(1, 0xAA), v(1, 0xAA);
        QOIPP_CHECK_EQ(ec(qoypp::decode({s.data(), s.size()}, d,
            {y.data(), y.size()}, {u.data(), u.size()}, {v.data(), v.size()}).ec),
            ec(qoypp::error::invalid_data));
        for (std::size_t i = 0; i < 4; ++i) QOIPP_CHECK_EQ(y[i], 0xAAu);
    }
    const std::uint8_t tags[] = {0x00u, 0x80u, 0xC0u, 0xE0u, 0xF0u, 0xFEu};
    for (std::size_t i = 0; i < sizeof(tags); ++i) {
        std::vector<std::uint8_t> t = header(2, 2, 3, 0);
        t.push_back(tags[i]);
        qoypp::desc d{}; std::vector<std::uint8_t> y(4), u(1), v(1);
        QOIPP_CHECK_EQ(ec(qoypp::decode({t.data(), t.size()}, d,
            {y.data(), y.size()}, {u.data(), u.size()}, {v.data(), v.size()}).ec),
            ec(qoypp::error::truncated));
    }
    {
        std::vector<std::uint8_t> t = header(2, 2, 3, 0); t.push_back(0xFDu);
        qoypp::desc d{}; std::vector<std::uint8_t> y(4), u(1), v(1);
        QOIPP_CHECK_EQ(ec(qoypp::decode({t.data(), t.size()}, d,
            {y.data(), y.size()}, {u.data(), u.size()}, {v.data(), v.size()}).ec),
            ec(qoypp::error::truncated));
        t.push_back(0x80u);
        QOIPP_CHECK_EQ(ec(qoypp::decode({t.data(), t.size()}, d,
            {y.data(), y.size()}, {u.data(), u.size()}, {v.data(), v.size()}).ec),
            ec(qoypp::error::truncated));
    }
    {
        std::vector<std::uint8_t> t = header(2, 2, 3, 0);
        t.push_back(0xFDu); t.push_back(0x00u); append_eof(t);
        std::vector<std::uint8_t> y(4, 0xAA), u(1, 0xAA), v(1, 0xAA);
        qoypp::desc d{};
        const qoypp::result r = qoypp::decode({t.data(), t.size()}, d,
            {y.data(), y.size()}, {u.data(), u.size()}, {v.data(), v.size()});
        QOIPP_CHECK_EQ(ec(r.ec), ec(qoypp::error::invalid_data));
        QOIPP_CHECK_EQ(r.size, 0u);
        for (std::size_t i = 0; i < 4; ++i) QOIPP_CHECK_EQ(y[i], 0xAAu);
        QOIPP_CHECK_EQ(u[0], 0xAAu); QOIPP_CHECK_EQ(v[0], 0xAAu);
    }
    {
        std::vector<std::uint8_t> t = header(2, 2, 3, 0); t.push_back(0xFFu);
        qoypp::desc d{}; std::vector<std::uint8_t> y(4), u(1), v(1);
        QOIPP_CHECK_EQ(ec(qoypp::decode({t.data(), t.size()}, d,
            {y.data(), y.size()}, {u.data(), u.size()}, {v.data(), v.size()}).ec),
            ec(qoypp::error::invalid_data));
    }
    {
        std::vector<std::uint8_t> t = header(2, 2, 4, 0);
        t.push_back(0xF8u); t.push_back(1u);
        qoypp::desc d{}; std::vector<std::uint8_t> y(4), u(1), v(1), a(4);
        QOIPP_CHECK_EQ(ec(qoypp::decode({t.data(), t.size()}, d,
            {y.data(), y.size()}, {u.data(), u.size()}, {v.data(), v.size()}, {a.data(), a.size()}).ec),
            ec(qoypp::error::truncated));
        t.push_back(0xF8u);
        QOIPP_CHECK_EQ(ec(qoypp::decode({t.data(), t.size()}, d,
            {y.data(), y.size()}, {u.data(), u.size()}, {v.data(), v.size()}, {a.data(), a.size()}).ec),
            ec(qoypp::error::invalid_data));
        std::vector<std::uint8_t> t2 = header(2, 2, 4, 0);
        t2.push_back(0xF8u); t2.push_back(1u); t2.push_back(0xFFu);
        QOIPP_CHECK_EQ(ec(qoypp::decode({t2.data(), t2.size()}, d,
            {y.data(), y.size()}, {u.data(), u.size()}, {v.data(), v.size()}, {a.data(), a.size()}).ec),
            ec(qoypp::error::invalid_data));
        std::vector<std::uint8_t> t3 = header(2, 2, 4, 0); t3.push_back(0xF8u);
        QOIPP_CHECK_EQ(ec(qoypp::decode({t3.data(), t3.size()}, d,
            {y.data(), y.size()}, {u.data(), u.size()}, {v.data(), v.size()}, {a.data(), a.size()}).ec),
            ec(qoypp::error::truncated));
        std::vector<std::uint8_t> ok = header(2, 2, 4, 0);
        ok.push_back(0xF8u); ok.push_back(7u); ok.push_back(0xFCu); append_eof(ok);
        QOIPP_CHECK_EQ(ec(qoypp::decode({ok.data(), ok.size()}, d,
            {y.data(), y.size()}, {u.data(), u.size()}, {v.data(), v.size()}, {a.data(), a.size()}).ec),
            ec(qoypp::error::ok));
        QOIPP_CHECK_EQ(a[0], 7u); QOIPP_CHECK_EQ(a[3], 7u);
    }
    for (std::size_t n = 0; n < 14; ++n) {
        std::vector<std::uint8_t> t = header(2, 2, 3, 0); t.resize(n);
        qoypp::desc d{}; std::vector<std::uint8_t> y(4), u(1), v(1);
        QOIPP_CHECK_EQ(ec(qoypp::decode({t.data(), t.size()}, d,
            {y.data(), y.size()}, {u.data(), u.size()}, {v.data(), v.size()}).ec),
            ec(qoypp::error::truncated));
    }
    {
        std::vector<std::uint8_t> base = header(2, 2, 3, 0); base.push_back(0xFCu);
        qoypp::desc d{}; std::vector<std::uint8_t> y(4), u(1), v(1);
        for (std::size_t n = 0; n < 8; ++n) {
            std::vector<std::uint8_t> t = base;
            for (std::size_t i = 0; i < n; ++i) t.push_back(0xFFu);
            QOIPP_CHECK_EQ(ec(qoypp::decode({t.data(), t.size()}, d,
                {y.data(), y.size()}, {u.data(), u.size()}, {v.data(), v.size()}).ec),
                ec(qoypp::error::truncated));
        }
        for (std::size_t pos = 0; pos < 8; ++pos) {
            std::vector<std::uint8_t> t = base;
            for (std::size_t i = 0; i < 8; ++i) t.push_back(i == pos ? 0xFEu : 0xFFu);
            QOIPP_CHECK_EQ(ec(qoypp::decode({t.data(), t.size()}, d,
                {y.data(), y.size()}, {u.data(), u.size()}, {v.data(), v.size()}).ec),
                ec(qoypp::error::invalid_data));
        }
        std::vector<std::uint8_t> t = base;
        for (int i = 0; i < 8; ++i) t.push_back(0xFFu);
        t.push_back(0u);
        QOIPP_CHECK_EQ(ec(qoypp::decode({t.data(), t.size()}, d,
            {y.data(), y.size()}, {u.data(), u.size()}, {v.data(), v.size()}).ec),
            ec(qoypp::error::invalid_data));
    }
}

QOIPP_TEST(errors_range_validation) {
    const qoypp::desc d{2, 2, qoypp::yuv420p, 0};
    const std::uint8_t y[4] = {1,2,3,4};
    const std::uint8_t u[1] = {10};
    const std::uint8_t v[1] = {20};
    std::uint8_t out[64];
    std::memset(out, 0xCC, sizeof(out));
    auto r = qoypp::encode_range(d, y, y + 4, u, u + 1, v, v + 1, out);
    QOIPP_CHECK_EQ(ec(r.ec), ec(qoypp::error::ok));
    QOIPP_CHECK_EQ(r.out, out + r.size);
    auto rw = qoypp::encode_range(d, y, y + 3, u, u + 1, v, v + 1, out);
    QOIPP_CHECK_EQ(ec(rw.ec), ec(qoypp::error::wrong_size));
    QOIPP_CHECK_EQ(rw.size, 0u);
    QOIPP_CHECK_EQ(rw.out, out);
    QOIPP_CHECK_EQ(ec(qoypp::encode_range(qoypp::desc{2,2,qoypp::yuva420p,0},
        y, y + 4, u, u + 1, v, v + 1, out).ec), ec(qoypp::error::invalid_argument));
    QOIPP_CHECK_EQ(ec(qoypp::encode_range(d, y, y + 4, u, u + 1, v, v + 1, y, y + 4, out).ec),
        ec(qoypp::error::invalid_argument));
    const std::uint32_t maxv = (std::numeric_limits<std::uint32_t>::max)();
    QOIPP_CHECK_EQ(ec(qoypp::encode_range(qoypp::desc{maxv,maxv,qoypp::yuv420p,0},
        y, y, u, u, v, v, out).ec), ec(qoypp::error::size_overflow));

    const std::vector<std::uint8_t> enc = valid_stream_2x2(3);
    std::uint8_t dy[4] = {0xAA,0xAA,0xAA,0xAA}, du[1] = {0xAA}, dv[1] = {0xAA};
    std::uint8_t da[4] = {0xAA,0xAA,0xAA,0xAA};
    qoypp::desc img{7, 7, 7, 7};
    auto rr = qoypp::decode_range(enc.data(), enc.data() + enc.size(), dy, du, dv, &img);
    QOIPP_CHECK_EQ(ec(rr.ec), ec(qoypp::error::ok));
    QOIPP_CHECK_EQ(rr.size, 6u);
    QOIPP_CHECK_EQ(std::get<0>(rr.out), dy + 4);
    QOIPP_CHECK_EQ(std::get<1>(rr.out), du + 1);
    QOIPP_CHECK_EQ(std::get<2>(rr.out), dv + 1);
    QOIPP_CHECK_EQ(img.width, 2u);
    QOIPP_CHECK_EQ(static_cast<int>(img.format), static_cast<int>(qoypp::yuv420p));
    std::vector<std::uint8_t> bad = enc; bad[0] = 'x';
    qoypp::desc untouched{7, 7, 7, 7};
    auto rb = qoypp::decode_range(bad.data(), bad.data() + bad.size(), dy, du, dv, &untouched);
    QOIPP_CHECK_EQ(ec(rb.ec), ec(qoypp::error::invalid_header));
    QOIPP_CHECK_EQ(untouched.width, 7u);
    QOIPP_CHECK_EQ(std::get<0>(rb.out), dy);
    auto rt = qoypp::decode_range(bad.data(), bad.data() + 5, dy, du, dv, nullptr);
    QOIPP_CHECK_EQ(ec(rt.ec), ec(qoypp::error::truncated));
    auto rnull = qoypp::decode_range(enc.data(), enc.data() + enc.size(), dy, du, dv, nullptr);
    QOIPP_CHECK_EQ(ec(rnull.ec), ec(qoypp::error::ok));
    std::vector<std::uint8_t> extra = enc; extra.push_back(0u);
    auto re = qoypp::decode_range(extra.data(), extra.data() + extra.size(), dy, du, dv, nullptr);
    QOIPP_CHECK_EQ(ec(re.ec), ec(qoypp::error::invalid_data));
    std::uint8_t nvy[4] = {0}, nvuv[2] = {0};
    auto rnv = qoypp::decode_range(enc.data(), enc.data() + enc.size(), nvy, nvuv, nullptr);
    QOIPP_CHECK_EQ(ec(rnv.ec), ec(qoypp::error::ok));
    QOIPP_CHECK_EQ(rnv.size, 6u);
    QOIPP_CHECK_EQ(nvy[0], 1u); QOIPP_CHECK_EQ(nvy[1], 3u);
    QOIPP_CHECK_EQ(nvuv[0], 10u); QOIPP_CHECK_EQ(nvuv[1], 20u);
    QOIPP_CHECK_EQ(std::get<0>(rnv.out), nvy + 4);
    QOIPP_CHECK_EQ(std::get<1>(rnv.out), nvuv + 2);
    const std::vector<std::uint8_t> enc4 = valid_stream_2x2(4);
    auto ra = qoypp::decode_range(enc4.data(), enc4.data() + enc4.size(), dy, du, dv, da, nullptr);
    QOIPP_CHECK_EQ(ec(ra.ec), ec(qoypp::error::ok));
    QOIPP_CHECK_EQ(ra.size, 10u);
    QOIPP_CHECK_EQ(da[0], 128u); QOIPP_CHECK_EQ(da[3], 128u);
    std::vector<std::uint8_t> huge = header(maxv, maxv, 3, 0);
    qoypp::desc hd{};
    auto rh = qoypp::decode_range(huge.data(), huge.data() + huge.size(), dy, du, dv, &hd);
    QOIPP_CHECK_EQ(ec(rh.ec), ec(qoypp::error::size_overflow));
    QOIPP_CHECK_EQ(hd.width, maxv);
}
