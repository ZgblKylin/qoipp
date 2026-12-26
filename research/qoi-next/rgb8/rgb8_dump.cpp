// Materialize all 105 actual QNRG v1 RGB24 streams in one process (ignored bin/ only).
#include "qn_rgb8.hpp"
#include "rgb8_corpus.hpp"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <unordered_map>
#include <vector>

using namespace qnrgb8;
using namespace qnrgb8corpus;

struct FileSink {
    FILE* f;
    bool failed;
};
static bool file_sink(void* ctx, const uint8_t* data, size_t len) {
    FileSink* s = (FileSink*)ctx;
    if (s->failed) return false;
    if (len && std::fwrite(data, 1, len, s->f) != len) { s->failed = true; return false; }
    return true;
}
static bool read_whole(const std::string& path, std::vector<uint8_t>& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    in.seekg(0, std::ios::end);
    std::streamoff n = in.tellg();
    if (n < 0) return false;
    in.seekg(0, std::ios::beg);
    out.resize((size_t)n);
    return out.empty() || (bool)in.read((char*)out.data(), n);
}

int main(int argc, char** argv) {
    if (argc < 6) {
        std::fprintf(stderr, "usage: rgb8_dump <rgb_csv> <streams_csv> <holdout_csv> <out_dir> <raw_dir>...\n");
        return 2;
    }
    std::string rgb_csv = argv[1], streams_csv = argv[2], holdout_csv = argv[3], out_dir = argv[4];
    std::vector<std::string> raw_dirs;
    for (int i = 5; i < argc; ++i) raw_dirs.push_back(argv[i]);
    std::unordered_map<std::string, CorpusMeta> meta;
    if (!load_meta_csv(streams_csv, "main", meta) || !load_meta_csv(holdout_csv, "holdout", meta)) {
        std::fprintf(stderr, "failed to load metadata csvs\n");
        return 2;
    }
    auto raws = discover_rgb24_raws(raw_dirs);
    std::ifstream in(rgb_csv);
    if (!in) { std::fprintf(stderr, "cannot open rgb csv\n"); return 2; }
    std::string line;
    bool first = true;
    int c_id = -1, c_ref = -1, c_maskup = -1;
    int rows = 0, missing = 0, equal = 0, roundtrip = 0;
    int expected_rows = 105;
    if (const char* er = std::getenv("QN_RGB8_EXPECT_ROWS")) expected_rows = std::atoi(er);
    uint64_t total = 0;
    while (std::getline(in, line)) {
        line = trim_cr(line);
        if (line.empty()) continue;
        std::vector<std::string> row = split_csv(line);
        if (first) {
            first = false;
            c_id = find_col(row, "id");
            c_ref = find_col(row, "ref");
            c_maskup = find_col(row, "maskUp");
            continue;
        }
        const std::string& id = row[c_id];
        uint64_t ref = parse_u64(row[c_ref]);
        uint64_t maskup = parse_u64(row[c_maskup]);
        auto mi = meta.find(id);
        auto pi = raws.find(id);
        if (mi == meta.end() || pi == raws.end()) { ++missing; continue; }
        std::vector<uint8_t> raw;
        if (!read_whole(pi->second, raw)) { ++missing; continue; }
        const CorpusMeta& m = mi->second;
        if (raw.size() != (size_t)m.width * m.height * 3u) { ++missing; continue; }
        std::string out_path = out_dir + "/" + id + ".rgb8";
        FILE* out = std::fopen(out_path.c_str(), "wb");
        if (!out) { ++missing; continue; }
        FileSink fs{out, false};
        Sink sink{&fs, file_sink};
        Encoder enc;
        Status es = enc.begin(sink, m.width, m.height);
        size_t rb = (size_t)m.width * 3u;
        for (uint32_t y = 0; es == OK && y < m.height; ++y)
            es = enc.push_row(raw.data() + (size_t)y * rb, rb);
        if (es == OK) es = enc.finish();
        if (std::fclose(out) != 0 && es == OK) es = ERR_IO;
        if (es != OK) { std::fprintf(stderr, "encode failed %s: %s\n", id.c_str(), status_name(es)); ++missing; continue; }
        uint64_t actual = enc.total_bytes();
        if (actual != maskup) {
            std::fprintf(stderr, "MISMATCH %s actual=%llu maskup=%llu\n", id.c_str(),
                         (unsigned long long)actual, (unsigned long long)maskup);
        } else {
            ++equal;
        }
        // Optional readback decode is skipped here: measure/test already prove the in-memory
        // stream decodes byte-exactly, and this tool only materializes bytes for audit.
        (void)roundtrip;
        (void)ref;
        total += actual;
        ++rows;
        if (rows % 10 == 0) std::fprintf(stderr, "[dump] %d rows, total=%llu, equal=%d\n",
                                          rows, (unsigned long long)total, equal);
    }
    std::printf("dumped_rows=%d missing=%d maskup_equal=%d total_bytes=%llu (readback skipped)\n",
                rows, missing, equal, (unsigned long long)total);
    return (rows == expected_rows && missing == 0 && equal == rows) ? 0 : 1;
}
