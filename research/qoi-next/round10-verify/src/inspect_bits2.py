i='real_icon_ignore'
a=open(f'bin/qoi-next-research/round10-verify/streams-old/{i}.qna9-rgba','rb').read(); b=open(f'bin/qoi-next-research/round10-verify/ref-alpha9-rgba/{i}.qna9-rgba','rb').read()
pa=a[20:-12]; pb=b[20:-12]
def bs(data,s,n):
    return ''.join(str((data[(s+k)>>3]>>((s+k)&7))&1) for k in range(n))
print('mine bits 0..92:', bs(pa,0,93))
print('ref  bits 0..92:', bs(pb,0,93))
for s in range(0,100):
    pass
# hypothesis: interleaved per pixel with widths [0,2,0,8]
def bits(data,s,n):
    v=0
    for k in range(n): v|=((data[(s+k)>>3]>>((s+k)&7))&1)<<k
    return v
def unz(z): return (z>>1)^-(z&1)
raw=open('bin/qoi-next-research/build-alpha9/round3_alpha_rebuild/real_icon_ignore/rgba32.raw','rb').read()
rawA=[raw[4*k+3] for k in range(8)]; print('raw A',rawA,'rawG',[raw[4*k+1] for k in range(8)],'rawR',[raw[4*k] for k in range(8)],'rawB',[raw[4*k+2] for k in range(8)])
# try per-pixel interleave
pos=13; vals=[[] for _ in range(4)]
for k in range(8):
    for c,w in enumerate([0,2,0,8]):
        if w: vals[c].append(bits(pb,pos,w)); pos+=w
        else: vals[c].append(0)
print('interleaved vals',vals)