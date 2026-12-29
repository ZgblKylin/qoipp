/* bench-rounds adapter for research/qoi-next/rgba11/qn_rgba11.hpp (rgba11).
 * QNC2 RGBA32 only; round-11 formal profile B8 = 0x24 (8-bit second direct
 * table, 256 slots, allow_ref17=true). C++17 scalar reference.
 * encode: encode_rgba11 -> std::vector, copied into a malloc'd plugin buffer.
 * decode: header checked (flags 0x24, dims) then decode_rgba11 directly into
 * a malloc'd raw buffer. qnb_free = free. */
#include "bench_plugin.h"
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>
#include "qn_rgba11.hpp"

namespace {
const uint32_t kMaxDim = 65536u;
size_t raw_bytes_rgba(uint32_t w, uint32_t h) {
    if (w == 0u || h == 0u || w > kMaxDim || h > kMaxDim) return 0u;
    return (size_t)((uint64_t)w * (uint64_t)h * 4u);
}
/* Minimal QNC2 header check: magic, layoutflags, 1..3-byte ULEB width/height. */
bool parse_qnc2_header(const uint8_t* s, size_t n, uint8_t* flags, uint32_t* ow, uint32_t* oh) {
    if (!s || n < 5u) return false;
    if (std::memcmp(s, "QNC2", 4u) != 0) return false;
    *flags = s[4];
    size_t off = 5u;
    uint32_t v[2] = {0u, 0u};
    for (int i = 0; i < 2; ++i) {
        uint64_t val = 0;
        int k = 0;
        for (;;) {
            if (off >= n || k >= 3) return false;
            const uint8_t b = s[off++];
            val |= (uint64_t)(b & 0x7Fu) << (7 * k);
            ++k;
            if ((b & 0x80u) == 0u) {
                if (k > 1 && b == 0u) return false;
                break;
            }
        }
        if (val == 0u || val > kMaxDim) return false;
        v[i] = (uint32_t)val;
    }
    *ow = v[0];
    *oh = v[1];
    return true;
}
} /* namespace */

extern "C" int qnb_mask(void) {
    return (1 << QNB_FMT_RGBA32) | (1 << (QNB_FMT_RGBA32 + 4));
}
extern "C" const char *qnb_name(void) { return "rgba11"; }
extern "C" const char *qnb_info(void) {
    return "research/qoi-next/rgba11/qn_rgba11.hpp; QNC2 RGBA32 only; Profile B8=0x24 (256-slot second direct table, allow_ref17=true); C++17 scalar; encode vector->malloc copy; decode direct into malloc";
}

extern "C" int qnb_encode(const uint8_t *raw, size_t raw_size, uint32_t w, uint32_t h, int fmt,
                          void **out, size_t *out_size) {
    if (!raw || !out || !out_size || fmt != QNB_FMT_RGBA32) return 2;
    const size_t need = raw_bytes_rgba(w, h);
    if (!need || raw_size != need) return 3;
    std::vector<uint8_t> vec;
    qnc2rgba11::Status s = qnc2rgba11::encode_rgba11(raw, raw_size, w, h,
                                                    qnc2rgba11::PROFILE_B8, vec, nullptr);
    if (s != qnc2rgba11::OK || vec.empty()) return s == qnc2rgba11::OK ? 4 : 100 + (int)s;
    uint8_t *p = (uint8_t *)std::malloc(vec.size());
    if (!p) return 5;
    std::memcpy(p, vec.data(), vec.size());
    *out = p;
    *out_size = vec.size();
    return 0;
}

extern "C" int qnb_decode(const uint8_t *stream, size_t stream_size, uint32_t w, uint32_t h, int fmt,
                          void **out, size_t *out_size) {
    if (!stream || !out || !out_size || fmt != QNB_FMT_RGBA32) return 2;
    const size_t need = raw_bytes_rgba(w, h);
    if (!need) return 3;
    uint8_t flags = 0;
    uint32_t sw = 0, sh = 0;
    if (!parse_qnc2_header(stream, stream_size, &flags, &sw, &sh)) return 4;
    if (flags != 0x24u) return 5;
    if (sw != w || sh != h) return 6;
    uint8_t *p = (uint8_t *)std::malloc(need);
    if (!p) return 7;
    size_t raw_len = 0;
    qnc2rgba11::Status s = qnc2rgba11::decode_rgba11(stream, stream_size, p, need, &raw_len,
                                                    qnc2rgba11::PROFILE_B8, nullptr);
    if (s != qnc2rgba11::OK || raw_len != need) {
        std::free(p);
        return s == qnc2rgba11::OK ? 8 : 100 + (int)s;
    }
    *out = p;
    *out_size = need;
    return 0;
}

extern "C" void qnb_free(void *p) { std::free(p); }
