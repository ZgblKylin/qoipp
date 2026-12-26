// verify10_oracle.cpp - independent Round-9 alpha.csv recomputation for verify10.
// Derived only from review-rate9/REVIEW.md + alpha9/FORMAT.md + yuv9/FORMAT.md text.
// Does NOT call or copy review-rate9/alpha.ps1 or any implementer code.
// Upstream actual bytes are computed with the upstream third_party QOI/QOY libraries.
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <vector>
#include "qoi_ref.hpp"
#include "qoy_ref.h"
#include "qoypp_bench_image.hpp"

using u8 = uint8_t; using u32 = uint32_t; using u64 = uint64_t;

static std::string read_text(const std::string& p) { std::ifstream in(p, std::ios::binary); if (!in) { std::fprintf(stderr, "cannot read %s\n", p.c_str()); std::exit(2); } return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>()); }
static std::vector<u8> read_bytes(const std::string& p) { std::ifstream in(p, std::ios::binary); if (!in) { std::fprintf(stderr, "cannot read %s\n", p.c_str()); std::exit(2); } return std::vector<u8>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>()); }
static void write_bytes(const std::string& p, const u8* d, size_t n) { std::ofstream o(p, std::ios::binary); if (!o) { std::fprintf(stderr, "cannot write %s\n", p.c_str()); std::exit(2); } o.write((const char*)d, (std::streamsize)n); }
static std::vector<std::string> split_tab(const std::string& s) { std::vector<std::string> out; std::string t; std::istringstream is(s); while (std::getline(is, t, '\t')) out.push_back(t); return out; }

static u32 crc32_iso(const u8* data, size_t len) { u32 crc = 0xFFFFFFFFu; for (size_t i = 0; i < len; ++i) { crc ^= data[i]; for (int k = 0; k < 8; ++k) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u))); } return ~crc; }

struct BitWriter {
  std::vector<u8> bytes; u64 bits = 0; u64 acc = 0; int nbits = 0;
  inline void put(u64 v, int n) { for (int i = 0; i < n; ++i) { acc |= ((v >> i) & 1ULL) << nbits; ++nbits; if (nbits == 8) { bytes.push_back((u8)acc); acc = 0; nbits = 0; } } bits += (u64)n; }
  void finish() { if (nbits) { bytes.push_back((u8)acc); acc = 0; nbits = 0; } }
};

struct Tok { u64 v; int n; };

struct RgbaEncoder {
  enum Var { OLD = 0, A8, A8D, REF22, HINT22, HINT17, REF17 };
  int W = 0, H = 0; Var var = OLD; bool emit = false; BitWriter* bw = nullptr;
  u8 color[64][4]; u8 hint[64]; u8 prev[4]; u8 left[4];
  u64 bits = 0;
  void init(int w, int h, Var v, bool doEmit, BitWriter* out) { W = w; H = h; var = v; emit = doEmit; bw = out; std::memset(color, 0, sizeof color); std::memset(hint, 0, sizeof hint); prev[0] = 0; prev[1] = 0; prev[2] = 0; prev[3] = 255; std::memset(left, 0, sizeof left); bits = 0; }
  inline void put(u64 v, int n) { bits += (u64)n; if (emit) bw->put(v, n); }
  static inline int qhash(const u8* p) { return (3 * p[0] + 5 * p[1] + 7 * p[2] + 11 * p[3]) & 63; }
  static inline bool eq4(const u8* a, const u8* b) { return a[0] == b[0] && a[1] == b[1] && a[2] == b[2] && a[3] == b[3]; }
  static inline bool rgb_eq(const u8* a, const u8* b) { return a[0] == b[0] && a[1] == b[1] && a[2] == b[2]; }
  static inline int s8(int d) { d &= 255; return d >= 128 ? d - 256 : d; }

  // Simulate one changed pixel: mutate state (color/prev/hint) and append code tokens; returns code bits.
  inline int code_for_changed(const u8* p, std::vector<Tok>& toks) {
    int slot = qhash(p);
    int nbytes = 0;
    if (eq4(color[slot], p)) {
      toks.push_back({(u64)slot, 8}); nbytes = 8;
    } else if (p[3] == prev[3]) {
      int dr = s8((int)p[0] - (int)prev[0]);
      int dg = s8((int)p[1] - (int)prev[1]);
      int db = s8((int)p[2] - (int)prev[2]);
      std::memcpy(color[slot], p, 4);
      if (dr >= -2 && dr <= 1 && dg >= -2 && dg <= 1 && db >= -2 && db <= 1) {
        toks.push_back({(u64)(0x40 | ((dr + 2) << 4) | ((dg + 2) << 2) | (db + 2)), 8}); nbytes = 8;
      } else {
        int drdg = s8(dr - dg); int dbdg = s8(db - dg);
        if (dg >= -32 && dg <= 31 && drdg >= -8 && drdg <= 7 && dbdg >= -8 && dbdg <= 7) {
          toks.push_back({(u64)(0x80 | (dg + 32)), 8});
          toks.push_back({(u64)(((drdg + 8) << 4) | (dbdg + 8)), 8}); nbytes = 16;
        } else {
          toks.push_back({0xFE, 8}); toks.push_back({p[0], 8}); toks.push_back({p[1], 8}); toks.push_back({p[2], 8}); nbytes = 32;
        }
      }
    } else {
      // original QOI would emit RGBA literal = 40 bits (0xFF + R,G,B,A)
      int cost = 40; int kind = 0; int slot2 = 0;
      if (var == A8) { if (rgb_eq(p, prev)) { cost = 16; kind = 1; } }
      else if (var == A8D) {
        if (rgb_eq(p, prev)) { int d = s8((int)p[3] - (int)prev[3]); int ad = d < 0 ? -d : d; if (ad >= 1 && ad <= 30) { cost = 8; kind = 2; } else { cost = 16; kind = 1; } }
      } else if (var == REF17 || var == REF22) {
        int f = -1; for (int i = 0; i < 64; ++i) if (rgb_eq(color[i], p)) { f = i; break; }
        if (f >= 0) { cost = (var == REF17) ? 17 : 22; kind = 3; slot2 = f; }
      } else if (var == HINT17 || var == HINT22) {
        int key = (3 * p[0] + 5 * p[1] + 7 * p[2]) & 63; int hs = hint[key];
        if (rgb_eq(color[hs], p)) { cost = (var == HINT17) ? 17 : 22; kind = 3; slot2 = hs; }
      }
      if (kind == 0) { toks.push_back({0xFF, 8}); toks.push_back({p[0], 8}); toks.push_back({p[1], 8}); toks.push_back({p[2], 8}); toks.push_back({p[3], 8}); }
      else if (kind == 2) { toks.push_back({0xC0, 8}); /* 8-bit A-delta code placeholder (bit count only) */ }
      else if (kind == 1) { toks.push_back({0xC0, 8}); toks.push_back({p[3], 8}); }
      else if (cost == 22) { toks.push_back({0xC0, 8}); toks.push_back({(u64)slot2, 6}); toks.push_back({p[3], 8}); }
      else { toks.push_back({(u64)(0xC0 | (slot2 & 31)), 8}); toks.push_back({(u64)(slot2 >> 5), 1}); toks.push_back({p[3], 8}); }
      std::memcpy(color[slot], p, 4); nbytes = cost;
    }
    if (var == HINT17 || var == HINT22) { int key = (3 * p[0] + 5 * p[1] + 7 * p[2]) & 63; hint[key] = (u8)((key + 11 * p[3]) & 63); }
    std::memcpy(prev, p, 4);
    return nbytes;
  }

  inline void dom(const u8* p, u8* d) const { d[0] = (u8)(p[0] - p[1]); d[1] = p[1]; d[2] = (u8)(p[2] - p[1]); d[3] = p[3]; }
  static inline int zigzag(int d) { return d >= 0 ? 2 * d : -2 * d - 1; }
  static inline int bitw(int x) { int w = 0; while (x) { ++w; x >>= 1; } return w; }

  void encode(const u8* raw) {
    std::vector<Tok> toks; toks.reserve(40);
    const u8* prevRow = nullptr;
    for (int y = 0; y < H; ++y) {
      const u8* row = raw + (size_t)y * W * 4;
      std::memset(left, 0, 4);
      int full = W / 8, rem = W % 8; int pendingRun = 0;
      for (int g = 0; g < full; ++g) {
        const u8* gp = row + (size_t)g * 32;
        bool allsame = true; for (int i = 0; i < 8; ++i) if (!eq4(gp + i * 4, prev)) { allsame = false; break; }
        if (allsame) { ++pendingRun; if (pendingRun == 256) { put(1, 2); put(255, 8); pendingRun = 0; } dom(gp + 7 * 4, left); continue; }
        if (pendingRun) { put(1, 2); put((u64)(pendingRun - 1), 8); pendingRun = 0; }
        bool equalUp = (y > 0 && (size_t)W * 4 <= 49152 && std::memcmp(gp, prevRow + (size_t)g * 32, 32) == 0);
        if (equalUp) {
          put(7, 3);
          for (int i = 0; i < 8; ++i) { const u8* p = gp + i * 4; if (!eq4(p, prev)) { std::memcpy(color[qhash(p)], p, 4); std::memcpy(prev, p, 4); if (var == HINT17 || var == HINT22) { int key = (3 * p[0] + 5 * p[1] + 7 * p[2]) & 63; hint[key] = (u8)((key + 11 * p[3]) & 63); } } }
        } else {
          u8 dv[8][4]; for (int i = 0; i < 8; ++i) dom(gp + i * 4, dv[i]);
          int ws[4]; int us[4][8]; int totalW = 0;
          for (int c = 0; c < 4; ++c) { int lv = left[c]; int mx = 0; for (int i = 0; i < 8; ++i) { int d = s8((int)dv[i][c] - lv); int u = zigzag(d); us[c][i] = u; if (u > mx) mx = u; lv = dv[i][c]; } ws[c] = (mx == 0 ? 0 : std::max(2, bitw(mx))); totalW += ws[c]; }
          int gwBits = 13 + 8 * totalW;
          toks.clear(); int mask = 0; int codeBits = 0;
          for (int i = 0; i < 8; ++i) { const u8* p = gp + i * 4; if (!eq4(p, prev)) { mask |= (1 << i); codeBits += code_for_changed(p, toks); } }
          int maskBits = 11 + codeBits;
          if (gwBits <= maskBits) {
            put(0, 1);
            for (int c = 0; c < 4; ++c) put((u64)(ws[c] == 0 ? 0 : ws[c] - 1), 3);
            /* actual alpha9 v1 streams emit GW8 residuals pixel-interleaved: per pixel k, channels R-G,G,B-G,A */
            for (int i = 0; i < 8; ++i) for (int c = 0; c < 4; ++c) if (ws[c]) put((u64)us[c][i], ws[c]);
          } else {
            put(3, 3); put((u64)mask, 8); for (const Tok& t : toks) put(t.v, t.n);
          }
        }
        dom(gp + 7 * 4, left);
      }
      if (pendingRun) { put(1, 2); put((u64)(pendingRun - 1), 8); pendingRun = 0; }
      for (int x = W - rem; x < W; ++x) {
        const u8* p = row + (size_t)x * 4;
        if (eq4(p, prev)) { put(1, 1); } else { put(0, 1); toks.clear(); code_for_changed(p, toks); for (const Tok& t : toks) put(t.v, t.n); }
      }
      prevRow = row;
    }
  }
};

// ---------------- YUV GH / plane encoder (YUV9 flags semantics) ----------------
struct YuvEncoder {
  bool shortTailGh = false, tag14 = false, rowCopy = true;
  bool emit = false; BitWriter* bw = nullptr; u64 bits = 0;
  inline void put(u64 v, int n) { bits += (u64)n; if (emit) bw->put(v, n); }
  static inline int zigzag(int d) { return d >= 0 ? 2 * d : -2 * d - 1; }
  static inline int s8(int d) { d &= 255; return d >= 128 ? d - 256 : d; }
  static inline int width_for(int m) { if (m == 0) return 0; if (m < 4) return 2; if (m < 8) return 3; if (m < 16) return 4; if (m < 32) return 5; if (m < 64) return 6; if (m < 128) return 7; return 8; }
  struct Plan { int kind; int k; int w; int payload; };
  Plan best_plan(const u8* u, int n) const {
    int m = 0; for (int i = 0; i < n; ++i) m |= u[i];
    int w = width_for(m); Plan best{0, 0, w, n * w};
    int kmax = tag14 ? 5 : 6;
    for (int k = 0; k <= kmax; ++k) { int cost = 0; for (int i = 0; i < n; ++i) cost += (int)(u[i] >> k) + 1 + k; if (cost < best.payload) best = {1, k, 0, cost}; }
    if (tag14) { int cost = 0; for (int i = 0; i < n; ++i) cost += (u[i] < 4) ? (u[i] + 1) : 12; if (cost < best.payload) best = {2, 0, 0, cost}; }
    return best;
  }
  int gh_bits(const u8* u, int n) const { return 4 + best_plan(u, n).payload; }
  void gh_emit(const u8* u, int n) {
    Plan p = best_plan(u, n);
    if (p.kind == 0) { put((u64)(p.w == 0 ? 0 : p.w - 1), 4); if (p.w) for (int i = 0; i < n; ++i) put(u[i], p.w); }
    else if (p.kind == 1) { put((u64)(8 + p.k), 4); for (int i = 0; i < n; ++i) { int q = (int)(u[i] >> p.k); for (int z = 0; z < q; ++z) put(0, 1); put(1, 1); if (p.k) put((u64)(u[i] & ((1 << p.k) - 1)), p.k); } }
    else { put(14, 4); for (int i = 0; i < n; ++i) { if (u[i] < 4) { for (int z = 0; z < u[i]; ++z) put(0, 1); put(1, 1); } else { put(0, 4); put(u[i], 8); } } }
  }
  void make_uleft(const u8* s, int x, u8* u, int n) const { int pv = (x == 0) ? 0 : s[x - 1]; for (int i = 0; i < n; ++i) { int d = s8((int)s[x + i] - pv); u[i] = (u8)zigzag(d); pv = s[x + i]; } }
  void make_uup(const u8* s, const u8* above, int x, u8* u, int n) const { for (int i = 0; i < n; ++i) { int d = s8((int)s[x + i] - (int)above[x + i]); u[i] = (u8)zigzag(d); } }
  void flush_run(int& pending) {
    while (pending >= 256) { put(15, 4); put(0, 1); put(255, 8); pending -= 256; }
    int r = pending;
    if (r >= 4) { put(15, 4); put(0, 1); put((u64)(r - 1), 8); }
    else if (r >= 1) { for (int i = 0; i < r; ++i) put(0, 4); }
    pending = 0;
  }
  u64 encode_plane(const u8* raw, int pw, int ph) {
    std::vector<u8> prevRow(pw, 0); u8 uL[16], uU[16];
    u64 start = bits;
    for (int y = 0; y < ph; ++y) {
      const u8* s = raw + (size_t)y * pw;
      if (rowCopy && y > 0) {
        bool same = std::memcmp(s, prevRow.data(), pw) == 0;
        put(same ? 1 : 0, 1);
        if (same) { std::memcpy(prevRow.data(), s, pw); continue; }
      }
      int pending = 0; int full = pw / 16; int rem = pw % 16;
      for (int b = 0; b < full; ++b) {
        int x = b * 16; make_uleft(s, x, uL, 16);
        bool allzero = true; for (int i = 0; i < 16; ++i) if (uL[i]) { allzero = false; break; }
        if (allzero) { ++pending; continue; }
        flush_run(pending);
        int pl = gh_bits(uL, 16); bool useUp = false;
        if (y > 0) { make_uup(s, prevRow.data(), x, uU, 16); int pu = 5 + gh_bits(uU, 16); if (pu < pl) useUp = true; }
        if (useUp) { put(15, 4); put(1, 1); gh_emit(uU, 16); } else gh_emit(uL, 16);
      }
      flush_run(pending);
      if (rem > 0) {
        int x = full * 16;
        if (shortTailGh) {
          make_uleft(s, x, uL, rem); int pl = gh_bits(uL, rem); bool useUp = false;
          if (y > 0) { make_uup(s, prevRow.data(), x, uU, rem); int pu = 5 + gh_bits(uU, rem); if (pu < pl) useUp = true; }
          if (useUp) { put(15, 4); put(1, 1); gh_emit(uU, rem); } else gh_emit(uL, rem);
        } else { for (int i = 0; i < rem; ++i) put(s[x + i], 8); }
      }
      std::memcpy(prevRow.data(), s, pw);
    }
    return bits - start;
  }
};

struct Item { std::string id, set; int w = 0, h = 0; std::string rgba_path, yuva_path; };

static std::string make_qna9(const std::vector<u8>& payload, u64 payload_bits, int layout, int w, int h) {
  std::vector<u8> s; s.resize(20);
  std::memcpy(s.data(), "QNA9", 4); s[4] = 1; s[5] = (u8)layout; s[6] = 1; s[7] = 20;
  for (int i = 0; i < 4; ++i) { s[8 + i] = (u8)((u32)w >> (8 * i)); s[12 + i] = (u8)((u32)h >> (8 * i)); }
  u32 hc = crc32_iso(s.data(), 16); for (int i = 0; i < 4; ++i) s[16 + i] = (u8)(hc >> (8 * i));
  s.insert(s.end(), payload.begin(), payload.end());
  for (int i = 0; i < 8; ++i) s.push_back((u8)(payload_bits >> (8 * i)));
  u32 pc = crc32_iso(payload.data(), payload.size()); for (int i = 0; i < 4; ++i) s.push_back((u8)(pc >> (8 * i)));
  return std::string((const char*)s.data(), s.size());
}

int main(int argc, char** argv) {
  std::string items_path, out_csv, stream_dir;
  for (int i = 1; i < argc; ++i) { std::string a = argv[i]; if (a == "--items" && i + 1 < argc) items_path = argv[++i]; else if (a == "--out-csv" && i + 1 < argc) out_csv = argv[++i]; else if (a == "--stream-dir" && i + 1 < argc) stream_dir = argv[++i]; else { std::fprintf(stderr, "usage: %s --items review9.tsv --out-csv out.csv [--stream-dir dir]\n", argv[0]); return 2; } }
  if (items_path.empty() || out_csv.empty()) return 2;
  std::string ts = read_text(items_path); std::istringstream is(ts); std::string line; std::vector<Item> items; std::vector<std::string> hdr; bool first = true;
  while (std::getline(is, line)) { if (!line.empty() && line.back() == '\r') line.pop_back(); if (line.empty()) continue; auto f = split_tab(line); if (first) { first = false; hdr = f; continue; } std::map<std::string, std::string> m; for (size_t j = 0; j < f.size() && j < hdr.size(); ++j) m[hdr[j]] = f[j]; Item it; it.id = m["id"]; it.set = m["set"]; it.w = std::atoi(m["width"].c_str()); it.h = std::atoi(m["height"].c_str()); it.rgba_path = m["rgba32"]; it.yuva_path = m["yuva420p"]; items.push_back(it); }
  if (items.size() != 45) { std::fprintf(stderr, "expected 45 items, got %zu\n", items.size()); return 2; }
  FILE* fo = std::fopen(out_csv.c_str(), "w"); if (!fo) return 2;
  std::fprintf(fo, "item,w,h,qoy4,qoy3,yuva_old,yuva_tail_row,yuva_flags7,a_old_bits,a_tail_row_bits,a_flags7_bits,qoi4,rgba_old,rgba_a8,rgba_a8_delta,rgba_ref22,rgba_hint22,rgba_hint17,rgba_ref17,bits_rgba_old,bits_rgba_a8,bits_rgba_a8_delta,bits_rgba_ref22,bits_rgba_hint22,bits_rgba_hint17,bits_rgba_ref17,bits_yuva_old,bits_yuva_tail_row,bits_yuva_flags7\n");
  for (const Item& it : items) {
    const int w = it.w, h = it.h; const size_t px = (size_t)w * h; const size_t cw = (size_t)((w + 1) / 2), ch = (size_t)((h + 1) / 2); const size_t cn = cw * ch;
    std::vector<u8> rgba = read_bytes(it.rgba_path); std::vector<u8> yuva = read_bytes(it.yuva_path);
    if (rgba.size() != px * 4 || yuva.size() != px * 2 + cn * 2) { std::fprintf(stderr, "raw size mismatch %s\n", it.id.c_str()); return 2; }
    // ---- upstream QOI RGBA actual ----
    int qoi4 = 0;
    {
      const size_t qbound = 22u + px * 5u; std::vector<u8> qarena(std::max(qbound, rgba.size()) + 64u, 0);
      qoipp_bench::qoi_ref_set_arena(qarena.data());
      qoi_desc qd; std::memset(&qd, 0, sizeof qd); qd.width = (u32)w; qd.height = (u32)h; qd.channels = 4; qd.colorspace = 0;
      int qn = 0; void* qp = qoi_encode(rgba.data(), &qd, &qn);
      if (qp == nullptr || qn <= 0 || qp != qarena.data()) { std::fprintf(stderr, "qoi encode failed %s\n", it.id.c_str()); return 2; }
      qoi4 = qn; if (!stream_dir.empty()) write_bytes(stream_dir + "/" + it.id + ".qoi", qarena.data(), (size_t)qn);
    }
    // ---- upstream QOY4/QOY3 actual (from yuva420p.raw planes) ----
    int qoy4 = 0, qoy3 = 0;
    {
      qoypp_bench::planar_image planar; planar.width = (u32)w; planar.height = (u32)h; planar.cw = (u32)cw; planar.ch = (u32)ch;
      planar.y.assign(yuva.begin(), yuva.begin() + (std::ptrdiff_t)px);
      planar.u.assign(yuva.begin() + (std::ptrdiff_t)px, yuva.begin() + (std::ptrdiff_t)(px + cn));
      planar.v.assign(yuva.begin() + (std::ptrdiff_t)(px + cn), yuva.begin() + (std::ptrdiff_t)(px + 2 * cn));
      planar.a.assign(yuva.begin() + (std::ptrdiff_t)(px + 2 * cn), yuva.end());
      planar.alpha_varying = true;
      const u64 iw = ((u64)w + 1u) & ~1ULL, ih = ((u64)h + 1u) & ~1ULL; const u64 blocks = (iw * ih + 3ULL) >> 2;
      const u64 ymax = 14ULL + blocks * 12ULL + 8ULL;
      for (int pass = 0; pass < 2; ++pass) {
        bool alpha = (pass == 0);
        std::vector<u8> bl = qoypp_bench::make_reference_blocks(planar, alpha);
        std::vector<u8> arena((size_t)std::max<u64>(ymax, (u64)bl.size()) + 64ULL, 0);
        qoy_ref_set_arena(arena.data());
        int yn = qoy_ref_encode_blocks(bl.data(), (unsigned)w, (unsigned)h, alpha ? 4u : 3u, 0u);
        if (yn <= 0 || (size_t)yn > arena.size()) { std::fprintf(stderr, "qoy encode failed %s alpha=%d\n", it.id.c_str(), (int)alpha); return 2; }
        if (alpha) { qoy4 = yn; if (!stream_dir.empty()) write_bytes(stream_dir + "/" + it.id + ".qoy4", arena.data(), (size_t)yn); }
        else { qoy3 = yn; if (!stream_dir.empty()) write_bytes(stream_dir + "/" + it.id + ".qoy3", arena.data(), (size_t)yn); }
      }
    }
    // ---- RGBA variants ----
    int rv[7] = {0,0,0,0,0,0,0}; u64 rb[7] = {0,0,0,0,0,0,0};
    for (int v = 0; v < 7; ++v) {
      BitWriter bw; RgbaEncoder enc; enc.init(w, h, (RgbaEncoder::Var)v, v == 0, &bw); enc.encode(rgba.data()); rb[v] = enc.bits;
      if (v == 0) { bw.finish(); if (bw.bits != enc.bits) { std::fprintf(stderr, "bit accounting mismatch rgba %s\n", it.id.c_str()); return 2; } std::string st = make_qna9(bw.bytes, enc.bits, 0, w, h); rv[0] = (int)st.size(); if (!stream_dir.empty()) write_bytes(stream_dir + "/" + it.id + ".qna9-rgba", (const u8*)st.data(), st.size()); }
      else rv[v] = (int)(32 + (enc.bits + 7) / 8);
    }
    // ---- YUVA variants: 0=old(flags4), 1=tail_row(flags5), 2=flags7 ----
    int yv[3] = {0,0,0}; int ab[3] = {0,0,0}; u64 yb[3] = {0,0,0};
    for (int m = 0; m < 3; ++m) {
      YuvEncoder e; e.shortTailGh = (m >= 1); e.tag14 = (m == 2); e.rowCopy = true; e.emit = (m == 0); BitWriter bw; if (e.emit) e.bw = &bw;
      u64 b0 = 0, aBits = 0;
      const u8* planes[4] = {yuva.data(), yuva.data() + px, yuva.data() + px + cn, yuva.data() + px + 2 * cn};
      const int pws[4] = {w, (int)cw, (int)cw, w}; const int phs[4] = {h, (int)ch, (int)ch, h};
      for (int pl = 0; pl < 4; ++pl) { u64 pb = e.encode_plane(planes[pl], pws[pl], phs[pl]); b0 += pb; if (pl == 3) aBits = pb; }
      if (m == 0) {
        e.bw->finish();
        if (e.bits != b0 || e.bw->bits != b0) { std::fprintf(stderr, "bit accounting mismatch yuva %s\n", it.id.c_str()); return 2; }
        std::string st = make_qna9(e.bw->bytes, e.bits, 1, w, h); yv[0] = (int)st.size();
        if (!stream_dir.empty()) write_bytes(stream_dir + "/" + it.id + ".qna9-yuva", (const u8*)st.data(), st.size());
      } else yv[m] = (int)(32 + (e.bits + 7) / 8);
      ab[m] = (int)aBits; yb[m] = b0;
    }
    std::fprintf(fo, "%s,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu\n", it.id.c_str(), w, h, qoy4, qoy3, yv[0], yv[1], yv[2], ab[0], ab[1], ab[2], qoi4, rv[0], rv[1], rv[2], rv[3], rv[4], rv[5], rv[6], (unsigned long long)rb[0], (unsigned long long)rb[1], (unsigned long long)rb[2], (unsigned long long)rb[3], (unsigned long long)rb[4], (unsigned long long)rb[5], (unsigned long long)rb[6], (unsigned long long)yb[0], (unsigned long long)yb[1], (unsigned long long)yb[2]);
    std::fprintf(stderr, "[oracle] %s qoy4=%d qoi4=%d yuva_old=%d rgba_old=%d\n", it.id.c_str(), qoy4, qoi4, yv[0], rv[0]);
  }
  std::fclose(fo);
  return 0;
}