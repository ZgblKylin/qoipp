#include "bench_image.hpp"

#include "bench_stats.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>

namespace qoipp_bench {

namespace {

std::uint8_t clamp_byte(int v) noexcept {
    if (v < 0) {
        return 0;
    }
    if (v > 255) {
        return 255;
    }
    return static_cast<std::uint8_t>(v);
}

std::uint32_t hash2(std::uint32_t x, std::uint32_t y, std::uint32_t salt) noexcept {
    std::uint32_t h = x * 0x9e3779b1U ^ y * 0x85ebca77U ^ salt;
    h ^= h >> 16;
    h *= 0x7feb352dU;
    h ^= h >> 15;
    h *= 0x846ca68bU;
    h ^= h >> 16;
    return h;
}

void fill_gradient(image_case& c) {
    const std::uint32_t w = c.width;
    const std::uint32_t h = c.height;
    std::uint8_t* p = c.pixels.data();
    for (std::uint32_t y = 0; y < h; ++y) {
        for (std::uint32_t x = 0; x < w; ++x) {
            p[0] = static_cast<std::uint8_t>((x * 255U + (w - 1U) / 2U) / (w - 1U));
            p[1] = static_cast<std::uint8_t>((y * 255U + (h - 1U) / 2U) / (h - 1U));
            p[2] = static_cast<std::uint8_t>(((x + y) * 255U + (w + h - 2U) / 2U) / (w + h - 2U));
            p += 3;
        }
    }
}

void fill_photo(image_case& c) {
    const std::uint32_t w = c.width;
    const std::uint32_t h = c.height;
    const bool alpha = c.channels == 4;
    std::uint8_t* p = c.pixels.data();
    for (std::uint32_t y = 0; y < h; ++y) {
        for (std::uint32_t x = 0; x < w; ++x) {
            const double fx = static_cast<double>(x);
            const double fy = static_cast<double>(y);
            const double w1 = std::sin(fx * 0.017 + fy * 0.011);
            const double w2 = std::sin(fx * 0.031 - fy * 0.023 + 1.3);
            const double w3 = std::cos(fx * 0.007 - fy * 0.013 + 0.7);
            const double w4 = std::sin((fx + fy) * 0.023 + 0.4);
            int r = static_cast<int>(std::lround(118.0 + 50.0 * w1 + 18.0 * w2 + 10.0 * w3));
            int g = static_cast<int>(std::lround(124.0 + 42.0 * w3 + 22.0 * w4 + 12.0 * w1));
            int b = static_cast<int>(std::lround(136.0 + 38.0 * w2 + 20.0 * std::cos(fx * 0.011 + fy * 0.005) + 10.0 * w3));
            if ((((x / 128U) + (y / 96U)) & 1U) != 0U) {
                r += 10;
                g -= 8;
                b += 6;
            }
            const std::uint32_t n = hash2(x, y, 0x51ed270bU);
            r += static_cast<int>(n & 7U) - 3;
            g += static_cast<int>((n >> 3) & 7U) - 3;
            b += static_cast<int>((n >> 6) & 7U) - 3;
            p[0] = clamp_byte(r);
            p[1] = clamp_byte(g);
            p[2] = clamp_byte(b);
            if (alpha) {
                p[3] = 255;
                p += 4;
            } else {
                p += 3;
            }
        }
    }
}

void fill_ui(image_case& c) {
    const std::uint32_t w = c.width;
    const std::uint32_t h = c.height;
    const bool alpha = c.channels == 4;
    std::uint8_t* p = c.pixels.data();
    for (std::uint32_t y = 0; y < h; ++y) {
        for (std::uint32_t x = 0; x < w; ++x) {
            int r = 30;
            int g = 34;
            int b = 42;
            if (y < 48) {
                r = 242;
                g = 244;
                b = 247;
            } else if (x < 160) {
                r = 22;
                g = 26;
                b = 33;
            } else {
                const std::uint32_t rel_y = y - 48;
                const std::uint32_t band = rel_y / 72;
                const std::uint32_t off = rel_y % 72;
                if (off < 6) {
                    r = 18;
                    g = 22;
                    b = 28;
                } else if (off >= 20 && off < 34) {
                    const std::uint32_t rel_x = x - 192;
                    if (x >= 192 && x + 48 < w && (rel_x % 96) < 64) {
                        switch (band % 4U) {
                        case 0: r = 210; g = 214; b = 220; break;
                        case 1: r = 176; g = 182; b = 192; break;
                        case 2: r = 156; g = 164; b = 176; break;
                        default: r = 196; g = 200; b = 208; break;
                        }
                    }
                } else if (band == 2 && x > w / 2 && x < w / 2 + w / 4 && off >= 44 && off < 60) {
                    r = 64;
                    g = 132;
                    b = 220;
                } else if (band == 3 && x > w / 3 && x < w / 3 + w / 3 && off >= 44 && off < 60) {
                    r = 56;
                    g = 160;
                    b = 104;
                }
            }
            p[0] = static_cast<std::uint8_t>(r);
            p[1] = static_cast<std::uint8_t>(g);
            p[2] = static_cast<std::uint8_t>(b);
            if (alpha) {
                p[3] = 255;
                p += 4;
            } else {
                p += 3;
            }
        }
    }
}

void fill_noise(image_case& c, std::uint64_t seed) {
    splitmix64 rng(seed);
    const bool alpha = c.channels == 4;
    std::uint8_t* p = c.pixels.data();
    for (std::size_t i = 0; i < static_cast<std::size_t>(c.width) * c.height; ++i) {
        const std::uint64_t z = rng.next();
        p[0] = static_cast<std::uint8_t>(z & 0xffU);
        p[1] = static_cast<std::uint8_t>((z >> 8) & 0xffU);
        p[2] = static_cast<std::uint8_t>((z >> 16) & 0xffU);
        if (alpha) {
            p[3] = static_cast<std::uint8_t>((z >> 24) & 0xffU);
            p += 4;
        } else {
            p += 3;
        }
    }
}

void fill_alpha(image_case& c) {
    const std::uint32_t w = c.width;
    const std::uint32_t h = c.height;
    std::uint8_t* p = c.pixels.data();
    for (std::uint32_t y = 0; y < h; ++y) {
        for (std::uint32_t x = 0; x < w; ++x) {
            const double fx = static_cast<double>(x);
            const double fy = static_cast<double>(y);
            const double sx = std::sin(fx * 0.021 + 0.3);
            const double sy = std::cos(fy * 0.017 + 0.6);
            int r = static_cast<int>(std::lround(120.0 + 70.0 * sx + 15.0 * std::sin(fy * 0.05)));
            int g = static_cast<int>(std::lround(110.0 + 60.0 * sy + 18.0 * std::cos(fx * 0.033)));
            int b = static_cast<int>(std::lround(140.0 + 50.0 * std::sin((fx + fy) * 0.011)));
            int a = 140 + static_cast<int>(std::lround(80.0 * std::sin(fx * 0.013) * std::cos(fy * 0.011)));
            a += (((x / 48U) + (y / 48U)) & 1U) != 0U ? 25 : -25;
            p[0] = clamp_byte(r);
            p[1] = clamp_byte(g);
            p[2] = clamp_byte(b);
            p[3] = clamp_byte(a);
            p += 4;
        }
    }
}

} // namespace

std::vector<image_spec> image_specs() {
    return {
        {"photo_4ch", 4, "photo-like smooth scene with fine detail, opaque alpha"},
        {"photo_3ch", 3, "photo-like smooth scene with fine detail, RGB"},
        {"ui_4ch", 4, "UI screenshot with flat panels, text-like bars and long runs, RGBA"},
        {"ui_3ch", 3, "UI screenshot with flat panels, text-like bars and long runs, RGB"},
        {"gradient_3ch", 3, "smooth RGB channel ramps"},
        {"noise_4ch", 4, "uniform random RGBA noise"},
        {"noise_3ch", 3, "uniform random RGB noise"},
        {"alpha_4ch", 4, "smooth colour with varying alpha blocks"},
    };
}

image_case generate_image(const image_spec& spec, std::uint32_t dimension) {
    image_case c;
    c.id = spec.id;
    c.description = spec.description;
    c.width = dimension;
    c.height = dimension;
    c.channels = spec.channels;
    c.colorspace = 0;
    c.pixels.resize(static_cast<std::size_t>(dimension) * dimension * spec.channels);
    if (spec.id.compare(0, 5, "photo") == 0) {
        fill_photo(c);
    } else if (spec.id.compare(0, 2, "ui") == 0) {
        fill_ui(c);
    } else if (spec.id.compare(0, 8, "gradient") == 0) {
        fill_gradient(c);
    } else if (spec.id.compare(0, 5, "noise") == 0) {
        fill_noise(c, (spec.channels == 4) ? 0x123456789abcdef0ULL : 0xfedcba9876543210ULL);
    } else if (spec.id.compare(0, 5, "alpha") == 0) {
        fill_alpha(c);
    } else {
        std::abort();
    }
    return c;
}

} // namespace qoipp_bench
