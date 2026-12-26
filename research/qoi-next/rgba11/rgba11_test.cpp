// rgba11_test.cpp - self-tests for QNC2 RGBA11 second-table profiles.
// Covers bit-exact roundtrips, conflicts, transparency, all table slots, all
// state paths (GW8/COPY_UP/RUN/MASK/INDEX/REF17/INDEX2/tail), COPY_UP budget,
// crafted malformed streams, old-profile/new-profile and old-decoder boundaries.
#include "qn_rgba11.hpp"
#include "../container10/qnc2.hpp"
#include "../rgba10/qn_rgba10_buffers.hpp"
#define QOI_NEXT_IMPLEMENTATION
#include "../c99ref10/qoi_next.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

using namespace qnc2rgba11;

static int g_checks = 0;
static int g_fail = 0;
static void report_fail(int line, const char* text) {
    ++g_fail;
    std::cerr << "FAIL line " << line << ": " << text << "\n";
}
#define CHECK(cond) do { ++g_checks; if (!(cond)) report_fail(__LINE__, #cond); } while (0)

static uint64_t g_rng = 0x9E3779B97F4A7C15ull;
static uint32_t rng32() {
    g_rng ^= g_rng << 13; g_rng ^= g_rng >> 7; g_rng ^= g_rng << 17;
    return (uint32_t)(g_rng >> 16);
}
static uint32_t pack_bytes(const uint8_t* p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

static std::vector<uint8_t> make_random_raw(uint32_t w, uint32_t h, int palette, bool repeat_rows) {
    std::vector<uint8_t> raw((size_t)w * h * 4u);
    std::vector<uint32_t> pal;
    if (palette > 0) {
        for (int i = 0; i < palette; ++i) pal.push_back(rng32());
    }
    for (uint32_t y = 0; y < h; ++y) {
        if (repeat_rows && y > 0u && (y & 1u) == 1u) {
            std::memcpy(raw.data() + (size_t)y * w * 4u, raw.data() + (size_t)(y - 1u) * w * 4u, (size_t)w * 4u);
            continue;
        }
        for (uint32_t x = 0; x < w; ++x) {
            const uint32_t v = (palette > 0) ? pal[rng32() % (uint32_t)palette] : rng32();
            uint8_t* p = raw.data() + ((size_t)y * w + x) * 4u;
            p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16);
            p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v;
        }
    }
    return raw;
}

static int uleb_len(uint32_t v) { return v < 128u ? 1 : (v < 16384u ? 2 : 3); }

static bool check_stream_layout(const std::vector<uint8_t>& raw, uint32_t w, uint32_t h,
                                Profile profile, const std::vector<uint8_t>& stream,
                                const Stats& es, const Stats& ds, const Stats& da) {
    CHECK(stream.size() >= 9u);
    if (stream.size() < 9u) return false;
    CHECK(std::memcmp(stream.data(), "QNC2", 4u) == 0);
    CHECK(stream[4] == flags_for_profile(profile));
    size_t off = 5u, used = 0;
    uint32_t ww = 0, hh = 0;
    Status su = readUleb(stream.data() + off, stream.size() - off, kMaxDim, ww, used);
    CHECK(su == OK && ww == w);
    off += used;
    su = readUleb(stream.data() + off, stream.size() - off, kMaxDim, hh, used);
    CHECK(su == OK && hh == h);
    off += used;
    CHECK(off == es.header_bytes);
    CHECK(es.header_bytes == (uint32_t)(5 + uleb_len(w) + uleb_len(h)));
    CHECK(es.total_bytes == stream.size());
    CHECK(es.payload_bytes == (uint64_t)stream.size() - es.header_bytes - 4u);
    CHECK(es.payload_bits == es.gw8_bits + es.run_bits + es.mask_bits + es.copy_up_bits + es.tail_bits);
    CHECK(es.payload_bytes == (es.payload_bits + 7u) / 8u);
    CHECK(es.pad_bits == es.payload_bytes * 8u - es.payload_bits);
    CHECK(es.pad_bits < 8u);
    CHECK(ds.payload_bits == es.payload_bits && ds.payload_bytes == es.payload_bytes);
    CHECK(ds.pad_bits == es.pad_bits && ds.total_bytes == es.total_bytes && ds.header_bytes == es.header_bytes);
    CHECK(da.payload_bits == es.payload_bits && da.payload_bytes == es.payload_bytes);
    CHECK(stats_modes_equal(es, ds));
    CHECK(stats_modes_equal(es, da));
    CHECK(stream.size() <= (size_t)encode_bound_rgba11(w, h));
    const size_t payload_len = (size_t)(es.payload_bytes);
    if (es.pad_bits != 0u) {
        const uint8_t last = stream[es.header_bytes + payload_len - 1u];
        CHECK((uint8_t)(last >> (es.payload_bits & 7u)) == 0u);
    }
    const uint32_t crc = crc32_ieee(stream.data(), stream.size() - 4u);
    CHECK(crc == get32le(stream.data() + stream.size() - 4u));
    return true;
}

static bool roundtrip_case(const std::vector<uint8_t>& raw, uint32_t w, uint32_t h, Profile p,
                           Stats* stats_out = nullptr) {
    std::vector<uint8_t> stream, dec, deca;
    Stats es, ds, da;
    Status s = encode_rgba11(raw.data(), raw.size(), w, h, p, stream, &es);
    CHECK(s == OK);
    if (s != OK) return false;
    s = decode_rgba11_alloc(stream.data(), stream.size(), dec, nullptr, nullptr, p, &ds);
    CHECK(s == OK);
    if (s == OK) CHECK(dec == raw);
    s = decode_rgba11_alloc(stream.data(), stream.size(), deca, nullptr, nullptr, PROFILE_AUTO, &da);
    CHECK(s == OK);
    if (s == OK) CHECK(deca == raw);
    check_stream_layout(raw, w, h, p, stream, es, ds, da);
    if (p == PROFILE_BASELINE) CHECK(es.qoi_index2 == 0u);
    if (stats_out) *stats_out = es;
    return true;
}

struct TBW {
    std::vector<uint8_t> bytes;
    uint64_t acc = 0;
    int nbits = 0;
    void put(uint32_t v, int n) {
        if (n <= 0) return;
        const uint64_t mask = n >= 32 ? 0xFFFFFFFFull : ((1ull << n) - 1ull);
        acc |= ((uint64_t)v & mask) << nbits;
        nbits += n;
        while (nbits >= 8) { bytes.push_back((uint8_t)(acc & 255u)); acc >>= 8; nbits -= 8; }
    }
    void flush() { if (nbits > 0) { bytes.push_back((uint8_t)(acc & 255u)); acc = 0; nbits = 0; } }
};

static std::vector<uint8_t> make_stream(uint8_t flags, uint32_t w, uint32_t h, const std::vector<uint8_t>& payload) {
    std::vector<uint8_t> s;
    s.insert(s.end(), kMagic, kMagic + 4);
    s.push_back(flags);
    appendUleb(s, w); appendUleb(s, h);
    s.insert(s.end(), payload.begin(), payload.end());
    const uint32_t crc = crc32_ieee(s.data(), s.size());
    uint8_t tail[4]; put32le(tail, crc);
    s.insert(s.end(), tail, tail + 4);
    return s;
}
static void recompute_crc(std::vector<uint8_t>& s) {
    const uint32_t crc = crc32_ieee(s.data(), s.size() - 4u);
    put32le(s.data() + s.size() - 4u, crc);
}
static Status decode_status(const std::vector<uint8_t>& stream, Profile expect = PROFILE_AUTO,
                            std::vector<uint8_t>* raw_out = nullptr, Stats* stats_out = nullptr) {
    std::vector<uint8_t> raw(64u);
    size_t raw_len = 0;
    Status s = decode_rgba11(stream.data(), stream.size(), raw.data(), raw.size(), &raw_len, expect, stats_out);
    if (s == ERR_CAPACITY) {
        raw.assign(raw_len, 0u);
        s = decode_rgba11(stream.data(), stream.size(), raw.data(), raw.size(), &raw_len, expect, stats_out);
    }
    if (raw_out) raw_out->assign(raw.begin(), raw.begin() + (s == OK ? raw_len : 0u));
    return s;
}

// ----------------------------------------------------------------------------
static void test_constants_and_hash() {
    CHECK(index_bits_for_flags(0x04u) == 0);
    CHECK(index_bits_for_flags(0x1Cu) == 6);
    CHECK(index_bits_for_flags(0x24u) == 8);
    CHECK(index_bits_for_flags(0x2Cu) == 10);
    CHECK(index_bits_for_flags(0x14u) < 0 && index_bits_for_flags(0x34u) < 0);
    CHECK(flags_for_profile(PROFILE_BASELINE) == 0x04u);
    CHECK(flags_for_profile(PROFILE_B6) == 0x1Cu);
    CHECK(flags_for_profile(PROFILE_B8) == 0x24u);
    CHECK(flags_for_profile(PROFILE_B10) == 0x2Cu);
    CHECK(index_bits_for_profile(PROFILE_AUTO) < 0);
    for (int b : {6, 8, 10}) {
        CHECK(bucket_b(0u, b) == 0u);
        for (uint32_t i = 0; i < 2000u; ++i) {
            const uint32_t v = i == 0u ? 0u : rng32();
            const uint32_t expect = (uint32_t)(((uint64_t)v * 2654435761ull) & 0xFFFFFFFFull) >> (32 - b);
            CHECK(bucket_b(v, b) == expect);
            CHECK(bucket_b(v, b) < (1u << b));
        }
    }
    for (int i = 0; i < 2000; ++i) {
        const uint32_t v = rng32();
        const uint32_t k10 = bucket_b(v, 10);
        CHECK((k10 >> 4) == bucket_b(v, 6));
        CHECK((k10 >> 2) == bucket_b(v, 8));
    }
    CHECK(qoi_slot(0u) == 0 && qoi_slot(pack_rgba(1, 2, 3, 4)) == ((3 + 10 + 21 + 44) & 63));
    uint32_t dummy = 1;
    std::vector<uint8_t> out;
    CHECK(encode_rgba11((const uint8_t*)&dummy, 0u, 1u, 1u, PROFILE_AUTO, out) == ERR_ARG);
}

static void test_roundtrip_matrix() {
    const Profile profiles[4] = {PROFILE_BASELINE, PROFILE_B6, PROFILE_B8, PROFILE_B10};
    const uint32_t widths[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 15, 16, 17, 23, 24, 31, 32, 33, 64, 100};
    for (Profile p : profiles) {
        for (uint32_t w : widths) {
            for (uint32_t h : {1u, 2u, 3u}) {
                for (int mode = 0; mode < 4; ++mode) {
                    const int palette = mode == 0 ? 0 : (mode == 1 ? 8 : (mode == 2 ? 64 : 256));
                    const bool repeat_rows = (mode == 3);
                    std::vector<uint8_t> raw = make_random_raw(w, h, palette, repeat_rows);
                    roundtrip_case(raw, w, h, p);
                    if (g_fail > 10) return;
                }
            }
        }
    }
    // Determinism.
    std::vector<uint8_t> raw = make_random_raw(37, 5, 16, false);
    for (Profile p : profiles) {
        std::vector<uint8_t> a, b;
        Stats sa, sb;
        CHECK(encode_rgba11(raw.data(), raw.size(), 37, 5, p, a, &sa) == OK);
        CHECK(encode_rgba11(raw.data(), raw.size(), 37, 5, p, b, &sb) == OK);
        CHECK(a == b);
        CHECK(sa.total_bytes == sb.total_bytes && sa.qoi_index2 == sb.qoi_index2);
    }
}

static void test_transparency_and_two_table_pick() {
    const int bs[3] = {6, 8, 10};
    const Profile ps[3] = {PROFILE_B6, PROFILE_B8, PROFILE_B10};
    // Same RGB, different A: [v=(0,0,0,1), w=(0,0,0,65), v]. REF17 v is first,
    // w overwrites the old slot, the second v is shorter as a second-table INDEX2.
    const uint8_t same_rgb_a[] = {0,0,0,1, 0,0,0,65, 0,0,0,1};
    for (int i = 0; i < 3; ++i) {
        std::vector<uint8_t> raw(same_rgb_a, same_rgb_a + sizeof(same_rgb_a));
        Stats es;
        CHECK(roundtrip_case(raw, 3, 1, ps[i], &es));
        CHECK(es.qoi_ref17 >= 2u);
        CHECK(es.qoi_index2 >= 1u);
        roundtrip_case(raw, 3, 1, PROFILE_BASELINE);
    }
    // Transparent pixels keep hidden RGB; all alpha values survive exactly.
    {
        std::vector<uint8_t> raw;
        const uint8_t pix[][4] = {{10,20,30,0},{10,20,30,255},{10,20,30,0},{10,20,30,128},{0,0,0,0},{1,2,3,0},{1,2,3,1}};
        for (auto& q : pix) for (int k = 0; k < 4; ++k) raw.push_back(q[k]);
        for (Profile p : {PROFILE_BASELINE, PROFILE_B6, PROFILE_B8, PROFILE_B10})
            roundtrip_case(raw, 7, 1, p);
    }
    {
        std::vector<uint8_t> raw((size_t)256 * 4u);
        for (int a = 0; a < 256; ++a) {
            raw[(size_t)a * 4u + 0] = 17u; raw[(size_t)a * 4u + 1] = 34u;
            raw[(size_t)a * 4u + 2] = 51u; raw[(size_t)a * 4u + 3] = (uint8_t)a;
        }
        for (Profile p : {PROFILE_BASELINE, PROFILE_B6, PROFILE_B8, PROFILE_B10})
            roundtrip_case(raw, 256, 1, p);
    }
    // Pure picking tests on fabricated pre-pixel states.
    for (int i = 0; i < 3; ++i) {
        const int b = bs[i];
        uint32_t color[64] = {0};
        uint8_t hint[64] = {0};
        uint32_t table[1024] = {0};
        Pick pk;
        const uint32_t v = pack_rgba(10, 20, 30, 40);
        // (a) Old color slot and t2 both hold v: old INDEX (8) wins.
        color[qoi_slot(v)] = v; table[bucket_b(v, b)] = v;
        pick_qoi_rgba11(10,20,30,40, 0x11223344u, color, hint, table, b, true, &pk);
        CHECK(pk.kind == QK_INDEX && pk.bits == 8u);
        // pick must not mutate state.
        CHECK(color[qoi_slot(v)] == v && table[bucket_b(v, b)] == v && hint[0] == 0);
        std::memset(color, 0, sizeof(color));
        // (b) DIFF 8 with t2 hit: DIFF still wins.
        { const uint32_t prev = pack_rgba(10,20,30,40); const uint32_t vv = pack_rgba(11,21,31,40);
          table[bucket_b(vv, b)] = vv;
          pick_qoi_rgba11(11,21,31,40, prev, color, hint, table, b, true, &pk);
          CHECK(pk.kind == QK_DIFF && pk.bits == 8u);
          std::memset(table, 0, sizeof(table)); }
        // (c) LUMA 16 with t2 hit: INDEX2 wins.
        { const uint32_t prev = pack_rgba(10,20,30,40); const uint32_t vv = pack_rgba(12,24,36,40);
          pick_qoi_rgba11(12,24,36,40, prev, color, hint, table, b, true, &pk);
          CHECK(pk.kind == QK_LUMA && pk.bits == 16u);
          table[bucket_b(vv, b)] = vv;
          pick_qoi_rgba11(12,24,36,40, prev, color, hint, table, b, true, &pk);
          CHECK(pk.kind == QK_INDEX2 && pk.bits == (uint32_t)(4 + b));
          CHECK(pk.index2 == bucket_b(vv, b));
          std::memset(table, 0, sizeof(table)); }
        // (d) RGB 32 and RGBA 40 with t2 hit: INDEX2 wins.
        { const uint32_t prev = pack_rgba(10,20,30,40); const uint32_t vrgb = pack_rgba(200,100,50,40);
          const uint32_t vrgba = pack_rgba(200,100,50,80);
          pick_qoi_rgba11(200,100,50,40, prev, color, hint, table, b, true, &pk);
          CHECK(pk.kind == QK_RGB && pk.bits == 32u);
          table[bucket_b(vrgb, b)] = vrgb;
          pick_qoi_rgba11(200,100,50,40, prev, color, hint, table, b, true, &pk);
          CHECK(pk.kind == QK_INDEX2 && pk.bits == (uint32_t)(4 + b));
          std::memset(table, 0, sizeof(table));
          pick_qoi_rgba11(200,100,50,80, prev, color, hint, table, b, true, &pk);
          CHECK(pk.kind == QK_RGBA && pk.bits == 40u);
          table[bucket_b(vrgba, b)] = vrgba;
          pick_qoi_rgba11(200,100,50,80, prev, color, hint, table, b, true, &pk);
          CHECK(pk.kind == QK_INDEX2 && pk.bits == (uint32_t)(4 + b));
          // allow_ref17=false (ablation policy) must not produce QK_REF.
          pick_qoi_rgba11(200,100,50,80, prev, color, hint, table, b, false, &pk);
          CHECK(pk.kind == QK_INDEX2);
          std::memset(table, 0, sizeof(table)); }
        // (e) REF17 17 with t2 hit: INDEX2 wins; without t2 REF17 stays.
        { const uint32_t prev = pack_rgba(10,20,30,40); const uint32_t vv = pack_rgba(10,20,30,80);
          const int key = rgb_key(10,20,30); hint[key] = 5;
          color[5] = pack_rgba(10,20,30,17);
          // ensure old QOI slot of vv is not accidentally vv
          CHECK(color[qoi_slot(vv)] != vv);
          pick_qoi_rgba11(10,20,30,80, prev, color, hint, table, b, true, &pk);
          CHECK(pk.kind == QK_REF && pk.bits == 17u && pk.ref_slot == 5 && pk.ref_a == 80);
          pick_qoi_rgba11(10,20,30,80, prev, color, hint, table, b, false, &pk);
          CHECK(pk.kind == QK_RGBA && pk.bits == 40u);
          table[bucket_b(vv, b)] = vv;
          pick_qoi_rgba11(10,20,30,80, prev, color, hint, table, b, true, &pk);
          CHECK(pk.kind == QK_INDEX2 && pk.bits == (uint32_t)(4 + b));
          // Same RGB but wrong A in t2 is not a hit: must fall back to REF17.
          table[bucket_b(vv, b)] = pack_rgba(10,20,30,81);
          pick_qoi_rgba11(10,20,30,80, prev, color, hint, table, b, true, &pk);
          CHECK(pk.kind == QK_REF && pk.bits == 17u);
          hint[key] = 0; color[5] = 0; std::memset(table, 0, sizeof(table)); }
    }
}

// Build a small image from explicit RGBA values and check its roundtrip.
static std::vector<uint8_t> from_values(const std::vector<uint32_t>& vals) {
    std::vector<uint8_t> raw;
    for (uint32_t v : vals) { raw.push_back((uint8_t)(v >> 24)); raw.push_back((uint8_t)(v >> 16)); raw.push_back((uint8_t)(v >> 8)); raw.push_back((uint8_t)v); }
    return raw;
}

static void test_mode_state_updates() {
    const uint32_t v = pack_rgba(8, 8, 8, 255);   // old slot 45; buckets 42/170/682
    const uint32_t w = pack_rgba(15, 0, 0, 0);   // old slot 45; buckets 23/95/380
    const uint32_t z = pack_rgba(1, 2, 3, 255);   // old slot 23; buckets 57/228/912
    const uint32_t us[3] = {pack_rgba(0,0,40,0), pack_rgba(0,5,100,1), pack_rgba(0,5,160,1)};
    const int bs[3] = {6, 8, 10};
    const Profile ps[3] = {PROFILE_B6, PROFILE_B8, PROFILE_B10};
    for (int i = 0; i < 3; ++i) {
        const int b = bs[i]; const Profile p = ps[i]; const uint32_t u = us[i];
        CHECK(bucket_b(v,b) != bucket_b(w,b) && bucket_b(v,b) != bucket_b(z,b));
        CHECK(qoi_slot(u) != qoi_slot(v));
        // 1) GW8 group introduces v; w overwrites old slot; v is then INDEX2.
        {
            std::vector<uint32_t> vals;
            for (int k = 1; k <= 8; ++k) vals.push_back(pack_rgba((uint8_t)k,(uint8_t)k,(uint8_t)k,255));
            for (int k = 0; k < 8; ++k) vals.push_back(w);
            for (int k = 0; k < 8; ++k) vals.push_back(v);
            std::vector<uint8_t> raw = from_values(vals);
            Stats es;
            CHECK(roundtrip_case(raw, 24, 1, p, &es));
            CHECK(es.gw8_groups >= 1u);
            CHECK(es.qoi_index2 >= 1u);
            Stats eb; roundtrip_case(raw, 24, 1, PROFILE_BASELINE, &eb); CHECK(eb.qoi_index2 == 0);
        }
        // 2) old INDEX word must update t2: [v,u,v,w,v] with bucket(u)==bucket(v).
        {
            std::vector<uint32_t> vals = {v, u, v, w, v};
            std::vector<uint8_t> raw = from_values(vals);
            Stats es;
            CHECK(roundtrip_case(raw, 5, 1, p, &es));
            CHECK(es.qoi_index >= 1u);
            CHECK(es.qoi_index2 >= 1u);
            Stats eb; roundtrip_case(raw, 5, 1, PROFILE_BASELINE, &eb); CHECK(eb.qoi_index >= 1u && eb.qoi_index2 == 0u);
        }
        // 3) COPY_UP (row1 group0) must restore t2 after row0 overwrote it.
        {
            const int W = 32;
            std::vector<uint32_t> vals;
            for (int k = 0; k < 8; ++k) vals.push_back(v);   // row0 G0
            for (int k = 0; k < 8; ++k) vals.push_back(u);   // row0 G1 t2[bucket(v)]=u
            for (int k = 0; k < 8; ++k) vals.push_back(w);   // row0 G2 old slot(v)=w
            for (int k = 0; k < 8; ++k) vals.push_back(z);   // row0 G3
            for (int k = 0; k < 8; ++k) vals.push_back(v);   // row1 G0 COPY_UP -> t2[v]=v, color=v
            for (int k = 0; k < 8; ++k) vals.push_back(w);   // row1 G1 old slot=w, bucket(w)!=bucket(v)
            for (int k = 0; k < 8; ++k) vals.push_back(v);   // row1 G2 INDEX2
            for (int k = 0; k < 8; ++k) vals.push_back(z);   // row1 G3 COPY_UP
            std::vector<uint8_t> raw = from_values(vals);
            Stats es;
            CHECK(roundtrip_case(raw, W, 2, p, &es));
            CHECK(es.copy_up_groups >= 1u);
            CHECK(es.qoi_index2 >= 1u);
        }
        // 4) short-tail first appearance of v must write t2; next row uses INDEX2.
        {
            const int W = 9;
            const uint32_t p0 = pack_rgba(1, 2, 3, 255);
            std::vector<uint32_t> vals;
            for (int k = 0; k < 8; ++k) vals.push_back(p0);
            vals.push_back(v);                              // row0 tail first v
            for (int k = 0; k < 8; ++k) vals.push_back(w);   // row1 full group overwrites old slot
            vals.push_back(v);                              // row1 tail INDEX2
            std::vector<uint8_t> raw = from_values(vals);
            Stats es;
            CHECK(roundtrip_case(raw, W, 2, p, &es));
            CHECK(es.qoi_index2 >= 1u);
            CHECK(es.raw_tail_pixels == 2u);
        }
        // 5) REF17 must write t2: [0,0,0,1],[0,0,0,65],[0,0,0,1].
        {
            std::vector<uint32_t> vals = {pack_rgba(0,0,0,1), pack_rgba(0,0,0,65), pack_rgba(0,0,0,1)};
            std::vector<uint8_t> raw = from_values(vals);
            Stats es;
            CHECK(roundtrip_case(raw, 3, 1, p, &es));
            CHECK(es.qoi_ref17 >= 2u);
            CHECK(es.qoi_index2 >= 1u);
        }
        // 6) RUN leaves all state untouched: an all-prev image creates RUN/tail
        //    bits and the encoder's second table stays zero.
        {
            std::vector<uint8_t> raw((size_t)32u * 4u);
            for (size_t k = 0; k < 32u; ++k) { raw[k*4+3] = 255u; }
            Encoder enc;
            CHECK(enc.begin(p, 32, 1) == OK);
            CHECK(enc.push_row(raw.data(), raw.size()) == OK);
            CHECK(enc.finish() == OK);
            CHECK(enc.stats().run_groups == 4u && enc.stats().changed_pixels == 0u);
            bool zero = true;
            for (int k = 0; k < (1 << b); ++k) if (enc.second_table_state()[k] != 0u) zero = false;
            CHECK(zero);
            roundtrip_case(raw, 32, 1, p);
        }
    }
}

static void test_full_tables() {
    for (int b : {6, 8, 10}) {
        const Profile p = b == 6 ? PROFILE_B6 : (b == 8 ? PROFILE_B8 : PROFILE_B10);
        const int n = 1 << b;
        std::vector<uint32_t> pal((size_t)n, 0u);
        std::vector<uint8_t> seen((size_t)n, 0u);
        int found = 0;
        for (uint64_t c = 0; c < 4000000ull && found < n; ++c) {
            const uint32_t v = (1u << 24) | (uint32_t)c;
            const uint32_t idx = bucket_b(v, b);
            if (!seen[idx]) { seen[idx] = 1u; pal[idx] = v; ++found; }
        }
        CHECK(found == n);
        std::vector<uint8_t> raw = from_values(pal);
        // Second row is a rotation, not a copy, so new INDEX2 words must appear.
        for (int k = 0; k < n; ++k) {
            const uint32_t v = pal[(size_t)(k + 17) % (size_t)n];
            raw.push_back((uint8_t)(v >> 24)); raw.push_back((uint8_t)(v >> 16));
            raw.push_back((uint8_t)(v >> 8)); raw.push_back((uint8_t)v);
        }
        Encoder enc;
        CHECK(enc.begin(p, (uint32_t)n, 2) == OK);
        CHECK(enc.push_row(raw.data(), (size_t)n * 4u) == OK);
        bool full = true;
        for (int k = 0; k < n; ++k) {
            const uint32_t tv = enc.second_table_state()[k];
            if (tv == 0u || bucket_b(tv, b) != (uint32_t)k) full = false;
        }
        CHECK(full);
        CHECK(enc.push_row(raw.data() + (size_t)n * 4u, (size_t)n * 4u) == OK);
        CHECK(enc.finish() == OK);
        Stats es = enc.stats();
        CHECK(es.qoi_index2 > 0u);
        std::vector<uint8_t> stream = enc.stream();
        // W only in {64,256,1024}: ULEB is 1/2/2 bytes.
        const uint32_t w = (uint32_t)n, h = 2u;
        std::vector<uint8_t> dec, deca; Stats ds, da;
        CHECK(decode_rgba11_alloc(stream.data(), stream.size(), dec, nullptr, nullptr, p, &ds) == OK);
        CHECK(dec == raw);
        CHECK(decode_rgba11_alloc(stream.data(), stream.size(), deca, nullptr, nullptr, PROFILE_AUTO, &da) == OK);
        CHECK(deca == raw);
        check_stream_layout(raw, w, h, p, stream, es, ds, da);
    }
}

static void test_copy_up_threshold() {
    for (Profile p : {PROFILE_BASELINE, PROFILE_B6, PROFILE_B8, PROFILE_B10}) {
        for (uint32_t w : {12288u, 12289u}) {
            const uint32_t h = 2u;
            std::vector<uint8_t> row((size_t)w * 4u);
            for (uint32_t x = 0; x < w; ++x) {
                row[(size_t)x*4+0] = (uint8_t)((x * 37u + 11u) & 255u);
                row[(size_t)x*4+1] = (uint8_t)((x * 17u + 3u) & 255u);
                row[(size_t)x*4+2] = (uint8_t)((x * 23u + 7u) & 255u);
                row[(size_t)x*4+3] = 255u;
            }
            std::vector<uint8_t> raw((size_t)w * h * 4u);
            std::memcpy(raw.data(), row.data(), row.size());
            std::memcpy(raw.data() + row.size(), row.data(), row.size());
            Stats es;
            CHECK(roundtrip_case(raw, w, h, p, &es));
            if (w == 12288u) CHECK(es.copy_up_groups == (uint64_t)(w / 8u));
            else CHECK(es.copy_up_groups == 0u);
        }
    }
}

static void test_malformed_and_boundaries() {
    const Profile profiles[4] = {PROFILE_BASELINE, PROFILE_B6, PROFILE_B8, PROFILE_B10};
    // --- Valid zero-initialised index 0 / v=0 reference in each new profile.
    for (Profile p : {PROFILE_B6, PROFILE_B8, PROFILE_B10}) {
        const int b = index_bits_for_profile(p);
        TBW bw; bw.put(0u, 1); bw.put(0xE0u, 8); bw.put(0u, b - 4); bw.flush();
        std::vector<uint8_t> s = make_stream(flags_for_profile(p), 1, 1, bw.bytes);
        std::vector<uint8_t> out; Stats ds;
        CHECK(decode_status(s, p, &out, &ds) == OK);
        CHECK(out.size() == 4u && out[0] == 0 && out[1] == 0 && out[2] == 0 && out[3] == 0);
        CHECK(ds.qoi_index2 == 1u && ds.changed_pixels == 1u);
        CHECK(decode_status(s, PROFILE_AUTO) == OK);
        // --- invalid unwritten non-zero slot: idx=1 and idx=2^b-1.
        for (int which = 0; which < 2; ++which) {
            const uint32_t idx = which == 0 ? 1u : (uint32_t)((1 << b) - 1);
            TBW bad; bad.put(0u, 1); bad.put(0xE0u | (idx & 15u), 8); bad.put(idx >> 4, b - 4); bad.flush();
            std::vector<uint8_t> sb = make_stream(flags_for_profile(p), 1, 1, bad.bytes);
            CHECK(decode_status(sb, PROFILE_AUTO) == ERR_GRAMMAR);
            CHECK(decode_status(sb, p) == ERR_GRAMMAR);
        }
        // 0xF0..0xFD remain illegal in the new profiles.
        for (uint32_t code : {0xF0u, 0xFDu}) {
            TBW bad; bad.put(0u, 1); bad.put(code, 8); bad.flush();
            std::vector<uint8_t> sb = make_stream(flags_for_profile(p), 1, 1, bad.bytes);
            CHECK(decode_status(sb) == ERR_GRAMMAR);
        }
    }
    // --- Old 0x04 must keep its old meaning: 0xE0.. is still illegal.
    {
        for (uint32_t code : {0xE0u, 0xEFu, 0xF0u, 0xFDu}) {
            TBW bad; bad.put(0u, 1); bad.put(code, 8); bad.put(0u, 8); bad.put(0u, 8); bad.put(0u, 8); bad.flush();
            std::vector<uint8_t> sb = make_stream(0x04u, 1, 1, bad.bytes);
            CHECK(decode_status(sb) == ERR_GRAMMAR);
        }
    }
    // --- Small valid streams: prefixes, CRC, padding, trailing, capacity, flags.
    const std::vector<uint8_t> tiny = {1,2,3,4};
    for (Profile p : profiles) {
        std::vector<uint8_t> stream; Stats es;
        CHECK(encode_rgba11(tiny.data(), tiny.size(), 1, 1, p, stream, &es) == OK);
        // capacity query
        {
            size_t rl = 0;
            CHECK(decode_rgba11(stream.data(), stream.size(), nullptr, 0, &rl, p) == ERR_CAPACITY);
            CHECK(rl == 4u);
        }
        // every strict prefix is ERR_TRUNCATED
        for (size_t cut = 0; cut < stream.size(); ++cut) {
            uint8_t out[4] = {0}; size_t rl = 0;
            const Status s = decode_rgba11(stream.data(), cut, out, sizeof(out), &rl, p);
            CHECK(s == ERR_TRUNCATED);
            if (s != ERR_TRUNCATED) std::cerr << "cut " << cut << " of " << stream.size() << " status " << status_name(s) << "\n";
        }
        // CRC mismatch
        {
            std::vector<uint8_t> s = stream; s.back() ^= 0x01u;
            CHECK(decode_status(s, p) == ERR_CRC);
        }
        // padding bit set (tiny has pad bits; 1+40=41 bits for baseline/new here)
        {
            CHECK(es.pad_bits != 0u);
            std::vector<uint8_t> s = stream;
            const size_t last_idx = (size_t)es.header_bytes + (size_t)es.payload_bytes - 1u;
            s[last_idx] |= 0x80u;
            recompute_crc(s);
            CHECK(decode_status(s, p) == ERR_PADDING);
        }
        // trailing payload byte inserted before the CRC
        {
            std::vector<uint8_t> s = stream;
            s.insert(s.begin() + (std::ptrdiff_t)(s.size() - 4u), 0u);
            recompute_crc(s);
            CHECK(decode_status(s, p) == ERR_TRAILING);
        }
        // appending a byte after the CRC must not be accepted either.
        {
            std::vector<uint8_t> s = stream; s.push_back(0u);
            CHECK(decode_status(s, p) != OK);
        }
        // explicit new-profile decoder rejects wrong/old profile flags
        if (p != PROFILE_BASELINE) {
            CHECK(decode_status(stream, PROFILE_BASELINE) == ERR_FLAGS);
            for (Profile q : {PROFILE_B6, PROFILE_B8, PROFILE_B10})
                if (q != p) CHECK(decode_status(stream, q) == ERR_FLAGS);
        }
        // old QNC2 C++ decoder must reject every new layoutflags as ERR_FLAGS
        if (p != PROFILE_BASELINE) {
            std::vector<uint8_t> out(4u); size_t rl = 0;
            const qnc2::Status qs = qnc2::decode(stream.data(), stream.size(), out.data(), out.size(), &rl);
            CHECK(qs == qnc2::ERR_FLAGS);
        } else {
            std::vector<uint8_t> out(4u); size_t rl = 0;
            const qnc2::Status qs = qnc2::decode(stream.data(), stream.size(), out.data(), out.size(), &rl);
            CHECK(qs == qnc2::ERR_UNSUPPORTED);
        }
        // old frozen C99 reference decoder rejects new flags; accepts baseline 0x04.
        {
            qoi_next_desc d; std::memset(&d, 0, sizeof(d)); void* pix = nullptr;
            const int os = qoi_next_decode(stream.data(), stream.size(), &d, QOI_NEXT_KEEP, &pix);
            if (p == PROFILE_BASELINE) {
                CHECK(os == QOI_NEXT_OK);
                CHECK(pix != nullptr && std::memcmp(pix, tiny.data(), tiny.size()) == 0);
            } else {
                CHECK(os == QOI_NEXT_ERR_FLAGS);
                CHECK(pix == nullptr);
            }
            std::free(pix);
        }
    }
    // --- old regex QNA9 v2 payload bits equal our baseline 0x04 payload bits.
    for (int t = 0; t < 4; ++t) {
        std::vector<uint8_t> raw = make_random_raw((uint32_t)(t + 1), 3, t == 0 ? 0 : 16, t == 3);
        std::vector<uint8_t> ours; Stats es;
        CHECK(encode_rgba11(raw.data(), raw.size(), (uint32_t)(t + 1), 3, PROFILE_BASELINE, ours, &es) == OK);
        std::vector<uint8_t> old; qna10::RgbaStats oes;
        const uint32_t w = (uint32_t)(t + 1);
        CHECK(qna10::encode_rgba10_buffer(raw.data(), raw.size(), w, 3, old, &oes) == qna10::OK);
        CHECK(old.size() >= 32u && ours.size() >= 9u);
        CHECK(oes.payload_bits == es.payload_bits);
        const size_t old_payload = old.size() - 32u;
        const size_t our_payload = (size_t)es.payload_bytes;
        CHECK(old_payload == our_payload);
        CHECK(std::memcmp(old.data() + 20u, ours.data() + es.header_bytes, our_payload) == 0);
    }
    // --- flags classification all 256 values.
    for (int fi = 0; fi < 256; ++fi) {
        const uint8_t f = (uint8_t)fi;
        uint8_t buf5[5] = {'Q','N','C','2',f};
        uint8_t out[4] = {0}; size_t rl = 0;
        const Status s = decode_rgba11(buf5, 5u, out, sizeof(out), &rl, PROFILE_AUTO);
        if (index_bits_for_flags(f) >= 0) CHECK(s == ERR_TRUNCATED);
        else if (isKnownNonRgbaFlags(f)) CHECK(s == ERR_UNSUPPORTED);
        else CHECK(s == ERR_FLAGS);
    }
    // --- magic / legacy / truncated header / null argument.
    {
        const char* legacies[7] = {"QNC1","QNRG","QNRY","QNY8","QNY9","QNA9","QNXT"};
        for (const char* m : legacies) CHECK(decode_status(std::vector<uint8_t>(m, m + 4)) == ERR_LEGACY);
        const char* wrong = "QNC3"; CHECK(decode_status(std::vector<uint8_t>(wrong, wrong + 4)) == ERR_MAGIC);
        CHECK(decode_status(std::vector<uint8_t>{'Q','N'}) == ERR_TRUNCATED);
        CHECK(decode_rgba11(nullptr, 1, nullptr, 0, nullptr) == ERR_ARG);
        CHECK(decode_rgba11((const uint8_t*)"QNC2", 4u, nullptr, 0, nullptr, (Profile)0x123) == ERR_ARG);
    }
    // --- ULEB malformed / limits.
    {
        auto hdr = [](uint8_t flags, const std::vector<uint8_t>& tail) {
            std::vector<uint8_t> s = {'Q','N','C','2',flags}; s.insert(s.end(), tail.begin(), tail.end()); return s;
        };
        CHECK(decode_status(hdr(0x24u, {0x80u, 0x00u, 0x01u})) == ERR_GRAMMAR);
        CHECK(decode_status(hdr(0x24u, {0x81u, 0x00u, 0x01u})) == ERR_GRAMMAR);
        CHECK(decode_status(hdr(0x24u, {0x00u, 0x01u})) == ERR_DIMENSIONS);
        CHECK(decode_status(hdr(0x24u, {0x01u, 0x00u})) == ERR_DIMENSIONS);
        CHECK(decode_status(hdr(0x24u, {0x80u})) == ERR_TRUNCATED);
        CHECK(decode_status(hdr(0x24u, {0x80u, 0x80u, 0x80u, 0x01u})) == ERR_LIMIT);
        // 65537 -> ERR_LIMIT
        { std::vector<uint8_t> t; appendUleb(t, 65537u); appendUleb(t, 1u); CHECK(decode_status(hdr(0x24u, t)) == ERR_LIMIT); }
        // 65536 x 16384: raw = 2^32 > 0xFFFFFFFF -> ERR_LIMIT
        { std::vector<uint8_t> t; appendUleb(t, 65536u); appendUleb(t, 16384u); CHECK(decode_status(hdr(0x24u, t)) == ERR_LIMIT); }
        // 65536 x 16383 fits raw limit but has no payload/tail -> ERR_TRUNCATED
        { std::vector<uint8_t> t; appendUleb(t, 65536u); appendUleb(t, 16383u); CHECK(decode_status(hdr(0x24u, t)) == ERR_TRUNCATED); }
    }
    // --- RUN overrun and COPY_UP on first row.
    {
        TBW bw; bw.put(1u, 2); bw.put(1u, 8); bw.flush();  // RUN with 2 groups for W=8 (only 1 remains)
        for (Profile p : profiles) {
            std::vector<uint8_t> s = make_stream(flags_for_profile(p), 8, 1, bw.bytes);
            CHECK(decode_status(s, p) == ERR_RUN);
        }
        TBW cu; cu.put(7u, 3); cu.flush();
        for (Profile p : profiles) {
            std::vector<uint8_t> s = make_stream(flags_for_profile(p), 8, 1, cu.bytes);
            CHECK(decode_status(s, p) == ERR_PREFIX);
        }
    }
    // --- COPY_UP with y>0 but 4W > 49152 must be ERR_PREFIX. Build a valid
    //     all-prev W=12289,H=2 stream (6 RUNs + 1 tail bit per row = 61 bits),
    //     then make row1's first prefix bits 111 COPY_UP and recompute the CRC.
    {
        const uint32_t W = 12289u, H = 2u;
        std::vector<uint8_t> raw((size_t)W * H * 4u);
        for (size_t k = 0; k < (size_t)W * H; ++k) raw[k*4+3] = 255u;
        std::vector<uint8_t> stream; Stats es;
        CHECK(encode_rgba11(raw.data(), raw.size(), W, H, PROFILE_B8, stream, &es) == OK);
        CHECK(es.payload_bits == 122u && es.copy_up_groups == 0u);
        CHECK(es.header_bytes + es.payload_bytes + 4u == stream.size());
        for (int bit = 0; bit < 3; ++bit) {
            const size_t pos = (size_t)(61 + bit);
            const size_t byte = (size_t)es.header_bytes + pos / 8u;
            stream[byte] |= (uint8_t)(1u << (pos % 8u));
        }
        recompute_crc(stream);
        CHECK(decode_status(stream, PROFILE_B8) == ERR_PREFIX);
    }
    // --- no17 ablation policy roundtrips as 0x24 syntax but never emits REF17.
    {
        std::vector<uint8_t> raw = make_random_raw(15, 2, 32, false);
        std::vector<uint8_t> s, out; Stats es, ds;
        CHECK(encode_rgba11_ex(raw.data(), raw.size(), 15, 2, PROFILE_B8, false, s, &es) == OK);
        CHECK(es.qoi_ref17 == 0u);
        CHECK(s[4] == 0x24u);
        CHECK(decode_rgba11_alloc(s.data(), s.size(), out, nullptr, nullptr, PROFILE_B8, &ds) == OK);
        CHECK(out == raw);
        CHECK(stats_modes_equal(es, ds));
        // REF17-eligible tiny stream: ablation literal is 40 bits, formal REF17 17.
        const std::vector<uint8_t> one = {0,0,0,1}; Stats e1, e2; std::vector<uint8_t> a, b;
        CHECK(encode_rgba11_ex(one.data(), one.size(), 1, 1, PROFILE_B8, true, a, &e1) == OK);
        CHECK(encode_rgba11_ex(one.data(), one.size(), 1, 1, PROFILE_B8, false, b, &e2) == OK);
        CHECK(e1.qoi_ref17 == 1u && e2.qoi_ref17 == 0u);
        CHECK(e2.payload_bits == e1.payload_bits + 23u);
    }
}

int main() {
    test_constants_and_hash();
    test_transparency_and_two_table_pick();
    test_mode_state_updates();
    test_full_tables();
    test_copy_up_threshold();
    test_malformed_and_boundaries();
    test_roundtrip_matrix();
    std::cout << "checks=" << g_checks << " failures=" << g_fail << "\n";
    std::cout << "rgba11_test " << (g_fail == 0 ? "PASS" : "FAIL") << "\n";
    return g_fail == 0 ? 0 : 1;
}
