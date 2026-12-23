#include "qoypp_bench_image.hpp"

#include "bench_stats.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <limits>
#include <sstream>

namespace qoypp_bench {

namespace {

int clamp8(int v) noexcept {
    if (v < 0) return 0;
    if (v > 255) return 255;
    return v;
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

void ui_sample(std::uint32_t x, std::uint32_t y, std::uint32_t w, std::uint32_t h,
               int& oy, int& ou, int& ov) noexcept {
    const std::uint32_t top = std::max<std::uint32_t>(1u, h / 16u);
    const std::uint32_t side = std::max<std::uint32_t>(1u, w / 5u);
    int Y = 104;
    int U = 128;
    int V = 128;
    if (y < top) {
        Y = 236;
        U = 128;
        V = 128;
    } else if (x < side) {
        Y = 44;
        U = 122;
        V = 140;
    } else {
        const std::uint32_t rel_y = y - top;
        const std::uint32_t sep = std::max<std::uint32_t>(1u, h / 10u);
        const std::uint32_t band = rel_y / sep;
        const std::uint32_t off = rel_y % sep;
        const std::uint32_t line = std::max<std::uint32_t>(1u, sep / 8u);
        if (off < line) {
            Y = 26;
            U = 128;
            V = 128;
        } else if (off >= sep / 3u && off < (2u * sep) / 3u) {
            const std::uint32_t rel_x = x - side;
            const std::uint32_t seg = rel_x % 96u;
            if (x >= side + 8u && x + 8u < w && seg < 56u) {
                if ((band & 1u) == 0u) {
                    Y = 214;
                    U = 118;
                    V = 132;
                } else {
                    Y = 184;
                    U = 124;
                    V = 126;
                }
            } else {
                Y = 104;
                U = 128;
                V = 128;
            }
        } else if (band == 2u && off >= (2u * sep) / 3u) {
            if (x >= side + side / 2u && x < w - side / 2u) {
                Y = 156;
                U = 112;
                V = 140;
            }
        }
    }
    oy = Y;
    ou = U;
    ov = V;
}

void photo_sample(std::uint32_t x, std::uint32_t y, std::uint32_t w, std::uint32_t h,
                  std::uint32_t bx, std::uint32_t by, int& oy, int& ou, int& ov) noexcept {
    (void)w;
    (void)h;
    const double fx = static_cast<double>(x);
    const double fy = static_cast<double>(y);
    const double w1 = std::sin(fx * 0.013 + fy * 0.009);
    const double w2 = std::sin(fx * 0.037 - fy * 0.021 + 1.3);
    const double w3 = std::cos(fx * 0.007 - fy * 0.011 + 0.6);
    double yv = 128.0 + 42.0 * w1 + 20.0 * w2 + 8.0 * w3;
    const std::uint32_t n = hash2(x, y, 0x9e3779b1U);
    yv += static_cast<double>(n & 7u) - 3.0;
    const double cbx = static_cast<double>(bx);
    const double cby = static_cast<double>(by);
    double uv = 128.0 + 22.0 * std::sin(cbx * 0.021 + cby * 0.013) +
                8.0 * std::cos(cbx * 0.057 - cby * 0.031);
    double vv = 128.0 + 24.0 * std::cos(cbx * 0.017 - cby * 0.019 + 0.8) +
                8.0 * std::sin(cbx * 0.043 + cby * 0.029);
    uv += static_cast<double>((n >> 8) & 3u) - 1.5;
    vv += static_cast<double>((n >> 10) & 3u) - 1.5;
    oy = clamp8(static_cast<int>(std::lround(yv)));
    ou = clamp8(static_cast<int>(std::lround(uv)));
    ov = clamp8(static_cast<int>(std::lround(vv)));
}

void fill_noise(planar_image& im) {
    qoipp_bench::splitmix64 rng(0x9e3779b97f4a7c15ULL);
    for (std::size_t i = 0; i < im.y.size(); ++i) {
        im.y[i] = static_cast<std::uint8_t>(rng.next() & 0xffU);
    }
    for (std::size_t i = 0; i < im.u.size(); ++i) {
        im.u[i] = static_cast<std::uint8_t>(rng.next() & 0xffU);
        im.v[i] = static_cast<std::uint8_t>(rng.next() & 0xffU);
    }
    std::fill(im.a.begin(), im.a.end(), static_cast<std::uint8_t>(255));
}

void fill_gradient(planar_image& im) {
    const std::uint32_t w = im.width;
    const std::uint32_t h = im.height;
    for (std::uint32_t y = 0; y < h; ++y) {
        const std::uint32_t vy = (h > 1u) ? static_cast<std::uint32_t>(
            (static_cast<std::uint64_t>(y) * 255u) / (h - 1u)) : 0u;
        for (std::uint32_t x = 0; x < w; ++x) {
            const std::uint32_t vx = (w > 1u) ? static_cast<std::uint32_t>(
                (static_cast<std::uint64_t>(x) * 255u) / (w - 1u)) : 0u;
            im.y[static_cast<std::size_t>(y) * w + x] =
                static_cast<std::uint8_t>((vx + vy + 1u) / 2u);
        }
    }
    std::fill(im.u.begin(), im.u.end(), static_cast<std::uint8_t>(128));
    std::fill(im.v.begin(), im.v.end(), static_cast<std::uint8_t>(128));
    std::fill(im.a.begin(), im.a.end(), static_cast<std::uint8_t>(255));
}

void fill_ui(planar_image& im) {
    const std::uint32_t w = im.width;
    const std::uint32_t h = im.height;
    for (std::uint32_t y = 0; y < h; ++y) {
        for (std::uint32_t x = 0; x < w; ++x) {
            int py = 0, pu = 0, pv = 0;
            ui_sample(x, y, w, h, py, pu, pv);
            im.y[static_cast<std::size_t>(y) * w + x] = static_cast<std::uint8_t>(py);
        }
    }
    for (std::uint32_t by = 0; by < im.ch; ++by) {
        for (std::uint32_t bx = 0; bx < im.cw; ++bx) {
            int py = 0, pu = 0, pv = 0;
            const std::uint32_t x = std::min(2u * bx, w - 1u);
            const std::uint32_t y = std::min(2u * by, h - 1u);
            ui_sample(x, y, w, h, py, pu, pv);
            const std::size_t ci = static_cast<std::size_t>(by) * im.cw + bx;
            im.u[ci] = static_cast<std::uint8_t>(pu);
            im.v[ci] = static_cast<std::uint8_t>(pv);
        }
    }
    std::fill(im.a.begin(), im.a.end(), static_cast<std::uint8_t>(255));
}

void fill_photo(planar_image& im) {
    const std::uint32_t w = im.width;
    const std::uint32_t h = im.height;
    for (std::uint32_t y = 0; y < h; ++y) {
        for (std::uint32_t x = 0; x < w; ++x) {
            int py = 0, pu = 0, pv = 0;
            photo_sample(x, y, w, h, x / 2u, y / 2u, py, pu, pv);
            const std::size_t idx = static_cast<std::size_t>(y) * w + x;
            im.y[idx] = static_cast<std::uint8_t>(py);
        }
    }
    for (std::uint32_t by = 0; by < im.ch; ++by) {
        for (std::uint32_t bx = 0; bx < im.cw; ++bx) {
            const std::uint32_t x = std::min(2u * bx, w - 1u);
            const std::uint32_t y = std::min(2u * by, h - 1u);
            int py = 0, pu = 0, pv = 0;
            photo_sample(x, y, w, h, bx, by, py, pu, pv);
            const std::size_t ci = static_cast<std::size_t>(by) * im.cw + bx;
            im.u[ci] = static_cast<std::uint8_t>(pu);
            im.v[ci] = static_cast<std::uint8_t>(pv);
        }
    }
    std::fill(im.a.begin(), im.a.end(), static_cast<std::uint8_t>(255));
}

void fill_alpha(planar_image& im) {
    fill_photo(im);
    const std::uint32_t w = im.width;
    const std::uint32_t h = im.height;
    for (std::uint32_t y = 0; y < h; ++y) {
        for (std::uint32_t x = 0; x < w; ++x) {
            const double fx = static_cast<double>(x);
            const double fy = static_cast<double>(y);
            int a = 128 + static_cast<int>(std::lround(85.0 * std::sin(fx * 0.015 + fy * 0.010) +
                                                       25.0 * std::cos(fx * 0.031 - fy * 0.020)));
            if ((((x / 64u) ^ (y / 64u)) & 1u) != 0u) {
                a += 40;
            } else {
                a -= 40;
            }
            if (x < w / 4u) {
                a = 255 - static_cast<int>((y * 40u) / std::max<std::uint32_t>(1u, h));
            }
            if (y < h / 16u) {
                a = 255;
            }
            im.a[static_cast<std::size_t>(y) * w + x] = static_cast<std::uint8_t>(clamp8(a));
        }
    }
    im.alpha_varying = true;
}

} // namespace

const char* layout_id(layout_kind layout) noexcept {
    switch (layout) {
    case layout_kind::yuv420p: return "yuv420p";
    case layout_kind::yuva420p: return "yuva420p";
    case layout_kind::nv12: return "nv12";
    }
    return "unknown";
}

const char* layout_label(layout_kind layout) noexcept {
    switch (layout) {
    case layout_kind::yuv420p: return "yuv420p planar 3-plane";
    case layout_kind::yuva420p: return "yuva420p planar 4-plane";
    case layout_kind::nv12: return "nv12 semi-planar";
    }
    return "unknown";
}

std::vector<layout_kind> layout_list() {
    return {layout_kind::yuv420p, layout_kind::yuva420p, layout_kind::nv12};
}

std::vector<image_spec> image_specs() {
    return {
        {"noise", "uniform random Y/U/V noise, opaque alpha", content_kind::noise, false, false},
        {"gradient", "smooth Y ramp with fixed neutral chroma", content_kind::gradient, false, false},
        {"ui", "flat panels, long runs and text-like bars", content_kind::ui, false, false},
        {"photo", "smooth camera-like scene with fine detail", content_kind::photo, false, false},
        {"alpha", "photo-like colour with varying and flat alpha regions", content_kind::alpha, false, true},
        {"odd_gradient", "odd width and height gradient", content_kind::gradient, true, false},
        {"odd_ui", "odd width and height UI with runs", content_kind::ui, true, false},
        {"frame_file", "external raw NV12 frame diagnostic (--frame-file)", content_kind::external_nv12, false, false}
    };
}

std::uint32_t odd_dimension(std::uint32_t size) noexcept {
    return ((size & 1u) != 0u) ? size : (size > 1u ? size - 1u : 1u);
}

planar_image generate_planar(const image_spec& spec, std::uint32_t width, std::uint32_t height) {
    planar_image im;
    im.width = width;
    im.height = height;
    im.cw = (width + 1u) / 2u;
    im.ch = (height + 1u) / 2u;
    const std::size_t n = static_cast<std::size_t>(width) * height;
    const std::size_t cn = static_cast<std::size_t>(im.cw) * im.ch;
    im.y.assign(n, 0u);
    im.u.assign(cn, 0u);
    im.v.assign(cn, 0u);
    im.a.assign(n, 255u);
    im.alpha_varying = spec.alpha_varying;
    switch (spec.content) {
    case content_kind::noise: fill_noise(im); break;
    case content_kind::gradient: fill_gradient(im); break;
    case content_kind::ui: fill_ui(im); break;
    case content_kind::photo: fill_photo(im); break;
    case content_kind::alpha: fill_alpha(im); break;
    case content_kind::external_nv12: break;
    }
    return im;
}

bool load_nv12_frame(const std::string& path, std::uint32_t width, std::uint32_t height,
                     planar_image& out, std::string& error) {
    if (width == 0 || height == 0) {
        error = "frame dimensions must be non-zero";
        return false;
    }
    const std::uint32_t cw = (width + 1u) / 2u;
    const std::uint32_t ch = (height + 1u) / 2u;
    const std::uint64_t y_size = static_cast<std::uint64_t>(width) * height;
    const std::uint64_t uv_size = static_cast<std::uint64_t>(cw) * ch * 2u;
    const std::uint64_t need = y_size + uv_size;
    if (need > static_cast<std::uint64_t>(std::numeric_limits<std::size_t>::max())) {
        error = "frame is too large";
        return false;
    }
    std::ifstream in(path.c_str(), std::ios::binary | std::ios::ate);
    if (!in) {
        error = "cannot open frame file: " + path;
        return false;
    }
    const std::streamoff size = in.tellg();
    if (size < 0 || static_cast<std::uint64_t>(size) != need) {
        std::ostringstream msg;
        msg << "frame file size " << static_cast<long long>(size) << " does not match " << need
            << " bytes for " << width << "x" << height << " NV12";
        error = msg.str();
        return false;
    }
    in.seekg(0, std::ios::beg);
    std::vector<std::uint8_t> raw(static_cast<std::size_t>(need));
    if (!in.read(reinterpret_cast<char*>(raw.data()), static_cast<std::streamsize>(need))) {
        error = "failed reading frame file: " + path;
        return false;
    }
    planar_image im;
    im.width = width;
    im.height = height;
    im.cw = cw;
    im.ch = ch;
    im.y.assign(static_cast<std::size_t>(y_size), 0u);
    im.u.assign(static_cast<std::size_t>(cw) * ch, 0u);
    im.v.assign(static_cast<std::size_t>(cw) * ch, 0u);
    im.a.assign(static_cast<std::size_t>(y_size), 255u);
    im.alpha_varying = false;
    std::memcpy(im.y.data(), raw.data(), static_cast<std::size_t>(y_size));
    for (std::size_t i = 0; i < im.u.size(); ++i) {
        im.u[i] = raw[static_cast<std::size_t>(y_size) + 2u * i];
        im.v[i] = raw[static_cast<std::size_t>(y_size) + 2u * i + 1u];
    }
    out = im;
    return true;
}

layout_image make_layout_target(std::uint32_t width, std::uint32_t height, layout_kind layout) {
    layout_image img;
    img.layout = layout;
    img.width = width;
    img.height = height;
    img.cw = (width + 1u) / 2u;
    img.ch = (height + 1u) / 2u;
    const std::size_t n = static_cast<std::size_t>(width) * height;
    const std::size_t cn = static_cast<std::size_t>(img.cw) * img.ch;
    img.y.assign(n, 0u);
    if (layout == layout_kind::nv12) {
        img.uv.assign(cn * 2u, 0u);
    } else {
        img.u.assign(cn, 0u);
        img.v.assign(cn, 0u);
        if (layout == layout_kind::yuva420p) img.a.assign(n, 0u);
    }
    return img;
}

layout_image make_layout_image(const planar_image& im, layout_kind layout) {
    layout_image img;
    img.layout = layout;
    img.width = im.width;
    img.height = im.height;
    img.cw = im.cw;
    img.ch = im.ch;
    img.y = im.y;
    const std::size_t cn = static_cast<std::size_t>(im.cw) * im.ch;
    if (layout == layout_kind::nv12) {
        img.uv.resize(cn * 2u);
        for (std::size_t i = 0; i < cn; ++i) {
            img.uv[2u * i] = im.u[i];
            img.uv[2u * i + 1u] = im.v[i];
        }
    } else {
        img.u = im.u;
        img.v = im.v;
        if (layout == layout_kind::yuva420p) img.a = im.a;
    }
    return img;
}

bool layout_image_equal(const layout_image& a, const layout_image& b) noexcept {
    if (a.layout != b.layout || a.width != b.width || a.height != b.height) return false;
    if (a.y != b.y) return false;
    if (a.layout == layout_kind::nv12) return a.uv == b.uv;
    if (a.u != b.u || a.v != b.v) return false;
    if (a.layout == layout_kind::yuva420p) return a.a == b.a;
    return true;
}

std::vector<std::uint8_t> make_reference_blocks(const planar_image& im, bool alpha) {
    const std::size_t cw = im.cw;
    const std::size_t ch = im.ch;
    const std::size_t per = alpha ? 10u : 6u;
    std::vector<std::uint8_t> out(cw * ch * per + (alpha ? 0u : 4u), 0u);
    const std::uint32_t w = im.width;
    const std::uint32_t h = im.height;
    for (std::uint32_t by = 0; by < im.ch; ++by) {
        for (std::uint32_t bx = 0; bx < im.cw; ++bx) {
            const std::uint32_t x0 = 2u * bx;
            const std::uint32_t x1 = std::min(x0 + 1u, w - 1u);
            const std::uint32_t yt = 2u * by;
            const std::uint32_t yb = std::min(yt + 1u, h - 1u);
            std::uint8_t* p = &out[(static_cast<std::size_t>(by) * im.cw + bx) * per];
            const std::size_t i0 = static_cast<std::size_t>(yt) * w + x0;
            const std::size_t i1 = static_cast<std::size_t>(yb) * w + x0;
            const std::size_t i2 = static_cast<std::size_t>(yt) * w + x1;
            const std::size_t i3 = static_cast<std::size_t>(yb) * w + x1;
            p[0] = im.y[i0];
            p[1] = im.y[i1];
            p[2] = im.y[i2];
            p[3] = im.y[i3];
            const std::size_t ci = static_cast<std::size_t>(by) * im.cw + bx;
            p[4] = im.u[ci];
            p[5] = im.v[ci];
            if (alpha) {
                p[6] = im.a[i0];
                p[7] = im.a[i1];
                p[8] = im.a[i2];
                p[9] = im.a[i3];
            }
        }
    }
    return out;
}

void layout_to_blocks(const layout_image& img, std::uint8_t* blocks) noexcept {
    const bool alpha = img.layout == layout_kind::yuva420p;
    const std::size_t per = alpha ? 10u : 6u;
    const std::uint32_t w = img.width;
    const std::uint32_t h = img.height;
    for (std::uint32_t by = 0; by < img.ch; ++by) {
        for (std::uint32_t bx = 0; bx < img.cw; ++bx) {
            const std::uint32_t x0 = 2u * bx;
            const std::uint32_t x1 = std::min(x0 + 1u, w - 1u);
            const std::uint32_t yt = 2u * by;
            const std::uint32_t yb = std::min(yt + 1u, h - 1u);
            const std::size_t ci = static_cast<std::size_t>(by) * img.cw + bx;
            std::uint8_t* p = blocks + ci * per;
            const std::size_t i0 = static_cast<std::size_t>(yt) * w + x0;
            const std::size_t i1 = static_cast<std::size_t>(yb) * w + x0;
            const std::size_t i2 = static_cast<std::size_t>(yt) * w + x1;
            const std::size_t i3 = static_cast<std::size_t>(yb) * w + x1;
            p[0] = img.y[i0];
            p[1] = img.y[i1];
            p[2] = img.y[i2];
            p[3] = img.y[i3];
            if (img.layout == layout_kind::nv12) {
                p[4] = img.uv[2u * ci];
                p[5] = img.uv[2u * ci + 1u];
            } else {
                p[4] = img.u[ci];
                p[5] = img.v[ci];
            }
            if (alpha) {
                p[6] = img.a[i0];
                p[7] = img.a[i1];
                p[8] = img.a[i2];
                p[9] = img.a[i3];
            }
        }
    }
}

void blocks_to_layout(const std::uint8_t* blocks, std::uint32_t width, std::uint32_t height,
                      layout_kind layout, layout_image& out) {
    const bool alpha = layout == layout_kind::yuva420p;
    const std::size_t per = alpha ? 10u : 6u;
    const std::uint32_t cw = (width + 1u) / 2u;
    const std::uint32_t ch = (height + 1u) / 2u;
    out.layout = layout;
    out.width = width;
    out.height = height;
    out.cw = cw;
    out.ch = ch;
    const std::size_t n = static_cast<std::size_t>(width) * height;
    const std::size_t cn = static_cast<std::size_t>(cw) * ch;
    if (out.y.size() != n) out.y.assign(n, 0u);
    if (layout == layout_kind::nv12) {
        if (out.uv.size() != cn * 2u) out.uv.assign(cn * 2u, 0u);
        if (!out.u.empty()) out.u.clear();
        if (!out.v.empty()) out.v.clear();
        if (!out.a.empty()) out.a.clear();
    } else {
        if (out.u.size() != cn) out.u.assign(cn, 0u);
        if (out.v.size() != cn) out.v.assign(cn, 0u);
        if (!out.uv.empty()) out.uv.clear();
        if (alpha) {
            if (out.a.size() != n) out.a.assign(n, 0u);
        } else if (!out.a.empty()) {
            out.a.clear();
        }
    }
    for (std::uint32_t by = 0; by < ch; ++by) {
        for (std::uint32_t bx = 0; bx < cw; ++bx) {
            const std::size_t ci = static_cast<std::size_t>(by) * cw + bx;
            const std::uint8_t* p = blocks + ci * per;
            const std::uint32_t x0 = 2u * bx;
            const std::uint32_t x1 = x0 + 1u;
            const std::uint32_t yt = 2u * by;
            const std::uint32_t yb = yt + 1u;
            if (x0 < width) {
                if (yt < height) out.y[static_cast<std::size_t>(yt) * width + x0] = p[0];
                if (yb < height) out.y[static_cast<std::size_t>(yb) * width + x0] = p[1];
            }
            if (x1 < width) {
                if (yt < height) out.y[static_cast<std::size_t>(yt) * width + x1] = p[2];
                if (yb < height) out.y[static_cast<std::size_t>(yb) * width + x1] = p[3];
            }
            if (layout == layout_kind::nv12) {
                out.uv[2u * ci] = p[4];
                out.uv[2u * ci + 1u] = p[5];
            } else {
                out.u[ci] = p[4];
                out.v[ci] = p[5];
            }
            if (alpha) {
                if (x0 < width) {
                    if (yt < height) out.a[static_cast<std::size_t>(yt) * width + x0] = p[6];
                    if (yb < height) out.a[static_cast<std::size_t>(yb) * width + x0] = p[7];
                }
                if (x1 < width) {
                    if (yt < height) out.a[static_cast<std::size_t>(yt) * width + x1] = p[8];
                    if (yb < height) out.a[static_cast<std::size_t>(yb) * width + x1] = p[9];
                }
            }
        }
    }
}

} // namespace qoypp_bench
