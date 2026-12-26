// QOI Next round 9 alpha9: QNA9 layout 0 = RGBA32 four-mode 8-pixel group codec.
//
// EXPERIMENT ONLY.  Scalar reference, single pass, append-only, fixed memory.
// Complete bit-exact stream definition: research/qoi-next/alpha9/FORMAT.md.
// The stream is a QNA9 container: 20 B header + LSB-first payload + 12 B tail
// (payload_bits u64 LE, payload_crc32).  Fixed overhead 32 B, included in bpp.
//
// Payload grammar (8-pixel groups, 32 B each; short row tail raw 32 bit/pixel):
//   0                      GW8_4: left-domain transform (R-G, G, B-G, A) of the
//                          previous pixel in the row (left state reset to 4x0
//                          per row), 4x3-bit width codes then 8*(4 widths) bits.
//   10                     RUN: 8..2048 pixels equal to the current QOI prev pixel;
//                          8-bit (groups-1), groups 1..256, forced whenever all
//                          eight pixels equal prev, never crosses a row.
//   110                    MASK + QOI RGBA pixel words: 8-bit change mask; each
//                          changed pixel carries a QOI RGBA codeword (INDEX 1B,
//                          DIFF 1B, LUMA 2B, RGB 4B, RGBA 5B), unchanged pixels
//                          copy prev.  QOI state: prev starts (0,0,0,255);
//                          64 zero-initialized RGBA slots, hash=(3R+5G+7B+11A)&63;
//                          INDEX is valid whenever the slot value equals the pixel
//                          (including an initial zero slot for (0,0,0,0)).
//   111                    COPY_UP: full 32 B group identical to the group above;
//                          only y>0 and width*4 <= 49152; 3 bits.
// Short tail: raw R,G,B,A bytes, 8 bits each, no prefix, no mask, updates QOI
// prev/color (if pixel != prev) but is not part of any group.
#ifndef QN_RGBA9_HPP
#define QN_RGBA9_HPP

#include "qn_qna9_common.hpp"

namespace qna9 {

inline bool raw_bytes_for_rgba9(uint32_t width, uint32_t height, uint64_t* out) {
    if (width == 0u || height == 0u || width > kMaxDimension || height > kMaxDimension) return false;
    *out = (uint64_t)width * (uint64_t)height * 4u;
    return true;
}

// Upper bound on the QNA9 RGBA32 stream: 32 B fixed + <= 2x raw (see FORMAT.md).
inline uint64_t encode_bound_rgba9(uint32_t width, uint32_t height) {
    const uint64_t raw = (uint64_t)width * (uint64_t)height * 4u;
    return kOverheadBytes + raw * 2u + 64u;
}

struct RgbaStats {
    uint64_t payload_bits, payload_bytes, total_bytes;
    uint64_t groups, gw8_groups, run_groups, mask_groups, copy_up_groups, flat_groups, run_codes;
    uint64_t changed_pixels, raw_tail_pixels;
    uint64_t qoi_index, qoi_diff, qoi_luma, qoi_rgb, qoi_rgba;
    uint64_t gw8_bits, run_bits, mask_bits, copy_up_bits, tail_bits;
    void reset() { std::memset(this, 0, sizeof(*this)); }
};

inline bool stats_modes_equal(const RgbaStats& a, const RgbaStats& b) {
    return a.groups == b.groups && a.gw8_groups == b.gw8_groups && a.run_groups == b.run_groups &&
           a.mask_groups == b.mask_groups && a.copy_up_groups == b.copy_up_groups &&
           a.flat_groups == b.flat_groups && a.run_codes == b.run_codes &&
           a.changed_pixels == b.changed_pixels && a.raw_tail_pixels == b.raw_tail_pixels &&
           a.qoi_index == b.qoi_index && a.qoi_diff == b.qoi_diff && a.qoi_luma == b.qoi_luma &&
           a.qoi_rgb == b.qoi_rgb && a.qoi_rgba == b.qoi_rgba;
}

inline uint8_t zigzag8(int8_t d) {
    const int v = (int)d;
    return (uint8_t)((v >= 0 ? v * 2 : (-v) * 2 - 1) & 255);
}
inline int8_t unzigzag8(uint8_t u) {
    return (int8_t)((u & 1u) ? -((int)(u >> 1) + 1) : (int)(u >> 1));
}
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
inline uint32_t width_code(int w) { return w == 0 ? 0u : (uint32_t)(w - 1); }
inline int width_from_code(uint32_t c) { return c == 0u ? 0 : (int)c + 1; }

// QOI RGBA pixel packing: R<<24 | G<<16 | B<<8 | A.  prev starts 0x000000FF.
inline uint32_t pack_rgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    return ((uint32_t)r << 24) | ((uint32_t)g << 16) | ((uint32_t)b << 8) | (uint32_t)a;
}
inline int qoi_slot(uint32_t v) {
    const int r = (int)((v >> 24) & 255u), g = (int)((v >> 16) & 255u);
    const int b = (int)((v >> 8) & 255u), a = (int)(v & 255u);
    return (3 * r + 5 * g + 7 * b + 11 * a) & 63;
}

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
        row_bytes_ = width * 4u;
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
        for (int i = 0; i < 64; ++i) color_[i] = 0u;  // QOI zero-initialized RGBA slots
        prev_ = 0x000000FFu;                         // QOI prev (0,0,0,255)
        left_r_ = left_g_ = left_b_ = left_a_ = 0u;
        y_ = 0;
        run_pending_ = 0;
        stats_.reset();
        uint8_t hdr[kHeaderBytes];
        put_qna9_header(hdr, LAYOUT_RGBA32, width_, height_);
        return stage_raw(hdr, kHeaderBytes);
    }

    // row_bytes must be width*4.  The caller may reuse/free row after return.
    Status push_row(const uint8_t* row, size_t row_bytes) {
        if (err_ != OK) return err_;
        if (!started_ || finished_ || y_ >= height_) return fail(ERR_ARG);
        if (row == nullptr) return fail(ERR_ARG);
        if (row_bytes != (size_t)row_bytes_) return fail(ERR_RAW_SIZE);
        left_r_ = left_g_ = left_b_ = left_a_ = 0u;
        uint32_t x = 0;
        for (; x + 8u <= width_; x += 8u) {
            uint8_t zr[8], zg[8], zb[8], za[8];
            uint8_t qlen[8];
            uint8_t qbytes[8][5];
            uint32_t a = 0, b = 0, c = 0, d = 0;
            uint32_t pxbits = 0;
            uint32_t mask = 0;
            uint32_t qidx = 0, qdiff = 0, qluma = 0, qrgb = 0, qrgba = 0;
            int changes = 0;
            for (int k = 0; k < 8; ++k) {
                const uint8_t* p = row + (size_t)(x + (uint32_t)k) * 4u;
                const uint8_t r = p[0], g = p[1], bl = p[2], al = p[3];
                const uint32_t v = pack_rgba(r, g, bl, al);
                const uint8_t vr = (uint8_t)(r - g);
                const uint8_t vg = g;
                const uint8_t vb = (uint8_t)(bl - g);
                const uint8_t va = al;
                zr[k] = zigzag8((int8_t)(uint8_t)(vr - left_r_));
                zg[k] = zigzag8((int8_t)(uint8_t)(vg - left_g_));
                zb[k] = zigzag8((int8_t)(uint8_t)(vb - left_b_));
                za[k] = zigzag8((int8_t)(uint8_t)(va - left_a_));
                a |= zr[k]; b |= zg[k]; c |= zb[k]; d |= za[k];
                left_r_ = vr; left_g_ = vg; left_b_ = vb; left_a_ = va;
                if (v == prev_) continue;
                mask |= (1u << k);
                ++changes;
                const int slot = qoi_slot(v);
                const uint32_t pv = prev_;
                const int pr = (int)((pv >> 24) & 255u);
                const int pg = (int)((pv >> 16) & 255u);
                const int pb = (int)((pv >> 8) & 255u);
                const int pa = (int)(pv & 255u);
                if (color_[slot] == v) {
                    qlen[k] = 1;
                    qbytes[k][0] = (uint8_t)slot;  // QOI_OP_INDEX
                    ++qidx;
                } else {
                    color_[slot] = v;
                    if ((int)al == pa) {
                        const int8_t dr = (int8_t)(uint8_t)((int)r - pr);
                        const int8_t dg = (int8_t)(uint8_t)((int)g - pg);
                        const int8_t db = (int8_t)(uint8_t)((int)bl - pb);
                        const int drdg = (int)(int8_t)(uint8_t)((int)dr - (int)dg);
                        const int dbdg = (int)(int8_t)(uint8_t)((int)db - (int)dg);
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
                            qbytes[k][0] = 0xFEu;  // QOI_OP_RGB, alpha unchanged
                            qbytes[k][1] = r; qbytes[k][2] = g; qbytes[k][3] = bl;
                            ++qrgb;
                        }
                    } else {
                        qlen[k] = 5;
                        qbytes[k][0] = 0xFFu;  // QOI_OP_RGBA
                        qbytes[k][1] = r; qbytes[k][2] = g; qbytes[k][3] = bl; qbytes[k][4] = al;
                        ++qrgba;
                    }
                }
                pxbits += (uint32_t)qlen[k] * 8u;
                prev_ = v;
                ++stats_.changed_pixels;
            }
            const bool equal_up = (y_ > 0u && row_bytes_ <= kCopyUpBudget &&
                                   std::memcmp(row + (size_t)x * 4u, history_ + (size_t)x * 4u, 32u) == 0);
            if (changes == 0) {
                if (run_pending_ == kRunMaxGroups) {
                    const Status st = flush_run();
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
            const int wr = zigzag_width(a), wg = zigzag_width(b), wb = zigzag_width(c), wa = zigzag_width(d);
            const uint32_t cost_gw = 13u + 8u * (uint32_t)(wr + wg + wb + wa);
            const uint32_t cost_mask = 11u + pxbits;
            if (equal_up) {
                put_bits(0x7u, 3);  // 111 COPY_UP
                stats_.copy_up_bits += 3u;
                ++stats_.copy_up_groups;
            } else if (cost_gw <= cost_mask) {
                put_bits(0u, 1);  // 0 GW8_4
                put_bits(width_code(wr), 3);
                put_bits(width_code(wg), 3);
                put_bits(width_code(wb), 3);
                put_bits(width_code(wa), 3);
                for (int k = 0; k < 8; ++k) {
                    if (wr) put_bits((uint32_t)zr[k], wr);
                    if (wg) put_bits((uint32_t)zg[k], wg);
                    if (wb) put_bits((uint32_t)zb[k], wb);
                    if (wa) put_bits((uint32_t)za[k], wa);
                }
                stats_.gw8_bits += cost_gw;
                ++stats_.gw8_groups;
            } else {
                put_bits(0x3u, 3);  // 110 MASK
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
                stats_.qoi_rgba += qrgba;
            }
            if (err_ != OK) return err_;
        }
        {
            const Status st = flush_run();
            if (st != OK) return st;
        }
        // Short tail (1..7 pixels): per pixel 1 bit "same as prev"; if 0, one
        // QOI RGBA pixel word (INDEX/DIFF/LUMA/RGB/RGBA).  This keeps sparse
        // transparent tails cheap instead of paying 32 raw bits per pixel.
        for (; x < width_; ++x) {
            const uint8_t* p = row + (size_t)x * 4u;
            const uint32_t v = pack_rgba(p[0], p[1], p[2], p[3]);
            ++stats_.raw_tail_pixels;
            if (v == prev_) {
                put_bits(1u, 1);
                stats_.tail_bits += 1u;
                if (err_ != OK) return err_;
                continue;
            }
            put_bits(0u, 1);
            uint8_t qb[5];
            int ql = 0;
            const int slot = qoi_slot(v);
            const uint32_t pv = prev_;
            const int pr = (int)((pv >> 24) & 255u);
            const int pg = (int)((pv >> 16) & 255u);
            const int pb = (int)((pv >> 8) & 255u);
            const int pa = (int)(pv & 255u);
            if (color_[slot] == v) {
                qb[0] = (uint8_t)slot;
                ql = 1;
                ++stats_.qoi_index;
            } else {
                color_[slot] = v;
                if ((int)p[3] == pa) {
                    const int8_t dr = (int8_t)(uint8_t)((int)p[0] - pr);
                    const int8_t dg = (int8_t)(uint8_t)((int)p[1] - pg);
                    const int8_t db = (int8_t)(uint8_t)((int)p[2] - pb);
                    const int drdg = (int)(int8_t)(uint8_t)((int)dr - (int)dg);
                    const int dbdg = (int)(int8_t)(uint8_t)((int)db - (int)dg);
                    if (dr >= -2 && dr <= 1 && dg >= -2 && dg <= 1 && db >= -2 && db <= 1) {
                        qb[0] = (uint8_t)(0x40u | ((uint32_t)(dr + 2) << 4) |
                                          ((uint32_t)(dg + 2) << 2) | (uint32_t)(db + 2));
                        ql = 1;
                        ++stats_.qoi_diff;
                    } else if (dg >= -32 && dg < 32 && drdg >= -8 && drdg < 8 && dbdg >= -8 && dbdg < 8) {
                        qb[0] = (uint8_t)(0x80u | (uint32_t)(dg + 32));
                        qb[1] = (uint8_t)(((uint32_t)(drdg + 8) << 4) | (uint32_t)(dbdg + 8));
                        ql = 2;
                        ++stats_.qoi_luma;
                    } else {
                        qb[0] = 0xFEu; qb[1] = p[0]; qb[2] = p[1]; qb[3] = p[2];
                        ql = 4;
                        ++stats_.qoi_rgb;
                    }
                } else {
                    qb[0] = 0xFFu; qb[1] = p[0]; qb[2] = p[1]; qb[3] = p[2]; qb[4] = p[3];
                    ql = 5;
                    ++stats_.qoi_rgba;
                }
            }
            for (int j = 0; j < ql; ++j) put_bits((uint32_t)qb[j], 8);
            stats_.tail_bits += 1u + (uint32_t)ql * 8u;
            prev_ = v;
            ++stats_.changed_pixels;
            if (err_ != OK) return err_;
        }
        if (row_bytes_ <= kCopyUpBudget) std::memcpy(history_, row, row_bytes_);
        ++y_;
        return err_;
    }

    Status finish() {
        if (err_ != OK) return err_;
        if (!started_ || finished_ || y_ != height_) return fail(ERR_ARG);
        Status st = flush_run();
        if (st != OK) return st;
        if (nbits_ > 0) {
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
    const RgbaStats& stats() const { return stats_; }

private:
    Status fail(Status s) { err_ = s; return s; }
    bool flush_obuf() {
        if (olen_ == 0) return true;
        if (!sink_.write(sink_.ctx, obuf_, olen_)) { err_ = ERR_IO; return false; }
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
    void put_bits(uint32_t v, int n) {
        if (n <= 0 || err_ != OK) return;
        const uint64_t mask = (n >= 32) ? 0xFFFFFFFFull : ((1ull << n) - 1ull);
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
        put_bits(0x1u, 2);  // bits 1,0 = RUN prefix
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
    uint32_t color_[64];
    uint32_t prev_ = 0x000000FFu;
    uint8_t left_r_ = 0, left_g_ = 0, left_b_ = 0, left_a_ = 0;
    uint8_t history_[kCopyUpBudget];
    uint32_t y_ = 0;
    uint32_t run_pending_ = 0;
    RgbaStats stats_;
};

struct RgbaBitReader {
    const uint8_t* data;
    uint64_t nbytes;
    uint64_t total_bits;
    uint64_t pos;
    bool read(int n, uint32_t* out) {
        if (n < 0 || n > 32) return false;
        if (n == 0) { *out = 0; return true; }
        if (pos > total_bits || (uint64_t)n > total_bits - pos) return false;
        const uint64_t byte = pos >> 3;
        const int shift = (int)(pos & 7u);
        uint64_t w = 0;
        for (int i = 0; i < 5; ++i) {
            if (byte + (uint64_t)i >= nbytes) break;
            w |= (uint64_t)data[byte + (uint64_t)i] << (8 * i);
        }
        const uint64_t mask = (n == 32) ? 0xFFFFFFFFull : ((1ull << n) - 1ull);
        *out = (uint32_t)((w >> shift) & mask);
        pos += (uint64_t)n;
        return true;
    }
};

// Decode one QOI RGBA pixel word (bytes serialized LSB-first in the bit stream).
inline Status decode_qoi_pixel_rgba(RgbaBitReader& br, uint32_t color[64], uint32_t& prev,
                                    uint8_t& r, uint8_t& g, uint8_t& b, uint8_t& a, RgbaStats& stats) {
    uint32_t raw0;
    if (!br.read(8, &raw0)) return ERR_BITS;
    const uint8_t byte = (uint8_t)raw0;
    const uint32_t pv = prev;
    const int pr = (int)((pv >> 24) & 255u);
    const int pg = (int)((pv >> 16) & 255u);
    const int pb = (int)((pv >> 8) & 255u);
    const int pa = (int)(pv & 255u);
    unsigned tag = byte >> 6;
    if (tag == 0u) {
        const int slot = byte & 63;
        const uint32_t v = color[slot];
        r = (uint8_t)(v >> 24); g = (uint8_t)(v >> 16); b = (uint8_t)(v >> 8); a = (uint8_t)v;
        ++stats.qoi_index;
    } else if (tag == 1u) {
        r = (uint8_t)(pr + ((int)((byte >> 4) & 3u) - 2));
        g = (uint8_t)(pg + ((int)((byte >> 2) & 3u) - 2));
        b = (uint8_t)(pb + ((int)(byte & 3u) - 2));
        a = (uint8_t)pa;
        ++stats.qoi_diff;
    } else if (tag == 2u) {
        uint32_t raw1;
        if (!br.read(8, &raw1)) return ERR_BITS;
        const uint8_t byte1 = (uint8_t)raw1;
        const int dg = (int)(byte & 63u) - 32;
        const int dr = dg + (int)((byte1 >> 4) & 15u) - 8;
        const int db = dg + (int)(byte1 & 15u) - 8;
        r = (uint8_t)(pr + dr); g = (uint8_t)(pg + dg); b = (uint8_t)(pb + db); a = (uint8_t)pa;
        ++stats.qoi_luma;
    } else {
        if (byte == 0xFEu) {
            uint32_t rr, gg, bb;
            if (!br.read(8, &rr) || !br.read(8, &gg) || !br.read(8, &bb)) return ERR_BITS;
            r = (uint8_t)rr; g = (uint8_t)gg; b = (uint8_t)bb; a = (uint8_t)pa;
            ++stats.qoi_rgb;
        } else if (byte == 0xFFu) {
            uint32_t rr, gg, bb, aa;
            if (!br.read(8, &rr) || !br.read(8, &gg) || !br.read(8, &bb) || !br.read(8, &aa)) return ERR_BITS;
            r = (uint8_t)rr; g = (uint8_t)gg; b = (uint8_t)bb; a = (uint8_t)aa;
            ++stats.qoi_rgba;
        } else {
            return ERR_QOI_CODE;
        }
    }
    const uint32_t v = pack_rgba(r, g, b, a);
    color[qoi_slot(v)] = v;
    prev = v;
    ++stats.changed_pixels;
    return OK;
}

inline void note_plain_pixel_rgba(uint32_t v, uint32_t color[64], uint32_t& prev, RgbaStats& stats) {
    if (v != prev) {
        color[qoi_slot(v)] = v;
        prev = v;
        ++stats.changed_pixels;
    }
}

inline Status decode_payload_rgba9(const uint8_t* data, uint64_t bit_limit, uint32_t width,
                                   uint32_t height, uint8_t* raw, RgbaStats& stats,
                                   uint64_t* consumed_out) {
    const uint32_t row_bytes = width * 4u;
    const bool hist_enabled = (row_bytes <= kCopyUpBudget);
    RgbaBitReader br{data, (bit_limit + 7u) / 8u, bit_limit, 0};
    uint32_t color[64];
    for (int i = 0; i < 64; ++i) color[i] = 0u;
    uint32_t prev = 0x000000FFu;
    uint8_t history[kCopyUpBudget];
    stats.reset();
    for (uint32_t y = 0; y < height; ++y) {
        uint8_t left_r = 0, left_g = 0, left_b = 0, left_a = 0;
        const size_t row_off = (size_t)y * (size_t)row_bytes;
        uint32_t x = 0;
        while (x + 8u <= width) {
            uint32_t b0;
            if (!br.read(1, &b0)) return ERR_BITS;
            if (b0 == 0u) {
                uint32_t cr, cg, cb, ca;
                if (!br.read(3, &cr) || !br.read(3, &cg) || !br.read(3, &cb) || !br.read(3, &ca)) return ERR_BITS;
                const int wr = width_from_code(cr), wg = width_from_code(cg);
                const int wb = width_from_code(cb), wa = width_from_code(ca);
                uint8_t zr[8], zg[8], zb[8], za[8];
                for (int k = 0; k < 8; ++k) {
                    uint32_t v0 = 0, v1 = 0, v2 = 0, v3 = 0;
                    if (wr && !br.read(wr, &v0)) return ERR_BITS;
                    if (wg && !br.read(wg, &v1)) return ERR_BITS;
                    if (wb && !br.read(wb, &v2)) return ERR_BITS;
                    if (wa && !br.read(wa, &v3)) return ERR_BITS;
                    zr[k] = (uint8_t)v0; zg[k] = (uint8_t)v1; zb[k] = (uint8_t)v2; za[k] = (uint8_t)v3;
                }
                for (int k = 0; k < 8; ++k) {
                    const uint8_t tr = (uint8_t)(left_r + (int)unzigzag8(zr[k]));
                    const uint8_t tg = (uint8_t)(left_g + (int)unzigzag8(zg[k]));
                    const uint8_t tb = (uint8_t)(left_b + (int)unzigzag8(zb[k]));
                    const uint8_t ta = (uint8_t)(left_a + (int)unzigzag8(za[k]));
                    const uint8_t r = (uint8_t)((int)tr + (int)tg);
                    const uint8_t g = tg;
                    const uint8_t b = (uint8_t)((int)tb + (int)tg);
                    left_r = tr; left_g = tg; left_b = tb; left_a = ta;
                    uint8_t* o = raw + row_off + (size_t)(x + (uint32_t)k) * 4u;
                    o[0] = r; o[1] = g; o[2] = b; o[3] = ta;
                    const uint32_t v = pack_rgba(r, g, b, ta);
                    note_plain_pixel_rgba(v, color, prev, stats);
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
                    const uint32_t n = cm1 + 1u;
                    const uint32_t full_remaining = width / 8u - x / 8u;
                    if (n > full_remaining) return ERR_RUN;
                    for (uint32_t i = 0; i < n; ++i) {
                        for (uint32_t k = 0; k < 8u; ++k) {
                            uint8_t* o = raw + row_off + (size_t)(x + k) * 4u;
                            o[0] = (uint8_t)(prev >> 24); o[1] = (uint8_t)(prev >> 16);
                            o[2] = (uint8_t)(prev >> 8); o[3] = (uint8_t)prev;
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
                            uint8_t r = (uint8_t)(prev >> 24), g = (uint8_t)(prev >> 16);
                            uint8_t b = (uint8_t)(prev >> 8), a = (uint8_t)prev;
                            if ((mask >> k) & 1u) {
                                const Status st = decode_qoi_pixel_rgba(br, color, prev, r, g, b, a, stats);
                                if (st != OK) return st;
                            }
                            uint8_t* o = raw + row_off + (size_t)(x + (uint32_t)k) * 4u;
                            o[0] = r; o[1] = g; o[2] = b; o[3] = a;
                        }
                        ++stats.groups;
                        ++stats.mask_groups;
                        x += 8u;
                    } else {
                        if (y == 0u || !hist_enabled) return ERR_PREFIX;
                        uint8_t* o = raw + row_off + (size_t)x * 4u;
                        std::memcpy(o, history + (size_t)x * 4u, 32u);
                        for (int k = 0; k < 8; ++k) {
                            const uint8_t* p = o + (size_t)k * 4u;
                            const uint32_t v = pack_rgba(p[0], p[1], p[2], p[3]);
                            note_plain_pixel_rgba(v, color, prev, stats);
                        }
                        ++stats.groups;
                        ++stats.copy_up_groups;
                        x += 8u;
                    }
                }
            }
            const uint8_t* last = raw + row_off + (size_t)(x - 1u) * 4u;
            left_r = (uint8_t)(last[0] - last[1]);
            left_g = last[1];
            left_b = (uint8_t)(last[2] - last[1]);
            left_a = last[3];
        }
        // Short tail: 1 bit per pixel; 1 = copy prev, 0 = QOI RGBA pixel word.
        for (; x < width; ++x) {
            uint32_t same = 0;
            if (!br.read(1, &same)) return ERR_BITS;
            uint8_t r = (uint8_t)(prev >> 24), g = (uint8_t)(prev >> 16);
            uint8_t b = (uint8_t)(prev >> 8), a = (uint8_t)prev;
            if (same == 0u) {
                const Status st = decode_qoi_pixel_rgba(br, color, prev, r, g, b, a, stats);
                if (st != OK) return st;
            }
            uint8_t* o = raw + row_off + (size_t)x * 4u;
            o[0] = r; o[1] = g; o[2] = b; o[3] = a;
            ++stats.raw_tail_pixels;
        }
        if (hist_enabled) std::memcpy(history, raw + row_off, row_bytes);
    }
    *consumed_out = br.pos;
    return OK;
}

// Validate and decode one complete QNA9 RGBA32 stream.  raw_len_out reports the
// required raw size once the header is valid; raw==nullptr is accepted for a
// capacity query (returns ERR_CAPACITY when raw_cap is insufficient).
inline Status decode_rgba9(const uint8_t* stream, size_t stream_len, uint8_t* raw, size_t raw_cap,
                           size_t* raw_len_out, RgbaStats* stats_out = nullptr) {
    if (raw_len_out) *raw_len_out = 0;
    if (stream == nullptr) return ERR_ARG;
    if (stream_len < 4u) return ERR_TRUNCATED;
    if (std::memcmp(stream, kMagic, 4u) != 0) return ERR_MAGIC;
    if (stream_len < kHeaderBytes) return ERR_TRUNCATED;
    if (crc32_ieee(stream, 16u) != get32le(stream + 16)) return ERR_HEADER_CRC;
    if (stream[4] != kVersion) return ERR_VERSION;
    if (stream[7] != (uint8_t)kHeaderBytes) return ERR_HEADER_BYTES;
    if (stream[5] != (uint8_t)LAYOUT_RGBA32) return ERR_LAYOUT;
    if (stream[6] != FLAG_ALPHA) return ERR_FLAGS;
    const uint32_t width = get32le(stream + 8);
    const uint32_t height = get32le(stream + 12);
    if (width == 0u || height == 0u || width > kMaxDimension || height > kMaxDimension)
        return ERR_DIMENSIONS;
    if (stream_len < kHeaderBytes + kTailBytes) return ERR_TRUNCATED;
    const uint64_t raw64 = (uint64_t)width * (uint64_t)height * 4u;
    if (raw64 > (uint64_t)(size_t)-1) return ERR_OVERFLOW;
    const size_t raw_bytes = (size_t)raw64;
    if (raw_len_out) *raw_len_out = raw_bytes;

    const uint64_t cand_bits = get64le(stream + stream_len - kTailBytes);
    const uint32_t cand_crc = get32le(stream + stream_len - 4u);
    if (cand_bits > (uint64_t)-1 - 7u) return ERR_OVERFLOW;
    const uint64_t cand_bytes = (cand_bits + 7u) / 8u;
    if (cand_bytes > (uint64_t)(size_t)-1 - 32u) return ERR_OVERFLOW;
    if ((uint64_t)kHeaderBytes + cand_bytes + kTailBytes == (uint64_t)stream_len) {
        const uint8_t* payload = stream + kHeaderBytes;
        if (crc32_ieee(payload, (size_t)cand_bytes) != cand_crc) return ERR_PAYLOAD_CRC;
        if ((cand_bits & 7u) != 0u) {
            const uint8_t last = payload[cand_bytes - 1u];
            if ((uint8_t)(last >> (cand_bits & 7u)) != 0u) return ERR_PADDING;
        }
        if (raw == nullptr || raw_cap < raw_bytes) return ERR_CAPACITY;
        RgbaStats tmp;
        uint64_t consumed = 0;
        const Status st = decode_payload_rgba9(payload, cand_bits, width, height, raw, tmp, &consumed);
        if (st != OK) return st;
        if (consumed != cand_bits) return ERR_BITS;
        tmp.payload_bits = cand_bits;
        tmp.payload_bytes = cand_bytes;
        tmp.total_bytes = stream_len;
        if (stats_out) *stats_out = tmp;
        return OK;
    }

    if (cand_bits > (uint64_t)-1 - 7u) return ERR_OVERFLOW;
    if (raw == nullptr || raw_cap < raw_bytes) return ERR_CAPACITY;
    const uint64_t bound_bytes = (uint64_t)stream_len - kHeaderBytes - kTailBytes;
    RgbaStats tmp;
    uint64_t consumed = 0;
    Status st = decode_payload_rgba9(stream + kHeaderBytes, bound_bytes * 8u, width, height, raw, tmp, &consumed);
    if (st == ERR_BITS) return ERR_TRUNCATED;
    if (st != OK) return st;
    const uint64_t payload_bytes = (consumed + 7u) / 8u;
    const uint64_t tail_off = (uint64_t)kHeaderBytes + payload_bytes;
    if (tail_off + kTailBytes < (uint64_t)stream_len) return ERR_TRAILING;
    if (tail_off + kTailBytes > (uint64_t)stream_len) return ERR_TRUNCATED;
    const uint64_t tail_bits = get64le(stream + tail_off);
    const uint32_t tail_crc = get32le(stream + tail_off + 8u);
    if (tail_bits != consumed) return ERR_BITS;
    const uint8_t* payload = stream + kHeaderBytes;
    if ((consumed & 7u) != 0u) {
        const uint8_t last = payload[payload_bytes - 1u];
        if ((uint8_t)(last >> (consumed & 7u)) != 0u) return ERR_PADDING;
    }
    if (crc32_ieee(payload, (size_t)payload_bytes) != tail_crc) return ERR_PAYLOAD_CRC;
    tmp.payload_bits = consumed;
    tmp.payload_bytes = payload_bytes;
    tmp.total_bytes = stream_len;
    if (stats_out) *stats_out = tmp;
    return OK;
}

}  // namespace qna9

#endif  // QN_RGBA9_HPP
