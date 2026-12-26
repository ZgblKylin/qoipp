// Independent verification of the 392 actual W8/GW8 streams from rate8-codec.
#include "rate8_independent.hpp"
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>
using namespace rate8indep;

static bool readFile(const std::string& path, std::vector<uint8_t>& out) {
  std::ifstream f(path, std::ios::binary | std::ios::ate);
  if (!f) return false;
  std::streamoff n = f.tellg(); if (n < 0) return false;
  f.seekg(0); out.resize((size_t)n);
  return n == 0 || (bool)f.read((char*)out.data(), n);
}

static std::vector<uint8_t> fromHex(const std::string& h) {
  std::vector<uint8_t> out;
  auto nib = [](char c)->int { return c >= '0' && c <= '9' ? c - '0' : (c >= 'a' && c <= 'f' ? c - 'a' + 10 : c - 'A' + 10); };
  int hi = -1; for (char c : h) { if (c == ' ' || c == '\n' || c == '\t' || c == '\r') continue; int v = nib(c); if (hi < 0) hi = v; else { out.push_back((uint8_t)((hi << 4) | v)); hi = -1; } }
  return out;
}

static bool selftest() {
  bool ok = true;
  // FORMAT.md section 7 sample 1: RGB24 8x1 W8
  std::vector<uint8_t> raw1 = fromHex("010a00 020a00 030a00 040a00 050a00 060a00 070a00 080a00");
  Stats st1; auto s1 = encode(0, 8, 1, false, raw1, st1);
  auto exp1 = fromHex("514e5238 01000120 08000000 01000000 4100000000000000 b13bae53 299bcb42 515525050000000000");
  bool s1ok = s1 == exp1;
  std::printf("selftest sample1 W8 8x1 rgb24: bytes=%zu bits=%llu blocks=%llu raw_tail=%llu match=%s\n", s1.size(), (unsigned long long)st1.payload_bits, (unsigned long long)st1.blocks, (unsigned long long)st1.raw_tail, s1ok ? "PASS" : "FAIL");
  ok = ok && s1ok;
  // FORMAT.md section 7 sample 2: RGB24 3x1 GW8
  std::vector<uint8_t> raw2 = fromHex("64320a 65320c 66330c");
  Stats st2; auto s2 = encode(0, 3, 1, true, raw2, st2);
  auto exp2 = fromHex("514e5238 01000320 03000000 01000000 4800000000000000 c92e8803 78c893df 323333323233d8dad9");
  bool s2ok = s2 == exp2;
  std::printf("selftest sample2 GW8 3x1 rgb24: bytes=%zu bits=%llu blocks=%llu raw_tail=%llu match=%s\n", s2.size(), (unsigned long long)st2.payload_bits, (unsigned long long)st2.blocks, (unsigned long long)st2.raw_tail, s2ok ? "PASS" : "FAIL");
  ok = ok && s2ok;
  std::vector<uint8_t> back; Info inf; std::string err;
  bool d1 = decode(s1, back, inf, err) && back == raw1;
  bool d2 = decode(s2, back, inf, err) && back == raw2;
  std::printf("selftest independent decode: sample1=%s sample2=%s\n", d1 ? "PASS" : "FAIL", d2 ? "PASS" : "FAIL");
  ok = ok && d1 && d2;
  return ok;
}

static std::string hex32(uint32_t v) { char b[16]; std::snprintf(b, sizeof b, "%08x", v); return b; }

static int cmdVerify(const std::string& manifest, const std::string& streamsDir, const std::string& outPath) {
  std::ifstream in(manifest); if (!in) { std::fprintf(stderr, "cannot open manifest\n"); return 2; }
  std::ofstream out(outPath);
  out << "item,layout,model,width,height,stream_file,actual_bytes,expected_bytes,payload_bits,blocks,raw_tail,";
  for (int w = 0; w <= 8; ++w) if (w != 1) out << "hist_w" << w << ",";
  out << "consumed_bits,header_fields_ok,header_crc_ok,payload_crc_ok,padding_ok,bits_estimate_ok,byte_exact_ok,first_diff,decode_ok,decode_err,raw_mismatch_count,raw_first_mismatch,stats_match,layout_field,flags_field,version_field,header_bytes_field,payload_crc32,header_crc32\n";
  std::string line; int nstreams = 0, all_ok = 0, model_ok[2] = {0,0};
  while (std::getline(in, line)) {
    if (line.empty()) continue;
    std::vector<std::string> f; std::stringstream ss(line); std::string part;
    while (std::getline(ss, part, '\t')) f.push_back(part);
    if (f.size() != 5) return 2;
    const std::string& item = f[0]; const std::string& layout = f[1];
    uint32_t w = (uint32_t)std::stoul(f[2]), h = (uint32_t)std::stoul(f[3]);
    std::vector<uint8_t> raw;
    if (!readFile(f[4], raw)) { std::fprintf(stderr, "cannot read raw %s\n", f[4].c_str()); return 3; }
    uint8_t layout_code = layout == "rgb24" ? 0 : (layout == "i420" ? 1 : 2);
    std::string base = item; if (base.rfind("auto_", 0) == 0) base = base.substr(5);
    for (int model = 0; model < 2; ++model) {
      bool green = model == 1 && layout_code == 0;
      const char* mname = model == 0 ? "W8" : "GW8";
      Stats st; auto expected = encode(layout_code, w, h, green, raw, st);
      std::string sp = streamsDir + "/" + base + "_" + layout + (model == 0 ? ".w8.qn8" : ".gw8.qn8");
      std::vector<uint8_t> actual;
      bool exists = readFile(sp, actual);
      size_t firstDiff = (size_t)-1;
      std::vector<uint8_t> decoded; Info info; std::string derr;
      bool decOk = exists && decode(actual, decoded, info, derr);
      size_t rawMism = 0, rawFirst = (size_t)-1;
      if (decOk) {
        if (decoded.size() != raw.size()) { rawMism = decoded.size() + 1; rawFirst = std::min(decoded.size(), raw.size()); }
        else {
          for (size_t i = 0; i < raw.size(); ++i) if (decoded[i] != raw[i]) { ++rawMism; if (rawFirst == (size_t)-1) rawFirst = i; }
        }
      }
      bool byteExact = exists && actual.size() == expected.size() && std::memcmp(actual.data(), expected.data(), expected.size()) == 0;
      if (!byteExact && exists) {
        size_t lim = std::min(actual.size(), expected.size());
        for (size_t i = 0; i < lim; ++i) if (actual[i] != expected[i]) { firstDiff = i; break; }
        if (firstDiff == (size_t)-1 && actual.size() != expected.size()) firstDiff = lim;
      }
      bool hdrCrc = exists && actual.size() >= 32 && crc32_ieee(actual.data(), 28) == get32(actual.data() + 28);
      bool payCrc = exists && actual.size() >= 32 && crc32_ieee(actual.data() + 32, actual.size() - 32) == get32(actual.data() + 24);
      bool padOk = false;
      if (exists && actual.size() >= 32) {
        uint64_t bits = get64(actual.data() + 16);
        uint64_t pbytes = (bits + 7) / 8;
        padOk = actual.size() == 32 + pbytes;
        if (padOk && (bits % 8) != 0) {
          uint8_t mask = (uint8_t)(0xFFu << (bits % 8));
          padOk = (actual[32 + pbytes - 1] & mask) == 0;
        }
      }
      bool headerFieldsOk = decOk && info.version == 1 && info.layout == layout_code && info.header_bytes == 32 &&
                            info.flags == (uint8_t)(1u | (green ? 2u : 0u)) && info.width == w && info.height == h &&
                            info.payload_bits == st.payload_bits;
      bool statsMatch = decOk && info.blocks == st.blocks && info.raw_tail == st.raw_tail && info.payload_bits == st.payload_bits;
      if (decOk) for (int k = 0; k <= 8; ++k) if (info.hist[k] != st.hist[k]) statsMatch = false;
      if (decOk) { bool padOk2 = true; (void)padOk2; }
      bool ok = byteExact && decOk && rawMism == 0 && headerFieldsOk && statsMatch && hdrCrc && payCrc && padOk;
      if (ok) all_ok++;
      if (ok) model_ok[model]++;
      out << item << ',' << layout << ',' << mname << ',' << w << ',' << h << ',' << sp << ','
          << (exists ? (long long)actual.size() : -1LL) << ',' << expected.size() << ','
          << (decOk ? (unsigned long long)info.payload_bits : 0ULL) << ',' << (decOk ? (unsigned long long)info.blocks : 0ULL) << ',' << (decOk ? (unsigned long long)info.raw_tail : 0ULL) << ',';
      for (int k = 0; k <= 8; ++k) if (k != 1) out << (decOk ? (unsigned long long)info.hist[k] : 0ULL) << ',';
      out << (decOk ? (unsigned long long)info.consumed_bits : 0ULL) << ',' << (headerFieldsOk?1:0) << ',' << (hdrCrc?1:0) << ',' << (payCrc?1:0) << ','
          << (padOk?1:0) << ',' << ((decOk && info.payload_bits == st.payload_bits)?1:0) << ',' << (byteExact?1:0) << ','
          << (firstDiff == (size_t)-1 ? -1LL : (long long)firstDiff) << ',' << (decOk?1:0) << ',' << (derr.empty() ? "-" : derr) << ','
          << rawMism << ',' << (rawFirst == (size_t)-1 ? -1LL : (long long)rawFirst) << ',' << (statsMatch?1:0) << ','
          << (decOk ? (unsigned)info.layout : 999u) << ',' << (decOk ? (unsigned)info.flags : 999u) << ',' << (decOk ? (unsigned)info.version : 999u) << ',' << (decOk ? (unsigned)info.header_bytes : 999u) << ','
          << hex32(payCrc && actual.size() >= 28 ? get32(actual.data() + 24) : 0) << ',' << hex32(hdrCrc ? get32(actual.data() + 28) : 0) << '\n';
      ++nstreams;
      if (!ok) std::fprintf(stderr, "FAIL %s %s/%s: exist=%d size=%zd/%zu byteExact=%d dec=%d rawMism=%zu headerFields=%d stats=%d hdrCrc=%d payCrc=%d pad=%d\n", mname, item.c_str(), layout.c_str(), exists, actual.size(), expected.size(), byteExact, decOk, rawMism, headerFieldsOk, statsMatch, hdrCrc, payCrc, padOk);
    }
  }
  out.close();
  std::fprintf(stderr, "verified %d streams; ok=%d (W8=%d, GW8=%d)\n", nstreams, all_ok, model_ok[0], model_ok[1]);
  return (nstreams == 392 && all_ok == 392) ? 0 : 5;
}

int main(int argc, char** argv) {
  bool st = selftest();
  if (!st) return 1;
  if (argc == 5 && std::strcmp(argv[1], "verify") == 0) return cmdVerify(argv[2], argv[3], argv[4]);
  std::fprintf(stderr, "usage: %s verify <manifest.tsv> <streams_dir> <out.csv>\n", argv[0]);
  return st ? 0 : 1;
}
