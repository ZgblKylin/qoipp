#ifndef QOYPP_HPP
#define QOYPP_HPP

#include <cstddef>
#include <cstdint>
#include <tuple>

namespace qoypp {

enum format : std::uint8_t {
    yuv420p = 1,
    yuva420p = 2,
    yuv422p = 3,
    yuva422p = 4,
    yuyv = 5,
    nv12 = 6
};

enum colorspace : std::uint8_t {
    srgb = 0,
    linear = 1
};

struct desc {
    std::uint32_t width;
    std::uint32_t height;
    std::uint8_t format;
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

template <class... OutIts>
struct decode_range_result {
    error ec;
    std::uint64_t size;
    std::tuple<OutIts...> out;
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
result decode_size(bytes_view encoded, unsigned format = 0) noexcept;
error peek_header(bytes_view encoded, desc& image) noexcept;

result encode(const desc& image, bytes_view y, bytes_view u, bytes_view v,
              byte_buffer out) noexcept;
result encode(const desc& image, bytes_view y, bytes_view u, bytes_view v,
              bytes_view a, byte_buffer out) noexcept;
result encode(const desc& image, bytes_view y, bytes_view uv,
              byte_buffer out) noexcept;

result decode(bytes_view encoded, desc& image,
              byte_buffer y, byte_buffer u, byte_buffer v) noexcept;
result decode(bytes_view encoded, desc& image,
              byte_buffer y, byte_buffer u, byte_buffer v, byte_buffer a) noexcept;
result decode(bytes_view encoded, desc& image,
              byte_buffer y, byte_buffer uv) noexcept;

template <class Sink>
class encoder;

class decoder;

template <class Sink>
encoder<Sink> encode_begin(const desc& image, Sink sink);

decoder decode_begin(byte_buffer y, byte_buffer u, byte_buffer v) noexcept;
decoder decode_begin(byte_buffer y, byte_buffer u, byte_buffer v, byte_buffer a) noexcept;
decoder decode_begin(byte_buffer y, byte_buffer uv) noexcept;

template <class YIt, class UIt, class VIt, class OutIt>
range_result<OutIt> encode_range(const desc& image,
    YIt y_first, YIt y_last, UIt u_first, UIt u_last,
    VIt v_first, VIt v_last, OutIt out);

template <class YIt, class UIt, class VIt, class AIt, class OutIt>
range_result<OutIt> encode_range(const desc& image,
    YIt y_first, YIt y_last, UIt u_first, UIt u_last,
    VIt v_first, VIt v_last, AIt a_first, AIt a_last, OutIt out);

template <class YIt, class UVIt, class OutIt>
range_result<OutIt> encode_range(const desc& image,
    YIt y_first, YIt y_last, UVIt uv_first, UVIt uv_last, OutIt out);

template <class InIt, class YOut, class UOut, class VOut>
decode_range_result<YOut, UOut, VOut> decode_range(
    InIt first, InIt last, YOut y, UOut u, VOut v, desc* image);

template <class InIt, class YOut, class UOut, class VOut, class AOut>
decode_range_result<YOut, UOut, VOut, AOut> decode_range(
    InIt first, InIt last, YOut y, UOut u, VOut v, AOut a, desc* image);

template <class InIt, class YOut, class UVOut>
decode_range_result<YOut, UVOut> decode_range(
    InIt first, InIt last, YOut y, UVOut uv, desc* image);

} // namespace qoypp

#include "qoypp-inl.hpp"

#endif // QOYPP_HPP
