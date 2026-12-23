#include "qoypp.hpp"
#include <cstddef>
#include <cstdint>
struct Sink { int write(const std::uint8_t*, std::size_t) noexcept { return 1; } };
void f() { qoypp::encoder<Sink> e = qoypp::encode_begin(qoypp::desc{1, 1, qoypp::yuv420p, 0}, Sink()); (void)e; }
