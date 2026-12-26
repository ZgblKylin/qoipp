#ifndef QN_YUVA11_HPP
#define QN_YUVA11_HPP
// QNC2 compact container + YUVA420P ROW RUN + sparse gap8 residual (round 11).
// C++17 prototype; authoritative format: FORMAT.md in this directory.
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <vector>
#include <algorithm>
#include <utility>

namespace qnc2 {

enum Status : int {
    OK = 0, NEED_MORE = 1, ERR_ARG = 2, ERR_IO = 3, ERR_CAPACITY = 4,
    ERR_MAGIC = 5, ERR_LEGACY = 6, ERR_FLAGS = 7, ERR_DIMENSIONS = 8,
    ERR_LIMIT = 9, ERR_TRUNCATED = 10, ERR_TRAILING = 11, ERR_PADDING = 12,
    ERR_CRC = 13, ERR_GRAMMAR = 14, ERR_BITS = 15, ERR_PREFIX = 16,
    ERR_RUN = 17, ERR_UNSUPPORTED = 18, ERR_OVERFLOW = 19
};

inline const char* status_name(Status s) {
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

static const uint8_t kMagic[4] = {'Q','N','C','2'};
static const uint8_t kFlagsYuva10 = 0x05;   // planarity=1, alpha=1, syntax=0
static const uint8_t kFlagsRowRun = 0x0D;   // planarity=1, alpha=1, syntax=1
static const uint8_t kFlagsGap8 = 0x15;     // planarity=1, alpha=1, syntax=2
static const uint32_t kMaxDim = 65536;
static const uint64_t kMaxRaw = 0xFFFFFFFFull;

inline bool isLegacyMagic(const uint8_t* p) {
    static const char* names[] = {"QNC1","QNRG","QNRY","QNY8","QNY9","QNA9","QNXT"};
    for (const char* m : names) if (std::memcmp(p, m, 4u) == 0) return true;
    return false;
}
inline bool flagsValid(uint8_t f) {
    return f == 0x00 || f == 0x04 || f == 0x01 || f == 0x05 || f == 0x0D || f == 0x15;
}
inline bool flagsSupported(uint8_t f) { return f == kFlagsYuva10 || f == kFlagsRowRun || f == kFlagsGap8; }
inline bool gap8Enabled(uint8_t f) { return f == kFlagsGap8; }

inline uint32_t crc32_update(uint32_t c, const uint8_t* p, size_t n) {
    for (size_t i = 0; i < n; ++i) {
        c ^= (uint32_t)p[i];
        for (int b = 0; b < 8; ++b) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return c;
}
inline uint32_t crc32_ieee(const uint8_t* p, size_t n) {
    return crc32_update(0xFFFFFFFFu, p, n) ^ 0xFFFFFFFFu;
}

inline uint64_t rawBytesFor(uint8_t flags, uint32_t w, uint32_t h) {
    uint64_t cw = ((uint64_t)w + 1u) / 2u, ch = ((uint64_t)h + 1u) / 2u;
    uint64_t wh = (uint64_t)w * h;
    int layout = flags & 3;
    bool alpha = (flags & 4) != 0;
    if (layout == 0) return wh * (alpha ? 4u : 3u);
    if (layout == 1) return wh + 2u * cw * ch + (alpha ? wh : 0u);
    return 0;
}

struct Header {
    uint8_t layoutflags = 0;
    uint32_t width = 0, height = 0;
    uint32_t header_bytes = 0;
    uint64_t raw_bytes = 0;
};

// Returns NEED_MORE when more bytes are required; callers doing one-shot map it to ERR_TRUNCATED.
inline Status readUleb(const uint8_t* p, size_t avail, uint32_t limit, uint32_t& out, size_t& used) {
    uint64_t val = 0;
    used = 0;
    for (size_t i = 0; i < 3; ++i) {
        if (i >= avail) return NEED_MORE;
        uint8_t b = p[i];
        val |= (uint64_t)(b & 0x7Fu) << (7u * i);
        ++used;
        if ((b & 0x80u) == 0) {
            if (i > 0 && b == 0) return ERR_GRAMMAR; // overlong (terminal zero group)
            if (val > limit) return ERR_LIMIT;
            out = (uint32_t)val;
            return OK;
        }
    }
    return ERR_LIMIT; // a fourth byte would be required
}

inline Status parseHeader(const uint8_t* buf, size_t len, Header* out) {
    if (!buf || !out) return ERR_ARG;
    if (len < 4u) return ERR_TRUNCATED;
    if (isLegacyMagic(buf)) return ERR_LEGACY;
    if (std::memcmp(buf, kMagic, 4u) != 0) return ERR_MAGIC;
    if (len < 5u) return ERR_TRUNCATED;
    uint8_t f = buf[4];
    if (!flagsValid(f)) return ERR_FLAGS;
    size_t off = 5u, used = 0;
    uint32_t w = 0, h = 0;
    Status s = readUleb(buf + off, len - off, kMaxDim, w, used);
    if (s == NEED_MORE) return ERR_TRUNCATED;
    if (s != OK) return s;
    off += used;
    s = readUleb(buf + off, len - off, kMaxDim, h, used);
    if (s == NEED_MORE) return ERR_TRUNCATED;
    if (s != OK) return s;
    off += used;
    if (w == 0u || h == 0u) return ERR_DIMENSIONS;
    uint64_t raw = rawBytesFor(f, w, h);
    if (raw > kMaxRaw) return ERR_LIMIT;
    out->layoutflags = f; out->width = w; out->height = h;
    out->header_bytes = (uint32_t)off; out->raw_bytes = raw;
    return OK;
}

struct Stats {
    uint32_t header_bytes = 0;
    uint64_t payload_bits = 0, payload_bytes = 0, pad_bits = 0, total_bytes = 0;
    uint64_t plane_bits[4] = {0,0,0,0};
    uint32_t coded_rows = 0, const_rows = 0, repeat_rows = 0;
    uint32_t const_runs = 0, repeat_runs = 0;
    uint32_t full_blocks = 0, tail_blocks = 0, zero_run_blocks = 0;
    uint32_t left_blocks = 0, up_blocks = 0;
    // Legacy left_blocks/up_blocks count GH blocks only; gap8 has its own counters.
    uint32_t gap8_blocks = 0, gap8_full_blocks = 0, gap8_tail_blocks = 0;
    uint32_t gap8_left_blocks = 0, gap8_up_blocks = 0;
    uint64_t gap8_nonzero_samples = 0;
};

class BitWriter {
public:
    explicit BitWriter(std::vector<uint8_t>& out) : out_(out) {}
    void put(uint32_t v, int n) {
        if (n <= 0) return;
        uint64_t mask = n >= 32 ? 0xFFFFFFFFull : ((1ull << n) - 1ull);
        acc_ |= ((uint64_t)v & mask) << nbits_;
        nbits_ += n;
        bits_ += (uint64_t)n;
        while (nbits_ >= 8) {
            out_.push_back((uint8_t)(acc_ & 0xFFu));
            acc_ >>= 8; nbits_ -= 8;
        }
    }
    void putZero(int n) {
        while (n >= 32) { put(0u, 32); n -= 32; }
        if (n > 0) put(0u, n);
    }
    // Elias gamma of positive n: k zeros (k=floor(log2 n)), then n in k+1 bits MSB-first.
    void putGamma(uint32_t n) {
        uint32_t t = n; int k = 0;
        while (t > 1u) { t >>= 1; ++k; }
        putZero(k);
        for (int i = k; i >= 0; --i) put((n >> i) & 1u, 1);
    }
    void flush() {
        if (nbits_ > 0) { out_.push_back((uint8_t)(acc_ & 0xFFu)); acc_ = 0; nbits_ = 0; }
    }
    uint64_t bits() const { return bits_; }
private:
    std::vector<uint8_t>& out_;
    uint64_t acc_ = 0;
    int nbits_ = 0;
    uint64_t bits_ = 0;
};

struct RowSource {
    virtual bool read(uint8_t* dst, uint32_t n) = 0;
    virtual ~RowSource() {}
};
struct MemoryRowSource : RowSource {
    const uint8_t* data;
    size_t size;
    size_t off = 0;
    uint64_t calls = 0, bytes = 0;
    MemoryRowSource(const uint8_t* p, size_t n) : data(p), size(n) {}
    bool read(uint8_t* dst, uint32_t n) override {
        if ((size_t)n > size - off) return false;
        std::memcpy(dst, data + off, n);
        off += n; bytes += n; ++calls; return true;
    }
};

static const int kWidths[8] = {0,2,3,4,5,6,7,8};

inline int zigzagPel(int s, int pred) {
    int d = (s - pred) & 255;
    if (d >= 128) d -= 256;
    return d >= 0 ? 2 * d : -2 * d - 1;
}
inline int unzigzag(uint32_t u) { return (int)(u >> 1) ^ -(int)(u & 1u); }

// Elias gamma length for a positive integer n: 2*floor(log2(n))+1 bits.
inline uint32_t gammaBits(uint32_t n) {
    uint32_t k = 0, t = n;
    while (t > 1u) { t >>= 1; ++k; }
    return 2u * k + 1u;
}
// Body bits of one gap8 block, excluding the 10-bit header (9-bit extension
// prefix + 1-bit predictor). Matches Review10.Extra z[0].
inline uint64_t gap8BodyBits(const uint8_t* u, int n) {
    uint64_t bits = 0;
    uint32_t gap = 0;
    for (int i = 0; i < n; ++i) {
        if (u[i] != 0u) { bits += gammaBits(gap + 1u); bits += 8u; gap = 0; }
        else ++gap;
    }
    if (gap > 0u) bits += gammaBits(gap + 1u);
    return bits;
}

struct GhPlan { int tag; uint64_t payload_bits; uint64_t total_bits; };
inline GhPlan ghPlan(const uint8_t* u, int n) {
    int m = 0;
    for (int i = 0; i < n; ++i) m |= u[i];
    int w = (m == 0) ? 0 : (m < 4 ? 2 : (m < 8 ? 3 : (m < 16 ? 4 : (m < 32 ? 5 : (m < 64 ? 6 : (m < 128 ? 7 : 8))))));
    int tag = (w == 0) ? 0 : (w - 1);
    uint64_t best = (uint64_t)n * (uint64_t)w;
    int bestTag = tag;
    for (int k = 0; k <= 5; ++k) {
        uint64_t sum = 0;
        for (int i = 0; i < n; ++i) sum += (uint32_t)u[i] >> k;
        uint64_t cost = (uint64_t)n * (uint64_t)(1 + k) + sum;
        if (cost < best) { best = cost; bestTag = 8 + k; }
    }
    uint64_t c14 = 0;
    for (int i = 0; i < n; ++i) c14 += (u[i] < 4) ? ((uint64_t)u[i] + 1u) : 12u;
    if (c14 < best) { best = c14; bestTag = 14; }
    GhPlan p; p.tag = bestTag; p.payload_bits = best; p.total_bits = 4u + best; return p;
}
inline void ghWrite(BitWriter& bw, const uint8_t* u, int n, const GhPlan& p) {
    const int tag = p.tag;
    bw.put((uint32_t)tag, 4);
    if (tag < 8) {
        const int w = kWidths[tag];
        if (w) for (int i = 0; i < n; ++i) bw.put(u[i], w);
    } else if (tag < 14) {
        const int k = tag - 8;
        const uint32_t mask = k ? ((1u << k) - 1u) : 0u;
        for (int i = 0; i < n; ++i) {
            uint32_t v = u[i];
            bw.putZero((int)(v >> k));
            bw.put(1u, 1);
            if (k) bw.put(v & mask, k);
        }
    } else {
        for (int i = 0; i < n; ++i) {
            uint32_t v = u[i];
            if (v < 4u) { bw.putZero((int)v); bw.put(1u, 1); }
            else { bw.putZero(4); bw.put(v, 8); }
        }
    }
}

inline void gap8Write(BitWriter& bw, const uint8_t* u, int n) {
    uint32_t gap = 0;
    for (int i = 0; i < n; ++i) {
        if (u[i] != 0u) {
            bw.putGamma(gap + 1u);
            bw.put((uint32_t)u[i], 8);
            gap = 0;
        } else {
            ++gap;
        }
    }
    if (gap > 0u) bw.putGamma(gap + 1u);  // trailing zeros; nothing when last is nonzero
}

enum class BlockMode : int { LEGACY_LEFT, LEGACY_UP, GAP8_LEFT, GAP8_UP };
struct BlockChoice {
    BlockMode mode = BlockMode::LEGACY_LEFT;
    GhPlan plan{};
};

// Strict-improvement selection: legacy GH/Rice/tag14 plus legacy UP stay intact;
// gap8 is taken only when its 10-bit header + body is strictly shorter than the
// cheapest legacy candidate. Ties keep legacy; LEFT wins ties inside gap8.
inline BlockChoice chooseBlock(const uint8_t* ul, const uint8_t* uu, int n,
                               bool canUp, bool allowGap8) {
    GhPlan pl = ghPlan(ul, n);
    bool legacyUp = false;
    GhPlan pu{};
    if (canUp) {
        pu = ghPlan(uu, n);
        legacyUp = (pu.total_bits + 5u < pl.total_bits);
    }
    const uint64_t legacyCost = legacyUp ? (pu.total_bits + 5u) : pl.total_bits;
    if (allowGap8) {
        const uint64_t leftGap = 10u + gap8BodyBits(ul, n);
        const uint64_t upGap = canUp ? (10u + gap8BodyBits(uu, n)) : (uint64_t)~0ull;
        if (leftGap < legacyCost || upGap < legacyCost) {
            if (leftGap <= upGap) return {BlockMode::GAP8_LEFT, {}};
            return {BlockMode::GAP8_UP, {}};
        }
    }
    if (legacyUp) return {BlockMode::LEGACY_UP, pu};
    return {BlockMode::LEGACY_LEFT, pl};
}

inline void noteGap8(Stats* st, bool up, bool tail, const uint8_t* u, int n) {
    if (!st) return;
    ++st->gap8_blocks;
    if (tail) ++st->gap8_tail_blocks; else ++st->gap8_full_blocks;
    if (up) ++st->gap8_up_blocks; else ++st->gap8_left_blocks;
    for (int i = 0; i < n; ++i) if (u[i] != 0u) ++st->gap8_nonzero_samples;
}

inline void writeBlock(BitWriter& bw, const uint8_t* ul, const uint8_t* uu, int n,
                       bool canUp, bool allowGap8, bool tail, Stats* st) {
    const BlockChoice ch = chooseBlock(ul, uu, n, canUp, allowGap8);
    switch (ch.mode) {
        case BlockMode::LEGACY_LEFT:
            ghWrite(bw, ul, n, ch.plan);
            if (st) ++st->left_blocks;
            break;
        case BlockMode::LEGACY_UP:
            bw.put(15u, 4); bw.put(1u, 1); ghWrite(bw, uu, n, ch.plan);
            if (st) ++st->up_blocks;
            break;
        case BlockMode::GAP8_LEFT:
            bw.put(15u, 4); bw.put(1u, 1); bw.put(15u, 4); bw.put(0u, 1);
            gap8Write(bw, ul, n);
            noteGap8(st, false, tail, ul, n);
            break;
        case BlockMode::GAP8_UP:
            bw.put(15u, 4); bw.put(1u, 1); bw.put(15u, 4); bw.put(1u, 1);
            gap8Write(bw, uu, n);
            noteGap8(st, true, tail, uu, n);
            break;
    }
}

// Encodes one row body (YUVA10 flags7 / YUV9 flags7), optionally offering gap8.
inline void encodeCodedRowBody(BitWriter& bw, const uint8_t* row, const uint8_t* above,
                               uint32_t pw, uint32_t y, bool allowGap8, Stats* st) {
    const uint32_t full = pw / 16u;
    uint32_t pending = 0;
    auto flush = [&]() {
        if (pending == 0) return;
        uint32_t n = pending;
        while (n >= 256u) { bw.put(15u, 4); bw.put(0u, 1); bw.put(255u, 8); n -= 256u; }
        if (n >= 4u) { bw.put(15u, 4); bw.put(0u, 1); bw.put(n - 1u, 8); n = 0; }
        else for (uint32_t i = 0; i < n; ++i) bw.put(0u, 4);
        pending = 0;
    };
    for (uint32_t bi = 0; bi < full; ++bi) {
        const uint32_t x = bi * 16u;
        uint8_t ul[16] = {}, uu[16] = {};
        int ml = 0;
        int prev = (x == 0u) ? 0 : row[x - 1u];
        for (int j = 0; j < 16; ++j) {
            const int s = row[x + (uint32_t)j];
            const int vl = zigzagPel(s, prev);
            prev = s;
            ul[j] = (uint8_t)vl;
            ml |= vl;
            if (y > 0u) uu[j] = (uint8_t)zigzagPel(s, above[x + (uint32_t)j]);
        }
        if (st) ++st->full_blocks;
        // Full LEFT-all-zero blocks retain the original RUN priority; no gap8 compare.
        if (ml == 0) { ++pending; if (st) ++st->zero_run_blocks; continue; }
        flush();
        writeBlock(bw, ul, uu, 16, y > 0u, allowGap8, false, st);
    }
    flush();
    const uint32_t x = full * 16u;
    const uint32_t n = pw - x;
    if (n > 0u) {
        uint8_t ul[16] = {}, uu[16] = {};
        int prev = (x == 0u) ? 0 : row[x - 1u];
        for (uint32_t j = 0; j < n; ++j) {
            const int s = row[x + j];
            ul[j] = (uint8_t)zigzagPel(s, prev);
            prev = s;
            if (y > 0u) uu[j] = (uint8_t)zigzagPel(s, above[x + j]);
        }
        writeBlock(bw, ul, uu, (int)n, y > 0u, allowGap8, true, st);
        if (st) ++st->tail_blocks;
    }
}

inline void appendUleb(std::vector<uint8_t>& out, uint32_t v) {
    do {
        uint8_t b = (uint8_t)(v & 0x7Fu);
        v >>= 7;
        if (v) b |= 0x80u;
        out.push_back(b);
    } while (v != 0u);
}

// Single-pass, append-only YUVA420P encoder. syntax: 0=base(0x05), 1=rowrun(0x0D),
// 2=rowrun+gap8(0x15). One input row read per row; no pre-scan or output backpatch.
inline Status encodeYuva(RowSource& source, uint32_t width, uint32_t height, int syntax,
                         std::vector<uint8_t>& out, Stats* stats_out = nullptr) {
    if (syntax < 0 || syntax > 2) return ERR_ARG;
    const uint8_t flags = (syntax == 0) ? kFlagsYuva10 : ((syntax == 1) ? kFlagsRowRun : kFlagsGap8);
    const bool rowRun = (syntax != 0);
    const bool gap8 = (syntax == 2);
    if (width == 0u || height == 0u || width > kMaxDim || height > kMaxDim) return ERR_DIMENSIONS;
    const uint32_t cw = (width + 1u) / 2u, ch = (height + 1u) / 2u;
    const uint64_t raw = rawBytesFor(flags, width, height);
    if (raw > kMaxRaw) return ERR_LIMIT;
    out.clear();
    out.reserve((size_t)std::min<uint64_t>(raw * 2u + 1024u, (uint64_t)0x40000000u));
    out.insert(out.end(), kMagic, kMagic + 4);
    out.push_back(flags);
    appendUleb(out, width);
    appendUleb(out, height);
    const uint32_t header_bytes = (uint32_t)out.size();
    BitWriter bw(out);
    Stats st;
    st.header_bytes = header_bytes;
    std::vector<uint8_t> prev(width, 0u), cur(width, 0u);
    const uint32_t pws[4] = {width, cw, cw, width};
    const uint32_t phs[4] = {height, ch, ch, height};
    for (int c = 0; c < 4; ++c) {
        const uint32_t pw = pws[c], ph = phs[c];
        const uint64_t bits_start = bw.bits();
        enum RunKind { NONE, CONST, REPEAT };
        RunKind pending = NONE;
        uint32_t pcount = 0;
        uint8_t pval = 0;
        auto flush = [&]() {
            if (pending == CONST) {
                bw.put(1u, 1); bw.put(1u, 1); bw.put((uint32_t)pval, 8); bw.putGamma(pcount);
                st.const_runs++; st.const_rows += pcount;
            } else if (pending == REPEAT) {
                bw.put(1u, 1); bw.put(0u, 1); bw.putGamma(pcount);
                st.repeat_runs++; st.repeat_rows += pcount;
            }
            pending = NONE; pcount = 0;
        };
        for (uint32_t y = 0; y < ph; ++y) {
            if (!source.read(cur.data(), pw)) return ERR_IO;
            bool isConst = true;
            const uint8_t cv = cur[0];
            for (uint32_t i = 1; i < pw; ++i) if (cur[i] != cv) { isConst = false; break; }
            const bool same = (y > 0u) && (std::memcmp(cur.data(), prev.data(), pw) == 0);
            if (rowRun) {
                if (isConst) {
                    if (pending == CONST && pval == cv) ++pcount;
                    else { flush(); pending = CONST; pval = cv; pcount = 1; }
                } else if (y > 0u && same) {
                    if (pending == REPEAT) ++pcount;
                    else { flush(); pending = REPEAT; pcount = 1; }
                } else {
                    flush();
                    bw.put(0u, 1);
                    encodeCodedRowBody(bw, cur.data(), y > 0u ? prev.data() : nullptr, pw, y, gap8, &st);
                    ++st.coded_rows;
                }
            } else {
                if (y > 0u && same) {
                    bw.put(1u, 1);
                    ++st.repeat_rows;
                    std::swap(prev, cur);
                    continue;
                }
                if (y > 0u) bw.put(0u, 1);
                encodeCodedRowBody(bw, cur.data(), y > 0u ? prev.data() : nullptr, pw, y, gap8, &st);
                ++st.coded_rows;
            }
            std::swap(prev, cur);
        }
        flush();
        st.plane_bits[c] = bw.bits() - bits_start;
    }
    bw.flush();
    st.payload_bits = bw.bits();
    st.payload_bytes = (bw.bits() + 7u) / 8u;
    st.pad_bits = st.payload_bytes * 8u - st.payload_bits;
    const uint32_t crc = crc32_ieee(out.data(), out.size());
    out.push_back((uint8_t)(crc & 0xFFu));
    out.push_back((uint8_t)((crc >> 8) & 0xFFu));
    out.push_back((uint8_t)((crc >> 16) & 0xFFu));
    out.push_back((uint8_t)((crc >> 24) & 0xFFu));
    st.total_bytes = out.size();
    if (stats_out) *stats_out = st;
    return OK;
}

struct BitCursor {
    const std::vector<uint8_t>* buf = nullptr;
    uint64_t byte_base = 0;      // absolute payload byte index of (*buf)[0]
    uint64_t pos = 0;            // absolute payload bit position
    uint64_t end_bit = 0;        // absolute bit end available
    bool readBits(int n, uint32_t& out) {
        if (n == 0) { out = 0; return true; }
        if (n < 0 || n > 32 || (uint64_t)n > end_bit - pos) return false;
        uint64_t p = pos;
        uint32_t v = 0; int shift = 0, need = n;
        while (need > 0) {
            const uint64_t ab = p >> 3;
            const size_t idx = (size_t)(ab - byte_base);
            const uint8_t b = (*buf)[idx];
            const int off = (int)(p & 7u);
            int take = 8 - off; if (take > need) take = need;
            const uint32_t mask = take >= 32 ? 0xFFFFFFFFu : ((1u << take) - 1u);
            v |= (((uint32_t)b >> off) & mask) << shift;
            p += (uint64_t)take; shift += take; need -= take;
        }
        pos = p; out = v; return true;
    }
};

inline Status decodeGhBody(BitCursor& c, int tag, uint8_t* row, const uint8_t* above,
                           uint32_t x, uint32_t n) {
    if (tag < 0 || tag > 14) return ERR_GRAMMAR;
    int prev = above ? 0 : (x == 0u ? 0 : row[x - 1u]);
    if (tag < 8) {
        const int w = kWidths[tag];
        for (uint32_t i = 0; i < n; ++i) {
            uint32_t u = 0;
            if (w && !c.readBits(w, u)) return NEED_MORE;
            const int d = unzigzag(u);
            const int val = above ? ((int)above[x + i] + d) : (prev + d);
            row[x + i] = (uint8_t)(val & 255);
            if (!above) prev = row[x + i];
        }
    } else if (tag < 14) {
        const int k = tag - 8;
        for (uint32_t i = 0; i < n; ++i) {
            uint32_t q = 0;
            for (;;) {
                uint32_t bit = 0;
                if (!c.readBits(1, bit)) return NEED_MORE;
                if (bit) break;
                if (++q > 255u) return ERR_BITS;
            }
            uint32_t rem = 0;
            if (k && !c.readBits(k, rem)) return NEED_MORE;
            const uint32_t u = (q << k) | rem;
            if (u > 255u) return ERR_BITS;
            const int d = unzigzag(u);
            const int val = above ? ((int)above[x + i] + d) : (prev + d);
            row[x + i] = (uint8_t)(val & 255);
            if (!above) prev = row[x + i];
        }
    } else {
        for (uint32_t i = 0; i < n; ++i) {
            uint32_t u = 0; bool found = false;
            for (int j = 0; j < 4; ++j) {
                uint32_t bit = 0;
                if (!c.readBits(1, bit)) return NEED_MORE;
                if (bit) { u = (uint32_t)j; found = true; break; }
            }
            if (!found) {
                if (!c.readBits(8, u)) return NEED_MORE;
                if (u < 4u) return ERR_GRAMMAR;
            }
            const int d = unzigzag(u);
            const int val = above ? ((int)above[x + i] + d) : (prev + d);
            row[x + i] = (uint8_t)(val & 255);
            if (!above) prev = row[x + i];
        }
    }
    return OK;
}

inline Status readGamma(BitCursor& c, uint32_t& n);

// gap8 sparse residual block body for n samples. above==nullptr selects LEFT;
// otherwise UP. The 10-bit header (tag15, ext1, inner15, predictor) is already read.
inline Status decodeGap8(BitCursor& c, uint8_t* row, const uint8_t* above,
                         uint32_t x, uint32_t n) {
    int prev = above ? 0 : ((x == 0u) ? 0 : (int)row[x - 1u]);
    uint32_t pos = 0;
    while (pos < n) {
        uint32_t gn = 0;
        Status s = readGamma(c, gn);
        if (s != OK) return s;
        if (gn == 0u) return ERR_RUN; // defensive: gamma decodes only positive values
        const uint32_t gap = gn - 1u;
        if (gap > n - pos) return ERR_RUN; // zero run must not cross the block end
        for (uint32_t j = 0; j < gap; ++j) {
            row[x + pos] = above ? above[x + pos] : (uint8_t)prev;
            ++pos;
        }
        if (pos == n) return OK; // ended on zeros: gamma was the final item, no u follows
        uint32_t u = 0;
        if (!c.readBits(8, u)) return NEED_MORE;
        if (u == 0u) return ERR_GRAMMAR; // the 8-bit value after gamma must be nonzero
        const int d = unzigzag(u);
        if (above) {
            row[x + pos] = (uint8_t)((int)above[x + pos] + d);
        } else {
            prev = (prev + d) & 255;
            row[x + pos] = (uint8_t)prev;
        }
        ++pos;
    }
    return OK;
}

inline Status decodeCodedRow(BitCursor& c, uint8_t* row, const uint8_t* above,
                             uint32_t pw, uint32_t y, bool gap8) {
    const uint32_t full = pw / 16u;
    uint32_t bi = 0;
    while (bi < full) {
        const uint32_t x = bi * 16u;
        uint32_t tag = 0;
        if (!c.readBits(4, tag)) return NEED_MORE;
        if (tag == 15u) {
            uint32_t ext = 0;
            if (!c.readBits(1, ext)) return NEED_MORE;
            if (ext == 0u) {
                uint32_t cc = 0;
                if (!c.readBits(8, cc)) return NEED_MORE;
                const uint32_t count = cc + 1u;
                if (count > full - bi) return ERR_RUN;
                const int prev = (x == 0u) ? 0 : row[x - 1u];
                for (uint32_t r = 0; r < count; ++r) std::memset(row + (size_t)(bi + r) * 16u, prev, 16u);
                bi += count;
                continue;
            }
            if (gap8) {
                // Syntax 2: identify inner tag 15 (gap8) before the first-row UP check.
                uint32_t inner = 0;
                if (!c.readBits(4, inner)) return NEED_MORE;
                if (inner == 15u) {
                    uint32_t pred = 0;
                    if (!c.readBits(1, pred)) return NEED_MORE;
                    if (pred == 1u && y == 0u) return ERR_PREFIX;
                    Status s = decodeGap8(c, row, pred ? above : nullptr, x, 16u);
                    if (s != OK) return s;
                    ++bi; continue;
                }
                if (y == 0u) return ERR_PREFIX;
                Status s = decodeGhBody(c, (int)inner, row, above, x, 16u);
                if (s != OK) return s;
                ++bi; continue;
            }
            // Old profiles: unchanged check order and nested-tag15 rejection.
            if (y == 0u) return ERR_PREFIX;
            uint32_t bt = 0;
            if (!c.readBits(4, bt)) return NEED_MORE;
            if (bt == 15u) return ERR_GRAMMAR;
            Status s = decodeGhBody(c, (int)bt, row, above, x, 16u);
            if (s != OK) return s;
            ++bi; continue;
        }
        Status s = decodeGhBody(c, (int)tag, row, nullptr, x, 16u);
        if (s != OK) return s;
        ++bi;
    }
    const uint32_t x = full * 16u;
    const uint32_t n = pw - x;
    if (n > 0u) {
        uint32_t tag = 0;
        if (!c.readBits(4, tag)) return NEED_MORE;
        if (tag == 15u) {
            uint32_t ext = 0;
            if (!c.readBits(1, ext)) return NEED_MORE;
            if (ext == 0u) return ERR_RUN; // RUN may not cover the short tail
            if (gap8) {
                uint32_t inner = 0;
                if (!c.readBits(4, inner)) return NEED_MORE;
                if (inner == 15u) {
                    uint32_t pred = 0;
                    if (!c.readBits(1, pred)) return NEED_MORE;
                    if (pred == 1u && y == 0u) return ERR_PREFIX;
                    Status s = decodeGap8(c, row, pred ? above : nullptr, x, n);
                    if (s != OK) return s;
                    return OK;
                }
                if (y == 0u) return ERR_PREFIX;
                Status s = decodeGhBody(c, (int)inner, row, above, x, n);
                if (s != OK) return s;
                return OK;
            }
            if (y == 0u) return ERR_PREFIX;
            uint32_t bt = 0;
            if (!c.readBits(4, bt)) return NEED_MORE;
            if (bt == 15u) return ERR_GRAMMAR;
            Status s = decodeGhBody(c, (int)bt, row, above, x, n);
            if (s != OK) return s;
        } else {
            Status s = decodeGhBody(c, (int)tag, row, nullptr, x, n);
            if (s != OK) return s;
        }
    }
    return OK;
}

inline Status readGamma(BitCursor& c, uint32_t& n) {
    uint32_t k = 0;
    for (;;) {
        uint32_t bit = 0;
        if (!c.readBits(1, bit)) return NEED_MORE;
        if (bit) break;
        if (++k > 16u) return ERR_RUN;
    }
    uint32_t r = 0;
    for (uint32_t i = 0; i < k; ++i) {
        uint32_t bit = 0;
        if (!c.readBits(1, bit)) return NEED_MORE;
        r = (r << 1) | bit;
    }
    n = (1u << k) | r;
    return OK;
}

class StreamDecoder {
public:
    StreamDecoder(uint8_t* raw, size_t raw_cap, uint64_t max_raw = kMaxRaw)
        : raw_(raw), raw_cap_(raw_cap), max_raw_(max_raw) {}

    Status feed(const uint8_t* data, size_t n) {
        if (state_ == FAILED) return err_;
        if (state_ == COMPLETE) {
            if (n == 0u) return NEED_MORE;
            return fail(ERR_TRAILING);
        }
        if (n > 0u && data == nullptr) return fail(ERR_ARG);
        size_t i = 0;
        while (i < n) {
            if (state_ == HEADER) {
                hdrbuf_.push_back(data[i++]);
                Status s = tryHeader();
                if (s == NEED_MORE) continue;
                if (s != OK) return fail(s);
                continue;
            }
            if (state_ == PAYLOAD || state_ == TAIL) {
                const size_t k = std::min<size_t>(n - i, 1024u);
                ibuf_.insert(ibuf_.end(), data + i, data + i + k);
                i += k;
                Status s = advance();
                if (s == NEED_MORE) continue;
                if (s != OK) return fail(s);
                if (state_ == COMPLETE && i < n) return fail(ERR_TRAILING);
            }
        }
        return NEED_MORE;
    }

    Status finish() {
        if (state_ == FAILED) return err_;
        if (state_ == COMPLETE) { committed_ = true; return OK; }
        if (state_ == HEADER) return fail(ERR_TRUNCATED);
        if (state_ == PAYLOAD || state_ == TAIL) {
            Status s = advance();
            if (s == NEED_MORE) return fail(ERR_TRUNCATED);
            if (s != OK) return fail(s);
            if (state_ == COMPLETE) { committed_ = true; return OK; }
            return fail(ERR_TRUNCATED);
        }
        return fail(ERR_TRUNCATED);
    }

    bool committed() const { return committed_; }
    const Header& header() const { return hdr_; }
    Status lastError() const { return state_ == FAILED ? err_ : OK; }
    size_t maxBufferedBytes() const { return max_buffered_; }
private:
    enum State { HEADER, PAYLOAD, TAIL, COMPLETE, FAILED };
    uint8_t* raw_; size_t raw_cap_; uint64_t max_raw_;
    State state_ = HEADER;
    Status err_ = OK;
    bool committed_ = false;
    std::vector<uint8_t> hdrbuf_;
    std::vector<uint8_t> ibuf_;
    size_t ibase_ = 0;
    uint64_t payload_byte_base_ = 0;
    uint64_t bitpos_ = 0;
    uint64_t crc_ = 0; // CRC state with init 0xFFFFFFFF
    uint64_t crc_bytes_ = 0;
    uint32_t cur_plane_ = 0, cur_y_ = 0;
    uint64_t plane_start_bit_ = 0;
    uint32_t pws_[4] = {0,0,0,0}, phs_[4] = {0,0,0,0};
    uint64_t offs_[4] = {0,0,0,0};
    Header hdr_;
    std::vector<uint8_t> work_;
    uint64_t payload_bytes_ = 0;
    size_t max_buffered_ = 0;
    Stats* st_ = nullptr;

    Status fail(Status s) { state_ = FAILED; err_ = s; return s; }

    Status tryHeader() {
        if (hdrbuf_.size() >= 4u) {
            if (isLegacyMagic(hdrbuf_.data())) return ERR_LEGACY;
            if (std::memcmp(hdrbuf_.data(), kMagic, 4u) != 0) return ERR_MAGIC;
        } else return NEED_MORE;
        if (hdrbuf_.size() < 5u) return NEED_MORE;
        const uint8_t f = hdrbuf_[4];
        if (!flagsValid(f)) return ERR_FLAGS;
        if (!flagsSupported(f)) return ERR_UNSUPPORTED;
        size_t off = 5u, used = 0;
        uint32_t w = 0, h = 0;
        Status s = readUleb(hdrbuf_.data() + off, hdrbuf_.size() - off, kMaxDim, w, used);
        if (s == NEED_MORE) return NEED_MORE;
        if (s != OK) return s;
        off += used;
        s = readUleb(hdrbuf_.data() + off, hdrbuf_.size() - off, kMaxDim, h, used);
        if (s == NEED_MORE) return NEED_MORE;
        if (s != OK) return s;
        off += used;
        if (w == 0u || h == 0u) return ERR_DIMENSIONS;
        const uint64_t raw = rawBytesFor(f, w, h);
        if (raw > kMaxRaw || raw > max_raw_) return ERR_LIMIT;
        hdr_.layoutflags = f; hdr_.width = w; hdr_.height = h;
        hdr_.header_bytes = (uint32_t)off; hdr_.raw_bytes = raw;
        if (raw_ == nullptr || raw_cap_ < (size_t)raw) return ERR_CAPACITY;
        crc_ = crc32_update(0xFFFFFFFFu, hdrbuf_.data(), off);
        crc_bytes_ = 0;
        const uint32_t cw = (w + 1u) / 2u, ch = (h + 1u) / 2u;
        pws_[0] = w; pws_[1] = cw; pws_[2] = cw; pws_[3] = w;
        phs_[0] = h; phs_[1] = ch; phs_[2] = ch; phs_[3] = h;
        const uint64_t ys = (uint64_t)w * h, cs = (uint64_t)cw * ch;
        offs_[0] = 0; offs_[1] = ys; offs_[2] = ys + cs; offs_[3] = ys + 2u * cs;
        cur_plane_ = 0; cur_y_ = 0; bitpos_ = 0; plane_start_bit_ = 0;
        ibuf_.clear(); ibase_ = 0; payload_byte_base_ = 0;
        work_.assign(w, 0u);
        state_ = PAYLOAD;
        return OK;
    }

    void reclaim() {
        const uint64_t full = bitpos_ >> 3;
        if (crc_bytes_ < full) {
            for (uint64_t a = crc_bytes_; a < full; ++a) {
                const uint8_t b = ibuf_[(size_t)(a - payload_byte_base_)];
                crc_ = crc32_update((uint32_t)crc_, &b, 1u);
            }
            crc_bytes_ = full;
        }
        if (full > payload_byte_base_ + ibase_) {
            uint64_t target = full - payload_byte_base_;
            if (target > ibuf_.size()) target = ibuf_.size();
            ibase_ = (size_t)target;
        }
        if (ibase_ > 65536u && ibase_ * 2u > ibuf_.size()) {
            ibuf_.erase(ibuf_.begin(), ibuf_.begin() + (ptrdiff_t)ibase_);
            payload_byte_base_ += ibase_;
            ibase_ = 0;
        }
        const size_t live = ibuf_.size() - ibase_;
        if (live > max_buffered_) max_buffered_ = live;
    }

    Status decodeUnit(BitCursor& cur, uint32_t& rows_out) {
        const uint32_t c = cur_plane_, y = cur_y_;
        const uint32_t pw = pws_[c], ph = phs_[c];
        const uint32_t syntax = (hdr_.layoutflags >> 3) & 7u;
        const bool rowRun = (syntax == 1u || syntax == 2u);
        uint8_t* const dst = raw_ + offs_[c] + (size_t)y * pw;
        const uint8_t* const above = (y > 0u) ? (dst - pw) : nullptr;
        if (!rowRun) {
            if (y > 0u) {
                uint32_t copy = 0;
                if (!cur.readBits(1, copy)) return NEED_MORE;
                if (copy == 1u) { std::memcpy(dst, dst - pw, pw); rows_out = 1; return OK; }
            }
            Status s = decodeCodedRow(cur, work_.data(), above, pw, y, false);
            if (s != OK) return s;
            std::memcpy(dst, work_.data(), pw);
            rows_out = 1; return OK;
        }
        uint32_t b0 = 0;
        if (!cur.readBits(1, b0)) return NEED_MORE;
        if (b0 == 0u) {
            Status s = decodeCodedRow(cur, work_.data(), above, pw, y, gap8Enabled(hdr_.layoutflags));
            if (s != OK) return s;
            std::memcpy(dst, work_.data(), pw);
            rows_out = 1; return OK;
        }
        uint32_t b1 = 0;
        if (!cur.readBits(1, b1)) return NEED_MORE;
        if (b1 == 0u) {
            if (y == 0u) return ERR_PREFIX;
            uint32_t n = 0;
            Status s = readGamma(cur, n);
            if (s != OK) return s;
            if (n == 0u || n > ph - y) return ERR_RUN;
            const uint8_t* src = dst - pw;
            for (uint32_t r = 0; r < n; ++r) std::memcpy(dst + (size_t)r * pw, src, pw);
            rows_out = n; return OK;
        }
        uint32_t v = 0;
        if (!cur.readBits(8, v)) return NEED_MORE;
        uint32_t n = 0;
        Status s = readGamma(cur, n);
        if (s != OK) return s;
        if (n == 0u || n > ph - y) return ERR_RUN;
        for (uint32_t r = 0; r < n; ++r) std::memset(dst + (size_t)r * pw, (int)v, pw);
        rows_out = n; return OK;
    }

    Status tryTail() {
        const uint64_t live_end = payload_byte_base_ + ibuf_.size();
        const uint64_t need_end = payload_bytes_ + 4u;
        if (live_end > need_end) return ERR_TRAILING;
        if (live_end < need_end) return NEED_MORE;
        if (crc_bytes_ < payload_bytes_) {
            for (uint64_t a = crc_bytes_; a < payload_bytes_; ++a) {
                const uint8_t b = ibuf_[(size_t)(a - payload_byte_base_)];
                crc_ = crc32_update((uint32_t)crc_, &b, 1u);
            }
            crc_bytes_ = payload_bytes_;
        }
        const uint32_t rembits = (uint32_t)(bitpos_ & 7u);
        if (rembits != 0u) {
            const uint8_t last = ibuf_[(size_t)((payload_bytes_ - 1u) - payload_byte_base_)];
            if ((uint8_t)(last >> rembits) != 0u) return ERR_PADDING;
        }
        const size_t ti = (size_t)(payload_bytes_ - payload_byte_base_);
        const uint32_t stored = (uint32_t)ibuf_[ti] | ((uint32_t)ibuf_[ti + 1] << 8) |
                               ((uint32_t)ibuf_[ti + 2] << 16) | ((uint32_t)ibuf_[ti + 3] << 24);
        if ((uint32_t)(crc_ ^ 0xFFFFFFFFu) != stored) return ERR_CRC;
        state_ = COMPLETE;
        if (st_) {
            st_->header_bytes = hdr_.header_bytes;
            st_->payload_bits = bitpos_; st_->payload_bytes = payload_bytes_;
            st_->pad_bits = payload_bytes_ * 8u - bitpos_;
            st_->total_bytes = (uint64_t)hdr_.header_bytes + payload_bytes_ + 4u;
        }
        return OK;
    }

    Status advance() {
        for (;;) {
            if (state_ == PAYLOAD) {
                BitCursor cur;
                cur.buf = &ibuf_;
                cur.byte_base = payload_byte_base_;
                cur.pos = bitpos_;
                cur.end_bit = (payload_byte_base_ + ibuf_.size()) * 8u;
                uint32_t rows = 0;
                const uint64_t saved_y = cur_y_;
                Status s = decodeUnit(cur, rows);
                if (s == NEED_MORE) return NEED_MORE;
                if (s != OK) return s;
                (void)saved_y;
                bitpos_ = cur.pos;
                cur_y_ += rows;
                if (cur_y_ >= phs_[cur_plane_]) {
                    if (st_) st_->plane_bits[cur_plane_] = bitpos_ - plane_start_bit_;
                    ++cur_plane_; cur_y_ = 0; plane_start_bit_ = bitpos_;
                    if (cur_plane_ == 4) {
                        payload_bytes_ = (bitpos_ + 7u) / 8u;
                        reclaim();
                        state_ = TAIL;
                        Status t = tryTail();
                        if (t == OK) return OK;
                        if (t == NEED_MORE) return NEED_MORE;
                        return t;
                    }
                }
                reclaim();
                continue;
            }
            if (state_ == TAIL) return tryTail();
            if (state_ == COMPLETE) return OK;
            return ERR_TRUNCATED;
        }
    }
public:
    void resetStats(Stats* st) { st_ = st; }
};

inline Status decode(const uint8_t* stream, size_t len, uint8_t* raw, size_t raw_cap,
                     size_t* raw_len_out = nullptr) {
    if (stream == nullptr) return ERR_ARG;
    if (raw_len_out) *raw_len_out = 0;
    Header h;
    Status hs = parseHeader(stream, len, &h);
    if (hs != OK) return hs;
    if (raw_len_out) *raw_len_out = (size_t)h.raw_bytes;
    if (!flagsSupported(h.layoutflags)) return ERR_UNSUPPORTED;
    if (raw == nullptr || raw_cap < (size_t)h.raw_bytes) return ERR_CAPACITY;
    StreamDecoder dec(raw, raw_cap);
    Status s = dec.feed(stream, len);
    if (s != OK && s != NEED_MORE) return s;
    return dec.finish();
}

} // namespace qnc2
#endif
