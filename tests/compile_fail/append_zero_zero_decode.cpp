#include "qoipp.hpp"
#include <cstddef>
#include <cstdint>

struct Sink {
    bool write(const std::uint8_t*, std::size_t) noexcept { return true; }
};

int main() {
    qoipp::decoder<Sink> dec = qoipp::decode_begin(Sink(), 0);
    dec.append(0, 0);
    return 0;
}
