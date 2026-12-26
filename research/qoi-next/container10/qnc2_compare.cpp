#include "qnc2.hpp"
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

static std::vector<uint8_t> readFile(const std::string& p) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return {};
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}
static bool writeText(const std::string& p, const std::string& s) {
    std::ofstream f(p, std::ios::binary); if (!f) return false; f << s; return (bool)f;
}
static std::vector<std::string> splitTab(const std::string& line) {
    std::vector<std::string> v; std::string cur;
    for (char c : line) { if (c == '\t') { v.push_back(cur); cur.clear(); } else if (c != '\r') cur.push_back(c); }
    v.push_back(cur); return v;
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
static bool loadMap(const std::string& path, std::map<std::string, std::map<std::string,std::string>>& rows) {
    std::ifstream f(path); if (!f) return false; std::string line;
    if (!std::getline(f, line)) return false;
    auto hdr = splitCsv(line);
    while (std::getline(f, line)) { if (line.empty()) continue; auto c = splitCsv(line); std::map<std::string,std::string> m; for (size_t i=0;i<hdr.size() && i<c.size();++i) m[hdr[i]] = c[i]; if (m.count("id")) rows[m["id"]] = m; }
    return true;
}
static long long toLL(const std::string& s) { return s.empty() ? -1 : std::atoll(s.c_str()); }

int main(int argc, char** argv) {
    const std::string review = argc > 1 ? argv[1] : "bin/qoi-next-research/build-alpha9/review9.tsv";
    const std::string comp = argc > 2 ? argv[2] : "research/qoi-next/yuva10/results/comparison.csv";
    const std::string v2root = argc > 3 ? argv[3] : "bin/qoi-next-research/build-yuva10/streams";
    const std::string outCsv = argc > 4 ? argv[4] : "research/qoi-next/container10/results/comparison.csv";
    const std::string outTxt = argc > 5 ? argv[5] : "research/qoi-next/container10/results/summary.txt";
    std::map<std::string, std::map<std::string,std::string>> compMap;
    if (!loadMap(comp, compMap)) { std::fprintf(stderr, "cannot read %s\n", comp.c_str()); return 1; }
    std::vector<std::string> header = {"id","set","width","height","qoy4_bytes","qna9v2_bytes","qnc2_base_bytes","qnc2_rowrun_bytes","rowrun_minus_base_bytes","rowrun_minus_v2_bytes","base_minus_v2_bytes","rowrun_vs_qoy4","base_vs_qoy4","base_payload_bit_exact_vs_v2","base_roundtrip","rowrun_roundtrip","header_bytes","base_payload_bits","base_payload_bytes","base_pad_bits","rowrun_payload_bits","rowrun_payload_bytes","rowrun_pad_bits","base_coded_rows","base_repeat_rows","rowrun_coded_rows","rowrun_const_rows","rowrun_repeat_rows","rowrun_const_runs","rowrun_repeat_runs","qna9v2_payload_bits","qna9v2_payload_bytes"};
    std::ostringstream csv; csv << "item"; for (size_t i=1;i<header.size();++i) csv << ',' << header[i]; csv << "\n";
    long long tQoy=0,tV2=0,tBase=0,tRun=0,tDeltaBase=0,tDeltaV2=0;
    int nRowLtBase=0,nRowEqBase=0,nRowGtBase=0,nRowLtQoy=0,nRowEqQoy=0,nRowGtQoy=0,nBaseLtQoy=0,nBaseEqQoy=0,nBaseGtQoy=0,nExact=0,nBaseOK=0,nRunOK=0,n=0;
    std::vector<std::pair<long long,std::string>> deltas; std::vector<std::pair<long long,std::string>> rowSizes;
    std::ifstream rf(review); std::string line; if (!std::getline(rf,line)) return 1; auto hdr=splitTab(line);
    int iId=-1,iSet=-1,iW=-1,iH=-1,iRaw=-1;
    for (size_t i=0;i<hdr.size();++i) { if(hdr[i]=="id") iId=(int)i; if(hdr[i]=="set") iSet=(int)i; if(hdr[i]=="width") iW=(int)i; if(hdr[i]=="height") iH=(int)i; if(hdr[i]=="yuva420p") iRaw=(int)i; }
    if(iId<0||iSet<0||iW<0||iH<0||iRaw<0){ std::fprintf(stderr,"bad tsv header\n"); return 1; }
    while (std::getline(rf, line)) {
        if (line.empty()) continue;
        auto c = splitTab(line);
        if ((int)c.size() <= std::max({iId,iSet,iW,iH,iRaw})) continue;
        const std::string id=c[iId], set=c[iSet]; const uint32_t W=(uint32_t)std::atoi(c[iW].c_str()), H=(uint32_t)std::atoi(c[iH].c_str());
        auto raw=readFile(c[iRaw]); if(raw.empty()){ std::fprintf(stderr,"missing raw %s %s\n",id.c_str(),c[iRaw].c_str()); return 1; }
        const auto& cm = compMap[id]; long long qoy=toLL(cm.count("qoy4_bytes")?cm.at("qoy4_bytes"):""), v2bytes=toLL(cm.count("v2_bytes")?cm.at("v2_bytes"):"");
        std::vector<uint8_t> base, run; Stats bs, rs;
        MemoryRowSource src1(raw.data(),raw.size()); Status s1=encodeYuva(src1,W,H,false,base,&bs);
        MemoryRowSource src2(raw.data(),raw.size()); Status s2=encodeYuva(src2,W,H,true,run,&rs);
        int bok=0,rok=0;
        if(s1==OK){ std::vector<uint8_t> dec(raw.size()+1); size_t rl=0; Status d=decode(base.data(),base.size(),dec.data(),dec.size(),&rl); bok=(d==OK && rl==raw.size() && std::memcmp(dec.data(),raw.data(),raw.size())==0); }
        if(s2==OK){ std::vector<uint8_t> dec(raw.size()+1); size_t rl=0; Status d=decode(run.data(),run.size(),dec.data(),dec.size(),&rl); rok=(d==OK && rl==raw.size() && std::memcmp(dec.data(),raw.data(),raw.size())==0); }
        nBaseOK+=bok; nRunOK+=rok;
        const std::string vp = v2root + "/" + set + "/" + id + ".qna9v2-yuva";
        auto v2 = readFile(vp);
        bool exact = false; long long v2fbits=-1, v2fpbytes=-1;
        if (v2.size() >= 32) {
            v2fpbytes=(long long)v2.size()-32;
            uint64_t bits=0; for(int i=0;i<8;i++) bits |= (uint64_t)v2[v2.size()-12+i] << (8*i); v2fbits=(long long)bits;
            if (v2bytes<0) v2bytes=(long long)v2.size();
            if (v2bytes != (long long)v2.size()) { std::fprintf(stderr,"v2 size mismatch %s csv=%lld file=%zu\n",id.c_str(),v2bytes,v2.size()); return 1; }
            if (s1==OK && v2fpbytes == (long long)(base.size()-bs.header_bytes-4) && std::memcmp(v2.data()+20, base.data()+bs.header_bytes, (size_t)v2fpbytes)==0 && v2fbits==(long long)bs.payload_bits) exact=true;
        }
        if(exact) ++nExact;
        long long bbytes=(long long)base.size(), rbytes=(long long)run.size();
        long long db=rbytes-bbytes, dv=rbytes-v2bytes;
        tQoy+=qoy; tV2+=v2bytes; tBase+=bbytes; tRun+=rbytes; tDeltaBase+=db; tDeltaV2+=dv;
        if(rbytes<bbytes)++nRowLtBase; else if(rbytes==bbytes)++nRowEqBase; else ++nRowGtBase;
        if(rbytes<qoy)++nRowLtQoy; else if(rbytes==qoy)++nRowEqQoy; else ++nRowGtQoy;
        if(bbytes<qoy)++nBaseLtQoy; else if(bbytes==qoy)++nBaseEqQoy; else ++nBaseGtQoy;
        auto cmpstr=[&](long long v){return v<0?"<":(v==0?"=":">");};
        csv << id << ',' << set << ',' << W << ',' << H << ',' << qoy << ',' << v2bytes << ',' << bbytes << ',' << rbytes << ',' << db << ',' << dv << ',' << (bbytes-v2bytes) << ',' << cmpstr(rbytes-qoy) << ',' << cmpstr(bbytes-qoy) << ',' << (exact?1:0) << ',' << bok << ',' << rok << ',' << bs.header_bytes << ',' << bs.payload_bits << ',' << bs.payload_bytes << ',' << bs.pad_bits << ',' << rs.payload_bits << ',' << rs.payload_bytes << ',' << rs.pad_bits << ',' << bs.coded_rows << ',' << bs.repeat_rows << ',' << rs.coded_rows << ',' << rs.const_rows << ',' << rs.repeat_rows << ',' << rs.const_runs << ',' << rs.repeat_runs << ',' << v2fbits << ',' << v2fpbytes << "\n";
        deltas.push_back({db,id}); rowSizes.push_back({rbytes,id}); ++n;
    }
    std::ostringstream txt;
    txt << "items=" << n << "\n";
    txt << "roundtrip_base_ok=" << nBaseOK << "/" << n << " roundtrip_rowrun_ok=" << nRunOK << "/" << n << "\n";
    txt << "base_payload_bit_exact_vs_yuva10=" << nExact << "/" << n << "\n";
    txt << "totals: qoy4=" << tQoy << " qna9v2=" << tV2 << " qnc2_base=" << tBase << " qnc2_rowrun=" << tRun << "\n";
    txt << "rowrun-vs-base bytes: lt=" << nRowLtBase << " eq=" << nRowEqBase << " gt=" << nRowGtBase << " total_delta=" << tDeltaBase << "\n";
    txt << "rowrun-vs-qoy4: lt=" << nRowLtQoy << " eq=" << nRowEqQoy << " gt=" << nRowGtQoy << " total_delta=" << (tRun-tQoy) << "\n";
    txt << "base-vs-qoy4: lt=" << nBaseLtQoy << " eq=" << nBaseEqQoy << " gt=" << nBaseGtQoy << " total_delta=" << (tBase-tQoy) << "\n";
    txt << "rowrun-vs-v2: total_delta=" << tDeltaV2 << "\n";
    std::sort(deltas.begin(),deltas.end());
    txt << "largest rowrun-base increases:\n"; for(size_t i=deltas.size()>8?deltas.size()-8:0;i<deltas.size();++i) txt << "  " << deltas[i].second << " " << deltas[i].first << "\n";
    txt << "largest rowrun-base decreases:\n"; for(size_t i=0;i<deltas.size()&&i<8;++i) txt << "  " << deltas[i].second << " " << deltas[i].first << "\n";
    if(!writeText(outCsv,csv.str())) { std::fprintf(stderr,"cannot write %s\n",outCsv.c_str()); return 1; }
    if(!writeText(outTxt,txt.str())) { std::fprintf(stderr,"cannot write %s\n",outTxt.c_str()); return 1; }
    std::printf("%s", txt.str().c_str());
    return (nBaseOK==n && nRunOK==n && nExact==n) ? 0 : 1;
}
