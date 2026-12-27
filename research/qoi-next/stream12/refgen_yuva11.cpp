// Test-only reference generator: read-only include of yuva11's C++17 encoder.
// Usage: refgen_yuva11 <syntax 0|1|2> <w> <h> <raw> <out>
#include "../yuva11/qn_yuva11.hpp"
#include <cstdio>
#include <cstdlib>
#include <vector>

static bool readFile(const char* path, std::vector<uint8_t>& out) {
    FILE* f = std::fopen(path, "rb");
    if (!f) return false;
    if (std::fseek(f, 0, SEEK_END) != 0) { std::fclose(f); return false; }
    long n = std::ftell(f);
    if (n < 0) { std::fclose(f); return false; }
    std::rewind(f);
    out.resize((size_t)n);
    bool ok = (n == 0) || (std::fread(out.data(), 1, (size_t)n, f) == (size_t)n);
    std::fclose(f);
    return ok;
}
static bool writeFile(const char* path, const uint8_t* p, size_t n) {
    FILE* f = std::fopen(path, "wb");
    if (!f) return false;
    bool ok = (n == 0) || (std::fwrite(p, 1, n, f) == n);
    std::fclose(f);
    return ok;
}
int main(int argc, char** argv) {
    if (argc != 6) { std::fprintf(stderr, "usage: refgen_yuva11 syntax w h raw out\n"); return 2; }
    const int syntax = std::atoi(argv[1]);
    const uint32_t w = (uint32_t)std::strtoul(argv[2], nullptr, 10);
    const uint32_t h = (uint32_t)std::strtoul(argv[3], nullptr, 10);
    std::vector<uint8_t> raw;
    if (!readFile(argv[4], raw)) { std::fprintf(stderr, "raw read failed\n"); return 3; }
    std::vector<uint8_t> out;
    qnc2::Stats st;
    qnc2::MemoryRowSource src(raw.data(), raw.size());
    qnc2::Status s = qnc2::encodeYuva(src, w, h, syntax, out, &st);
    if (s != qnc2::OK) { std::fprintf(stderr, "encode status %s\n", qnc2::status_name(s)); return 4; }
    if (!writeFile(argv[5], out.data(), out.size())) return 5;
    std::printf("bits=%llu bytes=%zu total=%zu gap8=%u\n", (unsigned long long)st.payload_bits,
                out.size(), out.size(), st.gap8_blocks);
    return 0;
}
