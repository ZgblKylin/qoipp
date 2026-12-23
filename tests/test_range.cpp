#include "test_data.hpp"
#include "test_iterators.hpp"
#include "qoi_reference.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <iterator>
#include <list>
#include <string>
#include <vector>

using namespace qoipp_test;

namespace {

std::vector<std::uint8_t> range_encode_pointer_ok(const image& img) {
    const qoipp::desc d = to_desc(img);
    const qoipp::result bound = qoipp::encode_bound(d);
    QOIPP_CHECK_EC(bound.ec, qoipp::error::ok);
    std::vector<std::uint8_t> out(static_cast<std::size_t>(bound.size));
    const std::uint8_t* first = img.pixels.empty() ? nullptr : img.pixels.data();
    const std::uint8_t* last = first + img.pixels.size();
    const qoipp::range_result<std::uint8_t*> rr = qoipp::encode_range(d, first, last, out.data());
    QOIPP_CHECK_EC(rr.ec, qoipp::error::ok);
    QOIPP_CHECK_LE(rr.size, static_cast<std::uint64_t>(out.size()));
    QOIPP_CHECK(rr.out == out.data() + static_cast<std::ptrdiff_t>(rr.size));
    out.resize(static_cast<std::size_t>(rr.size));
    return out;
}

std::vector<std::uint8_t> range_decode_pointer_ok(const std::vector<std::uint8_t>& encoded,
                                                  unsigned channels,
                                                  qoipp::desc* out_desc = nullptr) {
    const qoipp::result sz = qoipp::decode_size(view(encoded), channels);
    QOIPP_CHECK_EC(sz.ec, qoipp::error::ok);
    std::vector<std::uint8_t> out(static_cast<std::size_t>(sz.size));
    qoipp::desc d = make_desc(0, 0, 0, 0);
    const std::uint8_t* first = encoded.empty() ? nullptr : encoded.data();
    const std::uint8_t* last = first + encoded.size();
    const qoipp::range_result<std::uint8_t*> rr =
        qoipp::decode_range(first, last, out.data(), channels, &d);
    QOIPP_CHECK_EC(rr.ec, qoipp::error::ok);
    QOIPP_CHECK_EQ(rr.size, sz.size);
    QOIPP_CHECK(rr.out == out.data() + static_cast<std::ptrdiff_t>(rr.size));
    out.resize(static_cast<std::size_t>(rr.size));
    if (out_desc) {
        *out_desc = d;
    }
    return out;
}

void check_desc(const qoipp::desc& desc, const qoipp::desc& expected) {
    QOIPP_CHECK_EQ(desc.width, expected.width);
    QOIPP_CHECK_EQ(desc.height, expected.height);
    QOIPP_CHECK_EQ(desc.channels, expected.channels);
    QOIPP_CHECK_EQ(desc.colorspace, expected.colorspace);
}

bool is_prefix(const std::vector<std::uint8_t>& prefix, const std::vector<std::uint8_t>& full) {
    return prefix.size() <= full.size() &&
           std::equal(prefix.begin(), prefix.end(), full.begin());
}

class no_value_output_iterator {
public:
    explicit no_value_output_iterator(std::uint8_t* data = nullptr, std::size_t capacity = 0)
        : data_(data), capacity_(capacity), pos_(0) {}
    no_value_output_iterator& operator*() { return *this; }
    no_value_output_iterator& operator=(std::uint8_t value) {
        if (pos_ < capacity_) {
            data_[pos_] = value;
        }
        ++pos_;
        return *this;
    }
    no_value_output_iterator& operator++() { return *this; }
    no_value_output_iterator& operator++(int) { return *this; }
    std::size_t position() const { return pos_; }

private:
    std::uint8_t* data_;
    std::size_t capacity_;
    std::size_t pos_;
};

class const_value_input_iterator {
public:
    using iterator_category = std::input_iterator_tag;
    using value_type = const std::uint8_t;
    using difference_type = std::ptrdiff_t;
    using pointer = const std::uint8_t*;
    using reference = const std::uint8_t&;

    const_value_input_iterator() : data_(nullptr), pos_(0) {}
    const_value_input_iterator(const std::uint8_t* data, std::size_t pos) : data_(data), pos_(pos) {}
    const std::uint8_t& operator*() const { return data_[pos_]; }
    const_value_input_iterator& operator++() {
        ++pos_;
        return *this;
    }
    const_value_input_iterator operator++(int) {
        const_value_input_iterator copy = *this;
        ++pos_;
        return copy;
    }
    bool operator==(const const_value_input_iterator& other) const { return pos_ == other.pos_; }
    bool operator!=(const const_value_input_iterator& other) const { return pos_ != other.pos_; }

private:
    const std::uint8_t* data_;
    std::size_t pos_;
};

} // namespace

QOIPP_TEST(range_pointer_paths) {
    const std::vector<image> images = differential_images();
    for (std::size_t i = 0; i < images.size(); ++i) {
        const image& img = images[i];
        subtest(img.name, [&]() {
            const std::vector<std::uint8_t> expected_encoded = encode_ok(img);
            const std::vector<std::uint8_t> encoded = range_encode_pointer_ok(img);
            QOIPP_CHECK_MSG(encoded == expected_encoded, first_difference(expected_encoded, encoded));

            // Non-const byte pointer input is accepted and treated as read-only.
            std::vector<std::uint8_t> mutable_pixels = img.pixels;
            const qoipp::desc d = to_desc(img);
            const qoipp::result bound = qoipp::encode_bound(d);
            std::vector<std::uint8_t> out_mut(static_cast<std::size_t>(bound.size));
            qoipp::range_result<std::uint8_t*> rr = qoipp::encode_range(
                d, mutable_pixels.data(), mutable_pixels.data() + mutable_pixels.size(), out_mut.data());
            QOIPP_CHECK_EC(rr.ec, qoipp::error::ok);
            QOIPP_CHECK_EQ(rr.size, static_cast<std::uint64_t>(expected_encoded.size()));
            out_mut.resize(static_cast<std::size_t>(rr.size));
            QOIPP_CHECK(out_mut == expected_encoded);

            const unsigned modes[3] = {0u, 3u, 4u};
            for (int m = 0; m < 3; ++m) {
                const unsigned channels = modes[m];
                subtest(std::string("channels=") + std::to_string(channels), [&]() {
                    qoipp::desc desc = make_desc(0, 0, 0, 0);
                    const std::vector<std::uint8_t> pixels =
                        range_decode_pointer_ok(encoded, channels, &desc);
                    qoipp::desc expected_desc = make_desc(0, 0, 0, 0);
                    const std::vector<std::uint8_t> expected_pixels =
                        decode_ok(encoded, channels, &expected_desc);
                    QOIPP_CHECK_MSG(pixels == expected_pixels, first_difference(expected_pixels, pixels));
                    check_desc(desc, expected_desc);
                    QOIPP_CHECK_EQ(desc.channels, img.channels);

                    // A null image pointer is allowed.
                    const qoipp::result sz = qoipp::decode_size(view(encoded), channels);
                    std::vector<std::uint8_t> out(static_cast<std::size_t>(sz.size));
                    const std::uint8_t* first = encoded.data();
                    const std::uint8_t* last = first + encoded.size();
                    qoipp::range_result<std::uint8_t*> no_desc =
                        qoipp::decode_range(first, last, out.data(), channels, nullptr);
                    QOIPP_CHECK_EC(no_desc.ec, qoipp::error::ok);
                    QOIPP_CHECK_EQ(no_desc.size, sz.size);
                    QOIPP_CHECK(out == expected_pixels);
                });
            }
        });
    }
}

QOIPP_TEST(range_vector_iterators) {
    const std::vector<image> images = differential_images();
    for (std::size_t i = 0; i < images.size(); ++i) {
        const image& img = images[i];
        subtest(img.name, [&]() {
            const std::vector<std::uint8_t> expected_encoded = encode_ok(img);
            const qoipp::desc d = to_desc(img);
            const qoipp::result bound = qoipp::encode_bound(d);
            std::vector<std::uint8_t> pixels_copy = img.pixels;
            std::vector<std::uint8_t> out(static_cast<std::size_t>(bound.size));
            const qoipp::range_result<std::vector<std::uint8_t>::iterator> rr =
                qoipp::encode_range(d, pixels_copy.begin(), pixels_copy.end(), out.begin());
            QOIPP_CHECK_EC(rr.ec, qoipp::error::ok);
            QOIPP_CHECK_EQ(rr.size, static_cast<std::uint64_t>(expected_encoded.size()));
            QOIPP_CHECK(rr.out == out.begin() + static_cast<std::ptrdiff_t>(rr.size));
            out.resize(static_cast<std::size_t>(rr.size));
            QOIPP_CHECK_MSG(out == expected_encoded, first_difference(expected_encoded, out));

            const unsigned modes[3] = {0u, 3u, 4u};
            for (int m = 0; m < 3; ++m) {
                const unsigned channels = modes[m];
                subtest(std::string("channels=") + std::to_string(channels), [&]() {
                    const qoipp::result sz = qoipp::decode_size(view(expected_encoded), channels);
                    QOIPP_CHECK_EC(sz.ec, qoipp::error::ok);
                    std::vector<std::uint8_t> decoded(static_cast<std::size_t>(sz.size));
                    std::vector<std::uint8_t> encoded_copy = expected_encoded;
                    qoipp::desc desc = make_desc(0, 0, 0, 0);
                    const qoipp::range_result<std::vector<std::uint8_t>::iterator> dr =
                        qoipp::decode_range(encoded_copy.begin(), encoded_copy.end(),
                                            decoded.begin(), channels, &desc);
                    QOIPP_CHECK_EC(dr.ec, qoipp::error::ok);
                    QOIPP_CHECK_EQ(dr.size, sz.size);
                    QOIPP_CHECK(dr.out == decoded.begin() + static_cast<std::ptrdiff_t>(dr.size));
                    decoded.resize(static_cast<std::size_t>(dr.size));
                    qoipp::desc expected_desc = make_desc(0, 0, 0, 0);
                    const std::vector<std::uint8_t> expected_pixels =
                        decode_ok(expected_encoded, channels, &expected_desc);
                    QOIPP_CHECK_MSG(decoded == expected_pixels, first_difference(expected_pixels, decoded));
                    check_desc(desc, expected_desc);
                    QOIPP_CHECK_EQ(desc.channels, img.channels);

                    // const_iterator input on a vector also satisfies the input iterator rules.
                    const std::vector<std::uint8_t>& const_encoded = expected_encoded;
                    std::vector<std::uint8_t> decoded2(static_cast<std::size_t>(sz.size));
                    qoipp::desc desc2 = make_desc(0, 0, 0, 0);
                    const qoipp::range_result<std::vector<std::uint8_t>::iterator> dr2 =
                        qoipp::decode_range(const_encoded.begin(), const_encoded.end(),
                                            decoded2.begin(), channels, &desc2);
                    QOIPP_CHECK_EC(dr2.ec, qoipp::error::ok);
                    decoded2.resize(static_cast<std::size_t>(dr2.size));
                    QOIPP_CHECK(decoded2 == expected_pixels);
                });
            }
        });
    }
}

QOIPP_TEST(range_deque_and_list_iterators) {
    const std::vector<image> images = differential_images();
    for (std::size_t i = 0; i < images.size(); ++i) {
        const image& img = images[i];
        subtest(img.name, [&]() {
            const std::vector<std::uint8_t> expected_encoded = encode_ok(img);
            const qoipp::desc d = to_desc(img);
            const qoipp::result bound = qoipp::encode_bound(d);

            std::deque<std::uint8_t> pixels(img.pixels.begin(), img.pixels.end());
            std::deque<std::uint8_t> out(static_cast<std::size_t>(bound.size));
            const qoipp::range_result<std::deque<std::uint8_t>::iterator> rr =
                qoipp::encode_range(d, pixels.begin(), pixels.end(), out.begin());
            QOIPP_CHECK_EC(rr.ec, qoipp::error::ok);
            QOIPP_CHECK_EQ(rr.size, static_cast<std::uint64_t>(expected_encoded.size()));
            QOIPP_CHECK(rr.out == out.begin() + static_cast<std::ptrdiff_t>(rr.size));
            const std::vector<std::uint8_t> out_bytes(out.begin(),
                out.begin() + static_cast<std::ptrdiff_t>(rr.size));
            QOIPP_CHECK_MSG(out_bytes == expected_encoded, first_difference(expected_encoded, out_bytes));

            std::list<std::uint8_t> pixel_list(img.pixels.begin(), img.pixels.end());
            std::vector<std::uint8_t> out_list(static_cast<std::size_t>(bound.size));
            const qoipp::range_result<std::uint8_t*> lr =
                qoipp::encode_range(d, pixel_list.begin(), pixel_list.end(), out_list.data());
            QOIPP_CHECK_EC(lr.ec, qoipp::error::ok);
            QOIPP_CHECK_EQ(lr.size, static_cast<std::uint64_t>(expected_encoded.size()));
            out_list.resize(static_cast<std::size_t>(lr.size));
            QOIPP_CHECK_MSG(out_list == expected_encoded, first_difference(expected_encoded, out_list));

            const unsigned modes[3] = {0u, 3u, 4u};
            for (int m = 0; m < 3; ++m) {
                const unsigned channels = modes[m];
                subtest(std::string("channels=") + std::to_string(channels), [&]() {
                    const qoipp::result sz = qoipp::decode_size(view(expected_encoded), channels);
                    QOIPP_CHECK_EC(sz.ec, qoipp::error::ok);
                    qoipp::desc expected_desc = make_desc(0, 0, 0, 0);
                    const std::vector<std::uint8_t> expected_pixels =
                        decode_ok(expected_encoded, channels, &expected_desc);

                    std::deque<std::uint8_t> enc_deque(expected_encoded.begin(), expected_encoded.end());
                    std::deque<std::uint8_t> decoded(static_cast<std::size_t>(sz.size));
                    qoipp::desc desc = make_desc(0, 0, 0, 0);
                    const qoipp::range_result<std::deque<std::uint8_t>::iterator> dr =
                        qoipp::decode_range(enc_deque.begin(), enc_deque.end(),
                                            decoded.begin(), channels, &desc);
                    QOIPP_CHECK_EC(dr.ec, qoipp::error::ok);
                    QOIPP_CHECK_EQ(dr.size, sz.size);
                    QOIPP_CHECK(dr.out == decoded.begin() + static_cast<std::ptrdiff_t>(dr.size));
                    const std::vector<std::uint8_t> decoded_bytes(decoded.begin(),
                        decoded.begin() + static_cast<std::ptrdiff_t>(dr.size));
                    QOIPP_CHECK_MSG(decoded_bytes == expected_pixels,
                                    first_difference(expected_pixels, decoded_bytes));
                    check_desc(desc, expected_desc);

                    std::list<std::uint8_t> enc_list(expected_encoded.begin(), expected_encoded.end());
                    std::vector<std::uint8_t> decoded2(static_cast<std::size_t>(sz.size));
                    qoipp::desc desc2 = make_desc(0, 0, 0, 0);
                    const qoipp::range_result<std::uint8_t*> dr2 =
                        qoipp::decode_range(enc_list.begin(), enc_list.end(),
                                            decoded2.data(), channels, &desc2);
                    QOIPP_CHECK_EC(dr2.ec, qoipp::error::ok);
                    decoded2.resize(static_cast<std::size_t>(dr2.size));
                    QOIPP_CHECK_MSG(decoded2 == expected_pixels,
                                    first_difference(expected_pixels, decoded2));
                    check_desc(desc2, expected_desc);
                });
            }
        });
    }
}

QOIPP_TEST(range_back_insert_iterator) {
    const std::vector<image> images = differential_images();
    for (std::size_t i = 0; i < images.size(); ++i) {
        const image& img = images[i];
        subtest(img.name, [&]() {
            const std::vector<std::uint8_t> expected_encoded = encode_ok(img);
            const qoipp::desc d = to_desc(img);
            std::vector<std::uint8_t> out;
            const qoipp::range_result<std::back_insert_iterator<std::vector<std::uint8_t> > > rr =
                qoipp::encode_range(d, img.pixels.begin(), img.pixels.end(),
                                    std::back_inserter(out));
            QOIPP_CHECK_EC(rr.ec, qoipp::error::ok);
            QOIPP_CHECK_EQ(rr.size, static_cast<std::uint64_t>(expected_encoded.size()));
            QOIPP_CHECK_EQ(out.size(), expected_encoded.size());
            QOIPP_CHECK_MSG(out == expected_encoded, first_difference(expected_encoded, out));

            const unsigned modes[3] = {0u, 3u, 4u};
            for (int m = 0; m < 3; ++m) {
                const unsigned channels = modes[m];
                subtest(std::string("channels=") + std::to_string(channels), [&]() {
                    qoipp::desc expected_desc = make_desc(0, 0, 0, 0);
                    const std::vector<std::uint8_t> expected_pixels =
                        decode_ok(expected_encoded, channels, &expected_desc);
                    std::vector<std::uint8_t> decoded;
                    qoipp::desc desc = make_desc(0, 0, 0, 0);
                    const qoipp::range_result<std::back_insert_iterator<std::vector<std::uint8_t> > > dr =
                        qoipp::decode_range(expected_encoded.begin(), expected_encoded.end(),
                                            std::back_inserter(decoded), channels, &desc);
                    QOIPP_CHECK_EC(dr.ec, qoipp::error::ok);
                    QOIPP_CHECK_EQ(dr.size, static_cast<std::uint64_t>(expected_pixels.size()));
                    QOIPP_CHECK(decoded == expected_pixels);
                    check_desc(desc, expected_desc);
                    QOIPP_CHECK_EQ(desc.channels, img.channels);
                });
            }
        });
    }

    // back_insert_iterator for a non-contiguous container.
    const image img = make_image(4, 4, 3, 0, pattern::checker, 5, "4x4");
    const std::vector<std::uint8_t> encoded = encode_ok(img);
    std::deque<std::uint8_t> out_deque;
    const qoipp::range_result<std::back_insert_iterator<std::deque<std::uint8_t> > > rr =
        qoipp::encode_range(to_desc(img), img.pixels.begin(), img.pixels.end(),
                            std::back_inserter(out_deque));
    QOIPP_CHECK_EC(rr.ec, qoipp::error::ok);
    const std::vector<std::uint8_t> bytes(out_deque.begin(), out_deque.end());
    QOIPP_CHECK(bytes == encoded);

    std::list<std::uint8_t> out_list;
    const qoipp::range_result<std::back_insert_iterator<std::list<std::uint8_t> > > dr =
        qoipp::decode_range(encoded.begin(), encoded.end(), std::back_inserter(out_list), 0);
    QOIPP_CHECK_EC(dr.ec, qoipp::error::ok);
    const std::vector<std::uint8_t> pixels(out_list.begin(), out_list.end());
    QOIPP_CHECK(pixels == img.pixels);
}

QOIPP_TEST(range_single_pass_input) {
    subtest("shared position detector self-check", [&]() {
        const std::vector<std::uint8_t> data = {1, 2, 3, 4, 5};
        single_pass_source probe(data);
        single_pass_iterator begin = probe.begin();
        single_pass_iterator end = probe.end();
        single_pass_iterator copy = begin;
        const std::ptrdiff_t distance = std::distance(copy, end);
        QOIPP_CHECK_EQ(distance, static_cast<std::ptrdiff_t>(data.size()));
        QOIPP_CHECK_EQ(probe.pos, data.size());
        QOIPP_CHECK(begin == end);
    });

    const image img = make_image(8, 8, 4, 0, pattern::boundary, 91, "8x8 boundary rgba");
    const std::vector<std::uint8_t> expected_encoded = encode_ok(img);
    const std::vector<std::uint8_t> expected_pixels = decode_ok(expected_encoded, 0);

    subtest("encode_range single-pass input", [&]() {
        single_pass_source src(img.pixels);
        const qoipp::result bound = qoipp::encode_bound(to_desc(img));
        std::vector<std::uint8_t> out(static_cast<std::size_t>(bound.size));
        const qoipp::range_result<std::uint8_t*> rr =
            qoipp::encode_range(to_desc(img), src.begin(), src.end(), out.data());
        QOIPP_CHECK_EC(rr.ec, qoipp::error::ok);
        QOIPP_CHECK_EQ(rr.size, static_cast<std::uint64_t>(expected_encoded.size()));
        QOIPP_CHECK_EQ(src.pos, img.pixels.size());
        out.resize(static_cast<std::size_t>(rr.size));
        QOIPP_CHECK_MSG(out == expected_encoded, first_difference(expected_encoded, out));
    });

    subtest("decode_range single-pass input", [&]() {
        for (unsigned channels = 0; channels <= 4; channels += (channels == 0 ? 3u : 1u)) {
            if (channels == 1 || channels == 2) continue;
            subtest(std::string("channels=") + std::to_string(channels), [&]() {
                qoipp::desc expected_desc = make_desc(0, 0, 0, 0);
                const std::vector<std::uint8_t> expected =
                    decode_ok(expected_encoded, channels, &expected_desc);
                single_pass_source src(expected_encoded);
                std::vector<std::uint8_t> out(expected.size());
                qoipp::desc desc = make_desc(0, 0, 0, 0);
                const qoipp::range_result<std::uint8_t*> rr =
                    qoipp::decode_range(src.begin(), src.end(), out.data(), channels, &desc);
                QOIPP_CHECK_EC(rr.ec, qoipp::error::ok);
                QOIPP_CHECK_EQ(rr.size, static_cast<std::uint64_t>(expected.size()));
                QOIPP_CHECK_EQ(src.pos, expected_encoded.size());
                QOIPP_CHECK(out == expected);
                check_desc(desc, expected_desc);
            });
        }
    });

    subtest("encode_range single-pass wrong sizes", [&]() {
        const qoipp::desc d = make_desc(2, 2, 3, 0);
        const std::vector<std::uint8_t> pixels = img.pixels;  // 2x2x3 uses first 12 bytes
        image valid;
        valid.width = 2;
        valid.height = 2;
        valid.channels = 3;
        valid.colorspace = 0;
        valid.pixels.assign(pixels.begin(), pixels.begin() + 12);
        const std::vector<std::uint8_t> valid_encoding = encode_ok(valid);
        {
            std::vector<std::uint8_t> short_pixels(pixels.begin(), pixels.begin() + 11);
            single_pass_source src(short_pixels);
            std::vector<std::uint8_t> out(128, 0xEE);
            const qoipp::range_result<std::uint8_t*> rr =
                qoipp::encode_range(d, src.begin(), src.end(), out.data());
            QOIPP_CHECK_EC(rr.ec, qoipp::error::wrong_size);
            QOIPP_CHECK(rr.out == out.data() + static_cast<std::ptrdiff_t>(rr.size));
            QOIPP_CHECK_LE(rr.size, static_cast<std::uint64_t>(out.size()));
            QOIPP_CHECK_EQ(src.pos, short_pixels.size());
            const std::vector<std::uint8_t> partial(out.begin(),
                out.begin() + static_cast<std::ptrdiff_t>(rr.size));
            QOIPP_CHECK(is_prefix(partial, valid_encoding));
        }
        {
            std::vector<std::uint8_t> long_pixels(pixels.begin(), pixels.begin() + 12);
            long_pixels.push_back(0xAA);
            single_pass_source src(long_pixels);
            std::vector<std::uint8_t> out(128, 0xEE);
            const qoipp::range_result<std::uint8_t*> rr =
                qoipp::encode_range(d, src.begin(), src.end(), out.data());
            QOIPP_CHECK_EC(rr.ec, qoipp::error::wrong_size);
            QOIPP_CHECK(rr.out == out.data() + static_cast<std::ptrdiff_t>(rr.size));
            QOIPP_CHECK_GE(src.pos, static_cast<std::size_t>(12));
            const std::vector<std::uint8_t> partial(out.begin(),
                out.begin() + static_cast<std::ptrdiff_t>(rr.size));
            QOIPP_CHECK(is_prefix(partial, valid_encoding));
        }
    });
}

QOIPP_TEST(range_custom_iterators) {
    const image img = make_image(4, 4, 3, 0, pattern::boundary, 95, "4x4 boundary rgb");
    const std::vector<std::uint8_t> encoded = encode_ok(img);
    const qoipp::desc expected_desc = to_desc(img);

    subtest("fixed_output_iterator with byte value_type", [&]() {
        const qoipp::result bound = qoipp::encode_bound(to_desc(img));
        std::vector<std::uint8_t> storage(static_cast<std::size_t>(bound.size));
        fixed_output_iterator out(storage.data(), storage.size());
        const qoipp::range_result<fixed_output_iterator> rr =
            qoipp::encode_range(to_desc(img), img.pixels.begin(), img.pixels.end(), out);
        QOIPP_CHECK_EC(rr.ec, qoipp::error::ok);
        QOIPP_CHECK_EQ(rr.size, static_cast<std::uint64_t>(encoded.size()));
        QOIPP_CHECK_EQ(rr.out.position(), encoded.size());
        QOIPP_CHECK_EQ(out.position(), encoded.size());
        storage.resize(static_cast<std::size_t>(rr.size));
        QOIPP_CHECK(storage == encoded);

        std::vector<std::uint8_t> pixels(img.pixels.size());
        fixed_output_iterator pixel_out(pixels.data(), pixels.size());
        qoipp::desc desc = make_desc(0, 0, 0, 0);
        const qoipp::range_result<fixed_output_iterator> dr =
            qoipp::decode_range(encoded.begin(), encoded.end(), pixel_out, 0, &desc);
        QOIPP_CHECK_EC(dr.ec, qoipp::error::ok);
        QOIPP_CHECK_EQ(dr.size, static_cast<std::uint64_t>(img.pixels.size()));
        QOIPP_CHECK_EQ(dr.out.position(), img.pixels.size());
        QOIPP_CHECK_EQ(pixel_out.position(), img.pixels.size());
        QOIPP_CHECK(pixels == img.pixels);
        check_desc(desc, expected_desc);
    });

    subtest("output iterator without value_type", [&]() {
        const qoipp::result bound = qoipp::encode_bound(to_desc(img));
        std::vector<std::uint8_t> storage(static_cast<std::size_t>(bound.size));
        no_value_output_iterator out(storage.data(), storage.size());
        const qoipp::range_result<no_value_output_iterator> rr =
            qoipp::encode_range(to_desc(img), img.pixels.begin(), img.pixels.end(), out);
        QOIPP_CHECK_EC(rr.ec, qoipp::error::ok);
        QOIPP_CHECK_EQ(rr.size, static_cast<std::uint64_t>(encoded.size()));
        QOIPP_CHECK_EQ(rr.out.position(), encoded.size());
        QOIPP_CHECK(std::equal(encoded.begin(), encoded.end(), storage.begin()));

        std::vector<std::uint8_t> pixels(img.pixels.size());
        no_value_output_iterator pixel_out(pixels.data(), pixels.size());
        const qoipp::range_result<no_value_output_iterator> dr =
            qoipp::decode_range(encoded.begin(), encoded.end(), pixel_out, 0);
        QOIPP_CHECK_EC(dr.ec, qoipp::error::ok);
        QOIPP_CHECK_EQ(dr.out.position(), img.pixels.size());
        QOIPP_CHECK(pixels == img.pixels);
    });

    subtest("input iterator with const-qualified value_type", [&]() {
        const_value_input_iterator first(img.pixels.data(), 0);
        const_value_input_iterator last(img.pixels.data(), img.pixels.size());
        const qoipp::result bound = qoipp::encode_bound(to_desc(img));
        std::vector<std::uint8_t> out(static_cast<std::size_t>(bound.size));
        const qoipp::range_result<std::uint8_t*> rr =
            qoipp::encode_range(to_desc(img), first, last, out.data());
        QOIPP_CHECK_EC(rr.ec, qoipp::error::ok);
        QOIPP_CHECK_EQ(rr.size, static_cast<std::uint64_t>(encoded.size()));
        out.resize(static_cast<std::size_t>(rr.size));
        QOIPP_CHECK(out == encoded);

        const_value_input_iterator efirst(encoded.data(), 0);
        const_value_input_iterator elast(encoded.data(), encoded.size());
        std::vector<std::uint8_t> pixels(img.pixels.size());
        qoipp::desc desc = make_desc(0, 0, 0, 0);
        const qoipp::range_result<std::uint8_t*> dr =
            qoipp::decode_range(efirst, elast, pixels.data(), 0, &desc);
        QOIPP_CHECK_EC(dr.ec, qoipp::error::ok);
        QOIPP_CHECK_EQ(dr.size, static_cast<std::uint64_t>(img.pixels.size()));
        QOIPP_CHECK(pixels == img.pixels);
        check_desc(desc, expected_desc);
    });
}

QOIPP_TEST(range_error_priorities) {
    const image img = make_image(2, 2, 3, 0, pattern::boundary, 101, "2x2 boundary rgb");
    const std::vector<std::uint8_t> encoded = encode_ok(img);
    const qoipp::desc d = to_desc(img);
    const std::uint8_t* px_first = img.pixels.data();
    const std::uint8_t* px_last = px_first + img.pixels.size();
    const std::uint8_t* enc_first = encoded.data();
    const std::uint8_t* enc_last = enc_first + encoded.size();

    subtest("encode_range argument and overflow priority", [&]() {
        std::vector<std::uint8_t> out(128, 0xEE);
        qoipp::desc bad = d;
        bad.width = 0;
        qoipp::range_result<std::uint8_t*> rr =
            qoipp::encode_range(bad, px_first, px_last, out.data());
        QOIPP_CHECK_EC(rr.ec, qoipp::error::invalid_argument);
        QOIPP_CHECK_EQ(rr.size, static_cast<std::uint64_t>(0));
        QOIPP_CHECK(rr.out == out.data());
        bad = d;
        bad.channels = 2;
        rr = qoipp::encode_range(bad, px_first, px_last, out.data());
        QOIPP_CHECK_EC(rr.ec, qoipp::error::invalid_argument);
        QOIPP_CHECK(rr.out == out.data());
        bad = d;
        bad.colorspace = 2;
        rr = qoipp::encode_range(bad, px_first, px_last, out.data());
        QOIPP_CHECK_EC(rr.ec, qoipp::error::invalid_argument);

        const qoipp::desc big = make_desc(0xFFFFFFFFu, 1100000000u, 3, 0);
        rr = qoipp::encode_range(big, px_first, px_last, out.data());
        QOIPP_CHECK_EC(rr.ec, qoipp::error::size_overflow);
        QOIPP_CHECK_EQ(rr.size, static_cast<std::uint64_t>(0));
        QOIPP_CHECK(rr.out == out.data());
        // Overflow is checked before the input pixel length.
        rr = qoipp::encode_range(big, px_first, px_first, out.data());
        QOIPP_CHECK_EC(rr.ec, qoipp::error::size_overflow);
        QOIPP_CHECK_EQ(rr.size, static_cast<std::uint64_t>(0));
        QOIPP_CHECK(rr.out == out.data());
        // Invalid descriptor still wins.
        qoipp::desc bad_big = big;
        bad_big.channels = 2;
        rr = qoipp::encode_range(bad_big, px_first, px_last, out.data());
        QOIPP_CHECK_EC(rr.ec, qoipp::error::invalid_argument);
    });

    subtest("encode_range wrong_size checks input before writing", [&]() {
        std::vector<std::uint8_t> out(128, 0xEE);
        for (std::ptrdiff_t len : {static_cast<std::ptrdiff_t>(11), static_cast<std::ptrdiff_t>(13)}) {
            qoipp::range_result<std::uint8_t*> rr =
                qoipp::encode_range(d, px_first, px_first + len, out.data());
            QOIPP_CHECK_EC(rr.ec, qoipp::error::wrong_size);
            QOIPP_CHECK_EQ(rr.size, static_cast<std::uint64_t>(0));
            QOIPP_CHECK(rr.out == out.data());
            std::vector<std::uint8_t> input(static_cast<std::size_t>(len), 0);
            std::vector<std::uint8_t> vout(128, 0xEE);
            qoipp::range_result<std::vector<std::uint8_t>::iterator> vr =
                qoipp::encode_range(d, input.begin(), input.end(), vout.begin());
            QOIPP_CHECK_EC(vr.ec, qoipp::error::wrong_size);
            QOIPP_CHECK_EQ(vr.size, static_cast<std::uint64_t>(0));
            QOIPP_CHECK(vr.out == vout.begin());
            std::deque<std::uint8_t> dinput(input.begin(), input.end());
            std::vector<std::uint8_t> dout(128, 0xEE);
            qoipp::range_result<std::vector<std::uint8_t>::iterator> dr =
                qoipp::encode_range(d, dinput.begin(), dinput.end(), dout.begin());
            QOIPP_CHECK_EC(dr.ec, qoipp::error::wrong_size);
            QOIPP_CHECK_EQ(dr.size, static_cast<std::uint64_t>(0));
            QOIPP_CHECK(dr.out == dout.begin());
        }
        // Empty input is wrong_size, not invalid_argument.
        qoipp::range_result<std::uint8_t*> empty =
            qoipp::encode_range(d, px_first, px_first, out.data());
        QOIPP_CHECK_EC(empty.ec, qoipp::error::wrong_size);
        QOIPP_CHECK(empty.out == out.data());
    });

    subtest("decode_range argument/header/overflow order", [&]() {
        std::vector<std::uint8_t> out(64, 0xEE);
        qoipp::desc image = make_desc(0, 0, 0, 0);
        for (unsigned channels : {1u, 2u, 5u, 100u}) {
            qoipp::range_result<std::uint8_t*> rr =
                qoipp::decode_range(enc_first, enc_last, out.data(), channels, &image);
            QOIPP_CHECK_EC(rr.ec, qoipp::error::invalid_argument);
            QOIPP_CHECK_EQ(rr.size, static_cast<std::uint64_t>(0));
            QOIPP_CHECK(rr.out == out.data());
            rr = qoipp::decode_range(enc_first, enc_first, out.data(), channels, &image);
            QOIPP_CHECK_EC(rr.ec, qoipp::error::invalid_argument);
        }

        // Empty input range is truncated, not invalid_argument.
        qoipp::range_result<std::uint8_t*> rr =
            qoipp::decode_range(enc_first, enc_first, out.data(), 0, &image);
        QOIPP_CHECK_EC(rr.ec, qoipp::error::truncated);
        QOIPP_CHECK_EQ(rr.size, static_cast<std::uint64_t>(0));
        QOIPP_CHECK(rr.out == out.data());
        const std::uint8_t* null_ptr = nullptr;
        rr = qoipp::decode_range(null_ptr, null_ptr, out.data(), 0, &image);
        QOIPP_CHECK_EC(rr.ec, qoipp::error::truncated);

        std::vector<std::uint8_t> short_header(encoded.begin(), encoded.begin() + 13);
        rr = qoipp::decode_range(short_header.begin(), short_header.end(), out.data(), 0, &image);
        QOIPP_CHECK_EC(rr.ec, qoipp::error::truncated);
        QOIPP_CHECK_EQ(rr.size, static_cast<std::uint64_t>(0));

        std::vector<std::uint8_t> bad_magic = encoded;
        bad_magic[0] = static_cast<std::uint8_t>('x');
        rr = qoipp::decode_range(bad_magic.begin(), bad_magic.end(), out.data(), 0, &image);
        QOIPP_CHECK_EC(rr.ec, qoipp::error::invalid_header);
        QOIPP_CHECK_EQ(rr.size, static_cast<std::uint64_t>(0));
        QOIPP_CHECK(rr.out == out.data());

        // Output size overflow after a valid header fills image with original channels.
        const std::vector<std::uint8_t> huge3 = make_header(0xFFFFFFFFu, 1100000000u, 3, 1);
        image = make_desc(0, 0, 0, 0);
        rr = qoipp::decode_range(huge3.begin(), huge3.end(), out.data(), 4, &image);
        QOIPP_CHECK_EC(rr.ec, qoipp::error::size_overflow);
        QOIPP_CHECK_EQ(rr.size, static_cast<std::uint64_t>(0));
        QOIPP_CHECK(rr.out == out.data());
        QOIPP_CHECK_EQ(image.width, static_cast<std::uint32_t>(0xFFFFFFFFu));
        QOIPP_CHECK_EQ(image.height, static_cast<std::uint32_t>(1100000000u));
        QOIPP_CHECK_EQ(image.channels, static_cast<std::uint8_t>(3));
        QOIPP_CHECK_EQ(image.colorspace, static_cast<std::uint8_t>(1));

        // image may be null; overflow still reported.
        rr = qoipp::decode_range(huge3.begin(), huge3.end(), out.data(), 4, nullptr);
        QOIPP_CHECK_EC(rr.ec, qoipp::error::size_overflow);

        // With 3 channels the byte count fits; there is no capacity check, so the
        // header-only input fails later as truncated.
        image = make_desc(0, 0, 0, 0);
        rr = qoipp::decode_range(huge3.begin(), huge3.end(), out.data(), 3, &image);
        QOIPP_CHECK_EC(rr.ec, qoipp::error::truncated);
        QOIPP_CHECK_EQ(rr.size, static_cast<std::uint64_t>(0));
        QOIPP_CHECK_EQ(image.width, static_cast<std::uint32_t>(0xFFFFFFFFu));
        QOIPP_CHECK_EQ(image.channels, static_cast<std::uint8_t>(3));
    });

    subtest("decode_range content failures and result positions", [&]() {
        const std::vector<std::uint8_t> run_overrun = make_stream(2, 1, 3, 0,
            std::vector<std::uint8_t>{0x7F, 0xC1});
        std::vector<std::uint8_t> out(64, 0xEE);
        qoipp::desc image = make_desc(0, 0, 0, 0);
        qoipp::range_result<std::uint8_t*> rr =
            qoipp::decode_range(run_overrun.begin(), run_overrun.end(), out.data(), 0, &image);
        QOIPP_CHECK_EC(rr.ec, qoipp::error::invalid_data);
        QOIPP_CHECK_EQ(rr.size, static_cast<std::uint64_t>(3));
        QOIPP_CHECK(rr.out == out.data() + 3);
        QOIPP_CHECK_EQ(image.width, static_cast<std::uint32_t>(2));
        QOIPP_CHECK_EQ(image.channels, static_cast<std::uint8_t>(3));

        // Forced channels do not modify image.channels, and image retains the header desc.
        image = make_desc(0, 0, 0, 0);
        rr = qoipp::decode_range(run_overrun.begin(), run_overrun.end(), out.data(), 4, &image);
        QOIPP_CHECK_EC(rr.ec, qoipp::error::invalid_data);
        QOIPP_CHECK_EQ(rr.size, static_cast<std::uint64_t>(4));
        QOIPP_CHECK(rr.out == out.data() + 4);
        QOIPP_CHECK_EQ(image.channels, static_cast<std::uint8_t>(3));

        // End marker rules through the range entry point.
        const std::vector<std::uint8_t> base = make_stream(1, 1, 3, 0,
            std::vector<std::uint8_t>{0x7F}, false);
        const std::vector<std::uint8_t> full = make_stream(1, 1, 3, 0,
            std::vector<std::uint8_t>{0x7F}, true);
        // Missing marker.
        image = make_desc(0, 0, 0, 0);
        rr = qoipp::decode_range(base.begin(), base.end(), out.data(), 0, &image);
        QOIPP_CHECK_EC(rr.ec, qoipp::error::truncated);
        QOIPP_CHECK_EQ(rr.size, static_cast<std::uint64_t>(3));
        QOIPP_CHECK(rr.out == out.data() + 3);
        QOIPP_CHECK_EQ(image.channels, static_cast<std::uint8_t>(3));
        // Wrong marker byte.
        std::vector<std::uint8_t> bad_marker = full;
        QOIPP_CHECK(!bad_marker.empty());
        bad_marker.back() = 0;
        rr = qoipp::decode_range(bad_marker.begin(), bad_marker.end(), out.data(), 0, &image);
        QOIPP_CHECK_EC(rr.ec, qoipp::error::invalid_data);
        QOIPP_CHECK_EQ(rr.size, static_cast<std::uint64_t>(3));
        QOIPP_CHECK(rr.out == out.data() + 3);
        // Extra data after marker.
        std::vector<std::uint8_t> extra = full;
        extra.push_back(1);
        rr = qoipp::decode_range(extra.begin(), extra.end(), out.data(), 0, &image);
        QOIPP_CHECK_EC(rr.ec, qoipp::error::invalid_data);
        QOIPP_CHECK_EQ(rr.size, static_cast<std::uint64_t>(3));
        QOIPP_CHECK(rr.out == out.data() + 3);
        // Complete stream succeeds.
        image = make_desc(0, 0, 0, 0);
        rr = qoipp::decode_range(full.begin(), full.end(), out.data(), 0, &image);
        QOIPP_CHECK_EC(rr.ec, qoipp::error::ok);
        QOIPP_CHECK_EQ(rr.size, static_cast<std::uint64_t>(3));
        QOIPP_CHECK(rr.out == out.data() + 3);
        QOIPP_CHECK_EQ(out[0], static_cast<std::uint8_t>(1));
        QOIPP_CHECK_EQ(out[1], static_cast<std::uint8_t>(1));
        QOIPP_CHECK_EQ(out[2], static_cast<std::uint8_t>(1));

        // Truncated chunk payload after one pixel: partial output length preserved.
        const std::vector<std::uint8_t> partial_chunk = make_stream(2, 1, 3, 0,
            std::vector<std::uint8_t>{0x7F, 0xFE, 0x01, 0x02}, false);
        rr = qoipp::decode_range(partial_chunk.begin(), partial_chunk.end(), out.data(), 0, &image);
        QOIPP_CHECK_EC(rr.ec, qoipp::error::truncated);
        QOIPP_CHECK_EQ(rr.size, static_cast<std::uint64_t>(3));
        QOIPP_CHECK(rr.out == out.data() + 3);
        QOIPP_CHECK_EQ(image.width, static_cast<std::uint32_t>(2));
        QOIPP_CHECK_EQ(image.height, static_cast<std::uint32_t>(1));
    });
}

QOIPP_TEST(range_exceptions) {
    const image img = make_image(4, 4, 4, 0, pattern::gradient, 111, "4x4 gradient rgba");
    const std::vector<std::uint8_t> encoded = encode_ok(img);
    const std::vector<std::uint8_t> expected_pixels = decode_ok(encoded, 0);
    const qoipp::desc expected_desc = to_desc(img);
    const qoipp::result bound = qoipp::encode_bound(to_desc(img));

    subtest("encode_range input iterator throws", [&]() {
        throwing_source dry(img.pixels.data(), img.pixels.size(), static_cast<std::size_t>(-1));
        {
            std::vector<std::uint8_t> buf(static_cast<std::size_t>(bound.size));
            fixed_output_iterator out(buf.data(), buf.size());
            throwing_input_iterator first(&dry, 0);
            throwing_input_iterator last(&dry, img.pixels.size());
            const qoipp::range_result<fixed_output_iterator> rr =
                qoipp::encode_range(to_desc(img), first, last, out);
            QOIPP_CHECK_EC(rr.ec, qoipp::error::ok);
        }
        const std::size_t total_ops = dry.ops;
        QOIPP_CHECK_GT(total_ops, static_cast<std::size_t>(0));
        for (std::size_t throw_at = 0; throw_at <= total_ops; ++throw_at) {
            subtest(std::string("throw_at=") + std::to_string(throw_at), [&]() {
                throwing_source src(img.pixels.data(), img.pixels.size(), throw_at);
                throwing_input_iterator first(&src, 0);
                throwing_input_iterator last(&src, img.pixels.size());
                std::vector<std::uint8_t> buf(static_cast<std::size_t>(bound.size));
                fixed_output_iterator out(buf.data(), buf.size());
                bool threw = false;
                qoipp::range_result<fixed_output_iterator> rr;
                try {
                    rr = qoipp::encode_range(to_desc(img), first, last, out);
                } catch (const test_exception& error) {
                    QOIPP_CHECK_EQ(error.code, 7);
                    threw = true;
                }
                const bool expected_throw = throw_at < total_ops;
                QOIPP_CHECK_EQ(threw, expected_throw);
                if (threw) {
                    QOIPP_CHECK_LE(out.position(), encoded.size());
                    const std::vector<std::uint8_t> partial(buf.begin(),
                        buf.begin() + static_cast<std::ptrdiff_t>(out.position()));
                    QOIPP_CHECK_MSG(is_prefix(partial, encoded),
                                    "partial range encoding is not a prefix: " + hex(partial));
                } else {
                    QOIPP_CHECK_EC(rr.ec, qoipp::error::ok);
                    QOIPP_CHECK_EQ(rr.size, static_cast<std::uint64_t>(encoded.size()));
                    QOIPP_CHECK_EQ(out.position(), encoded.size());
                    QOIPP_CHECK_EQ(rr.out.position(), encoded.size());
                    const std::vector<std::uint8_t> bytes(buf.begin(),
                        buf.begin() + static_cast<std::ptrdiff_t>(encoded.size()));
                    QOIPP_CHECK(bytes == encoded);
                }
            });
        }
    });

    subtest("encode_range output iterator throws", [&]() {
        throwing_source dry(nullptr, 0, static_cast<std::size_t>(-1));
        {
            std::vector<std::uint8_t> buf(static_cast<std::size_t>(bound.size));
            throwing_output_iterator out(&dry, buf.data(), buf.size());
            const qoipp::range_result<throwing_output_iterator> rr =
                qoipp::encode_range(to_desc(img), img.pixels.begin(), img.pixels.end(), out);
            QOIPP_CHECK_EC(rr.ec, qoipp::error::ok);
        }
        const std::size_t total_ops = dry.ops;
        QOIPP_CHECK_GT(total_ops, static_cast<std::size_t>(0));
        for (std::size_t throw_at = 0; throw_at <= total_ops; ++throw_at) {
            subtest(std::string("throw_at=") + std::to_string(throw_at), [&]() {
                throwing_source src(nullptr, 0, throw_at);
                std::vector<std::uint8_t> buf(static_cast<std::size_t>(bound.size));
                throwing_output_iterator out(&src, buf.data(), buf.size());
                bool threw = false;
                qoipp::range_result<throwing_output_iterator> rr;
                try {
                    rr = qoipp::encode_range(to_desc(img), img.pixels.begin(), img.pixels.end(), out);
                } catch (const test_exception& error) {
                    QOIPP_CHECK_EQ(error.code, 7);
                    threw = true;
                }
                const bool expected_throw = throw_at < total_ops;
                QOIPP_CHECK_EQ(threw, expected_throw);
                if (threw) {
                    QOIPP_CHECK_LE(out.position(), encoded.size());
                    const std::vector<std::uint8_t> partial(buf.begin(),
                        buf.begin() + static_cast<std::ptrdiff_t>(out.position()));
                    QOIPP_CHECK_MSG(is_prefix(partial, encoded),
                                    "partial range output is not a prefix: " + hex(partial));
                } else {
                    QOIPP_CHECK_EC(rr.ec, qoipp::error::ok);
                    QOIPP_CHECK_EQ(rr.size, static_cast<std::uint64_t>(encoded.size()));
                    QOIPP_CHECK_EQ(out.position(), encoded.size());
                    for (std::size_t i = 0; i < encoded.size(); ++i) {
                        QOIPP_CHECK_EQ(buf[i], encoded[i]);
                    }
                }
            });
        }
    });

    subtest("decode_range input iterator throws", [&]() {
        // Count operations for header-only input to know when the descriptor is committed.
        throwing_source dry(&encoded[0], 14, static_cast<std::size_t>(-1));
        std::size_t header_ops = 0;
        {
            std::vector<std::uint8_t> pixels(expected_pixels.size());
            fixed_output_iterator out(pixels.data(), pixels.size());
            throwing_input_iterator first(&dry, 0);
            throwing_input_iterator last(&dry, 14);
            qoipp::desc desc = make_desc(0, 0, 0, 0);
            const qoipp::range_result<fixed_output_iterator> rr =
                qoipp::decode_range(first, last, out, 0, &desc);
            QOIPP_CHECK_EC(rr.ec, qoipp::error::truncated);
            header_ops = dry.ops;
        }
        QOIPP_CHECK_GT(header_ops, static_cast<std::size_t>(0));

        throwing_source dry_full(encoded.data(), encoded.size(), static_cast<std::size_t>(-1));
        std::size_t total_ops = 0;
        {
            std::vector<std::uint8_t> pixels(expected_pixels.size());
            fixed_output_iterator out(pixels.data(), pixels.size());
            throwing_input_iterator first(&dry_full, 0);
            throwing_input_iterator last(&dry_full, encoded.size());
            qoipp::desc desc = make_desc(0, 0, 0, 0);
            const qoipp::range_result<fixed_output_iterator> rr =
                qoipp::decode_range(first, last, out, 0, &desc);
            QOIPP_CHECK_EC(rr.ec, qoipp::error::ok);
            total_ops = dry_full.ops;
        }
        QOIPP_CHECK_GT(total_ops, header_ops);

        for (std::size_t throw_at = 0; throw_at <= total_ops; ++throw_at) {
            subtest(std::string("throw_at=") + std::to_string(throw_at), [&]() {
                throwing_source src(encoded.data(), encoded.size(), throw_at);
                throwing_input_iterator first(&src, 0);
                throwing_input_iterator last(&src, encoded.size());
                std::vector<std::uint8_t> pixels(expected_pixels.size(), 0xEE);
                fixed_output_iterator out(pixels.data(), pixels.size());
                qoipp::desc desc = make_desc(0, 0, 0, 0);
                bool threw = false;
                qoipp::range_result<fixed_output_iterator> rr;
                try {
                    rr = qoipp::decode_range(first, last, out, 0, &desc);
                } catch (const test_exception& error) {
                    QOIPP_CHECK_EQ(error.code, 7);
                    threw = true;
                }
                const bool expected_throw = throw_at < total_ops;
                QOIPP_CHECK_EQ(threw, expected_throw);
                if (threw) {
                    QOIPP_CHECK_LE(out.position(), expected_pixels.size());
                    const std::vector<std::uint8_t> partial(pixels.begin(),
                        pixels.begin() + static_cast<std::ptrdiff_t>(out.position()));
                    QOIPP_CHECK_MSG(is_prefix(partial, expected_pixels),
                                    "partial range decode output is not a pixel prefix: " + hex(partial));
                    if (throw_at >= header_ops) {
                        check_desc(desc, expected_desc);
                        QOIPP_CHECK_EQ(desc.channels, static_cast<std::uint8_t>(4));
                    }
                } else {
                    QOIPP_CHECK_EC(rr.ec, qoipp::error::ok);
                    QOIPP_CHECK_EQ(rr.size, static_cast<std::uint64_t>(expected_pixels.size()));
                    QOIPP_CHECK_EQ(out.position(), expected_pixels.size());
                    QOIPP_CHECK(pixels == expected_pixels);
                    check_desc(desc, expected_desc);
                }
            });
        }

        // Explicitly throw after the header is parsed in the same call.
        const std::size_t throw_after_header = header_ops + 6;
        QOIPP_CHECK_LT(throw_after_header, total_ops);
        throwing_source src(encoded.data(), encoded.size(), throw_after_header);
        throwing_input_iterator first(&src, 0);
        throwing_input_iterator last(&src, encoded.size());
        std::vector<std::uint8_t> pixels(expected_pixels.size(), 0xEE);
        fixed_output_iterator out(pixels.data(), pixels.size());
        qoipp::desc desc = make_desc(0, 0, 0, 0);
        bool threw = false;
        try {
            const qoipp::range_result<fixed_output_iterator> rr =
                qoipp::decode_range(first, last, out, 0, &desc);
            QOIPP_CHECK_EC(rr.ec, qoipp::error::ok);
        } catch (const test_exception& error) {
            QOIPP_CHECK_EQ(error.code, 7);
            threw = true;
        }
        QOIPP_CHECK(threw);
        check_desc(desc, expected_desc);
        QOIPP_CHECK_EQ(desc.channels, static_cast<std::uint8_t>(4));
        const std::vector<std::uint8_t> partial(pixels.begin(),
            pixels.begin() + static_cast<std::ptrdiff_t>(out.position()));
        QOIPP_CHECK(is_prefix(partial, expected_pixels));
    });

    subtest("decode_range output iterator throws", [&]() {
        throwing_source dry(nullptr, 0, static_cast<std::size_t>(-1));
        {
            std::vector<std::uint8_t> pixels(expected_pixels.size());
            throwing_output_iterator out(&dry, pixels.data(), pixels.size());
            qoipp::desc desc = make_desc(0, 0, 0, 0);
            const qoipp::range_result<throwing_output_iterator> rr =
                qoipp::decode_range(encoded.begin(), encoded.end(), out, 0, &desc);
            QOIPP_CHECK_EC(rr.ec, qoipp::error::ok);
        }
        const std::size_t total_ops = dry.ops;
        QOIPP_CHECK_GT(total_ops, static_cast<std::size_t>(0));
        for (std::size_t throw_at = 0; throw_at <= total_ops; ++throw_at) {
            subtest(std::string("throw_at=") + std::to_string(throw_at), [&]() {
                throwing_source src(nullptr, 0, throw_at);
                std::vector<std::uint8_t> pixels(expected_pixels.size(), 0xEE);
                throwing_output_iterator out(&src, pixels.data(), pixels.size());
                qoipp::desc desc = make_desc(0, 0, 0, 0);
                bool threw = false;
                qoipp::range_result<throwing_output_iterator> rr;
                try {
                    rr = qoipp::decode_range(encoded.begin(), encoded.end(), out, 0, &desc);
                } catch (const test_exception& error) {
                    QOIPP_CHECK_EQ(error.code, 7);
                    threw = true;
                }
                const bool expected_throw = throw_at < total_ops;
                QOIPP_CHECK_EQ(threw, expected_throw);
                check_desc(desc, expected_desc);
                QOIPP_CHECK_EQ(desc.channels, static_cast<std::uint8_t>(4));
                if (threw) {
                    QOIPP_CHECK_LE(out.position(), expected_pixels.size());
                    const std::vector<std::uint8_t> partial(pixels.begin(),
                        pixels.begin() + static_cast<std::ptrdiff_t>(out.position()));
                    QOIPP_CHECK_MSG(is_prefix(partial, expected_pixels),
                                    "partial decode output is not a pixel prefix: " + hex(partial));
                } else {
                    QOIPP_CHECK_EC(rr.ec, qoipp::error::ok);
                    QOIPP_CHECK_EQ(rr.size, static_cast<std::uint64_t>(expected_pixels.size()));
                    QOIPP_CHECK_EQ(out.position(), expected_pixels.size());
                    QOIPP_CHECK(pixels == expected_pixels);
                }
            });
        }
    });
}
