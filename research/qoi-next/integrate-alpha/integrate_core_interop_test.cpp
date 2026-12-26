// Cross-workstream canonical interop: integrate-alpha merged codec <->
// integrate-core qncore codec (alpha=0 RGB24/I420/NV12).
//
// For each layout x policy x geometry: our encoder and qncore's encoder must
// emit byte-identical canonical streams; qncore must decode our stream to raw;
// our decoder (explicit layout+W/H and header-driven decode_frame_auto) must
// decode qncore's stream to raw.  alpha=1 streams remain ours only: qncore v1
// returns DEC_ERR_UNSUPPORTED for them (documented in CANONICAL_FLAGS.md).
#include "qn_int_encode.hpp"
#include "qn_int_decode.hpp"
#include "../integrate-core/qn_core_decode.hpp"
#include "../integrate-core/qn_core_encode.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

static long long g_checks = 0, g_failures = 0;
static void ck(bool cond, const std::string& where, const std::string& what) {
    g_checks++;
    if (!cond) { g_failures++; std::fprintf(stderr, "FAIL %s: %s\n", where.c_str(), what.c_str()); }
}
static void fill_channel(uint32_t W, uint32_t seed, int pat, std::vector<uint8_t>& out) {
    out.assign(W, 0);
    if (pat == 1) return;
    if (pat == 2) { for (uint32_t x = 0; x < W; ++x) out[x] = (((x / 2u + seed) & 1u) ? 0x80u : 0x00u); return; }
    uint8_t left = 0;
    for (uint32_t gx = 0; gx < W / 16u; ++gx) {
        const int kind = (int)((gx + seed) % 7u);
        int acc = left;
        for (int i = 0; i < 16; ++i) {
            uint8_t v;
            switch (kind) {
            case 0: v = left; break;
            case 1: acc += (i & 1) ? -1 : 1; v = (uint8_t)acc; break;
            case 2: acc += (i & 1) ? -6 : 6; v = (uint8_t)acc; break;
            case 3: acc += (i & 1) ? -13 : 13; v = (uint8_t)acc; break;
            case 4: v = (uint8_t)((int)left + 100 + i * 37 + (int)seed * 11); break;
            case 5: acc += (i & 1) ? -4 : 3; v = (uint8_t)acc; break;
            default: acc += (i & 1) ? -20 : 20; v = (uint8_t)acc; break;
            }
            out[gx * 16u + i] = v;
        }
        left = out[gx * 16u + 15u];
    }
    for (uint32_t i = W / 16u * 16u; i < W; ++i) out[i] = (uint8_t)((seed * 31u + i * 13u + 0x55u) & 255u);
}
static void make_frame(int layout, int with_alpha, uint32_t W, uint32_t H, int pat, std::vector<uint8_t>& raw) {
    const int l6 = qnint::layout_from_canonical(qnint::canonical_layout(layout), with_alpha);
    raw.assign((size_t)qnint::raw_bytes_for(l6, W, H), 0);
    if (layout == 0) {
        const uint32_t ch = with_alpha ? 4u : 3u;
        std::vector<uint8_t> c[4];
        for (uint32_t y = 0; y < H; ++y) {
            for (uint32_t k = 0; k < ch; ++k) fill_channel(W, 0x11u + y * 13u + k * 3u, pat, c[k]);
            for (uint32_t x = 0; x < W; ++x) for (uint32_t k = 0; k < ch; ++k) raw[((size_t)y * W + x) * ch + k] = c[k][x];
        }
        return;
    }
    const uint32_t cw = (W + 1u) / 2u, chh = (H + 1u) / 2u;
    const size_t ys = (size_t)W * H, cs = (size_t)cw * chh;
    std::vector<uint8_t> Y(ys), U(cs), V(cs), A(with_alpha ? ys : 0), row;
    for (uint32_t y = 0; y < H; ++y) { fill_channel(W, 0xA0u + y * 17u, pat, row); std::memcpy(&Y[(size_t)y * W], row.data(), W); }
    for (uint32_t cy = 0; cy < chh; ++cy) {
        fill_channel(cw, 0xB0u + cy * 17u, pat, row); std::memcpy(&U[(size_t)cy * cw], row.data(), cw);
        fill_channel(cw, 0xC0u + cy * 17u, pat, row); std::memcpy(&V[(size_t)cy * cw], row.data(), cw);
    }
    if (with_alpha) for (uint32_t y = 0; y < H; ++y) { fill_channel(W, 0xD0u + y * 17u, pat, row); std::memcpy(&A[(size_t)y * W], row.data(), W); }
    std::memcpy(raw.data(), Y.data(), ys);
    if (layout == 2) { for (size_t i = 0; i < cs; ++i) { raw[ys + 2u * i] = U[i]; raw[ys + 2u * i + 1u] = V[i]; } }
    else { std::memcpy(raw.data() + ys, U.data(), cs); std::memcpy(raw.data() + ys + cs, V.data(), cs); }
    if (with_alpha) std::memcpy(raw.data() + ys + 2u * cs, A.data(), ys);
}

int main() {
    struct Sz { uint32_t W, H; };
    const Sz sizes[] = {{1, 1}, {3, 2}, {7, 5}, {32, 2}, {33, 3}, {47, 7}, {63, 5}, {65, 65}, {321, 21}, {891, 800}, {3839, 2400}, {3840, 2401}, {6400, 4000}};
    const int policies[3] = {qncanon::POLICY_2_4, qncanon::POLICY_2_4_5, qncanon::POLICY_FULL};
    long long streams = 0;
    for (size_t si = 0; si < sizeof(sizes) / sizeof(sizes[0]); ++si) {
        const uint32_t W = sizes[si].W, H = sizes[si].H;
        for (int layout = 0; layout < 3; ++layout) {
            std::vector<uint8_t> raw;
            make_frame(layout, 0, W, H, 0, raw);
            for (int pj = 0; pj < 3; ++pj) {
                const int policy = policies[pj];
                const int mask = qncanon::policy_mask(policy);
                const int l6 = qnint::layout_from_canonical(layout, 0);
                const std::string tag = std::string(qnint::layout_name(l6)) + "/" + qncanon::policy_name(policy) + "/" + std::to_string(W) + "x" + std::to_string(H);
                std::vector<uint8_t> ours(qnint::encode_bound(l6, W, H), 0xA5u);
                size_t n1 = 0;
                const int e1 = qnint::encode_frame(l6, raw.data(), W, H, ours.data(), ours.size(), &n1, mask);
                ck(e1 == qnint::DEC_OK, tag, "our encode ok");
                std::vector<uint8_t> core((size_t)qncanon::encode_bound(layout, 0, W, H), 0xA5u);
                size_t n2 = 0;
                const int e2 = qncore::encode_frame(layout, raw.data(), W, H, core.data(), core.size(), &n2, policy);
                ck(e2 == qncore::DEC_OK, tag, "qncore encode ok");
                if (e1 != qnint::DEC_OK || e2 != qncore::DEC_OK) continue;
                ours.resize(n1); core.resize(n2);
                ck(ours == core, tag, "canonical stream byte-identical (both encoders)");
                streams++;
                std::vector<uint8_t> d1(raw.size(), 0x5Au), d2(raw.size(), 0x5Au), d3(raw.size(), 0x5Au), d4(raw.size(), 0x5Au);
                ck(qncore::decode_frame(ours.data(), ours.size(), d1.data(), d1.size(), qncore::UNPACK_SIMD) == qncore::DEC_OK && d1 == raw, tag, "qncore decodes our stream -> raw");
                ck(qncore::decode_frame(ours.data(), ours.size(), d1.data(), d1.size(), qncore::UNPACK_SCALAR) == qncore::DEC_OK && d1 == raw, tag, "qncore scalar decodes our stream -> raw");
                ck(qnint::decode_frame(l6, core.data(), core.size(), d2.data(), d2.size(), W, H, qnint::UNPACK_SIMD) == qnint::DEC_OK && d2 == raw, tag, "our decoder decodes qncore stream -> raw");
                ck(qnint::decode_frame(l6, ours.data(), ours.size(), d3.data(), d3.size(), W, H, qnint::UNPACK_SCALAR) == qnint::DEC_OK && d3 == raw, tag, "our scalar decodes our stream -> raw");
                ck(qnint::decode_frame_auto(ours.data(), ours.size(), d4.data(), d4.size(), qnint::UNPACK_SIMD) == qnint::DEC_OK && d4 == raw, tag, "decode_frame_auto decodes qncore stream -> raw");
                // Old QNXT magic / legacy flags are rejected by both.
                std::vector<uint8_t> legacy = ours; legacy[3] = 'T';  // QNXC -> QNXT
                ck(qncore::decode_frame(legacy.data(), legacy.size(), d1.data(), d1.size(), qncore::UNPACK_SIMD) == qncanon::DEC_ERR_LEGACY, tag, "qncore rejects QNXT as LEGACY");
                ck(qnint::decode_frame(l6, legacy.data(), legacy.size(), d2.data(), d2.size(), W, H, qnint::UNPACK_SIMD) == qnint::DEC_ERR_LEGACY, tag, "ours rejects QNXT as LEGACY");
            }
        }
    }
    // alpha=1: our encoder/decoder only; qncore v1 must reject as UNSUPPORTED.
    struct AlphaCase { uint32_t W, H; };
    const AlphaCase acases[] = {{33, 3}, {65, 5}, {17, 3}, {47, 7}};
    for (size_t ai = 0; ai < sizeof(acases) / sizeof(acases[0]); ++ai) {
        for (int layout = 0; layout < 3; ++layout) {
            const int l6 = qnint::layout_from_canonical(layout, 1);
            std::vector<uint8_t> raw;
            make_frame(layout, 1, acases[ai].W, acases[ai].H, 0, raw);
            for (int pj = 0; pj < 2; ++pj) {
                const int mask = pj == 0 ? 0x05 : 0x0D;
                const std::string tag = std::string(qnint::layout_name(l6)) + "/" + std::to_string(acases[ai].W) + "x" + std::to_string(acases[ai].H);
                std::vector<uint8_t> s(qnint::encode_bound(l6, acases[ai].W, acases[ai].H), 0xA5u);
                size_t n = 0;
                ck(qnint::encode_frame(l6, raw.data(), acases[ai].W, acases[ai].H, s.data(), s.size(), &n, mask) == qnint::DEC_OK, tag, "alpha encode ok");
                s.resize(n);
                std::vector<uint8_t> d(raw.size(), 0x5Au);
                ck(qnint::decode_frame_auto(s.data(), s.size(), d.data(), d.size(), qnint::UNPACK_SIMD) == qnint::DEC_OK && d == raw, tag, "our decoder decodes alpha=1 stream");
                ck(qncore::decode_frame(s.data(), s.size(), d.data(), d.size(), qncore::UNPACK_SIMD) == qncanon::DEC_ERR_UNSUPPORTED, tag, "qncore v1 returns UNSUPPORTED for alpha=1 (documented)");
            }
        }
    }
    std::printf("interop_core: checks=%lld failures=%lld streams=%lld\n", g_checks, g_failures, streams);
    return g_failures == 0 ? 0 : 1;
}
