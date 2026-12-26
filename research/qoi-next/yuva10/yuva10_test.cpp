// yuva10 (task-50) QNA9 v2 tests:
//   * roundtrip matrix over widths/heights/patterns incl. short tails n=1..15,
//     per-plane stats equality (encoder vs decoder), determinism, header/framing.
//   * bit-level tag14/zero-RUN witness (all-100 first row -> tag14 u=200 then 15 zeros).
//   * one-read-per-row audit (row order Y->U->V->A, exact read count).
//   * qna9v2 namespaced negative streams: headers, CRC, version/layout/flags,
//     truncation, padding, UP first row, nested tag, RUN crossing, noncanonical
//     tag14, overlong unary, u out of range.
//   * bidirectional v1/v2 rejection using the untouched alpha9 v1 codec.
#include "yuva10_buffers.hpp"
#include "../alpha9/qn_yuva9.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using namespace qna9v2;

struct Checker {
    long long checks = 0, failures = 0;
    std::vector<std::string> msgs;
    void ck(bool ok, const std::string& where, const std::string& what) {
        ++checks;
        if (!ok) {
            ++failures;
            if (msgs.size() < 200) msgs.push_back(where + ": " + what);
            if (failures <= 500) std::fprintf(stderr, "FAIL %s: %s\n", where.c_str(), what.c_str());
        }
    }
} C;

static uint32_t g_rng = 0x12345678u;
static uint32_t rnd() {
    g_rng ^= g_rng << 13; g_rng ^= g_rng >> 17; g_rng ^= g_rng << 5;
    return g_rng;
}
static uint8_t clamp8(int v) { return (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v); }

static void make_yuva(uint32_t W, uint32_t H, int pat, std::vector<uint8_t>& raw) {
    const uint32_t cw = (W + 1u) / 2u, ch = (H + 1u) / 2u;
    const size_t ys = (size_t)W * H, cs = (size_t)cw * ch;
    raw.assign(ys + 2u * cs + ys, 0u);
    uint8_t* Y = raw.data();
    uint8_t* U = raw.data() + ys;
    uint8_t* V = raw.data() + ys + cs;
    uint8_t* A = raw.data() + ys + 2u * cs;
    for (uint32_t y = 0; y < H; ++y) {
        for (uint32_t x = 0; x < W; ++x) {
            const int gx = W > 1 ? (int)(x * 255u / (W - 1u)) : 128;
            const int gy = H > 1 ? (int)(y * 255u / (H - 1u)) : 128;
            switch (pat) {
            case 0:
                Y[(size_t)y * W + x] = clamp8((gx + gy) / 2);
                A[(size_t)y * W + x] = clamp8(gx + ((int)(y % 16) - 8) * 2);
                break;
            case 1: {
                Y[(size_t)y * W + x] = 16; A[(size_t)y * W + x] = 0;
                const int cx = (int)(W / 2), cy = (int)(H / 2);
                const int dx = (int)x - cx, dy = (int)y - cy;
                const int d2 = dx * dx + dy * dy;
                const int rr = (int)((W < H ? W : H) / 4);
                if (d2 <= rr * rr) {
                    Y[(size_t)y * W + x] = clamp8(80 + d2 * 120 / (rr * rr + 1));
                    A[(size_t)y * W + x] = clamp8(255 - d2 * 180 / (rr * rr + 1));
                }
                if (y >= H / 8 && y < H / 8 + 2 && x > W / 8 && x < W - W / 8) A[(size_t)y * W + x] = 255;
                break;
            }
            case 2:
                Y[(size_t)y * W + x] = (uint8_t)rnd();
                A[(size_t)y * W + x] = (uint8_t)rnd();
                break;
            case 3:
                Y[(size_t)y * W + x] = 100;
                A[(size_t)y * W + x] = 128;
                break;
            case 4: {
                const uint32_t yy = (y == H - 1 && H > 3) ? y - 1 : 0;
                Y[(size_t)y * W + x] = (uint8_t)((x * 5 + yy * 3) & 255);
                A[(size_t)y * W + x] = (uint8_t)((x * 9 + yy * 2) & 255);
                break;
            }
            default:
                Y[(size_t)y * W + x] = 0; A[(size_t)y * W + x] = 0;
                break;
            }
        }
    }
    for (uint32_t cy = 0; cy < ch; ++cy) {
        for (uint32_t cx = 0; cx < cw; ++cx) {
            uint32_t su = 0, sv = 0;
            for (uint32_t dy = 0; dy < 2; ++dy) for (uint32_t dx = 0; dx < 2; ++dx) {
                const uint32_t xx = cx * 2 + dx < W ? cx * 2 + dx : W - 1;
                const uint32_t yy = cy * 2 + dy < H ? cy * 2 + dy : H - 1;
                if (pat == 2) { su += rnd() & 255; sv += rnd() & 255; }
            }
            if (pat == 0) { U[(size_t)cy * cw + cx] = (uint8_t)clamp8(128 + (int)(cx * 2 % 64) - 32); V[(size_t)cy * cw + cx] = (uint8_t)clamp8(128 + (int)(cy * 2 % 64) - 32); }
            else if (pat == 2) { U[(size_t)cy * cw + cx] = (uint8_t)(su >> 2); V[(size_t)cy * cw + cx] = (uint8_t)(sv >> 2); }
            else if (pat == 4) { U[(size_t)cy * cw + cx] = (uint8_t)((cx * 3 + cy * 2) & 255); V[(size_t)cy * cw + cx] = (uint8_t)((cx + cy * 5) & 255); }
            else { U[(size_t)cy * cw + cx] = 128; V[(size_t)cy * cw + cx] = 128; }
        }
    }
}

static bool stats_equal(const PlaneStats& a, const PlaneStats& b) {
    if (a.payloadBits != b.payloadBits || a.rowFlags != b.rowFlags || a.rowCopiedRows != b.rowCopiedRows ||
        a.fullBlocks != b.fullBlocks || a.tailBlocks != b.tailBlocks || a.tailSamples != b.tailSamples ||
        a.tailUpBlocks != b.tailUpBlocks || a.leftBlocks != b.leftBlocks || a.upBlocks != b.upBlocks ||
        a.zeroRunBlocks != b.zeroRunBlocks || a.leftTag14 != b.leftTag14 || a.upTag14 != b.upTag14 ||
        a.tailTag14 != b.tailTag14 || a.runShortTags != b.runShortTags || a.runLongTokens != b.runLongTokens ||
        a.runTokens256 != b.runTokens256 || a.runSegments != b.runSegments || a.maxRunBlocks != b.maxRunBlocks)
        return false;
    for (int i = 0; i < 8; ++i)
        if (a.leftFixed[i] != b.leftFixed[i] || a.upFixed[i] != b.upFixed[i] || a.tailFixed[i] != b.tailFixed[i]) return false;
    for (int i = 0; i < 6; ++i)
        if (a.leftRice[i] != b.leftRice[i] || a.upRice[i] != b.upRice[i] || a.tailRice[i] != b.tailRice[i]) return false;
    return true;
}
static bool yuva_stats_equal(const YuvaStats& a, const YuvaStats& b) {
    if (a.payloadBits != b.payloadBits || a.payloadBytes != b.payloadBytes || a.padBits != b.padBits ||
        a.totalBytes != b.totalBytes) return false;
    for (int c = 0; c < 4; ++c) if (!stats_equal(a.plane[c], b.plane[c])) return false;
    return true;
}

struct MatrixStats { long long enc_checked = 0, roundtrips = 0, mode_mismatch = 0; };
static MatrixStats g_ms;

static void test_yuva_case(uint32_t W, uint32_t H, int pat) {
    const std::string tag = "yuva/" + std::to_string(W) + "x" + std::to_string(H) + "/p" + std::to_string(pat);
    std::vector<uint8_t> raw, stream, dec;
    make_yuva(W, H, pat, raw);
    YuvaStats es, ds;
    Status e = encode_yuva10_buffer(raw.data(), raw.size(), W, H, stream, &es);
    C.ck(e == OK, tag, "encode OK");
    if (e != OK) return;
    g_ms.enc_checked++;
    C.ck(stream.size() >= 32 && stream.size() <= encode_bound_yuva10(W, H), tag, "size within bound");
    C.ck(std::memcmp(stream.data(), kMagic, 4) == 0 && stream[4] == kVersion && stream[5] == kLayoutYuva420p &&
         stream[6] == kFlags && stream[7] == kHeaderBytes, tag, "header fields v2/layout1/flags7/20");
    C.ck(kVersion == 2u && kLayoutYuva420p == 1u && kFlags == 0x07u, tag, "header constants");
    C.ck(get32le(stream.data() + 8) == W && get32le(stream.data() + 12) == H, tag, "header dims");
    C.ck(get32le(stream.data() + 16) == crc32_ieee(stream.data(), 16), tag, "header crc");
    C.ck(es.totalBytes == stream.size(), tag, "stats.totalBytes");
    C.ck(es.payloadBits == get64le(stream.data() + stream.size() - 12), tag, "tail payload_bits");
    C.ck(es.payloadBytes == (es.payloadBits + 7u) / 8u, tag, "payload bytes ceil");
    C.ck(stream.size() == 32u + es.payloadBytes, tag, "total == 32+ceil(bits/8)");
    C.ck(get32le(stream.data() + stream.size() - 4u) == crc32_ieee(stream.data() + 20u, (size_t)es.payloadBytes), tag, "tail payload crc");
    C.ck(es.payloadBits == es.plane[0].payloadBits + es.plane[1].payloadBits + es.plane[2].payloadBits + es.plane[3].payloadBits, tag, "plane bit sum");
    C.ck(es.padBits < 8u, tag, "pad bits <8");
    // expected plane dimensions
    const uint32_t cw = (W + 1u) / 2u, ch = (H + 1u) / 2u;
    C.ck(es.plane[0].rowFlags == (uint64_t)(H ? H - 1 : 0) && es.plane[3].rowFlags == (uint64_t)(H ? H - 1 : 0) &&
         es.plane[1].rowFlags == (uint64_t)(ch ? ch - 1 : 0) && es.plane[2].rowFlags == (uint64_t)(ch ? ch - 1 : 0), tag, "row flag counts");
    {
        // COPY_ROW rows are not block-coded; every other row has exactly one short tail if pw%16 != 0.
        const uint64_t yTails = (W % 16u != 0u) ? (uint64_t)(H - es.plane[0].rowCopiedRows) : 0ull;
        const uint64_t aTails = (W % 16u != 0u) ? (uint64_t)(H - es.plane[3].rowCopiedRows) : 0ull;
        const uint64_t uTails = (cw % 16u != 0u) ? (uint64_t)(ch - es.plane[1].rowCopiedRows) : 0ull;
        const uint64_t vTails = (cw % 16u != 0u) ? (uint64_t)(ch - es.plane[2].rowCopiedRows) : 0ull;
        C.ck(es.plane[0].tailBlocks == yTails && es.plane[1].tailBlocks == uTails &&
             es.plane[2].tailBlocks == vTails && es.plane[3].tailBlocks == aTails, tag, "short-tail block counts");
        C.ck(es.plane[0].tailSamples == yTails * (uint64_t)(W % 16u) && es.plane[2].tailSamples == vTails * (uint64_t)(cw % 16u) &&
             es.plane[3].tailSamples == aTails * (uint64_t)(W % 16u), tag, "short-tail sample counts");
    }
    uint32_t dw = 0, dh = 0;
    e = decode_yuva10_alloc(stream.data(), stream.size(), dec, &dw, &dh, &ds);
    C.ck(e == OK && dw == W && dh == H && dec == raw, tag, "decode == raw");
    if (e == OK) g_ms.roundtrips++;
    C.ck(e == OK && yuva_stats_equal(es, ds), tag, "encoder/decoder stats equal");
    if (!(e == OK && yuva_stats_equal(es, ds))) g_ms.mode_mismatch++;
    std::vector<uint8_t> again;
    e = encode_yuva10_buffer(raw.data(), raw.size(), W, H, again);
    C.ck(e == OK && again == stream, tag, "re-encode deterministic");
}

static void test_matrix() {
    static const uint32_t sz[][2] = {
        {1, 1}, {1, 2}, {2, 1}, {3, 2}, {7, 5}, {8, 1}, {9, 1}, {15, 3}, {16, 1}, {17, 3},
        {31, 2}, {32, 2}, {33, 3}, {47, 7}, {64, 64}, {65, 65}, {95, 7}, {127, 3}, {128, 2},
        {129, 5}, {150, 150}, {190, 38}, {256, 256}, {1, 129}, {129, 1}
    };
    for (size_t s = 0; s < sizeof(sz) / sizeof(sz[0]); ++s)
        for (int pat = 0; pat < 6; ++pat) test_yuva_case(sz[s][0], sz[s][1], pat);
    // every short-tail length n=1..15 for widths 1..15, 17..31 (Y and A full-tail, U/V half-tail)
    for (uint32_t w = 1; w <= 34; ++w)
        for (uint32_t h : {1u, 2u, 3u}) { test_yuva_case(w, h, 2); test_yuva_case(w, h, 3); }
    std::printf("[matrix] enc_cases=%lld roundtrips=%lld mode_mismatch=%lld\n",
                g_ms.enc_checked, g_ms.roundtrips, g_ms.mode_mismatch);
}

// Bit-level witness: W=16,H=1, Y row = all 100 -> uL = [200,0,0,...] selects tag14:
//   tag14 4b | u=200: 0000 + 8b u | 15 x u=0: '1' | U tag0000 | V tag0000 | A RUN-short tag0000
// expected payload bytes: 0E C8 FF 7F 00 00 (43 bits), total 38 B.
static void test_tag14_witness() {
    const long long c0 = C.checks;
    std::vector<uint8_t> raw, st, dec;
    make_yuva(16, 1, 3, raw);  // Y=100, U/V=128? pat3 sets U/V=128 actually! see below
    // pat3 makes U/V=128 not 0: overwrite YUV planes to the exact witness values.
    const uint32_t cw = 8, ch = 1;
    std::memset(raw.data(), 0, 16u);
    std::memset(raw.data() + 16u, 0, cw * ch);       // U = 0 (tag fixed0 short tail n=8)
    std::memset(raw.data() + 16u + cw * ch, 0, cw * ch);  // V = 0
    std::memset(raw.data() + 16u + 2u * cw * ch, 0, 16u); // A = 0
    std::memset(raw.data(), 100, 16u);
    YuvaStats es;
    Status e = encode_yuva10_buffer(raw.data(), raw.size(), 16, 1, st, &es);
    C.ck(e == OK, "tag14/witness", "encode OK");
    if (e != OK) return;
    C.ck(es.plane[0].payloadBits == 31, "tag14/witness", "Y plane 31 bits = 4+12+15");
    C.ck(es.plane[0].leftTag14 == 1 && es.plane[0].leftRice[0] == 0 && es.plane[0].leftFixed[0] == 0 &&
         es.plane[0].leftBlocks == 1, "tag14/witness", "tag14 selected, not fixed/Rice");
    C.ck(es.plane[1].payloadBits == 4 && es.plane[2].payloadBits == 4 && es.plane[3].payloadBits == 4, "tag14/witness", "U/V/A 4-bit zero blocks");
    C.ck(es.plane[1].tailFixed[0] == 1 && es.plane[2].tailFixed[0] == 1, "tag14/witness", "short-tail GH fixed0");
    C.ck(es.plane[3].runShortTags == 1 && es.plane[3].zeroRunBlocks == 1 && es.plane[3].tailBlocks == 0, "tag14/witness", "A zero RUN short tag");
    C.ck(es.payloadBits == 43 && es.payloadBytes == 6 && st.size() == 38, "tag14/witness", "43 bits / 6 payload bytes / 38 total");
    static const uint8_t want[6] = {0x0Eu, 0xC8u, 0xFFu, 0x7Fu, 0x00u, 0x00u};
    C.ck(std::memcmp(st.data() + 20, want, 6) == 0, "tag14/witness", "payload bytes 0E C8 FF 7F 00 00");
    uint32_t dw = 0, dh = 0; YuvaStats ds;
    e = decode_yuva10_alloc(st.data(), st.size(), dec, &dw, &dh, &ds);
    C.ck(e == OK && dec == raw && yuva_stats_equal(es, ds), "tag14/witness", "roundtrip+stats");
    std::printf("[tag14] checks=%lld failures=%lld\n", C.checks - c0, C.failures);
}

// analyzeGh unit checks.
static void test_gh_planner() {
    const long long c0 = C.checks;
    {
        uint8_t u[16] = {};
        GhPlan p = analyzeGh(u, 16);
        C.ck(p.tag == 0 && p.riceK == -1 && !p.tag14 && p.width == 0 && p.totalBits == 4, "gh/zero16", "fixed0 tag0 4 bits");
        p = analyzeGh(u, 5);
        C.ck(p.tag == 0 && p.totalBits == 4, "gh/zero5", "short-tail zero n=5 fixed0 4 bits");
    }
    {
        uint8_t u[16] = {}; u[3] = 1;
        // fixed w=2 -> 32; k0: 16+1=17; tag14: 15*1+2=17 -> tie k0 wins (fixed32 not min)
        GhPlan p = analyzeGh(u, 16);
        C.ck(p.riceK == 0 && p.tag == 8 && !p.tag14 && p.totalBits == 21, "gh/one1", "k0 tie beats tag14 (21 bits)");
    }
    {
        uint8_t u[16] = {}; u[0] = 200;
        // fixed w=8 ->128; k0=216; k1=132; k2=98; k3=89; k4=92; k5=102; tag14 = 12+15 = 27
        GhPlan p = analyzeGh(u, 16);
        C.ck(p.tag14 && p.tag == 14 && p.totalBits == 31, "gh/200", "tag14 beats k<=5 (31 bits)");
    }
    {
        uint8_t u[16] = {}; u[0] = 4;
        // fixed w=3 -> 48; k0=20; tag14=12+15=27 -> k0 wins
        GhPlan p = analyzeGh(u, 16);
        C.ck(p.riceK == 0 && p.tag == 8 && p.totalBits == 24, "gh/4", "k0 beats tag14 for sparse u=4");
    }
    {
        uint8_t u[16]; std::memset(u, 2, 16);
        // fixed w=2 -> 32; k0=16+32=48; tag14=16*3=48 -> fixed wins
        GhPlan p = analyzeGh(u, 16);
        C.ck(!p.tag14 && p.riceK == -1 && p.tag == 1 && p.width == 2 && p.totalBits == 36, "gh/all2", "fixed w=2 wins");
    }
    {
        // n=1..15 all zero: fixed0 4 bits; u=5: fixed w=3 n*3 vs k0 n+5 vs tag14 12+(n-1) -> check at least fixed0
        uint8_t u[16] = {};
        for (int n = 1; n <= 15; ++n) {
            GhPlan p = analyzeGh(u, n);
            C.ck(p.tag == 0 && p.totalBits == 4, "gh/shortzero", "n=" + std::to_string(n));
        }
        uint8_t v[1] = {5};
        GhPlan p = analyzeGh(v, 1);
        // n=1: fixed w=3 -> 3; k0: 1+5=6; tag14:12 -> fixed 3
        C.ck(p.tag == 2 && p.width == 3 && p.totalBits == 7, "gh/n1u5", "fixed w=3 is tag 2 (7 bits)");
    }
    std::printf("[gh-planner] checks=%lld failures=%lld\n", C.checks - c0, C.failures);
}

// RowSource audit: exact order/lengths, each byte handed out once; count reads.
struct AuditSource : RowSource {
    const uint8_t* raw;
    size_t size;
    size_t pos = 0;
    uint32_t W, H;
    std::vector<size_t> expect;
    size_t calls = 0;
    AuditSource(const uint8_t* r, size_t n, uint32_t w, uint32_t h) : raw(r), size(n), W(w), H(h) {
        const uint32_t cw = (w + 1u) / 2u, ch = (h + 1u) / 2u;
        expect.insert(expect.end(), h, (size_t)w);
        expect.insert(expect.end(), ch, (size_t)cw);
        expect.insert(expect.end(), ch, (size_t)cw);
        expect.insert(expect.end(), h, (size_t)w);
    }
    bool read(uint8_t* dst, size_t len) override {
        if (calls >= expect.size() || len != expect[calls]) return false;
        if (pos + len > size) return false;
        std::memcpy(dst, raw + pos, len);
        pos += len;
        ++calls;
        return true;
    }
};
static void test_single_read_audit() {
    const long long c0 = C.checks;
    for (auto wh : {std::pair<uint32_t, uint32_t>{17, 5}, {65, 65}, {33, 3}}) {
        const uint32_t W = wh.first, H = wh.second;
        std::vector<uint8_t> raw, st;
        make_yuva(W, H, 0, raw);
        AuditSource src(raw.data(), raw.size(), W, H);
        VectorByteSink sink;
        YuvaStats es;
        const Status e = encodeYuva10(W, H, src, sink, &es);
        const uint32_t cw = (W + 1u) / 2u, ch = (H + 1u) / 2u;
        C.ck(e == OK, "audit/" + std::to_string(W) + "x" + std::to_string(H), "encode OK");
        C.ck(src.calls == (size_t)(2u * H + 2u * ch), "audit", "exact number of row reads (Y,U,V,A)");
        C.ck(src.pos == raw.size(), "audit", "consumed every raw byte once");
        C.ck(es.payloadBits == get64le(sink.data.data() + sink.data.size() - 12), "audit", "payload bits tail");
    }
    std::printf("[audit] checks=%lld failures=%lld\n", C.checks - c0, C.failures);
}

struct V1Source : qna9::RowSource {
    const uint8_t* raw; size_t size; size_t pos = 0;
    V1Source(const uint8_t* r, size_t n) : raw(r), size(n) {}
    bool read(uint8_t* dst, size_t len) override {
        if (pos + len > size) return false;
        std::memcpy(dst, raw + pos, len); pos += len; return true;
    }
};
struct V1Sink : qna9::ByteSink {
    std::vector<uint8_t> data;
    bool write(const uint8_t* p, size_t n) override { data.insert(data.end(), p, p + n); return true; }
};

static std::vector<uint8_t> build_v2(uint32_t W, uint32_t H, const std::vector<int>& bits) {
    std::vector<uint8_t> s(20, 0);
    put_qna9v2_header(s.data(), W, H);
    const uint64_t nb = bits.size();
    const size_t nbytes = (size_t)((nb + 7u) / 8u);
    s.resize(20 + nbytes + 12, 0);
    for (uint64_t i = 0; i < nb; ++i) if (bits[(size_t)i]) s[20 + (size_t)(i >> 3)] |= (uint8_t)(1u << (i & 7u));
    put64le(s.data() + 20 + nbytes, nb);
    put32le(s.data() + 20 + nbytes + 8, crc32_ieee(s.data() + 20, nbytes));
    return s;
}

static void test_errors() {
    const long long c0 = C.checks;
    // header/CRC/capacity/trailing on a valid stream
    {
        std::vector<uint8_t> raw, st, dec;
        make_yuva(17, 5, 0, raw);
        C.ck(encode_yuva10_buffer(raw.data(), raw.size(), 17, 5, st) == OK, "err", "encode");
        size_t need = 0;
        C.ck(decodeYuva10(st.data(), st.size(), nullptr, 0, &need, nullptr) == ERR_CAPACITY && need == raw.size(), "err", "capacity query");
        C.ck(decodeYuva10(st.data(), st.size(), dec.data(), 0, &need, nullptr) == ERR_CAPACITY, "err", "cap 0");
        std::vector<uint8_t> small(raw.size() - 1);
        C.ck(decodeYuva10(st.data(), st.size(), small.data(), small.size(), &need, nullptr) == ERR_CAPACITY, "err", "cap raw-1");
        C.ck(decodeYuva10(nullptr, 0, nullptr, 0, nullptr, nullptr) == ERR_ARG, "err", "null stream");
        C.ck(decodeYuva10(st.data(), 0, small.data(), small.size(), nullptr, nullptr) == ERR_TRUNCATED, "err", "0 len");
        C.ck(decodeYuva10(st.data(), 19, small.data(), small.size(), nullptr, nullptr) == ERR_TRUNCATED, "err", "19 len");
        C.ck(decodeYuva10(st.data(), 31, small.data(), small.size(), nullptr, nullptr) == ERR_TRUNCATED, "err", "31 len");
        C.ck(decodeYuva10(st.data(), st.size() - 1, dec.data(), dec.size(), nullptr, nullptr) == ERR_TRUNCATED, "err", "cut last byte -> truncated");
        auto fix_crc = [](std::vector<uint8_t>& s) { put32le(s.data() + 16, crc32_ieee(s.data(), 16)); };
        std::vector<uint8_t> bad = st; bad[0] = 'X';
        C.ck(decodeYuva10(bad.data(), bad.size(), dec.data(), dec.size(), nullptr, nullptr) == ERR_MAGIC, "err", "magic");
        bad = st; bad[16] ^= 1u;
        C.ck(decodeYuva10(bad.data(), bad.size(), dec.data(), dec.size(), nullptr, nullptr) == ERR_HEADER_CRC, "err", "header crc");
        bad = st; bad[4] = 1u; fix_crc(bad);
        C.ck(decodeYuva10(bad.data(), bad.size(), dec.data(), dec.size(), nullptr, nullptr) == ERR_VERSION, "err", "version=1 rejected");
        bad = st; bad[4] = 3u; fix_crc(bad);
        C.ck(decodeYuva10(bad.data(), bad.size(), dec.data(), dec.size(), nullptr, nullptr) == ERR_VERSION, "err", "version=3 rejected");
        bad = st; bad[5] = 0u; fix_crc(bad);
        C.ck(decodeYuva10(bad.data(), bad.size(), dec.data(), dec.size(), nullptr, nullptr) == ERR_LAYOUT, "err", "layout=0 rejected");
        bad = st; bad[5] = 2u; fix_crc(bad);
        C.ck(decodeYuva10(bad.data(), bad.size(), dec.data(), dec.size(), nullptr, nullptr) == ERR_LAYOUT, "err", "layout=2 rejected");
        for (unsigned fv : {0u, 1u, 2u, 3u, 4u, 5u, 6u, 8u, 0x0Fu, 0xFFu}) {
            bad = st; bad[6] = (uint8_t)fv; fix_crc(bad);
            C.ck(decodeYuva10(bad.data(), bad.size(), dec.data(), dec.size(), nullptr, nullptr) == ERR_FLAGS, "err", "flags " + std::to_string(fv) + " rejected");
        }
        bad = st; bad[7] = 19u; fix_crc(bad);
        C.ck(decodeYuva10(bad.data(), bad.size(), dec.data(), dec.size(), nullptr, nullptr) == ERR_HEADER_BYTES, "err", "header bytes 19");
        bad = st; bad[7] = 21u; fix_crc(bad);
        C.ck(decodeYuva10(bad.data(), bad.size(), dec.data(), dec.size(), nullptr, nullptr) == ERR_HEADER_BYTES, "err", "header bytes 21");
        bad = st; put32le(bad.data() + 8, 0u); fix_crc(bad);
        C.ck(decodeYuva10(bad.data(), bad.size(), dec.data(), dec.size(), nullptr, nullptr) == ERR_DIMENSIONS, "err", "width 0");
        bad = st; put32le(bad.data() + 8, (1u << 24) + 1u); fix_crc(bad);
        C.ck(decodeYuva10(bad.data(), bad.size(), dec.data(), dec.size(), nullptr, nullptr) == ERR_DIMENSIONS, "err", "width over max");
        bad = st; bad[20] ^= 0x01u;
        C.ck(decodeYuva10(bad.data(), bad.size(), dec.data(), dec.size(), nullptr, nullptr) == ERR_PAYLOAD_CRC, "err", "payload crc");
        bad = st; bad.insert(bad.end() - 12, 0u);  // extra payload byte before the original tail
        C.ck(decodeYuva10(bad.data(), bad.size(), dec.data(), dec.size(), nullptr, nullptr) == ERR_TRAILING, "err", "trailing byte rejected");
        bad = st; put64le(bad.data() + bad.size() - 12, (uint64_t)-1);
        C.ck(decodeYuva10(bad.data(), bad.size(), dec.data(), dec.size(), nullptr, nullptr) == ERR_OVERFLOW, "err", "payload_bits overflow");
        bad = st; put64le(bad.data() + bad.size() - 12, get64le(st.data() + st.size() - 12) + 8u);
        C.ck(decodeYuva10(bad.data(), bad.size(), dec.data(), dec.size(), nullptr, nullptr) != OK, "err", "bogus payload_bits rejected");
        // header magic of other formats
        for (const char* mg : {"QNRG", "QNRY", "QNY8", "QNY9", "QNC2"}) {
            bad = st; std::memcpy(bad.data(), mg, 4); fix_crc(bad);
            C.ck(decodeYuva10(bad.data(), bad.size(), dec.data(), dec.size(), nullptr, nullptr) == ERR_MAGIC, "err", std::string("magic ") + mg + " rejected");
        }
        C.ck(encode_yuva10_buffer(raw.data(), raw.size() - 1, 17, 5, st) == ERR_RAW_SIZE, "err", "raw size");
        C.ck(encode_yuva10_buffer(nullptr, raw.size(), 17, 5, st) == ERR_ARG, "err", "null raw");
        C.ck(encode_yuva10_buffer(raw.data(), raw.size(), 0, 5, st) == ERR_ARG, "err", "width 0 encode");
    }
    // crafted v2 payloads
    {
        std::vector<uint8_t> raw, dec;
        make_yuva(16, 2, 0, raw);
        dec.assign(raw.size(), 0);
        // UP prefix on first row: 1111 1 0000 -> ERR_PREFIX
        {
            std::vector<int> v = {1,1,1,1,1, 0,0,0,0};
            auto s = build_v2(16, 2, v);
            C.ck(decodeYuva10(s.data(), s.size(), dec.data(), dec.size(), nullptr, nullptr) == ERR_PREFIX, "err/syntax", "UP on first row");
        }
        // RUN crossing row: tag1111 ext0 count=1 => 2 > 1 full block -> ERR_RUN
        {
            std::vector<int> v(13, 0);
            for (int i = 0; i < 4; ++i) v[i] = 1;
            v[4] = 0; v[5] = 1;
            auto s = build_v2(16, 2, v);
            C.ck(decodeYuva10(s.data(), s.size(), dec.data(), dec.size(), nullptr, nullptr) == ERR_RUN, "err/syntax", "RUN crosses row");
        }
        // nested tag: row0 zero block; row1 flag0 + UP prefix + nested tag15 -> ERR_NESTED
        {
            std::vector<int> v;
            for (int i = 0; i < 4; ++i) v.push_back(0);
            v.push_back(0);
            for (int i = 0; i < 5; ++i) v.push_back(1);
            for (int i = 0; i < 4; ++i) v.push_back(1);
            auto s = build_v2(16, 2, v);
            C.ck(decodeYuva10(s.data(), s.size(), dec.data(), dec.size(), nullptr, nullptr) == ERR_NESTED, "err/syntax", "nested tag15");
        }
        // tag14 escape with u<4 -> ERR_TAG14_CANONICAL: tag14 then 4 zeros + 8-bit 3
        {
            std::vector<int> v = {0,1,1,1};  // tag 14 LSB-first
            for (int i = 0; i < 4; ++i) v.push_back(0);
            for (int i = 0; i < 8; ++i) v.push_back((3 >> i) & 1);
            // rest zeros enough
            for (int i = 0; i < 64; ++i) v.push_back(0);
            auto s = build_v2(16, 1, v);
            C.ck(decodeYuva10(s.data(), s.size(), dec.data(), dec.size(), nullptr, nullptr) == ERR_TAG14_CANONICAL, "err/syntax", "noncanonical tag14 u=3");
        }
        // tag14 escape with u=4 is canonical: tag14 + 0000 + 8-bit 4 then 15 x '1' -> decodes Y row [first=2? u=4 -> d=2]
        {
            std::vector<int> v = {0,1,1,1};
            for (int i = 0; i < 4; ++i) v.push_back(0);
            for (int i = 0; i < 8; ++i) v.push_back((4 >> i) & 1);
            for (int i = 0; i < 15; ++i) v.push_back(1);
            // U 8-wide zero short tail: tag0000
            for (int i = 0; i < 4; ++i) v.push_back(0);
            for (int i = 0; i < 4; ++i) v.push_back(0);
            for (int i = 0; i < 4; ++i) v.push_back(0);
            auto s = build_v2(16, 1, v);
            const Status st = decodeYuva10(s.data(), s.size(), dec.data(), dec.size(), nullptr, nullptr);
            C.ck(st == OK && dec[0] == 2 && dec[15] == 2 && dec[16] == 0 && dec[32] == 0, "err/syntax", "canonical tag14 u=4 accepted");
        }
        // overlong unary: tag8 (Rice k=0) + 256 zeros -> ERR_BITS
        {
            std::vector<int> v = {0,0,0,1};  // tag 8
            for (int i = 0; i < 260; ++i) v.push_back(0);
            auto s = build_v2(16, 1, v);
            C.ck(decodeYuva10(s.data(), s.size(), dec.data(), dec.size(), nullptr, nullptr) == ERR_BITS, "err/syntax", "overlong unary q>255");
        }
        // Rice k=5 (tag13) q=8 -> u=256 -> ERR_BITS
        {
            std::vector<int> v = {1,0,1,1};  // tag 13 LSB-first
            for (int i = 0; i < 8; ++i) v.push_back(0);
            v.push_back(1);
            for (int i = 0; i < 5; ++i) v.push_back(0);
            for (int i = 0; i < 64; ++i) v.push_back(0);
            auto s = build_v2(16, 1, v);
            C.ck(decodeYuva10(s.data(), s.size(), dec.data(), dec.size(), nullptr, nullptr) == ERR_BITS, "err/syntax", "u>255 rejected");
        }
        // RUN in tail (no remaining full blocks) -> ERR_RUN: W=17,H=1, first full zero tag0000, then 1111 0 count=1
        {
            std::vector<int> v = {0,0,0,0};
            for (int i = 0; i < 4; ++i) v.push_back(1);
            v.push_back(0);
            v.push_back(0);  // count-1 = 0 -> count 1
            v.push_back(0);
            auto s = build_v2(17, 1, v);
            C.ck(decodeYuva10(s.data(), s.size(), dec.data(), dec.size(), nullptr, nullptr) == ERR_RUN, "err/syntax", "RUN in short tail rejected");
        }
    }
    // nonzero padding / payload_bits mismatch
    {
        std::vector<uint8_t> s(20 + 1 + 12, 0);
        put_qna9v2_header(s.data(), 1, 1);
        put64le(s.data() + 21, 4);
        s[20] = 0x80u;  // payload_bits=4 -> high 4 bits must be 0
        put32le(s.data() + 21 + 8, crc32_ieee(s.data() + 20, 1));
        std::vector<uint8_t> raw(4, 0);
        C.ck(decodeYuva10(s.data(), s.size(), raw.data(), raw.size(), nullptr, nullptr) == ERR_PADDING, "err", "nonzero padding");
        s[20] = 0x00u; put32le(s.data() + 21 + 8, crc32_ieee(s.data() + 20, 1));
        // payload_bits=4 but W=1,H=1 needs 4 planes x 4 bits = 16 bits -> ERR_BITS
        C.ck(decodeYuva10(s.data(), s.size(), raw.data(), raw.size(), nullptr, nullptr) == ERR_BITS, "err", "payload_bits too small -> ERR_BITS");
    }
    std::printf("[errors] checks=%lld failures=%lld\n", C.checks - c0, C.failures);
}

static void test_version_rejection() {
    const long long c0 = C.checks;
    std::vector<uint8_t> raw;
    make_yuva(33, 7, 0, raw);
    // v1 actual stream from the untouched alpha9 codec
    V1Source src(raw.data(), raw.size());
    V1Sink sink;
    const qna9::Status v1e = qna9::encodeYuva9(33, 7, src, sink);
    C.ck(v1e == qna9::OK && sink.data.size() > 32, "ver", "v1 alpha9 real encode");
    C.ck(sink.data[4] == 1 && sink.data[5] == 1 && sink.data[6] == 0x01, "ver", "v1 header is version1/layout1/flags1");
    std::vector<uint8_t> dec;
    const Status ne = decode_yuva10_alloc(sink.data.data(), sink.data.size(), dec);
    C.ck(ne == ERR_VERSION, "ver", "new v2 decoder rejects real v1 YUVA stream (ERR_VERSION)");
    // v1 header patched to version=2, CRC fixed: layout=1 flags=1 -> ERR_FLAGS (not silently parsed)
    std::vector<uint8_t> patched = sink.data;
    patched[4] = 2u; put32le(patched.data() + 16, crc32_ieee(patched.data(), 16));
    C.ck(decode_yuva10_alloc(patched.data(), patched.size(), dec) == ERR_FLAGS, "ver", "v1 payload + version=2 CRC-fixed -> ERR_FLAGS");
    // v2 real stream
    std::vector<uint8_t> st;
    C.ck(encode_yuva10_buffer(raw.data(), raw.size(), 33, 7, st) == OK, "ver", "v2 encode");
    uint8_t* out = nullptr;
    size_t outlen = 0;
    const qna9::Status old_e = qna9::decodeYuva9(st.data(), st.size(), out, 0, &outlen, nullptr);
    C.ck(old_e == qna9::ERR_VERSION, "ver", "untouched v1 decoder rejects real v2 stream (ERR_VERSION)");
    // v2 header with version=1 + CRC fixed: v1 decoder passes version/layout/header but flags=0x07 -> ERR_FLAGS
    patched = st; patched[4] = 1u; put32le(patched.data() + 16, crc32_ieee(patched.data(), 16));
    C.ck(qna9::decodeYuva9(patched.data(), patched.size(), out, 0, &outlen, nullptr) == qna9::ERR_FLAGS, "ver", "v2 payload + version=1 -> old decoder ERR_FLAGS");
    // v1 RGBA32 stream (layout 0) rejected by v2 decoder at version first
    std::vector<uint8_t> rgba_v1(32, 0);
    qna9::put_qna9_header(rgba_v1.data(), qna9::LAYOUT_RGBA32, 1, 1);
    C.ck(decode_yuva10_alloc(rgba_v1.data(), rgba_v1.size(), dec) == ERR_VERSION, "ver", "v1 RGBA32 header rejected (ERR_VERSION)");
    // pure v1 header with version=2, layout=0 -> ERR_LAYOUT
    patched = rgba_v1; patched[4] = 2u; patched[6] = 0x07u; put32le(patched.data() + 16, crc32_ieee(patched.data(), 16));
    C.ck(decode_yuva10_alloc(patched.data(), patched.size(), dec) == ERR_LAYOUT, "ver", "version2 layout0 rejected (ERR_LAYOUT)");
    // old v1 decoder accepts the real v1 stream unchanged (sanity)
    std::vector<uint8_t> dec1;
    uint32_t dw = 0, dh = 0;
    const qna9::Status v1d = qna9::decodeYuva9(sink.data.data(), sink.data.size(), nullptr, 0, &outlen, nullptr);
    C.ck(v1d == qna9::ERR_CAPACITY && outlen == raw.size(), "ver", "v1 decoder capacity query");
    dec1.assign(outlen, 0);
    C.ck(qna9::decodeYuva9(sink.data.data(), sink.data.size(), dec1.data(), dec1.size(), &outlen, nullptr) == qna9::OK && dec1 == raw, "ver", "v1 stream still roundtrips on v1 decoder");
    std::printf("[version] checks=%lld failures=%lld\n", C.checks - c0, C.failures);
}

static void test_truncation() {
    const long long c0 = C.checks;
    static const uint32_t sz[][2] = {{9, 3}, {17, 5}, {33, 7}};
    for (size_t s = 0; s < 3; ++s) {
        std::vector<uint8_t> raw, st, dec;
        make_yuva(sz[s][0], sz[s][1], 0, raw);
        if (encode_yuva10_buffer(raw.data(), raw.size(), sz[s][0], sz[s][1], st) != OK) { C.ck(false, "trunc", "enc"); continue; }
        dec.assign(raw.size(), 0);
        for (size_t cut = 0; cut < st.size(); ++cut) {
            const Status e = decodeYuva10(st.data(), cut, dec.data(), dec.size(), nullptr, nullptr);
            C.ck(e != OK, "trunc/" + std::to_string(sz[s][0]) + "x" + std::to_string(sz[s][1]) + "/cut" + std::to_string(cut), "strict prefix rejected");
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
    test_gh_planner();
    test_tag14_witness();
    test_matrix();
    test_single_read_audit();
    test_errors();
    test_version_rejection();
    test_truncation();
    std::printf("\n===== yuva10_test summary =====\nchecks=%lld failures=%lld\n", C.checks, C.failures);
    for (size_t i = 0; i < C.msgs.size() && i < 15; ++i) std::printf("  - %s\n", C.msgs[i].c_str());
    if (!out.empty()) {
        FILE* f = std::fopen(out.c_str(), "wb");
        if (f) {
            std::fprintf(f, "{\n  \"schema\": \"qoi-next-yuva10-verification-v1\",\n  \"checks\": %lld, \"failures\": %lld,\n  \"messages\": [", C.checks, C.failures);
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
