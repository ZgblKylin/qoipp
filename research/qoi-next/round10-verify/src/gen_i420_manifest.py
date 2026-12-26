import csv, os, json
root='bin/qoi-next-research'
raws={}
for r in [root+'/data/round6/raw', root+'/data/round7/raw', root+'/data/round8/raw', root+'/data/round8/ui_control/raw']:
    for dp,dn,fn in os.walk(r):
        for f in fn:
            if f.endswith('.raw'): raws[os.path.splitext(f)[0]]=os.path.join(dp,f).replace(os.sep,'/')
out=[]
main=list(csv.DictReader(open('research/qoi-next/round9-verify/stream_verify_yuv9.csv',encoding='utf-8-sig')))
vid=list(csv.DictReader(open('research/qoi-next/round9-verify/stream_verify_yuv9_newdata.csv',encoding='utf-8-sig')))
print('main',len(main),'video',len(vid),'cols vid',list(vid[0].keys())[:15])
for r in main:
    i=r['id']; stem=(i[5:] if i.startswith('auto_') else i)+'_i420'
    raw=raws.get(stem); assert raw, i
    out.append((i,r['w'],r['h'],raw,root+'/build-mem10/streams/yuv9/'+i+'.qny9-flags7',r['ref'],r['payload_bits'],r['actual_bytes'],r['config'],'main'))
for r in vid:
    i=r['id']; raw=root+'/data/round9/video/'+i+'_i420.raw'
    assert os.path.exists(raw), raw
    out.append((i,r['w'],r['h'],raw,root+'/build-mem10/streams/yuv9/'+i+'.qny9-flags7',r['ref'],r['payload_bits'],r['actual_bytes'],r.get('config',''),'video'))
with open('research/qoi-next/round10-verify/results/i420_manifest.tsv','w',encoding='utf-8',newline='') as f:
    w=csv.writer(f,delimiter='\t',lineterminator='\n'); w.writerow(['id','w','h','raw','stream','ref','payload_bits','actual_bytes','config','set']); w.writerows(out)
missing=[x for x in out if not os.path.exists(x[4])]; print('streams missing',len(missing),missing[:3]); print('total ref',sum(int(x[5]) for x in out)); print('total bytes',sum(int(x[7]) for x in out))