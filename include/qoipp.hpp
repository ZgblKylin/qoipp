#ifndef QOIPP_HPP
#define QOIPP_HPP

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <limits>
#include <type_traits>
#include <utility>

#if defined(_MSC_VER)
#define QOIPP_DETAIL_FORCE_INLINE __forceinline
#elif defined(__GNUC__) || defined(__clang__)
#define QOIPP_DETAIL_FORCE_INLINE inline __attribute__((always_inline))
#else
#define QOIPP_DETAIL_FORCE_INLINE inline
#endif

#if defined(_MSC_VER)
#define QOIPP_DETAIL_NOINLINE __declspec(noinline)
#elif defined(__GNUC__) || defined(__clang__)
#define QOIPP_DETAIL_NOINLINE __attribute__((noinline))
#else
#define QOIPP_DETAIL_NOINLINE
#endif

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
struct stream_access;
}

class buffer_sink {
public:
    explicit buffer_sink(byte_buffer target) noexcept
        : data_(target.data), size_(target.size), pos_(0) {}

    bool write(const std::uint8_t* data, std::size_t size) noexcept {
        if (size == 0) return true;
        if (data == nullptr || data_ == nullptr) return false;
        if (size > size_ - pos_) return false;
        std::memcpy(data_ + pos_, data, size);
        pos_ += size;
        return true;
    }

private:
    friend struct detail::buffer_sink_access;
    std::uint8_t* data_;
    std::size_t size_;
    std::size_t pos_;
};

namespace detail {

struct buffer_sink_access {
    static std::uint8_t* tail(buffer_sink& s) noexcept { return s.data_ + s.pos_; }
    static std::size_t remaining(const buffer_sink& s) noexcept { return s.size_ - s.pos_; }
    static void advance(buffer_sink& s, std::size_t n) noexcept { s.pos_ += n; }
    static bool has_buffer(const buffer_sink& s) noexcept { return s.data_ != nullptr; }
};

template <class Sink>
struct direct_sink_access {
    static bool available(Sink&, std::uint64_t) noexcept { return false; }
    static std::uint8_t* tail(Sink&) noexcept { return nullptr; }
    static void advance(Sink&, std::size_t) noexcept {}
};
template <>
struct direct_sink_access<buffer_sink> {
    static bool available(buffer_sink& s, std::uint64_t need) noexcept {
        return buffer_sink_access::has_buffer(s) &&
               static_cast<std::uint64_t>(buffer_sink_access::remaining(s)) >= need;
    }
    static std::uint8_t* tail(buffer_sink& s) noexcept { return buffer_sink_access::tail(s); }
    static void advance(buffer_sink& s, std::size_t n) noexcept { buffer_sink_access::advance(s, n); }
};
template <class Sink>
struct direct_sink_for : direct_sink_access<typename std::remove_cv<Sink>::type> {};
template <class Sink>
struct is_direct_sink : std::is_same<typename std::remove_cv<Sink>::type, buffer_sink> {};

template <class...> struct make_void { using type = void; };
template <class... Ts> using void_t = typename make_void<Ts...>::type;

template <class T> struct is_input_byte_pointer : std::false_type {};
template <> struct is_input_byte_pointer<const std::uint8_t*> : std::true_type {};
template <> struct is_input_byte_pointer<std::uint8_t*> : std::true_type {};

template <class It, class = void> struct is_input_iterator_class : std::false_type {};
template <class It>
struct is_input_iterator_class<It, void_t<
    typename It::iterator_category,
    typename It::value_type,
    decltype(*std::declval<It&>()),
    decltype(++std::declval<It&>()),
    decltype(std::declval<It&>() == std::declval<It&>()),
    decltype(std::declval<It&>() != std::declval<It&>())
>> : std::integral_constant<bool,
    std::is_base_of<std::input_iterator_tag, typename It::iterator_category>::value &&
    std::is_same<typename std::remove_cv<typename It::value_type>::type, std::uint8_t>::value &&
    std::is_convertible<decltype(*std::declval<It&>()), std::uint8_t>::value
> {};

template <class It>
struct is_input_byte_source : std::integral_constant<bool,
    is_input_byte_pointer<It>::value ||
    (!std::is_pointer<It>::value && is_input_iterator_class<It>::value)> {};

template <class T>
struct is_byte_or_void_value : std::integral_constant<bool,
    std::is_void<typename std::remove_cv<T>::type>::value ||
    std::is_same<typename std::remove_cv<T>::type, std::uint8_t>::value> {};

template <class It, class = void> struct output_value_type_ok : std::true_type {};
template <class It> struct output_value_type_ok<It, void_t<typename It::value_type>>
    : is_byte_or_void_value<typename It::value_type> {};

template <class It, class = void> struct has_container_type : std::false_type {};
template <class It> struct has_container_type<It, void_t<typename It::container_type>> : std::true_type {};

template <class It, class = void> struct container_value_is_byte : std::false_type {};
template <class It>
struct container_value_is_byte<It, void_t<typename It::container_type::value_type>>
    : std::is_same<typename std::remove_cv<typename It::container_type::value_type>::type, std::uint8_t> {};

template <class It>
struct output_container_ok : std::integral_constant<bool,
    !has_container_type<It>::value || container_value_is_byte<It>::value> {};

template <class It, class = void> struct is_output_iterator_class : std::false_type {};
template <class It>
struct is_output_iterator_class<It, void_t<
    decltype(*std::declval<It&>() = std::declval<std::uint8_t>()),
    decltype(++std::declval<It&>())
>> : std::integral_constant<bool,
    output_value_type_ok<It>::value && output_container_ok<It>::value> {};

template <class It>
struct is_output_byte_target : std::integral_constant<bool,
    std::is_same<It, std::uint8_t*>::value ||
    (!std::is_pointer<It>::value && is_output_iterator_class<It>::value)> {};

template <class It, class = void> struct iterator_category_of { using type = std::input_iterator_tag; };
template <class It> struct iterator_category_of<It, void_t<typename It::iterator_category>> {
    using type = typename It::iterator_category;
};

template <class It, class = void> struct has_subtract : std::false_type {};
template <class It>
struct has_subtract<It, void_t<decltype(std::declval<It&>() - std::declval<It&>())>> : std::true_type {};

template <class It>
struct is_random_access_iterator : std::integral_constant<bool,
    is_input_iterator_class<It>::value &&
    std::is_base_of<std::random_access_iterator_tag, typename iterator_category_of<It>::type>::value &&
    has_subtract<It>::value> {};

template <class It>
struct input_kind : std::integral_constant<int,
    is_input_byte_pointer<It>::value ? 0 :
    (is_random_access_iterator<It>::value ? 1 : 2)> {};

template <class It>
struct is_random_access_output_iterator : std::integral_constant<bool,
    !std::is_pointer<It>::value && is_output_iterator_class<It>::value &&
    std::is_base_of<std::random_access_iterator_tag, typename iterator_category_of<It>::type>::value &&
    has_subtract<It>::value> {};

template <class OutIt>
struct range_output_kind : std::integral_constant<int,
    std::is_same<OutIt, std::uint8_t*>::value ? 0 :
    (is_random_access_output_iterator<OutIt>::value ? 1 : 2)> {};

struct pointer_cursor {
    const std::uint8_t* cur;
    const std::uint8_t* end;
    QOIPP_DETAIL_FORCE_INLINE std::size_t remaining() const noexcept { return static_cast<std::size_t>(end - cur); }
    QOIPP_DETAIL_FORCE_INLINE bool empty() const noexcept { return cur == end; }
    QOIPP_DETAIL_FORCE_INLINE std::uint8_t next() noexcept { return *cur++; }
};

template <class It, bool RandomAccess>
struct iterator_cursor;

template <class It>
struct iterator_cursor<It, true> {
    It cur;
    It last;
    QOIPP_DETAIL_FORCE_INLINE std::size_t remaining() const noexcept(noexcept(static_cast<std::size_t>(last - cur))) {
        return static_cast<std::size_t>(last - cur);
    }
    QOIPP_DETAIL_FORCE_INLINE bool empty() const noexcept(noexcept(static_cast<bool>(cur == last))) {
        return static_cast<bool>(cur == last);
    }
    QOIPP_DETAIL_FORCE_INLINE std::uint8_t next() noexcept(noexcept(static_cast<std::uint8_t>(*cur)) && noexcept(++cur)) {
        std::uint8_t b = static_cast<std::uint8_t>(*cur);
        ++cur;
        return b;
    }
};

template <class It>
struct iterator_cursor<It, false> {
    It cur;
    It last;
    QOIPP_DETAIL_FORCE_INLINE std::size_t remaining() const { return 0; }
    QOIPP_DETAIL_FORCE_INLINE bool empty() const { return cur == last; }
    QOIPP_DETAIL_FORCE_INLINE std::uint8_t next() { std::uint8_t b = static_cast<std::uint8_t>(*cur); ++cur; return b; }
};

template <class It, class Kind = typename input_kind<It>::type>
struct cursor_for;
template <class It>
struct cursor_for<It, std::integral_constant<int, 0>> {
    using type = pointer_cursor;
    static type make(It first, It last) noexcept { type c = {first, last}; return c; }
};
template <class It>
struct cursor_for<It, std::integral_constant<int, 1>> {
    using type = iterator_cursor<It, true>;
    static type make(It first, It last) { type c = {first, last}; return c; }
};
template <class It>
struct cursor_for<It, std::integral_constant<int, 2>> {
    using type = iterator_cursor<It, false>;
    static type make(It first, It last) { type c = {first, last}; return c; }
};

struct pixel { std::uint8_t r, g, b, a; };
static_assert(sizeof(pixel) == 4, "qoipp internal pixel must be four bytes");

QOIPP_DETAIL_FORCE_INLINE std::uint32_t pixel_bits(const pixel& p) noexcept {
    std::uint32_t v;
    std::memcpy(&v, &p, sizeof(v));
    return v;
}
QOIPP_DETAIL_FORCE_INLINE pixel pixel_from_bits(std::uint32_t v) noexcept {
    pixel p;
    std::memcpy(&p, &v, sizeof(p));
    return p;
}
QOIPP_DETAIL_FORCE_INLINE unsigned color_hash(const pixel& p) noexcept {
    return (static_cast<unsigned>(p.r) * 3u +
            static_cast<unsigned>(p.g) * 5u +
            static_cast<unsigned>(p.b) * 7u +
            static_cast<unsigned>(p.a) * 11u) & 63u;
}
QOIPP_DETAIL_FORCE_INLINE int wrap8(int v) noexcept {
    const unsigned u = static_cast<unsigned>(v) & 0xffu;
    return static_cast<int>(u ^ 0x80u) - 128;
}

QOIPP_DETAIL_FORCE_INLINE void copy_frag(std::uint8_t* dst, const std::uint8_t* src, unsigned n) noexcept {
    for (unsigned i = 0; i < 4u; ++i) {
        if (i < n) dst[i] = src[i];
    }
}

template <int Channels>
QOIPP_DETAIL_FORCE_INLINE pixel load_pixel(const std::uint8_t* src) noexcept {
    if (Channels == 4) {
        pixel px;
        std::memcpy(&px, src, 4);
        return px;
    }
    return pixel{src[0], src[1], src[2], 255};
}

template <int Channels, class InIt>
QOIPP_DETAIL_FORCE_INLINE pixel load_pixel_iter(InIt& it) {
    pixel px;
    px.r = static_cast<std::uint8_t>(*it); ++it;
    px.g = static_cast<std::uint8_t>(*it); ++it;
    px.b = static_cast<std::uint8_t>(*it); ++it;
    if (Channels == 4) {
        px.a = static_cast<std::uint8_t>(*it); ++it;
    } else {
        px.a = 255;
    }
    return px;
}

struct ptr_writer {
    std::uint8_t* p;
    std::uint64_t count;
    QOIPP_DETAIL_FORCE_INLINE bool put1(std::uint8_t b0) noexcept {
        p[0] = b0; p += 1; count += 1; return true;
    }
    QOIPP_DETAIL_FORCE_INLINE bool put2(std::uint8_t b0, std::uint8_t b1) noexcept {
        p[0] = b0; p[1] = b1; p += 2; count += 2; return true;
    }
    QOIPP_DETAIL_FORCE_INLINE bool put3(std::uint8_t b0, std::uint8_t b1, std::uint8_t b2) noexcept {
        p[0] = b0; p[1] = b1; p[2] = b2; p += 3; count += 3; return true;
    }
    QOIPP_DETAIL_FORCE_INLINE bool put4(std::uint8_t b0, std::uint8_t b1, std::uint8_t b2, std::uint8_t b3) noexcept {
        p[0] = b0; p[1] = b1; p[2] = b2; p[3] = b3; p += 4; count += 4; return true;
    }
    QOIPP_DETAIL_FORCE_INLINE bool put5(std::uint8_t b0, std::uint8_t b1, std::uint8_t b2,
                                       std::uint8_t b3, std::uint8_t b4) noexcept {
        p[0] = b0; p[1] = b1; p[2] = b2; p[3] = b3; p[4] = b4;
        p += 5; count += 5; return true;
    }
    QOIPP_DETAIL_FORCE_INLINE bool write(const std::uint8_t* data, std::size_t n) noexcept {
        std::memcpy(p, data, n);
        p += n;
        count += static_cast<std::uint64_t>(n);
        return true;
    }
    template <int Channels>
    QOIPP_DETAIL_FORCE_INLINE bool put_pixel(const pixel& px) noexcept {
        if (Channels == 4) {
            const std::uint32_t v = pixel_bits(px);
            std::memcpy(p, &v, 4);
            p += 4;
            count += 4;
        } else {
            p[0] = px.r; p[1] = px.g; p[2] = px.b;
            p += 3;
            count += 3;
        }
        return true;
    }
    template <int Channels>
    QOIPP_DETAIL_FORCE_INLINE bool put_run(const pixel& px, unsigned n) noexcept {
        if (Channels == 4) {
            const std::uint32_t bits = pixel_bits(px);
            for (unsigned i = 0; i < n; ++i) {
                std::memcpy(p, &bits, 4);
                p += 4;
            }
            count += static_cast<std::uint64_t>(n) * 4u;
        } else {
            for (unsigned i = 0; i < n; ++i) {
                p[0] = px.r; p[1] = px.g; p[2] = px.b; p += 3;
            }
            count += static_cast<std::uint64_t>(n) * 3u;
        }
        return true;
    }
};

template <class OutIt>
struct iter_writer {
    OutIt it;
    std::uint64_t count;
    QOIPP_DETAIL_FORCE_INLINE bool put1(std::uint8_t b0) {
        *it = b0; ++it; count += 1; return true;
    }
    QOIPP_DETAIL_FORCE_INLINE bool put2(std::uint8_t b0, std::uint8_t b1) {
        *it = b0; ++it; *it = b1; ++it; count += 2; return true;
    }
    QOIPP_DETAIL_FORCE_INLINE bool put3(std::uint8_t b0, std::uint8_t b1, std::uint8_t b2) {
        *it = b0; ++it; *it = b1; ++it; *it = b2; ++it; count += 3; return true;
    }
    QOIPP_DETAIL_FORCE_INLINE bool put4(std::uint8_t b0, std::uint8_t b1, std::uint8_t b2, std::uint8_t b3) {
        *it = b0; ++it; *it = b1; ++it; *it = b2; ++it; *it = b3; ++it; count += 4; return true;
    }
    QOIPP_DETAIL_FORCE_INLINE bool put5(std::uint8_t b0, std::uint8_t b1, std::uint8_t b2,
                                       std::uint8_t b3, std::uint8_t b4) {
        *it = b0; ++it; *it = b1; ++it; *it = b2; ++it; *it = b3; ++it; *it = b4; ++it;
        count += 5; return true;
    }
    QOIPP_DETAIL_FORCE_INLINE bool write(const std::uint8_t* data, std::size_t n) {
        for (std::size_t i = 0; i < n; ++i) {
            *it = data[i];
            ++it;
        }
        count += static_cast<std::uint64_t>(n);
        return true;
    }
    template <int Channels>
    QOIPP_DETAIL_FORCE_INLINE bool put_pixel(const pixel& px) {
        if (Channels == 4) {
            *it = px.r; ++it; *it = px.g; ++it; *it = px.b; ++it; *it = px.a; ++it;
            count += 4;
        } else {
            *it = px.r; ++it; *it = px.g; ++it; *it = px.b; ++it;
            count += 3;
        }
        return true;
    }
    template <int Channels>
    QOIPP_DETAIL_FORCE_INLINE bool put_run(const pixel& px, unsigned n) {
        if (Channels == 4) {
            for (unsigned i = 0; i < n; ++i) {
                *it = px.r; ++it; *it = px.g; ++it; *it = px.b; ++it; *it = px.a; ++it;
            }
            count += static_cast<std::uint64_t>(n) * 4u;
        } else {
            for (unsigned i = 0; i < n; ++i) {
                *it = px.r; ++it; *it = px.g; ++it; *it = px.b; ++it;
            }
            count += static_cast<std::uint64_t>(n) * 3u;
        }
        return true;
    }
};

template <class Sink>
struct sink_writer {
    Sink* sink;
    std::uint64_t count;
    QOIPP_DETAIL_FORCE_INLINE bool write(const std::uint8_t* data, std::size_t n) noexcept {
        if (!static_cast<bool>(sink->write(data, n))) return false;
        count += static_cast<std::uint64_t>(n);
        return true;
    }
    QOIPP_DETAIL_FORCE_INLINE bool put1(std::uint8_t b0) noexcept {
        const std::uint8_t buf[1] = {b0};
        return write(buf, 1);
    }
    QOIPP_DETAIL_FORCE_INLINE bool put2(std::uint8_t b0, std::uint8_t b1) noexcept {
        const std::uint8_t buf[2] = {b0, b1};
        return write(buf, 2);
    }
    QOIPP_DETAIL_FORCE_INLINE bool put3(std::uint8_t b0, std::uint8_t b1, std::uint8_t b2) noexcept {
        const std::uint8_t buf[3] = {b0, b1, b2};
        return write(buf, 3);
    }
    QOIPP_DETAIL_FORCE_INLINE bool put4(std::uint8_t b0, std::uint8_t b1, std::uint8_t b2,
                                       std::uint8_t b3) noexcept {
        const std::uint8_t buf[4] = {b0, b1, b2, b3};
        return write(buf, 4);
    }
    QOIPP_DETAIL_FORCE_INLINE bool put5(std::uint8_t b0, std::uint8_t b1, std::uint8_t b2,
                                       std::uint8_t b3, std::uint8_t b4) noexcept {
        const std::uint8_t buf[5] = {b0, b1, b2, b3, b4};
        return write(buf, 5);
    }
    template <int Channels>
    QOIPP_DETAIL_FORCE_INLINE bool put_pixel(const pixel& px) noexcept {
        if (Channels == 4) {
            std::uint8_t buf[4];
            const std::uint32_t v = pixel_bits(px);
            std::memcpy(buf, &v, 4);
            return write(buf, 4);
        }
        const std::uint8_t buf[3] = {px.r, px.g, px.b};
        return write(buf, 3);
    }
    template <int Channels>
    QOIPP_DETAIL_FORCE_INLINE bool put_run(const pixel& px, unsigned n) noexcept {
        std::uint8_t buf[62 * 4];
        if (Channels == 4) {
            const std::uint32_t v = pixel_bits(px);
            for (unsigned i = 0; i < n; ++i) {
                std::memcpy(buf + static_cast<std::size_t>(i) * 4u, &v, 4);
            }
            return write(buf, static_cast<std::size_t>(n) * 4u);
        }
        for (unsigned i = 0; i < n; ++i) {
            const std::size_t o = static_cast<std::size_t>(i) * 3u;
            buf[o + 0] = px.r; buf[o + 1] = px.g; buf[o + 2] = px.b;
        }
        return write(buf, static_cast<std::size_t>(n) * 3u);
    }
};

struct buffer_sink_writer {
    buffer_sink* sink;
    std::uint64_t count;
    QOIPP_DETAIL_FORCE_INLINE bool write(const std::uint8_t* data, std::size_t n) noexcept {
        if (n == 0) return true;
        if (data == nullptr || !buffer_sink_access::has_buffer(*sink)) return false;
        if (n > buffer_sink_access::remaining(*sink)) return false;
        std::uint8_t* dst = buffer_sink_access::tail(*sink);
        std::memcpy(dst, data, n);
        buffer_sink_access::advance(*sink, n);
        count += static_cast<std::uint64_t>(n);
        return true;
    }
    QOIPP_DETAIL_FORCE_INLINE bool put1(std::uint8_t b0) noexcept {
        if (buffer_sink_access::remaining(*sink) < 1u || !buffer_sink_access::has_buffer(*sink)) return false;
        std::uint8_t* dst = buffer_sink_access::tail(*sink);
        dst[0] = b0;
        buffer_sink_access::advance(*sink, 1);
        count += 1;
        return true;
    }
    QOIPP_DETAIL_FORCE_INLINE bool put2(std::uint8_t b0, std::uint8_t b1) noexcept {
        if (buffer_sink_access::remaining(*sink) < 2u || !buffer_sink_access::has_buffer(*sink)) return false;
        std::uint8_t* dst = buffer_sink_access::tail(*sink);
        dst[0] = b0; dst[1] = b1;
        buffer_sink_access::advance(*sink, 2);
        count += 2;
        return true;
    }
    QOIPP_DETAIL_FORCE_INLINE bool put3(std::uint8_t b0, std::uint8_t b1, std::uint8_t b2) noexcept {
        if (buffer_sink_access::remaining(*sink) < 3u || !buffer_sink_access::has_buffer(*sink)) return false;
        std::uint8_t* dst = buffer_sink_access::tail(*sink);
        dst[0] = b0; dst[1] = b1; dst[2] = b2;
        buffer_sink_access::advance(*sink, 3);
        count += 3;
        return true;
    }
    QOIPP_DETAIL_FORCE_INLINE bool put4(std::uint8_t b0, std::uint8_t b1, std::uint8_t b2,
                                       std::uint8_t b3) noexcept {
        if (buffer_sink_access::remaining(*sink) < 4u || !buffer_sink_access::has_buffer(*sink)) return false;
        std::uint8_t* dst = buffer_sink_access::tail(*sink);
        dst[0] = b0; dst[1] = b1; dst[2] = b2; dst[3] = b3;
        buffer_sink_access::advance(*sink, 4);
        count += 4;
        return true;
    }
    QOIPP_DETAIL_FORCE_INLINE bool put5(std::uint8_t b0, std::uint8_t b1, std::uint8_t b2,
                                       std::uint8_t b3, std::uint8_t b4) noexcept {
        if (buffer_sink_access::remaining(*sink) < 5u || !buffer_sink_access::has_buffer(*sink)) return false;
        std::uint8_t* dst = buffer_sink_access::tail(*sink);
        dst[0] = b0; dst[1] = b1; dst[2] = b2; dst[3] = b3; dst[4] = b4;
        buffer_sink_access::advance(*sink, 5);
        count += 5;
        return true;
    }
    template <int Channels>
    QOIPP_DETAIL_FORCE_INLINE bool put_pixel(const pixel& px) noexcept {
        const std::size_t need = Channels == 4 ? 4u : 3u;
        if (buffer_sink_access::remaining(*sink) < need || !buffer_sink_access::has_buffer(*sink)) return false;
        std::uint8_t* dst = buffer_sink_access::tail(*sink);
        if (Channels == 4) {
            const std::uint32_t v = pixel_bits(px);
            std::memcpy(dst, &v, 4);
        } else {
            dst[0] = px.r; dst[1] = px.g; dst[2] = px.b;
        }
        buffer_sink_access::advance(*sink, need);
        count += static_cast<std::uint64_t>(need);
        return true;
    }
    template <int Channels>
    QOIPP_DETAIL_FORCE_INLINE bool put_run(const pixel& px, unsigned n) noexcept {
        const std::size_t per = Channels == 4 ? 4u : 3u;
        const std::size_t need = static_cast<std::size_t>(n) * per;
        if (buffer_sink_access::remaining(*sink) < need || !buffer_sink_access::has_buffer(*sink)) return false;
        std::uint8_t* dst = buffer_sink_access::tail(*sink);
        if (Channels == 4) {
            const std::uint32_t v = pixel_bits(px);
            for (unsigned i = 0; i < n; ++i) {
                std::memcpy(dst + static_cast<std::size_t>(i) * 4u, &v, 4);
            }
        } else {
            for (unsigned i = 0; i < n; ++i) {
                const std::size_t o = static_cast<std::size_t>(i) * 3u;
                dst[o + 0] = px.r; dst[o + 1] = px.g; dst[o + 2] = px.b;
            }
        }
        buffer_sink_access::advance(*sink, need);
        count += static_cast<std::uint64_t>(need);
        return true;
    }
};

template <class Sink>
struct sink_writer_selector {
    using type = sink_writer<Sink>;
    static type make(Sink& s, std::uint64_t initial) noexcept { type w = {&s, initial}; return w; }
};
template <>
struct sink_writer_selector<buffer_sink> {
    using type = buffer_sink_writer;
    static type make(buffer_sink& s, std::uint64_t initial) noexcept { type w = {&s, initial}; return w; }
};
template <class Sink>
struct sink_writer_for : sink_writer_selector<typename std::remove_cv<Sink>::type> {};

template <class Sink, class = void>
struct is_valid_sink : std::false_type {};
template <class Sink>
struct is_valid_sink<Sink, void_t<decltype(std::declval<Sink&>().write(
    std::declval<const std::uint8_t*>(), std::declval<std::size_t>()))>>
    : std::integral_constant<bool,
        std::is_same<decltype(std::declval<Sink&>().write(
            std::declval<const std::uint8_t*>(), std::declval<std::size_t>())), bool>::value &&
        noexcept(std::declval<Sink&>().write(
            std::declval<const std::uint8_t*>(), std::declval<std::size_t>()))> {};

template <class OutIt>
struct range_writer_selector {
    using type = iter_writer<OutIt>;
    static type make(OutIt it) { type w = {it, 0}; return w; }
    static OutIt pos(const type& w) { return w.it; }
};
template <>
struct range_writer_selector<std::uint8_t*> {
    using type = ptr_writer;
    static type make(std::uint8_t* p) noexcept { type w = {p, 0}; return w; }
    static std::uint8_t* pos(const type& w) noexcept { return w.p; }
};

inline bool valid_desc(const desc& d) noexcept {
    return d.width != 0 && d.height != 0 &&
           (d.channels == 3 || d.channels == 4) &&
           d.colorspace <= 1;
}

inline bool mul_u64(std::uint64_t a, std::uint64_t b, std::uint64_t& out) noexcept {
    if (a != 0 && b > (std::numeric_limits<std::uint64_t>::max)() / a) return false;
    out = a * b;
    return true;
}

inline error compute_bound(const desc& d, std::uint64_t& out) noexcept {
    const std::uint64_t px = static_cast<std::uint64_t>(d.width) * static_cast<std::uint64_t>(d.height);
    std::uint64_t product;
    if (!mul_u64(px, static_cast<std::uint64_t>(d.channels) + 1u, product)) return error::size_overflow;
    if (product > (std::numeric_limits<std::uint64_t>::max)() - 22u) return error::size_overflow;
    out = product + 22u;
    return error::ok;
}

inline error pixel_bytes_of(const desc& d, std::uint64_t& out) noexcept {
    const std::uint64_t px = static_cast<std::uint64_t>(d.width) * static_cast<std::uint64_t>(d.height);
    if (!mul_u64(px, static_cast<std::uint64_t>(d.channels), out)) return error::size_overflow;
    return error::ok;
}

inline std::uint8_t padding_byte(unsigned pos) noexcept {
    return pos == 7u ? static_cast<std::uint8_t>(1) : static_cast<std::uint8_t>(0);
}

inline void pack_header(const desc& d, std::uint8_t* h) noexcept {
    h[0] = static_cast<std::uint8_t>('q');
    h[1] = static_cast<std::uint8_t>('o');
    h[2] = static_cast<std::uint8_t>('i');
    h[3] = static_cast<std::uint8_t>('f');
    h[4] = static_cast<std::uint8_t>(d.width >> 24);
    h[5] = static_cast<std::uint8_t>(d.width >> 16);
    h[6] = static_cast<std::uint8_t>(d.width >> 8);
    h[7] = static_cast<std::uint8_t>(d.width);
    h[8] = static_cast<std::uint8_t>(d.height >> 24);
    h[9] = static_cast<std::uint8_t>(d.height >> 16);
    h[10] = static_cast<std::uint8_t>(d.height >> 8);
    h[11] = static_cast<std::uint8_t>(d.height);
    h[12] = d.channels;
    h[13] = d.colorspace;
}

inline error parse_header(const std::uint8_t* h, desc& d) noexcept {
    if (h[0] != static_cast<std::uint8_t>('q') || h[1] != static_cast<std::uint8_t>('o') ||
        h[2] != static_cast<std::uint8_t>('i') || h[3] != static_cast<std::uint8_t>('f')) {
        return error::invalid_header;
    }
    desc tmp;
    tmp.width = (static_cast<std::uint32_t>(h[4]) << 24) |
                (static_cast<std::uint32_t>(h[5]) << 16) |
                (static_cast<std::uint32_t>(h[6]) << 8) |
                static_cast<std::uint32_t>(h[7]);
    tmp.height = (static_cast<std::uint32_t>(h[8]) << 24) |
                 (static_cast<std::uint32_t>(h[9]) << 16) |
                 (static_cast<std::uint32_t>(h[10]) << 8) |
                 static_cast<std::uint32_t>(h[11]);
    tmp.channels = h[12];
    tmp.colorspace = h[13];
    if (!valid_desc(tmp)) return error::invalid_header;
    d = tmp;
    return error::ok;
}

struct encode_state {
    std::uint32_t index[64];
    std::uint32_t prev_bits;
    unsigned run;
    void init() noexcept {
        std::memset(index, 0, sizeof(index));
        prev_bits = pixel_bits(pixel{0, 0, 0, 255});
        run = 0;
    }
};

template <class Out>
QOIPP_DETAIL_FORCE_INLINE bool encode_rgb_chunk(Out& out, const pixel& px, const pixel& prev) {
    const int vr = wrap8(px.r - prev.r);
    const int vg = wrap8(px.g - prev.g);
    const int vb = wrap8(px.b - prev.b);
    if (vr > -3 && vr < 2 && vg > -3 && vg < 2 && vb > -3 && vb < 2) {
        return out.put1(static_cast<std::uint8_t>(0x40u | ((vr + 2) << 4) | ((vg + 2) << 2) | (vb + 2)));
    }
    const int vgr = wrap8(vr - vg);
    const int vgb = wrap8(vb - vg);
    if (vgr > -9 && vgr < 8 && vg > -33 && vg < 32 && vgb > -9 && vgb < 8) {
        return out.put2(static_cast<std::uint8_t>(0x80u | (vg + 32)),
                        static_cast<std::uint8_t>(((vgr + 8) << 4) | (vgb + 8)));
    }
    return out.put4(0xfe, px.r, px.g, px.b);
}

template <class Writer>
QOIPP_DETAIL_FORCE_INLINE bool flush_run(encode_state& st, Writer& w) {
    if (st.run == 0) return true;
    const std::uint8_t tag = static_cast<std::uint8_t>(0xc0u | (st.run - 1u));
    st.run = 0;
    return w.put1(tag);
}

template <int Channels, class Writer>
QOIPP_DETAIL_FORCE_INLINE bool encode_one(encode_state& st, const pixel& px, Writer& w) {
    const std::uint32_t bits = pixel_bits(px);
    if (bits == st.prev_bits) {
        ++st.run;
        return st.run < 62u || flush_run(st, w);
    }
    if (!flush_run(st, w)) return false;

    const unsigned h = color_hash(px);
    if (st.index[h] == bits) {
        if (!w.put1(static_cast<std::uint8_t>(h))) return false;
    } else {
        st.index[h] = bits;
        const pixel prev = pixel_from_bits(st.prev_bits);
        if (Channels == 4 && px.a != prev.a) {
            if (!w.put5(0xff, px.r, px.g, px.b, px.a)) return false;
        } else if (!encode_rgb_chunk(w, px, prev)) {
            return false;
        }
    }
    st.prev_bits = bits;
    return true;
}

template <int Channels>
struct ptr_encode_input {
    const std::uint8_t* p;
    QOIPP_DETAIL_FORCE_INLINE pixel load() noexcept {
        const pixel px = load_pixel<Channels>(p);
        p += Channels;
        return px;
    }
};

template <int Channels, class InIt>
struct iter_encode_input {
    InIt it;
    QOIPP_DETAIL_FORCE_INLINE pixel load() {
        return load_pixel_iter<Channels>(it);
    }
};

template <int Channels, class In, class Out>
QOIPP_DETAIL_FORCE_INLINE bool encode_kernel(encode_state& st, In& in, std::uint64_t npixels, Out& out) {
    for (std::uint64_t i = 0; i < npixels; ++i) {
        if (!encode_one<Channels>(st, in.load(), out)) return false;
    }
    return true;
}

template <int Channels>
QOIPP_DETAIL_NOINLINE void encode_ptr_to_raw(encode_state& st, const std::uint8_t*& p,
                                             std::uint64_t npix, std::uint8_t*& out_p) {
    ptr_writer out = {out_p, 0};
    ptr_encode_input<Channels> in = {p};
    // Keep the state local so writes through the byte pointer cannot alias it.
    encode_state local = st;
    encode_kernel<Channels>(local, in, npix, out);
    st = local;
    out_p = out.p;
    p = in.p;
}

template <class Writer>
QOIPP_DETAIL_FORCE_INLINE bool write_header(const desc& d, Writer& w) {
    std::uint8_t h[14];
    pack_header(d, h);
    return w.write(h, 14);
}

template <class Writer>
QOIPP_DETAIL_FORCE_INLINE bool write_trailer(encode_state& st, Writer& w) {
    if (!flush_run(st, w)) return false;
    const std::uint8_t pad[8] = {0, 0, 0, 0, 0, 0, 0, 1};
    return w.write(pad, 8);
}

template <int Channels, class Writer>
QOIPP_DETAIL_FORCE_INLINE bool encode_ptr_pixels(encode_state& st, const std::uint8_t* p, std::uint64_t npixels, Writer& w) {
    ptr_encode_input<Channels> in = {p};
    return encode_kernel<Channels>(st, in, npixels, w);
}

template <int Channels>
inline result encode_whole(const desc& image, const std::uint8_t* pixels, std::uint8_t* out) noexcept {
    ptr_writer o = {out, 0};
    write_header(image, o);
    encode_state st;
    st.init();
    const std::uint64_t npixels =
        static_cast<std::uint64_t>(image.width) * static_cast<std::uint64_t>(image.height);
    encode_ptr_to_raw<Channels>(st, pixels, npixels, o.p);
    write_trailer(st, o);
    return result{error::ok, static_cast<std::uint64_t>(o.p - out)};
}

struct decode_progress {
    std::uint64_t pixels_left;
    pixel px = {0, 0, 0, 255};
};

struct decode_buffer {
    std::uint8_t frag[5] = {};
    unsigned frag_len = 0;
    unsigned pad_pos = 0;
};

struct decode_state {
    std::uint32_t index[64];
    decode_progress progress;
    decode_buffer buffer;
    void init(std::uint64_t total_pixels) noexcept {
        std::memset(index, 0, sizeof(index));
        progress = decode_progress{total_pixels};
        buffer = decode_buffer{};
    }
};

inline unsigned chunk_length(std::uint8_t b1) noexcept {
    if (b1 == 0xfe) return 4;
    if (b1 == 0xff) return 5;
    if ((b1 & 0xc0u) == 0x80u) return 2;
    return 1;
}

QOIPP_DETAIL_FORCE_INLINE void decode_diff(pixel& px, std::uint8_t tag) noexcept {
    px.r = static_cast<std::uint8_t>(px.r + ((tag >> 4) & 3) - 2);
    px.g = static_cast<std::uint8_t>(px.g + ((tag >> 2) & 3) - 2);
    px.b = static_cast<std::uint8_t>(px.b + (tag & 3) - 2);
}

QOIPP_DETAIL_FORCE_INLINE void decode_luma(pixel& px, std::uint8_t tag, std::uint8_t b2) noexcept {
    const int dg = (tag & 63) - 32;
    px.r = static_cast<std::uint8_t>(px.r + dg + (b2 >> 4) - 8);
    px.g = static_cast<std::uint8_t>(px.g + dg);
    px.b = static_cast<std::uint8_t>(px.b + dg + (b2 & 15) - 8);
}

template <int Channels, class Writer>
QOIPP_DETAIL_FORCE_INLINE error emit_chunk(std::uint32_t* index, decode_progress& st, Writer& out, unsigned run = 0) {
    // Keep the running channels separate from the packed value used for output and indexing.
    const pixel px = {st.px.r, st.px.g, st.px.b, st.px.a};
    if (run) {
        if (run > st.pixels_left) return error::invalid_data;
        if (!out.template put_run<Channels>(px, run)) return error::sink_error;
        st.pixels_left -= run;
    } else {
        if (!out.template put_pixel<Channels>(px)) return error::sink_error;
        --st.pixels_left;
    }
    index[color_hash(px)] = pixel_bits(px);
    return error::ok;
}

// The caller has either checked for five available bytes or assembled a complete chunk.
template <int Channels, class Cursor, class Writer>
QOIPP_DETAIL_FORCE_INLINE error decode_chunk(std::uint32_t* index, decode_progress& st, Cursor& cur, Writer& out) {
    pixel& px = st.px;
    const std::uint8_t tag = cur.next();
    if (tag >= 0xfe) {
        px.r = cur.next(); px.g = cur.next(); px.b = cur.next();
        if (tag == 0xff) px.a = cur.next();
        return emit_chunk<Channels>(index, st, out);
    }
    if ((tag & 0xc0u) == 0x00u) {
        const pixel indexed = pixel_from_bits(index[tag]);
        px.r = indexed.r; px.g = indexed.g; px.b = indexed.b; px.a = indexed.a;
        return emit_chunk<Channels>(index, st, out);
    }
    if ((tag & 0xc0u) == 0x40u) {
        decode_diff(px, tag);
        return emit_chunk<Channels>(index, st, out);
    }
    if ((tag & 0xc0u) == 0x80u) {
        decode_luma(px, tag, cur.next());
        return emit_chunk<Channels>(index, st, out);
    }
    return emit_chunk<Channels>(index, st, out, (tag & 63u) + 1u);
}

template <class Cursor>
QOIPP_DETAIL_FORCE_INLINE bool fill_chunk(decode_buffer& st, Cursor& cur) {
    if (st.frag_len == 0) {
        if (cur.empty()) return false;
        st.frag[st.frag_len++] = cur.next();
    }
    const unsigned needed = chunk_length(st.frag[0]);
    while (st.frag_len < needed && !cur.empty()) st.frag[st.frag_len++] = cur.next();
    return st.frag_len == needed;
}

template <int Channels, class Writer>
QOIPP_DETAIL_FORCE_INLINE error decode_fragment(std::uint32_t* index, decode_progress& st,
                                                decode_buffer& buf, Writer& out) {
    pointer_cursor frag = {buf.frag, buf.frag + buf.frag_len};
    buf.frag_len = 0;
    return decode_chunk<Channels>(index, st, frag, out);
}

template <class Cursor>
QOIPP_DETAIL_FORCE_INLINE error decode_padding(decode_buffer& st, Cursor& cur, bool final) {
    while (st.pad_pos < 8u) {
        if (cur.empty()) return final ? error::truncated : error::ok;
        if (cur.next() != padding_byte(st.pad_pos)) return error::invalid_data;
        ++st.pad_pos;
    }
    return cur.empty() ? error::ok : error::invalid_data;
}

template <int Channels, class Cursor, class Writer>
QOIPP_DETAIL_FORCE_INLINE error decode_final_kernel(std::uint64_t pixels, Cursor& cur, Writer& out) {
    std::uint32_t index[64] = {};
    decode_progress st{pixels};
    decode_buffer buf;
    while (st.pixels_left && cur.remaining() >= sizeof(buf.frag)) {
        const error e = decode_chunk<Channels>(index, st, cur, out);
        if (e != error::ok) return e;
    }
    // Short input or a single-pass iterator. Only complete chunks may produce output.
    while (st.pixels_left) {
        if (!fill_chunk(buf, cur)) return error::truncated;
        const error e = decode_fragment<Channels>(index, st, buf, out);
        if (e != error::ok) return e;
    }
    return decode_padding(buf, cur, true);
}

template <int Channels, class Cursor>
QOIPP_DETAIL_FORCE_INLINE error decode_stream_kernel(decode_state& state, Cursor& cur, ptr_writer& out) {
    decode_buffer buf = state.buffer;
    if (buf.frag_len && !fill_chunk(buf, cur)) {
        state.buffer = buf;
        return error::ok;
    }
    // Direct output cannot throw. Only throwing cursors need a private table until commit.
    constexpr bool in_place = noexcept(cur.next()) && noexcept(cur.empty()) && noexcept(cur.remaining());
    std::uint32_t local[64];
    std::uint32_t* index = in_place ? state.index : local;
    if (!in_place) std::memcpy(local, state.index, sizeof(local));
    decode_progress st = state.progress;
    error e = buf.frag_len ? decode_fragment<Channels>(index, st, buf, out) : error::ok;
    while (e == error::ok && st.pixels_left && cur.remaining() >= sizeof(buf.frag)) {
        e = decode_chunk<Channels>(index, st, cur, out);
    }
    while (e == error::ok && st.pixels_left && fill_chunk(buf, cur)) {
        e = decode_fragment<Channels>(index, st, buf, out);
    }
    if (e == error::ok && !st.pixels_left) e = decode_padding(buf, cur, false);
    if (!in_place) std::memcpy(state.index, local, sizeof(local));
    state.progress = st;
    state.buffer = buf;
    return e;
}

template <int Channels, class Cursor, class Writer>
QOIPP_DETAIL_FORCE_INLINE error decode_segment(decode_state& state, Cursor& cur, Writer& out, bool final) {
    decode_progress& st = state.progress;
    decode_buffer& buf = state.buffer;
    std::uint32_t* index = state.index;
    while (st.pixels_left) {
        error e;
        if (buf.frag_len == 0 && cur.remaining() >= sizeof(buf.frag)) {
            e = decode_chunk<Channels>(index, st, cur, out);
        } else {
            if (!fill_chunk(buf, cur)) return final ? error::truncated : error::ok;
            e = decode_fragment<Channels>(index, st, buf, out);
        }
        if (e != error::ok) return e;
    }
    return decode_padding(buf, cur, final);
}

template <int Channels, class InIt, class OutIt>
inline range_result<OutIt> encode_range_pointer_dispatch(const desc& image, InIt first, OutIt out,
                                                         std::uint64_t expected, std::integral_constant<int, 0>) {
    (void)expected;
    const result r = encode_whole<Channels>(image, static_cast<const std::uint8_t*>(first), out);
    return range_result<OutIt>{error::ok, r.size, out + static_cast<std::ptrdiff_t>(r.size)};
}

template <int Channels, class InIt, class OutIt>
inline range_result<OutIt> encode_range_pointer_dispatch(const desc& image, InIt first, OutIt out,
                                                         std::uint64_t expected, std::integral_constant<int, 1>) {
    const OutIt start = out;
    iter_writer<OutIt> o = {out, 0};
    write_header(image, o);
    encode_state st;
    st.init();
    ptr_encode_input<Channels> in = {static_cast<const std::uint8_t*>(first)};
    encode_kernel<Channels>(st, in, expected / static_cast<std::uint64_t>(Channels), o);
    write_trailer(st, o);
    return range_result<OutIt>{error::ok, static_cast<std::uint64_t>(o.it - start), o.it};
}

template <int Channels, class InIt, class OutIt>
inline range_result<OutIt> encode_range_pointer_dispatch(const desc& image, InIt first, OutIt out,
                                                         std::uint64_t expected, std::integral_constant<int, 2>) {
    typedef range_writer_selector<OutIt> sel;
    typename sel::type w = sel::make(out);
    write_header(image, w);
    encode_state st;
    st.init();
    encode_ptr_pixels<Channels>(st, static_cast<const std::uint8_t*>(first),
                                expected / static_cast<std::uint64_t>(Channels), w);
    write_trailer(st, w);
    return range_result<OutIt>{error::ok, w.count, sel::pos(w)};
}

template <int Channels, class InIt, class OutIt>
inline range_result<OutIt> encode_range_input(const desc& image, InIt first, InIt last, OutIt out,
                                              std::uint64_t expected, std::integral_constant<int, 0>) {
    const std::uint8_t* b = first;
    const std::uint8_t* e = last;
    const std::uint64_t n = (b == e) ? 0u : static_cast<std::uint64_t>(e - b);
    if (n != expected) return range_result<OutIt>{error::wrong_size, 0, out};
    return encode_range_pointer_dispatch<Channels>(image, b, out, expected,
                                                   typename range_output_kind<OutIt>::type());
}

template <int Channels, class InIt, class OutIt>
inline range_result<OutIt> encode_range_ra_dispatch(const desc& image, InIt first, OutIt out,
                                                    std::uint64_t expected, std::integral_constant<int, 0>) {
    ptr_writer o = {out, 0};
    write_header(image, o);
    encode_state st;
    st.init();
    iter_encode_input<Channels, InIt> in = {first};
    encode_kernel<Channels>(st, in, expected / static_cast<std::uint64_t>(Channels), o);
    write_trailer(st, o);
    return range_result<OutIt>{error::ok, static_cast<std::uint64_t>(o.p - out), o.p};
}

template <int Channels, class InIt, class OutIt>
inline range_result<OutIt> encode_range_ra_dispatch(const desc& image, InIt first, OutIt out,
                                                    std::uint64_t expected, std::integral_constant<int, 1>) {
    const OutIt start = out;
    iter_writer<OutIt> o = {out, 0};
    write_header(image, o);
    encode_state st;
    st.init();
    iter_encode_input<Channels, InIt> in = {first};
    encode_kernel<Channels>(st, in, expected / static_cast<std::uint64_t>(Channels), o);
    write_trailer(st, o);
    return range_result<OutIt>{error::ok, static_cast<std::uint64_t>(o.it - start), o.it};
}

template <int Channels, class InIt, class OutIt>
inline range_result<OutIt> encode_range_ra_dispatch(const desc& image, InIt first, OutIt out,
                                                    std::uint64_t expected, std::integral_constant<int, 2>) {
    typedef range_writer_selector<OutIt> sel;
    typename sel::type w = sel::make(out);
    write_header(image, w);
    encode_state st;
    st.init();
    const std::uint64_t npixels = expected / static_cast<std::uint64_t>(Channels);
    for (std::uint64_t i = 0; i < npixels; ++i) {
        const pixel px = load_pixel_iter<Channels>(first);
        encode_one<Channels>(st, px, w);
    }
    write_trailer(st, w);
    return range_result<OutIt>{error::ok, w.count, sel::pos(w)};
}

template <int Channels, class InIt, class OutIt>
inline range_result<OutIt> encode_range_input(const desc& image, InIt first, InIt last, OutIt out,
                                              std::uint64_t expected, std::integral_constant<int, 1>) {
    if (first == last) return range_result<OutIt>{error::wrong_size, 0, out};
    const std::uint64_t n = static_cast<std::uint64_t>(last - first);
    if (n != expected) return range_result<OutIt>{error::wrong_size, 0, out};
    return encode_range_ra_dispatch<Channels>(image, first, out, expected,
                                              typename range_output_kind<OutIt>::type());
}

template <int Channels, class InIt, class OutIt>
inline range_result<OutIt> encode_range_input(const desc& image, InIt first, InIt last, OutIt out,
                                              std::uint64_t expected, std::integral_constant<int, 2>) {
    if (first == last) return range_result<OutIt>{error::wrong_size, 0, out};
    typedef range_writer_selector<OutIt> sel;
    typename sel::type w = sel::make(out);
    write_header(image, w);
    encode_state st;
    st.init();
    std::uint8_t frag[4] = {0, 0, 0, 0};
    unsigned flen = 0;
    std::uint64_t read = 0;
    while (first != last) {
        if (read == expected) return range_result<OutIt>{error::wrong_size, w.count, sel::pos(w)};
        const std::uint8_t b = static_cast<std::uint8_t>(*first);
        ++first;
        ++read;
        frag[flen++] = b;
        if (flen == static_cast<unsigned>(Channels)) {
            const pixel px = load_pixel<Channels>(frag);
            encode_one<Channels>(st, px, w);
            flen = 0;
        }
    }
    if (read != expected) return range_result<OutIt>{error::wrong_size, w.count, sel::pos(w)};
    write_trailer(st, w);
    return range_result<OutIt>{error::ok, w.count, sel::pos(w)};
}

template <int Channels, class InIt, class OutIt>
inline range_result<OutIt> encode_range_impl(const desc& image, InIt first, InIt last, OutIt out) {
    std::uint64_t expected;
    error e = pixel_bytes_of(image, expected);
    if (e != error::ok) return range_result<OutIt>{e, 0, out};
    return encode_range_input<Channels>(image, first, last, out, expected,
                                        typename input_kind<InIt>::type());
}

template <int OutCh, class Cursor, class OutIt>
inline range_result<OutIt> decode_range_content(Cursor& cur, OutIt out, std::uint64_t pixels,
                                                std::integral_constant<int, 0>) {
    ptr_writer po = {out, 0};
    const error e = decode_final_kernel<OutCh>(pixels, cur, po);
    return range_result<OutIt>{e, static_cast<std::uint64_t>(po.p - out), po.p};
}

template <int OutCh, class Cursor, class OutIt>
inline range_result<OutIt> decode_range_content(Cursor& cur, OutIt out, std::uint64_t pixels,
                                                std::integral_constant<int, 1>) {
    const OutIt start = out;
    iter_writer<OutIt> po = {out, 0};
    const error e = decode_final_kernel<OutCh>(pixels, cur, po);
    return range_result<OutIt>{e, static_cast<std::uint64_t>(po.it - start), po.it};
}

template <int OutCh, class Cursor, class OutIt>
inline range_result<OutIt> decode_range_content(Cursor& cur, OutIt out, std::uint64_t pixels,
                                                std::integral_constant<int, 2>) {
    typedef range_writer_selector<OutIt> sel;
    typename sel::type w = sel::make(out);
    decode_state st;
    st.init(pixels);
    const error e = decode_segment<OutCh>(st, cur, w, true);
    return range_result<OutIt>{e, w.count, sel::pos(w)};
}

template <class InIt, class OutIt>
inline range_result<OutIt> decode_range_impl(InIt first, InIt last, OutIt out, unsigned channels, desc* image) {
    typedef typename cursor_for<InIt>::type cursor_t;
    cursor_t cur = cursor_for<InIt>::make(first, last);
    std::uint8_t h[14];
    for (unsigned i = 0; i < 14; ++i) {
        if (cur.empty()) return range_result<OutIt>{error::truncated, 0, out};
        h[i] = cur.next();
    }
    desc tmp;
    error e = parse_header(h, tmp);
    if (e != error::ok) return range_result<OutIt>{e, 0, out};
    if (image != nullptr) *image = tmp;
    const unsigned out_ch = channels == 0 ? static_cast<unsigned>(tmp.channels) : channels;
    const std::uint64_t pixels =
        static_cast<std::uint64_t>(tmp.width) * static_cast<std::uint64_t>(tmp.height);
    std::uint64_t bytes;
    if (!mul_u64(pixels, static_cast<std::uint64_t>(out_ch), bytes)) {
        return range_result<OutIt>{error::size_overflow, 0, out};
    }
    (void)bytes;
    if (out_ch == 4) {
        return decode_range_content<4>(cur, out, pixels, typename range_output_kind<OutIt>::type());
    }
    return decode_range_content<3>(cur, out, pixels, typename range_output_kind<OutIt>::type());
}
struct raw_decode_result {
    error ec;
    std::uint64_t size;
};

QOIPP_DETAIL_NOINLINE inline raw_decode_result decode_ptr_to_raw(
    std::uint64_t pixels, unsigned out_ch, const std::uint8_t* first,
    const std::uint8_t* last, std::uint8_t* out) noexcept {
    pointer_cursor cur = {first, last};
    ptr_writer po = {out, 0};
    error e;
    if (out_ch == 4) {
        e = decode_final_kernel<4>(pixels, cur, po);
    } else {
        e = decode_final_kernel<3>(pixels, cur, po);
    }
    return raw_decode_result{e, static_cast<std::uint64_t>(po.p - out)};
}

template <class OutIt>
inline range_result<OutIt> decode_range_pointer_fast(const std::uint8_t* first, const std::uint8_t* last,
                                                     OutIt out, unsigned channels, desc* image) {
    if (static_cast<std::size_t>(last - first) < 14u) {
        return range_result<OutIt>{error::truncated, 0, out};
    }
    desc tmp;
    error e = parse_header(first, tmp);
    if (e != error::ok) return range_result<OutIt>{e, 0, out};
    if (image != nullptr) *image = tmp;
    const unsigned out_ch = channels == 0 ? static_cast<unsigned>(tmp.channels) : channels;
    const std::uint64_t pixels =
        static_cast<std::uint64_t>(tmp.width) * static_cast<std::uint64_t>(tmp.height);
    std::uint64_t bytes;
    if (!mul_u64(pixels, static_cast<std::uint64_t>(out_ch), bytes)) {
        return range_result<OutIt>{error::size_overflow, 0, out};
    }
    (void)bytes;
    const raw_decode_result dr = decode_ptr_to_raw(pixels, out_ch, first + 14, last, out);
    OutIt out_pos = out;
    if (dr.size != 0) out_pos = out + static_cast<std::ptrdiff_t>(dr.size);
    return range_result<OutIt>{dr.ec, dr.size, out_pos};
}

template <class InIt, class OutIt>
inline range_result<OutIt> decode_range_dispatch(InIt first, InIt last, OutIt out, unsigned channels, desc* image,
                                                  std::true_type) {
    return decode_range_pointer_fast<OutIt>(static_cast<const std::uint8_t*>(first),
                                            static_cast<const std::uint8_t*>(last), out, channels, image);
}

template <class InIt, class OutIt>
inline range_result<OutIt> decode_range_dispatch(InIt first, InIt last, OutIt out, unsigned channels, desc* image,
                                                  std::false_type) {
    return decode_range_impl(first, last, out, channels, image);
}
} // namespace detail

inline result encode_bound(const desc& image) noexcept {
    if (!detail::valid_desc(image)) return result{error::invalid_argument, 0};
    std::uint64_t bound;
    error e = detail::compute_bound(image, bound);
    if (e != error::ok) return result{e, 0};
    return result{error::ok, bound};
}

inline result decode_size(bytes_view encoded, unsigned channels = 0) noexcept {
    if (channels != 0 && channels != 3 && channels != 4) return result{error::invalid_argument, 0};
    if (encoded.data == nullptr && encoded.size != 0) return result{error::invalid_argument, 0};
    if (encoded.size < 14) return result{error::truncated, 0};
    desc tmp;
    error e = detail::parse_header(encoded.data, tmp);
    if (e != error::ok) return result{e, 0};
    const unsigned out_ch = channels == 0 ? static_cast<unsigned>(tmp.channels) : channels;
    const std::uint64_t pixels =
        static_cast<std::uint64_t>(tmp.width) * static_cast<std::uint64_t>(tmp.height);
    std::uint64_t out_bytes;
    if (!detail::mul_u64(pixels, static_cast<std::uint64_t>(out_ch), out_bytes)) {
        return result{error::size_overflow, 0};
    }
    return result{error::ok, out_bytes};
}

inline error peek_header(bytes_view encoded, desc& image) noexcept {
    if (encoded.data == nullptr && encoded.size != 0) return error::invalid_argument;
    if (encoded.size < 14) return error::truncated;
    desc tmp;
    error e = detail::parse_header(encoded.data, tmp);
    if (e != error::ok) return e;
    image = tmp;
    return error::ok;
}

inline result encode(const desc& image, bytes_view pixels, byte_buffer out) noexcept {
    if (!detail::valid_desc(image)) return result{error::invalid_argument, 0};
    if ((pixels.data == nullptr && pixels.size != 0) || (out.data == nullptr && out.size != 0)) {
        return result{error::invalid_argument, 0};
    }
    std::uint64_t bound;
    error e = detail::compute_bound(image, bound);
    if (e != error::ok) return result{e, 0};
    if (static_cast<std::uint64_t>(out.size) < bound) return result{error::buffer_too_small, 0};
    std::uint64_t expected;
    e = detail::pixel_bytes_of(image, expected);
    if (e != error::ok) return result{e, 0};
    if (static_cast<std::uint64_t>(pixels.size) != expected) return result{error::wrong_size, 0};
    if (image.channels == 4) return detail::encode_whole<4>(image, pixels.data, out.data);
    return detail::encode_whole<3>(image, pixels.data, out.data);
}

inline result decode(bytes_view encoded, desc& image, byte_buffer out, unsigned channels = 0) noexcept {
    if (channels != 0 && channels != 3 && channels != 4) return result{error::invalid_argument, 0};
    if (encoded.data == nullptr && encoded.size != 0) return result{error::invalid_argument, 0};
    if (out.data == nullptr && out.size != 0) return result{error::invalid_argument, 0};
    if (encoded.size < 14) return result{error::truncated, 0};
    desc tmp;
    error e = detail::parse_header(encoded.data, tmp);
    if (e != error::ok) return result{e, 0};
    image = tmp;
    const unsigned out_ch = channels == 0 ? static_cast<unsigned>(tmp.channels) : channels;
    const std::uint64_t pixels =
        static_cast<std::uint64_t>(tmp.width) * static_cast<std::uint64_t>(tmp.height);
    std::uint64_t out_bytes;
    if (!detail::mul_u64(pixels, static_cast<std::uint64_t>(out_ch), out_bytes)) {
        return result{error::size_overflow, 0};
    }
    if (static_cast<std::uint64_t>(out.size) < out_bytes) return result{error::buffer_too_small, 0};
    const detail::raw_decode_result dr = detail::decode_ptr_to_raw(
        pixels, out_ch, encoded.data + 14, encoded.data + encoded.size, out.data);
    return result{dr.ec, dr.size};
}

template <class InIt, class OutIt>
range_result<OutIt> encode_range(const desc& image, InIt first, InIt last, OutIt out) {
    static_assert(detail::is_input_byte_source<InIt>::value,
        "qoipp::encode_range: input must be a byte pointer or input iterator over std::uint8_t");
    static_assert(detail::is_output_byte_target<OutIt>::value,
        "qoipp::encode_range: output must be std::uint8_t* or an output iterator of std::uint8_t");
    if (!detail::valid_desc(image)) return range_result<OutIt>{error::invalid_argument, 0, out};
    std::uint64_t bound;
    error e = detail::compute_bound(image, bound);
    if (e != error::ok) return range_result<OutIt>{e, 0, out};
    if (image.channels == 4) return detail::encode_range_impl<4>(image, first, last, out);
    return detail::encode_range_impl<3>(image, first, last, out);
}

template <class InIt, class OutIt>
range_result<OutIt> decode_range(InIt first, InIt last, OutIt out,
                                unsigned channels = 0, desc* image = nullptr) {
    static_assert(detail::is_input_byte_source<InIt>::value,
        "qoipp::decode_range: input must be a byte pointer or input iterator over std::uint8_t");
    static_assert(detail::is_output_byte_target<OutIt>::value,
        "qoipp::decode_range: output must be std::uint8_t* or an output iterator of std::uint8_t");
    if (channels != 0 && channels != 3 && channels != 4) {
        return range_result<OutIt>{error::invalid_argument, 0, out};
    }
    return detail::decode_range_dispatch(first, last, out, channels, image,
        std::integral_constant<bool,
            detail::is_input_byte_pointer<InIt>::value && std::is_same<OutIt, std::uint8_t*>::value>());
}

template <class Sink>
class encoder {
    static_assert(detail::is_valid_sink<Sink>::value,
        "qoipp::encoder: Sink must provide bool write(const std::uint8_t*, std::size_t) noexcept");
    static_assert(std::is_move_constructible<Sink>::value,
        "qoipp::encoder: Sink must be move constructible");

private:
    enum class stream_state : std::uint8_t { active, finished, failed, moved };
    using writer_type = typename detail::sink_writer_for<Sink>::type;
    using encode_state = detail::encode_state;
    using pixel = detail::pixel;
    struct append_guard {
        encoder* self;
        std::uint64_t* count;
        bool armed;
        append_guard(encoder* s, std::uint64_t* c) noexcept : self(s), count(c), armed(true) {}
        ~append_guard() {
            if (armed) {
                self->state_ = stream_state::failed;
                self->first_error_ = error::caller_exception;
                self->output_written_ = *count;
            }
        }
        void disarm() noexcept { armed = false; }
        append_guard(const append_guard&) = delete;
        append_guard& operator=(const append_guard&) = delete;
    };
    struct direct_guard {
        encoder* self;
        std::uint64_t base;
        std::uint8_t* start;
        std::uint8_t** live;
        bool armed;
        direct_guard(encoder* s, std::uint64_t b, std::uint8_t* st, std::uint8_t** p) noexcept
            : self(s), base(b), start(st), live(p), armed(true) {}
        ~direct_guard() {
            if (armed) {
                const std::size_t delta = static_cast<std::size_t>(*live - start);
                if (delta != 0) detail::direct_sink_for<Sink>::advance(self->sink_, delta);
                self->output_written_ = base + static_cast<std::uint64_t>(delta);
                self->state_ = stream_state::failed;
                self->first_error_ = error::caller_exception;
            }
        }
        void disarm() noexcept { armed = false; }
        direct_guard(const direct_guard&) = delete;
        direct_guard& operator=(const direct_guard&) = delete;
    };

public:
    encoder(const encoder&) = delete;
    encoder& operator=(const encoder&) = delete;

    encoder(encoder&& other) noexcept(std::is_nothrow_move_constructible<Sink>::value)
        : sink_(std::move(other.sink_)) {
        copy_from(other);
        other.state_ = stream_state::moved;
    }

    encoder& operator=(encoder&& other) noexcept(std::is_nothrow_move_assignable<Sink>::value) {
        if (this != &other) {
            sink_ = std::move(other.sink_);
            copy_from(other);
            other.state_ = stream_state::moved;
        }
        return *this;
    }

    error status() const noexcept {
        if (state_ == stream_state::moved) return error::invalid_state;
        if (state_ == stream_state::failed) return first_error_;
        return error::ok;
    }

    error append(const std::uint8_t* data, std::size_t size) noexcept {
        if (state_ == stream_state::moved) return error::invalid_state;
        if (state_ == stream_state::finished) return error::invalid_state;
        if (state_ == stream_state::failed) return first_error_;
        if (size == 0) return error::ok;
        if (data == nullptr) return fail(error::invalid_argument);
        return append_active_ptr(data, size);
    }

    template <class InIt>
    error append(InIt first, InIt last) {
        static_assert(detail::is_input_byte_source<InIt>::value,
            "qoipp::encoder::append: input must be a byte pointer or input iterator over std::uint8_t");
        if (state_ == stream_state::moved) return error::invalid_state;
        if (state_ == stream_state::finished) return error::invalid_state;
        if (state_ == stream_state::failed) return first_error_;
        append_guard g(this, &output_written_);
        const error ec = append_dispatch(first, last, detail::is_input_byte_pointer<InIt>());
        g.disarm();
        return ec;
    }

    result end() noexcept {
        if (state_ == stream_state::moved) return result{error::invalid_state, 0};
        if (state_ == stream_state::finished) return finished_result_;
        if (state_ == stream_state::failed) return result{first_error_, output_written_};
        if (input_bytes_ != expected_bytes_) {
            state_ = stream_state::failed;
            first_error_ = error::wrong_size;
            return result{error::wrong_size, output_written_};
        }
        return end_finish(detail::is_direct_sink<Sink>());
    }

private:
    result end_finish(std::true_type) noexcept {
        if (direct_) {
            std::uint8_t* const start = detail::direct_sink_for<Sink>::tail(sink_);
            detail::ptr_writer out = {start, 0};
            detail::write_trailer(st_, out);
            const std::size_t delta = static_cast<std::size_t>(out.p - start);
            if (delta != 0) detail::direct_sink_for<Sink>::advance(sink_, delta);
            output_written_ += static_cast<std::uint64_t>(delta);
            state_ = stream_state::finished;
            finished_result_ = result{error::ok, output_written_};
            return finished_result_;
        }
        return end_finish_writer();
    }

    result end_finish(std::false_type) noexcept {
        return end_finish_writer();
    }

    result end_finish_writer() noexcept {
        writer_type w = make_writer(output_written_);
        const bool ok = detail::write_trailer(st_, w);
        output_written_ = w.count;
        if (!ok) {
            state_ = stream_state::failed;
            first_error_ = error::sink_error;
            return result{error::sink_error, output_written_};
        }
        state_ = stream_state::finished;
        finished_result_ = result{error::ok, output_written_};
        return finished_result_;
    }

    friend struct detail::stream_access;

    encoder(const desc& image_spec, Sink&& sink) : sink_(std::move(sink)) {
        st_.init();
        if (!detail::valid_desc(image_spec)) {
            state_ = stream_state::failed;
            first_error_ = error::invalid_argument;
            return;
        }
        std::uint64_t bound;
        error e = detail::compute_bound(image_spec, bound);
        if (e != error::ok) {
            state_ = stream_state::failed;
            first_error_ = e;
            return;
        }
        direct_ = detail::direct_sink_for<Sink>::available(sink_, bound);
        channels_ = static_cast<unsigned>(image_spec.channels);
        expected_bytes_ = static_cast<std::uint64_t>(image_spec.width) *
                          static_cast<std::uint64_t>(image_spec.height) *
                          static_cast<std::uint64_t>(image_spec.channels);
        writer_type w = make_writer(0);
        if (!detail::write_header(image_spec, w)) {
            output_written_ = w.count;
            state_ = stream_state::failed;
            first_error_ = error::sink_error;
            return;
        }
        output_written_ = w.count;
    }

    void copy_from(const encoder& other) noexcept {
        state_ = other.state_;
        first_error_ = other.first_error_;
        finished_result_ = other.finished_result_;
        output_written_ = other.output_written_;
        expected_bytes_ = other.expected_bytes_;
        input_bytes_ = other.input_bytes_;
        frag_len_ = other.frag_len_;
        channels_ = other.channels_;
        direct_ = other.direct_;
        for (int i = 0; i < 4; ++i) frag_[i] = other.frag_[i];
        st_ = other.st_;
    }

    writer_type make_writer(std::uint64_t initial) noexcept {
        return detail::sink_writer_for<Sink>::make(sink_, initial);
    }

    error fail(error e) noexcept {
        state_ = stream_state::failed;
        first_error_ = e;
        return e;
    }

    error append_active_ptr(const std::uint8_t* data, std::size_t size) noexcept {
        return append_active_ptr_dispatch(data, size, detail::is_direct_sink<Sink>());
    }

    error append_active_ptr_dispatch(const std::uint8_t* data, std::size_t size, std::true_type) noexcept {
        if (direct_) return append_active_ptr_direct(data, size);
        return append_active_ptr_writer(data, size);
    }

    error append_active_ptr_dispatch(const std::uint8_t* data, std::size_t size, std::false_type) noexcept {
        return append_active_ptr_writer(data, size);
    }

    error append_active_ptr_writer(const std::uint8_t* data, std::size_t size) noexcept {
        writer_type w = make_writer(output_written_);
        const error ec = append_ptr_impl(data, size, w);
        output_written_ = w.count;
        if (ec != error::ok) {
            state_ = stream_state::failed;
            first_error_ = ec;
        }
        return ec;
    }

    error append_active_ptr_direct(const std::uint8_t* data, std::size_t size) noexcept {
        if (static_cast<std::uint64_t>(size) > expected_bytes_ - input_bytes_) {
            return fail(error::wrong_size);
        }
        if (channels_ == 4) return append_ptr_direct<4>(data, size);
        return append_ptr_direct<3>(data, size);
    }

    template <int Channels>
    error append_ptr_direct(const std::uint8_t* data, std::size_t size) noexcept {
        std::uint8_t* const start = detail::direct_sink_for<Sink>::tail(sink_);
        detail::ptr_writer out = {start, 0};
        encode_state st = st_;
        std::uint8_t frag[4] = {0, 0, 0, 0};
        detail::copy_frag(frag, frag_, frag_len_);
        unsigned flen = frag_len_;
        const std::uint8_t* p = data;
        const std::uint8_t* const end = data + size;
        if (flen > 0) {
            while (flen < static_cast<unsigned>(Channels) && p != end) frag[flen++] = *p++;
            if (flen < static_cast<unsigned>(Channels)) {
                detail::copy_frag(frag_, frag, flen);
                frag_len_ = static_cast<std::uint8_t>(flen);
                input_bytes_ += static_cast<std::uint64_t>(size);
                return error::ok;
            }
            const pixel px = detail::load_pixel<Channels>(frag);
            detail::encode_one<Channels>(st, px, out);
            flen = 0;
        }
        const std::size_t rem = static_cast<std::size_t>(end - p);
        const std::size_t npix = rem / static_cast<std::size_t>(Channels);
        detail::encode_ptr_to_raw<Channels>(st, p, npix, out.p);
        while (p != end) frag[flen++] = *p++;
        st_ = st;
        detail::copy_frag(frag_, frag, flen);
        frag_len_ = static_cast<std::uint8_t>(flen);
        input_bytes_ += static_cast<std::uint64_t>(size);
        const std::size_t delta = static_cast<std::size_t>(out.p - start);
        if (delta != 0) detail::direct_sink_for<Sink>::advance(sink_, delta);
        output_written_ += static_cast<std::uint64_t>(delta);
        return error::ok;
    }

    error append_ptr_impl(const std::uint8_t* data, std::size_t size, writer_type& w) noexcept {
        if (channels_ == 4) return append_ptr_pixels<4>(data, size, w);
        return append_ptr_pixels<3>(data, size, w);
    }

    template <int Channels>
    error append_ptr_pixels(const std::uint8_t* data, std::size_t size, writer_type& w) noexcept {
        if (static_cast<std::uint64_t>(size) > expected_bytes_ - input_bytes_) {
            return error::wrong_size;
        }
        encode_state st = st_;
        std::uint8_t frag[4] = {0, 0, 0, 0};
        detail::copy_frag(frag, frag_, frag_len_);
        unsigned flen = frag_len_;
        const std::uint8_t* p = data;
        const std::uint8_t* const end = data + size;
        if (flen > 0) {
            while (flen < static_cast<unsigned>(Channels) && p != end) {
                frag[flen++] = *p++;
            }
            if (flen < static_cast<unsigned>(Channels)) {
                detail::copy_frag(frag_, frag, flen);
                frag_len_ = static_cast<std::uint8_t>(flen);
                input_bytes_ += static_cast<std::uint64_t>(size);
                return error::ok;
            }
            const pixel px = detail::load_pixel<Channels>(frag);
            if (!detail::encode_one<Channels>(st, px, w)) return error::sink_error;
            flen = 0;
        }
        const std::size_t rem = static_cast<std::size_t>(end - p);
        const std::size_t npix = rem / static_cast<std::size_t>(Channels);
        if (!detail::encode_ptr_pixels<Channels>(st, p, npix, w)) return error::sink_error;
        p += npix * Channels;
        while (p != end) frag[flen++] = *p++;
        st_ = st;
        detail::copy_frag(frag_, frag, flen);
        frag_len_ = static_cast<std::uint8_t>(flen);
        input_bytes_ += static_cast<std::uint64_t>(size);
        return error::ok;
    }

    template <class InIt>
    error append_dispatch(InIt first, InIt last, std::true_type) noexcept {
        if (first == last) return error::ok;
        const std::uint8_t* b = first;
        const std::uint8_t* e = last;
        if (b == nullptr) return fail(error::invalid_argument);
        const std::ptrdiff_t n = e - b;
        if (n <= 0) {
            if (n == 0) return error::ok;
            return fail(error::invalid_argument);
        }
        return append_active_ptr(b, static_cast<std::size_t>(n));
    }

    template <class InIt>
    error append_dispatch(InIt first, InIt last, std::false_type) {
        return append_iter_dispatch(first, last, detail::is_direct_sink<Sink>());
    }

    template <class InIt>
    error append_iter_dispatch(InIt first, InIt last, std::true_type) {
        return append_iter_ra_dispatch(first, last,
            std::integral_constant<bool, detail::is_random_access_iterator<InIt>::value>());
    }

    template <class InIt>
    error append_iter_dispatch(InIt first, InIt last, std::false_type) {
        return append_iter_writer(first, last);
    }

    template <class InIt>
    error append_iter_ra_dispatch(InIt first, InIt last, std::true_type) {
        if (direct_) return append_iter_direct(first, last);
        return append_iter_writer(first, last);
    }

    template <class InIt>
    error append_iter_ra_dispatch(InIt first, InIt last, std::false_type) {
        return append_iter_writer(first, last);
    }

    template <class InIt>
    error append_iter_writer(InIt first, InIt last) {
        writer_type w = make_writer(output_written_);
        append_guard g(this, &w.count);
        const error ec = append_iter_impl(first, last, w);
        output_written_ = w.count;
        if (ec != error::ok) {
            state_ = stream_state::failed;
            first_error_ = ec;
        }
        g.disarm();
        return ec;
    }

    template <class InIt>
    QOIPP_DETAIL_FORCE_INLINE error append_iter_direct(InIt first, InIt last) {
        std::uint8_t* const start = detail::direct_sink_for<Sink>::tail(sink_);
        detail::ptr_writer out = {start, 0};
        direct_guard g(this, output_written_, start, &out.p);
        if (first == last) {
            g.disarm();
            return error::ok;
        }
        const std::uint64_t n = static_cast<std::uint64_t>(last - first);
        if (n > expected_bytes_ - input_bytes_) {
            g.disarm();
            return fail(error::wrong_size);
        }
        if (channels_ == 4) append_iter_direct_impl<4>(first, n, out);
        else append_iter_direct_impl<3>(first, n, out);
        const std::size_t delta = static_cast<std::size_t>(out.p - start);
        if (delta != 0) {
            detail::direct_sink_for<Sink>::advance(sink_, delta);
            output_written_ += static_cast<std::uint64_t>(delta);
        }
        g.disarm();
        return error::ok;
    }

    template <int Channels, class InIt>
    QOIPP_DETAIL_FORCE_INLINE void append_iter_direct_impl(InIt first, std::uint64_t n, detail::ptr_writer& out) {
        encode_state st = st_;
        std::uint8_t frag[4] = {0, 0, 0, 0};
        detail::copy_frag(frag, frag_, frag_len_);
        unsigned flen = frag_len_;
        std::uint64_t remaining = n;
        if (flen > 0) {
            while (flen < static_cast<unsigned>(Channels) && remaining > 0) {
                frag[flen++] = static_cast<std::uint8_t>(*first);
                ++first;
                --remaining;
            }
            if (flen < static_cast<unsigned>(Channels)) {
                detail::copy_frag(frag_, frag, flen);
                frag_len_ = static_cast<std::uint8_t>(flen);
                input_bytes_ += n;
                return;
            }
            const pixel px = detail::load_pixel<Channels>(frag);
            detail::encode_one<Channels>(st, px, out);
            flen = 0;
        }
        const std::uint64_t npix = remaining / static_cast<std::uint64_t>(Channels);
        detail::iter_encode_input<Channels, InIt> in = {first};
        detail::encode_kernel<Channels>(st, in, npix, out);
        first = in.it;
        const unsigned tail = static_cast<unsigned>(remaining % static_cast<std::uint64_t>(Channels));
        for (unsigned i = 0; i < tail; ++i) {
            frag[flen++] = static_cast<std::uint8_t>(*first);
            ++first;
        }
        st_ = st;
        detail::copy_frag(frag_, frag, flen);
        frag_len_ = static_cast<std::uint8_t>(flen);
        input_bytes_ += n;
    }

    template <class InIt>
    error append_iter_impl(InIt first, InIt last, writer_type& w) {
        if (channels_ == 4) return append_iter_pixels<4>(first, last, w);
        return append_iter_pixels<3>(first, last, w);
    }

    template <int Channels, class InIt>
    error append_iter_pixels(InIt first, InIt last, writer_type& w) {
        return append_iter_tag<Channels>(first, last, w,
            std::integral_constant<bool, detail::is_random_access_iterator<InIt>::value>());
    }

    template <int Channels, class InIt>
    error append_iter_tag(InIt first, InIt last, writer_type& w, std::true_type) {
        if (first == last) return error::ok;
        const std::uint64_t n = static_cast<std::uint64_t>(last - first);
        if (n > expected_bytes_ - input_bytes_) return error::wrong_size;
        encode_state st = st_;
        std::uint8_t frag[4] = {0, 0, 0, 0};
        detail::copy_frag(frag, frag_, frag_len_);
        unsigned flen = frag_len_;
        std::uint64_t remaining = n;
        if (flen > 0) {
            while (flen < static_cast<unsigned>(Channels) && remaining > 0) {
                frag[flen++] = static_cast<std::uint8_t>(*first);
                ++first;
                --remaining;
            }
            if (flen < static_cast<unsigned>(Channels)) {
                detail::copy_frag(frag_, frag, flen);
                frag_len_ = static_cast<std::uint8_t>(flen);
                input_bytes_ += n;
                return error::ok;
            }
            const pixel px = detail::load_pixel<Channels>(frag);
            if (!detail::encode_one<Channels>(st, px, w)) return error::sink_error;
            flen = 0;
        }
        const std::uint64_t npix = remaining / static_cast<std::uint64_t>(Channels);
        for (std::uint64_t i = 0; i < npix; ++i) {
            const pixel px = detail::load_pixel_iter<Channels>(first);
            if (!detail::encode_one<Channels>(st, px, w)) return error::sink_error;
        }
        const unsigned tail = static_cast<unsigned>(remaining % static_cast<std::uint64_t>(Channels));
        for (unsigned i = 0; i < tail; ++i) {
            frag[flen++] = static_cast<std::uint8_t>(*first);
            ++first;
        }
        st_ = st;
        detail::copy_frag(frag_, frag, flen);
        frag_len_ = static_cast<std::uint8_t>(flen);
        input_bytes_ += n;
        return error::ok;
    }

    template <int Channels, class InIt>
    error append_iter_tag(InIt first, InIt last, writer_type& w, std::false_type) {
        if (first == last) return error::ok;
        encode_state st = st_;
        std::uint8_t frag[4] = {0, 0, 0, 0};
        detail::copy_frag(frag, frag_, frag_len_);
        unsigned flen = frag_len_;
        std::uint64_t accepted = input_bytes_;
        while (first != last) {
            if (accepted == expected_bytes_) return error::wrong_size;
            const std::uint8_t b = static_cast<std::uint8_t>(*first);
            ++first;
            ++accepted;
            frag[flen++] = b;
            if (flen == static_cast<unsigned>(Channels)) {
                const pixel px = detail::load_pixel<Channels>(frag);
                if (!detail::encode_one<Channels>(st, px, w)) return error::sink_error;
                flen = 0;
            }
        }
        st_ = st;
        detail::copy_frag(frag_, frag, flen);
        frag_len_ = static_cast<std::uint8_t>(flen);
        input_bytes_ = accepted;
        return error::ok;
    }

    Sink sink_;
    stream_state state_ = stream_state::active;
    error first_error_ = error::ok;
    result finished_result_{error::ok, 0};
    std::uint64_t output_written_ = 0;
    std::uint64_t expected_bytes_ = 0;
    std::uint64_t input_bytes_ = 0;
    std::uint8_t frag_[4] = {0, 0, 0, 0};
    std::uint8_t frag_len_ = 0;
    unsigned channels_ = 0;
    bool direct_ = false;
    encode_state st_;
};

template <class Sink>
class decoder {
    static_assert(detail::is_valid_sink<Sink>::value,
        "qoipp::decoder: Sink must provide bool write(const std::uint8_t*, std::size_t) noexcept");
    static_assert(std::is_move_constructible<Sink>::value,
        "qoipp::decoder: Sink must be move constructible");

private:
    enum class stream_state : std::uint8_t { active, finished, failed, moved };
    using writer_type = typename detail::sink_writer_for<Sink>::type;
    using decode_state = detail::decode_state;
    struct append_guard {
        decoder* self;
        std::uint64_t* count;
        bool armed;
        append_guard(decoder* s, std::uint64_t* c) noexcept : self(s), count(c), armed(true) {}
        ~append_guard() {
            if (armed) {
                self->state_ = stream_state::failed;
                self->first_error_ = error::caller_exception;
                self->output_written_ = *count;
            }
        }
        void disarm() noexcept { armed = false; }
        append_guard(const append_guard&) = delete;
        append_guard& operator=(const append_guard&) = delete;
    };
    struct direct_guard {
        decoder* self;
        std::uint64_t base;
        std::uint8_t* start;
        std::uint8_t** live;
        bool armed;
        direct_guard(decoder* s, std::uint64_t b, std::uint8_t* st, std::uint8_t** p) noexcept
            : self(s), base(b), start(st), live(p), armed(true) {}
        ~direct_guard() {
            if (armed) {
                const std::size_t delta = static_cast<std::size_t>(*live - start);
                if (delta != 0) detail::direct_sink_for<Sink>::advance(self->sink_, delta);
                self->output_written_ = base + static_cast<std::uint64_t>(delta);
                self->state_ = stream_state::failed;
                self->first_error_ = error::caller_exception;
            }
        }
        void disarm() noexcept { armed = false; }
        direct_guard(const direct_guard&) = delete;
        direct_guard& operator=(const direct_guard&) = delete;
    };

public:
    decoder(const decoder&) = delete;
    decoder& operator=(const decoder&) = delete;

    decoder(decoder&& other) noexcept(std::is_nothrow_move_constructible<Sink>::value)
        : sink_(std::move(other.sink_)) {
        copy_from(other);
        other.state_ = stream_state::moved;
    }

    decoder& operator=(decoder&& other) noexcept(std::is_nothrow_move_assignable<Sink>::value) {
        if (this != &other) {
            sink_ = std::move(other.sink_);
            copy_from(other);
            other.state_ = stream_state::moved;
        }
        return *this;
    }

    error status() const noexcept {
        if (state_ == stream_state::moved) return error::invalid_state;
        if (state_ == stream_state::failed) return first_error_;
        return error::ok;
    }

    error append(const std::uint8_t* data, std::size_t size) noexcept {
        if (state_ == stream_state::moved) return error::invalid_state;
        if (state_ == stream_state::finished) return error::invalid_state;
        if (state_ == stream_state::failed) return first_error_;
        if (size == 0) return error::ok;
        if (data == nullptr) return fail(error::invalid_argument);
        return append_active_ptr(data, size);
    }

    template <class InIt>
    error append(InIt first, InIt last) {
        static_assert(detail::is_input_byte_source<InIt>::value,
            "qoipp::decoder::append: input must be a byte pointer or input iterator over std::uint8_t");
        if (state_ == stream_state::moved) return error::invalid_state;
        if (state_ == stream_state::finished) return error::invalid_state;
        if (state_ == stream_state::failed) return first_error_;
        append_guard g(this, &output_written_);
        const error ec = append_dispatch(first, last, detail::is_input_byte_pointer<InIt>());
        g.disarm();
        return ec;
    }

    result end() noexcept {
        if (state_ == stream_state::moved) return result{error::invalid_state, 0};
        if (state_ == stream_state::finished) return finished_result_;
        if (state_ == stream_state::failed) return result{first_error_, output_written_};
        if (!header_parsed_) {
            state_ = stream_state::failed;
            first_error_ = error::truncated;
            return result{error::truncated, output_written_};
        }
        if (st_.progress.pixels_left != 0 || st_.buffer.frag_len != 0 || st_.buffer.pad_pos != 8u) {
            state_ = stream_state::failed;
            first_error_ = error::truncated;
            return result{error::truncated, output_written_};
        }
        state_ = stream_state::finished;
        finished_result_ = result{error::ok, output_written_};
        return finished_result_;
    }

    const desc* image_desc() const noexcept {
        if (state_ == stream_state::moved) return nullptr;
        return header_parsed_ ? &image_ : nullptr;
    }

private:
    friend struct detail::stream_access;

    decoder(Sink&& pixel_sink, unsigned channels) : sink_(std::move(pixel_sink)) {
        st_.init(0);
        requested_channels_ = channels;
        if (channels != 0 && channels != 3 && channels != 4) {
            state_ = stream_state::failed;
            first_error_ = error::invalid_argument;
        }
    }

    void copy_from(const decoder& other) noexcept {
        state_ = other.state_;
        first_error_ = other.first_error_;
        finished_result_ = other.finished_result_;
        output_written_ = other.output_written_;
        requested_channels_ = other.requested_channels_;
        out_channels_ = other.out_channels_;
        for (int i = 0; i < 14; ++i) header_[i] = other.header_[i];
        header_len_ = other.header_len_;
        header_parsed_ = other.header_parsed_;
        image_ = other.image_;
        total_pixels_ = other.total_pixels_;
        direct_ = other.direct_;
        st_ = other.st_;
    }

    writer_type make_writer(std::uint64_t initial) noexcept {
        return detail::sink_writer_for<Sink>::make(sink_, initial);
    }

    error fail(error e) noexcept {
        state_ = stream_state::failed;
        first_error_ = e;
        return e;
    }

    error resolve_header() noexcept {
        desc tmp;
        error e = detail::parse_header(header_, tmp);
        if (e != error::ok) return e;
        image_ = tmp;
        header_parsed_ = true;
        const unsigned ch = requested_channels_ == 0 ? static_cast<unsigned>(tmp.channels)
                                                      : requested_channels_;
        const std::uint64_t pixels =
            static_cast<std::uint64_t>(tmp.width) * static_cast<std::uint64_t>(tmp.height);
        std::uint64_t bytes;
        if (!detail::mul_u64(pixels, static_cast<std::uint64_t>(ch), bytes)) {
            return error::size_overflow;
        }
        direct_ = detail::direct_sink_for<Sink>::available(sink_, bytes);
        out_channels_ = ch;
        total_pixels_ = pixels;
        st_.init(pixels);
        return error::ok;
    }

    error append_active_ptr(const std::uint8_t* data, std::size_t size) noexcept {
        writer_type w = make_writer(output_written_);
        const error ec = append_ptr_impl(data, size, w);
        output_written_ = w.count;
        if (ec != error::ok) {
            state_ = stream_state::failed;
            first_error_ = ec;
        }
        return ec;
    }

    error append_ptr_impl(const std::uint8_t* data, std::size_t size, writer_type& w) noexcept {
        const std::uint8_t* p = data;
        const std::uint8_t* const end = data + size;
        if (!header_parsed_) {
            while (header_len_ < 14 && p != end) header_[header_len_++] = *p++;
            if (header_len_ < 14) return error::ok;
            error e = resolve_header();
            if (e != error::ok) return e;
        }
        if (p == end) return error::ok;
        return append_ptr_content(p, end, w, detail::is_direct_sink<Sink>());
    }

    error append_ptr_content(const std::uint8_t* p, const std::uint8_t* end, writer_type& w,
                             std::true_type) noexcept {
        if (direct_) {
            std::uint8_t* const start = detail::direct_sink_for<Sink>::tail(sink_);
            detail::ptr_writer po = {start, 0};
            detail::pointer_cursor cur = {p, end};
            error e;
            if (out_channels_ == 4) e = detail::decode_stream_kernel<4>(st_, cur, po);
            else e = detail::decode_stream_kernel<3>(st_, cur, po);
            const std::size_t delta = static_cast<std::size_t>(po.p - start);
            if (delta != 0) {
                detail::direct_sink_for<Sink>::advance(sink_, delta);
                output_written_ += static_cast<std::uint64_t>(delta);
                w.count += static_cast<std::uint64_t>(delta);
            }
            return e;
        }
        return append_ptr_writer(p, end, w);
    }

    error append_ptr_content(const std::uint8_t* p, const std::uint8_t* end, writer_type& w,
                             std::false_type) noexcept {
        return append_ptr_writer(p, end, w);
    }

    error append_ptr_writer(const std::uint8_t* p, const std::uint8_t* end, writer_type& w) noexcept {
        decode_state st = st_;
        detail::pointer_cursor cur = {p, end};
        const error e = out_channels_ == 4 ? detail::decode_segment<4>(st, cur, w, false)
                                           : detail::decode_segment<3>(st, cur, w, false);
        if (e != error::ok) return e;
        st_ = st;
        return error::ok;
    }

    template <class InIt>
    error append_dispatch(InIt first, InIt last, std::true_type) noexcept {
        if (first == last) return error::ok;
        const std::uint8_t* b = first;
        const std::uint8_t* e = last;
        if (b == nullptr) return fail(error::invalid_argument);
        const std::ptrdiff_t n = e - b;
        if (n <= 0) {
            if (n == 0) return error::ok;
            return fail(error::invalid_argument);
        }
        return append_active_ptr(b, static_cast<std::size_t>(n));
    }

    template <class InIt>
    error append_dispatch(InIt first, InIt last, std::false_type) {
        if (!header_parsed_) {
            writer_type w = make_writer(output_written_);
            append_guard g(this, &w.count);
            const error ec = consume_header_iter(first, last);
            if (ec != error::ok) {
                state_ = stream_state::failed;
                first_error_ = ec;
                output_written_ = w.count;
                g.disarm();
                return ec;
            }
            const bool parsed = header_parsed_;
            output_written_ = w.count;
            g.disarm();
            if (!parsed) return error::ok;
        }
        return append_iter_after_header(first, last, detail::is_direct_sink<Sink>());
    }

    template <class InIt>
    error append_iter_after_header(InIt first, InIt last, std::true_type) {
        if (direct_) return append_iter_direct(first, last);
        return append_iter_writer_guard(first, last);
    }

    template <class InIt>
    error append_iter_after_header(InIt first, InIt last, std::false_type) {
        return append_iter_writer_guard(first, last);
    }

    template <class InIt>
    error append_iter_writer_guard(InIt first, InIt last) {
        writer_type w = make_writer(output_written_);
        append_guard g(this, &w.count);
        const error ec = append_iter_writer_after_header(first, last, w);
        output_written_ = w.count;
        if (ec != error::ok) {
            state_ = stream_state::failed;
            first_error_ = ec;
        }
        g.disarm();
        return ec;
    }

    template <class InIt>
    error consume_header_iter(InIt& first, InIt last) {
        while (header_len_ < 14 && first != last) {
            header_[header_len_++] = static_cast<std::uint8_t>(*first);
            ++first;
        }
        if (header_len_ < 14) return error::ok;
        return resolve_header();
    }

    template <class InIt>
    error append_iter_writer_after_header(InIt first, InIt last, writer_type& w) {
        if (first == last) return error::ok;
        if (out_channels_ == 4) return append_iter_pixels<4>(first, last, w);
        return append_iter_pixels<3>(first, last, w);
    }

    template <class InIt>
    QOIPP_DETAIL_FORCE_INLINE error append_iter_direct(InIt first, InIt last) {
        std::uint8_t* const start = detail::direct_sink_for<Sink>::tail(sink_);
        detail::ptr_writer po = {start, 0};
        direct_guard g(this, output_written_, start, &po.p);
        typedef detail::iterator_cursor<InIt, detail::is_random_access_iterator<InIt>::value> cursor_t;
        cursor_t cur = {first, last};
        error e;
        if (out_channels_ == 4) e = detail::decode_stream_kernel<4>(st_, cur, po);
        else e = detail::decode_stream_kernel<3>(st_, cur, po);
        const std::size_t delta = static_cast<std::size_t>(po.p - start);
        if (delta != 0) {
            detail::direct_sink_for<Sink>::advance(sink_, delta);
            output_written_ += static_cast<std::uint64_t>(delta);
        }
        if (e != error::ok) {
            state_ = stream_state::failed;
            first_error_ = e;
            g.disarm();
            return e;
        }
        g.disarm();
        return error::ok;
    }

    template <int Channels, class InIt>
    error append_iter_pixels(InIt first, InIt last, writer_type& w) {
        typedef detail::iterator_cursor<InIt, detail::is_random_access_iterator<InIt>::value> cursor_t;
        cursor_t cur = {first, last};
        decode_state st = st_;
        error e = detail::decode_segment<Channels>(st, cur, w, false);
        if (e != error::ok) return e;
        st_ = st;
        return error::ok;
    }

    Sink sink_;
    stream_state state_ = stream_state::active;
    error first_error_ = error::ok;
    result finished_result_{error::ok, 0};
    std::uint64_t output_written_ = 0;
    unsigned requested_channels_ = 0;
    unsigned out_channels_ = 0;
    std::uint8_t header_[14] = {};
    std::uint8_t header_len_ = 0;
    bool header_parsed_ = false;
    desc image_{0, 0, 0, 0};
    std::uint64_t total_pixels_ = 0;
    bool direct_ = false;
    decode_state st_;
};

namespace detail {
struct stream_access {
    template <class Sink>
    static encoder<Sink> make_encoder(const desc& image, Sink&& sink) {
        return encoder<Sink>(image, std::move(sink));
    }
    template <class Sink>
    static decoder<Sink> make_decoder(Sink&& sink, unsigned channels) {
        return decoder<Sink>(std::move(sink), channels);
    }
};
} // namespace detail

template <class Sink>
inline encoder<Sink> encode_begin(const desc& image, Sink sink) {
    return detail::stream_access::make_encoder(image, std::move(sink));
}

template <class Sink>
inline decoder<Sink> decode_begin(Sink pixel_sink, unsigned channels = 0) {
    return detail::stream_access::make_decoder(std::move(pixel_sink), channels);
}

} // namespace qoipp

#undef QOIPP_DETAIL_FORCE_INLINE
#undef QOIPP_DETAIL_NOINLINE

#endif // QOIPP_HPP
