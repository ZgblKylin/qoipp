#include "qn_yuva11.hpp"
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
static void usage(){ std::fprintf(stderr,"usage: yuva11_tool encode --mode base|rowrun|gap8 --w W --h H --raw R --stream S [--stats]\n       yuva11_tool decode --stream S --out R [--chunk N]\n       yuva11_tool verify --mode base|rowrun|gap8 --w W --h H --raw R [--chunk N]\n"); }
static int syntaxOf(const char* m){ if(!m) return -1; if(!std::strcmp(m,"base")) return 0; if(!std::strcmp(m,"rowrun")) return 1; if(!std::strcmp(m,"gap8")) return 2; return -1; }
int main(int argc,char**argv){
    if(argc<2){usage();return 2;} std::string cmd=argv[1];
    auto arg=[&](const char* name)->const char*{ for(int i=2;i+1<argc;i++) if(std::strcmp(argv[i],name)==0) return argv[i+1]; return nullptr; };
    bool stats=false; for(int i=2;i<argc;i++) if(std::strcmp(argv[i],"--stats")==0) stats=true;
    const char* mode=arg("--mode"); const int syntax=syntaxOf(mode);
    if(cmd=="encode"||cmd=="verify"){
        const char* wp=arg("--w"),*hp=arg("--h"),*rp=arg("--raw"),*sp=arg("--stream");
        if(!wp||!hp||!rp||syntax<0){usage();return 2;}
        uint32_t W=(uint32_t)std::strtoul(wp,nullptr,10),H=(uint32_t)std::strtoul(hp,nullptr,10); auto raw=rd(rp);
        std::vector<uint8_t> out; MemoryRowSource src(raw.data(),raw.size()); Stats st;
        Status es=encodeYuva(src,W,H,syntax,out,&st);
        if(stats) std::printf("status=%s mode=%s bytes=%zu header=%u payload_bits=%llu payload_bytes=%llu pad=%llu raw_bytes=%zu read_calls=%llu read_bytes=%llu coded_rows=%u const_rows=%u repeat_rows=%u const_runs=%u repeat_runs=%u full_blocks=%u tail_blocks=%u zero_run_blocks=%u left_blocks=%u up_blocks=%u gap8_blocks=%u gap8_full_blocks=%u gap8_tail_blocks=%u gap8_left_blocks=%u gap8_up_blocks=%u gap8_nonzero_samples=%llu\n",
            status_name(es),mode?mode:"?",out.size(),st.header_bytes,(unsigned long long)st.payload_bits,(unsigned long long)st.payload_bytes,(unsigned long long)st.pad_bits,raw.size(),(unsigned long long)src.calls,(unsigned long long)src.bytes,st.coded_rows,st.const_rows,st.repeat_rows,st.const_runs,st.repeat_runs,st.full_blocks,st.tail_blocks,st.zero_run_blocks,st.left_blocks,st.up_blocks,st.gap8_blocks,st.gap8_full_blocks,st.gap8_tail_blocks,st.gap8_left_blocks,st.gap8_up_blocks,(unsigned long long)st.gap8_nonzero_samples);
        if(es!=OK){std::fprintf(stderr,"encode: %s\n",status_name(es));return 1;}
        if(cmd=="encode"){ if(!sp||!wr(sp,out)){std::fprintf(stderr,"write failed\n");return 1;} return 0; }
        std::vector<uint8_t> dec(raw.size()+1); size_t rl=0; Status ds=decode(out.data(),out.size(),dec.data(),dec.size(),&rl);
        bool eq=ds==OK && rl==raw.size() && std::memcmp(dec.data(),raw.data(),raw.size())==0;
        std::printf("verify mode=%s status=%s equal=%d bytes=%zu\n",mode?mode:"?",status_name(ds),eq?1:0,out.size());
        return eq?0:1;
    }
    if(cmd=="decode"){
        const char* sp=arg("--stream"),*op=arg("--out"),*cp=arg("--chunk");
        if(!sp||!op){usage();return 2;} auto s=rd(sp); Header h; Status hs=parseHeader(s.data(),s.size(),&h);
        if(hs!=OK){std::fprintf(stderr,"parseHeader: %s\n",status_name(hs));return 1;}
        std::vector<uint8_t> out((size_t)h.raw_bytes,0xAB);
        if(cp){ size_t ck=(size_t)std::strtoull(cp,nullptr,10); if(ck==0){std::fprintf(stderr,"chunk must be positive\n");return 2;} StreamDecoder dec(out.data(),out.size()); Status fs=NEED_MORE;
            for(size_t off=0;off<s.size()&&fs==NEED_MORE;off+=ck){ size_t n=s.size()-off<ck?s.size()-off:ck; fs=dec.feed(s.data()+off,n); }
            if(fs==NEED_MORE) fs=dec.finish();
            if(fs==OK && !dec.committed()) { std::fprintf(stderr,"finish did not commit\n"); return 1; }
            if(fs!=OK){std::fprintf(stderr,"decode: %s\n",status_name(fs));return 1;} }
        else { size_t rl=0; Status ds=decode(s.data(),s.size(),out.data(),out.size(),&rl); if(ds!=OK){std::fprintf(stderr,"decode: %s\n",status_name(ds));return 1;} out.resize(rl); }
        if(!wr(op,out)){std::fprintf(stderr,"write failed\n");return 1;} std::printf("decoded layoutflags=0x%02X %ux%u raw=%llu\n",h.layoutflags,h.width,h.height,(unsigned long long)h.raw_bytes); return 0;
    }
    usage(); return 2;
}
