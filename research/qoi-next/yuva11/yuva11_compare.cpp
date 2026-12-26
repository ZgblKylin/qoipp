#include "qn_yuva11.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <vector>
#include <string>
#include <map>
#include <algorithm>
#include <iterator>
#include <filesystem>
using namespace qnc2;

static std::vector<uint8_t> readFile(const std::string& p) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return {};
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}
static bool writeFile(const std::string& p, const std::vector<uint8_t>& v) {
    std::ofstream f(p, std::ios::binary); if (!f) return false;
    f.write((const char*)v.data(), (std::streamsize)v.size()); return (bool)f;
}
static bool writeText(const std::string& p, const std::string& s) {
    std::ofstream f(p, std::ios::binary); if (!f) return false; f << s; return (bool)f;
}
static std::vector<std::string> splitCsv(const std::string& line) {
    std::vector<std::string> v; std::string cur; bool q = false;
    for (size_t i = 0; i < line.size(); ++i) {
        char c = line[i];
        if (c == '"') { if (q && i + 1 < line.size() && line[i+1] == '"') { cur.push_back('"'); ++i; } else q = !q; }
        else if (c == ',' && !q) { v.push_back(cur); cur.clear(); }
        else if (c != (char)13) cur.push_back(c);
    }
    v.push_back(cur); return v;
}
static std::vector<std::string> splitTab(const std::string& line) {
    std::vector<std::string> v; std::string cur;
    for (char c : line) { if (c == '\t') { v.push_back(cur); cur.clear(); } else if (c != '\r') cur.push_back(c); }
    v.push_back(cur); return v;
}
using Row = std::map<std::string,std::string>;
static std::vector<Row> loadCsv(const std::string& path) {
    std::vector<Row> rows; std::ifstream f(path); if (!f) return rows; std::string line;
    if (!std::getline(f, line)) return rows;
    auto hdr = splitCsv(line);
    while (std::getline(f, line)) {
        if (line.empty() || line == "\r") continue;
        auto c = splitCsv(line); if (c.size() < hdr.size()) c.resize(hdr.size());
        Row m; for (size_t i = 0; i < hdr.size(); ++i) m[hdr[i]] = c[i]; rows.push_back(m);
    }
    return rows;
}
static std::vector<Row> loadTsv(const std::string& path) {
    std::vector<Row> rows; std::ifstream f(path); if (!f) return rows; std::string line;
    if (!std::getline(f, line)) return rows;
    auto hdr = splitTab(line);
    while (std::getline(f, line)) {
        if (line.empty() || line == "\r") continue;
        auto c = splitTab(line); Row m; for (size_t i = 0; i < hdr.size() && i < c.size(); ++i) m[hdr[i]] = c[i]; rows.push_back(m);
    }
    return rows;
}
static long long toLL(const std::string& s) { return s.empty() ? -1 : std::atoll(s.c_str()); }

static inline uint32_t rotr32(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }
static std::string sha256hex(const uint8_t* data, size_t len) {
    static const uint32_t K[64] = {
        0x428a2f98u,0x71374491u,0xb5c0fbcfu,0xe9b5dba5u,0x3956c25bu,0x59f111f1u,0x923f82a4u,0xab1c5ed5u,
        0xd807aa98u,0x12835b01u,0x243185beu,0x550c7dc3u,0x72be5d74u,0x80deb1feu,0x9bdc06a7u,0xc19bf174u,
        0xe49b69c1u,0xefbe4786u,0x0fc19dc6u,0x240ca1ccu,0x2de92c6fu,0x4a7484aau,0x5cb0a9dcu,0x76f988dau,
        0x983e5152u,0xa831c66du,0xb00327c8u,0xbf597fc7u,0xc6e00bf3u,0xd5a79147u,0x06ca6351u,0x14292967u,
        0x27b70a85u,0x2e1b2138u,0x4d2c6dfcu,0x53380d13u,0x650a7354u,0x766a0abbu,0x81c2c92eu,0x92722c85u,
        0xa2bfe8a1u,0xa81a664bu,0xc24b8b70u,0xc76c51a3u,0xd192e819u,0xd6990624u,0xf40e3585u,0x106aa070u,
        0x19a4c116u,0x1e376c08u,0x2748774cu,0x34b0bcb5u,0x391c0cb3u,0x4ed8aa4au,0x5b9cca4fu,0x682e6ff3u,
        0x748f82eeu,0x78a5636fu,0x84c87814u,0x8cc70208u,0x90befffau,0xa4506cebu,0xbef9a3f7u,0xc67178f2u};
    uint32_t h[8] = {0x6a09e667u,0xbb67ae85u,0x3c6ef372u,0xa54ff53au,0x510e527fu,0x9b05688cu,0x1f83d9abu,0x5be0cd19u};
    std::vector<uint8_t> msg(data, data + len);
    const uint64_t bitlen = (uint64_t)len * 8u;
    msg.push_back(0x80u); while (msg.size() % 64u != 56u) msg.push_back(0u);
    for (int i = 7; i >= 0; --i) msg.push_back((uint8_t)((bitlen >> (8 * i)) & 0xFFu));
    for (size_t off = 0; off < msg.size(); off += 64u) {
        uint32_t w[64];
        for (int i = 0; i < 16; ++i) w[i] = ((uint32_t)msg[off+4*i] << 24) | ((uint32_t)msg[off+4*i+1] << 16) | ((uint32_t)msg[off+4*i+2] << 8) | (uint32_t)msg[off+4*i+3];
        for (int i = 16; i < 64; ++i) {
            uint32_t s0 = rotr32(w[i-15],7) ^ rotr32(w[i-15],18) ^ (w[i-15] >> 3);
            uint32_t s1 = rotr32(w[i-2],17) ^ rotr32(w[i-2],19) ^ (w[i-2] >> 10);
            w[i] = w[i-16] + s0 + w[i-7] + s1;
        }
        uint32_t a=h[0],b=h[1],c=h[2],d=h[3],e=h[4],f=h[5],g=h[6],hh=h[7];
        for (int i = 0; i < 64; ++i) {
            uint32_t S1 = rotr32(e,6) ^ rotr32(e,11) ^ rotr32(e,25);
            uint32_t ch = (e & f) ^ ((~e) & g);
            uint32_t t1 = hh + S1 + ch + K[i] + w[i];
            uint32_t S0 = rotr32(a,2) ^ rotr32(a,13) ^ rotr32(a,22);
            uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            uint32_t t2 = S0 + maj;
            hh=g; g=f; f=e; e=d+t1; d=c; c=b; b=a; a=t1+t2;
        }
        h[0]+=a; h[1]+=b; h[2]+=c; h[3]+=d; h[4]+=e; h[5]+=f; h[6]+=g; h[7]+=hh;
    }
    static const char* hex = "0123456789abcdef"; std::string out; out.reserve(64);
    for (int i = 0; i < 8; ++i) for (int k = 3; k >= 0; --k) { uint8_t x = (uint8_t)((h[i] >> (8 * k)) & 0xFFu); out.push_back(hex[x >> 4]); out.push_back(hex[x & 15]); }
    return out;
}

struct Agg { long long n=0, wins=0, losses=0, ties=0, bytes=0, rate=0, qoy4=0, rowrun=0, deltaRate=0, deltaQoy=0, betterThanRowrun=0, equalRowrun=0, worseThanRowrun=0; };
static void add(Agg& a, long long bytes, long long rate, long long qoy4, long long rr) {
    a.n++; a.bytes += bytes; a.rate += rate; a.qoy4 += qoy4; a.rowrun += rr;
    if (bytes < qoy4) a.wins++; else if (bytes > qoy4) a.losses++; else a.ties++;
    a.deltaRate += bytes - rate; a.deltaQoy += bytes - qoy4;
    if (rr >= 0) { if (bytes < rr) a.betterThanRowrun++; else if (bytes == rr) a.equalRowrun++; else a.worseThanRowrun++; }
}
static std::string subsetOf(const std::string& g) { if (g == "old45") return "old45"; if (g == "new_sysui_fresh") return "supplement13"; return "main61"; }

int main(int argc, char** argv) {
    const std::string root = argc > 1 ? argv[1] : ".";
    const std::string ratePath = root + "/bin/qoi-next-research/review-rate10/rate.csv";
    const std::string alphaTsvPath = root + "/research/qoi-next/alpha9/items_alpha9.tsv";
    const std::string oldCmpPath = root + "/research/qoi-next/container10/results/comparison.csv";
    const std::string newCmpPath = root + "/research/qoi-next/round10-newdata/results/formal_qnc2_comparison.csv";
    const std::string outDir = root + "/bin/qoi-next-research/build-yuva11/streams";
    const std::string outCsv = root + "/research/qoi-next/yuva11/results/comparison.csv";
    const std::string outSummary = root + "/bin/qoi-next-research/build-yuva11/compare_summary.txt";
    std::error_code ec; std::filesystem::create_directories(outDir, ec);
    auto rateRows = loadCsv(ratePath);
    if (rateRows.size() != 119u) { std::fprintf(stderr, "rate.csv rows=%zu expected 119\n", rateRows.size()); return 1; }
    auto alphaRows = loadTsv(alphaTsvPath);
    std::map<std::string,std::string> alphaRaw; for (const auto& r : alphaRows) { auto it = r.find("id"); auto rp = r.find("yuva420p"); if (it != r.end() && rp != r.end()) alphaRaw[it->second] = rp->second; }
    std::map<std::string,Row> oldCmp, newCmp;
    for (const auto& r : loadCsv(oldCmpPath)) oldCmp[r.at("item")] = r;
    for (const auto& r : loadCsv(newCmpPath)) newCmp[r.at("id")] = r;

    std::ostringstream csv;
    csv << "item,subset,rate_group,width,height,raw_sha256,stream_sha256,header_bytes,payload_bits,payload_bytes,pad_bits,total_bytes,rate_all_gap8,delta_vs_rate,qoy4_bytes,delta_vs_qoy4,win_vs_qoy4,round10_rowrun_bytes,delta_vs_round10_rowrun,coded_rows,const_rows,repeat_rows,const_runs,repeat_runs,full_blocks,tail_blocks,zero_run_blocks,legacy_left_blocks,legacy_up_blocks,gap8_blocks,gap8_full_blocks,gap8_tail_blocks,gap8_left_blocks,gap8_up_blocks,gap8_nonzero_samples,stream_path,encode_status,decode_status,roundtrip_equal\n";
    Agg all, aOld, aMain, aSup;
    long long nRoundtrip = 0, nRateMatch = 0, maxAbsRateDelta = 0;
    std::vector<std::pair<long long,std::string>> losses;
    for (const auto& r : rateRows) {
        const std::string id = r.at("item"), group = r.at("group");
        const uint32_t W = (uint32_t)std::strtoul(r.at("w").c_str(), nullptr, 10);
        const uint32_t H = (uint32_t)std::strtoul(r.at("h").c_str(), nullptr, 10);
        const long long rateGap = toLL(r.at("all_gap8")), qoy4 = toLL(r.at("qoy4"));
        const std::string subset = subsetOf(group);
        std::string rawPath;
        if (group == "old45") { auto it = alphaRaw.find(id); if (it == alphaRaw.end()) { std::fprintf(stderr, "no alpha9 path for %s\n", id.c_str()); return 1; } rawPath = root + "/" + it->second; }
        else rawPath = root + "/bin/qoi-next-research/build-round10-newdata/raw/" + id + "/yuva420p.raw";
        auto raw = readFile(rawPath);
        const uint64_t cw = ((uint64_t)W + 1u) / 2u, ch = ((uint64_t)H + 1u) / 2u;
        const uint64_t expectRaw = 2ull * W * H + 2ull * cw * ch;
        if (raw.size() != expectRaw) { std::fprintf(stderr, "raw size mismatch %s: got %zu expected %llu (%s)\n", id.c_str(), raw.size(), (unsigned long long)expectRaw, rawPath.c_str()); return 1; }
        std::vector<uint8_t> stream; Stats st; MemoryRowSource src(raw.data(), raw.size());
        Status es = encodeYuva(src, W, H, 2, stream, &st);
        if (es != OK) { std::fprintf(stderr, "encode failed %s: %s\n", id.c_str(), status_name(es)); return 1; }
        std::vector<uint8_t> dec(raw.size(), 0xAB); size_t rl = 0;
        Status ds = decode(stream.data(), stream.size(), dec.data(), dec.size(), &rl);
        const bool eq = (ds == OK && rl == raw.size() && std::memcmp(dec.data(), raw.data(), raw.size()) == 0);
        if (eq) ++nRoundtrip;
        const std::string streamPath = outDir + "/" + id + ".qnc2";
        if (!writeFile(streamPath, stream)) { std::fprintf(stderr, "write failed %s\n", streamPath.c_str()); return 1; }
        const std::string rawSha = sha256hex(raw.data(), raw.size());
        const std::string streamSha = sha256hex(stream.data(), stream.size());
        long long rr = -1;
        if (group == "old45") { auto it = oldCmp.find(id); if (it != oldCmp.end()) rr = toLL(it->second.at("qnc2_rowrun_bytes")); }
        else { auto it = newCmp.find(id); if (it != newCmp.end()) rr = toLL(it->second.at("qnc2_yuvar_bytes")); }
        const long long total = (long long)stream.size(), deltaRate = total - rateGap;
        if (deltaRate == 0) ++nRateMatch;
        if (std::llabs(deltaRate) > maxAbsRateDelta) maxAbsRateDelta = std::llabs(deltaRate);
        if (total >= qoy4) losses.push_back({total - qoy4, id});
        add(all, total, rateGap, qoy4, rr);
        if (subset == "old45") add(aOld, total, rateGap, qoy4, rr); else if (subset == "main61") add(aMain, total, rateGap, qoy4, rr); else add(aSup, total, rateGap, qoy4, rr);
        csv << id << ',' << subset << ',' << group << ',' << W << ',' << H << ',' << rawSha << ',' << streamSha << ','
            << st.header_bytes << ',' << st.payload_bits << ',' << st.payload_bytes << ',' << st.pad_bits << ',' << total << ','
            << rateGap << ',' << deltaRate << ',' << qoy4 << ',' << (total - qoy4) << ',' << (total < qoy4 ? 1 : 0) << ','
            << rr << ',' << (rr >= 0 ? total - rr : -1) << ','
            << st.coded_rows << ',' << st.const_rows << ',' << st.repeat_rows << ',' << st.const_runs << ',' << st.repeat_runs << ','
            << st.full_blocks << ',' << st.tail_blocks << ',' << st.zero_run_blocks << ',' << st.left_blocks << ',' << st.up_blocks << ','
            << st.gap8_blocks << ',' << st.gap8_full_blocks << ',' << st.gap8_tail_blocks << ',' << st.gap8_left_blocks << ',' << st.gap8_up_blocks << ',' << st.gap8_nonzero_samples << ','
            << "bin/qoi-next-research/build-yuva11/streams/" << id << ".qnc2," << status_name(es) << ',' << status_name(ds) << ',' << (eq ? 1 : 0) << '\n';
    }
    std::ostringstream txt;
    txt << "items=" << all.n << "\n";
    txt << "actual_roundtrip_ok=" << nRoundtrip << "/" << all.n << "\n";
    txt << "actual_equals_rate_all_gap8=" << nRateMatch << "/" << all.n << " max_abs_delta=" << maxAbsRateDelta << "\n";
    txt << "actual_total_bytes=" << all.bytes << " qoy4_total=" << all.qoy4 << " delta_vs_qoy4=" << all.deltaQoy << "\n";
    txt << "all: wins=" << all.wins << " losses=" << all.losses << " ties=" << all.ties << " rate_total=" << all.rate << " delta_vs_rate=" << all.deltaRate << "\n";
    auto emit = [&](const char* name, const Agg& a) {
        txt << name << ": n=" << a.n << " wins=" << a.wins << " losses=" << a.losses << " ties=" << a.ties << " bytes=" << a.bytes << " qoy4=" << a.qoy4 << " delta_vs_qoy4=" << a.deltaQoy << " rate_total=" << a.rate << " delta_vs_rate=" << a.deltaRate << " round10_rowrun_total=" << a.rowrun << " vs_rowrun_better=" << a.betterThanRowrun << " equal=" << a.equalRowrun << " worse=" << a.worseThanRowrun << "\n";
    };
    emit("old45", aOld); emit("main61", aMain); emit("supplement13", aSup); emit("all", all);
    std::sort(losses.begin(), losses.end());
    txt << "losses_increasing:"; for (const auto& p : losses) txt << " " << p.second << "=+" << p.first; txt << "\n";
    if (!writeText(outCsv, csv.str())) { std::fprintf(stderr, "cannot write %s\n", outCsv.c_str()); return 1; }
    if (!writeText(outSummary, txt.str())) { std::fprintf(stderr, "cannot write %s\n", outSummary.c_str()); return 1; }
    std::printf("%s", txt.str().c_str());
    const bool ok = (all.n == 119 && nRoundtrip == all.n && nRateMatch == all.n && aOld.n == 45 && aOld.wins == 41 && aOld.losses == 4 && aOld.bytes == 14249964LL && aMain.n == 61 && aMain.wins == 53 && aMain.losses == 8 && aMain.bytes == 7409028LL && aMain.qoy4 == 7559906LL && aSup.n == 13 && aSup.wins == 12 && aSup.losses == 1 && aSup.bytes == 192095LL && all.wins == 106 && all.losses == 13 && all.bytes == 21851087LL);
    return ok ? 0 : 1;
}
