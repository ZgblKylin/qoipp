// verify10_codec_independent.hpp - independent QNA9 v2 RGBA10/YUVA10 codec for verify10.
// Written from research/qoi-next/rgba10/FORMAT.md, yuva10/FORMAT.md and review-rate9/REVIEW.md.
// NOTE: actual alpha9 v1 and rgba10 v2 streams store GW8 residuals PIXEL-INTERLEAVED
//       (per pixel k: R-G, G, B-G, A), while the prose of both FORMATs says channel-major.
//       The decoder defaults to the actual-stream (pixel-interleaved) order and can be
//       switched to the literal FORMAT order for the negative/documentation check.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace v10 {
using u8 = uint8_t; using u32 = uint32_t; using u64 = uint64_t;
enum Status { OK = 0, ERR_ARG, ERR_RAW_SIZE, ERR_CAPACITY, ERR_MAGIC, ERR_HEADER_CRC, ERR_VERSION, ERR_HEADER_BYTES, ERR_LAYOUT, ERR_FLAGS, ERR_DIMENSIONS, ERR_TRUNCATED, ERR_TRAILING, ERR_PAYLOAD_CRC, ERR_PADDING, ERR_BITS, ERR_OVERFLOW, ERR_PREFIX, ERR_RUN, ERR_QOI_CODE, ERR_IO, ERR_NESTED, ERR_TAG14_CANONICAL };
inline const char* status_name(int s) {
  switch (s) { case OK: return "OK"; case ERR_ARG: return "ERR_ARG"; case ERR_RAW_SIZE: return "ERR_RAW_SIZE"; case ERR_CAPACITY: return "ERR_CAPACITY"; case ERR_MAGIC: return "ERR_MAGIC"; case ERR_HEADER_CRC: return "ERR_HEADER_CRC"; case ERR_VERSION: return "ERR_VERSION"; case ERR_HEADER_BYTES: return "ERR_HEADER_BYTES"; case ERR_LAYOUT: return "ERR_LAYOUT"; case ERR_FLAGS: return "ERR_FLAGS"; case ERR_DIMENSIONS: return "ERR_DIMENSIONS"; case ERR_TRUNCATED: return "ERR_TRUNCATED"; case ERR_TRAILING: return "ERR_TRAILING"; case ERR_PAYLOAD_CRC: return "ERR_PAYLOAD_CRC"; case ERR_PADDING: return "ERR_PADDING"; case ERR_BITS: return "ERR_BITS"; case ERR_OVERFLOW: return "ERR_OVERFLOW"; case ERR_PREFIX: return "ERR_PREFIX"; case ERR_RUN: return "ERR_RUN"; case ERR_QOI_CODE: return "ERR_QOI_CODE"; case ERR_IO: return "ERR_IO"; case ERR_NESTED: return "ERR_NESTED"; case ERR_TAG14_CANONICAL: return "ERR_TAG14_CANONICAL"; default: return "ERR_UNKNOWN"; }
}

inline u32 crc32_iso(const u8* data, size_t len) { u32 crc = 0xFFFFFFFFu; for (size_t i = 0; i < len; ++i) { crc ^= data[i]; for (int k = 0; k < 8; ++k) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u))); } return ~crc; }

struct BitWriter {
  std::vector<u8> bytes; u64 bits = 0; u64 acc = 0; int nbits = 0;
  inline void put(u64 v, int n) { for (int i = 0; i < n; ++i) { acc |= ((v >> i) & 1ULL) << nbits; ++nbits; if (nbits == 8) { bytes.push_back((u8)acc); acc = 0; nbits = 0; } } bits += (u64)n; }
  void finish() { if (nbits) { bytes.push_back((u8)acc); acc = 0; nbits = 0; } }
};

struct BitReader {
  const u8* d = nullptr; u64 total = 0; u64 pos = 0; bool eof = false;
  void init(const u8* data, u64 nbits) { d = data; total = nbits; pos = 0; eof = false; }
  inline u64 bits(int n) { if (n == 0) return 0; if (eof || pos + (u64)n > total) { eof = true; return 0; } u64 v = 0; for (int i = 0; i < n; ++i) { v |= (u64)((d[(pos + i) >> 3] >> ((pos + i) & 7)) & 1u) << i; } pos += (u64)n; return v; }
};

inline u64 zigzag64(int d) { return d >= 0 ? (u64)(2 * d) : (u64)(-2 * d - 1); }
inline int unzigzag(int u) { return (u & 1) ? -((u >> 1) + 1) : (u >> 1); }
inline int s8diff(int a, int b) { int d = (a - b) & 255; return d >= 128 ? d - 256 : d; }
inline int qhash4(const u8* p) { return (3 * p[0] + 5 * p[1] + 7 * p[2] + 11 * p[3]) & 63; }
inline bool eq4(const u8* a, const u8* b) { return a[0] == b[0] && a[1] == b[1] && a[2] == b[2] && a[3] == b[3]; }
inline bool rgb_eq(const u8* a, const u8* b) { return a[0] == b[0] && a[1] == b[1] && a[2] == b[2]; }

// ============================ RGBA10 (QNA9 v2 layout 0) ============================
struct RgbaStats {
  u64 groups = 0, gw8_groups = 0, run_groups = 0, mask_groups = 0, copy_up_groups = 0, flat_groups = 0, run_codes = 0;
  u64 changed_pixels = 0, raw_tail_pixels = 0;
  u64 qoi_index = 0, qoi_diff = 0, qoi_luma = 0, qoi_rgb = 0, qoi_rgba = 0, qoi_ref17 = 0;
  u64 payload_bits = 0;
};

struct Rgba10Encoder {
  int W = 0, H = 0; BitWriter bw; u64 bits = 0;
  u8 color[64][4]; u8 hint[64]; u8 prev[4]; u8 left[4];
  RgbaStats st;
  struct Tok { u64 v; int n; };
  void init(int w, int h) { W = w; H = h; bits = 0; bw = BitWriter(); std::memset(color, 0, sizeof color); std::memset(hint, 0, sizeof hint); prev[0] = prev[1] = prev[2] = 0; prev[3] = 255; std::memset(left, 0, sizeof left); st = RgbaStats(); }
  inline void put(u64 v, int n) { bits += (u64)n; bw.put(v, n); }
  // choose explicit QOI-family code for a changed pixel; mutates color/prev/hint; returns bits; kind: 0 INDEX,1 DIFF,2 LUMA,3 RGB,4 RGBA,5 REF17
  inline int choose(const u8* p, std::vector<Tok>& toks, int& kind) {
    int slot = qhash4(p);
    int nbits = 0;
    int hk = (3 * p[0] + 5 * p[1] + 7 * p[2]) & 63;
    if (eq4(color[slot], p)) { toks.push_back({(u64)slot, 8}); kind = 0; nbits = 8; }
    else {
      int h = hint[hk];
      if (p[3] != prev[3] && rgb_eq(color[h], p)) {
        toks.push_back({(u64)(0xC0 | (h & 31)), 8}); toks.push_back({(u64)(h >> 5), 1}); toks.push_back({p[3], 8}); kind = 5; nbits = 17;
      } else if (p[3] == prev[3]) {
        int dr = s8diff(p[0], prev[0]), dg = s8diff(p[1], prev[1]), db = s8diff(p[2], prev[2]);
        if (dr >= -2 && dr <= 1 && dg >= -2 && dg <= 1 && db >= -2 && db <= 1) {
          toks.push_back({(u64)(0x40 | ((dr + 2) << 4) | ((dg + 2) << 2) | (db + 2)), 8}); kind = 1; nbits = 8;
        } else {
          int drdg = s8diff(dr, dg), dbdg = s8diff(db, dg);
          if (dg >= -32 && dg <= 31 && drdg >= -8 && drdg <= 7 && dbdg >= -8 && dbdg <= 7) {
            toks.push_back({(u64)(0x80 | (dg + 32)), 8}); toks.push_back({(u64)(((drdg + 8) << 4) | (dbdg + 8)), 8}); kind = 2; nbits = 16;
          } else {
            toks.push_back({0xFE, 8}); toks.push_back({p[0], 8}); toks.push_back({p[1], 8}); toks.push_back({p[2], 8}); kind = 3; nbits = 32;
          }
        }
      } else {
        toks.push_back({0xFF, 8}); toks.push_back({p[0], 8}); toks.push_back({p[1], 8}); toks.push_back({p[2], 8}); toks.push_back({p[3], 8}); kind = 4; nbits = 40;
      }
      std::memcpy(color[slot], p, 4);
    }
    hint[hk] = (u8)((hk + 11 * p[3]) & 63);
    std::memcpy(prev, p, 4);
    return nbits;
  }
  static inline int bitw(int x) { int w = 0; while (x) { ++w; x >>= 1; } return w; }
  static inline void dom(const u8* p, u8* d) { d[0] = (u8)(p[0] - p[1]); d[1] = p[1]; d[2] = (u8)(p[2] - p[1]); d[3] = p[3]; }
  void encode(const u8* raw) {
    std::vector<Tok> toks; toks.reserve(64); int kinds[8];
    const u8* prevRow = nullptr;
    for (int y = 0; y < H; ++y) {
      const u8* row = raw + (size_t)y * W * 4;
      std::memset(left, 0, 4);
      int full = W / 8, rem = W % 8, pendingRun = 0;
      for (int g = 0; g < full; ++g) {
        const u8* gp = row + (size_t)g * 32;
        bool allsame = true; for (int i = 0; i < 8; ++i) if (!eq4(gp + i * 4, prev)) { allsame = false; break; }
        if (allsame) { ++pendingRun; if (pendingRun == 256) { put(1, 2); put(255, 8); pendingRun = 0; ++st.run_codes; st.run_groups += 256; st.groups += 256; st.flat_groups += 256; } dom(gp + 28, left); continue; }
        if (pendingRun) { put(1, 2); put((u64)(pendingRun - 1), 8); ++st.run_codes; st.run_groups += (u64)pendingRun; st.groups += (u64)pendingRun; st.flat_groups += (u64)pendingRun; pendingRun = 0; }
        ++st.groups;
        bool equalUp = (y > 0 && (size_t)W * 4 <= 49152 && std::memcmp(gp, prevRow + (size_t)g * 32, 32) == 0);
        if (equalUp) {
          put(7, 3); ++st.copy_up_groups;
          for (int i = 0; i < 8; ++i) { const u8* p = gp + i * 4; if (!eq4(p, prev)) { std::memcpy(color[qhash4(p)], p, 4); std::memcpy(prev, p, 4); int hk = (3 * p[0] + 5 * p[1] + 7 * p[2]) & 63; hint[hk] = (u8)((hk + 11 * p[3]) & 63); ++st.changed_pixels; } }
        } else {
          toks.clear(); int mask = 0, codeBits = 0, nk = 0;
          for (int i = 0; i < 8; ++i) { const u8* p = gp + i * 4; if (!eq4(p, prev)) { mask |= (1 << i); int kind = 0; codeBits += choose(p, toks, kind); kinds[nk++] = kind; ++st.changed_pixels; } }
          u8 dv[8][4]; for (int i = 0; i < 8; ++i) dom(gp + i * 4, dv[i]);
          int ws[4]; int us[4][8]; int totalW = 0;
          for (int c = 0; c < 4; ++c) { int lv = left[c]; int mx = 0; for (int i = 0; i < 8; ++i) { int d = s8diff(dv[i][c], lv); int u = (int)zigzag64(d); us[c][i] = u; if (u > mx) mx = u; lv = dv[i][c]; } ws[c] = (mx == 0) ? 0 : std::max(2, bitw(mx)); totalW += ws[c]; }
          int gwBits = 13 + 8 * totalW; int maskBits = 11 + codeBits;
          if (gwBits <= maskBits) {
            put(0, 1); for (int c = 0; c < 4; ++c) put((u64)(ws[c] == 0 ? 0 : ws[c] - 1), 3);
            for (int i = 0; i < 8; ++i) for (int c = 0; c < 4; ++c) if (ws[c]) put((u64)us[c][i], ws[c]);
            ++st.gw8_groups;
          } else {
            put(3, 3); put((u64)mask, 8); for (const Tok& t : toks) put(t.v, t.n); ++st.mask_groups;
            for (int j = 0; j < nk; ++j) { switch (kinds[j]) { case 0: ++st.qoi_index; break; case 1: ++st.qoi_diff; break; case 2: ++st.qoi_luma; break; case 3: ++st.qoi_rgb; break; case 4: ++st.qoi_rgba; break; case 5: ++st.qoi_ref17; break; } }
          }
        }
        dom(gp + 28, left);
      }
      if (pendingRun) { put(1, 2); put((u64)(pendingRun - 1), 8); ++st.run_codes; st.run_groups += (u64)pendingRun; st.groups += (u64)pendingRun; st.flat_groups += (u64)pendingRun; pendingRun = 0; }
      for (int x = W - rem; x < W; ++x) {
        const u8* p = row + (size_t)x * 4; ++st.raw_tail_pixels;
        if (eq4(p, prev)) { put(1, 1); } else {
          put(0, 1); toks.clear(); int kind = 0; choose(p, toks, kind); for (const Tok& t : toks) put(t.v, t.n); ++st.changed_pixels;
          switch (kind) { case 0: ++st.qoi_index; break; case 1: ++st.qoi_diff; break; case 2: ++st.qoi_luma; break; case 3: ++st.qoi_rgb; break; case 4: ++st.qoi_rgba; break; case 5: ++st.qoi_ref17; break; }
        }
      }
      prevRow = row;
    }
    bw.finish(); st.payload_bits = bits;
  }
};

struct Rgba10Decoder {
  int W = 0, H = 0; u64 bits_read = 0; RgbaStats st;
  std::vector<u8> out;
  // gw8order: 0 = pixel-interleaved (actual streams), 1 = channel-major (literal FORMAT text)
  int decode(const u8* payload, u64 payload_bits, int gw8order, bool count_stats = true) {
    BitReader r; r.init(payload, payload_bits);
    u8 color[64][4]; std::memset(color, 0, sizeof color);
    u8 prev[4] = {0, 0, 0, 255}; u8 left[4];
    out.assign((size_t)W * H * 4, 0); st = RgbaStats();
    auto read = [&](int n) -> u64 { return r.bits(n); };
    for (int y = 0; y < H; ++y) {
      u8* row = out.data() + (size_t)y * W * 4; std::memset(left, 0, 4);
      int full = W / 8, rem = W % 8; int g = 0;
      while (g < full) {
        int b = (int)read(1); if (r.eof) return ERR_BITS;
        if (b == 0) {
          int ws[4]; for (int c = 0; c < 4; ++c) { int code = (int)read(3); if (r.eof) return ERR_BITS; ws[c] = code == 0 ? 0 : code + 1; }
          int u[4][8];
          if (gw8order == 0) { for (int k = 0; k < 8; ++k) for (int c = 0; c < 4; ++c) { u[c][k] = ws[c] ? (int)read(ws[c]) : 0; if (r.eof) return ERR_BITS; } }
          else { for (int c = 0; c < 4; ++c) for (int k = 0; k < 8; ++k) { u[c][k] = ws[c] ? (int)read(ws[c]) : 0; if (r.eof) return ERR_BITS; } }
          for (int k = 0; k < 8; ++k) {
            for (int c = 0; c < 4; ++c) left[c] = (u8)((left[c] + unzigzag(u[c][k])) & 255);
            u8 p[4] = {(u8)(left[0] + left[1]), left[1], (u8)(left[2] + left[1]), left[3]};
            std::memcpy(row + (size_t)(g * 8 + k) * 4, p, 4);
            if (!eq4(p, prev)) { std::memcpy(color[qhash4(p)], p, 4); std::memcpy(prev, p, 4); if (count_stats) ++st.changed_pixels; }
          }
          if (count_stats) { ++st.gw8_groups; ++st.groups; }
          ++g;
        } else {
          int b2 = (int)read(1); if (r.eof) return ERR_BITS;
          if (b2 == 0) {
            int c = (int)read(8); if (r.eof) return ERR_BITS; int count = c + 1;
            if (count > full - g) return ERR_RUN;
            for (int q = 0; q < count; ++q) for (int i = 0; i < 8; ++i) std::memcpy(row + (size_t)((g + q) * 8 + i) * 4, prev, 4);
            for (int c2 = 0; c2 < 4; ++c2) left[c2] = (c2 == 1) ? prev[1] : (c2 == 3 ? prev[3] : (u8)(prev[c2] - prev[1]));
            if (count_stats) { st.groups += (u64)count; st.run_groups += (u64)count; st.run_codes++; st.flat_groups += (u64)count; }
            g += count;
          } else {
            int b3 = (int)read(1); if (r.eof) return ERR_BITS;
            if (b3 == 0) {
              int mask = (int)read(8); if (r.eof) return ERR_BITS;
              auto read_qoi = [&](u8* v) -> int {
                int b0 = (int)read(8); if (r.eof) return ERR_BITS;
                if (b0 <= 0x3F) { std::memcpy(v, color[b0 & 63], 4); if (count_stats) ++st.qoi_index; }
                else if (b0 <= 0x7F) { int dr = ((b0 >> 4) & 3) - 2, dg = ((b0 >> 2) & 3) - 2, db = (b0 & 3) - 2; v[0] = (u8)(prev[0] + dr); v[1] = (u8)(prev[1] + dg); v[2] = (u8)(prev[2] + db); v[3] = prev[3]; if (count_stats) ++st.qoi_diff; }
                else if (b0 <= 0xBF) { int b1 = (int)read(8); if (r.eof) return ERR_BITS; int dg = (b0 & 63) - 32; int dr = dg + ((b1 >> 4) & 15) - 8; int db = dg + (b1 & 15) - 8; v[0] = (u8)(prev[0] + dr); v[1] = (u8)(prev[1] + dg); v[2] = (u8)(prev[2] + db); v[3] = prev[3]; if (count_stats) ++st.qoi_luma; }
                else if (b0 <= 0xDF) { int hi = (int)read(1); if (r.eof) return ERR_BITS; int a = (int)read(8); if (r.eof) return ERR_BITS; int slot = (b0 & 31) | (hi << 5); v[0] = color[slot][0]; v[1] = color[slot][1]; v[2] = color[slot][2]; v[3] = (u8)a; if (count_stats) ++st.qoi_ref17; }
                else if (b0 == 0xFE) { int rr = (int)read(8), gg = (int)read(8), bb = (int)read(8); if (r.eof) return ERR_BITS; v[0] = (u8)rr; v[1] = (u8)gg; v[2] = (u8)bb; v[3] = prev[3]; if (count_stats) ++st.qoi_rgb; }
                else if (b0 == 0xFF) { int rr = (int)read(8), gg = (int)read(8), bb = (int)read(8), aa = (int)read(8); if (r.eof) return ERR_BITS; v[0] = (u8)rr; v[1] = (u8)gg; v[2] = (u8)bb; v[3] = (u8)aa; if (count_stats) ++st.qoi_rgba; }
                else return ERR_QOI_CODE;
                std::memcpy(color[qhash4(v)], v, 4); std::memcpy(prev, v, 4);
                return OK;
              };
              for (int k = 0; k < 8; ++k) {
                u8* dst = row + (size_t)(g * 8 + k) * 4;
                if ((mask >> k) & 1) { u8 v[4]; int er = read_qoi(v); if (er != OK) return er; std::memcpy(dst, v, 4); if (count_stats) ++st.changed_pixels; }
                else std::memcpy(dst, prev, 4);
              }
              for (int c2 = 0; c2 < 4; ++c2) left[c2] = (c2 == 1) ? prev[1] : (c2 == 3 ? prev[3] : (u8)(prev[c2] - prev[1]));
              if (count_stats) { ++st.mask_groups; ++st.groups; }
              ++g;
            } else {
              if (y == 0 || (size_t)W * 4 > 49152) return ERR_PREFIX;
              const u8* up = row - (size_t)W * 4;
              for (int k = 0; k < 8; ++k) { const u8* src = up + (size_t)(g * 8 + k) * 4; u8* dst = row + (size_t)(g * 8 + k) * 4; std::memcpy(dst, src, 4); if (!eq4(src, prev)) { std::memcpy(color[qhash4(src)], src, 4); std::memcpy(prev, src, 4); if (count_stats) ++st.changed_pixels; } }
              for (int c2 = 0; c2 < 4; ++c2) left[c2] = (c2 == 1) ? prev[1] : (c2 == 3 ? prev[3] : (u8)(prev[c2] - prev[1]));
              if (count_stats) { ++st.copy_up_groups; ++st.groups; }
              ++g;
            }
          }
        }
      }
      for (int x = W - rem; x < W; ++x) {
        u8* dst = row + (size_t)x * 4; int same = (int)read(1); if (r.eof) return ERR_BITS;
        if (same) { std::memcpy(dst, prev, 4); }
        else {
          int b0 = (int)read(8); if (r.eof) return ERR_BITS; u8 v[4];
          if (b0 <= 0x3F) { std::memcpy(v, color[b0 & 63], 4); if (count_stats) ++st.qoi_index; }
          else if (b0 <= 0x7F) { int dr = ((b0 >> 4) & 3) - 2, dg = ((b0 >> 2) & 3) - 2, db = (b0 & 3) - 2; v[0] = (u8)(prev[0] + dr); v[1] = (u8)(prev[1] + dg); v[2] = (u8)(prev[2] + db); v[3] = prev[3]; if (count_stats) ++st.qoi_diff; }
          else if (b0 <= 0xBF) { int b1 = (int)read(8); if (r.eof) return ERR_BITS; int dg = (b0 & 63) - 32; int dr = dg + ((b1 >> 4) & 15) - 8; int db = dg + (b1 & 15) - 8; v[0] = (u8)(prev[0] + dr); v[1] = (u8)(prev[1] + dg); v[2] = (u8)(prev[2] + db); v[3] = prev[3]; if (count_stats) ++st.qoi_luma; }
          else if (b0 <= 0xDF) { int hi = (int)read(1); if (r.eof) return ERR_BITS; int a = (int)read(8); if (r.eof) return ERR_BITS; int slot = (b0 & 31) | (hi << 5); v[0] = color[slot][0]; v[1] = color[slot][1]; v[2] = color[slot][2]; v[3] = (u8)a; if (count_stats) ++st.qoi_ref17; }
          else if (b0 == 0xFE) { int rr = (int)read(8), gg = (int)read(8), bb = (int)read(8); if (r.eof) return ERR_BITS; v[0] = (u8)rr; v[1] = (u8)gg; v[2] = (u8)bb; v[3] = prev[3]; if (count_stats) ++st.qoi_rgb; }
          else if (b0 == 0xFF) { int rr = (int)read(8), gg = (int)read(8), bb = (int)read(8), aa = (int)read(8); if (r.eof) return ERR_BITS; v[0] = (u8)rr; v[1] = (u8)gg; v[2] = (u8)bb; v[3] = (u8)aa; if (count_stats) ++st.qoi_rgba; }
          else return ERR_QOI_CODE;
          std::memcpy(dst, v, 4); std::memcpy(color[qhash4(v)], v, 4); std::memcpy(prev, v, 4); if (count_stats) ++st.changed_pixels;
        }
        if (count_stats) ++st.raw_tail_pixels;
      }
    }
    bits_read = r.pos;
    if (r.eof || r.pos != payload_bits) return ERR_BITS;
    if (count_stats) st.payload_bits = payload_bits;
    return OK;
  }
};

// ============================ YUVA10 (QNA9 v2 layout 1 flags 7) ============================
struct YuvStats {
  u64 plane_bits[4] = {0,0,0,0};
  u64 row_flags = 0, row_copied_rows = 0, full_blocks = 0, tail_blocks = 0, tail_samples = 0;
  u64 left_blocks = 0, up_blocks = 0, zero_run_blocks = 0, tag14_blocks = 0;
  u64 run_short_tags = 0, run_long_tokens = 0, run_tokens256 = 0, run_segments = 0, max_run_blocks = 0;
  u64 tail_left_blocks = 0, tail_up_blocks = 0;
};

struct Yuva10Encoder {
  BitWriter bw; u64 bits = 0; YuvStats st;
  struct Plan { int kind; int k; int w; int payload; };
  static inline int width_for(int m) { if (m == 0) return 0; if (m < 4) return 2; if (m < 8) return 3; if (m < 16) return 4; if (m < 32) return 5; if (m < 64) return 6; if (m < 128) return 7; return 8; }
  static inline int s8(int d) { d &= 255; return d >= 128 ? d - 256 : d; }
  inline void put(u64 v, int n) { bits += (u64)n; bw.put(v, n); }
  Plan best_plan(const u8* u, int n) const {
    int m = 0; for (int i = 0; i < n; ++i) m |= u[i];
    int w = width_for(m); Plan best{0, 0, w, n * w};
    for (int k = 0; k <= 5; ++k) { int cost = 0; for (int i = 0; i < n; ++i) cost += (int)(u[i] >> k) + 1 + k; if (cost < best.payload) best = {1, k, 0, cost}; }
    { int cost = 0; for (int i = 0; i < n; ++i) cost += (u[i] < 4) ? ((int)u[i] + 1) : 12; if (cost < best.payload) best = {2, 0, 0, cost}; }
    return best;
  }
  int gh_bits(const u8* u, int n) const { return 4 + best_plan(u, n).payload; }
  void gh_emit(const u8* u, int n) {
    Plan p = best_plan(u, n);
    if (p.kind == 0) { put((u64)(p.w == 0 ? 0 : p.w - 1), 4); if (p.w) for (int i = 0; i < n; ++i) put(u[i], p.w); }
    else if (p.kind == 1) { put((u64)(8 + p.k), 4); for (int i = 0; i < n; ++i) { int q = (int)(u[i] >> p.k); for (int z = 0; z < q; ++z) put(0, 1); put(1, 1); if (p.k) put((u64)(u[i] & ((1 << p.k) - 1)), p.k); } }
    else { ++st.tag14_blocks; put(14, 4); for (int i = 0; i < n; ++i) { if (u[i] < 4) { for (int z = 0; z < u[i]; ++z) put(0, 1); put(1, 1); } else { put(0, 4); put(u[i], 8); } } }
  }
  static inline void make_uleft(const u8* s, int x, u8* u, int n) { int pv = (x == 0) ? 0 : s[x - 1]; for (int i = 0; i < n; ++i) { int d = s8((int)s[x + i] - pv); u[i] = (u8)zigzag64(d); pv = s[x + i]; } }
  static inline void make_uup(const u8* s, const u8* above, int x, u8* u, int n) { for (int i = 0; i < n; ++i) { int d = s8((int)s[x + i] - (int)above[x + i]); u[i] = (u8)zigzag64(d); } }
  void flush_run(int& pending) {
    if (pending == 0) return;
    ++st.run_segments; if ((u64)pending > st.max_run_blocks) st.max_run_blocks = (u64)pending;
    while (pending >= 256) { put(15, 4); put(0, 1); put(255, 8); pending -= 256; ++st.run_long_tokens; ++st.run_tokens256; st.zero_run_blocks += 256; }
    int r = pending;
    if (r >= 4) { put(15, 4); put(0, 1); put((u64)(r - 1), 8); ++st.run_long_tokens; st.zero_run_blocks += (u64)r; }
    else if (r >= 1) { for (int i = 0; i < r; ++i) put(0, 4); st.run_short_tags += (u64)r; st.zero_run_blocks += (u64)r; }
    pending = 0;
  }
  u64 encode_plane(const u8* raw, int pw, int ph) {
    std::vector<u8> prevRow((size_t)pw, 0); u8 uL[16], uU[16];
    u64 start = bits;
    for (int y = 0; y < ph; ++y) {
      const u8* s = raw + (size_t)y * pw;
      if (y > 0) {
        ++st.row_flags;
        bool same = std::memcmp(s, prevRow.data(), (size_t)pw) == 0;
        put(same ? 1 : 0, 1);
        if (same) { ++st.row_copied_rows; std::memcpy(prevRow.data(), s, (size_t)pw); continue; }
      }
      int pending = 0; int full = pw / 16; int rem = pw % 16;
      for (int b = 0; b < full; ++b) {
        int x = b * 16; make_uleft(s, x, uL, 16); ++st.full_blocks;
        bool allzero = true; for (int i = 0; i < 16; ++i) if (uL[i]) { allzero = false; break; }
        if (allzero) { ++pending; continue; }
        flush_run(pending);
        int pl = gh_bits(uL, 16); bool useUp = false;
        if (y > 0) { make_uup(s, prevRow.data(), x, uU, 16); int pu = 5 + gh_bits(uU, 16); if (pu < pl) useUp = true; }
        if (useUp) { ++st.up_blocks; put(15, 4); put(1, 1); gh_emit(uU, 16); } else { ++st.left_blocks; gh_emit(uL, 16); }
      }
      flush_run(pending);
      if (rem > 0) {
        ++st.tail_blocks; st.tail_samples += (u64)rem;
        int x = full * 16;
        make_uleft(s, x, uL, rem); int pl = gh_bits(uL, rem); bool useUp = false;
        if (y > 0) { make_uup(s, prevRow.data(), x, uU, rem); int pu = 5 + gh_bits(uU, rem); if (pu < pl) useUp = true; }
        if (useUp) { ++st.tail_up_blocks; put(15, 4); put(1, 1); gh_emit(uU, rem); } else { ++st.tail_left_blocks; gh_emit(uL, rem); }
      }
      std::memcpy(prevRow.data(), s, (size_t)pw);
    }
    return bits - start;
  }
  void encode(const u8* raw, int W, int H) {
    int cw = (W + 1) / 2, ch = (H + 1) / 2; size_t px = (size_t)W * H, cn = (size_t)cw * ch;
    const u8* planes[4] = {raw, raw + px, raw + px + cn, raw + px + 2 * cn};
    int pws[4] = {W, cw, cw, W}, phs[4] = {H, ch, ch, H};
    for (int p = 0; p < 4; ++p) st.plane_bits[p] = encode_plane(planes[p], pws[p], phs[p]);
    bw.finish();
  }
};

struct Yuva10Decoder {
  int W = 0, H = 0; u64 bits_read = 0; YuvStats st; std::vector<u8> out;
  int decode(const u8* payload, u64 payload_bits, bool count_stats = true) {
    BitReader r; r.init(payload, payload_bits);
    int cw = (W + 1) / 2, ch = (H + 1) / 2; size_t px = (size_t)W * H, cn = (size_t)cw * ch;
    out.assign(px * 2 + cn * 2, 0);
    u8* planes[4] = {out.data(), out.data() + px, out.data() + px + cn, out.data() + px + 2 * cn};
    int pws[4] = {W, cw, cw, W}, phs[4] = {H, ch, ch, H};
    st = YuvStats();
    for (int p = 0; p < 4; ++p) {
      int pw = pws[p], ph = phs[p]; u8* base = planes[p];
      std::vector<u8> prevRow((size_t)pw, 0);
      u64 pstart = r.pos;
      for (int y = 0; y < ph; ++y) {
        u8* cur = base + (size_t)y * pw;
        bool copied = false;
        if (y > 0) {
          int cr = (int)r.bits(1); if (r.eof) return ERR_BITS;
          if (count_stats) ++st.row_flags;
          if (cr == 1) { std::memcpy(cur, prevRow.data(), (size_t)pw); copied = true; if (count_stats) ++st.row_copied_rows; }
        }
        if (copied) continue;
        if (count_stats) st.full_blocks += (u64)(pw / 16);
        int x = 0;
        auto decode_gh = [&](int tag, int n, bool up) -> int {
          u8 vals[16];
          if (tag <= 7) { static const int ws[8] = {0, 2, 3, 4, 5, 6, 7, 8}; int w = ws[tag]; for (int i = 0; i < n; ++i) { vals[i] = w ? (u8)r.bits(w) : 0; if (r.eof) return ERR_BITS; } }
          else if (tag <= 13) { int k = tag - 8; for (int i = 0; i < n; ++i) { int q = 0; while (true) { int b = (int)r.bits(1); if (r.eof) return ERR_BITS; if (b) break; ++q; if (q > 255) return ERR_BITS; } u64 low = k ? r.bits(k) : 0; if (r.eof) return ERR_BITS; u64 u = ((u64)q << k) | low; if (u > 255) return ERR_BITS; vals[i] = (u8)u; } }
          else if (tag == 14) {
            for (int i = 0; i < n; ++i) { int zeros = 0; int found = 0; for (int b = 0; b < 4; ++b) { int bit = (int)r.bits(1); if (r.eof) return ERR_BITS; if (bit) { found = 1; break; } ++zeros; } if (found) { vals[i] = (u8)zeros; } else { u64 u = r.bits(8); if (r.eof) return ERR_BITS; if (u < 4) return ERR_TAG14_CANONICAL; vals[i] = (u8)u; } }
            if (count_stats) ++st.tag14_blocks;
          } else return ERR_NESTED;
          if (up) { for (int i = 0; i < n; ++i) cur[x + i] = (u8)(prevRow[(size_t)x + i] + unzigzag(vals[i])); }
          else { int pv = (x == 0) ? 0 : cur[x - 1]; for (int i = 0; i < n; ++i) { int v = (pv + unzigzag(vals[i])) & 255; cur[x + i] = (u8)v; pv = v; } }
          return OK;
        };
        while (x + 16 <= pw) {
          int tag = (int)r.bits(4); if (r.eof) return ERR_BITS;
          if (tag == 15) {
            int ext = (int)r.bits(1); if (r.eof) return ERR_BITS;
            if (ext == 0) {
              int c = (int)r.bits(8); if (r.eof) return ERR_BITS; int count = c + 1; int remain = (pw - x) / 16;
              if (count > remain) return ERR_RUN;
              int val = (x == 0) ? 0 : cur[x - 1];
              for (int q = 0; q < count; ++q) std::memset(cur + x + q * 16, val, 16);
              if (count_stats) { st.zero_run_blocks += (u64)count; if (count == 256) { st.run_tokens256++; st.run_long_tokens++; } else if (count >= 4) st.run_long_tokens++; else st.run_short_tags += (u64)count; }
              x += count * 16; continue;
            }
            if (y == 0) return ERR_PREFIX;
            int btag = (int)r.bits(4); if (r.eof) return ERR_BITS;
            if (btag == 15) return ERR_NESTED;
            if (count_stats) ++st.up_blocks;
            int er = decode_gh(btag, 16, true); if (er != OK) return er; x += 16; continue;
          }
          if (count_stats) ++st.left_blocks;
          int er = decode_gh(tag, 16, false); if (er != OK) return er; x += 16;
        }
        if (x < pw) {
          int n = pw - x; int tag = (int)r.bits(4); if (r.eof) return ERR_BITS;
          if (count_stats) { ++st.tail_blocks; st.tail_samples += (u64)n; }
          if (tag == 15) {
            int ext = (int)r.bits(1); if (r.eof) return ERR_BITS;
            if (ext == 0) return ERR_RUN;
            if (y == 0) return ERR_PREFIX;
            int btag = (int)r.bits(4); if (r.eof) return ERR_BITS; if (btag == 15) return ERR_NESTED;
            if (count_stats) ++st.up_blocks;
            int er = decode_gh(btag, n, true); if (er != OK) return er;
          } else {
            if (count_stats) ++st.left_blocks;
            int er = decode_gh(tag, n, false); if (er != OK) return er;
          }
        }
        std::memcpy(prevRow.data(), cur, (size_t)pw);
      }
      if (count_stats) { st.plane_bits[p] = r.pos - pstart; }
    }
    bits_read = r.pos;
    if (r.eof || r.pos != payload_bits) return ERR_BITS;
    return OK;
  }
};

// ------------------------- container helpers (QNA9 v2 common) -------------------------
struct StreamInfo { int W = 0, H = 0, layout = 0, flags = 0; u64 payload_bits = 0; const u8* payload = nullptr; size_t payload_bytes = 0; };
inline int parse_qna9_v2(const u8* data, size_t n, int expect_layout, int expect_flags, StreamInfo* si) {
  if (n < 4) return ERR_TRUNCATED;
  if (data[0] != 'Q' || data[1] != 'N' || data[2] != 'A' || data[3] != '9') return ERR_MAGIC;
  if (n < 20) return ERR_TRUNCATED;
  u32 hcrc = (u32)data[16] | ((u32)data[17] << 8) | ((u32)data[18] << 16) | ((u32)data[19] << 24);
  if (crc32_iso(data, 16) != hcrc) return ERR_HEADER_CRC;
  if (data[4] != 2) return ERR_VERSION;
  if (data[7] != 20) return ERR_HEADER_BYTES;
  if (data[5] != (u8)expect_layout) return ERR_LAYOUT;
  if (data[6] != (u8)expect_flags) return ERR_FLAGS;
  u32 w = (u32)data[8] | ((u32)data[9] << 8) | ((u32)data[10] << 16) | ((u32)data[11] << 24);
  u32 h = (u32)data[12] | ((u32)data[13] << 8) | ((u32)data[14] << 16) | ((u32)data[15] << 24);
  if (w == 0 || h == 0 || w > (1u << 24) || h > (1u << 24)) return ERR_DIMENSIONS;
  if (n < 32) return ERR_TRUNCATED;
  u64 pb = 0; for (int i = 0; i < 8; ++i) pb |= (u64)data[n - 12 + i] << (8 * i);
  u32 pcrc = (u32)data[n - 4] | ((u32)data[n - 3] << 8) | ((u32)data[n - 2] << 16) | ((u32)data[n - 1] << 24);
  if (pb > (u64)-1 - 7) return ERR_OVERFLOW;
  u64 need = 20 + (pb + 7) / 8 + 12;
  if ((u64)n > need) return ERR_TRAILING;
  if ((u64)n < need) return ERR_TRUNCATED;
  size_t pbytes = (size_t)((pb + 7) / 8);
  if (crc32_iso(data + 20, pbytes) != pcrc) return ERR_PAYLOAD_CRC;
  int rembits = (int)(pb & 7);
  if (rembits && (data[20 + pbytes - 1] >> rembits) != 0) return ERR_PADDING;
  si->W = (int)w; si->H = (int)h; si->layout = data[5]; si->flags = data[6]; si->payload_bits = pb; si->payload = data + 20; si->payload_bytes = pbytes;
  return OK;
}

inline void build_qna9_v2(std::vector<u8>& out, int layout, int flags, int W, int H, const std::vector<u8>& payload, u64 payload_bits) {
  out.clear(); out.resize(20);
  out[0] = 'Q'; out[1] = 'N'; out[2] = 'A'; out[3] = '9'; out[4] = 2; out[5] = (u8)layout; out[6] = (u8)flags; out[7] = 20;
  for (int i = 0; i < 4; ++i) { out[8 + i] = (u8)((u32)W >> (8 * i)); out[12 + i] = (u8)((u32)H >> (8 * i)); }
  u32 hc = crc32_iso(out.data(), 16); for (int i = 0; i < 4; ++i) out[16 + i] = (u8)(hc >> (8 * i));
  out.insert(out.end(), payload.begin(), payload.end());
  for (int i = 0; i < 8; ++i) out.push_back((u8)(payload_bits >> (8 * i)));
  u32 pc = crc32_iso(payload.data(), payload.size()); for (int i = 0; i < 4; ++i) out.push_back((u8)(pc >> (8 * i)));
}

} // namespace v10