// Independent W8/GW8 reference encoder/decoder for task-34 verification.
// Implemented from research/qoi-next/rate8/FORMAT.md only (no codec calls or code).
#ifndef RATE8_INDEPENDENT_HPP
#define RATE8_INDEPENDENT_HPP
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace rate8indep {

static const uint32_t kHeaderBytes = 32;
static const uint8_t kMagic[4] = {0x51, 0x4E, 0x52, 0x38};

struct Stats {
  uint64_t payload_bits = 0;
  uint64_t blocks = 0;
  uint64_t raw_tail = 0;
  uint64_t hist[9] = {0,0,0,0,0,0,0,0,0}; // indexed by width w (0,2..8)
};

struct Info {
  uint8_t version=0, layout=0, flags=0, header_bytes=0;
  uint32_t width=0, height=0;
  uint64_t payload_bits=0, payload_bytes=0, consumed_bits=0;
  uint32_t payload_crc32=0, header_crc32=0;
  uint64_t blocks=0, raw_tail=0;
  uint64_t hist[9] = {0,0,0,0,0,0,0,0,0};
};

inline uint32_t crc32_ieee(const uint8_t* data, size_t n) {
  static uint32_t table[256]; static bool ready = false;
  if (!ready) {
    for (uint32_t i = 0; i < 256; ++i) {
      uint32_t c = i;
      for (int k = 0; k < 8; ++k) c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
      table[i] = c;
    }
    ready = true;
  }
  uint32_t c = 0xFFFFFFFFu;
  for (size_t i = 0; i < n; ++i) c = table[(c ^ data[i]) & 0xFFu] ^ (c >> 8);
  return c ^ 0xFFFFFFFFu;
}

inline void put32(uint8_t* p, uint32_t v) { p[0]=(uint8_t)v; p[1]=(uint8_t)(v>>8); p[2]=(uint8_t)(v>>16); p[3]=(uint8_t)(v>>24); }
inline void put64(uint8_t* p, uint64_t v) { for (int i=0;i<8;++i) p[i]=(uint8_t)(v>>(8*i)); }
inline uint32_t get32(const uint8_t* p) { return (uint32_t)p[0] | ((uint32_t)p[1]<<8) | ((uint32_t)p[2]<<16) | ((uint32_t)p[3]<<24); }
inline uint64_t get64(const uint8_t* p) { uint64_t v=0; for (int i=0;i<8;++i) v |= (uint64_t)p[i]<<(8*i); return v; }

struct BitWriter {
  std::vector<uint8_t> bytes;
  uint64_t acc=0; int have=0; uint64_t bits=0;
  void write(uint32_t v, int n) {
    acc |= ((uint64_t)v & (n==32?0xFFFFFFFFull:((1ull<<n)-1ull))) << have;
    have += n; bits += (uint64_t)n;
    while (have >= 8) { bytes.push_back((uint8_t)(acc & 0xFF)); acc >>= 8; have -= 8; }
  }
  void finish() { if (have > 0) { bytes.push_back((uint8_t)(acc & 0xFF)); acc = 0; have = 0; } }
};

struct BitReader {
  const uint8_t* p=nullptr; uint64_t payload_bits=0; uint64_t next_byte=0; uint64_t buf=0; int have=0; uint64_t consumed=0;
  bool read(int n, uint32_t& v) {
    if (consumed + (uint64_t)n > payload_bits) return false;
    while (have < n) {
      if (next_byte * 8 >= payload_bits && have < n) { /* only padding remains: an actual payload read is invalid */ }
      buf |= (uint64_t)p[next_byte++] << have; have += 8;
    }
    v = (uint32_t)(buf & ((1ull << n) - 1ull));
    buf >>= n; have -= n; consumed += (uint64_t)n;
    return true;
  }
};

struct Plane {
  size_t base; size_t row_stride; size_t step; int sub; uint32_t width; uint32_t height;
};

inline void make_planes(uint8_t layout, uint32_t w, uint32_t h, Plane pl[3]) {
  uint64_t p = (uint64_t)w * h;
  uint64_t cw = ((uint64_t)w + 1) / 2, ch = ((uint64_t)h + 1) / 2;
  if (layout == 0) {
    for (int c=0;c<3;++c) pl[c] = { (size_t)c, (size_t)w * 3, 3, 0, w, h };
  } else if (layout == 1) {
    pl[0] = { 0, (size_t)w, 1, 0, w, h };
    pl[1] = { (size_t)p, (size_t)cw, 1, 0, (uint32_t)cw, (uint32_t)ch };
    pl[2] = { (size_t)(p + cw * ch), (size_t)cw, 1, 0, (uint32_t)cw, (uint32_t)ch };
  } else {
    pl[0] = { 0, (size_t)w, 1, 0, w, h };
    pl[1] = { (size_t)p, (size_t)(2 * cw), 2, 0, (uint32_t)cw, (uint32_t)ch };
    pl[2] = { (size_t)(p + 1), (size_t)(2 * cw), 2, 0, (uint32_t)cw, (uint32_t)ch };
  }
}

inline int sample(const Plane& pl, const uint8_t* raw, uint32_t y, uint32_t x, bool green) {
  size_t off = pl.base + (size_t)y * pl.row_stride + (size_t)x * pl.step;
  int val = raw[off];
  if (green) {
    if (pl.sub > 0) val -= raw[off + 1];
    else if (pl.sub < 0) val -= raw[off - 1];
  }
  return val & 255;
}

inline void store(Plane& pl, uint8_t* raw, uint32_t y, uint32_t x, int val) {
  size_t off = pl.base + (size_t)y * pl.row_stride + (size_t)x * pl.step;
  raw[off] = (uint8_t)(val & 255);
}

inline int width_from_mask(uint32_t m) {
  if (m == 0) return 0;
  if (m < 4) return 2;
  if (m < 8) return 3;
  if (m < 16) return 4;
  if (m < 32) return 5;
  if (m < 64) return 6;
  if (m < 128) return 7;
  return 8;
}

// Independent reference encoder per FORMAT.md.
inline std::vector<uint8_t> encode(uint8_t layout, uint32_t w, uint32_t h, bool green, const std::vector<uint8_t>& raw, Stats& st) {
  st = Stats{};
  uint64_t p = (uint64_t)w * h;
  uint64_t cw = ((uint64_t)w + 1) / 2, ch = ((uint64_t)h + 1) / 2;
  uint64_t need_raw = layout == 0 ? p * 3 : p + 2 * cw * ch;
  if (raw.size() != need_raw) { std::fprintf(stderr, "indep encode: raw size\n"); std::abort(); }
  Plane pl[3]; make_planes(layout, w, h, pl);
  // FORMAT.md: on RGB24, green_transform makes sub = +1 for R and -1 for B.
  if (green && layout == 0) { pl[0].sub = +1; pl[2].sub = -1; }
  BitWriter bw;
  for (int pi = 0; pi < 3; ++pi) {
    const Plane& q = pl[pi];
    for (uint32_t y = 0; y < q.height; ++y) {
      int prev = 0; uint32_t x = 0;
      for (; x + 8 <= q.width; x += 8) {
        uint32_t u[8]; uint32_t m = 0;
        for (int k = 0; k < 8; ++k) {
          int val = sample(q, raw.data(), y, x + (uint32_t)k, green);
          int d = (int)(int8_t)(uint8_t)(val - prev); prev = val;
          u[k] = d < 0 ? (uint32_t)(-2 * d - 1) : (uint32_t)(2 * d);
          m |= u[k];
        }
        int width = width_from_mask(m);
        uint32_t tag = width == 0 ? 0u : (uint32_t)(width - 1);
        bw.write(tag, 3);
        for (int k = 0; k < 8 && width > 0; ++k) bw.write(u[k], width);
        st.hist[width]++; st.blocks++;
      }
      for (; x < q.width; ++x) {
        int val = sample(q, raw.data(), y, x, green);
        bw.write((uint32_t)val, 8); st.raw_tail++;
      }
    }
  }
  bw.finish();
  st.payload_bits = bw.bits;
  size_t pb = bw.bytes.size();
  std::vector<uint8_t> out(kHeaderBytes + pb, 0);
  std::memcpy(out.data(), kMagic, 4);
  out[4] = 1; out[5] = layout; out[6] = (uint8_t)(1u | (green ? 2u : 0u)); out[7] = 32;
  put32(out.data() + 8, w); put32(out.data() + 12, h); put64(out.data() + 16, st.payload_bits);
  if (pb) std::memcpy(out.data() + kHeaderBytes, bw.bytes.data(), pb);
  put32(out.data() + 24, crc32_ieee(out.data() + kHeaderBytes, pb));
  put32(out.data() + 28, crc32_ieee(out.data(), 28));
  return out;
}

// Independent strict decoder per FORMAT.md. Returns empty error on success.
inline bool decode(const std::vector<uint8_t>& s, std::vector<uint8_t>& raw, Info& inf, std::string& err) {
  inf = Info{}; err.clear();
  if (s.size() < 4) { err = "ERR_TRUNCATED"; return false; }
  if (std::memcmp(s.data(), kMagic, 4) != 0) { err = "ERR_MAGIC"; return false; }
  if (s.size() < 32) { err = "ERR_TRUNCATED"; return false; }
  if (crc32_ieee(s.data(), 28) != get32(s.data() + 28)) { err = "ERR_HEADER_CRC"; return false; }
  inf.version = s[4]; inf.layout = s[5]; inf.flags = s[6]; inf.header_bytes = s[7];
  if (inf.version != 1) { err = "ERR_VERSION"; return false; }
  if (inf.header_bytes != 32) { err = "ERR_HEADER_BYTES"; return false; }
  if (inf.layout > 2) { err = "ERR_LAYOUT"; return false; }
  if ((inf.flags & ~0x03u) != 0 || (inf.flags & 1u) == 0) { err = "ERR_FLAGS"; return false; }
  if ((inf.flags & 2u) && inf.layout != 0) { err = "ERR_FLAGS"; return false; }
  inf.width = get32(s.data() + 8); inf.height = get32(s.data() + 12);
  if (inf.width == 0 || inf.height == 0 || inf.width > (1u << 24) || inf.height > (1u << 24)) { err = "ERR_DIMENSIONS"; return false; }
  inf.payload_bits = get64(s.data() + 16);
  if (inf.payload_bits > UINT64_MAX - 7) { err = "ERR_OVERFLOW"; return false; }
  inf.payload_bytes = (inf.payload_bits + 7) / 8;
  if (inf.payload_bytes > (uint64_t)SIZE_MAX - 32) { err = "ERR_OVERFLOW"; return false; }
  uint64_t need_stream = 32 + inf.payload_bytes;
  if ((uint64_t)s.size() < need_stream) { err = "ERR_TRUNCATED"; return false; }
  if ((uint64_t)s.size() > need_stream) { err = "ERR_TRAILING"; return false; }
  inf.payload_crc32 = get32(s.data() + 24); inf.header_crc32 = get32(s.data() + 28);
  if (crc32_ieee(s.data() + 32, (size_t)inf.payload_bytes) != inf.payload_crc32) { err = "ERR_PAYLOAD_CRC"; return false; }
  if (inf.payload_bits % 8 != 0) {
    uint8_t mask = (uint8_t)(0xFFu << (inf.payload_bits % 8));
    if (s[32 + inf.payload_bytes - 1] & mask) { err = "ERR_PADDING"; return false; }
  }
  uint64_t p = (uint64_t)inf.width * inf.height;
  uint64_t cw = ((uint64_t)inf.width + 1) / 2, ch = ((uint64_t)inf.height + 1) / 2;
  uint64_t need_raw = inf.layout == 0 ? p * 3 : p + 2 * cw * ch;
  if (need_raw > (uint64_t)SIZE_MAX) { err = "ERR_OVERFLOW"; return false; }
  raw.assign((size_t)need_raw, 0);
  Plane pl[3]; make_planes(inf.layout, inf.width, inf.height, pl);
  bool green = (inf.flags & 2u) != 0;
  BitReader br{s.data() + 32, inf.payload_bits, 0, 0, 0, 0};
  bool bad = false;
  for (int pi = 0; pi < 3 && !bad; ++pi) {
    Plane& q = pl[pi];
    for (uint32_t y = 0; y < q.height && !bad; ++y) {
      int prev = 0; uint32_t x = 0;
      for (; x + 8 <= q.width; x += 8) {
        uint32_t tag = 0;
        if (!br.read(3, tag)) { bad = true; break; }
        int width = tag == 0 ? 0 : (int)tag + 1;
        uint32_t u[8] = {0,0,0,0,0,0,0,0};
        for (int k = 0; k < 8; ++k) {
          if (width > 0 && !br.read(width, u[k])) { bad = true; break; }
          int d;
          if (u[k] & 1u) d = -(int)((u[k] + 1) >> 1); else d = (int)(u[k] >> 1);
          int val = (prev + d) & 255; prev = val;
          store(q, raw.data(), y, x + (uint32_t)k, val);
          // for RGB, planes are written into their own transformed-domain byte slot; inverse applied later
          (void)green;
        }
        if (bad) break;
        inf.hist[width]++; inf.blocks++;
      }
      if (bad) break;
      for (; x < q.width; ++x) {
        uint32_t val = 0;
        if (!br.read(8, val)) { bad = true; break; }
        prev = (int)val;
        store(q, raw.data(), y, x, (int)val);
        inf.raw_tail++;
      }
    }
  }
  if (bad) { err = "ERR_BITS"; return false; }
  inf.consumed_bits = br.consumed;
  if (br.consumed != inf.payload_bits) { err = "ERR_BITS"; return false; }
  if (green) {
    for (size_t px = 0; px < raw.size(); px += 3) {
      int g = raw[px + 1];
      raw[px] = (uint8_t)((raw[px] + g) & 255);
      raw[px + 2] = (uint8_t)((raw[px + 2] + g) & 255);
    }
  }
  return true;
}

} // namespace rate8indep
#endif
