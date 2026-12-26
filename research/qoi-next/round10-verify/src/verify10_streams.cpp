// verify10_streams.cpp - independently decode + re-encode actual rgba10 / yuva10 streams.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <vector>
#include "verify10_codec_independent.hpp"
using namespace v10;

static std::string read_text(const std::string& p) { std::ifstream in(p, std::ios::binary); if (!in) { std::fprintf(stderr, "cannot read %s\n", p.c_str()); std::exit(2); } return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>()); }
static std::vector<u8> read_bytes(const std::string& p) { std::ifstream in(p, std::ios::binary); if (!in) { std::fprintf(stderr, "cannot read %s\n", p.c_str()); std::exit(2); } return std::vector<u8>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>()); }
static std::vector<std::string> split_tab(const std::string& s) { std::vector<std::string> out; std::string t; std::istringstream is(s); while (std::getline(is, t, '\t')) out.push_back(t); return out; }
static std::vector<std::vector<std::string>> read_csv(const std::string& p) { std::vector<std::vector<std::string>> rows; std::istringstream is(read_text(p)); std::string line; while (std::getline(is, line)) { if (!line.empty() && line.back() == '\r') line.pop_back(); if (line.empty()) continue; std::vector<std::string> f; if (line.find('\t') != std::string::npos) f = split_tab(line); else { std::string t; std::istringstream ls(line); while (std::getline(ls, t, ',')) f.push_back(t); } rows.push_back(f); } return rows; }

int main(int argc, char** argv) {
  std::string mode, items_path, stream_dir, manifest_path, stream_root, out_csv;
  for (int i = 1; i < argc; ++i) { std::string a = argv[i]; auto next = [&]() { if (i + 1 >= argc) std::exit(2); return std::string(argv[++i]); };
    if (a == "--mode") mode = next(); else if (a == "--items") items_path = next(); else if (a == "--stream-dir") stream_dir = next(); else if (a == "--manifest") manifest_path = next(); else if (a == "--stream-root") stream_root = next(); else if (a == "--out-csv") out_csv = next(); else { std::fprintf(stderr, "unknown arg %s\n", a.c_str()); return 2; } }
  if (mode == "rgba10") {
    auto rows = read_csv(items_path); auto hdr = rows[0]; std::map<std::string, int> col; for (size_t j = 0; j < hdr.size(); ++j) col[hdr[j]] = (int)j;
    FILE* fo = std::fopen(out_csv.c_str(), "w"); if (!fo) return 2;
    std::fprintf(fo, "id,w,h,stream_bytes,payload_bits,parse_status,decode_status,raw_equal,reencoded_equal,reenc_bytes,reenc_payload_bits,enc_ref17,enc_rgba_literal,enc_qoi_index,enc_qoi_diff,enc_qoi_luma,enc_qoi_rgb,enc_mask_groups,enc_gw8_groups,enc_run_groups,enc_copy_up_groups,enc_groups,enc_changed_pixels,enc_tail_pixels,dec_ref17,dec_rgba_literal,dec_qoi_index,dec_qoi_diff,dec_qoi_luma,dec_qoi_rgb,dec_mask_groups,dec_gw8_groups,dec_run_groups,dec_copy_up_groups,dec_groups,dec_changed_pixels,dec_tail_pixels,stats_equal\n");
    for (size_t ri = 1; ri < rows.size(); ++ri) {
      auto& r = rows[ri];
      std::string id = r[col["id"]]; int w = std::atoi(r[col["width"]].c_str()), h = std::atoi(r[col["height"]].c_str());
      std::string rp = r[col["rgba32"]]; std::string sp = stream_dir + "/" + id + ".qna9v2-rgba";
      std::vector<u8> raw = read_bytes(rp); std::vector<u8> strm = read_bytes(sp);
      bool raw_size_ok = raw.size() == (size_t)w * h * 4;
      StreamInfo si; int ps = parse_qna9_v2(strm.data(), strm.size(), 0, 1, &si);
      std::vector<u8> dec; int ds = -99; std::string dec_raw_equal = "", reenc_equal = ""; RgbaStats encst, decst; u64 encbytes = 0, encbits = 0;
      if (ps == OK) {
        if (si.W != w || si.H != h) { ds = -1; } else {
          Rgba10Decoder d; d.W = w; d.H = h; ds = d.decode(si.payload, si.payload_bits, 0, true); dec = d.out; decst = d.st;
          dec_raw_equal = (ds == OK && raw_size_ok && dec.size() == raw.size() && std::memcmp(dec.data(), raw.data(), raw.size()) == 0) ? "1" : "0";
          Rgba10Encoder e; e.init(w, h); e.encode(raw.data()); encst = e.st;
          std::vector<u8> re; build_qna9_v2(re, 0, 1, w, h, e.bw.bytes, e.bits); encbytes = re.size(); encbits = e.bits;
          reenc_equal = (re.size() == strm.size() && std::memcmp(re.data(), strm.data(), strm.size()) == 0) ? "1" : "0";
        }
      }
      bool stats_eq = encst.groups == decst.groups && encst.gw8_groups == decst.gw8_groups && encst.run_groups == decst.run_groups && encst.mask_groups == decst.mask_groups && encst.copy_up_groups == decst.copy_up_groups && encst.changed_pixels == decst.changed_pixels && encst.raw_tail_pixels == decst.raw_tail_pixels && encst.qoi_index == decst.qoi_index && encst.qoi_diff == decst.qoi_diff && encst.qoi_luma == decst.qoi_luma && encst.qoi_rgb == decst.qoi_rgb && encst.qoi_rgba == decst.qoi_rgba && encst.qoi_ref17 == decst.qoi_ref17;
      std::fprintf(fo, "%s,%d,%d,%zu,%llu,%s,%s,%s,%s,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%d\n",
        id.c_str(), w, h, strm.size(), (unsigned long long)si.payload_bits, status_name(ps), ds == -99 ? "SKIP" : (ds == -1 ? "DIM_MISMATCH" : status_name(ds)), dec_raw_equal.c_str(), reenc_equal.c_str(), (unsigned long long)encbytes, (unsigned long long)encbits,
        (unsigned long long)encst.qoi_ref17, (unsigned long long)encst.qoi_rgba, (unsigned long long)encst.qoi_index, (unsigned long long)encst.qoi_diff, (unsigned long long)encst.qoi_luma, (unsigned long long)encst.qoi_rgb, (unsigned long long)encst.mask_groups, (unsigned long long)encst.gw8_groups, (unsigned long long)encst.run_groups, (unsigned long long)encst.copy_up_groups, (unsigned long long)encst.groups, (unsigned long long)encst.changed_pixels, (unsigned long long)encst.raw_tail_pixels,
        (unsigned long long)decst.qoi_ref17, (unsigned long long)decst.qoi_rgba, (unsigned long long)decst.qoi_index, (unsigned long long)decst.qoi_diff, (unsigned long long)decst.qoi_luma, (unsigned long long)decst.qoi_rgb, (unsigned long long)decst.mask_groups, (unsigned long long)decst.gw8_groups, (unsigned long long)decst.run_groups, (unsigned long long)decst.copy_up_groups, (unsigned long long)decst.groups, (unsigned long long)decst.changed_pixels, (unsigned long long)decst.raw_tail_pixels, stats_eq ? 1 : 0);
      std::fprintf(stderr, "[rgba10] %s bytes=%zu parse=%s decode=%s raw_equal=%s reenc_equal=%s\n", id.c_str(), strm.size(), status_name(ps), ds == -99 ? "SKIP" : (ds == -1 ? "DIM" : status_name(ds)), dec_raw_equal.c_str(), reenc_equal.c_str());
    }
    std::fclose(fo); return 0;
  }
  if (mode == "yuva10") {
    auto rows = read_csv(manifest_path); auto hdr = rows[0]; std::map<std::string, int> col; for (size_t j = 0; j < hdr.size(); ++j) col[hdr[j]] = (int)j;
    FILE* fo = std::fopen(out_csv.c_str(), "w"); if (!fo) return 2;
    std::fprintf(fo, "id,w,h,stream_bytes,payload_bits,parse_status,decode_status,raw_equal,reencoded_equal,reenc_bytes,reenc_payload_bits,enc_y_bits,enc_u_bits,enc_v_bits,enc_a_bits,dec_y_bits,dec_u_bits,dec_v_bits,dec_a_bits,row_flags,row_copied_rows,full_blocks,tail_blocks,tail_samples,left_blocks,up_blocks,zero_run_blocks,tag14_blocks,run_short_tags,run_long_tokens,run_tokens256,run_segments,max_run_blocks,stats_equal,dec_left_blocks,dec_up_blocks,dec_zero_run_blocks,dec_tag14_blocks\n");
    for (size_t ri = 1; ri < rows.size(); ++ri) {
      auto& r = rows[ri];
      std::string id = r[col["id"]]; int w = std::atoi(r[col["width"]].c_str()), h = std::atoi(r[col["height"]].c_str());
      std::string sp = stream_root + "/" + r[col["stream_relpath"]]; std::string rp = r[col["raw_relpath"]];
      std::vector<u8> raw = read_bytes(rp); std::vector<u8> strm = read_bytes(sp);
      int cw = (w + 1) / 2, ch2 = (h + 1) / 2; size_t expect_raw = (size_t)w * h * 2 + (size_t)2 * cw * ch2;
      bool raw_size_ok = raw.size() == expect_raw;
      StreamInfo si; int ps = parse_qna9_v2(strm.data(), strm.size(), 1, 7, &si);
      int ds = -99; std::string dec_raw_equal, reenc_equal; YuvStats est, dst; u64 encbytes = 0, encbits = 0;
      if (ps == OK) {
        if (si.W != w || si.H != h) ds = -1; else {
          Yuva10Decoder d; d.W = w; d.H = h; ds = d.decode(si.payload, si.payload_bits, true); dst = d.st;
          dec_raw_equal = (ds == OK && raw_size_ok && d.out.size() == raw.size() && std::memcmp(d.out.data(), raw.data(), raw.size()) == 0) ? "1" : "0";
          Yuva10Encoder e; e.encode(raw.data(), w, h); est = e.st; encbits = e.bits;
          std::vector<u8> re; build_qna9_v2(re, 1, 7, w, h, e.bw.bytes, e.bits); encbytes = re.size();
          reenc_equal = (re.size() == strm.size() && std::memcmp(re.data(), strm.data(), strm.size()) == 0) ? "1" : "0";
        }
      }
      bool stats_eq = est.plane_bits[0] == dst.plane_bits[0] && est.plane_bits[1] == dst.plane_bits[1] && est.plane_bits[2] == dst.plane_bits[2] && est.plane_bits[3] == dst.plane_bits[3] && est.row_flags == dst.row_flags && est.row_copied_rows == dst.row_copied_rows && est.full_blocks == dst.full_blocks && est.tail_blocks == dst.tail_blocks && est.tail_samples == dst.tail_samples && est.up_blocks + est.tail_up_blocks == dst.up_blocks && est.zero_run_blocks == dst.zero_run_blocks + est.run_short_tags && est.tag14_blocks == dst.tag14_blocks && est.run_long_tokens == dst.run_long_tokens && est.run_tokens256 == dst.run_tokens256 && dst.left_blocks == est.left_blocks + est.run_short_tags + est.tail_left_blocks;
      std::fprintf(fo, "%s,%d,%d,%zu,%llu,%s,%s,%s,%s,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%d,%llu,%llu,%llu,%llu\n",
        id.c_str(), w, h, strm.size(), (unsigned long long)si.payload_bits, status_name(ps), ds == -99 ? "SKIP" : (ds == -1 ? "DIM_MISMATCH" : status_name(ds)), dec_raw_equal.c_str(), reenc_equal.c_str(), (unsigned long long)encbytes, (unsigned long long)encbits,
        (unsigned long long)est.plane_bits[0], (unsigned long long)est.plane_bits[1], (unsigned long long)est.plane_bits[2], (unsigned long long)est.plane_bits[3],
        (unsigned long long)dst.plane_bits[0], (unsigned long long)dst.plane_bits[1], (unsigned long long)dst.plane_bits[2], (unsigned long long)dst.plane_bits[3],
        (unsigned long long)est.row_flags, (unsigned long long)est.row_copied_rows, (unsigned long long)est.full_blocks, (unsigned long long)est.tail_blocks, (unsigned long long)est.tail_samples, (unsigned long long)est.left_blocks, (unsigned long long)est.up_blocks, (unsigned long long)est.zero_run_blocks, (unsigned long long)est.tag14_blocks, (unsigned long long)est.run_short_tags, (unsigned long long)est.run_long_tokens, (unsigned long long)est.run_tokens256, (unsigned long long)est.run_segments, (unsigned long long)est.max_run_blocks, stats_eq ? 1 : 0,
        (unsigned long long)dst.left_blocks, (unsigned long long)dst.up_blocks, (unsigned long long)dst.zero_run_blocks, (unsigned long long)dst.tag14_blocks);
      std::fprintf(stderr, "[yuva10] %s bytes=%zu parse=%s decode=%s raw_equal=%s reenc_equal=%s\n", id.c_str(), strm.size(), status_name(ps), ds == -99 ? "SKIP" : (ds == -1 ? "DIM" : status_name(ds)), dec_raw_equal.c_str(), reenc_equal.c_str());
    }
    std::fclose(fo); return 0;
  }
  std::fprintf(stderr, "mode must be rgba10 or yuva10\n"); return 2;
}