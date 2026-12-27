// qoi_upstream_tool.cpp - alpha-rgba12: encode/decode RGBA32 using read-only upstream third_party/qoi.h via benchmark/qoi_ref.cpp.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>
#include "qoi_ref.hpp"

static bool read_file(const std::string& path, std::vector<uint8_t>& out) {
    std::ifstream f(path.c_str(), std::ios::binary);
    if (!f) return false;
    f.seekg(0, std::ios::end); const std::streamoff n = f.tellg(); f.seekg(0, std::ios::beg);
    out.resize((size_t)n);
    if (n > 0) f.read((char*)out.data(), n);
    return f.good() || f.eof();
}
static bool write_file(const std::string& path, const uint8_t* data, size_t n) {
    std::ofstream f(path.c_str(), std::ios::binary | std::ios::trunc);
    if (!f) return false;
    if (n > 0) f.write((const char*)data, (std::streamsize)n);
    return f.good();
}
int main(int argc, char** argv) {
    if (argc != 6) { std::fprintf(stderr, "usage: %s RAW W H OUT.qoi OUT.dec.raw\n", argv[0]); return 2; }
    const std::string rawpath = argv[1];
    const uint32_t w = (uint32_t)std::strtoul(argv[2], nullptr, 10);
    const uint32_t h = (uint32_t)std::strtoul(argv[3], nullptr, 10);
    const std::string outpath = argv[4], decpath = argv[5];
    std::vector<uint8_t> raw;
    if (!read_file(rawpath, raw)) { std::fprintf(stderr, "cannot read raw\n"); return 3; }
    const size_t px = (size_t)w * (size_t)h;
    if (raw.size() != px * 4u) { std::fprintf(stderr, "raw size mismatch\n"); return 3; }
    const size_t qbound = 22u + px * 5u;
    std::vector<uint8_t> arena(std::max(qbound, raw.size()) + 64u, 0u);
    qoipp_bench::qoi_ref_set_arena(arena.data());
    qoi_desc qd; std::memset(&qd, 0, sizeof qd); qd.width = w; qd.height = h; qd.channels = 4; qd.colorspace = 0;
    int qn = 0; void* qp = qoi_encode(raw.data(), &qd, &qn);
    if (qp == nullptr || qn <= 0 || (size_t)qn > qbound) { std::fprintf(stderr, "qoi_encode failed\n"); return 1; }
    std::vector<uint8_t> enc(arena.begin(), arena.begin() + qn);
    if (!write_file(outpath, enc.data(), enc.size())) { std::fprintf(stderr, "cannot write stream\n"); return 3; }
    std::fill(arena.begin(), arena.end(), 0u);
    qoipp_bench::qoi_ref_set_arena(arena.data());
    qoi_desc qdd; std::memset(&qdd, 0, sizeof qdd);
    void* qdp = qoi_decode(enc.data(), qn, &qdd, 4);
    const bool rt = qdp != nullptr && qdp == arena.data() && qdd.width == w && qdd.height == h && qdd.channels == 4u &&
                    std::memcmp(arena.data(), raw.data(), raw.size()) == 0;
    if (!write_file(decpath, arena.data(), raw.size())) { std::fprintf(stderr, "cannot write decoded raw\n"); return 3; }
    std::cout << "{\"ok\":" << (rt ? "true" : "false") << ",\"qoi_bytes\":" << qn
              << ",\"width\":" << w << ",\"height\":" << h << ",\"roundtrip_exact\":" << (rt ? 1 : 0) << "}\n";
    return rt ? 0 : 1;
}
