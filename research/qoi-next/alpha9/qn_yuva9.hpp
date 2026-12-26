// QOI Next round 9 alpha9: QNA9 layout 1 = YUVA420P four-plane codec.
//
// EXPERIMENT ONLY.  Scalar reference, single pass, append-only, fixed row
// buffers.  Complete bit-exact stream definition: research/qoi-next/alpha9/FORMAT.md.
//
// Raw buffer: Y (W*H) | U (cw*ch) | V (cw*ch) | A (W*H), cw=ceil(W/2), ch=ceil(H/2).
// A is a full-resolution (not subsampled) straight-alpha plane appended after V.
// Payload = four independent planes in order Y, U, V, A.  For each plane:
//   * every row after the first starts with a 1-bit COPY_ROW flag:
//       1 = whole row byte-identical to previous row of the same plane; decoder copies it;
//       0 = row is encoded as blocks below.
//   * the row is cut into 16-sample full blocks plus at most one short tail (1..15 samples).
//   * a short tail is raw 8-bit samples (no tag), after flushing any pending zero RUN.
//   * a full block computes left residuals (ZigZag uL) and, when y>0, above residuals
//     (ZigZag uU) relative to the previous row of the same plane.
//        - all 16 uL == 0: pending zero-residual RUN (not written immediately).
//        - otherwise compare H(uL) vs H(uU)+5; use UP only when H_U+5 < H_L strictly.
//        - GH16 body: 4-bit tag: 0..7 = fixed width {0,2,3,4,5,6,7,8} bit/sample;
//          8..14 = Rice k=0..6 (q zero bits + 1, then low k bits);
//          tag 15 is reserved for the outer zero-RUN / UP extension.
//   * zero RUN: consecutive all-uL-zero full blocks in one row.  Flush:
//       each full 256 blocks -> 13 bits: tag1111, ext0, 8-bit 255;
//       remaining r>=4 -> 13 bits tag1111, ext0, 8-bit (r-1);
//       remaining r in 1..3 -> r separate 4-bit zero tags (fixed width 0).
//     RUN never crosses a row.  First row has no UP and no COPY_ROW flag.
//   * UP: 5-bit prefix (tag1111, ext1) followed by a 4-bit body tag 0..14 and its
//     body residuals against the previous row.  Nested tag 15 is illegal.
// The A plane uses exactly the same per-plane grammar and its own row history
// (previous A row); it is not interleaved with Y/U/V and never subsampled.
#ifndef QN_YUVA9_HPP
#define QN_YUVA9_HPP

#include "qn_qna9_common.hpp"

#include <vector>

namespace qna9 {

inline bool raw_bytes_for_yuva9(uint32_t width, uint32_t height, uint64_t* out) {
    if (width == 0u || height == 0u || width > kMaxDimension || height > kMaxDimension) return false;
    const uint64_t w = width, h = height;
    const uint64_t cw = (w + 1u) / 2u, ch = (h + 1u) / 2u;
    *out = w * h + 2u * cw * ch + w * h;
    return true;
}

inline uint64_t encode_bound_yuva9(uint32_t width, uint32_t height) {
    uint64_t raw = 0;
    if (!raw_bytes_for_yuva9(width, height, &raw)) return 0;
    return kOverheadBytes + raw * 2u + 1024u;
}

struct RowSource {
    virtual ~RowSource() = default;
    virtual bool read(uint8_t* dst, size_t len) = 0;
};
struct ByteSink {
    virtual ~ByteSink() = default;
    virtual bool write(const uint8_t* data, size_t len) = 0;
};

static const int kWidths[8] = {0, 2, 3, 4, 5, 6, 7, 8};

inline int widthOf(int v) {
    return v == 0 ? 0 : v < 4 ? 2 : v < 8 ? 3 : v < 16 ? 4 : v < 32 ? 5 : v < 64 ? 6 : v < 128 ? 7 : 8;
}
inline int tagOfWidth(int width) {
    for (int i = 0; i < 8; ++i) if (kWidths[i] == width) return i;
    return -1;
}
inline int zigzagRaw(int diff) {
    int d = diff & 0xFF;
    if (d >= 128) d -= 256;
    return d >= 0 ? 2 * d : -2 * d - 1;
}
inline int unzigzag(uint32_t u) { return (int)(u >> 1) ^ -(int)(u & 1u); }

struct Gh16Plan {
    int riceK = -1;
    int width = 0;
    int tag = 0;
    int totalBits = 0;
};

inline Gh16Plan analyzeGh16(const uint8_t* u) {
    int m = 0;
    int sums[7] = {};
    for (int i = 0; i < 16; ++i) {
        const int v = u[i];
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
    p.riceK = bestK;
    p.width = width;
    p.tag = bestK < 0 ? tagOfWidth(width) : 8 + bestK;
    p.totalBits = 4 + best;
    return p;
}

struct PlaneStats {
    uint64_t payloadBits = 0;
    uint64_t rowFlags = 0, rowCopiedRows = 0;
    uint64_t fullBlocks = 0, tailBlocks = 0, tailRawBytes = 0;
    uint64_t leftBlocks = 0, upBlocks = 0, zeroRunBlocks = 0;
    uint64_t leftFixed[8] = {}, leftRice[7] = {}, upFixed[8] = {}, upRice[7] = {};
    uint64_t runShortTags = 0, runLongTokens = 0, runTokens256 = 0;
    uint64_t runSegments = 0, maxRunBlocks = 0;
};

struct YuvaStats {
    PlaneStats plane[4];
    uint64_t payloadBits = 0, payloadBytes = 0, padBits = 0, totalBytes = 0;
};

class PayloadWriter {
public:
    PayloadWriter(ByteSink& sink) : sink_(&sink), buf_(64u * 1024u, 0) {}
    inline void put(uint32_t v, int n) {
        if (n <= 0) return;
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
    bool finish() {
        if (nbits_ > 0) {
            emitByte((uint8_t)(acc_ & 0xFFu));
            acc_ = 0;
            nbits_ = 0;
        }
        flushBuffer();
        return ok_;
    }
    uint64_t bits() const { return bits_; }
    uint64_t bytes() const { return bytes_; }
    uint32_t crc() const { return crc_ ^ 0xFFFFFFFFu; }
private:
    inline void emitByte(uint8_t b) {
        if (!ok_) return;
        buf_[blen_++] = b;
        ++bytes_;
        crc_ = crc32_table()[(crc_ ^ b) & 0xFFu] ^ (crc_ >> 8);
        if (blen_ == buf_.size()) flushBuffer();
    }
    void flushBuffer() {
        if (blen_ == 0 || !ok_) { blen_ = 0; return; }
        if (!sink_->write(buf_.data(), blen_)) { ok_ = false; blen_ = 0; return; }
        blen_ = 0;
    }
    ByteSink* sink_;
    std::vector<uint8_t> buf_;
    size_t blen_ = 0;
    uint64_t acc_ = 0;
    int nbits_ = 0;
    uint64_t bits_ = 0, bytes_ = 0;
    uint32_t crc_ = 0xFFFFFFFFu;
    bool ok_ = true;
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

// Streaming, single-pass YUVA420P encoder.  It consumes rows in the order
// Y rows, U rows, V rows, A rows; only two width-byte row buffers and a 64 KiB
// payload buffer are allocated per frame.  Header is written first, payload only
// appended, tail written last (no pre-scan, no backfill).
inline Status encodeYuva9(uint32_t width, uint32_t height, RowSource& source, ByteSink& sink,
                          YuvaStats* stats_out = nullptr) {
    if (width == 0u || height == 0u || width > kMaxDimension || height > kMaxDimension) return ERR_DIMENSIONS;
    const uint32_t cw = (width + 1u) / 2u, ch = (height + 1u) / 2u;
    uint64_t raw_bytes = 0;
    if (!raw_bytes_for_yuva9(width, height, &raw_bytes)) return ERR_DIMENSIONS;
    uint8_t header[kHeaderBytes];
    put_qna9_header(header, LAYOUT_YUVA420P, width, height);
    if (!sink.write(header, kHeaderBytes)) return ERR_IO;
    PayloadWriter bw(sink);
    YuvaStats st;
    std::vector<uint8_t> prevRow(width, 0u), curRow(width, 0u);
    const uint32_t pws[4] = {width, cw, cw, width};
    const uint32_t phs[4] = {height, ch, ch, height};
    for (int c = 0; c < 4; ++c) {
        const uint32_t pw = pws[c], ph = phs[c];
        PlaneStats& ps = st.plane[c];
        const uint64_t plane_bits_start = bw.bits();
        for (uint32_t y = 0; y < ph; ++y) {
            if (!source.read(curRow.data(), pw)) return ERR_IO;
            if (y > 0u) {
                ++ps.rowFlags;
                const bool copy_row = (std::memcmp(curRow.data(), prevRow.data(), pw) == 0);
                bw.put(copy_row ? 1u : 0u, 1);
                if (copy_row) {
                    ++ps.rowCopiedRows;
                    std::swap(prevRow, curRow);
                    continue;
                }
            }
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
            for (uint32_t x = 0; x < pw; x += 16u) {
                const uint32_t rem = pw - x < 16u ? pw - x : 16u;
                if (rem < 16u) {
                    if (pendingRun) flushRun();
                    for (uint32_t j = 0; j < rem; ++j) bw.put(curRow[x + j], 8);
                    ++ps.tailBlocks;
                    ps.tailRawBytes += rem;
                    break;
                }
                uint8_t ul[16] = {}, uu[16] = {};
                int ml = 0;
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
                    }
                }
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
            std::swap(prevRow, curRow);
        }
        ps.payloadBits = bw.bits() - plane_bits_start;
    }
    if (!bw.finish()) return ERR_IO;
    const uint64_t payloadBits = bw.bits();
    const uint64_t payloadBytes = bw.bytes();
    const uint64_t totalBytes = kHeaderBytes + payloadBytes + kTailBytes;
    uint8_t tail[kTailBytes];
    put64le(tail, payloadBits);
    put32le(tail + 8, bw.crc());
    if (!sink.write(tail, kTailBytes)) return ERR_IO;
    if (stats_out) {
        st.payloadBits = payloadBits;
        st.payloadBytes = payloadBytes;
        st.padBits = payloadBytes * 8u - payloadBits;
        st.totalBytes = totalBytes;
        *stats_out = st;
    }
    return OK;
}

class YuvaBitReader {
public:
    YuvaBitReader(const uint8_t* data, uint64_t totalBits)
        : data_(data), total_(totalBits), bytes_((totalBits + 7u) / 8u) {}
    inline bool get(int n, uint32_t& out) {
        if (n == 0) { out = 0; return true; }
        if ((uint64_t)n > total_ - pos_) return false;
        while (avail_ < n) {
            if (bytePos_ >= bytes_) return false;
            acc_ |= (uint64_t)data_[bytePos_++] << avail_;
            avail_ += 8;
        }
        const uint32_t mask = n >= 32 ? 0xFFFFFFFFu : ((1u << n) - 1u);
        out = (uint32_t)(acc_ & mask);
        acc_ >>= n;
        avail_ -= n;
        pos_ += (uint64_t)n;
        return true;
    }
    uint64_t bitsRead() const { return pos_; }
private:
    const uint8_t* data_;
    uint64_t total_;
    uint64_t bytes_;
    uint64_t bytePos_ = 0, pos_ = 0;
    uint64_t acc_ = 0;
    int avail_ = 0;
};

inline Status decodeGh16BodyYuva9(YuvaBitReader& br, int tag, uint8_t* row, const uint8_t* above, uint32_t x) {
    if (tag < 0 || tag > 14) return ERR_NESTED;
    int prev = above ? 0 : (x == 0 ? 0 : row[x - 1]);
    if (tag < 8) {
        const int ww = kWidths[tag];
        for (int i = 0; i < 16; ++i) {
            uint32_t u = 0;
            if (ww && !br.get(ww, u)) return ERR_BITS;
            const int d = unzigzag(u);
            const int val = above ? ((int)above[x + (uint32_t)i] + d) : (prev + d);
            row[x + (uint32_t)i] = (uint8_t)val;
            if (!above) prev = (int)row[x + (uint32_t)i];
        }
    } else {
        const int k = tag - 8;
        for (int i = 0; i < 16; ++i) {
            int q = 0;
            for (;;) {
                uint32_t bit = 0;
                if (!br.get(1, bit)) return ERR_BITS;
                if (bit) break;
                if (++q > 255) return ERR_BITS;
            }
            uint32_t rem = 0;
            if (k && !br.get(k, rem)) return ERR_BITS;
            const uint32_t u = ((uint32_t)q << k) | rem;
            if (u > 255u) return ERR_BITS;
            const int d = unzigzag(u);
            const int val = above ? ((int)above[x + (uint32_t)i] + d) : (prev + d);
            row[x + (uint32_t)i] = (uint8_t)val;
            if (!above) prev = (int)row[x + (uint32_t)i];
        }
    }
    return OK;
}

// Decode one complete QNA9 YUVA420P stream into the caller's Y|U|V|A buffer.
inline Status decodeYuva9(const uint8_t* stream, size_t size, uint8_t* raw, size_t raw_cap,
                          size_t* raw_len_out, YuvaStats* stats_out = nullptr) {
    if (raw_len_out) *raw_len_out = 0;
    if (stream == nullptr) return ERR_ARG;
    if (size < 4u) return ERR_TRUNCATED;
    if (std::memcmp(stream, kMagic, 4u) != 0) return ERR_MAGIC;
    if (size < kHeaderBytes) return ERR_TRUNCATED;
    if (crc32_ieee(stream, 16u) != get32le(stream + 16)) return ERR_HEADER_CRC;
    if (stream[4] != kVersion) return ERR_VERSION;
    if (stream[7] != (uint8_t)kHeaderBytes) return ERR_HEADER_BYTES;
    if (stream[5] != (uint8_t)LAYOUT_YUVA420P) return ERR_LAYOUT;
    if (stream[6] != FLAG_ALPHA) return ERR_FLAGS;
    const uint32_t width = get32le(stream + 8);
    const uint32_t height = get32le(stream + 12);
    if (width == 0u || height == 0u || width > kMaxDimension || height > kMaxDimension)
        return ERR_DIMENSIONS;
    uint64_t raw64 = 0;
    if (!raw_bytes_for_yuva9(width, height, &raw64)) return ERR_DIMENSIONS;
    if (raw64 > (uint64_t)(size_t)-1) return ERR_OVERFLOW;
    const size_t raw_bytes = (size_t)raw64;
    if (raw_len_out) *raw_len_out = raw_bytes;
    if (size < kHeaderBytes + kTailBytes) return ERR_TRUNCATED;
    const uint64_t payloadBits = get64le(stream + size - kTailBytes);
    const uint32_t storedCrc = get32le(stream + size - 4u);
    if (payloadBits > (uint64_t)-1 - 7u) return ERR_OVERFLOW;
    const uint64_t payloadBytes = (payloadBits + 7u) / 8u;
    if ((uint64_t)kHeaderBytes + payloadBytes + (uint64_t)kTailBytes != (uint64_t)size) {
        return ((uint64_t)kHeaderBytes + payloadBytes + (uint64_t)kTailBytes < (uint64_t)size)
                   ? ERR_TRAILING : ERR_TRUNCATED;
    }
    const uint8_t* payload = stream + kHeaderBytes;
    if (crc32_ieee(payload, (size_t)payloadBytes) != storedCrc) return ERR_PAYLOAD_CRC;
    if ((payloadBits & 7u) != 0u) {
        const uint8_t last = payload[payloadBytes - 1u];
        if ((uint8_t)(last >> (payloadBits & 7u)) != 0u) return ERR_PADDING;
    }
    if (raw == nullptr) return ERR_CAPACITY;
    if (raw_cap < raw_bytes) return ERR_CAPACITY;
    const uint32_t cw = (width + 1u) / 2u, ch = (height + 1u) / 2u;
    const size_t ys = (size_t)width * height, cs = (size_t)cw * ch;
    uint8_t* planePtr[4] = {raw, raw + ys, raw + ys + cs, raw + ys + 2u * cs};
    const uint32_t pws[4] = {width, cw, cw, width};
    const uint32_t phs[4] = {height, ch, ch, height};
    YuvaBitReader br(payload, payloadBits);
    YuvaStats st;
    st.payloadBits = payloadBits;
    st.payloadBytes = payloadBytes;
    st.padBits = payloadBytes * 8u - payloadBits;
    st.totalBytes = size;
    std::vector<uint8_t> prevRow(width, 0u), curRow(width, 0u);
    for (int c = 0; c < 4; ++c) {
        const uint32_t pw = pws[c], ph = phs[c];
        PlaneStats& ps = st.plane[c];
        uint8_t* plane = planePtr[c];
        const uint64_t plane_bits_start = br.bitsRead();
        for (uint32_t y = 0; y < ph; ++y) {
            if (y > 0u) {
                uint32_t flag = 0;
                if (!br.get(1, flag)) return ERR_BITS;
                ++ps.rowFlags;
                if (flag == 1u) {
                    std::memcpy(curRow.data(), prevRow.data(), pw);
                    std::memcpy(plane + (size_t)y * pw, curRow.data(), pw);
                    ++ps.rowCopiedRows;
                    std::swap(prevRow, curRow);
                    continue;
                }
            }
            uint64_t runRemaining = 0;
            for (uint32_t x = 0; x < pw; x += 16u) {
                const uint32_t rem = pw - x < 16u ? pw - x : 16u;
                if (rem < 16u) {
                    if (runRemaining != 0) return ERR_RUN;
                    for (uint32_t j = 0; j < rem; ++j) {
                        uint32_t v = 0;
                        if (!br.get(8, v)) return ERR_BITS;
                        curRow[x + j] = (uint8_t)v;
                    }
                    ++ps.tailBlocks;
                    ps.tailRawBytes += rem;
                    break;
                }
                if (runRemaining > 0) {
                    const int prev = x == 0 ? 0 : curRow[x - 1];
                    std::memset(curRow.data() + x, prev, 16);
                    --runRemaining;
                    ++ps.fullBlocks;
                    ++ps.zeroRunBlocks;
                    continue;
                }
                uint32_t tag = 0;
                if (!br.get(4, tag)) return ERR_BITS;
                if (tag == 15u) {
                    uint32_t ext = 0;
                    if (!br.get(1, ext)) return ERR_BITS;
                    if (ext == 0u) {
                        uint32_t count = 0;
                        if (!br.get(8, count)) return ERR_BITS;
                        ++count;
                        const uint32_t fullRemaining = (pw - x) / 16u;
                        if (count > fullRemaining) return ERR_RUN;
                        const int prev = x == 0 ? 0 : curRow[x - 1];
                        std::memset(curRow.data() + x, prev, 16);
                        runRemaining = (uint64_t)count - 1u;
                        ++ps.fullBlocks;
                        ++ps.zeroRunBlocks;
                    } else {
                        if (y == 0u) return ERR_PREFIX;
                        uint32_t bodyTag = 0;
                        if (!br.get(4, bodyTag)) return ERR_BITS;
                        if (bodyTag == 15u) return ERR_NESTED;
                        const Status s = decodeGh16BodyYuva9(br, (int)bodyTag, curRow.data(), prevRow.data(), x);
                        if (s != OK) return s;
                        ++ps.fullBlocks;
                        ++ps.upBlocks;
                    }
                } else {
                    const Status s = decodeGh16BodyYuva9(br, (int)tag, curRow.data(), nullptr, x);
                    if (s != OK) return s;
                    ++ps.fullBlocks;
                    if (tag == 0u) ++ps.zeroRunBlocks;
                    else ++ps.leftBlocks;
                }
            }
            if (runRemaining != 0) return ERR_RUN;
            std::memcpy(plane + (size_t)y * pw, curRow.data(), pw);
            std::swap(prevRow, curRow);
        }
        ps.payloadBits = br.bitsRead() - plane_bits_start;
    }
    if (br.bitsRead() != payloadBits) return ERR_BITS;
    if (stats_out) *stats_out = st;
    return OK;
}

}  // namespace qna9

#endif  // QN_YUVA9_HPP
