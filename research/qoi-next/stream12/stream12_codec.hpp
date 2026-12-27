// stream12: independent C++14 engineering prototype for
//   QNC2 0x01 I420 flags7 (COPY_ROW) and QNC2 0x15 YUVA420P ROW RUN + gap8.
//   0x05 / 0x0D are included as legacy controls.
// Whole-image C99 reference stays whole-image; this layer provides:
//   - borrowed-row encoder with fixed 65,536 B history and bounded 4,608 B
//     prefix stage (default) or a history-replay low-memory variant;
//   - incremental QNC2 byte output with incremental CRC32 and 4 B tail;
//   - chunk-fed decoder writing tentatively to a caller buffer or row sink,
//     with commit only when finish() confirms a complete valid stream;
//   - explicit caller workspace; no heap/vector/string/dynamic stack arrays
//     in the codec core. RowEncoder/StreamDecoder are plain objects.
//
// Scope: planar I420 / YUVA420P only. RGBA32 (0x04), RGB24 (0x00), 4:2:2,
// 4:4:4, packed/hybrid gap8, SIMD/CUDA and performance claims are out of scope.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <new>

namespace stream12 {

enum Status : int {
    OK = 0, NEED_MORE = 1, ERR_ARG = 2, ERR_IO = 3, ERR_CAPACITY = 4,
    ERR_MAGIC = 5, ERR_LEGACY = 6, ERR_FLAGS = 7, ERR_DIMENSIONS = 8,
    ERR_LIMIT = 9, ERR_TRUNCATED = 10, ERR_TRAILING = 11, ERR_PADDING = 12,
    ERR_CRC = 13, ERR_GRAMMAR = 14, ERR_BITS = 15, ERR_PREFIX = 16,
    ERR_RUN = 17, ERR_UNSUPPORTED = 18, ERR_OVERFLOW = 19
};

inline const char* statusName(Status s) {
    switch (s) {
    case OK: return "OK";
    case NEED_MORE: return "NEED_MORE";
    case ERR_ARG: return "ERR_ARG";
    case ERR_IO: return "ERR_IO";
    case ERR_CAPACITY: return "ERR_CAPACITY";
    case ERR_MAGIC: return "ERR_MAGIC";
    case ERR_LEGACY: return "ERR_LEGACY";
    case ERR_FLAGS: return "ERR_FLAGS";
    case ERR_DIMENSIONS: return "ERR_DIMENSIONS";
    case ERR_LIMIT: return "ERR_LIMIT";
    case ERR_TRUNCATED: return "ERR_TRUNCATED";
    case ERR_TRAILING: return "ERR_TRAILING";
    case ERR_PADDING: return "ERR_PADDING";
    case ERR_CRC: return "ERR_CRC";
    case ERR_GRAMMAR: return "ERR_GRAMMAR";
    case ERR_BITS: return "ERR_BITS";
    case ERR_PREFIX: return "ERR_PREFIX";
    case ERR_RUN: return "ERR_RUN";
    case ERR_UNSUPPORTED: return "ERR_UNSUPPORTED";
    case ERR_OVERFLOW: return "ERR_OVERFLOW";
    default: return "?";
    }
}

// Namespace-scope constants have internal linkage in C++14 headers.
constexpr size_t kHistoryBytes = 65536u;          // fixed one-row history window
constexpr size_t kPrefixStageBytes = 4608u;       // 4096 full blocks * 9 bit upper bound
constexpr size_t kDecodeInputScratchBytes = 1024u; // >= max token (4106 bit) + bit offset
constexpr uint32_t kMaxDimension = 65536u;
constexpr uint64_t kMaxRawBytes = 0xFFFFFFFFull;
constexpr uint8_t kFlagsI420 = 0x01u;
constexpr uint8_t kFlagsYuvaBase = 0x05u;
constexpr uint8_t kFlagsYuvaRowRun = 0x0Du;
constexpr uint8_t kFlagsYuvaGap8 = 0x15u;

inline uint32_t crc32Update(uint32_t c, const uint8_t* p, size_t n) {
    for (size_t i = 0; i < n; ++i) {
        c ^= (uint32_t)p[i];
        for (int b = 0; b < 8; ++b) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return c;
}

inline uint32_t readLE32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
inline void writeLE32(uint8_t* p, uint32_t v) {
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}

// Sink: return false to fail with ERR_IO. Caller owns the data lifetime.
struct ByteSink {
    void* ctx;
    bool (*write)(void* ctx, const uint8_t* data, size_t len);
};

inline bool flagsValid(uint8_t f) {
    return f == 0x00u || f == 0x04u || f == 0x01u || f == 0x05u || f == 0x0Du || f == 0x15u;
}
inline bool flagsSupported(uint8_t f) {
    return f == kFlagsI420 || f == kFlagsYuvaBase || f == kFlagsYuvaRowRun || f == kFlagsYuvaGap8;
}
inline bool isLegacyMagic(const uint8_t* p) {
    static const char* names[7] = {"QNC1", "QNRG", "QNRY", "QNY8", "QNY9", "QNA9", "QNXT"};
    for (int i = 0; i < 7; ++i) if (std::memcmp(p, names[i], 4u) == 0) return true;
    return false;
}

inline uint64_t rawBytesForFlags(uint8_t f, uint32_t w, uint32_t h) {
    const uint64_t cw = ((uint64_t)w + 1u) / 2u, ch = ((uint64_t)h + 1u) / 2u;
    const uint64_t wh = (uint64_t)w * (uint64_t)h;
    const uint32_t layout = f & 3u;
    if (layout == 0u) return wh * ((f & 4u) ? 4u : 3u);
    if (layout == 1u) return wh + 2u * cw * ch + ((f & 4u) ? wh : 0u);
    return 0u;
}

// Encode profiles: enum values are the QNC2 layoutflags byte.
enum Profile : uint8_t {
    Profile_I420_0x01 = 0x01u,
    Profile_Yuva_0x05 = 0x05u,
    Profile_Yuva_0x0D = 0x0Du,
    Profile_Yuva_0x15 = 0x15u
};

inline uint64_t rawBytesForProfile(Profile p, uint32_t w, uint32_t h) {
    return rawBytesForFlags((uint8_t)p, w, h);
}

inline int zigzagDiff(int diff) {
    int d = diff & 255;
    if (d >= 128) d -= 256;
    return d >= 0 ? 2 * d : -2 * d - 1;
}
inline int unzigzag(uint32_t u) { return (int)(u >> 1) ^ -(int)(u & 1u); }
inline int widthOf8(int v) {
    return v == 0 ? 0 : v < 4 ? 2 : v < 8 ? 3 : v < 16 ? 4 : v < 32 ? 5 : v < 64 ? 6 : v < 128 ? 7 : 8;
}
static const int kWidths[8] = {0, 2, 3, 4, 5, 6, 7, 8};

inline uint32_t gammaBits(uint32_t n) {
    uint32_t k = 0, t = n;
    while (t > 1u) { t >>= 1; ++k; }
    return 2u * k + 1u;
}
inline uint64_t gap8BodyBits(const uint8_t* u, int n) {
    uint64_t bits = 0; uint32_t gap = 0;
    for (int i = 0; i < n; ++i) {
        if (u[i] != 0u) { bits += gammaBits(gap + 1u); bits += 8u; gap = 0; }
        else ++gap;
    }
    if (gap > 0u) bits += gammaBits(gap + 1u);
    return bits;
}
inline uint64_t gap8BodyBitsOnly(const uint8_t* u, int n) { return gap8BodyBits(u, n); }

inline Status readUlebAvail(const uint8_t* p, size_t avail, uint32_t& out, size_t& used) {
    uint64_t val = 0; used = 0;
    for (size_t i = 0; i < 3u; ++i) {
        if (i >= avail) return NEED_MORE;
        const uint8_t b = p[i];
        val |= (uint64_t)(b & 0x7Fu) << (7u * i);
        ++used;
        if ((b & 0x80u) == 0u) {
            if (i > 0u && b == 0u) return ERR_GRAMMAR;
            if (val > (uint64_t)kMaxDimension) return ERR_LIMIT;
            out = (uint32_t)val;
            return OK;
        }
    }
    return ERR_LIMIT;
}

inline int widthForGhMask(int m) { return widthOf8(m); }
inline int tagOfWidth8(int width) {
    for (int i = 0; i < 8; ++i) if (kWidths[i] == width) return i;
    return 0;
}

struct GhPlan { int riceK; bool truncRice; int width; int tag; int totalBits; };

// Same decision as yuv9/yuva10 flags7 reference (mem10 analyzeGh / yuva11 ghPlan):
// fixed width first, then strict smaller Rice k=0..5, then strict smaller tag14.
inline GhPlan analyzeGh(const uint8_t* u, int n) {
    int m = 0; int sums[6] = {0, 0, 0, 0, 0, 0}; int lim = 0;
    for (int i = 0; i < n; ++i) {
        const int v = (int)u[i];
        m |= v;
        for (int k = 0; k < 6; ++k) sums[k] += v >> k;
        lim += v < 4 ? v + 1 : 12;
    }
    const int width = widthOf8(m);
    int best = n * width; int bestK = -1; bool bestTrunc = false;
    for (int k = 0; k <= 5; ++k) {
        const int c = n * (1 + k) + sums[k];
        if (c < best) { best = c; bestK = k; bestTrunc = false; }
    }
    if (lim < best) { best = lim; bestK = -1; bestTrunc = true; }
    GhPlan p;
    p.riceK = bestK; p.truncRice = bestTrunc; p.width = width;
    if (bestTrunc) p.tag = 14; else if (bestK >= 0) p.tag = 8 + bestK; else p.tag = tagOfWidth8(width);
    p.totalBits = 4 + best;
    return p;
}

class EncoderBitWriter {
public:
    EncoderBitWriter() : sink_(), buf_(nullptr), cap_(0), blen_(0), crcState_(0xFFFFFFFFu),
        acc_(0), bits_(0), bytes_(0), nbits_(0), ok_(true), sinkCalls_(0) {}
    void begin(const ByteSink& sink, uint8_t* buf, size_t cap, uint32_t crcState) {
        sink_ = sink; buf_ = buf; cap_ = buf ? cap : 0; blen_ = 0;
        crcState_ = crcState; acc_ = 0; bits_ = 0; bytes_ = 0; nbits_ = 0;
        ok_ = true; sinkCalls_ = 0;
    }
    inline void put(uint32_t v, int n) {
        if (!ok_ || n <= 0) return;
        if (n > 32) { ok_ = false; return; }
        const uint64_t mask = n >= 32 ? 0xFFFFFFFFull : ((1ull << n) - 1ull);
        acc_ |= ((uint64_t)v & mask) << nbits_;
        nbits_ += n; bits_ += (uint64_t)n;
        while (nbits_ >= 8) { emitByte((uint8_t)(acc_ & 0xFFu)); acc_ >>= 8; nbits_ -= 8; }
    }
    inline void putZero(int n) {
        while (n >= 32) { put(0u, 32); n -= 32; }
        if (n > 0) put(0u, n);
    }
    inline void putByte(uint8_t b) { put((uint32_t)b, 8); }
    void finish() {
        if (!ok_) return;
        if (nbits_ > 0) { emitByte((uint8_t)(acc_ & 0xFFu)); acc_ = 0; nbits_ = 0; }
        flushBuffer();
    }
    uint64_t bits() const { return bits_; }
    uint64_t bytes() const { return bytes_; }
    uint32_t digest() const { return crcState_ ^ 0xFFFFFFFFu; }
    bool ok() const { return ok_; }
    uint64_t sinkCalls() const { return sinkCalls_; }
private:
    inline void emitByte(uint8_t b) {
        ++bytes_;
        if (cap_ == 0) {
            crcState_ = crc32Update(crcState_, &b, 1u);
            ++sinkCalls_;
            if (!sink_.write(sink_.ctx, &b, 1u)) ok_ = false;
            return;
        }
        buf_[blen_++] = b;
        if (blen_ == cap_) flushBuffer();
    }
    void flushBuffer() {
        if (blen_ == 0) return;
        crcState_ = crc32Update(crcState_, buf_, blen_);
        ++sinkCalls_;
        if (!sink_.write(sink_.ctx, buf_, blen_)) ok_ = false;
        blen_ = 0;
    }
    ByteSink sink_;
    uint8_t* buf_;
    size_t cap_;
    size_t blen_;
    uint32_t crcState_;
    uint64_t acc_;
    uint64_t bits_;
    uint64_t bytes_;
    int nbits_;
    bool ok_;
    uint64_t sinkCalls_;
};

// Bounded prefix stage: at most 4,608 B of speculative coded-parity bits.
class RowBitStage {
public:
    RowBitStage() : data_(nullptr), cap_(0), len_(0), acc_(0), bits_(0), nbits_(0), overflow_(false) {}
    void begin(uint8_t* data, size_t cap) {
        data_ = data; cap_ = data ? cap : 0; len_ = 0; acc_ = 0; bits_ = 0; nbits_ = 0;
        overflow_ = (data == nullptr || cap == 0);
    }
    inline void put(uint32_t v, int n) {
        if (n <= 0) return;
        if (n > 32) { overflow_ = true; return; }
        const uint64_t mask = n >= 32 ? 0xFFFFFFFFull : ((1ull << n) - 1ull);
        acc_ |= ((uint64_t)v & mask) << nbits_;
        nbits_ += n; bits_ += (uint64_t)n;
        while (nbits_ >= 8) { emitByte((uint8_t)(acc_ & 0xFFu)); acc_ >>= 8; nbits_ -= 8; }
    }
    inline void putZero(int n) {
        while (n >= 32) { put(0u, 32); n -= 32; }
        if (n > 0) put(0u, n);
    }
    inline void putByte(uint8_t b) { put((uint32_t)b, 8); }
    uint64_t bits() const { return bits_; }
    size_t bytes() const { return len_; }
    bool overflow() const { return overflow_; }
    void reset() { len_ = 0; acc_ = 0; bits_ = 0; nbits_ = 0; overflow_ = false; }
    template <class W> void flushTo(W& w) {
        if (overflow_) return;
        for (size_t i = 0; i < len_; ++i) w.putByte(data_[i]);
        if (nbits_ > 0) w.put((uint32_t)acc_, nbits_);
    }
private:
    inline void emitByte(uint8_t b) {
        if (len_ >= cap_) { overflow_ = true; return; }
        data_[len_++] = b;
    }
    uint8_t* data_;
    size_t cap_, len_;
    uint64_t acc_, bits_;
    int nbits_;
    bool overflow_;
};

template <class W>
inline void putGamma(W& w, uint32_t n) {
    uint32_t t = n; int k = 0;
    while (t > 1u) { t >>= 1; ++k; }
    w.putZero(k);
    for (int i = k; i >= 0; --i) w.put((n >> i) & 1u, 1);
}
template <class W>
inline void flushZeroRun(W& w, uint64_t& pendingRun) {
    while (pendingRun > 0) {
        if (pendingRun >= 256u) { w.put(15u, 4); w.put(0u, 1); w.put(255u, 8); pendingRun -= 256u; }
        else if (pendingRun >= 4u) { w.put(15u, 4); w.put(0u, 1); w.put((uint32_t)(pendingRun - 1u), 8); pendingRun = 0; }
        else { while (pendingRun > 0) { w.put(0u, 4); --pendingRun; } }
    }
}
template <class W>
inline void writeGh(W& w, const uint8_t* u, int n, const GhPlan& p) {
    if (p.truncRice) {
        w.put(14u, 4);
        for (int i = 0; i < n; ++i) {
            const uint32_t v = u[i];
            if (v < 4u) { w.putZero((int)v); w.put(1u, 1); }
            else { w.putZero(4); w.put(v, 8); }
        }
    } else if (p.riceK >= 0) {
        const int k = p.riceK;
        w.put((uint32_t)(8 + k), 4);
        const uint32_t mask = k ? ((1u << k) - 1u) : 0u;
        for (int i = 0; i < n; ++i) {
            const uint32_t v = u[i];
            w.putZero((int)(v >> k));
            w.put(1u, 1);
            if (k) w.put(v & mask, k);
        }
    } else {
        w.put((uint32_t)p.tag, 4);
        if (p.width) for (int i = 0; i < n; ++i) w.put(u[i], p.width);
    }
}
template <class W>
inline void gap8Write(W& w, const uint8_t* u, int n) {
    uint32_t gap = 0;
    for (int i = 0; i < n; ++i) {
        if (u[i] != 0u) {
            putGamma(w, gap + 1u);
            w.put((uint32_t)u[i], 8);
            gap = 0;
        } else ++gap;
    }
    if (gap > 0u) putGamma(w, gap + 1u);
}

// Block selection identical to yuva11 chooseBlock/writeBlock:
// legacy GH/Rice/tag14 + legacy UP; gap8 only when strictly shorter; gap8 LEFT wins ties.
template <class W>
inline void writeBlockArrays(W& w, const uint8_t* ul, const uint8_t* uu, int n,
                             bool yPos, bool gap8) {
    const GhPlan lm = analyzeGh(ul, n);
    bool legacyUp = false; GhPlan um = {0, false, 0, 0, 0};
    if (yPos) { um = analyzeGh(uu, n); legacyUp = (um.totalBits + 5 < lm.totalBits); }
    const uint64_t legacyCost = legacyUp ? (uint64_t)(um.totalBits + 5) : (uint64_t)lm.totalBits;
    if (gap8) {
        const uint64_t leftGap = 10u + gap8BodyBits(ul, n);
        const uint64_t upGap = yPos ? (10u + gap8BodyBits(uu, n)) : (uint64_t)~0ull;
        if (leftGap < legacyCost || upGap < legacyCost) {
            w.put(15u, 4); w.put(1u, 1); w.put(15u, 4);
            if (leftGap <= upGap) { w.put(0u, 1); gap8Write(w, ul, n); }
            else { w.put(1u, 1); gap8Write(w, uu, n); }
            return;
        }
    }
    if (legacyUp) { w.put(15u, 4); w.put(1u, 1); writeGh(w, uu, n, um); }
    else writeGh(w, ul, n, lm);
}

template <class W>
inline void encodeFullBlockArrays(W& w, const uint8_t* ul, const uint8_t* uu, int ml,
                                  bool yPos, bool gap8, uint64_t& pendingRun) {
    if (ml == 0) { ++pendingRun; return; }
    if (pendingRun) flushZeroRun(w, pendingRun);
    writeBlockArrays(w, ul, uu, 16, yPos, gap8);
}

// Stats: all counters are audited at the accessors/actual buffers.
struct EncodeStats {
    uint64_t rows, codedRows, copiedRows, constRows, repeatRunRows;
    uint64_t constRunTokens, repeatRunTokens, rowFlagBits;
    uint64_t externalReads;   // every row[i] access; must equal total raw bytes
    uint64_t histCompareLoads, histReplayLoads, histAboveLoads, histStores;
    uint64_t stageBitsPeak, stageBytesPeak, groupBytesPeak, heldSamplePeak, stageDataPeak;
    uint64_t stageCapacity;
    uint64_t payloadBits, payloadBytes, padBits, headerBytes, totalBytes;
    EncodeStats() { std::memset(this, 0, sizeof(*this)); }
};

struct EncodeWorkspace {
    uint8_t* history; size_t historyCapacity;         // >= 65,536 B fixed window
    uint8_t* prefixStage; size_t prefixStageCapacity; // >= 4,608 B when staged=true
    uint8_t* outputStage; size_t outputStageCapacity; // optional; 0 => direct sink
    EncodeWorkspace() : history(nullptr), historyCapacity(0), prefixStage(nullptr),
        prefixStageCapacity(0), outputStage(nullptr), outputStageCapacity(0) {}
};

struct EncodePlan {
    size_t alignment, totalBytes;
    size_t stateOffset, stateBytes;
    size_t historyOffset, historyBytes;
    size_t prefixStageOffset, prefixStageBytes;
    size_t outputStageOffset, outputStageBytes;
    EncodePlan() { std::memset(this, 0, sizeof(*this)); }
};

inline size_t alignUpSize(size_t v, size_t a) { return (v + a - 1u) & ~(a - 1u); }

struct EncNormalAccess {
    const uint8_t* row; uint8_t* hist; bool yPos; EncodeStats* st;
    inline uint8_t sample(uint32_t i) { ++st->externalReads; return row[i]; }
    inline uint8_t above(uint32_t i, uint8_t s) {
        uint8_t a = 0;
        if (yPos) { ++st->histAboveLoads; a = hist[i]; }
        hist[i] = s; ++st->histStores;
        return a;
    }
};
struct EncCopyHistAccess {
    const uint8_t* row; uint8_t* hist; EncodeStats* st; uint32_t p; uint8_t sDiff, aDiff;
    inline uint8_t sample(uint32_t i) {
        if (i < p) { ++st->histReplayLoads; return hist[i]; }
        if (i == p) return sDiff;
        ++st->externalReads; return row[i];
    }
    inline uint8_t above(uint32_t i, uint8_t s) {
        if (i < p) return s;
        if (i == p) { hist[i] = s; ++st->histStores; return aDiff; }
        ++st->histAboveLoads; const uint8_t a = hist[i]; hist[i] = s; ++st->histStores; return a;
    }
};
struct EncRowRunHistAccess {
    const uint8_t* row; uint8_t* hist; bool yPos; EncodeStats* st;
    uint32_t pSame, q; uint8_t cv, sDiff;
    inline uint8_t sample(uint32_t i) {
        if (i < q) {
            if (i < pSame) { ++st->histReplayLoads; return hist[i]; }
            return cv;
        }
        if (i == q) return sDiff;
        ++st->externalReads; return row[i];
    }
    inline uint8_t above(uint32_t i, uint8_t s) {
        if (i < q && i < pSame) return s;
        uint8_t a = 0;
        if (yPos) { ++st->histAboveLoads; a = hist[i]; }
        hist[i] = s; ++st->histStores;
        return a;
    }
};
struct EncStageAccess {
    const uint8_t* row; uint8_t* hist; bool yPos; EncodeStats* st;
    uint32_t pSame, q, startX, r;
    const uint8_t* group; uint8_t sDiff;
    inline uint8_t sample(uint32_t i) {
        if (i < startX + r) return group[i - startX];
        if (i == startX + r) return sDiff;
        ++st->externalReads; return row[i];
    }
    inline uint8_t above(uint32_t i, uint8_t s) {
        if (i < startX + r && i < pSame) return s;
        uint8_t a = 0;
        if (yPos) { ++st->histAboveLoads; a = hist[i]; }
        hist[i] = s; ++st->histStores;
        return a;
    }
};

template <class Access, class W>
inline void encodeBlocksFrom(Access& ra, uint32_t pw, bool yPos, uint32_t startBlock,
                             int prev, uint64_t pendingRun, W& w, bool gap8) {
    const uint32_t full = pw / 16u;
    for (uint32_t bi = startBlock; bi < full; ++bi) {
        const uint32_t x = bi * 16u;
        uint8_t ul[16] = {0}, uu[16] = {0};
        int ml = 0;
        for (uint32_t j = 0; j < 16u; ++j) {
            const uint32_t i = x + j;
            const uint8_t s = ra.sample(i);
            const uint8_t a = ra.above(i, s);
            const int vl = zigzagDiff((int)s - prev);
            prev = (int)s;
            ul[j] = (uint8_t)vl; ml |= vl;
            if (yPos) uu[j] = (uint8_t)zigzagDiff((int)s - (int)a);
        }
        if (ml == 0) { ++pendingRun; continue; }
        if (pendingRun) flushZeroRun(w, pendingRun);
        writeBlockArrays(w, ul, uu, 16, yPos, gap8);
    }
    const uint32_t x = full * 16u;
    const uint32_t n = pw - x;
    if (n > 0u) {
        uint8_t ul[16] = {0}, uu[16] = {0};
        for (uint32_t j = 0; j < n; ++j) {
            const uint32_t i = x + j;
            const uint8_t s = ra.sample(i);
            const uint8_t a = ra.above(i, s);
            const int vl = zigzagDiff((int)s - prev);
            prev = (int)s;
            ul[j] = (uint8_t)vl;
            if (yPos) uu[j] = (uint8_t)zigzagDiff((int)s - (int)a);
        }
        if (pendingRun) flushZeroRun(w, pendingRun);
        writeBlockArrays(w, ul, uu, (int)n, yPos, gap8);
    }
    if (pendingRun) flushZeroRun(w, pendingRun);
}

inline void appendUleb(uint8_t* dst, size_t& n, uint32_t v) {
    do {
        uint8_t b = (uint8_t)(v & 0x7Fu);
        v >>= 7;
        if (v) b |= 0x80u;
        dst[n++] = b;
    } while (v != 0u);
}

// Borrowed-row QNC2 encoder. Default staged=true uses the bounded prefix stage;
// staged=false replays equal prefix from history (no prefix stage).
class RowEncoder {
public:
    RowEncoder();
    RowEncoder(const RowEncoder&) = delete;
    RowEncoder& operator=(const RowEncoder&) = delete;

    static Status plan(Profile profile, uint32_t width, uint32_t height, bool staged,
                       size_t outputStageBytes, EncodePlan* out);
    static RowEncoder* attach(void* block, size_t blockBytes, const EncodePlan& plan);

    Status begin(Profile profile, uint32_t w, uint32_t h, const ByteSink& sink,
                 const EncodeWorkspace& ws, bool staged);
    Status push_row(const uint8_t* row, size_t len);
    Status finish();

    const EncodeStats& stats() const { return st_; }
    bool finished() const { return finished_; }
    bool failed() const { return failed_; }
    Status error() const { return err_; }
    bool staged() const { return staged_; }
    Profile profile() const { return profile_; }
    size_t stateBytes() const { return sizeof(RowEncoder); }

private:
    enum RunKind : uint8_t { RK_NONE = 0, RK_CONST = 1, RK_REPEAT = 2 };
    Status fail(Status s) { failed_ = true; err_ = s; return s; }
    void flushRowRun(EncoderBitWriter& w);
    void handleConst(uint8_t cv, bool same);
    void handleRepeat();
    void advanceRow();
    void noteStage(uint32_t groupLive, bool held);
    void pushCopyHist(const uint8_t* row, uint32_t pw, bool yPos);
    void pushCopyStage(const uint8_t* row, uint32_t pw, bool yPos);
    void pushRowRunHist(const uint8_t* row, uint32_t pw, bool yPos);
    void pushRowRunStage(const uint8_t* row, uint32_t pw, bool yPos);

    EncoderBitWriter out_;
    ByteSink sink_;
    Profile profile_;
    bool rowRun_, gap8_, staged_, started_, finished_, failed_;
    Status err_;
    uint32_t w_, h_, cw_, ch_, pw_, ph_;
    int planes_, plane_;
    uint32_t y_;
    uint64_t rowsExpected_;
    uint8_t* hist_; size_t histCap_;
    uint8_t* stageBuf_; size_t stageCap_;
    uint8_t group_[16];
    RowBitStage stage_;
    RunKind pKind_; uint8_t pVal_; uint32_t pCount_;
    EncodeStats st_;
};

inline RowEncoder::RowEncoder() : out_(), sink_(), profile_(Profile_I420_0x01),
    rowRun_(false), gap8_(false), staged_(true), started_(false), finished_(false), failed_(false),
    err_(OK), w_(0), h_(0), cw_(0), ch_(0), pw_(0), ph_(0), planes_(3), plane_(0), y_(0),
    rowsExpected_(0), hist_(nullptr), histCap_(0), stageBuf_(nullptr), stageCap_(0), group_(),
    stage_(), pKind_(RK_NONE), pVal_(0), pCount_(0), st_() {
    std::memset(group_, 0, sizeof(group_));
}

inline Status RowEncoder::plan(Profile profile, uint32_t width, uint32_t height, bool staged,
                               size_t outputStageBytes, EncodePlan* out) {
    if (!out) return ERR_ARG;
    if ((uint8_t)profile != kFlagsI420 && (uint8_t)profile != kFlagsYuvaBase &&
        (uint8_t)profile != kFlagsYuvaRowRun && (uint8_t)profile != kFlagsYuvaGap8)
        return ERR_ARG;
    if (width == 0u || height == 0u) return ERR_DIMENSIONS;
    if (width > kMaxDimension || height > kMaxDimension) return ERR_LIMIT;
    const uint64_t raw = rawBytesForProfile(profile, width, height);
    if (raw == 0u || raw > kMaxRawBytes) return ERR_LIMIT;
    const size_t a = alignof(RowEncoder);
    size_t off = 0;
    EncodePlan p;
    p.alignment = a;
    p.stateOffset = alignUpSize(off, a);
    p.stateBytes = sizeof(RowEncoder);
    if (p.stateOffset > (size_t)-1 - p.stateBytes) return ERR_ARG;
    off = p.stateOffset + p.stateBytes;
    p.historyOffset = alignUpSize(off, 8u);
    p.historyBytes = kHistoryBytes;
    if (p.historyOffset > (size_t)-1 - p.historyBytes) return ERR_ARG;
    off = p.historyOffset + p.historyBytes;
    p.prefixStageOffset = alignUpSize(off, 8u);
    p.prefixStageBytes = staged ? kPrefixStageBytes : 0u;
    if (p.prefixStageOffset > (size_t)-1 - p.prefixStageBytes) return ERR_ARG;
    off = p.prefixStageOffset + p.prefixStageBytes;
    p.outputStageOffset = alignUpSize(off, 8u);
    p.outputStageBytes = outputStageBytes;
    if (p.outputStageOffset > (size_t)-1 - p.outputStageBytes) return ERR_ARG;
    off = p.outputStageOffset + p.outputStageBytes;
    p.totalBytes = alignUpSize(off, a);
    *out = p;
    return OK;
}

inline RowEncoder* RowEncoder::attach(void* block, size_t blockBytes, const EncodePlan& plan) {
    if (!block || blockBytes < plan.totalBytes) return nullptr;
    if (plan.stateOffset > plan.totalBytes || plan.stateBytes != sizeof(RowEncoder)) return nullptr;
    uint8_t* base = (uint8_t*)block;
    if (((uintptr_t)(base + plan.stateOffset) & (alignof(RowEncoder) - 1u)) != 0u) return nullptr;
    return new (base + plan.stateOffset) RowEncoder();
}

inline Status RowEncoder::begin(Profile profile, uint32_t w, uint32_t h, const ByteSink& sink,
                                const EncodeWorkspace& ws, bool staged) {
    started_ = false; finished_ = false; failed_ = false; err_ = OK;
    if (!sink.write) return fail(ERR_ARG);
    if (profile != Profile_I420_0x01 && profile != Profile_Yuva_0x05 &&
        profile != Profile_Yuva_0x0D && profile != Profile_Yuva_0x15) return fail(ERR_ARG);
    if (w == 0u || h == 0u) return fail(ERR_DIMENSIONS);
    if (w > kMaxDimension || h > kMaxDimension) return fail(ERR_LIMIT);
    const uint64_t raw = rawBytesForProfile(profile, w, h);
    if (raw == 0u || raw > kMaxRawBytes) return fail(ERR_LIMIT);
    if (!ws.history || ws.historyCapacity < kHistoryBytes) return fail(ERR_CAPACITY);
    if (staged && (!ws.prefixStage || ws.prefixStageCapacity < kPrefixStageBytes)) return fail(ERR_CAPACITY);
    if (ws.outputStageCapacity > 0u && !ws.outputStage) return fail(ERR_CAPACITY);

    rowRun_ = (profile == Profile_Yuva_0x0D || profile == Profile_Yuva_0x15);
    gap8_ = (profile == Profile_Yuva_0x15);
    staged_ = staged;
    profile_ = profile; w_ = w; h_ = h; cw_ = (w + 1u) / 2u; ch_ = (h + 1u) / 2u;
    planes_ = (profile == Profile_I420_0x01) ? 3 : 4;
    pw_ = w; ph_ = h; plane_ = 0; y_ = 0;
    rowsExpected_ = (uint64_t)h + 2ull * (uint64_t)ch_ + (planes_ == 4 ? (uint64_t)h : 0ull);
    hist_ = ws.history; histCap_ = ws.historyCapacity;
    stageBuf_ = ws.prefixStage; stageCap_ = ws.prefixStageCapacity;
    sink_ = sink;
    st_ = EncodeStats();
    st_.stageCapacity = staged ? (uint64_t)stageCap_ : 0ull;
    pKind_ = RK_NONE; pVal_ = 0; pCount_ = 0;
    std::memset(group_, 0, sizeof(group_));

    uint8_t hdr[16]; size_t hn = 0;
    hdr[hn++] = 'Q'; hdr[hn++] = 'N'; hdr[hn++] = 'C'; hdr[hn++] = '2';
    hdr[hn++] = (uint8_t)profile;
    appendUleb(hdr, hn, w); appendUleb(hdr, hn, h);
    uint32_t crc = 0xFFFFFFFFu;
    crc = crc32Update(crc, hdr, hn);
    st_.headerBytes = hn;
    if (!sink_.write(sink_.ctx, hdr, hn)) return fail(ERR_IO);
    out_.begin(sink_, ws.outputStage, ws.outputStageCapacity, crc);
    started_ = true;
    return OK;
}

inline void RowEncoder::noteStage(uint32_t groupLive, bool held) {
    const uint64_t bits = stage_.bits();
    const uint64_t sb = (bits + 7u) / 8u;
    if (bits > st_.stageBitsPeak) st_.stageBitsPeak = bits;
    if (sb > st_.stageBytesPeak) st_.stageBytesPeak = sb;
    if ((uint64_t)groupLive > st_.groupBytesPeak) st_.groupBytesPeak = (uint64_t)groupLive;
    if (held && st_.heldSamplePeak < 1u) st_.heldSamplePeak = 1u;
    const uint64_t comb = sb + (uint64_t)groupLive + (held ? 1u : 0u);
    if (comb > st_.stageDataPeak) st_.stageDataPeak = comb;
}

inline void RowEncoder::flushRowRun(EncoderBitWriter& w) {
    if (pKind_ == RK_CONST) {
        w.put(1u, 1); w.put(1u, 1); w.put((uint32_t)pVal_, 8); putGamma(w, pCount_);
        ++st_.constRunTokens;
    } else if (pKind_ == RK_REPEAT) {
        w.put(1u, 1); w.put(0u, 1); putGamma(w, pCount_);
        ++st_.repeatRunTokens;
    }
    pKind_ = RK_NONE; pCount_ = 0;
}

inline void RowEncoder::handleConst(uint8_t cv, bool same) {
    if (pKind_ == RK_CONST && pVal_ == cv) {
        ++pCount_;
    } else {
        flushRowRun(out_);
        pKind_ = RK_CONST; pVal_ = cv; pCount_ = 1;
    }
    if (!same) { std::memset(hist_, cv, pw_); st_.histStores += pw_; }
    ++st_.constRows;
}

inline void RowEncoder::handleRepeat() {
    if (pKind_ == RK_REPEAT) ++pCount_;
    else {
        flushRowRun(out_);
        pKind_ = RK_REPEAT; pCount_ = 1;
    }
    ++st_.repeatRunRows;
}

inline void RowEncoder::advanceRow() {
    ++st_.rows; ++y_;
    if (y_ == ph_) {
        if (rowRun_) flushRowRun(out_);
        ++plane_; y_ = 0;
        if (plane_ < planes_) {
            pw_ = (plane_ == 1 || plane_ == 2) ? cw_ : w_;
            ph_ = (plane_ == 1 || plane_ == 2) ? ch_ : h_;
        }
    }
}

inline Status RowEncoder::push_row(const uint8_t* row, size_t len) {
    if (!started_ || finished_ || failed_) return err_ != OK ? err_ : fail(ERR_ARG);
    if (plane_ >= planes_) return fail(ERR_ARG);
    if (!row || len != (size_t)pw_) return fail(ERR_ARG);
    const bool yPos = y_ > 0u;
    if (rowRun_) {
        if (staged_) pushRowRunStage(row, pw_, yPos); else pushRowRunHist(row, pw_, yPos);
    } else {
        if (staged_) pushCopyStage(row, pw_, yPos); else pushCopyHist(row, pw_, yPos);
    }
    if (!out_.ok()) return fail(ERR_IO);
    advanceRow();
    if (!out_.ok()) return fail(ERR_IO);
    return OK;
}

inline Status RowEncoder::finish() {
    if (!started_ || finished_) return failed_ ? err_ : fail(ERR_ARG);
    if (failed_) return err_;
    if (plane_ != planes_ || st_.rows != rowsExpected_) return fail(ERR_ARG);
    out_.finish();
    if (!out_.ok()) return fail(ERR_IO);
    const uint64_t bits = out_.bits(), bytes = out_.bytes();
    uint8_t tail[4];
    writeLE32(tail, out_.digest());
    if (!sink_.write(sink_.ctx, tail, 4u)) return fail(ERR_IO);
    st_.payloadBits = bits; st_.payloadBytes = bytes; st_.padBits = bytes * 8u - bits;
    st_.totalBytes = (uint64_t)st_.headerBytes + bytes + 4u;
    finished_ = true;
    return OK;
}

// ---- variant A: baseline COPY_ROW, history replay -------------------------
inline void RowEncoder::pushCopyHist(const uint8_t* row, uint32_t pw, bool yPos) {
    EncoderBitWriter& w = out_;
    if (!yPos) {
        EncNormalAccess ra = {row, hist_, false, &st_};
        encodeBlocksFrom(ra, pw, false, 0, 0, 0, w, gap8_);
        ++st_.codedRows;
        return;
    }
    uint32_t p = 0; uint8_t sDiff = 0, aDiff = 0;
    for (; p < pw; ++p) {
        const uint8_t s = row[p]; ++st_.externalReads;
        const uint8_t h = hist_[p]; ++st_.histCompareLoads;
        if (s != h) { sDiff = s; aDiff = h; break; }
    }
    if (p == pw) {
        w.put(1u, 1); ++st_.rowFlagBits; ++st_.copiedRows;
        return;
    }
    w.put(0u, 1); ++st_.rowFlagBits;
    EncCopyHistAccess ra = {row, hist_, &st_, p, sDiff, aDiff};
    encodeBlocksFrom(ra, pw, true, 0, 0, 0, w, gap8_);
    ++st_.codedRows;
}

// ---- variant B: baseline COPY_ROW, bounded prefix stage -------------------
inline void RowEncoder::pushCopyStage(const uint8_t* row, uint32_t pw, bool yPos) {
    EncoderBitWriter& w = out_;
    if (!yPos) {
        EncNormalAccess ra = {row, hist_, false, &st_};
        encodeBlocksFrom(ra, pw, false, 0, 0, 0, w, gap8_);
        ++st_.codedRows;
        return;
    }
    stage_.begin(stageBuf_, stageCap_);
    uint64_t pendingRun = 0; int prev = 0;
    const uint32_t full = pw / 16u, tail = pw % 16u;
    for (uint32_t b = 0; b < full; ++b) {
        const uint32_t x = b * 16u;
        bool lz = true; int last = prev;
        uint32_t r = 0; bool diff = false; uint8_t sDiff = 0;
        for (; r < 16u; ++r) {
            const uint8_t s = row[x + r]; ++st_.externalReads;
            const uint8_t h = hist_[x + r]; ++st_.histCompareLoads;
            if (s != h) { diff = true; sDiff = s; break; }
            if (s != (uint8_t)last) lz = false;
            last = s;
            group_[r] = s;
            noteStage(r + 1u, false);
        }
        if (diff) {
            noteStage(r, true);
            if (stage_.overflow()) return;
            w.put(0u, 1); ++st_.rowFlagBits;
            if (stage_.bits() > 0) stage_.flushTo(w);
            EncStageAccess ra = {row, hist_, true, &st_, x + r, x + r, x, r, group_, sDiff};
            encodeBlocksFrom(ra, pw, true, b, prev, pendingRun, w, gap8_);
            stage_.reset(); ++st_.codedRows;
            return;
        }
        if (b == full - 1u && tail == 0u) { prev = last; continue; }
        if (lz) ++pendingRun;
        else {
            if (pendingRun) flushZeroRun(stage_, pendingRun);
            stage_.put(15u, 4); stage_.put(1u, 1); stage_.put(0u, 4);
            if (stage_.overflow()) return;
        }
        prev = last;
        noteStage(0, false);
    }
    if (tail > 0u) {
        const uint32_t x = full * 16u;
        uint32_t r = 0; bool diff = false; uint8_t sDiff = 0;
        for (; r < tail; ++r) {
            const uint8_t s = row[x + r]; ++st_.externalReads;
            const uint8_t h = hist_[x + r]; ++st_.histCompareLoads;
            if (s != h) { diff = true; sDiff = s; break; }
            group_[r] = s;
            noteStage(r + 1u, false);
        }
        if (diff) {
            noteStage(r, true);
            if (stage_.overflow()) return;
            w.put(0u, 1); ++st_.rowFlagBits;
            if (stage_.bits() > 0) stage_.flushTo(w);
            EncStageAccess ra = {row, hist_, true, &st_, x + r, x + r, x, r, group_, sDiff};
            encodeBlocksFrom(ra, pw, true, full, prev, pendingRun, w, gap8_);
            stage_.reset(); ++st_.codedRows;
            return;
        }
    }
    if (stage_.overflow()) return;
    w.put(1u, 1); ++st_.rowFlagBits; ++st_.copiedRows;
    stage_.reset();
}

// ---- variant A: ROW RUN, history replay -----------------------------------
inline void RowEncoder::pushRowRunHist(const uint8_t* row, uint32_t pw, bool yPos) {
    EncoderBitWriter& w = out_;
    bool isConst = true, same = yPos;
    uint8_t cv = 0;
    uint32_t pSame = yPos ? pw : 0u;
    for (uint32_t i = 0; i < pw; ++i) {
        const uint8_t s = row[i]; ++st_.externalReads;
        if (i == 0u) cv = s;
        if (isConst && s != cv) isConst = false;
        if (same) {
            const uint8_t h = hist_[i]; ++st_.histCompareLoads;
            if (s != h) { same = false; pSame = i; }
        }
        if (!isConst && !same) {
            flushRowRun(w);
            w.put(0u, 1); ++st_.rowFlagBits;
            EncRowRunHistAccess ra = {row, hist_, yPos, &st_, pSame, i, cv, s};
            encodeBlocksFrom(ra, pw, yPos, 0, 0, 0, w, gap8_);
            ++st_.codedRows;
            return;
        }
    }
    if (isConst) handleConst(cv, same);
    else if (same) handleRepeat();
    else { /* unreachable */ }
}

// ---- variant B: ROW RUN, bounded prefix stage -----------------------------
inline void RowEncoder::pushRowRunStage(const uint8_t* row, uint32_t pw, bool yPos) {
    EncoderBitWriter& w = out_;
    stage_.begin(stageBuf_, stageCap_);
    uint64_t pendingRun = 0; int prev = 0;
    bool isConst = true, same = yPos;
    uint8_t cv = 0;
    uint32_t pSame = yPos ? pw : 0u;
    const uint32_t full = pw / 16u, tail = pw % 16u;

    for (uint32_t b = 0; b < full; ++b) {
        const uint32_t x = b * 16u;
        bool lz = true; int last = prev;
        for (uint32_t r = 0; r < 16u; ++r) {
            const uint32_t i = x + r;
            const uint8_t s = row[i]; ++st_.externalReads;
            if (i == 0u) cv = s;
            if (isConst && s != cv) isConst = false;
            if (same) {
                const uint8_t h = hist_[i]; ++st_.histCompareLoads;
                if (s != h) { same = false; pSame = i; }
            }
            if (!isConst && !same) {
                noteStage(r, true);
                if (stage_.overflow()) return;
                flushRowRun(w);
                w.put(0u, 1); ++st_.rowFlagBits;
                for (uint32_t j = pSame; j < x; ++j) { hist_[j] = cv; ++st_.histStores; }
                if (stage_.bits() > 0) stage_.flushTo(w);
                EncStageAccess ra = {row, hist_, yPos, &st_, pSame, i, x, r, group_, s};
                encodeBlocksFrom(ra, pw, yPos, b, prev, pendingRun, w, gap8_);
                stage_.reset(); ++st_.codedRows;
                return;
            }
            if (s != (uint8_t)last) lz = false;
            last = s;
            group_[r] = s;
            noteStage(r + 1u, false);
        }
        const bool lastBlockOfRow = (x + 16u == pw);
        if (same) {
            if (!lastBlockOfRow) {
                if (lz) ++pendingRun;
                else {
                    if (pendingRun) flushZeroRun(stage_, pendingRun);
                    stage_.put(15u, 4); stage_.put(1u, 1); stage_.put(0u, 4);
                    if (stage_.overflow()) return;
                }
                noteStage(0, false);
            }
            prev = last;
        } else if (isConst) {
            if (!lastBlockOfRow) {
                if (x == 0u) {
                    uint8_t ul[16] = {0}, uu[16] = {0};
                    ul[0] = (uint8_t)zigzagDiff((int)cv);
                    if (yPos) {
                        for (uint32_t j = 0; j < 16u; ++j) {
                            const uint8_t h = hist_[j]; ++st_.histAboveLoads;
                            uu[j] = (uint8_t)zigzagDiff((int)cv - (int)h);
                        }
                    }
                    encodeFullBlockArrays(stage_, ul, uu, (int)ul[0], yPos, gap8_, pendingRun);
                    if (stage_.overflow()) return;
                } else {
                    ++pendingRun;
                }
                noteStage(0, false);
            }
            prev = last;
        } else {
            /* unreachable (would have returned above) */
        }
    }

    if (tail > 0u) {
        const uint32_t x = full * 16u;
        for (uint32_t r = 0; r < tail; ++r) {
            const uint32_t i = x + r;
            const uint8_t s = row[i]; ++st_.externalReads;
            if (i == 0u) cv = s;
            if (isConst && s != cv) isConst = false;
            if (same) {
                const uint8_t h = hist_[i]; ++st_.histCompareLoads;
                if (s != h) { same = false; pSame = i; }
            }
            if (!isConst && !same) {
                noteStage(r, true);
                if (stage_.overflow()) return;
                flushRowRun(w);
                w.put(0u, 1); ++st_.rowFlagBits;
                for (uint32_t j = pSame; j < x; ++j) { hist_[j] = cv; ++st_.histStores; }
                if (stage_.bits() > 0) stage_.flushTo(w);
                EncStageAccess ra = {row, hist_, yPos, &st_, pSame, i, x, r, group_, s};
                encodeBlocksFrom(ra, pw, yPos, full, prev, pendingRun, w, gap8_);
                stage_.reset(); ++st_.codedRows;
                return;
            }
            group_[r] = s;
            noteStage(r + 1u, false);
        }
    }
    if (stage_.overflow()) return;
    stage_.reset();
    if (isConst) handleConst(cv, same);
    else if (same) handleRepeat();
}

// ============================ streaming decoder ============================

enum DecodeOutputMode { DecodeWholeRaw = 0, DecodeRowSink = 1 };

struct DecodeWorkspace {
    // WholeRaw: output is the full raw plane buffer (rawBytes capacity).
    // RowSink: output is one row scratch; completed rows are delivered to
    // rowSink (tentative until finish() commits) and copied to history.
    uint8_t* output; size_t outputCapacity;
    uint8_t* history; size_t historyCapacity; // RowSink only; fixed 65,536 B
    ByteSink rowSink;
    uint8_t* inputScratch; size_t inputScratchCapacity; // >= 1,024 B
    uint64_t maxRawBytes; // 0 => 0xFFFFFFFF
    DecodeWorkspace() : output(nullptr), outputCapacity(0), history(nullptr), historyCapacity(0),
        rowSink(), inputScratch(nullptr), inputScratchCapacity(0), maxRawBytes(0) {
        rowSink.ctx = nullptr; rowSink.write = nullptr;
    }
};

struct DecodePlan {
    size_t alignment, totalBytes;
    size_t stateOffset, stateBytes;
    size_t inputScratchOffset, inputScratchBytes;
    size_t rowOffset, rowBytes;             // RowSink: callers row scratch (maxWidth)
    size_t historyOffset, historyBytes;     // RowSink: 65,536 B
    DecodePlan() { std::memset(this, 0, sizeof(*this)); }
};

struct DecodeInfo {
    uint8_t layoutflags;
    uint32_t width, height, cw, ch, planes, headerBytes;
    uint64_t rawBytes, payloadBits, payloadBytes, totalBytes;
    uint64_t rows, copiedRows, constRows, repeatRows, codedRows;
    uint64_t constRunTokens, repeatRunTokens;
    DecodeInfo() { std::memset(this, 0, sizeof(*this)); }
};

struct BitCursor {
    const uint8_t* buf;
    size_t availBits;
    size_t pos;
};

inline bool readBits(BitCursor& c, int n, uint32_t& out) {
    if (n == 0) { out = 0; return true; }
    if (n < 0 || n > 32) return false;
    if ((size_t)n > c.availBits - c.pos) return false;
    uint32_t v = 0; int shift = 0; int need = n;
    while (need > 0) {
        const size_t byte = c.pos >> 3;
        const int off = (int)(c.pos & 7u);
        int take = 8 - off;
        if (take > need) take = need;
        const uint32_t mask = take == 32 ? 0xFFFFFFFFu : ((1u << take) - 1u);
        v |= (((uint32_t)c.buf[byte] >> off) & mask) << shift;
        c.pos += (size_t)take; shift += take; need -= take;
    }
    out = v;
    return true;
}

inline Status readGammaBits(BitCursor& c, uint32_t& n) {
    uint32_t k = 0;
    for (;;) {
        uint32_t bit = 0;
        if (!readBits(c, 1, bit)) return NEED_MORE;
        if (bit) break;
        if (++k > 16u) return ERR_RUN;
    }
    uint32_t r = 0;
    for (uint32_t i = 0; i < k; ++i) {
        uint32_t bit = 0;
        if (!readBits(c, 1, bit)) return NEED_MORE;
        r = (r << 1) | bit;
    }
    n = (1u << k) | r;
    return OK;
}

class StreamDecoder {
public:
    StreamDecoder();
    StreamDecoder(const StreamDecoder&) = delete;
    StreamDecoder& operator=(const StreamDecoder&) = delete;

    static Status plan(DecodeOutputMode mode, uint32_t maxWidth, DecodePlan* out);
    static StreamDecoder* attach(void* block, size_t blockBytes, const DecodePlan& plan);

    Status begin(const DecodeWorkspace& ws, DecodeOutputMode mode);
    Status feed(const uint8_t* data, size_t len);
    Status finish();

    bool committed() const { return committed_; }
    bool finished() const { return finished_; }
    Status error() const { return err_; }
    const DecodeInfo& info() const { return info_; }
    size_t bufferedBytes() const { return inLen_; }
    size_t stateBytes() const { return sizeof(StreamDecoder); }

private:
    enum State : uint8_t { ST_HEADER = 0, ST_PAYLOAD = 1, ST_TAIL = 2, ST_COMPLETE = 3, ST_FAILED = 4 };
    Status fail(Status s) { failed_ = true; err_ = s; state_ = ST_FAILED; return s; }
    Status pushHeaderByte(uint8_t b);
    Status advance();
    Status stepToken();
    Status tryTail();
    Status decodeGhToBlock(BitCursor& c, int tag, uint32_t n, const uint8_t* above,
                           const uint8_t* row, uint32_t x, uint8_t* blk);
    Status decodeGap8ToBlock(BitCursor& c, uint32_t n, const uint8_t* above,
                             const uint8_t* row, uint32_t x, uint8_t* blk);
    void commitCursor(size_t pos);
    void enterTail();
    Status finishAdvanceRows(uint32_t plane, uint32_t newY);
    uint8_t* rowPtr(uint32_t plane, uint32_t y);
    const uint8_t* abovePtr(uint32_t plane, uint32_t y) const;

    DecodeWorkspace ws_;
    DecodeOutputMode mode_;
    bool begun_, started_, finished_, failed_, committed_;
    Status err_;
    State state_;
    uint8_t hdr_[11]; uint32_t hdrLen_;
    uint32_t headerBytes_;
    uint8_t flags_; uint32_t w_, h_, cw_, ch_; int planes_; bool rowRun_, gap8_;
    uint32_t pws_[4], phs_[4]; uint64_t offs_[4];
    uint32_t plane_, y_, x_; bool inRowBody_;
    uint8_t* inBuf_; size_t inBufCap_, inLen_;
    size_t bitOff_;
    uint64_t maxRaw_used_;
    uint32_t crc_; uint64_t crcBytes_;
    uint64_t payloadBits_, payloadBytes_;
    DecodeInfo info_;
};

inline StreamDecoder::StreamDecoder() : ws_(), mode_(DecodeWholeRaw), begun_(false),
    started_(false), finished_(false), failed_(false), committed_(false), err_(OK), state_(ST_HEADER),
    hdr_(), hdrLen_(0), headerBytes_(0), flags_(0), w_(0), h_(0), cw_(0), ch_(0), planes_(0),
    rowRun_(false), gap8_(false), pws_(), phs_(), offs_(), plane_(0), y_(0), x_(0),
    inRowBody_(false), inBuf_(nullptr), inBufCap_(0), inLen_(0), bitOff_(0), maxRaw_used_(0),
    crc_(0xFFFFFFFFu), crcBytes_(0), payloadBits_(0), payloadBytes_(0), info_() {}

inline Status StreamDecoder::plan(DecodeOutputMode mode, uint32_t maxWidth, DecodePlan* out) {
    if (!out) return ERR_ARG;
    if (mode != DecodeWholeRaw && mode != DecodeRowSink) return ERR_ARG;
    if (mode == DecodeRowSink && (maxWidth == 0u || maxWidth > kMaxDimension)) return ERR_LIMIT;
    const size_t a = alignof(StreamDecoder);
    size_t off = 0; DecodePlan p;
    p.alignment = a;
    p.stateOffset = alignUpSize(off, a);
    p.stateBytes = sizeof(StreamDecoder);
    if (p.stateOffset > (size_t)-1 - p.stateBytes) return ERR_ARG;
    off = p.stateOffset + p.stateBytes;
    p.inputScratchOffset = alignUpSize(off, 8u);
    p.inputScratchBytes = kDecodeInputScratchBytes;
    if (p.inputScratchOffset > (size_t)-1 - p.inputScratchBytes) return ERR_ARG;
    off = p.inputScratchOffset + p.inputScratchBytes;
    p.rowOffset = alignUpSize(off, 8u);
    p.rowBytes = (mode == DecodeRowSink) ? (size_t)maxWidth : 0u;
    if (p.rowOffset > (size_t)-1 - p.rowBytes) return ERR_ARG;
    off = p.rowOffset + p.rowBytes;
    p.historyOffset = alignUpSize(off, 8u);
    p.historyBytes = (mode == DecodeRowSink) ? kHistoryBytes : 0u;
    if (p.historyOffset > (size_t)-1 - p.historyBytes) return ERR_ARG;
    off = p.historyOffset + p.historyBytes;
    p.totalBytes = alignUpSize(off, a);
    *out = p;
    return OK;
}

inline StreamDecoder* StreamDecoder::attach(void* block, size_t blockBytes, const DecodePlan& plan) {
    if (!block || blockBytes < plan.totalBytes) return nullptr;
    if (plan.stateOffset > plan.totalBytes || plan.stateBytes != sizeof(StreamDecoder)) return nullptr;
    uint8_t* base = (uint8_t*)block;
    if (((uintptr_t)(base + plan.stateOffset) & (alignof(StreamDecoder) - 1u)) != 0u) return nullptr;
    return new (base + plan.stateOffset) StreamDecoder();
}

inline Status StreamDecoder::begin(const DecodeWorkspace& ws, DecodeOutputMode mode) {
    if (mode != DecodeWholeRaw && mode != DecodeRowSink) return ERR_ARG;
    begun_ = false; started_ = false; finished_ = false; failed_ = false; committed_ = false;
    err_ = OK; state_ = ST_HEADER;
    if (!ws.inputScratch || ws.inputScratchCapacity < kDecodeInputScratchBytes) return ERR_CAPACITY;
    if (mode == DecodeWholeRaw) {
        if (!ws.output || ws.outputCapacity == 0u) return ERR_CAPACITY;
    } else {
        if (!ws.rowSink.write) return ERR_ARG;
        if (!ws.output || ws.outputCapacity == 0u) return ERR_CAPACITY;
        if (!ws.history || ws.historyCapacity < kHistoryBytes) return ERR_CAPACITY;
    }
    ws_ = ws; mode_ = mode;
    hdrLen_ = 0; headerBytes_ = 0; bitOff_ = 0; crc_ = 0xFFFFFFFFu; crcBytes_ = 0;
    payloadBits_ = 0; payloadBytes_ = 0; info_ = DecodeInfo();
    plane_ = 0; y_ = 0; x_ = 0; inRowBody_ = false; bitOff_ = 0;
    inBuf_ = ws.inputScratch; inBufCap_ = ws.inputScratchCapacity; inLen_ = 0;
    maxRaw_used_ = ws.maxRawBytes == 0u ? kMaxRawBytes : (ws.maxRawBytes > kMaxRawBytes ? kMaxRawBytes : ws.maxRawBytes);
    begun_ = true; started_ = true;
    return OK;
}

inline Status StreamDecoder::pushHeaderByte(uint8_t b) {
    if (hdrLen_ >= 11u) return ERR_LIMIT;
    hdr_[hdrLen_++] = b;
    crc_ = crc32Update(crc_, &b, 1u);
    if (hdrLen_ == 4u) {
        if (isLegacyMagic(hdr_)) return ERR_LEGACY;
        if (std::memcmp(hdr_, "QNC2", 4u) != 0) return ERR_MAGIC;
        return NEED_MORE;
    }
    if (hdrLen_ < 5u) return NEED_MORE;
    if (hdrLen_ == 5u) {
        const uint8_t f = hdr_[4];
        if (!flagsValid(f)) return ERR_FLAGS;
        if (!flagsSupported(f)) return ERR_UNSUPPORTED;
    }
    size_t off = 5u, used = 0;
    uint32_t w = 0, h = 0;
    Status s = readUlebAvail(hdr_ + off, (size_t)hdrLen_ - off, w, used);
    if (s == NEED_MORE) return NEED_MORE;
    if (s != OK) return s;
    off += used;
    s = readUlebAvail(hdr_ + off, (size_t)hdrLen_ - off, h, used);
    if (s == NEED_MORE) return NEED_MORE;
    if (s != OK) return s;
    off += used;
    if (off != (size_t)hdrLen_) return ERR_LIMIT; // defensive: bytes only arrive one at a time
    if (w == 0u || h == 0u) return ERR_DIMENSIONS;
    const uint8_t f = hdr_[4];
    const uint64_t raw = rawBytesForFlags(f, w, h);
    if (raw == 0u || raw > kMaxRawBytes || raw > maxRaw_used_) return ERR_LIMIT;
    if (mode_ == DecodeWholeRaw) {
        if (!ws_.output || (uint64_t)ws_.outputCapacity < raw) return ERR_CAPACITY;
    } else {
        if (!ws_.output || (uint64_t)ws_.outputCapacity < (uint64_t)w) return ERR_CAPACITY;
    }
    flags_ = f; w_ = w; h_ = h; cw_ = (w + 1u) / 2u; ch_ = (h + 1u) / 2u;
    planes_ = (f == kFlagsI420) ? 3 : 4;
    rowRun_ = (f == kFlagsYuvaRowRun || f == kFlagsYuvaGap8);
    gap8_ = (f == kFlagsYuvaGap8);
    pws_[0] = w; phs_[0] = h; pws_[1] = cw_; phs_[1] = ch_;
    pws_[2] = cw_; phs_[2] = ch_; pws_[3] = w; phs_[3] = h;
    const uint64_t ys = (uint64_t)w * (uint64_t)h, cs = (uint64_t)cw_ * (uint64_t)ch_;
    offs_[0] = 0; offs_[1] = ys; offs_[2] = ys + cs; offs_[3] = ys + 2u * cs;
    plane_ = 0; y_ = 0; x_ = 0; inRowBody_ = false;
    headerBytes_ = hdrLen_;
    payloadBits_ = 0; payloadBytes_ = 0;
    info_ = DecodeInfo();
    info_.layoutflags = flags_; info_.width = w; info_.height = h; info_.cw = cw_; info_.ch = ch_;
    info_.planes = (uint32_t)planes_; info_.headerBytes = headerBytes_; info_.rawBytes = raw;
    state_ = ST_PAYLOAD;
    inLen_ = 0; bitOff_ = 0; crcBytes_ = 0;
    return OK;
}

// (helper defined here; maxRaw_used_ is kept as a member below via layout)
inline uint8_t* StreamDecoder::rowPtr(uint32_t plane, uint32_t y) {
    if (mode_ == DecodeRowSink) return ws_.output;
    return ws_.output + offs_[plane] + (size_t)y * (size_t)pws_[plane];
}
inline const uint8_t* StreamDecoder::abovePtr(uint32_t plane, uint32_t y) const {
    if (mode_ == DecodeRowSink) return ws_.history;
    return ws_.output + offs_[plane] + (size_t)(y - 1u) * (size_t)pws_[plane];
}

inline Status StreamDecoder::decodeGhToBlock(BitCursor& c, int tag, uint32_t n,
                                             const uint8_t* above, const uint8_t* row,
                                             uint32_t x, uint8_t* blk) {
    if (tag < 0 || tag > 14) return ERR_GRAMMAR;
    int prev = above ? 0 : ((x == 0u) ? 0 : (int)row[x - 1u]);
    if (tag < 8) {
        const int ww = kWidths[tag];
        for (uint32_t i = 0; i < n; ++i) {
            uint32_t u = 0;
            if (ww != 0 && !readBits(c, ww, u)) return NEED_MORE;
            const int d = unzigzag(u);
            if (above) blk[i] = (uint8_t)(((int)above[x + i] + d) & 255);
            else { prev = (prev + d) & 255; blk[i] = (uint8_t)prev; }
        }
    } else if (tag < 14) {
        const int k = tag - 8;
        for (uint32_t i = 0; i < n; ++i) {
            uint32_t q = 0;
            for (;;) {
                uint32_t bit = 0;
                if (!readBits(c, 1, bit)) return NEED_MORE;
                if (bit) break;
                if (++q > 255u) return ERR_BITS;
            }
            uint32_t rem = 0;
            if (k && !readBits(c, k, rem)) return NEED_MORE;
            const uint32_t u = (q << k) | rem;
            if (u > 255u) return ERR_BITS;
            const int d = unzigzag(u);
            if (above) blk[i] = (uint8_t)(((int)above[x + i] + d) & 255);
            else { prev = (prev + d) & 255; blk[i] = (uint8_t)prev; }
        }
    } else {
        for (uint32_t i = 0; i < n; ++i) {
            uint32_t u = 0; bool found = false;
            for (int j = 0; j < 4; ++j) {
                uint32_t bit = 0;
                if (!readBits(c, 1, bit)) return NEED_MORE;
                if (bit) { u = (uint32_t)j; found = true; break; }
            }
            if (!found) {
                if (!readBits(c, 8, u)) return NEED_MORE;
                if (u < 4u) return ERR_GRAMMAR;
            }
            const int d = unzigzag(u);
            if (above) blk[i] = (uint8_t)(((int)above[x + i] + d) & 255);
            else { prev = (prev + d) & 255; blk[i] = (uint8_t)prev; }
        }
    }
    return OK;
}

inline Status StreamDecoder::decodeGap8ToBlock(BitCursor& c, uint32_t n,
                                               const uint8_t* above, const uint8_t* row,
                                               uint32_t x, uint8_t* blk) {
    int prev = above ? 0 : ((x == 0u) ? 0 : (int)row[x - 1u]);
    uint32_t pos = 0;
    while (pos < n) {
        uint32_t gn = 0;
        Status s = readGammaBits(c, gn);
        if (s != OK) return s;
        if (gn == 0u) return ERR_RUN;
        const uint32_t gap = gn - 1u;
        if (gap > n - pos) return ERR_RUN;
        for (uint32_t j = 0; j < gap; ++j) {
            if (above) blk[pos] = above[x + pos];
            else blk[pos] = (uint8_t)prev;
            ++pos;
        }
        if (pos == n) return OK;
        uint32_t u = 0;
        if (!readBits(c, 8, u)) return NEED_MORE;
        if (u == 0u) return ERR_GRAMMAR;
        const int d = unzigzag(u);
        if (above) blk[pos] = (uint8_t)(((int)above[x + pos] + d) & 255);
        else { prev = (prev + d) & 255; blk[pos] = (uint8_t)prev; }
        ++pos;
    }
    return OK;
}

inline void StreamDecoder::commitCursor(size_t pos) {
    const size_t full = pos >> 3;
    if (full > 0u) {
        crc_ = crc32Update(crc_, inBuf_, full);
        crcBytes_ += (uint64_t)full;
        if (full < inLen_) std::memmove(inBuf_, inBuf_ + full, inLen_ - full);
        inLen_ -= full;
        pos -= full * 8u;
    }
    bitOff_ = pos; // 0..7
}

inline void StreamDecoder::enterTail() {
    const uint64_t p = crcBytes_ * 8u + (uint64_t)bitOff_;
    payloadBits_ = p;
    payloadBytes_ = (p + 7u) / 8u;
    info_.payloadBits = payloadBits_; info_.payloadBytes = payloadBytes_;
    info_.totalBytes = (uint64_t)headerBytes_ + payloadBytes_ + 4u;
    state_ = ST_TAIL;
}

inline Status StreamDecoder::tryTail() {
    const uint64_t remainPayload = payloadBytes_ - crcBytes_;
    if (remainPayload > 1u) return ERR_LIMIT; // defensive
    const uint64_t need = remainPayload + 4u;
    if ((uint64_t)inLen_ > need) return ERR_TRAILING;
    if ((uint64_t)inLen_ < need) return NEED_MORE;
    if (remainPayload == 1u) {
        const uint32_t rembits = (uint32_t)(payloadBits_ & 7u);
        const uint8_t last = inBuf_[0];
        crc_ = crc32Update(crc_, inBuf_, 1u);
        crcBytes_ = payloadBytes_;
        if (rembits != 0u && (uint8_t)(last >> rembits) != 0u) return ERR_PADDING;
    }
    const uint32_t stored = readLE32(inBuf_ + (size_t)remainPayload);
    if ((crc_ ^ 0xFFFFFFFFu) != stored) return ERR_CRC;
    state_ = ST_COMPLETE;
    info_.payloadBits = payloadBits_; info_.payloadBytes = payloadBytes_;
    info_.totalBytes = (uint64_t)headerBytes_ + payloadBytes_ + 4u;
    return OK;
}

inline Status StreamDecoder::finishAdvanceRows(uint32_t plane, uint32_t newY) {
    if (newY >= phs_[plane]) {
        const uint32_t np = plane + 1u;
        if (np >= (uint32_t)planes_) {
            plane_ = np; y_ = 0; x_ = 0; inRowBody_ = false;
            enterTail();
            return OK;
        }
        plane_ = np; y_ = 0; x_ = 0; inRowBody_ = false;
        return OK;
    }
    plane_ = plane; y_ = newY; x_ = 0; inRowBody_ = false;
    return OK;
}

inline Status StreamDecoder::stepToken() {
    const uint32_t plane = plane_;
    const uint32_t y = y_;
    if (plane >= (uint32_t)planes_) return ERR_ARG;
    const uint32_t ph = phs_[plane];
    const uint32_t pw = pws_[plane];
    BitCursor cur;
    cur.buf = inBuf_; cur.availBits = (size_t)inLen_ * 8u; cur.pos = bitOff_;
    uint32_t x = x_;
    bool body = inRowBody_;
    uint8_t* const row = rowPtr(plane, y);
    const uint8_t* const above = (y > 0u) ? abovePtr(plane, y) : nullptr;

    if (!body) {
        if (rowRun_) {
            uint32_t b0 = 0;
            if (!readBits(cur, 1, b0)) return NEED_MORE;
            if (b0 == 0u) { body = true; x = 0; }
            else {
                uint32_t b1 = 0;
                if (!readBits(cur, 1, b1)) return NEED_MORE;
                if (b1 == 0u) { // REPEAT_RUN
                    if (y == 0u) return ERR_PREFIX;
                    uint32_t n = 0;
                    Status s = readGammaBits(cur, n);
                    if (s != OK) return s;
                    if (n == 0u || n > ph - y) return ERR_RUN;
                    if (mode_ == DecodeRowSink) {
                        for (uint32_t r = 0; r < n; ++r)
                            if (!ws_.rowSink.write(ws_.rowSink.ctx, ws_.history, pw)) return ERR_IO;
                    } else {
                        const uint8_t* src = row - pw; // previous row (y>0)
                        for (uint32_t r = 0; r < n; ++r)
                            std::memcpy(row + (size_t)r * pw, src, pw);
                    }
                    commitCursor(cur.pos);
                    info_.rows += n; info_.repeatRows += n; ++info_.repeatRunTokens;
                    return finishAdvanceRows(plane, y + n);
                }
                // CONST_RUN
                uint32_t v = 0;
                if (!readBits(cur, 8, v)) return NEED_MORE;
                uint32_t n = 0;
                Status s = readGammaBits(cur, n);
                if (s != OK) return s;
                if (n == 0u || n > ph - y) return ERR_RUN;
                if (mode_ == DecodeRowSink) {
                    std::memset(ws_.output, (int)v, pw);
                    for (uint32_t r = 0; r < n; ++r)
                        if (!ws_.rowSink.write(ws_.rowSink.ctx, ws_.output, pw)) return ERR_IO;
                    std::memcpy(ws_.history, ws_.output, pw);
                } else {
                    for (uint32_t r = 0; r < n; ++r)
                        std::memset(row + (size_t)r * pw, (int)v, pw);
                }
                commitCursor(cur.pos);
                info_.rows += n; info_.constRows += n; ++info_.constRunTokens;
                return finishAdvanceRows(plane, y + n);
            }
        } else { // baseline COPY_ROW
            if (y > 0u) {
                uint32_t cp = 0;
                if (!readBits(cur, 1, cp)) return NEED_MORE;
                if (cp == 1u) {
                    if (mode_ == DecodeRowSink) {
                        if (!ws_.rowSink.write(ws_.rowSink.ctx, ws_.history, pw)) return ERR_IO;
                    } else {
                        std::memmove(row, above, pw);
                    }
                    commitCursor(cur.pos);
                    info_.rows += 1u; info_.copiedRows += 1u;
                    return finishAdvanceRows(plane, y + 1u);
                }
                body = true; x = 0;
            } else {
                body = true; x = 0;
            }
        }
    }

    // body == true: one block token (or RUN token) starting at x.
    if (x >= pw) return ERR_GRAMMAR;
    const uint32_t n = (pw - x > 16u) ? 16u : (pw - x);
    uint32_t tag = 0;
    if (!readBits(cur, 4, tag)) return NEED_MORE;
    uint8_t blk[16];
    uint32_t advanceX = x;
    if (tag == 15u) {
        uint32_t ext = 0;
        if (!readBits(cur, 1, ext)) return NEED_MORE;
        if (ext == 0u) {
            if (n < 16u) return ERR_RUN;
            uint32_t cc = 0;
            if (!readBits(cur, 8, cc)) return NEED_MORE;
            const uint32_t count = cc + 1u;
            const uint32_t fullRemaining = (pw - x) / 16u;
            if (count > fullRemaining) return ERR_RUN;
            const uint8_t prev = (x == 0u) ? (uint8_t)0 : row[x - 1u];
            std::memset(row + x, (int)prev, (size_t)count * 16u);
            advanceX = x + count * 16u;
        } else if (gap8_) {
            uint32_t inner = 0;
            if (!readBits(cur, 4, inner)) return NEED_MORE;
            if (inner == 15u) {
                uint32_t pred = 0;
                if (!readBits(cur, 1, pred)) return NEED_MORE;
                if (pred == 1u && y == 0u) return ERR_PREFIX;
                Status s = decodeGap8ToBlock(cur, n, pred ? above : nullptr, row, x, blk);
                if (s != OK) return s;
                std::memcpy(row + x, blk, n);
                advanceX = x + n;
            } else {
                if (y == 0u) return ERR_PREFIX;
                Status s = decodeGhToBlock(cur, (int)inner, n, above, row, x, blk);
                if (s != OK) return s;
                std::memcpy(row + x, blk, n);
                advanceX = x + n;
            }
        } else {
            if (y == 0u) return ERR_PREFIX;
            uint32_t inner = 0;
            if (!readBits(cur, 4, inner)) return NEED_MORE;
            if (inner == 15u) return ERR_GRAMMAR;
            Status s = decodeGhToBlock(cur, (int)inner, n, above, row, x, blk);
            if (s != OK) return s;
            std::memcpy(row + x, blk, n);
            advanceX = x + n;
        }
    } else {
        Status s = decodeGhToBlock(cur, (int)tag, n, nullptr, row, x, blk);
        if (s != OK) return s;
        std::memcpy(row + x, blk, n);
        advanceX = x + n;
    }
    if (advanceX == pw) {
        if (mode_ == DecodeRowSink) {
            if (!ws_.rowSink.write(ws_.rowSink.ctx, row, pw)) return ERR_IO;
            std::memcpy(ws_.history, row, pw);
        }
        commitCursor(cur.pos);
        info_.rows += 1u; info_.codedRows += 1u;
        return finishAdvanceRows(plane, y + 1u);
    }
    commitCursor(cur.pos);
    plane_ = plane; y_ = y; x_ = advanceX; inRowBody_ = true;
    return OK;
}

inline Status StreamDecoder::advance() {
    for (;;) {
        if (state_ == ST_COMPLETE) return OK;
        if (state_ == ST_FAILED) return err_ != OK ? err_ : ERR_ARG;
        if (state_ == ST_TAIL) return tryTail();
        if (state_ == ST_PAYLOAD) {
            if (plane_ >= (uint32_t)planes_) { enterTail(); continue; }
            Status s = stepToken();
            if (s == NEED_MORE) return NEED_MORE;
            if (s != OK) return s;
            continue;
        }
        return ERR_TRUNCATED;
    }
}

inline Status StreamDecoder::feed(const uint8_t* data, size_t len) {
    if (!begun_) return ERR_ARG;
    if (state_ == ST_FAILED) return err_;
    if (finished_) return len == 0u ? NEED_MORE : fail(ERR_TRAILING);
    if (len > 0u && !data) return fail(ERR_ARG);
    size_t i = 0;
    while (i < len) {
        if (state_ == ST_HEADER) {
            Status s = pushHeaderByte(data[i++]);
            if (s == NEED_MORE) continue;
            if (s != OK) return fail(s);
            continue;
        }
        if (state_ == ST_PAYLOAD || state_ == ST_TAIL) {
            const size_t freeBytes = inBufCap_ - inLen_;
            if (freeBytes == 0u) {
                Status s = advance();
                if (s == NEED_MORE) return fail(ERR_OVERFLOW);
                if (s != OK) return fail(s);
                if (state_ == ST_COMPLETE) return fail(ERR_TRAILING);
                continue;
            }
            size_t take = len - i;
            if (take > freeBytes) take = freeBytes;
            std::memcpy(inBuf_ + inLen_, data + i, take);
            inLen_ += take; i += take;
            Status s = advance();
            if (s != OK && s != NEED_MORE) return fail(s);
            if (state_ == ST_COMPLETE) {
                if (i < len) return fail(ERR_TRAILING);
                return NEED_MORE;
            }
            continue;
        }
        if (state_ == ST_COMPLETE) return fail(ERR_TRAILING);
        return fail(ERR_ARG);
    }
    if (state_ == ST_PAYLOAD || state_ == ST_TAIL) {
        Status s = advance();
        if (s != OK && s != NEED_MORE) return fail(s);
    }
    return NEED_MORE;
}

inline Status StreamDecoder::finish() {
    if (!begun_) return ERR_ARG;
    if (state_ == ST_FAILED) { finished_ = true; return err_; }
    if (state_ == ST_COMPLETE) { committed_ = true; finished_ = true; return OK; }
    if (state_ == ST_HEADER) { finished_ = true; return fail(ERR_TRUNCATED); }
    if (state_ == ST_PAYLOAD || state_ == ST_TAIL) {
        Status s = advance();
        if (s == NEED_MORE) { finished_ = true; return fail(ERR_TRUNCATED); }
        if (s != OK) { finished_ = true; return fail(s); }
        if (state_ == ST_COMPLETE) { committed_ = true; finished_ = true; return OK; }
        finished_ = true; return fail(ERR_TRUNCATED);
    }
    finished_ = true; return fail(ERR_TRUNCATED);
}

} // namespace stream12
