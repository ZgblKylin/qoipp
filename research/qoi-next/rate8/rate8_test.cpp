// QOI Next round 7: boundary, error-handling and self-consistency tests for W8/GW8.
#include "qn_rate8.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

using namespace qnrate8;

static int g_total = 0;
static int g_pass = 0;
static std::vector<std::pair<std::string, std::string>> g_fails;
static std::vector<std::pair<std::string, bool>> g_results;

static void record(const std::string& name, bool ok, const std::string& detail = std::string()) {
    g_total++;
    if (ok) g_pass++; else g_fails.push_back(std::make_pair(name, detail));
    g_results.push_back(std::make_pair(name, ok));
    if (ok) std::printf("PASS %s%s%s\n", name.c_str(), detail.empty() ? "" : " ", detail.c_str());
    else std::printf("FAIL %s: %s\n", name.c_str(), detail.c_str());
}

static int hexval(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}
static std::vector<uint8_t> from_hex(const std::string& h) {
    std::vector<uint8_t> v;
    int hi = -1;
    for (size_t i = 0; i < h.size(); ++i) {
        int x = hexval(h[i]);
        if (x < 0) continue;
        if (hi < 0) hi = x; else { v.push_back((uint8_t)(hi * 16 + x)); hi = -1; }
    }
    return v;
}
static std::string to_hex(const std::vector<uint8_t>& v) {
    static const char* digits = "0123456789abcdef";
    std::string s;
    s.reserve(v.size() * 2);
    for (size_t i = 0; i < v.size(); ++i) { s.push_back(digits[v[i] >> 4]); s.push_back(digits[v[i] & 15u]); }
    return s;
}

struct Rng {
    uint64_t s;
    explicit Rng(uint64_t seed) : s(seed ? seed : 1) {}
    uint32_t next() { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return (uint32_t)(s >> 16); }
};

static bool encode_vec(int layout, uint32_t w, uint32_t h, bool tr, const std::vector<uint8_t>& raw,
                       std::vector<uint8_t>& out, Stats* stats = nullptr) {
    size_t need = 0;
    Status st = encode((uint8_t)layout, w, h, tr, raw.data(), raw.size(), nullptr, 0, &need, nullptr);
    if (st != ERR_CAPACITY) return false;
    out.assign(need, 0xEEu);
    st = encode((uint8_t)layout, w, h, tr, raw.data(), raw.size(), out.data(), out.size(), &need, stats);
    return st == OK && need == out.size();
}

static bool decode_vec(const std::vector<uint8_t>& s, std::vector<uint8_t>& raw,
                       Header* hd = nullptr, Stats* st = nullptr) {
    size_t need = 0;
    if (decode(s.data(), s.size(), nullptr, 0, &need, nullptr, nullptr) != ERR_CAPACITY) return false;
    raw.assign(need, 0xDDu);
    size_t outn = 0;
    Status s1 = decode(s.data(), s.size(), raw.data(), raw.size(), &outn, st, hd);
    return s1 == OK && outn == need;
}

static Status decode_any(const std::vector<uint8_t>& s) {
    static const uint8_t dummy = 0u;
    const uint8_t* p = s.empty() ? &dummy : s.data();
    size_t need = 0;
    Status st = decode(p, s.size(), nullptr, 0, &need, nullptr, nullptr);
    if (st != ERR_CAPACITY) return st;
    std::vector<uint8_t> out(need, 0u);
    size_t got = 0;
    return decode(p, s.size(), out.data(), out.size(), &got, nullptr, nullptr);
}

static void fix_header_crc(std::vector<uint8_t>& s) {
    if (s.size() >= 32u) put32le(s.data() + 28, crc32_ieee(s.data(), 28u));
}
static void fix_payload_crc(std::vector<uint8_t>& s) {
    if (s.size() >= 32u) put32le(s.data() + 24, crc32_ieee(s.data() + 32, s.size() - 32u));
}
static void fix_both_crc(std::vector<uint8_t>& s) { fix_payload_crc(s); fix_header_crc(s); }

static int ref_W(uint32_t m) {
    return m == 0u ? 0 : (m < 4u ? 2 : (m < 8u ? 3 : (m < 16u ? 4 : (m < 32u ? 5 : (m < 64u ? 6 : (m < 128u ? 7 : 8))))));
}

struct RefCount {
    uint64_t bits;
    uint64_t blocks;
    uint64_t tails;
    uint64_t tags[8];
};

// Independent re-derivation of the review-rate6 bit count (written without
// calling any qn_rate8 encode/decode helper).
static RefCount ref_count(int layout, uint32_t w, uint32_t h, const std::vector<uint8_t>& raw, bool tr) {
    RefCount rc;
    rc.bits = 0; rc.blocks = 0; rc.tails = 0;
    for (int i = 0; i < 8; ++i) rc.tags[i] = 0;
    auto scan = [&](size_t base, size_t stride, size_t step, int sub, uint32_t pw, uint32_t ph) {
        for (uint32_t y = 0; y < ph; ++y) {
            int prev = 0;
            uint32_t x = 0;
            for (; x + 8u <= pw; x += 8u) {
                uint32_t m = 0;
                for (int k = 0; k < 8; ++k) {
                    size_t off = base + (size_t)y * stride + (size_t)(x + (uint32_t)k) * step;
                    int val = raw[off];
                    if (sub > 0) val -= raw[off + 1]; else if (sub < 0) val -= raw[off - 1];
                    val &= 255;
                    int d = (int)(int8_t)(uint8_t)(val - prev);
                    prev = val;
                    uint32_t u = (uint32_t)((d << 1) ^ (d >> 31)) & 255u;
                    m |= u;
                }
                int ww = ref_W(m);
                rc.blocks++;
                rc.tags[ww == 0 ? 0 : ww - 1]++;
                rc.bits += 3u + 8u * (uint32_t)ww;
            }
            for (; x < pw; ++x) { rc.tails++; rc.bits += 8; }
        }
    };
    if (layout == LAYOUT_RGB24) {
        scan(0u, (size_t)w * 3u, 3u, tr ? 1 : 0, w, h);
        scan(1u, (size_t)w * 3u, 3u, 0, w, h);
        scan(2u, (size_t)w * 3u, 3u, tr ? -1 : 0, w, h);
    } else {
        uint64_t p = (uint64_t)w * (uint64_t)h;
        uint32_t cw = (w + 1u) / 2u, ch = (h + 1u) / 2u;
        scan(0u, (size_t)w, 1u, 0, w, h);
        if (layout == LAYOUT_I420) {
            scan((size_t)p, (size_t)cw, 1u, 0, cw, ch);
            scan((size_t)(p + (uint64_t)cw * ch), (size_t)cw, 1u, 0, cw, ch);
        } else {
            scan((size_t)p, (size_t)cw * 2u, 2u, 0, cw, ch);
            scan((size_t)p + 1u, (size_t)cw * 2u, 2u, 0, cw, ch);
        }
    }
    return rc;
}

static std::string json_escape(const std::string& s) {
    std::string o;
    for (size_t i = 0; i < s.size(); ++i) {
        char c = s[i];
        if (c == '"' || c == '\\') { o.push_back('\\'); o.push_back(c); }
        else if (c == '\n') o += "\\n";
        else o.push_back(c);
    }
    return o;
}

int main(int argc, char** argv) {
    std::string out_json;
    for (int i = 1; i < argc; ++i) {
        if (std::string(argv[i]) == "--out" && i + 1 < argc) out_json = argv[i + 1];
    }

    // --- constants, CRC vectors, maps ---
    record("crc32_known_vectors",
           crc32_ieee((const uint8_t*)"123456789", 9u) == 0xCBF43926u && crc32_ieee((const uint8_t*)"", 0u) == 0u,
           "123456789 -> 0xCBF43926");

    bool zz = true;
    for (int d = -128; d <= 127; ++d) {
        uint32_t u = zigzag8((int8_t)d);
        if (u > 255u || unzigzag8(u) != d) zz = false;
    }
    zz = zz && zigzag8(-128) == 255u && zigzag8(-1) == 1u && zigzag8(0) == 0u &&
         zigzag8(1) == 2u && zigzag8(127) == 254u;
    record("zigzag_bijection", zz, "256 inputs");

    bool tagmap = true;
    static const int kWidths[8] = {0, 2, 3, 4, 5, 6, 7, 8};
    for (int t = 0; t < 8; ++t) {
        if (width_from_tag((uint32_t)t) != kWidths[t]) tagmap = false;
        if ((int)tag_for_width(kWidths[t]) != t) tagmap = false;
    }
    static const uint32_t kM[15] = {0, 1, 3, 4, 7, 8, 15, 16, 31, 32, 63, 64, 127, 128, 255};
    static const int kW[15] = {0, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8};
    for (int i = 0; i < 15; ++i) if (width_for_mask(kM[i]) != kW[i]) tagmap = false;
    record("tag_and_width_maps", tagmap, "8 tags, 15 mask boundaries");

    // --- worked examples from FORMAT.md ---
    std::vector<uint8_t> raw1;
    for (int i = 0; i < 8; ++i) { raw1.push_back((uint8_t)(i + 1)); raw1.push_back(10u); raw1.push_back(0u); }
    std::vector<uint8_t> s1; Stats st1;
    bool e1 = encode_vec(LAYOUT_RGB24, 8, 1, false, raw1, s1, &st1);
    std::vector<uint8_t> exp1 = from_hex("514e5238 01000120 08000000 01000000 4100000000000000 b13bae53 299bcb42 515525050000000000");
    record("worked_example_1_exact", e1 && s1 == exp1 && st1.payload_bits == 65u && st1.blocks == 3u,
           "got=" + to_hex(s1));
    std::vector<uint8_t> back1; Header hd1; Stats dec1;
    bool d1 = decode_vec(s1, back1, &hd1, &dec1);
    record("worked_example_1_decode_and_header",
           d1 && back1 == raw1 && hd1.version == 1u && hd1.layout == LAYOUT_RGB24 && hd1.flags == 0x01u &&
           hd1.header_bytes == 32u && hd1.width == 8u && hd1.height == 1u && hd1.payload_bits == 65u &&
           dec1.payload_bits == 65u && dec1.blocks == 3u && dec1.raw_tail_samples == 0u,
           "header self-describing");
    std::vector<uint8_t> raw2 = from_hex("64320a65320c66330c");
    std::vector<uint8_t> s2; Stats st2;
    bool e2 = encode_vec(LAYOUT_RGB24, 3, 1, true, raw2, s2, &st2);
    std::vector<uint8_t> exp2 = from_hex("514e5238 01000320 03000000 01000000 4800000000000000 c92e8803 78c893df 323333323233d8dad9");
    record("worked_example_2_exact", e2 && s2 == exp2 && st2.payload_bits == 72u && st2.blocks == 0u && st2.raw_tail_samples == 9u,
           "got=" + to_hex(s2));
    std::vector<uint8_t> back2;
    record("worked_example_2_decode", decode_vec(s2, back2) && back2 == raw2, "GW8 transform inverse");

    // --- every tag width boundary: single RGB block with delta d ---
    {
        static const uint8_t kDelta[8] = {0, 1, 2, 4, 8, 16, 32, 64};
        bool ok = true; std::string det;
        for (int ci = 0; ci < 8 && ok; ++ci) {
            int ww = kWidths[ci];
            uint8_t d = kDelta[ci];
            std::vector<uint8_t> raw(24u, 0u);
            for (int i = 0; i < 8; ++i) raw[i * 3] = d;
            std::vector<uint8_t> s; Stats st;
            bool e = encode_vec(LAYOUT_RGB24, 8, 1, false, raw, s, &st);
            std::vector<uint8_t> back;
            bool de = e && decode_vec(s, back) && back == raw;
            uint64_t expbits = 9u + 8u * (uint32_t)ww;
            uint32_t rtag = ww == 0 ? 0u : (uint32_t)(ww - 1);
            bool tc = ww == 0 ? (st.tag_count[0] == 3u) : (st.tag_count[rtag] == 1u && st.tag_count[0] == 2u);
            bool b = e && st.payload_bits == expbits && st.blocks == 3u && st.raw_tail_samples == 0u &&
                     s.size() == 32u + (size_t)((expbits + 7u) / 8u) && tc;
            if (!(de && b)) {
                ok = false;
                det = "w=" + std::to_string(ww) + " delta=" + std::to_string((int)d) +
                      " bits=" + std::to_string((unsigned long long)(e ? st.payload_bits : 0)) +
                      " expbits=" + std::to_string((unsigned long long)expbits) +
                      " bytes=" + std::to_string((unsigned long long)s.size());
            }
        }
        record("tag_width_boundaries", ok, ok ? "w={0,2,3,4,5,6,7,8}" : det);
    }

    // --- exhaustive small geometry: ref bit count, tail rule, roundtrip ---
    {
        uint64_t cases = 0, fails = 0;
        std::string first;
        for (int layout = 0; layout < 3; ++layout) {
            int ntr = layout == LAYOUT_RGB24 ? 2 : 1;
            for (uint32_t w = 1; w <= 40; ++w) {
                for (uint32_t h = 1; h <= 4; ++h) {
                    for (int pat = 0; pat < 5; ++pat) {
                        for (int t = 0; t < ntr; ++t) {
                            bool tr = t == 1;
                            size_t n = (size_t)expected_raw_size((uint8_t)layout, w, h);
                            std::vector<uint8_t> raw(n);
                            Rng rng(0x9e3779b97f4a7c15ULL * (uint64_t)(layout * 1000000 + pat * 100000 + (int)w * 100 + (int)h) + 12345u);
                            for (size_t i = 0; i < n; ++i) {
                                uint8_t v = 0;
                                if (pat == 0) v = (uint8_t)rng.next();
                                else if (pat == 1) v = (uint8_t)(i * 13u + 7u);
                                else if (pat == 2) v = 0u;
                                else if (pat == 3) v = 255u;
                                else v = ((i % 17u) == 0u) ? (uint8_t)rng.next() : (uint8_t)(0x80u + (i & 3u));
                                raw[i] = v;
                            }
                            RefCount rc = ref_count(layout, w, h, raw, tr);
                            std::vector<uint8_t> s; Stats es;
                            bool e = encode_vec(layout, w, h, tr, raw, s, &es);
                            std::vector<uint8_t> back; Stats ds; Header hd;
                            bool d = e && decode_vec(s, back, &hd, &ds) && back == raw;
                            bool ok = e && d &&
                                      es.payload_bits == rc.bits && es.blocks == rc.blocks &&
                                      es.raw_tail_samples == rc.tails &&
                                      ds.payload_bits == rc.bits && ds.blocks == rc.blocks &&
                                      ds.raw_tail_samples == rc.tails &&
                                      s.size() == 32u + (size_t)((rc.bits + 7u) / 8u) &&
                                      hd.layout == (uint8_t)layout && hd.width == w && hd.height == h &&
                                      hd.flags == (uint8_t)(0x01u | (tr ? 0x02u : 0u)) && hd.payload_bits == rc.bits &&
                                      es.payload_bytes == (rc.bits + 7u) / 8u;
                            for (int i = 0; i < 8; ++i) ok = ok && es.tag_count[i] == rc.tags[i] && ds.tag_count[i] == rc.tags[i];
                            cases++;
                            if (!ok) {
                                fails++;
                                if (first.empty()) first = "layout=" + std::to_string(layout) + " w=" + std::to_string(w) +
                                    " h=" + std::to_string(h) + " pat=" + std::to_string(pat) + " tr=" + std::to_string(t) +
                                    " bits=" + std::to_string((unsigned long long)es.payload_bits) +
                                    " refbits=" + std::to_string((unsigned long long)rc.bits);
                            }
                        }
                    }
                }
            }
        }
        record("small_exhaustive_roundtrip_and_refcount", fails == 0,
               "cases=" + std::to_string((unsigned long long)cases) + " fails=" + std::to_string((unsigned long long)fails) + (first.empty() ? "" : " first=" + first));
    }

    // --- bitstream continuity across rows and planes (all-zero frames) ---
    {
        struct Case { int layout; uint32_t w, h; uint64_t bits; };
        static const Case kCases[4] = {
            {LAYOUT_RGB24, 8, 8, 72}, {LAYOUT_I420, 16, 16, 144},
            {LAYOUT_NV12, 16, 16, 144}, {LAYOUT_RGB24, 9, 2, 66}
        };
        bool ok = true; std::string det;
        for (int i = 0; i < 4 && ok; ++i) {
            const Case& c = kCases[i];
            std::vector<uint8_t> raw((size_t)expected_raw_size((uint8_t)c.layout, c.w, c.h), 0u);
            std::vector<uint8_t> s; Stats st;
            bool e = encode_vec(c.layout, c.w, c.h, false, raw, s, &st);
            std::vector<uint8_t> back;
            bool d = e && decode_vec(s, back) && back == raw;
            if (!(e && d && st.payload_bits == c.bits && s.size() == 32u + (size_t)((c.bits + 7u) / 8u))) {
                ok = false;
                det = "layout=" + std::to_string(c.layout) + " w=" + std::to_string(c.w) +
                      " h=" + std::to_string(c.h) + " bits=" + std::to_string((unsigned long long)st.payload_bits) +
                      " want=" + std::to_string((unsigned long long)c.bits) + " bytes=" + std::to_string((unsigned long long)s.size());
            }
        }
        record("bitstream_continuity_all_zero", ok, ok ? "4 frames" : det);
    }

    // --- transform invertibility on a larger random RGB24 frame ---
    {
        uint32_t w = 13, h = 5;
        size_t n = (size_t)expected_raw_size(LAYOUT_RGB24, w, h);
        std::vector<uint8_t> raw(n);
        Rng rng(987654321u);
        for (size_t i = 0; i < n; ++i) raw[i] = (uint8_t)rng.next();
        std::vector<uint8_t> sw, sg, bw, bg; Stats stw, stg;
        bool ew = encode_vec(LAYOUT_RGB24, w, h, false, raw, sw, &stw);
        bool eg = encode_vec(LAYOUT_RGB24, w, h, true, raw, sg, &stg);
        bool dw = ew && decode_vec(sw, bw) && bw == raw;
        bool dg = eg && decode_vec(sg, bg) && bg == raw;
        record("transform_invertibility_rgb24", dw && dg && sw.size() == 32u + (size_t)((stw.payload_bits+7u)/8u) &&
               sg.size() == 32u + (size_t)((stg.payload_bits+7u)/8u) && sg[6] == 0x03u && sw[6] == 0x01u,
               "random 13x5 W8/GW8");
    }

    // --- error handling on the worked example stream ---
    {
        bool ok = true; std::string det;
        for (size_t len = 0; len < s1.size(); ++len) {
            std::vector<uint8_t> p(s1.begin(), s1.begin() + (std::ptrdiff_t)len);
            Status st = decode_any(p);
            if (st != ERR_TRUNCATED) { ok = false; det = "len=" + std::to_string(len) + " status=" + status_name(st); break; }
        }
        record("truncated_every_prefix", ok, ok ? "0..40 -> ERR_TRUNCATED" : det);
    }
    {
        std::vector<uint8_t> t = s1; t.push_back(0u);
        bool a = decode_any(t) == ERR_TRAILING;
        t = s1; t.push_back(0u); t.push_back(0u); t.push_back(0u); t.push_back(0u);
        bool b = decode_any(t) == ERR_TRAILING;
        record("trailing_bytes_rejected", a && b, "+1 and +4 bytes");
    }
    {
        bool ok = true;
        for (int pos = 0; pos < 4; ++pos) { std::vector<uint8_t> t = s1; t[pos] ^= 0x01u; if (decode_any(t) != ERR_MAGIC) ok = false; }
        record("bad_magic_rejected", ok, "4 magic bytes");
    }
    {
        int detected = 0;
        for (int i = 0; i < 28; ++i) {
            std::vector<uint8_t> t = s1; t[i] ^= 0x01u;
            if (decode_any(t) != OK) detected++;
        }
        record("header_bitflip_all_28_detected", detected == 28, "detected=" + std::to_string(detected) + "/28");
    }
    {
        struct M { int kind; uint8_t val; Status want; };
        bool ok = true; std::string det;
        { std::vector<uint8_t> t = s1; t[4] = 2u; fix_header_crc(t);
          if (decode_any(t) != ERR_VERSION) { ok = false; det += "version;"; } }
        { std::vector<uint8_t> t = s1; t[7] = 33u; fix_header_crc(t);
          if (decode_any(t) != ERR_HEADER_BYTES) { ok = false; det += "header_bytes;"; } }
        for (int lv = 3; lv <= 255; lv += 252) {
            std::vector<uint8_t> t = s1; t[5] = (uint8_t)lv; fix_header_crc(t);
            if (decode_any(t) != ERR_LAYOUT) { ok = false; det += "layout;"; }
        }
        static const uint8_t badflags[4] = {0x00u, 0x04u, 0x05u, 0x81u};
        for (int i = 0; i < 4; ++i) {
            std::vector<uint8_t> t = s1; t[6] = badflags[i]; fix_header_crc(t);
            if (decode_any(t) != ERR_FLAGS) { ok = false; det += "flags rgb " + std::to_string((int)badflags[i]) + ";"; }
        }
        std::vector<uint8_t> rawz((size_t)expected_raw_size(LAYOUT_I420, 16, 16), 0u);
        std::vector<uint8_t> sy;
        if (!encode_vec(LAYOUT_I420, 16, 16, false, rawz, sy)) { ok = false; det += "setup;"; }
        { std::vector<uint8_t> t = sy; t[6] = 0x03u; fix_header_crc(t);
          if (decode_any(t) != ERR_FLAGS) { ok = false; det += "flags transform on i420;"; } }
        record("bad_header_fields_rejected", ok, ok ? "version/header_bytes/layout/flags" : det);
    }
    {
        bool ok = true; std::string det;
        uint32_t wv[4] = {0u, 0x01000001u, 8u, 8u};
        uint32_t hv[4] = {1u, 1u, 0u, 0x01000001u};
        for (int i = 0; i < 4; ++i) {
            std::vector<uint8_t> t = s1; put32le(t.data() + 8, wv[i]); put32le(t.data() + 12, hv[i]); fix_header_crc(t);
            if (decode_any(t) != ERR_DIMENSIONS) { ok = false; det += "case " + std::to_string(i) + ";"; }
        }
        record("bad_dimensions_rejected", ok, ok ? "zero and >2^24" : det);
    }
    {
        int detected = 0; size_t payload_bytes = s1.size() - 32u;
        for (size_t i = 0; i < payload_bytes; ++i) {
            for (int bit = 0; bit < 8; ++bit) {
                std::vector<uint8_t> t = s1; t[32u + i] ^= (uint8_t)(1u << bit);
                if (decode_any(t) == ERR_PAYLOAD_CRC) detected++;
            }
        }
        record("payload_bitflip_all_crc_detected", detected == (int)(payload_bytes * 8u),
               "detected=" + std::to_string(detected) + "/" + std::to_string(payload_bytes * 8u));
    }
    {
        // ex1 has 65 payload bits -> 7 zero padding bits in the last byte.
        bool pre = ((s1.back() & 0x80u) == 0u) && s1.size() == 41u;
        std::vector<uint8_t> t = s1; t.back() |= 0x80u; fix_both_crc(t);
        bool a = decode_any(t) == ERR_PADDING;
        t = s1; t.back() |= 0x40u; fix_both_crc(t);
        bool b = decode_any(t) == ERR_PADDING;
        record("nonzero_padding_rejected", pre && a && b, "bits=65 pad=7");
    }
    {
        // Declare 8 extra payload bits and append one zero byte: CRC/padding pass, bit accounting fails.
        std::vector<uint8_t> t = s1; t.push_back(0u); put64le(t.data() + 16, 73u); fix_both_crc(t);
        bool a = decode_any(t) == ERR_BITS;
        // Declare 1 extra bit (same payload byte count, zero padding intact): ends with unconsumed bit.
        std::vector<uint8_t> u = s1; put64le(u.data() + 16, 66u); fix_header_crc(u);
        bool b = decode_any(u) == ERR_BITS;
        record("declared_extra_bits_rejected", a && b, "+8 bits and +1 bit");
    }
    {
        // Declare 64 bits (8 payload bytes) and drop the 9th byte: cuts G-block payload short.
        std::vector<uint8_t> t(s1.begin(), s1.begin() + 40);
        put64le(t.data() + 16, 64u); fix_both_crc(t);
        bool a = decode_any(t) == ERR_BITS;
        // Declare 57 bits: payload is 8 bytes, bit reader runs past total.
        std::vector<uint8_t> u(s1.begin(), s1.begin() + 40);
        put64le(u.data() + 16, 57u); fix_both_crc(u);
        bool b = decode_any(u) == ERR_BITS;
        record("declared_fewer_bits_rejected", a && b, "64 and 57 bits");
    }
    {
        // First tag 1 (w=2) -> tag 7 (w=8); CRC is fixed so only the bit accounting can catch it.
        std::vector<uint8_t> t = s1;
        bool pre = (t[32] & 0x07u) == 1u;
        t[32] = (uint8_t)((t[32] & 0xF8u) | 7u); fix_both_crc(t);
        bool a = decode_any(t) == ERR_BITS;
        // A tag change without CRC repair is caught by payload CRC.
        std::vector<uint8_t> u = s1; u[32] ^= 0x06u;
        bool b = decode_any(u) == ERR_PAYLOAD_CRC;
        record("wrong_tag_bits_and_crc_detected", pre && a && b, "tag 1->7 with and without CRC repair");
    }

    // --- capacity, bounds and argument handling ---
    {
        bool ok = true; std::string det;
        size_t rl = 0;
        Status st = decode(s1.data(), s1.size(), nullptr, 0, &rl, nullptr, nullptr);
        if (st != ERR_CAPACITY || rl != raw1.size()) { ok = false; det += "query;"; }
        std::vector<uint8_t> small(23, 0x55u); rl = 0;
        st = decode(s1.data(), s1.size(), small.data(), small.size(), &rl, nullptr, nullptr);
        if (st != ERR_CAPACITY || rl != 24u) { ok = false; det += "cap-1;"; }
        bool untouched = true; for (int i = 0; i < 23; ++i) if (small[i] != 0x55u) untouched = false;
        if (!untouched) { ok = false; det += "wrote on capacity error;"; }
        std::vector<uint8_t> big(24u + 16u, 0xAAu); rl = 0;
        st = decode(s1.data(), s1.size(), big.data(), 24u, &rl, nullptr, nullptr);
        if (st != OK || rl != 24u) { ok = false; det += "exact;"; }
        for (size_t i = 0; i < 24u; ++i) if (big[i] != raw1[i]) { ok = false; det += "data;"; break; }
        for (size_t i = 24u; i < big.size(); ++i) if (big[i] != 0xAAu) { ok = false; det += "canary-decode;"; break; }
        record("decode_capacity_and_bounds", ok, ok ? "query, cap-1, exact, canary" : det);
    }
    {
        bool ok = true; std::string det;
        size_t need = 0;
        Status st = encode(LAYOUT_RGB24, 8, 1, false, raw1.data(), raw1.size(), nullptr, 0, &need, nullptr);
        if (st != ERR_CAPACITY || need != s1.size()) { ok = false; det += "query;"; }
        std::vector<uint8_t> small(need - 1, 0x77u);
        st = encode(LAYOUT_RGB24, 8, 1, false, raw1.data(), raw1.size(), small.data(), small.size(), &need, nullptr);
        if (st != ERR_CAPACITY || need != s1.size()) { ok = false; det += "cap-1;"; }
        for (size_t i = 0; i < small.size(); ++i) if (small[i] != 0x77u) { ok = false; det += "wrote on capacity error;"; break; }
        std::vector<uint8_t> big(s1.size() + 16u, 0x5Au); size_t got = 0;
        st = encode(LAYOUT_RGB24, 8, 1, false, raw1.data(), raw1.size(), big.data(), s1.size(), &got, nullptr);
        if (st != OK || got != s1.size()) { ok = false; det += "exact;"; }
        for (size_t i = 0; i < s1.size(); ++i) if (big[i] != s1[i]) { ok = false; det += "data;"; break; }
        for (size_t i = s1.size(); i < big.size(); ++i) if (big[i] != 0x5Au) { ok = false; det += "canary-encode;"; break; }
        record("encode_capacity_and_bounds", ok, ok ? "query, cap-1, exact, canary" : det);
    }
    {
        bool ok = true; std::string det;
        std::vector<uint8_t> bad = raw1; bad.pop_back(); std::vector<uint8_t> out;
        if (encode_vec(LAYOUT_RGB24, 8, 1, false, bad, out)) { ok = false; det += "short-raw;"; }
        bad = raw1; bad.push_back(0u);
        if (encode_vec(LAYOUT_RGB24, 8, 1, false, bad, out)) { ok = false; det += "long-raw;"; }
        std::vector<uint8_t> rz(384u, 0u);
        std::vector<uint8_t> rt(384u + 8u, 0u);
        if (encode_vec(LAYOUT_I420, 16, 16, false, rt, out)) { ok = false; det += "i420-len;"; }
        size_t need = 0;
        Status st = encode(LAYOUT_I420, 16, 16, true, rz.data(), rz.size(), nullptr, 0, &need, nullptr);
        if (st != ERR_FLAGS) { ok = false; det += "i420-transform;"; }
        st = encode(LAYOUT_RGB24, 0, 1, false, raw1.data(), raw1.size(), nullptr, 0, &need, nullptr);
        if (st != ERR_DIMENSIONS) { ok = false; det += "zero-w;"; }
        st = encode((uint8_t)3, 8, 1, false, raw1.data(), raw1.size(), nullptr, 0, &need, nullptr);
        if (st != ERR_LAYOUT) { ok = false; det += "layout3;"; }
        st = encode(LAYOUT_RGB24, 8, 1, false, nullptr, raw1.size(), nullptr, 0, &need, nullptr);
        if (st != ERR_ARG) { ok = false; det += "null-raw;"; }
        st = encode(LAYOUT_RGB24, 0x01000001u, 1, false, raw1.data(), raw1.size(), nullptr, 0, &need, nullptr);
        if (st != ERR_DIMENSIONS) { ok = false; det += "huge-w;"; }
        st = decode(nullptr, 0, nullptr, 0, nullptr, nullptr, nullptr);
        if (st != ERR_ARG) { ok = false; det += "null-stream;"; }
        record("argument_and_size_errors", ok, ok ? "ERR_RAW_SIZE/ERR_FLAGS/ERR_DIMENSIONS/ERR_LAYOUT/ERR_ARG" : det);
    }

    // --- determinism, header self-consistency, medium odd geometry ---
    {
        std::vector<uint8_t> a, b;
        bool ok = encode_vec(LAYOUT_RGB24, 8, 1, false, raw1, a) && encode_vec(LAYOUT_RGB24, 8, 1, false, raw1, b) && a == b;
        record("encode_deterministic", ok, "byte-identical repeat");
    }
    {
        std::vector<uint8_t> t = s1;
        bool ok = get32le(t.data() + 24) == crc32_ieee(t.data() + 32, t.size() - 32u) &&
                  get32le(t.data() + 28) == crc32_ieee(t.data(), 28u) &&
                  get64le(t.data() + 16) == 65u &&
                  t[0] == 'Q' && t[1] == 'N' && t[2] == 'R' && t[3] == '8' && t[4] == 1u && t[7] == 32u;
        record("header_fields_and_crcs", ok, "magic/version/layout/flags/width/height/bits/CRCs");
    }
    {
        struct MC { int layout; uint32_t w, h; };
        static const MC kMC[6] = {
            {LAYOUT_RGB24, 1025, 17}, {LAYOUT_I420, 1025, 17}, {LAYOUT_NV12, 1025, 17},
            {LAYOUT_RGB24, 2058, 9}, {LAYOUT_I420, 2058, 9}, {LAYOUT_NV12, 33, 33}
        };
        bool ok = true; std::string det;
        for (int i = 0; i < 6 && ok; ++i) {
            const MC& c = kMC[i];
            size_t n = (size_t)expected_raw_size((uint8_t)c.layout, c.w, c.h);
            std::vector<uint8_t> raw(n); Rng rng(0xABCDEF0123456789ULL + (uint64_t)i);
            for (size_t k = 0; k < n; ++k) raw[k] = (uint8_t)rng.next();
            int ntr = c.layout == LAYOUT_RGB24 ? 2 : 1;
            for (int t = 0; t < ntr && ok; ++t) {
                bool tr = t == 1;
                RefCount rc = ref_count(c.layout, c.w, c.h, raw, tr);
                std::vector<uint8_t> s; Stats es;
                bool e = encode_vec(c.layout, c.w, c.h, tr, raw, s, &es);
                std::vector<uint8_t> back;
                bool d = e && decode_vec(s, back) && back == raw;
                if (!(e && d && es.payload_bits == rc.bits && s.size() == 32u + (size_t)((rc.bits + 7u) / 8u))) {
                    ok = false;
                    det = "layout=" + std::to_string(c.layout) + " w=" + std::to_string(c.w) + " h=" + std::to_string(c.h) + " tr=" + std::to_string(t);
                }
            }
        }
        record("medium_odd_geometry_roundtrip", ok, ok ? "6 shapes incl. 1025/2058/33x33" : det);
    }
    {
        bool ok = expected_raw_size(LAYOUT_RGB24, 2, 3) == 18u &&
                  expected_raw_size(LAYOUT_I420, 3, 3) == 9u + 2u * 2u * 2u &&
                  expected_raw_size(LAYOUT_NV12, 3, 3) == 9u + 2u * 2u * 2u &&
                  expected_raw_size(LAYOUT_I420, 2058, 833) == 2572500u &&
                  expected_raw_size(LAYOUT_NV12, 2058, 833) == 2572500u &&
                  expected_raw_size(LAYOUT_RGB24, 0, 1) == 0u &&
                  expected_raw_size((uint8_t)3, 8, 8) == 0u &&
                  expected_raw_size(LAYOUT_RGB24, 0x01000001u, 1) == 0u;
        record("expected_raw_size_formulas", ok, "rgb24/i420/nv12 incl. odd 2058x833");
    }

    std::printf("TOTAL %d PASS %d FAIL %d\n", g_total, g_pass, g_total - g_pass);
    if (!out_json.empty()) {
        std::ofstream j(out_json.c_str(), std::ios::binary);
        j << "{\n  \"total\": " << g_total << ",\n  \"pass\": " << g_pass
          << ",\n  \"fail\": " << (g_total - g_pass) << ",\n  \"checks\": [\n";
        for (size_t i = 0; i < g_results.size(); ++i) {
            j << "    {\"name\": \"" << json_escape(g_results[i].first) << "\", \"ok\": "
              << (g_results[i].second ? "true" : "false") << "}" << (i + 1 == g_results.size() ? "\n" : ",\n");
        }
        j << "  ],\n  \"failures\": [\n";
        for (size_t i = 0; i < g_fails.size(); ++i) {
            j << "    {\"name\": \"" << json_escape(g_fails[i].first) << "\", \"detail\": \"" << json_escape(g_fails[i].second) << "\"}"
              << (i + 1 == g_fails.size() ? "\n" : ",\n");
        }
        j << "  ]\n}\n";
    }
    return (g_total == g_pass) ? 0 : 1;
}
