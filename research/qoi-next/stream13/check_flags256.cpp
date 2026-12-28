// check_flags256: enumerate all 256 layoutflags bytes through the real
// StreamDecoder header state and the RowEncoder plan/begin entry points.
// Also enumerates the separate RGB/RGBA entry classification.
#include "stream13_codec.hpp"
#include <cstdio>
#include <cstring>
using namespace stream13;

struct DummySink { uint8_t buf[64]; size_t n; };
static bool dummyWrite(void* ctx, const uint8_t* d, size_t n) {
    DummySink* s = (DummySink*)ctx;
    if (n > sizeof(s->buf) - s->n) return false;
    if (n) std::memcpy(s->buf + s->n, d, n);
    s->n += n;
    return true;
}

int main(int argc, char** argv) {
    const char* outPath = argc > 1 ? argv[1] : nullptr;
    FILE* csv = outPath ? std::fopen(outPath, "wb") : nullptr;
    if (csv) std::fprintf(csv, "flags,decoder_feed,decoder_expected,decoder_committed,plan_status,plan_ok,begin_status,rgb_decoder_feed,rgb_decoder_expected,rgb_plan_status\n");
    int decoderDiff = 0, planDiff = 0, beginDiff = 0, rgbDecDiff = 0, rgbPlanDiff = 0;
    int cntDecNeed = 0, cntDecUnsupported = 0, cntDecFlags = 0;
    for (unsigned f = 0; f < 256u; ++f) {
        // --- formal planar StreamDecoder: real 5-byte header fed into idle state ---
        uint8_t hdr[5] = {'Q', 'N', 'C', '2', (uint8_t)f};
        uint8_t buf[8];
        uint8_t scratch[kDecodeInputScratchBytes];
        DecodeWorkspace ws;
        ws.output = buf; ws.outputCapacity = sizeof buf;
        ws.inputScratch = scratch; ws.inputScratchCapacity = sizeof scratch;
        StreamDecoder d;
        Status bs = d.begin(ws, DecodeWholeRaw);
        Status s = d.feed(hdr, 5u);
        const Status want = (f == 0x01u || f == 0x15u) ? NEED_MORE :
                            (f == 0x00u || f == 0x24u) ? ERR_UNSUPPORTED : ERR_FLAGS;
        if (bs != OK || s != want || d.committed()) ++decoderDiff;
        if (s == NEED_MORE) ++cntDecNeed; else if (s == ERR_UNSUPPORTED) ++cntDecUnsupported; else ++cntDecFlags;

        // --- formal encoder plan: OK only for 0x01/0x15; other profiles ERR_ARG ---
        EncodePlan ep;
        Status ps = RowEncoder::plan((Profile)(uint8_t)f, 8u, 8u, true, 0u, &ep);
        const bool planOk = ps == OK;
        const bool wantPlanOk = (f == 0x01u || f == 0x15u);
        if (planOk != wantPlanOk) ++planDiff;
        if (!planOk && ps != ERR_ARG) ++planDiff;

        // --- formal encoder begin: same rejection code contract ---
        DummySink ds; ds.n = 0;
        ByteSink sink = {&ds, dummyWrite};
        static uint8_t hist[kHistoryBytes];
        static uint8_t pstage[kPrefixStageBytes];
        EncodeWorkspace ews;
        ews.history = hist; ews.historyCapacity = sizeof hist;
        ews.prefixStage = pstage; ews.prefixStageCapacity = sizeof pstage;
        RowEncoder enc;
        Status bstatus = enc.begin((Profile)(uint8_t)f, 8u, 8u, sink, ews, true);
        if (wantPlanOk ? (bstatus != OK) : (bstatus != ERR_ARG)) ++beginDiff;
        if (!wantPlanOk) { if (ds.n != 0u) ++beginDiff; }

        // --- separate RGB/RGBA entry: 0x00/0x24 parse; 0x01/0x15 unsupported; rest flags ---
        RgbStreamDecoder rd;
        uint8_t rbuf[64];
        RgbDecodeWorkspace rws;
        rws.output = rbuf; rws.outputCapacity = sizeof rbuf;
        rws.inputScratch = scratch; rws.inputScratchCapacity = sizeof scratch;
        Status rbs = rd.begin(rws, DecodeWholeRaw);
        Status rs = rd.feed(hdr, 5u);
        const Status rwant = (f == 0x00u || f == 0x24u) ? NEED_MORE :
                             (f == 0x01u || f == 0x15u) ? ERR_UNSUPPORTED : ERR_FLAGS;
        if (rbs != OK || rs != rwant || rd.committed()) ++rgbDecDiff;
        RgbEncodePlan rp;
        Status rps = RgbRowEncoder::plan((RgbProfile)(uint8_t)f, 8u, 8u, 0u, &rp);
        if ((rps == OK) != (f == 0x00u || f == 0x24u)) ++rgbPlanDiff;
        if (rps != OK && rps != ERR_ARG) ++rgbPlanDiff;

        if (csv) std::fprintf(csv, "0x%02X,%s,%s,%d,%s,%d,%s,%s,%s,%s\n", f, statusName(s), statusName(want),
                              d.committed() ? 1 : 0, statusName(ps), planOk ? 1 : 0, statusName(bstatus),
                              statusName(rs), statusName(rwant), statusName(rps));
    }
    if (csv) std::fclose(csv);
    std::printf("decoder_need_more=%d decoder_unsupported=%d decoder_flags=%d\n", cntDecNeed, cntDecUnsupported, cntDecFlags);
    std::printf("header_classification_differences=%d\n", decoderDiff);
    std::printf("encoder_plan_differences=%d\n", planDiff);
    std::printf("encoder_begin_differences=%d\n", beginDiff);
    std::printf("rgb_decoder_classification_differences=%d\n", rgbDecDiff);
    std::printf("rgb_encoder_plan_differences=%d\n", rgbPlanDiff);
    return (decoderDiff || planDiff || beginDiff || rgbDecDiff || rgbPlanDiff) ? 1 : 0;
}
