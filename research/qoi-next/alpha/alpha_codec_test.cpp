// QOI Next round-5 lean-alpha codec correctness + prototype parity test.
//
// Covers: RGBA32, YUVA420P, NV12A (alpha=1), plus RGB24/I420/NV12 (alpha=0);
// policies {2,4}, {2,3,4}, {2,4,5}, {2,3,4,5}, full; odd/tail geometry; scalar
// vs SIMD; capacity / truncation / corruption / trailing errors; independent
// tag scan; {2,4}->{2,4,5} block relation; alpha=0 parity with lean-hot; and
// payload/full-stream parity with the untouched C99 prototype for {2,4}
// (alpha=1 layouts use prototype alpha block order; prototype flags 0x04 vs
// lean flags 0x5C04 differ by design, so the payload is compared and the
// full stream after patching only the flags word).
//
// Usage:
//   alpha_codec_test --out results/verification.json [--root DIR]
//                    [--items research/qoi-next/alpha/items_alpha.tsv]
//                    [--dump-ref DIR] [--verbose]
#include "qn_alpha_encode.hpp"
#include "qn_alpha_decode.hpp"
#include "alpha_scan.hpp"
#include "qn_lean_encode.hpp"
#include "qn_lean_decode.hpp"
#include "qoi_next_proto.h"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <sys/stat.h>
#include <vector>

using namespace qnalpha;

static const int kLayouts[6] = {LAYOUT_RGB24, LAYOUT_RGBA32, LAYOUT_I420, LAYOUT_YUVA420P, LAYOUT_NV12, LAYOUT_NV12A};
static const int kPolicies[5] = {POLICY_2_4, POLICY_2_3_4, POLICY_2_4_5, POLICY_2_3_4_5, POLICY_FULL};
static const uint32_t kSizes[][2] = {
    {1, 1}, {1, 2}, {2, 1}, {2, 2}, {3, 2}, {3, 3}, {7, 5}, {15, 1}, {16, 1}, {17, 1},
    {17, 3}, {31, 2}, {31, 3}, {32, 2}, {33, 2}, {33, 3}, {37, 19}, {47, 3}, {48, 3},
    {63, 5}, {64, 64}, {65, 65}, {95, 7}, {280, 175}
};
static const size_t kSizeCount = sizeof(kSizes) / sizeof(kSizes[0]);
static const int kPatterns = 3;

struct Checker {
    long long checks = 0, failures = 0;
    std::vector<std::string> msgs;
    void ck(bool cond, const std::string& where, const std::string& what) {
        checks++;
        if (!cond) {
            failures++;
            if (msgs.size() < 200) msgs.push_back(where + ": " + what);
            if (failures <= 60) std::fprintf(stderr, "FAIL %s: %s\n", where.c_str(), what.c_str());
        }
    }
};
static Checker C;

static long long g_matrix_checks0 = 0, g_matrix_fail0 = 0, g_matrix_end = 0, g_matrix_end_fail = 0;
static long long g_err_checks0 = 0, g_err_fail0 = 0, g_err_end = 0, g_err_end_fail = 0;
static long long g_trunc_checks0 = 0, g_trunc_fail0 = 0, g_trunc_end = 0, g_trunc_end_fail = 0;
static long long g_corpus_checks0 = 0, g_corpus_fail0 = 0, g_corpus_end = 0, g_corpus_end_fail = 0;
static long long g_alpha0_cases = 0, g_relation_cases = 0, g_truncation_prefixes = 0, g_mutation_cases = 0;
static long long g_rel_conv5 = 0, g_rel_conv6 = 0, g_rel_saved = 0;

struct Parity {
    long long cases = 0, hdr = 0, payload = 0, patched = 0, cross = 0, fmt_reject = 0;
};
static Parity g_parity;
static long long g_corpus_items = 0, g_corpus_pixels = 0;

static std::string utc_now() {
    char b[64];
    std::time_t t = std::time(nullptr);
    std::tm tm;
    gmtime_r(&t, &tm);
    std::strftime(b, sizeof b, "%Y-%m-%dT%H:%M:%SZ", &tm);
    return b;
}
static uint32_t rd32le(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static void put32le(uint8_t* p, uint32_t v) {
    p[0] = (uint8_t)(v & 255u); p[1] = (uint8_t)((v >> 8) & 255u);
    p[2] = (uint8_t)((v >> 16) & 255u); p[3] = (uint8_t)((v >> 24) & 255u);
}
static std::string json_escape(const std::string& s) {
    std::string o;
    for (size_t i = 0; i < s.size(); ++i) {
        const char c = s[i];
        if (c == '"' || c == '\\') o += '\\';
        if (c == '\n') { o += "\\n"; continue; }
        o += c;
    }
    return o;
}
static bool read_file(const std::string& path, std::vector<uint8_t>& out) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    if (std::fseek(f, 0, SEEK_END) != 0) { std::fclose(f); return false; }
    const long n = std::ftell(f);
    if (n < 0) { std::fclose(f); return false; }
    std::fseek(f, 0, SEEK_SET);
    out.resize((size_t)n);
    const bool ok = (n == 0) || (std::fread(out.data(), 1, (size_t)n, f) == (size_t)n);
    std::fclose(f);
    return ok;
}
static bool write_file(const std::string& path, const uint8_t* data, size_t n) {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    const bool ok = (n == 0) || (std::fwrite(data, 1, n, f) == n);
    std::fclose(f);
    return ok;
}

static std::string wtag(const std::string& base, int layout, int policy, uint32_t W, uint32_t H, int pat) {
    char b[320];
    std::snprintf(b, sizeof b, "%s/%s/%s/%ux%u/p%d", base.c_str(), layout_name(layout), policy_name(policy), W, H, pat);
    return b;
}

// ---------------------------------------------------------------------------
// deterministic frames: channel rows built from 16-sample blocks of every kind
// (RUN, DIFF2, DIFF3-only, DIFF4, DIFF5-only, RAW, DIFF6-only) plus sharp
// resets; pat 1 = all zero (all RUN); pat 2 = 2-px 0x00/0x80 stripes (all RAW).
// ---------------------------------------------------------------------------
static void fill_channel_row(uint32_t W, uint32_t seed, int pat, std::vector<uint8_t>& out) {
    out.assign(W, 0);
    if (pat == 1) { std::fill(out.begin(), out.end(), (uint8_t)0); return; }
    if (pat == 2) {
        for (uint32_t x = 0; x < W; ++x) out[x] = ((((x / 2u) + seed) & 1u) != 0u) ? (uint8_t)0x80 : (uint8_t)0x00;
        return;
    }
    uint8_t left = 0;
    const uint32_t full = W / 16u;
    for (uint32_t gx = 0; gx < full; ++gx) {
        const int kind = (int)((gx + seed) % 7u);
        uint8_t v[16];
        int acc = (int)left;
        for (int i = 0; i < 16; ++i) {
            switch (kind) {
            case 0: v[i] = left; break;
            case 1: acc += (i & 1) ? -1 : 1; v[i] = (uint8_t)acc; break;
            case 2: acc += (i & 1) ? -6 : 6; v[i] = (uint8_t)acc; break;
            case 3: acc += (i & 1) ? -13 : 13; v[i] = (uint8_t)acc; break;
            case 4: v[i] = (uint8_t)((int)left + 100 + i * 37 + (int)seed * 11); break;
            case 5: acc += (i & 1) ? -4 : 3; v[i] = (uint8_t)acc; break;
            default: acc += (i & 1) ? -20 : 20; v[i] = (uint8_t)acc; break;
            }
        }
        for (int i = 0; i < 16; ++i) out[gx * 16u + (uint32_t)i] = v[i];
        left = v[15];
    }
    for (uint32_t i = 0; i < W % 16u; ++i) {
        const uint32_t x = full * 16u + i;
        out[x] = (uint8_t)((seed * 31u + i * 13u + x * 7u + 0x55u) & 255u);
    }
}

static void make_frame(int layout, uint32_t W, uint32_t H, int pat, std::vector<uint8_t>& raw) {
    raw.assign((size_t)raw_bytes_for(layout, W, H), 0);
    if (layout == LAYOUT_RGB24 || layout == LAYOUT_RGBA32) {
        const uint32_t ch = (layout == LAYOUT_RGBA32) ? 4u : 3u;
        std::vector<uint8_t> r, g, b, a;
        for (uint32_t y = 0; y < H; ++y) {
            fill_channel_row(W, 0x11u + y * 13u + 0u, pat, r);
            fill_channel_row(W, 0x11u + y * 13u + 3u, pat, g);
            fill_channel_row(W, 0x11u + y * 13u + 6u, pat, b);
            if (ch == 4u) fill_channel_row(W, 0x11u + y * 13u + 9u, pat, a);
            for (uint32_t x = 0; x < W; ++x) {
                uint8_t* p = raw.data() + ((size_t)y * W + x) * ch;
                p[0] = r[x]; p[1] = g[x]; p[2] = b[x];
                if (ch == 4u) p[3] = a[x];
            }
        }
        return;
    }
    const uint32_t cw = (W + 1u) / 2u, chh = (H + 1u) / 2u;
    const size_t ysize = (size_t)W * H, csize = (size_t)cw * chh;
    std::vector<uint8_t> Y(ysize), U(csize), V(csize), A, row;
    for (uint32_t y = 0; y < H; ++y) { fill_channel_row(W, 0xA0u + y * 17u, pat, row); std::memcpy(&Y[(size_t)y * W], row.data(), W); }
    for (uint32_t cy = 0; cy < chh; ++cy) {
        fill_channel_row(cw, 0xB0u + cy * 17u, pat, row); std::memcpy(&U[(size_t)cy * cw], row.data(), cw);
        fill_channel_row(cw, 0xC0u + cy * 17u, pat, row); std::memcpy(&V[(size_t)cy * cw], row.data(), cw);
    }
    if (layout_alpha(layout)) {
        A.resize(ysize);
        for (uint32_t y = 0; y < H; ++y) { fill_channel_row(W, 0xD0u + y * 17u, pat, row); std::memcpy(&A[(size_t)y * W], row.data(), W); }
    }
    std::memcpy(raw.data(), Y.data(), ysize);
    if (layout == LAYOUT_NV12 || layout == LAYOUT_NV12A) {
        for (size_t i = 0; i < csize; ++i) { raw[ysize + 2u * i] = U[i]; raw[ysize + 2u * i + 1u] = V[i]; }
    } else {
        std::memcpy(raw.data() + ysize, U.data(), csize);
        std::memcpy(raw.data() + ysize + csize, V.data(), csize);
    }
    if (layout_alpha(layout)) std::memcpy(raw.data() + ysize + 2u * csize, A.data(), ysize);
}

// ---------------------------------------------------------------------------
// codec helpers
// ---------------------------------------------------------------------------
static int encode_into(int layout, int policy, const std::vector<uint8_t>& raw, uint32_t W, uint32_t H,
                       std::vector<uint8_t>& out, size_t cap = (size_t)-1) {
    const size_t bound = encode_bound(layout, W, H);
    out.assign(bound + 64u, 0xA5u);
    const size_t use = (cap == (size_t)-1) ? bound : cap;
    size_t n = 0;
    const int e = encode_frame(layout, raw.data(), W, H, out.data(), use, &n, policy);
    if (e == DEC_OK) out.resize(n);
    return e;
}
static int decode_into(int layout, const std::vector<uint8_t>& stream, uint32_t W, uint32_t H,
                       int unpack, int policy, std::vector<uint8_t>& out) {
    out.assign((size_t)raw_bytes_for(layout, W, H), 0x5Au);
    return decode_frame(layout, stream.data(), stream.size(), out.data(), out.size(), W, H, unpack, policy);
}

static int encode_checked(int layout, int policy, uint32_t W, uint32_t H, int pat,
                          const std::vector<uint8_t>& raw, std::vector<uint8_t>& stream,
                          const std::string& tag) {
    const std::string where = tag;
    const size_t bound = encode_bound(layout, W, H);
    C.ck(raw.size() == (size_t)raw_bytes_for(layout, W, H), where, "raw size matches raw_bytes_for");
    std::vector<uint8_t> buf(bound + 64u, 0xA5u);
    size_t n = 0;
    int e = encode_frame(layout, raw.data(), W, H, buf.data(), bound, &n, policy);
    C.ck(e == DEC_OK, where, "encode ok");
    if (e != DEC_OK) return e;
    C.ck(n >= 32u && n <= bound, where, "32 <= n <= encode_bound");
    bool sentinel = true;
    for (size_t i = 0; i < 64u; ++i) if (buf[n + i] != 0xA5u) { sentinel = false; break; }
    C.ck(sentinel, where, "no writes past out_size");
    std::vector<uint8_t> small(bound, 0);
    size_t n2 = 0;
    const int e2 = encode_frame(layout, raw.data(), W, H, small.data(), bound - 1u, &n2, policy);
    C.ck(e2 == DEC_ERR_CAPACITY, where, "encode cap=bound-1 -> CAPACITY");
    stream.assign(buf.begin(), buf.begin() + (ptrdiff_t)n);

    C.ck(std::memcmp(stream.data(), "QNXT", 4) == 0, where, "magic");
    C.ck(stream[4] == 1u && stream[5] == (uint8_t)layout_model(layout) && stream[6] == (uint8_t)layout_sampling(layout) &&
         stream[7] == (uint8_t)layout_alpha(layout), where, "header model/sampling/alpha");
    C.ck(rd32le(stream.data() + 8) == W && rd32le(stream.data() + 12) == H, where, "header dims");
    C.ck(rd32le(stream.data() + 16) == stream_flags(policy_mask(policy)), where, "header flags");
    C.ck(rd32le(stream.data() + 24) == (uint32_t)expected_full_tags(layout, W, H), where, "header total_tags");
    C.ck(stream[20] == 0 && stream[21] == 0 && stream[22] == 0 && stream[23] == 0 &&
         stream[28] == 0 && stream[29] == 0 && stream[30] == 0 && stream[31] == 0, where, "header reserved zero");

    std::vector<qnscan::BlockView> blocks;
    qnscan::ScanStats st;
    std::string serr;
    const bool ok = qnscan::scan_stream(stream, layout, W, H, policy, blocks, st, serr);
    C.ck(ok, where, "independent scan ok: " + serr);
    if (ok) {
        C.ck(st.tags == expected_full_tags(layout, W, H), where, "scan tags == expected_full_tags");
        C.ck(st.bytes == stream.size(), where, "scan consumes whole stream");
    }

    const size_t rsz = (size_t)raw_bytes_for(layout, W, H);
    for (int ui = 0; ui < 2; ++ui) {
        std::vector<uint8_t> dec;
        const int de = decode_into(layout, stream, W, H, ui == 0 ? UNPACK_SCALAR : UNPACK_SIMD, policy, dec);
        const char* un = (ui == 0) ? "scalar" : "simd";
        C.ck(de == DEC_OK, where, std::string("decode ") + un + " ok");
        C.ck(de == DEC_OK && std::memcmp(dec.data(), raw.data(), rsz) == 0, where, std::string("decode ") + un + " == raw");
    }
    return DEC_OK;
}

static void alpha0_lean_check(int layout, int policy, uint32_t W, uint32_t H,
                              const std::vector<uint8_t>& raw, const std::vector<uint8_t>& ours,
                              const std::string& tag) {
    if (layout_alpha(layout)) return;
    g_alpha0_cases++;
    const size_t lb = qnlean::encode_bound(layout, W, H);
    std::vector<uint8_t> ls(lb, 0x5Au);
    size_t ln = 0;
    const int le = qnlean::encode_frame(layout, raw.data(), W, H, ls.data(), ls.size(), &ln, policy);
    C.ck(le == qnlean::DEC_OK, tag, "lean-hot encode ok");
    if (le != qnlean::DEC_OK) return;
    ls.resize(ln);
    C.ck(ls == ours, tag, "alpha=0 encoding byte-identical to lean-hot");
    for (int ui = 0; ui < 2; ++ui) {
        std::vector<uint8_t> ld((size_t)raw_bytes_for(layout, W, H), 0x5Au);
        const int de = qnlean::decode_frame(layout, ours.data(), ours.size(), ld.data(), ld.size(), W, H,
                                            ui == 0 ? qnlean::UNPACK_SCALAR : qnlean::UNPACK_SIMD, policy);
        C.ck(de == qnlean::DEC_OK && std::memcmp(ld.data(), raw.data(), raw.size()) == 0, tag,
             "lean-hot decodes alpha=0 stream to raw");
    }
}

static void diff6_payload_in_range_ck(const uint8_t* p, const std::string& tag, const std::string& where) {
    uint32_t buf = 0;
    int nbits = 0, q = 0, mn = 127, mx = -128;
    for (int i = 0; i < 16; ++i) {
        while (nbits < 6) { buf |= (uint32_t)p[q++] << nbits; nbits += 8; }
        const uint32_t raw = buf & 63u;
        buf >>= 6; nbits -= 6;
        const int r = (raw & 32u) ? (int)raw - 64 : (int)raw;
        if (r < mn) mn = r;
        if (r > mx) mx = r;
    }
    C.ck(mn >= -32 && mx <= 31, tag, where + " DIFF6 residuals in [-32,31]");
}

static void relation_check(int layout, const std::vector<uint8_t>& low, const std::vector<uint8_t>& high,
                           int lowPolicy, int highPolicy, uint32_t W, uint32_t H,
                           const std::string& tag) {
    g_relation_cases++;
    const int added = policy_mask(highPolicy) & ~policy_mask(lowPolicy);
    std::vector<qnscan::BlockView> lb, hb;
    qnscan::ScanStats ls, hs;
    std::string le, he;
    const bool lok = qnscan::scan_stream(low, layout, W, H, lowPolicy, lb, ls, le);
    const bool hok = qnscan::scan_stream(high, layout, W, H, highPolicy, hb, hs, he);
    C.ck(lok && hok, tag, "scan low/high ok: " + le + " " + he);
    if (!lok || !hok) return;
    C.ck(lb.size() == hb.size(), tag, "same block count");
    if (lb.size() != hb.size()) return;
    bool ok = true;
    long long c5 = 0, c6 = 0;
    for (size_t i = 0; i < lb.size(); ++i) {
        const qnscan::BlockView& a = lb[i];
        const qnscan::BlockView& b = hb[i];
        if (a.kind == b.kind) {
            if (a.data_len != b.data_len) { ok = false; break; }
            if (a.data_len && std::memcmp(low.data() + a.data_off, high.data() + b.data_off, a.data_len) != 0) { ok = false; break; }
        } else if (a.kind == 0x03 && b.kind == 0x07 && (added & 0x08)) {
            if (b.data_len != 10 || !qnscan::diff5_payload_in_range(high.data() + b.data_off)) { ok = false; break; }
            c5++;
        } else if (a.kind == 0x03 && b.kind == 0x08 && (added & 0x10)) {
            if (b.data_len != 12) { ok = false; break; }
            diff6_payload_in_range_ck(high.data() + b.data_off, tag, "relation");
            c6++;
        } else {
            ok = false;
            break;
        }
    }
    C.ck(ok, tag, "block relation: identical blocks or RAW -> newly enabled tier");
    if (!ok) return;
    const long long saved = (long long)low.size() - (long long)high.size();
    C.ck(saved == c5 * 6 + c6 * 4, tag, "bytes saved == 6*T5 + 4*T6");
    g_rel_conv5 += c5;
    g_rel_conv6 += c6;
    g_rel_saved += saved;
}

// ---------------------------------------------------------------------------
// untouched C99 prototype adapter (independent reference for {2,4})
// ---------------------------------------------------------------------------
static uint32_t proto_format(int layout) {
    switch (layout) {
    case LAYOUT_RGB24: return QN_FMT_RGB24;
    case LAYOUT_RGBA32: return QN_FMT_RGBA32;
    case LAYOUT_I420: return QN_FMT_I420;
    case LAYOUT_YUVA420P: return QN_FMT_YUVA420;
    case LAYOUT_NV12: return 0xB0u;
    case LAYOUT_NV12A: return 0xB4u;
    default: return 0xFFFFFFFFu;
    }
}
static void proto_set_planes(qn_desc& d, int layout, uint8_t* base, uint32_t W, uint32_t H) {
    const size_t ys = (size_t)W * H;
    const uint32_t cw = (W + 1u) / 2u, ch = (H + 1u) / 2u;
    const size_t cs = (size_t)cw * ch;
    auto set = [&](int idx, uint8_t* p, size_t stride, size_t cap) {
        d.planes[idx].data = p; d.planes[idx].stride = stride; d.planes[idx].capacity = cap;
    };
    if (layout == LAYOUT_RGB24 || layout == LAYOUT_RGBA32) {
        const uint32_t chn = (layout == LAYOUT_RGBA32) ? 4u : 3u;
        set(0, base, (size_t)W * chn, ys * chn);
    } else if (layout == LAYOUT_I420) {
        set(0, base, W, ys); set(1, base + ys, cw, cs); set(2, base + ys + cs, cw, cs);
    } else if (layout == LAYOUT_YUVA420P) {
        set(0, base, W, ys); set(1, base + ys, cw, cs); set(2, base + ys + cs, cw, cs);
        set(3, base + ys + 2u * cs, W, ys);
    } else if (layout == LAYOUT_NV12) {
        set(0, base, W, ys); set(1, base + ys, (size_t)cw * 2u, 2u * cs);
    } else if (layout == LAYOUT_NV12A) {
        set(0, base, W, ys); set(1, base + ys, (size_t)cw * 2u, 2u * cs); set(2, base + ys + 2u * cs, W, ys);
    }
}
static bool proto_encode(int layout, const std::vector<uint8_t>& raw, uint32_t W, uint32_t H,
                         std::vector<uint8_t>& out, std::string& err) {
    qn_desc d;
    std::memset(&d, 0, sizeof d);
    d.width = W; d.height = H; d.format = proto_format(layout);
    d.options.dict = QN_DICT_NONE;
    d.options.diff2 = 1u;
    proto_set_planes(d, layout, const_cast<uint8_t*>(raw.data()), W, H);
    const size_t bound = qn_encode_bound(&d);
    if (bound == 0) { err = "prototype encode_bound == 0"; return false; }
    out.assign(bound, 0xA5u);
    size_t n = 0;
    const int e = qn_encode(&d, out.data(), out.size(), &n);
    if (e != QN_OK) { err = "prototype qn_encode err=" + std::to_string(e); return false; }
    out.resize(n);
    return true;
}
static bool proto_decode(int layout, const std::vector<uint8_t>& stream, uint32_t W, uint32_t H,
                         std::vector<uint8_t>& out, int& err) {
    out.assign((size_t)raw_bytes_for(layout, W, H), 0x5Au);
    qn_desc d;
    std::memset(&d, 0, sizeof d);
    d.width = 0; d.height = 0; d.format = proto_format(layout);
    proto_set_planes(d, layout, out.data(), W, H);
    size_t consumed = 0;
    err = qn_decode(stream.data(), stream.size(), &d, &consumed);
    if (err != QN_OK) return false;
    if (consumed != stream.size()) { err = 9000; return false; }
    if (d.width != W || d.height != H) { err = 9001; return false; }
    return true;
}

static void proto_parity_raw(int layout, uint32_t W, uint32_t H, const std::vector<uint8_t>& raw,
                             const std::string& tag) {
    g_parity.cases++;
    std::vector<uint8_t> ours;
    const int oe = encode_into(layout, POLICY_2_4, raw, W, H, ours);
    C.ck(oe == DEC_OK, tag, "alpha {2,4} encode ok");
    std::vector<uint8_t> proto;
    std::string perr;
    const bool pok = proto_encode(layout, raw, W, H, proto, perr);
    C.ck(pok, tag, "prototype encode ok: " + perr);
    if (oe != DEC_OK || !pok) return;
    bool hdr = ours.size() >= 32u && proto.size() >= 32u &&
               std::memcmp(ours.data(), proto.data(), 16u) == 0 &&
               std::memcmp(ours.data() + 20u, proto.data() + 20u, 12u) == 0;
    C.ck(hdr, tag, "header bytes except flags equal prototype");
    if (hdr) g_parity.hdr++;
    C.ck(rd32le(ours.data() + 16) == stream_flags(0x05), tag, "our flags == 0x5C04");
    C.ck(rd32le(proto.data() + 16) == 0x04u, tag, "prototype flags == 0x0004");
    const bool same_len = ours.size() == proto.size();
    C.ck(same_len, tag, "stream length == prototype");
    const bool payload = same_len && std::memcmp(ours.data() + 32u, proto.data() + 32u, ours.size() - 32u) == 0;
    C.ck(payload, tag, "payload byte-equal to prototype");
    if (payload) g_parity.payload++;
    std::vector<uint8_t> patched = ours;
    put32le(patched.data() + 16, 0x04u);
    const bool full = (patched == proto);
    C.ck(full, tag, "full stream equal after patching only flags to 0x04");
    if (full) g_parity.patched++;
    std::vector<uint8_t> pdec;
    int pe = 0;
    const bool pdok = proto_decode(layout, patched, W, H, pdec, pe);
    C.ck(pdok && pdec == raw, tag, "prototype decodes our flags-patched stream to raw");
    std::vector<uint8_t> pstream = proto;
    put32le(pstream.data() + 16, stream_flags(0x05));
    std::vector<uint8_t> odec;
    const int o2 = decode_into(layout, pstream, W, H, UNPACK_SIMD, POLICY_2_4, odec);
    C.ck(o2 == DEC_OK && odec == raw, tag, "our decoder decodes prototype stream (flags patched) to raw");
    if (o2 == DEC_OK && odec == raw) g_parity.cross++;
    std::vector<uint8_t> rejected;
    const int o3 = decode_into(layout, proto, W, H, UNPACK_SIMD, POLICY_2_4, rejected);
    C.ck(o3 == DEC_ERR_FORMAT, tag, "our decoder rejects prototype flags with FORMAT (documented flag difference)");
    if (o3 == DEC_ERR_FORMAT) g_parity.fmt_reject++;
}

// ---------------------------------------------------------------------------
// matrix: all layouts x policies x sizes x patterns
// ---------------------------------------------------------------------------
static void test_matrix() {
    g_matrix_checks0 = C.checks;
    g_matrix_fail0 = C.failures;
    for (size_t li = 0; li < 6; ++li) {
        const int layout = kLayouts[li];
        for (size_t si = 0; si < kSizeCount; ++si) {
            const uint32_t W = kSizes[si][0], H = kSizes[si][1];
            for (int pat = 0; pat < kPatterns; ++pat) {
                std::vector<uint8_t> raw;
                make_frame(layout, W, H, pat, raw);
                std::vector<uint8_t> streams[5];
                for (int pi = 0; pi < 5; ++pi) {
                    const std::string tag = wtag("matrix", layout, kPolicies[pi], W, H, pat);
                    const int e = encode_checked(layout, kPolicies[pi], W, H, pat, raw, streams[pi], tag);
                    if (e != DEC_OK) continue;
                    alpha0_lean_check(layout, kPolicies[pi], W, H, raw, streams[pi], tag);
                }
                relation_check(layout, streams[0], streams[2], POLICY_2_4, POLICY_2_4_5, W, H, wtag("rel245", layout, POLICY_2_4_5, W, H, pat));
                relation_check(layout, streams[1], streams[3], POLICY_2_3_4, POLICY_2_3_4_5, W, H, wtag("rel345", layout, POLICY_2_3_4_5, W, H, pat));
                relation_check(layout, streams[3], streams[4], POLICY_2_3_4_5, POLICY_FULL, W, H, wtag("relfull", layout, POLICY_FULL, W, H, pat));
                proto_parity_raw(layout, W, H, raw, wtag("proto", layout, POLICY_2_4, W, H, pat));
            }
        }
    }
    g_matrix_end = C.checks;
    g_matrix_end_fail = C.failures;
    std::printf("[matrix] checks=%lld failures=%lld alpha0_lean_cases=%lld relation_cases=%lld proto_cases=%lld\n",
                g_matrix_end - g_matrix_checks0, g_matrix_end_fail - g_matrix_fail0, g_alpha0_cases, g_relation_cases, g_parity.cases);
    std::fflush(stdout);
}

// ---------------------------------------------------------------------------
// truncation: every strict prefix of representative alpha=1 streams must fail
// ---------------------------------------------------------------------------
static void test_truncation() {
    g_trunc_checks0 = C.checks;
    g_trunc_fail0 = C.failures;
    static const uint32_t tsz[][2] = {{1, 1}, {3, 2}, {17, 3}, {32, 2}, {33, 3}, {47, 7}, {65, 5}};
    static const int tp[2] = {POLICY_2_4, POLICY_2_4_5};
    for (int layout : {LAYOUT_RGBA32, LAYOUT_YUVA420P, LAYOUT_NV12A}) {
        for (size_t s = 0; s < sizeof(tsz) / sizeof(tsz[0]); ++s) {
            const uint32_t W = tsz[s][0], H = tsz[s][1];
            for (int pj = 0; pj < 2; ++pj) {
                const int policy = tp[pj];
                std::vector<uint8_t> raw, stream;
                make_frame(layout, W, H, 0, raw);
                if (encode_into(layout, policy, raw, W, H, stream) != DEC_OK) {
                    C.ck(false, "trunc", "encode failed");
                    continue;
                }
                const std::string tag = wtag("trunc", layout, policy, W, H, 0);
                const size_t rsz = (size_t)raw_bytes_for(layout, W, H);
                for (size_t cut = 0; cut < stream.size(); ++cut) {
                    std::vector<uint8_t> part(stream.begin(), stream.begin() + (ptrdiff_t)cut);
                    for (int ui = 0; ui < 2; ++ui) {
                        std::vector<uint8_t> dst(rsz, 0x5Au);
                        const int e = decode_frame(layout, part.data(), part.size(), dst.data(), dst.size(), W, H,
                                                   ui == 0 ? UNPACK_SCALAR : UNPACK_SIMD, policy);
                        C.ck(e != DEC_OK, tag + "/cut=" + std::to_string(cut), "strict prefix rejected");
                        g_truncation_prefixes++;
                    }
                }
            }
        }
    }
    g_trunc_end = C.checks;
    g_trunc_end_fail = C.failures;
    std::printf("[truncation] checks=%lld failures=%lld prefixes=%lld\n",
                g_trunc_end - g_trunc_checks0, g_trunc_end_fail - g_trunc_fail0, g_truncation_prefixes / 2);
    std::fflush(stdout);
}

// ---------------------------------------------------------------------------
// errors / header mutations / capacity / trailing / disabled tag / fuzz parity
// ---------------------------------------------------------------------------
static void test_errors() {
    g_err_checks0 = C.checks;
    g_err_fail0 = C.failures;
    static const int els[3] = {LAYOUT_RGBA32, LAYOUT_YUVA420P, LAYOUT_NV12A};
    static const uint32_t dims[3][2] = {{33, 3}, {47, 5}, {32, 4}};
    for (int k = 0; k < 3; ++k) {
        const int layout = els[k];
        const uint32_t W = dims[k][0], H = dims[k][1];
        const std::string tag = std::string("errors/") + layout_name(layout);
        std::vector<uint8_t> raw, stream;
        make_frame(layout, W, H, 0, raw);
        C.ck(encode_into(layout, POLICY_2_4_5, raw, W, H, stream) == DEC_OK, tag, "encode ok");
        const size_t rsz = raw.size();
        size_t n = 0;
        const size_t bound = encode_bound(layout, W, H);
        std::vector<uint8_t> buf(bound, 0);

        C.ck(encode_frame(layout, nullptr, W, H, buf.data(), bound, &n, POLICY_2_4_5) == DEC_ERR_ARGUMENT, tag, "enc null src ARGUMENT");
        C.ck(encode_frame(layout, raw.data(), W, H, nullptr, bound, &n, POLICY_2_4_5) == DEC_ERR_ARGUMENT, tag, "enc null dst ARGUMENT");
        C.ck(encode_frame(layout, raw.data(), 0, H, buf.data(), bound, &n, POLICY_2_4_5) == DEC_ERR_DIMENSION, tag, "enc W=0 DIMENSION");
        C.ck(encode_frame(layout, raw.data(), W, 0, buf.data(), bound, &n, POLICY_2_4_5) == DEC_ERR_DIMENSION, tag, "enc H=0 DIMENSION");
        C.ck(encode_frame(99, raw.data(), W, H, buf.data(), bound, &n, POLICY_2_4_5) == DEC_ERR_ARGUMENT, tag, "enc bad layout ARGUMENT");
        C.ck(encode_frame(layout, raw.data(), W, H, buf.data(), bound, &n, 99) == DEC_ERR_UNSUPPORTED, tag, "enc bad policy UNSUPPORTED");
        C.ck(encode_frame(layout, raw.data(), W, H, buf.data(), 0, &n, POLICY_2_4_5) == DEC_ERR_CAPACITY, tag, "enc cap 0 CAPACITY");

        // decoder argument / capacity / trailing / header errors
        {
            std::vector<uint8_t> dst(rsz, 0);
            C.ck(decode_frame(layout, nullptr, stream.size(), dst.data(), dst.size(), W, H, UNPACK_SIMD, POLICY_2_4_5) == DEC_ERR_ARGUMENT, tag, "dec null src ARGUMENT");
            C.ck(decode_frame(layout, stream.data(), stream.size(), nullptr, rsz, W, H, UNPACK_SIMD, POLICY_2_4_5) == DEC_ERR_ARGUMENT, tag, "dec null dst ARGUMENT");
            C.ck(decode_frame(layout, stream.data(), stream.size(), dst.data(), rsz - 1u, W, H, UNPACK_SIMD, POLICY_2_4_5) == DEC_ERR_CAPACITY, tag, "dec dst_size raw-1 CAPACITY");
            C.ck(decode_frame(layout, stream.data(), stream.size(), dst.data(), dst.size(), W, H, UNPACK_SIMD, 99) == DEC_ERR_UNSUPPORTED, tag, "dec bad policy UNSUPPORTED");
            C.ck(decode_frame(99, stream.data(), stream.size(), dst.data(), dst.size(), W, H, UNPACK_SIMD, POLICY_2_4_5) == DEC_ERR_ARGUMENT, tag, "dec bad layout ARGUMENT");
            C.ck(decode_frame(layout, stream.data(), 31, dst.data(), dst.size(), W, H, UNPACK_SIMD, POLICY_2_4_5) == DEC_ERR_TRUNCATED, tag, "dec 31-byte stream TRUNCATED");
            C.ck(decode_frame(layout, stream.data(), 0, dst.data(), dst.size(), W, H, UNPACK_SIMD, POLICY_2_4_5) == DEC_ERR_TRUNCATED, tag, "dec 0-byte stream TRUNCATED");
            std::vector<uint8_t> tr = stream; tr.push_back(0x00u);
            C.ck(decode_frame(layout, tr.data(), tr.size(), dst.data(), dst.size(), W, H, UNPACK_SIMD, POLICY_2_4_5) == DEC_ERR_TRAILING, tag, "dec trailing byte TRAILING");
            std::vector<uint8_t> bad = stream;
            bad[16] ^= 0x01u;
            C.ck(decode_frame(layout, bad.data(), bad.size(), dst.data(), dst.size(), W, H, UNPACK_SIMD, POLICY_2_4_5) == DEC_ERR_FORMAT, tag, "dec flags mismatch FORMAT");
            bad = stream; bad[21] = 1u;
            C.ck(decode_frame(layout, bad.data(), bad.size(), dst.data(), dst.size(), W, H, UNPACK_SIMD, POLICY_2_4_5) == DEC_ERR_CORRUPT, tag, "dec slice_rows reserved CORRUPT");
            bad = stream; bad[31] = 1u;
            C.ck(decode_frame(layout, bad.data(), bad.size(), dst.data(), dst.size(), W, H, UNPACK_SIMD, POLICY_2_4_5) == DEC_ERR_CORRUPT, tag, "dec header reserved CORRUPT");
            bad = stream; bad[0] = 'X';
            C.ck(decode_frame(layout, bad.data(), bad.size(), dst.data(), dst.size(), W, H, UNPACK_SIMD, POLICY_2_4_5) == DEC_ERR_MAGIC, tag, "dec bad magic MAGIC");
            bad = stream; bad[4] = 2u;
            C.ck(decode_frame(layout, bad.data(), bad.size(), dst.data(), dst.size(), W, H, UNPACK_SIMD, POLICY_2_4_5) == DEC_ERR_VERSION, tag, "dec bad version VERSION");
            bad = stream; bad[7] ^= 1u;
            C.ck(decode_frame(layout, bad.data(), bad.size(), dst.data(), dst.size(), W, H, UNPACK_SIMD, POLICY_2_4_5) == DEC_ERR_FORMAT, tag, "dec alpha byte mismatch FORMAT");
            bad = stream; bad[8] ^= 1u;
            C.ck(decode_frame(layout, bad.data(), bad.size(), dst.data(), dst.size(), W, H, UNPACK_SIMD, POLICY_2_4_5) == DEC_ERR_DIMENSION, tag, "dec width mismatch DIMENSION");
            bad = stream; put32le(bad.data() + 24, rd32le(bad.data() + 24) + 1u);
            C.ck(decode_frame(layout, bad.data(), bad.size(), dst.data(), dst.size(), W, H, UNPACK_SIMD, POLICY_2_4_5) == DEC_ERR_CORRUPT, tag, "dec total_tags+1 CORRUPT");
            if (rd32le(stream.data() + 24) > 0u) {
                bad = stream; put32le(bad.data() + 24, rd32le(bad.data() + 24) - 1u);
                C.ck(decode_frame(layout, bad.data(), bad.size(), dst.data(), dst.size(), W, H, UNPACK_SIMD, POLICY_2_4_5) == DEC_ERR_CORRUPT, tag, "dec total_tags-1 CORRUPT");
            }
            // wrong model / sampling / alpha via a different layout
            const int wrong = (layout == LAYOUT_RGBA32) ? LAYOUT_RGB24 : (layout == LAYOUT_YUVA420P ? LAYOUT_I420 : LAYOUT_NV12);
            C.ck(decode_frame(wrong, stream.data(), stream.size(), dst.data(), dst.size(), W, H, UNPACK_SIMD, POLICY_2_4_5) == DEC_ERR_FORMAT, tag, "dec alpha stream as alpha=0 layout FORMAT");
            // alpha=0 controls: wrong alpha layouts
            if (layout == LAYOUT_RGBA32) {
                C.ck(decode_frame(LAYOUT_YUVA420P, stream.data(), stream.size(), dst.data(), dst.size(), W, H, UNPACK_SIMD, POLICY_2_4_5) == DEC_ERR_FORMAT, tag, "dec RGB stream as YUV FORMAT");
            }
        }
        // disabled / illegal tag corruption
        {
            std::vector<qnscan::BlockView> blocks; qnscan::ScanStats st; std::string err;
            C.ck(qnscan::scan_stream(stream, layout, W, H, POLICY_2_4_5, blocks, st, err), tag, "scan for tag corruption");
            for (size_t bi = 0; bi < blocks.size() && bi < 40; ++bi) {
                if (blocks[bi].kind == 0) continue;
                std::vector<uint8_t> bad = stream;
                bad[blocks[bi].tag_off] = 0x40u;
                C.ck(decode_frame(layout, bad.data(), bad.size(), buf.data(), rsz, W, H, UNPACK_SIMD, POLICY_2_4_5) == DEC_ERR_CORRUPT,
                     tag + "/block" + std::to_string(bi), "INDEX tag 0x40 -> CORRUPT");
                bad = stream;
                bad[blocks[bi].tag_off] = 0x09u;
                C.ck(decode_frame(layout, bad.data(), bad.size(), buf.data(), rsz, W, H, UNPACK_SIMD, POLICY_2_4_5) == DEC_ERR_CORRUPT,
                     tag + "/block" + std::to_string(bi), "illegal tag 0x09 -> CORRUPT");
                break;
            }
            // {2,4,5} stream re-labelled as {2,4} must reject DIFF5 as CORRUPT
            std::vector<uint8_t> bad = stream;
            put32le(bad.data() + 16, stream_flags(0x05));
            C.ck(decode_frame(layout, bad.data(), bad.size(), buf.data(), rsz, W, H, UNPACK_SIMD, POLICY_2_4) == DEC_ERR_CORRUPT,
                 tag, "DIFF5 tag under {2,4} flags -> CORRUPT");
        }
        // single-bit mutation parity (scalar vs SIMD status/output)
        {
            std::vector<uint8_t> base, stream2;
            make_frame(layout, 17, 5, 0, base);
            for (int policy : {POLICY_2_4, POLICY_2_4_5}) {
                if (encode_into(layout, policy, base, 17, 5, stream2) != DEC_OK) { C.ck(false, tag, "mutation encode"); continue; }
                for (size_t pos = 0; pos < stream2.size(); ++pos) {
                    std::vector<uint8_t> m = stream2;
                    m[pos] ^= (uint8_t)(1u << ((pos * 7u + 3u) % 8u));
                    std::vector<uint8_t> d0, d1;
                    const int e0 = decode_into(layout, m, 17, 5, UNPACK_SCALAR, policy, d0);
                    const int e1 = decode_into(layout, m, 17, 5, UNPACK_SIMD, policy, d1);
                    C.ck(e0 == e1, tag + "/mut" + std::to_string(pos) + "/" + policy_name(policy), "scalar/SIMD status parity on mutation");
                    if (e0 == DEC_OK && e1 == DEC_OK) C.ck(d0 == d1, tag + "/mut" + std::to_string(pos), "scalar/SIMD output parity on mutation");
                    g_mutation_cases++;
                }
            }
        }
    }
    g_err_end = C.checks;
    g_err_end_fail = C.failures;
    std::printf("[errors] checks=%lld failures=%lld mutation_cases=%lld\n",
                g_err_end - g_err_checks0, g_err_end_fail - g_err_fail0, g_mutation_cases);
    std::fflush(stdout);
}

// ---------------------------------------------------------------------------
// corpus: 15 alpha items, prototype parity on real RGBA32/YUVA420P/NV12A (+ alpha=0)
// ---------------------------------------------------------------------------
struct Item {
    std::string name, group, category;
    uint32_t W = 0, H = 0;
    std::string rgba32, rgb24, i420, nv12;
};
static std::vector<Item> read_items(const std::string& path, const std::string& root) {
    std::vector<Item> items;
    std::ifstream f(path.c_str());
    std::string line;
    if (!std::getline(f, line)) return items;
    std::vector<std::string> cols;
    {
        std::stringstream ss(line);
        std::string c;
        while (std::getline(ss, c, '\t')) { if (!c.empty() && c.back() == '\r') c.pop_back(); cols.push_back(c); }
    }
    std::map<std::string, size_t> idx;
    for (size_t i = 0; i < cols.size(); ++i) idx[cols[i]] = i;
    std::vector<std::string> need = {"name", "group", "category", "width", "height", "rgba32", "rgb24", "i420", "nv12"};
    for (const std::string& n : need) if (!idx.count(n)) return items;
    while (std::getline(f, line)) {
        if (line.empty()) continue;
        std::vector<std::string> flds;
        std::stringstream ss(line);
        std::string c;
        while (std::getline(ss, c, '\t')) { if (!c.empty() && c.back() == '\r') c.pop_back(); flds.push_back(c); }
        if (flds.size() < cols.size()) continue;
        Item it;
        it.name = flds[idx["name"]]; it.group = flds[idx["group"]]; it.category = flds[idx["category"]];
        it.W = (uint32_t)std::strtoul(flds[idx["width"]].c_str(), nullptr, 10);
        it.H = (uint32_t)std::strtoul(flds[idx["height"]].c_str(), nullptr, 10);
        auto full = [&](const std::string& p) { return root + "/" + p; };
        it.rgba32 = full(flds[idx["rgba32"]]); it.rgb24 = full(flds[idx["rgb24"]]);
        it.i420 = full(flds[idx["i420"]]); it.nv12 = full(flds[idx["nv12"]]);
        items.push_back(it);
    }
    return items;
}

static void test_corpus(const std::string& items_path, const std::string& root) {
    g_corpus_checks0 = C.checks;
    g_corpus_fail0 = C.failures;
    std::vector<Item> items = read_items(items_path, root);
    C.ck(items.size() == 15, "corpus", "15 alpha items in items_alpha.tsv (got " + std::to_string(items.size()) + ")");
    for (size_t ii = 0; ii < items.size(); ++ii) {
        const Item& it = items[ii];
        const uint32_t W = it.W, H = it.H;
        const std::string tag = "corpus/" + it.name;
        std::vector<uint8_t> rgba, rgb, i420, nv12;
        C.ck(read_file(it.rgba32, rgba), tag, "read rgba32");
        C.ck(read_file(it.rgb24, rgb), tag, "read rgb24");
        C.ck(read_file(it.i420, i420), tag, "read i420");
        C.ck(read_file(it.nv12, nv12), tag, "read nv12");
        if (rgba.size() != (size_t)W * H * 4u || rgb.size() != (size_t)W * H * 3u ||
            i420.size() != (size_t)raw_bytes_for(LAYOUT_I420, W, H) || nv12.size() != i420.size()) {
            C.ck(false, tag, "raw sizes match manifest geometry");
            continue;
        }
        g_corpus_items++;
        g_corpus_pixels += (long long)W * H;
        const size_t ys = (size_t)W * H, cs = (size_t)((W + 1u) / 2u) * ((H + 1u) / 2u);
        std::vector<uint8_t> yuva(i420.size() + ys), nv12a(nv12.size() + ys);
        std::memcpy(yuva.data(), i420.data(), i420.size());
        std::memcpy(nv12a.data(), nv12.data(), nv12.size());
        for (size_t i = 0; i < ys; ++i) { yuva[i420.size() + i] = rgba[4u * i + 3u]; nv12a[nv12.size() + i] = rgba[4u * i + 3u]; }
        C.ck(yuva.size() == (size_t)raw_bytes_for(LAYOUT_YUVA420P, W, H), tag, "constructed yuva size");
        C.ck(cs > 0, tag, "chroma size > 0");

        const std::vector<uint8_t>* raws[6] = {&rgb, &rgba, &i420, &yuva, &nv12, &nv12a};
        for (int li = 0; li < 6; ++li) {
            const int layout = kLayouts[li];
            const std::vector<uint8_t>& raw = *raws[li];
            const std::string lt = tag + "/" + layout_name(layout);
            std::vector<uint8_t> s24, s245;
            const int e24 = encode_checked(layout, POLICY_2_4, W, H, 0, raw, s24, lt + "/2_4");
            const int e245 = encode_checked(layout, POLICY_2_4_5, W, H, 0, raw, s245, lt + "/2_4_5");
            if (e24 == DEC_OK && e245 == DEC_OK) relation_check(layout, s24, s245, POLICY_2_4, POLICY_2_4_5, W, H, lt + "/rel245");
            if (e24 == DEC_OK) proto_parity_raw(layout, W, H, raw, lt + "/proto");
            alpha0_lean_check(layout, POLICY_2_4, W, H, raw, s24, lt + "/lean0_24");
            alpha0_lean_check(layout, POLICY_2_4_5, W, H, raw, s245, lt + "/lean0_245");
            if (layout == LAYOUT_YUVA420P && e24 == DEC_OK && e245 == DEC_OK) {
                // same YUV + A samples in planar vs semi-planar memory: streams must be identical
                std::vector<uint8_t> s_nv12a_24, s_nv12a_245;
                if (encode_into(LAYOUT_NV12A, POLICY_2_4, nv12a, W, H, s_nv12a_24) == DEC_OK &&
                    encode_into(LAYOUT_NV12A, POLICY_2_4_5, nv12a, W, H, s_nv12a_245) == DEC_OK) {
                    C.ck(s24 == s_nv12a_24, lt, "YUVA420P and NV12A {2,4} streams byte-identical for same samples");
                    C.ck(s245 == s_nv12a_245, lt, "YUVA420P and NV12A {2,4,5} streams byte-identical for same samples");
                }
            }
        }
    }
    g_corpus_end = C.checks;
    g_corpus_end_fail = C.failures;
    std::printf("[corpus] checks=%lld failures=%lld items=%lld pixels=%lld\n",
                g_corpus_end - g_corpus_checks0, g_corpus_end_fail - g_corpus_fail0, g_corpus_items, g_corpus_pixels);
    std::fflush(stdout);
}

// ---------------------------------------------------------------------------
// reference dumps for the independent Python implementation (small matrix)
// ---------------------------------------------------------------------------
static void dump_ref(const std::string& dir) {
    if (::mkdir(dir.c_str(), 0755) != 0 && errno != EEXIST) {
        std::fprintf(stderr, "cannot mkdir %s: %s\n", dir.c_str(), std::strerror(errno));
        return;
    }
    static const uint32_t dsz[][2] = {{1, 1}, {3, 2}, {7, 5}, {15, 1}, {17, 3}, {31, 2}, {32, 2}, {33, 3}, {47, 7}, {65, 5}, {96, 64}};
    FILE* mf = std::fopen((dir + "/ref_manifest.tsv").c_str(), "wb");
    if (!mf) { std::fprintf(stderr, "cannot write ref manifest\n"); return; }
    std::fprintf(mf, "name\tlayout\tpolicy\twidth\theight\traw\tstream\n");
    long long count = 0;
    for (int li = 0; li < 6; ++li) {
        for (int pi = 0; pi < 2; ++pi) {
            const int policy = pi == 0 ? POLICY_2_4 : POLICY_2_4_5;
            for (size_t s = 0; s < sizeof(dsz) / sizeof(dsz[0]); ++s) {
                const uint32_t W = dsz[s][0], H = dsz[s][1];
                std::vector<uint8_t> raw, stream;
                make_frame(kLayouts[li], W, H, 0, raw);
                if (encode_into(kLayouts[li], policy, raw, W, H, stream) != DEC_OK) continue;
                char nm[160];
                std::snprintf(nm, sizeof nm, "%s_%s_%ux%u_p0", layout_name(kLayouts[li]), policy_name(policy), W, H);
                const std::string rp = dir + "/" + nm + ".raw";
                const std::string sp = dir + "/" + nm + ".qn";
                if (!write_file(rp, raw.data(), raw.size()) || !write_file(sp, stream.data(), stream.size())) {
                    std::fprintf(stderr, "write failed for %s\n", nm);
                    continue;
                }
                std::fprintf(mf, "%s\t%d\t%d\t%u\t%u\t%s.raw\t%s.qn\n", nm, kLayouts[li], policy, W, H, nm, nm);
                count++;
            }
        }
    }
    std::fclose(mf);
    std::printf("[dump-ref] dir=%s cases=%lld\n", dir.c_str(), count);
}

int main(int argc, char** argv) {
    std::string out_path, root = ".", items_path, dump_dir;
    bool verbose = false;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&]() -> std::string { if (i + 1 >= argc) { std::fprintf(stderr, "missing value for %s\n", a.c_str()); std::exit(2); } return argv[++i]; };
        if (a == "--out") out_path = next();
        else if (a == "--root") root = next();
        else if (a == "--items") items_path = next();
        else if (a == "--dump-ref") dump_dir = next();
        else if (a == "--verbose") verbose = true;
        else { std::fprintf(stderr, "unknown arg %s\n", a.c_str()); return 2; }
    }
    (void)verbose;
    const std::string t0 = utc_now();
    test_matrix();
    test_truncation();
    test_errors();
    if (!items_path.empty()) test_corpus(items_path, root);
    if (!dump_dir.empty()) dump_ref(dump_dir);

    std::printf("\n===== alpha_codec_test summary =====\n");
    std::printf("checks=%lld failures=%lld\n", C.checks, C.failures);
    std::printf("prototype parity: cases=%lld header_eq=%lld payload_eq=%lld patched_full_eq=%lld cross_decode=%lld flags_rejected=%lld\n",
                g_parity.cases, g_parity.hdr, g_parity.payload, g_parity.patched, g_parity.cross, g_parity.fmt_reject);
    std::printf("policy relation: cases=%lld raw_to_diff5=%lld raw_to_diff6=%lld bytes_saved=%lld\n",
                g_relation_cases, g_rel_conv5, g_rel_conv6, g_rel_saved);
    std::printf("alpha0 lean parity cases=%lld truncation_prefixes=%lld mutation_cases=%lld corpus_items=%lld corpus_pixels=%lld\n",
                g_alpha0_cases, g_truncation_prefixes / 2, g_mutation_cases, g_corpus_items, g_corpus_pixels);
    if (C.failures && !C.msgs.empty()) {
        std::printf("first failures:\n");
        for (size_t i = 0; i < C.msgs.size() && i < 20; ++i) std::printf("  - %s\n", C.msgs[i].c_str());
    }
    if (!out_path.empty()) {
        FILE* f = std::fopen(out_path.c_str(), "wb");
        if (!f) { std::fprintf(stderr, "cannot write %s\n", out_path.c_str()); return 2; }
        std::fprintf(f, "{\n");
        std::fprintf(f, "  \"schema\": \"qoi-next-alpha-verification-v1\",\n");
        std::fprintf(f, "  \"generated_utc\": \"%s\",\n", t0.c_str());
        std::fprintf(f, "  \"compiler\": \"%s\",\n", json_escape(__VERSION__).c_str());
        std::fprintf(f, "  \"checks\": %lld, \"failures\": %lld,\n", C.checks, C.failures);
        std::fprintf(f, "  \"sections\": {\n");
        std::fprintf(f, "    \"matrix\": {\"checks\": %lld, \"failures\": %lld},\n", g_matrix_end - g_matrix_checks0, g_matrix_end_fail - g_matrix_fail0);
        std::fprintf(f, "    \"truncation\": {\"checks\": %lld, \"failures\": %lld, \"prefixes\": %lld, \"decode_calls\": %lld},\n", g_trunc_end - g_trunc_checks0, g_trunc_end_fail - g_trunc_fail0, g_truncation_prefixes / 2, g_truncation_prefixes);
        std::fprintf(f, "    \"errors\": {\"checks\": %lld, \"failures\": %lld, \"mutation_cases\": %lld},\n", g_err_end - g_err_checks0, g_err_end_fail - g_err_fail0, g_mutation_cases);
        std::fprintf(f, "    \"corpus\": {\"checks\": %lld, \"failures\": %lld, \"items\": %lld, \"pixels\": %lld}\n", g_corpus_end - g_corpus_checks0, g_corpus_end_fail - g_corpus_fail0, g_corpus_items, g_corpus_pixels);
        std::fprintf(f, "  },\n");
        std::fprintf(f, "  \"prototype_parity\": {\"cases\": %lld, \"header_eq\": %lld, \"payload_eq\": %lld, \"patched_full_eq\": %lld, \"cross_decode\": %lld, \"flags_rejected\": %lld},\n",
                     g_parity.cases, g_parity.hdr, g_parity.payload, g_parity.patched, g_parity.cross, g_parity.fmt_reject);
        std::fprintf(f, "  \"policy_relation\": {\"cases\": %lld, \"raw_to_diff5\": %lld, \"raw_to_diff6\": %lld, \"bytes_saved\": %lld},\n",
                     g_relation_cases, g_rel_conv5, g_rel_conv6, g_rel_saved);
        std::fprintf(f, "  \"alpha0_lean_parity_cases\": %lld,\n", g_alpha0_cases);
        std::fprintf(f, "  \"failures_sample\": [");
        for (size_t i = 0; i < C.msgs.size() && i < 30; ++i) std::fprintf(f, "%s\"%s\"", i ? ", " : "", json_escape(C.msgs[i]).c_str());
        std::fprintf(f, "]\n}\n");
        std::fclose(f);
    }
    return C.failures == 0 ? 0 : 1;
}
