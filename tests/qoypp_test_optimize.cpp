#include "test_framework.hpp"
#include "qoypp_test_util.hpp"
#include "qoy_reference.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <new>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

using namespace qoypp_test_util;

namespace {

int ec(qoypp::error e) { return static_cast<int>(e); }

const std::uint8_t kGuardPre = 0x5Au;
const std::uint8_t kGuardPost = 0xA5u;
const std::size_t kGuardBytes = 16u;
const std::uint8_t kFill = 0xEEu;
const std::uint8_t kYuv420p = static_cast<std::uint8_t>(qoypp::yuv420p);
const std::uint8_t kYuva420p = static_cast<std::uint8_t>(qoypp::yuva420p);
const std::uint8_t kNv12 = static_cast<std::uint8_t>(qoypp::nv12);

qoypp::desc sentinel_desc() {
    return qoypp::desc{0xDEADBEEFu, 0xCAFEBABEu, 0x7Au, 0x7Bu};
}

bool desc_is_sentinel(const qoypp::desc& d) {
    return d.width == 0xDEADBEEFu && d.height == 0xCAFEBABEu &&
           d.format == 0x7Au && d.colorspace == 0x7Bu;
}

void check_desc_fields(const qoypp::desc& d, std::uint32_t w, std::uint32_t h,
                       std::uint8_t format, std::uint8_t colorspace) {
    QOIPP_CHECK_EQ(d.width, w);
    QOIPP_CHECK_EQ(d.height, h);
    QOIPP_CHECK_EQ(static_cast<int>(d.format), static_cast<int>(format));
    QOIPP_CHECK_EQ(static_cast<int>(d.colorspace), static_cast<int>(colorspace));
}

qoypp::bytes_view bytes_of(const std::vector<std::uint8_t>& bytes) {
    return qoypp::bytes_view{bytes.empty() ? nullptr : bytes.data(), bytes.size()};
}

std::vector<std::uint8_t> make_header(std::uint32_t w, std::uint32_t h,
                                      std::uint8_t channels, std::uint8_t colorspace) {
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
    s.push_back(channels);
    s.push_back(colorspace);
    return s;
}

void append_eof(std::vector<std::uint8_t>& s) {
    for (int i = 0; i < 8; ++i) s.push_back(0xFFu);
}

void append_888(std::vector<std::uint8_t>& s, std::uint8_t y0, std::uint8_t y1,
                std::uint8_t y2, std::uint8_t y3, std::uint8_t cb, std::uint8_t cr) {
    s.push_back(0xFEu);
    s.push_back(y0); s.push_back(y1); s.push_back(y2); s.push_back(y3);
    s.push_back(cb); s.push_back(cr);
}

void append_a18(std::vector<std::uint8_t>& s, std::uint8_t a) {
    s.push_back(0xF8u); s.push_back(a);
}

void append_a42(std::vector<std::uint8_t>& s, std::uint8_t packed) {
    s.push_back(0xF9u); s.push_back(packed);
}

void append_a44(std::vector<std::uint8_t>& s, std::uint8_t b1, std::uint8_t b2) {
    s.push_back(0xFAu); s.push_back(b1); s.push_back(b2);
}

void append_a48(std::vector<std::uint8_t>& s, std::uint8_t a0, std::uint8_t a1,
                std::uint8_t a2, std::uint8_t a3) {
    s.push_back(0xFBu);
    s.push_back(a0); s.push_back(a1); s.push_back(a2); s.push_back(a3);
}

void append_run(std::vector<std::uint8_t>& s, std::uint32_t blocks) {
    QOIPP_CHECK(blocks >= 1u && blocks <= 32897u);
    if (blocks == 1u) {
        s.push_back(0xFCu);
        return;
    }
    if (blocks <= 129u) {
        s.push_back(0xFDu);
        s.push_back(static_cast<std::uint8_t>(blocks - 2u));
        return;
    }
    const std::uint32_t count = blocks - 130u;
    s.push_back(0xFDu);
    s.push_back(static_cast<std::uint8_t>(0x80u | (count >> 8)));
    s.push_back(static_cast<std::uint8_t>(count & 0xFFu));
}

std::vector<std::uint8_t> run_bytes(std::uint32_t blocks) {
    std::vector<std::uint8_t> s;
    append_run(s, blocks);
    return s;
}

struct guarded_plane {
    std::vector<std::uint8_t> storage;
    std::size_t bytes;

    guarded_plane() : storage(), bytes(0) {}

    explicit guarded_plane(std::size_t n, std::uint8_t fill = kFill)
        : storage(kGuardBytes + n + kGuardBytes, 0u), bytes(n) {
        std::fill(storage.begin(), storage.begin() + static_cast<std::ptrdiff_t>(kGuardBytes), kGuardPre);
        if (n > 0u) {
            std::fill(storage.begin() + static_cast<std::ptrdiff_t>(kGuardBytes),
                      storage.begin() + static_cast<std::ptrdiff_t>(kGuardBytes + n), fill);
        }
        std::fill(storage.begin() + static_cast<std::ptrdiff_t>(kGuardBytes + n),
                  storage.end(), kGuardPost);
    }

    std::uint8_t* data() { return bytes ? storage.data() + kGuardBytes : nullptr; }
    const std::uint8_t* data() const { return bytes ? storage.data() + kGuardBytes : nullptr; }
    qoypp::byte_buffer buffer() { return qoypp::byte_buffer{data(), bytes}; }
    std::vector<std::uint8_t>::iterator begin() {
        return storage.begin() + static_cast<std::ptrdiff_t>(kGuardBytes);
    }
    std::vector<std::uint8_t>::iterator end() {
        return begin() + static_cast<std::ptrdiff_t>(bytes);
    }
    std::vector<std::uint8_t> snapshot() const {
        if (bytes == 0u) return std::vector<std::uint8_t>();
        return std::vector<std::uint8_t>(data(), data() + bytes);
    }
    bool guards_ok() const {
        if (storage.empty()) return bytes == 0u;
        if (storage.size() != kGuardBytes + bytes + kGuardBytes) return false;
        for (std::size_t i = 0; i < kGuardBytes; ++i) {
            if (storage[i] != kGuardPre) return false;
            if (storage[kGuardBytes + bytes + i] != kGuardPost) return false;
        }
        return true;
    }
};

enum output_layout { layout_yuv = 0, layout_yuva = 1, layout_nv12 = 2 };

struct plane_set {
    int kind;
    guarded_plane y, u, v, a, uv;

    plane_set(std::uint32_t w, std::uint32_t h, int k, std::uint8_t fill = kFill)
        : kind(k), y(), u(), v(), a(), uv() {
        const std::size_t n = static_cast<std::size_t>(w) * h;
        const std::size_t cn = chroma_width(w) * chroma_height(h);
        y = guarded_plane(n, fill);
        if (kind == layout_yuv) {
            u = guarded_plane(cn, fill);
            v = guarded_plane(cn, fill);
        } else if (kind == layout_yuva) {
            u = guarded_plane(cn, fill);
            v = guarded_plane(cn, fill);
            a = guarded_plane(n, fill);
        } else {
            uv = guarded_plane(2u * cn, fill);
        }
    }

    bool guards_ok() const {
        return y.guards_ok() && u.guards_ok() && v.guards_ok() && a.guards_ok() && uv.guards_ok();
    }
};

bool same_planes(const plane_set& lhs, const plane_set& rhs) {
    if (lhs.kind != rhs.kind) return false;
    if (lhs.y.snapshot() != rhs.y.snapshot()) return false;
    if (lhs.kind == layout_yuv || lhs.kind == layout_yuva) {
        if (lhs.u.snapshot() != rhs.u.snapshot()) return false;
        if (lhs.v.snapshot() != rhs.v.snapshot()) return false;
        if (lhs.kind == layout_yuva && lhs.a.snapshot() != rhs.a.snapshot()) return false;
    } else {
        if (lhs.uv.snapshot() != rhs.uv.snapshot()) return false;
    }
    return true;
}

std::uint64_t total_output_bytes(std::uint32_t w, std::uint32_t h, int kind) {
    const std::uint64_t n = static_cast<std::uint64_t>(w) * h;
    const std::uint64_t cw = (static_cast<std::uint64_t>(w) + 1u) / 2u;
    const std::uint64_t ch = (static_cast<std::uint64_t>(h) + 1u) / 2u;
    const std::uint64_t cn = cw * ch;
    return (kind == layout_yuva ? 2u * n : n) + 2u * cn;
}

qoypp::result decode_whole(qoypp::bytes_view in, plane_set& out, qoypp::desc& d) {
    if (out.kind == layout_yuv) {
        return qoypp::decode(in, d, out.y.buffer(), out.u.buffer(), out.v.buffer());
    }
    if (out.kind == layout_yuva) {
        return qoypp::decode(in, d, out.y.buffer(), out.u.buffer(), out.v.buffer(), out.a.buffer());
    }
    return qoypp::decode(in, d, out.y.buffer(), out.uv.buffer());
}

qoypp::decoder make_decoder(plane_set& out) {
    if (out.kind == layout_yuv) {
        return qoypp::decode_begin(out.y.buffer(), out.u.buffer(), out.v.buffer());
    }
    if (out.kind == layout_yuva) {
        return qoypp::decode_begin(out.y.buffer(), out.u.buffer(), out.v.buffer(), out.a.buffer());
    }
    return qoypp::decode_begin(out.y.buffer(), out.uv.buffer());
}

struct range_view {
    qoypp::error ec;
    std::uint64_t size;
    qoypp::desc d;
    int n;
    std::ptrdiff_t off[4];

    range_view() : ec(qoypp::error::ok), size(0), d(sentinel_desc()), n(0) {
        off[0] = off[1] = off[2] = off[3] = 0;
    }
};

range_view run_range_ptr(qoypp::bytes_view in, plane_set& out, qoypp::desc& d) {
    static const std::uint8_t empty_byte = 0u;
    const std::uint8_t* first = in.data;
    const std::uint8_t* last = in.data == nullptr ? nullptr : in.data + in.size;
    if (in.size == 0u) {
        first = &empty_byte;
        last = &empty_byte;
    }
    range_view rv;
    if (out.kind == layout_yuv) {
        const auto r = qoypp::decode_range(first, last, out.y.data(), out.u.data(), out.v.data(), &d);
        rv.ec = r.ec; rv.size = r.size; rv.n = 3;
        rv.off[0] = std::get<0>(r.out) - out.y.data();
        rv.off[1] = std::get<1>(r.out) - out.u.data();
        rv.off[2] = std::get<2>(r.out) - out.v.data();
    } else if (out.kind == layout_yuva) {
        const auto r = qoypp::decode_range(first, last, out.y.data(), out.u.data(), out.v.data(),
                                           out.a.data(), &d);
        rv.ec = r.ec; rv.size = r.size; rv.n = 4;
        rv.off[0] = std::get<0>(r.out) - out.y.data();
        rv.off[1] = std::get<1>(r.out) - out.u.data();
        rv.off[2] = std::get<2>(r.out) - out.v.data();
        rv.off[3] = std::get<3>(r.out) - out.a.data();
    } else {
        const auto r = qoypp::decode_range(first, last, out.y.data(), out.uv.data(), &d);
        rv.ec = r.ec; rv.size = r.size; rv.n = 2;
        rv.off[0] = std::get<0>(r.out) - out.y.data();
        rv.off[1] = std::get<1>(r.out) - out.uv.data();
    }
    rv.d = d;
    return rv;
}

range_view run_range_vec(const std::vector<std::uint8_t>& stream, plane_set& out, qoypp::desc& d) {
    range_view rv;
    if (out.kind == layout_yuv) {
        const auto r = qoypp::decode_range(stream.begin(), stream.end(),
                                           out.y.begin(), out.u.begin(), out.v.begin(), &d);
        rv.ec = r.ec; rv.size = r.size; rv.n = 3;
        rv.off[0] = std::get<0>(r.out) - out.y.begin();
        rv.off[1] = std::get<1>(r.out) - out.u.begin();
        rv.off[2] = std::get<2>(r.out) - out.v.begin();
    } else if (out.kind == layout_yuva) {
        const auto r = qoypp::decode_range(stream.begin(), stream.end(),
                                           out.y.begin(), out.u.begin(), out.v.begin(),
                                           out.a.begin(), &d);
        rv.ec = r.ec; rv.size = r.size; rv.n = 4;
        rv.off[0] = std::get<0>(r.out) - out.y.begin();
        rv.off[1] = std::get<1>(r.out) - out.u.begin();
        rv.off[2] = std::get<2>(r.out) - out.v.begin();
        rv.off[3] = std::get<3>(r.out) - out.a.begin();
    } else {
        const auto r = qoypp::decode_range(stream.begin(), stream.end(),
                                           out.y.begin(), out.uv.begin(), &d);
        rv.ec = r.ec; rv.size = r.size; rv.n = 2;
        rv.off[0] = std::get<0>(r.out) - out.y.begin();
        rv.off[1] = std::get<1>(r.out) - out.uv.begin();
    }
    rv.d = d;
    return rv;
}

std::size_t range_plane_bytes(const plane_set& out, int index) {
    if (out.kind == layout_nv12) return index == 0 ? out.y.bytes : out.uv.bytes;
    if (index == 0) return out.y.bytes;
    if (index == 1) return out.u.bytes;
    if (index == 2) return out.v.bytes;
    return out.a.bytes;
}

void check_range_offsets(const range_view& rv, const plane_set& live, bool full_success) {
    const int expected_n = live.kind == layout_nv12 ? 2 : (live.kind == layout_yuva ? 4 : 3);
    QOIPP_CHECK_EQ(rv.n, expected_n);
    std::uint64_t sum = 0;
    for (int i = 0; i < rv.n; ++i) {
        QOIPP_CHECK(rv.off[i] >= 0);
        const std::uint64_t used = static_cast<std::uint64_t>(rv.off[i]);
        const std::uint64_t cap = static_cast<std::uint64_t>(range_plane_bytes(live, i));
        QOIPP_CHECK_LE(used, cap);
        if (full_success) QOIPP_CHECK_EQ(used, cap);
        sum += used;
    }
    QOIPP_CHECK_EQ(sum, rv.size);
}

struct stream_summary {
    qoypp::error append_ec;
    qoypp::error end_ec;
    std::uint64_t size;
    qoypp::desc d;
    bool desc_present;

    stream_summary()
        : append_ec(qoypp::error::ok), end_ec(qoypp::error::ok), size(0),
          d(sentinel_desc()), desc_present(false) {}
};

template <class Body>
stream_summary run_stream_body(plane_set& out, Body body) {
    qoypp::decoder dec = make_decoder(out);
    stream_summary s;
    s.append_ec = body(dec);
    const qoypp::result er = dec.end();
    s.end_ec = er.ec;
    s.size = er.size;
    s.desc_present = dec.image_desc() != nullptr;
    s.d = s.desc_present ? *dec.image_desc() : sentinel_desc();
    return s;
}

stream_summary run_stream_ptr_split(qoypp::bytes_view in, plane_set& out, std::size_t split) {
    QOIPP_CHECK(split <= in.size);
    return run_stream_body(out, [&](qoypp::decoder& dec) -> qoypp::error {
        const std::size_t p1 = split;
        const std::size_t p2 = in.size - split;
        const std::uint8_t* d1 = p1 > 0u ? in.data : nullptr;
        const std::uint8_t* d2 = (p2 > 0u && in.data != nullptr) ? in.data + split : nullptr;
        const qoypp::error e1 = dec.append(d1, p1);
        const qoypp::error e2 = dec.append(d2, p2);
        if (e1 != qoypp::error::ok) {
            QOIPP_CHECK_EQ(ec(e2), ec(e1));
            return e1;
        }
        return e2;
    });
}

stream_summary run_stream_iter_split(const std::vector<std::uint8_t>& stream, plane_set& out,
                                     std::size_t split) {
    QOIPP_CHECK(split <= stream.size());
    const auto mid = stream.begin() + static_cast<std::ptrdiff_t>(split);
    return run_stream_body(out, [&](qoypp::decoder& dec) -> qoypp::error {
        const qoypp::error e1 = dec.append(stream.begin(), mid);
        const qoypp::error e2 = dec.append(mid, stream.end());
        if (e1 != qoypp::error::ok) {
            QOIPP_CHECK_EQ(ec(e2), ec(e1));
            return e1;
        }
        return e2;
    });
}

void check_stream_against_whole(const stream_summary& s, const plane_set& live,
                                const qoypp::result& wr, const qoypp::desc& wd,
                                const plane_set& whole) {
    const qoypp::error expected_append = wr.ec == qoypp::error::truncated ? qoypp::error::ok : wr.ec;
    QOIPP_CHECK_EQ(ec(s.append_ec), ec(expected_append));
    QOIPP_CHECK_EQ(ec(s.end_ec), ec(wr.ec));
    QOIPP_CHECK_EQ(s.size, wr.size);
    QOIPP_CHECK(same_planes(live, whole));
    QOIPP_CHECK(live.guards_ok());
    if (desc_is_sentinel(wd)) {
        QOIPP_CHECK(!s.desc_present);
    } else {
        QOIPP_CHECK(s.desc_present);
        check_desc_fields(s.d, wd.width, wd.height, wd.format, wd.colorspace);
    }
}

void check_range_against_whole(const range_view& rv, const plane_set& live,
                               const qoypp::result& wr, const qoypp::desc& wd,
                               const plane_set& whole) {
    QOIPP_CHECK_EQ(ec(rv.ec), ec(wr.ec));
    QOIPP_CHECK_EQ(rv.size, wr.size);
    QOIPP_CHECK(same_planes(live, whole));
    QOIPP_CHECK(live.guards_ok());
    check_range_offsets(rv, live, wr.ec == qoypp::error::ok);
    if (desc_is_sentinel(wd)) {
        QOIPP_CHECK(desc_is_sentinel(rv.d));
    } else {
        check_desc_fields(rv.d, wd.width, wd.height, wd.format, wd.colorspace);
    }
}

void check_decoded_expected(const plane_set& out, const image& expected, bool stream_alpha) {
    const std::size_t n = static_cast<std::size_t>(expected.width) * expected.height;
    const std::size_t cn = chroma_width(expected.width) * chroma_height(expected.height);
    QOIPP_CHECK(out.y.snapshot() == expected.y);
    if (out.kind == layout_yuv || out.kind == layout_yuva) {
        QOIPP_CHECK(out.u.snapshot() == expected.u);
        QOIPP_CHECK(out.v.snapshot() == expected.v);
    } else {
        std::vector<std::uint8_t> uv(2u * cn, 0u);
        for (std::size_t i = 0; i < cn; ++i) {
            uv[2u * i] = expected.u[i];
            uv[2u * i + 1u] = expected.v[i];
        }
        QOIPP_CHECK(out.uv.snapshot() == uv);
    }
    if (out.kind == layout_yuva) {
        std::vector<std::uint8_t> alpha;
        if (stream_alpha) {
            alpha = expected.a;
        } else {
            alpha.assign(n, 255u);
        }
        QOIPP_CHECK(out.a.snapshot() == alpha);
    }
}

void check_success_all_entries(const std::vector<std::uint8_t>& stream, const image& expected,
                               int out_kind, bool stream_alpha, std::uint8_t colorspace) {
    const std::uint32_t w = expected.width;
    const std::uint32_t h = expected.height;
    const std::uint8_t canonical = stream_alpha ? kYuva420p : kYuv420p;
    const qoypp::desc sentinel = sentinel_desc();
    plane_set whole(w, h, out_kind);
    qoypp::desc wd = sentinel;
    const qoypp::result wr = decode_whole(bytes_of(stream), whole, wd);
    QOIPP_CHECK_EQ(ec(wr.ec), ec(qoypp::error::ok));
    QOIPP_CHECK_EQ(wr.size, total_output_bytes(w, h, out_kind));
    QOIPP_CHECK(whole.guards_ok());
    QOIPP_CHECK(!desc_is_sentinel(wd));
    check_desc_fields(wd, w, h, canonical, colorspace);
    check_decoded_expected(whole, expected, stream_alpha);
    {
        plane_set live(w, h, out_kind);
        qoypp::desc d = sentinel;
        const range_view rv = run_range_ptr(bytes_of(stream), live, d);
        QOIPP_CHECK_EQ(ec(rv.ec), ec(qoypp::error::ok));
        QOIPP_CHECK_EQ(rv.size, wr.size);
        check_desc_fields(d, w, h, canonical, colorspace);
        QOIPP_CHECK(same_planes(live, whole));
        QOIPP_CHECK(live.guards_ok());
        check_range_offsets(rv, live, true);
        check_decoded_expected(live, expected, stream_alpha);
    }
    {
        plane_set live(w, h, out_kind);
        qoypp::desc d = sentinel;
        const range_view rv = run_range_vec(stream, live, d);
        QOIPP_CHECK_EQ(ec(rv.ec), ec(qoypp::error::ok));
        QOIPP_CHECK_EQ(rv.size, wr.size);
        check_desc_fields(d, w, h, canonical, colorspace);
        QOIPP_CHECK(same_planes(live, whole));
        QOIPP_CHECK(live.guards_ok());
        check_range_offsets(rv, live, true);
    }
    {
        plane_set live(w, h, out_kind);
        const stream_summary s = run_stream_ptr_split(bytes_of(stream), live, stream.size());
        QOIPP_CHECK_EQ(ec(s.append_ec), ec(qoypp::error::ok));
        QOIPP_CHECK_EQ(ec(s.end_ec), ec(qoypp::error::ok));
        QOIPP_CHECK_EQ(s.size, wr.size);
        QOIPP_CHECK(s.desc_present);
        check_desc_fields(s.d, w, h, canonical, colorspace);
        QOIPP_CHECK(same_planes(live, whole));
        QOIPP_CHECK(live.guards_ok());
    }
    {
        plane_set live(w, h, out_kind);
        const stream_summary s = run_stream_iter_split(stream, live, stream.size());
        QOIPP_CHECK_EQ(ec(s.append_ec), ec(qoypp::error::ok));
        QOIPP_CHECK_EQ(ec(s.end_ec), ec(qoypp::error::ok));
        QOIPP_CHECK_EQ(s.size, wr.size);
        QOIPP_CHECK(s.desc_present);
        check_desc_fields(s.d, w, h, canonical, colorspace);
        QOIPP_CHECK(same_planes(live, whole));
        QOIPP_CHECK(live.guards_ok());
    }
}

// P1/P2 mixed short stream: 8x4 (8 blocks), alpha chunks and RUN chunks interleaved.
std::vector<std::uint8_t> make_mixed_body(std::uint8_t channels) {
    std::vector<std::uint8_t> s = make_header(8u, 4u, channels, channels == 4u ? 1u : 0u);
    if (channels == 4u) append_a48(s, 10u, 20u, 30u, 40u);
    append_888(s, 1u, 2u, 3u, 4u, 10u, 20u);
    if (channels == 4u) append_a42(s, 0xDCu);
    append_888(s, 5u, 6u, 7u, 8u, 11u, 21u);
    if (channels == 4u) append_a18(s, 77u);
    s.push_back(0xFCu);
    s.push_back(0xFCu);
    if (channels == 4u) append_a44(s, 0x9Au, 0x76u);
    append_888(s, 9u, 10u, 11u, 12u, 12u, 22u);
    s.push_back(0xFDu); s.push_back(0x01u);
    return s;
}

std::vector<std::uint8_t> make_mixed_stream(std::uint8_t channels) {
    std::vector<std::uint8_t> s = make_mixed_body(channels);
    append_eof(s);
    return s;
}

image make_uniform_image(std::uint32_t w, std::uint32_t h, std::uint8_t format,
                         std::uint8_t y_value, std::uint8_t cb, std::uint8_t cr,
                         std::uint8_t alpha = 255u) {
    image im;
    im.width = w; im.height = h; im.format = format; im.colorspace = 0;
    const std::size_t n = static_cast<std::size_t>(w) * h;
    const std::size_t cn = chroma_width(w) * chroma_height(h);
    im.y.assign(n, y_value);
    im.u.assign(cn, cb);
    im.v.assign(cn, cr);
    if (format == kNv12) {
        im.uv.assign(2u * cn, 0u);
        for (std::size_t i = 0; i < cn; ++i) {
            im.uv[2u * i] = cb;
            im.uv[2u * i + 1u] = cr;
        }
    }
    if (format == kYuva420p) im.a.assign(n, alpha);
    return im;
}

} // namespace

QOIPP_TEST(optimize_nv12_run_lengths) {
    const std::uint32_t lengths[] = {1u, 2u, 129u, 130u, 32769u, 32897u};
    for (std::size_t li = 0; li < sizeof(lengths) / sizeof(lengths[0]); ++li) {
        const std::uint32_t run_blocks = lengths[li];
        qoipp_test::subtest("decode nv12 run " + std::to_string(run_blocks), [&]() {
            const std::uint32_t blocks = 1u + run_blocks;
            const std::uint32_t h = 2u * blocks;
            std::vector<std::uint8_t> s = make_header(2u, h, 3u, 0u);
            append_888(s, 11u, 22u, 33u, 44u, 17u, 203u);
            append_run(s, run_blocks);
            append_eof(s);
            image exp;
            exp.width = 2u; exp.height = h; exp.format = kYuv420p; exp.colorspace = 0u;
            exp.y.assign(static_cast<std::size_t>(2u) * h, 0u);
            exp.y[0] = 11u; exp.y[1] = 33u; exp.y[2] = 22u; exp.y[3] = 44u;
            for (std::uint32_t row = 2u; row < h; ++row) {
                const std::uint8_t v = (row % 2u == 0u) ? 33u : 44u;
                exp.y[2u * row] = v;
                exp.y[2u * row + 1u] = v;
            }
            exp.u.assign(blocks, 17u);
            exp.v.assign(blocks, 203u);
            check_success_all_entries(s, exp, layout_nv12, false, 0u);
        });
    }

    for (std::size_t li = 0; li < sizeof(lengths) / sizeof(lengths[0]); ++li) {
        const std::uint32_t run_blocks = lengths[li];
        qoipp_test::subtest("nv12 run overrun by one " + std::to_string(run_blocks), [&]() {
            const std::uint32_t h = 2u * run_blocks;
            std::vector<std::uint8_t> s = make_header(2u, h, 3u, 0u);
            append_888(s, 11u, 22u, 33u, 44u, 17u, 203u);
            append_run(s, run_blocks);
            append_eof(s);
            plane_set out(2u, h, layout_nv12, kFill);
            qoypp::desc d = sentinel_desc();
            const qoypp::result r = decode_whole(bytes_of(s), out, d);
            QOIPP_CHECK_EQ(ec(r.ec), ec(qoypp::error::invalid_data));
            QOIPP_CHECK_EQ(r.size, 6u);
            QOIPP_CHECK(out.guards_ok());
            check_desc_fields(d, 2u, h, kYuv420p, 0u);
            std::vector<std::uint8_t> exp_y(static_cast<std::size_t>(2u) * h, kFill);
            exp_y[0] = 11u; exp_y[1] = 33u; exp_y[2] = 22u; exp_y[3] = 44u;
            std::vector<std::uint8_t> exp_uv(static_cast<std::size_t>(2u) * run_blocks, kFill);
            exp_uv[0] = 17u; exp_uv[1] = 203u;
            QOIPP_CHECK(out.y.snapshot() == exp_y);
            QOIPP_CHECK(out.uv.snapshot() == exp_uv);
        });
    }

    {
        // Cross-row run: 6x4 has 3 blocks per block row; the run starts at block 1
        // and spans the row boundary.
        std::vector<std::uint8_t> s = make_header(6u, 4u, 3u, 0u);
        append_888(s, 1u, 2u, 3u, 4u, 10u, 20u);
        append_run(s, 5u);
        append_eof(s);
        image exp;
        exp.width = 6u; exp.height = 4u; exp.format = kYuv420p; exp.colorspace = 0u;
        exp.y = {1u, 3u, 3u, 3u, 3u, 3u,
                 2u, 4u, 4u, 4u, 4u, 4u,
                 3u, 3u, 3u, 3u, 3u, 3u,
                 4u, 4u, 4u, 4u, 4u, 4u};
        exp.u.assign(6u, 10u);
        exp.v.assign(6u, 20u);
        check_success_all_entries(s, exp, layout_nv12, false, 0u);
    }

    const std::uint32_t enc_lengths[] = {1u, 2u, 129u, 130u, 32769u, 32770u};
    for (std::size_t li = 0; li < sizeof(enc_lengths) / sizeof(enc_lengths[0]); ++li) {
        const std::uint32_t run_blocks = enc_lengths[li];
        qoipp_test::subtest("encode nv12 run " + std::to_string(run_blocks), [&]() {
            const std::uint32_t blocks = 1u + run_blocks;
            const std::uint32_t h = 2u * blocks;
            const image src = make_uniform_image(2u, h, kNv12, 33u, 17u, 203u);
            std::vector<std::uint8_t> enc;
            const qoypp::result er = encode_whole(src, enc);
            QOIPP_CHECK_EQ(ec(er.ec), ec(qoypp::error::ok));
            QOIPP_CHECK_EQ(static_cast<std::uint64_t>(enc.size()), er.size);
            const std::vector<std::uint8_t> block = make_qoy_block_buffer(src);
            QOIPP_CHECK_EQ(block.size(),
                           static_cast<std::size_t>(qoy_ref_block_size(2u, h, 3u)));
            std::vector<std::uint8_t> ref(
                static_cast<std::size_t>(qoypp::encode_bound(src.desc()).size), 0u);
            const int ref_len = qoy_ref_encode_block(block.data(), 2u, h, 3u, 0u,
                                                    ref.data(), static_cast<int>(ref.size()));
            QOIPP_CHECK(ref_len > 0);
            ref.resize(static_cast<std::size_t>(ref_len));
            QOIPP_CHECK(enc == ref);
            std::vector<std::uint8_t> tail;
            if (run_blocks <= 32769u) {
                tail = run_bytes(run_blocks);
            } else {
                tail = run_bytes(32769u);
                append_run(tail, 1u);
            }
            QOIPP_CHECK(enc.size() >= tail.size() + 8u);
            const std::size_t tail_off = enc.size() - 8u - tail.size();
            for (std::size_t i = 0; i < tail.size(); ++i) {
                QOIPP_CHECK_EQ(enc[tail_off + i], tail[i]);
            }
            for (std::size_t i = 0; i < 8u; ++i) {
                QOIPP_CHECK_EQ(enc[enc.size() - 8u + i], 0xFFu);
            }
            const image exp = make_uniform_image(2u, h, kYuv420p, 33u, 17u, 203u);
            check_success_all_entries(enc, exp, layout_nv12, false, 0u);
        });
    }
}

QOIPP_TEST(optimize_alpha_run_state) {
    {
        // A48 before a 2-block RUN_X: first block keeps A48 values, repeated block
        // repeats old.a2, then a differential A42 block updates from that state,
        // and the following block without alpha repeats a2 = 32.
        std::vector<std::uint8_t> s = make_header(8u, 2u, 4u, 0u);
        append_a48(s, 10u, 20u, 30u, 40u);
        append_run(s, 2u);
        append_a42(s, 0xDCu);
        append_888(s, 1u, 2u, 3u, 4u, 11u, 22u);
        append_888(s, 5u, 6u, 7u, 8u, 12u, 23u);
        append_eof(s);
        image exp;
        exp.width = 8u; exp.height = 2u; exp.format = kYuva420p; exp.colorspace = 0u;
        exp.y = {0u, 0u, 0u, 0u, 1u, 3u, 5u, 7u,
                 0u, 0u, 0u, 0u, 2u, 4u, 6u, 8u};
        exp.u = {0u, 0u, 11u, 12u};
        exp.v = {0u, 0u, 22u, 23u};
        exp.a = {10u, 30u, 30u, 30u, 31u, 32u, 32u, 32u,
                 20u, 40u, 30u, 30u, 29u, 27u, 32u, 32u};
        check_success_all_entries(s, exp, layout_yuva, true, 0u);
        check_success_all_entries(s, exp, layout_nv12, true, 0u);
    }
    {
        // RUN_1 applies A48 to its only block and must not apply the repeat rule
        // early to a3. The next A42 block predicts a1 from old.a3 = 40, not 30.
        std::vector<std::uint8_t> s = make_header(4u, 2u, 4u, 0u);
        append_a48(s, 10u, 20u, 30u, 40u);
        append_run(s, 1u);
        append_a42(s, 0xDAu);
        append_888(s, 1u, 2u, 3u, 4u, 11u, 22u);
        append_eof(s);
        image exp;
        exp.width = 4u; exp.height = 2u; exp.format = kYuva420p; exp.colorspace = 0u;
        exp.y = {0u, 0u, 1u, 3u,
                 0u, 0u, 2u, 4u};
        exp.u = {0u, 11u};
        exp.v = {0u, 22u};
        exp.a = {10u, 30u, 31u, 31u,
                 20u, 40u, 39u, 39u};
        check_success_all_entries(s, exp, layout_yuva, true, 0u);
    }
}

namespace {

struct named_stream {
    std::string name;
    std::vector<std::uint8_t> bytes;
    std::uint32_t width;
    std::uint32_t height;
};

std::vector<named_stream> make_variants(std::uint8_t channels) {
    std::vector<named_stream> v;
    const std::uint32_t w = 8u;
    const std::uint32_t h = 4u;
    const std::vector<std::uint8_t> body = make_mixed_body(channels);
    std::vector<std::uint8_t> base = body;
    append_eof(base);
    v.push_back(named_stream{"base", base, w, h});
    {
        std::vector<std::uint8_t> s = base;
        s.back() = 0xFEu;
        v.push_back(named_stream{"marker_wrong", s, w, h});
    }
    {
        std::vector<std::uint8_t> s = body;
        s.push_back(0xFFu); s.push_back(0xFFu); s.push_back(0xFEu);
        v.push_back(named_stream{"marker_short_bad", s, w, h});
    }
    {
        std::vector<std::uint8_t> s = body;
        for (int i = 0; i < 5; ++i) s.push_back(0xFFu);
        v.push_back(named_stream{"marker_short_truncated", s, w, h});
    }
    {
        std::vector<std::uint8_t> s = base;
        s.push_back(0x00u);
        v.push_back(named_stream{"trailing_zero", s, w, h});
    }
    {
        std::vector<std::uint8_t> s = base;
        s.push_back(0xFFu);
        v.push_back(named_stream{"trailing_ff", s, w, h});
    }
    if (channels == 3u) {
        std::vector<std::uint8_t> s = make_header(2u, 2u, 3u, 0u);
        append_a18(s, 77u);
        append_888(s, 1u, 2u, 3u, 4u, 10u, 20u);
        append_eof(s);
        v.push_back(named_stream{"alpha_in_three", s, 2u, 2u});
    } else {
        std::vector<std::uint8_t> s = make_header(2u, 2u, 4u, 0u);
        append_a48(s, 1u, 2u, 3u, 4u);
        append_a18(s, 5u);
        append_888(s, 1u, 2u, 3u, 4u, 10u, 20u);
        append_eof(s);
        v.push_back(named_stream{"alpha_then_alpha", s, 2u, 2u});
        std::vector<std::uint8_t> s2 = make_header(2u, 2u, 4u, 0u);
        append_a48(s2, 1u, 2u, 3u, 4u);
        v.push_back(named_stream{"alpha_no_block", s2, 2u, 2u});
    }
    {
        std::vector<std::uint8_t> s = make_header(4u, 2u, channels, 0u);
        if (channels == 4u) append_a48(s, 1u, 2u, 3u, 4u);
        append_888(s, 1u, 2u, 3u, 4u, 10u, 20u);
        append_run(s, 2u);
        append_eof(s);
        v.push_back(named_stream{"run_overrun", s, 4u, 2u});
    }
    {
        std::vector<std::uint8_t> s = make_header(2u, 2u, channels, 0u);
        append_run(s, 2u);
        append_eof(s);
        v.push_back(named_stream{"run_overrun_first", s, 2u, 2u});
    }
    {
        std::vector<std::uint8_t> s = make_header(2u, 262u, channels, 0u);
        if (channels == 4u) append_a48(s, 10u, 20u, 30u, 40u);
        append_888(s, 1u, 2u, 3u, 4u, 10u, 20u);
        append_run(s, 130u);
        append_eof(s);
        v.push_back(named_stream{"long_run", s, 2u, 262u});
    }
    return v;
}

void check_full_stream_entries(const std::vector<std::uint8_t>& stream, int out_kind,
                               std::uint32_t w, std::uint32_t h) {
    const qoypp::desc sentinel = sentinel_desc();
    plane_set whole(w, h, out_kind);
    qoypp::desc wd = sentinel;
    const qoypp::result wr = decode_whole(bytes_of(stream), whole, wd);
    QOIPP_CHECK(whole.guards_ok());
    {
        plane_set live(w, h, out_kind);
        qoypp::desc d = sentinel;
        const range_view rv = run_range_ptr(bytes_of(stream), live, d);
        check_range_against_whole(rv, live, wr, wd, whole);
    }
    {
        plane_set live(w, h, out_kind);
        qoypp::desc d = sentinel;
        const range_view rv = run_range_vec(stream, live, d);
        check_range_against_whole(rv, live, wr, wd, whole);
    }
    for (std::size_t split = 0; split <= stream.size(); ++split) {
        {
            plane_set live(w, h, out_kind);
            const stream_summary s = run_stream_ptr_split(bytes_of(stream), live, split);
            check_stream_against_whole(s, live, wr, wd, whole);
        }
        {
            plane_set live(w, h, out_kind);
            const stream_summary s = run_stream_iter_split(stream, live, split);
            check_stream_against_whole(s, live, wr, wd, whole);
        }
    }
}

void check_truncation_entries(const std::vector<std::uint8_t>& stream, int out_kind,
                              std::uint32_t w, std::uint32_t h) {
    const qoypp::desc sentinel = sentinel_desc();
    for (std::size_t cut = 0; cut <= stream.size(); ++cut) {
        const std::vector<std::uint8_t> prefix(
            stream.begin(), stream.begin() + static_cast<std::ptrdiff_t>(cut));
        plane_set whole(w, h, out_kind);
        qoypp::desc wd = sentinel;
        const qoypp::result wr = decode_whole(bytes_of(prefix), whole, wd);
        QOIPP_CHECK(whole.guards_ok());
        {
            plane_set live(w, h, out_kind);
            qoypp::desc d = sentinel;
            const range_view rv = run_range_ptr(bytes_of(prefix), live, d);
            check_range_against_whole(rv, live, wr, wd, whole);
        }
        {
            plane_set live(w, h, out_kind);
            qoypp::desc d = sentinel;
            const range_view rv = run_range_vec(prefix, live, d);
            check_range_against_whole(rv, live, wr, wd, whole);
        }
        {
            plane_set live(w, h, out_kind);
            const stream_summary s = run_stream_ptr_split(bytes_of(prefix), live, prefix.size());
            check_stream_against_whole(s, live, wr, wd, whole);
        }
        {
            plane_set live(w, h, out_kind);
            const stream_summary s = run_stream_iter_split(prefix, live, prefix.size());
            check_stream_against_whole(s, live, wr, wd, whole);
        }
        for (std::size_t split = 0; split <= prefix.size(); ++split) {
            {
                plane_set live(w, h, out_kind);
                const stream_summary s = run_stream_ptr_split(bytes_of(prefix), live, split);
                check_stream_against_whole(s, live, wr, wd, whole);
            }
            {
                plane_set live(w, h, out_kind);
                const stream_summary s = run_stream_iter_split(prefix, live, split);
                check_stream_against_whole(s, live, wr, wd, whole);
            }
        }
    }
}

void check_stream_summaries_equal(const stream_summary& a, const plane_set& pa,
                                  const stream_summary& b, const plane_set& pb) {
    QOIPP_CHECK_EQ(ec(b.append_ec), ec(a.append_ec));
    QOIPP_CHECK_EQ(ec(b.end_ec), ec(a.end_ec));
    QOIPP_CHECK_EQ(b.size, a.size);
    QOIPP_CHECK_EQ(b.desc_present, a.desc_present);
    if (a.desc_present) {
        check_desc_fields(b.d, a.d.width, a.d.height, a.d.format, a.d.colorspace);
    }
    QOIPP_CHECK(same_planes(pb, pa));
    QOIPP_CHECK(pa.guards_ok() && pb.guards_ok());
}

void check_deterministic_entries(const std::vector<std::uint8_t>& stream, int out_kind,
                                 std::uint32_t w, std::uint32_t h) {
    const qoypp::desc sentinel = sentinel_desc();
    plane_set whole_a(w, h, out_kind);
    plane_set whole_b(w, h, out_kind);
    qoypp::desc wda = sentinel;
    qoypp::desc wdb = sentinel;
    const qoypp::result ra = decode_whole(bytes_of(stream), whole_a, wda);
    const qoypp::result rb = decode_whole(bytes_of(stream), whole_b, wdb);
    QOIPP_CHECK_EQ(ec(rb.ec), ec(ra.ec));
    QOIPP_CHECK_EQ(rb.size, ra.size);
    QOIPP_CHECK(same_planes(whole_a, whole_b));
    QOIPP_CHECK(whole_a.guards_ok() && whole_b.guards_ok());
    if (desc_is_sentinel(wda)) {
        QOIPP_CHECK(desc_is_sentinel(wdb));
    } else {
        check_desc_fields(wdb, wda.width, wda.height, wda.format, wda.colorspace);
    }
    const std::size_t split = stream.size() / 2u;
    {
        plane_set live_a(w, h, out_kind), live_b(w, h, out_kind);
        const stream_summary sa = run_stream_ptr_split(bytes_of(stream), live_a, split);
        const stream_summary sb = run_stream_ptr_split(bytes_of(stream), live_b, split);
        check_stream_summaries_equal(sa, live_a, sb, live_b);
    }
    {
        plane_set live_a(w, h, out_kind), live_b(w, h, out_kind);
        const stream_summary sa = run_stream_iter_split(stream, live_a, split);
        const stream_summary sb = run_stream_iter_split(stream, live_b, split);
        check_stream_summaries_equal(sa, live_a, sb, live_b);
    }
    {
        plane_set live_a(w, h, out_kind), live_b(w, h, out_kind);
        qoypp::desc da = sentinel, db = sentinel;
        const range_view rva = run_range_ptr(bytes_of(stream), live_a, da);
        const range_view rvb = run_range_ptr(bytes_of(stream), live_b, db);
        QOIPP_CHECK_EQ(ec(rvb.ec), ec(rva.ec));
        QOIPP_CHECK_EQ(rvb.size, rva.size);
        QOIPP_CHECK_EQ(rvb.n, rva.n);
        for (int i = 0; i < rva.n; ++i) QOIPP_CHECK_EQ(rvb.off[i], rva.off[i]);
        QOIPP_CHECK(same_planes(live_a, live_b));
        QOIPP_CHECK(live_a.guards_ok() && live_b.guards_ok());
        if (desc_is_sentinel(da)) QOIPP_CHECK(desc_is_sentinel(db));
        else check_desc_fields(db, da.width, da.height, da.format, da.colorspace);
    }
    {
        plane_set live_a(w, h, out_kind), live_b(w, h, out_kind);
        qoypp::desc da = sentinel, db = sentinel;
        const range_view rva = run_range_vec(stream, live_a, da);
        const range_view rvb = run_range_vec(stream, live_b, db);
        QOIPP_CHECK_EQ(ec(rvb.ec), ec(rva.ec));
        QOIPP_CHECK_EQ(rvb.size, rva.size);
        QOIPP_CHECK_EQ(rvb.n, rva.n);
        for (int i = 0; i < rva.n; ++i) QOIPP_CHECK_EQ(rvb.off[i], rva.off[i]);
        QOIPP_CHECK(same_planes(live_a, live_b));
        QOIPP_CHECK(live_a.guards_ok() && live_b.guards_ok());
        if (desc_is_sentinel(da)) QOIPP_CHECK(desc_is_sentinel(db));
        else check_desc_fields(db, da.width, da.height, da.format, da.colorspace);
    }
}

void check_overrun_outputs(std::uint8_t channels, int out_kind) {
    const qoypp::desc sentinel = sentinel_desc();
    {
        std::vector<std::uint8_t> s = make_header(4u, 2u, channels, 0u);
        if (channels == 4u) append_a48(s, 1u, 2u, 3u, 4u);
        append_888(s, 1u, 2u, 3u, 4u, 10u, 20u);
        append_run(s, 2u);
        append_eof(s);
        plane_set out(4u, 2u, out_kind, kFill);
        qoypp::desc d = sentinel;
        const qoypp::result r = decode_whole(bytes_of(s), out, d);
        QOIPP_CHECK_EQ(ec(r.ec), ec(qoypp::error::invalid_data));
        QOIPP_CHECK_EQ(r.size, out_kind == layout_yuva ? 10u : 6u);
        QOIPP_CHECK(out.guards_ok());
        check_desc_fields(d, 4u, 2u, channels == 4u ? kYuva420p : kYuv420p, 0u);
        std::vector<std::uint8_t> exp_y(8u, kFill);
        exp_y[0] = 1u; exp_y[1] = 3u; exp_y[4] = 2u; exp_y[5] = 4u;
        QOIPP_CHECK(out.y.snapshot() == exp_y);
        if (out_kind == layout_nv12) {
            std::vector<std::uint8_t> exp_uv(4u, kFill);
            exp_uv[0] = 10u; exp_uv[1] = 20u;
            QOIPP_CHECK(out.uv.snapshot() == exp_uv);
        } else {
            std::vector<std::uint8_t> exp_u(2u, kFill), exp_v(2u, kFill);
            exp_u[0] = 10u; exp_v[0] = 20u;
            QOIPP_CHECK(out.u.snapshot() == exp_u);
            QOIPP_CHECK(out.v.snapshot() == exp_v);
            if (out_kind == layout_yuva) {
                std::vector<std::uint8_t> exp_a(8u, kFill);
                if (channels == 4u) {
                    exp_a[0] = 1u; exp_a[1] = 3u; exp_a[4] = 2u; exp_a[5] = 4u;
                } else {
                    exp_a[0] = 255u; exp_a[1] = 255u; exp_a[4] = 255u; exp_a[5] = 255u;
                }
                QOIPP_CHECK(out.a.snapshot() == exp_a);
            }
        }
    }
    {
        std::vector<std::uint8_t> s = make_header(2u, 2u, channels, 0u);
        append_run(s, 2u);
        append_eof(s);
        plane_set out(2u, 2u, out_kind, kFill);
        qoypp::desc d = sentinel;
        const qoypp::result r = decode_whole(bytes_of(s), out, d);
        QOIPP_CHECK_EQ(ec(r.ec), ec(qoypp::error::invalid_data));
        QOIPP_CHECK_EQ(r.size, 0u);
        QOIPP_CHECK(out.guards_ok());
        check_desc_fields(d, 2u, 2u, channels == 4u ? kYuva420p : kYuv420p, 0u);
        QOIPP_CHECK(out.y.snapshot() == std::vector<std::uint8_t>(4u, kFill));
        if (out_kind == layout_nv12) {
            QOIPP_CHECK(out.uv.snapshot() == std::vector<std::uint8_t>(2u, kFill));
        } else {
            QOIPP_CHECK(out.u.snapshot() == std::vector<std::uint8_t>(1u, kFill));
            QOIPP_CHECK(out.v.snapshot() == std::vector<std::uint8_t>(1u, kFill));
            if (out_kind == layout_yuva) {
                QOIPP_CHECK(out.a.snapshot() == std::vector<std::uint8_t>(4u, kFill));
            }
        }
    }
}

} // namespace

QOIPP_TEST(optimize_six_layout_split_and_truncate) {
    const std::uint8_t channels_list[2] = {3u, 4u};
    for (int ci = 0; ci < 2; ++ci) {
        const std::uint8_t channels = channels_list[ci];
        const std::vector<named_stream> variants = make_variants(channels);
        for (std::size_t vi = 0; vi < variants.size(); ++vi) {
            const named_stream& v = variants[vi];
            for (int out_kind = 0; out_kind < 3; ++out_kind) {
                qoipp_test::subtest(v.name + " ch" + std::to_string(channels) +
                                        " out" + std::to_string(out_kind), [&]() {
                    check_full_stream_entries(v.bytes, out_kind, v.width, v.height);
                    check_truncation_entries(v.bytes, out_kind, v.width, v.height);
                    check_deterministic_entries(v.bytes, out_kind, v.width, v.height);
                });
            }
        }
        for (int out_kind = 0; out_kind < 3; ++out_kind) {
            qoipp_test::subtest("overrun explicit ch" + std::to_string(channels) +
                                    " out" + std::to_string(out_kind), [&]() {
                check_overrun_outputs(channels, out_kind);
            });
        }
    }
    {
        // Alpha malformed streams must not produce partial output.
        const std::vector<std::uint8_t> s = make_header(2u, 2u, 3u, 0u);
        std::vector<std::uint8_t> bad = s;
        append_a18(bad, 77u);
        append_888(bad, 1u, 2u, 3u, 4u, 10u, 20u);
        append_eof(bad);
        plane_set out(2u, 2u, layout_yuv, kFill);
        qoypp::desc d = sentinel_desc();
        const qoypp::result r = decode_whole(bytes_of(bad), out, d);
        QOIPP_CHECK_EQ(ec(r.ec), ec(qoypp::error::invalid_data));
        QOIPP_CHECK_EQ(r.size, 0u);
        QOIPP_CHECK(out.guards_ok());
        QOIPP_CHECK(out.y.snapshot() == std::vector<std::uint8_t>(4u, kFill));
        const std::vector<std::uint8_t> s4 = make_header(2u, 2u, 4u, 0u);
        std::vector<std::uint8_t> bad4 = s4;
        append_a48(bad4, 1u, 2u, 3u, 4u);
        append_a18(bad4, 5u);
        append_888(bad4, 1u, 2u, 3u, 4u, 10u, 20u);
        append_eof(bad4);
        plane_set out4(2u, 2u, layout_yuva, kFill);
        qoypp::desc d4 = sentinel_desc();
        const qoypp::result r4 = decode_whole(bytes_of(bad4), out4, d4);
        QOIPP_CHECK_EQ(ec(r4.ec), ec(qoypp::error::invalid_data));
        QOIPP_CHECK_EQ(r4.size, 0u);
        QOIPP_CHECK(out4.guards_ok());
        QOIPP_CHECK(out4.y.snapshot() == std::vector<std::uint8_t>(4u, kFill));
        QOIPP_CHECK(out4.a.snapshot() == std::vector<std::uint8_t>(4u, kFill));
    }
}

QOIPP_TEST(optimize_odd_and_edge_sizes) {
    const std::uint32_t sizes[][2] = {
        {1u, 1u}, {1u, 17u}, {11u, 1u}, {7u, 4u}, {6u, 5u}, {511u, 511u}
    };
    const std::uint8_t formats[3] = {kYuv420p, kYuva420p, kNv12};
    for (std::size_t si = 0; si < sizeof(sizes) / sizeof(sizes[0]); ++si) {
        const std::uint32_t w = sizes[si][0];
        const std::uint32_t h = sizes[si][1];
        for (int fi = 0; fi < 3; ++fi) {
            const image src = make_image(w, h, formats[fi],
                static_cast<int>((si + static_cast<std::size_t>(fi)) % 4u),
                static_cast<std::uint32_t>(fi * 29u + si * 7u + 3u));
            std::vector<std::uint8_t> enc;
            const qoypp::result er = encode_whole(src, enc);
            QOIPP_CHECK_EQ(ec(er.ec), ec(qoypp::error::ok));
            QOIPP_CHECK_EQ(static_cast<std::uint64_t>(enc.size()), er.size);
            for (int out_kind = 0; out_kind < 3; ++out_kind) {
                qoipp_test::subtest(std::to_string(w) + "x" + std::to_string(h) +
                                        " in" + std::to_string(fi) +
                                        " out" + std::to_string(out_kind), [&]() {
                    check_success_all_entries(enc, src, out_kind,
                                              src.format == kYuva420p, src.colorspace);
                });
            }
        }
    }

    {
        // 3x5: right edge and bottom edge blocks keep out-of-range samples in the
        // prediction state; the following RUN carries old.y2/old.y3 into valid pixels.
        std::vector<std::uint8_t> s = make_header(3u, 5u, 3u, 0u);
        append_888(s, 1u, 2u, 3u, 4u, 10u, 20u);
        append_888(s, 5u, 6u, 7u, 8u, 11u, 21u);
        append_run(s, 4u);
        append_eof(s);
        image exp;
        exp.width = 3u; exp.height = 5u; exp.format = kYuv420p; exp.colorspace = 0u;
        exp.y = {1u, 3u, 5u,
                 2u, 4u, 6u,
                 7u, 7u, 7u,
                 8u, 8u, 8u,
                 7u, 7u, 7u};
        exp.u = {10u, 11u, 11u, 11u, 11u, 11u};
        exp.v = {20u, 21u, 21u, 21u, 21u, 21u};
        for (int out_kind = 0; out_kind < 3; ++out_kind) {
            check_success_all_entries(s, exp, out_kind, false, 0u);
        }
    }

    {
        // 511x511 uniform: the encoder splits the long run at 32769 blocks; the
        // run ends exactly on the last block row and the right/bottom edges clip.
        const std::uint32_t w = 511u;
        const std::uint32_t h = 511u;
        const image src = make_uniform_image(w, h, kYuv420p, 33u, 17u, 203u);
        std::vector<std::uint8_t> enc;
        const qoypp::result er = encode_whole(src, enc);
        QOIPP_CHECK_EQ(ec(er.ec), ec(qoypp::error::ok));
        QOIPP_CHECK(enc.size() < 64u);
        check_success_all_entries(enc, src, layout_nv12, false, 0u);
        check_success_all_entries(enc, src, layout_yuv, false, 0u);
    }
    {
        const std::uint32_t w = 511u;
        const std::uint32_t h = 511u;
        const image src = make_uniform_image(w, h, kYuva420p, 33u, 17u, 203u, 99u);
        std::vector<std::uint8_t> enc;
        const qoypp::result er = encode_whole(src, enc);
        QOIPP_CHECK_EQ(ec(er.ec), ec(qoypp::error::ok));
        QOIPP_CHECK(enc.size() < 64u);
        check_success_all_entries(enc, src, layout_yuva, true, 0u);
    }
}

namespace {

struct injected_error {
    int code;
};

template <class Category>
class injecting_read_iterator {
public:
    using iterator_category = Category;
    using value_type = std::uint8_t;
    using difference_type = std::ptrdiff_t;
    using pointer = const std::uint8_t*;
    using reference = const std::uint8_t&;

    injecting_read_iterator()
        : base_(nullptr), pos_(0), size_(0), throw_at_(-1), code_(0) {}
    injecting_read_iterator(const std::uint8_t* base, std::ptrdiff_t pos,
                            std::ptrdiff_t size, std::ptrdiff_t throw_at, int code)
        : base_(base), pos_(pos), size_(size), throw_at_(throw_at), code_(code) {}

    reference operator*() const { check(pos_); return base_[pos_]; }
    reference operator[](difference_type n) const { check(pos_ + n); return base_[pos_ + n]; }
    injecting_read_iterator& operator++() { ++pos_; return *this; }
    injecting_read_iterator operator++(int) {
        injecting_read_iterator copy(*this);
        ++pos_;
        return copy;
    }
    injecting_read_iterator& operator--() { --pos_; return *this; }
    injecting_read_iterator operator--(int) {
        injecting_read_iterator copy(*this);
        --pos_;
        return copy;
    }
    injecting_read_iterator& operator+=(difference_type n) { pos_ += n; return *this; }
    injecting_read_iterator& operator-=(difference_type n) { pos_ -= n; return *this; }
    injecting_read_iterator operator+(difference_type n) const {
        return injecting_read_iterator(base_, pos_ + n, size_, throw_at_, code_);
    }
    injecting_read_iterator operator-(difference_type n) const {
        return injecting_read_iterator(base_, pos_ - n, size_, throw_at_, code_);
    }
    difference_type operator-(const injecting_read_iterator& other) const {
        return pos_ - other.pos_;
    }
    bool operator==(const injecting_read_iterator& other) const { return pos_ == other.pos_; }
    bool operator!=(const injecting_read_iterator& other) const { return !(*this == other); }
    bool operator<(const injecting_read_iterator& other) const { return pos_ < other.pos_; }
    bool operator<=(const injecting_read_iterator& other) const { return pos_ <= other.pos_; }
    bool operator>(const injecting_read_iterator& other) const { return pos_ > other.pos_; }
    bool operator>=(const injecting_read_iterator& other) const { return pos_ >= other.pos_; }

private:
    void check(std::ptrdiff_t p) const {
        if (p < 0 || p >= size_) throw injected_error{-1};
        if (throw_at_ >= 0 && p >= throw_at_) throw injected_error{code_};
    }

    const std::uint8_t* base_;
    std::ptrdiff_t pos_;
    std::ptrdiff_t size_;
    std::ptrdiff_t throw_at_;
    int code_;
};

void check_exception_case(const std::vector<std::uint8_t>& stream, int out_kind,
                          std::uint32_t w, std::uint32_t h, std::size_t pre_split,
                          std::size_t throw_at, bool random_access) {
    QOIPP_CHECK(throw_at < stream.size());
    QOIPP_CHECK(pre_split <= throw_at);
    const qoypp::desc sentinel = sentinel_desc();
    const std::vector<std::uint8_t> prefix(
        stream.begin(), stream.begin() + static_cast<std::ptrdiff_t>(throw_at));
    plane_set ref(w, h, out_kind);
    qoypp::desc ref_d = sentinel;
    const qoypp::result rr = decode_whole(bytes_of(prefix), ref, ref_d);
    QOIPP_CHECK_EQ(ec(rr.ec), ec(qoypp::error::truncated));
    QOIPP_CHECK(ref.guards_ok());
    plane_set live(w, h, out_kind);
    qoypp::decoder dec = make_decoder(live);
    if (pre_split > 0u) {
        QOIPP_CHECK_EQ(ec(dec.append(stream.data(), pre_split)), ec(qoypp::error::ok));
    }
    const int marker = 0x5100 + static_cast<int>(throw_at) + (random_access ? 0 : 1);
    bool threw = false;
    int caught = 0;
    if (random_access) {
        using it_t = injecting_read_iterator<std::random_access_iterator_tag>;
        const it_t first(stream.data(), static_cast<std::ptrdiff_t>(pre_split),
                         static_cast<std::ptrdiff_t>(stream.size()),
                         static_cast<std::ptrdiff_t>(throw_at), marker);
        const it_t last(stream.data(), static_cast<std::ptrdiff_t>(stream.size()),
                        static_cast<std::ptrdiff_t>(stream.size()),
                        static_cast<std::ptrdiff_t>(throw_at), marker);
        try {
            (void)dec.append(first, last);
        } catch (const injected_error& e) {
            threw = true;
            caught = e.code;
        } catch (...) {
            threw = true;
            caught = -999;
        }
    } else {
        using it_t = injecting_read_iterator<std::input_iterator_tag>;
        const it_t first(stream.data(), static_cast<std::ptrdiff_t>(pre_split),
                         static_cast<std::ptrdiff_t>(stream.size()),
                         static_cast<std::ptrdiff_t>(throw_at), marker);
        const it_t last(stream.data(), static_cast<std::ptrdiff_t>(stream.size()),
                        static_cast<std::ptrdiff_t>(stream.size()),
                        static_cast<std::ptrdiff_t>(throw_at), marker);
        try {
            (void)dec.append(first, last);
        } catch (const injected_error& e) {
            threw = true;
            caught = e.code;
        } catch (...) {
            threw = true;
            caught = -999;
        }
    }
    QOIPP_CHECK(threw);
    QOIPP_CHECK_EQ(caught, marker);
    QOIPP_CHECK_EQ(ec(dec.status()), ec(qoypp::error::caller_exception));
    if (desc_is_sentinel(ref_d)) {
        QOIPP_CHECK(dec.image_desc() == nullptr);
    } else {
        QOIPP_CHECK(dec.image_desc() != nullptr);
        if (dec.image_desc() != nullptr) {
            check_desc_fields(*dec.image_desc(), ref_d.width, ref_d.height,
                              ref_d.format, ref_d.colorspace);
        }
    }
    QOIPP_CHECK(live.guards_ok());
    QOIPP_CHECK(same_planes(live, ref));
    QOIPP_CHECK_EQ(ec(dec.append(nullptr, 0u)), ec(qoypp::error::caller_exception));
    QOIPP_CHECK(live.guards_ok());
    QOIPP_CHECK(same_planes(live, ref));
    const qoypp::result er = dec.end();
    QOIPP_CHECK_EQ(ec(er.ec), ec(qoypp::error::caller_exception));
    QOIPP_CHECK_EQ(er.size, rr.size);
    const qoypp::result er2 = dec.end();
    QOIPP_CHECK_EQ(ec(er2.ec), ec(qoypp::error::caller_exception));
    QOIPP_CHECK_EQ(er2.size, rr.size);
    QOIPP_CHECK(live.guards_ok());
    QOIPP_CHECK(same_planes(live, ref));
    if (!desc_is_sentinel(ref_d)) QOIPP_CHECK(dec.image_desc() != nullptr);
}

} // namespace

QOIPP_TEST(optimize_iterator_exceptions) {
    std::vector<std::uint8_t> ordinary = make_header(4u, 4u, 4u, 0u);
    append_a48(ordinary, 10u, 20u, 30u, 40u);
    append_888(ordinary, 1u, 2u, 3u, 4u, 11u, 22u);
    append_888(ordinary, 5u, 6u, 7u, 8u, 12u, 23u);
    append_eof(ordinary);
    std::vector<std::uint8_t> run_stream = make_header(8u, 4u, 3u, 0u);
    append_888(run_stream, 1u, 2u, 3u, 4u, 10u, 20u);
    append_run(run_stream, 3u);
    append_eof(run_stream);
    QOIPP_CHECK_EQ(run_stream.size(), 31u);
    const char* ra_name = "random_access";
    const char* sp_name = "single_pass";
    for (int ra = 0; ra < 2; ++ra) {
        const bool random_access = ra == 0;
        const std::string tag = random_access ? ra_name : sp_name;
        qoipp_test::subtest("header midway " + tag, [&]() {
            check_exception_case(ordinary, layout_yuva, 4u, 4u, 0u, 6u, random_access);
        });
        qoipp_test::subtest("after header " + tag, [&]() {
            check_exception_case(ordinary, layout_yuva, 4u, 4u, 0u, 14u, random_access);
        });
        qoipp_test::subtest("after block " + tag, [&]() {
            check_exception_case(ordinary, layout_yuva, 4u, 4u, 0u, 26u, random_access);
        });
        qoipp_test::subtest("alpha split completed " + tag, [&]() {
            check_exception_case(ordinary, layout_yuva, 4u, 4u, 16u, 19u, random_access);
            check_exception_case(ordinary, layout_yuva, 4u, 4u, 16u, 26u, random_access);
        });
        qoipp_test::subtest("run split completed " + tag, [&]() {
            check_exception_case(run_stream, layout_nv12, 8u, 4u, 22u, 23u, random_access);
        });
    }
}

namespace {

class exact_input {
public:
    exact_input(const std::uint8_t* data, std::size_t size, std::size_t offset)
        : storage_(nullptr), size_(size), offset_(offset) {
        const std::size_t total = offset_ + size_;
        if (total > 0u) {
            storage_ = static_cast<std::uint8_t*>(::operator new(total));
            if (offset_ > 0u) std::memset(storage_, 0xCC, offset_);
            if (size_ > 0u) std::memcpy(storage_ + offset_, data, size_);
        }
    }
    explicit exact_input(const std::vector<std::uint8_t>& bytes, std::size_t offset)
        : exact_input(bytes.empty() ? nullptr : bytes.data(), bytes.size(), offset) {}
    ~exact_input() {
        if (storage_ != nullptr) ::operator delete(storage_);
    }
    exact_input(const exact_input&) = delete;
    exact_input& operator=(const exact_input&) = delete;

    const std::uint8_t* data() const {
        return storage_ == nullptr ? nullptr : storage_ + offset_;
    }
    std::size_t size() const { return size_; }
    qoypp::bytes_view view() const { return qoypp::bytes_view{data(), size_}; }

private:
    std::uint8_t* storage_;
    std::size_t size_;
    std::size_t offset_;
};

void check_exact_truncation(const std::vector<std::uint8_t>& stream,
                            const std::vector<std::uint8_t>& padded,
                            std::size_t cut, int out_kind,
                            std::uint32_t w, std::uint32_t h) {
    QOIPP_CHECK(cut <= stream.size());
    QOIPP_CHECK(padded.size() > cut);
    const qoypp::bytes_view ref_in{padded.data(), cut};
    plane_set ref(w, h, out_kind);
    qoypp::desc ref_d = sentinel_desc();
    const qoypp::result ref_r = decode_whole(ref_in, ref, ref_d);
    qoypp::desc ref_seen = sentinel_desc();
    const qoypp::error ref_peek = qoypp::peek_header(ref_in, ref_seen);
    const qoypp::result ref_ds = qoypp::decode_size(ref_in, 0u);
    const std::size_t offsets[3] = {0u, 3u, 7u};
    for (int oi = 0; oi < 3; ++oi) {
        const exact_input ex(stream.data(), cut, offsets[oi]);
        const qoypp::bytes_view in = ex.view();
        QOIPP_CHECK_EQ(ex.size(), cut);
        plane_set out(w, h, out_kind);
        qoypp::desc d = sentinel_desc();
        const qoypp::result r = decode_whole(in, out, d);
        QOIPP_CHECK_EQ(ec(r.ec), ec(ref_r.ec));
        QOIPP_CHECK_EQ(r.size, ref_r.size);
        QOIPP_CHECK(out.guards_ok());
        QOIPP_CHECK(same_planes(out, ref));
        if (desc_is_sentinel(ref_d)) QOIPP_CHECK(desc_is_sentinel(d));
        else check_desc_fields(d, ref_d.width, ref_d.height, ref_d.format, ref_d.colorspace);
        qoypp::desc seen = sentinel_desc();
        const qoypp::error pe = qoypp::peek_header(in, seen);
        QOIPP_CHECK_EQ(ec(pe), ec(ref_peek));
        if (desc_is_sentinel(ref_seen)) QOIPP_CHECK(desc_is_sentinel(seen));
        else check_desc_fields(seen, ref_seen.width, ref_seen.height,
                               ref_seen.format, ref_seen.colorspace);
        const qoypp::result ds = qoypp::decode_size(in, 0u);
        QOIPP_CHECK_EQ(ec(ds.ec), ec(ref_ds.ec));
        QOIPP_CHECK_EQ(ds.size, ref_ds.size);
        plane_set rout(w, h, out_kind);
        qoypp::desc rd = sentinel_desc();
        const range_view rv = run_range_ptr(in, rout, rd);
        QOIPP_CHECK_EQ(ec(rv.ec), ec(ref_r.ec));
        QOIPP_CHECK_EQ(rv.size, ref_r.size);
        QOIPP_CHECK(rout.guards_ok());
        QOIPP_CHECK(same_planes(rout, ref));
        check_range_offsets(rv, rout, ref_r.ec == qoypp::error::ok);
        if (desc_is_sentinel(ref_d)) QOIPP_CHECK(desc_is_sentinel(rd));
        else check_desc_fields(rd, ref_d.width, ref_d.height, ref_d.format, ref_d.colorspace);
        plane_set live(w, h, out_kind);
        const stream_summary s = run_stream_ptr_split(in, live, in.size);
        check_stream_against_whole(s, live, ref_r, ref_d, ref);
    }
}

} // namespace

QOIPP_TEST(optimize_exact_tail_and_unaligned_input) {
    const std::vector<std::uint8_t> stream = make_mixed_stream(4u);
    QOIPP_CHECK_EQ(stream.size(), 59u);
    const std::uint32_t w = 8u;
    const std::uint32_t h = 4u;
    const std::size_t tail_lengths[5] = {7u, 8u, 11u, 12u, 13u};
    const std::size_t offsets[6] = {0u, 1u, 2u, 3u, 5u, 7u};
    std::vector<std::uint8_t> padded = stream;
    padded.resize(stream.size() + 64u, 0u);
    for (int out_kind = 0; out_kind < 3; ++out_kind) {
        qoipp_test::subtest("exact unaligned out" + std::to_string(out_kind), [&]() {
            plane_set base(w, h, out_kind);
            qoypp::desc based = sentinel_desc();
            const qoypp::result baser = decode_whole(bytes_of(stream), base, based);
            QOIPP_CHECK_EQ(ec(baser.ec), ec(qoypp::error::ok));
            QOIPP_CHECK(base.guards_ok());
            for (std::size_t oi = 0; oi < sizeof(offsets) / sizeof(offsets[0]); ++oi) {
                const std::size_t off = offsets[oi];
                const exact_input full(stream, off);
                qoypp::desc seen = sentinel_desc();
                QOIPP_CHECK_EQ(ec(qoypp::peek_header(full.view(), seen)), ec(qoypp::error::ok));
                check_desc_fields(seen, w, h, kYuva420p, 1u);
                const qoypp::result ds = qoypp::decode_size(full.view(), 0u);
                QOIPP_CHECK_EQ(ec(ds.ec), ec(qoypp::error::ok));
                QOIPP_CHECK_EQ(ds.size, total_output_bytes(w, h, layout_yuva));
                plane_set out(w, h, out_kind);
                qoypp::desc d = sentinel_desc();
                const qoypp::result r = decode_whole(full.view(), out, d);
                QOIPP_CHECK_EQ(ec(r.ec), ec(qoypp::error::ok));
                QOIPP_CHECK_EQ(r.size, baser.size);
                QOIPP_CHECK(out.guards_ok());
                QOIPP_CHECK(same_planes(out, base));
                check_desc_fields(d, w, h, kYuva420p, 1u);
                plane_set rout(w, h, out_kind);
                qoypp::desc rd = sentinel_desc();
                const range_view rv = run_range_ptr(full.view(), rout, rd);
                check_range_against_whole(rv, rout, baser, based, base);
                for (std::size_t li = 0; li < sizeof(tail_lengths) / sizeof(tail_lengths[0]); ++li) {
                    const std::size_t tail_len = tail_lengths[li];
                    const std::size_t split = stream.size() - tail_len;
                    const exact_input p1(stream.data(), split, off);
                    const exact_input p2(stream.data() + split, tail_len,
                                         offsets[(oi + li) % 6u]);
                    plane_set live(w, h, out_kind);
                    const stream_summary s = run_stream_body(live, [&](qoypp::decoder& dec) {
                        const qoypp::error e1 = dec.append(p1.data(), p1.size());
                        const qoypp::error e2 = dec.append(p2.data(), p2.size());
                        if (e1 != qoypp::error::ok) {
                            QOIPP_CHECK_EQ(ec(e2), ec(e1));
                            return e1;
                        }
                        return e2;
                    });
                    QOIPP_CHECK_EQ(ec(s.append_ec), ec(qoypp::error::ok));
                    QOIPP_CHECK_EQ(ec(s.end_ec), ec(qoypp::error::ok));
                    QOIPP_CHECK_EQ(s.size, baser.size);
                    QOIPP_CHECK(s.desc_present);
                    check_desc_fields(s.d, w, h, kYuva420p, 1u);
                    QOIPP_CHECK(same_planes(live, base));
                    QOIPP_CHECK(live.guards_ok());
                }
            }
            {
                plane_set live(w, h, out_kind);
                const stream_summary s = run_stream_body(live, [&](qoypp::decoder& dec) {
                    std::size_t pos = 0u;
                    std::size_t ci = 0u;
                    while (pos < stream.size()) {
                        const std::size_t len = std::min(tail_lengths[ci % 5u],
                                                         stream.size() - pos);
                        const exact_input piece(stream.data() + pos, len, offsets[ci % 6u]);
                        const qoypp::error e = dec.append(piece.data(), piece.size());
                        if (e != qoypp::error::ok) return e;
                        pos += len;
                        ++ci;
                    }
                    return qoypp::error::ok;
                });
                check_stream_against_whole(s, live, baser, based, base);
            }
            for (std::size_t li = 0; li < sizeof(tail_lengths) / sizeof(tail_lengths[0]); ++li) {
                const std::size_t tail_len = tail_lengths[li];
                check_exact_truncation(stream, padded, tail_len, out_kind, w, h);
                check_exact_truncation(stream, padded, 14u + tail_len, out_kind, w, h);
                check_exact_truncation(stream, padded, stream.size() - tail_len,
                                       out_kind, w, h);
            }
        });
    }
}
