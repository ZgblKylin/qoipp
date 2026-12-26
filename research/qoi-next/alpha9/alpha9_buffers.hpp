// Convenience buffer APIs for the QNA9 alpha9 codecs (used by CLI, tests, compare).
#ifndef QN_ALPHA9_BUFFERS_HPP
#define QN_ALPHA9_BUFFERS_HPP

#include "qn_rgba9.hpp"
#include "qn_yuva9.hpp"

#include <vector>

namespace qna9 {

inline bool vector_sink_write(void* ctx, const uint8_t* data, size_t len) {
    std::vector<uint8_t>* v = static_cast<std::vector<uint8_t>*>(ctx);
    v->insert(v->end(), data, data + len);
    return true;
}

inline Status encode_rgba9_buffer(const uint8_t* raw, size_t raw_len, uint32_t width, uint32_t height,
                                  std::vector<uint8_t>& out, RgbaStats* stats_out = nullptr) {
    out.clear();
    uint64_t need = 0;
    if (!raw || !raw_bytes_for_rgba9(width, height, &need)) return ERR_ARG;
    if (raw_len != (size_t)need) return ERR_RAW_SIZE;
    out.reserve((size_t)encode_bound_rgba9(width, height));
    uint8_t* p = nullptr;
    Sink sink{&out, &vector_sink_write};
    Encoder enc;
    Status st = enc.begin(sink, width, height);
    if (st != OK) return st;
    for (uint32_t y = 0; y < height; ++y) {
        p = const_cast<uint8_t*>(raw) + (size_t)y * (size_t)width * 4u;
        st = enc.push_row(p, (size_t)width * 4u);
        if (st != OK) return st;
    }
    st = enc.finish();
    if (st != OK) return st;
    if (stats_out) *stats_out = enc.stats();
    return OK;
}

inline Status decode_rgba9_alloc(const uint8_t* stream, size_t stream_len, std::vector<uint8_t>& raw,
                                 uint32_t* width_out = nullptr, uint32_t* height_out = nullptr,
                                 RgbaStats* stats_out = nullptr) {
    raw.clear();
    size_t raw_len = 0;
    Status st = decode_rgba9(stream, stream_len, nullptr, 0, &raw_len, nullptr);
    if (st != ERR_CAPACITY && st != OK) return st;
    raw.assign(raw_len, 0u);
    st = decode_rgba9(stream, stream_len, raw.data(), raw.size(), &raw_len, stats_out);
    if (st == OK) {
        if (width_out) *width_out = get32le(stream + 8);
        if (height_out) *height_out = get32le(stream + 12);
    }
    return st;
}

struct BufferRowSource : RowSource {
    const uint8_t* raw = nullptr;
    size_t size = 0;
    size_t pos = 0;
    BufferRowSource(const uint8_t* r, size_t n) : raw(r), size(n), pos(0) {}
    bool read(uint8_t* dst, size_t len) override {
        if (pos + len > size) return false;
        std::memcpy(dst, raw + pos, len);
        pos += len;
        return true;
    }
};

struct VectorByteSink : ByteSink {
    std::vector<uint8_t> data;
    bool write(const uint8_t* p, size_t n) override {
        data.insert(data.end(), p, p + n);
        return true;
    }
};

inline Status encode_yuva9_buffer(const uint8_t* raw, size_t raw_len, uint32_t width, uint32_t height,
                                  std::vector<uint8_t>& out, YuvaStats* stats_out = nullptr) {
    out.clear();
    uint64_t need = 0;
    if (!raw || !raw_bytes_for_yuva9(width, height, &need)) return ERR_ARG;
    if (raw_len != (size_t)need) return ERR_RAW_SIZE;
    BufferRowSource src(raw, raw_len);
    VectorByteSink sink;
    const Status st = encodeYuva9(width, height, src, sink, stats_out);
    if (st != OK) return st;
    if (src.pos != raw_len) return ERR_RAW_SIZE;
    out.swap(sink.data);
    return OK;
}

inline Status decode_yuva9_alloc(const uint8_t* stream, size_t stream_len, std::vector<uint8_t>& raw,
                                 uint32_t* width_out = nullptr, uint32_t* height_out = nullptr,
                                 YuvaStats* stats_out = nullptr) {
    raw.clear();
    size_t raw_len = 0;
    Status st = decodeYuva9(stream, stream_len, nullptr, 0, &raw_len, nullptr);
    if (st != ERR_CAPACITY && st != OK) return st;
    raw.assign(raw_len, 0u);
    st = decodeYuva9(stream, stream_len, raw.data(), raw.size(), &raw_len, stats_out);
    if (st == OK) {
        if (width_out) *width_out = get32le(stream + 8);
        if (height_out) *height_out = get32le(stream + 12);
    }
    return st;
}

}  // namespace qna9

#endif  // QN_ALPHA9_BUFFERS_HPP
