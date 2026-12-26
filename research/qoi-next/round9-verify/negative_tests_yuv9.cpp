// 第九轮 YUV9 独立负向/边界测试：按 FORMAT.md 自造/变异码流，驱动实际 yuv9 解码器（以及旧 yuv8 解码器做互拒）。
#include "yuv9_codec.hpp"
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
struct BitW {
    vector<u8> bytes; u64 nbits = 0; u64 acc = 0; int have = 0;
    void put(u32 v, int n) { if (n <= 0) return; u64 mask = n >= 32 ? 0xFFFFFFFFull : ((1ull << n) - 1ull); acc |= ((u64)v & mask) << have; have += n; nbits += (u64)n; while (have >= 8) { bytes.push_back((u8)(acc & 255u)); acc >>= 8; have -= 8; } }
    void zeros(int n) { while (n >= 24) { put(0, 24); n -= 24; } if (n > 0) put(0, n); }
    void finish() { if (have > 0) { bytes.push_back((u8)(acc & 255u)); acc = 0; have = 0; } }
};
static vector<u8> makeStream(u32 w, u32 h, int flags, u64 payloadBits, vector<u8> payload) {
    size_t pbytes = (size_t)((payloadBits + 7) / 8);
    if (payload.size() < pbytes) payload.resize(pbytes, 0);
    size_t raw = (size_t)w * h + 2ull * ((w + 1) / 2) * ((h + 1) / 2);
    vector<u8> s(20 + pbytes + 12, 0);
    memcpy(s.data(), "QNY9", 4); s[4] = 2; s[5] = 0; s[6] = (u8)flags; s[7] = 0;
    put32(s.data() + 8, w); put32(s.data() + 12, h); put32(s.data() + 16, (u32)raw);
    memcpy(s.data() + 20, payload.data(), pbytes);
    u8* tail = s.data() + 20 + pbytes; put32(tail, (u32)payloadBits); put32(tail + 4, (u32)s.size());
    put32(tail + 8, crc32_ieee(s.data(), s.size() - 4));
    return s;
}
static void fixCrc(vector<u8>& s) { put32(s.data() + s.size() - 4, crc32_ieee(s.data(), s.size() - 4)); }

struct TrackSink : yuv9::ByteSink { vector<u8> out; u64 writes = 0; void write(const u8* d, size_t n) override { ++writes; out.insert(out.end(), d, d + n); } };
struct RawSource : yuv9::RowSource { const vector<u8>& raw; size_t pos = 0; explicit RawSource(const vector<u8>& r) : raw(r) {} void read(u8* d, size_t n) override { memcpy(d, raw.data() + pos, n); pos += n; } };
static string decYuv9(const vector<u8>& s, vector<u8>* dec = nullptr, yuv9::DecodeStats* stats = nullptr) {
    TrackSink sink;
    try { auto st = yuv9::decodeI420(s.data(), s.size(), sink); if (stats) *stats = st; }
    catch (const yuv9::CodecError& e) { return e.code; }
    catch (...) { return "other_exception"; }
    if (dec) *dec = sink.out; return "OK";
}
static string decYuv8Old(const vector<u8>& s) {
    struct S : yuv8::ByteSink { vector<u8> o; void write(const u8* d, size_t n) override { o.insert(o.end(), d, d + n); } } sk;
    try { yuv8::decodeI420(s.data(), s.size(), sk); }
    catch (const yuv8::CodecError& e) { return e.code; }
    catch (...) { return "other_exception"; }
    return "OK";
}
static vector<u8> encYuv9(const vector<u8>& raw, u32 w, u32 h, int flags, yuv9::EncodeStats* es = nullptr) {
    RawSource src(raw); TrackSink sk; auto st = yuv9::encodeI420(w, h, (u8)flags, src, sk); if (es) *es = st; return sk.out;
}
static vector<u8> encYuv8Old(const vector<u8>& raw, u32 w, u32 h) {
    struct Src : yuv8::RowSource { const vector<u8>& raw; size_t pos = 0; explicit Src(const vector<u8>& r) : raw(r) {} void read(u8* d, size_t n) override { memcpy(d, raw.data() + pos, n); pos += n; } } src(raw);
    struct Snk : yuv8::ByteSink { vector<u8> o; void write(const u8* d, size_t n) override { o.insert(o.end(), d, d + n); } } snk;
    yuv8::encodeI420(w, h, src, snk); return snk.o;
}

struct Log {
    ofstream& o; int cases = 0, passed = 0;
    Log(ofstream& out) : o(out) {}
    void row(const string& suite, const string& name, long long n, long long p, const string& expect, const string& observed, const string& detail = "") {
        cases += (int)n; passed += (int)p;
        o << "yuv9," << suite << ',' << name << ',' << n << ',' << p << ',' << expect << ',' << observed << ',' << '"' << detail << '"' << '\n';
    }
    void one(const string& suite, const string& name, const string& expect, const string& actual, const string& detail = "") {
        bool pass = (expect == actual) || (actual.rfind(expect + "+", 0) == 0 && actual.find("bad") == string::npos);
        row(suite, name, 1, pass ? 1 : 0, expect, actual, detail);
    }
};

int main(int argc, char** argv) {
    if (argc != 2) { fprintf(stderr, "usage: %s out.csv\n", argv[0]); return 2; }
    ofstream out(argv[1]); if (!out) { fprintf(stderr, "cannot open out\n"); return 2; }
    out << "codec,suite,case,cases,passed,expect,observed,detail\n";
    Log L(out);
    // 基本几何与全部 8 种 flags 的正例（小 raw，含非重复模式）.
    vector<u8> raw1 = {0, 3, 7, 8, 15, 31, 63, 127, 255, 1, 2, 4, 5, 6, 9, 10}; // 16 Y samples = w16,h1; plus U/V 8+8 zeros.
    vector<u8> raw16x1(16 + 2 * 8, 0); for (int i = 0; i < 16; ++i) raw16x1[i] = raw1[i];
    { long long n = 0, p = 0; for (int f = 0; f < 8; ++f) { vector<u8> s = encYuv9(raw16x1, 16, 1, f); vector<u8> d; auto o = decYuv9(s, &d); ++n; if (o == "OK" && d == raw16x1) ++p; } L.row("baseline", "all_flags_0_7_16x1_roundtrip", n, p, "OK+raw_equal", "", ""); }
    // flags=0 payload 与 YUV8 逐位相同（容器 magic/version/flags/CRC 头不同，载荷与 payload_bits 应相同）.
    { vector<u8> r(32 * 2 + 2 * 16 * 1); for (size_t i = 0; i < 32 * 2; ++i) r[i] = (u8)((i * 37 + 11) & 255); for (size_t i = 32 * 2; i < r.size(); ++i) r[i] = (u8)(i & 255);
      vector<u8> s8 = encYuv8Old(r, 32, 2); vector<u8> s9 = encYuv9(r, 32, 2, 0);
      bool sameLen = s8.size() == s9.size(); size_t pb = s8.size() - 32; bool samePay = sameLen && memcmp(s8.data() + 20, s9.data() + 20, pb) == 0;
      bool sameBits = sameLen && memcmp(s8.data() + s8.size() - 12, s9.data() + s9.size() - 12, 8) == 0;
      L.one("compat", "flags0_payload_and_payload_bits_equal_yuv8", "OK", (sameLen && samePay && sameBits) ? "OK" : "diff"); }

    // 版本 / flags / 互拒.
    vector<u8> valid7 = encYuv9(raw16x1, 16, 1, 7);
    { vector<u8> t = valid7; t[4] = 1; fixCrc(t); L.one("header", "new_decoder_rejects_version1", "bad_version", decYuv9(t));
      t = valid7; t[4] = 3; fixCrc(t); L.one("header", "new_decoder_rejects_version3", "bad_version", decYuv9(t));
      t = valid7; t[5] = 1; fixCrc(t); L.one("header", "new_decoder_rejects_layout1", "unsupported_layout", decYuv9(t));
      t = valid7; t[6] = 8; fixCrc(t); L.one("header", "new_decoder_rejects_flags_eight", "unsupported_flags", decYuv9(t));
      t = valid7; t[6] = 0x80; fixCrc(t); L.one("header", "new_decoder_rejects_flags_high_bit", "unsupported_flags", decYuv9(t));
      t = valid7; t[7] = 1; fixCrc(t); L.one("header", "new_decoder_rejects_reserved", "bad_reserved", decYuv9(t));
      t = valid7; t[0] ^= 0x20; fixCrc(t); L.one("header", "new_decoder_rejects_bad_magic", "bad_magic", decYuv9(t));
      L.one("compat", "old_yuv8_decoder_rejects_new_flags7_stream", "bad_magic", decYuv8Old(valid7));
      vector<u8> oldAsNew = encYuv8Old(raw16x1, 16, 1); L.one("compat", "new_decoder_rejects_old_yuv8_stream", "bad_magic", decYuv9(oldAsNew));
      t = valid7; memcpy(t.data(), "QNY8", 4); t[4] = 2; t[6] = 7; fixCrc(t); L.one("compat", "old_decoder_rejects_qny8_version2", "bad_version", decYuv8Old(t));
      t = valid7; memcpy(t.data(), "QNY8", 4); t[4] = 1; t[6] = 1; fixCrc(t); L.one("compat", "old_decoder_rejects_qny8_flags1", "unsupported_flags", decYuv8Old(t));
      t = valid7; memcpy(t.data(), "QNY8", 4); t[4] = 1; t[6] = 0; fixCrc(t); L.one("compat", "new_decoder_rejects_qny8_magic_v1", "bad_magic", decYuv9(t)); }

    // 标签 14 规范：非规范转义 u<4 必须拒绝；规范 u<4 表示应可解.
    { BitW bw; bw.put(14, 4); bw.zeros(4); bw.put(2, 8); bw.finish(); vector<u8> t = makeStream(16, 1, 2, 16, bw.bytes); L.one("tag14", "noncanonical_escape_u2_flags2", "noncanonical_tag14", decYuv9(t));
      BitW bw7; bw7.put(14, 4); bw7.zeros(4); bw7.put(3, 8); bw7.finish(); vector<u8> t7 = makeStream(16, 1, 7, 16, bw7.bytes); L.one("tag14", "noncanonical_escape_u3_flags7", "noncanonical_tag14", decYuv9(t7)); }
    { BitW bw; bw.put(14, 4); for (int i = 0; i < 16; ++i) bw.put(1, 1); bw.zeros(128); bw.finish(); vector<u8> t = makeStream(16, 1, 2, 4 + 16 + 128, bw.bytes); vector<u8> d; auto o = decYuv9(t, &d); vector<u8> zeros(16 + 16, 0); L.one("tag14", "canonical_u0_ones_accepted", "OK+raw_equal", o + ((o == "OK" && d == zeros) ? "+raw_equal" : "+raw_bad"), "flags2"); }
    { BitW bw; bw.put(14, 4); bw.zeros(4); bw.put(4, 8); for (int i = 1; i < 16; ++i) bw.put(1, 1); bw.zeros(128); bw.finish(); vector<u8> t = makeStream(16, 1, 2, 4 + 12 + 15 + 128, bw.bytes); vector<u8> d; auto o = decYuv9(t, &d); bool ok = o == "OK" && d.size() == 32 && d[0] == 2; L.one("tag14", "canonical_escaped_u4_accepted", "OK", o + (ok ? "+raw_ok" : "+raw_bad"), "flags2"); }

    // 行 COPY 正例、首行无行位、缺行位截断.
    { vector<u8> raw(16 * 2 + 2 * 8, 0); for (int x = 0; x < 16; ++x) { raw[x] = (u8)(x * 13 + 5); raw[16 + x] = raw[x]; }
      yuv9::EncodeStats es; vector<u8> s = encYuv9(raw, 16, 2, 7, &es); vector<u8> d; yuv9::DecodeStats ds; auto o = decYuv9(s, &d, &ds);
      bool ok = o == "OK" && d == raw && es.plane[0].copiedRows == 1 && ds.copiedRows == 1 && ds.rowFlagBits == 1;
      L.one("rowcopy", "identical_row_copied_flags7", "OK", o + (ok ? "+copied+raw_equal" : "+bad"), "copiedRows=" + to_string(es.plane[0].copiedRows));
      yuv9::EncodeStats es4; vector<u8> s4 = encYuv9(raw, 16, 2, 4, &es4); vector<u8> d4; auto o4 = decYuv9(s4, &d4); bool ok4 = o4 == "OK" && d4 == raw && es4.plane[0].copiedRows == 1; L.one("rowcopy", "identical_row_copied_flags4", "OK", o4 + (ok4 ? "+copied+raw_equal" : "+bad")); }
    { BitW bw; bw.put(0, 4); bw.put(1, 1); bw.zeros(128); bw.finish(); vector<u8> t = makeStream(16, 2, 4, 4 + 1 + 128, bw.bytes); vector<u8> d; yuv9::DecodeStats ds; auto o = decYuv9(t, &d, &ds); vector<u8> zeros(16 * 2 + 2 * 8, 0); L.one("rowcopy", "crafted_rowflag1_copies_prev", "OK+raw_equal", o + ((o == "OK" && d == zeros && ds.copiedRows == 1) ? "+raw_equal" : "+bad")); }
    { BitW bw; bw.put(0, 4); bw.zeros(128); bw.finish(); vector<u8> t = makeStream(16, 1, 4, 4 + 128, bw.bytes); vector<u8> d; auto o = decYuv9(t, &d); vector<u8> zeros(32, 0); L.one("rowcopy", "first_row_has_no_row_flag_flags4", "OK+raw_equal", o + ((o == "OK" && d == zeros) ? "+raw_equal" : "+bad"));
      yuv9::EncodeStats e4; vector<u8> s4 = encYuv9(zeros, 16, 1, 4, &e4); yuv9::EncodeStats e0; vector<u8> s0 = encYuv9(zeros, 16, 1, 0, &e0); L.one("rowcopy", "first_row_only_flags4_bits_equal_flags0", "OK", (e4.payloadBits == e0.payloadBits && s4.size() == s0.size()) ? "OK" : "diff", "bits=" + to_string(e4.payloadBits) + "/" + to_string(e0.payloadBits)); }
    { vector<u8> t = makeStream(16, 2, 4, 4, {0}); L.one("rowcopy", "missing_row_flag_truncated", "truncated_payload", decYuv9(t)); }

    // 语法与边界.
    { BitW bw; bw.put(15, 4); bw.put(1, 1); bw.finish(); vector<u8> t = makeStream(16, 1, 2, 5, bw.bytes); L.one("syntax", "up_on_first_row", "up_on_first_row", decYuv9(t)); }
    { BitW bw; bw.put(0, 4); bw.put(15, 4); bw.put(1, 1); bw.put(15, 4); bw.finish(); vector<u8> t = makeStream(16, 2, 2, 13, bw.bytes); L.one("syntax", "illegal_nested_tag", "illegal_nested_tag", decYuv9(t)); }
    { BitW bw; bw.put(15, 4); bw.put(0, 1); bw.put(1, 8); bw.finish(); vector<u8> t = makeStream(16, 2, 2, 13, bw.bytes); L.one("syntax", "run_crosses_row", "run_crosses_row", decYuv9(t));
      vector<u8> t2 = makeStream(24, 1, 7, 13, bw.bytes); L.one("syntax", "run_crosses_row_with_tail_flags7", "run_crosses_row", decYuv9(t2)); }
    { BitW bw; bw.put(8, 4); bw.zeros(256); bw.finish(); vector<u8> t = makeStream(16, 1, 2, 260, bw.bytes); L.one("syntax", "overlong_unary", "overlong_unary", decYuv9(t)); }
    { BitW bw; bw.put(9, 4); bw.zeros(128); bw.put(1, 1); bw.put(1, 1); bw.finish(); vector<u8> t = makeStream(16, 1, 2, 134, bw.bytes); L.one("syntax", "u_out_of_range", "u_out_of_range", decYuv9(t)); }
    { BitW bw; bw.put(0, 4); bw.finish(); vector<u8> t = makeStream(16, 1, 2, 4, bw.bytes); L.one("syntax", "truncated_payload", "truncated_payload", decYuv9(t)); }

    // 小流负测试：截断全长度、全 bit 翻转.
    vector<u8> smallRaw(16 * 2 + 2 * 8 * 1, 0); for (int x = 0; x < 16; ++x) { smallRaw[x] = (u8)(x * 53 + 7); smallRaw[16 + x] = (u8)(x * 53 + 7); }
    vector<u8> small7 = encYuv9(smallRaw, 16, 2, 7);
    { long long n = 0, rej = 0; map<string,int> h; for (size_t len = 0; len < small7.size(); ++len) { vector<u8> t(small7.begin(), small7.begin() + len); auto o = decYuv9(t); ++n; if (o != "OK") ++rej; h[o]++; } string codes; for (auto& kv : h) codes += kv.first + "=" + to_string(kv.second) + ";"; L.row("truncation", "small_flags7_all_prefix_lengths", n, rej, "reject", "", codes); }
    { long long n = 0, rej = 0; map<string,int> h; for (size_t i = 0; i < small7.size() * 8; ++i) { vector<u8> t = small7; t[i >> 3] ^= (u8)(1u << (i & 7)); auto o = decYuv9(t); ++n; if (o != "OK") ++rej; h[o]++; } string codes; for (auto& kv : h) codes += kv.first + "=" + to_string(kv.second) + ";"; L.row("bitflip", "small_flags7_every_bit", n, rej, "reject", "", codes); }
    { vector<u8> t = small7; t.push_back(0); L.one("trailing", "append_1_byte", "length_mismatch", decYuv9(t)); t.insert(t.end(), 6, 0xCD); L.one("trailing", "append_7_bytes", "length_mismatch", decYuv9(t)); }
    // 头字段 / 尾 / 补零 / 位长.
    { vector<u8> t = small7; t[0] ^= 0x20; fixCrc(t); L.one("header", "bad_magic", "bad_magic", decYuv9(t));
      t = small7; t[4] = 1; fixCrc(t); L.one("header", "bad_version", "bad_version", decYuv9(t));
      t = small7; t[5] = 1; fixCrc(t); L.one("header", "unsupported_layout", "unsupported_layout", decYuv9(t));
      t = small7; t[6] = 8; fixCrc(t); L.one("header", "unsupported_flags", "unsupported_flags", decYuv9(t));
      t = small7; t[7] = 1; fixCrc(t); L.one("header", "bad_reserved", "bad_reserved", decYuv9(t));
      t = small7; put32(t.data() + 8, 0); fixCrc(t); L.one("header", "zero_width", "bad_dimensions", decYuv9(t));
      t = small7; put32(t.data() + 8, 65537); fixCrc(t); L.one("header", "dimension_limit", "dimension_limit", decYuv9(t));
      t = small7; put32(t.data() + 8, 32768); put32(t.data() + 12, 16384); fixCrc(t); L.one("header", "capacity_exceeded", "capacity_exceeded", decYuv9(t));
      t = small7; put32(t.data() + 16, 49); fixCrc(t); L.one("header", "raw_size_mismatch", "raw_size_mismatch", decYuv9(t)); }
    { vector<u8> t = small7; t.back() ^= 1; L.one("tail", "crc_field_flip", "crc_mismatch", decYuv9(t));
      t = small7; t[20] ^= 1; L.one("tail", "payload_bitflip", "crc_mismatch", decYuv9(t));
      t = small7; u32 tb = 0; for (int i = 0; i < 4; ++i) tb |= (u32)t[t.size() - 8 + i] << (8 * i); put32(t.data() + t.size() - 8, tb + 1); L.one("tail", "total_bytes_plus1", "length_mismatch", decYuv9(t));
      t = small7; u32 bits = 0; for (int i = 0; i < 4; ++i) bits |= (u32)t[t.size() - 12 + i] << (8 * i); put32(t.data() + t.size() - 12, bits + 1); L.one("tail", "payload_bits_plus1_same_bytes", "crc_mismatch", decYuv9(t));
      put32(t.data() + t.size() - 12, bits + 1); fixCrc(t); L.one("bits", "payload_bits_plus1_crc_fixed", "bit_length_mismatch", decYuv9(t)); }
    { vector<u8> zeros(32, 0); vector<u8> s = encYuv9(zeros, 16, 1, 7); u32 bits = 0; for (int i = 0; i < 4; ++i) bits |= (u32)s[s.size() - 12 + i] << (8 * i); size_t pbytes = (bits + 7) / 8; L.row("info", "small_allzero_flags7_payload_bits", 1, 1, "info", to_string(bits), "pbytes=" + to_string(pbytes));
      vector<u8> t = s; t[20 + pbytes - 1] |= 0x80; fixCrc(t); L.one("padding", "nonzero_padding_high_bit", "nonzero_padding", decYuv9(t)); }

    // 极窄/各种短尾长度与奇数宽高、全部 flags 的 roundtrip.
    { long long n = 0, p = 0; string fail; for (int flags = 0; flags < 8; ++flags) for (int w = 1; w <= 47; ++w) for (int h = 1; h <= 3; ++h) {
        u32 cw = (w + 1) / 2, ch = (h + 1) / 2; vector<u8> raw((size_t)w * h + 2ull * cw * ch);
        for (size_t i = 0; i < raw.size(); ++i) raw[i] = (u8)((i * 29 + i / 7 * 13 + 5) & 255);
        vector<u8> s = encYuv9(raw, w, h, flags); vector<u8> d; auto o = decYuv9(s, &d); ++n; if (o == "OK" && d == raw) ++p; else fail += "f" + to_string(flags) + "/" + to_string(w) + "x" + to_string(h) + "=" + o + ";";
      } L.row("geometry", "widths_1_47_heights_1_3_all_flags_roundtrip", n, p, "OK", "", fail.substr(0, 300)); }
    // flags0 兼容另一条: 宽度 1..15 短尾（原值短尾）也 roundtrip.
    { long long n = 0, p = 0; for (int flags : {0, 2, 4, 6}) for (int w = 1; w <= 31; ++w) { vector<u8> raw((size_t)w + 2ull * ((w + 1) / 2)); for (size_t i = 0; i < raw.size(); ++i) raw[i] = (u8)((i * 17 + 3) & 255); vector<u8> s = encYuv9(raw, w, 1, flags); vector<u8> d; auto o = decYuv9(s, &d); ++n; if (o == "OK" && d == raw) ++p; } L.row("geometry", "no_shorttail_flags_widths_1_31_roundtrip", n, p, "OK", "", ""); }

    out.flush();
    cerr << "negative_tests_yuv9: cases=" << L.cases << " passed=" << L.passed << "\n";
    return L.cases == L.passed ? 0 : 1;
}
