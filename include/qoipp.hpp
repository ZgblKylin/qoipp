#ifndef QOIPP_HPP
#define QOIPP_HPP

#include <cstddef>
#include <cstdint>

namespace qoipp {

enum colorspace : std::uint8_t {
    srgb = 0,
    linear = 1
};

struct desc {
    std::uint32_t width;
    std::uint32_t height;
    std::uint8_t channels;
    std::uint8_t colorspace;
};

enum class error : std::uint8_t {
    ok = 0,
    invalid_argument,
    invalid_state,
    invalid_header,
    truncated,
    invalid_data,
    buffer_too_small,
    wrong_size,
    sink_error,
    caller_exception,
    size_overflow
};

struct result {
    error ec;
    std::uint64_t size;
};

template <class OutIt>
struct range_result {
    error ec;
    std::uint64_t size;
    OutIt out;
};

struct bytes_view {
    const std::uint8_t* data;
    std::size_t size;
};

struct byte_buffer {
    std::uint8_t* data;
    std::size_t size;
};

namespace detail {
struct buffer_sink_access;
} // namespace detail

class buffer_sink {
public:
    explicit buffer_sink(byte_buffer target) noexcept;

    bool write(const std::uint8_t* data, std::size_t size) noexcept;

private:
    friend struct detail::buffer_sink_access;
    std::uint8_t* data_;
    std::size_t size_;
    std::size_t pos_;
};

result encode_bound(const desc& image) noexcept;
result decode_size(bytes_view encoded, unsigned channels = 0) noexcept;
error peek_header(bytes_view encoded, desc& image) noexcept;

result encode(const desc& image, bytes_view pixels, byte_buffer out) noexcept;
result decode(bytes_view encoded, desc& image, byte_buffer out,
              unsigned channels = 0) noexcept;

template <class InIt, class OutIt>
range_result<OutIt> encode_range(const desc& image, InIt first, InIt last, OutIt out);

template <class InIt, class OutIt>
range_result<OutIt> decode_range(InIt first, InIt last, OutIt out,
                                unsigned channels = 0, desc* image = nullptr);

template <class Sink>
class encoder;

template <class Sink>
class decoder;

template <class Sink>
encoder<Sink> encode_begin(const desc& image, Sink sink);

template <class Sink>
decoder<Sink> decode_begin(Sink pixel_sink, unsigned channels = 0);

} // namespace qoipp

#include "qoipp-inl.hpp"

#endif // QOIPP_HPP
