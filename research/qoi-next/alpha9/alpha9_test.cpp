// alpha9 QNA9 codec tests: real-alpha patterns, tails, extreme sizes, crafted
// negative streams, truncation, headers/CRC, capacity, illegal layouts/flags.
#include "alpha9_buffers.hpp"
#include "qn_qna9_common.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using namespace qna9;

struct Checker {
    long long checks = 0, failures = 0;
    std::vector<std::string> msgs;
    void ck(bool ok, const std::string& where, const std::string& what) {
        ++checks;
        if (!ok) {
            ++failures;
            if (msgs.size() < 200) msgs.push_back(where + ": " + what);
            if (failures <= 40) std::fprintf(stderr, "FAIL %s: %s\n", where.c_str(), what.c_str());
        }
    }
} C;

static uint32_t g_rng = 0x12345678u;
static uint32_t rnd() {
    g_rng ^= g_rng << 13; g_rng ^= g_rng >> 17; g_rng ^= g_rng << 5;
    return g_rng;
}
static uint8_t clamp8(int v) { return (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v); }

static void make_rgba(uint32_t W, uint32_t H, int pat, std::vector<uint8_t>& raw) {
    raw.resize((size_t)W * H * 4u);
    const uint32_t seed = g_rng; (void)seed;
    for (uint32_t y = 0; y < H; ++y) {
        for (uint32_t x = 0; x < W; ++x) {
            uint8_t* p = raw.data() + ((size_t)y * W + x) * 4u;
            const int gx = W > 1 ? (int)(x * 255u / (W - 1u)) : 128;
            const int gy = H > 1 ? (int)(y * 255u / (H - 1u)) : 128;
            switch (pat) {
            case 0: // smooth RGB + horizontal alpha ramp + vertical perturbation
                p[0] = clamp8((x * 3 + y) & 255); p[1] = clamp8(gy); p[2] = clamp8(255 - gx);
                p[3] = clamp8(gx + ((int)(y % 16) - 8) * 2);
                break;
            case 1: { // sparse: transparent background with a soft-edged disc and opaque bars
                p[0] = 0; p[1] = 0; p[2] = 0; p[3] = 0;
                const int cx = (int)(W / 2), cy = (int)(H / 2);
                const int dx = (int)x - cx, dy = (int)y - cy;
                const int d2 = dx * dx + dy * dy;
                const int r2 = (int)((W < H ? W : H) / 4) * (int)((W < H ? W : H) / 4);
                if (d2 <= r2) { p[0] = 240; p[1] = 180; p[2] = 60; p[3] = clamp8(255 - d2 * 180 / (r2 + 1)); }
                if (y >= H / 8 && y < H / 8 + 2 && x > W / 8 && x < W - W / 8) { p[0] = 30; p[1] = 120; p[2] = 220; p[3] = 255; }
                break;
            }
            case 2: // random RGBA including random alpha
                p[0] = (uint8_t)rnd(); p[1] = (uint8_t)rnd(); p[2] = (uint8_t)rnd(); p[3] = (uint8_t)rnd();
                break;
            case 3: // constant semi-transparent
                p[0] = 64; p[1] = 128; p[2] = 192; p[3] = 128;
                break;
            case 4: { // repeated rows (COPY_UP exercise) with occasional changes
                const uint32_t yy = (y == H - 1 && H > 3) ? y - 1 : 0;
                const int base = (int)((x * 7 + yy * 3) & 255);
                p[0] = (uint8_t)base; p[1] = (uint8_t)((base * 3) & 255); p[2] = (uint8_t)(255 - base);
                p[3] = (uint8_t)((x * 255u / (W > 1 ? W - 1 : 1)) ^ (y == H - 1 && H > 3 ? 0x55 : 0));
                break;
            }
            default: // fully transparent
                p[0] = 0; p[1] = 0; p[2] = 0; p[3] = 0;
                break;
            }
        }
    }
}

static void make_yuva(uint32_t W, uint32_t H, int pat, std::vector<uint8_t>& raw) {
    const uint32_t cw = (W + 1u) / 2u, ch = (H + 1u) / 2u;
    const size_t ys = (size_t)W * H, cs = (size_t)cw * ch;
    raw.assign(ys + 2u * cs + ys, 0u);
    uint8_t* Y = raw.data();
    uint8_t* U = raw.data() + ys;
    uint8_t* V = raw.data() + ys + cs;
    uint8_t* A = raw.data() + ys + 2u * cs;
    for (uint32_t y = 0; y < H; ++y) {
        for (uint32_t x = 0; x < W; ++x) {
            const int gx = W > 1 ? (int)(x * 255u / (W - 1u)) : 128;
            const int gy = H > 1 ? (int)(y * 255u / (H - 1u)) : 128;
            switch (pat) {
            case 0:
                Y[(size_t)y * W + x] = clamp8((gx + gy) / 2);
                A[(size_t)y * W + x] = clamp8(gx + ((int)(y % 16) - 8) * 2);
                break;
            case 1: {
                Y[(size_t)y * W + x] = 16; A[(size_t)y * W + x] = 0;
                const int cx = (int)(W / 2), cy = (int)(H / 2);
                const int dx = (int)x - cx, dy = (int)y - cy;
                const int d2 = dx * dx + dy * dy;
                const int rr = (int)((W < H ? W : H) / 4);
                if (d2 <= rr * rr) {
                    Y[(size_t)y * W + x] = clamp8(80 + d2 * 120 / (rr * rr + 1));
                    A[(size_t)y * W + x] = clamp8(255 - d2 * 180 / (rr * rr + 1));
                }
                if (y >= H / 8 && y < H / 8 + 2 && x > W / 8 && x < W - W / 8) A[(size_t)y * W + x] = 255;
                break;
            }
            case 2:
                Y[(size_t)y * W + x] = (uint8_t)rnd();
                A[(size_t)y * W + x] = (uint8_t)rnd();
                break;
            case 3:
                Y[(size_t)y * W + x] = 100;
                A[(size_t)y * W + x] = 128;
                break;
            case 4: {
                const uint32_t yy = (y == H - 1 && H > 3) ? y - 1 : 0;
                Y[(size_t)y * W + x] = (uint8_t)((x * 5 + yy * 3) & 255);
                A[(size_t)y * W + x] = (uint8_t)((x * 9 + yy * 2) & 255);
                break;
            }
            default:
                Y[(size_t)y * W + x] = 0; A[(size_t)y * W + x] = 0;
                break;
            }
        }
    }
    for (uint32_t cy = 0; cy < ch; ++cy) {
        for (uint32_t cx = 0; cx < cw; ++cx) {
            uint32_t sy = 0, su = 0, sv = 0;
            for (uint32_t dy = 0; dy < 2; ++dy) for (uint32_t dx = 0; dx < 2; ++dx) {
                const uint32_t xx = cx * 2 + dx < W ? cx * 2 + dx : W - 1;
                const uint32_t yy = cy * 2 + dy < H ? cy * 2 + dy : H - 1;
                if (pat == 2) { su += rnd() & 255; sv += rnd() & 255; sy += Y[(size_t)yy * W + xx]; }
            }
            if (pat == 0) { U[(size_t)cy * cw + cx] = (uint8_t)clamp8(128 + (int)(cx * 2 % 64) - 32); V[(size_t)cy * cw + cx] = (uint8_t)clamp8(128 + (int)(cy * 2 % 64) - 32); }
            else if (pat == 2) { U[(size_t)cy * cw + cx] = (uint8_t)(su >> 2); V[(size_t)cy * cw + cx] = (uint8_t)(sv >> 2); }
            else if (pat == 4) { U[(size_t)cy * cw + cx] = (uint8_t)((cx * 3 + cy * 2) & 255); V[(size_t)cy * cw + cx] = (uint8_t)((cx + cy * 5) & 255); }
            else { U[(size_t)cy * cw + cx] = 128; V[(size_t)cy * cw + cx] = 128; }
        }
    }
}

struct MatrixStats { long long enc_checked = 0, rg_roundtrips = 0, yu_roundtrips = 0, mode_mismatch = 0; };
static MatrixStats g_ms;

static void test_rgba_case(uint32_t W, uint32_t H, int pat) {
    const std::string tag = "rgba/" + std::to_string(W) + "x" + std::to_string(H) + "/p" + std::to_string(pat);
    std::vector<uint8_t> raw, stream, dec;
    make_rgba(W, H, pat, raw);
    RgbaStats es, ds;
    Status e = encode_rgba9_buffer(raw.data(), raw.size(), W, H, stream, &es);
    C.ck(e == OK, tag, "encode OK");
    if (e != OK) return;
    g_ms.enc_checked++;
    C.ck(stream.size() >= 32 && stream.size() <= encode_bound_rgba9(W, H), tag, "size within bound");
    C.ck(std::memcmp(stream.data(), kMagic, 4) == 0 && stream[4] == 1 && stream[5] == LAYOUT_RGBA32 &&
         stream[6] == FLAG_ALPHA && stream[7] == kHeaderBytes, tag, "header fields");
    C.ck(get32le(stream.data() + 8) == W && get32le(stream.data() + 12) == H, tag, "header dims");
    C.ck(get32le(stream.data() + 16) == crc32_ieee(stream.data(), 16), tag, "header crc");
    C.ck(es.total_bytes == stream.size(), tag, "stats.total_bytes");
    C.ck(es.payload_bits == get64le(stream.data() + stream.size() - 12), tag, "tail payload_bits");
    C.ck(es.payload_bits == es.gw8_bits + es.run_bits + es.mask_bits + es.copy_up_bits + es.tail_bits, tag, "bit accounting");
    uint32_t dw = 0, dh = 0;
    e = decode_rgba9_alloc(stream.data(), stream.size(), dec, &dw, &dh, &ds);
    C.ck(e == OK && dw == W && dh == H && dec == raw, tag, "decode == raw");
    if (e == OK) g_ms.rg_roundtrips++;
    C.ck(e == OK && stats_modes_equal(es, ds), tag, "encoder/decoder mode stats equal");
    if (!(e == OK && stats_modes_equal(es, ds))) g_ms.mode_mismatch++;
    std::vector<uint8_t> again;
    e = encode_rgba9_buffer(raw.data(), raw.size(), W, H, again);
    C.ck(e == OK && again == stream, tag, "re-encode deterministic");
    if (W % 8u != 0u) C.ck(es.raw_tail_pixels == (uint64_t)(W % 8u) * H, tag, "tail pixel count");
    else C.ck(es.raw_tail_pixels == 0, tag, "no tail at width%8==0");
}

static void test_yuva_case(uint32_t W, uint32_t H, int pat) {
    const std::string tag = "yuva/" + std::to_string(W) + "x" + std::to_string(H) + "/p" + std::to_string(pat);
    std::vector<uint8_t> raw, stream, dec;
    make_yuva(W, H, pat, raw);
    YuvaStats es, ds;
    Status e = encode_yuva9_buffer(raw.data(), raw.size(), W, H, stream, &es);
    C.ck(e == OK, tag, "encode OK");
    if (e != OK) return;
    g_ms.enc_checked++;
    C.ck(stream.size() >= 32 && stream.size() <= encode_bound_yuva9(W, H), tag, "size within bound");
    C.ck(std::memcmp(stream.data(), kMagic, 4) == 0 && stream[4] == 1 && stream[5] == LAYOUT_YUVA420P &&
         stream[6] == FLAG_ALPHA && stream[7] == kHeaderBytes, tag, "header fields");
    C.ck(get32le(stream.data() + 8) == W && get32le(stream.data() + 12) == H, tag, "header dims");
    C.ck(es.totalBytes == stream.size(), tag, "stats.totalBytes");
    C.ck(es.payloadBits == es.plane[0].payloadBits + es.plane[1].payloadBits + es.plane[2].payloadBits + es.plane[3].payloadBits, tag, "plane bit sum");
    uint64_t raw_need = 0;
    C.ck(raw_bytes_for_yuva9(W, H, &raw_need) && raw_need == raw.size(), tag, "raw size formula");
    uint32_t dw = 0, dh = 0;
    e = decode_yuva9_alloc(stream.data(), stream.size(), dec, &dw, &dh, &ds);
    C.ck(e == OK && dw == W && dh == H && dec == raw, tag, "decode == raw");
    if (e == OK) g_ms.yu_roundtrips++;
    if (e == OK) {
        bool eq = es.plane[0].rowCopiedRows == ds.plane[0].rowCopiedRows && es.plane[1].rowCopiedRows == ds.plane[1].rowCopiedRows &&
                  es.plane[2].rowCopiedRows == ds.plane[2].rowCopiedRows && es.plane[3].rowCopiedRows == ds.plane[3].rowCopiedRows &&
                  es.plane[0].fullBlocks == ds.plane[0].fullBlocks && es.plane[1].fullBlocks == ds.plane[1].fullBlocks &&
                  es.plane[2].fullBlocks == ds.plane[2].fullBlocks && es.plane[3].fullBlocks == ds.plane[3].fullBlocks &&
                  es.plane[3].tailBlocks == ds.plane[3].tailBlocks && es.plane[3].payloadBits == ds.plane[3].payloadBits;
        C.ck(eq, tag, "encoder/decoder mode stats equal");
        if (!eq) g_ms.mode_mismatch++;
    }
    std::vector<uint8_t> again;
    e = encode_yuva9_buffer(raw.data(), raw.size(), W, H, again);
    C.ck(e == OK && again == stream, tag, "re-encode deterministic");
}

static void test_matrix() {
    static const uint32_t sz[][2] = {
        {1, 1}, {1, 2}, {2, 1}, {3, 2}, {7, 5}, {8, 1}, {9, 1}, {15, 3}, {16, 1}, {17, 3},
        {31, 2}, {32, 2}, {33, 3}, {47, 7}, {64, 64}, {65, 65}, {95, 7}, {127, 3}, {128, 2},
        {129, 5}, {150, 150}, {190, 38}, {256, 256}, {1, 129}, {129, 1}
    };
    for (size_t s = 0; s < sizeof(sz) / sizeof(sz[0]); ++s) {
        for (int pat = 0; pat < 6; ++pat) {
            test_rgba_case(sz[s][0], sz[s][1], pat);
            test_yuva_case(sz[s][0], sz[s][1], pat);
        }
    }
    std::printf("[matrix] enc_cases=%lld rgba_rt=%lld yuva_rt=%lld mode_mismatch=%lld\n",
                g_ms.enc_checked, g_ms.rg_roundtrips, g_ms.yu_roundtrips, g_ms.mode_mismatch);
}

static void test_errors() {
    const long long c0 = C.checks;
    // valid small streams for header/CRC/capacity/trailing tests
    {
        std::vector<uint8_t> raw, st, dec;
        RgbaStats es;
        make_rgba(17, 5, 0, raw);
        C.ck(encode_rgba9_buffer(raw.data(), raw.size(), 17, 5, st, &es) == OK, "err/rgba", "encode");
        size_t need = 0;
        C.ck(decode_rgba9(st.data(), st.size(), nullptr, 0, &need, nullptr) == ERR_CAPACITY && need == raw.size(), "err/rgba", "capacity query");
        C.ck(decode_rgba9(st.data(), st.size(), dec.data(), 0, &need, nullptr) == ERR_CAPACITY, "err/rgba", "cap 0");
        std::vector<uint8_t> small(raw.size() - 1);
        C.ck(decode_rgba9(st.data(), st.size(), small.data(), small.size(), &need, nullptr) == ERR_CAPACITY, "err/rgba", "cap raw-1");
        C.ck(decode_rgba9(nullptr, 0, nullptr, 0, nullptr, nullptr) == ERR_ARG, "err/rgba", "null stream");
        C.ck(decode_rgba9(st.data(), 0, small.data(), small.size(), nullptr, nullptr) == ERR_TRUNCATED, "err/rgba", "0 len");
        C.ck(decode_rgba9(st.data(), 19, small.data(), small.size(), nullptr, nullptr) == ERR_TRUNCATED, "err/rgba", "19 len");
        C.ck(decode_rgba9(st.data(), st.size() - 1, small.data(), small.size(), nullptr, nullptr) != OK, "err/rgba", "cut last byte");
        std::vector<uint8_t> bad = st;
        bad[0] = 'X';
        C.ck(decode_rgba9(bad.data(), bad.size(), dec.data(), dec.size(), nullptr, nullptr) == ERR_MAGIC, "err/rgba", "magic");
        bad = st; bad[16] ^= 1u;
        C.ck(decode_rgba9(bad.data(), bad.size(), dec.data(), dec.size(), nullptr, nullptr) == ERR_HEADER_CRC, "err/rgba", "header crc");
        auto fix_crc = [](std::vector<uint8_t>& s) { put32le(s.data() + 16, crc32_ieee(s.data(), 16)); };
        bad = st; bad[4] = 2u; fix_crc(bad);
        C.ck(decode_rgba9(bad.data(), bad.size(), dec.data(), dec.size(), nullptr, nullptr) == ERR_VERSION, "err/rgba", "version");
        bad = st; bad[5] = 1u; fix_crc(bad);
        C.ck(decode_rgba9(bad.data(), bad.size(), dec.data(), dec.size(), nullptr, nullptr) == ERR_LAYOUT, "err/rgba", "layout");
        bad = st; bad[6] = 0u; fix_crc(bad);
        C.ck(decode_rgba9(bad.data(), bad.size(), dec.data(), dec.size(), nullptr, nullptr) == ERR_FLAGS, "err/rgba", "flags");
        bad = st; bad[7] = 19u; fix_crc(bad);
        C.ck(decode_rgba9(bad.data(), bad.size(), dec.data(), dec.size(), nullptr, nullptr) == ERR_HEADER_BYTES, "err/rgba", "header bytes");
        bad = st; put32le(bad.data() + 8, 0u); fix_crc(bad);
        C.ck(decode_rgba9(bad.data(), bad.size(), dec.data(), dec.size(), nullptr, nullptr) == ERR_DIMENSIONS, "err/rgba", "width 0");
        bad = st; bad[20] ^= 0x01u;
        C.ck(decode_rgba9(bad.data(), bad.size(), dec.data(), dec.size(), nullptr, nullptr) == ERR_PAYLOAD_CRC, "err/rgba", "payload crc");
        bad = st; bad.push_back(0u);
        C.ck(decode_rgba9(bad.data(), bad.size(), dec.data(), dec.size(), nullptr, nullptr) != OK, "err/rgba", "trailing byte rejected");
        bad = st; put32le(bad.data() + 4, 0u); // corrupt payload bits field (tail: size-12)
        put64le(bad.data() + bad.size() - 12, 3u);
        C.ck(decode_rgba9(bad.data(), bad.size(), dec.data(), dec.size(), nullptr, nullptr) != OK, "err/rgba", "bogus payload_bits rejected");
        // encode argument errors
        C.ck(encode_rgba9_buffer(raw.data(), raw.size() - 1, 17, 5, st) == ERR_RAW_SIZE, "err/rgba", "raw size");
        C.ck(encode_rgba9_buffer(nullptr, raw.size(), 17, 5, st) == ERR_ARG, "err/rgba", "null raw");
    }
    // crafted RGBA streams
    {
        auto build_rgba = [](uint32_t W, uint32_t H, const std::vector<uint8_t>& bits, uint64_t nbits) {
            std::vector<uint8_t> s(20, 0);
            put_qna9_header(s.data(), LAYOUT_RGBA32, W, H);
            const size_t nbytes = (size_t)((nbits + 7u) / 8u);
            size_t off = 20;
            s.resize(20 + nbytes + 12, 0);
            for (uint64_t i = 0; i < nbits; ++i) {
                if ((bits[(size_t)(i >> 3)] >> (i & 7u)) & 1u) s[off + (size_t)(i >> 3)] |= (uint8_t)(1u << (i & 7u));
            }
            put64le(s.data() + off + nbytes, nbits);
            put32le(s.data() + off + nbytes + 8, crc32_ieee(s.data() + off, nbytes));
            return s;
        };
        std::vector<uint8_t> dec(8 * 4);
        // RUN says 2 groups in a 1-group row -> ERR_RUN: bits 1,0 then 8-bit 1 => 1 0 1 0 0 0 0 0 0 0
        {
            std::vector<uint8_t> bits(2, 0);
            bits[0] = 0x01u; // bit0=1
            uint64_t nb = 10;
            // value 1 at offset 2 -> bit2=1
            bits[0] |= (1u << 2);
            auto s = build_rgba(8, 1, bits, nb);
            C.ck(decode_rgba9(s.data(), s.size(), dec.data(), dec.size(), nullptr, nullptr) == ERR_RUN, "err/rgba", "RUN overrun");
        }
        // COPY_UP on y=0 -> ERR_PREFIX: prefix 111 => 3 bits value 7
        {
            std::vector<uint8_t> bits(1, 0x07u);
            auto s = build_rgba(8, 1, bits, 3);
            C.ck(decode_rgba9(s.data(), s.size(), dec.data(), dec.size(), nullptr, nullptr) == ERR_PREFIX, "err/rgba", "COPY_UP at y0");
        }
        // MASK with illegal QOI first byte 0xFD -> ERR_QOI_CODE: bits prefix 110 = value 3 (3 bits), mask 1 (8 bits), pixel 0xFD (8 bits) => 19 bits
        {
            std::vector<uint8_t> bits(3, 0);
            uint64_t nb = 19;
            for (int i = 0; i < 3; ++i) bits[0] |= (uint8_t)((3u >> i & 1u) << i);
            // mask at bits 3..10: value 1 -> bit3=1
            bits[0] |= (1u << 3);
            // pixel 0xFD at bits 11..18
            for (int i = 0; i < 8; ++i) if ((0xFDu >> i) & 1u) bits[(11 + i) >> 3] |= (uint8_t)(1u << ((11 + i) & 7));
            auto s = build_rgba(8, 1, bits, nb);
            C.ck(decode_rgba9(s.data(), s.size(), dec.data(), dec.size(), nullptr, nullptr) == ERR_QOI_CODE, "err/rgba", "illegal QOI opcode");
        }
        // nonzero padding: payload_bits=1 (GW8 prefix 0) but high bit of the byte set -> ERR_PADDING
        {
            std::vector<uint8_t> bits(1, 0x00u);
            auto s = build_rgba(8, 1, bits, 1);
            s[20] = 0x80u;
            put32le(s.data() + s.size() - 4, crc32_ieee(s.data() + 20, 1));
            C.ck(decode_rgba9(s.data(), s.size(), dec.data(), dec.size(), nullptr, nullptr) == ERR_PADDING, "err/rgba", "nonzero padding");
        }
    }
    // YUVA header/CRC/capacity/trailing
    {
        std::vector<uint8_t> raw, st, dec;
        make_yuva(17, 5, 0, raw);
        C.ck(encode_yuva9_buffer(raw.data(), raw.size(), 17, 5, st) == OK, "err/yuva", "encode");
        size_t need = 0;
        C.ck(decodeYuva9(st.data(), st.size(), nullptr, 0, &need, nullptr) == ERR_CAPACITY && need == raw.size(), "err/yuva", "capacity query");
        C.ck(decodeYuva9(st.data(), st.size(), dec.data(), 0, &need, nullptr) == ERR_CAPACITY, "err/yuva", "cap 0");
        std::vector<uint8_t> small(raw.size() - 1);
        C.ck(decodeYuva9(st.data(), st.size(), small.data(), small.size(), &need, nullptr) == ERR_CAPACITY, "err/yuva", "cap raw-1");
        C.ck(decodeYuva9(nullptr, 0, nullptr, 0, nullptr, nullptr) == ERR_ARG, "err/yuva", "null stream");
        C.ck(decodeYuva9(st.data(), 19, small.data(), small.size(), nullptr, nullptr) == ERR_TRUNCATED, "err/yuva", "19 len");
        C.ck(decodeYuva9(st.data(), 31, small.data(), small.size(), nullptr, nullptr) == ERR_TRUNCATED, "err/yuva", "31 len");
        auto fix_crc = [](std::vector<uint8_t>& s) { put32le(s.data() + 16, crc32_ieee(s.data(), 16)); };
        std::vector<uint8_t> bad = st; bad[0] = 'X';
        C.ck(decodeYuva9(bad.data(), bad.size(), dec.data(), dec.size(), nullptr, nullptr) == ERR_MAGIC, "err/yuva", "magic");
        bad = st; bad[16] ^= 1u;
        C.ck(decodeYuva9(bad.data(), bad.size(), dec.data(), dec.size(), nullptr, nullptr) == ERR_HEADER_CRC, "err/yuva", "header crc");
        bad = st; bad[4] = 2u; fix_crc(bad);
        C.ck(decodeYuva9(bad.data(), bad.size(), dec.data(), dec.size(), nullptr, nullptr) == ERR_VERSION, "err/yuva", "version");
        bad = st; bad[5] = 0u; fix_crc(bad);
        C.ck(decodeYuva9(bad.data(), bad.size(), dec.data(), dec.size(), nullptr, nullptr) == ERR_LAYOUT, "err/yuva", "layout");
        bad = st; bad[6] = 0u; fix_crc(bad);
        C.ck(decodeYuva9(bad.data(), bad.size(), dec.data(), dec.size(), nullptr, nullptr) == ERR_FLAGS, "err/yuva", "flags");
        bad = st; bad[20] ^= 0x01u;
        C.ck(decodeYuva9(bad.data(), bad.size(), dec.data(), dec.size(), nullptr, nullptr) == ERR_PAYLOAD_CRC, "err/yuva", "payload crc");
        bad = st; bad.push_back(0u);
        C.ck(decodeYuva9(bad.data(), bad.size(), dec.data(), dec.size(), nullptr, nullptr) != OK, "err/yuva", "trailing rejected");
        C.ck(encode_yuva9_buffer(raw.data(), raw.size() - 1, 17, 5, st) == ERR_RAW_SIZE, "err/yuva", "raw size");
    }
    // crafted YUVA streams: UP on first row, nested tag, RUN crossing row
    {
        auto build_yuva = [](uint32_t W, uint32_t H, const std::vector<uint8_t>& bits, uint64_t nbits) {
            std::vector<uint8_t> s;
            s.assign(20, 0);
            put_qna9_header(s.data(), LAYOUT_YUVA420P, W, H);
            const size_t nbytes = (size_t)((nbits + 7u) / 8u);
            s.resize(20 + nbytes + 12, 0);
            for (uint64_t i = 0; i < nbits; ++i) {
                if ((bits[(size_t)(i >> 3)] >> (i & 7u)) & 1u) s[20 + (size_t)(i >> 3)] |= (uint8_t)(1u << (i & 7u));
            }
            put64le(s.data() + 20 + nbytes, nbits);
            put32le(s.data() + 20 + nbytes + 8, crc32_ieee(s.data() + 20, nbytes));
            return s;
        };
        auto bits_from = [](std::vector<int> v) {
            std::vector<uint8_t> b((v.size() + 7) / 8, 0);
            for (size_t i = 0; i < v.size(); ++i) if (v[i]) b[i >> 3] |= (uint8_t)(1u << (i & 7u));
            return b;
        };
        std::vector<uint8_t> raw, dec;
        make_yuva(16, 2, 0, raw);
        dec.assign(raw.size(), 0);
        // W=16,H=2 YUVA: Y rows 2, U 1, V 1, A 2 rows. First row begins with UP prefix: 1111 1 0000 (9 bits) -> ERR_PREFIX
        {
            std::vector<int> v = {1,1,1,1,1, 0,0,0,0};
            auto s = build_yuva(16, 2, bits_from(v), v.size());
            C.ck(decodeYuva9(s.data(), s.size(), dec.data(), dec.size(), nullptr, nullptr) == ERR_PREFIX, "err/yuva", "UP on first row");
        }
        // RUN crossing row: W=16,H=2; first row first block: tag1111 ext0 count=1 => 13 bits (count=2 > 1 full block) -> ERR_RUN
        {
            std::vector<int> v(13, 0);
            for (int i = 0; i < 4; ++i) v[i] = 1;  // tag 1111
            v[4] = 0;                              // ext 0
            v[5] = 1;                              // count-1 = 1 => count 2
            auto s = build_yuva(16, 2, bits_from(v), v.size());
            C.ck(decodeYuva9(s.data(), s.size(), dec.data(), dec.size(), nullptr, nullptr) == ERR_RUN, "err/yuva", "RUN crosses row");
        }
        // nested tag: W=16,H=2. Row0: tag0000 (zero block, 4 bits). Row1: copy flag 0, then UP prefix 1111 1, nested tag 1111 -> ERR_NESTED.
        {
            std::vector<int> v;
            for (int i = 0; i < 4; ++i) v.push_back(0);  // row0 zero block
            v.push_back(0);                              // row1 copy flag 0
            v.push_back(1); v.push_back(1); v.push_back(1); v.push_back(1); v.push_back(1); // UP prefix
            v.push_back(1); v.push_back(1); v.push_back(1); v.push_back(1); // nested tag 15
            auto s = build_yuva(16, 2, bits_from(v), v.size());
            C.ck(decodeYuva9(s.data(), s.size(), dec.data(), dec.size(), nullptr, nullptr) == ERR_NESTED, "err/yuva", "nested tag");
        }
    }
    std::printf("[errors] checks=%lld failures=%lld\n", C.checks - c0, C.failures);
}

static void test_truncation() {
    const long long c0 = C.checks;
    // RGBA: all strict prefixes rejected for 3 small streams (odd/tail/gradient)
    static const uint32_t rsz[][2] = {{9, 3}, {17, 5}, {33, 7}};
    for (size_t s = 0; s < 3; ++s) {
        std::vector<uint8_t> raw, st, dec;
        make_rgba(rsz[s][0], rsz[s][1], 0, raw);
        if (encode_rgba9_buffer(raw.data(), raw.size(), rsz[s][0], rsz[s][1], st) != OK) { C.ck(false, "trunc/rgba", "enc"); continue; }
        dec.assign(raw.size(), 0);
        for (size_t cut = 0; cut < st.size(); ++cut) {
            const Status e = decode_rgba9(st.data(), cut, dec.data(), dec.size(), nullptr, nullptr);
            C.ck(e != OK, "trunc/rgba/" + std::to_string(rsz[s][0]) + "x" + std::to_string(rsz[s][1]) + "/cut" + std::to_string(cut), "strict prefix rejected");
        }
    }
    static const uint32_t ysz[][2] = {{9, 3}, {17, 5}, {33, 7}};
    for (size_t s = 0; s < 3; ++s) {
        std::vector<uint8_t> raw, st, dec;
        make_yuva(ysz[s][0], ysz[s][1], 0, raw);
        if (encode_yuva9_buffer(raw.data(), raw.size(), ysz[s][0], ysz[s][1], st) != OK) { C.ck(false, "trunc/yuva", "enc"); continue; }
        dec.assign(raw.size(), 0);
        for (size_t cut = 0; cut < st.size(); ++cut) {
            const Status e = decodeYuva9(st.data(), cut, dec.data(), dec.size(), nullptr, nullptr);
            C.ck(e != OK, "trunc/yuva/" + std::to_string(ysz[s][0]) + "x" + std::to_string(ysz[s][1]) + "/cut" + std::to_string(cut), "strict prefix rejected");
        }
    }
    std::printf("[truncation] checks=%lld failures=%lld\n", C.checks - c0, C.failures);
}

int main(int argc, char** argv) {
    std::string out;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--out" && i + 1 < argc) out = argv[++i];
    }
    test_matrix();
    test_errors();
    test_truncation();
    std::printf("\n===== alpha9_test summary =====\nchecks=%lld failures=%lld\n", C.checks, C.failures);
    for (size_t i = 0; i < C.msgs.size() && i < 15; ++i) std::printf("  - %s\n", C.msgs[i].c_str());
    if (!out.empty()) {
        FILE* f = std::fopen(out.c_str(), "wb");
        if (f) {
            std::fprintf(f, "{\n  \"schema\": \"qoi-next-alpha9-verification-v1\",\n  \"checks\": %lld, \"failures\": %lld,\n  \"messages\": [", C.checks, C.failures);
            for (size_t i = 0; i < C.msgs.size() && i < 30; ++i) {
                std::fprintf(f, "%s\"", i ? ", " : "");
                for (char ch : C.msgs[i]) { if (ch == '"' || ch == '\\') std::fputc('\\', f); std::fputc(ch, f); }
                std::fputc('"', f);
            }
            std::fprintf(f, "]\n}\n");
            std::fclose(f);
        }
    }
    return C.failures == 0 ? 0 : 1;
}
