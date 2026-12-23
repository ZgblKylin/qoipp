#include "test_framework.hpp"
#include "qoypp_test_util.hpp"
#include "qoy_reference.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <limits>
#include <type_traits>
#include <utility>
#include <vector>

using namespace qoypp_test_util;

namespace {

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

std::vector<std::uint8_t> fixture_2x2(std::uint8_t channels) {
    std::vector<std::uint8_t> s = header_bytes(2, 2, channels, 0);
    if (channels == 4u) { s.push_back(0xF8u); s.push_back(128u); }
    s.push_back(0xFEu);
    s.push_back(1u); s.push_back(2u); s.push_back(3u); s.push_back(4u); s.push_back(10u); s.push_back(20u);
    append_eof(s);
    return s;
}

int ec(qoypp::error e) { return static_cast<int>(e); }

struct sink_state {
    std::vector<std::uint8_t> data;
    std::size_t calls;
    std::size_t zero_calls;
    std::size_t fail_at_call;
    std::size_t max_bytes;
    sink_state() : calls(0), zero_calls(0), fail_at_call(0), max_bytes(1u << 20) { data.reserve(1u << 20); }
};

struct test_sink {
    sink_state* st;
    bool write(const std::uint8_t* data, std::size_t size) noexcept {
        if (size == 0u) { ++st->zero_calls; return false; }
        ++st->calls;
        if (st->fail_at_call != 0u && st->calls == st->fail_at_call) return false;
        if (st->data.size() + size > st->max_bytes) return false;
        const std::size_t old = st->data.size();
        st->data.resize(old + size);
        std::memcpy(st->data.data() + old, data, size);
        return true;
    }
};

struct iter_control {
    const std::uint8_t* base;
    long throw_at_pos;
    bool throw_subtract;
};

template <class Tag>
struct throwing_iter {
    using iterator_category = Tag;
    using value_type = std::uint8_t;
    using difference_type = std::ptrdiff_t;
    using pointer = const std::uint8_t*;
    using reference = const std::uint8_t&;
    iter_control* ctrl;
    std::ptrdiff_t pos;
    throwing_iter() : ctrl(nullptr), pos(0) {}
    throwing_iter(iter_control* c, std::ptrdiff_t p) : ctrl(c), pos(p) {}
    const std::uint8_t& operator*() const {
        if (ctrl->throw_at_pos >= 0 && pos >= ctrl->throw_at_pos) throw 42;
        return ctrl->base[pos];
    }
    throwing_iter& operator++() {
        ++pos;
        if (ctrl->throw_at_pos >= 0 && pos >= ctrl->throw_at_pos) throw 43;
        return *this;
    }
    bool operator==(const throwing_iter& o) const { return pos == o.pos; }
    bool operator!=(const throwing_iter& o) const { return pos != o.pos; }
    throwing_iter operator+(std::ptrdiff_t n) const {
        const std::ptrdiff_t np = pos + n;
        if (ctrl->throw_at_pos >= 0 && np >= ctrl->throw_at_pos) throw 44;
        return throwing_iter(ctrl, np);
    }
    std::ptrdiff_t operator-(const throwing_iter& o) const {
        if (ctrl->throw_subtract) throw 45;
        return pos - o.pos;
    }
};

void append_rows(qoypp::encoder<qoypp::buffer_sink>& enc, const image& im,
                 std::uint32_t r0, std::uint32_t k) {
    const std::size_t cw = chroma_width(im.width);
    const std::size_t y_start_row = std::min<std::size_t>(2u * r0, im.height);
    const std::size_t y_end_row = std::min<std::size_t>(2u * (r0 + k), im.height);
    const std::size_t y_size = (y_end_row - y_start_row) * im.width;
    const std::size_t c_size = static_cast<std::size_t>(k) * cw;
    const std::size_t y_off = y_start_row * im.width;
    const std::size_t c_off = static_cast<std::size_t>(r0) * cw;
    qoypp::error e;
    if (im.format == qoypp::yuv420p) {
        e = enc.append(im.y.data() + y_off, y_size, im.u.data() + c_off, c_size,
                       im.v.data() + c_off, c_size);
    } else if (im.format == qoypp::yuva420p) {
        e = enc.append(im.y.data() + y_off, y_size, im.u.data() + c_off, c_size,
                       im.v.data() + c_off, c_size, im.a.data() + y_off, y_size);
    } else {
        e = enc.append(im.y.data() + y_off, y_size, im.uv.data() + 2u * c_off, 2u * c_size);
    }
    QOIPP_CHECK_EQ(ec(e), ec(qoypp::error::ok));
}

void append_whole_rows(qoypp::encoder<test_sink>& enc, const image& im) {
    qoypp::error e;
    if (im.format == qoypp::yuv420p) {
        e = enc.append(im.y.data(), im.y.size(), im.u.data(), im.u.size(), im.v.data(), im.v.size());
    } else if (im.format == qoypp::yuva420p) {
        e = enc.append(im.y.data(), im.y.size(), im.u.data(), im.u.size(), im.v.data(), im.v.size(),
                       im.a.data(), im.a.size());
    } else {
        e = enc.append(im.y.data(), im.y.size(), im.uv.data(), im.uv.size());
    }
    QOIPP_CHECK_EQ(ec(e), ec(qoypp::error::ok));
}

} // namespace

QOIPP_TEST(stream_decode_splits_and_idempotence) {
    const std::uint8_t formats[3] = {qoypp::yuv420p, qoypp::yuva420p, qoypp::nv12};
    const std::uint32_t sizes[][2] = {{1,1},{2,2},{3,3},{5,4},{7,6},{9,7},{17,13}};
    rng r(0x1234u);
    for (int fi = 0; fi < 3; ++fi) {
        for (int si = 0; si < 7; ++si) {
            const image im = make_image(sizes[si][0], sizes[si][1], formats[fi], si % 4,
                                        static_cast<std::uint32_t>(fi * 31 + si + 5));
            std::vector<std::uint8_t> enc;
            QOIPP_CHECK_EQ(ec(encode_whole(im, enc).ec), ec(qoypp::error::ok));
            const std::size_t cw = chroma_width(im.width);
            const std::size_t ch = chroma_height(im.height);
            const std::size_t n = static_cast<std::size_t>(im.width) * im.height;
            const bool alpha = im.format == qoypp::yuva420p;
            for (int mode = 0; mode < 2; ++mode) {
                std::vector<std::uint8_t> y(n, 0u), u(cw * ch, 0u), v(cw * ch, 0u), a(alpha ? n : 0u, 0u);
                qoypp::decoder dec = alpha
                    ? qoypp::decode_begin({y.data(), y.size()}, {u.data(), u.size()}, {v.data(), v.size()}, {a.data(), a.size()})
                    : qoypp::decode_begin({y.data(), y.size()}, {u.data(), u.size()}, {v.data(), v.size()});
                QOIPP_CHECK(dec.image_desc() == nullptr);
                std::size_t pos = 0;
                while (pos < enc.size()) {
                    const std::size_t step = mode == 0 ? (1u + r.below(7u)) : 1u;
                    const std::size_t len = std::min(step, enc.size() - pos);
                    QOIPP_CHECK_EQ(ec(dec.append(enc.data() + pos, len)), ec(qoypp::error::ok));
                    pos += len;
                    if (pos < 14u) QOIPP_CHECK(dec.image_desc() == nullptr);
                    else QOIPP_CHECK(dec.image_desc() != nullptr);
                    QOIPP_CHECK_EQ(ec(dec.append(nullptr, 0u)), ec(qoypp::error::ok));
                    QOIPP_CHECK_EQ(ec(dec.append(enc.data(), 0u)), ec(qoypp::error::ok));
                    QOIPP_CHECK_EQ(ec(dec.append(enc.data(), enc.data())), ec(qoypp::error::ok));
                }
                QOIPP_CHECK(dec.image_desc() != nullptr);
                const qoypp::result e = dec.end();
                QOIPP_CHECK_EQ(ec(e.ec), ec(qoypp::error::ok));
                QOIPP_CHECK_EQ(ec(dec.status()), ec(qoypp::error::ok));
                QOIPP_CHECK(dec.image_desc() != nullptr);
                QOIPP_CHECK(y == im.y && u == im.u && v == im.v);
                if (alpha) QOIPP_CHECK(a == im.a);
                const qoypp::result e2 = dec.end();
                QOIPP_CHECK_EQ(ec(e2.ec), ec(qoypp::error::ok));
                QOIPP_CHECK_EQ(e2.size, e.size);
                QOIPP_CHECK_EQ(ec(dec.append(enc.data(), enc.size())), ec(qoypp::error::invalid_state));
                QOIPP_CHECK_EQ(dec.end().size, e.size);
            }
        }
    }
}

QOIPP_TEST(stream_decode_lifecycle_and_errors) {
    const std::vector<std::uint8_t> enc = fixture_2x2(3u);
    {
        std::vector<std::uint8_t> y(4), u(1), v(1);
        qoypp::decoder dec = qoypp::decode_begin({nullptr, 4u}, {u.data(), u.size()}, {v.data(), v.size()});
        QOIPP_CHECK_EQ(ec(dec.status()), ec(qoypp::error::invalid_argument));
        QOIPP_CHECK(dec.image_desc() == nullptr);
        QOIPP_CHECK_EQ(dec.end().size, 0u);
        QOIPP_CHECK_EQ(ec(dec.append(enc.data(), enc.size())), ec(qoypp::error::invalid_argument));
        QOIPP_CHECK_EQ(dec.end().size, 0u);
    }
    {
        std::vector<std::uint8_t> y(4), u(1), v(1);
        qoypp::decoder dec = qoypp::decode_begin({y.data(), y.size()}, {u.data(), u.size()}, {v.data(), v.size()});
        QOIPP_CHECK_EQ(ec(dec.status()), ec(qoypp::error::ok));
        QOIPP_CHECK_EQ(ec(dec.append(enc.data(), 14u)), ec(qoypp::error::ok));
        QOIPP_CHECK(dec.image_desc() != nullptr);
        QOIPP_CHECK_EQ(ec(dec.append(nullptr, 1u)), ec(qoypp::error::invalid_argument));
        QOIPP_CHECK_EQ(ec(dec.status()), ec(qoypp::error::invalid_argument));
        QOIPP_CHECK_EQ(ec(dec.append(enc.data() + 14u, enc.size() - 14u)), ec(qoypp::error::invalid_argument));
        QOIPP_CHECK_EQ(ec(dec.end().ec), ec(qoypp::error::invalid_argument));
    }
    {
        std::vector<std::uint8_t> y(4), u(1), v(1);
        qoypp::decoder dec = qoypp::decode_begin({nullptr, 0u}, {u.data(), u.size()}, {v.data(), v.size()});
        QOIPP_CHECK_EQ(ec(dec.status()), ec(qoypp::error::ok));
        QOIPP_CHECK_EQ(ec(dec.append(enc.data(), 14u)), ec(qoypp::error::buffer_too_small));
        QOIPP_CHECK(dec.image_desc() != nullptr);
        QOIPP_CHECK_EQ(dec.end().size, 0u);
    }
    {
        std::vector<std::uint8_t> y(4), u(1), v(1);
        qoypp::decoder dec = qoypp::decode_begin({y.data(), y.size()}, {u.data(), u.size()}, {v.data(), v.size() - 1u});
        QOIPP_CHECK_EQ(ec(dec.append(enc.data(), 14u)), ec(qoypp::error::buffer_too_small));
        QOIPP_CHECK(dec.image_desc() != nullptr);
    }
    {
        std::vector<std::uint8_t> y(4), u(1), v(1);
        qoypp::decoder dec = qoypp::decode_begin({y.data(), y.size()}, {u.data(), u.size()}, {v.data(), v.size()});
        std::vector<std::uint8_t> bad = enc; bad[0] = 'x';
        QOIPP_CHECK_EQ(ec(dec.append(bad.data(), bad.size())), ec(qoypp::error::invalid_header));
        QOIPP_CHECK(dec.image_desc() == nullptr);
        QOIPP_CHECK_EQ(ec(dec.append(nullptr, 1u)), ec(qoypp::error::invalid_header));
        QOIPP_CHECK_EQ(ec(dec.end().ec), ec(qoypp::error::invalid_header));
    }
    {
        std::vector<std::uint8_t> y(4), u(1), v(1);
        qoypp::decoder dec = qoypp::decode_begin({y.data(), y.size()}, {u.data(), u.size()}, {v.data(), v.size()});
        QOIPP_CHECK_EQ(ec(dec.append(enc.data(), 13u)), ec(qoypp::error::ok));
        QOIPP_CHECK(dec.image_desc() == nullptr);
        QOIPP_CHECK_EQ(ec(dec.end().ec), ec(qoypp::error::truncated));
        QOIPP_CHECK_EQ(dec.end().size, 0u);
    }
    {
        std::vector<std::uint8_t> y(4), u(1), v(1);
        qoypp::decoder dec = qoypp::decode_begin({y.data(), y.size()}, {u.data(), u.size()}, {v.data(), v.size()});
        QOIPP_CHECK_EQ(ec(dec.append(enc.data(), enc.size() - 3u)), ec(qoypp::error::ok));
        const qoypp::result e = dec.end();
        QOIPP_CHECK_EQ(ec(e.ec), ec(qoypp::error::truncated));
        QOIPP_CHECK_EQ(e.size, 6u);
        QOIPP_CHECK(dec.image_desc() != nullptr);
        QOIPP_CHECK_EQ(y[0], 1u); QOIPP_CHECK_EQ(u[0], 10u);
    }
    // Illegal data after some blocks: first block is written, then RUN_X overruns.
    {
        std::vector<std::uint8_t> s = header_bytes(4, 2, 3, 0);
        s.push_back(0xFEu);
        s.push_back(1u); s.push_back(2u); s.push_back(3u); s.push_back(4u); s.push_back(10u); s.push_back(20u);
        s.push_back(0xFDu); s.push_back(0x00u); append_eof(s);
        std::vector<std::uint8_t> y(8, 0u), u(2, 0u), v(2, 0u);
        qoypp::decoder dec = qoypp::decode_begin({y.data(), y.size()}, {u.data(), u.size()}, {v.data(), v.size()});
        QOIPP_CHECK_EQ(ec(dec.append(s.data(), s.size())), ec(qoypp::error::invalid_data));
        const qoypp::result e = dec.end();
        QOIPP_CHECK_EQ(ec(e.ec), ec(qoypp::error::invalid_data));
        QOIPP_CHECK_EQ(e.size, 6u);
        QOIPP_CHECK_EQ(y[0], 1u); QOIPP_CHECK_EQ(y[1], 3u); QOIPP_CHECK_EQ(y[4], 2u); QOIPP_CHECK_EQ(y[5], 4u);
        QOIPP_CHECK_EQ(u[0], 10u); QOIPP_CHECK_EQ(v[0], 20u);
        QOIPP_CHECK_EQ(y[2], 0u); QOIPP_CHECK_EQ(u[1], 0u);
    }
    // Alpha chunk followed immediately by another alpha tag is invalid immediately.
    {
        std::vector<std::uint8_t> s = header_bytes(2, 2, 4, 0);
        s.push_back(0xF8u); s.push_back(1u); s.push_back(0xF8u);
        std::vector<std::uint8_t> y(4), u(1), v(1), a(4);
        qoypp::decoder dec = qoypp::decode_begin({y.data(), y.size()}, {u.data(), u.size()},
                                                 {v.data(), v.size()}, {a.data(), a.size()});
        QOIPP_CHECK_EQ(ec(dec.append(s.data(), 16u)), ec(qoypp::error::ok));
        QOIPP_CHECK(dec.image_desc() != nullptr);
        QOIPP_CHECK_EQ(ec(dec.append(s.data() + 16u, 1u)), ec(qoypp::error::invalid_data));
        QOIPP_CHECK_EQ(ec(dec.end().ec), ec(qoypp::error::invalid_data));
    }
    // Extra byte after end marker.
    {
        std::vector<std::uint8_t> y(4, 0u), u(1, 0u), v(1, 0u);
        qoypp::decoder dec = qoypp::decode_begin({y.data(), y.size()}, {u.data(), u.size()}, {v.data(), v.size()});
        std::vector<std::uint8_t> extra = enc; extra.push_back(0u);
        QOIPP_CHECK_EQ(ec(dec.append(extra.data(), extra.size())), ec(qoypp::error::invalid_data));
        QOIPP_CHECK_EQ(dec.end().size, 6u);
        QOIPP_CHECK_EQ(y[0], 1u);
    }
    // Header size overflow with zero-capacity planes.
    {
        const std::uint32_t maxv = (std::numeric_limits<std::uint32_t>::max)();
        std::vector<std::uint8_t> huge = header_bytes(maxv, maxv, 4, 0);
        qoypp::decoder dec = qoypp::decode_begin({nullptr, 0}, {nullptr, 0}, {nullptr, 0}, {nullptr, 0});
        QOIPP_CHECK_EQ(ec(dec.status()), ec(qoypp::error::ok));
        QOIPP_CHECK_EQ(ec(dec.append(huge.data(), huge.size())), ec(qoypp::error::size_overflow));
        QOIPP_CHECK(dec.image_desc() != nullptr);
        QOIPP_CHECK_EQ(ec(dec.end().ec), ec(qoypp::error::size_overflow));
    }
    // Move construction, move assignment, self move.
    {
        std::vector<std::uint8_t> y(4), u(1), v(1);
        qoypp::decoder a = qoypp::decode_begin({y.data(), y.size()}, {u.data(), u.size()}, {v.data(), v.size()});
        QOIPP_CHECK_EQ(ec(a.append(enc.data(), 20u)), ec(qoypp::error::ok));
        QOIPP_CHECK(a.image_desc() != nullptr);
        qoypp::decoder b = std::move(a);
        QOIPP_CHECK_EQ(ec(a.status()), ec(qoypp::error::invalid_state));
        QOIPP_CHECK(a.image_desc() == nullptr);
        QOIPP_CHECK_EQ(ec(a.append(enc.data(), 1u)), ec(qoypp::error::invalid_state));
        QOIPP_CHECK_EQ(a.end().size, 0u);
        QOIPP_CHECK_EQ(ec(b.append(enc.data() + 20u, enc.size() - 20u)), ec(qoypp::error::ok));
        QOIPP_CHECK_EQ(ec(b.end().ec), ec(qoypp::error::ok));
        std::vector<std::uint8_t> y2(4), u2(1), v2(1);
        qoypp::decoder c = qoypp::decode_begin({y2.data(), y2.size()}, {u2.data(), u2.size()}, {v2.data(), v2.size()});
        c = std::move(b);
        QOIPP_CHECK_EQ(ec(c.status()), ec(qoypp::error::ok));
        QOIPP_CHECK_EQ(ec(c.end().ec), ec(qoypp::error::ok));
        QOIPP_CHECK_EQ(ec(b.status()), ec(qoypp::error::invalid_state));
        qoypp::decoder d = qoypp::decode_begin({y2.data(), y2.size()}, {u2.data(), u2.size()}, {v2.data(), v2.size()});
        qoypp::decoder* dp = &d;
        d = std::move(*dp);
        QOIPP_CHECK_EQ(ec(d.status()), ec(qoypp::error::ok));
        QOIPP_CHECK_EQ(ec(d.append(enc.data(), enc.size())), ec(qoypp::error::ok));
        QOIPP_CHECK_EQ(ec(d.end().ec), ec(qoypp::error::ok));
    }
    static_assert(!std::is_default_constructible<qoypp::decoder>::value, "decoder has no public default constructor");
    static_assert(!std::is_copy_constructible<qoypp::decoder>::value, "decoder is non-copyable");
    static_assert(!std::is_copy_assignable<qoypp::decoder>::value, "decoder is non-copyable");
    static_assert(std::is_nothrow_move_constructible<qoypp::decoder>::value, "decoder move is noexcept");
    static_assert(noexcept(qoypp::decode_begin(qoypp::byte_buffer{nullptr, 0}, qoypp::byte_buffer{nullptr, 0},
        qoypp::byte_buffer{nullptr, 0})), "decode_begin is noexcept");
}

QOIPP_TEST(stream_encoder_slices) {
    const std::uint8_t formats[3] = {qoypp::yuv420p, qoypp::yuva420p, qoypp::nv12};
    rng r(0x5555u);
    const std::uint32_t sizes[][2] = {{1,1},{2,2},{3,3},{5,4},{7,6},{17,13}};
    for (int fi = 0; fi < 3; ++fi) {
        for (int si = 0; si < 6; ++si) {
            const image im = make_image(sizes[si][0], sizes[si][1], formats[fi], si % 4,
                                        static_cast<std::uint32_t>(fi * 17 + si + 9));
            std::vector<std::uint8_t> enc;
            QOIPP_CHECK_EQ(ec(encode_whole(im, enc).ec), ec(qoypp::error::ok));
            const std::size_t cw = chroma_width(im.width);
            const std::size_t ch = chroma_height(im.height);
            {
                const std::size_t bound = static_cast<std::size_t>(qoypp::encode_bound(im.desc()).size);
                std::vector<std::uint8_t> out(bound);
                qoypp::encoder<qoypp::buffer_sink> e = qoypp::encode_begin(im.desc(),
                    qoypp::buffer_sink{qoypp::byte_buffer{out.data(), out.size()}});
                std::uint32_t row = 0;
                while (row < ch) {
                    const std::uint32_t k = std::min<std::uint32_t>(1u + static_cast<std::uint32_t>(r.below(4u)), ch - row);
                    append_rows(e, im, row, k);
                    row += k;
                }
                const qoypp::result er = e.end();
                QOIPP_CHECK_EQ(ec(er.ec), ec(qoypp::error::ok));
                QOIPP_CHECK_EQ(er.size, enc.size());
                QOIPP_CHECK(std::equal(enc.begin(), enc.end(), out.begin()));
            }
            {
                const std::size_t bound = static_cast<std::size_t>(qoypp::encode_bound(im.desc()).size);
                std::vector<std::uint8_t> out(bound);
                qoypp::encoder<qoypp::buffer_sink> e = qoypp::encode_begin(im.desc(),
                    qoypp::buffer_sink{qoypp::byte_buffer{out.data(), out.size()}});
                std::uint32_t row = 0;
                while (row < ch) {
                    const std::uint32_t k = std::min<std::uint32_t>(1u + static_cast<std::uint32_t>(r.below(3u)), ch - row);
                    const std::size_t y_start_row = std::min<std::size_t>(2u * row, im.height);
                    const std::size_t y_end_row = std::min<std::size_t>(2u * (row + k), im.height);
                    const std::size_t y_size = (y_end_row - y_start_row) * im.width;
                    const std::size_t c_size = static_cast<std::size_t>(k) * cw;
                    const std::size_t y_off = y_start_row * im.width;
                    const std::size_t c_off = static_cast<std::size_t>(row) * cw;
                    qoypp::error er;
                    const std::ptrdiff_t yo = static_cast<std::ptrdiff_t>(y_off);
                    const std::ptrdiff_t yl = static_cast<std::ptrdiff_t>(y_off + y_size);
                    const std::ptrdiff_t co = static_cast<std::ptrdiff_t>(c_off);
                    const std::ptrdiff_t cl = static_cast<std::ptrdiff_t>(c_off + c_size);
                    if (im.format == qoypp::yuv420p) {
                        er = e.append(im.y.begin() + yo, im.y.begin() + yl, im.u.begin() + co, im.u.begin() + cl,
                                      im.v.begin() + co, im.v.begin() + cl);
                    } else if (im.format == qoypp::yuva420p) {
                        er = e.append(im.y.begin() + yo, im.y.begin() + yl, im.u.begin() + co, im.u.begin() + cl,
                                      im.v.begin() + co, im.v.begin() + cl, im.a.begin() + yo, im.a.begin() + yl);
                    } else {
                        const std::ptrdiff_t uo = static_cast<std::ptrdiff_t>(2u * c_off);
                        const std::ptrdiff_t ul = static_cast<std::ptrdiff_t>(2u * (c_off + c_size));
                        er = e.append(im.y.begin() + yo, im.y.begin() + yl, im.uv.begin() + uo, im.uv.begin() + ul);
                    }
                    QOIPP_CHECK_EQ(ec(er), ec(qoypp::error::ok));
                    row += k;
                }
                const qoypp::result er = e.end();
                QOIPP_CHECK_EQ(ec(er.ec), ec(qoypp::error::ok));
                QOIPP_CHECK(std::equal(enc.begin(), enc.end(), out.begin()));
            }
        }
    }
}

QOIPP_TEST(stream_encoder_validation_and_sink) {
    const image im = make_image(5, 4, qoypp::yuv420p, 1, 77);
    std::vector<std::uint8_t> enc;
    QOIPP_CHECK_EQ(ec(encode_whole(im, enc).ec), ec(qoypp::error::ok));
    const std::size_t bound = static_cast<std::size_t>(qoypp::encode_bound(im.desc()).size);
    const std::size_t cw = chroma_width(im.width);
    {
        std::vector<std::uint8_t> out(bound);
        qoypp::encoder<qoypp::buffer_sink> e = qoypp::encode_begin(im.desc(),
            qoypp::buffer_sink{qoypp::byte_buffer{out.data(), out.size()}});
        QOIPP_CHECK_EQ(ec(e.append(im.y.data(), im.y.size(), im.u.data(), im.u.size(), im.v.data(), im.v.size(),
                                  im.y.data(), im.y.size())), ec(qoypp::error::invalid_argument));
        QOIPP_CHECK_EQ(ec(e.status()), ec(qoypp::error::invalid_argument));
        QOIPP_CHECK_EQ(e.end().size, 14u);
    }
    {
        std::vector<std::uint8_t> out(bound);
        qoypp::encoder<qoypp::buffer_sink> e = qoypp::encode_begin(im.desc(),
            qoypp::buffer_sink{qoypp::byte_buffer{out.data(), out.size()}});
        QOIPP_CHECK_EQ(ec(e.append(nullptr, 1u, im.u.data(), im.u.size(), im.v.data(), im.v.size())),
                       ec(qoypp::error::invalid_argument));
        QOIPP_CHECK_EQ(e.end().size, 14u);
    }
    {
        std::vector<std::uint8_t> out(bound);
        qoypp::encoder<qoypp::buffer_sink> e = qoypp::encode_begin(im.desc(),
            qoypp::buffer_sink{qoypp::byte_buffer{out.data(), out.size()}});
        const std::size_t y2 = 2u * im.width;
        QOIPP_CHECK_EQ(ec(e.append(im.y.data(), y2, im.u.data(), 0u, im.v.data(), 0u)), ec(qoypp::error::wrong_size));
        QOIPP_CHECK_EQ(ec(e.status()), ec(qoypp::error::wrong_size));
        QOIPP_CHECK_EQ(e.end().size, 14u);
    }
    {
        std::vector<std::uint8_t> out(bound);
        qoypp::encoder<qoypp::buffer_sink> e = qoypp::encode_begin(im.desc(),
            qoypp::buffer_sink{qoypp::byte_buffer{out.data(), out.size()}});
        const std::size_t y2 = 2u * im.width;
        QOIPP_CHECK_EQ(ec(e.append(im.y.data(), y2 - 1u, im.u.data(), cw, im.v.data(), cw)),
                       ec(qoypp::error::wrong_size));
        QOIPP_CHECK_EQ(e.end().size, 14u);
    }
    {
        std::vector<std::uint8_t> out(bound);
        qoypp::encoder<qoypp::buffer_sink> e = qoypp::encode_begin(im.desc(),
            qoypp::buffer_sink{qoypp::byte_buffer{out.data(), out.size()}});
        QOIPP_CHECK_EQ(ec(e.append(im.y.data(), 4u * im.width, im.u.data(), 2u * cw, im.v.data(), 2u * cw)),
                       ec(qoypp::error::ok));
        QOIPP_CHECK_EQ(ec(e.append(im.y.data(), 1u, im.u.data(), 1u, im.v.data(), 1u)),
                       ec(qoypp::error::wrong_size));
        QOIPP_CHECK_EQ(ec(e.end().ec), ec(qoypp::error::wrong_size));
    }
    {
        sink_state st;
        qoypp::encoder<test_sink> e = qoypp::encode_begin(im.desc(), test_sink{&st});
        QOIPP_CHECK_EQ(st.calls, 1u);
        QOIPP_CHECK_EQ(ec(e.append(nullptr, 0u, nullptr, 0u, nullptr, 0u)), ec(qoypp::error::ok));
        QOIPP_CHECK_EQ(ec(e.append(im.u.data(), 0u, im.v.data(), 0u, im.y.data(), 0u)), ec(qoypp::error::ok));
        QOIPP_CHECK_EQ(st.calls, 1u);
        QOIPP_CHECK_EQ(st.zero_calls, 0u);
        QOIPP_CHECK_EQ(ec(e.end().ec), ec(qoypp::error::wrong_size));
        QOIPP_CHECK_EQ(st.calls, 1u);
    }
    {
        sink_state st;
        qoypp::encoder<test_sink> e = qoypp::encode_begin(im.desc(), test_sink{&st});
        append_whole_rows(e, im);
        QOIPP_CHECK_EQ(ec(e.append(nullptr, 0u, nullptr, 0u, nullptr, 0u)), ec(qoypp::error::ok));
        const qoypp::result er = e.end();
        QOIPP_CHECK_EQ(ec(er.ec), ec(qoypp::error::ok));
        QOIPP_CHECK_EQ(er.size, enc.size());
        QOIPP_CHECK(st.data == enc);
        QOIPP_CHECK_EQ(st.zero_calls, 0u);
        const std::size_t calls_before = st.calls;
        const qoypp::result er2 = e.end();
        QOIPP_CHECK_EQ(er2.size, er.size);
        QOIPP_CHECK_EQ(st.calls, calls_before);
        QOIPP_CHECK_EQ(ec(e.append(im.y.data(), 0u, im.u.data(), 0u, im.v.data(), 0u)), ec(qoypp::error::invalid_state));
        QOIPP_CHECK_EQ(st.calls, calls_before);
    }
    {
        sink_state st;
        st.fail_at_call = 1u;
        qoypp::encoder<test_sink> e = qoypp::encode_begin(im.desc(), test_sink{&st});
        QOIPP_CHECK_EQ(ec(e.status()), ec(qoypp::error::sink_error));
        QOIPP_CHECK_EQ(ec(e.end().ec), ec(qoypp::error::sink_error));
        QOIPP_CHECK_EQ(e.end().size, 0u);
        QOIPP_CHECK_EQ(st.data.size(), 0u);
        QOIPP_CHECK_EQ(st.calls, 1u);
    }
    {
        sink_state probe;
        qoypp::encoder<test_sink> pe = qoypp::encode_begin(im.desc(), test_sink{&probe});
        QOIPP_CHECK_EQ(ec(pe.append(im.y.data(), 2u * im.width, im.u.data(), cw, im.v.data(), cw)), ec(qoypp::error::ok));
        const std::size_t slice_calls = probe.calls;
        QOIPP_CHECK(slice_calls >= 2u);
        sink_state st;
        st.fail_at_call = slice_calls;
        qoypp::encoder<test_sink> e = qoypp::encode_begin(im.desc(), test_sink{&st});
        QOIPP_CHECK_EQ(ec(e.append(im.y.data(), 2u * im.width, im.u.data(), cw, im.v.data(), cw)),
                       ec(qoypp::error::sink_error));
        QOIPP_CHECK_EQ(st.calls, slice_calls);
        const qoypp::result er = e.end();
        QOIPP_CHECK_EQ(ec(er.ec), ec(qoypp::error::sink_error));
        QOIPP_CHECK_EQ(er.size, st.data.size());
        QOIPP_CHECK_EQ(st.calls, slice_calls);
        QOIPP_CHECK(std::equal(st.data.begin(), st.data.end(), enc.begin()));
        QOIPP_CHECK_EQ(st.zero_calls, 0u);
    }
    {
        std::vector<std::uint8_t> out(enc.size());
        qoypp::encoder<qoypp::buffer_sink> e = qoypp::encode_begin(im.desc(),
            qoypp::buffer_sink{qoypp::byte_buffer{out.data(), out.size()}});
        append_rows(e, im, 0, 1);
        append_rows(e, im, 1, 1);
        const qoypp::result er = e.end();
        QOIPP_CHECK_EQ(ec(er.ec), ec(qoypp::error::ok));
        QOIPP_CHECK(out == enc);
    }
    {
        std::vector<std::uint8_t> out(enc.size(), 0xCCu);
        qoypp::encoder<qoypp::buffer_sink> e = qoypp::encode_begin(im.desc(),
            qoypp::buffer_sink{qoypp::byte_buffer{out.data(), out.size() - 1u}});
        const qoypp::error a1 = e.append(im.y.data(), 2u * im.width, im.u.data(), cw, im.v.data(), cw);
        if (a1 == qoypp::error::ok) {
            e.append(im.y.data() + 2u * im.width, 2u * im.width, im.u.data() + cw, cw, im.v.data() + cw, cw);
        }
        const qoypp::result er = e.end();
        QOIPP_CHECK_EQ(ec(er.ec), ec(qoypp::error::sink_error));
        QOIPP_CHECK(er.size < enc.size());
        QOIPP_CHECK(std::equal(out.begin(), out.begin() + static_cast<std::ptrdiff_t>(er.size), enc.begin()));
        QOIPP_CHECK_EQ(out[er.size], 0xCCu);
    }
    {
        std::vector<std::uint8_t> out(13u);
        qoypp::encoder<qoypp::buffer_sink> e = qoypp::encode_begin(im.desc(),
            qoypp::buffer_sink{qoypp::byte_buffer{out.data(), out.size()}});
        QOIPP_CHECK_EQ(ec(e.status()), ec(qoypp::error::sink_error));
        QOIPP_CHECK_EQ(e.end().size, 0u);
    }
    {
        std::vector<std::uint8_t> out(bound);
        qoypp::encoder<qoypp::buffer_sink> e = qoypp::encode_begin(im.desc(),
            qoypp::buffer_sink{qoypp::byte_buffer{out.data(), out.size()}});
        QOIPP_CHECK_EQ(ec(e.append(im.y.begin(), im.y.end(), im.uv.begin(), im.uv.end())),
                       ec(qoypp::error::invalid_argument));
        QOIPP_CHECK_EQ(ec(e.end().ec), ec(qoypp::error::invalid_argument));
    }
    {
        std::vector<std::uint8_t> out(bound);
        qoypp::encoder<qoypp::buffer_sink> a = qoypp::encode_begin(im.desc(),
            qoypp::buffer_sink{qoypp::byte_buffer{out.data(), out.size()}});
        qoypp::encoder<qoypp::buffer_sink> b = std::move(a);
        QOIPP_CHECK_EQ(ec(a.status()), ec(qoypp::error::invalid_state));
        QOIPP_CHECK_EQ(ec(a.append(nullptr, 0u, nullptr, 0u, nullptr, 0u)), ec(qoypp::error::invalid_state));
        QOIPP_CHECK_EQ(ec(a.end().ec), ec(qoypp::error::invalid_state));
        QOIPP_CHECK_EQ(ec(b.status()), ec(qoypp::error::ok));
        QOIPP_CHECK_EQ(ec(b.end().ec), ec(qoypp::error::wrong_size));
    }
    static_assert(!std::is_default_constructible<qoypp::encoder<qoypp::buffer_sink>>::value,
                  "encoder has no public default constructor");
    static_assert(!std::is_copy_constructible<qoypp::encoder<qoypp::buffer_sink>>::value, "encoder is non-copyable");
    static_assert(!std::is_copy_assignable<qoypp::encoder<qoypp::buffer_sink>>::value, "encoder is non-copyable");
}

QOIPP_TEST(stream_encoder_large_run_and_alpha_order) {
    {
        const std::uint32_t W = 2, H = 70000;
        image im; im.width = W; im.height = H; im.format = qoypp::yuv420p; im.colorspace = 0;
        im.y.assign(static_cast<std::size_t>(W) * H, 7u);
        im.u.assign(35000u, 128u); im.v.assign(35000u, 128u);
        std::vector<std::uint8_t> enc;
        QOIPP_CHECK_EQ(ec(encode_whole(im, enc).ec), ec(qoypp::error::ok));
        QOIPP_CHECK(enc.size() < 100u);
        const std::vector<std::uint8_t> block = make_qoy_block_buffer(im);
        std::vector<std::uint8_t> ref(static_cast<std::size_t>(qoypp::encode_bound(im.desc()).size));
        const int ref_len = qoy_ref_encode_block(block.data(), W, H, 3u, 0u, ref.data(), static_cast<int>(ref.size()));
        QOIPP_CHECK_EQ(ref_len, static_cast<int>(enc.size()));
        QOIPP_CHECK(std::equal(enc.begin(), enc.end(), ref.begin()));
        std::vector<std::uint8_t> out(static_cast<std::size_t>(qoypp::encode_bound(im.desc()).size));
        qoypp::encoder<qoypp::buffer_sink> e = qoypp::encode_begin(im.desc(),
            qoypp::buffer_sink{qoypp::byte_buffer{out.data(), out.size()}});
        append_rows(e, im, 0, 35000u);
        const qoypp::result er = e.end();
        QOIPP_CHECK_EQ(ec(er.ec), ec(qoypp::error::ok));
        QOIPP_CHECK_EQ(er.size, enc.size());
        QOIPP_CHECK(std::equal(enc.begin(), enc.end(), out.begin()));
        std::vector<std::uint8_t> y(static_cast<std::size_t>(W) * H), u(35000u), v(35000u);
        qoypp::desc dd{};
        QOIPP_CHECK_EQ(ec(qoypp::decode({out.data(), static_cast<std::size_t>(er.size)}, dd,
            {y.data(), y.size()}, {u.data(), u.size()}, {v.data(), v.size()}).ec), ec(qoypp::error::ok));
        for (std::size_t i = 0; i < y.size(); ++i) QOIPP_CHECK_EQ(y[i], 7u);
        QOIPP_CHECK_EQ(u[0], 128u); QOIPP_CHECK_EQ(v[34999], 128u);
    }
    {
        image im = make_image(8, 4, qoypp::yuva420p, 2, 1);
        im.y.assign(8u * 4u, 33u);
        im.u.assign(4u * 2u, 44u); im.v.assign(4u * 2u, 55u);
        im.a.assign(8u * 4u, 100u);
        for (std::size_t y = 2; y < 4; ++y) for (std::size_t x = 0; x < 8; ++x) im.a[y * 8u + x] = 200u;
        std::vector<std::uint8_t> enc;
        QOIPP_CHECK_EQ(ec(encode_whole(im, enc).ec), ec(qoypp::error::ok));
        const std::vector<std::uint8_t> block = make_qoy_block_buffer(im);
        std::vector<std::uint8_t> ref(static_cast<std::size_t>(qoypp::encode_bound(im.desc()).size));
        const int ref_len = qoy_ref_encode_block(block.data(), 8u, 4u, 4u, im.colorspace, ref.data(), static_cast<int>(ref.size()));
        QOIPP_CHECK_EQ(ref_len, static_cast<int>(enc.size()));
        QOIPP_CHECK(std::equal(enc.begin(), enc.end(), ref.begin()));
        std::vector<std::uint8_t> out(static_cast<std::size_t>(qoypp::encode_bound(im.desc()).size));
        qoypp::encoder<qoypp::buffer_sink> e = qoypp::encode_begin(im.desc(),
            qoypp::buffer_sink{qoypp::byte_buffer{out.data(), out.size()}});
        append_rows(e, im, 0, 1);
        append_rows(e, im, 1, 1);
        const qoypp::result er = e.end();
        QOIPP_CHECK_EQ(ec(er.ec), ec(qoypp::error::ok));
        QOIPP_CHECK_EQ(er.size, enc.size());
        QOIPP_CHECK(std::equal(enc.begin(), enc.end(), out.begin()));
    }
}

QOIPP_TEST(stream_exceptions) {
    const image im = make_image(6, 4, qoypp::yuv420p, 1, 123);
    std::vector<std::uint8_t> enc;
    QOIPP_CHECK_EQ(ec(encode_whole(im, enc).ec), ec(qoypp::error::ok));
    // Encoder: subtraction throws before any block is processed.
    {
        sink_state st;
        qoypp::encoder<test_sink> e = qoypp::encode_begin(im.desc(), test_sink{&st});
        iter_control cy{im.y.data(), -1, true};
        iter_control cu{im.u.data(), -1, false};
        iter_control cv{im.v.data(), -1, false};
        using it_t = throwing_iter<std::random_access_iterator_tag>;
        bool threw = false;
        try {
            e.append(it_t(&cy, 0), it_t(&cy, static_cast<std::ptrdiff_t>(im.y.size())),
                     it_t(&cu, 0), it_t(&cu, static_cast<std::ptrdiff_t>(im.u.size())),
                     it_t(&cv, 0), it_t(&cv, static_cast<std::ptrdiff_t>(im.v.size())));
        } catch (int) { threw = true; }
        QOIPP_CHECK(threw);
        QOIPP_CHECK_EQ(ec(e.status()), ec(qoypp::error::caller_exception));
        const std::size_t calls = st.calls;
        const qoypp::result er = e.end();
        QOIPP_CHECK_EQ(ec(er.ec), ec(qoypp::error::caller_exception));
        QOIPP_CHECK_EQ(er.size, st.data.size());
        QOIPP_CHECK_EQ(st.calls, calls);
        QOIPP_CHECK_EQ(ec(e.append(nullptr, 0u, nullptr, 0u, nullptr, 0u)), ec(qoypp::error::caller_exception));
    }
    // Encoder: throw during Y plane reads after some chunks have been written.
    {
        sink_state st;
        qoypp::encoder<test_sink> e = qoypp::encode_begin(im.desc(), test_sink{&st});
        iter_control cy{im.y.data(), 18, false};
        iter_control cu{im.u.data(), -1, false};
        iter_control cv{im.v.data(), -1, false};
        using it_t = throwing_iter<std::random_access_iterator_tag>;
        bool threw = false;
        try {
            e.append(it_t(&cy, 0), it_t(&cy, static_cast<std::ptrdiff_t>(im.y.size())),
                     it_t(&cu, 0), it_t(&cu, static_cast<std::ptrdiff_t>(im.u.size())),
                     it_t(&cv, 0), it_t(&cv, static_cast<std::ptrdiff_t>(im.v.size())));
        } catch (int) { threw = true; }
        QOIPP_CHECK(threw);
        QOIPP_CHECK_EQ(ec(e.status()), ec(qoypp::error::caller_exception));
        const std::size_t calls = st.calls;
        const qoypp::result er = e.end();
        QOIPP_CHECK_EQ(ec(er.ec), ec(qoypp::error::caller_exception));
        QOIPP_CHECK_EQ(er.size, st.data.size());
        QOIPP_CHECK(er.size > 14u && er.size < enc.size());
        QOIPP_CHECK_EQ(st.calls, calls);
        QOIPP_CHECK(std::equal(st.data.begin(), st.data.end(), enc.begin()));
    }
    // Decoder: throw while reading header.
    {
        const std::vector<std::uint8_t> stream = fixture_2x2(3u);
        std::vector<std::uint8_t> y(4, 0xAA), u(1, 0xAA), v(1, 0xAA);
        qoypp::decoder dec = qoypp::decode_begin({y.data(), y.size()}, {u.data(), u.size()}, {v.data(), v.size()});
        iter_control ctl{stream.data(), 6, false};
        using it_t = throwing_iter<std::input_iterator_tag>;
        bool threw = false;
        try {
            dec.append(it_t(&ctl, 0), it_t(&ctl, static_cast<std::ptrdiff_t>(stream.size())));
        } catch (int) { threw = true; }
        QOIPP_CHECK(threw);
        QOIPP_CHECK_EQ(ec(dec.status()), ec(qoypp::error::caller_exception));
        QOIPP_CHECK(dec.image_desc() == nullptr);
        const qoypp::result er = dec.end();
        QOIPP_CHECK_EQ(ec(er.ec), ec(qoypp::error::caller_exception));
        QOIPP_CHECK_EQ(er.size, 0u);
        for (std::size_t i = 0; i < y.size(); ++i) QOIPP_CHECK_EQ(y[i], 0xAAu);
    }
    // Decoder: throw after header and one block have been committed.
    {
        std::vector<std::uint8_t> stream = header_bytes(4, 2, 3, 0);
        stream.push_back(0xFEu);
        stream.push_back(1u); stream.push_back(2u); stream.push_back(3u); stream.push_back(4u);
        stream.push_back(10u); stream.push_back(20u);
        stream.push_back(0xFEu);
        stream.push_back(5u); stream.push_back(6u); stream.push_back(7u); stream.push_back(8u);
        stream.push_back(11u); stream.push_back(21u);
        append_eof(stream);
        std::vector<std::uint8_t> y(8, 0u), u(2, 0u), v(2, 0u);
        qoypp::decoder dec = qoypp::decode_begin({y.data(), y.size()}, {u.data(), u.size()}, {v.data(), v.size()});
        iter_control ctl{stream.data(), 22, false};
        using it_t = throwing_iter<std::input_iterator_tag>;
        bool threw = false;
        try {
            dec.append(it_t(&ctl, 0), it_t(&ctl, static_cast<std::ptrdiff_t>(stream.size())));
        } catch (int) { threw = true; }
        QOIPP_CHECK(threw);
        QOIPP_CHECK_EQ(ec(dec.status()), ec(qoypp::error::caller_exception));
        QOIPP_CHECK(dec.image_desc() != nullptr);
        const qoypp::result er = dec.end();
        QOIPP_CHECK_EQ(ec(er.ec), ec(qoypp::error::caller_exception));
        QOIPP_CHECK_EQ(er.size, 6u);
        QOIPP_CHECK_EQ(y[0], 1u); QOIPP_CHECK_EQ(y[1], 3u); QOIPP_CHECK_EQ(u[0], 10u);
        QOIPP_CHECK_EQ(ec(dec.append(nullptr, 0u)), ec(qoypp::error::caller_exception));
    }
}

QOIPP_TEST(stream_decode_iterator_splits) {
    const std::uint8_t formats[3] = {qoypp::yuv420p, qoypp::yuva420p, qoypp::nv12};
    const std::uint32_t sizes[][2] = {{1,1},{2,2},{3,3},{5,4},{7,6},{17,13}};
    rng r(0x9e37u);
    for (int fi = 0; fi < 3; ++fi) {
        for (int si = 0; si < 6; ++si) {
            const image im = make_image(sizes[si][0], sizes[si][1], formats[fi], si % 4,
                                        static_cast<std::uint32_t>(fi * 23 + si + 11));
            std::vector<std::uint8_t> enc;
            QOIPP_CHECK_EQ(ec(encode_whole(im, enc).ec), ec(qoypp::error::ok));
            const std::size_t cw = chroma_width(im.width);
            const std::size_t chh = chroma_height(im.height);
            const bool alpha = im.format == qoypp::yuva420p;
            for (int mode = 0; mode < 3; ++mode) {
                std::vector<std::uint8_t> y(im.y.size(), 0u), u(cw * chh, 0u), v(cw * chh, 0u),
                    a(alpha ? im.y.size() : 0u, 0u);
                qoypp::decoder dec = alpha
                    ? qoypp::decode_begin({y.data(), y.size()}, {u.data(), u.size()}, {v.data(), v.size()}, {a.data(), a.size()})
                    : qoypp::decode_begin({y.data(), y.size()}, {u.data(), u.size()}, {v.data(), v.size()});
                std::size_t pos = 0;
                while (pos < enc.size()) {
                    std::size_t step = enc.size();
                    if (mode == 1) step = 1u;
                    else if (mode == 2) step = 1u + r.below(7u);
                    const std::size_t len = std::min(step, enc.size() - pos);
                    QOIPP_CHECK_EQ(ec(dec.append(enc.begin() + static_cast<std::ptrdiff_t>(pos),
                                                 enc.begin() + static_cast<std::ptrdiff_t>(pos + len))),
                                   ec(qoypp::error::ok));
                    pos += len;
                    if (pos < 14u) QOIPP_CHECK(dec.image_desc() == nullptr);
                    else QOIPP_CHECK(dec.image_desc() != nullptr);
                    QOIPP_CHECK_EQ(ec(dec.append(enc.begin(), enc.begin())), ec(qoypp::error::ok));
                }
                const qoypp::result er = dec.end();
                QOIPP_CHECK_EQ(ec(er.ec), ec(qoypp::error::ok));
                QOIPP_CHECK(y == im.y && u == im.u && v == im.v);
                if (alpha) QOIPP_CHECK(a == im.a);
            }
        }
    }
}

QOIPP_TEST(stream_iterator_exceptions) {
    const std::vector<std::uint8_t> stream = fixture_2x2(3u);
    using it_t = throwing_iter<std::random_access_iterator_tag>;
    {
        std::vector<std::uint8_t> y(4), u(1), v(1);
        qoypp::decoder dec = qoypp::decode_begin({y.data(), y.size()}, {u.data(), u.size()}, {v.data(), v.size()});
        iter_control ctl{stream.data(), -1, true};
        bool threw = false;
        try { dec.append(it_t(&ctl, 0), it_t(&ctl, static_cast<std::ptrdiff_t>(stream.size()))); }
        catch (int) { threw = true; }
        QOIPP_CHECK(threw);
        QOIPP_CHECK_EQ(ec(dec.status()), ec(qoypp::error::caller_exception));
        QOIPP_CHECK(dec.image_desc() == nullptr);
        QOIPP_CHECK_EQ(dec.end().size, 0u);
    }
    {
        std::vector<std::uint8_t> y(4), u(1), v(1);
        qoypp::decoder dec = qoypp::decode_begin({y.data(), y.size()}, {u.data(), u.size()}, {v.data(), v.size()});
        iter_control ctl{stream.data(), 4, false};
        bool threw = false;
        try { dec.append(it_t(&ctl, 0), it_t(&ctl, static_cast<std::ptrdiff_t>(stream.size()))); }
        catch (int) { threw = true; }
        QOIPP_CHECK(threw);
        QOIPP_CHECK_EQ(ec(dec.status()), ec(qoypp::error::caller_exception));
        QOIPP_CHECK(dec.image_desc() == nullptr);
        QOIPP_CHECK_EQ(dec.end().size, 0u);
        for (std::size_t i = 0; i < y.size(); ++i) QOIPP_CHECK_EQ(y[i], 0u);
    }
    {
        std::vector<std::uint8_t> s = header_bytes(4, 2, 3, 0);
        s.push_back(0xFEu);
        s.push_back(1u); s.push_back(2u); s.push_back(3u); s.push_back(4u); s.push_back(10u); s.push_back(20u);
        s.push_back(0xFEu);
        s.push_back(5u); s.push_back(6u); s.push_back(7u); s.push_back(8u); s.push_back(11u); s.push_back(21u);
        append_eof(s);
        std::vector<std::uint8_t> y(8, 0u), u(2, 0u), v(2, 0u);
        qoypp::decoder dec = qoypp::decode_begin({y.data(), y.size()}, {u.data(), u.size()}, {v.data(), v.size()});
        iter_control ctl{s.data(), 22, false};
        bool threw = false;
        try { dec.append(it_t(&ctl, 0), it_t(&ctl, static_cast<std::ptrdiff_t>(s.size()))); }
        catch (int) { threw = true; }
        QOIPP_CHECK(threw);
        QOIPP_CHECK_EQ(ec(dec.status()), ec(qoypp::error::caller_exception));
        QOIPP_CHECK(dec.image_desc() != nullptr);
        const qoypp::result er = dec.end();
        QOIPP_CHECK_EQ(ec(er.ec), ec(qoypp::error::caller_exception));
        QOIPP_CHECK_EQ(er.size, 6u);
        QOIPP_CHECK_EQ(y[0], 1u); QOIPP_CHECK_EQ(y[1], 3u); QOIPP_CHECK_EQ(u[0], 10u);
        QOIPP_CHECK_EQ(ec(dec.append(nullptr, 0u)), ec(qoypp::error::caller_exception));
    }
    // Direct buffer-sink iterator encoder exception preserves the written prefix and count.
    {
        const image im = make_image(6, 4, qoypp::yuv420p, 3, 99);
        std::vector<std::uint8_t> enc;
        QOIPP_CHECK_EQ(ec(encode_whole(im, enc).ec), ec(qoypp::error::ok));
        const std::size_t bound = static_cast<std::size_t>(qoypp::encode_bound(im.desc()).size);
        std::vector<std::uint8_t> out(bound, 0xCCu);
        sink_state st;
        (void)st;
        qoypp::encoder<qoypp::buffer_sink> e = qoypp::encode_begin(im.desc(),
            qoypp::buffer_sink{qoypp::byte_buffer{out.data(), out.size()}});
        iter_control cy{im.y.data(), 9, false};
        iter_control cu{im.u.data(), -1, false};
        iter_control cv{im.v.data(), -1, false};
        bool threw = false;
        try {
            e.append(it_t(&cy, 0), it_t(&cy, static_cast<std::ptrdiff_t>(im.y.size())),
                     it_t(&cu, 0), it_t(&cu, static_cast<std::ptrdiff_t>(im.u.size())),
                     it_t(&cv, 0), it_t(&cv, static_cast<std::ptrdiff_t>(im.v.size())));
        } catch (int) { threw = true; }
        QOIPP_CHECK(threw);
        QOIPP_CHECK_EQ(ec(e.status()), ec(qoypp::error::caller_exception));
        const qoypp::result er = e.end();
        QOIPP_CHECK_EQ(ec(er.ec), ec(qoypp::error::caller_exception));
        QOIPP_CHECK(er.size > 14u && er.size < enc.size());
        QOIPP_CHECK(std::equal(enc.begin(), enc.begin() + static_cast<std::ptrdiff_t>(er.size), out.begin()));
    }
}
