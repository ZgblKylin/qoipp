#include "qoipp.hpp"
#include "test_data.hpp"
#include "test_framework.hpp"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <iterator>
#include <vector>

using namespace qoipp_test;

namespace {

struct odr_sink_b {
    std::uint8_t* data;
    std::size_t capacity;
    std::size_t position;
    odr_sink_b(std::uint8_t* buffer, std::size_t cap)
        : data(buffer), capacity(cap), position(0) {}
    bool write(const std::uint8_t* bytes, std::size_t size) noexcept {
        if (size == 0 || position + size > capacity) {
            return false;
        }
        for (std::size_t i = 0; i < size; ++i) {
            data[position + i] = bytes[i];
        }
        position += size;
        return true;
    }
};

} // namespace

QOIPP_TEST(odr_b_all_interfaces) {
    const image img = make_image(2, 3, 3, 1, pattern::palette, 302, "odr b");
    const qoipp::desc d = to_desc(img);
    const qoipp::result bound = qoipp::encode_bound(d);
    QOIPP_CHECK_EC(bound.ec, qoipp::error::ok);

    std::deque<std::uint8_t> pixels(img.pixels.begin(), img.pixels.end());
    std::vector<std::uint8_t> encoded(static_cast<std::size_t>(bound.size));
    qoipp::range_result<std::uint8_t*> enc_r =
        qoipp::encode_range(d, pixels.begin(), pixels.end(), encoded.data());
    QOIPP_CHECK_EC(enc_r.ec, qoipp::error::ok);
    encoded.resize(static_cast<std::size_t>(enc_r.size));

    const qoipp::result ds = qoipp::decode_size(view(encoded), 4);
    QOIPP_CHECK_EC(ds.ec, qoipp::error::ok);
    qoipp::desc peek = make_desc(0, 0, 0, 0);
    QOIPP_CHECK_EC(qoipp::peek_header(view(encoded), peek), qoipp::error::ok);
    QOIPP_CHECK_EQ(peek.colorspace, static_cast<std::uint8_t>(1));

    std::deque<std::uint8_t> decoded(static_cast<std::size_t>(ds.size));
    qoipp::desc rdesc = make_desc(0, 0, 0, 0);
    qoipp::range_result<std::deque<std::uint8_t>::iterator> dec_r =
        qoipp::decode_range(encoded.begin(), encoded.end(), decoded.begin(), 4, &rdesc);
    QOIPP_CHECK_EC(dec_r.ec, qoipp::error::ok);
    QOIPP_CHECK_EQ(dec_r.size, ds.size);
    QOIPP_CHECK_EQ(rdesc.channels, static_cast<std::uint8_t>(3));
    const std::vector<std::uint8_t> decoded_bytes(decoded.begin(), decoded.end());
    QOIPP_CHECK_EQ(decoded_bytes.size(), static_cast<std::size_t>(img.width) * img.height * 4u);

    std::vector<std::uint8_t> out_bytes(encoded.size() + 16);
    {
        qoipp::encoder<odr_sink_b> enc = qoipp::encode_begin(
            d, odr_sink_b(out_bytes.data(), out_bytes.size()));
        QOIPP_CHECK_EC(enc.append(img.pixels.data(), img.pixels.size()), qoipp::error::ok);
        const qoipp::result r = enc.end();
        QOIPP_CHECK_EC(r.ec, qoipp::error::ok);
        QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(encoded.size()));
    }
    out_bytes.resize(encoded.size());
    QOIPP_CHECK(out_bytes == encoded);

    std::vector<std::uint8_t> streamed_pixels(img.pixels.size());
    {
        qoipp::decoder<odr_sink_b> dec = qoipp::decode_begin(
            odr_sink_b(streamed_pixels.data(), streamed_pixels.size()), 0);
        QOIPP_CHECK_EC(dec.append(encoded.data(), encoded.size()), qoipp::error::ok);
        const qoipp::result r = dec.end();
        QOIPP_CHECK_EC(r.ec, qoipp::error::ok);
        QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(img.pixels.size()));
        QOIPP_CHECK(dec.image_desc() != nullptr);
    }
    QOIPP_CHECK(streamed_pixels == img.pixels);

    std::vector<std::uint8_t> back_bytes;
    qoipp::range_result<std::back_insert_iterator<std::vector<std::uint8_t> > > back_r =
        qoipp::encode_range(d, img.pixels.begin(), img.pixels.end(), std::back_inserter(back_bytes));
    QOIPP_CHECK_EC(back_r.ec, qoipp::error::ok);
    QOIPP_CHECK(back_bytes == encoded);

    std::vector<std::uint8_t> whole(static_cast<std::size_t>(bound.size));
    const qoipp::result whole_ec = qoipp::encode(d, view(img.pixels), mutable_buffer(whole));
    QOIPP_CHECK_EC(whole_ec.ec, qoipp::error::ok);
    whole.resize(static_cast<std::size_t>(whole_ec.size));
    QOIPP_CHECK(whole == encoded);

    std::vector<std::uint8_t> whole_dec(static_cast<std::size_t>(qoipp::decode_size(view(encoded), 0).size));
    qoipp::desc whole_desc = make_desc(0, 0, 0, 0);
    const qoipp::result whole_dr =
        qoipp::decode(view(encoded), whole_desc, mutable_buffer(whole_dec), 0);
    QOIPP_CHECK_EC(whole_dr.ec, qoipp::error::ok);
    QOIPP_CHECK(whole_dec == img.pixels);
}
