#ifndef QN_RGBA11_HPP
#define QN_RGBA11_HPP
// QOI Next round 11 RGBA11: QNC2 RGBA32 payload with an optional second
// zero-initialised direct-mapped colour table for complete-RGBA references.
//
// EXPERIMENT ONLY. Scalar reference. Authoritative bit-exact definition:
// research/qoi-next/rgba11/FORMAT.md. QNC2 container shell is unchanged from
// research/qoi-next/container10/FORMAT.md.
//
// Profiles (QNC2 layoutflags; LAYOUT=0 packed RGBA32, ALPHA=1):
//   0x04  RGBA10 historical baseline, no second table (DECODER ONLY in this
//         round's candidate; the encoder can also regenerate it for regression)
//   0x1C  second direct table b=6  (64 slots,  INDEX2 cost 10 bits)
//   0x24  second direct table b=8  (256 slots, INDEX2 cost 12 bits)
//   0x2C  second direct table b=10 (1024 slots,INDEX2 cost 14 bits)
// The flag -> b mapping is fixed; the SYNTAX field never guesses b.
//
// The new payload is the RGBA10 payload with one extra pixel-word spelling.
// t2[0..2^b-1] is zero-initialised; bucket_b(v)=((uint32)v*2654435761u)>>(32-b)
// for v=R<<24|G<<16|B<<8|A. For a changed pixel v!=prev the encoder first picks
// the old best word, then replaces it with INDEX2 only when t2[bucket_b(v)]==v
// and 4+b is strictly smaller. INDEX2 is the 8-bit value 0xE0|(idx&15) followed
// by b-4 bits (idx>>4), total 4+b bits. color[64], hint[64], prev and the
// 17-bit REF17 precedence are unchanged from RGBA10. t2 is updated only after
// the lookup, for every changed pixel, on every mode (GW8/RUN/COPY_UP/MASK/
// short tail). The decoder checks idx==bucket_b(v) for every INDEX2 reference;
// an untouched non-zero slot reads zero and fails (bucket_b(0)==0), while the
// initial zero slot for v==0 and idx==0 is a legal hit.
//
// All indices in this file are zero-based. LSB-first bit order throughout.
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <vector>
#include <algorithm>
#include <utility>

namespace qnc2rgba11 {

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

static const uint8_t kMagic[4] = {'Q', 'N', 'C', '2'};
static const uint32_t kMaxDim = 65536u;
static const uint64_t kMaxRaw = 0xFFFFFFFFull;
static const uint32_t kCopyUpBudget = 49152u;
static const uint32_t kRunMaxGroups = 256u;

enum Profile : int {
    PROFILE_AUTO = -1,
    PROFILE_BASELINE = 0x04,
    PROFILE_B6 = 0x1C,
    PROFILE_B8 = 0x24,
    PROFILE_B10 = 0x2C
};

inline int index_bits_for_profile(Profile p) {
    switch (p) {
    case PROFILE_BASELINE: return 0;
    case PROFILE_B6: return 6;
    case PROFILE_B8: return 8;
    case PROFILE_B10: return 10;
    default: return -1;
    }
}
inline int index_bits_for_flags(uint8_t f) {
    switch (f) {
    case 0x04u: return 0;
    case 0x1Cu: return 6;
    case 0x24u: return 8;
    case 0x2Cu: return 10;
    default: return -1;
    }
}
inline uint8_t flags_for_profile(Profile p) {
    const int b = index_bits_for_profile(p);
    if (b == 0) return 0x04u;
    if (b == 6) return 0x1Cu;
    if (b == 8) return 0x24u;
    if (b == 10) return 0x2Cu;
    return 0xFFu;
}
inline Profile profile_for_flags(uint8_t f) {
    const int b = index_bits_for_flags(f);
    if (b == 0) return PROFILE_BASELINE;
    if (b == 6) return PROFILE_B6;
    if (b == 8) return PROFILE_B8;
    if (b == 10) return PROFILE_B10;
    return PROFILE_AUTO;
}
// Legal QNC2 layoutflags of other (non-RGBA) profiles are not implemented by
// this RGBA codec and are reported as ERR_UNSUPPORTED. 0x00 RGB24, 0x01 I420,
// 0x05 YUVA baseline and 0x0D YUVA ROWRUN are historical; 0x15 is the round-11
// YUVA ROWRUN+gap8 candidate assigned by the lead (not decoded here).
inline bool isKnownNonRgbaFlags(uint8_t f) {
    return f == 0x00u || f == 0x01u || f == 0x05u || f == 0x0Du || f == 0x15u;
}
inline bool isLegacyMagic(const uint8_t* p) {
    static const char* names[] = {"QNC1", "QNRG", "QNRY", "QNY8", "QNY9", "QNA9", "QNXT"};
    for (const char* m : names) if (std::memcmp(p, m, 4u) == 0) return true;
    return false;
}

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
inline uint32_t get32le(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
inline void put32le(uint8_t* p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFFu); p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu); p[3] = (uint8_t)((v >> 24) & 0xFFu);
}
inline void appendUleb(std::vector<uint8_t>& out, uint32_t v) {
    do {
        uint8_t b = (uint8_t)(v & 0x7Fu);
        v >>= 7;
        if (v) b |= 0x80u;
        out.push_back(b);
    } while (v != 0u);
}
// Returns NEED_MORE when more bytes are required; one-shot callers map it to
// ERR_TRUNCATED. Mirrors container10's ULEB rules: at most 3 bytes, no overlong
// terminal zero group, value <= limit.
inline Status readUleb(const uint8_t* p, size_t avail, uint32_t limit, uint32_t& out, size_t& used) {
    uint64_t val = 0;
    used = 0;
    for (size_t i = 0; i < 3; ++i) {
        if (i >= avail) return NEED_MORE;
        uint8_t b = p[i];
        val |= (uint64_t)(b & 0x7Fu) << (7u * i);
        ++used;
        if ((b & 0x80u) == 0) {
            if (i > 0 && b == 0) return ERR_GRAMMAR;
            if (val > limit) return ERR_LIMIT;
            out = (uint32_t)val;
            return OK;
        }
    }
    return ERR_LIMIT;
}

inline uint32_t pack_rgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    return ((uint32_t)r << 24) | ((uint32_t)g << 16) | ((uint32_t)b << 8) | (uint32_t)a;
}
inline int qoi_slot(uint32_t v) {
    const int r = (int)((v >> 24) & 255u), g = (int)((v >> 16) & 255u);
    const int b = (int)((v >> 8) & 255u), a = (int)(v & 255u);
    return (3 * r + 5 * g + 7 * b + 11 * a) & 63;
}
inline int rgb_key(uint8_t r, uint8_t g, uint8_t b) {
    return (3 * (int)r + 5 * (int)g + 7 * (int)b) & 63;
}
// The second direct-mapped table index: multiply v by 2654435761 mod 2^32,
// then take the top b bits. b is one of 6, 8, 10.
inline uint32_t bucket_b(uint32_t v, int b) {
    const uint32_t prod = (uint32_t)(v * 2654435761u);
    return prod >> (32 - b);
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

struct Stats {
    uint32_t header_bytes;
    uint64_t payload_bits, payload_bytes, pad_bits, total_bytes;
    uint64_t groups, gw8_groups, run_groups, mask_groups, copy_up_groups, flat_groups, run_codes;
    uint64_t changed_pixels, raw_tail_pixels;
    uint64_t qoi_index, qoi_index2, qoi_diff, qoi_luma, qoi_rgb, qoi_rgba, qoi_ref17;
    uint64_t gw8_bits, run_bits, mask_bits, copy_up_bits, tail_bits;
    void reset() { std::memset(this, 0, sizeof(*this)); }
};

inline bool stats_modes_equal(const Stats& a, const Stats& b) {
    return a.groups == b.groups && a.gw8_groups == b.gw8_groups && a.run_groups == b.run_groups &&
           a.mask_groups == b.mask_groups && a.copy_up_groups == b.copy_up_groups &&
           a.flat_groups == b.flat_groups && a.run_codes == b.run_codes &&
           a.changed_pixels == b.changed_pixels && a.raw_tail_pixels == b.raw_tail_pixels &&
           a.qoi_index == b.qoi_index && a.qoi_index2 == b.qoi_index2 &&
           a.qoi_diff == b.qoi_diff && a.qoi_luma == b.qoi_luma && a.qoi_rgb == b.qoi_rgb &&
           a.qoi_rgba == b.qoi_rgba && a.qoi_ref17 == b.qoi_ref17;
}

enum QoiKind : uint8_t {
    QK_INDEX = 0, QK_DIFF = 1, QK_LUMA = 2, QK_RGB = 3,
    QK_RGBA = 4, QK_REF = 5, QK_INDEX2 = 6
};

struct Pick {
    uint8_t kind;       // QoiKind
    uint8_t bits;       // bits consumed by this pixel word (8/10/12/14/16/17/32/40)
    uint8_t len;        // bytes[] entries for INDEX/DIFF/LUMA/RGB/RGBA
    uint8_t rgbkey;     // (3R+5G+7B)&63
    uint8_t slot;       // qoi_slot(v), old color table slot updated after this pixel
    uint8_t ref_slot;   // old color slot when kind==QK_REF
    uint8_t ref_a;      // new alpha when kind==QK_REF
    uint8_t bytes[5];   // serialized bytes for non-REF/non-INDEX2 words
    uint16_t index2;    // secondary table index when kind==QK_INDEX2
};

// Pure pixel-word selection; does NOT mutate color/hint/table/prev. The caller
// passes the pre-pixel state. allow_ref17=false is only for the optional no17
// ablation encoder policy, never a new profile or a decoder behaviour.
inline void pick_qoi_rgba11(uint8_t r, uint8_t g, uint8_t bl, uint8_t ad, uint32_t prev,
                            const uint32_t color[64], const uint8_t hint[64],
                            const uint32_t* table, int index_bits, bool allow_ref17,
                            Pick* out) {
    std::memset(out, 0, sizeof(*out));
    const uint32_t v = pack_rgba(r, g, bl, ad);
    const int slot = qoi_slot(v);
    const int key = rgb_key(r, g, bl);
    out->rgbkey = (uint8_t)key;
    out->slot = (uint8_t)slot;
    const int pr = (int)((prev >> 24) & 255u);
    const int pg = (int)((prev >> 16) & 255u);
    const int pb = (int)((prev >> 8) & 255u);
    const int pa = (int)(prev & 255u);
    if (color[slot] == v) {
        out->kind = QK_INDEX;
        out->len = 1;
        out->bits = 8;
        out->bytes[0] = (uint8_t)slot;
        return;
    }
    if ((int)ad != pa) {
        bool ref = false;
        if (allow_ref17) {
            const int h = (int)hint[key];
            const uint32_t want_rgb = ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)bl;
            if (((color[h] >> 8) & 0x00FFFFFFu) == want_rgb) {
                out->kind = QK_REF;
                out->len = 0;
                out->bits = 17;
                out->ref_slot = (uint8_t)h;
                out->ref_a = ad;
                ref = true;
            }
        }
        if (!ref) {
            out->kind = QK_RGBA;
            out->len = 5;
            out->bits = 40;
            out->bytes[0] = 0xFFu;
            out->bytes[1] = r; out->bytes[2] = g; out->bytes[3] = bl; out->bytes[4] = ad;
        }
    } else {
        const int dr = (int)(int8_t)(uint8_t)((int)r - pr);
        const int dg = (int)(int8_t)(uint8_t)((int)g - pg);
        const int db = (int)(int8_t)(uint8_t)((int)bl - pb);
        const int drdg = (int)(int8_t)(uint8_t)((int)dr - (int)dg);
        const int dbdg = (int)(int8_t)(uint8_t)((int)db - (int)dg);
        if (dr >= -2 && dr <= 1 && dg >= -2 && dg <= 1 && db >= -2 && db <= 1) {
            out->kind = QK_DIFF;
            out->len = 1;
            out->bits = 8;
            out->bytes[0] = (uint8_t)(0x40u | ((uint32_t)(dr + 2) << 4) |
                                       ((uint32_t)(dg + 2) << 2) | (uint32_t)(db + 2));
        } else if (dg >= -32 && dg < 32 && drdg >= -8 && drdg < 8 && dbdg >= -8 && dbdg < 8) {
            out->kind = QK_LUMA;
            out->len = 2;
            out->bits = 16;
            out->bytes[0] = (uint8_t)(0x80u | (uint32_t)(dg + 32));
            out->bytes[1] = (uint8_t)(((uint32_t)(drdg + 8) << 4) | (uint32_t)(dbdg + 8));
        } else {
            out->kind = QK_RGB;
            out->len = 4;
            out->bits = 32;
            out->bytes[0] = 0xFEu;
            out->bytes[1] = r; out->bytes[2] = g; out->bytes[3] = bl;
        }
    }
    // New second-table candidate: pre-write full RGBA equality, strictly shorter.
    if (index_bits > 0) {
        const uint32_t idx = bucket_b(v, index_bits);
        if (table[idx] == v && (uint32_t)(4 + index_bits) < (uint32_t)out->bits) {
            out->kind = QK_INDEX2;
            out->bits = (uint8_t)(4 + index_bits);
            out->len = 0;
            out->ref_slot = 0;
            out->ref_a = 0;
            out->index2 = (uint16_t)idx;
        }
    }
}

inline void note_pick_stats(Stats& s, const Pick& p) {
    switch (p.kind) {
    case QK_INDEX: ++s.qoi_index; break;
    case QK_INDEX2: ++s.qoi_index2; break;
    case QK_DIFF: ++s.qoi_diff; break;
    case QK_LUMA: ++s.qoi_luma; break;
    case QK_RGB: ++s.qoi_rgb; break;
    case QK_RGBA: ++s.qoi_rgba; break;
    case QK_REF: ++s.qoi_ref17; break;
    default: break;
    }
}

// Upper bound on a QNC2 RGBA11 stream: 64-bit ULEB max header 11 B + 4 B CRC +
// payload <= 2*raw + 64 B. 2*raw + 128 B is therefore always sufficient.
inline uint64_t encode_bound_rgba11(uint32_t width, uint32_t height) {
    return 2ull * (uint64_t)width * (uint64_t)height * 4ull + 128ull;
}

class Encoder {
public:
    Encoder() : allow_ref17_(true) {}

    Status begin(Profile profile, uint32_t width, uint32_t height) {
        return begin_ex(profile, width, height, true);
    }
    Status begin_ex(Profile profile, uint32_t width, uint32_t height, bool allow_ref17) {
        const int b = index_bits_for_profile(profile);
        if (b < 0) return fail(ERR_ARG);
        if (width == 0u || height == 0u || width > kMaxDim || height > kMaxDim) return fail(ERR_DIMENSIONS);
        const uint64_t raw = (uint64_t)width * (uint64_t)height * 4u;
        if (raw > kMaxRaw) return fail(ERR_LIMIT);
        b_ = b; profile_ = profile; allow_ref17_ = allow_ref17;
        width_ = width; height_ = height; row_bytes_ = width * 4u;
        started_ = true; finished_ = false; err_ = OK;
        out_.clear();
        out_.reserve((size_t)std::min<uint64_t>(raw + 1024u, (uint64_t)64u * 1024u * 1024u));
        out_.insert(out_.end(), kMagic, kMagic + 4);
        out_.push_back(flags_for_profile(profile));
        appendUleb(out_, width);
        appendUleb(out_, height);
        header_bytes_ = (uint32_t)out_.size();
        acc_ = 0; nbits_ = 0; payload_bits_ = 0;
        for (int i = 0; i < 64; ++i) color_[i] = 0u;
        for (int i = 0; i < 64; ++i) hint_[i] = 0u;
        for (int i = 0; i < 1024; ++i) table_[i] = 0u;
        prev_ = 0x000000FFu;
        left_r_ = left_g_ = left_b_ = left_a_ = 0u;
        y_ = 0u; run_pending_ = 0u;
        std::memset(history_, 0, sizeof(history_));
        stats_.reset();
        stats_.header_bytes = header_bytes_;
        return OK;
    }

    // row_bytes must equal width*4.  The caller may reuse/free row after return.
    Status push_row(const uint8_t* row, size_t row_bytes) {
        if (err_ != OK) return err_;
        if (!started_ || finished_ || y_ >= height_) return fail(ERR_ARG);
        if (row == nullptr) return fail(ERR_ARG);
        if (row_bytes != (size_t)row_bytes_) return fail(ERR_ARG);
        left_r_ = left_g_ = left_b_ = left_a_ = 0u;
        uint32_t x = 0;
        for (; x + 8u <= width_; x += 8u) {
            uint8_t zr[8], zg[8], zb[8], za[8];
            Pick qp[8];
            uint32_t a = 0, bb = 0, c = 0, d = 0;
            uint32_t pxbits = 0, mask = 0;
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
                a |= zr[k]; bb |= zg[k]; c |= zb[k]; d |= za[k];
                left_r_ = vr; left_g_ = vg; left_b_ = vb; left_a_ = va;
                if (v == prev_) continue;
                mask |= (1u << k);
                ++changes;
                Pick pk;
                pick_qoi_rgba11(r, g, bl, al, prev_, color_, hint_, table_, b_, allow_ref17_, &pk);
                qp[k] = pk;
                pxbits += (uint32_t)pk.bits;
                color_[pk.slot] = v;
                prev_ = v;
                hint_[pk.rgbkey] = pk.slot;
                if (b_ > 0) table_[bucket_b(v, b_)] = v;
                ++stats_.changed_pixels;
            }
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
            const bool equal_up = (y_ > 0u && row_bytes_ <= kCopyUpBudget &&
                                   std::memcmp(row + (size_t)x * 4u, history_ + (size_t)x * 4u, 32u) == 0);
            const int wr = zigzag_width(a), wg = zigzag_width(bb), wb = zigzag_width(c), wa = zigzag_width(d);
            const uint32_t cost_gw = 13u + 8u * (uint32_t)(wr + wg + wb + wa);
            const uint32_t cost_mask = 11u + pxbits;
            if (equal_up) {
                putBits(0x7u, 3);
                stats_.copy_up_bits += 3u;
                ++stats_.copy_up_groups;
            } else if (cost_gw <= cost_mask) {
                putBits(0u, 1);
                putBits(width_code(wr), 3);
                putBits(width_code(wg), 3);
                putBits(width_code(wb), 3);
                putBits(width_code(wa), 3);
                for (int k = 0; k < 8; ++k) {
                    if (wr) putBits((uint32_t)zr[k], wr);
                    if (wg) putBits((uint32_t)zg[k], wg);
                    if (wb) putBits((uint32_t)zb[k], wb);
                    if (wa) putBits((uint32_t)za[k], wa);
                }
                stats_.gw8_bits += cost_gw;
                ++stats_.gw8_groups;
            } else {
                putBits(0x3u, 3);
                putBits(mask, 8);
                for (int k = 0; k < 8; ++k) {
                    if (!((mask >> k) & 1u)) continue;
                    const Pick& pk = qp[k];
                    writePick(pk);
                    note_pick_stats(stats_, pk);
                }
                stats_.mask_bits += cost_mask;
                ++stats_.mask_groups;
            }
            if (err_ != OK) return err_;
        }
        {
            const Status st = flush_run();
            if (st != OK) return st;
        }
        for (; x < width_; ++x) {
            const uint8_t* p = row + (size_t)x * 4u;
            const uint32_t v = pack_rgba(p[0], p[1], p[2], p[3]);
            ++stats_.raw_tail_pixels;
            if (v == prev_) {
                putBits(1u, 1);
                stats_.tail_bits += 1u;
                if (err_ != OK) return err_;
                continue;
            }
            putBits(0u, 1);
            Pick pk;
            pick_qoi_rgba11(p[0], p[1], p[2], p[3], prev_, color_, hint_, table_, b_, allow_ref17_, &pk);
            writePick(pk);
            note_pick_stats(stats_, pk);
            color_[pk.slot] = v;
            prev_ = v;
            hint_[pk.rgbkey] = pk.slot;
            if (b_ > 0) table_[bucket_b(v, b_)] = v;
            ++stats_.changed_pixels;
            stats_.tail_bits += 1u + (uint32_t)pk.bits;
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
            out_.push_back((uint8_t)(acc_ & 0xFFu));
            acc_ = 0; nbits_ = 0;
        }
        stats_.payload_bits = payload_bits_;
        stats_.payload_bytes = (uint64_t)out_.size() - header_bytes_;
        stats_.pad_bits = stats_.payload_bytes * 8u - payload_bits_;
        const uint32_t crc = crc32_ieee(out_.data(), out_.size());
        uint8_t tail[4];
        put32le(tail, crc);
        out_.insert(out_.end(), tail, tail + 4);
        stats_.total_bytes = out_.size();
        finished_ = true;
        return OK;
    }

    const std::vector<uint8_t>& stream() const { return out_; }
    std::vector<uint8_t> take_stream() { return std::move(out_); }
    const Stats& stats() const { return stats_; }
    bool started() const { return started_; }
    bool finished() const { return finished_; }
    Profile profile() const { return profile_; }
    // Encoder-only introspection for tests: state after the last pushed row.
    uint32_t prev_state() const { return prev_; }
    const uint32_t* color_state() const { return color_; }
    const uint8_t* hint_state() const { return hint_; }
    const uint32_t* second_table_state() const { return table_; }

private:
    Status fail(Status s) { err_ = s; return s; }
    void putBits(uint32_t v, int n) {
        if (n <= 0 || err_ != OK) return;
        const uint64_t mask = (n >= 32) ? 0xFFFFFFFFull : ((1ull << n) - 1ull);
        acc_ |= ((uint64_t)v & mask) << nbits_;
        nbits_ += n;
        payload_bits_ += (uint64_t)n;
        while (nbits_ >= 8) {
            out_.push_back((uint8_t)(acc_ & 0xFFu));
            acc_ >>= 8; nbits_ -= 8;
        }
    }
    void writePick(const Pick& pk) {
        if (pk.kind == QK_INDEX2) {
            putBits(0xE0u | (uint32_t)(pk.index2 & 15u), 8);
            putBits((uint32_t)(pk.index2 >> 4), b_ - 4);
        } else if (pk.kind == QK_REF) {
            putBits(0xC0u | (uint32_t)(pk.ref_slot & 31u), 8);
            putBits((uint32_t)(pk.ref_slot >> 5) & 1u, 1);
            putBits((uint32_t)pk.ref_a, 8);
        } else {
            for (int j = 0; j < (int)pk.len; ++j) putBits((uint32_t)pk.bytes[j], 8);
        }
    }
    Status flush_run() {
        if (err_ != OK) return err_;
        if (run_pending_ == 0u) return OK;
        putBits(0x1u, 2);
        putBits((uint32_t)(run_pending_ - 1u), 8);
        stats_.run_bits += 10u;
        ++stats_.run_codes;
        run_pending_ = 0u;
        return err_;
    }

    std::vector<uint8_t> out_;
    uint64_t acc_ = 0;
    int nbits_ = 0;
    uint64_t payload_bits_ = 0;
    uint32_t header_bytes_ = 0;
    uint32_t width_ = 0, height_ = 0, row_bytes_ = 0;
    int b_ = 0;
    Profile profile_ = PROFILE_BASELINE;
    bool allow_ref17_ = true;
    bool started_ = false, finished_ = false;
    Status err_ = OK;
    uint32_t color_[64];
    uint8_t hint_[64];
    uint32_t table_[1024];
    uint32_t prev_ = 0x000000FFu;
    uint8_t left_r_ = 0, left_g_ = 0, left_b_ = 0, left_a_ = 0;
    uint8_t history_[kCopyUpBudget];
    uint32_t y_ = 0;
    uint32_t run_pending_ = 0;
    Stats stats_;
};

// One-shot encoder from a complete RGBA32 buffer.
inline Status encode_rgba11_ex(const uint8_t* raw, size_t raw_len, uint32_t width, uint32_t height,
                               Profile profile, bool allow_ref17, std::vector<uint8_t>& out,
                               Stats* stats_out = nullptr) {
    out.clear();
    if (profile == PROFILE_AUTO || index_bits_for_profile(profile) < 0) return ERR_ARG;
    if (width == 0u || height == 0u || width > kMaxDim || height > kMaxDim) return ERR_DIMENSIONS;
    const uint64_t need = (uint64_t)width * (uint64_t)height * 4u;
    if (need > kMaxRaw) return ERR_LIMIT;
    if (raw == nullptr || raw_len != (size_t)need) return ERR_ARG;
    Encoder enc;
    Status s = enc.begin_ex(profile, width, height, allow_ref17);
    if (s != OK) return s;
    for (uint32_t y = 0; y < height; ++y) {
        s = enc.push_row(raw + (size_t)y * (size_t)width * 4u, (size_t)width * 4u);
        if (s != OK) return s;
    }
    s = enc.finish();
    if (s != OK) return s;
    out = enc.take_stream();
    if (stats_out) *stats_out = enc.stats();
    return OK;
}
inline Status encode_rgba11(const uint8_t* raw, size_t raw_len, uint32_t width, uint32_t height,
                            Profile profile, std::vector<uint8_t>& out, Stats* stats_out = nullptr) {
    return encode_rgba11_ex(raw, raw_len, width, height, profile, true, out, stats_out);
}

struct BitReader {
    const uint8_t* data = nullptr;
    uint64_t nbytes = 0;
    uint64_t total_bits = 0;
    uint64_t pos = 0;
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

inline void note_plain_rgba11(uint32_t v, int index_bits, uint32_t color[64], uint32_t table[1024],
                              uint32_t& prev, Stats& stats) {
    if (v == prev) return;
    color[qoi_slot(v)] = v;
    if (index_bits > 0) table[bucket_b(v, index_bits)] = v;
    prev = v;
    ++stats.changed_pixels;
}

// Decode one explicit pixel word (old QOI word, REF17, or new INDEX2).
inline Status decode_pixel_word_rgba11(BitReader& br, int index_bits, uint32_t color[64],
                                       uint32_t table[1024], uint32_t& prev, uint32_t& vout,
                                       Stats& stats) {
    uint32_t raw0 = 0;
    if (!br.read(8, &raw0)) return ERR_TRUNCATED;
    const uint8_t byte = (uint8_t)raw0;
    const uint32_t oldprev = prev;
    uint32_t v = 0;
    if (index_bits > 0 && (byte & 0xF0u) == 0xE0u) {
        uint32_t hi = 0;
        if (!br.read(index_bits - 4, &hi)) return ERR_TRUNCATED;
        const uint32_t idx = (uint32_t)(byte & 15u) | (hi << 4);
        v = table[idx];
        if (idx != bucket_b(v, index_bits)) return ERR_GRAMMAR;
        color[qoi_slot(v)] = v;
        prev = v;
        if (v != oldprev) table[bucket_b(v, index_bits)] = v;
        ++stats.qoi_index2;
        ++stats.changed_pixels;
        vout = v;
        return OK;
    }
    const uint32_t pv = oldprev;
    const int pr = (int)((pv >> 24) & 255u);
    const int pg = (int)((pv >> 16) & 255u);
    const int pb = (int)((pv >> 8) & 255u);
    const int pa = (int)(pv & 255u);
    const unsigned tag = (unsigned)(byte >> 6);
    if (tag == 0u) {
        const int slot = (int)(byte & 63u);
        v = color[slot];
        ++stats.qoi_index;
    } else if (tag == 1u) {
        const int r = (pr + ((int)((byte >> 4) & 3u) - 2)) & 255;
        const int g = (pg + ((int)((byte >> 2) & 3u) - 2)) & 255;
        const int b = (pb + ((int)(byte & 3u) - 2)) & 255;
        v = pack_rgba((uint8_t)r, (uint8_t)g, (uint8_t)b, (uint8_t)pa);
        ++stats.qoi_diff;
    } else if (tag == 2u) {
        uint32_t raw1 = 0;
        if (!br.read(8, &raw1)) return ERR_TRUNCATED;
        const uint8_t byte1 = (uint8_t)raw1;
        const int dg = (int)(byte & 63u) - 32;
        const int dr = dg + (int)((byte1 >> 4) & 15u) - 8;
        const int db = dg + (int)(byte1 & 15u) - 8;
        v = pack_rgba((uint8_t)(pr + dr), (uint8_t)(pg + dg), (uint8_t)(pb + db), (uint8_t)pa);
        ++stats.qoi_luma;
    } else {
        if ((byte & 0xE0u) == 0xC0u) {
            uint32_t hi = 0, aa = 0;
            if (!br.read(1, &hi) || !br.read(8, &aa)) return ERR_TRUNCATED;
            const int slot = (int)(byte & 31u) | ((int)(hi & 1u) << 5);
            const uint32_t base = color[slot];
            v = pack_rgba((uint8_t)(base >> 24), (uint8_t)(base >> 16),
                          (uint8_t)(base >> 8), (uint8_t)aa);
            ++stats.qoi_ref17;
        } else if (byte == 0xFEu) {
            uint32_t rr = 0, gg = 0, bb = 0;
            if (!br.read(8, &rr) || !br.read(8, &gg) || !br.read(8, &bb)) return ERR_TRUNCATED;
            v = pack_rgba((uint8_t)rr, (uint8_t)gg, (uint8_t)bb, (uint8_t)pa);
            ++stats.qoi_rgb;
        } else if (byte == 0xFFu) {
            uint32_t rr = 0, gg = 0, bb = 0, aa = 0;
            if (!br.read(8, &rr) || !br.read(8, &gg) || !br.read(8, &bb) || !br.read(8, &aa))
                return ERR_TRUNCATED;
            v = pack_rgba((uint8_t)rr, (uint8_t)gg, (uint8_t)bb, (uint8_t)aa);
            ++stats.qoi_rgba;
        } else {
            return ERR_GRAMMAR;
        }
    }
    // Old QOI words always assign color/prev (RGBA10 semantics). The second table
    // is maintained only for v!=prev, matching the encoder's skip of unchanged pixels.
    color[qoi_slot(v)] = v;
    prev = v;
    if (index_bits > 0 && v != oldprev) table[bucket_b(v, index_bits)] = v;
    ++stats.changed_pixels;
    vout = v;
    return OK;
}

// Validate and decode one complete QNC2 RGBA11 / baseline RGBA10 stream.
// expect==PROFILE_AUTO accepts 0x04/0x1C/0x24/0x2C and selects syntax strictly
// from the flags; an explicit expect requires the exact layoutflags (mismatch
// -> ERR_FLAGS) so a new-profile decoder never reinterprets the old profile.
inline Status decode_rgba11(const uint8_t* stream, size_t len, uint8_t* raw, size_t raw_cap,
                            size_t* raw_len_out = nullptr, Profile expect = PROFILE_AUTO,
                            Stats* stats_out = nullptr) {
    if (raw_len_out) *raw_len_out = 0;
    if (stream == nullptr) return ERR_ARG;
    if (expect != PROFILE_AUTO && index_bits_for_profile(expect) < 0) return ERR_ARG;
    if (len < 4u) return ERR_TRUNCATED;
    if (isLegacyMagic(stream)) return ERR_LEGACY;
    if (std::memcmp(stream, kMagic, 4u) != 0) return ERR_MAGIC;
    if (len < 5u) return ERR_TRUNCATED;
    const uint8_t flags = stream[4];
    const int b = index_bits_for_flags(flags);
    if (b < 0) {
        if (isKnownNonRgbaFlags(flags)) return ERR_UNSUPPORTED;
        return ERR_FLAGS;
    }
    if (expect != PROFILE_AUTO && flags != flags_for_profile(expect)) return ERR_FLAGS;
    size_t off = 5u, used = 0;
    uint32_t w = 0, h = 0;
    Status s = readUleb(stream + off, len - off, kMaxDim, w, used);
    if (s == NEED_MORE) return ERR_TRUNCATED;
    if (s != OK) return s;
    off += used;
    s = readUleb(stream + off, len - off, kMaxDim, h, used);
    if (s == NEED_MORE) return ERR_TRUNCATED;
    if (s != OK) return s;
    off += used;
    if (w == 0u || h == 0u) return ERR_DIMENSIONS;
    const uint64_t raw_bytes = (uint64_t)w * (uint64_t)h * 4u;
    if (raw_bytes > kMaxRaw) return ERR_LIMIT;
    const uint32_t header_bytes = (uint32_t)off;
    if (raw_len_out) *raw_len_out = (size_t)raw_bytes;
    if (len < (size_t)header_bytes + 4u) return ERR_TRUNCATED;
    if (raw == nullptr || raw_cap < (size_t)raw_bytes) return ERR_CAPACITY;
    const size_t payload_len = len - (size_t)header_bytes - 4u;
    BitReader br;
    br.data = stream + header_bytes;
    br.nbytes = payload_len;
    br.total_bits = (uint64_t)payload_len * 8u;
    br.pos = 0;
    uint32_t color[64];
    for (int i = 0; i < 64; ++i) color[i] = 0u;
    uint32_t table[1024];
    for (int i = 0; i < 1024; ++i) table[i] = 0u;
    uint32_t prev = 0x000000FFu;
    Stats st;
    st.reset();
    st.header_bytes = header_bytes;
    const uint32_t row_bytes = w * 4u;
    const bool hist_enabled = row_bytes <= kCopyUpBudget;
    for (uint32_t y = 0; y < h; ++y) {
        uint8_t lr = 0, lg = 0, lb = 0, la = 0;
        const size_t row_off = (size_t)y * (size_t)row_bytes;
        uint32_t x = 0;
        while (x + 8u <= w) {
            uint32_t bit0 = 0;
            if (!br.read(1, &bit0)) return ERR_TRUNCATED;
            if (bit0 == 0u) {
                uint32_t cr = 0, cg = 0, cb = 0, ca = 0;
                if (!br.read(3, &cr) || !br.read(3, &cg) || !br.read(3, &cb) || !br.read(3, &ca))
                    return ERR_TRUNCATED;
                const int wr = width_from_code(cr), wg = width_from_code(cg);
                const int wb = width_from_code(cb), wa = width_from_code(ca);
                for (int k = 0; k < 8; ++k) {
                    uint32_t v0 = 0, v1 = 0, v2 = 0, v3 = 0;
                    if (wr && !br.read(wr, &v0)) return ERR_TRUNCATED;
                    if (wg && !br.read(wg, &v1)) return ERR_TRUNCATED;
                    if (wb && !br.read(wb, &v2)) return ERR_TRUNCATED;
                    if (wa && !br.read(wa, &v3)) return ERR_TRUNCATED;
                    const int tr = (lr + (int)unzigzag8((uint8_t)v0)) & 255;
                    const int tg = (lg + (int)unzigzag8((uint8_t)v1)) & 255;
                    const int tb = (lb + (int)unzigzag8((uint8_t)v2)) & 255;
                    const int ta = (la + (int)unzigzag8((uint8_t)v3)) & 255;
                    lr = (uint8_t)tr; lg = (uint8_t)tg; lb = (uint8_t)tb; la = (uint8_t)ta;
                    const uint8_t r = (uint8_t)((tr + tg) & 255);
                    const uint8_t g = (uint8_t)tg;
                    const uint8_t bl = (uint8_t)((tb + tg) & 255);
                    const uint8_t al = (uint8_t)ta;
                    const uint32_t v = pack_rgba(r, g, bl, al);
                    uint8_t* o = raw + row_off + (size_t)(x + (uint32_t)k) * 4u;
                    o[0] = r; o[1] = g; o[2] = bl; o[3] = al;
                    note_plain_rgba11(v, b, color, table, prev, st);
                }
                ++st.groups;
                ++st.gw8_groups;
                x += 8u;
            } else {
                uint32_t bit1 = 0;
                if (!br.read(1, &bit1)) return ERR_TRUNCATED;
                if (bit1 == 0u) {
                    uint32_t cm1 = 0;
                    if (!br.read(8, &cm1)) return ERR_TRUNCATED;
                    const uint32_t n = cm1 + 1u;
                    const uint32_t full_remaining = w / 8u - x / 8u;
                    if (n > full_remaining) return ERR_RUN;
                    for (uint32_t i = 0; i < n; ++i) {
                        for (uint32_t k = 0; k < 8u; ++k) {
                            uint8_t* o = raw + row_off + (size_t)(x + k) * 4u;
                            o[0] = (uint8_t)(prev >> 24); o[1] = (uint8_t)(prev >> 16);
                            o[2] = (uint8_t)(prev >> 8); o[3] = (uint8_t)prev;
                        }
                        x += 8u;
                    }
                    st.groups += n;
                    st.flat_groups += n;
                    st.run_groups += n;
                    ++st.run_codes;
                } else {
                    uint32_t bit2 = 0;
                    if (!br.read(1, &bit2)) return ERR_TRUNCATED;
                    if (bit2 == 0u) {
                        uint32_t mask = 0;
                        if (!br.read(8, &mask)) return ERR_TRUNCATED;
                        for (int k = 0; k < 8; ++k) {
                            uint32_t v = prev;
                            if ((mask >> k) & 1u) {
                                const Status ds = decode_pixel_word_rgba11(br, b, color, table, prev, v, st);
                                if (ds != OK) return ds;
                            }
                            uint8_t* o = raw + row_off + (size_t)(x + (uint32_t)k) * 4u;
                            o[0] = (uint8_t)(v >> 24); o[1] = (uint8_t)(v >> 16);
                            o[2] = (uint8_t)(v >> 8); o[3] = (uint8_t)v;
                        }
                        ++st.groups;
                        ++st.mask_groups;
                        x += 8u;
                    } else {
                        if (y == 0u || !hist_enabled) return ERR_PREFIX;
                        uint8_t* dst = raw + row_off + (size_t)x * 4u;
                        std::memcpy(dst, dst - row_bytes, 32u);
                        for (int k = 0; k < 8; ++k) {
                            const uint8_t* p = dst + (size_t)k * 4u;
                            const uint32_t v = pack_rgba(p[0], p[1], p[2], p[3]);
                            note_plain_rgba11(v, b, color, table, prev, st);
                        }
                        ++st.groups;
                        ++st.copy_up_groups;
                        x += 8u;
                    }
                }
            }
            const uint8_t* last = raw + row_off + (size_t)(x - 1u) * 4u;
            lr = (uint8_t)(last[0] - last[1]);
            lg = last[1];
            lb = (uint8_t)(last[2] - last[1]);
            la = last[3];
        }
        for (; x < w; ++x) {
            uint32_t same = 0;
            if (!br.read(1, &same)) return ERR_TRUNCATED;
            uint32_t v = prev;
            if (same == 0u) {
                const Status ds = decode_pixel_word_rgba11(br, b, color, table, prev, v, st);
                if (ds != OK) return ds;
            }
            uint8_t* o = raw + row_off + (size_t)x * 4u;
            o[0] = (uint8_t)(v >> 24); o[1] = (uint8_t)(v >> 16);
            o[2] = (uint8_t)(v >> 8); o[3] = (uint8_t)v;
            ++st.raw_tail_pixels;
        }
    }
    const uint64_t consumed = br.pos;
    const uint64_t payload_bytes = (consumed + 7u) / 8u;
    if (payload_bytes != (uint64_t)payload_len) {
        return payload_bytes < (uint64_t)payload_len ? ERR_TRAILING : ERR_TRUNCATED;
    }
    if ((consumed & 7u) != 0u) {
        const uint8_t last = stream[header_bytes + payload_len - 1u];
        if ((uint8_t)(last >> (consumed & 7u)) != 0u) return ERR_PADDING;
    }
    if (crc32_ieee(stream, len - 4u) != get32le(stream + len - 4u)) return ERR_CRC;
    st.payload_bits = consumed;
    st.payload_bytes = payload_bytes;
    st.pad_bits = payload_bytes * 8u - consumed;
    st.total_bytes = len;
    if (stats_out) *stats_out = st;
    return OK;
}

// Capacity-friendly wrapper for a std::vector output (clears raw first).
inline Status decode_rgba11_alloc(const uint8_t* stream, size_t len, std::vector<uint8_t>& raw,
                                  uint32_t* width_out = nullptr, uint32_t* height_out = nullptr,
                                  Profile expect = PROFILE_AUTO, Stats* stats_out = nullptr) {
    raw.clear();
    size_t raw_len = 0;
    Status st = decode_rgba11(stream, len, nullptr, 0, &raw_len, expect, nullptr);
    if (st != ERR_CAPACITY && st != OK) return st;
    raw.assign(raw_len, 0u);
    st = decode_rgba11(stream, len, raw.data(), raw.size(), &raw_len, expect, stats_out);
    if (st == OK) {
        if (width_out || height_out) {
            size_t off = 5u, used = 0; uint32_t w = 0, h = 0;
            if (readUleb(stream + off, len - off, kMaxDim, w, used) == OK) {
                off += used;
                if (readUleb(stream + off, len - off, kMaxDim, h, used) == OK) {
                    if (width_out) *width_out = w;
                    if (height_out) *height_out = h;
                }
            }
        }
    }
    return st;
}

}  // namespace qnc2rgba11
#endif  // QN_RGBA11_HPP
