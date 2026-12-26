// yuva10 CLI: encode / decode / verify QNA9 v2 YUVA420P streams only.
// Usage:
//   yuva10_tool encode --width W --height H --raw R --out S
//   yuva10_tool decode --stream S --out R [--expect RAW]
//   yuva10_tool verify --width W --height H --raw R [--stream S] [--stats]
// --layout yuva420p is accepted for symmetry; any other value is rejected.
#include "yuva10_buffers.hpp"
#include "sha256_min.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using namespace qna9v2;

static bool read_file(const std::string& p, std::vector<uint8_t>& out) {
    FILE* f = std::fopen(p.c_str(), "rb");
    if (!f) return false;
    std::fseek(f, 0, SEEK_END); const long n = std::ftell(f); std::fseek(f, 0, SEEK_SET);
    if (n < 0) { std::fclose(f); return false; }
    out.resize((size_t)n);
    const bool ok = (n == 0) || (std::fread(out.data(), 1, (size_t)n, f) == (size_t)n);
    std::fclose(f);
    return ok;
}
static bool write_file(const std::string& p, const std::vector<uint8_t>& v) {
    FILE* f = std::fopen(p.c_str(), "wb");
    if (!f) return false;
    const bool ok = v.empty() || (std::fwrite(v.data(), 1, v.size(), f) == v.size());
    std::fclose(f);
    return ok;
}

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: yuva10_tool encode|decode|verify --width W --height H ...\n");
        return 2;
    }
    const std::string cmd = argv[1];
    std::string layout, raw_path, stream_path, out_path, expect_path;
    uint32_t W = 0, H = 0;
    bool stats = false;
    for (int i = 2; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&]() -> std::string { if (i + 1 >= argc) { std::fprintf(stderr, "missing value for %s\n", a.c_str()); std::exit(2); } return argv[++i]; };
        if (a == "--layout") layout = next();
        else if (a == "--width") W = (uint32_t)std::strtoul(next().c_str(), nullptr, 10);
        else if (a == "--height") H = (uint32_t)std::strtoul(next().c_str(), nullptr, 10);
        else if (a == "--raw") raw_path = next();
        else if (a == "--stream") stream_path = next();
        else if (a == "--out") out_path = next();
        else if (a == "--expect") expect_path = next();
        else if (a == "--stats") stats = true;
        else { std::fprintf(stderr, "unknown arg %s\n", a.c_str()); return 2; }
    }
    if (!layout.empty() && layout != "yuva420p") { std::fprintf(stderr, "--layout must be yuva420p (QNA9 v2 has only this profile)\n"); return 2; }

    if (cmd == "encode" || cmd == "verify") {
        std::vector<uint8_t> raw, st, dec;
        if (!read_file(raw_path, raw)) { std::fprintf(stderr, "cannot read raw %s\n", raw_path.c_str()); return 2; }
        uint64_t exp = 0;
        if (!raw_bytes_for_yuva10(W, H, &exp)) { std::fprintf(stderr, "bad dimensions\n"); return 2; }
        if (raw.size() != (size_t)exp) { std::fprintf(stderr, "raw size %zu != expected %llu\n", raw.size(), (unsigned long long)exp); return 2; }
        YuvaStats ys;
        Status e = encode_yuva10_buffer(raw.data(), raw.size(), W, H, st, &ys);
        if (e != OK) { std::fprintf(stderr, "encode failed: %s\n", status_name(e)); return 1; }
        if (!stream_path.empty() && !write_file(stream_path, st)) { std::fprintf(stderr, "cannot write %s\n", stream_path.c_str()); return 2; }
        const std::string sha = Sha256::of(st.data(), st.size());
        std::printf("{\"cmd\":\"%s\",\"format\":\"qna9v2-yuva420p\",\"width\":%u,\"height\":%u,\"raw_bytes\":%zu,\"stream_bytes\":%zu,\"bpp\":%.6f,\"sha256\":\"%s\",\"encode\":\"%s\"",
                    cmd.c_str(), W, H, raw.size(), st.size(), 8.0 * (double)st.size() / ((double)W * H), sha.c_str(), status_name(e));
        if (cmd == "verify") {
            uint32_t dw = 0, dh = 0;
            YuvaStats ds;
            Status de = decode_yuva10_alloc(st.data(), st.size(), dec, &dw, &dh, &ds);
            const bool ok = (de == OK && dw == W && dh == H && dec == raw);
            std::printf(",\"decode\":\"%s\",\"roundtrip\":\"%s\"", status_name(de), ok ? "exact" : "mismatch");
            if (stats) {
                std::printf(",\"plane_bits\":[%llu,%llu,%llu,%llu],\"payload_bits\":%llu,\"row_copy_rows\":[%llu,%llu,%llu,%llu],\"up_blocks\":[%llu,%llu,%llu,%llu],\"tail_blocks\":[%llu,%llu,%llu,%llu],\"zero_run_blocks\":[%llu,%llu,%llu,%llu],\"tag14_blocks\":[%llu,%llu,%llu,%llu]",
                            (unsigned long long)ys.plane[0].payloadBits, (unsigned long long)ys.plane[1].payloadBits,
                            (unsigned long long)ys.plane[2].payloadBits, (unsigned long long)ys.plane[3].payloadBits,
                            (unsigned long long)ys.payloadBits,
                            (unsigned long long)ys.plane[0].rowCopiedRows, (unsigned long long)ys.plane[1].rowCopiedRows,
                            (unsigned long long)ys.plane[2].rowCopiedRows, (unsigned long long)ys.plane[3].rowCopiedRows,
                            (unsigned long long)ys.plane[0].upBlocks, (unsigned long long)ys.plane[1].upBlocks,
                            (unsigned long long)ys.plane[2].upBlocks, (unsigned long long)ys.plane[3].upBlocks,
                            (unsigned long long)ys.plane[0].tailBlocks, (unsigned long long)ys.plane[1].tailBlocks,
                            (unsigned long long)ys.plane[2].tailBlocks, (unsigned long long)ys.plane[3].tailBlocks,
                            (unsigned long long)ys.plane[0].zeroRunBlocks, (unsigned long long)ys.plane[1].zeroRunBlocks,
                            (unsigned long long)ys.plane[2].zeroRunBlocks, (unsigned long long)ys.plane[3].zeroRunBlocks,
                            (unsigned long long)(ys.plane[0].leftTag14 + ys.plane[0].upTag14 + ys.plane[0].tailTag14),
                            (unsigned long long)(ys.plane[1].leftTag14 + ys.plane[1].upTag14 + ys.plane[1].tailTag14),
                            (unsigned long long)(ys.plane[2].leftTag14 + ys.plane[2].upTag14 + ys.plane[2].tailTag14),
                            (unsigned long long)(ys.plane[3].leftTag14 + ys.plane[3].upTag14 + ys.plane[3].tailTag14));
            }
            std::printf("}\n");
            return ok ? 0 : 1;
        }
        std::printf("}\n");
        return 0;
    }
    if (cmd == "decode") {
        std::vector<uint8_t> st, dec;
        if (!read_file(stream_path, st)) { std::fprintf(stderr, "cannot read stream %s\n", stream_path.c_str()); return 2; }
        uint32_t dw = 0, dh = 0;
        Status e = decode_yuva10_alloc(st.data(), st.size(), dec, &dw, &dh);
        if (e != OK) { std::fprintf(stderr, "decode failed: %s\n", status_name(e)); return 1; }
        if (!out_path.empty() && !write_file(out_path, dec)) { std::fprintf(stderr, "cannot write %s\n", out_path.c_str()); return 2; }
        bool expect_ok = true;
        if (!expect_path.empty()) {
            std::vector<uint8_t> ex;
            expect_ok = read_file(expect_path, ex) && ex == dec;
        }
        std::printf("{\"cmd\":\"decode\",\"format\":\"qna9v2-yuva420p\",\"width\":%u,\"height\":%u,\"raw_bytes\":%zu,\"sha256\":\"%s\",\"decode\":\"%s\",\"expect_match\":%s}\n",
                    dw, dh, dec.size(), Sha256::of(dec.data(), dec.size()).c_str(), status_name(e), expect_ok ? "true" : "false");
        return expect_ok ? 0 : 1;
    }
    std::fprintf(stderr, "unknown command %s\n", cmd.c_str());
    return 2;
}
