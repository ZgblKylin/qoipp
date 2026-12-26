// QOI Next round 7: W8/GW8 196-stream measurement and reconciliation tool.
// Reads the authoritative sizes.csv (estimates), all_streams.csv (geometry) and
// the round6 raw files; encodes + decodes every stream for W8 and GW8 and
// checks the actual bytes against the estimate columns.
#include "qn_rate8.hpp"

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <string>
#include <vector>

using namespace qnrate8;

struct Csv {
    std::vector<std::string> header;
    std::vector<std::vector<std::string>> rows;
};

static std::vector<std::string> split_csv(const std::string& line) {
    std::vector<std::string> out;
    std::string cur;
    bool inq = false;
    for (size_t i = 0; i < line.size(); ++i) {
        char c = line[i];
        if (c == '"') { inq = !inq; continue; }
        if (c == ',' && !inq) { out.push_back(cur); cur.clear(); } else cur.push_back(c);
    }
    out.push_back(cur);
    return out;
}

static bool load_csv(const std::string& path, Csv& out) {
    std::ifstream f(path.c_str(), std::ios::binary);
    if (!f) return false;
    std::string line;
    bool first = true;
    while (std::getline(f, line)) {
        if (!line.empty() && line[line.size() - 1] == '\r') line.erase(line.size() - 1);
        if (line.empty()) continue;
        if (first) { out.header = split_csv(line); first = false; }
        else out.rows.push_back(split_csv(line));
    }
    return true;
}

static int find_col(const std::vector<std::string>& h, const char* name) {
    for (size_t i = 0; i < h.size(); ++i) if (h[i] == name) return (int)i;
    return -1;
}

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

static bool write_file(const std::string& path, const std::vector<uint8_t>& data) {
    // Deterministic output: leave an identical existing file untouched, otherwise
    // write a temp file and rename it into place.
    std::ifstream in(path.c_str(), std::ios::binary);
    if (in) {
        in.seekg(0, std::ios::end);
        std::streamoff n = in.tellg();
        if (n == (std::streamoff)data.size()) {
            in.seekg(0, std::ios::beg);
            std::vector<uint8_t> cur(data.size());
            if (data.empty() || in.read((char*)cur.data(), (std::streamsize)cur.size())) {
                if (cur == data) return true;
            }
        }
    }
    std::string tmp = path + ".tmp";
    std::ofstream f(tmp.c_str(), std::ios::binary);
    if (!f) return false;
    if (!data.empty()) f.write((const char*)data.data(), (std::streamsize)data.size());
    f.close();
    if (!f) return false;
    if (std::rename(tmp.c_str(), path.c_str()) != 0) return false;
    return true;
}

static int layout_from_name(const std::string& s) {
    if (s == "rgb24") return LAYOUT_RGB24;
    if (s == "i420") return LAYOUT_I420;
    if (s == "nv12") return LAYOUT_NV12;
    return -1;
}

struct StreamMeta { uint32_t width; uint32_t height; uint64_t pixels; std::string alt_codec; };

struct ModeResult {
    uint64_t bytes;
    uint64_t payload_bits;
    uint64_t payload_bytes;
    uint64_t blocks;
    uint64_t raw_tail;
    uint64_t tags[8];
    bool roundtrip_exact;
    bool stats_match;
    std::string error;
};

static ModeResult run_mode(int layout, uint32_t w, uint32_t h, bool transform,
                           const std::vector<uint8_t>& raw, std::vector<uint8_t>* keep_stream) {
    ModeResult r;
    std::memset(&r.tags[0], 0, sizeof(r.tags));
    r.bytes = 0; r.payload_bits = 0; r.payload_bytes = 0; r.blocks = 0; r.raw_tail = 0;
    r.roundtrip_exact = false; r.stats_match = false;
    size_t need = 0;
    Status st = encode((uint8_t)layout, w, h, transform, raw.data(), raw.size(), nullptr, 0, &need, nullptr);
    if (st != ERR_CAPACITY) { r.error = std::string("encode(size): ") + status_name(st); return r; }
    std::vector<uint8_t> out(need);
    Stats es;
    st = encode((uint8_t)layout, w, h, transform, raw.data(), raw.size(), out.data(), out.size(), &need, &es);
    if (st != OK) { r.error = std::string("encode: ") + status_name(st); return r; }
    if (out.size() != 32u + (size_t)((es.payload_bits + 7u) / 8u)) { r.error = "size formula mismatch"; return r; }
    size_t need_raw = 0;
    st = decode(out.data(), out.size(), nullptr, 0, &need_raw, nullptr, nullptr);
    if (st != ERR_CAPACITY) { r.error = std::string("decode(size): ") + status_name(st); return r; }
    if (need_raw != raw.size()) { r.error = "decoded raw size mismatch"; return r; }
    std::vector<uint8_t> back(need_raw);
    Stats ds;
    Header hd;
    st = decode(out.data(), out.size(), back.data(), back.size(), &need_raw, &ds, &hd);
    if (st != OK) { r.error = std::string("decode: ") + status_name(st); return r; }
    r.roundtrip_exact = (back == raw);
    r.stats_match = es.payload_bits == ds.payload_bits && es.blocks == ds.blocks &&
                     es.raw_tail_samples == ds.raw_tail_samples;
    for (int i = 0; i < 8; ++i) r.stats_match = r.stats_match && es.tag_count[i] == ds.tag_count[i];
    r.bytes = out.size();
    r.payload_bits = es.payload_bits;
    r.payload_bytes = es.payload_bytes;
    r.blocks = es.blocks;
    r.raw_tail = es.raw_tail_samples;
    for (int i = 0; i < 8; ++i) r.tags[i] = es.tag_count[i];
    if (keep_stream) *keep_stream = out;
    return r;
}

int main(int argc, char** argv) {
    std::string sizes_path, streams_csv, raw_dir, out_csv, streams_dir;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--sizes" && i + 1 < argc) sizes_path = argv[++i];
        else if (a == "--streams" && i + 1 < argc) streams_csv = argv[++i];
        else if (a == "--raw-dir" && i + 1 < argc) raw_dir = argv[++i];
        else if (a == "--out" && i + 1 < argc) out_csv = argv[++i];
        else if (a == "--streams-dir" && i + 1 < argc) streams_dir = argv[++i];
        else { std::fprintf(stderr, "unknown or incomplete argument: %s\n", a.c_str()); return 2; }
    }
    if (sizes_path.empty() || streams_csv.empty() || raw_dir.empty() || out_csv.empty()) {
        std::fprintf(stderr, "usage: rate8_measure --sizes sizes.csv --streams all_streams.csv --raw-dir raw --out streams.csv [--streams-dir dir]\n");
        return 2;
    }
    Csv sizes, all;
    if (!load_csv(sizes_path, sizes)) { std::fprintf(stderr, "cannot read %s\n", sizes_path.c_str()); return 2; }
    if (!load_csv(streams_csv, all)) { std::fprintf(stderr, "cannot read %s\n", streams_csv.c_str()); return 2; }
    int s_item = find_col(sizes.header, "item"), s_bucket = find_col(sizes.header, "bucket"),
        s_layout = find_col(sizes.header, "layout"), s_pixels = find_col(sizes.header, "pixels"),
        s_ref = find_col(sizes.header, "ref"), s_w8 = find_col(sizes.header, "W8"), s_gw8 = find_col(sizes.header, "GW8");
    if (s_item < 0 || s_bucket < 0 || s_layout < 0 || s_pixels < 0 || s_ref < 0 || s_w8 < 0 || s_gw8 < 0) {
        std::fprintf(stderr, "sizes.csv is missing expected columns\n"); return 2;
    }
    int a_item = find_col(all.header, "item"), a_layout = find_col(all.header, "layout"),
        a_width = find_col(all.header, "width"), a_height = find_col(all.header, "height"),
        a_pixels = find_col(all.header, "pixels"), a_codec = find_col(all.header, "alt_codec");
    if (a_item < 0 || a_layout < 0 || a_width < 0 || a_height < 0 || a_pixels < 0 || a_codec < 0) {
        std::fprintf(stderr, "all_streams.csv is missing expected columns\n"); return 2;
    }
    std::map<std::string, StreamMeta> meta;
    for (const auto& r : all.rows) {
        StreamMeta m;
        m.width = (uint32_t)std::strtoul(r[a_width].c_str(), nullptr, 10);
        m.height = (uint32_t)std::strtoul(r[a_height].c_str(), nullptr, 10);
        m.pixels = std::strtoull(r[a_pixels].c_str(), nullptr, 10);
        m.alt_codec = r[a_codec];
        meta[r[a_item] + "|" + r[a_layout]] = m;
    }
    if (!streams_dir.empty()) {
        std::string cmd = "mkdir -p '" + streams_dir + "'";
        if (std::system(cmd.c_str()) != 0) { std::fprintf(stderr, "cannot create %s\n", streams_dir.c_str()); return 2; }
    }

    std::string out_tmp = out_csv + ".tmp";
    std::ofstream out(out_tmp.c_str(), std::ios::binary);
    if (!out) { std::fprintf(stderr, "cannot write %s\n", out_tmp.c_str()); return 2; }
    out << "item,bucket,layout,width,height,pixels,ref,alt_codec,est_w8,est_gw8,w8_bytes,gw8_bytes,w8_eq_est,gw8_eq_est,"
           "w8_cmp_ref,gw8_cmp_ref,w8_delta_bytes,gw8_delta_bytes,w8_ratio,gw8_ratio,"
           "w8_payload_bits,gw8_payload_bits,w8_payload_bytes,gw8_payload_bytes,w8_pad_bits,gw8_pad_bits,"
           "w8_blocks,gw8_blocks,w8_raw_tail,gw8_raw_tail,"
           "w8_w0,w8_w2,w8_w3,w8_w4,w8_w5,w8_w6,w8_w7,w8_w8,"
           "gw8_w0,gw8_w2,gw8_w3,gw8_w4,gw8_w5,gw8_w6,gw8_w7,gw8_w8,"
           "w8_roundtrip,gw8_roundtrip,w8_stats_match,gw8_stats_match\n";

    uint64_t n_rows = 0, w8_eq = 0, gw8_eq = 0, w8_lt = 0, w8_peq = 0, w8_gt = 0, gw8_lt = 0, gw8_peq = 0, gw8_gt = 0;
    uint64_t w8_bytes_sum = 0, gw8_bytes_sum = 0, ref_sum = 0, w8_est_sum = 0, gw8_est_sum = 0;
    uint64_t rt_fail = 0;
    std::vector<std::string> mismatches;
    for (const auto& r : sizes.rows) {
        if ((int)r.size() <= s_gw8) { std::fprintf(stderr, "short sizes row\n"); return 2; }
        std::string item = r[s_item], bucket = r[s_bucket], layout_s = r[s_layout];
        int layout = layout_from_name(layout_s);
        if (layout < 0) { std::fprintf(stderr, "bad layout %s in sizes.csv\n", layout_s.c_str()); return 2; }
        uint64_t pixels = std::strtoull(r[s_pixels].c_str(), nullptr, 10);
        uint64_t ref = std::strtoull(r[s_ref].c_str(), nullptr, 10);
        uint64_t est_w8 = std::strtoull(r[s_w8].c_str(), nullptr, 10);
        uint64_t est_gw8 = std::strtoull(r[s_gw8].c_str(), nullptr, 10);
        std::string key = item + "|" + layout_s;
        std::map<std::string, StreamMeta>::const_iterator it = meta.find(key);
        if (it == meta.end()) { std::fprintf(stderr, "no geometry for %s\n", key.c_str()); return 2; }
        const StreamMeta& m = it->second;
        if ((uint64_t)m.width * (uint64_t)m.height != pixels || m.pixels != pixels) {
            std::fprintf(stderr, "pixels mismatch for %s\n", key.c_str()); return 2;
        }
        if (expected_raw_size((uint8_t)layout, m.width, m.height) == 0) { std::fprintf(stderr, "bad geometry %s\n", key.c_str()); return 2; }
        std::string base = item;
        std::string subdir;
        if (item.compare(0, 5, "auto_") == 0) { base = item.substr(5); subdir = "auto"; }
        else if (item.compare(0, 5, "photo") == 0) subdir = "photos";
        else if (item.compare(0, 4, "game") == 0) subdir = "games";
        else subdir = "windows";
        std::string raw_path = raw_dir + "/" + subdir + "/" + base + "_" + layout_s + ".raw";
        std::vector<uint8_t> raw;
        if (!read_file(raw_path, raw)) { std::fprintf(stderr, "cannot read %s\n", raw_path.c_str()); return 2; }
        uint64_t need_raw = expected_raw_size((uint8_t)layout, m.width, m.height);
        if ((uint64_t)raw.size() != need_raw) {
            std::fprintf(stderr, "raw size mismatch %s: got %zu expected %llu\n", raw_path.c_str(), raw.size(), (unsigned long long)need_raw);
            return 2;
        }
        bool gw8_transform = (layout == LAYOUT_RGB24);
        std::vector<uint8_t> w8_stream, gw8_stream;
        ModeResult w8 = run_mode(layout, m.width, m.height, false, raw, &w8_stream);
        ModeResult gw = run_mode(layout, m.width, m.height, gw8_transform, raw, &gw8_stream);
        if (!w8.error.empty() || !gw.error.empty()) {
            std::fprintf(stderr, "codec failure %s: w8=%s gw8=%s\n", key.c_str(), w8.error.c_str(), gw.error.c_str());
            return 1;
        }
        if (!w8.roundtrip_exact || !gw.roundtrip_exact || !w8.stats_match || !gw.stats_match) rt_fail++;
        n_rows++;
        w8_bytes_sum += w8.bytes; gw8_bytes_sum += gw.bytes; ref_sum += ref;
        w8_est_sum += est_w8; gw8_est_sum += est_gw8;
        bool eq_w8 = w8.bytes == est_w8, eq_gw8 = gw.bytes == est_gw8;
        if (eq_w8) w8_eq++; else mismatches.push_back("W8 " + key + " actual=" + std::to_string((unsigned long long)w8.bytes) + " est=" + std::to_string((unsigned long long)est_w8));
        if (eq_gw8) gw8_eq++; else mismatches.push_back("GW8 " + key + " actual=" + std::to_string((unsigned long long)gw.bytes) + " est=" + std::to_string((unsigned long long)est_gw8));
        if (w8.bytes < ref) w8_lt++; else if (w8.bytes == ref) w8_peq++; else w8_gt++;
        if (gw.bytes < ref) gw8_lt++; else if (gw.bytes == ref) gw8_peq++; else gw8_gt++;
        if (!streams_dir.empty()) {
            if (!write_file(streams_dir + "/" + base + "_" + layout_s + ".w8.qn8", w8_stream) ||
                !write_file(streams_dir + "/" + base + "_" + layout_s + ".gw8.qn8", gw8_stream)) {
                std::fprintf(stderr, "cannot write stream for %s\n", key.c_str()); return 2;
            }
        }
        char ratio_w8[32], ratio_gw8[32];
        std::snprintf(ratio_w8, sizeof(ratio_w8), "%.6f", (double)w8.bytes / (double)ref);
        std::snprintf(ratio_gw8, sizeof(ratio_gw8), "%.6f", (double)gw.bytes / (double)ref);
        char cmp_w8 = w8.bytes < ref ? '<' : (w8.bytes == ref ? '=' : '>');
        char cmp_gw8 = gw.bytes < ref ? '<' : (gw.bytes == ref ? '=' : '>');
        out << item << ',' << bucket << ',' << layout_s << ',' << m.width << ',' << m.height << ',' << pixels << ','
            << ref << ',' << m.alt_codec << ',' << est_w8 << ',' << est_gw8 << ','
            << w8.bytes << ',' << gw.bytes << ',' << (eq_w8 ? 1 : 0) << ',' << (eq_gw8 ? 1 : 0) << ',' <<
            cmp_w8 << ',' << cmp_gw8 << ',' << ((long long)w8.bytes - (long long)ref) << ',' <<
            ((long long)gw.bytes - (long long)ref) << ',' << ratio_w8 << ',' << ratio_gw8 << ',' <<
            w8.payload_bits << ',' << gw.payload_bits << ',' << w8.payload_bytes << ',' << gw.payload_bytes << ',' <<
            (w8.payload_bytes * 8u - w8.payload_bits) << ',' << (gw.payload_bytes * 8u - gw.payload_bits) << ',' <<
            w8.blocks << ',' << gw.blocks << ',' << w8.raw_tail << ',' << gw.raw_tail;
        static const int kWidths[8] = {0, 2, 3, 4, 5, 6, 7, 8};
        (void)kWidths;
        for (int i = 0; i < 8; ++i) out << ',' << w8.tags[i];
        for (int i = 0; i < 8; ++i) out << ',' << gw.tags[i];
        out << ',' << (w8.roundtrip_exact ? "exact" : "mismatch") << ',' << (gw.roundtrip_exact ? "exact" : "mismatch")
            << ',' << (w8.stats_match ? 1 : 0) << ',' << (gw.stats_match ? 1 : 0) << '\n';
        if (n_rows % 20 == 0) std::fprintf(stderr, "[measure] %llu rows...\n", (unsigned long long)n_rows);
    }
    out.flush();
    out.close();
    if (!out) { std::fprintf(stderr, "write failed for %s\n", out_tmp.c_str()); return 2; }
    if (std::rename(out_tmp.c_str(), out_csv.c_str()) != 0) { std::fprintf(stderr, "cannot rename %s -> %s\n", out_tmp.c_str(), out_csv.c_str()); return 2; }
    std::printf("MEASURE rows=%llu w8_eq_est=%llu gw8_eq_est=%llu w8_cmp_ref=%llu/%llu/%llu gw8_cmp_ref=%llu/%llu/%llu roundtrip_fail=%llu\n",
                (unsigned long long)n_rows, (unsigned long long)w8_eq, (unsigned long long)gw8_eq,
                (unsigned long long)w8_lt, (unsigned long long)w8_peq, (unsigned long long)w8_gt,
                (unsigned long long)gw8_lt, (unsigned long long)gw8_peq, (unsigned long long)gw8_gt,
                (unsigned long long)rt_fail);
    std::printf("MEASURE_TOTALS w8_bytes=%llu gw8_bytes=%llu ref=%llu w8_est=%llu gw8_est=%llu\n",
                (unsigned long long)w8_bytes_sum, (unsigned long long)gw8_bytes_sum, (unsigned long long)ref_sum,
                (unsigned long long)w8_est_sum, (unsigned long long)gw8_est_sum);
    for (size_t i = 0; i < mismatches.size(); ++i) std::printf("EST_MISMATCH %s\n", mismatches[i].c_str());
    if (!mismatches.empty() || rt_fail != 0) return 1;
    return 0;
}
