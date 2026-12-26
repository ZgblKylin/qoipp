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
using namespace qnc2;

static std::vector<uint8_t> readFile(const std::string& p) { std::ifstream f(p, std::ios::binary); if (!f) return {}; return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), {}); }
static bool writeText(const std::string& p, const std::string& s) { std::ofstream f(p, std::ios::binary); if (!f) return false; f << s; return (bool)f; }
static std::vector<std::string> splitCsv(const std::string& line) {
    std::vector<std::string> v; std::string cur; bool q = false;
    for (size_t i = 0; i < line.size(); ++i) { char c = line[i];
        if (c == '"') { if (q && i + 1 < line.size() && line[i+1] == '"') { cur.push_back('"'); ++i; } else q = !q; }
        else if (c == ',' && !q) { v.push_back(cur); cur.clear(); } else if (c != (char)13) cur.push_back(c); }
    v.push_back(cur); return v;
}
static std::vector<std::string> splitTab(const std::string& line) {
    std::vector<std::string> v; std::string cur; for (char c : line) { if (c == '\t') { v.push_back(cur); cur.clear(); } else if (c != '\r') cur.push_back(c); } v.push_back(cur); return v;
}
using Row = std::map<std::string,std::string>;
static std::vector<Row> loadTable(const std::string& path, char sep) {
    std::vector<Row> rows; std::ifstream f(path); if (!f) return rows; std::string line;
    if (!std::getline(f, line)) return rows;
    auto hdr = sep == '\t' ? splitTab(line) : splitCsv(line);
    while (std::getline(f, line)) {
        if (line.empty() || line == "\r") continue;
        auto c = sep == '\t' ? splitTab(line) : splitCsv(line);
        Row m; for (size_t i = 0; i < hdr.size() && i < c.size(); ++i) m[hdr[i]] = c[i]; rows.push_back(m);
    }
    return rows;
}
static long long toLL(const std::string& s) { return s.empty() ? -1 : std::atoll(s.c_str()); }
static size_t expectedRaw(uint32_t W, uint32_t H) { return (size_t)(2ull * W * H + 2ull * ((W + 1u) / 2u) * ((H + 1u) / 2u)); }
static std::string subsetOf(const std::string& g) { if (g == "old45") return "old45"; if (g == "new_sysui_fresh") return "supplement13"; return "main61"; }

struct Side { long long n = 0, byteExact = 0, decodeOk = 0, csvMatch = 0, flagOk = 0; };

int main(int argc, char** argv) {
    const std::string root = argc > 1 ? argv[1] : ".";
    auto rateRows = loadTable(root + "/bin/qoi-next-research/review-rate10/rate.csv", ',');
    auto alphaRows = loadTable(root + "/research/qoi-next/alpha9/items_alpha9.tsv", '\t');
    std::map<std::string,std::string> alphaRaw; for (const auto& r : alphaRows) alphaRaw[r.at("id")] = r.at("yuva420p");
    std::map<std::string,Row> oldMap, newMap;
    for (const auto& r : loadTable(root + "/research/qoi-next/container10/results/comparison.csv", ',')) oldMap[r.at("item")] = r;
    for (const auto& r : loadTable(root + "/research/qoi-next/round10-newdata/results/formal_qnc2_comparison.csv", ',')) newMap[r.at("id")] = r;
    const std::string legacy = root + "/bin/qoi-next-research/build-yuva11/legacy";
    std::ostringstream csv;
    csv << "item,subset,round10_rowrun_bytes,old_rowrun_bytes,round10_rowrun_payload_bits,old_rowrun_payload_bits,old_rowrun_byte_exact_vs_new_reencode,new_decode_old_rowrun_ok,old_rowrun_csv_match,round10_base_bytes,old_base_bytes,round10_base_payload_bits,old_base_payload_bits,old_base_byte_exact_vs_new_reencode,new_decode_old_base_ok,old_base_csv_match\n";
    Side rr, base; long long items = 0;
    for (const auto& r : rateRows) {
        const std::string id = r.at("item"), group = r.at("group");
        const uint32_t W = (uint32_t)std::strtoul(r.at("w").c_str(), nullptr, 10), H = (uint32_t)std::strtoul(r.at("h").c_str(), nullptr, 10);
        std::string rawPath = group == "old45" ? root + "/" + alphaRaw.at(id) : root + "/bin/qoi-next-research/build-round10-newdata/raw/" + id + "/yuva420p.raw";
        auto raw = readFile(rawPath);
        if (raw.size() != expectedRaw(W, H)) { std::fprintf(stderr, "raw size mismatch %s\n", id.c_str()); return 1; }
        auto oldRR = readFile(legacy + "/streams_rowrun/" + id + ".qnc2");
        auto oldBase = readFile(legacy + "/streams_base/" + id + ".qnc2");
        if (oldRR.empty() || oldBase.empty()) { std::fprintf(stderr, "missing old stream for %s\n", id.c_str()); return 1; }
        long long expRR = -1, expRRbits = -1, expBB = -1, expBBbits = -1;
        if (group == "old45") {
            const auto& m = oldMap.at(id); expRR = toLL(m.at("qnc2_rowrun_bytes")); expRRbits = toLL(m.at("rowrun_payload_bits"));
            expBB = toLL(m.at("qnc2_base_bytes")); expBBbits = toLL(m.at("base_payload_bits"));
        } else {
            const auto& m = newMap.at(id); expRR = toLL(m.at("qnc2_yuvar_bytes")); expRRbits = toLL(m.at("qnc2_yuvar_payload_bits"));
            expBB = toLL(m.at("qnc2_yuva_base_bytes")); expBBbits = toLL(m.at("qnc2_yuva_base_payload_bits"));
        }
        std::vector<uint8_t> newRR, newBase; Stats sr, sb;
        MemoryRowSource sr0(raw.data(), raw.size()); Status esr = encodeYuva(sr0, W, H, 1, newRR, &sr);
        MemoryRowSource sb0(raw.data(), raw.size()); Status esb = encodeYuva(sb0, W, H, 0, newBase, &sb);
        const bool rrExact = esr == OK && newRR == oldRR;
        const bool baseExact = esb == OK && newBase == oldBase;
        std::vector<uint8_t> decRR(expectedRaw(W, H), 0), decBase(expectedRaw(W, H), 0); size_t lr = 0, lb = 0;
        Status dr = decode(oldRR.data(), oldRR.size(), decRR.data(), decRR.size(), &lr);
        Status db = decode(oldBase.data(), oldBase.size(), decBase.data(), decBase.size(), &lb);
        const bool rrDec = dr == OK && lr == raw.size() && decRR == raw;
        const bool baseDec = db == OK && lb == raw.size() && decBase == raw;
        const bool rrCsv = (long long)oldRR.size() == expRR && (esr == OK) && (long long)sr.payload_bits == expRRbits;
        const bool baseCsv = (long long)oldBase.size() == expBB && (esb == OK) && (long long)sb.payload_bits == expBBbits;
        const bool rrFlag = oldRR.size() > 4 && oldRR[4] == kFlagsRowRun;
        const bool baseFlag = oldBase.size() > 4 && oldBase[4] == kFlagsYuva10;
        rr.n++; rr.byteExact += rrExact; rr.decodeOk += rrDec; rr.csvMatch += rrCsv; rr.flagOk += rrFlag;
        base.n++; base.byteExact += baseExact; base.decodeOk += baseDec; base.csvMatch += baseCsv; base.flagOk += baseFlag;
        ++items;
        csv << id << ',' << subsetOf(group) << ',' << expRR << ',' << oldRR.size() << ',' << expRRbits << ',' << sr.payload_bits << ',' << (rrExact?1:0) << ',' << (rrDec?1:0) << ',' << (rrCsv?1:0) << ','
            << expBB << ',' << oldBase.size() << ',' << expBBbits << ',' << sb.payload_bits << ',' << (baseExact?1:0) << ',' << (baseDec?1:0) << ',' << (baseCsv?1:0) << '\n';
    }
    std::ostringstream js;
    const bool ok = items == 119 && rr.byteExact == 119 && rr.decodeOk == 119 && rr.csvMatch == 119 && rr.flagOk == 119 && base.byteExact == 119 && base.decodeOk == 119 && base.csvMatch == 119 && base.flagOk == 119;
    js << "{\n  \"items\": " << items << ",\n  \"pass\": " << (ok ? "true" : "false") << ",\n";
    js << "  \"legacy_source\": \"research/qoi-next/container10 (read-only) compiled into ignored build-yuva11/legacy/qnc2_tool_old\",\n";
    js << "  \"rowrun_0x0D\": {\"old_actual_streams\": " << rr.n << ", \"new_encoder_bit_exact\": " << rr.byteExact << ", \"new_decoder_roundtrip_ok\": " << rr.decodeOk << ", \"matches_round10_actual_csv_bytes_bits\": " << rr.csvMatch << ", \"flag_0x0D_ok\": " << rr.flagOk << "},\n";
    js << "  \"base_0x05\": {\"old_actual_streams\": " << base.n << ", \"new_encoder_bit_exact\": " << base.byteExact << ", \"new_decoder_roundtrip_ok\": " << base.decodeOk << ", \"matches_round10_actual_csv_bytes_bits\": " << base.csvMatch << ", \"flag_0x05_ok\": " << base.flagOk << "}\n}\n";
    if (!writeText(root + "/research/qoi-next/yuva11/results/legacy_regression.csv", csv.str())) { std::fprintf(stderr, "cannot write legacy csv\n"); return 1; }
    if (!writeText(root + "/research/qoi-next/yuva11/results/legacy_summary.json", js.str())) { std::fprintf(stderr, "cannot write legacy summary\n"); return 1; }
    std::printf("legacy items=%lld rowrun: exact=%lld decode=%lld csv=%lld flag=%lld; base: exact=%lld decode=%lld csv=%lld flag=%lld; pass=%d\n",
                items, rr.byteExact, rr.decodeOk, rr.csvMatch, rr.flagOk, base.byteExact, base.decodeOk, base.csvMatch, base.flagOk, ok?1:0);
    return ok ? 0 : 1;
}
