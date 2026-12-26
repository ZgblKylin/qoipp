// QOI Next round 9 alpha9: shared QNA9 experimental container constants and helpers.
// EXPERIMENT ONLY - not the QOI Next final container and not QOI/QOY compatible.
//
// QNA9 v1 container (32 B fixed overhead):
//   20 B header: magic "QNA9", version 1, layout (0=RGBA32 packed, 1=YUVA420P planar),
//                flags (bit0 = ALPHA, required for both alpha9 layouts), header_bytes=20,
//                width u32 LE, height u32 LE, header_crc32 over bytes 0..15.
//   payload: LSB-first bit stream defined by the layout-specific codec.
//   12 B tail: payload_bits u64 LE, payload_crc32 over the payload bytes
//              (including the final partial byte's zero padding).
// No byte after the tail is allowed.  No pre-scan / no backfill: header is written
// first, payload is appended, tail is written at finish.
#ifndef QN_QNA9_COMMON_HPP
#define QN_QNA9_COMMON_HPP

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace qna9 {

static const uint32_t kHeaderBytes = 20u;
static const uint32_t kTailBytes = 12u;
static const uint32_t kOverheadBytes = kHeaderBytes + kTailBytes;
static const uint8_t kVersion = 1u;
static const uint32_t kMaxDimension = 1u << 24;
static const uint8_t kMagic[4] = {0x51u, 0x4Eu, 0x41u, 0x39u};  // ASCII "QNA9"
static const uint32_t kCopyUpBudget = 49152u;
static const uint32_t kRunMaxGroups = 256u;

enum Layout : uint8_t { LAYOUT_RGBA32 = 0, LAYOUT_YUVA420P = 1 };
static const uint8_t FLAG_ALPHA = 0x01u;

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
    ERR_PREFIX = 17,
    ERR_RUN = 18,
    ERR_QOI_CODE = 19,
    ERR_IO = 20,
    ERR_NESTED = 21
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
        case ERR_NESTED: return "ERR_NESTED";
        default: return "ERR_UNKNOWN";
    }
}

// Standard CRC-32/ISO-HDLC (zlib.crc32 value): reflected poly 0xEDB88320.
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
    p[0] = (uint8_t)(v & 0xFFu); p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu); p[3] = (uint8_t)((v >> 24) & 0xFFu);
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

// Build the 20-byte QNA9 header (layout + ALPHA flag fixed for the two alpha9 profiles).
inline void put_qna9_header(uint8_t* out, uint8_t layout, uint32_t width, uint32_t height) {
    std::memset(out, 0, kHeaderBytes);
    out[0] = kMagic[0]; out[1] = kMagic[1]; out[2] = kMagic[2]; out[3] = kMagic[3];
    out[4] = kVersion;
    out[5] = layout;
    out[6] = FLAG_ALPHA;
    out[7] = (uint8_t)kHeaderBytes;
    put32le(out + 8, width);
    put32le(out + 12, height);
    put32le(out + 16, crc32_ieee(out, 16));
}

struct Sink {
    void* ctx;
    bool (*write)(void* ctx, const uint8_t* data, size_t len);
};

}  // namespace qna9

#endif  // QN_QNA9_COMMON_HPP
