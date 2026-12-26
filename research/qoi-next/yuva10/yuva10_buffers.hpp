// Convenience buffer APIs for the QNA9 v2 / YUVA10 codec (used by CLI, tests, compare).
#ifndef QN_YUVA10_BUFFERS_HPP
#define QN_YUVA10_BUFFERS_HPP

#include "qn_yuva10.hpp"

#include <vector>

namespace qna9v2 {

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

inline Status encode_yuva10_buffer(const uint8_t* raw, size_t raw_len, uint32_t width, uint32_t height,
                                   std::vector<uint8_t>& out, YuvaStats* stats_out = nullptr) {
    out.clear();
    uint64_t need = 0;
    if (!raw || !raw_bytes_for_yuva10(width, height, &need)) return ERR_ARG;
    if (raw_len != (size_t)need) return ERR_RAW_SIZE;
    BufferRowSource src(raw, raw_len);
    VectorByteSink sink;
    const Status st = encodeYuva10(width, height, src, sink, stats_out);
    if (st != OK) return st;
    if (src.pos != raw_len) return ERR_RAW_SIZE;
    out.swap(sink.data);
    return OK;
}

inline Status decode_yuva10_alloc(const uint8_t* stream, size_t stream_len, std::vector<uint8_t>& raw,
                                  uint32_t* width_out = nullptr, uint32_t* height_out = nullptr,
                                  YuvaStats* stats_out = nullptr) {
    raw.clear();
    size_t raw_len = 0;
    Status st = decodeYuva10(stream, stream_len, nullptr, 0, &raw_len, nullptr);
    if (st != ERR_CAPACITY && st != OK) return st;
    raw.assign(raw_len, 0u);
    st = decodeYuva10(stream, stream_len, raw.data(), raw.size(), &raw_len, stats_out);
    if (st == OK) {
        if (width_out) *width_out = get32le(stream + 8);
        if (height_out) *height_out = get32le(stream + 12);
    }
    return st;
}

}  // namespace qna9v2

#endif  // QN_YUVA10_BUFFERS_HPP
