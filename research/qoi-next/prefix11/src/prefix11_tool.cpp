// prefix11_tool: selftest, boundary, and real-stream byte-exact matrices.
#include "prefix11_codec.hpp"
#include "yuv9_codec.hpp"
#include "yuva10_buffers.hpp"
#include "qn_yuva11.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace fs = std::filesystem;
using std::size_t; using std::string; using std::vector; using std::uint8_t; using std::uint32_t; using std::uint64_t;

// ---- CSV helpers -----------------------------------------------------------
struct CsvTable { vector<string> head; vector<vector<string>> rows; std::unordered_map<string,int> col; };
static string stripCR(string s){ while(!s.empty() && (s.back()=='\r'||s.back()=='\n')) s.pop_back(); return s; }
static vector<string> splitLine(const string& s, char delim){
    vector<string> out; string cur; bool q=false;
    for(char c:s){ if(c=='"'){q=!q;continue;} if(c==delim && !q){out.push_back(cur);cur.clear();} else cur.push_back(c); }
    out.push_back(cur); return out;
}
static CsvTable readTable(const fs::path& p, char delim=','){
    std::ifstream in(p); if(!in) throw std::runtime_error("cannot open "+p.string());
    CsvTable t; string line; if(!std::getline(in,line)) return t;
    t.head=splitLine(stripCR(line),delim); for(size_t i=0;i<t.head.size();++i) t.col[t.head[i]]=(int)i;
    while(std::getline(in,line)){ string s=stripCR(line); if(s.empty()) continue; t.rows.push_back(splitLine(s,delim)); }
    return t;
}
static const string& cell(const CsvTable& t,const vector<string>& r,const string& name){
    auto it=t.col.find(name); if(it==t.col.end()||it->second>=(int)r.size()) throw std::runtime_error("missing column "+name);
    return r[(size_t)it->second];
}
static string csvField(const string& s){
    if(s.find_first_of(",\"\n")==string::npos) return s;
    string o="\""; for(char c:s){ if(c=='"') o+="\"\""; else o+=c; } o+="\""; return o;
}
static void writeCsv(const fs::path& p,const vector<string>& head,const vector<vector<string>>& rows){
    if(!p.parent_path().empty()) fs::create_directories(p.parent_path());
    std::ofstream o(p,std::ios::binary); if(!o) throw std::runtime_error("cannot write "+p.string());
    for(size_t i=0;i<head.size();++i) o<<(i?",":"")<<csvField(head[i]); o<<"\n";
    for(const auto& r:rows){ for(size_t i=0;i<head.size();++i) o<<(i?",":"")<<csvField(i<r.size()?r[i]:string()); o<<"\n"; }
}
static vector<uint8_t> readBytes(const fs::path& p){
    std::ifstream in(p,std::ios::binary|std::ios::ate); if(!in) throw std::runtime_error("cannot read "+p.string());
    auto n=in.tellg(); if(n<0) throw std::runtime_error("tellg"); vector<uint8_t> v((size_t)n); in.seekg(0);
    if(n>0 && !in.read((char*)v.data(),n)) throw std::runtime_error("read "+p.string()); return v;
}
static void writeBytes(const fs::path& p,const vector<uint8_t>& v){
    fs::create_directories(p.parent_path()); std::ofstream o(p,std::ios::binary); if(!o) throw std::runtime_error("cannot write "+p.string());
    if(!v.empty()) o.write((const char*)v.data(),(std::streamsize)v.size());
}

struct Args { vector<string> pos; std::unordered_map<string,vector<string>> opts; };
static Args parseArgs(int argc,char** argv){
    Args a;
    for(int i=1;i<argc;++i){ string s=argv[i];
        if(s.rfind("--",0)==0){ string k=s.substr(2); string v;
            if(i+1<argc && string(argv[i+1]).rfind("--",0)!=0) v=argv[++i]; else v="1";
            a.opts[k].push_back(v);
        } else a.pos.push_back(s);
    }
    return a;
}
static string opt1(const Args& a,const string& k,const string& def=""){
    auto it=a.opts.find(k); if(it==a.opts.end()||it->second.empty()) return def; return it->second[0];
}
static vector<string> optAll(const Args& a,const string& k){ auto it=a.opts.find(k); if(it==a.opts.end()) return {}; return it->second; }
static vector<string> splitComma(const string& s){
    vector<string> out; string cur; for(char c:s){ if(c==','){ if(!cur.empty()) out.push_back(cur); cur.clear(); } else cur.push_back(c); }
    if(!cur.empty()) out.push_back(cur); return out;
}

// ---- sinks / references ----------------------------------------------------
struct VecSink : mem10::ByteSink {
    vector<uint8_t> d;
    void write(const uint8_t* p,size_t n) override { d.insert(d.end(),p,p+n); }
};
struct YuvVecSink : yuv9::ByteSink {
    vector<uint8_t> d;
    void write(const uint8_t* p,size_t n) override { d.insert(d.end(),p,p+n); }
};
struct RawSrc9 : yuv9::RowSource {
    const uint8_t* p; size_t total,pos=0;
    RawSrc9(const uint8_t* q,size_t n):p(q),total(n){}
    void read(uint8_t* dst,size_t len) override { if(pos+len>total) throw std::runtime_error("RawSrc9 short"); std::memcpy(dst,p+pos,len); pos+=len; }
};

static uint64_t rawBytesOf(bool alpha,uint32_t w,uint32_t h){
    const uint64_t cw=((uint64_t)w+1u)/2u, ch=((uint64_t)h+1u)/2u;
    return alpha ? 2ull*w*h + 2ull*cw*ch : (uint64_t)w*h + 2ull*cw*ch;
}
static bool profileAlpha(prefix11::Profile p){ return p!=prefix11::Profile::Yuv9Flags7; }

static vector<uint8_t> encodeRefYuv9(const vector<uint8_t>& raw,uint32_t w,uint32_t h){
    YuvVecSink s; s.d.reserve(raw.size()*2u+4096u); RawSrc9 src(raw.data(),raw.size());
    yuv9::encodeI420(w,h,7,src,s);
    if(src.pos!=raw.size()) throw std::runtime_error("yuv9 ref read mismatch");
    return std::move(s.d);
}
static vector<uint8_t> encodeRefFlags7Yuva(const vector<uint8_t>& raw,uint32_t w,uint32_t h){
    vector<uint8_t> out; const int st=qna9v2::encode_yuva10_buffer(raw.data(),raw.size(),w,h,out,nullptr);
    if(st!=0) throw std::runtime_error("qna9v2 reference encode status "+std::to_string(st));
    return out;
}
static vector<uint8_t> encodeRefQnc2(const vector<uint8_t>& raw,uint32_t w,uint32_t h,int syntax){
    qnc2::MemoryRowSource src(raw.data(),raw.size());
    vector<uint8_t> out; const int st=(int)qnc2::encodeYuva(src,w,h,syntax,out,nullptr);
    if(st!=0) throw std::runtime_error("qnc2 reference encode status "+std::to_string(st));
    if(src.off!=raw.size()) throw std::runtime_error("qnc2 ref read mismatch");
    return out;
}
static vector<uint8_t> referenceFor(prefix11::Profile p,const vector<uint8_t>& raw,uint32_t w,uint32_t h){
    switch(p){
    case prefix11::Profile::Yuv9Flags7: return encodeRefYuv9(raw,w,h);
    case prefix11::Profile::Yuva10Flags7: return encodeRefFlags7Yuva(raw,w,h);
    case prefix11::Profile::Qnc2Base: return encodeRefQnc2(raw,w,h,0);
    case prefix11::Profile::Qnc2RowRun: return encodeRefQnc2(raw,w,h,1);
    default: return encodeRefQnc2(raw,w,h,2);
    }
}

// ---- fixture + run ---------------------------------------------------------
struct Fixture {
    vector<uint8_t> history, stage, outbuf;
    Fixture():history(65536),stage(4608),outbuf(65536){}
};
struct RunResult { vector<uint8_t> stream; prefix11::Stats st; };
static RunResult runEncode(prefix11::Profile p,bool staged,const vector<uint8_t>& raw,uint32_t w,uint32_t h,Fixture& fx){
    prefix11::Workspace ws{fx.history.data(),fx.history.size(),fx.stage.data(),fx.stage.size(),fx.outbuf.data(),fx.outbuf.size()};
    VecSink sink; sink.d.reserve(raw.size()/2u+1024u);
    prefix11::DeferredRowEncoder enc; enc.begin(p,w,h,sink,ws,staged);
    const int planes=profileAlpha(p)?4:3; const uint32_t cw=(w+1u)/2u, ch=(h+1u)/2u; uint64_t off=0;
    for(int c=0;c<planes;++c){
        const uint32_t pw=(c==1||c==2)?cw:w, ph=(c==1||c==2)?ch:h;
        for(uint32_t y=0;y<ph;++y) enc.push_row(raw.data()+off+(size_t)y*pw,pw);
        off+=(uint64_t)pw*ph;
    }
    enc.finish();
    RunResult rr; rr.stream=std::move(sink.d); rr.st=enc.stats(); return rr;
}
static bool decodeCheck(prefix11::Profile p,const vector<uint8_t>& stream,const vector<uint8_t>& raw){
    vector<uint8_t> out(raw.size());
    if(p==prefix11::Profile::Yuv9Flags7){
        try { auto di=mem10::decodeWhole(stream.data(),stream.size(),out.data(),out.size()); (void)di; }
        catch(...) { return false; }
    } else if(p==prefix11::Profile::Yuva10Flags7){
        try { auto di=mem10::decodeWhole(stream.data(),stream.size(),out.data(),out.size()); (void)di; }
        catch(...) { return false; }
    } else {
        size_t rl=0;
        if(qnc2::decode(stream.data(),stream.size(),out.data(),out.size(),&rl)!=qnc2::OK) return false;
        if(rl!=raw.size()) return false;
    }
    return out==raw;
}

static const vector<string> kRowHead={
 "id","set","profile","variant","w","h","pattern","raw_bytes","ref_bytes","bytes_equal","decode_eq",
 "rows","coded_rows","copied_rows","const_rows","repeat_rows","const_run_tokens","repeat_run_tokens","row_flag_bits",
 "external_reads","hist_compare","hist_replay","hist_above","hist_total","hist_stores",
 "stage_bits_peak","stage_bytes_peak","group_bytes_peak","held_peak","stage_data_peak","stage_capacity","payload_bits","all_ok"
};
static vector<string> rowOf(const string& id,const string& set,prefix11::Profile p,bool staged,uint32_t w,uint32_t h,
                            const string& pattern,uint64_t rawBytes,const vector<uint8_t>& ref,const RunResult& rr,bool decEq){
    const auto& s=rr.st;
    bool bytesEq=(rr.stream==ref);
    bool ok=bytesEq && decEq && s.externalReads==rawBytes;
    return {id,set,prefix11::profileName(p),staged?"stage":"hist",std::to_string(w),std::to_string(h),pattern,
        std::to_string(rawBytes),std::to_string(ref.size()),std::to_string((int)bytesEq),std::to_string((int)decEq),
        std::to_string(s.rows),std::to_string(s.codedRows),std::to_string(s.copiedRows),std::to_string(s.constRows),
        std::to_string(s.repeatRunRows),std::to_string(s.constRunTokens),std::to_string(s.repeatRunTokens),std::to_string(s.rowFlagBits),
        std::to_string(s.externalReads),std::to_string(s.histCompareLoads),std::to_string(s.histReplayLoads),
        std::to_string(s.histAboveLoads),std::to_string(s.histLoadsTotal()),std::to_string(s.histStores),
        std::to_string(s.stageBitsPeak),std::to_string(s.stageBytesPeak),std::to_string(s.groupBytesPeak),
        std::to_string(s.heldSamplePeak),std::to_string(s.stageDataPeak),std::to_string(s.stageCapacity),
        std::to_string(s.payloadBits),std::to_string((int)ok)};
}

// ---- synthetic patterns ----------------------------------------------------
enum PatId {
    P_MIXED=0,P_EQ_ALT=1,P_DIFF_FIRST=2,P_DIFF_SECOND=3,P_DIFF_MID=4,P_DIFF_LAST=5,P_ALL_DIFF=6,
    P_FLAT0=7,P_FLAT255=8,P_CONST_SAME=9,P_CONST_DIFF=10,P_ALMOST_CONST_REPEAT=11,P_CONST_TAIL_ALT=12,
    P_ROWRUN_MIX=13,P_MAXRESID=14
};
static const char* patName(int p){
    switch(p){
    case P_MIXED: return "mixed"; case P_EQ_ALT: return "eq_alt"; case P_DIFF_FIRST: return "diff_first";
    case P_DIFF_SECOND: return "diff_second"; case P_DIFF_MID: return "diff_mid"; case P_DIFF_LAST: return "diff_last";
    case P_ALL_DIFF: return "all_diff"; case P_FLAT0: return "flat0"; case P_FLAT255: return "flat255";
    case P_CONST_SAME: return "const_same"; case P_CONST_DIFF: return "const_diff";
    case P_ALMOST_CONST_REPEAT: return "almost_const_repeat"; case P_CONST_TAIL_ALT: return "const_tail_alternate";
    case P_ROWRUN_MIX: return "rowrun_mix"; default: return "maxresid";
    }
}
static uint8_t row0Val(uint32_t x,uint32_t c){
    return (uint8_t)((x*37u + (x>>4)*11u + c*53u + 7u) & 0xFFu);
}
static vector<uint8_t> makeSynthetic(prefix11::Profile p,uint32_t w,uint32_t h,int pat){
    const int planes=profileAlpha(p)?4:3; const uint32_t cw=(w+1u)/2u, ch=(h+1u)/2u;
    vector<uint8_t> raw((size_t)rawBytesOf(profileAlpha(p),w,h),0);
    uint64_t off=0;
    for(int c=0;c<planes;++c){
        const uint32_t pw=(c==1||c==2)?cw:w, ph=(c==1||c==2)?ch:h;
        for(uint32_t y=0;y<ph;++y) for(uint32_t x=0;x<pw;++x){
            uint8_t v=0; const uint32_t idx=y*pw+x;
            if(pat==P_MIXED) v=(uint8_t)((x*73u + y*151u + (uint32_t)c*17u + ((x>>3)*29u) + ((y>>2)*11u)) & 0xFFu);
            else if(pat==P_EQ_ALT) v=row0Val(x,(uint32_t)c);
            else if(pat==P_DIFF_FIRST) { v=row0Val(x,(uint32_t)c); if(y>0 && x==0) v^=0x5Au; }
            else if(pat==P_DIFF_SECOND) { v=row0Val(x,(uint32_t)c); if(y>0 && x==(pw>1?1u:0u)) v^=0x5Au; }
            else if(pat==P_DIFF_MID) { v=row0Val(x,(uint32_t)c); if(y>0 && x==pw/2u) v^=0x5Au; }
            else if(pat==P_DIFF_LAST) { v=row0Val(x,(uint32_t)c); if(y>0 && x==pw-1u) v^=0x5Au; }
            else if(pat==P_ALL_DIFF) { v=row0Val(x,(uint32_t)c); if(y>0) v^=(uint8_t)((y&1u)?0x5Au:0xA5u); }
            else if(pat==P_FLAT0) v=0;
            else if(pat==P_FLAT255) v=255;
            else if(pat==P_CONST_SAME) v=(uint8_t)((c*37u+11u)&0xFFu);
            else if(pat==P_CONST_DIFF) v=(uint8_t)((y*17u + c*41u + 3u)&0xFFu);
            else if(pat==P_ALMOST_CONST_REPEAT) {
                const uint8_t cv=(uint8_t)((0x5Au + c*13u)&0xFFu);
                v=(x==pw-1u)?(uint8_t)(cv^0xA5u):cv;
            } else if(pat==P_CONST_TAIL_ALT) {
                const uint8_t cv=(y&1u)?0x3Cu:0xC3u;
                v=(x==pw-1u)?(uint8_t)((y&2u)?0x0Fu:0xF0u):cv;
            } else if(pat==P_ROWRUN_MIX) {
                const uint32_t k=y%8u;
                if(k==0||k==1||k==6||k==7) v=row0Val(x,(uint32_t)c);
                else if(k==2) v=(uint8_t)(row0Val(x,(uint32_t)c)^0x5Au);
                else if(k==3||k==4) v=(uint8_t)((0x40u+c*7u)&0xFFu);
                else v=(uint8_t)(((0x40u+c*7u)&0xFFu)^0x7Fu);
            } else { v=(idx&1u)?128u:0u; }
            raw[(size_t)off+idx]=v;
        }
        off+=(uint64_t)pw*ph;
    }
    return raw;
}

// ---- selftest --------------------------------------------------------------
template <class F> static string expectCode(F&& fn){
    try { fn(); return "no_exception"; }
    catch(const mem10::CodecError& e){ return e.code; }
    catch(const std::exception& e){ return string("std::exception:")+e.what(); }
}
static int cmdSelftest(const Args& a){
    vector<vector<string>> rows;
    Fixture fx;
    // (1) small reference equivalence across all profiles/variants
    for(auto p : {prefix11::Profile::Yuv9Flags7,prefix11::Profile::Yuva10Flags7,prefix11::Profile::Qnc2Base,prefix11::Profile::Qnc2RowRun,prefix11::Profile::Qnc2Gap8}){
        for(uint32_t w : {1u,2u,15u,16u,17u,37u,255u}){
            for(uint32_t h : {1u,2u,3u,5u}){
                for(int pat : {P_MIXED,P_EQ_ALT,P_DIFF_LAST,P_ALL_DIFF,P_CONST_DIFF,P_ROWRUN_MIX,P_ALMOST_CONST_REPEAT}){
                    auto raw=makeSynthetic(p,w,h,pat); auto ref=referenceFor(p,raw,w,h);
                    for(bool staged:{false,true}){
                        auto rr=runEncode(p,staged,raw,w,h,fx);
                        bool deq=decodeCheck(p,rr.stream,raw);
                        auto row=rowOf("small", "selftest", p, staged, w,h,patName(pat),raw.size(),ref,rr,deq);
                        rows.push_back(row);
                    }
                }
            }
        }
    }
    // (2) w=65536 adversarial patterns (all relevant profiles, both variants)
    for(auto p : {prefix11::Profile::Yuv9Flags7,prefix11::Profile::Yuva10Flags7,prefix11::Profile::Qnc2RowRun,prefix11::Profile::Qnc2Gap8}){
        for(int pat : {P_EQ_ALT,P_DIFF_FIRST,P_DIFF_SECOND,P_DIFF_MID,P_DIFF_LAST,P_ALL_DIFF,P_CONST_DIFF,P_CONST_TAIL_ALT,P_ALMOST_CONST_REPEAT}){
            const uint32_t w=65536u,h=2u;
            auto raw=makeSynthetic(p,w,h,pat); auto ref=referenceFor(p,raw,w,h);
            for(bool staged:{false,true}){
                auto rr=runEncode(p,staged,raw,w,h,fx);
                bool deq=decodeCheck(p,rr.stream,raw);
                rows.push_back(rowOf("w65536", "selftest", p, staged, w,h,patName(pat),raw.size(),ref,rr,deq));
            }
        }
    }
    // (3) tall narrow boundaries: gamma(<=65536) counts and constant runs
    for(auto p : {prefix11::Profile::Qnc2RowRun,prefix11::Profile::Qnc2Gap8}){
        for(auto wh : vector<std::pair<uint32_t,uint32_t>>{{1,65536},{2,65536},{256,256}}){
            const uint32_t w=wh.first,h=wh.second;
            for(int pat : {P_FLAT255,P_CONST_SAME,P_EQ_ALT}){
                auto raw=makeSynthetic(p,w,h,pat); auto ref=referenceFor(p,raw,w,h);
                for(bool staged:{false,true}){
                    auto rr=runEncode(p,staged,raw,w,h,fx);
                    bool deq=decodeCheck(p,rr.stream,raw);
                    rows.push_back(rowOf("tall", "selftest", p, staged, w,h,patName(pat),raw.size(),ref,rr,deq));
                }
            }
        }
    }
    // (4) negative / capacity checks
    // Negative / capacity rows are emitted with exactly kRowHead.size() columns.
    {
        auto addNegRow=[&](const string& name,const string& got,const string& expected){
            bool ok=(got==expected);
            vector<string> r(kRowHead.size(),"");
            r[0]=name; r[1]="negative"; r[2]="CAPACITY"; r[6]=got+" expected="+expected;
            r[kRowHead.size()-1]=std::to_string((int)ok);
            rows.push_back(r);
        };
        auto smallRaw=makeSynthetic(prefix11::Profile::Yuva10Flags7,37,3,P_MIXED);
        auto smallRef=referenceFor(prefix11::Profile::Yuva10Flags7,smallRaw,37,3);
        {
            vector<uint8_t> h(65536),st(4608),ob(65536),hist2(100);
            VecSink sink; prefix11::Workspace ws{h.data(),36,st.data(),st.size(),ob.data(),ob.size()};
            auto got=expectCode([&]{ prefix11::DeferredRowEncoder e; e.begin(prefix11::Profile::Yuva10Flags7,37,3,sink,ws,true); });
            addNegRow("history_too_small",got,"history_capacity");
        }
        {
            vector<uint8_t> h(65536),st(4607),ob(65536);
            VecSink sink; prefix11::Workspace ws{h.data(),h.size(),st.data(),st.size(),ob.data(),ob.size()};
            auto got=expectCode([&]{ prefix11::DeferredRowEncoder e; e.begin(prefix11::Profile::Yuva10Flags7,37,3,sink,ws,true); });
            addNegRow("prefix_stage_one_byte_short",got,"prefix_stage_capacity");
        }
        {
            vector<uint8_t> h(65536),st(4608);
            VecSink sink; prefix11::Workspace ws{h.data(),h.size(),st.data(),st.size(),nullptr,16};
            auto got=expectCode([&]{ prefix11::DeferredRowEncoder e; e.begin(prefix11::Profile::Yuva10Flags7,37,3,sink,ws,true); });
            addNegRow("out_stage_null",got,"bad_out_stage");
        }
        {
            vector<uint8_t> h(65536),st(4608),ob(65536);
            VecSink sink; prefix11::Workspace ws{h.data(),h.size(),st.data(),st.size(),ob.data(),ob.size()};
            auto got=expectCode([&]{ prefix11::DeferredRowEncoder e; e.begin(prefix11::Profile::Yuva10Flags7,37,3,sink,ws,true);
                                      e.push_row(smallRaw.data(),36); });
            addNegRow("invalid_row_length",got,"invalid_row_length");
        }
        {
            vector<uint8_t> h(65536),st(4608),ob(65536);
            VecSink sink; prefix11::Workspace ws{h.data(),h.size(),st.data(),st.size(),ob.data(),ob.size()};
            auto got=expectCode([&]{ prefix11::DeferredRowEncoder e; e.begin(prefix11::Profile::Yuva10Flags7,37,3,sink,ws,true); e.finish(); });
            addNegRow("incomplete_finish",got,"incomplete_stream");
        }
        {
            vector<uint8_t> h(65536),st(4608),ob(65536);
            VecSink sink; prefix11::Workspace ws{h.data(),h.size(),st.data(),st.size(),ob.data(),ob.size()};
            auto got=expectCode([&]{ prefix11::DeferredRowEncoder e; e.begin(prefix11::Profile::Yuva10Flags7,65537,3,sink,ws,true); });
            addNegRow("width_over_limit",got,"dimension_limit");
        }
        // signed-external corruption smoke: flip CRC byte must be rejected by decoder helper
        auto corrupt=smallRef; corrupt[corrupt.size()-1]^=1;
        bool decRejected=!decodeCheck(prefix11::Profile::Yuva10Flags7,corrupt,smallRaw);
        addNegRow("crc_flip_rejected",decRejected?"rejected":"accepted","rejected");
    }
    writeCsv(opt1(a,"out"),kRowHead,rows);
    size_t pass=0; for(const auto& r:rows) if(!r.empty() && r.size()>=kRowHead.size() && r[kRowHead.size()-1]=="1") ++pass;
    std::printf("Selftest rows=%zu all_ok=%zu\n",rows.size(),pass);
    return pass==rows.size()?0:1;
}

// ---- boundary --------------------------------------------------------------
static int cmdBoundary(const Args& a){
    const vector<uint32_t> widths={1,2,3,4,7,8,15,16,17,31,32,33,63,64,65,127,128,129,255,256,257,511,512,513,1024,2047,4095,4096,4097,8191,8192,16383,32767,32768,65535,65536};
    const vector<int> basePats={P_MIXED,P_EQ_ALT,P_DIFF_FIRST,P_DIFF_SECOND,P_DIFF_MID,P_DIFF_LAST,P_ALL_DIFF,P_FLAT0,P_FLAT255};
    const vector<int> runPats={P_MIXED,P_EQ_ALT,P_DIFF_FIRST,P_DIFF_LAST,P_ALL_DIFF,P_FLAT0,P_FLAT255,P_CONST_SAME,P_CONST_DIFF,P_ALMOST_CONST_REPEAT,P_CONST_TAIL_ALT,P_ROWRUN_MIX};
    struct Spec{prefix11::Profile p; const vector<int>* pats;};
    vector<Spec> specs={{prefix11::Profile::Yuva10Flags7,&basePats},{prefix11::Profile::Qnc2RowRun,&runPats},{prefix11::Profile::Qnc2Gap8,&runPats}};
    Fixture fx; vector<vector<string>> rows; size_t total=0,passed=0;
    uint64_t maxStage=0,maxStageBits=0,maxGroup=0,maxCombined=0;
    for(const auto& sp:specs){
        for(uint32_t w:widths){
            vector<uint32_t> hs={1,2,3}; if(w<=1024u) hs.push_back(5);
            for(uint32_t h:hs){
                for(int pat:*sp.pats){
                    auto raw=makeSynthetic(sp.p, w,h,pat); auto ref=referenceFor(sp.p,raw,w,h);
                    for(bool staged:{false,true}){
                        ++total;
                        auto rr=runEncode(sp.p,staged,raw,w,h,fx);
                        bool deq=decodeCheck(sp.p,rr.stream,raw);
                        auto row=rowOf("bnd", "boundary", sp.p,staged,w,h,patName(pat),raw.size(),ref,rr,deq);
                        bool ok=row.back()=="1"; if(ok) ++passed;
                        maxStage=std::max(maxStage,rr.st.stageBytesPeak); maxStageBits=std::max(maxStageBits,rr.st.stageBitsPeak);
                        maxGroup=std::max(maxGroup,rr.st.groupBytesPeak); maxCombined=std::max(maxCombined,rr.st.stageDataPeak);
                        rows.push_back(std::move(row));
                    }
                }
            }
        }
        std::printf("boundary profile=%s cumulative rows=%zu passed=%zu\n",prefix11::profileName(sp.p),total,passed);
    }
    writeCsv(opt1(a,"out"),kRowHead,rows);
    std::printf("Boundary rows=%zu all_ok=%zu max_stage_bytes=%llu max_stage_bits=%llu max_group=%llu max_stage_data=%llu\n",
        total,passed,(unsigned long long)maxStage,(unsigned long long)maxStageBits,(unsigned long long)maxGroup,(unsigned long long)maxCombined);
    return total==passed?0:1;
}

// ---- real matrices ---------------------------------------------------------
struct PlaneDesc{uint32_t pw,ph; uint64_t off;};
static vector<PlaneDesc> planesOf(bool alpha,uint32_t w,uint32_t h){
    vector<PlaneDesc> v; const uint32_t cw=(w+1u)/2u, ch=(h+1u)/2u; uint64_t off=0;
    const int n=alpha?4:3;
    for(int c=0;c<n;++c){ uint32_t pw=(c==1||c==2)?cw:w, ph=(c==1||c==2)?ch:h; v.push_back({pw,ph,off}); off+=(uint64_t)pw*ph; }
    return v;
}
static std::unordered_map<string,fs::path> collectRaws(const vector<string>& roots){
    std::unordered_map<string,fs::path> m;
    for(const string& r:roots){ if(r.empty()) continue;
        for(const auto& e:fs::recursive_directory_iterator(r)){ if(!e.is_regular_file()||e.path().extension()!=".raw") continue; m[e.path().stem().string()]=e.path(); }
    }
    return m;
}

static int cmdMatrixYuv9(const Args& a){
    const CsvTable t=readTable(opt1(a,"i420"));
    const auto raws=collectRaws(optAll(a,"raw-root"));
    struct Item{string id; string set; uint32_t w,h; uint64_t exp; fs::path raw;};
    vector<Item> items;
    for(const auto& r:t.rows){
        const string id=cell(t,r,"id"); const uint32_t w=(uint32_t)std::stoul(cell(t,r,"width")), h=(uint32_t)std::stoul(cell(t,r,"height"));
        const uint64_t exp=std::stoull(cell(t,r,"tailTagRow"));
        const string stem=(id.rfind("auto_",0)==0?id.substr(5):id)+"_i420";
        auto it=raws.find(stem); if(it==raws.end()) throw std::runtime_error("missing raw for "+id);
        items.push_back({id,"main306",w,h,exp,it->second});
    }
    const string videoRoot=opt1(a,"video-raw-root");
    if(!opt1(a,"video-items").empty()){
        const CsvTable vi=readTable(opt1(a,"video-items")); const CsvTable vf=readTable(opt1(a,"video-flags"));
        std::unordered_map<string,uint64_t> vexp;
        for(const auto& r:vf.rows) vexp[cell(vf,r,"id")]=std::stoull(cell(vf,r,"encoded_bytes"));
        for(const auto& r:vi.rows){
            const string id=cell(vi,r,"id"); const uint32_t w=(uint32_t)std::stoul(cell(vi,r,"width")), h=(uint32_t)std::stoul(cell(vi,r,"height"));
            auto e=vexp.find(id); if(e==vexp.end()) throw std::runtime_error("missing video expected "+id);
            items.push_back({id,"video14",w,h,e->second,fs::path(videoRoot)/(id+"_i420.raw")});
        }
    }
    Fixture fx; vector<vector<string>> rows;
    const int sc=std::max(1,std::stoi(opt1(a,"shard-count","1"))); const int si=std::stoi(opt1(a,"shard-index","0"));
    const string dump=opt1(a,"dump-dir"); uint64_t sumRaw=0,sumRef=0,sumExp=0,allOk=0,assigned=0;
    for(size_t k=0;k<items.size();++k){
        if((int)(k%(size_t)sc)!=si) continue;
        const Item& it=items[k]; ++assigned;
        const auto raw=readBytes(it.raw);
        if(raw.size()!=rawBytesOf(false,it.w,it.h)) throw std::runtime_error("raw size mismatch "+it.id);
        const auto ref=encodeRefYuv9(raw,it.w,it.h);
        sumRaw+=raw.size(); sumRef+=ref.size(); sumExp+=it.exp;
        bool expMatch=(ref.size()==it.exp);
        vector<uint8_t> firstStream;
        for(bool staged:{false,true}){
            auto rr=runEncode(prefix11::Profile::Yuv9Flags7,staged,raw,it.w,it.h,fx);
            bool deq=decodeCheck(prefix11::Profile::Yuv9Flags7,rr.stream,raw);
            auto row=rowOf(it.id,it.set,prefix11::Profile::Yuv9Flags7,staged,it.w,it.h,"real",raw.size(),ref,rr,deq);
            if(row.back()!="1" || !expMatch) { row.back()="0"; }
            if(row.back()=="1") ++allOk; else std::fprintf(stderr,"FAIL yuv9 %s staged=%d eq=%d exp=%d\n",it.id.c_str(),(int)staged,(int)deq,(int)expMatch);
            if(!staged && !dump.empty()) writeBytes(fs::path(dump)/(it.id+".qny9-flags7"),rr.stream);
            rows.push_back(std::move(row));
        }
        if((assigned%10)==0) std::fprintf(stderr,"yuv9 shard %d/%d assigned=%llu done; last=%s\n",si,sc,(unsigned long long)assigned,it.id.c_str());
    }
    writeCsv(opt1(a,"out"),kRowHead,rows);
    std::printf("YUV9 matrix shard %d/%d items_assigned=%llu all_ok_rows=%llu sum_raw=%llu sum_ref=%llu sum_expected=%llu\n",si,sc,
        (unsigned long long)assigned,(unsigned long long)allOk,(unsigned long long)sumRaw,(unsigned long long)sumRef,(unsigned long long)sumExp);
    return (rows.size()==(size_t)assigned*2 && allOk==assigned*2)?0:1;
}

static int cmdMatrixYuva(const Args& a){
    struct Item{string id; string set; uint32_t w,h; fs::path raw;};
    vector<Item> items;
    const string setSel=opt1(a,"item-set","all");
    if(setSel=="all"||setSel=="old"){
        const CsvTable t=readTable(opt1(a,"items-tsv"),'\t');
        for(const auto& r:t.rows){
            const string id=cell(t,r,"id");
            items.push_back({id,"old45",(uint32_t)std::stoul(cell(t,r,"width")),(uint32_t)std::stoul(cell(t,r,"height")),fs::path(cell(t,r,"yuva420p"))});
        }
    }
    if(setSel=="all"||setSel=="new"){
        const CsvTable t=readTable(opt1(a,"new-items-csv"));
        const fs::path root=opt1(a,"new-raw-root");
        for(const auto& r:t.rows){
            const string id=cell(t,r,"id");
            items.push_back({id,"new74",(uint32_t)std::stoul(cell(t,r,"width")),(uint32_t)std::stoul(cell(t,r,"height")),root/id/"yuva420p.raw"});
        }
    }
    const vector<string> profNames=splitComma(opt1(a,"profiles","flags7,qnc2base,qnc2rowrun,qnc2gap8"));
    Fixture fx; vector<vector<string>> rows;
    const int sc=std::max(1,std::stoi(opt1(a,"shard-count","1"))); const int si=std::stoi(opt1(a,"shard-index","0"));
    const string dump=opt1(a,"dump-dir"); const string actualDir=opt1(a,"actual-gap8-dir");
    uint64_t sumRaw=0,allOk=0,assigned=0,dumpCount=0;
    for(size_t k=0;k<items.size();++k){
        if((int)(k%(size_t)sc)!=si) continue;
        const Item& it=items[k]; ++assigned;
        const auto raw=readBytes(it.raw);
        if(raw.size()!=rawBytesOf(true,it.w,it.h)) throw std::runtime_error("raw size mismatch "+it.id);
        sumRaw+=raw.size();
        // reference lazy cache by profile name
        std::unordered_map<string,vector<uint8_t>> refs;
        auto getRef=[&](prefix11::Profile p,const string& name)->const vector<uint8_t>&{
            auto itr=refs.find(name); if(itr!=refs.end()) return itr->second;
            auto ins=refs.emplace(name,referenceFor(p,raw,it.w,it.h)); return ins.first->second;
        };
        vector<std::pair<int,string>> plist;
        for(const string& pn:profNames){ if(pn=="flags7") plist.push_back({0,"flags7"}); else if(pn=="qnc2base") plist.push_back({1,"qnc2base"}); else if(pn=="qnc2rowrun") plist.push_back({2,"qnc2rowrun"}); else if(pn=="qnc2gap8") plist.push_back({3,"qnc2gap8"}); }
        for(auto [pi,pn]:plist){
            const prefix11::Profile p= pi==0?prefix11::Profile::Yuva10Flags7:(pi==1?prefix11::Profile::Qnc2Base:(pi==2?prefix11::Profile::Qnc2RowRun:prefix11::Profile::Qnc2Gap8));
            const auto& ref=getRef(p,pn);
            for(bool staged:{false,true}){
                auto rr=runEncode(p,staged,raw,it.w,it.h,fx);
                bool deq=decodeCheck(p,rr.stream,raw);
                auto row=rowOf(it.id,it.set,p,staged,it.w,it.h,"real",raw.size(),ref,rr,deq);
                // gap8: also require byte equality with yuva11 actual stream
                if(p==prefix11::Profile::Qnc2Gap8 && !actualDir.empty()){
                    const fs::path ap=fs::path(actualDir)/(it.id+".qnc2");
                    if(fs::exists(ap)){
                        const auto actual=readBytes(ap);
                        bool am=(rr.stream==actual); bool rm=(ref==actual);
                        if(!(am&&rm)){ row.back()="0"; std::fprintf(stderr,"FAIL gap8 actual %s staged=%d actual_match=%d ref_actual=%d\n",it.id.c_str(),(int)staged,(int)am,(int)rm); }
                    } else { row.back()="0"; std::fprintf(stderr,"missing actual gap8 %s\n",ap.string().c_str()); }
                }
                if(row.back()=="1") ++allOk; else std::fprintf(stderr,"FAIL yuva10 %s %s staged=%d eq=%d\n",it.id.c_str(),pn.c_str(),(int)staged,(int)deq);
                if(!staged && !dump.empty()){ writeBytes(fs::path(dump)/pn/(it.id+".qnc2.bin"),rr.stream); ++dumpCount; }
                rows.push_back(std::move(row));
            }
        }
        if((assigned%5)==0) std::fprintf(stderr,"yuva shard %d/%d assigned=%llu done; last=%s\n",si,sc,(unsigned long long)assigned,it.id.c_str());
    }
    writeCsv(opt1(a,"out"),kRowHead,rows);
    std::printf("YUVA matrix shard %d/%d items_assigned=%llu streams_expected=%zu all_ok_rows=%llu sum_raw=%llu dumped=%llu\n",si,sc,
        (unsigned long long)assigned,rows.size(),(unsigned long long)allOk,(unsigned long long)sumRaw,(unsigned long long)dumpCount);
    return (allOk==rows.size() && !rows.empty())?0:1;
}

int main(int argc,char** argv){
    try {
        const Args a=parseArgs(argc,argv);
        if(a.pos.empty()){ std::fprintf(stderr,"usage: prefix11_tool selftest|boundary|matrix-yuv9|matrix-yuva10 [options]\n"); return 2; }
        const string cmd=a.pos[0];
        if(cmd=="selftest") return cmdSelftest(a);
        if(cmd=="boundary") return cmdBoundary(a);
        if(cmd=="matrix-yuv9") return cmdMatrixYuv9(a);
        if(cmd=="matrix-yuva10") return cmdMatrixYuva(a);
        std::fprintf(stderr,"unknown command %s\n",cmd.c_str()); return 2;
    } catch(const std::exception& e){ std::fprintf(stderr,"fatal: %s\n",e.what()); return 1; }
}
