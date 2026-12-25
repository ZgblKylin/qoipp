// Correctness, trace and robustness checks for the strict single-pass decoder.
// Covers fastpath <-> hotpath <-> strict cross-checks on all unpack modes,
// capacity/error paths, truncation/mutation fuzz, and trace assertions that a
// strict decode visits every tag once, writes each output byte once and writes
// the dictionary once per durable block (including INDEX-free streams).
#include "qoi_next_proto.h"
#include "qn_fast_decode.hpp"
#define QNSP_TRACE 1
#include "qn_sp_decode.hpp"
#include "qn_hot_decode.hpp"
#include "qn_fast_encode.hpp"
#include "qnsp_index.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

#include "bench_image.hpp"
#include "qoypp_bench_image.hpp"

struct QnspTraceState {
    bool active = false;
    const uint8_t* dst = nullptr;
    size_t need = 0;
    std::vector<const uint8_t*> tags;
    std::vector<std::pair<const uint8_t*, size_t> > outs;
    uint64_t dict_writes[3] = {0, 0, 0};
    uint64_t out_bytes = 0;
    uint64_t out_ignored = 0;
};

static QnspTraceState g_qnsp_trace;

extern "C" void qnsp_trace_tag(const uint8_t* p) {
    if (g_qnsp_trace.active) g_qnsp_trace.tags.push_back(p);
}
extern "C" void qnsp_trace_out(const uint8_t* p, size_t n) {
    if (!g_qnsp_trace.active) return;
    const uintptr_t a = (uintptr_t)p;
    const uintptr_t lo = (uintptr_t)g_qnsp_trace.dst;
    const uintptr_t hi = lo + g_qnsp_trace.need;
    if (a >= lo && a + n <= hi) {
        g_qnsp_trace.outs.push_back(std::make_pair(p, n));
        g_qnsp_trace.out_bytes += n;
    } else {
        g_qnsp_trace.out_ignored++;
    }
}
extern "C" void qnsp_trace_dict(int dict_kind, const uint8_t* vals) {
    (void)vals;
    if (g_qnsp_trace.active && dict_kind >= 0 && dict_kind < 3) g_qnsp_trace.dict_writes[dict_kind]++;
}

namespace {

enum Fmt { F_RGB24 = 0, F_I420 = 1, F_NV12 = 2 };

const char* fmt_name(int f) {
    return f == F_RGB24 ? "rgb24" : (f == F_I420 ? "i420" : "nv12");
}

struct Frame {
    uint32_t w = 0, h = 0;
    int fmt = F_RGB24;
    std::vector<uint8_t> raw;
};

std::size_t frame_size(int fmt, uint32_t w, uint32_t h) {
    if (fmt == F_RGB24) return (std::size_t)w * h * 3u;
    const uint32_t cw = (w + 1u) / 2u, ch = (h + 1u) / 2u;
    return (std::size_t)w * h + 2u * (std::size_t)cw * ch;
}

uint32_t g_rng = 0x12345678u;
uint32_t rng32() {
    g_rng ^= g_rng << 13; g_rng ^= g_rng >> 17; g_rng ^= g_rng << 5;
    return g_rng;
}

// Deterministic row-block generator: block boundaries at multiples of 16 cover
// the encoder's 16-sample blocks and tails for arbitrary widths.
void fill_plane(uint8_t* p, uint32_t w, uint32_t h, std::size_t stride, uint32_t seed) {
    g_rng = seed ? seed : 1u;
    for (uint32_t y = 0; y < h; ++y) {
        uint8_t* row = p + (std::size_t)y * stride;
        for (uint32_t x = 0; x < w; x += 16u) {
            const uint32_t len = (w - x) < 16u ? (w - x) : 16u;
            const uint32_t mode = rng32() & 7u;
            uint8_t* o = row + x;
            if (mode == 0u) {
                const uint8_t c = (uint8_t)rng32();
                for (uint32_t i = 0; i < len; ++i) o[i] = c;
            } else if (mode == 1u) {
                uint8_t v = x ? row[x - 1u] : (y ? p[(std::size_t)(y - 1u) * stride + 0u] : 0u);
                for (uint32_t i = 0; i < len; ++i) {
                    v = (uint8_t)(v + (int)(rng32() % 4u) - 2);
                    o[i] = v;
                }
            } else if (mode == 2u) {
                uint8_t v = x ? row[x - 1u] : (uint8_t)rng32();
                for (uint32_t i = 0; i < len; ++i) {
                    v = (uint8_t)(v + (int)(rng32() % 17u) - 8);
                    o[i] = v;
                }
            } else if (mode == 3u) {
                for (uint32_t i = 0; i < len; ++i) o[i] = (uint8_t)rng32();
            } else if (mode == 4u && x >= 16u && len == 16u) {
                std::memcpy(o, row + x - 16u, len);
            } else if (mode == 5u && y > 0u && len == 16u) {
                std::memcpy(o, p + (std::size_t)(y - 1u) * stride + x, len);
            } else if (mode == 6u) {
                uint8_t v = x ? row[x - 1u] : 0u;
                for (uint32_t i = 0; i < len; ++i) { v++; o[i] = v; }
            } else {
                const uint8_t c = (uint8_t)(rng32() & 0xFFu);
                for (uint32_t i = 0; i < len; ++i) o[i] = (uint8_t)(c + i);
            }
        }
    }
}

void fill_frame(Frame& f, int pattern) {
    f.raw.assign(frame_size(f.fmt, f.w, f.h), 0u);
    const uint32_t cw = (f.w + 1u) / 2u, ch = (f.h + 1u) / 2u;
    if (pattern == 0) {
        return;  // all zero: RUN-only path
    }
    if (f.fmt == F_RGB24) {
        std::vector<uint8_t> r((std::size_t)f.w * f.h), g(r.size()), b(r.size());
        fill_plane(r.data(), f.w, f.h, f.w, 0x9E3779B1u + (uint32_t)pattern);
        fill_plane(g.data(), f.w, f.h, f.w, 0x85EBCA77u + (uint32_t)pattern);
        fill_plane(b.data(), f.w, f.h, f.w, 0xC2B2AE3Du + (uint32_t)pattern);
        for (std::size_t i = 0; i < r.size(); ++i) {
            f.raw[3u * i + 0u] = r[i];
            f.raw[3u * i + 1u] = g[i];
            f.raw[3u * i + 2u] = b[i];
        }
    } else {
        fill_plane(f.raw.data(), f.w, f.h, f.w, 0x27D4EB2Fu + (uint32_t)pattern);
        std::vector<uint8_t> u((std::size_t)cw * ch), v(u.size());
        fill_plane(u.data(), cw, ch, cw, 0x165667B1u + (uint32_t)pattern);
        fill_plane(v.data(), cw, ch, cw, 0xD3A2646Cu + (uint32_t)pattern);
        uint8_t* dst = f.raw.data() + (std::size_t)f.w * f.h;
        if (f.fmt == F_I420) {
            std::memcpy(dst, u.data(), u.size());
            std::memcpy(dst + u.size(), v.data(), v.size());
        } else {
            for (std::size_t i = 0; i < u.size(); ++i) {
                dst[2u * i + 0u] = u[i];
                dst[2u * i + 1u] = v[i];
            }
        }
    }
}

void bind_desc(qn_desc& d, const Frame& f, uint8_t* data, const qn_options& opt) {
    std::memset(&d, 0, sizeof d);
    d.width = f.w; d.height = f.h; d.options = opt;
    d.format = f.fmt == F_RGB24 ? QN_FMT_RGB24 : (f.fmt == F_I420 ? QN_FMT_I420 : QN_FMT_NV12);
    const uint32_t cw = (f.w + 1u) / 2u, ch = (f.h + 1u) / 2u;
    if (f.fmt == F_RGB24) {
        d.planes[0].data = data;
        d.planes[0].stride = (std::size_t)f.w * 3u;
        d.planes[0].capacity = f.raw.size();
    } else if (f.fmt == F_I420) {
        const std::size_t ys = (std::size_t)f.w * f.h, cs = (std::size_t)cw * ch;
        d.planes[0].data = data; d.planes[0].stride = f.w; d.planes[0].capacity = ys;
        d.planes[1].data = data + ys; d.planes[1].stride = cw; d.planes[1].capacity = cs;
        d.planes[2].data = data + ys + cs; d.planes[2].stride = cw; d.planes[2].capacity = cs;
    } else {
        const std::size_t ys = (std::size_t)f.w * f.h, cs = (std::size_t)cw * ch * 2u;
        d.planes[0].data = data; d.planes[0].stride = f.w; d.planes[0].capacity = ys;
        d.planes[1].data = data + ys; d.planes[1].stride = (std::size_t)cw * 2u; d.planes[1].capacity = cs;
    }
}

int fast_decode(int fmt, const uint8_t* src, std::size_t n, uint8_t* dst, std::size_t cap,
                uint32_t w, uint32_t h, int unpack, int dict) {
    if (fmt == F_RGB24) return qnfast::decode_rgb24(src, n, dst, cap, w, h, unpack, dict);
    if (fmt == F_I420) return qnfast::decode_i420(src, n, dst, cap, w, h, unpack, dict);
    return qnfast::decode_nv12(src, n, dst, cap, w, h, unpack, dict);
}

int hot_decode(int fmt, const uint8_t* src, std::size_t n, uint8_t* dst, std::size_t cap,
                uint32_t w, uint32_t h, int unpack, int dict) {
    if (fmt == F_RGB24) return qnhot::decode_rgb24(src, n, dst, cap, w, h, unpack, dict);
    if (fmt == F_I420) return qnhot::decode_i420(src, n, dst, cap, w, h, unpack, dict);
    return qnhot::decode_nv12(src, n, dst, cap, w, h, unpack, dict);
}

int sp_decode(int fmt, const uint8_t* src, std::size_t n, uint8_t* dst, std::size_t cap,
              uint32_t w, uint32_t h, int unpack, int dict) {
    if (fmt == F_RGB24) return qnsp::decode_rgb24(src, n, dst, cap, w, h, unpack, dict);
    if (fmt == F_I420) return qnsp::decode_i420(src, n, dst, cap, w, h, unpack, dict);
    return qnsp::decode_nv12(src, n, dst, cap, w, h, unpack, dict);
}

int g_checks = 0;
int g_fail = 0;

void check(bool cond, const std::string& what) {
    g_checks++;
    if (!cond) {
        g_fail++;
        if (g_fail <= 100) std::printf("FAIL: %s\n", what.c_str());
    }
}

struct Stream {
    std::vector<uint8_t> bytes;
    std::size_t size = 0;
};

void encode_stream(const Frame& f, qn_options opt, Stream& s) {
    qn_desc d;
    bind_desc(d, f, const_cast<uint8_t*>(f.raw.data()), opt);
    std::size_t bound = qn_encode_bound(&d);
    if (bound == 0) { check(false, "encode_bound failed"); return; }
    s.bytes.assign(bound, 0xA5u);
    std::size_t n = 0;
    const int e = qn_encode(&d, s.bytes.data(), s.bytes.size(), &n);
    check(e == QN_OK, std::string("qn_encode status ") + qn_error_str(e) + " " + fmt_name(f.fmt));
    s.size = n;
    s.bytes.resize(n);
}

void check_fast_encode(const Frame& f, const Stream& proto, int dict, const std::string& tag, const char* dname) {
    const std::size_t cap = 32u + f.raw.size() + f.raw.size() / 16u + 128u;
    std::vector<uint8_t> out(cap, 0xA5u);
    std::size_t n = 0;
    int e;
    if (f.fmt == F_RGB24) e = qnfast::encode_rgb24(f.raw.data(), f.w, f.h, out.data(), out.size(), &n, dict);
    else if (f.fmt == F_I420) e = qnfast::encode_i420(f.raw.data(), f.w, f.h, out.data(), out.size(), &n, dict);
    else e = qnfast::encode_nv12(f.raw.data(), f.w, f.h, out.data(), out.size(), &n, dict);
    check(e == qnfast::DEC_OK, std::string("fast encode status ") + tag + " " + fmt_name(f.fmt) + " " + dname);
    check(n == proto.size && n <= out.size() && std::memcmp(out.data(), proto.bytes.data(), proto.size) == 0,
          std::string("fast encode bit-exact ") + tag + " " + fmt_name(f.fmt) + " " + dname);
    if (proto.size > 0u) {
        if (f.fmt == F_RGB24) e = qnfast::encode_rgb24(f.raw.data(), f.w, f.h, out.data(), proto.size - 1u, &n, dict);
        else if (f.fmt == F_I420) e = qnfast::encode_i420(f.raw.data(), f.w, f.h, out.data(), proto.size - 1u, &n, dict);
        else e = qnfast::encode_nv12(f.raw.data(), f.w, f.h, out.data(), proto.size - 1u, &n, dict);
        check(e == qnfast::DEC_ERR_CAPACITY, std::string("fast encode capacity ") + tag + " " + fmt_name(f.fmt));
    }
}

void verify_frame(const Frame& f, const std::string& tag, bool photo) {
    qn_options opt; qn_options_default(&opt);
    Stream direct, fifo, none;
    encode_stream(f, opt, direct);
    qn_options fo = opt; fo.dict = QN_DICT_FIFO;
    encode_stream(f, fo, fifo);
    qn_options no = opt; no.dict = QN_DICT_NONE;
    encode_stream(f, no, none);
    const Stream* streams[3] = {&direct, &fifo, &none};
    const char* snames[3] = {"direct", "fifo", "none"};
    const int dicts[3] = {QN_DICT_DIRECT, QN_DICT_FIFO, QN_DICT_NONE};
    check_fast_encode(f, direct, QN_DICT_DIRECT, tag, "direct");
    check_fast_encode(f, none, QN_DICT_NONE, tag, "none");

    // Prototype decode cross-check (byte-exact output).
    for (int k = 0; k < 3; ++k) {
        const Stream& s = *streams[k];
        qn_options dobj; qn_options_default(&dobj); dobj.dict = (uint8_t)dicts[k];
        std::vector<uint8_t> dec(f.raw.size(), 0xCCu);
        qn_desc dd; bind_desc(dd, f, dec.data(), dobj);
        std::size_t consumed = 0;
        int e = qn_decode(s.bytes.data(), s.size, &dd, &consumed);
        check(e == QN_OK && consumed == s.size && dec == f.raw,
              "proto decode " + tag + " " + fmt_name(f.fmt) + " " + snames[k]);
    }

    // Dedicated decoder: all unpack variants on their matching dictionary stream.
    for (int di = 0; di < 3; ++di) {
        const Stream& s = *streams[di];
        const int dict = dicts[di];
        for (int u = 0; u <= 2; ++u) {
            std::vector<uint8_t> dec(f.raw.size(), 0xCCu);
            int e = fast_decode(f.fmt, s.bytes.data(), s.size, dec.data(), dec.size(), f.w, f.h, u, dict);
            check(e == qnfast::DEC_OK && dec == f.raw,
                  "fast decode " + tag + " " + fmt_name(f.fmt) + " " + qnfast::unpack_kind_name(u) + " " + snames[di] +
                  (e == qnfast::DEC_OK ? "" : std::string(" err=") + qnfast::decode_status_name(e)));
            // Cross-check: dedicated output equals prototype output (already both equal raw).
            if (e == qnfast::DEC_OK && dec != f.raw) check(false, "dedicated mismatch " + tag);
            std::vector<uint8_t> hdec(f.raw.size(), 0x55u);
            const int he = hot_decode(f.fmt, s.bytes.data(), s.size, hdec.data(), hdec.size(), f.w, f.h, u, dict);
            check(he == qnfast::DEC_OK && hdec == f.raw,
                  "hot decode " + tag + " " + fmt_name(f.fmt) + " " + qnfast::unpack_kind_name(u) + " " + snames[di] +
                  (he == qnfast::DEC_OK ? "" : std::string(" err=") + qnhot::decode_status_name(he)));
            check(he == e && hdec == dec, std::string("hot==fast ") + tag + " " + fmt_name(f.fmt) + " " + qnfast::unpack_kind_name(u) + " " + snames[di]);
            std::vector<uint8_t> sdec(f.raw.size(), 0x3Cu);
            const int se = sp_decode(f.fmt, s.bytes.data(), s.size, sdec.data(), sdec.size(), f.w, f.h, u, dict);
            check(se == qnfast::DEC_OK && sdec == f.raw,
                  "strict decode " + tag + " " + fmt_name(f.fmt) + " " + qnfast::unpack_kind_name(u) + " " + snames[di] +
                  (se == qnfast::DEC_OK ? "" : std::string(" err=") + qnsp::decode_status_name(se)));
            check(se == e && sdec == dec, std::string("strict==fast ") + tag + " " + fmt_name(f.fmt) + " " + qnfast::unpack_kind_name(u) + " " + snames[di]);
            if (photo) continue;
            // Capacity must be enforced.
            e = fast_decode(f.fmt, s.bytes.data(), s.size, dec.data(), dec.size() - 1u, f.w, f.h, u, dict);
            check(e == qnfast::DEC_ERR_CAPACITY, "capacity check " + tag + " " + fmt_name(f.fmt));
            const int hc = hot_decode(f.fmt, s.bytes.data(), s.size, hdec.data(), hdec.size() - 1u, f.w, f.h, u, dict);
            check(hc == qnfast::DEC_ERR_CAPACITY, "hot capacity check " + tag + " " + fmt_name(f.fmt));
            const int sc = sp_decode(f.fmt, s.bytes.data(), s.size, sdec.data(), sdec.size() - 1u, f.w, f.h, u, dict);
            check(sc == qnfast::DEC_ERR_CAPACITY, "strict capacity check " + tag + " " + fmt_name(f.fmt));
        }
    }
    if (!photo) {
        // Error-path checks on the default stream.
        std::vector<uint8_t> dec(f.raw.size(), 0xCCu);
        auto expect_err = [&](std::vector<uint8_t> bad, int u, const std::string& what) {
            int e = fast_decode(f.fmt, bad.data(), bad.size(), dec.data(), dec.size(), f.w, f.h, u, QN_DICT_DIRECT);
            check(e != qnfast::DEC_OK, "expected error: " + what + " " + tag);
            std::vector<uint8_t> hdec(f.raw.size(), 0x77u);
            int he = hot_decode(f.fmt, bad.data(), bad.size(), hdec.data(), hdec.size(), f.w, f.h, u, QN_DICT_DIRECT);
            check(he == e, "hot error status matches fast: " + what + " " + tag + " " + qnfast::decode_status_name(e) + " vs " + qnhot::decode_status_name(he));
            std::vector<uint8_t> sdec(f.raw.size(), 0x33u);
            int se = sp_decode(f.fmt, bad.data(), bad.size(), sdec.data(), sdec.size(), f.w, f.h, u, QN_DICT_DIRECT);
            check(se == e, "strict error status matches fast: " + what + " " + tag + " " + qnfast::decode_status_name(e) + " vs " + qnsp::decode_status_name(se));
        };
        {
            std::vector<uint8_t> bad = direct.bytes;
            if (!bad.empty()) bad[0] ^= 1u;
            expect_err(bad, 2, "magic");
        }
        {
            std::vector<uint8_t> bad = direct.bytes; bad[4] = 2u;
            expect_err(bad, 2, "version");
        }
        {
            std::vector<uint8_t> bad = direct.bytes; bad[16] ^= 8u;
            expect_err(bad, 2, "rgb_transform flag");
        }
        {
            std::vector<uint8_t> bad = direct.bytes; bad[20] = 1u;
            expect_err(bad, 2, "slice_rows");
        }
        {
            std::vector<uint8_t> bad = direct.bytes; bad[24] ^= 1u;
            expect_err(bad, 2, "total_tags");
        }
        {
            std::vector<uint8_t> bad = direct.bytes;
            if (bad.size() > 1) bad.pop_back();
            expect_err(bad, 2, "truncated");
        }
        {
            std::vector<uint8_t> bad = direct.bytes; bad.push_back(0u);
            expect_err(bad, 2, "trailing");
        }
        {
            // First full block tag lives at offset 32 for these sizes; if the first
            // block is a tail, skip this mutation (no tag byte exists).
            const std::size_t first = 32u;
            const bool has_full = (f.w >= (f.fmt == F_RGB24 ? 16u : 32u));
            if (has_full && direct.bytes.size() > first) {
                {
                    std::vector<uint8_t> bad = direct.bytes; bad[first] = 0x04u;
                    expect_err(bad, 2, "invalid tag 0x04");
                }
                {
                    std::vector<uint8_t> bad = direct.bytes; bad[first] = 0x40u;
                    int e = fast_decode(f.fmt, bad.data(), bad.size(), dec.data(), dec.size(), f.w, f.h, 2, QN_DICT_DIRECT);
                    check(e == qnfast::DEC_ERR_INDEX, "index-uninitialized " + tag);
                    std::vector<uint8_t> hdec(f.raw.size(), 0x77u);
                    int he = hot_decode(f.fmt, bad.data(), bad.size(), hdec.data(), hdec.size(), f.w, f.h, 2, QN_DICT_DIRECT);
                    check(he == qnfast::DEC_ERR_INDEX, "hot index-uninitialized " + tag);
                    std::vector<uint8_t> sdec(f.raw.size(), 0x33u);
                    int se = sp_decode(f.fmt, bad.data(), bad.size(), sdec.data(), sdec.size(), f.w, f.h, 2, QN_DICT_DIRECT);
                    check(se == qnfast::DEC_ERR_INDEX, "strict index-uninitialized " + tag);
                }
            }
        }
    }
}

void make_generated_photo(Frame& f, int fmt, uint32_t dim) {
    f.w = dim; f.h = dim; f.fmt = fmt;
    if (fmt == F_RGB24) {
        const std::vector<qoipp_bench::image_spec> specs = qoipp_bench::image_specs();
        for (std::size_t i = 0; i < specs.size(); ++i) {
            if (specs[i].id == "photo_3ch") {
                qoipp_bench::image_case img = qoipp_bench::generate_image(specs[i], dim);
                f.raw = img.pixels;
                break;
            }
        }
    } else {
        const std::vector<qoypp_bench::image_spec> specs = qoypp_bench::image_specs();
        for (std::size_t i = 0; i < specs.size(); ++i) {
            if (specs[i].id == "photo") {
                const qoypp_bench::planar_image p = qoypp_bench::generate_planar(specs[i], dim, dim);
                const qoypp_bench::layout_image li = qoypp_bench::make_layout_image(
                    p, fmt == F_I420 ? qoypp_bench::layout_kind::yuv420p : qoypp_bench::layout_kind::nv12);
                f.raw.clear();
                f.raw.insert(f.raw.end(), li.y.begin(), li.y.end());
                if (fmt == F_I420) {
                    f.raw.insert(f.raw.end(), li.u.begin(), li.u.end());
                    f.raw.insert(f.raw.end(), li.v.begin(), li.v.end());
                } else {
                    f.raw.insert(f.raw.end(), li.uv.begin(), li.uv.end());
                }
                break;
            }
        }
    }
    if (f.raw.size() != frame_size(fmt, dim, dim)) {
        std::fprintf(stderr, "photo fixture generation failed\n");
        std::exit(2);
    }
}


void make_generated_yuv(Frame& f, const char* content, int fmt, uint32_t dim) {
    f.w = dim; f.h = dim; f.fmt = fmt;
    const std::vector<qoypp_bench::image_spec> specs = qoypp_bench::image_specs();
    for (std::size_t i = 0; i < specs.size(); ++i) {
        if (specs[i].id == content) {
            const qoypp_bench::planar_image p = qoypp_bench::generate_planar(specs[i], dim, dim);
            const qoypp_bench::layout_image li = qoypp_bench::make_layout_image(
                p, fmt == F_I420 ? qoypp_bench::layout_kind::yuv420p : qoypp_bench::layout_kind::nv12);
            f.raw.clear();
            f.raw.insert(f.raw.end(), li.y.begin(), li.y.end());
            if (fmt == F_I420) {
                f.raw.insert(f.raw.end(), li.u.begin(), li.u.end());
                f.raw.insert(f.raw.end(), li.v.begin(), li.v.end());
            } else {
                f.raw.insert(f.raw.end(), li.uv.begin(), li.uv.end());
            }
            break;
        }
    }
    if (f.raw.size() != frame_size(fmt, dim, dim)) {
        std::fprintf(stderr, "fixture generation failed for %s\n", content);
        std::exit(2);
    }
}

bool load_raw_frame(Frame& f, const std::string& path, int fmt, uint32_t w, uint32_t h) {
    f.w = w; f.h = h; f.fmt = fmt;
    std::ifstream in(path.c_str(), std::ios::binary);
    if (!in) return false;
    f.raw.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    return f.raw.size() == frame_size(fmt, w, h);
}

// Exhaustive truncation and sampled single-bit mutation: the hot decoder must
// agree with the fastpath decoder on the status code for every variant, and on
// output whenever both succeed.  Exercises the inlined payload bounds branches.
void fuzz_status_equivalence(const Frame& f, const Stream& direct, const Stream& fifo, const Stream& none) {
    const Stream* streams[3] = {&direct, &fifo, &none};
    const int dicts[3] = {QN_DICT_DIRECT, QN_DICT_FIFO, QN_DICT_NONE};
    const char* snames[3] = {"direct", "fifo", "none"};
    std::vector<uint8_t> dec(f.raw.size()), hdec(f.raw.size()), sdec(f.raw.size());
    for (int k = 0; k < 3; ++k) {
        const std::vector<uint8_t>& s = streams[k]->bytes;
        for (std::size_t cut = 0; cut < s.size(); ++cut) {
            int e = fast_decode(f.fmt, s.data(), cut, dec.data(), dec.size(), f.w, f.h, 2, dicts[k]);
            int he = hot_decode(f.fmt, s.data(), cut, hdec.data(), hdec.size(), f.w, f.h, 2, dicts[k]);
            int se = sp_decode(f.fmt, s.data(), cut, sdec.data(), sdec.size(), f.w, f.h, 2, dicts[k]);
            check(e == he, std::string("fuzz truncate status ") + snames[k] + " cut=" + std::to_string(cut) +
                  " fast=" + qnfast::decode_status_name(e) + " hot=" + qnhot::decode_status_name(he));
            check(e == se, std::string("fuzz truncate strict status ") + snames[k] + " cut=" + std::to_string(cut) +
                  " fast=" + qnfast::decode_status_name(e) + " strict=" + qnsp::decode_status_name(se));
            check(e != qnfast::DEC_OK, std::string("fuzz truncate must fail ") + snames[k] + " cut=" + std::to_string(cut));
        }
    }
    const std::vector<uint8_t>& s = direct.bytes;
    for (std::size_t i = 0; i < s.size(); ++i) {
        for (int bit = 0; bit < 8; bit += 3) {
            std::vector<uint8_t> bad = s;
            bad[i] ^= (uint8_t)(1u << bit);
            int e = fast_decode(f.fmt, bad.data(), bad.size(), dec.data(), dec.size(), f.w, f.h, 2, QN_DICT_DIRECT);
            int he = hot_decode(f.fmt, bad.data(), bad.size(), hdec.data(), hdec.size(), f.w, f.h, 2, QN_DICT_DIRECT);
            int se = sp_decode(f.fmt, bad.data(), bad.size(), sdec.data(), sdec.size(), f.w, f.h, 2, QN_DICT_DIRECT);
            check(e == he, "fuzz mutate status i=" + std::to_string(i) + " bit=" + std::to_string(bit) +
                  " fast=" + qnfast::decode_status_name(e) + " hot=" + qnhot::decode_status_name(he));
            check(e == se, "fuzz mutate strict status i=" + std::to_string(i) + " bit=" + std::to_string(bit) +
                  " fast=" + qnfast::decode_status_name(e) + " strict=" + qnsp::decode_status_name(se));
            if (e == qnfast::DEC_OK) { check(dec == hdec, "fuzz mutate output i=" + std::to_string(i)); check(dec == sdec, "fuzz mutate strict output i=" + std::to_string(i)); }
        }
    }
}

const char* qnsp_dict_name(int d) { return d == qnsp::DICT_FIFO ? "fifo" : (d == qnsp::DICT_DIRECT ? "direct" : "none"); }

// Trace one full-geometry 4:2:0 SIMD decode of the strict decoder and verify:
//  - tag cursor events equal the full block count, start at payload[0] and strictly increase;
//  - delivered-output intervals are disjoint and cover the whole output exactly once;
//  - dictionary writes equal DIFF2+DIFF4+RAW for direct/fifo (zero for none).
void trace_check_420(const std::string& tag, bool nv12, const std::vector<uint8_t>& stream,
                     const std::vector<uint8_t>& raw, uint32_t W, uint32_t H, int dict) {
    const qnspx::StreamScan scan = qnspx::scan_420_full(stream, W, H);
    std::vector<uint8_t> out(raw.size(), 0x5Au);
    g_qnsp_trace = QnspTraceState();
    g_qnsp_trace.active = true;
    g_qnsp_trace.dst = out.data();
    g_qnsp_trace.need = out.size();
    const int e = nv12 ? qnsp::decode_nv12(stream.data(), stream.size(), out.data(), out.size(), W, H, qnsp::UNPACK_SIMD, dict)
                       : qnsp::decode_i420(stream.data(), stream.size(), out.data(), out.size(), W, H, qnsp::UNPACK_SIMD, dict);
    g_qnsp_trace.active = false;
    const QnspTraceState& tr = g_qnsp_trace;
    const std::string base = tag + " " + qnsp_dict_name(dict);
    check(e == qnsp::DEC_OK && out == raw, "trace decode " + base + (e == qnsp::DEC_OK ? "" : " status=" + std::string(qnsp::decode_status_name(e))));

    bool mono = tr.tags.size() == (size_t)scan.full_blocks;
    if (!tr.tags.empty()) {
        if (tr.tags.front() != stream.data() + 32u) mono = false;
        if (tr.tags.back() >= stream.data() + stream.size()) mono = false;
        for (size_t i = 1; i < tr.tags.size(); ++i) if (tr.tags[i] <= tr.tags[i - 1]) { mono = false; break; }
    }
    check(mono, "trace tag cursor strictly increasing/complete " + base);

    std::vector<std::pair<const uint8_t*, size_t> > iv = tr.outs;
    std::sort(iv.begin(), iv.end(), [](const std::pair<const uint8_t*, size_t>& a, const std::pair<const uint8_t*, size_t>& b) {
        return (uintptr_t)a.first < (uintptr_t)b.first;
    });
    uint64_t overlap = 0;
    uintptr_t prev_end = 0;
    for (size_t i = 0; i < iv.size(); ++i) {
        const uintptr_t a = (uintptr_t)iv[i].first;
        const uintptr_t b = a + iv[i].second;
        if (i > 0 && a < prev_end) overlap += (uint64_t)(prev_end - a);
        if (b > prev_end) prev_end = b;
    }
    check(overlap == 0, "trace output intervals disjoint " + base + " overlap=" + std::to_string(overlap));
    check(tr.out_bytes == (uint64_t)raw.size(), "trace output bytes complete " + base + " " + std::to_string(tr.out_bytes) + "/" + std::to_string(raw.size()));

    const uint64_t expect_dict = (dict == qnsp::DICT_NONE) ? 0u : scan.eligible_blocks();
    const uint64_t got_dict = tr.dict_writes[dict];
    check(got_dict == expect_dict, "trace dict writes " + base + " " + std::to_string(got_dict) + "/" + std::to_string(expect_dict));
    if (dict == qnsp::DICT_NONE) check(tr.dict_writes[1] == 0 && tr.dict_writes[2] == 0, "trace none has no dict writes " + base);

    std::printf("[trace] %-30s %-6s tags=%zu/%llu dict=%llu/%llu out_bytes=%llu/%zu intervals=%zu overlap=%llu ignored=%llu\n",
        tag.c_str(), qnsp_dict_name(dict), tr.tags.size(), (unsigned long long)scan.full_blocks,
        (unsigned long long)got_dict, (unsigned long long)expect_dict, (unsigned long long)tr.out_bytes, raw.size(),
        iv.size(), (unsigned long long)overlap, (unsigned long long)tr.out_ignored);
}

} // namespace

int main(int argc, char** argv) {
    const bool quick = (argc > 1 && std::strcmp(argv[1], "--quick") == 0);
    const uint32_t sizes[][2] = {
        {1, 1}, {2, 2}, {15, 1}, {16, 1}, {17, 1}, {31, 3}, {32, 2}, {33, 3},
        {37, 19}, {47, 3}, {48, 3}, {63, 5}, {64, 64}, {280, 175}
    };
    const int nfmt = quick ? 1 : 3;
    for (int fmt = 0; fmt < nfmt; ++fmt) {
        for (std::size_t si = 0; si < sizeof(sizes) / sizeof(sizes[0]); ++si) {
            Frame f; f.w = sizes[si][0]; f.h = sizes[si][1]; f.fmt = fmt;
            for (int pat = 0; pat < 3; ++pat) {
                fill_frame(f, pat);
                std::string tag = std::to_string(f.w) + "x" + std::to_string(f.h) + "/pat" + std::to_string(pat);
                verify_frame(f, tag, false);
            }
        }
    }
    if (!quick) {
        for (int fmt = 0; fmt < 3; ++fmt) {
            Frame f; make_generated_photo(f, fmt, 1024u);
            verify_frame(f, "generated-photo-1024", true);
            std::printf("[photo] %s verified (checks so far %d, failures %d)\n", fmt_name(fmt), g_checks, g_fail);
        }
        const char* contents[2] = {"ui", "noise"};
        for (int ci = 0; ci < 2; ++ci) {
            Frame f; make_generated_yuv(f, contents[ci], F_NV12, 1024u);
            verify_frame(f, std::string("generated-") + contents[ci] + "-1024/nv12", true);
            std::printf("[%s] nv12 verified (checks so far %d, failures %d)\n", contents[ci], g_checks, g_fail);
        }
        // Synthetic first-INDEX-position family: generated photo/nv12 1024x1024
        // with block k replaced by block k-1 (so it encodes as INDEX).  Every
        // variant is verified against fastpath/hotpath and traced for strict
        // single-pass semantics on direct, fifo and none.
        {
            const std::vector<qnspx::IndexVariant> variants = qnspx::make_photo_index_variants(1024u);
            const int dicts3[3] = {qnsp::DICT_DIRECT, qnsp::DICT_FIFO, qnsp::DICT_NONE};
            for (std::size_t vi = 0; vi < variants.size(); ++vi) {
                const qnspx::IndexVariant& v = variants[vi];
                Frame vf; vf.w = v.W; vf.h = v.H; vf.fmt = F_NV12; vf.raw = v.raw;
                verify_frame(vf, "synthetic-" + v.name, true);
                std::printf("[synthetic] %s verified (checks so far %d, failures %d)\n", v.name.c_str(), g_checks, g_fail);
                if (v.injected_block == 0u) {
                    check(v.scans[0].index == 0 && v.scans[1].index == 0, "synthetic noindex is INDEX-free " + v.name);
                } else {
                    check(v.scans[0].first_index_block == v.injected_block && v.scans[1].first_index_block == v.injected_block,
                          "synthetic first INDEX at block " + std::to_string(v.injected_block) + " " + v.name);
                }
                for (int d = 0; d < 3; ++d)
                    trace_check_420(v.name, true, v.streams[d], v.raw, v.W, v.H, dicts3[d]);
            }
        }
        const std::string real_dir = "bin/qoi-next-research/data/real";
        struct RealCase { const char* file; int fmt; uint32_t w, h; const char* tag; };
        const RealCase reals[] = {
            {"win_img28_nv12.raw", F_NV12, 3840, 2400, "real-win_img28/nv12"},
            {"win_img28_i420.raw", F_I420, 3840, 2400, "real-win_img28/i420"},
            {"win_img0_nv12.raw", F_NV12, 3840, 2400, "real-win_img0/nv12"},
            {"win_img0_i420.raw", F_I420, 3840, 2400, "real-win_img0/i420"},
            {"win_img50_nv12.raw", F_NV12, 280, 175, "real-win_img50/nv12"}
        };
        for (std::size_t ri = 0; ri < sizeof(reals) / sizeof(reals[0]); ++ri) {
            Frame f;
            if (!load_raw_frame(f, real_dir + "/" + reals[ri].file, reals[ri].fmt, reals[ri].w, reals[ri].h)) {
                check(false, std::string("cannot load real frame ") + reals[ri].file);
                continue;
            }
            verify_frame(f, reals[ri].tag, true);
            std::printf("[%s] verified (checks so far %d, failures %d)\n", reals[ri].tag, g_checks, g_fail);
            if (f.fmt != F_RGB24 && f.w % 32u == 0u && (f.h & 1u) == 0u) {
                qn_options opt; qn_options_default(&opt);
                qn_options fo = opt; fo.dict = QN_DICT_FIFO;
                qn_options no = opt; no.dict = QN_DICT_NONE;
                Stream tr[3];
                encode_stream(f, opt, tr[0]); encode_stream(f, fo, tr[1]); encode_stream(f, no, tr[2]);
                const int dk[3] = {qnsp::DICT_DIRECT, qnsp::DICT_FIFO, qnsp::DICT_NONE};
                for (int k = 0; k < 3; ++k) {
                    const qnspx::StreamScan sc = qnspx::scan_420_full(tr[k].bytes, f.w, f.h);
                    std::printf("[scan] %s %s index=%llu first_block=%s payload_off=%s\n", reals[ri].tag,
                        k == 0 ? "direct" : (k == 1 ? "fifo" : "none"), (unsigned long long)sc.index,
                        sc.index ? std::to_string((unsigned long long)sc.first_index_block).c_str() : "-",
                        sc.index ? std::to_string((unsigned long long)sc.first_index_payload_offset).c_str() : "-");
                    trace_check_420(reals[ri].tag, f.fmt == F_NV12, tr[k].bytes, f.raw, f.w, f.h, dk[k]);
                }
            }
        }
        {
            qn_options opt; qn_options_default(&opt);
            qn_options fo = opt; fo.dict = QN_DICT_FIFO;
            qn_options no = opt; no.dict = QN_DICT_NONE;
            Frame f; f.w = 64; f.h = 64; f.fmt = F_NV12; fill_frame(f, 2);
            Stream direct, fifo, none;
            encode_stream(f, opt, direct); encode_stream(f, fo, fifo); encode_stream(f, no, none);
            fuzz_status_equivalence(f, direct, fifo, none);
            std::printf("[fuzz] 64x64/nv12 pat2 truncate+mutate (checks so far %d, failures %d)\n", g_checks, g_fail);
            Frame r; r.w = 48; r.h = 3; r.fmt = F_RGB24; fill_frame(r, 1);
            Stream d2, f2, n2;
            encode_stream(r, opt, d2); encode_stream(r, fo, f2); encode_stream(r, no, n2);
            fuzz_status_equivalence(r, d2, f2, n2);
            std::printf("[fuzz] 48x3/rgb24 pat1 truncate+mutate (checks so far %d, failures %d)\n", g_checks, g_fail);
        }
    }
    std::printf("single_pass_test: %d checks, %d failures\n", g_checks, g_fail);
    return g_fail == 0 ? 0 : 1;
}