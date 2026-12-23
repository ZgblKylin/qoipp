#include "test_data.hpp"

#include <algorithm>
#include <sstream>

namespace qoipp_test {

rng::rng(std::uint64_t seed) : state(seed ? seed : 0x9e3779b97f4a7c15ULL) {}

std::uint64_t rng::next() {
    std::uint64_t z = (state += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}

std::uint32_t rng::below(std::uint32_t bound) {
    return bound ? static_cast<std::uint32_t>(next() % bound) : 0;
}

std::uint8_t rng::byte() {
    return static_cast<std::uint8_t>(next() & 0xffu);
}

qoipp::desc make_desc(std::uint32_t width, std::uint32_t height,
                      std::uint8_t channels, std::uint8_t colorspace) {
    qoipp::desc d;
    d.width = width;
    d.height = height;
    d.channels = channels;
    d.colorspace = colorspace;
    return d;
}

qoipp::desc to_desc(const image& img) {
    return make_desc(img.width, img.height, img.channels, img.colorspace);
}

qoipp::bytes_view view(const std::vector<std::uint8_t>& bytes) {
    qoipp::bytes_view v;
    v.data = bytes.empty() ? nullptr : bytes.data();
    v.size = bytes.size();
    return v;
}

qoipp::byte_buffer mutable_buffer(std::vector<std::uint8_t>& bytes) {
    qoipp::byte_buffer b;
    b.data = bytes.empty() ? nullptr : bytes.data();
    b.size = bytes.size();
    return b;
}

const char* error_name(qoipp::error ec) {
    switch (ec) {
        case qoipp::error::ok: return "ok";
        case qoipp::error::invalid_argument: return "invalid_argument";
        case qoipp::error::invalid_state: return "invalid_state";
        case qoipp::error::invalid_header: return "invalid_header";
        case qoipp::error::truncated: return "truncated";
        case qoipp::error::invalid_data: return "invalid_data";
        case qoipp::error::buffer_too_small: return "buffer_too_small";
        case qoipp::error::wrong_size: return "wrong_size";
        case qoipp::error::sink_error: return "sink_error";
        case qoipp::error::caller_exception: return "caller_exception";
        case qoipp::error::size_overflow: return "size_overflow";
    }
    return "unknown_error";
}

const char* pattern_name(pattern p) {
    switch (p) {
        case pattern::solid: return "solid";
        case pattern::long_run: return "long_run";
        case pattern::gradient: return "gradient";
        case pattern::noise: return "noise";
        case pattern::palette: return "palette";
        case pattern::alpha_ramp: return "alpha_ramp";
        case pattern::boundary: return "boundary";
        case pattern::index_collision: return "index_collision";
        case pattern::checker: return "checker";
        case pattern::initial: return "initial";
    }
    return "unknown";
}

namespace {

struct rgba {
    std::uint8_t r;
    std::uint8_t g;
    std::uint8_t b;
    std::uint8_t a;
};

void put_pixel(std::vector<std::uint8_t>& out, std::uint8_t channels, const rgba& px) {
    out.push_back(px.r);
    out.push_back(px.g);
    out.push_back(px.b);
    if (channels == 4) {
        out.push_back(px.a);
    }
}

std::uint8_t add_wrap(std::uint8_t value, int delta) {
    return static_cast<std::uint8_t>((static_cast<int>(value) + delta) & 0xff);
}

} // namespace

image make_image(std::uint32_t width, std::uint32_t height, std::uint8_t channels,
                 std::uint8_t colorspace, pattern pat, std::uint64_t seed,
                 const std::string& name) {
    image img;
    img.width = width;
    img.height = height;
    img.channels = channels;
    img.colorspace = colorspace;
    img.name = name;
    const std::size_t count = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    img.pixels.reserve(count * channels);
    rng r(seed ^ (static_cast<std::uint64_t>(pat) * 0x9e3779b97f4a7c15ULL) ^
          (static_cast<std::uint64_t>(channels) << 32));

    const rgba palette[8] = {
        {0, 0, 0, 255}, {255, 255, 255, 255}, {10, 20, 30, 40}, {10, 20, 30, 255},
        {200, 100, 50, 255}, {200, 100, 50, 40}, {1, 2, 3, 4}, {123, 45, 67, 255}
    };

    switch (pat) {
        case pattern::solid: {
            const rgba px = {17, 34, 51, channels == 4 ? static_cast<std::uint8_t>(200) : static_cast<std::uint8_t>(255)};
            for (std::size_t i = 0; i < count; ++i) {
                put_pixel(img.pixels, channels, px);
            }
            break;
        }
        case pattern::long_run: {
            const std::size_t runs[] = {1, 2, 3, 5, 61, 62, 63, 124, 125, 200, 4, 62, 1};
            std::size_t run_index = 0;
            std::size_t produced = 0;
            while (produced < count) {
                std::size_t len = runs[run_index % (sizeof(runs) / sizeof(runs[0]))];
                const rgba px = {
                    static_cast<std::uint8_t>((run_index * 37 + 11) & 0xff),
                    static_cast<std::uint8_t>((run_index * 53 + 7) & 0xff),
                    static_cast<std::uint8_t>((run_index * 71 + 3) & 0xff),
                    channels == 4 ? static_cast<std::uint8_t>((run_index * 29 + 1) & 0xff) : static_cast<std::uint8_t>(255)
                };
                if (len > count - produced) {
                    len = count - produced;
                }
                for (std::size_t k = 0; k < len; ++k) {
                    put_pixel(img.pixels, channels, px);
                }
                produced += len;
                ++run_index;
            }
            break;
        }
        case pattern::gradient: {
            for (std::size_t i = 0; i < count; ++i) {
                const rgba px = {
                    static_cast<std::uint8_t>((i / 13) & 0xff),
                    static_cast<std::uint8_t>((i / 11) & 0xff),
                    static_cast<std::uint8_t>((i / 17) & 0xff),
                    channels == 4 ? static_cast<std::uint8_t>((200 + (i / 23)) & 0xff) : static_cast<std::uint8_t>(255)
                };
                put_pixel(img.pixels, channels, px);
            }
            break;
        }
        case pattern::noise: {
            for (std::size_t i = 0; i < count; ++i) {
                const rgba px = {
                    r.byte(),
                    r.byte(),
                    r.byte(),
                    channels == 4 ? r.byte() : static_cast<std::uint8_t>(255)
                };
                put_pixel(img.pixels, channels, px);
            }
            break;
        }
        case pattern::palette: {
            std::uint32_t last = 0;
            for (std::size_t i = 0; i < count; ++i) {
                std::uint32_t pick = r.below(8);
                if ((r.next() & 3u) == 0u) {
                    pick = last;
                }
                last = pick;
                put_pixel(img.pixels, channels, palette[pick]);
            }
            break;
        }
        case pattern::alpha_ramp: {
            if (channels == 4) {
                for (std::size_t i = 0; i < count; ++i) {
                    const rgba px = {
                        40,
                        80,
                        120,
                        static_cast<std::uint8_t>(((i / 3) * 37 + 5) & 0xff)
                    };
                    put_pixel(img.pixels, channels, px);
                }
            } else {
                for (std::size_t i = 0; i < count; ++i) {
                    const rgba px = {
                        static_cast<std::uint8_t>((i * 5 + 1) & 0xff),
                        static_cast<std::uint8_t>((i * 3 + 9) & 0xff),
                        static_cast<std::uint8_t>((i * 9 + 2) & 0xff),
                        255
                    };
                    put_pixel(img.pixels, channels, px);
                }
            }
            break;
        }
        case pattern::boundary: {
            const int deltas[] = {-33, -32, -31, -9, -8, -7, -3, -2, -1, 0, 1, 2, 3, 7, 8, 9, 31, 32, 33};
            rgba prev = {0, 0, 0, 255};
            for (std::size_t i = 0; i < count; ++i) {
                rgba next = prev;
                const int dr = deltas[r.below(sizeof(deltas) / sizeof(deltas[0]))];
                const int dg = deltas[r.below(sizeof(deltas) / sizeof(deltas[0]))];
                const int db = deltas[r.below(sizeof(deltas) / sizeof(deltas[0]))];
                next.r = add_wrap(prev.r, dr);
                next.g = add_wrap(prev.g, dg);
                next.b = add_wrap(prev.b, db);
                if (channels == 4 && (r.next() & 3u) == 0u) {
                    next.a = add_wrap(prev.a, deltas[r.below(sizeof(deltas) / sizeof(deltas[0]))]);
                }
                put_pixel(img.pixels, channels, next);
                prev = next;
            }
            break;
        }
        case pattern::index_collision: {
            std::vector<std::vector<rgba> > buckets(64);
            for (int rr = 0; rr < 64; ++rr) {
                for (int gg = 0; gg < 64; ++gg) {
                    for (int bb = 0; bb < 64; ++bb) {
                        const std::uint32_t hash =
                            (static_cast<std::uint32_t>(rr) * 3u +
                             static_cast<std::uint32_t>(gg) * 5u +
                             static_cast<std::uint32_t>(bb) * 7u +
                             255u * 11u) & 63u;
                        if (buckets[hash].size() < 3u) {
                            rgba px;
                            px.r = static_cast<std::uint8_t>(rr * 4 + 1);
                            px.g = static_cast<std::uint8_t>(gg * 4 + 1);
                            px.b = static_cast<std::uint8_t>(bb * 4 + 1);
                            px.a = 255;
                            buckets[hash].push_back(px);
                        }
                    }
                }
            }
            const std::size_t sequence[] = {0, 1, 0, 0, 1, 2, 0, 2, 2, 1, 0, 1, 1, 2, 0, 2};
            for (std::size_t i = 0; i < count; ++i) {
                const std::vector<rgba>& bucket = buckets[7];
                rgba px = bucket[sequence[i % (sizeof(sequence) / sizeof(sequence[0]))] % bucket.size()];
                if (channels == 3) {
                    px.a = 255;
                }
                put_pixel(img.pixels, channels, px);
            }
            break;
        }
        case pattern::checker: {
            const rgba a = {10, 20, 30, 255};
            const rgba b = {200, 150, 100, 50};
            for (std::size_t i = 0; i < count; ++i) {
                rgba px = (i % 2u) ? b : a;
                if (channels == 3) {
                    px.a = 255;
                }
                put_pixel(img.pixels, channels, px);
            }
            break;
        }
        case pattern::initial: {
            const rgba colors[] = {
                {0, 0, 0, 255}, {0, 0, 0, 255}, {1, 2, 3, 255}, {0, 0, 0, 255},
                {255, 255, 255, 255}, {1, 2, 3, 4}, {0, 0, 0, 255}
            };
            for (std::size_t i = 0; i < count; ++i) {
                rgba px = colors[i % (sizeof(colors) / sizeof(colors[0]))];
                if (channels == 3) {
                    px.a = 255;
                }
                put_pixel(img.pixels, channels, px);
            }
            break;
        }
    }
    return img;
}

std::vector<image> differential_images() {
    std::vector<image> images;
    images.push_back(make_image(1, 1, 3, 0, pattern::solid, 1, "1x1 solid rgb srgb"));
    images.push_back(make_image(1, 1, 4, 1, pattern::solid, 2, "1x1 solid rgba linear"));
    images.push_back(make_image(1, 1, 3, 1, pattern::initial, 3, "1x1 initial rgb linear"));
    images.push_back(make_image(1, 1, 4, 0, pattern::initial, 4, "1x1 initial rgba srgb"));
    images.push_back(make_image(1, 2, 4, 0, pattern::solid, 5, "1x2 solid rgba"));
    images.push_back(make_image(2, 1, 3, 0, pattern::solid, 6, "2x1 solid rgb"));
    images.push_back(make_image(1, 7, 3, 0, pattern::solid, 7, "1x7 solid rgb"));
    images.push_back(make_image(7, 1, 4, 1, pattern::solid, 8, "7x1 solid rgba"));
    images.push_back(make_image(1, 130, 4, 0, pattern::long_run, 9, "1x130 long_run rgba"));
    images.push_back(make_image(300, 1, 3, 1, pattern::long_run, 10, "300x1 long_run rgb"));
    images.push_back(make_image(65, 1, 4, 0, pattern::long_run, 11, "65x1 long_run rgba"));
    images.push_back(make_image(1, 62, 4, 0, pattern::long_run, 12, "1x62 long_run rgba"));
    images.push_back(make_image(4, 4, 3, 0, pattern::gradient, 13, "4x4 gradient rgb"));
    images.push_back(make_image(16, 16, 4, 1, pattern::gradient, 14, "16x16 gradient rgba"));
    images.push_back(make_image(33, 17, 3, 0, pattern::gradient, 15, "33x17 gradient rgb"));
    images.push_back(make_image(9, 7, 3, 0, pattern::noise, 16, "9x7 noise rgb"));
    images.push_back(make_image(16, 16, 4, 1, pattern::noise, 17, "16x16 noise rgba"));
    images.push_back(make_image(3, 3, 4, 0, pattern::noise, 18, "3x3 noise rgba"));
    images.push_back(make_image(13, 9, 3, 0, pattern::palette, 19, "13x9 palette rgb"));
    images.push_back(make_image(13, 9, 4, 1, pattern::palette, 20, "13x9 palette rgba"));
    images.push_back(make_image(17, 5, 4, 0, pattern::alpha_ramp, 21, "17x5 alpha_ramp rgba"));
    images.push_back(make_image(10, 4, 3, 0, pattern::alpha_ramp, 22, "10x4 alpha_ramp rgb"));
    images.push_back(make_image(32, 8, 3, 0, pattern::boundary, 23, "32x8 boundary rgb"));
    images.push_back(make_image(32, 8, 4, 1, pattern::boundary, 24, "32x8 boundary rgba"));
    images.push_back(make_image(7, 7, 4, 0, pattern::boundary, 25, "7x7 boundary rgba"));
    images.push_back(make_image(8, 8, 3, 0, pattern::index_collision, 26, "8x8 index_collision rgb"));
    images.push_back(make_image(8, 8, 4, 0, pattern::index_collision, 27, "8x8 index_collision rgba"));
    images.push_back(make_image(4, 4, 3, 0, pattern::checker, 28, "4x4 checker rgb"));
    images.push_back(make_image(4, 4, 4, 1, pattern::checker, 29, "4x4 checker rgba"));
    images.push_back(make_image(5, 1, 4, 0, pattern::initial, 30, "5x1 initial rgba"));
    images.push_back(make_image(3, 3, 3, 0, pattern::initial, 31, "3x3 initial rgb"));
    images.push_back(make_image(64, 64, 4, 0, pattern::gradient, 32, "64x64 gradient rgba"));
    images.push_back(make_image(23, 7, 4, 1, pattern::noise, 33, "23x7 noise rgba"));
    return images;
}

void append_u32_be(std::vector<std::uint8_t>& out, std::uint32_t value) {
    out.push_back(static_cast<std::uint8_t>((value >> 24) & 0xffu));
    out.push_back(static_cast<std::uint8_t>((value >> 16) & 0xffu));
    out.push_back(static_cast<std::uint8_t>((value >> 8) & 0xffu));
    out.push_back(static_cast<std::uint8_t>(value & 0xffu));
}

std::vector<std::uint8_t> make_header(std::uint32_t width, std::uint32_t height,
                                      std::uint8_t channels, std::uint8_t colorspace) {
    std::vector<std::uint8_t> header;
    header.reserve(14);
    header.push_back(static_cast<std::uint8_t>('q'));
    header.push_back(static_cast<std::uint8_t>('o'));
    header.push_back(static_cast<std::uint8_t>('i'));
    header.push_back(static_cast<std::uint8_t>('f'));
    append_u32_be(header, width);
    append_u32_be(header, height);
    header.push_back(channels);
    header.push_back(colorspace);
    return header;
}

void append_end_marker(std::vector<std::uint8_t>& out) {
    out.push_back(0);
    out.push_back(0);
    out.push_back(0);
    out.push_back(0);
    out.push_back(0);
    out.push_back(0);
    out.push_back(0);
    out.push_back(1);
}

std::vector<std::uint8_t> make_stream(std::uint32_t width, std::uint32_t height,
                                      std::uint8_t channels, std::uint8_t colorspace,
                                      const std::vector<std::uint8_t>& chunks,
                                      bool include_marker) {
    std::vector<std::uint8_t> out = make_header(width, height, channels, colorspace);
    out.insert(out.end(), chunks.begin(), chunks.end());
    if (include_marker) {
        append_end_marker(out);
    }
    return out;
}

std::string hex(const std::uint8_t* data, std::size_t size, std::size_t max_bytes) {
    std::ostringstream out;
    const std::size_t shown = std::min(size, max_bytes);
    for (std::size_t i = 0; i < shown; ++i) {
        if (i != 0) {
            out << ' ';
        }
        const unsigned value = data[i];
        out << "0123456789abcdef"[value >> 4] << "0123456789abcdef"[value & 0x0fu];
    }
    if (shown < size) {
        out << " ... (" << size << " bytes)";
    }
    return out.str();
}

std::string hex(const std::vector<std::uint8_t>& bytes, std::size_t max_bytes) {
    return hex(bytes.empty() ? nullptr : bytes.data(), bytes.size(), max_bytes);
}

std::string bytes_to_string(const std::vector<std::uint8_t>& bytes, std::size_t max_bytes) {
    return hex(bytes, max_bytes);
}

std::string first_difference(const std::vector<std::uint8_t>& expected,
                             const std::vector<std::uint8_t>& actual) {
    std::size_t index = 0;
    const std::size_t common = std::min(expected.size(), actual.size());
    while (index < common && expected[index] == actual[index]) {
        ++index;
    }
    std::ostringstream out;
    out << "first difference at byte " << index
        << " (expected size " << expected.size() << ", actual size " << actual.size() << ")";
    if (index < expected.size()) {
        out << "; expected[" << index << "]=0x" << std::hex << static_cast<unsigned>(expected[index]) << std::dec;
    } else {
        out << "; expected ended";
    }
    if (index < actual.size()) {
        out << ", actual[" << index << "]=0x" << std::hex << static_cast<unsigned>(actual[index]) << std::dec;
    } else {
        out << ", actual ended";
    }
    const std::size_t start = index > 8 ? index - 8 : 0;
    if (start < expected.size()) {
        const std::size_t end = std::min(expected.size(), start + 24);
        out << "; expected[" << start << ".." << end << ")=" << hex(expected.data() + start, end - start);
    }
    if (start < actual.size()) {
        const std::size_t end = std::min(actual.size(), start + 24);
        out << "; actual[" << start << ".." << end << ")=" << hex(actual.data() + start, end - start);
    }
    return out.str();
}

std::vector<std::uint8_t> encode_ok(const image& img) {
    const qoipp::desc d = to_desc(img);
    const qoipp::result bound = qoipp::encode_bound(d);
    QOIPP_CHECK_EC(bound.ec, qoipp::error::ok);
    std::vector<std::uint8_t> out(static_cast<std::size_t>(bound.size));
    const qoipp::result r = qoipp::encode(d, view(img.pixels), mutable_buffer(out));
    QOIPP_CHECK_EC(r.ec, qoipp::error::ok);
    QOIPP_CHECK_LE(r.size, static_cast<std::uint64_t>(out.size()));
    out.resize(static_cast<std::size_t>(r.size));
    return out;
}

std::vector<std::uint8_t> decode_ok(const std::vector<std::uint8_t>& encoded,
                                    unsigned channels, qoipp::desc* out_desc) {
    const qoipp::result sz = qoipp::decode_size(view(encoded), channels);
    QOIPP_CHECK_EC(sz.ec, qoipp::error::ok);
    std::vector<std::uint8_t> out(static_cast<std::size_t>(sz.size));
    qoipp::desc d = make_desc(0, 0, 0, 0);
    const qoipp::result r = qoipp::decode(view(encoded), d, mutable_buffer(out), channels);
    QOIPP_CHECK_EC(r.ec, qoipp::error::ok);
    QOIPP_CHECK_LE(r.size, static_cast<std::uint64_t>(out.size()));
    out.resize(static_cast<std::size_t>(r.size));
    if (out_desc) {
        *out_desc = d;
    }
    return out;
}

namespace {

bool sink_write_impl(sink_state* state, const std::uint8_t* data, std::size_t size) noexcept {
    if (!state) {
        return false;
    }
    ++state->calls;
    if (size == 0) {
        ++state->zero_length_calls;
        return true;
    }
    if (state->calls == state->fail_on_call) {
        return false;
    }
    if (state->bytes.size() + size > state->fail_over_bytes) {
        return false;
    }
    state->bytes.insert(state->bytes.end(), data, data + size);
    return true;
}

} // namespace

bool capture_sink::write(const std::uint8_t* data, std::size_t size) noexcept {
    return sink_write_impl(state, data, size);
}

bool move_only_sink::write(const std::uint8_t* data, std::size_t size) noexcept {
    return sink_write_impl(state, data, size);
}

} // namespace qoipp_test
