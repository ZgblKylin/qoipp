#include "qoipp.hpp"
#include <cstddef>
#include <cstdint>
#include <iterator>

struct U32InputIterator {
    using iterator_category = std::input_iterator_tag;
    using value_type = std::uint32_t;
    using difference_type = std::ptrdiff_t;
    using pointer = const std::uint32_t*;
    using reference = std::uint32_t;

    const std::uint32_t* pos;
    std::uint32_t operator*() const { return *pos; }
    U32InputIterator& operator++() { ++pos; return *this; }
    bool operator==(const U32InputIterator& other) const { return pos == other.pos; }
    bool operator!=(const U32InputIterator& other) const { return pos != other.pos; }
};

int main() {
    std::uint32_t data[32] = {};
    U32InputIterator first = {data};
    U32InputIterator last = {data + 32};
    std::uint8_t out[16] = {};
    qoipp::decode_range(first, last, out);
    return 0;
}
