// QOI Next round 9: unified container QNC1 (research prototype, not frozen).
// 20-byte header + payload + 12-byte tail. See DESIGN.md for the normative notes.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

namespace qnc {

constexpr uint8_t kMagic[4] = {0x51u, 0x4Eu, 0x43u, 0x31u};  // "QNC1"
constexpr uint8_t kVersion = 1u;
constexpr size_t kHeaderBytes = 20u;
constexpr size_t kTailBytes = 12u;
constexpr size_t kOverheadBytes = kHeaderBytes + kTailBytes;
constexpr uint32_t kMaxDimensionHard = 65536u;
constexpr uint64_t kMaxRawBytesHard = 0xFFFFFFFFull;

// Layout enumerates the base sample layout only; alpha presence is flag bit 0.
enum Layout : uint8_t {
    LAYOUT_RGB24 = 0,  // packed R,G,B; with alpha: R,G,B,A (RGBA32)
    LAYOUT_I420 = 1,   // planar Y, U, V; with alpha: Y, U, V, A (YUVA420P)
};

// Payload syntax profiles carried by flags bits 1..3.
enum SyntaxId : uint8_t {
    SYNTAX_RGB8_V1 = 0,   // QNRG v1 group-of-8 syntax, RGB24 only, alpha=0
    SYNTAX_YUV8_V1 = 1,   // QNY8 v1 GH16 syntax, I420 only, alpha=0
    SYNTAX_YUV9_V2 = 2,   // QNY9 v2 GH16-extended syntax, I420 only, alpha=0
    SYNTAX_RGBA9_V1 = 3,  // QNA9 v1 RGBA32 (alpha=1, layout RGB24), 8-pixel groups
    SYNTAX_YUVA9_V1 = 4,  // QNA9 v1 YUVA420P (alpha=1, layout I420), 4 planar GH16
    SYNTAX_ALPHA_RESERVED = 5,  // 5..7 reserved (rejected)
};

constexpr uint16_t kFlagAlpha = 0x0001u;
constexpr int kSyntaxShift = 1;
constexpr uint16_t kSyntaxMask = 0x000Eu;   // bits 1..3
constexpr uint16_t kFlagShortTail = 0x0010u;  // YUV9 feature mirror: SHORT_TAIL_GH
constexpr uint16_t kFlagTag14 = 0x0020u;      // YUV9 feature mirror: TAG14_TRUNCATED_RICE
constexpr uint16_t kFlagRowCopy = 0x0040u;    // YUV9 feature mirror: ROW_COPY
constexpr uint16_t kFeatureMask = 0x0070u;
constexpr uint16_t kKnownFlagsMask = 0x007Fu;  // bits 7..15 reserved: must be zero

// Unified status codes. Profile-specific grammar failures are folded into
// ERR_GRAMMAR; the optional detail string keeps the legacy name for diagnosis.
enum Status : int {
    OK = 0,
    NEED_MORE = 1,
    ERR_ARG = 2,
    ERR_CAPACITY = 3,
    ERR_IO = 4,
    ERR_MAGIC = 5,
    ERR_LEGACY = 6,
    ERR_VERSION = 7,
    ERR_LAYOUT = 8,
    ERR_FLAGS = 9,
    ERR_DIMENSIONS = 10,
    ERR_LIMIT = 11,
    ERR_HEADER_CRC = 12,
    ERR_CRC = 13,
    ERR_TRUNCATED = 14,
    ERR_TRAILING = 15,
    ERR_PADDING = 16,
    ERR_OVERFLOW = 17,
    ERR_BITS = 18,
    ERR_RUN = 19,
    ERR_PREFIX = 20,
    ERR_QOI_CODE = 21,
    ERR_GRAMMAR = 22,
    ERR_UNSUPPORTED = 23,
};

inline const char* status_name(int s) {
    switch (s) {
        case OK: return "OK";
        case NEED_MORE: return "NEED_MORE";
        case ERR_ARG: return "ERR_ARG";
        case ERR_CAPACITY: return "ERR_CAPACITY";
        case ERR_IO: return "ERR_IO";
        case ERR_MAGIC: return "ERR_MAGIC";
        case ERR_LEGACY: return "ERR_LEGACY";
        case ERR_VERSION: return "ERR_VERSION";
        case ERR_LAYOUT: return "ERR_LAYOUT";
        case ERR_FLAGS: return "ERR_FLAGS";
        case ERR_DIMENSIONS: return "ERR_DIMENSIONS";
        case ERR_LIMIT: return "ERR_LIMIT";
        case ERR_HEADER_CRC: return "ERR_HEADER_CRC";
        case ERR_CRC: return "ERR_CRC";
        case ERR_TRUNCATED: return "ERR_TRUNCATED";
        case ERR_TRAILING: return "ERR_TRAILING";
        case ERR_PADDING: return "ERR_PADDING";
        case ERR_OVERFLOW: return "ERR_OVERFLOW";
        case ERR_BITS: return "ERR_BITS";
        case ERR_RUN: return "ERR_RUN";
        case ERR_PREFIX: return "ERR_PREFIX";
        case ERR_QOI_CODE: return "ERR_QOI_CODE";
        case ERR_GRAMMAR: return "ERR_GRAMMAR";
        case ERR_UNSUPPORTED: return "ERR_UNSUPPORTED";
        default: return "ERR_UNKNOWN";
    }
}

struct Limits {
    uint32_t max_dimension = kMaxDimensionHard;
    uint64_t max_raw_bytes = 256ull << 20;
};

struct Header {
    uint8_t version = 0;
    uint8_t layout = 0;
    uint16_t flags = 0;
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t header_crc32 = 0;
};

inline uint32_t get32le(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
inline void put32le(uint8_t* p, uint32_t v) {
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}
inline uint64_t get64le(const uint8_t* p) {
    uint64_t v = 0;
    for (int i = 0; i < 8; ++i) v |= (uint64_t)p[i] << (8 * i);
    return v;
}
inline void put64le(uint8_t* p, uint64_t v) {
    for (int i = 0; i < 8; ++i) p[i] = (uint8_t)(v >> (8 * i));
}
inline uint16_t get16le(const uint8_t* p) { return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8)); }
inline void put16le(uint8_t* p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }

// CRC-32/ISO-HDLC: reflected 0xEDB88320, init 0xFFFFFFFF, xorout 0xFFFFFFFF.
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
    const uint32_t* t = crc32_table();
    for (size_t i = 0; i < n; ++i) state = t[(state ^ data[i]) & 0xFFu] ^ (state >> 8);
    return state;
}
inline uint32_t crc32_ieee(const uint8_t* data, size_t n) {
    return crc32_update(0xFFFFFFFFu, data, n) ^ 0xFFFFFFFFu;
}

inline uint8_t syntax_of(uint16_t flags) { return (uint8_t)((flags >> kSyntaxShift) & 7u); }
inline uint16_t make_flags(uint8_t syntax, bool alpha = false, uint8_t features = 0) {
    return (uint16_t)((alpha ? kFlagAlpha : 0) | ((uint16_t)(syntax & 7u) << kSyntaxShift) |
                      ((uint16_t)features & kFeatureMask));
}
inline uint16_t yuv9_features_from_legacy(uint8_t old_flags) {
    uint16_t f = 0;
    if (old_flags & 1u) f |= kFlagShortTail;
    if (old_flags & 2u) f |= kFlagTag14;
    if (old_flags & 4u) f |= kFlagRowCopy;
    return f;
}
inline uint8_t yuv9_features_to_legacy(uint16_t flags) {
    uint8_t f = 0;
    if (flags & kFlagShortTail) f |= 1u;
    if (flags & kFlagTag14) f |= 2u;
    if (flags & kFlagRowCopy) f |= 4u;
    return f;
}

inline bool is_legacy_magic(const uint8_t* p) {
    // QNRG (round 8 RGB), QNY8 (round 8 YUV), QNY9 (round 9 YUV), QNXT (round 6 canonical).
    static const uint8_t kOld[5][4] = {
        {0x51u, 0x4Eu, 0x52u, 0x47u}, {0x51u, 0x4Eu, 0x59u, 0x38u},
        {0x51u, 0x4Eu, 0x59u, 0x39u}, {0x51u, 0x4Eu, 0x58u, 0x54u},
        {0x51u, 0x4Eu, 0x41u, 0x39u}};  // QNA9 alpha9
    for (int i = 0; i < 5; ++i)
        if (std::memcmp(p, kOld[i], 4) == 0) return true;
    return false;
}

// Validate the syntactic layout/flags combination. No alpha-capable syntax is
// accepted in this revision; alpha=1 is therefore rejected (never ignored).
inline Status validate_layout_flags(uint8_t layout, uint16_t flags) {
    if (layout != LAYOUT_RGB24 && layout != LAYOUT_I420) return ERR_LAYOUT;
    if (flags & (uint16_t)~kKnownFlagsMask) return ERR_FLAGS;
    const uint8_t syn = syntax_of(flags);
    const bool alpha = (flags & kFlagAlpha) != 0;
    if (alpha) {
        if (flags & kFeatureMask) return ERR_FLAGS;
        if (layout == LAYOUT_RGB24 && syn == SYNTAX_RGBA9_V1) return OK;
        if (layout == LAYOUT_I420 && syn == SYNTAX_YUVA9_V1) return OK;
        return ERR_FLAGS;
    }
    if (syn == SYNTAX_RGBA9_V1 || syn == SYNTAX_YUVA9_V1) return ERR_FLAGS;
    if (layout == LAYOUT_RGB24) {
        if (syn != SYNTAX_RGB8_V1) return ERR_FLAGS;
        if (flags & kFeatureMask) return ERR_FLAGS;
        return OK;
    }
    if (syn == SYNTAX_YUV8_V1) {
        if (flags & kFeatureMask) return ERR_FLAGS;
        return OK;
    }
    if (syn == SYNTAX_YUV9_V2) return OK;
    return ERR_FLAGS;
}

// Derived raw byte count in the canonical scan order (see DESIGN.md).
inline bool raw_bytes_for(uint8_t layout, uint16_t flags, uint32_t width, uint32_t height,
                          uint64_t* out) {
    const uint64_t w = width, h = height;
    const bool alpha = (flags & kFlagAlpha) != 0;
    uint64_t raw = 0;
    if (layout == LAYOUT_RGB24) {
        raw = w * h * (alpha ? 4u : 3u);
    } else if (layout == LAYOUT_I420) {
        const uint64_t cw = (w + 1) / 2, ch = (h + 1) / 2;
        raw = w * h + 2 * cw * ch;
        if (alpha) raw += w * h;  // full-resolution A plane appended after V
    } else {
        return false;
    }
    *out = raw;
    return true;
}

// Encode a QNC1 header after applying the same syntactic checks as parse_header.
inline Status write_header(uint8_t out[kHeaderBytes], uint8_t layout, uint16_t flags,
                           uint32_t width, uint32_t height, const Limits& limits = Limits()) {
    Status st = validate_layout_flags(layout, flags);
    if (st != OK) return st;
    if (width == 0 || height == 0) return ERR_DIMENSIONS;
    if (width > limits.max_dimension || height > limits.max_dimension) return ERR_LIMIT;
    uint64_t raw = 0;
    if (!raw_bytes_for(layout, flags, width, height, &raw)) return ERR_LAYOUT;
    if (raw > limits.max_raw_bytes || raw > kMaxRawBytesHard) return ERR_LIMIT;
    std::memcpy(out, kMagic, 4);
    out[4] = kVersion;
    out[5] = layout;
    put16le(out + 6, flags);
    put32le(out + 8, width);
    put32le(out + 12, height);
    put32le(out + 16, crc32_ieee(out, 16));
    return OK;
}

// Parse and validate a 20-byte header. Order: magic -> version -> layout ->
// flags -> header CRC -> dimensions -> limits. Callers may reject earlier while
// streaming bytes (see qnc_stream.hpp) using the same prefix checks.
inline Status parse_header(const uint8_t* h, Header* out, const Limits& limits = Limits()) {
    if (h == nullptr) return ERR_ARG;
    if (std::memcmp(h, kMagic, 4) != 0) return is_legacy_magic(h) ? ERR_LEGACY : ERR_MAGIC;
    if (h[4] != kVersion) return ERR_VERSION;
    const uint8_t layout = h[5];
    if (layout != LAYOUT_RGB24 && layout != LAYOUT_I420) return ERR_LAYOUT;
    const uint16_t flags = get16le(h + 6);
    Status st = validate_layout_flags(layout, flags);
    if (st != OK) return st;
    const uint32_t stored_crc = get32le(h + 16);
    if (crc32_ieee(h, 16) != stored_crc) return ERR_HEADER_CRC;
    const uint32_t w = get32le(h + 8), ht = get32le(h + 12);
    if (w == 0 || ht == 0) return ERR_DIMENSIONS;
    if (w > limits.max_dimension || ht > limits.max_dimension) return ERR_LIMIT;
    uint64_t raw = 0;
    if (!raw_bytes_for(layout, flags, w, ht, &raw)) return ERR_LAYOUT;
    if (raw > limits.max_raw_bytes || raw > kMaxRawBytesHard) return ERR_LIMIT;
    if (out) {
        out->version = h[4];
        out->layout = layout;
        out->flags = flags;
        out->width = w;
        out->height = ht;
        out->header_crc32 = stored_crc;
    }
    return OK;
}

struct Tail {
    uint64_t payload_bits = 0;
    uint32_t crc32 = 0;
};
inline Tail read_tail(const uint8_t* p) {
    Tail t;
    t.payload_bits = get64le(p);
    t.crc32 = get32le(p + 8);
    return t;
}

// Build a complete QNC1 stream from an already-built payload. Used by adapters.
inline Status wrap_payload(uint8_t layout, uint16_t flags, uint32_t width, uint32_t height,
                           const uint8_t* payload, uint64_t payload_bits,
                           std::vector<uint8_t>* out, const Limits& limits = Limits()) {
    if (out == nullptr) return ERR_ARG;
    uint8_t hdr[kHeaderBytes];
    Status st = write_header(hdr, layout, flags, width, height, limits);
    if (st != OK) return st;
    if (payload_bits > (uint64_t)-1 - 7u) return ERR_OVERFLOW;
    const uint64_t payload_bytes = (payload_bits + 7u) / 8u;
    if (payload_bytes > (uint64_t)(size_t)-1 - kOverheadBytes) return ERR_OVERFLOW;
    if (payload_bits != 0 && payload == nullptr) return ERR_ARG;
    const size_t total = (size_t)(kOverheadBytes + payload_bytes);
    out->resize(total);
    std::memcpy(out->data(), hdr, kHeaderBytes);
    if (payload_bytes) std::memcpy(out->data() + kHeaderBytes, payload, (size_t)payload_bytes);
    uint8_t* tail = out->data() + kHeaderBytes + payload_bytes;
    put64le(tail, payload_bits);
    // The tail CRC covers every byte before its own final 4 bytes.
    put32le(tail + 8, crc32_ieee(out->data(), total - 4));
    return OK;
}

}  // namespace qnc
