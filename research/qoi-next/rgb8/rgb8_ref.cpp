// Independent scalar transcription of review-rate7/rgb.ps1 maskUp (upOnly) accounting.
// It outputs per-stream predicted bit length and per-mode counts without producing bytes.
#include "rgb8_corpus.hpp"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <string>
#include <unordered_map>
#include <vector>

using namespace qnrgb8corpus;

struct RefResult {
    uint64_t bits = 0;
    uint64_t groups = 0, gw8_groups = 0, run_groups = 0, mask_groups = 0, copy_up_groups = 0;
    uint64_t flat_groups = 0, run_codes = 0, ties = 0;
    uint64_t changed_pixels = 0, raw_tail_pixels = 0;
    uint64_t qoi_index = 0, qoi_diff = 0, qoi_luma = 0, qoi_rgb = 0;
    uint64_t gw8_bits = 0, run_bits = 0, mask_bits = 0, copy_up_bits = 0, tail_bits = 0;
};

static int W(int v) {
    if (v == 0) return 0;
    if (v < 4) return 2;
    if (v < 8) return 3;
    if (v < 16) return 4;
    if (v < 32) return 5;
    if (v < 64) return 6;
    if (v < 128) return 7;
    return 8;
}
static int Z(int v) {
    int8_t s = (int8_t)(uint8_t)(v & 255);
    return (s >= 0) ? (2 * (int)s) : (2 * (-(int)s) - 1);
}

static RefResult scan(const std::vector<uint8_t>& p, uint32_t w, uint32_t h) {
    RefResult r;
    int32_t color[64];
    for (int i = 0; i < 64; ++i) color[i] = -1;
    uint32_t prev = 0;
    size_t pos = 0;
    for (uint32_t y = 0; y < h; ++y) {
        int leftR = 0, leftG = 0, leftB = 0;
        int reps = 0;
        for (uint32_t x = 0; x < w; x += 8) {
            int count = (int)((w - x < 8) ? (w - x) : 8);
            int a = 0, b = 0, c = 0, changes = 0, pxbits = 0;
            uint64_t qidx = 0, qdiff = 0, qluma = 0, qrgb = 0;
            size_t start = pos;
            for (int k = 0; k < count; ++k) {
                int rr = p[pos], gg = p[pos + 1], bl = p[pos + 2];
                uint32_t v = ((uint32_t)rr << 16) | ((uint32_t)gg << 8) | (uint32_t)bl;
                pos += 3;
                a |= Z(rr - gg - leftR);
                b |= Z(gg - leftG);
                c |= Z(bl - gg - leftB);
                leftR = rr - gg; leftG = gg; leftB = bl - gg;
                if (v == prev) continue;
                ++changes;
                ++r.changed_pixels;
                int slot = (3 * rr + 5 * gg + 7 * bl + 11 * 255) & 63;
                int dr = (int)(int8_t)(uint8_t)(rr - (int)((prev >> 16) & 255u));
                int dg = (int)(int8_t)(uint8_t)(gg - (int)((prev >> 8) & 255u));
                int db = (int)(int8_t)(uint8_t)(bl - (int)(prev & 255u));
                bool is_diff = (dr >= -2 && dr <= 1 && dg >= -2 && dg <= 1 && db >= -2 && db <= 1);
                int drdg = (int)(int8_t)(uint8_t)(dr - dg);
                int dbdg = (int)(int8_t)(uint8_t)(db - dg);
                bool is_luma = (dg >= -32 && dg < 32 && drdg >= -8 && drdg < 8 && dbdg >= -8 && dbdg < 8);
                int bytes;
                if (color[slot] == (int32_t)v) { bytes = 1; ++qidx; }
                else if (is_diff) { bytes = 1; ++qdiff; }
                else if (is_luma) { bytes = 2; ++qluma; }
                else { bytes = 4; ++qrgb; }
                color[slot] = (int32_t)v;
                prev = v;
                pxbits += bytes * 8;
            }
            if (count < 8) {
                uint64_t cb = (uint64_t)count * 24u;
                r.bits += cb;
                r.tail_bits += cb;
                r.raw_tail_pixels += (uint64_t)count;
                continue;
            }
            int val = 9 + 8 * (W(a) + W(b) + W(c));
            if (changes == 0) {
                ++r.groups;
                ++r.flat_groups;
                ++r.run_groups;
                if (reps % 256 == 0) {
                    r.bits += 10;
                    r.run_bits += 10;
                    ++r.run_codes;
                }
                ++reps;
            } else {
                reps = 0;
                ++r.groups;
                int cost = val + 1;
                int m = (cost < 11 + pxbits) ? cost : (11 + pxbits);
                bool up = (y > 0 && (uint64_t)w * 3u <= 49152u &&
                           std::memcmp(&p[start], &p[start - (size_t)3u * w], 24u) == 0);
                if (cost == m) ++r.ties;
                if (up) {
                    r.bits += 3;
                    r.copy_up_bits += 3;
                    ++r.copy_up_groups;
                } else if (cost <= m) {
                    r.bits += (uint64_t)m;
                    r.gw8_bits += (uint64_t)m;
                    ++r.gw8_groups;
                } else {
                    r.bits += (uint64_t)m;
                    r.mask_bits += (uint64_t)m;
                    ++r.mask_groups;
                    r.qoi_index += qidx;
                    r.qoi_diff += qdiff;
                    r.qoi_luma += qluma;
                    r.qoi_rgb += qrgb;
                }
            }
        }
    }
    return r;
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
        std::fprintf(stderr, "usage: rgb8_ref <rgb_csv> <streams_csv> <holdout_csv> <out_csv> <raw_dir>...\n");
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
    std::ifstream in(rgb_csv);
    if (!in) { std::fprintf(stderr, "cannot open rgb csv\n"); return 2; }
    std::ofstream out(out_csv);
    if (!out) { std::fprintf(stderr, "cannot write out csv\n"); return 2; }
    out << "id,ref_bytes,maskup_bytes,maskup_bits_est,bytes_est,bytes_equal,est_groups,"
           "est_gw8_groups,est_run_groups,est_mask_groups,est_copy_up_groups,est_flat_groups,"
           "est_run_codes,est_changed_pixels,est_raw_tail_pixels,est_qoi_index,est_qoi_diff,"
           "est_qoi_luma,est_qoi_rgb,est_gw8_bits,est_run_bits,est_mask_bits,est_copy_up_bits,"
           "est_tail_bits,est_ties_gw8_mask\n";
    std::string line;
    bool first = true;
    int rows = 0, equal = 0, missing = 0, bits_sum_ok = 0;
    int c_id = -1, c_px = -1, c_ref = -1, c_maskup = -1;
    uint64_t total_bits = 0, total_est_bytes = 0, total_maskup = 0, total_ref = 0;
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
        uint64_t ref = parse_u64(row[c_ref]);
        uint64_t maskup = parse_u64(row[c_maskup]);
        auto mi = meta.find(id);
        auto pi = raw_paths.find(id);
        if (mi == meta.end() || pi == raw_paths.end()) {
            std::fprintf(stderr, "missing metadata/raw for %s\n", id.c_str());
            ++missing;
            continue;
        }
        std::vector<uint8_t> raw;
        if (!read_whole(pi->second, raw)) { ++missing; continue; }
        uint64_t expected = (uint64_t)mi->second.width * mi->second.height * 3u;
        if (raw.size() != expected) {
            std::fprintf(stderr, "raw size mismatch %s got %zu expected %llu\n", id.c_str(), raw.size(),
                         (unsigned long long)expected);
            ++missing;
            continue;
        }
        RefResult r = scan(raw, mi->second.width, mi->second.height);
        uint64_t bytes = 32u + (r.bits + 7u) / 8u;
        bool eq = (bytes == maskup);
        if (eq) ++equal;
        uint64_t mode_sum = r.gw8_bits + r.run_bits + r.mask_bits + r.copy_up_bits + r.tail_bits;
        if (mode_sum == r.bits) ++bits_sum_ok;
        total_bits += r.bits;
        total_est_bytes += bytes;
        total_maskup += maskup;
        total_ref += ref;
        out << id << ',' << ref << ',' << maskup << ',' << r.bits << ',' << bytes << ',' << (eq ? 1 : 0)
            << ',' << r.groups << ',' << r.gw8_groups << ',' << r.run_groups << ',' << r.mask_groups
            << ',' << r.copy_up_groups << ',' << r.flat_groups << ',' << r.run_codes << ','
            << r.changed_pixels << ',' << r.raw_tail_pixels << ',' << r.qoi_index << ',' << r.qoi_diff
            << ',' << r.qoi_luma << ',' << r.qoi_rgb << ',' << r.gw8_bits << ',' << r.run_bits << ','
            << r.mask_bits << ',' << r.copy_up_bits << ',' << r.tail_bits << ',' << r.ties << '\n';
        ++rows;
    }
    out.close();
    std::printf("ref rows=%d maskup_equal=%d bits_sum_ok=%d missing=%d total_bits=%llu total_bytes=%llu total_maskup=%llu total_ref=%llu\n",
                rows, equal, bits_sum_ok, missing, (unsigned long long)total_bits,
                (unsigned long long)total_est_bytes, (unsigned long long)total_maskup,
                (unsigned long long)total_ref);
    if (rows != expected_rows || equal != rows || missing != 0 || bits_sum_ok != rows) return 1;
    return 0;
}
