#include "test_framework.hpp"
#include "qoypp_test_util.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <deque>
#include <iterator>
#include <limits>
#include <tuple>
#include <type_traits>
#include <vector>

using namespace qoypp_test_util;

namespace {

int ec(qoypp::error e) { return static_cast<int>(e); }

std::vector<std::uint8_t> header_bytes(std::uint32_t w, std::uint32_t h, std::uint8_t ch, std::uint8_t cs) {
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

std::vector<std::uint8_t> encode_fixture_2x2() {
    std::vector<std::uint8_t> s = header_bytes(2, 2, 3, 0);
    s.push_back(0xFEu);
    s.push_back(1u); s.push_back(2u); s.push_back(3u); s.push_back(4u); s.push_back(10u); s.push_back(20u);
    append_eof(s);
    return s;
}


struct ra_input_control {
    const std::uint8_t* base;
    long throw_at_pos;
    bool throw_subtract;
};

struct throwing_ra_input {
    using iterator_category = std::random_access_iterator_tag;
    using value_type = std::uint8_t;
    using difference_type = std::ptrdiff_t;
    using pointer = const std::uint8_t*;
    using reference = const std::uint8_t&;
    ra_input_control* ctrl;
    std::ptrdiff_t pos;
    throwing_ra_input() : ctrl(nullptr), pos(0) {}
    throwing_ra_input(ra_input_control* c, std::ptrdiff_t p) : ctrl(c), pos(p) {}
    const std::uint8_t& operator*() const {
        if (ctrl->throw_at_pos >= 0 && pos >= ctrl->throw_at_pos) throw 11;
        return ctrl->base[pos];
    }
    throwing_ra_input& operator++() {
        ++pos;
        if (ctrl->throw_at_pos >= 0 && pos >= ctrl->throw_at_pos) throw 12;
        return *this;
    }
    bool operator==(const throwing_ra_input& o) const { return pos == o.pos; }
    bool operator!=(const throwing_ra_input& o) const { return pos != o.pos; }
    throwing_ra_input operator+(std::ptrdiff_t n) const {
        const std::ptrdiff_t np = pos + n;
        if (ctrl->throw_at_pos >= 0 && np >= ctrl->throw_at_pos) throw 13;
        return throwing_ra_input(ctrl, np);
    }
    std::ptrdiff_t operator-(const throwing_ra_input& o) const {
        if (ctrl->throw_subtract) throw 14;
        return pos - o.pos;
    }
};

struct input_control {
    const std::uint8_t* base;
    long throw_at_pos;
};

struct single_pass_input {
    using iterator_category = std::input_iterator_tag;
    using value_type = std::uint8_t;
    using difference_type = std::ptrdiff_t;
    using pointer = const std::uint8_t*;
    using reference = const std::uint8_t&;
    input_control* ctrl;
    std::ptrdiff_t pos;
    single_pass_input() : ctrl(nullptr), pos(0) {}
    single_pass_input(input_control* c, std::ptrdiff_t p) : ctrl(c), pos(p) {}
    const std::uint8_t& operator*() const {
        if (ctrl->throw_at_pos >= 0 && pos >= ctrl->throw_at_pos) throw 21;
        return ctrl->base[pos];
    }
    single_pass_input& operator++() {
        ++pos;
        if (ctrl->throw_at_pos >= 0 && pos >= ctrl->throw_at_pos) throw 22;
        return *this;
    }
    bool operator==(const single_pass_input& o) const { return pos == o.pos; }
    bool operator!=(const single_pass_input& o) const { return pos != o.pos; }
};

struct throwing_output_control {
    std::vector<std::uint8_t>* out;
    long throw_at_pos;
};

struct throwing_output {
    using iterator_category = std::output_iterator_tag;
    using value_type = void;
    using difference_type = std::ptrdiff_t;
    using pointer = void;
    using reference = void;
    throwing_output_control* ctrl;
    std::ptrdiff_t pos;
    throwing_output() : ctrl(nullptr), pos(0) {}
    throwing_output(throwing_output_control* c, std::ptrdiff_t p) : ctrl(c), pos(p) {}
    throwing_output& operator*() { return *this; }
    throwing_output& operator=(std::uint8_t v) {
        if (ctrl->throw_at_pos >= 0 && pos >= ctrl->throw_at_pos) throw 31;
        if (static_cast<std::size_t>(pos) >= ctrl->out->size()) ctrl->out->resize(static_cast<std::size_t>(pos) + 1u);
        (*ctrl->out)[static_cast<std::size_t>(pos)] = v;
        return *this;
    }
    throwing_output& operator++() { ++pos; return *this; }
};

struct throwing_ra_output_control {
    std::vector<std::uint8_t>* out;
    long throw_at_pos;
};

struct throwing_ra_output {
    using iterator_category = std::random_access_iterator_tag;
    using value_type = std::uint8_t;
    using difference_type = std::ptrdiff_t;
    using pointer = std::uint8_t*;
    using reference = std::uint8_t&;
    throwing_ra_output_control* ctrl;
    std::ptrdiff_t pos;
    throwing_ra_output() : ctrl(nullptr), pos(0) {}
    throwing_ra_output(throwing_ra_output_control* c, std::ptrdiff_t p) : ctrl(c), pos(p) {}
    throwing_ra_output& operator*() { return *this; }
    throwing_ra_output& operator=(std::uint8_t v) {
        if (ctrl->throw_at_pos >= 0 && pos >= ctrl->throw_at_pos) throw 41;
        if (static_cast<std::size_t>(pos) >= ctrl->out->size()) ctrl->out->resize(static_cast<std::size_t>(pos) + 1u);
        (*ctrl->out)[static_cast<std::size_t>(pos)] = v;
        return *this;
    }
    throwing_ra_output& operator++() { ++pos; return *this; }
    throwing_ra_output operator+(std::ptrdiff_t n) const { return throwing_ra_output(ctrl, pos + n); }
    std::ptrdiff_t operator-(const throwing_ra_output& o) const { return pos - o.pos; }
    bool operator==(const throwing_ra_output& o) const { return pos == o.pos; }
    bool operator!=(const throwing_ra_output& o) const { return pos != o.pos; }
};

template <class Fn>
bool throws_int(Fn fn) {
    try { fn(); } catch (int) { return true; }
    return false;
}

} // namespace

QOIPP_TEST(range_encode_iterators_and_errors) {
    const std::uint8_t formats[3] = {qoypp::yuv420p, qoypp::yuva420p, qoypp::nv12};
    for (int fi = 0; fi < 3; ++fi) {
        for (int si = 0; si < 3; ++si) {
            const std::uint32_t sizes[][2] = {{1,1},{5,4},{9,7}};
            const image im = make_image(sizes[si][0], sizes[si][1], formats[fi], si + 1,
                                        static_cast<std::uint32_t>(fi * 13 + si + 3));
            std::vector<std::uint8_t> enc;
            QOIPP_CHECK_EQ(ec(encode_whole(im, enc).ec), ec(qoypp::error::ok));
            const std::size_t bound = static_cast<std::size_t>(qoypp::encode_bound(im.desc()).size);
            const std::size_t yc = im.y.size();
            const std::size_t cc = im.u.size();
            // Pointer iterators and raw pointer output.
            {
                std::vector<std::uint8_t> out(bound, 0xEEu);
                if (im.format == qoypp::yuv420p) {
                    const auto r = qoypp::encode_range(im.desc(), im.y.data(), im.y.data() + yc,
                        im.u.data(), im.u.data() + cc, im.v.data(), im.v.data() + cc, out.data());
                    QOIPP_CHECK_EQ(ec(r.ec), ec(qoypp::error::ok));
                    QOIPP_CHECK_EQ(r.size, enc.size());
                    QOIPP_CHECK_EQ(r.out, out.data() + r.size);
                } else if (im.format == qoypp::yuva420p) {
                    const auto r = qoypp::encode_range(im.desc(), im.y.data(), im.y.data() + yc,
                        im.u.data(), im.u.data() + cc, im.v.data(), im.v.data() + cc,
                        im.a.data(), im.a.data() + yc, out.data());
                    QOIPP_CHECK_EQ(ec(r.ec), ec(qoypp::error::ok));
                    QOIPP_CHECK_EQ(r.out, out.data() + r.size);
                } else {
                    const auto r = qoypp::encode_range(im.desc(), im.y.data(), im.y.data() + yc,
                        im.uv.data(), im.uv.data() + im.uv.size(), out.data());
                    QOIPP_CHECK_EQ(ec(r.ec), ec(qoypp::error::ok));
                    QOIPP_CHECK_EQ(r.out, out.data() + r.size);
                }
                QOIPP_CHECK(std::equal(enc.begin(), enc.end(), out.begin()));
            }
            // Vector and deque input iterators; vector output iterator and back_insert output.
            {
                std::vector<std::uint8_t> out(bound, 0u);
                std::deque<std::uint8_t> dy(im.y.begin(), im.y.end());
                std::deque<std::uint8_t> du(im.u.begin(), im.u.end());
                std::deque<std::uint8_t> dv(im.v.begin(), im.v.end());
                if (im.format == qoypp::yuv420p) {
                    const auto r = qoypp::encode_range(im.desc(), im.y.begin(), im.y.end(),
                        du.begin(), du.end(), dv.begin(), dv.end(), out.begin());
                    QOIPP_CHECK_EQ(ec(r.ec), ec(qoypp::error::ok));
                    QOIPP_CHECK(r.out == out.begin() + static_cast<std::ptrdiff_t>(r.size));
                } else if (im.format == qoypp::yuva420p) {
                    std::deque<std::uint8_t> da(im.a.begin(), im.a.end());
                    const auto r = qoypp::encode_range(im.desc(), im.y.begin(), im.y.end(),
                        du.begin(), du.end(), dv.begin(), dv.end(), da.begin(), da.end(), out.begin());
                    QOIPP_CHECK_EQ(ec(r.ec), ec(qoypp::error::ok));
                    QOIPP_CHECK(r.out == out.begin() + static_cast<std::ptrdiff_t>(r.size));
                } else {
                    std::vector<std::uint8_t> duv(im.uv.begin(), im.uv.end());
                    const auto r = qoypp::encode_range(im.desc(), im.y.begin(), im.y.end(),
                        duv.begin(), duv.end(), out.begin());
                    QOIPP_CHECK_EQ(ec(r.ec), ec(qoypp::error::ok));
                }
                QOIPP_CHECK(std::equal(enc.begin(), enc.end(), out.begin()));
            }
            {
                std::vector<std::uint8_t> out;
                out.reserve(enc.size());
                if (im.format == qoypp::yuv420p) {
                    const auto r = qoypp::encode_range(im.desc(), im.y.data(), im.y.data() + yc,
                        im.u.data(), im.u.data() + cc, im.v.data(), im.v.data() + cc,
                        std::back_inserter(out));
                    QOIPP_CHECK_EQ(ec(r.ec), ec(qoypp::error::ok));
                } else if (im.format == qoypp::yuva420p) {
                    const auto r = qoypp::encode_range(im.desc(), im.y.data(), im.y.data() + yc,
                        im.u.data(), im.u.data() + cc, im.v.data(), im.v.data() + cc,
                        im.a.data(), im.a.data() + yc, std::back_inserter(out));
                    QOIPP_CHECK_EQ(ec(r.ec), ec(qoypp::error::ok));
                } else {
                    const auto r = qoypp::encode_range(im.desc(), im.y.data(), im.y.data() + yc,
                        im.uv.data(), im.uv.data() + im.uv.size(), std::back_inserter(out));
                    QOIPP_CHECK_EQ(ec(r.ec), ec(qoypp::error::ok));
                }
                QOIPP_CHECK(out == enc);
            }
        }
    }
    // Exceptions in encode_range iterators.
    {
        const image im = make_image(5, 4, qoypp::yuv420p, 1, 55);
        std::vector<std::uint8_t> enc;
        QOIPP_CHECK_EQ(ec(encode_whole(im, enc).ec), ec(qoypp::error::ok));
        std::vector<std::uint8_t> out(static_cast<std::size_t>(qoypp::encode_bound(im.desc()).size), 0xCCu);
        ra_input_control cy{im.y.data(), -1, true};
        ra_input_control cu{im.u.data(), -1, false};
        ra_input_control cv{im.v.data(), -1, false};
        bool threw = throws_int([&]() {
            qoypp::encode_range(im.desc(), throwing_ra_input(&cy, 0), throwing_ra_input(&cy, static_cast<std::ptrdiff_t>(im.y.size())),
                throwing_ra_input(&cu, 0), throwing_ra_input(&cu, static_cast<std::ptrdiff_t>(im.u.size())),
                throwing_ra_input(&cv, 0), throwing_ra_input(&cv, static_cast<std::ptrdiff_t>(im.v.size())), out.data());
        });
        QOIPP_CHECK(threw);
        QOIPP_CHECK(out[0] == 0xCCu);
        // Throw during block reads: header has already been written.
        ra_input_control cy2{im.y.data(), 4, false};
        threw = throws_int([&]() {
            qoypp::encode_range(im.desc(), throwing_ra_input(&cy2, 0), throwing_ra_input(&cy2, static_cast<std::ptrdiff_t>(im.y.size())),
                throwing_ra_input(&cu, 0), throwing_ra_input(&cu, static_cast<std::ptrdiff_t>(im.u.size())),
                throwing_ra_input(&cv, 0), throwing_ra_input(&cv, static_cast<std::ptrdiff_t>(im.v.size())), out.data());
        });
        QOIPP_CHECK(threw);
        for (std::size_t i = 0; i < 14u; ++i) QOIPP_CHECK_EQ(out[i], enc[i]);
    }
    {
        const image im = make_image(5, 4, qoypp::yuv420p, 1, 56);
        std::vector<std::uint8_t> enc;
        QOIPP_CHECK_EQ(ec(encode_whole(im, enc).ec), ec(qoypp::error::ok));
        std::vector<std::uint8_t> out(enc.size(), 0xCCu);
        throwing_output_control ctl{&out, -1};
        bool threw = throws_int([&]() {
            qoypp::encode_range(im.desc(), im.y.data(), im.y.data() + im.y.size(),
                im.u.data(), im.u.data() + im.u.size(), im.v.data(), im.v.data() + im.v.size(),
                throwing_output(&ctl, 0));
        });
        QOIPP_CHECK(!threw);
        QOIPP_CHECK(out == enc);
        throwing_output_control ctl2{&out, 3};
        threw = throws_int([&]() {
            qoypp::encode_range(im.desc(), im.y.data(), im.y.data() + im.y.size(),
                im.u.data(), im.u.data() + im.u.size(), im.v.data(), im.v.data() + im.v.size(),
                throwing_output(&ctl2, 0));
        });
        QOIPP_CHECK(threw);
        QOIPP_CHECK(out[0] == enc[0] && out[2] == enc[2]);
    }
    // Format/arity mismatch and length errors.
    {
        const std::uint8_t y[4] = {1,2,3,4};
        const std::uint8_t u[1] = {10};
        const std::uint8_t v[1] = {20};
        std::uint8_t out[80];
        std::memset(out, 0xCC, sizeof(out));
        const qoypp::desc d{2, 2, qoypp::yuv420p, 0};
        const auto r = qoypp::encode_range(d, y, y + 4, u, u + 1, v, v + 1, out);
        QOIPP_CHECK_EQ(ec(r.ec), ec(qoypp::error::ok));
        QOIPP_CHECK_EQ(static_cast<std::size_t>(r.size), 14u + 5u + 8u);
        const auto rw = qoypp::encode_range(d, y, y + 3, u, u + 1, v, v + 1, out);
        QOIPP_CHECK_EQ(ec(rw.ec), ec(qoypp::error::wrong_size));
        QOIPP_CHECK_EQ(rw.size, 0u);
        QOIPP_CHECK_EQ(rw.out, out + 0);
        QOIPP_CHECK_EQ(ec(qoypp::encode_range(qoypp::desc{2,2,qoypp::yuva420p,0},
            y, y + 4, u, u + 1, v, v + 1, out).ec), ec(qoypp::error::invalid_argument));
        QOIPP_CHECK_EQ(ec(qoypp::encode_range(d, y, y + 4, u, u + 1, v, v + 1, y, y + 4, out).ec),
            ec(qoypp::error::invalid_argument));
        QOIPP_CHECK_EQ(ec(qoypp::encode_range(qoypp::desc{2,2,qoypp::yuv422p,0},
            y, y + 4, u, u + 1, v, v + 1, out).ec), ec(qoypp::error::invalid_argument));
        QOIPP_CHECK_EQ(ec(qoypp::encode_range(qoypp::desc{2,2,qoypp::yuv420p,2},
            y, y + 4, u, u + 1, v, v + 1, out).ec), ec(qoypp::error::invalid_argument));
    }
}

QOIPP_TEST(range_decode_iterators_and_errors) {
    const std::uint8_t formats[3] = {qoypp::yuv420p, qoypp::yuva420p, qoypp::nv12};
    for (int fi = 0; fi < 3; ++fi) {
        for (int si = 0; si < 3; ++si) {
            const std::uint32_t sizes[][2] = {{1,1},{5,4},{9,7}};
            const image im = make_image(sizes[si][0], sizes[si][1], formats[fi], si + 2,
                                        static_cast<std::uint32_t>(fi * 19 + si + 7));
            std::vector<std::uint8_t> enc;
            QOIPP_CHECK_EQ(ec(encode_whole(im, enc).ec), ec(qoypp::error::ok));
            const std::size_t cw = chroma_width(im.width);
            const std::size_t ch = chroma_height(im.height);
            const std::size_t yn = im.y.size();
            const std::size_t cn = cw * ch;
            const bool alpha = im.format == qoypp::yuva420p;
            std::vector<std::uint8_t> y(yn), u(cn), v(cn), a(alpha ? yn : 0u), uv(cn * 2u);
            qoypp::desc d{};
            if (alpha) {
                const auto r = qoypp::decode_range(enc.begin(), enc.end(),
                    y.begin(), u.begin(), v.begin(), a.begin(), &d);
                QOIPP_CHECK_EQ(ec(r.ec), ec(qoypp::error::ok));
                QOIPP_CHECK(std::get<0>(r.out) == y.begin() + static_cast<std::ptrdiff_t>(yn));
                QOIPP_CHECK(std::get<1>(r.out) == u.begin() + static_cast<std::ptrdiff_t>(cn));
                QOIPP_CHECK(std::get<2>(r.out) == v.begin() + static_cast<std::ptrdiff_t>(cn));
                QOIPP_CHECK(std::get<3>(r.out) == a.begin() + static_cast<std::ptrdiff_t>(yn));
                QOIPP_CHECK(a == im.a);
            } else {
                const auto r = qoypp::decode_range(enc.data(), enc.data() + enc.size(),
                    y.data(), u.data(), v.data(), &d);
                QOIPP_CHECK_EQ(ec(r.ec), ec(qoypp::error::ok));
                QOIPP_CHECK_EQ(std::get<0>(r.out), y.data() + yn);
                QOIPP_CHECK_EQ(std::get<1>(r.out), u.data() + cn);
                QOIPP_CHECK_EQ(std::get<2>(r.out), v.data() + cn);
            }
            QOIPP_CHECK(y == im.y && u == im.u && v == im.v);
            QOIPP_CHECK_EQ(static_cast<int>(d.format), static_cast<int>(alpha ? qoypp::yuva420p : qoypp::yuv420p));
            // Single-pass input iterator and vector output into nv12.
            {
                input_control ctl{enc.data(), -1};
                std::vector<std::uint8_t> nvy(yn), nvuv(cn * 2u);
                qoypp::desc d2{};
                const auto r = qoypp::decode_range(single_pass_input(&ctl, 0),
                    single_pass_input(&ctl, static_cast<std::ptrdiff_t>(enc.size())),
                    nvy.begin(), nvuv.begin(), &d2);
                QOIPP_CHECK_EQ(ec(r.ec), ec(qoypp::error::ok));
                QOIPP_CHECK(nvy == im.y);
                for (std::size_t i = 0; i < cn; ++i) {
                    QOIPP_CHECK_EQ(nvuv[2u * i], im.u[i]);
                    QOIPP_CHECK_EQ(nvuv[2u * i + 1u], im.v[i]);
                }
                QOIPP_CHECK_EQ(d2.width, im.width);
            }
            // Deque output and explicit nullptr image.
            {
                std::deque<std::uint8_t> dy(yn, 0u), du(cn, 0u), dv(cn, 0u);
                const auto r = qoypp::decode_range(enc.begin(), enc.end(), dy.begin(), du.begin(), dv.begin(), nullptr);
                QOIPP_CHECK_EQ(ec(r.ec), ec(qoypp::error::ok));
                QOIPP_CHECK(std::equal(dy.begin(), dy.end(), im.y.begin()));
                QOIPP_CHECK(std::equal(du.begin(), du.end(), im.u.begin()));
            }
        }
    }
    // Partial failure counts and output iterator offsets.
    {
        std::vector<std::uint8_t> s = header_bytes(4, 2, 3, 0);
        s.push_back(0xFEu);
        s.push_back(1u); s.push_back(2u); s.push_back(3u); s.push_back(4u); s.push_back(10u); s.push_back(20u);
        s.push_back(0xFDu); s.push_back(0x00u); append_eof(s);
        std::vector<std::uint8_t> y(8, 0xAAu), u(2, 0xAAu), v(2, 0xAAu);
        qoypp::desc d{};
        const auto r = qoypp::decode_range(s.data(), s.data() + s.size(), y.data(), u.data(), v.data(), &d);
        QOIPP_CHECK_EQ(ec(r.ec), ec(qoypp::error::invalid_data));
        QOIPP_CHECK_EQ(r.size, 6u);
        QOIPP_CHECK_EQ(std::get<0>(r.out), y.data() + 4);
        QOIPP_CHECK_EQ(std::get<1>(r.out), u.data() + 1);
        QOIPP_CHECK_EQ(std::get<2>(r.out), v.data() + 1);
        QOIPP_CHECK_EQ(d.width, 4u);
        QOIPP_CHECK_EQ(y[0], 1u); QOIPP_CHECK_EQ(y[1], 3u); QOIPP_CHECK_EQ(y[2], 0xAAu);
    }
    // Header errors leave image untouched; overflow fills it and returns size_overflow.
    {
        const std::vector<std::uint8_t> enc = encode_fixture_2x2();
        std::uint8_t y[4] = {0xAA,0xAA,0xAA,0xAA}, u[1] = {0xAA}, v[1] = {0xAA};
        qoypp::desc img{7, 7, 7, 7};
        const auto rt = qoypp::decode_range(enc.data(), enc.data() + 5, y, u, v, &img);
        QOIPP_CHECK_EQ(ec(rt.ec), ec(qoypp::error::truncated));
        QOIPP_CHECK_EQ(img.width, 7u);
        QOIPP_CHECK_EQ(std::get<0>(rt.out), y);
        std::vector<std::uint8_t> bad = enc; bad[0] = 'z';
        const auto rb = qoypp::decode_range(bad.data(), bad.data() + bad.size(), y, u, v, &img);
        QOIPP_CHECK_EQ(ec(rb.ec), ec(qoypp::error::invalid_header));
        QOIPP_CHECK_EQ(img.width, 7u);
        const std::uint32_t maxv = (std::numeric_limits<std::uint32_t>::max)();
        std::vector<std::uint8_t> huge = header_bytes(maxv, maxv, 3, 0);
        qoypp::desc hd{};
        const auto rh = qoypp::decode_range(huge.data(), huge.data() + huge.size(), y, u, v, &hd);
        QOIPP_CHECK_EQ(ec(rh.ec), ec(qoypp::error::size_overflow));
        QOIPP_CHECK_EQ(hd.width, maxv);
        QOIPP_CHECK_EQ(std::get<0>(rh.out), y);
    }
    // Input iterator exception after valid header preserves desc and partial output.
    {
        std::vector<std::uint8_t> s = header_bytes(4, 2, 3, 0);
        s.push_back(0xFEu);
        s.push_back(1u); s.push_back(2u); s.push_back(3u); s.push_back(4u); s.push_back(10u); s.push_back(20u); append_eof(s);
        std::vector<std::uint8_t> y(8, 0xAAu), u(2, 0xAAu), v(2, 0xAAu);
        qoypp::desc d{7, 7, 7, 7};
        input_control ctl{s.data(), 15};
        bool threw = throws_int([&]() {
            qoypp::decode_range(single_pass_input(&ctl, 0), single_pass_input(&ctl, static_cast<std::ptrdiff_t>(s.size())),
                y.data(), u.data(), v.data(), &d);
        });
        QOIPP_CHECK(threw);
        QOIPP_CHECK_EQ(d.width, 4u);
        QOIPP_CHECK_EQ(y[0], 0xAAu);
    }
    // Output iterator exception after header: desc retained, partial output kept.
    {
        const std::vector<std::uint8_t> enc = encode_fixture_2x2();
        std::vector<std::uint8_t> ybuf(4, 0xAAu), ubuf(1, 0xAAu), vbuf(1, 0xAAu);
        throwing_ra_output_control cy{&ybuf, -1}, cu{&ubuf, -1}, cv{&vbuf, -1};
        qoypp::desc d{};
        bool threw = throws_int([&]() {
            qoypp::decode_range(enc.data(), enc.data() + enc.size(),
                throwing_ra_output(&cy, 0), throwing_ra_output(&cu, 0), throwing_ra_output(&cv, 0), &d);
        });
        QOIPP_CHECK(!threw);
        QOIPP_CHECK_EQ(d.width, 2u);
        QOIPP_CHECK_EQ(ybuf[0], 1u);
        // Throw on the first assignment after the header.
        std::fill(ybuf.begin(), ybuf.end(), 0xAAu);
        throwing_ra_output_control cy2{&ybuf, 0};
        d = qoypp::desc{7, 7, 7, 7};
        threw = throws_int([&]() {
            qoypp::decode_range(enc.data(), enc.data() + enc.size(),
                throwing_ra_output(&cy2, 0), throwing_ra_output(&cu, 0), throwing_ra_output(&cv, 0), &d);
        });
        QOIPP_CHECK(threw);
        QOIPP_CHECK_EQ(d.width, 2u);
        QOIPP_CHECK_EQ(ybuf[0], 0xAAu);
    }
}
