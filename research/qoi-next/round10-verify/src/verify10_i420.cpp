// verify10_i420.cpp - independent YUV9 flags7 (QNY9 v2) decode/re-encode regression for 306+14 streams.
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
static std::vector<u8> read_bytes(const std::string& p) { std::ifstream in(p, std::ios::binary); if (!in) { std::fprintf(stderr, "cannot read %s\n", p.c_str()); std::exit(2); } return std::vector<u8>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>()); }
static std::vector<std::string> split_tab(const std::string& s) { std::vector<std::string> out; std::string t; std::istringstream is(s); while (std::getline(is, t, '\t')) out.push_back(t); return out; }
static u32 rd32(const u8* p) { return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24); }
static void wr32(std::vector<u8>& v, u32 x) { for (int i = 0; i < 4; ++i) v.push_back((u8)(x >> (8 * i))); }

// Decode one flags7 plane (same syntax as QNA9 v2 YUVA10 FORMAT / YUV9 FORMAT flags7).
static int decode_plane(BitReader& r, u8* base, int pw, int ph) {
  std::vector<u8> prevRow((size_t)pw, 0);
  for (int y = 0; y < ph; ++y) {
    u8* cur = base + (size_t)y * pw; bool copied = false;
    if (y > 0) { int cr = (int)r.bits(1); if (r.eof) return ERR_BITS; if (cr == 1) { std::memcpy(cur, prevRow.data(), (size_t)pw); copied = true; } }
    if (copied) continue;
    int x = 0;
    auto gh = [&](int tag, int n, bool up) -> int {
      u8 vals[16];
      if (tag <= 7) { static const int ws[8] = {0, 2, 3, 4, 5, 6, 7, 8}; int w = ws[tag]; for (int i = 0; i < n; ++i) { vals[i] = w ? (u8)r.bits(w) : 0; if (r.eof) return ERR_BITS; } }
      else if (tag <= 13) { int k = tag - 8; for (int i = 0; i < n; ++i) { int q = 0; while (true) { int b = (int)r.bits(1); if (r.eof) return ERR_BITS; if (b) break; if (++q > 255) return ERR_BITS; } u64 low = k ? r.bits(k) : 0; if (r.eof) return ERR_BITS; u64 u = ((u64)q << k) | low; if (u > 255) return ERR_BITS; vals[i] = (u8)u; } }
      else if (tag == 14) { for (int i = 0; i < n; ++i) { int zeros = 0, found = 0; for (int b = 0; b < 4; ++b) { int bit = (int)r.bits(1); if (r.eof) return ERR_BITS; if (bit) { found = 1; break; } ++zeros; } if (found) vals[i] = (u8)zeros; else { u64 u = r.bits(8); if (r.eof) return ERR_BITS; if (u < 4) return ERR_TAG14_CANONICAL; vals[i] = (u8)u; } } }
      else return ERR_NESTED;
      if (up) { for (int i = 0; i < n; ++i) cur[x + i] = (u8)(prevRow[(size_t)x + i] + unzigzag(vals[i])); }
      else { int pv = (x == 0) ? 0 : cur[x - 1]; for (int i = 0; i < n; ++i) { int v = (pv + unzigzag(vals[i])) & 255; cur[x + i] = (u8)v; pv = v; } }
      return OK;
    };
    while (x + 16 <= pw) {
      int tag = (int)r.bits(4); if (r.eof) return ERR_BITS;
      if (tag == 15) {
        int ext = (int)r.bits(1); if (r.eof) return ERR_BITS;
        if (ext == 0) {
          int c = (int)r.bits(8); if (r.eof) return ERR_BITS; int count = c + 1; int remain = (pw - x) / 16; if (count > remain) return ERR_RUN;
          int val = (x == 0) ? 0 : cur[x - 1]; for (int q = 0; q < count; ++q) std::memset(cur + x + q * 16, val, 16); x += count * 16; continue;
        }
        if (y == 0) return ERR_PREFIX;
        int btag = (int)r.bits(4); if (r.eof) return ERR_BITS; if (btag == 15) return ERR_NESTED;
        int er = gh(btag, 16, true); if (er != OK) return er; x += 16; continue;
      }
      int er = gh(tag, 16, false); if (er != OK) return er; x += 16;
    }
    if (x < pw) {
      int n = pw - x; int tag = (int)r.bits(4); if (r.eof) return ERR_BITS;
      if (tag == 15) {
        int ext = (int)r.bits(1); if (r.eof) return ERR_BITS; if (ext == 0) return ERR_RUN; if (y == 0) return ERR_PREFIX;
        int btag = (int)r.bits(4); if (r.eof) return ERR_BITS; if (btag == 15) return ERR_NESTED;
        int er = gh(btag, n, true); if (er != OK) return er;
      } else { int er = gh(tag, n, false); if (er != OK) return er; }
    }
    std::memcpy(prevRow.data(), cur, (size_t)pw);
  }
  return OK;
}

int main(int argc, char** argv) {
  std::string manifest, out_csv; for (int i = 1; i < argc; ++i) { std::string a = argv[i]; auto next = [&]() { if (i + 1 >= argc) std::exit(2); return std::string(argv[++i]); }; if (a == "--manifest") manifest = next(); else if (a == "--out-csv") out_csv = next(); }
  std::ifstream mi(manifest); if (!mi) return 2; std::string line; bool first = true; std::vector<std::string> hdr; FILE* fo = std::fopen(out_csv.c_str(), "w"); if (!fo) return 2;
  std::fprintf(fo, "id,set,w,h,stream_bytes,parse_ok,decode_status,v2_historical_bits,bit_match,raw_equal,reencoded_equal,reenc_bytes,ref_bytes,strict_win,expected_bytes_match,payload_bits\n");
  int n = 0, nparse = 0, ndec = 0, nraw = 0, nreenc = 0, nwin = 0, nbits = 0, nexp = 0; u64 sumbytes = 0, sumref = 0;
  while (std::getline(mi, line)) { if (!line.empty() && line.back() == '\r') line.pop_back(); if (line.empty()) continue; auto f = split_tab(line); if (first) { first = false; hdr = f; continue; } std::map<std::string, std::string> m; for (size_t j = 0; j < f.size() && j < hdr.size(); ++j) m[hdr[j]] = f[j];
    std::string id = m["id"], set = m["set"]; int w = std::atoi(m["w"].c_str()), h = std::atoi(m["h"].c_str()); int cw = (w + 1) / 2, chh = (h + 1) / 2; size_t px = (size_t)w * h, cn = (size_t)cw * chh; u32 histbits = (u32)std::strtoul(m["payload_bits"].c_str(), nullptr, 10); u64 ref = std::strtoull(m["ref"].c_str(), nullptr, 10); u64 expb = std::strtoull(m["actual_bytes"].c_str(), nullptr, 10);
    std::vector<u8> raw = read_bytes(m["raw"]); std::vector<u8> s = read_bytes(m["stream"]);
    u32 W = rd32(s.data() + 8), H = rd32(s.data() + 12), rawsz = rd32(s.data() + 16);
    int parseok = (s.size() >= 32 && std::memcmp(s.data(), "QNY9", 4) == 0 && s[4] == 2 && s[5] == 0 && s[6] == 7 && s[7] == 0 && W == (u32)w && H == (u32)h && rawsz == (u32)(px + 2 * cn));
    u32 bits = 0; int ds = -99; u64 reencbytes = 0; bool raweq = false, reeq = false;
    if (parseok) {
      bits = rd32(s.data() + s.size() - 12); u32 total = rd32(s.data() + s.size() - 8); u32 crc = rd32(s.data() + s.size() - 4);
      if (total != s.size() || s.size() != 32 + ((size_t)bits + 7) / 8 || crc32_iso(s.data(), s.size() - 4) != crc) parseok = 0;
      int rem = (int)(bits & 7); if (rem && (s[20 + ((size_t)bits + 7) / 8 - 1] >> rem) != 0) parseok = 0;
    }
    if (parseok) {
      BitReader r; r.init(s.data() + 20, bits); std::vector<u8> out(px * 2 + cn * 2, 0);
      ds = decode_plane(r, out.data(), w, h); if (ds == OK) ds = decode_plane(r, out.data() + px, cw, chh); if (ds == OK) ds = decode_plane(r, out.data() + px + cn, cw, chh);
      if (ds == OK && (r.eof || r.pos != bits)) ds = ERR_BITS;
      raweq = (ds == OK && out.size() == raw.size() && std::memcmp(out.data(), raw.data(), raw.size()) == 0);
      if (!raweq && id == "r9v00") { size_t di = 0; while (di < out.size() && di < raw.size() && out[di] == raw[di]) ++di; std::fprintf(stderr, "DEBUG %s raw.size=%zu out.size=%zu firstdiff=%zu dec=%d raw=%d\n", id.c_str(), raw.size(), out.size(), di, di < out.size() ? out[di] : -1, di < raw.size() ? raw[di] : -1); std::ofstream dd("bin/qoi-next-research/round10-verify/tmp/r9v00_dec.raw", std::ios::binary); dd.write((const char*)out.data(), (std::streamsize)out.size()); }
      Yuva10Encoder e; u64 eb = 0; eb += e.encode_plane(raw.data(), w, h); eb += e.encode_plane(raw.data() + px, cw, chh); eb += e.encode_plane(raw.data() + px + cn, cw, chh); e.bw.finish();
      std::vector<u8> re(20); std::memcpy(re.data(), "QNY9", 4); re[4] = 2; re[5] = 0; re[6] = 7; re[7] = 0; wr32(re, (u32)w); wr32(re, (u32)h); wr32(re, (u32)(px + 2 * cn));
      re.insert(re.end(), e.bw.bytes.begin(), e.bw.bytes.end()); wr32(re, (u32)eb); wr32(re, (u32)re.size()); u32 rc = crc32_iso(re.data(), re.size()); wr32(re, rc);
      reencbytes = re.size(); reeq = (re.size() == s.size() && std::memcmp(re.data(), s.data(), s.size()) == 0);
    }
    bool bitmatch = ((u64)bits == (u64)histbits); bool expmatch = (s.size() == expb); bool win = (s.size() < ref);
    n++; nparse += parseok; ndec += (ds == OK); nraw += raweq; nreenc += reeq; nwin += win; nbits += bitmatch; nexp += expmatch; sumbytes += s.size(); sumref += ref;
    std::fprintf(fo, "%s,%s,%d,%d,%zu,%d,%s,%u,%d,%d,%d,%llu,%llu,%d,%d,%u\n", id.c_str(), set.c_str(), w, h, s.size(), parseok, status_name(ds), histbits, bitmatch ? 1 : 0, raweq ? 1 : 0, reeq ? 1 : 0, (unsigned long long)reencbytes, (unsigned long long)ref, win ? 1 : 0, expmatch ? 1 : 0, bits);
  }
  std::fprintf(fo, "SUMMARY,,,,,,, ,,, ,,,,,\n");
  std::fclose(fo);
  std::printf("i420 n=%d parse=%d decode=%d raw_eq=%d reenc_eq=%d bit_match=%d exp_match=%d strict_win=%d bytes=%llu ref=%llu\n", n, nparse, ndec, nraw, nreenc, nbits, nexp, nwin, (unsigned long long)sumbytes, (unsigned long long)sumref);
  return (nparse == n && ndec == n && nraw == n && nreenc == n && nbits == n && nexp == n && nwin == n) ? 0 : 1;
}