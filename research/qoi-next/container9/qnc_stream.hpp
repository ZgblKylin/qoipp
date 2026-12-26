// QNC1 streaming decoder prototype: header-first validation, incremental CRC
// and row/group-at-a-time decoding with bounded un-committed state.
// Prototype semantics: decoded bytes are written into a caller-owned full-frame
// buffer but are deliverable only after finish() returns OK (EOF + CRC + exact
// payload length + zero padding). See DESIGN.md section "streaming".
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#ifdef QNC_DEBUG
#include <cstdio>
#endif

#include "qnc_container.hpp"
#include "../rgb8/qn_rgb8.hpp"

namespace qnc {

struct BitCursor {
    const uint8_t* data;
    uint64_t nbits;
    uint64_t pos;
    uint64_t need_total;  // absolute bit position required by the failed read
    BitCursor(const uint8_t* d, uint64_t nb) : data(d), nbits(nb), pos(0), need_total(0) {}
    bool read(int n, uint32_t* out) {
        if (n == 0) { *out = 0; return true; }
        if (n < 0 || n > 32) return false;
        if (pos > nbits || (uint64_t)n > nbits - pos) {
            need_total = pos + (uint64_t)n;
            return false;
        }
        const uint64_t nbytes = (nbits + 7u) / 8u;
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

// ---------------------------------------------------------------- RGB8 parser
struct Rgb8PayloadParser {
    uint32_t width = 0, height = 0, row_bytes = 0;
    bool hist_enabled = false, done_ = false;
    uint32_t y = 0, x = 0;
    int32_t color[64];
    uint32_t prev = 0;
    uint8_t left_r = 0, left_g = 0, left_b = 0;
    uint8_t history[49152];
    uint8_t* out = nullptr;

    void init(uint32_t w, uint32_t h, uint8_t* o) {
        width = w; height = h; row_bytes = w * 3u; out = o;
        hist_enabled = (row_bytes <= (uint32_t)sizeof(history));
        done_ = false; y = 0; x = 0; prev = 0; left_r = left_g = left_b = 0;
        for (int i = 0; i < 64; ++i) color[i] = -1;
        std::memset(history, 0, sizeof(history));
    }
    bool done() const { return done_; }
    inline void note_plain(uint32_t v) {
        if (v != prev) { color[qnrgb8::qoi_slot(v)] = (int32_t)v; prev = v; }
    }
    inline void set_left(uint8_t r, uint8_t g, uint8_t b) {
        left_r = (uint8_t)(r - g); left_g = g; left_b = (uint8_t)(b - g);
    }
    Status read_qoi(BitCursor& c, int32_t lcolor[64], uint32_t& lprev,
                    uint8_t& r, uint8_t& g, uint8_t& b) {
        uint32_t raw0 = 0;
        if (!c.read(8, &raw0)) return NEED_MORE;
        const uint8_t byte = (uint8_t)raw0;
        const uint32_t pr = (lprev >> 16) & 255u, pg = (lprev >> 8) & 255u, pb = lprev & 255u;
        const unsigned tag = byte >> 6;
        if (tag == 0u) {
            const int slot = byte & 63;
            if (lcolor[slot] < 0) return ERR_QOI_CODE;
            const uint32_t v = (uint32_t)lcolor[slot];
            r = (uint8_t)((v >> 16) & 255u); g = (uint8_t)((v >> 8) & 255u); b = (uint8_t)(v & 255u);
        } else if (tag == 1u) {
            const int dr = (int)((byte >> 4) & 3u) - 2;
            const int dg = (int)((byte >> 2) & 3u) - 2;
            const int db = (int)(byte & 3u) - 2;
            r = (uint8_t)((int)pr + dr); g = (uint8_t)((int)pg + dg); b = (uint8_t)((int)pb + db);
        } else if (tag == 2u) {
            uint32_t raw1 = 0;
            if (!c.read(8, &raw1)) return NEED_MORE;
            const uint8_t byte1 = (uint8_t)raw1;
            const int dg = (int)(byte & 63u) - 32;
            const int dr = dg + (int)((byte1 >> 4) & 15u) - 8;
            const int db = dg + (int)(byte1 & 15u) - 8;
            r = (uint8_t)((int)pr + dr); g = (uint8_t)((int)pg + dg); b = (uint8_t)((int)pb + db);
        } else {
            if (byte != 0xFEu) return ERR_QOI_CODE;
            uint32_t rr = 0, gg = 0, bb = 0;
            if (!c.read(8, &rr) || !c.read(8, &gg) || !c.read(8, &bb)) return NEED_MORE;
            r = (uint8_t)rr; g = (uint8_t)gg; b = (uint8_t)bb;
        }
        const uint32_t v = ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
        lcolor[qnrgb8::qoi_slot(v)] = (int32_t)v;
        lprev = v;
        return OK;
    }
    void finish_row(size_t row_off) {
        if (hist_enabled) std::memcpy(history, out + row_off, row_bytes);
        ++y;
        if (y >= height) { done_ = true; return; }
        x = 0; left_r = left_g = left_b = 0;
    }
    // Parse one self-delimiting unit (a full group, a RUN token, or one short-tail
    // pixel). On NEED_MORE no persistent state is modified (bulk writes are
    // idempotent and are overwritten by the retry).
    Status try_unit(BitCursor& c) {
        if (done_) return OK;
        const size_t row_off = (size_t)y * row_bytes;
        if (x + 8u <= width) {
            uint32_t b0 = 0;
            if (!c.read(1, &b0)) return NEED_MORE;
            if (b0 == 0u) {
                uint32_t cr = 0, cg = 0, cb = 0;
                if (!c.read(3, &cr) || !c.read(3, &cg) || !c.read(3, &cb)) return NEED_MORE;
                const int wr = qnrgb8::width_from_code(cr), wg = qnrgb8::width_from_code(cg),
                          wb = qnrgb8::width_from_code(cb);
                uint8_t zr[8], zg[8], zb[8];
                for (int k = 0; k < 8; ++k) {
                    uint32_t v0 = 0, v1 = 0, v2 = 0;
                    if (wr && !c.read(wr, &v0)) return NEED_MORE;
                    if (wg && !c.read(wg, &v1)) return NEED_MORE;
                    if (wb && !c.read(wb, &v2)) return NEED_MORE;
                    zr[k] = (uint8_t)v0; zg[k] = (uint8_t)v1; zb[k] = (uint8_t)v2;
                }
                for (int k = 0; k < 8; ++k) {
                    const uint8_t tr = (uint8_t)(left_r + (int)qnrgb8::unzigzag8(zr[k]));
                    const uint8_t tg = (uint8_t)(left_g + (int)qnrgb8::unzigzag8(zg[k]));
                    const uint8_t tb = (uint8_t)(left_b + (int)qnrgb8::unzigzag8(zb[k]));
                    const uint8_t r = (uint8_t)((int)tr + (int)tg), g = tg;
                    const uint8_t b = (uint8_t)((int)tb + (int)tg);
                    left_r = tr; left_g = tg; left_b = tb;
                    uint8_t* o = out + row_off + (size_t)(x + (uint32_t)k) * 3u;
                    o[0] = r; o[1] = g; o[2] = b;
                    note_plain(((uint32_t)r << 16) | ((uint32_t)g << 8) | b);
                }
                x += 8u;
            } else {
                uint32_t b1 = 0;
                if (!c.read(1, &b1)) return NEED_MORE;
                if (b1 == 0u) {
                    uint32_t cm1 = 0;
                    if (!c.read(8, &cm1)) return NEED_MORE;
                    const uint32_t n = cm1 + 1u;
                    const uint32_t full_remaining = width / 8u - x / 8u;
                    if (n > full_remaining) return ERR_RUN;
                    const uint8_t pr = (uint8_t)((prev >> 16) & 255u);
                    const uint8_t pg = (uint8_t)((prev >> 8) & 255u);
                    const uint8_t pb = (uint8_t)(prev & 255u);
                    for (uint32_t i = 0; i < n; ++i) {
                        for (uint32_t k = 0; k < 8u; ++k) {
                            uint8_t* o = out + row_off + (size_t)(x + k) * 3u;
                            o[0] = pr; o[1] = pg; o[2] = pb;
                        }
                        x += 8u;
                    }
                    set_left(pr, pg, pb);
                } else {
                    uint32_t b2 = 0;
                    if (!c.read(1, &b2)) return NEED_MORE;
                    if (b2 == 0u) {
                        uint32_t mask = 0;
                        if (!c.read(8, &mask)) return NEED_MORE;
                        int32_t lcolor[64];
                        std::memcpy(lcolor, color, sizeof(lcolor));
                        uint32_t lprev = prev;
                        for (int k = 0; k < 8; ++k) {
                            uint8_t r = (uint8_t)((lprev >> 16) & 255u);
                            uint8_t g = (uint8_t)((lprev >> 8) & 255u);
                            uint8_t b = (uint8_t)(lprev & 255u);
                            if ((mask >> k) & 1u) {
                                Status st = read_qoi(c, lcolor, lprev, r, g, b);
                                if (st != OK) return st;
                            }
                            uint8_t* o = out + row_off + (size_t)(x + (uint32_t)k) * 3u;
                            o[0] = r; o[1] = g; o[2] = b;
                        }
                        std::memcpy(color, lcolor, sizeof(color));
                        prev = lprev;
                        x += 8u;
                        const uint8_t* last = out + row_off + (size_t)(x - 1u) * 3u;
                        set_left(last[0], last[1], last[2]);
                    } else {
                        if (y == 0u || !hist_enabled) return ERR_PREFIX;
                        uint8_t* o = out + row_off + (size_t)x * 3u;
                        std::memcpy(o, history + (size_t)x * 3u, 24u);
                        for (int k = 0; k < 8; ++k) {
                            const uint8_t* p = o + (size_t)k * 3u;
                            note_plain(((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | p[2]);
                        }
                        x += 8u;
                        set_left(o[21], o[22], o[23]);
                    }
                }
            }
        } else {
            uint32_t rr = 0, gg = 0, bb = 0;
            if (!c.read(8, &rr) || !c.read(8, &gg) || !c.read(8, &bb)) return NEED_MORE;
            uint8_t* o = out + row_off + (size_t)x * 3u;
            o[0] = (uint8_t)rr; o[1] = (uint8_t)gg; o[2] = (uint8_t)bb;
            note_plain(((uint32_t)o[0] << 16) | ((uint32_t)o[1] << 8) | o[2]);
            x += 1u;
        }
        if (x == width) finish_row(row_off);
        return OK;
    }
};

// ------------------------------------------------- YUV8 v1 / YUV9 v2 parser
struct YuvPayloadParser {
    uint32_t width = 0, height = 0, cw = 0, ch = 0;
    bool short_tail = false, tag14 = false, row_copy = false;
    int plane = 0;
    uint32_t y = 0, x = 0;
    bool row_flag_pending = false, done_ = false;
    uint8_t* out = nullptr;

    void init(uint32_t w, uint32_t h, uint16_t flags, uint8_t* o) {
        width = w; height = h; cw = (w + 1u) / 2u; ch = (h + 1u) / 2u; out = o;
        short_tail = (flags & kFlagShortTail) != 0;
        tag14 = (flags & kFlagTag14) != 0;
        row_copy = (flags & kFlagRowCopy) != 0;
        plane = 0; y = 0; x = 0; row_flag_pending = false; done_ = false;
    }
    bool done() const { return done_; }
    uint32_t plane_w() const { return plane == 0 ? width : cw; }
    uint32_t plane_h() const { return plane == 0 ? height : ch; }
    size_t base_offset(int c) const {
        if (c == 0) return 0;
        if (c == 1) return (size_t)width * height;
        return (size_t)width * height + (size_t)cw * ch;
    }
    void advance_row(uint32_t pw, uint32_t ph) {
        (void)pw;
        ++y; x = 0;
        if (y >= ph) {
            ++plane; y = 0;
            if (plane >= 3) { done_ = true; row_flag_pending = false; return; }
        }
        row_flag_pending = row_copy && y > 0;
    }
    static inline int unzigzag_u(uint32_t u) { return (int)(u >> 1) ^ -(int)(u & 1u); }
    Status decode_gh(BitCursor& c, uint8_t* row, const uint8_t* above, uint32_t bx,
                     uint32_t n, uint32_t tag) {
        if (tag > 14u) return ERR_GRAMMAR;
        int prev = above ? 0 : (bx == 0u ? 0 : (int)row[bx - 1u]);
        if (tag < 8u) {
            static const int kWidths[8] = {0, 2, 3, 4, 5, 6, 7, 8};
            const int ww = kWidths[tag];
            for (uint32_t i = 0; i < n; ++i) {
                uint32_t u = 0;
                if (ww && !c.read(ww, &u)) return NEED_MORE;
                const int d = unzigzag_u(u);
                const int val = above ? ((int)above[bx + i] + d) : (prev + d);
                row[bx + i] = (uint8_t)val;
                if (!above) prev = (int)row[bx + i];
            }
            return OK;
        }
        if (tag == 14u && tag14) {
            for (uint32_t i = 0; i < n; ++i) {
                int zeros = 0;
                while (zeros < 4) {
                    uint32_t b = 0;
                    if (!c.read(1, &b)) return NEED_MORE;
                    if (b != 0u) break;
                    ++zeros;
                }
                uint32_t u = 0;
                if (zeros < 4) {
                    u = (uint32_t)zeros;
                } else {
                    if (!c.read(8, &u)) return NEED_MORE;
                    if (u < 4u) return ERR_GRAMMAR;  // noncanonical_tag14
                }
                const int d = unzigzag_u(u);
                const int val = above ? ((int)above[bx + i] + d) : (prev + d);
                row[bx + i] = (uint8_t)val;
                if (!above) prev = (int)row[bx + i];
            }
            return OK;
        }
        const int k = (int)tag - 8;  // 0..6; k=6 only when tag14 is disabled
        for (uint32_t i = 0; i < n; ++i) {
            int q = 0;
            for (;;) {
                uint32_t b = 0;
                if (!c.read(1, &b)) return NEED_MORE;
                if (b != 0u) break;
                ++q;
                if (q > 255) return ERR_GRAMMAR;  // overlong_unary
            }
            uint32_t remBits = 0;
            if (k > 0 && !c.read(k, &remBits)) return NEED_MORE;
            const uint32_t u = ((uint32_t)q << k) | remBits;
            if (u > 255u) return ERR_GRAMMAR;  // u_out_of_range
            const int d = unzigzag_u(u);
            const int val = above ? ((int)above[bx + i] + d) : (prev + d);
            row[bx + i] = (uint8_t)val;
            if (!above) prev = (int)row[bx + i];
        }
        return OK;
    }
    Status try_unit(BitCursor& c) {
        if (done_) return OK;
        const uint32_t pw = plane_w(), ph = plane_h();
        uint8_t* row = out + base_offset(plane) + (size_t)y * pw;
        if (row_flag_pending) {
            uint32_t bit = 0;
            if (!c.read(1, &bit)) return NEED_MORE;
            row_flag_pending = false;
            if (bit != 0u) {
                std::memcpy(row, row - pw, pw);
                advance_row(pw, ph);
            }
            return OK;
        }
        const uint32_t n = (pw - x < 16u) ? (pw - x) : 16u;
        if (n < 16u && !short_tail) {
            uint8_t tmp[16];
            for (uint32_t j = 0; j < n; ++j) {
                uint32_t v = 0;
                if (!c.read(8, &v)) return NEED_MORE;
                tmp[j] = (uint8_t)v;
            }
            std::memcpy(row + x, tmp, n);
            x += n;
            if (x == pw) advance_row(pw, ph);
            return OK;
        }
        uint32_t tag = 0;
        if (!c.read(4, &tag)) return NEED_MORE;
        if (tag == 15u) {
            uint32_t ext = 0;
            if (!c.read(1, &ext)) return NEED_MORE;
            if (ext == 0u) {
                uint32_t cm1 = 0;
                if (!c.read(8, &cm1)) return NEED_MORE;
                const uint32_t count = cm1 + 1u;
                const uint32_t full_remaining = (n == 16u) ? ((pw - x) / 16u) : 0u;
                if (count > full_remaining) return ERR_GRAMMAR;  // run_crosses_row
                const uint8_t prev = (uint8_t)(x == 0u ? 0u : row[x - 1u]);
                for (uint32_t g = 0; g < count; ++g)
                    std::memset(row + x + g * 16u, prev, 16u);
                x += count * 16u;
                if (x == pw) advance_row(pw, ph);
                return OK;
            }
            if (y == 0u) return ERR_GRAMMAR;  // up_on_first_row
            uint32_t bodyTag = 0;
            if (!c.read(4, &bodyTag)) return NEED_MORE;
            if (bodyTag == 15u) return ERR_GRAMMAR;  // illegal_nested_tag
            Status st = decode_gh(c, row, row - pw, x, n, bodyTag);
            if (st != OK) return st;
            x += n;
            if (x == pw) advance_row(pw, ph);
            return OK;
        }
        Status st = decode_gh(c, row, nullptr, x, n, tag);
        if (st != OK) return st;
        x += n;
        if (x == pw) advance_row(pw, ph);
        return OK;
    }
};

// ------------------------------------------------------------ stream decoder
class StreamDecoder {
public:
    static const size_t kMaxUnitBytes = 2048;

    enum Phase : int { PH_HEADER = 0, PH_PAYLOAD = 1, PH_TAIL = 2, PH_COMPLETE = 3, PH_FAILED = 4 };

    StreamDecoder(uint8_t* out, size_t out_cap, Limits limits = Limits())
        : out_(out), out_cap_(out_cap), limits_(limits) {}

    Status feed(const uint8_t* data, size_t len) {
        if (err_ != OK) return err_;
        if (committed_) {
            if (len == 0) return OK;
            total_in_ += 1;
            return fail(ERR_TRAILING);
        }
        if (len > 0 && data == nullptr) return fail(ERR_ARG);
        size_t i = 0;
        while (i < len) {
            if (phase_ == PH_HEADER) {
                header_[header_fill_++] = data[i++];
                ++total_in_;
                Status st = header_prefix_check();
                if (st != OK) return fail(st);
                continue;
            }
            if (phase_ == PH_PAYLOAD) {
                Status st = payload_try_unit();
                if (st == ERR_UNSUPPORTED) return fail(st);
                if (st == OK || st == ERR_PAYLOAD_DONE) {
                    if (st == ERR_PAYLOAD_DONE) return fail(st);  // unreachable marker
                    continue;
                }
                if (st == NEED_MORE) {
                    // Load enough bytes for the specific read that ran short. This
                    // never reads past the current unit: a failed read consumes at
                    // least its requested width once satisfied, so at most 7 residual
                    // bits remain when the unit completes.
                    const uint64_t avail = (uint64_t)bitlen_ * 8u - bitoff_;
                    uint64_t need = need_total_bits_ > avail ? need_total_bits_ - avail : 1u;
                    size_t k = (size_t)((need + 7u) / 8u);
                    if (k < 1u) k = 1u;
                    if (k > len - i) k = len - i;
                    for (size_t j = 0; j < k; ++j) {
                        Status ls = load_payload_byte(data[i + j]);
                        if (ls != OK) return fail(ls);
                    }
                    i += k; total_in_ += k;
                    continue;
                }
                return fail(st);
            }
            if (phase_ == PH_TAIL) {
                const uint8_t b = data[i++];
                ++total_in_;
                tail_[tail_fill_++] = b;
                if (tail_fill_ == 8) {
                    crc_state_ = crc32_update(crc_state_, tail_, 8);
                    if (get64le(tail_) != payload_bits_) return fail(ERR_BITS);
                } else if (tail_fill_ == kTailBytes) {
                    if ((crc_state_ ^ 0xFFFFFFFFu) != get32le(tail_ + 8)) return fail(ERR_CRC);
                    phase_ = PH_COMPLETE;
                }
                continue;
            }
            // PH_COMPLETE with unread input bytes.
            ++total_in_;
            return fail(ERR_TRAILING);
        }
        return err_ == OK ? NEED_MORE : err_;
    }

    // Declare end-of-input. A stream is committed only here and only after the
    // complete tail (payload_bits + CRC32) matched and no trailing bytes arrived.
    Status finish() {
        if (err_ != OK) return err_;
        if (committed_) return OK;
        if (phase_ != PH_COMPLETE) return fail(ERR_TRUNCATED);
        committed_ = true;
        return OK;
    }

    bool committed() const { return committed_; }
    Status status() const { return err_; }
    Phase phase() const { return phase_; }
    size_t output_capacity() const { return out_cap_; }
    uint64_t required_raw_bytes() const { return raw_bytes_; }
    uint64_t payload_bytes_loaded() const { return payload_bytes_loaded_; }
    uint64_t payload_bits_consumed() const { return payload_bits_; }
    uint64_t total_input_bytes() const { return total_in_; }
    uint64_t failure_offset() const { return failure_offset_; }
    const char* error_detail() const { return detail_; }
    Header header() const { return hdr_; }

private:
    static const int ERR_PAYLOAD_DONE = 100;  // internal marker

    Status fail(Status s) {
        if (err_ == OK) { err_ = s; failure_offset_ = total_in_; phase_ = PH_FAILED; }
        return err_;
    }

    Status header_prefix_check() {
        if (header_fill_ == 4) {
            if (std::memcmp(header_, kMagic, 4) != 0)
                return is_legacy_magic(header_) ? ERR_LEGACY : ERR_MAGIC;
        } else if (header_fill_ == 5) {
            if (header_[4] != kVersion) return ERR_VERSION;
        } else if (header_fill_ == 6) {
            if (header_[5] != LAYOUT_RGB24 && header_[5] != LAYOUT_I420) return ERR_LAYOUT;
        } else if (header_fill_ == 8) {
            const uint8_t layout = header_[5];
            const uint16_t flags = get16le(header_ + 6);
            const Status st = validate_layout_flags(layout, flags);
            if (st != OK) return st;
            // Header-level acceptance covers QNA9 alpha profiles, but this
            // streaming prototype has parser support only for syntax 0/1/2.
            if (flags & kFlagAlpha) return ERR_UNSUPPORTED;
        } else if (header_fill_ == kHeaderBytes) {
            const uint32_t stored = get32le(header_ + 16);
            if (crc32_ieee(header_, 16) != stored) return ERR_HEADER_CRC;
            const uint32_t w = get32le(header_ + 8), h = get32le(header_ + 12);
            if (w == 0 || h == 0) return ERR_DIMENSIONS;
            if (w > limits_.max_dimension || h > limits_.max_dimension) return ERR_LIMIT;
            if (!raw_bytes_for(header_[5], get16le(header_ + 6), w, h, &raw_bytes_))
                return ERR_LAYOUT;
            if (raw_bytes_ > limits_.max_raw_bytes || raw_bytes_ > kMaxRawBytesHard)
                return ERR_LIMIT;
            if (raw_bytes_ > out_cap_ || (raw_bytes_ > 0 && out_ == nullptr)) return ERR_CAPACITY;
            hdr_.version = header_[4];
            hdr_.layout = header_[5];
            hdr_.flags = get16le(header_ + 6);
            hdr_.width = w;
            hdr_.height = h;
            hdr_.header_crc32 = stored;
            crc_state_ = 0xFFFFFFFFu;
            crc_state_ = crc32_update(crc_state_, header_, kHeaderBytes);
            if (hdr_.layout == LAYOUT_RGB24) {
                kind_ = KIND_RGB8;
                rgb_.init(w, h, out_);
            } else {
                kind_ = KIND_YUV;
                yuv_.init(w, h, hdr_.flags, out_);
            }
            phase_ = PH_PAYLOAD;
        }
        return OK;
    }

    Status load_payload_byte(uint8_t b) {
        if (bitlen_ >= kMaxUnitBytes) return ERR_LIMIT;
        bitbuf_[bitlen_++] = b;
        ++payload_bytes_loaded_;
        crc_state_ = crc32_update(crc_state_, &b, 1);
        return OK;
    }

    bool parser_done() const {
        return kind_ == KIND_RGB8 ? rgb_.done() : yuv_.done();
    }

    Status finish_payload() {
        const uint64_t residual = (uint64_t)bitlen_ * 8u - bitoff_;
        if (residual >= 8u) return ERR_BITS;
        if (residual > 0u) {
            if (bitlen_ != 1u || (uint8_t)(bitbuf_[0] >> bitoff_) != 0u) return ERR_PADDING;
        }
        payload_bits_ = payload_bytes_loaded_ * 8u - residual;
        phase_ = PH_TAIL;
        tail_fill_ = 0;
        return OK;
    }

    Status payload_try_unit() {
        for (;;) {
            if (parser_done()) {
                Status st = finish_payload();
                if (st != OK) return st;
                // Signal caller that payload ended; feed() will continue in PH_TAIL.
                return OK;
            }
            if (phase_ != PH_PAYLOAD) return OK;
            // Cursor positions are absolute bit indices inside bitbuf_; a unit
            // starts at bitoff_ (0..7 after compaction).
            BitCursor c(bitbuf_, (uint64_t)bitlen_ * 8u);
            c.pos = bitoff_;
            Status st = kind_ == KIND_RGB8 ? rgb_.try_unit(c) : yuv_.try_unit(c);
            if (st == NEED_MORE) {
                need_total_bits_ = c.need_total > (uint64_t)bitoff_ ? c.need_total - (uint64_t)bitoff_ : 1u;
                return NEED_MORE;
            }
            if (st != OK) return st;
            const uint64_t used = c.pos - (uint64_t)bitoff_;
#ifdef QNC_DEBUG
            std::fprintf(stderr, "[unit] used=%llu consumed=%llu loaded=%llu bitoff=%u bitlen=%zu\n",
                         (unsigned long long)used, (unsigned long long)payload_bits_consumed_,
                         (unsigned long long)payload_bytes_loaded_, bitoff_, bitlen_);
#endif
            payload_bits_consumed_ += used;
            bitoff_ += (uint32_t)used;
            const uint32_t drop = bitoff_ >> 3;
            if (drop > 0) {
                std::memmove(bitbuf_, bitbuf_ + drop, bitlen_ - drop);
                bitlen_ -= drop;
                bitoff_ &= 7u;
            }
        }
    }

    uint8_t* out_ = nullptr;
    size_t out_cap_ = 0;
    Limits limits_;
    Phase phase_ = PH_HEADER;
    Status err_ = OK;
    bool committed_ = false;
    uint8_t header_[kHeaderBytes] = {};
    size_t header_fill_ = 0;
    Header hdr_;
    uint64_t raw_bytes_ = 0;
    uint32_t crc_state_ = 0xFFFFFFFFu;
    uint64_t need_total_bits_ = 0;
    uint8_t bitbuf_[kMaxUnitBytes] = {};
    uint32_t bitoff_ = 0;
    size_t bitlen_ = 0;
    uint64_t payload_bytes_loaded_ = 0;
    uint64_t payload_bits_consumed_ = 0;
    uint64_t payload_bits_ = 0;
    uint8_t tail_[12] = {};
    size_t tail_fill_ = 0;
    uint64_t total_in_ = 0;
    uint64_t failure_offset_ = 0;
    int kind_ = 0;
    static const int KIND_RGB8 = 1, KIND_YUV = 2;
    Rgb8PayloadParser rgb_;
    YuvPayloadParser yuv_;
    const char* detail_ = "";
};

}  // namespace qnc
