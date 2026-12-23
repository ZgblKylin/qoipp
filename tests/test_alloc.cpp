#include "qoipp.hpp"
#include "test_data.hpp"
#include "test_framework.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <new>
#include <string>
#include <vector>

#if defined(__GNUC__) && !defined(__clang__)
// The replacement global operator delete below frees storage obtained by the replacement
// operator new; GCC's -O2 analysis flags that legitimate pairing in the sensitivity check.
#pragma GCC diagnostic ignored "-Wmismatched-new-delete"
#endif

#if QOIPP_HAVE_WRAP_MALLOC
extern "C" {
void* __real_malloc(std::size_t size);
void* __real_calloc(std::size_t count, std::size_t size);
void* __real_realloc(void* pointer, std::size_t size);
}
#endif

namespace {

std::size_t g_new_calls = 0;
std::size_t g_malloc_calls = 0;
std::size_t g_calloc_calls = 0;
std::size_t g_realloc_calls = 0;
bool g_armed = false;

void reset_counts() {
    g_new_calls = 0;
    g_malloc_calls = 0;
    g_calloc_calls = 0;
    g_realloc_calls = 0;
}

void* raw_alloc(std::size_t size) {
#if QOIPP_HAVE_WRAP_MALLOC
    return __real_malloc(size);
#else
    return std::malloc(size);
#endif
}

void raw_free(void* pointer) {
    std::free(pointer);
}

} // namespace

void* operator new(std::size_t size) {
    if (g_armed) {
        ++g_new_calls;
    }
    void* pointer = raw_alloc(size ? size : 1);
    if (!pointer) {
        throw std::bad_alloc();
    }
    return pointer;
}

void* operator new[](std::size_t size) {
    return ::operator new(size);
}

void* operator new(std::size_t size, const std::nothrow_t&) noexcept {
    if (g_armed) {
        ++g_new_calls;
    }
    return raw_alloc(size ? size : 1);
}

void* operator new[](std::size_t size, const std::nothrow_t&) noexcept {
    if (g_armed) {
        ++g_new_calls;
    }
    return raw_alloc(size ? size : 1);
}

void operator delete(void* pointer) noexcept {
    raw_free(pointer);
}

void operator delete[](void* pointer) noexcept {
    raw_free(pointer);
}

void operator delete(void* pointer, std::size_t) noexcept {
    raw_free(pointer);
}

void operator delete[](void* pointer, std::size_t) noexcept {
    raw_free(pointer);
}

void operator delete(void* pointer, const std::nothrow_t&) noexcept {
    raw_free(pointer);
}

void operator delete[](void* pointer, const std::nothrow_t&) noexcept {
    raw_free(pointer);
}

#if QOIPP_HAVE_WRAP_MALLOC
extern "C" void* __wrap_malloc(std::size_t size) {
    if (g_armed) {
        ++g_malloc_calls;
    }
    return __real_malloc(size);
}

extern "C" void* __wrap_calloc(std::size_t count, std::size_t size) {
    if (g_armed) {
        ++g_calloc_calls;
    }
    return __real_calloc(count, size);
}

extern "C" void* __wrap_realloc(void* pointer, std::size_t size) {
    if (g_armed) {
        ++g_realloc_calls;
    }
    return __real_realloc(pointer, size);
}
#endif

namespace {

template <class F>
void expect_no_alloc(const char* label, F&& fn) {
    reset_counts();
    std::size_t n_new = 0;
    std::size_t n_malloc = 0;
    std::size_t n_calloc = 0;
    std::size_t n_realloc = 0;
    g_armed = true;
    try {
        fn();
    } catch (...) {
        g_armed = false;
        throw;
    }
    g_armed = false;
    n_new = g_new_calls;
    n_malloc = g_malloc_calls;
    n_calloc = g_calloc_calls;
    n_realloc = g_realloc_calls;
    if (n_new + n_malloc + n_calloc + n_realloc != 0) {
        ::qoipp_test::fail(__FILE__, __LINE__,
            std::string("unexpected allocation during ") + label +
                ": operator new=" + std::to_string(n_new) +
                ", malloc=" + std::to_string(n_malloc) +
                ", calloc=" + std::to_string(n_calloc) +
                ", realloc=" + std::to_string(n_realloc));
    }
}

struct fixed_sink_state {
    std::uint8_t* data;
    std::size_t capacity;
    std::size_t position;
    std::size_t calls;

    fixed_sink_state(std::uint8_t* buffer, std::size_t cap)
        : data(buffer), capacity(cap), position(0), calls(0) {}
};

struct fixed_sink {
    fixed_sink_state* state;

    explicit fixed_sink(fixed_sink_state* s) : state(s) {}

    bool write(const std::uint8_t* bytes, std::size_t size) noexcept {
        ++state->calls;
        if (size == 0 || state->position + size > state->capacity) {
            return false;
        }
        std::memcpy(state->data + state->position, bytes, size);
        state->position += size;
        return true;
    }
};

} // namespace

using namespace qoipp_test;

QOIPP_TEST(allocation_interception) {
#if QOIPP_HAVE_WRAP_MALLOC
    std::cout << "INFO: allocation test counts global operator new and wraps malloc/calloc/realloc via GNU ld --wrap\n";
#else
    std::cout << "NOTE: malloc/calloc/realloc interception is disabled in this build; allocation test checks global operator new only\n";
#endif

    const image img = make_image(4, 3, 4, 0, pattern::boundary, 401, "alloc 4x3 rgba");
    const qoipp::desc d = to_desc(img);
    const qoipp::result bound = qoipp::encode_bound(d);
    QOIPP_CHECK_EC(bound.ec, qoipp::error::ok);
    std::vector<std::uint8_t> encoded(static_cast<std::size_t>(bound.size));
    const qoipp::result er = qoipp::encode(d, view(img.pixels), mutable_buffer(encoded));
    QOIPP_CHECK_EC(er.ec, qoipp::error::ok);
    encoded.resize(static_cast<std::size_t>(er.size));
    const std::vector<std::uint8_t> expected_pixels = decode_ok(encoded, 0);
    QOIPP_CHECK(expected_pixels == img.pixels);
    const qoipp::result ds = qoipp::decode_size(view(encoded), 0);
    QOIPP_CHECK_EC(ds.ec, qoipp::error::ok);
    const std::vector<std::uint8_t> decoded = decode_ok(encoded, 4);
    const qoipp::result ds4 = qoipp::decode_size(view(encoded), 4);
    QOIPP_CHECK_EC(ds4.ec, qoipp::error::ok);

    std::vector<std::uint8_t> scratch(2048, 0);
    std::vector<std::uint8_t> stream_buf(2048, 0);
    std::vector<std::uint8_t> stream_pixels(2048, 0);
    std::vector<std::uint8_t> range_enc(static_cast<std::size_t>(bound.size), 0);
    std::vector<std::uint8_t> range_dec(static_cast<std::size_t>(ds.size), 0);
    std::vector<std::uint8_t> vector_pixels = img.pixels;

    const std::vector<std::uint8_t> bad_stream = make_stream(2, 1, 3, 0,
        std::vector<std::uint8_t>{0x7F, 0xC1});

    subtest("interception sanity", [&]() {
        // Prove the counters actually observe allocations before relying on zero values.
        reset_counts();
        g_armed = true;
        void* new_pointer = ::operator new(8);
        g_armed = false;
        QOIPP_CHECK_EQ(g_new_calls, static_cast<std::size_t>(1));
        ::operator delete(new_pointer);
#if QOIPP_HAVE_WRAP_MALLOC
        reset_counts();
        g_armed = true;
        void* volatile malloc_pointer = std::malloc(16);
        g_armed = false;
        QOIPP_CHECK(malloc_pointer != nullptr);
        QOIPP_CHECK_EQ(g_malloc_calls, static_cast<std::size_t>(1));
        std::free(malloc_pointer);
#endif
        reset_counts();
    });

    subtest("header and size functions", [&]() {
        qoipp::result r_bound;
        expect_no_alloc("encode_bound", [&]() { r_bound = qoipp::encode_bound(d); });
        QOIPP_CHECK_EC(r_bound.ec, qoipp::error::ok);
        QOIPP_CHECK_EQ(r_bound.size, bound.size);

        qoipp::result r_size;
        expect_no_alloc("decode_size", [&]() { r_size = qoipp::decode_size(view(encoded), 4); });
        QOIPP_CHECK_EC(r_size.ec, qoipp::error::ok);
        QOIPP_CHECK_EQ(r_size.size, static_cast<std::uint64_t>(decoded.size()));

        qoipp::desc peek = make_desc(0, 0, 0, 0);
        qoipp::error peek_ec = qoipp::error::invalid_state;
        expect_no_alloc("peek_header", [&]() { peek_ec = qoipp::peek_header(view(encoded), peek); });
        QOIPP_CHECK_EC(peek_ec, qoipp::error::ok);
        QOIPP_CHECK_EQ(peek.channels, static_cast<std::uint8_t>(4));
    });

    subtest("whole encode and decode", [&]() {
        qoipp::result r;
        expect_no_alloc("encode", [&]() {
            r = qoipp::encode(d, view(img.pixels), {scratch.data(), scratch.size()});
        });
        QOIPP_CHECK_EC(r.ec, qoipp::error::ok);
        QOIPP_CHECK_EQ(r.size, static_cast<std::uint64_t>(encoded.size()));
        QOIPP_CHECK(std::equal(encoded.begin(), encoded.end(), scratch.begin()));

        // Error paths do not allocate either.
        qoipp::result r_small;
        expect_no_alloc("encode buffer_too_small", [&]() {
            r_small = qoipp::encode(d, view(img.pixels), {scratch.data(), 4});
        });
        QOIPP_CHECK_EC(r_small.ec, qoipp::error::buffer_too_small);
        qoipp::result r_wrong;
        expect_no_alloc("encode wrong_size", [&]() {
            r_wrong = qoipp::encode(d, {img.pixels.data(), img.pixels.size() - 1},
                                    {scratch.data(), scratch.size()});
        });
        QOIPP_CHECK_EC(r_wrong.ec, qoipp::error::wrong_size);

        qoipp::desc desc = make_desc(0, 0, 0, 0);
        qoipp::result dr;
        expect_no_alloc("decode", [&]() {
            dr = qoipp::decode(view(encoded), desc, {scratch.data(), scratch.size()}, 0);
        });
        QOIPP_CHECK_EC(dr.ec, qoipp::error::ok);
        QOIPP_CHECK_EQ(dr.size, static_cast<std::uint64_t>(expected_pixels.size()));
        QOIPP_CHECK(std::equal(expected_pixels.begin(), expected_pixels.end(), scratch.begin()));
        QOIPP_CHECK_EQ(desc.channels, static_cast<std::uint8_t>(4));

        qoipp::result dr4;
        expect_no_alloc("decode forced 4", [&]() {
            dr4 = qoipp::decode(view(encoded), desc, {scratch.data(), scratch.size()}, 4);
        });
        QOIPP_CHECK_EC(dr4.ec, qoipp::error::ok);
        QOIPP_CHECK_EQ(dr4.size, static_cast<std::uint64_t>(decoded.size()));
        QOIPP_CHECK(std::equal(decoded.begin(), decoded.end(), scratch.begin()));

        qoipp::result dr_bad;
        expect_no_alloc("decode truncated", [&]() {
            dr_bad = qoipp::decode({encoded.data(), 10}, desc, {scratch.data(), scratch.size()}, 0);
        });
        QOIPP_CHECK_EC(dr_bad.ec, qoipp::error::truncated);

        qoipp::result dr_run;
        expect_no_alloc("decode run overrun", [&]() {
            dr_run = qoipp::decode(view(bad_stream), desc, {scratch.data(), scratch.size()}, 0);
        });
        QOIPP_CHECK_EC(dr_run.ec, qoipp::error::invalid_data);
    });

    subtest("range encode and decode", [&]() {
        qoipp::range_result<std::uint8_t*> rr;
        expect_no_alloc("encode_range pointer", [&]() {
            rr = qoipp::encode_range(d, img.pixels.data(), img.pixels.data() + img.pixels.size(),
                                     range_enc.data());
        });
        QOIPP_CHECK_EC(rr.ec, qoipp::error::ok);
        QOIPP_CHECK_EQ(rr.size, static_cast<std::uint64_t>(encoded.size()));
        QOIPP_CHECK(std::equal(encoded.begin(), encoded.end(), range_enc.begin()));

        qoipp::range_result<std::uint8_t*> rr_vec;
        expect_no_alloc("encode_range vector input", [&]() {
            rr_vec = qoipp::encode_range(d, vector_pixels.begin(), vector_pixels.end(),
                                         range_enc.data());
        });
        QOIPP_CHECK_EC(rr_vec.ec, qoipp::error::ok);
        QOIPP_CHECK_EQ(rr_vec.size, static_cast<std::uint64_t>(encoded.size()));

        qoipp::desc desc = make_desc(0, 0, 0, 0);
        qoipp::range_result<std::uint8_t*> dr;
        expect_no_alloc("decode_range pointer", [&]() {
            dr = qoipp::decode_range(encoded.data(), encoded.data() + encoded.size(),
                                     range_dec.data(), 0, &desc);
        });
        QOIPP_CHECK_EC(dr.ec, qoipp::error::ok);
        QOIPP_CHECK_EQ(dr.size, static_cast<std::uint64_t>(expected_pixels.size()));
        QOIPP_CHECK(std::equal(expected_pixels.begin(), expected_pixels.end(), range_dec.begin()));

        qoipp::range_result<std::uint8_t*> dr_vec;
        expect_no_alloc("decode_range vector input", [&]() {
            dr_vec = qoipp::decode_range(encoded.begin(), encoded.end(), range_dec.data(), 4, &desc);
        });
        QOIPP_CHECK_EC(dr_vec.ec, qoipp::error::ok);
        QOIPP_CHECK_EQ(dr_vec.size, static_cast<std::uint64_t>(decoded.size()));
        QOIPP_CHECK(std::equal(decoded.begin(), decoded.end(), range_dec.begin()));
    });

    subtest("streaming encode", [&]() {
        qoipp::error begin_ec = qoipp::error::invalid_state;
        qoipp::error append_ec = qoipp::error::invalid_state;
        qoipp::result end_r;
        end_r.ec = qoipp::error::invalid_state;
        end_r.size = 0;
        std::size_t sink_pos = 0;
        expect_no_alloc("streaming encode buffer_sink", [&]() {
            qoipp::buffer_sink bs{{stream_buf.data(), stream_buf.size()}};
            qoipp::encoder<qoipp::buffer_sink> enc = qoipp::encode_begin(d, bs);
            begin_ec = enc.status();
            append_ec = enc.append(img.pixels.data(), img.pixels.size());
            end_r = enc.end();
        });
        QOIPP_CHECK_EC(begin_ec, qoipp::error::ok);
        QOIPP_CHECK_EC(append_ec, qoipp::error::ok);
        QOIPP_CHECK_EC(end_r.ec, qoipp::error::ok);
        QOIPP_CHECK_EQ(end_r.size, static_cast<std::uint64_t>(encoded.size()));
        QOIPP_CHECK(std::equal(encoded.begin(), encoded.end(), stream_buf.begin()));

        fixed_sink_state state1(stream_buf.data(), stream_buf.size());
        expect_no_alloc("streaming encode custom sink split appends", [&]() {
            qoipp::encoder<fixed_sink> enc = qoipp::encode_begin(d, fixed_sink(&state1));
            begin_ec = enc.status();
            append_ec = enc.append(img.pixels.data(), 7);
            if (append_ec == qoipp::error::ok) {
                append_ec = enc.append(img.pixels.data() + 7, img.pixels.size() - 7);
            }
            if (append_ec == qoipp::error::ok) {
                end_r = enc.end();
            }
            sink_pos = state1.position;
        });
        QOIPP_CHECK_EC(begin_ec, qoipp::error::ok);
        QOIPP_CHECK_EC(append_ec, qoipp::error::ok);
        QOIPP_CHECK_EC(end_r.ec, qoipp::error::ok);
        QOIPP_CHECK_EQ(sink_pos, encoded.size());
        QOIPP_CHECK(std::equal(encoded.begin(), encoded.end(), stream_buf.begin()));

        fixed_sink_state state2(stream_buf.data(), stream_buf.size());
        expect_no_alloc("streaming encode iterator append", [&]() {
            qoipp::encoder<fixed_sink> enc = qoipp::encode_begin(d, fixed_sink(&state2));
            begin_ec = enc.status();
            append_ec = enc.append(vector_pixels.begin(), vector_pixels.end());
            if (append_ec == qoipp::error::ok) {
                end_r = enc.end();
            }
            sink_pos = state2.position;
        });
        QOIPP_CHECK_EC(begin_ec, qoipp::error::ok);
        QOIPP_CHECK_EC(append_ec, qoipp::error::ok);
        QOIPP_CHECK_EC(end_r.ec, qoipp::error::ok);
        QOIPP_CHECK_EQ(sink_pos, encoded.size());
        QOIPP_CHECK(std::equal(encoded.begin(), encoded.end(), stream_buf.begin()));
    });

    subtest("streaming decode", [&]() {
        qoipp::error begin_ec = qoipp::error::invalid_state;
        qoipp::error append_ec = qoipp::error::invalid_state;
        qoipp::result end_r;
        end_r.ec = qoipp::error::invalid_state;
        end_r.size = 0;
        std::size_t sink_pos = 0;
        qoipp::desc desc = make_desc(0, 0, 0, 0);
        expect_no_alloc("streaming decode buffer_sink", [&]() {
            qoipp::buffer_sink bs{{stream_pixels.data(), stream_pixels.size()}};
            qoipp::decoder<qoipp::buffer_sink> dec = qoipp::decode_begin(bs, 0);
            begin_ec = dec.status();
            append_ec = dec.append(encoded.data(), encoded.size());
            end_r = dec.end();
        });
        QOIPP_CHECK_EC(begin_ec, qoipp::error::ok);
        QOIPP_CHECK_EC(append_ec, qoipp::error::ok);
        QOIPP_CHECK_EC(end_r.ec, qoipp::error::ok);
        QOIPP_CHECK_EQ(end_r.size, static_cast<std::uint64_t>(expected_pixels.size()));
        QOIPP_CHECK(std::equal(expected_pixels.begin(), expected_pixels.end(), stream_pixels.begin()));

        fixed_sink_state state3(stream_pixels.data(), stream_pixels.size());
        expect_no_alloc("streaming decode custom sink split appends", [&]() {
            qoipp::decoder<fixed_sink> dec = qoipp::decode_begin(fixed_sink(&state3), 0);
            begin_ec = dec.status();
            append_ec = dec.append(encoded.data(), 14);
            if (append_ec == qoipp::error::ok) {
                append_ec = dec.append(encoded.data() + 14, encoded.size() - 14);
            }
            if (append_ec == qoipp::error::ok) {
                end_r = dec.end();
            }
            if (dec.image_desc()) {
                desc = *dec.image_desc();
            }
            sink_pos = state3.position;
        });
        QOIPP_CHECK_EC(begin_ec, qoipp::error::ok);
        QOIPP_CHECK_EC(append_ec, qoipp::error::ok);
        QOIPP_CHECK_EC(end_r.ec, qoipp::error::ok);
        QOIPP_CHECK_EQ(sink_pos, expected_pixels.size());
        QOIPP_CHECK_EQ(desc.channels, static_cast<std::uint8_t>(4));
        QOIPP_CHECK(std::equal(expected_pixels.begin(), expected_pixels.end(), stream_pixels.begin()));

        fixed_sink_state state4(stream_pixels.data(), stream_pixels.size());
        expect_no_alloc("streaming decode iterator append", [&]() {
            qoipp::decoder<fixed_sink> dec = qoipp::decode_begin(fixed_sink(&state4), 4);
            begin_ec = dec.status();
            append_ec = dec.append(encoded.begin(), encoded.end());
            if (append_ec == qoipp::error::ok) {
                end_r = dec.end();
            }
            sink_pos = state4.position;
        });
        QOIPP_CHECK_EC(begin_ec, qoipp::error::ok);
        QOIPP_CHECK_EC(append_ec, qoipp::error::ok);
        QOIPP_CHECK_EC(end_r.ec, qoipp::error::ok);
        QOIPP_CHECK_EQ(sink_pos, decoded.size());
        QOIPP_CHECK(std::equal(decoded.begin(), decoded.end(), stream_pixels.begin()));
    });
}
