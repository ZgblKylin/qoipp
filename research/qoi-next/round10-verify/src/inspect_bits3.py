a=open('bin/qoi-next-research/round10-verify/streams-old/real_icon_ignore.qna9-rgba','rb').read(); b=open('bin/qoi-next-research/round10-verify/ref-alpha9-rgba/real_icon_ignore.qna9-rgba','rb').read()
pa=a[20:-12]; pb=b[20:-12]
def bs(data,s,n): return ''.join(str((data[(s+k)>>3]>>((s+k)&7))&1) for k in range(n))
for name,p in [('mine',pa),('ref',pb)]:
    print(name,'hdr13',bs(p,0,13),'G16',bs(p,13,16),'A64',bs(p,29,64))
def bits(data,s,n):
    v=0
    for k in range(n): v|=((data[(s+k)>>3]>>((s+k)&7))&1)<<k
    return v
def unz(z): return (z>>1)^-(z&1)
for name,p in [('mine',pa),('ref',pb)]:
    vals=[bits(p,29+8*i,8) for i in range(8)]
    print(name,'A8 vals',vals,'unz',[unz(x) for x in vals])