#include "test_data.hpp"
#include "qoi_reference.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

using namespace qoipp_test;

namespace {

const std::uint64_t kMaxU64 = std::numeric_limits<std::uint64_t>::max();

std::vector<std::uint8_t> header_only(std::uint32_t width, std::uint32_t height,
                                      std::uint8_t channels, std::uint8_t colorspace) {
    return make_header(width, height, channels, colorspace);
}

bool is_prefix(const std::vector<std::uint8_t>& prefix, const std::vector<std::uint8_t>& full) {
    return prefix.size() <= full.size() &&
           std::equal(prefix.begin(), prefix.end(), full.begin());
}

} // namespace

QOIPP_TEST(encode_bound_contract) {
    subtest("valid bounds", [&]() {
        struct case_t {
            std::uint32_t w;
            std::uint32_t h;
            std::uint8_t ch;
            std::uint8_t cs;
            std::uint64_t expected;
        };
        const case_t cases[] = {
            {1, 1, 3, 0, 26},
            {1, 1, 4, 1, 27},
            {2, 3, 4, 0, 52},
            {100, 100, 3, 0, 40022},
            {13, 9, 4, 1, 607},
        };
        for (std::size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
            const qoipp::result r = qoipp::encode_bound(make_desc(cases[i].w, cases[i].h, cases[i].ch, cases[i].cs));
            QOIPP_CHECK_EC(r.ec, qoipp::error::ok);
            QOIPP_CHECK_EQ(r.size, cases[i].expected);
        }
    });

    subtest("invalid descriptors", [&]() {
        const qoipp::desc cases[] = {
            make_desc(0, 1, 3, 0), make_desc(1, 0, 3, 0),
            make_desc(1, 1, 0, 0), make_desc(1, 1, 1, 0), make_desc(1, 1, 2, 0),
            make_desc(1, 1, 5, 0), make_desc(1, 1, 255, 0),
            make_desc(1, 1, 3, 2), make_desc(1, 1, 3, 255),
            make_desc(0, 0, 0, 0),
        };
        for (std::size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
            const qoipp::result r = qoipp::encode_bound(cases[i]);
            QOIPP_CHECK_EC(r.ec, qoipp::error::invalid_argument);
            QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(0));
        }
    });

    subtest("size overflow", [&]() {
        const std::uint32_t max32 = 0xFFFFFFFFu;
        const qoipp::result max_both = qoipp::encode_bound(make_desc(max32, max32, 4, 0));
        QOIPP_CHECK_EC(max_both.ec, qoipp::error::size_overflow);
        QOIPP_CHECK_EQ(max_both.size, static_cast<std::uint64_t>(0));
        const qoipp::result max_rgb = qoipp::encode_bound(make_desc(max32, max32, 3, 0));
        QOIPP_CHECK_EC(max_rgb.ec, qoipp::error::size_overflow);

        // 3-channel case: width * height * 3 fits in uint64_t, but 22 + width * height * 4 overflows.
        const std::uint32_t width = max32;
        const std::uint32_t height = 1100000000u;
        const std::uint64_t pixels = static_cast<std::uint64_t>(width) * static_cast<std::uint64_t>(height);
        QOIPP_CHECK_LE(pixels * 3ull, kMaxU64);
        QOIPP_CHECK_GT(pixels, (kMaxU64 - 22ull) / 4ull);
        QOIPP_CHECK_LE(pixels, (kMaxU64 - 22ull) / 3ull);
        const qoipp::result r = qoipp::encode_bound(make_desc(width, height, 3, 0));
        QOIPP_CHECK_EC(r.ec, qoipp::error::size_overflow);
        QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(0));
        // Invalid descriptors win over overflow.
        QOIPP_CHECK_EC(qoipp::encode_bound(make_desc(width, height, 2, 0)).ec, qoipp::error::invalid_argument);
        QOIPP_CHECK_EC(qoipp::encode_bound(make_desc(width, height, 3, 2)).ec, qoipp::error::invalid_argument);
    });
}

QOIPP_TEST(encode_priority_and_errors) {
    const image img = make_image(2, 2, 3, 0, pattern::solid, 101, "2x2 solid rgb");
    const qoipp::desc d = to_desc(img);
    const std::vector<std::uint8_t> expected = encode_ok(img);
    QOIPP_CHECK_EQ(expected.size(), static_cast<std::size_t>(27));
    const std::uint64_t bound = 22ull + 4ull * 4ull;
    QOIPP_CHECK_EQ(bound, static_cast<std::uint64_t>(38));

    subtest("capacity boundary and priority", [&]() {
        std::vector<std::uint8_t> out(static_cast<std::size_t>(bound - 1), 0xEE);
        qoipp::result r = qoipp::encode(d, view(img.pixels), mutable_buffer(out));
        QOIPP_CHECK_EC(r.ec, qoipp::error::buffer_too_small);
        QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(0));

        // Capacity is checked before pixel length.
        std::vector<std::uint8_t> short_pixels(img.pixels.begin(), img.pixels.begin() + 11);
        r = qoipp::encode(d, view(short_pixels), mutable_buffer(out));
        QOIPP_CHECK_EC(r.ec, qoipp::error::buffer_too_small);
        QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(0));

        r = qoipp::encode(d, view(short_pixels), {nullptr, 0});
        QOIPP_CHECK_EC(r.ec, qoipp::error::buffer_too_small);
        QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(0));

        std::vector<std::uint8_t> exact(static_cast<std::size_t>(bound), 0xEE);
        r = qoipp::encode(d, view(short_pixels), mutable_buffer(exact));
        QOIPP_CHECK_EC(r.ec, qoipp::error::wrong_size);
        QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(0));
        std::vector<std::uint8_t> long_pixels = img.pixels;
        long_pixels.push_back(0xAA);
        r = qoipp::encode(d, view(long_pixels), mutable_buffer(exact));
        QOIPP_CHECK_EC(r.ec, qoipp::error::wrong_size);
        QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(0));

        std::vector<std::uint8_t> out_small(static_cast<std::size_t>(expected.size()), 0xEE);
        r = qoipp::encode(d, view(img.pixels), mutable_buffer(out_small));
        QOIPP_CHECK_EC(r.ec, qoipp::error::buffer_too_small);
        QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(0));

        std::vector<std::uint8_t> out_exact(static_cast<std::size_t>(bound), 0xEE);
        r = qoipp::encode(d, view(img.pixels), mutable_buffer(out_exact));
        QOIPP_CHECK_EC(r.ec, qoipp::error::ok);
        QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(expected.size()));
        out_exact.resize(static_cast<std::size_t>(r.size));
        QOIPP_CHECK_MSG(out_exact == expected, first_difference(expected, out_exact));
    });

    subtest("null and empty views", [&]() {
        std::vector<std::uint8_t> out(static_cast<std::size_t>(bound), 0xEE);
        qoipp::result r = qoipp::encode(d, {nullptr, 0}, mutable_buffer(out));
        QOIPP_CHECK_EC(r.ec, qoipp::error::wrong_size);
        QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(0));

        r = qoipp::encode(d, {nullptr, 12}, mutable_buffer(out));
        QOIPP_CHECK_EC(r.ec, qoipp::error::invalid_argument);
        QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(0));

        r = qoipp::encode(d, view(img.pixels), {nullptr, 38});
        QOIPP_CHECK_EC(r.ec, qoipp::error::invalid_argument);

        r = qoipp::encode(d, {nullptr, 0}, {nullptr, 0});
        QOIPP_CHECK_EC(r.ec, qoipp::error::buffer_too_small);
        QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(0));

        r = qoipp::encode(d, view(img.pixels), {nullptr, 0});
        QOIPP_CHECK_EC(r.ec, qoipp::error::buffer_too_small);
        QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(0));
    });

    subtest("invalid descriptor wins", [&]() {
        std::vector<std::uint8_t> out(static_cast<std::size_t>(bound), 0);
        qoipp::desc bad = d;
        bad.width = 0;
        qoipp::result r = qoipp::encode(bad, view(img.pixels), {nullptr, 0});
        QOIPP_CHECK_EC(r.ec, qoipp::error::invalid_argument);
        bad = d;
        bad.channels = 2;
        r = qoipp::encode(bad, {nullptr, 5}, mutable_buffer(out));
        QOIPP_CHECK_EC(r.ec, qoipp::error::invalid_argument);
        bad = d;
        bad.colorspace = 2;
        r = qoipp::encode(bad, view(img.pixels), mutable_buffer(out));
        QOIPP_CHECK_EC(r.ec, qoipp::error::invalid_argument);
    });

    subtest("overflow wins over capacity but not over parameters", [&]() {
        const qoipp::desc big = make_desc(0xFFFFFFFFu, 1100000000u, 3, 0);
        const std::vector<std::uint8_t> pixels(3, 0);
        qoipp::result r = qoipp::encode(big, view(pixels), {nullptr, 0});
        QOIPP_CHECK_EC(r.ec, qoipp::error::size_overflow);
        QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(0));
        std::uint8_t out_bytes[16] = {};
        r = qoipp::encode(big, view(pixels), {out_bytes, 0});
        QOIPP_CHECK_EC(r.ec, qoipp::error::size_overflow);
        r = qoipp::encode(big, {nullptr, 3}, {out_bytes, 16});
        QOIPP_CHECK_EC(r.ec, qoipp::error::invalid_argument);
        r = qoipp::encode(big, view(pixels), {nullptr, 16});
        QOIPP_CHECK_EC(r.ec, qoipp::error::invalid_argument);
        r = qoipp::encode(big, view(pixels), {out_bytes, 16});
        QOIPP_CHECK_EC(r.ec, qoipp::error::size_overflow);
    });

    subtest("colorspace header bytes", [&]() {
        QOIPP_CHECK_EQ(static_cast<std::uint8_t>(qoipp::srgb), static_cast<std::uint8_t>(0));
        QOIPP_CHECK_EQ(static_cast<std::uint8_t>(qoipp::linear), static_cast<std::uint8_t>(1));
        for (std::uint8_t cs = 0; cs <= 1; ++cs) {
            const image small = make_image(1, 1, 3, cs, pattern::solid, 5, "tiny");
            const std::vector<std::uint8_t> enc = encode_ok(small);
            QOIPP_CHECK_EQ(enc.size(), static_cast<std::size_t>(26));
            QOIPP_CHECK_EQ(enc[13], cs);
            const std::vector<std::uint8_t> dec = decode_ok(enc, 0);
            QOIPP_CHECK(dec == small.pixels);
        }
    });

    subtest("channel-length mismatch", [&]() {
        const image img4 = make_image(2, 2, 4, 0, pattern::solid, 9, "2x2 solid rgba");
        const std::vector<std::uint8_t> enc = encode_ok(img4);
        std::vector<std::uint8_t> out(512, 0);
        qoipp::result r = qoipp::encode(to_desc(img4), view(img.pixels), mutable_buffer(out));
        QOIPP_CHECK_EC(r.ec, qoipp::error::wrong_size);
        std::vector<std::uint8_t> too_many = img4.pixels;
        too_many.push_back(0);
        r = qoipp::encode(to_desc(img4), view(too_many), mutable_buffer(out));
        QOIPP_CHECK_EC(r.ec, qoipp::error::wrong_size);
        QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(0));
        QOIPP_CHECK(!enc.empty());
    });
}

QOIPP_TEST(encode_begin_errors_and_sink_contract) {
    const image img = make_image(2, 1, 4, 0, pattern::gradient, 77, "2x1 gradient rgba");

    subtest("invalid descriptor fails before touching sink", [&]() {
        const qoipp::desc bad = make_desc(0, 1, 3, 0);
        sink_state st;
        st.bytes.reserve(64);
        qoipp::encoder<capture_sink> enc = qoipp::encode_begin(bad, capture_sink(&st));
        QOIPP_CHECK_EC(enc.status(), qoipp::error::invalid_argument);
        QOIPP_CHECK_EQ(st.calls, static_cast<std::size_t>(0));
        QOIPP_CHECK(st.bytes.empty());
        const std::uint8_t bytes[3] = {1, 2, 3};
        QOIPP_CHECK_EC(enc.append(bytes, 3), qoipp::error::invalid_argument);
        QOIPP_CHECK_EC(enc.append(nullptr, 0), qoipp::error::invalid_argument);
        QOIPP_CHECK_EC(enc.end().ec, qoipp::error::invalid_argument);
        QOIPP_CHECK_EQ(enc.end().size, static_cast<std::uint64_t>(0));
        QOIPP_CHECK_EQ(st.calls, static_cast<std::size_t>(0));
    });

    subtest("overflow descriptor fails before touching sink", [&]() {
        const qoipp::desc big = make_desc(0xFFFFFFFFu, 1100000000u, 3, 0);
        sink_state st;
        st.bytes.reserve(64);
        qoipp::encoder<capture_sink> enc = qoipp::encode_begin(big, capture_sink(&st));
        QOIPP_CHECK_EC(enc.status(), qoipp::error::size_overflow);
        QOIPP_CHECK_EQ(st.calls, static_cast<std::size_t>(0));
        QOIPP_CHECK_EC(enc.append(nullptr, 0), qoipp::error::size_overflow);
        const qoipp::result r = enc.end();
        QOIPP_CHECK_EC(r.ec, qoipp::error::size_overflow);
        QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(0));
        QOIPP_CHECK_EQ(st.calls, static_cast<std::size_t>(0));
    });

    subtest("header sink failure", [&]() {
        sink_state st;
        st.bytes.reserve(64);
        st.fail_on_call = 1;
        qoipp::encoder<capture_sink> enc = qoipp::encode_begin(to_desc(img), capture_sink(&st));
        QOIPP_CHECK_EC(enc.status(), qoipp::error::sink_error);
        QOIPP_CHECK_EQ(st.calls, static_cast<std::size_t>(1));
        QOIPP_CHECK_EQ(st.zero_length_calls, static_cast<std::size_t>(0));
        QOIPP_CHECK(st.bytes.empty());
        QOIPP_CHECK_EC(enc.append(img.pixels.data(), img.pixels.size()), qoipp::error::sink_error);
        QOIPP_CHECK_EQ(st.calls, static_cast<std::size_t>(1));
        const qoipp::result r = enc.end();
        QOIPP_CHECK_EC(r.ec, qoipp::error::sink_error);
        QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(0));
        QOIPP_CHECK_EQ(enc.end().size, static_cast<std::uint64_t>(0));
        QOIPP_CHECK_EQ(st.calls, static_cast<std::size_t>(1));
    });

    subtest("begin writes header", [&]() {
        const image one = make_image(1, 1, 3, 1, pattern::solid, 12, "1x1");
        sink_state st;
        st.bytes.reserve(128);
        qoipp::encoder<capture_sink> enc = qoipp::encode_begin(to_desc(one), capture_sink(&st));
        QOIPP_CHECK_EC(enc.status(), qoipp::error::ok);
        const std::vector<std::uint8_t> h = make_header(1, 1, 3, 1);
        QOIPP_CHECK_EQ(st.bytes.size(), static_cast<std::size_t>(14));
        QOIPP_CHECK(st.bytes == h);
        QOIPP_CHECK_GE(st.calls, static_cast<std::size_t>(1));
        QOIPP_CHECK_EQ(st.zero_length_calls, static_cast<std::size_t>(0));
        QOIPP_CHECK_EC(enc.append(nullptr, 0), qoipp::error::ok);
        QOIPP_CHECK_EQ(st.bytes.size(), static_cast<std::size_t>(14));
        const qoipp::result end_r = enc.end();
        QOIPP_CHECK_EC(end_r.ec, qoipp::error::wrong_size);
        QOIPP_CHECK_EQ(end_r.size, static_cast<std::uint64_t>(14));
        QOIPP_CHECK_EQ(st.bytes.size(), static_cast<std::size_t>(14));
    });

    subtest("end with incomplete input writes no trailer", [&]() {
        sink_state st;
        st.bytes.reserve(128);
        qoipp::encoder<capture_sink> enc = qoipp::encode_begin(to_desc(img),
                                                               capture_sink(&st));
        QOIPP_CHECK_EC(enc.status(), qoipp::error::ok);
        QOIPP_CHECK_EC(enc.append(img.pixels.data(), 4), qoipp::error::ok);
        QOIPP_CHECK_EC(enc.append(img.pixels.data() + 4, 3), qoipp::error::ok);
        const std::size_t calls_before = st.calls;
        const std::size_t bytes_before = st.bytes.size();
        const qoipp::result r = enc.end();
        QOIPP_CHECK_EC(r.ec, qoipp::error::wrong_size);
        QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(bytes_before));
        QOIPP_CHECK_EQ(st.bytes.size(), bytes_before);
        QOIPP_CHECK_EQ(st.calls, calls_before);
        QOIPP_CHECK_EC(enc.status(), qoipp::error::wrong_size);
        const qoipp::result r2 = enc.end();
        QOIPP_CHECK_EC(r2.ec, qoipp::error::wrong_size);
        QOIPP_CHECK_EQ(r2.size, r.size);
        QOIPP_CHECK_EQ(st.calls, calls_before);
    });

    subtest("overlong pointer slice rejected before any write", [&]() {
        // Two non-run pixels plus one extra byte.
        std::vector<std::uint8_t> pixels(8);
        for (std::size_t i = 0; i < pixels.size(); ++i) pixels[i] = static_cast<std::uint8_t>(i + 1);
        pixels.push_back(0xAA);
        sink_state st;
        st.bytes.reserve(128);
        const qoipp::desc d = make_desc(2, 1, 4, 0);
        qoipp::encoder<capture_sink> enc = qoipp::encode_begin(d, capture_sink(&st));
        QOIPP_CHECK_EC(enc.status(), qoipp::error::ok);
        const std::size_t calls_before = st.calls;
        const std::size_t bytes_before = st.bytes.size();
        QOIPP_CHECK_EC(enc.append(pixels.data(), pixels.size()), qoipp::error::wrong_size);
        QOIPP_CHECK_EQ(st.calls, calls_before);
        QOIPP_CHECK_EQ(st.bytes.size(), bytes_before);
        QOIPP_CHECK_EC(enc.status(), qoipp::error::wrong_size);
        const qoipp::result r = enc.end();
        QOIPP_CHECK_EC(r.ec, qoipp::error::wrong_size);
        QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(bytes_before));
    });

    subtest("overlong slice after valid append writes nothing for the slice", [&]() {
        std::vector<std::uint8_t> pixels(8);
        for (std::size_t i = 0; i < pixels.size(); ++i) pixels[i] = static_cast<std::uint8_t>(i + 1);
        sink_state st;
        st.bytes.reserve(128);
        const qoipp::desc d = make_desc(2, 1, 4, 0);
        qoipp::encoder<capture_sink> enc = qoipp::encode_begin(d, capture_sink(&st));
        QOIPP_CHECK_EC(enc.append(pixels.data(), 4), qoipp::error::ok);
        const std::size_t calls_before = st.calls;
        const std::size_t bytes_before = st.bytes.size();
        std::uint8_t extra[5];
        extra[0] = pixels[4];
        extra[1] = pixels[5];
        extra[2] = pixels[6];
        extra[3] = pixels[7];
        extra[4] = 0xAA;
        QOIPP_CHECK_EC(enc.append(extra, 5), qoipp::error::wrong_size);
        QOIPP_CHECK_EQ(st.calls, calls_before);
        QOIPP_CHECK_EQ(st.bytes.size(), bytes_before);
        QOIPP_CHECK_EC(enc.status(), qoipp::error::wrong_size);
        const qoipp::result r = enc.end();
        QOIPP_CHECK_EC(r.ec, qoipp::error::wrong_size);
        QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(bytes_before));
    });

    subtest("overlong vector-iterator slice rejected before any write", [&]() {
        std::vector<std::uint8_t> pixels(8);
        for (std::size_t i = 0; i < pixels.size(); ++i) pixels[i] = static_cast<std::uint8_t>(i + 1);
        sink_state st;
        st.bytes.reserve(128);
        const qoipp::desc d = make_desc(2, 1, 4, 0);
        qoipp::encoder<capture_sink> enc = qoipp::encode_begin(d, capture_sink(&st));
        QOIPP_CHECK_EC(enc.append(pixels.begin(), pixels.end()), qoipp::error::ok);
        std::vector<std::uint8_t> extra(2, 0xAA);
        const std::size_t calls_before = st.calls;
        const std::size_t bytes_before = st.bytes.size();
        QOIPP_CHECK_EC(enc.append(extra.begin(), extra.end()), qoipp::error::wrong_size);
        QOIPP_CHECK_EQ(st.calls, calls_before);
        QOIPP_CHECK_EQ(st.bytes.size(), bytes_before);

        sink_state st2;
        st2.bytes.reserve(128);
        qoipp::encoder<capture_sink> enc2 = qoipp::encode_begin(d, capture_sink(&st2));
        std::vector<std::uint8_t> too_long = pixels;
        too_long.push_back(0xAA);
        const std::size_t calls2 = st2.calls;
        const std::size_t bytes2 = st2.bytes.size();
        QOIPP_CHECK_EC(enc2.append(too_long.begin(), too_long.end()), qoipp::error::wrong_size);
        QOIPP_CHECK_EQ(st2.calls, calls2);
        QOIPP_CHECK_EQ(st2.bytes.size(), bytes2);
    });

    subtest("successful end writes pending run and marker", [&]() {
        const image runs = make_image(1, 2, 4, 0, pattern::solid, 0, "1x2 solid");
        const std::vector<std::uint8_t> expected = encode_ok(runs);
        sink_state st;
        st.bytes.reserve(256);
        qoipp::encoder<capture_sink> enc = qoipp::encode_begin(to_desc(runs), capture_sink(&st));
        QOIPP_CHECK_EC(enc.append(runs.pixels.data(), runs.pixels.size()), qoipp::error::ok);
        QOIPP_CHECK_EC(enc.status(), qoipp::error::ok);
        const qoipp::result r = enc.end();
        QOIPP_CHECK_EC(r.ec, qoipp::error::ok);
        QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(expected.size()));
        QOIPP_CHECK_EQ(st.bytes.size(), expected.size());
        QOIPP_CHECK_MSG(st.bytes == expected, first_difference(expected, st.bytes));
        QOIPP_CHECK_EQ(st.zero_length_calls, static_cast<std::size_t>(0));
        QOIPP_CHECK_EC(enc.status(), qoipp::error::ok);
        const std::size_t calls_after = st.calls;
        const qoipp::result r2 = enc.end();
        QOIPP_CHECK_EC(r2.ec, qoipp::error::ok);
        QOIPP_CHECK_EQ(r2.size, r.size);
        QOIPP_CHECK_EQ(st.calls, calls_after);
        QOIPP_CHECK_EQ(st.bytes.size(), expected.size());
        QOIPP_CHECK_EC(enc.append(nullptr, 0), qoipp::error::invalid_state);
        QOIPP_CHECK_EC(enc.append(runs.pixels.data(), 1), qoipp::error::invalid_state);
        QOIPP_CHECK_EQ(st.calls, calls_after);
    });

    subtest("mid-stream sink failure", [&]() {
        const image two = make_image(2, 1, 4, 0, pattern::gradient, 5, "2x1");
        const std::vector<std::uint8_t> expected = encode_ok(two);
        sink_state st;
        st.bytes.reserve(256);
        const std::size_t header_size = 14;
        st.fail_over_bytes = header_size + 4;
        qoipp::encoder<capture_sink> enc = qoipp::encode_begin(to_desc(two),
                                                               capture_sink(&st));
        QOIPP_CHECK_EC(enc.status(), qoipp::error::ok);
        const qoipp::error append_ec = enc.append(two.pixels.data(), two.pixels.size());
        qoipp::result r;
        if (append_ec == qoipp::error::ok) {
            r = enc.end();
        } else {
            QOIPP_CHECK_EC(append_ec, qoipp::error::sink_error);
            r = enc.end();
        }
        QOIPP_CHECK_EC(r.ec, qoipp::error::sink_error);
        QOIPP_CHECK_EC(enc.status(), qoipp::error::sink_error);
        QOIPP_CHECK_EQ(static_cast<std::uint64_t>(st.bytes.size()), r.size);
        QOIPP_CHECK_EQ(st.zero_length_calls, static_cast<std::size_t>(0));
        QOIPP_CHECK_LE(st.bytes.size(), expected.size());
        QOIPP_CHECK(std::equal(st.bytes.begin(), st.bytes.end(), expected.begin()));
        const std::size_t calls_after = st.calls;
        const std::size_t bytes_after = st.bytes.size();
        QOIPP_CHECK_EC(enc.append(two.pixels.data(), two.pixels.size()), qoipp::error::sink_error);
        QOIPP_CHECK_EC(enc.append(nullptr, 0), qoipp::error::sink_error);
        const qoipp::result r2 = enc.end();
        QOIPP_CHECK_EC(r2.ec, qoipp::error::sink_error);
        QOIPP_CHECK_EQ(r2.size, r.size);
        QOIPP_CHECK_EQ(st.calls, calls_after);
        QOIPP_CHECK_EQ(st.bytes.size(), bytes_after);
    });

    subtest("buffer_sink exact and insufficient capacities", [&]() {
        const image compact = make_image(4, 4, 3, 0, pattern::solid, 3, "4x4 solid");
        const std::vector<std::uint8_t> expected = encode_ok(compact);
        QOIPP_CHECK_EQ(expected.size(), static_cast<std::size_t>(27));

        {
            std::vector<std::uint8_t> buf(expected.size());
            qoipp::buffer_sink sink{mutable_buffer(buf)};
            qoipp::encoder<qoipp::buffer_sink> enc = qoipp::encode_begin(to_desc(compact), sink);
            QOIPP_CHECK_EC(enc.append(compact.pixels.data(), compact.pixels.size()), qoipp::error::ok);
            const qoipp::result r = enc.end();
            QOIPP_CHECK_EC(r.ec, qoipp::error::ok);
            QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(expected.size()));
            QOIPP_CHECK_MSG(buf == expected, first_difference(expected, buf));
        }
        {
            std::vector<std::uint8_t> buf(26, 0xEE);
            qoipp::buffer_sink sink{mutable_buffer(buf)};
            qoipp::encoder<qoipp::buffer_sink> enc = qoipp::encode_begin(to_desc(compact), sink);
            const qoipp::error append_ec = enc.append(compact.pixels.data(), compact.pixels.size());
            qoipp::result r;
            if (append_ec == qoipp::error::ok) {
                r = enc.end();
            } else {
                QOIPP_CHECK_EC(append_ec, qoipp::error::sink_error);
                r = enc.end();
            }
            QOIPP_CHECK_EC(r.ec, qoipp::error::sink_error);
            QOIPP_CHECK_LE(r.size, static_cast<std::uint64_t>(buf.size()));
            QOIPP_CHECK(std::equal(buf.begin(), buf.begin() + static_cast<std::ptrdiff_t>(r.size), expected.begin()));
            QOIPP_CHECK_EC(enc.status(), qoipp::error::sink_error);
            QOIPP_CHECK_EC(enc.append(nullptr, 0), qoipp::error::sink_error);
        }
        {
            std::uint8_t tiny[13] = {};
            qoipp::buffer_sink sink{{tiny, sizeof(tiny)}};
            qoipp::encoder<qoipp::buffer_sink> enc = qoipp::encode_begin(to_desc(compact), sink);
            const qoipp::error ec = enc.append(compact.pixels.data(), compact.pixels.size());
            qoipp::result r = enc.end();
            if (ec != qoipp::error::ok) {
                QOIPP_CHECK_EC(ec, qoipp::error::sink_error);
            }
            QOIPP_CHECK_EC(r.ec, qoipp::error::sink_error);
            QOIPP_CHECK_LE(r.size, static_cast<std::uint64_t>(sizeof(tiny)));
            QOIPP_CHECK_EC(enc.status(), qoipp::error::sink_error);
        }
        {
            qoipp::buffer_sink sink{{nullptr, 0}};
            qoipp::encoder<qoipp::buffer_sink> enc = qoipp::encode_begin(to_desc(compact), sink);
            QOIPP_CHECK_EC(enc.status(), qoipp::error::sink_error);
            const qoipp::result r = enc.end();
            QOIPP_CHECK_EC(r.ec, qoipp::error::sink_error);
            QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(0));
        }
    });
}

QOIPP_TEST(decode_priority_and_errors) {
    const image img = make_image(1, 2, 3, 0, pattern::gradient, 21, "1x2 gradient rgb");
    const std::vector<std::uint8_t> encoded = encode_ok(img);
    const qoipp::result sz0 = qoipp::decode_size(view(encoded), 0);
    QOIPP_CHECK_EC(sz0.ec, qoipp::error::ok);
    QOIPP_CHECK_EQ(sz0.size, static_cast<std::uint64_t>(6));

    subtest("invalid channels precede header checks", [&]() {
        const unsigned bad_channels[] = {1u, 2u, 5u, 100u, 255u};
        for (std::size_t i = 0; i < sizeof(bad_channels) / sizeof(bad_channels[0]); ++i) {
            const unsigned ch = bad_channels[i];
            subtest(std::string("channels=") + std::to_string(ch), [&]() {
                std::vector<std::uint8_t> out(64, 0xEE);
                qoipp::desc d = make_desc(9, 9, 9, 9);
                qoipp::result r = qoipp::decode(view(encoded), d, mutable_buffer(out), ch);
                QOIPP_CHECK_EC(r.ec, qoipp::error::invalid_argument);
                QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(0));
                r = qoipp::decode({nullptr, 0}, d, mutable_buffer(out), ch);
                QOIPP_CHECK_EC(r.ec, qoipp::error::invalid_argument);
                r = qoipp::decode({nullptr, 5}, d, mutable_buffer(out), ch);
                QOIPP_CHECK_EC(r.ec, qoipp::error::invalid_argument);
                r = qoipp::decode(view(encoded), d, {nullptr, 100}, ch);
                QOIPP_CHECK_EC(r.ec, qoipp::error::invalid_argument);
                QOIPP_CHECK_EC(qoipp::decode_size(view(encoded), ch).ec, qoipp::error::invalid_argument);
                QOIPP_CHECK_EC(qoipp::decode_size({nullptr, 0}, ch).ec, qoipp::error::invalid_argument);
                QOIPP_CHECK_EC(qoipp::decode_size({nullptr, 20}, ch).ec, qoipp::error::invalid_argument);
                const std::uint8_t* first = encoded.data();
                const std::uint8_t* last = first + encoded.size();
                qoipp::range_result<std::uint8_t*> rr = qoipp::decode_range(first, last, out.data(), ch);
                QOIPP_CHECK_EC(rr.ec, qoipp::error::invalid_argument);
                QOIPP_CHECK_EQ(rr.size, static_cast<std::uint64_t>(0));
                QOIPP_CHECK(rr.out == out.data());
                sink_state st;
                st.bytes.reserve(64);
                qoipp::decoder<capture_sink> dec = qoipp::decode_begin(capture_sink(&st), ch);
                QOIPP_CHECK_EC(dec.status(), qoipp::error::invalid_argument);
                QOIPP_CHECK(dec.image_desc() == nullptr);
                QOIPP_CHECK_EQ(st.calls, static_cast<std::size_t>(0));
                QOIPP_CHECK_EC(dec.append(encoded.data(), encoded.size()), qoipp::error::invalid_argument);
                const qoipp::result end_r = dec.end();
                QOIPP_CHECK_EC(end_r.ec, qoipp::error::invalid_argument);
                QOIPP_CHECK_EQ(end_r.size, static_cast<std::uint64_t>(0));
                QOIPP_CHECK_EQ(st.calls, static_cast<std::size_t>(0));
            });
        }
    });

    subtest("parameter errors before header", [&]() {
        std::vector<std::uint8_t> out(64, 0xEE);
        qoipp::desc d = make_desc(0, 0, 0, 0);
        QOIPP_CHECK_EC(qoipp::decode({nullptr, 5}, d, mutable_buffer(out), 0).ec, qoipp::error::invalid_argument);
        QOIPP_CHECK_EC(qoipp::decode(view(encoded), d, {nullptr, 64}, 0).ec, qoipp::error::invalid_argument);
        QOIPP_CHECK_EC(qoipp::decode({nullptr, 0}, d, {nullptr, 64}, 0).ec, qoipp::error::invalid_argument);
        QOIPP_CHECK_EC(qoipp::decode({nullptr, 5}, d, mutable_buffer(out), 4).ec, qoipp::error::invalid_argument);
        QOIPP_CHECK_EC(qoipp::decode(view(encoded), d, {nullptr, 0}, 0).ec, qoipp::error::buffer_too_small);
        QOIPP_CHECK_EQ(d.width, static_cast<std::uint32_t>(1));
        QOIPP_CHECK_EQ(d.height, static_cast<std::uint32_t>(2));
        QOIPP_CHECK_EQ(d.channels, static_cast<std::uint8_t>(3));
        QOIPP_CHECK_EQ(d.colorspace, static_cast<std::uint8_t>(0));
    });

    subtest("header failures precede capacity", [&]() {
        std::vector<std::uint8_t> bad_magic = encoded;
        bad_magic[0] = static_cast<std::uint8_t>('Q');
        qoipp::desc d = make_desc(0, 0, 0, 0);
        qoipp::result r = qoipp::decode(view(bad_magic), d, {nullptr, 0}, 0);
        QOIPP_CHECK_EC(r.ec, qoipp::error::invalid_header);
        QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(0));

        std::vector<std::uint8_t> short_header(encoded.begin(), encoded.begin() + 13);
        r = qoipp::decode(view(short_header), d, {nullptr, 0}, 0);
        QOIPP_CHECK_EC(r.ec, qoipp::error::truncated);
        QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(0));

        r = qoipp::decode({nullptr, 0}, d, {nullptr, 0}, 0);
        QOIPP_CHECK_EC(r.ec, qoipp::error::truncated);

        QOIPP_CHECK_EC(qoipp::decode({nullptr, 5}, d, {nullptr, 0}, 0).ec, qoipp::error::invalid_argument);

        const std::vector<std::uint8_t> bad_headers[] = {
            make_header(0, 2, 3, 0), make_header(1, 0, 3, 0),
            make_header(1, 2, 0, 0), make_header(1, 2, 2, 0),
            make_header(1, 2, 5, 0), make_header(1, 2, 3, 2),
            make_header(1, 2, 3, 255), make_header(0xFFFFFFFFu, 0, 3, 0),
            make_header(0, 0xFFFFFFFFu, 3, 0), make_header(1, 2, 3, 3),
        };
        for (std::size_t i = 0; i < sizeof(bad_headers) / sizeof(bad_headers[0]); ++i) {
            subtest(std::string("bad header #") + std::to_string(i), [&]() {
                QOIPP_CHECK_EC(qoipp::decode(view(bad_headers[i]), d, {nullptr, 0}, 0).ec,
                               qoipp::error::invalid_header);
                QOIPP_CHECK_EC(qoipp::decode_size(view(bad_headers[i]), 0).ec,
                               qoipp::error::invalid_header);
                qoipp::desc peek = make_desc(0, 0, 0, 0);
                QOIPP_CHECK_EC(qoipp::peek_header(view(bad_headers[i]), peek),
                               qoipp::error::invalid_header);
            });
        }
    });

    subtest("capacity is checked before content", [&]() {
        const std::vector<std::uint8_t> header = header_only(1, 2, 3, 0);
        std::vector<std::uint8_t> out(6, 0xEE);
        qoipp::desc d = make_desc(0, 0, 0, 0);
        qoipp::result r = qoipp::decode(view(header), d, {out.data(), 5}, 0);
        QOIPP_CHECK_EC(r.ec, qoipp::error::buffer_too_small);
        QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(0));
        QOIPP_CHECK_EQ(d.width, static_cast<std::uint32_t>(1));
        QOIPP_CHECK_EQ(d.height, static_cast<std::uint32_t>(2));
        QOIPP_CHECK_EQ(d.channels, static_cast<std::uint8_t>(3));
        QOIPP_CHECK_EQ(d.colorspace, static_cast<std::uint8_t>(0));

        r = qoipp::decode(view(header), d, mutable_buffer(out), 0);
        QOIPP_CHECK_EC(r.ec, qoipp::error::truncated);
        QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(0));

        r = qoipp::decode(view(encoded), d, {out.data(), 5}, 0);
        QOIPP_CHECK_EC(r.ec, qoipp::error::buffer_too_small);
        QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(0));
        QOIPP_CHECK_EQ(d.channels, static_cast<std::uint8_t>(3));

        r = qoipp::decode(view(encoded), d, {out.data(), 5}, 4);
        QOIPP_CHECK_EC(r.ec, qoipp::error::buffer_too_small);
        QOIPP_CHECK_EQ(d.channels, static_cast<std::uint8_t>(3));

        // Content is malformed, but capacity is still checked first.
        std::vector<std::uint8_t> bad_content = make_stream(1, 2, 3, 0,
            std::vector<std::uint8_t>{0x7F, 0xC1});
        r = qoipp::decode(view(bad_content), d, {out.data(), 5}, 0);
        QOIPP_CHECK_EC(r.ec, qoipp::error::buffer_too_small);
    });

    subtest("null/empty output and empty input views", [&]() {
        qoipp::desc d = make_desc(0, 0, 0, 0);
        qoipp::result r = qoipp::decode(view(encoded), d, {nullptr, 0}, 0);
        QOIPP_CHECK_EC(r.ec, qoipp::error::buffer_too_small);
        QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(0));
        QOIPP_CHECK_EQ(d.width, static_cast<std::uint32_t>(1));
        QOIPP_CHECK_EQ(d.height, static_cast<std::uint32_t>(2));
        QOIPP_CHECK_EQ(d.channels, static_cast<std::uint8_t>(3));

        r = qoipp::decode(view(encoded), d, {nullptr, 0}, 4);
        QOIPP_CHECK_EC(r.ec, qoipp::error::buffer_too_small);
        QOIPP_CHECK_EQ(d.channels, static_cast<std::uint8_t>(3));

        std::vector<std::uint8_t> out(64, 0xEE);
        r = qoipp::decode({nullptr, 0}, d, mutable_buffer(out), 0);
        QOIPP_CHECK_EC(r.ec, qoipp::error::truncated);
        QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(0));
        r = qoipp::decode({nullptr, 0}, d, {nullptr, 0}, 0);
        QOIPP_CHECK_EC(r.ec, qoipp::error::truncated);
        r = qoipp::decode({nullptr, 0}, d, mutable_buffer(out), 3);
        QOIPP_CHECK_EC(r.ec, qoipp::error::truncated);
        r = qoipp::decode({nullptr, 0}, d, mutable_buffer(out), 4);
        QOIPP_CHECK_EC(r.ec, qoipp::error::truncated);

        const std::vector<std::uint8_t> short_input(encoded.begin(), encoded.begin() + 13);
        r = qoipp::decode(view(short_input), d, mutable_buffer(out), 0);
        QOIPP_CHECK_EC(r.ec, qoipp::error::truncated);
    });

    subtest("output size overflow precedes capacity", [&]() {
        const std::vector<std::uint8_t> huge3 = header_only(0xFFFFFFFFu, 1100000000u, 3, 0);
        qoipp::desc d = make_desc(0, 0, 0, 0);
        qoipp::result r = qoipp::decode(view(huge3), d, {nullptr, 0}, 4);
        QOIPP_CHECK_EC(r.ec, qoipp::error::size_overflow);
        QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(0));
        QOIPP_CHECK_EQ(d.width, static_cast<std::uint32_t>(0xFFFFFFFFu));
        QOIPP_CHECK_EQ(d.height, static_cast<std::uint32_t>(1100000000u));
        QOIPP_CHECK_EQ(d.channels, static_cast<std::uint8_t>(3));
        QOIPP_CHECK_EQ(d.colorspace, static_cast<std::uint8_t>(0));

        std::uint8_t out_bytes[16] = {};
        r = qoipp::decode(view(huge3), d, {out_bytes, sizeof(out_bytes)}, 4);
        QOIPP_CHECK_EC(r.ec, qoipp::error::size_overflow);
        QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(0));

        r = qoipp::decode(view(huge3), d, {nullptr, 16}, 4);
        QOIPP_CHECK_EC(r.ec, qoipp::error::invalid_argument);

        // 3-channel output fits in 64 bits: falls through to capacity/content.
        r = qoipp::decode(view(huge3), d, {nullptr, 0}, 3);
        QOIPP_CHECK_EC(r.ec, qoipp::error::buffer_too_small);
        QOIPP_CHECK_EQ(d.channels, static_cast<std::uint8_t>(3));
        r = qoipp::decode(view(huge3), d, {out_bytes, sizeof(out_bytes)}, 0);
        QOIPP_CHECK_EC(r.ec, qoipp::error::buffer_too_small);

        const std::vector<std::uint8_t> huge34 = header_only(0xFFFFFFFFu, 0xFFFFFFFFu, 3, 0);
        r = qoipp::decode(view(huge34), d, {nullptr, 0}, 0);
        QOIPP_CHECK_EC(r.ec, qoipp::error::size_overflow);
        QOIPP_CHECK_EQ(d.width, static_cast<std::uint32_t>(0xFFFFFFFFu));
        QOIPP_CHECK_EQ(d.height, static_cast<std::uint32_t>(0xFFFFFFFFu));
        QOIPP_CHECK_EQ(d.channels, static_cast<std::uint8_t>(3));
        r = qoipp::decode(view(huge34), d, {nullptr, 0}, 3);
        QOIPP_CHECK_EC(r.ec, qoipp::error::size_overflow);
    });

    subtest("capacity boundary and successful desc fill", [&]() {
        for (unsigned channels = 0; channels <= 4; ++channels) {
            if (channels == 1 || channels == 2) continue;
            const std::uint64_t needed = qoipp::decode_size(view(encoded), channels).size;
            subtest(std::string("channels=") + std::to_string(channels), [&]() {
                std::vector<std::uint8_t> out(static_cast<std::size_t>(needed) + 8, 0xEE);
                qoipp::desc d = make_desc(0, 0, 0, 0);
                qoipp::result r = qoipp::decode(view(encoded), d,
                                                 {out.data(), static_cast<std::size_t>(needed) - 1}, channels);
                QOIPP_CHECK_EC(r.ec, qoipp::error::buffer_too_small);
                QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(0));
                QOIPP_CHECK_EQ(d.width, static_cast<std::uint32_t>(1));
                QOIPP_CHECK_EQ(d.height, static_cast<std::uint32_t>(2));
                QOIPP_CHECK_EQ(d.channels, static_cast<std::uint8_t>(3));
                QOIPP_CHECK_EQ(d.colorspace, static_cast<std::uint8_t>(0));

                r = qoipp::decode(view(encoded), d, {out.data(), static_cast<std::size_t>(needed)}, channels);
                QOIPP_CHECK_EC(r.ec, qoipp::error::ok);
                QOIPP_CHECK_EQ(r.size, needed);
                QOIPP_CHECK_EQ(d.channels, static_cast<std::uint8_t>(3));
                out.resize(static_cast<std::size_t>(r.size));
                ref_desc ref_d;
                std::vector<std::uint8_t> ref_pixels;
                QOIPP_CHECK(ref_decode(encoded.data(), encoded.size(), static_cast<int>(channels),
                                       &ref_d, &ref_pixels));
                QOIPP_CHECK_MSG(out == ref_pixels, first_difference(ref_pixels, out));
            });
        }
    });

    subtest("descriptor retained on content failures", [&]() {
        const std::vector<std::uint8_t> bad_marker = make_stream(1, 2, 3, 0,
            std::vector<std::uint8_t>{0x7F, 0x40});
        // Replace the end marker's final byte with 0x00: still header-valid, invalid marker.
        std::vector<std::uint8_t> stream = bad_marker;
        stream.back() = 0;
        qoipp::desc d = make_desc(0, 0, 0, 0);
        std::vector<std::uint8_t> out(32, 0);
        qoipp::result r = qoipp::decode(view(stream), d, mutable_buffer(out), 4);
        QOIPP_CHECK_EC(r.ec, qoipp::error::invalid_data);
        QOIPP_CHECK_EQ(d.width, static_cast<std::uint32_t>(1));
        QOIPP_CHECK_EQ(d.height, static_cast<std::uint32_t>(2));
        QOIPP_CHECK_EQ(d.channels, static_cast<std::uint8_t>(3));
        QOIPP_CHECK_EQ(d.colorspace, static_cast<std::uint8_t>(0));
        QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(8));
    });
}

QOIPP_TEST(decode_content_and_marker_errors) {
    subtest("run overrun checked before writing run pixels", [&]() {
        // 2x1 image: DIFF writes one pixel, then RUN with 2 pixels exceeds the remaining one.
        const std::vector<std::uint8_t> stream = make_stream(2, 1, 3, 0,
            std::vector<std::uint8_t>{0x7F, 0xC1});
        qoipp::desc d = make_desc(0, 0, 0, 0);
        std::vector<std::uint8_t> out(16, 0xEE);
        qoipp::result r = qoipp::decode(view(stream), d, mutable_buffer(out), 0);
        QOIPP_CHECK_EC(r.ec, qoipp::error::invalid_data);
        QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(3));
        QOIPP_CHECK_EQ(d.width, static_cast<std::uint32_t>(2));
        QOIPP_CHECK_EQ(d.height, static_cast<std::uint32_t>(1));
        QOIPP_CHECK_EQ(d.channels, static_cast<std::uint8_t>(3));
        const std::vector<std::uint8_t> prefix(out.begin(), out.begin() + 3);
        const std::vector<std::uint8_t> expected_prefix = {1, 1, 1};
        QOIPP_CHECK(prefix == expected_prefix);

        // RUN 2 as the very first chunk of a 1x1 image writes nothing.
        const std::vector<std::uint8_t> first = make_stream(1, 1, 3, 0,
            std::vector<std::uint8_t>{0xC1});
        out.assign(16, 0xEE);
        r = qoipp::decode(view(first), d, mutable_buffer(out), 0);
        QOIPP_CHECK_EC(r.ec, qoipp::error::invalid_data);
        QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(0));

        // RUN 62 on a 61-pixel image overruns by one pixel.
        const std::vector<std::uint8_t> over62 = make_stream(61, 1, 3, 0,
            std::vector<std::uint8_t>{0xFD});
        std::vector<std::uint8_t> big(61 * 3, 0);
        r = qoipp::decode(view(over62), d, mutable_buffer(big), 0);
        QOIPP_CHECK_EC(r.ec, qoipp::error::invalid_data);
        QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(0));

        // A run that exactly covers the remaining pixels is accepted.
        const std::vector<std::uint8_t> exact = make_stream(62, 1, 3, 0,
            std::vector<std::uint8_t>{0xFD});
        std::vector<std::uint8_t> exact_out(62 * 3, 0);
        r = qoipp::decode(view(exact), d, mutable_buffer(exact_out), 0);
        QOIPP_CHECK_EC(r.ec, qoipp::error::ok);
        QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(62 * 3));

        // Range entry point behaves the same.
        const std::uint8_t* first_ptr = stream.data();
        const std::uint8_t* last_ptr = first_ptr + stream.size();
        std::vector<std::uint8_t> rout(16, 0xEE);
        qoipp::desc rd = make_desc(0, 0, 0, 0);
        qoipp::range_result<std::uint8_t*> rr = qoipp::decode_range(first_ptr, last_ptr, rout.data(), 0, &rd);
        QOIPP_CHECK_EC(rr.ec, qoipp::error::invalid_data);
        QOIPP_CHECK_EQ(rr.size, static_cast<std::uint64_t>(3));
        QOIPP_CHECK(rr.out == rout.data() + 3);
        QOIPP_CHECK_EQ(rd.channels, static_cast<std::uint8_t>(3));
    });

    subtest("truncated header and chunks", [&]() {
        const image img = make_image(2, 1, 3, 0, pattern::solid, 8, "2x1");
        const std::vector<std::uint8_t> encoded = encode_ok(img);
        qoipp::desc d = make_desc(0, 0, 0, 0);
        std::vector<std::uint8_t> out(64, 0);
        for (std::size_t len = 0; len < 14; ++len) {
            const std::vector<std::uint8_t> prefix(encoded.begin(), encoded.begin() + static_cast<std::ptrdiff_t>(len));
            const qoipp::result r = qoipp::decode(view(prefix), d, mutable_buffer(out), 0);
            QOIPP_CHECK_EC(r.ec, qoipp::error::truncated);
            QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(0));
        }
        {
            const std::vector<std::uint8_t> only_header(encoded.begin(), encoded.begin() + 14);
            const qoipp::result r = qoipp::decode(view(only_header), d, mutable_buffer(out), 0);
            QOIPP_CHECK_EC(r.ec, qoipp::error::truncated);
        }
        {
            // Header, one complete pixel chunk and then an incomplete RGB payload.
            const std::vector<std::uint8_t> chunks(encoded.begin() + 14, encoded.end() - 8);
            QOIPP_CHECK_GE(chunks.size(), static_cast<std::size_t>(2));
            const std::vector<std::uint8_t> partial =
                make_stream(2, 1, 3, 0, std::vector<std::uint8_t>{0x7F, 0xFE, 0x01, 0x02}, false);
            const qoipp::result r = qoipp::decode(view(partial), d, mutable_buffer(out), 0);
            QOIPP_CHECK_EC(r.ec, qoipp::error::truncated);
            QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(3));
            QOIPP_CHECK_EQ(d.width, static_cast<std::uint32_t>(2));
            QOIPP_CHECK_EQ(d.height, static_cast<std::uint32_t>(1));
        }
        {
            // LUMA and RGBA payloads cut short.
            const std::vector<std::uint8_t> luma = make_stream(1, 1, 3, 0,
                std::vector<std::uint8_t>{0x80}, false);
            qoipp::result r = qoipp::decode(view(luma), d, mutable_buffer(out), 0);
            QOIPP_CHECK_EC(r.ec, qoipp::error::truncated);
            QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(0));

            const std::vector<std::uint8_t> rgba = make_stream(1, 1, 4, 0,
                std::vector<std::uint8_t>{0xFF, 1, 2, 3}, false);
            r = qoipp::decode(view(rgba), d, mutable_buffer(out), 0);
            QOIPP_CHECK_EC(r.ec, qoipp::error::truncated);
            QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(0));

            const std::vector<std::uint8_t> rgb_tag_only = make_stream(1, 1, 3, 0,
                std::vector<std::uint8_t>{0xFE}, false);
            r = qoipp::decode(view(rgb_tag_only), d, mutable_buffer(out), 0);
            QOIPP_CHECK_EC(r.ec, qoipp::error::truncated);

            const std::vector<std::uint8_t> luma_tag_only = make_stream(1, 1, 3, 0,
                std::vector<std::uint8_t>{0x80}, false);
            r = qoipp::decode(view(luma_tag_only), d, mutable_buffer(out), 0);
            QOIPP_CHECK_EC(r.ec, qoipp::error::truncated);
        }
        {
            // Pixels incomplete: one pixel decoded, second pixel missing.
            const std::vector<std::uint8_t> only_one = make_stream(2, 1, 3, 0,
                std::vector<std::uint8_t>{0x7F}, false);
            const qoipp::result r = qoipp::decode(view(only_one), d, mutable_buffer(out), 0);
            QOIPP_CHECK_EC(r.ec, qoipp::error::truncated);
            QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(3));
        }
    });

    subtest("end marker byte rules", [&]() {
        const std::vector<std::uint8_t> chunks = {0x7F};
        const std::vector<std::uint8_t> base = make_stream(1, 1, 3, 0, chunks, false);
        const std::vector<std::uint8_t> full = make_stream(1, 1, 3, 0, chunks, true);
        QOIPP_CHECK_EQ(full.size(), base.size() + 8);
        qoipp::desc d = make_desc(0, 0, 0, 0);
        std::vector<std::uint8_t> out(16, 0);

        // Matching prefix shorter than 8 bytes is truncated.
        for (std::size_t k = 0; k <= 7; ++k) {
            std::vector<std::uint8_t> stream = base;
            const std::uint8_t marker[8] = {0, 0, 0, 0, 0, 0, 0, 1};
            stream.insert(stream.end(), marker, marker + k);
            const qoipp::result r = qoipp::decode(view(stream), d, mutable_buffer(out), 0);
            subtest(std::string("prefix len=") + std::to_string(k), [&]() {
                QOIPP_CHECK_EC(r.ec, qoipp::error::truncated);
                QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(3));
            });
        }
        // Any wrong byte in a full 8-byte marker is invalid_data.
        for (std::size_t i = 0; i < 8; ++i) {
            std::vector<std::uint8_t> stream = base;
            std::uint8_t marker[8] = {0, 0, 0, 0, 0, 0, 0, 1};
            marker[i] = (marker[i] == 0) ? 2 : 0;
            stream.insert(stream.end(), marker, marker + 8);
            const qoipp::result r = qoipp::decode(view(stream), d, mutable_buffer(out), 0);
            subtest(std::string("wrong marker byte ") + std::to_string(i), [&]() {
                QOIPP_CHECK_EC(r.ec, qoipp::error::invalid_data);
                QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(3));
            });
        }
        {
            // Wrong prefix shorter than 8 bytes: first mismatching byte wins over truncation.
            std::vector<std::uint8_t> stream = base;
            const std::uint8_t wrong_short[3] = {0, 0, 2};
            stream.insert(stream.end(), wrong_short, wrong_short + 3);
            qoipp::result r = qoipp::decode(view(stream), d, mutable_buffer(out), 0);
            QOIPP_CHECK_EC(r.ec, qoipp::error::invalid_data);
            QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(3));

            stream = base;
            const std::uint8_t wrong_short2[2] = {0, 1};
            stream.insert(stream.end(), wrong_short2, wrong_short2 + 2);
            r = qoipp::decode(view(stream), d, mutable_buffer(out), 0);
            QOIPP_CHECK_EC(r.ec, qoipp::error::invalid_data);
            QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(3));

            stream = base;
            const std::uint8_t wrong_short7[7] = {0, 0, 0, 0, 0, 0, 2};
            stream.insert(stream.end(), wrong_short7, wrong_short7 + 7);
            r = qoipp::decode(view(stream), d, mutable_buffer(out), 0);
            QOIPP_CHECK_EC(r.ec, qoipp::error::invalid_data);
            QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(3));
        }
        {
            // Trailing bytes after a complete marker are invalid_data.
            std::vector<std::uint8_t> stream = full;
            stream.push_back(0x00);
            qoipp::result r = qoipp::decode(view(stream), d, mutable_buffer(out), 0);
            QOIPP_CHECK_EC(r.ec, qoipp::error::invalid_data);
            QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(3));

            stream = full;
            stream.push_back(0xFF);
            r = qoipp::decode(view(stream), d, mutable_buffer(out), 0);
            QOIPP_CHECK_EC(r.ec, qoipp::error::invalid_data);

            stream = full;
            const std::uint8_t extra_marker[8] = {0, 0, 0, 0, 0, 0, 0, 1};
            stream.insert(stream.end(), extra_marker, extra_marker + 8);
            r = qoipp::decode(view(stream), d, mutable_buffer(out), 0);
            QOIPP_CHECK_EC(r.ec, qoipp::error::invalid_data);
            QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(3));

            // Complete marker alone succeeds.
            r = qoipp::decode(view(full), d, mutable_buffer(out), 0);
            QOIPP_CHECK_EC(r.ec, qoipp::error::ok);
            QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(3));
        }
    });

    subtest("decode_size and peek_header parameter rules", [&]() {
        const std::vector<std::uint8_t> header = make_header(1, 2, 3, 0);
        QOIPP_CHECK_EC(qoipp::decode_size({nullptr, 0}, 0).ec, qoipp::error::truncated);
        QOIPP_CHECK_EC(qoipp::decode_size({nullptr, 0}, 3).ec, qoipp::error::truncated);
        QOIPP_CHECK_EC(qoipp::decode_size({nullptr, 14}, 0).ec, qoipp::error::invalid_argument);
        QOIPP_CHECK_EC(qoipp::decode_size({nullptr, 14}, 5).ec, qoipp::error::invalid_argument);
        QOIPP_CHECK_EC(qoipp::decode_size(view(header), 0).ec, qoipp::error::ok);
        QOIPP_CHECK_EQ(qoipp::decode_size(view(header), 0).size, static_cast<std::uint64_t>(6));
        QOIPP_CHECK_EQ(qoipp::decode_size(view(header), 3).size, static_cast<std::uint64_t>(6));
        QOIPP_CHECK_EQ(qoipp::decode_size(view(header), 4).size, static_cast<std::uint64_t>(8));
        QOIPP_CHECK_EQ(qoipp::decode_size(view(header), 5).ec, qoipp::error::invalid_argument);
        const std::vector<std::uint8_t> short_header(header.begin(), header.begin() + 13);
        QOIPP_CHECK_EC(qoipp::decode_size(view(short_header), 0).ec, qoipp::error::truncated);

        qoipp::desc d = make_desc(0, 0, 0, 0);
        QOIPP_CHECK_EC(qoipp::peek_header({nullptr, 0}, d), qoipp::error::truncated);
        QOIPP_CHECK_EC(qoipp::peek_header({nullptr, 14}, d), qoipp::error::invalid_argument);
        QOIPP_CHECK_EC(qoipp::peek_header(view(short_header), d), qoipp::error::truncated);
        QOIPP_CHECK_EC(qoipp::peek_header(view(header), d), qoipp::error::ok);
        QOIPP_CHECK_EQ(d.width, static_cast<std::uint32_t>(1));
        QOIPP_CHECK_EQ(d.height, static_cast<std::uint32_t>(2));
        QOIPP_CHECK_EQ(d.channels, static_cast<std::uint8_t>(3));
        QOIPP_CHECK_EQ(d.colorspace, static_cast<std::uint8_t>(0));

        const std::vector<std::uint8_t> huge3 = make_header(0xFFFFFFFFu, 1100000000u, 3, 1);
        d = make_desc(0, 0, 0, 0);
        QOIPP_CHECK_EC(qoipp::peek_header(view(huge3), d), qoipp::error::ok);
        QOIPP_CHECK_EQ(d.width, static_cast<std::uint32_t>(0xFFFFFFFFu));
        QOIPP_CHECK_EQ(d.height, static_cast<std::uint32_t>(1100000000u));
        QOIPP_CHECK_EQ(d.channels, static_cast<std::uint8_t>(3));
        QOIPP_CHECK_EQ(d.colorspace, static_cast<std::uint8_t>(1));
        QOIPP_CHECK_EC(qoipp::decode_size(view(huge3), 0).ec, qoipp::error::ok);
        QOIPP_CHECK_EQ(qoipp::decode_size(view(huge3), 3).size,
                       static_cast<std::uint64_t>(0xFFFFFFFFu) * 1100000000ull * 3ull);
        QOIPP_CHECK_EC(qoipp::decode_size(view(huge3), 4).ec, qoipp::error::size_overflow);
        QOIPP_CHECK_EQ(qoipp::decode_size(view(huge3), 4).size, static_cast<std::uint64_t>(0));

        const std::vector<std::uint8_t> all_max = make_header(0xFFFFFFFFu, 0xFFFFFFFFu, 3, 0);
        QOIPP_CHECK_EC(qoipp::peek_header(view(all_max), d), qoipp::error::ok);
        QOIPP_CHECK_EQ(d.width, static_cast<std::uint32_t>(0xFFFFFFFFu));
        QOIPP_CHECK_EQ(d.height, static_cast<std::uint32_t>(0xFFFFFFFFu));
        QOIPP_CHECK_EC(qoipp::decode_size(view(all_max), 0).ec, qoipp::error::size_overflow);
        QOIPP_CHECK_EC(qoipp::decode_size(view(all_max), 3).ec, qoipp::error::size_overflow);
        QOIPP_CHECK_EC(qoipp::decode_size(view(all_max), 4).ec, qoipp::error::size_overflow);
    });

    subtest("invalid header fields for peek_header and decode_size", [&]() {
        qoipp::desc d = make_desc(0, 0, 0, 0);
        const std::vector<std::uint8_t> bad_magic = []() {
            std::vector<std::uint8_t> h = make_header(1, 1, 3, 0);
            h[3] = static_cast<std::uint8_t>('g');
            return h;
        }();
        QOIPP_CHECK_EC(qoipp::peek_header(view(bad_magic), d), qoipp::error::invalid_header);
        QOIPP_CHECK_EC(qoipp::decode_size(view(bad_magic), 0).ec, qoipp::error::invalid_header);
        const std::vector<std::uint8_t> bad_w = make_header(0, 1, 3, 0);
        QOIPP_CHECK_EC(qoipp::peek_header(view(bad_w), d), qoipp::error::invalid_header);
        const std::vector<std::uint8_t> bad_h = make_header(1, 0, 3, 0);
        QOIPP_CHECK_EC(qoipp::peek_header(view(bad_h), d), qoipp::error::invalid_header);
        const std::vector<std::uint8_t> bad_ch = make_header(1, 1, 2, 0);
        QOIPP_CHECK_EC(qoipp::peek_header(view(bad_ch), d), qoipp::error::invalid_header);
        const std::vector<std::uint8_t> bad_cs = make_header(1, 1, 3, 2);
        QOIPP_CHECK_EC(qoipp::peek_header(view(bad_cs), d), qoipp::error::invalid_header);
        const std::vector<std::uint8_t> invalid_huge = make_header(0, 0, 3, 0);
        QOIPP_CHECK_EC(qoipp::decode_size(view(invalid_huge), 4).ec, qoipp::error::invalid_header);
    });

    subtest("decode_size uses only the header", [&]() {
        const std::vector<std::uint8_t> header = make_header(2, 3, 4, 1);
        const qoipp::result r = qoipp::decode_size(view(header), 0);
        QOIPP_CHECK_EC(r.ec, qoipp::error::ok);
        QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(2 * 3 * 4));
        const qoipp::result r3 = qoipp::decode_size(view(header), 3);
        QOIPP_CHECK_EC(r3.ec, qoipp::error::ok);
        QOIPP_CHECK_EQ(r3.size, static_cast<std::uint64_t>(2 * 3 * 3));
        const qoipp::result r4 = qoipp::decode_size(view(header), 4);
        QOIPP_CHECK_EC(r4.ec, qoipp::error::ok);
        QOIPP_CHECK_EQ(r4.size, static_cast<std::uint64_t>(2 * 3 * 4));
    });
}

QOIPP_TEST(decode_begin_errors) {
    subtest("invalid channels fails at begin", [&]() {
        const unsigned bad_channels[] = {1u, 2u, 5u, 255u};
        for (std::size_t i = 0; i < sizeof(bad_channels) / sizeof(bad_channels[0]); ++i) {
            subtest(std::string("channels=") + std::to_string(bad_channels[i]), [&]() {
                sink_state st;
                st.bytes.reserve(64);
                qoipp::decoder<capture_sink> dec = qoipp::decode_begin(capture_sink(&st), bad_channels[i]);
                QOIPP_CHECK_EC(dec.status(), qoipp::error::invalid_argument);
                QOIPP_CHECK(dec.image_desc() == nullptr);
                const std::uint8_t bytes[4] = {0, 0, 0, 0};
                QOIPP_CHECK_EC(dec.append(bytes, 4), qoipp::error::invalid_argument);
                QOIPP_CHECK_EC(dec.append(nullptr, 0), qoipp::error::invalid_argument);
                const qoipp::result r = dec.end();
                QOIPP_CHECK_EC(r.ec, qoipp::error::invalid_argument);
                QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(0));
                QOIPP_CHECK_EQ(st.calls, static_cast<std::size_t>(0));
            });
        }
    });

    subtest("empty input reaches truncated at end", [&]() {
        sink_state st;
        st.bytes.reserve(64);
        qoipp::decoder<capture_sink> dec = qoipp::decode_begin(capture_sink(&st), 0);
        QOIPP_CHECK_EC(dec.status(), qoipp::error::ok);
        QOIPP_CHECK(dec.image_desc() == nullptr);
        QOIPP_CHECK_EC(dec.append(nullptr, 0), qoipp::error::ok);
        QOIPP_CHECK(dec.image_desc() == nullptr);
        QOIPP_CHECK_EQ(st.calls, static_cast<std::size_t>(0));
        const qoipp::result r = dec.end();
        QOIPP_CHECK_EC(r.ec, qoipp::error::truncated);
        QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(0));
        QOIPP_CHECK(dec.image_desc() == nullptr);
        QOIPP_CHECK_EC(dec.append(nullptr, 0), qoipp::error::truncated);
    });

    subtest("invalid header in append", [&]() {
        const std::vector<std::uint8_t> bad = make_header(0, 1, 3, 0);
        sink_state st;
        st.bytes.reserve(64);
        qoipp::decoder<capture_sink> dec = qoipp::decode_begin(capture_sink(&st), 0);
        QOIPP_CHECK_EC(dec.append(bad.data(), bad.size()), qoipp::error::invalid_header);
        QOIPP_CHECK_EC(dec.status(), qoipp::error::invalid_header);
        QOIPP_CHECK(dec.image_desc() == nullptr);
        QOIPP_CHECK_EQ(st.calls, static_cast<std::size_t>(0));
        const qoipp::result r = dec.end();
        QOIPP_CHECK_EC(r.ec, qoipp::error::invalid_header);
        QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(0));
        QOIPP_CHECK(st.bytes.empty());
    });

    subtest("header split across appends commits only when complete", [&]() {
        const std::vector<std::uint8_t> header = make_header(1, 1, 3, 0);
        sink_state st;
        st.bytes.reserve(64);
        qoipp::decoder<capture_sink> dec = qoipp::decode_begin(capture_sink(&st), 0);
        for (std::size_t i = 0; i < 13; ++i) {
            QOIPP_CHECK_EC(dec.append(header.data() + i, 1), qoipp::error::ok);
            QOIPP_CHECK(dec.image_desc() == nullptr);
        }
        QOIPP_CHECK_EC(dec.append(header.data() + 13, 1), qoipp::error::ok);
        QOIPP_CHECK(dec.image_desc() != nullptr);
        if (dec.image_desc()) {
            QOIPP_CHECK_EQ(dec.image_desc()->width, static_cast<std::uint32_t>(1));
            QOIPP_CHECK_EQ(dec.image_desc()->height, static_cast<std::uint32_t>(1));
            QOIPP_CHECK_EQ(dec.image_desc()->channels, static_cast<std::uint8_t>(3));
            QOIPP_CHECK_EQ(dec.image_desc()->colorspace, static_cast<std::uint8_t>(0));
        }
        QOIPP_CHECK_EQ(st.calls, static_cast<std::size_t>(0));
        // End without pixel chunks or marker.
        const qoipp::result r = dec.end();
        QOIPP_CHECK_EC(r.ec, qoipp::error::truncated);
        QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(0));
        QOIPP_CHECK(dec.image_desc() != nullptr);
    });

    subtest("header overflow fails after committing descriptor", [&]() {
        const std::vector<std::uint8_t> huge3 = make_header(0xFFFFFFFFu, 1100000000u, 3, 1);
        sink_state st;
        st.bytes.reserve(64);
        qoipp::decoder<capture_sink> dec = qoipp::decode_begin(capture_sink(&st), 4);
        QOIPP_CHECK_EC(dec.append(huge3.data(), huge3.size()), qoipp::error::size_overflow);
        QOIPP_CHECK_EC(dec.status(), qoipp::error::size_overflow);
        QOIPP_CHECK(dec.image_desc() != nullptr);
        if (dec.image_desc()) {
            QOIPP_CHECK_EQ(dec.image_desc()->channels, static_cast<std::uint8_t>(3));
            QOIPP_CHECK_EQ(dec.image_desc()->width, static_cast<std::uint32_t>(0xFFFFFFFFu));
            QOIPP_CHECK_EQ(dec.image_desc()->height, static_cast<std::uint32_t>(1100000000u));
            QOIPP_CHECK_EQ(dec.image_desc()->colorspace, static_cast<std::uint8_t>(1));
        }
        QOIPP_CHECK_EQ(st.calls, static_cast<std::size_t>(0));
        const qoipp::result r = dec.end();
        QOIPP_CHECK_EC(r.ec, qoipp::error::size_overflow);
        QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(0));
        QOIPP_CHECK(dec.image_desc() != nullptr);
    });

    subtest("streaming run overrun does not write run pixels", [&]() {
        const std::vector<std::uint8_t> stream = make_stream(2, 1, 3, 0,
            std::vector<std::uint8_t>{0x7F, 0xC1});
        sink_state st;
        st.bytes.reserve(64);
        qoipp::decoder<capture_sink> dec = qoipp::decode_begin(capture_sink(&st), 0);
        const std::vector<std::uint8_t> prefix(stream.begin(), stream.begin() + 15);
        QOIPP_CHECK_EC(dec.append(prefix.data(), prefix.size()), qoipp::error::ok);
        QOIPP_CHECK_EQ(st.bytes.size(), static_cast<std::size_t>(3));
        QOIPP_CHECK(dec.image_desc() != nullptr);
        const std::size_t calls_before = st.calls;
        QOIPP_CHECK_EC(dec.append(stream.data() + 15, 1), qoipp::error::invalid_data);
        QOIPP_CHECK_EQ(st.calls, calls_before);
        QOIPP_CHECK_EQ(st.bytes.size(), static_cast<std::size_t>(3));
        QOIPP_CHECK_EC(dec.status(), qoipp::error::invalid_data);
        const qoipp::result r = dec.end();
        QOIPP_CHECK_EC(r.ec, qoipp::error::invalid_data);
        QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(3));
        QOIPP_CHECK(dec.image_desc() != nullptr);
        QOIPP_CHECK_EQ(st.calls, calls_before);

        sink_state st2;
        st2.bytes.reserve(64);
        const std::vector<std::uint8_t> first = make_stream(1, 1, 3, 0,
            std::vector<std::uint8_t>{0xC1});
        qoipp::decoder<capture_sink> dec2 = qoipp::decode_begin(capture_sink(&st2), 0);
        QOIPP_CHECK_EC(dec2.append(first.data(), first.size()), qoipp::error::invalid_data);
        QOIPP_CHECK_EQ(st2.calls, static_cast<std::size_t>(0));
        QOIPP_CHECK(st2.bytes.empty());
        QOIPP_CHECK_EC(dec2.status(), qoipp::error::invalid_data);
        const qoipp::result r2 = dec2.end();
        QOIPP_CHECK_EC(r2.ec, qoipp::error::invalid_data);
        QOIPP_CHECK_EQ(r2.size, static_cast<std::uint64_t>(0));
    });

    subtest("streaming end marker rules", [&]() {
        const std::vector<std::uint8_t> chunks = {0x7F};
        const std::vector<std::uint8_t> full = make_stream(1, 1, 3, 0, chunks, true);
        const std::vector<std::uint8_t> base = make_stream(1, 1, 3, 0, chunks, false);
        const std::uint8_t marker[8] = {0, 0, 0, 0, 0, 0, 0, 1};

        for (std::size_t k = 0; k <= 7; ++k) {
            subtest(std::string("short prefix len=") + std::to_string(k), [&]() {
                sink_state st;
                st.bytes.reserve(64);
                qoipp::decoder<capture_sink> dec = qoipp::decode_begin(capture_sink(&st), 0);
                QOIPP_CHECK_EC(dec.append(base.data(), base.size()), qoipp::error::ok);
                if (k > 0) {
                    QOIPP_CHECK_EC(dec.append(marker, k), qoipp::error::ok);
                }
                QOIPP_CHECK_EQ(st.bytes.size(), static_cast<std::size_t>(3));
                const qoipp::result r = dec.end();
                QOIPP_CHECK_EC(r.ec, qoipp::error::truncated);
                QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(3));
                QOIPP_CHECK_EQ(st.bytes.size(), static_cast<std::size_t>(3));
                QOIPP_CHECK_EC(dec.status(), qoipp::error::truncated);
                QOIPP_CHECK(dec.image_desc() != nullptr);
            });
        }
        for (std::size_t i = 0; i < 8; ++i) {
            subtest(std::string("wrong marker byte ") + std::to_string(i), [&]() {
                std::uint8_t bad_marker[8] = {0, 0, 0, 0, 0, 0, 0, 1};
                bad_marker[i] = (bad_marker[i] == 0) ? 2 : 0;
                sink_state st;
                st.bytes.reserve(64);
                qoipp::decoder<capture_sink> dec = qoipp::decode_begin(capture_sink(&st), 0);
                QOIPP_CHECK_EC(dec.append(base.data(), base.size()), qoipp::error::ok);
                const qoipp::error ec = dec.append(bad_marker, i + 1);
                QOIPP_CHECK_EC(ec, qoipp::error::invalid_data);
                QOIPP_CHECK_EC(dec.status(), qoipp::error::invalid_data);
                const std::size_t calls_after = st.calls;
                QOIPP_CHECK_EC(dec.append(nullptr, 0), qoipp::error::invalid_data);
                const qoipp::result r = dec.end();
                QOIPP_CHECK_EC(r.ec, qoipp::error::invalid_data);
                QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(3));
                QOIPP_CHECK_EQ(st.calls, calls_after);
                QOIPP_CHECK_EQ(st.bytes.size(), static_cast<std::size_t>(3));
                QOIPP_CHECK(dec.image_desc() != nullptr);
            });
        }
        {
            // Wrong byte in a short prefix is detected immediately, not as truncated at end.
            sink_state st;
            st.bytes.reserve(64);
            qoipp::decoder<capture_sink> dec = qoipp::decode_begin(capture_sink(&st), 0);
            QOIPP_CHECK_EC(dec.append(base.data(), base.size()), qoipp::error::ok);
            const std::uint8_t short_wrong[3] = {0, 0, 2};
            QOIPP_CHECK_EC(dec.append(short_wrong, 3), qoipp::error::invalid_data);
            const qoipp::result r = dec.end();
            QOIPP_CHECK_EC(r.ec, qoipp::error::invalid_data);
            QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(3));
        }
        {
            // Extra byte after complete marker.
            sink_state st;
            st.bytes.reserve(64);
            qoipp::decoder<capture_sink> dec = qoipp::decode_begin(capture_sink(&st), 0);
            QOIPP_CHECK_EC(dec.append(full.data(), full.size()), qoipp::error::ok);
            QOIPP_CHECK_EQ(st.bytes.size(), static_cast<std::size_t>(3));
            QOIPP_CHECK_EC(dec.status(), qoipp::error::ok);
            QOIPP_CHECK(dec.image_desc() != nullptr);
            const std::uint8_t extra = 0;
            const std::size_t calls_before = st.calls;
            QOIPP_CHECK_EC(dec.append(&extra, 1), qoipp::error::invalid_data);
            QOIPP_CHECK_EQ(st.calls, calls_before);
            QOIPP_CHECK_EC(dec.status(), qoipp::error::invalid_data);
            const qoipp::result r = dec.end();
            QOIPP_CHECK_EC(r.ec, qoipp::error::invalid_data);
            QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(3));

            // Extra byte in same append after marker.
            sink_state st2;
            st2.bytes.reserve(64);
            qoipp::decoder<capture_sink> dec2 = qoipp::decode_begin(capture_sink(&st2), 0);
            std::vector<std::uint8_t> with_extra = full;
            with_extra.push_back(0x00);
            QOIPP_CHECK_EC(dec2.append(with_extra.data(), with_extra.size()), qoipp::error::invalid_data);
            QOIPP_CHECK_EC(dec2.status(), qoipp::error::invalid_data);
            QOIPP_CHECK_EQ(st2.bytes.size(), static_cast<std::size_t>(3));
            const qoipp::result r2 = dec2.end();
            QOIPP_CHECK_EC(r2.ec, qoipp::error::invalid_data);
            QOIPP_CHECK_EQ(r2.size, static_cast<std::uint64_t>(3));
        }
        {
            // Full marker split across appends succeeds.
            sink_state st;
            st.bytes.reserve(64);
            qoipp::decoder<capture_sink> dec = qoipp::decode_begin(capture_sink(&st), 0);
            QOIPP_CHECK_EC(dec.append(base.data(), base.size()), qoipp::error::ok);
            for (std::size_t i = 0; i < 8; ++i) {
                QOIPP_CHECK_EC(dec.append(marker + i, 1), qoipp::error::ok);
            }
            const qoipp::result r = dec.end();
            QOIPP_CHECK_EC(r.ec, qoipp::error::ok);
            QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(3));
            QOIPP_CHECK_EQ(st.bytes.size(), static_cast<std::size_t>(3));
        }
    });

    subtest("truncated chunk payload at end", [&]() {
        {
            const std::vector<std::uint8_t> stream = make_stream(1, 1, 3, 0,
                std::vector<std::uint8_t>{0xFF, 1, 2, 3}, false);
            sink_state st;
            st.bytes.reserve(64);
            qoipp::decoder<capture_sink> dec = qoipp::decode_begin(capture_sink(&st), 0);
            QOIPP_CHECK_EC(dec.append(stream.data(), stream.size()), qoipp::error::ok);
            QOIPP_CHECK_EQ(st.calls, static_cast<std::size_t>(0));
            QOIPP_CHECK(dec.image_desc() != nullptr);
            const qoipp::result r = dec.end();
            QOIPP_CHECK_EC(r.ec, qoipp::error::truncated);
            QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(0));
            QOIPP_CHECK_EQ(st.bytes.size(), static_cast<std::size_t>(0));
            QOIPP_CHECK_EC(dec.status(), qoipp::error::truncated);
            QOIPP_CHECK(dec.image_desc() != nullptr);
        }
        {
            // One pixel decoded, then an incomplete LUMA tag at end.
            const std::vector<std::uint8_t> stream = make_stream(2, 1, 3, 0,
                std::vector<std::uint8_t>{0x7F, 0x80}, false);
            sink_state st;
            st.bytes.reserve(64);
            qoipp::decoder<capture_sink> dec = qoipp::decode_begin(capture_sink(&st), 0);
            QOIPP_CHECK_EC(dec.append(stream.data(), stream.size()), qoipp::error::ok);
            QOIPP_CHECK_EQ(st.bytes.size(), static_cast<std::size_t>(3));
            const qoipp::result r = dec.end();
            QOIPP_CHECK_EC(r.ec, qoipp::error::truncated);
            QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(3));
            QOIPP_CHECK_EQ(st.bytes.size(), static_cast<std::size_t>(3));
        }
    });

    subtest("sink failure in decoder", [&]() {
        const std::vector<std::uint8_t> stream = make_stream(2, 1, 3, 0,
            std::vector<std::uint8_t>{0x7F, 0x40});
        {
            // First write to sink fails.
            sink_state st;
            st.bytes.reserve(64);
            st.fail_on_call = 1;
            qoipp::decoder<capture_sink> dec = qoipp::decode_begin(capture_sink(&st), 0);
            QOIPP_CHECK_EC(dec.append(stream.data(), 15), qoipp::error::sink_error);
            QOIPP_CHECK_EC(dec.status(), qoipp::error::sink_error);
            QOIPP_CHECK_EQ(st.calls, static_cast<std::size_t>(1));
            QOIPP_CHECK_EQ(st.zero_length_calls, static_cast<std::size_t>(0));
            QOIPP_CHECK(st.bytes.empty());
            QOIPP_CHECK(dec.image_desc() != nullptr);
            QOIPP_CHECK_EQ(dec.image_desc()->channels, static_cast<std::uint8_t>(3));
            const qoipp::result r = dec.end();
            QOIPP_CHECK_EC(r.ec, qoipp::error::sink_error);
            QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(0));
            QOIPP_CHECK_EC(dec.append(stream.data(), stream.size()), qoipp::error::sink_error);
            QOIPP_CHECK_EQ(st.calls, static_cast<std::size_t>(1));
        }
        {
            // Sink accepts its first write and rejects the second one.
            const image many = make_image(8, 8, 4, 0, pattern::noise, 33, "8x8 noise");
            const std::vector<std::uint8_t> enc_many = encode_ok(many);
            sink_state st;
            st.bytes.reserve(many.pixels.size() + 64);
            st.fail_on_call = 2;
            qoipp::decoder<capture_sink> dec = qoipp::decode_begin(capture_sink(&st), 0);
            const qoipp::error ec = dec.append(enc_many.data(), enc_many.size());
            QOIPP_CHECK_EC(ec, qoipp::error::sink_error);
            const qoipp::result r = dec.end();
            QOIPP_CHECK_EC(r.ec, qoipp::error::sink_error);
            QOIPP_CHECK_EC(dec.status(), qoipp::error::sink_error);
            QOIPP_CHECK_EQ(st.bytes.size(), static_cast<std::size_t>(r.size));
            QOIPP_CHECK_GT(st.bytes.size(), static_cast<std::size_t>(0));
            QOIPP_CHECK_LT(st.bytes.size(), many.pixels.size());
            QOIPP_CHECK_MSG(is_prefix(st.bytes, many.pixels),
                            "partial sink bytes are not a pixel prefix");
            QOIPP_CHECK_EQ(st.zero_length_calls, static_cast<std::size_t>(0));
            const std::size_t calls_after = st.calls;
            QOIPP_CHECK_EC(dec.append(nullptr, 0), qoipp::error::sink_error);
            const qoipp::result r2 = dec.end();
            QOIPP_CHECK_EC(r2.ec, qoipp::error::sink_error);
            QOIPP_CHECK_EQ(r2.size, r.size);
            QOIPP_CHECK_EQ(st.calls, calls_after);
        }
        {
            // buffer_sink exact capacity and one byte short.
            const image img = make_image(2, 2, 3, 0, pattern::gradient, 31, "2x2");
            const std::vector<std::uint8_t> enc = encode_ok(img);
            const std::vector<std::uint8_t> expected = img.pixels;
            {
                std::vector<std::uint8_t> buf(expected.size());
                qoipp::buffer_sink sink{mutable_buffer(buf)};
                qoipp::decoder<qoipp::buffer_sink> dec = qoipp::decode_begin(sink, 0);
                QOIPP_CHECK_EC(dec.append(enc.data(), enc.size()), qoipp::error::ok);
                const qoipp::result r = dec.end();
                QOIPP_CHECK_EC(r.ec, qoipp::error::ok);
                QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(expected.size()));
                QOIPP_CHECK_MSG(buf == expected, first_difference(expected, buf));
            }
            {
                std::vector<std::uint8_t> buf(expected.size() - 1, 0xEE);
                qoipp::buffer_sink sink{mutable_buffer(buf)};
                qoipp::decoder<qoipp::buffer_sink> dec = qoipp::decode_begin(sink, 0);
                const qoipp::error ec = dec.append(enc.data(), enc.size());
                qoipp::result r;
                if (ec == qoipp::error::ok) {
                    r = dec.end();
                } else {
                    QOIPP_CHECK_EC(ec, qoipp::error::sink_error);
                    r = dec.end();
                }
                QOIPP_CHECK_EC(r.ec, qoipp::error::sink_error);
                QOIPP_CHECK_LE(r.size, static_cast<std::uint64_t>(buf.size()));
                QOIPP_CHECK(std::equal(buf.begin(), buf.begin() + static_cast<std::ptrdiff_t>(r.size), expected.begin()));
                QOIPP_CHECK_EC(dec.status(), qoipp::error::sink_error);
            }
            {
                qoipp::buffer_sink sink{{nullptr, 0}};
                qoipp::decoder<qoipp::buffer_sink> dec = qoipp::decode_begin(sink, 0);
                const qoipp::error ec = dec.append(enc.data(), enc.size());
                QOIPP_CHECK_EC(ec, qoipp::error::sink_error);
                const qoipp::result r = dec.end();
                QOIPP_CHECK_EC(r.ec, qoipp::error::sink_error);
                QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(0));
            }
        }
    });
}

QOIPP_TEST(narrow_size_t_platform) {
#if SIZE_MAX < UINT64_MAX
    const std::uint32_t width = 65536u;
    const std::uint32_t height = 65536u;
    const std::uint64_t pixels = 65536ull * 65536ull;
    const std::uint64_t bound = 22ull + pixels * 4ull;
    QOIPP_CHECK_GT(bound, static_cast<std::uint64_t>(SIZE_MAX));
    const qoipp::result b = qoipp::encode_bound(make_desc(width, height, 3, 0));
    QOIPP_CHECK_EC(b.ec, qoipp::error::ok);
    QOIPP_CHECK_EQ(b.size, bound);

    const std::vector<std::uint8_t> header = make_header(width, height, 3, 0);
    const qoipp::result ds = qoipp::decode_size(view(header), 0);
    QOIPP_CHECK_EC(ds.ec, qoipp::error::ok);
    QOIPP_CHECK_EQ(ds.size, pixels * 3ull);
    QOIPP_CHECK_GT(ds.size, static_cast<std::uint64_t>(SIZE_MAX));
    qoipp::desc peek = make_desc(0, 0, 0, 0);
    QOIPP_CHECK_EC(qoipp::peek_header(view(header), peek), qoipp::error::ok);

    // The capacity check cannot be satisfied on this platform and runs before
    // the input pixel length check.
    const qoipp::result enc = qoipp::encode(make_desc(width, height, 3, 0), {nullptr, 0}, {nullptr, 0});
    QOIPP_CHECK_EC(enc.ec, qoipp::error::buffer_too_small);
    QOIPP_CHECK_EQ(enc.size, static_cast<std::uint64_t>(0));
    qoipp::desc dec_desc = make_desc(0, 0, 0, 0);
    const qoipp::result dec = qoipp::decode(view(header), dec_desc, {nullptr, 0}, 0);
    QOIPP_CHECK_EC(dec.ec, qoipp::error::buffer_too_small);
    QOIPP_CHECK_EQ(dec.size, static_cast<std::uint64_t>(0));
    QOIPP_CHECK_EQ(dec_desc.width, width);
    QOIPP_CHECK_EQ(dec_desc.height, height);
    QOIPP_CHECK_EQ(dec_desc.channels, static_cast<std::uint8_t>(3));
    QOIPP_CHECK_EQ(dec_desc.colorspace, static_cast<std::uint8_t>(0));
#else
    QOIPP_CHECK(true);
#endif
}
