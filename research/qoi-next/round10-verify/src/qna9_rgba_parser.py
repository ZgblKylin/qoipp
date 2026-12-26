# Minimal independent QNA9 v1 RGBA payload parser used only to locate oracle-vs-alpha9 divergence.
import struct, sys
class BR:
    def __init__(self,data): self.d=data; self.i=0
    def bits(self,n):
        v=0
        for k in range(n):
            byte=self.d[self.i>>3]; bit=(byte>>(self.i&7))&1; v|=bit<<k; self.i+=1
        return v
    def byte(self): return self.bits(8)
def parse(data):
    magic=data[:4]; ver,layout,flags,hb=data[4],data[5],data[6],data[7]
    w,h=struct.unpack('<II',data[8:16]); bits=struct.unpack('<Q',data[-12:-4])[0]
    payload=data[20:len(data)-12]
    br=BR(payload); prev=[0,0,0,255]; color=[[0,0,0,0] for _ in range(64)]
    modes=[]; posmap=[]
    def qhash(p): return (3*p[0]+5*p[1]+7*p[2]+11*p[3])&63
    def s8(x):
        x&=255; return x-256 if x>=128 else x
    def read_qoi():
        b0=br.byte()
        if b0<0x40:
            v=color[b0&63][:]; return v,('INDEX',b0)
        if b0<0x80:
            dr=((b0>>4)&3)-2; dg=((b0>>2)&3)-2; db=(b0&3)-2
            v=[(prev[0]+dr)&255,(prev[1]+dg)&255,(prev[2]+db)&255,prev[3]]; return v,('DIFF',)
        if b0<0xC0:
            b1=br.byte(); dg=(b0&63)-32; dr=dg+((b1>>4)&15)-8; db=dg+(b1&15)-8
            v=[(prev[0]+dr)&255,(prev[1]+dg)&255,(prev[2]+db)&255,prev[3]]; return v,('LUMA',)
        if b0==0xFE:
            r,g,b=br.byte(),br.byte(),br.byte(); return [r,g,b,prev[3]],('RGB',)
        if b0==0xFF:
            return [br.byte(),br.byte(),br.byte(),br.byte()],('RGBA',)
        raise ValueError('bad qoi code %02x'%b0)
    for y in range(h):
        left=[0,0,0,0]; full=w//8; rem=w%8; g=0
        while g<full:
            bitpos=br.i; b=br.bits(1)
            if b==0:
                cs=[br.bits(3) for _ in range(4)]; ws=[0 if c==0 else c+1 for c in cs]
                u=[[br.bits(ws[c]) if ws[c] else 0 for _ in range(8)] for c in range(4)]
                lv=left[:]
                for k in range(8):
                    d=[]
                    for c in range(4):
                        z=u[c][k]; dd=(z>>1)^-(z&1); lv[c]=(lv[c]+dd)&255
                    tr,tg,tb,ta=lv; p=[(tr+tg)&255,tg,(tb+tg)&255,ta]
                    if p!=prev: color[qhash(p)]=p[:]; prev=p[:]
                left=lv[:]
                modes.append((y,g,bitpos,'GW8')); g+=1
            elif br.bits(1)==0:
                cnt=br.byte()+1
                for k in range(cnt): modes.append((y,g+k,bitpos,'RUN'))
                g+=cnt; left=[(prev[0]-prev[1])&255,prev[1],(prev[2]-prev[1])&255,prev[3]]
            elif br.bits(1)==0:
                mask=br.byte(); kinds=[]
                for k in range(8):
                    if (mask>>k)&1:
                        p,ki=read_qoi(); kinds.append(ki[0]); color[qhash(p)]=p[:]; prev=p[:]
                    else: p=prev[:]
                left=[(p[0]-p[1])&255,p[1],(p[2]-p[1])&255,p[3]]
                modes.append((y,g,bitpos,'MASK')); g+=1
            else:
                modes.append((y,g,bitpos,'UP')); g+=1
        for x in range(w-rem,w):
            s=br.bits(1)
            if s==0:
                p,ki=read_qoi(); color[qhash(p)]=p[:]; prev=p[:]
    return modes,br.i,bits
if __name__=='__main__':
    i=sys.argv[1]
    a=open(f'bin/qoi-next-research/round10-verify/streams-old/{i}.qna9-rgba','rb').read()
    b=open(f'bin/qoi-next-research/round10-verify/ref-alpha9-rgba/{i}.qna9-rgba','rb').read()
    ma,ia,ba=parse(a); mb,ib,bb=parse(b)
    print(i,'consumed bits mine/ref/trailer',ia,ib,ba,bb,'groups',len(ma),len(mb))
    # align modes: RUN entries cover multiple groups; compare by (y,g)
    da={(y,g):(m,p) for y,g,p,m in ma}; db={(y,g):(m,p) for y,g,p,m in mb}
    diffs=[(k,da[k],db[k]) for k in sorted(set(da)|set(db)) if da.get(k)!=db.get(k)]
    print('mode diffs',len(diffs))
    for d in diffs[:12]: print(d)