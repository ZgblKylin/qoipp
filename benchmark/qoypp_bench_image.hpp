#ifndef QOYPP_BENCH_IMAGE_HPP
#define QOYPP_BENCH_IMAGE_HPP

#include <cstdint>
#include <string>
#include <vector>

namespace qoypp_bench {

enum class layout_kind : std::uint8_t {
    yuv420p = 0,
    yuva420p = 1,
    nv12 = 2
};

const char* layout_id(layout_kind layout) noexcept;
const char* layout_label(layout_kind layout) noexcept;
std::vector<layout_kind> layout_list();

enum class content_kind {
    noise,
    gradient,
    ui,
    photo,
    alpha,
    external_nv12
};

struct image_spec {
    std::string id;
    std::string description;
    content_kind content;
    bool odd;
    bool alpha_varying;
};

std::vector<image_spec> image_specs();
std::uint32_t odd_dimension(std::uint32_t size) noexcept;

struct planar_image {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::uint32_t cw = 0;
    std::uint32_t ch = 0;
    std::vector<std::uint8_t> y;
    std::vector<std::uint8_t> u;
    std::vector<std::uint8_t> v;
    std::vector<std::uint8_t> a;
    bool alpha_varying = false;
};

struct layout_image {
    layout_kind layout = layout_kind::yuv420p;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::uint32_t cw = 0;
    std::uint32_t ch = 0;
    std::vector<std::uint8_t> y;
    std::vector<std::uint8_t> u;
    std::vector<std::uint8_t> v;
    std::vector<std::uint8_t> a;
    std::vector<std::uint8_t> uv;
};

// Deterministic generation for the repository cases. External frames are loaded
// separately through load_nv12_frame.
planar_image generate_planar(const image_spec& spec, std::uint32_t width, std::uint32_t height);

// Loads a raw NV12 frame (Y plane followed by interleaved UV with chroma dims
// ceil(width/2) x ceil(height/2)) as a diagnostic external input.
bool load_nv12_frame(const std::string& path, std::uint32_t width, std::uint32_t height,
                     planar_image& out, std::string& error);

layout_image make_layout_image(const planar_image& im, layout_kind layout);
layout_image make_layout_target(std::uint32_t width, std::uint32_t height, layout_kind layout);
bool layout_image_equal(const layout_image& a, const layout_image& b) noexcept;

// Builds the upstream QOY pure YCbCr420A block-interleaved buffer (section 4 of
// docs/qoy420-spec.md). Three-channel buffers carry four trailing readable bytes
// so the upstream block copy can overread without leaving the allocation (P1).
std::vector<std::uint8_t> make_reference_blocks(const planar_image& im, bool alpha);

// Layout plane buffers <-> upstream block-interleaved buffer, used by the
// whole_e2e reference to include layout conversion in its timed work.
void layout_to_blocks(const layout_image& img, std::uint8_t* blocks) noexcept;
void blocks_to_layout(const std::uint8_t* blocks, std::uint32_t width, std::uint32_t height,
                      layout_kind layout, layout_image& out);

} // namespace qoypp_bench

#endif
