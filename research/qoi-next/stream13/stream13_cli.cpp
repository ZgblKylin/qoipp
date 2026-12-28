// stream13_cli: small file helper for smoke tests / manual reproduction.
#include "stream13_codec.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
using namespace stream13;

static bool readAll(const char* p, std::vector<uint8_t>& v) {
    FILE* f = std::fopen(p, "rb"); if (!f) return false;
    std::fseek(f, 0, SEEK_END); long n = std::ftell(f); std::rewind(f);
    v.resize((size_t)(n < 0 ? 0 : n));
    bool ok = n <= 0 || std::fread(v.data(), 1, (size_t)n, f) == (size_t)n;
    std::fclose(f); return ok;
}
struct Sink { uint8_t* p; size_t cap, pos; };
static bool writeSink(void* c, const uint8_t* d, size_t n) {
    Sink* s = (Sink*)c; if (n > s->cap - s->pos) return false;
    std::memcpy(s->p + s->pos, d, n); s->pos += n; return true;
}
int main(int argc, char** argv) {
    if (argc >= 7 && std::strcmp(argv[1], "encode") == 0) {
        const unsigned flags = (unsigned)std::strtoul(argv[2], nullptr, 16);
        const uint32_t w = (uint32_t)std::strtoul(argv[3], nullptr, 10);
        const uint32_t h = (uint32_t)std::strtoul(argv[4], nullptr, 10);
        std::vector<uint8_t> raw; if (!readAll(argv[5], raw)) return 2;
        const bool staged = argc < 8 || std::atoi(argv[7]) != 0;
        const size_t ostage = argc >= 9 ? (size_t)std::strtoul(argv[8], nullptr, 10) : 0u;
        const Profile p = (Profile)(uint8_t)flags;
        EncodePlan plan; if (RowEncoder::plan(p, w, h, staged, ostage, &plan) != OK) return 3;
        void* blk = nullptr; if (posix_memalign(&blk, plan.alignment, plan.totalBytes) != 0) return 4;
        EncodeWorkspace ws; ws.history = (uint8_t*)blk + plan.historyOffset; ws.historyCapacity = plan.historyBytes;
        ws.prefixStage = staged ? (uint8_t*)blk + plan.prefixStageOffset : nullptr; ws.prefixStageCapacity = plan.prefixStageBytes;
        ws.outputStage = ostage ? (uint8_t*)blk + plan.outputStageOffset : nullptr; ws.outputStageCapacity = plan.outputStageBytes;
        std::vector<uint8_t> out(raw.size() * 2u + 1024u + 65536u);
        Sink s; s.p = out.data(); s.cap = out.size(); s.pos = 0; ByteSink sink = {&s, writeSink};
        RowEncoder* e = RowEncoder::attach(blk, plan.totalBytes, plan);
        Status st = e->begin(p, w, h, sink, ws, staged);
        const uint32_t cw = (w + 1) / 2, ch = (h + 1) / 2;
        const uint32_t pws[4] = {w, cw, cw, w}, phs[4] = {h, ch, ch, h};
        const int planes = (p == Profile_I420_0x01) ? 3 : 4;
        size_t off = 0;
        for (int c = 0; st == OK && c < planes; ++c) {
            for (uint32_t y = 0; st == OK && y < phs[c]; ++y) {
                st = e->push_row(raw.data() + off + (size_t)y * pws[c], pws[c]);
            }
            off += (size_t)pws[c] * phs[c];
        }
        if (st == OK) st = e->finish();
        const EncodeStats stt = e->stats();
        FILE* f = std::fopen(argv[6], "wb"); if (!f) return 5;
        std::fwrite(out.data(), 1, s.pos, f); std::fclose(f);
        std::printf("status=%s out=%zu total=%llu bits=%llu bytes=%llu ext=%llu stagePeak=%llu pad=%llu\n",
            statusName(st), s.pos, (unsigned long long)stt.totalBytes, (unsigned long long)stt.payloadBits,
            (unsigned long long)stt.payloadBytes, (unsigned long long)stt.externalReads,
            (unsigned long long)stt.stageBytesPeak, (unsigned long long)stt.padBits);
        std::free(blk);
        return st == OK ? 0 : 6;
    }
    if (argc == 4 && std::strcmp(argv[1], "decode") == 0) {
        std::vector<uint8_t> stream; if (!readAll(argv[2], stream)) return 2;
        if (stream.size() < 11 || std::memcmp(stream.data(), "QNC2", 4) != 0) return 3;
        const uint8_t fl = stream[4];
        size_t off = 5; uint32_t vals[2] = {0,0};
        for (int k = 0; k < 2; ++k) {
            for (int j = 0; j < 3; ++j) {
                uint8_t b = stream[off++]; vals[k] |= (uint32_t)(b & 0x7F) << (7 * j);
                if (!(b & 0x80)) break;
            }
        }
        const uint64_t rb = rawBytesForFlags(fl, vals[0], vals[1]);
        std::vector<uint8_t> rawout((size_t)rb);
        DecodePlan plan; if (StreamDecoder::plan(DecodeWholeRaw, 0, &plan) != OK) return 4;
        void* blk = nullptr; if (posix_memalign(&blk, plan.alignment, plan.totalBytes) != 0) return 5;
        DecodeWorkspace ws; ws.output = rawout.data(); ws.outputCapacity = rawout.size();
        ws.inputScratch = (uint8_t*)blk + plan.inputScratchOffset; ws.inputScratchCapacity = plan.inputScratchBytes;
        StreamDecoder* d = StreamDecoder::attach(blk, plan.totalBytes, plan);
        Status st = d->begin(ws, DecodeWholeRaw);
        if (st == OK) st = d->feed(stream.data(), stream.size());
        const bool committedBefore = d->committed();
        Status fst = d->finish();
        FILE* f = std::fopen(argv[3], "wb"); if (!f) return 6;
        std::fwrite(rawout.data(), 1, rawout.size(), f); std::fclose(f);
        std::printf("begin=%s feed=%s finish=%s committedBefore=%d committed=%d bytes=%zu bits=%llu\n",
            "?", statusName(st), statusName(fst), committedBefore ? 1 : 0, d->committed() ? 1 : 0, rawout.size(),
            (unsigned long long)d->info().payloadBits);
        std::free(blk);
        return (fst == OK && d->committed()) ? 0 : 7;
    }
    return 1;
}
