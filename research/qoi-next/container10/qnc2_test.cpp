#include "qnc2.hpp"
#include <cstdio>
#include <cstdarg>
#include <vector>
#include <string>
#include <algorithm>
#include <utility>
using namespace qnc2;

static int g_checks = 0, g_fail = 0;
static void check(bool ok, const char* fmt, ...) {
    ++g_checks;
    if (!ok) {
        ++g_fail;
        va_list ap; va_start(ap, fmt);
        std::printf("FAIL: "); std::vprintf(fmt, ap); std::printf("\n");
        va_end(ap);
    }
}
static uint32_t g_rng = 0x12345678u;
static uint32_t rnd() { g_rng ^= g_rng << 13; g_rng ^= g_rng >> 17; g_rng ^= g_rng << 5; return g_rng; }

static std::vector<uint8_t> makeRaw(uint32_t W, uint32_t H, int pattern) {
    const uint32_t cw = (W + 1u) / 2u, ch = (H + 1u) / 2u;
    const size_t ys = (size_t)W * H, cs = (size_t)cw * ch;
    std::vector<uint8_t> r(ys + 2u * cs + ys, 0u);
    uint8_t* Y = r.data(); uint8_t* U = Y + ys; uint8_t* V = U + cs; uint8_t* A = V + cs;
    for (uint32_t y = 0; y < H; ++y) for (uint32_t x = 0; x < W; ++x) {
        size_t i = (size_t)y * W + x; uint8_t v = 0;
        switch (pattern) {
        case 0: v = 0; break;
        case 1: v = (uint8_t)(x * 3 + y * 5 + 7); break;
        case 2: v = (uint8_t)((y / 3) * 37 + (x / 7) * 11); break;
        case 3: v = (uint8_t)((y % 5 == 0) ? 90 : ((y % 5 == 1) ? 90 : 20)); break;
        case 4: v = (uint8_t)(((y % 16) == 0) ? 0 : ((y % 16) == 1) ? 35 : 0); break;
        case 5: v = (uint8_t)(rnd() & 255u); break;
        case 6: v = (uint8_t)(((x + y) & 1) ? 200 : 55); break;
        case 7: v = (uint8_t)((x == 0) ? (y & 255u) : 0); break;
        case 8: v = (uint8_t)((x * 17u + y * 29u) & 0x0Fu); break;
        case 9: v = 200; if (y == H / 2 && x == W - 1) v = 201; break;
        case 10: v = (uint8_t)((y % 2 == 0) ? (x & 255u) : (x & 255u)); break;
        default: v = (uint8_t)((x * 7u + y * 13u) ^ 0x5Au); break;
        }
        Y[i] = v;
        A[i] = (uint8_t)(0x80u + ((x + y) & 31u));
        if (pattern == 0) { Y[i] = 0; A[i] = 0; }
        if (pattern == 2) { A[i] = (uint8_t)((y / 3) * 37 + (x / 7) * 11); }
        if (pattern == 4) { A[i] = (y < H / 2) ? 0 : (uint8_t)((x + y) & 255u); }
        if (pattern == 7) { A[i] = (y == 0) ? 0 : (uint8_t)(y & 7u); }
        if (pattern == 9) { Y[i] = 77; A[i] = 128; }
    }
    for (uint32_t y = 0; y < ch; ++y) for (uint32_t x = 0; x < cw; ++x) {
        size_t i = (size_t)y * cw + x;
        U[i] = (uint8_t)(pattern == 0 ? 0 : (x * 2u + y * 3u + 9u));
        V[i] = (uint8_t)(pattern == 0 ? 0 : (x * 5u + y * 7u + 21u));
        if (pattern == 2) { U[i] = (uint8_t)(y * 37); V[i] = (uint8_t)(y * 37); }
        if (pattern == 9) { U[i] = 84; V[i] = 255; }
        if (pattern == 7) { U[i] = 17; V[i] = 18; }
    }
    if (pattern == 7) { for (uint32_t y = 0; y < H; ++y) std::memset(Y + (size_t)y * W, 0, W); }
    return r;
}

struct BitApp {
    std::vector<uint8_t> bytes; uint64_t acc = 0; int nbits = 0;
    void put(uint32_t v, int n) {
        if (n <= 0) return;
        acc |= ((uint64_t)v & (n >= 32 ? 0xFFFFFFFFull : ((1ull << n) - 1ull))) << nbits;
        nbits += n;
        while (nbits >= 8) { bytes.push_back((uint8_t)(acc & 0xFF)); acc >>= 8; nbits -= 8; }
    }
    void flush() { if (nbits > 0) { bytes.push_back((uint8_t)(acc & 0xFF)); acc = 0; nbits = 0; } }
};
static std::vector<uint8_t> mkStreamBits(uint8_t flags, uint32_t W, uint32_t H, const std::vector<int>& bits) {
    std::vector<uint8_t> out(kMagic, kMagic + 4);
    out.push_back(flags); appendUleb(out, W); appendUleb(out, H);
    BitWriter bw(out);
    for (int b : bits) bw.put((uint32_t)(b & 1), 1);
    bw.flush();
    uint32_t crc = crc32_ieee(out.data(), out.size());
    out.push_back((uint8_t)crc); out.push_back((uint8_t)(crc >> 8)); out.push_back((uint8_t)(crc >> 16)); out.push_back((uint8_t)(crc >> 24));
    return out;
}
static void fixCrc(std::vector<uint8_t>& s) {
    uint32_t crc = crc32_ieee(s.data(), s.size() - 4);
    const size_t n = s.size();
    s[n - 4] = (uint8_t)crc; s[n - 3] = (uint8_t)(crc >> 8); s[n - 2] = (uint8_t)(crc >> 16); s[n - 1] = (uint8_t)(crc >> 24);
}
static void pushLsb(std::vector<int>& bits, uint32_t v, int n) {
    for (int i = 0; i < n; ++i) bits.push_back((int)((v >> i) & 1u));
}
static void pushGamma(std::vector<int>& bits, uint32_t n) {
    uint32_t t = n; int k = 0;
    while (t > 1u) { t >>= 1; ++k; }
    for (int i = 0; i < k; ++i) bits.push_back(0);
    for (int i = k; i >= 0; --i) bits.push_back((int)((n >> i) & 1u));
}
struct EncRes { std::vector<uint8_t> s; Stats st; };
static Status encOne(const std::vector<uint8_t>& raw, uint32_t W, uint32_t H, bool rowRun, EncRes& e, uint64_t* calls = nullptr, uint64_t* bytes = nullptr) {
    MemoryRowSource src(raw.data(), raw.size());
    Status s = encodeYuva(src, W, H, rowRun, e.s, &e.st);
    if (calls) *calls = src.calls;
    if (bytes) *bytes = src.bytes;
    return s;
}
static Status decOne(const std::vector<uint8_t>& s, uint32_t W, uint32_t H, std::vector<uint8_t>& raw) {
    (void)W; (void)H;
    raw.assign((size_t)3 * 1024 * 1024, 0xAB);
    size_t rl = 0; Status st = decode(s.data(), s.size(), raw.data(), raw.size(), &rl);
    if (st == OK) raw.resize(rl);
    return st;
}

static void testRoundtripMatrix() {
    const uint32_t sizes[][2] = {{1,1},{1,7},{2,2},{3,5},{7,3},{15,1},{16,16},{17,5},{31,9},{32,32},{33,17},{47,29},{64,33},{96,96},{127,65},{128,128},{129,15},{255,17},{256,256},{284,284}};
    for (auto& wh : sizes) {
        const uint32_t W = wh[0], H = wh[1];
        for (int pat = 0; pat < 12; ++pat) {
            std::vector<uint8_t> raw = makeRaw(W, H, pat);
            for (int rr = 0; rr < 2; ++rr) {
                EncRes e; uint64_t calls = 0, bytes = 0;
                Status s = encOne(raw, W, H, rr != 0, e, &calls, &bytes);
                check(s == OK, "matrix enc W=%u H=%u pat=%d rr=%d st=%d", W, H, pat, rr, (int)s);
                if (s != OK) continue;
                const uint32_t ch = (H + 1u) / 2u;
                check(calls == 2u * (uint64_t)H + 2u * (uint64_t)ch, "row call count W=%u H=%u rr=%d calls=%llu", W, H, rr, (unsigned long long)calls);
                check(bytes == raw.size(), "byte read count W=%u H=%u rr=%d bytes=%llu raw=%zu", W, H, rr, (unsigned long long)bytes, raw.size());
                const Stats& st = e.st;
                check(st.header_bytes >= 7u && st.header_bytes <= 11u, "header length %u", st.header_bytes);
                check(st.payload_bytes == (st.payload_bits + 7u) / 8u, "payload bytes");
                check(st.pad_bits < 8u && st.pad_bits == st.payload_bytes * 8u - st.payload_bits, "pad bits");
                check(st.plane_bits[0] + st.plane_bits[1] + st.plane_bits[2] + st.plane_bits[3] == st.payload_bits, "plane sum");
                check(st.total_bytes == st.header_bytes + st.payload_bytes + 4u && st.total_bytes == e.s.size(), "total size");
                if (rr) {
                    check(st.const_rows + st.repeat_rows + st.coded_rows == 2u * (uint64_t)H + 2u * (uint64_t)ch, "row coverage W=%u H=%u pat=%d", W, H, pat);
                }
                Header h; Status hs = parseHeader(e.s.data(), e.s.size(), &h);
                check(hs == OK && h.header_bytes == st.header_bytes && h.raw_bytes == raw.size(), "parseHeader W=%u H=%u pat=%d rr=%d hs=%d hb=%u raw=%llu", W, H, pat, rr, (int)hs, h.header_bytes, (unsigned long long)h.raw_bytes);
                std::vector<uint8_t> dec; Status ds = decOne(e.s, W, H, dec);
                check(ds == OK, "matrix dec W=%u H=%u pat=%d rr=%d ds=%d", W, H, pat, rr, (int)ds);
                if (ds == OK) check(dec == raw, "matrix roundtrip W=%u H=%u pat=%d rr=%d", W, H, pat, rr);
            }
        }
    }
}

static void testPureColors() {
    const uint8_t vals[][4] = {{0,0,0,0},{76,84,255,128},{255,255,255,255},{1,2,3,4},{0,128,128,0}};
    for (auto& v : vals) {
        std::vector<uint8_t> raw = makeRaw(256, 256, 9);
        // override all four planes with constant values
        const size_t ys = 256u * 256u, cs = 128u * 128u;
        std::fill(raw.begin(), raw.begin() + ys, v[0]);
        std::fill(raw.begin() + ys, raw.begin() + ys + cs, v[1]);
        std::fill(raw.begin() + ys + cs, raw.begin() + ys + 2u * cs, v[2]);
        std::fill(raw.begin() + ys + 2u * cs, raw.end(), v[3]);
        EncRes e; Status s = encOne(raw, 256, 256, true, e);
        check(s == OK, "pure enc");
        check(e.s.size() == 26u, "pure rowrun total=%zu expected 26", e.s.size());
        check(e.st.payload_bits == 104u && e.st.payload_bytes == 13u && e.st.header_bytes == 9u, "pure bits=%llu bytes=%llu hdr=%u", (unsigned long long)e.st.payload_bits, (unsigned long long)e.st.payload_bytes, e.st.header_bytes);
        check(e.st.const_runs == 4u && e.st.const_rows == 768u && e.st.coded_rows == 0u && e.st.repeat_runs == 0u, "pure stats");
        check(e.st.plane_bits[0] == 27u && e.st.plane_bits[1] == 25u && e.st.plane_bits[2] == 25u && e.st.plane_bits[3] == 27u, "pure plane bits %llu %llu %llu %llu", (unsigned long long)e.st.plane_bits[0], (unsigned long long)e.st.plane_bits[1], (unsigned long long)e.st.plane_bits[2], (unsigned long long)e.st.plane_bits[3]);
        std::vector<uint8_t> dec; Status ds = decOne(e.s, 256, 256, dec);
        check(ds == OK && dec == raw, "pure roundtrip ds=%d", (int)ds);
        EncRes b; Status bs = encOne(raw, 256, 256, false, b);
        check(bs == OK, "pure baseline enc");
        std::vector<uint8_t> bd; Status bds = decOne(b.s, 256, 256, bd);
        check(bds == OK && bd == raw, "pure baseline roundtrip");
        std::printf("pure Y=%u U=%u V=%u A=%u: rowrun=%zu B baseline=%zu B baseline_bits=%llu\n", v[0], v[1], v[2], v[3], e.s.size(), b.s.size(), (unsigned long long)b.st.payload_bits);
    }
}

static void testRunBoundaries() {
    // Extreme heights/widths exercise gamma(65536/32768) and 3-byte ULEB128.
    {
        uint32_t W = 1, H = 65536; std::vector<uint8_t> raw = makeRaw(W, H, 9);
        EncRes e; Status s = encOne(raw, W, H, true, e); check(s == OK, "tall enc %d", (int)s);
        std::vector<uint8_t> dec; Status ds = decOne(e.s, W, H, dec); check(ds == OK && dec == raw, "tall roundtrip ds=%d", (int)ds);
        std::printf("W=1 H=65536 constant: %zu B payload_bits=%llu\n", e.s.size(), (unsigned long long)e.st.payload_bits);
    }
    {
        uint32_t W = 65536, H = 1; std::vector<uint8_t> raw = makeRaw(W, H, 9);
        EncRes e; Status s = encOne(raw, W, H, true, e); check(s == OK, "wide enc %d", (int)s);
        std::vector<uint8_t> dec; Status ds = decOne(e.s, W, H, dec); check(ds == OK && dec == raw, "wide roundtrip ds=%d", (int)ds);
        std::printf("W=65536 H=1 constant: %zu B payload_bits=%llu\n", e.s.size(), (unsigned long long)e.st.payload_bits);
    }
    {
        uint32_t W = 16, H = 6; std::vector<uint8_t> raw = makeRaw(W, H, 0);
        // rows [0,0,0,5,5,9] for all four planes (make simple constants; Y/U/V/A widths differ for U/V).
        for (int y = 0; y < (int)H; ++y) { uint8_t v = (y < 3) ? 0 : (y < 5 ? 5 : 9); std::memset(raw.data() + (size_t)y * W, v, W); }
        // Just overwrite U/V/A with any valid content is fine for codec (we only exercise Y rows pattern).
        EncRes e; Status s = encOne(raw, W, H, true, e); check(s == OK, "run boundary enc");
        std::vector<uint8_t> dec; Status ds = decOne(e.s, W, H, dec); check(ds == OK && dec == raw, "run boundary roundtrip");
    }
}

static void testNegatives() {
    // A valid small baseline stream as a template.
    std::vector<uint8_t> raw = makeRaw(16, 16, 2);
    EncRes e; Status es = encOne(raw, 16, 16, true, e); check(es == OK, "neg template enc");
    const std::vector<uint8_t> valid = e.s;
    std::vector<uint8_t> out(1 << 20);
    check(decode(nullptr, 10, out.data(), out.size()) == ERR_ARG, "null stream");
    for (size_t n = 0; n < 4; ++n) check(decode(valid.data(), n, out.data(), out.size()) == ERR_TRUNCATED, "short <4 n=%zu", n);
    { std::vector<uint8_t> s = valid; s[0] = 'Q'; s[1] = 'N'; s[2] = 'A'; s[3] = '9'; check(decode(s.data(), s.size(), out.data(), out.size()) == ERR_LEGACY, "legacy magic"); }
    { std::vector<uint8_t> s = valid; s[0] = 'X'; check(decode(s.data(), s.size(), out.data(), out.size()) == ERR_MAGIC, "bad magic"); }
    { for (size_t n = 4; n < valid.size() && n < 12; ++n) check(decode(valid.data(), n, out.data(), out.size()) != OK, "truncated header n=%zu", n); }
    { Header hh; Status p = parseHeader(valid.data(), 4, &hh); check(p == ERR_TRUNCATED, "parseHeader short4"); }
    // flags
    { const uint8_t bad[] = {0x02,0x03,0x06,0x07,0x08,0x09,0x0A,0x0B,0x0C,0x0E,0x0F,0x10,0x80,0xFF};
      for (uint8_t f : bad) { std::vector<uint8_t> s = valid; s[4] = f; Header hh; check(parseHeader(s.data(), s.size(), &hh) == ERR_FLAGS, "flags %02X", f); check(decode(s.data(), s.size(), out.data(), out.size()) == ERR_FLAGS, "dec flags %02X", f); }
      for (uint8_t f : {0x00,0x04,0x01}) { std::vector<uint8_t> s = valid; s[4] = f; Header hh; check(parseHeader(s.data(), s.size(), &hh) == OK, "valid unsupported parse %02X", f); check(decode(s.data(), s.size(), out.data(), out.size()) == ERR_UNSUPPORTED, "valid unsupported decode %02X", f); } }
    // header varint noncanonical / zero / overflow / raw limit
    auto hdr = [](std::initializer_list<uint8_t> b) { std::vector<uint8_t> v = {'Q','N','C','2'}; for (uint8_t x : b) v.push_back(x); return v; };
    { auto s = hdr({0x05, 0x80, 0x00, 0x01}); Header hh; check(parseHeader(s.data(), s.size(), &hh) == ERR_GRAMMAR, "overlong width"); }
    { auto s = hdr({0x05, 0x01, 0x80, 0x00}); Header hh; check(parseHeader(s.data(), s.size(), &hh) == ERR_GRAMMAR, "overlong height"); }
    { auto s = hdr({0x05, 0x00, 0x01}); Header hh; check(parseHeader(s.data(), s.size(), &hh) == ERR_DIMENSIONS, "zero width"); }
    { auto s = hdr({0x05, 0x01, 0x00}); Header hh; check(parseHeader(s.data(), s.size(), &hh) == ERR_DIMENSIONS, "zero height"); }
    { auto s = hdr({0x05, 0x81, 0x80, 0x04, 0x01}); Header hh; check(parseHeader(s.data(), s.size(), &hh) == ERR_LIMIT, "width>65536"); }
    { auto s = hdr({0x05, 0x01, 0x81, 0x80, 0x04}); Header hh; check(parseHeader(s.data(), s.size(), &hh) == ERR_LIMIT, "height>65536"); }
    { auto s = hdr({0x05, 0x80, 0x80, 0x80, 0x00}); Header hh; check(parseHeader(s.data(), s.size(), &hh) == ERR_LIMIT, "4-byte varint"); }
    { auto s = hdr({0x05, 0x80}); Header hh; check(parseHeader(s.data(), s.size(), &hh) == ERR_TRUNCATED, "unterminated varint"); }
    { auto s = hdr({0x05, 0x80, 0x80, 0x04, 0x80, 0x80, 0x04}); Header hh; check(parseHeader(s.data(), s.size(), &hh) == ERR_LIMIT, "raw limit 65536^2"); }
    // capacity / raw_len_out
    { size_t need = 0; Status ds = decode(valid.data(), valid.size(), nullptr, 0, &need); check(ds == ERR_CAPACITY && need == raw.size(), "capacity need=%zu ds=%d", need, (int)ds); }
    { std::vector<uint8_t> small(raw.size() - 1); size_t need = 0; Status ds = decode(valid.data(), valid.size(), small.data(), small.size(), &need); check(ds == ERR_CAPACITY && need == raw.size(), "small capacity"); }
    // trailing / CRC
    { std::vector<uint8_t> s = valid; s.push_back(0); check(decode(s.data(), s.size(), out.data(), out.size()) == ERR_TRAILING, "trailing zero"); }
    { std::vector<uint8_t> s = valid; s.back() ^= 0x40; check(decode(s.data(), s.size(), out.data(), out.size()) == ERR_CRC, "crc flip"); }
    // padding: find a matrix stream with nonzero pad bits
    { std::vector<uint8_t> padRaw = makeRaw(7, 3, 1); EncRes pe; check(encOne(padRaw, 7, 3, true, pe) == OK, "pad enc");
      check(pe.st.pad_bits > 0, "need pad bits, got %llu", (unsigned long long)pe.st.pad_bits);
      std::vector<uint8_t> s = pe.s; size_t last = pe.st.header_bytes + pe.st.payload_bytes - 1; s[last] |= (uint8_t)(1u << pe.st.pad_bits); fixCrc(s);
      s[last] |= (uint8_t)(1u << (pe.st.payload_bits & 7u)); fixCrc(s);
      check(decode(s.data(), s.size(), out.data(), out.size()) == ERR_PADDING, "padding nonzero"); }
    // crafted run errors
    { auto s = mkStreamBits(0x0D, 1, 1, {1,0,1}); check(decode(s.data(), s.size(), out.data(), out.size()) == ERR_PREFIX, "REPEAT at y0"); }
    { std::vector<int> bits = {1,1}; pushLsb(bits, 7, 8); pushGamma(bits, 3);
      auto s = mkStreamBits(0x0D, 1, 2, bits); check(decode(s.data(), s.size(), out.data(), out.size()) == ERR_RUN, "CONST n>remaining"); }
    { std::vector<int> bits = {1,1}; for (int i = 0; i < 17; ++i) bits.push_back(0); auto s = mkStreamBits(0x0D, 1, 1, bits); check(decode(s.data(), s.size(), out.data(), out.size()) == ERR_RUN, "gamma k>16"); }
    { std::vector<int> bits = {0}; pushLsb(bits, 15, 4); pushLsb(bits, 0, 1); pushLsb(bits, 1, 8); auto s = mkStreamBits(0x0D, 16, 1, bits); check(decode(s.data(), s.size(), out.data(), out.size()) == ERR_RUN, "RUN count > full blocks"); }
    { std::vector<int> bits = {0}; pushLsb(bits, 0, 4); pushLsb(bits, 0, 1); pushLsb(bits, 15, 4); pushLsb(bits, 1, 1); pushLsb(bits, 15, 4); auto s = mkStreamBits(0x0D, 16, 2, bits); check(decode(s.data(), s.size(), out.data(), out.size()) == ERR_GRAMMAR, "nested UP tag15"); }
    { std::vector<int> bits = {0, 1,1,1,1, 1, 0,0,0,0}; auto s = mkStreamBits(0x0D, 16, 1, bits); check(decode(s.data(), s.size(), out.data(), out.size()) == ERR_PREFIX, "UP first row"); }
    { std::vector<int> bits = {0}; pushLsb(bits, 14, 4); pushLsb(bits, 0, 4); pushLsb(bits, 3, 8); auto s = mkStreamBits(0x0D, 16, 1, bits); check(decode(s.data(), s.size(), out.data(), out.size()) == ERR_GRAMMAR, "tag14 canonical u<4"); }
    { std::vector<int> bits = {0}; pushLsb(bits, 8, 4); for (int i = 0; i < 260; ++i) bits.push_back(0); auto s = mkStreamBits(0x0D, 16, 1, bits); check(decode(s.data(), s.size(), out.data(), out.size()) == ERR_BITS, "rice overlong"); }
    // every strict prefix of a small stream must fail
    { std::vector<uint8_t> t = valid; int badok = 0; for (size_t n = 0; n < t.size(); ++n) { Status ds = decode(t.data(), n, out.data(), out.size()); if (ds == OK) ++badok; } check(badok == 0, "prefix accepted count=%d", badok); }
    // every single-bit flip of a small stream must fail (CRC guards all bytes)
    { std::vector<uint8_t> t = valid; int acc = 0; for (size_t i = 0; i < t.size(); ++i) for (int b = 0; b < 8; ++b) { std::vector<uint8_t> s = t; s[i] ^= (uint8_t)(1u << b); Status ds = decode(s.data(), s.size(), out.data(), out.size()); if (ds == OK) ++acc; } check(acc == 0, "bitflip accepted=%d", acc); }
}

static void testStreaming() {
    struct Case { const char* name; uint32_t W,H; int pat; bool rr; };
    const Case cases[] = {{ "pure", 256,256, 9, true }, { "smallbaseline", 16,16, 2, false }, { "smallrun", 16,16, 2, true }, { "medium", 64,33, 2, true }, { "sparse", 96,96, 4, true }, { "grad", 127,65, 1, false }};
    const size_t chunks[] = {1,2,3,5,8,13,64,257,1024,100000};
    for (const Case& c : cases) {
        std::vector<uint8_t> raw = makeRaw(c.W, c.H, c.pat);
        EncRes e; check(encOne(raw, c.W, c.H, c.rr, e) == OK, "stream enc %s", c.name);
        for (size_t ck : chunks) {
            std::vector<uint8_t> out(raw.size(), 0xAB);
            StreamDecoder dec(out.data(), out.size());
            bool earlyCommit = false; Status fs = OK;
            for (size_t off = 0; off < e.s.size(); off += ck) {
                size_t n = std::min(ck, e.s.size() - off);
                fs = dec.feed(e.s.data() + off, n);
                if (dec.committed()) earlyCommit = true;
                if (fs != NEED_MORE) break;
            }
            check(fs == NEED_MORE, "stream feed %s chunk=%zu fs=%d", c.name, ck, (int)fs);
            check(!earlyCommit && !dec.committed(), "stream early commit %s chunk=%zu", c.name, ck);
            Status fin = dec.finish();
            check(fin == OK && dec.committed() && out == raw, "stream finish %s chunk=%zu fin=%d committed=%d eq=%d", c.name, ck, (int)fin, (int)dec.committed(), (int)(out == raw));
            check(fs == NEED_MORE, "stream status");
        }
        // chunk sizes with empty feeds interleaved
        { std::vector<uint8_t> out(raw.size(), 0); StreamDecoder dec(out.data(), out.size()); Status fs = OK; size_t off = 0; int guard = 0; while (off < e.s.size() && guard++ < 100000) { Status z = dec.feed(nullptr, 0); if (z != NEED_MORE) { fs = z; break; } size_t n = std::min<size_t>(7, e.s.size() - off); fs = dec.feed(e.s.data() + off, n); off += n; if (fs != NEED_MORE) break; } Status fin = fs == NEED_MORE ? dec.finish() : fs; check(fin == OK && out == raw, "stream with empty feeds %s fin=%d", c.name, (int)fin); }
        // corrupt CRC at the very end: tentatively decoded bytes may exist, but never committed
        { std::vector<uint8_t> out(raw.size(), 0); StreamDecoder dec(out.data(), out.size()); std::vector<uint8_t> bad = e.s; bad.back() ^= 1; Status fs = dec.feed(bad.data(), bad.size()); if (fs == NEED_MORE) fs = dec.finish(); check(fs == ERR_CRC && !dec.committed(), "badcrc %s st=%d committed=%d", c.name, (int)fs, (int)dec.committed()); }
        // trailing byte after complete feed
        { std::vector<uint8_t> out(raw.size(), 0); StreamDecoder dec(out.data(), out.size()); std::vector<uint8_t> s = e.s; s.push_back(0x7F); Status fs = dec.feed(s.data(), s.size()); check(fs == ERR_TRAILING && !dec.committed(), "stream trailing %s fs=%d", c.name, (int)fs); }
        // strict truncations
        { int accepted = 0; std::vector<uint8_t> out(raw.size(), 0); for (size_t cut = 1; cut <= e.s.size() && cut <= 40; ++cut) { StreamDecoder dec(out.data(), out.size()); Status fs = dec.feed(e.s.data(), e.s.size() - cut); if (fs == NEED_MORE) fs = dec.finish(); if (fs == OK || dec.committed()) ++accepted; } check(accepted == 0, "stream trunc accepted %s %d", c.name, accepted); }
        // early header errors
        { std::vector<uint8_t> out(raw.size(), 0); StreamDecoder dec(out.data(), out.size()); std::vector<uint8_t> s = e.s; s[4] = 0x02; Status fs = dec.feed(s.data(), 5); check(fs == ERR_FLAGS, "stream early flags %s fs=%d", c.name, (int)fs); }
        { std::vector<uint8_t> out(raw.size(), 0); StreamDecoder dec(out.data(), out.size()); std::vector<uint8_t> s = e.s; s[0] = 'Q'; s[1] = 'N'; s[2] = 'A'; s[3] = '9'; Status fs = dec.feed(s.data(), 4); check(fs == ERR_LEGACY, "stream legacy %s fs=%d", c.name, (int)fs); }
    }
    // bounded pending buffer under small feed chunks for a medium noisy stream
    { std::vector<uint8_t> raw = makeRaw(256, 256, 5); EncRes e; check(encOne(raw, 256, 256, true, e) == OK, "boundenc"); std::vector<uint8_t> out(raw.size()); StreamDecoder dec(out.data(), out.size()); Status fs = NEED_MORE; for (size_t off = 0; off < e.s.size() && fs == NEED_MORE; off += 64) fs = dec.feed(e.s.data() + off, std::min<size_t>(64, e.s.size() - off)); if (fs == NEED_MORE) fs = dec.finish(); check(fs == OK && out == raw, "bounded stream fin=%d", (int)fs); std::printf("stream chunk=64 maxBuffered=%zu B for 256x256 noise stream=%zu B\n", dec.maxBufferedBytes(), e.s.size()); }
}

static void testHeaderMisc() {
    // Hand-check header length for 1,127,128,256,65536 using raw-sized minimal payloads is covered above.
    Header h;
    const uint8_t hdr1[] = {'Q','N','C','2',0x05,0x01,0x01};
    check(parseHeader(hdr1, sizeof(hdr1), &h) == OK && h.header_bytes == 7 && h.width == 1 && h.height == 1 && h.raw_bytes == 4, "min header");
    const uint8_t hdr2[] = {'Q','N','C','2',0x05,0x80,0x02,0x80,0x02};
    check(parseHeader(hdr2, sizeof(hdr2), &h) == OK && h.header_bytes == 9 && h.width == 256 && h.height == 256 && h.raw_bytes == 163840, "256 header");
    const uint8_t hdr3[] = {'Q','N','C','2',0x05,0x80,0x80,0x04,0x80,0x80,0x04};
    check(parseHeader(hdr3, sizeof(hdr3), &h) == ERR_LIMIT, "max square raw limit");
    const uint8_t hdr4[] = {'Q','N','C','2',0x0D,0x80,0x80,0x04,0x01};
    check(parseHeader(hdr4, sizeof(hdr4), &h) == OK && h.header_bytes == 9 && h.width == 65536 && h.height == 1 && h.raw_bytes == 196608, "wide header");
    std::printf("header checks done\n");
}

int main() {
    testHeaderMisc();
    testPureColors();
    testRunBoundaries();
    testRoundtripMatrix();
    testNegatives();
    testStreaming();
    std::printf("qnc2_test: checks=%d failures=%d\n", g_checks, g_fail);
    return g_fail == 0 ? 0 : 1;
}
