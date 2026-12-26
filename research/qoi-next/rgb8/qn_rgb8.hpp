// QOI Next round 8: RGB24 four-mode group codec (experimental, compression-rate study).
// Bit-exact stream definition: see FORMAT.md in this directory.
// Scalar reference only: no SIMD, no whole-image pre-scan, no backfill.
#ifndef QN_RGB8_HPP
#define QN_RGB8_HPP

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace qnrgb8 {

static const uint32_t kHeaderBytes = 20u;
static const uint32_t kTailBytes = 12u;
static const uint32_t kOverheadBytes = kHeaderBytes + kTailBytes;
static const uint8_t kVersion = 1u;
static const uint32_t kMaxDimension = 1u << 24;
static const uint8_t kMagic[4] = {0x51u, 0x4Eu, 0x52u, 0x47u};  // ASCII "QNRG"
static const uint32_t kCopyUpBudget = 49152u;
static const uint32_t kRunMaxGroups = 256u;

enum Layout : uint8_t { LAYOUT_RGB24 = 0 };

// v1 profile: 8-pixel groups with GW8 / long RUN / MASK+QOI / COPY_UP.
static const uint8_t FLAG_GROUP8 = 0x01u;

enum Status : int {
    OK = 0,
    ERR_ARG = 1,
    ERR_RAW_SIZE = 2,
    ERR_CAPACITY = 3,
    ERR_MAGIC = 4,
    ERR_HEADER_CRC = 5,
    ERR_VERSION = 6,
    ERR_HEADER_BYTES = 7,
    ERR_LAYOUT = 8,
    ERR_FLAGS = 9,
    ERR_DIMENSIONS = 10,
    ERR_TRUNCATED = 11,
    ERR_TRAILING = 12,
    ERR_PAYLOAD_CRC = 13,
    ERR_PADDING = 14,
    ERR_BITS = 15,
    ERR_OVERFLOW = 16,
    ERR_PREFIX = 17,    // COPY_UP at y==0 or width*3 greater than the 49152 B history budget
    ERR_RUN = 18,       // RUN length overruns the full groups remaining in its row
    ERR_QOI_CODE = 19,  // invalid QOI pixel opcode or INDEX on an empty slot
    ERR_IO = 20         // streaming sink rejected output
};

inline const char* status_name(int s) {
    switch (s) {
        case OK: return "OK";
        case ERR_ARG: return "ERR_ARG";
        case ERR_RAW_SIZE: return "ERR_RAW_SIZE";
        case ERR_CAPACITY: return "ERR_CAPACITY";
        case ERR_MAGIC: return "ERR_MAGIC";
        case ERR_HEADER_CRC: return "ERR_HEADER_CRC";
        case ERR_VERSION: return "ERR_VERSION";
        case ERR_HEADER_BYTES: return "ERR_HEADER_BYTES";
        case ERR_LAYOUT: return "ERR_LAYOUT";
        case ERR_FLAGS: return "ERR_FLAGS";
        case ERR_DIMENSIONS: return "ERR_DIMENSIONS";
        case ERR_TRUNCATED: return "ERR_TRUNCATED";
        case ERR_TRAILING: return "ERR_TRAILING";
        case ERR_PAYLOAD_CRC: return "ERR_PAYLOAD_CRC";
        case ERR_PADDING: return "ERR_PADDING";
        case ERR_BITS: return "ERR_BITS";
        case ERR_OVERFLOW: return "ERR_OVERFLOW";
        case ERR_PREFIX: return "ERR_PREFIX";
        case ERR_RUN: return "ERR_RUN";
        case ERR_QOI_CODE: return "ERR_QOI_CODE";
        case ERR_IO: return "ERR_IO";
        default: return "ERR_UNKNOWN";
    }
}

// Standard CRC-32/ISO-HDLC (zlib.crc32 value): reflected poly 0xEDB88320,
// init 0xFFFFFFFF, final xor 0xFFFFFFFF.
inline const uint32_t* crc32_table() {
    static uint32_t table[256];
    static bool ready = false;
    if (!ready) {
        for (uint32_t i = 0; i < 256u; ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            table[i] = c;
        }
        ready = true;
    }
    return table;
}

inline uint32_t crc32_update(uint32_t state, const uint8_t* data, size_t n) {
    const uint32_t* table = crc32_table();
    for (size_t i = 0; i < n; ++i) state = table[(state ^ data[i]) & 0xFFu] ^ (state >> 8);
    return state;
}

inline uint32_t crc32_ieee(const uint8_t* data, size_t n) {
    return crc32_update(0xFFFFFFFFu, data, n) ^ 0xFFFFFFFFu;
}

inline void put32le(uint8_t* p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu);
    p[3] = (uint8_t)((v >> 24) & 0xFFu);
}
inline uint32_t get32le(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
inline void put64le(uint8_t* p, uint64_t v) {
    for (int i = 0; i < 8; ++i) p[i] = (uint8_t)((v >> (8 * i)) & 0xFFu);
}
inline uint64_t get64le(const uint8_t* p) {
    uint64_t v = 0;
    for (int i = 0; i < 8; ++i) v |= (uint64_t)p[i] << (8 * i);
    return v;
}

inline bool raw_bytes_for(uint32_t width, uint32_t height, uint64_t* out) {
    if (width == 0u || height == 0u || width > kMaxDimension || height > kMaxDimension) return false;
    *out = (uint64_t)width * (uint64_t)height * 3u;
    return true;
}

// 20-byte header.  The 12-byte tail is written at finish() and is described in FORMAT.md.
inline void put_header(uint8_t* out, uint32_t width, uint32_t height) {
    out[0] = kMagic[0]; out[1] = kMagic[1]; out[2] = kMagic[2]; out[3] = kMagic[3];
    out[4] = kVersion;
    out[5] = (uint8_t)LAYOUT_RGB24;
    out[6] = FLAG_GROUP8;
    out[7] = (uint8_t)kHeaderBytes;
    put32le(out + 8, width);
    put32le(out + 12, height);
    put32le(out + 16, crc32_ieee(out, 16));
}

struct Stats {
    uint64_t payload_bits;
    uint64_t payload_bytes;
    uint64_t total_bytes;
    uint64_t groups;
    uint64_t gw8_groups;
    uint64_t run_groups;
    uint64_t mask_groups;
    uint64_t copy_up_groups;
    uint64_t flat_groups;
    uint64_t run_codes;
    uint64_t changed_pixels;
    uint64_t raw_tail_pixels;
    uint64_t qoi_index;
    uint64_t qoi_diff;
    uint64_t qoi_luma;
    uint64_t qoi_rgb;
    uint64_t gw8_bits;
    uint64_t run_bits;
    uint64_t mask_bits;
    uint64_t copy_up_bits;
    uint64_t tail_bits;
    void reset() { std::memset(this, 0, sizeof(*this)); }
};

inline bool stats_modes_equal(const Stats& a, const Stats& b) {
    return a.groups == b.groups && a.gw8_groups == b.gw8_groups && a.run_groups == b.run_groups &&
           a.mask_groups == b.mask_groups && a.copy_up_groups == b.copy_up_groups &&
           a.flat_groups == b.flat_groups && a.run_codes == b.run_codes &&
           a.changed_pixels == b.changed_pixels && a.raw_tail_pixels == b.raw_tail_pixels &&
           a.qoi_index == b.qoi_index && a.qoi_diff == b.qoi_diff && a.qoi_luma == b.qoi_luma &&
           a.qoi_rgb == b.qoi_rgb;
}

// ZigZag(int8 residual) in 0..255.
inline uint8_t zigzag8(int8_t d) {
    int v = (int)d;
    int u = (v >= 0) ? (v * 2) : ((-v) * 2 - 1);
    return (uint8_t)(u & 255);
}
inline int8_t unzigzag8(uint8_t u) {
    int v = (u & 1u) ? -((int)(u >> 1) + 1) : (int)(u >> 1);
    return (int8_t)v;
}
// Width of the bitwise OR of the eight ZigZag codes.
inline int zigzag_width(uint32_t m) {
    if (m == 0u) return 0;
    if (m < 4u) return 2;
    if (m < 8u) return 3;
    if (m < 16u) return 4;
    if (m < 32u) return 5;
    if (m < 64u) return 6;
    if (m < 128u) return 7;
    return 8;
}
// 3-bit width code: 0 -> width 0; 1..7 -> widths 2..8.
inline uint32_t width_code(int w) { return w == 0 ? 0u : (uint32_t)(w - 1); }
inline int width_from_code(uint32_t c) { return c == 0u ? 0 : (int)c + 1; }

inline int qoi_slot(uint32_t v) {
    int r = (int)((v >> 16) & 255u), g = (int)((v >> 8) & 255u), b = (int)(v & 255u);
    return (3 * r + 5 * g + 7 * b + 11 * 255) & 63;
}

struct Sink {
    void* ctx;
    bool (*write)(void* ctx, const uint8_t* data, size_t len);
};

// Streaming, fixed-memory encoder.  begin() emits the 20 B header, push_row()
// consumes one RGB24 row at a time, finish() flushes the last bits and writes
// the 12 B tail.  Memory owned by Encoder is bounded by sizeof(Encoder); the
// COPY_UP history is exactly 49152 B and is only used when width*3 <= 49152.
class Encoder {
public:
    Encoder() : started_(false), finished_(false), err_(OK) { std::memset(obuf_, 0, sizeof(obuf_)); }

    Status begin(const Sink& sink, uint32_t width, uint32_t height) {
        if (sink.write == nullptr || width == 0u || height == 0u ||
            width > kMaxDimension || height > kMaxDimension) {
            err_ = ERR_ARG;
            return err_;
        }
        sink_ = sink;
        width_ = width;
        height_ = height;
        row_bytes_ = width * 3u;
        started_ = true;
        finished_ = false;
        err_ = OK;
        olen_ = 0;
        acc_ = 0;
        nbits_ = 0;
        payload_bits_ = 0;
        payload_bytes_ = 0;
        total_bytes_ = 0;
        crc_state_ = 0xFFFFFFFFu;
        for (int i = 0; i < 64; ++i) color_[i] = -1;
        prev_ = 0;
        left_r_ = left_g_ = left_b_ = 0;
        y_ = 0;
        run_pending_ = 0;
        stats_.reset();
        uint8_t hdr[kHeaderBytes];
        put_header(hdr, width_, height_);
        return stage_raw(hdr, kHeaderBytes);
    }

    // row_bytes must be width*3.  The caller may reuse/free row after return:
    // the only bytes retained for COPY_UP are copied into history_ at row end.
    Status push_row(const uint8_t* row, size_t row_bytes) {
        if (err_ != OK) return err_;
        if (!started_ || finished_ || y_ >= height_) return fail(ERR_ARG);
        if (row == nullptr) return fail(ERR_ARG);
        if (row_bytes != (size_t)row_bytes_) return fail(ERR_RAW_SIZE);
        left_r_ = left_g_ = left_b_ = 0;
        uint32_t x = 0;
        for (; x + 8u <= width_; x += 8u) {
            uint8_t zr[8], zg[8], zb[8];
            uint8_t qlen[8];
            uint8_t qbytes[8][4];
            uint32_t a = 0, b = 0, c = 0;
            uint32_t pxbits = 0;
            uint32_t mask = 0;
            uint32_t qidx = 0, qdiff = 0, qluma = 0, qrgb = 0;
            int changes = 0;
            for (int k = 0; k < 8; ++k) {
                const uint8_t* p = row + (size_t)(x + (uint32_t)k) * 3u;
                uint8_t r = p[0], g = p[1], bl = p[2];
                uint32_t v = ((uint32_t)r << 16) | ((uint32_t)g << 8) | bl;
                uint8_t vr = (uint8_t)(r - g);
                uint8_t vg = g;
                uint8_t vb = (uint8_t)(bl - g);
                zr[k] = zigzag8((int8_t)(uint8_t)(vr - left_r_));
                zg[k] = zigzag8((int8_t)(uint8_t)(vg - left_g_));
                zb[k] = zigzag8((int8_t)(uint8_t)(vb - left_b_));
                a |= zr[k]; b |= zg[k]; c |= zb[k];
                left_r_ = vr; left_g_ = vg; left_b_ = vb;
                if (v == prev_) continue;
                mask |= (1u << k);
                ++changes;
                int slot = qoi_slot(v);
                int pr = (int)((prev_ >> 16) & 255u);
                int pg = (int)((prev_ >> 8) & 255u);
                int pb = (int)(prev_ & 255u);
                int8_t dr = (int8_t)(uint8_t)((int)r - pr);
                int8_t dg = (int8_t)(uint8_t)((int)g - pg);
                int8_t db = (int8_t)(uint8_t)((int)bl - pb);
                if (color_[slot] == (int32_t)v) {
                    qlen[k] = 1;
                    qbytes[k][0] = (uint8_t)slot;  // QOI_OP_INDEX
                    ++qidx;
                } else {
                    int drdg = (int)(int8_t)(uint8_t)((int)dr - (int)dg);
                    int dbdg = (int)(int8_t)(uint8_t)((int)db - (int)dg);
                    if (dr >= -2 && dr <= 1 && dg >= -2 && dg <= 1 && db >= -2 && db <= 1) {
                        qlen[k] = 1;
                        qbytes[k][0] = (uint8_t)(0x40u | ((uint32_t)(dr + 2) << 4) |
                                                 ((uint32_t)(dg + 2) << 2) | (uint32_t)(db + 2));
                        ++qdiff;
                    } else if (dg >= -32 && dg < 32 && drdg >= -8 && drdg < 8 &&
                               dbdg >= -8 && dbdg < 8) {
                        qlen[k] = 2;
                        qbytes[k][0] = (uint8_t)(0x80u | (uint32_t)(dg + 32));
                        qbytes[k][1] = (uint8_t)(((uint32_t)(drdg + 8) << 4) | (uint32_t)(dbdg + 8));
                        ++qluma;
                    } else {
                        qlen[k] = 4;
                        qbytes[k][0] = 0xFEu;  // QOI_OP_RGB
                        qbytes[k][1] = r;
                        qbytes[k][2] = g;
                        qbytes[k][3] = bl;
                        ++qrgb;
                    }
                }
                pxbits += (uint32_t)qlen[k] * 8u;
                color_[slot] = (int32_t)v;
                prev_ = v;
                ++stats_.changed_pixels;
            }
            bool equal_up = (y_ > 0u && row_bytes_ <= kCopyUpBudget &&
                             std::memcmp(row + (size_t)x * 3u, history_ + (size_t)x * 3u, 24u) == 0);
            if (changes == 0) {
                // All eight pixels equal prev: estimator forces continuous RUN logic.
                if (run_pending_ == kRunMaxGroups) {
                    Status st = flush_run();
                    if (st != OK) return st;
                }
                ++run_pending_;
                ++stats_.groups;
                ++stats_.flat_groups;
                ++stats_.run_groups;
                continue;
            }
            Status st = flush_run();
            if (st != OK) return st;
            ++stats_.groups;
            int wr = zigzag_width(a), wg = zigzag_width(b), wb = zigzag_width(c);
            uint32_t cost_gw = 10u + 8u * (uint32_t)(wr + wg + wb);
            uint32_t cost_mask = 11u + pxbits;
            if (equal_up) {
                put_bits(0x7u, 3);  // 111: COPY_UP
                stats_.copy_up_bits += 3u;
                ++stats_.copy_up_groups;
            } else if (cost_gw <= cost_mask) {
                // Tie preference: GW8 before MASK.
                put_bits(0u, 1);  // 0: GW8
                put_bits(width_code(wr), 3);
                put_bits(width_code(wg), 3);
                put_bits(width_code(wb), 3);
                for (int k = 0; k < 8; ++k) {
                    if (wr) put_bits((uint32_t)zr[k], wr);
                    if (wg) put_bits((uint32_t)zg[k], wg);
                    if (wb) put_bits((uint32_t)zb[k], wb);
                }
                stats_.gw8_bits += cost_gw;
                ++stats_.gw8_groups;
            } else {
                put_bits(0x3u, 3);  // bits 1,1,0: MASK+QOI
                put_bits(mask, 8);
                for (int k = 0; k < 8; ++k) {
                    if ((mask >> k) & 1u) {
                        for (int j = 0; j < (int)qlen[k]; ++j) put_bits((uint32_t)qbytes[k][j], 8);
                    }
                }
                stats_.mask_bits += cost_mask;
                ++stats_.mask_groups;
                stats_.qoi_index += qidx;
                stats_.qoi_diff += qdiff;
                stats_.qoi_luma += qluma;
                stats_.qoi_rgb += qrgb;
            }
            if (err_ != OK) return err_;
        }
        // Row end breaks a RUN, and a short raw tail follows only after flushing it.
        {
            Status st = flush_run();
            if (st != OK) return st;
        }
        for (; x < width_; ++x) {
            const uint8_t* p = row + (size_t)x * 3u;
            uint8_t r = p[0], g = p[1], bl = p[2];
            put_bits((uint32_t)r, 8);
            put_bits((uint32_t)g, 8);
            put_bits((uint32_t)bl, 8);
            uint32_t v = ((uint32_t)r << 16) | ((uint32_t)g << 8) | bl;
            if (v != prev_) {
                color_[qoi_slot(v)] = (int32_t)v;
                prev_ = v;
                ++stats_.changed_pixels;
            }
            ++stats_.raw_tail_pixels;
            stats_.tail_bits += 24u;
            if (err_ != OK) return err_;
        }
        if (row_bytes_ <= kCopyUpBudget) {
            std::memcpy(history_, row, row_bytes_);
        }
        ++y_;
        return err_;
    }

    Status finish() {
        if (err_ != OK) return err_;
        if (!started_ || finished_ || y_ != height_) return fail(ERR_ARG);
        Status st = flush_run();
        if (st != OK) return st;
        if (nbits_ > 0) {
            // Final partial byte: high bits are zero padding; payload_bits_ excludes them.
            put_payload_byte((uint8_t)(acc_ & 0xFFu));
            acc_ = 0;
            nbits_ = 0;
            if (err_ != OK) return err_;
        }
        uint8_t tail[kTailBytes];
        put64le(tail, payload_bits_);
        put32le(tail + 8, crc_state_ ^ 0xFFFFFFFFu);
        st = stage_raw(tail, kTailBytes);
        if (st != OK) return st;
        if (olen_ > 0 && !flush_obuf()) return err_;
        stats_.payload_bits = payload_bits_;
        stats_.payload_bytes = payload_bytes_;
        stats_.total_bytes = total_bytes_;
        finished_ = true;
        return err_;
    }

    bool started() const { return started_; }
    bool finished() const { return finished_; }
    uint64_t payload_bits() const { return payload_bits_; }
    uint64_t payload_bytes() const { return payload_bytes_; }
    uint64_t total_bytes() const { return total_bytes_; }
    uint32_t payload_crc32() const { return crc_state_ ^ 0xFFFFFFFFu; }
    const Stats& stats() const { return stats_; }

private:
    Status fail(Status s) { err_ = s; return s; }
    bool flush_obuf() {
        if (olen_ == 0) return true;
        if (!sink_.write(sink_.ctx, obuf_, olen_)) {
            err_ = ERR_IO;
            return false;
        }
        olen_ = 0;
        return true;
    }
    Status stage_raw(const uint8_t* p, size_t n) {
        while (n > 0) {
            if (olen_ == sizeof(obuf_) && !flush_obuf()) return err_;
            size_t take = sizeof(obuf_) - olen_;
            if (take > n) take = n;
            std::memcpy(obuf_ + olen_, p, take);
            olen_ += take;
            p += take;
            n -= take;
            total_bytes_ += (uint64_t)take;
        }
        return err_;
    }
    void put_payload_byte(uint8_t b) {
        if (err_ != OK) return;
        if (olen_ == sizeof(obuf_) && !flush_obuf()) return;
        obuf_[olen_++] = b;
        ++total_bytes_;
        ++payload_bytes_;
        crc_state_ = crc32_table()[(crc_state_ ^ b) & 0xFFu] ^ (crc_state_ >> 8);
    }
    // LSB-first smaller-width field: bit i of v is transmitted at offset i.
    void put_bits(uint32_t v, int n) {
        if (n <= 0 || err_ != OK) return;
        uint64_t mask = (n >= 32) ? 0xFFFFFFFFull : ((1ull << n) - 1ull);
        acc_ |= ((uint64_t)v & mask) << nbits_;
        nbits_ += n;
        payload_bits_ += (uint64_t)n;
        while (nbits_ >= 8) {
            put_payload_byte((uint8_t)(acc_ & 0xFFu));
            acc_ >>= 8;
            nbits_ -= 8;
            if (err_ != OK) return;
        }
    }
    Status flush_run() {
        if (err_ != OK) return err_;
        if (run_pending_ == 0) return OK;
        // Transmission order: bit 1 then bit 0 ("10"), then 8-bit (groups-1).
        put_bits(0x1u, 2);
        put_bits((uint32_t)(run_pending_ - 1u), 8);
        stats_.run_bits += 10u;
        ++stats_.run_codes;
        run_pending_ = 0;
        return err_;
    }

    Sink sink_;
    uint8_t obuf_[4096];
    size_t olen_ = 0;
    uint64_t acc_ = 0;
    int nbits_ = 0;
    uint32_t width_ = 0, height_ = 0, row_bytes_ = 0;
    uint64_t payload_bits_ = 0, payload_bytes_ = 0, total_bytes_ = 0;
    uint32_t crc_state_ = 0xFFFFFFFFu;
    bool started_ = false, finished_ = false;
    Status err_ = OK;
    int32_t color_[64];
    uint32_t prev_ = 0;
    uint8_t left_r_ = 0, left_g_ = 0, left_b_ = 0;
    uint8_t history_[kCopyUpBudget];
    uint32_t y_ = 0;
    uint32_t run_pending_ = 0;
    Stats stats_;
};

// Bit-reader with a bit limit (payload_bits or a file-bound limit for error classification).
struct BitReader {
    const uint8_t* data;
    uint64_t nbytes;
    uint64_t total_bits;
    uint64_t pos;

    bool read(int n, uint32_t* out) {
        if (n < 0 || n > 32) return false;
        if (n == 0) { *out = 0; return true; }
        if (pos > total_bits || (uint64_t)n > total_bits - pos) return false;
        uint64_t byte = pos >> 3;
        int shift = (int)(pos & 7u);
        uint64_t w = 0;
        for (int i = 0; i < 5; ++i) {
            if (byte + (uint64_t)i >= nbytes) break;
            w |= (uint64_t)data[byte + (uint64_t)i] << (8 * i);
        }
        uint64_t mask = (n == 32) ? 0xFFFFFFFFull : ((1ull << n) - 1ull);
        *out = (uint32_t)((w >> shift) & mask);
        pos += (uint64_t)n;
        return true;
    }
};

// Decode QOI pixel code (QOI bytes serialized LSB-first; first byte read whole,
// then its top two bits dispatch INDEX/DIFF/LUMA/RGB).  Updates prev and color.
inline Status decode_qoi_pixel(BitReader& br, int32_t color[64], uint32_t& prev,
                               uint8_t& r, uint8_t& g, uint8_t& b, Stats& stats) {
    uint32_t raw0;
    if (!br.read(8, &raw0)) return ERR_BITS;
    uint8_t byte = (uint8_t)raw0;
    uint32_t pr = (prev >> 16) & 255u;
    uint32_t pg = (prev >> 8) & 255u;
    uint32_t pb = prev & 255u;
    unsigned tag = byte >> 6;
    if (tag == 0u) {
        int slot = byte & 63;
        if (color[slot] < 0) return ERR_QOI_CODE;
        uint32_t v = (uint32_t)color[slot];
        r = (uint8_t)((v >> 16) & 255u);
        g = (uint8_t)((v >> 8) & 255u);
        b = (uint8_t)(v & 255u);
        ++stats.qoi_index;
    } else if (tag == 1u) {
        int dr = (int)((byte >> 4) & 3u) - 2;
        int dg = (int)((byte >> 2) & 3u) - 2;
        int db = (int)(byte & 3u) - 2;
        r = (uint8_t)((int)pr + dr);
        g = (uint8_t)((int)pg + dg);
        b = (uint8_t)((int)pb + db);
        ++stats.qoi_diff;
    } else if (tag == 2u) {
        uint32_t raw1;
        if (!br.read(8, &raw1)) return ERR_BITS;
        uint8_t byte1 = (uint8_t)raw1;
        int dg = (int)(byte & 63u) - 32;
        int dr = dg + (int)((byte1 >> 4) & 15u) - 8;
        int db = dg + (int)(byte1 & 15u) - 8;
        r = (uint8_t)((int)pr + dr);
        g = (uint8_t)((int)pg + dg);
        b = (uint8_t)((int)pb + db);
        ++stats.qoi_luma;
    } else {
        if (byte != 0xFEu) return ERR_QOI_CODE;
        uint32_t rr, gg, bb;
        if (!br.read(8, &rr) || !br.read(8, &gg) || !br.read(8, &bb)) return ERR_BITS;
        r = (uint8_t)rr;
        g = (uint8_t)gg;
        b = (uint8_t)bb;
        ++stats.qoi_rgb;
    }
    uint32_t v = ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
    color[qoi_slot(v)] = (int32_t)v;
    prev = v;
    ++stats.changed_pixels;
    return OK;
}

inline void note_plain_pixel(uint32_t v, int32_t color[64], uint32_t& prev, Stats& stats) {
    if (v != prev) {
        color[qoi_slot(v)] = (int32_t)v;
        prev = v;
        ++stats.changed_pixels;
    }
}

// Decode the self-delimiting group syntax.  bit_limit is an explicit bit bound;
// caller compares br.pos / consumed with the declared payload_bits.
inline Status decode_payload(const uint8_t* data, uint64_t bit_limit, uint32_t width,
                             uint32_t height, uint8_t* raw, Stats& stats,
                             uint64_t* consumed_out) {
    uint32_t row_bytes = width * 3u;
    bool hist_enabled = (row_bytes <= kCopyUpBudget);
    BitReader br{data, (bit_limit + 7u) / 8u, bit_limit, 0};
    int32_t color[64];
    for (int i = 0; i < 64; ++i) color[i] = -1;
    uint32_t prev = 0;
    uint8_t history[kCopyUpBudget];
    stats.reset();
    for (uint32_t y = 0; y < height; ++y) {
        uint8_t left_r = 0, left_g = 0, left_b = 0;
        size_t row_off = (size_t)y * (size_t)row_bytes;
        uint32_t x = 0;
        while (x + 8u <= width) {
            uint32_t b0;
            if (!br.read(1, &b0)) return ERR_BITS;
            if (b0 == 0u) {
                uint32_t cr, cg, cb;
                if (!br.read(3, &cr) || !br.read(3, &cg) || !br.read(3, &cb)) return ERR_BITS;
                int wr = width_from_code(cr), wg = width_from_code(cg), wb = width_from_code(cb);
                uint8_t zr[8], zg[8], zb[8];
                for (int k = 0; k < 8; ++k) {
                    uint32_t v0 = 0, v1 = 0, v2 = 0;
                    if (wr && !br.read(wr, &v0)) return ERR_BITS;
                    if (wg && !br.read(wg, &v1)) return ERR_BITS;
                    if (wb && !br.read(wb, &v2)) return ERR_BITS;
                    zr[k] = (uint8_t)v0; zg[k] = (uint8_t)v1; zb[k] = (uint8_t)v2;
                }
                for (int k = 0; k < 8; ++k) {
                    uint8_t tr = (uint8_t)(left_r + (int)unzigzag8(zr[k]));
                    uint8_t tg = (uint8_t)(left_g + (int)unzigzag8(zg[k]));
                    uint8_t tb = (uint8_t)(left_b + (int)unzigzag8(zb[k]));
                    uint8_t r = (uint8_t)((int)tr + (int)tg);
                    uint8_t g = tg;
                    uint8_t b = (uint8_t)((int)tb + (int)tg);
                    left_r = tr; left_g = tg; left_b = tb;
                    uint8_t* o = raw + row_off + (size_t)(x + (uint32_t)k) * 3u;
                    o[0] = r; o[1] = g; o[2] = b;
                    uint32_t v = ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
                    note_plain_pixel(v, color, prev, stats);
                }
                ++stats.groups;
                ++stats.gw8_groups;
                x += 8u;
            } else {
                uint32_t b1;
                if (!br.read(1, &b1)) return ERR_BITS;
                if (b1 == 0u) {
                    uint32_t cm1;
                    if (!br.read(8, &cm1)) return ERR_BITS;
                    uint32_t n = cm1 + 1u;
                    uint32_t full_remaining = width / 8u - x / 8u;
                    if (n > full_remaining) return ERR_RUN;
                    uint8_t pr = (uint8_t)((prev >> 16) & 255u);
                    uint8_t pg = (uint8_t)((prev >> 8) & 255u);
                    uint8_t pb = (uint8_t)(prev & 255u);
                    for (uint32_t i = 0; i < n; ++i) {
                        for (uint32_t k = 0; k < 8u; ++k) {
                            uint8_t* o = raw + row_off + (size_t)(x + k) * 3u;
                            o[0] = pr; o[1] = pg; o[2] = pb;
                        }
                        x += 8u;
                    }
                    stats.groups += n;
                    stats.flat_groups += n;
                    stats.run_groups += n;
                    ++stats.run_codes;
                } else {
                    uint32_t b2;
                    if (!br.read(1, &b2)) return ERR_BITS;
                    if (b2 == 0u) {
                        uint32_t mask;
                        if (!br.read(8, &mask)) return ERR_BITS;
                        for (int k = 0; k < 8; ++k) {
                            uint8_t r = (uint8_t)((prev >> 16) & 255u);
                            uint8_t g = (uint8_t)((prev >> 8) & 255u);
                            uint8_t b = (uint8_t)(prev & 255u);
                            if ((mask >> k) & 1u) {
                                Status st = decode_qoi_pixel(br, color, prev, r, g, b, stats);
                                if (st != OK) return st;
                            }
                            uint8_t* o = raw + row_off + (size_t)(x + (uint32_t)k) * 3u;
                            o[0] = r; o[1] = g; o[2] = b;
                        }
                        ++stats.groups;
                        ++stats.mask_groups;
                        x += 8u;
                    } else {
                        if (y == 0u || !hist_enabled) return ERR_PREFIX;
                        uint8_t* o = raw + row_off + (size_t)x * 3u;
                        std::memcpy(o, history + (size_t)x * 3u, 24u);
                        for (int k = 0; k < 8; ++k) {
                            const uint8_t* p = o + (size_t)k * 3u;
                            uint32_t v = ((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | p[2];
                            note_plain_pixel(v, color, prev, stats);
                        }
                        ++stats.groups;
                        ++stats.copy_up_groups;
                        x += 8u;
                    }
                }
            }
            if (b0 != 0u) {
                const uint8_t* last = raw + row_off + (size_t)(x - 8u + 7u) * 3u;
                left_r = (uint8_t)(last[0] - last[1]);
                left_g = last[1];
                left_b = (uint8_t)(last[2] - last[1]);
            } else {
                const uint8_t* last = raw + row_off + (size_t)(x - 1u) * 3u;
                left_r = (uint8_t)(last[0] - last[1]);
                left_g = last[1];
                left_b = (uint8_t)(last[2] - last[1]);
            }
        }
        for (; x < width; ++x) {
            uint32_t rr, gg, bb;
            if (!br.read(8, &rr) || !br.read(8, &gg) || !br.read(8, &bb)) return ERR_BITS;
            uint8_t* o = raw + row_off + (size_t)x * 3u;
            o[0] = (uint8_t)rr; o[1] = (uint8_t)gg; o[2] = (uint8_t)bb;
            uint32_t v = ((uint32_t)o[0] << 16) | ((uint32_t)o[1] << 8) | o[2];
            note_plain_pixel(v, color, prev, stats);
            ++stats.raw_tail_pixels;
        }
        if (hist_enabled) std::memcpy(history, raw + row_off, row_bytes);
    }
    *consumed_out = br.pos;
    return OK;
}

// Validate and decode a complete QNRG v1 stream.  raw_len_out always receives the
// required raw RGB24 byte count once the header is valid.  On ERR_CAPACITY the
// caller can call again with a buffer of that size (raw==nullptr is accepted).
inline Status decode(const uint8_t* stream, size_t stream_len, uint8_t* raw, size_t raw_cap,
                     size_t* raw_len_out, Stats* stats_out = nullptr) {
    if (raw_len_out) *raw_len_out = 0;
    if (stream == nullptr) return ERR_ARG;
    if (stream_len < 4u) return ERR_TRUNCATED;
    if (std::memcmp(stream, kMagic, 4u) != 0) return ERR_MAGIC;
    if (stream_len < kHeaderBytes) return ERR_TRUNCATED;
    if (crc32_ieee(stream, 16u) != get32le(stream + 16)) return ERR_HEADER_CRC;
    if (stream[4] != kVersion) return ERR_VERSION;
    if (stream[7] != (uint8_t)kHeaderBytes) return ERR_HEADER_BYTES;
    if (stream[5] != (uint8_t)LAYOUT_RGB24) return ERR_LAYOUT;
    if (stream[6] != FLAG_GROUP8) return ERR_FLAGS;
    uint32_t width = get32le(stream + 8);
    uint32_t height = get32le(stream + 12);
    if (width == 0u || height == 0u || width > kMaxDimension || height > kMaxDimension)
        return ERR_DIMENSIONS;
    if (stream_len < kHeaderBytes + kTailBytes) return ERR_TRUNCATED;
    uint64_t raw64 = (uint64_t)width * (uint64_t)height * 3u;
    if (raw64 > (uint64_t)(size_t)-1) return ERR_OVERFLOW;
    size_t raw_bytes = (size_t)raw64;
    if (raw_len_out) *raw_len_out = raw_bytes;

    // Fast path: tail at end describes payload exactly.  Verify CRC before decoding.
    uint64_t cand_bits = get64le(stream + stream_len - kTailBytes);
    uint32_t cand_crc = get32le(stream + stream_len - 4u);
    if (cand_bits > (uint64_t)-1 - 7u) return ERR_OVERFLOW;
    uint64_t cand_bytes = (cand_bits + 7u) / 8u;
    if (cand_bytes > (uint64_t)(size_t)-1 - 32u) return ERR_OVERFLOW;
    if (kHeaderBytes + cand_bytes + kTailBytes == (uint64_t)stream_len) {
        const uint8_t* payload = stream + kHeaderBytes;
        if (crc32_ieee(payload, (size_t)cand_bytes) != cand_crc) return ERR_PAYLOAD_CRC;
        if ((cand_bits & 7u) != 0u) {
            uint8_t last = payload[cand_bytes - 1u];
            if ((uint8_t)(last >> (cand_bits & 7u)) != 0u) return ERR_PADDING;
        }
        if (raw == nullptr || raw_cap < raw_bytes) return ERR_CAPACITY;
        Stats tmp;
        uint64_t consumed = 0;
        Status st = decode_payload(payload, cand_bits, width, height, raw, tmp, &consumed);
        if (st != OK) return st;
        if (consumed != cand_bits) return ERR_BITS;
        tmp.payload_bits = cand_bits;
        tmp.payload_bytes = cand_bytes;
        tmp.total_bytes = stream_len;
        if (stats_out) *stats_out = tmp;
        return OK;
    }

    // Fallback: grammar-delimited decode finds the real payload end so trailing
    // bytes after a valid tail can be reported as ERR_TRAILING, and truncation as
    // ERR_TRUNCATED.  This path is also used for malformed/overflowing tails.
    if (cand_bits > (uint64_t)-1 - 7u) return ERR_OVERFLOW;
    if (raw == nullptr || raw_cap < raw_bytes) return ERR_CAPACITY;
    uint64_t bound_bytes = (uint64_t)stream_len - kHeaderBytes - kTailBytes;
    Stats tmp;
    uint64_t consumed = 0;
    Status st = decode_payload(stream + kHeaderBytes, bound_bytes * 8u, width, height, raw, tmp, &consumed);
    if (st == ERR_BITS) return ERR_TRUNCATED;
    if (st != OK) return st;
    uint64_t payload_bytes = (consumed + 7u) / 8u;
    uint64_t tail_off = (uint64_t)kHeaderBytes + payload_bytes;
    if (tail_off + kTailBytes < (uint64_t)stream_len) return ERR_TRAILING;
    if (tail_off + kTailBytes > (uint64_t)stream_len) return ERR_TRUNCATED;
    uint64_t tail_bits = get64le(stream + tail_off);
    uint32_t tail_crc = get32le(stream + tail_off + 8u);
    if (tail_bits != consumed) return ERR_BITS;
    const uint8_t* payload = stream + kHeaderBytes;
    if ((consumed & 7u) != 0u) {
        uint8_t last = payload[payload_bytes - 1u];
        if ((uint8_t)(last >> (consumed & 7u)) != 0u) return ERR_PADDING;
    }
    if (crc32_ieee(payload, (size_t)payload_bytes) != tail_crc) return ERR_PAYLOAD_CRC;
    tmp.payload_bits = consumed;
    tmp.payload_bytes = payload_bytes;
    tmp.total_bytes = stream_len;
    if (stats_out) *stats_out = tmp;
    return OK;
}

}  // namespace qnrgb8

#endif  // QN_RGB8_HPP
