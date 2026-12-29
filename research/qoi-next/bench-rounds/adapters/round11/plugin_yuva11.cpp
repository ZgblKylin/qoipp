/* bench-rounds adapter for research/qoi-next/yuva11/qn_yuva11.hpp (yuva11).
 * QNC2 YUVA420P only; syntax=2 -> layoutflags 0x15 (ROW RUN + gap8).
 * C++17 scalar. encode: MemoryRowSource over whole raw image -> encodeYuva ->
 * std::vector copied to a malloc'd plugin buffer. decode: qnc2::parseHeader
 * checked against expected dims/flags, then qnc2::decode into malloc'd buffer. */
#include "bench_plugin.h"
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>
#include "qn_yuva11.hpp"

namespace {
const uint32_t kMaxDim = 65536u;
size_t raw_bytes_yuva(uint32_t w, uint32_t h) {
    if (w == 0u || h == 0u || w > kMaxDim || h > kMaxDim) return 0u;
    const uint64_t cw = ((uint64_t)w + 1u) / 2u;
    const uint64_t ch = ((uint64_t)h + 1u) / 2u;
    return (size_t)(2ull * (uint64_t)w * (uint64_t)h + 2ull * cw * ch);
}
} /* namespace */

extern "C" int qnb_mask(void) {
    return (1 << QNB_FMT_YUVA420P) | (1 << (QNB_FMT_YUVA420P + 4));
}
extern "C" const char *qnb_name(void) { return "yuva11"; }
extern "C" const char *qnb_info(void) {
    return "research/qoi-next/yuva11/qn_yuva11.hpp; QNC2 YUVA420P only; syntax=2 (layoutflags 0x15, ROW RUN+gap8); qnc2::MemoryRowSource whole-image; encode vector->malloc copy; decode direct into malloc; C++17 scalar";
}

extern "C" int qnb_encode(const uint8_t *raw, size_t raw_size, uint32_t w, uint32_t h, int fmt,
                          void **out, size_t *out_size) {
    if (!raw || !out || !out_size || fmt != QNB_FMT_YUVA420P) return 2;
    const size_t need = raw_bytes_yuva(w, h);
    if (!need || raw_size != need) return 3;
    qnc2::MemoryRowSource src(raw, raw_size);
    std::vector<uint8_t> vec;
    qnc2::Status s = qnc2::encodeYuva(src, w, h, 2, vec, nullptr);
    if (s != qnc2::OK || vec.empty()) return s == qnc2::OK ? 4 : 100 + (int)s;
    uint8_t *p = (uint8_t *)std::malloc(vec.size());
    if (!p) return 5;
    std::memcpy(p, vec.data(), vec.size());
    *out = p;
    *out_size = vec.size();
    return 0;
}

extern "C" int qnb_decode(const uint8_t *stream, size_t stream_size, uint32_t w, uint32_t h, int fmt,
                          void **out, size_t *out_size) {
    if (!stream || !out || !out_size || fmt != QNB_FMT_YUVA420P) return 2;
    const size_t need = raw_bytes_yuva(w, h);
    if (!need) return 3;
    qnc2::Header hdr;
    qnc2::Status ps = qnc2::parseHeader(stream, stream_size, &hdr);
    if (ps != qnc2::OK) return 100 + (int)ps;
    if (hdr.layoutflags != 0x15u) return 4;
    if (hdr.width != w || hdr.height != h) return 5;
    if (hdr.raw_bytes != (uint64_t)need) return 6;
    uint8_t *p = (uint8_t *)std::malloc(need);
    if (!p) return 7;
    size_t raw_len = 0;
    qnc2::Status s = qnc2::decode(stream, stream_size, p, need, &raw_len);
    if (s != qnc2::OK || raw_len != need) {
        std::free(p);
        return s == qnc2::OK ? 8 : 100 + (int)s;
    }
    *out = p;
    *out_size = need;
    return 0;
}

extern "C" void qnb_free(void *p) { std::free(p); }
