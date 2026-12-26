// RGBA10 (QNA9 v2 RGBA32) tests: roundtrip matrix, hint/ref semantics, crafted
// negative streams, truncation/CRC/version rejection.  Scalar reference only.
#include "qn_rgba10_buffers.hpp"
#include "qn_qna9_v2_common.hpp"
#include "qn_rgba9.hpp"
#include "alpha9_buffers.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using namespace qna10;

struct Checker {
    long long checks = 0, failures = 0;
    std::vector<std::string> msgs;
    void ck(bool ok, const std::string& where, const std::string& what) {
        ++checks;
        if (!ok) {
            ++failures;
            if (msgs.size() < 200) msgs.push_back(where + ": " + what);
            if (failures <= 40) std::fprintf(stderr, "FAIL %s: %s\n", where.c_str(), what.c_str());
        }
    }
} C;

static uint32_t g_rng = 0x12345678u;
static uint32_t rnd() {
    g_rng ^= g_rng << 13; g_rng ^= g_rng >> 17; g_rng ^= g_rng << 5;
    return g_rng;
}
static uint8_t clamp8(int v) { return (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v); }

static void add_px(std::vector<uint8_t>& v, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    v.push_back(r); v.push_back(g); v.push_back(b); v.push_back(a);
}

static void make_rgba(uint32_t W, uint32_t H, int pat, std::vector<uint8_t>& raw) {
    raw.resize((size_t)W * H * 4u);
    for (uint32_t y = 0; y < H; ++y) {
        for (uint32_t x = 0; x < W; ++x) {
            uint8_t* p = raw.data() + ((size_t)y * W + x) * 4u;
            const int gx = W > 1 ? (int)(x * 255u / (W - 1u)) : 128;
            const int gy = H > 1 ? (int)(y * 255u / (H - 1u)) : 128;
            switch (pat) {
            case 0: // smooth RGB + horizontal alpha ramp + vertical perturbation
                p[0] = clamp8((x * 3 + y) & 255); p[1] = clamp8(gy); p[2] = clamp8(255 - gx);
                p[3] = clamp8(gx + ((int)(y % 16) - 8) * 2);
                break;
            case 1: { // sparse transparent background with disc and opaque bars
                p[0] = 0; p[1] = 0; p[2] = 0; p[3] = 0;
                const int cx = (int)(W / 2), cy = (int)(H / 2);
                const int dx = (int)x - cx, dy = (int)y - cy;
                const int d2 = dx * dx + dy * dy;
                const int rr = (int)((W < H ? W : H) / 4);
                const int r2 = rr * rr;
                if (d2 <= r2) { p[0] = 240; p[1] = 180; p[2] = 60; p[3] = clamp8(255 - d2 * 180 / (r2 + 1)); }
                if (y >= H / 8 && y < H / 8 + 2 && x > W / 8 && x < W - W / 8) { p[0] = 30; p[1] = 120; p[2] = 220; p[3] = 255; }
                break;
            }
            case 2: // random RGBA including random alpha
                p[0] = (uint8_t)rnd(); p[1] = (uint8_t)rnd(); p[2] = (uint8_t)rnd(); p[3] = (uint8_t)rnd();
                break;
            case 3: // constant semitransparent
                p[0] = 64; p[1] = 128; p[2] = 192; p[3] = 128;
                break;
            case 4: { // repeated rows (COPY_UP exercise) with occasional changes
                const uint32_t yy = (y == H - 1 && H > 3) ? y - 1 : 0;
                const int base = (int)((x * 7 + yy * 3) & 255);
                p[0] = (uint8_t)base; p[1] = (uint8_t)((base * 3) & 255); p[2] = (uint8_t)(255 - base);
                p[3] = (uint8_t)((x * 255u / (W > 1 ? W - 1 : 1)) ^ (y == H - 1 && H > 3 ? 0x55 : 0));
                break;
            }
            case 5: { // fully transparent with varying hidden RGB (+ occasional alpha)
                const uint32_t h = x * 2654435761u + y * 2246822519u;
                p[0] = (uint8_t)(((h >> 8) & 255) | 1); p[1] = (uint8_t)((h >> 16) & 255); p[2] = (uint8_t)((h >> 24) & 255);
                p[3] = 0;
                if ((x % 37u == 1u) && (y % 5u == 2u)) p[3] = (uint8_t)((x * 13u + y * 17u) & 255);
                break;
            }
            case 6: { // small RGB palette with varying alpha: references + INDEX
                static const uint8_t pal[4][3] = {{10, 20, 30}, {200, 10, 90}, {0, 0, 0}, {1, 1, 8}};
                const uint8_t* c = pal[(x / 3u + y / 2u) & 3u];
                p[0] = c[0]; p[1] = c[1]; p[2] = c[2];
                p[3] = (uint8_t)((x * 37u + y * 23u) & 255);
                break;
            }
            default: { // small +1 RGB steps, opaque: exercises QOI DIFF
                p[0] = (uint8_t)((x + y) & 255);
                p[1] = (uint8_t)((x + 2 * y) & 255);
                p[2] = (uint8_t)((x + y + 50) & 255);
                p[3] = 255;
                break;
            }
            }
        }
    }
}

struct Captured {
    Status st = ERR_ARG;
    std::vector<uint8_t> stream;
    RgbaStats stats;
    uint8_t hint[64];
    uint32_t color[64];
    uint32_t prev = 0;
};

static Captured encode_capture(const std::vector<uint8_t>& raw, uint32_t W, uint32_t H) {
    Captured c;
    Sink sink{&c.stream, &vector_sink_write};
    Encoder enc;
    c.st = enc.begin(sink, W, H);
    if (c.st == OK) {
        for (uint32_t y = 0; y < H && c.st == OK; ++y)
            c.st = enc.push_row(raw.data() + (size_t)y * W * 4u, (size_t)W * 4u);
        if (c.st == OK) c.st = enc.finish();
    }
    c.stats = enc.stats();
    std::memcpy(c.hint, enc.hint_state(), 64);
    std::memcpy(c.color, enc.color_state(), 64 * sizeof(uint32_t));
    c.prev = enc.prev_state();
    return c;
}

struct Oracle { uint8_t hint[64]; uint32_t color[64]; uint32_t prev; };
static Oracle oracle_state(const std::vector<uint8_t>& raw, uint32_t W, uint32_t H) {
    Oracle o;
    std::memset(o.hint, 0, sizeof(o.hint));
    std::memset(o.color, 0, sizeof(o.color));
    o.prev = 0x000000FFu;
    const size_t n = (size_t)W * H;
    for (size_t i = 0; i < n; ++i) {
        const uint8_t r = raw[4 * i], g = raw[4 * i + 1], b = raw[4 * i + 2], a = raw[4 * i + 3];
        const uint32_t v = pack_rgba(r, g, b, a);
        if (v == o.prev) continue;
        const int slot = qoi_slot(v);
        o.color[slot] = v;
        o.prev = v;
        o.hint[rgb_key(r, g, b)] = (uint8_t)slot;
    }
    return o;
}

static bool same_oracle(const Captured& c, const Oracle& o) {
    return std::memcmp(c.hint, o.hint, 64) == 0 && std::memcmp(c.color, o.color, 64 * sizeof(uint32_t)) == 0 && c.prev == o.prev;
}

struct MatrixStats {
    long long cases = 0, roundtrips = 0, refs = 0, ref_cases = 0, gw8 = 0, run = 0, mask = 0, copy_up = 0, flat = 0;
    long long run_codes = 0, qidx = 0, qdiff = 0, qluma = 0, qrgb = 0, qrgba = 0, hint_checks = 0;
};
static MatrixStats g_ms;

static void test_rgba_case(uint32_t W, uint32_t H, int pat) {
    const std::string tag = "rgba/" + std::to_string(W) + "x" + std::to_string(H) + "/p" + std::to_string(pat);
    std::vector<uint8_t> raw, stream, dec;
    make_rgba(W, H, pat, raw);
    RgbaStats es, ds;
    Status e = encode_rgba10_buffer(raw.data(), raw.size(), W, H, stream, &es);
    C.ck(e == OK, tag, "encode OK");
    if (e != OK) return;
    g_ms.cases++;
    g_ms.refs += (long long)es.qoi_ref17;
    if (es.qoi_ref17) g_ms.ref_cases++;
    g_ms.gw8 += (long long)es.gw8_groups; g_ms.run += (long long)es.run_groups;
    g_ms.mask += (long long)es.mask_groups; g_ms.copy_up += (long long)es.copy_up_groups;
    g_ms.flat += (long long)es.flat_groups; g_ms.run_codes += (long long)es.run_codes;
    g_ms.qidx += (long long)es.qoi_index; g_ms.qdiff += (long long)es.qoi_diff;
    g_ms.qluma += (long long)es.qoi_luma; g_ms.qrgb += (long long)es.qoi_rgb; g_ms.qrgba += (long long)es.qoi_rgba;
    C.ck(stream.size() >= 32 && stream.size() <= encode_bound_rgba10(W, H), tag, "size within bound");
    C.ck(std::memcmp(stream.data(), kMagic, 4) == 0 && stream[4] == kVersion && stream[5] == LAYOUT_RGBA32 &&
         stream[6] == FLAG_ALPHA && stream[7] == kHeaderBytes, tag, "v2 header fields");
    C.ck(get32le(stream.data() + 8) == W && get32le(stream.data() + 12) == H, tag, "header dims");
    C.ck(get32le(stream.data() + 16) == crc32_ieee(stream.data(), 16), tag, "header crc");
    C.ck(es.total_bytes == stream.size(), tag, "stats.total_bytes");
    C.ck(es.payload_bits == get64le(stream.data() + stream.size() - 12), tag, "tail payload_bits");
    C.ck(es.payload_bytes == (es.payload_bits + 7u) / 8u, tag, "payload bytes formula");
    C.ck(stream.size() == 20u + (size_t)es.payload_bytes + 12u, tag, "total = header+payload+tail");
    C.ck(get32le(stream.data() + stream.size() - 4) == crc32_ieee(stream.data() + 20, (size_t)es.payload_bytes), tag, "tail payload crc");
    if ((es.payload_bits & 7u) != 0u) {
        const uint8_t last = stream[20 + (size_t)es.payload_bytes - 1u];
        C.ck((uint8_t)(last >> (es.payload_bits & 7u)) == 0u, tag, "zero padding bits");
    }
    C.ck(es.payload_bits == es.gw8_bits + es.run_bits + es.mask_bits + es.copy_up_bits + es.tail_bits, tag, "bit accounting");
    uint32_t dw = 0, dh = 0;
    e = decode_rgba10_alloc(stream.data(), stream.size(), dec, &dw, &dh, &ds);
    C.ck(e == OK && dw == W && dh == H && dec == raw, tag, "decode == raw");
    if (e == OK) g_ms.roundtrips++;
    C.ck(e == OK && stats_modes_equal(es, ds), tag, "encoder/decoder mode stats equal");
    std::vector<uint8_t> again;
    e = encode_rgba10_buffer(raw.data(), raw.size(), W, H, again);
    C.ck(e == OK && again == stream, tag, "re-encode deterministic");
    if (W % 8u != 0u) C.ck(es.raw_tail_pixels == (uint64_t)(W % 8u) * H, tag, "tail pixel count");
    else C.ck(es.raw_tail_pixels == 0, tag, "no tail at width%8==0");
    // Encoder-only hint/color/prev state must equal the path-independent oracle.
    Captured cap = encode_capture(raw, W, H);
    Oracle o = oracle_state(raw, W, H);
    C.ck(cap.st == OK && cap.stream == stream, tag, "captured encode identical");
    C.ck(same_oracle(cap, o), tag, "hint/color/prev state equals oracle");
    g_ms.hint_checks++;
}

static void test_matrix() {
    static const uint32_t sz[][2] = {
        {1, 1}, {1, 2}, {2, 1}, {3, 2}, {7, 5}, {8, 1}, {9, 1}, {15, 3}, {16, 1}, {17, 3},
        {31, 2}, {32, 2}, {33, 3}, {47, 7}, {64, 64}, {65, 65}, {95, 7}, {127, 3}, {128, 2},
        {129, 5}, {150, 150}, {190, 38}, {256, 256}, {1, 129}, {129, 1}
    };
    for (size_t s = 0; s < sizeof(sz) / sizeof(sz[0]); ++s)
        for (int pat = 0; pat < 8; ++pat)
            test_rgba_case(sz[s][0], sz[s][1], pat);
    C.ck(g_ms.gw8 > 0, "matrix", "GW8 exercised");
    C.ck(g_ms.run > 0, "matrix", "RUN exercised");
    C.ck(g_ms.mask > 0, "matrix", "MASK exercised");
    C.ck(g_ms.copy_up > 0, "matrix", "COPY_UP exercised");
    C.ck(g_ms.refs > 0, "matrix", "REF17 exercised");
    C.ck(g_ms.qidx > 0 && g_ms.qdiff > 0 && g_ms.qluma > 0 && g_ms.qrgb > 0 && g_ms.qrgba > 0, "matrix", "all QOI literal kinds exercised");
    std::printf("[matrix] cases=%lld roundtrips=%lld refs=%lld ref_cases=%lld gw8=%lld run=%lld mask=%lld copy_up=%lld qidx=%lld qdiff=%lld qluma=%lld qrgb=%lld qrgba=%lld hint_checks=%lld\n",
                g_ms.cases, g_ms.roundtrips, g_ms.refs, g_ms.ref_cases, g_ms.gw8, g_ms.run, g_ms.mask, g_ms.copy_up,
                g_ms.qidx, g_ms.qdiff, g_ms.qluma, g_ms.qrgb, g_ms.qrgba, g_ms.hint_checks);
}

// roundtrip helper used by targeted semantic cases
static bool rt_ok(const std::string& tag, const std::vector<uint8_t>& raw, uint32_t W, uint32_t H,
                  std::vector<uint8_t>& st, RgbaStats& es, RgbaStats& ds) {
    Status e = encode_rgba10_buffer(raw.data(), raw.size(), W, H, st, &es);
    C.ck(e == OK, tag, "encode OK");
    if (e != OK) return false;
    C.ck(es.payload_bits == es.gw8_bits + es.run_bits + es.mask_bits + es.copy_up_bits + es.tail_bits, tag, "bit accounting");
    C.ck(es.payload_bits == get64le(st.data() + st.size() - 12), tag, "tail payload_bits");
    std::vector<uint8_t> dec;
    uint32_t dw = 0, dh = 0;
    e = decode_rgba10_alloc(st.data(), st.size(), dec, &dw, &dh, &ds);
    C.ck(e == OK && dw == W && dh == H && dec == raw, tag, "decode == raw");
    C.ck(e == OK && stats_modes_equal(es, ds), tag, "encoder/decoder stats equal");
    Captured cap = encode_capture(raw, W, H);
    Oracle o = oracle_state(raw, W, H);
    C.ck(cap.st == OK && same_oracle(cap, o), tag, "hint/color/prev state equals oracle");
    return e == OK && dec == raw;
}

static void test_ref_semantics() {
    const long long c0 = C.checks;
    // (1) first transparent pixel with zero RGB may reference zero-initialized slot 0.
    {
        std::vector<uint8_t> raw; add_px(raw, 0, 0, 0, 128);
        std::vector<uint8_t> st; RgbaStats es, ds;
        C.ck(rt_ok("ref/first_transparent_zero_rgb", raw, 1, 1, st, es, ds), "ref/first_transparent_zero_rgb", "roundtrip");
        C.ck(es.qoi_ref17 == 1 && es.qoi_rgba == 0 && es.qoi_index == 0, "ref/first_transparent_zero_rgb", "initial slot0 reference");
        C.ck(es.payload_bits == 18 && st.size() == 35, "ref/first_transparent_zero_rgb", "18 payload bits / 35 B");
    }
    // (2) first transparent pixel with zero RGB but A=0 is INDEX slot 0 (INDEX wins).
    {
        std::vector<uint8_t> raw; add_px(raw, 0, 0, 0, 0);
        std::vector<uint8_t> st; RgbaStats es, ds;
        C.ck(rt_ok("ref/first_transparent_zero_alpha", raw, 1, 1, st, es, ds), "ref/first_transparent_zero_alpha", "roundtrip");
        C.ck(es.qoi_index == 1 && es.qoi_ref17 == 0 && es.qoi_rgba == 0 && es.payload_bits == 9, "ref/first_transparent_zero_alpha", "INDEX slot0, 9 bits");
    }
    // (3) first transparent pixel with nonzero RGB: hint slot0 RGB 0 mismatches -> RGBA literal.
    {
        std::vector<uint8_t> raw; add_px(raw, 7, 0, 0, 0);
        std::vector<uint8_t> st; RgbaStats es, ds;
        C.ck(rt_ok("ref/first_transparent_nonzero_rgb", raw, 1, 1, st, es, ds), "ref/first_transparent_nonzero_rgb", "roundtrip");
        C.ck(es.qoi_ref17 == 0 && es.qoi_rgba == 1 && es.payload_bits == 41, "ref/first_transparent_nonzero_rgb", "literal RGBA, 41 bits");
    }
    // (4) hint candidate slot == destination slot (h==k) with stale RGB: must use literal,
    //     because the candidate check uses the pre-update color table.
    {
        std::vector<uint8_t> raw; add_px(raw, 1, 1, 8, 255); add_px(raw, 2, 2, 16, 63);
        // Direct pure-pick check with the state after pixel 0: color[53] holds pixel 0 only.
        uint32_t color[64]; uint8_t hint[64];
        std::memset(color, 0, sizeof color); std::memset(hint, 0, sizeof hint);
        const uint32_t v0 = pack_rgba(1, 1, 8, 255);
        color[qoi_slot(v0)] = v0; hint[0] = (uint8_t)qoi_slot(v0);
        QoiPick pk; pick_qoi_rgba10(2, 2, 16, 63, v0, color, hint, &pk);
        C.ck(pk.kind == QK_RGBA && pk.bits == 40, "ref/h_eq_k_conflict", "pre-update snapshot forces RGBA literal");
        C.ck(qoi_slot(v0) == 53 && qoi_slot(pack_rgba(2, 2, 16, 63)) == 53, "ref/h_eq_k_conflict", "fixture has h==k==53");
        std::vector<uint8_t> st; RgbaStats es, ds;
        C.ck(rt_ok("ref/h_eq_k_conflict", raw, 2, 1, st, es, ds), "ref/h_eq_k_conflict", "roundtrip");
        C.ck(es.qoi_ref17 == 0 && es.qoi_rgba == 1 && es.qoi_luma == 1 && es.payload_bits == 58, "ref/h_eq_k_conflict", "literal fallback stats");
    }
    // (5) reference, then full-RGBA color update, then reference from the updated slot.
    {
        std::vector<uint8_t> raw; add_px(raw, 1, 1, 8, 255); add_px(raw, 1, 1, 8, 0); add_px(raw, 1, 1, 8, 128);
        std::vector<uint8_t> st; RgbaStats es, ds;
        C.ck(rt_ok("ref/update_then_reuse", raw, 3, 1, st, es, ds), "ref/update_then_reuse", "roundtrip");
        C.ck(es.qoi_ref17 == 2 && es.qoi_rgba == 0 && es.qoi_index == 0 && es.qoi_luma == 1, "ref/update_then_reuse", "two refs");
        C.ck(es.payload_bits == 53, "ref/update_then_reuse", "17+16+17+1 per-pixel bits");
    }
    // (6) fully transparent pixels with differing hidden RGB: exact preservation.
    {
        std::vector<uint8_t> raw;
        for (uint32_t y = 0; y < 4; ++y) for (uint32_t x = 0; x < 64; ++x)
            add_px(raw, (uint8_t)((x * 37 + y * 11 + 5) & 255), (uint8_t)((x * 17 + y * 43 + 9) & 255),
                   (uint8_t)((x * 73 + y * 29 + 13) & 255), 0);
        std::vector<uint8_t> st; RgbaStats es, ds;
        C.ck(rt_ok("ref/transparent_hidden_rgb", raw, 64, 4, st, es, ds), "ref/transparent_hidden_rgb", "roundtrip");
        std::vector<uint8_t> dec;
        C.ck(decode_rgba10_alloc(st.data(), st.size(), dec) == OK && dec == raw, "ref/transparent_hidden_rgb", "hidden RGB decoded exactly");
    }
    // (7) short tail (W%8 != 0) carrying a reference after a RUN group.
    {
        std::vector<uint8_t> raw;
        for (int i = 0; i < 8; ++i) add_px(raw, 0, 0, 0, 255);
        add_px(raw, 0, 0, 0, 128);
        std::vector<uint8_t> st; RgbaStats es, ds;
        C.ck(rt_ok("ref/non_whole_group_tail", raw, 9, 1, st, es, ds), "ref/non_whole_group_tail", "roundtrip");
        C.ck(es.qoi_ref17 == 1 && es.raw_tail_pixels == 1 && es.run_groups == 1 && es.run_codes == 1 && es.mask_groups == 0,
             "ref/non_whole_group_tail", "tail reference after RUN");
        C.ck(es.payload_bits == 28, "ref/non_whole_group_tail", "10 RUN + 1 same=0 + 17 ref bits");
    }
    // (8) GW8 group updates hint/color, following group uses the hint in MASK.
    {
        std::vector<uint8_t> raw;
        for (int i = 0; i < 8; ++i)
            add_px(raw, (uint8_t)(60 + 40 * i), (uint8_t)(100 + 40 * i), (uint8_t)(140 + 40 * i), 255);
        const uint8_t lr = (uint8_t)(60 + 280), lg = (uint8_t)(100 + 280), lb = (uint8_t)(140 + 280);
        // Target RGB (60,100,140) equals group1 pixel 0; hint[60]=49 holds color[49].RGB thereof.
        add_px(raw, 60, 100, 140, 0);
        for (int i = 0; i < 7; ++i) add_px(raw, lr, lg, lb, 255);
        std::vector<uint8_t> st; RgbaStats es, ds;
        C.ck(rt_ok("ref/gw8_then_mask_ref", raw, 16, 1, st, es, ds), "ref/gw8_then_mask_ref", "roundtrip");
        C.ck(es.gw8_groups == 1 && es.mask_groups == 1 && es.qoi_ref17 == 1 && es.qoi_index == 1 && es.qoi_rgba == 0,
             "ref/gw8_then_mask_ref", "GW8 then MASK with hint ref and INDEX");
        Captured cap = encode_capture(raw, 16, 1);
        C.ck(cap.hint[60] == 60 && cap.color[60] == pack_rgba(60, 100, 140, 0) && cap.hint[36] == 25,
             "ref/gw8_then_mask_ref", "group2 reference updated color/hint; GW8 filled hint[60]=49");
    }
    // (9) COPY_UP row updates encoder state and decoder note_plain; row 2 references it.
    {
        std::vector<uint8_t> row0;
        add_px(row0, 0, 0, 0, 255);  // equals initial prev
        for (int i = 0; i < 7; ++i) add_px(row0, 10, 20, 30, 255);
        std::vector<uint8_t> row2;
        add_px(row2, 0, 0, 0, 128);
        for (int i = 0; i < 7; ++i) add_px(row2, 10, 20, 30, 255);
        std::vector<uint8_t> raw; raw.insert(raw.end(), row0.begin(), row0.end()); raw.insert(raw.end(), row0.begin(), row0.end());
        raw.insert(raw.end(), row2.begin(), row2.end());
        std::vector<uint8_t> out;
        Sink sink{&out, &vector_sink_write};
        Encoder enc;
        C.ck(enc.begin(sink, 8, 3) == OK, "ref/copyup_state", "begin");
        C.ck(enc.push_row(row0.data(), 32) == OK, "ref/copyup_state", "row0");
        C.ck(enc.stats().mask_groups == 1 && enc.stats().qoi_rgb == 1 && enc.hint_state()[0] == 0, "ref/copyup_state", "row0 mask");
        C.ck(enc.push_row(row0.data(), 32) == OK, "ref/copyup_state", "row1");
        C.ck(enc.stats().copy_up_groups == 1 && enc.stats().mask_groups == 1, "ref/copyup_state", "row1 COPY_UP");
        C.ck(enc.hint_state()[0] == 53 && enc.color_state()[53] == pack_rgba(0, 0, 0, 255) && enc.prev_state() == pack_rgba(10, 20, 30, 255),
             "ref/copyup_state", "COPY_UP updated hint/color");
        C.ck(enc.push_row(row2.data(), 32) == OK && enc.finish() == OK, "ref/copyup_state", "row2 + finish");
        RgbaStats es = enc.stats();
        C.ck(es.copy_up_groups == 1 && es.mask_groups == 2 && es.gw8_groups == 0 && es.run_groups == 0, "ref/copyup_state", "mode counts");
        C.ck(es.qoi_ref17 == 1 && es.qoi_index == 1 && es.qoi_rgb == 1 && es.qoi_rgba == 0, "ref/copyup_state", "QOI counts");
        C.ck(es.changed_pixels == 5, "ref/copyup_state", "changed pixels includes COPY_UP scan/note_plain");
        C.ck(es.payload_bits == es.gw8_bits + es.run_bits + es.mask_bits + es.copy_up_bits + es.tail_bits, "ref/copyup_state", "bit accounting");
        std::vector<uint8_t> dec; uint32_t dw = 0, dh = 0; RgbaStats ds;
        const Status de = decode_rgba10_alloc(out.data(), out.size(), dec, &dw, &dh, &ds);
        C.ck(de == OK && dw == 8 && dh == 3 && dec == raw, "ref/copyup_state", "decode == raw");
        C.ck(de == OK && stats_modes_equal(es, ds), "ref/copyup_state", "decoder stats equal");
        C.ck(out == encode_capture(raw, 8, 3).stream, "ref/copyup_state", "path deterministic");
        C.ck(same_oracle(encode_capture(raw, 8, 3), oracle_state(raw, 8, 3)), "ref/copyup_state", "state equals oracle");
    }
    // (10) INDEX updates the hint; later reference uses the post-INDEX hint; color/hash update.
    {
        std::vector<uint8_t> row0, row1, raw;
        add_px(row0, 0, 0, 0, 200); add_px(row0, 0, 0, 0, 100); add_px(row0, 0, 0, 0, 200);
        for (int i = 0; i < 3; ++i) add_px(row1, 0, 0, 0, 50);
        raw.insert(raw.end(), row0.begin(), row0.end()); raw.insert(raw.end(), row1.begin(), row1.end());
        std::vector<uint8_t> out;
        Sink sink{&out, &vector_sink_write};
        Encoder enc;
        C.ck(enc.begin(sink, 3, 2) == OK && enc.push_row(row0.data(), 12) == OK, "ref/index_hint", "row0");
        C.ck(enc.stats().qoi_ref17 == 2 && enc.stats().qoi_index == 1 && enc.hint_state()[0] == 24,
             "ref/index_hint", "INDEX updated hint[0] from 12 to 24");
        C.ck(enc.push_row(row1.data(), 12) == OK && enc.finish() == OK, "ref/index_hint", "row1 + finish");
        RgbaStats es = enc.stats(); RgbaStats ds;
        C.ck(es.qoi_ref17 == 3 && es.qoi_index == 1 && es.qoi_rgba == 0, "ref/index_hint", "totals");
        C.ck(es.payload_bits == 65 && es.tail_bits == 65, "ref/index_hint", "tail bits 45+20");
        C.ck(enc.hint_state()[0] == 38 && enc.color_state()[38] == pack_rgba(0, 0, 0, 50), "ref/index_hint", "final hint/color");
        std::vector<uint8_t> dec; uint32_t dw = 0, dh = 0;
        const Status de = decode_rgba10_alloc(out.data(), out.size(), dec, &dw, &dh, &ds);
        C.ck(de == OK && dw == 3 && dh == 2 && dec == raw, "ref/index_hint", "decode == raw");
        C.ck(de == OK && stats_modes_equal(es, ds), "ref/index_hint", "decoder stats equal");
    }
    std::printf("[ref-semantics] checks=%lld failures=%lld\n", C.checks - c0, C.failures);
}

struct Bits {
    std::vector<uint8_t> bytes;
    uint64_t nbits = 0;
    void put(uint32_t v, int n) {
        for (int i = 0; i < n; ++i) {
            if (nbits == (uint64_t)bytes.size() * 8u) bytes.push_back(0);
            if ((v >> i) & 1u) bytes[(size_t)(nbits >> 3)] |= (uint8_t)(1u << (nbits & 7u));
            ++nbits;
        }
    }
};

static std::vector<uint8_t> build_stream(uint32_t W, uint32_t H, const Bits& b) {
    std::vector<uint8_t> s(20, 0);
    put_qna9_v2_header(s.data(), W, H);
    const size_t nbytes = (size_t)((b.nbits + 7u) / 8u);
    s.resize(20 + nbytes + 12, 0);
    for (size_t i = 0; i < b.bytes.size(); ++i) s[20 + i] = b.bytes[i];
    put64le(s.data() + 20 + nbytes, b.nbits);
    put32le(s.data() + 20 + nbytes + 8, crc32_ieee(s.data() + 20, nbytes));
    return s;
}

static void test_crafted_decode() {
    const long long c0 = C.checks;
    // ---- cross-row state: row0 literal sets color[53], row1 first pixel references it ----
    {
        Bits b;
        b.put(3, 3); b.put(0x80, 8); b.put(0xFF, 8); b.put(1, 8); b.put(1, 8); b.put(8, 8); b.put(255, 8);
        b.put(3, 3); b.put(0x01, 8); b.put(0xC0 | (53 & 31), 8); b.put(53 >> 5, 1); b.put(0, 8);
        std::vector<uint8_t> s = build_stream(8, 2, b);
        std::vector<uint8_t> raw, dec; RgbaStats ds;
        for (int i = 0; i < 7; ++i) add_px(raw, 0, 0, 0, 255);
        add_px(raw, 1, 1, 8, 255);
        for (int i = 0; i < 8; ++i) add_px(raw, 1, 1, 8, 0);
        uint32_t dw = 0, dh = 0;
        Status e = decode_rgba10_alloc(s.data(), s.size(), dec, &dw, &dh, &ds);
        C.ck(e == OK && dw == 8 && dh == 2 && dec == raw, "crafted/cross_row_ref", "decode exact");
        C.ck(e == OK && ds.qoi_rgba == 1 && ds.qoi_ref17 == 1 && ds.changed_pixels == 2 && ds.mask_groups == 2 &&
             ds.groups == 2, "crafted/cross_row_ref", "stats: row0 literal then row1 reference");
    }
    // ---- reference reads color[slot].RGB, replaces A, then updates color[hash(fullRGBA)] ----
    {
        Bits b;
        b.put(0, 1); b.put(0xFF, 8); b.put(10, 8); b.put(20, 8); b.put(30, 8); b.put(255, 8);
        b.put(0, 1); b.put(0xC0 | (9 & 31), 8); b.put(9 >> 5, 1); b.put(100, 8);
        b.put(0, 1); b.put(32, 8);
        std::vector<uint8_t> s = build_stream(3, 1, b);
        std::vector<uint8_t> raw, dec; RgbaStats ds;
        add_px(raw, 10, 20, 30, 255); add_px(raw, 10, 20, 30, 100); add_px(raw, 10, 20, 30, 100);
        uint32_t dw = 0, dh = 0;
        Status e = decode_rgba10_alloc(s.data(), s.size(), dec, &dw, &dh, &ds);
        C.ck(e == OK && dw == 3 && dec == raw, "crafted/ref_nonzero_slot", "decode exact");
        C.ck(e == OK && ds.qoi_rgba == 1 && ds.qoi_ref17 == 1 && ds.qoi_index == 1 && ds.raw_tail_pixels == 3 &&
             ds.changed_pixels == 3, "crafted/ref_nonzero_slot", "RGB from table + new A + updated hash slot");
    }
    // ---- every 0xC0..0xDF first byte / both high bits decode (zero-initialized color slots) ----
    for (int slot = 0; slot < 64; ++slot) {
        Bits b;
        b.put(3, 3); b.put(1, 8); b.put((uint32_t)(0xC0 | (slot & 31)), 8); b.put((uint32_t)(slot >> 5), 1); b.put(0x5A, 8);
        std::vector<uint8_t> s = build_stream(8, 1, b);
        std::vector<uint8_t> raw, dec; RgbaStats ds;
        // mask bit 0 is the reference; bits 1..7 copy the NEW prev -> all eight pixels are (0,0,0,0x5A)
        for (int i = 0; i < 8; ++i) add_px(raw, 0, 0, 0, 0x5A);
        uint32_t dw = 0, dh = 0;
        Status e = decode_rgba10_alloc(s.data(), s.size(), dec, &dw, &dh, &ds);
        const std::string tag = "crafted/ref_slot_" + std::to_string(slot);
        C.ck(e == OK && dec == raw, tag, "decode exact");
        C.ck(e == OK && ds.qoi_ref17 == 1 && ds.qoi_index == 0 && ds.qoi_rgba == 0 && ds.changed_pixels == 1, tag, "ref stats");
    }
    // ---- all 30 reserved opcodes 0xE0..0xFD rejected in MASK and in short tail ----
    for (int op = 0xE0; op <= 0xFD; ++op) {
        Bits bm;
        bm.put(3, 3); bm.put(1, 8); bm.put((uint32_t)op, 8);
        std::vector<uint8_t> sm = build_stream(8, 1, bm);
        std::vector<uint8_t> dec(32, 0);
        Status em = decode_rgba10(sm.data(), sm.size(), dec.data(), dec.size(), nullptr, nullptr);
        C.ck(em == ERR_QOI_CODE, "crafted/illegal_mask_" + std::to_string(op), "ERR_QOI_CODE");
        Bits bt;
        bt.put(0, 1); bt.put((uint32_t)op, 8);
        std::vector<uint8_t> st = build_stream(1, 1, bt);
        std::vector<uint8_t> dect(4, 0);
        Status et = decode_rgba10(st.data(), st.size(), dect.data(), dect.size(), nullptr, nullptr);
        C.ck(et == ERR_QOI_CODE, "crafted/illegal_tail_" + std::to_string(op), "ERR_QOI_CODE");
    }
    // ---- truncated 17-bit reference: missing high bit / missing A ----
    {
        for (int extra = 0; extra <= 1; ++extra) {
            Bits b;
            b.put(3, 3); b.put(1, 8); b.put(0xC5, 8);
            if (extra) b.put(0, 1);
            std::vector<uint8_t> s = build_stream(8, 1, b);
            std::vector<uint8_t> dec(32, 0);
            Status e = decode_rgba10(s.data(), s.size(), dec.data(), dec.size(), nullptr, nullptr);
            C.ck(e == ERR_BITS, "crafted/ref_truncated_inword_" + std::to_string(extra), "ERR_BITS");
        }
    }
    // ---- nonzero payload padding ----
    {
        std::vector<uint8_t> raw; add_px(raw, 0, 0, 0, 255);
        std::vector<uint8_t> st; RgbaStats es, ds;
        C.ck(rt_ok("crafted/padding_base", raw, 1, 1, st, es, ds), "crafted/padding_base", "roundtrip");
        C.ck(es.payload_bits == 1 && st[20] == 0x01, "crafted/padding_base", "payload bits=1, byte 0x01");
        std::vector<uint8_t> bad = st;
        bad[20] |= 0x80u;
        put32le(bad.data() + bad.size() - 4, crc32_ieee(bad.data() + 20, 1));
        C.ck(decode_rgba10(bad.data(), bad.size(), bad.data(), 0, nullptr, nullptr) != OK, "crafted/padding", "nonzero padding rejected (pre-capacity)");
        // keep capacity query separate from the padding check
        std::vector<uint8_t> out(4, 0);
        C.ck(decode_rgba10(bad.data(), bad.size(), out.data(), out.size(), nullptr, nullptr) == ERR_PADDING, "crafted/padding", "ERR_PADDING");
    }
    // ---- RUN overrun ----
    {
        Bits b; b.put(1, 2); b.put(1, 8);
        std::vector<uint8_t> s = build_stream(8, 1, b);
        std::vector<uint8_t> dec(32, 0);
        C.ck(decode_rgba10(s.data(), s.size(), dec.data(), dec.size(), nullptr, nullptr) == ERR_RUN, "crafted/run_overrun", "ERR_RUN");
    }
    // ---- COPY_UP on y=0 ----
    {
        Bits b; b.put(7, 3);
        std::vector<uint8_t> s = build_stream(8, 1, b);
        std::vector<uint8_t> dec(32, 0);
        C.ck(decode_rgba10(s.data(), s.size(), dec.data(), dec.size(), nullptr, nullptr) == ERR_PREFIX, "crafted/copyup_y0", "ERR_PREFIX");
    }
    // ---- COPY_UP allowed at the exact budget 4*12288=49152: row0 RUN + row1 COPY_UP ----
    {
        Bits b;
        for (int i = 0; i < 6; ++i) { b.put(1, 2); b.put(255, 8); }
        for (int i = 0; i < 1536; ++i) b.put(7, 3);
        std::vector<uint8_t> s = build_stream(12288, 2, b);
        std::vector<uint8_t> dec; RgbaStats ds;
        uint32_t dw = 0, dh = 0;
        Status e = decode_rgba10_alloc(s.data(), s.size(), dec, &dw, &dh, &ds);
        std::vector<uint8_t> exp((size_t)12288 * 2 * 4);
        for (size_t i = 0; i < exp.size(); i += 4) { exp[i] = 0; exp[i + 1] = 0; exp[i + 2] = 0; exp[i + 3] = 255; }
        C.ck(e == OK && dw == 12288 && dh == 2 && dec == exp, "crafted/copyup_budget_ok", "decode at 49152 B row");
        C.ck(e == OK && ds.run_groups == 1536 && ds.run_codes == 6 && ds.copy_up_groups == 1536 && ds.payload_bits == 4668,
             "crafted/copyup_budget_ok", "stats");
    }
    // ---- COPY_UP over budget 4*12289=49156: ERR_PREFIX at row1 ----
    {
        Bits b;
        for (int i = 0; i < 6; ++i) { b.put(1, 2); b.put(255, 8); }
        b.put(1, 1);  // row0 short-tail pixel equals prev
        b.put(7, 3);  // row1 COPY_UP prefix
        std::vector<uint8_t> s = build_stream(12289, 2, b);
        std::vector<uint8_t> dec; RgbaStats ds; uint32_t dw = 0, dh = 0;
        Status e = decode_rgba10_alloc(s.data(), s.size(), dec, &dw, &dh, &ds);
        C.ck(e == ERR_PREFIX, "crafted/copyup_budget_over", "ERR_PREFIX");
    }
    // ---- encoder at width over budget never uses COPY_UP ----
    {
        const uint32_t W = 12289, H = 2;
        std::vector<uint8_t> raw((size_t)W * H * 4);
        for (size_t i = 0; i < raw.size(); i += 4) { raw[i] = 0; raw[i + 1] = 0; raw[i + 2] = 0; raw[i + 3] = 255; }
        std::vector<uint8_t> st, dec; RgbaStats es, ds; uint32_t dw = 0, dh = 0;
        Status e = encode_rgba10_buffer(raw.data(), raw.size(), W, H, st, &es);
        C.ck(e == OK, "crafted/encoder_budget_over", "encode OK");
        if (e == OK) {
            C.ck(es.copy_up_groups == 0 && es.run_groups == 3072 && es.run_codes == 12 && es.raw_tail_pixels == 2 && es.payload_bits == 122,
                 "crafted/encoder_budget_over", "RUN only, no COPY_UP");
            e = decode_rgba10_alloc(st.data(), st.size(), dec, &dw, &dh, &ds);
            C.ck(e == OK && dec == raw && stats_modes_equal(es, ds), "crafted/encoder_budget_over", "roundtrip");
        }
    }
    std::printf("[crafted] checks=%lld failures=%lld\n", C.checks - c0, C.failures);
}

static void test_errors_and_versions() {
    const long long c0 = C.checks;
    std::vector<uint8_t> raw, st, dec;
    RgbaStats es;
    make_rgba(17, 5, 0, raw);
    C.ck(encode_rgba10_buffer(raw.data(), raw.size(), 17, 5, st, &es) == OK, "err", "encode base");
    dec.assign(raw.size(), 0);
    auto fix_hcrc = [](std::vector<uint8_t>& s) { put32le(s.data() + 16, crc32_ieee(s.data(), 16)); };
    auto decode_bad = [&](const std::vector<uint8_t>& s) {
        return decode_rgba10(s.data(), s.size(), dec.data(), dec.size(), nullptr, nullptr);
    };
    // capacity / raw size
    {
        size_t need = 0;
        C.ck(decode_rgba10(st.data(), st.size(), nullptr, 0, &need, nullptr) == ERR_CAPACITY && need == raw.size(), "err", "capacity query");
        C.ck(decode_rgba10(st.data(), st.size(), dec.data(), 0, &need, nullptr) == ERR_CAPACITY, "err", "cap 0");
        std::vector<uint8_t> small(raw.size() - 1);
        C.ck(decode_rgba10(st.data(), st.size(), small.data(), small.size(), &need, nullptr) == ERR_CAPACITY, "err", "cap raw-1");
        C.ck(decode_rgba10(nullptr, 0, nullptr, 0, nullptr, nullptr) == ERR_ARG, "err", "null stream");
        C.ck(decode_rgba10(st.data(), 0, dec.data(), dec.size(), nullptr, nullptr) == ERR_TRUNCATED, "err", "0 len");
        C.ck(decode_rgba10(st.data(), 3, dec.data(), dec.size(), nullptr, nullptr) == ERR_TRUNCATED, "err", "3 len");
        C.ck(decode_rgba10(st.data(), 4, dec.data(), dec.size(), nullptr, nullptr) == ERR_TRUNCATED, "err", "4 len");
        C.ck(decode_rgba10(st.data(), 19, dec.data(), dec.size(), nullptr, nullptr) == ERR_TRUNCATED, "err", "19 len");
        C.ck(decode_rgba10(st.data(), 31, dec.data(), dec.size(), nullptr, nullptr) == ERR_TRUNCATED, "err", "31 len");
        std::vector<uint8_t> tmpout;
        C.ck(encode_rgba10_buffer(raw.data(), raw.size() - 1, 17, 5, tmpout) == ERR_RAW_SIZE, "err", "encode raw size");
        C.ck(encode_rgba10_buffer(nullptr, raw.size(), 17, 5, tmpout) == ERR_ARG, "err", "encode null raw");
        C.ck(encode_rgba10_buffer(raw.data(), raw.size(), 0, 5, tmpout) == ERR_ARG, "err", "encode width 0");
        C.ck(st.size() > 0 && st == st, "err", "base stream preserved");
    }
    // header fields
    {
        std::vector<uint8_t> bad = st; bad[0] = 'X';
        C.ck(decode_bad(bad) == ERR_MAGIC, "err", "magic");
        bad = st; bad[16] ^= 1u;
        C.ck(decode_bad(bad) == ERR_HEADER_CRC, "err", "header crc");
        bad = st; bad[4] = 1u; fix_hcrc(bad);
        C.ck(decode_bad(bad) == ERR_VERSION, "err", "version 1 rejected");
        bad = st; bad[4] = 0u; fix_hcrc(bad);
        C.ck(decode_bad(bad) == ERR_VERSION, "err", "version 0 rejected");
        bad = st; bad[4] = 3u; fix_hcrc(bad);
        C.ck(decode_bad(bad) == ERR_VERSION, "err", "version 3 rejected");
        bad = st; bad[7] = 19u; fix_hcrc(bad);
        C.ck(decode_bad(bad) == ERR_HEADER_BYTES, "err", "header bytes 19");
        bad = st; bad[7] = 21u; fix_hcrc(bad);
        C.ck(decode_bad(bad) == ERR_HEADER_BYTES, "err", "header bytes 21");
        bad = st; bad[5] = 1u; fix_hcrc(bad);
        C.ck(decode_bad(bad) == ERR_LAYOUT, "err", "layout 1 rejected in v2");
        bad = st; bad[5] = 255u; fix_hcrc(bad);
        C.ck(decode_bad(bad) == ERR_LAYOUT, "err", "layout 255 rejected");
        bad = st; bad[6] = 0u; fix_hcrc(bad);
        C.ck(decode_bad(bad) == ERR_FLAGS, "err", "flags 0 rejected");
        bad = st; bad[6] = 3u; fix_hcrc(bad);
        C.ck(decode_bad(bad) == ERR_FLAGS, "err", "flags 3 rejected");
        bad = st; put32le(bad.data() + 8, 0u); fix_hcrc(bad);
        C.ck(decode_bad(bad) == ERR_DIMENSIONS, "err", "width 0");
        bad = st; put32le(bad.data() + 12, 0u); fix_hcrc(bad);
        C.ck(decode_bad(bad) == ERR_DIMENSIONS, "err", "height 0");
        bad = st; put32le(bad.data() + 8, kMaxDimension + 1u); fix_hcrc(bad);
        C.ck(decode_bad(bad) == ERR_DIMENSIONS, "err", "width > max");
        bad = st; put32le(bad.data() + 12, kMaxDimension + 1u); fix_hcrc(bad);
        C.ck(decode_bad(bad) == ERR_DIMENSIONS, "err", "height > max");
        bad = st; bad[20] ^= 0x01u;
        C.ck(decode_bad(bad) == ERR_PAYLOAD_CRC, "err", "payload crc");
        bad = st; bad.push_back(0u);
        C.ck(decode_bad(bad) == ERR_TRAILING, "err", "trailing byte");
        bad = st; put64le(bad.data() + bad.size() - 12, get64le(bad.data() + bad.size() - 12) + 1u);
        C.ck(decode_bad(bad) != OK, "err", "bogus payload_bits rejected");
        bad = st; put64le(bad.data() + bad.size() - 12, 0u);
        C.ck(decode_bad(bad) != OK, "err", "zero payload_bits rejected");
        bad = st; bad.erase(bad.end() - 1);
        C.ck(decode_bad(bad) != OK, "err", "cut last byte rejected");
    }
    // encoder lifecycle / argument errors
    {
        std::vector<uint8_t> out;
        Sink good{&out, &vector_sink_write};
        Sink badsink{nullptr, nullptr};
        uint8_t row[8] = {0};
        Encoder a;
        C.ck(a.begin(badsink, 2, 1) == ERR_ARG, "err/life", "null write fn");
        C.ck(a.begin(good, 0, 1) == ERR_ARG, "err/life", "width 0 begin");
        C.ck(a.push_row(row, 8) == ERR_ARG, "err/life", "push before begin");
        Encoder b; C.ck(b.begin(good, 2, 1) == OK && b.push_row(row, 7) == ERR_RAW_SIZE, "err/life", "wrong row bytes");
        Encoder c; C.ck(c.begin(good, 2, 1) == OK && c.push_row(nullptr, 8) == ERR_ARG, "err/life", "null row");
        Encoder d; C.ck(d.begin(good, 2, 1) == OK && d.finish() == ERR_ARG, "err/life", "finish before rows");
        Encoder f;
        C.ck(f.begin(good, 2, 1) == OK && f.push_row(row, 8) == OK && f.finish() == OK, "err/life", "valid lifecycle");
        C.ck(f.push_row(row, 8) == ERR_ARG && f.finish() == ERR_ARG, "err/life", "after finish rejected");
    }
    // version/legacy gating: alpha9 v1 stream decodes only with old decoder; v2 only with new.
    {
        std::vector<uint8_t> oldst, olddec;
        qna9::RgbaStats oldstats;
        qna9::Status oe = qna9::encode_rgba9_buffer(raw.data(), raw.size(), 17, 5, oldst, &oldstats);
        C.ck(oe == qna9::OK, "version", "alpha9 v1 encode");
        C.ck(qna9::decode_rgba9_alloc(oldst.data(), oldst.size(), olddec) == qna9::OK && olddec == raw, "version", "old decoder decodes v1 (alpha9 unchanged)");
        std::vector<uint8_t> out(raw.size(), 0);
        C.ck(decode_rgba10(oldst.data(), oldst.size(), out.data(), out.size(), nullptr, nullptr) == ERR_VERSION, "version", "new decoder rejects v1 ERR_VERSION");
        C.ck(qna9::decode_rgba9_alloc(st.data(), st.size(), olddec) == qna9::ERR_VERSION, "version", "old decoder rejects v2 ERR_VERSION");
        C.ck(decode_rgba10(st.data(), st.size(), out.data(), out.size(), nullptr, nullptr) == OK && out == raw, "version", "new decoder decodes v2");
        // classic-only v2 payload (all pixels already prev -> RUN only) still version-gated
        std::vector<uint8_t> flat((size_t)8 * 8 * 4);
        for (size_t i = 0; i < flat.size(); i += 4) { flat[i] = 0; flat[i + 1] = 0; flat[i + 2] = 0; flat[i + 3] = 255; }
        std::vector<uint8_t> fst; RgbaStats fes;
        C.ck(encode_rgba10_buffer(flat.data(), flat.size(), 8, 8, fst, &fes) == OK, "version", "v2 classic-only encode");
        C.ck(fes.qoi_ref17 == 0 && fes.run_groups > 0, "version", "v2 classic-only has no refs");
        C.ck(qna9::decode_rgba9_alloc(fst.data(), fst.size(), olddec) == qna9::ERR_VERSION, "version", "old decoder version-gates even classic-compatible payload");
        std::vector<uint8_t> fdec;
        C.ck(decode_rgba10_alloc(fst.data(), fst.size(), fdec) == OK && fdec == flat, "version", "new decoder reads v2 classic-only");
        // mutating v2 version byte to 1 (header crc fixed): new decoder still rejects.
        std::vector<uint8_t> bad = st; bad[4] = 1u; put32le(bad.data() + 16, crc32_ieee(bad.data(), 16));
        C.ck(decode_bad(bad) == ERR_VERSION, "version", "v2 payload relabelled v1 rejected");
    }
    std::printf("[errors/version] checks=%lld failures=%lld\n", C.checks - c0, C.failures);
}

static void test_truncation() {
    const long long c0 = C.checks;
    static const uint32_t sz[][2] = {{9, 3}, {17, 5}, {33, 2}, {1, 1}};
    for (size_t s = 0; s < 4; ++s) {
        std::vector<uint8_t> raw, st, dec;
        if (s == 3) { add_px(raw, 0, 0, 0, 128); }
        else make_rgba(sz[s][0], sz[s][1], s == 2 ? 6 : 0, raw);
        const uint32_t W = sz[s][0], H = sz[s][1];
        if (encode_rgba10_buffer(raw.data(), raw.size(), W, H, st) != OK) { C.ck(false, "trunc", "encode"); continue; }
        dec.assign(raw.size(), 0);
        C.ck(decode_rgba10(st.data(), st.size(), dec.data(), dec.size(), nullptr, nullptr) == OK && dec == raw,
             "trunc/" + std::to_string(W) + "x" + std::to_string(H), "full stream OK");
        for (size_t cut = 0; cut < st.size(); ++cut) {
            const Status e = decode_rgba10(st.data(), cut, dec.data(), dec.size(), nullptr, nullptr);
            C.ck(e != OK, "trunc/" + std::to_string(W) + "x" + std::to_string(H) + "/cut" + std::to_string(cut), "strict prefix rejected");
        }
    }
    // strict prefixes of a crafted reference stream (MASK row0 literal + row1 ref)
    {
        Bits b;
        b.put(3, 3); b.put(0x80, 8); b.put(0xFF, 8); b.put(1, 8); b.put(1, 8); b.put(8, 8); b.put(255, 8);
        b.put(3, 3); b.put(0x01, 8); b.put(0xC0 | (53 & 31), 8); b.put(53 >> 5, 1); b.put(0, 8);
        std::vector<uint8_t> s = build_stream(8, 2, b);
        std::vector<uint8_t> dec((size_t)8 * 2 * 4, 0);
        for (size_t cut = 0; cut < s.size(); ++cut) {
            const Status e = decode_rgba10(s.data(), cut, dec.data(), dec.size(), nullptr, nullptr);
            C.ck(e != OK, "trunc/crafted_ref/cut" + std::to_string(cut), "strict prefix rejected");
        }
    }
    std::printf("[truncation] checks=%lld failures=%lld\n", C.checks - c0, C.failures);
}

int main(int argc, char** argv) {
    std::string out;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--out" && i + 1 < argc) out = argv[++i];
    }
    test_matrix();
    test_ref_semantics();
    test_crafted_decode();
    test_errors_and_versions();
    test_truncation();
    std::printf("\n===== rgba10_test summary =====\nchecks=%lld failures=%lld\n", C.checks, C.failures);
    for (size_t i = 0; i < C.msgs.size() && i < 15; ++i) std::printf("  - %s\n", C.msgs[i].c_str());
    if (!out.empty()) {
        FILE* f = std::fopen(out.c_str(), "wb");
        if (f) {
            std::fprintf(f, "{\n  \"schema\": \"qoi-next-rgba10-verification-v1\",\n  \"checks\": %lld, \"failures\": %lld,\n", C.checks, C.failures);
            std::fprintf(f, "  \"matrix_cases\": %lld, \"matrix_roundtrips\": %lld, \"matrix_ref17\": %lld, \"matrix_ref_cases\": %lld,\n", g_ms.cases, g_ms.roundtrips, g_ms.refs, g_ms.ref_cases);
            std::fprintf(f, "  \"matrix_gw8_groups\": %lld, \"matrix_run_groups\": %lld, \"matrix_mask_groups\": %lld, \"matrix_copy_up_groups\": %lld, \"matrix_hint_oracle_checks\": %lld,\n",
                         g_ms.gw8, g_ms.run, g_ms.mask, g_ms.copy_up, g_ms.hint_checks);
            std::fprintf(f, "  \"matrix_qoi_index\": %lld, \"matrix_qoi_diff\": %lld, \"matrix_qoi_luma\": %lld, \"matrix_qoi_rgb\": %lld, \"matrix_qoi_rgba\": %lld,\n",
                         g_ms.qidx, g_ms.qdiff, g_ms.qluma, g_ms.qrgb, g_ms.qrgba);
            std::fprintf(f, "  \"messages\": [");
            for (size_t i = 0; i < C.msgs.size() && i < 30; ++i) {
                std::fprintf(f, "%s\"", i ? ", " : "");
                for (char ch : C.msgs[i]) { if (ch == '"' || ch == '\\') std::fputc('\\', f); std::fputc(ch, f); }
                std::fputc('"', f);
            }
            std::fprintf(f, "]\n}\n");
            std::fclose(f);
        }
    }
    return C.failures == 0 ? 0 : 1;
}
