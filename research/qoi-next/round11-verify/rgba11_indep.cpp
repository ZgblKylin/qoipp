// Independent RGBA11/QNC2 decoder+encoder written from research/qoi-next/rgba11/FORMAT.md and container10/FORMAT.md.
// No implementer source was consulted for parsing logic; only FORMAT prose was used.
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
static inline int s8(int d){ d&=255; if(d>=128)d-=256; return d; }
static inline uint32_t qoiSlot(uint32_t v){ return (3*((v>>24)&255)+5*((v>>16)&255)+7*((v>>8)&255)+11*(v&255))&63; }
static inline uint32_t bucket(uint32_t v,int b){ return (uint32_t)(((uint64_t)(v*2654435761u))>>(32-b)); }
static inline uint32_t packv(int r,int g,int b,int a){ return ((uint32_t)r<<24)|((uint32_t)g<<16)|((uint32_t)b<<8)|(uint32_t)a; }

struct BitReader {
    const uint8_t* p; size_t n; size_t bytePos=0; uint64_t acc=0; int bits=0; size_t consumed=0;
    BitReader(const uint8_t* data,size_t nbytes):p(data),n(nbytes){}
    bool read(int k,uint32_t& v){ if(k==0){v=0;return true;} if(k>32)return false; while(bits<k){ if(bytePos>=n)return false; acc|=(uint64_t)p[bytePos++]<<bits; bits+=8; } uint64_t mask=(k==32)?0xFFFFFFFFull:((1ull<<k)-1); v=(uint32_t)(acc&mask); acc>>=k; bits-=k; consumed+=k; return true; }
    bool read1(int& v){uint32_t t; if(!read(1,t))return false; v=(int)t; return true;}
};
struct BitWriter {
    vector<uint8_t> out; uint64_t acc=0; int bits=0;
    void write(uint32_t v,int k){ if(k==0)return; uint64_t mask=(k==32)?0xFFFFFFFFull:((1ull<<k)-1); acc|=((uint64_t)v&mask)<<bits; bits+=k; while(bits>=8){out.push_back((uint8_t)(acc&255));acc>>=8;bits-=8;} }
    void finish(){ if(bits>0){ out.push_back((uint8_t)(acc&255)); acc=0; bits=0; } }
};

struct DecStats { long payload_bits=0; int header_bytes=0; int flags=0; int b=0; int width=0; int height=0; long changed=0; long groups=0; long gw8=0, run_groups=0, mask_groups=0, copy_groups=0; long qoi_index=0,qoi_diff=0,qoi_luma=0,qoi_rgb=0,qoi_rgba=0,qoi_ref17=0,qoi_index2=0; long run_codes=0; };

// -------- decoder --------
struct DecState { uint32_t color[64]; vector<uint32_t> t2; int b; uint32_t prev; long changed=0; DecStats* st; };
static void ordinaryUpdate(DecState& s, uint32_t v){ if(v!=s.prev){ s.color[qoiSlot(v)]=v; if(s.b>0) s.t2[bucket(v,s.b)]=v; s.prev=v; s.changed++; } }
static int readPixel(DecState& s, BitReader& br, uint32_t& outV, int& codeIdx){
    uint32_t b0; if(!br.read(8,b0)) return ERR_TRUNCATED;
    uint32_t v=0; int type=-1;
    if(b0<0x40){ v=s.color[b0&63]; type=0; s.st->qoi_index++; }
    else if(b0<0x80){ int dr=(int)((b0>>4)&3)-2,dg=(int)((b0>>2)&3)-2,db=(int)(b0&3)-2; int r=(((s.prev>>24)&255)+dr)&255,g=(((s.prev>>16)&255)+dg)&255,b=(((s.prev>>8)&255)+db)&255; v=packv(r,g,b,(int)(s.prev&255)); type=1; s.st->qoi_diff++; }
    else if(b0<0xC0){ uint32_t b1; if(!br.read(8,b1)) return ERR_TRUNCATED; int dg=(int)(b0&63)-32; int dr=dg+(int)((b1>>4)&15)-8; int db=dg+(int)(b1&15)-8; int r=(((s.prev>>24)&255)+dr)&255,g=(((s.prev>>16)&255)+dg)&255,b=(((s.prev>>8)&255)+db)&255; v=packv(r,g,b,(int)(s.prev&255)); type=2; s.st->qoi_luma++; }
    else if(b0<0xE0){ uint32_t hi,aa; if(!br.read(1,hi)||!br.read(8,aa)) return ERR_TRUNCATED; unsigned slot=(b0&31)|(hi<<5); v=(s.color[slot]&0xFFFFFF00u)|aa; type=3; s.st->qoi_ref17++; }
    else if(b0<0xF0){
        if(s.b==0) return ERR_GRAMMAR;
        uint32_t hi=0; int nb=s.b-4; if(nb>0 && !br.read(nb,hi)) return ERR_TRUNCATED;
        unsigned idx=(b0&15)|(hi<<4); v=s.t2[idx];
        if((unsigned)bucket(v,s.b)!=idx) return ERR_GRAMMAR;
        type=4; s.st->qoi_index2++;
    }
    else if(b0>=0xF0 && b0<=0xFD) return ERR_GRAMMAR;
    else if(b0==0xFE){ uint32_t rr,gg,bb; if(!br.read(8,rr)||!br.read(8,gg)||!br.read(8,bb)) return ERR_TRUNCATED; v=packv(rr,gg,bb,(int)(s.prev&255)); type=5; s.st->qoi_rgb++; }
    else { uint32_t rr,gg,bb,aa; if(!br.read(8,rr)||!br.read(8,gg)||!br.read(8,bb)||!br.read(8,aa)) return ERR_TRUNCATED; v=packv(rr,gg,bb,aa); type=6; s.st->qoi_rgba++; }
    uint32_t oldprev=s.prev;
    if(type==4){ s.color[qoiSlot(v)]=v; s.prev=v; s.changed++; if(v!=oldprev && s.b>0) s.t2[bucket(v,s.b)]=v; }
    else { s.color[qoiSlot(v)]=v; s.prev=v; s.changed++; if(v!=oldprev && s.b>0) s.t2[bucket(v,s.b)]=v; }
    codeIdx=type; outV=v; return OK;
}
static int decodeRgba(const uint8_t* s, size_t len, int expectFlags, vector<uint8_t>& raw, DecStats& st, const char** errDetail=nullptr)
{
    (void)errDetail; st=DecStats(); raw.clear();
    if(len<4) return ERR_TRUNCATED;
    static const char* legacy[]={"QNC1","QNRG","QNRY","QNY8","QNY9","QNA9","QNXT"};
    for(int i=0;i<7;i++) if(memcmp(s,legacy[i],4)==0) return ERR_LEGACY;
    if(memcmp(s,"QNC2",4)!=0) return ERR_MAGIC;
    if(len<5) return ERR_TRUNCATED;
    int flags=s[4]; int b=-1;
    if(flags==0x04) b=0; else if(flags==0x1C) b=6; else if(flags==0x24) b=8; else if(flags==0x2C) b=10;
    if(expectFlags>=0 && flags!=expectFlags) return ERR_FLAGS;
    if(b<0){
        if(flags==0x00||flags==0x01||flags==0x05||flags==0x0D||flags==0x15) return ERR_UNSUPPORTED;
        return ERR_FLAGS;
    }
    st.flags=flags; st.b=b;
    // ULEB128 width/height
    size_t pos=5; uint32_t dims[2]; int dlen[2];
    for(int di=0;di<2;di++){ uint64_t val=0; int nb=0; for(;;){ if(pos>=len) return ERR_TRUNCATED; uint8_t c=s[pos++]; nb++; val|=(uint64_t)(c&127)<<(7*(nb-1)); if(!(c&128)) break; if(nb==3) return ERR_LIMIT; } dlen[di]=nb; if(nb>1 && (s[pos-1]==0)) return ERR_GRAMMAR; if(nb>3) return ERR_LIMIT; if(val>65536) return ERR_LIMIT; if(val==0) return ERR_DIMENSIONS; dims[di]=(uint32_t)val; }
    int w=(int)dims[0], h=(int)dims[1]; int H=5+dlen[0]+dlen[1]; st.header_bytes=H; st.width=w; st.height=h;
    uint64_t rawn=(uint64_t)4*w*h; if(rawn>0xFFFFFFFFull) return ERR_LIMIT;
    if(len < (size_t)H+4) return ERR_TRUNCATED;
    size_t avail=len-H-4;
    BitReader br(s+H,avail);
    raw.assign((size_t)4*w*h,0);
    DecState ds; memset(ds.color,0,sizeof(ds.color)); ds.b=b; if(b>0) ds.t2.assign((size_t)1<<b,0); ds.prev=0x000000FFu; ds.st=&st;
    for(int y=0;y<h;y++){
        int left[4]={0,0,0,0};
        int x=0;
        while(x+8<=w){
            // prefix: peek up to 3 bits; build value LSB-first
            uint32_t pref=0; if(!br.read(1,pref)) return ERR_TRUNCATED;
            if(pref==1){ uint32_t b2; if(!br.read(1,b2)) return ERR_TRUNCATED; pref|=b2<<1; if(b2==1){ uint32_t b3; if(!br.read(1,b3)) return ERR_TRUNCATED; pref|=b3<<2; } }
            // pref values: 0 GW8, 1 RUN, 3 MASK, 7 COPY_UP
            if(pref==0){
                int wid[4]; for(int c=0;c<4;c++){ uint32_t cc; if(!br.read(3,cc)) return ERR_TRUNCATED; wid[c]=(cc==0?0:(int)cc+1); }
                for(int k=0;k<8;k++){ int d[4]; for(int c=0;c<4;c++){ uint32_t u=0; if(wid[c]>0 && !br.read(wid[c],u)) return ERR_TRUNCATED; int dd=(u&1)?-(int)(u>>1)-1:(int)(u>>1); d[c]=dd; }
                    int tr=(left[0]+d[0])&255,tg=(left[1]+d[1])&255,tb=(left[2]+d[2])&255,ta=(left[3]+d[3])&255; int r=(tr+tg)&255,g=tg,bl=(tb+tg)&255,a=ta; left[0]=tr;left[1]=tg;left[2]=tb;left[3]=ta; uint32_t v=packv(r,g,bl,a); uint8_t* o=&raw[4*((size_t)y*w+x+k)]; o[0]=r;o[1]=g;o[2]=bl;o[3]=a; ordinaryUpdate(ds,v); }
                st.gw8++; st.groups++; x+=8;
            } else if(pref==1){
                uint32_t cm; if(!br.read(8,cm)) return ERR_TRUNCATED; int n=(int)cm+1; int remgrp=(w-x)/8; if(n>remgrp) return ERR_RUN; for(int j=0;j<n;j++){ for(int k=0;k<8;k++){ uint8_t* o=&raw[4*((size_t)y*w+x+j*8+k)]; o[0]=(ds.prev>>24)&255;o[1]=(ds.prev>>16)&255;o[2]=(ds.prev>>8)&255;o[3]=ds.prev&255; } } x+=8*n; st.run_groups+=n; st.groups+=n; st.run_codes++;
            } else if(pref==3){
                uint32_t mask; if(!br.read(8,mask)) return ERR_TRUNCATED; for(int k=0;k<8;k++){ uint32_t v; int ci; if((mask>>k)&1){ int er=readPixel(ds,br,v,ci); if(er) return er; } else v=ds.prev; uint8_t* o=&raw[4*((size_t)y*w+x+k)]; o[0]=(v>>24)&255;o[1]=(v>>16)&255;o[2]=(v>>8)&255;o[3]=v&255; } x+=8; st.mask_groups++; st.groups++;
            } else if(pref==7){
                if(y==0 || 4*w>49152) return ERR_PREFIX; for(int k=0;k<8;k++){ const uint8_t* src=&raw[4*((size_t)(y-1)*w+x+k)]; uint8_t* o=&raw[4*((size_t)y*w+x+k)]; memcpy(o,src,4); uint32_t v=packv(src[0],src[1],src[2],src[3]); ordinaryUpdate(ds,v); } x+=8; st.copy_groups++; st.groups++;
            } else return ERR_GRAMMAR;
            { uint32_t pv=ds.prev; left[0]=((int)((pv>>24)&255)-(int)((pv>>16)&255))&255; left[1]=(pv>>16)&255; left[2]=((int)((pv>>8)&255)-(int)((pv>>16)&255))&255; left[3]=pv&255; }
        }
        // short tail
        int rtail=w-x;
        for(int i=0;i<rtail;i++){ int same; if(!br.read1(same)) return ERR_TRUNCATED; uint32_t v; if(same) v=ds.prev; else { int ci; int er=readPixel(ds,br,v,ci); if(er) return er; } uint8_t* o=&raw[4*((size_t)y*w+x+i)]; o[0]=(v>>24)&255;o[1]=(v>>16)&255;o[2]=(v>>8)&255;o[3]=v&255; }
    }
    st.payload_bits=(long)br.consumed; st.changed=ds.changed;
    size_t payloadBytes=(br.consumed+7)/8; if(payloadBytes < avail) return ERR_TRAILING; if(payloadBytes > avail) return ERR_TRUNCATED;
    if(br.consumed%8!=0){ uint8_t last=s[H+payloadBytes-1]; if((last>>(br.consumed%8))!=0) return ERR_PADDING; }
    uint32_t tail=(uint32_t)s[len-4]|((uint32_t)s[len-3]<<8)|((uint32_t)s[len-2]<<16)|((uint32_t)s[len-1]<<24); if(crc32(s,len-4)!=tail) return ERR_CRC;
    return OK;
}

// -------- encoder --------
enum CodeType { CT_NONE=0, CT_INDEX, CT_DIFF, CT_LUMA, CT_RGB, CT_RGBA, CT_REF17, CT_INDEX2 };
struct Code { int type=0; int bits=0; int slot=0; int distbits=0; int b0=0,b1=0; int idx=0; uint8_t r=0,g=0,b=0,a=0; };
struct EncState { uint32_t color[64]; int hint[64]; vector<uint32_t> t2; int b; uint32_t prev; };
static Code chooseCode(EncState& s, uint32_t v){
    int r=(v>>24)&255,g=(v>>16)&255,bv=(v>>8)&255,a=v&255;
    int pr=(s.prev>>24)&255,pg=(s.prev>>16)&255,pb=(s.prev>>8)&255,pa=s.prev&255;
    uint32_t slot=qoiSlot(v); int rgbkey=(3*r+5*g+7*bv)&63; int h=s.hint[rgbkey];
    Code c;
    if(s.color[slot]==v){ c.type=CT_INDEX; c.slot=(int)slot; c.bits=8; }
    else if(a!=pa && (s.color[h]>>8)==(v>>8)){ c.type=CT_REF17; c.slot=h; c.bits=17; }
    else if(a!=pa){ c.type=CT_RGBA; c.bits=40; c.r=r;c.g=g;c.b=bv;c.a=a; }
    else {
        int dr=s8(r-pr),dg=s8(g-pg),db=s8(bv-pb);
        if(dr>=-2&&dr<2&&dg>=-2&&dg<2&&db>=-2&&db<2){ c.type=CT_DIFF; c.bits=8; c.b0=0x40|((dr+2)<<4)|((dg+2)<<2)|(db+2); }
        else if(dg>=-32&&dg<32&&s8(dr-dg)>=-8&&s8(dr-dg)<8&&s8(db-dg)>=-8&&s8(db-dg)<8){ c.type=CT_LUMA; c.bits=16; c.b0=0x80|(dg+32); c.b1=((s8(dr-dg)+8)<<4)|(s8(db-dg)+8); }
        else { c.type=CT_RGB; c.bits=32; c.r=r;c.g=g;c.b=bv; }
    }
    if(s.b>0){ uint32_t idx=bucket(v,s.b); if(s.t2[idx]==v && 4+s.b<c.bits){ c.type=CT_INDEX2; c.idx=(int)idx; c.bits=4+s.b; } }
    s.color[slot]=v; s.hint[rgbkey]=(int)slot; if(s.b>0) s.t2[bucket(v,s.b)]=v; s.prev=v;
    return c;
}
static void emitCode(BitWriter& bw, const Code& c, int profB, uint32_t v){
    switch(c.type){
    case CT_INDEX: bw.write((uint32_t)c.slot,8); break;
    case CT_DIFF: bw.write((uint32_t)c.b0,8); break;
    case CT_LUMA: bw.write((uint32_t)c.b0,8); bw.write((uint32_t)c.b1,8); break;
    case CT_RGB: bw.write(0xFE,8); bw.write(c.r,8); bw.write(c.g,8); bw.write(c.b,8); break;
    case CT_RGBA: bw.write(0xFF,8); bw.write(c.r,8); bw.write(c.g,8); bw.write(c.b,8); bw.write(c.a,8); break;
    case CT_REF17: bw.write((uint32_t)(0xC0|(c.slot&31)),8); bw.write((uint32_t)((c.slot>>5)&1),1); bw.write(v&255,8); break;
    case CT_INDEX2: bw.write((uint32_t)(0xE0|(c.idx&15)),8); bw.write((uint32_t)(c.idx>>4),profB-4); break;
    default: break;
    }
}
static void putUleb(vector<uint8_t>& h, uint32_t v){ do{ uint8_t c=v&127; v>>=7; if(v)c|=128; h.push_back(c); }while(v); }
static vector<uint8_t> encodeRgba(const uint8_t* raw,int w,int h,int b){
    crcInit();
    BitWriter bw; EncState s; memset(s.color,0,sizeof(s.color)); memset(s.hint,0,sizeof(s.hint)); s.b=b; if(b>0) s.t2.assign((size_t)1<<b,0); s.prev=0x000000FFu;
    for(int y=0;y<h;y++){
        int left[4]={0,0,0,0}; int run=0; int x=0;
        while(x+8<=w){
            const uint8_t* q=raw+4*((size_t)y*w+x);
            int us[8][4]; int maxu[3+1]={0,0,0,0}; int widths[4]={0,0,0,0}; int tl[4]={left[0],left[1],left[2],left[3]};
            for(int k=0;k<8;k++){ int r=q[4*k],g=q[4*k+1],bl=q[4*k+2],a=q[4*k+3]; int dom[4]={(r-g)&255,g,(bl-g)&255,a}; for(int c=0;c<4;c++){ int d=(dom[c]-tl[c])&255; if(d>=128)d-=256; int u=d>=0?2*d:-2*d-1; us[k][c]=u; if(u>maxu[c])maxu[c]=u; tl[c]=dom[c]; } }
            for(int c=0;c<4;c++){ int m=maxu[c]; widths[c]=(m==0?0:(m<4?2:(m<8?3:(m<16?4:(m<32?5:(m<64?6:(m<128?7:8))))))); }
            for(int c=0;c<4;c++) left[c]=tl[c];
            Code codes[8]; uint32_t mask=0; long pxbits=0; int changes=0;
            for(int k=0;k<8;k++){ int r=q[4*k],g=q[4*k+1],bl=q[4*k+2],a=q[4*k+3]; uint32_t v=packv(r,g,bl,a); if(v==s.prev){ codes[k].type=CT_NONE; continue; } mask|=1u<<k; changes++; codes[k]=chooseCode(s,v); pxbits+=codes[k].bits; }
            if(changes==0){ run++; if(run==256){ bw.write(1,2); bw.write(255,8); run=0; } }
            else {
                if(run>0){ bw.write(1,2); bw.write(run-1,8); run=0; }
                bool equalUp=(y>0 && 4*w<=49152 && memcmp(q,q-4*(size_t)w,32)==0);
                if(equalUp){ bw.write(7,3); }
                else { int gw=13+8*(widths[0]+widths[1]+widths[2]+widths[3]); long cm=11+pxbits; if(gw<=cm){ bw.write(0,1); for(int c=0;c<4;c++) bw.write(widths[c]==0?0:(uint32_t)(widths[c]-1),3); for(int k=0;k<8;k++) for(int c=0;c<4;c++) if(widths[c]>0) bw.write((uint32_t)us[k][c],widths[c]); } else { bw.write(3,3); bw.write(mask,8); for(int k=0;k<8;k++) if((mask>>k)&1){ uint32_t v=packv(q[4*k],q[4*k+1],q[4*k+2],q[4*k+3]); emitCode(bw,codes[k],b,v); } } }
            }
            uint32_t pv=s.prev; left[0]=((int)((pv>>24)&255)-(int)((pv>>16)&255))&255; left[1]=(pv>>16)&255; left[2]=((int)((pv>>8)&255)-(int)((pv>>16)&255))&255; left[3]=pv&255;
            x+=8;
        }
        if(run>0){ bw.write(1,2); bw.write(run-1,8); run=0; }
        for(;x<w;x++){ const uint8_t* q=raw+4*((size_t)y*w+x); uint32_t v=packv(q[0],q[1],q[2],q[3]); if(v==s.prev){ bw.write(1,1); } else { bw.write(0,1); Code c=chooseCode(s,v); emitCode(bw,c,b,v); } }
    }
    bw.finish();
    vector<uint8_t> out; out.push_back('Q');out.push_back('N');out.push_back('C');out.push_back('2'); out.push_back((uint8_t)(b==0?0x04:(b==6?0x1C:(b==8?0x24:0x2C))));
    putUleb(out,w); putUleb(out,h); out.insert(out.end(),bw.out.begin(),bw.out.end()); crcInit(); uint32_t c=crc32(out.data(),out.size()); out.push_back(c&255); out.push_back((c>>8)&255); out.push_back((c>>16)&255); out.push_back((c>>24)&255); return out;
}

static uint8_t* readFile(const char* path,size_t& n){ FILE* f=fopen(path,"rb"); if(!f){return nullptr;} fseek(f,0,SEEK_END); long z=ftell(f); fseek(f,0,SEEK_SET); uint8_t* b=(uint8_t*)malloc((size_t)z+1); if(z>0 && fread(b,1,(size_t)z,f)!=(size_t)z){fclose(f);free(b);return nullptr;} fclose(f); n=(size_t)z; return b; }
static bool writeFile(const char* path,const vector<uint8_t>& v){ FILE* f=fopen(path,"wb"); if(!f)return false; bool ok=fwrite(v.data(),1,v.size(),f)==v.size(); fclose(f); return ok; }

int main(int argc,char** argv){
    crcInit();
    if(argc>=2 && std::strcmp(argv[1],"decode")==0){
        if(argc<3){fprintf(stderr,"decode <stream> [out.raw] [expectflags]\n");return 2;}
        size_t n=0; uint8_t* s=readFile(argv[2],n); if(!s){fprintf(stderr,"cannot read %s\n",argv[2]);return 2;}
        int expect=-1; if(argc>=5) expect=(int)strtol(argv[4],nullptr,0);
        vector<uint8_t> raw; DecStats st; int r=decodeRgba(s,n,expect,raw,st);
        printf("status=%s flags=%d b=%d w=%d h=%d header_bytes=%d payload_bits=%ld payload_bytes=%ld total_bytes=%zu changed=%ld\n",statusName(r),st.flags,st.b,st.width,st.height,st.header_bytes,st.payload_bits,(st.payload_bits+7)/8,n,st.changed);
        if(argc>=4 && r==OK) writeFile(argv[3],raw); free(s); return 0;
    }
    if(argc>=2 && std::strcmp(argv[1],"encode")==0){
        if(argc<7){fprintf(stderr,"encode <b6|b8|b10|b0> <w> <h> <raw> <outstream>\n");return 2;}
        int b=atoi(argv[2]),w=atoi(argv[3]),h=atoi(argv[4]); if(b==6||b==8||b==10||b==0){} else return 2; size_t n=0; uint8_t* raw=readFile(argv[5],n); if(!raw||n!=(size_t)4*w*h) return 2; vector<uint8_t> out=encodeRgba(raw,w,h,b); if(!writeFile(argv[6],out)) return 2; free(raw); return 0;
    }
    if(argc>=2 && std::strcmp(argv[1],"batch")==0){
        if(argc<5){fprintf(stderr,"batch manifest.tsv streamroot out.csv\n");return 2;}
        FILE* in=fopen(argv[2],"rb"); FILE* out=fopen(argv[4],"wb"); if(!in||!out)return 2; char line[8192]; fgets(line,sizeof line,in);
        fprintf(out,"id,group,w,h,config,flags,b,stream_bytes,dec_status,dec_payload_bits,dec_payload_bytes,dec_changed,decode_raw_equal,reencode_status,reencode_bytes,reencode_equal\n");
        struct Cfg {const char* dir; int flags; int b;} cfgs[]={{"base",0x04,0},{"b6",0x1C,6},{"b8",0x24,8},{"b10",0x2C,10}};
        while(fgets(line,sizeof line,in)){ char* c[6]; char* s=line; for(int i=0;i<6;i++){c[i]=s; char* t=strchr(s,'\t'); if(i<5){if(!t)return 2; *t=0;s=t+1;}} char* nl=strpbrk(c[5],"\r\n"); if(nl)*nl=0; int w=atoi(c[2]),h=atoi(c[3]); size_t rn=0; uint8_t* raw=readFile(c[4],rn); if(!raw||rn!=(size_t)4*w*h){fprintf(stderr,"raw fail %s\n",c[0]);return 2;}
            for(auto& cf:cfgs){ char sp[4096]; snprintf(sp,sizeof sp,"%s/%s/%s.qnc2",argv[3],cf.dir,c[0]); size_t sn=0; uint8_t* st=readFile(sp,sn); if(!st){fprintf(stderr,"stream fail %s\n",sp);return 2;} vector<uint8_t> got; DecStats ds; int er=decodeRgba(st,sn,cf.flags,got,ds); bool eq=(er==OK && got.size()==rn && memcmp(got.data(),raw,rn)==0);
                vector<uint8_t> re; int encok=0; if(er==OK){ re=encodeRgba(raw,w,h,cf.b); encok=(re.size()==sn && memcmp(re.data(),st,sn)==0)?1:0; }
                fprintf(out,"%s,%s,%d,%d,%s,0x%02X,%d,%zu,%s,%ld,%ld,%ld,%d,%s,%zu,%d\n",c[0],c[1],w,h,cf.dir,cf.flags,cf.b,sn,statusName(er),ds.payload_bits,(ds.payload_bits+7)/8,ds.changed,eq?1:0,er==OK?"OK":"NONE",re.size(),encok);
                free(st); }
            free(raw);
        }
        fclose(in); fclose(out); return 0;
    }
    fprintf(stderr,"usage: rgba11_indep decode|encode|batch ...\n"); return 2;
}