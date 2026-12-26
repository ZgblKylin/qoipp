// Round-8 RGB8 full corpus measurement: actual encoded bytes, decoder roundtrip,
// mode counts and a simple scalar timing baseline.  No SIMD.
#include "qn_rgb8.hpp"
#include "rgb8_corpus.hpp"
#include "sha256_min.hpp"

#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <string>
#include <unordered_map>
#include <vector>

using namespace qnrgb8;
using namespace qnrgb8corpus;

struct MemOut {
    std::vector<uint8_t> bytes;
};

static bool mem_sink(void* ctx, const uint8_t* data, size_t len) {
    MemOut* m = (MemOut*)ctx;
    m->bytes.insert(m->bytes.end(), data, data + len);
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
        std::fprintf(stderr, "usage: rgb8_measure <rgb_csv> <streams_csv> <holdout_csv> <out_csv> <raw_dir>...\n");
        return 2;
    }
    std::string rgb_csv = argv[1], streams_csv = argv[2], holdout_csv = argv[3], out_csv = argv[4];
    std::vector<std::string> raw_dirs;
    for (int i = 5; i < argc; ++i) raw_dirs.push_back(argv[i]);
    int expected_rows = 105;
    if (const char* er = std::getenv("QN_RGB8_EXPECT_ROWS")) expected_rows = std::atoi(er);
    std::unordered_map<std::string, CorpusMeta> meta;
    if (!load_meta_csv(streams_csv, "main", meta) || !load_meta_csv(holdout_csv, "holdout", meta)) {
        std::fprintf(stderr, "failed to load metadata csvs\n");
        return 2;
    }
    auto raw_paths = discover_rgb24_raws(raw_dirs);
    if (raw_paths.empty()) {
        std::fprintf(stderr, "no *_rgb24.raw found\n");
        return 2;
    }
    std::ifstream in(rgb_csv);
    if (!in) { std::fprintf(stderr, "cannot open rgb csv\n"); return 2; }
    std::ofstream out(out_csv);
    if (!out) { std::fprintf(stderr, "cannot write out csv\n"); return 2; }
    out << "id,split,family,category,group,width,height,pixels,raw_bytes,ref_bytes,maskup_bytes,"
           "actual_bytes,payload_bits,payload_bytes,pad_bits,delta_vs_ref,save_vs_ref,win_vs_ref,"
           "delta_vs_maskup,maskup_equal,roundtrip,stats_match,mode_bits_match,payload_crc32,"
           "header_crc32,groups,gw8_groups,run_groups,mask_groups,copy_up_groups,flat_groups,"
           "run_codes,changed_pixels,raw_tail_pixels,qoi_index,qoi_diff,qoi_luma,qoi_rgb,"
           "gw8_bits,run_bits,mask_bits,copy_up_bits,tail_bits,encode_us,decode_us,stream_sha256\n";
    std::string line;
    bool first = true;
    int c_id = -1, c_px = -1, c_ref = -1, c_maskup = -1;
    int rows = 0, win = 0, eq_mask = 0, exact = 0, stats_ok = 0, mode_bits_ok = 0, missing = 0;
    uint64_t sum_actual = 0, sum_ref = 0, sum_maskup = 0, sum_bits = 0;
    double worst_margin = 1e9;
    std::string worst_id;
    int rc = 0;
    while (std::getline(in, line)) {
        line = trim_cr(line);
        if (line.empty()) continue;
        std::vector<std::string> row = split_csv(line);
        if (first) {
            first = false;
            if (!row.empty() && row[0].size() >= 3 && (unsigned char)row[0][0] == 0xEF) row[0].erase(0, 3);
            c_id = find_col(row, "id");
            c_px = find_col(row, "px");
            c_ref = find_col(row, "ref");
            c_maskup = find_col(row, "maskUp");
            if (c_id < 0 || c_px < 0 || c_ref < 0 || c_maskup < 0) {
                std::fprintf(stderr, "rgb csv missing expected columns\n");
                return 2;
            }
            continue;
        }
        if ((int)row.size() <= std::max(std::max(c_id, c_px), std::max(c_ref, c_maskup))) continue;
        const std::string& id = row[c_id];
        uint64_t px = parse_u64(row[c_px]);
        uint64_t ref = parse_u64(row[c_ref]);
        uint64_t maskup = parse_u64(row[c_maskup]);
        auto mi = meta.find(id);
        auto pi = raw_paths.find(id);
        if (mi == meta.end() || pi == raw_paths.end()) {
            std::fprintf(stderr, "missing metadata/raw for %s\n", id.c_str());
            ++missing;
            continue;
        }
        const CorpusMeta& m = mi->second;
        std::vector<uint8_t> raw;
        if (!read_whole(pi->second, raw)) {
            std::fprintf(stderr, "cannot read raw for %s\n", id.c_str());
            ++missing;
            continue;
        }
        uint64_t expected_raw = (uint64_t)m.width * m.height * 3u;
        if (raw.size() != expected_raw || px != (uint64_t)m.width * m.height) {
            std::fprintf(stderr, "raw/px mismatch for %s got %zu expected %llu px=%llu\n", id.c_str(),
                         raw.size(), (unsigned long long)expected_raw, (unsigned long long)px);
            ++missing;
            continue;
        }
        // Encode streaming row by row into a vector sink (encoder itself has no full-image buffer).
        MemOut mo;
        mo.bytes.reserve(raw.size() / 2u + 1024u);
        Encoder enc;
        Sink sink{&mo, mem_sink};
        auto t0 = std::chrono::steady_clock::now();
        Status es = enc.begin(sink, m.width, m.height);
        size_t rb = (size_t)m.width * 3u;
        for (uint32_t y = 0; es == OK && y < m.height; ++y)
            es = enc.push_row(raw.data() + (size_t)y * rb, rb);
        if (es == OK) es = enc.finish();
        auto t1 = std::chrono::steady_clock::now();
        if (es != OK) {
            std::fprintf(stderr, "encode failed for %s: %s\n", id.c_str(), status_name(es));
            ++missing;
            continue;
        }
        Stats enc_stats = enc.stats();
        std::vector<uint8_t> decoded(raw.size(), 0);
        size_t rl = 0;
        Stats dec_stats;
        auto t2 = std::chrono::steady_clock::now();
        Status ds = decode(mo.bytes.data(), mo.bytes.size(), decoded.data(), decoded.size(), &rl, &dec_stats);
        auto t3 = std::chrono::steady_clock::now();
        bool rt = (ds == OK) && (rl == raw.size()) && (decoded == raw);
        if (!rt) {
            std::fprintf(stderr, "decode failed for %s: %s\n", id.c_str(), status_name(ds));
            rc = 1;
        }
        bool st_eq = (ds == OK) && stats_modes_equal(enc_stats, dec_stats);
        uint64_t actual = mo.bytes.size();
        uint64_t bits = enc_stats.payload_bits;
        uint64_t mode_sum = enc_stats.gw8_bits + enc_stats.run_bits + enc_stats.mask_bits +
                            enc_stats.copy_up_bits + enc_stats.tail_bits;
        bool mb = (mode_sum == bits);

        uint32_t hcrc = get32le(mo.bytes.data() + 16);
        uint32_t pcrc = get32le(mo.bytes.data() + mo.bytes.size() - 4);
        bool size_ok = (actual == 32u + (bits + 7u) / 8u) && hcrc == crc32_ieee(mo.bytes.data(), 16) &&
                       pcrc == enc.payload_crc32() && get64le(mo.bytes.data() + actual - 12) == bits;
        bool w = actual < ref;
        bool em = (actual == maskup);
        if (w) ++win;
        if (em) ++eq_mask;
        if (rt) ++exact;
        if (st_eq) ++stats_ok;
        if (mb) ++mode_bits_ok;
        if (!size_ok || !mb || !st_eq) rc = 1;
        double margin = ((double)ref - (double)actual) / (double)ref;
        if (margin < worst_margin) { worst_margin = margin; worst_id = id; }
        sum_actual += actual;
        sum_ref += ref;
        sum_maskup += maskup;
        sum_bits += bits;
        long long delta_ref = (long long)actual - (long long)ref;
        long long delta_mask = (long long)actual - (long long)maskup;
        double enc_us = std::chrono::duration<double, std::micro>(t1 - t0).count();
        double dec_us = std::chrono::duration<double, std::micro>(t3 - t2).count();
        std::string stream_sha = Sha256::of(mo.bytes.data(), mo.bytes.size());
        out << id << ',' << m.split << ',' << m.family << ',' << m.category << ',' << m.group << ','
            << m.width << ',' << m.height << ',' << px << ',' << raw.size() << ',' << ref << ','
            << maskup << ',' << actual << ',' << bits << ',' << enc_stats.payload_bytes << ','
            << ((bits + 7u) / 8u * 8u - bits) << ',' << delta_ref << ',' << (-delta_ref) << ','
            << (w ? 1 : 0) << ',' << delta_mask << ',' << (em ? 1 : 0) << ','
            << (rt ? "exact" : "mismatch") << ',' << (st_eq ? 1 : 0) << ',' << (mb ? 1 : 0) << ','
            << "0x" << std::hex << pcrc << std::dec << ",0x" << std::hex << hcrc << std::dec << ','
            << enc_stats.groups << ',' << enc_stats.gw8_groups << ',' << enc_stats.run_groups << ','
            << enc_stats.mask_groups << ',' << enc_stats.copy_up_groups << ',' << enc_stats.flat_groups
            << ',' << enc_stats.run_codes << ',' << enc_stats.changed_pixels << ','
            << enc_stats.raw_tail_pixels << ',' << enc_stats.qoi_index << ',' << enc_stats.qoi_diff << ','
            << enc_stats.qoi_luma << ',' << enc_stats.qoi_rgb << ',' << enc_stats.gw8_bits << ','
            << enc_stats.run_bits << ',' << enc_stats.mask_bits << ',' << enc_stats.copy_up_bits << ','
            << enc_stats.tail_bits << ',' << (long long)(enc_us + 0.5) << ',' << (long long)(dec_us + 0.5)
            << ',' << stream_sha << '\n';
        ++rows;
        if (rows % 10 == 0) std::fprintf(stderr, "[measure] %d rows ...\n", rows);
    }
    out.close();
    std::printf("rows=%d missing=%d win_vs_ref=%d maskup_equal=%d roundtrip_exact=%d stats_match=%d mode_bits_match=%d\n",
                rows, missing, win, eq_mask, exact, stats_ok, mode_bits_ok);
    std::printf("actual_total=%llu ref_total=%llu maskup_total=%llu save_vs_ref=%lld save_pct=%.6f worst_margin_pct=%.6f worst_id=%s total_payload_bits=%llu\n",
                (unsigned long long)sum_actual, (unsigned long long)sum_ref, (unsigned long long)sum_maskup,
                (long long)(sum_ref - sum_actual), 100.0 * (double)(sum_ref - sum_actual) / (double)sum_ref,
                100.0 * worst_margin, worst_id.c_str(), (unsigned long long)sum_bits);
    if (rows != expected_rows || missing != 0 || win != rows || eq_mask != rows || exact != rows || stats_ok != rows) rc = 1;
    return rc;
}
