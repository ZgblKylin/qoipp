// Independent fairness check: re-encode the same raw inputs with the untouched
// upstream QOI/QOY reference implementations (third_party/qoi.h, qoy.h), count
// complete stream bytes, and verify lossless roundtrip. Not used by candidate code.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#define QOI_IMPLEMENTATION
#include "qoi.h"
#define QOY_IMPLEMENTATION
#define QOY_NO_STDIO
#include "qoy.h"

static bool readFile(const std::string& path, std::vector<uint8_t>& out) {
  std::ifstream f(path, std::ios::binary | std::ios::ate);
  if (!f) return false;
  std::streamsize n = f.tellg(); if (n < 0) return false;
  f.seekg(0); out.resize((size_t)n);
  return n == 0 || (bool)f.read((char*)out.data(), n);
}

int main(int argc, char** argv) {
  if (argc != 3) { std::fprintf(stderr, "usage: %s manifest.tsv out.csv\n", argv[0]); return 1; }
  std::ifstream in(argv[1]); std::ofstream out(argv[2]);
  if (!in || !out) return 2;
  out << "item,layout,width,height,upstream_bytes,roundtrip_ok,roundtrip_mismatch,ref_codec,oddw,oddh,cw,ch,padded_pixels,orig_pixels\n";
  std::string line; int n = 0;
  while (std::getline(in, line)) {
    if (line.empty()) continue;
    std::vector<std::string> f; std::stringstream ss(line); std::string part;
    while (std::getline(ss, part, '\t')) f.push_back(part);
    if (f.size() != 5) return 2;
    const std::string& item = f[0]; const std::string& layout = f[1];
    int w = std::stoi(f[2]), h = std::stoi(f[3]);
    std::vector<uint8_t> raw; if (!readFile(f[4], raw)) { std::fprintf(stderr, "read fail %s\n", f[4].c_str()); return 3; }
    long upstream_bytes = -1; bool ok = false; long mism = -1; const char* codec = "";
    int cw = (w + 1) / 2, ch = (h + 1) / 2;
    if (layout == "rgb24") {
      codec = "qoi";
      qoi_desc d{}; d.width = w; d.height = h; d.channels = 3; d.colorspace = 0;
      int len = 0; void* enc = qoi_encode(raw.data(), &d, &len);
      if (!enc || len <= 0) return 4;
      upstream_bytes = len;
      qoi_desc dd{}; void* dec = qoi_decode(enc, len, &dd, 3);
      if (dec && dd.width == (unsigned)w && dd.height == (unsigned)h && dd.channels == 3) {
        ok = true; mism = 0;
        for (size_t i = 0; i < raw.size(); ++i) if (((uint8_t*)dec)[i] != raw[i]) { ++mism; ok = false; break; }
      }
      if (dec) free(dec); free(enc);
    } else if (layout == "i420" || layout == "nv12") {
      codec = "qoy";
      size_t bytes = (size_t)cw * ch * 6;
      std::vector<uint8_t> blocks(bytes);
      size_t p = (size_t)w * h;
      for (int by = 0; by < ch; ++by) for (int bx = 0; bx < cw; ++bx) {
        int x0 = 2 * bx, x1 = std::min(x0 + 1, w - 1);
        int yt = 2 * by, yb = std::min(yt + 1, h - 1);
        uint8_t* q = &blocks[((size_t)by * cw + bx) * 6];
        q[0] = raw[(size_t)yt * w + x0];
        q[1] = raw[(size_t)yb * w + x0];
        q[2] = raw[(size_t)yt * w + x1];
        q[3] = raw[(size_t)yb * w + x1];
        size_t ci = (size_t)by * cw + bx;
        if (layout == "nv12") { q[4] = raw[p + 2 * ci]; q[5] = raw[p + 2 * ci + 1]; }
        else { q[4] = raw[p + ci]; q[5] = raw[p + cw * ch + ci]; }
      }
      qoy_desc d{}; d.width = w; d.height = h; d.channels = 3; d.colorspace = 0;
      int len = 0; void* enc = qoy_encode(blocks.data(), &d, &len, 3, QOY_FORMAT_YCBCR420A);
      if (!enc || len <= 0) return 4;
      upstream_bytes = len;
      qoy_desc dd{}; void* dec = qoy_decode(enc, len, &dd, 3, QOY_FORMAT_YCBCR420A);
      if (dec && dd.width == (unsigned)w && dd.height == (unsigned)h && dd.channels == 3) {
        ok = true; mism = 0;
        for (size_t i = 0; i < blocks.size(); ++i) if (((uint8_t*)dec)[i] != blocks[i]) { ++mism; ok = false; break; }
      }
      if (dec) free(dec); free(enc);
    } else return 5;
    out << item << ',' << layout << ',' << w << ',' << h << ',' << upstream_bytes << ',' << (ok ? 1 : 0) << ',' << mism << ',' << codec << ','
        << (w & 1) << ',' << (h & 1) << ',' << cw << ',' << ch << ',' << (long long)cw * 2 * ch * 2 << ',' << (long long)w * h << '\n';
    ++n;
  }
  out.close();
  std::fprintf(stderr, "upstream re-encoded %d streams\n", n);
  return 0;
}
