#ifndef QOIPP_BENCH_IMAGE_HPP
#define QOIPP_BENCH_IMAGE_HPP

#include <cstdint>
#include <string>
#include <vector>

namespace qoipp_bench {

struct image_spec {
    std::string id;
    std::uint8_t channels;
    std::string description;
};

struct image_case {
    std::string id;
    std::string description;
    std::uint32_t width;
    std::uint32_t height;
    std::uint8_t channels;
    std::uint8_t colorspace;
    std::vector<std::uint8_t> pixels;
};

std::vector<image_spec> image_specs();

image_case generate_image(const image_spec& spec, std::uint32_t dimension);

} // namespace qoipp_bench

#endif
