#ifndef QOIPP_TEST_DATA_HPP
#define QOIPP_TEST_DATA_HPP

#include "test_framework.hpp"
#include "qoipp.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace qoipp_test {

struct rng {
    std::uint64_t state;
    explicit rng(std::uint64_t seed);
    std::uint64_t next();
    std::uint32_t below(std::uint32_t bound);
    std::uint8_t byte();
};

enum class pattern {
    solid,
    long_run,
    gradient,
    noise,
    palette,
    alpha_ramp,
    boundary,
    index_collision,
    checker,
    initial
};

struct image {
    std::uint32_t width;
    std::uint32_t height;
    std::uint8_t channels;
    std::uint8_t colorspace;
    std::vector<std::uint8_t> pixels;
    std::string name;
};

qoipp::desc make_desc(std::uint32_t width, std::uint32_t height, std::uint8_t channels, std::uint8_t colorspace);
qoipp::desc to_desc(const image& img);
qoipp::bytes_view view(const std::vector<std::uint8_t>& bytes);
qoipp::byte_buffer mutable_buffer(std::vector<std::uint8_t>& bytes);
const char* error_name(qoipp::error ec);
const char* pattern_name(pattern p);

image make_image(std::uint32_t width, std::uint32_t height, std::uint8_t channels,
                 std::uint8_t colorspace, pattern pat, std::uint64_t seed,
                 const std::string& name = std::string());
std::vector<image> differential_images();

void append_u32_be(std::vector<std::uint8_t>& out, std::uint32_t value);
std::vector<std::uint8_t> make_header(std::uint32_t width, std::uint32_t height,
                                      std::uint8_t channels, std::uint8_t colorspace);
void append_end_marker(std::vector<std::uint8_t>& out);
std::vector<std::uint8_t> make_stream(std::uint32_t width, std::uint32_t height,
                                      std::uint8_t channels, std::uint8_t colorspace,
                                      const std::vector<std::uint8_t>& chunks,
                                      bool include_marker = true);

std::string hex(const std::uint8_t* data, std::size_t size, std::size_t max_bytes = 32);
std::string hex(const std::vector<std::uint8_t>& bytes, std::size_t max_bytes = 32);
std::string bytes_to_string(const std::vector<std::uint8_t>& bytes, std::size_t max_bytes = 32);
std::string first_difference(const std::vector<std::uint8_t>& expected,
                             const std::vector<std::uint8_t>& actual);

std::vector<std::uint8_t> encode_ok(const image& img);
std::vector<std::uint8_t> decode_ok(const std::vector<std::uint8_t>& encoded,
                                    unsigned channels,
                                    qoipp::desc* out_desc = nullptr);

struct sink_state {
    std::vector<std::uint8_t> bytes;
    std::size_t calls;
    std::size_t zero_length_calls;
    std::size_t fail_on_call;
    std::size_t fail_over_bytes;

    sink_state()
        : bytes(), calls(0), zero_length_calls(0),
          fail_on_call(static_cast<std::size_t>(-1)),
          fail_over_bytes(static_cast<std::size_t>(-1)) {}

    void clear() {
        bytes.clear();
        calls = 0;
        zero_length_calls = 0;
        fail_on_call = static_cast<std::size_t>(-1);
        fail_over_bytes = static_cast<std::size_t>(-1);
    }
};

struct capture_sink {
    sink_state* state;
    explicit capture_sink(sink_state* s = nullptr) : state(s) {}
    bool write(const std::uint8_t* data, std::size_t size) noexcept;
};

struct move_only_sink {
    sink_state* state;
    move_only_sink() : state(nullptr) {}
    explicit move_only_sink(sink_state* s) : state(s) {}
    move_only_sink(const move_only_sink&) = delete;
    move_only_sink& operator=(const move_only_sink&) = delete;
    move_only_sink(move_only_sink&& other) noexcept : state(other.state) { other.state = nullptr; }
    move_only_sink& operator=(move_only_sink&& other) noexcept {
        state = other.state;
        other.state = nullptr;
        return *this;
    }
    bool write(const std::uint8_t* data, std::size_t size) noexcept;
};

} // namespace qoipp_test

#define QOIPP_CHECK_EC(actual, expected) \
    do { \
        qoipp::error qoipp_ec_actual_ = (actual); \
        qoipp::error qoipp_ec_expected_ = (expected); \
        if (!(qoipp_ec_actual_ == qoipp_ec_expected_)) { \
            ::qoipp_test::fail(__FILE__, __LINE__, \
                std::string("error mismatch: got ") + ::qoipp_test::error_name(qoipp_ec_actual_) + \
                ", expected " + ::qoipp_test::error_name(qoipp_ec_expected_)); \
        } \
    } while (0)

#endif
