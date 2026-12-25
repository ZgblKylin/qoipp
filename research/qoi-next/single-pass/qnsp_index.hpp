// Shared stream helpers for the strict single-pass study: full-geometry 4:2:0
// tag scanning, block read/write in decode order, and the deterministic
// first-INDEX-position fixture family built from generated photo/nv12.
#ifndef QNSP_INDEX_HPP
#define QNSP_INDEX_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

#include "qoi_next_proto.h"
#include "qoypp_bench_image.hpp"

namespace qnspx {

struct StreamScan {
    uint64_t full_blocks = 0;
    uint64_t run = 0, index = 0, diff2 = 0, diff4 = 0, raw = 0;
    uint64_t first_index_block = UINT64_MAX;
    uint64_t first_index_payload_offset = UINT64_MAX;
    uint64_t eligible_blocks() const { return diff2 + diff4 + raw; }
};

inline uint32_t rd32le(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

// Full-geometry 4:2:0 stream (W%32==0, H even): each 32x2 group carries four Y
// blocks plus U and V, so there are (W/32)*(H/2)*6 full blocks and no tails.
inline StreamScan scan_420_full(const std::vector<uint8_t>& s, uint32_t W, uint32_t H) {
    if (s.size() < 32u) throw std::runtime_error("scan: stream shorter than header");
    if (W % 32u != 0u || (H & 1u) != 0u) throw std::runtime_error("scan: not full 4:2:0 geometry");
    const uint64_t total = (uint64_t)(W / 32u) * (uint64_t)(H / 2u) * 6u;
    StreamScan st;
    st.full_blocks = total;
    const uint8_t* const payload = s.data() + 32u;
    const uint8_t* p = payload;
    const uint8_t* const end = s.data() + s.size();
    for (uint64_t i = 0; i < total; ++i) {
        if (p >= end) throw std::runtime_error("scan: truncated tag");
        const uint8_t* const tagp = p;
        const uint8_t tag = *p++;
        if (tag == 0x00u) { st.run++; continue; }
        if (tag == 0x01u) { st.diff2++; if ((size_t)(end - p) < 4u) throw std::runtime_error("scan: truncated DIFF2"); p += 4u; continue; }
        if (tag == 0x02u) { st.diff4++; if ((size_t)(end - p) < 8u) throw std::runtime_error("scan: truncated DIFF4"); p += 8u; continue; }
        if (tag == 0x03u) { st.raw++; if ((size_t)(end - p) < 16u) throw std::runtime_error("scan: truncated RAW"); p += 16u; continue; }
        if (tag >= 0x40u && tag < 0x80u) {
            st.index++;
            if (st.first_index_block == UINT64_MAX) {
                st.first_index_block = i;
                st.first_index_payload_offset = (uint64_t)(tagp - payload);
            }
            continue;
        }
        throw std::runtime_error("scan: invalid tag " + std::to_string((int)tag));
    }
    if (p != end) throw std::runtime_error("scan: trailing bytes");
    if ((uint64_t)rd32le(s.data() + 24u) != total) throw std::runtime_error("scan: total_tags mismatch");
    return st;
}

// Read/write decoded 16-byte block #idx in the decoder's 4:2:0 scan order.
inline void read_block_420(const std::vector<uint8_t>& raw, uint32_t W, uint32_t H, bool nv12,
                           uint64_t idx, uint8_t out[16]) {
    const uint32_t groups_x = W / 32u;
    const uint64_t group = idx / 6u;
    const int slot = (int)(idx % 6u);
    const uint32_t gy = (uint32_t)(group / groups_x);
    const uint32_t gx = (uint32_t)(group % groups_x);
    const size_t cw = W / 2u;
    const size_t ysize = (size_t)W * H;
    const uint8_t* up = raw.data() + ysize;
    const uint32_t x0 = gx * 32u, cx = gx * 16u;
    if (slot < 4) {
        const uint32_t row = gy * 2u + (uint32_t)(slot / 2);
        const uint32_t col = x0 + (slot & 1 ? 16u : 0u);
        std::memcpy(out, raw.data() + (size_t)row * W + col, 16u);
        return;
    }
    if (nv12) {
        const uint8_t* base = up + (size_t)gy * cw * 2u + (size_t)cx * 2u;
        const int off = (slot == 4) ? 0 : 1;
        for (int i = 0; i < 16; ++i) out[i] = base[2 * i + off];
    } else {
        const size_t csize = cw * (H / 2u);
        const uint8_t* base = up + (slot == 5 ? csize : 0) + (size_t)gy * cw + cx;
        std::memcpy(out, base, 16u);
    }
}

inline void write_block_420(std::vector<uint8_t>& raw, uint32_t W, uint32_t H, bool nv12,
                            uint64_t idx, const uint8_t in[16]) {
    const uint32_t groups_x = W / 32u;
    const uint64_t group = idx / 6u;
    const int slot = (int)(idx % 6u);
    const uint32_t gy = (uint32_t)(group / groups_x);
    const uint32_t gx = (uint32_t)(group % groups_x);
    const size_t cw = W / 2u;
    const size_t ysize = (size_t)W * H;
    uint8_t* up = raw.data() + ysize;
    const uint32_t x0 = gx * 32u, cx = gx * 16u;
    if (slot < 4) {
        const uint32_t row = gy * 2u + (uint32_t)(slot / 2);
        const uint32_t col = x0 + (slot & 1 ? 16u : 0u);
        std::memcpy(raw.data() + (size_t)row * W + col, in, 16u);
        return;
    }
    if (nv12) {
        uint8_t* base = up + (size_t)gy * cw * 2u + (size_t)cx * 2u;
        const int off = (slot == 4) ? 0 : 1;
        for (int i = 0; i < 16; ++i) base[2 * i + off] = in[i];
    } else {
        const size_t csize = cw * (H / 2u);
        uint8_t* base = up + (slot == 5 ? csize : 0) + (size_t)gy * cw + cx;
        std::memcpy(base, in, 16u);
    }
}

inline std::vector<uint8_t> make_photo_nv12(uint32_t dim) {
    const std::vector<qoypp_bench::image_spec> specs = qoypp_bench::image_specs();
    for (size_t i = 0; i < specs.size(); ++i) {
        if (specs[i].id != "photo") continue;
        const qoypp_bench::planar_image p = qoypp_bench::generate_planar(specs[i], dim, dim);
        const qoypp_bench::layout_image li = qoypp_bench::make_layout_image(p, qoypp_bench::layout_kind::nv12);
        std::vector<uint8_t> raw;
        raw.reserve(li.y.size() + li.uv.size());
        raw.insert(raw.end(), li.y.begin(), li.y.end());
        raw.insert(raw.end(), li.uv.begin(), li.uv.end());
        if (raw.size() != (size_t)dim * dim + 2u * (size_t)(dim / 2u) * (dim / 2u))
            throw std::runtime_error("photo/nv12 generator produced unexpected size");
        return raw;
    }
    throw std::runtime_error("photo image spec missing");
}

inline std::vector<uint8_t> encode_420_full(const std::vector<uint8_t>& raw, uint32_t W, uint32_t H,
                                            bool nv12, int dict) {
    const uint32_t cw = W / 2u, ch = H / 2u;
    const size_t ysize = (size_t)W * H;
    qn_desc d;
    std::memset(&d, 0, sizeof d);
    qn_options opt; qn_options_default(&opt);
    opt.dict = (uint8_t)dict;
    d.width = W; d.height = H; d.options = opt; d.format = nv12 ? QN_FMT_NV12 : QN_FMT_I420;
    d.planes[0].data = const_cast<uint8_t*>(raw.data());
    d.planes[0].stride = W; d.planes[0].capacity = ysize;
    d.planes[1].data = const_cast<uint8_t*>(raw.data()) + ysize;
    if (nv12) {
        d.planes[1].stride = (size_t)cw * 2u; d.planes[1].capacity = 2u * (size_t)cw * ch;
    } else {
        d.planes[1].stride = cw; d.planes[1].capacity = (size_t)cw * ch;
        d.planes[2].data = const_cast<uint8_t*>(raw.data()) + ysize + (size_t)cw * ch;
        d.planes[2].stride = cw; d.planes[2].capacity = (size_t)cw * ch;
    }
    const size_t bound = qn_encode_bound(&d);
    if (bound == 0) throw std::runtime_error("qn_encode_bound failed");
    std::vector<uint8_t> out(bound, 0xA5u);
    size_t n = 0;
    const int e = qn_encode(&d, out.data(), out.size(), &n);
    if (e != QN_OK) throw std::runtime_error(std::string("qn_encode failed: ") + qn_error_str(e));
    out.resize(n);
    return out;
}

inline std::vector<uint8_t> encode_nv12_full(const std::vector<uint8_t>& raw, uint32_t W, uint32_t H, int dict) {
    return encode_420_full(raw, W, H, true, dict);
}

struct IndexVariant {
    std::string name;
    std::string target_label;
    double target_fraction = 0.0;
    uint64_t injected_block = 0;  // 0 means INDEX-free base; otherwise block k copies block k-1
    uint32_t W = 0, H = 0;
    std::vector<uint8_t> raw;
    std::vector<uint8_t> streams[3];  // direct, fifo, none
    StreamScan scans[3];
};

inline std::vector<IndexVariant> make_photo_index_variants(uint32_t dim = 1024u) {
    const std::vector<uint8_t> base = make_photo_nv12(dim);
    const uint64_t total = (uint64_t)(dim / 32u) * (uint64_t)(dim / 2u) * 6u;
    static const int dicts[3] = {QN_DICT_DIRECT, QN_DICT_FIFO, QN_DICT_NONE};
    std::vector<IndexVariant> out;
    {
        IndexVariant v;
        v.name = "idx/noindex"; v.target_label = "no INDEX"; v.target_fraction = -1.0;
        v.injected_block = 0; v.W = dim; v.H = dim; v.raw = base;
        for (int d = 0; d < 3; ++d) {
            v.streams[d] = encode_nv12_full(v.raw, dim, dim, dicts[d]);
            v.scans[d] = scan_420_full(v.streams[d], dim, dim);
            if (v.scans[d].index != 0) throw std::runtime_error("base photo unexpectedly has INDEX");
        }
        out.push_back(v);
    }
    const double targets[5] = {0.0, 0.25, 0.50, 0.90, 0.99};
    const char* labels[5] = {"idx/000pct", "idx/025pct", "idx/050pct", "idx/090pct", "idx/099pct"};
    for (int ti = 0; ti < 5; ++ti) {
        uint64_t k = targets[ti] == 0.0 ? 1u : (uint64_t)(targets[ti] * (double)total + 0.5);
        if (k < 1u || k >= total) throw std::runtime_error("bad injected index block");
        IndexVariant v;
        v.name = labels[ti]; v.target_label = labels[ti] + std::string(" target");
        v.target_fraction = targets[ti]; v.injected_block = k; v.W = dim; v.H = dim;
        v.raw = base;
        uint8_t tmp[16];
        read_block_420(v.raw, dim, dim, true, k - 1u, tmp);
        write_block_420(v.raw, dim, dim, true, k, tmp);
        for (int d = 0; d < 3; ++d) {
            v.streams[d] = encode_nv12_full(v.raw, dim, dim, dicts[d]);
            v.scans[d] = scan_420_full(v.streams[d], dim, dim);
            if (d < 2 && v.scans[d].first_index_block != k)
                throw std::runtime_error("injected stream " + v.name + " first INDEX is not at block " + std::to_string(k));
        }
        out.push_back(v);
    }
    return out;
}

} // namespace qnspx

#endif // QNSP_INDEX_HPP
