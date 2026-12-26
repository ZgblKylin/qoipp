import sys, csv
sys.path.insert(0,'research/qoi-next/round10-verify/src')
import qna9_rgba_parser as P
for i in ['real_icon_ignore','r9a04']:
    a=open(f'bin/qoi-next-research/round10-verify/streams-old/{i}.qna9-rgba','rb').read()
    b=open(f'bin/qoi-next-research/round10-verify/ref-alpha9-rgba/{i}.qna9-rgba','rb').read()
    # find first differing bit in payload
    pa=a[20:-12]; pb=b[20:-12]
    firstbit=None
    for k in range(min(len(pa),len(pb))*8):
        if ((pa[k>>3]>>(k&7))&1)!=((pb[k>>3]>>(k&7))&1): firstbit=k; break
    print('==',i,'first diff payload bit',firstbit,'byte',firstbit//8,'file byte',20+firstbit//8,'bit in byte',firstbit%8)
    ma,ia,ba=P.parse(a); mb,ib,bb=P.parse(b)
    # mode sequence must be identical (same RUN grouping), compute start bits
    starts=[(y,g,p,m) for y,g,p,m in ma]
    k=0
    while k<len(starts) and starts[k][2]<=firstbit: k+=1
    for j in range(max(0,k-3),min(len(starts),k+3)):
        y,g,p,m=starts[j]; nxt=starts[j+1][2] if j+1<len(starts) else ia
        print('  mode',m,'y',y,'g',g,'startbit',p,'lenbits',nxt-p, 'firstbitrel', firstbit-p)
        # show bits slice
        def sl(data,s,n):
            return ''.join(str((data[s+q>>3]>>((s+q)&7))&1) for q in range(min(n,90)))
        print('   mine',sl(pa,p,nxt-p)); print('   ref ',sl(pb,p,nxt-p))
    break