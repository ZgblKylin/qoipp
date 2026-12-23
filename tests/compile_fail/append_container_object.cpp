#include "qoipp.hpp"
#include <cstddef>
#include <cstdint>
#include <vector>

struct Sink {
    bool write(const std::uint8_t*, std::size_t) noexcept { return true; }
};

int main() {
    qoipp::encoder<Sink> enc = qoipp::encode_begin(qoipp::desc{1, 1, 3, 0}, Sink());
    std::vector<std::uint8_t> bytes(4, 0);
    enc.append(bytes, bytes);
    return 0;
}
