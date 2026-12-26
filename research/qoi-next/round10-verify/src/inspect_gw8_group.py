i='real_icon_ignore'
a=open(f'bin/qoi-next-research/round10-verify/streams-old/{i}.qna9-rgba','rb').read(); b=open(f'bin/qoi-next-research/round10-verify/ref-alpha9-rgba/{i}.qna9-rgba','rb').read()
pa=a[20:-12]; pb=b[20:-12]
def bits(data,s,n):
    v=0
    for k in range(n): v|=((data[(s+k)>>3]>>((s+k)&7))&1)<<k
    return v
for name,p in [('mine',pa),('ref',pb)]:
    bit=0; pre=bits(p,bit,1); bit+=1; cs=[bits(p,bit+3*c,3) for c in range(4)]; bit+=12; ws=[0 if c==0 else c+1 for c in cs]
    print(name,'prefix',pre,'codes',cs,'widths',ws)
    for c in range(4):
        vals=[]
        for k in range(8):
            vals.append(bits(p,bit,ws[c]) if ws[c] else 0); bit+=ws[c]
        print('  ch',c,vals)
    print('  end bit',bit)