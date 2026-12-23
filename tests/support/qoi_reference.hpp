#ifndef QOIPP_TEST_QOI_REFERENCE_HPP
#define QOIPP_TEST_QOI_REFERENCE_HPP

#include <cstddef>
#include <cstdint>
#include <vector>

namespace qoipp_test {

struct ref_desc {
    std::uint32_t width;
    std::uint32_t height;
    std::uint8_t channels;
    std::uint8_t colorspace;
};

// Encodes with the reference qoi_encode. Returns false if qoi_encode rejects the input.
bool ref_encode(const std::uint8_t* pixels, std::uint32_t width, std::uint32_t height,
                std::uint8_t channels, std::uint8_t colorspace,
                std::vector<std::uint8_t>* encoded);

// Decodes with the reference qoi_decode. Returns false if qoi_decode rejects the input.
bool ref_decode(const std::uint8_t* encoded, std::size_t size, int channels,
                ref_desc* desc, std::vector<std::uint8_t>* pixels);

} // namespace qoipp_test

#endif
