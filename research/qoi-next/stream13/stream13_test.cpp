// stream13_test: C++14 unit/synthetic/negative tests and actual-stream verifier.
// Core allocation audit: global operator new/new[] calls are counted only around
// codec calls; the harness allocates all buffers before entering the region.
#include "stream13_codec.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <new>
#include <string>
#include <vector>
#include <algorithm>
#include <fstream>
#include <sstream>

using namespace stream13;

static uint64_t g_newCalls = 0, g_newBytes = 0;
static bool g_trackNew = false;

void* operator new(std::size_t n) {
    if (g_trackNew) { ++g_newCalls; g_newBytes += (uint64_t)n; }
    void* p = std::malloc(n ? n : 1);
    if (!p) throw std::bad_alloc();
    return p;
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void* operator new[](std::size_t n) { return ::operator new(n); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }

struct Tally {
    std::vector<std::string> cats;
    std::vector<int> checks, fails;
    std::vector<std::string> samples;
    void add(const char* cat, bool ok, const std::string& where = std::string()) {
        int idx = -1;
        for (size_t i = 0; i < cats.size(); ++i) if (cats[i] == cat) { idx = (int)i; break; }
        if (idx < 0) { cats.push_back(cat); checks.push_back(0); fails.push_back(0); idx = (int)cats.size() - 1; }
        ++checks[(size_t)idx];
        if (!ok) {
            ++fails[(size_t)idx];
            if (samples.size() < 12) samples.push_back(std::string(cat) + ": " + where);
        }
    }
    int totalChecks() const { int n = 0; for (int c : checks) n += c; return n; }
    int totalFails() const { int n = 0; for (int c : fails) n += c; return n; }
    void dumpCsv(const char* path) const {
        FILE* f = std::fopen(path, "wb");
        if (!f) return;
        std::fprintf(f, "category,checks,failed\n");
        for (size_t i = 0; i < cats.size(); ++i)
            std::fprintf(f, "%s,%d,%d\n", cats[i].c_str(), checks[i], fails[i]);
        std::fclose(f);
    }
    void dumpSamples() const {
        for (size_t i = 0; i < samples.size(); ++i) std::printf("  FAIL-SAMPLE %s\n", samples[i].c_str());
    }
};

static bool readFile(const std::string& path, std::vector<uint8_t>& out) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    if (std::fseek(f, 0, SEEK_END) != 0) { std::fclose(f); return false; }
    long n = std::ftell(f);
    if (n < 0) { std::fclose(f); return false; }
    std::rewind(f);
    out.resize((size_t)n);
    bool ok = (n == 0) || (std::fread(out.data(), 1, (size_t)n, f) == (size_t)n);
    std::fclose(f);
    return ok;
}
static uint8_t* allocAligned(size_t alignment, size_t bytes) {
    size_t a = alignment < sizeof(void*) ? sizeof(void*) : alignment;
    if (a == 0u || (a & (a - 1u)) != 0u) return nullptr;
    void* p = nullptr;
    if (posix_memalign(&p, a, bytes ? bytes : 1u) != 0) return nullptr;
    return (uint8_t*)p;
}

static uint64_t ulebLen(uint64_t v) {
    uint64_t n = 1;
    while (v >= 128u) { v >>= 7; ++n; }
    return n;
}

struct MemSink {
    uint8_t* data; size_t cap; size_t pos; uint64_t calls;
};
static bool memSinkWrite(void* ctx, const uint8_t* d, size_t n) {
    MemSink* s = (MemSink*)ctx;
    ++s->calls;
    if (n > s->cap - s->pos) return false;
    if (n) std::memcpy(s->data + s->pos, d, n);
    s->pos += n;
    return true;
}

static uint64_t maxRowPayloadBits(uint32_t pw) {
    return (uint64_t)(pw / 16u) * 132u + (pw % 16u ? 4u + 8u * (pw % 16u) : 0u);
}
static size_t encodeBound(Profile p, uint32_t w, uint32_t h) {
    const uint32_t cw = (w + 1u) / 2u, ch = (h + 1u) / 2u;
    const uint64_t per = 44u; // room for row prefix, run token, flush overhead
    uint64_t bits = 256u;
    bits += (uint64_t)h * (maxRowPayloadBits(w) + per) + per; // Y
    bits += (uint64_t)ch * (maxRowPayloadBits(cw) + per) + per; // U
    bits += (uint64_t)ch * (maxRowPayloadBits(cw) + per) + per; // V
    if (p != Profile_I420_0x01) bits += (uint64_t)h * (maxRowPayloadBits(w) + per) + per; // A
    return (size_t)((bits + 7u) / 8u + 64u);
}

struct EncResult {
    Status beginStatus, pushStatus, finishStatus;
    EncodeStats stats;
    uint64_t newCalls, newBytes;
    size_t outputBytes;
    EncResult() : beginStatus(ERR_ARG), pushStatus(ERR_ARG), finishStatus(ERR_ARG), stats(),
        newCalls(0), newBytes(0), outputBytes(0) {}
};

static EncodeWorkspace wsFromPlan(uint8_t* block, const EncodePlan& p, bool staged, size_t outputStageBytes) {
    EncodeWorkspace ws;
    ws.history = block + p.historyOffset; ws.historyCapacity = p.historyBytes;
    ws.prefixStage = staged ? (block + p.prefixStageOffset) : nullptr;
    ws.prefixStageCapacity = staged ? p.prefixStageBytes : 0u;
    ws.outputStage = outputStageBytes ? (block + p.outputStageOffset) : nullptr;
    ws.outputStageCapacity = outputStageBytes ? p.outputStageBytes : 0u;
    return ws;
}

static EncResult encodeRaw(Profile p, uint32_t w, uint32_t h, const uint8_t* raw, size_t rawLen,
                           bool staged, size_t outputStageBytes, std::vector<uint8_t>& out,
                           size_t sinkCapOverride = 0) {
    EncResult r;
    const size_t bound = encodeBound(p, w, h);
    out.assign(bound, 0u);
    EncodePlan plan;
    Status ps = RowEncoder::plan(p, w, h, staged, outputStageBytes, &plan);
    if (ps != OK) { r.beginStatus = ps; return r; }
    uint8_t* block = allocAligned(plan.alignment, plan.totalBytes);
    if (!block) { r.beginStatus = ERR_CAPACITY; return r; }
    EncodeWorkspace ws = wsFromPlan(block, plan, staged, outputStageBytes);
    MemSink ms; ms.data = out.data(); ms.cap = sinkCapOverride ? sinkCapOverride : out.size(); ms.pos = 0; ms.calls = 0;
    ByteSink sink = {&ms, memSinkWrite};
    g_newCalls = 0; g_newBytes = 0; g_trackNew = true;
    RowEncoder* enc = RowEncoder::attach(block, plan.totalBytes, plan);
    r.beginStatus = enc ? enc->begin(p, w, h, sink, ws, staged) : ERR_ARG;
    const uint32_t cw = (w + 1u) / 2u, ch = (h + 1u) / 2u;
    const uint32_t pws[4] = {w, cw, cw, w}, phs[4] = {h, ch, ch, h};
    const int planes = (p == Profile_I420_0x01) ? 3 : 4;
    if (r.beginStatus == OK) {
        r.pushStatus = OK;
        size_t off = 0;
        for (int c = 0; c < planes && r.pushStatus == OK; ++c) {
            for (uint32_t y = 0; y < phs[c] && r.pushStatus == OK; ++y)
                r.pushStatus = enc->push_row(raw + off + (size_t)y * pws[c], pws[c]);
            off += (size_t)pws[c] * phs[c];
        }
        if (r.pushStatus == OK) r.finishStatus = enc->finish();
    }
    r.stats = enc ? enc->stats() : EncodeStats();
    r.newCalls = g_newCalls; r.newBytes = g_newBytes; r.outputBytes = ms.pos;
    g_trackNew = false;
    out.resize(ms.pos);
    std::free(block);
    return r;
}

enum ChunkKind { CK_WHOLE = 0, CK_FIXED = 1, CK_RANDOM = 2, CK_BOUNDARY = 3 };
struct ChunkSpec { ChunkKind kind; size_t size; uint32_t seed; };

struct DecParams {
    DecodeOutputMode mode;
    ChunkKind kind;
    size_t size;
    uint32_t seed;
    size_t wholeCap;    // 0 = rawBytes
    size_t rowCap;      // 0 = w
    size_t historyCap;  // 0 = 65536
    size_t scratchCap;  // 0 = 1024
    DecParams() : mode(DecodeWholeRaw), kind(CK_WHOLE), size(0), seed(0),
        wholeCap(0), rowCap(0), historyCap(0), scratchCap(0) {}
};

struct DecRun {
    Status beginStatus, feedStatus, finishStatus;
    bool committedBeforeFinish, committedAfter, committedPremature, finishedAfter;
    bool guardsOk, outMatches, outputIsAllRaw;
    uint64_t newCalls, newBytes, feedCalls;
    uint64_t produced;
    DecodeInfo info;
    DecRun() : beginStatus(ERR_ARG), feedStatus(ERR_ARG), finishStatus(ERR_ARG),
        committedBeforeFinish(false), committedAfter(false), committedPremature(false), finishedAfter(false),
        guardsOk(false), outMatches(false), outputIsAllRaw(false), newCalls(0), newBytes(0), feedCalls(0),
        produced(0), info() {}
};

struct RowSinkCtx { uint8_t* data; size_t cap, pos; uint64_t calls; };
static bool rowSinkWrite(void* ctx, const uint8_t* d, size_t n) {
    RowSinkCtx* s = (RowSinkCtx*)ctx;
    ++s->calls;
    if (n > s->cap - s->pos) return false;
    if (n) std::memcpy(s->data + s->pos, d, n);
    s->pos += n;
    return true;
}
static bool allByte(const uint8_t* p, size_t n, uint8_t v) {
    for (size_t i = 0; i < n; ++i) if (p[i] != v) return false;
    return true;
}

// Runs decoder with explicit modes/buffers; all harness allocations occur outside
// the counted codec region. Guards surround caller raw/row/sink buffers.
static DecRun decodeRun(const uint8_t* stream, size_t len, uint32_t w, uint32_t h, uint8_t flags,
                        const DecParams& dp, const uint8_t* expectedRaw) {
    DecRun r;
    const uint64_t rawBytes64 = rawBytesForFlags(flags, w, h);
    const size_t rawBytes = (size_t)rawBytes64;
    const size_t guard = 64u;
    std::vector<uint8_t> rawHold;
    std::vector<uint8_t> sinkHold;
    uint8_t* block = nullptr;
    DecodePlan plan;
    DecodeWorkspace ws;
    ByteSink dummySink = {nullptr, nullptr};
    RowSinkCtx rsc = {nullptr, 0, 0, 0};
    DecodePlan p0;
    bool planOk = false;
    if (dp.mode == DecodeWholeRaw) {
        planOk = StreamDecoder::plan(DecodeWholeRaw, 0, &p0) == OK;
        plan = p0;
        rawHold.assign(rawBytes + 2u * guard, 0xA5u);
        block = allocAligned(plan.alignment, plan.totalBytes + guard);
        if (!block) return r;
        std::memset(block, 0xA5, plan.totalBytes + guard);
        ws.output = rawHold.data() + guard;
        ws.outputCapacity = dp.wholeCap ? dp.wholeCap : rawBytes;
        ws.inputScratch = block + plan.inputScratchOffset;
        ws.inputScratchCapacity = dp.scratchCap ? dp.scratchCap : plan.inputScratchBytes;
        ws.rowSink = dummySink;
    } else {
        planOk = StreamDecoder::plan(DecodeRowSink, w, &p0) == OK;
        plan = p0;
        sinkHold.assign(rawBytes + 2u * guard, 0xA5u);
        block = allocAligned(plan.alignment, plan.totalBytes + guard);
        if (!block) return r;
        std::memset(block, 0xA5, plan.totalBytes + guard);
        rsc.data = sinkHold.data() + guard; rsc.cap = rawBytes; rsc.pos = 0; rsc.calls = 0;
        ws.output = block + plan.rowOffset;
        ws.outputCapacity = dp.rowCap ? dp.rowCap : plan.rowBytes;
        ws.history = block + plan.historyOffset;
        ws.historyCapacity = dp.historyCap ? dp.historyCap : plan.historyBytes;
        ws.rowSink.ctx = &rsc; ws.rowSink.write = rowSinkWrite;
        ws.inputScratch = block + plan.inputScratchOffset;
        ws.inputScratchCapacity = dp.scratchCap ? dp.scratchCap : plan.inputScratchBytes;
    }
    if (!planOk) { std::free(block); return r; }

    uint64_t feedCalls = 0;
    bool premature = false;
    g_newCalls = 0; g_newBytes = 0; g_trackNew = true;
    StreamDecoder* dec = StreamDecoder::attach(block, plan.totalBytes, plan);
    r.beginStatus = dec ? dec->begin(ws, dp.mode) : ERR_ARG;
    if (r.beginStatus == OK) {
        r.feedStatus = NEED_MORE;
        auto feedOnce = [&](const uint8_t* p, size_t n) -> Status {
            ++feedCalls;
            Status s = dec->feed(p, n);
            if (dec->committed()) premature = true;
            return s;
        };
        if (dp.kind == CK_WHOLE) {
            r.feedStatus = feedOnce(stream, len);
        } else if (dp.kind == CK_FIXED || dp.kind == CK_RANDOM) {
            size_t pos = 0;
            uint32_t rng = dp.seed ? dp.seed : 1u;
            while (pos < len) {
                size_t take = 0;
                if (dp.kind == CK_FIXED) take = dp.size ? dp.size : 1u;
                else { rng = rng * 1664525u + 1013904223u; take = 1u + (size_t)(rng % 97u); }
                if (take > len - pos) take = len - pos;
                Status s = feedOnce(stream + pos, take);
                pos += take;
                if (s != NEED_MORE) { r.feedStatus = s; break; }
            }
        } else { // boundary
            const uint64_t Hlen = 5u + ulebLen(w) + ulebLen(h);
            size_t cuts[40]; int nc = 0;
            const size_t fixedCuts[] = {
                (size_t)(Hlen - 1u), (size_t)Hlen, (size_t)(Hlen + 1u), (size_t)(Hlen + 2u),
                (size_t)(Hlen + 3u), (size_t)(Hlen + 5u), (size_t)(Hlen + 7u), (size_t)(Hlen + 16u),
                len > 64u ? len - 64u : 0u, len > 32u ? len - 32u : 0u, len > 16u ? len - 16u : 0u,
                len > 12u ? len - 12u : 0u, len > 7u ? len - 7u : 0u,
                len > 6u ? len - 6u : 0u, len > 5u ? len - 5u : 0u, len > 4u ? len - 4u : 0u,
                len > 3u ? len - 3u : 0u, len > 2u ? len - 2u : 0u, len > 1u ? len - 1u : 0u
            };
            for (size_t c : fixedCuts) if (c > 0u && c < len && nc < 40) cuts[nc++] = c;
            std::sort(cuts, cuts + nc);
            int uniq = 0; for (int i = 0; i < nc; ++i) if (i == 0 || cuts[i] != cuts[i - 1]) cuts[uniq++] = cuts[i];
            size_t pos = 0; bool stop = false;
            for (int i = 0; i <= uniq && !stop; ++i) {
                const size_t to = (i < uniq) ? cuts[i] : len;
                if (to > pos) {
                    Status s = feedOnce(stream + pos, to - pos);
                    pos = to;
                    if (s != NEED_MORE) { r.feedStatus = s; stop = true; }
                }
            }
        }
        r.committedBeforeFinish = dec->committed();
        r.finishStatus = dec->finish();
        r.committedAfter = dec->committed();
        r.finishedAfter = dec->finished();
        r.info = dec->info();
        r.produced = (dp.mode == DecodeWholeRaw) ? rawBytes : (uint64_t)rsc.pos;
    } else {
        r.feedStatus = ERR_ARG; r.finishStatus = ERR_ARG;
        r.produced = 0;
    }
    r.committedPremature = premature;
    r.newCalls = g_newCalls; r.newBytes = g_newBytes; r.feedCalls = feedCalls;
    g_trackNew = false;

    bool guards = true;
    if (dp.mode == DecodeWholeRaw) {
        if (!allByte(rawHold.data(), guard, 0xA5u)) guards = false;
        if (!allByte(rawHold.data() + guard + rawBytes, guard, 0xA5u)) guards = false;
        if (!allByte(block + plan.totalBytes, guard, 0xA5u)) guards = false;
    } else {
        if (!allByte(block + plan.totalBytes, guard, 0xA5u)) guards = false;
        if (!allByte(sinkHold.data(), guard, 0xA5u)) guards = false;
        if (!allByte(sinkHold.data() + guard + rawBytes, guard, 0xA5u)) guards = false;
    }
    r.guardsOk = guards;
    if (expectedRaw && r.beginStatus == OK && r.committedAfter) {
        if (dp.mode == DecodeWholeRaw) {
            r.outMatches = (std::memcmp(rawHold.data() + guard, expectedRaw, rawBytes) == 0);
        } else {
            r.outMatches = (rsc.pos == rawBytes && std::memcmp(sinkHold.data() + guard, expectedRaw, rawBytes) == 0);
        }
    } else if (expectedRaw && r.beginStatus == OK) {
        // even without commit, report whether output bytes are already the full raw (tentative evidence)
        if (dp.mode == DecodeWholeRaw)
            r.outputIsAllRaw = (std::memcmp(rawHold.data() + guard, expectedRaw, rawBytes) == 0);
        else
            r.outputIsAllRaw = (rsc.pos == rawBytes && std::memcmp(sinkHold.data() + guard, expectedRaw, rawBytes) == 0);
    }
    if (expectedRaw && r.beginStatus == OK && r.feedStatus != NEED_MORE) {
        // For failed decodes, caller distinguishes tentative-complete via outputIsAllRaw.
        if (!r.outMatches) r.outMatches = r.outputIsAllRaw;
    }
    std::free(block);
    return r;
}

// ---------------- synthetic raw generation ----------------
static uint32_t xorshift32(uint32_t& x) {
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return x;
}
static void makeRaw(Profile p, uint32_t w, uint32_t h, int pattern, uint32_t seed, std::vector<uint8_t>& raw) {
    const uint32_t cw = (w + 1u) / 2u, ch = (h + 1u) / 2u;
    const int planes = (p == Profile_I420_0x01) ? 3 : 4;
    const uint64_t sizes[4] = {(uint64_t)w * h, (uint64_t)cw * ch, (uint64_t)cw * ch, (uint64_t)w * h};
    const uint32_t pw[4] = {w, cw, cw, w}, ph[4] = {h, ch, ch, h};
    uint64_t total = 0; for (int c = 0; c < planes; ++c) total += sizes[c];
    raw.assign((size_t)total, 0u);
    uint32_t rng = seed ? seed : 1u;
    uint64_t off = 0;
    for (int c = 0; c < planes; ++c) {
        for (uint32_t y = 0; y < ph[c]; ++y) {
            for (uint32_t x = 0; x < pw[c]; ++x) {
                uint8_t v = 0;
                switch (pattern) {
                case 0: v = 0; break;
                case 1: v = (uint8_t)((x * 13u + y * 7u + (uint32_t)c * 31u + seed) & 0xFFu); break;
                case 2: v = (uint8_t)(0x40u + (uint8_t)c * 11u); break; // all constant rows
                case 3: v = (uint8_t)((x & 1u) ? 0x99u : 0x11u); break; // nonconstant equal rows / worst stage
                case 4: v = (uint8_t)((y % 3u == 0u) ? ((x + (uint32_t)c) & 0xFFu) : 0x20u); break;
                default: rng = xorshift32(rng); v = (uint8_t)(rng >> 24); break;
                }
                raw[(size_t)(off + (uint64_t)y * pw[c] + x)] = v;
            }
        }
        off += sizes[c];
    }
}

// Bit buffer for manual malformed/grammar streams (test harness only).
struct BitBuf {
    std::vector<uint8_t> bytes;
    uint64_t acc; int nbits;
    BitBuf() : bytes(), acc(0), nbits(0) {}
    void put(uint32_t v, int n) {
        const uint64_t mask = n >= 32 ? 0xFFFFFFFFull : ((1ull << n) - 1ull);
        acc |= ((uint64_t)v & mask) << nbits; nbits += n;
        while (nbits >= 8) { bytes.push_back((uint8_t)(acc & 0xFFu)); acc >>= 8; nbits -= 8; }
    }
    void putZero(int n) { while (n > 0) { int k = n > 24 ? 24 : n; put(0u, k); n -= k; } }
    void finish() { if (nbits > 0) { bytes.push_back((uint8_t)(acc & 0xFFu)); acc = 0; nbits = 0; } }
};
static std::vector<uint8_t> makeManualStream(uint8_t flags, uint32_t w, uint32_t h, BitBuf& bits) {
    bits.finish();
    std::vector<uint8_t> s;
    s.push_back('Q'); s.push_back('N'); s.push_back('C'); s.push_back('2'); s.push_back(flags);
    auto putUleb = [&](uint32_t v) {
        do { uint8_t b = (uint8_t)(v & 0x7Fu); v >>= 7; if (v) b |= 0x80u; s.push_back(b); } while (v);
    };
    putUleb(w); putUleb(h);
    s.insert(s.end(), bits.bytes.begin(), bits.bytes.end());
    uint32_t crc = crc32Update(0xFFFFFFFFu, s.data(), s.size()) ^ 0xFFFFFFFFu;
    uint8_t tail[4]; writeLE32(tail, crc);
    s.insert(s.end(), tail, tail + 4);
    return s;
}

// ---------------- unit tests ----------------
static void dumpWorkspaceCsv(const char* path) {
    FILE* f = std::fopen(path, "wb"); if (!f) return;
    std::fprintf(f, "object,bytes,align,notes\n");
    std::fprintf(f, "sizeof(RowEncoder),%zu,%zu,encoder object including CRC/bit writer/stage state/group[16]/stats\n",
                 sizeof(RowEncoder), alignof(RowEncoder));
    std::fprintf(f, "sizeof(StreamDecoder),%zu,%zu,decoder object including header/CRC/bit cursor state\n",
                 sizeof(StreamDecoder), alignof(StreamDecoder));
    std::fprintf(f, "sizeof(EncoderBitWriter),%zu,%zu,inside RowEncoder\n", sizeof(EncoderBitWriter), alignof(EncoderBitWriter));
    std::fprintf(f, "sizeof(RowBitStage),%zu,%zu,inside RowEncoder; data bytes are external prefixStage\n", sizeof(RowBitStage), alignof(RowBitStage));
    std::fprintf(f, "sizeof(EncodeStats),%zu,%zu,inside RowEncoder\n", sizeof(EncodeStats), alignof(EncodeStats));
    std::fprintf(f, "sizeof(DecodeInfo),%zu,%zu,inside StreamDecoder\n", sizeof(DecodeInfo), alignof(DecodeInfo));
    EncodePlan p;
    for (int staged = 0; staged <= 1; ++staged) {
        RowEncoder::plan(Profile_Yuva_0x15, 65536u, 64u, staged != 0, 4096u, &p);
        std::fprintf(f, "EncodePlan_yuva15_staged%d_ostage4096,%zu,%zu,total=%zu stateOff=%zu state=%zu histOff=%zu hist=%zu stageOff=%zu stage=%zu outOff=%zu out=%zu\n",
                     staged, p.totalBytes, p.alignment, p.totalBytes, p.stateOffset, p.stateBytes,
                     p.historyOffset, p.historyBytes, p.prefixStageOffset, p.prefixStageBytes,
                     p.outputStageOffset, p.outputStageBytes);
    }
    DecodePlan d;
    StreamDecoder::plan(DecodeWholeRaw, 0, &d);
    std::fprintf(f, "DecodePlan_wholeRaw_65536,%zu,%zu,total=%zu stateOff=%zu state=%zu scratchOff=%zu scratch=%zu row=%zu history=%zu\n",
                 d.totalBytes, d.alignment, d.totalBytes, d.stateOffset, d.stateBytes, d.inputScratchOffset,
                 d.inputScratchBytes, d.rowBytes, d.historyBytes);
    StreamDecoder::plan(DecodeRowSink, 65536u, &d);
    std::fprintf(f, "DecodePlan_rowSink_maxW65536,%zu,%zu,total=%zu stateOff=%zu state=%zu scratchOff=%zu scratch=%zu rowOff=%zu row=%zu histOff=%zu hist=%zu\n",
                 d.totalBytes, d.alignment, d.totalBytes, d.stateOffset, d.stateBytes, d.inputScratchOffset,
                 d.inputScratchBytes, d.rowOffset, d.rowBytes, d.historyOffset, d.historyBytes);
    std::fprintf(f, "sizeof(RgbRowEncoder),%zu,%zu,encoder object incl. QOI color/prev/hint/tab2 state and stats; no heap\n",
                 sizeof(RgbRowEncoder), alignof(RgbRowEncoder));
    std::fprintf(f, "sizeof(RgbStreamDecoder),%zu,%zu,decoder object incl. QOI state and header/CRC/cursor state\n",
                 sizeof(RgbStreamDecoder), alignof(RgbStreamDecoder));
    RgbEncodePlan rp;
    RgbRowEncoder::plan(RgbProfile_Rgba32_0x24, 65536u, 64u, 4096u, &rp);
    std::fprintf(f, "RgbEncodePlan_rgba24_maxW65536_ostage4096,%zu,%zu,total=%zu state=%zu histOff=%zu hist=%zu outOff=%zu out=%zu\n",
                 rp.totalBytes, rp.alignment, rp.totalBytes, rp.stateBytes, rp.historyOffset, rp.historyBytes,
                 rp.outputStageOffset, rp.outputStageBytes);
    DecodePlan rd;
    RgbStreamDecoder::plan(RgbProfile_Rgba32_0x24, DecodeWholeRaw, 0, &rd);
    std::fprintf(f, "RgbDecodePlan_wholeRaw_rgba24,%zu,%zu,total=%zu state=%zu scratch=%zu row=%zu history=%zu\n",
                 rd.totalBytes, rd.alignment, rd.totalBytes, rd.stateBytes, rd.inputScratchBytes, rd.rowBytes, rd.historyBytes);
    RgbStreamDecoder::plan(RgbProfile_Rgba32_0x24, DecodeRowSink, 65536u, &rd);
    std::fprintf(f, "RgbDecodePlan_rowSink_rgba24_maxW65536,%zu,%zu,total=%zu state=%zu scratch=%zu row=%zu history=%zu\n",
                 rd.totalBytes, rd.alignment, rd.totalBytes, rd.stateBytes, rd.inputScratchBytes, rd.rowBytes, rd.historyBytes);
    std::fclose(f);
}

static void rgbUnitTests(Tally& t);

static void unitTests(const char* resultDir) {
    Tally t;

    // ---- workspace plan / attach / sizeof ----
    {
        EncodePlan p;
        Status s = RowEncoder::plan(Profile_Yuva_0x15, 130u, 9u, true, 4096u, &p);
        t.add("workspace", s == OK, "plan yuva");
        std::vector<uint8_t> seen(p.totalBytes, 0u);
        auto mark = [&](size_t off, size_t n) {
            bool overlap = false;
            for (size_t i = off; i < off + n; ++i) { if (i >= seen.size() || seen[i]) overlap = true; else seen[i] = 1u; }
            return !overlap;
        };
        t.add("workspace", mark(p.stateOffset, p.stateBytes), "state fields disjoint");
        t.add("workspace", mark(p.historyOffset, p.historyBytes), "history disjoint");
        t.add("workspace", mark(p.prefixStageOffset, p.prefixStageBytes), "stage disjoint");
        t.add("workspace", mark(p.outputStageOffset, p.outputStageBytes), "output stage disjoint");
        t.add("workspace", p.stateOffset % alignof(RowEncoder) == 0u, "state alignment");
        t.add("workspace", p.historyOffset % 8u == 0u && p.prefixStageOffset % 8u == 0u && p.outputStageOffset % 8u == 0u, "buffer offsets aligned");
        t.add("workspace", p.totalBytes % p.alignment == 0u && p.totalBytes >= p.outputStageOffset + p.outputStageBytes, "total aligned and covers fields");
        t.add("workspace", p.historyBytes == kHistoryBytes && p.prefixStageBytes == kPrefixStageBytes && p.outputStageBytes == 4096u, "fixed sizes");
        uint8_t* block = allocAligned(p.alignment, p.totalBytes);
        t.add("workspace", block != nullptr, "alloc");
        if (block) {
            RowEncoder* e1 = RowEncoder::attach(block, p.totalBytes, p);
            t.add("workspace", e1 != nullptr, "attach exact block");
            t.add("workspace", RowEncoder::attach(block, p.totalBytes - 1u, p) == nullptr, "attach rejects short block");
            t.add("workspace", RowEncoder::attach(block + 1, p.totalBytes, p) == nullptr, "attach rejects misaligned state");
            std::free(block);
        }
        EncodePlan p0;
        t.add("workspace", RowEncoder::plan(Profile_Yuva_0x15, 130u, 9u, false, 0u, &p0) == OK, "plan replay");
        t.add("workspace", p0.prefixStageBytes == 0u && p0.prefixStageOffset == p0.outputStageOffset, "replay no stage bytes");
        t.add("workspace", RowEncoder::plan(Profile_I420_0x01, 0u, 9u, true, 0u, &p) == ERR_DIMENSIONS, "zero dims error");
        t.add("workspace", RowEncoder::plan(Profile_I420_0x01, 65537u, 9u, true, 0u, &p) == ERR_LIMIT, "dim limit error");
        DecodePlan d;
        t.add("workspace", StreamDecoder::plan(DecodeRowSink, 65536u, &d) == OK, "decode plan row");
        t.add("workspace", d.rowBytes == 65536u && d.historyBytes == 65536u && d.inputScratchBytes == 1024u, "decode row plan sizes");
        uint8_t* db = allocAligned(d.alignment, d.totalBytes);
        if (db) {
            t.add("workspace", StreamDecoder::attach(db, d.totalBytes, d) != nullptr, "decoder attach exact");
            t.add("workspace", StreamDecoder::attach(db, d.totalBytes - 1u, d) == nullptr, "decoder attach short");
            std::free(db);
        } else t.add("workspace", false, "decode block alloc");
        StreamDecoder::plan(DecodeWholeRaw, 0, &d);
        t.add("workspace", d.historyBytes == 0u && d.rowBytes == 0u && d.inputScratchBytes == 1024u, "whole raw plan has zero history/row");
    }

    // ---- synthetic roundtrips and staged vs replay ----
    const Profile profiles[2] = {Profile_I420_0x01, Profile_Yuva_0x15};
    const uint32_t dims[][2] = {{1,1},{15,7},{16,1},{17,2},{18,1},{31,5},{64,64},{130,9},{256,64}};
    const int patterns[] = {0,1,2,3,4,5};
    std::vector<uint8_t> raw, ref, alt;
    for (int pi = 0; pi < 2; ++pi) {
        const Profile p = profiles[pi];
        for (size_t di = 0; di < sizeof(dims)/sizeof(dims[0]); ++di) {
            const uint32_t w = dims[di][0], h = dims[di][1];
            for (size_t pati = 0; pati < sizeof(patterns)/sizeof(patterns[0]); ++pati) {
                const int pattern = patterns[pati];
                makeRaw(p, w, h, pattern, (uint32_t)(w * 131u + h * 17u + pattern + pi * 77u), raw);
                const uint64_t rawBytes = rawBytesForProfile(p, w, h);
                if (raw.size() != (size_t)rawBytes) { t.add("encoder_roundtrip", false, "raw size"); continue; }
                std::vector<uint8_t> outRef;
                EncResult er = encodeRaw(p, w, h, raw.data(), raw.size(), true, 0u, outRef);
                const bool encOk = er.beginStatus == OK && er.pushStatus == OK && er.finishStatus == OK;
                t.add("encoder_roundtrip", encOk, "encode status");
                t.add("encoder_roundtrip", er.newCalls == 0u, "encoder new calls");
                t.add("encoder_roundtrip", er.stats.externalReads == raw.size(), "external single read count");
                t.add("encoder_roundtrip", er.stats.totalBytes == outRef.size(), "stats total bytes");
                t.add("encoder_roundtrip", er.stats.stageBytesPeak <= kPrefixStageBytes, "stage bytes peak bound");
                t.add("encoder_roundtrip", er.stats.stageDataPeak <= kPrefixStageBytes + 16u + 1u, "stage+group+held bound");
                if (!encOk) continue;
                // replay variant (no prefix stage) must produce identical bytes
                EncResult er2 = encodeRaw(p, w, h, raw.data(), raw.size(), false, 0u, alt);
                t.add("encoder_replay", er2.beginStatus == OK && er2.pushStatus == OK && er2.finishStatus == OK, "replay status");
                t.add("encoder_replay", er2.newCalls == 0u, "replay new calls");
                t.add("encoder_replay", er2.stats.externalReads == raw.size(), "replay external reads");
                t.add("encoder_replay", er2.stats.stageBytesPeak == 0u, "replay no stage");
                t.add("encoder_replay", alt == outRef, "replay byte-exact");
                // decode staged stream with whole feed + basic patterns
                const ChunkSpec pats[] = {{CK_WHOLE,0,0},{CK_FIXED,1,0},{CK_FIXED,7,0},{CK_RANDOM,0,0x1234567u + (uint32_t)(di * 13 + pati)},{CK_BOUNDARY,0,0}};
                for (const ChunkSpec& cs : pats) {
                    DecParams dp; dp.mode = DecodeWholeRaw; dp.kind = cs.kind; dp.size = cs.size; dp.seed = cs.seed;
                    DecRun dr = decodeRun(outRef.data(), outRef.size(), w, h, (uint8_t)p, dp, raw.data());
                    const bool ok = dr.beginStatus == OK && dr.feedStatus == NEED_MORE && dr.finishStatus == OK &&
                                    dr.committedAfter && !dr.committedBeforeFinish && !dr.committedPremature &&
                                    dr.outMatches && dr.guardsOk && dr.newCalls == 0u;
                    t.add("decoder_chunks", ok, "whole raw decode pattern");
                    t.add("decoder_chunks", dr.info.width == w && dr.info.height == h && dr.info.payloadBits == er.stats.payloadBits &&
                          dr.info.payloadBytes == er.stats.payloadBytes && dr.info.totalBytes == er.stats.totalBytes, "decode info matches encoder");
                }
                // RowSink with two patterns; sink result equals raw
                for (int k = 0; k < 2; ++k) {
                    DecParams dp; dp.mode = DecodeRowSink; dp.kind = k == 0 ? CK_WHOLE : CK_RANDOM; dp.size = 0; dp.seed = 0xABCDEF01u + (uint32_t)(di + pati);
                    DecRun dr = decodeRun(outRef.data(), outRef.size(), w, h, (uint8_t)p, dp, raw.data());
                    const bool ok = dr.beginStatus == OK && dr.feedStatus == NEED_MORE && dr.finishStatus == OK &&
                                    dr.committedAfter && !dr.committedBeforeFinish && !dr.committedPremature &&
                                    dr.outMatches && dr.guardsOk && dr.newCalls == 0u;
                    t.add("decoder_rowsink", ok, "row sink decode pattern");
                }
            }
        }
    }

    // ---- FORMAT §5 minimal example (0x15, 16x1) ----
    {
        std::vector<uint8_t> ex(16, 0u);
        ex[0] = 100u;
        makeRaw(Profile_Yuva_0x15, 16u, 1u, 0, 0, raw);
        // raw layout Y(16),U(4),V(4),A(16); set Y[0]=100 only
        raw.assign(rawBytesForProfile(Profile_Yuva_0x15, 16u, 1u), 0u);
        raw[0] = 100u;
        std::vector<uint8_t> out;
        EncResult er = encodeRaw(Profile_Yuva_0x15, 16u, 1u, raw.data(), raw.size(), true, 0u, out);
        const uint8_t wantHdr[7] = {0x51,0x4E,0x43,0x32,0x15,0x10,0x01};
        t.add("synthetic_example", er.finishStatus == OK && out.size() == 20u, "20 bytes total");
        t.add("synthetic_example", out.size() >= 7u && std::memcmp(out.data(), wantHdr, 7u) == 0, "header family 15 10 01");
        t.add("synthetic_example", er.stats.payloadBits == 69u && er.stats.payloadBytes == 9u, "69 payload bits/9 bytes");
        DecParams dp; DecRun dr = decodeRun(out.data(), out.size(), 16u, 1u, 0x15u, dp, raw.data());
        t.add("synthetic_example", dr.finishStatus == OK && dr.committedAfter && dr.outMatches, "example roundtrip");
    }

    // ---- adversarial width 65536: stage boundary / peak 4607 / cap ----
    for (int pi = 0; pi < 2; ++pi) {
        const Profile p = profiles[pi];
        const uint32_t w = 65536u, h = 2u;
        makeRaw(p, w, h, 3, 7u, raw);
        std::vector<uint8_t> out, out2;
        EncResult er = encodeRaw(p, w, h, raw.data(), raw.size(), true, 0u, out);
        const bool ok = er.beginStatus == OK && er.pushStatus == OK && er.finishStatus == OK;
        t.add("stage_boundary", ok, "65536x2 encode");
        t.add("stage_boundary", er.stats.stageBytesPeak == 4607u, "stage peak 4607 B at full width");
        t.add("stage_boundary", er.stats.stageBitsPeak == 36855u, "stage bits 36,855");
        t.add("stage_boundary", er.stats.groupBytesPeak <= 16u && er.stats.heldSamplePeak <= 1u, "group/held bounds");
        t.add("stage_boundary", er.stats.externalReads == raw.size(), "65536 external reads once");
        EncResult er2 = encodeRaw(p, w, h, raw.data(), raw.size(), false, 0u, out2);
        t.add("stage_boundary", er2.finishStatus == OK && out2 == out, "replay equals staged at 65536");
        t.add("stage_boundary", er2.stats.externalReads == raw.size() && er2.stats.stageBytesPeak == 0u, "replay audit");
        DecParams dp; DecRun dr = decodeRun(out.data(), out.size(), w, h, (uint8_t)p, dp, raw.data());
        t.add("stage_boundary", dr.finishStatus == OK && dr.committedAfter && dr.outMatches && dr.guardsOk, "65536 whole decode");
        // stage capacity 4,607 must fail begin before any output; 4,608 succeeds.
        EncodePlan plan;
        RowEncoder::plan(p, w, h, true, 0u, &plan);
        uint8_t* block = allocAligned(plan.alignment, plan.totalBytes);
        std::vector<uint8_t> tiny(16, 0u);
        if (block) {
            EncodeWorkspace ws = wsFromPlan(block, plan, true, 0u);
            ws.prefixStageCapacity = 4607u;
            MemSink ms; ms.data = tiny.data(); ms.cap = tiny.size(); ms.pos = 0; ms.calls = 0;
            ByteSink sink = {&ms, memSinkWrite};
            RowEncoder enc;
            g_newCalls = 0; g_trackNew = true;
            Status bs = enc.begin(p, w, h, sink, ws, true);
            g_trackNew = false;
            t.add("stage_boundary", bs == ERR_CAPACITY, "prefix stage 4607 rejected");
            t.add("stage_boundary", ms.pos == 0u && ms.calls == 0u && g_newCalls == 0u, "failed begin emits nothing");
            ws.historyCapacity = 65535u;
            t.add("stage_boundary", enc.begin(p, w, h, sink, ws, true) == ERR_CAPACITY, "history 65535 rejected");
            ws.historyCapacity = plan.historyBytes; ws.prefixStageCapacity = plan.prefixStageBytes;
            ws.outputStage = nullptr; ws.outputStageCapacity = 1u;
            t.add("stage_boundary", enc.begin(p, w, h, sink, ws, true) == ERR_CAPACITY, "null output stage rejected");
            std::free(block);
        } else t.add("stage_boundary", false, "block alloc");
    }

    // ---- optional output staging sizes produce identical bytes; sink short -> ERR_IO ----
    {
        const Profile p = Profile_Yuva_0x15;
        makeRaw(p, 130u, 9u, 1, 3u, raw);
        std::vector<uint8_t> base;
        EncResult er0 = encodeRaw(p, 130u, 9u, raw.data(), raw.size(), true, 0u, base);
        t.add("output_stage", er0.finishStatus == OK, "base encode");
        const size_t stages[] = {1u, 7u, 64u, 257u, 4096u};
        for (size_t si = 0; si < sizeof(stages)/sizeof(stages[0]); ++si) {
            std::vector<uint8_t> o;
            EncResult er = encodeRaw(p, 130u, 9u, raw.data(), raw.size(), true, stages[si], o);
            t.add("output_stage", er.finishStatus == OK && er.newCalls == 0u && o == base, "output stage identical");
        }
        std::vector<uint8_t> o;
        EncResult ers = encodeRaw(p, 130u, 9u, raw.data(), raw.size(), true, 64u, o, base.size() - 1u);
        t.add("output_stage", ers.pushStatus == ERR_IO || ers.finishStatus == ERR_IO, "sink capacity failure reports ERR_IO");
        t.add("output_stage", o.size() <= base.size() - 1u, "sink failure stays within capacity");
    }

    // ---- row-poison test: encoder must not retain caller row after push_row ----
    {
        const Profile p = Profile_Yuva_0x15;
        const uint32_t w = 130u, h = 9u;
        makeRaw(p, w, h, 1, 11u, raw);
        std::vector<uint8_t> expected;
        EncResult eref = encodeRaw(p, w, h, raw.data(), raw.size(), true, 0u, expected);
        (void)eref;
        EncodePlan plan; RowEncoder::plan(p, w, h, true, 0u, &plan);
        uint8_t* block = allocAligned(plan.alignment, plan.totalBytes);
        std::vector<uint8_t> out(encodeBound(p, w, h), 0u);
        std::vector<uint8_t> rowbuf(65536u, 0xEEu);
        if (block) {
            EncodeWorkspace ws = wsFromPlan(block, plan, true, 0u);
            MemSink ms; ms.data = out.data(); ms.cap = out.size(); ms.pos = 0; ms.calls = 0;
            ByteSink sink = {&ms, memSinkWrite};
            RowEncoder enc;
            Status s = enc.begin(p, w, h, sink, ws, true);
            const uint32_t cw = (w + 1u) / 2u, ch = (h + 1u) / 2u;
            const uint32_t pws[4] = {w, cw, cw, w}, phs[4] = {h, ch, ch, h};
            size_t off = 0;
            for (int c = 0; s == OK && c < 4; ++c) {
                for (uint32_t y = 0; s == OK && y < phs[c]; ++y) {
                    std::memcpy(rowbuf.data(), raw.data() + off + (size_t)y * pws[c], pws[c]);
                    s = enc.push_row(rowbuf.data(), pws[c]);
                    std::memset(rowbuf.data(), 0xEE, pws[c]); // caller reuses/invalidates row immediately
                }
                off += (size_t)pws[c] * phs[c];
            }
            if (s == OK) s = enc.finish();
            EncodeStats st = enc.stats();
            t.add("row_poison", s == OK && ms.pos == expected.size() && std::memcmp(out.data(), expected.data(), expected.size()) == 0, "poisoned row buffer did not affect stream");
            t.add("row_poison", st.externalReads == raw.size() && st.totalBytes == expected.size(), "poison audit counters");
            std::free(block);
        } else t.add("row_poison", false, "alloc");
    }

    // ---- negative / grammar / capacity tests on synthetic streams ----
    {
        const uint32_t w = 32u, h = 4u;
        makeRaw(Profile_Yuva_0x15, w, h, 5, 42u, raw);
        std::vector<uint8_t> good;
        EncResult er = encodeRaw(Profile_Yuva_0x15, w, h, raw.data(), raw.size(), true, 0u, good);
        t.add("negative", er.finishStatus == OK, "base synthetic encode");
        if (er.finishStatus == OK) {
            std::vector<uint8_t> mut(good.size() + 8u, 0u);
            auto reset = [&]() { std::memcpy(mut.data(), good.data(), good.size()); };
            // CRC tail byte flips
            for (int i = 0; i < 4; ++i) {
                reset(); mut[good.size() - 1u - (size_t)i] ^= 0x01u;
                DecParams dp; DecRun dr = decodeRun(mut.data(), good.size(), w, h, 0x15u, dp, raw.data());
                t.add("negative", dr.feedStatus == ERR_CRC && dr.finishStatus == ERR_CRC && !dr.committedAfter && dr.guardsOk, "tail CRC flip");
                t.add("negative", dr.outMatches, "CRC failure leaves full raw tentative but uncommitted");
            }
            // trailing bytes
            for (int i = 0; i < 2; ++i) {
                reset(); mut[good.size()] = (uint8_t)(i == 0 ? 0x00 : 0xFF);
                DecParams dp; DecRun dr = decodeRun(mut.data(), good.size() + 1u, w, h, 0x15u, dp, raw.data());
                t.add("negative", dr.feedStatus == ERR_TRAILING && dr.finishStatus == ERR_TRAILING && !dr.committedAfter && dr.guardsOk, "trailing byte rejected");
            }
            // truncation
            const size_t truncs[] = {1u, 4u, good.size() / 2u};
            for (size_t k = 0; k < 3; ++k) {
                reset(); size_t cut = good.size() - truncs[k];
                DecParams dp; DecRun dr = decodeRun(mut.data(), cut, w, h, 0x15u, dp, nullptr);
                t.add("negative", dr.finishStatus == ERR_TRUNCATED && !dr.committedAfter && dr.guardsOk, "truncation rejected");
            }
            // padding bit (if pad bits exist)
            if (er.stats.padBits > 0u) {
                reset(); mut[good.size() - 5u] |= (uint8_t)(1u << (8u - er.stats.padBits));
                DecParams dp; DecRun dr = decodeRun(mut.data(), good.size(), w, h, 0x15u, dp, raw.data());
                t.add("negative", dr.feedStatus == ERR_PADDING && dr.finishStatus == ERR_PADDING && !dr.committedAfter && dr.guardsOk, "padding bit rejected");
                t.add("negative", dr.outputIsAllRaw, "padding failure leaves raw tentative");
            }
            // RowSink tentative: full raw delivered but CRC failure does not commit
            {
                reset(); mut[good.size() - 1u] ^= 0x01u;
                DecParams dp; dp.mode = DecodeRowSink;
                DecRun dr = decodeRun(mut.data(), good.size(), w, h, 0x15u, dp, raw.data());
                t.add("decoder_tentative", dr.feedStatus == ERR_CRC && !dr.committedAfter && dr.guardsOk, "rowsink CRC failure uncommitted");
                t.add("decoder_tentative", dr.outputIsAllRaw && dr.produced == raw.size(), "rowsink delivered all tentative rows before CRC rejection");
            }
            // Decoder refuses feeds after error; sticky status.
            {
                reset(); mut[good.size() - 1u] ^= 0x01u;
                std::vector<uint8_t> rawout(raw.size(), 0u);
                DecodePlan plan; StreamDecoder::plan(DecodeWholeRaw, 0, &plan);
                uint8_t* block = allocAligned(plan.alignment, plan.totalBytes);
                if (block) {
                    DecodeWorkspace ws; ws.output = rawout.data(); ws.outputCapacity = rawout.size();
                    ws.inputScratch = block + plan.inputScratchOffset; ws.inputScratchCapacity = plan.inputScratchBytes;
                    StreamDecoder dec; Status bs = dec.begin(ws, DecodeWholeRaw);
                    Status fs = dec.feed(mut.data(), good.size());
                    Status again = dec.feed(mut.data(), 3u);
                    Status fin = dec.finish();
                    Status fin2 = dec.finish();
                    t.add("decoder_sticky", bs == OK && fs == ERR_CRC && again == ERR_CRC && fin == ERR_CRC && fin2 == ERR_CRC, "sticky after CRC error");
                    t.add("decoder_sticky", !dec.committed() && dec.finished() && dec.error() == ERR_CRC, "no commit after sticky error");
                    std::free(block);
                } else t.add("decoder_sticky", false, "alloc");
            }
            // Successful path: not committed before finish; feed after finish rejected.
            {
                std::vector<uint8_t> rawout(raw.size(), 0u);
                DecodePlan plan; StreamDecoder::plan(DecodeWholeRaw, 0, &plan);
                uint8_t* block = allocAligned(plan.alignment, plan.totalBytes);
                if (block) {
                    DecodeWorkspace ws; ws.output = rawout.data(); ws.outputCapacity = rawout.size();
                    ws.inputScratch = block + plan.inputScratchOffset; ws.inputScratchCapacity = plan.inputScratchBytes;
                    StreamDecoder dec; Status bs = dec.begin(ws, DecodeWholeRaw);
                    Status fs = dec.feed(good.data(), good.size());
                    bool cBefore = dec.committed();
                    Status f = dec.finish();
                    bool cAfter = dec.committed();
                    Status extra = dec.feed(good.data(), 1u);
                    t.add("decoder_sticky", bs == OK && fs == NEED_MORE && !cBefore && f == OK && cAfter, "commit only at finish");
                    t.add("decoder_sticky", extra == ERR_TRAILING && cAfter, "feed after finish rejected with trailing");
                    std::free(block);
                } else t.add("decoder_sticky", false, "alloc2");
            }
            // Header mutations and early failures.
            reset(); mut[0] = 'X';
            {
                DecParams dp; DecRun dr = decodeRun(mut.data(), good.size(), w, h, 0x15u, dp, nullptr);
                t.add("header_errors", dr.feedStatus == ERR_MAGIC && !dr.committedAfter && dr.guardsOk, "bad magic");
            }
            reset(); std::memcpy(mut.data(), "QNC1", 4u);
            {
                DecParams dp; DecRun dr = decodeRun(mut.data(), good.size(), w, h, 0x15u, dp, nullptr);
                t.add("header_errors", dr.feedStatus == ERR_LEGACY && !dr.committedAfter, "legacy magic");
            }
            for (int k = 0; k < 2; ++k) {
                reset(); mut[4] = k == 0 ? 0x00u : 0x24u;
                DecParams dp; dp.mode = DecodeRowSink;
                DecRun dr = decodeRun(mut.data(), good.size(), w, h, k == 0 ? 0x00u : 0x24u, dp, nullptr);
                t.add("header_errors", dr.feedStatus == ERR_UNSUPPORTED && !dr.committedAfter, "legal unsupported flags");
            }
            reset(); mut[4] = 0x02u;
            {
                DecParams dp; DecRun dr = decodeRun(mut.data(), good.size(), w, h, 0x15u, dp, nullptr);
                t.add("header_errors", dr.feedStatus == ERR_FLAGS && !dr.committedAfter, "invalid flags");
            }
            // Header truncated at 3 bytes
            {
                DecParams dp; DecRun dr = decodeRun(good.data(), 3u, w, h, 0x15u, dp, nullptr);
                t.add("header_errors", dr.finishStatus == ERR_TRUNCATED && !dr.committedAfter && dr.guardsOk, "header truncated");
            }
        }
    }

    // ---- manual header boundaries (feed one byte at a time) ----
    {
        auto headerCase = [&](const std::vector<uint8_t>& hdr, Status expected) {
            std::vector<uint8_t> out(4096u, 0u);
            DecodePlan plan; StreamDecoder::plan(DecodeWholeRaw, 0, &plan);
            uint8_t* block = allocAligned(plan.alignment, plan.totalBytes);
            if (!block) { t.add("header_errors", false, "alloc"); return; }
            DecodeWorkspace ws; ws.output = out.data(); ws.outputCapacity = out.size();
            ws.inputScratch = block + plan.inputScratchOffset; ws.inputScratchCapacity = plan.inputScratchBytes;
            StreamDecoder dec; (void)dec.begin(ws, DecodeWholeRaw);
            Status got = OK;
            for (size_t i = 0; i < hdr.size() && got == OK; ++i) {
                got = dec.feed(&hdr[i], 1u);
                if (got == NEED_MORE) { got = OK; continue; }
                break;
            }
            if (got == OK) got = dec.finish();
            t.add("header_errors", got == expected && !dec.committed(), "manual header status");
            std::free(block);
        };
        headerCase({'Q','N','C','2',0x15,0x00,0x01}, ERR_DIMENSIONS);
        headerCase({'Q','N','C','2',0x15,0x80,0x00,0x01}, ERR_GRAMMAR);
        headerCase({'Q','N','C','2',0x15,0x81,0x80,0x04,0x01}, ERR_LIMIT);
        headerCase({'Q','N','C','2',0x15,0x80,0x80,0x80,0x01}, ERR_LIMIT);
        headerCase({'Q','N','C','2',0x02,0x01,0x01}, ERR_FLAGS);
        headerCase({'Q','N','C','2'}, ERR_TRUNCATED);
    }

    // ---- manual grammar streams with valid CRC ----
    {
        auto grammarCase = [&](uint8_t flags, uint32_t w, uint32_t h, BitBuf& bits, Status expected, const char* name) {
            std::vector<uint8_t> s = makeManualStream(flags, w, h, bits);
            DecParams dp; DecRun dr = decodeRun(s.data(), s.size(), w, h, flags, dp, nullptr);
            t.add("grammar_errors", dr.feedStatus == expected && !dr.committedAfter && dr.guardsOk, name);
        };
        { // 0x15 first-row gap8 pred=1 -> ERR_PREFIX
            BitBuf b; b.put(0u, 1); b.put(15u, 4); b.put(1u, 1); b.put(15u, 4); b.put(1u, 1);
            b.putZero(64);
            grammarCase(0x15, 16u, 1u, b, ERR_PREFIX, "gap8 first-row pred=1");
        }
        { // 0x15 gap8 8-bit u==0 -> ERR_GRAMMAR
            BitBuf b; b.put(0u, 1); b.put(15u, 4); b.put(1u, 1); b.put(15u, 4); b.put(0u, 1);
            b.put(1u, 1);            // gamma(1)=1, g=0
            b.put(0u, 8);            // u==0 invalid
            b.putZero(32);
            grammarCase(0x15, 16u, 1u, b, ERR_GRAMMAR, "gap8 u==0");
        }
        { // 0x15 gap8 gamma overlong (17 zeros before 1) -> ERR_RUN
            BitBuf b; b.put(0u, 1); b.put(15u, 4); b.put(1u, 1); b.put(15u, 4); b.put(0u, 1);
            b.putZero(17); b.put(1u, 1); b.putZero(32);
            grammarCase(0x15, 16u, 1u, b, ERR_RUN, "gap8 gamma k>16");
        }
        { // 0x15 gap8 zero gap crossing block: gamma(18) -> g=17 > 16 -> ERR_RUN
            BitBuf b; b.put(0u, 1); b.put(15u, 4); b.put(1u, 1); b.put(15u, 4); b.put(0u, 1);
            // gamma(18): k=4 zeros, then 5 bits of 18 MSB-first = 10010
            b.putZero(4); b.put(1u, 1); b.put(0u, 1); b.put(0u, 1); b.put(1u, 1); b.put(0u, 1);
            b.putZero(32);
            grammarCase(0x15, 16u, 1u, b, ERR_RUN, "gap8 gap > n");
        }
        { // 0x15 first-row old UP (inner=0) -> ERR_PREFIX
            BitBuf b; b.put(0u, 1); b.put(15u, 4); b.put(1u, 1); b.put(0u, 4); b.putZero(32);
            grammarCase(0x15, 16u, 1u, b, ERR_PREFIX, "0x15 first-row old UP");
        }
        { // 0x0D nested tag15 on row1 -> ERR_GRAMMAR
            BitBuf b; b.put(0u, 1); b.put(0u, 4); // row0 CODED + all-zero GH tag0
            b.put(0u, 1); // row1 CODED
            b.put(15u, 4); b.put(1u, 1); b.put(15u, 4);
            b.putZero(32);
            // Formal build: legacy 0x0D is not a supported layout -> ERR_FLAGS before parsing.
            grammarCase(0x0D, 16u, 2u, b, ERR_FLAGS, "0x0D rejected as ERR_FLAGS");
        }
        { // RUN token over a short tail -> ERR_RUN (W=17, first full zero block, tail RUN)
            BitBuf b; b.put(0u, 1); b.put(0u, 4); b.put(15u, 4); b.put(0u, 1); b.putZero(32);
            grammarCase(0x15, 17u, 1u, b, ERR_RUN, "RUN covers short tail");
        }
        { // I420 baseline Rice overlong q>255 -> ERR_BITS
            BitBuf b; b.put(8u, 4); b.putZero(256); b.putZero(32);
            grammarCase(0x01, 16u, 1u, b, ERR_BITS, "Rice q>255");
        }
        { // I420 baseline noncanonical tag14 (escaped u<4) -> ERR_GRAMMAR
            BitBuf b; b.put(14u, 4); b.putZero(4); b.put(3u, 8); b.putZero(32);
            grammarCase(0x01, 16u, 1u, b, ERR_GRAMMAR, "tag14 u<4");
        }
    }

    // ---- decoder capacity and planner buffer failures ----
    {
        const uint32_t w = 32u, h = 4u;
        makeRaw(Profile_Yuva_0x15, w, h, 5, 7u, raw);
        std::vector<uint8_t> good;
        EncResult er = encodeRaw(Profile_Yuva_0x15, w, h, raw.data(), raw.size(), true, 0u, good);
        t.add("decoder_capacity", er.finishStatus == OK, "capacity base encode");
        if (er.finishStatus == OK) {
            { DecParams dp; dp.mode = DecodeWholeRaw; dp.wholeCap = raw.size() - 1u;
              DecRun dr = decodeRun(good.data(), good.size(), w, h, 0x15u, dp, nullptr);
              t.add("decoder_capacity", dr.beginStatus == OK && dr.feedStatus == ERR_CAPACITY && !dr.committedAfter && dr.guardsOk, "whole raw cap raw-1 rejected"); }
            { DecParams dp; dp.mode = DecodeRowSink; dp.rowCap = w - 1u;
              DecRun dr = decodeRun(good.data(), good.size(), w, h, 0x15u, dp, nullptr);
              t.add("decoder_capacity", dr.beginStatus == OK && dr.feedStatus == ERR_CAPACITY && !dr.committedAfter && dr.guardsOk, "row sink cap w-1 rejected"); }
            { DecParams dp; dp.mode = DecodeRowSink; dp.historyCap = 65535u;
              DecRun dr = decodeRun(good.data(), good.size(), w, h, 0x15u, dp, nullptr);
              t.add("decoder_capacity", dr.beginStatus == ERR_CAPACITY && !dr.committedAfter && dr.guardsOk, "row sink history 65535 rejected"); }
            { DecParams dp; dp.mode = DecodeRowSink; dp.scratchCap = 1023u;
              DecRun dr = decodeRun(good.data(), good.size(), w, h, 0x15u, dp, nullptr);
              t.add("decoder_capacity", dr.beginStatus == ERR_CAPACITY && !dr.committedAfter && dr.guardsOk, "input scratch 1023 rejected"); }
            // null/short output at begin
            {
                StreamDecoder dec; DecodeWorkspace ws;
                uint8_t scratch[1024]; ws.inputScratch = scratch; ws.inputScratchCapacity = sizeof scratch;
                t.add("decoder_capacity", dec.begin(ws, DecodeWholeRaw) == ERR_CAPACITY, "null whole output rejected");
                t.add("decoder_capacity", dec.begin(ws, DecodeRowSink) == ERR_ARG, "missing row sink rejected");
            }
        }
    }

    rgbUnitTests(t);
    dumpWorkspaceCsv((std::string(resultDir) + "/workspace.csv").c_str());
    t.dumpCsv((std::string(resultDir) + "/unit_results.csv").c_str());
    t.dumpSamples();
    std::printf("UNIT checks=%d fails=%d\n", t.totalChecks(), t.totalFails());
}

// ---------------- actual stream verification ----------------
struct Item { std::string id; unsigned flags; uint32_t w, h; std::string rawPath, refPath; };

static bool loadManifest(const char* path, std::vector<Item>& items) {
    std::ifstream f(path);
    if (!f) return false;
    std::string line;
    bool first = true;
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        if (first) { first = false; if (line.compare(0, 2, "id") == 0) continue; }
        std::vector<std::string> cols;
        size_t start = 0;
        for (;;) {
            size_t pos = line.find('\t', start);
            if (pos == std::string::npos) { cols.push_back(line.substr(start)); break; }
            cols.push_back(line.substr(start, pos - start));
            start = pos + 1;
        }
        if (cols.size() < 6) return false;
        Item it;
        it.id = cols[0];
        it.flags = (unsigned)std::strtoul(cols[1].c_str(), nullptr, 16);
        it.w = (uint32_t)std::strtoul(cols[2].c_str(), nullptr, 10);
        it.h = (uint32_t)std::strtoul(cols[3].c_str(), nullptr, 10);
        it.rawPath = cols[4]; it.refPath = cols[5];
        items.push_back(it);
    }
    return true;
}

static void actualTests(const char* manifestPath, const char* outCsv, const char* suite, int limit, int mode) {
    Tally t;
    std::vector<Item> items;
    if (!loadManifest(manifestPath, items)) { std::printf("manifest load failed: %s\n", manifestPath); return; }
    if (limit > 0 && (size_t)limit < items.size()) items.resize((size_t)limit);
    FILE* csv = std::fopen(outCsv, "wb");
    if (csv) {
        std::fprintf(csv, "id,profile,w,h,raw_bytes,ref_bytes,enc_equal_staged,enc_equal_replay,enc_payload_bits,enc_bytes,enc_external_reads,enc_new_calls_staged,enc_new_calls_replay,stage_bytes_peak,stage_data_peak,group_bytes_peak,held_peak,dec_whole_patterns_ok,dec_rowsink_patterns_ok,dec_new_calls_max,neg_crc_flips_ok,neg_trailing_ok,neg_truncated_ok,neg_padding_eligible,neg_padding_ok,cap_whole_ok,cap_row_ok,cap_history_ok,cap_scratch_ok,relabel_0d_rejected,relabel_0d_ok,crc_flips_tested,trailing_variants_tested,truncations_tested,patterns_per_mode,decode_tested,neg_tested\n");
    }
    const ChunkSpec patternsFull[] = {
        {CK_WHOLE, 0, 0}, {CK_FIXED, 1, 0}, {CK_FIXED, 2, 0}, {CK_FIXED, 3, 0},
        {CK_FIXED, 7, 0}, {CK_FIXED, 64, 0},
        {CK_RANDOM, 0, 0x1234567u}, {CK_RANDOM, 0, 0x9E3779B9u}, {CK_BOUNDARY, 0, 0}
    };
    const ChunkSpec patternsLight[] = {
        {CK_WHOLE, 0, 0}, {CK_FIXED, 7, 0}, {CK_FIXED, 64, 0},
        {CK_RANDOM, 0, 0x1234567u}, {CK_BOUNDARY, 0, 0}
    };
    const bool fullMode = (mode == 0);
    const ChunkSpec patternsSingle[] = {{CK_WHOLE, 0, 0}};
    const ChunkSpec* patterns = fullMode ? patternsFull : (mode == 1 ? patternsLight : patternsSingle);
    const int nPat = fullMode ? (int)(sizeof(patternsFull) / sizeof(patternsFull[0]))
                             : (mode == 1 ? (int)(sizeof(patternsLight) / sizeof(patternsLight[0])) : 1);
    const bool testDecode = (mode == 0 || mode == 1 || mode == 3);
    const bool testNeg = (mode == 0 || mode == 1);
    const int crcFlipsTested = fullMode ? 4 : 1;
    const int trailingVariantsTested = fullMode ? 2 : 1;
    const int truncTests = fullMode ? 3 : 2;
    std::vector<uint8_t> raw, ref, out, out2, mut;
    uint64_t totalRaw = 0, totalRef = 0, totalFeeds = 0;
    for (size_t idx = 0; idx < items.size(); ++idx) {
        const Item& it = items[idx];
        t.add("actual_manifest", readFile(it.rawPath, raw), it.id + " raw read");
        t.add("actual_manifest", readFile(it.refPath, ref), it.id + " ref read");
        if (raw.empty() || ref.empty()) continue;
        const Profile p = (Profile)(uint8_t)it.flags;
        const bool isYuva = (p == Profile_Yuva_0x15);
        const bool isControl = (suite && std::strcmp(suite, "control") == 0);
        const uint64_t rawBytes = rawBytesForProfile(p, it.w, it.h);
        t.add("actual_manifest", rawBytes == raw.size(), it.id + " raw size");
        totalRaw += raw.size(); totalRef += ref.size();

        // --- encode default staged ---
        EncResult er = encodeRaw(p, it.w, it.h, raw.data(), raw.size(), true, 0u, out);
        bool encEq = er.beginStatus == OK && er.pushStatus == OK && er.finishStatus == OK && out == ref;
        t.add("actual_encode", encEq, it.id + " staged byte-exact vs reference");
        t.add("actual_encode", er.newCalls == 0u, it.id + " staged new calls");
        t.add("actual_encode", er.stats.externalReads == raw.size(), it.id + " external reads == raw bytes");
        t.add("actual_encode", er.stats.totalBytes == ref.size(), it.id + " stats total");
        t.add("actual_encode", er.stats.stageBytesPeak <= kPrefixStageBytes && er.stats.stageDataPeak <= kPrefixStageBytes + 17u, it.id + " stage bounds");
        // --- encode history-replay variant ---
        EncResult er2 = encodeRaw(p, it.w, it.h, raw.data(), raw.size(), false, 0u, out2);
        bool encReplayEq = er2.beginStatus == OK && er2.pushStatus == OK && er2.finishStatus == OK && out2 == ref;
        t.add("actual_encode", encReplayEq, it.id + " replay byte-exact vs reference");
        t.add("actual_encode", er2.newCalls == 0u, it.id + " replay new calls");
        t.add("actual_encode", er2.stats.externalReads == raw.size(), it.id + " replay external reads");
        t.add("actual_encode", er2.stats.stageBytesPeak == 0u, it.id + " replay stage zero");

        // optional output-stage variant on first items of each suite
        if (!isControl && idx < 2 && er.finishStatus == OK) {
            const size_t stages[] = {1u, 64u, 257u, 4096u};
            for (size_t si = 0; si < sizeof(stages)/sizeof(stages[0]); ++si) {
                std::vector<uint8_t> oo;
                EncResult eo = encodeRaw(p, it.w, it.h, raw.data(), raw.size(), true, stages[si], oo);
                t.add("actual_output_stage", eo.finishStatus == OK && eo.newCalls == 0u && oo == ref, it.id + " output stage identical");
            }
        }

        // --- valid chunk patterns: whole raw and row sink ---
        bool wholeOk = true, sinkOk = true;
        uint64_t maxNew = 0;
        if (!isControl && testDecode) {
            for (int k = 0; k < nPat; ++k) {
                for (int mode = 0; mode < 2; ++mode) {
                    DecParams dp;
                    dp.mode = mode == 0 ? DecodeWholeRaw : DecodeRowSink;
                    dp.kind = patterns[k].kind; dp.size = patterns[k].size; dp.seed = patterns[k].seed;
                    DecRun dr = decodeRun(ref.data(), ref.size(), it.w, it.h, it.flags, dp, raw.data());
                    const bool ok = dr.beginStatus == OK && dr.feedStatus == NEED_MORE && dr.finishStatus == OK &&
                                    dr.committedAfter && !dr.committedBeforeFinish && !dr.committedPremature &&
                                    dr.outMatches && dr.guardsOk && dr.newCalls == 0u &&
                                    dr.info.width == it.w && dr.info.height == it.h &&
                                    dr.info.payloadBits == er.stats.payloadBits && dr.info.payloadBytes == er.stats.payloadBytes &&
                                    dr.info.totalBytes == ref.size() &&
                                    dr.info.rows == (uint64_t)it.h * (isYuva ? 2u : 1u) + 2u * (uint64_t)((it.h + 1u) / 2u);
                    if (!ok) {
                        if (mode == 0) wholeOk = false; else sinkOk = false;
                        char buf[160];
                        std::snprintf(buf, sizeof buf, "%s p%d m%d bs=%s fs=%s fin=%s cb=%d ca=%d cp=%d om=%d gd=%d new=%llu rows=%llu/%llu",
                                      it.id.c_str(), k, mode, statusName(dr.beginStatus), statusName(dr.feedStatus),
                                      statusName(dr.finishStatus), dr.committedBeforeFinish ? 1 : 0, dr.committedAfter ? 1 : 0,
                                      dr.committedPremature ? 1 : 0, dr.outMatches ? 1 : 0, dr.guardsOk ? 1 : 0,
                                      (unsigned long long)dr.newCalls, (unsigned long long)dr.info.rows,
                                      (unsigned long long)((uint64_t)it.h * (isYuva ? 2u : 1u) + 2u * (uint64_t)((it.h + 1u) / 2u)));
                        t.add("actual_decode", false, buf);
                    }
                    if (dr.newCalls > maxNew) maxNew = dr.newCalls;
                    totalFeeds += dr.feedCalls;
                }
            }
            t.add("actual_decode", wholeOk, it.id + " all whole-raw chunk patterns");
            t.add("actual_decode", sinkOk, it.id + " all row-sink chunk patterns");
            t.add("actual_decode", maxNew == 0u, it.id + " decoder new calls zero");
        }

        // --- negative battery (whole-raw unless noted) ---
        bool crcOk = true, trailOk = true, truncOk = true, padEligible = false, padOk = true;
        bool capWhole = false, capRow = false, capHist = false, capScr = false;
        int relabelRejected = 0, relabelOk = 0;
        if (!isControl && testNeg) {
            mut.assign(ref.size() + 8u, 0u);
            auto reset = [&]() { std::memcpy(mut.data(), ref.data(), ref.size()); };
            for (int i = 0; i < crcFlipsTested; ++i) {
                reset(); mut[ref.size() - 1u - (size_t)i] ^= 0x01u;
                DecParams dp; DecRun dr = decodeRun(mut.data(), ref.size(), it.w, it.h, it.flags, dp, raw.data());
                if (!(dr.feedStatus == ERR_CRC && dr.finishStatus == ERR_CRC && !dr.committedAfter && dr.guardsOk &&
                      dr.outputIsAllRaw && dr.newCalls == 0u)) {
                    crcOk = false;
                    t.add("actual_negative", false, it.id + " CRC tail flip rejected/uncommitted/tentative");
                }
            }
            t.add("actual_negative", crcOk, it.id + " CRC tail byte flip(s)");
            for (int i = 0; i < trailingVariantsTested; ++i) {
                reset(); mut[ref.size()] = (uint8_t)(fullMode && i == 0 ? 0x00 : 0xA5);
                DecParams dp; DecRun dr = decodeRun(mut.data(), ref.size() + 1u, it.w, it.h, it.flags, dp, raw.data());
                if (!(dr.feedStatus == ERR_TRAILING && dr.finishStatus == ERR_TRAILING && !dr.committedAfter && dr.guardsOk &&
                      dr.outputIsAllRaw)) {
                    trailOk = false;
                    t.add("actual_negative", false, it.id + " trailing byte rejected");
                }
            }
            t.add("actual_negative", trailOk, it.id + " trailing byte(s) rejected");
            const size_t truncs[] = {1u, 4u, ref.size() / 2u};
            for (int k = 0; k < truncTests; ++k) {
                reset(); size_t cut = ref.size() - truncs[k];
                if (cut == 0u) continue;
                DecParams dp; DecRun dr = decodeRun(mut.data(), cut, it.w, it.h, it.flags, dp, nullptr);
                if (!(dr.feedStatus == NEED_MORE && dr.finishStatus == ERR_TRUNCATED && !dr.committedAfter && dr.guardsOk)) {
                    truncOk = false;
                    t.add("actual_negative", false, it.id + " truncation rejected with ERR_TRUNCATED");
                }
            }
            t.add("actual_negative", truncOk, it.id + " truncation by 1/4/half bytes");
            if (er.stats.padBits > 0u) {
                padEligible = true;
                reset();
                mut[ref.size() - 5u] |= (uint8_t)(1u << (8u - er.stats.padBits));
                DecParams dp; DecRun dr = decodeRun(mut.data(), ref.size(), it.w, it.h, it.flags, dp, raw.data());
                if (!(dr.feedStatus == ERR_PADDING && dr.finishStatus == ERR_PADDING && !dr.committedAfter && dr.guardsOk &&
                      dr.outputIsAllRaw)) {
                    padOk = false;
                    t.add("actual_negative", false, it.id + " padding bit rejected");
                }
                t.add("actual_negative", padOk, it.id + " padding bit rejected");
            }
            // capacity failures
            {
                DecParams dp; dp.mode = DecodeWholeRaw; dp.wholeCap = raw.size() - 1u;
                DecRun dr = decodeRun(ref.data(), ref.size(), it.w, it.h, it.flags, dp, nullptr);
                capWhole = dr.beginStatus == OK && dr.feedStatus == ERR_CAPACITY && !dr.committedAfter && dr.guardsOk;
                t.add("actual_capacity", capWhole, it.id + " whole raw cap raw-1");
                dp = DecParams(); dp.mode = DecodeRowSink; dp.rowCap = it.w - 1u;
                dr = decodeRun(ref.data(), ref.size(), it.w, it.h, it.flags, dp, nullptr);
                capRow = dr.beginStatus == OK && dr.feedStatus == ERR_CAPACITY && !dr.committedAfter && dr.guardsOk;
                t.add("actual_capacity", capRow, it.id + " row sink cap w-1");
                dp = DecParams(); dp.mode = DecodeRowSink; dp.historyCap = 65535u;
                dr = decodeRun(ref.data(), ref.size(), it.w, it.h, it.flags, dp, nullptr);
                capHist = dr.beginStatus == ERR_CAPACITY && !dr.committedAfter && dr.guardsOk;
                t.add("actual_capacity", capHist, it.id + " row sink history 65535");
                dp = DecParams(); dp.mode = DecodeRowSink; dp.scratchCap = 1023u;
                dr = decodeRun(ref.data(), ref.size(), it.w, it.h, it.flags, dp, nullptr);
                capScr = dr.beginStatus == ERR_CAPACITY && !dr.committedAfter && dr.guardsOk;
                t.add("actual_capacity", capScr, it.id + " input scratch 1023");
            }
            if (isYuva && fullMode) {
                // Formal build: relabel 0x15 -> 0x0D (legacy layout) and recompute CRC.
                // 0x0D is not a formal entry, so the header must reject it as ERR_FLAGS.
                reset(); mut[4] = 0x0Du;
                uint32_t c = crc32Update(0xFFFFFFFFu, mut.data(), ref.size() - 4u) ^ 0xFFFFFFFFu;
                writeLE32(mut.data() + ref.size() - 4u, c);
                DecParams dp; DecRun dr = decodeRun(mut.data(), ref.size(), it.w, it.h, 0x0Du, dp, raw.data());
                relabelRejected = 1;
                t.add("actual_relabel", dr.feedStatus == ERR_FLAGS && !dr.committedAfter && dr.guardsOk,
                      it.id + " 0x0D relabel rejected as ERR_FLAGS");
            }
        }
        if (csv) {
            std::fprintf(csv, "%s,%02x,%u,%u,%zu,%zu,%d,%d,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%d,%d,%llu,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d\n",
                it.id.c_str(), it.flags, it.w, it.h, raw.size(), ref.size(), encEq ? 1 : 0, encReplayEq ? 1 : 0,
                (unsigned long long)er.stats.payloadBits, (unsigned long long)er.stats.totalBytes,
                (unsigned long long)er.stats.externalReads, (unsigned long long)er.newCalls, (unsigned long long)er2.newCalls,
                (unsigned long long)er.stats.stageBytesPeak, (unsigned long long)er.stats.stageDataPeak,
                (unsigned long long)er.stats.groupBytesPeak, (unsigned long long)er.stats.heldSamplePeak,
                wholeOk ? 1 : 0, sinkOk ? 1 : 0, (unsigned long long)maxNew,
                crcOk ? 1 : 0, trailOk ? 1 : 0, truncOk ? 1 : 0, padEligible ? 1 : 0, padOk ? 1 : 0,
                capWhole ? 1 : 0, capRow ? 1 : 0, capHist ? 1 : 0, capScr ? 1 : 0,
                relabelRejected, relabelOk, crcFlipsTested, trailingVariantsTested, truncTests, nPat,
                testDecode ? 1 : 0, testNeg ? 1 : 0);
            if ((idx % 20u) == 19u) std::fflush(csv);
        }
        if (((idx + 1u) % 20u) == 0u || idx + 1u == items.size())
            std::printf("[%s] %zu/%zu raw=%llu ref=%llu\n", suite ? suite : "actual", idx + 1u, items.size(),
                        (unsigned long long)totalRaw, (unsigned long long)totalRef);
    }
    if (csv) std::fclose(csv);
    t.dumpSamples();
    std::string sumPath = std::string(outCsv) + ".summary.csv";
    t.dumpCsv(sumPath.c_str());
    std::printf("ACTUAL suite=%s items=%zu checks=%d fails=%d feeds=%llu\n", suite ? suite : "actual", items.size(),
                t.totalChecks(), t.totalFails(), (unsigned long long)totalFeeds);
}

// ---------------- RGB24/RGBA32 streaming test helpers ----------------
static void makeRgbRaw(RgbProfile p, uint32_t w, uint32_t h, int pattern, uint32_t seed,
                       std::vector<uint8_t>& raw) {
    const uint32_t ch = ((uint8_t)p == 0x24u) ? 4u : 3u;
    raw.assign((size_t)w * h * ch, 0u);
    uint32_t rng = seed ? seed : 1u;
    for (uint32_t y = 0; y < h; ++y) {
        uint8_t* row = raw.data() + (size_t)y * w * ch;
        if (pattern == 4 && y > 0u && (y % 2u) == 1u && h > 1u) {
            std::memcpy(row, raw.data() + (size_t)(y - 1u) * w * ch, (size_t)w * ch);
            continue;
        }
        for (uint32_t x = 0; x < w; ++x) {
            uint8_t c[4];
            switch (pattern) {
            case 0: c[0] = 0; c[1] = 0; c[2] = 0; c[3] = (ch == 4u) ? 0 : 255; break;
            case 1: c[0] = (uint8_t)(x * 13u + y * 7u + seed); c[1] = (uint8_t)(x * 5u + y * 11u + seed * 3u);
                    c[2] = (uint8_t)(x * 7u + y * 3u + seed); c[3] = (uint8_t)(x * 17u + y * 29u + seed); break;
            case 2: c[0] = 0x40; c[1] = 0x50; c[2] = 0x60; c[3] = 0x80; break;
            case 3: c[0] = (x & 1u) ? 0x99 : 0x11; c[1] = c[0]; c[2] = c[0]; c[3] = (x & 1u) ? 0x33 : 0xCC; break;
            case 4: c[0] = (uint8_t)(x * 3u + y * 5u + seed); c[1] = (uint8_t)(x * 7u + seed);
                    c[2] = (uint8_t)(y * 9u + seed); c[3] = (uint8_t)(x * 11u + y * 13u + seed); break;
            case 5: rng = xorshift32(rng); c[0] = (uint8_t)(rng >> 24); rng = xorshift32(rng); c[1] = (uint8_t)(rng >> 24);
                    rng = xorshift32(rng); c[2] = (uint8_t)(rng >> 24); rng = xorshift32(rng); c[3] = (uint8_t)(rng >> 24); break;
            case 6: c[0] = 0; c[1] = 0; c[2] = 0; c[3] = 255; break;
            default: c[0] = (uint8_t)(x * 2u + 1u); c[1] = (uint8_t)(y * 3u + 2u); c[2] = (uint8_t)(x + y + 3u);
                     c[3] = (x % 3u == 0u) ? 0u : ((x % 3u == 1u) ? 255u : 128u); break;
            }
            for (uint32_t j = 0; j < ch; ++j) row[(size_t)x * ch + j] = (ch == 3u && j == 3u) ? 255 : c[j];
        }
    }
}

struct RgbEncResult {
    Status beginStatus, pushStatus, finishStatus;
    RgbEncodeStats stats;
    uint64_t newCalls, newBytes;
    size_t outputBytes;
    RgbEncResult() : beginStatus(ERR_ARG), pushStatus(ERR_ARG), finishStatus(ERR_ARG), stats(),
        newCalls(0), newBytes(0), outputBytes(0) {}
};

static RgbEncResult encodeRgbRaw(RgbProfile p, uint32_t w, uint32_t h, const uint8_t* raw, size_t rawLen,
                                 size_t outputStageBytes, std::vector<uint8_t>& out,
                                 size_t sinkCapOverride = 0) {
    RgbEncResult r;
    const size_t ch = ((uint8_t)p == 0x24u) ? 4u : 3u;
    const size_t bound = rawLen * 2u + 4096u;
    out.assign(bound, 0u);
    RgbEncodePlan plan;
    Status ps = RgbRowEncoder::plan(p, w, h, outputStageBytes, &plan);
    if (ps != OK) { r.beginStatus = ps; return r; }
    uint8_t* block = allocAligned(plan.alignment, plan.totalBytes);
    if (!block) { r.beginStatus = ERR_CAPACITY; return r; }
    RgbEncodeWorkspace ws;
    ws.history = block + plan.historyOffset; ws.historyCapacity = plan.historyBytes;
    ws.outputStage = outputStageBytes ? block + plan.outputStageOffset : nullptr;
    ws.outputStageCapacity = outputStageBytes ? plan.outputStageBytes : 0u;
    MemSink ms; ms.data = out.data(); ms.cap = sinkCapOverride ? sinkCapOverride : out.size(); ms.pos = 0; ms.calls = 0;
    ByteSink sink = {&ms, memSinkWrite};
    g_newCalls = 0; g_newBytes = 0; g_trackNew = true;
    RgbRowEncoder* enc = RgbRowEncoder::attach(block, plan.totalBytes, plan);
    r.beginStatus = enc ? enc->begin(p, w, h, sink, ws) : ERR_ARG;
    if (r.beginStatus == OK) {
        r.pushStatus = OK;
        for (uint32_t y = 0; y < h && r.pushStatus == OK; ++y)
            r.pushStatus = enc->push_row(raw + (size_t)y * w * ch, (size_t)w * ch);
        if (r.pushStatus == OK) r.finishStatus = enc->finish();
    }
    r.stats = enc ? enc->stats() : RgbEncodeStats();
    r.newCalls = g_newCalls; r.newBytes = g_newBytes; r.outputBytes = ms.pos;
    g_trackNew = false;
    out.resize(ms.pos);
    std::free(block);
    return r;
}

struct RgbDecRun {
    Status beginStatus, feedStatus, finishStatus;
    bool committedBeforeFinish, committedAfter, committedPremature, finishedAfter;
    bool guardsOk, outMatches, outputIsAllRaw;
    uint64_t newCalls, newBytes, feedCalls, produced;
    RgbDecodeInfo info;
    RgbDecRun() : beginStatus(ERR_ARG), feedStatus(ERR_ARG), finishStatus(ERR_ARG),
        committedBeforeFinish(false), committedAfter(false), committedPremature(false), finishedAfter(false),
        guardsOk(false), outMatches(false), outputIsAllRaw(false), newCalls(0), newBytes(0), feedCalls(0),
        produced(0), info() {}
};

static RgbDecRun decodeRgbRun(const uint8_t* stream, size_t len, uint32_t w, uint32_t h, uint8_t flags,
                              const DecParams& dp, const uint8_t* expectedRaw) {
    RgbDecRun r;
    const uint64_t rawBytes64 = rawBytesForFlags(flags, w, h);
    const size_t rawBytes = (size_t)rawBytes64;
    const size_t guard = 64u;
    std::vector<uint8_t> rawHold, sinkHold;
    uint8_t* block = nullptr;
    DecodePlan plan;
    DecodeWorkspace ws;
    ByteSink dummySink = {nullptr, nullptr};
    RowSinkCtx rsc = {nullptr, 0, 0, 0};
    const RgbProfile prof = (RgbProfile)flags;
    if (dp.mode == DecodeWholeRaw) {
        DecodePlan p0;
        const bool planOk = RgbStreamDecoder::plan(prof, DecodeWholeRaw, 0, &p0) == OK;
        plan = p0;
        if (!planOk) return r;
        rawHold.assign(rawBytes + 2u * guard, 0xA5u);
        block = allocAligned(plan.alignment, plan.totalBytes + guard);
        if (!block) return r;
        std::memset(block, 0xA5, plan.totalBytes + guard);
        ws.output = rawHold.data() + guard;
        ws.outputCapacity = dp.wholeCap ? dp.wholeCap : rawBytes;
        ws.inputScratch = block + plan.inputScratchOffset;
        ws.inputScratchCapacity = dp.scratchCap ? dp.scratchCap : plan.inputScratchBytes;
        ws.rowSink = dummySink;
    } else {
        DecodePlan p0;
        const bool planOk = RgbStreamDecoder::plan(prof, DecodeRowSink, w, &p0) == OK;
        plan = p0;
        if (!planOk) return r;
        sinkHold.assign(rawBytes + 2u * guard, 0xA5u);
        block = allocAligned(plan.alignment, plan.totalBytes + guard);
        if (!block) return r;
        std::memset(block, 0xA5, plan.totalBytes + guard);
        rsc.data = sinkHold.data() + guard; rsc.cap = rawBytes; rsc.pos = 0; rsc.calls = 0;
        ws.output = block + plan.rowOffset;
        ws.outputCapacity = dp.rowCap ? dp.rowCap : plan.rowBytes;
        ws.history = block + plan.historyOffset;
        ws.historyCapacity = dp.historyCap ? dp.historyCap : plan.historyBytes;
        ws.rowSink.ctx = &rsc; ws.rowSink.write = rowSinkWrite;
        ws.inputScratch = block + plan.inputScratchOffset;
        ws.inputScratchCapacity = dp.scratchCap ? dp.scratchCap : plan.inputScratchBytes;
    }
    uint64_t feedCalls = 0;
    bool premature = false;
    g_newCalls = 0; g_newBytes = 0; g_trackNew = true;
    RgbStreamDecoder* dec = RgbStreamDecoder::attach(block, plan.totalBytes, plan);
    r.beginStatus = dec ? dec->begin(ws, dp.mode) : ERR_ARG;
    if (r.beginStatus == OK) {
        r.feedStatus = NEED_MORE;
        auto feedOnce = [&](const uint8_t* p, size_t n) -> Status {
            ++feedCalls;
            Status s = dec->feed(p, n);
            if (dec->committed()) premature = true;
            return s;
        };
        if (dp.kind == CK_WHOLE) {
            r.feedStatus = feedOnce(stream, len);
        } else if (dp.kind == CK_FIXED || dp.kind == CK_RANDOM) {
            size_t pos = 0;
            uint32_t rng = dp.seed ? dp.seed : 1u;
            while (pos < len) {
                size_t take = 0;
                if (dp.kind == CK_FIXED) take = dp.size ? dp.size : 1u;
                else { rng = rng * 1664525u + 1013904223u; take = 1u + (size_t)(rng % 97u); }
                if (take > len - pos) take = len - pos;
                Status s = feedOnce(stream + pos, take);
                pos += take;
                if (s != NEED_MORE) { r.feedStatus = s; break; }
            }
        } else {
            const uint64_t Hlen = 5u + ulebLen(w) + ulebLen(h);
            size_t cuts[40]; int nc = 0;
            const size_t fixedCuts[] = {
                (size_t)(Hlen - 1u), (size_t)Hlen, (size_t)(Hlen + 1u), (size_t)(Hlen + 2u),
                (size_t)(Hlen + 3u), (size_t)(Hlen + 5u), (size_t)(Hlen + 7u), (size_t)(Hlen + 16u),
                len > 64u ? len - 64u : 0u, len > 32u ? len - 32u : 0u, len > 16u ? len - 16u : 0u,
                len > 12u ? len - 12u : 0u, len > 7u ? len - 7u : 0u,
                len > 6u ? len - 6u : 0u, len > 5u ? len - 5u : 0u, len > 4u ? len - 4u : 0u,
                len > 3u ? len - 3u : 0u, len > 2u ? len - 2u : 0u, len > 1u ? len - 1u : 0u
            };
            for (size_t c : fixedCuts) if (c > 0u && c < len && nc < 40) cuts[nc++] = c;
            std::sort(cuts, cuts + nc);
            int uniq = 0; for (int i = 0; i < nc; ++i) if (i == 0 || cuts[i] != cuts[i - 1]) cuts[uniq++] = cuts[i];
            size_t pos = 0; bool stop = false;
            for (int i = 0; i <= uniq && !stop; ++i) {
                const size_t to = (i < uniq) ? cuts[i] : len;
                if (to > pos) {
                    Status s = feedOnce(stream + pos, to - pos);
                    pos = to;
                    if (s != NEED_MORE) { r.feedStatus = s; stop = true; }
                }
            }
        }
        r.committedBeforeFinish = dec->committed();
        r.finishStatus = dec->finish();
        r.committedAfter = dec->committed();
        r.finishedAfter = dec->finished();
        r.info = dec->info();
        r.produced = (dp.mode == DecodeWholeRaw) ? rawBytes : (uint64_t)rsc.pos;
    } else {
        r.feedStatus = ERR_ARG; r.finishStatus = ERR_ARG; r.produced = 0;
    }
    r.committedPremature = premature;
    r.newCalls = g_newCalls; r.newBytes = g_newBytes; r.feedCalls = feedCalls;
    g_trackNew = false;
    bool guards = true;
    if (dp.mode == DecodeWholeRaw) {
        if (!allByte(rawHold.data(), guard, 0xA5u)) guards = false;
        if (!allByte(rawHold.data() + guard + rawBytes, guard, 0xA5u)) guards = false;
        if (!allByte(block + plan.totalBytes, guard, 0xA5u)) guards = false;
    } else {
        if (!allByte(block + plan.totalBytes, guard, 0xA5u)) guards = false;
        if (!allByte(sinkHold.data(), guard, 0xA5u)) guards = false;
        if (!allByte(sinkHold.data() + guard + rawBytes, guard, 0xA5u)) guards = false;
    }
    r.guardsOk = guards;
    if (expectedRaw && r.beginStatus == OK && r.committedAfter) {
        if (dp.mode == DecodeWholeRaw)
            r.outMatches = (std::memcmp(rawHold.data() + guard, expectedRaw, rawBytes) == 0);
        else
            r.outMatches = (rsc.pos == rawBytes && std::memcmp(sinkHold.data() + guard, expectedRaw, rawBytes) == 0);
    } else if (expectedRaw && r.beginStatus == OK) {
        if (dp.mode == DecodeWholeRaw)
            r.outputIsAllRaw = (std::memcmp(rawHold.data() + guard, expectedRaw, rawBytes) == 0);
        else
            r.outputIsAllRaw = (rsc.pos == rawBytes && std::memcmp(sinkHold.data() + guard, expectedRaw, rawBytes) == 0);
    }
    if (expectedRaw && r.beginStatus == OK && r.feedStatus != NEED_MORE) {
        if (!r.outMatches) r.outMatches = r.outputIsAllRaw;
    }
    std::free(block);
    return r;
}

static void rgbUnitTests(Tally& t) {
    // ---- flags classification on the real entries (256 values) ----
    int decDiff = 0, encDiff = 0, rgbDecDiff = 0, rgbPlanDiff = 0;
    for (unsigned f = 0; f < 256u; ++f) {
        const uint8_t hdr[5] = {'Q', 'N', 'C', '2', (uint8_t)f};
        uint8_t buf[8]; uint8_t scratch[kDecodeInputScratchBytes];
        {
            DecodeWorkspace ws; ws.output = buf; ws.outputCapacity = sizeof buf;
            ws.inputScratch = scratch; ws.inputScratchCapacity = sizeof scratch;
            StreamDecoder d; d.begin(ws, DecodeWholeRaw);
            const Status s = d.feed(hdr, 5u);
            const Status want = (f == 0x01u || f == 0x15u) ? NEED_MORE :
                                (f == 0x00u || f == 0x24u) ? ERR_UNSUPPORTED : ERR_FLAGS;
            if (s != want || d.committed()) ++decDiff;
        }
        {
            EncodePlan ep;
            const Status s = RowEncoder::plan((Profile)(uint8_t)f, 8u, 8u, true, 0u, &ep);
            if ((s == OK) != (f == 0x01u || f == 0x15u) || (s != OK && s != ERR_ARG)) ++encDiff;
        }
        {
            RgbDecodeWorkspace ws; ws.output = buf; ws.outputCapacity = sizeof buf;
            ws.inputScratch = scratch; ws.inputScratchCapacity = sizeof scratch;
            RgbStreamDecoder d; d.begin(ws, DecodeWholeRaw);
            const Status s = d.feed(hdr, 5u);
            const Status want = (f == 0x00u || f == 0x24u) ? NEED_MORE :
                                (f == 0x01u || f == 0x15u) ? ERR_UNSUPPORTED : ERR_FLAGS;
            if (s != want || d.committed()) ++rgbDecDiff;
        }
        {
            RgbEncodePlan rp;
            const Status s = RgbRowEncoder::plan((RgbProfile)(uint8_t)f, 8u, 8u, 0u, &rp);
            if ((s == OK) != (f == 0x00u || f == 0x24u) || (s != OK && s != ERR_ARG)) ++rgbPlanDiff;
        }
    }
    t.add("flags_classification", decDiff == 0, "formal StreamDecoder 256 flags (2 parse, 2 unsupported, 252 flags)");
    t.add("flags_classification", encDiff == 0, "formal RowEncoder plan 256 values (OK only 0x01/0x15; others ERR_ARG)");
    t.add("flags_classification", rgbDecDiff == 0, "RgbStreamDecoder 256 flags (2 parse, 2 unsupported, 252 flags)");
    t.add("flags_classification", rgbPlanDiff == 0, "RgbRowEncoder plan 256 values (OK only 0x00/0x24; others ERR_ARG)");

    // ---- workspace plan/attach ----
    {
        RgbEncodePlan p;
        t.add("rgb_workspace", RgbRowEncoder::plan(RgbProfile_Rgba32_0x24, 130u, 9u, 4096u, &p) == OK, "plan rgba");
        std::vector<uint8_t> seen(p.totalBytes, 0u);
        auto mark = [&](size_t off, size_t n) {
            bool overlap = false;
            for (size_t i = off; i < off + n; ++i) { if (i >= seen.size() || seen[i]) overlap = true; else seen[i] = 1u; }
            return !overlap;
        };
        t.add("rgb_workspace", mark(p.stateOffset, p.stateBytes), "state disjoint");
        t.add("rgb_workspace", mark(p.historyOffset, p.historyBytes), "history disjoint");
        t.add("rgb_workspace", mark(p.outputStageOffset, p.outputStageBytes), "output stage disjoint");
        t.add("rgb_workspace", p.stateOffset % alignof(RgbRowEncoder) == 0u, "state alignment");
        t.add("rgb_workspace", p.historyBytes == kRgbHistoryBytes && p.outputStageBytes == 4096u, "fixed sizes");
        t.add("rgb_workspace", p.totalBytes % p.alignment == 0u && p.totalBytes >= p.outputStageOffset + p.outputStageBytes, "total covers");
        uint8_t* block = allocAligned(p.alignment, p.totalBytes);
        if (block) {
            t.add("rgb_workspace", RgbRowEncoder::attach(block, p.totalBytes, p) != nullptr, "attach exact");
            t.add("rgb_workspace", RgbRowEncoder::attach(block, p.totalBytes - 1u, p) == nullptr, "attach short");
            t.add("rgb_workspace", RgbRowEncoder::attach(block + 1, p.totalBytes, p) == nullptr, "attach misaligned");
            std::free(block);
        } else t.add("rgb_workspace", false, "alloc");
        t.add("rgb_workspace", RgbRowEncoder::plan(RgbProfile_Rgb24_0x00, 0u, 9u, 0u, &p) == ERR_DIMENSIONS, "zero dims");
        t.add("rgb_workspace", RgbRowEncoder::plan(RgbProfile_Rgb24_0x00, 65537u, 9u, 0u, &p) == ERR_LIMIT, "dim limit");
        t.add("rgb_workspace", RgbRowEncoder::plan(RgbProfile_Rgba32_0x24, 65536u, 65536u, 0u, &p) == ERR_LIMIT, "raw limit");
        const uint8_t badProfiles[] = {0x01u, 0x15u, 0x04u, 0x05u, 0x0Du, 0x02u, 0xFFu};
        bool badOk = true;
        for (uint8_t f : badProfiles) if (RgbRowEncoder::plan((RgbProfile)f, 8u, 8u, 0u, &p) != ERR_ARG) badOk = false;
        t.add("rgb_workspace", badOk, "non-RGB profiles rejected by RgbRowEncoder plan");
        DecodePlan d;
        t.add("rgb_workspace", RgbStreamDecoder::plan(RgbProfile_Rgba32_0x24, DecodeWholeRaw, 0u, &d) == OK, "decode whole plan");
        t.add("rgb_workspace", d.rowBytes == 0u && d.historyBytes == 0u && d.inputScratchBytes == 1024u, "whole plan sizes");
        t.add("rgb_workspace", RgbStreamDecoder::plan(RgbProfile_Rgba32_0x24, DecodeRowSink, 65536u, &d) == OK, "decode row plan");
        t.add("rgb_workspace", d.rowBytes == 65536u * 4u && d.historyBytes == kRgbHistoryBytes, "row plan sizes rgba");
        t.add("rgb_workspace", RgbStreamDecoder::plan(RgbProfile_Rgb24_0x00, DecodeRowSink, 8u, &d) == OK && d.rowBytes == 24u, "row plan sizes rgb");
        t.add("rgb_workspace", RgbStreamDecoder::plan((RgbProfile)0x01u, DecodeWholeRaw, 0u, &d) == ERR_ARG, "decode plan rejects planar");
        t.add("rgb_workspace", RgbStreamDecoder::plan(RgbProfile_Rgba32_0x24, DecodeRowSink, 0u, &d) == ERR_LIMIT, "decode plan maxWidth 0");
        uint8_t* db = allocAligned(d.alignment, d.totalBytes);
        if (db) {
            t.add("rgb_workspace", RgbStreamDecoder::attach(db, d.totalBytes, d) != nullptr, "decoder attach exact");
            t.add("rgb_workspace", RgbStreamDecoder::attach(db, d.totalBytes - 1u, d) == nullptr, "decoder attach short");
            std::free(db);
        } else t.add("rgb_workspace", false, "decode alloc");
    }

    // ---- synthetic roundtrips: 2 profiles x dims x patterns ----
    const RgbProfile rprofiles[2] = {RgbProfile_Rgb24_0x00, RgbProfile_Rgba32_0x24};
    const uint32_t dims[][2] = {{1,1},{2,1},{3,1},{7,2},{8,1},{8,2},{15,5},{16,1},{17,3},{31,5},{64,64},{130,9}};
    std::vector<uint8_t> raw, out, out2;
    for (int pi = 0; pi < 2; ++pi) {
        const RgbProfile p = rprofiles[pi];
        const uint32_t ch = ((uint8_t)p == 0x24u) ? 4u : 3u;
        for (size_t di = 0; di < sizeof(dims) / sizeof(dims[0]); ++di) {
            const uint32_t w = dims[di][0], h = dims[di][1];
            for (int pat = 0; pat < 8; ++pat) {
                makeRgbRaw(p, w, h, pat, (uint32_t)(w * 131u + h * 17u + pat + pi * 77u), raw);
                if (raw.size() != (size_t)w * h * ch) { t.add("rgb_encoder", false, "raw size"); continue; }
                RgbEncResult er = encodeRgbRaw(p, w, h, raw.data(), raw.size(), 0u, out);
                const bool encOk = er.beginStatus == OK && er.pushStatus == OK && er.finishStatus == OK;
                t.add("rgb_encoder", encOk, "encode status");
                t.add("rgb_encoder", er.newCalls == 0u, "new calls zero");
                t.add("rgb_encoder", er.stats.externalReads == raw.size(), "external reads == raw bytes");
                t.add("rgb_encoder", er.stats.totalBytes == out.size(), "stats total bytes");
                t.add("rgb_encoder", er.stats.payloadBits == er.stats.payloadBytes * 8u - er.stats.padBits, "payload bit accounting");
                t.add("rgb_encoder", er.stats.rows == h, "rows encoded");
                if (!encOk) continue;
                const ChunkSpec pats[] = {{CK_WHOLE,0,0},{CK_FIXED,1,0},{CK_FIXED,7,0},{CK_RANDOM,0,0x1234567u + (uint32_t)(di * 13 + pat)},{CK_BOUNDARY,0,0}};
                for (const ChunkSpec& cs : pats) {
                    DecParams dp; dp.mode = DecodeWholeRaw; dp.kind = cs.kind; dp.size = cs.size; dp.seed = cs.seed;
                    RgbDecRun dr = decodeRgbRun(out.data(), out.size(), w, h, (uint8_t)p, dp, raw.data());
                    const bool ok = dr.beginStatus == OK && dr.feedStatus == NEED_MORE && dr.finishStatus == OK &&
                                    dr.committedAfter && !dr.committedBeforeFinish && !dr.committedPremature &&
                                    dr.outMatches && dr.guardsOk && dr.newCalls == 0u &&
                                    dr.info.width == w && dr.info.height == h &&
                                    dr.info.payloadBits == er.stats.payloadBits && dr.info.payloadBytes == er.stats.payloadBytes &&
                                    dr.info.totalBytes == out.size() && dr.info.rows == h;
                    t.add("rgb_chunks", ok, "whole raw chunk pattern");
                }
                for (int k = 0; k < 2; ++k) {
                    DecParams dp; dp.mode = DecodeRowSink; dp.kind = k == 0 ? CK_WHOLE : CK_RANDOM; dp.seed = 0xABCDEF01u + (uint32_t)(di + pat);
                    RgbDecRun dr = decodeRgbRun(out.data(), out.size(), w, h, (uint8_t)p, dp, raw.data());
                    const bool ok = dr.beginStatus == OK && dr.feedStatus == NEED_MORE && dr.finishStatus == OK &&
                                    dr.committedAfter && !dr.committedBeforeFinish && !dr.committedPremature &&
                                    dr.outMatches && dr.guardsOk && dr.newCalls == 0u && dr.info.rows == h;
                    t.add("rgb_rowsink", ok, "row sink chunk pattern");
                }
            }
        }
    }

    // ---- output staging and sink shortfall ----
    {
        makeRgbRaw(RgbProfile_Rgba32_0x24, 130u, 9u, 1, 3u, raw);
        std::vector<uint8_t> base;
        RgbEncResult er0 = encodeRgbRaw(RgbProfile_Rgba32_0x24, 130u, 9u, raw.data(), raw.size(), 0u, base);
        t.add("rgb_stage", er0.finishStatus == OK, "base encode");
        const size_t stages[] = {1u, 7u, 64u, 257u, 4096u};
        for (size_t si = 0; si < sizeof(stages) / sizeof(stages[0]); ++si) {
            std::vector<uint8_t> o;
            RgbEncResult er = encodeRgbRaw(RgbProfile_Rgba32_0x24, 130u, 9u, raw.data(), raw.size(), stages[si], o);
            t.add("rgb_stage", er.finishStatus == OK && er.newCalls == 0u && o == base, "output stage identical");
        }
        std::vector<uint8_t> o;
        RgbEncResult ers = encodeRgbRaw(RgbProfile_Rgba32_0x24, 130u, 9u, raw.data(), raw.size(), 64u, o, base.size() - 1u);
        t.add("rgb_stage", ers.pushStatus == ERR_IO || ers.finishStatus == ERR_IO, "sink capacity failure reports ERR_IO");
        t.add("rgb_stage", o.size() <= base.size() - 1u, "sink failure stays within capacity");
    }

    // ---- row poison: encoder must not retain caller row ----
    {
        const RgbProfile p = RgbProfile_Rgba32_0x24;
        const uint32_t w = 130u, h = 9u, ch = 4u;
        makeRgbRaw(p, w, h, 1, 11u, raw);
        std::vector<uint8_t> expected;
        RgbEncResult eref = encodeRgbRaw(p, w, h, raw.data(), raw.size(), 0u, expected);
        (void)eref;
        RgbEncodePlan plan; RgbRowEncoder::plan(p, w, h, 0u, &plan);
        uint8_t* block = allocAligned(plan.alignment, plan.totalBytes);
        std::vector<uint8_t> out(raw.size() * 2u + 4096u, 0u);
        std::vector<uint8_t> rowbuf(w * ch, 0xEEu);
        if (block) {
            RgbEncodeWorkspace ws; ws.history = block + plan.historyOffset; ws.historyCapacity = plan.historyBytes;
            MemSink ms; ms.data = out.data(); ms.cap = out.size(); ms.pos = 0; ms.calls = 0;
            ByteSink sink = {&ms, memSinkWrite};
            RgbRowEncoder enc;
            Status s = enc.begin(p, w, h, sink, ws);
            for (uint32_t y = 0; s == OK && y < h; ++y) {
                std::memcpy(rowbuf.data(), raw.data() + (size_t)y * w * ch, w * ch);
                s = enc.push_row(rowbuf.data(), w * ch);
                std::memset(rowbuf.data(), 0xEE, w * ch);
            }
            if (s == OK) s = enc.finish();
            RgbEncodeStats st = enc.stats();
            t.add("rgb_poison", s == OK && ms.pos == expected.size() && std::memcmp(out.data(), expected.data(), expected.size()) == 0, "poisoned row buffer did not affect stream");
            t.add("rgb_poison", st.externalReads == raw.size() && st.totalBytes == expected.size(), "poison audit counters");
            std::free(block);
        } else t.add("rgb_poison", false, "alloc");
    }

    // ---- negative/grammar/capacity on synthetic RGBA streams ----
    {
        const uint32_t w = 32u, h = 4u;
        makeRgbRaw(RgbProfile_Rgba32_0x24, w, h, 5, 42u, raw);
        std::vector<uint8_t> good;
        RgbEncResult er = encodeRgbRaw(RgbProfile_Rgba32_0x24, w, h, raw.data(), raw.size(), 0u, good);
        t.add("rgb_negative", er.finishStatus == OK, "base synthetic encode");
        if (er.finishStatus == OK) {
            std::vector<uint8_t> mut(good.size() + 8u, 0u);
            auto reset = [&]() { std::memcpy(mut.data(), good.data(), good.size()); };
            for (int i = 0; i < 4; ++i) {
                reset(); mut[good.size() - 1u - (size_t)i] ^= 0x01u;
                DecParams dp; RgbDecRun dr = decodeRgbRun(mut.data(), good.size(), w, h, 0x24u, dp, raw.data());
                t.add("rgb_negative", dr.feedStatus == ERR_CRC && dr.finishStatus == ERR_CRC && !dr.committedAfter && dr.guardsOk && dr.outputIsAllRaw, "CRC tail flip rejected / tentative only");
            }
            for (int i = 0; i < 2; ++i) {
                reset(); mut[good.size()] = (uint8_t)(i == 0 ? 0x00 : 0xFF);
                DecParams dp; RgbDecRun dr = decodeRgbRun(mut.data(), good.size() + 1u, w, h, 0x24u, dp, raw.data());
                t.add("rgb_negative", dr.feedStatus == ERR_TRAILING && dr.finishStatus == ERR_TRAILING && !dr.committedAfter && dr.guardsOk, "trailing byte rejected");
            }
            const size_t truncs[] = {1u, 4u, good.size() / 2u};
            for (size_t k = 0; k < 3; ++k) {
                reset(); size_t cut = good.size() - truncs[k];
                DecParams dp; RgbDecRun dr = decodeRgbRun(mut.data(), cut, w, h, 0x24u, dp, nullptr);
                t.add("rgb_negative", dr.finishStatus == ERR_TRUNCATED && !dr.committedAfter && dr.guardsOk, "truncation rejected");
            }
            if (er.stats.padBits > 0u) {
                reset(); mut[good.size() - 5u] |= (uint8_t)(1u << (8u - er.stats.padBits));
                DecParams dp; RgbDecRun dr = decodeRgbRun(mut.data(), good.size(), w, h, 0x24u, dp, raw.data());
                t.add("rgb_negative", dr.feedStatus == ERR_PADDING && dr.finishStatus == ERR_PADDING && !dr.committedAfter && dr.guardsOk && dr.outputIsAllRaw, "padding bit rejected");
            }
            {
                reset(); mut[good.size() - 1u] ^= 0x01u;
                DecParams dp; dp.mode = DecodeRowSink;
                RgbDecRun dr = decodeRgbRun(mut.data(), good.size(), w, h, 0x24u, dp, raw.data());
                t.add("rgb_negative", dr.feedStatus == ERR_CRC && !dr.committedAfter && dr.guardsOk, "rowsink CRC failure uncommitted");
                t.add("rgb_negative", dr.outputIsAllRaw && dr.produced == raw.size(), "rowsink delivered all tentative rows before CRC rejection");
            }
            {
                reset(); mut[good.size() - 1u] ^= 0x01u;
                std::vector<uint8_t> outbuf(raw.size(), 0u);
                DecodePlan plan; RgbStreamDecoder::plan(RgbProfile_Rgba32_0x24, DecodeWholeRaw, 0u, &plan);
                uint8_t* blk = allocAligned(plan.alignment, plan.totalBytes);
                if (blk) {
                    DecodeWorkspace ws; ws.output = outbuf.data(); ws.outputCapacity = outbuf.size();
                    ws.inputScratch = blk + plan.inputScratchOffset; ws.inputScratchCapacity = plan.inputScratchBytes;
                    RgbStreamDecoder dec; Status bs = dec.begin(ws, DecodeWholeRaw);
                    Status fs = dec.feed(mut.data(), good.size());
                    Status again = dec.feed(mut.data(), 3u);
                    Status fin = dec.finish(); Status fin2 = dec.finish();
                    t.add("rgb_negative", bs == OK && fs == ERR_CRC && again == ERR_CRC && fin == ERR_CRC && fin2 == ERR_CRC, "sticky after CRC error");
                    t.add("rgb_negative", !dec.committed() && dec.finished() && dec.error() == ERR_CRC, "no commit after sticky error");
                    std::free(blk);
                } else t.add("rgb_negative", false, "alloc sticky");
            }
            {
                std::vector<uint8_t> outbuf(raw.size(), 0u);
                DecodePlan plan; RgbStreamDecoder::plan(RgbProfile_Rgba32_0x24, DecodeWholeRaw, 0u, &plan);
                uint8_t* blk = allocAligned(plan.alignment, plan.totalBytes);
                if (blk) {
                    DecodeWorkspace ws; ws.output = outbuf.data(); ws.outputCapacity = outbuf.size();
                    ws.inputScratch = blk + plan.inputScratchOffset; ws.inputScratchCapacity = plan.inputScratchBytes;
                    RgbStreamDecoder dec; Status bs = dec.begin(ws, DecodeWholeRaw);
                    Status fs = dec.feed(good.data(), good.size());
                    bool cBefore = dec.committed();
                    Status f = dec.finish();
                    bool cAfter = dec.committed();
                    Status extra = dec.feed(good.data(), 1u);
                    t.add("rgb_negative", bs == OK && fs == NEED_MORE && !cBefore && f == OK && cAfter, "commit only at finish");
                    t.add("rgb_negative", extra == ERR_TRAILING && cAfter, "feed after finish rejected");
                    std::free(blk);
                } else t.add("rgb_negative", false, "alloc commit");
            }
            {
                DecParams dp; dp.mode = DecodeWholeRaw; dp.wholeCap = raw.size() - 1u;
                RgbDecRun dr = decodeRgbRun(good.data(), good.size(), w, h, 0x24u, dp, nullptr);
                t.add("rgb_capacity", dr.beginStatus == OK && dr.feedStatus == ERR_CAPACITY && !dr.committedAfter && dr.guardsOk, "whole raw cap raw-1");
                dp = DecParams(); dp.mode = DecodeRowSink; dp.rowCap = w * 4u - 1u;
                dr = decodeRgbRun(good.data(), good.size(), w, h, 0x24u, dp, nullptr);
                t.add("rgb_capacity", dr.beginStatus == OK && dr.feedStatus == ERR_CAPACITY && !dr.committedAfter && dr.guardsOk, "row scratch cap w*ch-1");
                dp = DecParams(); dp.mode = DecodeRowSink; dp.historyCap = kRgbHistoryBytes - 1u;
                dr = decodeRgbRun(good.data(), good.size(), w, h, 0x24u, dp, nullptr);
                t.add("rgb_capacity", dr.beginStatus == ERR_CAPACITY && !dr.committedAfter && dr.guardsOk, "history 49151 rejected");
                dp = DecParams(); dp.mode = DecodeRowSink; dp.scratchCap = 1023u;
                dr = decodeRgbRun(good.data(), good.size(), w, h, 0x24u, dp, nullptr);
                t.add("rgb_capacity", dr.beginStatus == ERR_CAPACITY && !dr.committedAfter && dr.guardsOk, "input scratch 1023 rejected");
            }
        }
    }

    // ---- manual grammar streams with valid CRC ----
    {
        auto badCase = [&](uint8_t flags, uint32_t w, uint32_t h, BitBuf& b, Status expected, const char* name) {
            std::vector<uint8_t> s = makeManualStream(flags, w, h, b);
            DecParams dp; RgbDecRun dr = decodeRgbRun(s.data(), s.size(), w, h, flags, dp, nullptr);
            t.add("rgb_grammar", dr.feedStatus == expected && !dr.committedAfter && dr.guardsOk, name);
        };
        auto goodCase = [&](uint8_t flags, uint32_t w, uint32_t h, BitBuf& b, const std::vector<uint8_t>& wantRaw, const char* name) {
            std::vector<uint8_t> s = makeManualStream(flags, w, h, b);
            DecParams dp; RgbDecRun dr = decodeRgbRun(s.data(), s.size(), w, h, flags, dp, wantRaw.data());
            t.add("rgb_grammar", dr.finishStatus == OK && dr.committedAfter && dr.outMatches && dr.guardsOk, name);
        };
        { BitBuf b; b.put(7u, 3); b.putZero(32); badCase(0x00u, 8u, 1u, b, ERR_PREFIX, "RGB first-row COPY_UP"); }
        { BitBuf b; b.put(7u, 3); b.putZero(32); badCase(0x24u, 8u, 1u, b, ERR_PREFIX, "RGBA first-row COPY_UP"); }
        { BitBuf b; b.put(1u, 2); b.put(1u, 8); b.putZero(32); badCase(0x00u, 8u, 1u, b, ERR_RUN, "RGB RUN past row end"); }
        { BitBuf b; b.put(1u, 2); b.put(1u, 8); b.putZero(32); badCase(0x24u, 8u, 1u, b, ERR_RUN, "RGBA RUN past row end"); }
        { BitBuf b; b.put(3u, 3); b.put(1u, 8); b.put(0x05u, 8); b.putZero(32); badCase(0x00u, 8u, 1u, b, ERR_GRAMMAR, "RGB INDEX on empty slot"); }
        { BitBuf b; b.put(3u, 3); b.put(1u, 8); b.put(0xE1u, 8); b.put(0u, 4); b.putZero(32); badCase(0x24u, 8u, 1u, b, ERR_GRAMMAR, "RGBA tab2 index mismatch"); }
        { BitBuf b; b.put(3u, 3); b.put(1u, 8); b.put(0xF0u, 8); b.putZero(32); badCase(0x24u, 8u, 1u, b, ERR_GRAMMAR, "RGBA reserved codeword 0xF0"); }
        { BitBuf b; b.put(1u, 2); b.put(0u, 8); std::vector<uint8_t> want(24u, 0u); goodCase(0x00u, 8u, 1u, b, want, "RGB valid RUN row"); }
        { BitBuf b; b.put(1u, 2); b.put(0u, 8); b.put(7u, 3); std::vector<uint8_t> want(48u, 0u); goodCase(0x00u, 8u, 2u, b, want, "RGB valid row1 COPY_UP"); }
        { BitBuf b; b.put(3u, 3); b.put(0u, 8); std::vector<uint8_t> want(32u, 0u); for (uint32_t i = 0; i < 8u; ++i) want[i * 4u + 3u] = 0xFFu; goodCase(0x24u, 8u, 1u, b, want, "RGBA valid MASK prev-only group"); }
    }
}

// ---------------- actual RGB24/RGBA32 stream verification ----------------
static void actualRgbTests(const char* manifestPath, const char* outCsv, const char* suite, int limit, int mode) {
    Tally t;
    std::vector<Item> items;
    if (!loadManifest(manifestPath, items)) { std::printf("manifest load failed: %s\n", manifestPath); return; }
    if (limit > 0 && (size_t)limit < items.size()) items.resize((size_t)limit);
    FILE* csv = std::fopen(outCsv, "wb");
    if (csv) {
        std::fprintf(csv, "id,profile,w,h,raw_bytes,ref_bytes,enc_equal,enc_payload_bits,enc_bytes,enc_external_reads,enc_new_calls,copy_groups,gw_groups,mask_groups,run_groups,tail_pixels,dec_whole_patterns_ok,dec_rowsink_patterns_ok,dec_new_calls_max,neg_crc_flips_ok,neg_trailing_ok,neg_truncated_ok,neg_padding_eligible,neg_padding_ok,cap_whole_ok,cap_row_ok,cap_history_ok,cap_scratch_ok,crc_flips_tested,trailing_variants_tested,truncations_tested,patterns_per_mode,decode_tested,neg_tested\n");
    }
    const ChunkSpec patternsFull[] = {
        {CK_WHOLE, 0, 0}, {CK_FIXED, 1, 0}, {CK_FIXED, 2, 0}, {CK_FIXED, 3, 0},
        {CK_FIXED, 7, 0}, {CK_FIXED, 64, 0},
        {CK_RANDOM, 0, 0x1234567u}, {CK_RANDOM, 0, 0x9E3779B9u}, {CK_BOUNDARY, 0, 0}
    };
    const ChunkSpec patternsLight[] = {
        {CK_WHOLE, 0, 0}, {CK_FIXED, 7, 0}, {CK_FIXED, 64, 0},
        {CK_RANDOM, 0, 0x1234567u}, {CK_BOUNDARY, 0, 0}
    };
    const bool fullMode = (mode == 0);
    const ChunkSpec* patterns = fullMode ? patternsFull : patternsLight;
    const int nPat = fullMode ? (int)(sizeof(patternsFull) / sizeof(patternsFull[0]))
                             : (int)(sizeof(patternsLight) / sizeof(patternsLight[0]));
    const bool testDecode = (mode == 0 || mode == 1 || mode == 3);
    const bool testNeg = (mode == 0 || mode == 1);
    const int crcFlipsTested = fullMode ? 4 : 1;
    const int trailingVariantsTested = fullMode ? 2 : 1;
    const int truncTests = fullMode ? 3 : 2;
    std::vector<uint8_t> raw, ref, out, mut;
    uint64_t totalRaw = 0, totalRef = 0, totalFeeds = 0;
    for (size_t idx = 0; idx < items.size(); ++idx) {
        const Item& it = items[idx];
        t.add("actual_rgb_manifest", readFile(it.rawPath, raw), it.id + " raw read");
        t.add("actual_rgb_manifest", readFile(it.refPath, ref), it.id + " ref read");
        if (raw.empty() || ref.empty()) continue;
        const uint8_t flags = (uint8_t)it.flags;
        const RgbProfile prof = (RgbProfile)flags;
        const uint32_t ch = (flags == 0x24u) ? 4u : 3u;
        const uint64_t rawBytes = rawBytesForFlags(flags, it.w, it.h);
        t.add("actual_rgb_manifest", (flags == 0x00u || flags == 0x24u) && rawBytes == raw.size(), it.id + " raw size/flags");
        totalRaw += raw.size(); totalRef += ref.size();
        RgbEncResult er = encodeRgbRaw(prof, it.w, it.h, raw.data(), raw.size(), 0u, out);
        const bool encEq = er.beginStatus == OK && er.pushStatus == OK && er.finishStatus == OK && out == ref;
        t.add("actual_rgb_encode", encEq, it.id + " encode byte-exact vs c99ref12");
        t.add("actual_rgb_encode", er.newCalls == 0u, it.id + " encode new calls zero");
        t.add("actual_rgb_encode", er.stats.externalReads == raw.size(), it.id + " external reads == raw bytes");
        t.add("actual_rgb_encode", er.stats.totalBytes == ref.size(), it.id + " stats total");
        if (idx < 2u && er.finishStatus == OK) {
            const size_t stages[] = {1u, 64u, 257u, 4096u};
            for (size_t si = 0; si < sizeof(stages) / sizeof(stages[0]); ++si) {
                std::vector<uint8_t> oo;
                RgbEncResult eo = encodeRgbRaw(prof, it.w, it.h, raw.data(), raw.size(), stages[si], oo);
                t.add("actual_rgb_output_stage", eo.finishStatus == OK && eo.newCalls == 0u && oo == ref, it.id + " output stage identical");
            }
        }
        bool wholeOk = true, sinkOk = true;
        uint64_t maxNew = 0;
        if (testDecode) {
            for (int k = 0; k < nPat; ++k) {
                for (int om = 0; om < 2; ++om) {
                    DecParams dp;
                    dp.mode = om == 0 ? DecodeWholeRaw : DecodeRowSink;
                    dp.kind = patterns[k].kind; dp.size = patterns[k].size; dp.seed = patterns[k].seed;
                    RgbDecRun dr = decodeRgbRun(ref.data(), ref.size(), it.w, it.h, flags, dp, raw.data());
                    const bool ok = dr.beginStatus == OK && dr.feedStatus == NEED_MORE && dr.finishStatus == OK &&
                                    dr.committedAfter && !dr.committedBeforeFinish && !dr.committedPremature &&
                                    dr.outMatches && dr.guardsOk && dr.newCalls == 0u &&
                                    dr.info.width == it.w && dr.info.height == it.h &&
                                    dr.info.payloadBits == er.stats.payloadBits &&
                                    dr.info.payloadBytes == er.stats.payloadBytes &&
                                    dr.info.totalBytes == ref.size() && dr.info.rows == it.h;
                    if (!ok) {
                        if (om == 0) wholeOk = false; else sinkOk = false;
                        char buf[180];
                        std::snprintf(buf, sizeof buf, "%s p%d m%d bs=%s fs=%s fin=%s cb=%d ca=%d cp=%d om=%d gd=%d new=%llu rows=%llu/%u",
                                      it.id.c_str(), k, om, statusName(dr.beginStatus), statusName(dr.feedStatus),
                                      statusName(dr.finishStatus), dr.committedBeforeFinish ? 1 : 0, dr.committedAfter ? 1 : 0,
                                      dr.committedPremature ? 1 : 0, dr.outMatches ? 1 : 0, dr.guardsOk ? 1 : 0,
                                      (unsigned long long)dr.newCalls, (unsigned long long)dr.info.rows, it.h);
                        t.add("actual_rgb_decode", false, buf);
                    }
                    if (dr.newCalls > maxNew) maxNew = dr.newCalls;
                    totalFeeds += dr.feedCalls;
                }
            }
            t.add("actual_rgb_decode", wholeOk, it.id + " all whole-raw chunk patterns");
            t.add("actual_rgb_decode", sinkOk, it.id + " all row-sink chunk patterns");
            t.add("actual_rgb_decode", maxNew == 0u, it.id + " decoder new calls zero");
        }
        bool crcOk = true, trailOk = true, truncOk = true, padEligible = false, padOk = true;
        bool capWhole = false, capRow = false, capHist = false, capScr = false;
        if (testNeg) {
            mut.assign(ref.size() + 8u, 0u);
            auto reset = [&]() { std::memcpy(mut.data(), ref.data(), ref.size()); };
            for (int i = 0; i < crcFlipsTested; ++i) {
                reset(); mut[ref.size() - 1u - (size_t)i] ^= 0x01u;
                DecParams dp; RgbDecRun dr = decodeRgbRun(mut.data(), ref.size(), it.w, it.h, flags, dp, raw.data());
                if (!(dr.feedStatus == ERR_CRC && dr.finishStatus == ERR_CRC && !dr.committedAfter && dr.guardsOk &&
                      dr.outputIsAllRaw && dr.newCalls == 0u)) {
                    crcOk = false;
                    t.add("actual_rgb_negative", false, it.id + " CRC tail flip rejected/uncommitted/tentative");
                }
            }
            t.add("actual_rgb_negative", crcOk, it.id + " CRC tail byte flip(s)");
            for (int i = 0; i < trailingVariantsTested; ++i) {
                reset(); mut[ref.size()] = (uint8_t)(fullMode && i == 0 ? 0x00 : 0xA5);
                DecParams dp; RgbDecRun dr = decodeRgbRun(mut.data(), ref.size() + 1u, it.w, it.h, flags, dp, raw.data());
                if (!(dr.feedStatus == ERR_TRAILING && dr.finishStatus == ERR_TRAILING && !dr.committedAfter && dr.guardsOk &&
                      dr.outputIsAllRaw)) {
                    trailOk = false;
                    t.add("actual_rgb_negative", false, it.id + " trailing byte rejected");
                }
            }
            t.add("actual_rgb_negative", trailOk, it.id + " trailing byte(s) rejected");
            const size_t truncs[] = {1u, 4u, ref.size() / 2u};
            for (int k = 0; k < truncTests; ++k) {
                reset(); size_t cut = ref.size() - truncs[k];
                if (cut == 0u) continue;
                DecParams dp; RgbDecRun dr = decodeRgbRun(mut.data(), cut, it.w, it.h, flags, dp, nullptr);
                if (!(dr.feedStatus == NEED_MORE && dr.finishStatus == ERR_TRUNCATED && !dr.committedAfter && dr.guardsOk)) {
                    truncOk = false;
                    t.add("actual_rgb_negative", false, it.id + " truncation rejected with ERR_TRUNCATED");
                }
            }
            t.add("actual_rgb_negative", truncOk, it.id + " truncation by 1/4/half bytes");
            if (er.stats.padBits > 0u) {
                padEligible = true;
                reset();
                mut[ref.size() - 5u] |= (uint8_t)(1u << (8u - er.stats.padBits));
                DecParams dp; RgbDecRun dr = decodeRgbRun(mut.data(), ref.size(), it.w, it.h, flags, dp, raw.data());
                if (!(dr.feedStatus == ERR_PADDING && dr.finishStatus == ERR_PADDING && !dr.committedAfter && dr.guardsOk &&
                      dr.outputIsAllRaw)) {
                    padOk = false;
                    t.add("actual_rgb_negative", false, it.id + " padding bit rejected");
                }
                t.add("actual_rgb_negative", padOk, it.id + " padding bit rejected");
            }
            {
                DecParams dp; dp.mode = DecodeWholeRaw; dp.wholeCap = raw.size() - 1u;
                RgbDecRun dr = decodeRgbRun(ref.data(), ref.size(), it.w, it.h, flags, dp, nullptr);
                capWhole = dr.beginStatus == OK && dr.feedStatus == ERR_CAPACITY && !dr.committedAfter && dr.guardsOk;
                t.add("actual_rgb_capacity", capWhole, it.id + " whole raw cap raw-1");
                dp = DecParams(); dp.mode = DecodeRowSink; dp.rowCap = (size_t)it.w * ch - 1u;
                dr = decodeRgbRun(ref.data(), ref.size(), it.w, it.h, flags, dp, nullptr);
                capRow = dr.beginStatus == OK && dr.feedStatus == ERR_CAPACITY && !dr.committedAfter && dr.guardsOk;
                t.add("actual_rgb_capacity", capRow, it.id + " row sink cap w*ch-1");
                dp = DecParams(); dp.mode = DecodeRowSink; dp.historyCap = kRgbHistoryBytes - 1u;
                dr = decodeRgbRun(ref.data(), ref.size(), it.w, it.h, flags, dp, nullptr);
                capHist = dr.beginStatus == ERR_CAPACITY && !dr.committedAfter && dr.guardsOk;
                t.add("actual_rgb_capacity", capHist, it.id + " row sink history 49151");
                dp = DecParams(); dp.mode = DecodeRowSink; dp.scratchCap = 1023u;
                dr = decodeRgbRun(ref.data(), ref.size(), it.w, it.h, flags, dp, nullptr);
                capScr = dr.beginStatus == ERR_CAPACITY && !dr.committedAfter && dr.guardsOk;
                t.add("actual_rgb_capacity", capScr, it.id + " input scratch 1023");
            }
        }
        if (csv) {
            std::fprintf(csv, "%s,%02x,%u,%u,%zu,%zu,%d,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%d,%d,%llu,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d\n",
                it.id.c_str(), it.flags, it.w, it.h, raw.size(), ref.size(), encEq ? 1 : 0,
                (unsigned long long)er.stats.payloadBits, (unsigned long long)er.stats.totalBytes,
                (unsigned long long)er.stats.externalReads, (unsigned long long)er.newCalls,
                (unsigned long long)er.stats.copyGroups, (unsigned long long)er.stats.gwGroups,
                (unsigned long long)er.stats.maskGroups, (unsigned long long)er.stats.runGroups,
                (unsigned long long)er.stats.tailPixels, wholeOk ? 1 : 0, sinkOk ? 1 : 0, (unsigned long long)maxNew,
                crcOk ? 1 : 0, trailOk ? 1 : 0, truncOk ? 1 : 0, padEligible ? 1 : 0, padOk ? 1 : 0,
                capWhole ? 1 : 0, capRow ? 1 : 0, capHist ? 1 : 0, capScr ? 1 : 0,
                crcFlipsTested, trailingVariantsTested, truncTests, nPat, testDecode ? 1 : 0, testNeg ? 1 : 0);
            if ((idx % 10u) == 9u) std::fflush(csv);
        }
        if (((idx + 1u) % 10u) == 0u || idx + 1u == items.size())
            std::printf("[%s] %zu/%zu raw=%llu ref=%llu\n", suite ? suite : "rgb", idx + 1u, items.size(),
                        (unsigned long long)totalRaw, (unsigned long long)totalRef);
    }
    if (csv) std::fclose(csv);
    t.dumpSamples();
    std::string sumPath = std::string(outCsv) + ".summary.csv";
    t.dumpCsv(sumPath.c_str());
    std::printf("ACTUAL suite=%s items=%zu checks=%d fails=%d feeds=%llu\n", suite ? suite : "rgb", items.size(),
                t.totalChecks(), t.totalFails(), (unsigned long long)totalFeeds);
}

int main(int argc, char** argv) {
    if (argc >= 2 && std::strcmp(argv[1], "unit") == 0) {
        const char* dir = NULL;
        for (int i = 2; i + 1 < argc; ++i) if (std::strcmp(argv[i], "--result-dir") == 0) dir = argv[i + 1];
        if (!dir) dir = ".";
        unitTests(dir);
        return 0;
    }
    if (argc >= 2 && std::strcmp(argv[1], "actual") == 0) {
        const char* manifest = NULL; const char* outCsv = NULL; const char* suite = "actual"; int limit = 0; int mode = 1;
        for (int i = 2; i + 1 < argc; ++i) {
            if (std::strcmp(argv[i], "--manifest") == 0) manifest = argv[++i];
            else if (std::strcmp(argv[i], "--out") == 0) outCsv = argv[++i];
            else if (std::strcmp(argv[i], "--suite") == 0) suite = argv[++i];
            else if (std::strcmp(argv[i], "--limit") == 0) limit = std::atoi(argv[++i]);
            else if (std::strcmp(argv[i], "--mode") == 0) { const char* m = argv[++i]; mode = std::strcmp(m, "full") == 0 ? 0 : (std::strcmp(m, "light") == 0 ? 1 : (std::strcmp(m, "single") == 0 ? 3 : 2)); }
        }
        if (!manifest || !outCsv) { std::printf("usage: stream13_test actual --manifest F --out CSV [--suite name] [--limit N]\n"); return 2; }
        if (suite && std::strncmp(suite, "rgb", 3) == 0) actualRgbTests(manifest, outCsv, suite, limit, mode);
        else actualTests(manifest, outCsv, suite, limit, mode);
        return 0;
    }
    std::printf("usage: stream13_test unit --result-dir DIR | actual --manifest F --out CSV [--suite S] [--limit N]\n");
    return 1;
}
