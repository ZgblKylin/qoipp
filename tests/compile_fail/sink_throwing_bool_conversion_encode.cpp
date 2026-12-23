#include "qoipp.hpp"
#include <cstddef>
#include <cstdint>

struct result_proxy {
    operator bool() const { throw 1; }
};

struct Sink {
    result_proxy write(const std::uint8_t*, std::size_t) noexcept { return {}; }
};

int main() {
    qoipp::encoder<Sink> enc = qoipp::encode_begin(qoipp::desc{1, 1, 3, 0}, Sink());
    (void)enc;
    return 0;
}
