// alpha9 CLI: encode / decode / verify QNA9 RGBA32 and YUVA420P streams.
// Usage:
//   alpha9_tool encode --layout rgba32|yuva420p --width W --height H --raw R --out S
//   alpha9_tool decode --layout rgba32|yuva420p --stream S --out R [--expect RAW]
//   alpha9_tool verify --layout rgba32|yuva420p --width W --height H --raw R [--stream S] [--stats]
#include "alpha9_buffers.hpp"
#include "sha256_min.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using namespace qna9;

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
        std::fprintf(stderr, "usage: alpha9_tool encode|decode|verify --layout rgba32|yuva420p ...\n");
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
    const bool is_rgba = (layout == "rgba32");
    const bool is_yuva = (layout == "yuva420p");
    if (!is_rgba && !is_yuva) { std::fprintf(stderr, "--layout must be rgba32 or yuva420p\n"); return 2; }

    if (cmd == "encode" || cmd == "verify") {
        std::vector<uint8_t> raw, st, dec;
        if (!read_file(raw_path, raw)) { std::fprintf(stderr, "cannot read raw %s\n", raw_path.c_str()); return 2; }
        size_t exp = 0;
        if (is_rgba) { uint64_t n = 0; if (!raw_bytes_for_rgba9(W, H, &n)) return 2; exp = (size_t)n; }
        else { uint64_t n = 0; if (!raw_bytes_for_yuva9(W, H, &n)) return 2; exp = (size_t)n; }
        if (raw.size() != exp) { std::fprintf(stderr, "raw size %zu != expected %zu\n", raw.size(), exp); return 2; }
        RgbaStats rs; YuvaStats ys;
        Status e = is_rgba ? encode_rgba9_buffer(raw.data(), raw.size(), W, H, st, &rs)
                           : encode_yuva9_buffer(raw.data(), raw.size(), W, H, st, &ys);
        if (e != OK) { std::fprintf(stderr, "encode failed: %s\n", status_name(e)); return 1; }
        if (!stream_path.empty() && !write_file(stream_path, st)) { std::fprintf(stderr, "cannot write %s\n", stream_path.c_str()); return 2; }
        const std::string sha = Sha256::of(st.data(), st.size());
        std::printf("{\"cmd\":\"%s\",\"layout\":\"%s\",\"width\":%u,\"height\":%u,\"raw_bytes\":%zu,\"stream_bytes\":%zu,\"bpp\":%.6f,\"sha256\":\"%s\",\"encode\":\"%s\"",
                    cmd.c_str(), layout.c_str(), W, H, raw.size(), st.size(), 8.0 * (double)st.size() / ((double)W * H), sha.c_str(), status_name(e));
        if (cmd == "verify") {
            uint32_t dw = 0, dh = 0;
            Status de = is_rgba ? decode_rgba9_alloc(st.data(), st.size(), dec, &dw, &dh)
                                : decode_yuva9_alloc(st.data(), st.size(), dec, &dw, &dh);
            const bool ok = (de == OK && dw == W && dh == H && dec == raw);
            std::printf(",\"decode\":\"%s\",\"roundtrip\":\"%s\"", status_name(de), ok ? "exact" : "mismatch");
            if (stats) {
                if (is_rgba) {
                    std::printf(",\"groups\":%llu,\"gw8\":%llu,\"run\":%llu,\"mask\":%llu,\"copy_up\":%llu,\"tail_pixels\":%llu,\"qoi_index\":%llu,\"qoi_diff\":%llu,\"qoi_luma\":%llu,\"qoi_rgb\":%llu,\"qoi_rgba\":%llu,\"changed_pixels\":%llu",
                                (unsigned long long)rs.groups, (unsigned long long)rs.gw8_groups, (unsigned long long)rs.run_groups,
                                (unsigned long long)rs.mask_groups, (unsigned long long)rs.copy_up_groups, (unsigned long long)rs.raw_tail_pixels,
                                (unsigned long long)rs.qoi_index, (unsigned long long)rs.qoi_diff, (unsigned long long)rs.qoi_luma,
                                (unsigned long long)rs.qoi_rgb, (unsigned long long)rs.qoi_rgba, (unsigned long long)rs.changed_pixels);
                } else {
                    std::printf(",\"plane_bits\":[%llu,%llu,%llu,%llu],\"row_copy_rows\":[%llu,%llu,%llu,%llu],\"up_blocks\":[%llu,%llu,%llu,%llu],\"zero_run_blocks\":[%llu,%llu,%llu,%llu]",
                                (unsigned long long)ys.plane[0].payloadBits, (unsigned long long)ys.plane[1].payloadBits,
                                (unsigned long long)ys.plane[2].payloadBits, (unsigned long long)ys.plane[3].payloadBits,
                                (unsigned long long)ys.plane[0].rowCopiedRows, (unsigned long long)ys.plane[1].rowCopiedRows,
                                (unsigned long long)ys.plane[2].rowCopiedRows, (unsigned long long)ys.plane[3].rowCopiedRows,
                                (unsigned long long)ys.plane[0].upBlocks, (unsigned long long)ys.plane[1].upBlocks,
                                (unsigned long long)ys.plane[2].upBlocks, (unsigned long long)ys.plane[3].upBlocks,
                                (unsigned long long)ys.plane[0].zeroRunBlocks, (unsigned long long)ys.plane[1].zeroRunBlocks,
                                (unsigned long long)ys.plane[2].zeroRunBlocks, (unsigned long long)ys.plane[3].zeroRunBlocks);
                }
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
        Status e = is_rgba ? decode_rgba9_alloc(st.data(), st.size(), dec, &dw, &dh)
                           : decode_yuva9_alloc(st.data(), st.size(), dec, &dw, &dh);
        if (e != OK) { std::fprintf(stderr, "decode failed: %s\n", status_name(e)); return 1; }
        if (!out_path.empty() && !write_file(out_path, dec)) { std::fprintf(stderr, "cannot write %s\n", out_path.c_str()); return 2; }
        bool expect_ok = true;
        if (!expect_path.empty()) {
            std::vector<uint8_t> ex;
            expect_ok = read_file(expect_path, ex) && ex == dec;
        }
        std::printf("{\"cmd\":\"decode\",\"layout\":\"%s\",\"width\":%u,\"height\":%u,\"raw_bytes\":%zu,\"sha256\":\"%s\",\"decode\":\"%s\",\"expect_match\":%s}\n",
                    layout.c_str(), dw, dh, dec.size(), Sha256::of(dec.data(), dec.size()).c_str(), status_name(e), expect_ok ? "true" : "false");
        return expect_ok ? 0 : 1;
    }
    std::fprintf(stderr, "unknown command %s\n", cmd.c_str());
    return 2;
}
