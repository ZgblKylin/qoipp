// verify13: independent stream13 harness (not the implementer test).
#include "stream13_codec.hpp"
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <cstdint>
#include <string>
#include <vector>
#include <algorithm>
using namespace stream13;

static bool readAll(const char* p, std::vector<uint8_t>& v) {
    FILE* f = std::fopen(p, "rb"); if (!f) return false;
    std::fseek(f, 0, SEEK_END); long n = std::ftell(f); std::rewind(f);
    if (n < 0) { std::fclose(f); return false; }
    v.resize((size_t)n);
    bool ok = n == 0 || std::fread(v.data(), 1, (size_t)n, f) == (size_t)n;
    std::fclose(f); return ok;
}
static uint32_t ulebLen(uint32_t v) { uint32_t n = 1; while (v >= 128u) { v >>= 7; ++n; } return n; }

struct VecSink { std::vector<uint8_t>* out; };
static bool vecWrite(void* ctx, const uint8_t* d, size_t n) {
    VecSink* s = (VecSink*)ctx; if (n) s->out->insert(s->out->end(), d, d + n); return true;
}

// ---------------- flags ----------------
static std::vector<uint8_t> encodePlanar(Profile p, uint32_t w, uint32_t h, const uint8_t* raw,
    bool staged, const char* stageMode, size_t outStageBytes, bool* ok, EncodeStats* stOut) {
    *ok = false; EncodePlan plan; std::vector<uint8_t> out;
    if (RowEncoder::plan(p, w, h, staged, outStageBytes, &plan) != OK) return out;
    std::vector<uint8_t> block(plan.totalBytes + 32u, 0xA5u);
    EncodeWorkspace ws;
    ws.history = block.data() + plan.historyOffset; ws.historyCapacity = plan.historyBytes;
    ws.prefixStage = staged ? block.data() + plan.prefixStageOffset : nullptr;
    ws.prefixStageCapacity = staged ? plan.prefixStageBytes : 0u;
    ws.outputStage = outStageBytes ? block.data() + plan.outputStageOffset : nullptr;
    ws.outputStageCapacity = outStageBytes;
    ByteSink sink; VecSink vs; vs.out = &out; sink.ctx = &vs; sink.write = vecWrite;
    RowEncoder* e = RowEncoder::attach(block.data(), plan.totalBytes, plan);
    if (!e) return out;
    Status s = e->begin(p, w, h, sink, ws, staged);
    if (s == OK) {
        uint32_t cw = (w + 1u) / 2u, ch = (h + 1u) / 2u;
        uint32_t pws[4] = {w, cw, cw, w}, phs[4] = {h, ch, ch, h};
        int planes = (p == Profile_I420_0x01) ? 3 : 4;
        size_t off = 0;
        for (int c = 0; c < planes && s == OK; ++c) {
            for (uint32_t y = 0; y < phs[c] && s == OK; ++y)
                s = e->push_row(raw + off + (size_t)y * pws[c], pws[c]);
            off += (size_t)pws[c] * phs[c];
        }
        if (s == OK) s = e->finish();
    }
    if (stOut) *stOut = e->stats();
    *ok = (s == OK);
    if (stOut && !*ok) stOut->totalBytes = 0;
    (void)stageMode;
    return out;
}

static std::vector<uint8_t> encodeRgb(RgbProfile p, uint32_t w, uint32_t h, const std::vector<uint8_t>& raw,
    size_t outStageBytes, bool* ok, RgbEncodeStats* stOut) {
    *ok = false; RgbEncodePlan plan; std::vector<uint8_t> out;
    if (RgbRowEncoder::plan(p, w, h, outStageBytes, &plan) != OK) return out;
    std::vector<uint8_t> block(plan.totalBytes + 32u, 0xA5u);
    RgbEncodeWorkspace ws;
    ws.history = block.data() + plan.historyOffset; ws.historyCapacity = plan.historyBytes;
    ws.outputStage = outStageBytes ? block.data() + plan.outputStageOffset : nullptr;
    ws.outputStageCapacity = outStageBytes;
    ByteSink sink; VecSink vs; vs.out = &out; sink.ctx = &vs; sink.write = vecWrite;
    RgbRowEncoder* e = RgbRowEncoder::attach(block.data(), plan.totalBytes, plan);
    if (!e) return out;
    Status s = e->begin(p, w, h, sink, ws);
    uint32_t rowBytes = w * (p == RgbProfile_Rgba32_0x24 ? 4u : 3u);
    size_t off = 0;
    for (uint32_t y = 0; y < h && s == OK; ++y) { s = e->push_row(raw.data() + off, rowBytes); off += rowBytes; }
    if (s == OK) s = e->finish();
    if (stOut) *stOut = e->stats();
    *ok = (s == OK);
    return out;
}

// ---------------- chunked RGB decode ----------------
struct Collect { std::vector<uint8_t> data; };
static bool collectWrite(void* ctx, const uint8_t* d, size_t n) {
    Collect* c = (Collect*)ctx; if (n) c->data.insert(c->data.end(), d, d + n); return true;
}
static std::vector<size_t> chunkCuts(int pattern, size_t len, uint32_t w, uint32_t h) {
    std::vector<size_t> cuts;
    if (pattern == 0) { cuts.push_back(len); return cuts; }
    if (pattern >= 1 && pattern <= 5) {
        size_t sz[5] = {1, 2, 3, 7, 64};
        for (size_t p = 0; p < len; p += sz[pattern-1]) cuts.push_back(std::min(len, p + sz[pattern-1]));
        return cuts;
    }
    if (pattern == 6 || pattern == 7) {
        uint32_t rng = pattern == 6 ? 0x1234567u : 0x9E3779B9u; size_t p = 0;
        while (p < len) {
            rng = rng * 1664525u + 1013904223u; size_t take = 1u + (size_t)(rng % 97u);
            if (take > len - p) take = len - p;
            p += take; cuts.push_back(p);
        }
        return cuts;
    }
    // boundary pattern around header and tail
    size_t H = 5u + ulebLen(w) + ulebLen(h);
    size_t cand[] = {H > 0 ? H-1 : 0, H, H+1, H+2, H+3, H+5, H+7, H+16,
        len > 64 ? len-64 : 0, len > 32 ? len-32 : 0, len > 16 ? len-16 : 0,
        len > 12 ? len-12 : 0, len > 7 ? len-7 : 0, len > 6 ? len-6 : 0,
        len > 5 ? len-5 : 0, len > 4 ? len-4 : 0, len > 3 ? len-3 : 0,
        len > 2 ? len-2 : 0, len > 1 ? len-1 : 0, len};
    for (size_t c : cand) if (c > 0 && c <= len) cuts.push_back(c);
    std::sort(cuts.begin(), cuts.end()); cuts.erase(std::unique(cuts.begin(), cuts.end()), cuts.end());
    return cuts;
}

static bool decodeRgbOne(RgbProfile p, const std::vector<uint8_t>& stream, uint32_t w, uint32_t h,
    DecodeOutputMode mode, int pattern, const std::vector<uint8_t>& raw, std::string& why) {
    RgbStreamDecoder* dec = nullptr; DecodePlan plan;
    Status ps = RgbStreamDecoder::plan(p, mode, mode == DecodeRowSink ? w : 0u, &plan);
    if (ps != OK) { why = "plan"; return false; }
    std::vector<uint8_t> block(plan.totalBytes + 32u, 0xA5u);
    std::vector<uint8_t> whole(mode == DecodeWholeRaw ? raw.size() + 2u : 16u, 0xA5u);
    Collect col;
    DecodeWorkspace ws;
    ws.inputScratch = block.data() + plan.inputScratchOffset; ws.inputScratchCapacity = plan.inputScratchBytes;
    if (mode == DecodeWholeRaw) {
        ws.output = whole.data() + 1u; ws.outputCapacity = raw.size();
    } else {
        ws.output = block.data() + plan.rowOffset; ws.outputCapacity = plan.rowBytes;
        ws.history = block.data() + plan.historyOffset; ws.historyCapacity = plan.historyBytes;
        ws.rowSink.ctx = &col; ws.rowSink.write = collectWrite;
    }
    dec = RgbStreamDecoder::attach(block.data(), plan.totalBytes, plan);
    if (!dec) { why = "attach"; return false; }
    Status s = dec->begin(ws, mode);
    if (s != OK) { why = "begin:" + std::string(statusName(s)); return false; }
    std::vector<size_t> cuts = chunkCuts(pattern, stream.size(), w, h);
    size_t prev = 0;
    for (size_t c : cuts) {
        if (c > prev) { s = dec->feed(stream.data() + prev, c - prev); prev = c; }
        if (s != NEED_MORE) { why = "feed:" + std::string(statusName(s)); return false; }
        if (dec->committed()) { why = "premature-commit"; return false; }
    }
    s = dec->finish();
    if (s != OK || !dec->committed()) { why = "finish:" + std::string(statusName(s)); return false; }
    if (dec->info().width != w || dec->info().height != h) { why = "info-dims"; return false; }
    if (mode == DecodeWholeRaw) {
        if (std::memcmp(whole.data() + 1u, raw.data(), raw.size()) != 0) { why = "raw-mismatch"; return false; }
    } else {
        if (col.data != raw) { why = "sink-mismatch"; return false; }
    }
    return true;
}

static bool decodePlanarOne(Profile p, const std::vector<uint8_t>& stream, uint32_t w, uint32_t h,
    DecodeOutputMode mode, int pattern, const std::vector<uint8_t>& raw, std::string& why) {
    (void)p;
    StreamDecoder* dec = nullptr; DecodePlan plan;
    Status ps = StreamDecoder::plan(mode, mode == DecodeRowSink ? w : 0u, &plan);
    if (ps != OK) { why = "plan"; return false; }
    std::vector<uint8_t> block(plan.totalBytes + 32u, 0xA5u);
    std::vector<uint8_t> whole(mode == DecodeWholeRaw ? raw.size() + 2u : 16u, 0xA5u);
    Collect col;
    DecodeWorkspace ws;
    ws.inputScratch = block.data() + plan.inputScratchOffset; ws.inputScratchCapacity = plan.inputScratchBytes;
    if (mode == DecodeWholeRaw) {
        ws.output = whole.data() + 1u; ws.outputCapacity = raw.size();
    } else {
        ws.output = block.data() + plan.rowOffset; ws.outputCapacity = plan.rowBytes;
        ws.history = block.data() + plan.historyOffset; ws.historyCapacity = plan.historyBytes;
        ws.rowSink.ctx = &col; ws.rowSink.write = collectWrite;
    }
    dec = StreamDecoder::attach(block.data(), plan.totalBytes, plan);
    if (!dec) { why = "attach"; return false; }
    Status s = dec->begin(ws, mode);
    if (s != OK) { why = "begin:" + std::string(statusName(s)); return false; }
    std::vector<size_t> cuts = chunkCuts(pattern, stream.size(), w, h);
    size_t prev = 0;
    for (size_t c : cuts) {
        if (c > prev) { s = dec->feed(stream.data() + prev, c - prev); prev = c; }
        if (s != NEED_MORE) { why = "feed:" + std::string(statusName(s)); return false; }
        if (dec->committed()) { why = "premature-commit"; return false; }
    }
    s = dec->finish();
    if (s != OK || !dec->committed()) { why = "finish:" + std::string(statusName(s)); return false; }
    if (dec->info().width != w || dec->info().height != h) { why = "info-dims"; return false; }
    if (mode == DecodeWholeRaw) {
        if (std::memcmp(whole.data() + 1u, raw.data(), raw.size()) != 0) { why = "raw-mismatch"; return false; }
    } else {
        if (col.data != raw) { why = "sink-mismatch"; return false; }
    }
    return true;
}

// ---------------- negative helpers ----------------
static Status decodeRgbStatus(RgbProfile p, const std::vector<uint8_t>& stream, uint32_t w, uint32_t h,
    const std::vector<uint8_t>& raw, bool& committed) {
    (void)w; (void)h;
    DecodePlan plan; RgbStreamDecoder::plan(p, DecodeWholeRaw, 0, &plan);
    std::vector<uint8_t> block(plan.totalBytes + 32u, 0xA5u);
    std::vector<uint8_t> out(raw.size(), 0xA5u);
    DecodeWorkspace ws; ws.output = out.data(); ws.outputCapacity = raw.size();
    ws.inputScratch = block.data() + plan.inputScratchOffset; ws.inputScratchCapacity = plan.inputScratchBytes;
    RgbStreamDecoder* dec = RgbStreamDecoder::attach(block.data(), plan.totalBytes, plan);
    Status s = dec->begin(ws, DecodeWholeRaw);
    if (s != OK) { committed = false; return s; }
    s = dec->feed(stream.data(), stream.size());
    Status f = dec->finish();
    committed = dec->committed();
    if (s != NEED_MORE && s != OK) return s;
    if (s == NEED_MORE) return f;
    return s;
}
static Status decodePlanarStatus(Profile p, const std::vector<uint8_t>& stream, uint32_t w, uint32_t h,
    const std::vector<uint8_t>& raw, bool& committed) {
    (void)p; (void)w; (void)h;
    DecodePlan plan; StreamDecoder::plan(DecodeWholeRaw, 0, &plan);
    std::vector<uint8_t> block(plan.totalBytes + 32u, 0xA5u);
    std::vector<uint8_t> out(raw.size(), 0xA5u);
    DecodeWorkspace ws; ws.output = out.data(); ws.outputCapacity = raw.size();
    ws.inputScratch = block.data() + plan.inputScratchOffset; ws.inputScratchCapacity = plan.inputScratchBytes;
    StreamDecoder* dec = StreamDecoder::attach(block.data(), plan.totalBytes, plan);
    Status s = dec->begin(ws, DecodeWholeRaw);
    if (s != OK) { committed = false; return s; }
    s = dec->feed(stream.data(), stream.size());
    Status f = dec->finish();
    committed = dec->committed();
    if (s != NEED_MORE && s != OK) return s;
    if (s == NEED_MORE) return f;
    return s;
}

// ---------------- flags main ----------------
static int flagsMain(const char* csvp) {
    FILE* csv = csvp ? std::fopen(csvp, "wb") : nullptr;
    if (csv) std::fprintf(csv, "flags,dec_status,dec_expected,plan_status,plan_ok,begin_status,rgb_dec_status,rgb_dec_expected,rgb_plan_status\n");
    int diff = 0, decNeed = 0, decUnsup = 0, decFlags = 0;
    for (unsigned f = 0; f < 256u; ++f) {
        uint8_t hdr[5] = {'Q','N','C','2',(uint8_t)f}; uint8_t buf[8], scratch[kDecodeInputScratchBytes];
        DecodeWorkspace ws; ws.output = buf; ws.outputCapacity = sizeof buf;
        ws.inputScratch = scratch; ws.inputScratchCapacity = sizeof scratch;
        StreamDecoder d;
        Status bs = d.begin(ws, DecodeWholeRaw);
        Status s = d.feed(hdr, 5u);
#ifdef QNC2_STREAM13_CONTROLS
        const bool supported = (f == 0x01u || f == 0x05u || f == 0x0Du || f == 0x15u);
#else
        const bool supported = (f == 0x01u || f == 0x15u);
#endif
        Status want = supported ? NEED_MORE : ((f == 0x00u || f == 0x24u) ? ERR_UNSUPPORTED : ERR_FLAGS);
        bool okDec = bs == OK && s == want && !d.committed();
        if (s == NEED_MORE) ++decNeed; else if (s == ERR_UNSUPPORTED) ++decUnsup; else ++decFlags;
        EncodePlan ep; Status ps = RowEncoder::plan((Profile)(uint8_t)f, 8u, 8u, true, 0u, &ep);
        bool planOk = ps == OK; bool wantPlan = supported;
        if (planOk != wantPlan || (!planOk && ps != ERR_ARG)) ++diff;
        VecSink vs; std::vector<uint8_t> out; vs.out = &out; ByteSink sink; sink.ctx = &vs; sink.write = vecWrite;
        static uint8_t hist[kHistoryBytes], pstage[kPrefixStageBytes];
        EncodeWorkspace ews; ews.history = hist; ews.historyCapacity = sizeof hist;
        ews.prefixStage = pstage; ews.prefixStageCapacity = sizeof pstage;
        RowEncoder enc; Status bst = enc.begin((Profile)(uint8_t)f, 8u, 8u, sink, ews, true);
        bool okBegin = wantPlan ? (bst == OK) : (bst == ERR_ARG && out.empty());
        if (!okBegin) ++diff;
        RgbStreamDecoder rd; uint8_t rbuf[64]; RgbDecodeWorkspace rws;
        rws.output = rbuf; rws.outputCapacity = sizeof rbuf; rws.inputScratch = scratch; rws.inputScratchCapacity = sizeof scratch;
        Status rbs = rd.begin(rws, DecodeWholeRaw); Status rs = rd.feed(hdr, 5u);
        Status rwant = (f == 0x00u || f == 0x24u) ? NEED_MORE : (supported ? ERR_UNSUPPORTED : ERR_FLAGS);
        bool okRgb = rbs == OK && rs == rwant && !rd.committed();
        if (!okRgb) ++diff;
        RgbEncodePlan rp; Status rps = RgbRowEncoder::plan((RgbProfile)(uint8_t)f, 8u, 8u, 0u, &rp);
        bool okRplan = ((rps == OK) == (f == 0x00u || f == 0x24u)) && (rps == OK || rps == ERR_ARG);
        if (!okRplan) ++diff;
        if (!okDec) { ++diff; std::printf("DEC diff flags=0x%02X got=%s want=%s begin=%s\n", f, statusName(s), statusName(want), statusName(bs)); }
        if (csv) std::fprintf(csv, "0x%02X,%s,%s,%s,%d,%s,%s,%s,%s\n", f, statusName(s), statusName(want),
            statusName(ps), planOk ? 1 : 0, statusName(bst), statusName(rs), statusName(rwant), statusName(rps));
    }
    if (csv) std::fclose(csv);
    std::printf("flags_default=%s dec_need_more=%d dec_unsupported=%d dec_flags=%d differences=%d\n",
#ifdef QNC2_STREAM13_CONTROLS
        "controls",
#else
        "formal",
#endif
        decNeed, decUnsup, decFlags, diff);
    return diff ? 1 : 0;
}

// ---------------- matrix main ----------------
int main(int argc, char** argv) {
    if (argc >= 2 && std::strcmp(argv[1], "flags") == 0) return flagsMain(argc >= 3 ? argv[2] : nullptr);
    if (argc < 5 || std::strcmp(argv[1], "matrix") != 0) {
        std::printf("usage: flags [csv] | matrix manifest.tsv kind out.csv\n"); return 2; }
    const char* man = argv[2]; const char* wantKind = argv[3]; const char* outCsv = argv[4];
    FILE* in = std::fopen(man, "rb"); if (!in) { std::perror("manifest"); return 2; }
    FILE* csv = std::fopen(outCsv, "wb"); if (!csv) { std::perror("csv"); return 2; }
    std::fprintf(csv, "kind,id,flags,w,h,raw_bytes,ref_bytes,encode_ok,encode_eq_ref,encode_stage_ok,external_reads,decode_patterns_per_mode,decode_runs,decode_fail,neg_runs,neg_fail,first_error\n");
    char line[4096]; int header = 1; int items = 0, totalFail = 0; long long decRuns = 0, negRuns = 0;
    while (std::fgets(line, sizeof line, in)) {
        if (header) { header = 0; continue; }
        char* t[7]; int nt = 0; char* p = line;
        while (nt < 7) { t[nt++] = p; char* q = std::strchr(p, '\t'); if (!q) { char* nl = std::strpbrk(p, "\r\n"); if (nl) *nl = 0; break; } *q = 0; p = q + 1; }
        if (nt < 7) continue;
        const char* kind = t[0]; const char* id = t[1];
        if (std::strcmp(kind, wantKind) != 0) continue;
        unsigned flags = (unsigned)std::strtoul(t[2], nullptr, 16);
        uint32_t w = (uint32_t)std::strtoul(t[3], nullptr, 10), h = (uint32_t)std::strtoul(t[4], nullptr, 10);
        std::vector<uint8_t> raw, ref;
        bool rd1 = readAll(t[5], raw), rd2 = readAll(t[6], ref);
        if (!rd1 || !rd2) { std::fprintf(csv, "%s,%s,0x%02x,%u,%u,0,0,0,0,0,0,0,0,1,0,1,read-fail\n", kind, id, flags, w, h); ++totalFail; continue; }
        int itemFails = 0; std::string firstErr;
        bool encOk = false, encEq = false, stageOk = false; uint64_t extReads = 0; int npat = 9;
        int decFail = 0, negFail = 0;
        if (std::strcmp(kind, "rgb") == 0 || std::strcmp(kind, "rgba") == 0) {
            RgbProfile p = flags == 0x24u ? RgbProfile_Rgba32_0x24 : RgbProfile_Rgb24_0x00;
            RgbEncodeStats st; bool ok0 = false;
            std::vector<uint8_t> enc = encodeRgb(p, w, h, raw, 0u, &ok0, &st);
            encOk = ok0; encEq = ok0 && enc == ref; extReads = st.externalReads;
            bool ok4 = false; RgbEncodeStats st4;
            std::vector<uint8_t> enc4 = encodeRgb(p, w, h, raw, 4096u, &ok4, &st4);
            stageOk = ok4 && enc4 == ref;
            if (!encOk) { ++itemFails; if (firstErr.empty()) firstErr = "encode-status"; }
            if (!encEq) { ++itemFails; if (firstErr.empty()) firstErr = "encode-not-ref"; }
            if (!stageOk) { ++itemFails; if (firstErr.empty()) firstErr = "encode-stage4096"; }
            for (int pat = 0; pat < npat; ++pat) {
                for (int mode = 0; mode < 2; ++mode) {
                    std::string why; ++decRuns;
                    if (!decodeRgbOne(p, ref, w, h, mode ? DecodeRowSink : DecodeWholeRaw, pat, raw, why)) {
                        ++decFail; ++itemFails; if (firstErr.empty()) firstErr = "dec:" + why + ":p" + std::to_string(pat) + ":m" + std::to_string(mode);
                    }
                }
            }
            // negatives: CRC, trailing, truncation; whole raw
            { std::vector<uint8_t> m = ref; m[m.size() - 1u] ^= 1u; bool c = false; ++negRuns;
              Status s = decodeRgbStatus(p, m, w, h, raw, c); if (s != ERR_CRC || c) { ++negFail; ++itemFails; if (firstErr.empty()) firstErr = "neg-crc"; } }
            { std::vector<uint8_t> m = ref; m.push_back(0xA5u); bool c = false; ++negRuns;
              Status s = decodeRgbStatus(p, m, w, h, raw, c); if (s != ERR_TRAILING || c) { ++negFail; ++itemFails; if (firstErr.empty()) firstErr = "neg-trailing"; } }
            { std::vector<uint8_t> m = ref; m.pop_back(); bool c = false; ++negRuns;
              Status s = decodeRgbStatus(p, m, w, h, raw, c); if (s != ERR_TRUNCATED || c) { ++negFail; ++itemFails; if (firstErr.empty()) firstErr = "neg-trunc1"; } }
            { std::vector<uint8_t> m(ref.begin(), ref.begin() + (long)(ref.size() / 2u)); bool c = false; ++negRuns;
              Status s = decodeRgbStatus(p, m, w, h, raw, c); if (s != ERR_TRUNCATED || c) { ++negFail; ++itemFails; if (firstErr.empty()) firstErr = "neg-trunchalf"; } }
        } else {
            Profile p = Profile_I420_0x01;
            EncodeStats st; bool okS = false, okR = false; EncodeStats stR;
            std::vector<uint8_t> encS = encodePlanar(p, w, h, raw.data(), true, "staged", 0u, &okS, &st);
            std::vector<uint8_t> encR = encodePlanar(p, w, h, raw.data(), false, "replay", 0u, &okR, &stR);
            encOk = okS && okR; encEq = okS && okR && encS == ref && encR == ref; extReads = st.externalReads; stageOk = true;
            if (!okS || !okR) { ++itemFails; if (firstErr.empty()) firstErr = "encode-status"; }
            if (!encEq) { ++itemFails; if (firstErr.empty()) firstErr = "encode-not-ref"; }
            for (int pat = 0; pat < npat; ++pat) {
                for (int mode = 0; mode < 2; ++mode) {
                    std::string why; ++decRuns;
                    if (!decodePlanarOne(p, ref, w, h, mode ? DecodeRowSink : DecodeWholeRaw, pat, raw, why)) {
                        ++decFail; ++itemFails; if (firstErr.empty()) firstErr = "dec:" + why + ":p" + std::to_string(pat) + ":m" + std::to_string(mode);
                    }
                }
            }
            { std::vector<uint8_t> m = ref; m[m.size() - 1u] ^= 1u; bool c = false; ++negRuns;
              Status s = decodePlanarStatus(p, m, w, h, raw, c); if (s != ERR_CRC || c) { ++negFail; ++itemFails; if (firstErr.empty()) firstErr = "neg-crc"; } }
            { std::vector<uint8_t> m = ref; m.push_back(0x00u); bool c = false; ++negRuns;
              Status s = decodePlanarStatus(p, m, w, h, raw, c); if (s != ERR_TRAILING || c) { ++negFail; ++itemFails; if (firstErr.empty()) firstErr = "neg-trailing"; } }
            { std::vector<uint8_t> m = ref; m.pop_back(); bool c = false; ++negRuns;
              Status s = decodePlanarStatus(p, m, w, h, raw, c); if (s != ERR_TRUNCATED || c) { ++negFail; ++itemFails; if (firstErr.empty()) firstErr = "neg-trunc1"; } }
            { std::vector<uint8_t> m(ref.begin(), ref.begin() + (long)(ref.size() / 2u)); bool c = false; ++negRuns;
              Status s = decodePlanarStatus(p, m, w, h, raw, c); if (s != ERR_TRUNCATED || c) { ++negFail; ++itemFails; if (firstErr.empty()) firstErr = "neg-trunchalf"; } }
            if (st.padBits > 0u && st.padBits < 8u) { std::vector<uint8_t> m = ref; m[m.size() - 5u] |= (uint8_t)(1u << (8u - st.padBits)); bool c = false; ++negRuns;
              Status s = decodePlanarStatus(p, m, w, h, raw, c); if (s != ERR_PADDING || c) { ++negFail; ++itemFails; if (firstErr.empty()) firstErr = "neg-padding"; } }
        }
        totalFail += itemFails; ++items;
        std::fprintf(csv, "%s,%s,0x%02x,%u,%u,%zu,%zu,%d,%d,%d,%llu,%d,%lld,%d,%lld,%d,%s\n",
            kind, id, flags, w, h, raw.size(), ref.size(), encOk ? 1 : 0, encEq ? 1 : 0, stageOk ? 1 : 0,
            (unsigned long long)extReads, npat, decRuns, decFail, negRuns, negFail, firstErr.c_str());
        if ((items % 20) == 0) { std::fprintf(stderr, "[%s] %d items, decRuns=%lld negRuns=%lld fails=%d\n", kind, items, decRuns, negRuns, totalFail); }
    }
    std::fclose(in); std::fclose(csv);
    std::printf("MATRIX kind=%s items=%d decRuns=%lld negRuns=%lld itemFailures=%d\n", wantKind, items, decRuns, negRuns, totalFail);
    return totalFail ? 1 : 0;
}
