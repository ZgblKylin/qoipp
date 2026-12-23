#ifndef QOYPP_TEST_UTIL_HPP
#define QOYPP_TEST_UTIL_HPP

#include "qoypp.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

namespace qoypp_test_util {

struct rng {
    std::uint32_t state;
    explicit rng(std::uint32_t seed) : state(seed ? seed : 0x1234567u) {}
    std::uint32_t next() {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return state;
    }
    std::uint32_t below(std::uint32_t n) { return n == 0 ? 0 : next() % n; }
};

inline std::size_t chroma_width(std::size_t w) { return (w + 1u) / 2u; }
inline std::size_t chroma_height(std::size_t h) { return (h + 1u) / 2u; }

struct image {
    std::uint32_t width;
    std::uint32_t height;
    std::uint8_t format;
    std::uint8_t colorspace;
    std::vector<std::uint8_t> y;
    std::vector<std::uint8_t> u;
    std::vector<std::uint8_t> v;
    std::vector<std::uint8_t> a;
    std::vector<std::uint8_t> uv;

    std::size_t plane_y() const { return static_cast<std::size_t>(width) * height; }
    std::size_t plane_c() const { return chroma_width(width) * chroma_height(height); }
    qoypp::desc desc() const {
        qoypp::desc d;
        d.width = width;
        d.height = height;
        d.format = format;
        d.colorspace = colorspace;
        return d;
    }
};

inline image make_image(std::uint32_t width, std::uint32_t height, std::uint8_t format,
                        int pattern, std::uint32_t seed) {
    image im;
    im.width = width;
    im.height = height;
    im.format = format;
    im.colorspace = static_cast<std::uint8_t>(seed & 1u);
    rng r(seed * 2654435761u + 17u);
    const std::size_t n = static_cast<std::size_t>(width) * height;
    const std::size_t cw = chroma_width(width);
    const std::size_t ch = chroma_height(height);
    const std::size_t cn = cw * ch;
    im.y.resize(n);
    im.u.resize(cn);
    im.v.resize(cn);
    im.a.resize(format == qoypp::yuva420p ? n : 0u);
    if (format == qoypp::nv12) im.uv.resize(cn * 2u);
    const std::uint8_t base = static_cast<std::uint8_t>(r.next());
    for (std::size_t i = 0; i < n; ++i) {
        const std::size_t x = i % width;
        const std::size_t y = i / width;
        if (pattern == 0) {
            im.y[i] = static_cast<std::uint8_t>(r.next());
        } else if (pattern == 1) {
            im.y[i] = static_cast<std::uint8_t>(base + (x / 3u) + (y / 2u));
        } else if (pattern == 2) {
            im.y[i] = ((y / 3u) & 1u) ? static_cast<std::uint8_t>(17u) : static_cast<std::uint8_t>(230u);
        } else {
            im.y[i] = static_cast<std::uint8_t>((x * 7u + y * 13u) ^ base);
        }
    }
    for (std::size_t i = 0; i < cn; ++i) {
        const std::size_t x = i % cw;
        const std::size_t y = i / cw;
        std::uint8_t cb, cr;
        if (pattern == 0) {
            cb = static_cast<std::uint8_t>(r.next());
            cr = static_cast<std::uint8_t>(r.next());
        } else if (pattern == 1) {
            cb = static_cast<std::uint8_t>(base / 2u + x);
            cr = static_cast<std::uint8_t>(base / 3u + y);
        } else if (pattern == 2) {
            cb = 128u; cr = 128u;
        } else {
            cb = static_cast<std::uint8_t>((base + x * 5u) ^ y);
            cr = static_cast<std::uint8_t>((base * 3u + y * 9u) ^ x);
        }
        im.u[i] = cb;
        im.v[i] = cr;
        if (format == qoypp::nv12) {
            im.uv[2u * i] = cb;
            im.uv[2u * i + 1u] = cr;
        }
    }
    if (format == qoypp::yuva420p) {
        const int amode = static_cast<int>(r.below(5u));
        for (std::size_t i = 0; i < n; ++i) {
            if (amode == 0) {
                im.a[i] = 255u;
            } else if (amode == 1) {
                im.a[i] = static_cast<std::uint8_t>(r.next());
            } else if (amode == 2) {
                im.a[i] = static_cast<std::uint8_t>((i / 7u) & 1u ? 0u : 255u);
            } else if (amode == 3) {
                const std::uint8_t v0 = static_cast<std::uint8_t>(100u + (i / 11u) % 40u);
                im.a[i] = static_cast<std::uint8_t>(v0 + ((i & 1u) ? 1u : 0u));
            } else {
                const std::uint8_t v0 = static_cast<std::uint8_t>((im.y[i] + 31u) & 0xFFu);
                im.a[i] = (i % 5u == 0u) ? static_cast<std::uint8_t>(v0 ^ 0x44u) : v0;
            }
        }
    }
    return im;
}

inline std::vector<std::uint8_t> make_qoy_block_buffer(const image& im) {
    const std::size_t cw = chroma_width(im.width);
    const std::size_t ch = chroma_height(im.height);
    const bool alpha = im.format == qoypp::yuva420p;
    const std::size_t per = alpha ? 10u : 6u;
    std::vector<std::uint8_t> out(cw * ch * per);
    for (std::size_t by = 0; by < ch; ++by) {
        for (std::size_t bx = 0; bx < cw; ++bx) {
            const std::size_t x0 = 2u * bx;
            const std::size_t x1 = std::min(x0 + 1u, static_cast<std::size_t>(im.width) - 1u);
            const std::size_t yt = 2u * by;
            const std::size_t yb = std::min(yt + 1u, static_cast<std::size_t>(im.height) - 1u);
            std::uint8_t* p = &out[(by * cw + bx) * per];
            p[0] = im.y[yt * im.width + x0];
            p[1] = im.y[yb * im.width + x0];
            p[2] = im.y[yt * im.width + x1];
            p[3] = im.y[yb * im.width + x1];
            const std::size_t ci = by * cw + bx;
            if (im.format == qoypp::nv12) {
                p[4] = im.uv[2u * ci];
                p[5] = im.uv[2u * ci + 1u];
            } else {
                p[4] = im.u[ci];
                p[5] = im.v[ci];
            }
            if (alpha) {
                p[6] = im.a[yt * im.width + x0];
                p[7] = im.a[yb * im.width + x0];
                p[8] = im.a[yt * im.width + x1];
                p[9] = im.a[yb * im.width + x1];
            }
        }
    }
    return out;
}

inline image extract_qoy_block(const std::vector<std::uint8_t>& block, std::uint32_t width,
                               std::uint32_t height, std::uint8_t out_format,
                               std::uint8_t colorspace) {
    const std::size_t cw = chroma_width(width);
    const std::size_t ch = chroma_height(height);
    const bool alpha = out_format == qoypp::yuva420p;
    const std::size_t per = alpha ? 10u : 6u;
    image im;
    im.width = width;
    im.height = height;
    im.format = out_format;
    im.colorspace = colorspace;
    im.y.assign(static_cast<std::size_t>(width) * height, 0u);
    im.u.assign(cw * ch, 0u);
    im.v.assign(cw * ch, 0u);
    if (out_format == qoypp::yuva420p) im.a.assign(static_cast<std::size_t>(width) * height, 0u);
    if (out_format == qoypp::nv12) im.uv.assign(cw * ch * 2u, 0u);
    for (std::size_t by = 0; by < ch; ++by) {
        for (std::size_t bx = 0; bx < cw; ++bx) {
            const std::uint8_t* p = &block[(by * cw + bx) * per];
            const std::size_t x0 = 2u * bx;
            const std::size_t x1 = x0 + 1u;
            const std::size_t yt = 2u * by;
            const std::size_t yb = yt + 1u;
            if (x0 < width) {
                if (yt < height) im.y[yt * width + x0] = p[0];
                if (yb < height) im.y[yb * width + x0] = p[1];
            }
            if (x1 < width) {
                if (yt < height) im.y[yt * width + x1] = p[2];
                if (yb < height) im.y[yb * width + x1] = p[3];
            }
            const std::size_t ci = by * cw + bx;
            if (out_format == qoypp::nv12) {
                im.uv[2u * ci] = p[4];
                im.uv[2u * ci + 1u] = p[5];
            } else {
                im.u[ci] = p[4];
                im.v[ci] = p[5];
            }
            if (alpha && out_format == qoypp::yuva420p) {
                if (x0 < width) {
                    if (yt < height) im.a[yt * width + x0] = p[6];
                    if (yb < height) im.a[yb * width + x0] = p[7];
                }
                if (x1 < width) {
                    if (yt < height) im.a[yt * width + x1] = p[8];
                    if (yb < height) im.a[yb * width + x1] = p[9];
                }
            }
        }
    }
    return im;
}

inline bool same_image(const image& a, const image& b) {
    if (a.width != b.width || a.height != b.height) return false;
    if (a.y != b.y) return false;
    if (a.format == qoypp::nv12) return a.uv == b.uv;
    if (a.u != b.u || a.v != b.v) return false;
    return a.a == b.a;
}

inline qoypp::result encode_whole(const image& im, std::vector<std::uint8_t>& out) {
    const qoypp::result bound = qoypp::encode_bound(im.desc());
    if (bound.ec != qoypp::error::ok) return bound;
    out.assign(static_cast<std::size_t>(bound.size), 0u);
    qoypp::desc d; d.width = im.width; d.height = im.height; d.format = im.format; d.colorspace = im.colorspace;
    qoypp::result r;
    if (im.format == qoypp::yuv420p) {
        r = qoypp::encode(d, {im.y.data(), im.y.size()}, {im.u.data(), im.u.size()},
                          {im.v.data(), im.v.size()}, {out.data(), out.size()});
    } else if (im.format == qoypp::yuva420p) {
        r = qoypp::encode(d, {im.y.data(), im.y.size()}, {im.u.data(), im.u.size()},
                          {im.v.data(), im.v.size()}, {im.a.data(), im.a.size()},
                          {out.data(), out.size()});
    } else {
        r = qoypp::encode(d, {im.y.data(), im.y.size()}, {im.uv.data(), im.uv.size()},
                          {out.data(), out.size()});
    }
    if (r.ec == qoypp::error::ok) out.resize(static_cast<std::size_t>(r.size));
    return r;
}

} // namespace qoypp_test_util

#endif
