// Explicit legacy stream migration into QNC1. The payload bitstream is copied
// byte-for-byte; only magic/header/tail framing and CRC coverage change.
// Unified decoders reject legacy magic with ERR_LEGACY; no guessing decode.
#pragma once

#include "qnc_container.hpp"

namespace qnc {

inline Status migrate_qnrg_v1(const uint8_t* s, size_t n, std::vector<uint8_t>* out,
                              const Limits& limits = Limits()) {
    if (s == nullptr || out == nullptr) return ERR_ARG;
    if (n < 4) return ERR_TRUNCATED;
    if (std::memcmp(s, "QNRG", 4) != 0) return ERR_MAGIC;
    if (n < kHeaderBytes) return ERR_TRUNCATED;
    if (s[4] != 1) return ERR_VERSION;
    if (s[7] != kHeaderBytes) return ERR_FLAGS;  // old header_bytes field
    if (crc32_ieee(s, 16) != get32le(s + 16)) return ERR_HEADER_CRC;
    if (s[5] != 0) return ERR_LAYOUT;
    if (s[6] != 1) return ERR_FLAGS;
    const uint32_t w = get32le(s + 8), h = get32le(s + 12);
    if (w == 0 || h == 0) return ERR_DIMENSIONS;
    if (n < kHeaderBytes + kTailBytes) return ERR_TRUNCATED;
    const uint64_t bits = get64le(s + n - kTailBytes);
    if (bits > (uint64_t)-1 - 7u) return ERR_OVERFLOW;
    const uint64_t bytes = (bits + 7u) / 8u;
    if (bytes > (uint64_t)(size_t)-1 - kOverheadBytes) return ERR_OVERFLOW;
    const uint64_t expected = kOverheadBytes + bytes;
    if ((uint64_t)n < expected) return ERR_TRUNCATED;
    if ((uint64_t)n > expected) return ERR_TRAILING;
    const uint8_t* payload = s + kHeaderBytes;
    if (crc32_ieee(payload, (size_t)bytes) != get32le(s + n - 4)) return ERR_CRC;
    if ((bits & 7u) != 0 && bytes > 0) {
        if ((uint8_t)(payload[bytes - 1] >> (bits & 7u)) != 0) return ERR_PADDING;
    }
    if (w > limits.max_dimension || h > limits.max_dimension) return ERR_LIMIT;
    uint64_t raw = 0;
    if (!raw_bytes_for(LAYOUT_RGB24, 0, w, h, &raw)) return ERR_LAYOUT;
    if (raw > limits.max_raw_bytes || raw > kMaxRawBytesHard) return ERR_LIMIT;
    return wrap_payload(LAYOUT_RGB24, make_flags(SYNTAX_RGB8_V1), w, h, payload, bits, out, limits);
}

inline Status migrate_qny8_v1(const uint8_t* s, size_t n, std::vector<uint8_t>* out,
                              const Limits& limits = Limits()) {
    if (s == nullptr || out == nullptr) return ERR_ARG;
    if (n < 4) return ERR_TRUNCATED;
    if (std::memcmp(s, "QNY8", 4) != 0) return ERR_MAGIC;
    if (n < kOverheadBytes) return ERR_TRUNCATED;
    if (n > kMaxRawBytesHard) return ERR_LIMIT;  // legacy u32 total_bytes field
    if (s[4] != 1) return ERR_VERSION;
    if (s[5] != 0) return ERR_LAYOUT;
    const uint8_t old_flags = s[6];
    if (old_flags != 0) return ERR_FLAGS;
    if (s[7] != 0) return ERR_FLAGS;
    const uint32_t w = get32le(s + 8), h = get32le(s + 12);
    if (w == 0 || h == 0) return ERR_DIMENSIONS;
    uint64_t raw = 0;
    if (!raw_bytes_for(LAYOUT_I420, 0, w, h, &raw)) return ERR_LAYOUT;
    if ((uint64_t)get32le(s + 16) != raw) return ERR_DIMENSIONS;  // raw_size_mismatch in legacy
    if (w > limits.max_dimension || h > limits.max_dimension) return ERR_LIMIT;
    if (raw > limits.max_raw_bytes || raw > kMaxRawBytesHard) return ERR_LIMIT;
    const uint8_t* tail = s + n - kTailBytes;
    const uint32_t bits = get32le(tail);
    const uint32_t old_total = get32le(tail + 4);
    const uint32_t old_crc = get32le(tail + 8);
    if ((uint64_t)old_total != (uint64_t)n) return ERR_TRUNCATED;
    if (kHeaderBytes + ((uint64_t)bits + 7u) / 8u + kTailBytes != (uint64_t)n)
        return ERR_TRUNCATED;
    if (crc32_ieee(s, n - 4) != old_crc) return ERR_CRC;
    const uint64_t bytes = ((uint64_t)bits + 7u) / 8u;
    const uint8_t* payload = s + kHeaderBytes;
    if ((bits & 7u) != 0 && (payload[bytes - 1] >> (bits & 7u)) != 0) return ERR_PADDING;
    return wrap_payload(LAYOUT_I420, make_flags(SYNTAX_YUV8_V1), w, h, payload, bits, out, limits);
}

inline Status migrate_qny9_v2(const uint8_t* s, size_t n, std::vector<uint8_t>* out,
                              const Limits& limits = Limits()) {
    if (s == nullptr || out == nullptr) return ERR_ARG;
    if (n < 4) return ERR_TRUNCATED;
    if (std::memcmp(s, "QNY9", 4) != 0) return ERR_MAGIC;
    if (n < kOverheadBytes) return ERR_TRUNCATED;
    if (n > kMaxRawBytesHard) return ERR_LIMIT;
    if (s[4] != 2) return ERR_VERSION;
    if (s[5] != 0) return ERR_LAYOUT;
    const uint8_t old_flags = s[6];
    if (old_flags & (uint8_t)~7u) return ERR_FLAGS;
    if (s[7] != 0) return ERR_FLAGS;
    const uint32_t w = get32le(s + 8), h = get32le(s + 12);
    if (w == 0 || h == 0) return ERR_DIMENSIONS;
    uint64_t raw = 0;
    if (!raw_bytes_for(LAYOUT_I420, 0, w, h, &raw)) return ERR_LAYOUT;
    if ((uint64_t)get32le(s + 16) != raw) return ERR_DIMENSIONS;
    if (w > limits.max_dimension || h > limits.max_dimension) return ERR_LIMIT;
    if (raw > limits.max_raw_bytes || raw > kMaxRawBytesHard) return ERR_LIMIT;
    const uint8_t* tail = s + n - kTailBytes;
    const uint32_t bits = get32le(tail);
    const uint32_t old_total = get32le(tail + 4);
    const uint32_t old_crc = get32le(tail + 8);
    if ((uint64_t)old_total != (uint64_t)n) return ERR_TRUNCATED;
    if (kHeaderBytes + ((uint64_t)bits + 7u) / 8u + kTailBytes != (uint64_t)n)
        return ERR_TRUNCATED;
    if (crc32_ieee(s, n - 4) != old_crc) return ERR_CRC;
    const uint64_t bytes = ((uint64_t)bits + 7u) / 8u;
    const uint8_t* payload = s + kHeaderBytes;
    if ((bits & 7u) != 0 && (payload[bytes - 1] >> (bits & 7u)) != 0) return ERR_PADDING;
    const uint16_t flags = make_flags(SYNTAX_YUV9_V2, false, (uint8_t)yuv9_features_from_legacy(old_flags));
    return wrap_payload(LAYOUT_I420, flags, w, h, payload, bits, out, limits);
}

inline Status migrate_qna9_v1(const uint8_t* s, size_t n, std::vector<uint8_t>* out,
                              const Limits& limits = Limits()) {
    if (s == nullptr || out == nullptr) return ERR_ARG;
    if (n < 4) return ERR_TRUNCATED;
    if (std::memcmp(s, "QNA9", 4) != 0) return ERR_MAGIC;
    if (n < kOverheadBytes) return ERR_TRUNCATED;
    if (n > kMaxRawBytesHard) return ERR_LIMIT;
    if (s[4] != 1) return ERR_VERSION;
    if (s[7] != kHeaderBytes) return ERR_FLAGS;  // old header_bytes field
    if (crc32_ieee(s, 16) != get32le(s + 16)) return ERR_HEADER_CRC;
    if (s[5] != 0 && s[5] != 1) return ERR_LAYOUT;
    if (s[6] != 0x01) return ERR_FLAGS;  // QNA9 fixes ALPHA=1
    const uint32_t w = get32le(s + 8), h = get32le(s + 12);
    if (w == 0 || h == 0) return ERR_DIMENSIONS;
    const uint8_t layout = s[5] == 0 ? (uint8_t)LAYOUT_RGB24 : (uint8_t)LAYOUT_I420;
    uint64_t raw = 0;
    if (!raw_bytes_for(layout, kFlagAlpha, w, h, &raw)) return ERR_LAYOUT;
    if (w > limits.max_dimension || h > limits.max_dimension) return ERR_LIMIT;
    if (raw > limits.max_raw_bytes || raw > kMaxRawBytesHard) return ERR_LIMIT;
    const uint64_t bits = get64le(s + n - kTailBytes);
    if (bits > (uint64_t)-1 - 7u) return ERR_OVERFLOW;
    const uint64_t bytes = (bits + 7u) / 8u;
    if (bytes > (uint64_t)(size_t)-1 - kOverheadBytes) return ERR_OVERFLOW;
    const uint64_t expected = kOverheadBytes + bytes;
    if ((uint64_t)n < expected) return ERR_TRUNCATED;
    if ((uint64_t)n > expected) return ERR_TRAILING;
    const uint8_t* payload = s + kHeaderBytes;
    if (crc32_ieee(payload, (size_t)bytes) != get32le(s + n - 4)) return ERR_CRC;
    if ((bits & 7u) != 0 && bytes > 0) {
        if ((uint8_t)(payload[bytes - 1] >> (bits & 7u)) != 0) return ERR_PADDING;
    }
    const uint8_t syntax = (layout == LAYOUT_RGB24) ? (uint8_t)SYNTAX_RGBA9_V1 : (uint8_t)SYNTAX_YUVA9_V1;
    return wrap_payload(layout, make_flags(syntax, true, 0), w, h, payload, bits, out, limits);
}

}  // namespace qnc
