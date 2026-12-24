#ifndef QOI_RGB_ROUTE_SYNTHETIC_RGBA_HPP
#define QOI_RGB_ROUTE_SYNTHETIC_RGBA_HPP

// Deterministic exploratory RGBA fixtures (transparent icon, sprite sheet,
// text-like strip, smooth semi-transparent ramp).  These are NOT a
// representative sample; they only probe the "少色/透明图" corner that
// the generated alpha_4ch fixture (smooth, strongly varying alpha) does not cover.

#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace rgb_route {

struct SyntheticImage {
    std::string id;
    std::uint32_t w = 0;
    std::uint32_t h = 0;
    std::vector<std::uint8_t> rgba;
};

inline std::uint32_t synth_hash(std::uint32_t x, std::uint32_t y, std::uint32_t salt) {
    std::uint32_t h = x * 0x9e3779b1U ^ y * 0x85ebca77U ^ salt;
    h ^= h >> 16;
    h *= 0x7feb352dU;
    h ^= h >> 15;
    h *= 0x846ca68bU;
    h ^= h >> 16;
    return h;
}

inline void synth_put(SyntheticImage& im, std::uint32_t x, std::uint32_t y,
                      int r, int g, int b, int a) {
    const std::size_t i = (static_cast<std::size_t>(y) * im.w + x) * 4u;
    im.rgba[i + 0] = static_cast<std::uint8_t>(r);
    im.rgba[i + 1] = static_cast<std::uint8_t>(g);
    im.rgba[i + 2] = static_cast<std::uint8_t>(b);
    im.rgba[i + 3] = static_cast<std::uint8_t>(a);
}

inline SyntheticImage make_sprite() {
    SyntheticImage im; im.id = "syn/sprite_256"; im.w = 256; im.h = 256;
    im.rgba.assign(static_cast<std::size_t>(im.w) * im.h * 4u, 0);
    static const int pal[6][3] = {{240,244,248},{32,41,54},{64,132,220},{56,160,104},{208,96,80},{222,180,64}};
    for (int gy = 0; gy < 8; ++gy) {
        for (int gx = 0; gx < 8; ++gx) {
            const int ci = (gx * 3 + gy * 5) % 6;
            const int alpha = ((gx + gy) % 7 == 0) ? 128 : 255;
            for (int dy = 2; dy < 30; ++dy) {
                for (int dx = 2; dx < 30; ++dx) {
                    int r = pal[ci][0], g = pal[ci][1], b = pal[ci][2];
                    if (dx >= 11 && dx < 21 && dy >= 11 && dy < 21) {
                        r = pal[(ci + 2) % 6][0]; g = pal[(ci + 2) % 6][1]; b = pal[(ci + 2) % 6][2];
                    }
                    synth_put(im, static_cast<std::uint32_t>(gx * 32 + dx),
                              static_cast<std::uint32_t>(gy * 32 + dy), r, g, b, alpha);
                }
            }
        }
    }
    return im;
}

inline SyntheticImage make_icon_aa() {
    SyntheticImage im; im.id = "syn/icon_aa_128"; im.w = 128; im.h = 128;
    im.rgba.assign(static_cast<std::size_t>(im.w) * im.h * 4u, 0);
    for (std::uint32_t y = 0; y < im.h; ++y) {
        for (std::uint32_t x = 0; x < im.w; ++x) {
            const double dx = static_cast<double>(x) + 0.5 - 64.0;
            const double dy = static_cast<double>(y) + 0.5 - 64.0;
            const double d = std::sqrt(dx * dx + dy * dy);
            if (d < 46.0) {
                int a = 255;
                if (d > 44.0) a = static_cast<int>((46.0 - d) * 127.5 + 0.5);
                int r = 40, g = 120, b = 220;
                if (std::abs(dx) <= 7.0 && std::abs(dy) <= 16.0) { r = 245; g = 245; b = 245; }
                synth_put(im, x, y, r, g, b, a);
            }
        }
    }
    return im;
}

inline SyntheticImage make_text_strip() {
    SyntheticImage im; im.id = "syn/text_strip_512"; im.w = 512; im.h = 96;
    im.rgba.assign(static_cast<std::size_t>(im.w) * im.h * 4u, 0);
    for (int row = 0; row < 3; ++row) {
        const std::uint32_t y0 = static_cast<std::uint32_t>(8 + row * 28);
        for (std::uint32_t cell = 0; cell < 32; ++cell) {
            const std::uint32_t x0 = 8 + cell * 16;
            const std::uint32_t hh = synth_hash(cell, static_cast<std::uint32_t>(row), 0x51ed270bU);
            for (int stroke = 0; stroke < 2; ++stroke) {
                const std::uint32_t sx = x0 + 2 + stroke * 7 + (hh >> (stroke * 3)) % 2;
                const std::uint32_t sy = y0 + (hh >> (6 + stroke * 4)) % 5;
                const std::uint32_t sh = 12 + (hh >> (12 + stroke * 2)) % 6;
                for (std::uint32_t yy = sy; yy < sy + sh && yy < im.h; ++yy)
                    for (std::uint32_t xx = sx; xx < sx + 2 && xx < im.w; ++xx)
                        synth_put(im, xx, yy, 245, 245, 245, 255);
            }
            if ((hh & 3u) == 0u) {
                for (std::uint32_t xx = x0 + 1; xx < x0 + 13 && xx < im.w; ++xx)
                    synth_put(im, xx, y0 + 2 + (hh >> 18) % 16, 200, 200, 205, 215);
            }
        }
    }
    return im;
}

inline SyntheticImage make_alpha_ramp() {
    SyntheticImage im; im.id = "syn/alpha_ramp_256"; im.w = 256; im.h = 256;
    im.rgba.assign(static_cast<std::size_t>(im.w) * im.h * 4u, 0);
    for (std::uint32_t y = 0; y < im.h; ++y) {
        for (std::uint32_t x = 0; x < im.w; ++x) {
            const int r = static_cast<int>((x * 255u + 127u) / 255u);
            const int g = static_cast<int>((y * 255u + 127u) / 255u);
            const int b = static_cast<int>(((x + y) * 255u + 254u) / 510u);
            const int a = 24 + static_cast<int>((x * 200u + 127u) / 255u);
            synth_put(im, x, y, r, g, b, a);
        }
    }
    return im;
}

inline std::vector<SyntheticImage> synthetic_images() {
    std::vector<SyntheticImage> out;
    out.push_back(make_sprite());
    out.push_back(make_icon_aa());
    out.push_back(make_text_strip());
    out.push_back(make_alpha_ramp());
    return out;
}

} // namespace rgb_route
#endif
