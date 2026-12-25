// QOI Next E10 research codec: local tag separation with explicit and implicit batch lengths.
// Scope: fixed 4:2:0 (NV12 or I420), no alpha, no dictionary, DIFF2 enabled, LEFT,
// 16-sample blocks, 32-byte header, RUN/RAW/DIFF2/DIFF4.  Experimental streams
// carry flags bit 11 (0x800) so they cannot collide with baseline or tiers streams.
#ifndef QN_TAGSEP_HPP
#define QN_TAGSEP_HPP

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

#include "qn_hot_decode.hpp"

namespace qnts {

using qnhot::DEC_OK;
using qnhot::DEC_ERR_ARGUMENT;
using qnhot::DEC_ERR_TRUNCATED;
using qnhot::DEC_ERR_MAGIC;
using qnhot::DEC_ERR_VERSION;
using qnhot::DEC_ERR_FORMAT;
using qnhot::DEC_ERR_DIMENSION;
using qnhot::DEC_ERR_CORRUPT;
using qnhot::DEC_ERR_INDEX;
using qnhot::DEC_ERR_TRAILING;
using qnhot::DEC_ERR_CAPACITY;
using qnhot::DEC_ERR_UNSUPPORTED;
using qnhot::UNPACK_SCALAR;
using qnhot::UNPACK_SIMD;

enum Mode { MODE_CONTINUOUS = 0, MODE_EXPLICIT = 1, MODE_IMPLICIT = 2 };
enum Algo { ALGO_NORMAL = 0, ALGO_PREFIX = 1 };
enum Layout { LAYOUT_NV12 = 0, LAYOUT_I420 = 1 };
enum { TS_FLAG_MARKER = 0x800u, TS_TAG_TAIL = 0x04u, TS_MAX_BATCH = 32 };

struct Options {
    int layout = LAYOUT_NV12;
    int mode = MODE_CONTINUOUS;
    int batch_n = 16;
    int slice_rows = 0;
};

inline Options options_default() { return Options(); }

inline int slice_code_from_rows(int rows) {
    return rows == 0 ? 0 : (rows == 8 ? 1 : (rows == 16 ? 2 : (rows == 32 ? 3 : -1)));
}

inline int slice_rows_from_code(uint32_t code) {
    return code == 0 ? 0 : (code == 1 ? 8 : (code == 2 ? 16 : 32));
}

inline uint32_t stream_flags(const Options& o) {
    uint32_t bc = o.mode == MODE_CONTINUOUS ? 0u : (o.batch_n == 32 ? 1u : 0u);
    uint32_t sc = (uint32_t)slice_code_from_rows(o.slice_rows);
    return 4u | TS_FLAG_MARKER | ((uint32_t)o.mode << 12) | (bc << 14) | (sc << 16);
}

inline uint32_t rd32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

inline void put32(uint8_t* p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFFu); p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu); p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

inline const char* error_name(int e) { return qnhot::decode_status_name(e); }

struct Header {
    uint32_t width = 0, height = 0, total_tags = 0, flags = 0;
    int mode = 0, batch_n = 16, slice_rows = 0, slices = 1, has_trailer = 0;
    size_t trailer_off = 0;
    size_t payload_size = 0;
};

inline int parse_header(const uint8_t* src, size_t n, uint32_t W, uint32_t H, Header* h) {
    if (!src || !h) return DEC_ERR_ARGUMENT;
    if (n < 32u) return DEC_ERR_TRUNCATED;
    if (src[0] != 'Q' || src[1] != 'N' || src[2] != 'X' || src[3] != 'T') return DEC_ERR_MAGIC;
    if (src[4] != 1u) return DEC_ERR_VERSION;
    if (src[5] != 1u || src[6] != 2u || src[7] != 0u) return DEC_ERR_FORMAT;
    if (W == 0u || H == 0u) return DEC_ERR_DIMENSION;
    if (rd32(src + 8) != W || rd32(src + 12) != H) return DEC_ERR_DIMENSION;
    const uint32_t flags = rd32(src + 16);
    if ((flags & 0x7FFu) != 4u) return DEC_ERR_FORMAT;
    if ((flags & TS_FLAG_MARKER) == 0u) return DEC_ERR_FORMAT;
    const uint32_t mode = (flags >> 12) & 3u;
    const uint32_t bc = (flags >> 14) & 3u;
    const uint32_t sc = (flags >> 16) & 3u;
    if (mode > 2u || bc > 1u || (flags >> 18) != 0u) return DEC_ERR_FORMAT;
    if (mode == MODE_CONTINUOUS && bc != 0u) return DEC_ERR_FORMAT;
    if (src[20] != 0u || src[21] != 0u || src[22] != 0u || src[23] != 0u) return DEC_ERR_CORRUPT;
    if (src[28] != 0u || src[29] != 0u || src[30] != 0u || src[31] != 0u) return DEC_ERR_CORRUPT;
    h->width = W; h->height = H; h->flags = flags;
    h->total_tags = rd32(src + 24);
    h->mode = (int)mode;
    h->batch_n = bc ? 32 : 16;
    h->slice_rows = slice_rows_from_code(sc);
    h->has_trailer = sc != 0u ? 1 : 0;
    h->slices = h->has_trailer ? (int)((H + (uint32_t)h->slice_rows - 1u) / (uint32_t)h->slice_rows) : 1;
    size_t payload_end = n;
    h->trailer_off = 0;
    if (h->has_trailer) {
        const size_t trailer_len = 4u + 8u * (size_t)h->slices;
        if (n < 32u + trailer_len) return DEC_ERR_TRUNCATED;
        const size_t toff = n - trailer_len;
        if (rd32(src + toff) != (uint32_t)h->slices) return DEC_ERR_CORRUPT;
        uint64_t expect = 32u;
        for (int i = 0; i < h->slices; ++i) {
            const uint8_t* ent = src + toff + 4u + (size_t)i * 8u;
            const uint32_t off = rd32(ent), len = rd32(ent + 4);
            if ((uint64_t)off != expect) return DEC_ERR_CORRUPT;
            if (len == 0u || (uint64_t)off + (uint64_t)len > (uint64_t)toff) return DEC_ERR_CORRUPT;
            expect = (uint64_t)off + (uint64_t)len;
        }
        if (expect != (uint64_t)toff) return DEC_ERR_CORRUPT;
        payload_end = toff;
        h->trailer_off = toff;
    }
    h->payload_size = payload_end - 32u;
    return DEC_OK;
}

struct SliceView {
    uint32_t row_start = 0, row_end = 0;
    const uint8_t* p = nullptr;
    const uint8_t* end = nullptr;
};

inline int get_slice_view(const Header& h, const uint8_t* src, uint32_t idx, SliceView* v) {
    if (idx >= (uint32_t)h.slices) return DEC_ERR_ARGUMENT;
    if (!h.has_trailer) {
        v->row_start = 0; v->row_end = h.height;
        v->p = src + 32u; v->end = src + 32u + h.payload_size;
        return DEC_OK;
    }
    const uint32_t rows = (uint32_t)h.slice_rows;
    v->row_start = idx * rows;
    v->row_end = v->row_start + rows;
    if (v->row_end > h.height) v->row_end = h.height;
    const uint8_t* ent = src + h.trailer_off + 4u + (size_t)idx * 8u;
    const uint32_t off = rd32(ent), len = rd32(ent + 4);
    v->p = src + off; v->end = src + off + len;
    return DEC_OK;
}

struct Geo {
    uint32_t slices = 0, positions = 0, full = 0, tail_blocks = 0;
    uint64_t tail_bytes = 0;
};

// Counts blocks in the scan order used by both the encoder and the generic decoder.
inline void count_slice_geo(uint32_t W, uint32_t H, uint32_t row_start, uint32_t row_end,
                            uint32_t* positions, uint32_t* full, uint64_t* tail_bytes) {
    const uint32_t cw = (W + 1u) / 2u;
    const uint32_t groups_x = (W + 31u) / 32u;
    const uint32_t gy0 = row_start / 2u, gy1 = (row_end + 1u) / 2u;
    uint32_t pos = 0, fl = 0; uint64_t tb = 0;
    for (uint32_t gy = gy0; gy < gy1; ++gy) {
        const uint32_t y0 = gy * 2u;
        const bool lower = (y0 + 1u < H);
        for (uint32_t gx = 0; gx < groups_x; ++gx) {
            const uint32_t x0 = gx * 32u, x1 = x0 + 16u;
            const uint32_t l0 = (W - x0 > 16u) ? 16u : (W - x0);
            const uint32_t l1 = (x1 < W) ? ((W - x1 > 16u) ? 16u : (W - x1)) : 0u;
            const uint32_t cx = gx * 16u;
            const uint32_t lc = (cx < cw) ? ((cw - cx > 16u) ? 16u : (cw - cx)) : 0u;
            pos++; if (l0 == 16u) fl++; else tb += l0;
            if (l1 != 0u) { pos++; if (l1 == 16u) fl++; else tb += l1; }
            if (lower) {
                pos++; if (l0 == 16u) fl++; else tb += l0;
                if (l1 != 0u) { pos++; if (l1 == 16u) fl++; else tb += l1; }
            }
            if (lc != 0u) {
                pos++; if (lc == 16u) fl++; else tb += lc;
                pos++; if (lc == 16u) fl++; else tb += lc;
            }
        }
    }
    *positions = pos; *full = fl; *tail_bytes = tb;
}

inline Geo count_geo(uint32_t W, uint32_t H, int slice_rows) {
    Geo g;
    if (slice_rows == 0) {
        g.slices = 1;
        count_slice_geo(W, H, 0, H, &g.positions, &g.full, &g.tail_bytes);
        g.tail_blocks = g.positions - g.full;
        return g;
    }
    g.slices = (H + (uint32_t)slice_rows - 1u) / (uint32_t)slice_rows;
    for (uint32_t i = 0; i < g.slices; ++i) {
        const uint32_t s = i * (uint32_t)slice_rows;
        uint32_t e = s + (uint32_t)slice_rows; if (e > H) e = H;
        uint32_t p = 0, f = 0; uint64_t tb = 0;
        count_slice_geo(W, H, s, e, &p, &f, &tb);
        g.positions += p; g.full += f; g.tail_bytes += tb;
    }
    g.tail_blocks = g.positions - g.full;
    return g;
}

inline uint32_t expected_batch_count(const Geo& g, uint32_t batch_n) {
    // Batches never cross a slice; this helper is only exact for full geometry.
    return (g.positions + batch_n - 1u) / batch_n;
}

// ---------------------------------------------------------------------------
// Single-pass encoder
// ---------------------------------------------------------------------------

struct EncStats {
    size_t bytes = 0;
    uint32_t total_tags = 0, positions = 0, full_blocks = 0, tail_blocks = 0;
    uint32_t batches = 0, count_bytes = 0, trailer_bytes = 0;
    uint64_t tail_bytes = 0;
    int append_only = 1;
};

namespace enc_detail {

struct BlockCode {
    uint8_t tag = 0;
    uint8_t len = 0;      // payload bytes for full tags, raw bytes for TAIL
    uint8_t payload[16] = {0};
};

// Same decisions as the dict=none qnfast/prototype encoder: RUN, then DIFF2,
// DIFF4, else RAW; partial geometry blocks stay untagged in continuous and
// implicit modes and carry TS_TAG_TAIL only in explicit mode.
inline void classify_block(const uint8_t* vals, uint32_t len, uint8_t& left, BlockCode& bc) {
    bc.len = (uint8_t)len;
    if (len < 16u) {
        bc.tag = TS_TAG_TAIL;
        std::memcpy(bc.payload, vals, len);
        left = vals[len - 1u];
        return;
    }
    const uint64_t b = 0x0101010101010101ULL * (uint64_t)left;
    uint64_t v0 = 0, v1 = 0;
    std::memcpy(&v0, vals, 8); std::memcpy(&v1, vals + 8, 8);
    if (v0 == b && v1 == b) { bc.tag = 0x00u; bc.len = 0; return; }
#if defined(__SSE2__)
    const __m128i v = _mm_loadu_si128(reinterpret_cast<const __m128i*>(vals));
    __m128i prevv = _mm_slli_si128(v, 1);
    prevv = _mm_or_si128(prevv, _mm_cvtsi32_si128((int)left));
    const __m128i res = _mm_sub_epi8(v, prevv);
    const __m128i bad2 = _mm_or_si128(_mm_cmpgt_epi8(res, _mm_set1_epi8(1)),
                                       _mm_cmpgt_epi8(_mm_set1_epi8(-2), res));
    const __m128i bad4 = _mm_or_si128(_mm_cmpgt_epi8(res, _mm_set1_epi8(7)),
                                       _mm_cmpgt_epi8(_mm_set1_epi8(-8), res));
    const bool can2 = _mm_movemask_epi8(bad2) == 0;
    const bool can4 = _mm_movemask_epi8(bad4) == 0;
    if (can2) {
        uint32_t w2 = 0;
        int prev = left;
        for (int i = 0; i < 16; ++i) {
            const uint8_t db = (uint8_t)(vals[i] - (uint8_t)prev);
            w2 |= (uint32_t)(db & 3u) << (2 * i);
            prev = vals[i];
        }
        bc.tag = 0x01u; bc.len = 4u;
        std::memcpy(bc.payload, &w2, 4);
    } else if (can4) {
        const __m128i lo = _mm_and_si128(res, _mm_set1_epi16(0x000F));
        const __m128i hi = _mm_and_si128(_mm_srli_epi16(res, 4), _mm_set1_epi16(0x00F0));
        const __m128i packed = _mm_packus_epi16(_mm_or_si128(lo, hi), _mm_setzero_si128());
        const uint64_t w4 = (uint64_t)_mm_cvtsi128_si64(packed);
        bc.tag = 0x02u; bc.len = 8u;
        std::memcpy(bc.payload, &w4, 8);
    } else {
        bc.tag = 0x03u; bc.len = 16u;
        std::memcpy(bc.payload, vals, 16);
    }
#else
    int prev = left;
    bool can2 = true, can4 = true;
    uint32_t w2 = 0; uint64_t w4 = 0;
    for (int i = 0; i < 16; ++i) {
        const uint8_t db = (uint8_t)(vals[i] - (uint8_t)prev);
        const int r = (db <= 127u) ? (int)db : ((int)db - 256);
        if (r < -2 || r > 1) can2 = false;
        if (r < -8 || r > 7) can4 = false;
        w2 |= (uint32_t)(db & 3u) << (2 * i);
        w4 |= (uint64_t)(db & 15u) << (4 * i);
        prev = vals[i];
    }
    if (can2) { bc.tag = 0x01u; bc.len = 4u; std::memcpy(bc.payload, &w2, 4); }
    else if (can4) { bc.tag = 0x02u; bc.len = 8u; std::memcpy(bc.payload, &w4, 8); }
    else { bc.tag = 0x03u; bc.len = 16u; std::memcpy(bc.payload, vals, 16); }
#endif
    left = vals[15];
}

// Append-only writer: there is no seek/patch API.  high_water lets callers
// observe that no byte before the current end was ever rewritten.
struct Writer {
    uint8_t* dst = nullptr;
    size_t cap = 0, pos = 0, high_water = 0;
    int err = DEC_OK;
    bool append_only = true;
    inline void put(const void* p, size_t n) {
        if (err) return;
        if (n > cap - pos) { err = DEC_ERR_CAPACITY; return; }
        if (pos != high_water) append_only = false;
        if (n) std::memcpy(dst + pos, p, n);
        pos += n; high_water = pos;
    }
};

struct EncBatch {
    uint32_t maxn = 16, n = 0, batches = 0, count_bytes = 0;
    BlockCode items[TS_MAX_BATCH];
};

template <int MODE>
inline void flush_batch(Writer& w, EncBatch& b) {
    if (MODE == MODE_CONTINUOUS || b.n == 0u) return;
    if (MODE == MODE_EXPLICIT) {
        const uint8_t cnt = (uint8_t)b.n;
        w.put(&cnt, 1u); b.count_bytes++;
        for (uint32_t i = 0; i < b.n; ++i) w.put(&b.items[i].tag, 1u);
        for (uint32_t i = 0; i < b.n; ++i) w.put(b.items[i].payload, b.items[i].len);
    } else {
        for (uint32_t i = 0; i < b.n; ++i)
            if (b.items[i].tag != TS_TAG_TAIL) w.put(&b.items[i].tag, 1u);
        for (uint32_t i = 0; i < b.n; ++i) w.put(b.items[i].payload, b.items[i].len);
    }
    b.batches++; b.n = 0;
}

template <int MODE>
inline void emit_code(Writer& w, EncBatch& b, const BlockCode& bc) {
    if (MODE == MODE_CONTINUOUS) {
        if (bc.tag == TS_TAG_TAIL) w.put(bc.payload, bc.len);
        else { w.put(&bc.tag, 1u); w.put(bc.payload, bc.len); }
        return;
    }
    b.items[b.n++] = bc;
    if (b.n == b.maxn) flush_batch<MODE>(w, b);
}

template <int MODE>
struct EncCtx {
    Writer w;
    EncBatch b;
    inline void block(const uint8_t* vals, uint32_t len, uint8_t& left) {
        BlockCode bc;
        classify_block(vals, len, left, bc);
        emit_code<MODE>(w, b, bc);
    }
};

template <bool NV12, int MODE>
void encode_slice(EncCtx<MODE>& c, const uint8_t* src, uint32_t W, uint32_t H,
                  uint32_t row_start, uint32_t row_end) {
    if (c.w.err) return;
    const uint32_t cw = (W + 1u) / 2u, ch = (H + 1u) / 2u;
    const size_t ysize = (size_t)W * H, csize = (size_t)cw * ch;
    const uint8_t* yp = src;
    const uint8_t* up = src + ysize;
    const uint8_t* vp = NV12 ? nullptr : (up + csize);
    const uint32_t gy0 = row_start / 2u, gy1 = (row_end + 1u) / 2u;
    if ((W % 32u) == 0u && (H & 1u) == 0u) {
        const uint32_t groups_x = W / 32u;
        for (uint32_t gy = gy0; gy < gy1; ++gy) {
            uint8_t lY0 = 0, lY1 = 0, lU = 0, lV = 0;
            const uint8_t* row0 = yp + (size_t)(gy * 2u) * W;
            const uint8_t* row1 = row0 + W;
            const uint8_t* urow = NV12 ? (up + (size_t)gy * (size_t)cw * 2u) : (up + (size_t)gy * cw);
            const uint8_t* vrow = NV12 ? nullptr : (vp + (size_t)gy * cw);
            for (uint32_t gx = 0; gx < groups_x; ++gx) {
                const uint32_t x0 = gx * 32u, cx = gx * 16u;
                c.block(row0 + x0, 16u, lY0);
                c.block(row0 + x0 + 16u, 16u, lY0);
                c.block(row1 + x0, 16u, lY1);
                c.block(row1 + x0 + 16u, 16u, lY1);
                if (NV12) {
                    alignas(16) uint8_t ub[16], vb[16];
                    const uint8_t* p = urow + (size_t)cx * 2u;
                    for (int i = 0; i < 16; ++i) { ub[i] = p[2 * i]; vb[i] = p[2 * i + 1]; }
                    c.block(ub, 16u, lU); c.block(vb, 16u, lV);
                } else {
                    c.block(urow + cx, 16u, lU); c.block(vrow + cx, 16u, lV);
                }
            }
        }
    } else {
        const uint32_t groups_x = (W + 31u) / 32u;
        for (uint32_t gy = gy0; gy < gy1; ++gy) {
            uint8_t lY0 = 0, lY1 = 0, lU = 0, lV = 0;
            const uint32_t y0 = gy * 2u;
            const bool lower = (y0 + 1u < H);
            const uint8_t* row0 = yp + (size_t)y0 * W;
            const uint8_t* row1 = lower ? (yp + (size_t)(y0 + 1u) * W) : nullptr;
            const uint8_t* urow = NV12 ? (up + (size_t)gy * (size_t)cw * 2u) : (up + (size_t)gy * cw);
            const uint8_t* vrow = NV12 ? nullptr : (vp + (size_t)gy * cw);
            for (uint32_t gx = 0; gx < groups_x; ++gx) {
                const uint32_t x0 = gx * 32u, x1 = x0 + 16u;
                const uint32_t l0 = (W - x0 > 16u) ? 16u : (W - x0);
                const uint32_t l1 = (x1 < W) ? ((W - x1 > 16u) ? 16u : (W - x1)) : 0u;
                const uint32_t cx = gx * 16u;
                const uint32_t lc = (cx < cw) ? ((cw - cx > 16u) ? 16u : (cw - cx)) : 0u;
                c.block(row0 + x0, l0, lY0);
                if (l1) c.block(row0 + x1, l1, lY0);
                if (lower) {
                    c.block(row1 + x0, l0, lY1);
                    if (l1) c.block(row1 + x1, l1, lY1);
                }
                if (lc) {
                    if (NV12) {
                        alignas(16) uint8_t ub[16], vb[16];
                        const uint8_t* p = urow + (size_t)cx * 2u;
                        for (uint32_t i = 0; i < lc; ++i) { ub[i] = p[2u * i]; vb[i] = p[2u * i + 1u]; }
                        c.block(ub, lc, lU); c.block(vb, lc, lV);
                    } else {
                        c.block(urow + cx, lc, lU); c.block(vrow + cx, lc, lV);
                    }
                }
            }
        }
    }
    flush_batch<MODE>(c.w, c.b);
}

} // namespace enc_detail

inline size_t encode_bound(uint32_t W, uint32_t H, const Options& o) {
    if (W == 0u || H == 0u) return 0;
    if (slice_code_from_rows(o.slice_rows) < 0) return 0;
    const Geo g = count_geo(W, H, o.slice_rows);
    const uint64_t trailer = o.slice_rows != 0 ? 4u + 8u * (uint64_t)g.slices : 0u;
    uint64_t body;
    if (o.mode == MODE_EXPLICIT) {
        body = 17ULL * g.full + (uint64_t)g.tail_blocks + g.tail_bytes + (uint64_t)g.positions;
    } else {
        body = 17ULL * g.full + g.tail_bytes;
    }
    const uint64_t total = 32ULL + body + trailer;
    if (total > (uint64_t)SIZE_MAX) return 0;
    return (size_t)total;
}

namespace enc_detail {

template <int MODE, bool NV12>
int encode_mode(Writer& w0, const uint8_t* src, uint32_t W, uint32_t H,
                const Options& o, const Geo& geo, EncStats& st) {
    EncCtx<MODE> c;
    c.w = w0;
    c.b.maxn = (uint32_t)o.batch_n;
    Writer& w = c.w;
    const int slices = geo.slices;
    std::vector<uint32_t> offs((size_t)slices), lens((size_t)slices);
    for (int i = 0; i < slices; ++i) {
        const size_t s0 = w.pos;
        uint32_t rs = 0, re = H;
        if (o.slice_rows != 0) {
            rs = (uint32_t)i * (uint32_t)o.slice_rows;
            re = rs + (uint32_t)o.slice_rows; if (re > H) re = H;
        }
        encode_slice<NV12, MODE>(c, src, W, H, rs, re);
        if (w.err) return w.err;
        offs[(size_t)i] = (uint32_t)s0;
        lens[(size_t)i] = (uint32_t)(w.pos - s0);
    }
    if (o.slice_rows != 0) {
        uint8_t b4[4]; put32(b4, (uint32_t)slices); w.put(b4, 4u);
        for (int i = 0; i < slices; ++i) {
            uint8_t e8[8]; put32(e8, offs[(size_t)i]); put32(e8 + 4, lens[(size_t)i]);
            w.put(e8, 8u);
        }
        if (w.err) return w.err;
    }
    w0 = w;
    st.bytes = w.pos;
    st.append_only = w.append_only ? 1 : 0;
    st.batches = c.b.batches;
    st.count_bytes = c.b.count_bytes;
    st.trailer_bytes = o.slice_rows != 0 ? (uint32_t)(4u + 8u * (uint64_t)slices) : 0u;
    return w.err;
}

} // namespace enc_detail

template <bool NV12>
inline int encode_layout(const uint8_t* src, uint32_t W, uint32_t H, const Options& o,
                         uint8_t* dst, size_t cap, size_t* out_size, EncStats* stats) {
    const size_t bound = encode_bound(W, H, o);
    if (bound == 0) return DEC_ERR_DIMENSION;
    if (cap < bound) return DEC_ERR_CAPACITY;
    const Geo geo = count_geo(W, H, o.slice_rows);
    const uint32_t total_tags = o.mode == MODE_EXPLICIT ? geo.positions : geo.full;
    uint8_t hdr[32];
    std::memset(hdr, 0, sizeof hdr);
    hdr[0] = 'Q'; hdr[1] = 'N'; hdr[2] = 'X'; hdr[3] = 'T';
    hdr[4] = 1u; hdr[5] = 1u; hdr[6] = 2u; hdr[7] = 0u;
    put32(hdr + 8, W); put32(hdr + 12, H);
    put32(hdr + 16, stream_flags(o));
    put32(hdr + 24, total_tags);
    enc_detail::Writer w;
    w.dst = dst; w.cap = cap; w.pos = 0; w.high_water = 0; w.err = DEC_OK; w.append_only = true;
    w.put(hdr, 32u);
    EncStats st;
    st.total_tags = total_tags;
    st.positions = geo.positions; st.full_blocks = geo.full; st.tail_blocks = geo.tail_blocks;
    st.tail_bytes = geo.tail_bytes;
    int e;
    if (o.mode == MODE_CONTINUOUS) e = enc_detail::encode_mode<MODE_CONTINUOUS, NV12>(w, src, W, H, o, geo, st);
    else if (o.mode == MODE_EXPLICIT) e = enc_detail::encode_mode<MODE_EXPLICIT, NV12>(w, src, W, H, o, geo, st);
    else e = enc_detail::encode_mode<MODE_IMPLICIT, NV12>(w, src, W, H, o, geo, st);
    if (e != DEC_OK) return e;
    if (stats) *stats = st;
    if (out_size) *out_size = st.bytes;
    return DEC_OK;
}

inline int encode(const uint8_t* src, uint32_t W, uint32_t H, const Options& o,
                  uint8_t* dst, size_t cap, size_t* out_size, EncStats* stats = nullptr) {
    if (out_size) *out_size = 0;
    if (!src || !dst) return DEC_ERR_ARGUMENT;
    if (W == 0u || H == 0u) return DEC_ERR_DIMENSION;
    if (o.layout != LAYOUT_NV12 && o.layout != LAYOUT_I420) return DEC_ERR_UNSUPPORTED;
    if (o.mode < MODE_CONTINUOUS || o.mode > MODE_IMPLICIT) return DEC_ERR_UNSUPPORTED;
    if (o.batch_n != 16 && o.batch_n != 32) return DEC_ERR_UNSUPPORTED;
    if (slice_code_from_rows(o.slice_rows) < 0) return DEC_ERR_UNSUPPORTED;
    if (o.layout == LAYOUT_NV12) return encode_layout<true>(src, W, H, o, dst, cap, out_size, stats);
    return encode_layout<false>(src, W, H, o, dst, cap, out_size, stats);
}

// ---------------------------------------------------------------------------
// Decoders: scalar and SSE2, fast full-geometry and generic plan paths
// ---------------------------------------------------------------------------

inline int len_from_tag(uint8_t tag) {
    switch (tag) {
    case 0x00u: return 0;
    case 0x01u: return 4;
    case 0x02u: return 8;
    case 0x03u: return 16;
    default: return -1;
    }
}

inline int decode_tag_scalar(uint8_t tag, const uint8_t* src, const uint8_t* end,
                             uint8_t& left, uint8_t* out) {
    switch (tag) {
    case 0x00u:
        std::memset(out, left, 16u);
        return DEC_OK;
    case 0x01u:
        if ((size_t)(end - src) < 4u) return DEC_ERR_TRUNCATED;
        left = qnhot::detail::Unpack<qnhot::UNPACK_SCALAR>::diff2(src, left, out);
        return DEC_OK;
    case 0x02u:
        if ((size_t)(end - src) < 8u) return DEC_ERR_TRUNCATED;
        left = qnhot::detail::Unpack<qnhot::UNPACK_SCALAR>::diff4(src, left, out);
        return DEC_OK;
    case 0x03u:
        if ((size_t)(end - src) < 16u) return DEC_ERR_TRUNCATED;
        std::memcpy(out, src, 16u); left = out[15];
        return DEC_OK;
    default:
        return DEC_ERR_CORRUPT;
    }
}

#if defined(__SSE2__)
inline int decode_tag_simd(uint8_t tag, const uint8_t* src, const uint8_t* end,
                           __m128i& leftv, uint8_t* out) {
    switch (tag) {
    case 0x00u:
        _mm_storeu_si128(reinterpret_cast<__m128i*>(out), leftv);
        return DEC_OK;
    case 0x01u: {
        if ((size_t)(end - src) < 4u) return DEC_ERR_TRUNCATED;
        const __m128i x = qnhot::detail::Unpack<qnhot::UNPACK_SIMD>::diff2_block_vec(src, leftv);
        _mm_storeu_si128(reinterpret_cast<__m128i*>(out), x);
        leftv = qnhot::detail::Unpack<qnhot::UNPACK_SIMD>::bcast_last(x);
        return DEC_OK;
    }
    case 0x02u: {
        if ((size_t)(end - src) < 8u) return DEC_ERR_TRUNCATED;
        const __m128i x = qnhot::detail::Unpack<qnhot::UNPACK_SIMD>::diff4_block_vec(src, leftv);
        _mm_storeu_si128(reinterpret_cast<__m128i*>(out), x);
        leftv = qnhot::detail::Unpack<qnhot::UNPACK_SIMD>::bcast_last(x);
        return DEC_OK;
    }
    case 0x03u: {
        if ((size_t)(end - src) < 16u) return DEC_ERR_TRUNCATED;
        const __m128i v = _mm_loadu_si128(reinterpret_cast<const __m128i*>(src));
        _mm_storeu_si128(reinterpret_cast<__m128i*>(out), v);
        leftv = qnhot::detail::Unpack<qnhot::UNPACK_SIMD>::bcast_last(v);
        return DEC_OK;
    }
    default:
        return DEC_ERR_CORRUPT;
    }
}
#endif

template <int U> struct BlockState;

template <> struct BlockState<UNPACK_SCALAR> {
    uint8_t left[4];
    void reset() { std::memset(left, 0, sizeof left); }
    inline int full(uint8_t tag, const uint8_t* src, const uint8_t* end, int slot, uint8_t* out) {
        return decode_tag_scalar(tag, src, end, left[slot], out);
    }
    inline void tail_done(int slot, const uint8_t* out, uint32_t n) { left[slot] = out[n - 1u]; }
};

#if defined(__SSE2__)
template <> struct BlockState<UNPACK_SIMD> {
    __m128i left[4];
    void reset() {
        const __m128i z = _mm_setzero_si128();
        left[0] = z; left[1] = z; left[2] = z; left[3] = z;
    }
    inline int full(uint8_t tag, const uint8_t* src, const uint8_t* end, int slot, uint8_t* out) {
        return decode_tag_simd(tag, src, end, left[slot], out);
    }
    inline void tail_done(int slot, const uint8_t* out, uint32_t n) {
        left[slot] = qnhot::detail::Unpack<qnhot::UNPACK_SIMD>::bcast(out[n - 1u]);
    }
};
#endif

#if defined(__SSE2__)
template <int ALGO>
struct FastCursor {
    const uint8_t* p = nullptr;
    const uint8_t* pay = nullptr;
    const uint8_t* end = nullptr;
    uint32_t remaining = 0, k = 0, ti = 0, N = 16;
    uint32_t batch_count = 0;
    uint16_t offs[TS_MAX_BATCH];
    uint8_t tags[TS_MAX_BATCH];
    uint32_t total_pay = 0;

    inline int begin_batch() {
        const uint32_t n = remaining < N ? remaining : N;
        if (n == 0u) return DEC_ERR_CORRUPT;
        if (ALGO == 1) {
            if (p >= end) return DEC_ERR_TRUNCATED;
            const uint32_t cnt = *p++;
            if (cnt == 0u || cnt > N || cnt > remaining) return DEC_ERR_CORRUPT;
            if ((size_t)(end - p) < (size_t)cnt) return DEC_ERR_TRUNCATED;
            std::memcpy(tags, p, cnt); p += cnt;
            pay = p; k = cnt; ti = 0;
        } else {
            if ((size_t)(end - p) < (size_t)n) return DEC_ERR_TRUNCATED;
            std::memcpy(tags, p, n); p += n;
            pay = p; k = n; ti = 0;
            if (ALGO == 3) {
                uint32_t acc = 0;
                for (uint32_t i = 0; i < n; ++i) {
                    const int l = len_from_tag(tags[i]);
                    if (l < 0) return DEC_ERR_CORRUPT;
                    offs[i] = (uint16_t)acc; acc += (uint32_t)l;
                }
                total_pay = acc;
                if ((size_t)(end - pay) < (size_t)acc) return DEC_ERR_TRUNCATED;
            }
        }
        batch_count++;
        return DEC_OK;
    }

    inline int consume(__m128i& leftv, uint8_t* out) {
        if (ti == k) { const int e = begin_batch(); if (e != DEC_OK) return e; }
        const uint32_t i = ti;
        const uint8_t tag = tags[i];
        const int l = len_from_tag(tag);
        if (l < 0) return DEC_ERR_CORRUPT;
        const uint8_t* src = (ALGO == 3) ? (pay + offs[i]) : pay;
        if ((size_t)(end - src) < (size_t)l) return DEC_ERR_TRUNCATED;
        const int e = decode_tag_simd(tag, src, end, leftv, out);
        if (e != DEC_OK) return e;
        if (ALGO != 3) pay += (uint32_t)l;
        ti = i + 1u; remaining--;
        if (ti == k) p = (ALGO == 3) ? (pay + total_pay) : pay;
        return DEC_OK;
    }
};

template <bool NV12>
QNF_ALWAYS_INLINE int fast_continuous_slice(const Header& h, const SliceView& sv, uint8_t* dst, uint32_t* tags_out) {
    const uint32_t W = h.width, H = h.height;
    const uint32_t cw = (W + 1u) / 2u, ch = (H + 1u) / 2u;
    const size_t ysize = (size_t)W * H, csize = (size_t)cw * ch;
    uint8_t* yp = dst;
    uint8_t* up = dst + ysize;
    uint8_t* vp = up + csize;
    const uint32_t groups_x = W / 32u;
    const uint32_t gy0 = sv.row_start / 2u, gy1 = sv.row_end / 2u;
    const uint8_t* p = sv.p;
    const uint8_t* const end = sv.end;
    uint32_t tags = 0;
    qnhot::detail::DictState ds;
    std::memset(&ds, 0, sizeof ds);
    for (uint32_t gy = gy0; gy < gy1; ++gy) {
        __m128i lY0 = _mm_setzero_si128();
        __m128i lY1 = lY0, lU = lY0, lV = lY0;
        uint8_t* row0 = yp + (size_t)(gy * 2u) * W;
        uint8_t* row1 = row0 + W;
        uint8_t* urow = NV12 ? (up + (size_t)gy * (size_t)cw * 2u) : (up + (size_t)gy * cw);
        uint8_t* vrow = NV12 ? nullptr : (vp + (size_t)gy * cw);
        for (uint32_t gx = 0; gx < groups_x; ++gx) {
            const uint32_t x0 = gx * 32u, cx = gx * 16u;
            int e;
            e = qnhot::detail::decode_block_simd<qnhot::DICT_NONE>(ds, p, end, tags, lY0, row0 + x0); if (e != DEC_OK) return e;
            e = qnhot::detail::decode_block_simd<qnhot::DICT_NONE>(ds, p, end, tags, lY0, row0 + x0 + 16u); if (e != DEC_OK) return e;
            e = qnhot::detail::decode_block_simd<qnhot::DICT_NONE>(ds, p, end, tags, lY1, row1 + x0); if (e != DEC_OK) return e;
            e = qnhot::detail::decode_block_simd<qnhot::DICT_NONE>(ds, p, end, tags, lY1, row1 + x0 + 16u); if (e != DEC_OK) return e;
            if (NV12) {
                alignas(16) uint8_t ub[16], vb[16];
                e = qnhot::detail::decode_block_simd<qnhot::DICT_NONE>(ds, p, end, tags, lU, ub); if (e != DEC_OK) return e;
                e = qnhot::detail::decode_block_simd<qnhot::DICT_NONE>(ds, p, end, tags, lV, vb); if (e != DEC_OK) return e;
                qnhot::detail::interleave_uv16(ub, vb, urow + (size_t)cx * 2u);
            } else {
                e = qnhot::detail::decode_block_simd<qnhot::DICT_NONE>(ds, p, end, tags, lU, urow + cx); if (e != DEC_OK) return e;
                e = qnhot::detail::decode_block_simd<qnhot::DICT_NONE>(ds, p, end, tags, lV, vrow + cx); if (e != DEC_OK) return e;
            }
        }
    }
    if (p != end) return DEC_ERR_TRAILING;
    *tags_out = tags;
    return DEC_OK;
}

template <bool NV12, int ALGO>
inline int fast_batch_slice(const Header& h, const SliceView& sv, uint8_t* dst,
                            uint32_t* tags_out, uint32_t* batches_out) {
    const uint32_t W = h.width, H = h.height;
    const uint32_t cw = (W + 1u) / 2u, ch = (H + 1u) / 2u;
    const size_t ysize = (size_t)W * H, csize = (size_t)cw * ch;
    uint8_t* yp = dst;
    uint8_t* up = dst + ysize;
    uint8_t* vp = up + csize;
    const uint32_t groups_x = W / 32u;
    const uint32_t gy0 = sv.row_start / 2u, gy1 = sv.row_end / 2u;
    const uint32_t total = (gy1 - gy0) * groups_x * 6u;
    FastCursor<ALGO> cur;
    cur.p = sv.p; cur.end = sv.end; cur.N = (uint32_t)h.batch_n;
    cur.remaining = total; cur.k = 0; cur.ti = 0; cur.pay = sv.p; cur.total_pay = 0; cur.batch_count = 0;
    for (uint32_t gy = gy0; gy < gy1; ++gy) {
        __m128i lY0 = _mm_setzero_si128();
        __m128i lY1 = lY0, lU = lY0, lV = lY0;
        uint8_t* row0 = yp + (size_t)(gy * 2u) * W;
        uint8_t* row1 = row0 + W;
        uint8_t* urow = NV12 ? (up + (size_t)gy * (size_t)cw * 2u) : (up + (size_t)gy * cw);
        uint8_t* vrow = NV12 ? nullptr : (vp + (size_t)gy * cw);
        for (uint32_t gx = 0; gx < groups_x; ++gx) {
            const uint32_t x0 = gx * 32u, cx = gx * 16u;
            int e;
            e = cur.consume(lY0, row0 + x0); if (e != DEC_OK) return e;
            e = cur.consume(lY0, row0 + x0 + 16u); if (e != DEC_OK) return e;
            e = cur.consume(lY1, row1 + x0); if (e != DEC_OK) return e;
            e = cur.consume(lY1, row1 + x0 + 16u); if (e != DEC_OK) return e;
            if (NV12) {
                alignas(16) uint8_t ub[16], vb[16];
                e = cur.consume(lU, ub); if (e != DEC_OK) return e;
                e = cur.consume(lV, vb); if (e != DEC_OK) return e;
                qnhot::detail::interleave_uv16(ub, vb, urow + (size_t)cx * 2u);
            } else {
                e = cur.consume(lU, urow + cx); if (e != DEC_OK) return e;
                e = cur.consume(lV, vrow + cx); if (e != DEC_OK) return e;
            }
        }
    }
    if (cur.remaining != 0u || cur.ti != cur.k) return DEC_ERR_CORRUPT;
    if (cur.p != cur.end) return DEC_ERR_TRAILING;
    *tags_out = total;
    *batches_out = cur.batch_count;
    return DEC_OK;
}
#endif // __SSE2__

struct GBlock { uint32_t len; uint8_t* out; uint8_t slot; uint8_t reset; };
struct ChromaGroup { uint32_t lc; uint8_t* dst; uint32_t idx; };
struct GPlan {
    std::vector<GBlock> blocks;
    std::vector<ChromaGroup> chroma;
    std::vector<uint8_t> su, sv;
};

template <bool NV12>
inline void build_plan(uint32_t W, uint32_t H, uint32_t row_start, uint32_t row_end,
                       uint8_t* dst, GPlan* plan) {
    const uint32_t cw = (W + 1u) / 2u, ch = (H + 1u) / 2u;
    const size_t ysize = (size_t)W * H, csize = (size_t)cw * ch;
    uint8_t* yp = dst;
    uint8_t* up = dst + ysize;
    uint8_t* vp = up + csize;
    const uint32_t groups_x = (W + 31u) / 32u;
    const uint32_t gy0 = row_start / 2u, gy1 = (row_end + 1u) / 2u;
    plan->blocks.clear(); plan->chroma.clear();
    uint32_t pcount = 0, fcount = 0; uint64_t tb = 0;
    count_slice_geo(W, H, row_start, row_end, &pcount, &fcount, &tb);
    plan->blocks.reserve(pcount);
    if (NV12) {
        const size_t cg = (size_t)(gy1 - gy0) * groups_x;
        plan->su.assign(cg * 16u, 0u);
        plan->sv.assign(cg * 16u, 0u);
        plan->chroma.reserve(cg);
    }
    for (uint32_t gy = gy0; gy < gy1; ++gy) {
        const uint32_t y0 = gy * 2u;
        const bool lower = (y0 + 1u < H);
        uint8_t* row0 = yp + (size_t)y0 * W;
        uint8_t* row1 = lower ? (yp + (size_t)(y0 + 1u) * W) : nullptr;
        uint8_t* urow = NV12 ? (up + (size_t)gy * (size_t)cw * 2u) : (up + (size_t)gy * cw);
        uint8_t* vrow = NV12 ? nullptr : (vp + (size_t)gy * cw);
        bool first = true;
        for (uint32_t gx = 0; gx < groups_x; ++gx) {
            const uint32_t x0 = gx * 32u, x1 = x0 + 16u;
            const uint32_t l0 = (W - x0 > 16u) ? 16u : (W - x0);
            const uint32_t l1 = (x1 < W) ? ((W - x1 > 16u) ? 16u : (W - x1)) : 0u;
            const uint32_t cx = gx * 16u;
            const uint32_t lc = (cx < cw) ? ((cw - cx > 16u) ? 16u : (cw - cx)) : 0u;
            plan->blocks.push_back(GBlock{l0, row0 + x0, 0u, (uint8_t)(first ? 1u : 0u)});
            first = false;
            if (l1) plan->blocks.push_back(GBlock{l1, row0 + x1, 0u, 0u});
            if (lower) {
                plan->blocks.push_back(GBlock{l0, row1 + x0, 1u, 0u});
                if (l1) plan->blocks.push_back(GBlock{l1, row1 + x1, 1u, 0u});
            }
            if (lc) {
                if (NV12) {
                    const uint32_t ci = (gy - gy0) * groups_x + gx;
                    plan->blocks.push_back(GBlock{lc, &plan->su[(size_t)ci * 16u], 2u, 0u});
                    plan->blocks.push_back(GBlock{lc, &plan->sv[(size_t)ci * 16u], 3u, 0u});
                    plan->chroma.push_back(ChromaGroup{lc, urow + (size_t)cx * 2u, ci});
                } else {
                    plan->blocks.push_back(GBlock{lc, urow + cx, 2u, 0u});
                    plan->blocks.push_back(GBlock{lc, vrow + cx, 3u, 0u});
                }
            }
        }
    }
}

template <bool NV12, int U, int ALGO>
inline int generic_slice(const Header& h, const SliceView& sv, uint8_t* dst,
                         uint32_t* tags_out, uint32_t* batches_out) {
    GPlan plan;
    build_plan<NV12>(h.width, h.height, sv.row_start, sv.row_end, dst, &plan);
    BlockState<U> st;
    st.reset();
    const uint8_t* q = sv.p;
    const uint8_t* const end = sv.end;
    const uint32_t N = (uint32_t)h.batch_n;
    const size_t total = plan.blocks.size();
    uint32_t tags = 0, batches = 0;
    if (ALGO == 0) {
        for (size_t bi = 0; bi < total; ++bi) {
            const GBlock& b = plan.blocks[bi];
            if (b.reset) st.reset();
            if (b.len < 16u) {
                if ((size_t)(end - q) < (size_t)b.len) return DEC_ERR_TRUNCATED;
                std::memcpy(b.out, q, b.len); q += b.len;
                st.tail_done((int)b.slot, b.out, b.len);
            } else {
                if (q >= end) return DEC_ERR_TRUNCATED;
                const uint8_t tag = *q++;
                if (tag == TS_TAG_TAIL) return DEC_ERR_CORRUPT;
                const int l = len_from_tag(tag);
                if (l < 0) return DEC_ERR_CORRUPT;
                if ((size_t)(end - q) < (size_t)l) return DEC_ERR_TRUNCATED;
                const int e = st.full(tag, q, end, (int)b.slot, b.out);
                if (e != DEC_OK) return e;
                q += (uint32_t)l; tags++;
            }
        }
    } else {
        size_t bi = 0;
        while (bi < total) {
            uint32_t cnt = 0, tfull = 0;
            if (ALGO == 1) {
                if (q >= end) return DEC_ERR_TRUNCATED;
                cnt = *q++;
                if (cnt == 0u || cnt > N || cnt > total - bi) return DEC_ERR_CORRUPT;
                if ((size_t)(end - q) < (size_t)cnt) return DEC_ERR_TRUNCATED;
                uint8_t tagbuf[TS_MAX_BATCH];
                std::memcpy(tagbuf, q, cnt); q += cnt;
                const uint8_t* pay = q;
                for (uint32_t j = 0; j < cnt; ++j) {
                    const GBlock& b = plan.blocks[bi + j];
                    if (b.reset) st.reset();
                    const uint8_t tag = tagbuf[j];
                    if (b.len < 16u) {
                        if (tag != TS_TAG_TAIL) return DEC_ERR_CORRUPT;
                        if ((size_t)(end - pay) < (size_t)b.len) return DEC_ERR_TRUNCATED;
                        std::memcpy(b.out, pay, b.len); pay += b.len;
                        st.tail_done((int)b.slot, b.out, b.len);
                    } else {
                        if (tag == TS_TAG_TAIL) return DEC_ERR_CORRUPT;
                        const int l = len_from_tag(tag);
                        if (l < 0) return DEC_ERR_CORRUPT;
                        if ((size_t)(end - pay) < (size_t)l) return DEC_ERR_TRUNCATED;
                        const int e = st.full(tag, pay, end, (int)b.slot, b.out);
                        if (e != DEC_OK) return e;
                        pay += (uint32_t)l;
                    }
                    tags++;
                }
                if (pay > end) return DEC_ERR_TRUNCATED;
                q = pay; bi += cnt; batches++;
                continue;
            }
            cnt = (total - bi < N) ? (uint32_t)(total - bi) : N;
            for (uint32_t j = 0; j < cnt; ++j)
                if (plan.blocks[bi + j].len == 16u) tfull++;
            if ((size_t)(end - q) < (size_t)tfull) return DEC_ERR_TRUNCATED;
            uint8_t tagbuf[TS_MAX_BATCH];
            std::memcpy(tagbuf, q, tfull); q += tfull;
            const uint8_t* pay = q;
            if (ALGO == 2) {
                uint32_t ti = 0;
                for (uint32_t j = 0; j < cnt; ++j) {
                    const GBlock& b = plan.blocks[bi + j];
                    if (b.reset) st.reset();
                    if (b.len < 16u) {
                        if ((size_t)(end - pay) < (size_t)b.len) return DEC_ERR_TRUNCATED;
                        std::memcpy(b.out, pay, b.len); pay += b.len;
                        st.tail_done((int)b.slot, b.out, b.len);
                    } else {
                        if (ti >= tfull) return DEC_ERR_CORRUPT;
                        const uint8_t tag = tagbuf[ti++];
                        if (tag == TS_TAG_TAIL) return DEC_ERR_CORRUPT;
                        const int l = len_from_tag(tag);
                        if (l < 0) return DEC_ERR_CORRUPT;
                        if ((size_t)(end - pay) < (size_t)l) return DEC_ERR_TRUNCATED;
                        const int e = st.full(tag, pay, end, (int)b.slot, b.out);
                        if (e != DEC_OK) return e;
                        pay += (uint32_t)l; tags++;
                    }
                }
                if (ti != tfull || pay > end) return DEC_ERR_CORRUPT;
                q = pay; bi += cnt; batches++;
            } else {
                uint32_t offs[TS_MAX_BATCH];
                uint32_t acc = 0, ti = 0;
                for (uint32_t j = 0; j < cnt; ++j) {
                    const GBlock& b = plan.blocks[bi + j];
                    offs[j] = acc;
                    if (b.len < 16u) {
                        acc += b.len;
                    } else {
                        if (ti >= tfull) return DEC_ERR_CORRUPT;
                        const uint8_t tag = tagbuf[ti++];
                        if (tag == TS_TAG_TAIL) return DEC_ERR_CORRUPT;
                        const int l = len_from_tag(tag);
                        if (l < 0) return DEC_ERR_CORRUPT;
                        acc += (uint32_t)l;
                    }
                }
                if (ti != tfull) return DEC_ERR_CORRUPT;
                if ((size_t)(end - pay) < (size_t)acc) return DEC_ERR_TRUNCATED;
                ti = 0;
                for (uint32_t j = 0; j < cnt; ++j) {
                    const GBlock& b = plan.blocks[bi + j];
                    if (b.reset) st.reset();
                    if (b.len < 16u) {
                        std::memcpy(b.out, pay + offs[j], b.len);
                        st.tail_done((int)b.slot, b.out, b.len);
                    } else {
                        const uint8_t tag = tagbuf[ti++];
                        const int e = st.full(tag, pay + offs[j], end, (int)b.slot, b.out);
                        if (e != DEC_OK) return e;
                        tags++;
                    }
                }
                q = pay + acc; bi += cnt; batches++;
            }
        }
    }
    if (q != end) return DEC_ERR_TRAILING;
    if (NV12) {
        for (size_t ci = 0; ci < plan.chroma.size(); ++ci) {
            const ChromaGroup& cg = plan.chroma[ci];
            const uint8_t* u = &plan.su[(size_t)cg.idx * 16u];
            const uint8_t* v = &plan.sv[(size_t)cg.idx * 16u];
            if (cg.lc == 16u) {
                qnhot::detail::interleave_uv16(u, v, cg.dst);
            } else {
                for (uint32_t i = 0; i < cg.lc; ++i) { cg.dst[2u * i] = u[i]; cg.dst[2u * i + 1u] = v[i]; }
            }
        }
    }
    *tags_out = tags;
    *batches_out = batches;
    return DEC_OK;
}

template <bool NV12, int ALGO>
inline int decode_slice_any(const Header& h, const SliceView& sv, uint8_t* dst, int unpack,
                            uint32_t* tags_out, uint32_t* batches_out) {
    *tags_out = 0; *batches_out = 0;
    const bool fast = ((h.width % 32u) == 0u) && ((h.height & 1u) == 0u);
#if defined(__SSE2__)
    if (unpack == UNPACK_SIMD && fast) {
        if (ALGO == 0) return fast_continuous_slice<NV12>(h, sv, dst, tags_out);
        return fast_batch_slice<NV12, ALGO>(h, sv, dst, tags_out, batches_out);
    }
    if (unpack == UNPACK_SIMD) return generic_slice<NV12, UNPACK_SIMD, ALGO>(h, sv, dst, tags_out, batches_out);
#endif
    if (unpack == UNPACK_SCALAR) return generic_slice<NV12, UNPACK_SCALAR, ALGO>(h, sv, dst, tags_out, batches_out);
    return DEC_ERR_UNSUPPORTED;
}

struct DecStats { uint32_t tags = 0, batches = 0; };

template <bool NV12>
inline int decode_slice_view(const Header& h, const SliceView& sv, uint8_t* dst, int unpack, int algo,
                             uint32_t* tags_out, uint32_t* batches_out) {
    *tags_out = 0; *batches_out = 0;
    if (h.mode == MODE_CONTINUOUS) {
        if (algo != ALGO_NORMAL) return DEC_ERR_UNSUPPORTED;
        return decode_slice_any<NV12, 0>(h, sv, dst, unpack, tags_out, batches_out);
    }
    if (h.mode == MODE_EXPLICIT) {
        if (algo != ALGO_NORMAL) return DEC_ERR_UNSUPPORTED;
        return decode_slice_any<NV12, 1>(h, sv, dst, unpack, tags_out, batches_out);
    }
    if (algo == ALGO_NORMAL) return decode_slice_any<NV12, 2>(h, sv, dst, unpack, tags_out, batches_out);
    if (algo == ALGO_PREFIX) return decode_slice_any<NV12, 3>(h, sv, dst, unpack, tags_out, batches_out);
    return DEC_ERR_UNSUPPORTED;
}

template <bool NV12>
inline int decode_layout(const uint8_t* src, size_t src_size, uint8_t* dst, size_t dst_size,
                         uint32_t W, uint32_t H, int unpack, int algo, DecStats* stats) {
    Header h;
    int e = parse_header(src, src_size, W, H, &h);
    if (e != DEC_OK) return e;
    if (!dst) return DEC_ERR_ARGUMENT;
    const uint32_t cw = (W + 1u) / 2u, ch = (H + 1u) / 2u;
    const size_t need = (size_t)W * H + 2u * (size_t)cw * ch;
    if (dst_size < need) return DEC_ERR_CAPACITY;
    uint32_t total_tags = 0, total_batches = 0;
    for (int i = 0; i < h.slices; ++i) {
        SliceView sv;
        e = get_slice_view(h, src, (uint32_t)i, &sv);
        if (e != DEC_OK) return e;
        uint32_t t = 0, b = 0;
        e = decode_slice_view<NV12>(h, sv, dst, unpack, algo, &t, &b);
        if (e != DEC_OK) return e;
        total_tags += t; total_batches += b;
    }
    if (total_tags != h.total_tags) return DEC_ERR_CORRUPT;
    if (stats) { stats->tags = total_tags; stats->batches = total_batches; }
    return DEC_OK;
}

template <bool NV12>
inline int decode_slice_layout(const uint8_t* src, size_t src_size, uint32_t slice_idx,
                               uint8_t* dst, size_t dst_size, uint32_t W, uint32_t H,
                               int unpack, int algo, DecStats* stats) {
    Header h;
    int e = parse_header(src, src_size, W, H, &h);
    if (e != DEC_OK) return e;
    if (!dst) return DEC_ERR_ARGUMENT;
    const uint32_t cw = (W + 1u) / 2u, ch = (H + 1u) / 2u;
    const size_t need = (size_t)W * H + 2u * (size_t)cw * ch;
    if (dst_size < need) return DEC_ERR_CAPACITY;
    if (slice_idx >= (uint32_t)h.slices) return DEC_ERR_ARGUMENT;
    SliceView sv;
    e = get_slice_view(h, src, slice_idx, &sv);
    if (e != DEC_OK) return e;
    uint32_t t = 0, b = 0;
    e = decode_slice_view<NV12>(h, sv, dst, unpack, algo, &t, &b);
    if (e != DEC_OK) return e;
    uint32_t pcount = 0, fcount = 0; uint64_t tb = 0;
    count_slice_geo(W, H, sv.row_start, sv.row_end, &pcount, &fcount, &tb);
    const uint32_t expect = h.mode == MODE_EXPLICIT ? pcount : fcount;
    if (t != expect) return DEC_ERR_CORRUPT;
    if (stats) { stats->tags = t; stats->batches = b; }
    return DEC_OK;
}

inline int decode(const uint8_t* src, size_t src_size, uint8_t* dst, size_t dst_size,
                  uint32_t W, uint32_t H, int layout, int unpack, int algo = ALGO_NORMAL,
                  DecStats* stats = nullptr) {
    if (layout == LAYOUT_NV12) return decode_layout<true>(src, src_size, dst, dst_size, W, H, unpack, algo, stats);
    if (layout == LAYOUT_I420) return decode_layout<false>(src, src_size, dst, dst_size, W, H, unpack, algo, stats);
    return DEC_ERR_UNSUPPORTED;
}

inline int decode_nv12(const uint8_t* src, size_t src_size, uint8_t* dst, size_t dst_size,
                       uint32_t W, uint32_t H, int unpack, int algo = ALGO_NORMAL, DecStats* stats = nullptr) {
    return decode(src, src_size, dst, dst_size, W, H, LAYOUT_NV12, unpack, algo, stats);
}

inline int decode_i420(const uint8_t* src, size_t src_size, uint8_t* dst, size_t dst_size,
                       uint32_t W, uint32_t H, int unpack, int algo = ALGO_NORMAL, DecStats* stats = nullptr) {
    return decode(src, src_size, dst, dst_size, W, H, LAYOUT_I420, unpack, algo, stats);
}

inline int decode_slice(const uint8_t* src, size_t src_size, uint32_t slice_idx,
                        uint8_t* dst, size_t dst_size, uint32_t W, uint32_t H, int layout,
                        int unpack, int algo = ALGO_NORMAL, DecStats* stats = nullptr) {
    if (layout == LAYOUT_NV12) return decode_slice_layout<true>(src, src_size, slice_idx, dst, dst_size, W, H, unpack, algo, stats);
    if (layout == LAYOUT_I420) return decode_slice_layout<false>(src, src_size, slice_idx, dst, dst_size, W, H, unpack, algo, stats);
    return DEC_ERR_UNSUPPORTED;
}

// Parse-only implicit-batch locator for full geometry: records the absolute
// stream offset of every batch tag block and validates that payload lengths
// lead to the next batch / end of slice.  Returns the number of batches.
inline int locate_batches(const uint8_t* src, size_t src_size, uint32_t W, uint32_t H,
                          uint32_t* offsets, size_t cap, size_t* out_count, uint32_t* out_tags = nullptr) {
    Header h;
    const int e0 = parse_header(src, src_size, W, H, &h);
    if (e0 != DEC_OK) return e0;
    if (h.mode != MODE_IMPLICIT) return DEC_ERR_UNSUPPORTED;
    if ((W % 32u) != 0u || (H & 1u) != 0u) return DEC_ERR_UNSUPPORTED;
    size_t count = 0; uint32_t tags = 0;
    for (int si = 0; si < h.slices; ++si) {
        SliceView sv;
        const int ev = get_slice_view(h, src, (uint32_t)si, &sv);
        if (ev != DEC_OK) return ev;
        const uint32_t groups_x = W / 32u;
        uint32_t remaining = ((sv.row_end - sv.row_start) / 2u) * groups_x * 6u;
        const uint8_t* q = sv.p;
        const uint8_t* const end = sv.end;
        while (remaining > 0u) {
            if (count >= cap) return DEC_ERR_CAPACITY;
            offsets[count++] = (uint32_t)(q - src);
            const uint32_t cnt = remaining < (uint32_t)h.batch_n ? remaining : (uint32_t)h.batch_n;
            if ((size_t)(end - q) < (size_t)cnt) return DEC_ERR_TRUNCATED;
            uint32_t acc = 0;
            for (uint32_t i = 0; i < cnt; ++i) {
                const int l = len_from_tag(q[i]);
                if (l < 0) return DEC_ERR_CORRUPT;
                acc += (uint32_t)l;
            }
            q += cnt;
            if ((size_t)(end - q) < (size_t)acc) return DEC_ERR_TRUNCATED;
            q += acc; remaining -= cnt; tags += cnt;
        }
        if (q != end) return DEC_ERR_TRAILING;
    }
    if (tags != h.total_tags) return DEC_ERR_CORRUPT;
    if (out_count) *out_count = count;
    if (out_tags) *out_tags = tags;
    return DEC_OK;
}


} // namespace qnts

#endif // QN_TAGSEP_HPP