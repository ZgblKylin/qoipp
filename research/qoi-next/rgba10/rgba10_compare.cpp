// RGBA10 (task-49): actual full-stream comparison on the 45 regression items.
//   candidate: QNA9 v2 RGBA32 stream, complete 20 B header + payload + 12 B tail
//   baseline : original QOI RGBA32 (channels=4), complete stream from qoi_encode
// Also decodes both actual streams byte-exactly, writes SHA-256 and CSV.
// Reads items TSV (paths relative to --root). Writes only --results and --dump.
#include "qn_rgba10_buffers.hpp"
#include "qoi_ref.hpp"
#include "sha256_min.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <sys/stat.h>
#include <vector>

static bool read_file(const std::string& path, std::vector<uint8_t>& out) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    std::fseek(f, 0, SEEK_END);
    const long n = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    if (n < 0) { std::fclose(f); return false; }
    out.resize((size_t)n);
    const bool ok = (n == 0) || (std::fread(out.data(), 1, (size_t)n, f) == (size_t)n);
    std::fclose(f);
    return ok;
}
static bool write_file(const std::string& path, const std::vector<uint8_t>& v) {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    const bool ok = v.empty() || (std::fwrite(v.data(), 1, v.size(), f) == v.size());
    std::fclose(f);
    return ok;
}

struct Item {
    std::string id, set;
    uint32_t W = 0, H = 0;
    uint64_t pixels = 0;
    std::string rgba32;
    long long legacy_qoi_bytes = -1;
};

static std::vector<Item> read_items(const std::string& path) {
    std::vector<Item> items;
    std::ifstream f(path.c_str());
    std::string line;
    if (!std::getline(f, line)) return items;
    std::vector<std::string> cols;
    {
        std::stringstream ss(line);
        std::string c;
        while (std::getline(ss, c, '\t')) { if (!c.empty() && c.back() == '\r') c.pop_back(); cols.push_back(c); }
    }
    std::map<std::string, size_t> idx;
    for (size_t i = 0; i < cols.size(); ++i) idx[cols[i]] = i;
    for (const char* n : {"id", "set", "width", "height", "pixels", "rgba32"})
        if (!idx.count(n)) return items;
    while (std::getline(f, line)) {
        if (line.empty()) continue;
        std::vector<std::string> flds;
        std::stringstream ss(line);
        std::string c;
        while (std::getline(ss, c, '\t')) { if (!c.empty() && c.back() == '\r') c.pop_back(); flds.push_back(c); }
        while (flds.size() < cols.size()) flds.push_back("");
        Item it;
        auto S = [&](const char* k) { return flds[idx[k]]; };
        it.id = S("id"); it.set = S("set");
        it.W = (uint32_t)std::strtoul(S("width").c_str(), nullptr, 10);
        it.H = (uint32_t)std::strtoul(S("height").c_str(), nullptr, 10);
        it.pixels = std::strtoull(S("pixels").c_str(), nullptr, 10);
        it.rgba32 = S("rgba32");
        if (idx.count("legacy_qoi_rgba_bytes") && !S("legacy_qoi_rgba_bytes").empty())
            it.legacy_qoi_bytes = std::strtoll(S("legacy_qoi_rgba_bytes").c_str(), nullptr, 10);
        items.push_back(it);
    }
    return items;
}

struct Row {
    Item it;
    uint64_t qoi_bytes = 0;
    std::string qoi_sha, qoi_roundtrip = "not_run";
    bool qoi_legacy_match = false;
    uint64_t cand_bytes = 0;
    double cand_bpp = 0.0, ratio = 0.0;
    std::string cand_sha, cand_roundtrip = "not_run";
    uint64_t payload_bits = 0;
    uint64_t refs = 0, rgba_literals = 0, qidx = 0, qdiff = 0, qluma = 0, qrgb = 0;
    uint64_t mask_groups = 0, gw8_groups = 0, run_groups = 0, copy_up_groups = 0, changed = 0;
    std::string errors;
};

static bool do_qoi(const Item& it, const std::vector<uint8_t>& rgba, Row& r, std::vector<uint8_t>* out) {
    const uint64_t n = it.pixels;
    const uint64_t ref_bound = 22ULL + n * 5ULL;
    const uint64_t rgba_bytes = n * 4ULL;
    std::vector<uint8_t> arena((size_t)(std::max<uint64_t>(ref_bound, rgba_bytes) + 64ULL), 0u);
    qoipp_bench::qoi_ref_set_arena(arena.data());
    qoi_desc desc;
    std::memset(&desc, 0, sizeof desc);
    desc.width = it.W; desc.height = it.H; desc.channels = 4u; desc.colorspace = 0u;
    int qlen = 0;
    void* p = qoi_encode(rgba.data(), &desc, &qlen);
    if (!p || p != (void*)arena.data() || qlen <= 0) { r.errors += "qoi_encode_failed;"; return false; }
    r.qoi_bytes = (uint64_t)qlen;
    std::vector<uint8_t> qstream(arena.begin(), arena.begin() + qlen);
    r.qoi_sha = Sha256::of(qstream.data(), qstream.size());
    if (out) *out = qstream;
    // Decode the actual QOI stream in the same arena and compare all 4 channels.
    qoi_desc dd; std::memset(&dd, 0, sizeof dd);
    void* dp = qoi_decode(qstream.data(), qlen, &dd, 0);
    if (!dp) { r.errors += "qoi_decode_failed;"; return false; }
    if (dp != (void*)arena.data()) { r.errors += "qoi_decode_arena_mismatch;"; return false; }
    const bool rt = (dd.width == it.W && dd.height == it.H && dd.channels == 4u && dd.colorspace == 0u &&
                     std::memcmp(arena.data(), rgba.data(), (size_t)(n * 4u)) == 0);
    r.qoi_roundtrip = rt ? "exact" : "mismatch";
    if (!rt) { r.errors += "qoi_roundtrip_mismatch;"; return false; }
    if (it.legacy_qoi_bytes >= 0) {
        r.qoi_legacy_match = ((long long)r.qoi_bytes == it.legacy_qoi_bytes);
        if (!r.qoi_legacy_match) r.errors += "qoi_legacy_size_mismatch;";
    }
    return r.qoi_legacy_match || it.legacy_qoi_bytes < 0;
}

int main(int argc, char** argv) {
    std::string root = ".", items_path, res_dir, dump_dir;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&]() -> std::string { if (i + 1 >= argc) { std::fprintf(stderr, "missing value for %s\n", a.c_str()); std::exit(2); } return argv[++i]; };
        if (a == "--root") root = next();
        else if (a == "--items") items_path = next();
        else if (a == "--results") res_dir = next();
        else if (a == "--dump") dump_dir = next();
        else { std::fprintf(stderr, "unknown arg %s\n", a.c_str()); return 2; }
    }
    if (items_path.empty() || res_dir.empty()) { std::fprintf(stderr, "--items and --results required\n"); return 2; }
    std::vector<Item> items = read_items(items_path);
    if (items.empty()) { std::fprintf(stderr, "no items\n"); return 2; }
    if (!dump_dir.empty()) {
        for (const char* sub : {"", "/rgba10", "/upstream"}) {
            std::string p = dump_dir + sub;
            ::mkdir(p.c_str(), 0755);
        }
    }
    std::vector<Row> rows;
    int failures = 0;
    uint64_t total_cand = 0, total_qoi = 0;
    int wins = 0, ties = 0, losses = 0;
    for (size_t ii = 0; ii < items.size(); ++ii) {
        const Item& it = items[ii];
        Row r; r.it = it;
        std::vector<uint8_t> rgba;
        if (!read_file(root + "/" + it.rgba32, rgba)) {
            r.errors += "read_rgba_failed;"; failures++; rows.push_back(r); continue;
        }
        const uint64_t exp = (uint64_t)it.W * it.H * 4u;
        if (rgba.size() != (size_t)exp || it.pixels != (uint64_t)it.W * it.H) {
            r.errors += "raw_size_mismatch;"; failures++; rows.push_back(r); continue;
        }
        // ---- candidate QNA9 v2 RGBA32: actual full stream + actual roundtrip ----
        {
            std::vector<uint8_t> st, dec;
            qna10::RgbaStats stats;
            qna10::Status e = qna10::encode_rgba10_buffer(rgba.data(), rgba.size(), it.W, it.H, st, &stats);
            if (e == qna10::OK) {
                r.cand_bytes = st.size();
                r.cand_bpp = 8.0 * (double)st.size() / (double)it.pixels;
                r.cand_sha = Sha256::of(st.data(), st.size());
                r.payload_bits = stats.payload_bits;
                r.refs = stats.qoi_ref17;
                r.rgba_literals = stats.qoi_rgba;
                r.qidx = stats.qoi_index; r.qdiff = stats.qoi_diff; r.qluma = stats.qoi_luma; r.qrgb = stats.qoi_rgb;
                r.mask_groups = stats.mask_groups; r.gw8_groups = stats.gw8_groups;
                r.run_groups = stats.run_groups; r.copy_up_groups = stats.copy_up_groups;
                r.changed = stats.changed_pixels;
                uint32_t dw = 0, dh = 0;
                qna10::RgbaStats dstats;
                e = qna10::decode_rgba10_alloc(st.data(), st.size(), dec, &dw, &dh, &dstats);
                const bool rt = (e == qna10::OK && dw == it.W && dh == it.H && dec == rgba);
                r.cand_roundtrip = rt ? "exact" : "mismatch";
                if (!rt) r.errors += std::string("cand_roundtrip_") + qna10::status_name(e) + ";";
                if (e == qna10::OK && !qna10::stats_modes_equal(stats, dstats)) r.errors += "cand_stats_mismatch;";
                if (e == qna10::OK) {
                    if (dstats.payload_bits != r.payload_bits) r.errors += "cand_payload_bits_mismatch;";
                    if (dstats.qoi_ref17 != r.refs) r.errors += "cand_ref_count_mismatch;";
                }
                if (r.payload_bits != stats.gw8_bits + stats.run_bits + stats.mask_bits + stats.copy_up_bits + stats.tail_bits)
                    r.errors += "cand_bit_accounting_mismatch;";
                if (!dump_dir.empty()) {
                    if (!write_file(dump_dir + "/rgba10/" + it.id + ".qna9v2-rgba", st)) r.errors += "cand_dump_write_failed;";
                }
            } else {
                r.errors += std::string("cand_encode_") + qna10::status_name(e) + ";";
            }
            if (r.cand_roundtrip != "exact") failures++;
        }
        // ---- original QOI RGBA32: actual full stream + actual roundtrip ----
        {
            std::vector<uint8_t> qstream;
            if (!do_qoi(it, rgba, r, &qstream)) failures++;
            else if (!dump_dir.empty()) {
                if (!write_file(dump_dir + "/upstream/" + it.id + ".qoi-rgba", qstream)) r.errors += "qoi_dump_write_failed;";
            }
        }
        total_cand += r.cand_bytes;
        total_qoi += r.qoi_bytes;
        if (r.cand_bytes < r.qoi_bytes) wins++;
        else if (r.cand_bytes == r.qoi_bytes) ties++;
        else losses++;
        if (!r.errors.empty() && r.errors != "qoi_legacy_size_mismatch;") failures++;
        rows.push_back(r);
        if ((ii + 1) % 5 == 0 || ii + 1 == items.size()) {
            std::printf("[compare] %zu/%zu %s cand=%llu qoi=%llu %s refs=%llu\n",
                        ii + 1, items.size(), it.id.c_str(),
                        (unsigned long long)r.cand_bytes, (unsigned long long)r.qoi_bytes,
                        r.cand_bytes < r.qoi_bytes ? "WIN" : (r.cand_bytes == r.qoi_bytes ? "TIE" : "LOSS"),
                        (unsigned long long)r.refs);
            std::fflush(stdout);
        }
    }
    // ---- CSV ----
    const std::string csv_path = res_dir + "/comparison.csv";
    FILE* cf = std::fopen(csv_path.c_str(), "wb");
    if (!cf) { std::fprintf(stderr, "cannot write %s\n", csv_path.c_str()); return 2; }
    std::fprintf(cf, "id,set,width,height,pixels,qoi_rgba_bytes,qoi_rgba_sha256,qoi_roundtrip,qoi_legacy_match,");
    std::fprintf(cf, "rgba10_bytes,rgba10_bpp,payload_bits,rgba10_sha256,rgba10_roundtrip,rgba10_minus_qoi_bytes,margin_bytes,qoi_over_rgba10_ratio,verdict,");
    std::fprintf(cf, "qoi_ref17,qoi_rgba_literals,qoi_index,qoi_diff,qoi_luma,qoi_rgb,mask_groups,gw8_groups,run_groups,copy_up_groups,changed_pixels,errors\n");
    for (const Row& r : rows) {
        const Item& it = r.it;
        const char* verdict = r.cand_bytes < r.qoi_bytes ? "win" : (r.cand_bytes == r.qoi_bytes ? "tie" : "loss");
        const long long diff = (long long)r.cand_bytes - (long long)r.qoi_bytes;
        const long long margin = (long long)r.qoi_bytes - (long long)r.cand_bytes;
        const double ratio = r.cand_bytes ? (double)r.qoi_bytes / (double)r.cand_bytes : 0.0;
        std::fprintf(cf, "%s,%s,%u,%u,%llu,%llu,%s,%s,%d,%llu,%.6f,%llu,%s,%s,%lld,%lld,%.6f,%s,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,",
                     it.id.c_str(), it.set.c_str(), it.W, it.H, (unsigned long long)it.pixels,
                     (unsigned long long)r.qoi_bytes, r.qoi_sha.c_str(), r.qoi_roundtrip.c_str(), r.qoi_legacy_match ? 1 : 0,
                     (unsigned long long)r.cand_bytes, r.cand_bpp, (unsigned long long)r.payload_bits,
                     r.cand_sha.c_str(), r.cand_roundtrip.c_str(), diff, margin, ratio, verdict,
                     (unsigned long long)r.refs, (unsigned long long)r.rgba_literals, (unsigned long long)r.qidx,
                     (unsigned long long)r.qdiff, (unsigned long long)r.qluma, (unsigned long long)r.qrgb,
                     (unsigned long long)r.mask_groups, (unsigned long long)r.gw8_groups,
                     (unsigned long long)r.run_groups, (unsigned long long)r.copy_up_groups, (unsigned long long)r.changed);
        std::string esc;
        for (char ch : r.errors) { if (ch == ',' || ch == '"') esc += ' '; else esc += ch; }
        std::fprintf(cf, "%s\n", esc.c_str());
    }
    std::fclose(cf);
    std::printf("[compare] wrote %s rows=%zu failures=%d\n", csv_path.c_str(), rows.size(), failures);
    std::printf("[compare] totals candidate=%llu qoi=%llu delta=%lld wins=%d ties=%d losses=%d\n",
                (unsigned long long)total_cand, (unsigned long long)total_qoi,
                (long long)total_cand - (long long)total_qoi, wins, ties, losses);
    return failures == 0 ? 0 : 1;
}
