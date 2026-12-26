#include "qnc2.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <vector>
#include <string>
#include <iterator>
using namespace qnc2;
static std::vector<uint8_t> rd(const char* p){ std::ifstream f(p,std::ios::binary); return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)),{}); }
static bool wr(const char* p,const std::vector<uint8_t>& v){ std::ofstream f(p,std::ios::binary); if(!f) return false; f.write((const char*)v.data(),(std::streamsize)v.size()); return (bool)f; }
static void usage(){ std::fprintf(stderr,"usage: qnc2_tool encode --mode rowrun|base --w W --h H --raw R --stream S [--stats]\n       qnc2_tool decode --stream S --out R [--chunk N]\n       qnc2_tool verify --mode rowrun|base --w W --h H --raw R\n"); }
int main(int argc,char**argv){
    if(argc<2){usage();return 2;} std::string cmd=argv[1];
    auto arg=[&](const char* name)->const char*{ for(int i=2;i+1<argc;i++) if(std::strcmp(argv[i],name)==0) return argv[i+1]; return nullptr; };
    bool stats=false; for(int i=2;i<argc;i++) if(std::strcmp(argv[i],"--stats")==0) stats=true;
    const char* mode=arg("--mode"); bool rowRun = mode && std::strcmp(mode,"rowrun")==0;
    if(cmd=="encode"||cmd=="verify"){
        const char* wp=arg("--w"),*hp=arg("--h"),*rp=arg("--raw"),*sp=arg("--stream");
        if(!wp||!hp||!rp||!mode){usage();return 2;}
        uint32_t W=(uint32_t)std::atoi(wp),H=(uint32_t)std::atoi(hp); auto raw=rd(rp);
        std::vector<uint8_t> out; MemoryRowSource src(raw.data(),raw.size()); Stats st;
        Status es=encodeYuva(src,W,H,rowRun,out,&st);
        if(stats) std::printf("status=%s bytes=%zu header=%u payload_bits=%llu payload_bytes=%llu pad=%llu raw_bytes=%zu read_calls=%llu read_bytes=%llu coded_rows=%u const_rows=%u repeat_rows=%u const_runs=%u repeat_runs=%u\n",
            status_name(es),out.size(),st.header_bytes,(unsigned long long)st.payload_bits,(unsigned long long)st.payload_bytes,(unsigned long long)st.pad_bits,raw.size(),(unsigned long long)src.calls,(unsigned long long)src.bytes,st.coded_rows,st.const_rows,st.repeat_rows,st.const_runs,st.repeat_runs);
        if(es!=OK){std::fprintf(stderr,"encode: %s\n",status_name(es));return 1;}
        if(cmd=="encode"){ if(!sp||!wr(sp,out)){std::fprintf(stderr,"write failed\n");return 1;} return 0; }
        std::vector<uint8_t> dec(raw.size()+1); size_t rl=0; Status ds=decode(out.data(),out.size(),dec.data(),dec.size(),&rl);
        bool eq=ds==OK && rl==raw.size() && std::memcmp(dec.data(),raw.data(),raw.size())==0;
        std::printf("verify mode=%s status=%s equal=%d bytes=%zu\n",rowRun?"rowrun":"base",status_name(ds),eq?1:0,out.size());
        return eq?0:1;
    }
    if(cmd=="decode"){
        const char* sp=arg("--stream"),*op=arg("--out"),*cp=arg("--chunk");
        if(!sp||!op){usage();return 2;} auto s=rd(sp); Header h; Status hs=parseHeader(s.data(),s.size(),&h);
        if(hs!=OK){std::fprintf(stderr,"parseHeader: %s\n",status_name(hs));return 1;}
        std::vector<uint8_t> out((size_t)h.raw_bytes,0xAB);
        if(cp){ size_t ck=(size_t)std::strtoull(cp,nullptr,10); StreamDecoder dec(out.data(),out.size()); Status fs=NEED_MORE;
            for(size_t off=0;off<s.size()&&fs==NEED_MORE;off+=ck){ size_t n=s.size()-off<ck?s.size()-off:ck; fs=dec.feed(s.data()+off,n); }
            if(fs==NEED_MORE) fs=dec.finish();
            if(fs==OK && !dec.committed()) { std::fprintf(stderr,"finish did not commit\n"); return 1; }
            if(fs!=OK){std::fprintf(stderr,"decode: %s\n",status_name(fs));return 1;} }
        else { size_t rl=0; Status ds=decode(s.data(),s.size(),out.data(),out.size(),&rl); if(ds!=OK){std::fprintf(stderr,"decode: %s\n",status_name(ds));return 1;} out.resize(rl); }
        if(!wr(op,out)){std::fprintf(stderr,"write failed\n");return 1;} std::printf("decoded layoutflags=0x%02X %ux%u raw=%llu\n",h.layoutflags,h.width,h.height,(unsigned long long)h.raw_bytes); return 0;
    }
    usage(); return 2;
}
