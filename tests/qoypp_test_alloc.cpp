#include "test_framework.hpp"
#include "qoypp_test_util.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <new>
#include <vector>

namespace {
bool g_counting = false;
std::size_t g_allocations = 0;
}

void* operator new(std::size_t n) {
    if (g_counting) ++g_allocations;
    void* p = std::malloc(n == 0 ? 1 : n);
    if (p == nullptr) throw std::bad_alloc();
    return p;
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void* operator new[](std::size_t n) {
    if (g_counting) ++g_allocations;
    void* p = std::malloc(n == 0 ? 1 : n);
    if (p == nullptr) throw std::bad_alloc();
    return p;
}
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }

using namespace qoypp_test_util;

namespace {

struct fixed_sink {
    std::uint8_t* out;
    std::size_t cap;
    std::size_t pos;
    bool write(const std::uint8_t* data, std::size_t n) noexcept {
        if (n == 0) return false;
        if (n > cap - pos) return false;
        std::memcpy(out + pos, data, n);
        pos += n;
        return true;
    }
};

} // namespace

QOIPP_TEST(no_dynamic_allocation) {
    const std::uint8_t formats[3] = {qoypp::yuv420p, qoypp::yuva420p, qoypp::nv12};
    for (int fi = 0; fi < 3; ++fi) {
        const image im = make_image(7, 5, formats[fi], fi + 1, static_cast<std::uint32_t>(fi + 91));
        const qoypp::desc d = im.desc();
        const std::size_t bound = static_cast<std::size_t>(qoypp::encode_bound(d).size);

        std::vector<std::uint8_t> enc2(bound, 0u);
        std::vector<std::uint8_t> out(static_cast<std::size_t>(im.y.size() + im.u.size() + im.v.size() + im.a.size() + im.uv.size()), 0u);
        std::vector<std::uint8_t> y(im.y.size()), u(im.u.size()), v(im.v.size()), a(im.a.size()), uv(im.uv.size());
        std::vector<std::uint8_t> y2(im.y.size()), u2(im.u.size()), v2(im.v.size()), a2(im.a.size()), uv2(im.uv.size());
        std::uint8_t stream_buf[512];
        std::vector<std::uint8_t> z(im.y.size()), zu(im.u.size()), zv(im.v.size()), za(im.a.size()), zuv(im.uv.size());
        qoypp::desc dd{};
        qoypp::result r1{}, r2{}, r3{}, r4{}, r5{}, r6{};
        qoypp::result r7{}, r8{};
        bool ok = false;
        g_allocations = 0;
        g_counting = true;
        r1 = qoypp::encode_bound(d);
        if (im.format == qoypp::yuv420p) {
            r2 = qoypp::encode(d, {im.y.data(), im.y.size()}, {im.u.data(), im.u.size()},
                              {im.v.data(), im.v.size()}, {enc2.data(), enc2.size()});
            const auto rr = qoypp::encode_range(d, im.y.data(), im.y.data() + im.y.size(),
                im.u.data(), im.u.data() + im.u.size(), im.v.data(), im.v.data() + im.v.size(), enc2.data());
            ok = rr.ec == qoypp::error::ok;
        } else if (im.format == qoypp::yuva420p) {
            r2 = qoypp::encode(d, {im.y.data(), im.y.size()}, {im.u.data(), im.u.size()},
                              {im.v.data(), im.v.size()}, {im.a.data(), im.a.size()}, {enc2.data(), enc2.size()});
            const auto rr = qoypp::encode_range(d, im.y.data(), im.y.data() + im.y.size(),
                im.u.data(), im.u.data() + im.u.size(), im.v.data(), im.v.data() + im.v.size(),
                im.a.data(), im.a.data() + im.a.size(), enc2.data());
            ok = rr.ec == qoypp::error::ok;
        } else {
            r2 = qoypp::encode(d, {im.y.data(), im.y.size()}, {im.uv.data(), im.uv.size()},
                              {enc2.data(), enc2.size()});
            const auto rr = qoypp::encode_range(d, im.y.data(), im.y.data() + im.y.size(),
                im.uv.data(), im.uv.data() + im.uv.size(), enc2.data());
            ok = rr.ec == qoypp::error::ok;
        }
        r3.ec = qoypp::peek_header({enc2.data(), enc2.size()}, dd);
        r4 = qoypp::decode_size({enc2.data(), enc2.size()}, 0);
        if (im.format == qoypp::yuv420p) {
            r5 = qoypp::decode({enc2.data(), (std::size_t)r2.size}, dd,
                {y.data(), y.size()}, {u.data(), u.size()}, {v.data(), v.size()});
            const auto rr = qoypp::decode_range(enc2.data(), enc2.data() + r2.size,
                y2.data(), u2.data(), v2.data(), nullptr);
            ok = ok && rr.ec == qoypp::error::ok;
        } else if (im.format == qoypp::yuva420p) {
            r5 = qoypp::decode({enc2.data(), (std::size_t)r2.size}, dd,
                {y.data(), y.size()}, {u.data(), u.size()}, {v.data(), v.size()}, {a.data(), a.size()});
            const auto rr = qoypp::decode_range(enc2.data(), enc2.data() + r2.size,
                y2.data(), u2.data(), v2.data(), a2.data(), nullptr);
            ok = ok && rr.ec == qoypp::error::ok;
        } else {
            r5 = qoypp::decode({enc2.data(), (std::size_t)r2.size}, dd,
                {y.data(), y.size()}, {uv.data(), uv.size()});
            const auto rr = qoypp::decode_range(enc2.data(), enc2.data() + r2.size,
                y2.data(), uv2.data(), nullptr);
            ok = ok && rr.ec == qoypp::error::ok;
        }
        qoypp::encoder<fixed_sink> se = qoypp::encode_begin(d, fixed_sink{stream_buf, sizeof(stream_buf), 0u});
        if (im.format == qoypp::yuv420p) {
            r6.ec = se.append(im.y.data(), im.y.size(), im.u.data(), im.u.size(), im.v.data(), im.v.size());
        } else if (im.format == qoypp::yuva420p) {
            r6.ec = se.append(im.y.data(), im.y.size(), im.u.data(), im.u.size(), im.v.data(), im.v.size(),
                              im.a.data(), im.a.size());
        } else {
            r6.ec = se.append(im.y.data(), im.y.size(), im.uv.data(), im.uv.size());
        }
        r6 = se.end();
        qoypp::decoder sd = im.format == qoypp::yuva420p
            ? qoypp::decode_begin({z.data(), z.size()}, {zu.data(), zu.size()}, {zv.data(), zv.size()}, {za.data(), za.size()})
            : (im.format == qoypp::nv12
               ? qoypp::decode_begin({z.data(), z.size()}, {zuv.data(), zuv.size()})
               : qoypp::decode_begin({z.data(), z.size()}, {zu.data(), zu.size()}, {zv.data(), zv.size()}));
        r7.ec = sd.append(enc2.data(), (std::size_t)r2.size);
        r8 = sd.end();
        const qoypp::error ebad = qoypp::encode(qoypp::desc{0, 1, qoypp::yuv420p, 0}, {nullptr, 0}, {nullptr, 0},
            {nullptr, 0}, {nullptr, 0}).ec;
        g_counting = false;
        QOIPP_CHECK(ok);
        QOIPP_CHECK_EQ(r1.ec, qoypp::error::ok);
        QOIPP_CHECK_EQ(r2.ec, qoypp::error::ok);
        QOIPP_CHECK_EQ(r3.ec, qoypp::error::ok);
        QOIPP_CHECK_EQ(r4.ec, qoypp::error::ok);
        QOIPP_CHECK_EQ(r5.ec, qoypp::error::ok);
        QOIPP_CHECK_EQ(r6.ec, qoypp::error::ok);
        QOIPP_CHECK_EQ(r7.ec, qoypp::error::ok);
        QOIPP_CHECK_EQ(r8.ec, qoypp::error::ok);
        QOIPP_CHECK_EQ(static_cast<int>(ebad), static_cast<int>(qoypp::error::invalid_argument));
        QOIPP_CHECK_EQ(g_allocations, 0u);
        QOIPP_CHECK(std::equal(enc2.begin(), enc2.begin() + static_cast<std::ptrdiff_t>(r2.size), stream_buf));
        QOIPP_CHECK(y == z || im.format == qoypp::nv12);
    }
}
