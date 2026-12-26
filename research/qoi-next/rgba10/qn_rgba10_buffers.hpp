// Convenience buffer APIs for the RGBA10 (QNA9 v2 RGBA32) codec.
#ifndef QN_RGBA10_BUFFERS_HPP
#define QN_RGBA10_BUFFERS_HPP

#include "qn_rgba10.hpp"

#include <vector>

namespace qna10 {

inline bool vector_sink_write(void* ctx, const uint8_t* data, size_t len) {
    std::vector<uint8_t>* v = static_cast<std::vector<uint8_t>*>(ctx);
    v->insert(v->end(), data, data + len);
    return true;
}

inline Status encode_rgba10_buffer(const uint8_t* raw, size_t raw_len, uint32_t width, uint32_t height,
                                   std::vector<uint8_t>& out, RgbaStats* stats_out = nullptr) {
    out.clear();
    uint64_t need = 0;
    if (!raw || !raw_bytes_for_rgba10(width, height, &need)) return ERR_ARG;
    if (raw_len != (size_t)need) return ERR_RAW_SIZE;
    out.reserve((size_t)encode_bound_rgba10(width, height));
    Sink sink{&out, &vector_sink_write};
    Encoder enc;
    Status st = enc.begin(sink, width, height);
    if (st != OK) return st;
    for (uint32_t y = 0; y < height; ++y) {
        const uint8_t* p = raw + (size_t)y * (size_t)width * 4u;
        st = enc.push_row(p, (size_t)width * 4u);
        if (st != OK) return st;
    }
    st = enc.finish();
    if (st != OK) return st;
    if (stats_out) *stats_out = enc.stats();
    return OK;
}

inline Status decode_rgba10_alloc(const uint8_t* stream, size_t stream_len, std::vector<uint8_t>& raw,
                                   uint32_t* width_out = nullptr, uint32_t* height_out = nullptr,
                                   RgbaStats* stats_out = nullptr) {
    raw.clear();
    size_t raw_len = 0;
    Status st = decode_rgba10(stream, stream_len, nullptr, 0, &raw_len, nullptr);
    if (st != ERR_CAPACITY && st != OK) return st;
    raw.assign(raw_len, 0u);
    st = decode_rgba10(stream, stream_len, raw.data(), raw.size(), &raw_len, stats_out);
    if (st == OK) {
        if (width_out) *width_out = get32le(stream + 8);
        if (height_out) *height_out = get32le(stream + 12);
    }
    return st;
}

}  // namespace qna10

#endif  // QN_RGBA10_BUFFERS_HPP
