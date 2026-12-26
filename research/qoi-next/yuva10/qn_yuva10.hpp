// QOI Next round 10 yuva10: QNA9 v2 layout 1 = YUVA420P four-plane codec.
//
// EXPERIMENT ONLY.  Scalar reference, single pass, append-only, fixed row
// buffers.  Complete bit-exact stream definition: research/qoi-next/yuva10/FORMAT.md.
//
// Raw buffer: Y (W*H) | U (cw*ch) | V (cw*ch) | A (W*H), cw=ceil(W/2), ch=ceil(H/2).
// A is a full-resolution (not subsampled) straight-alpha plane appended after V.
// Payload = four independent planes in order Y, U, V, A.  Every plane uses the
// same YUV9 flags=7 plane grammar (SHORT_TAIL_GH | TAG14_TRUNCATED_RICE | ROW_COPY):
//   * every row after the first starts with a 1-bit COPY_ROW flag: 1 = the row is
//     byte-identical to the previous row of the same plane (decoder copies it),
//     0 = row is coded as blocks below.  The first row of each plane has no flag.
//   * the row is cut into 16-sample full blocks and at most one short tail (1..15
//     samples).  A short tail is a GH block of length n=rem (never raw samples).
//   * a full block computes LEFT residuals (ZigZag uL); all 16 zero -> pending
//     zero-residual RUN (not written immediately).  Otherwise LEFT vs UP:
//     use UP only when H_16(uU) + 5 < H_16(uL) strictly.  The short tail uses
//     the same comparison with n=rem and never joins a RUN.
//   * GH(n): 4-bit tag 0..7 = fixed width {0,2,3,4,5,6,7,8}; 8..13 = Rice k=0..5
//     (q zero bits + 1, then low k bits); 14 = truncated Rice: u<4 -> u zero
//     bits + 1, u>=4 -> four zero bits + 8-bit u (LSB-first, 12 bits total).
//     Tag 15 is the outer zero-RUN / UP extension; nested tag 15 is illegal.
//     Old v1 Rice k=6 (tag 14 plain Rice) does NOT exist in v2.
//   * zero RUN flush: each 256 blocks -> 13 bits (tag 1111, ext 0, 8-bit 255);
//     remaining r>=4 -> 13 bits (count r); remaining r in 1..3 -> r standalone
//     4-bit zero tags 0000.  RUN never crosses a row or includes a short tail.
// The A plane uses exactly the same per-plane grammar and its own row history.
#ifndef QN_YUVA10_HPP
#define QN_YUVA10_HPP

#include "qn_yuva10_common.hpp"

#include <vector>

namespace qna9v2 {

inline bool raw_bytes_for_yuva10(uint32_t width, uint32_t height, uint64_t* out) {
    if (width == 0u || height == 0u || width > kMaxDimension || height > kMaxDimension) return false;
    const uint64_t w = width, h = height;
    const uint64_t cw = (w + 1u) / 2u, ch = (h + 1u) / 2u;
    *out = w * h + 2u * cw * ch + w * h;
    return true;
}

inline uint64_t encode_bound_yuva10(uint32_t width, uint32_t height) {
    uint64_t raw = 0;
    if (!raw_bytes_for_yuva10(width, height, &raw)) return 0;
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

struct GhPlan {
    int riceK = -1;        // -1 = fixed or truncated Rice (see tag14)
    bool tag14 = false;    // truncated Rice (tag 14) selected
    int width = 0;         // fixed-width value for tag 0..7
    int tag = 0;           // 4-bit body tag 0..14
    int totalBits = 0;     // includes the 4-bit tag
};

// Choose the smallest GH(n) code for n samples (n=1..16).  Ties keep the
// earlier candidate: fixed width first, then smaller k, then tag 14.
inline GhPlan analyzeGh(const uint8_t* u, int n) {
    int m = 0;
    int sums[6] = {};
    int lim = 0;
    for (int i = 0; i < n; ++i) {
        const int v = u[i];
        m |= v;
        for (int k = 0; k < 6; ++k) sums[k] += v >> k;
        lim += v < 4 ? v + 1 : 12;
    }
    const int width = widthOf(m);
    int best = n * width;
    int bestK = -1;
    bool bestTrunc = false;
    for (int k = 0; k <= 5; ++k) {
        const int c = n * (1 + k) + sums[k];
        if (c < best) { best = c; bestK = k; bestTrunc = false; }
    }
    if (lim < best) { best = lim; bestK = -1; bestTrunc = true; }
    GhPlan p;
    p.riceK = bestK;
    p.tag14 = bestTrunc;
    p.width = width;
    if (bestTrunc) p.tag = 14;
    else if (bestK >= 0) p.tag = 8 + bestK;
    else p.tag = tagOfWidth(width);
    p.totalBits = 4 + best;
    return p;
}

struct PlaneStats {
    uint64_t payloadBits = 0;
    uint64_t rowFlags = 0, rowCopiedRows = 0;
    uint64_t fullBlocks = 0, tailBlocks = 0, tailSamples = 0;
    uint64_t tailUpBlocks = 0;
    uint64_t leftBlocks = 0, upBlocks = 0, zeroRunBlocks = 0;
    uint64_t leftFixed[8] = {}, leftRice[6] = {}, leftTag14 = 0;
    uint64_t upFixed[8] = {}, upRice[6] = {}, upTag14 = 0;
    uint64_t tailFixed[8] = {}, tailRice[6] = {}, tailTag14 = 0;
    uint64_t runShortTags = 0, runLongTokens = 0, runTokens256 = 0;
    uint64_t runSegments = 0, maxRunBlocks = 0;
};

struct YuvaStats {
    PlaneStats plane[4];
    uint64_t payloadBits = 0, payloadBytes = 0, padBits = 0, totalBytes = 0;
};

class PayloadWriter {
public:
    explicit PayloadWriter(ByteSink& sink) : sink_(&sink), buf_(64u * 1024u, 0) {}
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

inline void writeGh(PayloadWriter& bw, const uint8_t* u, int n, const GhPlan& p) {
    if (p.tag14) {
        bw.put(14, 4);
        for (int i = 0; i < n; ++i) {
            const uint32_t v = u[i];
            if (v < 4) {
                bw.putZero((int)v);
                bw.put(1, 1);
            } else {
                bw.putZero(4);
                bw.put(v, 8);
            }
        }
    } else if (p.riceK >= 0) {
        const int k = p.riceK;
        bw.put((uint32_t)(8 + k), 4);
        const uint32_t mask = k ? ((1u << k) - 1u) : 0u;
        for (int i = 0; i < n; ++i) {
            const uint32_t v = u[i];
            bw.putZero((int)(v >> k));
            bw.put(1, 1);
            if (k) bw.put(v & mask, k);
        }
    } else {
        bw.put((uint32_t)p.tag, 4);
        if (p.width) for (int i = 0; i < n; ++i) bw.put(u[i], p.width);
    }
}

inline void addModeStat(uint64_t fixed[8], uint64_t rice[6], uint64_t& tag14, const GhPlan& p) {
    if (p.tag14) ++tag14;
    else if (p.riceK >= 0) ++rice[p.riceK];
    else ++fixed[p.tag];
}
inline void countMode(uint64_t fixed[8], uint64_t rice[6], uint64_t& tag14, int tag) {
    if (tag < 8) ++fixed[tag];
    else if (tag < 14) ++rice[tag - 8];
    else ++tag14;
}

// Encode one plane (shared by Y, U, V and A).  Reads ph rows of pw bytes, each
// exactly once, compares each row after the first with the cached previous row,
// writes the row flag, then the zero-RUN/GH-block payload for that row.
inline Status encodePlane(uint32_t pw, uint32_t ph, RowSource& source, PayloadWriter& bw,
                          std::vector<uint8_t>& prevRow, std::vector<uint8_t>& curRow,
                          PlaneStats& ps) {
    if (pw == 0u || ph == 0u) return ERR_DIMENSIONS;
    for (uint32_t y = 0; y < ph; ++y) {
        if (!source.read(curRow.data(), pw)) return ERR_IO;
        if (y > 0u) {
            ++ps.rowFlags;
            const bool copyRow = (std::memcmp(curRow.data(), prevRow.data(), pw) == 0);
            bw.put(copyRow ? 1u : 0u, 1);
            if (copyRow) {
                ++ps.rowCopiedRows;
                std::swap(prevRow, curRow);
                continue;
            }
        }
        uint64_t pendingRun = 0;
        auto flushRun = [&]() {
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
            const int n = (int)((pw - x < 16u) ? (pw - x) : 16u);
            uint8_t ul[16] = {}, uu[16] = {};
            int ml = 0;
            int prev = x == 0 ? 0 : curRow[x - 1];
            for (int j = 0; j < n; ++j) {
                const int s = curRow[x + (uint32_t)j];
                const int vl = zigzagRaw(s - prev);
                prev = s;
                ul[j] = (uint8_t)vl;
                ml |= vl;
                if (y > 0) uu[j] = (uint8_t)zigzagRaw(s - prevRow[x + (uint32_t)j]);
            }
            if (n == 16) {
                ++ps.fullBlocks;
                if (ml == 0) {
                    if (pendingRun == 0) ++ps.runSegments;
                    ++pendingRun;
                    if (pendingRun > ps.maxRunBlocks) ps.maxRunBlocks = pendingRun;
                    ++ps.zeroRunBlocks;
                    continue;
                }
                if (pendingRun) flushRun();
                const GhPlan lm = analyzeGh(ul, 16);
                bool takeUp = false;
                GhPlan um;
                if (y > 0) {
                    um = analyzeGh(uu, 16);
                    if (um.totalBits + 5 < lm.totalBits) takeUp = true;
                }
                if (takeUp) {
                    bw.put(15, 4); bw.put(1, 1);
                    writeGh(bw, uu, 16, um);
                    addModeStat(ps.upFixed, ps.upRice, ps.upTag14, um);
                    ++ps.upBlocks;
                } else {
                    writeGh(bw, ul, 16, lm);
                    addModeStat(ps.leftFixed, ps.leftRice, ps.leftTag14, lm);
                    ++ps.leftBlocks;
                }
            } else {
                if (pendingRun) flushRun();
                ++ps.tailBlocks;
                ps.tailSamples += (uint64_t)n;
                const GhPlan lm = analyzeGh(ul, n);
                bool takeUp = false;
                GhPlan um;
                if (y > 0) {
                    um = analyzeGh(uu, n);
                    if (um.totalBits + 5 < lm.totalBits) takeUp = true;
                }
                if (takeUp) {
                    bw.put(15, 4); bw.put(1, 1);
                    writeGh(bw, uu, n, um);
                    addModeStat(ps.tailFixed, ps.tailRice, ps.tailTag14, um);
                    ++ps.tailUpBlocks;
                } else {
                    writeGh(bw, ul, n, lm);
                    addModeStat(ps.tailFixed, ps.tailRice, ps.tailTag14, lm);
                }
                break;
            }
        }
        if (pendingRun) flushRun();
        std::swap(prevRow, curRow);
    }
    return OK;
}

// Streaming, single-pass YUVA420P encoder.  It consumes rows in the order
// Y rows, U rows, V rows, A rows; only two width-byte row buffers and a 64 KiB
// payload buffer are allocated per frame.  Header is written first, payload is
// only appended, tail is written last (no pre-scan, no backfill).
inline Status encodeYuva10(uint32_t width, uint32_t height, RowSource& source, ByteSink& sink,
                           YuvaStats* stats_out = nullptr) {
    if (width == 0u || height == 0u || width > kMaxDimension || height > kMaxDimension) return ERR_DIMENSIONS;
    const uint32_t cw = (width + 1u) / 2u, ch = (height + 1u) / 2u;
    uint64_t raw_bytes = 0;
    if (!raw_bytes_for_yuva10(width, height, &raw_bytes)) return ERR_DIMENSIONS;
    uint8_t header[kHeaderBytes];
    put_qna9v2_header(header, width, height);
    if (!sink.write(header, kHeaderBytes)) return ERR_IO;
    PayloadWriter bw(sink);
    YuvaStats st;
    std::vector<uint8_t> prevRow(width, 0u), curRow(width, 0u);
    const uint32_t pws[4] = {width, cw, cw, width};
    const uint32_t phs[4] = {height, ch, ch, height};
    for (int c = 0; c < 4; ++c) {
        const uint64_t plane_bits_start = bw.bits();
        const Status s = encodePlane(pws[c], phs[c], source, bw, prevRow, curRow, st.plane[c]);
        if (s != OK) return s;
        st.plane[c].payloadBits = bw.bits() - plane_bits_start;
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

class Yuva10BitReader {
public:
    Yuva10BitReader(const uint8_t* data, uint64_t totalBits)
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

inline Status decodeGhBody(Yuva10BitReader& br, int tag, uint8_t* row, const uint8_t* above,
                           uint32_t x, int n) {
    if (tag < 0 || tag > 14) return ERR_NESTED;
    int prev = above ? 0 : (x == 0 ? 0 : row[x - 1]);
    auto putSample = [&](int i, uint32_t u) {
        const int d = unzigzag(u);
        const int val = above ? ((int)above[x + (uint32_t)i] + d) : (prev + d);
        row[x + (uint32_t)i] = (uint8_t)val;
        if (!above) prev = (int)row[x + (uint32_t)i];
    };
    if (tag < 8) {
        const int ww = kWidths[tag];
        for (int i = 0; i < n; ++i) {
            uint32_t u = 0;
            if (ww && !br.get(ww, u)) return ERR_BITS;
            putSample(i, u);
        }
    } else if (tag == 14) {
        for (int i = 0; i < n; ++i) {
            int zeros = 0;
            while (zeros < 4) {
                uint32_t bit = 0;
                if (!br.get(1, bit)) return ERR_BITS;
                if (bit) break;
                ++zeros;
            }
            uint32_t u = 0;
            if (zeros < 4) {
                u = (uint32_t)zeros;
            } else {
                if (!br.get(8, u)) return ERR_BITS;
                if (u < 4u) return ERR_TAG14_CANONICAL;
            }
            putSample(i, u);
        }
    } else {
        const int k = tag - 8;  // 0..5 only; k=6 (old plain Rice) does not exist in v2
        for (int i = 0; i < n; ++i) {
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
            putSample(i, u);
        }
    }
    return OK;
}

// Decode one plane (shared by Y, U, V and A) from the shared bit reader.
inline Status decodePlane(Yuva10BitReader& br, uint32_t pw, uint32_t ph, uint8_t* plane,
                          std::vector<uint8_t>& prevRow, std::vector<uint8_t>& curRow,
                          PlaneStats& ps) {
    if (pw == 0u || ph == 0u) return ERR_DIMENSIONS;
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
        uint64_t curZero = 0;
        auto zeroBlock = [&]() {
            if (curZero == 0) ++ps.runSegments;
            ++curZero;
            if (curZero > ps.maxRunBlocks) ps.maxRunBlocks = curZero;
            ++ps.zeroRunBlocks;
        };
        for (uint32_t x = 0; x < pw; x += 16u) {
            const int n = (int)((pw - x < 16u) ? (pw - x) : 16u);
            if (n < 16) {
                if (runRemaining != 0) return ERR_RUN;
                uint32_t tag = 0;
                if (!br.get(4, tag)) return ERR_BITS;
                if (tag == 15u) {
                    uint32_t ext = 0;
                    if (!br.get(1, ext)) return ERR_BITS;
                    if (ext == 0u) return ERR_RUN;  // RUN over zero remaining full blocks
                    if (y == 0u) return ERR_PREFIX;
                    uint32_t bodyTag = 0;
                    if (!br.get(4, bodyTag)) return ERR_BITS;
                    if (bodyTag == 15u) return ERR_NESTED;
                    const Status s = decodeGhBody(br, (int)bodyTag, curRow.data(), prevRow.data(), x, n);
                    if (s != OK) return s;
                    ++ps.tailUpBlocks;
                    countMode(ps.tailFixed, ps.tailRice, ps.tailTag14, (int)bodyTag);
                } else {
                    const Status s = decodeGhBody(br, (int)tag, curRow.data(), nullptr, x, n);
                    if (s != OK) return s;
                    countMode(ps.tailFixed, ps.tailRice, ps.tailTag14, (int)tag);
                }
                ++ps.tailBlocks;
                ps.tailSamples += (uint64_t)n;
                break;
            }
            if (runRemaining > 0) {
                const int prev = x == 0 ? 0 : curRow[x - 1];
                std::memset(curRow.data() + x, prev, 16);
                --runRemaining;
                ++ps.fullBlocks;
                zeroBlock();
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
                    ++ps.runLongTokens;
                    if (count == 256u) ++ps.runTokens256;
                    ++ps.fullBlocks;
                    zeroBlock();
                } else {
                    if (y == 0u) return ERR_PREFIX;
                    uint32_t bodyTag = 0;
                    if (!br.get(4, bodyTag)) return ERR_BITS;
                    if (bodyTag == 15u) return ERR_NESTED;
                    const Status s = decodeGhBody(br, (int)bodyTag, curRow.data(), prevRow.data(), x, 16);
                    if (s != OK) return s;
                    ++ps.fullBlocks;
                    ++ps.upBlocks;
                    countMode(ps.upFixed, ps.upRice, ps.upTag14, (int)bodyTag);
                    curZero = 0;
                }
            } else {
                const Status s = decodeGhBody(br, (int)tag, curRow.data(), nullptr, x, 16);
                if (s != OK) return s;
                ++ps.fullBlocks;
                if (tag == 0u) {
                    ++ps.runShortTags;
                    zeroBlock();
                } else {
                    ++ps.leftBlocks;
                    countMode(ps.leftFixed, ps.leftRice, ps.leftTag14, (int)tag);
                    curZero = 0;
                }
            }
        }
        if (runRemaining != 0) return ERR_RUN;
        std::memcpy(plane + (size_t)y * pw, curRow.data(), pw);
        std::swap(prevRow, curRow);
    }
    return OK;
}

// Decode one complete QNA9 v2 YUVA420P stream into the caller's Y|U|V|A buffer.
inline Status decodeYuva10(const uint8_t* stream, size_t size, uint8_t* raw, size_t raw_cap,
                           size_t* raw_len_out, YuvaStats* stats_out = nullptr) {
    if (raw_len_out) *raw_len_out = 0;
    if (stream == nullptr) return ERR_ARG;
    if (size < 4u) return ERR_TRUNCATED;
    if (std::memcmp(stream, kMagic, 4u) != 0) return ERR_MAGIC;
    if (size < kHeaderBytes) return ERR_TRUNCATED;
    if (crc32_ieee(stream, 16u) != get32le(stream + 16)) return ERR_HEADER_CRC;
    if (stream[4] != kVersion) return ERR_VERSION;
    if (stream[7] != (uint8_t)kHeaderBytes) return ERR_HEADER_BYTES;
    if (stream[5] != kLayoutYuva420p) return ERR_LAYOUT;
    if (stream[6] != kFlags) return ERR_FLAGS;
    const uint32_t width = get32le(stream + 8);
    const uint32_t height = get32le(stream + 12);
    if (width == 0u || height == 0u || width > kMaxDimension || height > kMaxDimension)
        return ERR_DIMENSIONS;
    uint64_t raw64 = 0;
    if (!raw_bytes_for_yuva10(width, height, &raw64)) return ERR_DIMENSIONS;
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
    Yuva10BitReader br(payload, payloadBits);
    YuvaStats st;
    st.payloadBits = payloadBits;
    st.payloadBytes = payloadBytes;
    st.padBits = payloadBytes * 8u - payloadBits;
    st.totalBytes = size;
    std::vector<uint8_t> prevRow(width, 0u), curRow(width, 0u);
    for (int c = 0; c < 4; ++c) {
        const uint64_t plane_bits_start = br.bitsRead();
        const Status s = decodePlane(br, pws[c], phs[c], planePtr[c], prevRow, curRow, st.plane[c]);
        if (s != OK) return s;
        st.plane[c].payloadBits = br.bitsRead() - plane_bits_start;
    }
    if (br.bitsRead() != payloadBits) return ERR_BITS;
    if (stats_out) *stats_out = st;
    return OK;
}

}  // namespace qna9v2

#endif  // QN_YUVA10_HPP
