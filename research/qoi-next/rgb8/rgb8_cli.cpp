// QOI Next round 8: RGB24 four-mode codec CLI (scalar reference).
// encode streams the raw file one RGB24 row at a time; no whole-image input buffer.
#include "qn_rgb8.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using namespace qnrgb8;

struct FileSink {
    FILE* f;
    bool failed;
};

static bool file_sink(void* ctx, const uint8_t* data, size_t len) {
    FileSink* s = (FileSink*)ctx;
    if (s->failed) return false;
    if (len && std::fwrite(data, 1, len, s->f) != len) {
        s->failed = true;
        return false;
    }
    return true;
}

static bool read_file(const char* path, std::vector<uint8_t>& out) {
    FILE* f = std::fopen(path, "rb");
    if (!f) return false;
    if (std::fseek(f, 0, SEEK_END) != 0) { std::fclose(f); return false; }
    long n = std::ftell(f);
    if (n < 0) { std::fclose(f); return false; }
    std::rewind(f);
    out.resize((size_t)n);
    bool ok = out.empty() || std::fread(out.data(), 1, out.size(), f) == out.size();
    std::fclose(f);
    return ok;
}

static bool write_file(const char* path, const uint8_t* data, size_t n) {
    FILE* f = std::fopen(path, "wb");
    if (!f) return false;
    bool ok = (n == 0) || std::fwrite(data, 1, n, f) == n;
    if (std::fclose(f) != 0) ok = false;
    return ok;
}

static bool parse_u32(const char* s, uint32_t& out) {
    if (!s || !*s) return false;
    char* end = nullptr;
    unsigned long long v = std::strtoull(s, &end, 10);
    if (end == s || *end != '\0' || v > 0xFFFFFFFFull) return false;
    out = (uint32_t)v;
    return true;
}

static void print_stats(const Stats& st, uint32_t w, uint32_t h) {
    std::printf("\"width\":%u,\"height\":%u,\"raw_bytes\":%llu,"
                "\"payload_bits\":%llu,\"payload_bytes\":%llu,\"total_bytes\":%llu,"
                "\"groups\":%llu,\"gw8_groups\":%llu,\"run_groups\":%llu,"
                "\"mask_groups\":%llu,\"copy_up_groups\":%llu,\"flat_groups\":%llu,"
                "\"run_codes\":%llu,\"changed_pixels\":%llu,\"raw_tail_pixels\":%llu,"
                "\"qoi_index\":%llu,\"qoi_diff\":%llu,\"qoi_luma\":%llu,\"qoi_rgb\":%llu,"
                "\"gw8_bits\":%llu,\"run_bits\":%llu,\"mask_bits\":%llu,"
                "\"copy_up_bits\":%llu,\"tail_bits\":%llu",
                w, h, (unsigned long long)w * h * 3u,
                (unsigned long long)st.payload_bits, (unsigned long long)st.payload_bytes,
                (unsigned long long)st.total_bytes, (unsigned long long)st.groups,
                (unsigned long long)st.gw8_groups, (unsigned long long)st.run_groups,
                (unsigned long long)st.mask_groups, (unsigned long long)st.copy_up_groups,
                (unsigned long long)st.flat_groups, (unsigned long long)st.run_codes,
                (unsigned long long)st.changed_pixels, (unsigned long long)st.raw_tail_pixels,
                (unsigned long long)st.qoi_index, (unsigned long long)st.qoi_diff,
                (unsigned long long)st.qoi_luma, (unsigned long long)st.qoi_rgb,
                (unsigned long long)st.gw8_bits, (unsigned long long)st.run_bits,
                (unsigned long long)st.mask_bits, (unsigned long long)st.copy_up_bits,
                (unsigned long long)st.tail_bits);
}

static Status encode_file(uint32_t w, uint32_t h, const char* raw_path, const char* out_path,
                          Stats& out_stats, uint32_t* out_crc = nullptr) {
    uint64_t raw64 = 0;
    if (!raw_bytes_for(w, h, &raw64)) return ERR_ARG;
    FILE* in = std::fopen(raw_path, "rb");
    if (!in) return ERR_ARG;
    if (std::fseek(in, 0, SEEK_END) != 0) { std::fclose(in); return ERR_ARG; }
    long actual = std::ftell(in);
    std::rewind(in);
    if (actual < 0 || (uint64_t)actual != raw64) {
        std::fclose(in);
        return ERR_RAW_SIZE;
    }
    FILE* out = std::fopen(out_path, "wb");
    if (!out) { std::fclose(in); return ERR_ARG; }
    FileSink fs{out, false};
    Sink sink{&fs, file_sink};
    Encoder enc;
    Status st = enc.begin(sink, w, h);
    size_t row_bytes = (size_t)w * 3u;
    std::vector<uint8_t> row(row_bytes);
    for (uint32_t y = 0; st == OK && y < h; ++y) {
        if (std::fread(row.data(), 1, row_bytes, in) != row_bytes) {
            st = ERR_RAW_SIZE;
            break;
        }
        st = enc.push_row(row.data(), row_bytes);
    }
    if (st == OK) st = enc.finish();
    if (std::fclose(out) != 0 && st == OK) st = ERR_IO;
    std::fclose(in);
    if (st == OK) {
        out_stats = enc.stats();
        if (out_crc) *out_crc = enc.payload_crc32();
    }
    return st;
}

static int cmd_encode(int argc, char** argv) {
    if (argc != 6) {
        std::fprintf(stderr, "usage: rgb8_cli encode <width> <height> <raw-in> <stream-out>\n");
        return 2;
    }
    uint32_t w = 0, h = 0;
    if (!parse_u32(argv[2], w) || !parse_u32(argv[3], h)) {
        std::fprintf(stderr, "invalid width/height\n");
        return 2;
    }
    Stats st;
    uint32_t pcrc = 0;
    Status s = encode_file(w, h, argv[4], argv[5], st, &pcrc);
    if (s != OK) {
        std::printf("{\"ok\":false,\"status\":\"%s\"}\n", status_name(s));
        return 1;
    }
    std::printf("{\"ok\":true,");
    print_stats(st, w, h);
    std::printf(",\"payload_crc32\":\"%08x\"}\n", (unsigned)pcrc);
    return 0;
}

static int cmd_decode(int argc, char** argv) {
    if (argc != 4) {
        std::fprintf(stderr, "usage: rgb8_cli decode <stream-in> <raw-out>\n");
        return 2;
    }
    std::vector<uint8_t> stream;
    if (!read_file(argv[2], stream)) {
        std::fprintf(stderr, "cannot read stream\n");
        return 2;
    }
    size_t raw_len = 0;
    Stats st;
    Status s = decode(stream.data(), stream.size(), nullptr, 0, &raw_len, &st);
    if (s != ERR_CAPACITY) {
        std::printf("{\"ok\":false,\"status\":\"%s\"}\n", status_name(s));
        return 1;
    }
    std::vector<uint8_t> raw(raw_len);
    s = decode(stream.data(), stream.size(), raw.data(), raw.size(), &raw_len, &st);
    if (s != OK) {
        std::printf("{\"ok\":false,\"status\":\"%s\"}\n", status_name(s));
        return 1;
    }
    if (!write_file(argv[3], raw.data(), raw.size())) {
        std::fprintf(stderr, "cannot write raw output\n");
        return 2;
    }
    std::printf("{\"ok\":true,");
    // width/height are recovered from the stream header
    uint32_t w = get32le(stream.data() + 8), h = get32le(stream.data() + 12);
    print_stats(st, w, h);
    std::printf("}\n");
    return 0;
}

static int cmd_roundtrip(int argc, char** argv) {
    if (argc != 6) {
        std::fprintf(stderr, "usage: rgb8_cli roundtrip <width> <height> <raw-in> <stream-out>\n");
        return 2;
    }
    uint32_t w = 0, h = 0;
    if (!parse_u32(argv[2], w) || !parse_u32(argv[3], h)) {
        std::fprintf(stderr, "invalid width/height\n");
        return 2;
    }
    Stats encs, dst;
    Status s = encode_file(w, h, argv[4], argv[5], encs);
    if (s != OK) {
        std::printf("{\"ok\":false,\"phase\":\"encode\",\"status\":\"%s\"}\n", status_name(s));
        return 1;
    }
    std::vector<uint8_t> stream, original, decoded;
    if (!read_file(argv[5], stream) || !read_file(argv[4], original)) {
        std::fprintf(stderr, "cannot read files\n");
        return 2;
    }
    size_t rl = 0;
    s = decode(stream.data(), stream.size(), nullptr, 0, &rl, &dst);
    if (s != ERR_CAPACITY) {
        std::printf("{\"ok\":false,\"phase\":\"decode\",\"status\":\"%s\"}\n", status_name(s));
        return 1;
    }
    decoded.resize(rl);
    s = decode(stream.data(), stream.size(), decoded.data(), decoded.size(), &rl, &dst);
    if (s != OK) {
        std::printf("{\"ok\":false,\"phase\":\"decode\",\"status\":\"%s\"}\n", status_name(s));
        return 1;
    }
    bool exact = decoded == original;
    bool stats_ok = stats_modes_equal(encs, dst);
    std::printf("{\"ok\":%s,\"roundtrip\":\"%s\",\"stats_match\":%d,\"actual_bytes\":%zu,\"encode_total_bytes\":%llu,",
                exact && stats_ok ? "true" : "false", exact ? "exact" : "mismatch",
                stats_ok ? 1 : 0, stream.size(), (unsigned long long)encs.total_bytes);
    print_stats(encs, w, h);
    std::printf("}\n");
    return exact && stats_ok ? 0 : 1;
}

static int cmd_info(int argc, char** argv) {
    if (argc != 3) {
        std::fprintf(stderr, "usage: rgb8_cli info <stream>\n");
        return 2;
    }
    std::vector<uint8_t> stream;
    if (!read_file(argv[2], stream)) {
        std::fprintf(stderr, "cannot read stream\n");
        return 2;
    }
    if (stream.size() < 32 || std::memcmp(stream.data(), kMagic, 4) != 0) {
        std::printf("{\"ok\":false,\"status\":\"%s\"}\n", stream.size() < 4 ? "ERR_TRUNCATED" : "ERR_MAGIC");
        return 1;
    }
    size_t rl = 0;
    Stats st;
    Status s = decode(stream.data(), stream.size(), nullptr, 0, &rl, &st);
    if (s != ERR_CAPACITY) {
        std::printf("{\"ok\":false,\"status\":\"%s\"}\n", status_name(s));
        return 1;
    }
    uint32_t w = get32le(stream.data() + 8), h = get32le(stream.data() + 12);
    uint64_t bits = get64le(stream.data() + stream.size() - 12);
    uint32_t pcrc = get32le(stream.data() + stream.size() - 4);
    uint32_t hcrc = get32le(stream.data() + 16);
    std::printf("{\"ok\":true,\"magic\":\"QNRG\",\"version\":%u,\"layout\":%u,\"flags\":%u,"
                "\"width\":%u,\"height\":%u,\"raw_bytes\":%zu,\"payload_bits\":%llu,"
                "\"payload_bytes\":%llu,\"total_bytes\":%zu,\"header_crc32\":\"%08x\","
                "\"payload_crc32\":\"%08x\",\"metadata_valid\":true}\n",
                (unsigned)stream[4], (unsigned)stream[5], (unsigned)stream[6], w, h, rl,
                (unsigned long long)bits, (unsigned long long)((bits + 7) / 8), stream.size(),
                (unsigned)hcrc, (unsigned)pcrc);
    return 0;
}

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: rgb8_cli <encode|decode|roundtrip|info> ...\n");
        return 2;
    }
    std::string cmd = argv[1];
    if (cmd == "encode") return cmd_encode(argc, argv);
    if (cmd == "decode") return cmd_decode(argc, argv);
    if (cmd == "roundtrip") return cmd_roundtrip(argc, argv);
    if (cmd == "info") return cmd_info(argc, argv);
    std::fprintf(stderr, "unknown command: %s\n", cmd.c_str());
    return 2;
}
