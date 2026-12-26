// QNC1 container / streaming decoder self-test (deterministic, no external data).
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "qnc_container.hpp"
#include "qnc_legacy.hpp"
#include "qnc_stream.hpp"
#include "../yuv8/src/yuv8_codec.hpp"
#include "../yuv9/src/yuv9_codec.hpp"

namespace {
int g_checks = 0, g_fail = 0;
void check(bool ok, const std::string& label) {
    ++g_checks;
    if (!ok) { ++g_fail; std::printf("FAIL %s\n", label.c_str()); }
}

struct VecSink8 : yuv8::ByteSink {
    std::vector<uint8_t>* out;
    explicit VecSink8(std::vector<uint8_t>* o) : out(o) {}
    void write(const uint8_t* d, size_t n) override { out->insert(out->end(), d, d + n); }
};
struct VecSink9 : yuv9::ByteSink {
    std::vector<uint8_t>* out;
    explicit VecSink9(std::vector<uint8_t>* o) : out(o) {}
    void write(const uint8_t* d, size_t n) override { out->insert(out->end(), d, d + n); }
};
struct Src8 : yuv8::RowSource {
    const uint8_t* p = nullptr;
    size_t pos = 0;
    void read(uint8_t* d, size_t n) override { std::memcpy(d, p + pos, n); pos += n; }
};
struct Src9 : yuv9::RowSource {
    const uint8_t* p = nullptr;
    size_t pos = 0;
    void read(uint8_t* d, size_t n) override { std::memcpy(d, p + pos, n); pos += n; }
};
struct DecodeSink8 : yuv8::ByteSink {
    std::vector<uint8_t>* out;
    explicit DecodeSink8(std::vector<uint8_t>* o) : out(o) {}
    void write(const uint8_t* d, size_t n) override { out->insert(out->end(), d, d + n); }
};
struct DecodeSink9 : yuv9::ByteSink {
    std::vector<uint8_t>* out;
    explicit DecodeSink9(std::vector<uint8_t>* o) : out(o) {}
    void write(const uint8_t* d, size_t n) override { out->insert(out->end(), d, d + n); }
};

bool rgb_sink_write(void* ctx, const uint8_t* d, size_t n) {
    auto* v = static_cast<std::vector<uint8_t>*>(ctx);
    v->insert(v->end(), d, d + n);
    return true;
}

struct Fixture {
    std::string name;
    std::vector<uint8_t> raw, legacy, qnc;
    uint32_t w = 0, h = 0;
    std::string syntax;
};

bool encode_rgb(const std::vector<uint8_t>& raw, uint32_t w, uint32_t h,
                std::vector<uint8_t>* out, qnrgb8::Stats* stats = nullptr) {
    qnrgb8::Encoder enc;
    qnrgb8::Sink sink{out, rgb_sink_write};
    const size_t rb = (size_t)w * 3u;
    qnrgb8::Status st = enc.begin(sink, w, h);
    for (uint32_t y = 0; st == qnrgb8::OK && y < h; ++y)
        st = enc.push_row(raw.data() + (size_t)y * rb, rb);
    if (st == qnrgb8::OK) st = enc.finish();
    if (st != qnrgb8::OK) return false;
    if (stats) *stats = enc.stats();
    return true;
}

bool encode_yuv8(const std::vector<uint8_t>& raw, uint32_t w, uint32_t h,
                 std::vector<uint8_t>* out, yuv8::EncodeStats* stats = nullptr) {
    try {
        Src8 src; src.p = raw.data();
        VecSink8 sink(out);
        const yuv8::EncodeStats st = yuv8::encodeI420(w, h, src, sink);
        if (stats) *stats = st;
        return true;
    } catch (const std::exception& e) { std::printf("encode_yuv8: %s\n", e.what()); return false; }
}
bool decode_yuv8(const std::vector<uint8_t>& stream, std::vector<uint8_t>* out) {
    try {
        DecodeSink8 sink(out);
        yuv8::decodeI420(stream.data(), stream.size(), sink);
        return true;
    } catch (const std::exception& e) { std::printf("decode_yuv8: %s\n", e.what()); return false; }
}
bool encode_yuv9(const std::vector<uint8_t>& raw, uint32_t w, uint32_t h, uint8_t flags,
                 std::vector<uint8_t>* out, yuv9::EncodeStats* stats = nullptr) {
    try {
        Src9 src; src.p = raw.data();
        VecSink9 sink(out);
        const yuv9::EncodeStats st = yuv9::encodeI420(w, h, flags, src, sink);
        if (stats) *stats = st;
        return true;
    } catch (const std::exception& e) { std::printf("encode_yuv9: %s\n", e.what()); return false; }
}
bool decode_yuv9(const std::vector<uint8_t>& stream, std::vector<uint8_t>* out) {
    try {
        DecodeSink9 sink(out);
        yuv9::decodeI420(stream.data(), stream.size(), sink);
        return true;
    } catch (const std::exception& e) { std::printf("decode_yuv9: %s\n", e.what()); return false; }
}

struct Decomp {
    qnc::Status st = qnc::ERR_ARG;
    bool committed = false;
    bool exact = false;
    uint64_t failoff = 0;
    uint64_t bits = 0;
    bool premature_error = false;  // a feed call reported an error before EOF
};

Decomp decode_whole(const std::vector<uint8_t>& q, const std::vector<uint8_t>& raw,
                    uint64_t* raw_cap_override = nullptr) {
    Decomp r;
    std::vector<uint8_t> out(raw.size(), 0xA5);
    const size_t cap = raw_cap_override ? (size_t)*raw_cap_override : out.size();
    qnc::StreamDecoder dec(out.empty() ? nullptr : out.data(), cap);
    qnc::Status st = qnc::NEED_MORE;
    if (!q.empty()) st = dec.feed(q.data(), q.size());
    if (st == qnc::NEED_MORE) st = dec.finish();
    r.st = st; r.committed = dec.committed(); r.failoff = dec.failure_offset();
    r.bits = dec.payload_bits_consumed();
    r.exact = (st == qnc::OK) && r.committed && out.size() == raw.size() &&
              (raw.empty() || std::memcmp(out.data(), raw.data(), raw.size()) == 0);
    return r;
}

struct ChunkInfo { bool ok = false; bool early_err = false; bool committed_before_finish = false; qnc::Status st = qnc::ERR_ARG; };

ChunkInfo decode_chunks(const std::vector<uint8_t>& q, const std::vector<uint8_t>& raw, size_t cs) {
    ChunkInfo ci;
    std::vector<uint8_t> out(raw.size(), 0xA5);
    qnc::StreamDecoder dec(out.empty() ? nullptr : out.data(), out.size());
    qnc::Status st = qnc::NEED_MORE;
    bool saw_end = false;
    for (size_t p = 0; p < q.size(); p += cs) {
        const size_t n = std::min(cs, q.size() - p);
        st = dec.feed(q.data() + p, n);
        if (dec.committed()) ci.committed_before_finish = true;
        if (st != qnc::NEED_MORE) { ci.early_err = true; saw_end = true; break; }
    }
    if (!saw_end) st = dec.finish();
    ci.st = st;
    ci.ok = (st == qnc::OK) && dec.committed() && out.size() == raw.size() &&
            (raw.empty() || std::memcmp(out.data(), raw.data(), raw.size()) == 0);
    return ci;
}

struct NegRow {
    std::string fixture, kind;
    size_t total = 0, cases = 0, rejected = 0, accepted = 0, committed = 0;
    uint64_t min_off = ~0ull, max_off = 0;
    std::string codes;
};
std::vector<NegRow> g_neg;
std::vector<std::string> g_chunk_csv;

std::string code_hist(const std::map<std::string, size_t>& m) {
    std::ostringstream os;
    bool first = true;
    for (const auto& kv : m) {
        if (!first) os << ';';
        os << kv.first << ':' << kv.second;
        first = false;
    }
    return os.str();
}

void bitflip_region(const Fixture& f, size_t begin, size_t end, const std::string& kind,
                    bool check_header, bool check_tail_crc, bool check_tail_bits) {
    NegRow row; row.fixture = f.name; row.kind = kind; row.total = f.qnc.size();
    std::map<std::string, size_t> hist;
    for (size_t b = begin; b < end; ++b) {
        for (int bit = 0; bit < 8; ++bit) {
            std::vector<uint8_t> q = f.qnc;
            q[b] ^= (uint8_t)(1u << bit);
            const Decomp d = decode_whole(q, f.raw);
            ++row.cases;
            if (d.st != qnc::OK || d.committed) ++row.rejected; else ++row.accepted;
            if (d.committed) ++row.committed;
            if (d.failoff < row.min_off) row.min_off = d.failoff;
            if (d.failoff > row.max_off) row.max_off = d.failoff;
            hist[qnc::status_name(d.st)]++;
            if (check_header) {
                check(d.failoff <= 20, f.name + " header flip fails by byte 20");
                check(d.bits == 0, f.name + " header flip starts no payload decode");
                check(d.st != qnc::ERR_CRC, f.name + " header flip not deferred to tail CRC");
            }
            if (check_tail_crc) {
                check(d.st == qnc::ERR_CRC && d.failoff == f.qnc.size() && !d.committed,
                      f.name + " tail-CRC bit detected at final byte");
            }
            if (check_tail_bits) {
                check(d.st == qnc::ERR_BITS && d.failoff == f.qnc.size() - 4 && !d.committed,
                      f.name + " tail payload_bits mismatch after 8 tail bytes");
            }
        }
    }
    row.codes = code_hist(hist);
    if (row.min_off == ~0ull) row.min_off = 0;
    g_neg.push_back(row);
}

void truncation_sweep(const Fixture& f) {
    NegRow row; row.fixture = f.name; row.kind = "truncation"; row.total = f.qnc.size();
    std::map<std::string, size_t> hist;
    for (size_t cut = 0; cut < f.qnc.size(); ++cut) {
        std::vector<uint8_t> q(f.qnc.begin(), f.qnc.begin() + (long)cut);
        const Decomp d = decode_whole(q, f.raw);
        ++row.cases;
        if (d.st != qnc::OK && !d.committed) ++row.rejected; else ++row.accepted;
        if (d.committed) ++row.committed;
        hist[qnc::status_name(d.st)]++;
        if (d.failoff < row.min_off) row.min_off = d.failoff;
        if (d.failoff > row.max_off) row.max_off = d.failoff;
    }
    row.codes = code_hist(hist);
    g_neg.push_back(row);
}

std::vector<uint8_t> mk_rgb_gradient(uint32_t w, uint32_t h) {
    std::vector<uint8_t> raw((size_t)w * h * 3u);
    for (uint32_t y = 0; y < h; ++y)
        for (uint32_t x = 0; x < w; ++x) {
            uint8_t* p = raw.data() + ((size_t)y * w + x) * 3u;
            p[0] = (uint8_t)(x * 17 + y * 5 + 7);
            p[1] = (uint8_t)(x * 3 + y * 11 + 2);
            p[2] = (uint8_t)(x * 7 + y * 13 + 1);
        }
    return raw;
}
std::vector<uint8_t> mk_rgb_sparse(uint32_t w, uint32_t h) {
    std::vector<uint8_t> raw((size_t)w * h * 3u);
    uint32_t seed = 0x1234567u;
    auto rnd = [&]() { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return (uint8_t)(seed & 255); };
    uint8_t pr = 0, pg = 0, pb = 0;
    for (uint32_t y = 0; y < h; ++y)
        for (uint32_t x = 0; x < w; ++x) {
            if ((x + y * 3u) % 7u == 2u) { pr = rnd(); pg = rnd(); pb = rnd(); }
            uint8_t* p = raw.data() + ((size_t)y * w + x) * 3u;
            p[0] = pr; p[1] = pg; p[2] = pb;
        }
    return raw;
}
std::vector<uint8_t> mk_rgb_random(uint32_t w, uint32_t h, uint32_t seed0) {
    std::vector<uint8_t> raw((size_t)w * h * 3u);
    uint32_t seed = seed0 * 2654435761u + 1u;
    for (size_t i = 0; i < raw.size(); ++i) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; raw[i] = (uint8_t)seed; }
    return raw;
}

std::vector<uint8_t> mk_rgb_a() {  // GW8 + COPY_UP + RUN + raw tail
    const uint32_t w = 19, h = 3;
    std::vector<uint8_t> raw = mk_rgb_gradient(w, h);
    for (uint32_t x = 0; x < w; ++x) {
        uint8_t* p = raw.data() + ((size_t)1 * w + x) * 3u;
        const uint8_t* s = raw.data() + x * 3u;
        p[0] = s[0]; p[1] = s[1]; p[2] = s[2];
    }
    const uint8_t* last = raw.data() + ((size_t)1 * w + (w - 1u)) * 3u;
    for (uint32_t x = 0; x < w; ++x) {
        uint8_t* p = raw.data() + ((size_t)2 * w + x) * 3u;
        p[0] = last[0]; p[1] = last[1]; p[2] = last[2];
    }
    return raw;
}

std::vector<uint8_t> mk_yuv(uint32_t w, uint32_t h, int kind, uint32_t seed0) {
    const uint32_t cw = (w + 1) / 2, ch = (h + 1) / 2;
    std::vector<uint8_t> raw((size_t)w * h + 2u * cw * ch, 0);
    uint8_t* Y = raw.data();
    uint8_t* U = Y + (size_t)w * h;
    uint8_t* V = U + (size_t)cw * ch;
    uint32_t seed = seed0 * 747796405u + 2891336453u;
    auto rnd = [&]() { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return (uint8_t)(seed & 255); };
    if (kind == 0) {  // random
        for (size_t i = 0; i < raw.size(); ++i) raw[i] = rnd();
    } else if (kind == 1) {  // structure: gradient, duplicate row, small perturbations, zero rows
        for (uint32_t x = 0; x < w; ++x) Y[x] = (uint8_t)(x * 5 + 3);
        if (h > 1) for (uint32_t x = 0; x < w; ++x) Y[(size_t)w + x] = Y[x];
        if (h > 2) for (uint32_t x = 0; x < w; ++x) Y[2 * (size_t)w + x] = (uint8_t)(Y[(size_t)w + x] + (int)(x % 3u) - 1);
        if (h > 3) for (uint32_t x = 0; x < w; ++x) Y[3 * (size_t)w + x] = 0;
        if (h > 4) for (uint32_t x = 0; x < w; ++x) Y[4 * (size_t)w + x] = 0;
        for (uint32_t y = (h > 5 ? 5u : h); y < h; ++y)
            for (uint32_t x = 0; x < w; ++x) Y[(size_t)y * w + x] = (uint8_t)((x * 13 + y * 29) ^ (x >> 1));
        for (uint32_t y = 0; y < ch; ++y)
            for (uint32_t x = 0; x < cw; ++x) {
                U[(size_t)y * cw + x] = (uint8_t)(128 + (int)(x % 5u) - 2 + y);
                V[(size_t)y * cw + x] = (uint8_t)(60 + x * 3 + y * 7);
            }
    } else {  // sparse small residuals / repeated rows
        for (size_t i = 0; i < (size_t)w * h; ++i) Y[i] = (uint8_t)((i / w) % 2 ? 9 : 7);
        for (uint32_t y = 2; y < h; ++y)
            for (uint32_t x = 0; x < w; ++x) Y[(size_t)y * w + x] = (uint8_t)((x + y) % 6u);
        for (size_t i = 0; i < 2u * cw * ch; ++i) U[i] = (uint8_t)(i % 9u);
    }
    return raw;
}

void add_fixture(std::vector<Fixture>& fs, const std::string& name, std::vector<uint8_t> raw,
                 uint32_t w, uint32_t h, const std::string& syntax) {
    Fixture f; f.name = name; f.raw = std::move(raw); f.w = w; f.h = h; f.syntax = syntax;
    qnc::Status ms = qnc::ERR_ARG;
    if (syntax == "rgb8") {
        qnrgb8::Stats st;
        check(encode_rgb(f.raw, w, h, &f.legacy, &st), name + " legacy encode");
        std::printf("[fixture] %s rgb8 legacy=%zu groups=%llu gw8=%llu mask=%llu run=%llu copy=%llu tailpx=%llu\n",
                    name.c_str(), f.legacy.size(), (unsigned long long)st.groups, (unsigned long long)st.gw8_groups,
                    (unsigned long long)st.mask_groups, (unsigned long long)st.run_groups,
                    (unsigned long long)st.copy_up_groups, (unsigned long long)st.raw_tail_pixels);
        if (name.find("rgbA") == 0)
            check(st.gw8_groups > 0 && st.copy_up_groups > 0 && st.run_groups > 0 && st.raw_tail_pixels > 0,
                  name + " rgb fixture covers GW8/COPY_UP/RUN/tail");
        else
            check(st.mask_groups > 0, name + " rgb fixture covers MASK+QOI");
        ms = qnc::migrate_qnrg_v1(f.legacy.data(), f.legacy.size(), &f.qnc);
    } else if (syntax == "yuv8") {
        yuv8::EncodeStats st;
        check(encode_yuv8(f.raw, w, h, &f.legacy, &st), name + " legacy encode");
        std::vector<uint8_t> dec;
        check(decode_yuv8(f.legacy, &dec) && dec == f.raw, name + " legacy decode");
        std::printf("[fixture] %s yuv8 legacy=%zu bits=%llu up=%llu left=%llu zeroRun=%llu tail=%llu\n",
                    name.c_str(), f.legacy.size(), (unsigned long long)st.payloadBits,
                    (unsigned long long)st.plane[0].upBlocks + st.plane[1].upBlocks + st.plane[2].upBlocks,
                    (unsigned long long)st.plane[0].leftBlocks + st.plane[1].leftBlocks + st.plane[2].leftBlocks,
                    (unsigned long long)st.plane[0].zeroRunBlocks + st.plane[1].zeroRunBlocks + st.plane[2].zeroRunBlocks,
                    (unsigned long long)st.plane[0].tailBlocks + st.plane[1].tailBlocks + st.plane[2].tailBlocks);
        ms = qnc::migrate_qny8_v1(f.legacy.data(), f.legacy.size(), &f.qnc);
    } else {
        yuv9::EncodeStats st;
        check(encode_yuv9(f.raw, w, h, 7, &f.legacy, &st), name + " legacy encode");
        std::vector<uint8_t> dec;
        check(decode_yuv9(f.legacy, &dec) && dec == f.raw, name + " legacy decode");
        uint64_t tag14 = 0, copied = 0, up = 0, tail = 0;
        for (int c = 0; c < 3; ++c) {
            tag14 += st.plane[c].leftTag14 + st.plane[c].upTag14;
            copied += st.plane[c].copiedRows;
            up += st.plane[c].upBlocks;
            tail += st.plane[c].tailBlocks;
        }
        std::printf("[fixture] %s yuv9 flags7 legacy=%zu bits=%llu tag14=%llu copiedRows=%llu up=%llu tail=%llu\n",
                    name.c_str(), f.legacy.size(), (unsigned long long)st.payloadBits,
                    (unsigned long long)tag14, (unsigned long long)copied, (unsigned long long)up,
                    (unsigned long long)tail);
        check(tag14 > 0 && copied > 0 && tail > 0, name + " yuv9 fixture covers tag14/rowcopy/shorttail");
        ms = qnc::migrate_qny9_v2(f.legacy.data(), f.legacy.size(), &f.qnc);
    }
    check(ms == qnc::OK, name + " migration OK");
    fs.push_back(std::move(f));
}

}  // namespace

int main(int argc, char** argv) {
    const std::string outdir = argc > 1 ? argv[1] : "research/qoi-next/container9/results";

    // --- 1. Manual 3x1 fixture, independent CRC values computed from spec. -----
    {
        const uint8_t raw[9] = {0x64,0x32,0x0A,0x65,0x32,0x0C,0x66,0x33,0x0C};
        const uint8_t expect[41] = {
            0x51,0x4e,0x43,0x31,0x01,0x00,0x00,0x00,0x03,0x00,0x00,0x00,0x01,0x00,0x00,0x00,0xc1,0xbb,0xa3,0xe7,
            0x64,0x32,0x0a,0x65,0x32,0x0c,0x66,0x33,0x0c,
            0x48,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x71,0x13,0xe6,0x1d};
        std::vector<uint8_t> old, q;
        qnrgb8::Encoder enc;
        qnrgb8::Sink sink{&old, rgb_sink_write};
        qnrgb8::Status st = enc.begin(sink, 3, 1);
        st = st == qnrgb8::OK ? enc.push_row(raw, 9) : st;
        st = st == qnrgb8::OK ? enc.finish() : st;
        check(st == qnrgb8::OK, "manual QNRG encode");
        check(qnc::migrate_qnrg_v1(old.data(), old.size(), &q) == qnc::OK, "manual migration");
        check(q.size() == sizeof(expect) && std::memcmp(q.data(), expect, sizeof(expect)) == 0, "manual QNC1 41B fixture");
        check(qnc::crc32_ieee(expect, 16) == 0xe7a3bbc1u, "independent header CRC value");
        check(qnc::crc32_ieee(expect, 37) == 0x1de61371u, "independent tail CRC value");
        std::vector<uint8_t> rawv(raw, raw + 9), out(9, 0);
        qnc::StreamDecoder dec(out.data(), out.size());
        check(dec.feed(q.data(), q.size()) == qnc::NEED_MORE, "manual feed needs finish");
        check(!dec.committed(), "manual not committed before finish");
        check(dec.finish() == qnc::OK && dec.committed() && out == rawv, "manual stream decode exact");
        check(dec.feed(q.data(), 1) == qnc::ERR_TRAILING, "feed after commit rejected");
        // Legacy magic rejection.
        qnc::StreamDecoder legacy_dec(out.data(), out.size());
        check(legacy_dec.feed(old.data(), old.size()) == qnc::ERR_LEGACY, "legacy QNRG rejected in stream");
        check(legacy_dec.failure_offset() == 4, "legacy QNRG rejected at magic");
        qnc::Header h;
        check(qnc::parse_header(old.data(), &h) == qnc::ERR_LEGACY, "legacy QNRG rejected by parse_header");
    }

    // --- 2. Build fixtures (legacy encode + migrate) ----------------------------
    std::vector<Fixture> fs;
    add_fixture(fs, "rgbA-struct", mk_rgb_a(), 19, 3, "rgb8");
    add_fixture(fs, "rgbB-sparse", mk_rgb_sparse(19, 2), 19, 2, "rgb8");
    add_fixture(fs, "yuv8A-struct", mk_yuv(36, 6, 1, 3), 36, 6, "yuv8");
    add_fixture(fs, "yuv8B-rand", mk_yuv(21, 4, 0, 11), 21, 4, "yuv8");
    add_fixture(fs, "yuv9A-struct", mk_yuv(35, 5, 1, 5), 35, 5, "yuv9");
    add_fixture(fs, "yuv9B-sparse", mk_yuv(35, 5, 2, 9), 35, 5, "yuv9");
    // Check that stride/tail/feature variety exists: print fixture sizes.
    for (const Fixture& f : fs) {
        qnc::Header h;
        check(qnc::parse_header(f.qnc.data(), &h) == qnc::OK, f.name + " QNC1 header ok");
        check(f.qnc.size() == f.legacy.size(), f.name + " QNC1 keeps 32B overhead");
        const qnc::Tail t = qnc::read_tail(f.qnc.data() + f.qnc.size() - 12);
        check(t.payload_bits % 8u == 0 || (f.qnc[f.qnc.size() - 13] >> (t.payload_bits % 8u)) == 0, f.name + " zero padding");
        check(t.crc32 == qnc::crc32_ieee(f.qnc.data(), f.qnc.size() - 4), f.name + " tail CRC covers header+payload+tail bits");
    }

    // --- 3. Chunk invariance, commit timing ------------------------------------
    {
        std::ofstream cc(outdir + "/streaming_chunks.csv");
        cc << "fixture,syntax,bytes,chunk_size,ok,early_error,committed_before_finish\n";
        for (const Fixture& f : fs) {
            const size_t sizes[] = {1, 2, 3, 5, 7, 13, 64, 257, 4096, f.qnc.size()};
            for (size_t cs : sizes) {
                if (cs == 0) continue;
                const ChunkInfo ci = decode_chunks(f.qnc, f.raw, cs);
                check(ci.ok, f.name + " chunk=" + std::to_string(cs) + " exact+commit");
                check(!ci.early_err, f.name + " chunk=" + std::to_string(cs) + " feed stays NEED_MORE");
                check(!ci.committed_before_finish, f.name + " chunk=" + std::to_string(cs) + " commit only at finish");
                cc << f.name << ',' << f.syntax << ',' << f.qnc.size() << ',' << cs << ',' << (ci.ok ? 1 : 0) << ','
                   << (ci.early_err ? 1 : 0) << ',' << (ci.committed_before_finish ? 1 : 0) << '\n';
            }
            // Exhaustive one-byte feed: commit must stay false until finish.
            std::vector<uint8_t> out(f.raw.size(), 0xA5);
            qnc::StreamDecoder dec(out.data(), out.size());
            bool ok = true, committed_early = false;
            for (size_t p = 0; p < f.qnc.size(); ++p) {
                if (dec.feed(f.qnc.data() + p, 1) != qnc::NEED_MORE) { ok = false; break; }
                if (dec.committed()) committed_early = true;
            }
            if (ok) ok = dec.finish() == qnc::OK && dec.committed() && out == f.raw;
            check(ok && !committed_early, f.name + " byte-by-byte commit at end only");
        }
        cc.close();
    }

    // --- 4. Exhaustive truncation and bit-flip rejection -----------------------
    for (const Fixture& f : fs) {
        truncation_sweep(f);
        const size_t n = f.qnc.size();
        bitflip_region(f, 0, 20, "bitflip_header", true, false, false);
        bitflip_region(f, 20, n - 12, "bitflip_payload", false, false, false);
        bitflip_region(f, n - 12, n - 4, "bitflip_tail_bits", false, false, true);
        bitflip_region(f, n - 4, n, "bitflip_tail_crc", false, true, false);
    }
    for (const NegRow& r : g_neg) {
        check(r.accepted == 0 && r.committed == 0 && r.rejected == r.cases,
              r.fixture + " " + r.kind + " all rejected & never committed");
    }
    {
        std::ofstream ng(outdir + "/negative_tests.csv");
        ng << "fixture,kind,total_bytes,cases,rejected,accepted,committed,min_fail_offset,max_fail_offset,error_codes\n";
        for (const NegRow& r : g_neg)
            ng << r.fixture << ',' << r.kind << ',' << r.total << ',' << r.cases << ',' << r.rejected << ','
               << r.accepted << ',' << r.committed << ',' << r.min_off << ',' << r.max_off << ',' << r.codes << '\n';
        ng.close();
    }

    // --- 5. Header / API negative semantics ------------------------------------
    {
        auto mk_header = [](uint8_t layout, uint16_t flags, uint32_t w, uint32_t h, uint8_t ver) {
            std::vector<uint8_t> b(20, 0);
            std::memcpy(b.data(), qnc::kMagic, 4);
            b[4] = ver; b[5] = layout; qnc::put16le(b.data() + 6, flags);
            qnc::put32le(b.data() + 8, w); qnc::put32le(b.data() + 12, h);
            qnc::put32le(b.data() + 16, qnc::crc32_ieee(b.data(), 16));
            return b;
        };
        auto try_header = [](const std::vector<uint8_t>& hdr, size_t cap) {
            std::vector<uint8_t> out(std::max<size_t>(cap, 1), 0);
            qnc::StreamDecoder dec(cap ? out.data() : nullptr, cap);
            qnc::Status st = dec.feed(hdr.data(), hdr.size());
            return std::pair<qnc::Status, uint64_t>(st, dec.failure_offset());
        };
        {
            auto h = mk_header(0, 0, 3, 1, 2);
            auto r = try_header(h, 9);
            check(r.first == qnc::ERR_VERSION && r.second == 5, "bad version at byte5");
            h = mk_header(7, 0, 3, 1, 1); r = try_header(h, 9);
            check(r.first == qnc::ERR_LAYOUT && r.second == 6, "bad layout at byte6");
            h = mk_header(0, 0x0080, 3, 1, 1); r = try_header(h, 9);
            check(r.first == qnc::ERR_FLAGS && r.second == 8, "reserved flag bit rejected at byte8");
            h = mk_header(0, 0x0001, 3, 1, 1); r = try_header(h, 12);
            check(r.first == qnc::ERR_FLAGS && r.second == 8, "alpha flag rejected without alpha syntax");
            h = mk_header(0, qnc::make_flags(1), 3, 1, 1); r = try_header(h, 9);
            check(r.first == qnc::ERR_FLAGS && r.second == 8, "syntax/layout mismatch rejected");
            h = mk_header(1, qnc::make_flags(0), 3, 1, 1); r = try_header(h, 9);
            check(r.first == qnc::ERR_FLAGS && r.second == 8, "YUV layout with RGB syntax rejected");
            h = mk_header(0, qnc::make_flags(0, false, (uint8_t)qnc::kFlagShortTail), 3, 1, 1); r = try_header(h, 9);
            check(r.first == qnc::ERR_FLAGS && r.second == 8, "feature bits with RGB syntax rejected");
            h = mk_header(0, 0, 0, 1, 1); r = try_header(h, 9);
            check(r.first == qnc::ERR_DIMENSIONS && r.second == 20, "zero width rejected after header CRC");
            h = mk_header(0, 0, 65537, 1, 1); r = try_header(h, 12);
            check(r.first == qnc::ERR_LIMIT && r.second == 20, "dimension limit rejected at 20");
            h = mk_header(0, 0, 3, 1, 1); h[16] ^= 1; r = try_header(h, 9);
            check(r.first == qnc::ERR_HEADER_CRC && r.second == 20, "header CRC mismatch at20");
            h = mk_header(0, 0, 3, 1, 1); r = try_header(h, 8);
            check(r.first == qnc::ERR_CAPACITY && r.second == 20, "short output cap at20");
            std::vector<uint8_t> out(9, 0);
            qnc::StreamDecoder dec(nullptr, 9);
            check(dec.feed(h.data(), h.size()) == qnc::ERR_CAPACITY, "null output rejected");
        }
        // trailing / truncated / finish edge cases on rgbA
        const Fixture& f = fs[0];
        {
            std::vector<uint8_t> out(f.raw.size(), 0);
            qnc::StreamDecoder dec(out.data(), out.size());
            check(dec.feed(f.qnc.data(), f.qnc.size()) == qnc::NEED_MORE, "valid full feed NEED_MORE");
            check(!dec.committed(), "no commit before finish");
            uint8_t extra = 0x00;
            check(dec.feed(&extra, 1) == qnc::ERR_TRAILING, "trailing byte rejected");
            check(!dec.committed(), "trailing not committed");
            check(dec.finish() == qnc::ERR_TRAILING, "finish keeps trailing error");
        }
        {
            std::vector<uint8_t> out(f.raw.size(), 0);
            qnc::StreamDecoder dec(out.data(), out.size());
            check(dec.feed(f.qnc.data(), f.qnc.size() - 1) == qnc::NEED_MORE, "truncated tail feed NEED_MORE");
            check(dec.finish() == qnc::ERR_TRUNCATED && !dec.committed(), "truncated tail finish -> ERR_TRUNCATED");
            check(dec.feed(f.qnc.data() + f.qnc.size() - 1, 1) == qnc::ERR_TRUNCATED, "error sticky after truncation");
        }
        {
            std::vector<uint8_t> out(f.raw.size(), 0);
            qnc::StreamDecoder dec(out.data(), out.size());
            check(dec.finish() == qnc::ERR_TRUNCATED, "empty finish -> ERR_TRUNCATED");
            check(dec.feed(nullptr, 0) == qnc::ERR_TRUNCATED, "zero feed keeps error");
        }
        {
            std::vector<uint8_t> out(f.raw.size(), 0);
            qnc::StreamDecoder dec(out.data(), out.size());
            qnc::Status st = qnc::NEED_MORE;
            for (size_t p = 0; p < f.qnc.size(); ++p) st = dec.feed(f.qnc.data() + p, 1);
            check(st == qnc::NEED_MORE, "last byte leaves NEED_MORE until finish");
            check(!dec.committed(), "still uncommitted after last byte");
            check(dec.finish() == qnc::OK && dec.committed(), "finish commits");
            check(dec.feed(nullptr, 0) == qnc::OK, "zero feed after commit returns OK");
            check(dec.finish() == qnc::OK, "repeat finish OK");
        }
    }

    // --- 6. Legacy migration negative checks ------------------------------------
    for (const Fixture& f : fs) {
        std::vector<uint8_t> out;
        std::vector<uint8_t> mut;
        qnc::Status s;
        qnc::StreamDecoder probe(nullptr, 0);
        check(probe.feed(f.legacy.data(), f.legacy.size()) == qnc::ERR_LEGACY, f.name + " legacy magic rejected in stream");
        switch (f.syntax[0] == 'r' ? 0 : (f.syntax == "yuv8" ? 1 : 2)) {
            case 0: {
                mut = f.legacy; mut[8] ^= 1; s = qnc::migrate_qnrg_v1(mut.data(), mut.size(), &out);
                check(s == qnc::ERR_HEADER_CRC, f.name + " legacy header flip -> ERR_HEADER_CRC");
                mut = f.legacy; mut[20] ^= 1; s = qnc::migrate_qnrg_v1(mut.data(), mut.size(), &out);
                check(s == qnc::ERR_CRC, f.name + " legacy payload flip -> ERR_CRC");
                mut.assign(f.legacy.begin(), f.legacy.end() - 1); s = qnc::migrate_qnrg_v1(mut.data(), mut.size(), &out);
                check(s != qnc::OK, f.name + " legacy truncated rejected");
                mut = f.legacy; mut.push_back(0); s = qnc::migrate_qnrg_v1(mut.data(), mut.size(), &out);
                check(s != qnc::OK, f.name + " legacy trailing rejected");
                break;
            }
            case 1: {
                mut = f.legacy; mut[20] ^= 1; s = qnc::migrate_qny8_v1(mut.data(), mut.size(), &out);
                check(s == qnc::ERR_CRC, f.name + " legacy payload flip -> ERR_CRC");
                mut.assign(f.legacy.begin(), f.legacy.end() - 1); s = qnc::migrate_qny8_v1(mut.data(), mut.size(), &out);
                check(s != qnc::OK, f.name + " legacy truncated rejected");
                mut = f.legacy; mut.push_back(0); s = qnc::migrate_qny8_v1(mut.data(), mut.size(), &out);
                check(s != qnc::OK, f.name + " legacy trailing rejected");
                break;
            }
            default: {
                mut = f.legacy; mut[20] ^= 1; s = qnc::migrate_qny9_v2(mut.data(), mut.size(), &out);
                check(s == qnc::ERR_CRC, f.name + " legacy payload flip -> ERR_CRC");
                mut.assign(f.legacy.begin(), f.legacy.end() - 1); s = qnc::migrate_qny9_v2(mut.data(), mut.size(), &out);
                check(s != qnc::OK, f.name + " legacy truncated rejected");
                mut = f.legacy; mut.push_back(0); s = qnc::migrate_qny9_v2(mut.data(), mut.size(), &out);
                check(s != qnc::OK, f.name + " legacy trailing rejected");
                break;
            }
        }
    }

    // --- 7. Shape/pattern roundtrip fuzz ----------------------------------------
    {
        size_t rgb_cases = 0, yuv8_cases = 0, yuv9_cases = 0;
        const uint32_t ws[] = {1, 2, 3, 7, 8, 9, 15, 16, 17, 31, 32, 33, 64, 65};
        const uint32_t hs[] = {1, 2, 3, 5};
        for (uint32_t w : ws) for (uint32_t h : hs) {
            for (int kind = 0; kind < 4; ++kind) {
                std::vector<uint8_t> raw, old, q;
                if (kind == 0) raw = mk_rgb_gradient(w, h);
                else if (kind == 1) raw = mk_rgb_sparse(w, h);
                else if (kind == 2) raw = mk_rgb_random(w, h, w * 131u + h * 7u + 1u);
                else raw.assign((size_t)w * h * 3u, (uint8_t)((w + h) & 255));
                qnrgb8::Status st = qnrgb8::OK;
                qnrgb8::Encoder enc;
                qnrgb8::Sink sink{&old, rgb_sink_write};
                st = enc.begin(sink, w, h);
                for (uint32_t y = 0; st == qnrgb8::OK && y < h; ++y)
                    st = enc.push_row(raw.data() + (size_t)y * w * 3u, w * 3u);
                if (st == qnrgb8::OK) st = enc.finish();
                check(st == qnrgb8::OK, "fuzz rgb encode");
                check(qnc::migrate_qnrg_v1(old.data(), old.size(), &q) == qnc::OK, "fuzz rgb migrate");
                Decomp d = decode_whole(q, raw);
                check(d.exact && d.committed, "fuzz rgb stream decode " + std::to_string(w) + "x" + std::to_string(h));
                ChunkInfo ci = decode_chunks(q, raw, 1);
                check(ci.ok && !ci.committed_before_finish, "fuzz rgb 1byte chunks");
                ++rgb_cases;
            }
            // YUV8: pattern kinds 0 random, 1 structure, 2 sparse
            for (int kind = 0; kind < 3; ++kind) {
                std::vector<uint8_t> raw = mk_yuv(w, h, kind, w * 17u + h * 5u + (uint32_t)kind);
                std::vector<uint8_t> old, q;
                check(encode_yuv8(raw, w, h, &old), "fuzz yuv8 encode");
                check(qnc::migrate_qny8_v1(old.data(), old.size(), &q) == qnc::OK, "fuzz yuv8 migrate");
                Decomp d = decode_whole(q, raw);
                check(d.exact && d.committed, "fuzz yuv8 decode " + std::to_string(w) + "x" + std::to_string(h));
                ChunkInfo ci = decode_chunks(q, raw, 1);
                check(ci.ok && !ci.committed_before_finish, "fuzz yuv8 1byte chunks");
                ++yuv8_cases;
            }
            // YUV9: every feature flags combination, sparse + structured
            for (uint8_t fl = 0; fl < 8; ++fl) {
                std::vector<uint8_t> raw = mk_yuv(w, h, 1 + (fl % 2), w * 29u + h * 3u + fl);
                std::vector<uint8_t> old, q;
                check(encode_yuv9(raw, w, h, fl, &old), "fuzz yuv9 encode");
                qnc::Status ms = qnc::migrate_qny9_v2(old.data(), old.size(), &q);
                check(ms == qnc::OK, "fuzz yuv9 migrate");
                Decomp d = decode_whole(q, raw);
                check(d.exact && d.committed, "fuzz yuv9 decode flags=" + std::to_string(fl));
                if (w <= 17 && h <= 3) {
                    ChunkInfo ci = decode_chunks(q, raw, 1);
                    check(ci.ok && !ci.committed_before_finish, "fuzz yuv9 1byte chunks");
                }
                ++yuv9_cases;
            }
        }
        std::printf("fuzz cases: rgb8=%zu yuv8=%zu yuv9=%zu\n", rgb_cases, yuv8_cases, yuv9_cases);
    }

    std::printf("SELFTEST checks=%d failures=%d\n", g_checks, g_fail);
    return g_fail == 0 ? 0 : 1;
}
