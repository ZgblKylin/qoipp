// Independent YUVA11 (QNC2 0x15, ROW RUN + gap8) decoder+encoder written from yuva11/FORMAT.md.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
using std::vector;

enum Status { OK=0, ERR_ARG, ERR_IO, ERR_CAPACITY, ERR_MAGIC, ERR_LEGACY, ERR_FLAGS, ERR_DIMENSIONS, ERR_LIMIT, ERR_TRUNCATED, ERR_TRAILING, ERR_PADDING, ERR_CRC, ERR_GRAMMAR, ERR_BITS, ERR_PREFIX, ERR_RUN, ERR_OVERFLOW, ERR_UNSUPPORTED };
static const char* statusName(int s){static const char* n[]={"OK","ERR_ARG","ERR_IO","ERR_CAPACITY","ERR_MAGIC","ERR_LEGACY","ERR_FLAGS","ERR_DIMENSIONS","ERR_LIMIT","ERR_TRUNCATED","ERR_TRAILING","ERR_PADDING","ERR_CRC","ERR_GRAMMAR","ERR_BITS","ERR_PREFIX","ERR_RUN","ERR_OVERFLOW","ERR_UNSUPPORTED"}; return (s>=0&&s<=18)?n[s]:"ERR_UNKNOWN";}
static uint32_t crcTable[256];
static void crcInit(){ for(uint32_t i=0;i<256;i++){uint32_t c=i; for(int k=0;k<8;k++) c=(c&1)?0xEDB88320u^(c>>1):(c>>1); crcTable[i]=c;} }
static uint32_t crc32(const uint8_t* p,size_t n){ uint32_t c=0xFFFFFFFFu; for(size_t i=0;i<n;i++) c=crcTable[(c^p[i])&255]^(c>>8); return c^0xFFFFFFFFu; }
static inline int gammaBits(int n){ int k=0; while(n>1){n>>=1;k++;} return 2*k+1; }
struct BitReader { const uint8_t* p; size_t n; size_t bytePos=0; uint64_t acc=0; int bits=0; long consumed=0;
    BitReader(const uint8_t* d,size_t nb):p(d),n(nb){}
    bool read(int k,uint32_t& v){ if(k==0){v=0;return true;} while(bits<k){ if(bytePos>=n)return false; acc|=(uint64_t)p[bytePos++]<<bits; bits+=8; } uint64_t mask=(k==32)?0xFFFFFFFFull:((1ull<<k)-1); v=(uint32_t)(acc&mask); acc>>=k; bits-=k; consumed+=k; return true; }
};
struct BitWriter { vector<uint8_t> out; uint64_t acc=0; int bits=0;
    void write(uint32_t v,int k){ if(k==0)return; uint64_t mask=(k==32)?0xFFFFFFFFull:((1ull<<k)-1); acc|=((uint64_t)v&mask)<<bits; bits+=k; while(bits>=8){ out.push_back((uint8_t)(acc&255)); acc>>=8; bits-=8; } }
    void finish(){ if(bits>0){ out.push_back((uint8_t)(acc&255)); acc=0; bits=0; } }
};
static int readGamma(BitReader& br,int& out){ int k=0; for(;;){ uint32_t bit; if(!br.read(1,bit)) return ERR_TRUNCATED; if(bit) break; k++; if(k>16) return ERR_RUN; } int r=0; for(int i=0;i<k;i++){ uint32_t bit; if(!br.read(1,bit)) return ERR_TRUNCATED; r=(r<<1)|(int)bit; } out=(1<<k)|r; return OK; }
static void writeGamma(BitWriter& bw,int n){ int k=0; while((1<<(k+1))<=n)k++; for(int i=0;i<k;i++) bw.write(0,1); for(int i=k;i>=0;i--) bw.write((uint32_t)((n>>i)&1),1); }
static inline int unzig(int u){ return (u&1)?-(int)(u>>1)-1:(int)(u>>1); }
static inline int zigSigned(int d){ return d>=0?2*d:-2*d-1; }

struct YStats { long payload_bits=0; int header_bytes=0,flags=0,width=0,height=0; long coded_rows=0,const_rows=0,repeat_rows=0,const_runs=0,repeat_runs=0; long full_blocks=0,tail_blocks=0,zero_run_blocks=0; long legacy_left_blocks=0,legacy_up_blocks=0; long gap8_blocks=0,gap8_full_blocks=0,gap8_tail_blocks=0,gap8_left_blocks=0,gap8_up_blocks=0,gap8_nonzero_samples=0; };

static int decodeGh(BitReader& br,int tag,int n,bool up,const uint8_t* above,uint8_t* row,int x){
    int prev=(x==0?0:row[x-1]);
    if(tag<=7){ int w=(tag==0?0:tag+1); for(int i=0;i<n;i++){ uint32_t u=0; if(w>0 && !br.read(w,u)) return ERR_TRUNCATED; int d=unzig((int)u); int s; if(up) s=(above[x+i]+d)&255; else { prev=(prev+d)&255; s=prev; } row[x+i]=(uint8_t)s; } }
    else if(tag<=13){ int k=tag-8; for(int i=0;i<n;i++){ int q=0; for(;;){ uint32_t bit; if(!br.read(1,bit)) return ERR_TRUNCATED; if(bit) break; q++; if(q>255) return ERR_BITS; } uint32_t low=0; if(k>0 && !br.read(k,low)) return ERR_TRUNCATED; uint32_t u=((uint32_t)q<<k)|low; if(u>255) return ERR_BITS; int d=unzig((int)u); int s; if(up) s=(above[x+i]+d)&255; else { prev=(prev+d)&255; s=prev; } row[x+i]=(uint8_t)s; } }
    else if(tag==14){ for(int i=0;i<n;i++){ int zeros=0; bool found=false; for(int j=0;j<4;j++){ uint32_t bit; if(!br.read(1,bit)) return ERR_TRUNCATED; if(bit){found=true;break;} zeros++; } uint32_t u; if(found) u=(uint32_t)zeros; else { if(!br.read(8,u)) return ERR_TRUNCATED; if(u<4) return ERR_GRAMMAR; } int d=unzig((int)u); int s; if(up) s=(above[x+i]+d)&255; else { prev=(prev+d)&255; s=prev; } row[x+i]=(uint8_t)s; } }
    else return ERR_GRAMMAR;
    return OK;
}
static int decodeGap8(BitReader& br,int n,bool up,const uint8_t* above,uint8_t* row,int x,long* nz){
    int prev=(x==0?0:row[x-1]); int pos=0;
    while(pos<n){ int gn; int er=readGamma(br,gn); if(er) return er; int g=gn-1; if(g>n-pos) return ERR_RUN; for(int j=0;j<g;j++){ int s=up?above[x+pos]:prev; row[x+pos]=(uint8_t)s; pos++; } if(pos==n) break; uint32_t u; if(!br.read(8,u)) return ERR_TRUNCATED; if(u==0) return ERR_GRAMMAR; if(nz)(*nz)++; int d=unzig((int)u); int s; if(up) s=(above[x+pos]+d)&255; else { prev=(prev+d)&255; s=prev; } row[x+pos]=(uint8_t)s; pos++; }
    return OK;
}
static int decodeCodedRow(BitReader& br,uint8_t* row,const uint8_t* above,int pw,bool hasAbove,int syntax,YStats& st){
    int x=0;
    while(x<pw){ int n=std::min(16,pw-x); uint32_t tag; if(!br.read(4,tag)) return ERR_TRUNCATED;
        if(tag<15){ int er=decodeGh(br,(int)tag,n,false,above,row,x); if(er)return er; if(tag==0 && n==16) st.zero_run_blocks++; else st.legacy_left_blocks++; if(n==16)st.full_blocks++; else st.tail_blocks++; x+=n; }
        else { uint32_t ext; if(!br.read(1,ext)) return ERR_TRUNCATED;
            if(ext==0){ if(n<16) return ERR_RUN; uint32_t cm; if(!br.read(8,cm)) return ERR_TRUNCATED; int cnt=(int)cm+1; int rem=(pw-x)/16; if(cnt>rem) return ERR_RUN; int prev=(x==0?0:row[x-1]); for(int r=0;r<cnt;r++) for(int i=0;i<16;i++) row[x+r*16+i]=(uint8_t)prev; st.zero_run_blocks+=cnt; st.full_blocks+=cnt; x+=cnt*16; }
            else {
                if(syntax==1){ if(!hasAbove) return ERR_PREFIX; uint32_t inner; if(!br.read(4,inner)) return ERR_TRUNCATED; if(inner==15) return ERR_GRAMMAR; int er=decodeGh(br,(int)inner,n,true,above,row,x); if(er)return er; st.legacy_up_blocks++; if(n==16)st.full_blocks++; else st.tail_blocks++; x+=n; }
                else { uint32_t inner; if(!br.read(4,inner)) return ERR_TRUNCATED; if(inner==15){ uint32_t pred; if(!br.read(1,pred)) return ERR_TRUNCATED; if(pred==1 && !hasAbove) return ERR_PREFIX; long nz=0; int er=decodeGap8(br,n,pred==1,above,row,x,&nz); if(er)return er; st.gap8_blocks++; if(n==16){st.gap8_full_blocks++;st.full_blocks++;} else {st.gap8_tail_blocks++;st.tail_blocks++;} if(pred)st.gap8_up_blocks++; else st.gap8_left_blocks++; st.gap8_nonzero_samples+=nz; x+=n; } else { if(!hasAbove) return ERR_PREFIX; int er=decodeGh(br,(int)inner,n,true,above,row,x); if(er)return er; st.legacy_up_blocks++; if(n==16)st.full_blocks++; else st.tail_blocks++; x+=n; } }
            }
        }
    }
    return OK;
}
static int decodePlane(BitReader& br,uint8_t* p,int pw,int ph,int syntax,YStats& st){
    int y=0;
    while(y<ph){ uint32_t b; if(!br.read(1,b)) return ERR_TRUNCATED;
        if(b==0){ int er=decodeCodedRow(br,p+(size_t)y*pw,y>0?p+(size_t)(y-1)*pw:nullptr,pw,y>0,syntax,st); if(er)return er; st.coded_rows++; y++; }
        else { uint32_t b2; if(!br.read(1,b2)) return ERR_TRUNCATED;
            if(b2==0){ if(y==0) return ERR_PREFIX; int n; int er=readGamma(br,n); if(er)return er; if(n>ph-y) return ERR_RUN; for(int j=0;j<n;j++) memcpy(p+(size_t)(y+j)*pw,p+(size_t)(y-1)*pw,pw); st.repeat_rows+=n; st.repeat_runs++; y+=n; }
            else { uint32_t v; if(!br.read(8,v)) return ERR_TRUNCATED; int n; int er=readGamma(br,n); if(er)return er; if(n>ph-y) return ERR_RUN; for(int j=0;j<n;j++) memset(p+(size_t)(y+j)*pw,(int)v,pw); st.const_rows+=n; st.const_runs++; y+=n; }
        }
    }
    return OK;
}
static int decodeYuva(const uint8_t* s,size_t len,int expectFlags,vector<uint8_t>& raw,YStats& st){
    st=YStats(); raw.clear();
    if(len<4) return ERR_TRUNCATED; static const char* legacy[]={"QNC1","QNRG","QNRY","QNY8","QNY9","QNA9","QNXT"}; for(int i=0;i<7;i++) if(memcmp(s,legacy[i],4)==0) return ERR_LEGACY;
    if(memcmp(s,"QNC2",4)!=0) return ERR_MAGIC; if(len<5) return ERR_TRUNCATED; int flags=s[4]; int syntax=-1; if(flags==0x15) syntax=2; else if(flags==0x0D) syntax=1;
    if(expectFlags>=0 && flags!=expectFlags) return ERR_FLAGS;
    if(syntax<0){ if(flags==0x00||flags==0x01||flags==0x04||flags==0x05) return ERR_UNSUPPORTED; return ERR_FLAGS; }
    st.flags=flags; size_t pos=5; uint32_t dims[2]; int dlen[2];
    for(int di=0;di<2;di++){ uint64_t val=0; int nb=0; for(;;){ if(pos>=len) return ERR_TRUNCATED; uint8_t c=s[pos++]; nb++; val|=(uint64_t)(c&127)<<(7*(nb-1)); if(!(c&128)) break; if(nb==3) return ERR_LIMIT; } dlen[di]=nb; if(nb>1 && s[pos-1]==0) return ERR_GRAMMAR; if(val>65536) return ERR_LIMIT; if(val==0) return ERR_DIMENSIONS; dims[di]=(uint32_t)val; }
    int w=(int)dims[0],h=(int)dims[1]; int H=5+dlen[0]+dlen[1]; st.header_bytes=H; st.width=w; st.height=h;
    int cw=(w+1)/2,ch=(h+1)/2; size_t wh=(size_t)w*h,cc=(size_t)cw*ch; uint64_t rawn=2*wh+2*cc; if(rawn>0xFFFFFFFFull) return ERR_LIMIT; if(len<(size_t)H+4) return ERR_TRUNCATED;
    size_t avail=len-H-4; BitReader br(s+H,avail); raw.assign((size_t)rawn,0);
    int er=decodePlane(br,raw.data(),w,h,syntax,st); if(er)return er;
    er=decodePlane(br,raw.data()+wh,cw,ch,syntax,st); if(er)return er;
    er=decodePlane(br,raw.data()+wh+cc,cw,ch,syntax,st); if(er)return er;
    er=decodePlane(br,raw.data()+wh+2*cc,w,h,syntax,st); if(er)return er;
    st.payload_bits=br.consumed; size_t payloadBytes=(br.consumed+7)/8; if(payloadBytes<avail) return ERR_TRAILING; if(payloadBytes>avail) return ERR_TRUNCATED;
    if(br.consumed%8!=0){ uint8_t last=s[H+payloadBytes-1]; if((last>>(br.consumed%8))!=0) return ERR_PADDING; }
    uint32_t tail=(uint32_t)s[len-4]|((uint32_t)s[len-3]<<8)|((uint32_t)s[len-2]<<16)|((uint32_t)s[len-1]<<24); if(crc32(s,len-4)!=tail) return ERR_CRC;
    return OK;
}

// ---------------- encoder ----------------
struct GhChoice { int tag; long payload; };
static int widthTag(int m){ if(m==0)return 0; if(m<4)return 1; if(m<8)return 2; if(m<16)return 3; if(m<32)return 4; if(m<64)return 5; if(m<128)return 6; return 7; }
static GhChoice chooseGh(const int* u,int n){ int m=0; for(int i=0;i<n;i++)m|=u[i]; GhChoice best; best.tag=widthTag(m); best.payload=(long)n*(best.tag==0?0:best.tag+1); for(int k=0;k<6;k++){ long c=(long)n*(1+k); for(int i=0;i<n;i++) c+=(u[i]>>k); if(c<best.payload){best.payload=c;best.tag=8+k;} } long t14=0; for(int i=0;i<n;i++) t14+=(u[i]<4?u[i]+1:12); if(t14<best.payload){best.payload=t14;best.tag=14;} return best; }
static void writeGh(BitWriter& bw,const GhChoice& c,const int* u,int n){ bw.write((uint32_t)c.tag,4); if(c.tag<=7){ int w=(c.tag==0?0:c.tag+1); for(int i=0;i<n;i++) if(w>0)bw.write((uint32_t)u[i],w); } else if(c.tag<=13){ int k=c.tag-8; for(int i=0;i<n;i++){ int q=u[i]>>k; for(int j=0;j<q;j++)bw.write(0,1); bw.write(1,1); if(k>0)bw.write((uint32_t)(u[i]&((1<<k)-1)),k); } } else { for(int i=0;i<n;i++){ if(u[i]<4){ for(int j=0;j<u[i];j++)bw.write(0,1); bw.write(1,1); } else { bw.write(0,1);bw.write(0,1);bw.write(0,1);bw.write(0,1); bw.write((uint32_t)u[i],8); } } } }
static long gap8Bits(const int* u,int n){ long bits=0; int i=0; while(i<n){ int g=0; while(i+g<n&&u[i+g]==0)g++; bits+=gammaBits(g+1); i+=g; if(i<n){bits+=8;i++;} } return bits; }
static void writeGap8(BitWriter& bw,const int* u,int n){ int i=0; while(i<n){ int g=0; while(i+g<n&&u[i+g]==0)g++; writeGamma(bw,g+1); i+=g; if(i<n){ bw.write((uint32_t)u[i],8); i++; } } }
static void flushZeroRun(BitWriter& bw,long& zr){ while(zr>=256){ bw.write(15,4); bw.write(0,1); bw.write(255,8); zr-=256; } if(zr>=4){ bw.write(15,4); bw.write(0,1); bw.write((uint32_t)(zr-1),8); zr=0; } else { for(int j=0;j<zr;j++) bw.write(0,4); zr=0; } }
static void encodeCodedRow(BitWriter& bw,const uint8_t* row,const uint8_t* above,int y,int pw){
    bw.write(0,1); int x=0; long zr=0;
    while(x<pw){ int n=std::min(16,pw-x); int ul[16],uu[16]; int prev=(x==0?0:row[x-1]); for(int i=0;i<n;i++){ int d=(row[x+i]-prev)&255; if(d>=128)d-=256; ul[i]=zigSigned(d); prev=row[x+i]; } bool zeroFull=true; for(int i=0;i<n;i++) if(ul[i]!=0){zeroFull=false;break;} if(n==16 && zeroFull){ zr++; x+=16; continue; } flushZeroRun(bw,zr);
        if(y>0) for(int i=0;i<n;i++){ int d=(row[x+i]-above[x+i])&255; if(d>=128)d-=256; uu[i]=zigSigned(d); }
        GhChoice gl=chooseGh(ul,n); long cl=4+gl.payload; GhChoice gu; long cu=0; if(y>0){ gu=chooseGh(uu,n); cu=9+gu.payload; } long cLeg=cl; if(y>0&&cu<cl)cLeg=cu;
        long cgapL=10+gap8Bits(ul,n); long cgapU=(y>0?10+gap8Bits(uu,n):(1L<<60)); long cgap=std::min(cgapL,cgapU);
        if(cgap<cLeg){ int pred=(y>0 && cgapU<cgapL)?1:0; bw.write(15,4); bw.write(1,1); bw.write(15,4); bw.write((uint32_t)pred,1); writeGap8(bw,pred?uu:ul,n); }
        else if(y>0 && cu<cl){ bw.write(15,4); bw.write(1,1); bw.write((uint32_t)gu.tag,4); if(gu.tag<=7){ int w=(gu.tag==0?0:gu.tag+1); for(int i=0;i<n;i++) if(w>0)bw.write((uint32_t)uu[i],w); } else if(gu.tag<=13){ int k=gu.tag-8; for(int i=0;i<n;i++){ int q=uu[i]>>k; for(int j=0;j<q;j++)bw.write(0,1); bw.write(1,1); if(k>0)bw.write((uint32_t)(uu[i]&((1<<k)-1)),k); } } else { for(int i=0;i<n;i++){ if(uu[i]<4){ for(int j=0;j<uu[i];j++)bw.write(0,1); bw.write(1,1); } else { bw.write(0,1);bw.write(0,1);bw.write(0,1);bw.write(0,1); bw.write((uint32_t)uu[i],8); } } } }
        else { if(gl.tag<=7){ bw.write((uint32_t)gl.tag,4); int w=(gl.tag==0?0:gl.tag+1); for(int i=0;i<n;i++) if(w>0)bw.write((uint32_t)ul[i],w); } else if(gl.tag<=13){ bw.write((uint32_t)gl.tag,4); int k=gl.tag-8; for(int i=0;i<n;i++){ int q=ul[i]>>k; for(int j=0;j<q;j++)bw.write(0,1); bw.write(1,1); if(k>0)bw.write((uint32_t)(ul[i]&((1<<k)-1)),k); } } else { bw.write(14,4); for(int i=0;i<n;i++){ if(ul[i]<4){ for(int j=0;j<ul[i];j++)bw.write(0,1); bw.write(1,1); } else { bw.write(0,1);bw.write(0,1);bw.write(0,1);bw.write(0,1); bw.write((uint32_t)ul[i],8); } } } }
        x+=n;
    }
    flushZeroRun(bw,zr);
}
static void putUleb(vector<uint8_t>& h,uint32_t v){ do{ uint8_t c=v&127; v>>=7; if(v)c|=128; h.push_back(c); }while(v); }
static vector<uint8_t> encodeYuva(const uint8_t* raw,int w,int h){
    crcInit(); BitWriter bw; int cw=(w+1)/2,ch=(h+1)/2; size_t wh=(size_t)w*h,cc=(size_t)cw*ch;
    struct Pl {size_t off;int pw,ph;}; Pl pls[4]={{0,w,h},{wh,cw,ch},{wh+cc,cw,ch},{wh+2*cc,w,h}};
    for(int pi=0;pi<4;pi++){ const uint8_t* base=raw+pls[pi].off; int pw=pls[pi].pw,ph=pls[pi].ph; int pk=0; int pv=0; long pc=0;
        auto flushPending=[&](){ if(pk==1){ bw.write(3,2); bw.write((uint32_t)pv,8); writeGamma(bw,(int)pc); } else if(pk==2){ bw.write(1,2); writeGamma(bw,(int)pc); } pk=0; pc=0; };
        for(int y=0;y<ph;y++){ const uint8_t* row=base+(size_t)y*pw; bool constant=true; for(int i=1;i<pw;i++) if(row[i]!=row[0]){constant=false;break;} bool repeat=(y>0 && memcmp(row,base+(size_t)(y-1)*pw,pw)==0);
            if(constant){ if(pk==1 && pv==row[0]) pc++; else { flushPending(); pk=1; pv=row[0]; pc=1; } }
            else if(repeat){ if(pk==2) pc++; else { flushPending(); pk=2; pc=1; } }
            else { flushPending(); encodeCodedRow(bw,row,y>0?base+(size_t)(y-1)*pw:nullptr,y,pw); }
        }
        flushPending();
    }
    bw.finish(); vector<uint8_t> out; out.push_back('Q');out.push_back('N');out.push_back('C');out.push_back('2'); out.push_back(0x15); putUleb(out,w); putUleb(out,h); out.insert(out.end(),bw.out.begin(),bw.out.end()); crcInit(); uint32_t c=crc32(out.data(),out.size()); out.push_back(c&255); out.push_back((c>>8)&255); out.push_back((c>>16)&255); out.push_back((c>>24)&255); return out;
}

static uint8_t* readFile(const char* path,size_t& n){ FILE* f=fopen(path,"rb"); if(!f)return nullptr; fseek(f,0,SEEK_END); long z=ftell(f); if(z<0)return nullptr; fseek(f,0,SEEK_SET); uint8_t* b=(uint8_t*)malloc((size_t)z+1); if(z>0 && fread(b,1,(size_t)z,f)!=(size_t)z){fclose(f);free(b);return nullptr;} fclose(f); n=(size_t)z; return b; }
static bool writeFile(const char* path,const vector<uint8_t>& v){ FILE* f=fopen(path,"wb"); if(!f)return false; bool ok=fwrite(v.data(),1,v.size(),f)==v.size(); fclose(f); return ok; }
static void printStats(const YStats& st,size_t total){ printf("status_slot\n"); (void)st;(void)total; }
int main(int argc,char** argv){
    crcInit();
    if(argc>=2 && std::strcmp(argv[1],"decode")==0){
        if(argc<3){fprintf(stderr,"decode <stream> [out.raw] [expectflags]\n");return 2;} size_t n=0; uint8_t* s=readFile(argv[2],n); if(!s){fprintf(stderr,"cannot read\n");return 2;} int expect=-1; if(argc>=5) expect=(int)strtol(argv[4],nullptr,0); vector<uint8_t> raw; YStats st; int r=decodeYuva(s,n,expect,raw,st);
        printf("status=%s flags=%d w=%d h=%d header_bytes=%d payload_bits=%ld payload_bytes=%ld total_bytes=%zu coded_rows=%ld const_rows=%ld repeat_rows=%ld const_runs=%ld repeat_runs=%ld full_blocks=%ld tail_blocks=%ld zero_run_blocks=%ld legacy_left_blocks=%ld legacy_up_blocks=%ld gap8_blocks=%ld gap8_full_blocks=%ld gap8_tail_blocks=%ld gap8_left_blocks=%ld gap8_up_blocks=%ld gap8_nonzero_samples=%ld\n",statusName(r),st.flags,st.width,st.height,st.header_bytes,st.payload_bits,(st.payload_bits+7)/8,n,st.coded_rows,st.const_rows,st.repeat_rows,st.const_runs,st.repeat_runs,st.full_blocks,st.tail_blocks,st.zero_run_blocks,st.legacy_left_blocks,st.legacy_up_blocks,st.gap8_blocks,st.gap8_full_blocks,st.gap8_tail_blocks,st.gap8_left_blocks,st.gap8_up_blocks,st.gap8_nonzero_samples);
        if(argc>=4 && r==OK) writeFile(argv[3],raw); free(s); return 0;
    }
    if(argc>=2 && std::strcmp(argv[1],"encode")==0){
        if(argc<6){fprintf(stderr,"encode <w> <h> <raw> <outstream>\n");return 2;} int w=atoi(argv[2]),h=atoi(argv[3]); size_t n=0; uint8_t* raw=readFile(argv[4],n); if(!raw)return 2; int cw=(w+1)/2,ch=(h+1)/2; size_t expect=(size_t)2*w*h+2*cw*ch; if(n!=expect){fprintf(stderr,"raw size mismatch %zu != %zu\n",n,expect);return 2;} vector<uint8_t> out=encodeYuva(raw,w,h); if(!writeFile(argv[5],out))return 2; free(raw); return 0;
    }
    if(argc>=2 && std::strcmp(argv[1],"batch")==0){
        if(argc<5){fprintf(stderr,"batch manifest.tsv streamroot out.csv\n");return 2;} FILE* in=fopen(argv[2],"rb"); FILE* out=fopen(argv[4],"wb"); if(!in||!out)return 2; char line[8192]; fgets(line,sizeof line,in);
        fprintf(out,"id,group,w,h,stream_bytes,dec_status,payload_bits,payload_bytes,header_bytes,decode_raw_equal,coded_rows,const_rows,repeat_rows,const_runs,repeat_runs,full_blocks,tail_blocks,zero_run_blocks,legacy_left_blocks,legacy_up_blocks,gap8_blocks,gap8_full_blocks,gap8_tail_blocks,gap8_left_blocks,gap8_up_blocks,gap8_nonzero_samples,reencode_status,reencode_bytes,reencode_equal\n");
        while(fgets(line,sizeof line,in)){ char* c[6]; char* s=line; for(int i=0;i<6;i++){c[i]=s; char* t=strchr(s,'\t'); if(i<5){if(!t)return 2; *t=0;s=t+1;}} char* nl=strpbrk(c[5],"\r\n"); if(nl)*nl=0; int w=atoi(c[2]),h=atoi(c[3]); size_t rn=0; uint8_t* raw=readFile(c[5],rn); int cw=(w+1)/2,ch=(h+1)/2; size_t expect=(size_t)2*w*h+2*cw*ch; if(!raw||rn!=expect){fprintf(stderr,"raw fail %s\n",c[0]);return 2;} char sp[4096]; snprintf(sp,sizeof sp,"%s/%s.qnc2",argv[3],c[0]); size_t sn=0; uint8_t* st=readFile(sp,sn); if(!st){fprintf(stderr,"stream fail %s\n",sp);return 2;} vector<uint8_t> got; YStats ys; int er=decodeYuva(st,sn,0x15,got,ys); int eq=(er==OK && got.size()==rn && memcmp(got.data(),raw,rn)==0)?1:0; vector<uint8_t> re; int encok=0; if(er==OK){ re=encodeYuva(raw,w,h); encok=(re.size()==sn && memcmp(re.data(),st,sn)==0)?1:0; }
            fprintf(out,"%s,%s,%d,%d,%zu,%s,%ld,%ld,%d,%d,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%s,%zu,%d\n",c[0],c[1],w,h,sn,statusName(er),ys.payload_bits,(ys.payload_bits+7)/8,ys.header_bytes,eq,ys.coded_rows,ys.const_rows,ys.repeat_rows,ys.const_runs,ys.repeat_runs,ys.full_blocks,ys.tail_blocks,ys.zero_run_blocks,ys.legacy_left_blocks,ys.legacy_up_blocks,ys.gap8_blocks,ys.gap8_full_blocks,ys.gap8_tail_blocks,ys.gap8_left_blocks,ys.gap8_up_blocks,ys.gap8_nonzero_samples,er==OK?"OK":"NONE",re.size(),encok);
            free(st); free(raw);
        }
        fclose(in); fclose(out); return 0;
    }
    fprintf(stderr,"usage: yuva11_indep decode|encode|batch ...\n"); return 2;
}