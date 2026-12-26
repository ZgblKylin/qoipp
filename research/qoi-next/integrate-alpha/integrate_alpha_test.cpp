// QOI Next round-6 integrate-alpha correctness suite.
//
// Scope: the merged canonical codec (qn_int_decode.hpp + qn_int_encode.hpp)
// supporting six layouts (RGB24/RGBA32/I420/YUVA420P/NV12/NV12A) and the
// arbitrary-W/H 4:2:0 SIMD fast path with alpha.  Checks:
//   * canonical header/flags/total_tags (qncanon), old QNXT and old flags rejected;
//   * scalar vs SIMD, random-access tails, odd width/height/last row, guards;
//   * payload parity with the untouched old alpha and geometry encoders;
//   * old alpha/geometry decoders decode the same payload to the same raw;
//   * prototype C99 {2,4} payload parity (all six layouts) and cross-decode via
//     legacy/canonical header reconstruction (no header patching in place);
//   * strict-prefix truncation (exhaustive small/medium + sampled large geometry),
//     capacity, trailing, reserved/dimension/flags/tag errors, bit-flip parity;
//   * 15-item alpha corpus (all six layouts, {2,4}/{2,4,5}) with old-encoder
//     payload parity and old-decoder output parity;
//   * optional raw stream dumps for the independent pure-Python reference.
//
// Usage:
//   integrate_alpha_test --root DIR --items research/qoi-next/alpha/items_alpha.tsv
//       --out results/verification.json [--dump-ref DIR] [--quick]
#include "qn_int_encode.hpp"
#include "qn_int_decode.hpp"
#include "int_scan.hpp"
#include "qnalpha_ref_encode.hpp"
#include "qnalpha_ref_decode.hpp"
#include "qngeom_ref_encode.hpp"
#include "qngeom_ref_decode.hpp"
#include "qoi_next_proto.h"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <functional>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <sys/stat.h>
#include <vector>

using namespace qnint;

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

struct Stats {
    long long streams = 0, enc_ok = 0, scalar_ok = 0, simd_ok = 0, guards_ok = 0;
    long long alpha_cases = 0, alpha_payload_eq = 0, alpha_old_decode_ok = 0;
    long long geom_cases = 0, geom_payload_eq = 0, geom_old_decode_ok = 0;
    long long proto_cases = 0, proto_payload_eq = 0, proto_fields_eq = 0;
    long long proto_decode_ok = 0, proto_canonical_decode_ok = 0, proto_legacy_rejected = 0;
    long long trunc_prefixes = 0, trunc_decode_calls = 0;
    long long mutation_cases = 0, legacy_flag_cases = 0, disabled_tag_cases = 0;
    long long full_policy_streams = 0;
    long long corpus_items = 0, corpus_pixels = 0, corpus_cases = 0;
} S;

struct Section { std::string name; long long checks = 0, failures = 0; };
static std::vector<Section> g_sections;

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
static int canonical_model(int layout) { return canonical_layout(layout) == 0 ? 0 : 1; }
static const char* mask_name(int mask) { const int p = qncanon::mask_policy(mask); return p < 0 ? "bad" : qncanon::policy_name(p); }
static std::string where4(const std::string& base, int layout, int mask, uint32_t W, uint32_t H, int pat) {
    char b[320];
    std::snprintf(b, sizeof b, "%s/%s/%s/%ux%u/p%d", base.c_str(), layout_name(layout), mask_name(mask), W, H, pat);
    return b;
}

// Deterministic 16-sample block generator: block kinds cycle through RUN, DIFF2,
// DIFF3-only, DIFF5-only, DIFF4-only, RAW and DIFF6-only residuals plus sharp
// resets.  pat 1 = all zero (RUN); pat 2 = 2-px 0x00/0x80 stripes (RAW).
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
// encode/decode helpers
// ---------------------------------------------------------------------------
static int encode_into(int layout, int mask, const std::vector<uint8_t>& raw, uint32_t W, uint32_t H,
                       std::vector<uint8_t>& out, size_t cap = (size_t)-1) {
    const size_t bound = encode_bound(layout, W, H);
    out.assign(bound + 64u, 0xA5u);
    const size_t use = (cap == (size_t)-1) ? bound : cap;
    size_t n = 0;
    const int e = encode_frame(layout, raw.data(), W, H, out.data(), use, &n, mask);
    if (e == DEC_OK) out.resize(n);
    return e;
}
static int decode_guarded(int layout, const std::vector<uint8_t>& stream, uint32_t W, uint32_t H,
                          int unpack, std::vector<uint8_t>& arena, bool* guard_out = nullptr) {
    const size_t need = (size_t)raw_bytes_for(layout, W, H);
    arena.assign(need + 128u, 0x5Au);
    const int e = decode_frame(layout, stream.data(), stream.size(), arena.data() + 64u, need, W, H, unpack);
    bool g = true;
    for (size_t i = 0; i < 64u; ++i) {
        if (arena[i] != 0x5Au || arena[64u + need + i] != 0x5Au) { g = false; break; }
    }
    if (guard_out) *guard_out = g;
    return e;
}

// ---------------------------------------------------------------------------
// untouched old alpha (six layouts) and old geometry (alpha=0) references
// ---------------------------------------------------------------------------
static void old_alpha_parity(int layout, int mask, uint32_t W, uint32_t H, const std::vector<uint8_t>& raw,
                             const std::vector<uint8_t>& ours, const std::string& where, bool both_unpack) {
    const int pol = qncanon::mask_policy(mask);
    S.alpha_cases++;
    const int rl = (int)layout;  // old alpha Layout ids equal the six-layout convenience ids
    const size_t rb = qnalpha_ref::encode_bound(rl, W, H);
    std::vector<uint8_t> ref(rb, 0x5Au);
    size_t rn = 0;
    const int re = qnalpha_ref::encode_frame(rl, raw.data(), W, H, ref.data(), ref.size(), &rn, pol);
    C.ck(re == qnalpha_ref::DEC_OK, where, "old alpha encoder ok");
    if (re != qnalpha_ref::DEC_OK) return;
    ref.resize(rn);
    C.ck(ref.size() == ours.size(), where, "old alpha stream length == canonical stream length");
    const bool peq = ref.size() == ours.size() &&
        std::memcmp(ref.data() + 32u, ours.data() + 32u, ours.size() - 32u) == 0;
    C.ck(peq, where, "payload byte-equal to old alpha encoder (header differs: QNXT/lean flags vs canonical)");
    if (peq) S.alpha_payload_eq++;
    for (int ui = 0; ui < (both_unpack ? 2 : 1); ++ui) {
        std::vector<uint8_t> od(raw.size(), 0x5Au);
        const int de = qnalpha_ref::decode_frame(rl, ref.data(), ref.size(), od.data(), od.size(), W, H,
            ui == 0 ? qnalpha_ref::UNPACK_SCALAR : qnalpha_ref::UNPACK_SIMD, pol);
        const bool ok = de == qnalpha_ref::DEC_OK && od == raw;
        C.ck(ok, where, "old alpha decoder decodes old stream to raw");
        if (ok) S.alpha_old_decode_ok++;
    }
    std::vector<uint8_t> arena;
    const int le = decode_guarded(layout, ref, W, H, UNPACK_SIMD, arena, nullptr);
    C.ck(le == DEC_ERR_LEGACY, where, "canonical decoder rejects old QNXT alpha stream as LEGACY");
}
static void old_geom_parity(int layout, int mask, uint32_t W, uint32_t H, const std::vector<uint8_t>& raw,
                            const std::vector<uint8_t>& ours, const std::string& where, bool both_unpack) {
    if (layout_alpha(layout)) return;
    const int pol = qncanon::mask_policy(mask);
    S.geom_cases++;
    const int rl = (int)layout;  // RGB24=0, I420=1, NV12=2 in qngeom too
    const size_t rb = qngeom_ref::encode_bound(rl, W, H);
    std::vector<uint8_t> ref(rb, 0x5Au);
    size_t rn = 0;
    const int re = qngeom_ref::encode_frame(rl, raw.data(), W, H, ref.data(), ref.size(), &rn, pol);
    C.ck(re == qngeom_ref::DEC_OK, where, "old geometry encoder ok");
    if (re != qngeom_ref::DEC_OK) return;
    ref.resize(rn);
    C.ck(ref.size() == ours.size(), where, "old geometry stream length == canonical stream length");
    const bool peq = ref.size() == ours.size() &&
        std::memcmp(ref.data() + 32u, ours.data() + 32u, ours.size() - 32u) == 0;
    C.ck(peq, where, "payload byte-equal to old geometry encoder");
    if (peq) S.geom_payload_eq++;
    for (int ui = 0; ui < (both_unpack ? 2 : 1); ++ui) {
        std::vector<uint8_t> od(raw.size(), 0x5Au);
        const int de = qngeom_ref::decode_frame(rl, ref.data(), ref.size(), od.data(), od.size(), W, H,
            ui == 0 ? qngeom_ref::UNPACK_SCALAR : qngeom_ref::UNPACK_SIMD, pol);
        const bool ok = de == qngeom_ref::DEC_OK && od == raw;
        C.ck(ok, where, "old geometry decoder decodes old stream to raw");
        if (ok) S.geom_old_decode_ok++;
    }
    std::vector<uint8_t> arena;
    const int le = decode_guarded(layout, ref, W, H, UNPACK_SIMD, arena, nullptr);
    C.ck(le == DEC_ERR_LEGACY, where, "canonical decoder rejects old QNXT geometry stream as LEGACY");
}

// ---------------------------------------------------------------------------
// untouched C99 prototype adapter (independent {2,4} reference, legacy header)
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
    S.proto_cases++;
    std::vector<uint8_t> ours;
    const int oe = encode_into(layout, 0x05, raw, W, H, ours);
    C.ck(oe == DEC_OK, tag, "canonical {2,4} encode ok");
    std::vector<uint8_t> proto;
    std::string perr;
    const bool pok = proto_encode(layout, raw, W, H, proto, perr);
    C.ck(pok, tag, "prototype encode ok: " + perr);
    if (oe != DEC_OK || !pok) return;
    // Canonical header semantics must match the prototype's geometry fields.
    const bool fields = ours.size() >= 32u && proto.size() >= 32u &&
        rd32le(ours.data() + 8) == W && rd32le(ours.data() + 12) == H &&
        rd32le(ours.data() + 24) == rd32le(proto.data() + 24) &&
        ours[5] == (uint8_t)canonical_layout(layout) && ours[6] == (uint8_t)canonical_model(layout) &&
        ours[7] == (uint8_t)layout_alpha(layout) &&
        rd32le(ours.data() + 16) == qncanon::canonical_flags(0x05) &&
        std::memcmp(ours.data(), "QNXC", 4) == 0 && std::memcmp(proto.data(), "QNXT", 4) == 0;
    C.ck(fields, tag, "canonical header fields (layout/model/alpha/W/H/total_tags/flags) vs prototype geometry");
    if (fields) S.proto_fields_eq++;
    const bool same_len = ours.size() == proto.size();
    C.ck(same_len, tag, "canonical stream length == prototype stream length");
    const bool payload = same_len && std::memcmp(ours.data() + 32u, proto.data() + 32u, ours.size() - 32u) == 0;
    C.ck(payload, tag, "payload byte-equal to prototype {2,4}");
    if (payload) S.proto_payload_eq++;
    // Prototype header + our payload: prototype must decode it to raw.
    std::vector<uint8_t> mix;
    bool pdo = false;
    if (same_len) {
        mix = proto;
        std::memcpy(mix.data() + 32u, ours.data() + 32u, ours.size() - 32u);
        std::vector<uint8_t> pdec;
        int pe = 0;
        pdo = proto_decode(layout, mix, W, H, pdec, pe) && pdec == raw;
        C.ck(pdo, tag, "prototype decodes its header + canonical payload to raw");
    }
    if (pdo) S.proto_decode_ok++;
    // Canonical header + prototype payload: our decoder must decode to raw.
    bool cdo = false;
    if (same_len) {
        std::vector<uint8_t> canon = ours;
        std::memcpy(canon.data() + 32u, proto.data() + 32u, proto.size() - 32u);
        std::vector<uint8_t> arena;
        const int ce = decode_guarded(layout, canon, W, H, UNPACK_SIMD, arena, nullptr);
        cdo = ce == DEC_OK && std::memcmp(arena.data() + 64u, raw.data(), raw.size()) == 0;
        C.ck(cdo, tag, "canonical decoder decodes canonical header + prototype payload to raw");
    }
    if (cdo) S.proto_canonical_decode_ok++;
    // The untouched prototype stream (QNXT magic, flags 0x04) is legacy.
    std::vector<uint8_t> arena2;
    const int le = decode_guarded(layout, proto, W, H, UNPACK_SIMD, arena2, nullptr);
    C.ck(le == DEC_ERR_LEGACY, tag, "canonical decoder rejects untouched prototype QNXT stream as LEGACY");
    if (le == DEC_ERR_LEGACY) S.proto_legacy_rejected++;
}

// ---------------------------------------------------------------------------
// complete per-stream check
// ---------------------------------------------------------------------------
static int encode_checked(int layout, int mask, uint32_t W, uint32_t H, int pat,
                          const std::vector<uint8_t>& raw, std::vector<uint8_t>& stream,
                          const std::string& where, bool full_old_decode, bool deterministic) {
    S.streams++;
    const size_t rsz = (size_t)raw_bytes_for(layout, W, H);
    C.ck(raw.size() == rsz, where, "raw size matches raw_bytes_for");
    C.ck(raw_bytes_for(layout, W, H) == qncanon::raw_bytes_for(canonical_layout(layout), (int)layout_alpha(layout), W, H),
         where, "raw_bytes_for == qncanon");
    const size_t bound = encode_bound(layout, W, H);
    C.ck(bound == (size_t)qncanon::encode_bound(canonical_layout(layout), (int)layout_alpha(layout), W, H),
         where, "encode_bound == qncanon");
    C.ck(expected_full_tags(layout, W, H) == qncanon::expected_full_tags(canonical_layout(layout), (int)layout_alpha(layout), W, H),
         where, "expected_full_tags == qncanon");
    std::vector<uint8_t> buf(bound + 64u, 0xA5u);
    size_t n = 0;
    int e = encode_frame(layout, raw.data(), W, H, buf.data(), bound, &n, mask);
    C.ck(e == DEC_OK, where, "encode ok");
    if (e != DEC_OK) return e;
    S.enc_ok++;
    C.ck(n >= 32u && n <= bound, where, "32 <= n <= encode_bound");
    bool sentinel = true;
    for (size_t i = 0; i < 64u; ++i) if (buf[n + i] != 0xA5u) { sentinel = false; break; }
    C.ck(sentinel, where, "no writes past out_size");
    size_t n2 = 0;
    const int e2 = encode_frame(layout, raw.data(), W, H, buf.data(), bound - 1u, &n2, mask);
    C.ck(e2 == DEC_ERR_CAPACITY, where, "encode cap=bound-1 -> CAPACITY");
    stream.assign(buf.begin(), buf.begin() + (ptrdiff_t)n);
    buf.clear(); buf.shrink_to_fit();
    // Canonical header checks.
    C.ck(std::memcmp(stream.data(), "QNXC", 4) == 0, where, "magic QNXC");
    C.ck(stream[4] == 1u, where, "version 1");
    C.ck(stream[5] == (uint8_t)canonical_layout(layout), where, "header layout == canonical layout (0/1/2)");
    C.ck(stream[6] == (uint8_t)canonical_model(layout), where, "header model matches layout (0/1)");
    C.ck(stream[7] == (uint8_t)layout_alpha(layout), where, "header alpha byte");
    C.ck(rd32le(stream.data() + 8) == W && rd32le(stream.data() + 12) == H, where, "header dims");
    C.ck(rd32le(stream.data() + 16) == qncanon::canonical_flags(mask), where, "header flags == 0x80000000|mask");
    C.ck(rd32le(stream.data() + 24) == (uint32_t)expected_full_tags(layout, W, H), where, "header total_tags");
    C.ck(stream[20] == 0 && stream[21] == 0 && stream[22] == 0 && stream[23] == 0 &&
         stream[28] == 0 && stream[29] == 0 && stream[30] == 0 && stream[31] == 0, where, "header reserved zero");
    qncanon::Header hh;
    const int hp = qncanon::parse_header(stream.data(), stream.size(), &hh);
    C.ck(hp == qncanon::DEC_OK, where, "qncanon::parse_header ok");
    if (hp == qncanon::DEC_OK) {
        C.ck(hh.tier_mask == (uint32_t)mask && hh.layout == (uint8_t)canonical_layout(layout) &&
             hh.alpha == (uint8_t)layout_alpha(layout) && hh.width == W && hh.height == H, where, "qncanon header fields");
    }
    // Independent tag/tail scan.
    std::vector<qnintscan::BlockView> blocks;
    qnintscan::ScanStats st;
    std::string serr;
    const bool sok = qnintscan::scan_stream(stream, layout, W, H, qncanon::mask_policy(mask), blocks, st, serr);
    C.ck(sok, where, "independent scan ok: " + serr);
    if (sok) {
        C.ck(st.tags == expected_full_tags(layout, W, H), where, "scan tags == expected_full_tags");
        C.ck(st.bytes == stream.size(), where, "scan consumes whole stream");
    }
    // scalar + SIMD decode with guard bytes around dst.
    std::vector<uint8_t> arena;
    bool g = false;
    int de = decode_guarded(layout, stream, W, H, UNPACK_SCALAR, arena, &g);
    C.ck(de == DEC_OK, where, "decode scalar ok");
    C.ck(g, where, "decode scalar guard bytes intact");
    C.ck(de == DEC_OK && std::memcmp(arena.data() + 64u, raw.data(), rsz) == 0, where, "decode scalar == raw");
    if (de == DEC_OK) S.scalar_ok++;
    de = decode_guarded(layout, stream, W, H, UNPACK_SIMD, arena, &g);
    C.ck(de == DEC_OK, where, "decode simd ok");
    C.ck(g, where, "decode simd guard bytes intact");
    C.ck(de == DEC_OK && std::memcmp(arena.data() + 64u, raw.data(), rsz) == 0, where, "decode simd == raw");
    if (de == DEC_OK) S.simd_ok++;
    if (g) S.guards_ok++;
    // Explicit canonical layout+alpha entry point.
    {
        std::vector<uint8_t> ex(raw.size(), 0x5Au);
        const int exe = decode_frame_ex(canonical_layout(layout), (int)layout_alpha(layout), stream.data(), stream.size(),
                                        ex.data(), ex.size(), W, H, UNPACK_SIMD);
        C.ck(exe == DEC_OK && ex == raw, where, "decode_frame_ex(layout,alpha) == raw");
    }
    if (deterministic) {
        std::vector<uint8_t> re;
        const int ree = encode_into(layout, mask, raw, W, H, re);
        C.ck(ree == DEC_OK && re == stream, where, "re-encode deterministic");
    }
    old_alpha_parity(layout, mask, W, H, raw, stream, where, full_old_decode);
    if (!layout_alpha(layout)) old_geom_parity(layout, mask, W, H, raw, stream, where, full_old_decode);
    return DEC_OK;
}

// ---------------------------------------------------------------------------
// correctness matrices
// ---------------------------------------------------------------------------
static const uint32_t kSmallSizes[][2] = {
    {1, 1}, {1, 2}, {2, 1}, {2, 2}, {3, 2}, {3, 3}, {7, 5}, {15, 1}, {16, 1}, {17, 1},
    {17, 3}, {31, 2}, {31, 3}, {32, 2}, {33, 2}, {33, 3}, {37, 19}, {47, 3}, {48, 3},
    {63, 5}, {64, 64}, {65, 65}, {95, 7}, {280, 175}
};
static const uint32_t kMediumSizes[][2] = {
    {33, 4}, {35, 6}, {63, 3}, {67, 5}, {97, 9}, {127, 11}, {131, 7}, {133, 9},
    {255, 9}, {257, 11}, {287, 17}, {321, 21},
};
static const uint32_t kLargeSizes[][2] = {
    {891, 800}, {1200, 800}, {2736, 1539}, {3839, 2400}, {3840, 2401}, {3841, 2400},
    {3840, 2400}, {6400, 4000},
};
static const int kLayouts[6] = {LAYOUT_RGB24, LAYOUT_RGBA32, LAYOUT_I420, LAYOUT_YUVA420P, LAYOUT_NV12, LAYOUT_NV12A};
static const int kMasks[2] = {0x05, 0x0D};

static void run_matrix_set(const char* label, const uint32_t (*sizes)[2], size_t nsize, int npat,
                           bool full_old_decode, bool deterministic, bool large_mode) {
    for (size_t s = 0; s < nsize; ++s) {
        const uint32_t W = sizes[s][0], H = sizes[s][1];
        for (int li = 0; li < 6; ++li) {
            const int layout = kLayouts[li];
            for (int pat = 0; pat < npat; ++pat) {
                std::vector<uint8_t> raw;
                make_frame(layout, W, H, pat, raw);
                for (int mi = 0; mi < 2; ++mi) {
                    const int mask = kMasks[mi];
                    std::vector<uint8_t> stream;
                    const std::string where = where4(label, layout, mask, W, H, pat);
                    encode_checked(layout, mask, W, H, pat, raw, stream, where, full_old_decode,
                                   deterministic && pat == 0);
                }
                std::printf("[%s] %s %ux%u p%d done (checks=%lld fail=%lld)\n", label, layout_name(layout), W, H, pat,
                            C.checks, C.failures);
                std::fflush(stdout);
            }
        }
    }
    (void)large_mode;
}
static void test_matrix_small() {
    run_matrix_set("small", kSmallSizes, sizeof(kSmallSizes) / sizeof(kSmallSizes[0]), 3, true, true, false);
}
static void test_matrix_medium() {
    run_matrix_set("medium", kMediumSizes, sizeof(kMediumSizes) / sizeof(kMediumSizes[0]), 3, true, false, false);
}
static void test_matrix_large() {
    run_matrix_set("large", kLargeSizes, sizeof(kLargeSizes) / sizeof(kLargeSizes[0]), 2, false, false, true);
}

// ---------------------------------------------------------------------------
// truncation
// ---------------------------------------------------------------------------
static bool guard_tail_ok(const std::vector<uint8_t>& arena, size_t need) {
    for (size_t i = 0; i < 64u; ++i) {
        if (arena[i] != 0x5Au || arena[64u + need + i] != 0x5Au) return false;
    }
    return true;
}
static void truncate_exhaustive(int layout, int mask, uint32_t W, uint32_t H,
                                const std::vector<uint8_t>& stream, const std::string& where) {
    const size_t need = (size_t)raw_bytes_for(layout, W, H);
    std::vector<uint8_t> arena(need + 128u, 0x5Au);
    for (size_t cut = 0; cut < stream.size(); ++cut) {
        int st[2] = {-1, -1};
        bool gok = true;
        for (int ui = 0; ui < 2; ++ui) {
            std::memset(arena.data(), 0x5A, 64u);
            std::memset(arena.data() + 64u + need, 0x5A, 64u);
            st[ui] = decode_frame(layout, stream.data(), cut, arena.data() + 64u, need, W, H,
                                  ui == 0 ? UNPACK_SCALAR : UNPACK_SIMD);
            if (!guard_tail_ok(arena, need)) gok = false;
        }
        S.trunc_prefixes++; S.trunc_decode_calls += 2;
        const std::string w = where + "/cut=" + std::to_string(cut);
        C.ck(st[0] != DEC_OK && st[1] != DEC_OK, w, "strict prefix rejected by scalar and SIMD");
        C.ck(st[0] == st[1], w, "scalar/SIMD truncation status parity");
        if (cut < 32u) C.ck(st[0] == DEC_ERR_TRUNCATED, w, "cut < 32 -> TRUNCATED");
        C.ck(gok, w, "no guard writes on truncated decode");
    }
}
static void test_truncation_small() {
    static const uint32_t tsz[][2] = {{1, 1}, {3, 2}, {17, 3}, {32, 2}, {33, 3}, {47, 7}, {65, 5}};
    for (size_t si = 0; si < sizeof(tsz) / sizeof(tsz[0]); ++si) {
        const uint32_t W = tsz[si][0], H = tsz[si][1];
        for (int li = 0; li < 6; ++li) {
            const int layout = kLayouts[li];
            std::vector<uint8_t> raw, stream;
            make_frame(layout, W, H, 0, raw);
            for (int mi = 0; mi < 2; ++mi) {
                const int mask = kMasks[mi];
                if (encode_into(layout, mask, raw, W, H, stream) != DEC_OK) { C.ck(false, "trunc_small", "encode failed"); continue; }
                truncate_exhaustive(layout, mask, W, H, stream, where4("trunc_small", layout, mask, W, H, 0));
            }
        }
        std::printf("[trunc_small] %ux%u done prefixes=%lld checks=%lld fail=%lld\n", W, H, S.trunc_prefixes, C.checks, C.failures);
        std::fflush(stdout);
    }
}
static void test_truncation_medium() {
    // Odd widths/heights that force tail groups and a single final row.
    static const uint32_t tsz[][2] = {{63, 5}, {67, 5}, {97, 3}, {131, 7}};
    for (size_t si = 0; si < sizeof(tsz) / sizeof(tsz[0]); ++si) {
        const uint32_t W = tsz[si][0], H = tsz[si][1];
        for (int li = 0; li < 6; ++li) {
            const int layout = kLayouts[li];
            std::vector<uint8_t> raw, stream;
            make_frame(layout, W, H, 0, raw);
            for (int mi = 0; mi < 2; ++mi) {
                const int mask = kMasks[mi];
                if (encode_into(layout, mask, raw, W, H, stream) != DEC_OK) { C.ck(false, "trunc_med", "encode failed"); continue; }
                truncate_exhaustive(layout, mask, W, H, stream, where4("trunc_med", layout, mask, W, H, 0));
            }
        }
        std::printf("[trunc_med] %ux%u done prefixes=%lld checks=%lld fail=%lld\n", W, H, S.trunc_prefixes, C.checks, C.failures);
        std::fflush(stdout);
    }
}
static void test_truncation_large() {
    static const uint32_t tsz[][2] = {{3839, 2400}, {3840, 2401}, {3841, 2400}, {2736, 1539}, {6400, 4000}, {1200, 800}};
    static const int tlayouts[4] = {LAYOUT_I420, LAYOUT_NV12, LAYOUT_YUVA420P, LAYOUT_NV12A};
    for (size_t si = 0; si < sizeof(tsz) / sizeof(tsz[0]); ++si) {
        const uint32_t W = tsz[si][0], H = tsz[si][1];
        for (int li = 0; li < 4; ++li) {
            const int layout = tlayouts[li];
            std::vector<uint8_t> raw;
            make_frame(layout, W, H, 0, raw);
            for (int mi = 0; mi < 2; ++mi) {
                const int mask = kMasks[mi];
                std::vector<uint8_t> stream;
                if (encode_into(layout, mask, raw, W, H, stream) != DEC_OK) { C.ck(false, "trunc_large", "encode failed"); continue; }
                std::vector<qnintscan::BlockView> blocks;
                qnintscan::ScanStats st;
                std::string serr;
                if (!qnintscan::scan_stream(stream, layout, W, H, qncanon::mask_policy(mask), blocks, st, serr)) {
                    C.ck(false, "trunc_large", "scan failed: " + serr); continue;
                }
                const size_t n = blocks.size();
                std::set<size_t> cuts, tail_cuts;
                for (size_t c = 0; c < 32u && c < stream.size(); ++c) cuts.insert(c);
                cuts.insert(32u); if (stream.size() > 33u) cuts.insert(33u);
                if (stream.size() > 34u) cuts.insert(stream.size() - 1u);
                auto add_block = [&](size_t idx) {
                    const qnintscan::BlockView& b = blocks[idx];
                    cuts.insert(b.tag_off);
                    if (b.data_len > 0u) {
                        cuts.insert(b.data_off);
                        cuts.insert(b.data_off + b.data_len / 2u);
                        cuts.insert(b.data_off + b.data_len - 1u);
                    }
                };
                const size_t first = std::min<size_t>(n, 8u);
                for (size_t k = 0; k < first; ++k) add_block(k);
                const size_t last = std::min<size_t>(n, 12u);
                for (size_t k = 0; k < last; ++k) add_block(n - 1u - k);
                std::vector<size_t> tails;
                for (size_t k = 0; k < n; ++k) if (blocks[k].kind == 0) tails.push_back(k);
                if (!tails.empty()) {
                    for (size_t j = 0; j < std::min<size_t>(tails.size(), 4u); ++j) {
                        for (size_t k : {tails[j], tails[tails.size() - 1u - j]}) {
                            const qnintscan::BlockView& b = blocks[k];
                            cuts.insert(b.tag_off);
                            if (b.data_len > 1u) cuts.insert(b.tag_off + 1u);
                            cuts.insert(b.tag_off + b.data_len - 1u);
                            tail_cuts.insert(b.tag_off);
                            tail_cuts.insert(b.tag_off + b.data_len - 1u);
                        }
                    }
                }
                const size_t step = std::max<size_t>(1u, n / 48u);
                for (size_t k = 0; k < n; k += step) { cuts.insert(blocks[k].tag_off); cuts.insert(blocks[k].data_off); }
                std::vector<size_t> cutv(cuts.begin(), cuts.end());
                cutv.erase(std::remove_if(cutv.begin(), cutv.end(), [&](size_t c) { return c >= stream.size(); }), cutv.end());
                const size_t need = (size_t)raw_bytes_for(layout, W, H);
                std::vector<uint8_t> arena(need + 128u, 0x5Au);
                for (size_t ci = 0; ci < cutv.size(); ++ci) {
                    const size_t cut = cutv[ci];
                    const std::string w = where4("trunc_large", layout, mask, W, H, 0) + "/cut=" + std::to_string(cut);
                    std::memset(arena.data(), 0x5A, 64u);
                    std::memset(arena.data() + 64u + need, 0x5A, 64u);
                    const int se = decode_frame(layout, stream.data(), cut, arena.data() + 64u, need, W, H, UNPACK_SIMD);
                    const bool g1 = guard_tail_ok(arena, need);
                    C.ck(se != DEC_OK, w, "SIMD: sampled truncated prefix rejected");
                    C.ck(g1, w, "SIMD: no guard writes on truncated decode");
                    S.trunc_decode_calls++;
                    const bool do_scalar = ci < 12u || ci + 12u >= cutv.size() || tail_cuts.count(cut) != 0;
                    if (do_scalar) {
                        std::memset(arena.data(), 0x5A, 64u);
                        std::memset(arena.data() + 64u + need, 0x5A, 64u);
                        const int ss = decode_frame(layout, stream.data(), cut, arena.data() + 64u, need, W, H, UNPACK_SCALAR);
                        const bool g2 = guard_tail_ok(arena, need);
                        C.ck(ss != DEC_OK, w, "scalar: sampled truncated prefix rejected");
                        C.ck(ss == se, w, "scalar/SIMD sampled truncation status parity");
                        C.ck(g2, w, "scalar: no guard writes on truncated decode");
                        S.trunc_decode_calls++;
                    }
                    S.trunc_prefixes++;
                }
                std::printf("[trunc_large] %s %ux%u mask=%s cuts=%zu checks=%lld fail=%lld\n", layout_name(layout), W, H, mask_name(mask), cutv.size(), C.checks, C.failures);
                std::fflush(stdout);
            }
        }
    }
}

// ---------------------------------------------------------------------------
// errors, header legality, disabled tags, mutation parity
// ---------------------------------------------------------------------------
static int expect_status(int got, int want, const std::string& where, const std::string& what) {
    C.ck(got == want, where, what + " (got " + status_name(got) + " [" + std::to_string(got) + "], want " +
           qncanon::status_name(want) + " [" + std::to_string(want) + "])");
    return got;
}
static std::vector<uint8_t> with_flags(const std::vector<uint8_t>& s, uint32_t flags) {
    std::vector<uint8_t> m = s;
    qncanon::wr32le(m.data() + 16, flags);
    return m;
}
static std::vector<uint8_t> with_u32(const std::vector<uint8_t>& s, size_t off, uint32_t v) {
    std::vector<uint8_t> m = s;
    qncanon::wr32le(m.data() + off, v);
    return m;
}
static int decode_status_simd(int layout, const std::vector<uint8_t>& s, uint32_t W, uint32_t H,
                              std::vector<uint8_t>& dst) {
    if (dst.size() < (size_t)raw_bytes_for(layout, W, H)) dst.assign((size_t)raw_bytes_for(layout, W, H), 0x5Au);
    return decode_frame(layout, s.data(), s.size(), dst.data(), dst.size(), W, H, UNPACK_SIMD);
}
static void test_errors() {
    // ---- part A: per-layout x mask argument/capacity/header/tag mutations ----
    static const uint32_t legacy_flags[] = {
        0x0004u, 0x0005u, 0x0006u, 0x0404u, 0x0405u, 0x0406u, 0x0805u, 0x0C05u,
        0x5C04u, 0x7C04u, 0xDC04u, 0xFC04u, 0x1FC04u,
    };
    static const uint32_t bad_flags[] = {
        0x00000005u, 0x80000000u, 0x80000006u, 0x8000000Cu, 0x80000025u, 0x80000105u,
        0x80001005u, 0x80010005u, 0x80100005u, 0xC0000005u, 0xFFFFFFFFu, 0x8000001Eu,
    };
    static const uint8_t bad_tags[] = {0x04u, 0x05u, 0x09u, 0x3Fu, 0x40u, 0x7Fu, 0x80u, 0xFFu};
    for (int li = 0; li < 6; ++li) {
        const int layout = kLayouts[li];
        const uint32_t W = 33, H = 3;
        std::vector<uint8_t> raw;
        make_frame(layout, W, H, 0, raw);
        const size_t need = raw.size();
        for (int mi = 0; mi < 2; ++mi) {
            const int mask = kMasks[mi];
            std::vector<uint8_t> stream;
            if (encode_into(layout, mask, raw, W, H, stream) != DEC_OK) { C.ck(false, "errors", "encode failed"); continue; }
            const std::string tag = std::string("errors/") + layout_name(layout) + "/" + mask_name(mask);
            std::vector<uint8_t> dst(need, 0x5Au);
            // Arguments and capacity.
            expect_status(decode_frame(layout, nullptr, stream.size(), dst.data(), need, W, H, UNPACK_SIMD),
                          DEC_ERR_ARGUMENT, tag, "null src -> ARGUMENT");
            expect_status(decode_frame(layout, stream.data(), stream.size(), nullptr, need, W, H, UNPACK_SIMD),
                          DEC_ERR_ARGUMENT, tag, "null dst -> ARGUMENT");
            expect_status(decode_frame(layout, stream.data(), stream.size(), dst.data(), need - 1u, W, H, UNPACK_SIMD),
                          DEC_ERR_CAPACITY, tag, "dst_size=need-1 -> CAPACITY");
            expect_status(decode_frame(99, stream.data(), stream.size(), dst.data(), need, W, H, UNPACK_SIMD),
                          DEC_ERR_ARGUMENT, tag, "layout 99 -> ARGUMENT");
            expect_status(decode_frame(-1, stream.data(), stream.size(), dst.data(), need, W, H, UNPACK_SIMD),
                          DEC_ERR_ARGUMENT, tag, "layout -1 -> ARGUMENT");
            expect_status(decode_frame_ex(3, 0, stream.data(), stream.size(), dst.data(), need, W, H, UNPACK_SIMD),
                          DEC_ERR_ARGUMENT, tag, "decode_frame_ex layout 3 -> ARGUMENT");
            expect_status(decode_frame_ex(canonical_layout(layout), 2, stream.data(), stream.size(), dst.data(), need, W, H, UNPACK_SIMD),
                          DEC_ERR_ARGUMENT, tag, "decode_frame_ex alpha 2 -> ARGUMENT");
            for (int lj = 0; lj < 6; ++lj) {
                if (lj == li) continue;
                expect_status(decode_frame(kLayouts[lj], stream.data(), stream.size(), dst.data(), need, W, H, UNPACK_SIMD),
                              DEC_ERR_FORMAT, tag, std::string("expected layout %s -> FORMAT") + layout_name(kLayouts[lj]));
            }
            // Header: magic / version.
            { std::vector<uint8_t> m = stream; m[0] = 'Q'; m[1] = 'N'; m[2] = 'X'; m[3] = 'T';
              expect_status(decode_status_simd(layout, m, W, H, dst), DEC_ERR_LEGACY, tag, "QNXT magic -> LEGACY"); }
            { std::vector<uint8_t> m = stream; m[1] = 'Y';
              expect_status(decode_status_simd(layout, m, W, H, dst), DEC_ERR_MAGIC, tag, "bad magic -> MAGIC"); }
            { std::vector<uint8_t> m = stream; m[4] = 2;
              expect_status(decode_status_simd(layout, m, W, H, dst), DEC_ERR_VERSION, tag, "version 2 -> VERSION"); }
            { std::vector<uint8_t> m = stream; m[4] = 0;
              expect_status(decode_status_simd(layout, m, W, H, dst), DEC_ERR_VERSION, tag, "version 0 -> VERSION"); }
            // Legacy experimental flag values inside a canonical header.
            for (size_t fi = 0; fi < sizeof(legacy_flags) / sizeof(legacy_flags[0]); ++fi) {
                std::vector<uint8_t> m = with_flags(stream, legacy_flags[fi]);
                expect_status(decode_status_simd(layout, m, W, H, dst), DEC_ERR_FORMAT, tag,
                              "legacy flags 0x" + std::to_string(legacy_flags[fi]) + " -> FORMAT");
                S.legacy_flag_cases++;
            }
            for (size_t fi = 0; fi < sizeof(bad_flags) / sizeof(bad_flags[0]); ++fi) {
                std::vector<uint8_t> m = with_flags(stream, bad_flags[fi]);
                expect_status(decode_status_simd(layout, m, W, H, dst), DEC_ERR_FORMAT, tag,
                              "illegal canonical flags -> FORMAT");
            }
            // Layout/model/alpha bytes.
            { std::vector<uint8_t> m = stream; m[5] = 3;
              expect_status(decode_status_simd(layout, m, W, H, dst), DEC_ERR_FORMAT, tag, "layout byte 3 -> FORMAT"); }
            { std::vector<uint8_t> m = stream; m[6] ^= 1u;
              expect_status(decode_status_simd(layout, m, W, H, dst), DEC_ERR_FORMAT, tag, "model byte mismatch -> FORMAT"); }
            { std::vector<uint8_t> m = stream; m[7] = 2;
              expect_status(decode_status_simd(layout, m, W, H, dst), DEC_ERR_FORMAT, tag, "alpha byte 2 -> FORMAT"); }
            { std::vector<uint8_t> m = stream; m[7] ^= 1u;
              expect_status(decode_status_simd(layout, m, W, H, dst), DEC_ERR_FORMAT, tag, "alpha byte mismatch -> FORMAT"); }
            // Reserved bytes.
            for (size_t off : {20u, 21u, 22u, 23u, 28u, 29u, 30u, 31u}) {
                std::vector<uint8_t> m = stream; m[off] = 0x01u;
                expect_status(decode_status_simd(layout, m, W, H, dst), DEC_ERR_CORRUPT, tag, "reserved raw byte -> CORRUPT");
            }
            // Dimensions.
            expect_status(decode_status_simd(layout, with_u32(stream, 8, 0u), W, H, dst), DEC_ERR_DIMENSION, tag, "header W=0 -> DIMENSION");
            expect_status(decode_status_simd(layout, with_u32(stream, 12, 0u), W, H, dst), DEC_ERR_DIMENSION, tag, "header H=0 -> DIMENSION");
            expect_status(decode_status_simd(layout, with_u32(stream, 8, 0x80000000u), W, H, dst), DEC_ERR_DIMENSION, tag, "header W=2^31 -> DIMENSION");
            expect_status(decode_status_simd(layout, with_u32(stream, 8, W + 1u), W, H, dst), DEC_ERR_DIMENSION, tag, "header W+1 vs expected W -> DIMENSION");
            expect_status(decode_status_simd(layout, with_u32(stream, 12, H + 1u), W, H, dst), DEC_ERR_DIMENSION, tag, "header H+1 vs expected H -> DIMENSION");
            // total_tags and trailing bytes.
            const uint32_t tt = rd32le(stream.data() + 24);
            C.ck(tt == (uint32_t)expected_full_tags(layout, W, H), tag, "total_tags nonzero as expected");
            expect_status(decode_status_simd(layout, with_u32(stream, 24, tt + 1u), W, H, dst), DEC_ERR_CORRUPT, tag, "total_tags+1 -> CORRUPT");
            expect_status(decode_status_simd(layout, with_u32(stream, 24, tt - 1u), W, H, dst), DEC_ERR_CORRUPT, tag, "total_tags-1 -> CORRUPT");
            expect_status(decode_status_simd(layout, with_u32(stream, 24, 0u), W, H, dst), DEC_ERR_CORRUPT, tag, "total_tags=0 -> CORRUPT");
            { std::vector<uint8_t> m = stream; m.push_back(0x00u);
              expect_status(decode_status_simd(layout, m, W, H, dst), DEC_ERR_TRAILING, tag, "trailing byte -> TRAILING"); }
            // Truncated headers / header-only prefix.
            expect_status(decode_frame(layout, stream.data(), 0, dst.data(), need, W, H, UNPACK_SIMD), DEC_ERR_TRUNCATED, tag, "0-byte stream -> TRUNCATED");
            expect_status(decode_frame(layout, stream.data(), 31, dst.data(), need, W, H, UNPACK_SIMD), DEC_ERR_TRUNCATED, tag, "31-byte stream -> TRUNCATED");
            expect_status(decode_frame(layout, stream.data(), 32, dst.data(), need, W, H, UNPACK_SIMD), DEC_ERR_TRUNCATED, tag, "32-byte header-only -> TRUNCATED");
            // Unknown / dictionary / disabled tag bytes at the first full block.
            std::vector<qnintscan::BlockView> blocks;
            qnintscan::ScanStats st;
            std::string serr;
            if (qnintscan::scan_stream(stream, layout, W, H, qncanon::mask_policy(mask), blocks, st, serr)) {
                size_t full_tag_off = 0; bool found = false;
                for (size_t k = 0; k < blocks.size(); ++k) if (blocks[k].kind != 0) { full_tag_off = blocks[k].tag_off; found = true; break; }
                C.ck(found, tag, "found a full block tag to mutate");
                if (found) {
                    for (uint8_t bt : bad_tags) {
                        std::vector<uint8_t> m = stream; m[full_tag_off] = bt;
                        expect_status(decode_frame(layout, m.data(), m.size(), dst.data(), need, W, H, UNPACK_SIMD),
                                      DEC_ERR_CORRUPT, tag, "illegal/INDEX tag -> CORRUPT");
                    }
                }
                if (mask == 0x0D && st.diff5 > 0u) {
                    // A {2,4,5} stream relabelled {2,4}: DIFF5 is disabled -> CORRUPT.
                    expect_status(decode_status_simd(layout, with_flags(stream, 0x80000005u), W, H, dst),
                                  DEC_ERR_CORRUPT, tag, "{2,4,5} stream relabelled {2,4} -> CORRUPT (DIFF5 disabled)");
                    S.disabled_tag_cases++;
                }
                if (mask == 0x05) {
                    // A {2,4} stream relabelled {2,4,5}: superset of legal tags; must decode identically.
                    std::vector<uint8_t> m = with_flags(stream, 0x8000000Du);
                    std::vector<uint8_t> sup(need, 0x5Au);
                    const int se = decode_frame(layout, m.data(), m.size(), sup.data(), sup.size(), W, H, UNPACK_SIMD);
                    C.ck(se == DEC_OK && sup == raw, tag, "{2,4} stream relabelled {2,4,5} is a legal superset -> OK raw");
                }
            }
        }
    }
    // ---- part B: DIFF3/5/6 streams cannot masquerade as reduced tiers ----
    for (int li = 0; li < 6; ++li) {
        const int layout = kLayouts[li];
        const uint32_t W = 65, H = 7;
        std::vector<uint8_t> raw;
        make_frame(layout, W, H, 0, raw);
        const size_t need = raw.size();
        std::vector<uint8_t> dst(need, 0x5Au);
        struct MaskInfo { int mask; long long d3, d5, d6; std::vector<uint8_t> stream; };
        MaskInfo infos[4];
        const int masks4[4] = {0x07, 0x0D, 0x0F, 0x1F};
        for (int k = 0; k < 4; ++k) {
            infos[k].mask = masks4[k];
            if (encode_into(layout, masks4[k], raw, W, H, infos[k].stream) != DEC_OK) { C.ck(false, "errors/full", "encode failed"); continue; }
            std::vector<qnintscan::BlockView> blocks; qnintscan::ScanStats st; std::string serr;
            const bool sok = qnintscan::scan_stream(infos[k].stream, layout, W, H, qncanon::mask_policy(masks4[k]), blocks, st, serr);
            C.ck(sok, std::string("errors/full/") + layout_name(layout), "scan extended-mask stream");
            infos[k].d3 = st.diff3; infos[k].d5 = st.diff5; infos[k].d6 = st.diff6;
            std::vector<uint8_t> arena;
            const int de = decode_guarded(layout, infos[k].stream, W, H, UNPACK_SIMD, arena, nullptr);
            C.ck(de == DEC_OK && std::memcmp(arena.data() + 64u, raw.data(), need) == 0, std::string("errors/full/") + layout_name(layout),
                 "extended/full-mask stream decodes with its own canonical flags");
            S.full_policy_streams++;
        }
        const MaskInfo& full = infos[3];
        C.ck(full.d3 > 0 && full.d5 > 0 && full.d6 > 0, std::string("errors/full/") + layout_name(layout),
             "full-mask pattern contains DIFF3, DIFF5 and DIFF6 blocks");
        for (int k = 0; k < 3; ++k) {
            const MaskInfo& src = infos[k];
            for (int r = 0; r < 4; ++r) {
                const int rm = masks4[r];
                if (rm == src.mask) continue;
                const bool disables = ((rm & 0x02) == 0 && src.d3 > 0) || ((rm & 0x08) == 0 && src.d5 > 0) || ((rm & 0x10) == 0 && src.d6 > 0);
                if (!disables) continue;
                std::vector<uint8_t> m = with_flags(src.stream, 0x80000000u | (uint32_t)rm);
                expect_status(decode_status_simd(layout, m, W, H, dst), DEC_ERR_CORRUPT,
                              std::string("errors/full/") + layout_name(layout), "reduced flags with disabled tag present -> CORRUPT");
                S.disabled_tag_cases++;
            }
        }
    }
    // ---- part C: single-bit mutation parity scalar vs SIMD ----
    for (int li = 0; li < 6; ++li) {
        const int layout = kLayouts[li];
        const uint32_t W = 17, H = 5;
        std::vector<uint8_t> raw;
        make_frame(layout, W, H, 0, raw);
        const int mut_masks[2] = {0x05, 0x0D};
        for (int mm = 0; mm < 2; ++mm) {
            const int mask = mut_masks[mm];
            std::vector<uint8_t> stream;
            if (encode_into(layout, mask, raw, W, H, stream) != DEC_OK) { C.ck(false, "mut", "encode failed"); continue; }
            const size_t need = raw.size();
            std::vector<uint8_t> out0(need, 0x5Au), out1(need, 0x5Au);
            for (size_t i = 0; i < stream.size(); ++i) {
                std::vector<uint8_t> m = stream;
                m[i] ^= (uint8_t)(1u << (i & 7u));
                std::fill(out0.begin(), out0.end(), 0x5Au);
                std::fill(out1.begin(), out1.end(), 0x5Au);
                const int e0 = decode_frame(layout, m.data(), m.size(), out0.data(), out0.size(), W, H, UNPACK_SCALAR);
                const int e1 = decode_frame(layout, m.data(), m.size(), out1.data(), out1.size(), W, H, UNPACK_SIMD);
                const std::string w = std::string("mut/") + layout_name(layout) + "/" + mask_name(mask) + "/byte=" + std::to_string(i);
                C.ck(e0 == e1, w, "bit-flip scalar/SIMD status parity");
                C.ck(e0 == e1 && (e0 != DEC_OK || out0 == out1), w, "bit-flip valid stream output parity");
                S.mutation_cases++;
            }
        }
    }
}

// ---------------------------------------------------------------------------
// 15-item alpha corpus (all six layouts, {2,4}/{2,4,5})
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
    for (const char* n : {"name", "group", "category", "width", "height", "rgba32", "rgb24", "i420", "nv12"})
        if (!idx.count(n)) return items;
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
        S.corpus_items++;
        S.corpus_pixels += (long long)W * H;
        const size_t ys = (size_t)W * H;
        std::vector<uint8_t> yuva(i420.size() + ys), nv12a(nv12.size() + ys);
        std::memcpy(yuva.data(), i420.data(), i420.size());
        std::memcpy(nv12a.data(), nv12.data(), nv12.size());
        for (size_t i = 0; i < ys; ++i) { yuva[i420.size() + i] = rgba[4u * i + 3u]; nv12a[nv12.size() + i] = rgba[4u * i + 3u]; }
        C.ck(yuva.size() == (size_t)raw_bytes_for(LAYOUT_YUVA420P, W, H), tag, "constructed yuva size");
        const std::vector<uint8_t>* raws[6] = {&rgb, &rgba, &i420, &yuva, &nv12, &nv12a};
        for (int li = 0; li < 6; ++li) {
            const int layout = kLayouts[li];
            const std::vector<uint8_t>& raw = *raws[li];
            const std::string lt = tag + "/" + layout_name(layout);
            std::vector<uint8_t> s24, s245;
            const int e24 = encode_checked(layout, 0x05, W, H, 0, raw, s24, lt + "/2_4", false, false);
            const int e245 = encode_checked(layout, 0x0D, W, H, 0, raw, s245, lt + "/2_4_5", false, false);
            if (e24 == DEC_OK) proto_parity_raw(layout, W, H, raw, lt + "/proto");
            if (e24 == DEC_OK && e245 == DEC_OK) S.corpus_cases += 2;
            if (layout == LAYOUT_YUVA420P && e24 == DEC_OK && e245 == DEC_OK) {
                std::vector<uint8_t> s_nv12a_24, s_nv12a_245;
                if (encode_into(LAYOUT_NV12A, 0x05, nv12a, W, H, s_nv12a_24) == DEC_OK &&
                    encode_into(LAYOUT_NV12A, 0x0D, nv12a, W, H, s_nv12a_245) == DEC_OK) {
                    // Canonical v1 names the base layout explicitly: YUVA420P is layout=1, NV12A is layout=2.  Same YUV+A samples therefore
                    // produce the same payload and the same header except byte5 (layout); the decoder target layout decides memory write-back.
                    const bool hdr_only_layout_same = s24.size() >= 32u && s24.size() == s_nv12a_24.size() &&
                        s24[5] == 1u && s_nv12a_24[5] == 2u &&
                        std::memcmp(s24.data(), s_nv12a_24.data(), 5u) == 0 && std::memcmp(s24.data() + 6u, s_nv12a_24.data() + 6u, 26u) == 0;
                    const bool payload24_same = s24.size() >= 32u && s24.size() == s_nv12a_24.size() &&
                        std::memcmp(s24.data() + 32u, s_nv12a_24.data() + 32u, s24.size() - 32u) == 0;
                    const bool hdr_only_layout_same245 = s245.size() >= 32u && s245.size() == s_nv12a_245.size() &&
                        s245[5] == 1u && s_nv12a_245[5] == 2u &&
                        std::memcmp(s245.data(), s_nv12a_245.data(), 5u) == 0 && std::memcmp(s245.data() + 6u, s_nv12a_245.data() + 6u, 26u) == 0;
                    const bool payload245_same = s245.size() >= 32u && s245.size() == s_nv12a_245.size() &&
                        std::memcmp(s245.data() + 32u, s_nv12a_245.data() + 32u, s245.size() - 32u) == 0;
                    C.ck(hdr_only_layout_same && payload24_same, lt, "YUVA420P and NV12A {2,4}: same payload; canonical header differs only in byte5 layout (1 vs 2)");
                    C.ck(hdr_only_layout_same245 && payload245_same, lt, "YUVA420P and NV12A {2,4,5}: same payload; canonical header differs only in byte5 layout (1 vs 2)");
                }
            }
        }
    }
    std::printf("[corpus] items=%lld pixels=%lld checks=%lld fail=%lld\n", S.corpus_items, S.corpus_pixels, C.checks, C.failures);
    std::fflush(stdout);
}

// ---------------------------------------------------------------------------
// raw stream dumps for the independent pure-Python reference (int_ref.py)
// ---------------------------------------------------------------------------
static void dump_row(FILE* mf, const std::string& dir, const std::string& name, int layout, int policy,
                     uint32_t W, uint32_t H, const std::vector<uint8_t>& raw, const std::vector<uint8_t>& stream) {
    if (!write_file(dir + "/" + name + ".raw", raw.data(), raw.size()) ||
        !write_file(dir + "/" + name + ".qn", stream.data(), stream.size())) {
        std::fprintf(stderr, "dump write failed for %s\n", name.c_str());
        return;
    }
    std::fprintf(mf, "%s\t%d\t%d\t%u\t%u\t%s.raw\t%s.qn\n", name.c_str(), layout, policy, W, H, name.c_str(), name.c_str());
}
static void dump_ref_matrix(const std::string& dir) {
    if (::mkdir(dir.c_str(), 0755) != 0 && errno != EEXIST) { std::fprintf(stderr, "cannot mkdir %s\n", dir.c_str()); return; }
    static const uint32_t dsz[][2] = {{1, 1}, {3, 2}, {7, 5}, {15, 1}, {17, 3}, {31, 2}, {32, 2}, {33, 3}, {47, 7}, {65, 5}, {96, 64},
                                      {33, 4}, {63, 3}, {67, 5}, {97, 9}, {131, 7}};
    FILE* mf = std::fopen((dir + "/ref_manifest.tsv").c_str(), "wb");
    if (!mf) { std::fprintf(stderr, "cannot write ref manifest\n"); return; }
    std::fprintf(mf, "name\tlayout\tpolicy\twidth\theight\traw\tstream\n");
    long long count = 0;
    const int policies[2] = {qncanon::POLICY_2_4, qncanon::POLICY_2_4_5};
    for (int li = 0; li < 6; ++li) {
        const int layout = kLayouts[li];
        for (int pi = 0; pi < 2; ++pi) {
            const int mask = qncanon::policy_mask(policies[pi]);
            for (size_t s = 0; s < sizeof(dsz) / sizeof(dsz[0]); ++s) {
                const uint32_t W = dsz[s][0], H = dsz[s][1];
                std::vector<uint8_t> raw, stream;
                make_frame(layout, W, H, 0, raw);
                if (encode_into(layout, mask, raw, W, H, stream) != DEC_OK) continue;
                char nm[200];
                std::snprintf(nm, sizeof nm, "m_%s_%s_%ux%u_p0", layout_name(layout), qncanon::policy_name(policies[pi]), W, H);
                dump_row(mf, dir, nm, layout, policies[pi], W, H, raw, stream);
                count++;
            }
        }
    }
    std::fclose(mf);
    std::printf("[dump-ref] matrix dir=%s streams=%lld\n", dir.c_str(), count);
}
static void dump_ref_corpus(const std::string& dir, const std::string& items_path, const std::string& root) {
    std::vector<Item> items = read_items(items_path, root);
    FILE* mf = std::fopen((dir + "/ref_manifest.tsv").c_str(), "ab");
    if (!mf) { std::fprintf(stderr, "cannot append ref manifest\n"); return; }
    long long count = 0;
    const int policies[2] = {qncanon::POLICY_2_4, qncanon::POLICY_2_4_5};
    const int dlayouts[3] = {LAYOUT_RGBA32, LAYOUT_YUVA420P, LAYOUT_NV12A};
    for (size_t ii = 0; ii < items.size(); ++ii) {
        const Item& it = items[ii];
        std::vector<uint8_t> rgba, rgb, i420, nv12;
        if (!read_file(it.rgba32, rgba) || !read_file(it.rgb24, rgb) || !read_file(it.i420, i420) || !read_file(it.nv12, nv12)) continue;
        const size_t ys = (size_t)it.W * it.H;
        std::vector<uint8_t> yuva(i420.size() + ys), nv12a(nv12.size() + ys);
        std::memcpy(yuva.data(), i420.data(), i420.size());
        std::memcpy(nv12a.data(), nv12.data(), nv12.size());
        for (size_t i = 0; i < ys; ++i) { yuva[i420.size() + i] = rgba[4u * i + 3u]; nv12a[nv12.size() + i] = rgba[4u * i + 3u]; }
        const std::vector<uint8_t>* raws[3] = {&rgba, &yuva, &nv12a};
        for (int dl = 0; dl < 3; ++dl) {
            const int layout = dlayouts[dl];
            for (int pi = 0; pi < 2; ++pi) {
                const int mask = qncanon::policy_mask(policies[pi]);
                std::vector<uint8_t> stream;
                if (encode_into(layout, mask, *raws[dl], it.W, it.H, stream) != DEC_OK) continue;
                char nm[240];
                std::snprintf(nm, sizeof nm, "c_%s_%s_%s", it.name.c_str(), layout_name(layout), qncanon::policy_name(policies[pi]));
                dump_row(mf, dir, nm, layout, policies[pi], it.W, it.H, *raws[dl], stream);
                count++;
            }
        }
    }
    std::fclose(mf);
    std::printf("[dump-ref] corpus streams=%lld\n", count);
}

// ---------------------------------------------------------------------------
// main
// ---------------------------------------------------------------------------
int main(int argc, char** argv) {
    std::string out_path, root = ".", items_path, dump_dir;
    bool quick = false;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&]() -> std::string { if (i + 1 >= argc) { std::fprintf(stderr, "missing value for %s\n", a.c_str()); std::exit(2); } return argv[++i]; };
        if (a == "--out") out_path = next();
        else if (a == "--root") root = next();
        else if (a == "--items") items_path = next();
        else if (a == "--dump-ref") dump_dir = next();
        else if (a == "--quick") quick = true;
        else { std::fprintf(stderr, "unknown arg %s\n", a.c_str()); return 2; }
    }
    const std::string t0 = utc_now();
    auto runsec = [&](const char* name, const std::function<void()>& fn) {
        const long long c0 = C.checks, f0 = C.failures;
        fn();
        g_sections.push_back(Section{name, C.checks - c0, C.failures - f0});
        std::printf("[section] %-20s checks=%lld failures=%lld\n", name, C.checks - c0, C.failures - f0);
        std::fflush(stdout);
    };
    runsec("matrix_small", test_matrix_small);
    if (!quick) {
        runsec("matrix_medium", test_matrix_medium);
        runsec("matrix_large", test_matrix_large);
    }
    runsec("truncation_small", test_truncation_small);
    if (!quick) {
        runsec("truncation_medium", test_truncation_medium);
        runsec("truncation_large", test_truncation_large);
    }
    runsec("errors_mutations", test_errors);
    if (!quick && !items_path.empty()) {
        runsec("corpus", [&]() { test_corpus(items_path, root); });
    }
    if (!dump_dir.empty()) {
        dump_ref_matrix(dump_dir);
        if (!items_path.empty()) dump_ref_corpus(dump_dir, items_path, root);
    }
    std::printf("\n===== integrate_alpha_test summary =====\n");
    std::printf("checks=%lld failures=%lld\n", C.checks, C.failures);
    std::printf("streams=%lld enc_ok=%lld scalar_ok=%lld simd_ok=%lld guards_ok=%lld\n", S.streams, S.enc_ok, S.scalar_ok, S.simd_ok, S.guards_ok);
    std::printf("alpha_old: cases=%lld payload_eq=%lld old_decode_ok=%lld\n", S.alpha_cases, S.alpha_payload_eq, S.alpha_old_decode_ok);
    std::printf("geom_old: cases=%lld payload_eq=%lld old_decode_ok=%lld\n", S.geom_cases, S.geom_payload_eq, S.geom_old_decode_ok);
    std::printf("prototype: cases=%lld fields_eq=%lld payload_eq=%lld proto_decodes=%lld canonical_decodes=%lld legacy_rejected=%lld\n",
                S.proto_cases, S.proto_fields_eq, S.proto_payload_eq, S.proto_decode_ok, S.proto_canonical_decode_ok, S.proto_legacy_rejected);
    std::printf("truncation: prefixes=%lld decode_calls=%lld mutations=%lld legacy_flags_rejected=%lld disabled_tags=%lld full_streams=%lld\n",
                S.trunc_prefixes, S.trunc_decode_calls, S.mutation_cases, S.legacy_flag_cases, S.disabled_tag_cases, S.full_policy_streams);
    std::printf("corpus: items=%lld pixels=%lld cases=%lld\n", S.corpus_items, S.corpus_pixels, S.corpus_cases);
    if (C.failures && !C.msgs.empty()) {
        std::printf("first failures:\n");
        for (size_t i = 0; i < C.msgs.size() && i < 20; ++i) std::printf("  - %s\n", C.msgs[i].c_str());
    }
    if (!out_path.empty()) {
        FILE* f = std::fopen(out_path.c_str(), "wb");
        if (!f) { std::fprintf(stderr, "cannot write %s\n", out_path.c_str()); return 2; }
        std::fprintf(f, "{\n");
        std::fprintf(f, "  \"schema\": \"qoi-next-integrate-alpha-verification-v1\",\n");
        std::fprintf(f, "  \"generated_utc\": \"%s\",\n", t0.c_str());
        std::fprintf(f, "  \"compiler\": \"%s\",\n", json_escape(__VERSION__).c_str());
        std::fprintf(f, "  \"simd_available\": %d, \"force_general\": %d, \"quick\": %s,\n", QNL_HAVE_SSE2, QN_INT_FORCE_GENERAL, quick ? "true" : "false");
        std::fprintf(f, "  \"checks\": %lld, \"failures\": %lld,\n", C.checks, C.failures);
        std::fprintf(f, "  \"streams\": %lld, \"enc_ok\": %lld, \"scalar_ok\": %lld, \"simd_ok\": %lld, \"guards_ok\": %lld,\n",
                     S.streams, S.enc_ok, S.scalar_ok, S.simd_ok, S.guards_ok);
        std::fprintf(f, "  \"sections\": [");
        for (size_t i = 0; i < g_sections.size(); ++i)
            std::fprintf(f, "%s{\"name\": \"%s\", \"checks\": %lld, \"failures\": %lld}", i ? ", " : "", g_sections[i].name.c_str(), g_sections[i].checks, g_sections[i].failures);
        std::fprintf(f, "],\n");
        std::fprintf(f, "  \"alpha_old_parity\": {\"cases\": %lld, \"payload_eq\": %lld, \"old_decode_ok\": %lld},\n", S.alpha_cases, S.alpha_payload_eq, S.alpha_old_decode_ok);
        std::fprintf(f, "  \"geometry_old_parity\": {\"cases\": %lld, \"payload_eq\": %lld, \"old_decode_ok\": %lld},\n", S.geom_cases, S.geom_payload_eq, S.geom_old_decode_ok);
        std::fprintf(f, "  \"prototype_parity\": {\"cases\": %lld, \"fields_eq\": %lld, \"payload_eq\": %lld, \"proto_decodes_our_payload\": %lld, \"canonical_decodes_proto_payload\": %lld, \"legacy_rejected\": %lld},\n",
                     S.proto_cases, S.proto_fields_eq, S.proto_payload_eq, S.proto_decode_ok, S.proto_canonical_decode_ok, S.proto_legacy_rejected);
        std::fprintf(f, "  \"truncation\": {\"prefixes\": %lld, \"decode_calls\": %lld},\n", S.trunc_prefixes, S.trunc_decode_calls);
        std::fprintf(f, "  \"mutation_cases\": %lld, \"legacy_flag_rejections\": %lld, \"disabled_tag_cases\": %lld, \"full_policy_streams\": %lld,\n",
                     S.mutation_cases, S.legacy_flag_cases, S.disabled_tag_cases, S.full_policy_streams);
        std::fprintf(f, "  \"corpus\": {\"items\": %lld, \"pixels\": %lld, \"stream_cases\": %lld},\n", S.corpus_items, S.corpus_pixels, S.corpus_cases);
        std::fprintf(f, "  \"failures_sample\": [");
        for (size_t i = 0; i < C.msgs.size() && i < 40; ++i) std::fprintf(f, "%s\"%s\"", i ? ", " : "", json_escape(C.msgs[i]).c_str());
        std::fprintf(f, "]\n}\n");
        std::fclose(f);
    }
    return C.failures == 0 ? 0 : 1;
}
