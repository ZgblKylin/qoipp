// 第八轮独立负测试：按 FORMAT.md 自造/变异码流，验证两个实际解码器的拒绝行为与错误码。
// 不复制 codec 的测试代码；链接被测 codec 头文件（被测对象），测试流由本文件从规格构造。
#include "qn_rgb8.hpp"
#include "yuv8_codec.hpp"
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <vector>
using namespace std;
using u8 = uint8_t; using u32 = uint32_t; using u64 = uint64_t;

static u32 crc32_ieee(const u8* p, size_t n) {
    static u32 tab[256]; static bool init = false;
    if (!init) { for (u32 i = 0; i < 256; ++i) { u32 c = i; for (int k = 0; k < 8; ++k) c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1); tab[i] = c; } init = true; }
    u32 c = 0xFFFFFFFFu; for (size_t i = 0; i < n; ++i) c = tab[(c ^ p[i]) & 255u] ^ (c >> 8); return c ^ 0xFFFFFFFFu;
}
static void put32(u8* p, u32 v) { for (int i = 0; i < 4; ++i) p[i] = (u8)(v >> (8 * i)); }
static void put64(u8* p, u64 v) { for (int i = 0; i < 8; ++i) p[i] = (u8)(v >> (8 * i)); }

struct BitW {
    vector<u8> bytes; u64 nbits = 0; u64 acc = 0; int have = 0;
    void put(u32 v, int n) { if (n <= 0) return; u64 mask = n >= 32 ? 0xFFFFFFFFull : ((1ull << n) - 1ull); acc |= ((u64)v & mask) << have; have += n; nbits += (u64)n; while (have >= 8) { bytes.push_back((u8)(acc & 255u)); acc >>= 8; have -= 8; } }
    void zeros(int n) { while (n >= 24) { put(0, 24); n -= 24; } if (n > 0) put(0, n); }
    void finish() { if (have > 0) { bytes.push_back((u8)(acc & 255u)); acc = 0; have = 0; } }
};

static vector<u8> makeRgbStream(u32 w, u32 h, u64 payloadBits, vector<u8> payload) {
    size_t pbytes = (size_t)((payloadBits + 7) / 8);
    if (payload.size() < pbytes) payload.resize(pbytes, 0);
    vector<u8> s(20 + pbytes + 12, 0);
    memcpy(s.data(), "QNRG", 4); s[4] = 1; s[5] = 0; s[6] = 1; s[7] = 20;
    put32(s.data() + 8, w); put32(s.data() + 12, h); put32(s.data() + 16, crc32_ieee(s.data(), 16));
    memcpy(s.data() + 20, payload.data(), pbytes);
    u8* tail = s.data() + 20 + pbytes; put64(tail, payloadBits); put32(tail + 8, crc32_ieee(payload.data(), pbytes));
    return s;
}
static void fixRgbHeaderCrc(vector<u8>& s) { put32(s.data() + 16, crc32_ieee(s.data(), 16)); }
static void fixRgbPayloadCrc(vector<u8>& s) {
    u64 bits = 0; for (int i = 0; i < 8; ++i) bits |= (u64)s[s.size() - 12 + i] << (8 * i);
    size_t pbytes = (size_t)((bits + 7) / 8);
    put32(s.data() + s.size() - 4, crc32_ieee(s.data() + 20, pbytes));
}
static vector<u8> makeYuvStream(u32 w, u32 h, u32 payloadBits, vector<u8> payload) {
    size_t pbytes = (size_t)((payloadBits + 7) / 8);
    if (payload.size() < pbytes) payload.resize(pbytes, 0);
    size_t raw = (size_t)w * h + 2ull * ((w + 1) / 2) * ((h + 1) / 2);
    vector<u8> s(20 + pbytes + 12, 0);
    memcpy(s.data(), "QNY8", 4); s[4] = 1; s[5] = 0; s[6] = 0; s[7] = 0;
    put32(s.data() + 8, w); put32(s.data() + 12, h); put32(s.data() + 16, (u32)raw);
    memcpy(s.data() + 20, payload.data(), pbytes);
    u8* tail = s.data() + 20 + pbytes; put32(tail, payloadBits); put32(tail + 4, (u32)s.size());
    put32(tail + 8, crc32_ieee(s.data(), s.size() - 4));
    return s;
}
static void fixYuvCrc(vector<u8>& s) { put32(s.data() + s.size() - 4, crc32_ieee(s.data(), s.size() - 4)); }
static vector<u8> readFile(const string& p) { ifstream f(p, ios::binary); if (!f) { fprintf(stderr, "cannot open %s\n", p.c_str()); exit(2); } f.seekg(0, ios::end); long long n = f.tellg(); f.seekg(0, ios::beg); vector<u8> d((size_t)n); if (n > 0) f.read((char*)d.data(), n); return d; }

struct Log {
    ofstream& o; int cases = 0, passed = 0;
    Log(ofstream& out) : o(out) {}
    void row(const string& codec, const string& suite, const string& name, long long n, long long p, const string& expect, const string& observed, const string& detail = "") {
        cases += (int)n; passed += (int)p;
        o << codec << ',' << suite << ',' << name << ',' << n << ',' << p << ',' << expect << ',' << observed << ',' << '"' << detail << '"' << '\n';
    }
    void one(const string& codec, const string& suite, const string& name, const string& expected, const string& actual, const string& detail = "") {
        bool pass = (expected == actual) || (expected == "reject" && actual != "OK") || (actual.rfind(expected + "+", 0) == 0 && actual.find("bad") == string::npos);
        row(codec, suite, name, 1, pass ? 1 : 0, expected, actual, detail);
    }
};

static string rgbStatus(qnrgb8::Status s) { return string(qnrgb8::status_name(s)); }
static string rgbDecodeOutcome(const vector<u8>& s, long long* rawLen = nullptr) {
    size_t rawlen = 0;
    if (s.size() >= 20 && memcmp(s.data(), "QNRG", 4) == 0) {
        u32 w = (u32)s[8] | ((u32)s[9] << 8) | ((u32)s[10] << 16) | ((u32)s[11] << 24);
        u32 h = (u32)s[12] | ((u32)s[13] << 8) | ((u32)s[14] << 16) | ((u32)s[15] << 24);
        if (w > 0 && h > 0 && w <= (1u << 24) && h <= (1u << 24) && (u64)w * h * 3 <= (256ull << 20)) rawlen = (size_t)w * h * 3;
    }
    if (rawlen == 0) rawlen = 1 << 20;
    vector<u8> out(rawlen, 0xCC);
    size_t rl = 0;
    qnrgb8::Status st = qnrgb8::decode(s.data(), s.size(), out.data(), out.size(), &rl, nullptr);
    if (rawLen) *rawLen = (long long)rl;
    return rgbStatus(st);
}

struct YuvSink : yuv8::ByteSink {
    vector<u8> out;
    void write(const u8* d, size_t n) override { out.insert(out.end(), d, d + n); }
};
static string yuvDecodeOutcome(const vector<u8>& s, vector<u8>* decoded = nullptr) {
    YuvSink sink;
    try { yuv8::decodeI420(s.data(), s.size(), sink); }
    catch (const yuv8::CodecError& e) { return e.code; }
    catch (...) { return "other_exception"; }
    if (decoded) *decoded = sink.out;
    return "OK";
}

int main(int argc, char** argv) {
    if (argc < 4) { fprintf(stderr, "usage: %s out.csv <rgb_win02.rgb8> <yuv_win02.yuv8>\n", argv[0]); return 2; }
    ofstream out(argv[1]); if (!out) { fprintf(stderr, "cannot open out\n"); return 2; }
    out << "codec,suite,case,cases,passed,expect,observed,detail\n";
    Log L(out);
    const vector<u8> rgbBig = readFile(argv[2]);
    const vector<u8> yuvBig = readFile(argv[3]);

    // ============ RGB8 =============
    // 手工样例 B: 8x1 全黑，1 个 RUN 1 组 => payload 01 00, bits=10.
    vector<u8> rgbBlack = makeRgbStream(8, 1, 10, {0x01, 0x00});
    { size_t rl = 0; vector<u8> raw(24, 0); auto st = qnrgb8::decode(rgbBlack.data(), rgbBlack.size(), raw.data(), raw.size(), &rl, nullptr); L.one("rgb8", "baseline", "valid_black8x1", "OK", rgbStatus(st)); }
    // 截断：样例 B 所有长度 0..33.
    { long long n = 0, rej = 0; string codes; map<string,int> hist;
      for (size_t len = 0; len < rgbBlack.size(); ++len) { vector<u8> t(rgbBlack.begin(), rgbBlack.begin() + len); auto o = rgbDecodeOutcome(t); ++n; if (o != "OK") ++rej; hist[o]++; }
      for (auto& kv : hist) codes += kv.first + "=" + to_string(kv.second) + ";";
      L.row("rgb8", "truncation", "sampleB_all_prefix_lengths_0_33", n, rej, "reject", "", codes); }
    // 大流截断（前后边界 + 中间点）
    { vector<size_t> lens = {0, 3, 4, 19, 20, 21, rgbBig.size() - 13, rgbBig.size() - 12, rgbBig.size() - 5, rgbBig.size() - 1}; long long n = 0, rej = 0; string codes;
      for (size_t len : lens) { vector<u8> t(rgbBig.begin(), rgbBig.begin() + len); auto o = rgbDecodeOutcome(t); ++n; if (o != "OK") ++rej; codes += o + ";"; }
      L.row("rgb8", "truncation", "win02_boundary_truncations", n, rej, "reject", "", codes); }
    // 尾随
    { vector<u8> t = rgbBlack; t.push_back(0); L.one("rgb8", "trailing", "append_1_byte", "ERR_TRAILING", rgbDecodeOutcome(t));
      t = rgbBlack; t.insert(t.end(), 7, 0xAB); L.one("rgb8", "trailing", "append_7_bytes", "ERR_TRAILING", rgbDecodeOutcome(t)); }
    // 头 CRC / 头字段
    { vector<u8> t = rgbBlack; t[16] ^= 1; L.one("rgb8", "header", "header_crc_flip", "ERR_HEADER_CRC", rgbDecodeOutcome(t));
      t = rgbBlack; t[0] ^= 0x20; L.one("rgb8", "header", "bad_magic", "ERR_MAGIC", rgbDecodeOutcome(t));
      t = rgbBlack; t[4] = 2; fixRgbHeaderCrc(t); L.one("rgb8", "header", "bad_version", "ERR_VERSION", rgbDecodeOutcome(t));
      t = rgbBlack; t[5] = 1; fixRgbHeaderCrc(t); L.one("rgb8", "header", "bad_layout", "ERR_LAYOUT", rgbDecodeOutcome(t));
      t = rgbBlack; t[6] = 0; fixRgbHeaderCrc(t); L.one("rgb8", "header", "bad_flags", "ERR_FLAGS", rgbDecodeOutcome(t));
      t = rgbBlack; t[7] = 19; fixRgbHeaderCrc(t); L.one("rgb8", "header", "bad_header_bytes", "ERR_HEADER_BYTES", rgbDecodeOutcome(t));
      t = rgbBlack; put32(t.data() + 8, 0); fixRgbHeaderCrc(t); L.one("rgb8", "header", "zero_width", "ERR_DIMENSIONS", rgbDecodeOutcome(t));
      t = rgbBlack; put32(t.data() + 8, (1u << 24) + 1); fixRgbHeaderCrc(t); L.one("rgb8", "header", "width_above_max", "ERR_DIMENSIONS", rgbDecodeOutcome(t)); }
    // payload CRC / 尾 CRC 位翻转（小样例全部 272 bit + win02 300 个采样 bit）
    { long long n = 0, rej = 0; map<string,int> hist;
      for (size_t i = 0; i < rgbBlack.size() * 8; ++i) { vector<u8> t = rgbBlack; t[i >> 3] ^= (u8)(1u << (i & 7)); auto o = rgbDecodeOutcome(t); ++n; if (o != "OK") ++rej; hist[o]++; }
      string codes; for (auto& kv : hist) codes += kv.first + "=" + to_string(kv.second) + ";";
      L.row("rgb8", "bitflip", "sampleB_every_bit_272", n, rej, "reject", "", codes); }
    { long long n = 0, rej = 0; map<string,int> hist;
      for (size_t i = 0; i < 300; ++i) { size_t pos = (i * 7919u + 13u) % rgbBig.size(); int bit = (int)(i % 8); vector<u8> t = rgbBig; t[pos] ^= (u8)(1u << bit); auto o = rgbDecodeOutcome(t); ++n; if (o != "OK") ++rej; hist[o]++; }
      string codes; for (auto& kv : hist) codes += kv.first + "=" + to_string(kv.second) + ";";
      L.row("rgb8", "bitflip", "win02_sampled_300_bits", n, rej, "reject", "", codes); }
    // 补零位/位长
    { vector<u8> t = rgbBlack; u64 bits = 10; size_t pbytes = (bits + 7) / 8; t[20 + pbytes - 1] |= 0x80; fixRgbPayloadCrc(t); L.one("rgb8", "padding", "nonzero_pad_bit", "ERR_PADDING", rgbDecodeOutcome(t));
      t = rgbBlack; put64(t.data() + t.size() - 12, 11); fixRgbPayloadCrc(t); L.one("rgb8", "bits", "payload_bits_plus1", "ERR_BITS", rgbDecodeOutcome(t));
      t = rgbBlack; put64(t.data() + t.size() - 12, 9); fixRgbPayloadCrc(t); L.one("rgb8", "bits", "payload_bits_minus1", "ERR_BITS", rgbDecodeOutcome(t)); }
    // 语法错误：COPY_UP 首行、宽超 49152 预算、RUN 越界、QOI 非法（0xFF / 空槽 INDEX）
    { BitW bw; bw.put(7, 3); bw.finish(); vector<u8> t = makeRgbStream(8, 1, 3, bw.bytes); L.one("rgb8", "prefix", "copy_up_on_first_row", "ERR_PREFIX", rgbDecodeOutcome(t)); }
    { // width=16385 (row_bytes=49155>49152), h=2. row0 全黑: 2048 个完整组 => 8 个 256-RUN token, 然后 1 像素短尾.
      BitW bw; for (int i = 0; i < 8; ++i) { bw.put(1, 2); bw.put(255, 8); } bw.put(0, 24);
      bw.put(7, 3); bw.finish(); u64 totalBits = 8 * 10 + 24 + 3;
      vector<u8> t = makeRgbStream(16385, 2, totalBits, bw.bytes); L.one("rgb8", "prefix", "copy_up_width_over_49152", "ERR_PREFIX", rgbDecodeOutcome(t)); }
    { BitW bw; bw.put(1, 2); bw.put(1, 8); bw.finish(); vector<u8> t = makeRgbStream(8, 1, 10, bw.bytes); L.one("rgb8", "run", "run_count_over_full_groups", "ERR_RUN", rgbDecodeOutcome(t)); }
    { BitW bw; bw.put(3, 3); bw.put(1, 8); bw.put(0xFF, 8); bw.finish(); vector<u8> t = makeRgbStream(8, 1, 19, bw.bytes); L.one("rgb8", "qoi", "qoi_invalid_0xff", "ERR_QOI_CODE", rgbDecodeOutcome(t)); }
    { BitW bw; bw.put(3, 3); bw.put(1, 8); bw.put(0x00, 8); bw.finish(); vector<u8> t = makeRgbStream(8, 1, 19, bw.bytes); L.one("rgb8", "qoi", "qoi_empty_index_slot", "ERR_QOI_CODE", rgbDecodeOutcome(t)); }
    // 合法 MASK 示例：8x1 全黑但第一像素为红色 DIFF? 用 0xFE RGB 码字: mask=1, code FE 01 02 03 => 像素 (1,2,3).
    { BitW bw; bw.put(3, 3); bw.put(1, 8); bw.put(0xFE, 8); bw.put(1, 8); bw.put(2, 8); bw.put(3, 8); bw.finish(); vector<u8> t = makeRgbStream(8, 1, 43, bw.bytes); vector<u8> raw(24, 0); size_t rl = 0; auto st = qnrgb8::decode(t.data(), t.size(), raw.data(), raw.size(), &rl, nullptr); bool ok = st == qnrgb8::OK && raw[0] == 1 && raw[1] == 2 && raw[2] == 3 && raw[3] == 1 && raw[4] == 2 && raw[5] == 3; L.one("rgb8", "positive", "mask_rgb_pixel_valid", "OK", rgbStatus(st) + (ok ? "+pixel_ok" : "+pixel_bad")); }
    // 容量查询
    { size_t rl = 123; auto st0 = qnrgb8::decode(rgbBlack.data(), rgbBlack.size(), nullptr, 0, &rl, nullptr); L.one("rgb8", "capacity", "null_raw_reports_capacity", "ERR_CAPACITY", rgbStatus(st0) + "+rawlen=" + to_string(rl));
      vector<u8> small(23, 0); st0 = qnrgb8::decode(rgbBlack.data(), rgbBlack.size(), small.data(), small.size(), &rl, nullptr); L.one("rgb8", "capacity", "small_raw_reports_capacity", "ERR_CAPACITY", rgbStatus(st0)); }

    // ============ YUV8 =============
    // 用被测 encoder 生成一个 16x1 全零合法流（132 bits，pad 4）。
    vector<u8> yuvRaw(16 + 2 * 8 * 1, 0);
    vector<u8> yuvSmall;
    { struct Src : yuv8::RowSource { const vector<u8>& r; size_t p = 0; Src(const vector<u8>& x) : r(x) {} void read(u8* d, size_t n) override { memcpy(d, r.data() + p, n); p += n; } } src(yuvRaw); struct Snk : yuv8::ByteSink { vector<u8> o; void write(const u8* d, size_t n) override { o.insert(o.end(), d, d + n); } } snk; yuv8::encodeI420(16, 1, src, snk); yuvSmall = snk.o; }
    { vector<u8> dec; string o = yuvDecodeOutcome(yuvSmall, &dec); bool ok = o == "OK" && dec == yuvRaw; L.one("yuv8", "baseline", "valid_16x1_zero_encoded", "OK", o + (ok ? "+raw_equal" : "+raw_bad")); }
    // 截断：0..48 全长度 + 大流边界.
    { long long n = 0, rej = 0; map<string,int> hist; for (size_t len = 0; len < yuvSmall.size(); ++len) { vector<u8> t(yuvSmall.begin(), yuvSmall.begin() + len); auto o = yuvDecodeOutcome(t); ++n; if (o != "OK") ++rej; hist[o]++; } string codes; for (auto& kv : hist) codes += kv.first + "=" + to_string(kv.second) + ";"; L.row("yuv8", "truncation", "small16x1_all_prefix_lengths_0_48", n, rej, "reject", "", codes); }
    { vector<size_t> lens = {0, 19, 20, 31, 32, 33, yuvBig.size() - 13, yuvBig.size() - 12, yuvBig.size() - 1}; long long n = 0, rej = 0; string codes; for (size_t len : lens) { vector<u8> t(yuvBig.begin(), yuvBig.begin() + len); auto o = yuvDecodeOutcome(t); ++n; if (o != "OK") ++rej; codes += o + ";"; } L.row("yuv8", "truncation", "win02_boundary_truncations", n, rej, "reject", "", codes); }
    { vector<u8> t = yuvSmall; t.push_back(0); L.one("yuv8", "trailing", "append_1_byte", "length_mismatch", yuvDecodeOutcome(t)); t.insert(t.end(), 5, 0xCD); L.one("yuv8", "trailing", "append_6_bytes", "length_mismatch", yuvDecodeOutcome(t)); }
    // 位翻转全扫（small 392 bit）+ 大流 300 采样.
    { long long n = 0, rej = 0; map<string,int> hist; for (size_t i = 0; i < yuvSmall.size() * 8; ++i) { vector<u8> t = yuvSmall; t[i >> 3] ^= (u8)(1u << (i & 7)); auto o = yuvDecodeOutcome(t); ++n; if (o != "OK") ++rej; hist[o]++; } string codes; for (auto& kv : hist) codes += kv.first + "=" + to_string(kv.second) + ";"; L.row("yuv8", "bitflip", "small_every_bit", n, rej, "reject", "", codes); }
    { long long n = 0, rej = 0; map<string,int> hist; for (size_t i = 0; i < 300; ++i) { size_t pos = (i * 7919u + 17u) % yuvBig.size(); int bit = (int)(i % 8); vector<u8> t = yuvBig; t[pos] ^= (u8)(1u << bit); auto o = yuvDecodeOutcome(t); ++n; if (o != "OK") ++rej; hist[o]++; } string codes; for (auto& kv : hist) codes += kv.first + "=" + to_string(kv.second) + ";"; L.row("yuv8", "bitflip", "win02_sampled_300_bits", n, rej, "reject", "", codes); }
    // 头字段（均修 CRC 以越过 CRC 检查）；bad_magic 也修 CRC.
    { vector<u8> t = yuvSmall; t[0] ^= 0x20; fixYuvCrc(t); L.one("yuv8", "header", "bad_magic", "bad_magic", yuvDecodeOutcome(t));
      t = yuvSmall; t[4] = 2; fixYuvCrc(t); L.one("yuv8", "header", "bad_version", "bad_version", yuvDecodeOutcome(t));
      t = yuvSmall; t[5] = 1; fixYuvCrc(t); L.one("yuv8", "header", "unsupported_layout", "unsupported_layout", yuvDecodeOutcome(t));
      t = yuvSmall; t[6] = 1; fixYuvCrc(t); L.one("yuv8", "header", "unsupported_flags", "unsupported_flags", yuvDecodeOutcome(t));
      t = yuvSmall; t[7] = 1; fixYuvCrc(t); L.one("yuv8", "header", "bad_reserved", "bad_reserved", yuvDecodeOutcome(t));
      t = yuvSmall; put32(t.data() + 8, 0); fixYuvCrc(t); L.one("yuv8", "header", "zero_width", "bad_dimensions", yuvDecodeOutcome(t));
      t = yuvSmall; put32(t.data() + 8, 65537); fixYuvCrc(t); L.one("yuv8", "header", "dimension_limit", "dimension_limit", yuvDecodeOutcome(t));
      t = yuvSmall; put32(t.data() + 8, 32768); put32(t.data() + 12, 16384); fixYuvCrc(t); L.one("yuv8", "header", "capacity_exceeded", "capacity_exceeded", yuvDecodeOutcome(t));
      t = yuvSmall; put32(t.data() + 16, 33); fixYuvCrc(t); L.one("yuv8", "header", "raw_size_mismatch", "raw_size_mismatch", yuvDecodeOutcome(t)); }
    // 尾字段 / 长度 / CRC
    { vector<u8> t = yuvSmall; t.back() ^= 1; L.one("yuv8", "tail", "crc_field_flip", "crc_mismatch", yuvDecodeOutcome(t));
      t = yuvSmall; t[20] ^= 1; L.one("yuv8", "tail", "payload_bitflip", "crc_mismatch", yuvDecodeOutcome(t));
      t = yuvSmall; u32 tb = 0; for (int i = 0; i < 4; ++i) tb |= (u32)t[t.size() - 12 + i] << (8 * i); put32(t.data() + t.size() - 12, tb + 1); L.one("yuv8", "tail", "payload_bits_plus1_same_bytecount", "crc_mismatch", yuvDecodeOutcome(t));
      t = yuvSmall; u32 tb2 = 0; for (int i = 0; i < 4; ++i) tb2 |= (u32)t[t.size() - 8 + i] << (8 * i); put32(t.data() + t.size() - 8, tb2 + 1); L.one("yuv8", "tail", "total_bytes_plus1", "length_mismatch", yuvDecodeOutcome(t)); }
    // 补零非零 / payload_bits 语义
    { u32 bits = 0; for (int i = 0; i < 4; ++i) bits |= (u32)yuvSmall[yuvSmall.size() - 12 + i] << (8 * i); size_t pbytes = (bits + 7) / 8; L.row("yuv8", "info", "small_payload_bits", 1, 1, "info", to_string(bits), "pbytes=" + to_string(pbytes));
      vector<u8> t = yuvSmall; t[20 + pbytes - 1] |= 0x80; fixYuvCrc(t); L.one("yuv8", "padding", "nonzero_padding_high_bit", "nonzero_padding", yuvDecodeOutcome(t));
      t = yuvSmall; put32(t.data() + t.size() - 12, bits + 1); fixYuvCrc(t); L.one("yuv8", "bits", "payload_bits_plus1_crc_fixed", "bit_length_mismatch", yuvDecodeOutcome(t)); }
    // 语法：UP 首行、嵌套 tag 15、RUN 越行、overlong unary、u_out_of_range、截断载荷.
    { BitW bw; bw.put(15, 4); bw.put(1, 1); bw.finish(); vector<u8> t = makeYuvStream(16, 1, 5, bw.bytes); L.one("yuv8", "syntax", "up_on_first_row", "up_on_first_row", yuvDecodeOutcome(t)); }
    { BitW bw; bw.put(0, 4); bw.put(15, 4); bw.put(1, 1); bw.put(15, 4); bw.finish(); vector<u8> t = makeYuvStream(16, 2, 13, bw.bytes); L.one("yuv8", "syntax", "illegal_nested_tag", "illegal_nested_tag", yuvDecodeOutcome(t)); }
    { BitW bw; bw.put(15, 4); bw.put(0, 1); bw.put(1, 8); bw.finish(); vector<u8> t = makeYuvStream(16, 2, 13, bw.bytes); L.one("yuv8", "syntax", "run_crosses_row", "run_crosses_row", yuvDecodeOutcome(t)); }
    { BitW bw; bw.put(15, 4); bw.put(0, 1); bw.put(1, 8); bw.finish(); vector<u8> t = makeYuvStream(24, 1, 13, bw.bytes); L.one("yuv8", "syntax", "run_crosses_row_with_tail", "run_crosses_row", yuvDecodeOutcome(t)); }
    { BitW bw; bw.put(8, 4); bw.zeros(256); bw.finish(); vector<u8> t = makeYuvStream(16, 1, 260, bw.bytes); L.one("yuv8", "syntax", "overlong_unary", "overlong_unary", yuvDecodeOutcome(t)); }
    { BitW bw; bw.put(9, 4); bw.zeros(128); bw.put(1, 1); bw.put(1, 1); bw.finish(); vector<u8> t = makeYuvStream(16, 1, 134, bw.bytes); L.one("yuv8", "syntax", "u_out_of_range", "u_out_of_range", yuvDecodeOutcome(t)); }
    { BitW bw; bw.put(0, 4); bw.finish(); vector<u8> t = makeYuvStream(16, 1, 4, bw.bytes); L.one("yuv8", "syntax", "truncated_payload", "truncated_payload", yuvDecodeOutcome(t)); }
    // 合法正例: 16x1 全零由自己构造（4 bit Y tag0 + U/V 各 64 bit 原始短尾）应解码 OK==raw.
    { BitW bw; bw.put(0, 4); bw.zeros(128); bw.finish(); vector<u8> t = makeYuvStream(16, 1, 132, bw.bytes); vector<u8> dec; auto o = yuvDecodeOutcome(t, &dec); bool ok = o == "OK" && dec == yuvRaw; L.one("yuv8", "positive", "selfmade_16x1_zero_stream", "OK", o + (ok ? "+raw_equal" : "+raw_bad")); }

    out.flush();
    cerr << "negative_tests: cases=" << L.cases << " passed=" << L.passed << "\n";
    return L.cases == L.passed ? 0 : 1;
}
