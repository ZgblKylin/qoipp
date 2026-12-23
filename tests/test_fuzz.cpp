#include "test_data.hpp"
#include "qoi_reference.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

using namespace qoipp_test;

namespace {

std::size_t env_size(const char* name, std::size_t fallback) {
    const char* text = std::getenv(name);
    if (!text || !*text) {
        return fallback;
    }
    char* end = nullptr;
    const unsigned long long value = std::strtoull(text, &end, 0);
    if (end == text || value == 0) {
        return fallback;
    }
    return static_cast<std::size_t>(value);
}

std::uint64_t env_seed(const char* name, std::uint64_t fallback) {
    const char* text = std::getenv(name);
    if (!text || !*text) {
        return fallback;
    }
    char* end = nullptr;
    const unsigned long long value = std::strtoull(text, &end, 0);
    if (end == text) {
        return fallback;
    }
    return static_cast<std::uint64_t>(value);
}

std::vector<std::size_t> random_sizes(rng& random, std::size_t length) {
    std::vector<std::size_t> cuts;
    cuts.push_back(0);
    cuts.push_back(length);
    if (length > 1) {
        const std::size_t extra = random.below(10);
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

image random_image(rng& random, std::size_t index) {
    std::uint32_t width = 1 + random.below(32);
    std::uint32_t height = 1 + random.below(32);
    while (static_cast<std::uint64_t>(width) * height > 1024) {
        height = 1 + random.below(16);
    }
    const std::uint8_t channels = (random.next() & 1ull) ? 4 : 3;
    const std::uint8_t colorspace = static_cast<std::uint8_t>(random.next() & 1ull);
    const pattern pat = static_cast<pattern>(static_cast<int>(random.below(10)));
    return make_image(width, height, channels, colorspace, pat, random.next(),
                      "fuzz#" + std::to_string(index));
}

bool is_prefix(const std::vector<std::uint8_t>& prefix, const std::vector<std::uint8_t>& full) {
    return prefix.size() <= full.size() &&
           std::equal(prefix.begin(), prefix.end(), full.begin());
}

void check_desc(const qoipp::desc& desc, const ref_desc& expected) {
    QOIPP_CHECK_EQ(desc.width, expected.width);
    QOIPP_CHECK_EQ(desc.height, expected.height);
    QOIPP_CHECK_EQ(desc.channels, expected.channels);
    QOIPP_CHECK_EQ(desc.colorspace, expected.colorspace);
}

void check_encode_splits(const image& img, const std::vector<std::size_t>& sizes,
                         const std::vector<std::uint8_t>& expected) {
    sink_state st;
    st.bytes.reserve(expected.size() + 32);
    qoipp::encoder<capture_sink> enc = qoipp::encode_begin(to_desc(img), capture_sink(&st));
    QOIPP_CHECK_EC(enc.status(), qoipp::error::ok);
    std::size_t pos = 0;
    for (std::size_t i = 0; i < sizes.size(); ++i) {
        const std::size_t len = sizes[i];
        if (len == 0) {
            QOIPP_CHECK_EC(enc.append(nullptr, 0), qoipp::error::ok);
        } else {
            QOIPP_CHECK_EC(enc.append(img.pixels.data() + pos, len), qoipp::error::ok);
        }
        pos += len;
    }
    QOIPP_CHECK_EQ(pos, img.pixels.size());
    const qoipp::result r = enc.end();
    QOIPP_CHECK_EC(r.ec, qoipp::error::ok);
    QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(expected.size()));
    QOIPP_CHECK_EQ(st.bytes.size(), expected.size());
    QOIPP_CHECK_MSG(st.bytes == expected, first_difference(expected, st.bytes));
    QOIPP_CHECK_EQ(st.zero_length_calls, static_cast<std::size_t>(0));
}

void check_decode_splits(const std::vector<std::uint8_t>& encoded, unsigned channels,
                         const std::vector<std::uint8_t>& expected_pixels,
                         const qoipp::desc& expected_desc,
                         const std::vector<std::size_t>& sizes) {
    sink_state st;
    st.bytes.reserve(expected_pixels.size() + 32);
    qoipp::decoder<capture_sink> dec = qoipp::decode_begin(capture_sink(&st), channels);
    QOIPP_CHECK_EC(dec.status(), qoipp::error::ok);
    std::size_t pos = 0;
    for (std::size_t i = 0; i < sizes.size(); ++i) {
        const std::size_t len = sizes[i];
        if (len == 0) {
            QOIPP_CHECK_EC(dec.append(nullptr, 0), qoipp::error::ok);
        } else {
            QOIPP_CHECK_EC(dec.append(encoded.data() + pos, len), qoipp::error::ok);
        }
        pos += len;
    }
    QOIPP_CHECK_EQ(pos, encoded.size());
    const qoipp::result r = dec.end();
    QOIPP_CHECK_EC(r.ec, qoipp::error::ok);
    QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(expected_pixels.size()));
    QOIPP_CHECK_MSG(st.bytes == expected_pixels, first_difference(expected_pixels, st.bytes));
    QOIPP_CHECK(dec.image_desc() != nullptr);
    if (dec.image_desc()) {
        QOIPP_CHECK_EQ(dec.image_desc()->width, expected_desc.width);
        QOIPP_CHECK_EQ(dec.image_desc()->height, expected_desc.height);
        QOIPP_CHECK_EQ(dec.image_desc()->channels, expected_desc.channels);
        QOIPP_CHECK_EQ(dec.image_desc()->colorspace, expected_desc.colorspace);
    }
    QOIPP_CHECK_EQ(st.zero_length_calls, static_cast<std::size_t>(0));
}

void mutate_bytes(rng& random, std::vector<std::uint8_t>& bytes) {
    const int count = 1 + static_cast<int>(random.below(4));
    for (int i = 0; i < count; ++i) {
        if (bytes.empty()) {
            bytes.push_back(random.byte());
            continue;
        }
        switch (random.below(6)) {
            case 0: {
                const std::size_t pos = random.below(static_cast<std::uint32_t>(bytes.size()));
                bytes[pos] = random.byte();
                break;
            }
            case 1: {
                const std::size_t pos = random.below(static_cast<std::uint32_t>(bytes.size()));
                bytes[pos] = static_cast<std::uint8_t>(bytes[pos] ^ (1u << random.below(8)));
                break;
            }
            case 2: {
                const std::size_t pos = random.below(static_cast<std::uint32_t>(bytes.size() + 1));
                const std::size_t n = 1 + random.below(4);
                for (std::size_t k = 0; k < n; ++k) {
                    bytes.insert(bytes.begin() + static_cast<std::ptrdiff_t>(pos), random.byte());
                }
                break;
            }
            case 3: {
                const std::size_t max_len = std::min<std::size_t>(bytes.size(), 4);
                const std::size_t len = 1 + random.below(static_cast<std::uint32_t>(max_len));
                const std::size_t pos = random.below(static_cast<std::uint32_t>(bytes.size() - len + 1));
                bytes.erase(bytes.begin() + static_cast<std::ptrdiff_t>(pos),
                            bytes.begin() + static_cast<std::ptrdiff_t>(pos + len));
                break;
            }
            case 4: {
                bytes.resize(random.below(static_cast<std::uint32_t>(bytes.size() + 1)));
                break;
            }
            default: {
                const std::size_t pos = random.below(static_cast<std::uint32_t>(bytes.size()));
                bytes[pos] = static_cast<std::uint8_t>((random.next() & 1ull) ? 0 : 1);
                break;
            }
        }
    }
}

bool is_allowed_decode_error(qoipp::error ec) {
    return ec == qoipp::error::invalid_header || ec == qoipp::error::truncated ||
           ec == qoipp::error::invalid_data || ec == qoipp::error::buffer_too_small ||
           ec == qoipp::error::size_overflow || ec == qoipp::error::ok;
}

} // namespace

QOIPP_TEST(fuzz_random_images_and_splits) {
    const std::size_t iterations = env_size("QOIPP_FUZZ_ITERATIONS", 50);
    const std::uint64_t seed = env_seed("QOIPP_FUZZ_SEED", 0x9e3779b97f4a7c15ULL);
    std::cout << "INFO: fuzz_random_images_and_splits seed=0x" << std::hex << seed << std::dec
              << " iterations=" << iterations << "\n";
    rng random(seed);
    for (std::size_t i = 0; i < iterations; ++i) {
        const image img = random_image(random, i);
        subtest(img.name, [&]() {
            std::vector<std::uint8_t> ref_encoded;
            QOIPP_CHECK(ref_encode(img.pixels.data(), img.width, img.height, img.channels,
                                   img.colorspace, &ref_encoded));
            const std::vector<std::uint8_t> q_encoded = encode_ok(img);
            QOIPP_CHECK_MSG(q_encoded == ref_encoded, first_difference(ref_encoded, q_encoded));

            check_encode_splits(img, random_sizes(random, img.pixels.size()), ref_encoded);

            const unsigned modes[3] = {0u, 3u, 4u};
            for (int m = 0; m < 3; ++m) {
                const unsigned channels = modes[m];
                subtest(std::string("channels=") + std::to_string(channels), [&]() {
                    ref_desc ref_desc_value;
                    std::vector<std::uint8_t> ref_pixels;
                    QOIPP_CHECK(ref_decode(ref_encoded.data(), ref_encoded.size(),
                                           static_cast<int>(channels), &ref_desc_value, &ref_pixels));
                    qoipp::desc qdesc = make_desc(0, 0, 0, 0);
                    const std::vector<std::uint8_t> q_pixels = decode_ok(ref_encoded, channels, &qdesc);
                    QOIPP_CHECK_MSG(q_pixels == ref_pixels, first_difference(ref_pixels, q_pixels));
                    check_desc(qdesc, ref_desc_value);
                    check_decode_splits(ref_encoded, channels, ref_pixels, qdesc,
                                        random_sizes(random, ref_encoded.size()));

                    // Range entry points agree with the whole-image decode.
                    if (channels == 0) {
                        std::vector<std::uint8_t> ranged(ref_pixels.size());
                        qoipp::desc range_desc = make_desc(0, 0, 0, 0);
                        const qoipp::range_result<std::vector<std::uint8_t>::iterator> rr =
                            qoipp::decode_range(ref_encoded.begin(), ref_encoded.end(),
                                                ranged.begin(), channels, &range_desc);
                        QOIPP_CHECK_EC(rr.ec, qoipp::error::ok);
                        QOIPP_CHECK_EQ(rr.size, static_cast<std::uint64_t>(ref_pixels.size()));
                        QOIPP_CHECK(ranged == ref_pixels);
                        check_desc(range_desc, ref_desc_value);
                        std::vector<std::uint8_t> out(ref_encoded.size() + 128);
                        const qoipp::range_result<std::uint8_t*> er =
                            qoipp::encode_range(to_desc(img), img.pixels.begin(),
                                                img.pixels.end(), out.data());
                        QOIPP_CHECK_EC(er.ec, qoipp::error::ok);
                        QOIPP_CHECK_EQ(er.size, static_cast<std::uint64_t>(ref_encoded.size()));
                        out.resize(static_cast<std::size_t>(er.size));
                        QOIPP_CHECK_MSG(out == ref_encoded, first_difference(ref_encoded, out));
                    }
                });
            }
        });
    }
}

QOIPP_TEST(fuzz_random_split_patterns_and_sink_limits) {
    const std::size_t iterations = env_size("QOIPP_FUZZ_SPLIT_ITERATIONS",
                                            env_size("QOIPP_FUZZ_ITERATIONS", 50) * 2);
    const std::uint64_t seed = env_seed("QOIPP_FUZZ_SEED", 0x9e3779b97f4a7c15ULL) ^ 0xabcdefULL;
    std::cout << "INFO: fuzz_random_split_patterns_and_sink_limits seed=0x" << std::hex << seed
              << std::dec << " iterations=" << iterations << "\n";
    struct base_case {
        image img;
        std::vector<std::uint8_t> encoded;
    };
    std::vector<base_case> bases;
    const pattern patterns[] = {pattern::boundary, pattern::gradient, pattern::long_run,
                                pattern::noise, pattern::palette};
    for (std::size_t i = 0; i < 5; ++i) {
        base_case base;
        base.img = make_image(i == 2 ? 1 : 8, i == 2 ? 70 : 8,
                              i % 2 == 0 ? 3 : 4, static_cast<std::uint8_t>(i % 2),
                              patterns[i], 500 + i, "split base");
        base.encoded = encode_ok(base.img);
        bases.push_back(base);
    }
    rng random(seed);
    for (std::size_t i = 0; i < iterations; ++i) {
        const base_case& base = bases[random.below(static_cast<std::uint32_t>(bases.size()))];
        subtest(base.img.name + " iter " + std::to_string(i), [&]() {
            const unsigned channels = static_cast<unsigned>(random.below(3) == 0 ? 0 : (random.below(2) == 0 ? 3 : 4));
            qoipp::desc desc = make_desc(0, 0, 0, 0);
            const std::vector<std::uint8_t> expected_pixels = decode_ok(base.encoded, channels, &desc);
            check_encode_splits(base.img, random_sizes(random, base.img.pixels.size()), base.encoded);
            check_decode_splits(base.encoded, channels, expected_pixels, desc,
                                random_sizes(random, base.encoded.size()));

            // Streaming encode with a random sink byte limit.
            const std::size_t enc_limit = random.below(static_cast<std::uint32_t>(base.encoded.size() + 2));
            {
                sink_state st;
                st.bytes.reserve(base.encoded.size() + 32);
                st.fail_over_bytes = enc_limit;
                qoipp::encoder<capture_sink> enc =
                    qoipp::encode_begin(to_desc(base.img), capture_sink(&st));
                qoipp::error ec = enc.status();
                if (ec == qoipp::error::ok) {
                    ec = enc.append(base.img.pixels.data(), base.img.pixels.size());
                }
                qoipp::result r;
                if (ec == qoipp::error::ok) {
                    r = enc.end();
                } else {
                    r = enc.end();
                }
                const bool should_succeed = enc_limit >= base.encoded.size();
                QOIPP_CHECK_EC(r.ec, should_succeed ? qoipp::error::ok : qoipp::error::sink_error);
                QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(st.bytes.size()));
                if (should_succeed) {
                    QOIPP_CHECK(st.bytes == base.encoded);
                } else {
                    QOIPP_CHECK(st.bytes.size() <= enc_limit + 1);
                    const std::vector<std::uint8_t> partial(st.bytes.begin(), st.bytes.end());
                    QOIPP_CHECK(is_prefix(partial, base.encoded));
                }
                QOIPP_CHECK_EQ(st.zero_length_calls, static_cast<std::size_t>(0));
                const std::size_t calls_after = st.calls;
                const qoipp::result r2 = enc.end();
                QOIPP_CHECK_EC(r2.ec, r.ec);
                QOIPP_CHECK_EQ(r2.size, r.size);
                QOIPP_CHECK_EQ(st.calls, calls_after);
            }

            // Streaming decode with a random sink byte limit.
            const std::size_t dec_limit = random.below(static_cast<std::uint32_t>(expected_pixels.size() + 2));
            {
                sink_state st;
                st.bytes.reserve(expected_pixels.size() + 32);
                st.fail_over_bytes = dec_limit;
                qoipp::decoder<capture_sink> dec =
                    qoipp::decode_begin(capture_sink(&st), channels);
                const std::vector<std::size_t> sizes = random_sizes(random, base.encoded.size());
                std::size_t pos = 0;
                qoipp::error ec = qoipp::error::ok;
                for (std::size_t s = 0; s < sizes.size(); ++s) {
                    const std::size_t len = sizes[s];
                    if (len == 0) {
                        ec = dec.append(nullptr, 0);
                    } else {
                        ec = dec.append(base.encoded.data() + pos, len);
                        pos += len;
                    }
                    if (ec != qoipp::error::ok) {
                        break;
                    }
                }
                const qoipp::result r = dec.end();
                const bool should_succeed = dec_limit >= expected_pixels.size();
                QOIPP_CHECK_EC(r.ec, should_succeed ? qoipp::error::ok : qoipp::error::sink_error);
                QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(st.bytes.size()));
                if (should_succeed) {
                    QOIPP_CHECK(st.bytes == expected_pixels);
                } else {
                    QOIPP_CHECK(st.bytes.size() <= dec_limit + 1);
                    const std::vector<std::uint8_t> partial(st.bytes.begin(), st.bytes.end());
                    QOIPP_CHECK(is_prefix(partial, expected_pixels));
                }
                QOIPP_CHECK_EQ(st.zero_length_calls, static_cast<std::size_t>(0));
            }
        });
    }
}

QOIPP_TEST(fuzz_mutated_streams) {
    const std::size_t iterations = env_size("QOIPP_FUZZ_ITERATIONS", 50) * 3;
    const std::uint64_t seed = env_seed("QOIPP_FUZZ_SEED", 0x9e3779b97f4a7c15ULL) ^ 0x123456789ULL;
    std::cout << "INFO: fuzz_mutated_streams seed=0x" << std::hex << seed
              << std::dec << " iterations=" << iterations << "\n";
    const std::size_t kMaxOut = 65536;
    rng random(seed);
    for (std::size_t i = 0; i < iterations; ++i) {
        const image base = random_image(random, i + 100000);
        std::vector<std::uint8_t> mutated = encode_ok(base);
        mutate_bytes(random, mutated);
        subtest("mutation iter " + std::to_string(i), [&]() {
            qoipp::desc peek = make_desc(0, 0, 0, 0);
            const qoipp::error peek_ec = qoipp::peek_header(view(mutated), peek);
            const qoipp::result ds = qoipp::decode_size(view(mutated), 0);
            if (peek_ec == qoipp::error::ok) {
                QOIPP_CHECK(ds.ec == qoipp::error::ok || ds.ec == qoipp::error::size_overflow);
            } else {
                QOIPP_CHECK_EC(ds.ec, peek_ec);
            }

            std::vector<std::uint8_t> out;
            std::size_t cap = 0;
            if (ds.ec == qoipp::error::ok && ds.size <= kMaxOut) {
                out.assign(static_cast<std::size_t>(ds.size), 0xEE);
                cap = out.size();
            }
            qoipp::desc d = make_desc(0, 0, 0, 0);
            const qoipp::result r =
                qoipp::decode(view(mutated), d, {out.empty() ? nullptr : out.data(), cap}, 0);
            QOIPP_CHECK(is_allowed_decode_error(r.ec));
            QOIPP_CHECK_LE(r.size, static_cast<std::uint64_t>(cap));

            if (ds.ec == qoipp::error::size_overflow) {
                QOIPP_CHECK_EC(r.ec, qoipp::error::size_overflow);
            } else if (ds.ec == qoipp::error::ok && ds.size > kMaxOut) {
                QOIPP_CHECK_EC(r.ec, qoipp::error::buffer_too_small);
            } else if (ds.ec == qoipp::error::truncated || ds.ec == qoipp::error::invalid_header) {
                QOIPP_CHECK_EC(r.ec, ds.ec);
            } else {
                QOIPP_CHECK(ds.ec == qoipp::error::ok);
                if (r.ec == qoipp::error::ok) {
                    QOIPP_CHECK_EQ(r.size, ds.size);
                    ref_desc ref_desc_value;
                    std::vector<std::uint8_t> ref_pixels;
                    QOIPP_CHECK(ref_decode(mutated.data(), mutated.size(), 0, &ref_desc_value, &ref_pixels));
                    QOIPP_CHECK_MSG(out == ref_pixels, first_difference(ref_pixels, out));
                    check_desc(d, ref_desc_value);
                } else {
                    QOIPP_CHECK(r.ec == qoipp::error::invalid_data || r.ec == qoipp::error::truncated);
                }

                // Streaming decode with enough sink capacity agrees with the whole decode.
                sink_state st;
                st.bytes.reserve(cap + 64);
                st.fail_over_bytes = cap;
                qoipp::decoder<capture_sink> dec = qoipp::decode_begin(capture_sink(&st), 0);
                const std::vector<std::size_t> sizes = random_sizes(random, mutated.size());
                std::size_t pos = 0;
                qoipp::error append_ec = qoipp::error::ok;
                for (std::size_t s = 0; s < sizes.size(); ++s) {
                    const std::size_t len = sizes[s];
                    if (len == 0) {
                        append_ec = dec.append(nullptr, 0);
                    } else {
                        append_ec = dec.append(mutated.data() + pos, len);
                        pos += len;
                    }
                    if (append_ec != qoipp::error::ok) {
                        break;
                    }
                }
                const qoipp::result er = dec.end();
                QOIPP_CHECK_EQ(er.ec, r.ec);
                QOIPP_CHECK_EQ(er.size, r.size);
                QOIPP_CHECK_EQ(st.bytes.size(), static_cast<std::size_t>(er.size));
                QOIPP_CHECK_EQ(st.zero_length_calls, static_cast<std::size_t>(0));
                const std::vector<std::uint8_t> whole_prefix(out.begin(),
                    out.begin() + static_cast<std::ptrdiff_t>(r.size));
                QOIPP_CHECK_MSG(st.bytes == whole_prefix,
                                "streaming partial output differs from whole decode");
            }
        });
    }
}

QOIPP_TEST(fuzz_random_raw_bytes) {
    const std::size_t iterations = env_size("QOIPP_FUZZ_ITERATIONS", 50) * 2;
    const std::uint64_t seed = env_seed("QOIPP_FUZZ_SEED", 0x9e3779b97f4a7c15ULL) ^ 0x5eedULL;
    std::cout << "INFO: fuzz_random_raw_bytes seed=0x" << std::hex << seed
              << std::dec << " iterations=" << iterations << "\n";
    const std::size_t kMaxOut = 4096;
    rng random(seed);
    for (std::size_t i = 0; i < iterations; ++i) {
        std::vector<std::uint8_t> bytes;
        if ((random.next() & 3ull) == 0ull) {
            const std::uint32_t width = (random.next() % 5 == 0) ? 0xFFFFFFFFu : (1 + random.below(128));
            const std::uint32_t height = (random.next() % 5 == 0) ? 1100000000u : (1 + random.below(128));
            const std::uint8_t channels = static_cast<std::uint8_t>((random.next() & 1ull) ? 4 : 3);
            const std::uint8_t colorspace = static_cast<std::uint8_t>(random.next() & 1ull);
            bytes = make_header(width, height, channels, colorspace);
            const std::size_t tail = random.below(64);
            for (std::size_t k = 0; k < tail; ++k) {
                bytes.push_back(random.byte());
            }
        } else {
            const std::size_t length = random.below(80);
            for (std::size_t k = 0; k < length; ++k) {
                bytes.push_back(random.byte());
            }
        }
        subtest("raw iter " + std::to_string(i), [&]() {
            qoipp::desc peek = make_desc(0, 0, 0, 0);
            const qoipp::error peek_ec = qoipp::peek_header(view(bytes), peek);
            const qoipp::result ds = qoipp::decode_size(view(bytes), 0);
            if (peek_ec == qoipp::error::ok) {
                QOIPP_CHECK(ds.ec == qoipp::error::ok || ds.ec == qoipp::error::size_overflow);
            } else {
                QOIPP_CHECK_EC(ds.ec, peek_ec);
            }

            std::vector<std::uint8_t> out;
            std::size_t cap = 0;
            if (ds.ec == qoipp::error::ok && ds.size <= kMaxOut) {
                out.assign(static_cast<std::size_t>(ds.size), 0xEE);
                cap = out.size();
            }
            qoipp::desc d = make_desc(0, 0, 0, 0);
            const qoipp::result r =
                qoipp::decode(view(bytes), d, {out.empty() ? nullptr : out.data(), cap}, 0);
            QOIPP_CHECK(is_allowed_decode_error(r.ec));
            QOIPP_CHECK_LE(r.size, static_cast<std::uint64_t>(cap));
            if (ds.ec == qoipp::error::size_overflow) {
                QOIPP_CHECK_EC(r.ec, qoipp::error::size_overflow);
            } else if (ds.ec == qoipp::error::ok && ds.size > kMaxOut) {
                QOIPP_CHECK_EC(r.ec, qoipp::error::buffer_too_small);
            } else if (ds.ec == qoipp::error::truncated || ds.ec == qoipp::error::invalid_header) {
                QOIPP_CHECK_EC(r.ec, ds.ec);
            } else if (ds.ec == qoipp::error::ok) {
                QOIPP_CHECK(r.ec == qoipp::error::ok || r.ec == qoipp::error::invalid_data ||
                            r.ec == qoipp::error::truncated);
                if (r.ec == qoipp::error::ok) {
                    QOIPP_CHECK_EQ(r.size, ds.size);
                }
                // Streaming decode consistency for a bounded output.
                sink_state st;
                st.bytes.reserve(cap + 64);
                st.fail_over_bytes = cap;
                qoipp::decoder<capture_sink> dec = qoipp::decode_begin(capture_sink(&st), 0);
                const std::vector<std::size_t> sizes = random_sizes(random, bytes.size());
                std::size_t pos = 0;
                qoipp::error append_ec = qoipp::error::ok;
                for (std::size_t s = 0; s < sizes.size(); ++s) {
                    const std::size_t len = sizes[s];
                    if (len == 0) {
                        append_ec = dec.append(nullptr, 0);
                    } else {
                        append_ec = dec.append(bytes.data() + pos, len);
                        pos += len;
                    }
                    if (append_ec != qoipp::error::ok) {
                        break;
                    }
                }
                const qoipp::result er = dec.end();
                QOIPP_CHECK_EQ(er.ec, r.ec);
                QOIPP_CHECK_EQ(er.size, r.size);
                QOIPP_CHECK_EQ(st.bytes.size(), static_cast<std::size_t>(er.size));
                QOIPP_CHECK_EQ(st.zero_length_calls, static_cast<std::size_t>(0));
                const std::vector<std::uint8_t> whole_prefix(out.begin(),
                    out.begin() + static_cast<std::ptrdiff_t>(r.size));
                QOIPP_CHECK(st.bytes == whole_prefix);

                // Range decode is safe because output capacity equals decode_size.
                std::vector<std::uint8_t> ranged(static_cast<std::size_t>(ds.size), 0xEE);
                qoipp::desc image = make_desc(0, 0, 0, 0);
                const qoipp::range_result<std::vector<std::uint8_t>::iterator> rr =
                    qoipp::decode_range(bytes.begin(), bytes.end(), ranged.begin(), 0, &image);
                QOIPP_CHECK_EC(rr.ec, r.ec);
                QOIPP_CHECK_EQ(rr.size, r.size);
                const std::vector<std::uint8_t> range_prefix(ranged.begin(),
                    ranged.begin() + static_cast<std::ptrdiff_t>(rr.size));
                QOIPP_CHECK(range_prefix == whole_prefix);
                QOIPP_CHECK_EQ(image.width, peek.width);
                QOIPP_CHECK_EQ(image.height, peek.height);
                QOIPP_CHECK_EQ(image.channels, peek.channels);
                QOIPP_CHECK_EQ(image.colorspace, peek.colorspace);
            }
        });
    }
}
