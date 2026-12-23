#include "qoypp.hpp"
#include <cstddef>
#include <cstdint>
struct Sink { bool write(const std::uint8_t*, std::size_t) { return true; } };
void f() { qoypp::encoder<Sink> e = qoypp::encode_begin(qoypp::desc{1, 1, qoypp::yuv420p, 0}, Sink()); (void)e; }
