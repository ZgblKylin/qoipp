// QOI Next round 7: command-line front end for the W8/GW8 scalar codec.
#include "qn_rate8.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

using namespace qnrate8;

static bool read_file(const std::string& path, std::vector<uint8_t>& out) {
    std::ifstream f(path.c_str(), std::ios::binary);
    if (!f) return false;
    f.seekg(0, std::ios::end);
    std::streamoff n = f.tellg();
    if (n < 0) return false;
    f.seekg(0, std::ios::beg);
    out.resize((size_t)n);
    if (n > 0 && !f.read((char*)out.data(), (std::streamsize)n)) return false;
    return true;
}

static bool write_file(const std::string& path, const uint8_t* data, size_t n) {
    std::ofstream f(path.c_str(), std::ios::binary);
    if (!f) return false;
    if (n > 0) f.write((const char*)data, (std::streamsize)n);
    return (bool)f;
}

static int layout_from_name(const char* s) {
    if (std::strcmp(s, "rgb24") == 0) return LAYOUT_RGB24;
    if (std::strcmp(s, "i420") == 0) return LAYOUT_I420;
    if (std::strcmp(s, "nv12") == 0) return LAYOUT_NV12;
    return -1;
}

static const char* layout_name(int l) {
    return l == LAYOUT_RGB24 ? "rgb24" : (l == LAYOUT_I420 ? "i420" : (l == LAYOUT_NV12 ? "nv12" : "?"));
}

static void usage() {
    std::fputs(
        "usage:\n"
        "  rate8_cli encode <rgb24|i420|nv12> <width> <height> <transform:0|1> <in.raw> <out.qn8>\n"
        "  rate8_cli decode <in.qn8> <out.raw>\n"
        "  rate8_cli roundtrip <rgb24|i420|nv12> <width> <height> <transform:0|1> <in.raw>\n"
        "  rate8_cli info <in.qn8>\n"
        "\n"
        "transform=1 is the RGB24 GW8 (R-G,G,B-G) mod-256 pre-transform; it is\n"
        "rejected for i420/nv12 (YUV streams use transform=0 for both W8/GW8).\n",
        stderr);
}

int main(int argc, char** argv) {
    if (argc < 2) { usage(); return 2; }
    const std::string cmd = argv[1];

    if (cmd == "encode") {
        if (argc != 8) { usage(); return 2; }
        int layout = layout_from_name(argv[2]);
        if (layout < 0) { std::fprintf(stderr, "bad layout: %s\n", argv[2]); return 2; }
        uint32_t w = (uint32_t)std::strtoul(argv[3], nullptr, 10);
        uint32_t h = (uint32_t)std::strtoul(argv[4], nullptr, 10);
        bool transform = std::atoi(argv[5]) != 0;
        std::vector<uint8_t> raw;
        if (!read_file(argv[6], raw)) { std::fprintf(stderr, "cannot read %s\n", argv[6]); return 2; }
        size_t need = 0;
        Status st = encode((uint8_t)layout, w, h, transform, raw.data(), raw.size(), nullptr, 0, &need, nullptr);
        if (st != ERR_CAPACITY) {
            std::fprintf(stderr, "encode(size): %s (need=%zu raw_bytes=%zu)\n", status_name(st), need, raw.size());
            return 1;
        }
        std::vector<uint8_t> out(need);
        Stats stats;
        st = encode((uint8_t)layout, w, h, transform, raw.data(), raw.size(), out.data(), out.size(), &need, &stats);
        if (st != OK) { std::fprintf(stderr, "encode: %s\n", status_name(st)); return 1; }
        if (!write_file(argv[7], out.data(), out.size())) { std::fprintf(stderr, "cannot write %s\n", argv[7]); return 2; }
        std::printf("OK encode layout=%s width=%u height=%u transform=%d bytes=%zu payload_bits=%llu payload_bytes=%llu blocks=%llu raw_tail=%llu\n",
                    layout_name(layout), w, h, transform ? 1 : 0, out.size(),
                    (unsigned long long)stats.payload_bits, (unsigned long long)stats.payload_bytes,
                    (unsigned long long)stats.blocks, (unsigned long long)stats.raw_tail_samples);
        return 0;
    }

    if (cmd == "decode") {
        if (argc != 4) { usage(); return 2; }
        std::vector<uint8_t> stream;
        if (!read_file(argv[2], stream)) { std::fprintf(stderr, "cannot read %s\n", argv[2]); return 2; }
        size_t need_raw = 0;
        Status st = decode(stream.data(), stream.size(), nullptr, 0, &need_raw, nullptr, nullptr);
        if (st != ERR_CAPACITY) {
            std::fprintf(stderr, "decode(header): %s\n", status_name(st));
            return 1;
        }
        std::vector<uint8_t> raw(need_raw);
        Stats stats;
        Header hd;
        st = decode(stream.data(), stream.size(), raw.data(), raw.size(), &need_raw, &stats, &hd);
        if (st != OK) { std::fprintf(stderr, "decode: %s\n", status_name(st)); return 1; }
        if (!write_file(argv[3], raw.data(), raw.size())) { std::fprintf(stderr, "cannot write %s\n", argv[3]); return 2; }
        std::printf("OK decode layout=%s width=%u height=%u transform=%d bytes=%zu raw_bytes=%zu payload_bits=%llu blocks=%llu raw_tail=%llu\n",
                    layout_name(hd.layout), hd.width, hd.height, (hd.flags & FLAG_GREEN_TRANSFORM) ? 1 : 0,
                    stream.size(), raw.size(), (unsigned long long)stats.payload_bits,
                    (unsigned long long)stats.blocks, (unsigned long long)stats.raw_tail_samples);
        return 0;
    }

    if (cmd == "roundtrip") {
        if (argc != 7) { usage(); return 2; }
        int layout = layout_from_name(argv[2]);
        if (layout < 0) { std::fprintf(stderr, "bad layout: %s\n", argv[2]); return 2; }
        uint32_t w = (uint32_t)std::strtoul(argv[3], nullptr, 10);
        uint32_t h = (uint32_t)std::strtoul(argv[4], nullptr, 10);
        bool transform = std::atoi(argv[5]) != 0;
        std::vector<uint8_t> raw;
        if (!read_file(argv[6], raw)) { std::fprintf(stderr, "cannot read %s\n", argv[6]); return 2; }
        size_t need = 0;
        Status st = encode((uint8_t)layout, w, h, transform, raw.data(), raw.size(), nullptr, 0, &need, nullptr);
        if (st != ERR_CAPACITY) { std::fprintf(stderr, "encode(size): %s\n", status_name(st)); return 1; }
        std::vector<uint8_t> out(need);
        Stats enc_stats;
        st = encode((uint8_t)layout, w, h, transform, raw.data(), raw.size(), out.data(), out.size(), &need, &enc_stats);
        if (st != OK) { std::fprintf(stderr, "encode: %s\n", status_name(st)); return 1; }
        size_t need_raw = 0;
        st = decode(out.data(), out.size(), nullptr, 0, &need_raw, nullptr, nullptr);
        if (st != ERR_CAPACITY) { std::fprintf(stderr, "decode(size): %s\n", status_name(st)); return 1; }
        std::vector<uint8_t> back(need_raw);
        Stats dec_stats;
        st = decode(out.data(), out.size(), back.data(), back.size(), &need_raw, &dec_stats, nullptr);
        if (st != OK) { std::fprintf(stderr, "decode: %s\n", status_name(st)); return 1; }
        bool exact = back.size() == raw.size() && (raw.empty() || std::memcmp(raw.data(), back.data(), raw.size()) == 0);
        bool stats_ok = enc_stats.payload_bits == dec_stats.payload_bits && enc_stats.blocks == dec_stats.blocks &&
                        enc_stats.raw_tail_samples == dec_stats.raw_tail_samples;
        for (int i = 0; i < 8; ++i) stats_ok = stats_ok && enc_stats.tag_count[i] == dec_stats.tag_count[i];
        std::printf("%s roundtrip layout=%s width=%u height=%u transform=%d bytes=%zu payload_bits=%llu blocks=%llu raw_tail=%llu stats_match=%d\n",
                    (exact && stats_ok) ? "OK" : "FAIL", layout_name(layout), w, h, transform ? 1 : 0,
                    out.size(), (unsigned long long)enc_stats.payload_bits, (unsigned long long)enc_stats.blocks,
                    (unsigned long long)enc_stats.raw_tail_samples, stats_ok ? 1 : 0);
        return (exact && stats_ok) ? 0 : 1;
    }

    if (cmd == "info") {
        if (argc != 3) { usage(); return 2; }
        std::vector<uint8_t> stream;
        if (!read_file(argv[2], stream)) { std::fprintf(stderr, "cannot read %s\n", argv[2]); return 2; }
        size_t need_raw = 0;
        Status st = decode(stream.data(), stream.size(), nullptr, 0, &need_raw, nullptr, nullptr);
        if (st != ERR_CAPACITY) { std::fprintf(stderr, "decode(header): %s\n", status_name(st)); return 1; }
        std::vector<uint8_t> raw(need_raw);
        Stats stats;
        Header hd;
        st = decode(stream.data(), stream.size(), raw.data(), raw.size(), &need_raw, &stats, &hd);
        if (st != OK) { std::fprintf(stderr, "decode: %s\n", status_name(st)); return 1; }
        std::printf("magic=QNR8 version=%u layout=%s flags=0x%02X width=%u height=%u header_bytes=%u\n",
                    (unsigned)hd.version, layout_name(hd.layout), (unsigned)hd.flags, hd.width, hd.height, (unsigned)hd.header_bytes);
        std::printf("stream_bytes=%zu payload_bits=%llu payload_bytes=%llu padding_bits=%llu payload_crc32=0x%08X header_crc32=0x%08X\n",
                    stream.size(), (unsigned long long)stats.payload_bits, (unsigned long long)stats.payload_bytes,
                    (unsigned long long)(stats.payload_bytes * 8u - stats.payload_bits),
                    (unsigned)hd.payload_crc32, (unsigned)hd.header_crc32);
        std::printf("raw_bytes=%zu blocks=%llu raw_tail_samples=%llu\n", need_raw,
                    (unsigned long long)stats.blocks, (unsigned long long)stats.raw_tail_samples);
        static const int kWidths[8] = {0, 2, 3, 4, 5, 6, 7, 8};
        std::printf("tag_counts:");
        for (int i = 0; i < 8; ++i) std::printf(" w%d=%llu", kWidths[i], (unsigned long long)stats.tag_count[i]);
        std::printf("\n");
        return 0;
    }

    usage();
    return 2;
}
