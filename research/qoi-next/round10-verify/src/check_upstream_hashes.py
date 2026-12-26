import csv, hashlib, os, json
comp={r['id']:r for r in csv.DictReader(open('research/qoi-next/alpha9/results/comparison.csv',encoding='utf-8'))}
sd='bin/qoi-next-research/round10-verify/streams-old'
pairs=[('qoi','qoi_rgba_bytes','qoi_rgba_sha256'),('qoy4','qoy4_bytes','qoy4_sha256'),('qoy3','qoy3_bytes','qoy3_sha256'),('qna9-rgba','rgba32_bytes','rgba32_sha256'),('qna9-yuva','yuva_bytes','yuva_sha256')]
res={}
for ext,size_col,sha_col in pairs:
    bad=[]; ok=0
    for i,r in comp.items():
        p=f'{sd}/{i}.{ext}'
        data=open(p,'rb').read(); h=hashlib.sha256(data).hexdigest()
        if len(data)==int(r[size_col]) and h==r[sha_col]: ok+=1
        else: bad.append((i,len(data),r[size_col],h[:10],r[sha_col][:10]))
    res[ext]={'ok':ok,'bad':len(bad),'bad_first':bad[:5]}
    print(ext,'ok',ok,'bad',len(bad), bad[:3])
json.dump(res,open('research/qoi-next/round10-verify/results/upstream_hash_check.json','w'),indent=1)