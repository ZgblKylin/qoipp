// RGBA10 CLI: encode / decode / verify QNA9 v2 RGBA32 streams.
// Usage:
//   rgba10_tool encode --width W --height H --raw R [--out S]
//   rgba10_tool decode --stream S [--out R] [--expect RAW]
//   rgba10_tool verify --width W --height H --raw R [--stream S] [--stats]
#include "qn_rgba10_buffers.hpp"
#include "sha256_min.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using namespace qna10;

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
        std::fprintf(stderr, "usage: rgba10_tool encode|decode|verify --width W --height H --raw R [--stream S] [--out F] [--expect RAW] [--stats]\n");
        return 2;
    }
    const std::string cmd = argv[1];
    std::string id, raw_path, stream_path, out_path, expect_path;
    uint32_t W = 0, H = 0;
    bool stats = false;
    for (int i = 2; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&]() -> std::string { if (i + 1 >= argc) { std::fprintf(stderr, "missing value for %s\n", a.c_str()); std::exit(2); } return argv[++i]; };
        if (a == "--id") id = next();
        else if (a == "--width") W = (uint32_t)std::strtoul(next().c_str(), nullptr, 10);
        else if (a == "--height") H = (uint32_t)std::strtoul(next().c_str(), nullptr, 10);
        else if (a == "--raw") raw_path = next();
        else if (a == "--stream") stream_path = next();
        else if (a == "--out") out_path = next();
        else if (a == "--expect") expect_path = next();
        else if (a == "--stats") stats = true;
        else { std::fprintf(stderr, "unknown arg %s\n", a.c_str()); return 2; }
    }

    if (cmd == "encode" || cmd == "verify") {
        std::vector<uint8_t> raw, st, dec;
        if (!read_file(raw_path, raw)) { std::fprintf(stderr, "cannot read raw\n"); return 2; }
        uint64_t exp = 0;
        if (!raw_bytes_for_rgba10(W, H, &exp)) { std::fprintf(stderr, "bad dimensions\n"); return 2; }
        if (raw.size() != (size_t)exp) { std::fprintf(stderr, "raw size %zu != expected %llu\n", raw.size(), (unsigned long long)exp); return 2; }
        RgbaStats rs;
        Status e = encode_rgba10_buffer(raw.data(), raw.size(), W, H, st, &rs);
        if (e != OK) { std::fprintf(stderr, "encode failed: %s\n", status_name(e)); return 1; }
        if (cmd == "encode") {
            if (!out_path.empty() && !write_file(out_path, st)) { std::fprintf(stderr, "cannot write output\n"); return 2; }
        }
        const std::string sha = Sha256::of(st.data(), st.size());
        std::printf("{\"id\":\"%s\",\"cmd\":\"%s\",\"width\":%u,\"height\":%u,\"raw_bytes\":%zu,\"stream_bytes\":%zu,\"bpp\":%.6f,\"sha256\":\"%s\",\"encode\":\"%s\"",
                    id.c_str(), cmd.c_str(), W, H, raw.size(), st.size(), 8.0 * (double)st.size() / ((double)W * H), sha.c_str(), status_name(e));
        if (cmd == "verify") {
            bool stream_match = true;
            if (!stream_path.empty()) {
                std::vector<uint8_t> existing;
                stream_match = read_file(stream_path, existing) && existing == st;
            }
            uint32_t dw = 0, dh = 0;
            Status de = decode_rgba10_alloc(st.data(), st.size(), dec, &dw, &dh);
            const bool ok = (de == OK && dw == W && dh == H && dec == raw && stream_match);
            std::printf(",\"decode\":\"%s\",\"roundtrip\":\"%s\",\"stream_match\":%s", status_name(de), (de == OK && dw == W && dh == H && dec == raw) ? "exact" : "mismatch", stream_match ? "true" : "false");
            if (stats) {
                std::printf(",\"payload_bits\":%llu,\"groups\":%llu,\"gw8\":%llu,\"run\":%llu,\"mask\":%llu,\"copy_up\":%llu,\"tail_pixels\":%llu,\"qoi_index\":%llu,\"qoi_diff\":%llu,\"qoi_luma\":%llu,\"qoi_rgb\":%llu,\"qoi_rgba\":%llu,\"qoi_ref17\":%llu,\"changed_pixels\":%llu",
                            (unsigned long long)rs.payload_bits,
                            (unsigned long long)rs.groups, (unsigned long long)rs.gw8_groups, (unsigned long long)rs.run_groups,
                            (unsigned long long)rs.mask_groups, (unsigned long long)rs.copy_up_groups, (unsigned long long)rs.raw_tail_pixels,
                            (unsigned long long)rs.qoi_index, (unsigned long long)rs.qoi_diff, (unsigned long long)rs.qoi_luma,
                            (unsigned long long)rs.qoi_rgb, (unsigned long long)rs.qoi_rgba, (unsigned long long)rs.qoi_ref17,
                            (unsigned long long)rs.changed_pixels);
            }
            std::printf("}\n");
            return ok ? 0 : 1;
        }
        std::printf("}\n");
        return 0;
    }
    if (cmd == "decode") {
        std::vector<uint8_t> st, dec;
        if (!read_file(stream_path, st)) { std::fprintf(stderr, "cannot read stream\n"); return 2; }
        uint32_t dw = 0, dh = 0;
        Status e = decode_rgba10_alloc(st.data(), st.size(), dec, &dw, &dh);
        if (e != OK) { std::fprintf(stderr, "decode failed: %s\n", status_name(e)); return 1; }
        if (!out_path.empty() && !write_file(out_path, dec)) { std::fprintf(stderr, "cannot write output\n"); return 2; }
        bool expect_ok = true;
        if (!expect_path.empty()) {
            std::vector<uint8_t> ex;
            expect_ok = read_file(expect_path, ex) && ex == dec;
        }
        std::printf("{\"id\":\"%s\",\"cmd\":\"decode\",\"width\":%u,\"height\":%u,\"raw_bytes\":%zu,\"sha256\":\"%s\",\"decode\":\"%s\",\"expect_match\":%s}\n",
                    id.c_str(), dw, dh, dec.size(), Sha256::of(dec.data(), dec.size()).c_str(), status_name(e), expect_ok ? "true" : "false");
        return expect_ok ? 0 : 1;
    }
    std::fprintf(stderr, "unknown command %s\n", cmd.c_str());
    return 2;
}
