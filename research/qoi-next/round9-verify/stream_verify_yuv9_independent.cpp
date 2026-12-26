// 第九轮 YUV9（QNY9）独立码流复核：从零按 FORMAT.md/规格实现解析、解码与重编码。
// 不 include 任何 yuv9 头文件；支持 flags bit0 短尾 GH / bit1 标签14截断Rice / bit2 行COPY。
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

static u32 crc32_ieee(const u8* p, size_t n) {
    static u32 tab[256]; static bool init = false;
    if (!init) { for (u32 i = 0; i < 256; ++i) { u32 c = i; for (int k = 0; k < 8; ++k) c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1); tab[i] = c; } init = true; }
    u32 c = 0xFFFFFFFFu; for (size_t i = 0; i < n; ++i) c = tab[(c ^ p[i]) & 255u] ^ (c >> 8); return c ^ 0xFFFFFFFFu;
}
static inline u32 le32(const u8* p) { return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24); }
static inline void put32(u8* p, u32 v) { for (int i = 0; i < 4; ++i) p[i] = (u8)(v >> (8 * i)); }
static inline int widthOf(u32 m) { if (m == 0u) return 0; if (m < 4u) return 2; if (m < 8u) return 3; if (m < 16u) return 4; if (m < 32u) return 5; if (m < 64u) return 6; if (m < 128u) return 7; return 8; }
static const int kWidths[8] = {0, 2, 3, 4, 5, 6, 7, 8};
static inline int widthToTag(int w) { for (int i = 0; i < 8; ++i) if (kWidths[i] == w) return i; return -1; }
static inline u8 zig8(int d) { int s = (int)(int8_t)(u8)d; int u = s >= 0 ? 2 * s : -2 * s - 1; return (u8)(u & 255); }
static inline int unzig8(u32 u) { return (int)(u >> 1) ^ -(int)(u & 1u); }

struct BitWriter {
    vector<u8> bytes; u64 nbits = 0; u64 acc = 0; int have = 0;
    void put(u32 v, int n) {
        if (n <= 0) return;
        u64 mask = n >= 32 ? 0xFFFFFFFFull : ((1ull << n) - 1ull);
        acc |= ((u64)v & mask) << have; have += n; nbits += (u64)n;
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
        size_t byte = (size_t)(pos >> 3); int sh = (int)(pos & 7u); u64 w = 0;
        for (int i = 0; i < 5 && byte + (size_t)i < nbytes; ++i) w |= (u64)data[byte + i] << (8 * i);
        u64 mask = (n == 32) ? 0xFFFFFFFFull : ((1ull << n) - 1ull);
        out = (u32)((w >> sh) & mask); pos += (u64)n; return true;
    }
};

struct Info9 {
    u64 payload_bits = 0, payload_bytes = 0;
    u64 full = 0, left = 0, up = 0, zero = 0, tail_blocks = 0, tail_bytes = 0, tail_up = 0;
    u64 copied_rows = 0, row_flag_bits = 0, left_tag14 = 0, up_tag14 = 0;
    u64 run_short = 0, run_long = 0, run256 = 0;
    u64 same_rows = 0, left_fixed_total = 0, left_rice_total = 0, up_fixed_total = 0, up_rice_total = 0, up_ties_left = 0;
    int flags = 0; bool header_ok = false, container_ok = false;
};

struct GhPlan9 { int tag = 0; int width = 0; int riceK = -1; bool truncRice = false; int totalBits = 0; };
static GhPlan9 analyzeGh(const u8* u, int n, bool tag14) {
    int m = 0; int sums[7] = {0,0,0,0,0,0,0}; int lim = 0;
    for (int i = 0; i < n; ++i) { int v = u[i]; m |= v; for (int k = 0; k < 7; ++k) sums[k] += v >> k; lim += (v < 4) ? (v + 1) : 12; }
    int width = widthOf((u32)m); int best = n * width; int bestK = -1; bool bestTrunc = false;
    int lastK = tag14 ? 5 : 6;
    for (int k = 0; k <= lastK; ++k) { int c = n * (1 + k) + sums[k]; if (c < best) { best = c; bestK = k; bestTrunc = false; } }
    if (tag14) { int c = lim; if (c < best) { best = c; bestK = -1; bestTrunc = true; } }
    GhPlan9 p; p.width = width; p.riceK = bestK; p.truncRice = bestTrunc;
    p.tag = bestTrunc ? 14 : (bestK >= 0 ? 8 + bestK : widthToTag(width));
    p.totalBits = 4 + best; return p;
}
static void writeGh(BitWriter& bw, const u8* u, int n, const GhPlan9& p) {
    if (p.truncRice) {
        bw.put(14u, 4);
        for (int i = 0; i < n; ++i) { u32 v = u[i]; if (v < 4u) { bw.putZeros((int)v); bw.put(1u, 1); } else { bw.putZeros(4); bw.put(v, 8); } }
    } else if (p.riceK >= 0) {
        int k = p.riceK; bw.put((u32)(8 + k), 4); u32 mask = k ? ((1u << k) - 1u) : 0u;
        for (int i = 0; i < n; ++i) { u32 v = u[i]; bw.putZeros((int)(v >> k)); bw.put(1u, 1); if (k) bw.put(v & mask, k); }
    } else { bw.put((u32)p.tag, 4); if (p.width) for (int i = 0; i < n; ++i) bw.put(u[i], p.width); }
}

static vector<u8> encodeYuv9(const vector<u8>& raw, u32 w, u32 h, int flags, Info9& in) {
    BitWriter bw; u32 cw = (w + 1) / 2, ch = (h + 1) / 2;
    vector<u8> prevRow(w, 0), curRow(w, 0);
    const u32 pws[3] = {w, cw, cw}, phs[3] = {h, ch, ch};
    bool shortTail = (flags & 1) != 0, tag14 = (flags & 2) != 0, rowCopy = (flags & 4) != 0;
    size_t rawpos = 0;
    for (int c = 0; c < 3; ++c) {
        u32 pw = pws[c], ph = phs[c];
        for (u32 y = 0; y < ph; ++y) {
            if (rawpos + pw > raw.size()) { fprintf(stderr, "raw too short\n"); exit(2); }
            memcpy(curRow.data(), raw.data() + rawpos, pw); rawpos += pw;
            bool same = (y > 0) && memcmp(curRow.data(), prevRow.data(), pw) == 0;
            if (same) ++in.same_rows;
            if (rowCopy && y > 0) {
                bw.put(same ? 1u : 0u, 1); ++in.row_flag_bits;
                if (same) { ++in.copied_rows; prevRow.swap(curRow); continue; }
            }
            u32 pendingRun = 0;
            auto flushRun = [&]() {
                while (pendingRun > 0) {
                    if (pendingRun >= 256u) { bw.put(15u, 4); bw.put(0u, 1); bw.put(255u, 8); pendingRun -= 256u; ++in.run_long; ++in.run256; }
                    else if (pendingRun >= 4u) { bw.put(15u, 4); bw.put(0u, 1); bw.put(pendingRun - 1u, 8); pendingRun = 0; ++in.run_long; }
                    else { for (u32 i = 0; i < pendingRun; ++i) { bw.put(0u, 4); ++in.run_short; } pendingRun = 0; }
                }
            };
            for (u32 x = 0; x < pw; x += 16u) {
                int n = (int)min<u32>(16u, pw - x);
                u8 ul[16] = {0}, uu[16] = {0}; int ml = 0;
                int prev = (x == 0) ? 0 : curRow[x - 1];
                for (int j = 0; j < n; ++j) { int s = curRow[x + (u32)j]; int vl = (int)zig8(s - prev); prev = s; ul[j] = (u8)vl; ml |= vl; if (y > 0) uu[j] = zig8(s - prevRow[x + (u32)j]); }
                if (n == 16) { ++in.full; if (ml == 0) { ++pendingRun; ++in.zero; continue; } }
                else { ++in.tail_blocks; in.tail_bytes += (u64)n; }
                if (pendingRun) flushRun();
                if (n < 16 && !shortTail) { for (int j = 0; j < n; ++j) bw.put(curRow[x + (u32)j], 8); continue; }
                GhPlan9 lm = analyzeGh(ul, n, tag14);
                bool takeUp = false; GhPlan9 um;
                if (y > 0) { um = analyzeGh(uu, n, tag14); if (um.totalBits + 5 < lm.totalBits) takeUp = true; else if (um.totalBits + 5 == lm.totalBits) ++in.up_ties_left; }
                if (takeUp) {
                    bw.put(15u, 4); bw.put(1u, 1); writeGh(bw, uu, n, um); ++in.up;
                    if (n < 16) ++in.tail_up; if (um.truncRice) ++in.up_tag14;
                    if (um.riceK >= 0) ++in.up_rice_total; else if (!um.truncRice) ++in.up_fixed_total;
                } else {
                    writeGh(bw, ul, n, lm); ++in.left; if (lm.truncRice) ++in.left_tag14;
                    if (lm.riceK >= 0) ++in.left_rice_total; else if (!lm.truncRice) ++in.left_fixed_total;
                }
            }
            if (pendingRun) flushRun();
            prevRow.swap(curRow);
        }
    }
    if (rawpos != raw.size()) { fprintf(stderr, "raw size mismatch\n"); exit(2); }
    bw.finish();
    in.payload_bits = bw.nbits; in.payload_bytes = bw.bytes.size(); in.flags = flags;
    u8 hdr[20]; memset(hdr, 0, sizeof hdr); memcpy(hdr, "QNY9", 4); hdr[4] = 2; hdr[5] = 0; hdr[6] = (u8)flags; hdr[7] = 0;
    put32(hdr + 8, w); put32(hdr + 12, h); put32(hdr + 16, (u32)((u64)w * h + 2ull * cw * ch));
    u64 total = 20 + bw.bytes.size() + 12;
    u8 tail[12]; put32(tail, (u32)bw.nbits); put32(tail + 4, (u32)total);
    vector<u8> all; all.reserve((size_t)total); all.insert(all.end(), hdr, hdr + 20); all.insert(all.end(), bw.bytes.begin(), bw.bytes.end()); all.insert(all.end(), tail, tail + 8);
    u32 crc = crc32_ieee(all.data(), all.size()); put32(tail + 8, crc); all.insert(all.end(), tail + 8, tail + 12);
    return all;
}

static bool decodeGh(BitReader& br, int tag, vector<u8>& cur, const vector<u8>* above, u32 x, int n, bool tag14, string& err) {
    if (tag < 0 || tag > 14) { err = "illegal_nested_tag"; return false; }
    int prev = above ? 0 : (x == 0 ? 0 : cur[x - 1]);
    auto putSample = [&](int i, u32 u) -> void {
        int d = unzig8(u); int val = above ? ((int)(*above)[x + (u32)i] + d) : (prev + d);
        cur[x + (u32)i] = (u8)val; if (!above) prev = (int)cur[x + (u32)i];
    };
    if (tag < 8) {
        int ww = kWidths[tag];
        for (int i = 0; i < n; ++i) { u32 u = 0; if (ww && !br.read(ww, u)) { err = "truncated_payload"; return false; } putSample(i, u); }
    } else if (tag == 14 && tag14) {
        for (int i = 0; i < n; ++i) {
            int zeros = 0;
            while (zeros < 4) { u32 b; if (!br.read(1, b)) { err = "truncated_payload"; return false; } if (b != 0u) break; ++zeros; }
            u32 u;
            if (zeros < 4) u = (u32)zeros;
            else { if (!br.read(8, u)) { err = "truncated_payload"; return false; } if (u < 4u) { err = "noncanonical_tag14"; return false; } }
            putSample(i, u);
        }
    } else {
        int k = tag - 8;
        for (int i = 0; i < n; ++i) {
            int q = 0;
            for (;;) { u32 b; if (!br.read(1, b)) { err = "truncated_payload"; return false; } if (b == 1u) break; ++q; if (q > 255) { err = "overlong_unary"; return false; } }
            u32 rem = 0; if (k && !br.read(k, rem)) { err = "truncated_payload"; return false; }
            u32 u = ((u32)q << k) | rem; if (u > 255u) { err = "u_out_of_range"; return false; }
            putSample(i, u);
        }
    }
    return true;
}

static bool decodeYuv9(const vector<u8>& s, u32 wantW, u32 wantH, int wantFlags, vector<u8>& out, Info9& in, string& err) {
    if (s.size() < 32) { err = "truncated_stream"; return false; }
    if (memcmp(s.data(), "QNY9", 4) != 0) { err = "bad_magic"; return false; }
    if (s[4] != 2) { err = "bad_version"; return false; }
    if (s[5] != 0) { err = "unsupported_layout"; return false; }
    int flags = s[6]; if ((flags & ~7) != 0) { err = "unsupported_flags"; return false; }
    if (s[7] != 0) { err = "bad_reserved"; return false; }
    u32 w = le32(s.data() + 8), h = le32(s.data() + 12);
    if (w != wantW || h != wantH) { err = "dims_mismatch"; return false; }
    u32 cw = (w + 1) / 2, ch = (h + 1) / 2; u64 rawBytes = (u64)w * h + 2ull * cw * ch;
    if ((u64)le32(s.data() + 16) != rawBytes) { err = "raw_size_mismatch"; return false; }
    u32 bits = le32(s.data() + s.size() - 12), totalBytes = le32(s.data() + s.size() - 8), crc = le32(s.data() + s.size() - 4);
    u64 pbytes = ((u64)bits + 7) / 8;
    if (totalBytes != s.size() || 20 + pbytes + 12 != s.size()) { err = "length_mismatch"; return false; }
    if (crc32_ieee(s.data(), s.size() - 4) != crc) { err = "crc_mismatch"; return false; }
    if ((bits & 7u) != 0u && ((u32)s[20 + pbytes - 1] >> (bits & 7u)) != 0) { err = "nonzero_padding"; return false; }
    if (flags != wantFlags) { err = "flags_mismatch"; return false; }
    in.header_ok = true; in.container_ok = true; in.flags = flags; in.payload_bits = bits; in.payload_bytes = pbytes;
    bool shortTail = (flags & 1) != 0, tag14 = (flags & 2) != 0, rowCopy = (flags & 4) != 0;
    BitReader br{s.data() + 20, (u64)bits, (size_t)pbytes, 0};
    out.assign((size_t)rawBytes, 0);
    vector<u8> prevRow(w, 0), curRow(w, 0);
    const u32 pws[3] = {w, cw, cw}, phs[3] = {h, ch, ch};
    size_t outpos = 0;
    for (int c = 0; c < 3; ++c) {
        u32 pw = pws[c], ph = phs[c];
        for (u32 y = 0; y < ph; ++y) {
            if (rowCopy && y > 0) {
                u32 bit; if (!br.read(1, bit)) { err = "truncated_payload"; return false; }
                ++in.row_flag_bits;
                if (bit == 1u) { memcpy(curRow.data(), prevRow.data(), pw); ++in.copied_rows; memcpy(out.data() + outpos, curRow.data(), pw); outpos += pw; prevRow.swap(curRow); continue; }
            }
            u32 runRemaining = 0;
            for (u32 x = 0; x < pw; x += 16u) {
                u32 nu = pw - x < 16u ? pw - x : 16u; int n = (int)nu;
                if (n < 16 && !shortTail) {
                    if (runRemaining != 0u) { err = "run_crosses_row"; return false; }
                    for (int j = 0; j < n; ++j) { u32 v; if (!br.read(8, v)) { err = "truncated_payload"; return false; } curRow[x + (u32)j] = (u8)v; }
                    ++in.tail_blocks; in.tail_bytes += (u64)n; break;
                }
                if (runRemaining > 0u) {
                    if (n < 16) { err = "run_crosses_row"; return false; }
                    int pv = (x == 0) ? 0 : curRow[x - 1]; memset(curRow.data() + x, pv, 16); --runRemaining; ++in.zero; continue;
                }
                u32 tag; if (!br.read(4, tag)) { err = "truncated_payload"; return false; }
                if (tag == 15u) {
                    u32 ext; if (!br.read(1, ext)) { err = "truncated_payload"; return false; }
                    if (ext == 0u) {
                        u32 cc; if (!br.read(8, cc)) { err = "truncated_payload"; return false; }
                        u32 count = cc + 1u; u32 fullRemaining = (n == 16) ? ((pw - x) / 16u) : 0u;
                        if (count > fullRemaining) { err = "run_crosses_row"; return false; }
                        int pv = (x == 0) ? 0 : curRow[x - 1]; memset(curRow.data() + x, pv, 16); runRemaining = count - 1u; ++in.zero;
                    } else {
                        if (y == 0u) { err = "up_on_first_row"; return false; }
                        u32 bt; if (!br.read(4, bt)) { err = "truncated_payload"; return false; }
                        if (bt == 15u) { err = "illegal_nested_tag"; return false; }
                        if (!decodeGh(br, (int)bt, curRow, &prevRow, x, n, tag14, err)) return false;
                        ++in.up; if (n < 16) { ++in.tail_blocks; in.tail_bytes += (u64)n; ++in.tail_up; } if (tag14 && bt == 14u) ++in.up_tag14;
                    }
                } else {
                    if (!decodeGh(br, (int)tag, curRow, nullptr, x, n, tag14, err)) return false;
                    if (n < 16) { ++in.tail_blocks; in.tail_bytes += (u64)n; ++in.left; } else { ++in.full; if (tag == 0u) ++in.zero; else ++in.left; }
                    if (tag14 && tag == 14u) ++in.left_tag14;
                }
            }
            if (runRemaining != 0u) { err = "run_crosses_row"; return false; }
            if (outpos + pw > out.size()) { err = "output_overflow"; return false; }
            memcpy(out.data() + outpos, curRow.data(), pw); outpos += pw; prevRow.swap(curRow);
        }
    }
    if (outpos != out.size()) { err = "output_size"; return false; }
    if (br.pos != (u64)bits) { err = "bit_length_mismatch"; return false; }
    return true;
}

static vector<u8> readFile(const string& p) { ifstream f(p, ios::binary); if (!f) { fprintf(stderr, "cannot open %s\n", p.c_str()); exit(2); } f.seekg(0, ios::end); i64 n = f.tellg(); f.seekg(0, ios::beg); vector<u8> d((size_t)n); if (n > 0) f.read((char*)d.data(), n); return d; }

int main(int argc, char** argv) {
    if (argc != 2) { fprintf(stderr, "usage: %s manifest.tsv\n", argv[0]); return 2; }
    ifstream mf(argv[1]); if (!mf) { fprintf(stderr, "cannot open manifest\n"); return 2; }
    cout << "flags,id,w,h,expected_bytes,ref,actual_bytes,payload_bits,payload_bytes,overhead_bytes,pad_bits,header_ok,container_ok,decode_ok,raw_equal,reencode_equal,reenc_payload_bits,err,stats\n";
    string line;
    while (getline(mf, line)) {
        if (line.empty()) continue;
        vector<string> c; size_t st = 0;
        while (true) { size_t t = line.find('\t', st); if (t == string::npos) { c.push_back(line.substr(st)); break; } c.push_back(line.substr(st, t - st)); st = t + 1; }
        if (c.size() < 8) { fprintf(stderr, "bad manifest\n"); return 2; }
        int flags = stoi(c[0]); string id = c[1]; u32 w = (u32)stoul(c[2]), h = (u32)stoul(c[3]);
        string rawPath = c[4], streamPath = c[5]; u64 expected = stoull(c[6]); u64 ref = stoull(c[7]);
        vector<u8> stream = readFile(streamPath); vector<u8> raw = readFile(rawPath);
        Info9 di; vector<u8> dec; string err;
        bool decode_ok = decodeYuv9(stream, w, h, flags, dec, di, err);
        bool raw_equal = decode_ok && dec == raw;
        Info9 ei; vector<u8> re = encodeYuv9(raw, w, h, flags, ei);
        bool reenc_equal = (re == stream);
        u64 actual = stream.size(); u64 pbytes = ei.payload_bytes;
        u64 overhead = actual >= pbytes ? actual - pbytes : 0;
        int pad = (int)(pbytes * 8 - ei.payload_bits);
        stringstream ss; ss << "full=" << ei.full << ";left=" << ei.left << ";up=" << ei.up << ";zero=" << ei.zero
                           << ";tail_blocks=" << ei.tail_blocks << ";tail_bytes=" << ei.tail_bytes << ";tail_up=" << ei.tail_up
                           << ";copied_rows=" << ei.copied_rows << ";row_flag_bits=" << ei.row_flag_bits
                           << ";left_tag14=" << ei.left_tag14 << ";up_tag14=" << ei.up_tag14
                           << ";run_short=" << ei.run_short << ";run_long=" << ei.run_long << ";run256=" << ei.run256
                           << ";same_rows=" << ei.same_rows << ";left_fixed_total=" << ei.left_fixed_total << ";left_rice_total=" << ei.left_rice_total
                           << ";up_fixed_total=" << ei.up_fixed_total << ";up_rice_total=" << ei.up_rice_total << ";up_ties_left=" << ei.up_ties_left;
        cout << flags << ',' << id << ',' << w << ',' << h << ',' << expected << ',' << ref << ',' << actual << ',' << ei.payload_bits << ',' << pbytes << ',' << overhead << ',' << pad << ',' << (int)di.header_ok << ',' << (int)di.container_ok << ',' << (int)decode_ok << ',' << (int)raw_equal << ',' << (int)reenc_equal << ',' << ei.payload_bits << ',' << (err.empty() ? "ok" : err) << ',' << ss.str() << '\n';
        cout.flush();
    }
    return 0;
}
