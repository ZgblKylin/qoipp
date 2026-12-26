// QOI Next round 7: W8/GW8 actual encode/decode measurement on the task-36
// independent holdout set (130 streams: photo 48, game 48, window 2, screen 32).
// Inputs: ignored bin/qoi-next-research/data/round7/streams.tsv (index, raw paths)
// and research/qoi-next/rate8-holdout/results/est_w8_gw8.csv (estimates + upstream).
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

struct Table {
    std::vector<std::string> header;
    std::vector<std::vector<std::string>> rows;
};

static std::vector<std::string> split_line(const std::string& line, char delim) {
    std::vector<std::string> out;
    std::string cur;
    bool inq = false;
    for (size_t i = 0; i < line.size(); ++i) {
        char c = line[i];
        if (c == '"' && delim == ',') { inq = !inq; continue; }
        if (c == delim && !inq) { out.push_back(cur); cur.clear(); } else cur.push_back(c);
    }
    out.push_back(cur);
    return out;
}

static bool load_table(const std::string& path, char delim, Table& out) {
    std::ifstream f(path.c_str(), std::ios::binary);
    if (!f) return false;
    std::string line;
    bool first = true;
    while (std::getline(f, line)) {
        if (!line.empty() && line[line.size() - 1] == '\r') line.erase(line.size() - 1);
        if (line.empty()) continue;
        if (first) { out.header = split_line(line, delim); first = false; }
        else out.rows.push_back(split_line(line, delim));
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

static char est_word_to_cmp(const std::string& s) {
    if (s == "smaller") return '<';
    if (s == "equal") return '=';
    if (s == "larger") return '>';
    return '?';
}

int main(int argc, char** argv) {
    std::string index_path, est_path, out_csv, streams_dir;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--index" && i + 1 < argc) index_path = argv[++i];
        else if (a == "--est" && i + 1 < argc) est_path = argv[++i];
        else if (a == "--out" && i + 1 < argc) out_csv = argv[++i];
        else if (a == "--streams-dir" && i + 1 < argc) streams_dir = argv[++i];
        else { std::fprintf(stderr, "unknown or incomplete argument: %s\n", a.c_str()); return 2; }
    }
    if (index_path.empty() || est_path.empty() || out_csv.empty()) {
        std::fprintf(stderr, "usage: rate8_holdout_measure --index streams.tsv --est est_w8_gw8.csv --out holdout_streams.csv [--streams-dir dir]\n");
        return 2;
    }
    Table idx, est;
    if (!load_table(index_path, '\t', idx)) { std::fprintf(stderr, "cannot read %s\n", index_path.c_str()); return 2; }
    if (!load_table(est_path, ',', est)) { std::fprintf(stderr, "cannot read %s\n", est_path.c_str()); return 2; }
    int i_id = find_col(idx.header, "id"), i_cat = find_col(idx.header, "category"),
        i_grp = find_col(idx.header, "group"), i_lay = find_col(idx.header, "layout"),
        i_w = find_col(idx.header, "width"), i_h = find_col(idx.header, "height"),
        i_px = find_col(idx.header, "pixels"), i_raw = find_col(idx.header, "raw_path"),
        i_bytes = find_col(idx.header, "bytes");
    if (i_id < 0 || i_cat < 0 || i_grp < 0 || i_lay < 0 || i_w < 0 || i_h < 0 || i_px < 0 || i_raw < 0 || i_bytes < 0) {
        std::fprintf(stderr, "streams.tsv is missing expected columns\n"); return 2;
    }
    int e_id = find_col(est.header, "id"), e_lay = find_col(est.header, "layout"),
        e_up = find_col(est.header, "upstream"), e_upb = find_col(est.header, "upstream_bytes"),
        e_w8 = find_col(est.header, "W8_bytes"), e_gw8 = find_col(est.header, "GW8_bytes"),
        e_w8v = find_col(est.header, "W8_vs_upstream"), e_gw8v = find_col(est.header, "GW8_vs_upstream");
    if (e_id < 0 || e_lay < 0 || e_up < 0 || e_upb < 0 || e_w8 < 0 || e_gw8 < 0 || e_w8v < 0 || e_gw8v < 0) {
        std::fprintf(stderr, "est_w8_gw8.csv is missing expected columns\n"); return 2;
    }
    std::map<std::string, std::vector<std::string>> est_map;
    for (const auto& r : est.rows) est_map[r[e_id] + "|" + r[e_lay]] = r;
    if (!streams_dir.empty()) {
        std::string cmd = "mkdir -p '" + streams_dir + "'";
        if (std::system(cmd.c_str()) != 0) { std::fprintf(stderr, "cannot create %s\n", streams_dir.c_str()); return 2; }
    }
    std::string out_tmp = out_csv + ".tmp";
    std::ofstream out(out_tmp.c_str(), std::ios::binary);
    if (!out) { std::fprintf(stderr, "cannot write %s\n", out_tmp.c_str()); return 2; }
    out << "id,category,group,layout,width,height,pixels,upstream,upstream_bytes,est_w8_bytes,est_gw8_bytes,"
           "w8_bytes,gw8_bytes,w8_eq_est,gw8_eq_est,w8_cmp_ref,gw8_cmp_ref,w8_est_cmp_ref,gw8_est_cmp_ref,"
           "w8_est_cmp_match,gw8_est_cmp_match,w8_delta_bytes,gw8_delta_bytes,w8_ratio,gw8_ratio,"
           "w8_payload_bits,gw8_payload_bits,w8_payload_bytes,gw8_payload_bytes,w8_pad_bits,gw8_pad_bits,"
           "w8_blocks,gw8_blocks,w8_raw_tail,gw8_raw_tail,"
           "w8_w0,w8_w2,w8_w3,w8_w4,w8_w5,w8_w6,w8_w7,w8_w8,"
           "gw8_w0,gw8_w2,gw8_w3,gw8_w4,gw8_w5,gw8_w6,gw8_w7,gw8_w8,"
           "w8_roundtrip,gw8_roundtrip,w8_stats_match,gw8_stats_match\n";
    uint64_t n_rows = 0, w8_eq = 0, gw8_eq = 0, w8_cmp_ok = 0, gw8_cmp_ok = 0, rt_fail = 0;
    uint64_t w8_lt = 0, w8_peq = 0, w8_gt = 0, gw8_lt = 0, gw8_peq = 0, gw8_gt = 0;
    uint64_t up_sum = 0, w8_sum = 0, gw8_sum = 0, est_w8_sum = 0, est_gw8_sum = 0;
    std::vector<std::string> mismatches;
    for (const auto& r : idx.rows) {
        if ((int)r.size() <= i_bytes) { std::fprintf(stderr, "short index row\n"); return 2; }
        std::string id = r[i_id], cat = r[i_cat], grp = r[i_grp], layout_s = r[i_lay];
        int layout = layout_from_name(layout_s);
        if (layout < 0) { std::fprintf(stderr, "bad layout %s\n", layout_s.c_str()); return 2; }
        uint32_t w = (uint32_t)std::strtoul(r[i_w].c_str(), nullptr, 10);
        uint32_t h = (uint32_t)std::strtoul(r[i_h].c_str(), nullptr, 10);
        uint64_t px = std::strtoull(r[i_px].c_str(), nullptr, 10);
        uint64_t raw_bytes = std::strtoull(r[i_bytes].c_str(), nullptr, 10);
        std::string key = id + "|" + layout_s;
        std::map<std::string, std::vector<std::string>>::const_iterator it = est_map.find(key);
        if (it == est_map.end()) { std::fprintf(stderr, "no estimate for %s\n", key.c_str()); return 2; }
        const std::vector<std::string>& er = it->second;
        uint64_t upb = std::strtoull(er[e_upb].c_str(), nullptr, 10);
        uint64_t est_w8 = std::strtoull(er[e_w8].c_str(), nullptr, 10);
        uint64_t est_gw8 = std::strtoull(er[e_gw8].c_str(), nullptr, 10);
        if ((uint64_t)w * (uint64_t)h != px) { std::fprintf(stderr, "pixels mismatch %s\n", key.c_str()); return 2; }
        std::string raw_path = r[i_raw];
        std::vector<uint8_t> raw;
        if (!read_file(raw_path, raw)) { std::fprintf(stderr, "cannot read %s\n", raw_path.c_str()); return 2; }
        uint64_t need_raw = expected_raw_size((uint8_t)layout, w, h);
        if (need_raw == 0 || raw.size() != raw_bytes || raw.size() != need_raw) {
            std::fprintf(stderr, "raw size mismatch %s: file=%zu index=%llu expected=%llu\n", key.c_str(), raw.size(),
                         (unsigned long long)raw_bytes, (unsigned long long)need_raw);
            return 2;
        }
        bool gw8_transform = (layout == LAYOUT_RGB24);
        std::vector<uint8_t> w8_stream, gw8_stream;
        ModeResult w8 = run_mode(layout, w, h, false, raw, &w8_stream);
        ModeResult gw = run_mode(layout, w, h, gw8_transform, raw, &gw8_stream);
        if (!w8.error.empty() || !gw.error.empty()) {
            std::fprintf(stderr, "codec failure %s: w8=%s gw8=%s\n", key.c_str(), w8.error.c_str(), gw.error.c_str());
            return 1;
        }
        if (!w8.roundtrip_exact || !gw.roundtrip_exact || !w8.stats_match || !gw.stats_match) rt_fail++;
        n_rows++;
        up_sum += upb; w8_sum += w8.bytes; gw8_sum += gw.bytes; est_w8_sum += est_w8; est_gw8_sum += est_gw8;
        bool eq_w8 = w8.bytes == est_w8, eq_gw8 = gw.bytes == est_gw8;
        if (eq_w8) w8_eq++; else mismatches.push_back("W8 " + key + " actual=" + std::to_string((unsigned long long)w8.bytes) + " est=" + std::to_string((unsigned long long)est_w8));
        if (eq_gw8) gw8_eq++; else mismatches.push_back("GW8 " + key + " actual=" + std::to_string((unsigned long long)gw.bytes) + " est=" + std::to_string((unsigned long long)est_gw8));
        char cmp_w8 = w8.bytes < upb ? '<' : (w8.bytes == upb ? '=' : '>');
        char cmp_gw8 = gw.bytes < upb ? '<' : (gw.bytes == upb ? '=' : '>');
        char est_cmp_w8 = est_word_to_cmp(er[e_w8v]);
        char est_cmp_gw8 = est_word_to_cmp(er[e_gw8v]);
        bool cm_ok_w8 = (cmp_w8 == est_cmp_w8), cm_ok_gw8 = (cmp_gw8 == est_cmp_gw8);
        if (cm_ok_w8) w8_cmp_ok++; else mismatches.push_back("W8 cmp " + key);
        if (cm_ok_gw8) gw8_cmp_ok++; else mismatches.push_back("GW8 cmp " + key);
        if (cmp_w8 == '<') w8_lt++; else if (cmp_w8 == '=') w8_peq++; else w8_gt++;
        if (cmp_gw8 == '<') gw8_lt++; else if (cmp_gw8 == '=') gw8_peq++; else gw8_gt++;
        if (!streams_dir.empty()) {
            if (!write_file(streams_dir + "/" + id + "_" + layout_s + ".w8.qn8", w8_stream) ||
                !write_file(streams_dir + "/" + id + "_" + layout_s + ".gw8.qn8", gw8_stream)) {
                std::fprintf(stderr, "cannot write stream for %s\n", key.c_str()); return 2;
            }
        }
        char ratio_w8[32], ratio_gw8[32];
        std::snprintf(ratio_w8, sizeof(ratio_w8), "%.6f", (double)w8.bytes / (double)upb);
        std::snprintf(ratio_gw8, sizeof(ratio_gw8), "%.6f", (double)gw.bytes / (double)upb);
        out << id << ',' << cat << ',' << grp << ',' << layout_s << ',' << w << ',' << h << ',' << px << ','
            << er[e_up] << ',' << upb << ',' << est_w8 << ',' << est_gw8 << ',' << w8.bytes << ',' << gw.bytes << ','
            << (eq_w8 ? 1 : 0) << ',' << (eq_gw8 ? 1 : 0) << ',' << cmp_w8 << ',' << cmp_gw8 << ',' <<
            est_cmp_w8 << ',' << est_cmp_gw8 << ',' << (cm_ok_w8 ? 1 : 0) << ',' << (cm_ok_gw8 ? 1 : 0) << ',' <<
            ((long long)w8.bytes - (long long)upb) << ',' << ((long long)gw.bytes - (long long)upb) << ',' <<
            ratio_w8 << ',' << ratio_gw8 << ',' << w8.payload_bits << ',' << gw.payload_bits << ',' <<
            w8.payload_bytes << ',' << gw.payload_bytes << ',' << (w8.payload_bytes * 8u - w8.payload_bits) << ',' <<
            (gw.payload_bytes * 8u - gw.payload_bits) << ',' << w8.blocks << ',' << gw.blocks << ',' <<
            w8.raw_tail << ',' << gw.raw_tail;
        for (int i = 0; i < 8; ++i) out << ',' << w8.tags[i];
        for (int i = 0; i < 8; ++i) out << ',' << gw.tags[i];
        out << ',' << (w8.roundtrip_exact ? "exact" : "mismatch") << ',' << (gw.roundtrip_exact ? "exact" : "mismatch")
            << ',' << (w8.stats_match ? 1 : 0) << ',' << (gw.stats_match ? 1 : 0) << '\n';
        if (n_rows % 20 == 0) std::fprintf(stderr, "[holdout] %llu rows...\n", (unsigned long long)n_rows);
    }
    out.flush();
    out.close();
    if (!out) { std::fprintf(stderr, "write failed for %s\n", out_tmp.c_str()); return 2; }
    if (std::rename(out_tmp.c_str(), out_csv.c_str()) != 0) { std::fprintf(stderr, "cannot rename %s -> %s\n", out_tmp.c_str(), out_csv.c_str()); return 2; }
    std::printf("HOLDOUT rows=%llu w8_eq_est=%llu gw8_eq_est=%llu w8_est_cmp_match=%llu gw8_est_cmp_match=%llu roundtrip_fail=%llu\n",
                (unsigned long long)n_rows, (unsigned long long)w8_eq, (unsigned long long)gw8_eq,
                (unsigned long long)w8_cmp_ok, (unsigned long long)gw8_cmp_ok, (unsigned long long)rt_fail);
    std::printf("HOLDOUT_CMP w8=%llu/%llu/%llu gw8=%llu/%llu/%llu\n",
                (unsigned long long)w8_lt, (unsigned long long)w8_peq, (unsigned long long)w8_gt,
                (unsigned long long)gw8_lt, (unsigned long long)gw8_peq, (unsigned long long)gw8_gt);
    std::printf("HOLDOUT_TOTALS upstream=%llu w8=%llu gw8=%llu est_w8=%llu est_gw8=%llu\n",
                (unsigned long long)up_sum, (unsigned long long)w8_sum, (unsigned long long)gw8_sum,
                (unsigned long long)est_w8_sum, (unsigned long long)est_gw8_sum);
    for (size_t i = 0; i < mismatches.size(); ++i) std::printf("HOLDOUT_MISMATCH %s\n", mismatches[i].c_str());
    if (!mismatches.empty() || rt_fail != 0) return 1;
    return 0;
}
