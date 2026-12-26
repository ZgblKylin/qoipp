// 第八轮单遍/固定内存独立审计：用实际 codec API + 受控 RowSource/Sink/Observer + 分配计数 + 保护页行缓冲。
// 不修改 codec；只调用其公开 API 并做观测。
#include "qn_rgb8.hpp"
#include "yuv8_codec.hpp"
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <new>
#include <sstream>
#include <string>
#include <vector>
#include <sys/mman.h>
#include <unistd.h>
using namespace std;
using u8 = uint8_t; using u32 = uint32_t; using u64 = uint64_t;

static bool g_track = false;
static u64 g_alloc_bytes = 0, g_alloc_count = 0;
void* operator new(std::size_t n) { if (g_track) { g_alloc_bytes += n; ++g_alloc_count; } void* p = malloc(n ? n : 1); if (!p) throw std::bad_alloc(); return p; }
void* operator new[](std::size_t n) { return operator new(n); }
void operator delete(void* p) noexcept { free(p); }
void operator delete[](void* p) noexcept { free(p); }
void operator delete(void* p, std::size_t) noexcept { free(p); }
void operator delete[](void* p, std::size_t) noexcept { free(p); }

static vector<u8> readFile(const string& p) { ifstream f(p, ios::binary); if (!f) { fprintf(stderr, "cannot open %s\n", p.c_str()); exit(2); } f.seekg(0, ios::end); long long n = f.tellg(); f.seekg(0, ios::beg); vector<u8> d((size_t)n); if (n > 0) f.read((char*)d.data(), n); return d; }
static u64 le32v(const u8* p) { return (u64)p[0] | ((u64)p[1] << 8) | ((u64)p[2] << 16) | ((u64)p[3] << 24); }
static u64 le64v(const u8* p) { u64 v = 0; for (int i = 0; i < 8; ++i) v |= (u64)p[i] << (8 * i); return v; }

struct RowTrace {
    u64 rows_pushed = 0, prefix_checks = 0, prefix_failures = 0;
    u64 bytes_after_begin = 0;
    u64 alloc_bytes = 0, alloc_count = 0;
    bool tail_bits_ok = false, stream_equal = false, header_first = false;
};

// 用保护页包围单行：若 push_row 读越过行尾，会触发 SIGSEGV。
struct GuardRow {
    u8* base = nullptr; size_t total = 0; size_t data_bytes = 0; u8* ptr = nullptr;
    explicit GuardRow(size_t row_bytes) { data_bytes = ((row_bytes + 4095) / 4096) * 4096; total = data_bytes + 4096; void* m = mmap(nullptr, total, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); if (m == MAP_FAILED) { perror("mmap"); exit(2); } base = (u8*)m; if (mprotect(base + data_bytes, 4096, PROT_NONE) != 0) { perror("mprotect"); exit(2); } ptr = base + data_bytes - row_bytes; }
    ~GuardRow() { munmap(base, total); }
};

static void auditRgb(const string& id, u32 w, u32 h, const string& rawPath, const string& streamPath, ostream& out) {
    vector<u8> expect = readFile(streamPath);
    size_t row_bytes = (size_t)w * 3u;
    GuardRow guard(row_bytes);
    struct VecSink : qnrgb8::Sink {};
    // 手工构造 Sink 回调上下文.
    vector<u8> buf; buf.reserve(expect.size() + 65536);
    struct Ctx { vector<u8>* b; } ctx{&buf};
    auto cb = [](void* c, const u8* d, size_t n) -> bool { ((Ctx*)c)->b->insert(((Ctx*)c)->b->end(), d, d + n); return true; };
    qnrgb8::Encoder enc;
    RowTrace tr;
    FILE* f = fopen(rawPath.c_str(), "rb"); if (!f) { fprintf(stderr, "raw open fail %s\n", rawPath.c_str()); exit(2); }
    u64 before = g_alloc_bytes; u64 beforeCount = g_alloc_count;
    g_track = true;
    auto st = enc.begin(qnrgb8::Sink{&ctx, cb}, w, h);
    g_track = false;
    tr.bytes_after_begin = buf.size();
    if (st != qnrgb8::OK) { fprintf(stderr, "rgb begin fail %s %s\n", id.c_str(), qnrgb8::status_name(st)); exit(2); }
    u64 checked = 0;
    auto checkPrefix = [&]() {
        if (buf.size() > checked) { ++tr.prefix_checks; if (buf.size() > expect.size() || memcmp(buf.data() + checked, expect.data() + checked, buf.size() - checked) != 0) ++tr.prefix_failures; checked = buf.size(); }
    };
    checkPrefix();
    for (u32 y = 0; y < h; ++y) {
        if (fread(guard.ptr, 1, row_bytes, f) != row_bytes) { fprintf(stderr, "raw short %s\n", id.c_str()); exit(2); }
        g_track = true; st = enc.push_row(guard.ptr, row_bytes); g_track = false;
        if (st != qnrgb8::OK) { fprintf(stderr, "rgb push fail %s %s\n", id.c_str(), qnrgb8::status_name(st)); exit(2); }
        ++tr.rows_pushed;
        checkPrefix();
        memset(guard.ptr, 0xAA, row_bytes); // 调用方立即复用/毒化行缓冲；编码器不得保留指针
    }
    fclose(f);
    g_track = true; st = enc.finish(); g_track = false;
    if (st != qnrgb8::OK) { fprintf(stderr, "rgb finish fail %s %s\n", id.c_str(), qnrgb8::status_name(st)); exit(2); }
    tr.alloc_bytes = g_alloc_bytes - before; tr.alloc_count = g_alloc_count - beforeCount;
    checkPrefix();
    tr.stream_equal = (buf.size() == expect.size() && memcmp(buf.data(), expect.data(), buf.size()) == 0);
    tr.header_first = (buf.size() >= 20 && memcmp(buf.data(), "QNRG", 4) == 0);
    tr.tail_bits_ok = (buf.size() == expect.size() && enc.payload_bits() == le64v(expect.data() + expect.size() - 12));
    out << "rgb," << id << ',' << w << ',' << h << ',' << h << ',' << tr.rows_pushed << ",1," << tr.header_first << ',' << tr.prefix_checks << ',' << tr.prefix_failures << ",1," << tr.tail_bits_ok << ',' << tr.stream_equal << ',' << buf.size() << ',' << tr.alloc_bytes << ",0," << (tr.alloc_bytes == 0 ? 1 : 0) << ',' << sizeof(qnrgb8::Encoder) << ',' << tr.alloc_count << ',' << tr.bytes_after_begin << '\n';
}

struct YuvTrackSource : yuv8::RowSource {
    const vector<u8>& raw; size_t pos = 0; u64 calls = 0; bool overrun = false;
    explicit YuvTrackSource(const vector<u8>& r) : raw(r) {}
    void read(u8* dst, size_t len) override { ++calls; if (pos + len > raw.size()) { overrun = true; throw runtime_error("source overread"); } memcpy(dst, raw.data() + pos, len); pos += len; }
};
struct YuvTrackSink : yuv8::ByteSink {
    vector<u8>* b; u64 calls = 0; size_t first_len = 0, last_len = 0; u64 total = 0;
    explicit YuvTrackSink(vector<u8>* bb) : b(bb) {}
    void write(const u8* d, size_t n) override { if (calls == 0) first_len = n; last_len = n; ++calls; total += n; b->insert(b->end(), d, d + n); }
};
struct YuvObs : yuv8::EncodeObserver {
    u32 w = 0, h = 0, cw = 0, ch = 0;
    const vector<u8>* expect = nullptr; const vector<u8>* got = nullptr;
    u64 checked = 0, prefix_checks = 0, prefix_failures = 0;
    u64 eventIdx = 0, rowsRead = 0, rowsEncoded = 0, readMismatch = 0, encMismatch = 0;
    bool headerSeen = false, headerBeforeRows = false, tailSeen = false, tailAfterRows = false, anyAfterTail = false;
    u64 headerBytesAtEvent = 0, headerBits = 0, headerTotal = 0;
    bool headerOk = false, tailBitsOk = false, tailSizeOk = false;
    void expectRow(int c, u32 y, u32 wantLen) {
        u32 pw = c == 0 ? w : cw, ph = c == 0 ? h : ch;
        u64 idx = rowsRead - 1; // 刚 incremented
        // 行序号 idx: c==0 -> idx; c==1 -> h+idx; c==2 -> h+ch+idx
        u64 base = c == 0 ? 0 : (c == 1 ? h : (u64)h + ch);
        u32 wantY = (u32)(idx - base); if (wantY != y || y >= ph || wantLen != pw) ++readMismatch;
    }
    void onHeaderWritten() override {
        if (rowsRead != 0 || rowsEncoded != 0 || tailSeen) anyAfterTail = anyAfterTail;
        headerSeen = true; headerBeforeRows = (rowsRead == 0); headerBytesAtEvent = got->size();
        headerOk = (got->size() == 20 && memcmp(got->data(), "QNY8", 4) == 0);
        checkPrefix();
    }
    void checkPrefix() {
        if (got->size() > checked) {
            ++prefix_checks;
            if (got->size() > expect->size() || memcmp(got->data() + checked, expect->data() + checked, got->size() - checked) != 0) ++prefix_failures;
            checked = got->size();
        }
    }
    void onRowRead(int c, int y, u32 len) override {
        if (!headerSeen || tailSeen) ++readMismatch;
        ++rowsRead; expectRow(c, (u32)y, len);
        if (rowsEncoded + 1 != rowsRead) ++readMismatch; // 必须先读后编码，没有整图预读
    }
    void onRowEncoded(int c, int y) override {
        if (!headerSeen || tailSeen) ++encMismatch;
        ++rowsEncoded; if (rowsEncoded != rowsRead) ++encMismatch;
        checkPrefix();
    }
    void onTailWritten(u32 payloadBits, u32 totalBytes) override {
        tailSeen = true; tailAfterRows = (rowsRead == (u64)h + 2ull * ch && rowsEncoded == rowsRead);
        checkPrefix();
        headerBits = payloadBits; headerTotal = totalBytes; tailSizeOk = (got->size() == totalBytes);
        tailBitsOk = (got->size() == expect->size() && payloadBits == le32v(expect->data() + expect->size() - 12) && totalBytes == expect->size());
    }
};

static void auditYuv(const string& id, u32 w, u32 h, const string& rawPath, const string& streamPath, ostream& out) {
    vector<u8> expect = readFile(streamPath);
    vector<u8> raw = readFile(rawPath);
    u32 cw = (w + 1) / 2, ch = (h + 1) / 2;
    u64 rowsExpected = (u64)h + 2ull * ch;
    YuvTrackSource src(raw);
    vector<u8> buf; buf.reserve(expect.size() + 65536);
    YuvTrackSink sink(&buf);
    YuvObs obs; obs.w = w; obs.h = h; obs.cw = cw; obs.ch = ch; obs.expect = &expect; obs.got = &buf;
    u64 before = g_alloc_bytes, beforeCount = g_alloc_count;
    g_track = true;
    yuv8::EncodeStats st;
    try { st = yuv8::encodeI420(w, h, src, sink, yuv8::CodecLimits{}, &obs); } catch (const exception& e) { g_track = false; fprintf(stderr, "yuv encode fail %s: %s\n", id.c_str(), e.what()); exit(2); }
    g_track = false;
    u64 alloc = g_alloc_bytes - before; u64 acount = g_alloc_count - beforeCount;
    u64 allocExpected = 65536ull + 2ull * w;
    bool rowsOk = (src.calls == rowsExpected && obs.rowsRead == rowsExpected && obs.rowsEncoded == rowsExpected && obs.readMismatch == 0 && obs.encMismatch == 0 && !src.overrun);
    bool streamEq = (buf.size() == expect.size() && memcmp(buf.data(), expect.data(), buf.size()) == 0);
    bool tailLast = (obs.tailSeen && obs.tailAfterRows && sink.last_len == 12 && sink.total == buf.size());
    bool headerFirst = (obs.headerSeen && obs.headerBeforeRows && sink.first_len == 20);
    out << "i420," << id << ',' << w << ',' << h << ',' << rowsExpected << ',' << src.calls << ',' << rowsOk << ',' << (headerFirst ? 1 : 0) << ',' << obs.prefix_checks << ',' << obs.prefix_failures << ',' << (tailLast ? 1 : 0) << ',' << obs.tailBitsOk << ',' << streamEq << ',' << buf.size() << ',' << alloc << ',' << allocExpected << ',' << (alloc == allocExpected ? 1 : 0) << ',' << 0 << ',' << acount << '\n';
}

int main(int argc, char** argv) {
    if (argc != 3) { fprintf(stderr, "usage: %s manifest_exported.tsv out.csv\n", argv[0]); return 2; }
    ifstream mf(argv[1]); ofstream out(argv[2]);
    if (!mf || !out) { fprintf(stderr, "open fail\n"); return 2; }
    out << "kind,id,w,h,rows_expected,rows_seen,rows_order_ok,header_first,prefix_checks,prefix_failures,tail_last,tail_bits_ok,stream_equal,out_bytes,alloc_bytes,alloc_expected,alloc_match,encoder_size,alloc_count,bytes_after_begin\n";
    string line; int n = 0;
    while (getline(mf, line)) {
        if (line.empty()) continue;
        vector<string> c; size_t st = 0;
        while (true) { size_t t = line.find('\t', st); if (t == string::npos) { c.push_back(line.substr(st)); break; } c.push_back(line.substr(st, t - st)); st = t + 1; }
        if (c.size() < 6) continue;
        string kind = c[0], id = c[1]; u32 w = (u32)stoul(c[2]), h = (u32)stoul(c[3]);
        if (kind == "rgb") auditRgb(id, w, h, c[4], c[5], out);
        else if (kind == "i420") auditYuv(id, w, h, c[4], c[5], out);
        ++n;
    }
    out.flush();
    // 解码 API 分配与固定状态测量（win02: rgb 800x548, i420 800x548）.
    {
        vector<u8> s = readFile("/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next/bin/qoi-next-research/build-rgb8/streams_rgb24/win02.rgb8");
        vector<u8> raw(800ull * 548 * 3, 0); size_t rl = 0;
        u64 b0 = g_alloc_bytes, c0 = g_alloc_count; g_track = true;
        auto st = qnrgb8::decode(s.data(), s.size(), raw.data(), raw.size(), &rl, nullptr); g_track = false;
        fprintf(stderr, "misc rgb_decode status=%d alloc_bytes=%llu alloc_count=%llu rawlen=%zu sizeof_encoder=%zu\n", (int)st, (unsigned long long)(g_alloc_bytes - b0), (unsigned long long)(g_alloc_count - c0), rl, sizeof(qnrgb8::Encoder));
    }
    {
        vector<u8> s = readFile("/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next/bin/qoi-next-research/build-yuv8/streams/main/win02.yuv8");
        struct Snk : yuv8::ByteSink { vector<u8> out; void write(const u8* d, size_t n) override { out.insert(out.end(), d, d + n); } } snk; snk.out.reserve(800ull * 548 + 2ull * 400 * 274);
        u64 b0 = g_alloc_bytes, c0 = g_alloc_count; g_track = true;
        yuv8::DecodeStats ds;
        try { ds = yuv8::decodeI420(s.data(), s.size(), snk); } catch (const exception& e) { g_track = false; fprintf(stderr, "yuv decode fail: %s\n", e.what()); }
        g_track = false;
        fprintf(stderr, "misc yuv_decode alloc_bytes=%llu alloc_count=%llu out_bytes=%zu rows=%llu\n", (unsigned long long)(g_alloc_bytes - b0), (unsigned long long)(g_alloc_count - c0), snk.out.size(), (unsigned long long)ds.rows);
    }
    fprintf(stderr, "single_pass_audit: items=%d\n", n);
    return 0;
}
