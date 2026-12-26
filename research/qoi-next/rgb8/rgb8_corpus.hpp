// Shared CSV metadata and raw corpus discovery for round-8 RGB8 measurement tools.
#ifndef QN_RGB8_CORPUS_HPP
#define QN_RGB8_CORPUS_HPP

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <unordered_map>
#include <vector>

namespace qnrgb8corpus {

struct CorpusMeta {
    uint32_t width = 0;
    uint32_t height = 0;
    std::string split;
    std::string category;
    std::string group;
    std::string family;
    std::string bucket;
};

inline std::string trim_cr(std::string s) {
    while (!s.empty() && (s.back() == '\r' || s.back() == '\n')) s.pop_back();
    return s;
}

inline std::vector<std::string> split_csv(const std::string& line) {
    std::vector<std::string> out;
    std::string cur;
    bool quoted = false;
    for (size_t i = 0; i < line.size(); ++i) {
        char c = line[i];
        if (quoted) {
            if (c == '"') {
                if (i + 1 < line.size() && line[i + 1] == '"') { cur.push_back('"'); ++i; }
                else quoted = false;
            } else {
                cur.push_back(c);
            }
        } else if (c == '"') {
            quoted = true;
        } else if (c == ',') {
            out.push_back(cur);
            cur.clear();
        } else if (c != '\r') {
            cur.push_back(c);
        }
    }
    out.push_back(cur);
    return out;
}

inline int find_col(const std::vector<std::string>& hdr, const std::string& a,
                    const std::string& b = std::string(), const std::string& c = std::string()) {
    for (int k = 0; k < 3; ++k) {
        const std::string& name = (k == 0) ? a : (k == 1 ? b : c);
        if (name.empty()) continue;
        for (size_t i = 0; i < hdr.size(); ++i)
            if (hdr[i] == name) return (int)i;
    }
    return -1;
}

inline std::string family_of(const std::string& id) {
    size_t end = id.size();
    while (end > 0 && id[end - 1] >= '0' && id[end - 1] <= '9') --end;
    return id.substr(0, end);
}

inline uint64_t parse_u64(const std::string& s) {
    return std::strtoull(s.c_str(), nullptr, 10);
}

inline bool load_meta_csv(const std::string& path, const std::string& split,
                          std::unordered_map<std::string, CorpusMeta>& meta) {
    std::ifstream in(path);
    if (!in) return false;
    std::string line;
    if (!std::getline(in, line)) return false;
    if (line.size() >= 3 && (unsigned char)line[0] == 0xEF && (unsigned char)line[1] == 0xBB &&
        (unsigned char)line[2] == 0xBF) line.erase(0, 3);
    std::vector<std::string> hdr = split_csv(trim_cr(line));
    int c_id = find_col(hdr, "item", "id");
    int c_layout = find_col(hdr, "layout");
    int c_w = find_col(hdr, "width");
    int c_h = find_col(hdr, "height");
    int c_category = find_col(hdr, "category");
    int c_group = find_col(hdr, "group");
    int c_bucket = find_col(hdr, "bucket");
    if (c_id < 0 || c_layout < 0 || c_w < 0 || c_h < 0) return false;
    while (std::getline(in, line)) {
        line = trim_cr(line);
        if (line.empty()) continue;
        std::vector<std::string> row = split_csv(line);
        if ((int)row.size() <= std::max(std::max(c_id, c_layout), std::max(c_w, c_h))) continue;
        if (row[c_layout] != "rgb24") continue;
        CorpusMeta m;
        m.split = split;
        m.width = (uint32_t)parse_u64(row[c_w]);
        m.height = (uint32_t)parse_u64(row[c_h]);
        m.category = (c_category >= 0 && (int)row.size() > c_category) ? row[c_category] : "";
        m.group = (c_group >= 0 && (int)row.size() > c_group) ? row[c_group] : "";
        m.bucket = (c_bucket >= 0 && (int)row.size() > c_bucket) ? row[c_bucket] : "";
        m.family = family_of(row[c_id]);
        meta[row[c_id]] = m;
    }
    return true;
}

inline std::unordered_map<std::string, std::string> discover_rgb24_raws(
    const std::vector<std::string>& dirs) {
    std::unordered_map<std::string, std::string> out;
    const std::string suffix = "_rgb24.raw";
    for (const std::string& d : dirs) {
        std::error_code ec;
        if (!std::filesystem::exists(d, ec)) continue;
        std::filesystem::recursive_directory_iterator it(
            d, std::filesystem::directory_options::skip_permission_denied, ec);
        std::filesystem::recursive_directory_iterator end;
        for (; !ec && it != end; it.increment(ec)) {
            std::error_code fec;
            if (!it->is_regular_file(fec)) continue;
            std::string name = it->path().filename().string();
            if (name.size() <= suffix.size()) continue;
            if (name.compare(name.size() - suffix.size(), suffix.size(), suffix) != 0) continue;
            std::string id = name.substr(0, name.size() - suffix.size());
            if (out.find(id) == out.end()) out[id] = it->path().string();
        }
    }
    return out;
}

}  // namespace qnrgb8corpus

#endif
