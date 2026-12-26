#include "qn_yuva11.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <map>
#include <fstream>
#include <cstdint>
using namespace qnc2;

static int g_total = 0, g_failed = 0;
static std::string g_cat;
struct CatStat { int pass = 0, fail = 0; };
static std::map<std::string,CatStat> g_cats;
static void setCat(const char* c) { g_cat = c; }
static bool check(const char* name, bool ok) {
    ++g_total; CatStat& s = g_cats[g_cat];
    if (ok) { ++s.pass; return true; }
    ++s.fail; ++g_failed; std::printf("FAIL [%s] %s\n", g_cat.c_str(), name); return false;
}
static void eqInt(const char* name, long long got, long long want) {
    std::string label = std::string(name) + " [got=" + std::to_string(got) + ",want=" + std::to_string(want) + "]";
    check(label.c_str(), got == want);
}
static void eqStatus(const char* name, Status got, Status want) {
    std::string label = std::string(name) + " [got=" + status_name(got) + ",want=" + status_name(want) + "]";
    check(label.c_str(), got == want);
}

static size_t expectedRaw(uint32_t W, uint32_t H) {
    return (size_t)(2ull * W * H + 2ull * ((W + 1u) / 2u) * ((H + 1u) / 2u));
}
static std::vector<uint8_t> zerosRaw(uint32_t W, uint32_t H) { return std::vector<uint8_t>(expectedRaw(W, H), 0u); }
static std::vector<uint8_t> encOk(int syntax, uint32_t W, uint32_t H, const std::vector<uint8_t>& raw, Stats* stOut = nullptr) {
    std::vector<uint8_t> out; Stats st; MemoryRowSource src(raw.data(), raw.size());
    Status s = encodeYuva(src, W, H, syntax, out, &st);
    if (s != OK) { std::fprintf(stderr, "internal encOk failed syntax=%d W=%u H=%u: %s\n", syntax, W, H, status_name(s)); return {}; }
    if (stOut) *stOut = st;
    return out;
}
static Status decodeTypical(const std::vector<uint8_t>& s, uint32_t W, uint32_t H, std::vector<uint8_t>* outOpt = nullptr, size_t* rlOpt = nullptr) {
    const size_t cap = expectedRaw(W, H);
    std::vector<uint8_t> out(cap ? cap : 1u, 0u); size_t rl = 0;
    Status st = decode(s.data(), s.size(), out.data(), cap, &rl);
    if (rlOpt) *rlOpt = rl;
    if (outOpt) { out.resize(rl); *outOpt = out; }
    return st;
}
static std::vector<uint8_t> craftStream(uint8_t flags, uint32_t W, uint32_t H, const std::vector<uint8_t>& payload) {
    std::vector<uint8_t> out; out.insert(out.end(), kMagic, kMagic + 4); out.push_back(flags);
    appendUleb(out, W); appendUleb(out, H); out.insert(out.end(), payload.begin(), payload.end());
    const uint32_t crc = crc32_ieee(out.data(), out.size());
    for (int i = 0; i < 4; ++i) out.push_back((uint8_t)((crc >> (8 * i)) & 0xFFu));
    return out;
}
static void rewriteCrc(std::vector<uint8_t>& s) {
    const uint32_t crc = crc32_ieee(s.data(), s.size() - 4u);
    for (int i = 0; i < 4; ++i) s[s.size() - 4u + (size_t)i] = (uint8_t)((crc >> (8 * i)) & 0xFFu);
}
static void writeConstZeroRun(BitWriter& bw) { bw.put(3u, 2); bw.put(0u, 8); bw.putGamma(1u); }
static void writeGap8Header(BitWriter& bw, uint32_t pred) { bw.put(15u, 4); bw.put(1u, 1); bw.put(15u, 4); bw.put(pred, 1); }

static Status decodeChunked(const std::vector<uint8_t>& s, size_t chunk, std::vector<uint8_t>& out, bool* committed = nullptr) {
    Header h; Status hs = parseHeader(s.data(), s.size(), &h);
    if (hs != OK) return hs;
    out.assign((size_t)h.raw_bytes, 0u);
    StreamDecoder dec(out.data(), out.size());
    Status st = NEED_MORE;
    for (size_t off = 0; off < s.size(); off += chunk) {
        const size_t n = std::min(chunk, s.size() - off);
        st = dec.feed(s.data() + off, n);
        if (st == OK) break;
        if (st != NEED_MORE) { if (committed) *committed = dec.committed(); return st; }
    }
    if (st == NEED_MORE) st = dec.finish();
    if (committed) *committed = dec.committed();
    return st;
}

static void testCosts() {
    setCat("gap8_cost");
    eqInt("gamma(1)=1", gammaBits(1u), 1); eqInt("gamma(2)=3", gammaBits(2u), 3);
    eqInt("gamma(3)=3", gammaBits(3u), 3); eqInt("gamma(4)=5", gammaBits(4u), 5);
    eqInt("gamma(16)=9", gammaBits(16u), 9); eqInt("gamma(17)=9", gammaBits(17u), 9);
    uint8_t u1[16] = {200,199,0}; eqInt("body [200,199,0x14]=25", (long long)gap8BodyBits(u1, 16), 25);
    uint8_t u2[16] = {0}; u2[15] = 10; eqInt("body [0x15,10]=17", (long long)gap8BodyBits(u2, 16), 17);
    uint8_t u3[16] = {0}; eqInt("body all-zero n16=gamma(17)=9", (long long)gap8BodyBits(u3, 16), 9);
    uint8_t u4[15] = {80,79,0}; eqInt("body tail [80,79,0x13]=25", (long long)gap8BodyBits(u4, 15), 25);
    uint8_t u5[3] = {10,0,0}; eqInt("body [10,0,0]=gamma1+8+gamma3=12", (long long)gap8BodyBits(u5, 3), 12);
    // Selection: strict improvement only; ties keep legacy; gap8 left wins internal ties.
    uint8_t ul[16], uu[16]; std::memset(ul, 40, sizeof(ul)); std::memset(uu, 0, sizeof(uu)); uu[15] = 2;
    BlockChoice tie = chooseBlock(ul, uu, 16, true, true);
    check("legacy UP cost 27 == gap8 UP cost 27 -> LEGACY_UP", tie.mode == BlockMode::LEGACY_UP);
    eqInt("legacy UP total bits 27", (long long)(tie.plan.total_bits + 5u), 27);
    uu[15] = 10; BlockChoice win = chooseBlock(ul, uu, 16, true, true);
    check("gap8 UP 27 < legacy UP 35 -> GAP8_UP", win.mode == BlockMode::GAP8_UP);
    uint8_t sameSparse[16] = {10,0}; std::memset(ul, 0, sizeof(ul)); ul[0] = 10; std::memcpy(uu, sameSparse, 16);
    BlockChoice leftTie = chooseBlock(ul, uu, 16, true, true);
    check("gap8 LEFT/UP equal sparse cost -> GAP8_LEFT", leftTie.mode == BlockMode::GAP8_LEFT);
    BlockChoice noGap = chooseBlock(ul, uu, 16, true, false);
    check("allowGap8=false keeps legacy", noGap.mode == BlockMode::LEGACY_LEFT || noGap.mode == BlockMode::LEGACY_UP);
    uint8_t upTest[16] = {0}; upTest[15] = 10;
    eqInt("gap8 UP strict bits for zeros+10 = 10+17=27", (long long)(10u + gap8BodyBits(upTest, 16)), 27);
}

static void testManualBits() {
    setCat("gap8_bits");
    // W=16,H=1: Y=[100,0...0], U/V/A zero constant rows. Two nonzero residuals, then 14 trailing zeros.
    std::vector<uint8_t> raw = zerosRaw(16, 1); raw[0] = 100;
    Stats st; std::vector<uint8_t> actual = encOk(2, 16, 1, raw, &st);
    std::vector<uint8_t> payload; uint64_t bits = 0;
    {
        BitWriter bw(payload);
        bw.put(0u, 1);                     // CODED_ROW Y
        writeGap8Header(bw, 0u);           // 1111|1|1111 + LEFT pred bit
        bw.putGamma(1u); bw.put(200u, 8);  // u[0]=200 after zero zeros
        bw.putGamma(1u); bw.put(199u, 8);  // u[1]=199 after zero zeros
        bw.putGamma(15u);                  // 14 trailing zeros, end of block; no u
        writeConstZeroRun(bw); writeConstZeroRun(bw); writeConstZeroRun(bw);
        bits = bw.bits(); bw.flush();
    }
    std::vector<uint8_t> manual = craftStream(kFlagsGap8, 16, 1, payload);
    check("manual first-row gap8 LEFT stream byte-exact", actual == manual);
    eqInt("manual bits=69", (long long)bits, 69); eqInt("stats payload_bits=69", (long long)st.payload_bits, 69);
    eqInt("total bytes=20", (long long)st.total_bytes, 20);
    eqInt("gap8_blocks=1", (long long)st.gap8_blocks, 1); eqInt("gap8_full=1", (long long)st.gap8_full_blocks, 1);
    eqInt("gap8_left=1", (long long)st.gap8_left_blocks, 1); eqInt("gap8_up=0", (long long)st.gap8_up_blocks, 0);
    eqInt("gap8 nonzero samples=2", (long long)st.gap8_nonzero_samples, 2);
    std::vector<uint8_t> dec; Status ds = decodeTypical(actual, 16, 1, &dec);
    eqStatus("manual stream decodes", ds, OK); check("manual stream raw equal", ds == OK && dec == raw);
    // W=16,H=1: Y=[0x15,5]: 15 zero residuals followed by a final nonzero residual (no terminator).
    raw = zerosRaw(16, 1); raw[15] = 5;
    actual = encOk(2, 16, 1, raw, &st);
    payload.clear(); bits = 0;
    {
        BitWriter bw(payload);
        bw.put(0u, 1); writeGap8Header(bw, 0u);
        bw.putGamma(16u); bw.put(10u, 8);  // 15 zeros, then u=10 ends block immediately
        writeConstZeroRun(bw); writeConstZeroRun(bw); writeConstZeroRun(bw);
        bits = bw.bits(); bw.flush();
    }
    manual = craftStream(kFlagsGap8, 16, 1, payload);
    check("manual trailing-nonzero gap8 stream byte-exact", actual == manual);
    eqInt("trailing-nonzero bits=61", (long long)bits, 61);
    eqInt("trailing-nonzero payload_bits=61", (long long)st.payload_bits, 61);
    eqInt("trailing-nonzero gap8_blocks=1", (long long)st.gap8_blocks, 1);
    ds = decodeTypical(actual, 16, 1, &dec); eqStatus("trailing-nonzero decodes", ds, OK);
    check("trailing-nonzero raw equal", dec == raw);
    // W=15,H=1: Y=[40,0...0] tail gap8 wins: 80,79 then 13 zeros; gamma(14) ends.
    raw = zerosRaw(15, 1); raw[0] = 40;
    actual = encOk(2, 15, 1, raw, &st);
    eqInt("tail gap8 blocks=1", (long long)st.gap8_blocks, 1); eqInt("tail gap8_tail=1", (long long)st.gap8_tail_blocks, 1);
    eqInt("tail gap8_left=1", (long long)st.gap8_left_blocks, 1); eqInt("tail gap8 payload_bits=69", (long long)st.payload_bits, 69);
    eqInt("tail gap8 total_bytes=20", (long long)st.total_bytes, 20); eqInt("tail gap8 nonzero=2", (long long)st.gap8_nonzero_samples, 2);
    ds = decodeTypical(actual, 15, 1, &dec); eqStatus("tail gap8 decodes", ds, OK); check("tail gap8 raw equal", dec == raw);
    // W=15,H=1: Y=[0x14,1] legacy tag14 wins; gap8 must not be counted.
    raw = zerosRaw(15, 1); raw[14] = 1;
    actual = encOk(2, 15, 1, raw, &st);
    eqInt("legacy tail gap8_blocks=0", (long long)st.gap8_blocks, 0);
    eqInt("legacy tail legacy_left=1", (long long)st.left_blocks, 1);
    ds = decodeTypical(actual, 15, 1, &dec); eqStatus("legacy tail decodes", ds, OK); check("legacy tail raw equal", dec == raw);
}

static void testUpSelectionAndRuns() {
    setCat("gap8_selection");
    // W=16,H=2: Y row0 ramp; row1 equals row0 except last +1 => uu zeros+2; UP tie keeps legacy.
    const uint32_t W = 16, H = 2;
    std::vector<uint8_t> raw = zerosRaw(W, H);
    uint8_t r0[16]; for (int i = 0; i < 16; ++i) r0[i] = (uint8_t)(i * 13);
    std::memcpy(&raw[0], r0, 16); std::memcpy(&raw[16], r0, 16); raw[31] = (uint8_t)(r0[15] + 1);
    std::memcpy(&raw[48], r0, 16); std::memcpy(&raw[64], r0, 16); raw[79] = (uint8_t)(r0[15] + 1);
    Stats st; std::vector<uint8_t> stream = encOk(2, W, H, raw, &st); std::vector<uint8_t> dec;
    eqInt("UP tie gap8_blocks=0", (long long)st.gap8_blocks, 0);
    eqInt("UP tie legacy_up=2", (long long)st.up_blocks, 2);
    eqInt("UP tie payload_bits=248", (long long)st.payload_bits, 248);
    Status ds = decodeTypical(stream, W, H, &dec); eqStatus("UP tie decodes", ds, OK); check("UP tie raw equal", dec == raw);
    // Change only Y row1 last +5: uu zeros+10 -> gap8 UP 27 < legacy UP 35; A row1 remains a tie.
    raw[31] = (uint8_t)(r0[15] + 5);
    stream = encOk(2, W, H, raw, &st);
    eqInt("UP strict win gap8_blocks=1", (long long)st.gap8_blocks, 1);
    eqInt("UP strict win gap8_up=1", (long long)st.gap8_up_blocks, 1);
    eqInt("UP strict win gap8_full=1", (long long)st.gap8_full_blocks, 1);
    eqInt("UP strict win legacy_up=1 (A tie)", (long long)st.up_blocks, 1);
    ds = decodeTypical(stream, W, H, &dec); eqStatus("UP strict win decodes", ds, OK); check("UP strict win raw equal", dec == raw);
    // W=15,H=2: tail UP gap8 (row1 differs only last sample from above; n=15).
    const uint32_t W2 = 15, H2 = 2;
    std::vector<uint8_t> raw2 = zerosRaw(W2, H2);
    for (uint32_t i = 0; i < 15; ++i) raw2[i] = (uint8_t)(i * 13);
    std::memcpy(&raw2[15], &raw2[0], 15); raw2[29] = (uint8_t)(raw2[14] + 5);
    stream = encOk(2, W2, H2, raw2, &st);
    eqInt("tail UP gap8 blocks=1", (long long)st.gap8_blocks, 1);
    eqInt("tail UP gap8_tail=1", (long long)st.gap8_tail_blocks, 1);
    eqInt("tail UP gap8_up=1", (long long)st.gap8_up_blocks, 1);
    ds = decodeTypical(stream, W2, H2, &dec); eqStatus("tail UP gap8 decodes", ds, OK); check("tail UP gap8 raw equal", dec == raw2);
    // RUN priority: 4 full all-zero LEFT blocks must become one 13-bit RUN token, not gap8.
    const uint32_t W3 = 80; raw = zerosRaw(W3, 1); raw[64] = 100;  // blocks 0..3 all-zero; block 4 sparse
    stream = encOk(2, W3, 1, raw, &st);
    eqInt("4 zero blocks counted zero_run_blocks=4", (long long)st.zero_run_blocks, 4);
    eqInt("4 zero blocks plus one gap8 block", (long long)st.gap8_blocks, 1);
    eqInt("gap8 only on block 4 (full=1)", (long long)st.gap8_full_blocks, 1);
    ds = decodeTypical(stream, W3, 1, &dec); eqStatus("RUN4+gap8 decodes", ds, OK); check("RUN4+gap8 raw equal", dec == raw);
    // 2 zero full blocks before sparse block -> two 4-bit '0000' tags flushed before gap8.
    const uint32_t W4 = 48; raw = zerosRaw(W4, 1); raw[32] = 100;
    stream = encOk(2, W4, 1, raw, &st);
    eqInt("2 zero blocks zero_run_blocks=2", (long long)st.zero_run_blocks, 2);
    eqInt("2 zero blocks plus one gap8", (long long)st.gap8_blocks, 1);
    ds = decodeTypical(stream, W4, 1, &dec); eqStatus("RUN2+gap8 decodes", ds, OK); check("RUN2+gap8 raw equal", dec == raw);
}

static void testNonMinimalAccepted() {
    setCat("gap8_nonminimal");
    // Full all-zero LEFT block encoded as gap8 g=16 (gamma(17)) is legal syntax, never emitted by encoder.
    std::vector<uint8_t> payload; uint64_t bits = 0;
    {
        BitWriter bw(payload); bw.put(0u, 1); writeGap8Header(bw, 0u); bw.putGamma(17u);
        writeConstZeroRun(bw); writeConstZeroRun(bw); writeConstZeroRun(bw); bits = bw.bits(); bw.flush();
    }
    std::vector<uint8_t> s = craftStream(kFlagsGap8, 16, 1, payload);
    std::vector<uint8_t> raw = zerosRaw(16, 1), dec;
    Status ds = decodeTypical(s, 16, 1, &dec); eqStatus("nonminimal gap8 all-zero full accepted", ds, OK);
    check("nonminimal gap8 all-zero full raw zeros", ds == OK && dec == raw); eqInt("nonminimal full bits=53", (long long)bits, 53);
    // Short-tail all-zero block as gap8 g=3 (gamma(4)), W=3,H=1.
    payload.clear(); bits = 0;
    {
        BitWriter bw(payload); bw.put(0u, 1); writeGap8Header(bw, 0u); bw.putGamma(4u);
        writeConstZeroRun(bw); writeConstZeroRun(bw); writeConstZeroRun(bw); bits = bw.bits(); bw.flush();
    }
    s = craftStream(kFlagsGap8, 3, 1, payload); raw = zerosRaw(3, 1);
    ds = decodeTypical(s, 3, 1, &dec); eqStatus("nonminimal gap8 all-zero tail accepted", ds, OK);
    check("nonminimal gap8 all-zero tail raw zeros", ds == OK && dec == raw); eqInt("nonminimal tail bits=49", (long long)bits, 49);
}

static void testGap8Errors() {
    setCat("errors_gap8");
    const uint32_t W = 16, H = 1;
    auto mk = [&](void (*fill)(BitWriter&)) {
        std::vector<uint8_t> payload; { BitWriter bw(payload); fill(bw); bw.flush(); } return craftStream(kFlagsGap8, W, H, payload);
    };
    (void)mk;
    // first-row UP predictor bit = 1, full and tail
    { std::vector<uint8_t> payload; { BitWriter bw(payload); bw.put(0u,1); writeGap8Header(bw,1u); bw.putGamma(1u); bw.put(7u,8); bw.flush(); }
      auto s = craftStream(kFlagsGap8, W, H, payload); eqStatus("gap8 first-row pred=1 full -> ERR_PREFIX", decodeTypical(s,W,H), ERR_PREFIX); }
    { std::vector<uint8_t> payload; { BitWriter bw(payload); bw.put(0u,1); writeGap8Header(bw,1u); bw.flush(); }
      auto s = craftStream(kFlagsGap8, 3, 1, payload); eqStatus("gap8 first-row pred=1 tail -> ERR_PREFIX", decodeTypical(s,3,1), ERR_PREFIX); }
    // legacy nested inner tag (<15) on first row: read inner then ERR_PREFIX
    { std::vector<uint8_t> payload; { BitWriter bw(payload); bw.put(0u,1); bw.put(15u,4); bw.put(1u,1); bw.put(0u,4); bw.flush(); }
      auto s = craftStream(kFlagsGap8, W, H, payload); eqStatus("0x15 inner tag0 on first row -> ERR_PREFIX", decodeTypical(s,W,H), ERR_PREFIX); }
    // 8-bit value after gamma must be nonzero, full and tail
    { std::vector<uint8_t> payload; { BitWriter bw(payload); bw.put(0u,1); writeGap8Header(bw,0u); bw.putGamma(1u); bw.put(0u,8); bw.flush(); }
      auto s = craftStream(kFlagsGap8, W, H, payload); eqStatus("gap8 u=0 full -> ERR_GRAMMAR", decodeTypical(s,W,H), ERR_GRAMMAR); }
    { std::vector<uint8_t> payload; { BitWriter bw(payload); bw.put(0u,1); writeGap8Header(bw,0u); bw.putGamma(1u); bw.put(0u,8); bw.flush(); }
      auto s = craftStream(kFlagsGap8, 3, 1, payload); eqStatus("gap8 u=0 tail -> ERR_GRAMMAR", decodeTypical(s,3,1), ERR_GRAMMAR); }
    // zero-run crossing the block end: full gamma(17)=g16 OK, gamma(18)=g17 ERR_RUN; tail gamma(5)=g4>3 ERR_RUN
    { std::vector<uint8_t> payload; { BitWriter bw(payload); bw.put(0u,1); writeGap8Header(bw,0u); bw.putGamma(18u); bw.flush(); }
      auto s = craftStream(kFlagsGap8, W, H, payload); eqStatus("gap8 g=17>16 full -> ERR_RUN", decodeTypical(s,W,H), ERR_RUN); }
    { std::vector<uint8_t> payload; { BitWriter bw(payload); bw.put(0u,1); writeGap8Header(bw,0u); bw.putGamma(5u); bw.flush(); }
      auto s = craftStream(kFlagsGap8, 3, 1, payload); eqStatus("gap8 g=4>3 tail -> ERR_RUN", decodeTypical(s,3,1), ERR_RUN); }
    // overlong gamma (17 leading zeros => k=17 >16) reuses row-run readGamma -> ERR_RUN
    { std::vector<uint8_t> payload; { BitWriter bw(payload); bw.put(0u,1); writeGap8Header(bw,0u); bw.putZero(17); bw.put(1u,1); bw.flush(); }
      auto s = craftStream(kFlagsGap8, W, H, payload); eqStatus("gap8 overlong gamma k=17 -> ERR_RUN", decodeTypical(s,W,H), ERR_RUN); }
    // legacy RUN token remains illegal in short tail and may not overrun the row.
    { std::vector<uint8_t> payload; { BitWriter bw(payload); bw.put(0u,1); bw.put(15u,4); bw.put(0u,1); bw.flush(); }
      auto s = craftStream(kFlagsGap8, 3, 1, payload); eqStatus("0x15 RUN token in tail -> ERR_RUN", decodeTypical(s,3,1), ERR_RUN); }
    { std::vector<uint8_t> payload; { BitWriter bw(payload); bw.put(0u,1); bw.put(15u,4); bw.put(0u,1); bw.put(1u,8); bw.flush(); }
      auto s = craftStream(kFlagsGap8, W, H, payload); eqStatus("0x15 RUN count 2 > one full block -> ERR_RUN", decodeTypical(s,W,H), ERR_RUN); }
    // Old profiles keep their exact prefix/nesting rules.
    { std::vector<uint8_t> payload; { BitWriter bw(payload); bw.put(0u,1); bw.put(0u,4); bw.put(0u,1); bw.put(15u,4); bw.put(1u,1); bw.put(15u,4); bw.flush(); }
      auto s = craftStream(kFlagsRowRun, W, 2, payload); eqStatus("0x0D ext1+inner15 non-first row -> ERR_GRAMMAR", decodeTypical(s,W,2), ERR_GRAMMAR); }
    { std::vector<uint8_t> payload; { BitWriter bw(payload); bw.put(0u,1); bw.put(15u,4); bw.put(1u,1); bw.flush(); }
      auto s = craftStream(kFlagsRowRun, W, H, payload); eqStatus("0x0D ext1 on first row -> ERR_PREFIX", decodeTypical(s,W,H), ERR_PREFIX); }
    // 0x05 base syntax still uses the old non-row envelope; inner15 in a block at y>0 is nested grammar error too.
    { std::vector<uint8_t> payload; { BitWriter bw(payload); bw.put(0u,4); bw.put(0u,1); bw.put(15u,4); bw.put(1u,1); bw.put(15u,4); bw.flush(); }
      auto s = craftStream(kFlagsYuva10, W, 2, payload); eqStatus("0x05 nested tag15 non-first row -> ERR_GRAMMAR", decodeTypical(s,W,2), ERR_GRAMMAR); }
}

static void testContainer() {
    setCat("container");
    std::vector<uint8_t> raw = zerosRaw(16, 1); raw[0] = 100; Stats st;
    std::vector<uint8_t> valid = encOk(2, 16, 1, raw, &st);
    check("valid baseline stream nonempty", valid.size() == 20 && st.payload_bits == 69);
    // invalid layoutflags
    for (uint8_t f : {0x16u, 0x11u, 0x1Du, 0x25u, 0x55u, 0x80u, 0xFFu}) {
        auto t = valid; t[4] = f; eqStatus("reserved/invalid layoutflags -> ERR_FLAGS", decodeTypical(t,16,1), ERR_FLAGS);
    }
    // valid but unsupported profiles: baseline RGB/RGBA/I420 are ERR_UNSUPPORTED in this YUVA-only decoder
    for (uint8_t f : {0x00u, 0x04u, 0x01u}) {
        std::vector<uint8_t> payload; auto s = craftStream(f, 16, 1, payload);
        eqStatus("valid unsupported profile -> ERR_UNSUPPORTED", decodeTypical(s,16,1), ERR_UNSUPPORTED);
    }
    for (uint8_t f : {0x05u, 0x0Du}) {
        std::vector<uint8_t> payload; auto s = craftStream(f, 16, 1, payload);
        Status ds = decodeTypical(s,16,1); check("supported old flag reaches payload decode (not ERR_UNSUPPORTED)", ds != ERR_UNSUPPORTED && ds != ERR_FLAGS);
    }
    // magic handling
    { auto t = valid; std::memcpy(t.data(), "QNA9", 4); eqStatus("QNA9 magic -> ERR_LEGACY", decodeTypical(t,16,1), ERR_LEGACY); }
    { auto t = valid; std::memcpy(t.data(), "QNC1", 4); eqStatus("QNC1 magic -> ERR_LEGACY", decodeTypical(t,16,1), ERR_LEGACY); }
    { auto t = valid; t[0] = 'X'; eqStatus("bad magic -> ERR_MAGIC", decodeTypical(t,16,1), ERR_MAGIC); }
    // header prefixes and ULEB
    for (size_t n = 0; n <= 6; ++n) {
        std::vector<uint8_t> p = valid; p.resize(n); std::vector<uint8_t> out(expectedRaw(16,1),0); size_t rl=0;
        Status ds = decode(p.empty()?valid.data():p.data(), p.size(), out.data(), out.size(), &rl);
        eqStatus("header prefix -> ERR_TRUNCATED", ds, ERR_TRUNCATED);
    }
    { std::vector<uint8_t> z = {'Q','N','C','2',0x15,0x00,0x01}; z.insert(z.end(),4,0u);
      eqStatus("zero width -> ERR_DIMENSIONS", decodeTypical(z,1,1), ERR_DIMENSIONS); }
    { std::vector<uint8_t> z = {'Q','N','C','2',0x15,0x01,0x00}; z.insert(z.end(),4,0u);
      eqStatus("zero height -> ERR_DIMENSIONS", decodeTypical(z,1,1), ERR_DIMENSIONS); }
    { std::vector<uint8_t> z = {'Q','N','C','2',0x15,0x90,0x00,0x01}; z.insert(z.end(),4,0u);
      eqStatus("overlong ULEB width -> ERR_GRAMMAR", decodeTypical(z,16,1), ERR_GRAMMAR); }
    { std::vector<uint8_t> z = {'Q','N','C','2',0x15,0x81,0x80,0x04,0x01}; z.insert(z.end(),4,0u);
      eqStatus("ULEB width 65537 > 65536 -> ERR_LIMIT", decodeTypical(z,16,1), ERR_LIMIT); }
    { std::vector<uint8_t> z = {'Q','N','C','2',0x15,0x80,0x80,0x80,0x01}; z.insert(z.end(),4,0u);
      eqStatus("ULEB needs fourth byte -> ERR_LIMIT", decodeTypical(z,16,1), ERR_LIMIT); }
    // every proper prefix of a valid stream is rejected as truncated
    int prefixBad = 0;
    for (size_t n = 0; n < valid.size(); ++n) {
        std::vector<uint8_t> p(valid.begin(), valid.begin() + (ptrdiff_t)n); std::vector<uint8_t> out(expectedRaw(16,1),0); size_t rl=0;
        Status ds = decode(p.empty()?valid.data():p.data(), p.size(), out.data(), out.size(), &rl);
        if (ds != ERR_TRUNCATED) { ++prefixBad; std::printf("  prefix len %zu gave %s\n", n, status_name(ds)); }
    }
    eqInt("all proper prefixes -> ERR_TRUNCATED", prefixBad, 0);
    // trailing bytes
    for (uint8_t extra : {(uint8_t)0x00u, (uint8_t)0x01u, (uint8_t)0xFFu}) {
        auto t = valid; t.push_back(extra); eqStatus("extra byte after complete stream -> ERR_TRAILING", decodeTypical(t,16,1), ERR_TRAILING);
    }
    // crc protection: corrupt tail CRC; then corrupt a payload bit that preserves grammar (U const zero -> value bit)
    { auto t = valid; t.back() ^= 0x01u; eqStatus("tail CRC flip -> ERR_CRC", decodeTypical(t,16,1), ERR_CRC); }
    { auto t = valid; t[7 + 4] ^= (uint8_t)(1u << 6); eqStatus("payload U const value bit flip, stale CRC -> ERR_CRC", decodeTypical(t,16,1), ERR_CRC); }
    // padding: bit 69..71 of payload (last payload byte bits 5..7) must be zero
    { auto t = valid; t[valid.size() - 5] |= 0x80u; rewriteCrc(t); eqStatus("nonzero high padding bit (CRC fixed) -> ERR_PADDING", decodeTypical(t,16,1), ERR_PADDING); }
    { auto t = valid; t[valid.size() - 5] |= 0x80u; eqStatus("nonzero padding (CRC stale) -> ERR_PADDING", decodeTypical(t,16,1), ERR_PADDING); }
    // capacity / args
    { std::vector<uint8_t> dec(48,0); size_t rl=123; Status ds = decode(valid.data(), valid.size(), nullptr, 48, &rl);
      eqStatus("null raw -> ERR_CAPACITY", ds, ERR_CAPACITY); eqInt("raw_len_out reports needed raw", (long long)rl, 48); }
    { std::vector<uint8_t> dec(47,0); size_t rl=0; Status ds = decode(valid.data(), valid.size(), dec.data(), dec.size(), &rl);
      eqStatus("raw capacity too small -> ERR_CAPACITY", ds, ERR_CAPACITY); eqInt("raw_len_out still reports needed raw", (long long)rl, 48); }
    { std::vector<uint8_t> dec(48,0); size_t rl=0; Status ds = decode(valid.data(), valid.size(), dec.data(), dec.size(), &rl);
      eqStatus("raw capacity exact -> OK", ds, OK); eqInt("raw_len_out exact", (long long)rl, 48); }
    { std::vector<uint8_t> dec(48,0); Status ds = decode(nullptr, 0, dec.data(), dec.size(), nullptr); eqStatus("null stream -> ERR_ARG", ds, ERR_ARG); }
    { Status ds = decode(valid.data(), valid.size(), nullptr, 0, nullptr); eqStatus("null raw and zero cap -> ERR_CAPACITY", ds, ERR_CAPACITY); }
}

static void testStreaming() {
    setCat("streaming");
    std::vector<uint8_t> raw = zerosRaw(16, 1); raw[0] = 100; Stats st; std::vector<uint8_t> s = encOk(2, 16, 1, raw, &st);
    for (size_t chunk : {1u, 2u, 3u, 5u, 7u, 8u, 16u, 64u}) {
        std::vector<uint8_t> out; bool committed = false; Status ds = decodeChunked(s, chunk, out, &committed);
        eqStatus("chunked c1 decode", ds, OK); check("chunked c1 committed", committed); check("chunked c1 raw equal", out == raw);
    }
    // UP gap8 stream in chunks
    const uint32_t W = 16, H = 2; std::vector<uint8_t> raw2 = zerosRaw(W, H);
    for (uint32_t i = 0; i < 16; ++i) raw2[i] = (uint8_t)(i * 13);
    std::memcpy(&raw2[16], &raw2[0], 16); raw2[31] = (uint8_t)(raw2[15] + 5);
    std::vector<uint8_t> s2 = encOk(2, W, H, raw2, &st);
    for (size_t chunk : {1u, 7u, 13u, 64u}) {
        std::vector<uint8_t> out; bool committed = false; Status ds = decodeChunked(s2, chunk, out, &committed);
        eqStatus("chunked UP gap8 decode", ds, OK); check("chunked UP gap8 committed", committed); check("chunked UP gap8 raw equal", out == raw2);
    }
    // extra byte after COMPLETE must be ERR_TRAILING; truncated finish must be ERR_TRUNCATED and not committed
    { Header h; parseHeader(s.data(), s.size(), &h); std::vector<uint8_t> out((size_t)h.raw_bytes, 0); StreamDecoder dec(out.data(), out.size());
      for (size_t off = 0; off < s.size(); off += 3) dec.feed(s.data() + off, std::min<size_t>(3, s.size() - off));
      Status fin = dec.finish(); eqStatus("streaming finish valid -> OK", fin, OK); check("streaming committed", dec.committed());
      uint8_t extra = 0; eqStatus("feed after complete -> ERR_TRAILING", dec.feed(&extra, 1), ERR_TRAILING); }
    { std::vector<uint8_t> cut(s.begin(), s.end() - 3); std::vector<uint8_t> out; bool committed = true;
      Status ds = decodeChunked(cut, 3, out, &committed); eqStatus("streaming truncated finish -> ERR_TRUNCATED", ds, ERR_TRUNCATED);
      check("streaming truncated not committed", !committed); }
    // streaming reports the gap8 grammar error and stays failed/non-committed
    { std::vector<uint8_t> payload; { BitWriter bw(payload); bw.put(0u,1); writeGap8Header(bw,0u); bw.putGamma(1u); bw.put(0u,8); bw.flush(); }
      auto bad = craftStream(kFlagsGap8, 16, 1, payload); std::vector<uint8_t> out; bool committed = true;
      Status ds = decodeChunked(bad, 1, out, &committed); eqStatus("streaming gap8 u=0 -> ERR_GRAMMAR", ds, ERR_GRAMMAR);
      check("streaming grammar error not committed", !committed); }
}

static uint64_t g_rng = 0x9E3779B97F4A7C15ull;
static uint32_t nextRand() { g_rng ^= g_rng << 7; g_rng ^= g_rng >> 9; return (uint32_t)(g_rng >> 16); }
static std::vector<uint8_t> randomRaw(uint32_t W, uint32_t H) {
    std::vector<uint8_t> raw(expectedRaw(W, H)); for (auto& b : raw) b = (uint8_t)nextRand(); return raw;
}

static void testGeometry() {
    setCat("geometry");
    int n = 0, ok2 = 0, ok1 = 0, ok0 = 0, invFail = 0, gapInOld = 0;
    uint64_t gap8Blocks = 0, gap8Full = 0, gap8Tail = 0, gap8Up = 0, gap8Left = 0;
    for (uint32_t W = 1; W <= 65; ++W) for (uint32_t H = 1; H <= 5; ++H) {
        std::vector<uint8_t> raw = randomRaw(W, H); ++n;
        for (int syntax = 0; syntax <= 2; ++syntax) {
            std::vector<uint8_t> out; Stats st; MemoryRowSource src(raw.data(), raw.size());
            Status es = encodeYuva(src, W, H, syntax, out, &st); if (es != OK) { ++invFail; continue; }
            std::vector<uint8_t> dec; Status ds = decodeTypical(out, W, H, &dec);
            bool eq = (ds == OK && dec == raw); if (!eq) { std::printf("  geometry mismatch W=%u H=%u syntax=%d ds=%s\n", W, H, syntax, status_name(ds)); ++invFail; }
            if (syntax == 2) ++ok2; else if (syntax == 1) ++ok1; else ++ok0;
            uint64_t sum = 0; for (int p = 0; p < 4; ++p) sum += st.plane_bits[p];
            if (sum != st.payload_bits || st.payload_bytes != (st.payload_bits + 7u) / 8u || st.total_bytes != (uint64_t)st.header_bytes + st.payload_bytes + 4u) ++invFail;
            if (syntax != 2 && st.gap8_blocks != 0) ++gapInOld;
            if (syntax == 2) { gap8Blocks += st.gap8_blocks; gap8Full += st.gap8_full_blocks; gap8Tail += st.gap8_tail_blocks; gap8Up += st.gap8_up_blocks; gap8Left += st.gap8_left_blocks; }
        }
    }
    eqInt("roundtrip 325 geometries gap8", ok2, n);
    eqInt("roundtrip 325 geometries rowrun(0x0D)", ok1, n);
    eqInt("roundtrip 325 geometries base(0x05)", ok0, n);
    eqInt("geometry invariants (roundtrip/plane sums/size)", invFail, 0);
    eqInt("old syntax gap8 counters remain zero", gapInOld, 0);
    check("geometry sweep covers odd widths/tails", n == 325);
    std::printf("  geometry gap8 counters: blocks=%llu full=%llu tail=%llu left=%llu up=%llu\n",
                (unsigned long long)gap8Blocks, (unsigned long long)gap8Full, (unsigned long long)gap8Tail, (unsigned long long)gap8Left, (unsigned long long)gap8Up);
    // Four distinct planes at odd 19x7; A is full WxH at the end of raw layout.
    const uint32_t W = 19, H = 7, ys = W * H, cw = (W + 1u) / 2u, ch = (H + 1u) / 2u, cs = cw * ch;
    std::vector<uint8_t> raw = zerosRaw(W, H);
    eqInt("19x7 raw layout size=2wh+2cwch", (long long)raw.size(), (long long)(2 * ys + 2 * cs));
    for (uint32_t i = 0; i < ys; ++i) raw[i] = (uint8_t)(i * 3 + 1);
    for (uint32_t i = 0; i < cs; ++i) { raw[ys + i] = (uint8_t)(i * 7 + 2); raw[ys + cs + i] = (uint8_t)(i * 11 + 3); }
    for (uint32_t i = 0; i < ys; ++i) raw[ys + 2 * cs + i] = (uint8_t)(i * 17 + 5);
    check("A plane not equal to Y (distinct full-resolution alpha)", std::memcmp(&raw[ys + 2 * cs], &raw[0], ys) != 0);
    for (int syntax = 0; syntax <= 2; ++syntax) {
        Stats st; std::vector<uint8_t> out = encOk(syntax, W, H, raw, &st); std::vector<uint8_t> dec;
        Status ds = decodeTypical(out, W, H, &dec); eqStatus("19x7 distinct four-plane decode", ds, OK); check("19x7 distinct four-plane raw equal", dec == raw);
        eqInt("19x7 payload_bytes ceil", (long long)st.payload_bytes, (long long)((st.payload_bits + 7u) / 8u));
    }
}

static void testApi() {
    setCat("api");
    std::vector<uint8_t> raw = zerosRaw(16, 1); Stats st; std::vector<uint8_t> out;
    { MemoryRowSource src(raw.data(), raw.size()); eqStatus("syntax=3 -> ERR_ARG", encodeYuva(src, 16, 1, 3, out, &st), ERR_ARG); }
    { MemoryRowSource src(raw.data(), raw.size()); eqStatus("syntax=-1 -> ERR_ARG", encodeYuva(src, 16, 1, -1, out, &st), ERR_ARG); }
    { std::vector<uint8_t> empty; MemoryRowSource src(empty.data(), 0); eqStatus("encode width=0 -> ERR_DIMENSIONS", encodeYuva(src, 0, 1, 2, out, &st), ERR_DIMENSIONS); }
    { std::vector<uint8_t> empty; MemoryRowSource src(empty.data(), 0); eqStatus("encode height=0 -> ERR_DIMENSIONS", encodeYuva(src, 16, 0, 2, out, &st), ERR_DIMENSIONS); }
    { std::vector<uint8_t> empty; MemoryRowSource src(empty.data(), 0); eqStatus("encode width>65536 -> ERR_DIMENSIONS", encodeYuva(src, kMaxDim + 1u, 1, 2, out, &st), ERR_DIMENSIONS); }
    { std::vector<uint8_t> tiny(10, 0); MemoryRowSource src(tiny.data(), tiny.size()); eqStatus("encode short input -> ERR_IO", encodeYuva(src, 16, 1, 2, out, &st), ERR_IO); }
    { std::vector<uint8_t> out2; Stats st2; MemoryRowSource src(raw.data(), raw.size());
      eqStatus("encode syntax2 OK", encodeYuva(src, 16, 1, 2, out2, &st2), OK);
      eqInt("encode read_calls=4 planes/rows", (long long)src.calls, 4); eqInt("encode read_bytes=raw bytes", (long long)src.bytes, (long long)raw.size()); }
}

int main(int argc, char** argv) {
    testCosts(); testManualBits(); testUpSelectionAndRuns(); testNonMinimalAccepted();
    testGap8Errors(); testContainer(); testStreaming(); testGeometry(); testApi();
    std::string outPath = (argc > 1) ? argv[1] : "research/qoi-next/yuva11/results/tests_summary.json";
    std::ofstream jf(outPath);
    if (!jf) { std::fprintf(stderr, "cannot write %s\n", outPath.c_str()); return 2; }
    jf << "{\n  \"pass\": " << (g_failed == 0 ? "true" : "false") << ",\n";
    jf << "  \"total_checks\": " << g_total << ",\n  \"passed_checks\": " << (g_total - g_failed) << ",\n  \"failed_checks\": " << g_failed << ",\n";
    jf << "  \"categories\": [\n";
    bool first = true; for (const auto& kv : g_cats) {
        if (!first) jf << ",\n";
        first = false;
        jf << "    {\"category\": \"" << kv.first << "\", \"checks\": " << (kv.second.pass + kv.second.fail) << ", \"passed\": " << kv.second.pass << ", \"failed\": " << kv.second.fail << "}";
    }
    jf << "\n  ]\n}\n";
    std::printf("tests: total_checks=%d passed=%d failed=%d\n", g_total, g_total - g_failed, g_failed);
    for (const auto& kv : g_cats) std::printf("  %-18s checks=%d passed=%d failed=%d\n", kv.first.c_str(), kv.second.pass + kv.second.fail, kv.second.pass, kv.second.fail);
    return g_failed == 0 ? 0 : 1;
}
