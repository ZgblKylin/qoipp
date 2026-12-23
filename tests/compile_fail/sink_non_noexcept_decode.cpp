#include "qoipp.hpp"
#include <cstddef>
#include <cstdint>

struct Sink {
    bool write(const std::uint8_t*, std::size_t) { return true; }
};

int main() {
    qoipp::decoder<Sink> dec = qoipp::decode_begin(Sink(), 0);
    (void)dec;
    return 0;
}
