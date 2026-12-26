import csv,struct,os
rows={r['id']:r for r in csv.DictReader(open('bin/qoi-next-research/build-alpha9/review9.tsv',encoding='utf-8'),delimiter='\t')}
for i in ['real_icon_ignore','r9a04','real_icon_answer']:
    r=rows[i]; raw=open(r['rgba32'],'rb').read()
    cand=[f'bin/qoi-next-research/build-rgba10/streams/rgba10/{i}.qna9v2-rgba']
    p=[c for c in cand if os.path.exists(c)]
    print(i,'exists',p)
    if not p: continue
    d=open(p[0],'rb').read()
    print(' len',len(d),'magic',d[:4],'ver',d[4],'layout',d[5],'flags',d[6],'hb',d[7],'w,h',struct.unpack('<II',d[8:16]),'bits',struct.unpack('<Q',d[-12:-4])[0])
    payload=d[20:-12]
    def bits(data,s,n):
        v=0
        for k in range(n): v|=((data[(s+k)>>3]>>((s+k)&7))&1)<<k
        return v
    def unz(z): return (z>>1)^-(z&1)
    if bits(payload,0,1)!=0: print(' first group not GW8'); continue
    cs=[bits(payload,1+3*c,3) for c in range(4)]; ws=[0 if c==0 else c+1 for c in cs]; pos=13
    # channel major
    u=[[0]*8 for _ in range(4)]; q=pos
    for c in range(4):
        for k in range(8):
            u[c][k]=bits(payload,q,ws[c]) if ws[c] else 0; q+=ws[c]
    def recon(u):
        left=[0,0,0,0]; out=[]
        for k in range(8):
            for c in range(4): left[c]=(left[c]+unz(u[c][k]))&255
            tr,tg,tb,ta=left; out.append([(tr+tg)&255,tg,(tb+tg)&255,ta])
        return out
    print('  codes',cs,'ws',ws)
    print('  channel-major recon',recon(u)[:8])
    # pixel interleaved
    u2=[[0]*8 for _ in range(4)]; q=pos
    for k in range(8):
        for c in range(4):
            u2[c][k]=bits(payload,q,ws[c]) if ws[c] else 0; q+=ws[c]
    print('  pixelinter recon ',[recon(u2)[k] for k in range(8)])
    print('  raw              ',[list(raw[4*k:4*k+4]) for k in range(8)])