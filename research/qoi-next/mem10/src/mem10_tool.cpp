// mem10_tool: real-stream matrix, boundary, selftest and memory accounting probe.
#include "fixed_mem_codec.hpp"
#include "yuv9_codec.hpp"
#include "yuva10_buffers.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <new>
#include <sstream>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace fs = std::filesystem;
using std::size_t; using std::string; using std::vector; using std::uint8_t; using std::uint32_t; using std::uint64_t;

// ---- global allocation counter (fixture preallocates; core should make 0) ----
static bool g_track = false;
static uint64_t g_allocCalls = 0, g_allocBytes = 0;
void* operator new(std::size_t n) {
    if (g_track) { ++g_allocCalls; g_allocBytes += n; }
    void* p = std::malloc(n ? n : 1);
    if (!p) throw std::bad_alloc();
    return p;
}
void* operator new[](std::size_t n) { return ::operator new(n); }
void* operator new(std::size_t n, const std::nothrow_t&) noexcept {
    if (g_track) { ++g_allocCalls; g_allocBytes += n; }
    return std::malloc(n ? n : 1);
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }

struct AllocReading { uint64_t calls = 0, bytes = 0; };
template <class F> static AllocReading measureAlloc(F&& fn) {
    const uint64_t c0 = g_allocCalls, b0 = g_allocBytes;
    g_track = true;
    try { fn(); } catch (...) { g_track = false; throw; }
    g_track = false;
    return AllocReading{g_allocCalls - c0, g_allocBytes - b0};
}

// ---- simple CSV / TSV reader/writer -----------------------------------------
struct CsvTable { vector<string> head; vector<vector<string>> rows; std::unordered_map<string, int> col; };
static string stripCR(string s) { while (!s.empty() && (s.back() == '\r' || s.back() == '\n')) s.pop_back(); return s; }
static vector<string> splitLine(const string& s, char delim) {
    vector<string> out; string cur; bool q = false;
    for (char c : s) {
        if (c == '"') { q = !q; continue; }
        if (c == delim && !q) { out.push_back(cur); cur.clear(); } else cur.push_back(c);
    }
    out.push_back(cur);
    return out;
}
static CsvTable readTable(const fs::path& p, char delim = ',') {
    std::ifstream in(p);
    if (!in) throw std::runtime_error("cannot open " + p.string());
    CsvTable t; string line;
    if (!std::getline(in, line)) return t;
    t.head = splitLine(stripCR(line), delim);
    for (size_t i = 0; i < t.head.size(); ++i) t.col[t.head[i]] = (int)i;
    while (std::getline(in, line)) {
        string s = stripCR(line); if (s.empty()) continue;
        t.rows.push_back(splitLine(s, delim));
    }
    return t;
}
static const string& cell(const CsvTable& t, const vector<string>& r, const string& name) {
    auto it = t.col.find(name);
    if (it == t.col.end() || it->second >= (int)r.size()) throw std::runtime_error("missing column " + name);
    return r[(size_t)it->second];
}
static string csvField(const string& s) {
    if (s.find_first_of(",\"\n") == string::npos) return s;
    string o = "\""; for (char c : s) { if (c == '"') o += "\"\""; else o += c; } o += "\""; return o;
}
static void writeCsv(const fs::path& p, const vector<string>& head, const vector<vector<string>>& rows) {
    fs::create_directories(p.parent_path());
    std::ofstream o(p, std::ios::binary);
    if (!o) throw std::runtime_error("cannot write " + p.string());
    for (size_t i = 0; i < head.size(); ++i) o << (i ? "," : "") << csvField(head[i]);
    o << "\n";
    for (const auto& r : rows) {
        for (size_t i = 0; i < head.size(); ++i) o << (i ? "," : "") << csvField(i < r.size() ? r[i] : string());
        o << "\n";
    }
}
static vector<uint8_t> readBytes(const fs::path& p) {
    std::ifstream in(p, std::ios::binary | std::ios::ate);
    if (!in) throw std::runtime_error("cannot read " + p.string());
    const std::streamoff n = in.tellg(); if (n < 0) throw std::runtime_error("tellg");
    vector<uint8_t> v((size_t)n); in.seekg(0);
    if (n > 0 && !in.read((char*)v.data(), n)) throw std::runtime_error("read " + p.string());
    return v;
}
static void writeBytes(const fs::path& p, const vector<uint8_t>& v) {
    fs::create_directories(p.parent_path());
    std::ofstream o(p, std::ios::binary); if (!o) throw std::runtime_error("cannot write " + p.string());
    if (!v.empty()) o.write((const char*)v.data(), (std::streamsize)v.size());
}

// ---- sinks / sources --------------------------------------------------------
struct VecSink : mem10::ByteSink {
    vector<uint8_t> d;
    explicit VecSink(size_t reserveBytes = 0) { if (reserveBytes) d.reserve(reserveBytes); }
    void write(const uint8_t* p, size_t n) override { d.insert(d.end(), p, p + n); }
};
struct RefVecSinkQ : qna9v2::ByteSink {
    vector<uint8_t> d;
    explicit RefVecSinkQ(size_t reserveBytes = 0) { if (reserveBytes) d.reserve(reserveBytes); }
    bool write(const uint8_t* p, size_t n) override { d.insert(d.end(), p, p + n); return true; }
};
struct FixedSinkM : mem10::ByteSink {
    uint8_t* p; size_t cap; size_t len = 0;
    FixedSinkM(uint8_t* b, size_t c) : p(b), cap(c) {}
    void write(const uint8_t* d, size_t n) override { if (len + n > cap) throw mem10::CodecError("fixture_buffer_overflow"); std::memcpy(p + len, d, n); len += n; }
};
struct RefVecSink9 : yuv9::ByteSink { vector<uint8_t> d; void write(const uint8_t* p, size_t n) override { d.insert(d.end(), p, p + n); } };
struct FixedSink9 : yuv9::ByteSink {
    uint8_t* p; size_t cap; size_t len = 0;
    FixedSink9(uint8_t* b, size_t c) : p(b), cap(c) {}
    void write(const uint8_t* d, size_t n) override { if (len + n > cap) throw std::runtime_error("FixedSink9 overflow"); std::memcpy(p + len, d, n); len += n; }
};
struct FixedSinkQ : qna9v2::ByteSink {
    uint8_t* p; size_t cap; size_t len = 0;
    FixedSinkQ(uint8_t* b, size_t c) : p(b), cap(c) {}
    bool write(const uint8_t* d, size_t n) override { if (len + n > cap) return false; std::memcpy(p + len, d, n); len += n; return true; }
};
struct RawSrc9 : yuv9::RowSource {
    const uint8_t* p; size_t total, pos = 0;
    RawSrc9(const uint8_t* q, size_t n) : p(q), total(n) {}
    void read(uint8_t* dst, size_t len) override { if (pos + len > total) throw std::runtime_error("RawSrc9 short"); std::memcpy(dst, p + pos, len); pos += len; }
};
struct SliceSrc : mem10::RowSource {
    const uint8_t* p; size_t len; uint64_t* ctr;
    SliceSrc(const uint8_t* q, size_t n, uint64_t* c) : p(q), len(n), ctr(c) {}
    void read(uint8_t* dst, size_t n) override { if (n != len) throw mem10::CodecError("fixture_row_len"); std::memcpy(dst, p, n); if (ctr) *ctr += n; }
};

struct PlaneDesc { uint32_t pw, ph; uint64_t off; };
struct PlaneList { PlaneDesc p[4]; int n = 0; };
static PlaneList planesOf(mem10::Container fmt, uint32_t w, uint32_t h) {
    const uint32_t cw = (w + 1u) / 2u, ch = (h + 1u) / 2u;
    const int np = fmt == mem10::Container::YUV9 ? 3 : 4;
    PlaneList r; uint64_t off = 0;
    for (int c = 0; c < np; ++c) {
        const uint32_t pw = (c == 1 || c == 2) ? cw : w, ph = (c == 1 || c == 2) ? ch : h;
        r.p[r.n++] = PlaneDesc{pw, ph, off}; off += (uint64_t)pw * ph;
    }
    return r;
}

// ---- reference codecs (read-only round-9/10 sources) ------------------------
static vector<uint8_t> encodeReference(mem10::Container fmt, const vector<uint8_t>& raw, uint32_t w, uint32_t h) {
    if (fmt == mem10::Container::YUV9) {
        RefVecSink9 sink; sink.d.reserve(raw.size() * 2u + 4096u); RawSrc9 src(raw.data(), raw.size());
        yuv9::encodeI420(w, h, 7, src, sink);
        if (src.pos != raw.size()) throw std::runtime_error("yuv9 reference read size");
        return std::move(sink.d);
    }
    RefVecSinkQ sink(raw.size() * 2u + 4096u); qna9v2::BufferRowSource src(raw.data(), raw.size());
    const int st = qna9v2::encodeYuva10(w, h, src, sink, nullptr);
    if (st != 0) throw std::runtime_error("qna9v2 reference encode status " + std::to_string(st));
    if (src.pos != raw.size()) throw std::runtime_error("qna9v2 reference read size");
    return std::move(sink.d);
}
static bool referenceRoundtrip(mem10::Container fmt, const vector<uint8_t>& ref, const vector<uint8_t>& raw) {
    if (fmt == mem10::Container::YUV9) {
        vector<uint8_t> out(raw.size()); FixedSink9 sink(out.data(), out.size());
        yuv9::decodeI420(ref.data(), ref.size(), sink, {}, nullptr);
        return sink.len == raw.size() && out == raw;
    }
    vector<uint8_t> out(raw.size()); size_t rawLen = 0;
    const int st = qna9v2::decodeYuva10(ref.data(), ref.size(), out.data(), out.size(), &rawLen, nullptr);
    return st == 0 && rawLen == raw.size() && out == raw;
}

// ---- run our five encode modes + decoder checks -----------------------------
struct ModesResult {
    std::array<vector<uint8_t>, 5> bytes; // whole strict, whole 2pass, row strict, row 2pass, owned
    std::array<mem10::EncodeStats, 5> st;
    uint64_t ownedSourceBytes = 0;
};
static void pushAllRows(mem10::RowEncoder& re, const vector<uint8_t>& raw, mem10::Container fmt, uint32_t w, uint32_t h) {
    const PlaneList pl = planesOf(fmt, w, h);
    for (int c = 0; c < pl.n; ++c) {
        const PlaneDesc& p = pl.p[c];
        for (uint32_t y = 0; y < p.ph; ++y) re.push_row(raw.data() + p.off + (size_t)y * p.pw, p.pw);
    }
}
static void pushAllOwned(mem10::OwnedRowEncoder& oe, const vector<uint8_t>& raw, mem10::Container fmt, uint32_t w, uint32_t h, uint64_t* bytesRead) {
    const PlaneList pl = planesOf(fmt, w, h);
    for (int c = 0; c < pl.n; ++c) {
        const PlaneDesc& p = pl.p[c];
        for (uint32_t y = 0; y < p.ph; ++y) {
            SliceSrc src(raw.data() + p.off + (size_t)y * p.pw, p.pw, bytesRead);
            oe.push_row_from(src);
        }
    }
}
static ModesResult runModes(mem10::Container fmt, const vector<uint8_t>& raw, uint32_t w, uint32_t h) {
    constexpr size_t kStage = mem10::kMaxRowStageBytes; // 67,584
    constexpr size_t kOut = mem10::kDefaultOutStageBytes; // 65,536
    constexpr size_t kHist = mem10::kHistoryBytes;       // 65,536
    vector<uint8_t> stage(kStage), outbuf(kOut), hist(kHist), rowA(65536), rowB(65536);
    ModesResult m; const size_t reserveBytes = raw.size() * 2u + 4096u;
    { VecSink s(reserveBytes); m.st[0] = mem10::encodeWhole(fmt, raw.data(), raw.size(), w, h, s, stage.data(), stage.size(), outbuf.data(), outbuf.size(), true); m.bytes[0] = std::move(s.d); }
    { VecSink s(reserveBytes); m.st[1] = mem10::encodeWhole(fmt, raw.data(), raw.size(), w, h, s, stage.data(), stage.size(), outbuf.data(), outbuf.size(), false); m.bytes[1] = std::move(s.d); }
    {
        mem10::EncodeWorkspace ew{hist.data(), hist.size(), stage.data(), stage.size(), outbuf.data(), outbuf.size(), true};
        mem10::RowEncoder re; VecSink s(reserveBytes); re.begin(fmt, w, h, s, ew); uint64_t reads = 0; re.setReadAuditCounter(&reads);
        pushAllRows(re, raw, fmt, w, h); re.finish(); m.st[2] = re.stats(); m.bytes[2] = std::move(s.d);
    }
    {
        mem10::EncodeWorkspace ew{hist.data(), hist.size(), stage.data(), stage.size(), outbuf.data(), outbuf.size(), false};
        mem10::RowEncoder re; VecSink s(reserveBytes); re.begin(fmt, w, h, s, ew); uint64_t reads = 0; re.setReadAuditCounter(&reads);
        pushAllRows(re, raw, fmt, w, h); re.finish(); m.st[3] = re.stats(); m.bytes[3] = std::move(s.d);
    }
    {
        mem10::OwnedRowEncoder oe; VecSink s(reserveBytes); uint64_t ownedReads = 0;
        oe.begin(fmt, w, h, s, rowA.data(), rowA.size(), rowB.data(), rowB.size(), outbuf.data(), outbuf.size());
        pushAllOwned(oe, raw, fmt, w, h, &ownedReads); oe.finish(); m.st[4] = oe.stats(); m.st[4].inputSamplesRead = ownedReads; m.ownedSourceBytes = ownedReads; m.bytes[4] = std::move(s.d);
    }
    return m;
}

struct Checks {
    bool bytesEqual = false, statsEqual = false, readAuditEq = false;
    bool decWholeEq = false, decRowIpEq = false, decOwnedEq = false, refDecodeEq = false;
    uint64_t rows = 0, copiedRows = 0, stagePeakWhole = 0, stagePeakRow = 0;
    uint64_t ownedSourceBytes = 0, readWholeStrict = 0, readRowStrict = 0, readRowTwopass = 0;
    std::array<uint64_t, 5> modeBytes = {};
};
static Checks runChecks(mem10::Container fmt, const vector<uint8_t>& raw, uint32_t w, uint32_t h, const vector<uint8_t>& ref, bool checkRefDecode = true) {
    Checks c; ModesResult m = runModes(fmt, raw, w, h);
    c.bytesEqual = true; for (int i = 0; i < 5; ++i) { c.bytesEqual = c.bytesEqual && (m.bytes[i] == ref); c.modeBytes[i] = m.bytes[i].size(); }
    c.rows = m.st[0].rows; c.copiedRows = m.st[0].copiedRows;
    c.stagePeakWhole = std::max(m.st[0].stagePeakBytes, m.st[1].stagePeakBytes);
    c.stagePeakRow = std::max(m.st[2].stagePeakBytes, m.st[3].stagePeakBytes);
    c.ownedSourceBytes = m.ownedSourceBytes;
    c.readWholeStrict = m.st[0].inputSamplesRead; c.readRowStrict = m.st[2].inputSamplesRead; c.readRowTwopass = m.st[3].inputSamplesRead;
    c.readAuditEq = (c.readWholeStrict == raw.size() && c.readRowStrict == raw.size() && c.ownedSourceBytes == raw.size());
    c.statsEqual = true;
    for (int i = 0; i < 5; ++i) {
        c.statsEqual = c.statsEqual && m.st[i].totalBytes == ref.size() && m.st[i].payloadBits == m.st[0].payloadBits
            && m.st[i].rows == m.st[0].rows && m.st[i].copiedRows == m.st[0].copiedRows;
    }
    vector<uint8_t> out1(raw.size());
    const mem10::DecodedInfo di = mem10::decodeWhole(ref.data(), ref.size(), out1.data(), out1.size());
    c.decWholeEq = (out1 == raw) && di.stats.copiedRows == c.copiedRows && di.stats.rows == c.rows;
    {
        mem10::RowDecoder rd; rd.begin(ref.data(), ref.size());
        vector<uint8_t> out2(raw.size()); vector<uint8_t> rowbuf(65536);
        size_t off = 0;
        while (!rd.done()) { uint32_t pw = rd.next_row(rowbuf.data(), rowbuf.size()); std::memcpy(out2.data() + off, rowbuf.data(), pw); off += pw; }
        rd.finish();
        c.decRowIpEq = (out2 == raw) && rd.stats().copiedRows == c.copiedRows && rd.stats().rows == c.rows;
    }
    {
        vector<uint8_t> out3(raw.size()); FixedSinkM sink(out3.data(), out3.size()); vector<uint8_t> hist2(65536);
        const mem10::DecodedInfo di2 = mem10::decodeToSink(ref.data(), ref.size(), sink, hist2.data(), hist2.size());
        c.decOwnedEq = (out3 == raw) && sink.len == raw.size() && di2.stats.copiedRows == c.copiedRows;
    }
    c.refDecodeEq = checkRefDecode ? referenceRoundtrip(fmt, ref, raw) : true;
    return c;
}

// ---- synthetic boundary patterns -------------------------------------------
enum Pat { PAT_MIXED = 0, PAT_FLAT0 = 1, PAT_FLAT255 = 2, PAT_ROWCOPY_UP = 3, PAT_MAXRESID = 4 };
static const char* patName(int p) {
    switch (p) { case 0: return "mixed"; case 1: return "flat0"; case 2: return "flat255"; case 3: return "rowcopy_up"; default: return "maxresid"; }
}
static vector<uint8_t> makeSynthetic(mem10::Container fmt, uint32_t w, uint32_t h, int pat) {
    vector<uint8_t> raw((size_t)mem10::rawBytesFor(fmt, w, h), 0);
    const PlaneList ps = planesOf(fmt, w, h);
    for (int c = 0; c < ps.n; ++c) {
        const PlaneDesc& p = ps.p[c];
        for (uint32_t y = 0; y < p.ph; ++y) {
            for (uint32_t x = 0; x < p.pw; ++x) {
                const uint32_t idx = y * p.pw + x;
                uint8_t v = 0;
                if (pat == PAT_MIXED) v = (uint8_t)((x * 73u + y * 151u + (uint32_t)c * 17u + ((x >> 3) * 29u) + ((y >> 2) * 11u)) & 0xFFu);
                else if (pat == PAT_FLAT0) v = 0;
                else if (pat == PAT_FLAT255) v = 255;
                else if (pat == PAT_ROWCOPY_UP) {
                    const uint8_t base = (uint8_t)((x * 13u + (x >> 4) * 37u + 5u + (uint32_t)c * 3u) & 0xFFu);
                    const uint32_t tier = (y + 1u) / 2u; // rows 1,2 equal; 3,4 equal; each tier differs from previous
                    v = (uint8_t)(base + tier);
                } else {
                    v = (idx & 1u) ? 128u : 0u; // every adjacent diff +-128 => zigzag 255 => 132-bit full block
                }
                raw[(size_t)p.off + idx] = v;
            }
        }
    }
    return raw;
}

struct Args { vector<string> pos; std::unordered_map<string, vector<string>> opts; };
static Args parseArgs(int argc, char** argv) {
    Args a;
    for (int i = 1; i < argc; ++i) {
        string s = argv[i];
        if (s.rfind("--", 0) == 0) {
            string k = s.substr(2); string v;
            if (i + 1 < argc && string(argv[i + 1]).rfind("--", 0) != 0) v = argv[++i]; else v = "1";
            a.opts[k].push_back(v);
        } else a.pos.push_back(s);
    }
    return a;
}
static string opt1(const Args& a, const string& k, const string& def = "") {
    auto it = a.opts.find(k); if (it == a.opts.end() || it->second.empty()) return def; return it->second[0];
}
static vector<string> optAll(const Args& a, const string& k) {
    auto it = a.opts.find(k); if (it == a.opts.end()) return {}; return it->second;
}

static std::unordered_map<string, fs::path> collectRaws(const vector<string>& roots) {
    std::unordered_map<string, fs::path> m;
    for (const string& r : roots) {
        if (r.empty()) continue;
        for (const auto& e : fs::recursive_directory_iterator(r)) {
            if (!e.is_regular_file() || e.path().extension() != ".raw") continue;
            m[e.path().stem().string()] = e.path();
        }
    }
    return m;
}
static std::unordered_map<string, fs::path> collectActualYuva(const string& root) {
    std::unordered_map<string, fs::path> m;
    if (root.empty() || !fs::exists(root)) return m;
    const string suffix = ".qna9v2-yuva";
    for (const auto& e : fs::recursive_directory_iterator(root)) {
        if (!e.is_regular_file()) continue;
        const string name = e.path().filename().string();
        if (name.size() > suffix.size() && name.compare(name.size() - suffix.size(), suffix.size(), suffix) == 0)
            m[name.substr(0, name.size() - suffix.size())] = e.path();
    }
    return m;
}

static const vector<string> kMatrixHead = {
    "id","w","h","raw_bytes","expected_bytes","ref_bytes","expected_match",
    "whole_strict_bytes","whole_twopass_bytes","row_strict_bytes","row_twopass_bytes","owned_bytes",
    "bytes_equal","stats_equal","read_audit_eq","dec_whole_eq","dec_row_ip_eq","dec_owned_eq","ref_decode_eq",
    "actual_bytes","actual_match","rows","copied_rows","stage_peak_whole","stage_peak_row",
    "read_whole_strict","read_row_strict","read_row_twopass","owned_source_bytes","all_ok"
};

static int cmdMatrixYuv9(const Args& a) {
    const CsvTable t = readTable(opt1(a, "i420"));
    const auto raws = collectRaws(optAll(a, "raw-root"));
    const string dump = opt1(a, "dump-dir");
    struct Item { string id; uint32_t w, h; uint64_t expected; fs::path raw; };
    vector<Item> items;
    for (const auto& r : t.rows) {
        const string id = cell(t, r, "id");
        const uint32_t w = (uint32_t)std::stoul(cell(t, r, "width")), h = (uint32_t)std::stoul(cell(t, r, "height"));
        const uint64_t exp = std::stoull(cell(t, r, "tailTagRow"));
        const string stem = (id.rfind("auto_", 0) == 0 ? id.substr(5) : id) + "_i420";
        auto it = raws.find(stem); if (it == raws.end()) throw std::runtime_error("missing raw for " + id);
        items.push_back(Item{id, w, h, exp, it->second});
    }
    const size_t nMain = items.size();
    if (!opt1(a, "video-items").empty()) {
        const CsvTable vi = readTable(opt1(a, "video-items"));
        const CsvTable vf = readTable(opt1(a, "video-flags"));
        std::unordered_map<string, uint64_t> vexp;
        for (const auto& r : vf.rows) vexp[cell(vf, r, "id")] = std::stoull(cell(vf, r, "encoded_bytes"));
        for (const auto& r : vi.rows) {
            const string id = cell(vi, r, "id");
            const uint32_t w = (uint32_t)std::stoul(cell(vi, r, "width")), h = (uint32_t)std::stoul(cell(vi, r, "height"));
            auto e = vexp.find(id); if (e == vexp.end()) throw std::runtime_error("missing video expected " + id);
            items.push_back(Item{id, w, h, e->second, fs::path(opt1(a, "video-raw-root")) / (id + "_i420.raw")});
        }
    }
    vector<vector<string>> rows; uint64_t sumRef = 0, sumExp = 0, sumRaw = 0, maxW = 0, maxStageW = 0, maxStageR = 0;
    bool all = true; size_t assigned = 0;
    const int shardCount = std::max(1, std::stoi(opt1(a, "shard-count", "1")));
    const int shardIndex = std::stoi(opt1(a, "shard-index", "0"));
    for (size_t k = 0; k < items.size(); ++k) {
        if ((int)(k % (size_t)shardCount) != shardIndex) continue;
        ++assigned;
        const Item& it = items[k];
        const vector<uint8_t> raw = readBytes(it.raw);
        const uint64_t expectRaw = mem10::rawBytesFor(mem10::Container::YUV9, it.w, it.h);
        if (raw.size() != expectRaw) throw std::runtime_error("raw size mismatch " + it.id);
        const vector<uint8_t> ref = encodeReference(mem10::Container::YUV9, raw, it.w, it.h);
        const Checks c = runChecks(mem10::Container::YUV9, raw, it.w, it.h, ref, true);
        const bool expMatch = ref.size() == it.expected;
        if (!dump.empty()) writeBytes(fs::path(dump) / (it.id + ".qny9-flags7"), ref);
        const bool ok = expMatch && c.bytesEqual && c.statsEqual && c.readAuditEq && c.decWholeEq && c.decRowIpEq && c.decOwnedEq && c.refDecodeEq;
        all = all && ok;
        sumRef += ref.size(); sumExp += it.expected; sumRaw += raw.size(); maxW = std::max<uint64_t>(maxW, it.w);
        maxStageW = std::max(maxStageW, c.stagePeakWhole); maxStageR = std::max(maxStageR, c.stagePeakRow);
        rows.push_back({it.id, std::to_string(it.w), std::to_string(it.h), std::to_string(raw.size()), std::to_string(it.expected),
            std::to_string(ref.size()), std::to_string((int)expMatch), std::to_string(c.modeBytes[0]), std::to_string(c.modeBytes[1]),
            std::to_string(c.modeBytes[2]), std::to_string(c.modeBytes[3]), std::to_string(c.modeBytes[4]),
            std::to_string((int)c.bytesEqual), std::to_string((int)c.statsEqual), std::to_string((int)c.readAuditEq),
            std::to_string((int)c.decWholeEq), std::to_string((int)c.decRowIpEq), std::to_string((int)c.decOwnedEq), std::to_string((int)c.refDecodeEq),
            "", "na", std::to_string(c.rows), std::to_string(c.copiedRows), std::to_string(c.stagePeakWhole), std::to_string(c.stagePeakRow),
            std::to_string(c.readWholeStrict), std::to_string(c.readRowStrict), std::to_string(c.readRowTwopass), std::to_string(c.ownedSourceBytes), std::to_string((int)ok)});
        if ((assigned % 25) == 0) std::fprintf(stderr, "yuv9 matrix shard %d/%d: %zu assigned rows done\n", shardIndex, shardCount, assigned);
    }
    writeCsv(opt1(a, "out"), kMatrixHead, rows);
    std::printf("YUV9 matrix shard %d/%d: items=%zu (all=%zu main=%zu video=%zu) all_ok=%d sum_raw=%llu sum_ref=%llu sum_expected=%llu max_w=%llu max_stage_peak=%llu\n",
        shardIndex, shardCount, assigned, items.size(), nMain, items.size() - nMain, (int)all, (unsigned long long)sumRaw, (unsigned long long)sumRef,
        (unsigned long long)sumExp, (unsigned long long)maxW, (unsigned long long)std::max(maxStageW, maxStageR));
    return all ? 0 : 1;
}

static int cmdMatrixYuva10(const Args& a) {
    const CsvTable itemsT = readTable(opt1(a, "items"), '\t');
    const CsvTable alpha = readTable(opt1(a, "alpha-csv"));
    std::unordered_map<string, uint64_t> expected;
    for (const auto& r : alpha.rows) expected[cell(alpha, r, "item")] = std::stoull(cell(alpha, r, "yuva_flags7"));
    const auto actual = collectActualYuva(opt1(a, "actual-dir"));
    const string dump = opt1(a, "dump-dir");
    vector<vector<string>> rows;
    uint64_t sumRef = 0, sumExp = 0, sumRaw = 0, maxW = 0, maxStageW = 0, maxStageR = 0;
    bool all = true; int actualCount = 0, actualMatched = 0; size_t assigned = 0;
    const int shardCount = std::max(1, std::stoi(opt1(a, "shard-count", "1")));
    const int shardIndex = std::stoi(opt1(a, "shard-index", "0"));
    for (size_t ki = 0; ki < itemsT.rows.size(); ++ki) {
        if ((int)(ki % (size_t)shardCount) != shardIndex) continue;
        ++assigned;
        const auto& r = itemsT.rows[ki];
        const string id = cell(itemsT, r, "id");
        const uint32_t w = (uint32_t)std::stoul(cell(itemsT, r, "width")), h = (uint32_t)std::stoul(cell(itemsT, r, "height"));
        auto e = expected.find(id); if (e == expected.end()) throw std::runtime_error("missing alpha expected " + id);
        const vector<uint8_t> raw = readBytes(cell(itemsT, r, "yuva420p"));
        if (raw.size() != mem10::rawBytesFor(mem10::Container::YUVA10, w, h)) throw std::runtime_error("raw size mismatch " + id);
        const vector<uint8_t> ref = encodeReference(mem10::Container::YUVA10, raw, w, h);
        const Checks c = runChecks(mem10::Container::YUVA10, raw, w, h, ref, true);
        const bool expMatch = ref.size() == e->second;
        if (!dump.empty()) writeBytes(fs::path(dump) / (id + ".qna9v2-yuva"), ref);
        bool hasActual = false, actMatch = true; uint64_t actBytes = 0;
        auto ai = actual.find(id);
        if (ai != actual.end()) {
            hasActual = true; const vector<uint8_t> ab = readBytes(ai->second); actBytes = ab.size(); actualCount++;
            actMatch = (ab == ref) && c.bytesEqual; if (actMatch) actualMatched++;
        }
        const bool actualReq = !opt1(a, "actual-dir").empty();
        const bool actualOk = !actualReq || (hasActual && actMatch);
        const bool ok = expMatch && c.bytesEqual && c.statsEqual && c.readAuditEq && c.decWholeEq && c.decRowIpEq && c.decOwnedEq && c.refDecodeEq && actualOk;
        all = all && ok;
        sumRef += ref.size(); sumExp += e->second; sumRaw += raw.size(); maxW = std::max<uint64_t>(maxW, w);
        maxStageW = std::max(maxStageW, c.stagePeakWhole); maxStageR = std::max(maxStageR, c.stagePeakRow);
        rows.push_back({id, std::to_string(w), std::to_string(h), std::to_string(raw.size()), std::to_string(e->second),
            std::to_string(ref.size()), std::to_string((int)expMatch), std::to_string(c.modeBytes[0]), std::to_string(c.modeBytes[1]),
            std::to_string(c.modeBytes[2]), std::to_string(c.modeBytes[3]), std::to_string(c.modeBytes[4]),
            std::to_string((int)c.bytesEqual), std::to_string((int)c.statsEqual), std::to_string((int)c.readAuditEq),
            std::to_string((int)c.decWholeEq), std::to_string((int)c.decRowIpEq), std::to_string((int)c.decOwnedEq), std::to_string((int)c.refDecodeEq),
            hasActual ? std::to_string(actBytes) : string(), hasActual ? std::to_string((int)actMatch) : string("na"),
            std::to_string(c.rows), std::to_string(c.copiedRows), std::to_string(c.stagePeakWhole), std::to_string(c.stagePeakRow),
            std::to_string(c.readWholeStrict), std::to_string(c.readRowStrict), std::to_string(c.readRowTwopass), std::to_string(c.ownedSourceBytes), std::to_string((int)ok)});
        if ((assigned % 5) == 0) std::fprintf(stderr, "yuva10 matrix shard %d/%d: %zu assigned rows done\n", shardIndex, shardCount, assigned);
    }
    writeCsv(opt1(a, "out"), kMatrixHead, rows);
    std::printf("YUVA10 matrix shard %d/%d: items=%zu (all=%zu) all_ok=%d sum_raw=%llu sum_ref=%llu sum_expected=%llu max_w=%llu max_stage_peak=%llu actual_present=%d actual_matched=%d\n",
        shardIndex, shardCount, assigned, itemsT.rows.size(), (int)all, (unsigned long long)sumRaw, (unsigned long long)sumRef, (unsigned long long)sumExp,
        (unsigned long long)maxW, (unsigned long long)std::max(maxStageW, maxStageR), actualCount, actualMatched);
    return all ? 0 : 1;
}

// ---- boundary matrix --------------------------------------------------------
static int cmdBoundary(const Args& a) {
    const vector<uint32_t> widths = {1,2,3,4,7,8,15,16,17,31,32,33,63,64,65,127,128,129,255,256,257,511,512,513,1024,2047,4095,4096,4097,8191,8192,16383,32767,32768,65535,65536};
    const vector<string> head = {"case_id","fmt","w","h","pattern","raw_bytes","ref_bytes","bytes_equal","stats_equal","read_audit_eq",
        "dec_whole_eq","dec_row_ip_eq","dec_owned_eq","ref_decode_eq","rows","copied_rows",
        "stage_peak_whole","stage_peak_row","row_stage_cap_used","row_stage_bound_w","owned_source_bytes",
        "read_whole_strict","read_row_strict","read_row_twopass","all_ok"};
    vector<vector<string>> rows; size_t cases = 0, passed = 0;
    uint64_t maxPeak = 0; uint64_t peakYuv9_65536 = 0, peakYuv10_65536 = 0;
    for (int fi = 0; fi < 2; ++fi) {
        const mem10::Container fmt = fi == 0 ? mem10::Container::YUV9 : mem10::Container::YUVA10;
        const char* fn = fi == 0 ? "YUV9" : "YUVA10";
        for (uint32_t w : widths) {
            const vector<uint32_t> hs = (w <= 1024u) ? vector<uint32_t>{1,2,3,5} : vector<uint32_t>{1,2,3};
            for (uint32_t h : hs) {
                for (int pat = 0; pat < 5; ++pat) {
                    const vector<uint8_t> raw = makeSynthetic(fmt, w, h, pat);
                    const vector<uint8_t> ref = encodeReference(fmt, raw, w, h);
                    const Checks c = runChecks(fmt, raw, w, h, ref, true);
                    const size_t bound = mem10::maxRowStageBytes(w);
                    const bool peakOk = c.stagePeakWhole <= bound && c.stagePeakRow <= bound;
                    const bool ok = c.bytesEqual && c.statsEqual && c.readAuditEq && c.decWholeEq && c.decRowIpEq && c.decOwnedEq && c.refDecodeEq && peakOk;
                    ++cases; if (ok) ++passed;
                    maxPeak = std::max(maxPeak, std::max(c.stagePeakWhole, c.stagePeakRow));
                    if (w == 65536u && pat == PAT_MAXRESID) { if (fi == 0) peakYuv9_65536 = std::max(peakYuv9_65536, c.stagePeakRow); else peakYuv10_65536 = std::max(peakYuv10_65536, c.stagePeakRow); }
                    const string cid = string(fn) + "_w" + std::to_string(w) + "_h" + std::to_string(h) + "_" + patName(pat);
                    rows.push_back({cid, fn, std::to_string(w), std::to_string(h), patName(pat), std::to_string(raw.size()), std::to_string(ref.size()),
                        std::to_string((int)c.bytesEqual), std::to_string((int)c.statsEqual), std::to_string((int)c.readAuditEq),
                        std::to_string((int)c.decWholeEq), std::to_string((int)c.decRowIpEq), std::to_string((int)c.decOwnedEq), std::to_string((int)c.refDecodeEq),
                        std::to_string(c.rows), std::to_string(c.copiedRows), std::to_string(c.stagePeakWhole), std::to_string(c.stagePeakRow),
                        std::to_string(mem10::kMaxRowStageBytes), std::to_string(bound), std::to_string(c.ownedSourceBytes),
                        std::to_string(c.readWholeStrict), std::to_string(c.readRowStrict), std::to_string(c.readRowTwopass), std::to_string((int)ok)});
                }
            }
        }
    }
    writeCsv(opt1(a, "out"), head, rows);
    std::printf("Boundary: cases=%zu passed=%zu max_observed_stage_peak=%llu peak_yuv9_w65536_maxresid=%llu peak_yuva10_w65536_maxresid=%llu\n",
        cases, passed, (unsigned long long)maxPeak, (unsigned long long)peakYuv9_65536, (unsigned long long)peakYuv10_65536);
    return cases == passed ? 0 : 1;
}

// ---- selftest / negative tests ---------------------------------------------
static void recordTest(vector<vector<string>>& rows, const string& name, bool ok, const string& detail) {
    rows.push_back({name, std::to_string((int)ok), detail});
}
template <class F> static void expectThrow(vector<vector<string>>& rows, const string& name, const string& expected, F&& fn) {
    try { fn(); recordTest(rows, name, false, "no exception; expected " + expected); }
    catch (const mem10::CodecError& e) { recordTest(rows, name, e.code == expected, "got " + e.code); }
    catch (const std::exception& e) { recordTest(rows, name, false, string("std::exception: ") + e.what()); }
}
static int cmdSelftest(const Args& a) {
    vector<vector<string>> rows;
    const mem10::Container Y9 = mem10::Container::YUV9, YA = mem10::Container::YUVA10;
    const uint32_t w = 37, h = 3;
    const vector<uint8_t> raw = makeSynthetic(Y9, w, h, PAT_MIXED);
    const vector<uint8_t> ref = encodeReference(Y9, raw, w, h);
    const vector<uint8_t> rawY = makeSynthetic(YA, w, h, PAT_MIXED);
    const vector<uint8_t> refY = encodeReference(YA, rawY, w, h);
    vector<uint8_t> stage(mem10::kMaxRowStageBytes), outbuf(65536), hist(65536), rowA(65536), rowB(65536);
    const size_t bound = mem10::maxRowStageBytes(w);
    VecSink sink;
    expectThrow(rows, "stage_one_byte_short_whole", "row_stage_capacity", [&] {
        mem10::encodeWhole(Y9, raw.data(), raw.size(), w, h, sink, stage.data(), bound - 1, outbuf.data(), outbuf.size(), true); });
    expectThrow(rows, "stage_one_byte_short_row", "row_stage_capacity", [&] {
        mem10::EncodeWorkspace ew{hist.data(), hist.size(), stage.data(), bound - 1, outbuf.data(), outbuf.size(), true};
        mem10::RowEncoder re; re.begin(Y9, w, h, sink, ew); });
    expectThrow(rows, "history_missing", "history_capacity", [&] {
        mem10::EncodeWorkspace ew{nullptr, 0, stage.data(), bound, outbuf.data(), outbuf.size(), true};
        mem10::RowEncoder re; re.begin(Y9, w, h, sink, ew); });
    expectThrow(rows, "history_too_small", "history_capacity", [&] {
        mem10::EncodeWorkspace ew{hist.data(), w - 1, stage.data(), bound, outbuf.data(), outbuf.size(), true};
        mem10::RowEncoder re; re.begin(Y9, w, h, sink, ew); });
    expectThrow(rows, "out_stage_null", "bad_out_stage", [&] {
        mem10::EncodeWorkspace ew{hist.data(), hist.size(), stage.data(), bound, nullptr, 16, true};
        mem10::RowEncoder re; re.begin(Y9, w, h, sink, ew); });
    expectThrow(rows, "invalid_row_len", "invalid_row_length", [&] {
        mem10::EncodeWorkspace ew{hist.data(), hist.size(), stage.data(), bound, outbuf.data(), outbuf.size(), true};
        mem10::RowEncoder re; re.begin(Y9, w, h, sink, ew); re.push_row(raw.data(), w - 1); });
    expectThrow(rows, "incomplete_finish", "incomplete_stream", [&] {
        mem10::EncodeWorkspace ew{hist.data(), hist.size(), stage.data(), bound, outbuf.data(), outbuf.size(), true};
        mem10::RowEncoder re; re.begin(Y9, w, h, sink, ew); re.finish(); });
    expectThrow(rows, "raw_len_mismatch", "raw_length_mismatch", [&] {
        mem10::encodeWhole(Y9, raw.data(), raw.size() - 1, w, h, sink, stage.data(), bound, outbuf.data(), outbuf.size(), true); });
    { vector<uint8_t> tiny(1); expectThrow(rows, "width_over_limit", "dimension_limit", [&] {
        mem10::encodeWhole(Y9, tiny.data(), tiny.size(), 65537u, 1, sink, stage.data(), stage.size(), outbuf.data(), outbuf.size(), true); }); }
    expectThrow(rows, "output_too_small", "output_too_small", [&] {
        vector<uint8_t> out(raw.size()); mem10::decodeWhole(ref.data(), ref.size(), out.data(), out.size() - 1); });
    expectThrow(rows, "row_buffer_too_small", "row_buffer_too_small", [&] {
        mem10::RowDecoder rd; rd.begin(ref.data(), ref.size()); rd.next_row(rowA.data(), w - 1); });
    expectThrow(rows, "truncated_stream", "truncated_stream", [&] {
        vector<uint8_t> out(raw.size()); mem10::decodeWhole(ref.data(), 20, out.data(), out.size()); });
    expectThrow(rows, "crc_flip_yuv9_whole", "crc_mismatch", [&] {
        vector<uint8_t> t = ref; t[20] ^= 1; vector<uint8_t> out(raw.size()); mem10::decodeWhole(t.data(), t.size(), out.data(), out.size()); });
    expectThrow(rows, "crc_flip_yuv9_row", "crc_mismatch", [&] {
        vector<uint8_t> t = ref; t[20] ^= 1; mem10::RowDecoder rd; rd.begin(t.data(), t.size()); });
    expectThrow(rows, "crc_flip_yuva10_whole", "payload_crc_mismatch", [&] {
        vector<uint8_t> t = refY; t[20] ^= 1; vector<uint8_t> out(rawY.size()); mem10::decodeWhole(t.data(), t.size(), out.data(), out.size()); });
    expectThrow(rows, "crc_flip_yuva10_row", "payload_crc_mismatch", [&] {
        vector<uint8_t> t = refY; t[20] ^= 1; mem10::RowDecoder rd; rd.begin(t.data(), t.size()); });
    expectThrow(rows, "bad_magic", "bad_magic", [&] {
        vector<uint8_t> t = ref; t[0] = 'Z'; vector<uint8_t> out(raw.size()); mem10::decodeWhole(t.data(), t.size(), out.data(), out.size()); });
    expectThrow(rows, "unsupported_flags", "unsupported_flags", [&] {
        vector<uint8_t> t = ref; t[6] = 6; mem10::wr32(t.data() + t.size() - 4, mem10::crc32Bytes(t.data(), t.size() - 4));
        vector<uint8_t> out(raw.size()); mem10::decodeWhole(t.data(), t.size(), out.data(), out.size()); });
    {
        const uint32_t W = 65536; auto r = makeSynthetic(Y9, W, 1, PAT_MAXRESID);
        vector<uint8_t> st(mem10::kMaxRowStageBytes), ob(65536); VecSink s;
        const mem10::EncodeStats es = mem10::encodeWhole(Y9, r.data(), r.size(), W, 1, s, st.data(), st.size(), ob.data(), ob.size(), true);
        const vector<uint8_t> rr = encodeReference(Y9, r, W, 1);
        recordTest(rows, "stage_exact_maxresid_yuv9_whole", es.stagePeakBytes == mem10::kMaxRowStageBytes && s.d == rr && es.inputSamplesRead == r.size(),
            "stage_peak=" + std::to_string(es.stagePeakBytes) + " expected=67584");
    }
    {
        const uint32_t W = 65536; auto r = makeSynthetic(YA, W, 1, PAT_MAXRESID);
        const vector<uint8_t> rr = encodeReference(YA, r, W, 1);
        vector<uint8_t> st(mem10::kMaxRowStageBytes), ob(65536), hb(65536); VecSink s;
        mem10::EncodeWorkspace ew{hb.data(), hb.size(), st.data(), st.size(), ob.data(), ob.size(), true};
        mem10::RowEncoder re; re.begin(YA, W, 1, s, ew); uint64_t reads = 0; re.setReadAuditCounter(&reads);
        pushAllRows(re, r, YA, W, 1); re.finish();
        recordTest(rows, "stage_exact_maxresid_yuva10_row", re.stats().stagePeakBytes == mem10::kMaxRowStageBytes && s.d == rr && reads == r.size(),
            "stage_peak=" + std::to_string(re.stats().stagePeakBytes) + " reads=" + std::to_string(reads) + " raw=" + std::to_string(r.size()));
    }
    {
        const vector<uint8_t> rr = ref; bool ok = true; string detail;
        for (size_t cap : {size_t(0), size_t(1), size_t(7), size_t(4096), size_t(65536)}) {
            vector<uint8_t> ob(cap); VecSink s;
            mem10::encodeWhole(Y9, raw.data(), raw.size(), w, h, s, stage.data(), bound, cap ? ob.data() : nullptr, cap, true);
            if (s.d != rr) ok = false;
            detail += std::to_string(cap) + ":" + std::to_string(s.d.size()) + " ";
        }
        recordTest(rows, "out_stage_variants_whole", ok, detail);
    }
    {
        bool ok = true; string detail;
        for (size_t cap : {size_t(0), size_t(1), size_t(7), size_t(4096), size_t(65536)}) {
            vector<uint8_t> ob(cap); VecSink s;
            mem10::EncodeWorkspace ew{hist.data(), hist.size(), stage.data(), bound, cap ? ob.data() : nullptr, cap, true};
            mem10::RowEncoder re; re.begin(Y9, w, h, s, ew); pushAllRows(re, raw, Y9, w, h); re.finish();
            if (s.d != ref) ok = false;
            detail += std::to_string(cap) + ":" + std::to_string(s.d.size()) + " ";
        }
        recordTest(rows, "out_stage_variants_row", ok, detail);
    }
    {
        VecSink s0; auto st = mem10::encodeWhole(Y9, raw.data(), raw.size(), w, h, s0, stage.data(), bound, outbuf.data(), outbuf.size(), true);
        recordTest(rows, "read_once_whole_strict", st.inputSamplesRead == raw.size(), "reads=" + std::to_string(st.inputSamplesRead) + " raw=" + std::to_string(raw.size()));
    }
    {
        VecSink s0; mem10::EncodeWorkspace ew{hist.data(), hist.size(), stage.data(), bound, outbuf.data(), outbuf.size(), true};
        mem10::RowEncoder re; re.begin(Y9, w, h, s0, ew); uint64_t reads = 0; re.setReadAuditCounter(&reads); pushAllRows(re, raw, Y9, w, h); re.finish();
        recordTest(rows, "read_once_row_strict", reads == raw.size(), "reads=" + std::to_string(reads) + " raw=" + std::to_string(raw.size()));
    }
    {
        VecSink s0; mem10::EncodeWorkspace ew{hist.data(), hist.size(), stage.data(), bound, outbuf.data(), outbuf.size(), false};
        mem10::RowEncoder re; re.begin(Y9, w, h, s0, ew); uint64_t reads = 0; re.setReadAuditCounter(&reads); pushAllRows(re, raw, Y9, w, h); re.finish();
        recordTest(rows, "twopass_row_reads_more", reads > raw.size(), "reads=" + std::to_string(reads) + " raw=" + std::to_string(raw.size()));
    }
    {
        VecSink s0; mem10::OwnedRowEncoder oe; uint64_t ownedReads = 0;
        oe.begin(Y9, w, h, s0, rowA.data(), rowA.size(), rowB.data(), rowB.size(), outbuf.data(), outbuf.size());
        pushAllOwned(oe, raw, Y9, w, h, &ownedReads); oe.finish();
        recordTest(rows, "owned_source_read_once", ownedReads == raw.size() && s0.d == ref, "source_bytes_read=" + std::to_string(ownedReads) + " raw=" + std::to_string(raw.size()));
    }
    writeCsv(opt1(a, "out"), {"name", "ok", "detail"}, rows);
    size_t pass = 0; for (const auto& r : rows) if (r[1] == "1") ++pass;
    std::printf("Selftest: tests=%zu passed=%zu\n", rows.size(), pass);
    for (const auto& r : rows) if (r[1] != "1") std::printf("  FAIL %s: %s\n", r[0].c_str(), r[2].c_str());
    return pass == rows.size() ? 0 : 1;
}

// ---- memory / allocation / sizeof audit ------------------------------------
static vector<string> wsRow(const string& fmt, const string& profile, uint32_t w, uint32_t h,
                            uint64_t history, uint64_t historyTouched, uint64_t rowWork,
                            uint64_t stageCap, uint64_t stagePeak, uint64_t outCap,
                            uint64_t objectBytes, const AllocReading& ar, const string& notes) {
    const uint64_t required = history + rowWork + stageCap + outCap;
    return {fmt, profile, std::to_string(w), std::to_string(h), std::to_string(history), std::to_string(historyTouched),
        std::to_string(rowWork), std::to_string(stageCap), std::to_string(stagePeak), std::to_string(outCap),
        std::to_string(objectBytes), std::to_string(ar.calls), std::to_string(ar.bytes), std::to_string(required), notes};
}

static int cmdAudit(const Args& a) {
    // sizeof table
    vector<vector<string>> szRows;
    {
        auto add = [&](const char* name, size_t bytes) { szRows.push_back({name, std::to_string(bytes)}); };
        add("RowStage", sizeof(mem10::RowStage)); add("BitWriter", sizeof(mem10::BitWriter));
        add("Crc32", sizeof(mem10::Crc32)); add("StreamEncoderCore", sizeof(mem10::StreamEncoderCore));
        add("RowEncoder", sizeof(mem10::RowEncoder)); add("OwnedRowEncoder", sizeof(mem10::OwnedRowEncoder));
        add("RowDecoder", sizeof(mem10::RowDecoder)); add("BitReader", sizeof(mem10::BitReader));
        add("ParsedStream", sizeof(mem10::ParsedStream)); add("DecodedInfo", sizeof(mem10::DecodedInfo));
        add("EncodeStats", sizeof(mem10::EncodeStats)); add("DecodeStats", sizeof(mem10::DecodeStats));
        add("EncodeWorkspace", sizeof(mem10::EncodeWorkspace));
    }
    writeCsv(opt1(a, "sizeof-out"), {"type", "bytes"}, szRows);

    const vector<string> wsHead = {"fmt","profile","width","height","history_bytes","history_touched_bytes","row_work_bytes",
        "row_stage_capacity_bytes","row_stage_peak_bytes","out_stage_capacity_bytes","object_bytes","core_new_calls","core_new_bytes",
        "required_buffers_total_bytes","notes"};
    vector<vector<string>> wsRows; bool coreZero = true;
    constexpr size_t kStageCap = mem10::kMaxRowStageBytes;
    constexpr size_t kOutCap = mem10::kDefaultOutStageBytes;
    constexpr size_t kHistCap = mem10::kHistoryBytes;
    for (int fi = 0; fi < 2; ++fi) {
        const mem10::Container fmt = fi == 0 ? mem10::Container::YUV9 : mem10::Container::YUVA10;
        const char* fn = fi == 0 ? "YUV9" : "YUVA10";
        for (uint32_t w : {64u, 65536u}) {
            const uint32_t h = 2;
            const vector<uint8_t> raw = makeSynthetic(fmt, w, h, PAT_MIXED);
            const vector<uint8_t> ref = encodeReference(fmt, raw, w, h);
            vector<uint8_t> stage(kStageCap), outbuf(kOutCap), hist(kHistCap), rowA(65536), rowB(65536);
            const size_t streamCap = raw.size() * 3u + 4096u;
            vector<uint8_t> streamBuf(streamCap);
            // 1. whole encode strict
            {
                FixedSinkM fs(streamBuf.data(), streamBuf.size()); mem10::EncodeStats st;
                const AllocReading ar = measureAlloc([&] { st = mem10::encodeWhole(fmt, raw.data(), raw.size(), w, h, fs, stage.data(), kStageCap, outbuf.data(), kOutCap, true); });
                coreZero = coreZero && ar.calls == 0;
                wsRows.push_back(wsRow(fn, "whole_encode_strict", w, h, 0, 0, 0, kStageCap, st.stagePeakBytes, kOutCap, 0, ar,
                    "zero history; previous input row = cur-pw; input raw/output stream caller-owned; stage+outbuf are output staging"));
                if (fs.len != ref.size()) throw std::runtime_error("audit whole encode size");
            }
            // 2. whole encode two-pass (no row stage; not strict once-read)
            {
                FixedSinkM fs(streamBuf.data(), streamBuf.size()); mem10::EncodeStats st;
                const AllocReading ar = measureAlloc([&] { st = mem10::encodeWhole(fmt, raw.data(), raw.size(), w, h, fs, nullptr, 0, outbuf.data(), kOutCap, false); });
                coreZero = coreZero && ar.calls == 0;
                wsRows.push_back(wsRow(fn, "whole_encode_twopass", w, h, 0, 0, 0, 0, 0, kOutCap, 0, ar,
                    "zero history; no row stage; memcmp then encode re-reads non-copy input rows (not strict once-read)"));
            }
            // 3. streaming borrowed row strict
            {
                FixedSinkM fs(streamBuf.data(), streamBuf.size()); mem10::RowEncoder re;
                mem10::EncodeWorkspace ew{hist.data(), hist.size(), stage.data(), kStageCap, outbuf.data(), kOutCap, true};
                const AllocReading ar = measureAlloc([&] { re.begin(fmt, w, h, fs, ew); pushAllRows(re, raw, fmt, w, h); re.finish(); });
                const mem10::EncodeStats st = re.stats(); coreZero = coreZero && ar.calls == 0;
                wsRows.push_back(wsRow(fn, "row_encode_borrowed_strict", w, h, kHistCap, w, 0, kStageCap, st.stagePeakBytes, kOutCap, sizeof(mem10::RowEncoder), ar,
                    "strict once-read; one fixed 64KiB history row updated in place; row stage is output staging, not history"));
            }
            // 4. streaming borrowed row two-pass
            {
                FixedSinkM fs(streamBuf.data(), streamBuf.size()); mem10::RowEncoder re;
                mem10::EncodeWorkspace ew{hist.data(), hist.size(), stage.data(), kStageCap, outbuf.data(), kOutCap, false};
                const AllocReading ar = measureAlloc([&] { re.begin(fmt, w, h, fs, ew); pushAllRows(re, raw, fmt, w, h); re.finish(); });
                coreZero = coreZero && ar.calls == 0;
                wsRows.push_back(wsRow(fn, "row_encode_borrowed_twopass", w, h, kHistCap, w, 0, 0, 0, kOutCap, sizeof(mem10::RowEncoder), ar,
                    "one fixed 64KiB history row; no row stage; memcmp+encode reads non-copy borrowed rows twice"));
            }
            // 5. streaming owned row (two row buffers)
            {
                vector<uint8_t> ra(w), rb(w); FixedSinkM fs(streamBuf.data(), streamBuf.size()); mem10::OwnedRowEncoder oe;
                const AllocReading ar = measureAlloc([&] { uint64_t reads = 0; oe.begin(fmt, w, h, fs, ra.data(), ra.size(), rb.data(), rb.size(), outbuf.data(), kOutCap); pushAllOwned(oe, raw, fmt, w, h, &reads); oe.finish(); });
                coreZero = coreZero && ar.calls == 0;
                wsRows.push_back(wsRow(fn, "row_encode_owned", w, h, 0, 0, (uint64_t)2u * w, 0, 0, kOutCap, sizeof(mem10::OwnedRowEncoder), ar,
                    "encoder-owned prev+cur rows via caller buffers (2w, not fixed); external RowSource samples delivered once; internal cur copy re-traversed"));
            }
            // 6. streaming row decode in place (caller output row is history)
            {
                mem10::RowDecoder rd; vector<uint8_t> rowbuf(65536), outInPlace(raw.size());
                const AllocReading ar = measureAlloc([&] {
                    rd.begin(ref.data(), ref.size()); size_t off = 0;
                    while (!rd.done()) { const uint32_t pw = rd.next_row(rowbuf.data(), rowbuf.size()); std::memcpy(outInPlace.data() + off, rowbuf.data(), pw); off += pw; }
                    rd.finish();
                });
                coreZero = coreZero && ar.calls == 0;
                if (outInPlace != raw) throw std::runtime_error("audit row decode in place mismatch");
                wsRows.push_back(wsRow(fn, "row_decode_inplace", w, h, 0, 0, 65536, 0, 0, 0, sizeof(mem10::RowDecoder), ar,
                    "decoder-owned history=0; caller fixed 64KiB row_work is output row and single history row (in-place); not a decoder buffer"));
            }
            // 7. streaming row decode with decoder-owned fixed history window
            {
                vector<uint8_t> histDec(65536), outOwned(raw.size()); FixedSinkM fs(outOwned.data(), outOwned.size());
                const AllocReading ar = measureAlloc([&] { mem10::decodeToSink(ref.data(), ref.size(), fs, histDec.data(), histDec.size()); });
                coreZero = coreZero && ar.calls == 0;
                if (outOwned != raw) throw std::runtime_error("audit owned history decode mismatch");
                wsRows.push_back(wsRow(fn, "row_decode_owned_history", w, h, kHistCap, w, 0, 0, 0, 0, sizeof(mem10::RowDecoder), ar,
                    "decoder-owned fixed 64KiB history window reused across planes; row copied to caller sink/output (excluded)"));
            }
            // 8. whole decode (zero history)
            {
                vector<uint8_t> outWhole(raw.size()); mem10::DecodedInfo di;
                const AllocReading ar = measureAlloc([&] { di = mem10::decodeWhole(ref.data(), ref.size(), outWhole.data(), outWhole.size()); });
                coreZero = coreZero && ar.calls == 0;
                if (outWhole != raw) throw std::runtime_error("audit whole decode mismatch");
                wsRows.push_back(wsRow(fn, "whole_decode", w, h, 0, 0, 0, 0, 0, 0, 0, ar,
                    "zero history; previous reconstructed row = caller output cur-pw; caller raw output excluded"));
            }
        }
    }
    writeCsv(opt1(a, "workspace-out"), wsHead, wsRows);

    // current round-9/10 implementations allocation measurements
    vector<vector<string>> cur;
    for (uint32_t w : {64u, 65536u}) {
        const uint32_t h = 2;
        const vector<uint8_t> rawY = makeSynthetic(mem10::Container::YUV9, w, h, PAT_MIXED);
        vector<uint8_t> sb(rawY.size() * 3u + 4096u); size_t yLen = 0;
        {
            RawSrc9 src(rawY.data(), rawY.size()); FixedSink9 sink(sb.data(), sb.size());
            const AllocReading ar = measureAlloc([&] { yuv9::encodeI420(w, h, 7, src, sink); }); yLen = sink.len;
            cur.push_back({"yuv9_current", "encode", std::to_string(w), std::to_string(h), std::to_string(ar.calls), std::to_string(ar.bytes), "65536 + 2*w", "two w rows (prev,cur) + 64KiB PayloadWriter"});
        }
        {
            vector<uint8_t> out(rawY.size()); FixedSink9 sink(out.data(), out.size());
            const AllocReading ar = measureAlloc([&] { yuv9::decodeI420(sb.data(), yLen, sink); });
            cur.push_back({"yuv9_current", "decode", std::to_string(w), std::to_string(h), std::to_string(ar.calls), std::to_string(ar.bytes), "2*w", "two w rows (prev,cur)"});
        }
        const vector<uint8_t> rawU = makeSynthetic(mem10::Container::YUVA10, w, h, PAT_MIXED);
        vector<uint8_t> sbU(rawU.size() * 3u + 4096u); size_t uLen = 0;
        {
            qna9v2::BufferRowSource src(rawU.data(), rawU.size()); FixedSinkQ sink(sbU.data(), sbU.size());
            const AllocReading ar = measureAlloc([&] { qna9v2::encodeYuva10(w, h, src, sink, nullptr); }); uLen = sink.len;
            cur.push_back({"yuva10_current", "encode", std::to_string(w), std::to_string(h), std::to_string(ar.calls), std::to_string(ar.bytes), "65536 + 2*w", "two w rows (prev,cur) + 64KiB PayloadWriter, reused across Y/U/V/A"});
        }
        {
            vector<uint8_t> out(rawU.size()); size_t rawLen = 0;
            const AllocReading ar = measureAlloc([&] { qna9v2::decodeYuva10(sbU.data(), uLen, out.data(), out.size(), &rawLen, nullptr); });
            cur.push_back({"yuva10_current", "decode", std::to_string(w), std::to_string(h), std::to_string(ar.calls), std::to_string(ar.bytes), "2*w", "two w rows (prev,cur), reused across four planes"});
        }
    }
    writeCsv(opt1(a, "current-out"), {"impl","operation","width","height","new_calls","new_bytes","formula","note"}, cur);

    // read-once audit
    vector<vector<string>> raRows;
    const vector<string> raHead = {"fmt","width","height","pattern","raw_bytes","whole_strict_reads","row_strict_reads","row_twopass_reads",
        "owned_source_bytes","expected_once_bytes","strict_ok","twopass_ge_once","notes"};
    for (int fi = 0; fi < 2; ++fi) {
        const mem10::Container fmt = fi == 0 ? mem10::Container::YUV9 : mem10::Container::YUVA10;
        const char* fn = fi == 0 ? "YUV9" : "YUVA10";
        for (uint32_t w : {1u, 31u, 64u, 123u, 1000u, 65536u}) {
            const uint32_t h = 2;
            for (int pat : {PAT_MIXED, PAT_FLAT0, PAT_ROWCOPY_UP}) {
                const vector<uint8_t> raw = makeSynthetic(fmt, w, h, pat);
                const ModesResult m = runModes(fmt, raw, w, h);
                const uint64_t wholeStrict = m.st[0].inputSamplesRead, rowStrict = m.st[2].inputSamplesRead, row2 = m.st[3].inputSamplesRead;
                const bool strictOk = wholeStrict == raw.size() && rowStrict == raw.size() && m.ownedSourceBytes == raw.size();
                raRows.push_back({fn, std::to_string(w), std::to_string(h), patName(pat), std::to_string(raw.size()), std::to_string(wholeStrict),
                    std::to_string(rowStrict), std::to_string(row2), std::to_string(m.ownedSourceBytes), std::to_string(raw.size()),
                    std::to_string((int)strictOk), std::to_string((int)(row2 >= raw.size())),
                    "strict modes count current-row sample accesses; twopass row counts memcmp + encode reads; owned counts external RowSource bytes"});
            }
        }
    }
    writeCsv(opt1(a, "read-out"), raHead, raRows);
    std::printf("Audit: workspace_rows=%zu core_all_zero=%d current_impl_rows=%zu read_rows=%zu\n", wsRows.size(), (int)coreZero, cur.size(), raRows.size());
    return coreZero ? 0 : 1;
}

int main(int argc, char** argv) {
    try {
        const Args a = parseArgs(argc, argv);
        if (a.pos.empty()) { std::fprintf(stderr, "usage: mem10_tool matrix-yuv9|matrix-yuva10|boundary|selftest|audit [options]\n"); return 2; }
        const string cmd = a.pos[0];
        if (cmd == "matrix-yuv9") return cmdMatrixYuv9(a);
        if (cmd == "matrix-yuva10") return cmdMatrixYuva10(a);
        if (cmd == "boundary") return cmdBoundary(a);
        if (cmd == "selftest") return cmdSelftest(a);
        if (cmd == "audit") return cmdAudit(a);
        std::fprintf(stderr, "unknown command: %s\n", cmd.c_str()); return 2;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "FATAL: %s\n", e.what());
        return 2;
    }
}
