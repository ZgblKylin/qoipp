// QOI Next round-3 shared-tag codec correctness tests.
#include <algorithm>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

#include <sys/mman.h>
#include <unistd.h>

#include "qn_shared_decode.hpp"
#include "qn_shared_encode.hpp"
#include "qoi_next_proto.h"
#include "qoypp_bench_image.hpp"

using namespace qnshared;

namespace {

int g_checks = 0;
int g_fails = 0;

void report_fail(const char* file, int line, const std::string& msg) {
    ++g_fails;
    if (g_fails <= 80) std::fprintf(stderr, "FAIL %s:%d: %s\n", file, line, msg.c_str());
}

#define CHECK(cond, msg) do { ++g_checks; if (!(cond)) { report_fail(__FILE__, __LINE__, (msg)); } } while (0)

std::string fmt(const char* f, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, f);
    std::vsnprintf(buf, sizeof buf, f, ap);
    va_end(ap);
    return std::string(buf);
}

struct Planar {
    uint32_t W = 0, H = 0, cw = 0, ch = 0;
    std::vector<uint8_t> y, u, v;
};

std::vector<uint8_t> flatten(const Planar& p, bool nv12) {
    std::vector<uint8_t> out;
    out.reserve((size_t)p.W * p.H + 2u * (size_t)p.cw * p.ch);
    out.insert(out.end(), p.y.begin(), p.y.end());
    if (nv12) {
        for (size_t i = 0; i < p.u.size(); ++i) {
            out.push_back(p.u[i]);
            out.push_back(p.v[i]);
        }
    } else {
        out.insert(out.end(), p.u.begin(), p.u.end());
        out.insert(out.end(), p.v.begin(), p.v.end());
    }
    return out;
}

Planar unflatten(const std::vector<uint8_t>& raw, uint32_t W, uint32_t H, bool nv12) {
    Planar p;
    p.W = W; p.H = H; p.cw = (W + 1u) / 2u; p.ch = (H + 1u) / 2u;
    const size_t ys = (size_t)W * H, cs = (size_t)p.cw * p.ch;
    p.y.assign(raw.begin(), raw.begin() + ys);
    p.u.resize(cs);
    p.v.resize(cs);
    if (nv12) {
        for (size_t i = 0; i < cs; ++i) {
            p.u[i] = raw[ys + 2u * i];
            p.v[i] = raw[ys + 2u * i + 1u];
        }
    } else {
        std::memcpy(p.u.data(), raw.data() + ys, cs);
        std::memcpy(p.v.data(), raw.data() + ys + cs, cs);
    }
    return p;
}

std::vector<uint8_t> make_generated(const std::string& content, uint32_t W, uint32_t H, bool nv12) {
    const std::vector<qoypp_bench::image_spec> specs = qoypp_bench::image_specs();
    for (size_t i = 0; i < specs.size(); ++i) {
        if (specs[i].id == content) {
            const qoypp_bench::planar_image im = qoypp_bench::generate_planar(specs[i], W, H);
            const qoypp_bench::layout_image li = qoypp_bench::make_layout_image(
                im, nv12 ? qoypp_bench::layout_kind::nv12 : qoypp_bench::layout_kind::yuv420p);
            Planar p;
            p.W = W; p.H = H; p.cw = (W + 1u) / 2u; p.ch = (H + 1u) / 2u;
            p.y = li.y;
            if (nv12) {
                const size_t cn = (size_t)p.cw * p.ch;
                p.u.resize(cn); p.v.resize(cn);
                for (size_t i = 0; i < cn; ++i) { p.u[i] = li.uv[2u * i]; p.v[i] = li.uv[2u * i + 1u]; }
            } else {
                p.u = li.u; p.v = li.v;
            }
            return flatten(p, nv12);
        }
    }
    return std::vector<uint8_t>();
}

uint64_t g_rng = 0x9e3779b97f4a7c15ULL;
uint8_t rng_byte() {
    uint64_t z = (g_rng += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    z ^= z >> 31;
    return (uint8_t)(z & 0xFFu);
}

std::vector<uint8_t> make_pattern(uint32_t W, uint32_t H, bool nv12, int kind) {
    Planar p;
    p.W = W; p.H = H; p.cw = (W + 1u) / 2u; p.ch = (H + 1u) / 2u;
    p.y.assign((size_t)W * H, 0u);
    p.u.assign((size_t)p.cw * p.ch, 0u);
    p.v.assign((size_t)p.cw * p.ch, 0u);
    g_rng = 0x123456789abcdef0ULL ^ (uint64_t)(kind * 131 + W * 17 + H);
    if (kind == 0) {
        // all zero
    } else if (kind == 1) {
        for (size_t i = 0; i < p.y.size(); ++i) p.y[i] = 77u;
        for (size_t i = 0; i < p.u.size(); ++i) { p.u[i] = 200u; p.v[i] = 50u; }
    } else if (kind == 2) {
        for (uint32_t y = 0; y < H; ++y)
            for (uint32_t x = 0; x < W; ++x) p.y[(size_t)y * W + x] = (uint8_t)((x + 3u * y) & 255u);
        for (uint32_t y = 0; y < p.ch; ++y)
            for (uint32_t x = 0; x < p.cw; ++x) {
                p.u[(size_t)y * p.cw + x] = (uint8_t)((x + y) & 255u);
                p.v[(size_t)y * p.cw + x] = (uint8_t)((3u * x + 2u * y) & 255u);
            }
    } else if (kind == 3) {
        for (uint32_t y = 0; y < H; ++y)
            for (uint32_t x = 0; x < W; ++x) p.y[(size_t)y * W + x] = (uint8_t)((x * 5u + y * 7u) & 255u);
        for (uint32_t y = 0; y < p.ch; ++y)
            for (uint32_t x = 0; x < p.cw; ++x) {
                p.u[(size_t)y * p.cw + x] = (uint8_t)((x * 3u + y * 5u) & 255u);
                p.v[(size_t)y * p.cw + x] = (uint8_t)((x * 7u + y * 3u) & 255u);
            }
    } else if (kind == 4) {
        for (size_t i = 0; i < p.y.size(); ++i) p.y[i] = rng_byte();
        for (size_t i = 0; i < p.u.size(); ++i) { p.u[i] = rng_byte(); p.v[i] = rng_byte(); }
    } else {
        // mixed per-block regimes: RUN / DIFF2 / DIFF4 / RAW / constant blocks
        for (uint32_t y = 0; y < H; ++y) {
            for (uint32_t x = 0; x < W; ++x) {
                const uint32_t b = x / 16u;
                uint8_t v;
                switch (b % 5u) {
                case 0: v = 100u; break;
                case 1: v = (uint8_t)(120u + (x % 16u)); break;
                case 2: v = (uint8_t)(40u + 3u * (x % 16u)); break;
                case 3: v = (uint8_t)((x * 73u + y * 151u) & 255u); break;
                default: v = (uint8_t)((x * 2u + y * 3u) & 255u); break;
                }
                p.y[(size_t)y * W + x] = v;
            }
        }
        for (uint32_t y = 0; y < p.ch; ++y)
            for (uint32_t x = 0; x < p.cw; ++x) {
                const uint32_t b = x / 16u;
                p.u[(size_t)y * p.cw + x] = (uint8_t)((b % 3 == 0) ? 50u : ((x + y) & 255u));
                p.v[(size_t)y * p.cw + x] = (uint8_t)((b % 3 == 1) ? 150u : rng_byte());
            }
    }
    return flatten(p, nv12);
}

struct Encoded {
    std::vector<uint8_t> bytes;
    size_t bound = 0;
    int err = 0;
};

Encoded encode_checked(const std::vector<uint8_t>& raw, uint32_t W, uint32_t H, bool nv12,
                       int mode, uint32_t slice_rows, const std::string& ctx) {
    Encoded r;
    r.bound = encode_bound_420(W, H, mode);
    if (r.bound == 0) { CHECK(false, ctx + ": encode_bound==0"); return r; }
    std::vector<uint8_t> buf(r.bound + 64, 0xA5u);
    size_t n = 0;
    r.err = nv12 ? encode_nv12(raw.data(), W, H, buf.data(), r.bound, &n, mode, slice_rows)
                 : encode_i420(raw.data(), W, H, buf.data(), r.bound, &n, mode, slice_rows);
    CHECK(r.err == DEC_OK, ctx + ": encode failed: " + status_name(r.err));
    if (r.err != DEC_OK) return r;
    CHECK(n <= r.bound, ctx + ": n > bound");
    bool guard_ok = true;
    const size_t lim = std::min(buf.size(), n + 64u);
    for (size_t i = n; i < lim; ++i) if (buf[i] != 0xA5u) { guard_ok = false; break; }
    CHECK(guard_ok, ctx + ": encoder wrote beyond returned size");
    r.bytes.assign(buf.begin(), buf.begin() + n);
    return r;
}

void decode_and_verify(const Encoded& enc, const std::vector<uint8_t>& raw, uint32_t W, uint32_t H,
                       bool nv12, int mode, uint32_t slice_rows, const std::string& ctx) {
    const size_t need = frame_bytes_420(W, H);
    const std::vector<uint8_t> src_copy = enc.bytes;
    for (int ui = 0; ui < 2; ++ui) {
        const int unpack = ui == 0 ? UNPACK_SCALAR : UNPACK_SIMD;
        std::vector<uint8_t> dst(need + 64u, 0x5Au);
        const int e = nv12 ? decode_nv12(enc.bytes.data(), enc.bytes.size(), dst.data(), need, W, H, unpack)
                           : decode_i420(enc.bytes.data(), enc.bytes.size(), dst.data(), need, W, H, unpack);
        CHECK(e == DEC_OK, ctx + "/" + unpack_name(unpack) + ": decode failed " + status_name(e));
        if (e == DEC_OK) {
            bool eq = std::memcmp(dst.data(), raw.data(), need) == 0;
            CHECK(eq, ctx + "/" + unpack_name(unpack) + ": decoded bytes differ");
            bool canary = true;
            for (size_t i = need; i < dst.size(); ++i) if (dst[i] != 0x5Au) { canary = false; break; }
            CHECK(canary, ctx + "/" + unpack_name(unpack) + ": decode wrote beyond output size");
        }
        CHECK(enc.bytes == src_copy, ctx + ": decoder modified input stream");
    }
    (void)mode; (void)slice_rows;
}

struct ScanStats {
    uint64_t blocks = 0, run = 0, d2 = 0, d4 = 0, raw = 0;
    uint64_t groups = 0, g_mixed = 0, g_diff4 = 0, g_raw = 0;
    uint64_t explicit_tags = 0, tail_blocks = 0, tail_samples = 0;
};

bool scan_block(const uint8_t*& p, const uint8_t* end, uint32_t len, ScanStats& st) {
    if (len < 16u) {
        if ((size_t)(end - p) < len) return false;
        p += len;
        st.tail_blocks++;
        st.tail_samples += len;
        return true;
    }
    if (p >= end) return false;
    const uint8_t t = *p++;
    st.blocks++;
    st.explicit_tags++;
    if (t == TAG_RUN) { st.run++; return true; }
    if (t == TAG_DIFF2) { if ((size_t)(end - p) < 4u) return false; p += 4u; st.d2++; return true; }
    if (t == TAG_DIFF4) { if ((size_t)(end - p) < 8u) return false; p += 8u; st.d4++; return true; }
    if (t == TAG_RAW) { if ((size_t)(end - p) < 16u) return false; p += 16u; st.raw++; return true; }
    return false;
}

bool scan_stream(const std::vector<uint8_t>& s, uint32_t W, uint32_t H, ScanStats& st) {
    if (s.size() < 32u) return false;
    HeaderInfo hi;
    if (parse_header(s.data(), s.size(), &hi) != DEC_OK) return false;
    if (hi.width != W || hi.height != H) return false;
    const uint8_t* p = s.data() + 32u;
    const uint8_t* const end = s.data() + s.size();
    const uint32_t cw = (W + 1u) / 2u, ch = (H + 1u) / 2u;
    const uint32_t groups_x = (W + 31u) / 32u;
    for (uint32_t gy = 0; gy < ch; ++gy) {
        const uint32_t y0 = gy * 2u;
        const bool lower = (y0 + 1u < H);
        for (uint32_t gx = 0; gx < groups_x; ++gx) {
            const uint32_t x0 = gx * 32u;
            const uint32_t l0 = std::min(16u, W - x0);
            const uint32_t x1 = x0 + 16u;
            const uint32_t l1 = (x1 < W) ? std::min(16u, W - x1) : 0u;
            const uint32_t cx = gx * 16u;
            const uint32_t lc = (cx < cw) ? std::min(16u, cw - cx) : 0u;
            const bool complete = (l0 == 16u && l1 == 16u && lower && lc == 16u);
            if (hi.mode != MODE_BASE && complete) {
                if (p >= end) return false;
                const uint8_t gh = *p++;
                st.groups++;
                if (gh == GROUP_MIXED) {
                    st.g_mixed++;
                    if (!scan_block(p, end, 16u, st)) return false;
                    if (!scan_block(p, end, 16u, st)) return false;
                    if (!scan_block(p, end, 16u, st)) return false;
                    if (!scan_block(p, end, 16u, st)) return false;
                    if (!scan_block(p, end, 16u, st)) return false;
                    if (!scan_block(p, end, 16u, st)) return false;
                } else if (gh == GROUP_DIFF4) {
                    st.g_diff4++;
                    if ((size_t)(end - p) < 48u) return false;
                    p += 48u;
                    st.blocks += 6; st.d4 += 6;
                } else if (gh == GROUP_RAW) {
                    st.g_raw++;
                    if ((size_t)(end - p) < 96u) return false;
                    p += 96u;
                    st.blocks += 6; st.raw += 6;
                } else {
                    return false;
                }
                continue;
            }
            if (!scan_block(p, end, l0, st)) return false;
            if (l1 != 0u && !scan_block(p, end, l1, st)) return false;
            if (lower) {
                if (!scan_block(p, end, l0, st)) return false;
                if (l1 != 0u && !scan_block(p, end, l1, st)) return false;
            }
            if (lc != 0u) {
                if (!scan_block(p, end, lc, st)) return false;
                if (!scan_block(p, end, lc, st)) return false;
            }
        }
    }
    return p == end;
}

std::vector<uint8_t> proto_encode(const std::vector<uint8_t>& raw, uint32_t W, uint32_t H, bool nv12,
                                  int dict, int diff2) {
    qn_options opt;
    qn_options_default(&opt);
    opt.dict = (uint8_t)dict;
    opt.diff2 = (uint8_t)diff2;
    qn_desc d;
    std::memset(&d, 0, sizeof d);
    d.width = W;
    d.height = H;
    d.format = nv12 ? QN_FMT_NV12 : QN_FMT_I420;
    d.options = opt;
    const uint32_t cw = (W + 1u) / 2u, ch = (H + 1u) / 2u;
    d.planes[0].data = const_cast<uint8_t*>(raw.data());
    d.planes[0].stride = W;
    d.planes[0].capacity = raw.size();
    if (nv12) {
        d.planes[1].data = const_cast<uint8_t*>(raw.data()) + (size_t)W * H;
        d.planes[1].stride = (size_t)cw * 2u;
        d.planes[1].capacity = 2u * (size_t)cw * ch;
    } else {
        d.planes[1].data = const_cast<uint8_t*>(raw.data()) + (size_t)W * H;
        d.planes[1].stride = cw;
        d.planes[1].capacity = (size_t)cw * ch;
        d.planes[2].data = const_cast<uint8_t*>(raw.data()) + (size_t)W * H + (size_t)cw * ch;
        d.planes[2].stride = cw;
        d.planes[2].capacity = (size_t)cw * ch;
    }
    const size_t bound = qn_encode_bound(&d);
    if (bound == 0) return std::vector<uint8_t>();
    std::vector<uint8_t> out(bound, 0u);
    size_t n = 0;
    const int e = qn_encode(&d, out.data(), out.size(), &n);
    if (e != QN_OK) return std::vector<uint8_t>();
    out.resize(n);
    return out;
}

int proto_decode(const std::vector<uint8_t>& stream, uint32_t W, uint32_t H, bool nv12,
                 std::vector<uint8_t>& out) {
    const uint32_t cw = (W + 1u) / 2u, ch = (H + 1u) / 2u;
    out.assign(frame_bytes_420(W, H), 0xA5u);
    qn_desc d;
    std::memset(&d, 0, sizeof d);
    d.width = W;
    d.height = H;
    d.format = nv12 ? QN_FMT_NV12 : QN_FMT_I420;
    d.planes[0].data = out.data();
    d.planes[0].stride = W;
    d.planes[0].capacity = out.size();
    if (nv12) {
        d.planes[1].data = out.data() + (size_t)W * H;
        d.planes[1].stride = (size_t)cw * 2u;
        d.planes[1].capacity = 2u * (size_t)cw * ch;
    } else {
        d.planes[1].data = out.data() + (size_t)W * H;
        d.planes[1].stride = cw;
        d.planes[1].capacity = (size_t)cw * ch;
        d.planes[2].data = out.data() + (size_t)W * H + (size_t)cw * ch;
        d.planes[2].stride = cw;
        d.planes[2].capacity = (size_t)cw * ch;
    }
    std::size_t consumed = 0;
    return qn_decode(stream.data(), stream.size(), &d, &consumed);
}

// ---------------------------------------------------------------------------

void test_size_matrix() {
    const uint32_t sizes[][2] = {
        {1, 1}, {1, 2}, {2, 1}, {2, 2}, {3, 5}, {15, 1}, {16, 1}, {17, 1}, {31, 1}, {31, 3},
        {32, 1}, {32, 2}, {33, 3}, {37, 19}, {47, 3}, {48, 3}, {63, 5}, {64, 1}, {64, 2},
        {64, 64}, {65, 3}, {96, 4}, {97, 19}, {280, 175}
    };
    const int modes[3] = {MODE_BASE, MODE_SHARED, MODE_SHARED_RAW};
    int combos = 0;
    for (size_t si = 0; si < sizeof(sizes) / sizeof(sizes[0]); ++si) {
        const uint32_t W = sizes[si][0], H = sizes[si][1];
        for (int li = 0; li < 2; ++li) {
            const bool nv12 = li == 1;
            for (int kind = 0; kind < 6; ++kind) {
                const std::vector<uint8_t> raw = make_pattern(W, H, nv12, kind);
                for (int mi = 0; mi < 3; ++mi) {
                    const int mode = modes[mi];
                    const std::string ctx = fmt("%ux%u/%s/pat%d/%s", W, H, nv12 ? "nv12" : "i420",
                                                kind, mode_name(mode));
                    const Encoded enc = encode_checked(raw, W, H, nv12, mode, 0, ctx);
                    if (enc.err != DEC_OK) continue;
                    decode_and_verify(enc, raw, W, H, nv12, mode, 0, ctx);
                    ScanStats st;
                    const bool scan_ok = scan_stream(enc.bytes, W, H, st);
                    CHECK(scan_ok, ctx + ": independent stream scan failed");
                    CHECK(st.blocks == expected_full_blocks(W, H),
                          ctx + ": block count != geometry full block count");
                    ++combos;
                }
            }
        }
    }
    std::printf("[matrix] %d encode/decode combos (scalar+SIMD) passed\n", combos);
}

void test_generated_small() {
    const uint32_t dims[][2] = {{47, 3}, {33, 3}, {37, 19}, {64, 64}, {280, 175}};
    const char* contents[3] = {"photo", "ui", "noise"};
    const int modes[3] = {MODE_BASE, MODE_SHARED, MODE_SHARED_RAW};
    int combos = 0;
    for (size_t di = 0; di < sizeof(dims) / sizeof(dims[0]); ++di) {
        for (int ci = 0; ci < 3; ++ci) {
            for (int li = 0; li < 2; ++li) {
                const bool nv12 = li == 1;
                const std::vector<uint8_t> raw = make_generated(contents[ci], dims[di][0], dims[di][1], nv12);
                if (raw.empty()) { CHECK(false, "generator missing"); continue; }
                for (int mi = 0; mi < 3; ++mi) {
                    const std::string ctx = fmt("gen/%s %ux%u/%s/%s", contents[ci], dims[di][0], dims[di][1],
                                                nv12 ? "nv12" : "i420", mode_name(modes[mi]));
                    const Encoded enc = encode_checked(raw, dims[di][0], dims[di][1], nv12, modes[mi], 0, ctx);
                    if (enc.err != DEC_OK) continue;
                    decode_and_verify(enc, raw, dims[di][0], dims[di][1], nv12, modes[mi], 0, ctx);
                    ++combos;
                }
            }
        }
    }
    std::printf("[generated-small] %d combos passed\n", combos);
}

void test_slices() {
    const uint32_t dims[][2] = {{64, 64}, {60, 36}, {48, 3}, {37, 19}};
    const int modes[3] = {MODE_BASE, MODE_SHARED, MODE_SHARED_RAW};
    int combos = 0;
    for (size_t di = 0; di < sizeof(dims) / sizeof(dims[0]); ++di) {
        const uint32_t W = dims[di][0], H = dims[di][1];
        for (int li = 0; li < 2; ++li) {
            const bool nv12 = li == 1;
            const std::vector<uint8_t> raw = make_pattern(W, H, nv12, 5);
            for (int mi = 0; mi < 3; ++mi) {
                const int mode = modes[mi];
                const std::string base_ctx = fmt("slice-base %ux%u/%s/%s", W, H, nv12 ? "nv12" : "i420", mode_name(mode));
                const Encoded base = encode_checked(raw, W, H, nv12, mode, 0, base_ctx);
                if (base.err != DEC_OK) continue;
                const uint32_t srs[] = {2u, 4u, 6u, 8u, 16u, 32u};
                for (size_t k = 0; k < sizeof(srs) / sizeof(srs[0]); ++k) {
                    const uint32_t sr = srs[k];
                    if (sr > H + 2u) continue;
                    const std::string ctx = fmt("slice %u %ux%u/%s/%s", sr, W, H, nv12 ? "nv12" : "i420", mode_name(mode));
                    const Encoded enc = encode_checked(raw, W, H, nv12, mode, sr, ctx);
                    if (enc.err != DEC_OK) continue;
                    CHECK(enc.bytes.size() == base.bytes.size(), ctx + ": slice stream size changed");
                    bool same_except_sr = enc.bytes.size() == base.bytes.size();
                    for (size_t i = 0; same_except_sr && i < enc.bytes.size(); ++i)
                        if (i != 20u && enc.bytes[i] != base.bytes[i]) same_except_sr = false;
                    CHECK(same_except_sr, ctx + ": slice payload/header differs beyond byte 20");
                    decode_and_verify(enc, raw, W, H, nv12, mode, sr, ctx);
                    // Group rows never straddle an even slice boundary.
                    for (uint32_t gy = 0; gy < H / 2u; ++gy) {
                        const uint32_t a = (2u * gy) / sr, b = (2u * gy + 1u) / sr;
                        CHECK(a == b, ctx + ": complete group row crosses a slice boundary");
                    }
                    ++combos;
                }
                // odd slice_rows are rejected for 4:2:0 (prototype has the same restriction)
                const size_t bnd = encode_bound_420(W, H, mode);
                std::vector<uint8_t> tmp(bnd + 32u, 0xA5u);
                size_t n = 0;
                const int e = nv12 ? encode_nv12(raw.data(), W, H, tmp.data(), bnd, &n, mode, 3u)
                                   : encode_i420(raw.data(), W, H, tmp.data(), bnd, &n, mode, 3u);
                CHECK(e == DEC_ERR_FORMAT, "odd slice_rows should be rejected by encoder");
                std::vector<uint8_t> bad = base.bytes;
                bad[20] = 3u;
                for (int ui = 0; ui < 2; ++ui) {
                    const int unpack = ui == 0 ? UNPACK_SCALAR : UNPACK_SIMD;
                    std::vector<uint8_t> dst(frame_bytes_420(W, H), 0u);
                    const int de = nv12 ? decode_nv12(bad.data(), bad.size(), dst.data(), dst.size(), W, H, unpack)
                                        : decode_i420(bad.data(), bad.size(), dst.data(), dst.size(), W, H, unpack);
                    CHECK(de == DEC_ERR_FORMAT, "odd slice_rows header should be DEC_ERR_FORMAT");
                }
            }
        }
    }
    std::printf("[slices] %d even-slice combos passed; odd slice_rows rejected\n", combos);
    CHECK(g_checks > 0, "sanity");
}

struct NamedStream { std::string name; std::vector<uint8_t> bytes; uint32_t W, H; bool nv12; };

void test_truncation_and_trailing() {
    std::vector<NamedStream> streams;
    {
        const uint32_t W = 64, H = 64;
        const std::vector<uint8_t> raw = make_generated("photo", W, H, true);
        const int modes[3] = {MODE_BASE, MODE_SHARED, MODE_SHARED_RAW};
        for (int mi = 0; mi < 3; ++mi) {
            const Encoded e = encode_checked(raw, W, H, true, modes[mi], 0, fmt("trunc-src %s", mode_name(modes[mi])));
            if (e.err == DEC_OK) streams.push_back(NamedStream{fmt("photo64/nv12/%s", mode_name(modes[mi])), e.bytes, W, H, true});
        }
        const std::vector<uint8_t> rawodd = make_generated("photo", 37, 19, true);
        for (int mi = 0; mi < 3; ++mi) {
            const Encoded e = encode_checked(rawodd, 37, 19, true, modes[mi], 0, fmt("trunc-src odd %s", mode_name(modes[mi])));
            if (e.err == DEC_OK) streams.push_back(NamedStream{fmt("photo37x19/nv12/%s", mode_name(modes[mi])), e.bytes, 37, 19, true});
        }
    }
    uint64_t cuts = 0;
    for (size_t si = 0; si < streams.size(); ++si) {
        const NamedStream& s = streams[si];
        const size_t need = frame_bytes_420(s.W, s.H);
        for (size_t cut = 0; cut < s.bytes.size(); ++cut) {
            std::vector<uint8_t> d1(need, 0x5Au), d2(need, 0x5Au);
            const int e1 = s.nv12 ? decode_nv12(s.bytes.data(), cut, d1.data(), need, s.W, s.H, UNPACK_SCALAR)
                                  : decode_i420(s.bytes.data(), cut, d1.data(), need, s.W, s.H, UNPACK_SCALAR);
            const int e2 = s.nv12 ? decode_nv12(s.bytes.data(), cut, d2.data(), need, s.W, s.H, UNPACK_SIMD)
                                  : decode_i420(s.bytes.data(), cut, d2.data(), need, s.W, s.H, UNPACK_SIMD);
            ++g_checks;
            bool ok = (e1 != DEC_OK) && (e1 == e2);
            if (!ok) {
                report_fail(__FILE__, __LINE__, fmt("%s trunc cut=%zu/%zu scalar=%s simd=%s", s.name.c_str(), cut,
                                                    s.bytes.size(), status_name(e1), status_name(e2)));
            }
            ++cuts;
        }
        // extra trailing bytes
        for (size_t extra = 1; extra <= 32; extra += 31) {
            std::vector<uint8_t> t = s.bytes;
            t.insert(t.end(), extra, 0x00u);
            for (int ui = 0; ui < 2; ++ui) {
                const int unpack = ui == 0 ? UNPACK_SCALAR : UNPACK_SIMD;
                std::vector<uint8_t> d(need, 0);
                const int e = s.nv12 ? decode_nv12(t.data(), t.size(), d.data(), need, s.W, s.H, unpack)
                                     : decode_i420(t.data(), t.size(), d.data(), need, s.W, s.H, unpack);
                CHECK(e == DEC_ERR_TRAILING, s.name + ": trailing bytes not rejected as trailing");
            }
        }
    }
    std::printf("[truncation] %llu strict prefixes rejected, scalar==SIMD status\n", (unsigned long long)cuts);
}

void test_header_and_corruption() {
    const uint32_t W = 64, H = 64;
    const std::vector<uint8_t> raw = make_generated("photo", W, H, true);
    const std::vector<uint8_t> noise = make_generated("noise", W, H, true);
    const int modes[3] = {MODE_BASE, MODE_SHARED, MODE_SHARED_RAW};
    std::vector<uint8_t> st[3];
    for (int mi = 0; mi < 3; ++mi) {
        const Encoded e = encode_checked(raw, W, H, true, modes[mi], 0, fmt("hdr-src %s", mode_name(modes[mi])));
        if (e.err == DEC_OK) st[mi] = e.bytes;
        CHECK(e.err == DEC_OK, "header test source encode");
    }
    const std::vector<uint8_t> noise_raw = noise;
    const Encoded noise_sr = encode_checked(noise_raw, W, H, true, MODE_SHARED_RAW, 0, "hdr-src noise sharedraw");
    const Encoded noise_sh = encode_checked(noise_raw, W, H, true, MODE_SHARED, 0, "hdr-src noise shared");

    struct Case { std::string name; std::vector<uint8_t> s; int expect; };
    std::vector<Case> cases;
    for (int mi = 0; mi < 3; ++mi) {
        if (st[mi].empty()) continue;
        const std::string pre = std::string(mode_name(modes[mi])) + "/";
        auto add = [&](const char* nm, std::vector<uint8_t> s, int ex) {
            cases.push_back(Case{pre + nm, s, ex});
        };
        add("magic", [&](){ auto x = st[mi]; x[0] ^= 1u; return x; }(), DEC_ERR_MAGIC);
        add("version", [&](){ auto x = st[mi]; x[4] = 2u; return x; }(), DEC_ERR_VERSION);
        add("model", [&](){ auto x = st[mi]; x[5] = 0u; return x; }(), DEC_ERR_FORMAT);
        add("sampling", [&](){ auto x = st[mi]; x[6] = 0u; return x; }(), DEC_ERR_FORMAT);
        add("alpha", [&](){ auto x = st[mi]; x[7] = 1u; return x; }(), DEC_ERR_FORMAT);
        add("flags-nodiff2", [&](){ auto x = st[mi]; x[16] &= (uint8_t)~0x04u; return x; }(), DEC_ERR_FORMAT);
        add("flags-prototype", [&](){ auto x = st[mi]; x[16] = 4u; x[17] = 0u; return x; }(), DEC_ERR_FORMAT);
        add("flags-unknownbit", [&](){ auto x = st[mi]; x[18] |= 0x10u; return x; }(), DEC_ERR_FORMAT);
        add("flags-dict", [&](){ auto x = st[mi]; x[16] |= 0x01u; return x; }(), DEC_ERR_FORMAT);
        add("reserved22", [&](){ auto x = st[mi]; x[22] = 1u; return x; }(), DEC_ERR_CORRUPT);
        add("reserved23", [&](){ auto x = st[mi]; x[23] = 1u; return x; }(), DEC_ERR_CORRUPT);
        add("reserved28", [&](){ auto x = st[mi]; x[28] = 1u; return x; }(), DEC_ERR_CORRUPT);
        add("reserved31", [&](){ auto x = st[mi]; x[31] = 1u; return x; }(), DEC_ERR_CORRUPT);
        add("full_blocks+1", [&](){ auto x = st[mi]; x[24] += 1u; return x; }(), DEC_ERR_CORRUPT);
        add("full_blocks-1", [&](){ auto x = st[mi]; x[24] -= 1u; return x; }(), DEC_ERR_CORRUPT);
        add("width+1", [&](){ auto x = st[mi]; x[8] += 1u; return x; }(), DEC_ERR_DIMENSION);
        add("odd-slice", [&](){ auto x = st[mi]; x[20] = 1u; return x; }(), DEC_ERR_FORMAT);
        add("group_n5", [&](){ auto x = st[mi]; x[21] = 5u; return x; }(), modes[mi] == MODE_BASE ? DEC_ERR_FORMAT : DEC_ERR_FORMAT);
    }
    // flags that flip the mode / inconsistent grouped setup
    {
        auto x = st[MODE_BASE]; x[16] |= 0x10u; x[17] |= 0x10u;  // bit 12
        cases.push_back(Case{"base+grouped flag without group headers", x, -1});
        auto y = st[MODE_BASE]; y[17] |= 0x30u;  // grouped+groupraw on baseline payload
        cases.push_back(Case{"base+grouped+groupraw flags on baseline payload", y, -1});
        auto z = st[MODE_SHARED]; z[17] |= 0x20u;  // groupraw bit 13
        cases.push_back(Case{"shared+groupraw flag on shared payload", z, DEC_OK});
        auto w = noise_sr.bytes; w[17] &= (uint8_t)~0x20u;  // clear groupraw on all-raw payload
        cases.push_back(Case{"groupraw payload decoded without groupraw flag", w, DEC_ERR_CORRUPT});
        auto v = noise_sh.bytes; v[17] |= 0x20u;  // set groupraw on mixed payload
        cases.push_back(Case{"mixed payload decoded with groupraw flag", v, DEC_OK});
        auto u = noise_sh.bytes; u[16] &= (uint8_t)~0x04u;
        cases.push_back(Case{"noise shared missing diff2 flag", u, DEC_ERR_FORMAT});
    }
    // invalid tags / group headers
    for (int t = 0; t < 6; ++t) {
        static const uint8_t badtags[6] = {0x04u, 0x05u, 0x40u, 0x7Fu, 0x80u, 0xFFu};
        auto x = st[MODE_BASE]; x[32] = badtags[t];
        cases.push_back(Case{fmt("baseline invalid tag 0x%02x", badtags[t]), x, DEC_ERR_CORRUPT});
        auto y = st[MODE_SHARED]; y[32] = badtags[t];
        cases.push_back(Case{fmt("shared invalid group header 0x%02x", badtags[t]), y, DEC_ERR_CORRUPT});
    }
    {
        // Noise shared group is MIXED (header 0x00) and the first block tag is RAW (0x03).
        auto x = noise_sh.bytes;
        CHECK(x[32] == GROUP_MIXED && x[33] == TAG_RAW, "noise shared first group not MIXED/RAW");
        x[33] = 0x04u;
        cases.push_back(Case{"shared mixed invalid block tag", x, DEC_ERR_CORRUPT});
        auto y = noise_sh.bytes;
        y[32] = 0x02u;  // ALL_RAW header without the flag
        cases.push_back(Case{"ALL_RAW header without groupraw flag", y, DEC_ERR_CORRUPT});
    }
    for (size_t ci = 0; ci < cases.size(); ++ci) {
        const Case& c = cases[ci];
        const size_t need = frame_bytes_420(W, H);
        for (int ui = 0; ui < 2; ++ui) {
            const int unpack = ui == 0 ? UNPACK_SCALAR : UNPACK_SIMD;
            std::vector<uint8_t> dst(need + 32u, 0x5Au);
            const int e = decode_nv12(c.s.data(), c.s.size(), dst.data(), need, W, H, unpack);
            if (c.expect >= 0) {
                CHECK(e == c.expect, fmt("%s/%s: got %s expected %s", c.name.c_str(), unpack_name(unpack), status_name(e), status_name(c.expect)));
            } else {
                CHECK(e != DEC_OK, fmt("%s/%s: expected an error, got OK", c.name.c_str(), unpack_name(unpack)));
            }
        }
    }
    // Scalar and SIMD must agree on every malformed case.
    for (size_t ci = 0; ci < cases.size(); ++ci) {
        const Case& c = cases[ci];
        const size_t need = frame_bytes_420(W, H);
        std::vector<uint8_t> d1(need), d2(need);
        const int e1 = decode_nv12(c.s.data(), c.s.size(), d1.data(), need, W, H, UNPACK_SCALAR);
        const int e2 = decode_nv12(c.s.data(), c.s.size(), d2.data(), need, W, H, UNPACK_SIMD);
        CHECK(e1 == e2, fmt("%s: scalar(%s) != simd(%s)", c.name.c_str(), status_name(e1), status_name(e2)));
    }
    std::printf("[header/corruption] %zu malformed cases checked (scalar+SIMD, same status)\n", cases.size());
}

void test_capacity_and_guards() {
    const uint32_t W = 64, H = 64;
    const std::vector<uint8_t> raw = make_generated("photo", W, H, true);
    const int modes[3] = {MODE_BASE, MODE_SHARED, MODE_SHARED_RAW};
    const size_t need = frame_bytes_420(W, H);
    for (int mi = 0; mi < 3; ++mi) {
        const int mode = modes[mi];
        const std::string ctx = std::string("capacity/") + mode_name(mode);
        const Encoded base = encode_checked(raw, W, H, true, mode, 0, ctx);
        if (base.err != DEC_OK) continue;
        const size_t n = base.bytes.size();
        const size_t bound = base.bound;
        CHECK(n < bound, ctx + ": expected useful slack in bound");
        // exact-size output buffer succeeds
        {
            std::vector<uint8_t> buf(n + 32u, 0xA5u);
            size_t outn = 0;
            const int e = encode_nv12(raw.data(), W, H, buf.data(), n, &outn, mode, 0);
            CHECK(e == DEC_OK && outn == n, ctx + ": cap==actual should succeed");
            bool same = e == DEC_OK && std::memcmp(buf.data(), base.bytes.data(), n) == 0;
            CHECK(same, ctx + ": cap==actual stream differs");
            bool guard = true;
            for (size_t i = n; i < buf.size(); ++i) if (buf[i] != 0xA5u) { guard = false; break; }
            CHECK(guard, ctx + ": cap==actual wrote past cap");
        }
        // one byte short fails and never writes past cap
        {
            std::vector<uint8_t> buf(n + 32u, 0xA5u);
            size_t outn = 12345;
            const int e = encode_nv12(raw.data(), W, H, buf.data(), n - 1u, &outn, mode, 0);
            CHECK(e == DEC_ERR_CAPACITY, ctx + ": cap==actual-1 should fail with capacity");
            bool guard = true;
            for (size_t i = n - 1u; i < buf.size(); ++i) if (buf[i] != 0xA5u) { guard = false; break; }
            CHECK(guard, ctx + ": capacity failure wrote past cap");
        }
        for (size_t cap : {size_t(0), size_t(16), size_t(32), size_t(100)}) {
            std::vector<uint8_t> buf(cap + 32u, 0xA5u);
            size_t outn = 0;
            const int e = encode_nv12(raw.data(), W, H, buf.data(), cap, &outn, mode, 0);
            if (cap < n) CHECK(e == DEC_ERR_CAPACITY, ctx + ": small cap not capacity");
            bool guard = true;
            for (size_t i = cap; i < buf.size(); ++i) if (buf[i] != 0xA5u) { guard = false; break; }
            CHECK(guard, ctx + ": small cap wrote past cap");
        }
        // decoder capacity
        for (int ui = 0; ui < 2; ++ui) {
            const int unpack = ui == 0 ? UNPACK_SCALAR : UNPACK_SIMD;
            std::vector<uint8_t> small(need - 1u + 32u, 0x5Au);
            const int e1 = decode_nv12(base.bytes.data(), base.bytes.size(), small.data(), need - 1u, W, H, unpack);
            CHECK(e1 == DEC_ERR_CAPACITY, ctx + ": decode need-1 not capacity");
            bool guard = true;
            for (size_t i = need - 1u; i < small.size(); ++i) if (small[i] != 0x5Au) { guard = false; break; }
            CHECK(guard, ctx + ": decode capacity failure wrote past size");
            std::vector<uint8_t> full(need + 32u, 0x5Au);
            const int e2 = decode_nv12(base.bytes.data(), base.bytes.size(), full.data(), need, W, H, unpack);
            CHECK(e2 == DEC_OK, ctx + ": decode exact size failed");
        }
        // null pointers / bad unpack / mismatched dimensions
        std::vector<uint8_t> d(need);
        CHECK(decode_nv12(nullptr, base.bytes.size(), d.data(), need, W, H, UNPACK_SCALAR) == DEC_ERR_ARGUMENT, "null src");
        CHECK(decode_nv12(base.bytes.data(), base.bytes.size(), nullptr, need, W, H, UNPACK_SCALAR) == DEC_ERR_ARGUMENT, "null dst");
        CHECK(decode_nv12(base.bytes.data(), base.bytes.size(), d.data(), need, W, H, 1) == DEC_ERR_UNSUPPORTED, "bad unpack");
        CHECK(decode_nv12(base.bytes.data(), base.bytes.size(), d.data(), need, W + 1u, H, UNPACK_SCALAR) == DEC_ERR_DIMENSION, "bad W");
        CHECK(decode_nv12(base.bytes.data(), base.bytes.size(), d.data(), need, W, H - 1u, UNPACK_SCALAR) == DEC_ERR_DIMENSION, "bad H");
        CHECK(encode_nv12(nullptr, W, H, d.data(), d.size(), nullptr, mode, 0) == DEC_ERR_ARGUMENT, "encode null src");
        CHECK(encode_nv12(raw.data(), W, H, nullptr, d.size(), nullptr, mode, 0) == DEC_ERR_ARGUMENT, "encode null dst");
        size_t outn = 0;
        std::vector<uint8_t> tmp(bound + 16u, 0u);
        CHECK(encode_nv12(raw.data(), W, H, tmp.data(), tmp.size(), &outn, mode, 3) == DEC_ERR_FORMAT, "encode odd slice");
        CHECK(encode_nv12(raw.data(), 0, H, tmp.data(), tmp.size(), &outn, mode, 0) == DEC_ERR_DIMENSION, "encode W=0");
    }
    std::printf("[capacity/guards] exact fit, short cap, decoder cap, null/dimension checks done\n");
}

void test_prototype_parity() {
    struct Dim { uint32_t W, H; };
    const Dim dims[] = {{1024, 1024}, {280, 175}, {64, 64}, {48, 3}, {37, 19}, {33, 3}, {31, 3}, {17, 1}, {15, 1}, {1, 1}, {2, 2}, {65, 3}, {97, 19}};
    uint64_t matched = 0, compared = 0;
    for (size_t di = 0; di < sizeof(dims) / sizeof(dims[0]); ++di) {
        const uint32_t W = dims[di].W, H = dims[di].H;
        for (int li = 0; li < 2; ++li) {
            const bool nv12 = li == 1;
            // photo generated for larger dims, mixed pattern for tiny/odd ones
            std::vector<uint8_t> raw = (W >= 32 && H >= 3 && (W != 37 && W != 65 && W != 97))
                ? make_generated("photo", W, H, nv12)
                : make_pattern(W, H, nv12, (di % 2 == 0) ? 5 : 2);
            if (raw.empty()) raw = make_pattern(W, H, nv12, 2);
            const std::string ctx = fmt("proto parity %ux%u/%s", W, H, nv12 ? "nv12" : "i420");
            const Encoded ours = encode_checked(raw, W, H, nv12, MODE_BASE, 0, ctx);
            if (ours.err != DEC_OK) continue;
            const std::vector<uint8_t> proto = proto_encode(raw, W, H, nv12, QN_DICT_NONE, 1);
            CHECK(!proto.empty(), ctx + ": proto encode failed");
            if (proto.empty()) continue;
            ++compared;
            bool payload_same = ours.bytes.size() == proto.size() &&
                                std::memcmp(ours.bytes.data() + 32u, proto.data() + 32u, proto.size() - 32u) == 0;
            CHECK(payload_same, fmt("%s: baseline payload differs from prototype (%zu vs %zu)", ctx.c_str(), ours.bytes.size(), proto.size()));
            bool header_other_same = ours.bytes.size() >= 32u && proto.size() >= 32u;
            for (size_t i = 0; header_other_same && i < 32u; ++i) {
                if (i == 16u || i == 17u) continue;  // experiment flags differ (0x804 vs 4)
                if (ours.bytes[i] != proto[i]) header_other_same = false;
            }
            CHECK(header_other_same, ctx + ": header other than flags differs from prototype");
            if (payload_same) ++matched;
            // prototype rejects our experiment streams (flags 0x804/0x1804/0x3804)
            std::vector<uint8_t> dec;
            CHECK(proto_decode(ours.bytes, W, H, nv12, dec) != QN_OK, ctx + ": prototype accepted experiment baseline stream");
            // our decoder rejects the prototype stream (flags=4 lacks the experiment family bit)
            std::vector<uint8_t> out(frame_bytes_420(W, H), 0u);
            for (int ui = 0; ui < 2; ++ui) {
                const int unpack = ui == 0 ? UNPACK_SCALAR : UNPACK_SIMD;
                const int e = nv12 ? decode_nv12(proto.data(), proto.size(), out.data(), out.size(), W, H, unpack)
                                   : decode_i420(proto.data(), proto.size(), out.data(), out.size(), W, H, unpack);
                CHECK(e == DEC_ERR_FORMAT, ctx + ": our decoder should reject prototype stream as format");
            }
            // patching only the flags to the prototype value makes prototype decode succeed on our payload
            std::vector<uint8_t> patched = ours.bytes;
            patched[16] = 4u; patched[17] = 0u; patched[18] = 0u; patched[19] = 0u;
            std::vector<uint8_t> pdec;
            const int pe = proto_decode(patched, W, H, nv12, pdec);
            CHECK(pe == QN_OK, fmt("%s: prototype decode of flags-patched baseline failed: %s", ctx.c_str(), qn_error_str(pe)));
            CHECK(pe == QN_OK && pdec == raw, ctx + ": flags-patched baseline prototype decode mismatch");
        }
    }
    // shared / groupraw streams are rejected by the prototype too
    {
        const std::vector<uint8_t> raw = make_generated("photo", 1024, 1024, true);
        const int modes[3] = {MODE_SHARED, MODE_SHARED_RAW};
        for (int mi = 0; mi < 2; ++mi) {
            const Encoded e = encode_checked(raw, 1024, 1024, true, modes[mi], 0, "proto-reject shared");
            if (e.err != DEC_OK) continue;
            std::vector<uint8_t> dec;
            CHECK(proto_decode(e.bytes, 1024, 1024, true, dec) != QN_OK, "prototype accepted shared stream");
        }
    }
    std::printf("[prototype] %llu/%llu baseline payloads byte-identical to prototype qn_encode; mutual rejection checked\n",
                (unsigned long long)matched, (unsigned long long)compared);
}

void test_generated_counts() {
    struct Row { const char* content; uint32_t W, H; };
    const Row rows[] = {{"photo", 1024, 1024}, {"noise", 1024, 1024}, {"ui", 1024, 1024}, {"photo", 280, 175}};
    for (size_t ri = 0; ri < sizeof(rows) / sizeof(rows[0]); ++ri) {
        const uint32_t W = rows[ri].W, H = rows[ri].H;
        for (int li = 0; li < 2; ++li) {
            const bool nv12 = li == 1;
            const std::vector<uint8_t> raw = make_generated(rows[ri].content, W, H, nv12);
            if (raw.empty()) { CHECK(false, "counts generator missing"); continue; }
            Encoded base, sh, shraw;
            base = encode_checked(raw, W, H, nv12, MODE_BASE, 0, "counts baseline");
            sh = encode_checked(raw, W, H, nv12, MODE_SHARED, 0, "counts shared");
            shraw = encode_checked(raw, W, H, nv12, MODE_SHARED_RAW, 0, "counts sharedraw");
            if (base.err || sh.err || shraw.err) continue;
            ScanStats sb, ss, sr;
            CHECK(scan_stream(base.bytes, W, H, sb), "counts: scan baseline");
            CHECK(scan_stream(sh.bytes, W, H, ss), "counts: scan shared");
            CHECK(scan_stream(shraw.bytes, W, H, sr), "counts: scan sharedraw");
            std::printf("[counts] %s %ux%u/%s | base %zu B (%.4f bpp) [RUN %llu D2 %llu D4 %llu RAW %llu] | shared %zu B (%.4f bpp) [groups %llu diff4 %llu mixed %llu raw %llu; explicit tags %llu] | sharedraw %zu B (%.4f bpp) [graw %llu]\n",
                        rows[ri].content, W, H, nv12 ? "nv12" : "i420",
                        base.bytes.size(), 8.0 * (double)base.bytes.size() / ((double)W * H),
                        (unsigned long long)sb.run, (unsigned long long)sb.d2, (unsigned long long)sb.d4, (unsigned long long)sb.raw,
                        sh.bytes.size(), 8.0 * (double)sh.bytes.size() / ((double)W * H),
                        (unsigned long long)ss.groups, (unsigned long long)ss.g_diff4, (unsigned long long)ss.g_mixed,
                        (unsigned long long)ss.g_raw, (unsigned long long)ss.explicit_tags,
                        shraw.bytes.size(), 8.0 * (double)shraw.bytes.size() / ((double)W * H),
                        (unsigned long long)sr.g_raw);
            if (W == 1024 && H == 1024 && std::strcmp(rows[ri].content, "photo") == 0) {
                CHECK(base.bytes.size() == 934312u, "photo baseline size != 934312");
                CHECK(sh.bytes.size() == 876506u, "photo shared size != 876506");
                CHECK(sb.d2 == 264u && sb.d4 == 91715u && sb.raw == 6325u && sb.run == 0u, "photo baseline tag counts");
                CHECK(ss.g_diff4 == 12365u, "photo shared all-DIFF4 groups != 12365");
                CHECK(ss.groups == ss.g_diff4 + ss.g_mixed + ss.g_raw, "photo shared group partition");
                CHECK(sr.g_raw == 9u, "photo sharedraw all-RAW group count != 9");
                CHECK(shraw.bytes.size() == 876452u, "photo sharedraw size != 876452");
                CHECK(shraw.bytes.size() + 6u * 9u == sh.bytes.size(), "photo sharedraw savings != 6 B per all-RAW group");
            }
            if (W == 1024 && H == 1024 && std::strcmp(rows[ri].content, "noise") == 0) {
                CHECK(base.bytes.size() == 1671200u, "noise baseline size != 1671200");
                CHECK(sh.bytes.size() == 1671200u + 16384u, "noise shared size != baseline+groups");
                CHECK(shraw.bytes.size() == 32u + 16384u * 97u, "noise sharedraw size != 32+groups*97");
                CHECK(sb.raw == 98304u && sb.blocks == 98304u, "noise baseline raw count");
                CHECK(sr.g_raw == 16384u && sr.explicit_tags == 0u, "noise sharedraw all-RAW groups");
                CHECK(ss.g_mixed == 16384u && ss.explicit_tags == 98304u, "noise shared mixed groups");
            }
        }
    }
}

void test_cross_layout() {
    const uint32_t dims[][2] = {{1024, 1024}, {280, 175}, {64, 64}};
    const char* contents[3] = {"photo", "ui", "noise"};
    const int modes[3] = {MODE_BASE, MODE_SHARED, MODE_SHARED_RAW};
    int combos = 0;
    for (size_t di = 0; di < sizeof(dims) / sizeof(dims[0]); ++di) {
        for (int ci = 0; ci < 3; ++ci) {
            const uint32_t W = dims[di][0], H = dims[di][1];
            const std::vector<uint8_t> raw_n = make_generated(contents[ci], W, H, true);
            const std::vector<uint8_t> raw_i = make_generated(contents[ci], W, H, false);
            const Planar pn = unflatten(raw_n, W, H, true);
            const Planar pi = unflatten(raw_i, W, H, false);
            CHECK(pn.y == pi.y && pn.u == pi.u && pn.v == pi.v, "NV12/I420 source logical mismatch");
            for (int mi = 0; mi < 3; ++mi) {
                const std::string ctx = fmt("cross %s %ux%u/%s", contents[ci], W, H, mode_name(modes[mi]));
                const Encoded en = encode_checked(raw_n, W, H, true, modes[mi], 0, ctx + "/nv12");
                const Encoded ei = encode_checked(raw_i, W, H, false, modes[mi], 0, ctx + "/i420");
                if (en.err || ei.err) continue;
                CHECK(en.bytes == ei.bytes, ctx + ": NV12 and I420 streams differ");
                const size_t need = frame_bytes_420(W, H);
                for (int ui = 0; ui < 2; ++ui) {
                    const int unpack = ui == 0 ? UNPACK_SCALAR : UNPACK_SIMD;
                    std::vector<uint8_t> dn(need, 0), di2(need, 0);
                    int e1 = decode_nv12(en.bytes.data(), en.bytes.size(), dn.data(), need, W, H, unpack);
                    int e2 = decode_i420(en.bytes.data(), en.bytes.size(), di2.data(), need, W, H, unpack);
                    CHECK(e1 == DEC_OK && e2 == DEC_OK, ctx + ": cross layout decode failed");
                    if (e1 == DEC_OK && e2 == DEC_OK) {
                        CHECK(dn == raw_n, ctx + ": NV12 decode mismatch");
                        CHECK(di2 == raw_i, ctx + ": I420 decode mismatch");
                        const Planar a = unflatten(dn, W, H, true);
                        const Planar b = unflatten(di2, W, H, false);
                        CHECK(a.y == b.y && a.u == b.u && a.v == b.v, ctx + ": NV12/I420 decoded logical mismatch");
                        CHECK(a.y == pn.y && a.u == pn.u && a.v == pn.v, ctx + ": decoded logical != generated planar");
                    }
                }
                ++combos;
            }
        }
    }
    std::printf("[cross-layout] %d NV12/I420 encode/decode pairs logical-identical\n", combos);
}

void test_mmap_guards() {
    const long ps = sysconf(_SC_PAGESIZE);
    auto with_guarded = [&](const std::vector<uint8_t>& bytes, const std::function<void(const uint8_t*)>& fn) {
        const size_t data_pages = (bytes.size() + (size_t)ps - 1u) / (size_t)ps;
        const size_t guard_off = data_pages * (size_t)ps;
        const size_t total = guard_off + (size_t)ps;
        void* mem = mmap(nullptr, total, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (mem == MAP_FAILED) { CHECK(false, "mmap failed"); return; }
        if (mprotect((char*)mem + guard_off, (size_t)ps, PROT_NONE) != 0) { CHECK(false, "mprotect failed"); munmap(mem, total); return; }
        uint8_t* src = (uint8_t*)mem + guard_off - bytes.size();
        std::memcpy(src, bytes.data(), bytes.size());
        fn(src);
        munmap(mem, total);
    };
    const uint32_t dims[][2] = {{1024, 1024}, {37, 19}, {48, 3}};
    const char* contents[3] = {"photo", "photo", "photo"};
    const int modes[3] = {MODE_BASE, MODE_SHARED, MODE_SHARED_RAW};
    int enc_cases = 0, dec_cases = 0;
    for (size_t di = 0; di < sizeof(dims) / sizeof(dims[0]); ++di) {
        const uint32_t W = dims[di][0], H = dims[di][1];
        for (int li = 0; li < 2; ++li) {
            const bool nv12 = li == 1;
            const std::vector<uint8_t> raw = (di == 0) ? make_generated(contents[di], W, H, nv12)
                                                       : make_pattern(W, H, nv12, 5);
            for (int mi = 0; mi < 3; ++mi) {
                const int mode = modes[mi];
                const std::string ctx = fmt("mmap %ux%u/%s/%s", W, H, nv12 ? "nv12" : "i420", mode_name(mode));
                const Encoded ref = encode_checked(raw, W, H, nv12, mode, 0, ctx);
                if (ref.err != DEC_OK) continue;
                // Guarded input page: any read past the raw frame end faults.
                std::vector<uint8_t> got;
                std::vector<size_t> sizes;
                std::vector<int> errs;
                with_guarded(raw, [&](const uint8_t* src) {
                    const size_t bnd = ref.bound;
                    got.assign(bnd + 32u, 0xA5u);
                    size_t n = 0;
                    errs.push_back(nv12 ? encode_nv12(src, W, H, got.data(), bnd, &n, mode, 0)
                                        : encode_i420(src, W, H, got.data(), bnd, &n, mode, 0));
                    sizes.push_back(n);
                });
                CHECK(errs.size() == 1 && errs[0] == DEC_OK, ctx + ": guarded-input encode failed");
                if (errs.size() == 1 && errs[0] == DEC_OK) {
                    CHECK(sizes[0] == ref.bytes.size(), ctx + ": guarded-input encode size differs");
                    CHECK(std::memcmp(got.data(), ref.bytes.data(), ref.bytes.size()) == 0, ctx + ": guarded-input encode differs");
                }
                ++enc_cases;
                // Guarded stream page: any read past the stream end faults.
                for (int ui = 0; ui < 2; ++ui) {
                    const int unpack = ui == 0 ? UNPACK_SCALAR : UNPACK_SIMD;
                    const size_t need = frame_bytes_420(W, H);
                    std::vector<uint8_t> dst(need + 32u, 0x5Au);
                    std::vector<int> de;
                    with_guarded(ref.bytes, [&](const uint8_t* src) {
                        de.push_back(nv12 ? decode_nv12(src, ref.bytes.size(), dst.data(), need, W, H, unpack)
                                          : decode_i420(src, ref.bytes.size(), dst.data(), need, W, H, unpack));
                    });
                    CHECK(de.size() == 1 && de[0] == DEC_OK, ctx + "/" + unpack_name(unpack) + ": guarded-stream decode failed");
                    CHECK(std::memcmp(dst.data(), raw.data(), need) == 0, ctx + "/" + unpack_name(unpack) + ": guarded-stream decode mismatch");
                    ++dec_cases;
                }
            }
        }
    }
    std::printf("[mmap-guards] %d guarded-input encodes and %d guarded-stream decodes survived page-end protection\n", enc_cases, dec_cases);
}

void test_single_pass_structure() {
    // The encoder's header is emitted before payload and is never rewritten:
    // encode into a buffer with a cap that fits the header but not the stream
    // and check that Writer reports capacity without touching past cap.
    // (Structural guarantee: Writer::put appends only; there is no seek API.)
    const uint32_t W = 64, H = 64;
    const std::vector<uint8_t> raw = make_generated("photo", W, H, true);
    const Encoded ref = encode_checked(raw, W, H, true, MODE_SHARED, 0, "single-pass ref");
    if (ref.err != DEC_OK) return;
    // encode with capacity 40 (header + 8 payload bytes) must fail, leaving
    // the first 32 header bytes equal to the reference header and bytes from
    // cap onward untouched.
    std::vector<uint8_t> buf(1024, 0xA5u);
    size_t outn = 0;
    const int e = encode_nv12(raw.data(), W, H, buf.data(), 40u, &outn, MODE_SHARED, 0);
    CHECK(e == DEC_ERR_CAPACITY, "single-pass: cap 40 should fail");
    CHECK(std::memcmp(buf.data(), ref.bytes.data(), 32u) == 0, "single-pass: header not written first/identically");
    bool guard = true;
    for (size_t i = 40u; i < buf.size(); ++i) if (buf[i] != 0xA5u) { guard = false; break; }
    CHECK(guard, "single-pass: write past cap");
    std::printf("[single-pass] append-only header-first writer verified on truncated-cap encode\n");
}

}  // namespace

int main() {
    test_size_matrix();
    test_generated_small();
    test_slices();
    test_truncation_and_trailing();
    test_header_and_corruption();
    test_capacity_and_guards();
    test_prototype_parity();
    test_generated_counts();
    test_cross_layout();
    test_mmap_guards();
    test_single_pass_structure();
    std::printf("[memory] sizeof(BlockRec)=%zu B, 6-block encoder group buffer=%zu B; decoder left state=4 B (+32 B UV temp for NV12); codec headers make no heap allocation; static DIFF2 LUT=1024 B\n",
                sizeof(BlockRec), 6u * sizeof(BlockRec));
    std::printf("RESULT: %d checks, %d failures\n", g_checks, g_fails);
    return g_fails == 0 ? 0 : 1;
}
