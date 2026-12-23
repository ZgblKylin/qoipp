#include "qoipp.hpp"
#include <cstddef>
#include <cstdint>

struct Sink {
    int write(const std::uint8_t*, std::size_t) noexcept { return 1; }
};

int main() {
    qoipp::decoder<Sink> dec = qoipp::decode_begin(Sink(), 0);
    (void)dec;
    return 0;
}
