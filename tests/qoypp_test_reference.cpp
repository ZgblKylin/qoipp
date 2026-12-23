#include "test_framework.hpp"
#include "qoypp_test_util.hpp"
#include "qoy_reference.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>

using namespace qoypp_test_util;

namespace {

void make_header(std::vector<std::uint8_t>& s, std::uint32_t w, std::uint32_t h,
                 std::uint8_t channels, std::uint8_t colorspace) {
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
}

void append_888(std::vector<std::uint8_t>& s, std::uint8_t y0, std::uint8_t y1,
                std::uint8_t y2, std::uint8_t y3, std::uint8_t cb, std::uint8_t cr) {
    s.push_back(0xFEu);
    s.push_back(y0); s.push_back(y1); s.push_back(y2); s.push_back(y3);
    s.push_back(cb); s.push_back(cr);
}

void append_eof(std::vector<std::uint8_t>& s) {
    for (int i = 0; i < 8; ++i) s.push_back(0xFFu);
}

bool decode_whole_ok(const std::vector<std::uint8_t>& enc, std::uint8_t target,
                     image& out, qoypp::desc* out_desc = nullptr) {
    const std::size_t cw = chroma_width(out.width);
    const std::size_t ch = chroma_height(out.height);
    const std::size_t n = static_cast<std::size_t>(out.width) * out.height;
    out.format = target;
    out.y.assign(n, 0u);
    qoypp::desc d = out.desc();
    qoypp::result r;
    std::uint64_t expect = 0;
    if (target == qoypp::yuv420p) {
        out.u.assign(cw * ch, 0u); out.v.assign(cw * ch, 0u); out.a.clear(); out.uv.clear();
        expect = static_cast<std::uint64_t>(n) + 2u * cw * ch;
        r = qoypp::decode({enc.data(), enc.size()}, d,
                          {out.y.data(), out.y.size()}, {out.u.data(), out.u.size()},
                          {out.v.data(), out.v.size()});
    } else if (target == qoypp::yuva420p) {
        out.u.assign(cw * ch, 0u); out.v.assign(cw * ch, 0u); out.a.assign(n, 0u); out.uv.clear();
        expect = 2u * static_cast<std::uint64_t>(n) + 2u * cw * ch;
        r = qoypp::decode({enc.data(), enc.size()}, d,
                          {out.y.data(), out.y.size()}, {out.u.data(), out.u.size()},
                          {out.v.data(), out.v.size()}, {out.a.data(), out.a.size()});
    } else {
        out.u.clear(); out.v.clear(); out.a.clear(); out.uv.assign(cw * ch * 2u, 0u);
        expect = static_cast<std::uint64_t>(n) + 2u * cw * ch;
        r = qoypp::decode({enc.data(), enc.size()}, d,
                          {out.y.data(), out.y.size()}, {out.uv.data(), out.uv.size()});
    }
    if (out_desc != nullptr) *out_desc = d;
    return r.ec == qoypp::error::ok && r.size == expect;
}

bool compare_planes(const image& actual, const image& expected, bool expect_alpha) {
    if (actual.y != expected.y) return false;
    const std::size_t cn = chroma_width(expected.width) * chroma_height(expected.height);
    if (actual.format == qoypp::nv12) {
        for (std::size_t i = 0; i < cn; ++i) {
            if (actual.uv[2u * i] != expected.u[i] || actual.uv[2u * i + 1u] != expected.v[i]) return false;
        }
        return true;
    }
    if (actual.u != expected.u || actual.v != expected.v) return false;
    if (expect_alpha) return actual.a == expected.a;
    return true;
}

void check_case(const image& im) {
    std::vector<std::uint8_t> enc;
    const qoypp::result er = encode_whole(im, enc);
    QOIPP_CHECK_EQ(static_cast<int>(er.ec), static_cast<int>(qoypp::error::ok));
    enc.resize(static_cast<std::size_t>(er.size));

    const std::vector<std::uint8_t> block = make_qoy_block_buffer(im);
    const unsigned channels = im.format == qoypp::yuva420p ? 4u : 3u;
    std::vector<std::uint8_t> ref(static_cast<std::size_t>(qoypp::encode_bound(im.desc()).size));
    const int ref_len = qoy_ref_encode_block(block.data(), im.width, im.height, channels, im.colorspace,
                                             ref.data(), static_cast<int>(ref.size()));
    QOIPP_CHECK(ref_len > 0);
    ref.resize(static_cast<std::size_t>(ref_len));
    QOIPP_CHECK(enc == ref);

    const std::uint8_t ref_out_fmt = channels == 4u ? qoypp::yuva420p : qoypp::yuv420p;
    std::vector<std::uint8_t> ref_block(static_cast<std::size_t>(qoy_ref_block_size(im.width, im.height, channels)));
    const int ref_dec_len = qoy_ref_decode_block(enc.data(), static_cast<int>(enc.size()), channels,
                                                 ref_block.data(), static_cast<int>(ref_block.size()));
    QOIPP_CHECK_EQ(ref_dec_len, static_cast<int>(ref_block.size()));
    const image ref_dec = extract_qoy_block(ref_block, im.width, im.height, ref_out_fmt, im.colorspace);
    QOIPP_CHECK(compare_planes(ref_dec, im, channels == 4u));

    const std::uint8_t targets[3] = {qoypp::yuv420p, qoypp::yuva420p, qoypp::nv12};
    for (int ti = 0; ti < 3; ++ti) {
        const std::uint8_t target = targets[ti];
        image out; out.width = im.width; out.height = im.height; out.colorspace = im.colorspace;
        qoypp::desc dd;
        QOIPP_CHECK(decode_whole_ok(enc, target, out, &dd));
        QOIPP_CHECK_EQ(dd.width, im.width);
        QOIPP_CHECK_EQ(dd.height, im.height);
        QOIPP_CHECK_EQ(static_cast<int>(dd.format), static_cast<int>(channels == 4u ? qoypp::yuva420p : qoypp::yuv420p));
        QOIPP_CHECK_EQ(dd.colorspace, im.colorspace);
        image exp = im; exp.format = qoypp::yuv420p;
        if (target == qoypp::yuva420p) {
            if (channels == 3u) exp.a.assign(static_cast<std::size_t>(im.width) * im.height, 255u);
            QOIPP_CHECK(compare_planes(out, exp, true));
        } else {
            QOIPP_CHECK(compare_planes(out, exp, false));
        }
    }
}

void decode_all_entries(const std::vector<std::uint8_t>& stream, image& expected, bool alpha) {
    image out; out.width = expected.width; out.height = expected.height; out.colorspace = expected.colorspace;
    QOIPP_CHECK(decode_whole_ok(stream, alpha ? qoypp::yuva420p : qoypp::yuv420p, out));
    QOIPP_CHECK(compare_planes(out, expected, alpha));
    {
        const std::size_t cw = chroma_width(expected.width);
        const std::size_t ch = chroma_height(expected.height);
        const std::size_t n = static_cast<std::size_t>(expected.width) * expected.height;
        std::vector<std::uint8_t> y(n), u(cw * ch), v(cw * ch), a(alpha ? n : 0u);
        qoypp::decoder dec = alpha
            ? qoypp::decode_begin({y.data(), y.size()}, {u.data(), u.size()}, {v.data(), v.size()}, {a.data(), a.size()})
            : qoypp::decode_begin({y.data(), y.size()}, {u.data(), u.size()}, {v.data(), v.size()});
        for (std::size_t i = 0; i < stream.size(); ++i) {
            QOIPP_CHECK_EQ(static_cast<int>(dec.append(stream.data() + i, 1u)), static_cast<int>(qoypp::error::ok));
        }
        const qoypp::result e = dec.end();
        QOIPP_CHECK_EQ(static_cast<int>(e.ec), static_cast<int>(qoypp::error::ok));
        QOIPP_CHECK(dec.image_desc() != nullptr);
        QOIPP_CHECK(y == expected.y && u == expected.u && v == expected.v);
        if (alpha) QOIPP_CHECK(a == expected.a);
    }
    {
        const std::size_t cw = chroma_width(expected.width);
        const std::size_t ch = chroma_height(expected.height);
        const std::size_t n = static_cast<std::size_t>(expected.width) * expected.height;
        std::vector<std::uint8_t> y(n), u(cw * ch), v(cw * ch), a(alpha ? n : 0u);
        qoypp::desc d{};
        if (alpha) {
            const auto r = qoypp::decode_range(stream.data(), stream.data() + stream.size(),
                y.data(), u.data(), v.data(), a.data(), &d);
            QOIPP_CHECK_EQ(static_cast<int>(r.ec), static_cast<int>(qoypp::error::ok));
            QOIPP_CHECK(a == expected.a);
        } else {
            const auto r = qoypp::decode_range(stream.data(), stream.data() + stream.size(),
                y.data(), u.data(), v.data(), &d);
            QOIPP_CHECK_EQ(static_cast<int>(r.ec), static_cast<int>(qoypp::error::ok));
        }
        QOIPP_CHECK(y == expected.y && u == expected.u && v == expected.v);
        QOIPP_CHECK_EQ(d.width, expected.width);
    }
}

} // namespace

QOIPP_TEST(reference_whole_differential) {
    const std::uint8_t formats[3] = {qoypp::yuv420p, qoypp::yuva420p, qoypp::nv12};
    const std::uint32_t sizes[][2] = {{1,1},{1,2},{2,1},{2,2},{3,3},{5,4},{7,6},{8,8},{9,7},{17,13}};
    for (int fi = 0; fi < 3; ++fi) {
        for (int si = 0; si < 10; ++si) {
            for (int pattern = 0; pattern < 4; ++pattern) {
                const image im = make_image(sizes[si][0], sizes[si][1], formats[fi], pattern,
                                            static_cast<std::uint32_t>(fi * 100 + si * 10 + pattern + 1));
                check_case(im);
            }
        }
    }
}

QOIPP_TEST(reference_manual_chunks) {
    {
        std::vector<std::uint8_t> s; make_header(s, 2, 2, 3, 0);
        append_888(s, 1, 2, 3, 4, 10, 20); append_eof(s);
        image exp; exp.width = 2; exp.height = 2; exp.format = qoypp::yuv420p; exp.colorspace = 0;
        exp.y = {1, 3, 2, 4}; exp.u = {10}; exp.v = {20};
        decode_all_entries(s, exp, false);
    }
    {
        std::vector<std::uint8_t> s; make_header(s, 4, 2, 3, 1);
        append_888(s, 1, 2, 3, 4, 10, 20); s.push_back(0xFCu); append_eof(s);
        image exp; exp.width = 4; exp.height = 2; exp.format = qoypp::yuv420p; exp.colorspace = 1;
        exp.y = {1, 3, 3, 3, 2, 4, 4, 4}; exp.u = {10, 10}; exp.v = {20, 20};
        decode_all_entries(s, exp, false);
    }
    {
        std::vector<std::uint8_t> s; make_header(s, 2, 6, 3, 0);
        append_888(s, 1, 2, 3, 4, 10, 20); s.push_back(0xFDu); s.push_back(0x00u); append_eof(s);
        image exp; exp.width = 2; exp.height = 6; exp.format = qoypp::yuv420p; exp.colorspace = 0;
        exp.y = {1, 3, 2, 4, 3, 3, 4, 4, 3, 3, 4, 4}; exp.u = {10,10,10}; exp.v = {20,20,20};
        decode_all_entries(s, exp, false);
    }
    {
        std::vector<std::uint8_t> s; make_header(s, 2, 262, 3, 0);
        append_888(s, 1, 2, 3, 4, 10, 20);
        s.push_back(0xFDu); s.push_back(0x80u); s.push_back(0x00u); append_eof(s);
        image exp; exp.width = 2; exp.height = 262; exp.format = qoypp::yuv420p; exp.colorspace = 0;
        exp.y.assign(2u * 262u, 0u); exp.u.assign(131u, 10u); exp.v.assign(131u, 20u);
        exp.y[0] = 1; exp.y[1] = 3; exp.y[2] = 2; exp.y[3] = 4;
        for (std::size_t r = 2; r < 262; r += 2) {
            exp.y[r * 2u + 0u] = 3; exp.y[r * 2u + 1u] = 3;
            exp.y[(r + 1u) * 2u + 0u] = 4; exp.y[(r + 1u) * 2u + 1u] = 4;
        }
        decode_all_entries(s, exp, false);
    }
    {
        std::vector<std::uint8_t> s; make_header(s, 2, 2, 4, 0);
        s.push_back(0xF8u); s.push_back(200u);
        append_888(s, 1, 2, 3, 4, 10, 20); append_eof(s);
        image exp; exp.width = 2; exp.height = 2; exp.format = qoypp::yuva420p; exp.colorspace = 0;
        exp.y = {1, 3, 2, 4}; exp.u = {10}; exp.v = {20}; exp.a = {200,200,200,200};
        decode_all_entries(s, exp, true);
    }
    {
        std::vector<std::uint8_t> s; make_header(s, 2, 2, 4, 0);
        s.push_back(0xFBu); s.push_back(1u); s.push_back(2u); s.push_back(3u); s.push_back(4u);
        append_888(s, 1, 2, 3, 4, 10, 20); append_eof(s);
        image exp; exp.width = 2; exp.height = 2; exp.format = qoypp::yuva420p; exp.colorspace = 0;
        exp.y = {1, 3, 2, 4}; exp.u = {10}; exp.v = {20}; exp.a = {1, 3, 2, 4};
        decode_all_entries(s, exp, true);
    }
    {
        std::vector<std::uint8_t> s; make_header(s, 2, 2, 4, 0);
        s.push_back(0xF9u); s.push_back(0x9Cu);
        append_888(s, 1, 2, 3, 4, 10, 20); append_eof(s);
        image exp; exp.width = 2; exp.height = 2; exp.format = qoypp::yuva420p; exp.colorspace = 0;
        exp.y = {1, 3, 2, 4}; exp.u = {10}; exp.v = {20}; exp.a = {255, 0, 254, 252};
        decode_all_entries(s, exp, true);
    }
    {
        std::vector<std::uint8_t> s; make_header(s, 2, 2, 3, 0);
        append_888(s, 0xFF, 0xFF, 0xFE, 0xFD, 0xFF, 0x00); append_eof(s);
        image exp; exp.width = 2; exp.height = 2; exp.format = qoypp::yuv420p; exp.colorspace = 0;
        exp.y = {0xFF, 0xFE, 0xFF, 0xFD}; exp.u = {0xFF}; exp.v = {0x00};
        decode_all_entries(s, exp, false);
    }
}

QOIPP_TEST(reference_three_channel_odd_block_buffers) {
    {
        const std::uint8_t exact_block[6] = {1u, 2u, 3u, 4u, 10u, 20u};
        std::uint8_t out[64];
        const int len = qoy_ref_encode_block(exact_block, 2u, 2u, 3u, 0u, out, static_cast<int>(sizeof(out)));
        QOIPP_CHECK(len > 0);
    }
    const std::uint32_t sizes[][2] = {
        {2,2}, {4,2}, {2,4}, {4,4}, {6,4},
        {1,1}, {1,2}, {2,1}, {3,1}, {1,3}, {3,3}, {5,4}, {7,6}, {9,7}, {17,13}
    };
    const std::uint8_t formats[2] = {qoypp::yuv420p, qoypp::nv12};
    for (int fi = 0; fi < 2; ++fi) {
        for (std::size_t si = 0; si < sizeof(sizes) / sizeof(sizes[0]); ++si) {
            for (int pattern = 0; pattern < 4; ++pattern) {
                const image im = make_image(sizes[si][0], sizes[si][1], formats[fi], pattern,
                                            static_cast<std::uint32_t>(fi * 97 + si * 7 + pattern + 3));
                const std::vector<std::uint8_t> block = make_qoy_block_buffer(im);
                QOIPP_CHECK_EQ(block.size(),
                               static_cast<std::size_t>(qoy_ref_block_size(im.width, im.height, 3u)));
                std::vector<std::uint8_t> enc;
                const qoypp::result er = encode_whole(im, enc);
                QOIPP_CHECK_EQ(static_cast<int>(er.ec), static_cast<int>(qoypp::error::ok));
                enc.resize(static_cast<std::size_t>(er.size));
                std::vector<std::uint8_t> ref(
                    static_cast<std::size_t>(qoypp::encode_bound(im.desc()).size));
                const int ref_len = qoy_ref_encode_block(block.data(), im.width, im.height, 3u,
                                                         im.colorspace, ref.data(),
                                                         static_cast<int>(ref.size()));
                QOIPP_CHECK(ref_len > 0);
                ref.resize(static_cast<std::size_t>(ref_len));
                QOIPP_CHECK(enc == ref);
                std::vector<std::uint8_t> decoded(
                    static_cast<std::size_t>(qoy_ref_block_size(im.width, im.height, 3u)));
                const int dec_len = qoy_ref_decode_block(enc.data(), static_cast<int>(enc.size()),
                                                        3u, decoded.data(),
                                                        static_cast<int>(decoded.size()));
                QOIPP_CHECK_EQ(dec_len, static_cast<int>(decoded.size()));
                const image back = extract_qoy_block(decoded, im.width, im.height,
                                                     qoypp::yuv420p, im.colorspace);
                QOIPP_CHECK(compare_planes(back, im, false));
            }
        }
    }
}
