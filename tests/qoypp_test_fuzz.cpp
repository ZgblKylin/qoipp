#include "test_framework.hpp"
#include "qoypp_test_util.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

using namespace qoypp_test_util;

namespace {

std::size_t env_size(const char* name, std::size_t fallback) {
    const char* text = std::getenv(name);
    if (text == nullptr || *text == '\0') return fallback;
    char* end = nullptr;
    const unsigned long long value = std::strtoull(text, &end, 0);
    if (end == text || value == 0) return fallback;
    return static_cast<std::size_t>(value);
}

std::uint64_t env_seed(const char* name, std::uint64_t fallback) {
    const char* text = std::getenv(name);
    if (text == nullptr || *text == '\0') return fallback;
    char* end = nullptr;
    const unsigned long long value = std::strtoull(text, &end, 0);
    if (end == text) return fallback;
    return static_cast<std::uint64_t>(value);
}

int ec(qoypp::error e) { return static_cast<int>(e); }

const std::uint64_t kMaxOut = 65536u;

qoypp::bytes_view bytes_of(const std::vector<std::uint8_t>& s) {
    return qoypp::bytes_view{s.empty() ? nullptr : s.data(), s.size()};
}

std::uint8_t random_byte(rng& random) {
    return static_cast<std::uint8_t>(random.next() & 0xFFu);
}

std::vector<std::uint8_t> header_bytes(std::uint32_t w, std::uint32_t h,
                                       std::uint8_t ch, std::uint8_t cs) {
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
    s.push_back(ch);
    s.push_back(cs);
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

void check_desc(const qoypp::desc& actual, const qoypp::desc& expected) {
    QOIPP_CHECK_EQ(actual.width, expected.width);
    QOIPP_CHECK_EQ(actual.height, expected.height);
    QOIPP_CHECK_EQ(static_cast<int>(actual.format), static_cast<int>(expected.format));
    QOIPP_CHECK_EQ(actual.colorspace, expected.colorspace);
}

bool is_allowed_decode_error(qoypp::error e) {
    return e == qoypp::error::ok || e == qoypp::error::invalid_header ||
           e == qoypp::error::truncated || e == qoypp::error::invalid_data ||
           e == qoypp::error::buffer_too_small || e == qoypp::error::size_overflow;
}

template <int OutFmt>
struct full_buffers {
    std::vector<std::uint8_t> y, u, v, a, uv;
};

template <int OutFmt>
full_buffers<OutFmt> make_buffers(std::uint64_t yn, std::uint64_t cn) {
    full_buffers<OutFmt> b;
    if (OutFmt == static_cast<int>(qoypp::yuv420p)) {
        b.y.assign(static_cast<std::size_t>(yn), 0xEEu);
        b.u.assign(static_cast<std::size_t>(cn), 0xEEu);
        b.v.assign(static_cast<std::size_t>(cn), 0xEEu);
    } else if (OutFmt == static_cast<int>(qoypp::yuva420p)) {
        b.y.assign(static_cast<std::size_t>(yn), 0xEEu);
        b.u.assign(static_cast<std::size_t>(cn), 0xEEu);
        b.v.assign(static_cast<std::size_t>(cn), 0xEEu);
        b.a.assign(static_cast<std::size_t>(yn), 0xEEu);
    } else {
        b.y.assign(static_cast<std::size_t>(yn), 0xEEu);
        b.uv.assign(static_cast<std::size_t>(2u * cn), 0xEEu);
    }
    return b;
}

template <int OutFmt>
bool planes_equal(const full_buffers<OutFmt>& a, const full_buffers<OutFmt>& b) {
    if (OutFmt == static_cast<int>(qoypp::yuv420p)) {
        return a.y == b.y && a.u == b.u && a.v == b.v;
    }
    if (OutFmt == static_cast<int>(qoypp::yuva420p)) {
        return a.y == b.y && a.u == b.u && a.v == b.v && a.a == b.a;
    }
    return a.y == b.y && a.uv == b.uv;
}

template <int OutFmt>
qoypp::decoder make_decoder(full_buffers<OutFmt>& b) {
    if (OutFmt == static_cast<int>(qoypp::yuv420p)) {
        return qoypp::decode_begin({b.y.data(), b.y.size()}, {b.u.data(), b.u.size()},
                                   {b.v.data(), b.v.size()});
    }
    if (OutFmt == static_cast<int>(qoypp::yuva420p)) {
        return qoypp::decode_begin({b.y.data(), b.y.size()}, {b.u.data(), b.u.size()},
                                   {b.v.data(), b.v.size()}, {b.a.data(), b.a.size()});
    }
    return qoypp::decode_begin({b.y.data(), b.y.size()}, {b.uv.data(), b.uv.size()});
}

template <int OutFmt>
qoypp::result whole_decode(const std::vector<std::uint8_t>& bytes,
                           full_buffers<OutFmt>& b, qoypp::desc& d) {
    const qoypp::bytes_view in = bytes_of(bytes);
    if (OutFmt == static_cast<int>(qoypp::yuv420p)) {
        return qoypp::decode(in, d, {b.y.data(), b.y.size()}, {b.u.data(), b.u.size()},
                             {b.v.data(), b.v.size()});
    }
    if (OutFmt == static_cast<int>(qoypp::yuva420p)) {
        return qoypp::decode(in, d, {b.y.data(), b.y.size()}, {b.u.data(), b.u.size()},
                             {b.v.data(), b.v.size()}, {b.a.data(), b.a.size()});
    }
    return qoypp::decode(in, d, {b.y.data(), b.y.size()}, {b.uv.data(), b.uv.size()});
}

void check_counts2(std::uint64_t total, std::ptrdiff_t a, std::ptrdiff_t b,
                   std::size_t as, std::size_t bs, bool full) {
    QOIPP_CHECK(a >= 0); QOIPP_CHECK(b >= 0);
    const std::uint64_t ua = static_cast<std::uint64_t>(a);
    const std::uint64_t ub = static_cast<std::uint64_t>(b);
    QOIPP_CHECK_LE(ua, static_cast<std::uint64_t>(as));
    QOIPP_CHECK_LE(ub, static_cast<std::uint64_t>(bs));
    QOIPP_CHECK_EQ(ua + ub, total);
    if (full) {
        QOIPP_CHECK_EQ(ua, static_cast<std::uint64_t>(as));
        QOIPP_CHECK_EQ(ub, static_cast<std::uint64_t>(bs));
    }
}

void check_counts3(std::uint64_t total, std::ptrdiff_t a, std::ptrdiff_t b, std::ptrdiff_t c,
                   std::size_t as, std::size_t bs, std::size_t cs, bool full) {
    QOIPP_CHECK(a >= 0); QOIPP_CHECK(b >= 0); QOIPP_CHECK(c >= 0);
    const std::uint64_t ua = static_cast<std::uint64_t>(a);
    const std::uint64_t ub = static_cast<std::uint64_t>(b);
    const std::uint64_t uc = static_cast<std::uint64_t>(c);
    QOIPP_CHECK_LE(ua, static_cast<std::uint64_t>(as));
    QOIPP_CHECK_LE(ub, static_cast<std::uint64_t>(bs));
    QOIPP_CHECK_LE(uc, static_cast<std::uint64_t>(cs));
    QOIPP_CHECK_EQ(ua + ub + uc, total);
    if (full) {
        QOIPP_CHECK_EQ(ua, static_cast<std::uint64_t>(as));
        QOIPP_CHECK_EQ(ub, static_cast<std::uint64_t>(bs));
        QOIPP_CHECK_EQ(uc, static_cast<std::uint64_t>(cs));
    }
}

void check_counts4(std::uint64_t total, std::ptrdiff_t a, std::ptrdiff_t b,
                   std::ptrdiff_t c, std::ptrdiff_t d, std::size_t as, std::size_t bs,
                   std::size_t cs, std::size_t ds, bool full) {
    QOIPP_CHECK(a >= 0); QOIPP_CHECK(b >= 0); QOIPP_CHECK(c >= 0); QOIPP_CHECK(d >= 0);
    const std::uint64_t ua = static_cast<std::uint64_t>(a);
    const std::uint64_t ub = static_cast<std::uint64_t>(b);
    const std::uint64_t uc = static_cast<std::uint64_t>(c);
    const std::uint64_t ud = static_cast<std::uint64_t>(d);
    QOIPP_CHECK_LE(ua, static_cast<std::uint64_t>(as));
    QOIPP_CHECK_LE(ub, static_cast<std::uint64_t>(bs));
    QOIPP_CHECK_LE(uc, static_cast<std::uint64_t>(cs));
    QOIPP_CHECK_LE(ud, static_cast<std::uint64_t>(ds));
    QOIPP_CHECK_EQ(ua + ub + uc + ud, total);
    if (full) {
        QOIPP_CHECK_EQ(ua, static_cast<std::uint64_t>(as));
        QOIPP_CHECK_EQ(ub, static_cast<std::uint64_t>(bs));
        QOIPP_CHECK_EQ(uc, static_cast<std::uint64_t>(cs));
        QOIPP_CHECK_EQ(ud, static_cast<std::uint64_t>(ds));
    }
}

template <int OutFmt>
void check_stream_entries(const std::vector<std::uint8_t>& bytes,
                          const full_buffers<OutFmt>& whole,
                          const qoypp::result& wr, const qoypp::desc& peek,
                          std::uint64_t yn, std::uint64_t cn) {
    for (int mode = 0; mode < 3; ++mode) {
        full_buffers<OutFmt> live = make_buffers<OutFmt>(yn, cn);
        qoypp::decoder dec = make_decoder<OutFmt>(live);
        qoypp::error ae = qoypp::error::ok;
        if (mode == 0) {
            if (bytes.empty()) ae = dec.append(nullptr, 0u);
            else ae = dec.append(bytes.data(), bytes.size());
        } else if (mode == 1) {
            ae = dec.append(bytes.begin(), bytes.end());
        } else {
            for (std::size_t i = 0; i < bytes.size(); ++i) {
                ae = dec.append(bytes.data() + i, 1u);
                if (ae != qoypp::error::ok) break;
            }
        }
        const qoypp::result er = dec.end();
        QOIPP_CHECK_EQ(ec(er.ec), ec(wr.ec));
        QOIPP_CHECK_EQ(er.size, wr.size);
        QOIPP_CHECK(planes_equal<OutFmt>(live, whole));
        QOIPP_CHECK(dec.image_desc() != nullptr);
        if (dec.image_desc() != nullptr) check_desc(*dec.image_desc(), peek);
        const qoypp::result er2 = dec.end();
        QOIPP_CHECK_EQ(ec(er2.ec), ec(er.ec));
        QOIPP_CHECK_EQ(er2.size, er.size);
        const qoypp::error expected_append = wr.ec == qoypp::error::truncated
            ? qoypp::error::ok : wr.ec;
        QOIPP_CHECK_EQ(ec(ae), ec(expected_append));
    }
}

template <int OutFmt>
void check_range_entries(const std::vector<std::uint8_t>& bytes,
                         const full_buffers<OutFmt>& whole,
                         const qoypp::result& wr, const qoypp::desc& peek,
                         std::uint64_t yn, std::uint64_t cn) {
    const bool full = wr.ec == qoypp::error::ok;
    // Pointer input, pointer output.
    {
        full_buffers<OutFmt> live = make_buffers<OutFmt>(yn, cn);
        qoypp::desc d{7u, 7u, 7u, 7u};
        const std::uint8_t* const first = bytes.data();
        const std::uint8_t* const last = bytes.data() + bytes.size();
        if (OutFmt == static_cast<int>(qoypp::yuv420p)) {
            const auto r = qoypp::decode_range(first, last, live.y.data(), live.u.data(),
                                               live.v.data(), &d);
            QOIPP_CHECK_EQ(ec(r.ec), ec(wr.ec));
            QOIPP_CHECK_EQ(r.size, wr.size);
            QOIPP_CHECK(planes_equal<OutFmt>(live, whole));
            check_desc(d, peek);
            check_counts3(r.size,
                std::get<0>(r.out) - live.y.data(),
                std::get<1>(r.out) - live.u.data(),
                std::get<2>(r.out) - live.v.data(),
                static_cast<std::size_t>(yn), static_cast<std::size_t>(cn),
                static_cast<std::size_t>(cn), full);
        } else if (OutFmt == static_cast<int>(qoypp::yuva420p)) {
            const auto r = qoypp::decode_range(first, last, live.y.data(), live.u.data(),
                                               live.v.data(), live.a.data(), &d);
            QOIPP_CHECK_EQ(ec(r.ec), ec(wr.ec));
            QOIPP_CHECK_EQ(r.size, wr.size);
            QOIPP_CHECK(planes_equal<OutFmt>(live, whole));
            check_desc(d, peek);
            check_counts4(r.size,
                std::get<0>(r.out) - live.y.data(),
                std::get<1>(r.out) - live.u.data(),
                std::get<2>(r.out) - live.v.data(),
                std::get<3>(r.out) - live.a.data(),
                static_cast<std::size_t>(yn), static_cast<std::size_t>(cn),
                static_cast<std::size_t>(cn), static_cast<std::size_t>(yn), full);
        } else {
            const auto r = qoypp::decode_range(first, last, live.y.data(), live.uv.data(), &d);
            QOIPP_CHECK_EQ(ec(r.ec), ec(wr.ec));
            QOIPP_CHECK_EQ(r.size, wr.size);
            QOIPP_CHECK(planes_equal<OutFmt>(live, whole));
            check_desc(d, peek);
            check_counts2(r.size,
                std::get<0>(r.out) - live.y.data(),
                std::get<1>(r.out) - live.uv.data(),
                static_cast<std::size_t>(yn), static_cast<std::size_t>(2u * cn), full);
        }
    }
    // Vector input, vector output.
    {
        full_buffers<OutFmt> live = make_buffers<OutFmt>(yn, cn);
        qoypp::desc d{7u, 7u, 7u, 7u};
        if (OutFmt == static_cast<int>(qoypp::yuv420p)) {
            const auto r = qoypp::decode_range(bytes.begin(), bytes.end(),
                                               live.y.begin(), live.u.begin(), live.v.begin(), &d);
            QOIPP_CHECK_EQ(ec(r.ec), ec(wr.ec));
            QOIPP_CHECK_EQ(r.size, wr.size);
            QOIPP_CHECK(planes_equal<OutFmt>(live, whole));
            check_desc(d, peek);
            check_counts3(r.size,
                std::distance(live.y.begin(), std::get<0>(r.out)),
                std::distance(live.u.begin(), std::get<1>(r.out)),
                std::distance(live.v.begin(), std::get<2>(r.out)),
                static_cast<std::size_t>(yn), static_cast<std::size_t>(cn),
                static_cast<std::size_t>(cn), full);
        } else if (OutFmt == static_cast<int>(qoypp::yuva420p)) {
            const auto r = qoypp::decode_range(bytes.begin(), bytes.end(), live.y.begin(),
                                               live.u.begin(), live.v.begin(), live.a.begin(), &d);
            QOIPP_CHECK_EQ(ec(r.ec), ec(wr.ec));
            QOIPP_CHECK_EQ(r.size, wr.size);
            QOIPP_CHECK(planes_equal<OutFmt>(live, whole));
            check_desc(d, peek);
            check_counts4(r.size,
                std::distance(live.y.begin(), std::get<0>(r.out)),
                std::distance(live.u.begin(), std::get<1>(r.out)),
                std::distance(live.v.begin(), std::get<2>(r.out)),
                std::distance(live.a.begin(), std::get<3>(r.out)),
                static_cast<std::size_t>(yn), static_cast<std::size_t>(cn),
                static_cast<std::size_t>(cn), static_cast<std::size_t>(yn), full);
        } else {
            const auto r = qoypp::decode_range(bytes.begin(), bytes.end(),
                                               live.y.begin(), live.uv.begin(), &d);
            QOIPP_CHECK_EQ(ec(r.ec), ec(wr.ec));
            QOIPP_CHECK_EQ(r.size, wr.size);
            QOIPP_CHECK(planes_equal<OutFmt>(live, whole));
            check_desc(d, peek);
            check_counts2(r.size,
                std::distance(live.y.begin(), std::get<0>(r.out)),
                std::distance(live.uv.begin(), std::get<1>(r.out)),
                static_cast<std::size_t>(yn), static_cast<std::size_t>(2u * cn), full);
        }
    }
}

template <int OutFmt>
void check_decode_target(const std::vector<std::uint8_t>& bytes, const qoypp::desc& peek) {
    const std::uint64_t w = peek.width;
    const std::uint64_t h = peek.height;
    const std::uint64_t yn = w * h;
    const std::uint64_t cn = ((w + 1u) / 2u) * ((h + 1u) / 2u);
    const std::uint64_t total = (OutFmt == static_cast<int>(qoypp::yuva420p) ? 2u * yn : yn) + 2u * cn;
    full_buffers<OutFmt> whole = make_buffers<OutFmt>(yn, cn);
    qoypp::desc whole_desc{7u, 7u, 7u, 7u};
    const qoypp::result wr = whole_decode<OutFmt>(bytes, whole, whole_desc);
    QOIPP_CHECK(is_allowed_decode_error(wr.ec));
    QOIPP_CHECK_LE(wr.size, total);
    check_desc(whole_desc, peek);
    if (wr.ec == qoypp::error::ok) QOIPP_CHECK_EQ(wr.size, total);
    check_stream_entries<OutFmt>(bytes, whole, wr, peek, yn, cn);
    check_range_entries<OutFmt>(bytes, whole, wr, peek, yn, cn);
}

void check_decode_consistency(const std::vector<std::uint8_t>& bytes) {
    const qoypp::bytes_view in = bytes_of(bytes);
    qoypp::desc peek{9u, 9u, 9u, 9u};
    const qoypp::error peek_ec = qoypp::peek_header(in, peek);
    const qoypp::result ds0 = qoypp::decode_size(in, 0u);
    if (peek_ec == qoypp::error::ok) {
        QOIPP_CHECK(ds0.ec == qoypp::error::ok || ds0.ec == qoypp::error::size_overflow);
    } else {
        QOIPP_CHECK_EQ(ec(ds0.ec), ec(peek_ec));
        QOIPP_CHECK_EQ(peek.width, 9u);
        QOIPP_CHECK_EQ(peek.height, 9u);
    }
    const unsigned target_formats[3] = {qoypp::yuv420p, qoypp::yuva420p, qoypp::nv12};
    for (int i = 0; i < 3; ++i) {
        const qoypp::result ds = qoypp::decode_size(in, target_formats[i]);
        if (peek_ec == qoypp::error::ok) {
            QOIPP_CHECK(ds.ec == qoypp::error::ok || ds.ec == qoypp::error::size_overflow);
        } else {
            QOIPP_CHECK_EQ(ec(ds.ec), ec(peek_ec));
        }
    }

    qoypp::desc wd{9u, 9u, 9u, 9u};
    const qoypp::result wr = qoypp::decode(in, wd, {nullptr, 0u}, {nullptr, 0u}, {nullptr, 0u});
    if (peek_ec != qoypp::error::ok) {
        QOIPP_CHECK_EQ(ec(wr.ec), ec(peek_ec));
        QOIPP_CHECK_EQ(wd.width, 9u);
        QOIPP_CHECK_EQ(wd.height, 9u);
    } else {
        QOIPP_CHECK(wr.ec == qoypp::error::size_overflow || wr.ec == qoypp::error::buffer_too_small);
        QOIPP_CHECK_EQ(wr.size, 0u);
        check_desc(wd, peek);
    }

    qoypp::decoder dec = qoypp::decode_begin({nullptr, 0u}, {nullptr, 0u}, {nullptr, 0u});
    if (bytes.empty()) (void)dec.append(nullptr, 0u);
    else (void)dec.append(bytes.data(), bytes.size());
    const qoypp::result sr = dec.end();
    QOIPP_CHECK_EQ(ec(sr.ec), ec(wr.ec));
    QOIPP_CHECK_EQ(sr.size, 0u);
    if (peek_ec == qoypp::error::ok) {
        QOIPP_CHECK(dec.image_desc() != nullptr);
        if (dec.image_desc() != nullptr) check_desc(*dec.image_desc(), peek);
    } else {
        QOIPP_CHECK(dec.image_desc() == nullptr);
    }

    if (peek_ec == qoypp::error::ok) {
        const std::uint64_t w = peek.width;
        const std::uint64_t h = peek.height;
        const std::uint64_t yn = w * h;
        const std::uint64_t cn = ((w + 1u) / 2u) * ((h + 1u) / 2u);
        if (yn <= kMaxOut && cn <= kMaxOut) {
            const std::uint64_t yuv_total = yn + 2u * cn;
            const std::uint64_t yuva_total = 2u * yn + 2u * cn;
            if (yuv_total <= kMaxOut) {
                check_decode_target<qoypp::yuv420p>(bytes, peek);
                check_decode_target<qoypp::nv12>(bytes, peek);
            }
            if (yuva_total <= kMaxOut) {
                check_decode_target<qoypp::yuva420p>(bytes, peek);
            }
        }
    }
}

image random_small_image(rng& random, std::size_t index) {
    const std::uint32_t w = 1u + random.below(12u);
    const std::uint32_t h = 1u + random.below(12u);
    const std::uint8_t formats[3] = {qoypp::yuv420p, qoypp::yuva420p, qoypp::nv12};
    const std::uint8_t fmt = formats[random.below(3u)];
    const int pattern = static_cast<int>(random.below(4u));
    return make_image(w, h, fmt, pattern, random.next() ^ static_cast<std::uint32_t>(index));
}

void mutate_bytes(rng& random, std::vector<std::uint8_t>& bytes) {
    const int count = 1 + static_cast<int>(random.below(4u));
    for (int i = 0; i < count; ++i) {
        if (bytes.empty()) {
            bytes.push_back(random_byte(random));
            continue;
        }
        switch (random.below(6u)) {
            case 0: {
                const std::size_t pos = random.below(static_cast<std::uint32_t>(bytes.size()));
                bytes[pos] = random_byte(random);
                break;
            }
            case 1: {
                const std::size_t pos = random.below(static_cast<std::uint32_t>(bytes.size()));
                bytes[pos] = static_cast<std::uint8_t>(bytes[pos] ^ (1u << random.below(8u)));
                break;
            }
            case 2: {
                const std::size_t pos = random.below(static_cast<std::uint32_t>(bytes.size() + 1u));
                const std::size_t n = 1u + random.below(4u);
                for (std::size_t k = 0; k < n; ++k) {
                    bytes.insert(bytes.begin() + static_cast<std::ptrdiff_t>(pos), random_byte(random));
                }
                break;
            }
            case 3: {
                const std::size_t max_len = std::min<std::size_t>(bytes.size(), 4u);
                const std::size_t len = 1u + random.below(static_cast<std::uint32_t>(max_len));
                const std::size_t pos = random.below(static_cast<std::uint32_t>(bytes.size() - len + 1u));
                bytes.erase(bytes.begin() + static_cast<std::ptrdiff_t>(pos),
                            bytes.begin() + static_cast<std::ptrdiff_t>(pos + len));
                break;
            }
            case 4: {
                bytes.resize(random.below(static_cast<std::uint32_t>(bytes.size() + 1u)));
                break;
            }
            default: {
                const std::size_t pos = random.below(static_cast<std::uint32_t>(bytes.size()));
                bytes[pos] = static_cast<std::uint8_t>((random.next() & 1u) ? 0u : 1u);
                break;
            }
        }
    }
}

void expect_decode_error(const std::vector<std::uint8_t>& bytes, qoypp::error expected) {
    qoypp::desc d{9u, 9u, 9u, 9u};
    std::vector<std::uint8_t> y(64u, 0u), u(16u, 0u), v(16u, 0u);
    const qoypp::result r = qoypp::decode(bytes_of(bytes), d,
        {y.data(), y.size()}, {u.data(), u.size()}, {v.data(), v.size()});
    QOIPP_CHECK_EQ(ec(r.ec), ec(expected));
}

struct row_slice {
    std::size_t y_off, y_size, c_off, c_size, uv_off, uv_size;
};

row_slice slice_for(const image& im, std::uint32_t row, std::uint32_t k) {
    const std::size_t cw = chroma_width(im.width);
    const std::size_t y_start = std::min<std::size_t>(2u * row, im.height);
    const std::size_t y_end = std::min<std::size_t>(2u * (row + k), im.height);
    row_slice s;
    s.y_off = y_start * im.width;
    s.y_size = (y_end - y_start) * im.width;
    s.c_off = static_cast<std::size_t>(row) * cw;
    s.c_size = static_cast<std::size_t>(k) * cw;
    s.uv_off = 2u * s.c_off;
    s.uv_size = 2u * s.c_size;
    return s;
}

qoypp::error append_slice(qoypp::encoder<qoypp::buffer_sink>& e, const image& im,
                          const row_slice& s, int mode) {
    const std::ptrdiff_t yo = static_cast<std::ptrdiff_t>(s.y_off);
    const std::ptrdiff_t yl = static_cast<std::ptrdiff_t>(s.y_off + s.y_size);
    const std::ptrdiff_t co = static_cast<std::ptrdiff_t>(s.c_off);
    const std::ptrdiff_t cl = static_cast<std::ptrdiff_t>(s.c_off + s.c_size);
    const std::ptrdiff_t uo = static_cast<std::ptrdiff_t>(s.uv_off);
    const std::ptrdiff_t ul = static_cast<std::ptrdiff_t>(s.uv_off + s.uv_size);
    if (im.format == qoypp::yuv420p) {
        if (mode == 0) {
            return e.append(im.y.data() + s.y_off, s.y_size, im.u.data() + s.c_off, s.c_size,
                            im.v.data() + s.c_off, s.c_size);
        }
        if (mode == 1) {
            return e.append(im.y.begin() + yo, im.y.begin() + yl, im.u.begin() + co,
                            im.u.begin() + cl, im.v.begin() + co, im.v.begin() + cl);
        }
        const std::uint8_t* const pu = im.u.data() + s.c_off;
        return e.append(im.y.begin() + yo, im.y.begin() + yl, pu,
                        pu + static_cast<std::ptrdiff_t>(s.c_size),
                        im.v.begin() + co, im.v.begin() + cl);
    }
    if (im.format == qoypp::yuva420p) {
        if (mode == 0) {
            return e.append(im.y.data() + s.y_off, s.y_size, im.u.data() + s.c_off, s.c_size,
                            im.v.data() + s.c_off, s.c_size, im.a.data() + s.y_off, s.y_size);
        }
        if (mode == 1) {
            return e.append(im.y.begin() + yo, im.y.begin() + yl, im.u.begin() + co,
                            im.u.begin() + cl, im.v.begin() + co, im.v.begin() + cl,
                            im.a.begin() + yo, im.a.begin() + yl);
        }
        const std::uint8_t* const py = im.y.data() + s.y_off;
        const std::uint8_t* const pv = im.v.data() + s.c_off;
        return e.append(py, py + static_cast<std::ptrdiff_t>(s.y_size),
                        im.u.begin() + co, im.u.begin() + cl,
                        pv, pv + static_cast<std::ptrdiff_t>(s.c_size),
                        im.a.begin() + yo, im.a.begin() + yl);
    }
    if (mode == 0) {
        return e.append(im.y.data() + s.y_off, s.y_size, im.uv.data() + s.uv_off, s.uv_size);
    }
    if (mode == 1) {
        return e.append(im.y.begin() + yo, im.y.begin() + yl, im.uv.begin() + uo,
                        im.uv.begin() + ul);
    }
    const std::uint8_t* const puv = im.uv.data() + s.uv_off;
    return e.append(im.y.begin() + yo, im.y.begin() + yl, puv,
                    puv + static_cast<std::ptrdiff_t>(s.uv_size));
}

} // namespace

QOIPP_TEST(fuzz_random_raw_bytes) {
    const std::size_t iterations = env_size("QOIPP_FUZZ_ITERATIONS", 50u) * 2u;
    const std::uint64_t seed = env_seed("QOIPP_FUZZ_SEED", 0x9e3779b97f4a7c15ULL) ^ 0x5eedULL;
    std::cout << "INFO: qoypp fuzz_random_raw_bytes seed=0x" << std::hex << seed << std::dec
              << " iterations=" << iterations << "\n";
    rng random(seed);
    for (std::size_t i = 0; i < iterations; ++i) {
        std::vector<std::uint8_t> bytes;
        if ((random.next() & 3u) == 0u) {
            const std::uint32_t w = (random.next() % 5u == 0u) ? 0xFFFFFFFFu : (1u + random.below(64u));
            const std::uint32_t h = (random.next() % 5u == 0u) ? 1100000000u : (1u + random.below(64u));
            const std::uint8_t ch = static_cast<std::uint8_t>((random.next() & 3u) == 0u ? 2u :
                ((random.next() & 1u) ? 4u : 3u));
            const std::uint8_t cs = static_cast<std::uint8_t>(random.below(4u) == 0u ? 2u : (random.next() & 1u));
            bytes = header_bytes(w, h, ch, cs);
            const std::size_t tail = random.below(48u);
            for (std::size_t k = 0; k < tail; ++k) bytes.push_back(random_byte(random));
        } else {
            const std::size_t length = random.below(96u);
            for (std::size_t k = 0; k < length; ++k) bytes.push_back(random_byte(random));
        }
        qoipp_test::subtest("raw iter " + std::to_string(i), [&]() {
            check_decode_consistency(bytes);
        });
    }
}

QOIPP_TEST(fuzz_mutated_valid_streams) {
    const std::size_t iterations = env_size("QOIPP_FUZZ_ITERATIONS", 50u) * 2u;
    const std::uint64_t seed = env_seed("QOIPP_FUZZ_SEED", 0x9e3779b97f4a7c15ULL) ^ 0x123456789ULL;
    std::cout << "INFO: qoypp fuzz_mutated_valid_streams seed=0x" << std::hex << seed << std::dec
              << " iterations=" << iterations << "\n";
    rng random(seed);
    for (std::size_t i = 0; i < iterations; ++i) {
        const image im = random_small_image(random, i + 1000u);
        std::vector<std::uint8_t> mutated;
        QOIPP_CHECK_EQ(ec(encode_whole(im, mutated).ec), ec(qoypp::error::ok));
        mutate_bytes(random, mutated);
        qoipp_test::subtest("mutated iter " + std::to_string(i), [&]() {
            check_decode_consistency(mutated);
        });
    }
}

QOIPP_TEST(fuzz_structured_malformed_streams) {
    const image im3 = make_image(2u, 2u, qoypp::yuv420p, 1, 21u);
    const image im4 = make_image(2u, 2u, qoypp::yuva420p, 1, 22u);
    std::vector<std::uint8_t> base3, base4;
    QOIPP_CHECK_EQ(ec(encode_whole(im3, base3).ec), ec(qoypp::error::ok));
    QOIPP_CHECK_EQ(ec(encode_whole(im4, base4).ec), ec(qoypp::error::ok));
    check_decode_consistency(base3);
    check_decode_consistency(base4);

    // Prefix truncation at every byte boundary.
    for (std::size_t cut = 0; cut < base3.size(); ++cut) {
        const std::vector<std::uint8_t> s(base3.begin(),
            base3.begin() + static_cast<std::ptrdiff_t>(cut));
        check_decode_consistency(s);
    }
    for (std::size_t cut = 0; cut < base4.size(); ++cut) {
        const std::vector<std::uint8_t> s(base4.begin(),
            base4.begin() + static_cast<std::ptrdiff_t>(cut));
        check_decode_consistency(s);
    }

    // Single-byte mutations across header, chunks and end marker.
    const std::uint8_t values3[5] = {0x00u, 0xF8u, 0xFDu, 0xFEu, 0xFFu};
    for (std::size_t pos = 0; pos < base3.size(); ++pos) {
        for (int vi = 0; vi < 5; ++vi) {
            std::vector<std::uint8_t> s = base3;
            s[pos] = values3[vi];
            check_decode_consistency(s);
        }
    }
    const std::uint8_t values4[3] = {0x00u, 0xF8u, 0xFFu};
    for (std::size_t pos = 0; pos < base4.size(); ++pos) {
        for (int vi = 0; vi < 3; ++vi) {
            std::vector<std::uint8_t> s = base4;
            s[pos] = values4[vi];
            check_decode_consistency(s);
        }
    }

    // RUN counts that exceed the remaining block count.
    {
        std::vector<std::uint8_t> s = header_bytes(2u, 2u, 3u, 0u);
        s.push_back(0xFDu); s.push_back(0x00u); append_eof(s);
        expect_decode_error(s, qoypp::error::invalid_data);
        check_decode_consistency(s);
    }
    {
        std::vector<std::uint8_t> s = header_bytes(2u, 2u, 3u, 0u);
        s.push_back(0xFDu); s.push_back(0x7Fu); append_eof(s);
        expect_decode_error(s, qoypp::error::invalid_data);
        check_decode_consistency(s);
    }
    {
        std::vector<std::uint8_t> s = header_bytes(2u, 2u, 3u, 0u);
        s.push_back(0xFDu); s.push_back(0x80u); s.push_back(0x00u); append_eof(s);
        expect_decode_error(s, qoypp::error::invalid_data);
        check_decode_consistency(s);
    }
    {
        std::vector<std::uint8_t> s = header_bytes(4u, 2u, 3u, 0u);
        append_888(s, 1u, 2u, 3u, 4u, 10u, 20u);
        s.push_back(0xFDu); s.push_back(0x00u); append_eof(s);
        expect_decode_error(s, qoypp::error::invalid_data);
        check_decode_consistency(s);
    }

    // Alpha chunk position and truncation errors.
    {
        std::vector<std::uint8_t> s = header_bytes(2u, 2u, 3u, 0u);
        s.push_back(0xF8u); s.push_back(0x00u);
        append_888(s, 1u, 2u, 3u, 4u, 10u, 20u); append_eof(s);
        expect_decode_error(s, qoypp::error::invalid_data);
        check_decode_consistency(s);
    }
    {
        std::vector<std::uint8_t> s = header_bytes(4u, 2u, 3u, 0u);
        append_888(s, 1u, 2u, 3u, 4u, 10u, 20u);
        s.push_back(0xF8u); s.push_back(0x00u); append_eof(s);
        expect_decode_error(s, qoypp::error::invalid_data);
        check_decode_consistency(s);
    }
    {
        std::vector<std::uint8_t> s = header_bytes(2u, 2u, 4u, 0u);
        s.push_back(0xF8u); s.push_back(0x01u);
        s.push_back(0xF8u); s.push_back(0x02u);
        append_888(s, 1u, 2u, 3u, 4u, 10u, 20u); append_eof(s);
        expect_decode_error(s, qoypp::error::invalid_data);
        check_decode_consistency(s);
    }
    {
        std::vector<std::uint8_t> s = header_bytes(2u, 2u, 4u, 0u);
        s.push_back(0xF8u); s.push_back(0x01u); s.push_back(0xFFu);
        append_888(s, 1u, 2u, 3u, 4u, 10u, 20u); append_eof(s);
        expect_decode_error(s, qoypp::error::invalid_data);
        check_decode_consistency(s);
    }
    {
        std::vector<std::uint8_t> s = header_bytes(2u, 2u, 4u, 0u);
        s.push_back(0xF8u); s.push_back(0x01u);
        expect_decode_error(s, qoypp::error::truncated);
        check_decode_consistency(s);
    }
    {
        std::vector<std::uint8_t> s = header_bytes(2u, 2u, 4u, 0u);
        s.push_back(0xF8u);
        expect_decode_error(s, qoypp::error::truncated);
        check_decode_consistency(s);
    }
    {
        std::vector<std::uint8_t> s = header_bytes(2u, 2u, 4u, 0u);
        s.push_back(0xF8u); s.push_back(0x01u);
        append_888(s, 1u, 2u, 3u, 4u, 10u, 20u);
        s.push_back(0xF8u); s.push_back(0x02u); append_eof(s);
        expect_decode_error(s, qoypp::error::invalid_data);
        check_decode_consistency(s);
    }

    // Header mutations.
    {
        std::vector<std::uint8_t> s = base3; s[0] = 'x';
        expect_decode_error(s, qoypp::error::invalid_header);
        check_decode_consistency(s);
    }
    {
        std::vector<std::uint8_t> s = base3; s[12] = 2u;
        expect_decode_error(s, qoypp::error::invalid_header);
        check_decode_consistency(s);
    }
    {
        std::vector<std::uint8_t> s = base3; s[13] = 2u;
        expect_decode_error(s, qoypp::error::invalid_header);
        check_decode_consistency(s);
    }
    {
        std::vector<std::uint8_t> s = base3;
        s[4] = s[5] = s[6] = s[7] = 0u;
        expect_decode_error(s, qoypp::error::invalid_header);
        check_decode_consistency(s);
    }
    {
        std::vector<std::uint8_t> s = base3;
        s[8] = s[9] = s[10] = s[11] = 0u;
        expect_decode_error(s, qoypp::error::invalid_header);
        check_decode_consistency(s);
    }
    {
        const std::vector<std::uint8_t> s = header_bytes(2u, 2u, 3u, 0u);
        expect_decode_error(s, qoypp::error::truncated);
        check_decode_consistency(s);
    }

    // End marker corruption, truncation and trailing data.
    {
        for (std::size_t pos = 0; pos < 8u; pos += 3u) {
            std::vector<std::uint8_t> s = base3;
            s[s.size() - 8u + pos] = (pos == 0u) ? 0x00u : 0xFEu;
            expect_decode_error(s, qoypp::error::invalid_data);
            check_decode_consistency(s);
        }
        const std::size_t prefixes[3] = {0u, 3u, 7u};
        for (int i = 0; i < 3; ++i) {
            std::vector<std::uint8_t> s = base3;
            s.resize(s.size() - 8u + prefixes[i]);
            expect_decode_error(s, qoypp::error::truncated);
            check_decode_consistency(s);
        }
        std::vector<std::uint8_t> trailing = base3; trailing.push_back(0x00u);
        expect_decode_error(trailing, qoypp::error::invalid_data);
        check_decode_consistency(trailing);
        trailing = base3; trailing.push_back(0xFFu);
        expect_decode_error(trailing, qoypp::error::invalid_data);
        check_decode_consistency(trailing);
    }
}

QOIPP_TEST(fuzz_streaming_encoder_and_sink_limits) {
    const std::size_t iterations = env_size("QOIPP_FUZZ_SPLIT_ITERATIONS",
                                            env_size("QOIPP_FUZZ_ITERATIONS", 50u));
    const std::uint64_t seed = env_seed("QOIPP_FUZZ_SEED", 0x9e3779b97f4a7c15ULL) ^ 0xabcdefULL;
    std::cout << "INFO: qoypp fuzz_streaming_encoder_and_sink_limits seed=0x" << std::hex << seed
              << std::dec << " iterations=" << iterations << "\n";
    rng random(seed);
    for (std::size_t i = 0; i < iterations; ++i) {
        const image im = random_small_image(random, i + 2000u);
        std::vector<std::uint8_t> expected;
        const qoypp::result er = encode_whole(im, expected);
        QOIPP_CHECK_EQ(ec(er.ec), ec(qoypp::error::ok));
        QOIPP_CHECK_EQ(er.size, expected.size());
        const std::uint32_t ch = static_cast<std::uint32_t>(chroma_height(im.height));
        std::vector<std::uint32_t> plan;
        std::uint32_t row = 0;
        while (row < ch) {
            const std::uint32_t rem = ch - row;
            const std::uint32_t k = 1u + random.below(rem);
            plan.push_back(k);
            row += k;
        }
        std::size_t cap;
        switch (static_cast<int>(i % 5u)) {
            case 0: cap = expected.size(); break;
            case 1: cap = expected.size() + random.below(8u); break;
            case 2: cap = expected.empty() ? 0u : random.below(static_cast<std::uint32_t>(expected.size())); break;
            case 3: cap = 0u; break;
            default: cap = random.below(64u); break;
        }
        std::vector<std::uint8_t> out(cap, 0xCCu);
        qoypp::encoder<qoypp::buffer_sink> e = qoypp::encode_begin(im.desc(),
            qoypp::buffer_sink{qoypp::byte_buffer{out.empty() ? nullptr : out.data(), out.size()}});
        row = 0;
        for (std::size_t pi = 0; pi < plan.size(); ++pi) {
            const std::uint32_t k = plan[pi];
            const row_slice s = slice_for(im, row, k);
            const qoypp::error ae = append_slice(e, im, s, static_cast<int>((i + pi) % 3u));
            if (ae != qoypp::error::ok) break;
            row += k;
        }
        const qoypp::result res = e.end();
        if (cap >= expected.size()) {
            QOIPP_CHECK_EQ(ec(res.ec), ec(qoypp::error::ok));
            QOIPP_CHECK_EQ(res.size, expected.size());
            QOIPP_CHECK(std::equal(expected.begin(), expected.end(), out.begin()));
        } else {
            QOIPP_CHECK_EQ(ec(res.ec), ec(qoypp::error::sink_error));
            QOIPP_CHECK_LE(res.size, static_cast<std::uint64_t>(cap));
            QOIPP_CHECK(std::equal(expected.begin(),
                expected.begin() + static_cast<std::ptrdiff_t>(res.size), out.begin()));
            for (std::size_t p = static_cast<std::size_t>(res.size); p < cap; ++p) {
                QOIPP_CHECK_EQ(out[p], 0xCCu);
            }
        }
    }
}
