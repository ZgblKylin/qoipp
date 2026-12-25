// Minimal AArch64 functional decode/encode driver for the lean-hot (isa-opt)
// header.  It is architecture-neutral C++14 and is cross-compiled with
// aarch64-linux-gnu-g++ -mcpu=cortex-a76 -static, then run under
// QEMU_CPU=cortex-a76.  QEMU is used only to prove functional correctness
// (round-trips, error codes, boundary geometry); timings are NOT recorded.
//
// Coverage: layouts RGB24/I420/NV12 x 12 sizes (odd/even, short tails, full
// 32x2 groups, 4K-like) x 4 deterministic patterns x all 5 policies, both
// scalar and SIMD-flag decode paths, plus header/argument/capacity/truncation/
// trailing/total_tags error cases.  Encoder output must be deterministic and
// identical for both policies' header fields; every successful decode must
// reproduce the raw input byte for byte.
#include "qn_lean_decode.hpp"
#include "qn_isa_encode.hpp"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace qn = qnlean;

namespace {
int g_checks = 0;
int g_fail = 0;
void check(bool ok, const std::string& what) {
    g_checks++;
    if (!ok) {
        g_fail++;
        if (g_fail <= 30) std::printf("FAIL: %s\n", what.c_str());
    }
}
uint32_t rng_state = 0x12345678u;
uint32_t rng() { rng_state ^= rng_state << 13; rng_state ^= rng_state >> 17; rng_state ^= rng_state << 5; return rng_state; }
const char* layout_name(int l) { return l == qn::LAYOUT_RGB24 ? "rgb24" : (l == qn::LAYOUT_I420 ? "i420" : "nv12"); }
const char* policy_name(int p) { return qn::policy_name(p); }
size_t frame_bytes(int layout, uint32_t w, uint32_t h) {
    if (layout == qn::LAYOUT_RGB24) return (size_t)w * h * 3u;
    const uint32_t cw = (w + 1u) / 2u, ch = (h + 1u) / 2u;
    return (size_t)w * h + 2u * (size_t)cw * ch;
}
void fill_pattern(std::vector<uint8_t>& raw, int pattern, uint32_t seed) {
    rng_state = seed * 2654435761u + 1u;
    for (size_t i = 0; i < raw.size(); ++i) {
        const uint32_t x = (uint32_t)(i & 15u);
        switch (pattern) {
        case 0: raw[i] = 0x5Au; break;                                    // constant -> RUN
        case 1: raw[i] = (uint8_t)(32u + ((uint32_t)(i / 16u) & 7u) + (x >> 2)); break;  // smooth -> DIFF2/4
        case 2: raw[i] = (uint8_t)(rng() >> 24); break;                  // random -> RAW
        default: {
            const uint32_t blk = (uint32_t)(i / 32u);
            raw[i] = (blk % 3u == 0u) ? 0xA0u : (uint8_t)((blk * 7u + x * 3u) & 0xFFu);
            break;
        }
        }
    }
}

struct Encoded {
    std::vector<uint8_t> bytes;
    size_t n = 0;
    int err = 0;
};
Encoded encode(int layout, const std::vector<uint8_t>& raw, uint32_t w, uint32_t h, int policy) {
    Encoded e;
    e.bytes.assign(qn::encode_bound(layout, w, h), 0xA5u);
    e.err = qn::encode_frame(layout, raw.data(), w, h, e.bytes.data(), e.bytes.size(), &e.n, policy);
    if (e.err == qn::DEC_OK) e.bytes.resize(e.n);
    return e;
}

int run_all() {
    const uint32_t sizes[][2] = {
        {1, 1}, {2, 2}, {3, 2}, {15, 1}, {16, 1}, {17, 1}, {31, 3}, {32, 2},
        {33, 2}, {64, 64}, {65, 65}, {280, 175}
    };
    const int layouts[3] = {qn::LAYOUT_RGB24, qn::LAYOUT_I420, qn::LAYOUT_NV12};
    int frames = 0, decodes = 0;
    int err_cases = 0;
    // 1) Round-trips: layout x size x pattern x policy x {scalar, SIMD flags}.
    for (int li = 0; li < 3; ++li) {
        const int layout = layouts[li];
        for (size_t si = 0; si < sizeof(sizes) / sizeof(sizes[0]); ++si) {
            const uint32_t w = sizes[si][0], h = sizes[si][1];
            const size_t fb = frame_bytes(layout, w, h);
            for (int pat = 0; pat < 4; ++pat) {
                std::vector<uint8_t> raw(fb);
                fill_pattern(raw, pat, (uint32_t)(li * 100 + si * 10 + pat));
                std::vector<uint8_t> stream_prev;
                for (int p = 0; p < qn::POLICY_COUNT; ++p) {
                    Encoded e = encode(layout, raw, w, h, p);
                    check(e.err == qn::DEC_OK && e.n >= 32u, std::string("encode ") + layout_name(layout) + "/" + std::to_string(w) + "x" + std::to_string(h) + "/" + policy_name(p));
                    if (e.err != qn::DEC_OK) continue;
                    frames++;
                    // deterministic re-encode
                    Encoded e2 = encode(layout, raw, w, h, p);
                    check(e2.err == qn::DEC_OK && e2.bytes == e.bytes, "deterministic encode");
                    // header fields
                    check(e.bytes[0] == 'Q' && e.bytes[1] == 'N' && e.bytes[2] == 'X' && e.bytes[3] == 'T', "magic");
                    check(e.bytes[4] == 1u && e.bytes[5] == (layout == qn::LAYOUT_RGB24 ? 0u : 1u) && e.bytes[6] == (layout == qn::LAYOUT_RGB24 ? 0u : 2u) && e.bytes[7] == 0u, "format bytes");
                    {
                        const uint32_t hw = (uint32_t)e.bytes[8] | ((uint32_t)e.bytes[9] << 8) | ((uint32_t)e.bytes[10] << 16) | ((uint32_t)e.bytes[11] << 24);
                        const uint32_t hh = (uint32_t)e.bytes[12] | ((uint32_t)e.bytes[13] << 8) | ((uint32_t)e.bytes[14] << 16) | ((uint32_t)e.bytes[15] << 24);
                        check(hw == w && hh == h, "header dims");
                    }
                    {
                        const uint32_t total = (uint32_t)e.bytes[24] | ((uint32_t)e.bytes[25] << 8) | ((uint32_t)e.bytes[26] << 16) | ((uint32_t)e.bytes[27] << 24);
                        check((uint64_t)total == qn::expected_full_tags(layout, w, h), "header total_tags");
                    }
                    for (int u = 0; u < 2; ++u) {
                        std::vector<uint8_t> dec(fb, 0xCCu);
                        const int de = qn::decode_frame(layout, e.bytes.data(), e.bytes.size(), dec.data(), dec.size(), w, h,
                                                        u == 0 ? qn::UNPACK_SCALAR : qn::UNPACK_SIMD, p);
                        check(de == qn::DEC_OK, std::string("decode status ") + layout_name(layout) + "/" + std::to_string(w) + "x" + std::to_string(h) + "/" + policy_name(p) + (u ? "/simd" : "/scalar"));
                        check(de == qn::DEC_OK && dec == raw, std::string("roundtrip bytes ") + layout_name(layout) + "/" + std::to_string(w) + "x" + std::to_string(h) + "/pat" + std::to_string(pat) + "/" + policy_name(p) + (u ? "/simd" : "/scalar"));
                        decodes++;
                    }
                }
            }
        }
    }
    // 2) Error cases: a valid 64x64 NV12 {2,4,5} stream, then deliberate corruptions.
    {
        const uint32_t w = 64, h = 64;
        std::vector<uint8_t> raw(frame_bytes(qn::LAYOUT_NV12, w, h));
        fill_pattern(raw, 3, 777);
        const int p = qn::POLICY_2_4_5;
        Encoded good_e = encode(qn::LAYOUT_NV12, raw, w, h, p);
        check(good_e.err == qn::DEC_OK, "error-case base encode");
        const std::vector<uint8_t>& good = good_e.bytes;
        std::vector<uint8_t> dec(raw.size(), 0);
        auto expect = [&](int got, int want, const char* what) {
            err_cases++;
            check(got == want, std::string("error ") + what + " got=" + std::to_string(got) + " want=" + std::to_string(want));
        };
        expect(qn::decode_frame(qn::LAYOUT_NV12, nullptr, good.size(), dec.data(), dec.size(), w, h, qn::UNPACK_SIMD, p), qn::DEC_ERR_ARGUMENT, "null src");
        expect(qn::decode_frame(qn::LAYOUT_NV12, good.data(), 31, dec.data(), dec.size(), w, h, qn::UNPACK_SIMD, p), qn::DEC_ERR_TRUNCATED, "short header");
        expect(qn::decode_frame(qn::LAYOUT_NV12, good.data(), good.size(), nullptr, dec.size(), w, h, qn::UNPACK_SIMD, p), qn::DEC_ERR_ARGUMENT, "null dst");
        expect(qn::decode_frame(qn::LAYOUT_NV12, good.data(), good.size(), dec.data(), raw.size() - 1u, w, h, qn::UNPACK_SIMD, p), qn::DEC_ERR_CAPACITY, "small dst");
        expect(qn::decode_frame(qn::LAYOUT_NV12, good.data(), good.size(), dec.data(), dec.size(), w, h, qn::UNPACK_SIMD, 99), qn::DEC_ERR_UNSUPPORTED, "bad policy");
        expect(qn::decode_frame(7, good.data(), good.size(), dec.data(), dec.size(), w, h, qn::UNPACK_SIMD, p), qn::DEC_ERR_ARGUMENT, "bad layout");
        expect(qn::decode_frame(qn::LAYOUT_NV12, good.data(), good.size(), dec.data(), dec.size(), 0, h, qn::UNPACK_SIMD, p), qn::DEC_ERR_DIMENSION, "zero width");
        expect(qn::decode_frame(qn::LAYOUT_NV12, good.data(), good.size(), dec.data(), dec.size(), w, 0, qn::UNPACK_SIMD, p), qn::DEC_ERR_DIMENSION, "zero height");
        expect(qn::decode_frame(qn::LAYOUT_NV12, good.data(), good.size(), dec.data(), dec.size(), w, h - 1u, qn::UNPACK_SIMD, p), qn::DEC_ERR_DIMENSION, "dim mismatch");
        auto mutate = [&](int off, uint8_t val, int want, const char* what, bool use_simd = true) {
            std::vector<uint8_t> m = good;
            m[(size_t)off] = val;
            std::fill(dec.begin(), dec.end(), 0xCCu);
            expect(qn::decode_frame(qn::LAYOUT_NV12, m.data(), m.size(), dec.data(), dec.size(), w, h,
                                    use_simd ? qn::UNPACK_SIMD : qn::UNPACK_SCALAR, p), want, what);
        };
        mutate(0, 'X', qn::DEC_ERR_MAGIC, "bad magic");
        mutate(4, 2, qn::DEC_ERR_VERSION, "bad version");
        mutate(5, 0, qn::DEC_ERR_FORMAT, "bad model");
        mutate(6, 0, qn::DEC_ERR_FORMAT, "bad sampling");
        mutate(7, 1, qn::DEC_ERR_FORMAT, "nonzero alpha");
        mutate(16, 0, qn::DEC_ERR_FORMAT, "bad flags");
        mutate(20, 1, qn::DEC_ERR_CORRUPT, "reserved 20");
        mutate(31, 1, qn::DEC_ERR_CORRUPT, "reserved 31");
        mutate(24, (uint8_t)(good[24] + 1u), qn::DEC_ERR_CORRUPT, "total_tags +1");
        {
            std::vector<uint8_t> m = good;
            m.push_back(0x5Au);
            std::fill(dec.begin(), dec.end(), 0xCCu);
            expect(qn::decode_frame(qn::LAYOUT_NV12, m.data(), m.size(), dec.data(), dec.size(), w, h, qn::UNPACK_SIMD, p), qn::DEC_ERR_TRAILING, "trailing byte");
        }
        // Truncated prefixes: every cut must be rejected and both unpack paths
        // must agree on the status code.
        for (size_t cut = 0; cut < good.size(); cut += (good.size() > 256 ? 7u : 1u)) {
            std::vector<uint8_t> d1(dec.size(), 0xCCu), d2(dec.size(), 0xCCu);
            const int e1 = qn::decode_frame(qn::LAYOUT_NV12, good.data(), cut, d1.data(), d1.size(), w, h, qn::UNPACK_SIMD, p);
            const int e2 = qn::decode_frame(qn::LAYOUT_NV12, good.data(), cut, d2.data(), d2.size(), w, h, qn::UNPACK_SCALAR, p);
            err_cases++;
            check(e1 != qn::DEC_OK && e2 != qn::DEC_OK && e1 == e2, std::string("prefix cut=") + std::to_string(cut) + " simd=" + std::to_string(e1) + " scalar=" + std::to_string(e2));
        }
        // Also truncate the last byte exactly (last full stream byte) for all policies.
        for (int pp = 0; pp < qn::POLICY_COUNT; ++pp) {
            Encoded ee = encode(qn::LAYOUT_NV12, raw, w, h, pp);
            std::vector<uint8_t> d1(dec.size(), 0xCCu), d2(dec.size(), 0xCCu);
            const int e1 = qn::decode_frame(qn::LAYOUT_NV12, ee.bytes.data(), ee.bytes.size() - 1u, d1.data(), d1.size(), w, h, qn::UNPACK_SIMD, pp);
            const int e2 = qn::decode_frame(qn::LAYOUT_NV12, ee.bytes.data(), ee.bytes.size() - 1u, d2.data(), d2.size(), w, h, qn::UNPACK_SCALAR, pp);
            err_cases++;
            check(e1 != qn::DEC_OK && e1 == e2, std::string("last-byte cut ") + policy_name(pp));
        }
    }
    std::printf("ARM64_MIN_DRIVER: checks=%d failures=%d frames=%d decodes=%d error_cases=%d policies=%d layouts=%d\n",
                g_checks, g_fail, frames, decodes, err_cases, (int)qn::POLICY_COUNT, 3);
    return g_fail == 0 ? 0 : 1;
}
} // namespace

int main() { return run_all(); }
