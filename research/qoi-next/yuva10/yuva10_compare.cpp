// yuva10 (task-50): actual full-stream comparison for QNA9 v2 YUVA420P.
// For each of the 45 alpha9 items:
//   * encode real QNA9 v2 stream (20 B header + payload + 12 B tail), decode and
//     compare byte-exact; record per-plane bit costs + full stats.
//   * regenerate QOY4 / QOY3 full streams from the untouched upstream reference
//     (benchmark/qoy_ref.c + benchmark/qoypp_bench_image.cpp), dump their bytes
//     and verify QOY4 block roundtrip.
//   * optionally check actual bytes against independent review-rate9/alpha.csv
//     oracle columns (yuva_flags7 estimate, yuva_old actual v1, qoy4, qoy3).
// Writes only the requested --results and --dump directories.
#include "yuva10_buffers.hpp"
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
    std::string id, set, group, category, source_kind, real_or_synth;
    uint32_t W = 0, H = 0;
    uint64_t pixels = 0;
    std::string yuva420p;
};
static std::vector<std::string> split_tsv(const std::string& line) {
    std::vector<std::string> flds;
    std::stringstream ss(line);
    std::string c;
    while (std::getline(ss, c, '\t')) { if (!c.empty() && c.back() == '\r') c.pop_back(); flds.push_back(c); }
    return flds;
}
static std::vector<Item> read_items(const std::string& path) {
    std::vector<Item> items;
    std::ifstream f(path.c_str());
    std::string line;
    if (!std::getline(f, line)) return items;
    const std::vector<std::string> cols = split_tsv(line);
    std::map<std::string, size_t> idx;
    for (size_t i = 0; i < cols.size(); ++i) idx[cols[i]] = i;
    for (const char* n : {"id", "set", "group", "category", "width", "height", "yuva420p"})
        if (!idx.count(n)) return items;
    while (std::getline(f, line)) {
        if (line.empty()) continue;
        std::vector<std::string> flds = split_tsv(line);
        while (flds.size() < cols.size()) flds.push_back("");
        if (flds.size() < cols.size()) continue;
        Item it;
        auto S = [&](const char* k) { return flds[idx[k]]; };
        it.id = S("id"); it.set = S("set"); it.group = S("group"); it.category = S("category");
        it.source_kind = S("source_kind"); it.real_or_synth = S("real_or_synthetic");
        it.W = (uint32_t)std::strtoul(S("width").c_str(), nullptr, 10);
        it.H = (uint32_t)std::strtoul(S("height").c_str(), nullptr, 10);
        it.pixels = (uint64_t)it.W * it.H;
        it.yuva420p = S("yuva420p");
        items.push_back(it);
    }
    return items;
}

struct Oracle {
    long long qoy4 = -1, qoy3 = -1, yuva_old = -1, yuva_flags7 = -1;
};
static std::vector<std::string> split_csv(const std::string& line) {
    std::vector<std::string> flds;
    std::string cur;
    for (char c : line) { if (c == ',') { flds.push_back(cur); cur.clear(); } else if (c != '\r') cur += c; }
    flds.push_back(cur);
    return flds;
}
static std::map<std::string, Oracle> read_oracle(const std::string& path) {
    std::map<std::string, Oracle> out;
    std::ifstream f(path.c_str());
    std::string line;
    if (!std::getline(f, line)) return out;
    const std::vector<std::string> cols = split_csv(line);
    std::map<std::string, size_t> idx;
    for (size_t i = 0; i < cols.size(); ++i) idx[cols[i]] = i;
    for (const char* n : {"item", "qoy4", "qoy3", "yuva_old", "yuva_flags7"})
        if (!idx.count(n)) return out;
    while (std::getline(f, line)) {
        if (line.empty()) continue;
        const std::vector<std::string> f = split_csv(line);
        if (f.size() < cols.size()) continue;
        Oracle o;
        o.qoy4 = std::strtoll(f[idx["qoy4"]].c_str(), nullptr, 10);
        o.qoy3 = std::strtoll(f[idx["qoy3"]].c_str(), nullptr, 10);
        o.yuva_old = std::strtoll(f[idx["yuva_old"]].c_str(), nullptr, 10);
        o.yuva_flags7 = std::strtoll(f[idx["yuva_flags7"]].c_str(), nullptr, 10);
        out[f[idx["item"]]] = o;
    }
    return out;
}

static uint64_t qoy_encode_max_size(uint32_t width, uint32_t height, bool alpha) {
    const uint64_t iw = ((uint64_t)width + 1u) & ~1ULL;
    const uint64_t ih = ((uint64_t)height + 1u) & ~1ULL;
    const uint64_t blocks = (iw * ih + 3ULL) >> 2;
    return 14ULL + blocks * (alpha ? 12ULL : 7ULL) + 8ULL;
}

static bool stats_equal(const qna9v2::PlaneStats& a, const qna9v2::PlaneStats& b) {
    if (a.payloadBits != b.payloadBits || a.rowFlags != b.rowFlags || a.rowCopiedRows != b.rowCopiedRows ||
        a.fullBlocks != b.fullBlocks || a.tailBlocks != b.tailBlocks || a.tailSamples != b.tailSamples ||
        a.tailUpBlocks != b.tailUpBlocks || a.leftBlocks != b.leftBlocks || a.upBlocks != b.upBlocks ||
        a.zeroRunBlocks != b.zeroRunBlocks || a.leftTag14 != b.leftTag14 || a.upTag14 != b.upTag14 ||
        a.tailTag14 != b.tailTag14 || a.runShortTags != b.runShortTags || a.runLongTokens != b.runLongTokens ||
        a.runTokens256 != b.runTokens256 || a.runSegments != b.runSegments || a.maxRunBlocks != b.maxRunBlocks)
        return false;
    for (int i = 0; i < 8; ++i)
        if (a.leftFixed[i] != b.leftFixed[i] || a.upFixed[i] != b.upFixed[i] || a.tailFixed[i] != b.tailFixed[i]) return false;
    for (int i = 0; i < 6; ++i)
        if (a.leftRice[i] != b.leftRice[i] || a.upRice[i] != b.upRice[i] || a.tailRice[i] != b.tailRice[i]) return false;
    return true;
}
static bool yuva_stats_equal(const qna9v2::YuvaStats& a, const qna9v2::YuvaStats& b) {
    if (a.payloadBits != b.payloadBits || a.payloadBytes != b.payloadBytes || a.padBits != b.padBits ||
        a.totalBytes != b.totalBytes) return false;
    for (int c = 0; c < 4; ++c) if (!stats_equal(a.plane[c], b.plane[c])) return false;
    return true;
}
static std::string json_escape(const std::string& s) {
    std::string o;
    for (char c : s) { if (c == '"' || c == '\\') o += '\\'; if (c == '\n') { o += "\\n"; continue; } o += c; }
    return o;
}

int main(int argc, char** argv) {
    std::string root = ".", items_path, res_dir, dump_dir, oracle_path;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&]() -> std::string { if (i + 1 >= argc) { std::fprintf(stderr, "missing value for %s\n", a.c_str()); std::exit(2); } return argv[++i]; };
        if (a == "--root") root = next();
        else if (a == "--items") items_path = next();
        else if (a == "--results") res_dir = next();
        else if (a == "--dump") dump_dir = next();
        else if (a == "--oracle") oracle_path = next();
        else { std::fprintf(stderr, "unknown arg %s\n", a.c_str()); return 2; }
    }
    if (items_path.empty() || res_dir.empty()) { std::fprintf(stderr, "--items and --results required\n"); return 2; }
    std::vector<Item> items = read_items(items_path);
    if (items.empty()) { std::fprintf(stderr, "no items\n"); return 2; }
    std::map<std::string, Oracle> oracle;
    if (!oracle_path.empty()) oracle = read_oracle(oracle_path);
    if (!dump_dir.empty()) {
        for (const char* sub : {"", "/legacy15", "/round8_alpha", "/round9_holdout", "/upstream"}) {
            const std::string p = dump_dir + sub;
            ::mkdir(p.c_str(), 0755);
        }
    }
    std::string csv_path = res_dir + "/comparison.csv";
    FILE* cf = std::fopen(csv_path.c_str(), "wb");
    if (!cf) { std::fprintf(stderr, "cannot write %s\n", csv_path.c_str()); return 2; }
    std::fprintf(cf, "id,set,group,category,real_or_synthetic,width,height,pixels,"
                     "qoy4_bytes,qoy3_bytes,qoy_alpha_delta_bytes,qoy4_sha256,qoy3_sha256,qoy4_roundtrip,qoy3_status,"
                     "v2_bytes,v2_bpp,v2_sha256,v2_roundtrip,raw_sha256,"
                     "v2_payload_bits,v2_payload_bytes,v2_y_bits,v2_u_bits,v2_v_bits,v2_a_bits,"
                     "v2_yuv_bits,v2_y_share,v2_u_share,v2_v_share,v2_a_share,"
                     "v2_row_flags,v2_row_copied_rows,v2_full_blocks,v2_tail_blocks,v2_tail_samples,"
                     "v2_left_blocks,v2_up_blocks,v2_zero_run_blocks,v2_tag14_blocks,"
                     "v2_run_short_tags,v2_run_long_tokens,v2_run_tokens256,v2_run_segments,v2_max_run_blocks,"
                     "v2_stats_match,oracle_flags7_bytes,oracle_yuva_old_bytes,oracle_qoy4_bytes,oracle_qoy3_bytes,oracle_match,errors\n");
    std::string ps_path = res_dir + "/plane_stats.csv";
    FILE* pf = std::fopen(ps_path.c_str(), "wb");
    if (!pf) { std::fprintf(stderr, "cannot write %s\n", ps_path.c_str()); return 2; }
    std::fprintf(pf, "id,plane,pw,ph,payload_bits,payload_bytes_equiv,row_flags,row_copied_rows,full_blocks,tail_blocks,tail_samples,"
                     "tail_up_blocks,left_blocks,up_blocks,zero_run_blocks,"
                     "left_fixed0,left_fixed1,left_fixed2,left_fixed3,left_fixed4,left_fixed5,left_fixed6,left_fixed7,"
                     "left_rice0,left_rice1,left_rice2,left_rice3,left_rice4,left_rice5,left_tag14,"
                     "up_fixed0,up_fixed1,up_fixed2,up_fixed3,up_fixed4,up_fixed5,up_fixed6,up_fixed7,"
                     "up_rice0,up_rice1,up_rice2,up_rice3,up_rice4,up_rice5,up_tag14,"
                     "tail_fixed0,tail_fixed1,tail_fixed2,tail_fixed3,tail_fixed4,tail_fixed5,tail_fixed6,tail_fixed7,"
                     "tail_rice0,tail_rice1,tail_rice2,tail_rice3,tail_rice4,tail_rice5,tail_tag14,"
                     "run_short_tags,run_long_tokens,run_tokens256,run_segments,max_run_blocks\n");
    std::string mf_path = res_dir + "/manifest.csv";
    FILE* mf = std::fopen(mf_path.c_str(), "wb");
    if (!mf) { std::fprintf(stderr, "cannot write %s\n", mf_path.c_str()); return 2; }
    std::fprintf(mf, "id,set,width,height,stream_relpath,stream_bytes,stream_sha256,raw_relpath,raw_bytes,raw_sha256\n");

    int failures = 0;
    uint64_t total_v2 = 0, total_qoy4 = 0, total_v1 = 0, total_qoy3 = 0;
    int wins = 0, ties = 0, losses = 0, le_v1 = 0, oracle_matches = 0;
    for (size_t ii = 0; ii < items.size(); ++ii) {
        const Item& it = items[ii];
        std::string errs;
        std::vector<uint8_t> yuva;
        if (!read_file(root + "/" + it.yuva420p, yuva)) { std::fprintf(stderr, "read failed %s\n", it.id.c_str()); failures++; continue; }
        const uint32_t W = it.W, H = it.H;
        const uint32_t cw = (W + 1u) / 2u, ch = (H + 1u) / 2u;
        const size_t ys = (size_t)W * H, cs = (size_t)cw * ch;
        const uint64_t exp_yuva = (uint64_t)ys + 2u * cs + ys;
        if (yuva.size() != (size_t)exp_yuva) { std::fprintf(stderr, "size mismatch %s\n", it.id.c_str()); failures++; continue; }
        const std::string raw_sha = Sha256::of(yuva.data(), yuva.size());
        // ---- QNA9 v2 actual stream ----
        std::vector<uint8_t> st, dec;
        qna9v2::YuvaStats es, ds;
        qna9v2::Status e = qna9v2::encode_yuva10_buffer(yuva.data(), yuva.size(), W, H, st, &es);
        bool rt = false, stats_match = false;
        if (e == qna9v2::OK) {
            uint32_t dw = 0, dh = 0;
            e = qna9v2::decode_yuva10_alloc(st.data(), st.size(), dec, &dw, &dh, &ds);
            rt = (e == qna9v2::OK && dw == W && dh == H && dec == yuva);
            stats_match = (e == qna9v2::OK && yuva_stats_equal(es, ds));
            if (!rt) { errs += " roundtrip=" + std::string(e == qna9v2::OK ? "mismatch" : qna9v2::status_name(e)); failures++; }
            if (!stats_match) { errs += " stats_mismatch"; failures++; }
            if (!dump_dir.empty()) {
                const std::string p = dump_dir + "/" + it.set + "/" + it.id + ".qna9v2-yuva";
                if (!write_file(p, st)) { errs += " dump_failed"; failures++; }
            }
        } else { errs += " encode=" + std::string(qna9v2::status_name(e)); failures++; }
        // ---- upstream QOY4 / QOY3 actual streams (untouched reference) ----
        qb::planar_image planar{};
        planar.width = W; planar.height = H; planar.cw = cw; planar.ch = ch;
        planar.y.assign(yuva.begin(), yuva.begin() + (std::ptrdiff_t)ys);
        planar.u.assign(yuva.begin() + (std::ptrdiff_t)ys, yuva.begin() + (std::ptrdiff_t)(ys + cs));
        planar.v.assign(yuva.begin() + (std::ptrdiff_t)(ys + cs), yuva.begin() + (std::ptrdiff_t)(ys + 2u * cs));
        planar.a.assign(yuva.begin() + (std::ptrdiff_t)(ys + 2u * cs), yuva.end());
        planar.alpha_varying = true;
        uint64_t qoy4 = 0, qoy3 = 0;
        std::string q4sha, q3sha, qoy_rt = "not_run", qoy3_status = "not_run";
        std::vector<uint8_t> blocks4 = qb::make_reference_blocks(planar, true);
        if (blocks4.size() != cs * 10u) { errs += " qoy4_blocks_size"; failures++; }
        else {
            std::vector<uint8_t> arena((size_t)(std::max<uint64_t>(qoy_encode_max_size(W, H, true), blocks4.size()) + 64ULL), 0u);
            qoy_ref_set_arena(arena.data());
            const int qlen = qoy_ref_encode_blocks(blocks4.data(), W, H, 4u, 0u);
            if (qlen <= 0 || (size_t)qlen > arena.size()) { errs += " qoy4_encode_failed"; failures++; }
            else {
                qoy4 = (uint64_t)qlen;
                std::vector<uint8_t> qstream(arena.begin(), arena.begin() + qlen);
                q4sha = Sha256::of(qstream.data(), qstream.size());
                if (!dump_dir.empty()) write_file(dump_dir + "/upstream/" + it.id + ".qoy4", qstream);
                if (qoy_ref_decode_blocks(qstream.data(), qlen, 4u) != 0) { errs += " qoy4_decode_failed"; failures++; }
                else if (std::memcmp(arena.data(), blocks4.data(), blocks4.size()) != 0) { errs += " qoy4_roundtrip_mismatch"; failures++; }
                else qoy_rt = "exact";
            }
        }
        std::vector<uint8_t> blocks3 = qb::make_reference_blocks(planar, false);
        {
            std::vector<uint8_t> arena((size_t)(std::max<uint64_t>(qoy_encode_max_size(W, H, false), blocks3.size()) + 64ULL), 0u);
            qoy_ref_set_arena(arena.data());
            const int q3len = qoy_ref_encode_blocks(blocks3.data(), W, H, 3u, 0u);
            if (q3len > 0 && (size_t)q3len <= arena.size()) {
                qoy3 = (uint64_t)q3len;
                std::vector<uint8_t> s3(arena.begin(), arena.begin() + q3len);
                q3sha = Sha256::of(s3.data(), s3.size());
                if (!dump_dir.empty()) write_file(dump_dir + "/upstream/" + it.id + ".qoy3", s3);
                qoy3_status = "encoded";
            } else { qoy3_status = "unavailable"; failures++; }
        }
        // ---- oracle ----
        bool oracle_match = true;
        long long oq4 = -1, oq3 = -1, ov1 = -1, oest = -1;
        if (!oracle_path.empty()) {
            auto oi = oracle.find(it.id);
            if (oi == oracle.end()) { oracle_match = false; errs += " oracle_missing"; }
            else {
                oq4 = oi->second.qoy4; oq3 = oi->second.qoy3; ov1 = oi->second.yuva_old; oest = oi->second.yuva_flags7;
                oracle_match = (qoy4 == (uint64_t)oq4 && qoy3 == (uint64_t)oq3 && st.size() == (size_t)oest);
                if (!oracle_match) { errs += " oracle_mismatch"; failures++; }
            }
        }
        if (oracle_match && !oracle_path.empty()) oracle_matches++;
        if (st.size() <= qoy4) { if (st.size() < qoy4) ++wins; else ++ties; } else ++losses;
        if (oq4 >= 0 && qoy4 == (uint64_t)oq4) total_qoy4 += qoy4;
        if (oq3 >= 0) total_qoy3 += qoy3;
        if (ov1 >= 0 && st.size() <= (size_t)ov1) ++le_v1;
        total_v2 += st.size();
        total_v1 += (ov1 >= 0 ? (uint64_t)ov1 : 0);
        const uint64_t yb = es.plane[0].payloadBits, ub = es.plane[1].payloadBits, vb = es.plane[2].payloadBits, ab = es.plane[3].payloadBits;
        const uint64_t yuvb = yb + ub + vb;
        auto share = [&](uint64_t part) { return es.payloadBits ? (double)part / (double)es.payloadBits : 0.0; };
        const long long qoy_delta = (long long)qoy4 - (long long)qoy3;
        std::fprintf(cf, "%s,%s,%s,%s,%s,%u,%u,%llu,%llu,%llu,%lld,%s,%s,%s,%s,%zu,%.6f,%s,%s,%s,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%.6f,%.6f,%.6f,%.6f,"
                         "%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%d,%lld,%lld,%lld,%lld,%d,%s\n",
                     it.id.c_str(), it.set.c_str(), it.group.c_str(), it.category.c_str(), it.real_or_synth.c_str(),
                     W, H, (unsigned long long)it.pixels,
                     (unsigned long long)qoy4, (unsigned long long)qoy3, qoy_delta, q4sha.c_str(), q3sha.c_str(), qoy_rt.c_str(), qoy3_status.c_str(),
                     st.size(), 8.0 * (double)st.size() / (double)it.pixels, Sha256::of(st.data(), st.size()).c_str(),
                     rt ? "exact" : "mismatch", raw_sha.c_str(),
                     (unsigned long long)es.payloadBits, (unsigned long long)es.payloadBytes,
                     (unsigned long long)yb, (unsigned long long)ub, (unsigned long long)vb, (unsigned long long)ab,
                     (unsigned long long)yuvb, share(yb), share(ub), share(vb), share(ab),
                     (unsigned long long)(es.plane[0].rowFlags + es.plane[1].rowFlags + es.plane[2].rowFlags + es.plane[3].rowFlags),
                     (unsigned long long)(es.plane[0].rowCopiedRows + es.plane[1].rowCopiedRows + es.plane[2].rowCopiedRows + es.plane[3].rowCopiedRows),
                     (unsigned long long)(es.plane[0].fullBlocks + es.plane[1].fullBlocks + es.plane[2].fullBlocks + es.plane[3].fullBlocks),
                     (unsigned long long)(es.plane[0].tailBlocks + es.plane[1].tailBlocks + es.plane[2].tailBlocks + es.plane[3].tailBlocks),
                     (unsigned long long)(es.plane[0].tailSamples + es.plane[1].tailSamples + es.plane[2].tailSamples + es.plane[3].tailSamples),
                     (unsigned long long)(es.plane[0].leftBlocks + es.plane[1].leftBlocks + es.plane[2].leftBlocks + es.plane[3].leftBlocks),
                     (unsigned long long)(es.plane[0].upBlocks + es.plane[1].upBlocks + es.plane[2].upBlocks + es.plane[3].upBlocks),
                     (unsigned long long)(es.plane[0].zeroRunBlocks + es.plane[1].zeroRunBlocks + es.plane[2].zeroRunBlocks + es.plane[3].zeroRunBlocks),
                     (unsigned long long)(es.plane[0].leftTag14 + es.plane[0].upTag14 + es.plane[0].tailTag14 + es.plane[1].leftTag14 + es.plane[1].upTag14 + es.plane[1].tailTag14 + es.plane[2].leftTag14 + es.plane[2].upTag14 + es.plane[2].tailTag14 + es.plane[3].leftTag14 + es.plane[3].upTag14 + es.plane[3].tailTag14),
                     (unsigned long long)(es.plane[0].runShortTags + es.plane[1].runShortTags + es.plane[2].runShortTags + es.plane[3].runShortTags),
                     (unsigned long long)(es.plane[0].runLongTokens + es.plane[1].runLongTokens + es.plane[2].runLongTokens + es.plane[3].runLongTokens),
                     (unsigned long long)(es.plane[0].runTokens256 + es.plane[1].runTokens256 + es.plane[2].runTokens256 + es.plane[3].runTokens256),
                     (unsigned long long)(es.plane[0].runSegments + es.plane[1].runSegments + es.plane[2].runSegments + es.plane[3].runSegments),
                     (unsigned long long)std::max(std::max(es.plane[0].maxRunBlocks, es.plane[1].maxRunBlocks), std::max(es.plane[2].maxRunBlocks, es.plane[3].maxRunBlocks)),
                     stats_match ? 1 : 0, oest, ov1, oq4, oq3, oracle_match ? 1 : 0, json_escape(errs).c_str());
        // ---- per-plane stats ----
        static const char* pname[4] = {"Y", "U", "V", "A"};
        const uint32_t pws[4] = {W, cw, cw, W};
        const uint32_t phs[4] = {H, ch, ch, H};
        for (int c = 0; c < 4; ++c) {
            const qna9v2::PlaneStats& p = es.plane[c];
            std::fprintf(pf, "%s,%s,%u,%u,%llu,%.3f,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu",
                         it.id.c_str(), pname[c], pws[c], phs[c], (unsigned long long)p.payloadBits,
                         (double)p.payloadBits / 8.0, (unsigned long long)p.rowFlags, (unsigned long long)p.rowCopiedRows,
                         (unsigned long long)p.fullBlocks, (unsigned long long)p.tailBlocks, (unsigned long long)p.tailSamples,
                         (unsigned long long)p.tailUpBlocks, (unsigned long long)p.leftBlocks, (unsigned long long)p.upBlocks,
                         (unsigned long long)p.zeroRunBlocks);
            for (int k = 0; k < 8; ++k) std::fprintf(pf, ",%llu", (unsigned long long)p.leftFixed[k]);
            for (int k = 0; k < 6; ++k) std::fprintf(pf, ",%llu", (unsigned long long)p.leftRice[k]);
            std::fprintf(pf, ",%llu", (unsigned long long)p.leftTag14);
            for (int k = 0; k < 8; ++k) std::fprintf(pf, ",%llu", (unsigned long long)p.upFixed[k]);
            for (int k = 0; k < 6; ++k) std::fprintf(pf, ",%llu", (unsigned long long)p.upRice[k]);
            std::fprintf(pf, ",%llu", (unsigned long long)p.upTag14);
            for (int k = 0; k < 8; ++k) std::fprintf(pf, ",%llu", (unsigned long long)p.tailFixed[k]);
            for (int k = 0; k < 6; ++k) std::fprintf(pf, ",%llu", (unsigned long long)p.tailRice[k]);
            std::fprintf(pf, ",%llu,%llu,%llu,%llu,%llu,%llu\n", (unsigned long long)p.tailTag14,
                         (unsigned long long)p.runShortTags, (unsigned long long)p.runLongTokens,
                         (unsigned long long)p.runTokens256, (unsigned long long)p.runSegments,
                         (unsigned long long)p.maxRunBlocks);
        }
        const std::string rel = it.set + "/" + it.id + ".qna9v2-yuva";
        std::fprintf(mf, "%s,%s,%u,%u,%s,%zu,%s,%s,%zu,%s\n", it.id.c_str(), it.set.c_str(), W, H, rel.c_str(),
                     st.size(), Sha256::of(st.data(), st.size()).c_str(), it.yuva420p.c_str(), yuva.size(), raw_sha.c_str());
        if ((ii + 1) % 5 == 0 || ii + 1 == items.size()) {
            std::printf("[compare] %zu/%zu %s v2=%zu qoy4=%llu %s | v1=%lld\n", ii + 1, items.size(), it.id.c_str(),
                        st.size(), (unsigned long long)qoy4, st.size() <= qoy4 ? "WIN" : "LOSE", ov1);
            std::fflush(stdout);
        }
    }
    std::fclose(cf); std::fclose(pf); std::fclose(mf);
    std::printf("[compare] wrote %s rows=%zu failures=%d\n", csv_path.c_str(), items.size(), failures);
    std::printf("[compare] totals: v2=%llu qoy4=%llu v1_old=%llu qoy3=%llu wins=%d ties=%d losses=%d le_v1=%d oracle_matches=%d\n",
                (unsigned long long)total_v2, (unsigned long long)total_qoy4, (unsigned long long)total_v1,
                (unsigned long long)total_qoy3, wins, ties, losses, le_v1, oracle_matches);
    // totals JSON for convenience
    const std::string tj = res_dir + "/totals.json";
    FILE* tf = std::fopen(tj.c_str(), "wb");
    if (tf) {
        std::fprintf(tf, "{\n  \"items\": %zu,\n  \"failures\": %d,\n  \"v2_bytes\": %llu,\n  \"qoy4_bytes\": %llu,\n  \"v1_old_bytes\": %llu,\n  \"qoy3_bytes\": %llu,\n  \"wins\": %d, \"ties\": %d, \"losses\": %d,\n  \"le_v1\": %d,\n  \"oracle_matches\": %d\n}\n",
                     items.size(), failures, (unsigned long long)total_v2, (unsigned long long)total_qoy4,
                     (unsigned long long)total_v1, (unsigned long long)total_qoy3, wins, ties, losses, le_v1, oracle_matches);
        std::fclose(tf);
    }
    return failures == 0 ? 0 : 1;
}
