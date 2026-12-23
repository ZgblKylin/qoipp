#include "qoipp.hpp"
#include <cstddef>
#include <cstdint>
#include <iterator>

struct U32OutputIterator {
    using iterator_category = std::output_iterator_tag;
    using value_type = std::uint32_t;
    using difference_type = std::ptrdiff_t;
    using pointer = void;
    using reference = void;

    U32OutputIterator& operator*() { return *this; }
    U32OutputIterator& operator=(std::uint8_t) { return *this; }
    U32OutputIterator& operator++() { return *this; }
};

int main() {
    const qoipp::desc d = {1, 1, 3, 0};
    const std::uint8_t in[3] = {};
    U32OutputIterator out;
    qoipp::encode_range(d, in, in + 3, out);
    return 0;
}
