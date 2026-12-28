#!/usr/bin/env python3
"""verify13: independent Python decoder for QNC2 0x00 RGB24 / 0x24 RGBA32 written from spec."""
import struct, zlib
_TRACE = None
class SpecError(Exception): pass
class BR:
    def __init__(self, data, bit=0): self.data=data; self.bit=bit
    def read(self, n):
        if n == 0: return 0
        if n < 0 or self.bit + n > len(self.data)*8: raise SpecError('TRUNCATED')
        v=0
        for i in range(n):
            byte=self.data[(self.bit+i)//8]; bit=(self.bit+i)%8
            v |= ((byte>>bit)&1)<<i
        self.bit += n
        return v

def uleb(data, off):
    v=0; shift=0; n=0
    while True:
        if off+n >= len(data): raise SpecError('TRUNCATED')
        b=data[off+n]; n+=1; v |= (b&0x7f)<<shift
        if not (b&0x80): break
        shift += 7
        if n >= 3: raise SpecError('LIMIT')
    if n > 1 and (data[off+n-1]&0x7f) == 0: raise SpecError('GRAMMAR')
    if v > 65536: raise SpecError('LIMIT')
    return v, n

def unzz(u): return (u>>1) ^ (-(u&1))
def hash4(r,g,b,a): return (3*r+5*g+7*b+11*a)&63
def slot_rgb(v): return (3*((v>>16)&255)+5*((v>>8)&255)+7*(v&255)+53)&63
def slot_rgba(v): return hash4(v>>24,(v>>16)&255,(v>>8)&255,v&255)
def bucket(v): return ((v * 2654435761) & 0xFFFFFFFF) >> 24

class Dec:
    def __init__(self, ch):
        self.ch=ch
        if ch==4:
            self.prev=0x000000FF; self.color=[0]*64; self.tab2=[0]*256
        else:
            self.prev=0; self.color=[0xFFFFFFFF]*64; self.tab2=None
    def slot(self,v): return slot_rgba(v) if self.ch==4 else slot_rgb(v)
    def note(self,v):
        if v != self.prev:
            self.color[self.slot(v)] = v
            if self.ch==4: self.tab2[bucket(v)] = v
            self.prev=v
    def gpix(self, br):
        ch=self.ch; b=br.read(8); pv=self.prev
        if ch==4: pr,pg,pb,pa = pv>>24,(pv>>16)&255,(pv>>8)&255,pv&255
        else: pr,pg,pb,pa = (pv>>16)&255,(pv>>8)&255,pv&255,255
        r,g,bl,a = pr,pg,pb,pa
        if b < 0x40:
            v=self.color[b&63]
            if ch==3 and v == 0xFFFFFFFF: raise SpecError('GRAMMAR INDEX EMPTY')
            if ch==4: r,g,bl,a = v>>24,(v>>16)&255,(v>>8)&255,v&255
            else: r,g,bl = (v>>16)&255,(v>>8)&255,v&255
        elif b < 0x80:
            r=(pr+((b>>4)&3)-2)&255; g=(pg+((b>>2)&3)-2)&255; bl=(pb+(b&3)-2)&255
        elif b < 0xC0:
            t=br.read(8); dg=(b&63)-32
            r=(pr+dg+((t>>4)&15)-8)&255; g=(pg+dg)&255; bl=(pb+dg+(t&15)-8)&255
        elif b == 0xFE:
            t=br.read(24); r=t&255; g=(t>>8)&255; bl=(t>>16)&255
        elif b == 0xFF:
            if ch != 4: raise SpecError('GRAMMAR RGB literal in RGB')
            t=br.read(24); r=t&255; g=(t>>8)&255; bl=(t>>16)&255; a=br.read(8)
        elif 0xC0 <= b <= 0xDF:
            if ch != 4: raise SpecError('GRAMMAR REF17 in RGB')
            hi=br.read(1); na=br.read(8); v=self.color[(b&31)|(hi<<5)]
            r=v>>24; g=(v>>16)&255; bl=(v>>8)&255; a=na
        elif 0xE0 <= b <= 0xEF:
            if ch != 4: raise SpecError('GRAMMAR INDEX2 in RGB')
            hi=br.read(4); idx=(b&15)|(hi<<4); v=self.tab2[idx]
            if idx != bucket(v): raise SpecError('GRAMMAR INDEX2 bucket')
            r=v>>24; g=(v>>16)&255; bl=(v>>8)&255; a=v&255
        else:
            raise SpecError('GRAMMAR first byte %02x' % b)
        if ch==4: v=(r<<24)|(g<<16)|(bl<<8)|a
        else: v=(r<<16)|(g<<8)|bl
        if ch==4 and v != self.prev: self.tab2[bucket(v)] = v
        self.color[self.slot(v)] = v
        self.prev = v
        return v
    def domains(self, v):
        if self.ch==4:
            r,g,b,a=v>>24,(v>>16)&255,(v>>8)&255,v&255
            return [(r-g)&255, g, (b-g)&255, a]
        r,g,b=(v>>16)&255,(v>>8)&255,v&255
        return [(r-g)&255, g, (b-g)&255]
    def out(self, v):
        if self.ch==4: return bytes([v>>24,(v>>16)&255,(v>>8)&255,v&255])
        return bytes([(v>>16)&255,(v>>8)&255,v&255])

def decode_rgb_rgba(data):
    if len(data) < 11: raise SpecError('TRUNCATED')
    if data[:4] in (b'QNC1',b'QNRG',b'QNRY',b'QNY8',b'QNY9',b'QNA9',b'QNXT'): raise SpecError('LEGACY')
    if data[:4] != b'QNC2': raise SpecError('MAGIC')
    flags=data[4]
    if flags not in (0x00,0x24): raise SpecError('FLAGS/UNSUPPORTED')
    ch=3 if flags==0x00 else 4
    w,wn=uleb(data,5); h,hn=uleb(data,5+wn); L=5+wn+hn
    if w==0 or h==0: raise SpecError('DIMENSIONS')
    raw_size=w*h*ch
    payload=data[L:len(data)-4]; br=BR(payload,0); d=Dec(ch); out=bytearray(); row_bytes=w*ch
    for y in range(h):
        row=bytearray(); left=[0,0,0,0] if ch==4 else [0,0,0]
        x=0
        while x < w:
            rem=w-x
            if rem < 8:
                if ch==3:
                    for _ in range(rem):
                        t=br.read(24); v=((t&255)<<16)|(((t>>8)&255)<<8)|((t>>16)&255)
                        d.note(v); row += d.out(v)
                else:
                    for _ in range(rem):
                        same=br.read(1)
                        if same: v=d.prev
                        else: v=d.gpix(br)
                        row += d.out(v)
                x=w; break
            # group prefix 0=GW, 10=RUN, 110=MASK, 111=COPY
            _trace_start = br.bit
            mode=0
            if br.read(1):
                mode=1
                if br.read(1):
                    mode=2
                    if br.read(1): mode=3
            if _TRACE is not None:
                _TRACE.append((y, x, mode, _trace_start, br.bit))
            step = 8
            if mode==0:
                widths=[]
                for j in range(ch):
                    q=br.read(3); widths.append(0 if q==0 else q+1)
                for k in range(8):
                    tv=[0]*ch
                    for j in range(ch):
                        u=br.read(widths[j]) if widths[j] else 0
                        tv[j]=(left[j]+unzz(u))&255; left[j]=tv[j]
                    if ch==4: r,g,b,a=tv[0],tv[1],tv[2],tv[3]
                    else: r,g,b = (tv[0]+tv[1])&255, tv[1], (tv[2]+tv[1])&255; a=255
                    if ch==4:
                        r=(tv[0]+tv[1])&255; g=tv[1]; b=(tv[2]+tv[1])&255; a=tv[3]
                    v=(r<<24)|(g<<16)|(b<<8)|a if ch==4 else (r<<16)|(g<<8)|b
                    row += d.out(v); d.note(v)
                # left already ends at last pixel domain
            elif mode==1:
                cnt=br.read(8); n=cnt+1
                if n*8 > rem: raise SpecError('RUN overrun y=%d x=%d rem=%d n=%d bit=%d' % (y,x,rem,n,br.bit))
                v=d.prev
                row += d.out(v)*(n*8)
                left=d.domains(v)
                step = n*8
            elif mode==2:
                mask=br.read(8)
                last=d.prev
                for k in range(8):
                    if (mask>>k)&1: last=d.gpix(br)
                    else: last=d.prev
                    row += d.out(last)
                left=d.domains(last)
            else:
                if y==0 or row_bytes > 49152: raise SpecError('PREFIX COPY_UP y=%d x=%d w=%d h=%d bit=%d' % (y,x,w,h,br.bit))
                prevoff = (y-1)*row_bytes + x*ch
                copied = out[prevoff:prevoff+8*ch]
                row += copied
                for k in range(8):
                    seg=copied[k*ch:(k+1)*ch]
                    if ch==4:
                        v=(seg[0]<<24)|(seg[1]<<16)|(seg[2]<<8)|seg[3]
                    else: v=(seg[0]<<16)|(seg[1]<<8)|seg[2]
                    d.note(v); last=v
                left=d.domains(last)
            x += step
        out += row
    payload_bytes=len(payload)
    used_bits=br.bit; pad=payload_bytes*8-used_bits
    if pad < 0 or pad >= 8: raise SpecError('PADDING length %d' % pad)
    for i in range(used_bits, payload_bytes*8):
        if (payload[i//8]>>(i%8))&1: raise SpecError('PADDING nonzero')
    want=struct.unpack('<I', data[-4:])[0]
    got=zlib.crc32(data[:-4]) & 0xFFFFFFFF
    if want != got: raise SpecError('CRC')
    if len(out) != raw_size: raise SpecError('SIZE')
    return dict(flags=flags, width=w, height=h, header_bytes=L, payload_bits=used_bits,
                payload_bytes=payload_bytes, total_bytes=len(data), raw=bytes(out))
