#define QOI_IMPLEMENTATION
#define QOI_NO_STDIO
#include "qoi.h"

#include "qoi_reference.hpp"

#include <climits>
#include <cstdlib>

namespace qoipp_test {

bool ref_encode(const std::uint8_t* pixels, std::uint32_t width, std::uint32_t height,
                std::uint8_t channels, std::uint8_t colorspace,
                std::vector<std::uint8_t>* encoded) {
    qoi_desc desc;
    desc.width = width;
    desc.height = height;
    desc.channels = channels;
    desc.colorspace = colorspace;
    int out_len = 0;
    void* result = qoi_encode(pixels, &desc, &out_len);
    if (!result) {
        return false;
    }
    encoded->assign(static_cast<const std::uint8_t*>(result),
                    static_cast<const std::uint8_t*>(result) + out_len);
    std::free(result);
    return true;
}

bool ref_decode(const std::uint8_t* encoded, std::size_t size, int channels,
                ref_desc* desc, std::vector<std::uint8_t>* pixels) {
    if (size > static_cast<std::size_t>(INT_MAX)) {
        return false;
    }
    qoi_desc qdesc;
    qdesc.width = 0;
    qdesc.height = 0;
    qdesc.channels = 0;
    qdesc.colorspace = 0;
    void* result = qoi_decode(encoded, static_cast<int>(size), &qdesc, channels);
    if (!result) {
        return false;
    }
    const std::uint8_t* bytes = static_cast<const std::uint8_t*>(result);
    const std::size_t bytes_per_pixel = static_cast<std::size_t>(channels != 0 ? channels : qdesc.channels);
    const std::size_t count = static_cast<std::size_t>(qdesc.width) * static_cast<std::size_t>(qdesc.height) * bytes_per_pixel;
    if (pixels) {
        pixels->assign(bytes, bytes + count);
    }
    if (desc) {
        desc->width = qdesc.width;
        desc->height = qdesc.height;
        desc->channels = qdesc.channels;
        desc->colorspace = qdesc.colorspace;
    }
    std::free(result);
    return true;
}

} // namespace qoipp_test
