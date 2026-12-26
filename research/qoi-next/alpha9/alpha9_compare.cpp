// alpha9 (task-45): actual full-stream comparison on the same samples.
//   candidate RGBA32  (QNA9 layout 0) vs original QOI RGBA32 (channels=4, full stream)
//   candidate YUVA420P (QNA9 layout 1) vs original QOY channels=4 YCbCr420A (full stream)
// Also records matched alpha-only baselines: QOI RGB (alpha dropped from same RGBA)
// and QOY3 (same YUV, no A), candidate YUVA A-plane bit cost, SHA-256, roundtrips.
//
// Reads research/qoi-next/alpha9/items_alpha9.tsv (paths relative to root).
// Writes only requested results dir and dump dir (both under alpha9 / build-alpha9).
#include "alpha9_buffers.hpp"
#include "qoi_ref.hpp"
#include "qoy_ref.h"
#include "qoypp_bench_image.hpp"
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

namespace qb = qoypp_bench;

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
    std::string id, name, set, group, category, source_kind, real_or_synth;
    uint32_t W = 0, H = 0;
    uint64_t pixels = 0;
    double alpha_min = 0, alpha_max = 0, alpha_zero = 0, alpha_full = 0, alpha_partial = 0;
    std::string rgba32, yuva420p, i420, rgb24;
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
    for (const char* n : {"id", "set", "group", "category", "width", "height", "rgba32", "yuva420p"})
        if (!idx.count(n)) return items;
    while (std::getline(f, line)) {
        if (line.empty()) continue;
        std::vector<std::string> flds;
        std::stringstream ss(line);
        std::string c;
        while (std::getline(ss, c, '\t')) { if (!c.empty() && c.back() == '\r') c.pop_back(); flds.push_back(c); }
        while (flds.size() < cols.size()) flds.push_back("");
        if (flds.size() < cols.size()) continue;
        Item it;
        auto S = [&](const char* k) { return flds[idx[k]]; };
        it.id = S("id"); it.name = S("name"); it.set = S("set"); it.group = S("group"); it.category = S("category");
        it.source_kind = S("source_kind"); it.real_or_synth = S("real_or_synthetic");
        it.W = (uint32_t)std::strtoul(S("width").c_str(), nullptr, 10);
        it.H = (uint32_t)std::strtoul(S("height").c_str(), nullptr, 10);
        it.pixels = (uint64_t)it.W * it.H;
        it.alpha_min = std::atof(S("alpha_min").c_str()); it.alpha_max = std::atof(S("alpha_max").c_str());
        it.alpha_zero = std::atof(S("alpha_zero_pct").c_str()); it.alpha_full = std::atof(S("alpha_full_pct").c_str());
        it.alpha_partial = std::atof(S("alpha_partial_pct").c_str());
        it.rgba32 = S("rgba32"); it.yuva420p = S("yuva420p"); it.i420 = S("i420"); it.rgb24 = S("rgb24");
        if (!S("legacy_qoi_rgba_bytes").empty()) it.legacy_qoi_bytes = std::strtoll(S("legacy_qoi_rgba_bytes").c_str(), nullptr, 10);
        items.push_back(it);
    }
    return items;
}

static std::string json_escape(const std::string& s) {
    std::string o;
    for (size_t i = 0; i < s.size(); ++i) {
        const char c = s[i];
        if (c == '"' || c == '\\') o += '\\';
        if (c == '\n') { o += "\\n"; continue; }
        o += c;
    }
    return o;
}

static uint64_t qoy_encode_max_size(uint32_t width, uint32_t height, bool alpha) {
    const uint64_t iw = ((uint64_t)width + 1u) & ~1ULL;
    const uint64_t ih = ((uint64_t)height + 1u) & ~1ULL;
    const uint64_t blocks = (iw * ih + 3ULL) >> 2;
    return 14ULL + blocks * (alpha ? 12ULL : 7ULL) + 8ULL;
}

struct Row {
    Item it;
    // candidate
    uint64_t rgba_bytes = 0, yuva_bytes = 0;
    double rgba_bpp = 0, yuva_bpp = 0;
    std::string rgba_sha, yuva_sha;
    std::string rgba_roundtrip = "not_run", yuva_roundtrip = "not_run";
    std::string rgba_err, yuva_err;
    // candidate YUVA plane bits
    uint64_t yuva_y_bits = 0, yuva_u_bits = 0, yuva_v_bits = 0, yuva_a_bits = 0;
    uint64_t yuva_rowcopy_rows = 0, yuva_full_blocks = 0, yuva_tail_blocks = 0;
    // QOI
    uint64_t qoi_rgba_bytes = 0, qoi_rgb_bytes = 0;
    double qoi_rgba_bpp = 0, qoi_rgb_bpp = 0;
    std::string qoi_rgba_sha, qoi_rgb_sha;
    std::string qoi_roundtrip = "not_run", qoi_rgb_roundtrip = "not_run", qoi_err;
    bool qoi_legacy_match = false;
    // QOY
    uint64_t qoy4_bytes = 0, qoy3_bytes = 0;
    double qoy4_bpp = 0, qoy3_bpp = 0;
    std::string qoy4_sha, qoy3_sha;
    std::string qoy_roundtrip = "not_run", qoy3_roundtrip = "not_run", qoy_err;
};

static bool setup_qoi_arena(const Row& r, std::vector<uint8_t>& arena) {
    const uint64_t n = r.it.pixels;
    const uint64_t ref_bound = 22ULL + n * 5ULL;
    const uint64_t rgba_bytes = n * 4ULL;
    arena.assign((size_t)(std::max<uint64_t>(ref_bound, rgba_bytes) + 64ULL), 0u);
    qoipp_bench::qoi_ref_set_arena(arena.data());
    return true;
}

static bool do_qoi(const Item& it, const std::vector<uint8_t>& rgba, Row& r, std::vector<uint8_t>* out_rgba, std::vector<uint8_t>* out_rgb) {
    const size_t n = (size_t)it.W * it.H;
    std::vector<uint8_t> arena;
    setup_qoi_arena(r, arena);
    qoi_desc desc;
    std::memset(&desc, 0, sizeof desc);
    desc.width = it.W; desc.height = it.H; desc.channels = 4u; desc.colorspace = 0u;
    int qlen = 0;
    void* p = qoi_encode(rgba.data(), &desc, &qlen);
    if (!p || p != (void*)arena.data() || qlen <= 0) { r.qoi_err = "qoi_encode_failed"; return false; }
    r.qoi_rgba_bytes = (uint64_t)qlen;
    r.qoi_rgba_bpp = 8.0 * (double)qlen / (double)it.pixels;
    std::vector<uint8_t> qstream(arena.begin(), arena.begin() + qlen);
    r.qoi_rgba_sha = Sha256::of(qstream.data(), qstream.size());
    if (out_rgba) *out_rgba = qstream;
    // decode roundtrip: qoi_decode writes into the same arena
    qoi_desc dd; std::memset(&dd, 0, sizeof dd);
    void* dp = qoi_decode(qstream.data(), qlen, &dd, 0);
    if (!dp) { r.qoi_err = "qoi_decode_failed"; return false; }
    if (dp != (void*)arena.data()) { r.qoi_err = "qoi_decode_arena_mismatch"; return false; }
    const bool rt = (dd.width == it.W && dd.height == it.H && dd.channels == 4u && dd.colorspace == 0u &&
                     std::memcmp(arena.data(), rgba.data(), n * 4u) == 0);
    r.qoi_roundtrip = rt ? "exact" : "mismatch";
    if (!rt) { r.qoi_err = "qoi_roundtrip_mismatch"; return false; }
    // Matched alpha=0 control: QOI 3-channel on the same RGB samples (alpha dropped).
    std::vector<uint8_t> rgb3(n * 3u);
    for (size_t i = 0; i < n; ++i) { rgb3[3 * i] = rgba[4 * i]; rgb3[3 * i + 1] = rgba[4 * i + 1]; rgb3[3 * i + 2] = rgba[4 * i + 2]; }
    std::memset(&desc, 0, sizeof desc);
    desc.width = it.W; desc.height = it.H; desc.channels = 3u; desc.colorspace = 0u;
    int q3len = 0;
    qoipp_bench::qoi_ref_set_arena(arena.data());
    void* p3 = qoi_encode(rgb3.data(), &desc, &q3len);
    if (!p3 || p3 != (void*)arena.data() || q3len <= 0) { r.qoi_err = "qoi3_encode_failed"; return false; }
    r.qoi_rgb_bytes = (uint64_t)q3len;
    r.qoi_rgb_bpp = 8.0 * (double)q3len / (double)it.pixels;
    std::vector<uint8_t> s3(arena.begin(), arena.begin() + q3len);
    r.qoi_rgb_sha = Sha256::of(s3.data(), s3.size());
    if (out_rgb) *out_rgb = s3;
    qoi_desc d3; std::memset(&d3, 0, sizeof d3);
    void* dp3 = qoi_decode(s3.data(), q3len, &d3, 3);
    if (!dp3 || dp3 != (void*)arena.data()) { r.qoi_err = "qoi3_decode_failed"; return false; }
    const bool rt3 = (d3.width == it.W && d3.height == it.H && d3.channels == 3u &&
                      std::memcmp(arena.data(), rgb3.data(), n * 3u) == 0);
    r.qoi_rgb_roundtrip = rt3 ? "exact" : "mismatch";
    if (!rt3) { r.qoi_err = "qoi3_roundtrip_mismatch"; return false; }
    return true;
}

static bool do_qoy(const Item& it, const std::vector<uint8_t>& yuva, Row& r, std::vector<uint8_t>* out4, std::vector<uint8_t>* out3) {
    const uint32_t W = it.W, H = it.H;
    const uint32_t cw = (W + 1u) / 2u, ch = (H + 1u) / 2u;
    const size_t ys = (size_t)W * H, cs = (size_t)cw * ch;
    if (yuva.size() != ys + 2u * cs + ys) { r.qoy_err = "yuva_size_mismatch"; return false; }
    qb::planar_image planar{};
    planar.width = W; planar.height = H; planar.cw = cw; planar.ch = ch;
    planar.y.assign(yuva.begin(), yuva.begin() + (std::ptrdiff_t)ys);
    planar.u.assign(yuva.begin() + (std::ptrdiff_t)ys, yuva.begin() + (std::ptrdiff_t)(ys + cs));
    planar.v.assign(yuva.begin() + (std::ptrdiff_t)(ys + cs), yuva.begin() + (std::ptrdiff_t)(ys + 2u * cs));
    planar.a.assign(yuva.begin() + (std::ptrdiff_t)(ys + 2u * cs), yuva.end());
    planar.alpha_varying = true;
    std::vector<uint8_t> blocks4 = qb::make_reference_blocks(planar, true);
    if (blocks4.size() != cs * 10u) { r.qoy_err = "qoy4_blocks_size"; return false; }
    std::vector<uint8_t> arena((size_t)(std::max<uint64_t>(qoy_encode_max_size(W, H, true), blocks4.size()) + 64ULL), 0u);
    qoy_ref_set_arena(arena.data());
    const int qlen = qoy_ref_encode_blocks(blocks4.data(), W, H, 4u, 0u);
    if (qlen <= 0 || (size_t)qlen > arena.size()) { r.qoy_err = "qoy4_encode_failed"; return false; }
    r.qoy4_bytes = (uint64_t)qlen;
    r.qoy4_bpp = 8.0 * (double)qlen / (double)it.pixels;
    std::vector<uint8_t> qstream(arena.begin(), arena.begin() + qlen);
    r.qoy4_sha = Sha256::of(qstream.data(), qstream.size());
    if (out4) *out4 = qstream;
    if (qoy_ref_decode_blocks(qstream.data(), qlen, 4u) != 0) { r.qoy_err = "qoy4_decode_failed"; return false; }
    const bool rt = (std::memcmp(arena.data(), blocks4.data(), blocks4.size()) == 0);
    r.qoy_roundtrip = rt ? "exact" : "mismatch";
    if (!rt) { r.qoy_err = "qoy4_roundtrip_mismatch"; return false; }
    // Matched alpha=0 control: QOY3 on same YUV (flattened YUV, no A).
    std::vector<uint8_t> blocks3 = qb::make_reference_blocks(planar, false);
    std::fill(arena.begin(), arena.end(), 0u);
    qoy_ref_set_arena(arena.data());
    const int q3len = qoy_ref_encode_blocks(blocks3.data(), W, H, 3u, 0u);
    if (q3len > 0 && (size_t)q3len <= arena.size()) {
        r.qoy3_bytes = (uint64_t)q3len;
        r.qoy3_bpp = 8.0 * (double)q3len / (double)it.pixels;
        std::vector<uint8_t> s3(arena.begin(), arena.begin() + q3len);
        r.qoy3_sha = Sha256::of(s3.data(), s3.size());
        if (out3) *out3 = s3;
        r.qoy3_roundtrip = "encoded";
    } else {
        r.qoy3_bytes = 0;
        r.qoy3_roundtrip = "unavailable";
    }
    return true;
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
        for (const char* sub : {"", "/legacy15", "/round8_alpha", "/round9_holdout", "/upstream"}) {
            std::string p = dump_dir + sub;
            ::mkdir(p.c_str(), 0755);
        }
    }
    std::vector<Row> rows;
    int failures = 0;
    for (size_t ii = 0; ii < items.size(); ++ii) {
        const Item& it = items[ii];
        Row r; r.it = it;
        std::vector<uint8_t> rgba, yuva, i420;
        if (!read_file(root + "/" + it.rgba32, rgba) || !read_file(root + "/" + it.yuva420p, yuva)) {
            std::fprintf(stderr, "read failed %s\n", it.id.c_str()); failures++; rows.push_back(r); continue;
        }
        const uint64_t exp_rgba = (uint64_t)it.W * it.H * 4u;
        const uint32_t cw = (it.W + 1u) / 2u, ch = (it.H + 1u) / 2u;
        const uint64_t exp_yuva = (uint64_t)it.W * it.H + 2u * cw * ch + (uint64_t)it.W * it.H;
        if (rgba.size() != exp_rgba || yuva.size() != exp_yuva) {
            std::fprintf(stderr, "size mismatch %s\n", it.id.c_str()); failures++; rows.push_back(r); continue;
        }
        // ---- candidate RGBA32 ----
        {
            std::vector<uint8_t> st, dec;
            qna9::RgbaStats stats;
            qna9::Status e = qna9::encode_rgba9_buffer(rgba.data(), rgba.size(), it.W, it.H, st, &stats);
            if (e == qna9::OK) {
                r.rgba_bytes = st.size();
                r.rgba_bpp = 8.0 * (double)st.size() / (double)it.pixels;
                r.rgba_sha = Sha256::of(st.data(), st.size());
                uint32_t dw = 0, dh = 0;
                e = qna9::decode_rgba9_alloc(st.data(), st.size(), dec, &dw, &dh);
                r.rgba_roundtrip = (e == qna9::OK && dw == it.W && dh == it.H && dec == rgba) ? "exact" : "mismatch";
                if (!dump_dir.empty()) {
                    char nm[256]; std::snprintf(nm, sizeof nm, "/%s/%s.qna9-rgba", it.set.c_str(), it.id.c_str());
                    write_file(dump_dir + nm, st);
                }
            } else {
                r.rgba_err = qna9::status_name(e);
            }
            if (r.rgba_roundtrip != "exact") { r.rgba_err += " roundtrip=" + r.rgba_roundtrip; failures++; }
        }
        // ---- candidate YUVA420P ----
        {
            std::vector<uint8_t> st, dec;
            qna9::YuvaStats stats;
            qna9::Status e = qna9::encode_yuva9_buffer(yuva.data(), yuva.size(), it.W, it.H, st, &stats);
            if (e == qna9::OK) {
                r.yuva_bytes = st.size();
                r.yuva_bpp = 8.0 * (double)st.size() / (double)it.pixels;
                r.yuva_sha = Sha256::of(st.data(), st.size());
                r.yuva_y_bits = stats.plane[0].payloadBits;
                r.yuva_u_bits = stats.plane[1].payloadBits;
                r.yuva_v_bits = stats.plane[2].payloadBits;
                r.yuva_a_bits = stats.plane[3].payloadBits;
                r.yuva_rowcopy_rows = stats.plane[0].rowCopiedRows + stats.plane[1].rowCopiedRows + stats.plane[2].rowCopiedRows + stats.plane[3].rowCopiedRows;
                r.yuva_full_blocks = stats.plane[0].fullBlocks + stats.plane[1].fullBlocks + stats.plane[2].fullBlocks + stats.plane[3].fullBlocks;
                r.yuva_tail_blocks = stats.plane[0].tailBlocks + stats.plane[1].tailBlocks + stats.plane[2].tailBlocks + stats.plane[3].tailBlocks;
                uint32_t dw = 0, dh = 0;
                e = qna9::decode_yuva9_alloc(st.data(), st.size(), dec, &dw, &dh);
                r.yuva_roundtrip = (e == qna9::OK && dw == it.W && dh == it.H && dec == yuva) ? "exact" : "mismatch";
                if (!dump_dir.empty()) {
                    char nm[256]; std::snprintf(nm, sizeof nm, "/%s/%s.qna9-yuva", it.set.c_str(), it.id.c_str());
                    write_file(dump_dir + nm, st);
                }
            } else {
                r.yuva_err = qna9::status_name(e);
            }
            if (r.yuva_roundtrip != "exact") { r.yuva_err += " roundtrip=" + r.yuva_roundtrip; failures++; }
        }
        // ---- QOI RGBA + QOI RGB-only matched control ----
        {
            std::vector<uint8_t> qstream, q3;
            if (!do_qoi(it, rgba, r, &qstream, &q3)) { failures++; }
            else {
                if (it.legacy_qoi_bytes >= 0) r.qoi_legacy_match = ((long long)r.qoi_rgba_bytes == it.legacy_qoi_bytes);
                if (it.legacy_qoi_bytes >= 0 && !r.qoi_legacy_match) { std::fprintf(stderr, "QOI legacy mismatch %s\n", it.id.c_str()); failures++; }
                if (!dump_dir.empty()) {
                    write_file(dump_dir + "/upstream/" + it.id + ".qoi-rgba", qstream);
                    write_file(dump_dir + "/upstream/" + it.id + ".qoi-rgb", q3);
                }
            }
        }
        // ---- QOY4 + QOY3 matched control ----
        {
            std::vector<uint8_t> q4, q3;
            if (!do_qoy(it, yuva, r, &q4, &q3)) { failures++; }
            else if (!dump_dir.empty()) {
                write_file(dump_dir + "/upstream/" + it.id + ".qoy4", q4);
                if (!q3.empty()) write_file(dump_dir + "/upstream/" + it.id + ".qoy3", q3);
            }
        }
        rows.push_back(r);
        if ((ii + 1) % 5 == 0 || ii + 1 == items.size()) {
            std::printf("[compare] %zu/%zu %s rgba=%llu/%llu qoi=%llu %s | yuva=%llu qoy4=%llu %s\n",
                        ii + 1, items.size(), it.id.c_str(), (unsigned long long)r.rgba_bytes, (unsigned long long)r.qoi_rgba_bytes,
                        (unsigned long long)r.qoi_rgba_bytes,
                        (r.rgba_bytes <= r.qoi_rgba_bytes ? "WIN" : "LOSE"),
                        (unsigned long long)r.yuva_bytes, (unsigned long long)r.qoy4_bytes,
                        (r.yuva_bytes <= r.qoy4_bytes ? "WIN" : "LOSE"));
            std::fflush(stdout);
        }
    }
    // ---- CSV ----
    const std::string csv_path = res_dir + "/comparison.csv";
    FILE* cf = std::fopen(csv_path.c_str(), "wb");
    if (!cf) { std::fprintf(stderr, "cannot write %s\n", csv_path.c_str()); return 2; }
    std::fprintf(cf, "id,set,group,category,source_kind,real_or_synthetic,width,height,pixels,alpha_min,alpha_max,alpha_zero_pct,alpha_full_pct,alpha_partial_pct,");
    std::fprintf(cf, "rgba32_bytes,rgba32_bpp,rgba32_sha256,rgba32_roundtrip,qoi_rgba_bytes,qoi_rgba_bpp,qoi_rgba_sha256,qoi_roundtrip,qoi_rgb_bytes,qoi_rgb_bpp,qoi_rgb_sha256,qoi_rgb_roundtrip,qoi_alpha_delta_bytes,qoi_legacy_match,rgba_vs_qoi_verdict,rgba_minus_qoi_bytes,rgba_vs_qoi_ratio,");
    std::fprintf(cf, "yuva_bytes,yuva_bpp,yuva_sha256,yuva_roundtrip,qoy4_bytes,qoy4_bpp,qoy4_sha256,qoy_roundtrip,qoy3_bytes,qoy3_bpp,qoy3_sha256,qoy3_status,qoy_alpha_delta_bytes,yuva_vs_qoy_verdict,yuva_minus_qoy4_bytes,yuva_vs_qoy4_ratio,");
    std::fprintf(cf, "cand_yuva_a_bits,cand_yuva_a_bpp,cand_yuva_yuv_bpp,errors\n");
    for (const Row& r : rows) {
        const Item& it = r.it;
        auto verdict = [](uint64_t cand, uint64_t up) -> const char* {
            if (up == 0) return "no_baseline";
            return cand < up ? "cand_smaller" : (cand == up ? "equal" : "cand_larger");
        };
        const long long qoi_delta = (long long)r.qoi_rgba_bytes - (long long)r.qoi_rgb_bytes;
        const long long qoy_delta = (long long)r.qoy4_bytes - (long long)r.qoy3_bytes;
        const double rgba_ratio = r.qoi_rgba_bytes ? (double)r.rgba_bytes / (double)r.qoi_rgba_bytes : 0.0;
        const double yuva_ratio = r.qoy4_bytes ? (double)r.yuva_bytes / (double)r.qoy4_bytes : 0.0;
        const long long rgba_diff = (long long)r.rgba_bytes - (long long)r.qoi_rgba_bytes;
        const long long yuva_diff = (long long)r.yuva_bytes - (long long)r.qoy4_bytes;
        std::fprintf(cf, "%s,%s,%s,%s,%s,%s,%u,%u,%llu,%.0f,%.0f,%.4f,%.4f,%.4f,",
                     it.id.c_str(), it.set.c_str(), it.group.c_str(), it.category.c_str(), it.source_kind.c_str(),
                     it.real_or_synth.c_str(), it.W, it.H, (unsigned long long)it.pixels,
                     it.alpha_min, it.alpha_max, it.alpha_zero, it.alpha_full, it.alpha_partial);
        std::fprintf(cf, "%llu,%.6f,%s,%s,%llu,%.6f,%s,%s,%llu,%.6f,%s,%s,%lld,%d,%s,%lld,%.6f,",
                     (unsigned long long)r.rgba_bytes, r.rgba_bpp, r.rgba_sha.c_str(), r.rgba_roundtrip.c_str(),
                     (unsigned long long)r.qoi_rgba_bytes, r.qoi_rgba_bpp, r.qoi_rgba_sha.c_str(), r.qoi_roundtrip.c_str(),
                     (unsigned long long)r.qoi_rgb_bytes, r.qoi_rgb_bpp, r.qoi_rgb_sha.c_str(), r.qoi_rgb_roundtrip.c_str(),
                     qoi_delta, r.qoi_legacy_match ? 1 : 0, verdict(r.rgba_bytes, r.qoi_rgba_bytes), rgba_diff, rgba_ratio);
        std::fprintf(cf, "%llu,%.6f,%s,%s,%llu,%.6f,%s,%s,%llu,%.6f,%s,%s,%lld,%s,%lld,%.6f,",
                     (unsigned long long)r.yuva_bytes, r.yuva_bpp, r.yuva_sha.c_str(), r.yuva_roundtrip.c_str(),
                     (unsigned long long)r.qoy4_bytes, r.qoy4_bpp, r.qoy4_sha.c_str(), r.qoy_roundtrip.c_str(),
                     (unsigned long long)r.qoy3_bytes, r.qoy3_bpp, r.qoy3_sha.c_str(), r.qoy3_roundtrip.c_str(),
                     qoy_delta, verdict(r.yuva_bytes, r.qoy4_bytes), yuva_diff, yuva_ratio);
        const double a_bpp = (double)r.yuva_a_bits / (double)it.pixels;
        const double yuv_bpp = ((double)r.yuva_y_bits + (double)r.yuva_u_bits + (double)r.yuva_v_bits) / (double)it.pixels;
        std::fprintf(cf, "%llu,%.6f,%.6f,%s\n",
                     (unsigned long long)r.yuva_a_bits, a_bpp, yuv_bpp,
                     json_escape(r.rgba_err + r.yuva_err + r.qoi_err + r.qoy_err).c_str());
    }
    std::fclose(cf);
    std::printf("[compare] wrote %s rows=%zu failures=%d\n", csv_path.c_str(), rows.size(), failures);
    return failures == 0 ? 0 : 1;
}
