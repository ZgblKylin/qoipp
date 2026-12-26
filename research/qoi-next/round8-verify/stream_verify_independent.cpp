// 第八轮独立码流复核：依据 FORMAT 规格从零实现 QNRG/RGB8 与 QNY8/I420 的解析、解码、重编码。
// 不 include 任何 codec 头文件、不链接 codec；用于逐字节核对实际码流与估算。
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>
using namespace std;
using u8 = uint8_t; using u32 = uint32_t; using u64 = uint64_t; using i64 = int64_t;

static inline u32 le32(const u8* p) { return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24); }
static inline u64 le64(const u8* p) { u64 v = 0; for (int i = 0; i < 8; ++i) v |= (u64)p[i] << (8 * i); return v; }
static inline void put32le(u8* p, u32 v) { for (int i = 0; i < 4; ++i) p[i] = (u8)(v >> (8 * i)); }
static inline void put64le(u8* p, u64 v) { for (int i = 0; i < 8; ++i) p[i] = (u8)(v >> (8 * i)); }

static u32 crc32_ieee(const u8* p, size_t n) {
    static u32 tab[256]; static bool init = false;
    if (!init) { for (u32 i = 0; i < 256; ++i) { u32 c = i; for (int k = 0; k < 8; ++k) c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1); tab[i] = c; } init = true; }
    u32 c = 0xFFFFFFFFu;
    for (size_t i = 0; i < n; ++i) c = tab[(c ^ p[i]) & 255u] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

static inline int widthOf(u32 m) {
    if (m == 0) return 0; if (m < 4) return 2; if (m < 8) return 3; if (m < 16) return 4;
    if (m < 32) return 5; if (m < 64) return 6; if (m < 128) return 7; return 8;
}
static const int kWidths[8] = {0, 2, 3, 4, 5, 6, 7, 8};
static inline int widthToTag(int ww) { for (int i = 0; i < 8; ++i) if (kWidths[i] == ww) return i; return -1; }
static inline u8 zig8(int d) { int s = (int)(int8_t)(u8)d; int u = s >= 0 ? (2 * s) : (-2 * s - 1); return (u8)(u & 255); }
static inline int unzig8(u32 u) { return (int)(u >> 1) ^ -(int)(u & 1u); }
static inline int qoiSlot(u32 v) { return (3 * (int)((v >> 16) & 255u) + 5 * (int)((v >> 8) & 255u) + 7 * (int)(v & 255u) + 11 * 255) & 63; }

struct BitWriter {
    vector<u8> bytes; u64 nbits = 0; u64 acc = 0; int have = 0;
    void put(u32 v, int n) {
        if (n <= 0) return;
        u64 mask = n >= 32 ? 0xFFFFFFFFull : ((1ull << n) - 1ull);
        acc |= ((u64)v & mask) << have;
        have += n; nbits += (u64)n;
        while (have >= 8) { bytes.push_back((u8)(acc & 255u)); acc >>= 8; have -= 8; }
    }
    void putZeros(int n) { while (n >= 24) { put(0, 24); n -= 24; } if (n > 0) put(0, n); }
    void finish() { if (have > 0) { bytes.push_back((u8)(acc & 255u)); acc = 0; have = 0; } }
};

struct BitReader {
    const u8* data = nullptr; u64 total_bits = 0; size_t nbytes = 0; u64 pos = 0;
    bool read(int n, u32& out) {
        if (n == 0) { out = 0; return true; }
        if (n < 0 || n > 32 || pos > total_bits || (u64)n > total_bits - pos) return false;
        size_t byte = (size_t)(pos >> 3); int sh = (int)(pos & 7u);
        u64 w = 0;
        for (int i = 0; i < 5 && byte + (size_t)i < nbytes; ++i) w |= (u64)data[byte + i] << (8 * i);
        u64 mask = (n == 32) ? 0xFFFFFFFFull : ((1ull << n) - 1ull);
        out = (u32)((w >> sh) & mask);
        pos += (u64)n;
        return true;
    }
};

static vector<u8> readFile(const string& path) {
    ifstream f(path, ios::binary);
    if (!f) { fprintf(stderr, "cannot open %s\n", path.c_str()); exit(2); }
    f.seekg(0, ios::end); i64 n = f.tellg(); f.seekg(0, ios::beg);
    vector<u8> d((size_t)n);
    if (n > 0 && !f.read((char*)d.data(), n)) { fprintf(stderr, "read failed %s\n", path.c_str()); exit(2); }
    return d;
}

// ===================== RGB8 / QNRG =====================
struct RgbInfo {
    u64 payload_bits = 0, payload_bytes = 0;
    u64 gw = 0, mask = 0, up = 0, run_blocks = 0, run_codes = 0, tail_pixels = 0;
    u64 changed = 0, qidx = 0, qdiff = 0, qluma = 0, qrgb = 0;
    bool header_ok = false, container_ok = false;
};

static inline void notePlain(u32 v, int32_t color[64], u32& prev, u64& changed) {
    if (v != prev) { color[qoiSlot(v)] = (int32_t)v; prev = v; ++changed; }
}

static bool decodeQoiPixel(BitReader& br, int32_t color[64], u32& prev, u8& r, u8& g, u8& b, RgbInfo& in, string& err) {
    u32 raw0; if (!br.read(8, raw0)) { err = "bits"; return false; }
    u8 byte = (u8)raw0;
    int pr = (int)((prev >> 16) & 255u), pg = (int)((prev >> 8) & 255u), pb = (int)(prev & 255u);
    unsigned tag = byte >> 6;
    if (tag == 0u) {
        int slot = byte & 63;
        if (color[slot] < 0) { err = "qoi_index_empty"; return false; }
        u32 v = (u32)color[slot]; r = (u8)(v >> 16); g = (u8)((v >> 8) & 255u); b = (u8)(v & 255u); ++in.qidx;
    } else if (tag == 1u) {
        int dr = (int)((byte >> 4) & 3u) - 2, dg = (int)((byte >> 2) & 3u) - 2, db = (int)(byte & 3u) - 2;
        r = (u8)(pr + dr); g = (u8)(pg + dg); b = (u8)(pb + db); ++in.qdiff;
    } else if (tag == 2u) {
        u32 raw1; if (!br.read(8, raw1)) { err = "bits"; return false; }
        u8 byte1 = (u8)raw1; int dg = (int)(byte & 63u) - 32;
        int dr = dg + (int)((byte1 >> 4) & 15u) - 8; int db = dg + (int)(byte1 & 15u) - 8;
        r = (u8)(pr + dr); g = (u8)(pg + dg); b = (u8)(pb + db); ++in.qluma;
    } else {
        if (byte != 0xFEu) { err = "qoi_bad_code"; return false; }
        u32 rr, gg, bb;
        if (!br.read(8, rr) || !br.read(8, gg) || !br.read(8, bb)) { err = "bits"; return false; }
        r = (u8)rr; g = (u8)gg; b = (u8)bb; ++in.qrgb;
    }
    u32 v = ((u32)r << 16) | ((u32)g << 8) | b;
    color[qoiSlot(v)] = (int32_t)v; prev = v; ++in.changed;
    return true;
}

static bool decodeRgb8(const vector<u8>& s, u32 w, u32 h, vector<u8>& out, RgbInfo& in, string& err) {
    if (s.size() < 32) { err = "too_short"; return false; }
    if (memcmp(s.data(), "QNRG", 4) != 0) { err = "bad_magic"; return false; }
    if (s[4] != 1 || s[5] != 0 || s[6] != 1 || s[7] != 20) { err = "bad_header_fields"; return false; }
    if (le32(s.data() + 8) != w || le32(s.data() + 12) != h) { err = "dims_mismatch"; return false; }
    if (le32(s.data() + 16) != crc32_ieee(s.data(), 16)) { err = "header_crc"; return false; }
    in.header_ok = true;
    u64 bits = le64(s.data() + s.size() - 12); u32 crc = le32(s.data() + s.size() - 4);
    u64 pbytes = (bits + 7) / 8;
    if (20 + pbytes + 12 != s.size()) { err = "length_mismatch"; return false; }
    in.payload_bits = bits; in.payload_bytes = pbytes;
    if (crc32_ieee(s.data() + 20, (size_t)pbytes) != crc) { err = "payload_crc"; return false; }
    if ((bits & 7u) != 0u && (s[20 + pbytes - 1] >> (bits & 7u)) != 0) { err = "nonzero_padding"; return false; }
    in.container_ok = true;
    BitReader br{s.data() + 20, bits, (size_t)pbytes, 0};
    size_t rawBytes = (size_t)w * h * 3u;
    out.assign(rawBytes, 0);
    int32_t color[64]; for (int i = 0; i < 64; ++i) color[i] = -1;
    u32 prev = 0;
    vector<u8> history(49152, 0); bool histEn = ((u64)w * 3u <= 49152u);
    for (u32 y = 0; y < h; ++y) {
        int leftR = 0, leftG = 0, leftB = 0;
        u32 x = 0;
        u8* row = out.data() + (size_t)y * w * 3u;
        while (x + 8u <= w) {
            u32 b0; if (!br.read(1, b0)) { err = "bits"; return false; }
            if (b0 == 0u) {
                u32 cr, cg, cb; if (!br.read(3, cr) || !br.read(3, cg) || !br.read(3, cb)) { err = "bits"; return false; }
                int wr = cr == 0 ? 0 : (int)cr + 1, wg = cg == 0 ? 0 : (int)cg + 1, wb = cb == 0 ? 0 : (int)cb + 1;
                u32 zr[8], zg[8], zb[8];
                for (int k = 0; k < 8; ++k) { u32 v0 = 0, v1 = 0, v2 = 0; if (wr && !br.read(wr, v0)) { err = "bits"; return false; } if (wg && !br.read(wg, v1)) { err = "bits"; return false; } if (wb && !br.read(wb, v2)) { err = "bits"; return false; } zr[k] = v0; zg[k] = v1; zb[k] = v2; }
                for (int k = 0; k < 8; ++k) {
                    u8 tr = (u8)(leftR + unzig8(zr[k])); u8 tg = (u8)(leftG + unzig8(zg[k])); u8 tb = (u8)(leftB + unzig8(zb[k]));
                    u8 r = (u8)(tr + tg), g = tg, b = (u8)(tb + tg);
                    leftR = tr; leftG = tg; leftB = tb;
                    u8* o = row + (size_t)(x + (u32)k) * 3u; o[0] = r; o[1] = g; o[2] = b;
                    notePlain(((u32)r << 16) | ((u32)g << 8) | b, color, prev, in.changed);
                }
                ++in.gw; x += 8u;
            } else {
                u32 b1; if (!br.read(1, b1)) { err = "bits"; return false; }
                if (b1 == 0u) {
                    u32 cm1; if (!br.read(8, cm1)) { err = "bits"; return false; }
                    u32 n = cm1 + 1u;
                    u32 fullRemaining = w / 8u - x / 8u;
                    if (n > fullRemaining) { err = "run_overrun"; return false; }
                    u8 pr = (u8)((prev >> 16) & 255u), pg = (u8)((prev >> 8) & 255u), pb = (u8)(prev & 255u);
                    for (u32 i = 0; i < n; ++i) { for (u32 k = 0; k < 8u; ++k) { u8* o = row + (size_t)(x + k) * 3u; o[0] = pr; o[1] = pg; o[2] = pb; } x += 8u; }
                    in.run_blocks += n; ++in.run_codes;
                } else {
                    u32 b2; if (!br.read(1, b2)) { err = "bits"; return false; }
                    if (b2 == 0u) {
                        u32 mask; if (!br.read(8, mask)) { err = "bits"; return false; }
                        for (int k = 0; k < 8; ++k) {
                            u8 r = (u8)((prev >> 16) & 255u), g = (u8)((prev >> 8) & 255u), b = (u8)(prev & 255u);
                            if ((mask >> k) & 1u) { if (!decodeQoiPixel(br, color, prev, r, g, b, in, err)) return false; }
                            u8* o = row + (size_t)(x + (u32)k) * 3u; o[0] = r; o[1] = g; o[2] = b;
                        }
                        ++in.mask; x += 8u;
                    } else {
                        if (y == 0u || !histEn) { err = "copy_up_forbidden"; return false; }
                        u8* o = row + (size_t)x * 3u; memcpy(o, history.data() + (size_t)x * 3u, 24u);
                        for (int k = 0; k < 8; ++k) { const u8* p = o + k * 3; notePlain(((u32)p[0] << 16) | ((u32)p[1] << 8) | p[2], color, prev, in.changed); }
                        ++in.up; x += 8u;
                    }
                }
            }
            { const u8* last = row + (size_t)(x - 1u) * 3u; leftR = (u8)(last[0] - last[1]); leftG = last[1]; leftB = (u8)(last[2] - last[1]); }
        }
        for (; x < w; ++x) {
            u32 rr, gg, bb; if (!br.read(8, rr) || !br.read(8, gg) || !br.read(8, bb)) { err = "bits"; return false; }
            u8* o = row + (size_t)x * 3u; o[0] = (u8)rr; o[1] = (u8)gg; o[2] = (u8)bb;
            notePlain(((u32)o[0] << 16) | ((u32)o[1] << 8) | o[2], color, prev, in.changed);
            ++in.tail_pixels;
        }
        if (histEn) memcpy(history.data(), row, (size_t)w * 3u);
    }
    if (br.pos != bits) { err = "bit_length_mismatch"; return false; }
    return true;
}

struct RgbPlan { int wr = 0, wg = 0, wb = 0; };
static vector<u8> encodeRgb8(const vector<u8>& raw, u32 w, u32 h, RgbInfo& in) {
    BitWriter bw;
    int32_t color[64]; for (int i = 0; i < 64; ++i) color[i] = -1;
    u32 prev = 0; u32 runPending = 0;
    vector<u8> history(49152, 0); bool histEn = ((u64)w * 3u <= 49152u);
    auto flushRun = [&]() { if (runPending) { bw.put(1u, 2); bw.put(runPending - 1u, 8); runPending = 0; ++in.run_codes; } };
    for (u32 y = 0; y < h; ++y) {
        u8 leftR = 0, leftG = 0, leftB = 0;
        const u8* row = raw.data() + (size_t)y * w * 3u;
        u32 x = 0;
        for (; x + 8u <= w; x += 8u) {
            u8 zr[8], zg[8], zb[8]; u8 qlen[8] = {0,0,0,0,0,0,0,0}; u8 qbytes[8][4];
            u32 a = 0, b = 0, c = 0, pxbits = 0, mask = 0; int changes = 0;
            for (int k = 0; k < 8; ++k) {
                const u8* q = row + (size_t)(x + (u32)k) * 3u;
                int r = q[0], g = q[1], bl = q[2]; u32 v = ((u32)r << 16) | ((u32)g << 8) | bl;
                u8 vr = (u8)(r - g), vg = (u8)g, vb = (u8)(bl - g);
                zr[k] = zig8((int)(int8_t)(u8)(vr - leftR)); zg[k] = zig8((int)(int8_t)(u8)(vg - leftG)); zb[k] = zig8((int)(int8_t)(u8)(vb - leftB));
                a |= zr[k]; b |= zg[k]; c |= zb[k];
                leftR = vr; leftG = vg; leftB = vb;
                if (v == prev) continue;
                mask |= (1u << k); ++changes;
                int slot = qoiSlot(v);
                int pr = (int)((prev >> 16) & 255u), pg = (int)((prev >> 8) & 255u), pb = (int)(prev & 255u);
                int8_t dr = (int8_t)(u8)(r - pr), dg = (int8_t)(u8)(g - pg), db = (int8_t)(u8)(bl - pb);
                if (color[slot] == (int32_t)v) { qlen[k] = 1; qbytes[k][0] = (u8)slot; ++in.qidx; }
                else {
                    int drdg = (int)(int8_t)(u8)((int)dr - (int)dg); int dbdg = (int)(int8_t)(u8)((int)db - (int)dg);
                    if (dr >= -2 && dr <= 1 && dg >= -2 && dg <= 1 && db >= -2 && db <= 1) { qlen[k] = 1; qbytes[k][0] = (u8)(0x40u | ((u32)(dr + 2) << 4) | ((u32)(dg + 2) << 2) | (u32)(db + 2)); ++in.qdiff; }
                    else if (dg >= -32 && dg < 32 && drdg >= -8 && drdg < 8 && dbdg >= -8 && dbdg < 8) { qlen[k] = 2; qbytes[k][0] = (u8)(0x80u | (u32)(dg + 32)); qbytes[k][1] = (u8)(((u32)(drdg + 8) << 4) | (u32)(dbdg + 8)); ++in.qluma; }
                    else { qlen[k] = 4; qbytes[k][0] = 0xFEu; qbytes[k][1] = (u8)r; qbytes[k][2] = (u8)g; qbytes[k][3] = (u8)bl; ++in.qrgb; }
                }
                pxbits += (u32)qlen[k] * 8u;
                color[slot] = (int32_t)v; prev = v; ++in.changed;
            }
            if (changes == 0) {
                if (runPending == 256u) flushRun();
                ++runPending; ++in.run_blocks; continue;
            }
            flushRun();
            bool equalUp = (y > 0u && histEn && memcmp(row + (size_t)x * 3u, raw.data() + ((size_t)(y - 1u) * w + x) * 3u, 24u) == 0);
            int wr = widthOf(a), wg = widthOf(b), wb = widthOf(c);
            u32 costGw = 10u + 8u * (u32)(wr + wg + wb), costMask = 11u + pxbits;
            if (equalUp) { bw.put(7u, 3); ++in.up; }
            else if (costGw <= costMask) {
                bw.put(0u, 1); bw.put((u32)(wr == 0 ? 0 : wr - 1), 3); bw.put((u32)(wg == 0 ? 0 : wg - 1), 3); bw.put((u32)(wb == 0 ? 0 : wb - 1), 3);
                for (int k = 0; k < 8; ++k) { if (wr) bw.put(zr[k], wr); if (wg) bw.put(zg[k], wg); if (wb) bw.put(zb[k], wb); }
                ++in.gw;
            } else {
                bw.put(3u, 3); bw.put(mask, 8);
                for (int k = 0; k < 8; ++k) if ((mask >> k) & 1u) for (int j = 0; j < (int)qlen[k]; ++j) bw.put(qbytes[k][j], 8);
                ++in.mask;
            }
        }
        flushRun();
        for (; x < w; ++x) {
            const u8* q = row + (size_t)x * 3u; bw.put(q[0], 8); bw.put(q[1], 8); bw.put(q[2], 8);
            u32 v = ((u32)q[0] << 16) | ((u32)q[1] << 8) | q[2];
            if (v != prev) { color[qoiSlot(v)] = (int32_t)v; prev = v; ++in.changed; }
            ++in.tail_pixels;
        }
        if (histEn) memcpy(history.data(), row, (size_t)w * 3u);
    }
    bw.finish();
    in.payload_bits = bw.nbits; in.payload_bytes = bw.bytes.size();
    u8 hdr[20]; memcpy(hdr, "QNRG", 4); hdr[4] = 1; hdr[5] = 0; hdr[6] = 1; hdr[7] = 20;
    put32le(hdr + 8, w); put32le(hdr + 12, h); put32le(hdr + 16, crc32_ieee(hdr, 16));
    u8 tail[12]; put64le(tail, bw.nbits); put32le(tail + 8, crc32_ieee(bw.bytes.data(), bw.bytes.size()));
    vector<u8> out; out.reserve(20 + bw.bytes.size() + 12);
    out.insert(out.end(), hdr, hdr + 20); out.insert(out.end(), bw.bytes.begin(), bw.bytes.end()); out.insert(out.end(), tail, tail + 12);
    return out;
}

// ===================== YUV8 / QNY8 =====================
struct YuvInfo {
    u64 payload_bits = 0, payload_bytes = 0;
    u64 full = 0, left = 0, up = 0, zero = 0, tail_blocks = 0, tail_bytes = 0;
    u64 run_short = 0, run_long = 0;
    bool header_ok = false, container_ok = false;
};

struct Gh16Plan2 { int tag = 0; int width = 0; int riceK = -1; int totalBits = 0; };
static Gh16Plan2 analyzeGh16(const u8* u) {
    int m = 0; int sums[7] = {0,0,0,0,0,0,0};
    for (int i = 0; i < 16; ++i) { int v = u[i]; m |= v; for (int k = 0; k < 7; ++k) sums[k] += v >> k; }
    int width = widthOf((u32)m); int best = 16 * width; int bestK = -1;
    for (int k = 0; k < 7; ++k) { int c = 16 * (1 + k) + sums[k]; if (c < best) { best = c; bestK = k; } }
    Gh16Plan2 p; p.width = width; p.riceK = bestK; p.tag = bestK < 0 ? widthToTag(width) : 8 + bestK; p.totalBits = 4 + best;
    return p;
}
static void writeGh16(BitWriter& bw, const u8* u, const Gh16Plan2& p) {
    if (p.riceK < 0) { bw.put((u32)p.tag, 4); if (p.width) for (int i = 0; i < 16; ++i) bw.put(u[i], p.width); }
    else { int k = p.riceK; bw.put((u32)(8 + k), 4); u32 mask = k ? ((1u << k) - 1u) : 0u; for (int i = 0; i < 16; ++i) { u32 v = u[i]; bw.putZeros((int)(v >> k)); bw.put(1u, 1); if (k) bw.put(v & mask, k); } }
}
static vector<u8> encodeYuv8(const vector<u8>& raw, u32 w, u32 h, YuvInfo& in) {
    BitWriter bw; u32 cw = (w + 1) / 2, ch = (h + 1) / 2;
    vector<u8> prevRow(w, 0), curRow(w, 0);
    const u32 pws[3] = {w, cw, cw}, phs[3] = {h, ch, ch};
    size_t rawpos = 0; u32 pendingRun = 0;
    auto flushRun = [&]() {
        while (pendingRun > 0) {
            if (pendingRun >= 256u) { bw.put(15u, 4); bw.put(0u, 1); bw.put(255u, 8); pendingRun -= 256u; ++in.run_long; }
            else if (pendingRun >= 4u) { bw.put(15u, 4); bw.put(0u, 1); bw.put(pendingRun - 1u, 8); pendingRun = 0; ++in.run_long; }
            else { for (u32 i = 0; i < pendingRun; ++i) { bw.put(0u, 4); ++in.run_short; } pendingRun = 0; }
        }
    };
    for (int c = 0; c < 3; ++c) {
        u32 pw = pws[c], ph = phs[c];
        for (u32 y = 0; y < ph; ++y) {
            if (rawpos + pw > raw.size()) { fprintf(stderr, "raw too short in encodeYuv8\n"); exit(2); }
            memcpy(curRow.data(), raw.data() + rawpos, pw); rawpos += pw;
            u8 ul[16], uu[16];
            for (u32 x = 0; x < pw; x += 16u) {
                u32 rem = pw - x < 16u ? pw - x : 16u;
                if (rem < 16u) { flushRun(); for (u32 j = 0; j < rem; ++j) bw.put(curRow[x + j], 8); ++in.tail_blocks; in.tail_bytes += rem; break; }
                int ml = 0; int prev = x == 0 ? 0 : curRow[x - 1];
                for (int j = 0; j < 16; ++j) { int s = curRow[x + (u32)j]; int v = (int)zig8(s - prev); prev = s; ul[j] = (u8)v; ml |= v; if (y > 0u) uu[j] = zig8(s - prevRow[x + (u32)j]); }
                ++in.full;
                if (ml == 0) { ++pendingRun; ++in.zero; continue; }
                flushRun();
                Gh16Plan2 lm = analyzeGh16(ul); bool takeUp = false; Gh16Plan2 um;
                if (y > 0u) { um = analyzeGh16(uu); if (um.totalBits + 5 < lm.totalBits) takeUp = true; }
                if (takeUp) { bw.put(15u, 4); bw.put(1u, 1); writeGh16(bw, uu, um); ++in.up; }
                else { writeGh16(bw, ul, lm); ++in.left; }
            }
            flushRun();
            prevRow.swap(curRow);
        }
    }
    if (rawpos != raw.size()) { fprintf(stderr, "raw size mismatch in encodeYuv8\n"); exit(2); }
    bw.finish();
    in.payload_bits = bw.nbits; in.payload_bytes = bw.bytes.size();
    u8 hdr[20]; memset(hdr, 0, sizeof hdr); memcpy(hdr, "QNY8", 4); hdr[4] = 1; hdr[5] = 0; hdr[6] = 0; hdr[7] = 0;
    put32le(hdr + 8, w); put32le(hdr + 12, h); put32le(hdr + 16, (u32)((u64)w * h + 2ull * cw * ch));
    u64 total = 20 + bw.bytes.size() + 12;
    u8 tail[12]; put32le(tail, (u32)bw.nbits); put32le(tail + 4, (u32)total);
    vector<u8> all; all.reserve((size_t)total); all.insert(all.end(), hdr, hdr + 20); all.insert(all.end(), bw.bytes.begin(), bw.bytes.end()); all.insert(all.end(), tail, tail + 8);
    u32 crc = crc32_ieee(all.data(), all.size()); put32le(tail + 8, crc); all.insert(all.end(), tail + 8, tail + 12);
    return all;
}

static bool decodeGh16Body(BitReader& br, int tag, vector<u8>& curRow, const vector<u8>* above, u32 x, YuvInfo& in, string& err) {
    if (tag < 0 || tag > 14) { err = "illegal_nested_tag"; return false; }
    int prev = above ? 0 : (x == 0 ? 0 : curRow[x - 1]);
    if (tag < 8) {
        int ww = kWidths[tag];
        for (int i = 0; i < 16; ++i) {
            u32 u = 0; if (ww && !br.read(ww, u)) { err = "bits"; return false; }
            int d = unzig8(u); int val = above ? (int)(*above)[x + (u32)i] + d : prev + d;
            curRow[x + (u32)i] = (u8)val; if (!above) prev = (int)curRow[x + (u32)i];
        }
    } else {
        int k = tag - 8;
        for (int i = 0; i < 16; ++i) {
            int q = 0;
            for (;;) { u32 b; if (!br.read(1, b)) { err = "bits"; return false; } if (b == 1u) break; if (++q > 255) { err = "overlong_unary"; return false; } }
            u32 rem = 0; if (k && !br.read(k, rem)) { err = "bits"; return false; }
            u32 u = ((u32)q << k) | rem; if (u > 255u) { err = "u_out_of_range"; return false; }
            int d = unzig8(u); int val = above ? (int)(*above)[x + (u32)i] + d : prev + d;
            curRow[x + (u32)i] = (u8)val; if (!above) prev = (int)curRow[x + (u32)i];
        }
    }
    return true;
}

static bool decodeYuv8(const vector<u8>& s, u32 w, u32 h, vector<u8>& out, YuvInfo& in, string& err) {
    if (s.size() < 32) { err = "too_short"; return false; }
    if (memcmp(s.data(), "QNY8", 4) != 0) { err = "bad_magic"; return false; }
    if (s[4] != 1 || s[5] != 0 || s[6] != 0 || s[7] != 0) { err = "bad_header_fields"; return false; }
    if (le32(s.data() + 8) != w || le32(s.data() + 12) != h) { err = "dims_mismatch"; return false; }
    u32 cw = (w + 1) / 2, ch = (h + 1) / 2;
    u64 rawBytes = (u64)w * h + 2ull * cw * ch;
    if ((u64)le32(s.data() + 16) != rawBytes) { err = "raw_size_field"; return false; }
    in.header_ok = true;
    u32 bits = le32(s.data() + s.size() - 12); u32 totalBytes = le32(s.data() + s.size() - 8); u32 crc = le32(s.data() + s.size() - 4);
    u64 pbytes = ((u64)bits + 7) / 8;
    if (totalBytes != s.size() || 20 + pbytes + 12 != s.size()) { err = "length_mismatch"; return false; }
    in.payload_bits = bits; in.payload_bytes = pbytes;
    if (crc32_ieee(s.data(), s.size() - 4) != crc) { err = "crc"; return false; }
    if ((bits & 7u) != 0u && ((u32)s[20 + pbytes - 1] >> (bits & 7u)) != 0) { err = "nonzero_padding"; return false; }
    in.container_ok = true;
    BitReader br{s.data() + 20, bits, (size_t)pbytes, 0};
    out.assign((size_t)rawBytes, 0);
    vector<u8> prevRow(w, 0), curRow(w, 0);
    const u32 pws[3] = {w, cw, cw}, phs[3] = {h, ch, ch};
    size_t outpos = 0;
    for (int c = 0; c < 3; ++c) {
        u32 pw = pws[c], ph = phs[c];
        for (u32 y = 0; y < ph; ++y) {
            u32 runRemaining = 0, x = 0;
            while (x < pw) {
                u32 rem = pw - x < 16u ? pw - x : 16u;
                if (rem < 16u) {
                    if (runRemaining != 0) { err = "run_crosses_row"; return false; }
                    for (u32 j = 0; j < rem; ++j) { u32 v; if (!br.read(8, v)) { err = "bits"; return false; } curRow[x + j] = (u8)v; }
                    ++in.tail_blocks; in.tail_bytes += rem; break;
                }
                if (runRemaining > 0) {
                    int pv = x == 0 ? 0 : curRow[x - 1]; memset(curRow.data() + x, pv, 16); --runRemaining; ++in.full; ++in.zero; x += 16u; continue;
                }
                u32 tag; if (!br.read(4, tag)) { err = "bits"; return false; }
                if (tag == 15u) {
                    u32 ext; if (!br.read(1, ext)) { err = "bits"; return false; }
                    if (ext == 0u) {
                        u32 cc; if (!br.read(8, cc)) { err = "bits"; return false; }
                        u32 count = cc + 1u; u32 fullRemaining = (pw - x) / 16u;
                        if (count > fullRemaining) { err = "run_crosses_row"; return false; }
                        int pv = x == 0 ? 0 : curRow[x - 1]; memset(curRow.data() + x, pv, 16); runRemaining = count - 1u; ++in.full; ++in.zero; x += 16u;
                    } else {
                        if (y == 0u) { err = "up_on_first_row"; return false; }
                        u32 bodyTag; if (!br.read(4, bodyTag)) { err = "bits"; return false; }
                        if (bodyTag == 15u) { err = "illegal_nested_tag"; return false; }
                        if (!decodeGh16Body(br, (int)bodyTag, curRow, &prevRow, x, in, err)) return false;
                        ++in.full; ++in.up; x += 16u;
                    }
                } else {
                    if (!decodeGh16Body(br, (int)tag, curRow, nullptr, x, in, err)) return false;
                    ++in.full; ++in.left; x += 16u;
                }
            }
            if (runRemaining != 0) { err = "run_crosses_row"; return false; }
            if (outpos + pw > out.size()) { err = "output_overflow"; return false; }
            memcpy(out.data() + outpos, curRow.data(), pw); outpos += pw;
            prevRow.swap(curRow);
        }
    }
    if (outpos != out.size()) { err = "output_size"; return false; }
    if (br.pos != bits) { err = "bit_length_mismatch"; return false; }
    return true;
}

int main(int argc, char** argv) {
    if (argc != 2) { fprintf(stderr, "usage: %s manifest.tsv\n", argv[0]); return 2; }
    ifstream mf(argv[1]); if (!mf) { fprintf(stderr, "cannot open manifest\n"); return 2; }
    cout << "kind,id,w,h,expected_bytes,ref,actual_bytes,payload_bits,payload_bytes,overhead_bytes,pad_bits,header_ok,container_ok,decode_ok,raw_equal,reencode_equal,reenc_payload_bits,err,stats\n";
    string line;
    while (getline(mf, line)) {
        if (line.empty()) continue;
        vector<string> c; size_t st = 0;
        while (true) { size_t t = line.find('\t', st); if (t == string::npos) { c.push_back(line.substr(st)); break; } c.push_back(line.substr(st, t - st)); st = t + 1; }
        if (c.size() < 8) { fprintf(stderr, "bad manifest row\n"); return 2; }
        string kind = c[0], id = c[1]; u32 w = (u32)stoul(c[2]), h = (u32)stoul(c[3]);
        string rawPath = c[4], streamPath = c[5]; u64 expected = stoull(c[6]); u64 ref = stoull(c[7]);
        vector<u8> stream = readFile(streamPath);
        vector<u8> raw = readFile(rawPath);
        string err; string stats;
        bool header_ok = false, container_ok = false, decode_ok = false, raw_equal = false, reenc_equal = false;
        u64 payload_bits = 0, payload_bytes = 0, reenc_bits = 0;
        if (kind == "rgb") {
            RgbInfo di; vector<u8> dec;
            decode_ok = decodeRgb8(stream, w, h, dec, di, err);
            header_ok = di.header_ok; container_ok = di.container_ok; payload_bits = di.payload_bits; payload_bytes = di.payload_bytes;
            raw_equal = decode_ok && dec == raw;
            RgbInfo ei; vector<u8> re = encodeRgb8(raw, w, h, ei);
            reenc_equal = (re == stream); reenc_bits = ei.payload_bits;
            stringstream ss; ss << "gw=" << ei.gw << ";mask=" << ei.mask << ";up=" << ei.up << ";run_blocks=" << ei.run_blocks << ";run_codes=" << ei.run_codes << ";tail_pixels=" << ei.tail_pixels << ";changed=" << ei.changed << ";qidx=" << ei.qidx << ";qdiff=" << ei.qdiff << ";qluma=" << ei.qluma << ";qrgb=" << ei.qrgb;
            stats = ss.str();
        } else {
            YuvInfo di; vector<u8> dec;
            decode_ok = decodeYuv8(stream, w, h, dec, di, err);
            header_ok = di.header_ok; container_ok = di.container_ok; payload_bits = di.payload_bits; payload_bytes = di.payload_bytes;
            raw_equal = decode_ok && dec == raw;
            YuvInfo ei; vector<u8> re = encodeYuv8(raw, w, h, ei);
            reenc_equal = (re == stream); reenc_bits = ei.payload_bits;
            stringstream ss; ss << "full=" << ei.full << ";left=" << ei.left << ";up=" << ei.up << ";zero=" << ei.zero << ";run_short=" << ei.run_short << ";run_long=" << ei.run_long << ";tail_blocks=" << ei.tail_blocks << ";tail_bytes=" << ei.tail_bytes;
            stats = ss.str();
        }
        u64 actual = stream.size();
        u64 overhead = actual >= payload_bytes ? actual - payload_bytes : 0;
        int pad = (int)(payload_bytes * 8 - payload_bits);
        cout << kind << ',' << id << ',' << w << ',' << h << ',' << expected << ',' << ref << ',' << actual << ',' << payload_bits << ',' << payload_bytes << ',' << overhead << ',' << pad << ',' << (int)header_ok << ',' << (int)container_ok << ',' << (int)decode_ok << ',' << (int)raw_equal << ',' << (int)reenc_equal << ',' << reenc_bits << ',' << (err.empty() ? "ok" : err) << ',' << stats << '\n';
        cout.flush();
    }
    return 0;
}
