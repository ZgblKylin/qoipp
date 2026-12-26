// Independent W8/GW8 rate estimator and reference codec for round-7 verification.
// Written from the published rules in review-rate6/REVIEW.md; does not call or reuse
// the rate8-codec implementation or probe.ps1 code.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

struct Stats {
  uint32_t maxu = 0;
  uint64_t sum[7] = {0,0,0,0,0,0,0};
  void add(int u) {
    if ((uint32_t)u > maxu) maxu = (uint32_t)u;
    for (int k = 0; k < 7; ++k) sum[k] += (uint32_t)u >> k;
  }
};

struct Acc {
  uint64_t base=0, noTags=0, full=0, W16=0, H16=0, W8=0, H8=0;
};

// tag values are the widths {0,2,3,4,5,6,7,8}; there is no 1-bit tag.
static int W(uint32_t maxu) {
  if (maxu == 0) return 0;
  if (maxu < 4) return 2;
  return 32 - __builtin_clz(maxu);
}

static uint64_t Hbits(int n, const Stats& s) {
  uint64_t best = (uint64_t)W(s.maxu) * (uint64_t)n;
  for (int k = 0; k < 7; ++k) {
    uint64_t cand = s.sum[k] + (uint64_t)(k + 1) * (uint64_t)n;
    if (cand < best) best = cand;
  }
  return 4 + best;
}

// Scan one row/channel. Each sample is prev-relative signed 8-bit difference after
// applying the optional reversible sub-channel transform (R-G, G, B-G).
static void scanRow(const uint8_t* raw, int64_t pos, int stride, int count, int sub, Acc& a) {
  int prev = 0;
  int x = 0;
  while (x < count) {
    int len = std::min(16, count - x);
    if (len == 16) {
      Stats s16;
      for (int b = 0; b < 2; ++b) {
        Stats s8;
        for (int i = 0; i < 8; ++i, pos += stride) {
          int val = raw[pos];
          if (sub) val = (val - (int)raw[pos + sub]) & 255;
          int d = (int)(int8_t)(uint8_t)(val - prev);
          prev = val;
          int u = d < 0 ? (-2 * d - 1) : (2 * d);
          s8.add(u); s16.add(u);
        }
        int w8 = W(s8.maxu);
        a.W8 += 3 + (uint64_t)w8 * 8;
        a.H8 += Hbits(8, s8);
      }
      int w = W(s16.maxu);
      int oldw = (w == 3 ? 4 : (w > 5 ? 8 : w));
      int fullw = (w == 7 ? 8 : w);
      a.base += 8 + (uint64_t)oldw * 16;
      a.noTags += (uint64_t)oldw * 16;
      a.full += 8 + (uint64_t)fullw * 16;
      a.W16 += 3 + (uint64_t)w * 16;
      a.H16 += Hbits(16, s16);
      x += 16;
    } else {
      int j = 0;
      for (; j + 8 <= len; j += 8) {
        Stats s8;
        for (int i = 0; i < 8; ++i, pos += stride) {
          int val = raw[pos];
          if (sub) val = (val - (int)raw[pos + sub]) & 255;
          int d = (int)(int8_t)(uint8_t)(val - prev);
          prev = val;
          int u = d < 0 ? (-2 * d - 1) : (2 * d);
          s8.add(u);
        }
        int w8 = W(s8.maxu);
        a.W8 += 3 + (uint64_t)w8 * 8;
        a.H8 += Hbits(8, s8);
      }
      int rem = len - j;
      pos += (int64_t)rem * stride;
      a.W8 += (uint64_t)8 * rem;
      a.H8 += (uint64_t)8 * rem;
      // short groups use raw values for every legacy column, no new tag
      a.base += (uint64_t)8 * len;
      a.noTags += (uint64_t)8 * len;
      a.full += (uint64_t)8 * len;
      a.W16 += (uint64_t)8 * len;
      a.H16 += (uint64_t)8 * len;
      x += len;
    }
  }
}

static void scanFrame(const std::vector<uint8_t>& raw, int w, int h, const std::string& layout, bool green, Acc& a) {
  int64_t p = (int64_t)w * h;
  int cw = (w + 1) / 2, ch = (h + 1) / 2;
  if (layout == "rgb24") {
    for (int y = 0; y < h; ++y) {
      int64_t row = (int64_t)y * w * 3;
      scanRow(raw.data(), row + 0, 3, w, green ? +1 : 0, a);
      scanRow(raw.data(), row + 1, 3, w, 0, a);
      scanRow(raw.data(), row + 2, 3, w, green ? -1 : 0, a);
    }
  } else if (layout == "i420") {
    for (int y = 0; y < h; ++y) scanRow(raw.data(), (int64_t)y * w, 1, w, 0, a);
    for (int y = 0; y < ch; ++y) scanRow(raw.data(), p + (int64_t)y * cw, 1, cw, 0, a);
    for (int y = 0; y < ch; ++y) scanRow(raw.data(), p + (int64_t)cw * ch + (int64_t)y * cw, 1, cw, 0, a);
  } else if (layout == "nv12") {
    for (int y = 0; y < h; ++y) scanRow(raw.data(), (int64_t)y * w, 1, w, 0, a);
    for (int y = 0; y < ch; ++y) scanRow(raw.data(), p + (int64_t)y * cw * 2 + 0, 2, cw, 0, a);
    for (int y = 0; y < ch; ++y) scanRow(raw.data(), p + (int64_t)y * cw * 2 + 1, 2, cw, 0, a);
  } else {
    std::fprintf(stderr, "unknown layout %s\n", layout.c_str());
    std::exit(3);
  }
}

static uint64_t toBytes(uint64_t bits) { return 32 + (bits + 7) / 8; }

static bool readFile(const std::string& path, std::vector<uint8_t>& out) {
  std::ifstream f(path, std::ios::binary | std::ios::ate);
  if (!f) return false;
  std::streamsize n = f.tellg();
  if (n < 0) return false;
  f.seekg(0);
  out.resize((size_t)n);
  if (n > 0 && !f.read((char*)out.data(), n)) return false;
  return true;
}

static int cmdEstimate(const std::string& manifest, const std::string& outPath) {
  std::ifstream in(manifest);
  if (!in) { std::fprintf(stderr, "cannot open manifest\n"); return 2; }
  std::ofstream out(outPath);
  out << "item,layout,width,height,base,noTags,full,W16,H16,W8,H8,GW16,GH16,GW8,GH8,bits_W8,bits_GW8,raw_bytes\n";
  std::string line;
  int n = 0;
  while (std::getline(in, line)) {
    if (line.empty()) continue;
    std::vector<std::string> f; std::stringstream ss(line); std::string part;
    while (std::getline(ss, part, '\t')) f.push_back(part);
    if (f.size() != 5) { std::fprintf(stderr, "bad manifest line: %s\n", line.c_str()); return 2; }
    const std::string& item = f[0]; const std::string& layout = f[1];
    int w = std::stoi(f[2]); int h = std::stoi(f[3]); const std::string& path = f[4];
    std::vector<uint8_t> raw;
    if (!readFile(path, raw)) { std::fprintf(stderr, "cannot read %s\n", path.c_str()); return 4; }
    int cw = (w + 1) / 2, ch = (h + 1) / 2;
    size_t need = layout == "rgb24" ? (size_t)w * h * 3 : (size_t)w * h + (size_t)2 * cw * ch;
    if (raw.size() != need) { std::fprintf(stderr, "size mismatch %s: %zu vs %zu\n", item.c_str(), raw.size(), need); return 4; }
    Acc a, g;
    scanFrame(raw, w, h, layout, false, a);
    if (layout == "rgb24") scanFrame(raw, w, h, layout, true, g);
    else g = a;
    out << item << ',' << layout << ',' << w << ',' << h << ','
        << toBytes(a.base) << ',' << toBytes(a.noTags) << ',' << toBytes(a.full) << ','
        << toBytes(a.W16) << ',' << toBytes(a.H16) << ',' << toBytes(a.W8) << ',' << toBytes(a.H8) << ','
        << toBytes(g.W16) << ',' << toBytes(g.H16) << ',' << toBytes(g.W8) << ',' << toBytes(g.H8) << ','
        << a.W8 << ',' << g.W8 << ',' << raw.size() << '\n';
    ++n;
  }
  out.close();
  std::fprintf(stderr, "estimated %d streams\n", n);
  return 0;
}

// Auxiliary fairness check: emulate the even-geometry padding that the upstream
// QOY reference is forced to use for odd W/H (edge-repeat Y to even W/H; chroma
// block grid is already ceil(W/2) x ceil(H/2)). For RGB24, unchanged.
static int cmdEstimatePadded(const std::string& manifest, const std::string& outPath) {
  std::ifstream in(manifest);
  if (!in) { std::fprintf(stderr, "cannot open manifest\n"); return 2; }
  std::ofstream out(outPath);
  out << "item,layout,width,height,padded_width,padded_height,W8_padded,GW8_padded,bits_W8_padded,bits_GW8_padded\n";
  std::string line; int n = 0;
  while (std::getline(in, line)) {
    if (line.empty()) continue;
    std::vector<std::string> f; std::stringstream ss(line); std::string part;
    while (std::getline(ss, part, '\t')) f.push_back(part);
    if (f.size() != 5) return 2;
    const std::string& item = f[0]; const std::string& layout = f[1];
    int w = std::stoi(f[2]); int h = std::stoi(f[3]); const std::string& path = f[4];
    std::vector<uint8_t> raw; if (!readFile(path, raw)) return 4;
    Acc a, g; int wp = w, hp = h;
    if (layout == "rgb24") {
      scanFrame(raw, w, h, layout, false, a); scanFrame(raw, w, h, layout, true, g);
    } else if (layout == "i420" || layout == "nv12") {
      wp = w + (w & 1); hp = h + (h & 1);
      int cw = (w + 1) / 2, ch = (h + 1) / 2;
      size_t p = (size_t)w * h;
      std::vector<uint8_t> padded((size_t)wp * hp + (size_t)2 * cw * ch);
      for (int y = 0; y < hp; ++y) for (int x = 0; x < wp; ++x) {
        int sy = std::min(y, h - 1), sx = std::min(x, w - 1);
        padded[(size_t)y * wp + x] = raw[(size_t)sy * w + sx];
      }
      size_t base = (size_t)wp * hp;
      size_t cpn = (size_t)cw * ch;
      if (layout == "i420") {
        std::memcpy(&padded[base], &raw[p], cpn);
        std::memcpy(&padded[base + cpn], &raw[p + cpn], cpn);
      } else {
        for (size_t i = 0; i < cpn; ++i) { padded[base + i] = raw[p + 2 * i]; padded[base + cpn + i] = raw[p + 2 * i + 1]; }
      }
      Acc t; scanFrame(padded, wp, hp, "i420", false, t); a = t; g = t; // green is inert for YUV
    } else return 3;
    out << item << ',' << layout << ',' << w << ',' << h << ',' << wp << ',' << hp << ','
        << toBytes(a.W8) << ',' << toBytes(g.W8) << ',' << a.W8 << ',' << g.W8 << '\n';
    ++n;
  }
  std::fprintf(stderr, "padded-estimated %d streams\n", n);
  return 0;
}

int main(int argc, char** argv) {
  if (argc >= 4 && std::strcmp(argv[1], "estimate") == 0) return cmdEstimate(argv[2], argv[3]);
  if (argc >= 4 && std::strcmp(argv[1], "estimate-padded") == 0) return cmdEstimatePadded(argv[2], argv[3]);
  std::fprintf(stderr, "usage: %s estimate <manifest.tsv> <out.csv>\n", argv[0]);
  return 1;
}
