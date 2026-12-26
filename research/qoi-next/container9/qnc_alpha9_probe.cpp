// QNA9 (alpha9) -> QNC1 mapping probe: legacy encode/decode, migration, header checks.
#include <cstdio>
#include <cstring>
#include <vector>
#include "qnc_container.hpp"
#include "qnc_legacy.hpp"
#include "qnc_stream.hpp"
#include "../alpha9/qn_rgba9.hpp"
#include "../alpha9/qn_yuva9.hpp"

namespace {
int checks = 0, fails = 0;
void chk(bool ok, const char* label) { ++checks; if (!ok) { ++fails; std::printf("FAIL %s\n", label); } }
bool sink_write(void* ctx, const uint8_t* d, size_t n) {
    auto* v = static_cast<std::vector<uint8_t>*>(ctx);
    v->insert(v->end(), d, d + n);
    return true;
}
struct YSrc : qna9::RowSource {
    const uint8_t* p; size_t pos = 0;
    explicit YSrc(const uint8_t* q) : p(q) {}
    bool read(uint8_t* dst, size_t len) override { std::memcpy(dst, p + pos, len); pos += len; return true; }
};
struct YSink : qna9::ByteSink {
    std::vector<uint8_t>* out;
    explicit YSink(std::vector<uint8_t>* o) : out(o) {}
    bool write(const uint8_t* d, size_t len) override { out->insert(out->end(), d, d + len); return true; }
};
}

int main() {
    // ---- RGBA32 ----
    {
        const uint32_t w = 19, h = 3;
        std::vector<uint8_t> raw((size_t)w * h * 4u);
        for (uint32_t y = 0; y < h; ++y)
            for (uint32_t x = 0; x < w; ++x) {
                uint8_t* p = raw.data() + ((size_t)y * w + x) * 4u;
                p[0] = (uint8_t)(x * 17 + y * 5);
                p[1] = (uint8_t)(x * 3 + y * 11);
                p[2] = (uint8_t)(x * 7 + y * 13);
                p[3] = (uint8_t)((x + y) % 5 == 0 ? 255 : (x * 9 + y) & 255);
            }
        std::vector<uint8_t> old;
        qna9::Encoder enc;
        qna9::Sink sink{&old, sink_write};
        qna9::Status st = enc.begin(sink, w, h);
        for (uint32_t y = 0; st == qna9::OK && y < h; ++y)
            st = enc.push_row(raw.data() + (size_t)y * w * 4u, w * 4u);
        if (st == qna9::OK) st = enc.finish();
        chk(st == qna9::OK, "qna9 RGBA encode");
        std::vector<uint8_t> dec(raw.size(), 0); size_t raw_len = 0;
        st = qna9::decode_rgba9(old.data(), old.size(), dec.data(), dec.size(), &raw_len);
        chk(st == qna9::OK && dec == raw, "qna9 RGBA legacy roundtrip");
        std::vector<uint8_t> q;
        qnc::Status ms = qnc::migrate_qna9_v1(old.data(), old.size(), &q);
        chk(ms == qnc::OK, "migrate QNA9 RGBA");
        chk(q.size() == old.size(), "QNA9 RGBA size preserved");
        qnc::Header hd;
        chk(qnc::parse_header(q.data(), &hd) == qnc::OK, "QNC1 RGBA header parse");
        chk(hd.layout == qnc::LAYOUT_RGB24 && hd.flags == qnc::make_flags(qnc::SYNTAX_RGBA9_V1, true),
            "QNC1 RGBA layout/flags");
        chk(qnc::syntax_of(hd.flags) == 3 && (hd.flags & qnc::kFlagAlpha), "QNC1 RGBA syntax=3+alpha");
        chk(qnc::get64le(q.data() + q.size() - 12) == qnc::get64le(old.data() + old.size() - 12),
            "QNA9 RGBA payload_bits preserved");
        chk(std::memcmp(q.data() + 20, old.data() + 20, old.size() - 32) == 0, "QNA9 RGBA payload bytes preserved");
        chk(qnc::get32le(q.data() + q.size() - 4) == qnc::crc32_ieee(q.data(), q.size() - 4),
            "QNC1 RGBA tail CRC coverage");
        // Valid container but this streaming prototype has no alpha parser yet.
        std::vector<uint8_t> out(raw.size(), 0);
        qnc::StreamDecoder sd(out.data(), out.size());
        qnc::Status fs = sd.feed(q.data(), q.size());
        chk(fs == qnc::ERR_UNSUPPORTED && sd.failure_offset() == 8, "alpha container explicitly unsupported in stream prototype");
        // Legacy magic rejected by unified decoder.
        qnc::StreamDecoder legacy(out.data(), out.size());
        chk(legacy.feed(old.data(), old.size()) == qnc::ERR_LEGACY, "QNA9 legacy magic rejected as ERR_LEGACY");
        // Negative: alter QNA9 alpha flags / payload / header CRC.
        std::vector<uint8_t> mut = old;
        mut[6] = 0; qnc::put32le(mut.data() + 16, qnc::crc32_ieee(mut.data(), 16));
        chk(qnc::migrate_qna9_v1(mut.data(), mut.size(), &q) == qnc::ERR_FLAGS, "QNA9 flags=0 rejected");
        mut = old; mut[20] ^= 1; chk(qnc::migrate_qna9_v1(mut.data(), mut.size(), &q) == qnc::ERR_CRC, "QNA9 payload flip rejected");
        mut.assign(old.begin(), old.end() - 1); chk(qnc::migrate_qna9_v1(mut.data(), mut.size(), &q) != qnc::OK, "QNA9 truncation rejected");
        std::printf("RGBA old=%zu qnc=%zu payload_bits=%llu\n", old.size(), q.size(),
                    (unsigned long long)qnc::get64le(q.data() + q.size() - 12));
    }
    // ---- YUVA420P ----
    {
        const uint32_t w = 19, h = 5;
        const uint32_t cw = (w + 1) / 2, ch = (h + 1) / 2;
        std::vector<uint8_t> raw((size_t)w * h + 2u * cw * ch + (size_t)w * h);
        for (size_t i = 0; i < (size_t)w * h; ++i) raw[i] = (uint8_t)((i * 7 + i / w) & 255);
        uint8_t* U = raw.data() + (size_t)w * h;
        uint8_t* V = U + (size_t)cw * ch;
        uint8_t* A = V + (size_t)cw * ch;
        for (size_t i = 0; i < (size_t)cw * ch; ++i) { U[i] = (uint8_t)(128 + (int)(i % 9) - 4); V[i] = (uint8_t)(60 + i * 3); }
        for (size_t i = 0; i < (size_t)w * h; ++i) A[i] = (uint8_t)((i * 11) & 255);
        std::vector<uint8_t> old;
        YSrc src(raw.data()); YSink sink(&old);
        qna9::Status st = qna9::encodeYuva9(w, h, src, sink);
        chk(st == qna9::OK, "qna9 YUVA encode");
        std::vector<uint8_t> dec(raw.size(), 0); size_t raw_len = 0;
        st = qna9::decodeYuva9(old.data(), old.size(), dec.data(), dec.size(), &raw_len);
        chk(st == qna9::OK && dec == raw, "qna9 YUVA legacy roundtrip");
        std::vector<uint8_t> q;
        qnc::Status ms = qnc::migrate_qna9_v1(old.data(), old.size(), &q);
        chk(ms == qnc::OK, "migrate QNA9 YUVA");
        chk(q.size() == old.size(), "QNA9 YUVA size preserved");
        qnc::Header hd;
        chk(qnc::parse_header(q.data(), &hd) == qnc::OK, "QNC1 YUVA header parse");
        chk(hd.layout == qnc::LAYOUT_I420 && hd.flags == qnc::make_flags(qnc::SYNTAX_YUVA9_V1, true),
            "QNC1 YUVA layout/flags");
        chk(qnc::syntax_of(hd.flags) == 4 && (hd.flags & qnc::kFlagAlpha), "QNC1 YUVA syntax=4+alpha");
        chk(qnc::get64le(q.data() + q.size() - 12) == qnc::get64le(old.data() + old.size() - 12),
            "QNA9 YUVA payload_bits preserved");
        chk(std::memcmp(q.data() + 20, old.data() + 20, old.size() - 32) == 0, "QNA9 YUVA payload bytes preserved");
        chk(qnc::get32le(q.data() + q.size() - 4) == qnc::crc32_ieee(q.data(), q.size() - 4),
            "QNC1 YUVA tail CRC coverage");
        std::vector<uint8_t> out(raw.size(), 0);
        qnc::StreamDecoder sd(out.data(), out.size());
        chk(sd.feed(q.data(), q.size()) == qnc::ERR_UNSUPPORTED && sd.failure_offset() == 8,
            "alpha YUVA container explicitly unsupported in stream prototype");
        qnc::StreamDecoder legacy(out.data(), out.size());
        chk(legacy.feed(old.data(), old.size()) == qnc::ERR_LEGACY, "QNA9 YUVA legacy magic rejected");
        std::printf("YUVA old=%zu qnc=%zu payload_bits=%llu\n", old.size(), q.size(),
                    (unsigned long long)qnc::get64le(q.data() + q.size() - 12));
    }
    std::printf("ALPHA9 checks=%d failures=%d\n", checks, fails);
    return fails == 0 ? 0 : 1;
}
