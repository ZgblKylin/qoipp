#ifndef QOYPP_INL_HPP
#define QOYPP_INL_HPP

#include "qoypp.hpp"

#include <cstddef>
#include <cstring>
#include <iterator>
#include <limits>
#include <type_traits>
#include <utility>

#if defined(_MSC_VER)
#define QOYPP_DETAIL_FORCE_INLINE __forceinline
#elif defined(__GNUC__) || defined(__clang__)
#define QOYPP_DETAIL_FORCE_INLINE inline __attribute__((always_inline))
#else
#define QOYPP_DETAIL_FORCE_INLINE inline
#endif

#if defined(_MSC_VER)
#define QOYPP_DETAIL_NOINLINE __declspec(noinline)
#elif defined(__GNUC__) || defined(__clang__)
#define QOYPP_DETAIL_NOINLINE __attribute__((noinline))
#else
#define QOYPP_DETAIL_NOINLINE
#endif

namespace qoypp {
namespace detail {

struct buffer_sink_access {
    static std::uint8_t* tail(buffer_sink& s) noexcept { return s.data_ + s.pos_; }
    static std::size_t remaining(const buffer_sink& s) noexcept { return s.size_ - s.pos_; }
    static void advance(buffer_sink& s, std::size_t n) noexcept { s.pos_ += n; }
    static bool has_buffer(const buffer_sink& s) noexcept { return s.data_ != nullptr; }
};

template <class...> struct make_void { using type = void; };
template <class... Ts> using void_t = typename make_void<Ts...>::type;

inline bool is_supported_format(std::uint8_t f) noexcept {
    return f == yuv420p || f == yuva420p || f == nv12;
}

inline bool valid_desc(const desc& d) noexcept {
    return d.width != 0 && d.height != 0 && is_supported_format(d.format) && d.colorspace <= 1;
}

inline bool mul_u64(std::uint64_t a, std::uint64_t b, std::uint64_t& out) noexcept {
    if (a != 0 && b > (std::numeric_limits<std::uint64_t>::max)() / a) return false;
    out = a * b;
    return true;
}

inline bool add_u64(std::uint64_t a, std::uint64_t b, std::uint64_t& out) noexcept {
    if (b > (std::numeric_limits<std::uint64_t>::max)() - a) return false;
    out = a + b;
    return true;
}

struct geometry {
    std::uint64_t width;
    std::uint64_t height;
    std::uint64_t cw;
    std::uint64_t ch;
    std::uint64_t total_blocks;
};

inline bool make_geometry(std::uint32_t width, std::uint32_t height, geometry& g) noexcept {
    const std::uint64_t w = width;
    const std::uint64_t h = height;
    const std::uint64_t cw = (w + 1u) / 2u;
    const std::uint64_t ch = (h + 1u) / 2u;
    std::uint64_t blocks;
    if (!mul_u64(cw, ch, blocks)) return false;
    g.width = w;
    g.height = h;
    g.cw = cw;
    g.ch = ch;
    g.total_blocks = blocks;
    return true;
}

struct plane_sizes {
    std::uint64_t y;
    std::uint64_t u;
    std::uint64_t v;
    std::uint64_t a;
    std::uint64_t uv;
    std::uint64_t total;
};

inline bool compute_plane_sizes(const geometry& g, std::uint8_t fmt, plane_sizes& s) noexcept {
    std::uint64_t wh;
    std::uint64_t cwch;
    std::uint64_t uv;
    if (!mul_u64(g.width, g.height, wh)) return false;
    if (!mul_u64(g.cw, g.ch, cwch)) return false;
    if (!mul_u64(cwch, 2u, uv)) return false;
    s.y = s.u = s.v = s.a = s.uv = s.total = 0;
    if (fmt == yuv420p || fmt == nv12) {
        s.y = wh;
        if (fmt == nv12) {
            s.uv = uv;
            std::uint64_t t;
            if (!add_u64(s.y, s.uv, t)) return false;
            s.total = t;
        } else {
            s.u = cwch;
            s.v = cwch;
            std::uint64_t t;
            if (!add_u64(wh, cwch, t)) return false;
            if (!add_u64(t, cwch, t)) return false;
            s.total = t;
        }
        return true;
    }
    if (fmt == yuva420p) {
        s.y = wh;
        s.a = wh;
        s.u = cwch;
        s.v = cwch;
        std::uint64_t t;
        if (!add_u64(wh, cwch, t)) return false;
        if (!add_u64(t, cwch, t)) return false;
        if (!add_u64(t, wh, t)) return false;
        s.total = t;
        return true;
    }
    return false;
}

inline std::uint32_t read_be32(const std::uint8_t* p) noexcept {
    return (static_cast<std::uint32_t>(p[0]) << 24) |
           (static_cast<std::uint32_t>(p[1]) << 16) |
           (static_cast<std::uint32_t>(p[2]) << 8) |
           static_cast<std::uint32_t>(p[3]);
}

inline void write_be32(std::uint8_t* p, std::uint32_t v) noexcept {
    p[0] = static_cast<std::uint8_t>(v >> 24);
    p[1] = static_cast<std::uint8_t>(v >> 16);
    p[2] = static_cast<std::uint8_t>(v >> 8);
    p[3] = static_cast<std::uint8_t>(v);
}

inline std::uint8_t header_channels(const desc& d) noexcept {
    return d.format == yuva420p ? static_cast<std::uint8_t>(4) : static_cast<std::uint8_t>(3);
}

inline void pack_header(const desc& d, std::uint8_t* h) noexcept {
    h[0] = static_cast<std::uint8_t>('q');
    h[1] = static_cast<std::uint8_t>('o');
    h[2] = static_cast<std::uint8_t>('y');
    h[3] = static_cast<std::uint8_t>('f');
    write_be32(h + 4, d.width);
    write_be32(h + 8, d.height);
    h[12] = header_channels(d);
    h[13] = d.colorspace;
}

inline error parse_header(const std::uint8_t* h, desc& out) noexcept {
    if (h[0] != static_cast<std::uint8_t>('q') || h[1] != static_cast<std::uint8_t>('o') ||
        h[2] != static_cast<std::uint8_t>('y') || h[3] != static_cast<std::uint8_t>('f')) {
        return error::invalid_header;
    }
    const std::uint32_t width = read_be32(h + 4);
    const std::uint32_t height = read_be32(h + 8);
    const std::uint8_t ch = h[12];
    const std::uint8_t cs = h[13];
    if (width == 0 || height == 0 || (ch != 3 && ch != 4) || cs > 1) {
        return error::invalid_header;
    }
    desc tmp;
    tmp.width = width;
    tmp.height = height;
    tmp.format = ch == 3 ? static_cast<std::uint8_t>(yuv420p) : static_cast<std::uint8_t>(yuva420p);
    tmp.colorspace = cs;
    out = tmp;
    return error::ok;
}

inline bool compute_encode_bound(const desc& d, std::uint64_t& bound) noexcept {
    if (!valid_desc(d)) return false;
    geometry g;
    if (!make_geometry(d.width, d.height, g)) return false;
    const std::uint64_t per_block = d.format == yuva420p ? 12u : 7u;
    std::uint64_t chunks;
    if (!mul_u64(g.total_blocks, per_block, chunks)) return false;
    std::uint64_t t;
    if (!add_u64(14u, chunks, t)) return false;
    if (!add_u64(t, 8u, t)) return false;
    bound = t;
    return true;
}

struct block {
    std::uint8_t y0, y1, y2, y3;
    std::uint8_t cb, cr;
    std::uint8_t a0, a1, a2, a3;
};

inline block initial_block() noexcept {
    block b;
    b.y0 = b.y1 = b.y2 = b.y3 = 0;
    b.cb = b.cr = 0;
    b.a0 = b.a1 = b.a2 = b.a3 = 255;
    return b;
}

inline int diff8(std::uint8_t a, std::uint8_t b) noexcept {
    const int d = static_cast<int>(static_cast<std::uint8_t>(a - b));
    return (d ^ 0x80) - 0x80;
}

inline std::uint8_t add_mod(std::uint8_t a, int d) noexcept {
    return static_cast<std::uint8_t>(static_cast<unsigned>(a) + static_cast<unsigned>(d));
}

inline void load_pair(const std::uint8_t* p, std::uint8_t& a, std::uint8_t& b) noexcept {
#if defined(__BYTE_ORDER__) && defined(__ORDER_LITTLE_ENDIAN__) && (__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__)
    std::uint16_t v;
    std::memcpy(&v, p, sizeof(v));
    a = static_cast<std::uint8_t>(v);
    b = static_cast<std::uint8_t>(v >> 8);
#else
    a = p[0];
    b = p[1];
#endif
}

inline void load_quad(const std::uint8_t* p, std::uint8_t& a, std::uint8_t& b,
                      std::uint8_t& c, std::uint8_t& d) noexcept {
#if defined(__BYTE_ORDER__) && defined(__ORDER_LITTLE_ENDIAN__) && (__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__)
    std::uint32_t v;
    std::memcpy(&v, p, sizeof(v));
    a = static_cast<std::uint8_t>(v);
    b = static_cast<std::uint8_t>(v >> 8);
    c = static_cast<std::uint8_t>(v >> 16);
    d = static_cast<std::uint8_t>(v >> 24);
#else
    a = p[0];
    b = p[1];
    c = p[2];
    d = p[3];
#endif
}


struct enc_state {
    block prev;
    std::uint32_t pending_run;
};

inline void init_enc_state(enc_state& s) noexcept {
    s.prev = initial_block();
    s.pending_run = 0;
}

inline void copy_small(std::uint8_t* d, const std::uint8_t* s, std::size_t n) noexcept {
    switch (n) {
    case 0: return;
    case 1: d[0] = s[0]; return;
    case 2: d[0] = s[0]; d[1] = s[1]; return;
    case 3: d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; return;
    case 4: d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; d[3] = s[3]; return;
    case 5: d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; d[3] = s[3]; d[4] = s[4]; return;
    case 6: d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; d[3] = s[3]; d[4] = s[4]; d[5] = s[5]; return;
    case 7: d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; d[3] = s[3]; d[4] = s[4]; d[5] = s[5]; d[6] = s[6]; return;
    case 8: d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; d[3] = s[3]; d[4] = s[4]; d[5] = s[5]; d[6] = s[6]; d[7] = s[7]; return;
    case 14:
        d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; d[3] = s[3]; d[4] = s[4]; d[5] = s[5]; d[6] = s[6];
        d[7] = s[7]; d[8] = s[8]; d[9] = s[9]; d[10] = s[10]; d[11] = s[11]; d[12] = s[12]; d[13] = s[13];
        return;
    default:
        for (std::size_t i = 0; i < n; ++i) d[i] = s[i];
        return;
    }
}

struct raw_writer {
    std::uint8_t* p;
    std::uint64_t count;
    inline bool write(const std::uint8_t* data, std::size_t n) noexcept {
        if (n == 0) return true;
        copy_small(p, data, n);
        p += n;
        count += static_cast<std::uint64_t>(n);
        return true;
    }
};

template <class OutIt>
struct iter_writer {
    OutIt it;
    std::uint64_t count;
    inline bool write(const std::uint8_t* data, std::size_t n) {
        for (std::size_t i = 0; i < n; ++i) {
            *it = data[i];
            ++it;
        }
        count += static_cast<std::uint64_t>(n);
        return true;
    }
};

struct buffer_sink_writer {
    buffer_sink* sink;
    std::uint64_t* count;
    inline bool write(const std::uint8_t* data, std::size_t n) noexcept {
        if (n == 0) return true;
        if (data == nullptr || !buffer_sink_access::has_buffer(*sink)) return false;
        if (n > buffer_sink_access::remaining(*sink)) return false;
        copy_small(buffer_sink_access::tail(*sink), data, n);
        buffer_sink_access::advance(*sink, n);
        *count += static_cast<std::uint64_t>(n);
        return true;
    }
};

template <class Sink>
struct sink_writer {
    Sink* sink;
    std::uint64_t* count;
    inline bool write(const std::uint8_t* data, std::size_t n) noexcept {
        if (n == 0) return true;
        if (!sink->write(data, n)) return false;
        *count += static_cast<std::uint64_t>(n);
        return true;
    }
};

template <class Sink>
struct sink_writer_selector {
    using type = sink_writer<Sink>;
    static type make(Sink& sink, std::uint64_t* count) noexcept { type w = {&sink, count}; return w; }
};
template <>
struct sink_writer_selector<buffer_sink> {
    using type = buffer_sink_writer;
    static type make(buffer_sink& sink, std::uint64_t* count) noexcept { type w = {&sink, count}; return w; }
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

template <class It, class = void> struct iterator_category_of { using type = std::input_iterator_tag; };
template <class It> struct iterator_category_of<It, void_t<typename It::iterator_category>> {
    using type = typename It::iterator_category;
};

template <class It, class = void> struct has_subtract : std::false_type {};
template <class It>
struct has_subtract<It, void_t<decltype(std::declval<It&>() - std::declval<It&>())>> : std::true_type {};

template <class It, class = void> struct has_plus_ptrdiff : std::false_type {};
template <class It>
struct has_plus_ptrdiff<It, void_t<decltype(std::declval<It&>() + std::declval<std::ptrdiff_t>())>> : std::true_type {};

template <class It>
struct is_random_access_input_byte : std::integral_constant<bool,
    is_input_byte_pointer<It>::value ||
    (!std::is_pointer<It>::value && is_input_iterator_class<It>::value &&
     std::is_base_of<std::random_access_iterator_tag, typename iterator_category_of<It>::type>::value &&
     has_subtract<It>::value && has_plus_ptrdiff<It>::value)> {};

template <class It>
struct is_plain_input_byte : std::integral_constant<bool,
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
    output_value_type_ok<It>::value && output_container_ok<It>::value
> {};

template <class It>
struct is_output_byte_target : std::integral_constant<bool,
    std::is_same<It, std::uint8_t*>::value ||
    (!std::is_pointer<It>::value && is_output_iterator_class<It>::value)> {};

template <class It>
struct is_random_access_output_byte : std::integral_constant<bool,
    std::is_same<It, std::uint8_t*>::value ||
    (!std::is_pointer<It>::value && is_output_iterator_class<It>::value &&
     std::is_base_of<std::random_access_iterator_tag, typename iterator_category_of<It>::type>::value &&
     has_subtract<It>::value && has_plus_ptrdiff<It>::value)> {};

struct ptr_access {
    const std::uint8_t* p;
    inline std::uint8_t get(std::uint64_t i) const noexcept {
        return p[static_cast<std::size_t>(i)];
    }
};

template <class It>
struct iter_access {
    It it;
    inline std::uint8_t get(std::uint64_t i) const {
        return static_cast<std::uint8_t>(*(it + static_cast<std::ptrdiff_t>(i)));
    }
};

template <int Fmt, class YAcc, class UAcc, class VAcc, class AAcc, class UVAcc>
struct block_reader {
    YAcc y;
    UAcc u;
    VAcc v;
    AAcc a;
    UVAcc uv;
    std::uint64_t width;
    std::uint64_t cw;
    std::uint64_t y_rows;
    inline block read(std::uint64_t bx, std::uint64_t by) const {
        block cur;
        cur.a0 = cur.a1 = cur.a2 = cur.a3 = 255;
        std::uint64_t x0 = bx * 2u;
        std::uint64_t x1 = x0 + 1u;
        if (x1 >= width) x1 = width - 1u;
        const std::uint64_t top = by * 2u;
        const std::uint64_t bottom = (top + 1u < y_rows) ? (top + 1u) : top;
        const std::uint64_t row_top = top * width;
        const std::uint64_t row_bottom = bottom * width;
        cur.y0 = y.get(row_top + x0);
        cur.y1 = y.get(row_bottom + x0);
        cur.y2 = y.get(row_top + x1);
        cur.y3 = y.get(row_bottom + x1);
        const std::uint64_t cidx = by * cw + bx;
        if (Fmt == nv12) {
            cur.cb = uv.get(cidx * 2u);
            cur.cr = uv.get(cidx * 2u + 1u);
        } else {
            cur.cb = u.get(cidx);
            cur.cr = v.get(cidx);
        }
        if (Fmt == yuva420p) {
            cur.a0 = a.get(row_top + x0);
            cur.a1 = a.get(row_bottom + x0);
            cur.a2 = a.get(row_top + x1);
            cur.a3 = a.get(row_bottom + x1);
        }
        return cur;
    }
    inline block read_full(std::uint64_t bx, std::uint64_t by) const {
        block cur;
        cur.a0 = cur.a1 = cur.a2 = cur.a3 = 255;
        const std::uint64_t x0 = bx * 2u;
        const std::uint64_t x1 = x0 + 1u;
        const std::uint64_t row_top = (by * 2u) * width;
        const std::uint64_t row_bottom = row_top + width;
        cur.y0 = y.get(row_top + x0);
        cur.y1 = y.get(row_bottom + x0);
        cur.y2 = y.get(row_top + x1);
        cur.y3 = y.get(row_bottom + x1);
        const std::uint64_t cidx = by * cw + bx;
        if (Fmt == nv12) {
            cur.cb = uv.get(cidx * 2u);
            cur.cr = uv.get(cidx * 2u + 1u);
        } else {
            cur.cb = u.get(cidx);
            cur.cr = v.get(cidx);
        }
        if (Fmt == yuva420p) {
            cur.a0 = a.get(row_top + x0);
            cur.a1 = a.get(row_bottom + x0);
            cur.a2 = a.get(row_top + x1);
            cur.a3 = a.get(row_bottom + x1);
        }
        return cur;
    }
};

struct raw_target {
    std::uint8_t* y;
    std::uint8_t* u;
    std::uint8_t* v;
    std::uint8_t* a;
    inline void set_y(std::uint64_t i, std::uint8_t val) noexcept { y[static_cast<std::size_t>(i)] = val; }
    inline void set_u(std::uint64_t i, std::uint8_t val) noexcept { u[static_cast<std::size_t>(i)] = val; }
    inline void set_v(std::uint64_t i, std::uint8_t val) noexcept { v[static_cast<std::size_t>(i)] = val; }
    inline void set_a(std::uint64_t i, std::uint8_t val) noexcept { a[static_cast<std::size_t>(i)] = val; }
    inline void set_uv(std::uint64_t i, std::uint8_t uu, std::uint8_t vv) noexcept {
        u[static_cast<std::size_t>(i * 2u)] = uu;
        u[static_cast<std::size_t>(i * 2u + 1u)] = vv;
    }
};

template <class YIt, class UIt, class VIt, class AIt>
struct iter_target {
    YIt y;
    UIt u;
    VIt v;
    AIt a;
    inline void set_y(std::uint64_t i, std::uint8_t val) { *(y + static_cast<std::ptrdiff_t>(i)) = val; }
    inline void set_u(std::uint64_t i, std::uint8_t val) { *(u + static_cast<std::ptrdiff_t>(i)) = val; }
    inline void set_v(std::uint64_t i, std::uint8_t val) { *(v + static_cast<std::ptrdiff_t>(i)) = val; }
    inline void set_a(std::uint64_t i, std::uint8_t val) { *(a + static_cast<std::ptrdiff_t>(i)) = val; }
    inline void set_uv(std::uint64_t i, std::uint8_t uu, std::uint8_t vv) {
        *(u + static_cast<std::ptrdiff_t>(i * 2u)) = uu;
        *(u + static_cast<std::ptrdiff_t>(i * 2u + 1u)) = vv;
    }
};

struct write_counts {
    std::uint64_t y;
    std::uint64_t u;
    std::uint64_t v;
    std::uint64_t a;
    std::uint64_t uv;
};

inline write_counts zero_counts() noexcept {
    write_counts c;
    c.y = c.u = c.v = c.a = c.uv = 0;
    return c;
}

template <int OutFmt>
inline write_counts counts_for_blocks(const geometry& g, std::uint64_t blocks) noexcept {
    write_counts c = zero_counts();
    if (blocks == 0) return c;
    const std::uint64_t full_rows = blocks / g.cw;
    const std::uint64_t rem = blocks - full_rows * g.cw;
    std::uint64_t y_bytes = (2u * full_rows < g.height ? 2u * full_rows : g.height) * g.width;
    if (rem != 0 && full_rows < g.ch) {
        const std::uint64_t rows = (full_rows * 2u + 1u < g.height) ? 2u : 1u;
        const std::uint64_t width_done = (rem * 2u < g.width) ? rem * 2u : g.width;
        y_bytes += rows * width_done;
    }
    c.y = y_bytes;
    c.u = blocks;
    c.v = blocks;
    c.uv = blocks * 2u;
    c.a = (OutFmt == yuva420p) ? y_bytes : 0u;
    return c;
}

template <int OutFmt>
inline std::uint64_t counts_total(const write_counts& c) noexcept {
    if (OutFmt == nv12) return c.y + c.uv;
    if (OutFmt == yuva420p) return c.y + c.u + c.v + c.a;
    return c.y + c.u + c.v;
}

template <int OutFmt, class Out>
QOYPP_DETAIL_FORCE_INLINE void emit_block(Out& out, const block& b, std::uint64_t bx, std::uint64_t by,
                       const geometry& g) {
    const std::uint64_t x0 = bx * 2u;
    const std::uint64_t x1 = x0 + 1u;
    const std::uint64_t ytop = by * 2u;
    const std::uint64_t ybot = ytop + 1u;
    if (x1 < g.width && ybot < g.height) {
        const std::uint64_t top = ytop * g.width + x0;
        const std::uint64_t bot = top + g.width;
        out.set_y(top, b.y0);
        out.set_y(bot, b.y1);
        out.set_y(top + 1u, b.y2);
        out.set_y(bot + 1u, b.y3);
        const std::uint64_t cidx = by * g.cw + bx;
        if (OutFmt == nv12) {
            out.set_uv(cidx, b.cb, b.cr);
        } else {
            out.set_u(cidx, b.cb);
            out.set_v(cidx, b.cr);
        }
        if (OutFmt == yuva420p) {
            out.set_a(top, b.a0);
            out.set_a(bot, b.a1);
            out.set_a(top + 1u, b.a2);
            out.set_a(bot + 1u, b.a3);
        }
        return;
    }
    if (x0 < g.width) {
        if (ytop < g.height) {
            out.set_y(ytop * g.width + x0, b.y0);
        }
        if (ybot < g.height) {
            out.set_y(ybot * g.width + x0, b.y1);
        }
    }
    if (x1 < g.width) {
        if (ytop < g.height) {
            out.set_y(ytop * g.width + x1, b.y2);
        }
        if (ybot < g.height) {
            out.set_y(ybot * g.width + x1, b.y3);
        }
    }
    const std::uint64_t cidx = by * g.cw + bx;
    if (OutFmt == nv12) {
        out.set_uv(cidx, b.cb, b.cr);
    } else {
        out.set_u(cidx, b.cb);
        out.set_v(cidx, b.cr);
    }
    if (OutFmt == yuva420p) {
        if (x0 < g.width) {
            if (ytop < g.height) {
                out.set_a(ytop * g.width + x0, b.a0);
            }
            if (ybot < g.height) {
                out.set_a(ybot * g.width + x0, b.a1);
            }
        }
        if (x1 < g.width) {
            if (ytop < g.height) {
                out.set_a(ytop * g.width + x1, b.a2);
            }
            if (ybot < g.height) {
                out.set_a(ybot * g.width + x1, b.a3);
            }
        }
    }
}

inline bool is_alpha_tag(std::uint8_t b) noexcept { return b >= 0xF8u && b <= 0xFBu; }

inline std::size_t alpha_chunk_total_len(std::uint8_t tag) noexcept {
    if (tag == 0xF8u || tag == 0xF9u) return 2u;
    if (tag == 0xFAu) return 3u;
    if (tag == 0xFBu) return 5u;
    return 0u;
}

inline std::size_t block_chunk_total_len(std::uint8_t b0) noexcept {
    if (b0 <= 0x7Fu) return 2u;
    if (b0 <= 0xBFu) return 3u;
    if (b0 <= 0xDFu) return 4u;
    if (b0 <= 0xEFu) return 5u;
    if (b0 <= 0xF7u) return 6u;
    if (b0 == 0xFCu) return 1u;
    if (b0 == 0xFEu) return 7u;
    return 0u;
}

inline void apply_alpha_repeat(block& b) noexcept {
    b.a0 = b.a2;
    b.a1 = b.a2;
    b.a3 = b.a2;
}

inline void apply_alpha_chunk(block& b, std::uint8_t tag, const std::uint8_t* p) noexcept {
    if (tag == 0xF8u) {
        b.a0 = b.a1 = b.a2 = b.a3 = p[0];
    } else if (tag == 0xF9u) {
        const std::uint8_t x = p[0];
        const int a0 = static_cast<int>(b.a2) + static_cast<int>((x >> 6) & 3u) - 2;
        const int a1 = static_cast<int>(b.a3) + static_cast<int>((x >> 4) & 3u) - 2;
        b.a0 = static_cast<std::uint8_t>(a0);
        b.a1 = static_cast<std::uint8_t>(a1);
        b.a2 = static_cast<std::uint8_t>(a0 + static_cast<int>((x >> 2) & 3u) - 2);
        b.a3 = static_cast<std::uint8_t>(a1 + static_cast<int>(x & 3u) - 2);
    } else if (tag == 0xFAu) {
        const std::uint8_t x = p[0];
        const std::uint8_t y = p[1];
        const int a0 = static_cast<int>(b.a2) + static_cast<int>((x >> 4) & 0x0Fu) - 8;
        const int a1 = static_cast<int>(b.a3) + static_cast<int>(x & 0x0Fu) - 8;
        b.a0 = static_cast<std::uint8_t>(a0);
        b.a1 = static_cast<std::uint8_t>(a1);
        b.a2 = static_cast<std::uint8_t>(a0 + static_cast<int>((y >> 4) & 0x0Fu) - 8);
        b.a3 = static_cast<std::uint8_t>(a1 + static_cast<int>(y & 0x0Fu) - 8);
    } else {
        b.a0 = p[0];
        b.a1 = p[1];
        b.a2 = p[2];
        b.a3 = p[3];
    }
}

QOYPP_DETAIL_FORCE_INLINE error apply_block_chunk(block& b, const std::uint8_t* buf, std::size_t len,
                              std::uint64_t remaining, std::uint64_t& run_repeat) noexcept {
    const std::uint8_t b0 = buf[0];
    run_repeat = 0;
    if (b0 <= 0xF7u) {
        int dy0, dy1, dy2, dy3, dcb, dcr;
        if (b0 <= 0x7Fu) {
            const std::uint8_t x = buf[1];
            dy0 = static_cast<int>((b0 >> 4) & 7u) - 4;
            dy1 = static_cast<int>((b0 >> 1) & 7u) - 4;
            dy2 = static_cast<int>(((b0 & 1u) << 2) | ((x >> 6) & 3u)) - 4;
            dy3 = static_cast<int>((x >> 3) & 7u) - 4;
            dcb = static_cast<int>((x >> 1) & 3u) - 2;
            dcr = static_cast<int>(x & 1u) - 1;
        } else if (b0 <= 0xBFu) {
            const std::uint8_t x = buf[1];
            const std::uint8_t y = buf[2];
            dy0 = static_cast<int>((b0 >> 2) & 0x0Fu) - 8;
            dy1 = static_cast<int>(((b0 & 3u) << 2) | ((x >> 6) & 3u)) - 8;
            dy2 = static_cast<int>((x >> 2) & 0x0Fu) - 8;
            dy3 = static_cast<int>(((x & 3u) << 2) | ((y >> 6) & 3u)) - 8;
            dcb = static_cast<int>((y >> 3) & 7u) - 4;
            dcr = static_cast<int>(y & 7u) - 4;
        } else if (b0 <= 0xDFu) {
            const std::uint8_t x = buf[1];
            const std::uint8_t y = buf[2];
            const std::uint8_t z = buf[3];
            dy0 = static_cast<int>(b0 & 0x1Fu) - 16;
            dy1 = static_cast<int>((x >> 3) & 0x1Fu) - 16;
            dy2 = static_cast<int>(((x & 7u) << 2) | ((y >> 6) & 3u)) - 16;
            dy3 = static_cast<int>((y >> 1) & 0x1Fu) - 16;
            dcb = static_cast<int>(((y & 1u) << 4) | ((z >> 4) & 0x0Fu)) - 16;
            dcr = static_cast<int>(z & 0x0Fu) - 8;
        } else if (b0 <= 0xEFu) {
            const std::uint8_t x = buf[1];
            const std::uint8_t y = buf[2];
            const std::uint8_t z = buf[3];
            const std::uint8_t w = buf[4];
            dy0 = static_cast<int>(((b0 & 0x0Fu) << 2) | ((x >> 6) & 3u)) - 32;
            dy1 = static_cast<int>(x & 0x3Fu) - 32;
            dy2 = static_cast<int>((y >> 2) & 0x3Fu) - 32;
            dy3 = static_cast<int>(((y & 3u) << 4) | ((z >> 4) & 0x0Fu)) - 32;
            dcb = static_cast<int>(((z & 0x0Fu) << 2) | ((w >> 6) & 3u)) - 32;
            dcr = static_cast<int>(w & 0x3Fu) - 32;
        } else {
            const std::uint8_t x = buf[1];
            const std::uint8_t y = buf[2];
            const std::uint8_t z = buf[3];
            const std::uint8_t w = buf[4];
            const std::uint8_t q = buf[5];
            dy0 = static_cast<int>(((b0 & 7u) << 5) | ((x >> 3) & 0x1Fu)) - 128;
            dy1 = static_cast<int>(((x & 7u) << 5) | ((y >> 3) & 0x1Fu)) - 128;
            dy2 = static_cast<int>(((y & 7u) << 5) | ((z >> 3) & 0x1Fu)) - 128;
            dy3 = static_cast<int>(((z & 7u) << 5) | ((w >> 3) & 0x1Fu)) - 128;
            dcb = static_cast<int>(((w & 7u) << 3) | ((q >> 5) & 7u)) - 32;
            dcr = static_cast<int>(q & 0x1Fu) - 16;
        }
        const std::uint8_t y0 = add_mod(b.y2, dy0);
        const std::uint8_t y1 = add_mod(b.y3, dy1);
        b.y0 = y0;
        b.y1 = y1;
        b.y2 = add_mod(y0, dy2);
        b.y3 = add_mod(y1, dy3);
        b.cb = add_mod(b.cb, dcb);
        b.cr = add_mod(b.cr, dcr);
        return error::ok;
    }
    if (b0 == 0xFCu) {
        b.y0 = b.y2;
        b.y1 = b.y3;
        return error::ok;
    }
    if (b0 == 0xFDu) {
        std::uint64_t total;
        if (buf[1] < 0x80u) {
            total = static_cast<std::uint64_t>(buf[1]) + 2u;
        } else {
            if (len < 3u) return error::truncated;
            total = (static_cast<std::uint64_t>(buf[1] & 0x7Fu) << 8) |
                    static_cast<std::uint64_t>(buf[2]);
            total += 130u;
        }
        if (total > remaining) return error::invalid_data;
        b.y0 = b.y2;
        b.y1 = b.y3;
        run_repeat = total - 1u;
        return error::ok;
    }
    if (b0 == 0xFEu) {
        if (len < 7u) return error::truncated;
        b.y0 = buf[1];
        b.y1 = buf[2];
        b.y2 = buf[3];
        b.y3 = buf[4];
        b.cb = buf[5];
        b.cr = buf[6];
        return error::ok;
    }
    return error::invalid_data;
}

template <class InIt>
struct ra_iter_cursor {
    InIt cur;
    std::size_t left;
    inline ra_iter_cursor(InIt first, InIt last) : cur(first), left(0) {
        const auto d = last - first;
        if (d > 0) left = static_cast<std::size_t>(d);
    }
    inline std::size_t remaining() const { return left; }
    inline std::uint8_t peek(std::size_t off) const {
        return static_cast<std::uint8_t>(*(cur + static_cast<std::ptrdiff_t>(off)));
    }
    inline std::uint8_t get() {
        const std::uint8_t b = static_cast<std::uint8_t>(*cur);
        ++cur;
        --left;
        return b;
    }
    inline void skip(std::size_t n) {
        cur = cur + static_cast<std::ptrdiff_t>(n);
        left -= n;
    }
};

template <class Cursor>
QOYPP_DETAIL_FORCE_INLINE void apply_alpha_chunk_iter(block& b, std::uint8_t tag, Cursor& src) {
    if (tag == 0xF8u) {
        const std::uint8_t a = src.peek(1);
        b.a0 = b.a1 = b.a2 = b.a3 = a;
        src.skip(2);
    } else if (tag == 0xF9u) {
        const std::uint8_t x = src.peek(1);
        const int a0 = static_cast<int>(b.a2) + static_cast<int>((x >> 6) & 3u) - 2;
        const int a1 = static_cast<int>(b.a3) + static_cast<int>((x >> 4) & 3u) - 2;
        b.a0 = static_cast<std::uint8_t>(a0);
        b.a1 = static_cast<std::uint8_t>(a1);
        b.a2 = static_cast<std::uint8_t>(a0 + static_cast<int>((x >> 2) & 3u) - 2);
        b.a3 = static_cast<std::uint8_t>(a1 + static_cast<int>(x & 3u) - 2);
        src.skip(2);
    } else if (tag == 0xFAu) {
        const std::uint8_t x = src.peek(1);
        const std::uint8_t y = src.peek(2);
        const int a0 = static_cast<int>(b.a2) + static_cast<int>((x >> 4) & 0x0Fu) - 8;
        const int a1 = static_cast<int>(b.a3) + static_cast<int>(x & 0x0Fu) - 8;
        b.a0 = static_cast<std::uint8_t>(a0);
        b.a1 = static_cast<std::uint8_t>(a1);
        b.a2 = static_cast<std::uint8_t>(a0 + static_cast<int>((y >> 4) & 0x0Fu) - 8);
        b.a3 = static_cast<std::uint8_t>(a1 + static_cast<int>(y & 0x0Fu) - 8);
        src.skip(3);
    } else {
        b.a0 = src.peek(1);
        b.a1 = src.peek(2);
        b.a2 = src.peek(3);
        b.a3 = src.peek(4);
        src.skip(5);
    }
}

template <class Cursor>
QOYPP_DETAIL_FORCE_INLINE error apply_block_chunk_iter(block& b, std::uint8_t b0, std::size_t len,
                                                        Cursor& src,
                                                        std::uint64_t remaining,
                                                        std::uint64_t& run_repeat) {
    run_repeat = 0;
    if (b0 <= 0xF7u) {
        int dy0, dy1, dy2, dy3, dcb, dcr;
        if (b0 <= 0x7Fu) {
            const std::uint8_t x = src.peek(1);
            dy0 = static_cast<int>((b0 >> 4) & 7u) - 4;
            dy1 = static_cast<int>((b0 >> 1) & 7u) - 4;
            dy2 = static_cast<int>(((b0 & 1u) << 2) | ((x >> 6) & 3u)) - 4;
            dy3 = static_cast<int>((x >> 3) & 7u) - 4;
            dcb = static_cast<int>((x >> 1) & 3u) - 2;
            dcr = static_cast<int>(x & 1u) - 1;
        } else if (b0 <= 0xBFu) {
            const std::uint8_t x = src.peek(1);
            const std::uint8_t y = src.peek(2);
            dy0 = static_cast<int>((b0 >> 2) & 0x0Fu) - 8;
            dy1 = static_cast<int>(((b0 & 3u) << 2) | ((x >> 6) & 3u)) - 8;
            dy2 = static_cast<int>((x >> 2) & 0x0Fu) - 8;
            dy3 = static_cast<int>(((x & 3u) << 2) | ((y >> 6) & 3u)) - 8;
            dcb = static_cast<int>((y >> 3) & 7u) - 4;
            dcr = static_cast<int>(y & 7u) - 4;
        } else if (b0 <= 0xDFu) {
            const std::uint8_t x = src.peek(1);
            const std::uint8_t y = src.peek(2);
            const std::uint8_t z = src.peek(3);
            dy0 = static_cast<int>(b0 & 0x1Fu) - 16;
            dy1 = static_cast<int>((x >> 3) & 0x1Fu) - 16;
            dy2 = static_cast<int>(((x & 7u) << 2) | ((y >> 6) & 3u)) - 16;
            dy3 = static_cast<int>((y >> 1) & 0x1Fu) - 16;
            dcb = static_cast<int>(((y & 1u) << 4) | ((z >> 4) & 0x0Fu)) - 16;
            dcr = static_cast<int>(z & 0x0Fu) - 8;
        } else if (b0 <= 0xEFu) {
            const std::uint8_t x = src.peek(1);
            const std::uint8_t y = src.peek(2);
            const std::uint8_t z = src.peek(3);
            const std::uint8_t w = src.peek(4);
            dy0 = static_cast<int>(((b0 & 0x0Fu) << 2) | ((x >> 6) & 3u)) - 32;
            dy1 = static_cast<int>(x & 0x3Fu) - 32;
            dy2 = static_cast<int>((y >> 2) & 0x3Fu) - 32;
            dy3 = static_cast<int>(((y & 3u) << 4) | ((z >> 4) & 0x0Fu)) - 32;
            dcb = static_cast<int>(((z & 0x0Fu) << 2) | ((w >> 6) & 3u)) - 32;
            dcr = static_cast<int>(w & 0x3Fu) - 32;
        } else {
            const std::uint8_t x = src.peek(1);
            const std::uint8_t y = src.peek(2);
            const std::uint8_t z = src.peek(3);
            const std::uint8_t w = src.peek(4);
            const std::uint8_t q = src.peek(5);
            dy0 = static_cast<int>(((b0 & 7u) << 5) | ((x >> 3) & 0x1Fu)) - 128;
            dy1 = static_cast<int>(((x & 7u) << 5) | ((y >> 3) & 0x1Fu)) - 128;
            dy2 = static_cast<int>(((y & 7u) << 5) | ((z >> 3) & 0x1Fu)) - 128;
            dy3 = static_cast<int>(((z & 7u) << 5) | ((w >> 3) & 0x1Fu)) - 128;
            dcb = static_cast<int>(((w & 7u) << 3) | ((q >> 5) & 7u)) - 32;
            dcr = static_cast<int>(q & 0x1Fu) - 16;
        }
        const std::uint8_t y0 = add_mod(b.y2, dy0);
        const std::uint8_t y1 = add_mod(b.y3, dy1);
        b.y0 = y0;
        b.y1 = y1;
        b.y2 = add_mod(y0, dy2);
        b.y3 = add_mod(y1, dy3);
        b.cb = add_mod(b.cb, dcb);
        b.cr = add_mod(b.cr, dcr);
        src.skip(len);
        return error::ok;
    }
    if (b0 == 0xFCu) {
        b.y0 = b.y2;
        b.y1 = b.y3;
        src.skip(1);
        return error::ok;
    }
    if (b0 == 0xFDu) {
        const std::uint8_t b1 = src.peek(1);
        std::uint64_t total;
        if (b1 < 0x80u) {
            total = static_cast<std::uint64_t>(b1) + 2u;
        } else {
            const std::uint8_t b2 = src.peek(2);
            total = ((static_cast<std::uint64_t>(b1 & 0x7Fu) << 8) |
                     static_cast<std::uint64_t>(b2)) + 130u;
        }
        if (total > remaining) return error::invalid_data;
        b.y0 = b.y2;
        b.y1 = b.y3;
        run_repeat = total - 1u;
        src.skip(len);
        return error::ok;
    }
    if (b0 == 0xFEu) {
        b.y0 = src.peek(1);
        b.y1 = src.peek(2);
        b.y2 = src.peek(3);
        b.y3 = src.peek(4);
        b.cb = src.peek(5);
        b.cr = src.peek(6);
        src.skip(7);
        return error::ok;
    }
    return error::invalid_data;
}

struct ptr_reader {
    const std::uint8_t* p;
    const std::uint8_t* end;
    inline bool next(std::uint8_t& b) noexcept {
        if (p == end) return false;
        b = *p++;
        return true;
    }
    inline bool has_more() const noexcept { return p != end; }
};

template <class InIt>
struct iter_reader {
    InIt cur;
    InIt last;
    inline bool next(std::uint8_t& b) {
        if (!(cur != last)) return false;
        b = static_cast<std::uint8_t>(*cur);
        ++cur;
        return true;
    }
    inline bool has_more() const { return cur != last; }
};

template <int OutFmt, class Reader, class Out>
error decode_direct(Reader& r, bool alpha_stream, const geometry& g, Out& out,
                    std::uint64_t& blocks_done) {
    block px = initial_block();
    blocks_done = 0;
    std::uint64_t bx = 0;
    std::uint64_t by = 0;
    const std::uint64_t total = g.total_blocks;
    std::uint64_t run_repeat = 0;
    while (blocks_done < total) {
        if (run_repeat > 0) {
            px.y0 = px.y2;
            px.y1 = px.y3;
            if (alpha_stream) apply_alpha_repeat(px);
            --run_repeat;
        } else {
            std::uint8_t b0;
            if (!r.next(b0)) return error::truncated;
            if (alpha_stream) {
                if (is_alpha_tag(b0)) {
                    const std::size_t alen = alpha_chunk_total_len(b0);
                    std::uint8_t abuf[4];
                    for (std::size_t i = 1; i < alen; ++i) {
                        if (!r.next(abuf[i - 1u])) return error::truncated;
                    }
                    apply_alpha_chunk(px, b0, abuf);
                    if (!r.next(b0)) return error::truncated;
                    if (is_alpha_tag(b0) || b0 == 0xFFu) return error::invalid_data;
                } else {
                    if (b0 == 0xFFu) return error::invalid_data;
                    apply_alpha_repeat(px);
                }
            } else {
                if (b0 == 0xFFu || is_alpha_tag(b0)) return error::invalid_data;
            }
            std::uint8_t buf[7];
            buf[0] = b0;
            std::size_t chunk_len;
            if (b0 == 0xFDu) {
                std::uint8_t b1;
                if (!r.next(b1)) return error::truncated;
                buf[1] = b1;
                if ((b1 & 0x80u) != 0) {
                    std::uint8_t b2;
                    if (!r.next(b2)) return error::truncated;
                    buf[2] = b2;
                    chunk_len = 3u;
                } else {
                    chunk_len = 2u;
                }
            } else {
                chunk_len = block_chunk_total_len(b0);
                if (chunk_len == 0u) return error::invalid_data;
                for (std::size_t i = 1; i < chunk_len; ++i) {
                    if (!r.next(buf[i])) return error::truncated;
                }
            }
            const error e = apply_block_chunk(px, buf, chunk_len, total - blocks_done, run_repeat);
            if (e != error::ok) return e;
        }
        emit_block<OutFmt>(out, px, bx, by, g);
        ++blocks_done;
        if (++bx == g.cw) { bx = 0; ++by; }
    }
    for (int i = 0; i < 8; ++i) {
        std::uint8_t b;
        if (!r.next(b)) return error::truncated;
        if (b != 0xFFu) return error::invalid_data;
    }
    if (r.has_more()) return error::invalid_data;
    return error::ok;
}


template <int OutFmt, class Out>
error decode_direct_ptr(const std::uint8_t* p, const std::uint8_t* end, bool alpha_stream,
                        const geometry& g, Out& out, std::uint64_t& blocks_done) {
    block px = initial_block();
    blocks_done = 0;
    std::uint64_t bx = 0;
    std::uint64_t by = 0;
    const std::uint64_t total = g.total_blocks;
    std::uint64_t run_repeat = 0;
    while (blocks_done < total) {
        if (run_repeat > 0) {
            px.y0 = px.y2;
            px.y1 = px.y3;
            if (alpha_stream) apply_alpha_repeat(px);
            --run_repeat;
        } else {
            if (p == end) return error::truncated;
            std::uint8_t b0 = *p;
            if (alpha_stream) {
                if (is_alpha_tag(b0)) {
                    const std::size_t alen = alpha_chunk_total_len(b0);
                    if (static_cast<std::size_t>(end - p) < alen) return error::truncated;
                    apply_alpha_chunk(px, b0, p + 1);
                    p += alen;
                    if (p == end) return error::truncated;
                    b0 = *p;
                    if (is_alpha_tag(b0) || b0 == 0xFFu) return error::invalid_data;
                } else {
                    if (b0 == 0xFFu) return error::invalid_data;
                    apply_alpha_repeat(px);
                }
            } else {
                if (b0 == 0xFFu || is_alpha_tag(b0)) return error::invalid_data;
            }
            const std::uint8_t* chunk = p;
            std::size_t len;
            if (b0 == 0xFDu) {
                if (end - p < 2) return error::truncated;
                const std::uint8_t b1 = p[1];
                len = (b1 & 0x80u) != 0 ? 3u : 2u;
                if (static_cast<std::size_t>(end - p) < len) return error::truncated;
            } else {
                len = block_chunk_total_len(b0);
                if (len == 0u) return error::invalid_data;
                if (static_cast<std::size_t>(end - p) < len) return error::truncated;
            }
            const error e = apply_block_chunk(px, chunk, len, total - blocks_done, run_repeat);
            if (e != error::ok) return e;
            p += len;
        }
        emit_block<OutFmt>(out, px, bx, by, g);
        ++blocks_done;
        if (++bx == g.cw) { bx = 0; ++by; }
    }
    const std::size_t rem = static_cast<std::size_t>(end - p);
    if (rem < 8u) return error::truncated;
    for (std::size_t i = 0; i < 8u; ++i) {
        if (p[i] != 0xFFu) return error::invalid_data;
    }
    if (rem > 8u) return error::invalid_data;
    return error::ok;
}

template <class Writer>
inline bool write_encoded_header(const desc& d, Writer& w) {
    std::uint8_t h[14];
    pack_header(d, h);
    return w.write(h, 14u);
}

template <class Writer>
inline bool flush_run(enc_state& st, Writer& w) noexcept(noexcept(w.write(nullptr, 0))) {
    const std::uint32_t r = st.pending_run;
    if (r == 0u) return true;
    std::uint8_t buf[16] = {0};
    std::size_t n;
    if (r == 1u) {
        buf[0] = 0xFCu;
        n = 1u;
    } else if (r <= 129u) {
        buf[0] = 0xFDu;
        buf[1] = static_cast<std::uint8_t>(r - 2u);
        n = 2u;
    } else {
        const std::uint32_t c = r - 130u;
        buf[0] = 0xFDu;
        buf[1] = static_cast<std::uint8_t>(0x80u | ((c >> 8) & 0x7Fu));
        buf[2] = static_cast<std::uint8_t>(c & 0xFFu);
        n = 3u;
    }
    st.pending_run = 0;
    return w.write(buf, n);
}

template <class Writer>
QOYPP_DETAIL_FORCE_INLINE bool encode_block(enc_state& st, const block& cur, bool alpha, Writer& w) {
    const int dy0 = diff8(cur.y0, st.prev.y2);
    const int dy1 = diff8(cur.y1, st.prev.y3);
    const int dy2 = diff8(cur.y2, cur.y0);
    const int dy3 = diff8(cur.y3, cur.y1);
    const int dcb = diff8(cur.cb, st.prev.cb);
    const int dcr = diff8(cur.cr, st.prev.cr);
    std::uint8_t abuf[16] = {0};
    std::size_t alen = 0;
    if (alpha) {
        if ((((cur.a0 ^ cur.a1) | (cur.a0 ^ cur.a2) | (cur.a0 ^ cur.a3)) == 0u)) {
            if (cur.a0 != st.prev.a2) {
                abuf[0] = 0xF8u;
                abuf[1] = cur.a0;
                alen = 2u;
            }
        } else {
            const int da0 = diff8(cur.a0, st.prev.a2);
            const int da1 = diff8(cur.a1, st.prev.a3);
            const int da2 = diff8(cur.a2, cur.a0);
            const int da3 = diff8(cur.a3, cur.a1);
            int amin = da0, amax = da0;
            if (da1 < amin) amin = da1;
            if (da1 > amax) amax = da1;
            if (da2 < amin) amin = da2;
            if (da2 > amax) amax = da2;
            if (da3 < amin) amin = da3;
            if (da3 > amax) amax = da3;
            if (amin >= -2 && amax < 2) {
                abuf[0] = 0xF9u;
                abuf[1] = static_cast<std::uint8_t>(((da0 + 2) << 6) | ((da1 + 2) << 4) |
                                                   ((da2 + 2) << 2) | (da3 + 2));
                alen = 2u;
            } else if (amin >= -8 && amax < 8) {
                abuf[0] = 0xFAu;
                abuf[1] = static_cast<std::uint8_t>(((da0 + 8) << 4) | (da1 + 8));
                abuf[2] = static_cast<std::uint8_t>(((da2 + 8) << 4) | (da3 + 8));
                alen = 3u;
            } else {
                abuf[0] = 0xFBu;
                abuf[1] = cur.a0;
                abuf[2] = cur.a1;
                abuf[3] = cur.a2;
                abuf[4] = cur.a3;
                alen = 5u;
            }
        }
    }
    if (alen != 0u) {
        if (!flush_run(st, w)) return false;
        if (!w.write(abuf, alen)) return false;
    }
    if (dy0 == 0 && dy1 == 0 && dy2 == 0 && dy3 == 0 && dcb == 0 && dcr == 0) {
        if (st.pending_run == 32769u) {
            if (!flush_run(st, w)) return false;
        }
        ++st.pending_run;
        st.prev = cur;
        return true;
    }
    if (!flush_run(st, w)) return false;
    int ymin = dy0, ymax = dy0;
    if (dy1 < ymin) ymin = dy1;
    if (dy1 > ymax) ymax = dy1;
    if (dy2 < ymin) ymin = dy2;
    if (dy2 > ymax) ymax = dy2;
    if (dy3 < ymin) ymin = dy3;
    if (dy3 > ymax) ymax = dy3;
    const int y_need = (-ymin > (ymax + 1)) ? -ymin : (ymax + 1);
    const int cb_need = (-dcb > (dcb + 1)) ? -dcb : (dcb + 1);
    const int cr_need = (-dcr > (dcr + 1)) ? -dcr : (dcr + 1);
    int op = 5;
    if (cb_need <= 32 && cr_need <= 16) op = 4;
    if (y_need <= 32 && cb_need <= 32 && cr_need <= 32) op = 3;
    if (y_need <= 16 && cb_need <= 16 && cr_need <= 8) op = 2;
    if (y_need <= 8 && cb_need <= 4 && cr_need <= 4) op = 1;
    if (y_need <= 4 && cb_need <= 2 && cr_need <= 1) op = 0;
    std::uint8_t cbuf[16] = {0};
    std::size_t clen;
    switch (op) {
    case 0:
        cbuf[0] = static_cast<std::uint8_t>(((dy0 + 4) << 4) | ((dy1 + 4) << 1) | ((dy2 + 4) >> 2));
        cbuf[1] = static_cast<std::uint8_t>(((dy2 + 4) << 6) | ((dy3 + 4) << 3) | ((dcb + 2) << 1) | (dcr + 1));
        clen = 2u;
        break;
    case 1:
        cbuf[0] = static_cast<std::uint8_t>(0x80u | ((dy0 + 8) << 2) | ((dy1 + 8) >> 2));
        cbuf[1] = static_cast<std::uint8_t>(((dy1 + 8) << 6) | ((dy2 + 8) << 2) | ((dy3 + 8) >> 2));
        cbuf[2] = static_cast<std::uint8_t>(((dy3 + 8) << 6) | ((dcb + 4) << 3) | (dcr + 4));
        clen = 3u;
        break;
    case 2:
        cbuf[0] = static_cast<std::uint8_t>(0xC0u | (dy0 + 16));
        cbuf[1] = static_cast<std::uint8_t>(((dy1 + 16) << 3) | ((dy2 + 16) >> 2));
        cbuf[2] = static_cast<std::uint8_t>(((dy2 + 16) << 6) | ((dy3 + 16) << 1) | ((dcb + 16) >> 4));
        cbuf[3] = static_cast<std::uint8_t>(((dcb + 16) << 4) | (dcr + 8));
        clen = 4u;
        break;
    case 3:
        cbuf[0] = static_cast<std::uint8_t>(0xE0u | ((dy0 + 32) >> 2));
        cbuf[1] = static_cast<std::uint8_t>(((dy0 + 32) << 6) | (dy1 + 32));
        cbuf[2] = static_cast<std::uint8_t>(((dy2 + 32) << 2) | ((dy3 + 32) >> 4));
        cbuf[3] = static_cast<std::uint8_t>(((dy3 + 32) << 4) | ((dcb + 32) >> 2));
        cbuf[4] = static_cast<std::uint8_t>(((dcb + 32) << 6) | (dcr + 32));
        clen = 5u;
        break;
    case 4:
        cbuf[0] = static_cast<std::uint8_t>(0xF0u | ((dy0 + 128) >> 5));
        cbuf[1] = static_cast<std::uint8_t>(((dy0 + 128) << 3) | ((dy1 + 128) >> 5));
        cbuf[2] = static_cast<std::uint8_t>(((dy1 + 128) << 3) | ((dy2 + 128) >> 5));
        cbuf[3] = static_cast<std::uint8_t>(((dy2 + 128) << 3) | ((dy3 + 128) >> 5));
        cbuf[4] = static_cast<std::uint8_t>(((dy3 + 128) << 3) | ((dcb + 32) >> 3));
        cbuf[5] = static_cast<std::uint8_t>(((dcb + 32) << 5) | (dcr + 16));
        clen = 6u;
        break;
    default:
        cbuf[0] = 0xFEu;
        cbuf[1] = cur.y0;
        cbuf[2] = cur.y1;
        cbuf[3] = cur.y2;
        cbuf[4] = cur.y3;
        cbuf[5] = cur.cb;
        cbuf[6] = cur.cr;
        clen = 7u;
        break;
    }
    if (!w.write(cbuf, clen)) return false;
    st.prev = cur;
    return true;
}

QOYPP_DETAIL_FORCE_INLINE void flush_run_raw(enc_state& st, std::uint8_t*& p) noexcept {
    const std::uint32_t r = st.pending_run;
    if (r == 0u) return;
    if (r == 1u) {
        *p++ = 0xFCu;
    } else if (r <= 129u) {
        *p++ = 0xFDu;
        *p++ = static_cast<std::uint8_t>(r - 2u);
    } else {
        const std::uint32_t c = r - 130u;
        *p++ = 0xFDu;
        *p++ = static_cast<std::uint8_t>(0x80u | ((c >> 8) & 0x7Fu));
        *p++ = static_cast<std::uint8_t>(c & 0xFFu);
    }
    st.pending_run = 0;
}

QOYPP_DETAIL_FORCE_INLINE void encode_block_raw(enc_state& st, const block& cur, bool alpha, std::uint8_t*& p) noexcept {
    const int dy0 = diff8(cur.y0, st.prev.y2);
    const int dy1 = diff8(cur.y1, st.prev.y3);
    const int dy2 = diff8(cur.y2, cur.y0);
    const int dy3 = diff8(cur.y3, cur.y1);
    const int dcb = diff8(cur.cb, st.prev.cb);
    const int dcr = diff8(cur.cr, st.prev.cr);
    bool alpha_written = false;
    if (alpha) {
        if ((((cur.a0 ^ cur.a1) | (cur.a0 ^ cur.a2) | (cur.a0 ^ cur.a3)) == 0u)) {
            if (cur.a0 != st.prev.a2) {
                *p++ = 0xF8u;
                *p++ = cur.a0;
                alpha_written = true;
            }
        } else {
            const int da0 = diff8(cur.a0, st.prev.a2);
            const int da1 = diff8(cur.a1, st.prev.a3);
            const int da2 = diff8(cur.a2, cur.a0);
            const int da3 = diff8(cur.a3, cur.a1);
            int amin = da0, amax = da0;
            if (da1 < amin) amin = da1;
            if (da1 > amax) amax = da1;
            if (da2 < amin) amin = da2;
            if (da2 > amax) amax = da2;
            if (da3 < amin) amin = da3;
            if (da3 > amax) amax = da3;
            if (amin >= -2 && amax < 2) {
                *p++ = 0xF9u;
                *p++ = static_cast<std::uint8_t>(((da0 + 2) << 6) | ((da1 + 2) << 4) |
                                                 ((da2 + 2) << 2) | (da3 + 2));
            } else if (amin >= -8 && amax < 8) {
                *p++ = 0xFAu;
                *p++ = static_cast<std::uint8_t>(((da0 + 8) << 4) | (da1 + 8));
                *p++ = static_cast<std::uint8_t>(((da2 + 8) << 4) | (da3 + 8));
            } else {
                *p++ = 0xFBu;
                *p++ = cur.a0;
                *p++ = cur.a1;
                *p++ = cur.a2;
                *p++ = cur.a3;
            }
            alpha_written = true;
        }
    }
    if (dy0 == 0 && dy1 == 0 && dy2 == 0 && dy3 == 0 && dcb == 0 && dcr == 0) {
        ++st.pending_run;
        if (alpha_written || st.pending_run == 32770u) st.pending_run = 1;
        const std::uint32_t run = st.pending_run;
        if (run == 1u) {
            *p++ = 0xFCu;
        } else if (run == 2u) {
            p[-1] = 0xFDu;
            *p++ = 0u;
        } else if (run < 130u) {
            p[-1] = static_cast<std::uint8_t>(run - 2u);
        } else {
            if (run == 130u) ++p;
            p[-2] = static_cast<std::uint8_t>(0x80u | ((run - 130u) >> 8));
            p[-1] = static_cast<std::uint8_t>((run - 130u) & 0xFFu);
        }
        st.prev = cur;
        return;
    }
    st.pending_run = 0;
    int ymin = dy0, ymax = dy0;
    if (dy1 < ymin) ymin = dy1;
    if (dy1 > ymax) ymax = dy1;
    if (dy2 < ymin) ymin = dy2;
    if (dy2 > ymax) ymax = dy2;
    if (dy3 < ymin) ymin = dy3;
    if (dy3 > ymax) ymax = dy3;
    const int y_need = (-ymin > (ymax + 1)) ? -ymin : (ymax + 1);
    const int cb_need = (-dcb > (dcb + 1)) ? -dcb : (dcb + 1);
    const int cr_need = (-dcr > (dcr + 1)) ? -dcr : (dcr + 1);
    int op = 5;
    if (cb_need <= 32 && cr_need <= 16) op = 4;
    if (y_need <= 32 && cb_need <= 32 && cr_need <= 32) op = 3;
    if (y_need <= 16 && cb_need <= 16 && cr_need <= 8) op = 2;
    if (y_need <= 8 && cb_need <= 4 && cr_need <= 4) op = 1;
    if (y_need <= 4 && cb_need <= 2 && cr_need <= 1) op = 0;
    switch (op) {
    case 0:
        *p++ = static_cast<std::uint8_t>(((dy0 + 4) << 4) | ((dy1 + 4) << 1) | ((dy2 + 4) >> 2));
        *p++ = static_cast<std::uint8_t>(((dy2 + 4) << 6) | ((dy3 + 4) << 3) | ((dcb + 2) << 1) | (dcr + 1));
        break;
    case 1:
        *p++ = static_cast<std::uint8_t>(0x80u | ((dy0 + 8) << 2) | ((dy1 + 8) >> 2));
        *p++ = static_cast<std::uint8_t>(((dy1 + 8) << 6) | ((dy2 + 8) << 2) | ((dy3 + 8) >> 2));
        *p++ = static_cast<std::uint8_t>(((dy3 + 8) << 6) | ((dcb + 4) << 3) | (dcr + 4));
        break;
    case 2:
        *p++ = static_cast<std::uint8_t>(0xC0u | (dy0 + 16));
        *p++ = static_cast<std::uint8_t>(((dy1 + 16) << 3) | ((dy2 + 16) >> 2));
        *p++ = static_cast<std::uint8_t>(((dy2 + 16) << 6) | ((dy3 + 16) << 1) | ((dcb + 16) >> 4));
        *p++ = static_cast<std::uint8_t>(((dcb + 16) << 4) | (dcr + 8));
        break;
    case 3:
        *p++ = static_cast<std::uint8_t>(0xE0u | ((dy0 + 32) >> 2));
        *p++ = static_cast<std::uint8_t>(((dy0 + 32) << 6) | (dy1 + 32));
        *p++ = static_cast<std::uint8_t>(((dy2 + 32) << 2) | ((dy3 + 32) >> 4));
        *p++ = static_cast<std::uint8_t>(((dy3 + 32) << 4) | ((dcb + 32) >> 2));
        *p++ = static_cast<std::uint8_t>(((dcb + 32) << 6) | (dcr + 32));
        break;
    case 4:
        *p++ = static_cast<std::uint8_t>(0xF0u | ((dy0 + 128) >> 5));
        *p++ = static_cast<std::uint8_t>(((dy0 + 128) << 3) | ((dy1 + 128) >> 5));
        *p++ = static_cast<std::uint8_t>(((dy1 + 128) << 3) | ((dy2 + 128) >> 5));
        *p++ = static_cast<std::uint8_t>(((dy2 + 128) << 3) | ((dy3 + 128) >> 5));
        *p++ = static_cast<std::uint8_t>(((dy3 + 128) << 3) | ((dcb + 32) >> 3));
        *p++ = static_cast<std::uint8_t>(((dcb + 32) << 5) | (dcr + 16));
        break;
    default:
        *p++ = 0xFEu;
        *p++ = cur.y0;
        *p++ = cur.y1;
        *p++ = cur.y2;
        *p++ = cur.y3;
        *p++ = cur.cb;
        *p++ = cur.cr;
        break;
    }
    st.prev = cur;
}

template <int Fmt>
inline void encode_planes_ptr(const std::uint8_t* y, const std::uint8_t* u, const std::uint8_t* v,
                              const std::uint8_t* a, const std::uint8_t* uv, const geometry& g,
                              const desc& image, std::uint8_t* out, std::uint64_t& written) noexcept {
    pack_header(image, out);
    std::uint8_t* p = out + 14;
    enc_state st;
    init_enc_state(st);
    const bool alpha = Fmt == yuva420p;
    for (std::uint64_t by = 0; by < g.ch; ++by) {
        const std::uint8_t* const yt = y + (by * 2u) * g.width;
        const std::uint8_t* const yb = yt + g.width;
        const std::uint8_t* ur = nullptr;
        const std::uint8_t* vr = nullptr;
        const std::uint8_t* uvr = nullptr;
        if (Fmt == nv12) uvr = uv + (by * g.cw) * 2u;
        else { ur = u + by * g.cw; vr = v + by * g.cw; }
        const std::uint8_t* at = nullptr;
        const std::uint8_t* ab = nullptr;
        if (alpha) { at = a + (by * 2u) * g.width; ab = at + g.width; }
        std::uint64_t bx = 0;
        for (; bx + 1u < g.cw; bx += 2u) {
            const std::uint64_t x = bx * 2u;
            block c0, c1;
            load_quad(yt + x, c0.y0, c0.y2, c1.y0, c1.y2);
            load_quad(yb + x, c0.y1, c0.y3, c1.y1, c1.y3);
            if (Fmt == nv12) {
                load_quad(uvr + bx * 2u, c0.cb, c0.cr, c1.cb, c1.cr);
            } else {
                load_pair(ur + bx, c0.cb, c1.cb);
                load_pair(vr + bx, c0.cr, c1.cr);
            }
            if (alpha) {
                load_quad(at + x, c0.a0, c0.a2, c1.a0, c1.a2);
                load_quad(ab + x, c0.a1, c0.a3, c1.a1, c1.a3);
            } else {
                c0.a0 = c0.a1 = c0.a2 = c0.a3 = 255;
                c1.a0 = c1.a1 = c1.a2 = c1.a3 = 255;
            }
            encode_block_raw(st, c0, alpha, p);
            encode_block_raw(st, c1, alpha, p);
        }
        if (bx < g.cw) {
            const std::uint64_t x = bx * 2u;
            block cur;
            load_pair(yt + x, cur.y0, cur.y2);
            load_pair(yb + x, cur.y1, cur.y3);
            if (Fmt == nv12) {
                load_pair(uvr + bx * 2u, cur.cb, cur.cr);
            } else {
                cur.cb = ur[bx];
                cur.cr = vr[bx];
            }
            if (alpha) {
                load_pair(at + x, cur.a0, cur.a2);
                load_pair(ab + x, cur.a1, cur.a3);
            } else {
                cur.a0 = cur.a1 = cur.a2 = cur.a3 = 255;
            }
            encode_block_raw(st, cur, alpha, p);
        }
    }
    for (int i = 0; i < 8; ++i) *p++ = 0xFFu;
    written = static_cast<std::uint64_t>(p - out);
}

QOYPP_DETAIL_FORCE_INLINE void encode_block_ptr_pending(enc_state& st, const block& cur, bool alpha,
                                                          std::uint8_t*& p) noexcept {
    const int dy0 = diff8(cur.y0, st.prev.y2);
    const int dy1 = diff8(cur.y1, st.prev.y3);
    const int dy2 = diff8(cur.y2, cur.y0);
    const int dy3 = diff8(cur.y3, cur.y1);
    const int dcb = diff8(cur.cb, st.prev.cb);
    const int dcr = diff8(cur.cr, st.prev.cr);
    if (alpha) {
        if ((((cur.a0 ^ cur.a1) | (cur.a0 ^ cur.a2) | (cur.a0 ^ cur.a3)) == 0u)) {
            if (cur.a0 != st.prev.a2) {
                flush_run_raw(st, p);
                *p++ = 0xF8u;
                *p++ = cur.a0;
            }
        } else {
            const int da0 = diff8(cur.a0, st.prev.a2);
            const int da1 = diff8(cur.a1, st.prev.a3);
            const int da2 = diff8(cur.a2, cur.a0);
            const int da3 = diff8(cur.a3, cur.a1);
            int amin = da0, amax = da0;
            if (da1 < amin) amin = da1;
            if (da1 > amax) amax = da1;
            if (da2 < amin) amin = da2;
            if (da2 > amax) amax = da2;
            if (da3 < amin) amin = da3;
            if (da3 > amax) amax = da3;
            flush_run_raw(st, p);
            if (amin >= -2 && amax < 2) {
                *p++ = 0xF9u;
                *p++ = static_cast<std::uint8_t>(((da0 + 2) << 6) | ((da1 + 2) << 4) |
                                                 ((da2 + 2) << 2) | (da3 + 2));
            } else if (amin >= -8 && amax < 8) {
                *p++ = 0xFAu;
                *p++ = static_cast<std::uint8_t>(((da0 + 8) << 4) | (da1 + 8));
                *p++ = static_cast<std::uint8_t>(((da2 + 8) << 4) | (da3 + 8));
            } else {
                *p++ = 0xFBu;
                *p++ = cur.a0;
                *p++ = cur.a1;
                *p++ = cur.a2;
                *p++ = cur.a3;
            }
        }
    }
    if (dy0 == 0 && dy1 == 0 && dy2 == 0 && dy3 == 0 && dcb == 0 && dcr == 0) {
        if (st.pending_run == 32769u) flush_run_raw(st, p);
        ++st.pending_run;
        st.prev = cur;
        return;
    }
    flush_run_raw(st, p);
    int ymin = dy0, ymax = dy0;
    if (dy1 < ymin) ymin = dy1;
    if (dy1 > ymax) ymax = dy1;
    if (dy2 < ymin) ymin = dy2;
    if (dy2 > ymax) ymax = dy2;
    if (dy3 < ymin) ymin = dy3;
    if (dy3 > ymax) ymax = dy3;
    const int y_need = (-ymin > (ymax + 1)) ? -ymin : (ymax + 1);
    const int cb_need = (-dcb > (dcb + 1)) ? -dcb : (dcb + 1);
    const int cr_need = (-dcr > (dcr + 1)) ? -dcr : (dcr + 1);
    int op = 5;
    if (cb_need <= 32 && cr_need <= 16) op = 4;
    if (y_need <= 32 && cb_need <= 32 && cr_need <= 32) op = 3;
    if (y_need <= 16 && cb_need <= 16 && cr_need <= 8) op = 2;
    if (y_need <= 8 && cb_need <= 4 && cr_need <= 4) op = 1;
    if (y_need <= 4 && cb_need <= 2 && cr_need <= 1) op = 0;
    switch (op) {
    case 0:
        *p++ = static_cast<std::uint8_t>(((dy0 + 4) << 4) | ((dy1 + 4) << 1) | ((dy2 + 4) >> 2));
        *p++ = static_cast<std::uint8_t>(((dy2 + 4) << 6) | ((dy3 + 4) << 3) | ((dcb + 2) << 1) | (dcr + 1));
        break;
    case 1:
        *p++ = static_cast<std::uint8_t>(0x80u | ((dy0 + 8) << 2) | ((dy1 + 8) >> 2));
        *p++ = static_cast<std::uint8_t>(((dy1 + 8) << 6) | ((dy2 + 8) << 2) | ((dy3 + 8) >> 2));
        *p++ = static_cast<std::uint8_t>(((dy3 + 8) << 6) | ((dcb + 4) << 3) | (dcr + 4));
        break;
    case 2:
        *p++ = static_cast<std::uint8_t>(0xC0u | (dy0 + 16));
        *p++ = static_cast<std::uint8_t>(((dy1 + 16) << 3) | ((dy2 + 16) >> 2));
        *p++ = static_cast<std::uint8_t>(((dy2 + 16) << 6) | ((dy3 + 16) << 1) | ((dcb + 16) >> 4));
        *p++ = static_cast<std::uint8_t>(((dcb + 16) << 4) | (dcr + 8));
        break;
    case 3:
        *p++ = static_cast<std::uint8_t>(0xE0u | ((dy0 + 32) >> 2));
        *p++ = static_cast<std::uint8_t>(((dy0 + 32) << 6) | (dy1 + 32));
        *p++ = static_cast<std::uint8_t>(((dy2 + 32) << 2) | ((dy3 + 32) >> 4));
        *p++ = static_cast<std::uint8_t>(((dy3 + 32) << 4) | ((dcb + 32) >> 2));
        *p++ = static_cast<std::uint8_t>(((dcb + 32) << 6) | (dcr + 32));
        break;
    case 4:
        *p++ = static_cast<std::uint8_t>(0xF0u | ((dy0 + 128) >> 5));
        *p++ = static_cast<std::uint8_t>(((dy0 + 128) << 3) | ((dy1 + 128) >> 5));
        *p++ = static_cast<std::uint8_t>(((dy1 + 128) << 3) | ((dy2 + 128) >> 5));
        *p++ = static_cast<std::uint8_t>(((dy2 + 128) << 3) | ((dy3 + 128) >> 5));
        *p++ = static_cast<std::uint8_t>(((dy3 + 128) << 3) | ((dcb + 32) >> 3));
        *p++ = static_cast<std::uint8_t>(((dcb + 32) << 5) | (dcr + 16));
        break;
    default:
        *p++ = 0xFEu;
        *p++ = cur.y0;
        *p++ = cur.y1;
        *p++ = cur.y2;
        *p++ = cur.y3;
        *p++ = cur.cb;
        *p++ = cur.cr;
        break;
    }
    st.prev = cur;
}

} // namespace detail

inline buffer_sink::buffer_sink(byte_buffer target) noexcept
    : data_(target.data), size_(target.size), pos_(0) {}

inline bool buffer_sink::write(const std::uint8_t* data, std::size_t size) noexcept {
    if (size == 0) return true;
    if (data == nullptr || data_ == nullptr) return false;
    if (size > size_ - pos_) return false;
    std::memcpy(data_ + pos_, data, size);
    pos_ += size;
    return true;
}

inline result encode_bound(const desc& image) noexcept {
    if (!detail::valid_desc(image)) return result{error::invalid_argument, 0};
    std::uint64_t bound;
    if (!detail::compute_encode_bound(image, bound)) return result{error::size_overflow, 0};
    return result{error::ok, bound};
}

inline error peek_header(bytes_view encoded, desc& image) noexcept {
    if (encoded.size != 0 && encoded.data == nullptr) return error::invalid_argument;
    if (encoded.size < 14) return error::truncated;
    desc tmp;
    const error e = detail::parse_header(encoded.data, tmp);
    if (e != error::ok) return e;
    image = tmp;
    return error::ok;
}

inline result decode_size(bytes_view encoded, unsigned format) noexcept {
    if (format != 0 &&
        !(format == static_cast<unsigned>(yuv420p) || format == static_cast<unsigned>(yuva420p) ||
          format == static_cast<unsigned>(nv12))) {
        return result{error::invalid_argument, 0};
    }
    if (encoded.size != 0 && encoded.data == nullptr) return result{error::invalid_argument, 0};
    if (encoded.size < 14) return result{error::truncated, 0};
    desc d;
    const error e = detail::parse_header(encoded.data, d);
    if (e != error::ok) return result{e, 0};
    const std::uint8_t target = format == 0 ? d.format : static_cast<std::uint8_t>(format);
    detail::geometry g;
    if (!detail::make_geometry(d.width, d.height, g)) return result{error::size_overflow, 0};
    detail::plane_sizes ps;
    if (!detail::compute_plane_sizes(g, target, ps)) return result{error::size_overflow, 0};
    return result{error::ok, ps.total};
}

namespace detail {

inline bool view_param_ok(bytes_view v) noexcept {
    return !(v.size != 0 && v.data == nullptr);
}

inline bool buffer_param_ok(byte_buffer b) noexcept {
    return !(b.size != 0 && b.data == nullptr);
}

template <class OutIt>
struct range_writer_selector {
    using type = iter_writer<OutIt>;
    static type make(OutIt it) { type w = {it, 0}; return w; }
    static OutIt pos(const type& w) { return w.it; }
};
template <>
struct range_writer_selector<std::uint8_t*> {
    using type = raw_writer;
    static type make(std::uint8_t* p) noexcept { raw_writer w = {p, 0}; return w; }
    static std::uint8_t* pos(const raw_writer& w) noexcept { return w.p; }
};

template <class It>
inline bool iter_distance_u64(It first, It last, std::uint64_t& out) {
    auto d = last - first;
    if (d < 0) return false;
    out = static_cast<std::uint64_t>(d);
    return true;
}

template <int Fmt, class Reader, class Writer>
inline bool encode_all_blocks(enc_state& st, const Reader& rd, const geometry& g, Writer& w) {
    if (((g.width | g.height) & 1u) == 0u) {
        for (std::uint64_t by = 0; by < g.ch; ++by) {
            for (std::uint64_t bx = 0; bx < g.cw; ++bx) {
                const block cur = rd.read_full(bx, by);
                if (!encode_block(st, cur, Fmt == yuva420p, w)) return false;
            }
        }
    } else {
        for (std::uint64_t by = 0; by < g.ch; ++by) {
            for (std::uint64_t bx = 0; bx < g.cw; ++bx) {
                const block cur = rd.read(bx, by);
                if (!encode_block(st, cur, Fmt == yuva420p, w)) return false;
            }
        }
    }
    if (!flush_run(st, w)) return false;
    const std::uint8_t pad[8] = {0xFFu, 0xFFu, 0xFFu, 0xFFu, 0xFFu, 0xFFu, 0xFFu, 0xFFu};
    return w.write(pad, 8u);
}

template <int Fmt, class Reader, class Writer>
inline bool encode_slice_blocks(enc_state& st, const Reader& rd, std::uint64_t k,
                                const geometry& g, Writer& w) {
    if ((g.width & 1u) == 0u && rd.y_rows == k * 2u) {
        for (std::uint64_t j = 0; j < k; ++j) {
            for (std::uint64_t bx = 0; bx < g.cw; ++bx) {
                const block cur = rd.read_full(bx, j);
                if (!encode_block(st, cur, Fmt == yuva420p, w)) return false;
            }
        }
        return true;
    }
    for (std::uint64_t j = 0; j < k; ++j) {
        for (std::uint64_t bx = 0; bx < g.cw; ++bx) {
            const block cur = rd.read(bx, j);
            if (!encode_block(st, cur, Fmt == yuva420p, w)) return false;
        }
    }
    return true;
}

template <class It>
inline It advance_out(It it, std::uint64_t n) {
    return it + static_cast<std::ptrdiff_t>(n);
}

template <class OutIt>
inline OutIt range_writer_pos(const typename range_writer_selector<OutIt>::type& w) {
    return range_writer_selector<OutIt>::pos(w);
}


template <int OutFmt>
inline result decode_whole_impl(bytes_view encoded, desc& image,
                                byte_buffer by, byte_buffer bu, byte_buffer bv,
                                byte_buffer ba) noexcept {
    if (!view_param_ok(encoded) || !buffer_param_ok(by) || !buffer_param_ok(bu) ||
        !buffer_param_ok(bv) || !buffer_param_ok(ba)) {
        return result{error::invalid_argument, 0};
    }
    if (encoded.size < 14) return result{error::truncated, 0};
    desc parsed;
    error e = parse_header(encoded.data, parsed);
    if (e != error::ok) return result{e, 0};
    image = parsed;
    geometry g;
    if (!make_geometry(parsed.width, parsed.height, g)) return result{error::size_overflow, 0};
    plane_sizes ps;
    if (!compute_plane_sizes(g, static_cast<std::uint8_t>(OutFmt), ps)) {
        return result{error::size_overflow, 0};
    }
    const std::uint64_t ysize = static_cast<std::uint64_t>(by.size);
    const std::uint64_t usize = static_cast<std::uint64_t>(bu.size);
    const std::uint64_t vsize = static_cast<std::uint64_t>(bv.size);
    const std::uint64_t asize = static_cast<std::uint64_t>(ba.size);
    if (OutFmt == yuv420p) {
        if (ysize < ps.y || usize < ps.u || vsize < ps.v) return result{error::buffer_too_small, 0};
    } else if (OutFmt == yuva420p) {
        if (ysize < ps.y || usize < ps.u || vsize < ps.v || asize < ps.a) {
            return result{error::buffer_too_small, 0};
        }
    } else {
        if (ysize < ps.y || usize < ps.uv) return result{error::buffer_too_small, 0};
    }
    raw_target target;
    target.y = by.data;
    target.u = bu.data;
    target.v = bv.data;
    target.a = ba.data;
    const bool alpha_stream = parsed.format == yuva420p;
    std::uint64_t emitted = 0;
    e = decode_direct_ptr<OutFmt>(encoded.data + 14, encoded.data + encoded.size, alpha_stream, g, target, emitted);
    const write_counts cnt = counts_for_blocks<OutFmt>(g, emitted);
    return result{e, counts_total<OutFmt>(cnt)};
}

template <class It>
struct is_byte_ptr : std::integral_constant<bool,
    std::is_same<It, const std::uint8_t*>::value || std::is_same<It, std::uint8_t*>::value> {};

template <class YIt, class UIt, class VIt, class OutIt>
inline range_result<OutIt> encode_range_yuv_impl(const desc& image, const geometry& g,
    YIt y_first, UIt u_first, VIt v_first, OutIt out, std::false_type) {
    using reader_t = block_reader<yuv420p, iter_access<YIt>, iter_access<UIt>,
        iter_access<VIt>, iter_access<YIt>, iter_access<UIt>>;
    reader_t rd{{y_first}, {u_first}, {v_first}, {y_first}, {u_first}, g.width, g.cw, g.height};
    enc_state st;
    init_enc_state(st);
    typename range_writer_selector<OutIt>::type w = range_writer_selector<OutIt>::make(out);
    write_encoded_header(image, w);
    encode_all_blocks<yuv420p>(st, rd, g, w);
    return range_result<OutIt>{error::ok, w.count, range_writer_pos<OutIt>(w)};
}

template <class YIt, class UIt, class VIt, class OutIt>
inline range_result<OutIt> encode_range_yuv_impl(const desc& image, const geometry& g,
    YIt y_first, UIt u_first, VIt v_first, OutIt out, std::true_type) {
    if (((g.width | g.height) & 1u) == 0u) {
        std::uint64_t written = 0;
        encode_planes_ptr<yuv420p>(static_cast<const std::uint8_t*>(y_first),
            static_cast<const std::uint8_t*>(u_first), static_cast<const std::uint8_t*>(v_first),
            nullptr, nullptr, g, image, out, written);
        return range_result<OutIt>{error::ok, written, out + static_cast<std::size_t>(written)};
    }
    return encode_range_yuv_impl(image, g, y_first, u_first, v_first, out, std::false_type());
}

template <class YIt, class UIt, class VIt, class AIt, class OutIt>
inline range_result<OutIt> encode_range_yuva_impl(const desc& image, const geometry& g,
    YIt y_first, UIt u_first, VIt v_first, AIt a_first, OutIt out, std::false_type) {
    using reader_t = block_reader<yuva420p, iter_access<YIt>, iter_access<UIt>,
        iter_access<VIt>, iter_access<AIt>, iter_access<UIt>>;
    reader_t rd{{y_first}, {u_first}, {v_first}, {a_first}, {u_first}, g.width, g.cw, g.height};
    enc_state st;
    init_enc_state(st);
    typename range_writer_selector<OutIt>::type w = range_writer_selector<OutIt>::make(out);
    write_encoded_header(image, w);
    encode_all_blocks<yuva420p>(st, rd, g, w);
    return range_result<OutIt>{error::ok, w.count, range_writer_pos<OutIt>(w)};
}

template <class YIt, class UIt, class VIt, class AIt, class OutIt>
inline range_result<OutIt> encode_range_yuva_impl(const desc& image, const geometry& g,
    YIt y_first, UIt u_first, VIt v_first, AIt a_first, OutIt out, std::true_type) {
    if (((g.width | g.height) & 1u) == 0u) {
        std::uint64_t written = 0;
        encode_planes_ptr<yuva420p>(static_cast<const std::uint8_t*>(y_first),
            static_cast<const std::uint8_t*>(u_first), static_cast<const std::uint8_t*>(v_first),
            static_cast<const std::uint8_t*>(a_first), nullptr, g, image, out, written);
        return range_result<OutIt>{error::ok, written, out + static_cast<std::size_t>(written)};
    }
    return encode_range_yuva_impl(image, g, y_first, u_first, v_first, a_first, out, std::false_type());
}

template <class YIt, class UVIt, class OutIt>
inline range_result<OutIt> encode_range_nv12_impl(const desc& image, const geometry& g,
    YIt y_first, UVIt uv_first, OutIt out, std::false_type) {
    using reader_t = block_reader<nv12, iter_access<YIt>, iter_access<YIt>,
        iter_access<YIt>, iter_access<YIt>, iter_access<UVIt>>;
    reader_t rd{{y_first}, {y_first}, {y_first}, {y_first}, {uv_first}, g.width, g.cw, g.height};
    enc_state st;
    init_enc_state(st);
    typename range_writer_selector<OutIt>::type w = range_writer_selector<OutIt>::make(out);
    write_encoded_header(image, w);
    encode_all_blocks<nv12>(st, rd, g, w);
    return range_result<OutIt>{error::ok, w.count, range_writer_pos<OutIt>(w)};
}

template <class YIt, class UVIt, class OutIt>
inline range_result<OutIt> encode_range_nv12_impl(const desc& image, const geometry& g,
    YIt y_first, UVIt uv_first, OutIt out, std::true_type) {
    if (((g.width | g.height) & 1u) == 0u) {
        std::uint64_t written = 0;
        encode_planes_ptr<nv12>(static_cast<const std::uint8_t*>(y_first), nullptr, nullptr,
            nullptr, static_cast<const std::uint8_t*>(uv_first), g, image, out, written);
        return range_result<OutIt>{error::ok, written, out + static_cast<std::size_t>(written)};
    }
    return encode_range_nv12_impl(image, g, y_first, uv_first, out, std::false_type());
}

template <int OutFmt, class InIt, class Out>
inline error decode_range_chunks(InIt cur, InIt last, bool alpha_stream, const geometry& g,
                                Out& target, std::uint64_t& emitted, std::true_type) {
    return decode_direct_ptr<OutFmt>(static_cast<const std::uint8_t*>(cur),
        static_cast<const std::uint8_t*>(last), alpha_stream, g, target, emitted);
}

template <int OutFmt, class InIt, class Out>
inline error decode_range_chunks(InIt cur, InIt last, bool alpha_stream, const geometry& g,
                                Out& target, std::uint64_t& emitted, std::false_type) {
    iter_reader<InIt> r{cur, last};
    return decode_direct<OutFmt>(r, alpha_stream, g, target, emitted);
}

} // namespace detail

inline result encode(const desc& image, bytes_view y, bytes_view u, bytes_view v,
                     byte_buffer out) noexcept {
    if (!detail::valid_desc(image) || image.format != static_cast<std::uint8_t>(yuv420p)) {
        return result{error::invalid_argument, 0};
    }
    if (!detail::view_param_ok(y) || !detail::view_param_ok(u) || !detail::view_param_ok(v) ||
        !detail::buffer_param_ok(out)) {
        return result{error::invalid_argument, 0};
    }
    std::uint64_t bound;
    if (!detail::compute_encode_bound(image, bound)) return result{error::size_overflow, 0};
    if (static_cast<std::uint64_t>(out.size) < bound) return result{error::buffer_too_small, 0};
    detail::geometry g;
    if (!detail::make_geometry(image.width, image.height, g)) return result{error::size_overflow, 0};
    detail::plane_sizes ps;
    if (!detail::compute_plane_sizes(g, static_cast<std::uint8_t>(yuv420p), ps)) {
        return result{error::size_overflow, 0};
    }
    if (static_cast<std::uint64_t>(y.size) != ps.y ||
        static_cast<std::uint64_t>(u.size) != ps.u ||
        static_cast<std::uint64_t>(v.size) != ps.v) {
        return result{error::wrong_size, 0};
    }
    detail::ptr_access ya{y.data}, ua{u.data}, va{v.data};
    using reader_t = detail::block_reader<yuv420p, detail::ptr_access, detail::ptr_access,
                                           detail::ptr_access, detail::ptr_access, detail::ptr_access>;
    reader_t rd{ya, ua, va, ya, ua, g.width, g.cw, g.height};
    detail::enc_state st;
    detail::init_enc_state(st);
    std::uint64_t written = 0;
    if (((image.width | image.height) & 1u) == 0u) {
        detail::encode_planes_ptr<yuv420p>(y.data, u.data, v.data, nullptr, nullptr, g, image, out.data, written);
    } else {
        detail::raw_writer w{out.data, 0};
        detail::write_encoded_header(image, w);
        detail::encode_all_blocks<yuv420p>(st, rd, g, w);
        written = w.count;
    }
    return result{error::ok, written};
}

inline result encode(const desc& image, bytes_view y, bytes_view u, bytes_view v,
                     bytes_view a, byte_buffer out) noexcept {
    if (!detail::valid_desc(image) || image.format != static_cast<std::uint8_t>(yuva420p)) {
        return result{error::invalid_argument, 0};
    }
    if (!detail::view_param_ok(y) || !detail::view_param_ok(u) || !detail::view_param_ok(v) ||
        !detail::view_param_ok(a) || !detail::buffer_param_ok(out)) {
        return result{error::invalid_argument, 0};
    }
    std::uint64_t bound;
    if (!detail::compute_encode_bound(image, bound)) return result{error::size_overflow, 0};
    if (static_cast<std::uint64_t>(out.size) < bound) return result{error::buffer_too_small, 0};
    detail::geometry g;
    if (!detail::make_geometry(image.width, image.height, g)) return result{error::size_overflow, 0};
    detail::plane_sizes ps;
    if (!detail::compute_plane_sizes(g, static_cast<std::uint8_t>(yuva420p), ps)) {
        return result{error::size_overflow, 0};
    }
    if (static_cast<std::uint64_t>(y.size) != ps.y ||
        static_cast<std::uint64_t>(u.size) != ps.u ||
        static_cast<std::uint64_t>(v.size) != ps.v ||
        static_cast<std::uint64_t>(a.size) != ps.a) {
        return result{error::wrong_size, 0};
    }
    detail::ptr_access ya{y.data}, ua{u.data}, va{v.data}, aa{a.data};
    using reader_t = detail::block_reader<yuva420p, detail::ptr_access, detail::ptr_access,
                                           detail::ptr_access, detail::ptr_access, detail::ptr_access>;
    reader_t rd{ya, ua, va, aa, ua, g.width, g.cw, g.height};
    detail::enc_state st;
    detail::init_enc_state(st);
    std::uint64_t written = 0;
    if (((image.width | image.height) & 1u) == 0u) {
        detail::encode_planes_ptr<yuva420p>(y.data, u.data, v.data, a.data, nullptr, g, image, out.data, written);
    } else {
        detail::raw_writer w{out.data, 0};
        detail::write_encoded_header(image, w);
        detail::encode_all_blocks<yuva420p>(st, rd, g, w);
        written = w.count;
    }
    return result{error::ok, written};
}

inline result encode(const desc& image, bytes_view y, bytes_view uv,
                     byte_buffer out) noexcept {
    if (!detail::valid_desc(image) || image.format != static_cast<std::uint8_t>(nv12)) {
        return result{error::invalid_argument, 0};
    }
    if (!detail::view_param_ok(y) || !detail::view_param_ok(uv) ||
        !detail::buffer_param_ok(out)) {
        return result{error::invalid_argument, 0};
    }
    std::uint64_t bound;
    if (!detail::compute_encode_bound(image, bound)) return result{error::size_overflow, 0};
    if (static_cast<std::uint64_t>(out.size) < bound) return result{error::buffer_too_small, 0};
    detail::geometry g;
    if (!detail::make_geometry(image.width, image.height, g)) return result{error::size_overflow, 0};
    detail::plane_sizes ps;
    if (!detail::compute_plane_sizes(g, static_cast<std::uint8_t>(nv12), ps)) {
        return result{error::size_overflow, 0};
    }
    if (static_cast<std::uint64_t>(y.size) != ps.y ||
        static_cast<std::uint64_t>(uv.size) != ps.uv) {
        return result{error::wrong_size, 0};
    }
    detail::ptr_access ya{y.data}, uva{uv.data};
    using reader_t = detail::block_reader<nv12, detail::ptr_access, detail::ptr_access,
                                           detail::ptr_access, detail::ptr_access, detail::ptr_access>;
    reader_t rd{ya, uva, uva, ya, uva, g.width, g.cw, g.height};
    detail::enc_state st;
    detail::init_enc_state(st);
    std::uint64_t written = 0;
    if (((image.width | image.height) & 1u) == 0u) {
        detail::encode_planes_ptr<nv12>(y.data, nullptr, nullptr, nullptr, uv.data, g, image, out.data, written);
    } else {
        detail::raw_writer w{out.data, 0};
        detail::write_encoded_header(image, w);
        detail::encode_all_blocks<nv12>(st, rd, g, w);
        written = w.count;
    }
    return result{error::ok, written};
}

inline result decode(bytes_view encoded, desc& image,
                     byte_buffer y, byte_buffer u, byte_buffer v) noexcept {
    return detail::decode_whole_impl<yuv420p>(encoded, image, y, u, v, byte_buffer{nullptr, 0});
}

inline result decode(bytes_view encoded, desc& image,
                     byte_buffer y, byte_buffer u, byte_buffer v, byte_buffer a) noexcept {
    return detail::decode_whole_impl<yuva420p>(encoded, image, y, u, v, a);
}

inline result decode(bytes_view encoded, desc& image,
                     byte_buffer y, byte_buffer uv) noexcept {
    return detail::decode_whole_impl<nv12>(encoded, image, y, uv, byte_buffer{nullptr, 0},
                                          byte_buffer{nullptr, 0});
}

template <class YIt, class UIt, class VIt, class OutIt>
range_result<OutIt> encode_range(const desc& image,
    YIt y_first, YIt y_last, UIt u_first, UIt u_last,
    VIt v_first, VIt v_last, OutIt out) {
    static_assert(detail::is_random_access_input_byte<YIt>::value,
        "qoypp::encode_range Y iterator must be a random-access byte input iterator");
    static_assert(detail::is_random_access_input_byte<UIt>::value,
        "qoypp::encode_range U iterator must be a random-access byte input iterator");
    static_assert(detail::is_random_access_input_byte<VIt>::value,
        "qoypp::encode_range V iterator must be a random-access byte input iterator");
    static_assert(detail::is_output_byte_target<OutIt>::value,
        "qoypp::encode_range output iterator must accept std::uint8_t");
    if (!detail::valid_desc(image) || image.format != static_cast<std::uint8_t>(yuv420p)) {
        return range_result<OutIt>{error::invalid_argument, 0, out};
    }
    std::uint64_t bound;
    if (!detail::compute_encode_bound(image, bound)) {
        return range_result<OutIt>{error::size_overflow, 0, out};
    }
    detail::geometry g;
    if (!detail::make_geometry(image.width, image.height, g)) {
        return range_result<OutIt>{error::size_overflow, 0, out};
    }
    detail::plane_sizes ps;
    std::uint64_t dy, du, dv;
    if (!detail::compute_plane_sizes(g, static_cast<std::uint8_t>(yuv420p), ps) ||
        !detail::iter_distance_u64(y_first, y_last, dy) ||
        !detail::iter_distance_u64(u_first, u_last, du) ||
        !detail::iter_distance_u64(v_first, v_last, dv) ||
        dy != ps.y || du != ps.u || dv != ps.v) {
        return range_result<OutIt>{error::wrong_size, 0, out};
    }
    const bool ptr_inputs = detail::is_byte_ptr<YIt>::value && detail::is_byte_ptr<UIt>::value &&
        detail::is_byte_ptr<VIt>::value && std::is_same<OutIt, std::uint8_t*>::value;
    return detail::encode_range_yuv_impl(image, g, y_first, u_first, v_first, out,
        std::integral_constant<bool, ptr_inputs>());
}

template <class YIt, class UIt, class VIt, class AIt, class OutIt>
range_result<OutIt> encode_range(const desc& image,
    YIt y_first, YIt y_last, UIt u_first, UIt u_last,
    VIt v_first, VIt v_last, AIt a_first, AIt a_last, OutIt out) {
    static_assert(detail::is_random_access_input_byte<YIt>::value,
        "qoypp::encode_range Y iterator must be a random-access byte input iterator");
    static_assert(detail::is_random_access_input_byte<UIt>::value,
        "qoypp::encode_range U iterator must be a random-access byte input iterator");
    static_assert(detail::is_random_access_input_byte<VIt>::value,
        "qoypp::encode_range V iterator must be a random-access byte input iterator");
    static_assert(detail::is_random_access_input_byte<AIt>::value,
        "qoypp::encode_range A iterator must be a random-access byte input iterator");
    static_assert(detail::is_output_byte_target<OutIt>::value,
        "qoypp::encode_range output iterator must accept std::uint8_t");
    if (!detail::valid_desc(image) || image.format != static_cast<std::uint8_t>(yuva420p)) {
        return range_result<OutIt>{error::invalid_argument, 0, out};
    }
    std::uint64_t bound;
    if (!detail::compute_encode_bound(image, bound)) {
        return range_result<OutIt>{error::size_overflow, 0, out};
    }
    detail::geometry g;
    if (!detail::make_geometry(image.width, image.height, g)) {
        return range_result<OutIt>{error::size_overflow, 0, out};
    }
    detail::plane_sizes ps;
    std::uint64_t dy, du, dv, da;
    if (!detail::compute_plane_sizes(g, static_cast<std::uint8_t>(yuva420p), ps) ||
        !detail::iter_distance_u64(y_first, y_last, dy) ||
        !detail::iter_distance_u64(u_first, u_last, du) ||
        !detail::iter_distance_u64(v_first, v_last, dv) ||
        !detail::iter_distance_u64(a_first, a_last, da) ||
        dy != ps.y || du != ps.u || dv != ps.v || da != ps.a) {
        return range_result<OutIt>{error::wrong_size, 0, out};
    }
    const bool ptr_inputs = detail::is_byte_ptr<YIt>::value && detail::is_byte_ptr<UIt>::value &&
        detail::is_byte_ptr<VIt>::value && detail::is_byte_ptr<AIt>::value &&
        std::is_same<OutIt, std::uint8_t*>::value;
    return detail::encode_range_yuva_impl(image, g, y_first, u_first, v_first, a_first, out,
        std::integral_constant<bool, ptr_inputs>());
}

template <class YIt, class UVIt, class OutIt>
range_result<OutIt> encode_range(const desc& image,
    YIt y_first, YIt y_last, UVIt uv_first, UVIt uv_last, OutIt out) {
    static_assert(detail::is_random_access_input_byte<YIt>::value,
        "qoypp::encode_range Y iterator must be a random-access byte input iterator");
    static_assert(detail::is_random_access_input_byte<UVIt>::value,
        "qoypp::encode_range UV iterator must be a random-access byte input iterator");
    static_assert(detail::is_output_byte_target<OutIt>::value,
        "qoypp::encode_range output iterator must accept std::uint8_t");
    if (!detail::valid_desc(image) || image.format != static_cast<std::uint8_t>(nv12)) {
        return range_result<OutIt>{error::invalid_argument, 0, out};
    }
    std::uint64_t bound;
    if (!detail::compute_encode_bound(image, bound)) {
        return range_result<OutIt>{error::size_overflow, 0, out};
    }
    detail::geometry g;
    if (!detail::make_geometry(image.width, image.height, g)) {
        return range_result<OutIt>{error::size_overflow, 0, out};
    }
    detail::plane_sizes ps;
    std::uint64_t dy, duv;
    if (!detail::compute_plane_sizes(g, static_cast<std::uint8_t>(nv12), ps) ||
        !detail::iter_distance_u64(y_first, y_last, dy) ||
        !detail::iter_distance_u64(uv_first, uv_last, duv) ||
        dy != ps.y || duv != ps.uv) {
        return range_result<OutIt>{error::wrong_size, 0, out};
    }
    const bool ptr_inputs = detail::is_byte_ptr<YIt>::value && detail::is_byte_ptr<UVIt>::value &&
        std::is_same<OutIt, std::uint8_t*>::value;
    return detail::encode_range_nv12_impl(image, g, y_first, uv_first, out,
        std::integral_constant<bool, ptr_inputs>());
}

template <class InIt, class YOut, class UOut, class VOut>
decode_range_result<YOut, UOut, VOut> decode_range(
    InIt first, InIt last, YOut y, UOut u, VOut v, desc* image) {
    static_assert(detail::is_plain_input_byte<InIt>::value,
        "qoypp::decode_range input iterator must be a byte input iterator");
    static_assert(detail::is_random_access_output_byte<YOut>::value,
        "qoypp::decode_range Y output iterator must be a random-access byte output iterator");
    static_assert(detail::is_random_access_output_byte<UOut>::value,
        "qoypp::decode_range U output iterator must be a random-access byte output iterator");
    static_assert(detail::is_random_access_output_byte<VOut>::value,
        "qoypp::decode_range V output iterator must be a random-access byte output iterator");
    detail::iter_reader<InIt> r{first, last};
    std::uint8_t hdr[14];
    for (std::size_t i = 0; i < 14; ++i) {
        if (!r.next(hdr[i])) {
            return decode_range_result<YOut, UOut, VOut>{error::truncated, 0, std::tuple<YOut, UOut, VOut>(y, u, v)};
        }
    }
    desc parsed;
    error e = detail::parse_header(hdr, parsed);
    if (e != error::ok) {
        return decode_range_result<YOut, UOut, VOut>{e, 0, std::tuple<YOut, UOut, VOut>(y, u, v)};
    }
    if (image != nullptr) *image = parsed;
    detail::geometry g;
    if (!detail::make_geometry(parsed.width, parsed.height, g)) {
        return decode_range_result<YOut, UOut, VOut>{error::size_overflow, 0, std::tuple<YOut, UOut, VOut>(y, u, v)};
    }
    detail::plane_sizes ps;
    if (!detail::compute_plane_sizes(g, static_cast<std::uint8_t>(yuv420p), ps)) {
        return decode_range_result<YOut, UOut, VOut>{error::size_overflow, 0, std::tuple<YOut, UOut, VOut>(y, u, v)};
    }
    detail::iter_target<YOut, UOut, VOut, VOut> target{y, u, v, v};
    const bool alpha_stream = parsed.format == yuva420p;
    std::uint64_t emitted = 0;
    e = detail::decode_range_chunks<yuv420p>(r.cur, last, alpha_stream, g, target, emitted,
        std::integral_constant<bool, detail::is_byte_ptr<InIt>::value>());
    const detail::write_counts cnt = detail::counts_for_blocks<yuv420p>(g, emitted);
    const std::uint64_t total = detail::counts_total<yuv420p>(cnt);
    return decode_range_result<YOut, UOut, VOut>{e, total,
        std::tuple<YOut, UOut, VOut>(detail::advance_out(y, cnt.y),
                                     detail::advance_out(u, cnt.u),
                                     detail::advance_out(v, cnt.v))};
}

template <class InIt, class YOut, class UOut, class VOut, class AOut>
decode_range_result<YOut, UOut, VOut, AOut> decode_range(
    InIt first, InIt last, YOut y, UOut u, VOut v, AOut a, desc* image) {
    static_assert(detail::is_plain_input_byte<InIt>::value,
        "qoypp::decode_range input iterator must be a byte input iterator");
    static_assert(detail::is_random_access_output_byte<YOut>::value,
        "qoypp::decode_range Y output iterator must be a random-access byte output iterator");
    static_assert(detail::is_random_access_output_byte<UOut>::value,
        "qoypp::decode_range U output iterator must be a random-access byte output iterator");
    static_assert(detail::is_random_access_output_byte<VOut>::value,
        "qoypp::decode_range V output iterator must be a random-access byte output iterator");
    static_assert(detail::is_random_access_output_byte<AOut>::value,
        "qoypp::decode_range A output iterator must be a random-access byte output iterator");
    detail::iter_reader<InIt> r{first, last};
    std::uint8_t hdr[14];
    for (std::size_t i = 0; i < 14; ++i) {
        if (!r.next(hdr[i])) {
            return decode_range_result<YOut, UOut, VOut, AOut>{error::truncated, 0,
                std::tuple<YOut, UOut, VOut, AOut>(y, u, v, a)};
        }
    }
    desc parsed;
    error e = detail::parse_header(hdr, parsed);
    if (e != error::ok) {
        return decode_range_result<YOut, UOut, VOut, AOut>{e, 0,
            std::tuple<YOut, UOut, VOut, AOut>(y, u, v, a)};
    }
    if (image != nullptr) *image = parsed;
    detail::geometry g;
    if (!detail::make_geometry(parsed.width, parsed.height, g)) {
        return decode_range_result<YOut, UOut, VOut, AOut>{error::size_overflow, 0,
            std::tuple<YOut, UOut, VOut, AOut>(y, u, v, a)};
    }
    detail::plane_sizes ps;
    if (!detail::compute_plane_sizes(g, static_cast<std::uint8_t>(yuva420p), ps)) {
        return decode_range_result<YOut, UOut, VOut, AOut>{error::size_overflow, 0,
            std::tuple<YOut, UOut, VOut, AOut>(y, u, v, a)};
    }
    detail::iter_target<YOut, UOut, VOut, AOut> target{y, u, v, a};
    const bool alpha_stream = parsed.format == yuva420p;
    std::uint64_t emitted = 0;
    e = detail::decode_range_chunks<yuva420p>(r.cur, last, alpha_stream, g, target, emitted,
        std::integral_constant<bool, detail::is_byte_ptr<InIt>::value>());
    const detail::write_counts cnt = detail::counts_for_blocks<yuva420p>(g, emitted);
    const std::uint64_t total = detail::counts_total<yuva420p>(cnt);
    return decode_range_result<YOut, UOut, VOut, AOut>{e, total,
        std::tuple<YOut, UOut, VOut, AOut>(detail::advance_out(y, cnt.y),
                                           detail::advance_out(u, cnt.u),
                                           detail::advance_out(v, cnt.v),
                                           detail::advance_out(a, cnt.a))};
}

template <class InIt, class YOut, class UVOut>
decode_range_result<YOut, UVOut> decode_range(
    InIt first, InIt last, YOut y, UVOut uv, desc* image) {
    static_assert(detail::is_plain_input_byte<InIt>::value,
        "qoypp::decode_range input iterator must be a byte input iterator");
    static_assert(detail::is_random_access_output_byte<YOut>::value,
        "qoypp::decode_range Y output iterator must be a random-access byte output iterator");
    static_assert(detail::is_random_access_output_byte<UVOut>::value,
        "qoypp::decode_range UV output iterator must be a random-access byte output iterator");
    detail::iter_reader<InIt> r{first, last};
    std::uint8_t hdr[14];
    for (std::size_t i = 0; i < 14; ++i) {
        if (!r.next(hdr[i])) {
            return decode_range_result<YOut, UVOut>{error::truncated, 0, std::tuple<YOut, UVOut>(y, uv)};
        }
    }
    desc parsed;
    error e = detail::parse_header(hdr, parsed);
    if (e != error::ok) {
        return decode_range_result<YOut, UVOut>{e, 0, std::tuple<YOut, UVOut>(y, uv)};
    }
    if (image != nullptr) *image = parsed;
    detail::geometry g;
    if (!detail::make_geometry(parsed.width, parsed.height, g)) {
        return decode_range_result<YOut, UVOut>{error::size_overflow, 0, std::tuple<YOut, UVOut>(y, uv)};
    }
    detail::plane_sizes ps;
    if (!detail::compute_plane_sizes(g, static_cast<std::uint8_t>(nv12), ps)) {
        return decode_range_result<YOut, UVOut>{error::size_overflow, 0, std::tuple<YOut, UVOut>(y, uv)};
    }
    detail::iter_target<YOut, UVOut, UVOut, UVOut> target{y, uv, uv, uv};
    const bool alpha_stream = parsed.format == yuva420p;
    std::uint64_t emitted = 0;
    e = detail::decode_range_chunks<nv12>(r.cur, last, alpha_stream, g, target, emitted,
        std::integral_constant<bool, detail::is_byte_ptr<InIt>::value>());
    const detail::write_counts cnt = detail::counts_for_blocks<nv12>(g, emitted);
    const std::uint64_t total = detail::counts_total<nv12>(cnt);
    return decode_range_result<YOut, UVOut>{e, total,
        std::tuple<YOut, UVOut>(detail::advance_out(y, cnt.y), detail::advance_out(uv, cnt.uv))};
}

namespace detail {

enum class stream_state : std::uint8_t { active, finished, failed, moved };
enum class dec_phase : std::uint8_t { header, chunks, eof, done };

struct slice_ptrs {
    const std::uint8_t* y;
    std::size_t ys;
    const std::uint8_t* u;
    std::size_t us;
    const std::uint8_t* v;
    std::size_t vs;
    const std::uint8_t* a;
    std::size_t as;
    const std::uint8_t* uv;
    std::size_t uvs;
};

inline bool ptr_len_ok(const std::uint8_t* p, std::size_t n) noexcept {
    return !(p == nullptr && n != 0);
}

inline error check_slice_lengths(const geometry& g, std::uint64_t rows_done, std::uint8_t fmt,
                                 std::uint64_t ys, std::uint64_t us, std::uint64_t vs,
                                 std::uint64_t as, std::uint64_t uvs,
                                 std::uint64_t& k, std::uint64_t& rows_covered) noexcept {
    k = 0;
    rows_covered = 0;
    const bool alpha = fmt == static_cast<std::uint8_t>(yuva420p);
    if (fmt == static_cast<std::uint8_t>(nv12)) {
        if (ys == 0 && uvs == 0) return error::ok;
    } else {
        if (ys == 0 && us == 0 && vs == 0 && (!alpha || as == 0)) return error::ok;
    }
    if (rows_done > g.ch) return error::wrong_size;
    const std::uint64_t remaining = g.ch - rows_done;
    if (remaining == 0) return error::wrong_size;
    if (fmt == static_cast<std::uint8_t>(nv12)) {
        std::uint64_t den;
        if (!mul_u64(g.cw, 2u, den) || den == 0 || (uvs % den) != 0) return error::wrong_size;
        k = uvs / den;
    } else {
        if ((us % g.cw) != 0) return error::wrong_size;
        k = us / g.cw;
    }
    if (k == 0 || k > remaining) return error::wrong_size;
    std::uint64_t rows_start = rows_done * 2u;
    if (rows_start > g.height) rows_start = g.height;
    std::uint64_t rows_end = (rows_done + k) * 2u;
    if (rows_end > g.height) rows_end = g.height;
    rows_covered = rows_end - rows_start;
    std::uint64_t expected_y;
    std::uint64_t expected_c;
    if (!mul_u64(rows_covered, g.width, expected_y) || !mul_u64(k, g.cw, expected_c)) {
        return error::wrong_size;
    }
    if (fmt == static_cast<std::uint8_t>(nv12)) {
        std::uint64_t expected_uv;
        if (!mul_u64(expected_c, 2u, expected_uv)) return error::wrong_size;
        if (ys != expected_y || uvs != expected_uv) return error::wrong_size;
        return error::ok;
    }
    if (ys != expected_y || us != expected_c || vs != expected_c) return error::wrong_size;
    if (alpha && as != expected_y) return error::wrong_size;
    return error::ok;
}

inline bool slice_worst_bytes(const geometry& g, std::uint64_t k, bool alpha,
                              std::uint64_t& out) noexcept {
    std::uint64_t blocks;
    std::uint64_t bytes;
    if (!mul_u64(k, g.cw, blocks)) return false;
    if (!mul_u64(blocks, alpha ? 12u : 7u, bytes)) return false;
    return add_u64(3u, bytes, out);
}

template <class Sink>
struct is_buffer_sink : std::is_same<typename std::remove_cv<Sink>::type, buffer_sink> {};


template <int Fmt>
QOYPP_DETAIL_NOINLINE void encode_rows_ptr_writer_edge(const std::uint8_t* y, const std::uint8_t* u,
    const std::uint8_t* v, const std::uint8_t* a, const std::uint8_t* uv, const geometry& g,
    std::uint64_t k, std::uint64_t rows_covered, enc_state& st, raw_writer& w) {
    const bool alpha = Fmt == yuva420p;
    ptr_access ya{y}, ua{u}, va{v}, aa{Fmt == yuva420p ? a : y}, uva{uv};
    using reader_t = block_reader<Fmt, ptr_access, ptr_access, ptr_access, ptr_access, ptr_access>;
    const reader_t rd{ya, ua, va, aa, uva, g.width, g.cw, rows_covered};
    for (std::uint64_t j = 0; j < k; ++j) {
        for (std::uint64_t bx = 0; bx < g.cw; ++bx) {
            const block cur = rd.read(bx, j);
            encode_block_ptr_pending(st, cur, alpha, w.p);
        }
    }
}

template <int Fmt>
QOYPP_DETAIL_FORCE_INLINE void encode_rows_ptr_writer(const std::uint8_t* y, const std::uint8_t* u,
    const std::uint8_t* v, const std::uint8_t* a, const std::uint8_t* uv, const geometry& g,
    std::uint64_t k, std::uint64_t rows_covered, enc_state& st, raw_writer& w) {
    const bool alpha = Fmt == yuva420p;
    if ((g.width & 1u) == 0u && rows_covered == k * 2u) {
        for (std::uint64_t j = 0; j < k; ++j) {
            const std::uint8_t* const yt = y + (j * 2u) * g.width;
            const std::uint8_t* const yb = yt + g.width;
            const std::uint8_t* ur = nullptr;
            const std::uint8_t* vr = nullptr;
            const std::uint8_t* uvr = nullptr;
            if (Fmt == nv12) uvr = uv + (j * g.cw) * 2u;
            else { ur = u + j * g.cw; vr = v + j * g.cw; }
            const std::uint8_t* at = nullptr;
            const std::uint8_t* ab = nullptr;
            if (alpha) { at = a + (j * 2u) * g.width; ab = at + g.width; }
            std::uint64_t bx = 0;
            for (; bx + 1u < g.cw; bx += 2u) {
                const std::uint64_t x = bx * 2u;
                block c0, c1;
                load_quad(yt + x, c0.y0, c0.y2, c1.y0, c1.y2);
                load_quad(yb + x, c0.y1, c0.y3, c1.y1, c1.y3);
                if (Fmt == nv12) load_quad(uvr + bx * 2u, c0.cb, c0.cr, c1.cb, c1.cr);
                else { load_pair(ur + bx, c0.cb, c1.cb); load_pair(vr + bx, c0.cr, c1.cr); }
                if (alpha) {
                    load_quad(at + x, c0.a0, c0.a2, c1.a0, c1.a2);
                    load_quad(ab + x, c0.a1, c0.a3, c1.a1, c1.a3);
                } else {
                    c0.a0 = c0.a1 = c0.a2 = c0.a3 = 255;
                    c1.a0 = c1.a1 = c1.a2 = c1.a3 = 255;
                }
                encode_block_ptr_pending(st, c0, alpha, w.p);
                encode_block_ptr_pending(st, c1, alpha, w.p);
            }
            if (bx < g.cw) {
                const std::uint64_t x = bx * 2u;
                block cur;
                load_pair(yt + x, cur.y0, cur.y2);
                load_pair(yb + x, cur.y1, cur.y3);
                if (Fmt == nv12) load_pair(uvr + bx * 2u, cur.cb, cur.cr);
                else { cur.cb = ur[bx]; cur.cr = vr[bx]; }
                if (alpha) {
                    load_pair(at + x, cur.a0, cur.a2);
                    load_pair(ab + x, cur.a1, cur.a3);
                } else {
                    cur.a0 = cur.a1 = cur.a2 = cur.a3 = 255;
                }
                encode_block_ptr_pending(st, cur, alpha, w.p);
            }
        }
        return;
    }
    encode_rows_ptr_writer_edge<Fmt>(y, u, v, a, uv, g, k, rows_covered, st, w);
}

template <int Fmt, class YIt, class UIt, class VIt, class AIt, class UVIt>
QOYPP_DETAIL_NOINLINE void encode_rows_iter_writer_edge(YIt y_first, UIt u_first, VIt v_first,
    AIt a_first, UVIt uv_first, const geometry& g, std::uint64_t k, std::uint64_t rows_covered,
    enc_state& st, raw_writer& w) {
    const bool alpha = Fmt == yuva420p;
    using reader_t = block_reader<Fmt, iter_access<YIt>, iter_access<UIt>, iter_access<VIt>,
                                  iter_access<AIt>, iter_access<UVIt>>;
    const reader_t rd{{y_first}, {u_first}, {v_first}, {a_first}, {uv_first}, g.width, g.cw, rows_covered};
    for (std::uint64_t j = 0; j < k; ++j) {
        for (std::uint64_t bx = 0; bx < g.cw; ++bx) {
            const block cur = rd.read(bx, j);
            encode_block_ptr_pending(st, cur, alpha, w.p);
        }
    }
}

template <int Fmt, class YIt, class UIt, class VIt, class AIt, class UVIt>
QOYPP_DETAIL_FORCE_INLINE void encode_rows_iter_writer(YIt y_first, UIt u_first, VIt v_first,
    AIt a_first, UVIt uv_first, const geometry& g, std::uint64_t k, std::uint64_t rows_covered,
    enc_state& st, raw_writer& w) {
    const bool alpha = Fmt == yuva420p;
    if ((g.width & 1u) == 0u && rows_covered == k * 2u) {
        for (std::uint64_t j = 0; j < k; ++j) {
            YIt yt = y_first + static_cast<std::ptrdiff_t>((j * 2u) * g.width);
            YIt yb = yt + static_cast<std::ptrdiff_t>(g.width);
            UIt ur = u_first;
            UIt vr = v_first;
            UVIt uvr = uv_first;
            if (Fmt == nv12) uvr = uv_first + static_cast<std::ptrdiff_t>((j * g.cw) * 2u);
            else { ur = u_first + static_cast<std::ptrdiff_t>(j * g.cw); vr = v_first + static_cast<std::ptrdiff_t>(j * g.cw); }
            AIt at = a_first;
            AIt ab = a_first;
            if (alpha) {
                at = a_first + static_cast<std::ptrdiff_t>((j * 2u) * g.width);
                ab = at + static_cast<std::ptrdiff_t>(g.width);
            }
            for (std::uint64_t bx = 0; bx < g.cw; ++bx) {
                block cur;
                cur.y0 = static_cast<std::uint8_t>(*yt);
                cur.y2 = static_cast<std::uint8_t>(*(yt + 1));
                cur.y1 = static_cast<std::uint8_t>(*yb);
                cur.y3 = static_cast<std::uint8_t>(*(yb + 1));
                yt = yt + 2;
                yb = yb + 2;
                if (Fmt == nv12) {
                    cur.cb = static_cast<std::uint8_t>(*uvr);
                    cur.cr = static_cast<std::uint8_t>(*(uvr + 1));
                    uvr = uvr + 2;
                } else {
                    cur.cb = static_cast<std::uint8_t>(*ur);
                    cur.cr = static_cast<std::uint8_t>(*vr);
                    ++ur;
                    ++vr;
                }
                if (alpha) {
                    cur.a0 = static_cast<std::uint8_t>(*at);
                    cur.a2 = static_cast<std::uint8_t>(*(at + 1));
                    cur.a1 = static_cast<std::uint8_t>(*ab);
                    cur.a3 = static_cast<std::uint8_t>(*(ab + 1));
                    at = at + 2;
                    ab = ab + 2;
                } else {
                    cur.a0 = cur.a1 = cur.a2 = cur.a3 = 255;
                }
                encode_block_ptr_pending(st, cur, alpha, w.p);
            }
        }
        return;
    }
    encode_rows_iter_writer_edge<Fmt>(y_first, u_first, v_first, a_first, uv_first, g, k, rows_covered, st, w);
}

template <int Fmt, class Sink>
inline bool try_append_direct_slice(Sink&, const slice_ptrs&, std::uint64_t, std::uint64_t,
                                    const geometry&, enc_state&, std::uint64_t&, std::uint64_t&,
                                    std::false_type) noexcept {
    return false;
}

template <int Fmt, class Sink>
inline bool try_append_direct_slice(Sink& sink, const slice_ptrs& s, std::uint64_t k,
                                    std::uint64_t rows_covered, const geometry& g, enc_state& st,
                                    std::uint64_t& output_written, std::uint64_t& rows_done,
                                    std::true_type) noexcept {
    std::uint64_t worst;
    if (!slice_worst_bytes(g, k, Fmt == yuva420p, worst)) return false;
    if (!buffer_sink_access::has_buffer(sink)) return false;
    if (static_cast<std::uint64_t>(buffer_sink_access::remaining(sink)) < worst) return false;
    std::uint8_t* const base = buffer_sink_access::tail(sink);
    raw_writer w{base, 0};
    enc_state local = st;
    encode_rows_ptr_writer<Fmt>(s.y, s.u, s.v, s.a, s.uv, g, k, rows_covered, local, w);
    st = local;
    const std::uint64_t written = static_cast<std::uint64_t>(w.p - base);
    buffer_sink_access::advance(sink, static_cast<std::size_t>(written));
    output_written += written;
    rows_done += k;
    return true;
}

template <int Fmt, class Sink, class YIt, class UIt, class VIt, class AIt, class UVIt>
inline bool try_append_direct_iter_slice(Sink&, YIt, UIt, VIt, AIt, UVIt, std::uint64_t,
                                         std::uint64_t, const geometry&, enc_state&,
                                         std::uint64_t&, std::uint64_t&, std::false_type) {
    return false;
}

template <int Fmt, class Sink, class YIt, class UIt, class VIt, class AIt, class UVIt>
inline bool try_append_direct_iter_slice(Sink& sink, YIt y_first, UIt u_first, VIt v_first,
                                         AIt a_first, UVIt uv_first, std::uint64_t k,
                                         std::uint64_t rows_covered, const geometry& g,
                                         enc_state& st, std::uint64_t& live,
                                         std::uint64_t& rows_done, std::true_type) {
    std::uint64_t worst;
    if (!slice_worst_bytes(g, k, Fmt == yuva420p, worst)) return false;
    if (!buffer_sink_access::has_buffer(sink)) return false;
    if (static_cast<std::uint64_t>(buffer_sink_access::remaining(sink)) < worst) return false;
    std::uint8_t* const base = buffer_sink_access::tail(sink);
    raw_writer w{base, 0};
    enc_state local = st;
    try {
        encode_rows_iter_writer<Fmt>(y_first, u_first, v_first, a_first, uv_first, g, k, rows_covered, local, w);
    } catch (...) {
        const std::uint64_t written = static_cast<std::uint64_t>(w.p - base);
        buffer_sink_access::advance(sink, static_cast<std::size_t>(written));
        live += written;
        throw;
    }
    st = local;
    const std::uint64_t written = static_cast<std::uint64_t>(w.p - base);
    buffer_sink_access::advance(sink, static_cast<std::size_t>(written));
    live += written;
    rows_done += k;
    return true;
}

} // namespace detail

template <class Sink>
class encoder {
    static_assert(detail::is_valid_sink<Sink>::value,
        "qoypp::encoder Sink must provide bool write(const std::uint8_t*, std::size_t) noexcept");

public:
    encoder(const encoder&) = delete;
    encoder& operator=(const encoder&) = delete;

    encoder(encoder&& other) noexcept(std::is_nothrow_move_constructible<Sink>::value)
        : sink_(std::move(other.sink_)),
          state_(other.state_), first_error_(other.first_error_), finished_result_(other.finished_result_),
          image_(other.image_), geom_(other.geom_), est_(other.est_), rows_done_(other.rows_done_),
          output_written_(other.output_written_) {
        other.state_ = detail::stream_state::moved;
    }

    encoder& operator=(encoder&& other) noexcept(std::is_nothrow_move_assignable<Sink>::value) {
        if (this != &other) {
            sink_ = std::move(other.sink_);
            state_ = other.state_;
            first_error_ = other.first_error_;
            finished_result_ = other.finished_result_;
            image_ = other.image_;
            geom_ = other.geom_;
            est_ = other.est_;
            rows_done_ = other.rows_done_;
            output_written_ = other.output_written_;
            other.state_ = detail::stream_state::moved;
        }
        return *this;
    }

    error status() const noexcept {
        if (state_ == detail::stream_state::failed) return first_error_;
        if (state_ == detail::stream_state::moved) return error::invalid_state;
        return error::ok;
    }

    error append(const std::uint8_t* y, std::size_t y_size,
                 const std::uint8_t* u, std::size_t u_size,
                 const std::uint8_t* v, std::size_t v_size) noexcept {
        detail::slice_ptrs s = {y, y_size, u, u_size, v, v_size, nullptr, 0, nullptr, 0};
        return append_ptr<yuv420p>(s);
    }

    error append(const std::uint8_t* y, std::size_t y_size,
                 const std::uint8_t* u, std::size_t u_size,
                 const std::uint8_t* v, std::size_t v_size,
                 const std::uint8_t* a, std::size_t a_size) noexcept {
        detail::slice_ptrs s = {y, y_size, u, u_size, v, v_size, a, a_size, nullptr, 0};
        return append_ptr<yuva420p>(s);
    }

    error append(const std::uint8_t* y, std::size_t y_size,
                 const std::uint8_t* uv, std::size_t uv_size) noexcept {
        detail::slice_ptrs s = {y, y_size, nullptr, 0, nullptr, 0, nullptr, 0, uv, uv_size};
        return append_ptr<nv12>(s);
    }

    template <class YIt, class UIt, class VIt>
    error append(YIt y_first, YIt y_last, UIt u_first, UIt u_last,
                 VIt v_first, VIt v_last) {
        static_assert(detail::is_random_access_input_byte<YIt>::value,
            "qoypp::encoder::append Y iterator must be a random-access byte input iterator");
        static_assert(detail::is_random_access_input_byte<UIt>::value,
            "qoypp::encoder::append U iterator must be a random-access byte input iterator");
        static_assert(detail::is_random_access_input_byte<VIt>::value,
            "qoypp::encoder::append V iterator must be a random-access byte input iterator");
        return append_iter_yuv(y_first, y_last, u_first, u_last, v_first, v_last);
    }

    template <class YIt, class UIt, class VIt, class AIt>
    error append(YIt y_first, YIt y_last, UIt u_first, UIt u_last,
                 VIt v_first, VIt v_last, AIt a_first, AIt a_last) {
        static_assert(detail::is_random_access_input_byte<YIt>::value,
            "qoypp::encoder::append Y iterator must be a random-access byte input iterator");
        static_assert(detail::is_random_access_input_byte<UIt>::value,
            "qoypp::encoder::append U iterator must be a random-access byte input iterator");
        static_assert(detail::is_random_access_input_byte<VIt>::value,
            "qoypp::encoder::append V iterator must be a random-access byte input iterator");
        static_assert(detail::is_random_access_input_byte<AIt>::value,
            "qoypp::encoder::append A iterator must be a random-access byte input iterator");
        return append_iter_yuva(y_first, y_last, u_first, u_last, v_first, v_last, a_first, a_last);
    }

    template <class YIt, class UVIt>
    error append(YIt y_first, YIt y_last, UVIt uv_first, UVIt uv_last) {
        static_assert(detail::is_random_access_input_byte<YIt>::value,
            "qoypp::encoder::append Y iterator must be a random-access byte input iterator");
        static_assert(detail::is_random_access_input_byte<UVIt>::value,
            "qoypp::encoder::append UV iterator must be a random-access byte input iterator");
        return append_iter_nv12(y_first, y_last, uv_first, uv_last);
    }

    result end() noexcept {
        if (state_ == detail::stream_state::moved) return result{error::invalid_state, 0};
        if (state_ == detail::stream_state::finished) return finished_result_;
        if (state_ == detail::stream_state::failed) return result{first_error_, output_written_};
        if (rows_done_ != geom_.ch) {
            state_ = detail::stream_state::failed;
            first_error_ = error::wrong_size;
            return result{error::wrong_size, output_written_};
        }
        std::uint64_t live = output_written_;
        typename detail::sink_writer_for<Sink>::type w = detail::sink_writer_for<Sink>::make(sink_, &live);
        bool ok = detail::flush_run(est_, w);
        if (ok) {
            const std::uint8_t pad[8] = {0xFFu, 0xFFu, 0xFFu, 0xFFu, 0xFFu, 0xFFu, 0xFFu, 0xFFu};
            ok = w.write(pad, 8u);
        }
        if (!ok) {
            output_written_ = live;
            state_ = detail::stream_state::failed;
            first_error_ = error::sink_error;
            return result{error::sink_error, live};
        }
        output_written_ = live;
        state_ = detail::stream_state::finished;
        finished_result_ = result{error::ok, live};
        return finished_result_;
    }

private:
    encoder() = delete;

    template <class S>
    friend encoder<S> encode_begin(const desc&, S);

    encoder(const desc& image, Sink&& sink)
        : sink_(std::move(sink)), state_(detail::stream_state::active), first_error_(error::ok),
          finished_result_{error::ok, 0}, image_(image), rows_done_(0), output_written_(0) {
        geom_.width = geom_.height = geom_.cw = geom_.ch = geom_.total_blocks = 0;
        detail::init_enc_state(est_);
        if (!detail::valid_desc(image)) {
            state_ = detail::stream_state::failed;
            first_error_ = error::invalid_argument;
            return;
        }
        std::uint64_t bound;
        if (!detail::compute_encode_bound(image, bound) ||
            !detail::make_geometry(image.width, image.height, geom_)) {
            state_ = detail::stream_state::failed;
            first_error_ = error::size_overflow;
            return;
        }
        std::uint64_t live = 0;
        typename detail::sink_writer_for<Sink>::type w = detail::sink_writer_for<Sink>::make(sink_, &live);
        if (!detail::write_encoded_header(image, w)) {
            output_written_ = live;
            state_ = detail::stream_state::failed;
            first_error_ = error::sink_error;
            return;
        }
        output_written_ = live;
    }

    error state_error_append() const noexcept {
        if (state_ == detail::stream_state::moved) return error::invalid_state;
        if (state_ == detail::stream_state::finished) return error::invalid_state;
        if (state_ == detail::stream_state::failed) return first_error_;
        return error::ok;
    }

    error fail_append(error e) noexcept {
        state_ = detail::stream_state::failed;
        first_error_ = e;
        return e;
    }

    template <int Fmt>
    error append_ptr(const detail::slice_ptrs& s) noexcept {
        if (state_ != detail::stream_state::active) return state_error_append();
        if (image_.format != static_cast<std::uint8_t>(Fmt)) return fail_append(error::invalid_argument);
        bool bad;
        if (Fmt == nv12) {
            bad = !detail::ptr_len_ok(s.y, s.ys) || !detail::ptr_len_ok(s.uv, s.uvs);
        } else if (Fmt == yuva420p) {
            bad = !detail::ptr_len_ok(s.y, s.ys) || !detail::ptr_len_ok(s.u, s.us) ||
                  !detail::ptr_len_ok(s.v, s.vs) || !detail::ptr_len_ok(s.a, s.as);
        } else {
            bad = !detail::ptr_len_ok(s.y, s.ys) || !detail::ptr_len_ok(s.u, s.us) ||
                  !detail::ptr_len_ok(s.v, s.vs);
        }
        if (bad) return fail_append(error::invalid_argument);
        const std::uint64_t ys = static_cast<std::uint64_t>(s.ys);
        const std::uint64_t us = static_cast<std::uint64_t>(s.us);
        const std::uint64_t vs = static_cast<std::uint64_t>(s.vs);
        const std::uint64_t as = static_cast<std::uint64_t>(s.as);
        const std::uint64_t uvs = static_cast<std::uint64_t>(s.uvs);
        std::uint64_t k = 0, rows_covered = 0;
        const error ce = detail::check_slice_lengths(geom_, rows_done_, static_cast<std::uint8_t>(Fmt),
                                                     ys, us, vs, as, uvs, k, rows_covered);
        if (ce != error::ok) return fail_append(ce);
        if (k == 0) return error::ok;
        if (detail::try_append_direct_slice<Fmt>(sink_, s, k, rows_covered, geom_, est_,
                output_written_, rows_done_,
                std::integral_constant<bool, detail::is_buffer_sink<Sink>::value>())) {
            return error::ok;
        }
        detail::ptr_access ya{s.y}, ua{s.u}, va{s.v}, aa{Fmt == yuva420p ? s.a : s.y}, uva{s.uv};
        using reader_t = detail::block_reader<Fmt, detail::ptr_access, detail::ptr_access,
            detail::ptr_access, detail::ptr_access, detail::ptr_access>;
        reader_t rd{ya, ua, va, aa, uva, geom_.width, geom_.cw, rows_covered};
        return append_ptr_process<Fmt>(rd, k, std::integral_constant<bool, detail::is_buffer_sink<Sink>::value>());
    }

    template <int Fmt, class Reader>
    error append_ptr_process(const Reader& rd, std::uint64_t k, std::true_type) noexcept {
        detail::enc_state work = est_;
        std::uint64_t live = output_written_;
        detail::buffer_sink_writer w = {&sink_, &live};
        const bool ok = detail::encode_slice_blocks<Fmt>(work, rd, k, geom_, w);
        if (!ok) {
            output_written_ = live;
            return fail_append(error::sink_error);
        }
        est_ = work;
        rows_done_ += k;
        output_written_ = live;
        return error::ok;
    }

    template <int Fmt, class Reader>
    error append_ptr_process(const Reader& rd, std::uint64_t k, std::false_type) noexcept {
        detail::enc_state work = est_;
        std::uint64_t live = output_written_;
        typename detail::sink_writer_for<Sink>::type w = detail::sink_writer_for<Sink>::make(sink_, &live);
        const bool ok = detail::encode_slice_blocks<Fmt>(work, rd, k, geom_, w);
        if (!ok) {
            output_written_ = live;
            return fail_append(error::sink_error);
        }
        est_ = work;
        rows_done_ += k;
        output_written_ = live;
        return error::ok;
    }

    template <int Fmt, class Reader>
    error encode_iter_slice(const Reader& rd, std::uint64_t k, detail::enc_state& work,
                            std::uint64_t& live) {
        typename detail::sink_writer_for<Sink>::type w = detail::sink_writer_for<Sink>::make(sink_, &live);
        if (!detail::encode_slice_blocks<Fmt>(work, rd, k, geom_, w)) return error::sink_error;
        return error::ok;
    }

    template <class YIt, class UIt, class VIt>
    error append_iter_yuv(YIt y_first, YIt y_last, UIt u_first, UIt u_last,
                          VIt v_first, VIt v_last) {
        if (state_ != detail::stream_state::active) return state_error_append();
        if (image_.format != static_cast<std::uint8_t>(yuv420p)) return fail_append(error::invalid_argument);
        std::uint64_t live = output_written_;
        detail::enc_state work = est_;
        try {
            std::uint64_t dy, du, dv;
            if (!detail::iter_distance_u64(y_first, y_last, dy) ||
                !detail::iter_distance_u64(u_first, u_last, du) ||
                !detail::iter_distance_u64(v_first, v_last, dv)) {
                return fail_append(error::wrong_size);
            }
            std::uint64_t k = 0, rows_covered = 0;
            const error ce = detail::check_slice_lengths(geom_, rows_done_, static_cast<std::uint8_t>(yuv420p),
                                                         dy, du, dv, 0, 0, k, rows_covered);
            if (ce != error::ok) return fail_append(ce);
            if (k == 0) return error::ok;
            using reader_t = detail::block_reader<yuv420p, detail::iter_access<YIt>, detail::iter_access<UIt>,
                detail::iter_access<VIt>, detail::iter_access<YIt>, detail::iter_access<UIt>>;
            reader_t rd{{y_first}, {u_first}, {v_first}, {y_first}, {u_first}, geom_.width, geom_.cw, rows_covered};
            if (detail::try_append_direct_iter_slice<yuv420p>(sink_, y_first, u_first, v_first,
                    y_first, y_first,
                    k, rows_covered, geom_, est_, live, rows_done_,
                    std::integral_constant<bool, detail::is_buffer_sink<Sink>::value>())) {
                output_written_ = live;
                return error::ok;
            }
            const error e = encode_iter_slice<yuv420p>(rd, k, work, live);
            if (e != error::ok) {
                output_written_ = live;
                return fail_append(e);
            }
            est_ = work;
            rows_done_ += k;
            output_written_ = live;
            return error::ok;
        } catch (...) {
            state_ = detail::stream_state::failed;
            first_error_ = error::caller_exception;
            output_written_ = live;
            throw;
        }
    }

    template <class YIt, class UIt, class VIt, class AIt>
    error append_iter_yuva(YIt y_first, YIt y_last, UIt u_first, UIt u_last,
                           VIt v_first, VIt v_last, AIt a_first, AIt a_last) {
        if (state_ != detail::stream_state::active) return state_error_append();
        if (image_.format != static_cast<std::uint8_t>(yuva420p)) return fail_append(error::invalid_argument);
        std::uint64_t live = output_written_;
        detail::enc_state work = est_;
        try {
            std::uint64_t dy, du, dv, da;
            if (!detail::iter_distance_u64(y_first, y_last, dy) ||
                !detail::iter_distance_u64(u_first, u_last, du) ||
                !detail::iter_distance_u64(v_first, v_last, dv) ||
                !detail::iter_distance_u64(a_first, a_last, da)) {
                return fail_append(error::wrong_size);
            }
            std::uint64_t k = 0, rows_covered = 0;
            const error ce = detail::check_slice_lengths(geom_, rows_done_, static_cast<std::uint8_t>(yuva420p),
                                                         dy, du, dv, da, 0, k, rows_covered);
            if (ce != error::ok) return fail_append(ce);
            if (k == 0) return error::ok;
            using reader_t = detail::block_reader<yuva420p, detail::iter_access<YIt>, detail::iter_access<UIt>,
                detail::iter_access<VIt>, detail::iter_access<AIt>, detail::iter_access<UIt>>;
            reader_t rd{{y_first}, {u_first}, {v_first}, {a_first}, {u_first}, geom_.width, geom_.cw, rows_covered};
            if (detail::try_append_direct_iter_slice<yuva420p>(sink_, y_first, u_first, v_first,
                    a_first, u_first,
                    k, rows_covered, geom_, est_, live, rows_done_,
                    std::integral_constant<bool, detail::is_buffer_sink<Sink>::value>())) {
                output_written_ = live;
                return error::ok;
            }
            const error e = encode_iter_slice<yuva420p>(rd, k, work, live);
            if (e != error::ok) {
                output_written_ = live;
                return fail_append(e);
            }
            est_ = work;
            rows_done_ += k;
            output_written_ = live;
            return error::ok;
        } catch (...) {
            state_ = detail::stream_state::failed;
            first_error_ = error::caller_exception;
            output_written_ = live;
            throw;
        }
    }

    template <class YIt, class UVIt>
    error append_iter_nv12(YIt y_first, YIt y_last, UVIt uv_first, UVIt uv_last) {
        if (state_ != detail::stream_state::active) return state_error_append();
        if (image_.format != static_cast<std::uint8_t>(nv12)) return fail_append(error::invalid_argument);
        std::uint64_t live = output_written_;
        detail::enc_state work = est_;
        try {
            std::uint64_t dy, duv;
            if (!detail::iter_distance_u64(y_first, y_last, dy) ||
                !detail::iter_distance_u64(uv_first, uv_last, duv)) {
                return fail_append(error::wrong_size);
            }
            std::uint64_t k = 0, rows_covered = 0;
            const error ce = detail::check_slice_lengths(geom_, rows_done_, static_cast<std::uint8_t>(nv12),
                                                         dy, 0, 0, 0, duv, k, rows_covered);
            if (ce != error::ok) return fail_append(ce);
            if (k == 0) return error::ok;
            using reader_t = detail::block_reader<nv12, detail::iter_access<YIt>, detail::iter_access<YIt>,
                detail::iter_access<YIt>, detail::iter_access<YIt>, detail::iter_access<UVIt>>;
            reader_t rd{{y_first}, {y_first}, {y_first}, {y_first}, {uv_first}, geom_.width, geom_.cw, rows_covered};
            if (detail::try_append_direct_iter_slice<nv12>(sink_, y_first, y_first, y_first,
                    y_first, uv_first,
                    k, rows_covered, geom_, est_, live, rows_done_,
                    std::integral_constant<bool, detail::is_buffer_sink<Sink>::value>())) {
                output_written_ = live;
                return error::ok;
            }
            const error e = encode_iter_slice<nv12>(rd, k, work, live);
            if (e != error::ok) {
                output_written_ = live;
                return fail_append(e);
            }
            est_ = work;
            rows_done_ += k;
            output_written_ = live;
            return error::ok;
        } catch (...) {
            state_ = detail::stream_state::failed;
            first_error_ = error::caller_exception;
            output_written_ = live;
            throw;
        }
    }

    Sink sink_;
    detail::stream_state state_;
    error first_error_;
    result finished_result_;
    desc image_;
    detail::geometry geom_;
    detail::enc_state est_;
    std::uint64_t rows_done_;
    std::uint64_t output_written_;
};

template <class Sink>
encoder<Sink> encode_begin(const desc& image, Sink sink) {
    return encoder<Sink>(image, std::move(sink));
}

class decoder {
public:
    decoder(const decoder&) = delete;
    decoder& operator=(const decoder&) = delete;

    decoder(decoder&& other) noexcept { copy_from(other); other.state_ = detail::stream_state::moved; }

    decoder& operator=(decoder&& other) noexcept {
        if (this != &other) {
            copy_from(other);
            other.state_ = detail::stream_state::moved;
        }
        return *this;
    }

    error status() const noexcept {
        if (state_ == detail::stream_state::failed) return first_error_;
        if (state_ == detail::stream_state::moved) return error::invalid_state;
        return error::ok;
    }

    error append(const std::uint8_t* data, std::size_t size) noexcept {
        if (state_ != detail::stream_state::active) return state_error_append();
        if (data == nullptr && size != 0) {
            state_ = detail::stream_state::failed;
            first_error_ = error::invalid_argument;
            return error::invalid_argument;
        }
        if (size == 0) return error::ok;
        error e;
        if (target_fmt_ == static_cast<std::uint8_t>(yuv420p)) e = append_ptr_impl<yuv420p>(data, size);
        else if (target_fmt_ == static_cast<std::uint8_t>(yuva420p)) e = append_ptr_impl<yuva420p>(data, size);
        else e = append_ptr_impl<nv12>(data, size);
        if (e != error::ok) {
            state_ = detail::stream_state::failed;
            first_error_ = e;
        }
        return e;
    }

    template <class InIt>
    error append(InIt first, InIt last) {
        static_assert(detail::is_plain_input_byte<InIt>::value,
            "qoypp::decoder::append input must be a byte input iterator");
        if (state_ != detail::stream_state::active) return state_error_append();
        decoder work{copy_tag{}, *this};
        error e = error::ok;
        try {
            if (target_fmt_ == static_cast<std::uint8_t>(yuv420p)) e = work.append_iter_impl<yuv420p>(first, last);
            else if (target_fmt_ == static_cast<std::uint8_t>(yuva420p)) e = work.append_iter_impl<yuva420p>(first, last);
            else e = work.append_iter_impl<nv12>(first, last);
        } catch (...) {
            if (work.has_header_) {
                image_ = work.image_;
                has_header_ = true;
                geom_ = work.geom_;
                plane_sizes_ = work.plane_sizes_;
            }
            blocks_done_ = work.blocks_done_;
            block_bx_ = work.block_bx_;
            block_by_ = work.block_by_;
            state_ = detail::stream_state::failed;
            first_error_ = error::caller_exception;
            throw;
        }
        if (e != error::ok) {
            copy_from(work);
            state_ = detail::stream_state::failed;
            first_error_ = e;
            return e;
        }
        copy_from(work);
        return error::ok;
    }

    result end() noexcept {
        if (state_ == detail::stream_state::moved) return result{error::invalid_state, 0};
        if (state_ == detail::stream_state::finished) return finished_result_;
        if (state_ == detail::stream_state::failed) return result{first_error_, written_total()};
        if (phase_ != detail::dec_phase::done) {
            state_ = detail::stream_state::failed;
            first_error_ = error::truncated;
            return result{error::truncated, written_total()};
        }
        state_ = detail::stream_state::finished;
        finished_result_ = result{error::ok, written_total()};
        return finished_result_;
    }

    const desc* image_desc() const noexcept {
        if (state_ == detail::stream_state::moved || !has_header_) return nullptr;
        return &image_;
    }

private:
    struct copy_tag {};

    decoder() = delete;

    friend decoder decode_begin(byte_buffer y, byte_buffer u, byte_buffer v) noexcept;
    friend decoder decode_begin(byte_buffer y, byte_buffer u, byte_buffer v, byte_buffer a) noexcept;
    friend decoder decode_begin(byte_buffer y, byte_buffer uv) noexcept;

    decoder(copy_tag, const decoder& other) noexcept { copy_from(other); }

    decoder(std::uint8_t fmt, byte_buffer y, byte_buffer u, byte_buffer v, byte_buffer a) noexcept
        : y_buf_(y), u_buf_(u), v_buf_(v), a_buf_(a), target_fmt_(fmt),
          state_(detail::stream_state::active), first_error_(error::ok),
          finished_result_{error::ok, 0}, image_{0, 0, 0, 0}, has_header_(false),
          header_len_(0), phase_(detail::dec_phase::header), chunk_len_(0), chunk_expected_(0),
          chunk_kind_(0), pending_alpha_(false), alpha_stream_(false), blocks_done_(0),
          end_marker_pos_(0) {
        std::memset(header_buf_, 0, sizeof(header_buf_));
        std::memset(chunk_buf_, 0, sizeof(chunk_buf_));
        block_bx_ = block_by_ = 0;
        px_ = detail::initial_block();
        geom_.width = geom_.height = geom_.cw = geom_.ch = geom_.total_blocks = 0;
        plane_sizes_.y = plane_sizes_.u = plane_sizes_.v = plane_sizes_.a =
            plane_sizes_.uv = plane_sizes_.total = 0;
        bool bad;
        if (target_fmt_ == static_cast<std::uint8_t>(nv12)) {
            bad = !detail::buffer_param_ok(y_buf_) || !detail::buffer_param_ok(u_buf_);
        } else if (target_fmt_ == static_cast<std::uint8_t>(yuva420p)) {
            bad = !detail::buffer_param_ok(y_buf_) || !detail::buffer_param_ok(u_buf_) ||
                  !detail::buffer_param_ok(v_buf_) || !detail::buffer_param_ok(a_buf_);
        } else {
            bad = !detail::buffer_param_ok(y_buf_) || !detail::buffer_param_ok(u_buf_) ||
                  !detail::buffer_param_ok(v_buf_);
        }
        if (bad) {
            state_ = detail::stream_state::failed;
            first_error_ = error::invalid_argument;
        }
    }

    void copy_from(const decoder& o) noexcept {
        y_buf_ = o.y_buf_;
        u_buf_ = o.u_buf_;
        v_buf_ = o.v_buf_;
        a_buf_ = o.a_buf_;
        target_fmt_ = o.target_fmt_;
        state_ = o.state_;
        first_error_ = o.first_error_;
        finished_result_ = o.finished_result_;
        image_ = o.image_;
        has_header_ = o.has_header_;
        std::memcpy(header_buf_, o.header_buf_, sizeof(header_buf_));
        header_len_ = o.header_len_;
        phase_ = o.phase_;
        std::memcpy(chunk_buf_, o.chunk_buf_, sizeof(chunk_buf_));
        chunk_len_ = o.chunk_len_;
        chunk_expected_ = o.chunk_expected_;
        chunk_kind_ = o.chunk_kind_;
        pending_alpha_ = o.pending_alpha_;
        alpha_stream_ = o.alpha_stream_;
        px_ = o.px_;
        blocks_done_ = o.blocks_done_;
        geom_ = o.geom_;
        plane_sizes_ = o.plane_sizes_;
        block_bx_ = o.block_bx_;
        block_by_ = o.block_by_;
        end_marker_pos_ = o.end_marker_pos_;
    }

    error state_error_append() const noexcept {
        if (state_ == detail::stream_state::moved) return error::invalid_state;
        if (state_ == detail::stream_state::finished) return error::invalid_state;
        if (state_ == detail::stream_state::failed) return first_error_;
        return error::ok;
    }

    std::uint64_t written_total() const noexcept {
        if (target_fmt_ == static_cast<std::uint8_t>(nv12)) {
            return detail::counts_total<nv12>(detail::counts_for_blocks<nv12>(geom_, blocks_done_));
        }
        if (target_fmt_ == static_cast<std::uint8_t>(yuva420p)) {
            return detail::counts_total<yuva420p>(detail::counts_for_blocks<yuva420p>(geom_, blocks_done_));
        }
        return detail::counts_total<yuv420p>(detail::counts_for_blocks<yuv420p>(geom_, blocks_done_));
    }

    template <int OutFmt>
    error finish_header_parse() noexcept {
        desc parsed;
        error e = detail::parse_header(header_buf_, parsed);
        if (e != error::ok) return e;
        image_ = parsed;
        has_header_ = true;
        detail::geometry g;
        if (!detail::make_geometry(parsed.width, parsed.height, g)) return error::size_overflow;
        detail::plane_sizes ps;
        if (!detail::compute_plane_sizes(g, static_cast<std::uint8_t>(OutFmt), ps)) return error::size_overflow;
        if (OutFmt == nv12) {
            if (static_cast<std::uint64_t>(y_buf_.size) < ps.y ||
                static_cast<std::uint64_t>(u_buf_.size) < ps.uv) {
                return error::buffer_too_small;
            }
        } else {
            if (static_cast<std::uint64_t>(y_buf_.size) < ps.y ||
                static_cast<std::uint64_t>(u_buf_.size) < ps.u ||
                static_cast<std::uint64_t>(v_buf_.size) < ps.v) {
                return error::buffer_too_small;
            }
            if (OutFmt == yuva420p && static_cast<std::uint64_t>(a_buf_.size) < ps.a) {
                return error::buffer_too_small;
            }
        }
        geom_ = g;
        plane_sizes_ = ps;
        alpha_stream_ = parsed.format == static_cast<std::uint8_t>(yuva420p);
        px_ = detail::initial_block();
        blocks_done_ = 0;
        block_bx_ = 0;
        block_by_ = 0;
        chunk_len_ = 0;
        chunk_expected_ = 0;
        chunk_kind_ = 0;
        pending_alpha_ = false;
        end_marker_pos_ = 0;
        phase_ = detail::dec_phase::chunks;
        return error::ok;
    }

    template <int OutFmt>
    error start_block_chunk(std::uint8_t b) {
        chunk_kind_ = 2;
        chunk_buf_[0] = b;
        chunk_len_ = 1;
        if (b == 0xFDu) {
            chunk_expected_ = 0;
            return error::ok;
        }
        const std::size_t len = detail::block_chunk_total_len(b);
        if (len == 0) return error::invalid_data;
        chunk_expected_ = static_cast<std::uint8_t>(len);
        if (len == 1) return complete_chunk<OutFmt>();
        return error::ok;
    }

    template <int OutFmt>
    error complete_chunk() {
        if (chunk_kind_ == 1) {
            detail::apply_alpha_chunk(px_, chunk_buf_[0], chunk_buf_ + 1);
            chunk_kind_ = 0;
            chunk_len_ = 0;
            chunk_expected_ = 0;
            pending_alpha_ = true;
            return error::ok;
        }
        const std::uint64_t remaining = geom_.total_blocks - blocks_done_;
        std::uint64_t run_repeat = 0;
        const error e = detail::apply_block_chunk(px_, chunk_buf_, chunk_len_, remaining, run_repeat);
        chunk_kind_ = 0;
        chunk_len_ = 0;
        chunk_expected_ = 0;
        pending_alpha_ = false;
        if (e != error::ok) return e;
        detail::raw_target target;
        target.y = y_buf_.data;
        target.u = u_buf_.data;
        target.v = v_buf_.data;
        target.a = a_buf_.data;
        const std::uint64_t total_run = run_repeat + 1u;
        for (std::uint64_t i = 0; i < total_run; ++i) {
            if (i != 0) {
                px_.y0 = px_.y2;
                px_.y1 = px_.y3;
                if (alpha_stream_) detail::apply_alpha_repeat(px_);
            }
            detail::emit_block<OutFmt>(target, px_, block_bx_, block_by_, geom_);
            ++blocks_done_;
            if (++block_bx_ == geom_.cw) { block_bx_ = 0; ++block_by_; }
        }
        if (blocks_done_ == geom_.total_blocks) phase_ = detail::dec_phase::eof;
        return error::ok;
    }

    template <int OutFmt>
    error collect_byte(std::uint8_t b) {
        if (chunk_len_ >= sizeof(chunk_buf_)) return error::invalid_data;
        chunk_buf_[chunk_len_++] = b;
        if (chunk_kind_ == 2 && chunk_buf_[0] == 0xFDu && chunk_expected_ == 0) {
            if (chunk_len_ == 2) chunk_expected_ = static_cast<std::uint8_t>((b & 0x80u) ? 3u : 2u);
            else return error::ok;
        }
        if (chunk_len_ == chunk_expected_) return complete_chunk<OutFmt>();
        return error::ok;
    }

    template <int OutFmt>
    error feed_byte(std::uint8_t b) {
        if (phase_ == detail::dec_phase::header) {
            if (header_len_ >= 14) return error::invalid_header;
            header_buf_[header_len_++] = b;
            if (header_len_ < 14) return error::ok;
            return finish_header_parse<OutFmt>();
        }
        if (phase_ == detail::dec_phase::done) return error::invalid_data;
        if (phase_ == detail::dec_phase::eof) {
            if (b != 0xFFu) return error::invalid_data;
            ++end_marker_pos_;
            if (end_marker_pos_ == 8u) phase_ = detail::dec_phase::done;
            return error::ok;
        }
        if (chunk_kind_ != 0) return collect_byte<OutFmt>(b);
        if (pending_alpha_) {
            if (b == 0xFFu || detail::is_alpha_tag(b)) return error::invalid_data;
            return start_block_chunk<OutFmt>(b);
        }
        if (b == 0xFFu) return error::invalid_data;
        if (alpha_stream_) {
            if (detail::is_alpha_tag(b)) {
                chunk_kind_ = 1;
                chunk_buf_[0] = b;
                chunk_len_ = 1;
                const std::size_t len = detail::alpha_chunk_total_len(b);
                if (len == 0) return error::invalid_data;
                chunk_expected_ = static_cast<std::uint8_t>(len);
                return error::ok;
            }
            detail::apply_alpha_repeat(px_);
            return start_block_chunk<OutFmt>(b);
        }
        if (detail::is_alpha_tag(b)) return error::invalid_data;
        return start_block_chunk<OutFmt>(b);
    }

    template <int OutFmt>
    error append_ptr_impl(const std::uint8_t* data, std::size_t size) noexcept {
        const std::uint8_t* p = data;
        const std::uint8_t* const end = data + size;
        if (phase_ == detail::dec_phase::header) {
            while (p != end && phase_ == detail::dec_phase::header) {
                const error e = feed_byte<OutFmt>(*p++);
                if (e != error::ok) return e;
            }
            if (p == end) return error::ok;
        }
        if (phase_ == detail::dec_phase::done) return error::invalid_data;
        if (chunk_kind_ != 0) {
            while (p != end && chunk_kind_ != 0) {
                const error e = feed_byte<OutFmt>(*p++);
                if (e != error::ok) return e;
            }
            if (p == end) return error::ok;
        }
        const detail::geometry geom = geom_;
        const bool alpha_stream = alpha_stream_;
        detail::raw_target target;
        target.y = y_buf_.data;
        target.u = u_buf_.data;
        target.v = v_buf_.data;
        target.a = a_buf_.data;
        detail::block px = px_;
        std::uint64_t blocks_done = blocks_done_;
        std::uint64_t bx = block_bx_;
        std::uint64_t by = block_by_;
        detail::dec_phase phase = phase_;
        std::uint8_t end_marker_pos = end_marker_pos_;
        bool pending_alpha = pending_alpha_;
        auto commit = [&]() {
            px_ = px;
            blocks_done_ = blocks_done;
            block_bx_ = bx;
            block_by_ = by;
            phase_ = phase;
            end_marker_pos_ = end_marker_pos;
            pending_alpha_ = pending_alpha;
        };
        while (p != end) {
            if (phase == detail::dec_phase::done) {
                commit();
                return error::invalid_data;
            }
            if (phase == detail::dec_phase::eof) {
                while (p != end && phase == detail::dec_phase::eof) {
                    if (*p != 0xFFu) { commit(); return error::invalid_data; }
                    ++p;
                    ++end_marker_pos;
                    if (end_marker_pos == 8u) phase = detail::dec_phase::done;
                }
                if (p != end) { commit(); return error::invalid_data; }
                commit();
                return error::ok;
            }
            if (pending_alpha) {
                const std::uint8_t b0 = *p;
                if (b0 == 0xFFu || detail::is_alpha_tag(b0)) { commit(); return error::invalid_data; }
            } else if (alpha_stream) {
                const std::uint8_t b0 = *p;
                if (detail::is_alpha_tag(b0)) {
                    const std::size_t alen = detail::alpha_chunk_total_len(b0);
                    if (static_cast<std::size_t>(end - p) < alen) {
                        commit();
                        while (p != end) {
                            const error e = feed_byte<OutFmt>(*p++);
                            if (e != error::ok) return e;
                        }
                        return error::ok;
                    }
                    detail::apply_alpha_chunk(px, b0, p + 1);
                    p += alen;
                    pending_alpha = true;
                    continue;
                }
                if (b0 == 0xFFu) { commit(); return error::invalid_data; }
                detail::apply_alpha_repeat(px);
            } else {
                const std::uint8_t b0 = *p;
                if (b0 == 0xFFu || detail::is_alpha_tag(b0)) { commit(); return error::invalid_data; }
            }
            const std::uint8_t* const start = p;
            const std::uint8_t b0 = *p;
            std::size_t len;
            if (b0 == 0xFDu) {
                if (end - p < 2) {
                    commit();
                    while (p != end) {
                        const error e = feed_byte<OutFmt>(*p++);
                        if (e != error::ok) return e;
                    }
                    return error::ok;
                }
                len = (p[1] & 0x80u) != 0 ? 3u : 2u;
            } else {
                len = detail::block_chunk_total_len(b0);
                if (len == 0u) { commit(); return error::invalid_data; }
            }
            if (static_cast<std::size_t>(end - p) < len) {
                commit();
                while (p != end) {
                    const error e = feed_byte<OutFmt>(*p++);
                    if (e != error::ok) return e;
                }
                return error::ok;
            }
            pending_alpha = false;
            const std::uint64_t remaining = geom.total_blocks - blocks_done;
            std::uint64_t run_repeat = 0;
            const error e = detail::apply_block_chunk(px, start, len, remaining, run_repeat);
            if (e != error::ok) { commit(); return e; }
            p = start + len;
            const std::uint64_t total_run = run_repeat + 1u;
            for (std::uint64_t i = 0; i < total_run; ++i) {
                if (i != 0) {
                    px.y0 = px.y2;
                    px.y1 = px.y3;
                    if (alpha_stream) detail::apply_alpha_repeat(px);
                }
                detail::emit_block<OutFmt>(target, px, bx, by, geom);
                ++blocks_done;
                if (++bx == geom.cw) { bx = 0; ++by; }
            }
            if (blocks_done == geom.total_blocks) phase = detail::dec_phase::eof;
        }
        commit();
        return error::ok;
    }

    template <int OutFmt, class InIt>
    error append_iter_fast_impl(InIt first, InIt last) {
        detail::ra_iter_cursor<InIt> src{first, last};
        if (src.remaining() == 0) return error::ok;
        if (phase_ == detail::dec_phase::header) {
            while (header_len_ < 14 && src.remaining() != 0) {
                header_buf_[header_len_++] = src.get();
            }
            if (header_len_ < 14) return error::ok;
            const error he = finish_header_parse<OutFmt>();
            if (he != error::ok) return he;
            if (src.remaining() == 0) return error::ok;
        }
        if (phase_ == detail::dec_phase::done) return error::invalid_data;
        if (chunk_kind_ != 0) {
            while (src.remaining() != 0 && chunk_kind_ != 0) {
                const std::uint8_t b = src.get();
                const error e = feed_byte<OutFmt>(b);
                if (e != error::ok) return e;
            }
            if (src.remaining() == 0) return error::ok;
        }
        const detail::geometry geom = geom_;
        const bool alpha_stream = alpha_stream_;
        detail::raw_target target;
        target.y = y_buf_.data;
        target.u = u_buf_.data;
        target.v = v_buf_.data;
        target.a = a_buf_.data;
        detail::block px = px_;
        std::uint64_t blocks_done = blocks_done_;
        std::uint64_t bx = block_bx_;
        std::uint64_t by = block_by_;
        detail::dec_phase phase = phase_;
        std::uint8_t end_marker_pos = end_marker_pos_;
        bool pending_alpha = pending_alpha_;
        auto sync_members = [&]() {
            px_ = px;
            blocks_done_ = blocks_done;
            block_bx_ = bx;
            block_by_ = by;
            phase_ = phase;
            end_marker_pos_ = end_marker_pos;
            pending_alpha_ = pending_alpha;
        };
        auto commit = [&]() { sync_members(); };
        auto fallback_remaining = [&]() -> error {
            sync_members();
            while (src.remaining() != 0) {
                const std::uint8_t b = src.get();
                const error e = feed_byte<OutFmt>(b);
                if (e != error::ok) return e;
            }
            return error::ok;
        };
        {
            while (src.remaining() != 0) {
                if (phase == detail::dec_phase::done) {
                    commit();
                    return error::invalid_data;
                }
                if (phase == detail::dec_phase::eof) {
                    while (src.remaining() != 0 && phase == detail::dec_phase::eof) {
                        const std::uint8_t b = src.get();
                        if (b != 0xFFu) { commit(); return error::invalid_data; }
                        ++end_marker_pos;
                        if (end_marker_pos == 8u) phase = detail::dec_phase::done;
                    }
                    if (src.remaining() != 0) { commit(); return error::invalid_data; }
                    commit();
                    return error::ok;
                }
                if (pending_alpha) {
                    const std::uint8_t b0 = src.peek(0);
                    if (b0 == 0xFFu || detail::is_alpha_tag(b0)) { commit(); return error::invalid_data; }
                } else if (alpha_stream) {
                    const std::uint8_t b0 = src.peek(0);
                    if (detail::is_alpha_tag(b0)) {
                        const std::size_t alen = detail::alpha_chunk_total_len(b0);
                        if (src.remaining() < alen) return fallback_remaining();
                        detail::apply_alpha_chunk_iter(px, b0, src);
                        pending_alpha = true;
                        continue;
                    }
                    if (b0 == 0xFFu) { commit(); return error::invalid_data; }
                    detail::apply_alpha_repeat(px);
                } else {
                    const std::uint8_t b0 = src.peek(0);
                    if (b0 == 0xFFu || detail::is_alpha_tag(b0)) { commit(); return error::invalid_data; }
                }
                const std::uint8_t b0 = src.peek(0);
                std::size_t len;
                if (b0 == 0xFDu) {
                    if (src.remaining() < 2) return fallback_remaining();
                    const std::uint8_t b1 = src.peek(1);
                    len = (b1 & 0x80u) != 0 ? 3u : 2u;
                } else {
                    len = detail::block_chunk_total_len(b0);
                    if (len == 0u) { commit(); return error::invalid_data; }
                }
                if (src.remaining() < len) return fallback_remaining();
                pending_alpha = false;
                const std::uint64_t remaining = geom.total_blocks - blocks_done;
                std::uint64_t run_repeat = 0;
                const error e = detail::apply_block_chunk_iter(px, b0, len, src, remaining, run_repeat);
                if (e != error::ok) { commit(); return e; }
                const std::uint64_t total_run = run_repeat + 1u;
                for (std::uint64_t i = 0; i < total_run; ++i) {
                    if (i != 0) {
                        px.y0 = px.y2;
                        px.y1 = px.y3;
                        if (alpha_stream) detail::apply_alpha_repeat(px);
                    }
                    detail::emit_block<OutFmt>(target, px, bx, by, geom);
                    ++blocks_done;
                    if (++bx == geom.cw) { bx = 0; ++by; }
                }
                blocks_done_ = blocks_done;
                if (blocks_done == geom.total_blocks) phase = detail::dec_phase::eof;
            }
        }
        commit();
        return error::ok;
    }

    template <int OutFmt, class InIt>
    error append_iter_buffered_impl(InIt first, InIt last) {
        std::uint8_t buf[4096];
        while (first != last) {
            std::size_t n = 0;
            try {
                while (first != last && n < sizeof(buf)) {
                    buf[n] = static_cast<std::uint8_t>(*first);
                    ++first;
                    ++n;
                }
            } catch (...) {
                if (n != 0) {
                    const error e = append_ptr_impl<OutFmt>(buf, n);
                    if (e != error::ok) return e;
                }
                throw;
            }
            if (n != 0) {
                const error e = append_ptr_impl<OutFmt>(buf, n);
                if (e != error::ok) return e;
            }
        }
        return error::ok;
    }

    template <int OutFmt, class InIt>
    error append_iter_dispatch(InIt first, InIt last, std::true_type) {
        return append_iter_fast_impl<OutFmt>(first, last);
    }

    template <int OutFmt, class InIt>
    error append_iter_dispatch(InIt first, InIt last, std::false_type) {
        return append_iter_buffered_impl<OutFmt>(first, last);
    }

    template <int OutFmt, class InIt>
    error append_iter_impl(InIt first, InIt last) {
        return append_iter_dispatch<OutFmt>(first, last,
            std::integral_constant<bool, detail::is_random_access_input_byte<InIt>::value>());
    }

    byte_buffer y_buf_;
    byte_buffer u_buf_;
    byte_buffer v_buf_;
    byte_buffer a_buf_;
    std::uint8_t target_fmt_;
    detail::stream_state state_;
    error first_error_;
    result finished_result_;
    desc image_;
    bool has_header_;
    std::uint8_t header_buf_[14];
    std::uint8_t header_len_;
    detail::dec_phase phase_;
    std::uint8_t chunk_buf_[7];
    std::uint8_t chunk_len_;
    std::uint8_t chunk_expected_;
    std::uint8_t chunk_kind_;
    bool pending_alpha_;
    bool alpha_stream_;
    detail::block px_;
    std::uint64_t blocks_done_;
    detail::geometry geom_;
    detail::plane_sizes plane_sizes_;
    std::uint64_t block_bx_;
    std::uint64_t block_by_;
    std::uint8_t end_marker_pos_;
};

inline decoder decode_begin(byte_buffer y, byte_buffer u, byte_buffer v) noexcept {
    return decoder(static_cast<std::uint8_t>(yuv420p), y, u, v, byte_buffer{nullptr, 0});
}

inline decoder decode_begin(byte_buffer y, byte_buffer u, byte_buffer v, byte_buffer a) noexcept {
    return decoder(static_cast<std::uint8_t>(yuva420p), y, u, v, a);
}

inline decoder decode_begin(byte_buffer y, byte_buffer uv) noexcept {
    return decoder(static_cast<std::uint8_t>(nv12), y, uv, byte_buffer{nullptr, 0},
                   byte_buffer{nullptr, 0});
}




} // namespace qoypp

#endif // QOYPP_INL_HPP
