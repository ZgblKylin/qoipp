#include "qoipp.hpp"
#include "test_data.hpp"
#include "test_framework.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

using namespace qoipp_test;

namespace {

struct odr_sink_a {
    std::vector<std::uint8_t>* out;
    explicit odr_sink_a(std::vector<std::uint8_t>* target = nullptr) : out(target) {}
    bool write(const std::uint8_t* data, std::size_t size) noexcept {
        if (!out || size == 0) {
            return out != nullptr;
        }
        out->insert(out->end(), data, data + size);
        return true;
    }
};

} // namespace

QOIPP_TEST(odr_a_all_interfaces) {
    const image img = make_image(3, 2, 4, 0, pattern::boundary, 301, "odr a");
    const qoipp::desc d = to_desc(img);
    const qoipp::result bound = qoipp::encode_bound(d);
    QOIPP_CHECK_EC(bound.ec, qoipp::error::ok);
    std::vector<std::uint8_t> encoded(static_cast<std::size_t>(bound.size));
    const qoipp::result er = qoipp::encode(d, view(img.pixels), mutable_buffer(encoded));
    QOIPP_CHECK_EC(er.ec, qoipp::error::ok);
    encoded.resize(static_cast<std::size_t>(er.size));

    const qoipp::result ds = qoipp::decode_size(view(encoded), 0);
    QOIPP_CHECK_EC(ds.ec, qoipp::error::ok);
    qoipp::desc peek = make_desc(0, 0, 0, 0);
    QOIPP_CHECK_EC(qoipp::peek_header(view(encoded), peek), qoipp::error::ok);
    QOIPP_CHECK_EQ(peek.channels, static_cast<std::uint8_t>(4));

    std::vector<std::uint8_t> decoded(static_cast<std::size_t>(ds.size));
    qoipp::desc dec_desc = make_desc(0, 0, 0, 0);
    const qoipp::result dr = qoipp::decode(view(encoded), dec_desc, mutable_buffer(decoded), 0);
    QOIPP_CHECK_EC(dr.ec, qoipp::error::ok);
    QOIPP_CHECK(decoded == img.pixels);

    std::vector<std::uint8_t> sink_buf(512);
    qoipp::buffer_sink bs{{sink_buf.data(), sink_buf.size()}};
    QOIPP_CHECK(bs.write(encoded.data(), encoded.size()));

    std::vector<std::uint8_t> streamed;
    streamed.reserve(encoded.size() + 16);
    {
        qoipp::encoder<odr_sink_a> enc = qoipp::encode_begin(d, odr_sink_a(&streamed));
        QOIPP_CHECK_EC(enc.append(img.pixels.data(), 7), qoipp::error::ok);
        QOIPP_CHECK_EC(enc.append(img.pixels.data() + 7, img.pixels.size() - 7), qoipp::error::ok);
        const qoipp::result r = enc.end();
        QOIPP_CHECK_EC(r.ec, qoipp::error::ok);
        QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(encoded.size()));
    }
    QOIPP_CHECK(streamed == encoded);

    std::vector<std::uint8_t> streamed_pixels;
    streamed_pixels.reserve(img.pixels.size() + 16);
    {
        qoipp::decoder<odr_sink_a> dec = qoipp::decode_begin(odr_sink_a(&streamed_pixels), 0);
        QOIPP_CHECK_EC(dec.append(encoded.data(), 14), qoipp::error::ok);
        QOIPP_CHECK(dec.image_desc() != nullptr);
        QOIPP_CHECK_EC(dec.append(encoded.data() + 14, encoded.size() - 14), qoipp::error::ok);
        const qoipp::result r = dec.end();
        QOIPP_CHECK_EC(r.ec, qoipp::error::ok);
        QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(img.pixels.size()));
    }
    QOIPP_CHECK(streamed_pixels == img.pixels);

    std::vector<std::uint8_t> range_enc(static_cast<std::size_t>(bound.size));
    const std::uint8_t* pf = img.pixels.data();
    const std::uint8_t* pl = pf + img.pixels.size();
    qoipp::range_result<std::uint8_t*> rr = qoipp::encode_range(d, pf, pl, range_enc.data());
    QOIPP_CHECK_EC(rr.ec, qoipp::error::ok);
    range_enc.resize(static_cast<std::size_t>(rr.size));
    QOIPP_CHECK(range_enc == encoded);

    std::vector<std::uint8_t> range_dec(static_cast<std::size_t>(ds.size));
    qoipp::desc rdesc = make_desc(0, 0, 0, 0);
    qoipp::range_result<std::uint8_t*> rr2 =
        qoipp::decode_range(encoded.data(), encoded.data() + encoded.size(),
                            range_dec.data(), 0, &rdesc);
    QOIPP_CHECK_EC(rr2.ec, qoipp::error::ok);
    QOIPP_CHECK(range_dec == img.pixels);
    QOIPP_CHECK_EQ(rdesc.width, img.width);

    QOIPP_CHECK_EQ(static_cast<std::uint8_t>(qoipp::srgb), static_cast<std::uint8_t>(0));
    QOIPP_CHECK_EQ(static_cast<std::uint8_t>(qoipp::linear), static_cast<std::uint8_t>(1));
}
