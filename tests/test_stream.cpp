#include "test_data.hpp"
#include "test_iterators.hpp"
#include "qoi_reference.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <list>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

using namespace qoipp_test;

namespace {

struct sink_for_traits {
    bool write(const std::uint8_t*, std::size_t) noexcept { return true; }
};

template <class T>
T&& self_move(T& value) {
    return std::move(value);
}

bool is_prefix(const std::vector<std::uint8_t>& prefix, const std::vector<std::uint8_t>& full) {
    return prefix.size() <= full.size() &&
           std::equal(prefix.begin(), prefix.end(), full.begin());
}

std::vector<std::vector<std::size_t> > all_partitions(std::size_t length) {
    std::vector<std::vector<std::size_t> > result;
    if (length == 0) {
        result.push_back(std::vector<std::size_t>());
        return result;
    }
    const std::uint64_t total = 1ull << (length - 1);
    for (std::uint64_t mask = 0; mask < total; ++mask) {
        std::vector<std::size_t> sizes;
        std::size_t start = 0;
        for (std::size_t i = 0; i + 1 < length; ++i) {
            if ((mask >> i) & 1ull) {
                sizes.push_back(i + 1 - start);
                start = i + 1;
            }
        }
        sizes.push_back(length - start);
        result.push_back(sizes);
    }
    return result;
}

std::vector<std::size_t> random_sizes(rng& random, std::size_t length) {
    std::vector<std::size_t> cuts;
    cuts.push_back(0);
    cuts.push_back(length);
    if (length > 1) {
        const std::size_t extra = random.below(8);
        for (std::size_t i = 0; i < extra; ++i) {
            cuts.push_back(1 + random.below(static_cast<std::uint32_t>(length - 1)));
        }
    }
    std::sort(cuts.begin(), cuts.end());
    cuts.erase(std::unique(cuts.begin(), cuts.end()), cuts.end());
    std::vector<std::size_t> sizes;
    for (std::size_t i = 1; i < cuts.size(); ++i) {
        sizes.push_back(cuts[i] - cuts[i - 1]);
    }
    if ((random.next() & 3ull) == 0ull && !sizes.empty()) {
        const std::size_t at = random.below(static_cast<std::uint32_t>(sizes.size()));
        sizes.insert(sizes.begin() + static_cast<std::ptrdiff_t>(at), static_cast<std::size_t>(0));
    }
    return sizes;
}

void check_desc(const qoipp::desc& desc, const qoipp::desc& expected) {
    QOIPP_CHECK_EQ(desc.width, expected.width);
    QOIPP_CHECK_EQ(desc.height, expected.height);
    QOIPP_CHECK_EQ(desc.channels, expected.channels);
    QOIPP_CHECK_EQ(desc.colorspace, expected.colorspace);
}

void encode_pointer_sizes(const image& img, const std::vector<std::size_t>& sizes,
                          bool zero_slices, const std::vector<std::uint8_t>& expected) {
    sink_state st;
    st.bytes.reserve(expected.size() + 64);
    qoipp::encoder<capture_sink> enc = qoipp::encode_begin(to_desc(img), capture_sink(&st));
    QOIPP_CHECK_EC(enc.status(), qoipp::error::ok);
    std::size_t pos = 0;
    for (std::size_t i = 0; i < sizes.size(); ++i) {
        const std::size_t len = sizes[i];
        if (zero_slices) {
            const std::size_t calls = st.calls;
            QOIPP_CHECK_EC(enc.append(nullptr, 0), qoipp::error::ok);
            QOIPP_CHECK_EQ(st.calls, calls);
            QOIPP_CHECK_EC(enc.append(img.pixels.data() + pos, 0), qoipp::error::ok);
            QOIPP_CHECK_EQ(st.calls, calls);
        }
        QOIPP_CHECK_EC(enc.append(img.pixels.data() + pos, len), qoipp::error::ok);
        pos += len;
    }
    QOIPP_CHECK_EQ(pos, img.pixels.size());
    QOIPP_CHECK_EC(enc.status(), qoipp::error::ok);
    const qoipp::result r = enc.end();
    QOIPP_CHECK_EC(r.ec, qoipp::error::ok);
    QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(expected.size()));
    QOIPP_CHECK_EQ(st.bytes.size(), expected.size());
    QOIPP_CHECK_MSG(st.bytes == expected, first_difference(expected, st.bytes));
    QOIPP_CHECK_EQ(st.zero_length_calls, static_cast<std::size_t>(0));
}

template <class Container>
void encode_container_sizes(const image& img, const Container& pixels,
                            const std::vector<std::size_t>& sizes,
                            const std::vector<std::uint8_t>& expected) {
    sink_state st;
    st.bytes.reserve(expected.size() + 64);
    qoipp::encoder<capture_sink> enc = qoipp::encode_begin(to_desc(img), capture_sink(&st));
    QOIPP_CHECK_EC(enc.status(), qoipp::error::ok);
    std::size_t pos = 0;
    for (std::size_t i = 0; i < sizes.size(); ++i) {
        const std::size_t len = sizes[i];
        QOIPP_CHECK_EC(enc.append(pixels.begin() + static_cast<std::ptrdiff_t>(pos),
                                  pixels.begin() + static_cast<std::ptrdiff_t>(pos + len)),
                       qoipp::error::ok);
        pos += len;
    }
    QOIPP_CHECK_EQ(pos, pixels.size());
    const qoipp::result r = enc.end();
    QOIPP_CHECK_EC(r.ec, qoipp::error::ok);
    QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(expected.size()));
    QOIPP_CHECK_EQ(st.bytes.size(), expected.size());
    QOIPP_CHECK_MSG(st.bytes == expected, first_difference(expected, st.bytes));
    QOIPP_CHECK_EQ(st.zero_length_calls, static_cast<std::size_t>(0));
}

void decode_pointer_sizes(const std::vector<std::uint8_t>& encoded, unsigned channels,
                          const std::vector<std::uint8_t>& expected_pixels,
                          const qoipp::desc& expected_desc,
                          const std::vector<std::size_t>& sizes, bool zero_slices) {
    sink_state st;
    st.bytes.reserve(expected_pixels.size() + 64);
    qoipp::decoder<capture_sink> dec = qoipp::decode_begin(capture_sink(&st), channels);
    QOIPP_CHECK_EC(dec.status(), qoipp::error::ok);
    QOIPP_CHECK(dec.image_desc() == nullptr);
    std::size_t pos = 0;
    for (std::size_t i = 0; i < sizes.size(); ++i) {
        const std::size_t len = sizes[i];
        if (zero_slices) {
            const std::size_t calls = st.calls;
            QOIPP_CHECK_EC(dec.append(nullptr, 0), qoipp::error::ok);
            QOIPP_CHECK_EQ(st.calls, calls);
        }
        QOIPP_CHECK_EC(dec.append(encoded.data() + pos, len), qoipp::error::ok);
        pos += len;
    }
    QOIPP_CHECK_EQ(pos, encoded.size());
    QOIPP_CHECK(dec.image_desc() != nullptr);
    if (dec.image_desc()) {
        check_desc(*dec.image_desc(), expected_desc);
    }
    const qoipp::result r = dec.end();
    QOIPP_CHECK_EC(r.ec, qoipp::error::ok);
    QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(expected_pixels.size()));
    QOIPP_CHECK_EQ(st.bytes.size(), expected_pixels.size());
    QOIPP_CHECK_MSG(st.bytes == expected_pixels, first_difference(expected_pixels, st.bytes));
    QOIPP_CHECK_EQ(st.zero_length_calls, static_cast<std::size_t>(0));
    QOIPP_CHECK(dec.image_desc() != nullptr);
    if (dec.image_desc()) {
        check_desc(*dec.image_desc(), expected_desc);
    }
}

template <class Container>
void decode_container_sizes(const Container& encoded, unsigned channels,
                            const std::vector<std::uint8_t>& expected_pixels,
                            const qoipp::desc& expected_desc,
                            const std::vector<std::size_t>& sizes) {
    sink_state st;
    st.bytes.reserve(expected_pixels.size() + 64);
    qoipp::decoder<capture_sink> dec = qoipp::decode_begin(capture_sink(&st), channels);
    QOIPP_CHECK_EC(dec.status(), qoipp::error::ok);
    std::size_t pos = 0;
    for (std::size_t i = 0; i < sizes.size(); ++i) {
        const std::size_t len = sizes[i];
        QOIPP_CHECK_EC(dec.append(encoded.begin() + static_cast<std::ptrdiff_t>(pos),
                                  encoded.begin() + static_cast<std::ptrdiff_t>(pos + len)),
                       qoipp::error::ok);
        pos += len;
    }
    QOIPP_CHECK_EQ(pos, encoded.size());
    const qoipp::result r = dec.end();
    QOIPP_CHECK_EC(r.ec, qoipp::error::ok);
    QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(expected_pixels.size()));
    QOIPP_CHECK_EQ(st.bytes.size(), expected_pixels.size());
    QOIPP_CHECK_MSG(st.bytes == expected_pixels, first_difference(expected_pixels, st.bytes));
    QOIPP_CHECK(dec.image_desc() != nullptr);
    if (dec.image_desc()) {
        check_desc(*dec.image_desc(), expected_desc);
    }
    QOIPP_CHECK_EQ(st.zero_length_calls, static_cast<std::size_t>(0));
}

struct decoder_sample {
    std::string name;
    std::vector<std::uint8_t> encoded;
    unsigned channels;
};

std::vector<decoder_sample> decoder_samples() {
    std::vector<decoder_sample> samples;
    samples.push_back(decoder_sample{
        "1x1 rgba solid",
        encode_ok(make_image(1, 1, 4, 0, pattern::solid, 1, "1x1")), 0});
    samples.push_back(decoder_sample{
        "2x2 rgb gradient",
        encode_ok(make_image(2, 2, 3, 0, pattern::gradient, 2, "2x2")), 0});
    samples.push_back(decoder_sample{
        "4x4 rgb checker forced4",
        encode_ok(make_image(4, 4, 3, 1, pattern::checker, 3, "4x4")), 4});
    samples.push_back(decoder_sample{
        "1x70 rgba long_run",
        encode_ok(make_image(1, 70, 4, 0, pattern::long_run, 4, "1x70")), 0});
    samples.push_back(decoder_sample{
        "1x1 header3 rgba chunk forced4",
        make_stream(1, 1, 3, 0, std::vector<std::uint8_t>{0xFF, 1, 2, 3, 4}), 4});
    samples.push_back(decoder_sample{
        "62x1 run",
        make_stream(62, 1, 3, 0, std::vector<std::uint8_t>{0xFD}), 0});
    return samples;
}

} // namespace

QOIPP_TEST(encoder_stream_pointer_splits) {
    const image tiny = make_image(1, 1, 3, 0, pattern::gradient, 11, "1x1 rgb");
    const image small = make_image(1, 2, 4, 0, pattern::gradient, 12, "1x2 rgba");
    const image medium = make_image(2, 2, 3, 0, pattern::boundary, 13, "2x2 rgb");
    const struct {
        const image* img;
        const char* name;
    } exhaustive_cases[] = {{&tiny, "1x1 rgb"}, {&small, "1x2 rgba"}, {&medium, "2x2 rgb"}};
    for (std::size_t c = 0; c < sizeof(exhaustive_cases) / sizeof(exhaustive_cases[0]); ++c) {
        const image& img = *exhaustive_cases[c].img;
        const std::vector<std::uint8_t> expected = encode_ok(img);
        const std::vector<std::vector<std::size_t> > partitions = all_partitions(img.pixels.size());
        subtest(std::string("exhaustive ") + exhaustive_cases[c].name, [&]() {
            for (std::size_t p = 0; p < partitions.size(); ++p) {
                encode_pointer_sizes(img, partitions[p], true, expected);
            }
        });
    }

    const image long_run = make_image(1, 70, 4, 0, pattern::long_run, 21, "1x70");
    const image boundary = make_image(8, 8, 3, 0, pattern::boundary, 22, "8x8");
    const image noise = make_image(16, 16, 4, 1, pattern::noise, 23, "16x16");
    const image* large_images[3] = {&long_run, &boundary, &noise};
    const char* large_names[3] = {"1x70 long_run", "8x8 boundary", "16x16 noise"};
    const bool bytewise_flags[3] = {true, true, false};
    for (std::size_t i = 0; i < 3; ++i) {
        const image& img = *large_images[i];
        const std::vector<std::uint8_t> expected = encode_ok(img);
        const std::size_t n = img.pixels.size();
        subtest(large_names[i], [&]() {
            subtest("all single splits", [&]() {
                for (std::size_t k = 0; k <= n; ++k) {
                    std::vector<std::size_t> sizes;
                    sizes.push_back(k);
                    sizes.push_back(n - k);
                    encode_pointer_sizes(img, sizes, false, expected);
                }
            });
            if (bytewise_flags[i]) {
                subtest("byte by byte", [&]() {
                    std::vector<std::size_t> sizes(n, 1);
                    encode_pointer_sizes(img, sizes, true, expected);
                });
            }
            subtest("random partitions", [&]() {
                rng random(0x1234u + static_cast<std::uint64_t>(i));
                for (int k = 0; k < 40; ++k) {
                    encode_pointer_sizes(img, random_sizes(random, n), k % 2 == 0, expected);
                }
            });
        });
    }
}

QOIPP_TEST(decoder_stream_pointer_splits) {
    const std::vector<decoder_sample> samples = decoder_samples();
    for (std::size_t s = 0; s < samples.size(); ++s) {
        const decoder_sample& sample = samples[s];
        const std::size_t n = sample.encoded.size();
        qoipp::desc desc = make_desc(0, 0, 0, 0);
        const std::vector<std::uint8_t> expected = decode_ok(sample.encoded, sample.channels, &desc);
        subtest(sample.name, [&]() {
            subtest("all single splits", [&]() {
                for (std::size_t k = 0; k <= n; ++k) {
                    std::vector<std::size_t> sizes;
                    sizes.push_back(k);
                    sizes.push_back(n - k);
                    decode_pointer_sizes(sample.encoded, sample.channels, expected, desc, sizes, k % 5 == 0);
                }
            });
            if (n <= 40) {
                subtest("all two-cut splits", [&]() {
                    for (std::size_t i = 0; i <= n; ++i) {
                        for (std::size_t j = i; j <= n; ++j) {
                            std::vector<std::size_t> sizes;
                            sizes.push_back(i);
                            sizes.push_back(j - i);
                            sizes.push_back(n - j);
                            decode_pointer_sizes(sample.encoded, sample.channels, expected, desc, sizes, false);
                        }
                    }
                });
            }
            subtest("byte by byte", [&]() {
                std::vector<std::size_t> sizes(n, 1);
                decode_pointer_sizes(sample.encoded, sample.channels, expected, desc, sizes, false);
            });
            subtest("random partitions", [&]() {
                rng random(0x5678u + static_cast<std::uint64_t>(s));
                for (int k = 0; k < 40; ++k) {
                    decode_pointer_sizes(sample.encoded, sample.channels, expected, desc,
                                         random_sizes(random, n), k % 2 == 0);
                }
            });
        });
    }
    // All three output channel modes across every boundary of a compact stream.
    const image img = make_image(2, 2, 3, 0, pattern::boundary, 31, "2x2");
    const std::vector<std::uint8_t> encoded = encode_ok(img);
    const unsigned modes[3] = {0u, 3u, 4u};
    for (int m = 0; m < 3; ++m) {
        const unsigned channels = modes[m];
        qoipp::desc desc = make_desc(0, 0, 0, 0);
        const std::vector<std::uint8_t> expected = decode_ok(encoded, channels, &desc);
        subtest(std::string("all modes single splits channels=") + std::to_string(channels), [&]() {
            for (std::size_t k = 0; k <= encoded.size(); ++k) {
                std::vector<std::size_t> sizes;
                sizes.push_back(k);
                sizes.push_back(encoded.size() - k);
                decode_pointer_sizes(encoded, channels, expected, desc, sizes, false);
            }
        });
    }
}

QOIPP_TEST(stream_iterator_paths) {
    subtest("encoder vector iterator exhaustive", [&]() {
        const image small = make_image(1, 2, 4, 0, pattern::gradient, 41, "1x2");
        const image medium = make_image(2, 2, 3, 0, pattern::boundary, 42, "2x2");
        const image* images[2] = {&small, &medium};
        for (int i = 0; i < 2; ++i) {
            const image& img = *images[i];
            const std::vector<std::uint8_t> expected = encode_ok(img);
            const std::vector<std::vector<std::size_t> > partitions = all_partitions(img.pixels.size());
            for (std::size_t p = 0; p < partitions.size(); ++p) {
                encode_container_sizes(img, img.pixels, partitions[p], expected);
            }
        }
    });

    subtest("encoder vector iterator single splits and random", [&]() {
        const image boundary = make_image(8, 8, 3, 0, pattern::boundary, 43, "8x8");
        const image noise = make_image(12, 12, 4, 1, pattern::noise, 44, "12x12");
        const image* images[2] = {&boundary, &noise};
        for (int i = 0; i < 2; ++i) {
            const image& img = *images[i];
            const std::vector<std::uint8_t> expected = encode_ok(img);
            const std::size_t n = img.pixels.size();
            for (std::size_t k = 0; k <= n; k += (n > 200 ? 7 : 1)) {
                std::vector<std::size_t> sizes;
                sizes.push_back(k);
                sizes.push_back(n - k);
                encode_container_sizes(img, img.pixels, sizes, expected);
            }
            rng random(0x900u + static_cast<std::uint64_t>(i));
            for (int k = 0; k < 25; ++k) {
                encode_container_sizes(img, img.pixels, random_sizes(random, n), expected);
            }
        }
    });

    subtest("encoder deque iterator", [&]() {
        const image long_run = make_image(1, 70, 4, 0, pattern::long_run, 45, "1x70");
        const image boundary = make_image(8, 8, 3, 0, pattern::boundary, 46, "8x8");
        const image* images[2] = {&long_run, &boundary};
        for (int i = 0; i < 2; ++i) {
            const image& img = *images[i];
            const std::vector<std::uint8_t> expected = encode_ok(img);
            std::deque<std::uint8_t> pixels(img.pixels.begin(), img.pixels.end());
            const std::size_t n = pixels.size();
            for (std::size_t k = 0; k <= n; k += (n > 200 ? 5 : 1)) {
                std::vector<std::size_t> sizes;
                sizes.push_back(k);
                sizes.push_back(n - k);
                encode_container_sizes(img, pixels, sizes, expected);
            }
            rng random(0xa00u + static_cast<std::uint64_t>(i));
            for (int k = 0; k < 20; ++k) {
                encode_container_sizes(img, pixels, random_sizes(random, n), expected);
            }
        }
    });

    subtest("encoder single-pass iterator full range", [&]() {
        const image boundary = make_image(8, 8, 3, 0, pattern::boundary, 47, "8x8");
        const std::vector<std::uint8_t> expected = encode_ok(boundary);
        single_pass_source src(boundary.pixels);
        sink_state st;
        st.bytes.reserve(expected.size() + 64);
        qoipp::encoder<capture_sink> enc = qoipp::encode_begin(to_desc(boundary), capture_sink(&st));
        QOIPP_CHECK_EC(enc.append(src.begin(), src.end()), qoipp::error::ok);
        QOIPP_CHECK_EQ(src.pos, boundary.pixels.size());
        const qoipp::result r = enc.end();
        QOIPP_CHECK_EC(r.ec, qoipp::error::ok);
        QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(expected.size()));
        QOIPP_CHECK_MSG(st.bytes == expected, first_difference(expected, st.bytes));
        QOIPP_CHECK_EQ(st.zero_length_calls, static_cast<std::size_t>(0));
    });

    subtest("decoder vector iterator", [&]() {
        const std::vector<decoder_sample> samples = decoder_samples();
        for (std::size_t s = 0; s < samples.size(); ++s) {
            const decoder_sample& sample = samples[s];
            qoipp::desc desc = make_desc(0, 0, 0, 0);
            const std::vector<std::uint8_t> expected = decode_ok(sample.encoded, sample.channels, &desc);
            const std::size_t n = sample.encoded.size();
            for (std::size_t k = 0; k <= n; k += (n > 60 ? 3 : 1)) {
                std::vector<std::size_t> sizes;
                sizes.push_back(k);
                sizes.push_back(n - k);
                decode_container_sizes(sample.encoded, sample.channels, expected, desc, sizes);
            }
            std::vector<std::size_t> bytewise(n, 1);
            decode_container_sizes(sample.encoded, sample.channels, expected, desc, bytewise);
            rng random(0xb00u + static_cast<std::uint64_t>(s));
            for (int k = 0; k < 15; ++k) {
                decode_container_sizes(sample.encoded, sample.channels, expected, desc,
                                       random_sizes(random, n));
            }
        }
    });

    subtest("decoder deque iterator", [&]() {
        const std::vector<decoder_sample> samples = decoder_samples();
        for (std::size_t s = 0; s < samples.size(); ++s) {
            const decoder_sample& sample = samples[s];
            qoipp::desc desc = make_desc(0, 0, 0, 0);
            const std::vector<std::uint8_t> expected = decode_ok(sample.encoded, sample.channels, &desc);
            std::deque<std::uint8_t> encoded(sample.encoded.begin(), sample.encoded.end());
            const std::size_t n = encoded.size();
            for (std::size_t k = 0; k <= n; k += (n > 60 ? 5 : 1)) {
                std::vector<std::size_t> sizes;
                sizes.push_back(k);
                sizes.push_back(n - k);
                decode_container_sizes(encoded, sample.channels, expected, desc, sizes);
            }
            std::vector<std::size_t> bytewise(n, 1);
            decode_container_sizes(encoded, sample.channels, expected, desc, bytewise);
            rng random(0xc00u + static_cast<std::uint64_t>(s));
            for (int k = 0; k < 15; ++k) {
                decode_container_sizes(encoded, sample.channels, expected, desc,
                                       random_sizes(random, n));
            }
        }
    });

    subtest("decoder single-pass iterator", [&]() {
        const std::vector<decoder_sample> samples = decoder_samples();
        for (std::size_t s = 0; s < samples.size(); ++s) {
            const decoder_sample& sample = samples[s];
            qoipp::desc desc = make_desc(0, 0, 0, 0);
            const std::vector<std::uint8_t> expected = decode_ok(sample.encoded, sample.channels, &desc);
            single_pass_source src(sample.encoded);
            sink_state st;
            st.bytes.reserve(expected.size() + 64);
            qoipp::decoder<capture_sink> dec = qoipp::decode_begin(capture_sink(&st), sample.channels);
            QOIPP_CHECK_EC(dec.append(src.begin(), src.end()), qoipp::error::ok);
            QOIPP_CHECK_EQ(src.pos, sample.encoded.size());
            const qoipp::result r = dec.end();
            QOIPP_CHECK_EC(r.ec, qoipp::error::ok);
            QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(expected.size()));
            QOIPP_CHECK_MSG(st.bytes == expected, first_difference(expected, st.bytes));
            QOIPP_CHECK(dec.image_desc() != nullptr);
            if (dec.image_desc()) {
                check_desc(*dec.image_desc(), desc);
            }
            QOIPP_CHECK_EQ(st.zero_length_calls, static_cast<std::size_t>(0));
        }
    });
}

QOIPP_TEST(stream_lifecycle_and_moves) {
    const image img = make_image(2, 2, 4, 0, pattern::gradient, 51, "2x2 gradient rgba");
    const std::vector<std::uint8_t> expected = encode_ok(img);

    subtest("encoder full lifecycle", [&]() {
        sink_state st;
        st.bytes.reserve(expected.size() + 64);
        qoipp::encoder<capture_sink> enc = qoipp::encode_begin(to_desc(img), capture_sink(&st));
        QOIPP_CHECK_EC(enc.status(), qoipp::error::ok);
        std::vector<std::uint8_t> empty_bytes;
        const std::size_t calls_before_empty_range = st.calls;
        QOIPP_CHECK_EC(enc.append(empty_bytes.begin(), empty_bytes.end()), qoipp::error::ok);
        QOIPP_CHECK_EQ(st.calls, calls_before_empty_range);
        QOIPP_CHECK_EC(enc.append(img.pixels.data(), 4), qoipp::error::ok);
        QOIPP_CHECK_EC(enc.status(), qoipp::error::ok);
        QOIPP_CHECK_EC(enc.append(img.pixels.begin() + 4, img.pixels.end()), qoipp::error::ok);
        const std::size_t calls = st.calls;
        QOIPP_CHECK_EC(enc.append(nullptr, 0), qoipp::error::ok);
        QOIPP_CHECK_EC(enc.append(img.pixels.data(), 0), qoipp::error::ok);
        QOIPP_CHECK_EQ(st.calls, calls);
        QOIPP_CHECK_EC(enc.status(), qoipp::error::ok);
        const qoipp::result r = enc.end();
        QOIPP_CHECK_EC(r.ec, qoipp::error::ok);
        QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(expected.size()));
        QOIPP_CHECK(st.bytes == expected);
        QOIPP_CHECK_EC(enc.status(), qoipp::error::ok);
        const std::size_t calls_after = st.calls;
        const qoipp::result r2 = enc.end();
        QOIPP_CHECK_EC(r2.ec, qoipp::error::ok);
        QOIPP_CHECK_EQ(r2.size, r.size);
        QOIPP_CHECK_EQ(st.calls, calls_after);
        QOIPP_CHECK_EC(enc.append(img.pixels.data(), 1), qoipp::error::invalid_state);
        QOIPP_CHECK_EC(enc.append(img.pixels.begin(), img.pixels.end()), qoipp::error::invalid_state);
        QOIPP_CHECK_EC(enc.append(nullptr, 0), qoipp::error::invalid_state);
        QOIPP_CHECK_EQ(st.calls, calls_after);
    });

    subtest("encoder move construction mid-stream", [&]() {
        sink_state st;
        st.bytes.reserve(expected.size() + 64);
        qoipp::encoder<capture_sink> enc1 = qoipp::encode_begin(to_desc(img), capture_sink(&st));
        QOIPP_CHECK_EC(enc1.append(img.pixels.data(), 5), qoipp::error::ok);
        const std::size_t calls_before = st.calls;
        const std::size_t bytes_before = st.bytes.size();
        qoipp::encoder<capture_sink> enc2 = std::move(enc1);
        QOIPP_CHECK_EC(enc1.status(), qoipp::error::invalid_state);
        QOIPP_CHECK_EC(enc1.append(img.pixels.data(), img.pixels.size()), qoipp::error::invalid_state);
        QOIPP_CHECK_EC(enc1.append(img.pixels.begin(), img.pixels.end()), qoipp::error::invalid_state);
        QOIPP_CHECK_EC(enc1.append(nullptr, 0), qoipp::error::invalid_state);
        const qoipp::result dead = enc1.end();
        QOIPP_CHECK_EC(dead.ec, qoipp::error::invalid_state);
        QOIPP_CHECK_EQ(dead.size, static_cast<std::uint64_t>(0));
        QOIPP_CHECK_EQ(st.calls, calls_before);
        QOIPP_CHECK_EQ(st.bytes.size(), bytes_before);
        QOIPP_CHECK_EC(enc2.status(), qoipp::error::ok);
        QOIPP_CHECK_EC(enc2.append(img.pixels.data() + 5, img.pixels.size() - 5), qoipp::error::ok);
        const qoipp::result r = enc2.end();
        QOIPP_CHECK_EC(r.ec, qoipp::error::ok);
        QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(expected.size()));
        QOIPP_CHECK(st.bytes == expected);
    });

    subtest("encoder move assignment overwrites target without finalizing it", [&]() {
        const image other = make_image(3, 2, 3, 0, pattern::boundary, 52, "3x2 boundary rgb");
        const std::vector<std::uint8_t> expected_other = encode_ok(other);
        sink_state st_target;
        sink_state st_source;
        st_target.bytes.reserve(expected.size() + 64);
        st_source.bytes.reserve(expected_other.size() + 64);
        qoipp::encoder<capture_sink> target = qoipp::encode_begin(to_desc(img), capture_sink(&st_target));
        QOIPP_CHECK_EC(target.append(img.pixels.data(), 4), qoipp::error::ok);
        qoipp::encoder<capture_sink> source = qoipp::encode_begin(to_desc(other), capture_sink(&st_source));
        QOIPP_CHECK_EC(source.append(other.pixels.data(), 5), qoipp::error::ok);
        const std::size_t target_calls = st_target.calls;
        const std::size_t target_bytes = st_target.bytes.size();
        target = std::move(source);
        QOIPP_CHECK_EQ(st_target.calls, target_calls);
        QOIPP_CHECK_EQ(st_target.bytes.size(), target_bytes);
        QOIPP_CHECK_EC(source.status(), qoipp::error::invalid_state);
        QOIPP_CHECK_EC(target.status(), qoipp::error::ok);
        QOIPP_CHECK_EC(target.append(other.pixels.data() + 5, other.pixels.size() - 5), qoipp::error::ok);
        const qoipp::result r = target.end();
        QOIPP_CHECK_EC(r.ec, qoipp::error::ok);
        QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(expected_other.size()));
        QOIPP_CHECK_MSG(st_source.bytes == expected_other, first_difference(expected_other, st_source.bytes));
        QOIPP_CHECK_EQ(st_target.calls, target_calls);
        const qoipp::result dead = source.end();
        QOIPP_CHECK_EC(dead.ec, qoipp::error::invalid_state);
        QOIPP_CHECK_EQ(dead.size, static_cast<std::uint64_t>(0));
    });

    subtest("encoder move assignment into finished target", [&]() {
        sink_state st_target;
        sink_state st_source;
        st_target.bytes.reserve(expected.size() + 64);
        const std::vector<std::uint8_t> expected_source = encode_ok(img);
        st_source.bytes.reserve(expected_source.size() + 64);
        qoipp::encoder<capture_sink> target = qoipp::encode_begin(to_desc(img), capture_sink(&st_target));
        QOIPP_CHECK_EC(target.append(img.pixels.data(), img.pixels.size()), qoipp::error::ok);
        QOIPP_CHECK_EC(target.end().ec, qoipp::error::ok);
        const std::size_t target_calls = st_target.calls;
        const std::size_t target_bytes = st_target.bytes.size();
        qoipp::encoder<capture_sink> source = qoipp::encode_begin(to_desc(img), capture_sink(&st_source));
        QOIPP_CHECK_EC(source.append(img.pixels.data(), 3), qoipp::error::ok);
        st_source.zero_length_calls = 0;
        target = std::move(source);
        QOIPP_CHECK_EQ(st_target.calls, target_calls);
        QOIPP_CHECK_EQ(st_target.bytes.size(), target_bytes);
        QOIPP_CHECK_EC(target.append(img.pixels.data() + 3, img.pixels.size() - 3), qoipp::error::ok);
        const qoipp::result r = target.end();
        QOIPP_CHECK_EC(r.ec, qoipp::error::ok);
        QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(expected_source.size()));
        QOIPP_CHECK(st_source.bytes == expected_source);
    });

    subtest("encoder self move assignment", [&]() {
        {
            sink_state st;
            st.bytes.reserve(expected.size() + 64);
            qoipp::encoder<capture_sink> enc = qoipp::encode_begin(to_desc(img), capture_sink(&st));
            QOIPP_CHECK_EC(enc.append(img.pixels.data(), 5), qoipp::error::ok);
            const std::size_t calls = st.calls;
            const std::size_t bytes = st.bytes.size();
            enc = self_move(enc);
            QOIPP_CHECK_EC(enc.status(), qoipp::error::ok);
            QOIPP_CHECK_EQ(st.calls, calls);
            QOIPP_CHECK_EQ(st.bytes.size(), bytes);
            QOIPP_CHECK_EC(enc.append(img.pixels.data() + 5, img.pixels.size() - 5), qoipp::error::ok);
            const qoipp::result r = enc.end();
            QOIPP_CHECK_EC(r.ec, qoipp::error::ok);
            QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(expected.size()));
            QOIPP_CHECK(st.bytes == expected);
        }
        {
            sink_state st;
            st.bytes.reserve(expected.size() + 64);
            qoipp::encoder<capture_sink> enc = qoipp::encode_begin(to_desc(img), capture_sink(&st));
            QOIPP_CHECK_EC(enc.append(img.pixels.data(), img.pixels.size()), qoipp::error::ok);
            const qoipp::result r = enc.end();
            QOIPP_CHECK_EC(r.ec, qoipp::error::ok);
            const std::size_t calls = st.calls;
            enc = self_move(enc);
            QOIPP_CHECK_EC(enc.status(), qoipp::error::ok);
            const qoipp::result r2 = enc.end();
            QOIPP_CHECK_EC(r2.ec, qoipp::error::ok);
            QOIPP_CHECK_EQ(r2.size, r.size);
            QOIPP_CHECK_EQ(st.calls, calls);
            QOIPP_CHECK_EC(enc.append(nullptr, 0), qoipp::error::invalid_state);
        }
        {
            sink_state st;
            st.bytes.reserve(64);
            qoipp::encoder<capture_sink> enc = qoipp::encode_begin(to_desc(img), capture_sink(&st));
            std::uint8_t too_many[32] = {};
            QOIPP_CHECK_EC(enc.append(too_many, sizeof(too_many)), qoipp::error::wrong_size);
            const qoipp::result r = enc.end();
            QOIPP_CHECK_EC(r.ec, qoipp::error::wrong_size);
            enc = self_move(enc);
            QOIPP_CHECK_EC(enc.status(), qoipp::error::wrong_size);
            const qoipp::result r2 = enc.end();
            QOIPP_CHECK_EC(r2.ec, qoipp::error::wrong_size);
            QOIPP_CHECK_EQ(r2.size, r.size);
            QOIPP_CHECK_EC(enc.append(nullptr, 0), qoipp::error::wrong_size);
        }
    });

    subtest("encoder move from moved-from", [&]() {
        sink_state st;
        st.bytes.reserve(expected.size() + 64);
        qoipp::encoder<capture_sink> a = qoipp::encode_begin(to_desc(img), capture_sink(&st));
        QOIPP_CHECK_EC(a.append(img.pixels.data(), 4), qoipp::error::ok);
        qoipp::encoder<capture_sink> b = std::move(a);
        qoipp::encoder<capture_sink> c = std::move(a);
        QOIPP_CHECK_EC(c.status(), qoipp::error::invalid_state);
        QOIPP_CHECK_EC(c.append(nullptr, 0), qoipp::error::invalid_state);
        QOIPP_CHECK_EC(c.end().ec, qoipp::error::invalid_state);
        QOIPP_CHECK_EQ(c.end().size, static_cast<std::uint64_t>(0));

        sink_state st2;
        st2.bytes.reserve(64);
        qoipp::encoder<capture_sink> target = qoipp::encode_begin(to_desc(img), capture_sink(&st2));
        QOIPP_CHECK_EC(target.append(img.pixels.data(), 4), qoipp::error::ok);
        const std::size_t calls2 = st2.calls;
        const std::size_t bytes2 = st2.bytes.size();
        target = std::move(a);
        QOIPP_CHECK_EC(target.status(), qoipp::error::invalid_state);
        QOIPP_CHECK_EC(target.end().ec, qoipp::error::invalid_state);
        QOIPP_CHECK_EC(target.append(nullptr, 0), qoipp::error::invalid_state);
        QOIPP_CHECK_EQ(st2.calls, calls2);
        QOIPP_CHECK_EQ(st2.bytes.size(), bytes2);

        QOIPP_CHECK_EC(b.status(), qoipp::error::ok);
        QOIPP_CHECK_EC(b.append(img.pixels.data() + 4, img.pixels.size() - 4), qoipp::error::ok);
        QOIPP_CHECK_EC(b.end().ec, qoipp::error::ok);
        QOIPP_CHECK(st.bytes == expected);
    });

    subtest("decoder full lifecycle and move", [&]() {
        sink_state st;
        st.bytes.reserve(img.pixels.size() * 2 + 64);
        qoipp::decoder<capture_sink> dec = qoipp::decode_begin(capture_sink(&st), 0);
        QOIPP_CHECK_EC(dec.status(), qoipp::error::ok);
        QOIPP_CHECK(dec.image_desc() == nullptr);
        std::vector<std::uint8_t> empty_bytes;
        QOIPP_CHECK_EC(dec.append(empty_bytes.begin(), empty_bytes.end()), qoipp::error::ok);
        QOIPP_CHECK(dec.image_desc() == nullptr);
        QOIPP_CHECK_EQ(st.calls, static_cast<std::size_t>(0));
        QOIPP_CHECK_EC(dec.append(nullptr, 0), qoipp::error::ok);
        QOIPP_CHECK_EQ(st.calls, static_cast<std::size_t>(0));
        QOIPP_CHECK_EC(dec.append(expected.data(), 13), qoipp::error::ok);
        QOIPP_CHECK(dec.image_desc() == nullptr);
        QOIPP_CHECK_EQ(st.calls, static_cast<std::size_t>(0));

        const std::size_t calls_before = st.calls;
        const std::size_t bytes_before = st.bytes.size();
        qoipp::decoder<capture_sink> moved = std::move(dec);
        QOIPP_CHECK_EC(dec.status(), qoipp::error::invalid_state);
        QOIPP_CHECK(dec.image_desc() == nullptr);
        QOIPP_CHECK_EC(dec.append(expected.data(), expected.size()), qoipp::error::invalid_state);
        QOIPP_CHECK_EC(dec.append(nullptr, 0), qoipp::error::invalid_state);
        const qoipp::result dead = dec.end();
        QOIPP_CHECK_EC(dead.ec, qoipp::error::invalid_state);
        QOIPP_CHECK_EQ(dead.size, static_cast<std::uint64_t>(0));
        QOIPP_CHECK_EQ(st.calls, calls_before);
        QOIPP_CHECK_EQ(st.bytes.size(), bytes_before);
        QOIPP_CHECK(moved.image_desc() == nullptr);
        QOIPP_CHECK_EC(moved.append(expected.data() + 13, expected.size() - 13), qoipp::error::ok);
        QOIPP_CHECK(moved.image_desc() != nullptr);
        if (moved.image_desc()) {
            check_desc(*moved.image_desc(), to_desc(img));
        }
        const qoipp::result r = moved.end();
        QOIPP_CHECK_EC(r.ec, qoipp::error::ok);
        QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(img.pixels.size()));
        QOIPP_CHECK_MSG(st.bytes == img.pixels, first_difference(img.pixels, st.bytes));
        QOIPP_CHECK_EC(moved.status(), qoipp::error::ok);
        QOIPP_CHECK(moved.image_desc() != nullptr);
        const std::size_t calls_after = st.calls;
        const qoipp::result r2 = moved.end();
        QOIPP_CHECK_EC(r2.ec, qoipp::error::ok);
        QOIPP_CHECK_EQ(r2.size, r.size);
        QOIPP_CHECK_EQ(st.calls, calls_after);
        QOIPP_CHECK_EC(moved.append(expected.data(), 1), qoipp::error::invalid_state);
        QOIPP_CHECK_EC(moved.append(nullptr, 0), qoipp::error::invalid_state);
    });

    subtest("decoder move after header commit", [&]() {
        sink_state st;
        st.bytes.reserve(img.pixels.size() * 2 + 64);
        qoipp::decoder<capture_sink> dec = qoipp::decode_begin(capture_sink(&st), 4);
        QOIPP_CHECK_EC(dec.append(expected.data(), 14), qoipp::error::ok);
        QOIPP_CHECK(dec.image_desc() != nullptr);
        qoipp::decoder<capture_sink> moved = std::move(dec);
        QOIPP_CHECK(dec.image_desc() == nullptr);
        QOIPP_CHECK_EC(dec.status(), qoipp::error::invalid_state);
        QOIPP_CHECK(moved.image_desc() != nullptr);
        if (moved.image_desc()) {
            check_desc(*moved.image_desc(), to_desc(img));
            QOIPP_CHECK_EQ(moved.image_desc()->channels, static_cast<std::uint8_t>(4));
        }
        QOIPP_CHECK_EC(moved.append(expected.data() + 14, expected.size() - 14), qoipp::error::ok);
        const qoipp::result r = moved.end();
        QOIPP_CHECK_EC(r.ec, qoipp::error::ok);
        QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(img.pixels.size()));
        QOIPP_CHECK(st.bytes == img.pixels);
        QOIPP_CHECK(moved.image_desc() != nullptr);
    });

    subtest("decoder move assignment overwrites target without finalizing it", [&]() {
        const image other = make_image(3, 2, 3, 0, pattern::boundary, 53, "3x2");
        const std::vector<std::uint8_t> encoded_other = encode_ok(other);
        sink_state st_target;
        sink_state st_source;
        st_target.bytes.reserve(64);
        st_source.bytes.reserve(other.pixels.size() + 64);
        qoipp::decoder<capture_sink> target = qoipp::decode_begin(capture_sink(&st_target), 0);
        QOIPP_CHECK_EC(target.append(expected.data(), 13), qoipp::error::ok);
        QOIPP_CHECK(target.image_desc() == nullptr);
        qoipp::decoder<capture_sink> source = qoipp::decode_begin(capture_sink(&st_source), 0);
        QOIPP_CHECK_EC(source.append(encoded_other.data(), encoded_other.size()), qoipp::error::ok);
        QOIPP_CHECK(source.image_desc() != nullptr);
        const std::size_t target_calls = st_target.calls;
        const std::size_t target_bytes = st_target.bytes.size();
        target = std::move(source);
        QOIPP_CHECK_EQ(st_target.calls, target_calls);
        QOIPP_CHECK_EQ(st_target.bytes.size(), target_bytes);
        QOIPP_CHECK_EC(source.status(), qoipp::error::invalid_state);
        QOIPP_CHECK(source.image_desc() == nullptr);
        QOIPP_CHECK(target.image_desc() != nullptr);
        if (target.image_desc()) {
            check_desc(*target.image_desc(), to_desc(other));
        }
        QOIPP_CHECK_EC(target.status(), qoipp::error::ok);
        const qoipp::result r = target.end();
        QOIPP_CHECK_EC(r.ec, qoipp::error::ok);
        QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(other.pixels.size()));
        QOIPP_CHECK_MSG(st_source.bytes == other.pixels, first_difference(other.pixels, st_source.bytes));
        QOIPP_CHECK_EC(source.end().ec, qoipp::error::invalid_state);
        QOIPP_CHECK_EQ(source.end().size, static_cast<std::uint64_t>(0));
    });

    subtest("decoder self move assignment", [&]() {
        {
            sink_state st;
            st.bytes.reserve(img.pixels.size() * 2 + 64);
            qoipp::decoder<capture_sink> dec = qoipp::decode_begin(capture_sink(&st), 0);
            QOIPP_CHECK_EC(dec.append(expected.data(), 20), qoipp::error::ok);
            QOIPP_CHECK(dec.image_desc() != nullptr);
            const qoipp::desc before = *dec.image_desc();
            const std::size_t calls = st.calls;
            const std::size_t bytes = st.bytes.size();
            dec = self_move(dec);
            QOIPP_CHECK_EC(dec.status(), qoipp::error::ok);
            QOIPP_CHECK(dec.image_desc() != nullptr);
            if (dec.image_desc()) {
                check_desc(*dec.image_desc(), before);
            }
            QOIPP_CHECK_EQ(st.calls, calls);
            QOIPP_CHECK_EQ(st.bytes.size(), bytes);
            QOIPP_CHECK_EC(dec.append(expected.data() + 20, expected.size() - 20), qoipp::error::ok);
            const qoipp::result r = dec.end();
            QOIPP_CHECK_EC(r.ec, qoipp::error::ok);
            QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(img.pixels.size()));
            QOIPP_CHECK(st.bytes == img.pixels);
        }
        {
            sink_state st;
            st.bytes.reserve(img.pixels.size() * 2 + 64);
            qoipp::decoder<capture_sink> dec = qoipp::decode_begin(capture_sink(&st), 0);
            QOIPP_CHECK_EC(dec.append(expected.data(), expected.size()), qoipp::error::ok);
            const qoipp::result r = dec.end();
            QOIPP_CHECK_EC(r.ec, qoipp::error::ok);
            const std::size_t calls = st.calls;
            dec = self_move(dec);
            QOIPP_CHECK_EC(dec.status(), qoipp::error::ok);
            QOIPP_CHECK(dec.image_desc() != nullptr);
            const qoipp::result r2 = dec.end();
            QOIPP_CHECK_EC(r2.ec, qoipp::error::ok);
            QOIPP_CHECK_EQ(r2.size, r.size);
            QOIPP_CHECK_EQ(st.calls, calls);
            QOIPP_CHECK(st.bytes == img.pixels);
        }
        {
            const std::vector<std::uint8_t> bad = make_stream(2, 1, 3, 0,
                std::vector<std::uint8_t>{0x7F, 0xC1});
            sink_state st;
            st.bytes.reserve(64);
            qoipp::decoder<capture_sink> dec = qoipp::decode_begin(capture_sink(&st), 0);
            QOIPP_CHECK_EC(dec.append(bad.data(), bad.size()), qoipp::error::invalid_data);
            const qoipp::result r = dec.end();
            QOIPP_CHECK_EC(r.ec, qoipp::error::invalid_data);
            dec = self_move(dec);
            QOIPP_CHECK_EC(dec.status(), qoipp::error::invalid_data);
            QOIPP_CHECK(dec.image_desc() != nullptr);
            const qoipp::result r2 = dec.end();
            QOIPP_CHECK_EC(r2.ec, qoipp::error::invalid_data);
            QOIPP_CHECK_EQ(r2.size, r.size);
            QOIPP_CHECK_EC(dec.append(nullptr, 0), qoipp::error::invalid_data);
        }
    });

    subtest("decoder move from moved-from", [&]() {
        sink_state st;
        st.bytes.reserve(img.pixels.size() * 2 + 64);
        qoipp::decoder<capture_sink> a = qoipp::decode_begin(capture_sink(&st), 0);
        QOIPP_CHECK_EC(a.append(expected.data(), 10), qoipp::error::ok);
        qoipp::decoder<capture_sink> b = std::move(a);
        qoipp::decoder<capture_sink> c = std::move(a);
        QOIPP_CHECK_EC(c.status(), qoipp::error::invalid_state);
        QOIPP_CHECK(c.image_desc() == nullptr);
        QOIPP_CHECK_EC(c.append(nullptr, 0), qoipp::error::invalid_state);
        QOIPP_CHECK_EC(c.end().ec, qoipp::error::invalid_state);

        sink_state st2;
        st2.bytes.reserve(64);
        qoipp::decoder<capture_sink> target = qoipp::decode_begin(capture_sink(&st2), 0);
        target = std::move(a);
        QOIPP_CHECK_EC(target.status(), qoipp::error::invalid_state);
        QOIPP_CHECK(target.image_desc() == nullptr);
        QOIPP_CHECK_EC(target.end().ec, qoipp::error::invalid_state);
        QOIPP_CHECK_EQ(st2.calls, static_cast<std::size_t>(0));

        QOIPP_CHECK_EC(b.append(expected.data() + 10, expected.size() - 10), qoipp::error::ok);
        const qoipp::result r = b.end();
        QOIPP_CHECK_EC(r.ec, qoipp::error::ok);
        QOIPP_CHECK(st.bytes == img.pixels);
    });

    subtest("move-only sink streams", [&]() {
        sink_state est;
        est.bytes.reserve(expected.size() + 64);
        qoipp::encoder<move_only_sink> enc = qoipp::encode_begin(to_desc(img), move_only_sink(&est));
        QOIPP_CHECK_EC(enc.append(img.pixels.data(), 5), qoipp::error::ok);
        qoipp::encoder<move_only_sink> enc2 = std::move(enc);
        QOIPP_CHECK_EC(enc2.append(img.pixels.data() + 5, img.pixels.size() - 5), qoipp::error::ok);
        const qoipp::result er = enc2.end();
        QOIPP_CHECK_EC(er.ec, qoipp::error::ok);
        QOIPP_CHECK_EQ(er.size, static_cast<std::uint64_t>(expected.size()));
        QOIPP_CHECK(est.bytes == expected);
        QOIPP_CHECK_EQ(est.zero_length_calls, static_cast<std::size_t>(0));

        sink_state dst;
        dst.bytes.reserve(img.pixels.size() * 2 + 64);
        qoipp::decoder<move_only_sink> dec = qoipp::decode_begin(move_only_sink(&dst), 0);
        QOIPP_CHECK_EC(dec.append(expected.data(), expected.size()), qoipp::error::ok);
        qoipp::decoder<move_only_sink> dec2 = std::move(dec);
        const qoipp::result dr = dec2.end();
        QOIPP_CHECK_EC(dr.ec, qoipp::error::ok);
        QOIPP_CHECK_EQ(dr.size, static_cast<std::uint64_t>(img.pixels.size()));
        QOIPP_CHECK(dst.bytes == img.pixels);
        QOIPP_CHECK_EQ(dst.zero_length_calls, static_cast<std::size_t>(0));
    });
}

QOIPP_TEST(stream_exceptions) {
    const image img = make_image(4, 4, 4, 0, pattern::gradient, 61, "4x4 gradient rgba");
    const std::vector<std::uint8_t> encoded = encode_ok(img);
    const std::vector<std::uint8_t> expected_pixels = decode_ok(encoded, 0);

    subtest("decoder append iterator throws at every operation", [&]() {
        throwing_source dry(encoded.data(), encoded.size(), static_cast<std::size_t>(-1));
        throwing_input_iterator dry_first(&dry, 0);
        throwing_input_iterator dry_last(&dry, encoded.size());
        {
            sink_state st;
            st.bytes.reserve(expected_pixels.size() + 64);
            qoipp::decoder<capture_sink> dec = qoipp::decode_begin(capture_sink(&st), 0);
            QOIPP_CHECK_EC(dec.append(dry_first, dry_last), qoipp::error::ok);
            QOIPP_CHECK_EC(dec.end().ec, qoipp::error::ok);
        }
        const std::size_t total_ops = dry.ops;
        QOIPP_CHECK_GT(total_ops, static_cast<std::size_t>(0));

        for (std::size_t throw_at = 0; throw_at <= total_ops; ++throw_at) {
            subtest(std::string("throw_at=") + std::to_string(throw_at), [&]() {
                throwing_source src(encoded.data(), encoded.size(), throw_at);
                throwing_input_iterator first(&src, 0);
                throwing_input_iterator last(&src, encoded.size());
                sink_state st;
                st.bytes.reserve(expected_pixels.size() + 64);
                qoipp::decoder<capture_sink> dec = qoipp::decode_begin(capture_sink(&st), 0);
                bool threw = false;
                try {
                    const qoipp::error ec = dec.append(first, last);
                    QOIPP_CHECK_EC(ec, qoipp::error::ok);
                } catch (const test_exception& error) {
                    QOIPP_CHECK_EQ(error.code, 7);
                    threw = true;
                }
                const bool expected_throw = throw_at < total_ops;
                QOIPP_CHECK_EQ(threw, expected_throw);
                if (threw) {
                    QOIPP_CHECK_EC(dec.status(), qoipp::error::caller_exception);
                    const std::size_t calls_after = st.calls;
                    const std::size_t bytes_after = st.bytes.size();
                    QOIPP_CHECK_EC(dec.append(nullptr, 0), qoipp::error::caller_exception);
                    QOIPP_CHECK_EC(dec.append(encoded.data(), encoded.size()), qoipp::error::caller_exception);
                    throwing_source probe(encoded.data(), encoded.size(), 0);
                    throwing_input_iterator probe_first(&probe, 0);
                    throwing_input_iterator probe_last(&probe, encoded.size());
                    QOIPP_CHECK_EC(dec.append(probe_first, probe_last), qoipp::error::caller_exception);
                    QOIPP_CHECK_EQ(probe.ops, static_cast<std::size_t>(0));
                    if (dec.image_desc() != nullptr) {
                        check_desc(*dec.image_desc(), to_desc(img));
                    }
                    QOIPP_CHECK_EQ(st.calls, calls_after);
                    QOIPP_CHECK_EQ(st.zero_length_calls, static_cast<std::size_t>(0));
                    QOIPP_CHECK_MSG(is_prefix(st.bytes, expected_pixels),
                                    "partial sink output is not a pixel prefix: " + hex(st.bytes));
                    const qoipp::result r = dec.end();
                    QOIPP_CHECK_EC(r.ec, qoipp::error::caller_exception);
                    QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(bytes_after));
                    QOIPP_CHECK_EQ(st.bytes.size(), bytes_after);
                    QOIPP_CHECK_EQ(st.calls, calls_after);
                    const qoipp::result r2 = dec.end();
                    QOIPP_CHECK_EC(r2.ec, qoipp::error::caller_exception);
                    QOIPP_CHECK_EQ(r2.size, r.size);
                } else {
                    QOIPP_CHECK_EC(dec.status(), qoipp::error::ok);
                    QOIPP_CHECK(dec.image_desc() != nullptr);
                    const qoipp::result r = dec.end();
                    QOIPP_CHECK_EC(r.ec, qoipp::error::ok);
                    QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(expected_pixels.size()));
                    QOIPP_CHECK(st.bytes == expected_pixels);
                }
            });
        }
    });

    subtest("decoder header commit with same-append exception", [&]() {
        {
            // Input range ends after 13 header bytes; throwing anywhere keeps image_desc null.
            throwing_source dry(encoded.data(), 13, static_cast<std::size_t>(-1));
            throwing_input_iterator dry_first(&dry, 0);
            throwing_input_iterator dry_last(&dry, 13);
            sink_state st;
            st.bytes.reserve(64);
            qoipp::decoder<capture_sink> dec = qoipp::decode_begin(capture_sink(&st), 0);
            QOIPP_CHECK_EC(dec.append(dry_first, dry_last), qoipp::error::ok);
            QOIPP_CHECK(dec.image_desc() == nullptr);
            const std::size_t ops13 = dry.ops;
            for (std::size_t throw_at = 0; throw_at <= ops13; ++throw_at) {
                throwing_source src(encoded.data(), 13, throw_at);
                throwing_input_iterator first(&src, 0);
                throwing_input_iterator last(&src, 13);
                sink_state st2;
                st2.bytes.reserve(64);
                qoipp::decoder<capture_sink> dec2 = qoipp::decode_begin(capture_sink(&st2), 0);
                bool threw = false;
                try {
                    (void)dec2.append(first, last);
                } catch (const test_exception&) {
                    threw = true;
                }
                QOIPP_CHECK_EQ(threw, throw_at < ops13);
                if (threw) {
                    QOIPP_CHECK_EC(dec2.status(), qoipp::error::caller_exception);
                    QOIPP_CHECK(dec2.image_desc() == nullptr);
                    const qoipp::result r = dec2.end();
                    QOIPP_CHECK_EC(r.ec, qoipp::error::caller_exception);
                    QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(0));
                    QOIPP_CHECK_EQ(st2.calls, static_cast<std::size_t>(0));
                }
            }
        }
        {
            // Header parsed by pointer append; a throwing iterator on the following chunk bytes
            // propagates and preserves image_desc and the caller_exception state.
            sink_state st;
            st.bytes.reserve(expected_pixels.size() + 64);
            qoipp::decoder<capture_sink> dec = qoipp::decode_begin(capture_sink(&st), 0);
            QOIPP_CHECK_EC(dec.append(encoded.data(), 14), qoipp::error::ok);
            QOIPP_CHECK(dec.image_desc() != nullptr);
            throwing_source src(encoded.data() + 14, encoded.size() - 14, 1);
            throwing_input_iterator first(&src, 0);
            throwing_input_iterator last(&src, encoded.size() - 14);
            bool threw = false;
            try {
                (void)dec.append(first, last);
            } catch (const test_exception& error) {
                QOIPP_CHECK_EQ(error.code, 7);
                threw = true;
            }
            QOIPP_CHECK(threw);
            QOIPP_CHECK_EC(dec.status(), qoipp::error::caller_exception);
            QOIPP_CHECK(dec.image_desc() != nullptr);
            if (dec.image_desc()) {
                check_desc(*dec.image_desc(), to_desc(img));
            }
            const qoipp::result r = dec.end();
            QOIPP_CHECK_EC(r.ec, qoipp::error::caller_exception);
            QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(st.bytes.size()));
            QOIPP_CHECK(is_prefix(st.bytes, expected_pixels));
        }
        {
            // Same append parses the header and then throws while reading chunk/marker bytes.
            throwing_source dry(encoded.data(), 14, static_cast<std::size_t>(-1));
            throwing_input_iterator dry_first(&dry, 0);
            throwing_input_iterator dry_last(&dry, 14);
            sink_state dst;
            dst.bytes.reserve(64);
            qoipp::decoder<capture_sink> ddec = qoipp::decode_begin(capture_sink(&dst), 0);
            QOIPP_CHECK_EC(ddec.append(dry_first, dry_last), qoipp::error::ok);
            const std::size_t header_ops = dry.ops;
            QOIPP_CHECK_GT(header_ops + 4, header_ops);
            const std::size_t throw_at = header_ops + 4;
            throwing_source src(encoded.data(), encoded.size(), throw_at);
            throwing_input_iterator first(&src, 0);
            throwing_input_iterator last(&src, encoded.size());
            sink_state st;
            st.bytes.reserve(expected_pixels.size() + 64);
            qoipp::decoder<capture_sink> dec = qoipp::decode_begin(capture_sink(&st), 0);
            bool threw = false;
            try {
                (void)dec.append(first, last);
            } catch (const test_exception& error) {
                QOIPP_CHECK_EQ(error.code, 7);
                threw = true;
            }
            QOIPP_CHECK(threw);
            QOIPP_CHECK_EC(dec.status(), qoipp::error::caller_exception);
            QOIPP_CHECK(dec.image_desc() != nullptr);
            if (dec.image_desc()) {
                check_desc(*dec.image_desc(), to_desc(img));
            }
            const qoipp::result r = dec.end();
            QOIPP_CHECK_EC(r.ec, qoipp::error::caller_exception);
            QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(st.bytes.size()));
            QOIPP_CHECK(is_prefix(st.bytes, expected_pixels));
        }
    });

    subtest("encoder append iterator throws at every operation", [&]() {
        const image pix = make_image(3, 2, 4, 0, pattern::boundary, 62, "3x2");
        const std::vector<std::uint8_t> expected_encoded = encode_ok(pix);
        throwing_source dry(pix.pixels.data(), pix.pixels.size(), static_cast<std::size_t>(-1));
        throwing_input_iterator dry_first(&dry, 0);
        throwing_input_iterator dry_last(&dry, pix.pixels.size());
        {
            sink_state st;
            st.bytes.reserve(expected_encoded.size() + 64);
            qoipp::encoder<capture_sink> enc = qoipp::encode_begin(to_desc(pix), capture_sink(&st));
            QOIPP_CHECK_EC(enc.append(dry_first, dry_last), qoipp::error::ok);
            QOIPP_CHECK_EC(enc.end().ec, qoipp::error::ok);
        }
        const std::size_t total_ops = dry.ops;
        QOIPP_CHECK_GT(total_ops, static_cast<std::size_t>(0));
        for (std::size_t throw_at = 0; throw_at <= total_ops; ++throw_at) {
            subtest(std::string("throw_at=") + std::to_string(throw_at), [&]() {
                throwing_source src(pix.pixels.data(), pix.pixels.size(), throw_at);
                throwing_input_iterator first(&src, 0);
                throwing_input_iterator last(&src, pix.pixels.size());
                sink_state st;
                st.bytes.reserve(expected_encoded.size() + 64);
                qoipp::encoder<capture_sink> enc = qoipp::encode_begin(to_desc(pix), capture_sink(&st));
                bool threw = false;
                try {
                    const qoipp::error ec = enc.append(first, last);
                    QOIPP_CHECK_EC(ec, qoipp::error::ok);
                } catch (const test_exception& error) {
                    QOIPP_CHECK_EQ(error.code, 7);
                    threw = true;
                }
                const bool expected_throw = throw_at < total_ops;
                QOIPP_CHECK_EQ(threw, expected_throw);
                if (threw) {
                    QOIPP_CHECK_EC(enc.status(), qoipp::error::caller_exception);
                    const std::size_t calls_after = st.calls;
                    const std::size_t bytes_after = st.bytes.size();
                    QOIPP_CHECK_GE(bytes_after, static_cast<std::size_t>(14));
                    QOIPP_CHECK_MSG(is_prefix(st.bytes, expected_encoded),
                                    "partial encoder output is not a prefix of the full encoding: " +
                                        hex(st.bytes) + " vs " + hex(expected_encoded));
                    QOIPP_CHECK_EC(enc.append(nullptr, 0), qoipp::error::caller_exception);
                    QOIPP_CHECK_EC(enc.append(pix.pixels.data(), pix.pixels.size()), qoipp::error::caller_exception);
                    throwing_source probe(pix.pixels.data(), pix.pixels.size(), 0);
                    throwing_input_iterator probe_first(&probe, 0);
                    throwing_input_iterator probe_last(&probe, pix.pixels.size());
                    QOIPP_CHECK_EC(enc.append(probe_first, probe_last), qoipp::error::caller_exception);
                    QOIPP_CHECK_EQ(probe.ops, static_cast<std::size_t>(0));
                    const qoipp::result r = enc.end();
                    QOIPP_CHECK_EC(r.ec, qoipp::error::caller_exception);
                    QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(bytes_after));
                    QOIPP_CHECK_EQ(st.calls, calls_after);
                    QOIPP_CHECK_EQ(st.bytes.size(), bytes_after);
                    QOIPP_CHECK_EQ(st.zero_length_calls, static_cast<std::size_t>(0));
                    const qoipp::result r2 = enc.end();
                    QOIPP_CHECK_EC(r2.ec, qoipp::error::caller_exception);
                    QOIPP_CHECK_EQ(r2.size, r.size);
                } else {
                    QOIPP_CHECK_EC(enc.status(), qoipp::error::ok);
                    const qoipp::result r = enc.end();
                    QOIPP_CHECK_EC(r.ec, qoipp::error::ok);
                    QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(expected_encoded.size()));
                    QOIPP_CHECK(st.bytes == expected_encoded);
                }
            });
        }
    });

    subtest("encoder random access iterator throw counts direct writes", [&]() {
        image pix;
        pix.width = 2;
        pix.height = 1;
        pix.channels = 3;
        pix.colorspace = 0;
        pix.pixels = {200, 100, 50, 20, 30, 40};
        pix.name = "2x1 throwing rgb";
        const std::vector<std::uint8_t> expected = encode_ok(pix);
        QOIPP_CHECK_GE(expected.size(), static_cast<std::size_t>(18));
        QOIPP_CHECK_EQ(expected[14], static_cast<std::uint8_t>(0xfe));
        const unsigned capacities[2] = {30u, 29u};
        for (unsigned capacity : capacities) {
            throwing_source src(pix.pixels.data(), pix.pixels.size(), 3);
            throwing_random_access_iterator first(&src, 0);
            throwing_random_access_iterator last(&src, pix.pixels.size());
            std::vector<std::uint8_t> storage(capacity, 0);
            qoipp::encoder<qoipp::buffer_sink> enc = qoipp::encode_begin(
                to_desc(pix), qoipp::buffer_sink{qoipp::byte_buffer{storage.data(), storage.size()}});
            bool threw = false;
            try {
                const qoipp::error ec = enc.append(first, last);
                QOIPP_CHECK_EC(ec, qoipp::error::ok);
            } catch (const test_exception& error) {
                QOIPP_CHECK_EQ(error.code, 7);
                threw = true;
            }
            QOIPP_CHECK(threw);
            QOIPP_CHECK_EC(enc.status(), qoipp::error::caller_exception);
            const qoipp::result r = enc.end();
            QOIPP_CHECK_EC(r.ec, qoipp::error::caller_exception);
            QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(18));
            QOIPP_CHECK(std::equal(expected.begin(), expected.begin() + 18, storage.begin()));
        }
    });

    subtest("decoder random access iterator throws inside a chunk after direct writes", [&]() {
        const auto stream = make_stream(2, 1, 4, 0, {0x7f, 0xff, 2, 3, 4, 5});
        std::vector<std::uint8_t> out(8, 0xee);
        auto dec = qoipp::decode_begin(qoipp::buffer_sink{mutable_buffer(out)}, 4);
        // Throw on the green channel of the second pixel, after the DIFF was emitted.
        throwing_source src(stream.data(), stream.size(), 17);
        bool threw = false;
        try {
            dec.append(throwing_random_access_iterator(&src, 0),
                       throwing_random_access_iterator(&src, stream.size()));
        } catch (const test_exception& error) {
            QOIPP_CHECK_EQ(error.code, 7);
            threw = true;
        }
        QOIPP_CHECK(threw);
        const auto result = dec.end();
        QOIPP_CHECK_EC(result.ec, qoipp::error::caller_exception);
        QOIPP_CHECK_EQ(result.size, 4u);
        const std::vector<std::uint8_t> expected = {1, 1, 1, 255, 0xee, 0xee, 0xee, 0xee};
        QOIPP_CHECK(out == expected);
    });

    subtest("iterator copy failure is guarded by public append", [&]() {
        image pix;
        pix.width = 1;
        pix.height = 1;
        pix.channels = 3;
        pix.colorspace = 0;
        pix.pixels = {200, 100, 50};
        pix.name = "1x1 copy throw rgb";
        const std::vector<std::uint8_t> encoded = encode_ok(pix);
        {
            copy_throw_state state(pix.pixels.data(), pix.pixels.size(), 0);
            throwing_copy_iterator first(&state, 0);
            throwing_copy_iterator last(&state, pix.pixels.size());
            std::uint8_t storage[26] = {};
            qoipp::encoder<qoipp::buffer_sink> enc = qoipp::encode_begin(
                to_desc(pix), qoipp::buffer_sink{{storage, sizeof(storage)}});
            bool threw = false;
            try {
                enc.append(std::move(first), std::move(last));
            } catch (const test_exception& error) {
                QOIPP_CHECK_EQ(error.code, 11);
                threw = true;
            }
            QOIPP_CHECK(threw);
            QOIPP_CHECK_EC(enc.status(), qoipp::error::caller_exception);
            const qoipp::result r = enc.end();
            QOIPP_CHECK_EC(r.ec, qoipp::error::caller_exception);
            QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(14));
        }
        {
            copy_throw_state state(encoded.data(), encoded.size(), 0);
            throwing_copy_iterator first(&state, 0);
            throwing_copy_iterator last(&state, encoded.size());
            std::uint8_t output[3] = {};
            qoipp::decoder<qoipp::buffer_sink> dec = qoipp::decode_begin(
                qoipp::buffer_sink{{output, sizeof(output)}}, 0);
            bool threw = false;
            try {
                dec.append(std::move(first), std::move(last));
            } catch (const test_exception& error) {
                QOIPP_CHECK_EQ(error.code, 11);
                threw = true;
            }
            QOIPP_CHECK(threw);
            QOIPP_CHECK_EC(dec.status(), qoipp::error::caller_exception);
            QOIPP_CHECK(dec.image_desc() == nullptr);
            const qoipp::result r = dec.end();
            QOIPP_CHECK_EC(r.ec, qoipp::error::caller_exception);
            QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(0));
        }
    });
}

QOIPP_TEST(stream_oversize_non_random_access_iterators) {
    image pix;
    pix.width = 1;
    pix.height = 1;
    pix.channels = 3;
    pix.colorspace = 0;
    pix.pixels = {200, 100, 50};
    pix.name = "1x1 oversize rgb";
    const std::vector<std::uint8_t> expected = encode_ok(pix);
    const std::vector<std::uint8_t> too_many = {200, 100, 50, 4};
    QOIPP_CHECK_GE(expected.size(), static_cast<std::size_t>(18));
    QOIPP_CHECK_EQ(expected[14], static_cast<std::uint8_t>(0xfe));
    {
        std::uint8_t storage[64] = {};
        qoipp::encoder<qoipp::buffer_sink> enc = qoipp::encode_begin(
            to_desc(pix), qoipp::buffer_sink{{storage, sizeof(storage)}});
        QOIPP_CHECK_EC(enc.append(too_many.begin(), too_many.end()), qoipp::error::wrong_size);
        QOIPP_CHECK_EC(enc.status(), qoipp::error::wrong_size);
        const qoipp::result r = enc.end();
        QOIPP_CHECK_EC(r.ec, qoipp::error::wrong_size);
        QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(14));
    }
    {
        std::list<std::uint8_t> bytes(too_many.begin(), too_many.end());
        std::uint8_t storage[64] = {};
        qoipp::encoder<qoipp::buffer_sink> enc = qoipp::encode_begin(
            to_desc(pix), qoipp::buffer_sink{{storage, sizeof(storage)}});
        QOIPP_CHECK_EC(enc.append(bytes.begin(), bytes.end()), qoipp::error::wrong_size);
        QOIPP_CHECK_EC(enc.status(), qoipp::error::wrong_size);
        const qoipp::result r = enc.end();
        QOIPP_CHECK_EC(r.ec, qoipp::error::wrong_size);
        QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(18));
        QOIPP_CHECK(std::equal(expected.begin(), expected.begin() + 18, storage));
    }
    {
        std::list<std::uint8_t> bytes(too_many.begin(), too_many.end());
        std::uint8_t storage[14] = {};
        qoipp::encoder<qoipp::buffer_sink> enc = qoipp::encode_begin(
            to_desc(pix), qoipp::buffer_sink{{storage, sizeof(storage)}});
        QOIPP_CHECK_EC(enc.append(bytes.begin(), bytes.end()), qoipp::error::sink_error);
        QOIPP_CHECK_EC(enc.status(), qoipp::error::sink_error);
        const qoipp::result r = enc.end();
        QOIPP_CHECK_EC(r.ec, qoipp::error::sink_error);
        QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(14));
    }
}

QOIPP_TEST(stream_sink_contract) {
    const image img = make_image(2, 2, 3, 0, pattern::gradient, 71, "2x2 gradient rgb");
    const std::vector<std::uint8_t> encoded = encode_ok(img);
    const std::vector<std::uint8_t> pixels = decode_ok(encoded, 0);

    subtest("custom capture sink success", [&]() {
        sink_state est;
        est.bytes.reserve(encoded.size() + 64);
        qoipp::encoder<capture_sink> enc = qoipp::encode_begin(to_desc(img), capture_sink(&est));
        QOIPP_CHECK_EC(enc.append(img.pixels.data(), img.pixels.size()), qoipp::error::ok);
        const qoipp::result r = enc.end();
        QOIPP_CHECK_EC(r.ec, qoipp::error::ok);
        QOIPP_CHECK_EQ(est.zero_length_calls, static_cast<std::size_t>(0));
        QOIPP_CHECK_GE(est.calls, static_cast<std::size_t>(1));
        QOIPP_CHECK_EQ(est.bytes.size(), static_cast<std::size_t>(r.size));
        QOIPP_CHECK(est.bytes == encoded);

        sink_state dst;
        dst.bytes.reserve(pixels.size() + 64);
        qoipp::decoder<capture_sink> dec = qoipp::decode_begin(capture_sink(&dst), 0);
        QOIPP_CHECK_EC(dec.append(encoded.data(), encoded.size()), qoipp::error::ok);
        const qoipp::result dr = dec.end();
        QOIPP_CHECK_EC(dr.ec, qoipp::error::ok);
        QOIPP_CHECK_EQ(dst.zero_length_calls, static_cast<std::size_t>(0));
        QOIPP_CHECK_GE(dst.calls, static_cast<std::size_t>(1));
        QOIPP_CHECK_EQ(dst.bytes.size(), static_cast<std::size_t>(dr.size));
        QOIPP_CHECK(dst.bytes == pixels);
    });

    subtest("buffer_sink write contract", [&]() {
        std::uint8_t storage[8] = {};
        qoipp::buffer_sink sink{{storage, sizeof(storage)}};
        const std::uint8_t data[8] = {1, 2, 3, 4, 5, 6, 7, 8};
        QOIPP_CHECK(sink.write(data, 4));
        QOIPP_CHECK(sink.write(data + 4, 4));
        QOIPP_CHECK(!sink.write(data, 1));
        QOIPP_CHECK_EQ(storage[0], static_cast<std::uint8_t>(1));
        QOIPP_CHECK_EQ(storage[7], static_cast<std::uint8_t>(8));
        qoipp::buffer_sink empty{{nullptr, 0}};
        QOIPP_CHECK(!empty.write(data, 1));
    });

    subtest("sink failure stops writes", [&]() {
        sink_state st;
        st.bytes.reserve(encoded.size() + 64);
        st.fail_on_call = 1;
        qoipp::decoder<capture_sink> dec = qoipp::decode_begin(capture_sink(&st), 0);
        QOIPP_CHECK_EC(dec.append(encoded.data(), encoded.size()), qoipp::error::sink_error);
        const std::size_t calls = st.calls;
        const qoipp::result r = dec.end();
        QOIPP_CHECK_EC(r.ec, qoipp::error::sink_error);
        QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(0));
        QOIPP_CHECK_EQ(st.calls, calls);
        QOIPP_CHECK_EQ(st.zero_length_calls, static_cast<std::size_t>(0));
        QOIPP_CHECK(st.bytes.empty());
    });
}

QOIPP_TEST(stream_image_desc_and_type_traits) {
    const image img = make_image(3, 2, 3, 1, pattern::boundary, 81, "3x2 rgb linear");
    const std::vector<std::uint8_t> encoded = encode_ok(img);

    subtest("image_desc lifetime", [&]() {
        for (int mode = 0; mode < 2; ++mode) {
            const unsigned channels = mode == 0 ? 3u : 4u;
            sink_state st;
            st.bytes.reserve(img.pixels.size() * 2 + 64);
            qoipp::decoder<capture_sink> dec = qoipp::decode_begin(capture_sink(&st), channels);
            QOIPP_CHECK(dec.image_desc() == nullptr);
            QOIPP_CHECK_EC(dec.append(encoded.data(), 14), qoipp::error::ok);
            QOIPP_CHECK(dec.image_desc() != nullptr);
            if (dec.image_desc()) {
                check_desc(*dec.image_desc(), to_desc(img));
                QOIPP_CHECK_EQ(dec.image_desc()->channels, static_cast<std::uint8_t>(3));
            }
            QOIPP_CHECK_EC(dec.append(encoded.data() + 14, encoded.size() - 14), qoipp::error::ok);
            const qoipp::result r = dec.end();
            QOIPP_CHECK_EC(r.ec, qoipp::error::ok);
            QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(img.pixels.size() / 3 * channels));
            QOIPP_CHECK(dec.image_desc() != nullptr);
            if (dec.image_desc()) {
                check_desc(*dec.image_desc(), to_desc(img));
                QOIPP_CHECK_EQ(dec.image_desc()->channels, static_cast<std::uint8_t>(3));
            }
        }
    });

    subtest("stream copy and default construction are disabled", [&]() {
        using enc_t = qoipp::encoder<sink_for_traits>;
        using dec_t = qoipp::decoder<sink_for_traits>;
        static_assert(!std::is_default_constructible<enc_t>::value, "encoder must not be default constructible");
        static_assert(!std::is_default_constructible<dec_t>::value, "decoder must not be default constructible");
        static_assert(!std::is_copy_constructible<enc_t>::value, "encoder must not be copy constructible");
        static_assert(!std::is_copy_assignable<enc_t>::value, "encoder must not be copy assignable");
        static_assert(!std::is_copy_constructible<dec_t>::value, "decoder must not be copy constructible");
        static_assert(!std::is_copy_assignable<dec_t>::value, "decoder must not be copy assignable");
        static_assert(std::is_move_constructible<enc_t>::value, "encoder must be move constructible");
        static_assert(std::is_move_assignable<enc_t>::value, "encoder must be move assignable");
        static_assert(std::is_move_constructible<dec_t>::value, "decoder must be move constructible");
        static_assert(std::is_move_assignable<dec_t>::value, "decoder must be move assignable");
        using enc_move_only = qoipp::encoder<move_only_sink>;
        using dec_move_only = qoipp::decoder<move_only_sink>;
        static_assert(std::is_move_constructible<enc_move_only>::value, "encoder must support move-only sinks");
        static_assert(std::is_move_assignable<enc_move_only>::value, "encoder must support move-only sinks");
        static_assert(std::is_move_constructible<dec_move_only>::value, "decoder must support move-only sinks");
        static_assert(std::is_move_assignable<dec_move_only>::value, "decoder must support move-only sinks");
        static_assert(!std::is_copy_constructible<enc_move_only>::value, "encoder with move-only sink is not copyable");
        static_assert(!std::is_copy_constructible<dec_move_only>::value, "decoder with move-only sink is not copyable");
        QOIPP_CHECK(true);
    });
}
