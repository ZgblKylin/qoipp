// YUV8 research codec: complete lossless I420 GH16 + in-row zero RUN + block-level UP.
// Scalar, single-pass encoder with bounded row buffers; no prescan, no backfill.
// This is a research container, not a QOI/QOY interoperable file format.
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace yuv8 {

inline constexpr uint8_t kMagic[4] = {'Q', 'N', 'Y', '8'};
inline constexpr uint8_t kVersion = 1;
inline constexpr uint8_t kLayoutI420 = 0;
inline constexpr size_t kHeaderBytes = 20;
inline constexpr size_t kTailBytes = 12;
inline constexpr size_t kOverheadBytes = kHeaderBytes + kTailBytes;
inline constexpr int kWidths[8] = {0, 2, 3, 4, 5, 6, 7, 8};
inline constexpr uint32_t kMaxPayloadBits = 0xFFFFFFFFu;
inline constexpr uint64_t kMaxStreamBytes = 0xFFFFFFFFull;

struct CodecError : public std::runtime_error {
  std::string code;
  explicit CodecError(std::string c, const std::string& detail = {})
      : std::runtime_error(detail.empty() ? c : c + ": " + detail), code(std::move(c)) {}
};

struct CodecLimits {
  // Decoder/encoder protect row allocations and u32 header fields with these limits.
  uint32_t max_dimension = 65536;
  uint64_t max_raw_bytes = 256ull << 20;
};

struct Geometry {
  uint32_t width = 0, height = 0;
  uint32_t cw = 0, ch = 0;
  uint64_t raw_bytes = 0;
};

inline Geometry checkedGeometry(uint32_t width, uint32_t height, const CodecLimits& limits) {
  if (width == 0 || height == 0) throw CodecError("bad_dimensions");
  if (width > limits.max_dimension || height > limits.max_dimension)
    throw CodecError("dimension_limit");
  const uint64_t w = width, h = height;
  const uint64_t cw = (w + 1) / 2, ch = (h + 1) / 2;
  const uint64_t raw = w * h + 2 * cw * ch;
  if (raw > limits.max_raw_bytes) throw CodecError("capacity_exceeded");
  if (raw > 0xFFFFFFFFull) throw CodecError("size_overflow");
  Geometry g;
  g.width = width; g.height = height; g.cw = (uint32_t)cw; g.ch = (uint32_t)ch; g.raw_bytes = raw;
  return g;
}

inline uint32_t rd32(const uint8_t* p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
inline void wr32(uint8_t* p, uint32_t v) {
  p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}

inline int widthOf(int v) {
  return v == 0 ? 0 : v < 4 ? 2 : v < 8 ? 3 : v < 16 ? 4 : v < 32 ? 5
       : v < 64 ? 6 : v < 128 ? 7 : 8;
}
inline int tagOfWidth(int width) {
  for (int i = 0; i < 8; ++i) if (kWidths[i] == width) return i;
  throw CodecError("bad_width");
}
inline int zigzagRaw(int diff) {
  int d = diff & 0xFF;
  if (d >= 128) d -= 256;
  return d >= 0 ? 2 * d : -2 * d - 1;
}
inline int unzigzag(uint32_t u) {
  return (int)(u >> 1) ^ -(int)(u & 1u);
}

struct Crc32 {
  uint32_t state = 0xFFFFFFFFu;
  static const std::array<uint32_t, 256>& table() {
    static const std::array<uint32_t, 256> t = [] {
      std::array<uint32_t, 256> a{};
      for (uint32_t i = 0; i < 256; ++i) {
        uint32_t c = i;
        for (int k = 0; k < 8; ++k) c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
        a[i] = c;
      }
      return a;
    }();
    return t;
  }
  inline void update(const uint8_t* p, size_t n) {
    const auto& t = table();
    uint32_t c = state;
    for (size_t i = 0; i < n; ++i) c = t[(c ^ p[i]) & 0xFFu] ^ (c >> 8);
    state = c;
  }
  inline uint32_t digest() const { return state ^ 0xFFFFFFFFu; }
};
inline uint32_t crc32Bytes(const uint8_t* p, size_t n) {
  Crc32 c; c.update(p, n); return c.digest();
}

struct ByteSink {
  virtual ~ByteSink() = default;
  // Append-only contract: there is deliberately no seek or overwrite operation.
  virtual void write(const uint8_t* data, size_t n) = 0;
};

struct RowSource {
  virtual ~RowSource() = default;
  // Sequential contract: each call yields the next row of Y, then U, then V.
  virtual void read(uint8_t* dst, size_t len) = 0;
};

struct EncodeObserver {
  virtual ~EncodeObserver() = default;
  virtual void onHeaderWritten() {}
  virtual void onRowRead(int /*plane*/, int /*y*/, uint32_t /*len*/) {}
  virtual void onRowEncoded(int /*plane*/, int /*y*/) {}
  virtual void onTailWritten(uint32_t /*payloadBits*/, uint32_t /*totalBytes*/) {}
};

struct DecodeObserver {
  virtual ~DecodeObserver() = default;
  virtual void onRowDecoded(int /*plane*/, int /*y*/, uint32_t /*len*/) {}
};

struct PlaneStats {
  uint64_t fullBlocks = 0, tailBlocks = 0, tailRawBytes = 0;
  uint64_t leftBlocks = 0, upBlocks = 0, zeroRunBlocks = 0;
  uint64_t leftFixed[8] = {}, leftRice[7] = {};
  uint64_t upFixed[8] = {}, upRice[7] = {};
  uint64_t upTiesLeft = 0;
  uint64_t runShortTags = 0, runLongTokens = 0, runTokens256 = 0;
  uint64_t runSegments = 0, maxRunBlocks = 0;
};

struct EncodeStats {
  PlaneStats plane[3];
  uint64_t payloadBits = 0, payloadBytes = 0, padBits = 0, totalBytes = 0;
};

struct DecodeStats {
  uint64_t payloadBits = 0, rows = 0;
  uint64_t fullBlocks = 0, tailBlocks = 0, tailRawBytes = 0;
  uint64_t leftBlocks = 0, upBlocks = 0, zeroRunBlocks = 0;
};

struct Gh16Plan {
  int riceK = -1;   // -1 means fixed-width tag
  int width = 0;    // fixed-width value (0,2..8)
  int tag = 0;      // 4-bit tag (0..7 fixed, 8..14 Rice)
  int totalBits = 0; // includes the 4-bit tag
};

inline Gh16Plan analyzeGh16(const uint8_t* u) {
  int m = 0;
  int sums[7] = {};
  for (int i = 0; i < 16; ++i) {
    int v = u[i];
    m |= v;
    for (int k = 0; k < 7; ++k) sums[k] += v >> k;
  }
  const int width = widthOf(m);
  int best = 16 * width;
  int bestK = -1;
  for (int k = 0; k < 7; ++k) {
    const int c = 16 * (1 + k) + sums[k];
    if (c < best) { best = c; bestK = k; }
  }
  Gh16Plan p;
  p.riceK = bestK; p.width = width;
  p.tag = bestK < 0 ? tagOfWidth(width) : 8 + bestK;
  p.totalBits = 4 + best;
  return p;
}

class PayloadWriter {
 public:
  PayloadWriter(ByteSink& sink, Crc32& crc)
      : sink_(&sink), crc_(&crc), buf_(64u * 1024u, 0) {}
  inline void put(uint32_t v, int n) {
    if (n == 0) return;
    const uint64_t mask = n >= 32 ? 0xFFFFFFFFull : ((1ull << n) - 1ull);
    acc_ |= ((uint64_t)v & mask) << nbits_;
    nbits_ += n;
    bits_ += (uint64_t)n;
    while (nbits_ >= 8) {
      emitByte((uint8_t)(acc_ & 0xFFu));
      acc_ >>= 8;
      nbits_ -= 8;
    }
  }
  inline void putZero(int n) {
    while (n >= 32) { put(0, 32); n -= 32; }
    if (n > 0) put(0, n);
  }
  void finish() {
    if (nbits_ > 0) {
      emitByte((uint8_t)(acc_ & 0xFFu));
      acc_ = 0;
      nbits_ = 0;
    }
    flushBuffer();
  }
  uint64_t bits() const { return bits_; }
  uint64_t bytes() const { return bytes_; }

 private:
  inline void emitByte(uint8_t b) {
    buf_[blen_++] = b;
    ++bytes_;
    if (blen_ == buf_.size()) flushBuffer();
  }
  void flushBuffer() {
    if (blen_ == 0) return;
    crc_->update(buf_.data(), blen_);
    sink_->write(buf_.data(), blen_);
    blen_ = 0;
  }
  ByteSink* sink_;
  Crc32* crc_;
  std::vector<uint8_t> buf_;
  size_t blen_ = 0;
  uint64_t acc_ = 0;
  int nbits_ = 0;
  uint64_t bits_ = 0, bytes_ = 0;
};

inline void writeGh16(PayloadWriter& bw, const uint8_t* u, const Gh16Plan& p) {
  if (p.riceK < 0) {
    bw.put((uint32_t)p.tag, 4);
    if (p.width) for (int i = 0; i < 16; ++i) bw.put(u[i], p.width);
  } else {
    const int k = p.riceK;
    bw.put((uint32_t)(8 + k), 4);
    const uint32_t mask = k ? ((1u << k) - 1u) : 0u;
    for (int i = 0; i < 16; ++i) {
      const uint32_t v = u[i];
      bw.putZero((int)(v >> k));
      bw.put(1, 1);
      if (k) bw.put(v & mask, k);
    }
  }
}

inline void addModeStat(uint64_t fixed[8], uint64_t rice[7], const Gh16Plan& p) {
  if (p.riceK < 0) ++fixed[p.tag];
  else ++rice[p.riceK];
}

inline EncodeStats encodeI420(uint32_t width, uint32_t height, RowSource& source, ByteSink& sink,
                              const CodecLimits& limits = {}, EncodeObserver* observer = nullptr) {
  const Geometry g = checkedGeometry(width, height, limits);
  uint8_t header[kHeaderBytes] = {};
  header[0] = kMagic[0]; header[1] = kMagic[1]; header[2] = kMagic[2]; header[3] = kMagic[3];
  header[4] = kVersion;
  header[5] = kLayoutI420;
  header[6] = 0; // flags
  header[7] = 0; // reserved
  wr32(header + 8, width);
  wr32(header + 12, height);
  wr32(header + 16, (uint32_t)g.raw_bytes);
  Crc32 crc;
  crc.update(header, kHeaderBytes);
  sink.write(header, kHeaderBytes);
  if (observer) observer->onHeaderWritten();

  std::vector<uint8_t> prevRow(g.width, 0), curRow(g.width, 0);
  PayloadWriter bw(sink, crc);
  EncodeStats st;
  const uint32_t pws[3] = {g.width, g.cw, g.cw};
  const uint32_t phs[3] = {g.height, g.ch, g.ch};

  for (int c = 0; c < 3; ++c) {
    const uint32_t pw = pws[c], ph = phs[c];
    PlaneStats& ps = st.plane[c];
    for (uint32_t y = 0; y < ph; ++y) {
      source.read(curRow.data(), pw);
      if (observer) observer->onRowRead(c, (int)y, pw);
      uint64_t pendingRun = 0;
      auto flushRun = [&]() {
        if (pendingRun == 0) return;
        ++ps.runSegments;
        if (pendingRun > ps.maxRunBlocks) ps.maxRunBlocks = pendingRun;
        while (pendingRun > 0) {
          if (pendingRun >= 256) {
            bw.put(15, 4); bw.put(0, 1); bw.put(255, 8);
            ++ps.runLongTokens; ++ps.runTokens256;
            pendingRun -= 256;
          } else if (pendingRun >= 4) {
            bw.put(15, 4); bw.put(0, 1); bw.put((uint32_t)(pendingRun - 1), 8);
            ++ps.runLongTokens;
            pendingRun = 0;
          } else {
            for (uint64_t i = 0; i < pendingRun; ++i) { bw.put(0, 4); ++ps.runShortTags; }
            pendingRun = 0;
          }
        }
      };

      for (uint32_t x = 0; x < pw; x += 16) {
        const uint32_t rem = pw - x < 16 ? pw - x : 16;
        if (rem < 16) {
          if (pendingRun) flushRun();
          for (uint32_t j = 0; j < rem; ++j) bw.put(curRow[x + j], 8);
          ++ps.tailBlocks;
          ps.tailRawBytes += rem;
          break;
        }
        uint8_t ul[16] = {}, uu[16] = {};
        int ml = 0, mu = 0;
        int prev = x == 0 ? 0 : curRow[x - 1];
        for (int j = 0; j < 16; ++j) {
          const int s = curRow[x + (uint32_t)j];
          const int vl = zigzagRaw(s - prev);
          prev = s;
          ul[j] = (uint8_t)vl;
          ml |= vl;
          if (y > 0) {
            const int vu = zigzagRaw(s - prevRow[x + (uint32_t)j]);
            uu[j] = (uint8_t)vu;
            mu |= vu;
          }
        }
        (void)mu;
        ++ps.fullBlocks;
        if (ml == 0) {
          ++pendingRun;
          ++ps.zeroRunBlocks;
          continue;
        }
        if (pendingRun) flushRun();
        const Gh16Plan lm = analyzeGh16(ul);
        bool takeUp = false;
        Gh16Plan um;
        if (y > 0) {
          um = analyzeGh16(uu);
          if (um.totalBits + 5 < lm.totalBits) takeUp = true;
          else if (um.totalBits + 5 == lm.totalBits) ++ps.upTiesLeft;
        }
        if (takeUp) {
          bw.put(15, 4);
          bw.put(1, 1);
          writeGh16(bw, uu, um);
          addModeStat(ps.upFixed, ps.upRice, um);
          ++ps.upBlocks;
        } else {
          writeGh16(bw, ul, lm);
          addModeStat(ps.leftFixed, ps.leftRice, lm);
          ++ps.leftBlocks;
        }
      }
      if (pendingRun) flushRun();
      if (observer) observer->onRowEncoded(c, (int)y);
      std::swap(prevRow, curRow);
    }
  }
  bw.finish();
  const uint64_t payloadBits = bw.bits();
  const uint64_t payloadBytes = bw.bytes();
  if (payloadBits > kMaxPayloadBits) throw CodecError("payload_too_large");
  const uint64_t totalBytes = kHeaderBytes + payloadBytes + kTailBytes;
  if (totalBytes > kMaxStreamBytes) throw CodecError("stream_too_large");
  uint8_t tail[kTailBytes] = {};
  wr32(tail, (uint32_t)payloadBits);
  wr32(tail + 4, (uint32_t)totalBytes);
  crc.update(tail, 8);
  wr32(tail + 8, crc.digest());
  sink.write(tail, kTailBytes);
  st.payloadBits = payloadBits;
  st.payloadBytes = payloadBytes;
  st.padBits = payloadBytes * 8 - payloadBits;
  st.totalBytes = totalBytes;
  if (observer) observer->onTailWritten((uint32_t)payloadBits, (uint32_t)totalBytes);
  return st;
}

class BitReader {
 public:
  BitReader(const uint8_t* data, uint64_t totalBits)
      : data_(data), total_(totalBits), bytes_((totalBits + 7) / 8) {}
  inline uint32_t get(int n) {
    if (n == 0) return 0;
    if ((uint64_t)n > total_ - pos_) throw CodecError("truncated_payload");
    while (avail_ < n) {
      if (bytePos_ >= bytes_) throw CodecError("truncated_payload");
      acc_ |= (uint64_t)data_[bytePos_++] << avail_;
      avail_ += 8;
    }
    const uint32_t mask = n >= 32 ? 0xFFFFFFFFu : ((1u << n) - 1u);
    const uint32_t v = (uint32_t)(acc_ & mask);
    acc_ >>= n;
    avail_ -= n;
    pos_ += (uint64_t)n;
    return v;
  }
  uint64_t bitsRead() const { return pos_; }
  uint64_t totalBits() const { return total_; }

 private:
  const uint8_t* data_;
  uint64_t total_;
  uint64_t bytes_;
  uint64_t bytePos_ = 0, pos_ = 0;
  uint64_t acc_ = 0;
  int avail_ = 0;
};

inline void decodeGh16Body(BitReader& br, int tag, uint8_t* row, const uint8_t* above, uint32_t x) {
  if (tag < 0 || tag > 14) throw CodecError("illegal_nested_tag");
  int prev = above ? 0 : (x == 0 ? 0 : row[x - 1]);
  if (tag < 8) {
    const int ww = kWidths[tag];
    for (int i = 0; i < 16; ++i) {
      const uint32_t u = ww ? br.get(ww) : 0u;
      const int d = unzigzag(u);
      const int val = above ? ((int)above[x + (uint32_t)i] + d) : (prev + d);
      row[x + (uint32_t)i] = (uint8_t)val;
      if (!above) prev = (int)row[x + (uint32_t)i];
    }
  } else {
    const int k = tag - 8;
    for (int i = 0; i < 16; ++i) {
      int q = 0;
      while (br.get(1) == 0) {
        if (++q > 255) throw CodecError("overlong_unary");
      }
      const uint32_t remBits = k ? br.get(k) : 0u;
      const uint32_t u = ((uint32_t)q << k) | remBits;
      if (u > 255) throw CodecError("u_out_of_range");
      const int d = unzigzag(u);
      const int val = above ? ((int)above[x + (uint32_t)i] + d) : (prev + d);
      row[x + (uint32_t)i] = (uint8_t)val;
      if (!above) prev = (int)row[x + (uint32_t)i];
    }
  }
}

inline DecodeStats decodeI420(const uint8_t* stream, size_t size, ByteSink& out,
                              const CodecLimits& limits = {}, DecodeObserver* observer = nullptr) {
  if (size < kOverheadBytes) throw CodecError("truncated_stream");
  if (size > kMaxStreamBytes) throw CodecError("length_mismatch");
  const uint32_t payloadBits = rd32(stream + size - kTailBytes);
  const uint32_t totalBytes = rd32(stream + size - kTailBytes + 4);
  const uint32_t storedCrc = rd32(stream + size - 4);
  if ((uint64_t)totalBytes != size) throw CodecError("length_mismatch");
  const uint64_t payloadBytes = ((uint64_t)payloadBits + 7) / 8;
  if (kHeaderBytes + payloadBytes + kTailBytes != size) throw CodecError("length_mismatch");
  if (crc32Bytes(stream, size - 4) != storedCrc) throw CodecError("crc_mismatch");
  if (std::memcmp(stream, kMagic, 4) != 0) throw CodecError("bad_magic");
  if (stream[4] != kVersion) throw CodecError("bad_version");
  if (stream[5] != kLayoutI420) throw CodecError("unsupported_layout");
  if (stream[6] != 0) throw CodecError("unsupported_flags");
  if (stream[7] != 0) throw CodecError("bad_reserved");
  const uint32_t width = rd32(stream + 8);
  const uint32_t height = rd32(stream + 12);
  const Geometry g = checkedGeometry(width, height, limits);
  if ((uint64_t)rd32(stream + 16) != g.raw_bytes) throw CodecError("raw_size_mismatch");

  BitReader br(stream + kHeaderBytes, payloadBits);
  DecodeStats st;
  st.payloadBits = payloadBits;
  std::vector<uint8_t> prevRow(g.width, 0), curRow(g.width, 0);
  const uint32_t pws[3] = {g.width, g.cw, g.cw};
  const uint32_t phs[3] = {g.height, g.ch, g.ch};
  for (int c = 0; c < 3; ++c) {
    const uint32_t pw = pws[c], ph = phs[c];
    for (uint32_t y = 0; y < ph; ++y) {
      uint64_t runRemaining = 0;
      for (uint32_t x = 0; x < pw; x += 16) {
        const uint32_t rem = pw - x < 16 ? pw - x : 16;
        if (rem < 16) {
          if (runRemaining != 0) throw CodecError("run_crosses_row");
          for (uint32_t j = 0; j < rem; ++j) curRow[x + j] = (uint8_t)br.get(8);
          ++st.tailBlocks;
          st.tailRawBytes += rem;
          break;
        }
        if (runRemaining > 0) {
          const int prev = x == 0 ? 0 : curRow[x - 1];
          std::memset(curRow.data() + x, prev, 16);
          --runRemaining;
          ++st.fullBlocks; ++st.zeroRunBlocks;
          continue;
        }
        const int tag = (int)br.get(4);
        if (tag == 15) {
          const int ext = (int)br.get(1);
          if (ext == 0) {
            const uint32_t count = br.get(8) + 1u;
            const uint32_t fullRemaining = (pw - x) / 16u;
            if (count > fullRemaining) throw CodecError("run_crosses_row");
            const int prev = x == 0 ? 0 : curRow[x - 1];
            std::memset(curRow.data() + x, prev, 16);
            runRemaining = (uint64_t)count - 1;
            ++st.fullBlocks; ++st.zeroRunBlocks;
          } else {
            if (y == 0) throw CodecError("up_on_first_row");
            const int bodyTag = (int)br.get(4);
            if (bodyTag == 15) throw CodecError("illegal_nested_tag");
            decodeGh16Body(br, bodyTag, curRow.data(), prevRow.data(), x);
            ++st.fullBlocks; ++st.upBlocks;
          }
        } else {
          decodeGh16Body(br, tag, curRow.data(), nullptr, x);
          ++st.fullBlocks;
          // A 4-bit tag 0 is a full block with all-zero left residual. The encoder
          // writes those as 4-bit zero tags when a RUN segment is shorter than 4 blocks;
          // count them as zero-residual blocks just like a 13-bit RUN segment.
          if (tag == 0) ++st.zeroRunBlocks; else ++st.leftBlocks;
        }
      }
      if (runRemaining != 0) throw CodecError("run_crosses_row");
      out.write(curRow.data(), pw);
      ++st.rows;
      if (observer) observer->onRowDecoded(c, (int)y, pw);
      std::swap(prevRow, curRow);
    }
  }
  if (br.bitsRead() != payloadBits) throw CodecError("bit_length_mismatch");
  const int remBits = (int)(payloadBits % 8);
  if (remBits != 0) {
    const uint8_t padMask = (uint8_t)(0xFFu << remBits);
    if ((stream[kHeaderBytes + payloadBytes - 1] & padMask) != 0)
      throw CodecError("nonzero_padding");
  }
  return st;
}

} // namespace yuv8
