#include "qoipp.hpp"
#include <cstddef>
#include <cstdint>

struct Sink {
    int write(const std::uint8_t*, std::size_t) noexcept { return 1; }
};

int main() {
    qoipp::encoder<Sink> enc = qoipp::encode_begin(qoipp::desc{1, 1, 3, 0}, Sink());
    (void)enc;
    return 0;
}
