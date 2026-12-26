// mem10: fixed-history streaming / zero-history whole-image prototype for
//   YUV9 flags=7 (QNY9 v2 layout 0, I420, three planes)
//   YUVA10 (QNA9 v2 layout 1, YUVA420P, four planes Y,U,V,A, flags 7)
// Research prototype only; all working buffers are caller-provided (no heap in
// the codec core). It is NOT a drop-in replacement for the round-9 codecs.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <string>
#include <utility>

namespace mem10 {

enum class Container : uint8_t { YUV9 = 0, YUVA10 = 1 };

constexpr uint32_t kMaxWidth = 65536u;
constexpr uint32_t kMaxHeightYuv9 = 65536u;
constexpr uint32_t kMaxHeightYuva10 = 1u << 24;
constexpr size_t kHistoryBytes = 65536u;            // fixed history window; w <= 65536
constexpr size_t kDefaultOutStageBytes = 65536u;    // optional output-bit staging
constexpr uint64_t kMaxRawBytes = 256ull << 20;

struct CodecError : public std::runtime_error {
    std::string code;
    explicit CodecError(std::string c, const std::string& detail = {})
        : std::runtime_error(detail.empty() ? c : c + ": " + detail), code(std::move(c)) {}
};

struct ByteSink {
    virtual ~ByteSink() = default;
    virtual void write(const uint8_t* data, size_t n) = 0;
};

struct RowSource {
    virtual ~RowSource() = default;
    virtual void read(uint8_t* dst, size_t len) = 0;
};

struct EncodeStats {
    uint64_t payloadBits = 0, payloadBytes = 0, padBits = 0, totalBytes = 0;
    uint64_t rows = 0, copiedRows = 0, rowFlagBits = 0;
    uint64_t stagePeakBytes = 0, stageCapacityBytes = 0;
    uint64_t inputSamplesRead = 0; // current-row samples read through the audited accessor
    uint8_t flags = 7;
};

struct DecodeStats {
    uint64_t rows = 0, copiedRows = 0, rowFlagBits = 0;
    uint64_t payloadBits = 0, payloadBytes = 0;
    uint8_t flags = 7;
};

// Buffer layout for streaming borrowed-row encoder. Pointers/capacities are
// caller-provided; nothing here is allocated by the core.
struct EncodeWorkspace {
    uint8_t* history = nullptr;   // streaming only: one row window, fixed 65,536 B for w<=65536
    size_t historyCap = 0;
    uint8_t* rowStage = nullptr;  // strictOnce only: row payload bit staging (<= 67,584 B at w=65536)
    size_t rowStageCap = 0;
    uint8_t* outBuf = nullptr;    // optional output bit staging (0 cap = unbuffered sink writes)
    size_t outBufCap = 0;
    bool strictOnce = true;
};

struct ParsedStream {
    Container fmt = Container::YUV9;
    uint32_t width = 0, height = 0, cw = 0, ch = 0, planes = 0;
    uint64_t rawBytes = 0, payloadBits = 0, payloadBytes = 0;
    const uint8_t* payload = nullptr;
};

struct DecodedInfo {
    Container fmt = Container::YUV9;
    uint32_t width = 0, height = 0, cw = 0, ch = 0;
    uint64_t rawBytes = 0, payloadBits = 0;
    DecodeStats stats;
};

inline uint32_t rd32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
inline uint64_t rd64(const uint8_t* p) {
    return (uint64_t)rd32(p) | ((uint64_t)rd32(p + 4) << 32);
}
inline void wr32(uint8_t* p, uint32_t v) {
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}
inline void wr64(uint8_t* p, uint64_t v) {
    wr32(p, (uint32_t)v); wr32(p + 4, (uint32_t)(v >> 32));
}

struct Crc32 {
    uint32_t state = 0xFFFFFFFFu;
    static const uint32_t* table() {
        static const uint32_t* t = [] {
            static uint32_t a[256];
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
        const uint32_t* t = table();
        uint32_t c = state;
        for (size_t i = 0; i < n; ++i) c = t[(c ^ p[i]) & 0xFFu] ^ (c >> 8);
        state = c;
    }
    inline uint32_t digest() const { return state ^ 0xFFFFFFFFu; }
};
inline uint32_t crc32Bytes(const uint8_t* p, size_t n) { Crc32 c; c.update(p, n); return c.digest(); }

inline int widthOf(int v) {
    return v == 0 ? 0 : v < 4 ? 2 : v < 8 ? 3 : v < 16 ? 4 : v < 32 ? 5 : v < 64 ? 6 : v < 128 ? 7 : 8;
}
inline constexpr int kWidths[8] = {0, 2, 3, 4, 5, 6, 7, 8};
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

// Per-row payload upper bound (bits, excluding the leading COPY_ROW bit):
//   each full 16-sample block is at most 4+16*8 = 132 bits;
//   a short tail n in 1..15 is at most 4+8*n bits;
//   zero-RUN tokens are no larger than the blocks they replace.
// With w<=65536 the maximum is exactly 132*4096 = 540,672 bits = 67,584 B.
constexpr uint64_t maxRowPayloadBits(uint32_t w) {
    const uint64_t full = w / 16u, rem = w % 16u;
    return full * 132u + (rem ? 4u + 8u * rem : 0u);
}
constexpr size_t maxRowStageBytes(uint32_t w) { return (size_t)((maxRowPayloadBits(w) + 7u) / 8u); }
inline constexpr size_t kMaxRowStageBytes = 67584u;
static_assert(maxRowStageBytes(65536u) == kMaxRowStageBytes, "row stage bound");
static_assert(maxRowStageBytes(65535u) <= kMaxRowStageBytes, "row stage bound 65535");

inline uint64_t rawBytesFor(Container fmt, uint32_t w, uint32_t h) {
    const uint64_t cw = ((uint64_t)w + 1u) / 2u, ch = ((uint64_t)h + 1u) / 2u;
    const uint64_t ys = (uint64_t)w * h, cs = cw * ch;
    return fmt == Container::YUV9 ? ys + 2u * cs : 2u * ys + 2u * cs;
}
inline uint64_t checkedRawBytes(Container fmt, uint32_t w, uint32_t h) {
    if (w == 0 || h == 0) throw CodecError("bad_dimensions");
    if (w > kMaxWidth) throw CodecError("dimension_limit");
    const uint32_t maxH = fmt == Container::YUV9 ? kMaxHeightYuv9 : kMaxHeightYuva10;
    if (h > maxH) throw CodecError("dimension_limit");
    const uint64_t raw = rawBytesFor(fmt, w, h);
    if (raw > kMaxRawBytes) throw CodecError("capacity_exceeded");
    if (fmt == Container::YUV9 && raw > 0xFFFFFFFFull) throw CodecError("size_overflow");
    return raw;
}

// ---- append-only output bit writer with optional output staging -------------
class BitWriter {
public:
    void begin(ByteSink& sink, uint8_t* buf, size_t cap, Crc32* crc = nullptr) {
        if (cap && !buf) throw CodecError("bad_out_stage");
        sink_ = &sink; buf_ = buf; cap_ = cap; crc_ = crc;
        blen_ = 0; acc_ = 0; nbits_ = 0; bits_ = 0; bytes_ = 0;
    }
    inline void put(uint32_t v, int n) {
        if (n <= 0) return;
        if (n > 32) throw CodecError("bad_bit_width");
        const uint64_t mask = n >= 32 ? 0xFFFFFFFFull : ((1ull << n) - 1ull);
        acc_ |= ((uint64_t)v & mask) << nbits_;
        nbits_ += n;
        bits_ += (uint64_t)n;
        while (nbits_ >= 8) { emitByte((uint8_t)(acc_ & 0xFFu)); acc_ >>= 8; nbits_ -= 8; }
    }
    inline void putZero(int n) { while (n >= 32) { put(0, 32); n -= 32; } if (n > 0) put(0, n); }
    inline void putByte(uint8_t b) { put((uint32_t)b, 8); }
    void finish() {
        if (nbits_ > 0) { emitByte((uint8_t)(acc_ & 0xFFu)); acc_ = 0; nbits_ = 0; }
        flushBuffer();
    }
    uint64_t bits() const { return bits_; }
    uint64_t bytes() const { return bytes_; }
private:
    inline void emitByte(uint8_t b) {
        ++bytes_;
        if (cap_ == 0) {
            if (crc_) crc_->update(&b, 1);
            sink_->write(&b, 1);
            return;
        }
        buf_[blen_++] = b;
        if (blen_ == cap_) flushBuffer();
    }
    void flushBuffer() {
        if (blen_ == 0) return;
        if (crc_) crc_->update(buf_, blen_);
        sink_->write(buf_, blen_);
        blen_ = 0;
    }
    ByteSink* sink_ = nullptr;
    uint8_t* buf_ = nullptr;
    size_t cap_ = 0, blen_ = 0;
    Crc32* crc_ = nullptr;
    uint64_t acc_ = 0, bits_ = 0, bytes_ = 0;
    int nbits_ = 0;
};

// ---- row payload staging (output staging, not history) --------------------
// Needed for the strict single-read borrowed-row encoder: COPY_ROW precedes
// all block bits but is known only after the entire row was compared.
class RowStage {
public:
    void begin(uint8_t* data, size_t cap) {
        if (!data || cap == 0) throw CodecError("row_stage_capacity");
        data_ = data; cap_ = cap; len_ = 0; acc_ = 0; nbits_ = 0; bits_ = 0; overflow_ = false;
    }
    inline void put(uint32_t v, int n) {
        if (n <= 0) return;
        if (n > 32) throw CodecError("bad_bit_width");
        const uint64_t mask = n >= 32 ? 0xFFFFFFFFull : ((1ull << n) - 1ull);
        acc_ |= ((uint64_t)v & mask) << nbits_;
        nbits_ += n;
        bits_ += (uint64_t)n;
        while (nbits_ >= 8) { emitByte((uint8_t)(acc_ & 0xFFu)); acc_ >>= 8; nbits_ -= 8; }
    }
    inline void putZero(int n) { while (n >= 32) { put(0, 32); n -= 32; } if (n > 0) put(0, n); }
    uint64_t bits() const { return bits_; }
    size_t bytes() const { return len_; } // complete staged bytes (partial bits in acc_)
    bool overflow() const { return overflow_; }
    void reset() { len_ = 0; acc_ = 0; nbits_ = 0; bits_ = 0; overflow_ = false; }
    template <class W> void flushTo(W& w) {
        if (overflow_) throw CodecError("row_stage_overflow");
        for (size_t i = 0; i < len_; ++i) w.putByte(data_[i]);
        if (nbits_ > 0) w.put((uint32_t)acc_, nbits_);
    }
private:
    inline void emitByte(uint8_t b) {
        if (len_ >= cap_) { overflow_ = true; return; }
        data_[len_++] = b;
    }
    uint8_t* data_ = nullptr;
    size_t cap_ = 0, len_ = 0;
    uint64_t acc_ = 0, bits_ = 0;
    int nbits_ = 0;
    bool overflow_ = false;
};

struct GhPlan { int riceK = -1; bool truncRice = false; int width = 0; int tag = 0; int totalBits = 0; };

// flags7 fixed: tag14 truncated Rice replaces k=6; available k=0..5.
inline GhPlan analyzeGh(const uint8_t* u, int n) {
    int m = 0; int sums[6] = {}; int lim = 0;
    for (int i = 0; i < n; ++i) {
        const int v = u[i];
        m |= v;
        for (int k = 0; k < 6; ++k) sums[k] += v >> k;
        lim += v < 4 ? v + 1 : 12;
    }
    const int width = widthOf(m);
    int best = n * width; int bestK = -1; bool bestTrunc = false;
    for (int k = 0; k <= 5; ++k) {
        const int c = n * (1 + k) + sums[k];
        if (c < best) { best = c; bestK = k; bestTrunc = false; }
    }
    if (lim < best) { best = lim; bestK = -1; bestTrunc = true; }
    GhPlan p; p.riceK = bestK; p.truncRice = bestTrunc; p.width = width;
    if (bestTrunc) p.tag = 14; else if (bestK >= 0) p.tag = 8 + bestK; else p.tag = tagOfWidth(width);
    p.totalBits = 4 + best;
    return p;
}

template <class Writer>
inline void writeGh(Writer& bw, const uint8_t* u, int n, const GhPlan& p) {
    if (p.truncRice) {
        bw.put(14, 4);
        for (int i = 0; i < n; ++i) {
            const uint32_t v = u[i];
            if (v < 4) { bw.putZero((int)v); bw.put(1, 1); }
            else { bw.putZero(4); bw.put(v, 8); }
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

// ---- row access policies (all current-row sample accesses go via sample()) -
struct WholeRowAccess {
    const uint8_t* cur;
    const uint8_t* up; // previous input row, or nullptr on y=0
    uint64_t* reads;   // optional counter of current-row sample reads
    inline uint8_t sample(uint32_t i) { if (reads) ++*reads; return cur[i]; }
    inline uint8_t above(uint32_t i, uint8_t /*s*/) { return up ? up[i] : (uint8_t)0; }
};
struct OwnedRowAccess {
    const uint8_t* cur; const uint8_t* up;
    inline uint8_t sample(uint32_t i) { return cur[i]; }
    inline uint8_t above(uint32_t i, uint8_t /*s*/) { return up ? up[i] : (uint8_t)0; }
};
// History row updated in place after its old value is consumed: one row only.
struct BorrowedRowAccess {
    const uint8_t* cur;
    uint8_t* hist;
    uint64_t* reads;
    inline uint8_t sample(uint32_t i) { if (reads) ++*reads; return cur[i]; }
    inline uint8_t above(uint32_t i, uint8_t s) { const uint8_t old = hist[i]; hist[i] = s; return old; }
};

// One-pass row encoder over a RowAccess policy. sample(i) is called exactly once
// per current-row position. If sameOut != nullptr, it accumulates whole-row
// equality against `above` (for y>0). Writes all row payload bits to Writer.
template <class Access, class Writer>
inline void encodeRowPayload(Access& ra, uint32_t pw, bool yPositive, Writer& w, bool* sameOut) {
    uint64_t pendingRun = 0;
    auto flushRun = [&]() {
        while (pendingRun > 0) {
            if (pendingRun >= 256) { w.put(15, 4); w.put(0, 1); w.put(255, 8); pendingRun -= 256; }
            else if (pendingRun >= 4) { w.put(15, 4); w.put(0, 1); w.put((uint32_t)(pendingRun - 1), 8); pendingRun = 0; }
            else { while (pendingRun > 0) { w.put(0, 4); --pendingRun; } }
        }
    };
    int prev = 0;
    for (uint32_t x = 0; x < pw; x += 16u) {
        const uint32_t n = pw - x < 16u ? pw - x : 16u;
        uint8_t ul[16] = {}, uu[16] = {};
        int ml = 0;
        for (uint32_t j = 0; j < n; ++j) {
            const uint32_t i = x + j;
            const uint8_t s = ra.sample(i);
            const uint8_t a = ra.above(i, s);
            const int vl = zigzagRaw((int)s - prev);
            prev = (int)s;
            ul[j] = (uint8_t)vl; ml |= vl;
            if (yPositive) {
                uu[j] = (uint8_t)zigzagRaw((int)s - (int)a);
                if (sameOut && s != a) *sameOut = false;
            }
        }
        if (n == 16u) {
            if (ml == 0) { ++pendingRun; continue; }
            if (pendingRun) flushRun();
            const GhPlan lm = analyzeGh(ul, 16);
            bool takeUp = false; GhPlan um;
            if (yPositive) { um = analyzeGh(uu, 16); if (um.totalBits + 5 < lm.totalBits) takeUp = true; }
            if (takeUp) { w.put(15, 4); w.put(1, 1); writeGh(w, uu, 16, um); }
            else writeGh(w, ul, 16, lm);
        } else {
            if (pendingRun) flushRun();
            const GhPlan lm = analyzeGh(ul, (int)n);
            bool takeUp = false; GhPlan um;
            if (yPositive) { um = analyzeGh(uu, (int)n); if (um.totalBits + 5 < lm.totalBits) takeUp = true; }
            if (takeUp) { w.put(15, 4); w.put(1, 1); writeGh(w, uu, (int)n, um); }
            else writeGh(w, ul, (int)n, lm);
        }
    }
    if (pendingRun) flushRun();
}

// ---- container writer ------------------------------------------------------
class StreamEncoderCore {
public:
    void begin(Container fmt, uint32_t w, uint32_t h, uint8_t flags, ByteSink& sink,
               uint8_t* outBuf, size_t outBufCap) {
        if (flags != 7) throw CodecError("unsupported_flags");
        fmt_ = fmt; w_ = w; h_ = h; sink_ = &sink; payloadCrc_ = Crc32();
        uint8_t header[20] = {};
        if (fmt == Container::YUV9) {
            const uint64_t raw = rawBytesFor(fmt, w, h);
            header[0] = 'Q'; header[1] = 'N'; header[2] = 'Y'; header[3] = '9';
            header[4] = 2; header[5] = 0; header[6] = flags; header[7] = 0;
            wr32(header + 8, w); wr32(header + 12, h); wr32(header + 16, (uint32_t)raw);
            crc_ = Crc32(); crc_.update(header, 20);
            sink.write(header, 20);
            writer_.begin(sink, outBuf, outBufCap, &crc_);
        } else {
            header[0] = 'Q'; header[1] = 'N'; header[2] = 'A'; header[3] = '9';
            header[4] = 2; header[5] = 1; header[6] = flags; header[7] = 20;
            wr32(header + 8, w); wr32(header + 12, h);
            wr32(header + 16, crc32Bytes(header, 16));
            sink.write(header, 20);
            writer_.begin(sink, outBuf, outBufCap, &payloadCrc_);
        }
        begun_ = true; finished_ = false;
    }
    void finish(EncodeStats& st) {
        if (!begun_ || finished_) throw CodecError("bad_finish");
        writer_.finish();
        const uint64_t bits = writer_.bits(), bytes = writer_.bytes();
        uint8_t tail[12] = {};
        if (fmt_ == Container::YUV9) {
            if (bits > 0xFFFFFFFFull) throw CodecError("payload_too_large");
            const uint64_t total = 20u + bytes + 12u;
            if (total > 0xFFFFFFFFull) throw CodecError("stream_too_large");
            wr32(tail, (uint32_t)bits); wr32(tail + 4, (uint32_t)total);
            crc_.update(tail, 8); wr32(tail + 8, crc_.digest());
        } else {
            wr64(tail, bits); wr32(tail + 8, payloadCrc_.digest());
        }
        sink_->write(tail, 12);
        st.payloadBits = bits; st.payloadBytes = bytes; st.padBits = bytes * 8u - bits;
        st.totalBytes = 20u + bytes + 12u; st.flags = 7;
        finished_ = true;
    }
    BitWriter& writer() { return writer_; }
    Container fmt() const { return fmt_; }
    bool finished() const { return finished_; }
private:
    Container fmt_ = Container::YUV9;
    uint32_t w_ = 0, h_ = 0;
    ByteSink* sink_ = nullptr;
    Crc32 crc_, payloadCrc_;
    BitWriter writer_;
    bool begun_ = false, finished_ = false;
};

inline void encodePlaneDims(Container fmt, uint32_t w, uint32_t h, uint32_t& cw, uint32_t& ch, int& planes) {
    cw = (w + 1u) / 2u; ch = (h + 1u) / 2u; planes = fmt == Container::YUV9 ? 3 : 4;
}
// ---- streaming borrowed-row encoder (one fixed history row) ----------------
// strictOnce=true: each caller-row sample is read exactly once; the row's
// payload bits are staged (RowStage) until equality is known. History is
// updated in place during that single pass.
// strictOnce=false: a two-pass reference variant (memcmp then encode) that
// reads non-copy rows twice and needs no row staging; not a strict-once mode.
class RowEncoder {
public:
    RowEncoder() = default;
    RowEncoder(const RowEncoder&) = delete;
    RowEncoder& operator=(const RowEncoder&) = delete;

    void begin(Container fmt, uint32_t w, uint32_t h, ByteSink& sink, const EncodeWorkspace& ws) {
        const uint64_t raw = checkedRawBytes(fmt, w, h); (void)raw;
        if (!ws.history || ws.historyCap < (size_t)w) throw CodecError("history_capacity");
        strict_ = ws.strictOnce;
        if (strict_ && (!ws.rowStage || ws.rowStageCap < maxRowStageBytes(w))) throw CodecError("row_stage_capacity");
        if (ws.outBufCap && !ws.outBuf) throw CodecError("bad_out_stage");
        fmt_ = fmt; w_ = w; h_ = h;
        encodePlaneDims(fmt, w, h, cw_, ch_, planes_);
        hist_ = ws.history; histCap_ = ws.historyCap;
        stageBuf_ = ws.rowStage; stageCap_ = ws.rowStageCap;
        plane_ = 0; y_ = 0; pw_ = w; ph_ = h;
        st_ = EncodeStats(); st_.stageCapacityBytes = (uint64_t)stageCap_;
        reads_ = nullptr; auditReads_ = 0;
        rowsExpected_ = (uint64_t)h + 2ull * ch_ + (fmt == Container::YUVA10 ? (uint64_t)h : 0ull);
        out_.begin(fmt, w, h, 7, sink, ws.outBuf, ws.outBufCap);
        started_ = true; finished_ = false;
    }

    void setReadAuditCounter(uint64_t* counter) { reads_ = counter; }

    void push_row(const uint8_t* row, size_t len) {
        if (!started_ || finished_) throw CodecError("not_started_or_finished");
        if (plane_ >= planes_) throw CodecError("too_many_rows");
        if (!row) throw CodecError("bad_row");
        if (len != (size_t)pw_) throw CodecError("invalid_row_length");
        const bool yPos = y_ > 0;
        if (strict_) {
            stage_.begin(stageBuf_, stageCap_);
            bool same = true;
            BorrowedRowAccess ra{row, hist_, reads_};
            encodeRowPayload(ra, pw_, yPos, stage_, &same);
            if (stage_.overflow()) throw CodecError("row_stage_overflow");
            if ((uint64_t)stage_.bytes() > st_.stagePeakBytes) st_.stagePeakBytes = stage_.bytes();
            if (yPos) {
                out_.writer().put(same ? 1u : 0u, 1);
                ++st_.rowFlagBits;
                if (same) ++st_.copiedRows;
            }
            if (!(yPos && same)) stage_.flushTo(out_.writer());
        } else {
            bool same = false;
            if (yPos) {
                same = (std::memcmp(row, hist_, pw_) == 0);
                if (reads_) *reads_ += pw_; // audit: comparison pass reads the row once
                out_.writer().put(same ? 1u : 0u, 1);
                ++st_.rowFlagBits;
                if (same) ++st_.copiedRows;
            }
            if (!(yPos && same)) {
                BorrowedRowAccess ra{row, hist_, reads_};
                encodeRowPayload(ra, pw_, yPos, out_.writer(), nullptr);
            }
        }
        ++st_.rows;
        ++y_;
        if (y_ == ph_) { ++plane_; y_ = 0; if (plane_ < planes_) { pw_ = planeWidthFor(plane_); ph_ = planeHeightFor(plane_); } }
    }

    void finish() {
        if (!started_ || finished_) throw CodecError("not_started_or_finished");
        if (plane_ != planes_ || st_.rows != rowsExpected_) throw CodecError("incomplete_stream");
        out_.finish(st_);
        if (reads_) auditReads_ = *reads_;
        st_.inputSamplesRead = auditReads_;
        finished_ = true;
    }

    const EncodeStats& stats() const { return st_; }
    uint64_t auditedReads() const { return auditReads_; }

private:
    uint32_t planeWidthFor(int c) const { return (c == 1 || c == 2) ? cw_ : w_; }
    uint32_t planeHeightFor(int c) const { return (c == 1 || c == 2) ? ch_ : h_; }
    StreamEncoderCore out_;
    Container fmt_ = Container::YUV9;
    uint32_t w_ = 0, h_ = 0, cw_ = 0, ch_ = 0;
    int planes_ = 3, plane_ = 0;
    uint32_t y_ = 0, pw_ = 0, ph_ = 0;
    uint64_t rowsExpected_ = 0;
    uint8_t* hist_ = nullptr; size_t histCap_ = 0;
    uint8_t* stageBuf_ = nullptr; size_t stageCap_ = 0;
    RowStage stage_;
    bool strict_ = true, started_ = false, finished_ = false;
    uint64_t* reads_ = nullptr;
    uint64_t auditReads_ = 0;
    EncodeStats st_;
};

// ---- streaming owned-row encoder (pull; two row buffers) -------------------
// RowSource::read is called once per row (caller samples delivered once). The
// encoder owns prev and cur rows; comparing and encoding re-traverse its own
// cur copy, which is why this mode needs two rows (2w, 128 KiB at w=65536).
class OwnedRowEncoder {
public:
    OwnedRowEncoder() = default;
    OwnedRowEncoder(const OwnedRowEncoder&) = delete;
    OwnedRowEncoder& operator=(const OwnedRowEncoder&) = delete;

    void begin(Container fmt, uint32_t w, uint32_t h, ByteSink& sink,
               uint8_t* rowA, size_t capA, uint8_t* rowB, size_t capB,
               uint8_t* outBuf, size_t outBufCap) {
        checkedRawBytes(fmt, w, h);
        if (!rowA || !rowB || capA < w || capB < w) throw CodecError("row_buffer_capacity");
        if (outBufCap && !outBuf) throw CodecError("bad_out_stage");
        fmt_ = fmt; w_ = w; h_ = h;
        encodePlaneDims(fmt, w, h, cw_, ch_, planes_);
        cur_ = rowA; prev_ = rowB;
        plane_ = 0; y_ = 0; pw_ = w; ph_ = h;
        st_ = EncodeStats(); st_.stageCapacityBytes = 0;
        rowsExpected_ = (uint64_t)h + 2ull * ch_ + (fmt == Container::YUVA10 ? (uint64_t)h : 0ull);
        out_.begin(fmt, w, h, 7, sink, outBuf, outBufCap);
        started_ = true; finished_ = false;
    }

    void push_row_from(RowSource& source) {
        if (!started_ || finished_) throw CodecError("not_started_or_finished");
        if (plane_ >= planes_) throw CodecError("too_many_rows");
        source.read(cur_, pw_);
        const bool yPos = y_ > 0;
        if (yPos) {
            const bool same = (std::memcmp(cur_, prev_, pw_) == 0);
            out_.writer().put(same ? 1u : 0u, 1);
            ++st_.rowFlagBits;
            if (same) {
                ++st_.copiedRows;
                std::swap(cur_, prev_);
                advance();
                return;
            }
        }
        OwnedRowAccess ra{cur_, yPos ? prev_ : nullptr};
        encodeRowPayload(ra, pw_, yPos, out_.writer(), nullptr);
        std::swap(cur_, prev_);
        advance();
    }

    void finish() {
        if (!started_ || finished_) throw CodecError("not_started_or_finished");
        if (plane_ != planes_ || st_.rows != rowsExpected_) throw CodecError("incomplete_stream");
        out_.finish(st_);
        st_.inputSamplesRead = 0u; // external RowSource bytes are counted by the caller's RowSource
        finished_ = true;
    }
    const EncodeStats& stats() const { return st_; }

private:
    void advance() {
        ++st_.rows; ++y_;
        if (y_ == ph_) { ++plane_; y_ = 0; if (plane_ < planes_) { pw_ = (plane_ == 1 || plane_ == 2) ? cw_ : w_; ph_ = (plane_ == 1 || plane_ == 2) ? ch_ : h_; } }
    }
    StreamEncoderCore out_;
    Container fmt_ = Container::YUV9;
    uint32_t w_ = 0, h_ = 0, cw_ = 0, ch_ = 0;
    uint8_t* cur_ = nullptr; uint8_t* prev_ = nullptr;
    int planes_ = 3, plane_ = 0;
    uint32_t y_ = 0, pw_ = 0, ph_ = 0;
    uint64_t rowsExpected_ = 0;
    bool started_ = false, finished_ = false;
    EncodeStats st_;
};

// ---- whole-image encoder (zero history rows) -------------------------------
// Whole-image input already holds every row: the previous row is referenced
// directly as cur-pw (no history copy). strictOnce stages each row's payload
// bits so the current input sample is read exactly once; strictOnce=false is a
// two-pass (memcmp then encode) comparison variant that reads non-copy rows
// twice and needs no row stage.
inline EncodeStats encodeWhole(Container fmt, const uint8_t* raw, size_t rawLen,
                               uint32_t w, uint32_t h, ByteSink& sink,
                               uint8_t* rowStage, size_t rowStageCap,
                               uint8_t* outBuf, size_t outBufCap,
                               bool strictOnce = true) {
    const uint64_t rawBytes = checkedRawBytes(fmt, w, h);
    if (!raw || rawLen != (size_t)rawBytes) throw CodecError("raw_length_mismatch");
    if (strictOnce && (!rowStage || rowStageCap < maxRowStageBytes(w))) throw CodecError("row_stage_capacity");
    if (outBufCap && !outBuf) throw CodecError("bad_out_stage");
    uint32_t cw, ch; int planes; encodePlaneDims(fmt, w, h, cw, ch, planes);
    StreamEncoderCore out; out.begin(fmt, w, h, 7, sink, outBuf, outBufCap);
    EncodeStats st; st.stageCapacityBytes = strictOnce ? (uint64_t)rowStageCap : 0u;
    RowStage stage; uint64_t reads = 0; uint64_t off = 0;
    for (int c = 0; c < planes; ++c) {
        const uint32_t pw = (c == 1 || c == 2) ? cw : w;
        const uint32_t ph = (c == 1 || c == 2) ? ch : h;
        for (uint32_t y = 0; y < ph; ++y) {
            const uint8_t* cur = raw + off + (size_t)y * pw;
            const uint8_t* up = y ? cur - pw : nullptr;
            const bool yPos = y > 0;
            if (strictOnce) {
                stage.begin(rowStage, rowStageCap);
                bool same = true;
                WholeRowAccess ra{cur, up, &reads};
                encodeRowPayload(ra, pw, yPos, stage, &same);
                if (stage.overflow()) throw CodecError("row_stage_overflow");
                if ((uint64_t)stage.bytes() > st.stagePeakBytes) st.stagePeakBytes = stage.bytes();
                if (yPos) { out.writer().put(same ? 1u : 0u, 1); ++st.rowFlagBits; if (same) ++st.copiedRows; }
                if (!(yPos && same)) stage.flushTo(out.writer());
            } else {
                bool same = false;
                if (yPos) {
                    same = (std::memcmp(cur, up, pw) == 0);
                    out.writer().put(same ? 1u : 0u, 1);
                    ++st.rowFlagBits; if (same) ++st.copiedRows;
                }
                if (!(yPos && same)) {
                    WholeRowAccess ra{cur, up, nullptr};
                    encodeRowPayload(ra, pw, yPos, out.writer(), nullptr);
                }
            }
            ++st.rows;
        }
        off += (uint64_t)pw * ph;
    }
    out.finish(st);
    st.inputSamplesRead = strictOnce ? reads : 0u;
    return st;
}

// ---- bit reader ------------------------------------------------------------
class BitReader {
public:
    void begin(const uint8_t* data, uint64_t totalBits) {
        data_ = data; total_ = totalBits; bytes_ = (totalBits + 7u) / 8u;
        bytePos_ = 0; pos_ = 0; acc_ = 0; avail_ = 0;
    }
    inline uint32_t get(int n) {
        if (n == 0) return 0;
        if (n < 0 || n > 32) throw CodecError("bad_bit_width");
        if ((uint64_t)n > total_ - pos_) throw CodecError("truncated_payload");
        while (avail_ < n) {
            if (bytePos_ >= bytes_) throw CodecError("truncated_payload");
            acc_ |= (uint64_t)data_[bytePos_++] << avail_;
            avail_ += 8;
        }
        const uint32_t mask = n >= 32 ? 0xFFFFFFFFu : ((1u << n) - 1u);
        const uint32_t v = (uint32_t)(acc_ & mask);
        acc_ >>= n; avail_ -= n; pos_ += (uint64_t)n;
        return v;
    }
    uint64_t bitsRead() const { return pos_; }
    uint64_t totalBits() const { return total_; }
private:
    const uint8_t* data_ = nullptr;
    uint64_t total_ = 0, bytes_ = 0, bytePos_ = 0, pos_ = 0, acc_ = 0;
    int avail_ = 0;
};

inline void decodeGhBody(BitReader& br, int tag, uint8_t* row, const uint8_t* above,
                         uint32_t x, int n) {
    if (tag < 0 || tag > 14) throw CodecError("illegal_nested_tag");
    int prev = above ? 0 : (x == 0 ? 0 : (int)row[x - 1]);
    auto putSample = [&](int i, uint32_t u) {
        const int d = unzigzag(u);
        // In-place streaming decode passes above == row: read the old value
        // at x+i before overwriting it. For LEFT above is null and prev is new.
        const int val = above ? ((int)above[x + (uint32_t)i] + d) : (prev + d);
        row[x + (uint32_t)i] = (uint8_t)val;
        if (!above) prev = (int)row[x + (uint32_t)i];
    };
    if (tag < 8) {
        const int ww = kWidths[tag];
        for (int i = 0; i < n; ++i) {
            const uint32_t u = ww ? br.get(ww) : 0u;
            putSample(i, u);
        }
    } else if (tag == 14) {
        for (int i = 0; i < n; ++i) {
            int zeros = 0;
            while (zeros < 4 && br.get(1) == 0) ++zeros;
            uint32_t u;
            if (zeros < 4) u = (uint32_t)zeros;
            else { u = br.get(8); if (u < 4) throw CodecError("noncanonical_tag14"); }
            putSample(i, u);
        }
    } else {
        const int k = tag - 8; // 0..5; k=6 does not exist in flags7
        for (int i = 0; i < n; ++i) {
            int q = 0;
            while (br.get(1) == 0) { if (++q > 255) throw CodecError("overlong_unary"); }
            const uint32_t rem = k ? br.get(k) : 0u;
            const uint32_t u = ((uint32_t)q << k) | rem;
            if (u > 255) throw CodecError("u_out_of_range");
            putSample(i, u);
        }
    }
}

// Decoder for one non-copy row, identical for whole (cur != above) and
// in-place streaming (above == row): RUN/LEFT read newly written samples,
// UP reads old above[x+i] before writing that same position.
inline void decodeRowBody(BitReader& br, uint8_t* row, const uint8_t* above,
                          uint32_t pw, DecodeStats& st) {
    (void)st;
    uint64_t runRemaining = 0;
    for (uint32_t x = 0; x < pw; x += 16u) {
        const uint32_t n = pw - x < 16u ? pw - x : 16u;
        if (runRemaining > 0) {
            if (n < 16u) throw CodecError("run_crosses_row");
            const int prev = x == 0 ? 0 : (int)row[x - 1];
            std::memset(row + x, prev, 16);
            --runRemaining;
            continue;
        }
        const int tag = (int)br.get(4);
        if (tag == 15) {
            const int ext = (int)br.get(1);
            if (ext == 0) {
                const uint32_t count = br.get(8) + 1u;
                const uint32_t fullRemaining = (n == 16u) ? ((pw - x) / 16u) : 0u;
                if (count > fullRemaining) throw CodecError("run_crosses_row");
                const int prev = x == 0 ? 0 : (int)row[x - 1];
                std::memset(row + x, prev, 16);
                runRemaining = (uint64_t)count - 1u;
            } else {
                if (above == nullptr) throw CodecError("up_on_first_row");
                const int bodyTag = (int)br.get(4);
                if (bodyTag == 15) throw CodecError("illegal_nested_tag");
                decodeGhBody(br, bodyTag, row, above, x, (int)n);
            }
        } else {
            decodeGhBody(br, tag, row, nullptr, x, (int)n);
        }
    }
    if (runRemaining != 0) throw CodecError("run_crosses_row");
}

// ---- container reader / validator ------------------------------------------
inline ParsedStream parseStream(const uint8_t* s, size_t size) {
    if (!s || size < 32u) throw CodecError("truncated_stream");
    ParsedStream ps;
    if (std::memcmp(s, "QNY9", 4) == 0) {
        const uint32_t bits = rd32(s + size - 12u);
        const uint64_t pb = ((uint64_t)bits + 7u) / 8u;
        const uint32_t total = rd32(s + size - 8u);
        if ((uint64_t)total != (uint64_t)size) throw CodecError("length_mismatch");
        if (pb != (uint64_t)(size - 32u)) throw CodecError("length_mismatch");
        if (crc32Bytes(s, size - 4u) != rd32(s + size - 4u)) throw CodecError("crc_mismatch");
        if (s[4] != 2) throw CodecError("bad_version");
        if (s[5] != 0) throw CodecError("unsupported_layout");
        if (s[6] != 7) throw CodecError("unsupported_flags");
        if (s[7] != 0) throw CodecError("bad_reserved");
        const uint32_t w = rd32(s + 8), h = rd32(s + 12);
        const uint64_t raw = checkedRawBytes(Container::YUV9, w, h);
        if ((uint64_t)rd32(s + 16) != raw) throw CodecError("raw_size_mismatch");
        ps.fmt = Container::YUV9; ps.width = w; ps.height = h;
        ps.cw = (w + 1u) / 2u; ps.ch = (h + 1u) / 2u; ps.planes = 3;
        ps.rawBytes = raw; ps.payloadBits = bits; ps.payloadBytes = pb; ps.payload = s + 20;
        if ((bits & 7u) != 0u) {
            const uint8_t mask = (uint8_t)(0xFFu << (bits & 7u));
            if ((s[20u + (size_t)pb - 1u] & mask) != 0) throw CodecError("nonzero_padding");
        }
    } else if (std::memcmp(s, "QNA9", 4) == 0) {
        if (crc32Bytes(s, 16u) != rd32(s + 16)) throw CodecError("header_crc_mismatch");
        if (s[4] != 2) throw CodecError("bad_version");
        if (s[5] != 1) throw CodecError("unsupported_layout");
        if (s[6] != 7) throw CodecError("unsupported_flags");
        if (s[7] != 20) throw CodecError("bad_header_bytes");
        const uint32_t w = rd32(s + 8), h = rd32(s + 12);
        const uint64_t raw = checkedRawBytes(Container::YUVA10, w, h);
        const uint64_t bits = rd64(s + size - 12u);
        if (bits > 0xFFFFFFFFFFFFFFF8ull) throw CodecError("payload_overflow");
        const uint64_t pb = (bits + 7u) / 8u;
        if (pb != (uint64_t)(size - 32u)) throw CodecError("length_mismatch");
        if (crc32Bytes(s + 20, (size_t)pb) != rd32(s + size - 4u)) throw CodecError("payload_crc_mismatch");
        if ((bits & 7u) != 0u && (s[20u + (size_t)pb - 1u] >> (bits & 7u)) != 0u) throw CodecError("nonzero_padding");
        ps.fmt = Container::YUVA10; ps.width = w; ps.height = h;
        ps.cw = (w + 1u) / 2u; ps.ch = (h + 1u) / 2u; ps.planes = 4;
        ps.rawBytes = raw; ps.payloadBits = bits; ps.payloadBytes = pb; ps.payload = s + 20;
    } else {
        throw CodecError("bad_magic");
    }
    return ps;
}

inline uint32_t planeWidth(const ParsedStream& ps, int c) { return (c == 1 || c == 2) ? ps.cw : ps.width; }
inline uint32_t planeHeight(const ParsedStream& ps, int c) { return (c == 1 || c == 2) ? ps.ch : ps.height; }

// ---- whole-image decoder (zero history; previous row is in caller output) --
inline DecodedInfo decodeWhole(const uint8_t* stream, size_t size, uint8_t* out, size_t outCap) {
    const ParsedStream ps = parseStream(stream, size);
    if (!out) throw CodecError("bad_output");
    if ((uint64_t)outCap < ps.rawBytes) throw CodecError("output_too_small");
    BitReader br; br.begin(ps.payload, ps.payloadBits);
    DecodeStats st; st.payloadBits = ps.payloadBits; st.payloadBytes = ps.payloadBytes;
    uint64_t off = 0;
    for (int c = 0; c < (int)ps.planes; ++c) {
        const uint32_t pw = planeWidth(ps, c), ph = planeHeight(ps, c);
        for (uint32_t y = 0; y < ph; ++y) {
            uint8_t* cur = out + off + (size_t)y * pw;
            const uint8_t* up = y ? cur - pw : nullptr;
            if (y > 0) {
                const int bit = (int)br.get(1); ++st.rowFlagBits;
                if (bit == 1) { std::memcpy(cur, up, pw); ++st.copiedRows; ++st.rows; continue; }
            }
            decodeRowBody(br, cur, up, pw, st);
            ++st.rows;
        }
        off += (uint64_t)pw * ph;
    }
    if (br.bitsRead() != ps.payloadBits) throw CodecError("bit_length_mismatch");
    DecodedInfo info; info.fmt = ps.fmt; info.width = ps.width; info.height = ps.height;
    info.cw = ps.cw; info.ch = ps.ch; info.rawBytes = ps.rawBytes; info.payloadBits = ps.payloadBits;
    info.stats = st;
    return info;
}

// ---- in-place streaming row decoder ----------------------------------------
// next_row(row, cap): `row` is caller-owned, size >= current plane width, and
// MUST keep the row returned by the previous call of the same plane: it is
// simultaneously the output row and the single history row. COPY_ROW leaves it
// untouched; UP reads old row[x+i] before writing it; LEFT/RUN read new x-1.
// Decoder-owned history = 0. A decoder-owned fixed 65,536 B window can be
// supplied by the caller instead (decodeToSink below).
class RowDecoder {
public:
    void begin(const uint8_t* stream, size_t size) {
        ps_ = parseStream(stream, size);
        br_.begin(ps_.payload, ps_.payloadBits);
        plane_ = 0; y_ = 0;
        pw_ = planeWidth(ps_, 0); ph_ = planeHeight(ps_, 0);
        st_ = DecodeStats(); st_.payloadBits = ps_.payloadBits; st_.payloadBytes = ps_.payloadBytes;
        begun_ = true; finished_ = false;
    }
    uint32_t next_row(uint8_t* row, size_t rowCap) {
        if (!begun_ || finished_) throw CodecError("not_started_or_finished");
        if (plane_ >= (int)ps_.planes) throw CodecError("no_more_rows");
        if (!row || rowCap < pw_) throw CodecError("row_buffer_too_small");
        const bool yPos = y_ > 0;
        const uint32_t ret = pw_;
        if (yPos) {
            const int bit = (int)br_.get(1); ++st_.rowFlagBits;
            if (bit == 1) {
                // In-place COPY_ROW: the buffer already is the previous row; keep it unchanged.
                ++st_.copiedRows; ++st_.rows; advance(); return ret;
            }
        }
        decodeRowBody(br_, row, yPos ? row : nullptr, pw_, st_);
        ++st_.rows; advance(); return ret;
    }
    void finish() {
        if (!begun_ || finished_) throw CodecError("not_started_or_finished");
        if (plane_ != (int)ps_.planes || y_ != 0) throw CodecError("incomplete_stream");
        if (br_.bitsRead() != ps_.payloadBits) throw CodecError("bit_length_mismatch");
        finished_ = true;
    }
    bool done() const { return begun_ && plane_ >= (int)ps_.planes; }
    const ParsedStream& info() const { return ps_; }
    const DecodeStats& stats() const { return st_; }
    bool finished() const { return finished_; }
private:
    void advance() {
        ++y_;
        if (y_ == ph_) {
            ++plane_; y_ = 0;
            if (plane_ < (int)ps_.planes) { pw_ = planeWidth(ps_, plane_); ph_ = planeHeight(ps_, plane_); }
        }
    }
    ParsedStream ps_;
    BitReader br_;
    int plane_ = 0;
    uint32_t y_ = 0, pw_ = 0, ph_ = 0;
    bool begun_ = false, finished_ = false;
    DecodeStats st_;
};

// Decoder-owned history variant: decode in place in the supplied single fixed
// history window and copy each finished row to `out` sink. historyCap >= w;
// for a fixed 64 KiB window reuse across Y/U/V/A pass a 65,536 B buffer for all
// widths up to 65,536. The sink is caller-owned output staging.
inline DecodedInfo decodeToSink(const uint8_t* stream, size_t size, ByteSink& out,
                                uint8_t* history, size_t historyCap) {
    RowDecoder rd; rd.begin(stream, size);
    const ParsedStream& ps = rd.info();
    if (!history || historyCap < ps.width) throw CodecError("history_capacity");
    while (!rd.done()) {
        const uint32_t pw = rd.next_row(history, historyCap);
        out.write(history, pw);
    }
    rd.finish();
    DecodedInfo info; info.fmt = ps.fmt; info.width = ps.width; info.height = ps.height;
    info.cw = ps.cw; info.ch = ps.ch; info.rawBytes = ps.rawBytes; info.payloadBits = ps.payloadBits;
    info.stats = rd.stats();
    return info;
}

} // namespace mem10
