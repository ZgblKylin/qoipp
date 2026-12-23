#include "test_data.hpp"
#include "qoi_reference.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

using namespace qoipp_test;

namespace {

std::vector<std::uint8_t> decode_bytewise(const std::vector<std::uint8_t>& encoded,
                                          unsigned channels,
                                          qoipp::desc* out_desc) {
    sink_state st;
    st.bytes.reserve(encoded.size() * 2 + 16);
    qoipp::decoder<capture_sink> dec = qoipp::decode_begin(capture_sink(&st), channels);
    QOIPP_CHECK_EC(dec.status(), qoipp::error::ok);
    for (std::size_t i = 0; i < encoded.size(); ++i) {
        QOIPP_CHECK_EC(dec.append(encoded.data() + i, 1), qoipp::error::ok);
        QOIPP_CHECK_EQ(st.zero_length_calls, static_cast<std::size_t>(0));
    }
    const qoipp::result r = dec.end();
    QOIPP_CHECK_EC(r.ec, qoipp::error::ok);
    QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(st.bytes.size()));
    if (out_desc) {
        QOIPP_CHECK(dec.image_desc() != nullptr);
        if (dec.image_desc()) {
            *out_desc = *dec.image_desc();
        }
    }
    return st.bytes;
}

std::vector<std::uint8_t> decode_pointer_range(const std::vector<std::uint8_t>& encoded,
                                               unsigned channels,
                                               qoipp::desc* out_desc) {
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
    QOIPP_CHECK(rr.out == out.data() + out.size());
    out.resize(static_cast<std::size_t>(rr.size));
    if (out_desc) {
        *out_desc = d;
    }
    return out;
}

void check_desc_matches(const qoipp::desc& desc, const ref_desc& expected) {
    QOIPP_CHECK_EQ(desc.width, expected.width);
    QOIPP_CHECK_EQ(desc.height, expected.height);
    QOIPP_CHECK_EQ(desc.channels, expected.channels);
    QOIPP_CHECK_EQ(desc.colorspace, expected.colorspace);
}

void check_decode_all_entry_points(const std::vector<std::uint8_t>& encoded,
                                   unsigned channels,
                                   const std::vector<std::uint8_t>& expected_pixels,
                                   const ref_desc& expected_desc) {
    const std::uint8_t expected_channels = static_cast<std::uint8_t>(channels == 0 ? expected_desc.channels : channels);

    const qoipp::result sz = qoipp::decode_size(view(encoded), channels);
    QOIPP_CHECK_EC(sz.ec, qoipp::error::ok);
    QOIPP_CHECK_EQ(sz.size, static_cast<std::uint64_t>(expected_pixels.size()));

    std::vector<std::uint8_t> out(static_cast<std::size_t>(sz.size));
    qoipp::desc desc = make_desc(0, 0, 0, 0);
    const qoipp::result r = qoipp::decode(view(encoded), desc, mutable_buffer(out), channels);
    QOIPP_CHECK_EC(r.ec, qoipp::error::ok);
    QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(expected_pixels.size()));
    check_desc_matches(desc, expected_desc);
    QOIPP_CHECK_EQ(desc.channels, expected_desc.channels);
    QOIPP_CHECK_MSG(out == expected_pixels, "pixels differ: " + first_difference(expected_pixels, out));
    QOIPP_CHECK_LT(0u, expected_channels);

    const std::vector<std::uint8_t> streamed = decode_bytewise(encoded, channels, &desc);
    check_desc_matches(desc, expected_desc);
    QOIPP_CHECK_MSG(streamed == expected_pixels, "streamed pixels differ: " + first_difference(expected_pixels, streamed));

    qoipp::desc range_desc = make_desc(0, 0, 0, 0);
    const std::vector<std::uint8_t> ranged = decode_pointer_range(encoded, channels, &range_desc);
    check_desc_matches(range_desc, expected_desc);
    QOIPP_CHECK_MSG(ranged == expected_pixels, "range pixels differ: " + first_difference(expected_pixels, ranged));
}

} // namespace

QOIPP_TEST(reference_encode_bytes_match) {
    const std::vector<image> images = differential_images();
    QOIPP_CHECK(!images.empty());
    for (std::size_t i = 0; i < images.size(); ++i) {
        const image& img = images[i];
        subtest(img.name, [&]() {
            const qoipp::desc d = to_desc(img);
            const qoipp::result bound = qoipp::encode_bound(d);
            QOIPP_CHECK_EC(bound.ec, qoipp::error::ok);
            QOIPP_CHECK_EQ(bound.size,
                           22ull + static_cast<std::uint64_t>(img.width) * img.height *
                                       static_cast<std::uint64_t>(img.channels + 1));
            std::vector<std::uint8_t> out(static_cast<std::size_t>(bound.size));
            const qoipp::result r = qoipp::encode(d, view(img.pixels), mutable_buffer(out));
            QOIPP_CHECK_EC(r.ec, qoipp::error::ok);
            QOIPP_CHECK_LE(r.size, static_cast<std::uint64_t>(out.size()));
            out.resize(static_cast<std::size_t>(r.size));

            std::vector<std::uint8_t> reference;
            QOIPP_CHECK(ref_encode(img.pixels.data(), img.width, img.height, img.channels,
                                   img.colorspace, &reference));
            QOIPP_CHECK_MSG(out == reference, first_difference(reference, out));
            QOIPP_CHECK_GE(out.size(), static_cast<std::size_t>(22));
            QOIPP_CHECK_EQ(out[12], img.channels);
            QOIPP_CHECK_EQ(out[13], img.colorspace);
            QOIPP_CHECK_EQ(out[out.size() - 8], static_cast<std::uint8_t>(0));
            QOIPP_CHECK_EQ(out[out.size() - 1], static_cast<std::uint8_t>(1));

            // qoipp's output must also be accepted by the reference decoder.
            ref_desc decoded_desc;
            std::vector<std::uint8_t> decoded;
            QOIPP_CHECK(ref_decode(out.data(), out.size(), 0, &decoded_desc, &decoded));
            QOIPP_CHECK_EQ(decoded_desc.width, img.width);
            QOIPP_CHECK_EQ(decoded_desc.height, img.height);
            QOIPP_CHECK_EQ(decoded_desc.channels, img.channels);
            QOIPP_CHECK_EQ(decoded_desc.colorspace, img.colorspace);
            QOIPP_CHECK_MSG(decoded == img.pixels,
                            "reference decode of qoipp output differs: " + first_difference(img.pixels, decoded));
        });
    }
}

QOIPP_TEST(reference_decode_pixels_match) {
    const std::vector<image> images = differential_images();
    for (std::size_t i = 0; i < images.size(); ++i) {
        const image& img = images[i];
        subtest(img.name, [&]() {
            std::vector<std::uint8_t> encoded;
            QOIPP_CHECK(ref_encode(img.pixels.data(), img.width, img.height, img.channels,
                                   img.colorspace, &encoded));
            const unsigned modes[3] = {0u, 3u, 4u};
            for (int mode_index = 0; mode_index < 3; ++mode_index) {
                const unsigned channels = modes[mode_index];
                subtest(std::string("channels=") + std::to_string(channels), [&]() {
                    ref_desc expected_desc;
                    std::vector<std::uint8_t> expected_pixels;
                    QOIPP_CHECK(ref_decode(encoded.data(), encoded.size(), static_cast<int>(channels),
                                           &expected_desc, &expected_pixels));
                    check_decode_all_entry_points(encoded, channels, expected_pixels, expected_desc);
                    if (channels == 0) {
                        QOIPP_CHECK_MSG(expected_pixels == img.pixels,
                                        "reference roundtrip changed pixels: " +
                                            first_difference(img.pixels, expected_pixels));
                    }
                });
            }
        });
    }
}

QOIPP_TEST(manual_unusual_valid_streams) {
    struct stream_case {
        std::string name;
        std::vector<std::uint8_t> stream;
    };
    std::vector<stream_case> cases;

    cases.push_back(stream_case{"header3_rgba_1x1",
        make_stream(1, 1, 3, 0, std::vector<std::uint8_t>{0xFF, 0x01, 0x02, 0x03, 0x04})});
    cases.push_back(stream_case{"header4_rgb_1x1",
        make_stream(1, 1, 4, 0, std::vector<std::uint8_t>{0xFE, 0x0a, 0x0b, 0x0c})});
    cases.push_back(stream_case{"header3_rgba_multi_alpha",
        make_stream(2, 1, 3, 1, std::vector<std::uint8_t>{
            0xFF, 1, 2, 3, 4, 0xFF, 5, 6, 7, 8})});
    cases.push_back(stream_case{"header3_rgba_alpha_zero",
        make_stream(1, 1, 3, 0, std::vector<std::uint8_t>{0xFF, 9, 8, 7, 0})});
    cases.push_back(stream_case{"index_zero_1x1",
        make_stream(1, 1, 4, 0, std::vector<std::uint8_t>{0x00})});
    cases.push_back(stream_case{"index_zero_run_2x1",
        make_stream(2, 1, 4, 0, std::vector<std::uint8_t>{0x00, 0xC0})});
    cases.push_back(stream_case{"nonminimal_rgb_repeat_2x1",
        make_stream(2, 1, 4, 0, std::vector<std::uint8_t>{
            0xFE, 0x10, 0x20, 0x30, 0xFE, 0x10, 0x20, 0x30})});
    cases.push_back(stream_case{"nonminimal_rgba_then_index_3x1",
        make_stream(3, 1, 3, 0, std::vector<std::uint8_t>{
            0xFF, 7, 8, 9, 10, 0xFE, 20, 30, 40, 0x09})});
    cases.push_back(stream_case{"multiple_runs_3x1",
        make_stream(3, 1, 4, 0, std::vector<std::uint8_t>{0xC0, 0xC1})});
    cases.push_back(stream_case{"run_62_1x62",
        make_stream(62, 1, 3, 0, std::vector<std::uint8_t>{0xFD})});
    cases.push_back(stream_case{"nonminimal_luma_1x1",
        make_stream(1, 1, 3, 0, std::vector<std::uint8_t>{0xA0, 0x88})});
    cases.push_back(stream_case{"nonminimal_diff_2x1",
        make_stream(2, 1, 4, 0, std::vector<std::uint8_t>{0x6A, 0x7A})});
    cases.push_back(stream_case{"nonminimal_diff_using_rgb",
        make_stream(1, 1, 4, 0, std::vector<std::uint8_t>{0xFE, 0, 0, 0})});

    // INDEX chunk that hits an earlier RGBA pixel hash.
    {
        const std::uint8_t r = 1;
        const std::uint8_t g = 2;
        const std::uint8_t b = 3;
        const std::uint8_t a = 4;
        const std::uint8_t hash = static_cast<std::uint8_t>((r * 3u + g * 5u + b * 7u + a * 11u) & 63u);
        cases.push_back(stream_case{"index_hit_3x1",
            make_stream(3, 1, 3, 0, std::vector<std::uint8_t>{
                0xFF, r, g, b, a, 0xFE, 9, 8, 7, hash})});
    }

    for (std::size_t i = 0; i < cases.size(); ++i) {
        subtest(std::string(cases[i].name), [&]() {
            const std::vector<std::uint8_t>& stream = cases[i].stream;
            const unsigned modes[3] = {0u, 3u, 4u};
            for (int m = 0; m < 3; ++m) {
                const unsigned channels = modes[m];
                subtest(std::string("channels=") + std::to_string(channels), [&]() {
                    ref_desc expected_desc;
                    std::vector<std::uint8_t> expected_pixels;
                    QOIPP_CHECK(ref_decode(stream.data(), stream.size(), static_cast<int>(channels),
                                           &expected_desc, &expected_pixels));
                    check_decode_all_entry_points(stream, channels, expected_pixels, expected_desc);
                });
            }
        });
    }

    // Required explicit example: header declares 3 channels but the chunk is RGBA.
    subtest("explicit_header3_rgba_requires_alpha_4", [&]() {
        const std::vector<std::uint8_t> stream =
            make_stream(1, 1, 3, 0, std::vector<std::uint8_t>{0xFF, 0x01, 0x02, 0x03, 0x04});
        qoipp::desc d = make_desc(0, 0, 0, 0);
        const std::vector<std::uint8_t> rgb = decode_ok(stream, 0, &d);
        QOIPP_CHECK_EQ(d.channels, static_cast<std::uint8_t>(3));
        const std::vector<std::uint8_t> expected_rgb = {1, 2, 3};
        QOIPP_CHECK(rgb == expected_rgb);
        const std::vector<std::uint8_t> rgb3 = decode_ok(stream, 3, &d);
        QOIPP_CHECK_EQ(d.channels, static_cast<std::uint8_t>(3));
        QOIPP_CHECK(rgb3 == expected_rgb);
        const std::vector<std::uint8_t> rgba = decode_ok(stream, 4, &d);
        QOIPP_CHECK_EQ(d.channels, static_cast<std::uint8_t>(3));
        const std::vector<std::uint8_t> expected_rgba = {1, 2, 3, 4};
        QOIPP_CHECK(rgba == expected_rgba);
        const qoipp::result sz = qoipp::decode_size(view(stream), 4);
        QOIPP_CHECK_EC(sz.ec, qoipp::error::ok);
        QOIPP_CHECK_EQ(sz.size, static_cast<std::uint64_t>(4));
    });

    subtest("header3_rgba_multi_alpha_explicit", [&]() {
        const std::vector<std::uint8_t> stream =
            make_stream(2, 1, 3, 1, std::vector<std::uint8_t>{
                0xFF, 1, 2, 3, 4, 0xFF, 5, 6, 7, 8});
        const std::vector<std::uint8_t> rgba = decode_ok(stream, 4);
        const std::vector<std::uint8_t> expected = {1, 2, 3, 4, 5, 6, 7, 8};
        QOIPP_CHECK_MSG(rgba == expected, first_difference(expected, rgba));
    });
}

QOIPP_TEST(index_updates_across_chunk_boundaries) {
    const auto encoded = make_stream(12, 1, 4, 0, {
        0xc0, 0xff, 0, 0, 0, 0, 0x35,  // RUN stores opaque black in slot 53.
        0x7f, 0x80, 0x00, 0x04, 0x14,  // DIFF and wrapping LUMA populate slots 4 and 20.
        0xfe, 1, 1, 8, 0x35,           // RGB replaces slot 53, retaining alpha.
        0xff, 1, 1, 8, 0, 0x01, 0x00  // An unused INDEX slot clears slot 0.
    });
    for (unsigned channels : {3u, 4u}) {
        ref_desc desc;
        std::vector<std::uint8_t> expected;
        QOIPP_CHECK(ref_decode(encoded.data(), encoded.size(), static_cast<int>(channels),
                               &desc, &expected));
        check_decode_all_entry_points(encoded, channels, expected, desc);

        // Move the boundary between direct and buffered decoding through every chunk.
        for (std::size_t split = 14; split <= encoded.size() - 8; ++split) {
            std::vector<std::uint8_t> out(expected.size());
            auto dec = qoipp::decode_begin(qoipp::buffer_sink{mutable_buffer(out)}, channels);
            QOIPP_CHECK_EC(dec.append(encoded.data(), split), qoipp::error::ok);
            QOIPP_CHECK_EC(dec.append(encoded.data() + split, encoded.size() - split), qoipp::error::ok);
            const auto result = dec.end();
            QOIPP_CHECK_EC(result.ec, qoipp::error::ok);
            QOIPP_CHECK_EQ(result.size, expected.size());
            QOIPP_CHECK_MSG(out == expected, first_difference(expected, out));
        }
    }
}

QOIPP_TEST(all_first_byte_tag_values_are_legal) {
    int tested = 0;
    for (int tag = 0; tag < 256; ++tag) {
        std::vector<std::vector<std::uint8_t> > payloads;
        std::uint32_t width = 1;
        std::uint32_t height = 1;
        const std::uint8_t byte = static_cast<std::uint8_t>(tag);
        if (tag <= 0x3F) {
            payloads.push_back(std::vector<std::uint8_t>{byte});
        } else if (tag <= 0x7F) {
            payloads.push_back(std::vector<std::uint8_t>{byte});
        } else if (tag <= 0xBF) {
            const std::uint8_t second_bytes[3] = {0x00, 0x88, 0xFF};
            for (int k = 0; k < 3; ++k) {
                payloads.push_back(std::vector<std::uint8_t>{byte, second_bytes[k]});
            }
        } else if (tag <= 0xFD) {
            width = static_cast<std::uint32_t>((tag & 0x3F) + 1);
            payloads.push_back(std::vector<std::uint8_t>{byte});
        } else if (tag == 0xFE) {
            payloads.push_back(std::vector<std::uint8_t>{byte, 0x12, 0x34, 0x56});
        } else {
            payloads.push_back(std::vector<std::uint8_t>{byte, 0x12, 0x34, 0x56, 0x78});
        }
        for (std::size_t p = 0; p < payloads.size(); ++p) {
            subtest(std::string("tag=0x") + (tag < 16 ? "0" : "") +
                        (tag < 16 ? std::to_string(tag) : std::to_string(tag)) +
                        " payload=" + std::to_string(p),
                    [&]() {
                        const std::vector<std::uint8_t> stream =
                            make_stream(width, height, 3, 0, payloads[p]);
                        for (unsigned channels = 0; channels <= 4; channels += (channels == 0 ? 3u : 1u)) {
                            if (channels == 1 || channels == 2) continue;
                            ref_desc expected_desc;
                            std::vector<std::uint8_t> expected_pixels;
                            QOIPP_CHECK(ref_decode(stream.data(), stream.size(),
                                                   static_cast<int>(channels), &expected_desc,
                                                   &expected_pixels));
                            check_decode_all_entry_points(stream, channels, expected_pixels, expected_desc);
                        }
                        ++tested;
                    });
        }
    }
    QOIPP_CHECK_EQ(tested, 256 + 64 * 2);
}
