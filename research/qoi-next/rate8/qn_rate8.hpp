// QOI Next round 7: W8 / GW8 scalar codec (experimental, compression-rate study).
// Bit-exact stream definition: see FORMAT.md in this directory.
#ifndef QN_RATE8_HPP
#define QN_RATE8_HPP

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace qnrate8 {

static const uint32_t kHeaderBytes = 32u;
static const uint8_t kVersion = 1u;
static const uint32_t kMaxDimension = 1u << 24;
static const uint8_t kMagic[4] = {0x51u, 0x4Eu, 0x52u, 0x38u};  // ASCII "QNR8"

enum Layout : uint8_t {
    LAYOUT_RGB24 = 0,
    LAYOUT_I420 = 1,
    LAYOUT_NV12 = 2
};

static const uint8_t FLAG_BLOCK8 = 0x01u;           // W8 block-8 profile (must be 1)
static const uint8_t FLAG_GREEN_TRANSFORM = 0x02u;  // RGB24: (R-G,G,B-G) mod 256, only valid for RGB24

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
    ERR_OVERFLOW = 16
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
        default: return "ERR_UNKNOWN";
    }
}

// Standard CRC-32/ISO-HDLC (the zlib.crc32 value): reflected poly 0xEDB88320,
// init 0xFFFFFFFF, final xor 0xFFFFFFFF.
inline uint32_t crc32_ieee(const uint8_t* data, size_t n) {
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
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < n; ++i) c = table[(c ^ data[i]) & 0xFFu] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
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

// Per-stream accounting returned by encode/decode (all zero on error).
struct Stats {
    uint64_t payload_bits;
    uint64_t payload_bytes;
    uint64_t blocks;
    uint64_t raw_tail_samples;
    uint64_t tag_count[8];
    void reset() {
        payload_bits = 0; payload_bytes = 0; blocks = 0; raw_tail_samples = 0;
        for (int i = 0; i < 8; ++i) tag_count[i] = 0;
    }
};

struct Header {
    uint8_t version;
    uint8_t layout;
    uint8_t flags;
    uint8_t header_bytes;
    uint32_t width;
    uint32_t height;
    uint64_t payload_bits;
    uint32_t payload_crc32;
    uint32_t header_crc32;
};

inline bool raw_size_for(uint8_t layout, uint32_t width, uint32_t height, uint64_t* out) {
    if (layout > LAYOUT_NV12 || width == 0u || height == 0u ||
        width > kMaxDimension || height > kMaxDimension) return false;
    uint64_t p = (uint64_t)width * (uint64_t)height;
    if (layout == LAYOUT_RGB24) {
        *out = p * 3u;
    } else {
        uint64_t cw = ((uint64_t)width + 1u) / 2u;
        uint64_t ch = ((uint64_t)height + 1u) / 2u;
        *out = p + 2u * cw * ch;
    }
    return true;
}

inline uint64_t expected_raw_size(uint8_t layout, uint32_t width, uint32_t height) {
    uint64_t n = 0;
    if (!raw_size_for(layout, width, height, &n)) return 0;
    return n;
}

// Logical plane view. rgb24 channels: base=raw+{0,1,2}, row_stride=w*3, step=3.
// i420: Y raw, U raw+p, V raw+p+cw*ch (step 1).
// nv12: Y raw, U raw+p (step 2), V raw+p+1 (step 2); chroma row stride = 2*cw.
// sub_off != 0 only for the encoder's RGB green transform: sample - sample[sub_off].
struct PlaneView {
    uint8_t* base;
    size_t row_stride;
    size_t step;
    int sub_off;
    uint32_t width;
    uint32_t height;
};

inline void make_planes(uint8_t layout, uint32_t width, uint32_t height, uint8_t* raw,
                        bool green_transform, PlaneView planes[3]) {
    if (layout == LAYOUT_RGB24) {
        size_t stride = (size_t)width * 3u;
        for (int ch = 0; ch < 3; ++ch) {
            planes[ch].base = raw + ch;
            planes[ch].row_stride = stride;
            planes[ch].step = 3u;
            planes[ch].sub_off = 0;
            planes[ch].width = width;
            planes[ch].height = height;
        }
        if (green_transform) { planes[0].sub_off = 1; planes[2].sub_off = -1; }
        return;
    }
    uint64_t p = (uint64_t)width * (uint64_t)height;
    uint32_t cw = (width + 1u) / 2u;
    uint32_t ch = (height + 1u) / 2u;
    planes[0].base = raw; planes[0].row_stride = (size_t)width; planes[0].step = 1u;
    planes[0].sub_off = 0; planes[0].width = width; planes[0].height = height;
    if (layout == LAYOUT_I420) {
        planes[1].base = raw + p; planes[1].row_stride = (size_t)cw; planes[1].step = 1u;
        planes[1].sub_off = 0; planes[1].width = cw; planes[1].height = ch;
        planes[2].base = raw + p + (uint64_t)cw * (uint64_t)ch;
        planes[2].row_stride = (size_t)cw; planes[2].step = 1u;
        planes[2].sub_off = 0; planes[2].width = cw; planes[2].height = ch;
    } else {
        planes[1].base = raw + p; planes[1].row_stride = (size_t)cw * 2u; planes[1].step = 2u;
        planes[1].sub_off = 0; planes[1].width = cw; planes[1].height = ch;
        planes[2].base = raw + p + 1u; planes[2].row_stride = (size_t)cw * 2u; planes[2].step = 2u;
        planes[2].sub_off = 0; planes[2].width = cw; planes[2].height = ch;
    }
}

// 3-bit tag -> bit width. Tag 0 = all-zero residual block (no payload bits);
// tags 1..7 = widths 2..8. The map is a bijection onto {0,2,3,4,5,6,7,8}.
inline int width_for_mask(uint32_t m) {
    return m == 0u ? 0 : (m < 4u ? 2 : (m < 8u ? 3 : (m < 16u ? 4 : (m < 32u ? 5 :
           (m < 64u ? 6 : (m < 128u ? 7 : 8))))));
}
inline uint32_t tag_for_width(int w) { return w == 0 ? 0u : (uint32_t)(w - 1); }
inline int width_from_tag(uint32_t tag) {
    static const uint8_t kWidths[8] = {0u, 2u, 3u, 4u, 5u, 6u, 7u, 8u};
    return (int)kWidths[tag & 7u];
}
inline uint32_t zigzag8(int8_t d) {
    int32_t x = (int32_t)d;
    return (uint32_t)((x << 1) ^ (x >> 31)) & 0xFFu;
}
inline int32_t unzigzag8(uint32_t u) {
    return (int32_t)(u >> 1) ^ -(int32_t)(u & 1u);
}

struct BitWriter {
    uint8_t* out;
    size_t pos;
    uint64_t acc;
    int nbits;
    void put(uint32_t v, int n) {
        uint32_t mask = (n >= 32) ? 0xFFFFFFFFu : ((1u << n) - 1u);
        acc |= (uint64_t)(v & mask) << nbits;
        nbits += n;
        while (nbits >= 8) {
            out[pos++] = (uint8_t)(acc & 0xFFu);
            acc >>= 8;
            nbits -= 8;
        }
    }
    void finish() {
        if (nbits > 0) {
            out[pos++] = (uint8_t)(acc & 0xFFu);
            acc = 0;
            nbits = 0;
        }
    }
};

struct BitReader {
    const uint8_t* p;
    uint64_t pos;
    uint64_t total;
    bool get(int n, uint32_t* v) {
        if (n == 0) { *v = 0; return true; }
        if (pos + (uint64_t)n > total) return false;
        uint64_t b = pos;
        uint32_t x = 0;
        for (int i = 0; i < n; ++i) {
            size_t bit = (size_t)(b + (uint64_t)i);
            x |= (uint32_t)((p[bit >> 3] >> (bit & 7u)) & 1u) << i;
        }
        pos += (uint64_t)n;
        *v = x;
        return true;
    }
};

inline Status encode(uint8_t layout, uint32_t width, uint32_t height, bool green_transform,
                     const uint8_t* raw, size_t raw_len,
                     uint8_t* out, size_t out_cap, size_t* out_len,
                     Stats* stats = nullptr) {
    if (out_len) *out_len = 0;
    if (stats) stats->reset();
    if (layout > LAYOUT_NV12) return ERR_LAYOUT;
    if (width == 0u || height == 0u || width > kMaxDimension || height > kMaxDimension) return ERR_DIMENSIONS;
    if (green_transform && layout != LAYOUT_RGB24) return ERR_FLAGS;
    uint64_t need_raw = 0;
    if (!raw_size_for(layout, width, height, &need_raw)) return ERR_OVERFLOW;
    if (!raw) return ERR_ARG;
    if ((uint64_t)raw_len != need_raw) return ERR_RAW_SIZE;

    PlaneView planes[3];
    make_planes(layout, width, height, const_cast<uint8_t*>(raw), green_transform, planes);

    // Pass 1: exact bit count and tag histogram.
    uint64_t total_bits = 0;
    uint64_t tag_counts[8];
    for (int i = 0; i < 8; ++i) tag_counts[i] = 0;
    uint64_t tail_samples = 0;
    for (int pi = 0; pi < 3; ++pi) {
        const PlaneView& pl = planes[pi];
        for (uint32_t y = 0; y < pl.height; ++y) {
            const uint8_t* row = pl.base + (size_t)y * pl.row_stride;
            int prev = 0;
            uint32_t x = 0;
            for (; x + 8u <= pl.width; x += 8u) {
                uint32_t m = 0;
                for (int k = 0; k < 8; ++k) {
                    size_t off = (size_t)(x + (uint32_t)k) * pl.step;
                    int val = (int)row[off];
                    if (pl.sub_off > 0) val -= (int)row[off + 1];
                    else if (pl.sub_off < 0) val -= (int)row[off - 1];
                    val &= 0xFF;
                    int delta = (int)(int8_t)(uint8_t)(val - prev);
                    prev = val;
                    m |= zigzag8((int8_t)delta);
                }
                int w = width_for_mask(m);
                total_bits += 3u + 8u * (uint32_t)w;
                tag_counts[tag_for_width(w)]++;
            }
            tail_samples += (uint64_t)(pl.width - x);
            total_bits += 8u * (uint64_t)(pl.width - x);
        }
    }

    uint64_t payload_bytes = (total_bits + 7u) / 8u;
    uint64_t need = (uint64_t)kHeaderBytes + payload_bytes;
    if (need > (uint64_t)SIZE_MAX) return ERR_OVERFLOW;
    if (out_len) *out_len = (size_t)need;
    if (out_cap < (size_t)need) return ERR_CAPACITY;
    if (!out) return ERR_ARG;

    std::memset(out, 0, kHeaderBytes);
    out[0] = kMagic[0]; out[1] = kMagic[1]; out[2] = kMagic[2]; out[3] = kMagic[3];
    out[4] = kVersion;
    out[5] = layout;
    out[6] = (uint8_t)(FLAG_BLOCK8 | (green_transform ? FLAG_GREEN_TRANSFORM : 0u));
    out[7] = (uint8_t)kHeaderBytes;
    put32le(out + 8, width);
    put32le(out + 12, height);
    put64le(out + 16, total_bits);

    // Pass 2: emit the payload bitstream (one continuous stream across all rows/planes).
    BitWriter bw;
    bw.out = out + kHeaderBytes;
    bw.pos = 0;
    bw.acc = 0;
    bw.nbits = 0;
    for (int pi = 0; pi < 3; ++pi) {
        const PlaneView& pl = planes[pi];
        for (uint32_t y = 0; y < pl.height; ++y) {
            const uint8_t* row = pl.base + (size_t)y * pl.row_stride;
            int prev = 0;
            uint32_t x = 0;
            for (; x + 8u <= pl.width; x += 8u) {
                uint32_t u[8];
                uint32_t m = 0;
                for (int k = 0; k < 8; ++k) {
                    size_t off = (size_t)(x + (uint32_t)k) * pl.step;
                    int val = (int)row[off];
                    if (pl.sub_off > 0) val -= (int)row[off + 1];
                    else if (pl.sub_off < 0) val -= (int)row[off - 1];
                    val &= 0xFF;
                    int delta = (int)(int8_t)(uint8_t)(val - prev);
                    prev = val;
                    u[k] = zigzag8((int8_t)delta);
                    m |= u[k];
                }
                int w = width_for_mask(m);
                bw.put(tag_for_width(w), 3);
                for (int k = 0; k < 8; ++k) bw.put(u[k], w);
            }
            for (; x < pl.width; ++x) {
                size_t off = (size_t)x * pl.step;
                uint32_t val = (uint32_t)row[off];
                if (pl.sub_off > 0) val = (val - (uint32_t)row[off + 1]) & 0xFFu;
                else if (pl.sub_off < 0) val = (val - (uint32_t)row[off - 1]) & 0xFFu;
                bw.put(val, 8);
            }
        }
    }
    bw.finish();
    if ((uint64_t)bw.pos != payload_bytes) return ERR_BITS;  // internal invariant

    put32le(out + 24, crc32_ieee(out + kHeaderBytes, (size_t)payload_bytes));
    put32le(out + 28, crc32_ieee(out, 28u));
    if (stats) {
        stats->payload_bits = total_bits;
        stats->payload_bytes = payload_bytes;
        stats->raw_tail_samples = tail_samples;
        uint64_t blocks = 0;
        for (int i = 0; i < 8; ++i) { stats->tag_count[i] = tag_counts[i]; blocks += tag_counts[i]; }
        stats->blocks = blocks;
    }
    return OK;
}

inline Status decode(const uint8_t* stream, size_t stream_len,
                     uint8_t* raw, size_t raw_cap, size_t* raw_len,
                     Stats* stats = nullptr, Header* header = nullptr) {
    if (raw_len) *raw_len = 0;
    if (stats) stats->reset();
    if (!stream) return ERR_ARG;
    if (stream_len < 4u) return ERR_TRUNCATED;
    if (stream[0] != kMagic[0] || stream[1] != kMagic[1] || stream[2] != kMagic[2] || stream[3] != kMagic[3])
        return ERR_MAGIC;
    if (stream_len < kHeaderBytes) return ERR_TRUNCATED;
    if (crc32_ieee(stream, 28u) != get32le(stream + 28)) return ERR_HEADER_CRC;
    if (stream[4] != kVersion) return ERR_VERSION;
    if (stream[7] != (uint8_t)kHeaderBytes) return ERR_HEADER_BYTES;
    uint8_t layout = stream[5];
    if (layout > LAYOUT_NV12) return ERR_LAYOUT;
    uint8_t flags = stream[6];
    if ((flags & (uint8_t)~0x03u) != 0u) return ERR_FLAGS;
    if ((flags & FLAG_BLOCK8) == 0u) return ERR_FLAGS;
    if ((flags & FLAG_GREEN_TRANSFORM) && layout != LAYOUT_RGB24) return ERR_FLAGS;
    uint32_t width = get32le(stream + 8);
    uint32_t height = get32le(stream + 12);
    if (width == 0u || height == 0u || width > kMaxDimension || height > kMaxDimension)
        return ERR_DIMENSIONS;
    uint64_t bits = get64le(stream + 16);
    if (bits > (uint64_t)-1 - 7u) return ERR_OVERFLOW;
    uint64_t payload_bytes = (bits + 7u) / 8u;
    if (payload_bytes > (uint64_t)SIZE_MAX - kHeaderBytes) return ERR_OVERFLOW;
    uint64_t need_stream = (uint64_t)kHeaderBytes + payload_bytes;
    if ((uint64_t)stream_len < need_stream) return ERR_TRUNCATED;
    if ((uint64_t)stream_len > need_stream) return ERR_TRAILING;
    if (crc32_ieee(stream + kHeaderBytes, (size_t)payload_bytes) != get32le(stream + 24))
        return ERR_PAYLOAD_CRC;
    if ((bits & 7u) != 0u) {
        uint8_t pad_mask = (uint8_t)(0xFFu << (bits & 7u));
        if ((stream[kHeaderBytes + (size_t)payload_bytes - 1u] & pad_mask) != 0u)
            return ERR_PADDING;
    }
    uint64_t need_raw = 0;
    if (!raw_size_for(layout, width, height, &need_raw)) return ERR_OVERFLOW;
    if (raw_len) *raw_len = (size_t)need_raw;
    // A null/too-small output buffer is a capacity error; callers can query the
    // required raw size by passing raw=nullptr, raw_cap=0.
    if (!raw || (uint64_t)raw_cap < need_raw) return ERR_CAPACITY;

    if (header) {
        header->version = stream[4];
        header->layout = layout;
        header->flags = flags;
        header->header_bytes = stream[7];
        header->width = width;
        header->height = height;
        header->payload_bits = bits;
        header->payload_crc32 = get32le(stream + 24);
        header->header_crc32 = get32le(stream + 28);
    }

    bool green = (flags & FLAG_GREEN_TRANSFORM) != 0u;
    PlaneView planes[3];
    make_planes(layout, width, height, raw, green, planes);
    BitReader br;
    br.p = stream + kHeaderBytes;
    br.pos = 0;
    br.total = bits;
    Stats local;
    local.reset();
    local.payload_bits = bits;
    local.payload_bytes = payload_bytes;
    for (int pi = 0; pi < 3; ++pi) {
        const PlaneView& pl = planes[pi];
        for (uint32_t y = 0; y < pl.height; ++y) {
            uint8_t* row = pl.base + (size_t)y * pl.row_stride;
            int prev = 0;
            uint32_t x = 0;
            for (; x + 8u <= pl.width; x += 8u) {
                uint32_t tag = 0;
                if (!br.get(3, &tag)) return ERR_BITS;
                int w = width_from_tag(tag);
                uint32_t u[8];
                for (int k = 0; k < 8; ++k) { if (!br.get(w, &u[k])) return ERR_BITS; }
                for (int k = 0; k < 8; ++k) {
                    int32_t d = unzigzag8(u[k]);
                    int val = (prev + d) & 0xFF;
                    prev = val;
                    row[(size_t)(x + (uint32_t)k) * pl.step] = (uint8_t)val;
                }
                local.tag_count[tag]++;
                local.blocks++;
            }
            for (; x < pl.width; ++x) {
                uint32_t v = 0;
                if (!br.get(8, &v)) return ERR_BITS;
                row[(size_t)x * pl.step] = (uint8_t)v;
                prev = (int)v;
                local.raw_tail_samples++;
            }
        }
    }
    if (br.pos != bits) return ERR_BITS;
    if (green) {
        size_t p = (size_t)width * (size_t)height;
        for (size_t i = 0; i < p; ++i) {
            uint8_t g = raw[i * 3u + 1u];
            raw[i * 3u] = (uint8_t)(raw[i * 3u] + g);
            raw[i * 3u + 2u] = (uint8_t)(raw[i * 3u + 2u] + g);
        }
    }
    if (stats) *stats = local;
    return OK;
}

}  // namespace qnrate8

#endif  // QN_RATE8_HPP
